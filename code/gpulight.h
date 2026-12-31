/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "gpufield.h"
#include "gpupost.h"

#include <algorithm>
#include <cstdint>

static constexpr int GPU_LIGHT_TILE_BATCH_MAX = 16000;

/// Number of transient VB/IB batches needed to submit `total` tiles within 16-bit index limits.
inline int GpuLight_Tile_Batch_Count(int total, int batch_max = GPU_LIGHT_TILE_BATCH_MAX)
{
	if (total <= 0 || batch_max <= 0) {
		return 0;
	}
	return (total + batch_max - 1) / batch_max;
}

/// Start index and tile count for batch `batch_index` when chunking `total` tiles by `batch_max`.
inline void GpuLight_Tile_Batch_Bounds(int total, int batch_index, int batch_max, int & start, int & count)
{
	if (total <= 0 || batch_index < 0 || batch_max <= 0) {
		start = 0;
		count = 0;
		return;
	}
	int const offset = batch_index * batch_max;
	if (offset >= total) {
		start = 0;
		count = 0;
		return;
	}
	start = offset;
	count = std::min(batch_max, total - offset);
}

/*
 * GPU world view light pass (modernization/docs/gpu_lighting.md). Render-only.
 *
 * While the GPU draws the world (GpuSprite_Skip_Cpu) the ground lights and the transient glows
 * are no longer flat glows over the picture: tactical.cpp gathers them once per rendered frame
 * into two lists of world lights, and the backend applies them per pixel with each pixel's
 * world position, rebuilt from the world depth target (ground position from the depth's ground
 * row, height from how far the pixel sits above that row):
 *   WORLD: structure lights, structure lamps (flares), light tower pools, vehicle and infantry
 *          head- and taillights, Tiberium. Applied right after the world target is shown and
 *          before the weather grade, so the grade, clouds and dust shade them as they shaded the
 *          ground glows.
 *   FLASH: muzzle flashes, explosions, laser ends, sonic waves, firestorm and laser fence glows.
 *          Applied after every weather operation and the haze, where the transient glows were
 *          (no grade, cloud, dust or flash), under the interface and the soft shroud.
 * Both blend as the old glows did (screen: dst + c (1 - dst), combined over the lights in one
 * product, so the order does not matter). Pixels drawn by units, infantry and aircraft carry a
 * mark in the world target's alpha (gpusprite.h GpuSprite_Set_Object_Light): the WORLD list
 * leaves them alone, they are lit per object in the sprite pass instead; the FLASH list lights
 * them with the old screen ellipse (their depth is the ground behind them, units write none).
 *
 * Cost: lights are binned on the CPU into 64 x 64 pixel tiles; one quad per tile that any light
 * reaches, one draw per list and piece; the shader loops over that tile's lights only. The lists, the
 * tile entries and the data texture grow with what a frame holds (gpulight.cpp); nothing is uploaded or
 * drawn when no light is in view.
 */

enum {
	GPU_LIGHT_POINT = 0,	// Sphere of radius Reach round (X, Y, Z); vertical distance times KZ.
	GPU_LIGHT_DISC = 1,		// Ground disc lit evenly to KZ x Reach, then a soft rim (light tower pool).
	GPU_LIGHT_POOL = 2,		// One headlight pool: a ground disc cut to its lamp's beam.
	GPU_LIGHT_FLARE = 3		// A lamp on structure art: screen-space core or halo (view pixels), emissive.
};

enum {
	GPU_LIGHT_WORLD = 0,
	GPU_LIGHT_FLASH = 1,
	GPU_LIGHT_LISTS = 2
};

enum {
	GPU_LIGHT_OBJECTS_ONLY = 1,	// Lights only what stands above the ground (Tiberium: the haze lights the ground).
	GPU_LIGHT_STREAK = 2,		// Flare: add the horizontal lens streak.
	GPU_LIGHT_SHADOW = 4,		// POINT / POOL: structures and high ground block it per pixel (soft shadows).
	GPU_LIGHT_NOT_UNITS = 8,	// Never lights vehicle pixels lit per pixel (spill lights, which the per-object light never took).
	GPU_LIGHT_LAMP = 16,		// POINT: a lamp on structure art; lights the ground, units and trees, not building bodies.
	GPU_LIGHT_LAMP_KEY = 32,	// With GPU_LIGHT_LAMP: a building's key light from the lamps near it; lights only that building (ScreenX, ScreenY: footprint lat and dep centre), in screen space by its baked normals.
	GPU_LIGHT_PANEL = 64,		// POINT: a lamp post downlight (diffused circular ground glow, gentle forward hood bias, screen-blended).
	GPU_LIGHT_SOFT = 128,		// POINT: a broad glow (Tiberium): a smooth bell over the distance on the light's own level, read from the pixel's screen row, not from the sprite's depth key that steps once per cell.
	GPU_LIGHT_OWN_FALLOFF = 256,	// POINT: keeps its own (1 - d^2)^2 falloff under the spotlight styles instead of the tower pool's flat top; the blend is still the pool's (fires).
	GPU_LIGHT_DIFFUSE = 512,	// POINT: an alpha image drawn as light (TSTLAMP's ALPHATST): its cone with a smooth edge (alphalight.h Diffuse_Profile), multiplying the colour the other lights made.
	GPU_LIGHT_OWN_BODY = 1024,	// POINT: a structure's light on its own body only (ownbodylight.h; ScreenX, ScreenY: its building's key), in screen space from the pixel (X, Y, Z) projects to, by the baked normals. With GPU_LIGHT_LAMP it blends as lamp light.
	GPU_LIGHT_POOL_TIGHT = 2048,	// POOL: tight armored/tactical beam profile (sharper central hotspot, narrower spill).
	GPU_LIGHT_UNIT_FLARE = 4096	// FLARE: unit headlamp/optic flare allowed over marked unit pixels (VOX_MARK).
};

