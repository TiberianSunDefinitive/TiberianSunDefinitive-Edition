/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

/*
**	Sprite-side shader effects of the GPU world view (spritefx.h, docs/gpu_foliage_veins.md).
**
**	Render-only. This file decides which sprites an effect applies to and what its parameters are
**	(reading the game, never changing it), tags the sprite records the game then draws
**	(GpuSprite_Set_Fx), and keeps the little render-side memory the veins need to animate the
**	simulation's changes after the fact. The pixels are changed by fs_gpusprite.sc. Nothing here is
**	saved, synced or read by the simulation; the only random-looking numbers are hashes of map
**	positions, and nothing is read back from the GPU.
*/
#include "always.h"
#include "spritefx.h"
#include "treemesh.h"
#include "cratemath.h"
#include "florastruct.h"
#include "plantglow.h"
#include "plantmotion.h"
#include "shapeset.h"
#include "structlights.h"
#include "veinowner.h"
#include "veinramp.h"
#include "veins3d.h"
#include "veintree.h"

#include "_map.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "accessoptions.h"
#include "anim.h"
#include "animtype.h"
#include "astar.h"
#include "bgfxbackend.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "coord.h"
#include "crate.h"
#include "devoptions.h"
#include "draw.h"
#include "empulse.h"
#include "globals.h"
#include "goptions.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "groundvar.h"
#include "horde.h"
#include "infantry.h"
#include "inline.h"
#include "ion.h"
#include "ionblast.h"
#include "isotype.h"
#include "lightcon.h"
#include "map.h"
#include "overlay.h"
#include "overtype.h"
#include "palette.h"
#include "renderinterp.h"
#include "rules.h"
#include "scenario.h"
#include "shaderfx.h"
#include "shapeset.h"
#include "signinterference.h"
#include "structlights.h"
#include "stimer.h"
#include "tactical.h"
#include "tc32/tc_registry.hpp"
#include "tc_engine_glue.h"
#include "terrainlight.h"
#include "terrtype.h"
#include "theatertraits.h"
#include "tibflora.h"
#include "unit.h"
#include "unittype.h"
#include "vein.h"
#include "viewdiag.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>


namespace
{
	float const TWO_PI = 6.28318531f;

	float Smooth(float e0, float e1, float x)
	{
		float const t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

	// A hash of two integers to 0 .. 1 (map positions and ids: the only variation source; no simulation random numbers).
	float Hash01(int a, int b)
	{
		uint32_t h = uint32_t(a) * 73856093u ^ uint32_t(b) * 19349663u ^ 0x9E3779B9u;
		h ^= h >> 15;
		h *= 0x85EBCA6Bu;
		h ^= h >> 13;
		h *= 0xC2B2AE35u;
		h ^= h >> 16;
		return float(h & 0xFFFFFFu) / float(0x1000000);
	}

	// ---- The frame: shared inputs, once per rendered frame, when the first record is tagged. ----

	float _Clock = 0.0f;			// Real time in 1/15 s units; holds still while paused.
	float _ClockPrev = -1.0f;
	float _Storm = 0.0f;			// 0 .. 1, smoothed over game frames.
	float _FlutterPhase = 0.0f;		// Integrated, so a change of storm (a gust) speeds the sway up without jumping it.
	float _WindX = 0.0f;			// The wind across the screen, as the shader has it.
	GroundVar::PhaseClock _FlutterClock;
	int _Serial = 0;				// Rendered frames that tagged something.
	int _TacX = 0, _TacY = 0;		// This frame's scroll, and last frame's.
	int _PrevTacX = 0, _PrevTacY = 0;
	int _TacW = 0, _TacH = 0;		// This frame's tactical view size, and last frame's (a zoom changes it).
	int _PrevTacW = 0, _PrevTacH = 0;
	bool _HavePrevTac = false;
	float _TibCrystalTag = 0.0f;	// Per-frame cached field crystal glow parameter.

	// How far a cell lies along the wind (screen axes of the cell grid).
	float Wind_Along(int cx, int cy);

	float Game_Clock(void)
	{
		// Game seconds at the 15 per second unit the shader and the duration constants use.
		return static_cast<float>(std::fmod(RenderInterp::Game_Seconds(), 60000.0) * GpuFoliageLook::GAME_FPS);
	}

	void Ensure_Frame(void)
	{
		if (GpuSprite_Fx_Frame_Is_Set()) {
			return;
		}
		++_Serial;
		_Clock = Game_Clock();
		float const clock_prev = _ClockPrev;
		// A first frame or a jump of the clock: the flutter starts again from the clock itself, whichever frame was drawn first.
		bool const restart = _Serial <= 1 || _Clock < clock_prev || _Clock - clock_prev >= 120.0f;
		float const dc = restart ? 0.0f : (_Clock - clock_prev);
		// With both ground options off the release's integrated flutter is kept, so the classic picture matches it pixel for pixel.
		bool const classic = !Options.BlendGround && !Options.GroundVariation;
		float const classic_dc = (clock_prev >= 0.0f && _Clock >= clock_prev && _Clock - clock_prev < 120.0f) ? (_Clock - clock_prev) : 0.0f;
		_ClockPrev = _Clock;

		float wet = 0.0f, rain = 0.0f, snow = 0.0f, dust = 0.0f;
		IonStormClass::Render_Surface_State(wet, rain, snow, dust);
		float wind_east = 1.0f, wind_north = 0.0f;
		IonStormClass::Render_Base_Wind(wind_east, wind_north);
		float const gx = wind_east + wind_north;
		float const gy = wind_east - wind_north;
		float const wl = std::sqrt(gx * gx + gy * gy);
		float const wx = (wl > 0.001f) ? gx / wl : 0.70710678f;
		float const wy = (wl > 0.001f) ? gy / wl : 0.70710678f;	// 2:1 ground-scaled screen axes.
		float const night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);

		float atmo_rain = 0.0f, atmo_snow = 0.0f, atmo_dust = 0.0f, atmo_wind = 0.0f;
		bool atmo_blizzard = false;
		IonStormClass::Render_Atmo_Weather(atmo_rain, atmo_snow, atmo_dust, atmo_wind, atmo_blizzard);
		float target = IonStormClass::Is_Ion_Storm_Active() ? 1.0f : IonStormClass::Render_Blizzard_Level();
		target = std::max(target, std::clamp(rain, 0.0f, 1.0f) * 0.6f);
		target = std::max(target, std::clamp(std::max(IonStormClass::Render_Dust_Level(), atmo_dust), 0.0f, 1.0f) * 0.8f);
		target = std::max(target, std::clamp(atmo_wind, 0.0f, 1.0f) * 0.65f);
		target = std::max(target, std::clamp(IonStormClass::Render_Wind_Storm(), 0.0f, 1.0f) * 0.7f);
		if (classic ? (classic_dc <= 0.0f && _Serial <= 1) : restart) {
			_Storm = target;
		} else {
			_Storm += (target - _Storm) * (1.0f - std::exp(-(classic ? classic_dc : dc) / 90.0f));
		}

		if (TacticalMap != nullptr) {
			_PrevTacX = _TacX;
			_PrevTacY = _TacY;
			_HavePrevTac = (_Serial > 1);
			_TacX = TacticalMap->TacPixelX;
			_TacY = TacticalMap->TacPixelY;
			_PrevTacW = _TacW;
			_PrevTacH = _TacH;
			_TacW = TacticalRect.Width;
			_TacH = TacticalRect.Height;
		}

		float v[GPU_FX_FRAME_FLOATS] = {};
		auto put = [&v](int i, float a, float b, float c, float d) { v[i * 4 + 0] = a; v[i * 4 + 1] = b; v[i * 4 + 2] = c; v[i * 4 + 3] = d; };
		// Use smoothed _Storm so trees sway gently through gusts instead of snapping.
		float const storm = _Storm;
		float const flutter_speed = GpuFoliageLook::FLUTTER_SPEED / GpuFoliageLook::GAME_FPS * (1.0f + 0.7f * storm);
		if (restart) {
			_FlutterClock.Restart(flutter_speed);
		} else {
			_FlutterClock.Set_Speed(flutter_speed, clock_prev);
		}
		if (classic) {
			_FlutterPhase = std::fmod(_FlutterPhase + classic_dc / GpuFoliageLook::GAME_FPS * GpuFoliageLook::FLUTTER_SPEED * (1.0f + 0.7f * storm), TWO_PI);
		} else {
			_FlutterPhase = float(_FlutterClock.Wrapped(_Clock, 6.283185307179586));
		}
		_WindX = wx;
		put(0, _Clock, wx, wy, storm);
		put(1, std::clamp(wet, 0.0f, 1.0f), std::clamp(rain, 0.0f, 1.0f), night, GpuFloaterLook::SWAY_PX);
		put(2, GpuFoliageLook::SHIFT_PX, GpuFoliageLook::REF_H, GpuFoliageLook::BEND_EXP, GpuFoliageLook::MAX_SHIFT);
		put(3, GpuFoliageLook::GUST_WAVELENGTH, GpuFoliageLook::GUST_SPEED, GpuFoliageLook::STORM_GAIN, GpuFoliageLook::FLUTTER);
		put(4, GpuWaterfallLook::FALL_SPEED, GpuWaterfallLook::STREAK_PERIOD, GpuWaterfallLook::STREAK_GAIN, GpuWaterfallLook::BASE);
		put(5, GpuWaterfallLook::RAIN_GAIN, GpuWaterfallLook::FOAM_TOP, GpuWaterfallLook::FOAM_TOP_ROWS, GpuWaterfallLook::FOAM_FOOT);
		// The scroll lets the vein throb read its noise at each pixel's map position (fs_gpusprite.sc Fx_Colour).
		put(6, GpuWaterfallLook::FOAM_FOOT_ROWS, float(_TacX), float(_TacY), GpuWaterfallLook::SPECK);
		put(7, GpuWaterfallLook::NIGHT_DIM, GpuFoliageLook::FOOT_PX, GpuFoliageLook::LEAN, _FlutterPhase);
		put(8, GpuVeinLook::THROB_SPEED, GpuVeinLook::PULSE_DEPTH, GpuVeinLook::SHEEN, GpuVeinLook::SHEEN_SPEED);
		put(9, GpuVeinLook::SHEEN_NIGHT, GpuVeinLook::WITHER_DARKEN, GpuFloaterLook::BOB_PX, GpuVeinLook::AGIT_SPEED);
		put(10, GpuVeinLook::AGIT_GAIN, GpuVeinLook::AGIT_STEPS, GpuFloaterLook::GLOW, GpuFloaterLook::CLEAR);
		put(11, GpuVeinLook::BREATH_AMOUNT, GpuFloaterLook::FLASH, GpuVeinLook::EXCITE_SPEED, GpuVeinLook::EXCITE_AMOUNT - 1.0f);
		put(12, GpuVeinLook::FLOW_SPEED, GpuVeinLook::FLOW_GAIN, GpuVeinLook::FLOW_NOISE_KEEP, GpuVeinLook::FLOW_GLOW);
		put(13, GpuWaterfallLook::PICTURE_FOAM, GpuWaterfallLook::PICTURE_STREAK, GpuCrystalLook::SOIL, GpuCrystalLook::RIM);
		GpuSprite_Set_Fx_Frame(v);
		float const glow = ((Viewdiag_Effects_Off() & VIEWDIAG_OFF_TIBERIUM_GLOW) != 0)
			? 0.0f
			: std::clamp(Dev_Look(DEVLOOK_TIBERIUM), 0.0f, 1.0f) * IonStormClass::Render_Tiberium_Share(false);
		_TibCrystalTag = 256.0f * std::round(glow * 255.0f);
	}
}


void SpriteFx_Ensure_Frame(void)
{
	Ensure_Frame();
}


bool SpriteFx_Active(void)
{
	return GpuSprite_Skip_Cpu;
}


void SpriteFx_Clear(bool tagged)
{
	if (tagged) {
		GpuSprite_Clear_Fx();
	}
}


// ------------------------------------------------------------------------------------------
// 1. Foliage
// ------------------------------------------------------------------------------------------

namespace
{
	struct MotionSlot
	{
		PlantMotion::Motion Usual;			// By the rule below.
		PlantMotion::Motion Given;			// By the type's rules or the theatre's control file, where one of them says something.
		bool IsGiven = false;
		bool IsFlickering = false;
	};
	std::vector<MotionSlot> _Motions;
	CCINIClass const * _MotionRules = nullptr;
	int _MotionRevision = -1;
	std::unordered_map<std::string, PlantMotion::Motion> _TheaterMotions;
}

/*
**	The rule: a terrain object type is vegetation, and sways, when its rules say it burns
**	(IsFlammable=yes, which the rules give the trees and nothing else), and it is not animated
**	(IsAnimated), does not spawn Tiberium (SpawnsTiberium), is not the veinhole's tree
**	(IsVeinhole), is not water bound (WaterBound) and is not Tiberium flora of the mutation chain
**	(TiberiumFloraStage 1 or 2: blighted and crystallised trees). Rocks, boxes, ice floes, signs,
**	lamp posts and the Tiberium trees therefore stand still. Nothing depends on a name.
*/
static bool Is_Vegetation(TerrainTypeClass const & type)
{
	return type.IsFlammable && !type.IsAnimated && !type.IsTiberiumSpawn && !type.IsVeinhole && !type.IsWaterBased && TiberiumFlora::Stage(&type) == 0;
}


