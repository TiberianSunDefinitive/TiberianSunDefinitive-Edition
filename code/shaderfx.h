/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "coord.h"

class AnimClass;
class AnimTypeClass;
class EBoltDrawClass;
class LaserDrawClass;
class ParticleClass;
class TechnoClass;
class WeaponTypeClass;
class WarheadTypeClass;
class ObjectClass;
class BulletClass;
class AircraftClass;
class FootClass;
class InfantryClass;
class TerrainClass;
class Matrix3D;

/*
 * GPU world view combat effects: what is drawn and what it hangs on
 * (docs/gpu_combat_effects.md). Decides from the simulation's own objects and events (laser
 * draws, waves, railgun particle systems, Firestorm walls, bullets, shots fired, damage taken,
 * deaths, aircraft, Tiberium) and records procedural shapes through gpucfx.h. Render-only:
 * never changes the simulation, never draws a simulation random number (variation comes from
 * ShaderFX_Hash of stable ids and positions), nothing saved. GPU world view only: every entry
 * point does nothing unless GpuCfx_Recording() (the view-off path is untouched).
 * Visibility: nothing for an object or event this player cannot see (shroud, fog, cloak);
 * nothing hidden gives light.
 *
 * Every look value of each group is here and nowhere else.
 */
namespace ShaderFxLook {
	// Group A: beams. Pixels at native 4K, alphas 0..1, times in game frames.
	namespace Beam {
		static constexpr float LASER_CORE_PX = 0.9f;		// Laser core half width (Gaussian sigma).
		static constexpr float LASER_GLOW_PX = 3.2f;		// Glow fall-off length.
		static constexpr float BIG_CORE_PX = 1.4f;			// Obelisk-class (IsBigLaser) core ...
		static constexpr float BIG_GLOW_PX = 5.5f;			// ... and glow.
		static constexpr float LASER_FLICKER = 0.16f;		// Length-wise energy flicker share.
		static constexpr float LASER_HOLD = 0.55f;			// Share of the draw's life at full strength; then fades (squared).
		static constexpr float LASER_STRENGTH = 0.95f;
		static constexpr float LASER_DEPTH_MARGIN = 24.0f;	// Weapon beams sit this many depth units toward the viewer: over a structure they cross, behind one well in front.
		static constexpr float LASER_START_DEPTH_MARGIN = 16.0f;	// Emitter clearance over a 1x1 laser turret's own front face when firing south.
		static constexpr float BIG_START_DEPTH_MARGIN = 40.0f;		// Emitter clearance over a 2x2 Obelisk spire's southern ZShape footprint when firing south.
		static constexpr float RAIL_CORE_PX = 0.6f;			// Railgun core: thin and sharp ...
		static constexpr float RAIL_GLOW_PX = 2.2f;
		static constexpr float RAIL_HOLD = 0.25f;			// ... fading early; the coil lingers.
		static constexpr float RAIL_STRENGTH = 1.0f;
		static constexpr float RAIL_COIL_PX = 1.6f;			// Railgun coil particles: soft glow radius (was one pixel).
		static constexpr float RAIL_COIL_STRENGTH = 0.85f;
		static constexpr float SONIC_HALF_PX = 6.5f;
		static constexpr float SONIC_HALF_GROW_PX = 6.0f;
		static constexpr float SONIC_WAVELENGTH_PX = 28.0f;
		static constexpr float SONIC_SPEED_PX = 98.0f;
		static constexpr float SONIC_STRENGTH = 0.92f;
		static constexpr float SONIC_IMPACT_DEPTH_MARGIN = 44.0f;	// Clear the front face of the target structure.
		static constexpr float PLASMA_HEAD_PX = 3.0f;		// Plasma bolt head radius (halo round the bullet art).
		static constexpr float PLASMA_TAIL_PX = 12.0f;		// Tail behind the head.
		static constexpr float PLASMA_STRENGTH = 0.75f;
		static constexpr float CURTAIN_HALF_W_PX = 26.0f;	// Firestorm curtain over one wall cell (cell is 48 px wide).
		static constexpr float CURTAIN_HEIGHT_PX = 58.0f;
		static constexpr float CURTAIN_STRENGTH = 0.34f;
		static constexpr float CURTAIN_R = 0.28f;		// Firestorm is blue.
		static constexpr float CURTAIN_G = 0.58f;
		static constexpr float CURTAIN_B = 1.0f;
		// Laser fence sections: the art (NAFNCE) has three red beams over the hazard track, about 5.5, 10.5 and 15.5 pixels
		// above the section's ground. Each takes a bright core; one soft red halo wraps all three, stronger at night.
		static constexpr float FENCE_BEAM_LEPTONS[3] = { 48.0f, 92.0f, 135.0f };	// The three beams' heights.
		static constexpr float FENCE_CORE_PX = 0.7f;			// Core half width (Gaussian sigma) on each beam ...
		static constexpr float FENCE_CORE_GLOW_PX = 1.4f;		// ... its tight glow ...
		static constexpr float FENCE_CORE_STRENGTH = 0.55f;		// ... and strength by day (screen blend over the art's own red line) ...
		static constexpr float FENCE_CORE_NIGHT = 0.75f;		// ... and at full night.
		static constexpr float FENCE_FLICKER = 0.30f;			// Fence beam flicker (stronger than a weapon beam: the run crackles).
		static constexpr float FENCE_HALO_PX = 6.0f;			// Halo fall-off length round the middle beam (exp), by day ...
		static constexpr float FENCE_HALO_NIGHT_PX = 8.5f;		// ... and at full night.
		static constexpr float FENCE_HALO_STRENGTH = 0.50f;		// Halo strength by day ...
		static constexpr float FENCE_HALO_NIGHT = 0.90f;		// ... and at full night.
		static constexpr float FENCE_HUM = 0.10f;				// A slow hum: the run's glow swells by this share ...
		static constexpr float FENCE_HUM_HZ = 1.6f;				// ... this many times a second (all sections of a run in phase).
		static constexpr float FENCE_CORE_R = 1.0f, FENCE_CORE_G = 0.30f, FENCE_CORE_B = 0.20f;	// Red-hot cores (the shader whitens their centre).
		static constexpr float FENCE_HALO_R = 1.0f, FENCE_HALO_G = 0.10f, FENCE_HALO_B = 0.05f;	// Deep red halo.
		static constexpr float FENCE_GROUND_W_PX = 40.0f;		// Floor glow under a section: half width ...
		static constexpr float FENCE_GROUND_H_PX = 14.0f;		// ... half height ...
		static constexpr float FENCE_GROUND_STRENGTH = 0.16f;	// ... and strength by day ...
		static constexpr float FENCE_GROUND_NIGHT = 0.34f;		// ... and at full night (the red spill light on the ground is tactical.cpp's).
		static constexpr float FENCE_BASE_PX = 4.0f;			// The halo's red on the section's striped base: fall-off across (px) ...
		static constexpr float FENCE_BASE_DY_PX = 2.0f;			// ... its line this far below the ground line (the base's middle row) ...
		static constexpr float FENCE_BASE_BIAS = 28.0f;			// ... and its depth bias, to pass the section sprite's own depth.
		static constexpr float FENCE_SPARK_RATE = 0.04f;		// Chance a section sparks, per 4 game frames.
		static constexpr float FENCE_POST_HEIGHT_LEPTONS = 44.0f;	// Post orb height.
		static constexpr float FENCE_POST_RADIUS_PX = 9.0f;
		static constexpr float FENCE_POST_STRENGTH = 0.55f;		// Orb strength; x1.4 while the post is connected.
		// Flash lights along beams (gpulight.h FLASH list; restrained, the user found flashes a bit strong).
		static constexpr float LIGHT_SPACING_LEPTONS = 384.0f;	// One light per this much beam (1.5 cells) ...
		static constexpr int LIGHT_MAX_PER_BEAM = 6;			// ... at most.
		static constexpr float LIGHT_REACH_LEPTONS = 200.0f;
		static constexpr float LIGHT_STRENGTH = 0.30f;
		static constexpr int MAX_BEAMS = 640;				// Beams a frame (lasers, rails, waves, bolts); more are dropped.
		static constexpr int MAX_CURTAINS = 1024;			// Firestorm / fence cells a frame.
		// Lightning bolts: ambient thunderstorm vs Tiberium-charged ion storm (counted apart from MAX_BEAMS).
		static constexpr int MAX_BOLT_SEGMENTS = 3600;
		static constexpr float BOLT_CORE_PX = 1.05f;
		static constexpr float BOLT_ION_CORE_PX = 1.38f;
		static constexpr float BOLT_GLOW_PX = 8.5f;
		static constexpr float BOLT_ION_GLOW_PX = 16.0f;
		static constexpr float BOLT_JAG_PX = 5.4f;
		static constexpr float BOLT_ION_JAG_PX = 5.2f;
		static constexpr float BOLT_HOLD = 0.25f;
		static constexpr float BOLT_STRENGTH = 0.88f;				// Non-damaging weather lightning (lighter than ion storms).
		static constexpr float BOLT_ION_STRENGTH = 1.24f;			// Ion storm lightning: maximum intensity.
		static constexpr float BOLT_STRIKE_LIGHT = 0.56f;			// Ground light at non-damaging strike ...
		static constexpr float BOLT_ION_STRIKE_LIGHT = 0.94f;		// ... and intense green ion strike.
		static constexpr float BOLT_STRIKE_REACH_LEPTONS = 1040.0f;
		static constexpr float BOLT_ION_REACH_LEPTONS = 1320.0f;
		static constexpr float BOLT_SKY_LIGHT = 0.25f;			// Share of the strike light on every 12th segment.
		static constexpr unsigned BOLT_SKY_LIGHT_EVERY = 12;
		static constexpr unsigned BOLT_FORK_EVERY = 7;			// About one segment in this many above strike throws a fork ...
		static constexpr unsigned BOLT_ION_FORK_EVERY = 5;		// ... more frequently on ion bolts ...
		static constexpr float BOLT_FORK_LEN_PX = 24.0f;		// ... major branch step length, px ...
		static constexpr float BOLT_ION_FORK_LEN_PX = 36.0f;	// ... extended for ion strikes ...
		static constexpr float BOLT_FORK_STRENGTH = 0.84f;		// ... starting at this share of the trunk's strength.
		static constexpr float BOLT_CORONA_PX = 8.5f;			// Strike impact corona radius, px ...
		static constexpr float BOLT_ION_CORONA_PX = 13.0f;		// ... expanded for ion strike green halo.
		static constexpr int BOLT_TIBERIUM_RADIUS = 3;			// Tiberium-charged strike: Tiberium cells within this many cells answer ...
		static constexpr int BOLT_TIBERIUM_LIGHTS = 12;			// ... at most this many ...
		static constexpr float BOLT_TIBERIUM_REACH_LEPTONS = 360.0f;	// ... each a luminous glow about 1.4 cells across.
	}

	// Ion cannon strike (IonBlastClass, 80 game frames): all times in game frames from the landing.
	namespace Ion {
		static constexpr float COLUMN_HEIGHT_PX = 2400.0f;		// Past the top of a 4K view.
		static constexpr float COLUMN_DESCENT = 3.0f;			// The column falls from the sky over this many frames.
		static constexpr float COLUMN_W_START = 4.0f;			// Half width at the landing ...
		static constexpr float COLUMN_W_PEAK = 28.0f;			// ... at the end of the descent ...
		static constexpr float COLUMN_W_THIN = 10.0f;			// ... and when it has thinned.
		static constexpr float COLUMN_THIN_BY = 25.0f;
		static constexpr float COLUMN_GONE_BY = 45.0f;
		static constexpr float COLUMN_STRENGTH = 0.85f;
		static constexpr float COLUMN_FLICKER = 0.12f;
		static constexpr float CELL_PX = 34.0f;					// Ground pixels per cell, as the light radius uses.
		static constexpr float RING1_CELLS = 14.0f, RING1_FRAMES = 30.0f;
		static constexpr float RING2_CELLS = 10.0f, RING2_FRAMES = 40.0f, RING2_DELAY = 6.0f;
		static constexpr float RING_STRENGTH = 0.55f;
		// The rings stand on the ground they cross as a low wall of light (Draw_Ion_Front), as an explosion's front does.
		static constexpr int FRONT_PIECES = 72;
		static constexpr float FRONT_PX = 56.0f;				// Height of ring 1's near side, px; ring 2 takes RING2_FRONT_SHARE of it.
		static constexpr float RING2_FRONT_SHARE = 0.7f;
		static constexpr float FRONT_FAR = 0.55f;				// Far side's height as a share of the near side's.
		static constexpr float GLOW_CELLS = 4.0f, GLOW_RISE = 3.0f, GLOW_FRAMES = 20.0f, GLOW_STRENGTH = 0.9f;
		static constexpr float SCORCH_CELLS = 2.6f, SCORCH_STRENGTH = 0.75f, SCORCH_IN = 3.0f, SCORCH_OUT_FROM = 45.0f, SCORCH_END = 78.0f;
		static constexpr float LIGHT_PEAK_FRAMES = 4.0f;		// Full light until here, then it falls ...
		static constexpr float LIGHT_FALL_FRAMES = 30.0f;		// ... over this many frames.
		static constexpr float LIGHT_REACH_LEPTONS = 1536.0f;	// 6 cells.
		static constexpr float LIGHT_COLUMN_REACH_LEPTONS = 1024.0f;
		static constexpr float LIGHT_COLUMN_SHARE = 0.6f;
	}