/*
 * Look values of the shadows, the simulated HDR and the bloom (docs/gpu_lighting.md section 13).
 * The shaders take them as uniforms from gpulight.cpp; this is the only place they are set.
 */
namespace GpuLightLook {
	// Shadows (fs_worldlight.sc Shadow): the ray from a pixel to its light is sampled against the
	// occluder height map (ground height, plus visible structures' tops, per cell, bilinear).
	static constexpr float SHADOW_START = 96.0f;		// Leptons from the pixel before the first sample (a facade does not shade itself).
	static constexpr float SHADOW_STEP = 160.0f;		// Leptons between samples (a one-cell wall is never stepped over).
	static constexpr int SHADOW_MAX_STEPS = 12;
	static constexpr float SHADOW_BIAS = 72.0f;			// An occluder must stand this far above the ray to start shading (ramps, rounding).
	static constexpr float SHADOW_SOFT = 96.0f;			// ... and this much more for full shade, near the pixel;
	static constexpr float SHADOW_SOFT_GROW = 0.25f;	// ... plus this share of the distance (wider penumbra farther from the pixel).
	static constexpr float SHADOW_MIN_WEIGHT = 1.0f / 512.0f;	// Lights weaker than this at a pixel are not traced.
	static constexpr float SHADOW_DEPTH = 1.0f;			// How much of the light a full shadow removes.
	// Source heights and own clear radius (tactical.cpp gather).
	static constexpr float SHADOW_STRUCTURE_LIFT = 0.75f;	// Structure light: this share of the building's height (200 x art Height=).
	static constexpr float SHADOW_UNIT_LIFT = 24.0f;		// Head- and taillight dots: leptons above their point.
	static constexpr float SHADOW_FLASH_LIFT = 48.0f;		// Flashes: leptons above their point.
	static constexpr float SHADOW_FLASH_CLEAR = 64.0f;		// Flashes: no occluder this close to the source.
	static constexpr float FLASH_VERTICAL = 0.5f;			// Flashes: height distance counts this much, so a blast lights a cliff face up its height.
	// Light tower pools (2026-11-15): the lamp stands this many leptons above the tower's centre,
	// the point its beam lines are drawn from (blight.cpp BuildingLightClass::Draw_It, there.Z + 430).
	static constexpr float SHADOW_TOWER_LAMP_Z = 430.0f;
	// The pool's cone is projected from a point this many times its ground distance from the lamp above the pool
	// (at least the lamp): from the real lamp a grazing cone threw each terrain level a pool radius aside.
	static constexpr float TOWER_CONE_STEEP = 2.0f;
	/*
	 * Light tower pools multiply the ground's own colour instead of adding a flat cream to it
	 * (fs_worldlight.sc Pool_Add, docs/gpu_lighting.md): the ground's detail and hue stay.
	 */
	static constexpr float POOL_MULT_SHARE = 0.75f;		// Share of the pool's light taken as a multiple of the pixel colour; the rest is the screen add.
	static constexpr float VEHICLE_GAIN = 1.45f;			// Vehicle lamp strength over the original glow.
	static constexpr float VEHICLE_SATURATION = 1.5f;		// Vehicle lamp colour saturation over the original glow (1 = unchanged).
	static constexpr float POOL_MULT_GAIN = 1.8f;		// Multiple per unit of the light (about the mean lift the screen add gave on mid ground by day).
	static constexpr float POOL_MULT_DARK_REF = 0.4f;	// Luminance of the ground around a pixel under which the multiple grows (a pool still shows on night ground) ...
	static constexpr float POOL_MULT_DARK_MAX = 4.0f;	// ... up to this many times.
	/*
	 * A tower's beam on structures and objects that stand in its cone (fs_worldlight.sc Tower_Face,
	 * docs/gpu_lighting.md): shares of the pool's own light at the same place in the cone.
	 */
	static constexpr float TOWER_FACE_GAIN = 1.0f;		// Times the cosine to the lamp (a wall squarely facing a lamp ~1000 away takes 0.92, a roof 0.39).
	static constexpr float TOWER_FLAT_SHARE = 0.35f;	// Facing unknown (no box, no maps): about a unit's foot share (0.352).
	static constexpr float TOWER_NEAR_MAX = 1.0f;		// Inverse-square gain of a surface nearer the lamp than the pool, at most (no wall brighter than the pool).
	static constexpr float TOWER_BOX_GAP = 640.0f;		// Leptons of X + Y a footprint box hit may stand from the depth key's point (the shared z-shape's error).
	/*
	 * A structure pixel whose building is known from its depth key (v22) sits on that building's body box: the
	 * foundation less its flat pad cells, as high as its art (tactical.cpp Gpu_Light_Body_Box). Its roof takes the
	 * pool as the ground does; a face takes the beam from the lamp, or this share of the lit ground in front of it
	 * (bounce), whichever is more.
	 */
	static constexpr float TOWER_SPILL = 0.40f;			// Bounce share at the face's foot ...
	static constexpr float TOWER_SPILL_TOP = 0.50f;		// ... times this at the body box's top.
	static constexpr float TOWER_SPILL_OUT = 96.0f;		// Leptons in front of the face the lit ground is read at.
	/*
	 * Low walls (wall overlays and wall-like structures: sandbags, concrete and Nod walls, Firestorm plates, laser
	 * fence sections). A tower beam places their pixels on the box of their cell, as high as their art
	 * (GpuLight_Low_Occluders, fs_worldlight.sc u_wlLow), not as an upright card standing on the frame's bottom row.
	 */
	static constexpr float LOW_WALL_MAX = 208.0f;		// The tallest such wall (leptons): how far up the view ray its cell is looked for.
	static constexpr float LOW_WALL_KEY_BACK = 96.0f;	// Leptons of X + Y behind its cell the depth key may place the foot of its art ...
	static constexpr float LOW_WALL_KEY_FRONT = 128.0f;	// ... and in front of it.
	/*
	 * The body box's roof stands at a height per screen column of the type's frame 0 (ee22): the height that puts the
	 * column's top pixel on the box's back edge, with plateaus narrower than ROOF_SPIKE_COLS removed (chimneys,
	 * antennas, lamps) and a triangle blur over ROOF_BLUR_COLS, never below ROOF_FLOOR. Art above that roof lies on
	 * the box's back edge. The roof and face rules are blended over ROOF_EDGE_ROWS view rows each side of the roof's
	 * front edge.
	 */
	static constexpr int ROOF_SPIKE_COLS = 9;
	static constexpr int ROOF_BLUR_COLS = 25;
	static constexpr float ROOF_FLOOR = 24.0f;
	static constexpr float ROOF_EDGE_ROWS = 3.0f;
	/*
	 * Lamp light (r20-light, R13; fs_worldlight.sc POINT with GPU_LIGHT_LAMP): every lamp on structure art is
	 * also a small point light standing just in front of the face it sits on, with the shadow trace; it
	 * lights the ground, units and trees. Building bodies take one key light each instead (GPU_LIGHT_LAMP_KEY):
	 * the lamps within LAMP_KEY_CELLS of the footprint summed at their weighted centre, lit in screen space by
	 * the baked normal averaged over a few texels, plus LAMP_FILL of it evenly over the body.
	 */
	static constexpr float LAMP_REACH = 340.0f;			// Body lamps (windows, floodlights), leptons.
	static constexpr float LAMP_REACH_BLINK = 260.0f;	// Animation lamps (beacons, blinkers).
	static constexpr float LAMP_GAIN = 0.40f;			// Light colour = lamp colour x flare strength x this.
	static constexpr float LAMP_GAIN_BLINK = 1.00f;		// Animation lamps: their flare strength carries the 0.45 overlay scale.
	static constexpr float LAMP_STANDOFF = 0.30f;		// The lamp's distance off its surface, share of its reach (screen space).
	static constexpr float LAMP_FLOOR = 0.55f;			// Share kept on a surface turned away from the lamp ...
	static constexpr float LAMP_PEAK = 1.10f;			// ... and on one facing it squarely.
	static constexpr float LAMP_AO = 0.3f;				// Baked AO's share of the darkening.
	static constexpr float LAMP_EMISSIVE = 0.65f;		// Extra light on emissive (window, panel) pixels near a lamp, times the emissive value.
	static constexpr float LAMP_NORMAL_STEP = 2.0f;		// Texels between the 3 x 3 taps the lamp's normal is averaged over (a 5 x 5 box).
	static constexpr float LAMP_FILL = 0.25f;			// Share of the key light laid evenly over the whole body.
	static constexpr float LAMP_KEY_CELLS = 2.0f;		// Lamps this many cells or nearer to a footprint light it.
	static constexpr float LAMP_KEY_REACH = 1.5f;		// Key light reach, times the footprint diagonal ...
	static constexpr float LAMP_KEY_REACH_MIN = 384.0f;	// ... at least, leptons ...
	static constexpr float LAMP_KEY_REACH_MAX = 768.0f;	// ... at most.
	static constexpr float LAMP_KEY_BLINK_SHARE = 0.03f;	// A blinker's share in its building's body key light.
	static constexpr float LAMP_SMOOTH = 0.045f;		// Seconds: a building's summed lamp light follows its lamps in real time.
	static constexpr float LAMP_FRONT = 48.0f;			// Leptons the lamp stands in front of its face.
	static constexpr float LAMP_CLEAR = 72.0f;			// Shadow trace clear radius round the lamp.
	static constexpr int LAMP_LIGHTS_PER_BUILDING = 2;	// Body lamp lights a building throws at most (strongest first, then by place).
	static constexpr int LAMP_BLINK_LIGHTS_PER_BUILDING = 6;	// Blinker and vent lights a building throws at most, besides its body lamps.
	static constexpr float LAMP_MIN_STRENGTH = 0.08f;	// Flares weaker than this throw no lamp light.
	static constexpr float LAMP_BLOOM = 0.15f;			// Soft bloom flare round an animation lamp: share of its strength ...
	static constexpr float LAMP_BLOOM_BODY = 0.05f;		// ... round a body lamp;
	static constexpr float LAMP_BLOOM_PULSE = 0.04f;	// ... round a status dot (STRUCTURE_ANIM_PULSE);
	static constexpr float LAMP_BLOOM_RADIUS = 2.6f;	// ... radius, times the halo's.
	static constexpr int LAMP_BLINK_HALO_PX = 7;		// A blinker's halo radius, screen pixels: its light on the art falls off within a few pixels of the lamp.
	static constexpr float LAMP_BLINK_BLOOM_RADIUS = 1.5f;	// A blinker's bloom radius, times that.
	static constexpr float LAMP_BLINK_Z = 110.0f;		// A blinker's (or vent's) ground light stands at most this high (leptons), so its pool reaches the ground.
	static constexpr float LAMP_KEY_VENT_SHARE = 0.0f;	// A placed vent's share in its building's body key light: none, so the hull is not lifted; the vent keeps its halo and its ground pool.
	static constexpr float LAMP_POOL_GAPOWR = 0.75f;	// The GDI power plant tower's ground pool: reach and gain, share.
	static constexpr int LAMP_PAINT_PATCH = 40;			// A lit patch of the owner's colour this big or bigger is paint, not a lamp.
	/*
	 * Animation lamps by kind (structlights.h Structure_Anim_Lamps): a blinker's light is held between
	 * BLINK_LOW and 1 and eases toward its frame (rising over BLINK_RISE, falling over BLINK_FALL seconds); a chase
	 * or running light stands still at its loop's mean place between CHASE_LOW and 1 by the frame's lit share;
	 * a status dot throws no light.
	 */
	static constexpr float LAMP_BLINK_LOW = 0.30f;
	static constexpr float LAMP_BLINK_RISE = 0.06f;
	static constexpr float LAMP_BLINK_FALL = 0.055f;
	static constexpr float LAMP_CHASE_LOW = 0.25f;
	// A damaged building's lamps waver smoothly at this rate (value noise) between DAMAGE_LOW and 1.
	static constexpr float LAMP_DAMAGE_HZ = 1.5f;
	static constexpr float LAMP_DAMAGE_LOW = 0.80f;
	/*
	 * Lamp light multiplies the colour drawn now toward the surface's daylight colour (the night headroom H,
	 * GpuLightView): colour x (1 + (H - 1) x S'), S the lamp lights at the pixel summed and S' = cap x (1 -
	 * exp(-S / cap)) with cap LAMP_LIFT_MAX, a soft knee. It never passes the daylight colour, so texture and
	 * house colour stay.
	 */
	static constexpr float LAMP_LIFT_MAX = 0.46f;
	/*
	 * Light posts (d22, tactical.cpp; fs_worldlight.sc GPU_LIGHT_PANEL): the rules light of a post comes from its lamp
	 * panels, found in the post's art (GALITE frame 0: two pale panels either side of the head, facing +Y and +X, 19 px
	 * above the foot). Each panel shows a flare and throws a softly diffused circular downlight pool from head height.
	 */
	static constexpr float PANEL_REACH = 1800.0f;		// Leptons (~7x cell reach, wide feathered skirt to zero).
	static constexpr float PANEL_SHARE = 0.78f;			// Each panel's strength, tuned so two panels combine cleanly with multiplicative ground tint.
	static constexpr float PANEL_BACK = 0.78f;			// Residual share behind the arm so the pool diffuses seamlessly round the pole.
	static constexpr float PANEL_OUT = 40.0f;			// Leptons the panel overhangs from the post's centre.
	static constexpr float PANEL_ROWS = 22.0f;			// Screen rows the panels stand above the post's foot (the cell centre).
	/*
	 * Unit shadows from lights (2026-11-15, fs_worldlight.sc Caster_Occ, tactical.cpp
	 * Gpu_Light_Object). Each vehicle, aircraft or infantryman casts from its CAST_LIGHTS
	 * strongest lights: its outline (vehicles, aircraft: the 8-bit image in the sprite atlas;
	 * infantry: a soft ellipse) stood up across the light's direction at the unit's drawn
	 * position and projected from the light's source onto whatever lies behind it. It only
	 * removes that light's own share at the pixel (never below the unlit picture).
	 */
	static constexpr int CAST_LIGHTS = 2;					// Lights a unit casts from, strongest first.
	static constexpr float CAST_MIN = 0.03f;				// Light at the unit (peak channel x weight) below which it casts nothing,
	static constexpr float CAST_FULL = 0.15f;				// ... and from which it casts at full strength.
	static constexpr float CAST_DEPTH = 0.85f;				// Share of the light a full unit shadow removes.
	static constexpr float CAST_MAX_LEN = 768.0f;			// Leptons from the unit at most (three cells); fades over the last 40%.
	static constexpr float CAST_OWN_RADIUS = 160.0f;		// Lights whose source is this close to the unit are its own lamps: no shadow.
	static constexpr float CAST_SOFT_PX = 1.25f;			// Outline blur near the unit (image pixels) ...
	static constexpr float CAST_SOFT_GROW = 0.008f;			// ... plus this per lepton from the unit (wider penumbra farther away).
	static constexpr float CAST_INF_RADIUS = 30.0f;			// Infantry ellipse: half width (leptons) ...
	static constexpr float CAST_INF_HEIGHT = 140.0f;		// ... and height above the feet.
	static constexpr float CAST_INF_SOFT = 0.35f;			// ... soft edge (share of the radius), plus the growth above.
	static constexpr float CAST_FOG_STEP = 128.0f;			// Fog / shroud test spacing along the shadow (leptons); it stops before the first such cell.
	static constexpr int CAST_MAX = 65536;					// Casters a frame (both kinds), a bound no view reaches; more are dropped and counted.
	static constexpr int CAST_MAX_PER_TILE = 2048;			// As the caster loop of fs_worldlight.sc.
	/*
	 * Direction-aware light on vehicles (2026-11-15, fs_gpusprite.sc; voxel images drawn from
	 * their true-colour twin, which carries each voxel's view-space normal). The object light's
	 * gain is scaled per pixel by mix(1, k, share x DIR_STRENGTH), k = mix(DIR_FLOOR, DIR_PEAK,
	 * f), f = clamp((n . L + DIR_WRAP) / (1 + DIR_WRAP)), L the light's main direction, share
	 * how much of the light comes from it. Over evenly spread normals f averages 0.375, so k
	 * averages 0.55 + 1.2 x 0.375 = 1.0: a vehicle keeps about the same overall lift. A vehicle
	 * with no light is unchanged (zero gain).
	 */
	static constexpr float DIR_WRAP = 0.5f;			// Light reaching past the terminator (soft, forgiving of coarse normals).
	static constexpr float DIR_FLOOR = 0.55f;		// Gain kept on faces turned fully away (never black).
	static constexpr float DIR_PEAK = 1.75f;		// Gain on faces square to the light.
	static constexpr float DIR_STRENGTH = 1.0f;		// Overall share of the effect.
	/*
	 * Vehicles lit per pixel (option C of the offline demo, modernization/tools/voxeldemo; docs/
	 * gpu_lighting.md section 18). GPU voxel vehicles with per-pixel depth leave the per-object
	 * gain off and the light pass lights each of their pixels from its own position and voxel
	 * normal: per light a = colour x w x k x VOX_GAIN, k = mix(DIR_FLOOR, DIR_PEAK, f) as above
	 * with that light's own direction, combined as 1 - product (1 - a), then colour x (1 +
	 * OBJ_GAIN x that). No specular, no darkening. VOX_GAIN is the demo's calibration: the mean
	 * added light over 12 vehicles in 8 lit scenes equals the per-object light's.
	 */
	static constexpr float VOX_GAIN = 1.288f;
	static constexpr float VOX_OBJ_GAIN = 2.0f;		// tactical.cpp GPU_LIGHT_OBJECT_GAIN.
	static constexpr int SPAN_MARK = 6;				// World alpha of a steel truss bridge: lit as any deck, left out of the mirror's search (fs_waterfx.sc, fs_worldlight.sc).
	static constexpr int VOX_MARK = 204;			// World alpha of such a pixel (0 .. 255; any other unit mark is 255 or a blend).
	/*
	 * Side and height on buildings (2026-11-15, fs_worldlight.sc Building_Factor; no face map,
	 * no roof/wall classification). On a building's pixels a light's added share is scaled by
	 *   side:   1 - BLD_SIDE x g x S(s), s = the pixel's position across the footprint (-1 .. 1,
	 *           from the screen column, continuous over every sprite of the building) times the
	 *           across-share of the light's direction to the building; S a smooth cubic;
	 *           g = 0 for a light over or inside the footprint, 1 once it is BLD_SIDE_FAR
	 *           footprint half widths away horizontally (and less the higher it stands);
	 *   height: 1 + BLD_HEIGHT x q x (0.5 - hn), hn = 0 at the footprint's front base, 1 at the
	 *           art height's top (screen rows), q = 1 for lights at ground level, 0 for lights
	 *           standing at the building's top or above.
	 * Both average 1 over a building, so a night base keeps its overall level; a building with
	 * no light is unchanged; the far side keeps 1 - BLD_SIDE at least.
	 */
	static constexpr float BLD_SIDE = 0.40f;
	static constexpr float BLD_SIDE_FAR = 1.5f;		// Light this many half widths away: full side bias (from 0.5).
	static constexpr float BLD_HEIGHT = 0.40f;		// Base 1.2 x, top 0.8 x for ground-level lights.
	static constexpr float BLD_ELEV_LO = 8.0f;		// Pixels this little above the building's base are ground: no change,
	static constexpr float BLD_ELEV_HI = 40.0f;		// ... fully affected from here (smooth).
	// A structure-material pixel BLD_FLAT_LO leptons or less above its building's base is flat ground (a bib or door
	// pad, drawn flat: its depth decodes one row, about 9 leptons, above the base), body from BLD_FLAT_HI.
	static constexpr float BLD_FLAT_LO = 20.0f;
	static constexpr float BLD_FLAT_HI = 40.0f;
	static constexpr float BLD_EDGE_PX = 16.0f;		// The effect fades to none over this many pixels at the building's screen box.
	static constexpr float BLD_MARGIN = 128.0f;		// Leptons the box reaches past the footprint across the screen.
	static constexpr int BLD_MAX = 32768;			// Buildings a frame, a bound no view reaches (every Firestorm wall section is one).
	static constexpr int BLD_MAX_PER_TILE = 1024;	// As the building loops of fs_worldlight.sc.
	// Simulated HDR (fs_hdrresolve.sc): flash energy E = sum of -ln(1 - a) per light (a float
	// target), shown as S + (1 - S)(1 - exp(-E)); energy past HDR_HOT is "beyond white".
	static constexpr float HDR_HOT = 2.6f;				// Above any single flash (strength cap 0.92: -ln(0.08) = 2.53); only piled-up flashes pass it.
	static constexpr float HDR_SPILL = 0.30f;			// Share of the hottest channel's energy past HDR_HOT poured into every channel (white-hot cores).
	static constexpr float HDR_A_MAX = 0.999f;			// One light's share is capped here (keeps E finite).
	// Bloom (fs_hdrbloom.sc): only the energy past HDR_HOT, four levels from half size.
	static constexpr float BLOOM_GAIN = 0.45f;			// Blurred over-range energy added back as energy.
	static constexpr int BLOOM_MARGIN = 288;			// View pixels the resolve reaches past the flash tiles (the blur's reach).
}