static MotionSlot const & Motion_Slot(TerrainTypeClass const & type)
{
	static MotionSlot const _none = {};
	int const count = TerrainTypes.Count();
	if (int(_Motions.size()) != count || _MotionRules != RuleINI || _MotionRevision != TiberiumFlora::Revision()) {
		_MotionRules = RuleINI;
		_MotionRevision = TiberiumFlora::Revision();
		_Motions.assign(size_t(std::max(count, 0)), MotionSlot());
		int ways[PlantMotion::WRITHE + 1] = {};
		for (int i = 0; i < count; i++) {
			TerrainTypeClass const * const one = TerrainTypes[i];
			if (one == nullptr || one->IsVeinhole) {
				continue;
			}
			MotionSlot & slot = _Motions[size_t(i)];
			slot.Usual.How = Is_Vegetation(*one) ? PlantMotion::SWAY : PlantMotion::STILL;
			slot.Given.How = slot.Usual.How;
			if (RuleINI != nullptr) {
				int const percent = RuleINI->Get_Int(one->Name(), "MotionAmount", 100);
				slot.IsGiven = PlantMotion::Parse_Way(RuleINI->Get_String(one->Name(), "Motion"), slot.Given.How) || percent != 100;
				slot.Given.Amount = PlantMotion::Amount_Of(percent);
				slot.IsFlickering = RuleINI->Get_Bool(one->Name(), "Flickers", false);
			}
			auto const line = _TheaterMotions.find(one->Name());
			if (line != _TheaterMotions.end()) {
				slot.Given = line->second;
				slot.IsGiven = true;
			}
			ways[slot.IsGiven ? slot.Given.How : slot.Usual.How]++;
		}
		DebugString("[MOTION] terrain types: %d stand still, %d sway, %d breathe, %d writhe; the theatre names %d\n",
			ways[PlantMotion::STILL], ways[PlantMotion::SWAY], ways[PlantMotion::BREATHE], ways[PlantMotion::WRITHE], int(_TheaterMotions.size()));
	}
	int const id = int(type.HeapID);
	return (id >= 0 && id < count) ? _Motions[size_t(id)] : _none;
}


/// Do the type's rules or the theatre say how the picture that is shown moves?
static bool Is_Motion_Given(TerrainTypeClass const & type)
{
	return Motion_Slot(type).IsGiven && Tc32_Draw_Sprite(static_cast<ShapeSet const *>(type.Get_Image_Data()), 0) != nullptr;
}


PlantMotion::Motion SpriteFx_Motion(TerrainTypeClass const & type)
{
	return Is_Motion_Given(type) ? Motion_Slot(type).Given : Motion_Slot(type).Usual;
}


void SpriteFx_Read_Motion(CCINIClass const & ini, char const * theater)
{
	_TheaterMotions.clear();
	_Motions.clear();
	int const lines = ini.Entry_Count("Motion");
	for (int i = 0; i < lines; i++) {
		char const * const name = ini.Get_Entry("Motion", i);
		PlantMotion::Motion motion;
		if (name == nullptr) {
			continue;
		}
		if (PlantMotion::Parse(ini.Get_String("Motion", name), motion)) {
			_TheaterMotions[name] = motion;
		} else {
			DebugString("[MOTION] ERROR %s: the line of %s names no way to move\n", theater, name);
		}
	}
}


float SpriteFx_Lamp_Share(TerrainTypeClass const & type, int cx, int cy)
{
	if (!SpriteFx_Active() || !Motion_Slot(type).IsFlickering || IonStormClass::Render_Ion_Calm()
		|| Tc32_Draw_Sprite(static_cast<ShapeSet const *>(type.Get_Image_Data()), 0) == nullptr) {
		return 1.0f;
	}
	return TerrainLight::Flicker(cx, cy, RenderInterp::Game_Seconds());
}


/// How far the wind bends the top of a plant aside, pixels: fs_gpusprite.sc Fx_Foliage_Shift at that height.
static float Sway_Of_Top(int cx, int cy, float strength, float height)
{
	using L = GpuFoliageLook;
	float const turn = 6.2831853f;
	float const t = _Clock / L::GAME_FPS;
	float const along = Wind_Along(cx, cy);
	float const first = 0.5f + 0.5f * std::sin(turn * (along - t * L::GUST_SPEED) / L::GUST_WAVELENGTH);
	float const second = 0.5f + 0.5f * std::sin(turn * (along - t * L::GUST_SPEED * 1.35f) / (L::GUST_WAVELENGTH * 0.38f) + 1.7f);
	float gust = first + (second - first) * 0.3f;
	gust = gust * gust * (3.0f - 2.0f * gust);
	float const lean = _WindX * (L::LEAN + (1.0f - L::LEAN) * gust);
	float const flutter = std::sin(Hash01(cx, cy) * TWO_PI + _FlutterPhase) * L::FLUTTER * (0.4f + 0.6f * gust);
	float const bend = std::pow(std::max(height - L::FOOT_PX, 0.0f) / L::REF_H, L::BEND_EXP);
	return std::clamp((lean + flutter) * (1.0f + L::STORM_GAIN * _Storm) * L::SHIFT_PX * strength * bend, -L::MAX_SHIFT, L::MAX_SHIFT);
}


// Nearby trees share the same dry pocket, with some individuals holding on longer.
float TreeMesh::Stress(int cx, int cy, bool bank, bool contaminated)
{
	float const patch = Hash01(cx / 4 + 151, cy / 4 + 707);
	float const tree = Hash01(cy + 373, cx + 811);
	float const exposure = (bank ? 0.08f : 0.35f) + 0.25f * patch + 0.51f * tree;
	return std::clamp(exposure + (contaminated ? 0.23f : 0.0f), 0.0f, 1.0f);
}


// A changed plant that nothing else gives a motion takes the sway of its crystals' effect (SpriteFx_Tag_Flora).
static PlantMotion::Motion Model_Motion(TerrainTypeClass const & type)
{
	PlantMotion::Motion motion = SpriteFx_Motion(type);
	if (TiberiumFlora::Stage(&type) > 0 && !Is_Motion_Given(type)) {
		motion.How = PlantMotion::SWAY;
		motion.Amount = GpuFloraLook::SWAY;
	}
	return motion;
}


void TreeMesh::Wind(TerrainTypeClass const & type, int cx, int cy, float height, float & bend, float & phase)
{
	bend = 0.0f;
	phase = -1.0f;
	if (!SpriteFx_Active()) {
		return;
	}
	PlantMotion::Motion const motion = Model_Motion(type);
	if (motion.How == PlantMotion::SWAY && motion.Amount > 0.0f) {
		Ensure_Frame();
		bend = Sway_Of_Top(cx, cy, motion.Amount, height * 0.8660254f);
		phase = _FlutterPhase + Hash01(cx, cy) * TWO_PI;
	} else if (motion.How == PlantMotion::WRITHE) {
		bend = PlantMotion::Writhe(Hash01(cx, cy), 1.0f, RenderInterp::Game_Seconds()) * motion.Amount * height * 0.8660254f;
	}
}


void TreeMesh::Breath(TerrainTypeClass const & type, int cx, int cy, float & wider, float & taller)
{
	using L = PlantMotion::Look;
	wider = taller = 1.0f;
	if (!SpriteFx_Active()) {
		return;
	}
	PlantMotion::Motion const motion = Model_Motion(type);
	if (motion.How == PlantMotion::BREATHE) {
		float const full = PlantMotion::Breath(Hash01(cx, cy), 1.0f, RenderInterp::Game_Seconds()) * motion.Amount;
		wider += L::BREATH_WIDER * full;
		taller += L::BREATH_TALLER * full;
	}
}


float TreeMesh::Glow(TerrainTypeClass const & type, int cx, int cy)
{
	float const lamp = SpriteFx_Lamp_Share(type, cx, cy);
	if (!SpriteFx_Active() || TiberiumFlora::Stage(&type) <= 0) {
		return lamp;
	}
	// Its crystals light and pulse like the field (SpriteFx_Tag_Flora and fs_gpusprite.sc Fx_Flora_Colour).
	float const field = ((Viewdiag_Effects_Off() & VIEWDIAG_OFF_TIBERIUM_GLOW) != 0) ? 0.0f : std::clamp(Dev_Look(DEVLOOK_TIBERIUM), 0.0f, 1.0f) * IonStormClass::Render_Tiberium_Share(false);
	return lamp * field * (1.0f + 0.09f * float(std::sin(1.2 * RenderInterp::Game_Seconds() + double(Hash01(cx, cy) * TWO_PI))));
}


float SpriteFx_Shadow_Pull(TerrainTypeClass const & type, int cx, int cy, ShapeSet const & shapes, int frame)
{
	using L = PlantMotion::Look;
	if (!SpriteFx_Active() || Tc32_Draw_Sprite(&shapes, frame) == nullptr) {
		return 0.0f;
	}
	PlantMotion::Motion const motion = SpriteFx_Motion(type);
	if (motion.How == PlantMotion::STILL) {
		return 0.0f;
	}
	Ensure_Frame();
	// Its foot is the middle of the canvas. From there the picture goes up and the shadow to the right.
	float const height = float(shapes.Get_Height() / 2 - shapes.Get_Rect(frame).Y);
	Rect const shadow = shapes.Get_Rect(frame + shapes.Get_Count() / 2);
	float const length = float(shadow.X + shadow.Width - shapes.Get_Width() / 2);
	if (height < 8.0f || length < 8.0f) {
		return 0.0f;
	}
	float const turn = Hash01(cx, cy);
	double const seconds = RenderInterp::Game_Seconds();
	float pull = 0.0f;
	if (motion.How == PlantMotion::BREATHE) {
		pull = L::BREATH_TALLER * PlantMotion::Breath(turn, 1.0f, seconds) * motion.Amount;
	} else if (motion.How == PlantMotion::WRITHE) {
		pull = PlantMotion::Writhe(turn, 1.0f, seconds) * motion.Amount * height / length;
	} else {
		pull = Sway_Of_Top(cx, cy, motion.Amount, height) / length;
	}
	return std::clamp(L::SHADOW * pull, -0.08f, 0.08f);
}


bool SpriteFx_Tag_Foliage(TerrainTypeClass const & type, int cx, int cy)
{
	PlantMotion::Motion const motion = SpriteFx_Active() ? SpriteFx_Motion(type) : PlantMotion::Motion();
	// The changed plants of the rules move with the effect of their crystals (SpriteFx_Tag_Flora).
	if (motion.How == PlantMotion::STILL || TiberiumFlora::Stage(&type) > 0) {
		return false;
	}
	Ensure_Frame();
	// Position along the wind: screen axes of the cell grid (x = cx - cy, y = (cx + cy) / 2), against the unit wind in screen axes.
	// The wind itself is read by the shader (u_spriteFx[0]); here it only needs the cell's own place, so the crest
	// position is computed there from along = x * wind.x + y * wind.y: we pass x and y packed as two numbers through P0 and P1?
	// No: the shader gets one number, so the dot product is taken here with the frame's wind.
	float wind_east = 1.0f, wind_north = 0.0f;
	IonStormClass::Render_Base_Wind(wind_east, wind_north);
	float const gx = wind_east + wind_north;
	float const gy = wind_east - wind_north;
	float const wl = std::sqrt(gx * gx + gy * gy);
	float const wx = (wl > 0.001f) ? gx / wl : 0.70710678f;
	float const wy = (wl > 0.001f) ? gy / wl : 0.70710678f;
	float const sx = float(cx - cy);
	float const sy = float(cx + cy);
	float const along = sx * wx + sy * wy;
	float const phase = Hash01(cx, cy) * TWO_PI;
	float const strength = 1.0f + GpuFoliageLook::VARIATION * (2.0f * Hash01(cy + 7919, cx + 104729) - 1.0f);
	GpuSprite_Set_Fx(GPU_FX_FOLIAGE, along, phase + GPU_FX_WAY_STEP * float(motion.How - PlantMotion::SWAY), strength * motion.Amount);
	return true;
}


// ------------------------------------------------------------------------------------------
// 2. Waterfalls
// ------------------------------------------------------------------------------------------

namespace
{
	std::vector<unsigned char> _FallAnims;		// By AnimType id: 1 if a tile of a waterfall set attaches it.
	int _FallTiles = -1;
	int _FallAnimCount = -1;
}

/*
**	The animation types are read from the tile data, as the water field finds the falls
**	(gputerrain.cpp Water_Is_Fall_Tile): the theatre's WaterfallEast / West / North / South tile
**	sets ([General] in the theatre INI) and, for every tile of those sets, the animation the tile
**	attaches (IsometricTileTypeClass::Anim: WA01X .. WD04X). An animation attached to a cell
**	(AnimClass::IsAttachedToCell) of one of those types is a waterfall's falling water.
*/
bool SpriteFx_Anim_Is_Waterfall(AnimTypeClass const & type)
{
	int const tiles = IsometricTileTypes.Count();
	int const anims = AnimTypes.Count();
	if (_FallTiles != tiles || _FallAnimCount != anims) {
		_FallAnims.assign(size_t(std::max(anims, 0)), 0);
		_FallTiles = tiles;
		_FallAnimCount = anims;
		IsometricTileType const sets[4] = {
			IsometricTileTypeClass::WaterfallEast, IsometricTileTypeClass::WaterfallWest,
			IsometricTileTypeClass::WaterfallNorth, IsometricTileTypeClass::WaterfallSouth
		};
		int const counts[4] = { WATERFALL_EAST_COUNT, WATERFALL_WEST_COUNT, WATERFALL_NORTH_COUNT, WATERFALL_SOUTH_COUNT };
		for (int s = 0; s < 4; ++s) {
			if (sets[s] == ISOTILE_INVALID) {
				continue;
			}
			for (int i = 0; i < counts[s]; ++i) {
				int const id = int(sets[s]) + i;
				if (id < 0 || id >= tiles || IsometricTileTypes[id] == nullptr) {
					continue;
				}
				int const a = int(IsometricTileTypes[id]->Anim);
				if (a > 0 && a < anims) {
					_FallAnims[size_t(a)] = 1;
				}
			}
		}
	}
	int const id = int(type.HeapID);
	return id >= 0 && id < int(_FallAnims.size()) && _FallAnims[size_t(id)] != 0;
}


