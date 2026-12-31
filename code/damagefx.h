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
#include "damagelook.h"
#include "overlay.hh"
#include "shaderfx.h"

class AnimClass;
class BuildingTypeClass;
class CellClass;
class TerrainClass;
class ObjectClass;
class WarheadTypeClass;

/*
 * GPU world view damage effects (docs/gpu_combat_effects.md section 23): standing damage marks on
 * vehicles, aircraft and structures and light wounding on infantry (fs_gpusprite.sc Damage_Colour),
 * a scorch at the spot last struck, sparks at red health, blood stains under killed infantry,
 * welding sparks and light on a vehicle being repaired, shader puffs and pock marks for bullet hits
 * on the ground, scorch marks on struck bridges. Render-only: reads the simulation's objects and
 * events, never writes them, never draws a simulation random number (variation is a hash of ids,
 * positions and frames), nothing saved. Every entry point does nothing unless GpuCfx_Recording().
 * Strengths scale with the Developer page's "Damage, blood and repair" (DEVLOOK_DAMAGE); bullet hit
 * puffs and pock marks with "Tracers and impacts" (DEVLOOK_COMBAT).
 */
namespace DamageFxLook {
	// Standing damage (sprite pass): damage 0 at START_HEALTH of strength and above, 1 at FULL_HEALTH.
	static constexpr float START_HEALTH = 0.95f;
	static constexpr float FULL_HEALTH = 0.10f;
	static constexpr float CYBORG_SHARE = 0.6f;			// Cyborgs take the metal look, weaker.
	static constexpr float REPAIR_CLEAN = 0.35f;		// Share of the marks a vehicle under repair loses while the welding runs.
	// The scorch at the spot last struck, on the object itself.
	static constexpr float HIT_LIFE = 45.0f;			// Game frames (3 s); hot for the first quarter.
	static constexpr float HIT_PX = 3.0f;				// Radius, + HIT_PX_PER_TIER per damage tier (0..3) ...
	static constexpr float HIT_PX_PER_TIER = 1.5f;
	static constexpr float HIT_PX_BUILDING = 1.6f;		// ... times this on structures.
	static constexpr int TIER_DAMAGE[3] = { 25, 60, 150 };	// As shaderfx.h Impact::TIER_DAMAGE.
	// Sparks from vehicles and structures at red health (the simulation's own sparks stay).
	static constexpr int SPARK_PERIOD = 45;				// Game frames between bursts (+0 .. 60 by hash).
	static constexpr int SPARK_PERIOD_SPREAD = 60;
	static constexpr float SPARK_LIFE = 8.0f;			// Game frames.
	static constexpr int SPARK_COUNT = 3;
	static constexpr float SPARK_A = 0.85f;
	static constexpr int MAX_SPARKS = 960;				// Spark streaks a frame (bursts, welds, hits).
	// Repair welding (repair depot, repair weapons on a vehicle).
	static constexpr int WELD_HOLD = 30;				// A rise in strength this recent, with a depot or a repair hit, counts as repairing.
	static constexpr float WELD_RISE = 0.35f;			// Weld level change per game frame (up / down).
	static constexpr float WELD_FALL = 0.08f;
	static constexpr int WELD_SLOT = 6;					// Game frames the torch stays on one spot.
	static constexpr int WELD_SPARKS = 5;
	static constexpr float WELD_GLOW_PX = 4.0f;
	static constexpr float WELD_GLOW_A = 0.75f;
	static constexpr float WELD_LIGHT = 0.40f;			// FLASH light strength at full weld ...
	static constexpr float WELD_LIGHT_REACH = 360.0f;	// ... and reach (leptons, 1.4 cells).
	static constexpr float WELD_R = 0.62f, WELD_G = 0.80f, WELD_B = 1.0f;
	static constexpr int MAX_WELDS = 96;
	// Blood under killed infantry (beside shaderfx's short stain): a pool that spreads, a few drops thrown away from the blast.
	static constexpr int POOLS = 384;
	static constexpr float POOL_LIFE_S = 40.0f;
	static constexpr float POOL_FADE = 0.6f;			// Fades over the last share of its life.
	static constexpr float POOL_IN_FRAMES = 24.0f;
	static constexpr float POOL_PX = 8.0f;				// Half width (flattened 2:1).
	static constexpr float POOL_A = 0.50f;
	static constexpr int POOL_DROPS = 4;
	static constexpr float DROP_PX_MIN = 1.0f, DROP_PX_MAX = 1.9f;
	static constexpr float DROP_REACH_MIN = 5.0f, DROP_REACH_MAX = 13.0f;	// Pixels from the pool's centre.
	static constexpr float DROP_A = 0.60f;
	static constexpr float BLOOD_R = 0.24f, BLOOD_G = 0.02f, BLOOD_B = 0.02f;
	static constexpr float CRUSH_POOL_IN_FRAMES = 6.0f;
	static constexpr float CRUSH_POOL_PX = 13.5f;
	static constexpr float CRUSH_POOL_A = 0.76f;
	static constexpr float CRUSH_SMEAR_PX = 11.0f;
	static constexpr float CRUSH_SMEAR_FWD_PX = 7.5f;
	static constexpr float CRUSH_SMEAR_BACK_PX = 4.5f;
	static constexpr int CRUSH_POOL_DROPS = 10;
	static constexpr float CRUSH_DROP_PX_MIN = 1.3f, CRUSH_DROP_PX_MAX = 2.6f;
	static constexpr float CRUSH_DROP_REACH_MIN = 7.0f, CRUSH_DROP_REACH_MAX = 21.0f;
	static constexpr float CRUSH_DROP_A = 0.76f;
	static constexpr float CRUSH_BLOOD_R = 0.34f, CRUSH_BLOOD_G = 0.025f, CRUSH_BLOOD_B = 0.02f;
	// Bullet hits on the ground (PIFF and PIFFPIFF art replaced on GPU frames).
	static constexpr int POCKS = 640;
	static constexpr float POCK_LIFE_S = 1.8f;
	static constexpr float POCK_PX = 2.4f;
	static constexpr float POCK_A = 0.55f;
	static constexpr float PUFF_LIFE_S = 0.5f;
	static constexpr float PUFF_PX0 = 2.0f, PUFF_PX1 = 6.5f;
	static constexpr float PUFF_A = 0.40f;
	static constexpr float PUFF_RISE = 18.0f;			// Leptons over its life.
	static constexpr int MULTI_SHOTS = 3;				// PIFFPIFF: this many hits ...
	static constexpr int MULTI_SPREAD = 40;				// ... within this many leptons ...
	static constexpr int MULTI_STAGGER = 2;				// ... this many game frames apart.
	static constexpr int METAL_REACH = 96;				// A vehicle or structure this near keeps the sprite (a hit on metal).
	static constexpr int GROUND_LIFT = 48;				// Higher above the ground than this keeps the sprite.
	// Ricochets off metal (vehicles, structures, bridges): spark streaks, their life in game frames and the flash.
	static constexpr int RICOCHET_SPARKS = 4;
	static constexpr float RICOCHET_LIFE = 7.0f;
	static constexpr float RICOCHET_FLASH_PX = 3.8f;
	// A structure struck throws a few more, longer-lived sparks and a larger flash.
	static constexpr int RICOCHET_SPARKS_BUILDING = 7;
	static constexpr float RICOCHET_LIFE_BUILDING = 8.5f;
	static constexpr float RICOCHET_FLASH_PX_BUILDING = 4.8f;
	// Bridges struck.
	static constexpr int BRIDGE_HITS = 128;
	static constexpr float BRIDGE_LIFE_S = 3.0f;
	static constexpr float BRIDGE_PX = 4.0f, BRIDGE_PX_PER_TIER = 2.0f;
	static constexpr float BRIDGE_A = 0.50f;
}