/*
 * The lists, the tile entries and the data texture grow with what a frame holds, so these are bounds on a
 * runaway frame, not budgets: a night base of 196 powered structures behind 736 active Firestorm wall sections
 * at 3840 x 2160 asks for 11,886 lights and 330 in its fullest tile. A tile over its bound keeps its first
 * lights in the order they were added and shows as a square block of missing light; what is lost is counted
 * (GpuLightLossStats, the [GPULIGHT_LOSS] log line).
 */
static constexpr int GPU_LIGHT_MAX = 131072;			// Both lists together.
static constexpr int GPU_LIGHT_FLASH_RESERVE = 16384;	// Places of them the WORLD list leaves for the FLASH list.
static constexpr int GPU_LIGHT_TILE = 64;			// Binning tile, view pixels.
static constexpr int GPU_LIGHT_MAX_PER_TILE = 4096;	// As the light loops of fs_worldlight.sc.

struct GpuWorldLight {
	int Kind = GPU_LIGHT_POINT;
	int Flags = 0;
	// Leptons (Z = height). FLARE: X, Y = view pixel of the lamp, Z = the view ground row of its
	// structure's front corner (anything whose depth is nearer than that row hides it).
	float X = 0.0f, Y = 0.0f, Z = 0.0f;
	float Reach = 0.0f;					// Leptons; FLARE: radius in pixels.
	float R = 0.0f, G = 0.0f, B = 0.0f;	// Peak colour (colour times strength), 0..1.
	float KZ = 1.0f;					// POINT: vertical distance factor. DISC: evenly lit share of Reach.
	float LampX = 0.0f, LampY = 0.0f, LampZ = 0.0f;	// POOL: the lamp (leptons). DISC: the tower's lamp (shadow source).
	float Cut = 0.0f;					// POOL: no light past this distance along the beam (occlusion).
	float DirX = 0.0f, DirY = 0.0f;		// POOL: the beam's ground direction (unit vector). POINT with GPU_LIGHT_PANEL: the way the panel faces.
	float Slope = 0.0f;					// POOL: beam height lost per lepton along the beam.
	float Start = 0.0f;					// POOL: no light nearer the lamp than this along the beam (its lower edge meets the ground).
	float BeamW0 = 0.0f;				// POOL: unified tapered ground beam half-width at the lamp (leptons; > 0 enables tapered beam).
	float BeamSpread = 0.0f;			// POOL: unified tapered ground beam half-width growth per lepton along the beam.
	float BeamHalf = 0.0f;				// POOL: pair half-spacing between left and right headlamps (leptons; 0 = single lamp).
	float ScreenX = 0.0f, ScreenY = 0.0f, ScreenR = 0.0f;	// FLASH list: the old glow (view pixels) for marked pixels.
	// GPU_LIGHT_SHADOW: POINT: the shadow source stands at (X, Y, ShadowZ); POOL: at the lamp.
	// No occluder within Clear leptons (ground distance) of the source counts (its own structure).
	float ShadowZ = 0.0f;
	float Clear = 0.0f;
	// POINT: the footprint radius (leptons) of the structure whose own light this is, or 0. Its
	// body above the ground within that radius keeps a fifth of the light at most (fs_worldlight.sc).
	float OwnRadius = 0.0f;
	float ShadowOff = 0.0f;				// POINT: share of its traced shadow left out (0: full shadow).
	float ConeZ = 0.0f;					// DISC: height of the point its cone is projected from (0: the lamp).
	// POINT with GPU_LIGHT_DIFFUSE: the rim and the fade's half-width as shares of Reach, the cone's value at the rim, and
	// the cell shade at the light (daylight 1), past which the terrain eased the image's lift into the headroom.
	float DiffuseRim = 0.0f, DiffuseEdge = 0.0f, DiffuseCone = 1.0f, DiffuseShade = 0.0f;
};