bool SpriteFx_Tag_Waterfall(AnimTypeClass const & type, int cx, int cy, float opacity)
{
	if (!SpriteFx_Active() || !SpriteFx_Anim_Is_Waterfall(type)) {
		return false;
	}
	Ensure_Frame();
	// The two passes stack, so a pixel in both frames is covered a + b - ab; (1 - (1 - o)^s) / o keeps the spray's
	// total coverage at one frame's through the whole fade for an overlap share o (linear shares dip 15 percent mid-fade).
	float const o = GpuWaterfallLook::SPRAY_OVERLAP;
	float const share = std::clamp(opacity, 0.0f, 1.0f);
	float const alpha = (share >= 1.0f) ? 1.0f : (1.0f - std::pow(1.0f - o, share)) / o;
	GpuSprite_Set_Fx(GPU_FX_WATERFALL, Hash01(cx, cy) * 64.0f, std::clamp(alpha, 0.0f, 1.0f), 0.0f);
	return true;
}


int SpriteFx_Waterfall_Nearer(ShapeSet const & shapes)
{
	tc32::TcSprite const * const picture = Tc32_Sprite(&shapes);
	return (picture != nullptr && Tc32_Is_Theater_Art(*picture)) ? GpuWaterfallLook::PICTURE_NEARER : 0;
}


/*
**	Frame 0 of every waterfall animation is a 16 or 17 pixel patch of rock, not spray (all 31 WA..WD
**	art files; the spray frames are 1 to 7), so a frame with under 60 percent of the loop's median
**	frame area is left out of the cycle. The cycle length is a whole number of frames in exact
**	seconds, so the clock wraps with no jump; a step between two frames is a linear cross-fade.
*/
bool SpriteFx_Waterfall_Frames(ShapeSet const & shapes, int first, int last, int & frame_a, int & frame_b, float & blend)
{
	int const max_frames = 32;
	last = std::min(last, first + max_frames);
	if (first < 0 || last <= first) {
		return false;
	}
	int areas[max_frames];
	int sorted[max_frames];
	int const total = last - first;
	for (int i = 0; i < total; ++i) {
		Rect const r = shapes.Get_Rect(first + i);
		areas[i] = r.Is_Valid() ? r.Width * r.Height : 0;
		sorted[i] = areas[i];
	}
	std::sort(sorted, sorted + total);
	int const median = sorted[total / 2];
	int ids[max_frames];
	int count = 0;
	for (int i = 0; i < total; ++i) {
		if (areas[i] > 0 && areas[i] * 5 >= median * 3) {
			ids[count++] = first + i;
		}
	}
	if (count == 0) {
		return false;
	}
	double const period = double(count) / double(GpuWaterfallLook::SPRAY_FPS);
	double const pos = std::fmod(RenderInterp::Game_Seconds(), period) * double(GpuWaterfallLook::SPRAY_FPS);
	int const step = std::clamp(int(pos), 0, count - 1);
	float const s = std::clamp(float(pos - double(step)), 0.0f, 1.0f);
	frame_a = ids[step];
	frame_b = ids[(step + 1) % count];
	blend = s;		// Linear: an eased fade holds each frame and then changes fast, which reads as a beat at the frame rate.
	return true;
}


// ------------------------------------------------------------------------------------------
// 3. Veins and the veinhole monster
// ------------------------------------------------------------------------------------------

namespace
{
	struct VeinCell
	{
		int Data = 0;					// Overlay data when last drawn.
		int LastSerial = 0;				// Rendered frame it was last drawn in.
		float ChangeClock = -1.0e9f;	// Game clock of the change the simulation made (seen while on screen).
		int Style = 0;					// -1 raised lip, 0 settled, 1 appeared (fading in).
		int Feed = -1;					// Keep the same root even as the branch tree changes.
		float Shown = 1.0f;
		SpriteFxVeinPhase Phase;
		float AgitClock = 0.0f;
		int PointX = 0, PointY = 0;		// The draw point at the last draw, and the scroll then.
		int TacX = 0, TacY = 0;
		int ZAdjust = 0, Brightness = 0, Ramp = 0;
		bool Ghost = false;
		float GhostStart = 0.0f;
		int TreeDepth = -1;				// Depth in its hole's branch tree when last in the tree (-1: never).
		bool TreeMiss = false;			// The tree did not hold this cell the last time it was drawn (one rebuild was asked for).
	};

	std::unordered_map<int, VeinCell> _VeinCells;
	int _VeinPruneAt = 0;

	// The first withdrawing picture repeats the exact pose last seen on the living cell.
	// Offset its local clock by the interval since that picture, then let it run on.
	SpriteFxVeinPhase Vein_End_Phase(VeinCell const & cell)
	{
		SpriteFxVeinPhase phase = cell.Phase;
		float const elapsed = (_Clock - cell.AgitClock) / GpuFoliageLook::GAME_FPS;
		if (elapsed > 0.0f && elapsed < 8.0f) {
			phase.Extra -= elapsed;
		}
		return phase;
	}


	// The thick picture of a vein cell that has just thinned, drawn once more over the thin one while it fades.
	struct VeinFade
	{
		int CellX, CellY;
		int Data;
		int PointX, PointY;
		int TacX, TacY;
		int ZAdjust, Brightness, Ramp;
		float Start;
		float Wither;		// The patch's wither when the picture changed: the old picture fades at the look it had.
		int Feed;
		float Shown;
		SpriteFxVeinPhase Phase;
	};
	std::vector<VeinFade> _VeinFades;
	constexpr size_t VEIN_FADES_MAX = SPRITEFX_VEIN_GHOSTS_MAX;

	// Frames a removed or thinned vein takes to fade (the Developer page's Tiberium scale stretches it; 0: none).
	float Vein_Fade_Frames(void)
	{
		return GpuVeinLook::GHOST_SECONDS * GpuFoliageLook::GAME_FPS * Dev_Look(DEVLOOK_TIBERIUM);
	}

	int Vein_Key(int cx, int cy)
	{
		return (cy << 16) | (cx & 0xFFFF);
	}

	// Frames 0..47 have three variants of each NESW mask. Prefer the actual parent.
	// A second cell cannot sprout across a crossing the first cell has yet to reach.
	int Vein_Feed(int x, int y, VeinCell const & cell, int parent, bool growing)
	{
		int const mask = std::min(15, cell.Data / 3);
		int candidate = -1;
		int fallback = -1;
		bool waiting = false;
		for (int d = 0; d < 4; ++d) {
			int const side = (d + 1) & 3;		// Tree directions start with east.
			if (!(mask & (1 << side))) {
				continue;
			}
			if (d == parent || fallback < 0) {
				fallback = side;
			}
			int const key = Vein_Key(x + VeinTree::DIR_DX[d], y + VeinTree::DIR_DY[d]);
			auto it = _VeinCells.find(key);
			if (it == _VeinCells.end()) {
				continue;
			}
			VeinCell const & other = it->second;
			if (other.Ghost || other.LastSerial < _Serial - 2 || !(std::min(15, other.Data / 3) & (1 << (side ^ 2)))) {
				continue;
			}
			if (other.Shown == 1.0f) {
				if (d == parent) {
					return side;
				}
				candidate = side;
			} else if (other.Feed >= 0 || other.TreeDepth < cell.TreeDepth
				|| (other.TreeDepth == cell.TreeDepth && key < Vein_Key(x, y))) {
				// Order simultaneous arrivals without making two new cells wait on one another.
				waiting = true;
			}
		}
		if (candidate >= 0) {
			return candidate;
		}
		// Give this picture's neighbours one visit before treating an isolated seed as its own root.
		return growing && (waiting || cell.LastSerial == 0) ? -1 : std::max(0, fallback);
	}


	// The branch trees of the veinholes' patches (veintree.h), rebuilt from the simulation's map (read only) when a drawn vein
	// cell is missing from them, a cell goes, or the monsters' counters change; never more often than TREE_REBUILD_FRAMES.
	struct TreeState
	{
		VeinTree::Forest Forest;
		std::vector<void const *> Holes;	// The monster of each hole id.
		bool Dirty = true;
		int BuiltSerial = -100000;
		int CheckedSerial = -100000;
		int RefreshedSerial = -1;
		uint64_t Signature = 0;
	};
	TreeState _Tree;

	// Settings: [AudioVisual] VeinFlow= of the rules (crest flow along the branches and retraction from the tips; default on)
	// and [Debug] VeinTree= of SUN.INI (0 off, 1 arrow to the parent on every cell, 2 depth bands; default 0).
	bool _FlowOn = GpuVeinLook::FLOW_DEFAULT;
	int _TreeDebug = 0;
	int _SettingsSerial = -100000;
	bool _DebugRead = false;

	void Read_Settings(void)
	{
		if (!_DebugRead) {
			_DebugRead = true;
			_TreeDebug = std::clamp(ConfigINI.Get_Int("Debug", "VeinTree", 0), 0, 2);
		}
		if (_Serial >= _SettingsSerial && _Serial - _SettingsSerial < 120) {
			return;
		}
		_SettingsSerial = _Serial;
		_FlowOn = (RuleINI != nullptr) ? RuleINI->Get_Bool("AudioVisual", "VeinFlow", GpuVeinLook::FLOW_DEFAULT) : GpuVeinLook::FLOW_DEFAULT;
	}

	// The checking view of [Debug] VeinTree=: mode 1 an arrow from the cell toward its parent, mode 2 a square coloured by depth
	// (a new colour every step, repeating every 10); a magenta square marks a cell its hole owns that the tree does not reach.
	// Drawn as GPU overlay lines and rects at the cell's draw point.
	void Draw_Tree_Debug(int px, int py, VeinTree::Node const * n)
	{
		if (!GpuPost_Overlay_Available()) {
			return;
		}
		float const x = float(px);
		float const y = float(py);
		if (n == nullptr) {
			GpuPost_Add_Overlay_Rect(x - 2.0f, y - 2.0f, x + 2.0f, y + 2.0f, 1.0f, 0.0f, 1.0f, 0.9f);
			return;
		}
		if (_TreeDebug == 2) {
			float const k = float(n->Depth % 10) / 10.0f;
			float const r = 0.5f + 0.5f * std::cos(TWO_PI * k);
			float const g = 0.5f + 0.5f * std::cos(TWO_PI * (k + 0.33f));
			float const b = 0.5f + 0.5f * std::cos(TWO_PI * (k + 0.67f));
			GpuPost_Add_Overlay_Rect(x - 3.0f, y - 3.0f, x + 3.0f, y + 3.0f, r, g, b, 0.9f);
			return;
		}
		if (n->ToParent < 0) {
			GpuPost_Add_Overlay_Rect(x - 3.0f, y - 3.0f, x + 3.0f, y + 3.0f, 1.0f, 0.2f, 0.2f, 0.9f);
			return;
		}
		float const sx = 24.0f * float(VeinTree::DIR_DX[n->ToParent] - VeinTree::DIR_DY[n->ToParent]) * 0.7f;
		float const sy = 12.0f * float(VeinTree::DIR_DX[n->ToParent] + VeinTree::DIR_DY[n->ToParent]) * 0.7f;
		float const len = std::sqrt(sx * sx + sy * sy);
		float const ux = sx / len;
		float const uy = sy / len;
		float const tx = x + sx;
		float const ty = y + sy;
		GpuPost_Add_Overlay_Line(x, y, tx, ty, 0.6f, 1.0f, 0.95f, 0.2f, 0.95f, GPU_WEATHER_ALPHA);
		GpuPost_Add_Overlay_Line(tx, ty, tx - 5.0f * (ux + 0.5f * uy), ty - 5.0f * (uy - 0.5f * ux), 0.6f, 1.0f, 0.95f, 0.2f, 0.95f, GPU_WEATHER_ALPHA);
		GpuPost_Add_Overlay_Line(tx, ty, tx - 5.0f * (ux - 0.5f * uy), ty - 5.0f * (uy + 0.5f * ux), 0.6f, 1.0f, 0.95f, 0.2f, 0.95f, GPU_WEATHER_ALPHA);
	}

	int Tree_Max_Depth(void const * monster)
	{
		for (size_t i = 0; i < _Tree.Holes.size(); ++i) {
			if (_Tree.Holes[i] == monster) {
				return _Tree.Forest.Max_Depth(int(i));
			}
		}
		return 0;
	}

	struct DeadMark
	{
		void const * Id;
		float Clock0;
		int Serial;
		int MaxDepth;		// The deepest cell of its branch tree when it was first seen dead (0: no tree).
	};
	std::vector<DeadMark> _Dead;

	// The monster that claims this cell itself (the simulation's GrowthState, or, for veins and pit dummies, its 3x3 pit
	// footprint), a living one preferred, or null.
	VeinholeMonsterClass const * Vein_Claim(Cell const & cell, bool pit_ok)
	{
		int const index = Map_Cell_Index(cell);
		if (index < 0 || index >= Map_Cell_Count()) {
			return nullptr;
		}
		VeinholeMonsterClass const * dead_match = nullptr;
		for (int i = VeinholeMonsterClass::VeinholeMonsters.Count() - 1; i >= 0; --i) {
			VeinholeMonsterClass const * m = VeinholeMonsterClass::VeinholeMonsters[i];
			if (m != nullptr && ((m->GrowthState != nullptr && m->GrowthState[index])
				|| (pit_ok && std::abs(cell.X - m->CellID.X) <= 1 && std::abs(cell.Y - m->CellID.Y) <= 1))) {
				if (!m->IsDead) {
					return m;
				}
				if (dead_match == nullptr) {
					dead_match = m;
				}
			}
		}
		return dead_match;
	}

	// The monster whose patch this cell is drawn as part of, or null (an orphan): see veinowner.h.
	VeinholeMonsterClass const * Vein_Owner(Cell const & cell)
	{
		int const index = Map_Cell_Index(cell);
		if (index < 0 || index >= Map_Cell_Count()) {
			return nullptr;
		}
		OverlayType const ov = Map[cell].Overlay;
		bool const is_vein_or_dummy = (ov == OVERLAY_VEINS || ov == OVERLAY_VEINHOLE_DUMMY);
		VeinholeMonsterClass const * own = Vein_Claim(cell, is_vein_or_dummy);
		return VeinOwnerRule::Pick(own, ov == OVERLAY_VEINS,
			[&](int dx, int dy) -> VeinholeMonsterClass const * {
				return Vein_Claim(Cell(cell.X + dx, cell.Y + dy), false);
			},
			[](VeinholeMonsterClass const * m) { return m->IsDead != 0; });
	}

