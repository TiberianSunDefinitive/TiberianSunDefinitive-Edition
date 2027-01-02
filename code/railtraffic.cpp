/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "railtraffic.h"

#include "_map.h"
#include "_rules.h"
#include "building.h"
#include "builtype.h"
#include "ccini.h"
#include "cell.h"
#include "cheats.h"
#include "cloak.hh"
#include "dbgprint.h"
#include "elevrail.h"
#include "gamemode.h"
#include "globals.h"
#include "groundrail.h"
#include "house.h"
#include "houstype.h"
#include "inline.h"
#include "ion.h"
#include "isotype.h"
#include "keepstate.h"
#include "map.h"
#include "mapgen.h"
#include "narrowhigh.h"
#include "overlay.h"
#include "overtype.h"
#include "random.h"
#include "rmgrails.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "scenario.h"
#include "session.h"
#include "taskforc.h"
#include "teamtype.h"
#include "techno.h"
#include "terrain.h"
#include "terrtype.h"
#include "tube.h"
#include "tunnelset.h"
#include "unit.h"
#include "unittype.h"
#include "urbandirector.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <vector>


namespace {

using namespace RailTraffic;

static_assert(TICKS_PER_SEC == TICKS_PER_SECOND);
static_assert(PATH_STEP_TUNNEL == static_cast<int>(FACING_COUNT));

// Configuration layers: Rules -> Theater -> Map override.
bool _RulesBrakeForHeavy = false;
int _TheaterBrakeForHeavy = -1;		// -1 = unset, 0 = no, 1 = yes
int _MapBrakeForHeavy = -1;			// -1 = unset, 0 = no, 1 = yes

// Simulation state (serialized and CRC-checked).
DirectorState _State;
Random2Class _Rng;

// Pre-allocated simulation scratch buffers (zero per-tick heap allocations).
std::vector<std::vector<std::uint8_t>> _BlockOccupancy;
std::vector<DiamondClaim> _DiamondClaims;
std::vector<bool> _BridgeIntactScratch;
std::vector<int> _ExitingSnapshotScratch;
std::vector<int> _ExitingAliveScratch;
std::vector<int> _StaticHazardNodesScratch;

// Presentation-only state (never affects simulation or CRC).
std::vector<Cell> _ActiveWarningCrossings;
void (*_EventSink)(EventKind, Coord const &) = nullptr;


void Emit_Event(EventKind kind, Coord const & where)
{
	if (_EventSink != nullptr) {
		_EventSink(kind, where);
	}
}


int Roll(int lo, int hi)
{
	if (hi <= lo) {
		return(lo);
	}
	return(_Rng(lo, hi));
}


bool Starts_With_CI(char const * str, char const * prefix)
{
	if (str == nullptr || prefix == nullptr) {
		return(false);
	}
	while (*prefix != '\0') {
		if (std::toupper(static_cast<unsigned char>(*str++)) != std::toupper(static_cast<unsigned char>(*prefix++))) {
			return(false);
		}
	}
	return(true);
}


bool Is_Tokyo_Theater(void)
{
	return(Scen != nullptr && Scen->Theater == THEATER_TOKYO);
}


bool Is_Eligible_Match(void)
{
	auto const & ovr = UrbanDirector::Scenario_Overrides();
	if (ovr.RailEnabled == UrbanDirectorMath::EnabledOverride::No || ovr.RailDensity == 0) {
		return(false);
	}
	if (ovr.RailEnabled == UrbanDirectorMath::EnabledOverride::Yes) {
		return(Rulesets::Is_Definitive() && !Session.IsWDT && !Debug_Map);
	}
	return(Rulesets::Is_Definitive()
		&& !Session.IsWDT
		&& Session.Type != GAME_NORMAL
		&& Session.Options.AmbientTrains
		&& !Debug_Map);
}


int Effective_Rail_Density(void)
{
	auto const & ovr = UrbanDirector::Scenario_Overrides();
	if (ovr.RailDensity >= 0) {
		return(ovr.RailDensity);
	}
	if (ovr.DensityPercent >= 0) {
		return(ovr.DensityPercent);
	}
	return(-1);
}


HouseClass * Neutral_House(void)
{
	HousesType const ht = HouseTypeClass::From_Name("Neutral");
	if (ht == HOUSE_NONE) {
		return(NULL);
	}
	return(House_From_HousesType(ht));
}


UnitTypeClass const * Unit_Type_For(CarKind kind, ConsistStyle style = ConsistStyle::Passenger)
{
	auto lookup = [](char const * name) -> UnitTypeClass const * {
		if (name[0] == 'T' && name[1] == 'K' && (Scen == nullptr || Scen->Theater != THEATER_TOKYO)) {
			return nullptr;
		}
		UnitType const ut = UnitTypeClass::From_Name(name);
		return((ut >= UNIT_FIRST && ut < UnitTypes.Count()) ? UnitTypes[ut] : NULL);
	};

	auto fallback_loco = [&]() {
		if (Scen != NULL && Scen->Theater == THEATER_TOKYO) {
			if (UnitTypeClass const * jp = lookup(Tokyo_Train_Type_Name(CarKind::Locomotive, style))) return jp;
			if (UnitTypeClass const * emu = lookup("JPEMU1")) return emu;
		}
		return lookup("LOCOMOTIVE");
	};
	auto fallback_coach = [&]() {
		if (Scen != NULL && Scen->Theater == THEATER_TOKYO) {
			if (UnitTypeClass const * jp = lookup(Tokyo_Train_Type_Name(CarKind::TrainCar, style))) return jp;
			if (UnitTypeClass const * coach = lookup("JPEMU2")) return coach;
		}
		UnitTypeClass const * coach = lookup("TRAINCAR");
		return(coach != NULL ? coach : lookup("CARGOCAR"));
	};
	auto fallback_cargo = [&]() {
		if (Scen != NULL && Scen->Theater == THEATER_TOKYO) {
			if (UnitTypeClass const * jp = lookup(Tokyo_Train_Type_Name(CarKind::CargoCar, style))) return jp;
			if (UnitTypeClass const * frt = lookup("JPFRTL")) return frt;
		}
		UnitTypeClass const * cargo = lookup("CARGOCAR");
		return(cargo != NULL ? cargo : lookup("TRAINCAR"));
	};

	// Tokyo JR twin-rail styles resolve strictly to gauge-pure JP* types (R-06: incl. JPFRTL/JPFRTC/JPFRTT/JPLOC1).
	if (Scen != NULL && Scen->Theater == THEATER_TOKYO && style < ConsistStyle::TokyoExpress) {
		if (UnitTypeClass const * jp = lookup(Tokyo_Train_Type_Name(kind, style))) {
			return(jp);
		}
	}

	switch (kind) {
		case CarKind::Locomotive:      return fallback_loco();
		case CarKind::CargoCar:        return fallback_cargo();
		case CarKind::TrainCar:        return fallback_coach();
		case CarKind::ExpressLoco:     if (auto * u = lookup("TKSHNK")) return u; return fallback_loco();
		case CarKind::CommuterLoco:    if (auto * u = lookup("TKCOMM")) return u; return fallback_loco();
		case CarKind::CommuterCoach:   if (auto * u = lookup("TKPASS")) return u; return fallback_coach();
		case CarKind::DoubleDeckCoach: if (auto * u = lookup("TKDOUB")) return u; return fallback_coach();
		case CarKind::ContainerCar:    if (auto * u = lookup("TKCONT")) return u; return fallback_cargo();
		case CarKind::TankerCar:       if (auto * u = lookup("TKTANK")) return u; return fallback_cargo();
		case CarKind::EscortCar:       if (auto * u = lookup("TKARMD")) return u; return fallback_cargo();
		case CarKind::MaintCar:        if (auto * u = lookup("TKMAINT")) return u; return fallback_loco();
	}
	return fallback_coach();
}


bool Has_Urban_Rolling_Stock(void)
{
	return(Scen != nullptr && Scen->Theater == THEATER_TOKYO && UnitTypeClass::From_Name("TKSHNK") != UNIT_NONE && UnitTypeClass::From_Name("TKPASS") != UNIT_NONE);
}


bool Has_Urban_Rolling_Stock(void);
bool Cell_In_Map_Array(Cell const & c);

bool Corridor_Has_Elevated_Rail(CorridorDef const & def)
{
	if (def.Gauge == RailNetwork::Gauge::Monorail) {
		return(true);
	}
	for (Point const & pt : def.Nodes) {
		Cell const c(pt.X, pt.Y);
		if (Cell_In_Map_Array(c) && ElevRail::Is_Elevated_Rail(Map[c].Overlay)) {
			return(true);
		}
	}
	return(false);
}


ConsistPlan Choose_Consist_For_Corridor(CorridorDef const & def)
{
	int const hour_min = IonStormClass::Sim_Hour_Minutes();
	if (Has_Urban_Rolling_Stock() && Corridor_Has_Elevated_Rail(def)) {
		int const style_idx = Diurnal_Urban_Style_Roll(hour_min, Roll(0, 9));
		return(Plan_Urban_Consist(style_idx, Roll(0, 3)));
	}
	if (Is_Tokyo_Theater()) {
		int const style_idx = Diurnal_TwinRail_Style_Roll(hour_min, Roll(0, 9));
		return(Plan_Consist(style_idx, Roll(0, 5), true));
	}
	return(Plan_Consist(Roll(0, 2), Roll(0, 5)));
}


bool Cell_In_Map_Array(Cell const & c)
{
	return(c.X >= 0 && c.Y >= 0 && c.X < (int)MapCellStride && c.Y < (int)MapCellStride && Map.In_Radar(c));
}


// Rule S1 (L-4): Absolute Stealth Blindness — cloaked/stealthed units are invisible to ambient rail logic.
bool Is_Stealthed_Object(ObjectClass const * obj)
{
	if (obj == NULL) {
		return(false);
	}
	RTTIType const r = obj->RTTI;
	if (r == RTTI_UNIT || r == RTTI_INFANTRY || r == RTTI_BUILDING || r == RTTI_AIRCRAFT) {
		TechnoClass const * tech = static_cast<TechnoClass const *>(obj);
		return(tech->Cloak != UNCLOAKED || tech->Is_Using_Stealth());
	}
	return(false);
}


int Count_Active_Players(void)
{
	int count = 0;
	for (int i = 0; i < Houses.Count(); i++) {
		HouseClass const * h = Houses[i];
		if (h != NULL && h->Class != NULL && !h->Class->IsMultiplayPassive && !h->IsObserver) {
			count++;
		}
	}
	return(std::max(1, count));
}


UnitClass * Find_Unit_By_ID(int id)
{
	if (id < 0) {
		return(NULL);
	}
	for (int i = 0; i < Units.Count(); i++) {
		UnitClass * u = Units[i];
		if (u != NULL && u->IsActive && !u->IsInLimbo && u->Fetch_ID() == id) {
			return(u);
		}
	}
	return(NULL);
}


BuildingClass * Find_Building_By_ID(int id)
{
	if (id < 0) {
		return(NULL);
	}
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass * b = Buildings[i];
		if (b != NULL && b->IsActive && !b->IsInLimbo && b->Strength > 0 && b->Fetch_ID() == id) {
			return(b);
		}
	}
	return(NULL);
}


bool Is_Cell_On_Bridge_For_Corridor(CorridorDef const & def, int node_idx)
{
	if (node_idx < 0 || node_idx >= static_cast<int>(def.Nodes.size())) {
		return(false);
	}
	Point const pt = def.Nodes[static_cast<std::size_t>(node_idx)];
	Cell const c(pt.X, pt.Y);
	if (!Cell_In_Map_Array(c)) {
		return(false);
	}
	if (node_idx < static_cast<int>(def.NodeLayers.size()) && def.NodeLayers[static_cast<std::size_t>(node_idx)] == RailNetwork::Layer::Ground) {
		// Ground rail beneath a viaduct stays on ground layer (never elevated).
		return(false);
	}
	CellClass const & cell = Map[c];
	if (ElevRail::Is_Elevated_Ramp(cell.Overlay)) {
		return(ElevRail::Ramp_Step(cell.OverlayData) > 0);
	}
	return(cell.IsUnderBridge);
}


bool Is_Cell_On_Bridge(Cell const & c)
{
	if (!Cell_In_Map_Array(c)) {
		return(false);
	}
	CellClass const & cell = Map[c];
	if (ElevRail::Is_Elevated_Ramp(cell.Overlay)) {
		return(ElevRail::Ramp_Step(cell.OverlayData) > 0);
	}
	return(cell.IsUnderBridge);
}


/// Checks only track-layer occupiers at `c` (ignoring ground-level vehicles/pillars underneath viaducts, R-12,
/// and ignoring cloaked/stealthed objects per Rule S1).
bool Cell_Has_Track_Occupier(Cell const & c, bool on_bridge)
{
	if (!Cell_In_Map_Array(c)) {
		return(true);
	}
	for (ObjectClass const * occ = Map[c].Cell_Occupier(on_bridge); occ != NULL; occ = occ->Next) {
		if (Is_Ground_Cover(occ) || Is_Stealthed_Object(occ)) {
			continue;
		}
		if (occ->RTTI == RTTI_TERRAIN) {
			TerrainClass const * t = static_cast<TerrainClass const *>(occ);
			if (t->Class != NULL && t->Class->IsRailPillar) {
				continue;
			}
		}
		return(true);
	}
	return(false);
}


/// Bridge integrity check guarded against damaged elevated deck frames 12..23 (D3 / R-13).
bool Is_Rail_Bridge_Cell_Intact(Cell const & c)
{
	if (!Cell_In_Map_Array(c)) {
		return(false);
	}
	CellClass const & cell = Map[c];
	if (ElevRail::Is_Elevated_Deck(cell.Overlay) && ElevRail::Is_Damaged_Deck_Data(cell.OverlayData)) {
		return(false);
	}
	if (ElevRail::Is_Elevated_Ramp(cell.Overlay) && ElevRail::Ramp_Step(cell.OverlayData) == 0) {
		return(true);
	}
	if (!cell.IsUnderBridge || !cell.IsBridgeTraversable) {
		return(false);
	}
	if (cell.Is_Overlay_Rail_Bridge() || NarrowHigh::Is_Rail_Deck(cell) || ElevRail::Is_Elevated_Rail(cell.Overlay)) {
		return(true);
	}
	CellClass const * deck = cell.Get_Bridge_Deck_CellClass();
	return(deck != NULL && deck->Is_Overlay_Rail_Bridge());
}


int Find_Nearest_Corridor_Node(CorridorDef const & def, Cell const & cell, int hint_idx)
{
	int const n = static_cast<int>(def.Nodes.size());
	if (n <= 0) return(0);
	Point const p{ cell.X, cell.Y };

	// Fast local window search around hint_idx first.
	if (hint_idx >= 0 && hint_idx < n) {
		int best_idx = hint_idx;
		int best_dist = Chebyshev(p, def.Nodes[static_cast<std::size_t>(hint_idx)]);
		if (best_dist == 0) return(hint_idx);
		int const window = 10;
		for (int d = -window; d <= window; d++) {
			int idx = hint_idx + d;
			if (def.Kind == CorridorKind::ClosedLoop) {
				idx = ((idx % n) + n) % n;
			} else if (idx < 0 || idx >= n) {
				continue;
			}
			int const dist = Chebyshev(p, def.Nodes[static_cast<std::size_t>(idx)]);
			if (dist < best_dist) {
				best_dist = dist;
				best_idx = idx;
				if (best_dist == 0) return(best_idx);
			}
		}
		if (best_dist <= 2) {
			return(best_idx);
		}
	}

	// Full corridor scan (handles tunnel jumps cleanly).
	int best_idx = 0;
	int best_dist = Chebyshev(p, def.Nodes[0]);
	for (int i = 1; i < n; i++) {
		int const dist = Chebyshev(p, def.Nodes[static_cast<std::size_t>(i)]);
		if (dist < best_dist) {
			best_dist = dist;
			best_idx = i;
			if (best_dist == 0) break;
		}
	}
	return(best_idx);
}