namespace DamageFX {
	// tactical.cpp, round each building, vehicle, aircraft and infantryman it draws: tags the sprite records
	// with the object's damage look. True when tagged; End must follow.
	bool Begin(ObjectClass * object);
	void End(bool begun);
	// CellClass::Draw_Overlay, round each overlay it draws: tags the records of bridge decks, low bridges and walls with the
	// damage look of their own stage (docs/gpu_damage_look.md). True when tagged; End must follow.
	bool Begin_Cell(CellClass const & cell);
	// CellClass::Draw_Overlay_Shadow, round the shadow it draws: a bridge segment still building in shows its shadow with the deck.
	bool Begin_Cell_Shadow(CellClass const & cell);
	// map.cpp Repair_Bridge and Repair_Train_Bridge: the segments the repair restores appear one after another, starting
	// with the one nearest the repair hut's cell, once the repair ends. Render record only; nothing is saved or read by the simulation.
	void Bridge_Repair_Begin(Cell const & hut);
	void Bridge_Repair_End(void);
	// map.cpp, while a bridge repair runs: the deck of this cell has just been restored (high bridge deck or low bridge piece);
	// before is the cell's overlay until then. Only a missing deck or a low bridge's gap takes part in the sequence.
	void Bridge_Built(Cell const & cell, OverlayType before);
	// lowbridge3d.cpp: does the restored segment on this cell still wait for its turn? Begin_Cell hides the picture of one by itself.
	bool Bridge_Waiting(CellClass const & cell);
	// narrowhigh.cpp, when a span comes down: one deck cell of it lets go 'delay' game frames from now and drops to the
	// ground. One lane is steel and throws sparks and little dust, two or three (a stock bridge) are concrete, lumps and a lot of it;
	// an end piece tears off its pier.
	// CellClass::Draw_Span_Wreck: how far the wreck under a repaired deck cell is cleared away. 0 while the new deck piece is
	// still to come, then up to 1 as the wreck sinks; negative when nothing of it is left to draw.
	float Wreck_Clearing(Cell const & cell);
	void Span_Piece_Fell(Cell const & cell, int lanes, float delay, bool end);
	// narrowhigh.cpp, when a piece of a wooden low bridge breaks away: no drop, planks and dust, or a splash.
	void Low_Piece_Fell(Cell const & cell);
	// TerrainClass::Draw_It, round the body: trees, rocks and other terrain objects by their health.
	bool Begin_Terrain(TerrainClass const & terrain);
	// What a structure is made of, a DamageLook::Material: concrete or wood by its look, else metal.
	int Structure_Material(BuildingTypeClass const & type);
	// combat.cpp Explosion_Damage: a blast on a cell with a wall or a low bridge (a deck is Bridge_Hit's).
	void Cell_Hit(Coord const & at, int strength, WarheadTypeClass const * warhead);
	// combat.cpp Explosion_Damage, after Take_Damage: a hit (damage > 0), a repair (damage < 0) or a kill.
	// object is read only when it was not destroyed.
	void Object_Hit(ShaderFX::HitInfo const & hit, ObjectClass const * object, int damage, WarheadTypeClass const * warhead, bool destroyed);
	// unit.cpp Process_Infantry_Collisions / Overrun_Square: heavy crush blood pool and tread smear.
	void Object_Crushed(ShaderFX::HitInfo const & hit);
	// infantryphysicsfx.cpp: blood pool where a flung ragdoll touches down.
	void Corpse_Landed(Coord const & at, unsigned id, float vx, float vy);
	// combat.cpp Explosion_Damage: a detonation on a bridge deck.
	void Bridge_Hit(Coord const & at, int strength, WarheadTypeClass const * warhead);
	// combat.cpp Explosion_Damage: read-only notification for bridge & adjacent-span stress/scorch accumulation.
	void Explosion_Hit(Coord const & at, int strength, WarheadTypeClass const * warhead);
	// AnimClass::Draw_It: a small-arms hit on the ground is drawn here on GPU frames (true: skip the sprite).
	bool Replaces_Hit_Anim(AnimClass const & anim);
	// combatfx.cpp, once per rendered frame after ShaderFX::Render.
	void Render(void);
	// tactical.cpp, beside ShaderFX::Add_Lights: the welding lights.
	void Add_Lights(void);
}