	uint64_t Tree_Signature(void)
	{
		uint64_t h = 1469598103934665603ull;
		auto mix = [&h](uint64_t v) { h = (h ^ v) * 1099511628211ull; };
		for (int i = VeinholeMonsterClass::VeinholeMonsters.Count() - 1; i >= 0; --i) {
			VeinholeMonsterClass const * m = VeinholeMonsterClass::VeinholeMonsters[i];
			if (m == nullptr) {
				continue;
			}
			mix(uint64_t(uintptr_t(m)));
			mix(m->IsDead ? 1u : 0u);
			mix(uint64_t(uint32_t(m->GrowthCount)));
			mix(uint64_t(uint32_t(m->VeinCount)));
			mix(m->GrowthQueue != nullptr ? uint64_t(uint32_t(m->GrowthQueue->Count())) : 0u);
		}
		return h;
	}

	// One tree per monster that has a patch, rooted at its own cell. A cell is in a hole's patch when it is a vein cell the
	// hole owns (Vein_Owner) or lies in the hole's 3x3 pit, which bridges the monster to the veins round it.
	void Tree_Rebuild(void)
	{
		_Tree.Forest.Clear();
		_Tree.Holes.clear();
		for (int i = VeinholeMonsterClass::VeinholeMonsters.Count() - 1; i >= 0; --i) {
			VeinholeMonsterClass const * m = VeinholeMonsterClass::VeinholeMonsters[i];
			if (m == nullptr || m->GrowthState == nullptr) {
				continue;
			}
			int const id = int(_Tree.Holes.size());
			_Tree.Holes.push_back(m);
			int const hx = m->CellID.X;
			int const hy = m->CellID.Y;
			_Tree.Forest.Add_Hole(id, hx, hy, [&](int x, int y) {
				if (x < 0 || y < 0 || x >= MAP_CELL_W || y >= MAP_CELL_H) {
					return false;
				}
				Cell const c(x, y);
				if (!Map.Is_Valid(c)) {
					return false;
				}
				if (std::abs(x - hx) <= 1 && std::abs(y - hy) <= 1) {
					return true;
				}
				return Map[c].Overlay == OVERLAY_VEINS && Vein_Owner(c) == m;
			});
		}
		_Tree.Dirty = false;
		_Tree.BuiltSerial = _Serial;
		_Tree.Signature = Tree_Signature();
	}

	// Once per rendered frame: rebuild if something asked for it and the throttle allows.
	void Tree_Refresh(void)
	{
		if (_Tree.RefreshedSerial == _Serial) {
			return;
		}
		_Tree.RefreshedSerial = _Serial;
		if (_Serial - _Tree.CheckedSerial >= GpuVeinLook::TREE_CHECK_FRAMES) {
			_Tree.CheckedSerial = _Serial;
			if (Tree_Signature() != _Tree.Signature) {
				_Tree.Dirty = true;
			}
		}
		if (_Tree.Dirty && _Serial - _Tree.BuiltSerial >= GpuVeinLook::TREE_REBUILD_FRAMES) {
			Tree_Rebuild();
		}
	}

	// How far into its death the monster is, game frames since this render side first saw it dead; max_depth gets the deepest
	// cell its tree had then.
	float Dead_Age(VeinholeMonsterClass const * m, int & max_depth)
	{
		for (DeadMark & d : _Dead) {
			if (d.Id == m) {
				d.Serial = _Serial;
				max_depth = d.MaxDepth;
				return _Clock - d.Clock0;
			}
		}
		max_depth = Tree_Max_Depth(m);
		_Dead.push_back({ m, _Clock, _Serial, max_depth });
		_Tree.Dirty = true;
		return 0.0f;
	}

	// Was the point inside last frame's view? Never across a zoom step: the view then shows cells it did not show before.
	bool Was_Visible(int px, int py)
	{
		if (!_HavePrevTac || _TacW != _PrevTacW || _TacH != _PrevTacH) {
			return false;
		}
		int const x = px + (_TacX - _PrevTacX);		// Where it was drawn last frame.
		int const y = py + (_TacY - _PrevTacY);
		int const margin = 24;
		return x >= margin && y >= margin && x < _PrevTacW - margin && y < _PrevTacH - margin;
	}

	bool Has_Live_Neighbour(int cx, int cy)
	{
		static int const dx[4] = { 1, -1, 0, 0 };
		static int const dy[4] = { 0, 0, 1, -1 };
		for (int i = 0; i < 4; ++i) {
			auto it = _VeinCells.find(Vein_Key(cx + dx[i], cy + dy[i]));
			if (it != _VeinCells.end() && !it->second.Ghost && it->second.LastSerial >= _Serial - 2) {
				return true;
			}
		}
		return false;
	}

	// p0 carries the crest phase (0 .. 2pi) plus 8 x (the 16-way screen direction away from the hole, 16: none, + 17 x the crest
	// strength 0 .. 15, 0: no crest).
	// p2 carries wither (0..255) * 8 + agitation (0..7) + ramp (0..20, plus WARP_FLAG to lay the image onto the slope) * 2048
	// for GPU slope-conforming depth.
	void Pack_Vein(float phase, int dir16, int flowq, float scale, float fade, float wither, float agit, int ramp, float & p0, float & p1, float & p2)
	{
		int const sq = int(std::clamp(scale, 0.0f, 1.0f) * 255.0f + 0.5f);
		int const fq = int(std::clamp(fade, 0.0f, 1.0f) * 255.0f + 0.5f);
		int const wq = int(std::clamp(wither, 0.0f, 1.0f) * 255.0f + 0.5f);
		int const aq = int(std::clamp(agit, 0.0f, 1.0f) * GpuVeinLook::AGIT_STEPS + 0.5f);
		int const rq = std::clamp(ramp & ~VeinRampLook::WARP_FLAG, 0, 20) | (ramp & VeinRampLook::WARP_FLAG);
		p0 = phase + 8.0f * float(dir16 + 17 * flowq);
		p1 = float(sq * 256 + fq);
		p2 = float(wq * 8 + std::min(aq, 7) + rq * 2048);
	}
}


/*
**	Vein cells. Everything is decided when the cell is drawn: the throb phase from smooth noise
**	over the cell position, growth from changes of the cell's overlay data seen while it stays
**	on screen, wither from the owner's IsDead (the patch from the simulation's GrowthState, read
**	only), agitation from
**	IsAnimAttached (the vein-attack animation Trigger_Veins attaches while a unit stands in the
**	veins). The cell's real state is never touched: a cell that appears or changes is animated
**	after the fact, over GROW_SECONDS, from the moment the render side first sees the change.
*/
static bool Read_Vein(CellClass const & cell, int point_x, int point_y, int zadjust, int brightness, int ramp, int vein_data, Veins3D::Motion * model)
{
	if (!SpriteFx_Active() || cell.IsFogged) {
		return false;
	}
	Ensure_Frame();
	Read_Settings();
	bool const use_tree = true;
	Tree_Refresh();
	int const cx = cell.CellID.X;
	int const cy = cell.CellID.Y;
	int const data = (vein_data >= 0) ? vein_data : int(cell.OverlayData);
	VeinholeMonsterClass const * owner = Vein_Owner(cell.CellID);
	bool const orphan = (owner == nullptr);
	bool const dead = (owner != nullptr && owner->IsDead);
	int const key = Vein_Key(cx, cy);
	auto it = _VeinCells.find(key);

	// The cell's place in its hole's branch tree (none: an orphan, or a cell the tree does not reach).
	VeinTree::Node const * tree_node = nullptr;
	if (use_tree && owner != nullptr) {
		VeinTree::Node const * n = _Tree.Forest.Find(cx, cy);
		if (n != nullptr && size_t(n->Hole) < _Tree.Holes.size() && _Tree.Holes[size_t(n->Hole)] == owner) {
			tree_node = n;
		}
	}

	// Wither: every cell of a destroyed veinhole's patch darkens as the patch dies; orphaned veins wither dead immediately.
	// With the flow on, the wither of a cell in the tree starts later the nearer it is to the hole (retraction from the tips).
	float patch_wither = 0.0f;
	if (orphan) {
		patch_wither = 1.0f;
	} else if (dead) {
		float const total = GpuVeinLook::WITHER_RAMP * GpuFoliageLook::GAME_FPS;
		int dead_max_depth = 0;
		float const age = Dead_Age(owner, dead_max_depth);
		int const depth = (tree_node != nullptr) ? tree_node->Depth : ((it != _VeinCells.end()) ? it->second.TreeDepth : -1);
		float delay = 0.0f;
		float ramp_frames = total;
		if (depth >= 0 && dead_max_depth > 0) {
			float const nearness = 1.0f - std::clamp(float(depth) / float(dead_max_depth), 0.0f, 1.0f);
			delay = nearness * GpuVeinLook::RETRACT_SHARE * total;
			ramp_frames = total * (1.0f - GpuVeinLook::RETRACT_SHARE);
		}
		patch_wither = GpuVeinLook::WITHER_LEVEL * Smooth(0.0f, 1.0f, (age - delay) / ramp_frames);
	}

	// The eight dummies sit a level above the true pit floor. When the hole dies the actual ramps take
	// their place immediately. A fade of the old lip here would suspend eight flat tiles over the new slopes.
	bool const rim = model != nullptr && model->Rim != 0;
	bool const continuous = (it != _VeinCells.end()) && !it->second.Ghost && (_Serial - it->second.LastSerial <= 2)
		&& (it->second.Style != -1 || rim);
	if (it == _VeinCells.end()) {
		VeinCell e;
		e.Data = data;
		e.AgitClock = _Clock;
		if (Was_Visible(point_x, point_y) && Has_Live_Neighbour(cx, cy)) {
			e.ChangeClock = _Clock;
			e.Style = 1;
		}
		it = _VeinCells.emplace(key, e).first;
	} else if (!continuous) {
		it->second.Data = data;
		it->second.ChangeClock = -1.0e9f;
		it->second.Style = 0;
		it->second.Feed = -1;
		it->second.Phase = {};
		it->second.AgitClock = _Clock;
		it->second.Ghost = false;
	} else if (it->second.Data != data) {
		// Any new picture (grown, thickened, thinned, or a neighbour's change picking another variant) shows at once under
		// the old one, which fades out over it.
		it->second.Style = model != nullptr ? 1 : 0;
		if (!rim && _VeinFades.size() < VEIN_FADES_MAX) {
			VeinCell const & old = it->second;
			_VeinFades.push_back({ cx, cy, old.Data, old.PointX, old.PointY, old.TacX, old.TacY, old.ZAdjust, old.Brightness, old.Ramp, _Clock, patch_wither,
				old.Feed >= 0 ? old.Feed : Vein_Feed(cx, cy, old, tree_node ? tree_node->ToParent : -1, false), old.Shown, Vein_End_Phase(old) });
		}
		it->second.ChangeClock = _Clock;
		it->second.Feed = -1;
		it->second.Data = data;
	}
	VeinCell & e = it->second;
	if (rim) {
		e.Style = -1;
	} else if (model && e.Style == 1 && e.Feed < 0) {
		e.TreeDepth = tree_node ? tree_node->Depth : -1;
		e.Feed = Vein_Feed(cx, cy, e, tree_node ? tree_node->ToParent : -1, true);
		e.ChangeClock = _Clock;
	}
	e.LastSerial = _Serial;
	e.PointX = point_x;
	e.PointY = point_y;
	e.TacX = _TacX;
	e.TacY = _TacY;
	e.ZAdjust = zadjust;
	e.Brightness = brightness;
	e.Ramp = ramp;
	if (use_tree && owner != nullptr) {
		if (tree_node != nullptr) {
			e.TreeDepth = tree_node->Depth;
			e.TreeMiss = false;
		} else if (!e.TreeMiss) {
			e.TreeMiss = true;
			_Tree.Dirty = true;
		}
	}

	// Writhe phase per cell, from smooth noise over the map; the throb reads its own noise per pixel in the shader.
	float const nx = float(cx) / GpuVeinLook::THROB_CELLS;
	float const ny = float(cy) / GpuVeinLook::THROB_CELLS;
	int const ix = int(std::floor(nx));
	int const iy = int(std::floor(ny));
	float const fx = Smooth(0.0f, 1.0f, nx - float(ix));
	float const fy = Smooth(0.0f, 1.0f, ny - float(iy));
	float const top = Hash01(ix, iy) + (Hash01(ix + 1, iy) - Hash01(ix, iy)) * fx;
	float const bot = Hash01(ix, iy + 1) + (Hash01(ix + 1, iy + 1) - Hash01(ix, iy + 1)) * fx;
	float phase = model != nullptr ? 0.0f : (top + (bot - top) * fy) * TWO_PI;
	int dir16 = 16;
	int flowq = 0;
	if ((model == nullptr || _FlowOn) && tree_node != nullptr && tree_node->ToParent >= 0) {
		// The crest runs along the tree: phase from the path length from the hole, direction away from the parent, strength
		// from the subtree below (a trunk carries the flow, a tip flickers).
		dir16 = VeinTree::Screen_Dir16(-VeinTree::DIR_DX[tree_node->ToParent], -VeinTree::DIR_DY[tree_node->ToParent]);
		if (_FlowOn) {
			phase = std::fmod(tree_node->Reach * GpuVeinLook::FLOW_RAD_PER_PX, TWO_PI);
			float const size_k = std::clamp(std::log2(float(tree_node->Subtree)) / std::log2(GpuVeinLook::FLOW_TRUNK_CELLS), 0.0f, 1.0f);
			float const strength = GpuVeinLook::FLOW_TIP + (1.0f - GpuVeinLook::FLOW_TIP) * size_k;
			flowq = std::clamp(int(strength * 15.0f + 0.5f), 1, 15);
		}
	}
	if (_TreeDebug > 0 && owner != nullptr) {
		Draw_Tree_Debug(point_x, point_y, tree_node);
	}

	// Growth: a new cell fades in over GROW_SECONDS after it appeared; it is never scaled (a smaller cell opens seams).
	float const scale = 1.0f;
	float fade = 1.0f;
	float const frames = GpuVeinLook::GROW_SECONDS * GpuFoliageLook::GAME_FPS;
	float const age = (_Clock - e.ChangeClock) / frames;
	if (e.Style == 1 && age >= 0.0f && age < 1.0f) {
		fade = GpuVeinLook::APPEAR_FADE + (1.0f - GpuVeinLook::APPEAR_FADE) * Smooth(0.0f, 1.0f, age);
	}
	float const wither = patch_wither;

	// Agitation: the vein-attack animation is alive on this cell (a unit is being hurt there). Orphaned veins stay still.
	float const dc = (_Clock >= e.AgitClock && _Clock - e.AgitClock < 120.0f) ? (_Clock - e.AgitClock) : 0.0f;
	e.AgitClock = _Clock;
	float const target = (!orphan && cell.IsAnimAttached) ? 1.0f : 0.0f;
	float & agitation = e.Phase.Agitation;
	agitation = orphan ? 0.0f : (agitation + (target - agitation) * (1.0f - std::exp(-dc / 3.0f)));

	e.Shown = model ? fade : 1.0f;
	if (model != nullptr) {
		model->Feed = std::max(0, e.Feed);
		model->Growth = fade;
		e.Phase.Extra += 1.5f * agitation * (dc / GpuFoliageLook::GAME_FPS);
		e.Phase.Wither = wither;
		e.Phase.Flow = flowq > 0 ? phase + 8.0f * float(dir16 + 17 * flowq) : 0.0f;
		model->Extra = e.Phase.Extra;
		model->Flow = e.Phase.Flow;
		model->Wither = wither;
		model->Agitation = agitation;
		return true;
	}
	float p0, p1, p2;
	Pack_Vein(phase, dir16, flowq, scale, fade, wither, agitation, ramp, p0, p1, p2);
	GpuSprite_Set_Fx(GPU_FX_VEIN, p0, p1, p2);
	return true;
}


