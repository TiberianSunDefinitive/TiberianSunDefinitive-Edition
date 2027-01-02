
// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors

// GPU sprite pass, Stage 4 of modernization/docs/dx12_gpu_plan.md, in shadow mode.
//
// While a compare is asked for ([Debug] CompareInterval above zero), on the frames a compare
// reads, every paletted shape and voxel block the CPU draws into the tactical view is also
// recorded here, in draw order, and drawn as a quad over the GPU terrain into the same
// off-screen world target. Nothing presents that target: on compare frames it is read back and
// measured against the CPU composite, and the result goes to the debug log as a
// [GPUSPRITE_COMPARE] line. With CompareInterval at zero the recorder is off and the only cost
// is one bool test per sink.
//
// The GPU world view (gputerrain.h) is the only world renderer: every frame is recorded and drawn,
// and the backend presents the world target inside the tactical rectangle instead of the CPU composite.
//
// No bgfx type appears here, so engine code may include this header freely. Nothing in this
// pass reads or writes simulation state.

#pragma once

#include "rect.h"
#include "weathermath.h"

#include <cstdint>

class Blitter;
class ConvertClass;
class ShapeSet;
class Surface;
namespace tc32 { struct TcFrameRT; struct TcLight; class TcSprite; }

// True while shapes should be recorded. Set once a frame by GpuSprite_Begin_Frame.
extern bool GpuSprite_Active;

/*
 * Stage 5, slice 2: true on the frames where the GPU world view replaces the CPU picture of the
 * tactical view (view active, not a compare frame, the GPU overlay layer available; see
 * gpupost.h). Then the sinks record and skip the CPU pixel write of every draw the GPU shows
 * (the Record functions below return true), Draw_Tile writes nothing into the tile layer, and
 * the composite inside the tactical view holds only the CPU overlay set over this key colour.
 * Everything else a draw does (selection rectangles, dirty flags, voxel renders and cache
 * fills) still happens. Off: every draw is exactly as before. Set by GpuSprite_Begin_Frame.
 */
extern bool GpuSprite_Skip_Cpu;
static constexpr unsigned short GPU_WORLD_OVERLAY_KEY = 0x0801;	// 565 (8, 0, 8): near black, rare as a drawn colour (a pixel that hits it shows the world).

/*
 * Interface layer (weather_audit.md section 9). Above zero while the CPU draws interface items
 * (health bars, pips, selection brackets, talk bubbles, insignia, waypoint and placement
 * cursors): video.cpp's interface scopes (Video_Ui_Scope_Open/Close) keep it. Records made
 * meanwhile are drawn, on frames that are not compared, into a separate transparent target of
 * the tactical view's size instead of the world target, and the backend lays that target over
 * the scene after every weather operation, so no weather grade, cloud, dust veil or flash ever
 * touches them. Render-only.
 */
extern int GpuSprite_Ui_Depth;

/*
 * GPU world view light pass (gpulight.h, docs/gpu_lighting.md). Render-only.
 * Light frame: this frame's world is lit by the light pass. TC32 emissive masks then hold their
 * art's own brightness however dark the cell (true-colour frames only).
 * Object light: while on, every record made for the world (not the interface) is drawn with
 * its colour times (1 + gain) and marks the world target's alpha with its coverage, so the
 * light pass leaves those pixels to this per-object light. tactical.cpp sets it round each
 * unit, infantry and aircraft it draws, from the lights at that object. Both are cleared by
 * GpuSprite_Begin_Frame; neither is ever set on compare frames or with the view off.
 */
void GpuSprite_Set_Light_Frame(bool on);
bool GpuSprite_Light_Frame(void);
void GpuSprite_Set_Object_Light(bool on, float gain_r, float gain_g, float gain_b);
void GpuSprite_Get_Object_Light(float (&gain)[3]);		// As set for the records being made now, 0 without one.
/*
 * Unit shadows from lights (gpulight.h GpuLightCaster, docs/gpu_lighting.md section 16). While
 * count > 0, every world record made (not the interface) carries copies of these casters; at the
 * bake each opaque one drawn from the 8-bit atlas hands them to the light pass with its place in
 * the atlas. tactical.cpp sets them round each vehicle and aircraft it draws (count 0 clears).
 * Cleared by GpuSprite_Begin_Frame; never set with the view off or on compare frames.
 */
struct GpuLightCaster;
void GpuSprite_Set_Light_Casters(int count, GpuLightCaster const * casters);
/*
 * Direction-aware light on voxel images (docs/gpu_lighting.md section 17): the object light's
 * main direction in the voxel view's screen frame (x right, y up, z toward the viewer, unit
 * length) and how much of the light comes from it (0 .. 1; 0: no direction, the gain is used
 * as it is). Taken by the records made until GpuSprite_Set_Object_Light(false, ...), which
 * clears it. Only voxel images drawn from their true-colour twin with a normal use it.
 */
void GpuSprite_Set_Object_Light_Dir(float x, float y, float z, float share);
/*
 * Depth units a GPU voxel vehicle's per-pixel depth key is taken nearer than its rows' ground
 * (docs/gpu_voxels.md section 10). The light pass takes them off again to rebuild the pixel's
 * position (docs/gpu_lighting.md section 18).
 */
static constexpr int GPU_VOXEL_DEPTH_NEAR = 2;

/*
 * Weather on surfaces: temporary weathering of vehicles and structures (gputerrain.h
 * GpuSurfaceLook, docs/gpu_weather_surfaces.md section 3). Render-only.
 * GpuSprite_Set_Surface_Weather: this frame's surface state (IonStormClass::Render_Surface_State:
 * wetness, falling rain, snow dusting, dust film, each 0..1), the scene's light level for the
 * films (1 day .. lower at night) and the render clock (game frames).
 * GpuSprite_Set_Weathering: while on, every opaque world record made (not the interface) is drawn
 * with a wet sheen, a snow dusting on parts that face up and a dust film, each as strong as its
 * state. Voxel images use their per-pixel normals; other images guess "facing up" from the
 * screen row: top and height give the object's rows in tactical view pixels, height <= 0 means
 * each image's own rows. tactical.cpp sets it round each uncloaked vehicle, aircraft and
 * structure it draws; a record tagged for the stealth shader never takes it.
 * Both are cleared by GpuSprite_Begin_Frame; only true-colour frames of the world view draw it
 * (never a compare or parity frame, never with the view off).
 */