// Orders the segments a bridge repair restores from the hut's cell (map.cpp).
struct DamageBridgeRepairScope
{
	explicit DamageBridgeRepairScope(Cell const & hut) { DamageFX::Bridge_Repair_Begin(hut); }
	~DamageBridgeRepairScope() { DamageFX::Bridge_Repair_End(); }
	DamageBridgeRepairScope(DamageBridgeRepairScope const &) = delete;
	DamageBridgeRepairScope & operator=(DamageBridgeRepairScope const &) = delete;
};

// Tags a cell overlay shadow's records for the scope life (cell.cpp Draw_Overlay_Shadow).
struct DamageShadowScope
{
	bool On;
	explicit DamageShadowScope(CellClass const & cell) : On(DamageFX::Begin_Cell_Shadow(cell)) {}
	~DamageShadowScope() { DamageFX::End(On); }
	DamageShadowScope(DamageShadowScope const &) = delete;
	DamageShadowScope & operator=(DamageShadowScope const &) = delete;
};

// Tags a cell overlay records for the scope life (cell.cpp Draw_Overlay).
struct DamageCellScope
{
	bool On;
	explicit DamageCellScope(CellClass const & cell) : On(DamageFX::Begin_Cell(cell)) {}
	~DamageCellScope() { DamageFX::End(On); }
	DamageCellScope(DamageCellScope const &) = delete;
	DamageCellScope & operator=(DamageCellScope const &) = delete;
};