	// Group B: gunfire (muzzle flashes, tracers, barrel smoke). Ages in game frames.
	namespace Gun {
		static constexpr int EVENTS = 2048;					// Shots remembered (ring); the oldest are overwritten.
		static constexpr int MAX_FLASHES = 640;				// Drawn a frame, each kind; more are dropped.
		static constexpr int MAX_TRACERS = 960;
		static constexpr int MAX_PUFFS = 1680;
		// Muzzle flash per weapon class: length and half width (px), life (game frames), strength.
		static constexpr float RIFLE_LEN = 7.0f, RIFLE_W = 2.0f, RIFLE_LIFE = 1.6f, RIFLE_A = 0.70f;
		static constexpr float MG_LEN = 10.0f, MG_W = 2.8f, MG_LIFE = 1.8f, MG_A = 0.80f;
		static constexpr float CANNON_LEN = 15.0f, CANNON_W = 5.0f, CANNON_LIFE = 2.6f, CANNON_A = 0.90f;
		static constexpr float MISSILE_LEN = 8.0f, MISSILE_W = 4.0f, MISSILE_LIFE = 2.4f, MISSILE_A = 0.65f;
		static constexpr float LOB_LEN = 17.0f, LOB_W = 6.0f, LOB_LIFE = 3.0f, LOB_A = 0.90f;
		static constexpr float CANNON_SIZE_DAMAGE = 70.0f;	// Damage at which a cannon flash and its smoke reach full size (120mm).
		// Heavy guns (a cannon of HEAVY_DAMAGE or more on a heavy vehicle or a structure: Titan, Juggernaut, artillery, RPG tower;
		// not the Mammoth Tank, whose 120mmx does 50):
		static constexpr float HEAVY_DAMAGE = 60.0f;
		static constexpr float HEAVY_LEN_K = 1.45f;			// a longer ...
		static constexpr float HEAVY_W_K = 1.35f;			// ... wider ...
		static constexpr float HEAVY_LIFE_ADD = 1.2f;		// ... longer-lived flash (game frames added),
		static constexpr float HEAVY_GLOW_PX = 15.0f;		// a round bloom at the muzzle of this radius ...
		static constexpr float HEAVY_GLOW_A = 0.55f;		// ... and strength.
		// Every other cannon or lobbed shot (its flat GUNFIRE sprite is left out on GPU frames) gets a smaller bloom,
		// sized and strengthened with its calibre: GUN_GLOW_PX x (0.55 + 0.45 Size), GUN_GLOW_A x (0.6 + 0.4 Size).
		static constexpr float GUN_GLOW_PX = 10.0f;
		static constexpr float GUN_GLOW_A = 0.45f;
		// Tracers (small arms and instant-hit cannons; never graded, like the old tracer glows).
		static constexpr float TRACER_SPEED = 300.0f;		// Leptons per game frame along the firing line (a 4-cell shot: 3.4 frames).
		static constexpr float TRACER_FADE = 1.5f;			// Game frames the streak takes to fade at the target.
		static constexpr float TRACER_LEN_PX = 26.0f;		// Streak length.
		static constexpr float TRACER_W_PX = 1.0f;			// Streak half width.
		static constexpr float TRACER_CANNON_LEN_PX = 36.0f;	// Instant-hit cannon (120mm): a longer ...
		static constexpr float TRACER_CANNON_W_PX = 1.6f;	// ... wider ...
		static constexpr float TRACER_CANNON_A = 0.95f;		// ... and stronger streak on every shot.
		static constexpr float TRACER_CHANCE_RIFLE = 0.60f;	// Share of rifle shots that show a tracer ...
		static constexpr float TRACER_CHANCE_MG = 0.85f;	// ... and of machine-gun shots;
		static constexpr int FAST_ROF = 30;					// ROF at or below this (Vulcan tower: 26 Classic) throws a second tracer.
		static constexpr int STREAM_ROF = 10;				// MG at or below this ROF (Vulcan tower: 6 Definitive) fires as a stream:
		static constexpr int STREAM_PULSES = 3;				// a tower's shot repeats its flash and one tracer this many times until the next; a vehicle's shot (Definitive buggy: ROF 3) flashes once, with a tracer every shot.
		static constexpr float TRACER_A_MIN = 0.45f;		// Strength from damage: min ...
		static constexpr float TRACER_A_DAMAGE = 0.35f;		// ... plus this x clamp(damage / 40).
		static constexpr float TRACER_SPREAD_LEPTONS = 28.0f;	// Second tracer's offset at the target.
		// Barrel smoke (cannon, artillery, missile launch): a light plume blown out of the muzzle along the shot,
		// slowing, spreading and thinning as it goes; its size, reach and life follow the gun's calibre (Size).
		static constexpr int SMOKE_PUFFS = 4;				// Puffs for a light cannon; +3 at full size.
		static constexpr float SMOKE_LIFE_S = 0.6f;			// Seconds, +0.6 at full size (0.6 .. 1.2 s).
		static constexpr float SMOKE_LIFE_SIZE_S = 0.6f;
		static constexpr float SMOKE_STAGGER_S = 0.035f;	// Puffs leave the barrel one after another this far apart.
		static constexpr float SMOKE_REACH = 70.0f;			// Leptons the lead puff is blown along the shot, +110 at full size;
		static constexpr float SMOKE_REACH_SIZE = 110.0f;
		static constexpr float SMOKE_TRAIN = 0.75f;			// each later puff a share less, so the plume trails back to the muzzle.
		static constexpr float SMOKE_DRAG = 5.0f;			// Per second: how fast the blast's push dies away.
		static constexpr float SMOKE_SPREAD = 0.22f;		// Sideways scatter per lepton travelled (+6 leptons at the muzzle).
		static constexpr float SMOKE_R0_PX = 1.8f;			// Radius at birth ...
		static constexpr float SMOKE_R1_PX = 5.0f;			// ... and at death (+5 at full size).
		static constexpr float SMOKE_A = 0.34f;				// x0.75 for a light cannon up to x1 at full size.
		static constexpr float SMOKE_GREY = 0.66f;
		static constexpr float SMOKE_RISE = 30.0f;			// Leptons per second upward.
		static constexpr float SMOKE_WIND = 40.0f;			// Leptons per second at full wind (the director's wind, ion.h Render_Wind).
	}

	// Group C: impacts and kills.
	namespace Impact {
		// CombatFX's own particles (combatfx.cpp: impact sparks, embers, smoke, damage smoke,
		// fire flicker), same positions and lives, drawn by the shader kinds.
		static constexpr float PUFF_TURBULENCE = 0.55f;		// Noise break-up of smoke puffs (0 smooth .. 1 ragged).
		static constexpr float FIRE_SMOKE_WARM = 0.45f;		// Warm under-glow of fresh fire smoke.
		static constexpr float SPARK_GAIN = 0.45f;			// Spark streak strength over the old line's.
		static constexpr float SPARK_HALF_PX = 0.35f;
		// Hit feedback on vehicles, aircraft and structures (the object itself never moves).
		static constexpr int EVENTS = 1536;
		static constexpr int MAX_DRAWN = 800;				// Hit and kill events drawn a frame.
		static constexpr float FLASH_LIFE = 2.0f;			// Game frames.
		static constexpr float FLASH_PX = 2.8f;				// Radius, + FLASH_PX_PER_TIER per damage tier (0..3).
		static constexpr float FLASH_PX_PER_TIER = 1.6f;
		static constexpr float FLASH_A = 0.48f;
		static constexpr float HOT_LIFE = 12.0f;			// Game frames the struck metal glows (scorch).
		static constexpr float HOT_PX = 2.5f;				// Radius, + HOT_PX_PER_TIER per tier.
		static constexpr float HOT_PX_PER_TIER = 1.5f;
		static constexpr float HOT_A = 0.55f;
		static constexpr float HIT_DEPTH_BIAS = 20.0f;		// Depth bias toward the viewer (sits on the object's face).
		static constexpr int TIER_DAMAGE[3] = { 25, 60, 150 };	// Damage dealt at which tiers 1, 2, 3 start (as combatfx.cpp).
		// Infantry kills.
		static constexpr float BLOOD_LIFE = 5.0f;			// Game frames of the spray (the death animation's first frames).
		static constexpr float BLOOD_SPRAY_PX = 7.0f;		// Spray radius.
		static constexpr float BLOOD_A = 0.70f;
		static constexpr float STAIN_LIFE_S = 9.0f;			// Seconds the ground stain lasts (fading over the last half).
		static constexpr float STAIN_PX = 6.0f;				// Stain radius (flattened 2:1 on the ground).
		static constexpr float STAIN_A = 0.45f;
		static constexpr float CYBORG_SPARKS = 3.0f;		// Spark streaks from a cyborg kill.
	}

	// Group D: aircraft heat trails (GDI Orca family, transport, carryall; Nod Banshee).
	namespace Air {
		static constexpr int MAX_TRAILS = 384;				// Engine trails a frame.
		static constexpr float FULL_SPEED = 40.0f;			// Leptons per game frame at which a trail reaches full length and strength.
		// A healthy aircraft leaves a thin pale contrail; warm trails read as a craft on fire (fire is kept for damage).
		static constexpr float TRAIL_PX = 40.0f;			// Trail length at full speed ...
		static constexpr float TRAIL_MIN_PX = 4.0f;			// ... and when hovering in flight (engine heat only).
		static constexpr float TRAIL_W_PX = 1.3f;			// Trail half width at the engine.
		static constexpr float GDI_A = 0.13f;				// GDI jets: pale vapour, faint.
		static constexpr float GDI_R = 0.86f, GDI_G = 0.91f, GDI_B = 0.98f;
		static constexpr float BANSHEE_A = 0.23f;			// Banshee: cooler plasma glow, stronger.
		static constexpr float BANSHEE_R = 0.45f, BANSHEE_G = 0.85f, BANSHEE_B = 1.0f;
		static constexpr float ENGINE_GLOW_PX = 3.0f;		// The hot spot in an engine at the rear of the hull, seen only from there (Banshee, Firehawk). A lift fan's heat is in its jet.
		static constexpr float ENGINE[4] = { -10.5f, 0.0f, 3.4f, 0.0f };	// The Banshee's engine: ahead, left and up of the draw point, voxels, as Jet's mouths.
		static constexpr float SLOTS[2][4] = { { -10.7f, 5.4f, 2.0f, 0.0f }, { -10.7f, -5.4f, 2.0f, 0.0f } };	// The nozzles in the rear edge of its 3D model, two slots one above the other on each side.
		static constexpr float EXHAUSTS[2][4] = { { -22.0f, 3.5f, 4.5f, 0.0f }, { -22.0f, -3.5f, 4.5f, 0.0f } };	// The two in the rear face of the Firehawk, which has no lift fans.
		static constexpr float ENGINE_SEEN_SIDE = 0.4f, ENGINE_SEEN_BEHIND = 1.2f;	// Share of the spot seen from the side, and what is added the more the engine is turned to the viewer.
		static constexpr float DEPTH_MARGIN = 1.0f;			// Heat trails and hot spots sit at the ground depth below the engine, this far toward the viewer.
	}

	// Group D: the contrail an aircraft leaves hanging behind it (its life and width are contrail.h).
	namespace Vapour {
		static constexpr int MAX_TRAILS = 768;				// Exhausts with a trail alive at once.
		static constexpr int MAX_PIECES = 36000;			// Pieces drawn a frame.
		static constexpr float A = 0.28f;
		static constexpr float R = 0.93f, G = 0.95f, B = 0.98f;
		// Each hull sheds a pair of trails from behind the mouths of its last lift ducts (Jet's mouths): the half width in pixels there.
		static constexpr float ORCA_PX = 1.6f, ORCAB_PX = 2.3f, ORCATRAN_PX = 2.2f, CARRYALL_PX = 2.8f, BANSHEE_PX = 1.2f;
		static constexpr float BANSHEE[2][4] = { { -5.5f, 13.3f, 3.5f, 0.0f }, { -5.5f, -13.3f, 3.5f, 0.0f } };	// The trailing edges of the crescent.
		static constexpr float BANSHEE_R = 0.78f, BANSHEE_G = 0.93f, BANSHEE_B = 0.99f;
		// Night share of the colour and strength: the night grade lifts pale shapes to a blue glow otherwise.
		static constexpr float NIGHT_R = 0.44f, NIGHT_G = 0.40f, NIGHT_B = 0.36f, NIGHT_A = 0.55f;
		// Past CROWD_FREE trails at once each is fainter, by 1 / sqrt(1 + over / CROWD_HALF), so that a fleet's do not hide the field.
		static constexpr float CROWD_FREE = 24.0f, CROWD_HALF = 30.0f;
		static constexpr float OWN_STIR_TICKS = 30.0f;		// An aircraft stirs its own vapour only once it is this old.
		// Loose puffs: radius in half widths of the line, how far each drifts its own way over a life (pixels), strength (several overlap).
		static constexpr float PUFF_R = 1.75f, PUFF_DRIFT_PX = 26.0f, PUFF_A = 0.48f;
		static constexpr float WIND_LEPTONS = 150.0f;		// Downwind drift by the end of its life.
		// Depth toward the viewer per pixel of height: the trail passes over structures lower than itself (their depth key
		// rises a third of a row per row up from the footprint's front corner) and behind what stands well in front of it.
		static constexpr float CLEAR_K = 1.6f;
		static constexpr float CLEAR_MAX = 130.0f;
	}

	// Group D: jumpjet infantry in flight, the GDI aircraft look at a soldier's scale: a pale thrust jet under the pack, a
	// hot spot at the nozzle and a thin pale contrail behind it that lengthens with speed.
	namespace JumpjetTrail {
		static constexpr int MAX_TRAILS = 160;				// Soldiers a frame.
		static constexpr float FULL_SPEED = 14.0f;			// Leptons per game frame (stock JumpjetSpeed) for full length and strength.
		// JUMPJET.SHP fly frames (292-339): the exhaust sits behind the body, 5 to 8 pixels above the feet.
		static constexpr float PACK_BACK_LEPTONS = 28.0f;
		static constexpr float PACK_LIFT_PX = 7.0f;
		static constexpr float PACK_NEARER = 1.0f;			// Before the soldier's picture where he is seen from the side.
		// A 3D soldier's jets leave the two nozzles of the pack on his back (jumpjetpack.h) instead of that place.
		static constexpr float NOZZLE_TILT = 0.4f;			// Blown aft at full speed on top of the lean of the pack itself.
		static constexpr float NOZZLE_SHARE = 0.7f;			// Of the light and width of the one trail and hot spot, to each nozzle.
		static constexpr float TRAIL_PX = 30.0f;			// Contrail length at full speed ...
		static constexpr float TRAIL_MIN_PX = 6.0f;			// ... and hovering.
		static constexpr float TRAIL_W_PX = 1.4f;
		static constexpr float A = 0.26f;					// The GDI jets' contrail colour; stronger than theirs (Air::GDI_A), which a one-pixel trail would lose.
		static constexpr float GLOW_PX = 2.6f;
		static constexpr float JET_SCALE = 0.6f;			// The Orca jet (Jet::) at this size.
	}

