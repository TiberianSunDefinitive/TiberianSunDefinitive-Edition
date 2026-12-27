// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
#pragma once

#include <cstdint>

/*
 * Grass blade layer (docs/gpu_ground_shading.md section 16): short blades standing on the temperate grass ground of the
 * GPU world view, drawn after the terrain and before the sprites, with depth, so units standing in grass have their feet
 * among the blades. Each blade darkens or lightens the ground picture under it (it never paints a colour of its own), so
 * the light level, fog, shroud and weather of the ground stay. Blades lean with the clumps of the terrain's grass shading
 * (grass_common.sh) and the director's wind, and lie down where ground units have walked or driven (a render-side trample
 * field that recovers over half a minute). Render-only: nothing is written to the game, nothing is read back from the GPU,
 * no simulation random number is used, and stealthed or unseen units leave no trail.
 */
struct GpuGrassLook
{
	static constexpr int BLADES_PER_CELL = 40;			// Blade slots per grass diamond (the vertex buffer's size); DENSITY decides how many stand.
	static constexpr float DENSITY = 0.70f;			// Share of the slots that hold a blade on full grass.
	static constexpr float HEIGHT_MIN = 3.0f;			// Blade height, screen px, before the clump's own height (0.75 .. 1.25 x).
	static constexpr float HEIGHT_MAX = 6.5f;
	static constexpr float LEAN_PX = 0.85f;				// Tip offset on the ground per unit of lean, times the blade's height.
	static constexpr float OWN_SCATTER = 0.5f;			// Each blade's own lean beside its clump's (+/- half of this).
	static constexpr float ROOT_TONE = 0.68f;			// The blade darkens the picture at its root ...
	static constexpr float TIP_TONE = 1.45f;			// ... and lightens it at its tip.
	static constexpr float LIT_SIDE = 0.25f;			// More light on blades leaning toward the light, less on those leaning away.
	static constexpr float NIGHT_CALM = 0.55f;			// Share of the blades' contrast lost at full night.
	static constexpr float DRY_TIP = 0.16f;				// Dry clumps (grass_common.sh Grass_Dry) turn their tips yellow-olive by this much.
	static constexpr float FLUTTER = 0.22f;				// Small fast flutter of each blade, lean units, in a gust (none with Reduce flashes).
	static constexpr float FLUTTER_SPEED = 0.55f;		// Radians per game frame.
	static constexpr float TRAMPLE_FLAT = 1.0f;			// How far a fresh trail lays the blades down (1: about a third of their height).
	static constexpr float TRAMPLE_HOLD = 4.0f;			// Seconds a trail stays flat ...
	static constexpr float TRAMPLE_RECOVER = 30.0f;		// ... and the second by which the blades stand again.
	static constexpr float TRAMPLE_RADIUS_VEHICLE = 0.45f;	// Cells: the flattened width under a vehicle ...
	static constexpr float TRAMPLE_RADIUS_INFANTRY = 0.22f;	// ... and a soldier.
	static constexpr int FIELD_PER_CELL = 2;			// Texels of the trample and blade mask field per cell along each axis.
};

// The values of one prepared frame the blade pass needs from the terrain pass (gputerrain.cpp fills it).
struct GpuGrassFrame
{
	uint16_t View = 0;
	float const * Proj = nullptr;					// The world view's projection (16 floats).
	int TactW = 0;
	int TactH = 0;
	float TacX = 0.0f;								// The view's absolute pixel offset (fs_gputerrain.sc u_water[0].yz).
	float TacY = 0.0f;
	float const * Ground = nullptr;					// fs_gputerrain.sc u_ground[14] (56 floats).
	float const * Grass = nullptr;					// fs_gputerrain.sc u_grass[7] (28 floats).
	float ColourRow = 32.0f;						// The colour table's row with a level scale of one (the green test of blend tiles).
	uint16_t TileAtlas = UINT16_MAX;				// Texture indices (bgfx handles).
	uint16_t PaletteLut = UINT16_MAX;				// The true-colour table.
	uint16_t GroundField = UINT16_MAX;				// s_tibField, or UINT16_MAX when the ground field is off.
	float AtlasInvW = 0.0f, AtlasInvH = 0.0f;
	float LutInvW = 0.0f, LutInvH = 0.0f;
};

void GpuGrass_Init(void);
void GpuGrass_Shutdown(void);
// Forgets the trample field and its texture: the fields' side has changed (GpuField_Follow_Map).
void GpuGrass_Drop_Field(void);
/*
 * Called when a frame's recording ends, while the game state it shows is current: picks the grass diamonds out of the
 * frame's terrain instances (12 floats each, gputerrain.cpp TerrainInstance), masks the cells the blades must leave alone
 * (overlays, smudges, structures, terrain objects) and stamps the trails of the ground units in view. on: the frame draws
 * the ground shading (true colour, Modern HD, not a compare frame) outside the snow theatre.
 */
void GpuGrass_Prepare(float const * instances, uint32_t count, bool on,
	float const * extra_instances = nullptr, uint32_t extra_count = 0);
// Stamps a burrow disturbance into the grass trample field (render-only; blades flatten radially and recover over time).
void GpuGrass_Stamp_Burrow(int lepton_x, int lepton_y, float radius_cells);
// Submits the blades into the frame's object view, before any sprite; nothing when Prepare found no grass.
void GpuGrass_Submit(GpuGrassFrame const & frame);