bool Is_Own_Train_Car(UnitClass const * loco, ObjectClass const * obj)
{
	if (loco == NULL || obj == NULL || obj->RTTI != RTTI_UNIT) {
		return(false);
	}
	if (obj == loco) {
		return(true);
	}
	UnitClass const * car = loco->FollowingMe;
	for (int hops = 0; car != NULL && hops < 32; hops++) {
		if (car == obj) return(true);
		if (car == car->FollowingMe) break;
		car = car->FollowingMe;
	}
	// Also check tracked train CarIDs in case a car is mid-coupling.
	int const oid = static_cast<UnitClass const *>(obj)->Fetch_ID();
	int const lid = loco->Fetch_ID();
	for (ActiveTrainState const & t : _State.Trains) {
		if (t.Phase == TrainPhase::Inactive) continue;
		if (t.LocoID == lid) {
			return(std::find(t.CarIDs.begin(), t.CarIDs.end(), oid) != t.CarIDs.end());
		}
	}
	return(false);
}


bool Has_Heavy_Blocker_At(UnitClass const * loco, Cell const & cell, bool on_bridge, ObjectClass ** out_first_blocker)
{
	if (out_first_blocker != nullptr) {
		*out_first_blocker = nullptr;
	}
	if (!Cell_In_Map_Array(cell)) {
		return(false);
	}
	ObjectClass * occ = Map[cell].Cell_Occupier(on_bridge);
	while (occ != NULL) {
		ObstacleProbe probe;
		probe.HasOccupier = true;
		probe.IsOwnCar = Is_Own_Train_Car(loco, occ);
		probe.IsCrushable = occ->Class_Of() != NULL && occ->Class_Of()->IsCrushable;
		probe.IsGroundCover = Is_Ground_Cover(occ);
		probe.IsSpared = Cheats::Spares(occ);
		probe.DistanceCells = 0;
		probe.IsCloakedOrStealthed = Is_Stealthed_Object(occ);
		if (Evaluate_Collision(CollisionPolicy::BrakeForHeavy, probe) == CollisionAction::BrakeYield) {
			if (out_first_blocker != nullptr) {
				*out_first_blocker = occ;
			}
			return(true);
		}
		occ = occ->Next;
	}
	return(false);
}


bool Has_Heavy_Blocker_At(UnitClass const * loco, Cell const & cell, bool on_bridge)
{
	return(Has_Heavy_Blocker_At(loco, cell, on_bridge, nullptr));
}


bool Has_Authored_Rail_Hold(CorridorDef const & def, int node_idx)
{
	if (!UrbanDirector::Is_Active() || node_idx < 0 || node_idx >= static_cast<int>(def.Nodes.size())) {
		return(false);
	}
	Point const pt = def.Nodes[static_cast<std::size_t>(node_idx)];
	UrbanGeofence::GeoQueryResult const gq = UrbanDirector::Query_Geofence(Cell(pt.X, pt.Y));
	// Strictly authored [UrbanGeofences] RailHold only — NEVER passive BaseGeofences (Rule S4).
	return((gq.StaticBits & UrbanGeofence::SGF_HAS_AUTHORED) != 0u
		&& (gq.LayerBits & UrbanGeofence::GF_CROSSING_LOCK) != 0u);
}


UnitClass * Spawn_Car_On_Cell(CarKind kind, Cell const & cell, int heading, bool on_bridge, ConsistStyle style = ConsistStyle::Passenger)
{
	HouseClass * house = Neutral_House();
	UnitTypeClass const * utype = Unit_Type_For(kind, style);
	if (house == NULL || utype == NULL || !Cell_In_Map_Array(cell)) {
		return(NULL);
	}
	UnitClass * unit = new UnitClass(utype, house);
	if (unit == NULL) {
		return(NULL);
	}
	Coord coord(cell, 0);
	coord.Z = Map.Get_Height_GL(coord) + (on_bridge ? Map[cell].Bridge_Height_Leptons(coord) : 0);
	unit->IsOnBridge = on_bridge;
	ScenarioInit++;
	bool const placed = unit->Unlimbo(coord, static_cast<Dir256>(Heading_To_Dir256(heading)));
	ScenarioInit--;
	if (!placed) {
		delete unit;
		return(NULL);
	}
	return(unit);
}


void Halt_Train_Consist(ActiveTrainState const & train, UnitClass * loco)
{
	if (loco != NULL && loco->IsActive && !loco->IsInLimbo) {
		loco->Assign_Mission(MISSION_GUARD);
		loco->Assign_Destination(NULL);
		if (loco->Locomotion != NULL) {
			loco->Locomotion->Stop_Moving();
		}
	}
	for (int cid : train.CarIDs) {
		if (cid == train.LocoID) continue;
		UnitClass * car = Find_Unit_By_ID(cid);
		if (car != NULL && car->IsActive && !car->IsInLimbo) {
			car->Assign_Mission(MISSION_GUARD);
			car->Assign_Destination(NULL);
			if (car->Locomotion != NULL) {
				car->Locomotion->Stop_Moving();
			}
		}
	}
}


void Retire_Train_Consist(ActiveTrainState & train)
{
	_ExitingSnapshotScratch = train.CarIDs;
	for (int cid : _ExitingSnapshotScratch) {
		UnitClass * car = Find_Unit_By_ID(cid);
		if (car != NULL) {
			car->Mark(MARK_UP);
			car->Delete_Me();
		}
	}
	train.CarIDs.clear();
	train.LocoID = -1;
	train.Phase = TrainPhase::Inactive;
}


/// Bypasses full A* for RailTraffic-managed cars by feeding exact FacingType steps directly
/// from CorridorDef::Nodes into unit->Path[] (-75% rail A*). Falls back cleanly if off-corridor/in-tunnel.
bool Route_Unit_Directly_Along_Corridor(
	UnitClass * unit,
	CorridorDef const & def,
	int target_node_idx,
	bool forward,
	int hint_node_idx)
{
	if (unit == NULL || !unit->IsActive || unit->IsInLimbo || unit->CurrentTube >= TUBE_FIRST
		|| unit->Locomotion == NULL || def.Nodes.empty()) {
		return(false);
	}
	int const n = static_cast<int>(def.Nodes.size());
	int const clamped_target = std::clamp(target_node_idx, 0, n - 1);
	Point const dest_pt = def.Nodes[static_cast<std::size_t>(clamped_target)];
	Cell const dest_cell(dest_pt.X, dest_pt.Y);
	if (!Cell_In_Map_Array(dest_cell)) {
		return(false);
	}

	Cell const start_cell = unit->Destination_Coord().As_Cell();
	int const start_idx = Find_Nearest_Corridor_Node(def, start_cell, hint_node_idx);
	if (def.Nodes[static_cast<std::size_t>(start_idx)] != Point{ start_cell.X, start_cell.Y }) {
		return(false);
	}
	if (start_idx == clamped_target) {
		return(false);
	}

	constexpr int PATH_CAP = static_cast<int>(ARRAY_SIZE(unit->Path));
	int steps[PATH_CAP];
	int const count = Build_Corridor_Path_Steps(def, start_idx, clamped_target, forward, steps, PATH_CAP - 1);
	if (count <= 0) {
		return(false);
	}

	unit->Assign_Mission(MISSION_MOVE);
	unit->NavCom = &Map[dest_cell];
	unit->TryTryAgain = FootClass::PATH_RETRY;
	unit->IsToPathAroundBlockage = false;
	unit->PathDelay = 0;

	// Update DriveLocomotionClass::DestinationCoord cleanly without triggering Replan_Mid_Track() A*.
	ScenarioInit++;
	unit->Locomotion->Move_To(Map[dest_cell].Cell_Coord());
	ScenarioInit--;

	for (int i = 0; i < count; ++i) {
		unit->Path[i] = static_cast<FacingType>(steps[i]);
	}
	for (int i = count; i < PATH_CAP; ++i) {
		unit->Path[i] = FACING_NONE;
	}
	return(true);
}


void Issue_Move_To_Node(UnitClass * unit, CorridorDef const & def, int node_idx, bool forward, int hint_idx, bool allow_direct)
{
	if (unit == NULL || !unit->IsActive || unit->IsInLimbo || def.Nodes.empty()) {
		return;
	}
	if (allow_direct && Route_Unit_Directly_Along_Corridor(unit, def, node_idx, forward, hint_idx)) {
		return;
	}
	int const clamped = std::clamp(node_idx, 0, static_cast<int>(def.Nodes.size()) - 1);
	Point const pt = def.Nodes[static_cast<std::size_t>(clamped)];
	Cell const dest(pt.X, pt.Y);
	if (!Cell_In_Map_Array(dest)) {
		return;
	}
	unit->Assign_Mission(MISSION_MOVE);
	unit->Assign_Destination(&Map[dest]);
}


void Issue_Move_To_Node(UnitClass * unit, CorridorDef const & def, int node_idx)
{
	Issue_Move_To_Node(unit, def, node_idx, true, -1, false);
}


/// Routes trailing cars along CorridorDef::Nodes with clean fallback on tunnel transit or near-waypoint resumes
/// so rear cars never decouple and stall, then routes the locomotive.
void Issue_Consist_Move(ActiveTrainState & train, CorridorDef const & def, UnitClass * loco, int loco_target_idx)
{
	int const n = static_cast<int>(def.Nodes.size());
	if (n <= 0 || loco == NULL) {
		return;
	}
	int const step = train.Forward ? 1 : -1;
	bool const is_loop = (def.Kind == CorridorKind::ClosedLoop);

	// Advance loco target first when remaining runway <= car_count so trailing cars always have a valid forward target.
	int const effective_target = Ensure_Consist_Move_Target(
		def, train.LocoNodeIdx, loco_target_idx, train.Forward, static_cast<int>(train.CarIDs.size()));
	if (effective_target != train.TargetNodeIdx) {
		train.TargetNodeIdx = effective_target;
		if (is_loop) {
			train.LoopWaypointSlot = Advance_Loop_Waypoint(train.LoopWaypointSlot, train.LocoNodeIdx, def.LoopWaypoints, n, train.Forward);
		}
	}

	// 1. Route trailing cars directly along CorridorDef::Nodes with clean fallback for tunnel cars and short-runway resumes.
	for (std::size_t slot = 1; slot < train.CarIDs.size(); ++slot) {
		UnitClass * car = Find_Unit_By_ID(train.CarIDs[slot]);
		if (car == NULL || !car->IsActive || car->IsInLimbo) continue;
		int car_target = is_loop
			? (((effective_target - static_cast<int>(slot) * step) % n + n) % n)
			: Clamp_Feed_Target_Node(effective_target, static_cast<int>(slot), train.Forward, def.EntryInnerIdx, def.ExitInnerIdx, n);
		int const raw_hint = is_loop
			? (((train.LocoNodeIdx - static_cast<int>(slot) * step) % n + n) % n)
			: std::clamp(train.LocoNodeIdx - static_cast<int>(slot) * step, 0, n - 1);

		if (car->CurrentTube >= TUBE_FIRST) {
			// Preserve active tube traversal while updating NavCom past the tunnel exit so Tunnel exit doesn't halt the car.
			if (car->CurrentTube < Tubes.Count() && Tubes[car->CurrentTube] != NULL) {
				int const exit_node = Find_Nearest_Corridor_Node(def, Tubes[car->CurrentTube]->Exit, raw_hint);
				if (Corridor_Forward_Distance(exit_node, car_target, n, is_loop, train.Forward) <= 0) {
					car_target = effective_target;
					if (Corridor_Forward_Distance(exit_node, car_target, n, is_loop, train.Forward) <= 0) {
						car_target = is_loop
							? (((exit_node + step) % n + n) % n)
							: std::clamp(exit_node + step, def.EntryInnerIdx, def.ExitInnerIdx);
					}
				}
			}
			Issue_Move_To_Node(car, def, car_target, train.Forward, raw_hint, false);
			continue;
		}

		int const car_node = Find_Nearest_Corridor_Node(def, car->PositionCell, raw_hint);
		if (Corridor_Forward_Distance(car_node, car_target, n, is_loop, train.Forward) <= 0) {
			car_target = effective_target;
		}
		if (!Route_Unit_Directly_Along_Corridor(car, def, car_target, train.Forward, car_node)) {
			bool const routed_to_loco_target = (car_target != effective_target)
				&& Route_Unit_Directly_Along_Corridor(car, def, effective_target, train.Forward, car_node);
			if (!routed_to_loco_target) {
				Issue_Move_To_Node(car, def, car_target, train.Forward, car_node, false);
			}
		}
	}

	// 2. Route locomotive directly along CorridorDef::Nodes (falls back to Assign_Destination if in tunnel/off-corridor).
	Issue_Move_To_Node(loco, def, effective_target, train.Forward, train.LocoNodeIdx, true);
}


bool Has_Active_Train_On_Corridor(int cor_idx)
{
	for (ActiveTrainState const & t : _State.Trains) {
		if (t.Phase != TrainPhase::Inactive && t.CorridorIdx == cor_idx) {
			return(true);
		}
	}
	return(false);
}


int Count_Active_Trains_On_Corridor(int cor_idx)
{
	int count = 0;
	for (ActiveTrainState const & t : _State.Trains) {
		if (t.Phase != TrainPhase::Inactive && t.CorridorIdx == cor_idx) {
			count++;
		}
	}
	return(count);
}


int Count_Stabled_Trains_On_Corridor(int cor_idx)
{
	int count = 0;
	for (StabledTrain const & st : _State.Stabled) {
		if (st.CorridorIdx == cor_idx) {
			count++;
		}
	}
	return(count);
}


bool Is_Any_Car_Blocking_Crossing(CorridorDef const & def, std::vector<int> const & car_ids)
{
	if (def.Crossings.empty() || car_ids.empty()) {
		return(false);
	}
	for (int cid : car_ids) {
		UnitClass const * car = Find_Unit_By_ID(cid);
		if (car == NULL) continue;
		Point const cp{ car->PositionCell.X, car->PositionCell.Y };
		for (int ci : def.Crossings) {
			if (ci >= 0 && ci < static_cast<int>(def.Nodes.size()) && Chebyshev(cp, def.Nodes[static_cast<std::size_t>(ci)]) <= 1) {
				return(true);
			}
		}
	}
	return(false);
}


int Orphan_Grace_For_Cars(int cor_idx, std::vector<int> const & car_ids)
{
	if (cor_idx >= 0 && cor_idx < static_cast<int>(_State.Corridors.size())) {
		if (Is_Any_Car_Blocking_Crossing(_State.Corridors[static_cast<std::size_t>(cor_idx)].Def, car_ids)) {
			return(CROSSING_WRECK_CLEAR_TICKS);		// 300t (20s) fast crossing wreck clear
		}
	}
	return(STRANDED_GRACE_TICKS);					// 900t (60s) clear-track raid grace
}