void GpuSprite_Set_Surface_Weather(float wet, float rain, float snow, float dust, float ambient, float clock);
void GpuSprite_Set_Surface_Tint(float r, float g, float b);
// charge: the object's ion storm crackle now as ioncharge.h Code gives it (1: none).
void GpuSprite_Set_Weathering(bool on, int top, int height, float charge = 1.0f, float heat = 0.0f, bool flat_pad = false);
WeatheringState GpuSprite_Get_Weathering(void);
void GpuSprite_Set_Weathering_State(WeatheringState const & state);
// Blue-Zone Tiberium fallout patina (quarantine.h, fs_gpusprite.sc): render-only proximity ash/mineral
// weathering on opaque structure records near live Tiberium (0 intensity = off). Cleared each frame.
void GpuSprite_Set_Tiberium_Fallout(float intensity, float blue_share = 0.0f, int top = 0, int height = 0);
// Bridge decks (cell.cpp): the records drawn while on write the world alpha themselves, 0 when dry and the wet pavement mark when wet.
// kind: 0 off, 1 a deck with a slab, 2 a steel truss, which carries SPAN_MARK (gpulight.h): the mirror does not search it, its image in
// the water is a picture of its own (GpuSprite_Set_Mirror_Only).
void GpuSprite_Set_Deck(int kind);

// Terrain objects and overlays: the true-colour art recorded while on takes the light its theatre gives its own art by day (daylift.h).
// Pictures that every theatre shares do not.
void GpuSprite_Set_Theater_Art(bool on);

struct TheaterArtScope
{
	explicit TheaterArtScope(bool on)
	{
		GpuSprite_Set_Theater_Art(on);
	}

	~TheaterArtScope()
	{
		GpuSprite_Set_Theater_Art(false);
	}

	TheaterArtScope(TheaterArtScope const &) = delete;
	TheaterArtScope & operator=(TheaterArtScope const &) = delete;
};

/// RAII weathering scope: saves the active state and restores it on exit.
struct WeatheringScope
{
	WeatheringState Prev;
	bool Active;

	explicit WeatheringScope(WeatheringState const & next, bool apply = true)
		: Prev(GpuSprite_Get_Weathering()), Active(apply)
	{
		if (Active) {
			GpuSprite_Set_Weathering_State(next);
		}
	}

	~WeatheringScope()
	{
		if (Active) {
			GpuSprite_Set_Weathering_State(Prev);
		}
	}

	WeatheringScope(WeatheringScope const &) = delete;
	WeatheringScope & operator=(WeatheringScope const &) = delete;
};
// Ion storm charge on weathered records: the storm 0 .. 2 (0 off; also off with calm, Reduce flashes) and a
// clock in game seconds that re-draws a running crackle. Cleared with the surface weather.
void GpuSprite_Set_Ion_Radiance(float storm, bool calm, float seconds);
// The crackle's colour (ion.h StormPaletteType Sheen); kept until set again.
void GpuSprite_Set_Ion_Sheen(float r, float g, float b);

/*
 * Ground apron painted into a structure's body frame (docs/gpu_lighting.md section 23). Render-only,
 * true-colour world view frames only. While on, each z-shaped, opaque world record made draws the
 * apron's pixels at the depth a bib would have there: canvas rows row0 .. row1, canvas x below
 * x0 + slope * (row - row0), palette index outside the house colour (16 .. 31). z_delta is the bib's
 * z adjust less the body's. The light pass then lights those pixels as ground. Cleared by
 * GpuSprite_Begin_Frame.
 */
void GpuSprite_Set_Apron(bool on, int row0, int row1, int x0, float slope, int z_delta);

/*
 * A building body's depth key for the light pass (gpulight.h GpuLight_Set_Building_Body). Begin before the body
 * draw; End returns true when that draw made a z-shaped world record that writes depth, with its key less
 * the z-shape byte (key), and the view pixel where the z-shape's first byte lies (zox, zoy), so the key the record
 * wrote at view pixel (x, y) is key - zshape[(y - zoy) x width + x - zox].
 */
void GpuSprite_Begin_Body_Key(void);
bool GpuSprite_End_Body_Key(int & key, int & zox, int & zoy);

/*
 * A run drawn in front of a building's body and over it (the front half of the garrison sandbag ring,
 * docs/garrison_clearing.md). While on, each 8-bit world record made that writes depth, has no z-shape and is not a
 * shadow is keyed no deeper than one less than the body's own key on the pixels the body's image covers, so the body
 * never hides it there; elsewhere it keeps its own key. The body is the one the last GpuSprite_End_Body_Key returned
 * true for since the last GpuSprite_Begin_Body_Key; without one, on does nothing. Render-only, true-colour world view
 * frames only. Cleared by GpuSprite_Begin_Frame.
 */
void GpuSprite_Set_Body_Front(bool on);

/*
 * Damage look (damagefx.h, docs/gpu_combat_effects.md section 23). Render-only, true-colour world
 * view frames only. While set, every opaque world record made (tile layer included, not the
 * interface, never a cloaked record) carries these eight values for fs_gpusprite.sc's damage
 * look: damage 0 .. 2, mode + seed (mode 0 metal, 1 flesh; seed 0 .. 1), the object's anchor (x,
 * y, view pixels), hull facing (radians + 10, or 0 for none), the last hit's offset from the
 * anchor (x, y, view pixels) and its radius in whole pixels + fade 0 .. 0.99. nullptr clears.
 * Cleared by GpuSprite_Begin_Frame.
 */
void GpuSprite_Set_Damage(float const * params, float build = -1.0f, float build_glow = 0.0f, float const * span = nullptr);
// build 0 .. 1 (below 0 for none) is the bridge build-in reveal of the tagged records, build_glow the strength of its glowing edge.
// span (4 floats, optional): along-span bridge neighbor continuity payload packed into texel 11 (p11.y < 0).

/*
 * Glow of building windows, lamps and signs (docs/gpu_material_maps.md section 13). Render-only,
 * light frames in true colour only.
 * GpuSprite_Set_Emissive_Scene: this frame's switch (the "Building lights at night" option) and the
 * scene darkness 0 .. 1 that scales the glow. GpuSprite_Emissive_Dark: that darkness when the glow is
 * on, else 0 (the light pass lowers its lamp flares on glowing pixels by it).
 * GpuSprite_Set_Emissive: while above 0, every opaque world record made (not the interface) holds
 * its baked emissive pixels at this share of the glow; tactical.cpp and anim.cpp set the building's
 * own level (0 for a building that is dark, under construction, cloaked or not shown), 0 clears.
 * A TC32 picture glows by its own glow plane, at this level; without one (plants, things) in full, or not at
 * all while the lamps are marked dark (a structure without power).
 * lamp: a building animation (beacons, blinkers), whose glow keeps GpuMaterialLook::EM_LAMP_DAY of
 * the darkness by day and lifts more (EM_LAMP_LIFT).
 * The scene is cleared by GpuSprite_Begin_Frame.
 */