struct GpuLightView {
	int TacPixelX = 0;
	int TacPixelY = 0;
	int Width = 0;				// Tactical view (world target) size.
	int Height = 0;
	float DepthBias = 0.0f;		// World depth = 0x8000 - ground row + bias (calibrated as the weather does).
	float ZPixPerLepton = 0.0f;	// Screen pixels per lepton of height.
	// How many times as much the normals of houses and of terrain things count for the lights (gpumaterial.h LAMP_NIGHT_*).
	// Above 1 the lamp posts (GPU_LIGHT_PANEL) light them by the side that is turned to the lamp.
	float ReliefHouses = 1.0f;
	float ReliefThings = 1.0f;
	// Water glints (docs/gpu_water_stealth.md section 3): lights glint on water pixels (the terrain
	// pass marks them in the world alpha). On the same render clock as the terrain's water.
	bool Water = false;
	float WaterClock = 0.0f;
	// Wet pavement (docs/gpu_weather_surfaces.md section 2): lights reflect on pavement the terrain
	// pass marked as wet. Wetness and falling rain 0..1 (IonStormClass::Render_Surface_State); 0: off.
	float PaveWet = 0.0f;
	float PaveRain = 0.0f;
	bool UrbanRain = false;		// True on THEATER_TOKYO: stronger wet-road neon/streetlamp glare & canal ribbons (rainlook.h).
	// Lamp light (GpuLightLook LAMP_LIFT_MAX): daylight colour over the colour drawn now, for the ground and
	// terrain objects, and for technos (drawn with the night floor). 1 by day.
	float NightHeadroom = 1.0f;
	float NightHeadroomObject = 1.0f;
	// Per channel, daylight tint over the tint drawn now (moonlight blue, storm tint); multiplies both headrooms.
	float NightTint[3] = { 1.0f, 1.0f, 1.0f };
};