/// Rebuilds derived non-serialized corridor caches (3D layers for legacy saves, station stops, covered depots, ABS buffers).
void Rebuild_Corridor_Caches(void)
{
	std::size_t const cor_count = _State.Corridors.size();
	_BlockOccupancy.resize(cor_count);

	for (std::size_t ci = 0; ci < cor_count; ++ci) {
		CorridorDef & def = _State.Corridors[ci].Def;
		std::size_t const n = def.Nodes.size();
		if (def.NodeLayers.size() != n) {
			def.NodeLayers.resize(n, RailNetwork::Layer::Ground);
			bool has_elev = false;
			for (std::size_t ni = 0; ni < n; ++ni) {
				Cell const c(def.Nodes[ni].X, def.Nodes[ni].Y);
				if (!Cell_In_Map_Array(c)) continue;
				CellClass const & cell = Map[c];
				if (ElevRail::Is_Elevated_Rail(cell.Overlay)) {
					def.NodeLayers[ni] = RailNetwork::Layer_For_ElevRail(cell.Overlay, cell.OverlayData);
					has_elev = true;
				} else if (cell.IsBridgeDeck && (cell.Is_Overlay_Rail_Bridge() || NarrowHigh::Is_Rail_Deck(cell))) {
					def.NodeLayers[ni] = RailNetwork::Layer::Max;
				}
			}
			if (has_elev) {
				def.Gauge = RailNetwork::Gauge::Monorail;
			}
		}

		def.Stations.clear();
		def.Depots.clear();
		_BlockOccupancy[ci].assign(static_cast<std::size_t>(Corridor_Block_Count(static_cast<int>(n))), 0u);
	}

	if (cor_count == 0u) {
		return;
	}

	// Scan intact rail stations and covered depots once during Init() / Post_Load().
	for (int bi = 0; bi < Buildings.Count(); ++bi) {
		BuildingClass const * b = Buildings[bi];
		if (b == NULL || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->Class == NULL) {
			continue;
		}
		char const * name = b->Class->Name();
		if (name == NULL) continue;

		bool const is_jpstng = Starts_With_CI(name, "JPSTNG");
		bool const is_tkstnh = Starts_With_CI(name, "TKSTNH") || Starts_With_CI(name, "TKSTNC");
		bool const is_tkstng = Starts_With_CI(name, "TKSTNG") || Starts_With_CI(name, "TKSTN1") || Starts_With_CI(name, "TKSTN2");
		bool const is_tkterm = Starts_With_CI(name, "TKTERM");
		bool const is_tkdepo = Starts_With_CI(name, "TKDEPO");
		bool const is_jpdepo = Starts_With_CI(name, "JPDEPO");

		bool const is_station = is_jpstng || is_tkstnh || is_tkstng || is_tkterm;
		bool const is_depot = is_tkdepo || is_jpdepo || is_tkterm;
		if (!is_station && !is_depot) {
			continue;
		}

		Cell const origin = b->Get_Cell();
		int const bw = std::max(1, static_cast<int>(b->Class->Width()));
		int const bh = std::max(1, static_cast<int>(b->Class->Height()));
		int const min_x = origin.X;
		int const min_y = origin.Y;
		int const max_x = origin.X + bw - 1;
		int const max_y = origin.Y + bh - 1;
		Point const center_pt{ origin.X + bw / 2, origin.Y + bh / 2 };

		auto dist_to_footprint = [&](Point p) -> int {
			int dx = 0;
			if (p.X < min_x) dx = min_x - p.X;
			else if (p.X > max_x) dx = p.X - max_x;
			int dy = 0;
			if (p.Y < min_y) dy = min_y - p.Y;
			else if (p.Y > max_y) dy = p.Y - max_y;
			return(dx > dy ? dx : dy);
		};

		for (std::size_t ci = 0; ci < cor_count; ++ci) {
			CorridorDef & def = _State.Corridors[ci].Def;
			bool const mono_cor = (def.Gauge == RailNetwork::Gauge::Monorail);

			// Gauge compatibility check.
			bool const station_matches = is_station && (
				(is_jpstng && !mono_cor)
				|| ((is_tkstnh || is_tkstng) && mono_cor)
				|| is_tkterm);
			bool const depot_matches = is_depot && (
				(is_jpdepo && !mono_cor)
				|| (is_tkdepo && mono_cor)
				|| is_tkterm);
			if (!station_matches && !depot_matches) {
				continue;
			}

			int best_node = -1;
			int best_d = 3;		// Must stand within <= 2 cells of corridor track
			int const n = static_cast<int>(def.Nodes.size());
			int const lo = (def.Kind == CorridorKind::Mainline) ? def.EntryInnerIdx : 0;
			int const hi = (def.Kind == CorridorKind::Mainline) ? def.ExitInnerIdx : (n - 1);
			for (int ni = lo; ni <= hi; ++ni) {
				int const d = dist_to_footprint(def.Nodes[static_cast<std::size_t>(ni)]);
				if (d < best_d) {
					best_d = d;
					best_node = ni;
				}
			}
			if (best_node < 0) {
				continue;
			}

			if (station_matches) {
				bool duplicate = false;
				for (StationStop const & existing : def.Stations) {
					if (std::abs(existing.NodeIdx - best_node) <= 4) {
						duplicate = true;
						break;
					}
				}
				if (!duplicate) {
					StationStop stop;
					stop.NodeIdx = best_node;
					stop.StationCell = center_pt;
					stop.IsTerminal = is_tkterm;
					stop.IsElevated = is_tkstnh || (is_tkterm && mono_cor);
					def.Stations.push_back(stop);
				}
			}

			if (depot_matches) {
				DepotNode dn;
				dn.NodeIdx = best_node;
				dn.DepotCell = center_pt;
				dn.BuildingID = b->Fetch_ID();
				def.Depots.push_back(dn);
			}
		}
	}
}


/// Rebuilds per-corridor local 3-aspect ABS block occupancy and atomic X-crossing diamond claims (zero heap allocs).
void Rebuild_Block_Occupancy_And_Diamonds(void)
{
	std::size_t const cor_count = _State.Corridors.size();
	if (_BlockOccupancy.size() != cor_count) {
		_BlockOccupancy.resize(cor_count);
		for (std::size_t ci = 0; ci < cor_count; ++ci) {
			_BlockOccupancy[ci].assign(
				static_cast<std::size_t>(Corridor_Block_Count(static_cast<int>(_State.Corridors[ci].Def.Nodes.size()))), 0u);
		}
	}
	for (std::size_t ci = 0; ci < cor_count; ++ci) {
		std::fill(_BlockOccupancy[ci].begin(), _BlockOccupancy[ci].end(), 0u);
	}
	_DiamondClaims.clear();

	auto mark_corridor_node = [&](int ci, int node_idx) {
		if (ci < 0 || ci >= static_cast<int>(cor_count)) return;
		int const b = Node_To_Block(node_idx);
		auto & occ = _BlockOccupancy[static_cast<std::size_t>(ci)];
		if (b >= 0 && b < static_cast<int>(occ.size())) {
			occ[static_cast<std::size_t>(b)] = 1u;
		}
	};

	// 1. Mark blocks occupied by active RailTraffic trains & claim approaching/occupied X-crossing diamonds.
	for (ActiveTrainState const & train : _State.Trains) {
		if (train.Phase == TrainPhase::Inactive) continue;
		if (train.CorridorIdx < 0 || train.CorridorIdx >= static_cast<int>(cor_count)) continue;
		CorridorDef const & def = _State.Corridors[static_cast<std::size_t>(train.CorridorIdx)].Def;
		int const n = static_cast<int>(def.Nodes.size());
		if (n <= 0) continue;

		mark_corridor_node(train.CorridorIdx, train.LocoNodeIdx);
		for (int cid : train.CarIDs) {
			UnitClass const * car = Find_Unit_By_ID(cid);
			if (car == NULL) continue;
			int const cnode = Find_Nearest_Corridor_Node(def, car->PositionCell, train.LocoNodeIdx);
			mark_corridor_node(train.CorridorIdx, cnode);
		}

		// Atomic diamond claim for any X-crossing within [-tail .. +DIAMOND_APPROACH_CELLS].
		if (!def.XCrossings.empty() && train.Phase != TrainPhase::Orphaned) {
			bool const is_loop = (def.Kind == CorridorKind::ClosedLoop);
			int const tail = std::max(2, static_cast<int>(train.CarIDs.size()) + 1);
			for (int xni : def.XCrossings) {
				int const sdist = Corridor_Signed_Distance(train.LocoNodeIdx, xni, n, is_loop, train.Forward);
				if (sdist >= -tail && sdist <= DIAMOND_APPROACH_CELLS) {
					Try_Claim_Diamond(def.Nodes[static_cast<std::size_t>(xni)], train.CorridorIdx, train.LocoID, _DiamondClaims);
				}
			}
		}
	}

	// 2. Mark blocks occupied by orphaned cars.
	for (OrphanGroup const & og : _State.Orphans) {
		if (og.CorridorIdx < 0 || og.CorridorIdx >= static_cast<int>(cor_count)) continue;
		CorridorDef const & def = _State.Corridors[static_cast<std::size_t>(og.CorridorIdx)].Def;
		for (int cid : og.CarIDs) {
			UnitClass const * car = Find_Unit_By_ID(cid);
			if (car == NULL) continue;
			int const cnode = Find_Nearest_Corridor_Node(def, car->PositionCell, 0);
			mark_corridor_node(og.CorridorIdx, cnode);
		}
	}

	// 3. Mark blocks occupied by uncloaked pre-placed / player trains (Rule S1: skip cloaked trains!).
	for (int ui = 0; ui < Units.Count(); ++ui) {
		UnitClass const * u = Units[ui];
		if (u == NULL || !u->IsActive || u->IsInLimbo || u->Strength <= 0 || u->Class == NULL || !u->Class->IsTrain) {
			continue;
		}
		if (Is_Stealthed_Object(u) || RailTraffic::Is_Managed_Unit(u->Fetch_ID())) {
			continue;
		}
		Point const up{ u->PositionCell.X, u->PositionCell.Y };
		for (std::size_t ci = 0; ci < cor_count; ++ci) {
			CorridorDef const & def = _State.Corridors[ci].Def;
			for (int ni = 0; ni < static_cast<int>(def.Nodes.size()); ++ni) {
				if (def.Nodes[static_cast<std::size_t>(ni)] == up) {
					mark_corridor_node(static_cast<int>(ci), ni);
					break;
				}
			}
		}
	}

	// 4. Mark blocks containing broken bridges as occupied (Red aspect protects broken span).
	for (std::size_t ci = 0; ci < cor_count; ++ci) {
		CorridorRuntime const & cr = _State.Corridors[ci];
		if (cr.ServiceState != CorridorServiceState::BridgeOut && !cr.Suspended) continue;
		for (int bi : cr.Def.BridgeIndices) {
			Point const pt = cr.Def.Nodes[static_cast<std::size_t>(bi)];
			if (!Is_Rail_Bridge_Cell_Intact(Cell(pt.X, pt.Y))) {
				mark_corridor_node(static_cast<int>(ci), bi);
			}
		}
	}
}


/// Evaluates local 3-aspect ABS ahead of `train` (including atomic X-crossing diamond ownership)
/// and reports distance-to-hazard in `out_hazard_dist` (cells ahead).
int Evaluate_Train_Forward_ABS(ActiveTrainState const & train, CorridorRuntime const & cr, int & out_hazard_dist)
{
	out_hazard_dist = 999;
	CorridorDef const & def = cr.Def;
	int const n = static_cast<int>(def.Nodes.size());
	if (n <= 0 || train.CorridorIdx < 0 || train.CorridorIdx >= static_cast<int>(_BlockOccupancy.size())) {
		return(ABS_ASPECT_GREEN);
	}
	bool const is_loop = (def.Kind == CorridorKind::ClosedLoop);

	// 1. Check atomic X-crossing diamond ownership ahead (within 1..DIAMOND_APPROACH_CELLS).
	int min_diamond_dist = 999;
	for (int xni : def.XCrossings) {
		int const dist = Corridor_Forward_Distance(train.LocoNodeIdx, xni, n, is_loop, train.Forward);
		if (dist >= 1 && dist <= DIAMOND_APPROACH_CELLS) {
			Point const xpt = def.Nodes[static_cast<std::size_t>(xni)];
			for (DiamondClaim const & claim : _DiamondClaims) {
				if (claim.Cell == xpt && (claim.OwnerCorridor != train.CorridorIdx || claim.OwnerLocoID != train.LocoID)) {
					min_diamond_dist = std::min(min_diamond_dist, dist);
					break;
				}
			}
		}
	}
	if (min_diamond_dist <= DIAMOND_APPROACH_CELLS) {
		out_hazard_dist = min_diamond_dist;
		return(ABS_ASPECT_RED);
	}

	// 2. Check authored [UrbanGeofences] RailHold ahead (1..2 cells).
	int const step = train.Forward ? 1 : -1;
	for (int k = 1; k <= 2; ++k) {
		int idx = train.LocoNodeIdx + k * step;
		if (is_loop) idx = ((idx % n) + n) % n;
		else if (idx < 0 || idx >= n) break;
		if (Has_Authored_Rail_Hold(def, idx)) {
			out_hazard_dist = k;
			return(ABS_ASPECT_RED);
		}
	}

	// 3. Local 1-block 3-aspect ABS check only when approaching block boundary (<= 2 cells from next block)
	// and another train/orphan occupies next1 (Red) or next2 (Amber).
	int const num_blocks = Corridor_Block_Count(n);
	if (num_blocks <= 1) {
		return(ABS_ASPECT_GREEN);
	}
	int const cur_block = Node_To_Block(train.LocoNodeIdx);
	int const dist_to_boundary = train.Forward
		? ((cur_block + 1) * ABS_BLOCK_LEN_CELLS - train.LocoNodeIdx)
		: (train.LocoNodeIdx - cur_block * ABS_BLOCK_LEN_CELLS);

	// Check if another train shares this corridor (or if a bridge is broken).
	bool const multi_train = (Count_Active_Trains_On_Corridor(train.CorridorIdx) > 1)
		|| !_State.Orphans.empty()
		|| cr.ServiceState == CorridorServiceState::BridgeOut;
	if (!multi_train) {
		return(ABS_ASPECT_GREEN);
	}

	auto const & occ = _BlockOccupancy[static_cast<std::size_t>(train.CorridorIdx)];
	// Temporarily check aspect without counting this train's own trailing cars in `next1`/`next2` (already behind us).
	int const aspect = Compute_Local_Block_Aspect(cur_block, num_blocks, is_loop, train.Forward, occ, false);
	if (aspect == ABS_ASPECT_RED && dist_to_boundary <= 2) {
		out_hazard_dist = std::max(0, dist_to_boundary);
		return(ABS_ASPECT_RED);
	}
	if (aspect == ABS_ASPECT_RED) {
		out_hazard_dist = std::max(0, dist_to_boundary);
		return(ABS_ASPECT_AMBER);
	}
	return(aspect);
}


bool Dispatch_Mainline_Train(int cor_idx, ConsistPlan const & plan, bool forward, bool is_inspection)
{
	if (cor_idx < 0 || cor_idx >= static_cast<int>(_State.Corridors.size())) {
		return(false);
	}
	CorridorRuntime & cr = _State.Corridors[static_cast<std::size_t>(cor_idx)];
	if (cr.Suspended || cr.Def.Kind != CorridorKind::Mainline || cr.Def.Nodes.size() < 2u || plan.Cars.empty()) {
		return(false);
	}
	if (Has_Active_Train_On_Corridor(cor_idx)) {
		return(false);
	}

	int const n = static_cast<int>(cr.Def.Nodes.size());
	int const start_idx = forward ? 0 : (n - 1);
	int const next_idx = forward ? 1 : (n - 2);
	Point const portal_pt = cr.Def.Nodes[static_cast<std::size_t>(start_idx)];
	Point const next_pt = cr.Def.Nodes[static_cast<std::size_t>(next_idx)];
	Cell const portal_cell(portal_pt.X, portal_pt.Y);
	bool const portal_on_bridge = Is_Cell_On_Bridge_For_Corridor(cr.Def, start_idx);

	if (!Cell_In_Map_Array(portal_cell) || Cell_Has_Track_Occupier(portal_cell, portal_on_bridge)) {
		return(false);
	}

	int const heading = Heading_Between(portal_pt, next_pt);
	UnitClass * loco = Spawn_Car_On_Cell(plan.Cars[0], portal_cell, heading, portal_on_bridge, plan.Style);
	if (loco == NULL) {
		return(false);
	}

	// Target an interior playable waypoint so FootClass::Should_Delete_Off_Map() returns false.
	int const first_target = Next_Mainline_Waypoint(start_idx, cr.Def.EntryInnerIdx, cr.Def.ExitInnerIdx, forward);
	Issue_Move_To_Node(loco, cr.Def, first_target, forward, start_idx, true);

	ActiveTrainState train;
	train.Phase = (plan.Cars.size() > 1u) ? TrainPhase::Feeding : TrainPhase::Cruising;
	train.CorridorIdx = cor_idx;
	train.Forward = forward;
	train.LocoID = loco->Fetch_ID();
	train.Style = plan.Style;
	train.CarIDs.push_back(loco->Fetch_ID());
	train.PlannedCars = plan.Cars;
	train.NextFeedIdx = 1;
	train.LocoNodeIdx = start_idx;
	train.TargetNodeIdx = first_target;
	train.IsInspectionRun = is_inspection;
	train.LastLocoCell = portal_pt;

	if (is_inspection) {
		cr.InspectTrainLocoID = loco->Fetch_ID();
	}

	_State.Trains.push_back(std::move(train));
	return(true);
}


bool Dispatch_Mainline_Train(int cor_idx, ConsistPlan const & plan, bool forward)
{
	return(Dispatch_Mainline_Train(cor_idx, plan, forward, false));
}