	// Group E: Tiberium motes, gas clouds; and the smoke particle systems (group C).
	// Hover MLRS rockets and their smoke trailers (shaderfx.cpp): smooth missile dart, supersonic exhaust cone,
	// volumetric billowing smoke ribbon that lingers after impact, and dynamic amber point glow.
	namespace HoverRocket {
		static constexpr int MAX_TRAILS = 384;
		static constexpr int MAX_KNOTS = 32;
		static constexpr int MAX_PUFFS_PER_TRAIL = 24;
		static constexpr float KNOT_STEP_LEPTONS = 36.0f;
		static constexpr float PUFF_STEP_LEPTONS = 38.0f;
		static constexpr float TRAIL_LIFE_S = 1.45f;
		static constexpr float SMOKE_RISE_LEPTONS = 85.0f;
		static constexpr float SMOKE_WIND_LEPTONS = 55.0f;
		static constexpr float SMOKE_RAD_MIN_PX = 2.6f;
		static constexpr float SMOKE_RAD_GROW_PX = 9.2f;
		static constexpr float SMOKE_A = 0.46f;
		static constexpr float BODY_LEN_PX = 5.5f;
		static constexpr float BODY_TAIL_PX = 2.2f;
		static constexpr float BODY_HALF_W_PX = 1.2f;
		static constexpr float PLUME_LEN_PX = 12.0f;
		static constexpr float PLUME_HALF_W_PX = 1.65f;
		static constexpr float NOZZLE_GLOW_PX = 6.5f;
		static constexpr float LIGHT_REACH_LEPTONS = 260.0f;
		static constexpr float LIGHT_STRENGTH = 0.44f;
	}
	// Artillery 155mm (kind 1) and Juggernaut Jugg90mm (kind 2) ballistic shells (shaderfx.cpp):
	// oriented ordnance casing + nose glint, hot base-bleed tracer, parabolic smoke ribbon, and ground shadow.
	namespace BallisticShell {
		static constexpr int MAX_TRAILS = 384;
		static constexpr int MAX_KNOTS = 48;
		static constexpr int MAX_PUFFS_PER_TRAIL = 32;
		static constexpr float KNOT_STEP_LEPTONS = 44.0f;
		static constexpr float PUFF_STEP_LEPTONS = 32.0f;
		static constexpr float ARTY_TRAIL_LIFE_S = 1.35f;
		static constexpr float JUGG_TRAIL_LIFE_S = 1.10f;
		static constexpr float SMOKE_RISE_LEPTONS = 55.0f;
		static constexpr float SMOKE_WIND_LEPTONS = 48.0f;
		static constexpr float ARTY_SMOKE_RAD_MIN_PX = 2.0f;
		static constexpr float ARTY_SMOKE_RAD_GROW_PX = 6.2f;
		static constexpr float ARTY_SMOKE_A = 0.34f;
		static constexpr float JUGG_SMOKE_RAD_MIN_PX = 1.6f;
		static constexpr float JUGG_SMOKE_RAD_GROW_PX = 4.8f;
		static constexpr float JUGG_SMOKE_A = 0.28f;
		static constexpr float ARTY_BODY_LEN_PX = 7.0f;
		static constexpr float ARTY_BODY_TAIL_PX = 2.0f;
		static constexpr float ARTY_BODY_HALF_W_PX = 1.6f;
		static constexpr float JUGG_BODY_LEN_PX = 5.4f;
		static constexpr float JUGG_BODY_TAIL_PX = 1.6f;
		static constexpr float JUGG_BODY_HALF_W_PX = 1.25f;
		static constexpr float ARTY_TRACER_LEN_PX = 18.0f;
		static constexpr float ARTY_TRACER_HALF_W_PX = 1.35f;
		static constexpr float ARTY_BASE_GLOW_PX = 5.0f;
		static constexpr float JUGG_TRACER_LEN_PX = 14.0f;
		static constexpr float JUGG_TRACER_HALF_W_PX = 1.05f;
		static constexpr float JUGG_BASE_GLOW_PX = 3.8f;
		static constexpr float ARTY_SHADOW_PX = 5.5f;
		static constexpr float JUGG_SHADOW_PX = 4.2f;
		static constexpr float SHADOW_A = 0.34f;
		static constexpr float SHADOW_ALT_SCALE_LEPTONS = 900.0f;
		static constexpr float ARTY_LIGHT_REACH_LEPTONS = 180.0f;
		static constexpr float ARTY_LIGHT_STRENGTH = 0.24f;
		static constexpr float JUGG_LIGHT_REACH_LEPTONS = 140.0f;
		static constexpr float JUGG_LIGHT_STRENGTH = 0.18f;
	}
	// Multi-stage Nuclear Detonation Demo (shaderfx.cpp Draw_Nuke_Detonations; demo only, not a buildable superweapon):
	// atmospheric re-entry streak, bhangmeter double-flash, 3D boiling Ground Zero fireball, full-AOE (11-cell) supersonic
	// Mach shock dome & Wilson vapor cloud, terrain-climbing Mach dust wall, molten crater, and 3D toroidal mushroom cloud.
	namespace Nuke {
		static constexpr int NUKE_SLOTS = 8;
		static constexpr int DOME_SLICES = 32;
		static constexpr int FRONT_PIECES = 32;
		static constexpr int DUST_BILLOWS = 22;
		static constexpr int PLUME_EMBERS = 18;
		static constexpr int WAVE_LIGHTS = 6;
		static constexpr float REENTRY_DX_PX = -94.0f;
		static constexpr float REENTRY_DY_PX = -540.0f;
		static constexpr float REENTRY_WAKE_PX = 165.0f;
		static constexpr float BEND_HALF_PX = 34.0f;
		static constexpr float BEND_PX = 14.5f;
		static constexpr float FLASH_LIGHT_STRENGTH = 1.35f;
		static constexpr float PLUME_LIGHT_STRENGTH = 0.92f;
		static constexpr float WAVE_LIGHT_STRENGTH = 0.62f;
	}
	// C&C 3-inspired Liquid Tiberium ("Ichor-LQ") Missile Blast Demo (shaderfx.cpp Draw_LiqTib_Detonations; demo only):
	// emerald liquid-vapor warhead descent, sub-critical implosion pinch, full-AOE (11-cell) neon-emerald shock dome,
	// ballistic crystal shard sprays, bubbling Ichor crater, and 30-deg 3D raymarched Sarajevo sky-pillar & vortex rings.
	namespace LiqTib {
		static constexpr int SLOTS = 8;
		static constexpr int DOME_SLICES = 32;
		static constexpr int FRONT_PIECES = 32;
		static constexpr int VAPOR_BILLOWS = 22;
		static constexpr int CRYSTAL_SHARDS = 32;
		static constexpr int PLUME_MOTES = 22;
		static constexpr int WAVE_LIGHTS = 6;
		static constexpr float MISSILE_DX_PX = 86.0f;
		static constexpr float MISSILE_DY_PX = -535.0f;
		static constexpr float MISSILE_WAKE_PX = 160.0f;
		static constexpr float BEND_HALF_PX = 36.0f;
		static constexpr float BEND_PX = 15.5f;
		static constexpr float FLASH_LIGHT_STRENGTH = 1.38f;
		static constexpr float PILLAR_LIGHT_STRENGTH = 0.96f;
		static constexpr float WAVE_LIGHT_STRENGTH = 0.68f;
	}
	namespace Tib {
		static constexpr int MAX_MOTES = 9600;				// Motes a frame (4x cap; was 800 with a third of the motes per cell).
		static constexpr float MOTE_PER_CELL = 2.6f;		// Motes per cell at full growth, x richness (was 0.55 + 0.5 above richness 0.85: about 1.05). Fine drifting shimmer, not a few blobs.
		static constexpr int MOTE_MAX_PER_CELL = 4;
		static constexpr float MOTE_PERIOD_S = 8.0f;		// Seconds from rising to fading (+0 .. 4 by hash); was 4 (+0 .. 2).
		static constexpr float MOTE_RISE = 150.0f;			// Leptons risen over a cycle: half the old speed because the cycle is twice as long.
		static constexpr float MOTE_SPREAD = 100.0f;		// Leptons from the cell centre.
		static constexpr float MOTE_PX = 0.75f;				// Radius at 1080p (was 1.6 at every resolution); x (view height / 1080) ^ MOTE_RES_EXP.
		static constexpr float MOTE_RES_EXP = 0.5f;			// Growth of the radius with the view height: 1.41x at 4K.
		static constexpr float MOTE_RES_MIN = 0.8f, MOTE_RES_MAX = 1.5f;
		static constexpr float MOTE_A = 0.90f;				// Peak strength (was 0.55): a smaller, more numerous mote keeps the field's total brightness.
		static constexpr float MOTE_TWINKLE = 0.12f;		// Depth of the slow flicker for these motes (the flame embers keep 0.4).
		static constexpr float MOTE_TWINKLE_RATE = 0.5f;	// Rate share of the flicker (the embers' rate is 1).
		// Species colours (0 green Riparius, 1 blue Vinifera / Cruentus, 2 red).
		static constexpr float SPECIES_RGB[3][3] = { { 0.45f, 1.0f, 0.35f }, { 0.40f, 0.78f, 1.0f }, { 1.0f, 0.40f, 0.35f } };
		/*
		 * Sparks: a few bright specks that leave the crystals of grown cells and glowing plants, rise slowly and go out
		 * within a second or two. Each cell has one slot on its own cycle; a cycle sparks with a chance that grows with the
		 * cell's growth and the night, so the count follows the Tiberium in view. Pale, near white, drawn as a short
		 * upright streak.
		 */
		static constexpr int MAX_SPARKS = 2400;				// Sparks a frame (a bound; a 4K view of large fields at night uses a few hundred).
		static constexpr float SPARK_PERIOD_S = 7.0f;		// Seconds per slot cycle ...
		static constexpr float SPARK_PERIOD_SPAN = 4.0f;	// ... plus 0 .. this by hash.
		static constexpr float SPARK_LIFE_S = 1.5f;			// Seconds a spark lives (x 0.7 .. 1.3 by hash).
		static constexpr float SPARK_CHANCE = 0.75f;		// Chance a fully grown cell's cycle sparks at full night ...
		static constexpr float SPARK_DAY = 0.20f;			// ... and the share of it by day.
		static constexpr float SPARK_GROWTH_EXP = 2.0f;		// Young cells spark far less (chance x growth ^ this).
		static constexpr float SPARK_LIFT = 28.0f;			// Leptons above the ground where a spark leaves the crystals ...
		static constexpr float SPARK_RISE = 70.0f;			// ... and how far it rises over its life.
		static constexpr float SPARK_SPREAD = 90.0f;		// Leptons from the cell centre.
		static constexpr float SPARK_PX = 1.2f; 			// Half width at 1080p (x the motes' resolution scale) ...
		static constexpr float SPARK_STREAK = 3.0f;			// ... and its height as a multiple of it.
		static constexpr float SPARK_A = 1.0f;				// Peak strength.
		static constexpr float SPARK_WHITE = 0.55f;			// Share of the way from the species colour to white.
		static constexpr float SPARK_PLANT_CHANCE = 2.5f;	// A glowing plant's slot sparks this much more often than a cell (x its weight / 256).
		static constexpr float SPARK_PLANT_LIFT = 70.0f;	// A plant's sparks leave its crown, this high.
		// Sparks that wander over bogs and beside changed growth on clear nights (growthlight.h Wisp_At).
		static constexpr int MAX_SPARK_WISPS = 60;			// So many in view,
		static constexpr float SPARK_WISP_SHARE = 0.33f;	// and this share of the cells has one.
		static constexpr float SPARK_WISP_PX = 1.5f;		// The half width of the light,
		static constexpr float SPARK_WISP_A = 0.75f;		// its strength,
		static constexpr float SPARK_WISP_HALO_PX = 6.5f;	// and those of the shine round it.
		static constexpr float SPARK_WISP_HALO_A = 0.20f;
		static constexpr float SPARK_WISP_RGB[2][3] = { { 0.42f, 0.95f, 0.72f }, { 0.68f, 0.95f, 0.40f } };	// From one to the other by hash.
		// Gas clouds (BEHAVIOR_GAS particles: veinhole gas, chemical and Tiberium gas weapons).
		// One particle damages its own cell: the cloud covers that cell diamond.
		static constexpr int MAX_CLOUDS = 1200;
		static constexpr float GAS_HALF_W_PX = 38.0f;		// Billows standing on the cell diamond (fs_cfx.sc kind 8).
		static constexpr float GAS_A = 0.55f;				// Translucent: units show through.
		static constexpr float GAS_A_MIN_ACTIVE = 0.30f;	// Never fainter than this while it still does damage.
		static constexpr float GAS_R = 0.50f, GAS_G = 0.78f, GAS_B = 0.26f;	// When the type has no colour list.
		// Modern HD look (fs_cfx.sc kind 21, G2 + G1 + G3 + G4): ground miasma skirt, dark Viridian core, haze and motes.
		static constexpr float GAS_HD_HALF_W_PX = 42.0f;	// Legacy anchor constant retained for compatibility.
		static constexpr float GAS_HD_FADE_IN = 0.12f;		// Share of a first-stage cloud's life spent thickening.
		static constexpr float GAS_HD_THIN = 0.60f;			// Share of a last-stage cloud's life over which it erodes.
		static constexpr float GAS_HD_FLOOR_RX_PX = 62.0f;
		static constexpr float GAS_HD_FLOOR_RY_PX = 34.0f;
		static constexpr float GAS_HD_FLOOR_LIFT_PX = 2.0f;
		static constexpr float GAS_HD_FLOOR_DEPTH_BIAS = 12.0f;
		static constexpr float GAS_HD_FLOOR_A = 0.84f;
		static constexpr float GAS_HD_CORE_RX_PX = 44.0f;
		static constexpr float GAS_HD_CORE_RY_PX = 38.0f;
		static constexpr float GAS_HD_CORE_LIFT_PX = 12.0f;
		static constexpr float GAS_HD_CORE_DEPTH_BIAS = 10.0f;
		static constexpr float GAS_HD_CORE_A = 0.84f;
		static constexpr float GAS_HD_SHIMMER_RX = 42.0f;
		static constexpr float GAS_HD_SHIMMER_RY = 24.0f;
		static constexpr float GAS_HD_SHIMMER_PX = 0.90f;
		static constexpr float GAS_HD_MOTE_PX = 1.85f;
		static constexpr float GAS_HD_MOTE_A = 0.80f;
		static constexpr float GAS_HD_MOTE_RISE = 55.0f;
		static constexpr float GAS_HD_MOTE_PERIOD_S = 3.2f;
		// Smoke particles (BEHAVIOR_SMOKE: burning buildings, damaged-unit smoke systems).
		static constexpr float SMOKE_R0_PX = 6.0f;
		static constexpr float SMOKE_R1_PX = 15.0f;
		static constexpr float SMOKE_A = 0.42f;
		static constexpr float SMOKE_GREY = 0.40f;
	}