void GpuSprite_Set_Emissive_Scene(bool on, float dark);
float GpuSprite_Emissive_Dark(void);
void GpuSprite_Set_Emissive(float level, bool lamp = false);
// While on, opaque world records without emissive glow dampen fullbright lamp pixels (240..254, TC32 emissive).
void GpuSprite_Set_Dark_Lamps(bool dark);
// While on, world records made are a building's animation (anim.cpp): the material pass gives their texels MAT_BLD_ANIM.
void GpuSprite_Set_Building_Anim(bool on);
// While on, world records made are a building's sign panel that SignSheet takes (anim.cpp): ask side threads for 2x stand-ins, never build 2x/4x synchronously on the drawing thread.
void GpuSprite_Set_Sign_Defer(bool on, int next_frame = -1);
// While on, world records made are a sign panel held off by SignSheet's room hold (anim.cpp): pace 2x/4x through the side threads, never all at once.
void GpuSprite_Set_Sign_Paced(bool on);

/*
 * Sun shading (docs/gpu_material_maps.md section 14). Render-only, light frames in true colour only.
 * This frame's sun: its direction in the voxel view's frame (x right, y up the screen, z toward the
 * viewer) and in ground axes (x right, y toward the viewer, z up), strength (0 off), colour (luma 1)
 * and the share of a voxel's own key-light contrast kept. Cleared by GpuSprite_Begin_Frame.
 */
struct GpuSunState
{
	float View[3] = { 0.0f, 0.0f, 1.0f };
	float Ground[3] = { 0.0f, 0.0f, 1.0f };
	float Strength = 0.0f;
	float Rgb[3] = { 1.0f, 1.0f, 1.0f };
	float VoxelKeep = 1.0f;
	float Rim = 0.0f;			// Night rim on structure outlines (gpumaterial.h SUN_NIGHT_RIM), 0 by day.
};
void GpuSprite_Set_Sun(bool on, GpuSunState const & sun);
bool GpuSprite_Get_Sun(GpuSunState & sun);
/*
 * Painted shadows by the hour and weather (docs/gpu_lighting.md section 20), true colour only: the
 * share of the light a darkening blit removes (stock 0.5) and how much longer the shadow is drawn
 * along its own painted direction (1 = as painted, 1.3 at sunrise and sunset). Set every frame.
 */
void GpuSprite_Set_Painted_Shadow(float darkness, float stretch, float snow_day = 0.0f);
void GpuSprite_Get_Painted_Shadow(float & darkness, float & stretch, float & snow_day);
/*
 * Painted shadows drawn as cast shadows (docs/gpu_lighting.md section 27.5), true colour only: the edge is sharp at
 * the caster's foot and widens with the distance from it and with the caster's height above the ground, as the
 * cliffs' cast shadow and the unit shadows from lights do. GpuSprite_Set_Cast_Shadows arms it for the frame
 * (tactical.cpp, with the sun shadow state): every darkening record of the world made while it is armed takes it
 * (structures, vehicles and their voxel shadows, infantry, aircraft, trees, overlays), never an interface record.
 * GpuSprite_Cast_Shadow_Begin and _End stand round the draw of a structure (seen or remembered under fog).
 */
void GpuSprite_Set_Cast_Shadows(bool on);
void GpuSprite_Cast_Shadow_Begin(void);
void GpuSprite_Cast_Shadow_End(void);
/*
 * Cliff shadows on objects (docs/gpu_lighting.md section 27): while above 0, every opaque world record made (not the
 * interface) loses this share of its colour. tactical.cpp sets it round each ground unit, infantryman and structure
 * standing in a shadow of the ground (0 clears). True colour only.
 */
void GpuSprite_Set_Sun_Shade(float deficit);
/*
 * Tunnel roofs lit per pixel (tunnelroofgpu.h, fs_gpusprite.sc "Tunnel roofs"). Render-only, true-colour world records.
 * GpuSprite_Add_Roof: a roof's sun grid for this frame (TunnelRoof::GRID squared deficits over the box from x0, y0 in map
 * cells, inv_x and inv_y = (GRID - 1) / its size) and band lines (TunnelRoof::Band_Lines); the slot,
 * or -1 when the frame's slots are used up.
 * GpuSprite_Set_Roof: every world record made while it is above 0 carries this roof code (TunnelRoof::Pack_Code).
 * GpuSprite_Set_Roof_Fields: the terrain's fields and look values for the frame (gputerrain.cpp), before the submit;
 * on = false draws every roof record as a plain record. Both slots and fields are cleared by GpuSprite_Begin_Frame.
 */
static constexpr int GPU_ROOF_PARAMS = 14;			// u_spriteRoof
static constexpr int GPU_ROOF_CLASSES = 16;		// u_spriteRoofClass
int GpuSprite_Add_Roof(float const * deficits, float const * band_lines, float x0, float y0, float inv_x, float inv_y);
void GpuSprite_Set_Roof(float code);
void GpuSprite_Set_Roof_Fields(bool on, uint16_t light_tex, uint16_t height_tex, uint16_t ao_tex, uint16_t ground_tex,
	float const * params, float const * classes);
/*
 * Things painted with soil around them (groundblock.h). Render-only, true-colour world records. Until GpuSprite_Clear_Block
 * the soil in an opaque record's image lies on the ground, and what is solid stands upright on the front edge of a block of
 * cells_x x cells_y cells; with 0 cells it keeps the depth of the image. x, y = where the middle of the first cell is drawn,
 * with 0 cells that of the image; height_offset = the depth offset of what lies there.
 */