int Pick_Loop_Start_Node(CorridorDef const & def)
{
	int const n = static_cast<int>(def.Nodes.size());
	if (n <= 0) return(0);

	std::vector<Point> starts;
	for (int s = 0; s < MAX_START_POSITIONS; s++) {
		Cell const wp = Scen->Get_Waypoint_Cell(static_cast<WAYPOINT>(s));
		if (wp != CELL_NONE && wp != Cell(0, 0)) {
			starts.push_back({ wp.X, wp.Y });
		}
	}
	if (starts.empty()) {
		return(0);
	}

	int best_idx = 0;
	int best_min_dist = -1;
	for (int i = 0; i < n; i++) {
		int min_d = std::numeric_limits<int>::max();
		for (Point const & sp : starts) {
			min_d = std::min(min_d, Chebyshev(def.Nodes[static_cast<std::size_t>(i)], sp));
		}
		if (min_d > best_min_dist) {
			best_min_dist = min_d;
			best_idx = i;
		}
	}
	return(best_idx);
}


bool Spawn_Loop_Train(int cor_idx, ConsistPlan const & plan, int head_idx, bool forward, bool is_inspection)
{
	if (cor_idx < 0 || cor_idx >= static_cast<int>(_State.Corridors.size())) {
		return(false);
	}
	CorridorRuntime & cr = _State.Corridors[static_cast<std::size_t>(cor_idx)];
	int const n = static_cast<int>(cr.Def.Nodes.size());
	if (cr.Suspended || cr.Def.Kind != CorridorKind::ClosedLoop || n < MIN_LOOP_LEN || plan.Cars.empty()) {
		return(false);
	}

	int const step = forward ? 1 : -1;
	int const k = static_cast<int>(plan.Cars.size());

	// Verify consecutive track cells behind head_idx are clear and not across a tunnel jump.
	for (int i = 0; i < k; i++) {
		int const idx = ((head_idx - i * step) % n + n) % n;
		Point const pt = cr.Def.Nodes[static_cast<std::size_t>(idx)];
		Cell const c(pt.X, pt.Y);
		bool const on_bridge = Is_Cell_On_Bridge_For_Corridor(cr.Def, idx);
		if (!Cell_In_Map_Array(c) || Cell_Has_Track_Occupier(c, on_bridge)) {
			return(false);
		}
		if (i > 0) {
			int const prev_idx = ((head_idx - (i - 1) * step) % n + n) % n;
			if (Chebyshev(pt, cr.Def.Nodes[static_cast<std::size_t>(prev_idx)]) > 1) {
				return(false);
			}
		}
	}

	std::vector<UnitClass *> spawned;
	spawned.reserve(plan.Cars.size());
	for (int i = 0; i < k; i++) {
		int const idx = ((head_idx - i * step) % n + n) % n;
		int const ahead_idx = ((idx + step) % n + n) % n;
		Point const pt = cr.Def.Nodes[static_cast<std::size_t>(idx)];
		Point const ahead_pt = cr.Def.Nodes[static_cast<std::size_t>(ahead_idx)];
		Cell const c(pt.X, pt.Y);
		int const heading = Heading_Between(pt, ahead_pt);
		bool const on_bridge = Is_Cell_On_Bridge_For_Corridor(cr.Def, idx);
		UnitClass * u = Spawn_Car_On_Cell(plan.Cars[static_cast<std::size_t>(i)], c, heading, on_bridge, plan.Style);
		if (u == NULL) {
			for (UnitClass * s : spawned) {
				s->Mark(MARK_UP);
				s->Delete_Me();
			}
			return(false);
		}
		if (!spawned.empty()) {
			spawned.back()->FollowingMe = u;
			u->IsFollowing = true;
		}
		spawned.push_back(u);
	}

	int const wp_slot = Advance_Loop_Waypoint(0, head_idx, cr.Def.LoopWaypoints, n, forward);
	int const wp_node = cr.Def.LoopWaypoints[static_cast<std::size_t>(wp_slot)];
	int const target_node = Next_Loop_Waypoint_Target(head_idx, wp_node, n, forward);

	ActiveTrainState train;
	train.Phase = TrainPhase::Cruising;
	train.CorridorIdx = cor_idx;
	train.Forward = forward;
	train.LocoID = spawned[0]->Fetch_ID();
	train.Style = plan.Style;
	for (UnitClass * s : spawned) {
		train.CarIDs.push_back(s->Fetch_ID());
	}
	train.PlannedCars = plan.Cars;
	train.NextFeedIdx = k;
	train.LocoNodeIdx = head_idx;
	train.TargetNodeIdx = target_node;
	train.LoopWaypointSlot = wp_slot;
	train.IsInspectionRun = is_inspection;
	train.LastLocoCell = cr.Def.Nodes[static_cast<std::size_t>(head_idx)];

	Issue_Consist_Move(train, cr.Def, spawned[0], target_node);

	if (is_inspection) {
		cr.InspectTrainLocoID = spawned[0]->Fetch_ID();
	}

	_State.Trains.push_back(std::move(train));
	return(true);
}


bool Spawn_Loop_Train(int cor_idx, ConsistPlan const & plan, int head_idx, bool forward)
{
	return(Spawn_Loop_Train(cor_idx, plan, head_idx, forward, false));
}


void Schedule_Next_Mainline_Dispatch(CorridorRuntime & cr)
{
	cr.NextForward = !cr.NextForward;
	int const base_delay = Roll(DISPATCH_INTERVAL_MIN_TICKS, DISPATCH_INTERVAL_MAX_TICKS);
	cr.NextDispatchTick = _State.TickCount
		+ Scale_Dispatch_Interval_Diurnal(base_delay, Effective_Rail_Density(), IonStormClass::Sim_Hour_Minutes());
}


void Move_Cars_To_Orphan_Group(int cor_idx, std::vector<int> const & car_ids)
{
	if (car_ids.empty()) {
		return;
	}
	OrphanGroup og;
	og.CorridorIdx = cor_idx;
	og.RemainingTicks = Orphan_Grace_For_Cars(cor_idx, car_ids);
	og.CarIDs = car_ids;
	_State.Orphans.push_back(std::move(og));
}


void Tick_Bridge_Health(void)
{
	for (int ci = 0; ci < static_cast<int>(_State.Corridors.size()); ci++) {
		CorridorRuntime & cr = _State.Corridors[static_cast<std::size_t>(ci)];
		if (cr.Def.BridgeIndices.empty()) {
			continue;
		}
		_BridgeIntactScratch.assign(cr.Def.BridgeIndices.size(), true);
		for (std::size_t bi = 0; bi < cr.Def.BridgeIndices.size(); bi++) {
			Point const pt = cr.Def.Nodes[static_cast<std::size_t>(cr.Def.BridgeIndices[bi])];
			_BridgeIntactScratch[bi] = Is_Rail_Bridge_Cell_Intact(Cell(pt.X, pt.Y));
		}

		bool const all_ok = All_Bridges_Intact(_BridgeIntactScratch);
		if (!all_ok) {
			if (!cr.Suspended || cr.ServiceState != CorridorServiceState::BridgeOut) {
				cr.Suspended = true;
				cr.ServiceState = CorridorServiceState::BridgeOut;
				DebugString("[RAILTRAFFIC] corridor %d suspended due to damaged bridge (tick %d)\n", ci, _State.TickCount);
			}
			for (ActiveTrainState & t : _State.Trains) {
				if (t.Phase != TrainPhase::Cruising && t.Phase != TrainPhase::Feeding && t.Phase != TrainPhase::Dwelling) continue;
				if (t.CorridorIdx != ci) continue;
				UnitClass * loco = Find_Unit_By_ID(t.LocoID);
				if (loco == NULL) continue;
				int const dist = Find_Broken_Bridge_Ahead(
					cr.Def.BridgeIndices, _BridgeIntactScratch, t.LocoNodeIdx,
					static_cast<int>(cr.Def.Nodes.size()),
					cr.Def.Kind == CorridorKind::ClosedLoop, t.Forward);
				if (dist >= 0 && dist <= BRIDGE_HALT_LOOKAHEAD_CELLS && !t.HaltedForBridge) {
					// Avoid halting straddling a grade crossing whenever > 1 cell remains before the break.
					if (dist > 1 && Tail_Blocks_Crossing(cr.Def, t.LocoNodeIdx, t.Forward, static_cast<int>(t.CarIDs.size()))) {
						continue;
					}
					t.HaltedForBridge = true;
					Halt_Train_Consist(t, loco);
					Emit_Event(EventKind::Brake, loco->Center_Coord());
				} else if (t.HaltedForBridge && loco->NavCom != NULL) {
					Halt_Train_Consist(t, loco);
				}
			}
		} else if (cr.Suspended) {
			cr.Suspended = false;
			cr.ServiceState = Is_Tokyo_Theater() ? CorridorServiceState::InspectPending : CorridorServiceState::Normal;
			DebugString("[RAILTRAFFIC] corridor %d bridge repaired, resuming traffic (tick %d)\n", ci, _State.TickCount);
			for (ActiveTrainState & t : _State.Trains) {
				if (t.CorridorIdx == ci && t.HaltedForBridge) {
					t.HaltedForBridge = false;
					UnitClass * loco = Find_Unit_By_ID(t.LocoID);
					if (loco != NULL) {
						Issue_Consist_Move(t, cr.Def, loco, t.TargetNodeIdx);
					}
				}
			}
		}
	}
}


void Tick_Service_Recovery(void)
{
	// Consume post-storm inspection signal from UrbanDirector once severe weather clears.
	if (UrbanDirector::Post_Storm_Inspect_Pending() && UrbanDirector::Consume_Post_Storm_Inspect()) {
		for (CorridorRuntime & cr : _State.Corridors) {
			if (!cr.Suspended && cr.ServiceState == CorridorServiceState::Normal) {
				cr.ServiceState = CorridorServiceState::InspectPending;
			}
		}
	}

	for (CorridorRuntime & cr : _State.Corridors) {
		if (cr.ServiceState == CorridorServiceState::HoldDisrupted) {
			if (cr.DisruptionTicks > 0) {
				cr.DisruptionTicks--;
			}
			if (cr.DisruptionTicks <= 0 && !cr.Suspended) {
				cr.ServiceState = CorridorServiceState::InspectPending;
			}
		}
		if (cr.ServiceState == CorridorServiceState::InspectPending && cr.InspectTrainLocoID >= 0) {
			if (Find_Unit_By_ID(cr.InspectTrainLocoID) == NULL) {
				cr.InspectTrainLocoID = -1;
			}
		}
	}
}


void Tick_Dispatches(void)
{
	int const count = static_cast<int>(_State.Corridors.size());
	for (int ci = 0; ci < count; ci++) {
		CorridorRuntime & cr = _State.Corridors[static_cast<std::size_t>(ci)];

		// Do not dispatch new revenue trains while corridor is held for disruption or broken bridge.
		if (cr.Suspended || cr.ServiceState == CorridorServiceState::HoldDisrupted || cr.ServiceState == CorridorServiceState::BridgeOut) {
			continue;
		}

		// Closed loops initialize once shortly after match start.
		if (cr.Def.Kind == CorridorKind::ClosedLoop) {
			if (_State.TickCount < cr.NextDispatchTick) {
				continue;
			}
			if (!cr.LoopInitialized) {
				// Slave loop corridors are launched together with their SyncMaster.
				if (cr.Def.SyncGroup >= 0 && cr.Def.SyncMaster != ci) {
					continue;
				}
				int const n = static_cast<int>(cr.Def.Nodes.size());
				int const num_trains = Loop_Train_Count(n);
				int const base_start = Pick_Loop_Start_Node(cr.Def);
				for (int k = 0; k < num_trains; k++) {
					ConsistPlan const plan = Choose_Consist_For_Corridor(cr.Def);
					int const head = (base_start + (k * n) / num_trains) % n;
					Spawn_Loop_Train(ci, plan, head, true);
					if (cr.Def.SyncGroup >= 0) {
						for (int sj = 0; sj < count; sj++) {
							if (sj == ci) continue;
							CorridorRuntime & slave = _State.Corridors[static_cast<std::size_t>(sj)];
							if (slave.Def.SyncGroup == cr.Def.SyncGroup && !slave.Suspended) {
								int const sn = static_cast<int>(slave.Def.Nodes.size());
								int const shead = (Pick_Loop_Start_Node(slave.Def) + (k * sn) / num_trains) % sn;
								Spawn_Loop_Train(sj, plan, shead, !slave.Def.SyncReverse);
								slave.LoopInitialized = true;
							}
						}
					}
				}
				cr.LoopInitialized = true;
				continue;
			}

			// Closed-loop respawn / Doctor Yellow inspection if loop lost trains (R-12).
			int const n = static_cast<int>(cr.Def.Nodes.size());
			int const active_cnt = Count_Active_Trains_On_Corridor(ci);
			if (cr.ServiceState == CorridorServiceState::InspectPending && active_cnt == 0 && cr.InspectTrainLocoID < 0) {
				ConsistPlan const insp = Plan_Inspection_Consist(Is_Tokyo_Theater(), cr.Def.Gauge);
				int const head = Pick_Loop_Start_Node(cr.Def);
				if (Spawn_Loop_Train(ci, insp, head, true, true)) {
					cr.NextDispatchTick = _State.TickCount + LOOP_RESPAWN_COOLDOWN_TICKS;
				} else {
					cr.NextDispatchTick = _State.TickCount + 5 * TICKS_PER_SEC;
				}
				continue;
			}
			int const target_cnt = (cr.ServiceState == CorridorServiceState::InspectPending) ? 1 : Loop_Train_Count(n);
			if (active_cnt < target_cnt) {
				ConsistPlan const plan = Choose_Consist_For_Corridor(cr.Def);
				int const base_start = Pick_Loop_Start_Node(cr.Def);
				int const head = (base_start + (active_cnt * n) / std::max(1, target_cnt)) % n;
				if (Spawn_Loop_Train(ci, plan, head, true)) {
					cr.NextDispatchTick = _State.TickCount + LOOP_RESPAWN_COOLDOWN_TICKS;
				} else {
					cr.NextDispatchTick = _State.TickCount + 5 * TICKS_PER_SEC;
				}
			}
			continue;
		}

		// Mainline dispatch: handle InspectPending (Doctor Yellow / gauge-pure JR inspection) first.
		if (cr.ServiceState == CorridorServiceState::InspectPending) {
			if (!Has_Active_Train_On_Corridor(ci) && cr.InspectTrainLocoID < 0) {
				ConsistPlan const insp = Plan_Inspection_Consist(Is_Tokyo_Theater(), cr.Def.Gauge);
				if (Dispatch_Mainline_Train(ci, insp, cr.NextForward, true)) {
					Schedule_Next_Mainline_Dispatch(cr);
				} else {
					cr.NextDispatchTick = _State.TickCount + 5 * TICKS_PER_SEC;
				}
			}
			continue;
		}

		// Covered depot stabling dispatch (StabledTrain -> Feeding) when ready.
		if (!Has_Active_Train_On_Corridor(ci)) {
			for (auto it = _State.Stabled.begin(); it != _State.Stabled.end(); ++it) {
				if (it->CorridorIdx != ci || _State.TickCount < it->ReadyTick) continue;
				ConsistPlan stabled_plan;
				stabled_plan.Style = it->Style;
				stabled_plan.Cars = it->PlannedCars;
				if (Dispatch_Mainline_Train(ci, stabled_plan, it->Forward, false)) {
					Schedule_Next_Mainline_Dispatch(cr);
					_State.Stabled.erase(it);
					break;
				}
			}
			if (Has_Active_Train_On_Corridor(ci)) {
				continue;
			}
		}

		// Mainline dispatch: master triggers symmetric partners simultaneously.
		if (cr.Def.SyncGroup >= 0 && cr.Def.SyncMaster != ci) {
			continue;
		}
		if (_State.TickCount < cr.NextDispatchTick || Has_Active_Train_On_Corridor(ci)) {
			continue;
		}

		ConsistPlan const plan = Choose_Consist_For_Corridor(cr.Def);
		bool const forward = cr.NextForward;
		bool const launched = Dispatch_Mainline_Train(ci, plan, forward, false);
		if (launched) {
			Schedule_Next_Mainline_Dispatch(cr);
			if (cr.Def.SyncGroup >= 0) {
				for (int sj = 0; sj < count; sj++) {
					if (sj == ci) continue;
					CorridorRuntime & slave = _State.Corridors[static_cast<std::size_t>(sj)];
					if (slave.Def.SyncGroup == cr.Def.SyncGroup && !slave.Suspended
						&& slave.ServiceState == CorridorServiceState::Normal
						&& !Has_Active_Train_On_Corridor(sj)) {
						bool const s_fwd = slave.Def.SyncReverse ? !forward : forward;
						Dispatch_Mainline_Train(sj, plan, s_fwd, false);
						slave.NextForward = !s_fwd;
						slave.NextDispatchTick = cr.NextDispatchTick;
					}
				}
			}
		} else {
			// Portal temporarily blocked: retry in 5 seconds.
			cr.NextDispatchTick = _State.TickCount + 5 * TICKS_PER_SEC;
		}
	}
}