	// Follow-up round (2026-11-15): Orca jets, hover air cushion, vehicle dust, heat shimmer.
	namespace Jet {
		// Replaces the Orca fan blur discs (aircraft.cpp Draw_Rotor_Blur_Disc, is_orca) in the GPU view.
		static constexpr float LEN_HOVER_PX = 5.5f;			// Plume length hovering in flight ...
		static constexpr float LEN_SPEED_PX = 6.5f;			// ... plus this at full speed ...
		static constexpr float LEN_CLIMB_PX = 4.8f;			// ... plus this climbing or descending at full rate.
		static constexpr float CLIMB_FULL = 10.0f;			// Leptons of height per game frame for full climb.
		static constexpr float HALF_W_PX = 1.85f;			// Nozzle half width.
		static constexpr float A_HOVER = 0.28f, A_SPEED = 0.15f, A_CLIMB = 0.12f;	// Strength parts.
		static constexpr float R = 0.74f, G = 0.86f, B = 1.0f;	// A clean pale blue engine glow, not flame.
		static constexpr float AFT_TILT = 0.9f;				// Thrust leans aft with speed (0 straight down).
		// The mouths the jets leave by (airjet.h): the lower edge of the ring round each lift fan, measured on the stock voxels with their
		// HVA offsets. Ahead of the draw point, left of it, up, and the radius, in voxels (one is a pixel or 7.54 leptons); port before
		// starboard, the front pair first. A 3D model's are measured when it is loaded (meshvehicle.h, Measure_Ducts).
		static constexpr float ORCA[2][4] = { { -7.0f, 5.0f, 6.2f, 3.3f }, { -7.0f, -5.0f, 6.2f, 3.3f } };
		static constexpr float ORCAB[2][4] = { { -2.0f, 14.1f, 4.0f, 5.3f }, { -2.0f, -14.1f, 4.0f, 5.3f } };
		static constexpr float ORCAB_2[1][4] = { { -6.35f, 0.0f, 3.72f, 5.69f } };
		static constexpr float ORCATRAN[4][4] = { { 25.5f, 10.0f, 6.4f, 3.3f }, { 25.5f, -9.0f, 6.4f, 3.3f }, { -21.0f, 14.5f, 6.4f, 3.7f }, { -21.0f, -13.5f, 6.4f, 3.7f } };
		static constexpr float CARRYALL[4][4] = { { 16.8f, 10.8f, 9.6f, 5.1f }, { 16.8f, -10.8f, 9.6f, 5.1f }, { -16.1f, 12.7f, 9.6f, 5.1f }, { -16.1f, -12.7f, 9.6f, 5.1f } };
		// A voxel carrier's load is drawn in front of it by its depth. The jets on the viewer's side pass before the load all the same.
		static constexpr float LOAD_NEARER = 23.0f;			// GpuMeshPose::STACK_OVER_VOXEL.
		static constexpr float LOAD_BEHIND = 2.0f;			// And those on the far side lie this far behind it.
	}
	namespace Wake {
		// Amphibious and floating hulls in water reuse the cushion's water shapes as a wake.
		static constexpr float RADIUS_SCALE = 0.8f;			// Share of the hover patch radius.
		static constexpr float MOVING_SPEED = 1.5f;			// Leptons per game frame above which the hull counts as moving.
		static constexpr float IDLE_STRENGTH = 0.35f;		// Floating at rest: a faint ring, no V.
		static constexpr int MAX_HEIGHT = 16;				// HeightAGL above which the hull is not on the water.
		static constexpr int ANIM_REACH = 192;				// A classic Wake sprite this near (leptons) to a unit with a shader wake is left out; under a cell, so a neighbour's splash stays.
	}
	namespace Cushion {
		// Replaces hoverfx.cpp's ground effect in the GPU view; same caller, same strength (lift squared).
		// Rework 2026-11-15: no ring; dust kicks on land, waves on water, decided per screen sector
		// from the cells round the hull; depth-tested at the surface under the craft.
		// Rework 2026-11-16 (b36): the air leaves the hull outline (oriented ellipse; fs_cfx.sc kind 16
		// holds a copy of the HULL_* radii), is thrown aft with speed into a trailing plume (kind 17) and
		// a little heat haze sits behind the fans; a smoothed per-craft state lets it settle.
		static constexpr float RADIUS_PX = 40.0f;			// Reach of the blast at full lift (2:1 on the ground) ...
		static constexpr float BREATH = 0.08f;				// Radius and strength swing with the craft's own bounce, +-this share.
		static constexpr float RADIUS_LOW = 0.7f;			// ... this share of it as the craft settles.
		static constexpr float HULL_HALF_LEN = 0.38f;		// Hull outline in radii of the blast: half length along the facing ...
		static constexpr float HULL_HALF_WID = 0.25f;		// ... and half width.
		static constexpr float SPEED_FULL = 24.0f;			// Leptons per game frame for the full speed share: the Hover MLRS (Speed=7, 17) at HoverBoost 150%.
		static constexpr float MOVE_FLOOR = 0.35f;			// Speed share of a craft that is moving at all.
		static constexpr float RISE_S = 0.25f;				// Seconds for the speed share to rise ...
		static constexpr float FALL_S = 0.9f;				// ... and to fall when the craft stops (the dust settles).
		static constexpr float TURN_S = 0.2f;				// Seconds the trail direction takes to follow a turn.
		static constexpr float STATE_KEEP_S = 5.0f;			// A craft not drawn for this long loses its smoothed state.
		static constexpr float LEPTONS_PER_PX = 7.54f;		// Ground leptons per pixel in the unsquashed ground frame.
		static constexpr float TRAIL_MIN_PX = 14.0f;		// Trail length at rest (ground frame, px) ...
		static constexpr float TRAIL_LEN_PX = 66.0f;		// ... plus this at full speed.
		static constexpr float TRAIL_HALF_W0 = 7.0f;		// Trail half width at the stern and at the far end (px); copy in fs_cfx.sc.
		static constexpr float TRAIL_HALF_W1 = 22.0f;
		static constexpr float TRAIL_A_LAND = 0.36f;		// Trail strength x speed share x the caller's lift.
		static constexpr float TRAIL_A_WATER = 0.40f;
		static constexpr float TRAIL_MIN_K = 0.06f;			// Below this speed share no trail is drawn.
		static constexpr float HAZE_PX = 0.75f;				// Heat haze behind the fans: shift at full lift (45% resting, full moving).
		static constexpr float HAZE_BACK_LEPTONS = 160.0f;	// The fans blow this far aft of the centre, behind the hull (139) ...
		static constexpr float HAZE_LIFT_PX = 9.0f;			// ... and this high.
		static constexpr float HAZE2_BACK_LEPTONS = 260.0f;	// A second, weaker patch further aft while moving.
		static constexpr float HAZE_RX = 11.0f, HAZE_RY = 8.0f;
		static constexpr float A_LAND = 0.45f;				// Overall strength x the caller's (lift squared);
		static constexpr float A_WATER = 0.50f;				// ... the shader caps any pixel at 0.85.
		static constexpr float SAMPLE_LEPTONS = 150.0f;		// Sector sample distance from the hull centre.
		static constexpr float LEVEL_TOLERANCE = 60.0f;		// Ground this much above or below the hull's own gets nothing.
		static constexpr float DEPTH_MARGIN = 3.0f;			// Depth units toward the viewer from the surface.
		// Land strength and look by the land type under the hull centre.
		static constexpr float DUSTY = 1.0f;				// Clear, rough, beach (sand), Tiberium, weeds.
		static constexpr float ROCK = 0.5f;
		static constexpr float PAVEMENT = 1.0f;				// Road, railroad: mode 2 (the shader keeps 18% of the dust) ...
		static constexpr float PAVEMENT_HAZE_K = 1.6f;		// ... and its heat haze is stronger there (the air shows where dust cannot).
		static constexpr float SNOW = 0.8f;					// Snow theatre ground: white powder (mode 1).
		static constexpr float ICE = 0.4f;
		static constexpr float WET_CUT = 1.6f;				// Land strength x max(0, 1 - wet x this): wet ground gives little or none.
		static constexpr float LAND_R = 0.70f, LAND_G = 0.62f, LAND_B = 0.47f;
		static constexpr float SNOW_R = 0.95f, SNOW_G = 0.97f, SNOW_B = 1.0f;
	}
	namespace Dust {
		// Ground vehicles: SpeedType Wheel (1.0); fast Track/Amphibious with MaxSpeed >= _Scale_To_256(6) (0.58);
		// slower heavy Track/Amphibious (0.34, low loft); harvesters & weeders (0.30); hover, air, non-vehicles: none;
		// walkers (SpeedType Foot): scaled radial burst on footfalls (Walker_Dust).
		static constexpr int TRACK_MIN_SPEED = 15;
		static constexpr float WHEEL_K = 1.0f, TRACK_K = 0.58f, HARVEST_K = 0.30f;
		// A footfall raises a low, faint kick of dust round the foot, not a cloud: Titans, Wolverines and Mammoth Mk IIs walk
		// all the time, so the bursts add up across a group.
		static constexpr float WALKER_MIN_SPEED = 2.0f;
		static constexpr float WALKER_K = 0.6f;
		static constexpr int WALKER_BURST_PUFFS = 4;
		static constexpr float WALKER_RING_LEPTONS = 28.0f;
		static constexpr float WALKER_BURST_LEPTONS = 42.0f;
		static constexpr float WALKER_LIFE_S = 0.8f;
		static constexpr float WALKER_LOFT = 4.0f;			// Leptons the puffs rise over their life (a vehicle's trail: 10).
		static constexpr float WALKER_SCALE_BASE = 0.55f, WALKER_SCALE_FOOT = 0.3f;	// Puff size: base + this x the foot's size over a 7 px foot.
		static constexpr int POOL = 3072;					// Puffs alive at once (ring; oldest overwritten).
		static constexpr int MAX_DRAWN = 2560;
		static constexpr int CONVOY_POOL = 384;				// Under-hull ground dust veils for massed convoys.
		static constexpr int CONVOY_MAX_DRAWN = 256;
		static constexpr int EMIT_EVERY = 2;				// Game frames between puffs per vehicle (alternate sides).
		static constexpr float MIN_SPEED = 3.0f;			// Leptons per game frame below which nothing is raised.
		static constexpr float FULL_SPEED = 24.0f;			// ... and at which it is full.
		static constexpr float LIFE_S = 0.9f;
		static constexpr float R0_PX = 3.0f, R1_PX = 9.0f;
		static constexpr float A = 0.26f;
		static constexpr float WIND = 30.0f;				// Leptons per second at full wind.
		static constexpr float BACK_LEPTONS = 70.0f;		// Behind the centre ...
		static constexpr float SIDE_LEPTONS = 40.0f;		// ... at either side (wheels / tracks).
		static constexpr float WET_LIMIT = 0.25f;			// No dust once the ground is this wet.
		static constexpr float R = 0.62f, G = 0.55f, B = 0.42f;			// Dry dirt.
		static constexpr float SNOW_R = 0.92f, SNOW_G = 0.94f, SNOW_B = 0.98f, SNOW_A = 0.5f;	// Snow theatre: faint spray.
	}
	// Dropships (AircraftTypeClass IsDropship: the Orbital Drop wave ships and the campaign dropship):
	// engine plumes and heat shimmer, a cooling vapour trail along the flight path, a ground blast
	// that grows as the ship comes down, dust bursts at touchdown and lift-off, a light on the ground
	// at night. Sizes are estimates against the model (about three Orca transports long): tune in game.
	namespace Dropship {
		static constexpr int MAX_SHIPS = 24;					// Ships given the full treatment a frame; further ones get plumes and the ground blast only.
		static constexpr float VIEW_MARGIN_PX = 420.0f;		// A ship farther than this outside the view makes no trail and no burst.
		static constexpr int NOZZLE_COUNT = 4;				// Four wing-pod lift nozzles (fore left/right, aft left/right).
		static constexpr float NOZZLE_FORE = 122.0f;		// Fore pair ahead of the centre (leptons) ...
		static constexpr float NOZZLE_FORE_SIDE = 131.0f;	// ... and each side.
		static constexpr float NOZZLE_AFT = 161.0f;			// Aft pair behind the centre (leptons) ...
		static constexpr float NOZZLE_AFT_SIDE = 131.0f;	// ... and each side.
		// The same nozzles as the jets' mouths (Jet::ORCA): the undersides of the pods, on the stock voxel.
		static constexpr float NOZZLES[NOZZLE_COUNT][4] = { { 14.6f, 17.3f, 12.5f, 4.5f }, { 14.6f, -17.3f, 12.5f, 4.5f }, { -21.4f, 17.3f, 10.5f, 4.5f }, { -21.4f, -17.3f, 10.5f, 4.5f } };
		// Engine thrust 0..1 from what the ship does: hovering, speed, climbing, braking down.
		static constexpr float THRUST_BASE = 0.55f, THRUST_SPEED = 0.20f, THRUST_CLIMB = 0.30f, THRUST_DESCENT = 0.20f;
		static constexpr float FULL_SPEED = 30.0f;			// Leptons per game frame.
		static constexpr float CLIMB_FULL = 16.0f;			// Leptons of height per game frame (fly.cpp climbs 16).
		static constexpr float DESCENT_FULL = 48.0f;		// ... and the fastest landing descent.
		static constexpr float SPOOL_UP = 0.20f, SPOOL_DOWN = 0.04f;	// Thrust change per game frame: the engines wind down for about a second after touchdown.
		// A short pale blue thrust glow: orange jets and a glowing trail read as a craft on fire.
		static constexpr float JET_HOVER_PX = 11.0f, JET_SPEED_PX = 6.0f, JET_CLIMB_PX = 10.0f, JET_DESCENT_PX = 8.0f;
		static constexpr float JET_HALF_W_PX = 4.5f;
		static constexpr float JET_A = 0.26f;
		static constexpr float JET_R = 0.70f, JET_G = 0.85f, JET_B = 1.0f;
		static constexpr float AFT_TILT = 0.9f;
		static constexpr float SHIMMER_RX_PX = 20.0f, SHIMMER_RY_PX = 26.0f, SHIMMER_PX = 1.2f;
		static constexpr float SHIMMER_AFT_LEPTONS = 160.0f;	// A second shimmer behind each engine once the ship moves.
		static constexpr float SHIMMER_GROUND_H = 1100.0f;	// Hot air over the ground below this height.
		// Vapour trail: a puff per nozzle every EMIT_EVERY game frames, hot at birth, cooling and widening.
		static constexpr int POOL = 2560;					// Puffs alive at once (ring, oldest overwritten).
		static constexpr int MAX_DRAWN = 1920;
		static constexpr int MAX_GLOWS = 384;				// Hot cores along the first part of the trail.
		static constexpr int EMIT_EVERY = 3;
		static constexpr float THRUST_MIN = 0.25f;			// No vapour below this thrust.
		static constexpr float LIFE_S = 1.8f;
		static constexpr float R0_PX = 3.0f, R1_PX = 9.0f;	// Thin pale contrails, no glowing core.
		static constexpr float A = 0.09f;
		static constexpr float HOT_FRAC = 0.08f;			// Share of the life during which the puff is tinted by the jet.
		static constexpr float HOT_A = 0.0f;
		static constexpr float RISE = 70.0f;				// Leptons per second the vapour climbs while it is hot, slowing.
		static constexpr float DIFFUSE = 110.0f;			// Leptons the vapour spreads sideways by the end of its life.
		static constexpr float WIND = 30.0f;				// Leptons per second at full wind.
		// The jets carry each puff down this far (easing out over BLOW_FRAMES game frames), faster than the ship's
		// fastest landing descent, so the vapour of a ship coming down never hangs over its own hull.
		static constexpr float BLOW = 720.0f, BLOW_FRAMES = 5.0f;
		static constexpr float BLOW_SPEED_CUT = 0.7f;		// Share of the push lost at full speed (the jets lean aft).
		static constexpr float FLOOR_LIFT = 24.0f;			// The pushed vapour stops this far above the ground it was blown at.
		static constexpr float HOT_R = 0.78f, HOT_G = 0.88f, HOT_B = 1.0f;
		static constexpr float COOL_R = 0.88f, COOL_G = 0.90f, COOL_B = 0.94f;
		// Ground blast under the ship (the hover craft's dust shape, much larger): grows as height drops.
		static constexpr float BLAST_H = 1500.0f;			// Leptons of height at which the downwash reaches the ground.
		static constexpr float BLAST_POWER = 1.4f;			// Strength = (1 - height / BLAST_H) ^ this.
		static constexpr float DUST_R_MIN_PX = 34.0f, DUST_R_MAX_PX = 86.0f;
		static constexpr float DUST_A = 0.50f;
		static constexpr float SETTLE_S = 3.5f;				// The blast dies away over this long after touchdown.
		static constexpr float LEVEL_TOLERANCE = 80.0f;		// Ground this much above or below the ship's gets no dust.
		static constexpr float PAVEMENT_K = 0.35f, ROCK_K = 0.5f, SNOW_K = 0.85f, ICE_K = 0.45f;
		// Touchdown and lift-off bursts: a ring of puffs thrown along the ground, a few billows rising.
		static constexpr int EVENTS = 12;
		static constexpr int RING_PUFFS = 18;
		static constexpr int BILLOWS = 5;
		static constexpr float TOUCH_S = 3.4f, LIFT_S = 2.6f, LIFT_K = 0.85f;
		static constexpr float BURST_LEPTONS = 640.0f;		// Distance the front reaches.
		static constexpr float PUSH_RATE = 2.4f;			// Front = reach x (1 - exp(-rate x seconds)).
		static constexpr float BURST_R0_PX = 7.0f, BURST_R1_PX = 24.0f;
		static constexpr float BURST_A = 0.32f;
		static constexpr float BILLOW_RISE = 230.0f;		// Leptons the billows climb.
		// Light under the engines, scaled by darkness (Scen->CurrentAmbientLight).
		static constexpr int LIGHT_SHIPS = 6;
		static constexpr float LIGHT_A = 0.12f;
		static constexpr float LIGHT_REACH_CELLS = 2.6f;
		static constexpr float LIGHT_H = 1800.0f;			// Height above which the ground gets (nearly) none.
		static constexpr float LIGHT_DARK_SPAN = 0.5f;		// Ambient drop (1 = day) giving full strength.
		static constexpr float LIGHT_DAY_FLOOR = 0.10f;
		static constexpr float LIGHT_R = 0.78f, LIGHT_G = 0.86f, LIGHT_B = 1.0f;
	}

