/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

/*
 * Material maps and the partial G-buffer of the GPU world view (docs/gpu_material_maps.md).
 * Render-only: nothing here feeds simulation, saves or sync; no GPU read-back.
 *
 * G-buffer (second colour attachment of the world pass, RGBA8, cleared to 0 = no data):
 *   R normal x, G normal y          byte = 128 + 127 n (128 = 0)
 *   B ground: the terrain's depth key, low 8 bits (the light pass trusts the ground normal only
 *     where the world depth still holds the terrain's own key, i.e. no sprite wrote depth over it)
 *     sprites: AO (high nibble) | spec (low nibble)
 *   A material id (top 3 bits) | emissive 0..31 (low 5 bits)
 * Ground normals are in ground axes (x screen right, y toward the viewer, z up); sprite normals
 * are the baked maps' screen tangent space (x right, y up, z out of the screen).
 *
 * The baked packs (modernization/tools/matbake/matbake.py) hold exactly this texel per sprite
 * pixel, so a sprite's G-buffer value is a copy of its material texel.
 */
namespace GpuMaterialLook {

int const MAT_NONE = 0;
int const MAT_GROUND = 1;
int const MAT_STRUCTURE = 2;
int const MAT_INFANTRY = 3;
int const MAT_OBJECT = 4;			// Terrain objects, walls, bridges, crates and other world props.
int const MAT_VEHICLE = 5;			// Written by the sprite pass for GPU voxel vehicles lit per pixel (never baked).
int const MAT_UNIT = 6;				// SHP units (UNITS.MATP): shapes the per-object light in the sprite pass.
int const MAT_SMUDGE = 7;			// Smudges, craters and scorch (SMUDGE.MATP): a ground decal, normal in ground axes.
// G-buffer only (MAT_UNIT never reaches it): a building animation's structure texel over a depth key that is not its own.
int const MAT_BLD_ANIM = 6;

// Light pass, every material: soft wrap of N.L, the gain on the difference from the flat
// response, and the least / most share of a light's added weight a pixel keeps.
float const WRAP = 0.5f;
float const N_GAIN = 1.0f;
float const N_FLOOR = 0.60f;
float const N_PEAK = 1.50f;
float const SPEC_POW = 24.0f;		// Highlight sharpness (Blinn).
float const SPEC_MAX = 0.60f;		// Most added weight from the highlight.
float const SPEC_WET = 1.0f;		// Highlight gain added at full surface wetness (rain).
// Highlight strength share kept when the surface is dry (lamps, flashes and lightning on metal roofs,
// glass and bright panels); wet surfaces ramp from this to SPEC_WET. 0 turns the dry shine off.
float const SPEC_DRY = 0.15f;

// Per material: normal, AO, spec, emissive strength (item 1 of docs/gpu_material_maps.md: the
// inferred maps are guesses, so the weights are low where the maps are noisy).
float const STRUCTURE[4] = { 0.60f, 0.50f, 0.35f, 0.80f };
float const INFANTRY[4] = { 0.30f, 0.20f, 0.20f, 0.00f };
float const OBJECT[4] = { 0.45f, 0.40f, 0.25f, 0.60f };
/*
 * Where the nights are made of lamps (the Pacific Northwest) the normals of houses and of terrain things count so many times as much for every light,
 * and a lamp post lights what stands up by the side that is turned to it (fs_worldlight.sc Panel_Side) instead of giving it a softened share of the
 * pool on the ground. It reaches further out there, LAMP_SIDE_REACH times the pool and at most LAMP_SIDE_MOST leptons: rays that only graze the
 * ground meet a wall squarely.
 */
float const LAMP_NIGHT_HOUSES = 3.0f;
float const LAMP_NIGHT_THINGS = 4.0f;
float const LAMP_SIDE_REACH = 1.7f;
float const LAMP_SIDE_MOST = 960.0f;

/// How far a lamp post with a pool of this radius lights what stands up, leptons.
inline float Lamp_Side_Reach(float reach)
{
	return(std::max(reach, std::min(reach * LAMP_SIDE_REACH, LAMP_SIDE_MOST)));
}

// SHP units shade their per-object light like infantry (the sprite pass, never the light pass).
float const UNIT[4] = { 0.40f, 0.25f, 0.00f, 0.00f };
// Smudges: normal strength and AO strength on the ground factor (the light pass).
float const SMUDGE[4] = { 0.70f, 0.30f, 0.00f, 0.00f };

// Ground: the per-cell ramp normal (the game's corner heights) plus the tile art's luminance
// relief (the same slope the terrain shader shades with), and how strongly lights follow them.
float const GROUND_STRENGTH = 0.80f;		// Normal strength on ground (difference from flat ground).
float const GROUND_RELIEF = 0.35f;			// Relief gradient (relative luminance slope) to normal tilt.
float const GROUND_FLOOR = 0.55f;
float const GROUND_PEAK = 1.60f;
float const LEVEL_PER_CELL = 104.0f / 256.0f;	// Height of one level over one cell's width (leptons / leptons).
// Pavement and paved roads: relief strength of their art (a ground class's is 0.35 to 1) in the G-buffer only, so lamps
// and headlights rake over slabs and cracks while the painted colour, and so the sun, is left alone. Concrete has little
// contrast: at 0.6 a light post's pool changed the road by 1 or 2 levels; at 3 by -4 to +17 percent (relief-1302).
float const PAVE_RELIEF = 3.0f;
// Cliff faces (the upright images of cliff tiles): the face's height over its run for the normal written for a pixel
// the sun shadow's fine height map places on a face, facing down the slope. 2 is about 63 degrees from the ground.
float const FACE_TILT = 2.0f;

// Emissive glow of building windows, lamps and signs (b26-matmaps-glow; docs/gpu_material_maps.md section 13).
// Scene darkness is the larger of the night level and 0.9 x the storm darkness, eased in between these
// two levels. A baked emissive pixel is then held at its unlit art colour (instead of the cell's
// darkened one) by emissive x STRUCTURE[3] x the building's level, and lifted by EM_LIFT. Where the cell
// itself is darker than the unlit art (a dark map, a shaded corner) the hold also follows that
// darkness, from EM_LOCAL_LO (share of the unlit brightness lost) to EM_LOCAL_FULL. The flare lamps of
// structlights.cpp lose EM_FLARE_DAMP of their weight on an emissive pixel at full darkness, so a lamp
// is not lit twice.
float const EM_NIGHT_ON = 0.15f;
float const EM_NIGHT_FULL = 0.60f;
float const EM_STORM_SHARE = 0.90f;
float const EM_LIFT = 0.12f;
float const EM_LOCAL_LO = 0.12f;
float const EM_LOCAL_FULL = 0.45f;
float const EM_FLARE_DAMP = 0.55f;
// Building animation frames (beacons, blinkers): their glow keeps this much darkness by day, so a lamp frame
// shows in daylight, and lifts EM_LAMP_LIFT x EM_LIFT (fs_gpusprite.sc hard-codes the factor 3).
float const EM_LAMP_DAY = 0.60f;
float const EM_LAMP_LIFT = 3.0f;
// More in the glow level of a true-colour frame whose glow marks lit window panes (GpuWindowLook), as a lamp frame adds 2.
float const EM_PANES = 4.0f;
// More in the glow level of a true-colour frame whose glow marks true-color neon signs (tc32.hpp FF_NEON).
float const EM_NEON = 8.0f;

/*
 * Sun shading (b26-matmaps-sun; docs/gpu_material_maps.md section 14). The sun is the engine's voxel light
 * (_voxel.h VoxelLightSource: view (-cos 45, 0, sin 45), cell (-0.07, 0.93, 0.35), 20.7 degrees up, from the
 * screen's left and the viewer's side), which matches the light painted into the building art (luminance
 * against the silhouette normal: from the screen's left) and the painted shadows (to the screen's right).
 * A pixel's ratio: r = clamp(1 + S x SUN_NORMAL x (W(n'.L) - W(L.z) - SUN_BIAS), SUN_RATIO_MIN, SUN_RATIO_MAX)
 * x (1 + S x SUN_AO x (ao - SUN_AO_REF) x fade), W the wrap, n' the baked normal with SUN_TILT of its tilt;
 * the colour becomes C (1 + (r - 1) rgb). SUN_BIAS and SUN_AO_REF keep the mean ratio of structure texels at
 * 1 (measured by modernization/tools/sunshade/sunshade_strips.py; keep its constants equal).
 */
float const SUN_WRAP = 0.50f;
float const SUN_TILT = 0.60f;				// Share of the baked tilt (the silhouette dome over-tilts the rim).
float const SUN_BIAS = 0.002f;
float const SUN_RATIO_MIN = 0.82f;
float const SUN_RATIO_MAX = 1.18f;
float const SUN_RIM_KEEP = 0.35f;			// Darkening kept where n.z is SUN_RIM_NZ_LO or less (the rim), all of it from _HI.
float const SUN_RIM_NZ_LO = 0.55f;
float const SUN_RIM_NZ_HI = 0.90f;
float const SUN_AO_REF = 0.94f;			// Mean AO of structure texels: the AO term is 1 there.
float const SUN_AO_NZ_LO = 0.93f;			// The AO term fades in from this tilt to _HI (the baked AO darkens every outline).
float const SUN_AO_NZ_HI = 0.98f;
float const SUN_NORMAL[4] = { 0.90f, 0.75f, 0.45f, 0.60f };	// Structure, object, infantry, SHP unit.
float const SUN_AO[4] = { 0.20f, 0.15f, 0.10f, 0.15f };
float const SUN_SMUDGE[2] = { 0.60f, 0.10f };					// Normal and AO strength on smudges (ground axes).
// Night rim on structures (r20-light): moonlight added on the outline texels the baked normal tilts away from the
// viewer, colour x SUN_NIGHT_RIM x moon x (1 - n.z)^SUN_NIGHT_RIM_POW, more on the upper outline; not on glowing pixels.
float const SUN_NIGHT_RIM = 0.10f;
float const SUN_NIGHT_RIM_POW = 1.5f;
float const SUN_VOXEL_REF = 0.89f;			// A voxel facing the viewer: voxlib.cpp's shade for n = (0, 0, 1) under the sun.
// Strength and colour by the map's lighting (tactical.cpp Gpu_Sun_State). Moonlight: the larger of the night
// level and how far the map's ambient (less its Ground) lies below SUN_AMB_DAY, reaching 1 at SUN_AMB_NIGHT.
float const SUN_AMB_DAY = 0.85f;
float const SUN_AMB_NIGHT = 0.45f;
float const SUN_MOON = 0.50f;				// Strength under a full moon.
float const SUN_STORM = 0.45f;				// Strength lost in a full storm (ion storm, heavy rain or snow, dust).
float const SUN_LEVEL_BASE = 0.85f;		// Strength x clamp(BASE + GAIN x Level, MIN, MAX): a map with a strong
float const SUN_LEVEL_GAIN = 8.0f;			// height light (Level) has a harder sun.
float const SUN_LEVEL_MIN = 0.85f;
float const SUN_LEVEL_MAX = 1.15f;
float const SUN_DAY_RGB[3] = { 1.03f, 1.00f, 0.96f };
float const SUN_MOON_RGB[3] = { 0.88f, 0.96f, 1.16f };
float const SUN_STORM_RGB[3] = { 0.92f, 0.98f, 1.10f };
float const SUN_SNOW_RGB[3] = { 0.98f, 1.00f, 1.03f };	// Snow theatre: a little cooler.
float const SUN_TINT_SHARE = 0.50f;		// The map's red/green/blue tint taken into the sun's colour (as a power).
float const SUN_VOXEL_MOON = 0.60f;		// Voxel key-light contrast kept under a full moon.
float const SUN_VOXEL_STORM = 0.25f;		// Voxel key-light contrast lost in a full storm.

// Ambient darkening in tight places (item 5a): from the per-cell occluder heights (ground and
// visible structures), the concavity along four axes out to AO_STEPS cells, a rise of AO_RISE
// (leptons per lepton) counting full; darkening AO_MAX x smoothstep(0, AO_HI, mean). Ground only.
int const AO_STEPS = 3;
float const AO_RISE = 0.40f;
float const AO_HI = 0.65f;
float const AO_MAX = 0.10f;

// Contact darkening (contactfield.h), in place of the darkening above once its field is ready: the most taken,
// full at a field value of CONTACT_HI; the field's band rows baked a frame after the first fill.
float const CONTACT_DARKEST = 0.15f;
float const CONTACT_HI = 0.50f;
int const CONTACT_BAND_CELLS = 4096;

// Coloured spill (item 5b): wide, weak ground lights; units are not lit by them (added after the
// objects are drawn, as the Tiberium lights are).
float const SPILL_TIB_REACH = 6.0f;		// Cells.
float const SPILL_TIB_SHARE = 0.60f;		// Of the patch's own Tiberium light.
float const SPILL_TIB_FILL = 0.35f;		// A patch at least this full spills.
float const SPILL_BURN_REACH = 2.5f;		// Cells (structures 1.4 x).
float const SPILL_BURN = 0.11f;			// Peak, x (0.35 + 0.65 night).
float const SPILL_BURN_RGB[3] = { 1.0f, 0.55f, 0.20f };
float const SPILL_FIRESTORM_REACH = 3.0f;	// Cells.
float const SPILL_FIRESTORM = 0.16f;
float const SPILL_FIRESTORM_RGB[3] = { 0.30f, 0.55f, 1.0f };
float const SPILL_FENCE_REACH = 1.6f;		// Cells; powered laser fence posts (their blue orb).
float const SPILL_FENCE = 0.07f;
float const SPILL_FENCE_RGB[3] = { 0.55f, 0.8f, 1.0f };
float const SPILL_BEAM_REACH = 2.0f;		// Cells; live laser fence sections (every second one), the red of their beams ...
float const SPILL_BEAM = 0.13f;			// ... peak, x (0.35 + 0.65 night): a red light on the ground and structures beside the fence at night.
float const SPILL_BEAM_RGB[3] = { 1.0f, 0.16f, 0.08f };
float const SPILL_SILO_REACH = 1.2f;		// Cells when nearly empty.
float const SPILL_SILO_REACH_FILL = 1.3f;	// Cells added at full.
float const SPILL_SILO = 0.22f;			// Peak at full, x (0.5 + 0.5 x (0.35 + 0.65 night)).
float const SPILL_SILO_MIN_FILL = 0.02f;
int const SPILL_MAX = 65536;				// Spill lights a frame (fires, Firestorm and fence sections, Tiberium patches): a bound on a runaway frame, the light list grows with them.

// Corner heights (levels) of the 21 ramp types, corners in map order (0,0) (1,0) (1,1) (0,1):
// top, right, bottom and left of the cell's diamond. From smartdeform.cpp _ramp_corners (the
// double ramps 17 to 20 count as flat, as the game's height and tilt tables do).
float const RAMP_CORNERS[21][4] = {
	{ 0, 0, 0, 0 },
	{ 0, 1, 1, 0 }, { 0, 0, 1, 1 }, { 1, 0, 0, 1 }, { 1, 1, 0, 0 },
	{ 0, 0, 1, 0 }, { 0, 0, 0, 1 }, { 1, 0, 0, 0 }, { 0, 1, 0, 0 },
	{ 0, 1, 1, 1 }, { 1, 0, 1, 1 }, { 1, 1, 0, 1 }, { 1, 1, 1, 0 },
	{ 0, 1, 2, 1 }, { 1, 0, 1, 2 }, { 2, 1, 0, 1 }, { 1, 2, 1, 0 },
	{ 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 },
};

// Loader budget: decoded material data kept in memory (least recently used SHPs dropped).
size_t const RESIDENT_BUDGET = size_t(192) * 1024 * 1024;

}	// namespace GpuMaterialLook


