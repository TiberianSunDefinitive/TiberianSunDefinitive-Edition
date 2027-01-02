
// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors

// GPU sprite pass in shadow mode (see gpusprite.h). What the CPU blitters do, and what this
// pass does about it:
//
//   blitter     Blitter_From_Flags and RLEBlitter_From_Flags pick one blitter per flag set, and
//               the two sets differ (RLE has no index-0 drawing, no zero/nonzero-alpha test and
//               no alpha writers). Decode_Blitter mirrors both decision trees exactly; Blit_Block
//               callers hand over a ready-made blitter, which is matched back to its flags.
//   colour      Translator[idx] for unlit draws, IntensityTranslator[band][idx] for SHAPE_ALPHA
//               ones, with idx first run through the house remap. Here: one table slot per
//               (drawer, remap) pair, 64 lit rows plus the unlit row, remap baked in.
//   band        AlphaLightingRemap table for the drawer's own level count, row (261 * intensity)
//               >> 11, column = alpha buffer. Here: one band table per level count, the light
//               target read as the alpha buffer.
//   depth       one value per row, from ZGradients, the height offset and the depth buffer's
//               scroll. Upright sprites use the full image bottom even when clipped.
//               RLE frames can use per-pixel z-shapes. Test is z < buffer, written
//               back only by the ZWRITE blitters. Here: the same integer stepping in the shader.
//   blending    masked 565 arithmetic: 50% = d/2 + s/2, 25 = d/4 + 3(s/4), 75 = 3(d/4) + s/4,
//               darken = d/2, each channel floored. Here: the source term is computed exactly
//               in the shader and the destination term by a fixed blend factor; 50% and
//               darken are exact for any destination, 25 for replicated destinations, 75 is
//               within two 565 steps (fixed-function blending cannot floor the destination).
//
// Not drawn, counted in the log line instead: the alpha-buffer writers (no caller in the
// engine reaches them through the sinks), blitters that cannot be matched to a flag set, 8-bit
// drawers, z-shapes whose own frame is RLE-compressed. TC32 frames are drawn from their 8-bit
// frame (so later depth tests see their z) but kept out of the sprite parity figure.
//
// Colour precision (modernization/docs/true_32bit_colour.md): the terrain pass picks a mode per
// frame and hands it over (GpuSprite_Set_True_Colour). Parity, used on every compare frame, is
// everything above. True colour, used on the other frames of the world view: colour table slots
// built at 8 bits per channel from palette x tint x level (GpuTerrain_Build_True_Colour_Table),
// lit draws interpolated between the two level rows around the band taken as a float, exact
// (unfloored) translucency, and TC32 frames drawn from their RGBA sidecar art with its accent,
// emissive and lighting rules (tc32/tc_light.hpp) instead of from the 8-bit frame. Colour table
// slots and band tables are held per mode, so neither cache can serve the other mode's table.

#include "gpusprite.h"
#include "gpucfx.h"
#include "gpuspritebatch.h"
#include "groundblock.h"
#include "projshadowmath.h"
#include "renderinterp.h"
#include "sunshadow.h"
#include "frameprof.h"
#include "tunnelroof.h"

#include <cassert>

#include "gpulight.h"
#include "gpudepth.h"
#include "gpumaterial.h"
#include "gputerrain.h"
#include "ioncharge.h"

#include <cmath>
#include <cstring>
#include <vector>

bool GpuSprite_Active = false;
bool GpuSprite_Skip_Cpu = false;
int GpuSprite_Ui_Depth = 0;

// GPU world view light pass (gpusprite.h): this frame's light flags and the current object's light.
static bool _LightFrame = false;
static bool _ObjLightOn = false;
static float _SunShade = 0.0f;		// GpuSprite_Set_Sun_Shade.
static float _Roof = 0.0f;			// GpuSprite_Set_Roof.
static bool _TheaterArt = false;	// GpuSprite_Set_Theater_Art.
static float _ShadowLift = 0.0f;	// GpuSprite_Set_Shadow_Lift.
static float _ShadowPull = 0.0f;	// GpuSprite_Set_Shadow_Pull.
static bool _FlamesOnly = false;	// GpuSprite_Set_Flames_Only.
static int _MixNext = -1;			// GpuSprite_Set_Frame_Mix.
static float _MixShare = 0.0f;
static bool _AlphaShadow = false;	// GpuSprite_Set_Alpha_Shadow.
static float _Glow[4] = { 0.0f, 0.0f, 0.0f, 0.0f };	// GpuSprite_Set_Glow: the lift and its code, 0 none.
static constexpr float GLOW_SPARED = 256.0f;		// More in the code of a glow that a field leaves alone.
static float _WaterLine = 0.0f;		// GpuSprite_Set_Waterline.
static float _WaterClipCode = 0.0f;	// > 0.5: clips GPU voxel pixels with hw < code - 10.0.
static float _WaterWet = 0.0f;		// 0..1: amphibious hull exit wetness sheen.
static bool _MirrorOn = false;		// GpuSprite_Set_Mirror.
static int _MirrorRow = 0;
static float _ObjLightGain[3] = { 0.0f, 0.0f, 0.0f };
static float _ObjLightDir[4] = { 0.0f, 0.0f, 0.0f, 0.0f };	// x, y, z (view screen frame), share.
static bool _VoxLitBake = false;	// This bake may hand GPU voxel vehicles to the light pass (Bake_Records).

void GpuSprite_Set_Light_Frame(bool on)
{
	_LightFrame = on;
}

bool GpuSprite_Light_Frame(void)
{
	return _LightFrame;
}

void GpuSprite_Set_Object_Light(bool on, float gain_r, float gain_g, float gain_b)
{
	_ObjLightOn = on;
	_ObjLightGain[0] = on ? gain_r : 0.0f;
	_ObjLightGain[1] = on ? gain_g : 0.0f;
	_ObjLightGain[2] = on ? gain_b : 0.0f;
	if (!on) {
		_ObjLightDir[0] = _ObjLightDir[1] = _ObjLightDir[2] = _ObjLightDir[3] = 0.0f;
	}
}

void GpuSprite_Set_Mirror(bool on, int row)
{
	_MirrorOn = on;
	_MirrorRow = row;
}

void GpuSprite_Get_Object_Light(float (&gain)[3])
{
	std::copy(_ObjLightGain, _ObjLightGain + 3, gain);
}

bool GpuSprite_Mirror_Open(void)
{
	return _MirrorOn && GpuSprite_Skip_Cpu;
}

static bool _CopyOnly = false;		// GpuSprite_Set_Copy_Only.

void GpuSprite_Set_Copy_Only(bool on)
{
	_CopyOnly = on;
}

// GpuSprite_Set_Air_Cover.
static bool _AirCoverOn = false;
static int _AirRow = 0;
static int _AirZ = 0;
static int _AirPush = 0;

void GpuSprite_Set_Air_Cover(bool on, int row, int zadjust, int push)
{
	_AirCoverOn = on;
	_AirRow = row;
	_AirZ = zadjust;
	_AirPush = push;
}

/*
 * Records drawn as a given quad (GpuSprite_Set_Warp): kept beside the records, so that a record without one
 * carries only its index (-1). Cleared each frame.
 */
struct WarpTag
{
	float S[8];		// Corners, tactical pixels from the image's top left.
	float L[8];		// The image pixel each corner shows.
};
static std::vector<WarpTag> _WarpTags;
static int _WarpCurrent = -1;
static int const WARP_TAG_MAX = 65536;

void GpuSprite_Set_Warp(float const * screen8, float const * local8)
{
	_WarpCurrent = -1;
	if (screen8 == nullptr || local8 == nullptr || int(_WarpTags.size()) >= WARP_TAG_MAX) {
		return;
	}
	WarpTag t;
	std::memcpy(t.S, screen8, sizeof(t.S));
	std::memcpy(t.L, local8, sizeof(t.L));
	_WarpTags.push_back(t);
	_WarpCurrent = int(_WarpTags.size()) - 1;
}

void GpuSprite_Clear_Warp(void)
{
	_WarpCurrent = -1;
}


void GpuSprite_Set_Sun_Shade(float deficit)
{
	_SunShade = std::clamp(deficit, 0.0f, 0.9f);
}


void GpuSprite_Set_Theater_Art(bool on)
{
	_TheaterArt = on;
}


// Tunnel roofs (gpusprite.h GpuSprite_Add_Roof): this frame's sun grids and the terrain's fields.
static int _RoofSlots = 0;
static float _RoofSun[TunnelRoof::MAX_SLOTS * 5 * 4] = {};
static float _RoofLine[TunnelRoof::MAX_SLOTS * TunnelRoof::BAND_LINE_FLOATS] = {};
static bool _RoofFieldsOn = false;
static uint16_t _RoofTex[4] = { UINT16_MAX, UINT16_MAX, UINT16_MAX, UINT16_MAX };
static float _RoofParams[GPU_ROOF_PARAMS * 4] = {};
static float _RoofClasses[GPU_ROOF_CLASSES * 4] = {};

int GpuSprite_Add_Roof(float const * deficits, float const * band_lines, float x0, float y0, float inv_x, float inv_y)
{
	if (_RoofSlots >= TunnelRoof::MAX_SLOTS || deficits == nullptr || band_lines == nullptr) {
		return -1;
	}
	float * const dst = _RoofSun + size_t(_RoofSlots) * 20u;
	for (int i = 0; i < TunnelRoof::GRID * TunnelRoof::GRID; ++i) {
		dst[i] = std::clamp(deficits[i], 0.0f, 0.9f);
	}
	dst[16] = x0;
	dst[17] = y0;
	dst[18] = inv_x;
	dst[19] = inv_y;
	std::memcpy(_RoofLine + size_t(_RoofSlots) * TunnelRoof::BAND_LINE_FLOATS, band_lines, sizeof(float) * TunnelRoof::BAND_LINE_FLOATS);
	return _RoofSlots++;
}

void GpuSprite_Set_Roof(float code)
{
	_Roof = std::max(code, 0.0f);
}

// Things painted with soil around them (gpusprite.h GpuSprite_Set_Block): the tag the next records carry, below 0 cells none.
static int _BlockCellsX = -1;
static int _BlockCellsY = 0;
static int _BlockX = 0;
static int _BlockY = 0;
static int _BlockZ = 0;

void GpuSprite_Set_Block(int cells_x, int cells_y, int x, int y, int height_offset)
{
	bool const is_block = cells_x > 0 && cells_y > 0 && cells_x < 16 && cells_y < 16;
	_BlockCellsX = is_block ? cells_x : 0;
	_BlockCellsY = is_block ? cells_y : 0;
	_BlockX = x;
	_BlockY = y;
	_BlockZ = height_offset;
}

void GpuSprite_Clear_Block(void)
{
	_BlockCellsX = -1;
}

void GpuSprite_Set_Roof_Fields(bool on, uint16_t light_tex, uint16_t height_tex, uint16_t ao_tex, uint16_t ground_tex,
	float const * params, float const * classes)
{
	_RoofFieldsOn = on && params != nullptr && classes != nullptr;
	_RoofTex[0] = light_tex;
	_RoofTex[1] = height_tex;
	_RoofTex[2] = ao_tex;
	_RoofTex[3] = ground_tex;
	if (_RoofFieldsOn) {
		std::memcpy(_RoofParams, params, sizeof(_RoofParams));
		std::memcpy(_RoofClasses, classes, sizeof(_RoofClasses));
	} else {
		std::memset(_RoofParams, 0, sizeof(_RoofParams));
	}
}

void GpuSprite_Set_Shadow_Lift(float leptons)
{
	_ShadowLift = std::clamp(leptons, 0.0f, 4096.0f);
}


void GpuSprite_Set_Shadow_Pull(float share)
{
	_ShadowPull = std::clamp(share, -0.25f, 0.25f);
}

void GpuSprite_Set_Flames_Only(bool on)
{
	_FlamesOnly = on;
}

void GpuSprite_Set_Frame_Mix(int next, float share)
{
	_MixNext = next;
	_MixShare = std::clamp(share, 0.0f, 1.0f);
}

void GpuSprite_Set_Alpha_Shadow(bool on)
{
	_AlphaShadow = on;
}

void GpuSprite_Set_Glow(float const * lift, float factor, float dark, bool is_spared)
{
	for (int c = 0; c < 3; c++) {
		_Glow[c] = (lift != nullptr) ? std::clamp(lift[c], 0.0f, 1.0f) : 0.0f;
	}
	// fs_gpusprite.sc takes them apart: 4 for each 1/63 of the darkness, the factor + 1 below that, and GLOW_SPARED on top.
	_Glow[3] = (lift != nullptr) ? 4.0f * std::floor(std::clamp(dark, 0.0f, 1.0f) * 63.0f + 0.5f) + 1.0f + std::clamp(factor, 0.0f, 2.0f) + (is_spared ? GLOW_SPARED : 0.0f) : 0.0f;
}

void GpuSprite_Set_Waterline(float line_px, float clip_px, bool clip_on, float wet_sheen)
{
	_WaterLine = std::clamp(line_px, 0.0f, 64.0f);
	_WaterClipCode = clip_on ? std::clamp(clip_px + 10.0f, 1.0f, 74.0f) : 0.0f;
	_WaterWet = std::clamp(wet_sheen, 0.0f, 1.0f);
}

void GpuSprite_Set_Object_Light_Dir(float x, float y, float z, float share)
{
	_ObjLightDir[0] = x;
	_ObjLightDir[1] = y;
	_ObjLightDir[2] = z;
	_ObjLightDir[3] = (share > 0.0f && share <= 1.0f) ? share : (share > 1.0f ? 1.0f : 0.0f);
}

/*
 * Weather on surfaces (gpusprite.h GpuSprite_Set_Surface_Weather / GpuSprite_Set_Weathering):
 * this frame's state and the tag the records being made now carry.
 */
static float _WxState[6] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };	// Wet, rain, snow, dust, light level, clock.
static float _WxTint[3] = { 1.0f, 1.0f, 1.0f };
static WeatheringState _WxCurrent;
static float _TibFallout = 0.0f;
static float _TibBlue = 0.0f;
static int _TibTop = 0;
static int _TibHeight = 0;

void GpuSprite_Set_Tiberium_Fallout(float intensity, float blue_share, int top, int height)
{
	_TibFallout = std::clamp(intensity, 0.0f, 1.0f);
	_TibBlue = std::clamp(blue_share, 0.0f, 1.0f);
	_TibTop = (_TibFallout > 0.0f) ? top : 0;
	_TibHeight = (_TibFallout > 0.0f) ? height : 0;
}

void GpuSprite_Set_Surface_Tint(float r, float g, float b)
{
	_WxTint[0] = (r > 0.5f) ? ((r < 1.5f) ? r : 1.5f) : 0.5f;
	_WxTint[1] = (g > 0.5f) ? ((g < 1.5f) ? g : 1.5f) : 0.5f;
	_WxTint[2] = (b > 0.5f) ? ((b < 1.5f) ? b : 1.5f) : 0.5f;
}

void GpuSprite_Set_Surface_Weather(float wet, float rain, float snow, float dust, float ambient, float clock)
{
	_WxState[0] = (wet > 0.0f) ? ((wet < 1.0f) ? wet : 1.0f) : 0.0f;
	_WxState[1] = (rain > 0.0f) ? ((rain < 1.0f) ? rain : 1.0f) : 0.0f;
	_WxState[2] = (snow > 0.0f) ? ((snow < 1.0f) ? snow : 1.0f) : 0.0f;
	_WxState[3] = (dust > 0.0f) ? ((dust < 1.0f) ? dust : 1.0f) : 0.0f;
	_WxState[4] = (ambient > 0.05f) ? ((ambient < 1.0f) ? ambient : 1.0f) : 0.05f;
	_WxState[5] = clock;
}

static float _IonState[4] = { 0.0f, 0.0f, 0.0f, 0.0f };	// On (the storm 0 .. 2, 0 calm), arc brightness, clock (game seconds), edge brightness.

void GpuSprite_Set_Ion_Radiance(float storm, bool calm, float seconds)
{
	float const k = calm ? 0.0f : ((storm > 0.0f) ? ((storm < 2.0f) ? storm : 2.0f) : 0.0f);
	float const level = (k < 1.0f) ? k : 1.0f;
	_IonState[0] = k;
	_IonState[1] = GpuSurfaceLook::ION_ARC * level;
	_IonState[2] = seconds;
	_IonState[3] = GpuSurfaceLook::ION_EDGE * level;
}

static float _IonSheen[3] = { 0.55f, 0.45f, 1.0f };

void GpuSprite_Set_Ion_Sheen(float r, float g, float b)
{
	_IonSheen[0] = r;
	_IonSheen[1] = g;
	_IonSheen[2] = b;
}

void GpuSprite_Set_Weathering_State(WeatheringState const & state)
{
	_WxCurrent.active = state.active;
	_WxCurrent.top = state.active ? state.top : 0;
	_WxCurrent.height = state.active ? state.height : 0;
	_WxCurrent.charge = (state.active && state.charge > 1.0f) ? state.charge : 1.0f;
	_WxCurrent.heat = state.active ? std::clamp(state.heat, 0.0f, 1.0f) : 0.0f;
	_WxCurrent.flat_pad = state.active && state.flat_pad;
	_WxCurrent.no_snow = state.active && state.no_snow;
}

static uint8_t _DeckCurrent = 0;
static bool _MirrorOnly = false;		// GpuSprite_Set_Mirror_Only.

void GpuSprite_Set_Deck(int kind)
{
	_DeckCurrent = uint8_t(kind);
}

void GpuSprite_Set_Mirror_Only(bool on)
{
	_MirrorOnly = on;
}

WeatheringState GpuSprite_Get_Weathering(void)
{
	return _WxCurrent;
}

void GpuSprite_Set_Weathering(bool on, int top, int height, float charge, float heat, bool flat_pad)
{
	WeatheringState state;
	state.active = on;
	state.top = top;
	state.height = height;
	state.charge = charge;
	state.heat = heat;
	state.flat_pad = flat_pad;
	GpuSprite_Set_Weathering_State(state);
}

// Ground apron (gpusprite.h GpuSprite_Set_Apron): the tag the next records carry, in canvas coordinates.
static bool _ApronOn = false;
static int _ApronRow0 = 0;
static int _ApronRow1 = 0;
static int _ApronX0 = 0;
static float _ApronSlope = 0.0f;
static int _ApronZDelta = 0;

void GpuSprite_Set_Apron(bool on, int row0, int row1, int x0, float slope, int z_delta)
{
	_ApronOn = on && row1 >= row0;
	_ApronRow0 = row0;
	_ApronRow1 = row1;
	_ApronX0 = x0;
	_ApronSlope = slope;
	_ApronZDelta = z_delta;
}

// A building body's depth key (gpusprite.h GpuSprite_Begin_Body_Key): the first z-shaped record made while on.
static bool _BodyKeyOn = false;
static int _BodyKeyRecord = -1;
// A run drawn over a body (gpusprite.h GpuSprite_Set_Body_Front): the record of the last body End_Body_Key keyed, and the tag.
static int _BodyFrontRecord = -1;
static bool _BodyFrontOn = false;

void GpuSprite_Begin_Body_Key(void)
{
	_BodyKeyOn = true;
	_BodyKeyRecord = -1;
	_BodyFrontRecord = -1;
}

void GpuSprite_Set_Body_Front(bool on)
{
	_BodyFrontOn = on && _BodyFrontRecord >= 0;
}

// Damage look (gpusprite.h GpuSprite_Set_Damage): this frame's parameter sets and the one being tagged now.
struct DamageTag
{
	float P[8];
	float Build;
	float BuildGlow;
	bool HasSpan;
	float Span[4];
};
static std::vector<DamageTag> _DmgTags;
static int _DmgCurrent = -1;
static int const DMG_TAG_MAX = 65536;

void GpuSprite_Set_Damage(float const * params, float build, float build_glow, float const * span)
{
	_DmgCurrent = -1;
	if (params == nullptr || int(_DmgTags.size()) >= DMG_TAG_MAX) {
		return;
	}
	DamageTag t;
	std::memcpy(t.P, params, sizeof(t.P));
	t.Build = build;
	t.BuildGlow = build_glow;
	t.HasSpan = (span != nullptr);
	if (span != nullptr) {
		std::memcpy(t.Span, span, sizeof(t.Span));
	} else {
		std::memset(t.Span, 0, sizeof(t.Span));
	}
	_DmgTags.push_back(t);
	_DmgCurrent = int(_DmgTags.size()) - 1;
}

static bool _EmOn = false;
static float _EmDark = 0.0f;
static float _EmLevel = 0.0f;
static bool _EmLamp = false;
static bool _DarkLamps = false;

void GpuSprite_Set_Emissive_Scene(bool on, float dark)
{
	_EmOn = on;
	_EmDark = on ? ((dark > 0.0f) ? ((dark < 1.0f) ? dark : 1.0f) : 0.0f) : 0.0f;
}

float GpuSprite_Emissive_Dark(void)
{
	return _EmDark;
}

void GpuSprite_Set_Emissive(float level, bool lamp)
{
	_EmLevel = (_EmOn && level > 0.0f) ? ((level < 1.0f) ? level : 1.0f) : 0.0f;
	_EmLamp = lamp;
	if (level <= 0.0f) {
		_DarkLamps = false;
	}
}

void GpuSprite_Set_Dark_Lamps(bool dark)
{
	_DarkLamps = dark;
}

static bool _BldAnim = false;

void GpuSprite_Set_Building_Anim(bool on)
{
	_BldAnim = on;
}

static bool _SignDefer = false;
static int _SignDeferNext = -1;
static bool _SignPaced = false;

void GpuSprite_Set_Sign_Defer(bool on, int next_frame)
{
	_SignDefer = on;
	_SignDeferNext = on ? next_frame : -1;
}

void GpuSprite_Set_Sign_Paced(bool on)
{
	_SignPaced = on;
}

static bool _SunOn = false;
static GpuSunState _Sun;

void GpuSprite_Set_Sun(bool on, GpuSunState const & sun)
{
	_SunOn = on && sun.Strength > 0.0f;
	_Sun = sun;
}

bool GpuSprite_Get_Sun(GpuSunState & sun)
{
	sun = _Sun;
	return _SunOn;
}

/*
 * Painted shadow length: a shadow image's far end lies about a third of its width from the foot
 * (gpu_material_maps.md 14.1, median (41, -12) px), so a stretch s adds (s - 1) x that share of the
 * width, drawn by smearing the shadow along its direction, at most PAINTED_SHADOW_MAX_PX.
 */
static float const PAINTED_SHADOW_LENGTH_SHARE = 0.34f;
static float const PAINTED_SHADOW_MAX_PX = 24.0f;
static float const PAINTED_SHADOW_REACH_MOST = 0.3f * PAINTED_SHADOW_LENGTH_SHARE;	// _ShadowReach at the longest stretch of the hours.
static float const PAINTED_SHADOW_DIR_X = ProjShadowMath::DIR_X;	// (41, -12) normalised: right and a little up the screen.
static float const PAINTED_SHADOW_DIR_Y = ProjShadowMath::DIR_Y;
static float _ShadowDark = 0.5f;
static float _ShadowReach = 0.0f;		// Added length per image width (0: as painted).
static float _ShadowStretch = 1.0f;		// Active hour-of-day shadow stretch (1.0 .. 1.3).
static float _ShadowSnowDay = 0.0f;		// Snow theatre daylight share (0 night/non-snow .. 1 noon snow) for blue shadows.
static ShapeSet const * _ProjShadowShape = nullptr;
static int _ProjShadowFrame = 0;

void GpuSprite_Set_Painted_Shadow(float darkness, float stretch, float snow_day)
{
	_ShadowDark = std::clamp(darkness, 0.05f, 0.8f);
	_ShadowReach = std::clamp((stretch - 1.0f) * PAINTED_SHADOW_LENGTH_SHARE, 0.0f, 0.25f);
	_ShadowStretch = std::clamp(stretch, ProjShadowMath::MIN_STRETCH, ProjShadowMath::MAX_STRETCH);
	_ShadowSnowDay = std::clamp(snow_day, 0.0f, 1.0f);
}

void GpuSprite_Get_Painted_Shadow(float & darkness, float & stretch, float & snow_day)
{
	darkness = _ShadowDark;
	stretch = _ShadowStretch;
	snow_day = _ShadowSnowDay;
}

void GpuSprite_Set_Projected_Shadow(ShapeSet const * body_shape, int body_frame)
{
	_ProjShadowShape = body_shape;
	_ProjShadowFrame = (body_shape != nullptr) ? body_frame : 0;
}

void GpuSprite_Get_Projected_Shadow(ShapeSet const * & body_shape, int & body_frame)
{
	body_shape = _ProjShadowShape;
	body_frame = _ProjShadowFrame;
}

/*
 * Soft painted shadows (gpusprite.h GpuSprite_Set_Cast_Shadows): the frame's switch and the open scopes.
 * CAST_SHADOW_MARGIN is the widest edge fs_gpusprite.sc draws (Shadow_Soft_Cover, sunshadow.h PENUMBRA_MAX 4.5 px) rounded up, plus one.
 */
static float const CAST_SHADOW_MARGIN = 6.0f;
static bool _CastShadows = false;
static int _CastShadowScope = 0;

void GpuSprite_Set_Cast_Shadows(bool on)
{
	_CastShadows = on;
	_CastShadowScope = 0;
}

void GpuSprite_Cast_Shadow_Begin(void)
{
	_CastShadowScope++;
}

void GpuSprite_Cast_Shadow_End(void)
{
	if (_CastShadowScope > 0) {
		_CastShadowScope--;
	}
}

/*
 * Sprite effects (gpusprite.h GpuSprite_Set_Fx, spritefx.h): the tag the records being made now
 * carry. A record keeps an index into this frame's parameter list (one int per record).
 */
struct FxTag
{
	int Kind;
	float P[3];
};
static std::vector<FxTag> _FxTags;
static int _FxCurrent = -1;
static float _FxFrame[GPU_FX_FRAME_FLOATS] = {};
static bool _FxFrameSet = false;
static int const FX_TAG_MAX = 16384;

void GpuSprite_Set_Fx(int kind, float p0, float p1, float p2)
{
	_FxCurrent = -1;
	if (kind <= 0 || int(_FxTags.size()) >= FX_TAG_MAX) {
		return;
	}
	FxTag t;
	t.Kind = kind;
	t.P[0] = p0;
	t.P[1] = p1;
	t.P[2] = p2;
	_FxTags.push_back(t);
	_FxCurrent = int(_FxTags.size()) - 1;
}

void GpuSprite_Clear_Fx(void)
{
	_FxCurrent = -1;
}

void GpuSprite_Get_Overlay(GpuSpriteOverlay & out)
{
	out = GpuSpriteOverlay();
	if (_FxCurrent >= 0 && size_t(_FxCurrent) < _FxTags.size() && _FxTags[size_t(_FxCurrent)].Kind == GPU_FX_TIBERIUM) {
		FxTag const & t = _FxTags[size_t(_FxCurrent)];
		out.HordePhase = t.P[0];
		out.HordeTint = t.P[1];
		out.HordeGlow = t.P[2];
	}
	out.Clock = _FxFrame[0];
	out.Night = _FxFrame[1 * 4 + 2];
	out.WaterLine = _WaterLine;
	out.WaterClipCode = _WaterClipCode;
	out.WaterWet = _WaterWet;
	SunShadow::Object_Factor(_SunShade, _ShadowSnowDay, out.SunRgb);
	if (_WxCurrent.active) {
		out.WxActive = true;
		out.WxWet = _WxState[0];
		out.WxRain = _WxState[1];
		out.WxSnow = _WxState[2];
		out.WxDust = _WxState[3];
		out.WxAmbient = _WxState[4];
		out.WxClock = _WxState[5];
		out.WxHeat = _WxCurrent.heat;
		out.WxNoSnow = _WxCurrent.no_snow;
		std::memcpy(out.WxTint, _WxTint, sizeof(out.WxTint));
		if (_WxCurrent.charge >= IonCharge::CHARGE_ONLY) {
			out.WxWet = out.WxRain = out.WxSnow = out.WxDust = 0.0f;
		}
		if (_IonState[0] > 0.0f && _WxCurrent.charge > 1.5f) {
			float const ion_code = (_WxCurrent.charge >= IonCharge::CHARGE_ONLY) ? (_WxCurrent.charge - IonCharge::CHARGE_ONLY) : _WxCurrent.charge;
			if (ion_code > 1.5f) {
				float strength = 0.0f;
				float seed = 0.0f;
				IonCharge::Decode(ion_code, strength, seed);
				out.IonArcLevel = strength * _IonState[1];
				out.IonEdgeLevel = strength * _IonState[3];
				out.IonSeed = seed;
				out.IonSeconds = _IonState[2];
				std::memcpy(out.IonSheen, _IonSheen, sizeof(out.IonSheen));
			}
		}
	}
}

bool GpuSprite_Fx_Frame_Is_Set(void)
{
	return _FxFrameSet;
}

void GpuSprite_Set_Fx_Frame(float const * values)
{
	if (values != nullptr) {
		std::memcpy(_FxFrame, values, sizeof(_FxFrame));
		_FxFrameSet = true;
	}
}

/*
 * Unit shadows from lights (gpusprite.h GpuSprite_Set_Light_Casters): this frame's caster
 * copies, and the run the records being made now carry.
 */
static std::vector<GpuLightCaster> _CastDescs;
static int _CastSetFirst = -1;
static int _CastSetCount = 0;

void GpuSprite_Set_Light_Casters(int count, GpuLightCaster const * casters)
{
	_CastSetFirst = -1;
	_CastSetCount = 0;
	if (count <= 0 || casters == nullptr || int(_CastDescs.size()) + count > GpuLightLook::CAST_MAX) {
		return;
	}
	_CastSetFirst = int(_CastDescs.size());
	_CastDescs.insert(_CastDescs.end(), casters, casters + count);
	_CastSetCount = count;
}

/*
 * Show hidden objects (gpusprite.h GpuSprite_Set_Hidden_Outline / GpuSprite_Add_Ground_Mark,
 * docs/gpu_hidden_objects.md). The overlay code a record or mark carries in its vertices' fourth
 * texcoord (0 = an ordinary sprite): 1 + (house colour as 5:6:5 bits) + fade in 6 bits << 16 +
 * kind << 22 (0 outline of a covered unit, 1 ground mark of an underground unit, 2 move preview
 * ghost). Every part
 * stays an exact integer in a float.
 */
static float _HiddenCode = 0.0f;					// Outline code for the records being made now (0: none).
static bool _HiddenBuried = false;
static bool _MeshTookOutline = false;
struct GpuGroundMark
{
	float X, Y, RX;		// Centre and half width, tactical view pixels.
	float Code;			// Overlay code (kind 1).
	float Clock;		// Game frames, smoothed.
};
static std::vector<GpuGroundMark> _GroundMarks;

static float Hidden_Overlay_Code(int kind, float fade, float r, float g, float b)
{
	auto q = [](float v, int levels) {
		v = (v > 0.0f) ? ((v < 1.0f) ? v : 1.0f) : 0.0f;
		return int(v * float(levels) + 0.5f);
	};
	int const fade6 = q(fade, 63);
	if (fade6 <= 0) {
		return 0.0f;
	}
	int const c565 = (q(r, 31) << 11) | (q(g, 63) << 5) | q(b, 31);
	return float(1 + c565 + (fade6 << 16) + (kind << 22));
}

void GpuSprite_Set_Hidden_Outline(float fade, float r, float g, float b, bool reveal_buried)
{
	_HiddenCode = GpuSprite_Skip_Cpu ? Hidden_Overlay_Code(0, fade, r, g, b) : 0.0f;
	_HiddenBuried = (_HiddenCode > 0.0f) && reveal_buried;
	_MeshTookOutline = false;
}


bool GpuSprite_Hidden_Outline_Buried(void)
{
	return _HiddenCode > 0.0f && _HiddenBuried;
}


float GpuSprite_Mesh_Outline(void)
{
	_MeshTookOutline = true;
	return _HiddenCode;
}


bool GpuSprite_Hidden_Outline_Open(void)
{
	return _HiddenCode > 0.0f;
}

// The line round selected units (gpusprite.h GpuSprite_Set_Select_Outline): overlay code kind 3, 4:4:4 colour and the unit's place in the order << 12.
static float _SelectCode = 0.0f;
static float _SelectRgb[3] = {};
static int _SelectPlace = 0;
static int const SELECT_PLACES = 255;		// The mask's alpha has room for this many.

void GpuSprite_Set_Select_Outline(unsigned rgb)
{
	if (!GpuSprite_Skip_Cpu) {
		return;
	}
	if (++_SelectPlace > SELECT_PLACES) {
		_SelectCode = 0.0f;
		return;
	}
	int c444 = 0;
	for (int i = 0; i < 3; ++i) {
		int const level = (int((rgb >> (16 - 8 * i)) & 0xFFu) + 8) / 17;
		_SelectRgb[i] = float(level) / 15.0f;
		c444 = c444 * 16 + level;
	}
	_SelectCode = float(1 + c444 + (_SelectPlace << 12) + (3 << 22));
}

void GpuSprite_End_Select_Outline(void)
{
	_SelectCode = 0.0f;
}

bool GpuSprite_Select_Overflow(void)
{
	return _SelectPlace > SELECT_PLACES;
}

int GpuSprite_Select_Outline(float rgb[3])
{
	if (_SelectCode <= 0.0f) {
		return 0;
	}
	std::copy(_SelectRgb, _SelectRgb + 3, rgb);
	return _SelectPlace;
}

/*
 * A 3D vehicle stands out from its voxel by some pixels here and there, and writes the nearer depth. The voxel's outline is
 * keyed nearer by this many z units on top of the usual margin, so that the model never counts as what covers it.
 */
static bool _OutlineOnly = false;
static int _OutlineKeyBias = 0;

void GpuSprite_Set_Outline_Only(bool on, int key_bias)
{
	_OutlineOnly = on;
	_OutlineKeyBias = on ? key_bias : 0;
}

// Move preview ghosts (GpuSprite_Set_Ghost): the overlay code (kind 2) of the records being made now, 0 none.
static float _GhostCode = 0.0f;

void GpuSprite_Set_Ghost(float fade, float r, float g, float b)
{
	_GhostCode = GpuSprite_Skip_Cpu ? Hidden_Overlay_Code(2, fade, r, g, b) : 0.0f;
}

bool GpuSprite_Ghost_Open(void)
{
	return _GhostCode > 0.0f;
}

void GpuSprite_Add_Ground_Mark(float x, float y, float rx, float r, float g, float b, float fade, float clock)
{
	if (!GpuSprite_Skip_Cpu || _GroundMarks.size() >= 2048 || rx < 2.0f) {
		return;
	}
	float const code = Hidden_Overlay_Code(1, fade, r, g, b);
	if (code <= 0.0f) {
		return;
	}
	float wrapped = std::fmod(clock, 64.0f);	// The look's every period divides 64 frames.
	if (wrapped < 0.0f) {
		wrapped += 64.0f;
	}
	_GroundMarks.push_back(GpuGroundMark{ x, y, std::floor(rx), code, wrapped });
}

#if OPENTS_GPU_TERRAIN

#include "gpupost.h"

#include "_rect.h"
#include "_surface.h"
#include "_zbuffer.h"
#include "alphalighting.h"
#include "blitter.h"
#include "builtype.h"
#include "compositedirty.h"
#include "convert.h"
#include "daylift.h"
#include "dbgprint.h"
#include "ion.h"
#include "transientbuf.h"
#include "devoptions.h"
#include "draw.h"
#include "gpucompare.h"
#include "gpumesh.h"
#include "gpuvoxel.h"
#include "hdpictures.h"
#include "lightcon.h"
#include "modemaps.h"
#include "observerzoom.h"
#include "scenario.h"
#include "shapeset.h"
#include "shelfpage.h"
#include "signsheetmath.h"
#include "plantmotion.h"
#include "spritefx.h"
#include "florastruct.h"
#include "tibmodels.h"
#include "globals.h"
#include "growthlight.h"
#include "stbuffer.h"
#include "surface.h"
#include "voxtc.h"
#include "waterline.h"
#include "zbuffer.h"
#include "veinramp.h"

#include "tc32/tc_blit.hpp"
#include "tc32/tc_registry.hpp"
#include "tc_engine_glue.h"
#include "tcpage.h"
#include "tc32/tc_read_policy.hpp"
#include "memstats.h"
#include "bgfxhooks.h"
#include "zoomdetail.h"

#include <bgfx/bgfx.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#if defined(_M_X64) || defined(__SSE2__)
#include <emmintrin.h>
#endif

#include "slotorder.h"
#include "lutslots.h"
#include "viewdiag.h"

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
#if __has_include(<dxil/vs_gpusprite.sc.bin.h>)
#include <dxbc/vs_gpusprite.sc.bin.h>
#include <dxbc/fs_gpusprite.sc.bin.h>
#include <dxil/vs_gpusprite.sc.bin.h>
#include <dxil/fs_gpusprite.sc.bin.h>
#include <spirv/vs_gpusprite.sc.bin.h>
#include <spirv/fs_gpusprite.sc.bin.h>
#define OPENTS_GPU_SPRITE_SHADERS 1
#else
#define OPENTS_GPU_SPRITE_SHADERS 0
#endif
#else
#define OPENTS_GPU_SPRITE_SHADERS 0
#endif

extern int Frame;
extern AlphaLightingRemapInitClass AlphaLightingRemapInit;

extern uint16_t GpuTerrain_Reveal_Target(void);
extern bool GpuTerrain_World_Depth_Sampleable(void);
extern bgfx::FrameBufferHandle GpuTerrain_Create_Reveal_Target(bgfx::TextureHandle colour, int w, int h);

namespace {

int const ATLAS_SIZE = 4096;						// One R8 page, kept across frames, emptied when full.
/*
 * (drawer, remap) pairs held at once (LUT_SLOTS, lutslots.h). A record whose pair finds no slot
 * draws from a borrowed one, and its CPU draw was already skipped, so the count must cover the
 * busiest frame: tile drawers are one per exact cell tint (isotype.cpp), so a lit night base at 4K
 * easily used more than 252 (2026-11-15, "vehicles and GUI disappear when scrolling"; 2026-11-27,
 * Dogma Day Afternoon). The 16384-row limit of a Direct3D 11/12 texture caps one column of slots at
 * 252, so the table is several columns wide.
 */
int const BAND_TABLES = 8;						// Band tables (one per drawer level count) held at once.
int const MAX_SPRITES = 98304;					// Four 32-bit indexed vertices each (6x cap).
int const DATA_TEXELS = 16;						// RGBA32F texels of parameters per sprite (the ninth: weather on surfaces; tenth and eleventh: damage look; twelfth: ground apron; thirteenth: x sun shade; fourteenth: waterline, for a TC32 picture the place of its baked maps, for a TC32 shadow its length and rim; fifteenth: an animal's own light; sixteenth: 1x GpuDepth R8 atlas rect & crop offset for opaque TC32 relief micro-normals).
int const DATA_W = 2048;
int const DATA_H = (MAX_SPRITES * DATA_TEXELS + DATA_W - 1) / DATA_W;
int const GPU_SCROLL = 0x8000;					// The terrain pass's fixed z-buffer scroll.
size_t const MAX_PIXEL_BYTES = 96u << 20;		// Copied voxel pixels per frame, transient.
int const COLOUR_MODES = 2;						// 0 parity (565-derived), 1 true colour.
int const TC_SLOTS = 1024;						// Drawers whose TC32 lighting is held at once.
int const TC_LIGHT_ROWS = TC_SLOTS * 2;			// Per slot: house ramp by luma, then the level scales.

enum SpriteKind
{
	KIND_SHAPE,									// Draw_Shape, uncompressed frame.
	KIND_SHAPE_RLE,								// Draw_Shape, RLE frame.
	KIND_BLOCK,									// Blit_Block / Bit_Blit of an 8-bit block (voxels, voxel shadows).
	KIND_VOXEL_RLE,								// RLE_Blit of a cached voxel image.
	KIND_COUNT
};

enum BlendKind
{
	BLEND_OPAQUE,
	BLEND_LUCENT25,								// SHAPE_TRANSLUCENT25: a quarter of the destination kept.
	BLEND_LUCENT50,
	BLEND_LUCENT75,								// SHAPE_TRANSLUCENT75: three quarters of the destination kept.
	BLEND_DARKEN
};

enum NotDrawnReason
{
	ND_NONE,
	ND_ALPHA_WRITER,							// ALPHA_WRITE, ALPHA_WRITE_MULT, ALPHA_BLEND blitters.
	ND_BLITTER,									// Blit_Block blitter not found in its drawer's set.
	ND_SIZE,									// Bit_Blit with differing rectangles (CPU scales nothing, clips oddly).
	ND_EIGHT_BIT,								// 8-bit drawer.
	ND_ZSOURCE,									// Z-shape frame is RLE-compressed.
	ND_PIXELS									// Per-frame pixel copy budget exhausted.
};

/*
 * What one CPU blitter does to a pixel, decoded from the flags exactly as Blitter_From_Flags
 * and RLEBlitter_From_Flags choose.
 */
struct BlitMode
{
	int Blend = BLEND_OPAQUE;
	int DepthMode = 0;							// 0 none, 1 test, 2 test and write.
	int AlphaTest = 0;							// 0 none, 1 alpha buffer zero, 2 nonzero.
	bool Lit = false;
	bool NoTrans = false;						// Index 0 is drawn.
	bool RowLight = false;						// Alpha read once per row at the first pixel.
	bool Warp = false;							// A ...Warp blitter (warp offset is always 0 here).
	int NotDrawn = ND_NONE;
};

struct SpriteRecord
{
	int Kind = KIND_SHAPE;
	ShapeSet const * Shape = nullptr;			// KIND_SHAPE*: the frame.
	int Frame = 0;
	uint32_t PixelOffset = 0;					// KIND_BLOCK / KIND_VOXEL_RLE: pixels in _Pixels.
	int ImageW = 0, ImageH = 0;
	ConvertClass const * Convert = nullptr;
	unsigned char const * Remap = nullptr;
	int X = 0, Y = 0;							// Image top left, tactical pixels.
	int ClipX0 = 0, ClipY0 = 0, ClipX1 = 0, ClipY1 = 0;	// Drawn part, tactical pixels.
	BlitMode Mode;
	int Intensity = 0;
	int Z0 = 0;									// Depth of the first stepped row, GPU domain.
	int F0 = 0, Den = 1, Num = 1, Wrap = 0;		// Row stepping.
	int RowTop = 0;								// First stepped row, tactical.
	int LightX = -1;							// Tactical column the alpha is read at, or -1.
	ShapeSet const * ZShape = nullptr;
	int ZFrame = 0, ZPointX = 0, ZPointY = 0;
	bool Tc32 = false;
	Rect Tc32Rect;								// Where the TC32 frame landed, tactical.
	unsigned int Flags = 0;						// The flags Draw_Shape drew with (TC32 records need them).
	int ZGrad = 0;
	int ZDepth = 0;
	bool Ui = false;							// Recorded inside an interface scope (GpuSprite_Ui_Depth).
	bool ObjLit = false;						// Lit per object (GpuSprite_Set_Object_Light): marks the world alpha.
	float ObjGain[3] = { 0.0f, 0.0f, 0.0f };
	float SunShade = 0.0f;						// GpuSprite_Set_Sun_Shade: share of the colour a cliff's shadow removes.
	float Roof = 0.0f;							// GpuSprite_Set_Roof: tunnel roof code (TunnelRoof::Pack_Code), 0 none.
	int BlockCellsX = -1, BlockCellsY = 0;		// GpuSprite_Set_Block: the size of the block of cells it fills, -1 no tag,
	int BlockX = 0, BlockY = 0;					// the middle of the first cell, or of a tree's image, in the tactical view,
	int BlockZ = 0;								// and the depth offset of what lies on the ground there.
	bool CastSoft = false;						// Made inside GpuSprite_Cast_Shadow_Begin: a darkening record is a structure's cast shadow.
	bool SoftShadow = false;					// A darkening record of the world takes the soft edge (GpuSprite_Set_Cast_Shadows on).
	float ShadowLift = 0.0f;					// GpuSprite_Set_Shadow_Lift: leptons its caster is above the ground.
	float ShadowPull = 0.0f;					// GpuSprite_Set_Shadow_Pull.
	bool FlamesOnly = false;					// GpuSprite_Set_Flames_Only.
	int MixNext = -1;							// GpuSprite_Set_Frame_Mix.
	float MixShare = 0.0f;
	bool AlphaShadow = false;					// GpuSprite_Set_Alpha_Shadow.
	float Glow[4] = { 0.0f, 0.0f, 0.0f, 0.0f };	// GpuSprite_Set_Glow.
	bool ProjShadow = false;					// Projected ground infantry shadow from body frame (Modern HD only).
	ShapeSet const * ProjBodyShape = nullptr;
	int ProjBodyFrame = 0;
	int ProjBodyX = 0;
	int ProjBodyY = 0;
	float ObjDir[4] = { 0.0f, 0.0f, 0.0f, 0.0f };	// GpuSprite_Set_Object_Light_Dir.
	int VoxTcX = 0, VoxTcY = 0;					// True-colour voxel twin on the voxel page (true-colour frames only),
	int VoxTcQuad = -1;							// in this quadrant (-1: none),
	uint32_t VoxTcGeneration = 0;				// placed in this generation of it.
	int GpuVoxJob = -1;							// GPU voxels (gpuvoxel.h): the image is this job's, made on the GPU;
	int GpuVoxSrcX = 0, GpuVoxSrcY = 0;			// its top left in the job's source space.
	bool GpuVoxDepth = false;					// Writes per-pixel depth (gpuvoxel.h GpuVoxel_Set_Depth).
	float WaterLine = 0.0f;						// GpuSprite_Set_Waterline: tactical pixels over the vehicle's base, 0 none.
	float WaterClipCode = 0.0f;					// > 0.5: clips GPU voxel pixels below (WaterClipCode - 10.0) px.
	float WaterWet = 0.0f;						// 0..1: wet hull sheen on marine -> land exit.
	float TibFallout = 0.0f;					// GpuSprite_Set_Tiberium_Fallout: 0..1 Blue-Zone ash/mineral patina.
	float TibBlue = 0.0f;						// 0..1 Vinifera blue-Tiberium species share for patina tinting.
	int TibTop = 0, TibHeight = 0;				// Structure screen row span for vertical patina gradient.

	/*
	 * TC32 frames as the CPU sidecar path draws them (tc_engine_glue.cpp): the frame reduced to
	 * scale 1 by the registry, Bit_Blit at the TC32 crop, TcPlanDraw's blend, depth and light.
	 * Drawn instead of the 8-bit frame in true-colour frames only.
	 */
	tc32::TcSprite const * TcSpritePtr = nullptr;
	tc32::TcFrameRT const * TcFrame = nullptr;
	tc32::TcLight const * TcLight = nullptr;
	int TcX = 0, TcY = 0;						// TC32 image top left, tactical.
	int TcClipX0 = 0, TcClipY0 = 0, TcClipX1 = 0, TcClipY1 = 0;
	int TcBlend = BLEND_OPAQUE;
	int TcDepthMode = 0;
	bool TcLit = false;
	bool TcTheater = false;						// The theatre's own terrain or overlay art (GpuSprite_Set_Theater_Art).
	bool TcLiving = false;
	int TcZ0 = 0, TcF0 = 0, TcDen = 1, TcNum = 1, TcWrap = 0, TcRowTop = 0;

	/*
	 * Stealth (GpuSprite_Tag_Cloak): the image of a cloaked or (de)cloaking object the player may
	 * see, tagged when cloak.cpp has passed every visibility test. Its silhouette refracts the
	 * world in the scene pass: phase, strength, edge highlight, sweep progress.
	 */
	bool Cloak = false;
	float CloakParams[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	int CloakGroup = -1;						// GpuSprite_Begin_Cloak_Group: index in _CloakGroups.

	// Unit shadows from lights (GpuSprite_Set_Light_Casters): a run of _CastDescs.
	int CastFirst = -1;
	int CastCount = 0;

	// Building glow (GpuSprite_Set_Emissive): the building's share of the glow, 0 none.
	float Emis = 0.0f;
	bool DarkLamps = false;
	bool BldAnim = false;						// GpuSprite_Set_Building_Anim: drawn as a building's animation.
	bool SignDefer = false;						// GpuSprite_Set_Sign_Defer: sign panel waiting for its sheet.
	bool SignPaced = false;						// GpuSprite_Set_Sign_Paced: sign panel held off by room hold, paced via side threads.
	int SignNextFrame = -1;						// Next frame in the sign loop to prebuild at 2x while waiting for its sheet.

	// Weather on surfaces (GpuSprite_Set_Weathering): the object's rows, tactical pixels (height <= 0: the image's own).
	bool Weathered = false;
	int WxTop = 0;
	int WxHeight = 0;
	float WxCharge = 1.0f;
	float WxHeat = 0.0f;
	bool WxFlatPad = false;
	bool WxNoSnow = false;
	uint8_t Deck = 0;							// A bridge deck (GpuSprite_Set_Deck).
	bool MirrorOnly = false;					// Drawn only into the mirror target, as it is (GpuSprite_Set_Mirror_Only).

	// Show hidden objects (GpuSprite_Set_Hidden_Outline): the outline code (0 none), see _HiddenCode.
	float HiddenCode = 0.0f;
	bool MeshTookOutline = false;
	// The line round selected units (GpuSprite_Set_Select_Outline): the unit's code (0 none), see _SelectCode.
	float SelectCode = 0.0f;
	// Move preview ghost (GpuSprite_Set_Ghost): drawn only as its overlay copy (HiddenCode kind 2), never in the world.
	bool GhostOnly = false;
	bool OutlineOnly = false;					// Drawn only as its covered/tunnel silhouette (GpuSprite_Set_Outline_Only), never in the world.
	int KeyBias = 0;							// Added to its z depth (GpuSprite_Set_Outline_Only).
	bool CopyOnly = false;						// GhostOnly, but its mirror copy is drawn (GpuSprite_Set_Copy_Only).

	// Sprite effects (GpuSprite_Set_Fx): index in _FxTags, -1 none.
	int FxIndex = -1;

	// Damage look (GpuSprite_Set_Damage): index in _DmgTags, -1 none.
	int DmgIndex = -1;

	// Ground apron (GpuSprite_Set_Apron), image-local: rows ApronRow0 .. ApronRow1, x below ApronX0 + ApronSlope * (row - ApronRow0); ApronKey is the depth key at row 0.
	bool Apron = false;
	int ApronRow0 = 0, ApronRow1 = 0;
	float ApronX0 = 0.0f, ApronSlope = 0.0f;
	int ApronKey = 0;

	// Drawn over a building's body (GpuSprite_Set_Body_Front): that body's record, -1 none.
	int FrontOf = -1;

	// Mirror copy (GpuSprite_Set_Mirror): the tactical row it is turned upside down about, INT_MIN none.
	int MirrorRow = INT_MIN;

	// Drawn as a quad (GpuSprite_Set_Warp): index in _WarpTags, -1 none.
	int WarpIndex = -1;

	// A flier's image (GpuSprite_Set_Air_Cover), and its copy that is drawn only into the fliers' depth.
	bool AirCover = false;
	bool AirOnly = false;
	int AirRow = 0, AirZ = 0, AirPush = 0;
};

/// A tagged image's silhouette, as the scene pass reads it from the atlas (gpupost.h).
struct CloakPrim
{
	int X0, Y0, X1, Y1;		// Quad, view pixels (the image's clip widened by the halo).
	int OX, OY;				// Image top left, view pixels.
	int AX, AY, W, H;		// Its place and size in the 8-bit atlas.
	float Params[4];
};

struct SpriteVertex
{
	float X, Y;
	float LocalX, LocalY, Sprite, Pad;
};

using SpriteBatch = GpuSpriteBatchDesc;

struct AtlasEntry
{
	int X = 0, Y = 0, W = 0, H = 0;
	int Mat = 0;								// Material id of the baked maps placed with these pixels (GpuMaterialLook::MAT_*), 0 none.
	int LowestRow = -1;							// Bottommost row [0, H-1] containing any non-zero pixel (-1 if empty).
	ShelfPage::Place Place;						// It may have been given up since; ask the page (ShelfPage::Use) before drawing from it.
	uint32_t Used = 0;							// Last _EmitSerial that drew or uploaded this entry.
	uint32_t SignKey = 0;						// Non-zero when texels carry SignSheetMath stand-in look (emissive curve + grade compensation).
};

/// The pictures one pass over the records found no place for, each once.
struct MissedPictures
{
	std::unordered_set<void const *> Seen;
	size_t Texels = 0;

	void Add(void const * picture, int w, int h)
	{
		if (Seen.insert(picture).second) {
			Texels += size_t(w + 1) * size_t(h + 1);
		}
	}

	void Clear(void)
	{
		Seen.clear();
		Texels = 0;
	}
};

/*
 * A colour table slot is kept from frame to frame. Its content is the drawer's translators run
 * through the remap. A drawer's tables change only with its ConvertClass::Generation (made,
 * Apply_Tint), so while the slot's drawer keeps the Generation it was verified at, only the house
 * remap is hashed (256 bytes, none without a remap). After GpuSprite_Invalidate (some drawer
 * retinted or freed, a new theatre) the unlit translator, the pointers and the true-colour inputs
 * are checked once more (under 1 KB); the lit rows (up to 32 KB) are hashed again only for a new
 * Generation or when that quick hash changed. The slot is uploaded again only when the full hash
 * differs. A drawer made at a freed one's address has another Generation.
 */
struct LutSlot
{
	ConvertClass const * Convert = nullptr;
	unsigned char const * Remap = nullptr;
	uint64_t QuickHash = 0;
	uint64_t Hash = 0;
	uint64_t ConvertGen = 0;					// The drawer's Generation when the full hash was taken (0: never).
	uint64_t RemapHash = 0;						// Of the 256 remap bytes, 0 without a remap.
	uint64_t InputsHash = 0;					// GpuTerrain_True_Colour_Inputs_Hash in true colour, else 0.
	uint32_t Generation = 0;					// Drawer generation the slot was last checked against.
	uint32_t VerifiedSerial = 0;				// Emit serial the hash was last checked in.
	uint32_t LastUsedSerial = 0;				// Emit serial of the last sprite that used the slot.
};

struct FrameKey
{
	uint8_t const * Data;
	bool Raw;
	bool operator==(FrameKey const &) const = default;
};

struct FrameKeyHash
{
	size_t operator()(FrameKey const & key) const
	{
		return std::hash<uint8_t const *>{}(key.Data) ^ size_t(key.Raw);
	}
};

struct FrameMemo
{
	ShapeSet const * Shape = nullptr;
	int Frame = -1;
	bool Rle = false;
	uint64_t Generation = 0;
	uint32_t Serial = 0;
	AtlasEntry Entry;
};

/*
 * Upload and cache counters, kept apart from FrameStats so a frame that restarts its emit
 * after an atlas reset still counts what it really uploaded.
 */
struct UploadStats
{
	uint32_t AtlasUploads = 0;
	uint64_t AtlasBytes = 0;
	uint32_t LutUploads = 0;
	uint64_t HashedBytes = 0;
	uint32_t AtlasResets = 0;
	uint32_t Frames = 0;
	uint64_t Records = 0;
	uint64_t Drawn = 0;
	/*
	 * Lifetime and loss counters (2026-11-15). Summed over the stats window: records the CPU
	 * skipped but the GPU could not draw (no colour table slot, no atlas place, over the sprite
	 * cap), the most colour table slots one frame used, frames emitted at the end of their own
	 * render and presented later (after the game logic ran), presents that came while a frame
	 * was still being recorded, and drawers whose delete waited for the records using them.
	 */
	uint32_t LostNoTable = 0;
	uint32_t LostNoAtlas = 0;
	uint32_t LostOverflow = 0;
	uint32_t TableForeign = 0;					// Of those, records that found no slot of their own art: drawn with another table.
	uint32_t TableBorrowed = 0;					// Records drawn through the nearest tint's slot: every slot was in use.
	int SlotsPeak = 0;
	uint32_t DeferredPresents = 0;
	uint32_t MidFramePresents = 0;
	uint32_t DeferredDeletes = 0;
	// Records drawn per baked material id (GpuMaterialLook::MAT_*; index 0: no maps), over the window.
	uint64_t MatDrawn[8] = {};
	uint64_t CastSoft = 0;						// Structure shadows drawn as cast shadows.
	uint32_t LutGrown = 0;						// Times a colour table texture was made taller.
	uint32_t MatViewFrames = 0;					// Frames the material view ran.
	uint32_t MatDecalFrames = 0;				// Of those, frames that also ran the decal sub-pass.
};

struct FrameStats
{
	int Recorded[KIND_COUNT] = {};
	int Tc32 = 0;
	int Drawn = 0;
	int Lit = 0;
	int Translucent = 0;
	int Darken = 0;
	int Predator = 0;
	int ZShape = 0;
	int AlphaTest = 0;
	int NoTrans = 0;
	int NotDrawn[ND_PIXELS + 1] = {};
	int NoAtlas = 0;
	int NoTable = 0;
	int Overflow = 0;
	int MatDrawn[8] = {};						// Drawn records by baked material id; [0] none.
	int CastSoft = 0;							// Structure shadows drawn as cast shadows (GpuSprite_Cast_Shadow_Begin).
};

enum class CompareState
{
	Idle,
	Captured,
	Reading
};

bool _Available = false;
bool _InvalidatePending = false;

bgfx::ProgramHandle _Program = BGFX_INVALID_HANDLE;
bgfx::VertexLayout _Layout;
bgfx::UniformHandle _AtlasSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _LightSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _BandSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _LutSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _DataSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SpriteParams = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SpriteLut = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SpriteData = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _Atlas = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _Lut[COLOUR_MODES] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };		// [1] BGRA8 at 8 bits, made on first use.
bgfx::TextureHandle _Band[COLOUR_MODES] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };	// [0] R8 integer bands, [1] R32F unrounded.
bgfx::TextureHandle _Data = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _Staging = BGFX_INVALID_HANDLE;
int _StagingW = 0;
int _StagingH = 0;

ShelfPage _AtlasPage;
MissedPictures _AtlasMissed;
std::unordered_map<uint64_t, AtlasEntry> _ContentCache;	// Content hash -> place in the atlas page.
std::unordered_map<FrameKey, FrameMemo, FrameKeyHash> _FrameMemo;
std::vector<uint8_t> _DecodeScratch;
uint32_t _EmitSerial = 0;
uint32_t _DrawerGeneration = 1;
uint32_t _BuildingZGeneration = 1;			// Bumped by GpuSprite_Invalidate_Building_Z: BUILDNGZ.SHP's frames are placed again.
int _MemoTheater = -2;						// The theatre _FrameMemo was filled in (Scen->Theater; -1 none, -2 not yet).
bool _AtlasOverflow = false;
LutSlot _Slots[COLOUR_MODES][LUT_SLOTS];
int _LastSlot[COLOUR_MODES] = { -1, -1 };
int _LutSlotRows[COLOUR_MODES] = { 0, 0 };		// Rows of slots each mode's table texture holds now (lutslots.h); 0 without a texture.
UploadStats _Uploads;

struct BorrowedSlot
{
	uint32_t Serial = 0;
	int Slot = -1;
};
std::unordered_map<uint64_t, BorrowedSlot> _BorrowedSlots;	// By drawer and remap, for the emit serial it was found in.
int _BandLevels[COLOUR_MODES][BAND_TABLES];

/*
 * Colour mode of the frame being emitted (0 parity, 1 true colour), what the terrain pass asked
 * for, and whether the GPU can hold the true-colour textures at all.
 */
int _Mode = 0;
bool _TrueColourRequested = false;
bool _TrueColourSupported = false;
std::vector<uint32_t> _TrueColourScratch;
uint32_t _TrueColourFallback = 0;				// Slots filled from 565 in true colour (over the stats window).

/*
 * TC32 frames on the GPU: an RGBA8 page and an RG8 page (accent, emissive) at the same places,
 * keyed by the registry's frame (frames are built once and never change), and per drawer its
 * house ramp by luma and level scales (TcLight) in an RGBA32F table. TcLight::generation is
 * process-unique and taken anew whenever the light changes, so a slot is hashed again only then.
 */
struct TcSlot
{
	tc32::TcLight const * Light = nullptr;
	uint64_t LightGen = 0;
	uint64_t Hash = 0;
	uint32_t VerifiedSerial = 0;
	uint32_t LastUsedSerial = 0;
};

bgfx::UniformHandle _TcAtlasSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _TcAuxSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _TcLightSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SpriteTc = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SpriteDir = BGFX_INVALID_HANDLE;		// u_spriteDir: direction-aware light look values.
bgfx::UniformHandle _SpriteWx = BGFX_INVALID_HANDLE;		// u_spriteWx[12]: weather on surfaces (gputerrain.h GpuSurfaceLook).
bgfx::UniformHandle _SpriteHidden = BGFX_INVALID_HANDLE;	// u_spriteHidden[3]: show hidden objects (GpuHiddenLook).
bgfx::UniformHandle _SpriteFx = BGFX_INVALID_HANDLE;		// u_spriteFx[GPU_FX_FRAME_FLOATS / 4]: sprite effects (spritefx.h).
float _FxBaked[GPU_FX_FRAME_FLOATS] = {};					// _FxFrame as it was when the frame was baked.
bool _FxBakedAny = false;									// A record of the baked frame carries an effect.
bgfx::UniformHandle _WorldDepthSampler = BGFX_INVALID_HANDLE;	// s_worldDepth: the world depth, read by the overlay only.
/*
 * Baked material maps (gpumaterial.h, docs/gpu_material_maps.md section 4): an RGBA8 page at the
 * same places as the 8-bit atlas (made only when packs exist), filled whenever pixels are placed
 * (the frame's material texels, or zeros), and the material pass in its own view after the
 * object view, into {G-buffer, world depth}.
 */
bgfx::UniformHandle _MatSampler = BGFX_INVALID_HANDLE;		// s_spriteMat
bgfx::UniformHandle _SpriteMat = BGFX_INVALID_HANDLE;		// u_spriteMat
bgfx::UniformHandle _VoxDepthSampler = BGFX_INVALID_HANDLE;	// s_voxDepth (slot 11: GPU voxel depth page on VoxDepth/overlay/air draws; GpuDepth R8 atlas or _DepthDummy otherwise)
bgfx::TextureHandle _DepthDummy = BGFX_INVALID_HANDLE;		// 1x1 zero R8 fallback when GpuDepth_Atlas_Texture() is invalid.
struct DepthFrameCacheEntry
{
	bool Valid = false;
	GpuDepthFrameInfo Info;
};
std::unordered_map<std::string, DepthFrameCacheEntry> _DepthFrameCache;
bgfx::TextureHandle _MatPage = BGFX_INVALID_HANDLE;
uint8_t const * _PendingMat = nullptr;						// Texels for the next Place_Pixels (w x h, RGBA8), or none.
int _PendingMatW = 0;
int _PendingMatH = 0;
int _PendingMatId = 0;										// Their material id.
bgfx::UniformHandle _SpriteUnit = BGFX_INVALID_HANDLE;		// u_spriteUnit
bgfx::UniformHandle _SpriteSun = BGFX_INVALID_HANDLE;		// u_spriteSun
bgfx::UniformHandle _VoxHiSampler = BGFX_INVALID_HANDLE;	// s_voxHi (gpuvoxel.h GpuVoxel_Hi_Page)
bgfx::UniformHandle _SpriteVoxHi = BGFX_INVALID_HANDLE;		// u_spriteVoxHi
// Tunnel roofs (fs_gpusprite.sc): the terrain's cell light, heights and ambient darkening; its ground field rides on s_worldDepth.
bgfx::UniformHandle _RoofLightSampler = BGFX_INVALID_HANDLE;	// s_roofLight
bgfx::UniformHandle _RoofHeightSampler = BGFX_INVALID_HANDLE;	// s_roofHeight
bgfx::UniformHandle _RoofAoSampler = BGFX_INVALID_HANDLE;		// s_roofAo
bgfx::UniformHandle _SpriteRoof = BGFX_INVALID_HANDLE;			// u_spriteRoof
bgfx::UniformHandle _SpriteRoofSun = BGFX_INVALID_HANDLE;		// u_spriteRoofSun
bgfx::UniformHandle _SpriteRoofClass = BGFX_INVALID_HANDLE;		// u_spriteRoofClass
bgfx::UniformHandle _SpriteRoofLine = BGFX_INVALID_HANDLE;		// u_spriteRoofLine
int _MatGateReason = -1;									// Why the material view last did not run (logged once per change).
int _MatGateLogged = 0;
bgfx::ViewId _MatView = 0;
bool _MatViewSet = false;
std::vector<SpriteVertex> _RevealVerts;
std::vector<SpriteVertex> _HiddenVerts;						// This bake's overlay quads (outlines, ground marks).
std::vector<SpriteVertex> _SelectVerts;						// This bake's selected units' quads, for their mask (GpuSprite_Set_Select_Outline).
float _WxBaked[6] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };	// _WxState as it was when the frame was baked.
float _WxTintBaked[3] = { 1.0f, 1.0f, 1.0f };
bool _WxBakedAny = false;									// A record of the baked frame is weathered.
float _IonBaked[4] = { 0.0f, 0.0f, 0.0f, 0.0f };					// _IonState as it was when the frame was baked.
float _IonSheenBaked[3] = { 0.55f, 0.45f, 1.0f };			// _IonSheen likewise.
bgfx::TextureHandle _TcAtlas = BGFX_INVALID_HANDLE;			// TC32 frames: RGBA8 page plus an RG8 page (accent, emissive), of the same size (tcpage.h).
bgfx::TextureHandle _TcAux = BGFX_INVALID_HANDLE;
int _TcPageSize = TcPage::SIZES[0];

bgfx::TextureHandle _TcLightTex = BGFX_INVALID_HANDLE;
ShelfPage _TcPage;
MissedPictures _TcMissed;
std::unordered_map<tc32::TcFrameRT const *, AtlasEntry> _TcCache;
bool _TcOverflow = false;

/*
 * The pictures a frame places in a page of two textures, on their way to the card. Every texture update costs the renderer a buffer and a copy
 * of its own, many times what the few texels of a picture take, and a page that is filled anew takes thousands of pictures. ShelfPage lays
 * those of about one height side by side, so what is added to a row goes over together.
 */
class PlacedRow
{
public:
	PlacedRow(uint32_t first, uint32_t second) : TexelBytes{ first, second } {}

	/// Room for the texels of a picture placed at x, y: w x h of the first texture and behind them those of the second. The caller fills it.
	uint8_t * Add(bgfx::TextureHandle first, bgfx::TextureHandle second, int x, int y, int w, int h)
	{
		auto run = std::find_if(Runs.begin(), Runs.end(), [y](Run const & r) { return !r.Pictures.empty() && r.Pictures.front().Y == y; });
		if (run != Runs.end() && x != run->Pictures.back().X + run->Pictures.back().W + ShelfPage::PADDING) {
			Send(*run, first, second);		// What lies between is another's.
		}
		if (run == Runs.end()) {
			run = std::find_if(Runs.begin(), Runs.end(), [](Run const & r) { return r.Pictures.empty(); });
		}
		if (run == Runs.end()) {
			run = Runs.begin() + Next;
			Next = (Next + 1) % int(Runs.size());
			Send(*run, first, second);
		}
		std::vector<uint8_t, RawBytes> & texels = run->Texels;
		size_t const at = texels.size();
		texels.resize(at + size_t(w) * size_t(h) * (TexelBytes[0] + TexelBytes[1]));
		run->Pictures.push_back({ x, y, w, h, at });
		return texels.data() + at;
	}

	void Send(bgfx::TextureHandle first, bgfx::TextureHandle second)
	{
		for (Run & run : Runs) {
			Send(run, first, second);
		}
	}

	void Forget(void)
	{
		for (Run & run : Runs) {
			run.Forget();
		}
	}

private:
	struct Picture { int X; int Y; int W; int H; size_t At; };

	// Leaves the bytes a vector grows by as they are.
	struct RawBytes : std::allocator<uint8_t>
	{
		template <class T> struct rebind { using other = std::conditional_t<std::is_same_v<T, uint8_t>, RawBytes, std::allocator<T>>; };
		void construct(uint8_t *) noexcept {}
		void construct(uint8_t * at, uint8_t value) noexcept { *at = value; }
	};

	struct Run
	{
		std::vector<Picture> Pictures;
		std::vector<uint8_t, RawBytes> Texels;

		void Forget(void)
		{
			Pictures.clear();
			Texels.clear();
			// Release burst capacity (e.g. first-zoom Warm_Up) so staging does not stay ~135 MB for the match.
			if (Texels.capacity() > (2u << 20)) {
				std::vector<uint8_t, RawBytes>().swap(Texels);
			}
		}
	};

	void Send(Run & run, bgfx::TextureHandle first, bgfx::TextureHandle second)
	{
		std::vector<Picture> const & Pictures = run.Pictures;
		if (Pictures.empty()) {
			return;
		}
		int const left = Pictures.front().X;
		int const top = Pictures.front().Y;
		int const width = Pictures.back().X + Pictures.back().W - left;
		int height = 0;
		for (Picture const & picture : Pictures) {
			height = std::max(height, picture.H);
		}
		bgfx::TextureHandle const textures[2] = { first, second };
		for (int i = 0; i < 2; ++i) {
			if (!bgfx::isValid(textures[i])) {
				continue;
			}
			size_t const pitch = size_t(width) * TexelBytes[i];
			bgfx::Memory const * const mem = bgfx::alloc(uint32_t(pitch * size_t(height)));
			for (Picture const & picture : Pictures) {
				size_t const line = size_t(picture.W) * TexelBytes[i];
				size_t const gap = (&picture != &Pictures.back()) ? size_t(ShelfPage::PADDING) * TexelBytes[i] : 0u;
				uint8_t const * from = run.Texels.data() + picture.At + (i == 0 ? 0 : size_t(picture.W) * size_t(picture.H) * TexelBytes[0]);
				uint8_t * to = mem->data + size_t(picture.X - left) * TexelBytes[i];
				for (int y = 0; y < picture.H; ++y) {
					std::memcpy(to + size_t(y) * pitch, from + size_t(y) * line, line);
					std::memset(to + size_t(y) * pitch + line, 0, gap);
				}
				for (int y = picture.H; y < height; ++y) {
					std::memset(to + size_t(y) * pitch, 0, line + gap);
				}
			}
			_Uploads.AtlasUploads++;
			_Uploads.AtlasBytes += mem->size;
			FrameProf::Add(FrameProf::S_V_Hd_Kb, mem->size / 1024.0);
			bgfx::updateTexture2D(textures[i], 0, 0, uint16_t(left), uint16_t(top), uint16_t(width), uint16_t(height), mem);
		}
		run.Forget();
	}

	uint32_t TexelBytes[2];
	std::array<Run, 16> Runs;					// One for every height that has come up lately.
	int Next = 0;								// Goes over when a further one is wanted.
};

PlacedRow _PlacedRow(1u, 4u);								// Of _Atlas and _MatPage.
PlacedRow _PlacedTcRow(4u, 2u);								// Of _TcAtlas and _TcAux.

/*
 * What a frame of a further form of a HD picture (tc32::TcRegistry::BindForms) has of its own beside its texels: its baked maps, its foot, trunk
 * and crown. Known by the frame's address, as the texels are.
 */
struct FormFrame
{
	bool Placed = false;						// Maps looked up. The page may have given their place up since.
	AtlasEntry Maps;							// Their place in it, W 0: the pack has none.
	int X = 0, Y = 0;							// Where the frame's crop sits in them.
	bool Measured = false;
	FloraStructure Structure = {};
};
std::unordered_map<tc32::TcFrameRT const *, FormFrame> _FormFrames;
TcSlot _TcSlots[TC_SLOTS];
int _TcDrawn = 0;								// TC32 frames drawn from their own art this frame.

/*
 * Interface layer (gpusprite.h GpuSprite_Ui_Depth): its view, its transparent target of the
 * tactical view's size, and whether the target holds the last drawn frame's interface.
 */
bgfx::ViewId _UiView = 0;
bool _UiViewSet = false;
bgfx::FrameBufferHandle _UiTarget = BGFX_INVALID_HANDLE;
bgfx::FrameBufferHandle _UiReveal = BGFX_INVALID_HANDLE;
int _UiTargetW = 0;
int _UiTargetH = 0;
bool _UiTargetValid = false;
bool _FrameRecorded = false;					// A frame was recorded since the last submit.

// Mirror copies (gpusprite.h GpuSprite_Set_Mirror): their view and target, this bake's quads (indices into _Vertices).
bgfx::ViewId _MirrorView = 0;
bool _MirrorViewSet = false;
bgfx::FrameBufferHandle _MirrorTarget = BGFX_INVALID_HANDLE;
int _MirrorTargetW = 0;
int _MirrorTargetH = 0;
int _MirrorTargetIdle = 0;
bool _MirrorTargetValid = false;
bool _MirrorDeep = false;						// The target has a depth.
bool _MirrorDepthTried = false;
bool _MirrorBridges = false;					// Bridges stand in it (gpumesh.h GpuMesh_Submit_Mirror).
std::vector<uint32_t> _MirrorIndices;
std::vector<uint32_t> _TranslucentIndices;

// The selected units' mask (gpusprite.h GpuSprite_Set_Select_Outline): its view and target, this bake's quads, where a line can lie.
bgfx::ViewId _SelectView = 0;
bool _SelectViewSet = false;
bgfx::FrameBufferHandle _SelectTarget = BGFX_INVALID_HANDLE;
int _SelectTargetW = 0;
int _SelectTargetH = 0;
int _SelectTargetIdle = 0;
bool _SelectValid = false;
GpuSelectMask _SelectMask = {};
std::vector<uint32_t> _SelectIndices;
std::vector<GpuSelectTile> _SelectTiles;
int const SELECT_TILE = 48;						// Tactical pixels a side.
int const SELECT_REACH = 5;						// How far from a unit's box its line can lie.

// The fliers' depth (gpusprite.h GpuSprite_Set_Air_Cover): its view and target, this bake's quads (indices into _Vertices).
bgfx::ViewId _AirView = 0;
bool _AirViewSet = false;
bgfx::FrameBufferHandle _AirTarget = BGFX_INVALID_HANDLE;
int _AirTargetW = 0;
int _AirTargetH = 0;
int _AirTargetIdle = 0;							// Frames since it was last drawn; an unused one is given back.
int const AIR_TARGET_KEPT = 300;
std::vector<uint32_t> _AirIndices;

/*
 * Record lifetime (2026-11-15 crash, exception-20261114-223651). A record holds pointers into
 * the game's data: drawers (ConvertClass), house remaps, shape sets, TC32 frames. Those are only
 * certain to live until the frame that recorded them is finished drawing; the game logic that
 * runs after it may free them (a relight rebuilds every colour scheme's converters, the object
 * tint cache evicts converters), and a present that was held back for pacing used to run from
 * the message pump of the next loop with the old list. So every pointer is resolved ("baked":
 * colour tables, atlas places, vertices, parameters) when the frame's recording ends
 * (GpuSprite_End_Recording), and the later submit only draws the baked buffers. Drawers deleted
 * while the frame is still recording wait in _DeferredDeletes until the bake is done.
 */
bool _Recording = false;						// Between Begin_Frame and End_Recording of a world frame.
bool _RenderEnded = false;						// The render that recorded the frame has returned.
bool _Baked = false;							// _Vertices.. hold the emitted frame, not yet drawn.
bool _BakedCapture = false;
bool _BakedMeshReveal = false;
bool _BakedNewFrame = false;
int _BakedUiBatchStart = -1;
int _BakedW = 0;
int _BakedH = 0;
int _BakedWorldSs = 1;
int _BakeWorldSs = 1;
int _FrameSlotsUsed = 0;
struct DeferredDelete
{
	void (*Fn)(void *);
	void * Ptr;
};
std::vector<DeferredDelete> _DeferredDeletes;

/// <summary>
/// Runs the deletes that waited for the records (GpuSprite_Defer_Delete). Called once nothing
/// can read the records any more: after the bake, and wherever the list is dropped.
/// </summary>
void Run_Deferred_Deletes(void)
{
	if (_DeferredDeletes.empty()) {
		return;
	}
	std::vector<DeferredDelete> list;
	list.swap(_DeferredDeletes);
	for (DeferredDelete const & d : list) {
		d.Fn(d.Ptr);
	}
}

std::vector<SpriteRecord> _Records;
int _LastAnyRecord = -1;						// Index of the record made last (GpuSprite_Tag_Cloak).
std::vector<CloakPrim> _CloakPrims;				// This emit pass's tagged silhouettes.
/// A building's silhouette (GpuSprite_Begin_Cloak_Group): its owner (compared only), params, and
/// at the bake its members (the drawn images' places in the atlas).
struct CloakGroup
{
	void const * Owner = nullptr;
	float Params[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	std::vector<GpuCloakMember> Members;
};
std::vector<CloakGroup> _CloakGroups;
int _OpenCloakGroup = -1;
std::vector<GpuLightCaster> _CastPrims;			// This emit pass's unit shadow outlines (light pass).
std::vector<uint8_t> _Pixels;
std::vector<SpriteVertex> _Vertices;
std::vector<uint32_t> _Indices;
std::vector<SpriteBatch> _Batches;
std::vector<GpuSpriteWorldItem> _WorldItems;
GpuSpriteConsolidateScratch _ConsolidateScratch;
bool _CollectWorldItems = false;
std::vector<float> _DataStaging;
int _LastShapeRecord = -1;
FrameStats _Stats;

CompareState _CompareState = CompareState::Idle;
int _CompareFrame = 0;
int _CompareW = 0;
int _CompareH = 0;
uint32_t _ReadbackReadyFrame = 0;
FrameStats _CompareStats;
std::vector<uint16_t> _CpuRef;
std::vector<uint8_t> _Coverage;					// bit 0 = a drawn sprite, bit 1 = something kept out, bits 2-3 = kind of the last drawn sprite.
std::vector<uint8_t> _Readback;


bgfx::ProgramHandle Create_Program(void)
{
#if OPENTS_GPU_SPRITE_SHADERS
	bgfx::ShaderHandle vsh = BGFX_INVALID_HANDLE;
	bgfx::ShaderHandle fsh = BGFX_INVALID_HANDLE;

	switch (bgfx::getRendererType()) {
		case bgfx::RendererType::Direct3D11:
			vsh = bgfx::createShader(bgfx::makeRef(vs_gpusprite_dxbc, sizeof(vs_gpusprite_dxbc)));
			fsh = bgfx::createShader(bgfx::makeRef(fs_gpusprite_dxbc, sizeof(fs_gpusprite_dxbc)));
			break;

		case bgfx::RendererType::Direct3D12:
			vsh = bgfx::createShader(bgfx::makeRef(vs_gpusprite_dxil, sizeof(vs_gpusprite_dxil)));
			fsh = bgfx::createShader(bgfx::makeRef(fs_gpusprite_dxil, sizeof(fs_gpusprite_dxil)));
			break;

		case bgfx::RendererType::Vulkan:
			vsh = bgfx::createShader(bgfx::makeRef(vs_gpusprite_spv, sizeof(vs_gpusprite_spv)));
			fsh = bgfx::createShader(bgfx::makeRef(fs_gpusprite_spv, sizeof(fs_gpusprite_spv)));
			break;

		default:
			break;
	}

	if (!bgfx::isValid(vsh) || !bgfx::isValid(fsh)) {
		if (bgfx::isValid(vsh)) {
			bgfx::destroy(vsh);
		}
		if (bgfx::isValid(fsh)) {
			bgfx::destroy(fsh);
		}
		return BGFX_INVALID_HANDLE;
	}
	return bgfx::createProgram(vsh, fsh, true);
#else
	return BGFX_INVALID_HANDLE;
#endif
}


/// <summary>
/// Forgets everything placed in the atlas page. The page is kept from frame to frame and gives up what was
/// not drawn for the longest (Tidy_Pages); it is emptied when nothing else makes room for a frame.
/// Entries are keyed by content, so nothing placed can outlive the pixels it was made from.
/// </summary>
void Reset_Atlas(void)
{
	_AtlasPage.Reset();
	_PlacedRow.Forget();
	_ContentCache.clear();
	_FrameMemo.clear();
	for (auto & form : _FormFrames) {
		form.second.Placed = false;
	}
}


void Reset_Lut_Slots_Of_Mode(int mode)
{
	for (int i = 0; i < LUT_SLOTS; ++i) {
		_Slots[mode][i] = LutSlot();
	}
	_LastSlot[mode] = -1;
}


/// <summary>
/// Makes a mode's colour table texture slot_rows rows of slots tall, in place of the one it has. The new texture is
/// empty: the caller fills or forgets the slots. Returns false, with the old texture kept, if it cannot be made.
/// </summary>
bool Create_Lut(int mode, int slot_rows)
{
	uint64_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	bgfx::TextureHandle const made = bgfx::createTexture2D(uint16_t(LUT_WIDTH), uint16_t(Lut_Table_Height(slot_rows)), false, 1, bgfx::TextureFormat::BGRA8, point);
	if (!bgfx::isValid(made)) {
		return false;
	}
	if (bgfx::isValid(_Lut[mode])) {
		bgfx::destroy(_Lut[mode]);
	}
	_Lut[mode] = made;
	_LutSlotRows[mode] = slot_rows;
	return true;
}


void Destroy_Lut(int mode)
{
	if (bgfx::isValid(_Lut[mode])) {
		bgfx::destroy(_Lut[mode]);
	}
	_Lut[mode] = BGFX_INVALID_HANDLE;
	_LutSlotRows[mode] = 0;
}


void Reset_Lut_Slots(void)
{
	for (int mode = 0; mode < COLOUR_MODES; ++mode) {
		Reset_Lut_Slots_Of_Mode(mode);
	}
}


/*
 * A change of zoom wants nearly every HD picture in view at another density. What lies on the page is drawn meanwhile at the density it has, and
 * each picture brings as many of the new ones as cost no hitch. Side threads build them (tc32::TcSprite::Ask).
 */
struct DensityChange
{
	static constexpr size_t PLACED = 1u << 20;		// Texels one picture puts on the page while the change goes on,
	static constexpr size_t BUILT = 512u << 10;		// and those it builds itself, for things of which the page has nothing.
	static constexpr size_t AHEAD = 256u << 10;		// Those it places ahead at rest.
	static constexpr uint32_t LONGEST = 240u;		// Pictures: a page too small for the view would never be done.
	static constexpr double READ_MS = 0.7;			// What one picture spends on the light maps and depths of frames that are not drawn yet.

	int Density = 0;
	bool IsOn = false;
	uint32_t Since = 0;								// _EmitSerial.
	int Waiting = 0;								// Things drawn at another density in this picture.
	size_t Place = 0;								// What is left of PLACED and BUILT in this picture.
	size_t Build = 0;
	bool HasView = false;							// Previous shown view centre (view-jump detection).
	int ViewCx = 0;
	int ViewCy = 0;
};
DensityChange _TcChange;

// The HD pictures drawn from the page so far, and whether their light has a map of its own (Ensure_Tc_Frame, dark).
std::unordered_map<tc32::TcSprite const *, bool> _TcShown;

// What the next change of zoom is likely to want (Place_Ahead).
struct WantedFrame
{
	tc32::TcSprite const * Sprite;
	int Index;
	int Scale;
	bool Place = true;
};
std::vector<WantedFrame> _TcWanted;
std::unordered_set<uintptr_t> _TcRead;	// The frames whose light map and depth were read ahead (Read_Ahead).
size_t _TcWantedAt = 0;
uint32_t _TcWantedSince = 0;
bool _TcHasRoom = false;
bool _TcFirstPicture = false;		// Of a match: it may take longer (Warm_Up).
bool _TcSizeForMatch = false;		// Next Ensure_True_Colour_Resources sizes the page from this map's pictures.
int _TcGrowTarget = 0;				// Deferred page growth waiting for evicted in-use frames to return to RAM.
uint32_t _TcGrowSince = 0;
uint64_t _SignDeferDraws = 0;		// Sprite draws of sign panels waiting for their sheet.

// Temporary 2x stand-in frames placed on _TcPage for signs waiting on their sheet (bounded to ~24 MiB of page space).
struct Sign2xPageEntry
{
	tc32::TcFrameRT const * Frame;
	size_t Texels;
};
std::vector<Sign2xPageEntry> _Sign2xOnPage;
size_t _Sign2xPageTexels = 0;


// A living plant whose frames count for the page's budget (Is_Round_In_Full).
struct PlantRound
{
	uint32_t Drawn;			// _EmitSerial.
	uint64_t Texels;		// Of all its frames, 0 when there was no room for them.
};
std::unordered_map<tc32::TcSprite const *, PlantRound> _PlantRounds;


void Reset_Tc_Atlas(void)
{
	_TcPage.Reset();
	_PlacedTcRow.Forget();
	_TcCache.clear();
	tc32::TcSprite::ClearOnPage();
	_PlantRounds.clear();
	_TcShown.clear();
	_TcWanted.clear();
	_TcWantedAt = 0;
	_TcGrowTarget = 0;
	_Sign2xOnPage.clear();
	_Sign2xPageTexels = 0;
}


void Update_Tc_Page_MemStats(void)
{
	int64_t const side = int64_t(_TcPageSize);
	int64_t const bytes = (bgfx::isValid(_TcAtlas) ? side * side * 4 : 0) + (bgfx::isValid(_TcAux) ? side * side * 2 : 0);
	MemStats::Card[MemStats::SPRITE_PAGE].store(bytes, std::memory_order_relaxed);
}


/// Empties the page of HD pictures and gives it another size. Ensure_True_Colour_Resources makes the textures.
void Resize_Tc_Atlas(int size)
{
	if (size != _TcPageSize) {
		for (bgfx::TextureHandle * const texture : { &_TcAtlas, &_TcAux }) {
			if (bgfx::isValid(*texture)) {
				bgfx::destroy(*texture);
			}
			*texture = BGFX_INVALID_HANDLE;
		}
		DebugString("[GPUSPRITE] The page of HD pictures changes from %d to %d texels a side.\n", _TcPageSize, size);
		_TcPageSize = size;
		_TcPage.Init(size, size);
		Update_Tc_Page_MemStats();
	}
	Reset_Tc_Atlas();
}


/// The card's free memory, -1 if it is not known.
static int64_t Free_Card_Memory(void)
{
	bgfx::Stats const * const stats = bgfx::getStats();
	bool const is_known = stats != nullptr && stats->gpuMemoryMax > 0 && stats->gpuMemoryUsed >= 0;
	return is_known ? std::max<int64_t>(0, stats->gpuMemoryMax - stats->gpuMemoryUsed) : -1;
}


/// The size the page of HD pictures may grow to now, or 0.
int Larger_Tc_Atlas(void)
{
	return TcPage::Larger(_TcPageSize, int(bgfx::getCaps()->limits.maxTextureSize), Free_Card_Memory());
}


void Reset_Tc_Slots(void)
{
	for (int i = 0; i < TC_SLOTS; ++i) {
		_TcSlots[i] = TcSlot();
	}
}


/// Sums the 1x and 2x texels of the map's placed HD pictures (header metadata only, no pixel decode).
static size_t Map_Tc_Demand(void)
{
	if (Scen == nullptr || !GpuTerrain_World_View_Active()) {
		return 0u;
	}
	static constexpr int LOOP_MOST = 64;
	uint64_t demand = 0;
	std::unordered_set<uint64_t> seen;
	size_t shapes = 0;
	size_t frames = 0;
	for (int pass = 0; pass < 2; ++pass) {
		for (int waited = 0; waited < 500 && Tc32_Is_Reading(); ++waited) {
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		if (pass == 1) {
			seen.clear();
			demand = 0;
			shapes = 0;
			frames = 0;
		}
		HdPictures::For_Each_Near(Rect(-1000000, -1000000, 2000000, 2000000), [&](ShapeSet const * shape, int frame, Point2D const &) {
			if (shape == nullptr || frame == tc32::FRAME_1X_ONLY) {
				return;
			}
			int const forms = std::max(1, Tc32_Forms(shape));
			for (int form = 0; form < forms; ++form) {
				Tc32FormScope scope(form);
				tc32::TcSprite const * const sp = Tc32_Draw_Sprite(shape, -1);
				if (sp == nullptr || pass == 0) {
					continue;
				}
				if (!seen.insert((uint64_t(reinterpret_cast<uintptr_t>(sp)) << 12) + uint64_t(frame + 3)).second) {
					continue;
				}
				int const n = int(sp->file.frames.size());
				if (frame < 0 && n > LOOP_MOST) {
					continue;
				}
				int first = 0, last = 0;
				tc32::FrameRange(frame, n, first, last);
				if (first >= last) {
					continue;
				}
				++shapes;
				int const s = std::max(1, int(sp->file.scale));
				for (int idx = first; idx < last; ++idx) {
					tc32::Tc32Frame const & f = sp->file.frames[size_t(idx)];
					if ((f.flags & tc32::FF_PRESENT) == 0 || f.w == 0 || f.h == 0) {
						continue;
					}
					++frames;
					uint64_t const p1 = uint64_t((f.w + s - 1) / s) * uint64_t((f.h + s - 1) / s);
					demand += p1 + ((s >= 2) ? p1 * 4u : 0u);
				}
			}
		});
	}
	if (Tc32_Is_Reading()) {
		DebugString("[GPUSPRITE] map HD pictures: still reading after wait, taking largest page\n");
		return TcPage::UNKNOWN_DEMAND;
	}
	DebugString("[GPUSPRITE] map HD pictures: %zu shapes, %zu frames, %.2fM texels (1x+2x)\n", shapes, frames, double(demand) / 1e6);
	return static_cast<size_t>(demand);
}


/// <summary>
/// Creates the true-colour colour table, band tables and TC32 pages the first time a true-colour
/// frame is emitted. Returns false if the GPU cannot hold them (the frame is drawn in parity).
/// </summary>
bool Ensure_True_Colour_Resources(void)
{
	if (!_TrueColourSupported) {
		return false;
	}
	uint64_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	if (!bgfx::isValid(_Lut[1])) {
		Create_Lut(1, LUT_FIRST_SLOT_ROWS);
		Reset_Lut_Slots_Of_Mode(1);
	}
	if (!bgfx::isValid(_Band[1])) {
		_Band[1] = bgfx::createTexture2D(256, uint16_t(256 * BAND_TABLES), false, 1, bgfx::TextureFormat::R32F, point);
		for (int i = 0; i < BAND_TABLES; ++i) {
			_BandLevels[1][i] = 0;
		}
	}
	if (_TcSizeForMatch && Scen != nullptr && GpuTerrain_World_View_Active()) {
		_TcSizeForMatch = false;
		size_t const demand = Map_Tc_Demand();
		bool const allocated = bgfx::isValid(_TcAtlas) && bgfx::isValid(_TcAux);
		int const want = TcPage::For_Match(demand, int(bgfx::getCaps()->limits.maxTextureSize), Free_Card_Memory(), _TcPageSize, allocated);
		if (want != _TcPageSize) {
			Resize_Tc_Atlas(want);
		}
	}
	if (!bgfx::isValid(_TcAtlas)) {
		_TcAtlas = bgfx::createTexture2D(uint16_t(_TcPageSize), uint16_t(_TcPageSize), false, 1, bgfx::TextureFormat::RGBA8, point);
		Reset_Tc_Atlas();
		Update_Tc_Page_MemStats();
	}
	if (!bgfx::isValid(_TcAux)) {
		_TcAux = bgfx::createTexture2D(uint16_t(_TcPageSize), uint16_t(_TcPageSize), false, 1, bgfx::TextureFormat::RG8, point);
		Reset_Tc_Atlas();
		Update_Tc_Page_MemStats();
	}
	if (!bgfx::isValid(_TcLightTex)) {
		_TcLightTex = bgfx::createTexture2D(256, uint16_t(TC_LIGHT_ROWS), false, 1, bgfx::TextureFormat::RGBA32F, point);
		Reset_Tc_Slots();
	}
	return bgfx::isValid(_Lut[1]) && bgfx::isValid(_Band[1]) && bgfx::isValid(_TcAtlas) && bgfx::isValid(_TcAux) && bgfx::isValid(_TcLightTex);
}


void Voxel_Tc_Release(void);	// True-colour voxel page (below Mark_Coverage).


void Release_True_Colour_Resources(void)
{
	if (bgfx::isValid(_TcAtlas)) {
		DebugString("[TC32_CACHE] END %s\n", tc32::TcSprite::StatsLine().c_str());
	}
	bgfx::TextureHandle * const textures[] = { &_Band[1], &_TcAtlas, &_TcAux, &_TcLightTex };
	for (bgfx::TextureHandle * texture : textures) {
		if (bgfx::isValid(*texture)) {
			bgfx::destroy(*texture);
		}
		*texture = BGFX_INVALID_HANDLE;
	}
	Destroy_Lut(1);
	Reset_Lut_Slots_Of_Mode(1);
	for (int i = 0; i < BAND_TABLES; ++i) {
		_BandLevels[1][i] = 0;
	}
	Resize_Tc_Atlas(TcPage::SIZES[0]);
	Update_Tc_Page_MemStats();
	std::unordered_map<tc32::TcFrameRT const *, AtlasEntry>().swap(_TcCache);
	Reset_Tc_Slots();
	std::vector<uint32_t>().swap(_TrueColourScratch);
	Voxel_Tc_Release();
}


/// <summary>
/// 64-bit hash of a byte run for change detection (not adversarial input): two 32-bit multiply
/// lanes that feed each other (so a change in either half of a word pair reaches both), cheap in
/// a 32-bit build, folded with the length and a seed at the end.
/// </summary>
uint64_t Hash_Bytes(void const * data, size_t size, uint64_t seed)
{
	uint8_t const * p = static_cast<uint8_t const *>(data);
	uint32_t a = uint32_t(seed) ^ 0x9E3779B1u;
	uint32_t b = uint32_t(seed >> 32) ^ 0x85EBCA77u;
	size_t i = 0;
	for (; i + 8 <= size; i += 8) {
		uint32_t w0 = 0;
		uint32_t w1 = 0;
		std::memcpy(&w0, p + i, 4);
		std::memcpy(&w1, p + i + 4, 4);
		a = (a ^ w0) * 0x9E3779B1u;
		a = ((a << 13) | (a >> 19)) + b;
		b = (b ^ w1) * 0x85EBCA77u;
		b = ((b << 17) | (b >> 15)) ^ a;
	}
	uint32_t tail = 0;
	for (int shift = 0; i < size; ++i, shift += 8) {
		tail |= uint32_t(p[i]) << shift;
	}
	a = (a ^ tail ^ uint32_t(size)) * 0xC2B2AE3Du;
	b = (b ^ uint32_t(uint64_t(size) >> 32) ^ (a >> 15)) * 0x27D4EB2Fu;
	a ^= b >> 13;
	b ^= a >> 16;
	a *= 0x165667B1u;
	b *= 0x9E3779B1u;
	_Uploads.HashedBytes += size;
	return (uint64_t(b) << 32) | uint64_t(a);
}


/// <summary>
/// Bytes of an RLE frame: each of its h rows starts with its own length (the two length bytes
/// included), as Decode_Rle walks them.
/// </summary>
size_t Rle_Size(uint8_t const * data, int h)
{
	size_t total = 0;
	for (int y = 0; y < h; ++y) {
		uint16_t len = 0;
		std::memcpy(&len, data + total, sizeof(len));
		if (len < 2) {
			total += sizeof(len);
			break;
		}
		total += len;
	}
	return total;
}


uint64_t Content_Seed(int w, int h, bool rle)
{
	return (uint64_t(uint32_t(w)) << 32) ^ uint64_t(uint32_t(h) << 1) ^ (rle ? 1ull : 0ull);
}


/// <summary>
/// What the blitter chosen for these flags does, following Blitter_From_Flags (rle false) or
/// RLEBlitter_From_Flags (rle true) branch by branch.
/// </summary>
BlitMode Decode_Blitter(unsigned int flags, bool rle)
{
	BlitMode mode;
	bool const zwrite = (flags & SHAPE_ZWRITE) != 0;
	bool const zread = (flags & (SHAPE_ZREAD | SHAPE_ZGRAD)) != 0;
	bool const alpha = (flags & SHAPE_ALPHA) != 0;
	mode.DepthMode = zwrite ? 2 : (zread ? 1 : 0);

	/*
	 * Remap wins over everything else and is always opaque. The uncompressed remap + alpha +
	 * z-write blitter never advances its alpha pointer, so it lights a whole row with the
	 * alpha under the row's first pixel.
	 */
	if (flags & SHAPE_REMAP) {
		mode.Lit = alpha;
		mode.RowLight = !rle && zwrite && alpha;
		return mode;
	}

	/*
	 * Translucency next. The Warp blitters (PREDATOR with a z read) read the destination at
	 * dest[warp_offset], but Bit_Blit and RLE_Blit never pass a warp offset (Bit_Blit leaves it
	 * at its default of 0, RLE_Blit passes 0), so they draw exactly as the plain z-read ones.
	 * Only the uncompressed 50 and 75 blitters without z or alpha test the alpha buffer.
	 */
	unsigned int const lucent = flags & SHAPE_TRANSLUCENT75;
	if (lucent != 0) {
		if (lucent == SHAPE_TRANSLUCENT25) {
			mode.Blend = BLEND_LUCENT25;
		} else if (lucent == SHAPE_TRANSLUCENT50) {
			mode.Blend = BLEND_LUCENT50;
		} else {
			mode.Blend = BLEND_LUCENT75;
		}
		mode.Lit = alpha;
		mode.Warp = !zwrite && zread && (flags & SHAPE_PREDATOR) != 0;
		if (!rle && !zwrite && !zread && !alpha && lucent != SHAPE_TRANSLUCENT25) {
			if (flags & SHAPE_ZERO_ALPHA) {
				mode.AlphaTest = 1;
			} else if (flags & SHAPE_NONZERO_ALPHA) {
				mode.AlphaTest = 2;
			}
		}
		return mode;
	}

	if (flags & SHAPE_DARKEN) {
		mode.Blend = BLEND_DARKEN;
		return mode;
	}

	/*
	 * NOTRANS only draws index 0 in the uncompressed blitters without depth (PlainXlat and
	 * PlainXlatAlpha); with depth, and in every RLE blitter, it is the transparent one.
	 */
	mode.Lit = alpha;
	if (flags & SHAPE_NOTRANS) {
		mode.NoTrans = !rle && !zwrite && !zread;
		return mode;
	}

	if (!rle && !zwrite && !zread && (flags & (SHAPE_ALPHA_WRITE | SHAPE_ALPHA_WRITE_MULT | SHAPE_ALPHA_BLEND)) != 0) {
		mode.Lit = false;
		mode.NotDrawn = ND_ALPHA_WRITER;
	}
	return mode;
}


/// <summary>
/// Finds a flag set that makes the drawer hand out this very blitter. Any such set selects
/// the same blitter object, so it decodes to the same per-pixel behaviour.
/// </summary>
bool Find_Flags(ConvertClass const & convert, Blitter const * blitter, unsigned int & out)
{
	static unsigned int const bases[] = { SHAPE_NORMAL, SHAPE_REMAP, SHAPE_TRANSLUCENT25, SHAPE_TRANSLUCENT50, SHAPE_TRANSLUCENT75, SHAPE_DARKEN, SHAPE_NOTRANS };
	static unsigned int const depths[] = { 0, SHAPE_ZGRAD, SHAPE_ZWRITE };
	static unsigned int const extras[] = {
		0, SHAPE_ALPHA, SHAPE_PREDATOR, SHAPE_ALPHA | SHAPE_PREDATOR, SHAPE_ZERO_ALPHA, SHAPE_NONZERO_ALPHA,
		SHAPE_ALPHA_WRITE, SHAPE_ALPHA_WRITE_MULT, SHAPE_ALPHA_BLEND
	};

	if (blitter == nullptr) {
		return false;
	}
	for (unsigned int base : bases) {
		for (unsigned int depth : depths) {
			for (unsigned int extra : extras) {
				unsigned int const flags = base | depth | extra;
				if (convert.Blitter_From_Flags(ShapeFlags_Type(flags)) == blitter) {
					out = flags;
					return true;
				}
			}
		}
	}
	return false;
}


/// <summary>
/// Clips a destination and source rectangle pair the way Blit_Clip does when both have the
/// same size: against the window's width and height (the rectangles are window relative),
/// then against the source window.
/// </summary>
bool Clip_Pair(Rect & drect, Rect const & dwindow, Rect & srect, Rect const & swindow)
{
	if (drect.X < 0) {
		srect.X -= drect.X;
		srect.Width += drect.X;
		drect.Width += drect.X;
		drect.X = 0;
	}
	if (drect.Y < 0) {
		srect.Y -= drect.Y;
		srect.Height += drect.Y;
		drect.Height += drect.Y;
		drect.Y = 0;
	}
	int spill = (drect.X + drect.Width) - dwindow.Width;
	if (spill > 0) {
		srect.Width -= spill;
		drect.Width -= spill;
	}
	spill = (drect.Y + drect.Height) - dwindow.Height;
	if (spill > 0) {
		srect.Height -= spill;
		drect.Height -= spill;
	}
	if (srect.X < 0) {
		drect.X -= srect.X;
		srect.Width += srect.X;
		drect.Width += srect.X;
		srect.X = 0;
	}
	if (srect.Y < 0) {
		drect.Y -= srect.Y;
		srect.Height += srect.Y;
		drect.Height += srect.Y;
		srect.Y = 0;
	}
	spill = (srect.X + srect.Width) - swindow.Width;
	if (spill > 0) {
		srect.Width -= spill;
		drect.Width -= spill;
	}
	spill = (srect.Y + srect.Height) - swindow.Height;
	if (spill > 0) {
		srect.Height -= spill;
		drect.Height -= spill;
	}
	return drect.Is_Valid() && srect.Is_Valid();
}


/// <summary>
/// Sets the first visible row's depth and stepping in the terrain pass's depth domain.
/// Upright sprites keep their original foot when the viewport clips their bottom edge.
/// </summary>
void Compute_Depth(SpriteRecord & rec, int zgrad, int zdepth, int top_abs, int bottom_abs, bool rle, bool zshape)
{
	ZGradStruct const & grad = ZGradients[(zgrad >= 0 && zgrad < ZGRAD_COUNT) ? zgrad : 0];
	int scroll = GPU_SCROLL;
	int bounds_y = TacticalRect.Y;
	if (DepthBuffer != nullptr) {
		scroll = DepthBuffer->Get_Scroll();
		bounds_y = DepthBuffer->Get_Bounds().Y;
	}
	auto const scroll_delta = [&](int abs_y) {
		return int((unsigned short)(scroll - (abs_y - bounds_y)));
	};

	int z = 0;
	int fraction = 0;
	bool step = true;
	if (grad.IsTopDown) {
		z = scroll_delta(top_abs) + zdepth;
		if (grad.LineIncrement != 0) {
			z = (z / grad.LineIncrement) * grad.LineIncrement;
		}
		step = !(rle && zshape);
	} else if (rle && zshape) {
		z = scroll_delta(bottom_abs - 1) + zdepth;
		step = false;
	} else {
		int ratio = (grad.StepDenominator != 0) ? (grad.StepNumerator / grad.StepDenominator) : 1;
		if (ratio == 0) {
			ratio = 1;
		}
		int const span = bottom_abs - top_abs;
		z = scroll_delta(bottom_abs - 1) + zdepth;
		z = (z / ratio) * ratio;
		z -= span / ratio;
		fraction = grad.StepNumerator - span % ratio;
		if (fraction == grad.StepNumerator) {
			fraction = 0;
			z += grad.WrapIncrement;
		}
	}

	/*
	 * The CPU value is ScrollOffset - (row - bounds) based; the terrain pass uses
	 * GPU_SCROLL - tactical row. Both are the same row term, so only the constant moves.
	 */
	rec.Z0 = z - scroll + GPU_SCROLL - bounds_y + TacticalRect.Y;
	rec.RowTop = top_abs - TacticalRect.Y;
	rec.F0 = 0;
	rec.Den = 1;
	rec.Num = 1;
	rec.Wrap = 0;
	if (step) {
		rec.Wrap = grad.WrapIncrement;
		if (grad.StepDenominator != grad.StepNumerator && grad.StepNumerator > 0 && grad.StepDenominator > 0) {
			rec.F0 = fraction;
			rec.Den = grad.StepDenominator;
			rec.Num = grad.StepNumerator;
		}
	}
}


/// <summary>
/// Expands RLE rows (each starting with its own length in bytes, the two length bytes
/// included; a zero byte is followed by a count of transparent pixels) into w x h pixels.
/// </summary>
void Decode_Rle(uint8_t const * data, int w, int h, uint8_t * dst)
{
	std::memset(dst, 0, size_t(w) * size_t(h));
	uint8_t const * line = data;
	for (int y = 0; y < h; ++y) {
		uint16_t len = 0;
		std::memcpy(&len, line, sizeof(len));
		if (len < 2) {
			break;
		}
		uint8_t const * p = line + 2;
		uint8_t const * const end = line + len;
		uint8_t * const row = dst + size_t(y) * size_t(w);
		int x = 0;
		while (p < end && x < w) {
			uint8_t const value = *p++;
			if (value == 0) {
				if (p >= end) {
					break;
				}
				x += *p++;
			} else {
				row[x++] = value;
			}
		}
		line += len;
	}
}


/// <summary>
/// Places w x h pixels in the atlas page (kept across frames). When the page is full the
/// overflow flag is raised, and Bake_Records makes room and emits the frame again.
/// The texels go to the card with those placed beside them (PlacedRow), and an image is placed once and reused
/// rather than every frame: in bgfx's Direct3D 12 renderer every update creates its own upload resource.
/// </summary>
/// <param name="image">Tells the images of a frame apart; not read.</param>
bool Place_Pixels(uint8_t const * pixels, int w, int h, void const * image, AtlasEntry & out)
{
	int ax = 0;
	int ay = 0;
	if (w <= 0 || h <= 0) {
		return false;
	}
	if (!_AtlasPage.Add(w, h, _EmitSerial, ax, ay, out.Place)) {
		if (w <= ATLAS_SIZE && h <= ATLAS_SIZE) {
			_AtlasOverflow = true;
			_AtlasMissed.Add(image, w, h);
		}
		return false;
	}
	size_t const count = size_t(w) * size_t(h);
	uint8_t * const room = _PlacedRow.Add(_Atlas, _MatPage, ax, ay, w, h);
	std::memcpy(room, pixels, count);
	out.Mat = 0;
	// The material texels at the same place (zeros when the pixels have none, so a reused
	// place never keeps another image's material).
	if (bgfx::isValid(_MatPage) && _PendingMat != nullptr && _PendingMatW == w && _PendingMatH == h) {
		std::memcpy(room + count, _PendingMat, count * 4u);
		out.Mat = _PendingMatId & 7;
	} else {
		std::memset(room + count, 0, count * 4u);
	}
	out.X = ax;
	out.Y = ay;
	out.W = w;
	out.H = h;
	int lowest_row = -1;
	for (int y = h - 1; y >= 0; --y) {
		uint8_t const * row = pixels + size_t(y) * size_t(w);
		for (int x = 0; x < w; ++x) {
			if (row[x] != 0) {
				lowest_row = y;
				break;
			}
		}
		if (lowest_row >= 0) {
			break;
		}
	}
	out.LowestRow = lowest_row;
	return true;
}


/// <summary>
/// Finds w x h pixels (already hashed with Content_Seed) in the atlas page, placing them the
/// first time they are seen.
/// </summary>
bool Ensure_Content(uint64_t hash, uint8_t const * pixels, int w, int h, AtlasEntry & out)
{
	auto const it = _ContentCache.find(hash);
	if (it != _ContentCache.end() && it->second.W == w && it->second.H == h && _AtlasPage.Use(it->second.Place, _EmitSerial)) {
		out = it->second;
		return true;
	}
	if (!Place_Pixels(pixels, w, h, pixels, out)) {
		return false;
	}
	_ContentCache[hash] = out;
	return true;
}


/// <summary>
/// Finds a shape frame in the atlas page, placing it the first time its content is seen. raw
/// uploads the frame bytes as they are, which is how Draw_Shape reads a z-shape frame (it is
/// refused when RLE-compressed, since the CPU would then read compressed bytes as depths).
/// </summary>
bool Ensure_Frame(ShapeSet const * shape, int frame, bool raw, AtlasEntry & out, bool require_mat = false)
{
	Rect const rect = shape->Get_Rect(frame);
	uint8_t const * data = static_cast<uint8_t const *>(shape->Get_Data(frame));
	int const w = rect.Width;
	int const h = rect.Height;
	if (data == nullptr || w <= 0 || h <= 0 || w > ATLAS_SIZE || h > ATLAS_SIZE) {
		return false;
	}
	bool const rle = shape->Is_RLE_Compressed(frame);
	if (rle && raw) return false;
	if (_FrameMemo.size() > 65536) _FrameMemo.clear();

	// Fetch_Z_Data biases a private copy of BUILDNGZ.SHP once per theatre (GpuSprite_Invalidate_Building_Z).
	uint64_t const generation = raw && shape == BuildingTypeClass::BuildingZShape
		? (uint64_t(1) << 63) | _BuildingZGeneration : tc32::TcRegistry::Instance().ShapeGeneration(shape);
	auto const memo_it = _FrameMemo.find({data, raw});
	if (memo_it != _FrameMemo.end()) {
		FrameMemo const & memo = memo_it->second;
		if (memo.Shape == shape && memo.Frame == frame && memo.Rle == rle && memo.Entry.W == w && memo.Entry.H == h
			&& memo.Generation == generation && (generation != 0 || memo.Serial == _EmitSerial) && _AtlasPage.Use(memo.Entry.Place, _EmitSerial)) {
			if (require_mat && memo.Entry.Mat == GpuMaterialLook::MAT_NONE) {
				return false;
			}
			out = memo.Entry;
			return true;
		}
	}

	uint64_t mat_key = 0;
	if (bgfx::isValid(_MatPage) && !raw) {
		GpuMaterial_Has_Frame(shape, frame, &mat_key);
	}
	if (require_mat && mat_key == 0) {
		return false;
	}

	size_t const bytes = rle ? Rle_Size(data, h) : size_t(w) * size_t(h);
	uint64_t const seed = Content_Seed(w, h, rle) ^ (mat_key * 0x9E3779B97F4A7C15ull);
	uint64_t const hash = Hash_Bytes(data, bytes, seed);
	auto const it = _ContentCache.find(hash);
	if (it != _ContentCache.end() && it->second.W == w && it->second.H == h && _AtlasPage.Use(it->second.Place, _EmitSerial)) {
		if (require_mat && it->second.Mat == GpuMaterialLook::MAT_NONE) {
			return false;
		}
		out = it->second;
		_FrameMemo[{data, raw}] = {shape, frame, rle, generation, _EmitSerial, out};
		return true;
	}

	// Baked material of this frame, placed with its pixels (a raw z-shape read has none).
	GpuMaterialFrame mat;
	_PendingMat = nullptr;
	if (mat_key != 0 && GpuMaterial_Find_Frame(shape, frame, mat)
		&& mat.X == rect.X && mat.Y == rect.Y && mat.W == w && mat.H == h) {
		_PendingMat = mat.Texels;
		_PendingMatW = w;
		_PendingMatH = h;
		_PendingMatId = mat.Category;
	}
	if (require_mat && (_PendingMat == nullptr || (_PendingMatId & 7) == GpuMaterialLook::MAT_NONE)) {
		_PendingMat = nullptr;
		return false;
	}
	bool ok = false;
	if (rle) {
		_DecodeScratch.resize(size_t(w) * size_t(h));
		Decode_Rle(data, w, h, _DecodeScratch.data());
		ok = Place_Pixels(_DecodeScratch.data(), w, h, data, out);
	} else {
		ok = Place_Pixels(data, w, h, data, out);
	}
	_PendingMat = nullptr;
	if (!ok) return false;
	_ContentCache[hash] = out;
	_FrameMemo[{data, raw}] = {shape, frame, rle, generation, _EmitSerial, out};
	return true;
}


/// <summary>
/// Writes a slot's 64 lit rows and its unlit row, remap baked in.
/// </summary>
void Fill_Slot(int slot, ConvertClass const * convert, uint16_t const * plain, uint16_t const * lit, int levels, unsigned char const * remap)
{
	bgfx::Memory const * mem = bgfx::alloc(256u * uint32_t(LUT_ROWS) * 4u);
	uint32_t * dst = reinterpret_cast<uint32_t *>(mem->data);

	/*
	 * True colour: the drawer's whole table at 8 bits per channel. The unlit row is the
	 * translator's own row (Translator points at level (levels - 1) / 2 of the table); if it
	 * does not, or the table cannot be rebuilt exactly, the 565 values are used as in parity.
	 */
	bool true_colour = false;
	if (_Mode == 1 && lit != nullptr) {
		int const all = convert->Intensity_Levels();
		int const mid = (all - 1) >> 1;
		if (all >= 1 && all <= 256 && plain == lit + size_t(mid) * 256u) {
			_TrueColourScratch.resize(size_t(all) * 256u);
			true_colour = GpuTerrain_Build_True_Colour_Table(convert, all, _TrueColourScratch.data());
			if (true_colour) {
				uint32_t const * table = _TrueColourScratch.data();
				for (int row = 0; row < LUT_ROWS; ++row) {
					uint32_t const * src = table + size_t((row < levels) ? row : mid) * 256u;
					for (int i = 0; i < 256; ++i) {
						int const idx = (remap != nullptr) ? remap[i] : i;
						dst[row * 256 + i] = src[idx];
					}
				}
			}
		}
		if (!true_colour) {
			_TrueColourFallback++;
		}
	}

	if (!true_colour) {
		for (int row = 0; row < LUT_ROWS; ++row) {
			uint16_t const * src = (row < levels) ? (lit + size_t(row) * 256u) : plain;
			for (int i = 0; i < 256; ++i) {
				int const idx = (remap != nullptr) ? remap[i] : i;
				dst[row * 256 + i] = GpuTerrain_Rgb565_To_Bgra8(src[idx]);
			}
		}
	}
	bgfx::updateTexture2D(_Lut[_Mode], 0, 0, uint16_t(Lut_Slot_Column(slot) * 256), uint16_t(Lut_Slot_Row(slot)), 256, uint16_t(LUT_ROWS), mem);
	_Uploads.LutUploads++;
}


/// <summary>
/// Makes the colour table of the mode being emitted taller (lutslots.h). The texture is new, so the tables this
/// frame's sprites already use are written again and every other slot is emptied: its table is filled again when a
/// sprite next asks for it. Slot numbers and codes stay as they are. Returns false if the table is whole or the
/// texture cannot be made; nothing changes then.
/// </summary>
bool Grow_Lut(void)
{
	int const rows = Lut_Grown_Slot_Rows(_LutSlotRows[_Mode]);
	if (rows <= _LutSlotRows[_Mode]) {
		return false;
	}
	int const held = Lut_Slots_Held(_LutSlotRows[_Mode]);
	if (!Create_Lut(_Mode, rows)) {
		return false;
	}
	LutSlot * const slots = _Slots[_Mode];
	for (int i = 0; i < held; ++i) {
		LutSlot & slot = slots[i];
		if (slot.Convert == nullptr) {
			continue;
		}
		uint16_t const * const plain = (slot.LastUsedSerial == _EmitSerial) ? static_cast<uint16_t const *>(slot.Convert->Plain_Translator()) : nullptr;
		if (plain == nullptr) {
			slot = LutSlot();
			continue;
		}
		uint16_t const * const lit = static_cast<uint16_t const *>(slot.Convert->Intensity_Translator());
		int const levels = (lit != nullptr) ? std::clamp(slot.Convert->Intensity_Levels(), 0, LUT_BANDS) : 0;
		Fill_Slot(i, slot.Convert, plain, lit, levels, slot.Remap);
	}
	_Uploads.LutGrown++;
	DebugString("[GPUSPRITE] colour table (%s) grown to %d slots, %d x %d texels (%d MB)\n", (_Mode == 1) ? "true colour" : "parity",
		Lut_Slots_Held(rows), LUT_WIDTH, Lut_Table_Height(rows), int((int64_t(LUT_WIDTH) * Lut_Table_Height(rows) * 4) >> 20));
	return true;
}


/// <summary>
/// Returns a slot this frame already uses for a drawer that found every slot in use: the same art,
/// remap and level count under the nearest tint, failing that any slot of the same remap, failing
/// that any slot at all, so its sprites draw mistinted rather than not at all. Returns -1 only when
/// the frame uses no slot.
/// </summary>
int Borrow_Slot(ConvertClass const * convert, unsigned char const * remap)
{
	uint64_t const key = (uint64_t(reinterpret_cast<uintptr_t>(convert)) << 32) ^ uint64_t(reinterpret_cast<uintptr_t>(remap));
	auto const it = _BorrowedSlots.find(key);
	if (it != _BorrowedSlots.end() && it->second.Serial == _EmitSerial) {
		return it->second.Slot;
	}

	/*
	 * Never leave a record without a table: the nearest tint of the same art and house remap, else
	 * any slot of the same house remap, else any slot this frame uses.
	 */
	static std::vector<LutCandidate> candidates;
	candidates.clear();
	LightConvertClass const * const want = convert->As_Light_Convert();
	{
		auto const tint = [](LightConvertClass const * light, int & r, int & g, int & b) {
			r = light->UseIonLighting ? light->IonRedTint : light->NormalRedTint;
			g = light->UseIonLighting ? light->IonGreenTint : light->NormalGreenTint;
			b = light->UseIonLighting ? light->IonBlueTint : light->NormalBlueTint;
		};
		int wr = 0;
		int wg = 0;
		int wb = 0;
		bool const * want_mask = nullptr;
		if (want != nullptr) {
			tint(want, wr, wg, wb);
			want_mask = want->Get_Tint_Mask();
		}

		LutSlot const * const slots = _Slots[_Mode];
		int const held = Lut_Slots_Held(_LutSlotRows[_Mode]);
		for (int i = 0; i < held; ++i) {
			LutSlot const & slot = slots[i];
			if (slot.Convert == nullptr || slot.LastUsedSerial != _EmitSerial) {
				continue;
			}
			LutCandidate candidate = { i, (slot.Remap == remap) ? 1 : 2, 0 };
			LightConvertClass const * const have = slot.Convert->As_Light_Convert();
			if (want != nullptr && have != nullptr && slot.Remap == remap && &have->Get_Art_Palette() == &want->Get_Art_Palette() && have->Intensity_Levels() == want->Intensity_Levels()) {
				bool const * const have_mask = have->Get_Tint_Mask();
				if (have_mask == want_mask || (have_mask != nullptr && want_mask != nullptr && std::memcmp(have_mask, want_mask, 256u * sizeof(bool)) == 0)) {
					int hr = 0;
					int hg = 0;
					int hb = 0;
					tint(have, hr, hg, hb);
					int64_t const dr = hr - wr;
					int64_t const dg = hg - wg;
					int64_t const db = hb - wb;
					candidate.Tier = 0;
					candidate.Distance = dr * dr + dg * dg + db * db;
				}
			}
			candidates.push_back(candidate);
		}
	}
	int const best = Lut_Pick_Fallback(candidates);
	for (LutCandidate const & candidate : candidates) {
		if (candidate.Slot == best && candidate.Tier != 0) {
			_Uploads.TableForeign++;
			break;
		}
	}

	BorrowedSlot & memo = _BorrowedSlots[key];
	memo.Serial = _EmitSerial;
	memo.Slot = best;
	return best;
}


/// <summary>
/// Finds the colour table slot for a drawer and house remap. Slots are kept across frames and
/// checked once per frame (see LutSlot); a new pair takes an empty slot, else the slot least
/// recently used by an earlier frame. Returns -1 when every slot is used by this frame.
/// </summary>
int Ensure_Slot(ConvertClass const * convert, unsigned char const * remap)
{
	// Each colour mode has its own slots (and texture): a slot only ever holds its mode's table.
	LutSlot * const slots = _Slots[_Mode];
	int & last_slot = _LastSlot[_Mode];
	int const held = Lut_Slots_Held(_LutSlotRows[_Mode]);	// No slot past it holds a table.

	int found = -1;
	if (last_slot >= 0 && slots[last_slot].Convert == convert && slots[last_slot].Remap == remap) {
		found = last_slot;
	} else {
		for (int i = 0; i < held; ++i) {
			if (slots[i].Convert == convert && slots[i].Remap == remap) {
				found = i;
				break;
			}
		}
	}
	if (found >= 0 && slots[found].VerifiedSerial == _EmitSerial) {
		slots[found].LastUsedSerial = _EmitSerial;
		last_slot = found;
		return found;
	}

	uint16_t const * plain = static_cast<uint16_t const *>(convert->Plain_Translator());
	if (plain == nullptr) {
		return -1;
	}
	uint16_t const * lit = static_cast<uint16_t const *>(convert->Intensity_Translator());
	int const levels = (lit != nullptr) ? std::clamp(convert->Intensity_Levels(), 0, LUT_BANDS) : 0;

	/*
	 * The slot's drawer still has the Generation its tables were hashed at: its rows and its
	 * true-colour inputs are as they were (they only change through Apply_Tint, which takes a new
	 * one). Only the house remap, which the slot does not own, is compared every frame. A drawer
	 * generation bump since (another drawer retinted or freed, a new theatre) has the unlit row,
	 * the pointers and the true-colour inputs checked once; the lit rows are left alone.
	 */
	uint64_t const remap_hash = (remap != nullptr) ? Hash_Bytes(remap, 256u, 0) : 0;
	uintptr_t const pointers[3] = { reinterpret_cast<uintptr_t>(plain), reinterpret_cast<uintptr_t>(lit), uintptr_t(levels) };
	auto const quick_hash = [&](void) {
		uint64_t quick = Hash_Bytes(plain, 256u * sizeof(uint16_t), uint64_t(uint32_t(levels)));
		quick = Hash_Bytes(pointers, sizeof(pointers), quick);
		if (remap != nullptr) {
			quick = Hash_Bytes(remap, 256u, quick);
		}
		return quick;
	};
	auto const inputs_hash = [&](void) -> uint64_t {
		return (_Mode == 1) ? GpuTerrain_True_Colour_Inputs_Hash(convert) : 0;
	};
	if (found >= 0) {
		LutSlot & slot = slots[found];
		if (convert->Generation != 0 && slot.ConvertGen == convert->Generation && slot.VerifiedSerial != 0 && slot.RemapHash == remap_hash) {
			bool same = true;
			if (slot.Generation != _DrawerGeneration) {
				same = quick_hash() == slot.QuickHash && inputs_hash() == slot.InputsHash;
			}
			if (same) {
				slot.Generation = _DrawerGeneration;
				slot.VerifiedSerial = _EmitSerial;
				++_FrameSlotsUsed;
				slot.LastUsedSerial = _EmitSerial;
				last_slot = found;
				return found;
			}
		}
	}

	uint64_t const quick = quick_hash();
	/*
	 * A true-colour slot also depends on what the 565 table was truncated from (palette, tint
	 * mask, level scales). Those only change through Apply_Tint, which takes a new Generation, so
	 * they are hashed with the lit rows, not on every frame.
	 */
	auto const full_hash = [&](uint64_t inputs) {
		uint64_t full = (levels > 0) ? Hash_Bytes(lit, size_t(levels) * 256u * sizeof(uint16_t), quick) : quick;
		if (_Mode == 1) {
			full = Hash_Bytes(&inputs, sizeof(inputs), full);
		}
		return full;
	};

	if (found >= 0) {
		LutSlot & slot = slots[found];
		if (slot.QuickHash != quick || slot.Generation != _DrawerGeneration || slot.ConvertGen != convert->Generation || slot.RemapHash != remap_hash) {
			uint64_t const inputs = inputs_hash();
			uint64_t const full = full_hash(inputs);
			if (full != slot.Hash) {
				Fill_Slot(found, convert, plain, lit, levels, remap);
			}
			slot.QuickHash = quick;
			slot.Hash = full;
			slot.InputsHash = inputs;
			slot.RemapHash = remap_hash;
			slot.ConvertGen = convert->Generation;
			slot.Generation = _DrawerGeneration;
		}
		slot.VerifiedSerial = _EmitSerial;
		++_FrameSlotsUsed;
		slot.LastUsedSerial = _EmitSerial;
		last_slot = found;
		return found;
	}

	bool grow = false;
	int free_slot = Lut_Choose_Slot(held, _EmitSerial, _LutSlotRows[_Mode] < LUT_SLOTS_PER_COLUMN, grow,
		[slots](int i) { return slots[i].Convert == nullptr; }, [slots](int i) { return slots[i].LastUsedSerial; });
	if (grow && !Grow_Lut()) {
		// No taller texture to be had: as a full table does, the slot unused the longest by an earlier frame.
		free_slot = Lut_Choose_Slot(held, _EmitSerial, false, grow,
			[slots](int i) { return slots[i].Convert == nullptr; }, [slots](int i) { return slots[i].LastUsedSerial; });
	}
	if (free_slot < 0) {
		int const borrowed = Borrow_Slot(convert, remap);
		if (borrowed >= 0) {
			_Uploads.TableBorrowed++;
		}
		return borrowed;
	}

	Fill_Slot(free_slot, convert, plain, lit, levels, remap);
	LutSlot & slot = slots[free_slot];
	slot.Convert = convert;
	slot.Remap = remap;
	slot.QuickHash = quick;
	slot.InputsHash = inputs_hash();
	slot.Hash = full_hash(slot.InputsHash);
	slot.RemapHash = remap_hash;
	slot.ConvertGen = convert->Generation;
	slot.Generation = _DrawerGeneration;
	slot.VerifiedSerial = _EmitSerial;
	slot.LastUsedSerial = _EmitSerial;
	++_FrameSlotsUsed;
	last_slot = free_slot;
	return free_slot;
}


/// <summary>
/// Finds the TC32 lighting slot of a drawer: its house ramp by luma (row 0) and its per-level
/// 16.16 scales as factors (row 1), the data TcShade reads (tc32/tc_light.hpp). Checked once per
/// frame used by hashing that data (under 2 KB); uploaded only when it changed.
/// </summary>
int Ensure_Tc_Slot(tc32::TcLight const * light)
{
	tc32::TcLight const & data = *light;
	int const levels = data.Levels();
	if (levels < 1 || levels > 256) {
		return -1;
	}
	int found = -1;
	for (int i = 0; i < TC_SLOTS; ++i) {
		if (_TcSlots[i].Light == light) {
			found = i;
			break;
		}
	}
	if (found >= 0 && _TcSlots[found].VerifiedSerial == _EmitSerial) {
		_TcSlots[found].LastUsedSerial = _EmitSerial;
		return found;
	}
	if (found >= 0 && data.generation != 0 && _TcSlots[found].VerifiedSerial != 0 && _TcSlots[found].LightGen == data.generation) {
		_TcSlots[found].VerifiedSerial = _EmitSerial;
		_TcSlots[found].LastUsedSerial = _EmitSerial;
		return found;
	}

	uint64_t hash = Hash_Bytes(data.scales.data(), data.scales.size() * sizeof(tc32::TcLightScale), uint64_t(uint32_t(levels)));
	hash = Hash_Bytes(data.ramp_lut, sizeof(data.ramp_lut), hash);

	if (found < 0) {
		uint32_t oldest = 0xFFFFFFFFu;
		for (int i = 0; i < TC_SLOTS; ++i) {
			if (_TcSlots[i].Light == nullptr) {
				found = i;
				break;
			}
			if (_TcSlots[i].LastUsedSerial != _EmitSerial && _TcSlots[i].LastUsedSerial < oldest) {
				oldest = _TcSlots[i].LastUsedSerial;
				found = i;
			}
		}
		if (found < 0) {
			return -1;
		}
		_TcSlots[found] = TcSlot();
		_TcSlots[found].Light = light;
	}

	TcSlot & slot = _TcSlots[found];
	if (slot.Hash != hash || slot.VerifiedSerial == 0) {
		bgfx::Memory const * mem = bgfx::alloc(256u * 2u * 4u * sizeof(float));
		float * dst = reinterpret_cast<float *>(mem->data);
		std::memset(dst, 0, mem->size);
		for (int y = 0; y < 256; ++y) {
			dst[y * 4 + 0] = float(data.ramp_lut[y][0]) / 255.0f;
			dst[y * 4 + 1] = float(data.ramp_lut[y][1]) / 255.0f;
			dst[y * 4 + 2] = float(data.ramp_lut[y][2]) / 255.0f;
			dst[y * 4 + 3] = 1.0f;
		}
		float * scales = dst + 256 * 4;
		for (int level = 0; level < levels && level < 256; ++level) {
			tc32::TcLightScale const & s = data.scales[size_t(level)];
			scales[level * 4 + 0] = float(s.r) / 65536.0f;
			scales[level * 4 + 1] = float(s.g) / 65536.0f;
			scales[level * 4 + 2] = float(s.b) / 65536.0f;
			scales[level * 4 + 3] = float(s.i) / 65536.0f;
		}
		bgfx::updateTexture2D(_TcLightTex, 0, 0, 0, uint16_t(found * 2), 256, 2, mem);
		_Uploads.LutUploads++;
		slot.Hash = hash;
	}
	slot.LightGen = data.generation;
	slot.VerifiedSerial = _EmitSerial;
	slot.LastUsedSerial = _EmitSerial;
	return found;
}


/// Parts texels into their colour (4 bytes) and their accent and emissive planes (2 bytes, the second 0 when dark).
/// For sign panel stand-ins (sign_look.Active), the emissive plane is thresholded to match gpumesh_sign.sh smoothstep(0.06, 0.14)
/// and self-lit pixels are pre-compensated by 1/grade (Mesh_Own_Light) so GpuPost_Submit_Grade leaves their colour true.
static void Split_Texels(tc32::TcTexel const * from, size_t count, uint8_t * rgba, uint8_t * aux, bool dark, SignSheetMath::StandInLook const & sign_look = {})
{
	if (sign_look.Active && !dark) {
		static uint8_t const * const lut = [] {
			static uint8_t table[256];
			for (int v = 0; v < 256; ++v) {
				table[v] = SignSheetMath::Stand_In_Emissive(uint8_t(v));
			}
			return table;
		}();
		bool const adjust_colour = SignSheetMath::Stand_In_Key(sign_look) > 1u;
		for (size_t i = 0; i < count; ++i) {
			uint8_t r = from[i].r;
			uint8_t g = from[i].g;
			uint8_t b = from[i].b;
			uint8_t const em = lut[from[i].emissive];
			if (adjust_colour && em > 0u && from[i].accent == 0u) {
				SignSheetMath::Stand_In_Colour(r, g, b, em, sign_look);
			}
			rgba[i * 4 + 0] = r;
			rgba[i * 4 + 1] = g;
			rgba[i * 4 + 2] = b;
			rgba[i * 4 + 3] = from[i].a;
			aux[i * 2] = from[i].accent;
			aux[i * 2 + 1] = em;
		}
		return;
	}
	size_t i = 0;
#if defined(_M_X64) || defined(__SSE2__)
	__m128i const kept = _mm_set1_epi32(dark ? 0x00FF : 0xFFFF);
	for (; i + 4 <= count; i += 4) {
		__m128 const a = _mm_loadu_ps(reinterpret_cast<float const *>(from + i));
		__m128 const b = _mm_loadu_ps(reinterpret_cast<float const *>(from + i + 2));
		_mm_storeu_ps(reinterpret_cast<float *>(rgba + i * 4), _mm_shuffle_ps(a, b, _MM_SHUFFLE(2, 0, 2, 0)));
		__m128i planes = _mm_and_si128(_mm_castps_si128(_mm_shuffle_ps(a, b, _MM_SHUFFLE(3, 1, 3, 1))), kept);
		planes = _mm_shufflehi_epi16(_mm_shufflelo_epi16(planes, _MM_SHUFFLE(3, 3, 2, 0)), _MM_SHUFFLE(3, 3, 2, 0));
		_mm_storel_epi64(reinterpret_cast<__m128i *>(aux + i * 2), _mm_shuffle_epi32(planes, _MM_SHUFFLE(3, 3, 2, 0)));
	}
#endif
	for (; i < count; ++i) {
		std::memcpy(rgba + i * 4, &from[i].r, 4);
		aux[i * 2] = from[i].accent;
		aux[i * 2 + 1] = dark ? uint8_t(0) : from[i].emissive;
	}
}


/// <summary>
/// Places a TC32 frame (scale 1, as the registry reduced it) in the RGBA8 page and its accent
/// and emissive planes at the same place in the RG8 page, where it stays as long as it is drawn now and then.
/// Shadow frames hold alpha only (RGB 0), as TcShade never reads their colour.
/// </summary>
/// Its emissive plane stays empty when the picture has a light map (dark), which shows its light in its place.
/// Frames of one scale lie together on the page. One that can wait leaves the page's reserve alone.
bool Ensure_Tc_Frame(tc32::TcFrameRT const * frame, AtlasEntry & out, bool dark = false, bool optional_upscale = false, int scale = 1, bool can_wait = false, SignSheetMath::StandInLook const & sign_look = {})
{
	uint32_t const want_sign_key = dark ? 0u : SignSheetMath::Stand_In_Key(sign_look);
	auto const it = _TcCache.find(frame);
	if (it != _TcCache.end() && _TcPage.Use(it->second.Place, _EmitSerial)) {
		bool const same_frame = (it->second.Used == _EmitSerial);
		it->second.Used = _EmitSerial;
		if (it->second.SignKey != want_sign_key && (!same_frame || (it->second.SignKey == 0u && want_sign_key != 0u))) {
			size_t const count = size_t(it->second.W) * size_t(it->second.H);
			if (count == frame->texels.size()) {
				uint8_t * const rgba = _PlacedTcRow.Add(_TcAtlas, _TcAux, it->second.X, it->second.Y, it->second.W, it->second.H);
				uint8_t * const aux = rgba + count * 4u;
				Split_Texels(frame->texels.data(), count, rgba, aux, dark, sign_look);
				it->second.SignKey = want_sign_key;
			} else if (scale > 1) {
				return false;
			}
		}
		out = it->second;
		return true;
	}
	int const w = frame->w;
	int const h = frame->h;
	if (w <= 0 || h <= 0 || size_t(w) * size_t(h) != frame->texels.size()) {
		return false;
	}
	int ax = 0;
	int ay = 0;
	if (!_TcPage.Add(w, h, _EmitSerial, ax, ay, out.Place, scale > 2 ? 2 : scale - 1, can_wait)) {
		if (!optional_upscale && w <= _TcPageSize && h <= _TcPageSize) {
			_TcOverflow = true;
			_TcMissed.Add(frame, w, h);
		}
		return false;
	}
	FrameProf::Scope prof_place(FrameProf::S_Hd_Place);
	FrameProf::Add(FrameProf::S_V_Hd_Built, 1.0);
	size_t const count = size_t(w) * size_t(h);
	_TcChange.Place -= std::min(_TcChange.Place, count);
	uint8_t * const rgba = _PlacedTcRow.Add(_TcAtlas, _TcAux, ax, ay, w, h);
	uint8_t * const aux = rgba + count * 4u;
	Split_Texels(frame->texels.data(), count, rgba, aux, dark, sign_look);
	if (frame->owner != nullptr) {
		frame->owner->NoteUploaded(frame->source.index, frame->built_scale);
	}
	out.X = ax;
	out.Y = ay;
	out.W = w;
	out.H = h;
	out.Used = _EmitSerial;
	out.SignKey = want_sign_key;
	_TcCache[frame] = out;
	return true;
}


/*
 * The light of changed growth on things (growthlight.h, glow_things.hdp): a quad of its own over the picture, which adds light and writes no
 * depth. The map is cropped to its light and lies in the RGBA page as any TC32 frame does.
 */
struct ThingLight
{
	bool IsKnown = false;			// The type has a light map.
	bool IsLoop = false;			// Its frames bring the pulse.
	int Held = 0;					// Texels a pixel of Crop, 0 when this frame has no light.
	tc32::TcFrameRT Crop;			// Its x and y are texels from the top left of the canvas.
};
MotionMap::Pack _ThingLights;
std::unordered_map<tc32::TcFrameRT const *, ThingLight> _ThingLightOf[2];
int _ThingLightTheater = -1;
float _GrowthLightNow = 0.0f;
bool _FieldMarks = false;	// The frame has true-colour crystals of a field.


void Forget_Thing_Lights(void)
{
	for (auto & of : _ThingLightOf) {
		for (auto const & [frame, light] : of) {
			_TcCache.erase(&light.Crop);
		}
		of.clear();
	}
	_TcRead.clear();
}


/// The light map of a record's picture, sharp (2 texels a pixel) or not. Null: it is none that could have one.
ThingLight const * Thing_Light(SpriteRecord const & rec, bool sharp)
{
	if (rec.TcSpritePtr == nullptr || rec.TcFrame == nullptr || rec.TcFrame->shadow || _ThingLights.Count() == 0) {
		return nullptr;
	}
	auto const [it, is_new] = _ThingLightOf[sharp ? 1 : 0].try_emplace(rec.TcFrame);
	ThingLight & light = it->second;
	if (!is_new) {
		return &light;
	}
	std::string name = rec.TcSpritePtr->name.substr(rec.TcSpritePtr->name.find_last_of('\\') + 1);
	name.resize(name.size() - std::min(name.size(), size_t(5)));
	tc32::Tc32File const & file = rec.TcSpritePtr->file;
	int const map = GrowthLight::Find_Thing(_ThingLights, name.c_str(), rec.Frame, file.canvas_w, file.canvas_h);
	if (map < 0) {
		return &light;
	}
	light.IsKnown = true;
	light.IsLoop = _ThingLights.Find(name.c_str(), 1, 1, file.canvas_w, file.canvas_h) >= 0;
	std::vector<uint8_t> texels;
	int w = 0;
	int h = 0;
	if (!_ThingLights.Read(map, sharp ? 4 : 2, GpuTerrain_Inflate, texels, w, h)) {
		return &light;
	}
	GrowthLight::Box const box = GrowthLight::Lit_Box(texels.data(), w, h);
	if (box.W <= 0 || box.W >= 4096 || box.H >= 4096) {
		return &light;
	}
	light.Held = sharp ? 2 : 1;
	light.Crop.present = true;
	light.Crop.x = box.X;
	light.Crop.y = box.Y;
	light.Crop.w = box.W;
	light.Crop.h = box.H;
	light.Crop.texels.resize(size_t(box.W) * size_t(box.H));
	for (int y = 0; y < box.H; ++y) {
		for (int x = 0; x < box.W; ++x) {
			uint8_t const * const from = texels.data() + (size_t(box.Y + y) * size_t(w) + size_t(box.X + x)) * 4u;
			light.Crop.texels[size_t(y) * size_t(box.W) + size_t(x)] = { from[0], from[1], from[2], from[3], 0, 0, 0, 0 };
		}
	}
	return &light;
}


/// Is the record's TC32 picture a further form, whose maps and structure are not those of the 8-bit frame?
static bool Is_Further_Form(SpriteRecord const & rec)
{
	return rec.TcSpritePtr != nullptr && rec.TcSpritePtr->form > 0;
}


/// <summary>
/// Finds the baked maps a TC32 frame is lit with in the atlas page: those of the 8-bit frame it stands for, a further form's own. Of the page's
/// pixels only the maps are read, so a form leaves its 8-bit ones empty.
/// </summary>
/// <param name="rec">The record.</param>
/// <param name="out">The place of the maps.</param>
/// <param name="x">Where the TC32 crop sits in them.</param>
/// <param name="y">Where the TC32 crop sits in them.</param>
/// <returns>bool; Are there any pixels to read?</returns>
bool Ensure_Tc_Maps(SpriteRecord const & rec, AtlasEntry & out, int & x, int & y)
{
	if (!Is_Further_Form(rec)) {
		if (!GpuMaterial_Has_Frame(rec.Shape, rec.Frame)) {
			return false;
		}
		x = rec.TcX - rec.X;
		y = rec.TcY - rec.Y;
		return Ensure_Frame(rec.Shape, rec.Frame, false, out, true);
	}
	FormFrame & form = _FormFrames[rec.TcFrame];
	if (!form.Placed || (form.Maps.W > 0 && !_AtlasPage.Use(form.Maps.Place, _EmitSerial))) {
		// "SPRITES\\TREE01~B.PNW.TC32" is lit with the maps "TREE01~B.PNW".
		std::string name = rec.TcSpritePtr->name.substr(rec.TcSpritePtr->name.find_last_of('\\') + 1);
		name.resize(name.size() - std::min(name.size(), size_t(5)));
		tc32::Tc32File const & file = rec.TcSpritePtr->file;
		GpuMaterialFrame mat;
		form.Maps = AtlasEntry();
		if (GpuMaterial_Find_Named(name.c_str(), file.canvas_w, file.canvas_h, int(file.frames.size()), rec.Frame, mat)) {
			_DecodeScratch.assign(size_t(mat.W) * size_t(mat.H), 0);
			_PendingMat = mat.Texels;
			_PendingMatW = mat.W;
			_PendingMatH = mat.H;
			_PendingMatId = mat.Category;
			bool const ok = Place_Pixels(_DecodeScratch.data(), mat.W, mat.H, rec.TcFrame, form.Maps);
			_PendingMat = nullptr;
			if (!ok) {
				form.Placed = false;
				return false;		// The page is full: it makes room and the frame is emitted again.
			}
			form.X = rec.TcFrame->x - mat.X;
			form.Y = rec.TcFrame->y - mat.Y;
		}
		form.Placed = true;
	}
	out = form.Maps;
	x = form.X;
	y = form.Y;
	return out.W > 0;
}


/// <summary>
/// Resolves and caches the 1x DEPM R8 depth frame for an opaque, non-shadow TC32 sprite.
/// </summary>
bool Resolve_Tc_Depth(SpriteRecord const & rec, GpuDepthFrameInfo & out_info)
{
	out_info = {};
	if (rec.TcSpritePtr == nullptr || rec.TcFrame == nullptr || !bgfx::isValid(GpuDepth_Atlas_Texture())) {
		return false;
	}
	std::string const & raw_name = rec.TcSpritePtr->name;
	tc32::Tc32File const & file = rec.TcSpritePtr->file;
	static std::string cache_key;
	cache_key.assign(raw_name);
	cache_key.push_back('#');
	cache_key.append(std::to_string(rec.Frame));
	auto const [it, is_new] = _DepthFrameCache.try_emplace(cache_key);
	if (!is_new) {
		if (!it->second.Valid) {
			return false;
		}
		out_info = it->second.Info;
		return true;
	}
	size_t const slash = raw_name.find_last_of("\\/");
	std::string stem = (slash != std::string::npos) ? raw_name.substr(slash + 1) : raw_name;
	if (stem.size() > 5) {
		std::string tail = stem.substr(stem.size() - 5);
		for (char & c : tail) {
			if (c >= 'a' && c <= 'z') {
				c = char(c - 'a' + 'A');
			}
		}
		if (tail == ".TC32") {
			stem.resize(stem.size() - 5);
		}
	}
	if (stem.empty()) {
		return false;
	}
	GpuDepthFrameInfo info;
	bool ok = false;
	if (stem.find('.') == std::string::npos) {
		std::string upper_path = raw_name;
		for (char & c : upper_path) {
			if (c >= 'a' && c <= 'z') {
				c = char(c - 'a' + 'A');
			}
		}
		if (upper_path.rfind("TERRAIN\\", 0) == 0 || upper_path.rfind("TERRAIN/", 0) == 0) {
			size_t const next_sep = upper_path.find_first_of("\\/", 8);
			if (next_sep != std::string::npos && next_sep > 8) {
				std::string const theater_ext = upper_path.substr(8, next_sep - 8);
				if (!theater_ext.empty() && theater_ext.size() <= 4) {
					std::string const with_ext = stem + "." + theater_ext;
					ok = GpuDepth_Resolve_Frame(with_ext.c_str(), rec.Frame, info);
				}
			}
		}
	}
	if (!ok) {
		ok = GpuDepth_Resolve_Frame(stem.c_str(), rec.Frame, info);
	}
	if (!ok || info.W == 0 || info.H == 0 || info.W >= 4096 || info.H >= 4096
		|| info.CanvasW != file.canvas_w || info.CanvasH != file.canvas_h) {
		return false;
	}
	int const dx = rec.TcFrame->x - int(info.X);
	int const dy = rec.TcFrame->y - int(info.Y);
	if (dx < -2048 || dx >= 2048 || dy < -2048 || dy >= 2048) {
		return false;
	}
	it->second.Valid = true;
	it->second.Info = info;
	out_info = info;
	return true;
}


/// The foot, trunk and crown of a further form, in its own crop's pixels.
FloraStructure const & Form_Structure(tc32::TcFrameRT const & frame)
{
	FormFrame & form = _FormFrames[&frame];
	if (!form.Measured) {
		std::vector<unsigned char> opaque(frame.texels.size());
		for (size_t i = 0; i < opaque.size(); ++i) {
			opaque[i] = (frame.texels[i].a >= 128) ? 1 : 0;
		}
		form.Structure = Flora_Analyse(opaque.data(), frame.w, frame.h);
		form.Measured = true;
	}
	return form.Structure;
}


/// <summary>
/// Finds the band table (AlphaLightingRemapClass::Buffer, band per shade row and alpha) for a
/// level count, building it the first time. The CPU blitters each use the table for their own
/// drawer's level count, so sprites cannot share the terrain's.
/// </summary>
int Ensure_Band(int levels)
{
	levels = std::max(levels, 1);
	int * const band_levels = _BandLevels[_Mode];
	int free_index = -1;
	for (int i = 0; i < BAND_TABLES; ++i) {
		if (band_levels[i] == levels) {
			return i;
		}
		if (band_levels[i] == 0 && free_index < 0) {
			free_index = i;
		}
	}
	if (free_index < 0) {
		return -1;
	}

	if (_Mode == 1) {
		// True colour: the band before rounding (R32F), so the shader can interpolate levels.
		bgfx::Memory const * mem = bgfx::alloc(256u * 256u * sizeof(float));
		int const mismatches = GpuTerrain_Build_Smooth_Band(levels, reinterpret_cast<float *>(mem->data));
		if (mismatches != 0) {
			DebugString("[GPUSPRITE] smooth band table for %d levels: %d entries kept at the CPU band\n", levels, mismatches);
		}
		bgfx::updateTexture2D(_Band[1], 0, 0, 0, uint16_t(free_index * 256), 256, 256, mem);
		band_levels[free_index] = levels;
		return free_index;
	}

	AlphaLightingRemapClass * remap = AlphaLightingRemapInit.Init(levels);
	if (remap == nullptr) {
		return -1;
	}
	bgfx::Memory const * mem = bgfx::alloc(256u * 256u);
	for (int shade = 0; shade < 256; ++shade) {
		for (int alpha = 0; alpha < 256; ++alpha) {
			mem->data[size_t(shade) * 256u + size_t(alpha)] = static_cast<uint8_t>(remap->Buffer[shade][alpha] >> 8);
		}
	}
	AlphaLightingRemapInit.Deinit(remap);
	bgfx::updateTexture2D(_Band[0], 0, 0, 0, uint16_t(free_index * 256), 256, 256, mem);
	band_levels[free_index] = levels;
	return free_index;
}


void Mark_Coverage(int x0, int y0, int x1, int y1, bool drawn, int kind)
{
	if (_Coverage.empty()) {
		return;
	}
	x0 = std::clamp(x0, 0, _CompareW);
	x1 = std::clamp(x1, 0, _CompareW);
	y0 = std::clamp(y0, 0, _CompareH);
	y1 = std::clamp(y1, 0, _CompareH);
	uint8_t const set = drawn ? uint8_t(1 | (kind << 2)) : uint8_t(2);
	uint8_t const keep = drawn ? uint8_t(0xF2) : uint8_t(0xFF);
	for (int y = y0; y < y1; ++y) {
		uint8_t * row = _Coverage.data() + size_t(y) * size_t(_CompareW);
		for (int x = x0; x < x1; ++x) {
			row[x] = uint8_t((row[x] & keep) | set);
		}
	}
}


/*
 * True-colour voxel images (modernization/docs/true_32bit_colour.md section 2, voxtc.h). One
 * RGBA8 page in four quadrants, kept across frames, made on the first true-colour frame that
 * places an image and released with the other true-colour resources: 64 MB of GPU memory and
 * nothing of it kept in the process. Texel: R = the voxel's own colour index (the colour table
 * slot turns it into the drawer's colour, house remap, tint and level included, as for any
 * 8-bit image), G and B = its continuous shade as 3.13 fixed point (high, low byte), A = 255
 * where drawn. Images are keyed by the CPU voxel cache's key (cached voxels, gpusprite.h
 * GpuSprite_Voxel_Tc_Next) or by content (Bit_Blit blocks: uncached voxels and the turret
 * compositor). When the quadrant being filled is full, another with room is tried, then the
 * quadrant used least recently (and by no record of this frame) is emptied. Records carry the
 * generation of their quadrant, so a record whose quadrant was emptied since is drawn from its
 * 8-bit image instead.
 */
int const VOXTC_PAGE = 4096;
int const VOXTC_QUADS = 4;
int const VOXTC_QUAD = VOXTC_PAGE / 2;

struct VoxTcPlace
{
	int X = 0, Y = 0, W = 0, H = 0;
	int Quad = -1;
	uint32_t Generation = 0;
};

struct VoxTcQuadrant
{
	GpuShelfPacker Packer;
	uint32_t Generation = 1;
	uint32_t LastUsed = 0;
};

struct VoxTcStats
{
	uint32_t Attached = 0;						// Records given a true-colour twin.
	uint32_t Drawn = 0;							// Records drawn from it.
	uint32_t Uploads = 0;
	uint64_t UploadBytes = 0;
	uint32_t Failed = 0;						// No room even after emptying a quadrant.
	uint32_t Evictions = 0;						// Quadrants emptied.
};

bgfx::UniformHandle _VoxTcSampler = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _VoxTcPage = BGFX_INVALID_HANDLE;
bool _VoxTcComputeWrite = false;				// The page takes compute writes (GPU voxels, gpuvoxel.h).
int _VoxTcTwinQuads = VOXTC_QUADS;				// Quadrants twins may use; the last is the GPU voxels' when they can write it.
VoxTcQuadrant _VoxTcQuads[VOXTC_QUADS];
int _VoxTcCurrent = 0;
std::unordered_map<uint64_t, VoxTcPlace> _VoxTcPlaced;
uint32_t _VoxTcSerial = 1;						// Frames recorded (GpuSprite_Begin_Frame).
std::vector<uint32_t> _VoxTcTexels;
std::vector<uint16_t> _VoxTcScratch;
uint64_t _VoxTcPendingKey = 0;					// GpuSprite_Voxel_Tc_Next, for the next Record_Rle.
uint16_t const * _VoxTcPendingPixels = nullptr;
uint8_t const * _VoxTcPendingNormals = nullptr;		// Their view-space normal codes, or none.
std::vector<uint8_t> _VoxTcScratchNormals;
int _VoxTcPendingW = 0;
int _VoxTcPendingH = 0;
VoxTcStats _VoxTcStats;


void Voxel_Tc_Reset_Quadrants(void)
{
	for (int q = 0; q < VOXTC_QUADS; ++q) {
		_VoxTcQuads[q].Packer.Init(VOXTC_QUAD, VOXTC_QUAD, 1);
		_VoxTcQuads[q].Generation++;
		_VoxTcQuads[q].LastUsed = 0;
	}
	_VoxTcCurrent = 0;
	_VoxTcPlaced.clear();
}


void Voxel_Tc_Release(void)
{
	if (bgfx::isValid(_VoxTcPage)) {
		bgfx::destroy(_VoxTcPage);
	}
	_VoxTcPage = BGFX_INVALID_HANDLE;
	Voxel_Tc_Reset_Quadrants();
	std::unordered_map<uint64_t, VoxTcPlace>().swap(_VoxTcPlaced);
	std::vector<uint32_t>().swap(_VoxTcTexels);
	std::vector<uint16_t>().swap(_VoxTcScratch);
	std::vector<uint8_t>().swap(_VoxTcScratchNormals);
	_VoxTcPendingKey = 0;
	_VoxTcPendingPixels = nullptr;
	_VoxTcPendingNormals = nullptr;
}


bool Voxel_Tc_Ensure_Page(void)
{
	if (bgfx::isValid(_VoxTcPage)) {
		return true;
	}
	if (!_TrueColourSupported) {
		return false;
	}
	uint64_t point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	/*
	 * GPU voxels (gpuvoxel.h): where compute can write RGBA8 images, the page takes those writes
	 * too, and its last quadrant is kept for the images the GPU makes each frame (twins use the
	 * other three).
	 */
	bgfx::Caps const * caps = bgfx::getCaps();
	_VoxTcComputeWrite = caps != nullptr && (caps->supported & BGFX_CAPS_COMPUTE) != 0
		&& (caps->formats[bgfx::TextureFormat::RGBA8] & BGFX_CAPS_FORMAT_TEXTURE_IMAGE_WRITE) != 0;
	if (_VoxTcComputeWrite) {
		point |= BGFX_TEXTURE_COMPUTE_WRITE;
	}
	_VoxTcPage = bgfx::createTexture2D(uint16_t(VOXTC_PAGE), uint16_t(VOXTC_PAGE), false, 1, bgfx::TextureFormat::RGBA8, point);
	if (!bgfx::isValid(_VoxTcPage) && _VoxTcComputeWrite) {
		_VoxTcComputeWrite = false;
		point &= ~uint64_t(BGFX_TEXTURE_COMPUTE_WRITE);
		_VoxTcPage = bgfx::createTexture2D(uint16_t(VOXTC_PAGE), uint16_t(VOXTC_PAGE), false, 1, bgfx::TextureFormat::RGBA8, point);
	}
	_VoxTcTwinQuads = _VoxTcComputeWrite ? VOXTC_QUADS - 1 : VOXTC_QUADS;
	Voxel_Tc_Reset_Quadrants();
	return bgfx::isValid(_VoxTcPage);
}


/// <summary>
/// Finds room for w x h texels: in the quadrant being filled, else in another with room, else
/// in the quadrant used least recently, emptied, provided no record of this frame uses it.
/// </summary>
bool Voxel_Tc_Alloc(int w, int h, int & quad, int & x, int & y)
{
	if (w <= 0 || h <= 0 || w > VOXTC_QUAD || h > VOXTC_QUAD) {
		return false;
	}
	for (int i = 0; i < _VoxTcTwinQuads; ++i) {
		int const q = (_VoxTcCurrent + i) % _VoxTcTwinQuads;
		if (_VoxTcQuads[q].Packer.Alloc(w, h, x, y)) {
			_VoxTcCurrent = q;
			quad = q;
			return true;
		}
	}
	int victim = -1;
	uint32_t oldest = 0xFFFFFFFFu;
	for (int q = 0; q < _VoxTcTwinQuads; ++q) {
		if (_VoxTcQuads[q].LastUsed != _VoxTcSerial && _VoxTcQuads[q].LastUsed < oldest) {
			oldest = _VoxTcQuads[q].LastUsed;
			victim = q;
		}
	}
	if (victim < 0) {
		return false;
	}
	VoxTcQuadrant & vq = _VoxTcQuads[victim];
	vq.Packer.Reset();
	vq.Generation++;
	for (auto it = _VoxTcPlaced.begin(); it != _VoxTcPlaced.end();) {
		if (it->second.Quad == victim) {
			it = _VoxTcPlaced.erase(it);
		} else {
			++it;
		}
	}
	_VoxTcStats.Evictions++;
	_VoxTcCurrent = victim;
	if (!vq.Packer.Alloc(w, h, x, y)) {
		return false;
	}
	quad = victim;
	return true;
}


bool Voxel_Tc_Resident(uint64_t key, int w, int h, VoxTcPlace * out)
{
	auto const it = _VoxTcPlaced.find(key);
	if (it == _VoxTcPlaced.end()) {
		return false;
	}
	VoxTcPlace const & p = it->second;
	if (p.W != w || p.H != h || p.Quad < 0 || p.Quad >= VOXTC_QUADS || _VoxTcQuads[p.Quad].Generation != p.Generation || !bgfx::isValid(_VoxTcPage)) {
		return false;
	}
	if (out != nullptr) {
		*out = p;
	}
	return true;
}


/// <summary>
/// Gives a record the true-colour twin kept under key, placing pixels (w x h, colour index |
/// shade code << 8, 0 transparent) on the voxel page first if it is not there yet.
/// </summary>
bool Voxel_Tc_Place(uint64_t key, uint16_t const * pixels, int w, int h, SpriteRecord & rec, uint8_t const * normals = nullptr)
{
	VoxTcPlace place;
	if (!Voxel_Tc_Resident(key, w, h, &place)) {
		if (pixels == nullptr || !Voxel_Tc_Ensure_Page()) {
			return false;
		}
		int quad = -1;
		int x = 0;
		int y = 0;
		if (!Voxel_Tc_Alloc(w, h, quad, x, y)) {
			_VoxTcStats.Failed++;
			return false;
		}
		uint16_t const * const scale = VoxelTc::Scale_Table();
		size_t const count = size_t(w) * size_t(h);
		_VoxTcTexels.resize(count);
		for (size_t i = 0; i < count; ++i) {
			uint32_t const v = pixels[i];
			uint32_t const colour = v & 0xFFu;
			if (colour == 0) {
				_VoxTcTexels[i] = 0;
			} else {
				uint32_t const s = scale[v >> 8];
				/*
				 * Alpha: the voxel's view-space normal code (voxtc.h NormalViewCode, 0 = none),
				 * read only by the direction-aware light (fs_gpusprite.sc); coverage is the
				 * colour index, as before.
				 */
				uint32_t const n = (normals != nullptr) ? uint32_t(normals[i]) : 0u;
				_VoxTcTexels[i] = colour | ((s >> 8) << 8) | ((s & 0xFFu) << 16) | (n << 24);
			}
		}
		place.X = x + (quad % 2) * VOXTC_QUAD;
		place.Y = y + (quad / 2) * VOXTC_QUAD;
		place.W = w;
		place.H = h;
		place.Quad = quad;
		place.Generation = _VoxTcQuads[quad].Generation;
		bgfx::updateTexture2D(_VoxTcPage, 0, 0, uint16_t(place.X), uint16_t(place.Y), uint16_t(w), uint16_t(h), bgfx::copy(_VoxTcTexels.data(), uint32_t(count * 4u)));
		_VoxTcPlaced[key] = place;
		_VoxTcStats.Uploads++;
		_VoxTcStats.UploadBytes += uint64_t(count) * 4u;
	}
	_VoxTcQuads[place.Quad].LastUsed = _VoxTcSerial;
	rec.VoxTcX = place.X;
	rec.VoxTcY = place.Y;
	rec.VoxTcQuad = place.Quad;
	rec.VoxTcGeneration = place.Generation;
	_VoxTcStats.Attached++;
	return true;
}


/// <summary>
/// A Bit_Blit block whose source holds true-colour data (voxel draw surface after a render
/// with a valid plane, or the turret compositor's surface): its twin of the same clipped area,
/// keyed by content.
/// </summary>
void Voxel_Tc_Attach_Surface(SpriteRecord & rec, Surface const & source, Rect const & area)
{
	if (area.Width <= 0 || area.Height <= 0 || area.Width > VOXTC_QUAD || area.Height > VOXTC_QUAD) {
		return;
	}
	size_t const count = size_t(area.Width) * size_t(area.Height);
	_VoxTcScratch.resize(count);
	_VoxTcScratchNormals.resize(count);
	if (!VoxelTc::Build_Image(source, area, _VoxTcScratch.data(), _VoxTcScratchNormals.data())) {
		return;
	}
	uint64_t const seed = Content_Seed(area.Width, area.Height, false) ^ 0x566F78546300ull ^ (uint64_t(VoxelTc::PaletteSerial) << 40);
	uint64_t key = Hash_Bytes(_VoxTcScratch.data(), count * sizeof(uint16_t), seed);
	key = Hash_Bytes(_VoxTcScratchNormals.data(), count, key);	// The same colours with other normals are another image.
	Voxel_Tc_Place(key, _VoxTcScratch.data(), area.Width, area.Height, rec, _VoxTcScratchNormals.data());
}


/// <summary>
/// The cached voxel image just recorded takes the twin GpuSprite_Voxel_Tc_Next announced.
/// </summary>
void Voxel_Tc_Attach_Pending(SpriteRecord & rec, int w, int h)
{
	uint64_t const key = _VoxTcPendingKey;
	uint16_t const * const pixels = _VoxTcPendingPixels;
	uint8_t const * const normals = _VoxTcPendingNormals;
	bool const fits = _VoxTcPendingW == w && _VoxTcPendingH == h;
	_VoxTcPendingKey = 0;
	_VoxTcPendingPixels = nullptr;
	_VoxTcPendingNormals = nullptr;
	if (key != 0 && fits) {
		Voxel_Tc_Place(key, pixels, w, h, rec, normals);
	}
}


/// <summary>
/// At emit: may this record be drawn from its true-colour twin (its quadrant not emptied since)?
/// </summary>
bool Voxel_Tc_Usable(SpriteRecord const & rec)
{
	if (rec.VoxTcQuad < 0 || rec.VoxTcQuad >= VOXTC_QUADS || !bgfx::isValid(_VoxTcPage)) {
		return false;
	}
	VoxTcQuadrant & q = _VoxTcQuads[rec.VoxTcQuad];
	if (q.Generation != rec.VoxTcGeneration) {
		return false;
	}
	q.LastUsed = _VoxTcSerial;
	return true;
}


/// <summary>
/// One [GPUSPRITE_VOXTC] line with the [GPUSPRITE_STATS] line (world view on, every 256 drawn
/// frames), then the counters start again.
/// </summary>
void Voxel_Tc_Log(void)
{
	if (GpuTerrain_World_View_Active() && (_VoxTcStats.Attached > 0 || bgfx::isValid(_VoxTcPage))) {
		DebugString("[GPUSPRITE_VOXTC] attached=%u drawn=%u uploads=%u upload_kb=%u failed=%u quadrant_evictions=%u placed=%u; cpu_cache images=%u kb=%u/%u hits=%u misses=%u adds=%u evictions=%u\n",
			_VoxTcStats.Attached,
			_VoxTcStats.Drawn,
			_VoxTcStats.Uploads,
			uint32_t(_VoxTcStats.UploadBytes / 1024u),
			_VoxTcStats.Failed,
			_VoxTcStats.Evictions,
			uint32_t(_VoxTcPlaced.size()),
			uint32_t(VoxelTcCache.Count()),
			uint32_t(VoxelTcCache.Used() / 1024u),
			uint32_t(VoxelTcCache.Capacity() / 1024u),
			VoxelTcCache.Hits,
			VoxelTcCache.Misses,
			VoxelTcCache.Adds,
			VoxelTcCache.Evictions);
	}
	_VoxTcStats = VoxTcStats();
	VoxelTcCache.Hits = 0;
	VoxelTcCache.Misses = 0;
	VoxelTcCache.Adds = 0;
	VoxelTcCache.Evictions = 0;
}


/// <summary>
/// Weather on surfaces (GpuSprite_Set_Weathering): fills the ninth parameter texel and packs the
/// vertical row range plus `(active, flat_pad, heat)` into texel 12 `z` and `w` for opaque
/// uncloaked records on true-colour frames (works alongside fxk == 7, 11, 12 which overwrite p8.xyz).
/// </summary>
void Emit_Weathering(float * data, SpriteRecord const & rec, int image_y, int image_w, int image_h, int blend)
{
	if (!rec.Weathered || rec.Cloak || rec.CloakGroup >= 0 || blend == BLEND_DARKEN || _Mode != 1) {
		return;
	}
	int const top = (rec.WxHeight > 0) ? rec.WxTop : image_y;
	int const height = (rec.WxHeight > 0) ? rec.WxHeight : image_h;
	if (height <= 0) {
		return;
	}
	int const dy = image_y - top;
	data[8 * 4 + 0] = rec.WxCharge;
	data[8 * 4 + 1] = float(dy);
	data[8 * 4 + 2] = 1.0f / float(height);
	if (image_w > 0 && image_h > 0 && image_w < 4096 && image_h < 4096) {
		data[8 * 4 + 3] = float(image_w + 4096 * image_h);
	}
	data[12 * 4 + 2] = WeatherMath::Pack_Rows(dy, height);
	data[12 * 4 + 3] = WeatherMath::Pack_Tag(true, rec.WxFlatPad, rec.WxHeat, rec.WxNoSnow);
	_WxBakedAny = true;
}


/// <summary>
/// Damage look (GpuSprite_Set_Damage): the tenth and eleventh parameter texels of a tagged, opaque,
/// uncloaked record on a true-colour frame; all zero (no damage look) otherwise.
/// </summary>
void Emit_Damage(float * data, SpriteRecord const & rec)
{
	if (rec.DmgIndex < 0 || size_t(rec.DmgIndex) >= _DmgTags.size() || rec.Cloak || rec.CloakGroup >= 0 || _Mode != 1) {
		return;
	}
	DamageTag const & tag = _DmgTags[size_t(rec.DmgIndex)];
	std::memcpy(data + 9 * 4, tag.P, 8 * sizeof(float));
	if (tag.HasSpan && !rec.Apron) {
		std::memcpy(data + 11 * 4, tag.Span, 4 * sizeof(float));
	}
	if (tag.Build >= 0.0f) {
		data[12 * 4 + 1] = 1.0f + std::min(tag.Build, 1.0f);
		data[12 * 4 + 3] = tag.BuildGlow;
	}
}


/// <summary>
/// Ground apron (GpuSprite_Set_Apron): the twelfth parameter texel of a tagged 8-bit z-shaped record
/// on a true-colour frame: x bound at the first row, 1 + first row + 4096 x last row, the depth key
/// at image row 0, the bound's slope. All zero (no apron) otherwise.
/// </summary>
void Emit_Apron(float * data, SpriteRecord const & rec)
{
	if (!rec.Apron || rec.ZShape == nullptr || rec.Cloak || rec.CloakGroup >= 0 || rec.GpuVoxJob >= 0 || rec.VoxTcQuad >= 0 || _Mode != 1) {
		return;
	}
	data[11 * 4 + 0] = rec.ApronX0;
	data[11 * 4 + 1] = float(1 + rec.ApronRow0 + 4096 * rec.ApronRow1);
	data[11 * 4 + 2] = float(rec.ApronKey);
	data[11 * 4 + 3] = rec.ApronSlope;
}


/// <summary>
/// Things painted with soil around them (GpuSprite_Set_Block), on a true-colour frame: the size of the block of cells in the
/// fifth parameter texel's free w; in the twelfth the column of the block's lowest corner in this image, 0 (below 0 is a
/// damage look), the depth key of the ground at image row 0 and the row of GroundBlock::Key_Row. Nothing otherwise.
/// </summary>
void Emit_Block(float * data, SpriteRecord const & rec, int image_x, int image_y, int blend)
{
	if (rec.BlockCellsX < 0 || blend != BLEND_OPAQUE || rec.ZShape != nullptr || rec.ObjLit || rec.Roof > 0.0f
		|| rec.Cloak || rec.CloakGroup >= 0 || _Mode != 1) {
		return;
	}
	data[4 * 4 + 3] = GroundBlock::Pack_Code(rec.BlockCellsX, rec.BlockCellsY);
	data[11 * 4 + 0] = float(rec.BlockX + GroundBlock::Corner_X(rec.BlockCellsX, rec.BlockCellsY) - image_x);
	data[11 * 4 + 1] = 0.0f;
	data[11 * 4 + 2] = float(GPU_SCROLL - image_y + rec.BlockZ);
	data[11 * 4 + 3] = float(rec.BlockY + GroundBlock::Key_Row(rec.BlockCellsX, rec.BlockCellsY) - image_y);
}


/// <summary>
/// Sun shade (GpuSprite_Set_Sun_Shade): the thirteenth parameter texel's x, the share of the colour a cliff's shadow
/// removes from an opaque world record on a true-colour frame; zero otherwise.
/// </summary>
void Emit_Sun_Shade(float * data, SpriteRecord const & rec)
{
	if (rec.SunShade > 0.0f && _Mode == 1 && !rec.Cloak && rec.CloakGroup < 0) {
		data[12 * 4 + 0] = rec.SunShade;
	}
}


/// <summary>
/// Blue-Zone Tiberium fallout patina (GpuSprite_Set_Tiberium_Fallout): packs proximity intensity,
/// Vinifera species share, vertical row span, and a -1.0f sentinel into texel 14 (disjoint from
/// animal/flora Glow which sets p14.w > 0.5) for opaque uncloaked structures on true-colour frames.
/// </summary>
void Emit_Tiberium_Fallout(float * data, SpriteRecord const & rec, int image_y, int image_h, int blend)
{
	if (rec.TibFallout <= 0.005f || rec.Cloak || rec.CloakGroup >= 0 || blend != BLEND_OPAQUE
		|| _Mode != 1 || data[14 * 4 + 3] != 0.0f) {
		return;
	}
	int const top = (rec.TibHeight > 0) ? rec.TibTop : image_y;
	int const height = (rec.TibHeight > 0) ? rec.TibHeight : image_h;
	if (height <= 0) {
		return;
	}
	data[14 * 4 + 0] = rec.TibFallout;
	data[14 * 4 + 1] = rec.TibBlue;
	data[14 * 4 + 2] = WeatherMath::Pack_Rows(image_y - top, height);
	data[14 * 4 + 3] = -1.0f;
}


/// <summary>
/// A run drawn over a building's body (GpuSprite_Set_Body_Front), on a true-colour frame: p2.z = -1, the body's
/// z-shape place and size (texel 5), its z-shape origin and its key less 1 (texel 6 x, y, w), and its 8-bit frame's
/// atlas place, image origin in this record's pixels and size (texel 11). Only for an 8-bit record without a
/// z-shape whose body has both the original frame and its z-shape, even when drawn in true colour.
/// </summary>
void Emit_Body_Front(float * data, SpriteRecord const & rec)
{
	if (rec.FrontOf < 0 || size_t(rec.FrontOf) >= _Records.size() || rec.ZShape != nullptr || rec.Tc32 || rec.Cloak || rec.CloakGroup >= 0
		|| rec.GpuVoxJob >= 0 || rec.VoxTcQuad >= 0 || _Mode != 1 || data[2 * 4 + 2] != 0.0f || data[2 * 4 + 3] != 0.0f) {
		return;
	}
	SpriteRecord const & body = _Records[size_t(rec.FrontOf)];
	if (body.Shape == nullptr || body.ZShape == nullptr || body.Cloak || body.CloakGroup >= 0 || body.Mode.NotDrawn != ND_NONE) {
		return;
	}
	int const ox = body.X - rec.X;
	int const oy = body.Y - rec.Y;
	if (ox < -1024 || ox >= 1024 || oy < -1024 || oy >= 1024) {
		return;
	}
	AtlasEntry frame;
	AtlasEntry zframe;
	if (!Ensure_Frame(body.Shape, body.Frame, false, frame) || !Ensure_Frame(body.ZShape, body.ZFrame, true, zframe) || frame.W >= 4096 || frame.H >= 4096) {
		return;
	}
	data[2 * 4 + 2] = -1.0f;
	data[5 * 4 + 0] = float(zframe.X);
	data[5 * 4 + 1] = float(zframe.Y);
	data[5 * 4 + 2] = float(zframe.W);
	data[5 * 4 + 3] = float(zframe.H);
	data[6 * 4 + 0] = float(body.ZPointX);
	data[6 * 4 + 1] = float(body.ZPointY);
	data[6 * 4 + 3] = float(body.Z0 - 1);
	data[11 * 4 + 0] = float(frame.X);
	data[11 * 4 + 1] = float(frame.Y);
	data[11 * 4 + 2] = float((ox + 1024) + 2048 * (oy + 1024));
	data[11 * 4 + 3] = float(frame.W + 4096 * frame.H);
}


/// <summary>
/// Show hidden objects (docs/gpu_hidden_objects.md section 2): the quad just emitted for rec is
/// kept to be drawn once more in the interface layer, where fs_gpusprite.sc turns it into the
/// object's outline on the pixels the world depth hid. The image size goes in the free w of the
/// ninth parameter texel (w + 4096 h) for the outline's neighbour taps. A darkened shadow, an
/// interface record or an untagged record gives nothing.
/// </summary>
void Emit_Hidden_Outline(SpriteRecord const & rec, float * data, int image_w, int image_h, int blend)
{
	if (rec.HiddenCode <= 0.0f || (rec.MeshTookOutline && _BakedMeshReveal) || rec.Ui || blend == BLEND_DARKEN
		|| image_w <= 0 || image_h <= 0 || image_w >= 4096 || image_h >= 4096
		|| _Vertices.size() < 4 || _HiddenVerts.size() + _RevealVerts.size() >= 4u * 16384u) {
		return;
	}
	data[8 * 4 + 3] = float(image_w + 4096 * image_h);
	size_t const start = _Vertices.size() - 4;
	SpriteVertex q[4] = { _Vertices[start + 0], _Vertices[start + 1], _Vertices[start + 2], _Vertices[start + 3] };
	float const sx = (q[1].X >= q[0].X) ? 1.0f : -1.0f;
	float const sy = (q[2].Y >= q[0].Y) ? 1.0f : -1.0f;
	float const slx = (q[1].LocalX >= q[0].LocalX) ? 1.0f : -1.0f;
	float const sly = (q[2].LocalY >= q[0].LocalY) ? 1.0f : -1.0f;
	// Expand 1 px on all sides so the outer dark contrast halo has geometry; vs_gpusprite.sc derives exact depth UVs from X/Y.
	q[0].X -= sx; q[0].Y -= sy; q[0].LocalX -= slx; q[0].LocalY -= sly;
	q[1].X += sx; q[1].Y -= sy; q[1].LocalX += slx; q[1].LocalY -= sly;
	q[2].X += sx; q[2].Y += sy; q[2].LocalX += slx; q[2].LocalY += sly;
	q[3].X -= sx; q[3].Y += sy; q[3].LocalX -= slx; q[3].LocalY += sly;
	for (size_t k = 0; k < 4; ++k) {
		q[k].Pad = rec.HiddenCode;
		((rec.GhostOnly && !rec.OutlineOnly) ? _HiddenVerts : _RevealVerts).push_back(q[k]);
	}
}


/// The quad just emitted for rec once more, for the selected units' mask: what is solid in it and part of the unit.
void Emit_Select_Shape(SpriteRecord const & rec, float * data, int image_w, int image_h, int blend)
{
	if (!HiddenOutlineLogic::Should_Emit_Select_Shape(rec.SelectCode > 0.0f, rec.Ui, rec.GhostOnly, blend == BLEND_DARKEN)
		|| image_w <= 0 || image_h <= 0
		|| image_w >= 4096 || image_h >= 4096 || _Vertices.size() < 4 || _SelectVerts.size() >= 4u * 4096u) {
		return;
	}
	data[8 * 4 + 3] = float(image_w + 4096 * image_h);
	for (size_t k = _Vertices.size() - 4, end = _Vertices.size(); k < end; ++k) {
		SpriteVertex v = _Vertices[k];
		v.Pad = rec.SelectCode;
		_SelectVerts.push_back(v);
	}
}


/// <summary>
/// Queue the full-resolution silhouettes before the interface. Ghosts and ground marks
/// remain in the 1x interface batch. Marks carry centre-relative pixels and radius x 64
/// plus clock in the sprite slot and do not read sprite parameters.
/// </summary>
void Emit_Hidden_Overlay(bool reveal)
{
	auto & verts = reveal ? _RevealVerts : _HiddenVerts;
	if (verts.empty() && (reveal || _GroundMarks.empty())) {
		return;
	}
	if (!reveal) {
		for (GpuGroundMark const & m : _GroundMarks) {
			float const ex = m.RX * GpuHiddenLook::MARK_EXTENT;
			float const ey = ex * 0.5f;
			float const slot = m.RX * 64.0f + m.Clock;
			_HiddenVerts.push_back({ m.X - ex, m.Y - ey, -ex, -ey, slot, m.Code });
			_HiddenVerts.push_back({ m.X + ex, m.Y - ey, ex, -ey, slot, m.Code });
			_HiddenVerts.push_back({ m.X + ex, m.Y + ey, ex, ey, slot, m.Code });
			_HiddenVerts.push_back({ m.X - ex, m.Y + ey, -ex, ey, slot, m.Code });
		}
	}
	size_t const quads = verts.size() / 4;
	if (quads == 0) {
		return;
	}
	uint32_t const start_index = uint32_t(_Indices.size());
	for (size_t q = 0; q < quads; ++q) {
		uint32_t const base = uint32_t(_Vertices.size());
		for (size_t k = 0; k < 4; ++k) {
			_Vertices.push_back(verts[q * 4 + k]);
		}
		_Indices.push_back(base + 0);
		_Indices.push_back(base + 1);
		_Indices.push_back(base + 2);
		_Indices.push_back(base + 0);
		_Indices.push_back(base + 2);
		_Indices.push_back(base + 3);
	}
	SpriteBatch batch;
	batch.DepthMode = reveal ? -3 : -2;		// Never matches a record: the interface records after it open their own batch.
	batch.Overlay = true;
	batch.StartIndex = start_index;
	batch.IndexCount = uint32_t(quads * 6);
	_Batches.push_back(batch);
}


/// <summary>
/// Sprite effects (spritefx.h): a tagged record's kind goes in p2.w (x4, over the 0/1/2 image
/// kind), its three parameters and the image size (w + 4096 h) in the ninth parameter texel (a
/// tagged record is never weathered or outlined, so the texel is free). Returns how many pixels
/// the quad must grow on every side so the sheared or swollen image is not cut off (0: none).
/// </summary>
int Emit_Fx(float * data, SpriteRecord const & rec, int image_w, int image_h, bool tc32 = false)
{
	if (rec.FxIndex < 0 || size_t(rec.FxIndex) >= _FxTags.size() || image_w <= 0 || image_h <= 0 || image_w >= 4096 || image_h >= 4096) {
		return 0;
	}
	FxTag const & t = _FxTags[size_t(rec.FxIndex)];
	if (t.Kind == GPU_FX_FRAME_FADE) {
		/*
		 * The next frame's place in the 8-bit atlas (x + 4096 y), its size and the 8-bit share (share + 256 w + 65536 h,
		 * both under 256), and where this image's pixel lies in it ((dx + 2048) + 4096 (dy + 2048)). A record that cannot
		 * carry them (a TC32 crop, a frame too large) is drawn whole, which leaves the plain lay-over.
		 */
		int const next = int(t.P[0]);
		AtlasEntry ne;
		if (tc32 || rec.Shape == nullptr || next < 0 || next >= rec.Shape->Get_Count() || !Ensure_Frame(rec.Shape, next, false, ne)
			|| ne.W >= 256 || ne.H >= 256) {
			return 0;
		}
		Rect const cur = rec.Shape->Get_Rect(rec.Frame);
		Rect const nxt = rec.Shape->Get_Rect(next);
		int const dx = cur.X - nxt.X;
		int const dy = cur.Y - nxt.Y;
		if (dx <= -2048 || dx >= 2048 || dy <= -2048 || dy >= 2048) {
			return 0;
		}
		int const share = std::clamp(int(t.P[1] * 255.0f + 0.5f), 0, 255);
		data[2 * 4 + 3] += 4.0f * float(t.Kind);
		data[8 * 4 + 0] = float(ne.X + 4096 * ne.Y);
		data[8 * 4 + 1] = float(share + 256 * ne.W + 65536 * ne.H);
		data[8 * 4 + 2] = float((dx + 2048) + 4096 * (dy + 2048));
		data[8 * 4 + 3] = float(image_w + 4096 * image_h);
		_FxBakedAny = true;
		return 0;
	}
	data[2 * 4 + 3] += 4.0f * float(t.Kind);
	data[8 * 4 + 0] = t.P[0];
	data[8 * 4 + 1] = t.P[1];
	data[8 * 4 + 2] = t.P[2];
	data[8 * 4 + 3] = float(image_w + 4096 * image_h);
	if (t.Kind == GPU_FX_VEIN && rec.ZShape == nullptr && rec.FrontOf < 0 && rec.Shape != nullptr) {
		float const fx_x = (tc32 && rec.TcFrame != nullptr) ? float(rec.TcFrame->x) : float(rec.Shape->Get_Rect(rec.Frame).X);
		float const fx_y = (tc32 && rec.TcFrame != nullptr) ? float(rec.TcFrame->y) : float(rec.Shape->Get_Rect(rec.Frame).Y);
		data[6 * 4 + 0] = fx_x - 0.5f * float(rec.Shape->Get_Width());
		data[6 * 4 + 1] = fx_y - 0.5f * float(rec.Shape->Get_Height());
	}
	_FxBakedAny = true;
	if (t.Kind == GPU_FX_FOLIAGE || t.Kind == GPU_FX_FLORA) {
		// The plant's foot, trunk and crown, read from its art, ride in the free slots of the seventh parameter texel.
		FloraStructure structure;
		// A Tiberium field cell's crystals (the flora effect's field form, pod 3) use no structure.
		bool const field = t.Kind == GPU_FX_FLORA && int(t.P[1] / 8.0f) / 4 == 3;
		_FieldMarks = _FieldMarks || (field && tc32);
		if (!field && tc32 && Is_Further_Form(rec)) {
			Flora_Pack(Form_Structure(*rec.TcFrame), data[6 * 4 + 2], data[6 * 4 + 3]);
		} else if (!field && rec.Shape != nullptr && SpriteFx_Flora_Structure(rec.Shape, rec.Frame, structure)) {
			if (tc32) {
				Rect const fr = rec.Shape->Get_Rect(rec.Frame);
				int const dy_bot = (rec.TcY + image_h) - (rec.Y + fr.Height);
				structure.Base = std::max(0, structure.Base + dy_bot);
				structure.Crown = std::max(structure.Base, structure.Crown + dy_bot);
				structure.Top = std::max(1, structure.Top + dy_bot);
				structure.Axis = std::clamp(structure.Axis + (rec.X - rec.TcX), 0, std::max(0, image_w - 1));
			}
			Flora_Pack(structure, data[6 * 4 + 2], data[6 * 4 + 3]);
		}
		// A plant that neither sways nor breathes (P[2]'s low byte and its part above 65535 both 0) never moves its image.
		if (t.Kind == GPU_FX_FLORA && std::fmod(t.P[2], 256.0f) < 0.5f && t.P[2] < 65535.5f) {
			return 0;
		}
		if (t.P[1] >= GPU_FX_WAY_STEP) {
			PlantMotion::Motion motion;
			motion.How = static_cast<PlantMotion::Way>(PlantMotion::SWAY + int(t.P[1] / GPU_FX_WAY_STEP));
			motion.Amount = (t.Kind == GPU_FX_FLORA) ? std::fmod(t.P[2], 256.0f) / 200.0f : t.P[2];
			return PlantMotion::Margin(motion, image_w, image_h);
		}
		return int(std::ceil(GpuFoliageLook::MAX_SHIFT)) + 2;
	}
	if (t.Kind == GPU_FX_VEINHOLE) {
		return int(float(std::max(image_w, image_h)) * 0.5f * 0.08f) + 2;
	}
	if (t.Kind == GPU_FX_VEIN) {
		return 2;
	}
	if (t.Kind == GPU_FX_FLOATER) {
		return int(std::ceil(GpuFloaterLook::SWAY_PX + GpuFloaterLook::BOB_PX)) + 2;
	}
	if (t.Kind == GPU_FX_CRATE) {
		return (t.P[0] > 2.5f) ? 8 : 0;
	}
	return 0;
}


/// Upward pixel margin added by GPU_FX_VEIN slope warping (veinramp.h); 0 when not a warped vein.
static int Vein_Warp_Grow_Up(int fx_index)
{
	if (fx_index < 0 || size_t(fx_index) >= _FxTags.size()) {
		return 0;
	}
	FxTag const & tag = _FxTags[size_t(fx_index)];
	if (tag.Kind != GPU_FX_VEIN) {
		return 0;
	}
	int const effect_ramp = int(tag.P[2] / 2048.0f);
	if ((effect_ramp & VeinRampLook::WARP_FLAG) == 0) {
		return 0;
	}
	return VeinRampLook::Raise_Pixels(effect_ramp & ~VeinRampLook::WARP_FLAG) + 1;
}


/// The four corners from base on, drawn into the mirror target alone.
void Emit_Mirror_Only(uint32_t base)
{
	if (_Mode == 1) {
		uint32_t const quad[6] = { base, base + 1, base + 2, base, base + 2, base + 3 };
		_MirrorIndices.insert(_MirrorIndices.end(), quad, quad + 6);
	}
}


/// The four corners from base on, drawn into the fliers' depth alone.
void Emit_Air_Cover(uint32_t base)
{
	uint32_t const quad[6] = { base, base + 1, base + 2, base, base + 2, base + 3 };
	_AirIndices.insert(_AirIndices.end(), quad, quad + 6);
}


/// The depth of an upright image in it (fs_gpusprite.sc Sprite_Depth, p2.z = 3): the key of the image's top row, a third of a row more for each below.
void Emit_Air_Plane(float * data, SpriteRecord const & rec, int image_y)
{
	data[2 * 4 + 2] = 3.0f;
	data[5 * 4 + 0] = float(GPU_SCROLL + rec.AirZ + rec.AirPush - rec.AirRow) - float(rec.AirRow - image_y) / 3.0f;
}


/// Whether a drawn record also goes into the fliers' depth.
bool Has_Air_Copy(SpriteRecord const & rec)
{
	bool const tc = rec.Tc32 && rec.TcFrame != nullptr;
	return rec.AirCover && !rec.Ui && !rec.GhostOnly && !rec.MirrorOnly && !rec.Cloak && rec.CloakGroup < 0
		&& (tc ? rec.TcBlend : rec.Mode.Blend) == BLEND_OPAQUE;
}


/// That copy: the image alone, without what else its record brings.
SpriteRecord Air_Copy(SpriteRecord const & rec)
{
	SpriteRecord copy = rec;
	copy.AirOnly = true;
	copy.HiddenCode = 0.0f;
	copy.MirrorRow = INT_MIN;
	copy.FxIndex = -1;
	copy.DmgIndex = -1;
	copy.FrontOf = -1;
	copy.CastCount = 0;
	copy.Weathered = false;
	return copy;
}


/// The record's quad again, upside down about its mirror row, when it is an opaque image without a depth of its own.
void Emit_Mirror(SpriteRecord const & rec, int blend, bool own_depth, float x0, float y0, float x1, float y1, float lx0, float ly0, float lx1, float ly1, float id)
{
	if (rec.MirrorRow == INT_MIN || _Mode != 1 || own_depth || blend != BLEND_OPAQUE || rec.Ui || (rec.GhostOnly && !rec.CopyOnly) || rec.Cloak || rec.CloakGroup >= 0
		|| rec.FxIndex >= 0 || rec.Mode.Warp || rec.Roof > 0.0f) {
		return;
	}
	float const m = 2.0f * float(rec.MirrorRow);
	uint32_t const base = uint32_t(_Vertices.size());
	_Vertices.push_back({ x0, m - y0, lx0, ly0, id, 0.0f });
	_Vertices.push_back({ x1, m - y0, lx1, ly0, id, 0.0f });
	_Vertices.push_back({ x1, m - y1, lx1, ly1, id, 0.0f });
	_Vertices.push_back({ x0, m - y1, lx0, ly1, id, 0.0f });
	uint32_t const quad[6] = { base, base + 1, base + 2, base, base + 2, base + 3 };
	_MirrorIndices.insert(_MirrorIndices.end(), quad, quad + 6);
}


/// <summary>
/// Expanded non-depth-writing quad for a burning tree's exterior flames (Pad = -1): sorted in
/// front of its own tree and occluded by any nearer opaque sprite without corrupting world depth.
/// </summary>
void Emit_Burn_Flame(SpriteRecord const & rec, float * data, int img_w, int img_h,
	int clip_x0, int clip_y0, int clip_x1, int clip_y1, int orig_x, int orig_y,
	float fx_margin, int blend, float id)
{
	if (_Mode != 1 || rec.Ui || rec.GhostOnly || rec.Cloak || rec.CloakGroup >= 0
		|| blend != BLEND_OPAQUE || rec.Weathered || rec.Mode.Warp || rec.Mode.NoTrans
		|| rec.GpuVoxJob >= 0 || rec.VoxTcQuad >= 0) {
		return;
	}
	if (rec.DmgIndex < 0 || size_t(rec.DmgIndex) >= _DmgTags.size()
		|| img_w <= 0 || img_h <= 0 || img_w >= 4096 || img_h >= 4096) {
		return;
	}
	DamageTag const & tag = _DmgTags[size_t(rec.DmgIndex)];
	if (tag.P[1] < 6.5f || tag.P[5] <= 0.01f) {
		return;
	}
	// Ensure the image size is available in texel 8.w even when the tree is damaged enough to skip foliage sway.
	data[8 * 4 + 3] = float(img_w + 4096 * img_h);

	float const pad_x = fx_margin + 13.0f;
	float const pad_top = fx_margin + 30.0f;
	float const pad_bot = 2.0f;
	float const x0 = float(clip_x0) - pad_x;
	float const x1 = float(clip_x1) + pad_x;
	float const y0 = float(clip_y0) - pad_top;
	float const y1 = float(clip_y1) + pad_bot;
	float const lx0 = float(clip_x0 - orig_x) - pad_x;
	float const lx1 = float(clip_x1 - orig_x) + pad_x;
	float const ly0 = float(clip_y0 - orig_y) - pad_top;
	float const ly1 = float(clip_y1 - orig_y) + pad_bot;
	uint32_t const base = uint32_t(_Vertices.size());
	_Vertices.push_back({ x0, y0, lx0, ly0, id, -1.0f });
	_Vertices.push_back({ x1, y0, lx1, ly0, id, -1.0f });
	_Vertices.push_back({ x1, y1, lx1, ly1, id, -1.0f });
	_Vertices.push_back({ x0, y1, lx0, ly1, id, -1.0f });
	uint32_t const quad[6] = { base, base + 1, base + 2, base, base + 2, base + 3 };
	_TranslucentIndices.insert(_TranslucentIndices.end(), quad, quad + 6);
}


/// <summary>
/// Lays the light of a thing's changed growth over its picture (Pad = -2, fs_gpusprite.sc). The quad shares the picture's data record, whose sixth
/// texel and the first half of the seventh are free without a z-shape; a roof has its own numbers in the seventh and leaves the last of them.
/// </summary>
void Emit_Growth_Light(SpriteRecord const & rec, ThingLight const & light, float * data, int img_w, int img_h, float id)
{
	AtlasEntry entry;
	if (light.Held == 0 || !Ensure_Tc_Frame(&light.Crop, entry, false, false, light.Held)) {
		return;
	}
	float const held = float(light.Held);
	int const off_x = light.Crop.x - rec.TcFrame->x * light.Held;
	int const off_y = light.Crop.y - rec.TcFrame->y * light.Held;
	if (off_x < -2048 || off_x >= 2048 || off_y < -2048 || off_y >= 2048) {
		return;
	}
	float pulse = GrowthLight::Pulse(GrowthLight::Look::STEADY);
	bool const roof = data[4 * 4 + 3] > 1.5f && !rec.ObjLit;		// A tunnel roof: the light of its lamps.
	if (!light.IsLoop && !roof) {
		// Slow waves over the map, so that neighbours are never in step and never far from it.
		float const x = float(rec.TcX) + _FxBaked[6 * 4 + 1];
		float const y = float(rec.TcY) + _FxBaked[6 * 4 + 2];
		double const now = RenderInterp::Game_Seconds();
		float const a = 6.2831853f * MotionMap::Phase(now, 5.3) + x * 0.013f + 2.1f * std::sin(y * 0.017f);
		float const b = 6.2831853f * MotionMap::Phase(now, 8.9) + y * 0.021f - 1.7f * std::sin(x * 0.011f);
		pulse = GrowthLight::Pulse(0.5f + 0.27f * std::sin(a) + 0.23f * std::sin(b));
	}
	int const foot = std::clamp(rec.TcSpritePtr->file.canvas_h / 2 - rec.TcFrame->y, -1024, 1023);
	data[5 * 4 + 0] = float(entry.X);
	data[5 * 4 + 1] = float(entry.Y);
	data[5 * 4 + 2] = float(entry.W + 4096 * entry.H);
	data[5 * 4 + 3] = float((off_x + 2048) + 4096 * (off_y + 2048));
	if (roof) {
		data[6 * 4 + 3] = GrowthLight::Roof_Word(held, pulse * _GrowthLightNow);		// The two before hold where the roof's lines lie.
	} else {
		data[6 * 4 + 0] = held + 8.0f * float(foot + 1024);
		data[6 * 4 + 1] = pulse * _GrowthLightNow;
	}
	if (data[8 * 4 + 3] <= 0.0f) {
		data[8 * 4 + 3] = float(img_w + 4096 * img_h);
	}

	float const reach = 3.0f;		// What a sway or a breath moves the picture by.
	float const lx0 = float(off_x) / held - reach;
	float const ly0 = float(off_y) / held - reach;
	float const lx1 = float(off_x + entry.W) / held + reach;
	float const ly1 = float(off_y + entry.H) / held + reach;
	float const x = float(rec.TcX);
	float const y = float(rec.TcY);
	uint32_t const base = uint32_t(_Vertices.size());
	_Vertices.push_back({ x + lx0, y + ly0, lx0, ly0, id, -2.0f });
	_Vertices.push_back({ x + lx1, y + ly0, lx1, ly0, id, -2.0f });
	_Vertices.push_back({ x + lx1, y + ly1, lx1, ly1, id, -2.0f });
	_Vertices.push_back({ x + lx0, y + ly1, lx0, ly1, id, -2.0f });
	GpuSpriteWorldItem item;
	item.BaseVertex = base;
	item.X0 = int32_t(std::floor(x + lx0));
	item.Y0 = int32_t(std::floor(y + ly0));
	item.X1 = int32_t(std::ceil(x + lx1));
	item.Y1 = int32_t(std::ceil(y + ly1));
	item.DepthMode = 1;
	_WorldItems.push_back(item);
}


/// The warp tag of a record drawn as a quad (GpuSprite_Set_Warp), or nullptr.
static WarpTag const * Warp_Of(SpriteRecord const & rec)
{
	return (rec.WarpIndex >= 0 && size_t(rec.WarpIndex) < _WarpTags.size()) ? &_WarpTags[size_t(rec.WarpIndex)] : nullptr;
}

/// A warped record's screen bounds, for the world items' draw order.
static void Warp_Bounds(SpriteRecord const & rec, WarpTag const & w, float & x0, float & y0, float & x1, float & y1)
{
	x0 = y0 = 1.0e9f;
	x1 = y1 = -1.0e9f;
	for (int k = 0; k < 4; k++) {
		x0 = std::min(x0, float(rec.X) + w.S[2 * k]);
		x1 = std::max(x1, float(rec.X) + w.S[2 * k]);
		y0 = std::min(y0, float(rec.Y) + w.S[2 * k + 1]);
		y1 = std::max(y1, float(rec.Y) + w.S[2 * k + 1]);
	}
}


void Emit_Cloak_Silhouette(SpriteRecord const & rec, AtlasEntry const & entry)
{
	int const halo = GPU_CLOAK_HALO;
	CloakPrim prim;
	prim.X0 = std::max(rec.ClipX0 - halo, 0);
	prim.Y0 = std::max(rec.ClipY0 - halo, 0);
	prim.X1 = rec.ClipX1 + halo;
	prim.Y1 = rec.ClipY1 + halo;
	prim.OX = rec.X;
	prim.OY = rec.Y;
	prim.AX = entry.X;
	prim.AY = entry.Y;
	prim.W = entry.W;
	prim.H = entry.H;
	std::memcpy(prim.Params, rec.CloakParams, sizeof(prim.Params));
	_CloakPrims.push_back(prim);
}


/// <summary>
/// Recognizes the Tiberium field-crystal subtype of GPU_FX_FLORA (SpriteFx_Tag_Tiberium_Field:
/// pod 3 + crystal mask 1, no sway, no breath). Excludes unrelated swaying/breathing foliage
/// and GPU_FX_TIBERIUM (Horde Defence units).
/// </summary>
static bool Is_Tiberium_Field_Crystal_Fx(FxTag const & tag)
{
	if (tag.Kind != GPU_FX_FLORA || tag.P[1] < 0.0f || tag.P[1] >= GPU_FX_WAY_STEP) {
		return false;
	}
	float const u = std::floor(tag.P[1] / 8.0f);
	float const pod = std::floor(u / 4.0f);
	float const sel = u - 4.0f * pod;
	float const sway = tag.P[2] - 256.0f * std::floor(tag.P[2] / 256.0f);
	float const breath = std::floor(tag.P[2] / 65536.0f);
	return std::fabs(pod - 3.0f) < 0.5f && std::fabs(sel - 1.0f) < 0.5f && sway < 0.5f && breath < 0.5f;
}


/// <summary>
/// True when fs_gpusprite.sc Fx_Source() displaces UVs (or warps the sampled artwork) for this FX tag.
/// ZoomDetail cannot propagate animated UV displacement, so UV-displacing sprites must stay out of ZoomDetail.
/// </summary>
static bool Fx_Displaces_Uv(FxTag const & tag)
{
	switch (tag.Kind) {
		case GPU_FX_FOLIAGE:
		case GPU_FX_VEIN:
		case GPU_FX_VEINHOLE:
		case GPU_FX_FLOATER:
			return true;
		case GPU_FX_FLORA: {
			if (tag.P[1] >= GPU_FX_WAY_STEP) {
				return true;
			}
			float const sway = tag.P[2] - 256.0f * std::floor(tag.P[2] / 256.0f);
			float const breath = std::floor(tag.P[2] / 65536.0f);
			return sway > 0.0f || breath > 0.0f;
		}
		case GPU_FX_CRATE:
			// Modes 3 (disappear lift) and 4 (capture scale) displace UVs in Fx_Crate_Source.
			return tag.P[0] >= 2.5f;
		case GPU_FX_SIGN_FX:
			// Mode 0 (CRT screen glitch) shifts horizontal bands when strength > 0.01 in Fx_Sign_Source.
			return tag.P[0] < 0.5f;
		default:
			return false;
	}
}


/// <summary>
/// Hero organic TC32 sprites (Tiberium field crystals, Floaters, Veinhole, vein field) that keep crisp 4x detail
/// within an aggregate TC32 atlas budget without tripping the general multi-frame atlas scale cap.
/// </summary>
static bool Is_Hero_Organic_Tc(SpriteRecord const & rec)
{
	if (rec.FxIndex >= 0 && size_t(rec.FxIndex) < _FxTags.size()) {
		FxTag const & tag = _FxTags[size_t(rec.FxIndex)];
		if (Is_Tiberium_Field_Crystal_Fx(tag) || tag.Kind == GPU_FX_FLOATER || tag.Kind == GPU_FX_VEINHOLE || tag.Kind == GPU_FX_VEIN) {
			return true;
		}
	}
	if (rec.TcSpritePtr != nullptr && !rec.TcSpritePtr->name.empty()) {
		std::string const & name = rec.TcSpritePtr->name;
		size_t const slash = name.find_last_of("\\/");
		char const * base = name.c_str() + ((slash != std::string::npos) ? slash + 1 : 0);
		auto starts_ci = [](char const * s, char const * prefix) {
			for (; *prefix != '\0'; ++s, ++prefix) {
				if (*s == '\0') return false;
				char const a = (*s >= 'a' && *s <= 'z') ? char(*s - 'a' + 'A') : *s;
				if (a != *prefix) return false;
			}
			return true;
		};
		if (starts_ci(base, "TIB2_") || starts_ci(base, "FLOATER") || starts_ci(base, "VEINHOLE") || starts_ci(base, "VEINS")) {
			return true;
		}
	}
	// A high bridge deck has a frame for every state of damage, of which few are ever in view, and it lies between heads and piers that show at 4x.
	return rec.Deck != 0 && rec.Shape != nullptr && rec.Shape->Get_Count() > 8;
}


/// <summary>
/// True for the body of a living plant (GpuSprite_Set_Frame_Mix) that shows at 4x. A view may hold scores of kinds with a frame for every step
/// of their round, more than the page takes. All frames of a round have that detail or none has: sharp ones among blurred ones would pulse. So
/// the whole round counts for the budget from the moment the plant comes into view.
/// </summary>
static bool Is_Round_In_Full(SpriteRecord const & rec, int count)
{
	if (rec.BldAnim || rec.TcBlend == BLEND_DARKEN) {
		return false;
	}
	auto found = _PlantRounds.find(rec.TcSpritePtr);
	if (found == _PlantRounds.end()) {
		if (rec.MixNext < 0) {
			return false;
		}
		uint64_t taken = 0;
		for (auto it = _PlantRounds.begin(); it != _PlantRounds.end();) {
			if (_EmitSerial - it->second.Drawn > 600u) {
				it = _PlantRounds.erase(it);
			} else {
				taken += it->second.Texels;
				++it;
			}
		}
		uint64_t const need = uint64_t(count / 2) * uint64_t(rec.TcFrame->w * 4 + 1) * uint64_t(rec.TcFrame->h * 4 + 1);
		uint64_t const budget = (uint64_t(_TcPageSize) * uint64_t(_TcPageSize)) / 4u;
		found = _PlantRounds.emplace(rec.TcSpritePtr, PlantRound{ _EmitSerial, (taken + need <= budget) ? need : 0u }).first;
	}
	found->second.Drawn = _EmitSerial;
	return found->second.Texels != 0;
}


/// <summary>
/// Turns a TC32 record into a quad over the TC32 crop, drawn from the RGBA page (true colour
/// only). Returns false when it could not be placed, in which case nothing was emitted.
/// </summary>

static bool Is_On_Page(tc32::TcFrameRT const * frame)
{
	auto const it = _TcCache.find(frame);
	return it != _TcCache.end() && _TcPage.Holds(it->second.Place);
}


static void Prune_Sign2x_Page(void)
{
	size_t live = 0;
	size_t out = 0;
	for (size_t i = 0; i < _Sign2xOnPage.size(); ++i) {
		// One not drawn for a while (its sign has its sheet, or is far away) gives its room back: on the page it is an idle picture like any other.
		auto const it = _TcCache.find(_Sign2xOnPage[i].Frame);
		if (it != _TcCache.end() && _TcPage.Holds(it->second.Place) && _EmitSerial - it->second.Used <= 60u) {
			live += _Sign2xOnPage[i].Texels;
			_Sign2xOnPage[out++] = _Sign2xOnPage[i];
		}
	}
	_Sign2xOnPage.resize(out);
	_Sign2xPageTexels = live;
}


static bool Sign2x_Page_Allows(size_t texels)
{
	if (!SignSheetMath::Stand_In_Page_Fits(_Sign2xPageTexels, texels)) {
		Prune_Sign2x_Page();
	}
	return SignSheetMath::Stand_In_Page_Fits(_Sign2xPageTexels, texels);
}


static void Record_Sign2x_Page(tc32::TcFrameRT const * frame, size_t texels)
{
	for (Sign2xPageEntry const & e : _Sign2xOnPage) {
		if (e.Frame == frame) {
			return;
		}
	}
	_Sign2xOnPage.push_back({ frame, texels });
	_Sign2xPageTexels += texels;
}


/// A frame of a HD picture at the density wanted. While a change of density goes on (or for a sign waiting for its sheet or held by room hold) it may come at another one.
static tc32::TcFrameRT const * Frame_At_Density(tc32::TcSprite const & sprite, int index, int wanted, int & got, bool defer = false, bool paced = false, int next_frame = -1)
{
	if (defer) {
		// Sign waiting for its 4x BC7 sheet: reuse 4x/2x already on page, or show 2x as soon as a side thread builds it
		// (asking only for current and next frame, within bounded page/RAM room, never building 2x/4x on the drawing thread).
		int const stand_scale = std::min(sprite.ScaleFor(wanted), 2);
		if (stand_scale > 1) {
			if (next_frame >= 0 && next_frame != index) {
				tc32::TcFrameRT const * fn = nullptr;
				if (sprite.Look(next_frame, 2, fn, false) != tc32::TcSprite::Held::TEXELS && (fn == nullptr || !Is_On_Page(fn))) {
					sprite.AskSign2x(next_frame);
				}
			}
			for (int const other : { 4, 2 }) {
				tc32::TcFrameRT const * instead = nullptr;
				if (sprite.ScaleFor(other) == other
					&& sprite.Look(index, other, instead, false) != tc32::TcSprite::Held::NO
					&& instead != nullptr && Is_On_Page(instead)) {
					got = other;
					return instead;
				}
			}
			tc32::TcFrameRT const * f2 = nullptr;
			tc32::TcSprite::Held const h2 = sprite.Look(index, 2, f2, false);
			if (h2 == tc32::TcSprite::Held::TEXELS && f2 != nullptr && f2->present) {
				size_t const need = f2->texels.size();
				if (need <= _TcChange.Place && Sign2x_Page_Allows(need)) {
					got = 2;
					return f2;
				}
			} else {
				sprite.AskSign2x(index);
			}
		}
		tc32::TcFrameRT const * f1 = nullptr;
		if (sprite.Look(index, 1, f1, false) != tc32::TcSprite::Held::NO && f1 != nullptr && Is_On_Page(f1)) {
			got = 1;
			return f1;
		}
		got = 1;
		return sprite.GetFrame(index);
	}
	int const scale = sprite.ScaleFor(wanted);
	tc32::TcFrameRT const * frame = nullptr;
	tc32::TcSprite::Held const held = sprite.Look(index, scale, frame, true);
	if (frame != nullptr && Is_On_Page(frame)) {
		got = scale;
		return frame;
	}
	bool const pacing = _TcChange.IsOn || paced;
	if (!pacing) {
		return sprite.GetFrameScaled(index, wanted, &got);
	}
	if (held == tc32::TcSprite::Held::TEXELS && frame->texels.size() <= _TcChange.Place) {
		got = scale;
		return frame;
	}
	if (held != tc32::TcSprite::Held::TEXELS) {
		sprite.Ask(index, scale, true);
	}
	for (int const other : { 4, 2, 1 }) {
		tc32::TcFrameRT const * instead = nullptr;
		if (other != scale && sprite.ScaleFor(other) == other && sprite.Look(index, other, instead) != tc32::TcSprite::Held::NO && instead != nullptr && Is_On_Page(instead)) {
			if (_TcChange.IsOn) {
				_TcChange.Waiting++;
			}
			got = other;
			return instead;
		}
	}
	// While 4x builds on side threads (e.g. after a view jump), show 2x from RAM if already ready before falling back to 1x.
	if (scale > 2 && sprite.ScaleFor(2) == 2) {
		tc32::TcFrameRT const * f2 = nullptr;
		if (sprite.Look(index, 2, f2) == tc32::TcSprite::Held::TEXELS && f2 != nullptr && f2->present && f2->texels.size() <= _TcChange.Place) {
			if (_TcChange.IsOn) {
				_TcChange.Waiting++;
			}
			got = 2;
			return f2;
		}
	}
	tc32::TcFrameRT const * const plain = sprite.GetFrame(index);
	size_t const texels = (plain != nullptr) ? plain->texels.size() * size_t(scale * scale) : 0u;
	if (!paced && (scale == 1 || texels <= _TcChange.Build)) {
		_TcChange.Build -= std::min(_TcChange.Build, texels);
		return sprite.GetFrameScaled(index, wanted, &got);
	}
	if (_TcChange.IsOn) {
		_TcChange.Waiting++;
	}
	got = 1;
	return plain;
}


bool Emit_Tc_Record(SpriteRecord const & rec, int sprite_index)
{
	int const log_w = rec.TcFrame->w;
	int const log_h = rec.TcFrame->h;
	int tc_scale = 1;
	tc32::TcFrameRT const * tc_frame = rec.TcFrame;
	bool is_optional = false;		// Its 4x may give way to 2x; for any other picture a full page is emptied or grows.
	bool hero_4x_new = false;
	uint64_t hero_4x_texels = 0;
	bool const glow = _Mode == 1 && rec.Glow[3] > 0.0f && rec.TcBlend == BLEND_OPAQUE && !rec.Cloak && rec.CloakGroup < 0;
	bool const sign_emissive = rec.SignDefer || rec.SignPaced || (rec.BldAnim && glow);
	if (!rec.Ui && (_BakeWorldSs > 1 || _TcChange.IsOn) && rec.TcSpritePtr != nullptr) {
		int want_scale = _BakeWorldSs;
		int const count = rec.Shape != nullptr ? rec.Shape->Get_Count() : 0;
		bool const hero_organic = Is_Hero_Organic_Tc(rec);
		is_optional = hero_organic || rec.MixNext >= 0;
		if (!hero_organic && count > 8 && rec.MixNext >= 0 && !Is_Round_In_Full(rec, count)) {
			want_scale = std::min(_BakeWorldSs, 2);
		}
		while (count > 4 && want_scale > 1 && (log_w * want_scale > 1024 || log_h * want_scale > 1024)) {
			want_scale = want_scale > 2 ? 2 : 1;	// 4 and 3 step down to 2 (GetFrameScaled reads 3 as 2), 2 to 1.
		}
		int got_scale = 1;
		FrameProf::Mark prof_build;
		tc32::TcFrameRT const * hi = Frame_At_Density(*rec.TcSpritePtr, rec.Frame, want_scale, got_scale, rec.SignDefer, rec.SignPaced, rec.SignNextFrame);
		prof_build.Stop(FrameProf::S_Hd_Build);
		// Cap aggregate optional 4x hero allocations to 25% of the current TC32 atlas page so dense scenes step down to 2x cleanly.
		if (hero_organic && hi != nullptr && hi->present && got_scale > 2
			&& hi->w == log_w * got_scale && hi->h == log_h * got_scale) {
			auto const held = _TcCache.find(hi);
			if (held == _TcCache.end() || !_TcPage.Holds(held->second.Place)) {
				uint64_t const need = uint64_t(hi->w + 1) * uint64_t(hi->h + 1);
				uint64_t const budget = (uint64_t(_TcPageSize) * uint64_t(_TcPageSize)) / 4u;
				if (_TcPage.Marked() + need > budget) {
					if (_TcChange.IsOn || rec.SignDefer || rec.SignPaced) {
						tc32::TcFrameRT const * f2 = nullptr;
						auto const h2 = rec.TcSpritePtr->Look(rec.Frame, 2, f2);
						if (f2 != nullptr && f2->present && (Is_On_Page(f2) || (h2 == tc32::TcSprite::Held::TEXELS && f2->texels.size() <= _TcChange.Place))) {
							hi = f2;
							got_scale = 2;
						} else {
							rec.TcSpritePtr->Ask(rec.Frame, 2, true);
							hi = rec.TcFrame;
							got_scale = 1;
						}
					} else {
						hi = rec.TcSpritePtr->GetFrameScaled(rec.Frame, 2, &got_scale);
					}
				} else {
					hero_4x_new = true;
					hero_4x_texels = need;
				}
			}
		}
		if (hi != nullptr && hi->present && hi->w == log_w * got_scale && hi->h == log_h * got_scale) {
			tc_frame = hi;
			tc_scale = got_scale;
		}
	}
	ThingLight const * const growth = (_Mode == 1 && !rec.Ui && !rec.Cloak) ? Thing_Light(rec, _BakeWorldSs > 1) : nullptr;
	bool const own_light = growth != nullptr && growth->IsKnown;
	AtlasEntry entry;
	bool const opt_4x = is_optional && tc_scale > 2;
	if (!rec.Ui && rec.TcSpritePtr != nullptr) {
		_TcShown[rec.TcSpritePtr] = own_light;
	}
	SignSheetMath::StandInLook sign_look;
	if (sign_emissive && !own_light) {
		sign_look.Active = true;
		if (glow) {
			float const raw_w = rec.Glow[3] - (rec.Glow[3] >= GLOW_SPARED ? GLOW_SPARED : 0.0f);
			if (raw_w > 0.5f) {
				float const code = std::floor((raw_w - 1.0f) * 0.25f);
				sign_look.Level = std::clamp(code / 63.0f, 0.0f, 1.0f);
				sign_look.Factor = std::clamp(raw_w - 1.0f - 4.0f * code, 0.0f, 2.0f);
				GpuPost_World_Grade(sign_look.Grade);
			}
		}
	}
	bool const defer_2x = rec.SignDefer && tc_scale > 1;
	bool const can_wait = (_TcChange.IsOn && !rec.Ui) || defer_2x;
	bool const was_on_page = defer_2x && Is_On_Page(tc_frame);
	if (Ensure_Tc_Frame(tc_frame, entry, own_light, opt_4x || can_wait, tc_scale, can_wait, sign_look)) {
		if (defer_2x && !was_on_page && tc_scale == 2) {
			Record_Sign2x_Page(tc_frame, tc_frame->texels.size());
		}
		if (hero_4x_new && tc_scale > 2) {
			_TcPage.Mark(entry.Place, size_t(hero_4x_texels));
		}
	} else {
		bool placed = false;
		// Optional 4x upscale failure falls back to 2x without flagging _TcOverflow when 2x succeeds.
		if (opt_4x && !rec.SignDefer && !rec.SignPaced && !_TcChange.IsOn && rec.TcSpritePtr != nullptr) {
			int got2 = 1;
			tc32::TcFrameRT const * hi2 = rec.TcSpritePtr->GetFrameScaled(rec.Frame, 2, &got2);
			if (hi2 != nullptr && hi2->present && got2 == 2 && hi2 != tc_frame
				&& hi2->w == log_w * 2 && hi2->h == log_h * 2
				&& Ensure_Tc_Frame(hi2, entry, own_light, false, 2, false, sign_look)) {
				tc_frame = hi2;
				tc_scale = 2;
				placed = true;
			}
		}
		// The page is full of the last density: what it has of this thing does until it has let go of some.
		for (int const other : { 4, 2, 1 }) {
			tc32::TcFrameRT const * instead = nullptr;
			if (!placed && _TcChange.IsOn && !defer_2x && !rec.Ui && rec.TcSpritePtr != nullptr && rec.TcSpritePtr->ScaleFor(other) == other
				&& rec.TcSpritePtr->Look(rec.Frame, other, instead) != tc32::TcSprite::Held::NO && Is_On_Page(instead)
				&& instead->w == log_w * other && instead->h == log_h * other && Ensure_Tc_Frame(instead, entry, own_light, true, other, true, sign_look)) {
				_TcChange.Waiting++;
				tc_frame = instead;
				tc_scale = other;
				placed = true;
			}
		}
		if (!placed && can_wait) {
			placed = Ensure_Tc_Frame(tc_frame, entry, own_light, tc_frame != rec.TcFrame, tc_scale, false, sign_look);	// It has nothing of it: this one gets of the reserve.
			if (placed && defer_2x && !was_on_page && tc_scale == 2) {
				Record_Sign2x_Page(tc_frame, tc_frame->texels.size());
			}
		}
		if (!placed) {
			if (tc_frame != rec.TcFrame) {
				tc_frame = rec.TcFrame;
				tc_scale = 1;
				if (!Ensure_Tc_Frame(tc_frame, entry, own_light, false, 1, false, sign_look)) {
					return false;
				}
			} else {
				return false;
			}
		}
	}
	// The frame this one turns into (GpuSprite_Set_Frame_Mix) lies in the page too, at the same scale and with the same crop. A picture with a
	// light of its growth has none: Emit_Growth_Light needs the same texel.
	AtlasEntry next;
	tc32::TcFrameRT const * into = nullptr;
	bool is_mixed = false;
	if (rec.MixNext >= 0 && rec.TcSpritePtr != nullptr && !rec.Ui && !rec.AlphaShadow && !own_light && rec.ZShape == nullptr && Warp_Of(rec) == nullptr) {
		int next_scale = 1;
		bool next_was_on_page = false;
		if (rec.SignDefer) {
			if (tc_scale == 1) {
				into = rec.TcSpritePtr->GetFrame(rec.MixNext);
			} else if (tc_scale == 2) {
				tc32::TcSprite::Held const h_next = rec.TcSpritePtr->Look(rec.MixNext, 2, into, false);
				next_was_on_page = (into != nullptr && Is_On_Page(into));
				if (!next_was_on_page) {
					if (!(h_next == tc32::TcSprite::Held::TEXELS && into != nullptr && into->present
						&& into->texels.size() <= _TcChange.Place && Sign2x_Page_Allows(into->texels.size()))) {
						rec.TcSpritePtr->AskSign2x(rec.MixNext);
						into = nullptr;
					}
				}
			} else if (rec.TcSpritePtr->Look(rec.MixNext, tc_scale, into, false) == tc32::TcSprite::Held::NO || into == nullptr || !Is_On_Page(into)) {
				into = nullptr;
			}
			next_scale = tc_scale;
		} else if (_TcChange.IsOn || rec.SignPaced) {
			// Without the next step the plant stands still for a few pictures.
			bool const has_texels = rec.TcSpritePtr->Look(rec.MixNext, tc_scale, into) == tc32::TcSprite::Held::TEXELS;
			if (into == nullptr || !(Is_On_Page(into) || (has_texels && into->texels.size() <= _TcChange.Place))) {
				rec.TcSpritePtr->Ask(rec.MixNext, tc_scale, true);
				if (_TcChange.IsOn) {
					_TcChange.Waiting++;
				}
				into = nullptr;
			}
			next_scale = tc_scale;
		} else if (rec.TcSpritePtr->Look(rec.MixNext, tc_scale, into) != tc32::TcSprite::Held::NO && into != nullptr && Is_On_Page(into)) {
			next_scale = tc_scale;
		} else {
			into = (tc_scale > 1) ? rec.TcSpritePtr->GetFrameScaled(rec.MixNext, tc_scale, &next_scale) : rec.TcSpritePtr->GetFrame(rec.MixNext);
		}
		bool const next_defer_2x = rec.SignDefer && tc_scale > 1;
		is_mixed = into != nullptr && into->present && next_scale == tc_scale && into->shadow == tc_frame->shadow
			&& into->x == tc_frame->x && into->y == tc_frame->y && into->w == tc_frame->w && into->h == tc_frame->h
			&& Ensure_Tc_Frame(into, next, false, tc_scale > 2 || next_defer_2x, tc_scale, next_defer_2x, sign_look);
		if (is_mixed && next_defer_2x && !next_was_on_page && tc_scale == 2) {
			Record_Sign2x_Page(into, into->texels.size());
		}
	}
	int const tc_slot = Ensure_Tc_Slot(rec.TcLight);
	if (tc_slot < 0) {
		return false;
	}
	int const levels = rec.TcLight->Levels();
	int band = 0;
	if (rec.TcLit) {
		band = Ensure_Band(levels);
		if (band < 0) {
			return false;
		}
	}

	// A frame drawn with a z-shape (garrison art) reads its depth from it as the 8-bit frame does; the crops differ in origin.
	AtlasEntry zentry;
	bool const zshape = rec.ZShape != nullptr;
	if (zshape && !Ensure_Frame(rec.ZShape, rec.ZFrame, true, zentry)) {
		return false;
	}

	/*
	 * Parameters as for an 8-bit sprite, with p2.w = 1 marking TC32: p0.z is the slot's first
	 * row in the TC32 light table, p4.z the unlit level ((levels - 1) >> 1, as TcBlitter uses).
	 * p0.w: below 0 less the frame's texels a pixel (the HD world target), else the full-detail mask's number.
	 * p1.z: below 0 less the share of the frame at p5.xy, which this one turns into.
	 */
	float * data = _DataStaging.data() + size_t(sprite_index) * size_t(DATA_TEXELS) * 4u;
	float const texels[DATA_TEXELS][4] = {
		{ float(entry.X), float(entry.Y), float(tc_slot * 2), (_BakeWorldSs > 1 || tc_scale > 1) ? -float(tc_scale) : 0.0f },
		{ rec.TcLit ? 1.0f : 0.0f, float(rec.TcBlend), is_mixed ? -rec.MixShare : 0.0f, (rec.AlphaShadow && rec.TcBlend == BLEND_DARKEN) ? -3.0f : (rec.TcTheater ? -2.0f : -1.0f) },
		{ float(GpuTerrain_Compute_Shade(rec.Intensity)), float(band), zshape ? 1.0f : 0.0f, 1.0f },
		{ float(rec.TcZ0), float(rec.TcF0), float(rec.TcDen), float(rec.TcNum) },
		{ float(rec.TcWrap), float(rec.TcRowTop - rec.TcY), float((levels - 1) >> 1), 0.0f },
		{ float(is_mixed ? next.X : zentry.X), float(is_mixed ? next.Y : zentry.Y), float(zentry.W), float(zentry.H) },
		{ zshape ? float(rec.ZPointX + rec.TcX - rec.X) : 0.0f, zshape ? float(rec.ZPointY + rec.TcY - rec.Y) : 0.0f, 0.0f, 0.0f },
		{ rec.ObjGain[0], rec.ObjGain[1], rec.ObjGain[2], rec.ObjLit ? 1.0f : 0.0f }
	};
	std::memcpy(data, texels, sizeof(texels));
	if (glow) {
		std::memcpy(data + 14 * 4, rec.Glow, sizeof(rec.Glow));
	}
	// A supersampled world holds the art's own detail already, so the detail pass over the magnified picture has no list then.
	// A tunnel roof takes its light from the ground's fields, which that pass has not.
	// Static Tiberium field crystals (GPU_FX_FLORA pod 3, zero sway/breath) keep crisp ZoomDetail;
	// UV-displacing animated FX (Floaters, Veinhole breathing, swaying/breathing flora, etc.) stay out so they never ghost.
	bool zd_fx_ok = rec.FxIndex < 0;
	if (!zd_fx_ok && size_t(rec.FxIndex) < _FxTags.size()) {
		FxTag const & tag = _FxTags[size_t(rec.FxIndex)];
		zd_fx_ok = !Fx_Displaces_Uv(tag) && Is_Tiberium_Field_Crystal_Fx(tag);
	}
	if (_BakeWorldSs <= 1 && tc_scale == 1 && _Mode == 1 && !rec.Ui && rec.TcBlend == BLEND_OPAQUE && !rec.Cloak && rec.CloakGroup < 0 && zd_fx_ok && !rec.GhostOnly && !rec.FlamesOnly && !rec.AirOnly && rec.Roof <= 0.0f && Warp_Of(rec) == nullptr && SignSheetMath::Stand_In_Key(sign_look) <= 1u) {
		ZoomDetailSprite detail;
		detail.Frame = rec.TcFrame;
		detail.PageX = entry.X;
		detail.PageY = entry.Y;
		detail.X = rec.TcX;
		detail.Y = rec.TcY;
		detail.ClipX0 = rec.TcClipX0;
		detail.ClipY0 = rec.TcClipY0;
		detail.ClipX1 = rec.TcClipX1;
		detail.ClipY1 = rec.TcClipY1;
		detail.Lit = data[1 * 4 + 0];
		detail.ShadeRow = data[2 * 4 + 0];
		detail.BandTable = data[2 * 4 + 1];
		detail.UnlitLevel = data[4 * 4 + 2];
		detail.LightRow = data[0 * 4 + 2];
		detail.DarkLamps = rec.DarkLamps && rec.Emis <= 0.0f && !rec.ObjLit;
		detail.BuildingAnim = rec.BldAnim;
		std::memcpy(detail.Glow, data + 14 * 4, sizeof(detail.Glow));
		detail.Glow[3] -= (detail.Glow[3] >= GLOW_SPARED) ? GLOW_SPARED : 0.0f;
		if (is_mixed) {
			detail.Next = into;
			detail.NextPageX = next.X;
			detail.NextPageY = next.Y;
			detail.Share = rec.MixShare;
		}
		data[0 * 4 + 3] = float(ZoomDetail_Add(detail));	// The mask's number (fs_gpusprite.sc), 0 none, OVERLAY more for an overlay.
	}
	/*
	 * A TC32 picture is lit by the baked maps of the 8-bit frame it stands for (or a further form's own), which lie in the atlas page beside: the
	 * fourteenth texel names their place and size and where this crop begins in them. The sun, the weather, the light at a unit and the light
	 * pass read them there. A structure's body has its z-shape in the sixth and seventh texel, so they cannot stand in those.
	 */
	int tc_mat = 0;
	bool tc_directed = false;
	if (_Mode == 1 && !rec.Ui && !rec.Cloak && rec.TcBlend != BLEND_DARKEN && rec.Shape != nullptr && bgfx::isValid(_MatPage)) {
		AtlasEntry maps;
		int map_x = 0;
		int map_y = 0;
		if (Ensure_Tc_Maps(rec, maps, map_x, map_y) && maps.Mat != GpuMaterialLook::MAT_NONE) {
			data[13 * 4 + 0] = float(maps.X + 4096 * maps.Y);
			data[13 * 4 + 1] = float(maps.W + 4096 * maps.H);
			data[13 * 4 + 2] = float(map_x);
			data[13 * 4 + 3] = float(map_y);
			tc_mat = maps.Mat;
			// The direction of the light at infantry and units, as for an 8-bit image (Emit_Record).
			if (rec.ObjLit && rec.ObjDir[3] > 0.0f && (maps.Mat == GpuMaterialLook::MAT_INFANTRY || maps.Mat == GpuMaterialLook::MAT_UNIT)) {
				float const share = std::max(rec.ObjDir[3], 1.0e-3f);
				data[4 * 4 + 3] = (rec.ObjDir[2] < 0.0f) ? -share : share;
				data[6 * 4 + 2] = rec.ObjDir[0];
				data[6 * 4 + 3] = rec.ObjDir[1];
				tc_directed = true;
			}
		}
	}
	// 1x GpuDepth R8 atlas rect in texel 15 for opaque, non-shadow TC32 sprites (infantry, buildings, terrain, overlays, anims).
	if (_Mode == 1 && !rec.Ui && rec.TcBlend == BLEND_OPAQUE && !rec.TcFrame->shadow && !rec.Cloak && rec.CloakGroup < 0
		&& !rec.GhostOnly && !rec.AirOnly && rec.Roof <= 0.0f) {
		GpuDepthFrameInfo depth_info;
		if (Resolve_Tc_Depth(rec, depth_info)) {
			int const dx = rec.TcFrame->x - int(depth_info.X);
			int const dy = rec.TcFrame->y - int(depth_info.Y);
			data[15 * 4 + 0] = float(depth_info.AtlasX);
			data[15 * 4 + 1] = float(depth_info.AtlasY);
			data[15 * 4 + 2] = float(int(depth_info.W) + 4096 * int(depth_info.H));
			data[15 * 4 + 3] = float((dx + 2048) + 4096 * (dy + 2048));
			if (!tc_directed && rec.ObjLit && rec.ObjDir[3] > 0.0f && rec.FxIndex < 0 && rec.BlockCellsX < 0 && !zshape) {
				float const share = std::max(rec.ObjDir[3], 1.0e-3f);
				data[4 * 4 + 3] = (rec.ObjDir[2] < 0.0f) ? -share : share;
				data[6 * 4 + 2] = rec.ObjDir[0];
				data[6 * 4 + 3] = rec.ObjDir[1];
				tc_directed = true;
			}
		}
	}
	// The glow of a structure (GpuSprite_Set_Emissive), or its dark lamps, as for an 8-bit image. Without either the picture's glow stays whole.
	if (_Mode == 1 && !tc_directed && rec.TcBlend == BLEND_OPAQUE && !rec.Ui && !rec.ObjLit && !rec.Cloak && rec.CloakGroup < 0) {
		if (rec.Emis > 0.0f && !glow) {
			data[6 * 4 + 2] = rec.Emis + (tc_frame->panes ? GpuMaterialLook::EM_PANES : 0.0f) + (tc_frame->neon ? GpuMaterialLook::EM_NEON : 0.0f);
		} else if (rec.DarkLamps && !glow && rec.FxIndex < 0) {
			data[6 * 4 + 2] = -1.0f;
		}
	}
	Emit_Weathering(data, rec, rec.TcY, log_w, log_h, rec.TcBlend);
	Emit_Damage(data, rec);
	Emit_Sun_Shade(data, rec);
	Emit_Tiberium_Fallout(data, rec, rec.TcY, log_h, rec.TcBlend);
	// A tunnel roof (GpuSprite_Set_Roof), as in Emit_Record. Its lines are in the 8-bit frame's pixels: texel 6 x, y = where this crop sits in it.
	if (rec.Roof > 0.0f && _Mode == 1 && rec.TcBlend == BLEND_OPAQUE && !zshape) {
		data[4 * 4 + 3] = rec.Roof;
		data[6 * 4 + 0] = float(rec.TcX - rec.X);
		data[6 * 4 + 1] = float(rec.TcY - rec.Y);
	}
	Emit_Block(data, rec, rec.TcX, rec.TcY, rec.TcBlend);
	if (rec.AirOnly) {
		Emit_Air_Plane(data, rec, rec.TcY);
	}
	float const fx_margin = float(Emit_Fx(data, rec, log_w, log_h, true));
	bool const mark = rec.ObjLit;
	WarpTag const * const warp = Warp_Of(rec);

	/*
	 * A painted shadow grows with the hour by as much as the 8-bit one it stands for, and one whose art has a hard rim gets the soft edge of the
	 * others (Emit_Record). One that brings a soft rim keeps its own; where that is narrow, it widens as the shadow grows and is the art's at
	 * noon. All in the fourteenth texel, which holds no maps for a shadow.
	 */
	float grow_right = 0.0f;
	float grow_up = 0.0f;
	float soft_margin = 0.0f;
	if (_Mode == 1 && rec.TcBlend == BLEND_DARKEN && !rec.Ui && warp == nullptr && log_w > 0 && log_h > 0 && log_w < 4096 && log_h < 4096) {
		float const reach = std::min(_ShadowReach * float(rec.ImageW), PAINTED_SHADOW_MAX_PX);
		if (reach > 0.0f) {
			data[13 * 4 + 0] = reach;
			grow_right = std::ceil(reach * PAINTED_SHADOW_DIR_X) + 1.0f;
			grow_up = std::ceil(reach * -PAINTED_SHADOW_DIR_Y) + 1.0f;
		}
		if (rec.SoftShadow && !rec.Cloak && rec.CloakGroup < 0 && rec.TcSpritePtr != nullptr) {
			if (!rec.TcSpritePtr->file.SoftShadows()) {
				data[13 * 4 + 1] = 1.0f + rec.ShadowLift;
			} else if (reach > 0.0f && rec.TcFrame->narrow_rim) {
				data[13 * 4 + 1] = -std::min(_ShadowReach / PAINTED_SHADOW_REACH_MOST, 1.0f);
			}
			if (data[13 * 4 + 1] != 0.0f) {
				soft_margin = CAST_SHADOW_MARGIN;
				_Stats.CastSoft++;
			}
		}
		if (reach > 0.0f || soft_margin > 0.0f) {
			data[8 * 4 + 3] = float(log_w + 4096 * log_h);
		}
	}
	// A vein laid onto a slope (veinramp.h) shows its image up to the slope's highest corner, above the image's own top.
	if (rec.TcBlend != BLEND_DARKEN && !zshape) {
		int const vein_grow_up = Vein_Warp_Grow_Up(rec.FxIndex);
		if (vein_grow_up > 0) {
			grow_up = std::max(grow_up, float(vein_grow_up));
		}
	}

	float x0 = float(rec.TcClipX0) - fx_margin - soft_margin;
	float x1 = float(rec.TcClipX1) + fx_margin + grow_right + soft_margin;
	float y0 = float(rec.TcClipY0) - fx_margin - grow_up - soft_margin;
	float y1 = float(rec.TcClipY1) + fx_margin + soft_margin;
	float lx0 = float(rec.TcClipX0 - rec.TcX) - fx_margin - soft_margin;
	float lx1 = float(rec.TcClipX1 - rec.TcX) + fx_margin + grow_right + soft_margin;
	float const ly0 = float(rec.TcClipY0 - rec.TcY) - fx_margin - grow_up - soft_margin;
	float const ly1 = float(rec.TcClipY1 - rec.TcY) + fx_margin + soft_margin;
	float const id = float(sprite_index);
	if (rec.ShadowPull != 0.0f && _Mode == 1 && rec.TcBlend == BLEND_DARKEN && warp == nullptr && rec.Shape != nullptr) {
		// A side the view cuts off stays where it is and shows another part of the shadow.
		float const foot = 0.5f * float(rec.Shape->Get_Width()) - float(rec.TcFrame->x);
		if (rec.TcClipX0 > rec.TcX) {
			lx0 = foot + (lx0 - foot) / (1.0f + rec.ShadowPull);
		} else {
			x0 += (lx0 - foot) * rec.ShadowPull;
		}
		if (rec.TcClipX1 < rec.TcX + log_w) {
			lx1 = foot + (lx1 - foot) / (1.0f + rec.ShadowPull);
		} else {
			x1 += (lx1 - foot) * rec.ShadowPull;
		}
	}

	uint32_t const base = uint32_t(_Vertices.size());
	if (warp != nullptr) {
		// Drawn as its quad; the TC32 image's pixels sit (X - TcX, Y - TcY) from the 8-bit image's.
		for (int k = 0; k < 4; k++) {
			_Vertices.push_back({ float(rec.X) + warp->S[2 * k], float(rec.Y) + warp->S[2 * k + 1],
				float(rec.X - rec.TcX) + warp->L[2 * k], float(rec.Y - rec.TcY) + warp->L[2 * k + 1], id, 0.0f });
		}
		Warp_Bounds(rec, *warp, x0, y0, x1, y1);
	} else {
	_Vertices.push_back({ x0, y0, lx0, ly0, id, 0.0f });
	_Vertices.push_back({ x1, y0, lx1, ly0, id, 0.0f });
	_Vertices.push_back({ x1, y1, lx1, ly1, id, 0.0f });
	_Vertices.push_back({ x0, y1, lx0, ly1, id, 0.0f });
	}

	if (rec.MirrorOnly) {
		Emit_Mirror_Only(base);
		return true;
	}
	if (rec.AirOnly) {
		Emit_Air_Cover(base);
		return true;
	}
	Emit_Hidden_Outline(rec, data, log_w, log_h, rec.TcBlend);
	Emit_Select_Shape(rec, data, log_w, log_h, rec.TcBlend);
	if (!rec.GhostOnly && !rec.FlamesOnly) {
		if (_CollectWorldItems) {
			if (rec.TcLiving) {
				GpuSprite_Split_Living_Quad(_Vertices, base, _TranslucentIndices);
			}
			GpuSpriteWorldItem item;
			item.BaseVertex = base;
			item.X0 = int32_t(std::floor(x0));
			item.Y0 = int32_t(std::floor(y0));
			item.X1 = int32_t(std::ceil(x1));
			item.Y1 = int32_t(std::ceil(y1));
			item.DepthMode = uint8_t(rec.TcDepthMode);
			item.Mark = mark;
			item.HasDecal = tc_mat == GpuMaterialLook::MAT_SMUDGE && rec.TcDepthMode < 2 && !mark;
			item.BldAnim = rec.BldAnim && rec.TcDepthMode == 1 && !mark && tc_mat == GpuMaterialLook::MAT_STRUCTURE;
			item.Deck = rec.Deck;
			_WorldItems.push_back(item);
		} else {
			uint32_t const start_index = uint32_t(_Indices.size());
			_Indices.push_back(base + 0);
			_Indices.push_back(base + 1);
			_Indices.push_back(base + 2);
			_Indices.push_back(base + 0);
			_Indices.push_back(base + 2);
			_Indices.push_back(base + 3);
			if (!_Batches.empty() && _Batches.back().DepthMode >= 0 && !_Batches.back().Overlay && !_Batches.back().VoxDepth) {
				_Batches.back().IndexCount += 6;
			} else {
				SpriteBatch batch;
				batch.DepthMode = rec.TcDepthMode;
				batch.Mark = mark;
				batch.StartIndex = start_index;
				batch.IndexCount = 6;
				_Batches.push_back(batch);
			}
		}
	}
	if (warp == nullptr) {
	if (own_light && _GrowthLightNow > 0.0f && _CollectWorldItems && rec.TcBlend == BLEND_OPAQUE && !rec.GhostOnly && !rec.FlamesOnly && !rec.Cloak && rec.CloakGroup < 0
		&& data[2 * 4 + 2] == 0.0f) {
		Emit_Growth_Light(rec, *growth, data, log_w, log_h, id);
	}
	Emit_Burn_Flame(rec, data, log_w, log_h, rec.TcClipX0, rec.TcClipY0, rec.TcClipX1, rec.TcClipY1, rec.TcX, rec.TcY, fx_margin, rec.TcBlend, id);

	Emit_Mirror(rec, rec.TcBlend, rec.TcDepthMode == 2, x0, y0, x1, y1, lx0, ly0, lx1, ly1, id);
	}

	if (rec.Cloak && !rec.Ui && rec.Shape != nullptr) {
		AtlasEntry silhouette;
		if (Ensure_Frame(rec.Shape, rec.Frame, false, silhouette)) Emit_Cloak_Silhouette(rec, silhouette);
	}
	_Stats.Drawn++;
	if (!rec.Ui) {
		_Stats.MatDrawn[tc_mat & 7]++;
	}
	_TcDrawn++;
	if (rec.SignDefer) {
		++_SignDeferDraws;
	}
	if (rec.TcLit) {
		_Stats.Lit++;
	}
	if (rec.TcBlend == BLEND_DARKEN) {
		_Stats.Darken++;
	} else if (rec.TcBlend != BLEND_OPAQUE) {
		_Stats.Translucent++;
	}
	return true;
}


/// <summary>
/// Turns one record into a quad and its parameter texels. Returns false when it could not be
/// placed, in which case nothing was emitted.
/// </summary>
bool Emit_Record(SpriteRecord const & rec, int sprite_index)
{
	bool const proj_shadow = _Mode == 1 && rec.ProjShadow && rec.ProjBodyShape != nullptr
		&& rec.Mode.Blend == BLEND_DARKEN && !rec.Ui && !rec.Cloak && rec.CloakGroup < 0;
	if (rec.ProjShadow && !proj_shadow) {
		// Never fall through to stock rec.Shape emission with proj_abs in rec.Clip (would bleed adjacent atlas sprites).
		return false;
	}

	/*
	 * In true colour a TC32 frame is drawn from its own art, where the CPU sidecar path drew it.
	 * If it cannot be placed this frame, the 8-bit frame stands in (as in parity).
	 */
	if (!proj_shadow && _Mode == 1 && rec.Tc32 && rec.TcFrame != nullptr) {
		if (rec.TcClipX1 <= rec.TcClipX0 || rec.TcClipY1 <= rec.TcClipY0) {
			return false;	// An empty or fully clipped TC32 frame: the CPU drew nothing either.
		}
		if (rec.TcLight != nullptr && Emit_Tc_Record(rec, sprite_index)) {
			return true;
		}
	}

	if (rec.Mode.NotDrawn != ND_NONE) {
		_Stats.NotDrawn[rec.Mode.NotDrawn]++;
		return false;
	}

	AtlasEntry entry;
	bool placed = false;
	if (proj_shadow) {
		placed = Ensure_Frame(rec.ProjBodyShape, rec.ProjBodyFrame, false, entry);
		if (placed && (entry.LowestRow < 0 || entry.W <= 0 || entry.H <= 0 || entry.W >= 4096 || entry.H >= 4096)) {
			return false;
		}
	} else if (rec.GpuVoxJob >= 0) {
		/*
		 * GPU voxels (gpuvoxel.h): the image is made on the voxel page by this frame's compute
		 * passes; it has no 8-bit copy. Drawn only on true-colour frames, where it was made.
		 */
		int page_x = 0;
		int page_y = 0;
		if (!(_Mode == 1 && GpuVoxel_Job_Place(rec.GpuVoxJob, page_x, page_y))) {
			// A failed job (the object was drawn again on the CPU) or no room this frame (counted by [GPUVOXEL]).
			_Stats.NotDrawn[ND_PIXELS]++;
			return false;
		}
		entry.X = page_x + rec.GpuVoxSrcX;
		entry.Y = page_y + rec.GpuVoxSrcY;
		entry.W = rec.ImageW;
		entry.H = rec.ImageH;
		placed = true;
	} else if (rec.Shape != nullptr) {
		placed = Ensure_Frame(rec.Shape, rec.Frame, false, entry);
	} else if (size_t(rec.PixelOffset) + size_t(rec.ImageW) * size_t(rec.ImageH) <= _Pixels.size()) {
		// Voxel and block images are copied per frame, but placed once per distinct content.
		uint8_t const * pixels = _Pixels.data() + rec.PixelOffset;
		uint64_t const hash = Hash_Bytes(pixels, size_t(rec.ImageW) * size_t(rec.ImageH), Content_Seed(rec.ImageW, rec.ImageH, false));
		placed = Ensure_Content(hash, pixels, rec.ImageW, rec.ImageH, entry);
	}
	if (!placed) {
		_Stats.NoAtlas++;
		return false;
	}

	AtlasEntry zentry;
	if (rec.ZShape != nullptr && !Ensure_Frame(rec.ZShape, rec.ZFrame, true, zentry)) {
		if (rec.ZShape->Is_RLE_Compressed(rec.ZFrame)) {
			_Stats.NotDrawn[ND_ZSOURCE]++;
		} else {
			_Stats.NoAtlas++;
		}
		return false;
	}

	int const slot = Ensure_Slot(rec.Convert, rec.Remap);
	if (slot < 0) {
		_Stats.NoTable++;
		return false;
	}

	bool lit = rec.Mode.Lit && rec.Convert->Intensity_Translator() != nullptr && rec.Convert->Intensity_Levels() > 0;
	int band = 0;
	if (lit) {
		band = Ensure_Band(rec.Convert->Intensity_Levels());
		if (band < 0) {
			_Stats.NoTable++;
			return false;
		}
	}

	int const origin_x = proj_shadow ? rec.ProjBodyX : rec.X;
	int const origin_y = proj_shadow ? rec.ProjBodyY : rec.Y;

	float * data = _DataStaging.data() + size_t(sprite_index) * size_t(DATA_TEXELS) * 4u;
	float const texels[DATA_TEXELS][4] = {
		{ float(entry.X), float(entry.Y), Lut_Slot_Code(slot), (!proj_shadow && rec.Mode.NoTrans) ? 1.0f : 0.0f },
		{ (!proj_shadow && lit) ? 1.0f : 0.0f, float(rec.Mode.Blend), float(rec.Mode.AlphaTest), float(rec.LightX) },
		{ float(GpuTerrain_Compute_Shade(rec.Intensity)), float(band), (!proj_shadow && rec.ZShape != nullptr) ? 1.0f : 0.0f, 0.0f },
		{ float(rec.Z0), float(rec.F0), float(rec.Den), float(rec.Num) },
		{ float(rec.Wrap), float(rec.RowTop - origin_y), 0.0f, 0.0f },
		{ float(zentry.X), float(zentry.Y), float(zentry.W), float(zentry.H) },
		{ float(rec.ZPointX), float(rec.ZPointY), 0.0f, 0.0f },
		{ proj_shadow ? 0.0f : rec.ObjGain[0], proj_shadow ? 0.0f : rec.ObjGain[1], proj_shadow ? 0.0f : rec.ObjGain[2], (!proj_shadow && rec.ObjLit) ? 1.0f : 0.0f }
	};
	std::memcpy(data, texels, sizeof(texels));
	if (!proj_shadow) {
		Emit_Weathering(data, rec, rec.Y, entry.W, entry.H, rec.Mode.Blend);
		Emit_Damage(data, rec);
	}
	Emit_Sun_Shade(data, rec);
	if (!proj_shadow) {
		Emit_Tiberium_Fallout(data, rec, rec.Y, entry.H, rec.Mode.Blend);
		Emit_Apron(data, rec);
		// A tunnel roof (GpuSprite_Set_Roof): its code in the fifth texel's free w.
		if (rec.Roof > 0.0f && _Mode == 1 && rec.Mode.Blend == BLEND_OPAQUE) {
			data[4 * 4 + 3] = rec.Roof;
		}
		Emit_Block(data, rec, rec.X, rec.Y, rec.Mode.Blend);
	}
	// Building glow: the share in the seventh texel's free z (read only where the image carries structure maps).
	if (_Mode == 1 && rec.Emis > 0.0f && !rec.ObjLit && !rec.Cloak && rec.CloakGroup < 0 && rec.GpuVoxJob < 0 && rec.VoxTcQuad < 0
		&& entry.Mat == GpuMaterialLook::MAT_STRUCTURE) {
		data[6 * 4 + 2] = rec.Emis;
	} else if (_Mode == 1 && rec.DarkLamps && rec.Emis <= 0.0f && rec.Mode.Blend == BLEND_OPAQUE
		&& !rec.Ui && !rec.ObjLit && !rec.Cloak && rec.CloakGroup < 0 && rec.GpuVoxJob < 0 && rec.VoxTcQuad < 0
		&& (rec.FxIndex < 0 || (size_t(rec.FxIndex) < _FxTags.size()
			&& (_FxTags[size_t(rec.FxIndex)].Kind == GPU_FX_FRAME_BLEND || _FxTags[size_t(rec.FxIndex)].Kind == GPU_FX_FRAME_FADE)))) {
		data[6 * 4 + 2] = -1.0f;
	}
	bool const mark = rec.ObjLit && _Mode == 1 && rec.Mode.Blend == BLEND_OPAQUE;
	WarpTag const * const warp = Warp_Of(rec);
	if (warp != nullptr) {
		data[1 * 4 + 3] = -1.0f;	// A quad has no first column: the light is read under each pixel.
	}

	/*
	 * True-colour frames: a voxel image with a true-colour twin is drawn from the voxel page
	 * instead of the 8-bit atlas (p2.w = 2, p0.xy its place there). Same quad, colour table slot,
	 * light, depth and blend as the 8-bit image it stands for.
	 */
	bool const gpu_vox = rec.GpuVoxJob >= 0;	// p0.xy is already its place on the voxel page.
	if (_Mode == 1 && (gpu_vox || (rec.VoxTcQuad >= 0 && Voxel_Tc_Usable(rec)))) {
		if (!gpu_vox) {
			data[0] = float(rec.VoxTcX);
			data[1] = float(rec.VoxTcY);
		}
		data[2 * 4 + 3] = 2.0f;
		_VoxTcStats.Drawn++;
		/*
		 * Smooth vehicles (gpuvoxel.h GpuVoxel_Job_Hi): p0.w = -(1 + x + 4096 y), the place of this record's
		 * image on the hi page. A GPU voxel record never draws index 0, so p0.w is otherwise 0 here.
		 */
		int hi_x = 0;
		int hi_y = 0;
		int hi_scale = 0;
		if (gpu_vox && GpuVoxel_Job_Hi(rec.GpuVoxJob, hi_x, hi_y, hi_scale)) {
			hi_x += hi_scale * rec.GpuVoxSrcX;
			hi_y += hi_scale * rec.GpuVoxSrcY;
			if (hi_x >= 0 && hi_y >= 0 && hi_x < 4096 && hi_y < 4096) {
				data[0 * 4 + 3] = -float(1 + hi_x + 4096 * hi_y);
			}
		}
		/*
		 * Direction-aware light (docs/gpu_lighting.md section 17): the object light's direction
		 * in the free slots: x, y in texel 6 z/w, the share in texel 4 w, signed by the
		 * direction's z (toward the viewer). Zero share: the gain is used as it is.
		 */
		if (rec.ObjLit && rec.ObjDir[3] > 0.0f) {
			float const share = std::max(rec.ObjDir[3], 1.0e-3f);
			data[4 * 4 + 3] = (rec.ObjDir[2] < 0.0f) ? -share : share;
			data[6 * 4 + 2] = rec.ObjDir[0];
			data[6 * 4 + 3] = rec.ObjDir[1];
		}
	} else if (!proj_shadow && _Mode == 1 && rec.ObjLit && rec.ObjDir[3] > 0.0f
		&& (entry.Mat == GpuMaterialLook::MAT_INFANTRY || entry.Mat == GpuMaterialLook::MAT_UNIT)) {
		// Infantry and SHP units with baked maps take the same direction, so the sprite pass can shade their light by the baked normals.
		float const share = std::max(rec.ObjDir[3], 1.0e-3f);
		data[4 * 4 + 3] = (rec.ObjDir[2] < 0.0f) ? -share : share;
		data[6 * 4 + 2] = rec.ObjDir[0];
		data[6 * 4 + 3] = rec.ObjDir[1];
	}

	/*
	 * GPU voxels, per-pixel depth (docs/gpu_voxels.md section 10): p2.z = 2, texel 5 = the image's
	 * place on the depth page, the depth key of its top row's ground row, 1 / depth page size.
	 * The record writes depth; the key a pixel writes is never deeper than the stepped record's
	 * at the image's front foot (GPU_VOXEL_DEPTH_NEAR covers the record's rounding there).
	 */
	int depth_mode = rec.Mode.DepthMode;
	uint16_t vox_depth_idx = 0;
	int vox_depth_size = 0;
	// The Floater's sway reads its image outside the quad's own pixels, where the depth page holds no depth of it.
	bool const fx_moves = rec.FxIndex >= 0 && size_t(rec.FxIndex) < _FxTags.size() && _FxTags[size_t(rec.FxIndex)].Kind == GPU_FX_FLOATER;
	if (gpu_vox && (rec.GpuVoxDepth || rec.AirOnly) && !rec.MirrorOnly && !fx_moves && _Mode == 1 && GpuVoxel_Depth_Page(&vox_depth_idx, &vox_depth_size) && vox_depth_size > 0) {
		int const q = VOXTC_QUADS - 1;
		data[2 * 4 + 2] = 2.0f;
		data[5 * 4 + 0] = float(entry.X - (q % 2) * VOXTC_QUAD);
		data[5 * 4 + 1] = float(entry.Y - (q / 2) * VOXTC_QUAD);
		data[5 * 4 + 2] = float(GPU_SCROLL - rec.Y + rec.ZDepth - GPU_VOXEL_DEPTH_NEAR + (rec.AirOnly ? rec.AirPush : 0));
		data[5 * 4 + 3] = 1.0f / float(vox_depth_size);
		depth_mode = 2;
		if ((rec.WaterLine > 0.0f || rec.WaterClipCode > 0.5f || rec.WaterWet > 0.005f) && rec.Mode.Blend == BLEND_OPAQUE) {
			data[13 * 4 + 0] = rec.WaterLine;
			data[13 * 4 + 1] = rec.WaterClipCode;
			data[13 * 4 + 2] = rec.WaterWet;
			data[13 * 4 + 3] = Waterline::FOAM_PX;
		}
	} else if (rec.AirOnly) {
		Emit_Air_Plane(data, rec, rec.Y);
	}
	Emit_Body_Front(data, rec);

	// Sprite effects (after the voxel twin set p2.w): the kind, parameters and the quad's margin.
	float const fx_margin = proj_shadow ? 0.0f : float(Emit_Fx(data, rec, entry.W, entry.H));

	/*
	 * A painted shadow drawn longer (GpuSprite_Set_Painted_Shadow): the image size in the ninth
	 * texel's w (free on a darkening record) and the quad grown toward the shadow's far end.
	 */
	float grow_right = 0.0f;
	float grow_up = 0.0f;
	bool const shadow_image = !proj_shadow && warp == nullptr && _Mode == 1 && rec.Mode.Blend == BLEND_DARKEN && !rec.Ui && rec.FxIndex < 0
		&& entry.W > 0 && entry.H > 0 && entry.W < 4096 && entry.H < 4096;
	if (shadow_image && _ShadowReach > 0.0f) {
		data[8 * 4 + 3] = float(entry.W + 4096 * entry.H);
		float const reach = std::min(_ShadowReach * float(entry.W), PAINTED_SHADOW_MAX_PX);
		grow_right = std::ceil(reach * PAINTED_SHADOW_DIR_X) + 1.0f;
		grow_up = std::ceil(reach * -PAINTED_SHADOW_DIR_Y) + 1.0f;
	}
	// A vein laid onto a slope (veinramp.h) shows its image up to the slope's highest corner, above the image's own top.
	if (!proj_shadow && rec.ZShape == nullptr) {
		int const vein_grow_up = Vein_Warp_Grow_Up(rec.FxIndex);
		if (vein_grow_up > 0) {
			grow_up = std::max(grow_up, float(vein_grow_up));
		}
	}
	/*
	 * A painted shadow of the world with a soft edge (structures, vehicles and their voxel shadows, infantry, aircraft,
	 * trees, overlays): the thirteenth texel's z is 1 + the caster's height above the ground (leptons), the image size as
	 * above and room for the edge on every side. Every darkening record is an 8-bit atlas image (a GPU voxel job never
	 * darkens: Gpu_Voxel_Record_Ok), so the shader can read its texels round the pixel.
	 */
	float soft_margin = 0.0f;
	if (shadow_image && rec.SoftShadow && rec.GpuVoxJob < 0 && !rec.Cloak && rec.CloakGroup < 0) {
		data[8 * 4 + 3] = float(entry.W + 4096 * entry.H);
		data[12 * 4 + 2] = 1.0f + rec.ShadowLift;
		soft_margin = CAST_SHADOW_MARGIN;
		_Stats.CastSoft++;
	}

	float x0 = float(rec.ClipX0) - fx_margin - soft_margin;
	float x1 = float(rec.ClipX1) + fx_margin + grow_right + soft_margin;
	float y0 = float(rec.ClipY0) - fx_margin - grow_up - soft_margin;
	float y1 = float(rec.ClipY1) + fx_margin + soft_margin;
	float lx0 = float(rec.ClipX0 - rec.X) - fx_margin - soft_margin;
	float lx1 = float(rec.ClipX1 - rec.X) + fx_margin + grow_right + soft_margin;
	float ly0 = float(rec.ClipY0 - rec.Y) - fx_margin - grow_up - soft_margin;
	float ly1 = float(rec.ClipY1 - rec.Y) + fx_margin + soft_margin;
	if (proj_shadow) {
		ProjShadowMath::Params const sp = ProjShadowMath::Make_Params(entry.LowestRow, _ShadowStretch);
		ProjShadowMath::Bounds const pb = ProjShadowMath::Projected_Bounds(sp, entry.W, entry.H);
		int const clip_x0 = std::max(rec.ClipX0, origin_x + pb.X0);
		int const clip_y0 = std::max(rec.ClipY0, origin_y + pb.Y0);
		int const clip_x1 = std::min(rec.ClipX1, origin_x + pb.X1);
		int const clip_y1 = std::min(rec.ClipY1, origin_y + pb.Y1);
		if (clip_x1 <= clip_x0 || clip_y1 <= clip_y0) {
			return false;
		}
		data[8 * 4 + 0] = sp.FootY;
		data[8 * 4 + 1] = sp.Sx;
		data[8 * 4 + 2] = sp.Sy;
		data[8 * 4 + 3] = float(entry.W + 4096 * entry.H);
		data[12 * 4 + 2] = -1.0f;
		x0 = float(clip_x0);
		x1 = float(clip_x1);
		y0 = float(clip_y0);
		y1 = float(clip_y1);
		lx0 = float(clip_x0 - origin_x);
		lx1 = float(clip_x1 - origin_x);
		ly0 = float(clip_y0 - origin_y);
		ly1 = float(clip_y1 - origin_y);
		_Stats.CastSoft++;
	}
	float const id = float(sprite_index);

	uint32_t const base = uint32_t(_Vertices.size());
	if (warp != nullptr) {
		for (int k = 0; k < 4; k++) {
			_Vertices.push_back({ float(rec.X) + warp->S[2 * k], float(rec.Y) + warp->S[2 * k + 1], warp->L[2 * k], warp->L[2 * k + 1], id, 0.0f });
		}
		Warp_Bounds(rec, *warp, x0, y0, x1, y1);
	} else {
	_Vertices.push_back({ x0, y0, lx0, ly0, id, 0.0f });
	_Vertices.push_back({ x1, y0, lx1, ly0, id, 0.0f });
	_Vertices.push_back({ x1, y1, lx1, ly1, id, 0.0f });
	_Vertices.push_back({ x0, y1, lx0, ly1, id, 0.0f });
	}

	if (rec.MirrorOnly) {
		Emit_Mirror_Only(base);
		return true;
	}
	if (rec.AirOnly) {
		Emit_Air_Cover(base);
		return true;
	}
	Emit_Hidden_Outline(rec, data, rec.ImageW, rec.ImageH, rec.Mode.Blend);
	Emit_Select_Shape(rec, data, rec.ImageW, rec.ImageH, rec.Mode.Blend);
	if (rec.GhostOnly) {
		if (rec.CopyOnly && warp == nullptr) {
			Emit_Mirror(rec, rec.Mode.Blend, depth_mode == 2, x0, y0, x1, y1, lx0, ly0, lx1, ly1, id);
		}
		return true;
	}
	if (rec.FlamesOnly) {
		if (warp == nullptr) {
			Emit_Burn_Flame(rec, data, entry.W, entry.H, rec.ClipX0, rec.ClipY0, rec.ClipX1, rec.ClipY1, rec.X, rec.Y, fx_margin, rec.Mode.Blend, id);
		}
		return true;
	}

	/*
	 * Vehicles lit per pixel (docs/gpu_lighting.md section 18): an opaque, untagged, uncloaked GPU
	 * voxel image with per-pixel depth, lit per object, carries p7.a = 2.0 so it shares batches
	 * with other VoxDepth records without splitting on u_spriteMat.
	 */
	bool const vox_lit = _VoxLitBake && mark && depth_mode == 2 && data[2 * 4 + 2] > 1.5f && data[2 * 4 + 3] < 3.5f && !rec.Cloak;
	bool const vox_depth = depth_mode == 2 && data[2 * 4 + 2] > 1.5f;
	if (vox_lit) {
		data[7 * 4 + 3] = 2.0f;
	}

	if (_CollectWorldItems) {
		GpuSpriteWorldItem item;
		item.BaseVertex = base;
		item.X0 = int32_t(std::floor(x0));
		item.Y0 = int32_t(std::floor(y0));
		item.X1 = int32_t(std::ceil(x1));
		item.Y1 = int32_t(std::ceil(y1));
		item.DepthMode = uint8_t(depth_mode);
		item.Mark = mark;
		item.VoxDepth = vox_depth;
		item.VoxLit = vox_lit;
		item.NoBlend = vox_depth && mark && data[2 * 4 + 3] < 3.5f && !rec.Cloak && rec.Mode.Blend == BLEND_OPAQUE;
		item.HasDecal = (entry.Mat == GpuMaterialLook::MAT_SMUDGE && depth_mode < 2 && !mark);
		item.BldAnim = rec.BldAnim && depth_mode == 1 && !mark && entry.Mat == GpuMaterialLook::MAT_STRUCTURE;
		item.Deck = rec.Deck;
		_WorldItems.push_back(item);
	} else {
		uint32_t const start_index = uint32_t(_Indices.size());
		_Indices.push_back(base + 0);
		_Indices.push_back(base + 1);
		_Indices.push_back(base + 2);
		_Indices.push_back(base + 0);
		_Indices.push_back(base + 2);
		_Indices.push_back(base + 3);
		if (!_Batches.empty() && _Batches.back().DepthMode >= 0 && !_Batches.back().Overlay && !_Batches.back().VoxDepth) {
			_Batches.back().IndexCount += 6;
		} else {
			SpriteBatch batch;
			batch.DepthMode = depth_mode;
			batch.Mark = mark;
			batch.StartIndex = start_index;
			batch.IndexCount = 6;
			_Batches.push_back(batch);
		}
	}
	if (warp == nullptr) {
	Emit_Mirror(rec, rec.Mode.Blend, depth_mode == 2, x0, y0, x1, y1, lx0, ly0, lx1, ly1, id);
	Emit_Burn_Flame(rec, data, entry.W, entry.H, rec.ClipX0, rec.ClipY0, rec.ClipX1, rec.ClipY1, rec.X, rec.Y, fx_margin, rec.Mode.Blend, id);
	}

	_Stats.Drawn++;
	if (!rec.Ui) {
		_Stats.MatDrawn[entry.Mat & 7]++;
	}
	if (rec.Cloak && !rec.Ui) Emit_Cloak_Silhouette(rec, entry);
	/*
	 * Unit shadows from lights: an opaque image of a casting unit hands its casters to the light
	 * pass with its place in the 8-bit atlas (valid until the next bake). Its own darkened
	 * shadow, translucent parts, index-0-drawing blits and tagged (cloaked) images cast nothing.
	 */
	if (rec.CastCount > 0 && !rec.Ui && !rec.Cloak && rec.Mode.Blend == BLEND_OPAQUE && !rec.Mode.NoTrans
		&& rec.GpuVoxJob < 0 && rec.CastFirst >= 0 && size_t(rec.CastFirst + rec.CastCount) <= _CastDescs.size()) {
		for (int k = 0; k < rec.CastCount; ++k) {
			GpuLightCaster c = _CastDescs[size_t(rec.CastFirst + k)];
			c.Shape = GPU_CAST_OUTLINE;
			c.AX = float(entry.X);
			c.AY = float(entry.Y);
			c.W = float(entry.W);
			c.H = float(entry.H);
			c.OX = float(rec.X);
			c.OY = float(rec.Y);
			_CastPrims.push_back(c);
		}
	}
	if (lit) {
		_Stats.Lit++;
	}
	if (rec.Mode.Blend == BLEND_DARKEN) {
		_Stats.Darken++;
	} else if (rec.Mode.Blend != BLEND_OPAQUE) {
		_Stats.Translucent++;
	}
	if (rec.Mode.Warp) {
		_Stats.Predator++;
	}
	if (rec.ZShape != nullptr) {
		_Stats.ZShape++;
	}
	if (rec.Mode.AlphaTest != 0) {
		_Stats.AlphaTest++;
	}
	if (rec.Mode.NoTrans) {
		_Stats.NoTrans++;
	}
	return true;
}


/// <summary>
/// Adds a record if the destination is one the tactical view is built in and something of it
/// is inside the tactical view. drawn_abs is the CPU's clipped rectangle, absolute.
/// </summary>
SpriteRecord * New_Record(Surface const & surface, Rect const & drawn_abs, int kind)
{
	if (&surface != CompositeSurface && &surface != TileSurface) {
		return nullptr;
	}
	Rect const clip = Intersect(drawn_abs, TacticalRect);
	if (!clip.Is_Valid()) {
		return nullptr;
	}
	_Stats.Recorded[kind]++;
	if ((int)_Records.size() >= MAX_SPRITES * 2) {
		_Stats.Overflow++;
		return nullptr;
	}
	_Records.emplace_back();
	_LastAnyRecord = int(_Records.size()) - 1;
	SpriteRecord & rec = _Records.back();
	rec.Kind = kind;
	rec.Ui = GpuSprite_Ui_Depth > 0 && &surface == CompositeSurface;
	rec.ObjLit = _ObjLightOn && !rec.Ui && &surface == CompositeSurface;
	rec.SunShade = (_SunShade > 0.0f && !rec.Ui && &surface == CompositeSurface) ? _SunShade : 0.0f;
	rec.Roof = (_Roof > 0.0f && !rec.Ui && &surface == CompositeSurface) ? _Roof : 0.0f;
	if (_BlockCellsX >= 0 && !rec.Ui) {
		rec.BlockCellsX = _BlockCellsX;
		rec.BlockCellsY = _BlockCellsY;
		rec.BlockX = _BlockX - TacticalRect.X;
		rec.BlockY = _BlockY - TacticalRect.Y;
		rec.BlockZ = _BlockZ;
	}
	rec.MirrorRow = (_MirrorOn && !rec.Ui && &surface == CompositeSurface) ? _MirrorRow : INT_MIN;
	rec.CastSoft = _CastShadows && _CastShadowScope > 0 && !rec.Ui;
	rec.SoftShadow = _CastShadows && !rec.Ui;
	rec.ShadowLift = rec.SoftShadow ? _ShadowLift : 0.0f;
	rec.ShadowPull = !rec.Ui ? _ShadowPull : 0.0f;
	rec.FlamesOnly = _FlamesOnly && !rec.Ui;
	if (_MixNext >= 0 && _MixShare > 0.0f && !rec.Ui) {
		rec.MixNext = _MixNext;
		rec.MixShare = _MixShare;
	}
	rec.AlphaShadow = _AlphaShadow;
	if (_Glow[3] > 0.0f && !rec.Ui && &surface == CompositeSurface) {
		std::memcpy(rec.Glow, _Glow, sizeof(rec.Glow));
	}
	rec.WaterLine = (!rec.Ui && &surface == CompositeSurface) ? _WaterLine : 0.0f;
	rec.WaterClipCode = (!rec.Ui && &surface == CompositeSurface) ? _WaterClipCode : 0.0f;
	rec.WaterWet = (!rec.Ui && &surface == CompositeSurface) ? _WaterWet : 0.0f;
	if (_OpenCloakGroup >= 0 && !rec.Ui) {
		rec.CloakGroup = _OpenCloakGroup;
	}
	if (rec.ObjLit) {
		rec.ObjGain[0] = _ObjLightGain[0];
		rec.ObjGain[1] = _ObjLightGain[1];
		rec.ObjGain[2] = _ObjLightGain[2];
		std::memcpy(rec.ObjDir, _ObjLightDir, sizeof(rec.ObjDir));
	}
	if (_CastSetCount > 0 && !rec.Ui && &surface == CompositeSurface) {
		rec.CastFirst = _CastSetFirst;
		rec.CastCount = _CastSetCount;
	}
	if (_BldAnim && !rec.Ui && &surface == CompositeSurface) {
		rec.BldAnim = true;
	}
	if (_SignDefer && !rec.Ui && &surface == CompositeSurface) {
		rec.SignDefer = true;
		rec.SignNextFrame = _SignDeferNext;
	}
	if (_SignPaced && !rec.Ui && &surface == CompositeSurface) {
		rec.SignPaced = true;
	}
	if (_EmLevel > 0.0f && !rec.Ui && (&surface == CompositeSurface || &surface == TileSurface)) {
		rec.Emis = _EmLevel + (_EmLamp ? 2.0f : 0.0f);	// fs_gpusprite.sc: 2 and over marks a lamp frame.
	} else if (_DarkLamps && _EmLevel <= 0.0f && !rec.Ui && (&surface == CompositeSurface || &surface == TileSurface)) {
		rec.DarkLamps = true;
	}
	if (_WxCurrent.active && !rec.Ui && (&surface == CompositeSurface || &surface == TileSurface)) {
		rec.Weathered = true;
		rec.WxTop = _WxCurrent.top;
		rec.WxHeight = _WxCurrent.height;
		rec.WxCharge = _WxCurrent.charge;
		rec.WxHeat = _WxCurrent.heat;
		rec.WxFlatPad = _WxCurrent.flat_pad;
		rec.WxNoSnow = _WxCurrent.no_snow;
	}
	if (_TibFallout > 0.0f && !rec.Ui && (&surface == CompositeSurface || &surface == TileSurface)) {
		rec.TibFallout = _TibFallout;
		rec.TibBlue = _TibBlue;
		rec.TibTop = _TibTop;
		rec.TibHeight = _TibHeight;
	}
	rec.Deck = (!rec.Ui && (&surface == CompositeSurface || &surface == TileSurface)) ? _DeckCurrent : uint8_t(0);
	rec.MirrorOnly = _MirrorOnly && !rec.Ui;
	if (_AirCoverOn && !rec.Ui && &surface == CompositeSurface) {
		rec.AirCover = true;
		rec.AirRow = _AirRow;
		rec.AirZ = _AirZ;
		rec.AirPush = _AirPush;
	}
	if (_HiddenCode > 0.0f && !rec.Ui && &surface == CompositeSurface) {
		rec.HiddenCode = _HiddenCode;	// Show hidden objects: outline where the world hides it.
		rec.MeshTookOutline = _MeshTookOutline;
	}
	if (_SelectCode > 0.0f && !rec.Ui && &surface == CompositeSurface) {
		rec.SelectCode = _SelectCode;
	}
	if (_GhostCode > 0.0f && !rec.Ui && &surface == CompositeSurface) {
		rec.HiddenCode = _GhostCode;
		rec.MeshTookOutline = false;
		rec.GhostOnly = true;
	} else if (_CopyOnly && !rec.Ui) {
		rec.HiddenCode = 0.0f;
		rec.GhostOnly = true;
		rec.CopyOnly = true;
	} else if (_OutlineOnly && !rec.Ui) {
		rec.GhostOnly = true;
		rec.OutlineOnly = true;
		rec.KeyBias = _OutlineKeyBias;
	}
	// Veins, standing trees and building bodies are drawn in the tile layer, so that layer takes the tag too.
	if (_FxCurrent >= 0 && !rec.Ui && (&surface == CompositeSurface || &surface == TileSurface)) {
		rec.FxIndex = _FxCurrent;		// Sprite effects: foliage, waterfall, veins, veinhole.
	}
	if (_DmgCurrent >= 0 && !rec.Ui && (&surface == CompositeSurface || &surface == TileSurface)) {
		rec.DmgIndex = _DmgCurrent;
	}
	rec.ClipX0 = clip.X - TacticalRect.X;
	rec.ClipY0 = clip.Y - TacticalRect.Y;
	rec.ClipX1 = rec.ClipX0 + clip.Width;
	rec.ClipY1 = rec.ClipY0 + clip.Height;
	if (_WarpCurrent >= 0 && !rec.Ui && &surface == CompositeSurface) {
		rec.WarpIndex = _WarpCurrent;	// World records only: an interface record is never warped.
		rec.MirrorRow = INT_MIN;
	}
	return &rec;
}


/// <summary>
/// Fills in what every kind shares once the CPU's clipped rectangle (drawn_abs), the image
/// position (image_abs) and the flags are known.
/// </summary>
void Finish_Record(SpriteRecord & rec, ConvertClass const & convert, unsigned char const * remap, unsigned int flags, bool rle, Rect const & drawn_abs, Rect const & image_abs, int zdepth, int zgrad, int intensity, bool zshape)
{
	zdepth += rec.KeyBias;
	rec.Convert = &convert;
	rec.Flags = flags;
	rec.ZGrad = zgrad;
	rec.ZDepth = zdepth;
	rec.Mode = Decode_Blitter(flags, rle);
	rec.Remap = (flags & SHAPE_REMAP) ? remap : nullptr;
	rec.X = image_abs.X - TacticalRect.X;
	rec.Y = image_abs.Y - TacticalRect.Y;
	rec.Intensity = intensity;
	if (rec.Mode.RowLight) {
		rec.LightX = drawn_abs.X - TacticalRect.X;
	}
	if (rec.Mode.NotDrawn == ND_NONE && convert.Bytes_Per_Pixel() != 2) {
		rec.Mode.NotDrawn = ND_EIGHT_BIT;
	}
	if (rec.Mode.DepthMode != 0) {
		Compute_Depth(rec, zgrad, zdepth, drawn_abs.Y, image_abs.Y + image_abs.Height, rle, zshape);
	}
}


void Destroy_Ui_Target(void)
{
	if (bgfx::isValid(_UiReveal)) {
		bgfx::TextureHandle const depth = bgfx::getTexture(_UiReveal, 1);
		if (bgfx::isValid(depth)) {
			g_bgfxHooks.Pre_Free_Texture(depth.idx);
		}
		bgfx::destroy(_UiReveal);
		_UiReveal = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_UiTarget)) {
		bgfx::TextureHandle const tex = bgfx::getTexture(_UiTarget);
		if (bgfx::isValid(tex)) {
			g_bgfxHooks.Pre_Free_Texture(tex.idx);
		}
		bgfx::destroy(_UiTarget);
		_UiTarget = BGFX_INVALID_HANDLE;
	}
	_UiTargetValid = false;
	_UiTargetW = 0;
	_UiTargetH = 0;
}


bool Ensure_Ui_Target(int w, int h)
{
	if (w <= 0 || h <= 0) {
		return false;
	}
	if (bgfx::isValid(_UiTarget) && _UiTargetW == w && _UiTargetH == h) {
		return true;
	}
	Destroy_Ui_Target();
	_UiTarget = bgfx::createFrameBuffer(uint16_t(w), uint16_t(h), bgfx::TextureFormat::BGRA8, BGFX_TEXTURE_RT | BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	if (!bgfx::isValid(_UiTarget)) {
		return false;
	}
	_UiTargetW = w;
	_UiTargetH = h;
	return true;
}


bool Ensure_Mesh_Reveal(int w, int h, int ss)
{
	if (!GpuTerrain_World_Depth_Sampleable()) {
		return false;
	}
	if (ss > 1) {
		return GpuTerrain_Reveal_Target() != bgfx::kInvalidHandle;
	}
	if (!Ensure_Ui_Target(w, h)) {
		return false;
	}
	if (!bgfx::isValid(_UiReveal)) {
		_UiReveal = GpuTerrain_Create_Reveal_Target(bgfx::getTexture(_UiTarget), w, h);
	}
	return bgfx::isValid(_UiReveal);
}


/// The format of a depth that is read later; false when the graphics card has none.
bool Read_Depth_Format(bgfx::TextureFormat::Enum & format)
{
	bgfx::Caps const * caps = bgfx::getCaps();
	uint32_t const needs = BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER | BGFX_CAPS_FORMAT_TEXTURE_2D;
	format = ((caps->formats[bgfx::TextureFormat::D32F] & needs) == needs) ? bgfx::TextureFormat::D32F : bgfx::TextureFormat::D24S8;
	return (caps->formats[format] & needs) == needs;
}


/// Makes the mirror copies' target this size, with a depth when it is to hold bridges: made when the first copy is drawn, kept after.
bool Ensure_Mirror_Target(int w, int h, bool deep)
{
	if (!_MirrorViewSet || w <= 0 || h <= 0) {
		return false;
	}
	if (bgfx::isValid(_MirrorTarget) && _MirrorTargetW == w && _MirrorTargetH == h && (_MirrorDepthTried || !deep)) {
		return true;
	}
	if (bgfx::isValid(_MirrorTarget)) {
		bgfx::TextureHandle const col = bgfx::getTexture(_MirrorTarget, 0);
		if (bgfx::isValid(col)) {
			g_bgfxHooks.Pre_Free_Texture(col.idx);
		}
		if (_MirrorDeep) {
			bgfx::TextureHandle const dep = bgfx::getTexture(_MirrorTarget, 1);
			if (bgfx::isValid(dep)) {
				g_bgfxHooks.Pre_Free_Texture(dep.idx);
			}
		}
		bgfx::destroy(_MirrorTarget);
		_MirrorTarget = BGFX_INVALID_HANDLE;
	}
	_MirrorTargetValid = false;
	_MirrorDeep = false;
	uint64_t const flags = BGFX_TEXTURE_RT | BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	bgfx::TextureFormat::Enum depth_format = bgfx::TextureFormat::D32F;
	if (deep && Read_Depth_Format(depth_format)) {
		bgfx::TextureHandle const parts[2] = {
			bgfx::createTexture2D(uint16_t(w), uint16_t(h), false, 1, bgfx::TextureFormat::BGRA8, flags),
			bgfx::createTexture2D(uint16_t(w), uint16_t(h), false, 1, depth_format, flags)
		};
		if (bgfx::isValid(parts[0]) && bgfx::isValid(parts[1])) {
			_MirrorTarget = bgfx::createFrameBuffer(2, parts, true);
			_MirrorDeep = bgfx::isValid(_MirrorTarget);
		}
		if (!_MirrorDeep) {
			for (bgfx::TextureHandle const part : parts) {
				if (bgfx::isValid(part)) {
					bgfx::destroy(part);
				}
			}
		}
	}
	if (!_MirrorDeep) {
		_MirrorTarget = bgfx::createFrameBuffer(uint16_t(w), uint16_t(h), bgfx::TextureFormat::BGRA8, flags);
	}
	if (!bgfx::isValid(_MirrorTarget)) {
		_MirrorTargetW = 0;
		_MirrorTargetH = 0;
		return false;
	}
	_MirrorDepthTried = deep;
	_MirrorTargetW = w;
	_MirrorTargetH = h;
	return true;
}


/// The fliers' depth of this frame, w x h texels: its view opened and cleared to the farthest. Its texture goes to the effects once it is drawn.
bool Open_Air_View(int w, int h, float const * proj)
{
	if (!_AirViewSet || w <= 0 || h <= 0) {
		return false;
	}
	if (!bgfx::isValid(_AirTarget) || _AirTargetW != w || _AirTargetH != h) {
		if (bgfx::isValid(_AirTarget)) {
			bgfx::TextureHandle const tex = bgfx::getTexture(_AirTarget);
			if (bgfx::isValid(tex)) {
				g_bgfxHooks.Pre_Free_Texture(tex.idx);
			}
			bgfx::destroy(_AirTarget);
			_AirTarget = BGFX_INVALID_HANDLE;
		}
		bgfx::TextureFormat::Enum format = bgfx::TextureFormat::D32F;
		if (!Read_Depth_Format(format)) {
			return false;
		}
		_AirTarget = bgfx::createFrameBuffer(uint16_t(w), uint16_t(h), format, BGFX_TEXTURE_RT | BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		if (!bgfx::isValid(_AirTarget)) {
			return false;
		}
		_AirTargetW = w;
		_AirTargetH = h;
	}
	_AirTargetIdle = 0;
	bgfx::setViewFrameBuffer(_AirView, _AirTarget);
	bgfx::setViewRect(_AirView, 0, 0, uint16_t(w), uint16_t(h));
	bgfx::setViewClear(_AirView, BGFX_CLEAR_DEPTH, 0, 1.0f, 0);
	bgfx::setViewTransform(_AirView, nullptr, proj);
	bgfx::setViewMode(_AirView, bgfx::ViewMode::Sequential);
	bgfx::touch(_AirView);
	return true;
}


/// The selected units' mask of this frame: its view opened and cleared, two texels a pixel up to 2560 x 1440.
bool Open_Select_View(int tactw, int tacth, float const * proj)
{
	bgfx::Caps const * caps = bgfx::getCaps();
	if (!_SelectViewSet || tactw <= 0 || tacth <= 0) {
		return false;
	}
	int const scale = (tactw * tacth <= 2560 * 1440 && uint32_t(std::max(tactw, tacth)) * 2u <= caps->limits.maxTextureSize) ? 2 : 1;
	int const w = tactw * scale;
	int const h = tacth * scale;
	if (!bgfx::isValid(_SelectTarget) || _SelectTargetW != w || _SelectTargetH != h) {
		if (bgfx::isValid(_SelectTarget)) {
			for (uint8_t i = 0; i < 2; ++i) {
				bgfx::TextureHandle const tex = bgfx::getTexture(_SelectTarget, i);
				if (bgfx::isValid(tex)) {
					g_bgfxHooks.Pre_Free_Texture(tex.idx);
				}
			}
			bgfx::destroy(_SelectTarget);
			_SelectTarget = BGFX_INVALID_HANDLE;
		}
		uint64_t const flags = BGFX_TEXTURE_RT | BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
		bgfx::TextureHandle tex[2];
		tex[0] = bgfx::createTexture2D(uint16_t(w), uint16_t(h), false, 1, bgfx::TextureFormat::BGRA8, flags);
		tex[1] = bgfx::createTexture2D(uint16_t(w), uint16_t(h), false, 1, bgfx::TextureFormat::D24S8, BGFX_TEXTURE_RT_WRITE_ONLY);
		if (bgfx::isValid(tex[0]) && bgfx::isValid(tex[1])) {
			_SelectTarget = bgfx::createFrameBuffer(2, tex, true);
		}
		if (!bgfx::isValid(_SelectTarget)) {
			for (bgfx::TextureHandle const t : tex) {
				if (bgfx::isValid(t)) bgfx::destroy(t);
			}
			return false;
		}
		_SelectTargetW = w;
		_SelectTargetH = h;
	}
	_SelectTargetIdle = 0;
	bgfx::setViewFrameBuffer(_SelectView, _SelectTarget);
	bgfx::setViewRect(_SelectView, 0, 0, uint16_t(w), uint16_t(h));
	bgfx::setViewClear(_SelectView, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x00000000, 1.0f, 0);
	bgfx::setViewTransform(_SelectView, nullptr, proj);
	bgfx::setViewMode(_SelectView, bgfx::ViewMode::Sequential);
	bgfx::touch(_SelectView);
	_SelectMask.Texture = bgfx::getTexture(_SelectTarget).idx;
	_SelectMask.TactW = tactw;
	_SelectMask.TactH = tacth;
	_SelectMask.Scale = scale;
	return true;
}


/// Lists the tiles of the view that a line round this frame's selected units can touch, each once.
void Find_Select_Tiles(int tactw, int tacth)
{
	_SelectTiles.clear();
	int const cols = (tactw + SELECT_TILE - 1) / SELECT_TILE;
	int const rows = (tacth + SELECT_TILE - 1) / SELECT_TILE;
	std::vector<uint8_t> used(size_t(cols) * size_t(rows), 0);
	auto const add = [&](float x0, float y0, float x1, float y1) {
		int const c0 = std::max(int(std::floor(x0) - SELECT_REACH) / SELECT_TILE, 0);
		int const r0 = std::max(int(std::floor(y0) - SELECT_REACH) / SELECT_TILE, 0);
		int const c1 = std::min(int(std::ceil(x1) + SELECT_REACH) / SELECT_TILE, cols - 1);
		int const r1 = std::min(int(std::ceil(y1) + SELECT_REACH) / SELECT_TILE, rows - 1);
		for (int r = r0; r <= r1; ++r) {
			for (int c = c0; c <= c1; ++c) {
				uint8_t & mark = used[size_t(r) * size_t(cols) + size_t(c)];
				if (mark == 0) {
					mark = 1;
					_SelectTiles.push_back({ { c * SELECT_TILE, r * SELECT_TILE, std::min((c + 1) * SELECT_TILE, tactw), std::min((r + 1) * SELECT_TILE, tacth) } });
				}
			}
		}
	};
	for (size_t q = 0; q + 3 < _SelectVerts.size(); q += 4) {
		SpriteVertex const * v = &_SelectVerts[q];
		// All four corners: a thrown soldier's quad is turned.
		add(std::min({ v[0].X, v[1].X, v[2].X, v[3].X }), std::min({ v[0].Y, v[1].Y, v[2].Y, v[3].Y }),
			std::max({ v[0].X, v[1].X, v[2].X, v[3].X }), std::max({ v[0].Y, v[1].Y, v[2].Y, v[3].Y }));
	}
	for (int i = 0; i < GpuMesh_Draw_Count(); ++i) {
		int32_t box[4];
		if (GpuMesh_Select_Box(i, box)) {
			add(float(box[0]), float(box[1]), float(box[2]), float(box[3]));
		}
	}
}


/// <summary>
/// Opens the interface layer's view for a new frame: cleared to transparent, tactical pixels.
/// </summary>
void Begin_Ui_View(int w, int h, float const * proj, bool mesh_reveal)
{
	bgfx::setViewFrameBuffer(_UiView, mesh_reveal ? _UiReveal : _UiTarget);
	bgfx::setViewRect(_UiView, 0, 0, uint16_t(w), uint16_t(h));
	bgfx::setViewClear(_UiView, mesh_reveal ? BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH : BGFX_CLEAR_COLOR, 0x00000000, 1.0f);
	bgfx::setViewTransform(_UiView, nullptr, proj);
	bgfx::setViewMode(_UiView, bgfx::ViewMode::Sequential);
	bgfx::touch(_UiView);
	_UiTargetValid = true;
}

}	// namespace


void GpuSprite_Set_Mirror_View(uint16_t view_mirror)
{
	_MirrorView = bgfx::ViewId(view_mirror);
	_MirrorViewSet = true;
}


bool GpuSprite_Get_Mirror_Texture(uint16_t * tex_idx, uint16_t * depth_idx)
{
	if (depth_idx != nullptr) {
		*depth_idx = bgfx::kInvalidHandle;
	}
	if (!_Available || !_MirrorTargetValid || !bgfx::isValid(_MirrorTarget)) {
		return false;
	}
	if (tex_idx != nullptr) {
		*tex_idx = bgfx::getTexture(_MirrorTarget).idx;
	}
	if (depth_idx != nullptr && _MirrorBridges) {
		*depth_idx = bgfx::getTexture(_MirrorTarget, 1).idx;
	}
	return true;
}


void GpuSprite_Set_Select_View(uint16_t view_select)
{
	_SelectView = bgfx::ViewId(view_select);
	_SelectViewSet = true;
}


bool GpuSprite_Get_Select_Mask(GpuSelectMask & mask)
{
	if (!_Available || !_SelectValid || !bgfx::isValid(_SelectTarget) || _SelectTiles.empty()) {
		return false;
	}
	mask = _SelectMask;
	mask.Tiles = _SelectTiles.data();
	mask.TileCount = int(_SelectTiles.size());
	return true;
}


void GpuSprite_Set_Air_View(uint16_t view_air)
{
	_AirView = bgfx::ViewId(view_air);
	_AirViewSet = true;
}


void GpuSprite_Set_Ui_View(uint16_t view_ui)
{
	_UiView = bgfx::ViewId(view_ui);
	_UiViewSet = true;
}


void GpuSprite_Set_Material_View(uint16_t view_material)
{
	_MatView = bgfx::ViewId(view_material);
	_MatViewSet = true;
}


bool GpuSprite_Get_Ui_Texture(uint16_t * tex_idx, int * width, int * height)
{
	if (!_Available || !_UiTargetValid || !bgfx::isValid(_UiTarget)) {
		return false;
	}
	if (tex_idx != nullptr) *tex_idx = bgfx::getTexture(_UiTarget).idx;
	if (width != nullptr) *width = _UiTargetW;
	if (height != nullptr) *height = _UiTargetH;
	return true;
}


/// <summary>
/// Whether the CPU may leave a draw out because the GPU world view shows it instead (slice 2).
/// Draws into the tile layer: always, the view does not show that layer. Draws into the
/// composite: only a record the GPU draws, wholly inside the tactical rectangle (anything left
/// to the CPU lands in the overlay, over the key, so it is at least seen).
/// </summary>
// While a ghost is drawn, nothing of it may reach the CPU composite: the GPU shows it or nothing does.
static bool Ghost_Skips_Cpu(Surface const & surface)
{
	return _GhostCode > 0.0f && GpuSprite_Skip_Cpu && &surface == CompositeSurface;
}


static bool Cpu_May_Skip(Surface const & surface, SpriteRecord const * rec, Rect const & drawn_abs)
{
	if (!GpuSprite_Skip_Cpu) {
		return false;
	}
	if (&surface == TileSurface || Ghost_Skips_Cpu(surface)) {
		return true;
	}
	if (&surface != CompositeSurface || rec == nullptr || rec->Mode.NotDrawn != ND_NONE) {
		return false;
	}
	return Intersect(drawn_abs, TacticalRect) == drawn_abs;
}


bool GpuSprite_Init(void)
{
	if (ModeMaps::Is_Worker()) return false;
	if (_Available) {
		return true;
	}

	_Layout.begin()
		.add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 4, bgfx::AttribType::Float)
		.end();

	_Program = Create_Program();
	if (!bgfx::isValid(_Program)) {
		DebugString("GPU sprite pass unavailable (no shaders)\n");
		return false;
	}

	bgfx::Caps const * caps = bgfx::getCaps();
	if ((caps->formats[bgfx::TextureFormat::RGBA32F] & BGFX_CAPS_FORMAT_TEXTURE_2D) == 0) {
		DebugString("GPU sprite pass unavailable (no RGBA32F textures)\n");
		bgfx::destroy(_Program);
		_Program = BGFX_INVALID_HANDLE;
		return false;
	}

	_AtlasSampler = bgfx::createUniform("s_spriteAtlas", bgfx::UniformType::Sampler);
	_LightSampler = bgfx::createUniform("s_lightRt", bgfx::UniformType::Sampler);
	_BandSampler = bgfx::createUniform("s_bandRemap", bgfx::UniformType::Sampler);
	_LutSampler = bgfx::createUniform("s_spriteLut", bgfx::UniformType::Sampler);
	_DataSampler = bgfx::createUniform("s_spriteData", bgfx::UniformType::Sampler);
	_SpriteParams = bgfx::createUniform("u_spriteParams", bgfx::UniformType::Vec4);
	_SpriteLut = bgfx::createUniform("u_spriteLut", bgfx::UniformType::Vec4);
	_SpriteData = bgfx::createUniform("u_spriteData", bgfx::UniformType::Vec4);
	_TcAtlasSampler = bgfx::createUniform("s_tcAtlas", bgfx::UniformType::Sampler);
	_TcAuxSampler = bgfx::createUniform("s_tcAux", bgfx::UniformType::Sampler);
	_TcLightSampler = bgfx::createUniform("s_tcLight", bgfx::UniformType::Sampler);
	_SpriteTc = bgfx::createUniform("u_spriteTc", bgfx::UniformType::Vec4);
	_SpriteDir = bgfx::createUniform("u_spriteDir", bgfx::UniformType::Vec4);
	_SpriteWx = bgfx::createUniform("u_spriteWx", bgfx::UniformType::Vec4, 12);
	_VoxTcSampler = bgfx::createUniform("s_voxTc", bgfx::UniformType::Sampler);
	_SpriteHidden = bgfx::createUniform("u_spriteHidden", bgfx::UniformType::Vec4, 3);
	_SpriteFx = bgfx::createUniform("u_spriteFx", bgfx::UniformType::Vec4, GPU_FX_FRAME_FLOATS / 4);
	_WorldDepthSampler = bgfx::createUniform("s_worldDepth", bgfx::UniformType::Sampler);
	_MatSampler = bgfx::createUniform("s_spriteMat", bgfx::UniformType::Sampler);
	_SpriteMat = bgfx::createUniform("u_spriteMat", bgfx::UniformType::Vec4);
	_SpriteUnit = bgfx::createUniform("u_spriteUnit", bgfx::UniformType::Vec4, 6);
	_SpriteSun = bgfx::createUniform("u_spriteSun", bgfx::UniformType::Vec4, 9);
	_VoxDepthSampler = bgfx::createUniform("s_voxDepth", bgfx::UniformType::Sampler);
	_VoxHiSampler = bgfx::createUniform("s_voxHi", bgfx::UniformType::Sampler);
	_SpriteVoxHi = bgfx::createUniform("u_spriteVoxHi", bgfx::UniformType::Vec4);
	_RoofLightSampler = bgfx::createUniform("s_roofLight", bgfx::UniformType::Sampler);
	_RoofHeightSampler = bgfx::createUniform("s_roofHeight", bgfx::UniformType::Sampler);
	_RoofAoSampler = bgfx::createUniform("s_roofAo", bgfx::UniformType::Sampler);
	_SpriteRoof = bgfx::createUniform("u_spriteRoof", bgfx::UniformType::Vec4, GPU_ROOF_PARAMS);
	_SpriteRoofSun = bgfx::createUniform("u_spriteRoofSun", bgfx::UniformType::Vec4, TunnelRoof::MAX_SLOTS * 5);
	_SpriteRoofClass = bgfx::createUniform("u_spriteRoofClass", bgfx::UniformType::Vec4, GPU_ROOF_CLASSES);
	_SpriteRoofLine = bgfx::createUniform("u_spriteRoofLine", bgfx::UniformType::Vec4, TunnelRoof::MAX_SLOTS * TunnelRoof::BAND_LINE_FLOATS / 4);
	if (GpuMaterial_Available()) {
		// Same size and places as the 8-bit atlas: 4096 x 4096 x 4 bytes (64 MB), only with packs.
		_MatPage = bgfx::createTexture2D(uint16_t(ATLAS_SIZE), uint16_t(ATLAS_SIZE), false, 1, bgfx::TextureFormat::RGBA8,
			BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	}

	uint64_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	_DepthFrameCache.clear();
	GpuDepth_Init();
	{
		uint8_t const zero = 0;
		_DepthDummy = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::R8, point, bgfx::copy(&zero, 1));
	}
	_Atlas = bgfx::createTexture2D(uint16_t(ATLAS_SIZE), uint16_t(ATLAS_SIZE), false, 1, bgfx::TextureFormat::R8, point);
	Create_Lut(0, LUT_FIRST_SLOT_ROWS);
	_Band[0] = bgfx::createTexture2D(256, uint16_t(256 * BAND_TABLES), false, 1, bgfx::TextureFormat::R8, point);
	_Data = bgfx::createTexture2D(uint16_t(DATA_W), uint16_t(DATA_H), false, 1, bgfx::TextureFormat::RGBA32F, point);

	_AtlasPage.Init(ATLAS_SIZE, ATLAS_SIZE);
	_TcPage.Init(_TcPageSize, _TcPageSize);
	Reset_Atlas();
	Reset_Lut_Slots();
	Reset_Tc_Atlas();
	Reset_Tc_Slots();
	for (int mode = 0; mode < COLOUR_MODES; ++mode) {
		for (int i = 0; i < BAND_TABLES; ++i) {
			_BandLevels[mode][i] = 0;
		}
	}

	// The true-colour textures are made on the first true-colour frame (Ensure_True_Colour_Resources).
	uint32_t const * formats = caps->formats;
	uint32_t const tex2d = BGFX_CAPS_FORMAT_TEXTURE_2D;
	_TrueColourSupported = (formats[bgfx::TextureFormat::R32F] & tex2d) != 0
		&& (formats[bgfx::TextureFormat::RGBA8] & tex2d) != 0
		&& (formats[bgfx::TextureFormat::RG8] & tex2d) != 0
		&& (formats[bgfx::TextureFormat::BGRA8] & tex2d) != 0;

	_Available = bgfx::isValid(_Atlas) && bgfx::isValid(_Lut[0]) && bgfx::isValid(_Band[0]) && bgfx::isValid(_Data) && bgfx::isValid(_DepthDummy);
	if (!_Available) {
		DebugString("GPU sprite pass unavailable\n");
		GpuSprite_Shutdown();
		return false;
	}

	DebugString("GPU sprite pass ready (shadow mode, records only on compare frames)\n");
	return true;
}


void GpuSprite_Shutdown(void)
{
	if (bgfx::isValid(_Program)) {
		bgfx::destroy(_Program);
	}
	_Program = BGFX_INVALID_HANDLE;

	GpuVoxel_Shutdown();
	GpuMesh_Shutdown();
	GpuDepth_Shutdown();
	std::unordered_map<std::string, DepthFrameCacheEntry>().swap(_DepthFrameCache);
	ZoomDetail_Release();
	Release_True_Colour_Resources();
	bgfx::TextureHandle * const textures[] = { &_Atlas, &_Band[0], &_Data, &_Staging, &_DepthDummy };
	for (bgfx::TextureHandle * texture : textures) {
		if (bgfx::isValid(*texture)) {
			bgfx::destroy(*texture);
		}
		*texture = BGFX_INVALID_HANDLE;
	}
	Destroy_Lut(0);
	_StagingW = 0;
	_StagingH = 0;
	Destroy_Ui_Target();
	if (bgfx::isValid(_MirrorTarget)) {
		bgfx::destroy(_MirrorTarget);
	}
	if (bgfx::isValid(_AirTarget)) {
		bgfx::destroy(_AirTarget);
	}
	if (bgfx::isValid(_SelectTarget)) {
		bgfx::destroy(_SelectTarget);
	}
	_SelectTarget = BGFX_INVALID_HANDLE;
	_SelectTargetW = 0;
	_SelectTargetH = 0;
	_SelectValid = false;
	_AirTarget = BGFX_INVALID_HANDLE;
	_AirTargetW = 0;
	_AirTargetH = 0;
	_MirrorTarget = BGFX_INVALID_HANDLE;
	_MirrorTargetW = 0;
	_MirrorTargetH = 0;
	_MirrorTargetIdle = 0;
	_MirrorTargetValid = false;
	_MirrorDeep = false;
	_MirrorDepthTried = false;
	_MirrorBridges = false;

	bgfx::UniformHandle * const uniforms[] = { &_AtlasSampler, &_LightSampler, &_BandSampler, &_LutSampler, &_DataSampler, &_SpriteParams, &_SpriteLut, &_SpriteData, &_TcAtlasSampler, &_TcAuxSampler, &_TcLightSampler, &_SpriteTc, &_SpriteDir, &_SpriteWx, &_SpriteHidden, &_SpriteFx, &_WorldDepthSampler,
		&_MatSampler, &_SpriteMat, &_SpriteUnit, &_SpriteSun, &_VoxDepthSampler, &_VoxHiSampler, &_SpriteVoxHi,
		&_RoofLightSampler, &_RoofHeightSampler, &_RoofAoSampler, &_SpriteRoof, &_SpriteRoofSun, &_SpriteRoofClass, &_SpriteRoofLine };
	for (bgfx::UniformHandle * uniform : uniforms) {
		if (bgfx::isValid(*uniform)) {
			bgfx::destroy(*uniform);
		}
		*uniform = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_MatPage)) {
		bgfx::destroy(_MatPage);
	}
	_MatPage = BGFX_INVALID_HANDLE;
	if (bgfx::isValid(_VoxTcSampler)) {
		bgfx::destroy(_VoxTcSampler);
	}
	_VoxTcSampler = BGFX_INVALID_HANDLE;
	VoxelTc::Set_Wanted(false, true);	// No more planes; the CPU caches go with the process.

	Reset_Atlas();
	Reset_Lut_Slots();
	std::vector<uint8_t>().swap(_DecodeScratch);
	std::vector<SpriteRecord>().swap(_Records);
	_Baked = false;
	_Recording = false;
	Run_Deferred_Deletes();
	std::vector<uint8_t>().swap(_Pixels);
	std::vector<SpriteVertex>().swap(_Vertices);
	std::vector<uint32_t>().swap(_Indices);
	std::vector<SpriteBatch>().swap(_Batches);
	std::vector<GpuSpriteWorldItem>().swap(_WorldItems);
	_ConsolidateScratch.Release();
	std::vector<float>().swap(_DataStaging);
	std::vector<uint16_t>().swap(_CpuRef);
	std::vector<uint8_t>().swap(_Coverage);
	// A render thread may still be writing a read-back into it until bgfx shuts down.
	if (_CompareState != CompareState::Reading) {
		std::vector<uint8_t>().swap(_Readback);
	}
	_CompareState = CompareState::Idle;
	_Available = false;
	GpuSprite_Active = false;
}


bool GpuSprite_Is_Available(void)
{
	return(_Available);
}


void GpuSprite_Invalidate(void)
{
	_InvalidatePending = true;
	++_DrawerGeneration;	// Colour table slots check their drawers again on next use (see LutSlot).
}


void GpuSprite_Invalidate_Building_Z(void)
{
	++_BuildingZGeneration;
}


void GpuSprite_Set_True_Colour(bool on)
{
	_TrueColourRequested = on;
}


/// <summary>
/// Hands the per-frame scratch back to the heap. While the world view is on it is kept from
/// frame to frame (so a 24 MB pixel arena is not reallocated every frame); once nothing records
/// it is released here, at the first frame that does not record.
/// </summary>
static void Release_Scratch(void)
{
	// The atlas bookkeeping goes too (the texture stays): the next recording starts on an empty page.
	Reset_Atlas();
	std::unordered_map<std::string, DepthFrameCacheEntry>().swap(_DepthFrameCache);
	GpuDepth_Reset();
	// The true-colour tables and TC32 pages are only drawn by the world view: hand them back.
	Release_True_Colour_Resources();
	std::unordered_map<uint64_t, AtlasEntry>().swap(_ContentCache);
	decltype(_FrameMemo)().swap(_FrameMemo);
	std::vector<uint8_t>().swap(_DecodeScratch);
	std::vector<SpriteRecord>().swap(_Records);
	std::vector<uint8_t>().swap(_Pixels);
	std::vector<SpriteVertex>().swap(_Vertices);
	std::vector<uint32_t>().swap(_Indices);
	std::vector<SpriteBatch>().swap(_Batches);
	std::vector<GpuSpriteWorldItem>().swap(_WorldItems);
	_ConsolidateScratch.Release();
	std::vector<float>().swap(_DataStaging);
}


void GpuSprite_Take_Theater(void)
{
	_Records.clear();		// They point into that art.
	_Pixels.clear();
	/*
	 * The frame memo outlives drawer changes (a frame's bytes never depend on a drawer), but a
	 * shape kept across a theatre change keeps its address and registry entry while its baked
	 * material may differ: a new theatre places its frames again.
	 */
	{
		int const theater = (Scen != nullptr) ? int(Scen->Theater) : -1;
		if (theater != _MemoTheater) {
			_MemoTheater = theater;
			_FrameMemo.clear();
		}
	}
	if (Tc32_Release_Unused()) {
		_FrameMemo.clear();
		Reset_Tc_Atlas();		// All of them know their frames by the address.
		_FormFrames.clear();
		_DepthFrameCache.clear();
		GpuDepth_Reset();
		Forget_Thing_Lights();
		ZoomDetail_Forget_Art();
	}
	_Baked = false;			// A baked frame no present took is replaced by the next one.
}


static uint64_t _PageBytesBefore = 0;		// Those of the windows before this one (_Uploads).

uint64_t GpuSprite_Page_Bytes(void)
{
	return(_PageBytesBefore + _Uploads.AtlasBytes);
}


void GpuSprite_Begin_Frame(void)
{
	_WarpTags.clear();
	_WarpCurrent = -1;
	// The frames the terrain pass draws are recorded: every frame while the GPU world view is
	// on, otherwise only compare frames (Frame a multiple of the interval).
	int const interval = GpuCompare_Get_Interval();
	bool const compare_frame = interval > 0 && (Frame % interval) == 0;
	GpuSprite_Active = _Available && (GpuTerrain_World_View_Active() || compare_frame);
	// Slice 2: a compare frame needs the CPU's whole picture, so the CPU draws everything then.
	GpuSprite_Skip_Cpu = GpuSprite_Active && !compare_frame && GpuTerrain_World_View_Active() && GpuPost_Overlay_Available();
	/*
	 * True-colour voxel twins (voxtc.h): retired now that vehicles, aircraft (OH07, FHAWK), and
	 * [VoxelAnims] render via 3D GpuMesh. Keep VoxelTc::Plane off and the 24 MB VoxelTcCache
	 * released so neither stays live.
	 */
	++_VoxTcSerial;
	_RoofSlots = 0;
	_Roof = 0.0f;
	_BlockCellsX = -1;
	_RoofFieldsOn = false;
	_VoxTcPendingKey = 0;
	_VoxTcPendingPixels = nullptr;
	_VoxTcPendingNormals = nullptr;
	VoxelTc::Set_Wanted(false, false);
	if (!GpuSprite_Active && (_Records.capacity() != 0 || _Pixels.capacity() != 0 || _Vertices.capacity() != 0)) {
		Release_Scratch();
	}
	if (_CompareState == CompareState::Captured) {
		// A reference the same frame's present never used would be measured against the wrong sprites.
		_CompareState = CompareState::Idle;
	}
	GpuSprite_Take_Theater();
	Run_Deferred_Deletes();
	_Recording = GpuSprite_Active && GpuTerrain_World_View_Active();
	_RenderEnded = false;
	_LastShapeRecord = -1;
	_LastAnyRecord = -1;
	_CloakGroups.clear();
	_OpenCloakGroup = -1;
	_LightFrame = false;
	GpuSprite_Set_Object_Light(false, 0.0f, 0.0f, 0.0f);
	_CastDescs.clear();
	GpuSprite_Set_Light_Casters(0, nullptr);
	GpuSprite_Set_Surface_Weather(0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f);
	GpuSprite_Set_Surface_Tint(1.0f, 1.0f, 1.0f);
	GpuSprite_Set_Ion_Radiance(0.0f, false, 0.0f);
	GpuSprite_Set_Weathering(false, 0, 0);
	GpuSprite_Set_Tiberium_Fallout(0.0f);
	GpuSprite_Set_Apron(false, 0, 0, 0, 0.0f, 0);
	_BodyFrontRecord = -1;
	_BodyFrontOn = false;
	_DmgTags.clear();
	_DmgCurrent = -1;
	GpuSprite_Set_Emissive_Scene(false, 0.0f);
	GpuSprite_Set_Emissive(0.0f);
	GpuSprite_Set_Building_Anim(false);
	GpuSprite_Set_Sign_Defer(false);
	GpuSprite_Set_Sign_Paced(false);
	GpuSprite_Set_Dark_Lamps(false);
	GpuSprite_Set_Glow(nullptr, 0.0f, 0.0f);
	GpuSprite_Set_Sun(false, GpuSunState());
	GpuSprite_Set_Painted_Shadow(0.5f, 1.0f);
	GpuSprite_Set_Cast_Shadows(false);
	GpuSprite_Set_Projected_Shadow(nullptr, 0);
	_HiddenCode = 0.0f;
	_HiddenBuried = false;
	_MeshTookOutline = false;
	_GhostCode = 0.0f;
	_SelectCode = 0.0f;
	_SelectPlace = 0;
	_GroundMarks.clear();
	_FxTags.clear();
	_FxCurrent = -1;
	_FxFrameSet = false;
	_OutlineOnly = false;
	_OutlineKeyBias = 0;
	_CopyOnly = false;
	_Stats = FrameStats();
	_FrameRecorded = GpuSprite_Active;
	GpuVoxel_Begin_Frame();	// GPU voxels (gpuvoxel.h): a new capture.
	GpuMesh_Begin_Frame();
}


static void Bake_Records(int tactw, int tacth, int world_ss);

void GpuSprite_Bake(int tactw, int tacth, int world_ss)
{
	if (_Available && GpuSprite_Active && !_Baked && tactw > 0 && tacth > 0) {
		Bake_Records(tactw, tacth, std::max(world_ss, 1));
	}
}


void GpuSprite_End_Recording(void)
{
	_Recording = false;
	if (!_Baked && !_Records.empty()) {
		// No frame was prepared to draw these (no submit is pending): nothing will read them.
		_Records.clear();
		_Pixels.clear();
	}
	if (_Records.empty()) {
		Run_Deferred_Deletes();
	}
}


void GpuSprite_Render_Ended(void)
{
	_RenderEnded = true;
}


bool GpuSprite_Describe_Record(int index, char * text, int size)
{
	if (index < 0 || index >= int(_Records.size()) || text == nullptr || size <= 0) {
		return false;
	}
	SpriteRecord const & r = _Records[size_t(index)];
	std::snprintf(text, size_t(size), "kind=%d frame=%d img=%dx%d clip=%d,%d,%d,%d z0=%d depthmode=%d notdrawn=%d blend=%d ui=%d zshape=%d apron=%d",
		r.Kind, r.Frame, r.ImageW, r.ImageH, r.ClipX0, r.ClipY0, r.ClipX1, r.ClipY1, r.Z0, r.Mode.DepthMode, r.Mode.NotDrawn, r.Mode.Blend,
		r.Ui ? 1 : 0, r.ZShape != nullptr ? 1 : 0, r.Apron ? 1 : 0);
	return true;
}


int GpuSprite_Record_Count(void)
{
	return((int)_Records.size());
}


bool GpuSprite_Is_Recording(void)
{
	return _Recording;
}


void GpuSprite_Note_Mid_Frame_Present(void)
{
	_Uploads.MidFramePresents++;
}


bool GpuSprite_Defer_Delete(void (*fn)(void *), void * ptr)
{
	if (fn == nullptr || ptr == nullptr || _Records.empty()) {
		return false;	// No record can point at it: the caller deletes it now, as before.
	}
	_DeferredDeletes.push_back(DeferredDelete{ fn, ptr });
	_Uploads.DeferredDeletes++;
	return true;
}


bool GpuSprite_Tag_Cloak(int x0, int y0, int x1, int y1, float phase, float strength, float edge, float sweep)
{
	if (_OutlineOnly || _CopyOnly) {
		return true;	// Its 3D model is drawn, and shimmers by itself (gpumesh.cpp).
	}
	if (!GpuSprite_Skip_Cpu || _LastAnyRecord < 0 || _LastAnyRecord >= int(_Records.size())) {
		return false;
	}
	SpriteRecord & rec = _Records[size_t(_LastAnyRecord)];
	if (rec.CloakGroup >= 0) {
		return true;	// A building's image: its whole silhouette is drawn by its group.
	}
	if (rec.Cloak || rec.Ui || rec.Mode.NotDrawn != ND_NONE || rec.Mode.Blend == BLEND_DARKEN || rec.ProjShadow) {
		return false;
	}
	// The record just made must be this object's image: it overlaps the rectangle given.
	if (rec.ClipX1 <= x0 || rec.ClipX0 >= x1 || rec.ClipY1 <= y0 || rec.ClipY0 >= y1) {
		return false;
	}
	rec.Cloak = true;
	if (rec.Tc32 && (rec.Mode.Blend == BLEND_LUCENT25 || rec.Mode.Blend == BLEND_LUCENT50 || rec.Mode.Blend == BLEND_LUCENT75)) {
		rec.TcBlend = rec.Mode.Blend;
	}
	rec.CloakParams[0] = phase;
	rec.CloakParams[1] = strength;
	rec.CloakParams[2] = edge;
	rec.CloakParams[3] = sweep;
	return true;
}


int GpuSprite_Begin_Cloak_Group(void const * owner, float phase, float strength, float edge, float sweep)
{
	int const previous = _OpenCloakGroup;
	if (!GpuSprite_Skip_Cpu || !_Recording || owner == nullptr || strength <= 0.0f) {
		return previous;
	}
	for (size_t i = 0; i < _CloakGroups.size(); ++i) {
		if (_CloakGroups[i].Owner == owner) {
			_OpenCloakGroup = int(i);
			return previous;
		}
	}
	if (_CloakGroups.size() >= 255) {
		return previous;
	}
	CloakGroup g;
	g.Owner = owner;
	g.Params[0] = phase;
	g.Params[1] = strength;
	g.Params[2] = edge;
	g.Params[3] = sweep;
	_CloakGroups.push_back(std::move(g));
	_OpenCloakGroup = int(_CloakGroups.size()) - 1;
	return previous;
}


void GpuSprite_End_Cloak_Group(int previous)
{
	_OpenCloakGroup = (previous >= 0 && previous < int(_CloakGroups.size())) ? previous : -1;
}


int GpuSprite_Suspend_Cloak_Group(void)
{
	int const open = _OpenCloakGroup;
	_OpenCloakGroup = -1;
	return open;
}


/// <summary>
/// A drawn record of a building's silhouette joins its group with its 8-bit image's place in the
/// atlas (a TC32-drawn record places its 8-bit frame for the silhouette only). Darkened images
/// (the building's own sun shadow) are not part of the object.
/// </summary>
static void Add_Cloak_Member(SpriteRecord const & rec)
{
	if (rec.CloakGroup < 0 || rec.CloakGroup >= int(_CloakGroups.size()) || rec.Ui || rec.Mode.Blend == BLEND_DARKEN) {
		return;
	}
	CloakGroup & g = _CloakGroups[size_t(rec.CloakGroup)];
	if (int(g.Members.size()) >= GPU_CLOAK_GROUP_MEMBERS) {
		return;
	}
	AtlasEntry entry;
	bool placed = false;
	if (rec.Shape != nullptr) {
		placed = Ensure_Frame(rec.Shape, rec.Frame, false, entry);
	} else if (size_t(rec.PixelOffset) + size_t(rec.ImageW) * size_t(rec.ImageH) <= _Pixels.size()) {
		uint8_t const * pixels = _Pixels.data() + rec.PixelOffset;
		uint64_t const hash = Hash_Bytes(pixels, size_t(rec.ImageW) * size_t(rec.ImageH), Content_Seed(rec.ImageW, rec.ImageH, false));
		placed = Ensure_Content(hash, pixels, rec.ImageW, rec.ImageH, entry);
	}
	if (!placed) {
		return;
	}
	GpuCloakMember m;
	m.OX = rec.X;
	m.OY = rec.Y;
	m.AX = entry.X;
	m.AY = entry.Y;
	m.X0 = rec.ClipX0;
	m.Y0 = rec.ClipY0;
	m.X1 = rec.ClipX1;
	m.Y1 = rec.ClipY1;
	g.Members.push_back(m);
}


bool GpuSprite_Get_Atlas(uint16_t * tex_idx, int * size)
{
	if (!_Available || !bgfx::isValid(_Atlas)) {
		return false;
	}
	if (tex_idx != nullptr) {
		*tex_idx = _Atlas.idx;
	}
	if (size != nullptr) {
		*size = ATLAS_SIZE;
	}
	return true;
}


bool GpuSprite_Record_Shape(Surface const & surface, ConvertClass const & convert, ShapeSet const * shapefile, int shapenum, int x, int y, Rect const & window, unsigned int flags, unsigned char const * remap, int height_offset, int zgrad, int intensity, ShapeSet const * z_shapefile, int z_shapenum, int zpoint_x, int zpoint_y)
{
	_LastShapeRecord = -1;
	_LastAnyRecord = -1;
	bool const tile_layer = GpuSprite_Skip_Cpu && (&surface == TileSurface || Ghost_Skips_Cpu(surface));
	if (!GpuSprite_Active || shapefile == nullptr || !window.Is_Valid()) {
		return tile_layer;
	}

	/*
	 * RLE_Blit and Bit_Blit both clip with Blit_Clip against the window's size only (the
	 * window is not intersected with the surface), so the CPU's rectangle is the placed frame
	 * intersected with the window.
	 */
	Rect frame = shapefile->Get_Rect(shapenum);
	bool rle = shapefile->Is_RLE_Compressed(shapenum);
	if (frame.Width <= 0 && frame.Height <= 0 && (flags & SHAPE_NO_TC32) == 0 && Tc32_Is_Shown()) {
		// A frame too faint for the 8-bit art can still have true-colour pixels: its record takes their place and size.
		tc32::TcSprite const * sprite = Tc32_Draw_Sprite(shapefile, shapenum);
		tc32::TcFrameRT const * tf = (sprite != nullptr) ? sprite->GetFrame(shapenum) : nullptr;
		if (tf != nullptr && tf->present && tf->w > 0 && tf->h > 0) {
			x += tf->x;
			y += tf->y;
			frame = Rect(tf->x, tf->y, tf->w, tf->h);
			rle = true;
		}
	}
	bool const want_proj = GpuSprite_Skip_Cpu && _ProjShadowShape != nullptr
		&& GpuSprite_Ui_Depth == 0 && _OpenCloakGroup < 0 && _TrueColourSupported
		&& (flags & SHAPE_DARKEN) != 0 && &surface == CompositeSurface
		&& Decode_Blitter(flags, rle).Blend == BLEND_DARKEN;
	if (want_proj) {
		Rect const body_frame = _ProjShadowShape->Get_Rect(_ProjShadowFrame);
		if (body_frame.Width <= 0 || body_frame.Height <= 0 || _ProjShadowShape->Get_Data(_ProjShadowFrame) == nullptr) {
			return true;
		}
		int const base_x = x - frame.X;
		int const base_y = y - frame.Y;
		int const body_abs_x = window.X + base_x + body_frame.X;
		int const body_abs_y = window.Y + base_y + body_frame.Y;
		ProjShadowMath::Params const max_p = ProjShadowMath::Make_Params(body_frame.Height - 1, ProjShadowMath::MAX_STRETCH);
		ProjShadowMath::Bounds const pb = ProjShadowMath::Projected_Bounds(max_p, body_frame.Width, body_frame.Height);
		Rect const proj_abs(body_abs_x + pb.X0, body_abs_y + pb.Y0, pb.X1 - pb.X0, pb.Y1 - pb.Y0);
		Rect const drawn_abs = Intersect(proj_abs, window);
		if (!drawn_abs.Is_Valid()) {
			return true;
		}
		SpriteRecord * rec = New_Record(surface, drawn_abs, rle ? KIND_SHAPE_RLE : KIND_SHAPE);
		if (rec == nullptr) {
			return tile_layer;
		}
		rec->Shape = shapefile;
		rec->Frame = shapenum;
		rec->ImageW = frame.Width;
		rec->ImageH = frame.Height;
		Finish_Record(*rec, convert, remap, flags, rle, drawn_abs, proj_abs, height_offset, zgrad, intensity, false);
		rec->ProjShadow = true;
		rec->ProjBodyShape = _ProjShadowShape;
		rec->ProjBodyFrame = _ProjShadowFrame;
		rec->ProjBodyX = body_abs_x - TacticalRect.X;
		rec->ProjBodyY = body_abs_y - TacticalRect.Y;
		rec->FxIndex = -1;
		// Keep _LastShapeRecord = -1 so GpuSprite_Record_Tc32 does not tag projected shadows as TC32.
		return Cpu_May_Skip(surface, rec, drawn_abs);
	}
	/*
	 * Draw_Shape hands its z-shape to RLE_Blit only; Bit_Blit has no z-shape, and RLE_Blit only
	 * uses it with a depth buffer present.
	 */
	bool const zshape = rle && z_shapefile != nullptr && DepthBuffer != nullptr;
	Rect const image_abs(window.X + x, window.Y + y, frame.Width, frame.Height);
	// Include GPU_FX_VEIN upward slope-warp margin in visibility culling so raised veins just below
	// the viewport bottom are not culled prematurely, while keeping image_abs for UVs and depth.
	int const vein_grow_up = (GpuSprite_Ui_Depth == 0 && (&surface == CompositeSurface || &surface == TileSurface)
		&& (flags & SHAPE_DARKEN) == 0 && !zshape)
		? Vein_Warp_Grow_Up(_FxCurrent) : 0;
	Rect const cull_abs = (vein_grow_up > 0)
		? Rect(image_abs.X, image_abs.Y - vein_grow_up, image_abs.Width, image_abs.Height + vein_grow_up)
		: image_abs;
	Rect const drawn_abs = Intersect(cull_abs, window);
	if (!drawn_abs.Is_Valid()) {
		return tile_layer;
	}
	SpriteRecord * rec = New_Record(surface, drawn_abs, rle ? KIND_SHAPE_RLE : KIND_SHAPE);
	if (rec == nullptr) {
		return tile_layer;
	}
	rec->Shape = shapefile;
	rec->Frame = shapenum;
	rec->ImageW = frame.Width;
	rec->ImageH = frame.Height;

	if (zshape) {
		rec->ZShape = z_shapefile;
		rec->ZFrame = z_shapenum;
		rec->ZPointX = zpoint_x;
		rec->ZPointY = zpoint_y;
	}
	Finish_Record(*rec, convert, remap, flags, rle, drawn_abs, image_abs, height_offset, zgrad, intensity, zshape);
	if (rec->Mode.DepthMode == 0) {
		rec->ZShape = nullptr;	// Only the z blitters read the z-shape.
	}
	if (_BodyKeyOn && _BodyKeyRecord < 0 && rec->ZShape != nullptr && rec->Mode.DepthMode == 2 && !rec->Ui && (flags & SHAPE_DARKEN) == 0) {
		_BodyKeyRecord = int(_Records.size()) - 1;
	}
	// The shadow frame is drawn under the same tag; only the lit body takes the apron.
	if (_ApronOn && rec->ZShape != nullptr && !rec->Ui && (flags & SHAPE_DARKEN) == 0) {
		int const row0 = _ApronRow0 - frame.Y;
		int const row1 = std::min(_ApronRow1 - frame.Y, frame.Height - 1);
		int const first = std::max(row0, 0);
		if (row1 >= first) {
			rec->Apron = true;
			rec->ApronRow0 = first;
			rec->ApronRow1 = row1;
			rec->ApronSlope = _ApronSlope;
			rec->ApronX0 = float(_ApronX0 - frame.X) + _ApronSlope * float(first - row0);
			// A bib's key steps one per row from the top; the body's z-shaped key is fixed at its bottom row.
			rec->ApronKey = rec->Z0 + frame.Height - 1 + _ApronZDelta;
		}
	}
	if (_BodyFrontOn && rec->ZShape == nullptr && rec->Mode.DepthMode == 2 && !rec->Ui && (flags & SHAPE_DARKEN) == 0) {
		rec->FrontOf = _BodyFrontRecord;
	}
	_LastShapeRecord = int(_Records.size()) - 1;
	return Cpu_May_Skip(surface, rec, drawn_abs);
}


bool GpuSprite_End_Body_Key(int & key, int & zox, int & zoy)
{
	int const index = _BodyKeyRecord;
	_BodyKeyOn = false;
	_BodyKeyRecord = -1;
	if (index < 0 || index >= int(_Records.size())) {
		return false;
	}
	SpriteRecord const & rec = _Records[size_t(index)];
	if (rec.ZShape == nullptr) {
		return false;
	}
	key = rec.Z0;
	zox = rec.X - rec.ZPointX;
	zoy = rec.Y - rec.ZPointY;
	_BodyFrontRecord = index;
	return true;
}


static bool _TwinLog = false;					// Bench only: logs each true-colour frame the first time it is drawn in view.
static std::unordered_set<std::string> _TwinsLogged;


void GpuSprite_Set_Twin_Log(bool on)
{
	_TwinLog = on;
	_TwinsLogged.clear();
}


/// <summary>
/// Marks the record of the Draw_Shape just recorded as drawn from its TC32 sidecar. sprite, tf
/// and light are what that call resolved (any may be null: then only the crop is kept).
/// </summary>
static void Record_Tc32_Into(ShapeSet const * shapefile, int shapenum, int base_x, int base_y, Rect const & window,
	tc32::TcSprite const * sprite, tc32::TcFrameRT const * tf, tc32::TcLight const * light)
{
	if (!GpuSprite_Active || _LastShapeRecord < 0 || _LastShapeRecord >= (int)_Records.size()) {
		return;
	}
	SpriteRecord & rec = _Records[size_t(_LastShapeRecord)];
	if (rec.Shape != shapefile || rec.Frame != shapenum) {
		return;
	}
	_LastShapeRecord = -1;
	rec.Tc32 = true;
	_Stats.Tc32++;

	/*
	 * The TC32 frame has its own crop, placed from the position before the 8-bit frame offset
	 * (tc_engine_glue.cpp); both areas are kept out of the parity figure.
	 */
	int const rec_vein_grow_up = (rec.ZShape == nullptr) ? Vein_Warp_Grow_Up(rec.FxIndex) : 0;
	if (tf != nullptr) {
		int const rect_grow_up = ((rec.Flags & SHAPE_DARKEN) == 0) ? rec_vein_grow_up : 0;
		Rect const placed(window.X + base_x + tf->x, window.Y + base_y + tf->y - rect_grow_up, tf->w, tf->h + rect_grow_up);
		Rect const clip = Intersect(Intersect(placed, window), TacticalRect);
		if (clip.Is_Valid()) {
			rec.Tc32Rect = Rect(clip.X - TacticalRect.X, clip.Y - TacticalRect.Y, clip.Width, clip.Height);
		}
	}

	/*
	 * What true-colour frames draw instead of the 8-bit frame: the TC32 frame where
	 * Tc32_Try_Draw_Shape put it, with TcPlanDraw's choices. That path only succeeds for a
	 * LightConvertClass drawer and for flags TcPlanDraw accepts, so the flags are read here as
	 * TcPlanDraw reads them: remap scope (normal) first, then translucency (25, 50, 75), then
	 * darken, else opaque; z read-write with ZWRITE, read with ZREAD or ZGRAD; lit with ALPHA
	 * unless darkened. It goes through Bit_Blit, so its depth is stepped as Bit_Blit steps a
	 * block (from the clipped rectangle), not as RLE_Blit steps the 8-bit frame.
	 */
	if (tf == nullptr || !tf->present || light == nullptr) {
		return;
	}
	rec.TcSpritePtr = sprite;
	rec.TcFrame = tf;
	rec.TcLight = light;
	unsigned int const flags = rec.Flags;
	unsigned int const lucent = flags & SHAPE_TRANSLUCENT75;
	if ((flags & SHAPE_REMAP) != 0 && tc32::TcRemapScope::For(shapefile) != nullptr) {
		rec.TcBlend = BLEND_OPAQUE;
	} else if (lucent == SHAPE_TRANSLUCENT25) {
		rec.TcBlend = BLEND_LUCENT25;
	} else if (lucent == SHAPE_TRANSLUCENT50) {
		rec.TcBlend = BLEND_LUCENT50;
	} else if (lucent == SHAPE_TRANSLUCENT75) {
		rec.TcBlend = BLEND_LUCENT75;
	} else if (flags & SHAPE_DARKEN) {
		rec.TcBlend = BLEND_DARKEN;
	} else {
		rec.TcBlend = BLEND_OPAQUE;
	}
	rec.TcDepthMode = (flags & SHAPE_ZWRITE) ? 2 : ((flags & (SHAPE_ZREAD | SHAPE_ZGRAD)) ? 1 : 0);
	rec.TcLit = (flags & SHAPE_ALPHA) != 0 && rec.TcBlend != BLEND_DARKEN;
	// A living terrain frame needs the same depth split even at zero interpolation or with day lift disabled.
	bool const living = _TheaterArt && _MixNext >= 0 && rec.TcDepthMode == 2 && rec.TcBlend == BLEND_OPAQUE && !rec.Ui;
	bool const theater = _TheaterArt && (living || TheaterDayLift.Is_On()) && Tc32_Is_Theater_Art(*sprite);
	rec.TcTheater = theater && TheaterDayLift.Is_On();
	rec.TcLiving = theater && living;

	if (tf->w <= 0 || tf->h <= 0) {
		return;		// Empty frame: TcClip stays empty, nothing is drawn (as on the CPU).
	}
	Rect const image_abs(window.X + base_x + tf->x, window.Y + base_y + tf->y, tf->w, tf->h);
	int const tc_vein_grow_up = (rec.TcBlend != BLEND_DARKEN) ? rec_vein_grow_up : 0;
	Rect const cull_abs = (tc_vein_grow_up > 0)
		? Rect(image_abs.X, image_abs.Y - tc_vein_grow_up, image_abs.Width, image_abs.Height + tc_vein_grow_up)
		: image_abs;
	Rect const drawn_abs = Intersect(cull_abs, window);
	Rect const clip = Intersect(drawn_abs, TacticalRect);
	if (!drawn_abs.Is_Valid() || !clip.Is_Valid()) {
		return;
	}
	if (_TwinLog && _TwinsLogged.insert(sprite->name + ":" + std::to_string(shapenum)).second) {
		DebugString("[TWINLOG] frame=%d %s %d of %d\n", (int)Frame, sprite->name.c_str(), shapenum, (int)sprite->file.frames.size());
	}
	rec.TcX = image_abs.X - TacticalRect.X;
	rec.TcY = image_abs.Y - TacticalRect.Y;
	rec.TcClipX0 = clip.X - TacticalRect.X;
	rec.TcClipY0 = clip.Y - TacticalRect.Y;
	rec.TcClipX1 = rec.TcClipX0 + clip.Width;
	rec.TcClipY1 = rec.TcClipY0 + clip.Height;
	if (rec.TcDepthMode != 0) {
		SpriteRecord depth;
		Compute_Depth(depth, rec.ZGrad, rec.ZDepth, drawn_abs.Y, image_abs.Y + image_abs.Height, false, false);
		rec.TcZ0 = depth.Z0;
		rec.TcF0 = depth.F0;
		rec.TcDen = depth.Den;
		rec.TcNum = depth.Num;
		rec.TcWrap = depth.Wrap;
		rec.TcRowTop = depth.RowTop;
		if (rec.ZShape != nullptr) {
			rec.TcZ0 = rec.Z0;	// The z-shape counts from the bottom row of the 8-bit frame.
		}
	}
}


void GpuSprite_Record_Tc32(ShapeSet const * shapefile, int shapenum, int base_x, int base_y, Rect const & window)
{
	if (!GpuSprite_Active || _LastShapeRecord < 0 || _LastShapeRecord >= (int)_Records.size()) {
		return;
	}
	SpriteRecord const & rec = _Records[size_t(_LastShapeRecord)];
	if (rec.Shape != shapefile || rec.Frame != shapenum) {
		return;
	}
	tc32::TcSprite const * sprite = Tc32_Draw_Sprite(shapefile, shapenum);
	tc32::TcFrameRT const * tf = (sprite != nullptr) ? sprite->GetFrame(shapenum) : nullptr;
	Record_Tc32_Into(shapefile, shapenum, base_x, base_y, window, sprite, tf, Tc32_Resolve_Lighting(rec.Convert));
}


void GpuSprite_Record_Tc32_Resolved(ShapeSet const * shapefile, int shapenum, int base_x, int base_y, Rect const & window,
	tc32::TcSprite const * sprite, tc32::TcFrameRT const * frame, tc32::TcLight const * light)
{
	Record_Tc32_Into(shapefile, shapenum, base_x, base_y, window, sprite, frame, light);
}


bool GpuSprite_Record_Bit_Blit(Surface const & dest, ConvertClass const & convert, Blitter const * blitter, unsigned char const * remap, Rect const & dcliprect, Rect const & ddrect, Surface const & source, Rect const & scliprect, Rect const & ssrect, int zdepth, int zgrad, int intensity)
{
	bool const tile_layer = GpuSprite_Skip_Cpu && (&dest == TileSurface || Ghost_Skips_Cpu(dest));
	if (!GpuSprite_Active || !dcliprect.Is_Valid() || !scliprect.Is_Valid() || !ddrect.Is_Valid() || !ssrect.Is_Valid()) {
		return tile_layer;
	}

	Rect drect = ddrect;
	Rect srect = ssrect;
	if (drect.Width != srect.Width || drect.Height != srect.Height) {
		// Blit_Clip's scaling branch intersects window-relative and absolute rectangles; not followed here.
		Rect const area = Intersect(Rect(dcliprect.X + ddrect.X, dcliprect.Y + ddrect.Y, ddrect.Width, ddrect.Height), dcliprect);
		SpriteRecord * rec = New_Record(dest, area, KIND_BLOCK);
		if (rec != nullptr) {
			rec->Mode.NotDrawn = ND_SIZE;
		}
		return tile_layer;
	}
	if (!Clip_Pair(drect, dcliprect, srect, scliprect)) {
		return tile_layer;
	}
	Rect const drawn_abs(dcliprect.X + drect.X, dcliprect.Y + drect.Y, drect.Width, drect.Height);
	SpriteRecord * rec = New_Record(dest, drawn_abs, KIND_BLOCK);
	if (rec == nullptr) {
		return tile_layer;
	}

	unsigned int flags = 0;
	if (!Find_Flags(convert, blitter, flags)) {
		rec->Mode.NotDrawn = ND_BLITTER;
		return tile_layer;
	}
	if (source.Bytes_Per_Pixel() != 1) {
		rec->Mode.NotDrawn = ND_EIGHT_BIT;
		return tile_layer;
	}

	/*
	 * The source is a scratch surface the next object overwrites, so the pixels Bit_Blit will
	 * read are copied now. The image is exactly the clipped part.
	 */
	size_t const bytes = size_t(srect.Width) * size_t(srect.Height);
	if (_Pixels.size() + bytes > MAX_PIXEL_BYTES) {
		rec->Mode.NotDrawn = ND_PIXELS;
		return tile_layer;
	}
	void const * ptr = nullptr;
	{
		CompositeDirtyKnownLockScope known_lock;
		ptr = source.Lock(Point2D(scliprect.X + srect.X, scliprect.Y + srect.Y));
	}
	if (ptr == nullptr) {
		rec->Mode.NotDrawn = ND_PIXELS;
		return tile_layer;
	}
	rec->PixelOffset = uint32_t(_Pixels.size());
	_Pixels.resize(_Pixels.size() + bytes);
	int const stride = source.Stride();
	for (int row = 0; row < srect.Height; ++row) {
		std::memcpy(_Pixels.data() + rec->PixelOffset + size_t(row) * size_t(srect.Width), static_cast<uint8_t const *>(ptr) + size_t(row) * size_t(stride), size_t(srect.Width));
	}
	source.Unlock();
	rec->ImageW = srect.Width;
	rec->ImageH = srect.Height;

	Finish_Record(*rec, convert, remap, flags, false, drawn_abs, drawn_abs, zdepth, zgrad, intensity, false);
	// True-colour frames: a voxel block's true-colour twin, of exactly the copied area (voxtc.h).
	if (VoxelTc::Wanted() && rec->Mode.NotDrawn == ND_NONE && rec->Mode.Blend != BLEND_DARKEN && !rec->Mode.NoTrans) {
		Voxel_Tc_Attach_Surface(*rec, source, Rect(scliprect.X + srect.X, scliprect.Y + srect.Y, srect.Width, srect.Height));
	}
	return Cpu_May_Skip(dest, rec, drawn_abs);
}


bool GpuSprite_Record_Rle(Surface const & dest, ConvertClass const & convert, unsigned int flags, void const * rle_data, int width, int height, Rect const & dcliprect, Rect const & ddrect, int zdepth, int zgrad, int intensity)
{
	bool const tile_layer = GpuSprite_Skip_Cpu && (&dest == TileSurface || Ghost_Skips_Cpu(dest));
	if (!GpuSprite_Active || rle_data == nullptr || width <= 0 || height <= 0 || !dcliprect.Is_Valid()) {
		return tile_layer;
	}

	Rect drect = ddrect;
	Rect srect(0, 0, width, height);
	Rect const swindow(0, 0, width, height);
	if (drect.Width != width || drect.Height != height || !Clip_Pair(drect, dcliprect, srect, swindow)) {
		return tile_layer;
	}
	Rect const drawn_abs(dcliprect.X + drect.X, dcliprect.Y + drect.Y, drect.Width, drect.Height);
	Rect const image_abs(dcliprect.X + ddrect.X, dcliprect.Y + ddrect.Y, width, height);
	SpriteRecord * rec = New_Record(dest, drawn_abs, KIND_VOXEL_RLE);
	if (rec == nullptr) {
		return tile_layer;
	}

	// The cache entry can be evicted and reused later this frame, so it is decoded now.
	size_t const bytes = size_t(width) * size_t(height);
	if (_Pixels.size() + bytes > MAX_PIXEL_BYTES) {
		rec->Mode.NotDrawn = ND_PIXELS;
		return tile_layer;
	}
	rec->PixelOffset = uint32_t(_Pixels.size());
	_Pixels.resize(_Pixels.size() + bytes);
	Decode_Rle(static_cast<uint8_t const *>(rle_data), width, height, _Pixels.data() + rec->PixelOffset);
	rec->ImageW = width;
	rec->ImageH = height;

	Finish_Record(*rec, convert, nullptr, flags & ~SHAPE_REMAP, true, drawn_abs, image_abs, zdepth, zgrad, intensity, false);
	// True-colour frames: the twin GpuSprite_Voxel_Tc_Next announced for this cached image.
	if (_VoxTcPendingKey != 0) {
		if (rec->Mode.NotDrawn == ND_NONE && rec->Mode.Blend != BLEND_DARKEN) {
			Voxel_Tc_Attach_Pending(*rec, width, height);
		}
		_VoxTcPendingKey = 0;
		_VoxTcPendingPixels = nullptr;
		_VoxTcPendingNormals = nullptr;
	}
	return Cpu_May_Skip(dest, rec, drawn_abs);
}


bool GpuSprite_Voxel_Tc_Next(uint64_t key, uint16_t const * pixels, int width, int height, uint8_t const * normals)
{
	_VoxTcPendingKey = 0;
	_VoxTcPendingPixels = nullptr;
	_VoxTcPendingNormals = nullptr;
	if (key == 0 || !GpuSprite_Active || !VoxelTc::Wanted() || width <= 0 || height <= 0) {
		return false;
	}
	if (pixels == nullptr && !Voxel_Tc_Resident(key, width, height, nullptr)) {
		return false;
	}
	_VoxTcPendingKey = key;
	_VoxTcPendingPixels = pixels;
	_VoxTcPendingNormals = (pixels != nullptr) ? normals : nullptr;
	_VoxTcPendingW = width;
	_VoxTcPendingH = height;
	return true;
}


/*
 * GPU voxels (gpuvoxel.h, docs/gpu_voxels.md). The page and its reserved quadrant; whether
 * unit shadows from lights are being recorded (their caster outline is read from the 8-bit
 * atlas, which a GPU voxel image has no copy in); and the two record makers, which follow
 * GpuSprite_Record_Rle and GpuSprite_Record_Bit_Blit line for line (the same clipping,
 * rectangles, depth stepping, blend and light) and only take the pixels from the job.
 */
bool GpuSprite_Gpu_Voxel_Page(uint16_t * tex_idx, int * x0, int * y0, int * size)
{
	if (!_Available || !_TrueColourSupported || !_TrueColourRequested || !Voxel_Tc_Ensure_Page() || !_VoxTcComputeWrite || _VoxTcTwinQuads >= VOXTC_QUADS) {
		return false;
	}
	int const q = VOXTC_QUADS - 1;
	if (tex_idx != nullptr) *tex_idx = _VoxTcPage.idx;
	if (x0 != nullptr) *x0 = (q % 2) * VOXTC_QUAD;
	if (y0 != nullptr) *y0 = (q / 2) * VOXTC_QUAD;
	if (size != nullptr) *size = VOXTC_QUAD;
	return true;
}


bool GpuSprite_Casters_Active(void)
{
	return _CastSetCount > 0;
}


/// <summary>
/// Shared tail of the two GPU voxel record makers: a record that can be drawn from the job, or
/// none. Anything the image would need its 8-bit copy for (a cloak group or tag, light casters,
/// a darkening or index-0-drawing blit) is refused, and the caller draws the object on the CPU.
/// </summary>
static bool Gpu_Voxel_Record_Ok(SpriteRecord const & rec)
{
	return rec.Mode.NotDrawn == ND_NONE && rec.Mode.Blend != BLEND_DARKEN && !rec.Mode.NoTrans && rec.CloakGroup < 0 && !rec.Cloak && rec.CastCount == 0 && !rec.Ui;
}


/*
 * Per-pixel depth only where the record stands for an opaque upright image that tests depth
 * (ZGRAD_90DEG, the gradient the per-pixel depth reproduces on a vertical face); anything else
 * keeps the stepped depth it had.
 */
static bool Gpu_Voxel_Depth_Ok(SpriteRecord const & rec, int job, int zgrad)
{
	return rec.Mode.DepthMode != 0 && rec.Mode.Blend == BLEND_OPAQUE && !rec.Mode.Warp && zgrad == ZGRAD_90DEG && GpuVoxel_Job_Depth(job);
}


bool GpuSprite_Record_Gpu_Voxel_Rle(int job, Surface const & dest, ConvertClass const & convert, unsigned int flags, int width, int height, Rect const & dcliprect, Rect const & ddrect, int zdepth, int zgrad, int intensity)
{
	if (!GpuSprite_Active || !GpuSprite_Skip_Cpu || job < 0 || width <= 0 || height <= 0 || !dcliprect.Is_Valid() || _OpenCloakGroup >= 0 || _CastSetCount > 0) {
		return false;
	}
	Rect drect = ddrect;
	Rect srect(0, 0, width, height);
	Rect const swindow(0, 0, width, height);
	if (drect.Width != width || drect.Height != height) {
		return false;
	}
	if (!Clip_Pair(drect, dcliprect, srect, swindow)) {
		return true;	// Nothing of it inside the window: the CPU blit would draw nothing either.
	}
	Rect const drawn_abs(dcliprect.X + drect.X, dcliprect.Y + drect.Y, drect.Width, drect.Height);
	Rect const image_abs(dcliprect.X + ddrect.X, dcliprect.Y + ddrect.Y, width, height);
	SpriteRecord * rec = New_Record(dest, drawn_abs, KIND_VOXEL_RLE);
	if (rec == nullptr) {
		return false;
	}
	rec->ImageW = width;
	rec->ImageH = height;
	rec->GpuVoxJob = job;
	rec->GpuVoxSrcX = 0;
	rec->GpuVoxSrcY = 0;
	Finish_Record(*rec, convert, nullptr, flags & ~SHAPE_REMAP, true, drawn_abs, image_abs, zdepth, zgrad, intensity, false);
	if (!Gpu_Voxel_Record_Ok(*rec) || !Cpu_May_Skip(dest, rec, drawn_abs)) {
		rec->Mode.NotDrawn = ND_PIXELS;		// Never drawn; the caller draws the object on the CPU.
		return false;
	}
	rec->GpuVoxDepth = Gpu_Voxel_Depth_Ok(*rec, job, zgrad);
	return true;
}


bool GpuSprite_Record_Gpu_Voxel_Blit(int job, Surface const & dest, ConvertClass const & convert, Blitter const * blitter, Rect const & dcliprect, Rect const & ddrect, Rect const & scliprect, Rect const & ssrect, int zdepth, int zgrad, int intensity)
{
	if (!GpuSprite_Active || !GpuSprite_Skip_Cpu || job < 0 || !dcliprect.Is_Valid() || !scliprect.Is_Valid() || !ddrect.Is_Valid() || !ssrect.Is_Valid()
		|| _OpenCloakGroup >= 0 || _CastSetCount > 0) {
		return false;
	}
	Rect drect = ddrect;
	Rect srect = ssrect;
	if (drect.Width != srect.Width || drect.Height != srect.Height) {
		return false;
	}
	if (!Clip_Pair(drect, dcliprect, srect, scliprect)) {
		/*
		 * Nothing of it is inside the window: the CPU blit would draw nothing either. Not a
		 * failure, and nothing to record.
		 */
		return true;
	}
	Rect const drawn_abs(dcliprect.X + drect.X, dcliprect.Y + drect.Y, drect.Width, drect.Height);
	SpriteRecord * rec = New_Record(dest, drawn_abs, KIND_BLOCK);
	if (rec == nullptr) {
		return false;
	}
	unsigned int flags = 0;
	if (!Find_Flags(convert, blitter, flags)) {
		rec->Mode.NotDrawn = ND_BLITTER;
		return false;
	}
	rec->ImageW = srect.Width;
	rec->ImageH = srect.Height;
	rec->GpuVoxJob = job;
	rec->GpuVoxSrcX = scliprect.X + srect.X;
	rec->GpuVoxSrcY = scliprect.Y + srect.Y;
	Finish_Record(*rec, convert, nullptr, flags, false, drawn_abs, drawn_abs, zdepth, zgrad, intensity, false);
	if (!Gpu_Voxel_Record_Ok(*rec) || !Cpu_May_Skip(dest, rec, drawn_abs)) {
		rec->Mode.NotDrawn = ND_PIXELS;
		return false;
	}
	rec->GpuVoxDepth = Gpu_Voxel_Depth_Ok(*rec, job, zgrad);
	return true;
}


void GpuSprite_Capture_Cpu_Compare(int frame, Surface & composite)
{
	if (!GpuSprite_Active || _CompareState != CompareState::Idle || composite.Bytes_Per_Pixel() != 2) {
		return;
	}
	int const w = TacticalRect.Width;
	int const h = TacticalRect.Height;
	if (w <= 0 || h <= 0) {
		return;
	}

	void * ptr = nullptr;
	{
		CompositeDirtyKnownLockScope known_lock;
		ptr = composite.Lock(Point2D(TacticalRect.X, TacticalRect.Y));
	}
	if (ptr == nullptr) {
		return;
	}

	_CpuRef.resize(size_t(w) * size_t(h));
	int const stride = composite.Stride();
	uint8_t const * src = static_cast<uint8_t const *>(ptr);
	for (int y = 0; y < h; ++y) {
		std::memcpy(_CpuRef.data() + size_t(y) * size_t(w), src + size_t(y) * size_t(stride), size_t(w) * sizeof(uint16_t));
	}
	composite.Unlock();

	_CompareFrame = frame;
	_CompareW = w;
	_CompareH = h;
	_CompareState = CompareState::Captured;
}


/// <summary>
/// Emits the recorded frame: every record's pointers are resolved into colour table slots,
/// atlas places, vertices and parameters (and the uploads they need are queued), and the record
/// list is dropped. Called when the frame's recording ends, or by the submit if it was not.
/// </summary>
/// <summary>
/// Can a sprite of drawer `want` draw from the slot held for drawer `have` with only a slightly
/// different tint? Same art palette, level count, tint mask and house remap.
/// </summary>
static bool Slots_Interchangeable(ConvertClass const * have, unsigned char const * have_remap, ConvertClass const * want, unsigned char const * want_remap)
{
	if (have_remap != want_remap) {
		return false;
	}
	LightConvertClass const * const a = have->As_Light_Convert();
	LightConvertClass const * const b = want->As_Light_Convert();
	if (a == nullptr || b == nullptr) {
		return have == want;
	}
	if (&a->Get_Art_Palette() != &b->Get_Art_Palette() || a->Intensity_Levels() != b->Intensity_Levels()) {
		return false;
	}
	bool const * const mask_a = a->Get_Tint_Mask();
	bool const * const mask_b = b->Get_Tint_Mask();
	return mask_a == mask_b || (mask_a != nullptr && mask_b != nullptr && std::memcmp(mask_a, mask_b, 256u * sizeof(bool)) == 0);
}


/*
 * A frame that needs more (drawer, remap) pairs than there are slots (a wide view over many
 * differently tinted cells) must not starve the records emitted last: those were silently dropped
 * (Dogma Day Afternoon at 4K lost its infantry and building flags). Every set of interchangeable
 * pairs first gets a slot for its busiest member, then the busiest of the rest take what is left,
 * and the remainder draw from the nearest tint of their set (Borrow_Slot). No set goes without.
 */
static void Reserve_Slots(size_t drawable)
{
	struct Want
	{
		ConvertClass const * Convert;
		unsigned char const * Remap;
		int Count;
		int Next;		// Next pair of the same hash bucket, -1 at the end.
	};
	/*
	 * Counted every frame, so the containers are kept and only cleared (no allocation once warm),
	 * and a run of records of one pair, the common case, costs a compare each.
	 */
	static std::vector<Want> wants;
	static std::unordered_map<uint64_t, int> heads;
	wants.clear();
	heads.clear();
	{
		int last = -1;
		for (size_t i = 0; i < drawable; ++i) {
			SpriteRecord const & rec = _Records[i];
			if (rec.Convert == nullptr || rec.Mode.NotDrawn != ND_NONE) {
				continue;
			}
			if (last >= 0 && wants[size_t(last)].Convert == rec.Convert && wants[size_t(last)].Remap == rec.Remap) {
				wants[size_t(last)].Count++;
				continue;
			}
			uint64_t const key = (uint64_t(reinterpret_cast<uintptr_t>(rec.Convert)) * 0x9E3779B97F4A7C15ull) ^ uint64_t(reinterpret_cast<uintptr_t>(rec.Remap));
			auto const it = heads.find(key);
			int index = (it != heads.end()) ? it->second : -1;
			while (index >= 0 && !(wants[size_t(index)].Convert == rec.Convert && wants[size_t(index)].Remap == rec.Remap)) {
				index = wants[size_t(index)].Next;
			}
			if (index >= 0) {
				wants[size_t(index)].Count++;
			} else {
				int const next = (it != heads.end()) ? it->second : -1;
				index = int(wants.size());
				wants.push_back({ rec.Convert, rec.Remap, 1, next });
				heads[key] = index;
			}
			last = index;
		}
	}
	if (wants.size() <= size_t(LUT_SLOTS)) {
		return;
	}

	std::vector<SlotDemand> demands(wants.size());
	std::vector<size_t> group_head;
	for (size_t i = 0; i < wants.size(); ++i) {
		size_t group = 0;
		while (group < group_head.size() && !Slots_Interchangeable(wants[group_head[group]].Convert, wants[group_head[group]].Remap, wants[i].Convert, wants[i].Remap)) {
			++group;
		}
		if (group == group_head.size()) {
			group_head.push_back(i);
		}
		demands[i] = { int(group), wants[i].Count };
	}
	for (size_t index : Slot_Request_Order(demands)) {
		Ensure_Slot(wants[index].Convert, wants[index].Remap);
	}
}


/// Once in a picture, before anything is drawn from the pages: they let go of a little of what was not drawn for long, and that of the HD
/// pictures grows when too much of it is in use.
static void Tidy_Pages(void)
{
	FrameProf::Scope prof_room(FrameProf::S_Hd_Room);
	constexpr uint32_t LOOK = 30u;			// Pictures from one question whether the page is large enough to the next.
	_AtlasPage.Tidy(_EmitSerial);
	// The lists still know what the pages gave up.
	if (_ContentCache.size() > 2u * _AtlasPage.Count() + 4096u) {
		std::erase_if(_ContentCache, [](auto const & item) { return !_AtlasPage.Holds(item.second.Place); });
	}
	if (_Mode != 1) {
		return;
	}
	if (_TcGrowTarget == 0 && _EmitSerial % LOOK == 0u && _TcPage.Is_Crowded(_EmitSerial)) {
		if (int const larger = Larger_Tc_Atlas(); larger > 0) {
			_TcGrowTarget = larger;
			_TcGrowSince = _EmitSerial;
		}
	}
	if (_TcGrowTarget > 0) {
		int const larger = Larger_Tc_Atlas();
		if (larger <= 0) {
			_TcGrowTarget = 0;
		} else {
			_TcGrowTarget = larger;
			// Ask side threads for evicted in-use frames before emptying the page so growth at rest does not stall one picture.
			size_t missing = 0;
			for (auto const & kv : _TcCache) {
				tc32::TcFrameRT const * const frame = kv.first;
				if (frame == nullptr || frame->owner == nullptr || frame->built_scale <= 1
					|| !_TcPage.Holds(kv.second.Place) || _EmitSerial - kv.second.Used > ShelfPage::IN_USE) {
					continue;
				}
				tc32::TcFrameRT const * tmp = nullptr;
				if (frame->owner->Look(frame->source.index, frame->built_scale, tmp, false) != tc32::TcSprite::Held::TEXELS) {
					++missing;
					frame->owner->Ask(frame->source.index, frame->built_scale, true);
				}
			}
			constexpr uint32_t MAX_GROW_WAIT = 30u;
			if (missing == 0u || _EmitSerial - _TcGrowSince >= MAX_GROW_WAIT) {
				int const target = _TcGrowTarget;
				Resize_Tc_Atlas(target);
				Ensure_True_Colour_Resources();
				_Uploads.AtlasResets++;
				_TcChange.IsOn = true;
				_TcChange.Since = _EmitSerial;
			}
		}
	}
	// What the last density wanted is let go sooner while the next one comes in.
	_TcPage.Tidy(_EmitSerial, _TcChange.IsOn ? 60u : ShelfPage::IN_USE);
	Prune_Sign2x_Page();
	if (_TcCache.size() > 2u * _TcPage.Count() + 4096u) {
		std::erase_if(_TcCache, [](auto const & item) { return !_TcPage.Holds(item.second.Place); });
	}
}


/// A pass over the records found a page full. It gives up what this picture draws the least from, so that the next pass has room for what is
/// missing; the page of HD pictures grows instead when the view alone wants most of it. The last pass gets an empty page.
static void Make_Room(int pass, bool is_last)
{
	FrameProf::Scope prof_room(FrameProf::S_Hd_Room);
	FrameProf::Add(FrameProf::S_V_Hd_Pass, 1.0);
	if (_AtlasOverflow) {
		if (is_last) {
			Reset_Atlas();
			_Uploads.AtlasResets++;
		} else {
			_PlacedRow.Send(_Atlas, _MatPage);
			_AtlasPage.Give_Up(_AtlasMissed.Texels + _AtlasMissed.Texels / 2u * size_t(1 + pass), _EmitSerial);
		}
	}
	if (_TcOverflow) {
		bool const is_small = TcPage::Is_Too_Small(_TcPage.Drawn_Since(_EmitSerial, 0u) + _TcMissed.Texels, _TcPage.Texels());
		int const larger = is_small ? Larger_Tc_Atlas() : 0;
		if (larger > 0) {
			Resize_Tc_Atlas(larger);
			Ensure_True_Colour_Resources();
			_Uploads.AtlasResets++;
			if (!_TcChange.IsOn) {
				_TcChange.IsOn = true;
				_TcChange.Since = _EmitSerial;
				_TcChange.Place = DensityChange::PLACED;
				_TcChange.Build = DensityChange::BUILT;
			}
		} else if (is_last) {
			Reset_Tc_Atlas();
			_Uploads.AtlasResets++;
		} else {
			_PlacedTcRow.Send(_TcAtlas, _TcAux);
			_TcPage.Give_Up(_TcMissed.Texels + _TcMissed.Texels / 2u * size_t(1 + pass), _EmitSerial);
		}
	}
}


/// Lists the frames that a zoom to the next stops would draw: of what lies there, at the density it would have.
static void List_Wanted(void)
{
	static constexpr int LOOP_MOST = 64;	// Frames of a picture that goes round. Larger files hold a soldier's or a machine's every pose.
	_TcWanted.clear();
	_TcWantedAt = 0;
	_TcWantedSince = _EmitSerial;
	_TcHasRoom = double(_TcPage.Drawn_Since(_EmitSerial, ShelfPage::IN_USE)) < 0.45 * double(_TcPage.Texels());
	float const zoom = Camera_Zoom();
	struct Step { float Zoom; int Scale; bool IsLikely; };
	Step const steps[] = { { 1.0f, 1, true }, { 1.38f, 2, true }, { 3.68f, 4, zoom >= 1.9f } };
	struct Near { tc32::TcSprite const * Sprite; int Frame; Point2D At; };
	static std::vector<Near> near_by;
	near_by.clear();
	auto const part_of = [](float zoom) {
		Rect part = Camera_Zoom_Part(zoom);
		part.X -= part.Width / 10 + 64;
		part.Y -= part.Height / 10 + 64;
		part.Width += part.Width / 5 + 128;
		part.Height += part.Height / 5 + 128;
		return part;
	};
	// The parts hold the point under the mouse at one place: the first has the others within it.
	HdPictures::For_Each_Near(part_of(steps[0].Zoom), [&](ShapeSet const * shape, int frame, Point2D const & at) {
		if (tc32::TcSprite const * const sprite = Tc32_Draw_Sprite(shape, -1)) {
			near_by.push_back({ sprite, frame, at });
		}
	});
	std::unordered_set<uint64_t> seen;
	for (Step const & step : steps) {
		if (!step.IsLikely) {
			continue;
		}
		seen.clear();
		Rect const part = part_of(step.Zoom);
		for (Near const & thing : near_by) {
			bool const one_x_only = (thing.Frame == tc32::FRAME_1X_ONLY);
			if (one_x_only && step.Scale > 1) {
				continue;
			}
			int const count = int(thing.Sprite->file.frames.size());
			if (!part.Is_Point_Within(thing.At) || thing.Sprite->ScaleFor(step.Scale) != step.Scale || (thing.Frame < 0 && count > LOOP_MOST)
				|| !seen.insert((uint64_t(reinterpret_cast<uintptr_t>(thing.Sprite)) << 12) + uint64_t(thing.Frame + 3)).second) {
				continue;
			}
			int first = 0, last = 0;
			tc32::FrameRange(thing.Frame, count, first, last);
			for (int index = first; index < last; ++index) {
				tc32::Tc32Frame const & frame = thing.Sprite->file.frames[size_t(index)];
				if ((frame.flags & tc32::FF_PRESENT) != 0 && frame.w > 0 && frame.h > 0) {
					_TcWanted.push_back({ thing.Sprite, index, step.Scale, !one_x_only });
				}
			}
		}
	}
}


/// Reads what a frame is lit and placed with, which would otherwise be read in the picture that shows it first. False: there is no time left.
static bool Read_Ahead(WantedFrame const & want, tc32::TcFrameRT const & plain, double & left_ms)
{
	uintptr_t const key = reinterpret_cast<uintptr_t>(&plain) | (want.Scale > 1 ? 1u : 0u);
	if (_TcRead.contains(key)) {
		return true;
	}
	if (left_ms <= 0.0) {
		return false;
	}
	auto const from = std::chrono::steady_clock::now();
	static SpriteRecord rec;
	rec.TcSpritePtr = want.Sprite;
	rec.TcFrame = &plain;
	rec.Frame = want.Index;
	Thing_Light(rec, want.Scale > 1);
	GpuDepthFrameInfo depth;
	if (!plain.shadow) {
		Resolve_Tc_Depth(rec, depth);
	}
	_TcRead.insert(key);
	left_ms -= std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
	return true;
}


// Frames that wait for the side threads at once.
static constexpr size_t ASKED_MOST = 256u;


/// Brings what an ordinary frame ahead needs to the page. False: there is no room for it.
static bool Place_Wanted(WantedFrame const & want, tc32::TcFrameRT const * frame, tc32::TcFrameRT const * plain)
{
	AtlasEntry entry;
	auto const & lights = _ThingLightOf[want.Scale > 1 ? 1 : 0];
	auto const light = lights.find(plain);
	return Ensure_Tc_Frame(frame, entry, light != lights.end() && light->second.IsKnown, true, want.Scale, true);
}


/// Brings all that the first changes of zoom will want to the page, while the match is not shown yet: a wheel turned at once finds it there.
static void Warm_Up(void)
{
	using Clock = std::chrono::steady_clock;
	constexpr int MOST_MS = 2000;
	constexpr size_t MOST_TEXELS = 24u << 20;
	auto const from = Clock::now();
	auto const wait = [until = from + std::chrono::milliseconds(MOST_MS)] {
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
		return Clock::now() < until;
	};
	bool has_time = true;
	for (int pass = 0; pass < 2; ++pass) {
		while (has_time && Tc32_Is_Reading()) {
			has_time = wait();
		}
		List_Wanted();		// The first pass asks for the art of what stands there.
	}
	int const files_ms = int(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - from).count());
	size_t asked = 0;
	size_t placed = 0;
	size_t texels = 0;
	for (; has_time && _TcHasRoom && _TcWantedAt < _TcWanted.size(); ++_TcWantedAt) {
		for (asked = std::max(asked, _TcWantedAt); asked < _TcWanted.size() && tc32::TcSprite::Asked() < ASKED_MOST; ++asked) {
			_TcWanted[asked].Sprite->Ask(_TcWanted[asked].Index, _TcWanted[asked].Scale, false);
			if (_TcWanted[asked].Scale > 1) {
				_TcWanted[asked].Sprite->Ask(_TcWanted[asked].Index, 1, false);
			}
		}
		WantedFrame const & want = _TcWanted[_TcWantedAt];
		auto const ready = [&](int scale, tc32::TcFrameRT const * & frame) {
			while (want.Sprite->Look(want.Index, scale, frame) != tc32::TcSprite::Held::TEXELS) {
				if (!want.Sprite->Ask(want.Index, scale, true) && want.Sprite->Look(want.Index, scale, frame) != tc32::TcSprite::Held::TEXELS) {
					return false;
				}
				has_time = has_time && wait();
				if (!has_time) {
					return false;
				}
			}
			return frame != nullptr;
		};
		tc32::TcFrameRT const * plain = nullptr;
		tc32::TcFrameRT const * frame = nullptr;
		if (!ready(1, plain) || !ready(want.Scale, frame)) {
			continue;
		}
		double left_ms = 1.0;
		Read_Ahead(want, *plain, left_ms);
		if (want.Place && texels < MOST_TEXELS && !_TcCache.contains(frame)) {
			if (!Place_Wanted(want, frame, plain)) {
				break;
			}
			++placed;
			texels += frame->texels.size();
		}
	}
	DebugString("[GPUSPRITE] the pictures for the first zoom: %d of %d looked at, %d placed (%d texels), %d ms, %d of them for files\n", int(_TcWantedAt),
		int(_TcWanted.size()), int(placed), int(texels), int(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - from).count()), files_ms);
}


/// Brings a little of what the next change of zoom will want to the page, and keeps what is there. Nothing is drawn from it now.
static void Place_Ahead(void)
{
	constexpr int LOOKS = 500;				// Frames looked at in one picture.
	if (_TcFirstPicture) {
		_TcFirstPicture = false;
		Warm_Up();
	}
	HdPictures::Look_Ahead_Signs(double(_EmitSerial) / 60.0);
	if (_TcWantedAt >= _TcWanted.size() && (_TcWantedSince == 0u || _EmitSerial - _TcWantedSince >= 30u)) {
		List_Wanted();
	}
	size_t const share = _TcChange.IsOn ? _TcChange.Place : DensityChange::AHEAD;
	size_t left = share;
	double left_ms = DensityChange::READ_MS;
	bool is_asking = tc32::TcSprite::Asked() < ASKED_MOST;
	for (int look = 0; look < LOOKS && _TcWantedAt < _TcWanted.size(); ++look, ++_TcWantedAt) {
		WantedFrame const & want = _TcWanted[_TcWantedAt];
		tc32::TcFrameRT const * plain = nullptr;
		bool const is_known = want.Sprite->Look(want.Index, 1, plain, false) != tc32::TcSprite::Held::NO && plain != nullptr;
		if (is_known && !Read_Ahead(want, *plain, left_ms)) {
			break;
		}
		if (!want.Place) {
			if (!is_known && is_asking && want.Sprite->Ask(want.Index, 1, false)) {
				is_asking = tc32::TcSprite::Asked() < ASKED_MOST;
			}
			continue;
		}
		tc32::TcFrameRT const * frame = nullptr;
		tc32::TcSprite::Held const held = want.Sprite->Look(want.Index, want.Scale, frame, _TcHasRoom);
		if (frame != nullptr) {
			auto const it = _TcCache.find(frame);
			if (it != _TcCache.end() && (_TcHasRoom ? _TcPage.Use(it->second.Place, _EmitSerial) : _TcPage.Holds(it->second.Place))) {
				continue;
			}
		}
		if (!_TcHasRoom && want.Scale > 1) {
			continue;
		}
		if (held != tc32::TcSprite::Held::TEXELS) {
			if (is_asking && want.Sprite->Ask(want.Index, want.Scale, false)) {
				is_asking = tc32::TcSprite::Asked() < ASKED_MOST;
			}
			continue;
		}
		if (!is_known || !_TcHasRoom) {
			continue;
		}
		size_t const texels = frame->texels.size();
		if (texels > left && (left < share || _TcChange.IsOn)) {
			break;
		}
		Place_Wanted(want, frame, plain);
		left -= std::min(left, texels);
	}
}


void GpuSprite_Match_Begins(void)
{
	_TcFirstPicture = true;
	_TcSizeForMatch = true;
	_SignDeferDraws = 0;
	_TcChange.HasView = false;
}


static void Bake_Records(int tactw, int tacth, int world_ss)
{
	_BakeWorldSs = std::max(world_ss, 1);
	_FrameSlotsUsed = 0;

	// GPU voxels (gpuvoxel.h): this frame's images get their places before any record is emitted.
	{
		FrameProf::Scope prof_bake(FrameProf::S_Voxel_Bake);
		GpuVoxel_Bake();
	}

	/*
	 * Retinted or freed drawers leave the frame memo alone: it holds where shape bytes lie in the
	 * atlas, which no drawer changes (the page says whether a place still holds; a released picture and a new theatre clear it).
	 */
	if (_InvalidatePending) {
		for (int mode = 0; mode < COLOUR_MODES; ++mode) {
			for (int i = 0; i < BAND_TABLES; ++i) {
				_BandLevels[mode][i] = 0;
			}
		}
		_InvalidatePending = false;
	}

	/*
	 * The atlas page and the colour table slots are kept across frames (see Ensure_Frame,
	 * Ensure_Content, Ensure_Slot): only images and tables not seen before are uploaded. If the
	 * page runs out while this frame is emitted, it gives up what the frame draws least from and
	 * the whole frame is emitted again from the start; the last pass gets an empty page, so a
	 * full one never drops a sprite that would have fitted. Updates from an abandoned pass land
	 * before the redone ones (bgfx applies a frame's texture updates in call order, all before
	 * the views), so the page ends up right.
	 */
	++_EmitSerial;
	_AtlasOverflow = false;

	bool const capture = _CompareState == CompareState::Captured && _CompareW == tactw && _CompareH == tacth;
	if (_CompareState == CompareState::Captured && !capture) {
		_CompareState = CompareState::Idle;
	}

	/*
	 * Colour mode of this frame: what the terrain pass drew its tiles in, except that a frame
	 * whose CPU composite was captured for the compare is always parity (it is being measured).
	 * Slot tables and band tables are per mode, so switching costs nothing kept in the other.
	 */
	_Mode = (_TrueColourRequested && !capture && Ensure_True_Colour_Resources()) ? 1 : 0;
	// The terrain chooses this frame's targets after the units record their fallback outlines.
	_BakedMeshReveal = _Mode == 1 && GpuMesh_Has_Reveal() && Ensure_Mesh_Reveal(tactw, tacth, _BakeWorldSs);
	_VoxLitBake = _Mode == 1 && _LightFrame && !capture && _MatViewSet && bgfx::isValid(_SpriteMat) && GpuTerrain_Get_Material_Fb(nullptr);
	_TcOverflow = false;
	_TcDrawn = 0;
	if (_ThingLightTheater != int(LastTheater)) {
		_ThingLightTheater = int(LastTheater);
		Forget_Thing_Lights();
		GpuTerrain_Read_Light_Of_Things(_ThingLightTheater, _ThingLights);
	}
	_GrowthLightNow = GpuTerrain_Growth_Light();
	_FieldMarks = false;

	size_t const drawable = std::min(_Records.size(), size_t(MAX_SPRITES));
	size_t air_copies = 0;		// Fliers' images drawn into their depth too, in the room the frame's records leave.
	if (_Mode == 1 && !capture && _AirViewSet && (GpuCfx_Wants_Air() || GpuPost_Fx_Scene_Wants_Air())) {
		air_copies = std::min(size_t(std::count_if(_Records.begin(), _Records.begin() + std::ptrdiff_t(drawable), Has_Air_Copy)), size_t(MAX_SPRITES) - drawable);
	}
	FrameStats const recorded_stats = _Stats;
	int ui_batch_start = -1;
	bool const new_frame = _FrameRecorded;
	_FrameRecorded = false;
	_BorrowedSlots.clear();

	// Interface records are emitted last and their plain drawers cannot borrow, so they take their slots first.
	if (!capture) {
		for (size_t i = 0; i < drawable; ++i) {
			SpriteRecord const & rec = _Records[i];
			if (rec.Ui && rec.Convert != nullptr) {
				Ensure_Slot(rec.Convert, rec.Remap);
			}
		}
	}
	if (!capture && Viewdiag_Slot_Reserve()) {
		Reserve_Slots(drawable);
	}

	bool jumped = false;
	if (!capture) {
		int view_cx = 0, view_cy = 0, view_w = 0, view_h = 0;
		if (HdPictures::Shown_View_Center(view_cx, view_cy, view_w, view_h)) {
			jumped = tc32::ViewJumped(_TcChange.HasView, _TcChange.ViewCx, _TcChange.ViewCy, view_cx, view_cy, view_w, view_h);
			_TcChange.HasView = true;
			_TcChange.ViewCx = view_cx;
			_TcChange.ViewCy = view_cy;
		}
	}
	if (jumped) {
		_TcWantedAt = _TcWanted.size();
		_TcWantedSince = 0;
	}
	if (_TcChange.Density != _BakeWorldSs) {
		_TcChange.IsOn = _TcChange.Density != 0 && !capture;
		_TcChange.Density = _BakeWorldSs;
		_TcChange.Since = _EmitSerial;
	} else if (jumped && _BakeWorldSs > 1 && !capture) {
		_TcChange.IsOn = true;
		_TcChange.Since = _EmitSerial;
	} else if (_TcChange.IsOn) {
		_TcChange.IsOn = _TcChange.Waiting != 0 && _EmitSerial - _TcChange.Since < DensityChange::LONGEST && !capture;
	}
	_TcChange.Place = DensityChange::PLACED;
	_TcChange.Build = DensityChange::BUILT;
	Tidy_Pages();
	constexpr int PASSES = 8;
	for (int pass = 0; pass < PASSES; ++pass) {
		_AtlasMissed.Clear();
		_TcMissed.Clear();
		_TcChange.Waiting = 0;
		if (pass > 0) {
			_Stats = recorded_stats;
			_AtlasOverflow = false;
			_TcOverflow = false;
			_TcDrawn = 0;
		}
		if (capture) {
			_Coverage.assign(size_t(tactw) * size_t(tacth), 0);
		}
		_Vertices.clear();
		_HiddenVerts.clear();
		_RevealVerts.clear();
		_SelectVerts.clear();
		_SelectIndices.clear();
		_Indices.clear();
		_MirrorIndices.clear();
		_AirIndices.clear();
		_TranslucentIndices.clear();
		_Batches.clear();
		_WorldItems.clear();
		_CloakPrims.clear();
		for (CloakGroup & g : _CloakGroups) {
			g.Members.clear();
		}
		_CastPrims.clear();
		ZoomDetail_Begin();
		std::memcpy(_WxBaked, _WxState, sizeof(_WxBaked));	// Weather on surfaces: the state this frame was recorded under.
		std::memcpy(_WxTintBaked, _WxTint, sizeof(_WxTintBaked));
		std::memcpy(_IonBaked, _IonState, sizeof(_IonBaked));
		std::memcpy(_IonSheenBaked, _IonSheen, sizeof(_IonSheenBaked));
		_WxBakedAny = false;
		std::memcpy(_FxBaked, _FxFrame, sizeof(_FxBaked));	// Sprite effects: the inputs this frame was recorded under.
		_FxBakedAny = false;
		_DataStaging.assign((((drawable + air_copies) * size_t(DATA_TEXELS) + size_t(DATA_W) - 1) / size_t(DATA_W)) * size_t(DATA_W) * 4u, 0.0f);

		/*
		 * Interface records (recorded inside an interface scope) go after every world record,
		 * behind a separator batch, and are drawn into the interface layer instead of the world
		 * target (see GpuSprite_Ui_Depth). A compared frame keeps them in the world target, in
		 * draw order, as the CPU picture it is measured against has them.
		 */
		int sprite_index = 0;
		size_t air_drawn = 0;
		ui_batch_start = -1;
		for (int part = 0; part < (capture ? 1 : 2); ++part) {
			_CollectWorldItems = (part == 0);
			if (part == 1) {
				ui_batch_start = int(_Batches.size());
				SpriteBatch separator;
				separator.DepthMode = -1;	// Never matches a record, so the next record opens a batch.
				separator.StartIndex = uint32_t(_Indices.size());
				separator.IndexCount = 0;
				_Batches.push_back(separator);
				Emit_Hidden_Overlay(true);
				Emit_Hidden_Overlay(false);	// Show hidden objects: first in the interface layer, under every interface record.
			}
			// The 3D vehicles stand among the records where they were drawn (gpumesh.h).
			int const mesh_count = (part == 0 && !capture && _Mode == 1) ? GpuMesh_Draw_Count() : 0;
			int mesh_next = 0;
			TibModels::Finish();
			bool field_waits = part == 0 && !capture && _Mode == 1 && TibModels::Has_Draws();
			auto const add_meshes = [&](size_t before) {
				if (field_waits && (size_t(TibModels::Draw_Order()) <= before || before >= _Records.size())) {
					// All of the Tiberium field: after the smudges, before whatever was drawn over it without a depth.
					int32_t box[4];
					TibModels::Draw_Box(box);
					GpuSpriteWorldItem item;
					item.X0 = box[0];
					item.Y0 = box[1];
					item.X1 = box[2];
					item.Y1 = box[3];
					item.DepthMode = 2;
					item.Mesh = TibModels::WORLD_ITEM;
					_WorldItems.push_back(item);
					field_waits = false;
				}
				for (; mesh_next < mesh_count && size_t(GpuMesh_Draw_Order(mesh_next)) <= before; ++mesh_next) {
					int32_t box[4];
					GpuMesh_Draw_Box(mesh_next, box);
					GpuSpriteWorldItem item;
					item.X0 = box[0];
					item.Y0 = box[1];
					item.X1 = box[2];
					item.Y1 = box[3];
					item.DepthMode = 2;
					item.Mesh = mesh_next;
					_WorldItems.push_back(item);
				}
			};
			for (size_t i = 0; i < _Records.size(); ++i) {
				add_meshes(i);
				SpriteRecord const & rec = _Records[i];
				if (!capture && rec.Ui != (part == 1)) {
					continue;
				}
				if (HiddenOutlineLogic::Should_Skip_Fallback_Record(_BakedMeshReveal, rec.MeshTookOutline, rec.OutlineOnly)) {
					continue;
				}
				bool drawn = false;
				if (i < drawable) {
					drawn = Emit_Record(rec, sprite_index);
					if (drawn) {
						++sprite_index;
						if (rec.CloakGroup >= 0 && !capture) {
							Add_Cloak_Member(rec);
						}
						if (part == 0 && air_drawn < air_copies && Has_Air_Copy(rec) && Emit_Record(Air_Copy(rec), sprite_index)) {
							++sprite_index;
							++air_drawn;
						}
					}
				} else {
					_Stats.Overflow++;
				}
				if (capture) {
					Mark_Coverage(rec.ClipX0, rec.ClipY0, rec.ClipX1, rec.ClipY1, drawn && !rec.Tc32, rec.Kind);
					if (rec.Tc32 && rec.Tc32Rect.Is_Valid()) {
						Mark_Coverage(rec.Tc32Rect.X, rec.Tc32Rect.Y, rec.Tc32Rect.X + rec.Tc32Rect.Width, rec.Tc32Rect.Y + rec.Tc32Rect.Height, false, rec.Kind);
					}
				}
			}
			add_meshes(_Records.size());
			if (part == 0 && (pass > 0 || (!_AtlasOverflow && !_TcOverflow))) {
				GpuSprite_Consolidate_World_Batches(_WorldItems, tactw, tacth, _Indices, _Batches, _ConsolidateScratch);
				_WorldItems.clear();
			}
		}
		_CollectWorldItems = false;
		if ((!_AtlasOverflow && !_TcOverflow) || pass == PASSES - 1) {
			break;
		}
		Make_Room(pass, pass == PASSES - 2);
	}
	if (!capture && _Mode == 1 && GpuTerrain_World_View_Active()) {
		Place_Ahead();
	}
	{
		FrameProf::Scope prof_send(FrameProf::S_Hd_Send);
		_PlacedRow.Send(_Atlas, _MatPage);
		_PlacedTcRow.Send(_TcAtlas, _TcAux);
	}
	if (!capture && _Mode == 1) {
		for (size_t q = 0; q + 3 < _SelectVerts.size(); q += 4) {
			uint32_t const base = uint32_t(_Vertices.size());
			_Vertices.insert(_Vertices.end(), _SelectVerts.begin() + std::ptrdiff_t(q), _SelectVerts.begin() + std::ptrdiff_t(q + 4));
			uint32_t const quad[6] = { base, base + 1, base + 2, base, base + 2, base + 3 };
			_SelectIndices.insert(_SelectIndices.end(), quad, quad + 6);
		}
	}
	/*
	 * Stealth: the tagged silhouettes go to the scene pass, at their places in the atlas as this
	 * bake left it (a compared frame has none: nothing is tagged while the CPU draws everything).
	 */
	if (!capture) {
		for (CloakPrim const & p : _CloakPrims) {
			GpuPost_Fx_Scene_Cloak(p.X0, p.Y0, p.X1, p.Y1, p.OX, p.OY, p.AX, p.AY, p.W, p.H, p.Params[0], p.Params[1], p.Params[2], p.Params[3]);
		}
		// Buildings: one silhouette each, every drawn image of it together.
		for (CloakGroup const & g : _CloakGroups) {
			if (!g.Members.empty()) {
				GpuPost_Fx_Scene_Cloak_Group(g.Members.data(), int(g.Members.size()), g.Params[0], g.Params[1], g.Params[2], g.Params[3]);
			}
		}
	}
	_CloakPrims.clear();
	_CloakGroups.clear();
	_OpenCloakGroup = -1;
	/*
	 * Unit shadows from lights: the outlines go to the light pass at their places in the atlas as
	 * this bake left it, and the light pass bins them with the ellipses tactical.cpp gave it
	 * during the frame (a compared frame has no lights, so none).
	 */
	if (!capture) {
		for (GpuLightCaster const & c : _CastPrims) {
			GpuLight_Add_Caster(c);
		}
	}
	_CastPrims.clear();
	GpuLight_Finish_Casters();

	_Uploads.Frames++;
	_Uploads.Records += uint64_t(_Records.size());
	_Uploads.Drawn += uint64_t(_Stats.Drawn);
	for (int m = 0; m < 8; ++m) {
		_Uploads.MatDrawn[m] += uint64_t(_Stats.MatDrawn[m]);
	}
	_Uploads.CastSoft += uint64_t(_Stats.CastSoft);
	_Uploads.LostNoTable += uint32_t(_Stats.NoTable);
	_Uploads.LostNoAtlas += uint32_t(_Stats.NoAtlas);
	_Uploads.LostOverflow += uint32_t(_Stats.Overflow);
	_Uploads.SlotsPeak = std::max(_Uploads.SlotsPeak, _FrameSlotsUsed);
	if (_Uploads.Frames >= 256) {
		// With the world view on, one line per 256 drawn frames: what the persistent caches save.
		if (GpuTerrain_World_View_Active()) {
			uint32_t const n = _Uploads.Frames;
			int mat_decoded = 0, mat_matched = 0, mat_mismatched = 0;
			size_t mat_resident = 0;
			GpuMaterial_Stats(nullptr, nullptr, &mat_decoded, &mat_resident, &mat_matched, &mat_mismatched);
			DebugString("[GPUSPRITE_STATS] colour=%s tc32_drawn=%d tc_fallback=%u tc32_frames=%u; frames=%u records=%u drawn=%u per frame; over the window: atlas_uploads=%u atlas_kb=%u lut_uploads=%u atlas_resets=%u hashed_kb_per_frame=%u; atlas_fill=%d%% images=%u memo=%u; maps per frame (records drawn with maps by class, then without): structure=%u infantry=%u object=%u unit=%u smudge=%u without=%u; material_view_frames=%u decal_frames=%u; maps_decoded=%d maps_resident_kb=%u art_matched=%d art_mismatched=%d; hd_page=%d hd_fill=%d%% hd_in_use=%d%% rows_given_up=%u sign_defer=%llu\n",
				(_Mode == 1) ? "true32" : "parity565",
				_TcDrawn,
				_TrueColourFallback,
				uint32_t(_TcCache.size()),
				n,
				uint32_t(_Uploads.Records / n),
				uint32_t(_Uploads.Drawn / n),
				_Uploads.AtlasUploads,
				uint32_t(_Uploads.AtlasBytes / 1024u),
				_Uploads.LutUploads,
				_Uploads.AtlasResets,
				uint32_t(_Uploads.HashedBytes / 1024u / n),
				_AtlasPage.Percent_Full(),
				uint32_t(_ContentCache.size()),
				uint32_t(_FrameMemo.size()),
				uint32_t(_Uploads.MatDrawn[GpuMaterialLook::MAT_STRUCTURE] / n),
				uint32_t(_Uploads.MatDrawn[GpuMaterialLook::MAT_INFANTRY] / n),
				uint32_t(_Uploads.MatDrawn[GpuMaterialLook::MAT_OBJECT] / n),
				uint32_t(_Uploads.MatDrawn[GpuMaterialLook::MAT_UNIT] / n),
				uint32_t(_Uploads.MatDrawn[GpuMaterialLook::MAT_SMUDGE] / n),
				uint32_t((_Uploads.MatDrawn[0] + _Uploads.MatDrawn[GpuMaterialLook::MAT_GROUND] + _Uploads.MatDrawn[GpuMaterialLook::MAT_VEHICLE]) / n),
				_Uploads.MatViewFrames,
				_Uploads.MatDecalFrames,
				mat_decoded,
				uint32_t(mat_resident / 1024u),
				mat_matched,
				mat_mismatched,
				_TcPageSize,
				_TcPage.Percent_Full(),
				int(_TcPage.Drawn_Since(_EmitSerial, ShelfPage::IN_USE) * 100u / std::max<size_t>(_TcPage.Texels(), 1u)),
				_AtlasPage.Given_Up() + _TcPage.Given_Up(),
				(unsigned long long)_SignDeferDraws);
			DebugString("[TC32_CACHE] %s\n", tc32::TcSprite::StatsLine().c_str());
			// A total, not a mean per frame: a few structures in view for part of the window would round to nothing.
			DebugString("[GPUSPRITE_SHADOW] frames=%u soft painted shadows drawn=%u over the window (armed %s)\n", n, uint32_t(_Uploads.CastSoft), _CastShadows ? "yes" : "no");
			// Records the CPU left to the GPU that the GPU could not draw, and record lifetime events (2026-11-15).
			DebugString("[GPUSPRITE_LOSS] frames=%u lost: no_table=%u no_atlas=%u overflow=%u; table_borrowed=%u (other art %u) slots_peak=%d/%d; deferred_presents=%u mid_frame_presents=%u deferred_deletes=%u; table_slots=%d grown=%u\n",
				n,
				_Uploads.LostNoTable,
				_Uploads.LostNoAtlas,
				_Uploads.LostOverflow,
				_Uploads.TableBorrowed,
				_Uploads.TableForeign,
				_Uploads.SlotsPeak,
				LUT_SLOTS,
				_Uploads.DeferredPresents,
				_Uploads.MidFramePresents,
				_Uploads.DeferredDeletes,
				Lut_Slots_Held(_LutSlotRows[_Mode]),
				_Uploads.LutGrown);
		}
		_PageBytesBefore += _Uploads.AtlasBytes;
		_Uploads = UploadStats();
		_TrueColourFallback = 0;
		Voxel_Tc_Log();
		GpuVoxel_Log();
	}
	// A present without a new frame (a menu over the game) must not redraw these. The copied
	// voxel pixels can be megabytes in a 32-bit process, so they are handed back now, unless
	// the world view records again next frame (then the capacity is kept; Begin_Frame releases
	// it once the view is off).
	if (GpuTerrain_World_View_Active()) {
		_Records.clear();
		_Pixels.clear();
	} else {
		std::vector<SpriteRecord>().swap(_Records);
		std::vector<uint8_t>().swap(_Pixels);
	}

	_Baked = true;
	_BakedCapture = capture;
	_BakedNewFrame = new_frame;
	_BakedUiBatchStart = ui_batch_start;
	_BakedW = tactw;
	_BakedH = tacth;
	_BakedWorldSs = _BakeWorldSs;

	// Nothing reads the records any more: the drawers that waited for them can go.
	Run_Deferred_Deletes();
}


void GpuSprite_Submit(uint16_t view_objects, uint16_t view_readback, uint16_t fb_world, uint16_t tex_world_color, uint16_t tex_light, uint16_t, int tactw, int tacth, float const * proj, int world_ss)
{
	FrameProf::Scope prof(FrameProf::S_Sprite_Sub);
	GpuMesh_Evict_Idle();
	ZoomDetail_Set_Source(nullptr);
	int const ss = std::max(world_ss, 1);
	uint16_t const rt_w = uint16_t(tactw * ss);
	uint16_t const rt_h = uint16_t(tacth * ss);
	GpuCfx_Set_Air_Depth(bgfx::kInvalidHandle, 0, 0);		// Until this frame's is drawn.
	if (!_Available || !GpuSprite_Active || tactw <= 0 || tacth <= 0 || proj == nullptr) {
		_Records.clear();
		_Pixels.clear();
		_Baked = false;
		_Recording = false;
		Run_Deferred_Deletes();
		_UiTargetValid = false;
		_MirrorTargetValid = false;
		if (_CompareState == CompareState::Captured) {
			_CompareState = CompareState::Idle;
		}
		return;
	}
	_SelectValid = false;
	int const idle_limit = g_bgfxHooks.Target_Heaps.load(std::memory_order_relaxed) ? 4 : AIR_TARGET_KEPT;
	if (bgfx::isValid(_SelectTarget) && ++_SelectTargetIdle > idle_limit) {
		for (uint8_t i = 0; i < 2; ++i) {
			bgfx::TextureHandle const tex = bgfx::getTexture(_SelectTarget, i);
			if (bgfx::isValid(tex)) {
				g_bgfxHooks.Pre_Free_Texture(tex.idx);
			}
		}
		bgfx::destroy(_SelectTarget);
		_SelectTarget = BGFX_INVALID_HANDLE;
	}
	// Set again only when this frame's copies are drawn, so the reflection pass never reads an older frame's.
	_MirrorTargetValid = false;
	if (bgfx::isValid(_AirTarget) && ++_AirTargetIdle > idle_limit) {
		bgfx::TextureHandle const tex = bgfx::getTexture(_AirTarget);
		if (bgfx::isValid(tex)) {
			g_bgfxHooks.Pre_Free_Texture(tex.idx);
		}
		bgfx::destroy(_AirTarget);
		_AirTarget = BGFX_INVALID_HANDLE;
	}

	/*
	 * The frame is normally baked when its recording ends (GpuSprite_End_Recording), before the
	 * game logic runs again; a present that arrives later (held back for pacing, then run from
	 * the message pump) draws those baked buffers and never touches the records' pointers.
	 */
	if (_Baked && _BakedW == tactw && _BakedH == tacth && _BakedWorldSs == ss) {
		if (!_Recording && _RenderEnded) {
			_Uploads.DeferredPresents++;
		}
	} else {
		Bake_Records(tactw, tacth, ss);
	}
	_Baked = false;
	bool const capture = _BakedCapture;
	bool const new_frame = _BakedNewFrame;
	int const ui_batch_start = _BakedUiBatchStart;
	bool ui_started = false;
	bool const keep_scratch = GpuTerrain_World_View_Active();

	// With full-detail sprites in a magnified view the world target has their mask as a second colour target.
	bgfx::FrameBufferHandle world = { fb_world };
	bool const detail_mask = ZoomDetail_World_Target(tex_world_color, GpuTerrain_World_Depth_Index(), tactw, tacth, &world.idx);
	bgfx::setViewFrameBuffer(view_objects, world);
	bgfx::setViewRect(view_objects, 0, 0, rt_w, rt_h);
	bgfx::setViewClear(view_objects, BGFX_CLEAR_NONE);
	bgfx::setViewTransform(view_objects, nullptr, proj);
	bgfx::setViewMode(view_objects, bgfx::ViewMode::Sequential);

	/*
	 * GPU voxels (gpuvoxel.h): the compute passes that make this frame's voxel images on the
	 * voxel page. Compute work of a view runs before its draws (bgfx sort key). The fliers' depth
	 * reads them first when there is something to be covered by it.
	 */
	bool const air_view = _Mode == 1 && !capture && (GpuCfx_Wants_Air() || GpuPost_Fx_Scene_Wants_Air()) && Open_Air_View(rt_w, rt_h, proj);
	GpuVoxel_Submit(air_view ? _AirView : view_objects);

	// Slice 2: ground lights (Glow_Draw on the CPU) under every sprite, as the CPU draws them.
	if (!capture) {
		GpuPost_Submit_Ground_Glows(view_objects, tactw, tacth);
	}
	if (detail_mask) {
		ZoomDetail_Clear_Mask(view_objects, tactw, tacth);
	}

	// A view with nothing but 3D machines on open ground has no sprite, and they are submitted with the sprites: a triangle without area, which no batch names, fills the buffers.
	if (_Indices.empty() && _Mode == 1 && !capture && GpuMesh_Has_Draws()) {
		_Vertices.resize(std::max(_Vertices.size(), size_t(1)));
		_Indices.assign(3, 0u);
	}

	if (!_Batches.empty() && !_Indices.empty()) {	// A lone interface separator has nothing to draw.
		uint32_t const num_v = uint32_t(_Vertices.size());
		uint32_t const num_main = uint32_t(_Indices.size());
		uint32_t const num_mirror = uint32_t(_MirrorIndices.size());	// The mirror copies' quads follow the batches' in the index buffer.
		uint32_t const num_translucent = (_Mode == 1 && !capture) ? uint32_t(_TranslucentIndices.size()) : 0u;
		uint32_t const num_air = air_view ? uint32_t(_AirIndices.size()) : 0u;
		uint32_t const num_select = (_Mode == 1 && !capture) ? uint32_t(_SelectIndices.size()) : 0u;
		uint32_t const start_select = num_main + num_mirror + num_translucent;
		uint32_t const num_i = start_select + num_select + num_air;
		if (TransientBuf::Avail_Vertices(num_v, _Layout) >= num_v && TransientBuf::Avail_Indices32(num_i) >= num_i) {
			bgfx::TransientVertexBuffer tvb;
			bgfx::TransientIndexBuffer tib;
			bgfx::allocTransientVertexBuffer(&tvb, num_v, _Layout);
			bgfx::allocTransientIndexBuffer(&tib, num_i, true);
			std::memcpy(tvb.data, _Vertices.data(), num_v * sizeof(SpriteVertex));
			std::memcpy(tib.data, _Indices.data(), num_main * sizeof(uint32_t));
			if (num_mirror > 0) {
				std::memcpy(tib.data + size_t(num_main) * sizeof(uint32_t), _MirrorIndices.data(), num_mirror * sizeof(uint32_t));
			}
			if (num_translucent > 0) {
				std::memcpy(tib.data + size_t(num_main + num_mirror) * sizeof(uint32_t), _TranslucentIndices.data(), num_translucent * sizeof(uint32_t));
			}
			if (num_select > 0) {
				std::memcpy(tib.data + size_t(start_select) * sizeof(uint32_t), _SelectIndices.data(), num_select * sizeof(uint32_t));
			}
			if (num_air > 0) {
				std::memcpy(tib.data + size_t(num_i - num_air) * sizeof(uint32_t), _AirIndices.data(), num_air * sizeof(uint32_t));
			}

			uint16_t const data_rows = uint16_t(_DataStaging.size() / (size_t(DATA_W) * 4u));
			if (data_rows > 0) {
				bgfx::updateTexture2D(_Data, 0, 0, 0, 0, uint16_t(DATA_W), data_rows, bgfx::copy(_DataStaging.data(), uint32_t(_DataStaging.size() * sizeof(float))));
			}

			// sprite_params.w = colour mode (1 true colour). u_spriteTc: x = 1 / TC32 page size, y = 1 / TC32 light table height.
			float const sprite_params[4] = { 1.0f / float(tactw), 1.0f / float(tacth), bgfx::getCaps()->originBottomLeft ? 1.0f : 0.0f, (_Mode == 1) ? 1.0f : 0.0f };
			float const lut_params[4] = { 1.0f / float(Lut_Table_Height(std::max(_LutSlotRows[_Mode], 1))), float(LUT_BANDS), 1.0f / float(256 * BAND_TABLES), 1.0f / float(ATLAS_SIZE) };
			float const data_params[4] = { float(DATA_TEXELS), float(DATA_W), 1.0f / float(DATA_W), 1.0f / float(DATA_H) };
			// z: 1 / true-colour voxel page size; w: 1 when the light pass lights this frame (TC32 emissive holds its brightness).
			float const tc_params[4] = { 1.0f / float(_TcPageSize), 1.0f / float(TC_LIGHT_ROWS), 1.0f / float(VOXTC_PAGE), (_LightFrame && _Mode == 1 && !capture) ? 1.0f : 0.0f };
			// Direction-aware light on voxel images (gpulight.h GpuLightLook DIR_*): wrap, floor, peak, strength.
			float const dir_params[4] = { GpuLightLook::DIR_WRAP, GpuLightLook::DIR_FLOOR, GpuLightLook::DIR_PEAK, GpuLightLook::DIR_STRENGTH };
			/*
			 * Weather on surfaces (gputerrain.h GpuSurfaceLook, docs/gpu_weather_surfaces.md section 3).
			 * [1].w = 0 (no weathered record in this frame, parity, or a compared frame) leaves every
			 * sprite as before.
			 *   [0] wetness, snow dusting, dust film, falling rain (0..1)
			 *   [1] clock (game frames), world up in the voxel view's screen frame (y, z), light level (0 off)
			 *   [2] wet darken, wet saturate, wet sheen, rain shimmer
			 *   [3] snow cover, normal-up start, normal-up full, snow grain
			 *   [4] dust cover, dust on sides, house colour keep, screen-row share
			 *   [5] screen-row start, screen-row full, painted shadow darkness, its added length per image width
			 *   [6] snow colour, painted shadow direction x   [7] dust colour, its direction y
			 *   [8] ion storm charge on (0 off), arc brightness, clock (game seconds), metal share without a texel
			 *   [9] ion storm charge colour (ion.h StormPaletteType Sheen), unused
			 *   [10] the day of the theatre (daylift.h)
			 *   [11] ion edge flicker brightness, unused
			 */
			float wx_up_y = 0.866f, wx_up_z = 0.5f;		// cos and sin of the view's elevation.
			VoxelTc::View_Up(wx_up_y, wx_up_z);
			bool const wx_on = _WxBakedAny && _Mode == 1 && !capture;
			bool const shadow_on = _Mode == 1 && !capture;
			float day[4];
			TheaterDayLift.Row((Viewdiag_Effects_Off() & VIEWDIAG_OFF_DAY_LIFT) != 0 ? 0.0f : 1.0f - static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, day);
			float const wx_params[48] = {
				_WxBaked[0], _WxBaked[2], _WxBaked[3], _WxBaked[1],
				_WxBaked[5], wx_up_y, wx_up_z, wx_on ? _WxBaked[4] : 0.0f,
				GpuSurfaceLook::WET_DARKEN, GpuSurfaceLook::WET_SATURATE, GpuSurfaceLook::WET_SHEEN, GpuSurfaceLook::RAIN_SHIMMER,
				GpuSurfaceLook::SNOW_COVER, GpuSurfaceLook::SNOW_UP_LO, GpuSurfaceLook::SNOW_UP_HI, GpuSurfaceLook::SNOW_GRAIN,
				GpuSurfaceLook::DUST_COVER, GpuSurfaceLook::DUST_SIDE, GpuSurfaceLook::HOUSE_KEEP, GpuSurfaceLook::ROW_SHARE,
				GpuSurfaceLook::ROW_LO, GpuSurfaceLook::ROW_HI, shadow_on ? _ShadowDark : 0.5f, shadow_on ? _ShadowReach : 0.0f,
				GpuSurfaceLook::SNOW_R * _WxTintBaked[0], GpuSurfaceLook::SNOW_G * _WxTintBaked[1], GpuSurfaceLook::SNOW_B * _WxTintBaked[2], PAINTED_SHADOW_DIR_X,
				GpuSurfaceLook::DUST_R * _WxTintBaked[0], GpuSurfaceLook::DUST_G * _WxTintBaked[1], GpuSurfaceLook::DUST_B * _WxTintBaked[2], PAINTED_SHADOW_DIR_Y,
				wx_on ? _IonBaked[0] : 0.0f, wx_on ? _IonBaked[1] : 0.0f, _IonBaked[2], GpuSurfaceLook::ION_BASE_METAL,
				_IonSheenBaked[0], _IonSheenBaked[1], _IonSheenBaked[2], shadow_on ? _ShadowSnowDay : 0.0f,
				day[0], day[1], day[2], day[3],
				wx_on ? _IonBaked[3] : 0.0f, 0.0f, 0.0f, 0.0f
			};
			// The interface layer keeps the stock darkening whatever the hour.
			float wx_ui[48];
			std::memcpy(wx_ui, wx_params, sizeof(wx_ui));
			wx_ui[5 * 4 + 2] = 0.5f;
			wx_ui[5 * 4 + 3] = 0.0f;
			wx_ui[9 * 4 + 3] = 0.0f;
			bgfx::TextureHandle const light = { tex_light };
			uint32_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
			// In parity the TC32 samplers are never read; any valid texture keeps the bindings complete.
			bgfx::TextureHandle const tc_atlas = (_Mode == 1) ? _TcAtlas : _Atlas;
			bgfx::TextureHandle const tc_aux = (_Mode == 1) ? _TcAux : _Atlas;
			bgfx::TextureHandle const tc_light = (_Mode == 1) ? _TcLightTex : _Data;
			bgfx::TextureHandle const vox_tc = (_Mode == 1 && bgfx::isValid(_VoxTcPage)) ? _VoxTcPage : _Atlas;
			// GPU voxels' per-pixel depth page; read only by records that carry p2.z = 2.
			uint16_t vox_depth_idx = 0;
			bgfx::TextureHandle vox_depth = _Atlas;
			if (_Mode == 1 && GpuVoxel_Depth_Page(&vox_depth_idx, nullptr)) {
				vox_depth.idx = vox_depth_idx;
			}
			// Smooth vehicles' page: read only by records with p0.w < 0 (u_spriteVoxHi: scale, 1 / width, 1 / height).
			bgfx::TextureHandle vox_hi = _Atlas;
			float vox_hi_params[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
			{
				uint16_t hi_idx = 0;
				int hi_w = 0;
				int hi_h = 0;
				int hi_scale = 0;
				if (_Mode == 1 && GpuVoxel_Hi_Page(&hi_idx, &hi_w, &hi_h, &hi_scale) && hi_w > 0 && hi_h > 0) {
					vox_hi.idx = hi_idx;
					vox_hi_params[0] = float(hi_scale);
					vox_hi_params[1] = 1.0f / float(hi_w);
					vox_hi_params[2] = 1.0f / float(hi_h);
				}
			}
			// The depth draw of a per-pixel depth batch: w = 1 has the shader write the voxels' own keys.
			float const vox_own[4] = { vox_hi_params[0], vox_hi_params[1], vox_hi_params[2], 1.0f };

			/*
			 * One blend for every kind: the shader returns the source term already floored the
			 * way the 565 blitters floor it, and its alpha picks the destination factor (0 for
			 * opaque, 127/255 for 50% and darken, 63/255 for 25, 191/255 for 75). In true colour
			 * the source term is not floored and the factors are the exact 1/2, 1/4 and 3/4.
			 */
			ui_started = _UiViewSet && ui_batch_start >= 0 && Ensure_Ui_Target(tactw, tacth);
			if (ui_started) {
				Begin_Ui_View(tactw, tacth, proj, ss == 1 && _BakedMeshReveal);
			}
			/*
			 * Show hidden objects (docs/gpu_hidden_objects.md): the reveal and interface views read
			 * world depth after the object view has finished writing it. Every
			 * other batch gets the atlas in that slot (never read), so the depth is never bound
			 * while it is the object view's depth target.
			 */
			uint16_t const world_depth_idx = GpuTerrain_World_Depth_Index();
			bool const overlay_depth = ui_started && bgfx::isValid(_WorldDepthSampler) && GpuTerrain_World_Depth_Sampleable();
			float const hidden_params[12] = {
				GpuHiddenLook::FILL, GpuHiddenLook::OUTLINE, GpuHiddenLook::HALO, GpuHiddenLook::BRIGHT,
				GpuHiddenLook::DEPTH_MARGIN, GpuHiddenLook::DEPTH_RAMP, GpuHiddenLook::RING, GpuHiddenLook::RIPPLE,
				GpuHiddenLook::MARK_FILL, GpuHiddenLook::DASHES, GpuHiddenLook::RING_PX, GpuGhostLook::FILL
			};
			float const mat_off[4] = { 0.0f, 0.0f, 0.0f, 0.0f };	// u_spriteMat: the colour pass.
			/*
			 * Material view this frame (below): with packs for structures and objects, or for the
			 * vehicles lit per pixel. Those batches leave the per-object gain off and mark their
			 * pixels VOX_MARK only when it runs; otherwise they draw exactly as any opaque record.
			 */
			bool const mesh_any = _Mode == 1 && !capture && GpuMesh_Has_Draws();
			bool vox_lit_any = mesh_any;
			for (SpriteBatch const & batch : _Batches) {
				vox_lit_any = vox_lit_any || (batch.VoxLit && batch.IndexCount > 0);
			}
			uint16_t mat_fb_idx = bgfx::kInvalidHandle;
			bool const mat_view = _MatViewSet && (bgfx::isValid(_MatPage) || vox_lit_any) && bgfx::isValid(_SpriteMat) && _Mode == 1 && _LightFrame && !capture
				&& GpuTerrain_Get_Material_Fb(&mat_fb_idx);
			float const mat_colour[4] = { 0.0f, 0.0f, 0.0f, mat_view ? float(GpuLightLook::VOX_MARK) / 255.0f : 0.0f };	// u_spriteMat: colour pass (w = VOX_MARK when material pass runs).
			// Why the material view did not run, logged when it changes (a menu or a compare frame is not a reason worth a line).
			int gate = 0;
			if (!mat_view) {
				gate = !_MatViewSet ? 1 : (!(bgfx::isValid(_MatPage) || vox_lit_any) ? 2 : (!bgfx::isValid(_SpriteMat) ? 3 : (_Mode != 1 ? 4 : ((!_LightFrame || capture) ? 5 : 7))));
			}
			if (gate != 5 && gate != _MatGateReason && _MatGateLogged < 8) {
				static char const * const why[8] = { "running: maps are on for this frame", "no material view was set up", "no material page (no packs found) and no vehicles lit per pixel",
					"no u_spriteMat uniform", "parity (Classic) colour mode", "", "", "the material framebuffer could not be made" };
				DebugString("[GPUMATERIAL] material view %s\n", why[gate]);
				_MatGateReason = gate;
				++_MatGateLogged;
			}
			// SHP units and infantry: their baked normals shade the per-object light in this pass (fs_gpusprite.sc, u_spriteUnit).
			bool const unit_on = bgfx::isValid(_MatPage) && bgfx::isValid(_SpriteUnit) && _Mode == 1 && _LightFrame && !capture;
			// [2].z the building glow strength (0 off) and [2].w the scene darkness; [3] its local darkness range and lift; [4], [5] lit window panes.
			bool const glow_on = unit_on && _EmOn;
			float bright_tint[3] = { 1.0f, 1.0f, 1.0f };
			float pane_light[3];
			IonStormClass::Render_Bright_Tint(bright_tint);
			GpuWindowLook::Pane_Light(bright_tint, pane_light);
			float const unit_params[24] = {
				GpuMaterialLook::INFANTRY[0] * GpuMaterialLook::N_GAIN * Dev_Look(DEVLOOK_RELIEF), GpuMaterialLook::INFANTRY[1], GpuMaterialLook::N_FLOOR, GpuMaterialLook::N_PEAK,
				GpuMaterialLook::UNIT[0] * GpuMaterialLook::N_GAIN * Dev_Look(DEVLOOK_RELIEF), GpuMaterialLook::UNIT[1], GpuMaterialLook::N_FLOOR, GpuMaterialLook::N_PEAK,
				GpuMaterialLook::WRAP, unit_on ? 1.0f : 0.0f, glow_on ? std::min(GpuMaterialLook::STRUCTURE[3] * Dev_Look(DEVLOOK_BLOOM), 1.0f) : 0.0f, glow_on ? _EmDark : 0.0f,
				GpuMaterialLook::EM_LOCAL_LO, GpuMaterialLook::EM_LOCAL_FULL, GpuMaterialLook::EM_LIFT, GpuMaterialLook::EM_LAMP_DAY,
				pane_light[0], pane_light[1], pane_light[2], GpuWindowLook::FAINT,
				GpuWindowLook::BARS, GpuWindowLook::GLASS, GpuWindowLook::LAMP[0], GpuWindowLook::LAMP[1]
			};
			bgfx::TextureHandle const depth_atlas = GpuDepth_Atlas_Texture();
			bgfx::TextureHandle const sprite_depth = bgfx::isValid(depth_atlas) ? depth_atlas : _DepthDummy;
			bool const depth_on = bgfx::isValid(depth_atlas) && _Mode == 1 && _LightFrame && !capture;
			// Sun shading (fs_gpusprite.sc u_spriteSun): baked texels need the page (unit_on); depth relief needs GpuDepth (depth_on); voxels only a light frame in true colour.
			bool const sun_vox = _SunOn && _Mode == 1 && _LightFrame && !capture;
			bool const sun_maps = sun_vox && (unit_on || depth_on);
			float const sun_params[36] = {
				_Sun.View[0], _Sun.View[1], _Sun.View[2], sun_maps ? _Sun.Strength : 0.0f,
				_Sun.Ground[0], _Sun.Ground[1], _Sun.Ground[2], sun_vox ? _Sun.VoxelKeep : 1.0f,
				_Sun.Rgb[0], _Sun.Rgb[1], _Sun.Rgb[2], GpuMaterialLook::SUN_WRAP,
				GpuMaterialLook::SUN_TILT, GpuMaterialLook::SUN_BIAS, GpuMaterialLook::SUN_AO_REF, GpuMaterialLook::SUN_RIM_KEEP,
				GpuMaterialLook::SUN_RATIO_MIN, GpuMaterialLook::SUN_RATIO_MAX, GpuMaterialLook::SUN_AO_NZ_LO, GpuMaterialLook::SUN_AO_NZ_HI,
				GpuMaterialLook::SUN_NORMAL[0], GpuMaterialLook::SUN_NORMAL[1], GpuMaterialLook::SUN_NORMAL[2], GpuMaterialLook::SUN_NORMAL[3],
				GpuMaterialLook::SUN_AO[0], GpuMaterialLook::SUN_AO[1], GpuMaterialLook::SUN_AO[2], GpuMaterialLook::SUN_AO[3],
				GpuMaterialLook::SUN_SMUDGE[0], GpuMaterialLook::SUN_SMUDGE[1], GpuMaterialLook::SUN_RIM_NZ_LO, GpuMaterialLook::SUN_RIM_NZ_HI,
				GpuMaterialLook::SUN_VOXEL_REF, sun_vox ? 1.0f : 0.0f, sun_maps ? _Sun.Rim : 0.0f, GpuMaterialLook::SUN_NIGHT_RIM_POW
			};
			float sun_off[36] = {};
			sun_off[2] = 1.0f;
			sun_off[7] = 1.0f;
			static constexpr uint8_t kKeepStreamBind = BGFX_DISCARD_STATE | BGFX_DISCARD_INDEX_BUFFER;
			float const mat_on[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
			float const mat_decal[4] = { 1.0f, 1.0f, 0.0f, 0.0f };		// Decal sub-pass: only smudge texels.
			float const mat_anim[4] = { 1.0f, 2.0f, 0.0f, 0.0f };		// Building animation sub-pass: structure texels as MAT_BLD_ANIM.
			float const mat_deck[4] = { 1.0f, 3.0f, 0.0f, 0.0f };		// Bridge decks: the raised-ground texel.
			float const mat_clear[4] = { 1.0f, 4.0f, 0.0f, 0.0f };		// Plants without depth: nothing.
			GpuSpriteSubmitTracker submit_tracker;
			int slot11_mode = -1;	// -1 unbound, 0 GpuDepth R8 atlas / _DepthDummy, 1 GPU voxel depth page.
			auto bind_draw = [&](bool in_ui, bool overlay, bool depth_pass, bool mat_tex_page, int mat_mode, bool use_vox_depth, uint32_t start_idx, uint32_t idx_count) {
				GpuSpriteSubmitDelta const d = GpuSprite_Step_Submit_State(submit_tracker, in_ui, overlay, depth_pass, mat_tex_page, mat_mode);
				if (d.BindAll) {
					bgfx::setUniform(_SpriteParams, sprite_params);
					bgfx::setUniform(_SpriteLut, lut_params);
					bgfx::setUniform(_SpriteData, data_params);
					bgfx::setUniform(_SpriteTc, tc_params);
					bgfx::setUniform(_SpriteDir, dir_params);
					if (bgfx::isValid(_SpriteHidden)) {
						bgfx::setUniform(_SpriteHidden, hidden_params, 3);
					}
					if (bgfx::isValid(_SpriteFx)) {
						bgfx::setUniform(_SpriteFx, _FxBaked, GPU_FX_FRAME_FLOATS / 4);	// Sprite effects: read only by tagged records.
					}
					if (bgfx::isValid(_SpriteUnit)) {
						bgfx::setUniform(_SpriteUnit, unit_params, 6);
					}
					// Indices are absolute, so the whole vertex buffer is bound once and only the index range moves.
					bgfx::setVertexBuffer(0, &tvb);
					bgfx::setTexture(0, _AtlasSampler, _Atlas, point);
					bgfx::setTexture(1, _LightSampler, light, point);
					bgfx::setTexture(2, _BandSampler, _Band[_Mode], point);
					bgfx::setTexture(3, _LutSampler, _Lut[_Mode], point);
					bgfx::setTexture(4, _DataSampler, _Data, point);
					bgfx::setTexture(5, _TcAtlasSampler, tc_atlas, point);
					bgfx::setTexture(6, _TcAuxSampler, tc_aux, point);
					bgfx::setTexture(7, _TcLightSampler, tc_light, point);
					bgfx::setTexture(8, _VoxTcSampler, vox_tc, point);
					if (bgfx::isValid(_VoxHiSampler)) {
						bgfx::setTexture(12, _VoxHiSampler, vox_hi, point);
					}
					if (bgfx::isValid(_RoofLightSampler) && bgfx::isValid(_RoofHeightSampler) && bgfx::isValid(_RoofAoSampler)) {
						// Tunnel roofs: read only by roof records, and only while u_spriteRoof[0].x is on.
						bgfx::TextureHandle const roof_light = { _RoofTex[0] };
						bgfx::TextureHandle const roof_height = { _RoofTex[1] };
						bgfx::TextureHandle const roof_ao = { _RoofTex[2] };
						bool const roof_on = _RoofFieldsOn && bgfx::isValid(roof_light) && bgfx::isValid(roof_height);
						bgfx::setTexture(13, _RoofLightSampler, roof_on ? roof_light : _Atlas, point);
						bgfx::setTexture(14, _RoofHeightSampler, roof_on ? roof_height : _Atlas, point);
						bgfx::setTexture(15, _RoofAoSampler, (roof_on && bgfx::isValid(roof_ao)) ? roof_ao : _Atlas,
							(roof_on && bgfx::isValid(roof_ao)) ? uint32_t(BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP) : point);
					}
				}
				int const want_slot11 = use_vox_depth ? 1 : 0;
				if ((d.BindAll || slot11_mode != want_slot11) && bgfx::isValid(_VoxDepthSampler)) {
					bgfx::setTexture(11, _VoxDepthSampler, use_vox_depth ? vox_depth : sprite_depth, point);
					slot11_mode = want_slot11;
				}
				if (d.BindWx) {
					bgfx::setUniform(_SpriteWx, in_ui ? wx_ui : wx_params, 12);
				}
				if (d.BindSun && bgfx::isValid(_SpriteSun)) {
					bgfx::setUniform(_SpriteSun, in_ui ? sun_off : sun_params, 9);
				}
				if (d.BindSun && bgfx::isValid(_SpriteRoof) && bgfx::isValid(_SpriteRoofSun) && bgfx::isValid(_SpriteRoofClass) && bgfx::isValid(_SpriteRoofLine)) {
					static float const roof_off[GPU_ROOF_PARAMS * 4] = {};
					bgfx::setUniform(_SpriteRoof, in_ui ? roof_off : _RoofParams, GPU_ROOF_PARAMS);
					GpuField_Bind();
					bgfx::setUniform(_SpriteRoofSun, _RoofSun, TunnelRoof::MAX_SLOTS * 5);
					bgfx::setUniform(_SpriteRoofClass, _RoofClasses, GPU_ROOF_CLASSES);
					bgfx::setUniform(_SpriteRoofLine, _RoofLine, TunnelRoof::MAX_SLOTS * TunnelRoof::BAND_LINE_FLOATS / 4);
				}
				if (d.BindWorldDepth && bgfx::isValid(_WorldDepthSampler)) {
					bgfx::TextureHandle const world_depth = { world_depth_idx };
					// Elsewhere it carries the terrain's ground field, which only tunnel roof records read (u_spriteRoof).
					bgfx::TextureHandle const roof_ground = { _RoofTex[3] };
					bool const ground_on = !overlay && _RoofFieldsOn && bgfx::isValid(roof_ground);
					bgfx::setTexture(9, _WorldDepthSampler, overlay ? world_depth : (ground_on ? roof_ground : _Atlas),
						ground_on ? uint32_t(BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP) : point);
				}
				if (d.BindMatTex && bgfx::isValid(_SpriteMat)) {
					// Read only by infantry and SHP units (u_spriteUnit), and in the material pass.
					bgfx::setTexture(10, _MatSampler, mat_tex_page ? _MatPage : _Atlas, point);
				}
				if (d.BindMatUniform && bgfx::isValid(_SpriteMat)) {
					float const * m = mat_off;
					if (mat_mode == GPU_SPRITE_MAT_COLOUR) {
						m = mat_colour;
					} else if (mat_mode == GPU_SPRITE_MAT_DECAL) {
						m = mat_decal;
					} else if (mat_mode == GPU_SPRITE_MAT_ON) {
						m = mat_on;
					} else if (mat_mode == GPU_SPRITE_MAT_ANIM) {
						m = mat_anim;
					} else if (mat_mode == GPU_SPRITE_MAT_DECK) {
						m = mat_deck;
					} else if (mat_mode == GPU_SPRITE_MAT_CLEAR) {
						m = mat_clear;
					}
					bgfx::setUniform(_SpriteMat, m);
				}
				if (d.BindVoxHi && bgfx::isValid(_VoxHiSampler) && bgfx::isValid(_SpriteVoxHi)) {
					bgfx::setUniform(_SpriteVoxHi, depth_pass ? vox_own : vox_hi_params);
				}
				bgfx::setIndexBuffer(&tib, start_idx, idx_count);
			};
			if (mat_view) {
				_Uploads.MatViewFrames++;
			}
			// Submit views in ViewId execution order (the meshes' pictures -> _AirView -> view_objects -> _MatView -> _MirrorView -> reveal -> _UiView)
			// so render-thread uniform/texture state transitions stay monotonic across views.
			assert(uint16_t(view_objects) < _MatView && _MatView < _MirrorView && _MirrorView < _UiView);
			assert(!_AirViewSet || _AirView < uint16_t(view_objects));
			if (mesh_any) {
				// Snapshot terrain-only depth right after VIEW_WORLD before VIEW_OBJECTS draws units/buildings/bridges.
				GpuMesh_Submit_Terrain_Depth(tactw, tacth, ss);
				// Directional shadow map runs first so tiles, world, material, and zoom passes can sample it.
				GpuMesh_Submit_Shadow(tactw, tacth);
				// Before the fliers' depth as well: a picture that finds no room is drawn as a body again.
				GpuMesh_Submit_Tiles(tactw, tacth, ss);
				submit_tracker = GpuSpriteSubmitTracker();
			}
			if (air_view) {
				if (num_air > 0) {
					bgfx::setState(BGFX_STATE_DEPTH_TEST_LESS | BGFX_STATE_WRITE_Z);
					bind_draw(false, false, true, unit_on, GPU_SPRITE_MAT_OFF, true, num_i - num_air, num_air);
					bgfx::submit(_AirView, _Program, 0, kKeepStreamBind);
				}
				if (mesh_any) {
					GpuMesh_Submit_Air(_AirView, tactw, tacth);
					submit_tracker = GpuSpriteSubmitTracker();
				}
				GpuCfx_Set_Air_Depth(bgfx::getTexture(_AirTarget).idx, rt_w, rt_h);
			}
			if (mesh_any) {
				GpuMesh_Submit_Openings(view_objects, tactw, tacth);
				submit_tracker = GpuSpriteSubmitTracker();
			}
			size_t const world_end = (ui_batch_start >= 0) ? size_t(ui_batch_start) : _Batches.size();
			for (size_t bi = 0; bi < world_end; ++bi) {
				SpriteBatch const & batch = _Batches[bi];
				if (batch.Mesh >= 0) {
					if (mesh_any) {
						GpuMesh_Submit_World(view_objects, batch.Mesh, tactw, tacth);
						submit_tracker = GpuSpriteSubmitTracker();	// The mesh's submits dropped every kept binding.
					}
					continue;
				}
				if (batch.IndexCount == 0 || batch.Overlay) {
					continue;
				}
				uint64_t state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);
				if (batch.NoBlend) {
					// Opaque GPU voxels: colour unblended, and p7.a writes VOX_MARK (or 1.0) alpha directly.
					state = BGFX_STATE_WRITE_RGB;
				}
				if (batch.DepthMode != 0) {
					state |= BGFX_STATE_DEPTH_TEST_LESS;
				}
				if (batch.DepthMode == 2) {
					state |= BGFX_STATE_WRITE_Z;
				}
				if (batch.Mark) {
					// Lit per object: its coverage goes to the alpha the light pass reads.
					state |= BGFX_STATE_WRITE_A;
				}
				/*
				 * GPU voxel per-pixel depth (docs/gpu_voxels.md section 10): the depth draw writes the voxels' own
				 * keys and no colour; the colour draw after it tests the stepped key where that is nearer, LEQUAL,
				 * and writes no depth. The world depth ends as the voxels' own keys leave it, and the vehicle shows
				 * wherever its stepped key passes, as every other record's does.
				 */
				if (batch.DepthPass) {
					state = BGFX_STATE_DEPTH_TEST_LESS | BGFX_STATE_WRITE_Z;
				} else if (batch.VoxDepth) {
					state = (state & ~(BGFX_STATE_DEPTH_TEST_MASK | BGFX_STATE_WRITE_Z)) | BGFX_STATE_DEPTH_TEST_LEQUAL;
				}
				uint32_t blend_rgba = 0;
				if (batch.Deck && !batch.Mark && !batch.VoxDepth && !batch.NoBlend) {
					/*
					 * A bridge deck's alpha comes from the blend factor, since the fragment's is its colour's coverage: none when dry, so
					 * a low deck drawn over open water no longer keeps the water's mark and mirrors as water; the wet pavement mark when
					 * wet, so the reflections and the lamps take the deck as the wet road it carries (fs_waterfx.sc, fs_worldlight.sc).
					 * bgfx passes the factor on only when a colour slot names it, so the colour's source factor is the factor's
					 * white (the same as ONE) and its alpha the mark.
					 */
					state = (state & ~BGFX_STATE_BLEND_MASK) | BGFX_STATE_WRITE_A
						| BGFX_STATE_BLEND_FUNC_SEPARATE(BGFX_STATE_BLEND_FACTOR, BGFX_STATE_BLEND_INV_SRC_ALPHA, BGFX_STATE_BLEND_FACTOR, BGFX_STATE_BLEND_INV_SRC_ALPHA);
					blend_rgba = 0xffffff00u | ((GpuTerrain_Pave_Wet() > 0.0f) ? uint32_t(GpuSurfaceLook::PAVE_MARK * 255.0f + 0.5f) : 0u);
					if (batch.Deck == 2) {
						blend_rgba = 0xffffff00u | uint32_t(GpuLightLook::SPAN_MARK);	// A steel truss: no road for the lamps, and no slab for the mirror to search.
					}
				}
				bgfx::setState(state, blend_rgba);
				bind_draw(false, false, batch.DepthPass, unit_on, GPU_SPRITE_MAT_COLOUR, batch.VoxDepth, batch.StartIndex, batch.IndexCount);
				bgfx::submit(bgfx::ViewId(view_objects), _Program, 0, kKeepStreamBind);
			}
			// Flames and translucent living terrain test against the completed world without writing depth.
			if (num_translucent > 0) {
				bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA) | BGFX_STATE_DEPTH_TEST_LESS);
				bind_draw(false, false, false, unit_on, GPU_SPRITE_MAT_COLOUR, false, num_main + num_mirror, num_translucent);
				bgfx::submit(bgfx::ViewId(view_objects), _Program, 0, kKeepStreamBind);
			}

			/*
			 * Material pass (docs/gpu_material_maps.md section 4): the world batches again, in their
			 * own view after the object view, into {G-buffer, world depth} with the depth test EQUAL
			 * and no depth write. The shader writes the baked texel of opaque untagged 8-bit images
			 * of structures and objects and discards everything else; batches lit per pixel write
			 * their vehicles' normal and lift (p7.a > 1.5). Light pass frames in true colour
			 * only; nothing else in this view.
			 */
			if (mat_view) {
				bgfx::FrameBufferHandle const mat_fb = { mat_fb_idx };
				bgfx::setViewFrameBuffer(_MatView, mat_fb);
				bgfx::setViewRect(_MatView, 0, 0, rt_w, rt_h);
				bgfx::setViewClear(_MatView, BGFX_CLEAR_NONE);
				bgfx::setViewTransform(_MatView, nullptr, proj);
				bgfx::setViewMode(_MatView, bgfx::ViewMode::Sequential);
				bool const mat_page_valid = bgfx::isValid(_MatPage);
				/*
				 * Smudges have no depth (drawn untested, before what stands on them), so they go first, untested, and
				 * write normal and id but keep the terrain's depth key in B: the light pass then takes a decal texel only
				 * where the world depth is still the terrain's, and the passes below overwrite what stands over it.
				 */
				bool decal_any = false;
				for (size_t bi = 0; bi < world_end; ++bi) {
					SpriteBatch const & batch = _Batches[bi];
					if (batch.IndexCount != 0 && !batch.Overlay && batch.HasDecal) {
						decal_any = true;
						bgfx::setState(BGFX_STATE_WRITE_R | BGFX_STATE_WRITE_G | BGFX_STATE_WRITE_A);
						bind_draw(false, false, false, mat_page_valid, GPU_SPRITE_MAT_DECAL, false, batch.StartIndex, batch.IndexCount);
						bgfx::submit(_MatView, _Program, 0, kKeepStreamBind);
					}
				}
				if (decal_any) {
					_Uploads.MatDecalFrames++;
				}
				for (size_t bi = 0; bi < world_end; ++bi) {
					SpriteBatch const & batch = _Batches[bi];
					/*
					 * Infantry, units and unlit GPU voxels write nothing here, nor do untested draws (smudges: the equal test has
					 * nothing to match). Bridge decks write the raised-ground texel, so the light pass lights them as the road they carry.
					 */
					/*
					 * A Tiberium tree plays its frames, so it writes no depth and may test none, and the crystals of the field behind
					 * it have left their mark (GpuCrystalLook): taken away in the order drawn, only at night, only with such a field.
					 */
					if (_FieldMarks && _FxBaked[1 * 4 + 2] > 0.0f && batch.IndexCount != 0 && batch.DepthMode >= 0 && batch.DepthMode < 2 && !batch.Overlay
						&& !batch.DepthPass && !batch.VoxDepth && !batch.Mark && !batch.BldAnim) {
						bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | (batch.DepthMode == 1 ? BGFX_STATE_DEPTH_TEST_LESS : 0));
						bind_draw(false, false, false, mat_page_valid, GPU_SPRITE_MAT_CLEAR, false, batch.StartIndex, batch.IndexCount);
						bgfx::submit(_MatView, _Program, 0, kKeepStreamBind);
					}
					int const mat_mode = GpuSprite_Mat_Main_Mode(batch, mat_page_valid);
					if (mat_mode < 0) {
						continue;
					}
					// Vehicles lit per pixel test their stepped keys LEQUAL, as their colour draw did; the depth may hold their own deeper key.
					uint64_t const mat_test = batch.VoxDepth ? BGFX_STATE_DEPTH_TEST_LEQUAL : BGFX_STATE_DEPTH_TEST_EQUAL;
					bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | mat_test);
					bind_draw(false, false, false, mat_page_valid, mat_mode, batch.VoxDepth, batch.StartIndex, batch.IndexCount);
					bgfx::submit(_MatView, _Program, 0, kKeepStreamBind);
				}
				if (mesh_any) {
					GpuMesh_Submit_Material(_MatView, tactw, tacth);
					submit_tracker = GpuSpriteSubmitTracker();
				}
				/*
				 * A building's animations write no depth (SHAPE_ZREAD), so the equal test above never takes their texel: the
				 * radar dish above the radar left the terrain's texel and was lit as the ground behind the building. They go
				 * again, tested LESS as their colour draw was (so only where they are seen), and write their structure texel
				 * with the animation's material code (GpuMaterialLook::MAT_BLD_ANIM), which the light pass places on its building.
				 */
				if (mat_page_valid) {
					for (size_t bi = 0; bi < world_end; ++bi) {
						SpriteBatch const & batch = _Batches[bi];
						if (batch.IndexCount == 0 || batch.Overlay || !batch.BldAnim) {
							continue;
						}
						bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_DEPTH_TEST_LESS);
						bind_draw(false, false, false, true, GPU_SPRITE_MAT_ANIM, false, batch.StartIndex, batch.IndexCount);
						bgfx::submit(_MatView, _Program, 0, kKeepStreamBind);
					}
				}
			}

			/*
			 * Mirror copies (gpusprite.h GpuSprite_Set_Mirror): the units' quads upside down, as the colour pass
			 * draws them, into their own cleared target with neither depth test nor mark. Read by the
			 * reflection pass (fs_waterfx.sc), which cuts them to the reflecting surface. The bridges that are models
			 * stand in it first, with a depth, which the copies are then tested against. With them the target is as
			 * fine as the world's, and it stays so until the zoom changes.
			 */
			_MirrorTargetValid = false;
			_MirrorBridges = false;
			bool const mirror_bridges = mesh_any && GpuMesh_Has_Mirror(tactw, tacth);
			int const mirror_ss = (mirror_bridges || (_MirrorTargetW == tactw * ss && _MirrorTargetH == tacth * ss)) ? ss : 1;
			if ((num_mirror > 0 || mirror_bridges) && _Mode == 1 && !capture && Ensure_Mirror_Target(tactw * mirror_ss, tacth * mirror_ss, mirror_bridges)) {
				_MirrorBridges = mirror_bridges && _MirrorDeep;
				bgfx::setViewFrameBuffer(_MirrorView, _MirrorTarget);
				bgfx::setViewRect(_MirrorView, 0, 0, uint16_t(tactw * mirror_ss), uint16_t(tacth * mirror_ss));
				bgfx::setViewClear(_MirrorView, _MirrorDeep ? BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH : BGFX_CLEAR_COLOR, 0x00000000, 1.0f);
				bgfx::setViewTransform(_MirrorView, nullptr, proj);
				bgfx::setViewMode(_MirrorView, bgfx::ViewMode::Sequential);
				bgfx::touch(_MirrorView);
				if (_MirrorBridges) {
					GpuMesh_Submit_Mirror(_MirrorView, tactw, tacth);
					submit_tracker = GpuSpriteSubmitTracker();
				}
				if (num_mirror > 0) {
					bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA)
						| (_MirrorBridges ? BGFX_STATE_DEPTH_TEST_LEQUAL : 0));
					bind_draw(false, false, false, unit_on, GPU_SPRITE_MAT_OFF, false, num_main, num_mirror);
					bgfx::submit(_MirrorView, _Program, 0, kKeepStreamBind);
				}
				_MirrorTargetIdle = 0;
				_MirrorTargetValid = true;
			} else if (g_bgfxHooks.Target_Heaps.load(std::memory_order_relaxed) && bgfx::isValid(_MirrorTarget) && ++_MirrorTargetIdle > 4) {
				bgfx::TextureHandle const col = bgfx::getTexture(_MirrorTarget, 0);
				if (bgfx::isValid(col)) {
					g_bgfxHooks.Pre_Free_Texture(col.idx);
				}
				if (_MirrorDeep) {
					bgfx::TextureHandle const dep = bgfx::getTexture(_MirrorTarget, 1);
					if (bgfx::isValid(dep)) {
						g_bgfxHooks.Pre_Free_Texture(dep.idx);
					}
				}
				bgfx::destroy(_MirrorTarget);
				_MirrorTarget = BGFX_INVALID_HANDLE;
				_MirrorTargetW = 0;
				_MirrorTargetH = 0;
				_MirrorTargetIdle = 0;
				_MirrorDeep = false;
				_MirrorDepthTried = false;
			}

			/*
			 * The selected units' mask (gpusprite.h GpuSprite_Set_Select_Outline): their quads and models as flat shapes, the unit
			 * drawn later in front (its depth is its place in the order), whatever of the world stands before them.
			 */
			bool const mesh_select = mesh_any && GpuMesh_Has_Select();
			if ((num_select > 0 || mesh_select) && Open_Select_View(tactw, tacth, proj)) {
				submit_tracker = GpuSpriteSubmitTracker();	// Opening the view touched it, which drops every kept binding.
				if (num_select > 0) {
					bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LEQUAL);
					bind_draw(false, false, false, unit_on, GPU_SPRITE_MAT_OFF, false, start_select, num_select);
					bgfx::submit(_SelectView, _Program, 0, kKeepStreamBind);
				}
				if (mesh_select) {
					GpuMesh_Submit_Select(_SelectView, tactw, tacth);
					submit_tracker = GpuSpriteSubmitTracker();
				}
				Find_Select_Tiles(tactw, tacth);
				_SelectValid = true;
			}

			if (ui_started) {
				bool const mesh_reveal = mesh_any && _BakedMeshReveal;
				bool const world_reveal = ss > 1 && (mesh_reveal || (overlay_depth && !_RevealVerts.empty()));
				bgfx::FrameBufferHandle const reveal = { world_reveal ? GpuTerrain_Reveal_Target() : uint16_t(bgfx::kInvalidHandle) };
				bgfx::ViewId const reveal_view = bgfx::ViewId(_UiView - 1);
				if (bgfx::isValid(reveal)) {
					bgfx::setViewFrameBuffer(reveal_view, reveal);
					bgfx::setViewRect(reveal_view, 0, 0, rt_w, rt_h);
					bgfx::setViewTransform(reveal_view, nullptr, proj);
					bgfx::setViewClear(reveal_view, BGFX_CLEAR_DEPTH, 0, 1.0f);
					bgfx::setViewMode(reveal_view, bgfx::ViewMode::Sequential);
				}
				if (mesh_reveal && (ss == 1 || bgfx::isValid(reveal))) {
					GpuMesh_Submit_Reveal(ss == 1 ? _UiView : reveal_view, world_depth_idx, tactw, tacth, ss == 1);
					submit_tracker = GpuSpriteSubmitTracker();
				}
				for (size_t bi = size_t(ui_batch_start) + 1; bi < _Batches.size(); ++bi) {
					SpriteBatch const & batch = _Batches[bi];
					if (batch.IndexCount == 0 || batch.DepthPass) {
						continue;
					}
					if (batch.DepthMode == -3 && overlay_depth && bgfx::isValid(reveal)) {
						bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA));
						bind_draw(true, true, false, unit_on, GPU_SPRITE_MAT_OFF, true, batch.StartIndex, batch.IndexCount);
						bgfx::submit(reveal_view, _Program, 0, kKeepStreamBind);
						continue;
					}
					if (batch.Overlay && !overlay_depth) {
						continue;	// Show hidden objects needs the interface layer and a readable world depth.
					}
					/*
					 * The interface layer starts transparent and keeps premultiplied coverage in
					 * its alpha (the same blend applied to alpha is "over").
					 */
					bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA));
					bind_draw(true, batch.Overlay, false, batch.Overlay && unit_on, GPU_SPRITE_MAT_OFF, batch.Overlay, batch.StartIndex, batch.IndexCount);
					bgfx::submit(_UiView, _Program, 0, kKeepStreamBind);
				}
			}
			bgfx::discard(BGFX_DISCARD_ALL);
			if (detail_mask) {
				ZoomDetailSource source;
				source.TcAtlas = _TcAtlas.idx;
				source.TcAux = _TcAux.idx;
				source.TcLight = _TcLightTex.idx;
				source.Band = _Band[_Mode].idx;
				source.Light = tex_light;
				source.TcAtlasTexel = tc_params[0];
				source.TcLightTexel = tc_params[1];
				source.BandTexel = lut_params[2];
				source.LightPass = tc_params[3] > 0.5f;
				source.TactW = tactw;
				source.TactH = tacth;
				ZoomDetail_Set_Source(&source);
			}
		} else {
			_Stats.Overflow += _Stats.Drawn;
			_Stats.Drawn = 0;
		}
	}

	/*
	 * A new frame that drew no interface still clears the layer, so last frame's health bars are
	 * not shown over this one. A present without a new frame keeps the layer as it is.
	 */
	if (new_frame && !capture) {
		if (!ui_started && _UiViewSet && Ensure_Ui_Target(tactw, tacth)) {
			Begin_Ui_View(tactw, tacth, proj, false);
		}
	} else if (capture) {
		_UiTargetValid = false;
	}
	if (keep_scratch) {
		_DataStaging.clear();
	} else {
		std::vector<float>().swap(_DataStaging);
	}

	if (!capture) {
		return;
	}

	bgfx::Caps const * caps = bgfx::getCaps();
	bool const can_read = (caps->supported & BGFX_CAPS_TEXTURE_BLIT) != 0 && (caps->supported & BGFX_CAPS_TEXTURE_READ_BACK) != 0;
	if (can_read && (!bgfx::isValid(_Staging) || _StagingW != tactw || _StagingH != tacth)) {
		if (bgfx::isValid(_Staging)) {
			bgfx::destroy(_Staging);
		}
		_Staging = bgfx::createTexture2D(uint16_t(tactw), uint16_t(tacth), false, 1, bgfx::TextureFormat::BGRA8,
			BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK | BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_StagingW = tactw;
		_StagingH = tacth;
	}
	if (!can_read || !bgfx::isValid(_Staging)) {
		_CompareState = CompareState::Idle;
		return;
	}

	// Blits run before a view's draws, and the read-back view comes after the object view, so
	// this copy holds the terrain with this frame's sprites on it.
	bgfx::TextureHandle const world_color = { tex_world_color };
	bgfx::blit(view_readback, _Staging, 0, 0, world_color, 0, 0, uint16_t(tactw), uint16_t(tacth));
	_Readback.resize(size_t(tactw) * size_t(tacth) * 4u);
	_ReadbackReadyFrame = bgfx::readTexture(_Staging, _Readback.data());
	_CompareStats = _Stats;
	_CompareState = CompareState::Reading;
}


void GpuSprite_On_Frame_End(uint32_t completed_frame)
{
	if (_CompareState != CompareState::Reading) {
		return;
	}
	if (int32_t(completed_frame - _ReadbackReadyFrame) < 0) {
		return;
	}
	_CompareState = CompareState::Idle;

	int const w = _CompareW;
	int const h = _CompareH;
	bool const sizes_ok = _CpuRef.size() == size_t(w) * size_t(h)
		&& _Coverage.size() == size_t(w) * size_t(h)
		&& _Readback.size() == size_t(w) * size_t(h) * 4u;

	if (sizes_ok) {
		bool const flip_y = bgfx::getCaps()->originBottomLeft;
		// [0] = under a drawn sprite only, [1] = touched by something kept out, [2] = neither.
		uint64_t total[3] = { 0, 0, 0 };
		uint64_t exact[3] = { 0, 0, 0 };
		uint64_t close[3] = { 0, 0, 0 };
		// Sprite pixels split by the kind of the last sprite drawn there.
		uint64_t kind_total[KIND_COUNT] = {};
		uint64_t kind_exact[KIND_COUNT] = {};

		for (int y = 0; y < h; ++y) {
			int const gy = flip_y ? (h - 1 - y) : y;
			uint8_t const * gpu_row = _Readback.data() + size_t(gy) * size_t(w) * 4u;
			uint16_t const * cpu_row = _CpuRef.data() + size_t(y) * size_t(w);
			uint8_t const * cover_row = _Coverage.data() + size_t(y) * size_t(w);
			for (int x = 0; x < w; ++x) {
				uint32_t bgra = 0;
				std::memcpy(&bgra, gpu_row + size_t(x) * 4u, sizeof(bgra));
				uint16_t const gpu = GpuTerrain_Bgra8_To_Rgb565(bgra);
				uint16_t const cpu = cpu_row[x];
				uint8_t const cover = cover_row[x];
				int const bucket = (cover & 2) ? 1 : ((cover & 1) ? 0 : 2);
				int const kind = (cover >> 2) & 3;
				total[bucket]++;
				if (bucket == 0) {
					kind_total[kind]++;
				}
				if (gpu == cpu) {
					exact[bucket]++;
					close[bucket]++;
					if (bucket == 0) {
						kind_exact[kind]++;
					}
				} else {
					int const dr = std::abs(int((gpu >> 11) & 0x1F) - int((cpu >> 11) & 0x1F));
					int const dg = std::abs(int((gpu >> 5) & 0x3F) - int((cpu >> 5) & 0x3F));
					int const db = std::abs(int(gpu & 0x1F) - int(cpu & 0x1F));
					if (dr <= 1 && dg <= 1 && db <= 1) {
						close[bucket]++;
					}
				}
			}
		}

		auto percent = [](uint64_t part, uint64_t whole) {
			return (whole > 0) ? (100.0 * double(part) / double(whole)) : 0.0;
		};
		FrameStats const & s = _CompareStats;
		DebugString(
			"[GPUSPRITE_COMPARE] frame=%d recorded: shp=%d shp_rle=%d block=%d voxel_rle=%d tc32=%d"
			" | drawn=%d (lit=%d translucent=%d darken=%d predator=%d zshape=%d alphatest=%d notrans=%d)"
			" | not drawn: alpha_writer=%d blitter=%d size=%d eightbit=%d zsrc=%d pixels=%d atlas=%d table=%d overflow=%d"
			" | sprite px: exact=%.2f%% 1lsb=%.2f%% (px=%llu; exact shp=%.2f%% shp_rle=%.2f%% block=%.2f%% voxel_rle=%.2f%%)"
			" | kept out px=%llu | rest: exact=%.2f%% 1lsb=%.2f%% (px=%llu)\n",
			_CompareFrame, s.Recorded[KIND_SHAPE], s.Recorded[KIND_SHAPE_RLE], s.Recorded[KIND_BLOCK], s.Recorded[KIND_VOXEL_RLE], s.Tc32,
			s.Drawn, s.Lit, s.Translucent, s.Darken, s.Predator, s.ZShape, s.AlphaTest, s.NoTrans,
			s.NotDrawn[ND_ALPHA_WRITER], s.NotDrawn[ND_BLITTER], s.NotDrawn[ND_SIZE], s.NotDrawn[ND_EIGHT_BIT], s.NotDrawn[ND_ZSOURCE], s.NotDrawn[ND_PIXELS],
			s.NoAtlas, s.NoTable, s.Overflow,
			percent(exact[0], total[0]), percent(close[0], total[0]), static_cast<unsigned long long>(total[0]),
			percent(kind_exact[KIND_SHAPE], kind_total[KIND_SHAPE]), percent(kind_exact[KIND_SHAPE_RLE], kind_total[KIND_SHAPE_RLE]),
			percent(kind_exact[KIND_BLOCK], kind_total[KIND_BLOCK]), percent(kind_exact[KIND_VOXEL_RLE], kind_total[KIND_VOXEL_RLE]),
			static_cast<unsigned long long>(total[1]),
			percent(exact[2], total[2]), percent(close[2], total[2]), static_cast<unsigned long long>(total[2]));
	}

	// These are tens of megabytes at 4K in a 32-bit process: hand them back between compares.
	std::vector<uint16_t>().swap(_CpuRef);
	std::vector<uint8_t>().swap(_Coverage);
	std::vector<uint8_t>().swap(_Readback);
}

#else // !OPENTS_GPU_TERRAIN

bool GpuSprite_Init(void) { return false; }
void GpuSprite_Shutdown(void) {}
bool GpuSprite_Is_Available(void) { return false; }
void GpuSprite_Invalidate(void) {}
void GpuSprite_Invalidate_Building_Z(void) {}
void GpuSprite_Begin_Frame(void) {}
uint64_t GpuSprite_Page_Bytes(void) { return 0; }
void GpuSprite_Take_Theater(void) {}
void GpuSprite_Set_Tiberium_Fallout(float, float, int, int) {}
void GpuSprite_Set_Fx(int, float, float, float) {}
void GpuSprite_Clear_Fx(void) {}
void GpuSprite_Get_Overlay(GpuSpriteOverlay & out) { out = GpuSpriteOverlay(); }
bool GpuSprite_Fx_Frame_Is_Set(void) { return true; }
void GpuSprite_Set_Fx_Frame(float const *) {}
bool GpuSprite_Record_Shape(Surface const &, ConvertClass const &, ShapeSet const *, int, int, int, Rect const &, unsigned int, unsigned char const *, int, int, int, ShapeSet const *, int, int, int) { return false; }
void GpuSprite_Record_Tc32(ShapeSet const *, int, int, int, Rect const &) {}
void GpuSprite_Record_Tc32_Resolved(ShapeSet const *, int, int, int, Rect const &, tc32::TcSprite const *, tc32::TcFrameRT const *, tc32::TcLight const *) {}
void GpuSprite_Set_Twin_Log(bool) {}
bool GpuSprite_End_Body_Key(int &, int &, int &) { _BodyKeyOn = false; return false; }
bool GpuSprite_Record_Bit_Blit(Surface const &, ConvertClass const &, Blitter const *, unsigned char const *, Rect const &, Rect const &, Surface const &, Rect const &, Rect const &, int, int, int) { return false; }
bool GpuSprite_Record_Rle(Surface const &, ConvertClass const &, unsigned int, void const *, int, int, Rect const &, Rect const &, int, int, int) { return false; }
bool GpuSprite_Voxel_Tc_Next(uint64_t, uint16_t const *, int, int, uint8_t const *) { return false; }
void GpuSprite_Capture_Cpu_Compare(int, Surface &) {}
void GpuSprite_Set_True_Colour(bool) {}
void GpuSprite_Submit(uint16_t, uint16_t, uint16_t, uint16_t, uint16_t, uint16_t, int, int, float const *, int) {}
void GpuSprite_Bake(int, int, int) {}
void GpuSprite_End_Recording(void) {}
void GpuSprite_Render_Ended(void) {}
bool GpuSprite_Is_Recording(void) { return false; }
int GpuSprite_Record_Count(void) { return 0; }
bool GpuSprite_Describe_Record(int, char *, int) { return false; }
void GpuSprite_Note_Mid_Frame_Present(void) {}
bool GpuSprite_Defer_Delete(void (*)(void *), void *) { return false; }
bool GpuSprite_Tag_Cloak(int, int, int, int, float, float, float, float) { return false; }
int GpuSprite_Begin_Cloak_Group(void const *, float, float, float, float) { return -1; }
void GpuSprite_End_Cloak_Group(int) {}
int GpuSprite_Suspend_Cloak_Group(void) { return -1; }
bool GpuSprite_Get_Atlas(uint16_t *, int *) { return false; }
void GpuSprite_On_Frame_End(uint32_t) {}
void GpuSprite_Set_Ui_View(uint16_t) {}
void GpuSprite_Set_Material_View(uint16_t) {}
bool GpuSprite_Get_Ui_Texture(uint16_t *, int *, int *) { return false; }
bool GpuSprite_Gpu_Voxel_Page(uint16_t *, int *, int *, int *) { return false; }
bool GpuSprite_Casters_Active(void) { return false; }
bool GpuSprite_Record_Gpu_Voxel_Rle(int, Surface const &, ConvertClass const &, unsigned int, int, int, Rect const &, Rect const &, int, int, int) { return false; }
bool GpuSprite_Record_Gpu_Voxel_Blit(int, Surface const &, ConvertClass const &, Blitter const *, Rect const &, Rect const &, Rect const &, Rect const &, int, int, int) { return false; }

#endif // OPENTS_GPU_TERRAIN