	// Underground units (Subterranean APC, Devil's Tongue and any other digger of the tunnel locomotor) going down and
	// coming up. Replaces the DIG animation's sprite on GPU frames (the animation object itself still runs).
	// Displaces and fractures the actual pre-sprite rendered terrain (_FxCopy -> s_cfxGround) in a two-pass crust collar
	// (rear/ground + upturned front lip over the hull) keyed by GpuTerrain_Ground_Class_At, with angular two-toned
	// tumbling crust shards and material-tuned dust. Sizes scale from W, the half width in pixels of the unit's footprint.
	namespace Dig {
		static constexpr int EVENTS = 96;					// Dig sites remembered (ring): a dive and a surfacing each.
		static constexpr int MAX_SITES = 32;				// Sites drawn a frame (nearest the newest).
		static constexpr float W_PER_SIZE = 0.5f;			// Footprint half width (px) per pixel of the model's largest size.
		static constexpr float W_MIN_PX = 16.0f, W_MAX_PX = 40.0f, W_DEFAULT_PX = 24.0f;
		static constexpr float W_MONTAUK_PX = 36.0f;		// The Montauk stands on end in its hole, spikes and mandibles included.
		static constexpr float LINGER_DIVE_S = 8.0f;		// After the unit is down: disturbed ground scar settles and lingers.
		static constexpr float LINGER_SURFACE_S = 10.0f;	// After the unit is out: the torn crust slumps into a scar and lingers.
		static constexpr float FADE_S = 3.0f;				// Then the scar fades back cleanly.
		static constexpr float STALE_S = 20.0f;				// A site whose unit never reports being through is closed after this.
		static constexpr float FALLBACK_S = 2.4f;			// Window of a site recorded without its unit.
		// Displaced real-terrain crust collar (GPU_CFX_BURROW).
		static constexpr float COLLAR_K = 2.05f;			// Ground ellipse radius, in W.
		static constexpr float COLLAR_LIFT_HEAVE_K = 0.21f;	// Pre-breach intact dome heave height, in W.
		static constexpr float COLLAR_LIFT_DIVE_K = 0.40f;	// Peak upturned rim lift while diving, in W.
		static constexpr float COLLAR_LIFT_SURFACE_K = 0.46f;	// Peak upturned rim lift at surfacing breakout, in W.
		static constexpr float COLLAR_SCAR_SHARE = 0.34f;	// Fraction of rim relief kept once the hole collapses into a scar.
		static constexpr float HEAVE_RAMP_S = 0.35f;		// Pre-breach ground bulge ramp duration.
		static constexpr float BREACH_OPEN_S = 0.16f;		// Explosive crust peel duration once the nose breaks the surface.
		static constexpr float DIVE_HOLE_CLOSE_S = 1.6f;	// Hole collapses inward after a diving unit slips underground.
		static constexpr float SURFACE_HOLE_CLOSE_S = 1.1f;	// Hole collapses inward after a surfacing unit exits.
		static constexpr float RING_S = 0.65f;				// Shock dust ring on breakout/dive start.
		static constexpr float RING_K = 1.75f;
		static constexpr float RING_A = 0.46f;
		static constexpr float RING_DARK = 0.65f;
		// Angular tumbling crust shards (GPU_CFX_CRUST_SHARD, style 0) and fine grit spray (style 1).
		static constexpr float CLOD_RATE_BASE = 14.0f, CLOD_RATE_PER_W = 0.50f;	// Shards per second.
		static constexpr int CLODS_MAX = 64;
		static constexpr float FLIGHT_MIN_S = 0.48f, FLIGHT_MAX_S = 0.90f;
		static constexpr float LAND_S = 1.1f;				// A landed shard rests and fades this long.
		static constexpr float RISE_MIN_K = 0.55f, RISE_MAX_K = 1.65f;			// Heavier parabolic arc above ground, in W.
		static constexpr float REACH_MIN_K = 0.85f, REACH_MAX_K = 2.65f;		// Wider outward landing reach, in W.
		static constexpr float CLOD_PX_MIN = 1.6f, CLOD_PX_MAX = 3.4f;			// At W 24; scales with W.
		static constexpr float CHUNK_SHARE = 0.22f, CHUNK_K = 1.35f;			// Heavier slabs (lower arc, nearer rim).
		static constexpr float CLOD_A = 0.96f;
		static constexpr float CLOD_DARK_MIN = 0.84f, CLOD_DARK_MAX = 1.12f;
		static constexpr float FORWARD_SHARE = 0.65f;		// Share of a dive's shards thrown ahead of the nose ...
		static constexpr float FORWARD_SPREAD = 2.2f;		// ... within this arc, radians.
		static constexpr float GRIT_RATE = 34.0f;			// Fast fine grit/pebble flecks per second while digging.
		static constexpr int GRIT_MAX = 56;
		static constexpr float GRIT_PX_MIN = 0.9f, GRIT_PX_MAX = 1.9f;
		static constexpr int SCAR_CLODS = 10;				// Persistent settled rubble chunks resting around the scar rim.
		static constexpr float RUNOFF_RATE = 22.0f;			// Cascading dirt/snow sliding off an emerging hull.
		static constexpr float RUNOFF_AFTER_S = 0.70f;		// Continues briefly as the vehicle settles onto its treads.
		// Surfacing breakout burst.
		static constexpr int BURST_CLODS = 16;				// Crust slabs thrown at once (+ W / BURST_W_PER) ...
		static constexpr float BURST_W_PER = 3.2f;
		static constexpr float BURST_S = 0.26f;
		static constexpr float BURST_RISE_MIN_K = 0.95f, BURST_RISE_MAX_K = 2.25f;
		static constexpr float BURST_REACH_MIN_K = 0.80f, BURST_REACH_MAX_K = 2.75f;
		static constexpr float BURST_FLIGHT_MIN_S = 0.65f, BURST_FLIGHT_MAX_S = 1.10f;
		static constexpr int BURST_GRIT = 34;				// High-speed grit/powder spray crown at breakout.
		static constexpr int BURST_DUST = 14;				// Ground-hugging radial blowout dust/powder apron.
		static constexpr float BURST_DUST_S = 1.6f, BURST_DUST_A = 0.72f, BURST_DUST_REACH_K = 2.4f;
		static constexpr int SEAM_DUST = 6;					// Tight hull-hugging dust/powder cloud at the breach seam.
		static constexpr float SEAM_DUST_S = 1.25f, SEAM_DUST_A = 0.68f;
		// Dust rolling off the ground and rising from the hole.
		static constexpr float ROLL_RATE = 10.0f, ROLL_LIFE_S = 1.7f, ROLL_A = 0.54f;
		static constexpr float ROLL_R0_K = 0.38f, ROLL_R1_K = 1.15f;
		static constexpr float ROLL_REACH_MIN_K = 1.5f, ROLL_REACH_MAX_K = 2.6f;
		static constexpr float PLUME_RATE = 6.5f, PLUME_LIFE_S = 1.55f, PLUME_A = 0.48f;
		static constexpr float PLUME_RISE_K = 1.55f;
		static constexpr float PLUME_R0_K = 0.36f, PLUME_R1_K = 0.95f;
		static constexpr float DUST_LIGHTEN = 1.18f;
		static constexpr float WET_DUST_CUT = 0.75f;
		static constexpr float TIB_TINT = 0.28f;
		static constexpr float TIB_R = 0.32f, TIB_G = 0.48f, TIB_B = 0.20f;
		static constexpr float GRASS_TRAMPLE_CELLS = 1.15f;	// Radius (cells) flattened in gpugrass around the breach; a site wider than W_DEFAULT_PX flattens more.
	}
	// Visceroid slime trail: ground marks left by moving small and large visceroids.
	namespace Slime {
		static constexpr int POOL = 2560;					// Marks alive at once (ring; oldest overwritten): about 60 moving visceroids.
		static constexpr int MAX_DRAWN = POOL;				// Every mark on screen is drawn: a far zoom shows more of them.
		static constexpr float SPACING_LEPTONS = 36.0f;		// Distance travelled between marks.
		// Game frames between two rendered frames that a unit track still bridges. A paced draw (zoomed, or a slow frame)
		// runs up to four ticks undrawn (mainloop.cpp PACED_TICKS_PER_DRAW); the marks of the skipped ticks are laid then.
		static constexpr int TRACK_GAP_MAX = 8;
		static constexpr float LIFE_S = 16.0f;				// Seconds until fully dry and gone.
		static constexpr float FRESH = 0.12f;				// Share of the life it takes to reach full strength.
		static constexpr float RADIUS_PX = 7.5f;			// Smear half width (flattened 2:1 on the ground); the large visceroid x LARGE_K.
		static constexpr float LARGE_K = 1.35f;
		static constexpr float BODY_A = 0.50f;
		static constexpr float BODY_R = 0.16f, BODY_G = 0.34f, BODY_B = 0.07f;
		static constexpr float GLOSS_DRY = 0.45f;			// Share of the life the sheen, glow and bubbles last (the mark dries over it).
		static constexpr float DEPTH_MARGIN = 3.0f;
	}
	// Liquid Tiberium goo (docs/gpu_combat_effects.md section 16): the goo shape's feeders besides the slime trail.
	// The shape itself (ripple, rim, sheen, bubbles) is in fs_cfx.sc kind 18; the visceroid body in fs_gpusprite.sc kind 9.
	namespace Goo {
		static constexpr float FALLBACK_SUN[3] = { -0.45f, -0.50f, 0.74f };	// Direction to the sun in ground axes when the voxel light is unset.
		static constexpr float SUN_MIN_Z = 0.25f;			// The sun is kept at least this high so the sheen never vanishes.
		// Inner glow of a fresh slime mark, added after the lights (so it shows at night).
		static constexpr float GLOW_LIFE = 0.5f;			// Share of a mark's life it glows.
		static constexpr float GLOW_A = 0.12f;				// Strength at full night; GLOW_DAY of it by day.
		static constexpr float GLOW_DAY = 0.35f;
		static constexpr float GLOW_R = 0.25f, GLOW_G = 0.95f, GLOW_B = 0.40f;
		// Chemical splash puddles: a CHEMSPLT animation (Chem Spray hit) leaves a green puddle behind.
		static constexpr int PUDDLES = 48;					// Puddles alive at once (ring).
		static constexpr int PUDDLE_MERGE_LEPTONS = 96;		// A splash this close to a live puddle wets that one again instead of stacking a new one.
		static constexpr int PUDDLE_MAX_LIFT = 208;			// Leptons above the ground past which a splash (on a bridge or in the air) leaves none.
		static constexpr float PUDDLE_LIFE_S = 22.0f;
		static constexpr float PUDDLE_RADIUS_PX = 24.0f;	// Half width of the settled puddle (flattened 2:1); varies +/- 20 percent.
		static constexpr float PUDDLE_SPREAD_S = 0.9f;		// Time to spread from a splat to its full size.
		static constexpr float PUDDLE_FRESH_S = 0.35f;		// Fade-in.
		static constexpr float PUDDLE_A = 0.60f;
		static constexpr float PUDDLE_DRY = 0.6f;			// Share of the life it stays wet.
		static constexpr float PUDDLE_R = 0.20f, PUDDLE_G = 0.42f, PUDDLE_B = 0.09f;
		// Visceroid light: a faint Tiberium-green pool under each visceroid at night.
		static constexpr int MAX_LIGHTS = 32;
		static constexpr float LIGHT_REACH_CELLS = 1.6f;
		static constexpr float LIGHT_NIGHT = 0.12f;
		static constexpr float LIGHT_R = 0.30f, LIGHT_G = 1.0f, LIGHT_B = 0.42f;
		static constexpr float LIGHT_PULSE = 0.30f;
		static constexpr float LIGHT_PULSE_HZ = 0.14f;
		static constexpr float LIGHT_HEIGHT = 90.0f;		// Leptons above the ground.
	}
	// The light under an animal with WildGlow= (wildlight.h); colour, strength and reach come from its art.
	namespace Fauna {
		static constexpr int MAX_LIGHTS = 32;
		static constexpr float LIGHT_HEIGHT = 140.0f;		// Leptons above the ground, less for a short reach.
		static constexpr float LIGHT_HEIGHT_SHARE = 0.4f;	// Most of the reach the height may be.
	}
	// Footprints and track marks pressed into snow-theatre snow (clear and rough ground only).
	// Timed on the wall clock; the snow clock runs faster while it snows.
	namespace Prints {
		static constexpr int POOL = 9600;					// Marks alive at once (ring; oldest overwritten).
		static constexpr int MAX_DRAWN = 7200;
		static constexpr int MAX_QUADS = 7200;				// Total quad budget cap across base + shoulder-rim marks.
		static constexpr float LIFE_S = 60.0f;				// Seconds at no snowfall until a mark is gone.
		static constexpr float SNOWFALL_RATE = 0.75f;		// Moderated extra fade speed at full snowfall (x1.75 at 1.0) so tracks stay legible.
		static constexpr float MIN_SPEED = 1.0f;			// Leptons per game frame below which nothing is left.
		static constexpr float FOOT_SPACING = 56.0f;		// Leptons between alternating infantry footfalls.
		static constexpr float FOOT_SIDE = 14.0f;			// Half the gap between the two feet.
		static constexpr float FOOT_RX_PX = 2.6f, FOOT_RY_PX = 1.5f;
		static constexpr float FOOT_A = 0.62f;
		static constexpr float WALKER_SPACING = 150.0f;		// Legged vehicles: one big footfall at a time.
		static constexpr float WALKER_SIDE = 60.0f;
		static constexpr float WALKER_RX_PX = 7.0f;
		static constexpr float WALKER_PX_PER_SIZE = 0.11f;	// Footfall half width (px) per voxel of the model's largest size, clamped to the next two.
		static constexpr float WALKER_MIN_PX = 3.5f, WALKER_MAX_PX = 10.0f;
		static constexpr float FRESH_S = 0.15f;				// Fade-in so a mark does not pop.
		static constexpr float R = 0.17f, G = 0.23f, B = 0.34f;	// Crisp cool-shadow pressed snow: high contrast against lit snow.
		static constexpr float DEPTH_MARGIN = 3.0f;
	}
	// Tiberium Floater: a soft light on the ground under it at night, and the discharge when it attacks.
	namespace Floater {
		static constexpr int EVENTS = 64;					// Discharges alive at once (ring).
		static constexpr int MAX_LIGHTS = 32;
		static constexpr float LIGHT_REACH_CELLS = 2.2f;
		static constexpr float LIGHT_NIGHT = 0.22f;			// Peak light strength at full night.
		static constexpr float LIGHT_R = 0.35f, LIGHT_G = 1.0f, LIGHT_B = 0.5f;
		static constexpr float LIGHT_PULSE = 0.25f;			// Depth of the slow swell of the light.
		static constexpr float LIGHT_PULSE_HZ = 0.18f;
		static constexpr float LIGHT_HEIGHT = 140.0f;		// Leptons above the ground.
		static constexpr float DISCHARGE_FRAMES = 7.0f;		// Life of the arc (game frames).
		static constexpr float LIGHT_BOOST = 2.5f;			// Light multiplier at the moment of a discharge.
		static constexpr float LIFT_PX = 22.0f;				// The arc starts this far above the muzzle point (the bladder).
		static constexpr float ARC_A = 0.85f;
		static constexpr float ARC_CORE_PX = 0.8f, ARC_GLOW_PX = 2.4f, ARC_FLICKER = 0.9f;
		static constexpr float ARC_JAG_PX = 5.0f;			// Sideways wander of the arc's two inner points.
		static constexpr float ARC_R = 0.55f, ARC_G = 1.0f, ARC_B = 0.65f;
	}
	// Tiberian Fiend: the crystalline streak of a shard attack.
	namespace Fiend {
		static constexpr int EVENTS = 24;					// Streaks alive at once (ring; a volley is 3 shards).
		static constexpr float LIFE_FRAMES = 9.0f;
		// Screen offset (x right, y down) from the launch point to the spine cluster in DOGGIE.SHP's fire frames, by InfantryClass::HumanShape facing.
		static constexpr float SPINE_PX[8][2] = {{-1.0f, 4.5f}, {-2.0f, 3.5f}, {-5.0f, 4.5f}, {-3.0f, 6.5f}, {0.0f, 7.5f}, {5.0f, 6.5f}, {8.0f, 4.5f}, {6.0f, 2.5f}};
		static constexpr float LENGTH_PX = 34.0f;			// Streak length at its fullest.
		static constexpr float REACH_PX = 60.0f;			// How far the head travels toward the target.
		static constexpr float SPREAD_PX = 4.0f;			// Sideways offset of the three shards of a volley.
		static constexpr float A = 0.80f;
		static constexpr float CORE_PX = 0.7f, GLOW_PX = 1.6f, FLICKER = 0.5f;
		static constexpr float R = 0.70f, G = 1.0f, B = 0.80f;
	}
	// EM Pulse cannon: the PulsPr plasma ball in flight, the pulse (the animations of 1999, empfxmath.h) and the sparks on what it disabled.
	namespace Emp {
		static constexpr float HEAD_PX = 6.2f;				// Ball halo radius in flight.
		static constexpr float TAIL_PX = 26.0f;				// Ionised trail behind the ball.
		static constexpr float HALO_A = 0.92f;
		static constexpr float TRAIL_A = 0.54f;
		static constexpr int BALL_ARCS = 5;					// Arcs crawling from the ball in flight.
		static constexpr float BALL_ARC_PX = 16.0f;
		static constexpr float ARC_STEP_HZ = 30.0f;			// The arcs are redrawn this often.
		static constexpr float ARC_CORE_PX = 0.52f, ARC_GLOW_PX = 1.25f, ARC_FLICKER = 0.8f;
		static constexpr float BOLT_CORE_PX = 0.82f, BOLT_GLOW_PX = 2.35f;	// The heavier arcs of the ball.
		static constexpr float ARC_A = 0.95f;
		static constexpr float R = 0.54f, G = 0.80f, B = 1.0f;
		static constexpr float VIOLET_R = 0.44f, VIOLET_G = 0.30f, VIOLET_B = 1.0f;
		static constexpr float GROUND_GLOW_PX = 54.0f;		// Moving glow on the ground under the ball (flattened 2:1).
		static constexpr float GROUND_GLOW_A = 0.38f;
		static constexpr float BALL_LIGHT = 0.68f;			// FLASH light strength under the ball.
		static constexpr float BALL_LIGHT_REACH = 3.5f;		// Cells.
		static constexpr float JAG_PX = 2.8f;