void Tick_Train_Feed(ActiveTrainState & train, CorridorRuntime const & cr)
{
	if (train.Phase != TrainPhase::Feeding) {
		return;
	}
	int const total = static_cast<int>(train.PlannedCars.size());
	if (train.NextFeedIdx >= total) {
		train.Phase = TrainPhase::Cruising;
		return;
	}
	if (train.CarIDs.empty()) {
		train.Phase = TrainPhase::Inactive;
		return;
	}

	UnitClass * prev_car = Find_Unit_By_ID(train.CarIDs.back());
	if (prev_car == NULL) {
		train.Phase = TrainPhase::Cruising;
		return;
	}

	int const n = static_cast<int>(cr.Def.Nodes.size());
	int const start_idx = train.Forward ? 0 : (n - 1);
	int const next_idx = train.Forward ? 1 : (n - 2);
	Point const portal_pt = cr.Def.Nodes[static_cast<std::size_t>(start_idx)];
	Point const next_pt = cr.Def.Nodes[static_cast<std::size_t>(next_idx)];
	Cell const portal_cell(portal_pt.X, portal_pt.Y);
	if (!Cell_In_Map_Array(portal_cell)) {
		train.Phase = TrainPhase::Cruising;
		return;
	}

	Point const prev_pt{ prev_car->PositionCell.X, prev_car->PositionCell.Y };
	bool const portal_on_bridge = Is_Cell_On_Bridge_For_Corridor(cr.Def, start_idx);
	bool const occupied = Cell_Has_Track_Occupier(portal_cell, portal_on_bridge);
	if (!Can_Feed_Next_Car(portal_pt, prev_pt, occupied, train.NextFeedIdx, total)) {
		return;
	}

	bool const diagonal_portal = (portal_pt.X != next_pt.X) && (portal_pt.Y != next_pt.Y);
	int const min_gap_leptons = diagonal_portal ? 328 : 228;
	if (Distance(prev_car->Center_Coord(), Map[portal_cell].Cell_Coord()) < min_gap_leptons) {
		return;
	}

	int const heading = Heading_Between(portal_pt, next_pt);
	CarKind const kind = train.PlannedCars[static_cast<std::size_t>(train.NextFeedIdx)];
	// Use persisted train.Style across feeding (fixes R-15 Infer_Consist_Style loss!).
	UnitClass * car = Spawn_Car_On_Cell(kind, portal_cell, heading, portal_on_bridge, train.Style);
	if (car == NULL) {
		return;
	}

	prev_car->FollowingMe = car;
	car->IsFollowing = true;
	train.CarIDs.push_back(car->Fetch_ID());
	train.NextFeedIdx++;

	// Route newly coupled car directly to its offset slot at the consist's active corridor waypoint
	// (matching FootClass::Train_Route_Cars spacing) clamped to [EntryInnerIdx, ExitInnerIdx].
	UnitClass * loco = Find_Unit_By_ID(train.LocoID);
	int const car_slot = static_cast<int>(train.CarIDs.size()) - 1;
	int const car_target = Clamp_Feed_Target_Node(
		train.TargetNodeIdx, car_slot, train.Forward,
		cr.Def.EntryInnerIdx, cr.Def.ExitInnerIdx, n);
	Issue_Move_To_Node(car, cr.Def, car_target, train.Forward, start_idx, true);
	car->Set_Speed(loco != NULL ? loco->Speed : prev_car->Speed);

	if (train.NextFeedIdx >= total) {
		train.Phase = TrainPhase::Cruising;
	}
}


bool Is_Loco_On_Curve_Track(UnitClass const * loco)
{
	if (loco == NULL || loco->Locomotion == NULL) {
		return(false);
	}
	int const trk = loco->Locomotion->Get_Track_Number();
	return(trk >= 0 && trk < 64 && (trk / 8) != (trk % 8));
}


/// Posts grade-crossing warnings to BOTH UrbanDirector and legacy _ActiveWarningCrossings (T-02),
/// covering Feeding/Cruising/Exiting/Dwelling/Orphaned + dynamic consist tail + physical car cells.
void Post_Crossing_Warnings_For_Train(ActiveTrainState & train, CorridorRuntime const & cr, UnitClass * loco)
{
	CorridorDef const & def = cr.Def;
	int const n = static_cast<int>(def.Nodes.size());
	if (n <= 0 || def.Crossings.empty()) {
		return;
	}
	bool const is_loop = (def.Kind == CorridorKind::ClosedLoop);
	int const car_count = std::max(1, static_cast<int>(train.CarIDs.size()));
	int const step = train.Forward ? 1 : -1;

	auto heading_at = [&](int node_idx) -> int {
		int next = node_idx + step;
		if (is_loop) next = ((next % n) + n) % n;
		else next = std::clamp(next, 0, n - 1);
		if (next == node_idx) {
			int prev = std::clamp(node_idx - step, 0, n - 1);
			return(Heading_Between(def.Nodes[static_cast<std::size_t>(prev)], def.Nodes[static_cast<std::size_t>(node_idx)]));
		}
		return(Heading_Between(def.Nodes[static_cast<std::size_t>(node_idx)], def.Nodes[static_cast<std::size_t>(next)]));
	};

	for (int ci : def.Crossings) {
		int const sdist = Corridor_Signed_Distance(train.LocoNodeIdx, ci, n, is_loop, train.Forward);
		bool warn = Is_Crossing_In_Warning_Window(sdist, car_count);
		int effective_dist = std::max(0, sdist);

		// Also verify every physical car's actual cell so stretched/exiting/orphaned tails never clear early.
		if (!warn) {
			Point const xpt = def.Nodes[static_cast<std::size_t>(ci)];
			for (int cid : train.CarIDs) {
				UnitClass const * car = Find_Unit_By_ID(cid);
				if (car != NULL && Chebyshev(Point{ car->PositionCell.X, car->PositionCell.Y }, xpt) <= 1) {
					warn = true;
					effective_dist = 0;
					break;
				}
			}
		}

		if (warn) {
			Point const pt = def.Nodes[static_cast<std::size_t>(ci)];
			Cell const cc(pt.X, pt.Y);
			int const dir8 = heading_at(ci);
			_ActiveWarningCrossings.push_back(cc);
			UrbanDirector::Post_Crossing_Warning(cc, effective_dist, dir8, true);

			if (loco != NULL && train.Phase != TrainPhase::Orphaned && sdist > 0 && train.LastWarnedCrossingIdx != ci) {
				train.LastWarnedCrossingIdx = ci;
				Emit_Event(EventKind::Horn, loco->Center_Coord());
				// When UrbanDirector is active, Finalize_Crossings emits the unified crossing bell via Set_Crossing_Event_Sink.
				if (!UrbanDirector::Is_Active() && Cell_In_Map_Array(cc)) {
					Emit_Event(EventKind::CrossingBell, Map[cc].Cell_Coord());
				}
			}
		}
	}
}


void Try_Stable_Exiting_Train(ActiveTrainState const & train, CorridorRuntime & cr)
{
	if (cr.Def.Depots.empty() || train.UnderAttackSkipStop || train.IsInspectionRun || train.PlannedCars.empty()) {
		return;
	}
	if (Count_Stabled_Trains_On_Corridor(train.CorridorIdx) >= MAX_STABLED_PER_CORRIDOR) {
		return;
	}
	// Require at least one intact covered depot/terminal building on this corridor.
	int intact_depot_node = -1;
	for (DepotNode const & dn : cr.Def.Depots) {
		if (Find_Building_By_ID(dn.BuildingID) != NULL) {
			intact_depot_node = dn.NodeIdx;
			break;
		}
	}
	if (intact_depot_node < 0) {
		return;
	}
	StabledTrain st;
	st.CorridorIdx = train.CorridorIdx;
	st.DepotNodeIdx = intact_depot_node;
	st.Forward = !train.Forward;
	st.Style = train.Style;
	st.PlannedCars = train.PlannedCars;
	int const turnaround = Roll(DEPOT_STABLE_TURNAROUND_MIN_TICKS, DEPOT_STABLE_TURNAROUND_MAX_TICKS);
	st.ReadyTick = _State.TickCount
		+ Scale_Dispatch_Interval_Diurnal(turnaround, Effective_Rail_Density(), IonStormClass::Sim_Hour_Minutes());
	_State.Stabled.push_back(std::move(st));
}


void Tick_Train_Exiting(ActiveTrainState & train, CorridorRuntime & cr)
{
	int const n = static_cast<int>(cr.Def.Nodes.size());
	if (n <= 0) {
		train.CarIDs.clear();
		train.LocoID = -1;
		train.Phase = TrainPhase::Inactive;
		return;
	}

	int const exit_outer_idx = train.Forward ? (n - 1) : 0;
	Point const exit_pt = cr.Def.Nodes[static_cast<std::size_t>(exit_outer_idx)];
	Cell const exit_cell(exit_pt.X, exit_pt.Y);

	// Delete cars cleanly once they reach exit_outer_idx (or lose NavCom past LocalRect),
	// snapshotting IDs first so On_Unit_Removed re-entrancy never mutates the iterated vector.
	_ExitingSnapshotScratch = train.CarIDs;
	for (int id : _ExitingSnapshotScratch) {
		UnitClass * car = Find_Unit_By_ID(id);
		if (car == NULL) {
			continue;
		}
		Point const car_pt{ car->PositionCell.X, car->PositionCell.Y };
		bool const has_nav = (car->NavCom != NULL);
		bool const in_local = Map.In_Local_Radar(car->PositionCell);
		bool const in_radar = Map.In_Radar(car->PositionCell);
		if (Should_Delete_Exiting_Car(car_pt, exit_pt, has_nav, in_local, in_radar)) {
			car->Mark(MARK_UP);
			car->Delete_Me();
		}
	}

	// Rebuild surviving car list front to back and promote the next remaining car to lead cleanly.
	_ExitingAliveScratch.clear();
	for (int id : _ExitingSnapshotScratch) {
		if (Find_Unit_By_ID(id) != NULL) {
			_ExitingAliveScratch.push_back(id);
		}
	}
	train.CarIDs = _ExitingAliveScratch;
	if (train.CarIDs.empty()) {
		if (train.IsInspectionRun) {
			cr.InspectTrainLocoID = -1;
			if (!cr.Suspended && cr.ServiceState == CorridorServiceState::InspectPending) {
				cr.ServiceState = CorridorServiceState::Normal;
			}
		} else {
			Try_Stable_Exiting_Train(train, cr);
		}
		train.LocoID = -1;
		train.Phase = TrainPhase::Inactive;
		return;
	}

	// Ensure the leading surviving car and every trailing car drive all the way to exit_outer_idx.
	UnitClass * leader = Find_Unit_By_ID(train.CarIDs.front());
	if (leader != NULL) {
		train.LocoID = leader->Fetch_ID();
		train.LocoNodeIdx = Find_Nearest_Corridor_Node(cr.Def, leader->PositionCell, train.LocoNodeIdx);
		// Keep posting crossing warnings throughout Exiting phase + dynamic consist tail (T-02)!
		Post_Crossing_Warnings_For_Train(train, cr, leader);

		if (leader->IsFollowing) {
			leader->IsFollowing = false;
		}
		if (leader->NavCom == NULL || leader->NavCom->Destination_Coord().As_Cell() != exit_cell) {
			Issue_Move_To_Node(leader, cr.Def, exit_outer_idx, train.Forward, train.LocoNodeIdx, true);
		}
		if (leader->Class != NULL && leader->Class->IsPassive && leader->Speed < 0.8) {
			leader->Set_Speed(1.0);
		}
		UnitClass * prev = leader;
		for (std::size_t i = 1; i < train.CarIDs.size(); i++) {
			UnitClass * car = Find_Unit_By_ID(train.CarIDs[i]);
			if (car == NULL) {
				continue;
			}
			prev->FollowingMe = car;
			car->IsFollowing = true;
			if (car->NavCom == NULL || car->NavCom->Destination_Coord().As_Cell() != exit_cell) {
				int const hint = Find_Nearest_Corridor_Node(cr.Def, car->PositionCell, train.LocoNodeIdx);
				Issue_Move_To_Node(car, cr.Def, exit_outer_idx, train.Forward, hint, true);
			}
			if (car->Speed < leader->Speed) {
				car->Set_Speed(leader->Speed);
			}
			prev = car;
		}
		prev->FollowingMe = NULL;
	}
}


void Try_Station_Dwell(ActiveTrainState & train, CorridorRuntime const & cr, UnitClass * loco)
{
	if (train.Phase != TrainPhase::Cruising || train.UnderAttackSkipStop || train.IsInspectionRun
		|| train.IsYielding || train.HaltedForBridge || train.HaltedForSignal
		|| cr.Def.Stations.empty() || train.PlannedCars.empty() || loco == NULL) {
		return;
	}

	CarKind const lead_kind = train.PlannedCars[0];
	for (StationStop const & stop : cr.Def.Stations) {
		if (stop.NodeIdx == train.LastStationNodeIdx) {
			continue;
		}
		if (std::abs(train.LocoNodeIdx - stop.NodeIdx) > 1) {
			continue;
		}
		if (!Should_Dwell_At_Station(train.Style, lead_kind, stop.IsTerminal)) {
			continue;
		}
		// Never dwell if the consist tail would block a grade crossing!
		if (Tail_Blocks_Crossing(cr.Def, train.LocoNodeIdx, train.Forward, static_cast<int>(train.CarIDs.size()))) {
			continue;
		}
		Cell const scell(stop.StationCell.X, stop.StationCell.Y);
		// Skip stop when station sector is Hot or inside a military GF_BASE_CORE fence.
		if (UrbanDirector::Scene_Threat_State(scell) == UrbanDirectorMath::SceneThreatLevel::Hot) {
			train.LastStationNodeIdx = stop.NodeIdx;
			continue;
		}
		if ((UrbanDirector::Query_Geofence(scell).LayerBits & UrbanGeofence::GF_BASE_CORE) != 0u) {
			train.LastStationNodeIdx = stop.NodeIdx;
			continue;
		}

		train.Phase = TrainPhase::Dwelling;
		train.DwellTicks = Roll(STATION_DWELL_MIN_TICKS, STATION_DWELL_MAX_TICKS);
		train.LastStationNodeIdx = stop.NodeIdx;
		Halt_Train_Consist(train, loco);
		// Arrival braking sound (hassha departure melody fires at DwellTicks == STATION_DEPARTURE_CHIME_TICKS).
		Emit_Event(EventKind::Brake, loco->Center_Coord());

		int const passengers = std::clamp(static_cast<int>(train.CarIDs.size()) * 2, 2, 8);
		UrbanDirector::Post_Transit_Arrival(scell, passengers, 0u);
		return;
	}
}