/*
 * Lit window panes of true-colour pictures (tc32/tc32.hpp FF_PANES, drawn by fs_gpusprite.sc). Their art shows the glass dark, so in the dark, while
 * the structure's windows are lit, a pane takes this light and not its own colour: RGB x (FAINT up to 1 with its glow) x (BARS up to 1 with the
 * brightness of its art, whole from GLASS on, which leaves the bars of the window darker). Art brighter than LAMP[0] is a lamp, wholly from LAMP[1]
 * on, and keeps its colour. The colours of the night are laid over the whole picture afterwards; WARM is the share of them that is taken out of the
 * light beforehand, or lamplight would look green in a green night (IonStormClass::Render_Bright_Tint).
 */
namespace GpuWindowLook {

float const RGB[3] = { 1.00f, 0.84f, 0.58f };
float const WARM = 0.75f;
float const FAINT = 0.50f;
float const BARS = 0.72f;
float const GLASS = 0.35f;
float const LAMP[2] = { 0.45f, 0.60f };
float const NEON_CHROMA[2] = { 0.14f, 0.24f };
float const NEON_LIFT = 0.28f;

/// Smoothly classifies whether an RGB texel (0..1) is saturated colored neon (1.0) vs achromatic dark glass (0.0).
inline float Neon_Share(float r, float g, float b)
{
	float const hi = std::max(r, std::max(g, b));
	float const lo = std::min(r, std::min(g, b));
	float const chroma = hi - lo;
	float const t = std::clamp((chroma - NEON_CHROMA[0]) / (NEON_CHROMA[1] - NEON_CHROMA[0]), 0.0f, 1.0f);
	return(t * t * (3.0f - 2.0f * t));
}

/// The light of a pane as it is drawn under a night of this tint, its brightest channel 1.
inline void Pane_Light(float const (&tint)[3], float (&rgb)[3])
{
	float most = 0.0f;
	for (int c = 0; c < 3; ++c) {
		rgb[c] = RGB[c] * std::pow(std::max(tint[c], 0.05f), -WARM);
		most = std::max(most, rgb[c]);
	}
	for (int c = 0; c < 3; ++c) {
		rgb[c] /= std::max(most, 0.001f);
	}
}

}	// namespace GpuWindowLook