		static constexpr int PULSES = 16;					// Pulses remembered as having an animation of their own (ring).
		static constexpr int PULSE_MAX_CELLS = 48;			// Cells the disc and the ring are laid over at most, from the middle.
		static constexpr int PULSE_MIN_QUADS = 600;			// Quads that must be left, or the old animation is drawn.
		static constexpr float PULSE_RISE = 14.0f;			// Rows of depth the disc and the ring stand before the ground: they wash about ten pixels up walls and hulls.
		static constexpr float DISC_EDGE = 1.16f;			// The disc's ragged rim and its glow reach this far over its radius.
		static constexpr float PULSE_REDUCED_A = 0.6f;		// With fewer flashes: strength of the pulse and of the sparks ...
		static constexpr float BOLT_HOLD_REDUCED = 3.0f;	// ... and frames a bolt of the disc keeps its shape.
		static constexpr float FLASH_NEAR = 26.0f;			// Rows of depth the flash stands before the ground under it.
		static constexpr float FLASH_LIFT_PX = 5.0f;		// Its middle above that point.
		static constexpr float FLASH_HALO = 1.9f;			// Its quad over its radius: where the halo ends (fs_cfx.sc Emp_Flash).
		static constexpr float FLASH_REACH = 9.5f;			// Its light: cells at most, strength and colour.
		static constexpr float FLASH_STRENGTH = 0.95f;
		static constexpr float FLASH_R = 0.80f, FLASH_G = 0.72f, FLASH_B = 1.0f;
		static constexpr int WAVE_LIGHTS = 6;				// Lights running outwards with the disc or the ring.
		static constexpr float WAVE_LIGHT_REACH = 3.4f;		// Cells.
		static constexpr float WAVE_LIGHT_STRENGTH = 0.52f;
		static constexpr float WAVE_R = 0.42f, WAVE_G = 0.36f, WAVE_B = 1.0f;
		static constexpr float SPARK_CORE_PX = 0.62f, SPARK_GLOW_PX = 0.75f;	// A spark's line: a pixel wide in 1999.
		static constexpr float SPARK_A = 0.95f;
		static constexpr float SPARK_R = 0.52f, SPARK_G = 0.36f, SPARK_B = 1.0f;
		static constexpr float SPARK_NEAR = 32.0f;			// Rows of depth the sparks stand before the point they are drawn at: before the hull round it.
		static constexpr float SPARK_LIGHT_PX = 16.0f;		// The light they throw on it: radius, strength while bolts run over it ...
		static constexpr float SPARK_LIGHT_A = 0.22f;
		static constexpr int SPARK_BOLT_LINES = 9;			// ... which is in the frames with at least so many lines.
	}
	// Meteor storms (anims with IsMeteor: METLARGE / METSMALL from the shower action, METEOR01 / METEOR02 voxels from the impact action). Times in game frames, sizes in view pixels at native 4K.
	namespace Meteor {
		static constexpr int MAX_FULL = 96;					// Meteors drawn in full a frame (nearest to landing first).
		static constexpr int MAX_LITE = 96;					// Further meteors drawn with a glow, a short trail and the ground spot only.
		static constexpr int MAX_LIT = 80;					// Meteors that carry FLASH lights (two each).
		static constexpr float SMALL_SCALE = 0.7f;			// Small meteors: every size and reach below times this.
		static constexpr float HEAD_PX = 15.0f;				// Hot core radius.
		static constexpr float HALO_PX = 36.0f;				// Wide red halo round the core.
		static constexpr float HEAD_A = 0.85f, HALO_A = 0.40f;
		static constexpr float TRAIL_FRAMES = 7.0f;			// Length of the flame, in frames of travel (follows the true path) ...
		static constexpr float TRAIL_MIN_PX = 40.0f;		// ... held between these.
		static constexpr float TRAIL_MAX_PX = 240.0f;
		static constexpr float OUT_HALF_W = 7.0f, OUT_A = 0.80f;	// Outer red-orange flame.
		static constexpr float IN_HALF_W = 4.2f, IN_A = 0.90f;		// Inner yellow-white flame (about half as long).
		static constexpr int EMBERS = 5;					// Glowing flecks shed behind the body.
		static constexpr float EMBER_LIFE = 16.0f;
		static constexpr float EMBER_PX = 3.2f, EMBER_SPREAD_PX = 26.0f, EMBER_DROP_PX = 22.0f;
		static constexpr int SMOKE = 4;						// Smoke puffs strung along the path.
		static constexpr float SMOKE_LIFE = 15.0f;
		static constexpr float SMOKE_PX0 = 14.0f, SMOKE_PX1 = 40.0f, SMOKE_A = 0.42f;
		static constexpr float SMOKE_RISE = 5.0f;			// Leptons of climb per frame of age.
		static constexpr float APPROACH_FRAMES = 45.0f;		// The ground spot and light begin this long before landing.
		static constexpr float SHADOW_PX = 50.0f, SHADOW_A = 0.42f;		// Dark spot at the landing point (radius, strength at landing).
		static constexpr float SPOT_GLOW_PX = 60.0f, SPOT_GLOW_A = 0.40f;	// Hot spot of light on the ground.
		static constexpr float BODY_LIGHT = 0.62f, BODY_LIGHT_REACH = 3.2f;	// Light riding with the meteor (strength, cells).
		static constexpr float GROUND_LIGHT = 0.70f, GROUND_LIGHT_REACH = 5.0f;	// Light at the landing point at full approach.
		static constexpr int IMPACTS = 128;					// Landings remembered (ring).
		static constexpr int MAX_IMPACTS_DRAWN = 96;		// Newest landings drawn a frame.
		static constexpr float FLASH_FRAMES = 9.0f, FLASH_CELLS = 3.2f, FLASH_A = 0.95f;
		static constexpr float FLASH_LIGHT_REACH = 8.0f, FLASH_LIGHT = 1.0f;
		static constexpr float RING_FRAMES = 30.0f, RING_CELLS = 5.5f, RING_A = 0.6f, RING2_DELAY = 4.0f;
		static constexpr int DUST = 6;						// Dust puffs thrown out by a landing.
		static constexpr float DUST_FRAMES = 56.0f, DUST_LEPTONS = 900.0f, DUST_RISE = 260.0f, DUST_A = 0.5f;
		static constexpr float AFTERGLOW_FRAMES = 110.0f, AFTERGLOW_CELLS = 1.7f, AFTERGLOW_A = 0.55f;
		static constexpr float AFTERGLOW_LIGHT = 0.32f, AFTERGLOW_LIGHT_REACH = 3.0f, AFTERGLOW_LIGHT_FRAMES = 90.0f;
		static constexpr int MAX_AFTERGLOW_LIGHTS = 40;
		static constexpr float SCORCH_FRAMES = 400.0f, SCORCH_FADE_FROM = 150.0f, SCORCH_CELLS = 1.8f, SCORCH_A = 0.6f;
		static constexpr float CRATER_WINDOW = 12.0f;		// A meteor that vanishes with this many frames of fall left still counts as landed (it struck a structure).
	}
	// Explosions (animation-driven; docs/gpu_combat_effects.md section 20). Scale K = the animation's pixel size
	// x the event's multiplier / 100: an EXPLOLRG fireball (77 px) is 0.77, a kill doubles up on that.
	namespace Blast {
		static constexpr int EVENTS = 256;					// Fireballs remembered (ring).
		static constexpr int MARKS = 128;					// Kills and own blasts remembered for matching to a fireball.
		static constexpr int DEBRIS_EVENTS = 96;			// Debris throws remembered.
		static constexpr int MAX_DRAWN = 192;				// Fireballs drawn a frame.
		static constexpr int MAX_RINGS = 40;				// Shock fronts a frame.
		static constexpr int MAX_LIGHTS = 48;				// Extra flash lights a frame.
		static constexpr int MAX_DEBRIS = 24;				// Debris throws drawn a frame.
		static constexpr int MAX_WARM = 96;					// Fireballs that warm nearby smoke.
		static constexpr float MIN_PX = 36.0f;				// Animations narrower than this (bullet hits, small arms) get nothing.
		static constexpr float PX_PER_K = 100.0f;
		static constexpr float K_GLOW = 0.36f;				// Glow round the fireball and the sprite lift.
		static constexpr float K_LIGHT = 0.55f;				// Extra flash light.
		static constexpr float K_SHOCK = 0.60f;				// Shock ring, dust ring and heat shimmer.
		static constexpr float K_BIG = 0.74f;				// Glow on the ground; debris from an own blast.
		static constexpr float MULT_KILL_VEHICLE = 1.25f;
		static constexpr float MULT_KILL_BUILDING = 1.35f;	// Plus MULT_BUILDING_CELL per footprint cell beyond the first, to MULT_BUILDING_MAX.
		static constexpr float MULT_BUILDING_CELL = 0.08f;
		static constexpr float MULT_BUILDING_MAX = 1.7f;
		static constexpr float MULT_OWN = 1.25f;			// A blast of its own: a crash, a scripted explosion, a collateral explosion.
		static constexpr float MULT_DEMO = 1.40f;			// C4 warhead blasts (demolition charges, forced destruction).
		static constexpr float MULT_STORM = 1.20f;			// Ion storm strikes.
		static constexpr int MATCH_FRAMES = 4;				// A mark this close in time and ...
		static constexpr float MATCH_LEPTONS = 384.0f;		// ... space (plus the object's own size) belongs to a fireball.
		static constexpr int METEOR_FRAMES = 6;				// A fireball this close to a meteor landing is the meteor's (it has its own effect).
		static constexpr float METEOR_LEPTONS = 512.0f;
		static constexpr float NEAR_FRAMES = 8.0f;			// One shock ring, ground glow, light and debris throw per place and moment:
		static constexpr float NEAR_LEPTONS = 560.0f;		// a building's several fireballs share them.
		static constexpr float MIN_LIFE = 8.0f, MAX_LIFE = 60.0f;	// Fireball life, game frames (stages x rate).
		// Fireball glow (ungraded, over the art): hot core, wide warm halo, cooling with the heat curve.
		static constexpr float HEAT_RISE = 0.10f;			// Share of the life to reach full heat ...
		static constexpr float HEAT_COOL_FROM = 0.30f;		// ... held to here, then falling to nothing.
		static constexpr float HALO_RX = 1.9f, HALO_RY = 1.5f;	// Halo radii in fireball radii (half the art's width).
		static constexpr float HALO_A = 0.50f;
		static constexpr float CORE_RX = 0.9f, CORE_RY = 0.75f;
		static constexpr float CORE_A = 0.55f;
		static constexpr float DEPTH_BIAS = 10.0f;
		static constexpr float SPRITE_STRENGTH_MIN = 0.35f;	// Sprite lift strength = this + (1 - this) x min(K, 1).
		// Shock front: a standing wall of dust that bends the air, expanding and thinning.
		static constexpr float RING_BASE_PX = 24.0f, RING_PX_PER_PX = 1.25f;	// Radius = base + this x the event's width.
		static constexpr float RING_MAX_PX = 220.0f;
		static constexpr float RING_FRAMES_BASE = 12.0f, RING_FRAMES_PER_K = 12.0f;
		static constexpr float BEND_PX_BASE = 2.0f, BEND_PX_PER_K = 2.2f, BEND_PX_MAX = 4.0f;
		// The ring as a standing front (Draw_Fire_Ring): pieces round the blast, each on the ground under its own point.
		// Strength: the owner's pick of 2026-12-12 ("200" on the round 1 sheet), so [Debug] ShockFront=100 is that look.
		static constexpr int FRONT_PIECES = 48;
		static constexpr float FRONT_PX_BASE = 18.0f, FRONT_PX_PER_K = 28.0f;	// Height of the wall's near side, px.
		static constexpr float FRONT_FAR = 0.55f;			// Far side's height as a share of the near side's.
		static constexpr float FRONT_A = 1.60f;				// Dust wall strength (the shape's alpha is capped at 1).
		static constexpr float FRONT_BEND_PX_BASE = 4.0f, FRONT_BEND_PX_PER_K = 4.4f, FRONT_BEND_PX_MAX = 8.0f;	// Bend of the air in the front.
		static constexpr int KICK_PUFFS = 10;				// Dust kicked up where the front has passed.
		static constexpr float KICK_A = 0.68f, KICK_PX = 7.0f, KICK_PX_PER_K = 5.0f, KICK_RISE_PX = 14.0f;
		static constexpr int MAX_TOUCHES = 24;				// Objects a frame that the front stirs dust at the foot of.
		static constexpr float TOUCH_A = 0.72f, TOUCH_PX = 9.0f;
		static constexpr float PAVED_DUST = 0.35f;			// Dust share over roads and rock; water raises none.
		// Ion storm strikes keep the 26.12.13 flat ring (Draw_Storm_Ring): dust ring and bending ring.
		static constexpr float STORM_DUST_A = 0.24f;
		static constexpr float STORM_DUST_BAND = 0.07f;		// Half width of the dust ring (radii).
		static constexpr float STORM_BEND_HALF_PX_BASE = 10.0f, STORM_BEND_HALF_PX_PER_K = 14.0f;
		// Ground glow under big blasts (no stain: the sim's own scorch marks stay the only ones).
		static constexpr float GROUND_FRAMES = 42.0f;
		static constexpr float GROUND_A = 0.34f;
		static constexpr float GROUND_RX = 1.6f;			// Fireball radii.
		// Extra flash light (only where no explosion light is already there).
		static constexpr float LIGHT_BASE = 0.30f, LIGHT_PER_K = 0.22f;
		static constexpr float LIGHT_REACH_BASE = 2.0f, LIGHT_REACH_PER_K = 2.5f;	// Cells.
		static constexpr float LIGHT_FRAMES_BASE = 7.0f, LIGHT_FRAMES_PER_K = 6.0f;
		static constexpr float LIGHT_LIFT = 80.0f;			// Leptons above the point.
		static constexpr float SHIMMER_PX = 1.5f;			// Heat shimmer over a fireball for its life, x K.
		// Smoke near a live fireball takes a warm underside.
		static constexpr float WARM_REACH = 2.0f;			// Fireball radii (in leptons from the pixel radius).
		static constexpr float WARM_MAX = 0.9f;
		// Debris: glowing chunks on arcs (leptons and game frames).
		static constexpr float DEBRIS_LIFE = 26.0f;
		static constexpr float DEBRIS_TAIL = 2.2f;
		static constexpr float DEBRIS_HALF_PX = 0.9f;
		static constexpr float DEBRIS_A = 0.9f;
		static constexpr float DEBRIS_SPEED = 9.0f, DEBRIS_UP = 26.0f;
		static constexpr int DEBRIS_VEHICLE = 7;
		static constexpr int DEBRIS_BUILDING = 8, DEBRIS_PER_CELL = 2, DEBRIS_MAX = 18;
		static constexpr int DEBRIS_OWN = 6;
		// Reduce flashes (Accessibility): the share of brightness the explosion and meteor flashes keep.
		static constexpr float REDUCED_FLASH = 0.5f;
	}
	// Ground fires (FIRE1-4, BURN-S/M/L, the flaming infantry): sprite lift, glow, one merged light per cluster, shimmer, smoke wisp.
	namespace Fire {
		static constexpr int MAX_FIRES = 384;				// Fires drawn (glow) a frame.
		static constexpr int MAX_LIGHTS = 32;				// Merged lights a frame.
		static constexpr int MAX_SHIMMERS = 16;
		static constexpr int MAX_WISPS = 24;					// Fire clusters that send up smoke.
		static constexpr int MAX_BURNING = 192;				// Burning vehicles and structures remembered (their own light is not doubled).
		static constexpr float SPRITE_MIN = 0.45f;			// Sprite lift strength = this + (1 - this) x size.
		static constexpr float HALO_PX = 14.0f, HALO_PX_PER_SIZE = 34.0f;
		static constexpr float HALO_A = 0.18f, CORE_A = 0.26f;	// x (0.5 + 0.5 size) x flicker.
		static constexpr float CORE_SHARE = 0.42f;			// Core radius in halo radii.
		static constexpr float GLOW_LIFT = 20.0f;			// Leptons.
		static constexpr float FLICKER = 0.40f;				// Peak to peak, follows the animation's stage.
		static constexpr float CELL_MERGE = 2.0f;			// Fires within one grid square of this many cells share a light.
		static constexpr float STACK_GAIN = 1.3f;			// Summed fire sizes over a glow above which the fires share it out.
		static constexpr float LEPTONS_PER_HALO_PX = 7.5f;	// Halo radius in pixels to the ground distance its glow covers.
		static constexpr float LIGHT_BASE = 0.10f, LIGHT_PER_HEAT = 0.07f, HEAT_CAP = 2.0f;
		static constexpr float LIGHT_REACH_BASE = 1.6f, LIGHT_REACH_PER_HEAT = 0.5f;	// Cells.
		static constexpr float LIGHT_LIFT = 60.0f;
		static constexpr float OWN_LIGHT_CELLS_BUILDING = 3.0f, OWN_LIGHT_CELLS_UNIT = 1.5f;	// A burning object's spill light is already there.
		static constexpr float SHIMMER_HEAT = 1.2f;			// Cluster heat that earns heat shimmer.
		static constexpr float SHIMMER_PX = 1.1f;
		static constexpr float WISP_HEAT = 0.7f;
		static constexpr float WISP_CYCLE_S = 2.6f, WISP_RISE = 170.0f, WISP_A = 0.20f;
		// Ground light under each flame: a flattened warm patch, shared out like the glow.
		static constexpr float POOL_RX_PER_HALO = 1.15f, POOL_A = 0.14f;
	}
	/*
	 * Shader flames (FX2): every fire animation (Fire above) and every burning-fuel particle of a fire warhead is drawn as
	 * fs_cfx.sc kind 20 in place of its sprite, sized each frame from the bounds of the sprite frame it replaces (so a fire
	 * grows, flickers and dies on the art's own timing) and smoothed between frames. The flaming infantry keep their sprite
	 * (it is the soldier) with a flame over it.
	 */
	namespace Flame {
		static constexpr float WIDEN = 1.15f;				// Quad half width over the frame's half width (room to sway).
		static constexpr float HEIGHTEN = 1.25f;			// Quad height over the frame's height (tongues break up near the top).
		static constexpr float GUY_SHARE = 0.75f;			// Flaming infantry: the flame's share of the soldier's frame.
		static constexpr float SMOOTH_S = 0.10f;			// Time constant of the size following the frame bounds.
		static constexpr float FORGET_S = 2.0f;				// A track not drawn for this long is dropped.
		static constexpr float A = 0.95f;
		static constexpr float DEPTH_BIAS = 6.0f;
		static constexpr int MAX_FLAMES = 640;				// Fire animations drawn as flames a frame; past it the sprite is drawn.
		static constexpr int MAX_BALLS = 1600;				// Burning-fuel particles a frame.
		static constexpr float BALL_SHARE = 0.55f;			// Ball radius over the particle frame's larger half size.
		// The Devil's Tongue (SUBTANK) draws its one stream as two flames, one from each side nozzle of the model (leptons, unit frame).
		// SUBTANK.VXL: a tube runs along the top of each side (columns 0..1 and 26..27 of 28) and ends beside the digging drum at the front
		// (row 44 of 47, layer 9 of 13). A model unit is 7.6 leptons as drawn (the 46.2 unit body measures 352 leptons on screen).
		static constexpr char const * NOZZLE_TYPE = "SUBTANK";
		static constexpr float NOZZLE_FORWARD = 161.0f, NOZZLE_SIDE = 97.0f, NOZZLE_UP = 70.0f;
		static constexpr float NOZZLE_EASE = 0.45f;			// Share of a particle's life over which it leaves its nozzle for the stream.
		static constexpr float NOZZLE_SHARE = 0.70f;		// Each of the two flames' strength over one flame's, so the stream is not twice as bright.
		static constexpr int MAX_SMOKE = 192;				// Flames that send up a wisp of smoke a frame.
		static constexpr float SMOKE_CYCLE_S = 2.2f, SMOKE_A = 0.16f, SMOKE_RISE_PX = 26.0f;
		// A burning tree (treeburn.h): char, preheat, fissures and embers on its sprite; silhouette-advected flames in an expanded non-depth pass; embers, heat shimmer and smoke above.
		static constexpr int TREE_EMBERS = 8;				// Embers drifting off one tree at full fire (motion: treeburn.h Ember_At).
		static constexpr float TREE_EMBER_LIFE_S = 3.4f;		// An ember's life, seconds ...
		static constexpr float TREE_EMBER_PX = 3.2f;			// ... its glow's radius, view pixels ...
		static constexpr float TREE_EMBER_A = 0.80f;			// ... and strength ...
		static constexpr float TREE_EMBER_HALO = 2.6f, TREE_EMBER_HALO_A = 0.30f;	// ... and its glow's halo: radius over its own, strength.
		static constexpr float TREE_EMBER_BREATH = 0.45f, TREE_EMBER_BREATH_RATE = 0.45f;	// Slow, deep breathing of its glow (fs_cfx.sc mote p0 / p1).
		static constexpr float TREE_SMOKE_SHARE = 0.36f;		// Smoke puff half size over the crown's width.
		static constexpr float TREE_DEPTH_MARGIN = 3.0f;		// A tree's ember or smoke sorts this far in front of its own tree at its own row (the tree's depth is rounded to 3).
		static constexpr int MAX_TREE_FLAMES = 16384;			// Tree ember quads a frame (counted apart from MAX_FLAMES; a forest fire of 1000 trees).
		static constexpr float RAIN_SHRINK = 0.30f;			// Share of a flame's size and strength falling rain takes away (the look; raindouse.h is the rule).
	}
	// The Firestorm generator (R10): energy crawling up its two coils and glowing at their tips, and a soft glow over it
	// that grows while its house's Firestorm wall is up. Offsets are from the centre of its active animation's canvas
	// (GAFIRE_C / GTFIRE_C, 144 x 120), measured on the art.
	namespace Generator {
		static constexpr float TIP_L_X = -21.0f, TIP_L_Y = -2.0f;
		static constexpr float TIP_R_X = -7.0f, TIP_R_Y = -9.0f;
		static constexpr float COIL_DX = 0.48f, COIL_DY = 0.88f;	// Down each coil from its tip (screen, unit).
		static constexpr float COIL_PX = 17.0f;
		static constexpr float R = 0.45f, G = 1.0f, B = 0.72f;		// The art's green tip lights.
		static constexpr float COIL_A_IDLE = 0.22f, COIL_A_ACTIVE = 0.55f;
		static constexpr float TIP_PX_IDLE = 4.0f, TIP_PX_ACTIVE = 7.0f;
		static constexpr float TIP_A_IDLE = 0.35f, TIP_A_ACTIVE = 0.70f;
		static constexpr float HALO_X = -14.0f, HALO_Y = -4.0f, HALO_PX = 34.0f, HALO_A_ACTIVE = 0.20f;
		static constexpr float LIGHT_REACH = 2.2f, LIGHT_ACTIVE = 0.30f;	// Cells; a light only while the wall is up.
		static constexpr float RAMP_S = 1.2f;				// The glow follows the wall going up or down over about this long.
	}
	namespace Heat {
		static constexpr int MAX_SHIMMERS = 256;				// Heat distortions a frame.
		static constexpr float FIRE_PX = 2.0f;				// Displacement at the centre (pixels, capped at 3 in gpupost).
		static constexpr float FIRE_RX = 14.0f, FIRE_RY = 20.0f;	// Over a fire particle, centred this high:
		static constexpr float FIRE_LIFT_PX = 18.0f;
		static constexpr float BURN_PX = 1.5f;				// Over a burning (red health) vehicle or structure.
		static constexpr float BURN_RX = 18.0f, BURN_RY = 22.0f, BURN_LIFT_PX = 30.0f;
		static constexpr float ENGINE_PX = 0.85f;			// Behind aircraft exhausts and Orca jets.
		static constexpr float ENGINE_R_PX = 9.0f;
		static constexpr float BLAST_PX = 1.4f;				// Above a fresh explosion (its light's life).
		static constexpr float BLAST_RX = 22.0f, BLAST_RY = 26.0f, BLAST_LIFT_PX = 22.0f;
		static constexpr float RISE = 9.0f;					// Radians per second.
		static constexpr float SAFE_LEPTONS = 160.0f;		// Every point this far round the source must be seen (no bending across the shroud edge).
		/*
		 * Ambient haze (docs/gpu_lighting.md section 20), with a budget of its own so it never takes
		 * the combat shimmers' share. Tiberium fields: one wavering patch per 2 x 2 cells of crystal.
		 * Midday heat over sand: a grid of patches across the view, stronger toward its bottom.
		 */
		static constexpr int MAX_HAZES = 640;				// Ambient haze patches a frame.
		static constexpr float HAZE_RISE = 1.5f;			// Radians per second: a slow, lazy waver.
		static constexpr float TIB_HAZE_PX = 0.8f;			// Over a young field ...
		static constexpr float TIB_HAZE_RICH_PX = 1.2f;		// ... and a fully grown one.
		static constexpr float TIB_HAZE_RX = 1.2f * 33.94f, TIB_HAZE_RY = 0.6f * 33.94f;	// 1.2 cells across, on the 2:1 ground.
		static constexpr float HEAT_GRID_PX = 96.0f;		// Spacing of the heat patches over the view.
		static constexpr float HEAT_RX = 72.0f, HEAT_RY = 40.0f;
		static constexpr float HEAT_TOP_PX = 0.8f;			// Waver at full heat at the top of the view ...
		static constexpr float HEAT_BOTTOM_PX = 1.3f;		// ... and at its bottom.
	}
	// Vein tendrils on a unit the veins are hurting (veingrip.h holds the timings and the release stretch). Pixels at the
	// tactical view's scale (a cell is 48 x 24).
	namespace VeinTendril {
		static constexpr bool DEFAULT_ON = true;			// Default of the rules key [AudioVisual] VeinTendrils=.
		static constexpr int MAX_UNITS = 64;				// Units held at once; more get none.
		static constexpr float HOT_S = 0.35f;				// A cell hurts its occupant this long after its vein attack was last drawn ...
		static constexpr float HOT_REACH_LEPTONS = 300.0f;	// ... and a unit whose centre is this near the cell's centre counts as in it.
		static constexpr float HULL_W_PER_SIZE = 0.5f;		// Hull half width (px) per voxel of the model's largest size ...
		static constexpr float HULL_W_MIN_PX = 10.0f, HULL_W_MAX_PX = 30.0f;
		static constexpr float HULL_H_PER_SIZE = 0.6f;		// ... and hull height.
		static constexpr float HULL_H_MIN_PX = 12.0f, HULL_H_MAX_PX = 34.0f;
		static constexpr float LEPTONS_PER_PX = 256.0f / 33.94f;	// Ground leptons per screen pixel (a cell's ground radius is 33.94 px).
		static constexpr float ROOT_CLEAR_PX = 12.0f;		// Roots stand at least this far outside the hull's half width (infantry: half).
		static constexpr float ROOT_MAX_LEPTONS = 220.0f;	// ... but never farther out than this (inside the shortest reach, veingrip.h).
		static constexpr float GRAB_SHARE = 0.33f;			// Tips latch from the ground line up to this share of the hull height.
		static constexpr float GRAB_SPREAD = 0.6f;			// Radians a tip may latch either side of the point facing its root.
		static constexpr float INF_HALF_W_PX = 3.5f;		// Infantry: ankle half width ...
		static constexpr float INF_GRAB_PX = 4.0f;			// ... and grip height.
		// Look (round 2, "sinew root bundle"): each tendril is a braid of thin sinew cords (veingrip.h CORDS, Plan_Cords) round
		// a shared path, tight at the root and fraying toward the tip, each cord ending in its own grip point on the hull.
		static constexpr float ROOT_W_PX = 3.0f;			// Half width of the whole braid at the root ...
		static constexpr float TIP_W_PX = 0.9f;				// ... and at the tip.
		static constexpr float INF_ROOT_W_PX = 1.7f;		// Infantry: at the root (the tip as above).
		static constexpr float CORD_ROOT_W_PX = 1.35f;		// Half width of one cord at the root ...
		static constexpr float CORD_TIP_W_PX = 0.6f;		// ... and at its grip point (both scaled down for infantry as the root width).
		static constexpr float STRAIN_THIN = 0.30f;			// The cords of a taut tendril are this much thinner.
		static constexpr float FRAY_SPREAD = 0.30f;			// Radians round the hull between the grip points of neighbouring cords ...
		static constexpr float FRAY_LIFT_VAR = 0.35f;		// ... whose heights differ by up to this share of the tendril's lift.
		static constexpr float ARC = 0.30f;					// A slack tendril bows up by this share of its length ...
		static constexpr float LUNGE_ARC = 0.45f;			// ... and a lunging one by this.
		static constexpr float LEAN = 0.30f;				// It leaves the root along the vein branch for this share of its length.
		static constexpr float SWAY_PX = 1.6f;				// Sway of a held tendril (slack) ...
		static constexpr float SWAY_HZ = 1.1f;
		static constexpr float WRITHE_PX = 2.5f;			// ... and of its middle.
		static constexpr float SHAKE_PX = 0.7f;				// Strain tremble at the tip near tearing ...
		static constexpr float SHAKE_HZ = 15.0f;
		static constexpr float DEPTH_MARGIN = 3.0f;			// Depth units in front of the ground's key at a tip on the far half of the hull ...
		static constexpr float VEIN_DEPTH_MARGIN = 18.0f;	// ... and everywhere else: in front of the vein sprites (cell.cpp draws them 14 or more nearer than the ground).
		static constexpr float R = 0.36f, G = 0.16f, B = 0.11f;	// Sinew: a dark red-brown muscle cord ...
		static constexpr float CORD_TONE = 0.12f;			// ... each cord up to this much lighter or darker, a little redder or browner.
		// Pale tendon fibres winding along each cord; the shader (fs_cfx.sc kind 31) holds these numbers too. A taut cord pales
		// toward them.
		static constexpr float TENDON_R = 0.80f, TENDON_G = 0.71f, TENDON_B = 0.58f;
		static constexpr float BRAID_SHADE = 0.30f;			// A cord on the far side of the braid is this much darker.
		static constexpr float SHADOW_PX = 2.6f;			// Contact shadow where a cord's grip point presses the hull.
		static constexpr float SHADOW_A = 0.50f;
		static constexpr float PUFF_PX = 7.0f;				// Green puff where a tendril tears loose.
		static constexpr float PUFF_A = 0.55f;
	}
}