void GpuSprite_Set_Block(int cells_x, int cells_y, int x, int y, int height_offset);
void GpuSprite_Clear_Block(void);
// The painted shadows of the records made until it is set to 0 belong to a caster this many leptons above the ground: their soft edge widens with it (sunshadow.h Penumbra_Px).
void GpuSprite_Set_Shadow_Lift(float leptons);
// The painted shadows of TC32 art made until it is set to 0 stretch away from the foot of what throws them, the middle of their canvas, by this share.
void GpuSprite_Set_Shadow_Pull(float share);
// The records made until it is set to false show the flames of a burning tree (GpuSprite_Set_Damage) and nothing else: its body is a mesh.
void GpuSprite_Set_Flames_Only(bool on);
// The records made until it is set to a frame below 0 show their true-colour frame turning into that one of the same art, by a share of
// 0 .. 1: an exact cross-fade in one draw, for frames of one crop. Without one the frame stays as it is.
void GpuSprite_Set_Frame_Mix(int next, float share);
// The shadow frames of true-colour art drawn until it is set to false darken by the alpha of their pixels instead of a plain half.
void GpuSprite_Set_Alpha_Shadow(bool on);
/*
 * An animal's own light (wildlight.h), true-colour art only: every opaque world record made until it is set to null has
 * its emissive plane multiplied by factor (0 .. 2) and gains lift (red, green, blue, 0 .. 1) on a full emissive pixel;
 * dark (0 .. 1) is how much of the sun, the moon and a cliff's shadow such a pixel is spared. With is_spared at night the light
 * pass and the haze of a Tiberium field leave it alone as they do the field's own crystals (spritefx.h GpuCrystalLook).
 */
void GpuSprite_Set_Glow(float const * lift, float factor, float dark, bool is_spared = false);
/*
 * Waterline, water-plane voxel clipping, and hull exit wetness sheen (docs/gpu_water_stealth.md
 * section 3.19, waterline.h, amphibfx.h): while line_px > 0, clip_on is true, or wet_sheen > 0,
 * opaque GPU voxel vehicle records (not the interface) take a water-plane clip below clip_px,
 * wet hull darkening/sheen on exit, and the water's colour + foam line below line_px.
 */
void GpuSprite_Set_Waterline(float line_px, float clip_px = 0.0f, bool clip_on = false, float wet_sheen = 0.0f);
/*
 * What a vehicle's record made now would carry of the above and of the Horde's look: a 3D vehicle drawn in its place
 * (gpumesh.cpp) puts it on by itself.
 */
struct GpuSpriteOverlay
{
	float HordePhase = 0.0f;		// GPU_FX_TIBERIUM's parameters; tint and glow 0 without it.
	float HordeTint = 0.0f;
	float HordeGlow = 0.0f;
	float Clock = 0.0f;				// Game frames.
	float Night = 0.0f;
	float WaterLine = 0.0f;			// As the voxel records hold them: line px, clip code, wet sheen.
	float WaterClipCode = 0.0f;
	float WaterWet = 0.0f;
	float SunRgb[3] = { 1.0f, 1.0f, 1.0f };	// What a cliff's or a bridge's shadow leaves of its colour (GpuSprite_Set_Sun_Shade).
	bool WxActive = false;
	float WxWet = 0.0f;
	float WxRain = 0.0f;
	float WxSnow = 0.0f;
	float WxDust = 0.0f;
	float WxAmbient = 1.0f;
	float WxClock = 0.0f;
	float WxHeat = 0.0f;
	bool WxNoSnow = false;
	float WxTint[3] = { 1.0f, 1.0f, 1.0f };
	float IonArcLevel = 0.0f;		// Effective arc brightness (strength * _IonState[1]), 0 when inactive.
	float IonEdgeLevel = 0.0f;		// Effective rim flicker brightness (strength * _IonState[3]), 0 when inactive.
	float IonSeed = 0.0f;
	float IonSeconds = 0.0f;
	float IonSheen[3] = { 0.55f, 0.45f, 1.0f };
};
void GpuSprite_Get_Overlay(GpuSpriteOverlay & out);
/*
 * Projected ground infantry shadows (projshadowmath.h): while active on Modern HD world-view
 * frames, a darkening draw of a grounded infantry unit records the unit's body frame as its
 * shadow silhouette so the GPU re-projects it along PAINTED_SHADOW_DIR anchored at the feet.
 * Classic 1999, compare frames, and CPU fallback leave this off and draw the stock shadow.
 */
void GpuSprite_Set_Projected_Shadow(ShapeSet const * body_shape, int body_frame);
void GpuSprite_Get_Projected_Shadow(ShapeSet const * & body_shape, int & body_frame);

struct ProjectedShadowScope
{
	bool Active;
	ShapeSet const * PrevShape = nullptr;
	int PrevFrame = 0;
	explicit ProjectedShadowScope(ShapeSet const * body_shape, int body_frame, bool apply = true)
		: Active(apply && body_shape != nullptr)
	{
		if (Active) {
			GpuSprite_Get_Projected_Shadow(PrevShape, PrevFrame);
			GpuSprite_Set_Projected_Shadow(body_shape, body_frame);
		}
	}
	~ProjectedShadowScope()
	{
		if (Active) {
			GpuSprite_Set_Projected_Shadow(PrevShape, PrevFrame);
		}
	}
	ProjectedShadowScope(ProjectedShadowScope const &) = delete;
	ProjectedShadowScope & operator=(ProjectedShadowScope const &) = delete;
};

/*
 * Sprite effects (spritefx.h, docs/gpu_foliage_veins.md): foliage in the wind, waterfall streaks,
 * veins and the veinhole monster. Render-only, GPU world view frames only.
 * GpuSprite_Set_Fx: every world record made (not the interface) until GpuSprite_Clear_Fx carries
 * this effect kind (GPU_FX_*) and three parameters, whose meaning depends on the kind (see
 * fs_gpusprite.sc, "Sprite effects"). Cost: one int per record; a tagged record's three
 * parameters ride in the ninth parameter texel (otherwise used only by weathering and hidden
 * outlines, which a tagged record never takes) and its kind in p2.w (x4), so no sprite grows.
 * GpuSprite_Set_Fx_Frame: the frame's shared inputs and look values (52 floats = u_spriteFx[13],
 * layout in fs_gpusprite.sc); spritefx.cpp sets it once a frame, when the first record is tagged.
 * Both are cleared by GpuSprite_Begin_Frame.
 */