/// Called for every file retrieved from a mixfile (beside the TC32 sidecar hook): remembers which
/// loaded art has a material entry. No file is read here beyond the pack indices (once).
void GpuMaterial_On_Shp_Retrieved(char const * filename, void const * shp_memory);

/// One frame's material texels (RGBA8, the G-buffer layout above) in the frame's own rectangle
/// on the SHP canvas. Valid until the next GpuMaterial_Find_Frame call: copy at once.
struct GpuMaterialFrame {
	int X = 0, Y = 0, W = 0, H = 0;
	int Category = 0;
	uint8_t const * Texels = nullptr;
};

/// The material frame for a drawn SHP frame, or false (no pack, no entry, a frame without data,
/// or art that does not match: canvas or frame count different). Never an error.
bool GpuMaterial_Find_Frame(void const * shp_memory, int frame, GpuMaterialFrame & out);

/// Conservative O(1) preflight for whether a drawn SHP frame may have a baked material entry,
/// without reading or decompressing pack data. Returns false immediately for unmapped shapes,
/// header/bounds mismatches, MAT_NONE entries, or already-decoded empty frames; undecoded pack
/// entries return true until decoded, so callers must confirm via GpuMaterial_Find_Frame.
/// When key_out is non-null, writes a stable non-zero (entry, frame) key on true, or 0 on false.
bool GpuMaterial_Has_Frame(void const * shp_memory, int frame, uint64_t * key_out = nullptr);

/// The same for a further form of a HD picture (tc32/tc_registry.hpp), which has no art file: its entry is found by name, "TREE01~B.PNW".
/// Canvas and frame count are those of the art file it stands for.
bool GpuMaterial_Find_Named(char const * name, int canvas_w, int canvas_h, int frames, int frame, GpuMaterialFrame & out);

/// True when at least one pack with entries was found (reads the pack indices once).
bool GpuMaterial_Available(void);

/// Statistics for the log: packs and entries indexed, SHPs decoded, bytes resident, and how many
/// retrieved SHPs matched a pack entry or had one whose canvas or frame count differed.
void GpuMaterial_Stats(int * packs, int * entries, int * decoded, size_t * resident, int * matched = nullptr, int * mismatched = nullptr);

/// How many pack entries carry this material id (GpuMaterialLook::MAT_*); 0 before the packs are indexed.
int GpuMaterial_Entries_Of(int category);

/// Clears indexed packs, matched shape state, and decoded cache (used by tests).
void GpuMaterial_Reset(void);