bool SpriteFx_Tag_Vein(CellClass const & cell, int point_x, int point_y, int zadjust, int brightness, int ramp, int vein_data)
{
	return Read_Vein(cell, point_x, point_y, zadjust, brightness, ramp, vein_data, nullptr);
}


bool Veins3D::Read_Motion(CellClass const & cell, int x, int y, int z, int brightness, int ramp, int frame, Motion & motion)
{
	return Read_Vein(cell, x, y, z, brightness, ramp, frame, &motion);
}


int SpriteFx_Vein_Ghosts(SpriteFxVeinGhost * out, int max_count)
{
	if (_VeinCells.empty() || out == nullptr || max_count <= 0 || !SpriteFx_Active()) {
		return 0;
	}
	Ensure_Frame();
	int n = 0;
	float const frames = std::max(Vein_Fade_Frames(), 0.001f);
	for (size_t i = 0; i < _VeinFades.size();) {
		VeinFade const & f = _VeinFades[i];
		float const u = (_Clock - f.Start) / frames;
		if (u >= 1.0f || u < 0.0f) {
			_VeinFades[i] = _VeinFades.back();
			_VeinFades.pop_back();
			continue;
		}
		Cell const c(f.CellX, f.CellY);
		if (n < max_count && Map.Is_Valid(c) && !Map[c].IsFogged && !Map.Is_Shrouded_Apparent(c.As_Coord())) {
			SpriteFxVeinGhost & g = out[n++];
			g.CellX = f.CellX;
			g.CellY = f.CellY;
			g.Data = f.Data;
			g.PointX = f.PointX + (f.TacX - _TacX);
			g.PointY = f.PointY + (f.TacY - _TacY);
			g.ZAdjust = f.ZAdjust;
			g.Brightness = f.Brightness;
			g.Ramp = f.Ramp;
			g.Progress = u;
			g.Wither = f.Wither;
			g.Feed = f.Feed;
			g.Growth = f.Shown;
			g.Phase = f.Phase;
		}
		++i;
	}
	for (auto it = _VeinCells.begin(); it != _VeinCells.end();) {
		VeinCell & e = it->second;
		int const cx = it->first & 0xFFFF;
		int const cy = it->first >> 16;
		bool erase = false;
		if (!e.Ghost && e.LastSerial == _Serial - 1) {
			// Drawn last frame, not yet this one. If the simulation has removed the veins from the cell and the cell is
			// still on screen (not scrolled away), and not under shroud or fog, it withers out.
			Cell const c(cx, cy);
			if (Map.Is_Valid(c)) {
				CellClass const & cc = Map[c];
				int const x = e.PointX + (e.TacX - _TacX);
				int const y = e.PointY + (e.TacY - _TacY);
				bool const inside = x >= 0 && y >= 0 && x < TacticalRect.Width && y < TacticalRect.Height;
				bool const gone = (cc.Overlay != OVERLAY_VEINS)
					&& (cc.Overlay != OVERLAY_VEINHOLE_DUMMY || cc.Get_Veinhole_Dummy_Vein_Data() < 0);
				if (inside && gone && !cc.IsFogged && !Map.Is_Shrouded_Apparent(c.As_Coord()) && e.Style != -1) {
					if (e.Feed < 0) {
						e.Feed = Vein_Feed(cx, cy, e, SpriteFx_Vein_To_Parent(cx, cy), false);
					}
					e.Ghost = true;
					e.GhostStart = _Clock;
					e.Phase = Vein_End_Phase(e);
					_Tree.Dirty = true;
				}
			}
		}
		if (e.Ghost) {
			float const u = (_Clock - e.GhostStart) / frames;
			if (u >= 1.0f || u < 0.0f) {
				erase = true;
			} else if (n < max_count) {
				SpriteFxVeinGhost & g = out[n++];
				g.CellX = cx;
				g.CellY = cy;
				g.Data = e.Data;
				g.PointX = e.PointX + (e.TacX - _TacX);
				g.PointY = e.PointY + (e.TacY - _TacY);
				g.ZAdjust = e.ZAdjust;
				g.Brightness = e.Brightness;
				g.Ramp = e.Ramp;
				g.Progress = u;
				g.Wither = -1.0f;
				g.Feed = e.Feed;
				g.Growth = e.Shown;
				g.Phase = e.Phase;
			}
		} else if (e.LastSerial < _Serial - 1800) {
			erase = true;
		}
		if (erase) {
			it = _VeinCells.erase(it);
		} else {
			++it;
		}
	}
	for (size_t i = 0; i < _Dead.size();) {
		if (_Dead[i].Serial < _Serial - 1800) {
			_Dead.erase(_Dead.begin() + std::ptrdiff_t(i));
		} else {
			++i;
		}
	}
	return n;
}


bool SpriteFx_Tag_Vein_Ghost(SpriteFxVeinGhost const & g)
{
	if (!SpriteFx_Active()) {
		return false;
	}
	Ensure_Frame();
	float const u = Smooth(0.0f, 1.0f, g.Progress);
	float const scale = 1.0f;
	float const fade = 1.0f - u;
	// A removed cell withers as it goes; the old picture of a changed cell keeps the look the cell has.
	float const wither = (g.Wither < 0.0f) ? 0.35f + 0.65f * u : g.Wither;
	float p0, p1, p2;
	Pack_Vein(0.0f, 16, 0, scale, fade, wither, 0.0f, g.Ramp, p0, p1, p2);
	GpuSprite_Set_Fx(GPU_FX_VEIN, p0, p1, p2);
	return true;
}


int SpriteFx_Vein_To_Parent(int cx, int cy)
{
	VeinTree::Node const * n = _Tree.Forest.Find(cx, cy);
	return (n != nullptr) ? n->ToParent : -1;
}


namespace
{
	struct HoleState
	{
		void const * Id;
		float Phase;			// Breath phase, radians, integrated over game time.
		float Clock;
		float Excite;			// 0 .. 1, set by a hit or a gas puff, decays over EXCITE_SECONDS.
		int LastTimer;
		bool LastPuff;
		int Serial;
	};
	std::vector<HoleState> _Holes;
}


/*
**	The veinhole monster's sprite swells slowly (breathing), quicker and deeper for
**	EXCITE_SECONDS after the simulation has hurt it (its LogicTimer is restarted) or it releases
**	gas (IsToPuffGas rises). Both are read from the monster when it is drawn, never written.
**	Not while it is under fog (the monster draws its shut mouth there).
*/
bool Veins3D::Breath(VeinholeMonsterClass const & m, float & phase, float & excitement)
{
	if (!SpriteFx_Active() || m.IsDead || Map[m.CellID.As_Coord()].IsFogged) {
		return false;
	}
	Ensure_Frame();
	HoleState * h = nullptr;
	for (HoleState & s : _Holes) {
		if (s.Id == &m) {
			h = &s;
			break;
		}
	}
	int const timer = m.LogicTimer.Value();
	if (_Holes.size() > 64) {
		_Holes.erase(std::remove_if(_Holes.begin(), _Holes.end(), [](HoleState const & s) { return s.Serial < _Serial - 1800; }), _Holes.end());
		h = nullptr;
		for (HoleState & s : _Holes) {
			if (s.Id == &m) { h = &s; break; }
		}
	}
	if (h == nullptr) {
		HoleState s;
		s.Id = &m;
		s.Phase = Hash01(m.CellID.X, m.CellID.Y) * TWO_PI;
		s.Clock = _Clock;
		s.Excite = 0.0f;
		s.LastTimer = timer;
		s.LastPuff = m.IsToPuffGas;
		s.Serial = _Serial;
		_Holes.push_back(s);
		h = &_Holes.back();
	}
	float const dc = (_Clock >= h->Clock && _Clock - h->Clock < 120.0f) ? (_Clock - h->Clock) : 0.0f;
	h->Clock = _Clock;
	h->Serial = _Serial;
	if (timer > h->LastTimer + 20 || (h->LastTimer == 0 && timer > 0)) {
		h->Excite = 1.0f;		// Hurt: the simulation restarted its alert timer.
	}
	if (m.IsToPuffGas && !h->LastPuff) {
		h->Excite = 1.0f;		// A gas cloud was just released.
	}
	h->LastTimer = timer;
	h->LastPuff = m.IsToPuffGas;
	h->Excite = std::max(0.0f, h->Excite - dc / (GpuVeinLook::EXCITE_SECONDS * GpuFoliageLook::GAME_FPS));
	float const ex = Smooth(0.0f, 1.0f, h->Excite);
	float const rate = TWO_PI / (GpuVeinLook::BREATH_PERIOD * GpuFoliageLook::GAME_FPS);
	h->Phase = std::fmod(h->Phase + dc * rate * (1.0f + (GpuVeinLook::EXCITE_SPEED - 1.0f) * ex), TWO_PI);
	phase = h->Phase;
	excitement = ex;
	return true;
}


bool SpriteFx_Tag_Veinhole(VeinholeMonsterClass const & m)
{
	float phase, ex;
	if (!Veins3D::Breath(m, phase, ex)) {
		return false;
	}
	int active_dummy = 0;
	for (int dy = -1; dy <= 1; ++dy) {
		for (int dx = -1; dx <= 1; ++dx) {
			if (dx == 0 && dy == 0) {
				continue;
			}
			Cell const nc(m.CellID.X + dx, m.CellID.Y + dy);
			if (Map.In_Radar(nc) && Map[nc].Get_Veinhole_Dummy_Vein_Data() >= 0) {
				++active_dummy;
			}
		}
	}
	float const vein_share = std::clamp(float(active_dummy) / 8.0f, 0.0f, 1.0f);
	GpuSprite_Set_Fx(GPU_FX_VEINHOLE, phase, ex, vein_share);
	return true;
}


// The Floater's voxel carries a per-creature phase and the discharge level (ShaderFX::Floater_Discharge), both read only.
bool SpriteFx_Tag_Floater(UnitClass const & unit)
{
	if (!SpriteFx_Active()) {
		return false;
	}
	Ensure_Frame();
	float const phase = Hash01(unit.ID, 4242) * TWO_PI;
	GpuSprite_Set_Fx(GPU_FX_FLOATER, phase, ShaderFX::Floater_Discharge(unit.ID), 0.0f);
	return true;
}


// The Fiend carries a per-creature glint phase and the attack flare (ShaderFX::Fiend_Flare), both read only.
bool SpriteFx_Tag_Fiend(InfantryClass const & dog)
{
	if (!SpriteFx_Active()) {
		return false;
	}
	Ensure_Frame();
	float const phase = Hash01(dog.ID, 7311) * TWO_PI;
	GpuSprite_Set_Fx(GPU_FX_FIEND, phase, ShaderFX::Fiend_Flare(dog.ID), 0.0f);
	return true;
}


// A visceroid's body is liquid goo: a per-creature phase and its size class (the adult is larger and slower to ripple).
bool SpriteFx_Tag_Visceroid(UnitClass const & unit)
{
	if (!SpriteFx_Active()) {
		return false;
	}
	Ensure_Frame();
	float const phase = Hash01(unit.ID, 9157) * TWO_PI;
	GpuSprite_Set_Fx(GPU_FX_GOO, phase, (unit.Class != nullptr && unit.Class->IsLargeVisceroid) ? 1.0f : 0.0f,
		(AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED) ? 1.0f : 0.0f);
	return true;
}


// A horde unit's contaminated look: a per-unit phase so a crowd does not pulse in step.
bool SpriteFx_Tag_Horde(ObjectClass const & object)
{
	if (!SpriteFx_Active()) {
		return false;
	}
	float tint = GpuHordeLook::TINT;
	float glow = GpuHordeLook::GLOW;
	Horde::Look(tint, glow);
	Ensure_Frame();
	GpuSprite_Set_Fx(GPU_FX_TIBERIUM, Hash01(object.ID, 4271) * TWO_PI, tint, glow);
	return true;
}