/*
 * A unit's shadow from one WORLD light (GpuLightLook CAST_*). Plain values only: everything is
 * captured when the frame is recorded (tactical.cpp: the light, the unit's drawn position, the
 * fades) or baked (gpusprite.cpp: the image's place in the 8-bit atlas, which stays valid until
 * the next bake), never read from game data at present time.
 */
enum {
	GPU_CAST_OUTLINE = 0,		// The 8-bit image's outline (sprite atlas).
	GPU_CAST_ELLIPSE = 1		// A soft upright ellipse (infantry).
};

struct GpuLightCaster {
	int Light = -1;				// Index of the light in the WORLD list (GpuLight_Add's return).
	int Shape = GPU_CAST_OUTLINE;
	float GX = 0.0f, GY = 0.0f, GZ = 0.0f;		// The unit's drawn centre (leptons).
	float SX = 0.0f, SY = 0.0f, SZ = 0.0f;		// The light's shadow source (leptons).
	float Strength = 0.0f;		// 0..1: how much of the light the shadow removes at most.
	float MaxLen = 0.0f;		// Leptons from the unit; shortened before fog or shroud.
	// OUTLINE: the image's place and size in the 8-bit atlas, and its top left (view pixels).
	// ELLIPSE: AX = half width, AY = height (leptons).
	float AX = 0.0f, AY = 0.0f, W = 0.0f, H = 0.0f;
	float OX = 0.0f, OY = 0.0f;
};