enum GpuSpriteFxKind
{
	GPU_FX_NONE = 0,
	GPU_FX_FOLIAGE = 1,
	GPU_FX_WATERFALL = 2,
	GPU_FX_VEIN = 3,
	GPU_FX_VEINHOLE = 4,
	GPU_FX_FLOATER = 5,
	GPU_FX_FIEND = 6,
	GPU_FX_DOME = 7,
	GPU_FX_EXPLOSION = 8,		// Explosion fireball (shaderfx.cpp): colour only (progress 0..1, strength, seed).
	GPU_FX_GOO = 9,			// Visceroid body (spritefx.cpp): wet sheen, inner glow, bubbles (phase rad, size 0 small / 1 large, 1 = Reduce flashes).
	GPU_FX_TIBERIUM = 10,		// Horde Defence unit (spritefx.cpp): green crystalline tint and a faint pulse (phase rad, tint 0..1, glow 0..1); colour only.
	GPU_FX_FRAME_BLEND = 11,	// The next frame of a structure animation laid over the current one (-, opacity 0..1, -); alpha only.
	GPU_FX_FRAME_FADE = 12,		// The current frame under it, faded where the next frame does not cover (next frame, share 0..1, -); alpha only.
	GPU_FX_FLORA = 13,			// Tiberium flora (spritefx.cpp): crystals lit and pulsing, gentle sway (along wind, phase rad + 8 x mask, sway x 200 + 256 x glow x 255).
	GPU_FX_CRATE = 14,			// Map crates (spritefx.cpp): appear materialize, pre-despawn warn pulse, disappear dissolve, capture flash (mode, progress/warn, seed).
	GPU_FX_SIGN_FX = 15			// City screens & neon signage under Ion/EMP (spritefx.cpp): mode 0 screen static/glitch, mode 1 neon ballast flicker (mode, strength+flags, seed).
};
// The way a plant moves, on top of its phase in GPU_FX_FOLIAGE and GPU_FX_FLORA: 0 sways, 1 breathes, 2 writhes (plantmotion.h, PlantMotion::Way - SWAY).
float const GPU_FX_WAY_STEP = 128.0f;
void GpuSprite_Set_Fx(int kind, float p0, float p1, float p2);
void GpuSprite_Clear_Fx(void);
bool GpuSprite_Fx_Frame_Is_Set(void);
void GpuSprite_Set_Fx_Frame(float const * values);
static constexpr int GPU_FX_FRAME_FLOATS = 56;		// u_spriteFx[14]

/*
 * Show hidden objects (docs/gpu_hidden_objects.md, Options.ShowHiddenObjects). Render-only, GPU
 * world view frames only (never a compare or parity frame, never with the view off).
 * GpuSprite_Set_Hidden_Outline: while fade > 0, every world record made (not the interface, not
 * a darkened shadow) is drawn a second time in the interface layer, under every interface
 * record, as a thin outline in rgb (0..1) with a faint fill, only on its pixels the world depth
 * puts behind terrain or a structure (the parts the world pass hid). tactical.cpp sets it round
 * each unit the player sees normally that stands near something that can cover it. fade 0 ends it.
 * GpuSprite_Add_Ground_Mark: an underground unit the player may know about: a dashed, pulsing
 * ground-level ellipse and a soft ripple, centre (x, y) in tactical view pixels, half width rx
 * pixels (half height rx / 2), colour rgb, fade 0..1, clock in game frames (smoothed).
 * Both are cleared by GpuSprite_Begin_Frame.
 */
struct GpuHiddenLook
{
	// Covered unit F2 3D clay relief (fs_gpusprite.sc overlay kind 0). Alphas are of the interface layer.
	static constexpr float FILL = 0.52f;				// Solid translucent 3D clay fill on covered pixels.
	static constexpr float OUTLINE = 0.86f;				// Crisp 1-pixel silhouette rim opacity.
	static constexpr float HALO = 0.48f;				// Dark 1-pixel outer contrast halo around covered silhouette.
	static constexpr float BRIGHT = 1.00f;				// House colour scale (directional key light and AO modulate it).
	static constexpr float DEPTH_MARGIN = 6.0f;			// Behind the world depth by more than this (z units) to count as covered.
	static constexpr float DEPTH_RAMP = 10.0f;			// Then fades in over this many z units.
	// Underground ground mark (overlay kind 1).
	static constexpr float RING = 0.55f;				// Dashed ellipse at ground level.
	static constexpr float RING_PX = 1.5f;				// Its half thickness, pixels.
	static constexpr float DASHES = 12.0f;				// Dashes round the ellipse.
	static constexpr float RIPPLE = 0.16f;				// Soft ripple rings inside it.
	static constexpr float MARK_FILL = 0.06f;			// Faint disturbed-earth fill inside it.
	static constexpr float MARK_EXTENT = 1.25f;			// Quad half width per unit of rx.
	static constexpr float MARK_RX = 26.0f;				// Ellipse half width, pixels (a cell is 48 wide).
	// Both (tactical.cpp): fade in and out over this many game frames.
	static constexpr float FADE_FRAMES = 6.0f;
};
static constexpr int GPU_OUTLINE_ONLY_NEARER = -14;
static constexpr int GPU_OUTLINE_ONLY_TUNNEL = 48;

namespace HiddenOutlineLogic
{
	enum class SurfaceRevealKind : uint8_t
	{
		NONE = 0,
		COVERED = 1,
		TUNNEL = 2,
		BURROWING = 3
	};

	struct SurfaceInput
	{
		bool OptionOn = false;
		bool HasHouse = false;
		bool Uncloaked = false;
		bool VisualNormal = false;
		bool NotInvisible = false;
		bool InTube = false;
		bool TubeVisible = false;
		bool Shrouded = false;
		bool Fogged = false;
		bool CoverNear = false;
		bool IsBurrowing = false;
		bool BurrowEntitled = false;
	};

	struct UndergroundInput
	{
		bool OptionOn = false;
		bool HasHouse = false;
		bool VisualHidden = false;
		bool Shrouded = false;
		bool Fogged = false;
		bool Friendly = false;
		bool Sensed = false;
		int HeightAGL = 0;
	};

	inline SurfaceRevealKind Classify_Surface(SurfaceInput const & in)
	{
		if (!in.OptionOn || !in.HasHouse || !in.Uncloaked || !in.VisualNormal || !in.NotInvisible) {
			return SurfaceRevealKind::NONE;
		}
		if (in.InTube) {
			return in.TubeVisible ? SurfaceRevealKind::TUNNEL : SurfaceRevealKind::NONE;
		}
		if (in.Shrouded || in.Fogged) {
			return SurfaceRevealKind::NONE;
		}
		if (in.IsBurrowing && in.BurrowEntitled) {
			return SurfaceRevealKind::BURROWING;
		}
		return in.CoverNear ? SurfaceRevealKind::COVERED : SurfaceRevealKind::NONE;
	}