// The radar dishes by animation name, both theatres (the theatre picks the SHP, not the animation).
bool SpriteFx_Anim_Blends_Frames(AnimTypeClass const & type)
{
	if (!SpriteFx_Active()) {
		return false;
	}
	static char const * const names[] = { "GARADR_A", "GARADR_AD", "NARADR_A", "NARADR_AD" };
	for (char const * name : names) {
		if (stricmp(type.IniName, name) == 0) {
			return true;
		}
	}
	return false;
}


bool SpriteFx_Tag_Frame_Blend(float opacity)
{
	if (!SpriteFx_Active() || opacity <= 0.0f) {
		return false;
	}
	Ensure_Frame();
	GpuSprite_Set_Fx(GPU_FX_FRAME_BLEND, 0.0f, std::clamp(opacity, 0.0f, 1.0f), 0.0f);
	return true;
}


bool SpriteFx_Tag_Frame_Fade(float share, ShapeSet const & shapes, int next_frame)
{
	if (!SpriteFx_Active() || share <= 0.0f || next_frame < 0 || next_frame >= shapes.Get_Count()) {
		return false;
	}
	Ensure_Frame();
	GpuSprite_Set_Fx(GPU_FX_FRAME_FADE, float(next_frame), std::clamp(share, 0.0f, 1.0f), 0.0f);
	return true;
}


/*
 * The GDI Tech Center dome (GATECH). The body frame and the dome animation both carry the glass; the dome
 * region is found from the animation's own pixels laid over the body frame, never from a fixed rectangle.
 */
namespace
{
	struct DomeFit
	{
		unsigned char const * Data = nullptr;
		int RX = 0, RY = 0, RW = 0, RH = 0;
		ShapeSet const * Anim = nullptr;
		bool Valid = false;
		float Cx = 0.0f, Cy = 0.0f, Rx = 0.0f, Ry = 0.0f;
	};
	std::unordered_map<uint64_t, DomeFit> _DomeFits;

	struct DomeLight { float Level; double Time; };
	std::unordered_map<int, DomeLight> _DomeLights;

	bool Is_Dome_Building(BuildingClass const & b)
	{
		return b.Class != nullptr && stricmp(b.Class->IniName, "GATECH") == 0;
	}

	ShapeSet const * Dome_Anim_Shape(BuildingClass const & b, bool damaged = false)
	{
		char const * name = damaged ? b.Class->AnimData[BANIM_ACTIVE_ONE].AnimDamaged : b.Class->AnimData[BANIM_ACTIVE_ONE].Anim;
		if (name[0] == '\0') {
			return nullptr;
		}
		AnimType const type = AnimTypeClass::From_Name(name);
		if (type == ANIM_NONE) {
			return nullptr;
		}
		return static_cast<ShapeSet const *>(AnimTypes[type]->Get_Image_Data());
	}

	// Interior light 0 .. 1: eased over half a second to off while the structure is dark (unpowered, off, EMP).
	float Dome_Level(BuildingClass const & b)
	{
		double const now = RenderInterp::Game_Seconds();
		float const target = b.Lights_Dark() ? 0.0f : 1.0f;
		auto it = _DomeLights.find(b.ID);
		if (it == _DomeLights.end()) {
			if (_DomeLights.size() > 256) {
				_DomeLights.clear();
			}
			it = _DomeLights.emplace(b.ID, DomeLight{ target, now }).first;
		}
		DomeLight & st = it->second;
		float const step = float(std::clamp(now - st.Time, 0.0, 0.1)) * 2.0f;
		st.Time = now;
		st.Level = (st.Level < target) ? std::min(target, st.Level + step) : std::max(target, st.Level - step);
		return st.Level;
	}

	// The glass of one body frame: the ellipse round its house-ramp pixels that lie under the animation's pixels.
	DomeFit const & Dome_Fit(BuildingClass const & b, ShapeSet const * body, int frame, ShapeSet const * anim)
	{
		uint64_t const key = (uint64_t(uintptr_t(body)) << 20) ^ uint64_t(unsigned(frame));
		DomeFit & fit = _DomeFits[key];
		Rect const rect = body->Get_Rect(frame);
		unsigned char const * data = static_cast<unsigned char const *>(body->Get_Data(frame));
		if (fit.Data == data && fit.Anim == anim && fit.RX == rect.X && fit.RY == rect.Y && fit.RW == rect.Width && fit.RH == rect.Height) {
			return fit;
		}
		fit = DomeFit();
		fit.Data = data;
		fit.Anim = anim;
		fit.RX = rect.X;
		fit.RY = rect.Y;
		fit.RW = rect.Width;
		fit.RH = rect.Height;

		int const SPAN = 512;
		std::vector<unsigned char> cover(size_t(SPAN) * size_t(SPAN), 0);
		std::vector<unsigned char> pix;
		int w = 0, h = 0, ox = 0, oy = 0;
		Point2D const loc = b.Class->AnimData[BANIM_ACTIVE_ONE].Location;
		for (int f = 0; f < anim->Get_Count(); f++) {
			if (!Structure_Frame_Indices(anim, f, pix, w, h, ox, oy)) {
				continue;
			}
			for (int y = 0; y < h; y++) {
				for (int x = 0; x < w; x++) {
					int const cx = ox + x + loc.X + SPAN / 2;
					int const cy = oy + y + loc.Y + SPAN / 2;
					if (pix[size_t(y) * size_t(w) + size_t(x)] != 0 && cx >= 0 && cy >= 0 && cx < SPAN && cy < SPAN) {
						cover[size_t(cy) * size_t(SPAN) + size_t(cx)] = 1;
					}
				}
			}
		}
		if (!Structure_Frame_Indices(body, frame, pix, w, h, ox, oy)) {
			return fit;
		}
		int x0 = w, x1 = -1, y0 = h, y1 = -1, count = 0;
		for (int y = 0; y < h; y++) {
			for (int x = 0; x < w; x++) {
				unsigned char const v = pix[size_t(y) * size_t(w) + size_t(x)];
				int const cx = ox + x + SPAN / 2;
				int const cy = oy + y + SPAN / 2;
				if (v < 16 || v > 31 || cx < 0 || cy < 0 || cx >= SPAN || cy >= SPAN || !cover[size_t(cy) * size_t(SPAN) + size_t(cx)]) {
					continue;
				}
				x0 = std::min(x0, x);
				x1 = std::max(x1, x);
				y0 = std::min(y0, y);
				y1 = std::max(y1, y);
				count++;
			}
		}
		if (count < 150) {
			return fit;
		}
		fit.Valid = true;
		fit.Cx = float(x0 + x1 + 1) * 0.5f;
		fit.Cy = float(y0 + y1 + 1) * 0.5f;
		fit.Rx = float(x1 - x0 + 1) * 0.5f;
		fit.Ry = float(y1 - y0 + 1) * 0.5f;
		return fit;
	}

	float Pack16(float a, float b)
	{
		return float(int(a * 16.0f + 0.5f) + 4096 * int(b * 16.0f + 0.5f));
	}
}

bool SpriteFx_Tag_Dome(BuildingClass const & b, ShapeSet const * body, int frame)
{
	if (!SpriteFx_Active() || body == nullptr || !Is_Dome_Building(b) || b.BState == BSTATE_CONSTRUCTION || b.TranslucencyLevel > 0) {
		return false;
	}
	if (body != static_cast<ShapeSet const *>(b.Class->Get_Image_Data()) || frame < 0 || frame >= body->Get_Count()) {
		return false;
	}
	ShapeSet const * anim = Dome_Anim_Shape(b);
	if (anim == nullptr) {
		return false;
	}
	DomeFit const & fit = Dome_Fit(b, body, frame, anim);
	if (!fit.Valid) {
		return false;
	}
	Ensure_Frame();
	GpuSprite_Set_Fx(GPU_FX_DOME, Pack16(fit.Cx, fit.Cy), Pack16(fit.Rx * 0.92f, fit.Ry * 0.92f), Dome_Level(b));
	return true;
}

bool SpriteFx_Tag_Fire(float phase, float strength, float seed, bool reduced)
{
	if (!SpriteFx_Active() || strength <= 0.0f) {
		return false;
	}
	Ensure_Frame();
	// The explosion kind with progress above 1: p0 = 2 + phase, the seed's upper half flags Reduce flashes.
	GpuSprite_Set_Fx(GPU_FX_EXPLOSION, 2.0f + std::clamp(phase, 0.0f, 1.0f), std::clamp(strength, 0.0f, 1.0f), std::clamp(seed, 0.0f, 0.49f) + (reduced ? 0.5f : 0.0f));
	return true;
}


bool SpriteFx_Tag_Dome_Anim(BuildingClass const & b, ShapeSet const * anim_shape)
{
	if (!SpriteFx_Active() || anim_shape == nullptr || !Is_Dome_Building(b) || b.TranslucencyLevel > 0
		|| (anim_shape != Dome_Anim_Shape(b) && anim_shape != Dome_Anim_Shape(b, true))) {
		return false;
	}
	Ensure_Frame();
	GpuSprite_Set_Fx(GPU_FX_DOME, 0.0f, 0.0f, Dome_Level(b));
	return true;
}


bool SpriteFx_Tag_Explosion(float progress, float strength, float seed)
{
	if (!SpriteFx_Active() || strength <= 0.0f) {
		return false;
	}
	Ensure_Frame();
	GpuSprite_Set_Fx(GPU_FX_EXPLOSION, std::clamp(progress, 0.0f, 1.0f), std::clamp(strength, 0.0f, 1.0f), std::clamp(seed, 0.0f, 1.0f));
	return true;
}


// ------------------------------------------------------------------------------------------
// 11. Tiberium flora
// ------------------------------------------------------------------------------------------

extern PaletteClass IsoTilePalette;

namespace
{
	struct FloraSlot
	{
		void const * Image = nullptr;
		int Palette = -1;
		bool Done = false;
		bool Is = false;
		SpriteFxFlora Info = {};
	};
	std::vector<FloraSlot> _Flora;
	int _FloraCount = -1;
	void const * _FloraRules = nullptr;

	// Does the theatre palette carry the Tiberium green ramp at 208 .. 219? ISOTEM does; ISOSNO has a tan ramp there.
	bool Iso_Has_Green_Ramp(void)
	{
		for (int i = 208; i <= 219; i++) {
			RGBClass const & c = IsoTilePalette[i];
			if (c.Get_Green() < c.Get_Red() + 24 || c.Get_Green() < c.Get_Blue() + 24) {
				return false;
			}
		}
		return true;
	}

	// The crystal weight of palette index v in mask family m: 1, GpuFloraLook::PALE or 0. Fx_Flora_Mask in fs_gpusprite.sc is the same rule.
	float Flora_Index_Weight(int m, int v)
	{
		switch (m) {
			case 1:		// Unit palette through a Tiberium colour scheme, as the Tiberium overlays: the remap ramp; the whitest greys.
				if (v >= 16 && v <= 31) return 1.0f;
				return (v >= 32 && v <= 36) ? GpuFloraLook::PALE : 0.0f;
			case 2:		// Theatre palette: the green ramp; the light ends of the three pale ramps.
				if (v >= 208 && v <= 219) return 1.0f;
				return ((v >= 96 && v <= 103) || (v >= 144 && v <= 151) || (v >= 160 && v <= 167)) ? GpuFloraLook::PALE : 0.0f;
			case 3:		// Unit palette as it is (the spawners): the green ramp (spores) and the blue-violet ramp (crystals).
				return ((v >= 168 && v <= 175) || (v >= 192 && v <= 199)) ? 1.0f : 0.0f;
			default:
				return 0.0f;
		}
	}

	/*
	**	A terrain type is Tiberium flora when it is a mutated tree (TiberiumFloraStage), spawns Tiberium (SpawnsTiberium),
	**	or, drawn in a theatre palette that has the Tiberium green ramp, it does not burn, animate, float or hold a veinhole
	**	and its art shows at least MIN_PX green crystal pixels, or MIN_PX pale crystal tips on a body at least BLUE_POD
	**	on the blue ramp (the Fona plants; trees burn, and rocks, boxes and walls show neither). Nothing depends on a name.
	*/
	bool Flora_Describe(TerrainTypeClass const & type, ShapeSet const * shapes, SpriteFxFlora & out)
	{
		int mask = 0;
		if (TiberiumFlora::Stage(&type) > 0) {
			mask = 1;
		} else if (type.IsTiberiumSpawn) {
			mask = 3;
		} else if (!type.IsFlammable && !type.IsAnimated && !type.IsWaterBased && !type.IsVeinhole && Iso_Has_Green_Ramp()) {
			mask = 2;
		} else {
			return false;
		}
		std::vector<unsigned char> pix;
		int w = 0, h = 0, ox = 0, oy = 0;
		if (shapes == nullptr || !Structure_Frame_Indices(shapes, 0, pix, w, h, ox, oy)) {
			return false;
		}
		float total = 0.0f, green = 0.0f, sx = 0.0f, sy = 0.0f;
		int opaque = 0, green_px = 0, pale_px = 0, blue_px = 0, bark_px = 0;
		for (int y = 0; y < h; y++) {
			for (int x = 0; x < w; x++) {
				int const v = pix[size_t(y) * size_t(w) + size_t(x)];
				if (v == 0) {
					continue;
				}
				opaque++;
				if (v <= 15) {
					blue_px++;
				}
				if (v >= 32 && v <= 47) {
					bark_px++;
				}
				float const k = Flora_Index_Weight(mask, v);
				if (k <= 0.0f) {
					continue;
				}
				total += k;
				sx += k * (float(x) + 0.5f);
				sy += k * (float(y) + 0.5f);
				bool const greenish = (mask == 1) ? (v <= 31) : ((mask == 2) ? (v >= 208) : (v <= 175));
				if (greenish) {
					green += k;
					green_px++;
				} else {
					pale_px++;
				}
			}
		}
		if (mask == 2) {
			bool const pod = pale_px >= GpuFloraLook::MIN_PX && float(blue_px) >= GpuFloraLook::BLUE_POD * float(opaque);
			if (green_px < GpuFloraLook::MIN_PX && !pod) {
				return false;
			}
		}
		out = SpriteFxFlora();
		out.Mask = mask;
		out.Weight = int(256.0f * std::min(1.0f, total / GpuFloraLook::MATURE_PX) + 0.5f);
		if (out.Weight < 12) {
			out.Weight = 0;
		}
		out.Species = (green * 2.0f >= total) ? 0 : 1;
		float const cx = (total > 0.0f) ? sx / total : float(w) * 0.5f;
		float const cy = (total > 0.0f) ? sy / total : float(h) * 0.5f;
		out.OffsetX = int(std::lround(float(ox) + cx));
		out.OffsetY = int(std::lround(float(oy) + cy)) + type.Draw_Fudge() - (type.IsTiberiumSpawn ? 16 : 0);
		// An animated type whose picture frames all keep frame 0's rectangle is a loop (BIGBLUE3's shimmer); frames that
		// change shape are a one-shot the simulation plays (TIBTRE's spore puff).
		int const frames = shapes->Get_Count() / 2;
		if (type.IsAnimated && frames >= 3) {
			Rect const r0 = shapes->Get_Rect(0);
			bool same = true;
			for (int f = 1; f < frames && same; f++) {
				Rect const r = shapes->Get_Rect(f);
				same = r.X == r0.X && r.Y == r0.Y && r.Width == r0.Width && r.Height == r0.Height;
			}
			if (same) {
				out.LoopFrames = frames;
				out.LoopFps = GpuFoliageLook::GAME_FPS / float(std::max(type.AnimationRate, 1));
			}
		}
		// Structure by the art: an art loop is a rigid crystal; a spawner without one is a stalk with pods; a theatre-palette plant
		// with no dark bark is a pod plant; a trunk (bark) or a mutated tree is a tree.
		if (out.LoopFrames > 0) {
			out.Form = 3;
		} else if (mask == 3) {
			out.Form = 2;
		} else if (mask == 2 && float(bark_px) < GpuFloraLook::BARK_SHARE * float(opaque)) {
			out.Form = 1;
		}
		return true;
	}