// The light pass can run (its program exists).
bool GpuLight_Init(void);
void GpuLight_Shutdown(void);
bool GpuLight_Is_Available(void);

// One rendered frame's lists: Begin clears them, Add appends (dropped past GPU_LIGHT_MAX), End
// bins them into tiles and stages the data texture. Every present until the next End draws them.
void GpuLight_Begin_Frame(GpuLightView const & view);
// Returns the light's index in its list, or -1 when it was dropped.
int GpuLight_Add(int list, GpuWorldLight const & light);
void GpuLight_End_Frame(void);
/*
 * Unit shadows (GpuLightCaster). Add: during the frame (ellipses, tactical.cpp) or at its bake
 * (outlines, gpusprite.cpp). Finish: at the end of the bake, after GpuLight_End_Frame; bins the
 * casters into the WORLD list's tiles and adds them to the staged data. Begin_Frame and Clear
 * forget them; with no caster nothing of this runs.
 */
void GpuLight_Add_Caster(GpuLightCaster const & caster);
void GpuLight_Finish_Casters(void);
/*
 * Side and height on buildings (GpuLightLook BLD_*) and the footprint boxes tower beams place
 * structure pixels on (TOWER_*): one visible building's footprint, captured
 * while the frame is gathered (before GpuLight_End_Frame, which bins them into the tiles of both
 * lists). Corner and size in leptons / cells, base height and art height in leptons. owner identifies the
 * building for GpuLight_Set_Building_Body (NULL: never identified; an owner whose body hands in no key is identified by
 * its body box on structure pixels); the body box (leptons: x0, y0, x1, y1 and its height above the base) is
 * where tower beams place the pixels that building drew. roof (roof_n heights above the base, one per view column,
 * NULL: the box's flat top) is the box's roof per column, the first at the view ray X - Y = roof_b0 (leptons); it
 * must stay valid until GpuLight_End_Frame.
 */