	inline bool Can_Fade_Out_Surface(SurfaceInput const & in)
	{
		bool const tube_known = in.InTube && in.TubeVisible;
		bool const unseen = !tube_known && (in.Shrouded || in.Fogged);
		return in.OptionOn && in.HasHouse && in.Uncloaked && in.VisualNormal && in.NotInvisible
			&& !unseen && (!in.InTube || tube_known);
	}

	inline bool Reveals_Buried(SurfaceRevealKind kind)
	{
		return kind == SurfaceRevealKind::BURROWING;
	}

	inline bool Should_Reveal_Underground(UndergroundInput const & in)
	{
		if (!in.OptionOn || !in.HasHouse || in.VisualHidden || in.Shrouded || in.Fogged) {
			return false;
		}
		return in.Friendly || (in.HeightAGL < -20 && in.Sensed);
	}

	inline bool Takes_Mesh_Reveal(bool is_building, bool is_card, bool is_card_dug, bool is_sensor_outline, float gone, bool outline_open)
	{
		return !is_building && (!is_card || is_card_dug) && !is_sensor_outline && gone <= 0.0f && outline_open;
	}

	inline bool Should_Skip_Sensor_Outline_Duplicate(bool existing_underground_reveal, float existing_reveal_alpha, bool same_model, float dx, float dy)
	{
		return existing_underground_reveal && existing_reveal_alpha > 0.0f && same_model && (dx * dx + dy * dy <= 64.0f);
	}

	inline bool Underground_Heading(float dx, float dy, float fallback_yaw, float & out_yaw)
	{
		if (dx * dx + dy * dy >= 64.0f) {
			out_yaw = std::atan2(-dy, dx);
			return true;
		}
		out_yaw = fallback_yaw;
		return false;
	}

	inline int Outline_Key_Bias(bool in_tube)
	{
		return in_tube ? GPU_OUTLINE_ONLY_TUNNEL : GPU_OUTLINE_ONLY_NEARER;
	}

	inline bool Should_Skip_Fallback_Record(bool baked_mesh_reveal, bool mesh_took_outline, bool outline_only)
	{
		return baked_mesh_reveal && mesh_took_outline && outline_only;
	}

	inline bool Should_Emit_Select_Shape(bool has_select_code, bool is_ui, bool ghost_only, bool is_darken)
	{
		return has_select_code && !is_ui && !ghost_only && !is_darken;
	}

	inline bool Allows_Tunnel_3D(bool in_tube, bool outline_open)
	{
		return !in_tube || outline_open;
	}
}

void GpuSprite_Set_Hidden_Outline(float fade, float r, float g, float b, bool reveal_buried = false);
bool GpuSprite_Hidden_Outline_Buried(void);
/*
 * Move preview ghosts (moveprev.h, docs/move_preview.md). While fade > 0, every world record made
 * is not drawn in the world: it is drawn once in the interface layer, under every interface
 * record, as a flat fill of rgb (0..1) over its pixels with a firmer edge, whatever stands in
 * front of it; a darkened shadow gives nothing, and the CPU draws none of it. fade 0 ends it.
 * Render-only, GPU world view frames only (no call has an effect on any other frame). Cleared by
 * GpuSprite_Begin_Frame.
 */
struct GpuGhostLook
{
	static constexpr float FILL = 0.42f;		// Fill opacity at fade 1 (the edge takes twice it, at most 1).
};
void GpuSprite_Set_Ghost(float fade, float r, float g, float b);
bool GpuSprite_Ghost_Open(void);		// Are the records being made now a ghost's?
// Is an outline set (fade > 0) for the records being made now? A unit riding a map tunnel draws its body only then.
bool GpuSprite_Hidden_Outline_Open(void);
// While on, the records made show nothing in the world and give only their outline: the 1999 art of a unit whose 3D model is drawn.
void GpuSprite_Set_Outline_Only(bool on, int key_bias = GPU_OUTLINE_ONLY_NEARER);
void GpuSprite_Add_Ground_Mark(float x, float y, float rx, float r, float g, float b, float fade, float clock);

// The view the interface layer is drawn in (set by the backend, which also orders it after the
// object view). The texture is valid once a frame drew the layer, until a frame no longer does.
void GpuSprite_Set_Ui_View(uint16_t view_ui);
// The view the sprites' material pass is drawn in (right after the object view; the backend
// sets it): baked material maps into the partial G-buffer (docs/gpu_material_maps.md section 4).
void GpuSprite_Set_Material_View(uint16_t view_material);
bool GpuSprite_Get_Ui_Texture(uint16_t * tex_idx, int * width, int * height);

/*
 * Mirror copies for reflections (fs_waterfx.sc kind 3, docs/gpu_water_stealth.md section 3.16). Units,
 * infantry and aircraft write no depth, so the reflection pass cannot find them in the picture: while a
 * mirror row is set, each opaque record made without a depth of its own is drawn a second time upside
 * down about that row (tactical pixels: the ground row under the object) into a target of the world's
 * size, in the view the backend names. The texture is valid while the last submitted frame drew copies.
 * The bridges that are models (gpumesh.h GpuMesh_Submit_Mirror) stand in it too, under the copies; depth is
 * then theirs and the target as fine as the world's, else depth is invalid. Render-only.
 */
void GpuSprite_Set_Mirror(bool on, int row);
bool GpuSprite_Mirror_Open(void);		// Is a row set for the records being made now?
// While on, the records made show nothing in the world and give only that copy: the voxel of an aircraft whose 3D model is drawn.
void GpuSprite_Set_Copy_Only(bool on);
// While on, world records go into that target alone and as they are: pictures of what still water shows of a thing.
void GpuSprite_Set_Mirror_Only(bool on);
void GpuSprite_Set_Mirror_View(uint16_t view_mirror);

/*
 * The line round selected units (UnitIndicatorStyle 3). While a colour is set, the solid images and the 3D models drawn are one
 * selected unit; each call that sets one starts the next unit, drawn later = in front. Their flat shapes go into a mask of their own
 * (rgb the colour, a the unit's place in the order), from which bgfxbackend.cpp draws the line. Presentation only.
 */