class UnitClass;

namespace ShaderFX {
	// 0..1 hash of two integers (render-side variation; never the simulation's generator).
	float Hash(unsigned a, unsigned b = 0);

	// Called once per rendered frame before the light lists are closed (tactical.cpp, before
	// GpuLight_End_Frame): FLASH lights for the effects below.
	void Add_Lights(void);
	// Render-side discharge level of a Tiberium Floater (unit ID): 1 as it fires, falling to 0 within a few frames.
	float Floater_Discharge(int unit_id);
	// Render-side attack flare of a Tiberian Fiend (infantry ID): 1 as it fires a shard, falling to 0.
	float Fiend_Flare(int infantry_id);
	// Called once per rendered frame from CombatFX::Render: records this frame's shapes.
	void Render(void);

	// LaserDrawClass::Draw_It: the beam is drawn here (true) instead of its old lines.
	bool Laser(LaserDrawClass const & laser);
	// EBoltDrawClass::Draw_It: the electric bolt is drawn here (true) instead of CPU lines.
	bool Electric_Bolt(EBoltDrawClass const & bolt);
	// Something falls into the water at this place: a crown of water round a column. u: 0..1 of its life; scale 1: a tank shell's.
	void Water_Splash(unsigned id, Coord const & at, float scale, float u, float now);
	// The light white water has now, 1 by day (GPU_CFX_SPLASH takes it as P[1]).
	float Water_Light(void);
	// WaveClass laser waves (the red gain round a laser) are replaced by the beam glow.
	bool Replaces_Laser_Waves(void);
	// Does a signal, gate or crossing mast stand at this grade crossing? Without one it neither flashes nor rings.
	bool Rail_Crossing_Has_Guard(Cell const & cell);
	// ParticleClass::Draw_It, GPU world view: a railgun coil particle drawn as a soft glow (true)
	// instead of one pixel. rgb 0..255 as the CPU computed it (fade included).
	bool Rail_Particle(ParticleClass const & particle, int red, int green, int blue);
	// ParticleClass::Draw_It, GPU world view: a spark particle drawn as a velocity-stretched hot
	// tracer streak and glow (true) instead of a 1-px pixel plot. Optional rgb 0..255 (-1 to derive).
	bool Spark_Particle(ParticleClass const & particle, int red = -1, int green = -1, int blue = -1);