void Tick_Train_Warnings_And_Policy(ActiveTrainState & train, CorridorRuntime & cr, UnitClass * loco)
{
	int const n = static_cast<int>(cr.Def.Nodes.size());
	bool const is_loop = (cr.Def.Kind == CorridorKind::ClosedLoop);

	// 1. Grade crossing warnings (both Option A and Option B).
	Post_Crossing_Warnings_For_Train(train, cr, loco);

	// 2. Local 3-aspect ABS block signaling & atomic X-crossing diamond reservation (D5 / Rule S4).
	int abs_hazard_dist = 999;
	int const abs_aspect = Evaluate_Train_Forward_ABS(train, cr, abs_hazard_dist);
	if (abs_aspect == ABS_ASPECT_RED) {
		// Avoid halting straddling a grade crossing while > 1 cell remains, but force hard halt at dist <= 1
		// so trains never blow into a contested X-crossing diamond or occupied block ahead.
		bool const blocks_xing = Tail_Blocks_Crossing(cr.Def, train.LocoNodeIdx, train.Forward, static_cast<int>(train.CarIDs.size()));
		bool const must_halt_now = (abs_hazard_dist <= 1) || !blocks_xing;
		if (!train.HaltedForSignal && must_halt_now) {
			train.HaltedForSignal = true;
			Halt_Train_Consist(train, loco);
			Emit_Event(EventKind::Brake, loco->Center_Coord());
		} else if (train.HaltedForSignal && loco->NavCom != NULL) {
			Halt_Train_Consist(train, loco);
		}
		if (train.HaltedForSignal) {
			return;
		}
	} else if (train.HaltedForSignal) {
		train.HaltedForSignal = false;
		if (!train.IsYielding && !train.HaltedForBridge && train.Phase != TrainPhase::Dwelling) {
			Issue_Consist_Move(train, cr.Def, loco, train.TargetNodeIdx);
		}
	}
	if (abs_aspect == ABS_ASPECT_AMBER && !train.IsYielding && !train.HaltedForBridge && train.Phase != TrainPhase::Dwelling) {
		// Smooth slow approach on Amber aspect.
		if (loco->Speed > 0.55) {
			loco->Set_Speed(0.55);
		}
	}

	// 2b. Smooth 4-cell braking curve approaching a dwell-eligible station, Red ABS/diamond, or broken bridge.
	if (!train.IsYielding && !train.HaltedForBridge && !train.HaltedForSignal && train.Phase != TrainPhase::Dwelling) {
		int nearest_stop_dist = 999;
		if (abs_hazard_dist >= 1 && abs_hazard_dist <= BRAKE_CURVE_CELLS) {
			nearest_stop_dist = std::min(nearest_stop_dist, abs_hazard_dist);
		}
		if (train.Phase == TrainPhase::Cruising && !train.UnderAttackSkipStop && !train.IsInspectionRun
			&& !cr.Def.Stations.empty() && !train.PlannedCars.empty()) {
			CarKind const lead_kind = train.PlannedCars[0];
			int const car_count = static_cast<int>(train.CarIDs.size());
			for (StationStop const & stop : cr.Def.Stations) {
				if (stop.NodeIdx == train.LastStationNodeIdx) continue;
				if (!Should_Dwell_At_Station(train.Style, lead_kind, stop.IsTerminal)) continue;
				int const dist = Corridor_Forward_Distance(train.LocoNodeIdx, stop.NodeIdx, n, is_loop, train.Forward);
				if (dist < 1 || dist > BRAKE_CURVE_CELLS || dist >= nearest_stop_dist) continue;
				if (Tail_Blocks_Crossing(cr.Def, stop.NodeIdx, train.Forward, car_count)) continue;
				Cell const scell(stop.StationCell.X, stop.StationCell.Y);
				if (UrbanDirector::Scene_Threat_State(scell) == UrbanDirectorMath::SceneThreatLevel::Hot) continue;
				if ((UrbanDirector::Query_Geofence(scell).LayerBits & UrbanGeofence::GF_BASE_CORE) != 0u) continue;
				nearest_stop_dist = dist;
			}
		}
		if (cr.ServiceState == CorridorServiceState::BridgeOut && !cr.Def.BridgeIndices.empty()) {
			for (int bi : cr.Def.BridgeIndices) {
				int const bdist = Corridor_Forward_Distance(train.LocoNodeIdx, bi, n, is_loop, train.Forward);
				if (bdist >= 1 && bdist <= BRAKE_CURVE_CELLS && bdist < nearest_stop_dist) {
					Point const bpt = cr.Def.Nodes[static_cast<std::size_t>(bi)];
					if (!Is_Rail_Bridge_Cell_Intact(Cell(bpt.X, bpt.Y))) {
						nearest_stop_dist = bdist;
					}
				}
			}
		}
		if (nearest_stop_dist >= 1 && nearest_stop_dist <= BRAKE_CURVE_CELLS) {
			double const cap = Approach_Brake_Speed_Cap(nearest_stop_dist);
			if (loco->Speed > cap) {
				if (nearest_stop_dist == 3 && loco->Speed >= 0.45) {
					Emit_Event(EventKind::Brake, loco->Center_Coord());
				}
				loco->Set_Speed(cap);
				for (std::size_t ci = 1; ci < train.CarIDs.size(); ++ci) {
					UnitClass * car = Find_Unit_By_ID(train.CarIDs[ci]);
					if (car != NULL && car->Speed > cap) {
						car->Set_Speed(cap);
					}
				}
			}
		}
	}

	// 3. Upstream station/depot hold when corridor is disrupted (never halt straddling a grade crossing).
	if (cr.ServiceState == CorridorServiceState::HoldDisrupted && !train.UnderAttackSkipStop && !train.IsInspectionRun) {
		if (!train.HaltedForSignal
			&& !Tail_Blocks_Crossing(cr.Def, train.LocoNodeIdx, train.Forward, static_cast<int>(train.CarIDs.size()))) {
			for (StationStop const & st : cr.Def.Stations) {
				if (std::abs(train.LocoNodeIdx - st.NodeIdx) <= 1) {
					train.HaltedForSignal = true;
					Halt_Train_Consist(train, loco);
					return;
				}
			}
		}
	}

	// 2. Option B (BrakeForHeavy): lookahead 1..3 cells ahead and yield for non-crushable heavy units/buildings.
	if (_State.Policy == CollisionPolicy::BrakeForHeavy && train.Phase != TrainPhase::Dwelling) {
		bool blocked = false;
		Cell blocker_cell = CELL_NONE;
		bool blocker_on_bridge = false;
		ObjectClass * blocker_obj = nullptr;
		int const step = train.Forward ? 1 : -1;
		for (int k = 1; k <= BRAKE_LOOKAHEAD_CELLS; k++) {
			int idx = train.LocoNodeIdx + k * step;
			if (is_loop) {
				idx = ((idx % n) + n) % n;
			} else if (idx < 0 || idx >= n) {
				break;
			}
			Point const prev_pt = cr.Def.Nodes[static_cast<std::size_t>(k == 1 ? train.LocoNodeIdx : ((idx - step + n) % n))];
			Point const pt = cr.Def.Nodes[static_cast<std::size_t>(idx)];
			if (Chebyshev(prev_pt, pt) > 1) {
				break;		// Tunnel jump ahead.
			}
			Cell const c(pt.X, pt.Y);
			bool const on_br = Is_Cell_On_Bridge_For_Corridor(cr.Def, idx);
			if (Has_Heavy_Blocker_At(loco, c, on_br, &blocker_obj)) {
				blocked = true;
				blocker_cell = c;
				blocker_on_bridge = on_br;
				break;
			}
		}

		if (blocked) {
			if (!train.IsYielding) {
				train.IsYielding = true;
				train.YieldTicks = 0;
				train.YieldHornCount = 0;
				Halt_Train_Consist(train, loco);
				Emit_Event(EventKind::Brake, loco->Center_Coord());
			} else if (loco->NavCom != NULL) {
				Halt_Train_Consist(train, loco);
			}

			// Lockstep-deterministic unseen retirement check (only when off playable LocalRect).
			bool const can_retire_unseen = !Map.In_Local_Radar(loco->PositionCell);
			YieldAction const action = Evaluate_Yield_Escalation(train.YieldTicks, train.YieldHornCount, can_retire_unseen);
			train.YieldTicks++;

			switch (action) {
				case YieldAction::PoliteHoldHorn:
					Emit_Event(EventKind::Horn, loco->Center_Coord());
					break;
				case YieldAction::ScatterNudge:
					if (blocker_cell != CELL_NONE && Cell_In_Map_Array(blocker_cell)) {
						Map[blocker_cell].Incoming(COORD_NONE, true, false, blocker_on_bridge);
					}
					break;
				case YieldAction::BumperPush:
					Emit_Event(EventKind::Horn, loco->Center_Coord());
					if (blocker_cell != CELL_NONE && Cell_In_Map_Array(blocker_cell)) {
						Map[blocker_cell].Incoming(COORD_NONE, true, false, blocker_on_bridge);
					}
					if (blocker_obj != NULL && blocker_obj->IsActive && !blocker_obj->IsInLimbo
						&& !Cheats::Spares(blocker_obj) && !Is_Stealthed_Object(blocker_obj)) {
						int dmg = YIELD_BUMPER_DAMAGE;
						blocker_obj->Take_Damage(dmg, 0, Rule->C4Warhead, NULL, false, true);
					}
					break;
				case YieldAction::RetireClean:
					Retire_Train_Consist(train);
					return;
				case YieldAction::PoliteHold:
				default:
					break;
			}
			return;
		}

		if (train.IsYielding) {
			train.IsYielding = false;
			train.BrakeHornTimer = 0;
			train.YieldTicks = 0;
			train.YieldHornCount = 0;
			if (!train.HaltedForBridge && !train.HaltedForSignal) {
				Issue_Consist_Move(train, cr.Def, loco, train.TargetNodeIdx);
			}
		}
	}

	// 3. Nudge idle crushable units 1..8 cells ahead along the corridor (runs every 3 ticks).
	if ((_State.TickCount % 3) == 0 && !train.IsYielding && !train.HaltedForBridge && !train.HaltedForSignal && train.Phase != TrainPhase::Dwelling) {
		int const step = train.Forward ? 1 : -1;
		for (int k = NUDGE_AHEAD_MIN_CELLS; k <= NUDGE_AHEAD_MAX_CELLS; k++) {
			int idx = train.LocoNodeIdx + k * step;
			if (is_loop) {
				idx = ((idx % n) + n) % n;
			} else if (idx < 0 || idx >= n) {
				break;
			}
			Point const prev_pt = cr.Def.Nodes[static_cast<std::size_t>(k == 1 ? train.LocoNodeIdx : ((idx - step + n) % n))];
			Point const pt = cr.Def.Nodes[static_cast<std::size_t>(idx)];
			if (Chebyshev(prev_pt, pt) > 1) {
				break;		// Tunnel jump ahead.
			}
			Cell const c(pt.X, pt.Y);
			if (!Cell_In_Map_Array(c)) continue;
			bool const on_bridge = Is_Cell_On_Bridge_For_Corridor(cr.Def, idx);
			ObjectClass * occ = Map[c].Cell_Occupier(on_bridge);
			bool has_nudgeable = false;
			while (occ != NULL) {
				ObstacleProbe probe;
				probe.HasOccupier = true;
				probe.IsOwnCar = Is_Own_Train_Car(loco, occ);
				probe.IsCrushable = occ->Class_Of() != NULL && occ->Class_Of()->IsCrushable;
				probe.IsGroundCover = Is_Ground_Cover(occ);
				probe.IsSpared = Cheats::Spares(occ);
				probe.DistanceCells = k;
				probe.IsCloakedOrStealthed = Is_Stealthed_Object(occ);
				if (Evaluate_Collision(_State.Policy, probe) == CollisionAction::NudgeClear) {
					has_nudgeable = true;
					break;
				}
				occ = occ->Next;
			}
			if (has_nudgeable) {
				Map[c].Incoming(COORD_NONE, true, false, on_bridge);
			}
		}
	}
}