void GpuSprite_Set_Select_Outline(unsigned rgb);
bool GpuSprite_Select_Overflow(void);			// The unit just drawn is past the last place and got no line.
void GpuSprite_End_Select_Outline(void);
int GpuSprite_Select_Outline(float rgb[3]);		// The place of the unit being drawn, 0 none.
void GpuSprite_Set_Select_View(uint16_t view_select);
struct GpuSelectTile { int32_t Box[4]; };
struct GpuSelectMask
{
	uint16_t Texture;
	int TactW, TactH;				// The view it shows, tactical pixels.
	int Scale;						// Mask texels per tactical pixel.
	GpuSelectTile const * Tiles;	// Rectangles (tactical pixels, none overlapping) with every pixel a line can reach.
	int TileCount;
};
bool GpuSprite_Get_Select_Mask(GpuSelectMask & mask);

/*
 * The fliers' depth. An aircraft or a soldier in the air writes no depth into the world, so that nothing else changes its order for
 * it; its own jets, lights and vapour trails then lay over it. While this is on, each opaque record made also goes, as depth alone,
 * into a target of the world's size, in a view of its own before the sprites': the effect shapes of fliers (gpucfx.h
 * GpuCfx_Wants_Air) test it, and nothing else does. A GPU voxel stands in it at its own depth in every pixel, any other image as an
 * upright plane through 'row' (tactical pixels, its draw point's) at the depth adjust 'zadjust'; 'push' puts it farther. Drawn only
 * in a frame with such shapes; the models that fly go in too (gpumesh.h GpuMesh_Submit_Air). Render-only.
 */
void GpuSprite_Set_Air_Cover(bool on, int row = 0, int zadjust = 0, int push = 0);
void GpuSprite_Set_Air_View(uint16_t view_air);

/*
 * While set, the next world records are drawn as this quad instead of their clipped rectangle, with
 * no mirror copy and no burn flame (structure collapse, collapsefx.cpp). screen8: four corners,
 * tactical pixels from the image's top left; local8: the image pixel each corner shows. The corners
 * go round the quad (triangles 0-1-2 and 0-2-3). The caller keeps the quad inside the frame's
 * rectangle. Cleared by GpuSprite_Clear_Warp and at the start of each frame.
 */
void GpuSprite_Set_Warp(float const * screen8, float const * local8);
void GpuSprite_Clear_Warp(void);
bool GpuSprite_Get_Mirror_Texture(uint16_t * tex_idx, uint16_t * depth_idx = nullptr);

bool GpuSprite_Init(void);
void GpuSprite_Shutdown(void);
bool GpuSprite_Is_Available(void);

// Drops the colour tables (theater change, relight, drawers freed).
void GpuSprite_Invalidate(void);

// BuildingTypeClass::Fetch_Z_Data biased a new copy of BUILDNGZ.SHP: the depths placed from the old one are read again.
void GpuSprite_Invalidate_Building_Z(void);

// Starts a frame's recording. Call before the tactical passes.
void GpuSprite_Begin_Frame(void);

// Bytes sent to the sprite pages since the start of the game.
uint64_t GpuSprite_Page_Bytes(void);

// Gives back the true-colour art of theatres that the map does not build on, with all that is known of it. Begin_Frame does it; a new map does it
// before its own art is asked for ahead, which would be dropped with it otherwise.
void GpuSprite_Take_Theater(void);

// A map is loaded: the first picture of it also makes ready what a zoom would draw (Warm_Up).
void GpuSprite_Match_Begins(void);

// One Draw_Shape call. x and y are the frame's top left relative to the window, after the
// centre and frame-offset adjustments. flags are the final ShapeFlags_Type bits. The z-shape
// arguments are Draw_Shape's own: z_shapefile may be NULL, zpoint_x/y is its final zpoint.
// The three Record functions return true only while GpuSprite_Skip_Cpu is on and the GPU will
// show this draw in the view (the CPU draw may then be skipped): a drawable record wholly inside
// the tactical rectangle, or any draw into the tile layer, which the view does not show.
bool GpuSprite_Record_Shape(Surface const & surface, ConvertClass const & convert, ShapeSet const * shapefile, int shapenum, int x, int y, Rect const & window, unsigned int flags, unsigned char const * remap, int height_offset, int zgrad, int intensity, ShapeSet const * z_shapefile, int z_shapenum, int zpoint_x, int zpoint_y);

// Bench only: [Benchmark] TwinLog=yes writes a [TWINLOG] line the first time each true-colour frame is drawn in view.
void GpuSprite_Set_Twin_Log(bool on);

// The Draw_Shape just recorded was drawn from its true-colour TC32 sidecar instead of the
// 8-bit frame. base_x/base_y are the position Tc32_Try_Draw_Shape was given.
void GpuSprite_Record_Tc32(ShapeSet const * shapefile, int shapenum, int base_x, int base_y, Rect const & window);

// The same with the true-colour art Draw_Shape already resolved (Tc32_Resolve_Shape): its sprite, the frame at scale 1
// and the drawer's lighting, none null. Asks the registry nothing again.
void GpuSprite_Record_Tc32_Resolved(ShapeSet const * shapefile, int shapenum, int base_x, int base_y, Rect const & window,
                                    tc32::TcSprite const * sprite, tc32::TcFrameRT const * frame, tc32::TcLight const * light);

// One Bit_Blit of an 8-bit block (voxel sprites and voxel shadows through Blit_Block, or a
// direct Bit_Blit). The arguments are Bit_Blit's own; the blitter is matched back to the
// flags that select it from convert, and the source pixels are copied for this frame.
bool GpuSprite_Record_Bit_Blit(Surface const & dest, ConvertClass const & convert, Blitter const * blitter, unsigned char const * remap, Rect const & dcliprect, Rect const & ddrect, Surface const & source, Rect const & scliprect, Rect const & ssrect, int zdepth, int zgrad, int intensity);

// One RLE_Blit of a cached voxel image (Techno_Blit_Voxel). rle_data holds width x height
// pixels in the shape RLE row format; flags are the ones RLEBlitter_From_Flags was given.
bool GpuSprite_Record_Rle(Surface const & dest, ConvertClass const & convert, unsigned int flags, void const * rle_data, int width, int height, Rect const & dcliprect, Rect const & ddrect, int zdepth, int zgrad, int intensity);