	float Wind_Along(int cx, int cy)
	{
		float wind_east = 1.0f, wind_north = 0.0f;
		IonStormClass::Render_Base_Wind(wind_east, wind_north);
		float const gx = wind_east + wind_north;
		float const gy = wind_east - wind_north;
		float const wl = std::sqrt(gx * gx + gy * gy);
		float const wx = (wl > 0.001f) ? gx / wl : 0.70710678f;
		float const wy = (wl > 0.001f) ? gy / wl : 0.70710678f;
		return float(cx - cy) * wx + float(cx + cy) * wy;
	}
}


SpriteFxFlora const * SpriteFx_Flora(TerrainTypeClass const & type)
{
	if (!SpriteFx_Active() || type.Is_Living()) {
		return nullptr;		// A living plant's art brings its own light and is not of the theatre's palette.
	}
	int const count = TerrainTypes.Count();
	if (_FloraCount != count || _FloraRules != static_cast<void const *>(RuleINI)) {
		_Flora.assign(size_t(std::max(count, 0)), FloraSlot());
		_FloraCount = count;
		_FloraRules = static_cast<void const *>(RuleINI);
	}
	int const id = int(type.HeapID);
	if (id < 0 || id >= count) {
		return nullptr;
	}
	FloraSlot & slot = _Flora[size_t(id)];
	void const * image = type.Get_Image_Data();
	// The theatre's art can be reloaded at the same address; its palette tells the theatres apart.
	RGBClass const & mark = IsoTilePalette[214];
	int const palette = mark.Get_Red() + 256 * mark.Get_Green() + 65536 * mark.Get_Blue();
	if (!slot.Done || slot.Image != image || slot.Palette != palette) {
		slot.Done = true;
		slot.Image = image;
		slot.Palette = palette;
		slot.Is = Flora_Describe(type, static_cast<ShapeSet const *>(image), slot.Info);
	}
	return slot.Is ? &slot.Info : nullptr;
}


bool SpriteFx_Plants_By_Picture(void)
{
	return SpriteFx_Active() && Scen != nullptr && Theater_Traits(Scen->Theater).IsNightLamps;
}


SpriteFxPlantGlow const * SpriteFx_Plant_Glow(TerrainTypeClass const & type, float const (&night)[3])
{
	struct GlowSlot {
		std::string Name;		// Art read anew can lie where other art lay.
		tc32::TcSprite const * Art = nullptr;
		SpriteFxPlantGlow Info = {};
		float Rgb[3] = { 0.0f, 0.0f, 0.0f };
		float Night[3] = { 0.0f, 0.0f, 0.0f };		// The haze was mixed under these colours.
	};
	static std::vector<GlowSlot> _slots;

	int const id = int(type.HeapID);
	if (id < 0 || type.IsVeinhole || !SpriteFx_Plants_By_Picture()) {
		return nullptr;
	}
	ShapeSet const * const shapes = static_cast<ShapeSet const *>(type.Get_Image_Data());
	tc32::TcSprite const * const art = (shapes != nullptr) ? Tc32_Draw_Sprite(shapes, 0) : nullptr;
	if (art == nullptr) {
		return nullptr;
	}
	if (size_t(id) >= _slots.size()) {
		_slots.resize(size_t(id) + 1);
	}
	GlowSlot & slot = _slots[size_t(id)];
	if (slot.Art != art || slot.Name != art->name) {
		slot.Art = art;
		slot.Name = art->name;
		slot.Info = SpriteFxPlantGlow();
		slot.Night[1] = 0.0f;		// No night has this, so the haze is mixed below.
		tc32::TcFrameRT const * const picture = art->GetFrame(0);
		if (picture != nullptr && picture->present) {
			float light = 0.0f, sx = 0.0f, sy = 0.0f;
			float bright = 0.0f;
			float shade = 0.0f;
			float glowing[3] = { 0.0f, 0.0f, 0.0f };
			float dark[3] = { 0.0f, 0.0f, 0.0f };
			for (int y = 0; y < picture->h; y++) {
				for (int x = 0; x < picture->w; x++) {
					tc32::TcTexel const & t = picture->texels[size_t(y) * size_t(picture->w) + size_t(x)];
					float const k = float(t.emissive) * float(t.a) / (255.0f * 255.0f);
					light += k;
					sx += k * (float(x) + 0.5f);
					sy += k * (float(y) + 0.5f);
					float const b = k * float(t.emissive) / 255.0f;		// The brightest spots give the light its colour.
					float const d = std::max(0.0f, 1.0f - float(t.emissive) / (255.0f * PlantGlow::LIT)) * float(t.a) / 255.0f;
					bright += b;
					shade += d;
					int const texel[3] = { t.r, t.g, t.b };
					for (int c = 0; c < 3; c++) {
						glowing[c] += b * float(texel[c]) / 255.0f;
						dark[c] += d * float(texel[c]) / 255.0f;
					}
				}
			}
			slot.Info.Weight = PlantGlow::Weight(light, TiberiumFlora::Stage(&type) == 1);
			if (slot.Info.Weight > 0) {
				for (int c = 0; c < 3; c++) {
					glowing[c] /= bright;
					dark[c] = (shade > 0.0f) ? dark[c] / shade : 0.0f;
				}
				PlantGlow::Colour(glowing, dark, slot.Rgb);
				PlantGlow::Mix(slot.Rgb, slot.Info.Mix);
				slot.Info.OffsetX = int(std::lround(float(picture->x - shapes->Get_Width() / 2) + sx / light));
				slot.Info.OffsetY = int(std::lround(float(picture->y - shapes->Get_Height() / 2) + sy / light)) + type.Draw_Fudge() - ((type.IsTiberiumSpawn && !type.Is_Living()) ? 16 : 0);
			}
		}
	}
	if (slot.Info.Weight > 0 && std::fabs(night[0] - slot.Night[0]) + std::fabs(night[1] - slot.Night[1]) + std::fabs(night[2] - slot.Night[2]) > 0.01f) {
		float rgb[3];
		for (int c = 0; c < 3; c++) {
			slot.Night[c] = night[c];
			rgb[c] = slot.Rgb[c] * night[c];
		}
		PlantGlow::Mix(rgb, slot.Info.HazeMix, PlantGlow::HAZE_RGB);
	}
	return &slot.Info;
}


bool SpriteFx_Tag_Flora(TerrainTypeClass const & type, int cx, int cy, bool idle)
{
	SpriteFxFlora const * flora = SpriteFx_Flora(type);
	if (flora == nullptr) {
		return false;
	}
	Ensure_Frame();
	float const phase = Hash01(cx, cy) * TWO_PI;
	float const vary = 1.0f + GpuFoliageLook::VARIATION * (2.0f * Hash01(cy + 7919, cx + 104729) - 1.0f);
	float const sway = (idle && flora->LoopFrames == 0) ? std::clamp(GpuFloraLook::SWAY * vary, 0.0f, 1.25f) : 0.0f;
	float const glow = ((Viewdiag_Effects_Off() & VIEWDIAG_OFF_TIBERIUM_GLOW) != 0) ? 0.0f : std::clamp(Dev_Look(DEVLOOK_TIBERIUM), 0.0f, 1.0f) * IonStormClass::Render_Tiberium_Share(false);
	// Pods and stalks breathe from the foot while the simulation plays none of their frames (the spore puff keeps the art's own).
	bool const breathes = idle && (flora->Form == 1 || flora->Form == 2);
	float const amp = breathes ? std::clamp((flora->Form == 1 ? GpuFloraLook::BREATH_POD : GpuFloraLook::BREATH_STALK) * vary, 0.0f, GpuFloraLook::BREATH_MAX) : 0.0f;
	float const pod = breathes ? float(flora->Form) : 0.0f;
	if (idle && flora->LoopFrames == 0 && Is_Motion_Given(type)) {
		// As its rules or the theatre want it, in place of the sway and the breath above.
		PlantMotion::Motion const motion = SpriteFx_Motion(type);
		float const strength = (motion.How != PlantMotion::STILL) ? std::clamp(motion.Amount * vary, 0.0f, 1.25f) : 0.0f;
		GpuSprite_Set_Fx(GPU_FX_FLORA, Wind_Along(cx, cy), phase + 8.0f * float(flora->Mask) + GPU_FX_WAY_STEP * float(std::max(motion.How - PlantMotion::SWAY, 0)),
			std::round(strength * 200.0f) + 256.0f * std::round(glow * 255.0f));
		return true;
	}
	GpuSprite_Set_Fx(GPU_FX_FLORA, Wind_Along(cx, cy), phase + 8.0f * float(flora->Mask) + 32.0f * pod,
		std::round(sway * 200.0f) + 256.0f * std::round(glow * 255.0f) + 65536.0f * std::round(amp * 4000.0f));
	return true;
}


bool SpriteFx_Tag_Silo_Fill(int cx, int cy)
{
	if (!SpriteFx_Active()) {
		return false;
	}
	Ensure_Frame();
	float const glow = ((Viewdiag_Effects_Off() & VIEWDIAG_OFF_TIBERIUM_GLOW) != 0) ? 0.0f : std::clamp(Dev_Look(DEVLOOK_TIBERIUM), 0.0f, 1.0f) * IonStormClass::Render_Tiberium_Share(false);
	// The flora effect with the unit palette's crystal mask (3), no sway and no breath.
	GpuSprite_Set_Fx(GPU_FX_FLORA, 0.0f, Hash01(cx, cy) * TWO_PI + 8.0f * 3.0f, 256.0f * std::round(glow * 255.0f));
	return true;
}


bool SpriteFx_Tag_Tiberium_Field(int cx, int cy, float growth)
{
	if (!SpriteFx_Active()) {
		return false;
	}
	Ensure_Frame();
	// The flora effect in its field crystal form (pod 3), the remap ramp's crystal mask (1), no sway and no breath.
	GpuSprite_Set_Fx(GPU_FX_FLORA, std::clamp(growth, 0.0f, 1.0f), Hash01(cx, cy) * TWO_PI + 8.0f * 1.0f + 32.0f * 3.0f, _TibCrystalTag);
	return true;
}


int SpriteFx_Flora_Frame(TerrainTypeClass const & type, int cx, int cy, int frame)
{
	SpriteFxFlora const * flora = SpriteFx_Flora(type);
	if (flora == nullptr || flora->LoopFrames < 2) {
		return frame;
	}
	double const n = double(flora->LoopFrames);
	double const s = std::fmod(RenderInterp::Game_Seconds(), 60000.0) * double(flora->LoopFps) + double(Hash01(cx + 31, cy + 17)) * n;
	return std::clamp(int(std::fmod(s, n)), 0, flora->LoopFrames - 1);
}

bool SpriteFx_Flora_Structure(ShapeSet const * shape, int frame, FloraStructure & out)
{
	// Keyed by the shape's address and frame; the frame's size and first row guard against shape memory reused for other art.
	struct Entry { int W, H, Hash; FloraStructure Structure; };
	static std::unordered_map<uint64_t, Entry> cache;
	if (shape == nullptr || frame < 0 || frame >= shape->Get_Count()) {
		return false;
	}
	std::vector<unsigned char> pixels;
	int w = 0;
	int h = 0;
	int ox = 0;
	int oy = 0;
	uint64_t const key = (uint64_t(uintptr_t(shape)) << 12) ^ uint64_t(unsigned(frame) & 0xFFF);
	auto found = cache.find(key);
	Rect const rect = shape->Get_Rect(frame);
	if (found != cache.end() && found->second.W == rect.Width && found->second.H == rect.Height) {
		unsigned char const * data = static_cast<unsigned char const *>(shape->Get_Data(frame));
		int hash = 17;
		for (int i = 0; data != nullptr && i < 16; i++) {
			hash = hash * 31 + data[i];
		}
		if (found->second.Hash == hash) {
			out = found->second.Structure;
			return out.Valid;
		}
	}
	if (!Structure_Frame_Indices(shape, frame, pixels, w, h, ox, oy)) {
		return false;
	}
	for (unsigned char & p : pixels) {
		p = (p != 0) ? 1 : 0;
	}
	Entry e;
	e.W = rect.Width;
	e.H = rect.Height;
	unsigned char const * data = static_cast<unsigned char const *>(shape->Get_Data(frame));
	e.Hash = 17;
	for (int i = 0; data != nullptr && i < 16; i++) {
		e.Hash = e.Hash * 31 + data[i];
	}
	e.Structure = Flora_Analyse(pixels.data(), w, h);
	cache[key] = e;
	out = e.Structure;
	return out.Valid;
}