void Tick_Active_Trains(void)
{
	_ActiveWarningCrossings.clear();

	for (ActiveTrainState & train : _State.Trains) {
		if (train.Phase == TrainPhase::Inactive) {
			continue;
		}
		if (train.CorridorIdx < 0 || train.CorridorIdx >= static_cast<int>(_State.Corridors.size())) {
			train.Phase = TrainPhase::Inactive;
			continue;
		}
		CorridorRuntime & cr = _State.Corridors[static_cast<std::size_t>(train.CorridorIdx)];

		if (train.Phase == TrainPhase::Orphaned) {
			// Prune cars destroyed by players during the grace window.
			train.CarIDs.erase(
				std::remove_if(train.CarIDs.begin(), train.CarIDs.end(), [](int id) { return(Find_Unit_By_ID(id) == NULL); }),
				train.CarIDs.end());
			if (train.CarIDs.empty()) {
				train.Phase = TrainPhase::Inactive;
				continue;
			}
			// Keep grade-crossing warnings active while orphaned wreckage occupies a crossing (T-02).
			Post_Crossing_Warnings_For_Train(train, cr, NULL);
			if (Advance_Stranded_Timer(train.OrphanTimer, 1)) {
				Retire_Train_Consist(train);
			}
			continue;
		}

		if (train.Phase == TrainPhase::Exiting) {
			Tick_Train_Exiting(train, cr);
			continue;
		}

		UnitClass * loco = Find_Unit_By_ID(train.LocoID);
		if (loco == NULL) {
			// Locomotive disappeared unexpectedly; transition any surviving cars to orphan cleanup.
			train.CarIDs.erase(
				std::remove_if(train.CarIDs.begin(), train.CarIDs.end(), [](int id) { return(Find_Unit_By_ID(id) == NULL); }),
				train.CarIDs.end());
			if (train.CarIDs.empty()) {
				train.Phase = TrainPhase::Inactive;
			} else {
				train.Phase = TrainPhase::Orphaned;
				train.LocoID = -1;
				train.OrphanTimer = Orphan_Grace_For_Cars(train.CorridorIdx, train.CarIDs);
			}
			continue;
		}

		// Update locomotive position along the corridor.
		train.LocoNodeIdx = Find_Nearest_Corridor_Node(cr.Def, loco->PositionCell, train.LocoNodeIdx);

		// Station dwell handling (emit authentic Japanese hassha departure chime at DwellTicks == 20).
		if (train.Phase == TrainPhase::Dwelling) {
			Post_Crossing_Warnings_For_Train(train, cr, loco);
			if (train.UnderAttackSkipStop || train.DwellTicks <= 1) {
				train.DwellTicks = 0;
				train.Phase = TrainPhase::Cruising;
				if (!train.HaltedForBridge && !train.HaltedForSignal) {
					Issue_Consist_Move(train, cr.Def, loco, train.TargetNodeIdx);
				}
			} else {
				if (Should_Emit_Departure_Chime(train.DwellTicks)) {
					Emit_Event(EventKind::StationChime, loco->Center_Coord());
				}
				train.DwellTicks--;
				if (loco->NavCom != NULL) {
					Halt_Train_Consist(train, loco);
				}
				continue;
			}
		}

		Point const cur_cell{ loco->PositionCell.X, loco->PositionCell.Y };
		if (cur_cell == train.LastLocoCell) {
			train.StuckTicks++;
		} else {
			train.LastLocoCell = cur_cell;
			train.StuckTicks = 0;
		}

		// Loop inspection completion: clear InspectPending once inspection train completes half a loop cleanly.
		if (train.IsInspectionRun && cr.Def.Kind == CorridorKind::ClosedLoop
			&& cr.ServiceState == CorridorServiceState::InspectPending && train.StuckTicks == 0) {
			if (train.LoopWaypointSlot >= 2) {
				cr.ServiceState = CorridorServiceState::Normal;
				cr.InspectTrainLocoID = -1;
				train.IsInspectionRun = false;
			}
		}

		// Feed remaining trailing cars through the entry portal if still feeding.
		if (train.Phase == TrainPhase::Feeding && !train.IsYielding && !train.HaltedForBridge && !train.HaltedForSignal) {
			Tick_Train_Feed(train, cr);
		}

		// Check station dwell arrival (commuters at stations/terminals, express at TKTERM only).
		Try_Station_Dwell(train, cr, loco);
		if (train.Phase == TrainPhase::Dwelling) {
			continue;
		}

		// Advance waypoints before hitting SlowdownDistance.
		if (!train.IsYielding && !train.HaltedForBridge && !train.HaltedForSignal) {
			int const n = static_cast<int>(cr.Def.Nodes.size());
			bool const mid_curve = Is_Loco_On_Curve_Track(loco);
			if (cr.Def.Kind == CorridorKind::ClosedLoop) {
				int const rem = Corridor_Forward_Distance(train.LocoNodeIdx, train.TargetNodeIdx, n, true, train.Forward);
				int const next_slot = Advance_Loop_Waypoint(train.LoopWaypointSlot, train.LocoNodeIdx, cr.Def.LoopWaypoints, n, train.Forward);
				int const wp_node = cr.Def.LoopWaypoints[static_cast<std::size_t>(next_slot)];
				int const next_target = Next_Loop_Waypoint_Target(train.LocoNodeIdx, wp_node, n, train.Forward);
				bool const need_advance = (next_slot != train.LoopWaypointSlot)
					|| (rem >= 0 && rem <= LOOP_WAYPOINT_ADVANCE_CELLS && next_target != train.TargetNodeIdx)
					|| (loco->NavCom == NULL);
				if (need_advance && !Should_Defer_Mid_Curve_Replan(mid_curve, loco->NavCom != NULL, rem)) {
					train.LoopWaypointSlot = next_slot;
					train.TargetNodeIdx = next_target;
					Issue_Consist_Move(train, cr.Def, loco, next_target);
				}
			} else {
				if (Should_Switch_To_Exit(train.LocoNodeIdx, cr.Def.EntryInnerIdx, cr.Def.ExitInnerIdx, train.Forward)) {
					// Short-mainline guard (R-12): finish feeding any remaining cars if portal is still open,
					// otherwise smoothly transition to Exiting.
					int const exit_outer_idx = train.Forward ? (n - 1) : 0;
					train.Phase = TrainPhase::Exiting;
					train.TargetNodeIdx = exit_outer_idx;
					Tick_Train_Exiting(train, cr);
					continue;
				} else {
					int const rem = Corridor_Forward_Distance(train.LocoNodeIdx, train.TargetNodeIdx, n, false, train.Forward);
					if ((rem < 0 || rem <= MAINLINE_WAYPOINT_ADVANCE_CELLS || loco->NavCom == NULL)
						&& !Should_Defer_Mid_Curve_Replan(mid_curve, loco->NavCom != NULL, rem)) {
						int const next_target = Next_Mainline_Waypoint(train.LocoNodeIdx, cr.Def.EntryInnerIdx, cr.Def.ExitInnerIdx, train.Forward);
						if (next_target != train.TargetNodeIdx || loco->NavCom == NULL) {
							train.TargetNodeIdx = next_target;
							Issue_Consist_Move(train, cr.Def, loco, next_target);
						}
					}
				}
			}
		}

		// Trailing-car tunnel-exit / decouple guard: if any rear car cleared a tube or lost NavCom while
		// the consist is actively underway, re-route it immediately along the corridor so it never stalls.
		if (!train.IsYielding && !train.HaltedForBridge && !train.HaltedForSignal && train.CarIDs.size() > 1u) {
			int const n = static_cast<int>(cr.Def.Nodes.size());
			int const step = train.Forward ? 1 : -1;
			bool const is_loop = (cr.Def.Kind == CorridorKind::ClosedLoop);
			for (std::size_t slot = 1; slot < train.CarIDs.size(); ++slot) {
				UnitClass * car = Find_Unit_By_ID(train.CarIDs[slot]);
				if (car == NULL || !car->IsActive || car->IsInLimbo || car->CurrentTube >= TUBE_FIRST) {
					continue;
				}
				if (car->NavCom != NULL) {
					continue;
				}
				int const raw_hint = is_loop
					? (((train.LocoNodeIdx - static_cast<int>(slot) * step) % n + n) % n)
					: std::clamp(train.LocoNodeIdx - static_cast<int>(slot) * step, 0, n - 1);
				int const car_node = Find_Nearest_Corridor_Node(cr.Def, car->PositionCell, raw_hint);
				int car_target = is_loop
					? (((train.TargetNodeIdx - static_cast<int>(slot) * step) % n + n) % n)
					: Clamp_Feed_Target_Node(train.TargetNodeIdx, static_cast<int>(slot), train.Forward, cr.Def.EntryInnerIdx, cr.Def.ExitInnerIdx, n);
				if (Corridor_Forward_Distance(car_node, car_target, n, is_loop, train.Forward) <= 0) {
					car_target = train.TargetNodeIdx;
				}
				if (!Route_Unit_Directly_Along_Corridor(car, cr.Def, car_target, train.Forward, car_node)) {
					Issue_Move_To_Node(car, cr.Def, car_target, train.Forward, car_node, false);
				}
			}
		}

		// Grade crossing warnings, Option B braking, and Option A / crushable nudging.
		Tick_Train_Warnings_And_Policy(train, cr, loco);
		if (train.Phase == TrainPhase::Inactive) {
			continue;
		}

		// Safety recovery: if a locomotive is permanently stuck (not yielding / not halted for bridge) for 90s, re-issue or clear.
		if (!train.IsYielding && !train.HaltedForBridge && !train.HaltedForSignal && train.StuckTicks >= 90 * TICKS_PER_SEC) {
			train.StuckTicks = 0;
			Issue_Consist_Move(train, cr.Def, loco, train.TargetNodeIdx);
		}
	}

	// Compact inactive train entries.
	_State.Trains.erase(
		std::remove_if(_State.Trains.begin(), _State.Trains.end(), [](ActiveTrainState const & t) {
			return(t.Phase == TrainPhase::Inactive);
		}),
		_State.Trains.end());
}


void Tick_Orphans(void)
{
	for (OrphanGroup & og : _State.Orphans) {
		og.CarIDs.erase(
			std::remove_if(og.CarIDs.begin(), og.CarIDs.end(), [](int id) { return(Find_Unit_By_ID(id) == NULL); }),
			og.CarIDs.end());
		if (og.CarIDs.empty()) {
			continue;
		}

		// Keep crossing warning active if any orphaned car sits on a grade crossing (T-02).
		if (og.CorridorIdx >= 0 && og.CorridorIdx < static_cast<int>(_State.Corridors.size())) {
			CorridorDef const & def = _State.Corridors[static_cast<std::size_t>(og.CorridorIdx)].Def;
			for (int cid : og.CarIDs) {
				UnitClass const * car = Find_Unit_By_ID(cid);
				if (car == NULL) continue;
				Point const cp{ car->PositionCell.X, car->PositionCell.Y };
				for (int ci : def.Crossings) {
					Point const xpt = def.Nodes[static_cast<std::size_t>(ci)];
					if (Chebyshev(cp, xpt) <= 1) {
						Cell const cc(xpt.X, xpt.Y);
						_ActiveWarningCrossings.push_back(cc);
						UrbanDirector::Post_Crossing_Warning(cc, 0, 0, true);
					}
				}
			}
		}

		if (Advance_Stranded_Timer(og.RemainingTicks, 1)) {
			for (int id : og.CarIDs) {
				UnitClass * car = Find_Unit_By_ID(id);
				if (car != NULL) {
					car->Mark(MARK_UP);
					car->Delete_Me();
				}
			}
			og.CarIDs.clear();
		}
	}
	_State.Orphans.erase(
		std::remove_if(_State.Orphans.begin(), _State.Orphans.end(), [](OrphanGroup const & og) {
			return(og.CarIDs.empty());
		}),
		_State.Orphans.end());
}


bool Corridor_Has_Preplaced_Train(CorridorDef const & def)
{
	for (int ui = 0; ui < Units.Count(); ui++) {
		UnitClass const * u = Units[ui];
		if (u == NULL || !u->IsActive || u->IsInLimbo || u->Class == NULL || !u->Class->IsTrain) {
			continue;
		}
		Point const up{ u->PositionCell.X, u->PositionCell.Y };
		for (Point const & pt : def.Nodes) {
			if (Chebyshev(up, pt) <= 1) {
				return(true);
			}
		}
	}
	return(false);
}


/// Checks [RailTraffic] ExcludeCorridorWaypoints and TeamTypes[] IsTrain reinforcement origins (S-02).
bool Corridor_Excluded_By_Overrides_Or_Teams(CorridorDef const & def)
{
	if (Scen == NULL) {
		return(false);
	}
	auto corridor_near = [&](Cell const & wp_cell, int radius) -> bool {
		if (wp_cell == CELL_NONE || wp_cell == Cell(0, 0)) {
			return(false);
		}
		Point const wp{ wp_cell.X, wp_cell.Y };
		for (Point const & pt : def.Nodes) {
			if (Chebyshev(wp, pt) <= radius) {
				return(true);
			}
		}
		return(false);
	};

	auto const & ovr = UrbanDirector::Scenario_Overrides();
	for (uint8_t i = 0u; i < ovr.ExcludeWaypointCount; ++i) {
		int16_t const wp_id = ovr.ExcludeCorridorWaypoints[i];
		if (wp_id >= 0 && Scen->Is_Valid_Waypoint(static_cast<WAYPOINT>(wp_id))) {
			if (corridor_near(Scen->Get_Waypoint_Cell(static_cast<WAYPOINT>(wp_id)), 2)) {
				return(true);
			}
		}
	}

	// Scan TeamTypes[] for scripted IsTrain reinforcement teams to prevent head-on collisions (S-02).
	for (int ti = 0; ti < TeamTypes.Count(); ++ti) {
		TeamTypeClass const * tt = TeamTypes[ti];
		if (tt == NULL || tt->TaskForce == NULL) continue;
		bool has_train = false;
		for (int mi = 0; mi < tt->TaskForce->ClassCount && mi < MAX_TEAM_CLASSCOUNT; ++mi) {
			TechnoTypeClass const * tc = tt->TaskForce->Members[mi].Class;
			if (tc != NULL && tc->Fetch_RTTI() == RTTI_UNITTYPE && static_cast<UnitTypeClass const *>(tc)->IsTrain) {
				has_train = true;
				break;
			}
		}
		if (!has_train) continue;
		Cell const origin = tt->Get_Origin();
		if (corridor_near(origin, 3)) {
			return(true);
		}
	}
	return(false);
}

} // namespace


void RailTraffic::Reset_Rules(void)
{
	_RulesBrakeForHeavy = false;
}


void RailTraffic::Read_Rules(CCINIClass const & ini)
{
	if (ini.Is_Present("RailTraffic", "BrakeForHeavy")) {
		_RulesBrakeForHeavy = ini.Get_Bool("RailTraffic", "BrakeForHeavy", _RulesBrakeForHeavy);
	}
}


void RailTraffic::Read_Theater(CCINIClass const & ini)
{
	if (ini.Is_Present("RailTraffic", "BrakeForHeavy")) {
		_TheaterBrakeForHeavy = ini.Get_Bool("RailTraffic", "BrakeForHeavy", false) ? 1 : 0;
	} else {
		_TheaterBrakeForHeavy = -1;
	}
}


void RailTraffic::Read_Map(CCINIClass const & ini)
{
	if (ini.Is_Present("RailTraffic", "BrakeForHeavy")) {
		_MapBrakeForHeavy = ini.Get_Bool("RailTraffic", "BrakeForHeavy", false) ? 1 : 0;
	}
}


void RailTraffic::Reset(void)
{
	_TheaterBrakeForHeavy = -1;
	_MapBrakeForHeavy = -1;
	_State = DirectorState{};
	_Rng = Random2Class(0u);
	_BlockOccupancy.clear();
	_DiamondClaims.clear();
	_BridgeIntactScratch.clear();
	_ExitingSnapshotScratch.clear();
	_ExitingAliveScratch.clear();
	_StaticHazardNodesScratch.clear();
	_ActiveWarningCrossings.clear();
}


void RailTraffic::Init(void)
{
	_State = DirectorState{};
	_BlockOccupancy.clear();
	_DiamondClaims.clear();
	_ActiveWarningCrossings.clear();

	if (!Is_Eligible_Match()) {
		return;
	}
	if (Neutral_House() == NULL || Unit_Type_For(CarKind::Locomotive) == NULL) {
		DebugString("[RAILTRAFFIC] skipped: Neutral house or LOCOMOTIVE type absent\n");
		return;
	}

	RailNetwork::Graph3D graph;
	GroundRail::Build_Map_Graph(graph);
	std::vector<CorridorDef> corridors = Discover_Corridors(graph);
	if (corridors.empty()) {
		return;
	}

	std::vector<CorridorDef> available;
	std::vector<int> old_to_new(corridors.size(), -1);
	int skipped_corridors = 0;
	for (std::size_t i = 0; i < corridors.size(); i++) {
		if (Corridor_Has_Preplaced_Train(corridors[i]) || Corridor_Excluded_By_Overrides_Or_Teams(corridors[i])) {
			skipped_corridors++;
			continue;
		}
		old_to_new[i] = static_cast<int>(available.size());
		available.push_back(std::move(corridors[i]));
	}
	if (skipped_corridors > 0) {
		std::unordered_map<int, int> group_counts;
		for (CorridorDef & def : available) {
			if (def.SyncGroup >= 0) {
				if (def.SyncMaster < 0 || def.SyncMaster >= static_cast<int>(old_to_new.size())
					|| old_to_new[static_cast<std::size_t>(def.SyncMaster)] < 0) {
					def.SyncGroup = -1;
					def.SyncMaster = -1;
				} else {
					def.SyncMaster = old_to_new[static_cast<std::size_t>(def.SyncMaster)];
					group_counts[def.SyncGroup]++;
				}
			}
		}
		for (CorridorDef & def : available) {
			if (def.SyncGroup >= 0 && group_counts[def.SyncGroup] < 2) {
				def.SyncGroup = -1;
				def.SyncMaster = -1;
			}
		}
		if (available.empty()) {
			DebugString("[RAILTRAFFIC] skipped: all corridors excluded or host scripted trains\n");
			return;
		}
		DebugString("[RAILTRAFFIC] skipped %d excluded/scripted corridor(s)\n", skipped_corridors);
	}
	corridors = std::move(available);

	auto const & ovr = UrbanDirector::Scenario_Overrides();
	int const map_brake_override = (ovr.BrakeForHeavy >= 0) ? static_cast<int>(ovr.BrakeForHeavy) : _MapBrakeForHeavy;

	_Rng = Random2Class(static_cast<unsigned int>(Seed) ^ RNG_SEED_SALT);
	_State.Active = true;
	_State.Policy = Resolve_Collision_Policy(_RulesBrakeForHeavy, _TheaterBrakeForHeavy, map_brake_override, Is_Tokyo_Theater());
	_State.TickCount = 0;
	_State.CratesDropped = 0;
	_State.CrateCap = Compute_Crate_Cap(Count_Active_Players());

	int const density = Effective_Rail_Density();
	_State.Corridors.reserve(corridors.size());
	for (CorridorDef & def : corridors) {
		CorridorRuntime cr;
		cr.Def = std::move(def);
		cr.Suspended = false;
		cr.ServiceState = CorridorServiceState::Normal;
		cr.DisruptionTicks = 0;
		cr.InspectTrainLocoID = -1;
		cr.NextForward = (Roll(0, 1) == 0);
		if (cr.Def.Kind == CorridorKind::ClosedLoop) {
			cr.NextDispatchTick = LOOP_START_DELAY_TICKS;
		} else {
			int const first_delay = Roll(FIRST_ARRIVAL_MIN_TICKS, FIRST_ARRIVAL_MAX_TICKS);
			cr.NextDispatchTick = Scale_Dispatch_Interval_Diurnal(first_delay, density, IonStormClass::Sim_Hour_Minutes());
		}
		_State.Corridors.push_back(std::move(cr));
	}

	// Synchronize initial dispatch timers across symmetric corridor groups.
	for (std::size_t i = 0; i < _State.Corridors.size(); i++) {
		CorridorRuntime & cr = _State.Corridors[i];
		if (cr.Def.SyncGroup >= 0 && cr.Def.SyncMaster >= 0 && cr.Def.SyncMaster != static_cast<int>(i)) {
			CorridorRuntime const & master = _State.Corridors[static_cast<std::size_t>(cr.Def.SyncMaster)];
			cr.NextDispatchTick = master.NextDispatchTick;
			cr.NextForward = cr.Def.SyncReverse ? !master.NextForward : master.NextForward;
		}
	}

	Rebuild_Corridor_Caches();

	DebugString("[RAILTRAFFIC] initialized: %d corridor(s), policy=%s, crate_cap=%d\n",
		(int)_State.Corridors.size(),
		_State.Policy == CollisionPolicy::BrakeForHeavy ? "BrakeForHeavy" : "Crush",
		_State.CrateCap);
}


void RailTraffic::Post_Load(void)
{
	_ActiveWarningCrossings.clear();
	_DiamondClaims.clear();
	if (!_State.Active) {
		_BlockOccupancy.clear();
		return;
	}
	Rebuild_Corridor_Caches();
	Rebuild_Block_Occupancy_And_Diamonds();
}