/*
 * True-colour voxel images (modernization/docs/true_32bit_colour.md, section 2; voxtc.h). The
 * next GpuSprite_Record_Rle takes the true-colour twin (width x height pixels of colour index |
 * shade code << 8, 0 transparent) kept on the GPU's voxel page under key. pixels may be NULL:
 * then the call only tells whether that key is on the page (true) and the caller must hand the
 * pixels in a second call. key 0 forgets the pending image. Voxel blocks recorded through
 * Bit_Blit (uncached voxels, the turret compositor) find theirs by themselves (voxtc.h
 * Build_Image). Only used on true-colour frames of the world view; compare frames and parity
 * frames draw the 8-bit images as before.
 */
// normals (optional, with pixels): each pixel's view-space normal code (voxtc.h NormalViewCode),
// kept in the page's alpha for the direction-aware light of the light pass (0 = none).
bool GpuSprite_Voxel_Tc_Next(uint64_t key, uint16_t const * pixels, int width, int height, uint8_t const * normals = nullptr);

/*
 * GPU voxels (gpuvoxel.h, modernization/docs/gpu_voxels.md). True-colour frames of the world
 * view only. GpuSprite_Gpu_Voxel_Page: the true-colour voxel page (as a bgfx texture index) and
 * the quadrant kept for the images the GPU makes; false when compute cannot write it.
 * GpuSprite_Casters_Active: unit shadows from lights are being recorded for the object drawn now.
 * The two record makers are GpuSprite_Record_Rle and GpuSprite_Record_Bit_Blit with the pixels
 * taken from the job's image instead (source rectangles in the job's source space). They return
 * false when the GPU will not show the draw; the caller then draws the object on the CPU.
 */
bool GpuSprite_Gpu_Voxel_Page(uint16_t * tex_idx, int * x0, int * y0, int * size);
bool GpuSprite_Casters_Active(void);
bool GpuSprite_Record_Gpu_Voxel_Rle(int job, Surface const & dest, ConvertClass const & convert, unsigned int flags, int width, int height, Rect const & dcliprect, Rect const & ddrect, int zdepth, int zgrad, int intensity);
bool GpuSprite_Record_Gpu_Voxel_Blit(int job, Surface const & dest, ConvertClass const & convert, Blitter const * blitter, Rect const & dcliprect, Rect const & ddrect, Rect const & scliprect, Rect const & ssrect, int zdepth, int zgrad, int intensity);

// Keeps the CPU composite of a compare frame as the reference.
void GpuSprite_Capture_Cpu_Compare(int frame, Surface & composite);

// Colour precision of the next GpuSprite_Submit, set by the terrain pass to its own mode for the
// frame (gputerrain.h). True colour: colour tables at 8 bits per channel, lighting interpolated
// between level rows, TC32 frames drawn from their RGBA art. A frame with a compare capture is
// always drawn in parity whatever is asked here.
void GpuSprite_Set_True_Colour(bool on);

// Draws the frame's records. The handles are bgfx indices owned by the terrain pass.
// tex_band_remap is no longer read: the sprite pass builds its own band tables per level count.
void GpuSprite_Submit(uint16_t view_objects, uint16_t view_readback, uint16_t fb_world, uint16_t tex_world_color, uint16_t tex_light, uint16_t tex_band_remap, int tactw, int tacth, float const * proj, int world_ss = 1);

/*
 * Record lifetime (2026-11-15). Records point into game data (drawers, remaps, shape sets) that
 * may be freed once the frame that recorded them is finished, so the frame is emitted ("baked")
 * when its recording ends and the submit, whenever the present comes, only draws what was baked.
 * GpuSprite_Bake: emits the recorded frame now (gputerrain.cpp, at the end of the recording).
 * GpuSprite_End_Recording: the frame's recording is over (GScreenClass::Render, before its
 * present). GpuSprite_Render_Ended: the render returned (after its present, taken or held back).
 * GpuSprite_Is_Recording: a world view frame is being recorded; a present now would show half
 * of it, so the presenter waits (counted by GpuSprite_Note_Mid_Frame_Present).
 * GpuSprite_Defer_Delete: hands over a delete of something records may point at; returns false
 * when no record is pending (then the caller deletes at once, exactly as before). The delete
 * runs once the records are baked or dropped.
 */
void GpuSprite_Bake(int tactw, int tacth, int world_ss = 1);
void GpuSprite_End_Recording(void);
void GpuSprite_Render_Ended(void);
bool GpuSprite_Is_Recording(void);

// Records made so far this frame (view diagnosis, viewdiag.h).
int GpuSprite_Record_Count(void);

// Describes record index into text (view diagnosis); false when there is none.
bool GpuSprite_Describe_Record(int index, char * text, int size);
void GpuSprite_Note_Mid_Frame_Present(void);
bool GpuSprite_Defer_Delete(void (*fn)(void *), void * ptr);

/*
 * Stealth (gpu_water_stealth.md). GpuSprite_Tag_Cloak: the record made last is the image of a
 * cloaked or (de)cloaking object the player may see (cloak.cpp calls it only after every
 * visibility test); its silhouette will refract the world in the scene pass. x0..y1: the
 * object's rectangle, view pixels; the record must overlap it. Params as cloak.cpp computes them
 * (phase, distortion strength, edge highlight, sweep progress). Returns false when nothing was
 * tagged (the caller then keeps its old elliptical field). Only on frames the GPU draws the world.
 * GpuSprite_Get_Atlas: the 8-bit sprite atlas the silhouettes are read from, and its size.
 */
bool GpuSprite_Tag_Cloak(int x0, int y0, int x1, int y1, float phase, float strength, float edge, float sweep);
/*
 * Stealth on buildings (gpu_water_stealth.md section 2.1). Between Begin and End every world
 * record made belongs to owner's silhouette; all records of one owner in a frame (body, bib,
 * door, turret, overlays, its animations, drawn in any order) are joined into one silhouette at
 * the bake. GpuSprite_Tag_Cloak on such a record is taken in by the group (returns true, no
 * per-image silhouette). owner is only compared, never read. Begin returns the group open
 * before it, to hand back to End (calls nest). Only on frames the GPU draws the world; a call
 * at any other time does nothing.
 */
int GpuSprite_Begin_Cloak_Group(void const * owner, float phase, float strength, float edge, float sweep);
void GpuSprite_End_Cloak_Group(int previous);
// Closes whatever group is open (a vehicle drawn through a factory door is not the building);
// hand the result to GpuSprite_End_Cloak_Group to reopen it.
int GpuSprite_Suspend_Cloak_Group(void);
bool GpuSprite_Get_Atlas(uint16_t * tex_idx, int * size);

void GpuSprite_On_Frame_End(uint32_t completed_frame);