// ------------------------------------------------------------------------------------------
// 12. Map crates (appear materialize, pre-despawn warning pulse, disappear dissolve, capture flash)
// ------------------------------------------------------------------------------------------

namespace
{
	struct CrateAppearEntry
	{
		Cell Where;
		double StartSeconds = 0.0;
	};

	struct CrateGhostEntry
	{
		Cell Where;
		int Overlay = -1;
		int Data = 0;
		int Brightness = NORMAL_LIGHT;
		int Mode = CrateMath::MODE_DISAPPEAR;
		double StartSeconds = 0.0;
		float DurationSeconds = CrateMath::DISAPPEAR_SECONDS;
	};

	std::vector<CrateAppearEntry> _CrateAppears;
	std::vector<CrateGhostEntry> _CrateGhosts;
	constexpr size_t CRATE_APPEARS_MAX = 128;
	constexpr size_t CRATE_GHOSTS_MAX = 64;

	void Remove_Appear_At(Cell const & cell)
	{
		for (size_t i = 0; i < _CrateAppears.size();) {
			if (_CrateAppears[i].Where == cell) {
				_CrateAppears.erase(_CrateAppears.begin() + std::ptrdiff_t(i));
			} else {
				++i;
			}
		}
	}

	float Find_Appear_Progress(Cell const & cell, double now)
	{
		for (size_t i = 0; i < _CrateAppears.size();) {
			CrateAppearEntry & e = _CrateAppears[i];
			if (now < e.StartSeconds) {
				e.StartSeconds = now;
			}
			float const elapsed = static_cast<float>(now - e.StartSeconds);
			if (elapsed >= CrateMath::APPEAR_SECONDS) {
				_CrateAppears.erase(_CrateAppears.begin() + std::ptrdiff_t(i));
				continue;
			}
			if (e.Where == cell) {
				return CrateMath::Progress(elapsed, CrateMath::APPEAR_SECONDS);
			}
			++i;
		}
		return -1.0f;
	}

	// Returns remaining ticks for a random crate at cell (0 if not tracked in Map.Crates).
	int Random_Crate_Remaining_Ticks(Cell const & cell)
	{
		return Map.Random_Crate_Remaining_Ticks(cell);
	}
}


void SpriteFx_Crate_Appear(Cell const & cell)
{
	if (!Map.In_Radar(cell) || !SpriteFx_Active()) {
		return;
	}
	Remove_Appear_At(cell);
	if (_CrateAppears.size() >= CRATE_APPEARS_MAX) {
		_CrateAppears.erase(_CrateAppears.begin());
	}
	_CrateAppears.push_back(CrateAppearEntry{ cell, RenderInterp::Game_Seconds() });
}


void SpriteFx_Crate_Disappear(CellClass const & cell)
{
	if (!SpriteFx_Active() || cell.Overlay == OVERLAY_NONE) {
		return;
	}
	Remove_Appear_At(cell.CellID);
	if (_CrateGhosts.size() >= CRATE_GHOSTS_MAX) {
		_CrateGhosts.erase(_CrateGhosts.begin());
	}
	CrateGhostEntry g;
	g.Where = cell.CellID;
	g.Overlay = static_cast<int>(cell.Overlay);
	g.Data = static_cast<int>(cell.OverlayData);
	g.Brightness = cell.TileBrightness;
	g.Mode = CrateMath::MODE_DISAPPEAR;
	g.StartSeconds = RenderInterp::Game_Seconds();
	g.DurationSeconds = CrateMath::DISAPPEAR_SECONDS;
	_CrateGhosts.push_back(g);
}


void SpriteFx_Crate_Capture(CellClass const & cell, int overlay_type, int overlay_data)
{
	Remove_Appear_At(cell.CellID);
	if (!SpriteFx_Active() || overlay_type == OVERLAY_NONE) {
		return;
	}
	for (size_t i = 0; i < _CrateGhosts.size();) {
		if (_CrateGhosts[i].Where == cell.CellID) {
			_CrateGhosts.erase(_CrateGhosts.begin() + std::ptrdiff_t(i));
		} else {
			++i;
		}
	}
	if (_CrateGhosts.size() >= CRATE_GHOSTS_MAX) {
		_CrateGhosts.erase(_CrateGhosts.begin());
	}
	CrateGhostEntry g;
	g.Where = cell.CellID;
	g.Overlay = overlay_type;
	g.Data = overlay_data;
	g.Brightness = cell.TileBrightness;
	g.Mode = CrateMath::MODE_CAPTURE;
	g.StartSeconds = RenderInterp::Game_Seconds();
	g.DurationSeconds = CrateMath::CAPTURE_GHOST_SECONDS;
	_CrateGhosts.push_back(g);
}


void SpriteFx_Crate_Clear(void)
{
	_CrateAppears.clear();
	_CrateGhosts.clear();
}


bool SpriteFx_Tag_Crate(CellClass const & cell, CrateModelLook * look)
{
	if (!SpriteFx_Active() || !cell.IsMapped || cell.IsFogged) {
		return false;
	}
	Ensure_Frame();
	double const now = RenderInterp::Game_Seconds();
	float const seed = Hash01(cell.CellID.X, cell.CellID.Y);
	if (look) look->IsActive = true;

	float const appear = Find_Appear_Progress(cell.CellID, now);
	if (appear >= 0.0f) {
		if (look) {
			look->Shown = std::clamp(appear, 0.02f, 1.0f);
			look->Light = 1.0f + 0.6f * (1.0f - appear);
		}
		GpuSprite_Set_Fx(GPU_FX_CRATE, static_cast<float>(CrateMath::MODE_APPEAR), appear, seed);
		return true;
	}

	int const rem = Random_Crate_Remaining_Ticks(cell.CellID);
	int const warn_ticks = CrateMath::Warn_Window_Ticks(TICKS_PER_SECOND);
	float const warn = CrateMath::Warn_Strength(rem, warn_ticks);
	if (warn > 0.0f) {
		if (look) {
			look->Light = 1.0f + 0.7f * warn * (0.5f - 0.5f * static_cast<float>(std::cos(now * 7.8)));
		}
		GpuSprite_Set_Fx(GPU_FX_CRATE, static_cast<float>(CrateMath::MODE_WARN), warn, seed);
		return true;
	}

	GpuSprite_Set_Fx(GPU_FX_CRATE, static_cast<float>(CrateMath::MODE_IDLE), 0.0f, seed);
	return true;
}


bool SpriteFx_Tag_Crate_Shadow(CellClass const & cell)
{
	if (!SpriteFx_Active() || !cell.IsMapped || cell.IsFogged || _CrateAppears.empty()) {
		return false;
	}
	double const now = RenderInterp::Game_Seconds();
	float const appear = Find_Appear_Progress(cell.CellID, now);
	if (appear < 0.0f) {
		return false;
	}
	Ensure_Frame();
	GpuSprite_Set_Fx(GPU_FX_CRATE, static_cast<float>(CrateMath::MODE_APPEAR), appear, 0.0f);
	return true;
}


void SpriteFx_Draw_Crate_Ghosts(void)
{
	if (_CrateGhosts.empty() || !SpriteFx_Active() || TacticalMap == nullptr || LogicalSurface == nullptr) {
		return;
	}
	Ensure_Frame();
	double const now = RenderInterp::Game_Seconds();

	for (size_t i = 0; i < _CrateGhosts.size();) {
		CrateGhostEntry & g = _CrateGhosts[i];
		if (now < g.StartSeconds) {
			g.StartSeconds = now;
		}
		float const elapsed = static_cast<float>(now - g.StartSeconds);
		if (elapsed >= g.DurationSeconds) {
			_CrateGhosts.erase(_CrateGhosts.begin() + std::ptrdiff_t(i));
			continue;
		}
		++i;

		if (!Map.In_Local_Radar(g.Where, true)) {
			continue;
		}
		CellClass const & cellref = Map[g.Where];
		if (!cellref.IsMapped || cellref.IsFogged) {
			continue;
		}
		if (g.Overlay < 0 || g.Overlay >= OverlayTypes.Count()) {
			continue;
		}
		OverlayTypeClass const * otype = OverlayTypes[g.Overlay];
		if (otype == nullptr) {
			continue;
		}
		ShapeSet const * shape = static_cast<ShapeSet const *>(otype->Get_Image_Data());
		if (shape == nullptr || cellref.Drawer == nullptr) {
			continue;
		}

		Point2D point;
		TacticalMap->Coord_To_Pixel(Coord_Whole(g.Where), point);
		point.X += ISO_TILE_PIXEL_W / -2;
		point = point + Overlay_Draw_Offset(static_cast<OverlayType>(g.Overlay));
		if (cellref.IsBridgeDeck) {
			point.Y -= ISO_TILE_PIXEL_H / 2 + 1;
			if (g.Data >= OVERLAYDATA_BRIDGE_NS_FULL1 && g.Data <= OVERLAYDATA_BRIDGE_NS_END2) {
				point.Y -= ISO_TILE_PIXEL_H / 2;
			}
		}
		// As CellClass::Overlay_Draw_Offset, for the crate itself is no longer on the cell.
		point += Point2D(ISO_TILE_PIXEL_W / 2, ISO_TILE_PIXEL_H / 2 + TacticalRect.Y - LEVEL_PIXEL_H_1 * cellref.Height);
		point -= TacticalRect.Top_Left();
		int const yoffset = LEVEL_PIXEL_H_1 * (cellref.Height + (cellref.IsBridgeDeck ? BRIDGE_CELL_HEIGHT : 0));
		int const offset_y = (otype->IsDrawFlat || otype->IsARock) ? 0 : CELL_PIXEL_W / -2;

		float const prog = CrateMath::Progress(elapsed, g.DurationSeconds);
		CrateModelLook look;
		look.IsActive = true;
		look.Shown = std::max(1.0f - prog, 0.02f);
		if (g.Mode == CrateMath::MODE_CAPTURE) {
			look.Light = 1.9f - 0.9f * prog;
			look.Size = 1.0f + 0.22f * prog;
		} else {
			look.Light = 1.0f + 0.5f * prog;
			look.Rise = 6.5f * prog * prog;
		}
		if (Draw_Crate_Ghost_Mesh(cellref, *otype, look, point, TacticalRect, -2 - yoffset)) {
			continue;
		}
		float const seed = Hash01(g.Where.X, g.Where.Y);
		GpuSprite_Set_Fx(GPU_FX_CRATE, static_cast<float>(g.Mode), prog, seed);
		Draw_Shape(
			*LogicalSurface,
			*otype->Ground_Drawer(cellref.Drawer),
			shape,
			g.Data,
			point,
			TacticalRect,
			static_cast<ShapeFlags_Type>(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZGRAD),
			0,
			offset_y - yoffset - 2,
			otype->IsDrawFlat ? ZGRAD_GROUND : ZGRAD_90DEG,
			g.Brightness
		);
		SpriteFx_Clear(true);
	}
}


bool SpriteFx_Sign_Interference(AnimClass const & anim, BuildingClass const * owner, float & mode, float & packed, float & seed)
{
	if (!SpriteFx_Active() || anim.Class == NULL) {
		return false;
	}
	bool const is_screen = anim.Class->IsScreenNoise;
	bool const is_neon = anim.Class->IsNeonFlicker;
	if (!is_screen && !is_neon) {
		return false;
	}

	Coord const where = (owner != NULL) ? owner->Center_Coord() : anim.Center_Coord();
	Cell const cell = where.As_Cell();

	SignInterference::Inputs in;
	in.IonStormActive = IonStormClass::Is_Ion_Storm_Active();
	in.IonLevel = IonStormClass::Weather_Ion_Level();
	in.BuildingStunFrames = (owner != NULL) ? owner->StunDuration : 0;

	for (int i = 0; i < IonBlastClass::IonBlasts.Count(); i++) {
		Coord bpos;
		int blife = 0;
		if (IonBlastClass::Fetch_Render_State(i, bpos, blife)) {
			float const dx = static_cast<float>(bpos.X - where.X) / static_cast<float>(CELL_LEPTON_W);
			float const dy = static_cast<float>(bpos.Y - where.Y) / static_cast<float>(CELL_LEPTON_H);
			float const d = std::sqrt(dx * dx + dy * dy);
			if (d < in.IonBlastDistCells) {
				in.IonBlastDistCells = d;
			}
		}
	}

	for (int i = 0; i < EMPulseClass::EMPulses.Count(); i++) {
		EMPulseClass const * pulse = EMPulseClass::EMPulses[i];
		if (pulse == NULL || pulse->Radius_Cells() <= 0) {
			continue;
		}
		Cell const pcell = pulse->Center_Cell();
		float const dx = static_cast<float>(pcell.X - cell.X);
		float const dy = static_cast<float>(pcell.Y - cell.Y);
		float const d = std::sqrt(dx * dx + dy * dy);
		if (d < in.EmpDistCells) {
			in.EmpDistCells = d;
			in.EmpSpreadCells = static_cast<float>(pulse->Radius_Cells());
		}
	}

	SignInterference::State const st = SignInterference::Evaluate(in);
	if (st.Strength <= 0.01f) {
		return false;
	}

	mode = static_cast<float>(is_screen ? SignInterference::MODE_SCREEN_NOISE : SignInterference::MODE_NEON_FLICKER);
	packed = SignInterference::Pack_Param(st, AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
	int const id_salt = (owner != NULL) ? owner->ID : static_cast<int>(anim.Class->HeapID);
	seed = Hash01(cell.X * 17 + (id_salt & 255), cell.Y * 31 + ((id_salt >> 8) & 255));
	return true;
}