	// TechnoClass::Fire_At, after the shot: remembers it for the muzzle flash, tracers and barrel
	// smoke (render-only; nothing when the GPU world view is off or the firer is not seen).
	// True when the weapon's class is drawn here (the caller then skips the old muzzle puffs).
	// flash_drawn: set true when the shot's muzzle flash is a shader flash (or not to be seen at all),
	// so the weapon's flat firing anim can be left out on GPU frames (Replaces_Muzzle_Anim).
	bool Weapon_Fired(TechnoClass const & firer, WeaponTypeClass const & weapon, Coord const & muzzle, Coord const & target, bool * flash_drawn = nullptr);
	// The muzzle flash Weapon_Fired has for such a shot: none, a rifle's, or a bigger one.
	enum class MuzzleFlash { NONE, RIFLE, BIG };
	MuzzleFlash Muzzle_Flash(TechnoClass const & firer, WeaponTypeClass const & weapon);
	// AnimClass::Draw_It: a firing flash marked by Fire_At (AnimClass::Is_Gpu_Muzzle) is left out (true) on GPU frames.
	bool Replaces_Muzzle_Anim(AnimClass const & anim);
	// AnimClass::Draw_It: a Hover MLRS rocket trailer marked by BulletClass::AI (AnimClass::Is_Gpu_Trailer) is left out (true) on GPU frames.
	bool Replaces_Trailer_Anim(AnimClass const & anim);
	// Forgets every remembered event (new scenario, load).
	void Clear(void);
	// The bullet's glow is drawn here (plasma bolts, EMP balls, Hover MLRS rockets, 155mm/Jugg90mm shells): combatfx.cpp leaves its own tracer glow out.
	bool Draws_Bullet(BulletClass const * bullet);
	// BulletClass::AI: true when GPU trails replace this projectile's discrete smoke trailers.
	bool Tracks_Bullet_Trailer(BulletClass const & bullet);
	// BulletClass::Draw_It: true when the GPU shader replaces the projectile's 2D sprite and shadow.
	bool Replaces_Bullet_Sprite(BulletClass const & bullet);

	// Pure projectile shader classification (0 = none, 1 = Artillery 155mm / Ballistic, 2 = Juggernaut Jugg90mm / Ballistic2).
	// Evaluates projectile name, weapon name, and firer identity (covering both RTTI_UNIT and deployed RTTI_BUILDING).
	inline bool Shell_Name_Equals(char const * a, char const * b)
	{
		if (a == nullptr || b == nullptr) {
			return false;
		}
		while (*a != '\0' && *b != '\0') {
			char ca = *a++;
			char cb = *b++;
			if (ca >= 'A' && ca <= 'Z') ca = static_cast<char>(ca - 'A' + 'a');
			if (cb >= 'A' && cb <= 'Z') cb = static_cast<char>(cb - 'A' + 'a');
			if (ca != cb) {
				return false;
			}
		}
		return *a == *b;
	}

	inline int Classify_Shell(
		char const * bullet_name,
		bool invisible,
		bool arcing,
		bool is_unit,
		bool is_building,
		char const * firer_ini,
		bool is_artillery_building,
		bool is_juggernaut_building,
		bool deploys_artillery,
		bool deploys_juggernaut,
		char const * weapon_ini)
	{
		if (invisible) {
			return 0;
		}
		if (Shell_Name_Equals(bullet_name, "Ballistic")) {
			return 1;
		}
		if (Shell_Name_Equals(bullet_name, "Ballistic2")) {
			return 2;
		}
		if (!arcing) {
			return 0;
		}
		if (Shell_Name_Equals(weapon_ini, "155mm")) {
			return 1;
		}
		if (Shell_Name_Equals(weapon_ini, "Jugg90mm")) {
			return 2;
		}
		if (is_building) {
			if (is_artillery_building || Shell_Name_Equals(firer_ini, "GAARTY")) {
				return 1;
			}
			if (is_juggernaut_building || Shell_Name_Equals(firer_ini, "DJUGG")) {
				return 2;
			}
		}
		if (is_unit) {
			if (deploys_artillery || Shell_Name_Equals(firer_ini, "ART2")) {
				return 1;
			}
			if (deploys_juggernaut || Shell_Name_Equals(firer_ini, "JUGG")) {
				return 2;
			}
		}
		return 0;
	}

	// Surface particle/track/wake emitters must stay quiet while a unit is underground or buried below terrain.
	inline bool Is_Underground_Or_Buried(bool underground_layer, int height_agl)
	{
		return underground_layer || height_agl < 0;
	}

	/*
	 * Group C. Explosion_Damage (combat.cpp) around each Take_Damage: Hit_Prepare captures what
	 * the player sees of the object before the damage (the object may be gone after it), then
	 * Object_Hit records the hit or the kill with the damage actually dealt. Render-only.
	 */
	struct HitInfo
	{
		bool Valid = false;
		int Rtti = 0;
		unsigned Id = 0;
		Coord Center;
		Coord Blast;
		float Radius = 0.0f;	// Leptons: the object's size round its centre.
		int Cells = 1;			// A structure's footprint in cells.
		bool Cyborg = false;	// Infantry that sparks instead of bleeding.
	};
	HitInfo Hit_Prepare(ObjectClass const & object, Coord const & blast);
	void Object_Hit(HitInfo const & hit, int damage, WarheadTypeClass const * warhead, bool destroyed);

	// Explosions. Combat_Lighting (combat.cpp), for a blast of its own (not a projectile's detonation): remembers it so the
	// fireball it makes is scaled by what it was (crash, demolition charge, storm strike). Write-only render state.
	void Blast_Note(Coord const & at, int damage, WarheadTypeClass const * warhead);
	// Blue Tiberium field chain reactions, crystal shard impacts, and Blue-Tiberium-loaded harvester detonations.
	void Blue_Tiberium_Blast_Note(Coord const & at, float scale = 1.0f, bool harvester = false);
	// BulletClass::Detonate: remembers a projectile's hit (anim: the explosion it makes) so the shock front of its fireball
	// is sized by the hit's damage and warhead spread (shockmath.h). Write-only render state.
	void Impact_Note(Coord const & at, int damage, WarheadTypeClass const * warhead, AnimTypeClass const * anim);
	// AnimClass::Draw_It: tags the records of an explosion fireball so its own colours burn brighter and cool toward smoke
	// (true: the caller clears the tag with SpriteFx_Clear). Nothing for other animations, small hits or a meteor's landing.
	bool Tag_Explosion_Anim(AnimClass const & anim);
	// AnimClass::Draw_It: tags the records of a ground fire, burning-object flame or flaming infantry (true: the caller clears the tag).
	bool Tag_Fire_Anim(AnimClass const & anim);
	// AnimClass::Draw_It: the electro death of infantry (laser fence and InfDeath=5 warheads): tags the body to glow in the
	// bolts' colour and fade as it burns out, and registers a small brief blue-white light there (its heat response comes
	// with the explosion lights). True: the caller clears the tag.
	bool Tag_Energy_Death_Anim(AnimClass const & anim);
	// AnimClass::Draw_It: draws a fire animation as a shader flame (Flame above); true when the sprite is then left out (every
	// fire but the flaming infantry). zadjust is the animation's own ZAdjust.
	bool Flame_Anim(AnimClass const & anim, int zadjust);
	// TerrainClass, after a tree catches fire: when, and from where (a burning neighbour; COORD_NONE: the blast that hit it, or
	// its foot), so its flames start there and spread over it (treeburn.h). Write-only render state, not saved.
	void Tree_Lit(ObjectClass const & tree, Coord const & from);
	// DamageFX::Begin_Terrain: the sprite look (fs_gpusprite.sc Burn_Tree, damage mode 7) of a tree that burns or has burnt:
	// the burn front, the fire's level and the char. False for any other tree.
	bool Tree_Burn_Look(TerrainClass const & tree, float (&params)[8]);
	// Bench only ([Benchmark] TreeBurnOff): a burning tree is drawn as the one flame it was before (for before/after pictures).
	void Bench_Tree_Burn(bool on);
	// Bench only ([Benchmark] JumpjetTrailOff): no jet or contrail on jumpjet infantry (for before/after pictures).
	void Bench_Jumpjet_Trails(bool on);
	// Bench only ([Benchmark] ContrailOff): aircraft leave no lingering contrail (for before/after pictures).
	void Bench_Contrails(bool on);
	// AircraftClass::Draw_It: how the body was drawn in this frame, for what comes out of it: its hull's matrix, the point the voxel or
	// the model stands about (window relative) and its depth, and the pixels it was raised over a tall structure (airclear.h).
	void Note_Aircraft(AircraftClass const & aircraft, Matrix3D const & hull, Point2D const & drawn, int zadjust, int lift, bool as_model);
	// Forgets every contrail: a new scenario or a loaded game.
	void Contrail_Clear(void);
	// Forgets underground burrow ridges, furrows, and sensor outlines: a new scenario or a loaded game.
	void Burrow_Clear(void);
	// Monotonic session counter incremented on scenario clear and save load (Contrail_Clear).
	unsigned Session_Serial(void);
	// combatfx.cpp: 0..1, how much a live fireball near this point lights the underside of smoke there.
	float Blast_Warmth(Coord const & at);

	// Group E. tactical.cpp's Tiberium scan, per mapped Tiberium cell in view: rising motes and the field's haze.
	// richness 0..1 (growth stage), species 0..2, hash the scan's own cell hash.
	void Tiberium_Cell(Coord const & cell_center, int species, float richness, unsigned hash);
	// The same scan, per glowing Tiberium plant in view (spritefx.h SpriteFxFlora, weight 0..256): its sparks.
	void Tiberium_Plant(Coord const & at, int species, int weight, unsigned hash);
	// ParticleClass::Draw_It (shape-drawn kinds): a gas or smoke particle drawn as a shader cloud
	// at its own position for its own life (true: the sprite is not drawn).
	bool Particle_Cloud(ParticleClass const & particle);
	// The two side nozzles of a Devil's Tongue in the world (false for any other unit), and the bench-only replacement of their place.
	bool Nozzle_Points(UnitClass const & unit, Coord (&out)[2]);
	void Bench_Nozzle(float forward, float side, float up);

	// aircraft.cpp Draw_Rotors: the Orca fan blur disc is replaced by the shader jet (true).
	bool Replaces_Orca_Fans(AircraftClass const & aircraft);
	// tunnel.cpp, beside each DIG animation: remembers a dive (kind 0: the first call starts the site, a second one says the
	// unit has started to sink) or surfacing (kind 1) of 'unit' at 'at' for the dirt effect, which follows the unit until it is
	// through. Write-only; visibility is decided at draw time.
	// Render-only: subterranean dig event. kind 0 = dive (nose-in / sink), 1 = surfacing breakout, 2 = pre-breach heave.
	void Dig_Event(Coord const & at, int kind, TechnoClass const * unit);
	// AnimClass::Draw_It: the DIG sprite is left out (true) on GPU frames because the dirt effect draws it.
	bool Replaces_Dig_Anim(void);
	// tactical.cpp Hidden_Ground_Mark: true when the moving broken-soil ridge and furrow draw instead of the flat ground ring.
	bool Draws_Underground_Trail(void);
	// AnimClass::Draw_It: a Wake sprite spawned beside a unit that has a shader wake (hull, hover or levitating craft over water)
	// or remaining WAKE1/WAKE2 ripple is left out (true) on GPU frames and drawn procedurally.
	bool Replaces_Wake_Anim(AnimClass const & anim);
	// The small splash of something that fell into water here, share 0 .. 1 of it over. For every picture while it lasts.
	void Water_Splash(unsigned id, Coord const & at, float share);
	// True when ShaderFX ion blasts replace IONBEAM / RING1 sprites.
	bool Replaces_Ion_Blast(void);
	// True when Firestorm wall GPU curtain suppresses Firestorm wall sprites.
	bool Replaces_Firestorm_Anim(AnimClass const & anim);
	// AnimClass::Draw_It: replaces remaining smoke/steam, water splash, Firestorm, Ion, EMP, shock ring,
	// drop-pod landing, Tiberium twinkle, blossom spore, and vein attack sprites cleanly with GPU shaders.
	bool Replaced_Anim(AnimClass const & anim, int zadjust = 0);
	// UnitClass::Draw_It: replaces HARVESTR.SHP crystal scoop overlay with GPU crystal dust/sparks/glints.
	bool Harvester_Scoop(UnitClass const & harvester, Coord const & scoop_coord, int zadjust, bool blue = false);
	// InfantryClass/UnitClass::Draw_It & DropPodLocomotionClass: records active descending pods and touchdown flashes.
	void Drop_Pod_Track(FootClass const & pod);
	void Drop_Pod_Land(Coord const & coord, bool heavy = false);
	// leapfx.cpp: a low ring of dust and bent air round a vehicle leaping off or coming down at 'at'. size as an
	// explosion's (1 = 100 px art), strength 0..1 of the wall's height, dust and bend.
	void Leap_Front(Coord const & at, float size, float strength);
	// hoverfx.cpp Draw_Ground_Effect, GPU world view: the air cushion drawn here (true) at view
	// pixel (vx, vy) with the caller's own water / moving / facing / strength.
	// radius_scale shrinks the patch (the amphibious wake draws it from Render, not from hover code).
	bool Hover_Cushion(float vx, float vy, bool water, bool moving, int dir8, unsigned seed, float strength, float radius_scale = 1.0f, UnitClass const * unit = nullptr);

	// Map crates: GPU-side appear beam, disappear mist, capture burst, and scenario reset cleanup.
	void Crate_Appear(Coord const & coord, Cell const & cell);
	void Crate_Disappear(Coord const & coord, Cell const & cell);
	void Crate_Capture(Coord const & coord, int crate_type, bool is_silver);
	void Crate_Clear(void);

	// Nuclear Detonation Demo ([Benchmark] NukeDemo in viewdiag.cpp; render-side visual stages only, not a superweapon).
	void Nuke_Detonation(Coord const & center, int radius_cells, int detonate_frame);
	void Nuke_Clear(void);

	// Liquid Tiberium Missile Blast Demo ([Benchmark] LiquidTibDemo in viewdiag.cpp; render-side visual stages only).
	void Liquid_Tiberium_Detonation(Coord const & center, int radius_cells, int detonate_frame);
	void Liquid_Tiberium_Clear(void);

	// Tactical loaded-Harvester and Tiberium-Silo storage rupture FX (borrowed lightly from Liquid Tiberium; render-only).
	void Tiberium_Storage_Rupture(Coord const & center, int total_amount, int blue_amount, int capacity, bool is_silo, bool is_refinery = false);
}