std::function<void()> RailTraffic::Keep(void)
{
	auto restore = Keep_State(_State, _Rng, _RulesBrakeForHeavy, _TheaterBrakeForHeavy, _MapBrakeForHeavy);
	return [restore = std::move(restore)]() {
		restore();
		_ActiveWarningCrossings.clear();
		_DiamondClaims.clear();
		if (_State.Active) {
			Rebuild_Corridor_Caches();
			Rebuild_Block_Occupancy_And_Diamonds();
		} else {
			_BlockOccupancy.clear();
		}
	};
}


void RailTraffic::Tick(void)
{
	if (!_State.Active || !Is_Eligible_Match()) {
		return;
	}
	_State.TickCount++;

	if ((_State.TickCount % BRIDGE_CHECK_INTERVAL_TICKS) == 0) {
		Tick_Bridge_Health();
	}
	Tick_Service_Recovery();
	Rebuild_Block_Occupancy_And_Diamonds();
	Tick_Dispatches();
	Tick_Active_Trains();
	Tick_Orphans();
}


bool RailTraffic::Should_Brake_For_Heavy(UnitClass const * loco, Cell const & next_cell, bool is_bridge)
{
	if (!_State.Active || _State.Policy != CollisionPolicy::BrakeForHeavy || loco == NULL) {
		return(false);
	}
	int const lid = loco->Fetch_ID();
	ActiveTrainState * owner = nullptr;
	for (ActiveTrainState & t : _State.Trains) {
		if (t.Phase != TrainPhase::Inactive && t.LocoID == lid) {
			owner = &t;
			break;
		}
	}
	if (owner == nullptr) {
		return(false);
	}
	if (!Has_Heavy_Blocker_At(loco, next_cell, is_bridge)) {
		return(false);
	}
	if (!owner->IsYielding) {
		owner->IsYielding = true;
		owner->YieldTicks = 1;		// Tick-0 brake + 1st polite horn just emitted; next Tick evaluates tick 1.
		owner->YieldHornCount = 1;
		owner->BrakeHornTimer = BRAKE_HORN_INTERVAL_TICKS;
		Emit_Event(EventKind::Brake, loco->Center_Coord());
		Emit_Event(EventKind::Horn, loco->Center_Coord());
	}
	Halt_Train_Consist(*owner, const_cast<UnitClass *>(loco));
	return(true);
}


bool RailTraffic::Should_Avoid_Crush_Damage(UnitClass const * train, TechnoClass const * victim)
{
	if (!_State.Active || _State.Policy != CollisionPolicy::BrakeForHeavy
		|| train == NULL || victim == NULL || train->Class == NULL || !train->Class->IsTrain) {
		return(false);
	}
	bool const stealthed = (victim->Cloak != UNCLOAKED || victim->Is_Using_Stealth());
	bool is_non_crushable_veh = false;
	bool is_mcv_or_harv = false;
	if (victim->RTTI == RTTI_UNIT) {
		UnitTypeClass const * vt = static_cast<UnitClass const *>(victim)->Class;
		if (vt != NULL) {
			is_non_crushable_veh = !vt->IsCrushable;
			is_mcv_or_harv = vt->IsToHarvest || vt->IsToVeinHarvest || (vt->DeploysInto != NULL);
		}
	} else if (victim->Class_Of() != NULL && !victim->Class_Of()->IsCrushable) {
		is_non_crushable_veh = true;
	}
	return(Should_Avoid_Crush_Damage_Policy(_State.Active, _State.Policy, stealthed, is_non_crushable_veh, is_mcv_or_harv));
}


bool RailTraffic::Is_Consist_Tail_Car(int unit_id)
{
	return(Is_Consist_Tail_Car_In_State(_State, unit_id));
}


bool RailTraffic::Allow_Cargo_Crate(UnitClass const * car)
{
	if (!_State.Active || !Is_Eligible_Match() || car == NULL) {
		return(false);
	}
	int const cid = car->Fetch_ID();
	bool owned = false;
	for (ActiveTrainState const & t : _State.Trains) {
		if (t.Phase == TrainPhase::Inactive) continue;
		if (std::find(t.CarIDs.begin(), t.CarIDs.end(), cid) != t.CarIDs.end()) {
			owned = true;
			break;
		}
	}
	if (!owned) {
		for (OrphanGroup const & og : _State.Orphans) {
			if (std::find(og.CarIDs.begin(), og.CarIDs.end(), cid) != og.CarIDs.end()) {
				owned = true;
				break;
			}
		}
	}
	return(Try_Consume_Crate_Quota(owned, Session.Options.Goodies, _State.CratesDropped, _State.CrateCap));
}


bool RailTraffic::Is_Managed_Unit(int unit_id)
{
	if (!_State.Active || unit_id < 0) return(false);
	for (ActiveTrainState const & t : _State.Trains) {
		if (t.Phase != TrainPhase::Inactive
			&& (t.LocoID == unit_id || std::find(t.CarIDs.begin(), t.CarIDs.end(), unit_id) != t.CarIDs.end())) {
			return(true);
		}
	}
	for (OrphanGroup const & og : _State.Orphans) {
		if (std::find(og.CarIDs.begin(), og.CarIDs.end(), unit_id) != og.CarIDs.end()) {
			return(true);
		}
	}
	return(false);
}


void RailTraffic::On_Train_Damaged(int unit_id, int damage)
{
	if (!_State.Active || unit_id < 0 || damage <= 0) {
		return;
	}
	for (ActiveTrainState & train : _State.Trains) {
		if (train.Phase == TrainPhase::Inactive) continue;
		bool const match = (train.LocoID == unit_id)
			|| (std::find(train.CarIDs.begin(), train.CarIDs.end(), unit_id) != train.CarIDs.end());
		if (!match) continue;

		// Skip upcoming station stops under shelling so the consist exits promptly (never halting on a crossing).
		train.UnderAttackSkipStop = true;
		if (train.Phase == TrainPhase::Dwelling) {
			train.DwellTicks = 0;
			train.Phase = TrainPhase::Cruising;
			// Route newly coupled car directly to its offset slot at the consist's active corridor waypoint
	// (matching FootClass::Train_Route_Cars spacing) clamped to [EntryInnerIdx, ExitInnerIdx].
	UnitClass * loco = Find_Unit_By_ID(train.LocoID);
			if (loco != NULL && train.CorridorIdx >= 0 && train.CorridorIdx < static_cast<int>(_State.Corridors.size())) {
				Issue_Consist_Move(train, _State.Corridors[static_cast<std::size_t>(train.CorridorIdx)].Def, loco, train.TargetNodeIdx);
			}
		}

		// Physical-event corridor disruption trigger (never triggered by passive BaseGeofences, Rule S4).
		if (damage >= 40 && train.CorridorIdx >= 0 && train.CorridorIdx < static_cast<int>(_State.Corridors.size())) {
			CorridorRuntime & cr = _State.Corridors[static_cast<std::size_t>(train.CorridorIdx)];
			if (cr.ServiceState != CorridorServiceState::BridgeOut) {
				cr.ServiceState = CorridorServiceState::HoldDisrupted;
				cr.DisruptionTicks = DISRUPTION_HOLD_TICKS;
			}
		}
		return;
	}
}


int RailTraffic::Query_Block_Aspect_At(Cell const & cell)
{
	if (!_State.Active || _State.Corridors.empty()) {
		return(ABS_ASPECT_GREEN);
	}

	// Determine wayside signal axis from JPRC05 (AlongX / NW-SE) vs JPRC05B (AlongY / NE-SW).
	WaysideSignalAxis axis = WaysideSignalAxis::Any;
	if (Cell_In_Map_Array(cell)) {
		TerrainClass const * t = Map[cell].Cell_Terrain(false);
		if (t != NULL && t->Class != NULL && t->Class->Name() != NULL) {
			char const * nm = t->Class->Name();
			if (_stricmp(nm, "JPRC05B") == 0) {
				axis = WaysideSignalAxis::AlongY;
			} else if (_stricmp(nm, "JPRC05") == 0) {
				axis = WaysideSignalAxis::AlongX;
			}
		}
	}

	int best_ci = -1;
	int best_node = -1;
	if (!Find_Closest_Ground_Corridor_Node(_State.Corridors, Point{ cell.X, cell.Y }, axis, best_ci, best_node)) {
		return(ABS_ASPECT_GREEN);
	}

	CorridorRuntime const & cr = _State.Corridors[static_cast<std::size_t>(best_ci)];
	CorridorDef const & def = cr.Def;
	_StaticHazardNodesScratch.clear();

	// Collect static/unmanaged hazards strictly on the bound ground corridor.
	for (OrphanGroup const & og : _State.Orphans) {
		if (og.CorridorIdx != best_ci) continue;
		for (int cid : og.CarIDs) {
			UnitClass const * car = Find_Unit_By_ID(cid);
			if (car == NULL) continue;
			_StaticHazardNodesScratch.push_back(Find_Nearest_Corridor_Node(def, car->PositionCell, best_node));
		}
	}
	if (cr.ServiceState == CorridorServiceState::BridgeOut || cr.Suspended) {
		for (int bi : def.BridgeIndices) {
			Point const bpt = def.Nodes[static_cast<std::size_t>(bi)];
			if (!Is_Rail_Bridge_Cell_Intact(Cell(bpt.X, bpt.Y))) {
				_StaticHazardNodesScratch.push_back(bi);
			}
		}
	}
	for (int ui = 0; ui < Units.Count(); ++ui) {
		UnitClass const * u = Units[ui];
		if (u == NULL || !u->IsActive || u->IsInLimbo || u->Strength <= 0 || u->Class == NULL || !u->Class->IsTrain) {
			continue;
		}
		if (u->IsOnBridge || Is_Stealthed_Object(u) || RailTraffic::Is_Managed_Unit(u->Fetch_ID())) {
			continue;
		}
		Point const up{ u->PositionCell.X, u->PositionCell.Y };
		for (int ni = 0; ni < static_cast<int>(def.Nodes.size()); ++ni) {
			if (ni < static_cast<int>(def.NodeLayers.size()) && def.NodeLayers[static_cast<std::size_t>(ni)] != RailNetwork::Layer::Ground) {
				continue;
			}
			if (def.Nodes[static_cast<std::size_t>(ni)] == up) {
				_StaticHazardNodesScratch.push_back(ni);
				break;
			}
		}
	}

	return(Compute_Wayside_Directional_Aspect(def, best_node, _State.Trains, best_ci, _StaticHazardNodesScratch));
}


void RailTraffic::On_Unit_Destroyed(UnitClass const * unit)
{
	if (!_State.Active || unit == NULL) {
		return;
	}
	int const uid = unit->Fetch_ID();

	for (ActiveTrainState & train : _State.Trains) {
		if (train.Phase == TrainPhase::Inactive) continue;
		auto it = std::find(train.CarIDs.begin(), train.CarIDs.end(), uid);
		if (it == train.CarIDs.end()) continue;

		if (train.CorridorIdx >= 0 && train.CorridorIdx < static_cast<int>(_State.Corridors.size())) {
			CorridorRuntime & cr = _State.Corridors[static_cast<std::size_t>(train.CorridorIdx)];
			if (cr.ServiceState != CorridorServiceState::BridgeOut) {
				cr.ServiceState = CorridorServiceState::HoldDisrupted;
				cr.DisruptionTicks = DISRUPTION_HOLD_TICKS;
			}
			if (cr.InspectTrainLocoID == uid) {
				cr.InspectTrainLocoID = -1;
			}
		}

		if (train.Phase == TrainPhase::Exiting) {
			train.CarIDs.erase(it);
			if (train.LocoID == uid) {
				train.LocoID = train.CarIDs.empty() ? -1 : train.CarIDs.front();
			}
			if (train.CarIDs.empty()) {
				train.Phase = TrainPhase::Inactive;
			}
			return;
		}

		if (train.LocoID == uid) {
			// Locomotive destroyed mid-map: remaining cars become raidable orphans for 60s.
			train.CarIDs.erase(it);
			train.LocoID = -1;
			if (train.CarIDs.empty()) {
				train.Phase = TrainPhase::Inactive;
			} else {
				train.Phase = TrainPhase::Orphaned;
				train.OrphanTimer = Orphan_Grace_For_Cars(train.CorridorIdx, train.CarIDs);
			}
			return;
		}

		// A trailing car was destroyed: any cars behind it are now uncoupled and become orphans.
		std::size_t const pos = static_cast<std::size_t>(std::distance(train.CarIDs.begin(), it));
		std::vector<int> detached;
		for (std::size_t k = pos + 1; k < train.CarIDs.size(); k++) {
			detached.push_back(train.CarIDs[k]);
		}
		train.CarIDs.erase(it, train.CarIDs.end());
		if (!detached.empty()) {
			Move_Cars_To_Orphan_Group(train.CorridorIdx, detached);
		}
		return;
	}

	for (OrphanGroup & og : _State.Orphans) {
		auto it = std::find(og.CarIDs.begin(), og.CarIDs.end(), uid);
		if (it != og.CarIDs.end()) {
			og.CarIDs.erase(it);
			return;
		}
	}
}


void RailTraffic::On_Unit_Removed(UnitClass const * unit)
{
	if (!_State.Active || unit == NULL) {
		return;
	}
	int const uid = unit->Fetch_ID();

	for (ActiveTrainState & train : _State.Trains) {
		if (train.Phase == TrainPhase::Inactive) continue;
		auto it = std::find(train.CarIDs.begin(), train.CarIDs.end(), uid);
		if (it == train.CarIDs.end()) continue;

		train.CarIDs.erase(it);
		if (train.LocoID == uid) {
			if (train.Phase == TrainPhase::Exiting) {
				train.LocoID = train.CarIDs.empty() ? -1 : train.CarIDs.front();
			} else {
				train.LocoID = -1;
				if (!train.CarIDs.empty()) {
					train.Phase = TrainPhase::Orphaned;
					train.OrphanTimer = Orphan_Grace_For_Cars(train.CorridorIdx, train.CarIDs);
				}
			}
		}
		if (train.CarIDs.empty()) {
			train.Phase = TrainPhase::Inactive;
		}
		return;
	}

	for (OrphanGroup & og : _State.Orphans) {
		auto it = std::find(og.CarIDs.begin(), og.CarIDs.end(), uid);
		if (it != og.CarIDs.end()) {
			og.CarIDs.erase(it);
			return;
		}
	}
}


void RailTraffic::Serialize(SaveStreamClass & stream)
{
	if (stream.Version() < SaveStamps::Rail_Traffic) {
		if (stream.Is_Loading()) {
			_State = DirectorState{};
			_Rng = Random2Class(0u);
			_BlockOccupancy.clear();
			_DiamondClaims.clear();
			_ActiveWarningCrossings.clear();
		}
		return;
	}
	bool const include_urban_director = (stream.Version() >= SaveStamps::Urban_Director);
	Serialize_State(stream, _State, include_urban_director);
	_Rng.Serialize(stream);
	if (stream.Is_Loading()) {
		_ActiveWarningCrossings.clear();
		_DiamondClaims.clear();
	}
}


unsigned RailTraffic::CRC(void)
{
	if (!_State.Active) {
		return(0u);
	}
	unsigned int h = Compute_State_CRC(_State);
	h = Mix_Hash(h, static_cast<unsigned int>(_Rng.Index_1()));
	h = Mix_Hash(h, static_cast<unsigned int>(_Rng.Index_2()));
	return(h == 0u ? 1u : h);
}


bool RailTraffic::Is_Crossing_Warning_Active(Cell const & cell)
{
	return(std::find(_ActiveWarningCrossings.begin(), _ActiveWarningCrossings.end(), cell) != _ActiveWarningCrossings.end());
}


void RailTraffic::Collect_Warning_Crossings(std::vector<Cell> & out)
{
	out.insert(out.end(), _ActiveWarningCrossings.begin(), _ActiveWarningCrossings.end());
}


RailTraffic::CollisionPolicy RailTraffic::Active_Policy(void)
{
	return(_State.Policy);
}


void RailTraffic::Set_Event_Sink(void (*sink)(EventKind, Coord const &))
{
	_EventSink = sink;
}