void GpuLight_Add_Building(float corner_x, float corner_y, int cells_w, int cells_h, float base_z, float art_h,
	void const * owner, float const body_box[4], float body_h, float const * roof = nullptr, int roof_n = 0, float roof_b0 = 0.0f, float render_top = 1.0e9f);
/*
 * The depth key the owner's body wrote (gpusprite.h GpuSprite_End_Body_Key) and the z-shape it was drawn with
 * (frame bytes, width x height, as the sprite pass reads them; the bytes must stay valid while the game runs). The
 * light pass then knows every pixel that body drew. Bodies are drawn in the background pass, before
 * GpuLight_Begin_Frame: the key is kept until GpuLight_End_Frame gives it to the owner's record (the last one handed in
 * wins), and dropped when the owner has no record that frame.
 */
void GpuLight_Set_Building_Body(void const * owner, int key, int zox, int zoy, unsigned char const * zshape, int zshape_w, int zshape_h);
// The last staged frame's building records, body keys and roof profiles, for the [GPULIGHT_ROOF] log line (tactical.cpp).
struct GpuLightRoofStats {
	int Records = 0;		// Building records gathered.
	int Owners = 0;			// ... with an owner (light posts have none).
	int Bodies = 0;			// Body keys handed in by the body draws.
	int Keyed = 0;			// Records that took a key.
	int Unmatched = 0;		// Keys whose owner had no record (off the view, fogged, not gathered).
	int BoxOnly = 0;		// Owned records without a key, identified by their body box.
	int Profiles = 0;		// Roof profiles staged (one per type and art in view).
	int Columns = 0;		// Roof heights uploaded with them.
	int Pools = 0;			// Tower pool discs (two per lit tower).
	int PoolRecords = 0;	// Owned records whose body box a pool disc reaches on the ground.
	bool Staged = false;	// The building block went to the light pass.
	bool ZShape = false;	// The z-shape texture was bound at the last submit, so key matches can run.
};
void GpuLight_Get_Roof_Stats(GpuLightRoofStats & out);
/*
 * What the limits cost since the last call (the call clears it): lights refused by GpuLight_Add per list, and
 * over the staged frames the most lights any tile asked for, the tiles over GPU_LIGHT_MAX_PER_TILE and the
 * tile entries they lost, tiles left unlit because the data texture was full, building records refused and
 * building entries lost to BLD_MAX_PER_TILE. All zero in a frame that lost nothing.
 */
struct GpuLightLossStats {
	int Frames = 0;					// Staged frames in the window.
	int Lights[GPU_LIGHT_LISTS] = {};	// Most lights a frame, per list.
	int Refused[GPU_LIGHT_LISTS] = {};	// Lights GpuLight_Add turned away (list full).
	int TileDemand[GPU_LIGHT_LISTS] = {};	// Most lights one tile asked for.
	int TilesOver[GPU_LIGHT_LISTS] = {};	// Tiles over the limit, most in one frame.
	int EntriesLost[GPU_LIGHT_LISTS] = {};	// Tile entries dropped, most in one frame.
	int TilesUnlit = 0;				// Tiles emptied because the data texture was full.
	int Buildings = 0;				// Most building records a frame.
	int BuildingsRefused = 0;
	int BuildingTileDemand = 0;
	int BuildingEntriesLost = 0;
	int DataRows = 0;				// Most data texture rows staged.
	int DataRowsHeld = 0;			// Rows the data texture holds now (it grows to what a frame stages).
	int DataRowsMax = 0;			// Rows it can grow to on this device.
	int CastersDropped = 0;			// Unit shadows left out (list full, or no room in the data texture).
};
void GpuLight_Take_Loss_Stats(GpuLightLossStats & out);
// Forgets the lists (a frame that does not use the pass), so nothing stale is drawn.
void GpuLight_Clear(void);
float GpuLight_Get_Depth_Bias(void);
// Bench only (SPAWN.INI [Benchmark] LightDebug; viewdiag.cpp): 1 draws how the WORLD list places the pixels near a
// tower pool instead of lighting them (fs_worldlight.sc u_wlMode.w).
void GpuLight_Set_Debug(int mode);
int GpuLight_Count(int list);

// Only called by bgfx renderer translation units: the scene target view, the world target's top
// left in frame pixels, the world depth and colour textures, the world pieces (frame pixels).
// brightness < 1: a shell backdrop dims the world by it; the lights are dimmed with it.
void GpuLight_Submit(int list, uint16_t view_id, int origin_x, int origin_y, uint16_t depth_tex_idx, uint16_t color_tex_idx, GpuPostRect const * pieces, int piece_count, float brightness = 1.0f);

/*
 * Occluder height map for the shadows: one value per map cell (as many a side as the other fields, gpufield.h), the
 * height in leptons that blocks light there (ground, or a visible structure's top). tactical.cpp
 * keeps it (render-only reads of the map) and marks what it changed; the next submit uploads
 * that rectangle. Shadows are traced only once the map has been filled (GpuLight_Occluders_Ready).
 */
inline int const & GPU_LIGHT_OCC_W = GpuField::Side;
inline int const & GPU_LIGHT_OCC_H = GpuField::Side;
float const GPU_LIGHT_OCC_SCALE = 16.0f;		// Stored value = leptons x this (R16, at most 4095 leptons).
uint16_t * GpuLight_Occluders(void);			// GPU_LIGHT_OCC_W x GPU_LIGHT_OCC_H, row-major by cell y.
// The tower beams' copy (same layout and marks): structures stand on their body cells only, as high as their art;
// pad cells are ground.
uint16_t * GpuLight_Tower_Occluders(void);
// The ground alone (no structures), zero under shroud and outside the map (B channel of the texture): the heights the
// terrain's sun shadows march over.
uint16_t * GpuLight_Ground_Occluders(void);
// Low walls (A channel): the height of the wall overlay or wall-like structure standing on the cell, 0 where none
// stands. Same scale; marked for upload like the others.
uint16_t * GpuLight_Low_Occluders(void);
void GpuLight_Occluders_Changed(int x0, int y0, int x1, int y1);	// Cells, x1 / y1 exclusive.
// The cells changed since the same reader's last call (x0, y0, x1, y1, exclusive; gputerrain.cpp).
enum GpuLightOccReader { GPU_LIGHT_OCC_CONTACT, GPU_LIGHT_OCC_AO, GPU_LIGHT_OCC_READERS };
bool GpuLight_Take_Occluders_Changed(GpuLightOccReader reader, int rect[4]);
// Forgets the maps and their textures: the fields' side has changed (GpuField_Follow_Map).
void GpuLight_Drop_Occluders(void);
void GpuLight_Occluders_Set_Ready(bool ready);
// The occluder height map as a texture (RGBA16, value x 65535 / GPU_LIGHT_OCC_SCALE = leptons; R the map, G the
// tower beams' copy), when it is ready; the water effects (gputerrain.cpp, crater puddles) read R to stay on the
// ground.
bool GpuLight_Get_Occluder_Texture(uint16_t * idx);

/*
 * Simulated HDR and bloom for the FLASH list (docs/gpu_lighting.md section 10). Instead of
 * blending on the 8-bit scene, the FLASH lights' energy goes to a float target the size of the
 * world target (GpuLight_Submit_Hdr, in its own view before the interface view), is blurred from
 * its over-range part only into a bloom chain (seven more views, given in order: four down, three
 * up), and is applied by GpuLight_Submit_Hdr_Resolve in the interface view where the FLASH list
 * was drawn: a copy of the scene there (blit, taken before the view's draws), then
 * S + (b - S)(1 - exp(-E)) over the pixels any flash or bloom reaches; every other pixel is
 * left untouched (discarded). Returns false when the HDR targets cannot be made: the caller
 * then draws the FLASH list with GpuLight_Submit as before.
 */
int const GPU_LIGHT_BLOOM_VIEWS = 7;
bool GpuLight_Hdr_Wanted(void);
bool GpuLight_Submit_Hdr(uint16_t energy_view, uint16_t const * bloom_views, int world_w, int world_h, uint16_t depth_tex_idx, uint16_t color_tex_idx, GpuPostRect const * pieces, int piece_count, int origin_x, int origin_y);
bool GpuLight_Submit_Hdr_Resolve(uint16_t view_id, uint16_t scene_tex_idx, int scene_w, int scene_h, int origin_x, int origin_y, GpuPostRect const * pieces, int piece_count, float brightness);

/*
 * Volumetric god rays — Method A (occluder-anchored air light, design_critique_round2.md §2).
 * Driven by [Benchmark] GodRays (bit 0 = Method A; 0 in play). Builds the shadow-top map S(c)
 * and transverse edge-contrast map E(c) from GpuLight_Occluders() whenever ShadowStretch changes
 * > 1% or occluders change, marches 10 jittered samples at half resolution, and composites with
 * depth-aware bilateral upsampling and HDR energy compression. Render-only.
 */
struct GpuGodRaysParams {
	bool Active = false;
	float SunX = -0.2530f;				// Map unit vector toward the sun (SunShadow::State).
	float SunY = 0.9675f;
	float Tan = 1.8f;					// Shadow length per unit of height (CLIFF_TAN * Stretch).
	float Stretch = 1.0f;				// Current shadow stretch (triggers S/E rebuild on >1% change).
	float BeamRgb[3] = { 1.0f, 0.95f, 0.85f };	// SunRel * (1.00, 0.95, 0.85).
	float Strength = 0.0f;				// Peak energy budget scaled by day/night & dust/event level.
	float Clock = 0.0f;					// Game seconds for gentle dust drift.
	float GapMask = 0.0f;				// 0 = full field, 0..1 = targeted drifting cloud-gap sunbeam pools.
	float GapShift = 0.0f;				// Map-seeded phase offset for the cloud-gap pools.
};
void GpuLight_Set_God_Rays(GpuGodRaysParams const & params);
bool GpuLight_God_Rays_Wanted(void);
bool GpuLight_Submit_God_Rays_March(uint16_t view_id, int world_w, int world_h, uint16_t depth_tex_idx);
void GpuLight_Submit_God_Rays_Composite(uint16_t view_id, int origin_x, int origin_y, uint16_t depth_tex_idx, GpuPostRect const * pieces, int piece_count, float brightness = 1.0f);
