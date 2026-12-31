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
#include <array>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <vector>

class CCINIClass;
class Cell;
class Coord;
class SaveStreamClass;
class UnitClass;


/*
 * Live ambient railway traffic on Definitive skirmish and multiplayer maps.
 *
 * Discovers continuous border-to-border mainlines and closed loops directly from map
 * tiles, overlays, rail bridges, and rail tunnels, then dispatches Neutral-owned train
 * consists on a dedicated deterministic RNG stream. Pure-logic graph, schedule, policy,
 * recovery, and state-hash helpers live here so unit tests verify them without game globals.
 */
namespace RailTraffic {

constexpr int TICKS_PER_SEC = 15;
constexpr int EDGE_EXTEND = 3;
constexpr int FIRST_ARRIVAL_MIN_TICKS = 35 * TICKS_PER_SEC;			// 525 ticks (35s)
constexpr int FIRST_ARRIVAL_MAX_TICKS = 55 * TICKS_PER_SEC;			// 825 ticks (55s)
constexpr int DISPATCH_INTERVAL_MIN_TICKS = 90 * TICKS_PER_SEC;		// 1350 ticks (90s)
constexpr int DISPATCH_INTERVAL_MAX_TICKS = 150 * TICKS_PER_SEC;	// 2250 ticks (150s)
constexpr int LOOP_START_DELAY_TICKS = 8 * TICKS_PER_SEC;			// 120 ticks (8s)
constexpr int DUAL_LOOP_MIN_LEN = 100;
constexpr int PORTAL_EXIT_APPROACH_CELLS = 4;
constexpr int LOOP_WAYPOINT_ADVANCE_CELLS = 5;						// Ahead of SlowdownDistance = 700 leptons
constexpr int MAINLINE_WAYPOINT_STRIDE = 20;
constexpr int MAINLINE_WAYPOINT_ADVANCE_CELLS = 6;
constexpr int CROSSING_WARN_CELLS = 12;
constexpr int CROSSING_TAIL_CELLS = 2;
constexpr int NUDGE_AHEAD_MIN_CELLS = 1;
constexpr int NUDGE_AHEAD_MAX_CELLS = 8;
constexpr int BRAKE_LOOKAHEAD_CELLS = 3;
constexpr int BRAKE_HORN_INTERVAL_TICKS = 3 * TICKS_PER_SEC;		// 45 ticks (3s)
constexpr int BRIDGE_HALT_LOOKAHEAD_CELLS = 10;
constexpr int STRANDED_GRACE_TICKS = 60 * TICKS_PER_SEC;			// 900 ticks (60s)
constexpr int BRIDGE_CHECK_INTERVAL_TICKS = TICKS_PER_SEC;			// 15 ticks (1s)
constexpr int CRATE_CAP_SMALL = 4;									// <= 2 active players
constexpr int CRATE_CAP_LARGE = 6;									// 3+ active players
constexpr int MIN_MAINLINE_LEN = 8;
constexpr int MIN_LOOP_LEN = 12;
constexpr unsigned int RNG_SEED_SALT = 0x52414954u;					// "RAIT"

// Heading indices matching FacingType: 0=N, 1=NE, 2=E, 3=SE, 4=S, 5=SW, 6=W, 7=NW.
constexpr int HEADING_COUNT = 8;
constexpr int DX[HEADING_COUNT] = { 0, 1, 1, 1, 0, -1, -1, -1 };
constexpr int DY[HEADING_COUNT] = { -1, -1, 0, 1, 1, 1, 0, -1 };

enum class CollisionPolicy : std::uint8_t {
	Crush = 0,
	BrakeForHeavy = 1
};

enum class CollisionAction : std::uint8_t {
	None = 0,
	NudgeClear = 1,
	CrushImpact = 2,
	BrakeYield = 3
};

enum class EventKind : std::uint8_t {
	Horn = 0,
	CrossingBell = 1,
	Brake = 2
};

enum class CorridorKind : std::uint8_t {
	Mainline = 0,
	ClosedLoop = 1
};

enum class CarKind : std::uint8_t {
	Locomotive = 0,
	TrainCar = 1,
	CargoCar = 2,
	ExpressLoco = 3,
	CommuterLoco = 4,
	CommuterCoach = 5,
	DoubleDeckCoach = 6,
	ContainerCar = 7,
	TankerCar = 8,
	EscortCar = 9,
	MaintCar = 10
};

enum class ConsistStyle : std::uint8_t {
	Freight = 0,
	Passenger = 1,
	MixedSupply = 2,
	TokyoExpress = 3,
	TokyoCommuter = 4,
	TokyoFreight = 5,
	TokyoEscort = 6,
	TokyoMaint = 7
};

enum class TrainPhase : std::uint8_t {
	Inactive = 0,
	Feeding = 1,
	Cruising = 2,
	Exiting = 3,
	Orphaned = 4
};

constexpr std::uint8_t CELL_RAIL = 1u << 0;
constexpr std::uint8_t CELL_BRIDGE_DECK = 1u << 1;
constexpr std::uint8_t CELL_PLAYABLE = 1u << 2;
constexpr std::uint8_t CELL_ROAD_ADJ = 1u << 3;
constexpr std::uint8_t CELL_STRAIGHT = 1u << 4;


struct Point {
	int X = 0;
	int Y = 0;

	constexpr bool operator==(Point const & other) const = default;
	constexpr bool operator!=(Point const & other) const = default;
};


struct TunnelJump {
	Point Enter;
	Point Exit;
};


struct TrackGraph {
	int Width = 0;
	int Height = 0;
	std::vector<std::uint8_t> Flags;
	std::vector<std::uint8_t> AllowedDirs;
	std::vector<TunnelJump> Tunnels;

	void Resize(int width, int height)
	{
		Width = width;
		Height = height;
		std::size_t const total = static_cast<std::size_t>(width > 0 ? width : 0) * static_cast<std::size_t>(height > 0 ? height : 0);
		Flags.assign(total, 0u);
		AllowedDirs.assign(total, 0xFFu);
		Tunnels.clear();
	}

	bool In_Bounds(int x, int y) const
	{
		return(x >= 0 && y >= 0 && x < Width && y < Height);
	}

	std::size_t Index(int x, int y) const
	{
		return(static_cast<std::size_t>(y) * static_cast<std::size_t>(Width) + static_cast<std::size_t>(x));
	}

	bool Is_Rail(int x, int y) const
	{
		if (!In_Bounds(x, y)) return(false);
		std::uint8_t const f = Flags[Index(x, y)];
		return((f & (CELL_RAIL | CELL_BRIDGE_DECK)) != 0u);
	}

	void Set_Cell(int x, int y, std::uint8_t flags, std::uint8_t allowed_dirs = 0xFFu)
	{
		if (!In_Bounds(x, y)) return;
		std::size_t const idx = Index(x, y);
		Flags[idx] |= flags;
		if (allowed_dirs != 0xFFu) {
			if (AllowedDirs[idx] == 0xFFu) {
				AllowedDirs[idx] = allowed_dirs;
			} else {
				AllowedDirs[idx] |= allowed_dirs;
			}
		}
	}
};


struct CorridorDef {
	CorridorKind Kind = CorridorKind::Mainline;
	std::vector<Point> Nodes;
	std::vector<int> Crossings;
	std::vector<int> BridgeIndices;
	std::array<int, 4> LoopWaypoints = { 0, 0, 0, 0 };
	int EntryInnerIdx = 0;
	int ExitInnerIdx = 0;
	int SyncGroup = -1;
	int SyncMaster = -1;
	bool SyncReverse = false;
};


struct ConsistPlan {
	ConsistStyle Style = ConsistStyle::Freight;
	std::vector<CarKind> Cars;
};


struct ObstacleProbe {
	bool HasOccupier = false;
	bool IsOwnCar = false;
	bool IsCrushable = false;
	bool IsGroundCover = false;
	bool IsSpared = false;
	int DistanceCells = 0;
};


struct ActiveTrainState {
	TrainPhase Phase = TrainPhase::Inactive;
	int CorridorIdx = -1;
	bool Forward = true;
	int LocoID = -1;
	std::vector<int> CarIDs;
	std::vector<CarKind> PlannedCars;
	int NextFeedIdx = 0;
	int LocoNodeIdx = 0;
	int TargetNodeIdx = 0;
	int LoopWaypointSlot = 0;
	int LastWarnedCrossingIdx = -1;
	bool IsYielding = false;
	int BrakeHornTimer = 0;
	bool HaltedForBridge = false;
	int OrphanTimer = 0;
	int StuckTicks = 0;
	Point LastLocoCell = { -1, -1 };
};


struct CorridorRuntime {
	CorridorDef Def;
	bool Suspended = false;
	bool NextForward = true;
	int NextDispatchTick = 0;
	bool LoopInitialized = false;
};


struct OrphanGroup {
	int CorridorIdx = -1;
	int RemainingTicks = 0;
	std::vector<int> CarIDs;
};


struct DirectorState {
	bool Active = false;
	CollisionPolicy Policy = CollisionPolicy::Crush;
	int TickCount = 0;
	int CratesDropped = 0;
	int CrateCap = CRATE_CAP_SMALL;
	std::vector<CorridorRuntime> Corridors;
	std::vector<ActiveTrainState> Trains;
	std::vector<OrphanGroup> Orphans;
};


constexpr int Wrap_Heading(int h)
{
	return(((h % HEADING_COUNT) + HEADING_COUNT) % HEADING_COUNT);
}


constexpr int Opposite_Heading(int h)
{
	return(Wrap_Heading(h + 4));
}


constexpr int Chebyshev(Point a, Point b)
{
	int const dx = a.X >= b.X ? a.X - b.X : b.X - a.X;
	int const dy = a.Y >= b.Y ? a.Y - b.Y : b.Y - a.Y;
	return(dx > dy ? dx : dy);
}


constexpr int Heading_Between(Point from, Point to)
{
	int const dx = to.X > from.X ? 1 : (to.X < from.X ? -1 : 0);
	int const dy = to.Y > from.Y ? 1 : (to.Y < from.Y ? -1 : 0);
	for (int h = 0; h < HEADING_COUNT; h++) {
		if (DX[h] == dx && DY[h] == dy) {
			return(h);
		}
	}
	return(0);
}


constexpr int Heading_To_Dir256(int heading)
{
	return(Wrap_Heading(heading) * 32);
}


constexpr CollisionPolicy Resolve_Collision_Policy(bool rules_brake, int theater_override, int map_override)
{
	if (map_override >= 0) {
		return(map_override != 0 ? CollisionPolicy::BrakeForHeavy : CollisionPolicy::Crush);
	}
	if (theater_override >= 0) {
		return(theater_override != 0 ? CollisionPolicy::BrakeForHeavy : CollisionPolicy::Crush);
	}
	return(rules_brake ? CollisionPolicy::BrakeForHeavy : CollisionPolicy::Crush);
}


constexpr int Compute_Crate_Cap(int active_player_count)
{
	return(active_player_count <= 2 ? CRATE_CAP_SMALL : CRATE_CAP_LARGE);
}


inline bool Try_Consume_Crate_Quota(bool is_rail_traffic_car, bool goodies_enabled, int & crates_dropped, int crate_cap)
{
	if (!is_rail_traffic_car || !goodies_enabled || crates_dropped >= crate_cap) {
		return(false);
	}
	crates_dropped++;
	return(true);
}


constexpr int Loop_Train_Count(int loop_len)
{
	return(loop_len >= DUAL_LOOP_MIN_LEN ? 2 : 1);
}


inline ConsistPlan Plan_Consist(int style_roll, int count_roll)
{
	ConsistPlan plan;
	int const style_idx = ((style_roll % 3) + 3) % 3;
	int const cnt_idx = ((count_roll % 6) + 6) % 6;
	plan.Cars.push_back(CarKind::Locomotive);

	if (style_idx == 0) {
		plan.Style = ConsistStyle::Freight;
		int const cargos = 2 + (cnt_idx % 3);		// 2..4 CARGOCAR
		for (int i = 0; i < cargos; i++) {
			plan.Cars.push_back(CarKind::CargoCar);
		}
	} else if (style_idx == 1) {
		plan.Style = ConsistStyle::Passenger;
		int const coaches = 2 + (cnt_idx % 2);		// 2..3 TRAINCAR
		for (int i = 0; i < coaches; i++) {
			plan.Cars.push_back(CarKind::TrainCar);
		}
	} else {
		plan.Style = ConsistStyle::MixedSupply;
		plan.Cars.push_back(CarKind::TrainCar);
		plan.Cars.push_back(CarKind::CargoCar);
		plan.Cars.push_back(CarKind::CargoCar);
	}
	return(plan);
}


inline ConsistStyle Infer_Consist_Style(std::vector<CarKind> const & cars)
{
	bool has_coach = false;
	bool has_cargo = false;
	for (CarKind k : cars) {
		if (k == CarKind::TrainCar) has_coach = true;
		else if (k == CarKind::CargoCar) has_cargo = true;
	}
	if (has_coach && has_cargo) return(ConsistStyle::MixedSupply);
	if (has_coach) return(ConsistStyle::Passenger);
	return(ConsistStyle::Freight);
}


constexpr char const * Tokyo_Train_Type_Name(CarKind kind, ConsistStyle style)
{
	if (style == ConsistStyle::Passenger) {
		if (kind == CarKind::Locomotive) return("JPEMU1");
		if (kind == CarKind::TrainCar) return("JPEMU2");
		return("JPFRTC");
	}
	if (style == ConsistStyle::MixedSupply) {
		if (kind == CarKind::Locomotive) return("JPEXP1");
		if (kind == CarKind::TrainCar) return("JPEXP2");
		return("JPFRTC");
	}
	if (kind == CarKind::Locomotive) return("JPLOC1");
	if (kind == CarKind::CargoCar) return("JPFRTC");
	return("JPFRTL");
}


inline ConsistPlan Plan_Urban_Consist(int style_roll, int count_roll)
{
	ConsistPlan plan;
	int const style_idx = ((style_roll % 5) + 5) % 5;
	int const cnt_idx = ((count_roll % 4) + 4) % 4;
	switch (style_idx) {
		case 0: // Shinkansen Express
			plan.Style = ConsistStyle::TokyoExpress;
			plan.Cars = { CarKind::ExpressLoco, CarKind::CommuterCoach, CarKind::DoubleDeckCoach, CarKind::CommuterCoach };
			break;
		case 1: // Yurikamome Commuter
			plan.Style = ConsistStyle::TokyoCommuter;
			plan.Cars.push_back(CarKind::CommuterLoco);
			for (int i = 0; i < 2 + (cnt_idx % 2); i++) {
				plan.Cars.push_back(CarKind::CommuterCoach);
			}
			break;
		case 2: // Intermodal Container + Tanker Freight
			plan.Style = ConsistStyle::TokyoFreight;
			plan.Cars = { CarKind::Locomotive, CarKind::ContainerCar, CarKind::TankerCar };
			if ((cnt_idx & 1) != 0) {
				plan.Cars.push_back(CarKind::ContainerCar);
			}
			break;
		case 3: // GDI Armored Escort Convoy
			plan.Style = ConsistStyle::TokyoEscort;
			plan.Cars = { CarKind::ExpressLoco, CarKind::EscortCar, CarKind::ContainerCar, CarKind::EscortCar };
			break;
		default: // Doctor-Yellow Track Inspection & Maintenance
			plan.Style = ConsistStyle::TokyoMaint;
			plan.Cars = { CarKind::MaintCar, CarKind::ContainerCar };
			break;
	}
	return(plan);
}


constexpr bool Can_Feed_Next_Car(Point portal, Point prev_car_cell, bool portal_occupied, int fed_count, int total_cars)
{
	return(fed_count > 0 && fed_count < total_cars && !portal_occupied && Chebyshev(portal, prev_car_cell) >= 1);
}


constexpr int Corridor_Forward_Distance(int from_idx, int to_idx, int len, bool is_loop, bool forward)
{
	if (len <= 0) {
		return(-1);
	}
	if (is_loop) {
		return(forward ? ((to_idx - from_idx + len) % len) : ((from_idx - to_idx + len) % len));
	}
	int const d = forward ? (to_idx - from_idx) : (from_idx - to_idx);
	return(d >= 0 ? d : -1);
}


constexpr int Corridor_Signed_Distance(int from_idx, int to_idx, int len, bool is_loop, bool forward)
{
	if (len <= 0) {
		return(0);
	}
	if (!is_loop) {
		return(forward ? (to_idx - from_idx) : (from_idx - to_idx));
	}
	int const fwd = forward ? ((to_idx - from_idx + len) % len) : ((from_idx - to_idx + len) % len);
	int const back = len - fwd;
	return(fwd <= back ? fwd : -back);
}


constexpr bool Should_Switch_To_Exit(int loco_idx, int entry_inner_idx, int exit_inner_idx, bool forward)
{
	int const approach_target = forward ? exit_inner_idx : entry_inner_idx;
	int const dist = forward ? (approach_target - loco_idx) : (loco_idx - approach_target);
	return(dist <= PORTAL_EXIT_APPROACH_CELLS);
}


constexpr int Next_Mainline_Waypoint(int loco_idx, int entry_inner_idx, int exit_inner_idx, bool forward, int stride = MAINLINE_WAYPOINT_STRIDE)
{
	if (forward) {
		int const next = loco_idx + stride;
		return(next < exit_inner_idx ? next : exit_inner_idx);
	}
	int const next = loco_idx - stride;
	return(next > entry_inner_idx ? next : entry_inner_idx);
}


constexpr int Advance_Loop_Waypoint(int current_wp, int loco_idx, std::array<int, 4> const & waypoints, int loop_len, bool forward)
{
	if (loop_len <= 0) {
		return(current_wp);
	}
	int wp = ((current_wp % 4) + 4) % 4;
	for (int guard = 0; guard < 4; guard++) {
		int const dist = Corridor_Forward_Distance(loco_idx, waypoints[static_cast<std::size_t>(wp)], loop_len, true, forward);
		if (dist > LOOP_WAYPOINT_ADVANCE_CELLS) {
			break;
		}
		wp = forward ? ((wp + 1) % 4) : ((wp + 3) % 4);
	}
	return(wp);
}


constexpr int Next_Loop_Waypoint_Target(int loco_idx, int wp_node_idx, int loop_len, bool forward, int stride = MAINLINE_WAYPOINT_STRIDE)
{
	if (loop_len <= 0 || stride <= 0) {
		return(wp_node_idx);
	}
	int const dist = Corridor_Forward_Distance(loco_idx, wp_node_idx, loop_len, true, forward);
	if (dist <= 0 || dist <= stride) {
		return(wp_node_idx);
	}
	int const step = forward ? stride : -stride;
	return(((loco_idx + step) % loop_len + loop_len) % loop_len);
}


constexpr int Clamp_Feed_Target_Node(int target_node_idx, int car_slot, bool forward, int entry_inner_idx, int exit_inner_idx, int corridor_len)
{
	if (corridor_len <= 0) {
		return(0);
	}
	int const step = forward ? 1 : -1;
	int const raw = target_node_idx - car_slot * step;
	int const lo = std::clamp(entry_inner_idx, 0, corridor_len - 1);
	int const hi = std::clamp(exit_inner_idx, lo, corridor_len - 1);
	return(std::clamp(raw, lo, hi));
}


constexpr bool Should_Defer_Mid_Curve_Replan(bool is_on_curve_track, bool has_navcom, int remaining_cells, int min_safe_cells = 3)
{
	return(is_on_curve_track && has_navcom && remaining_cells > min_safe_cells);
}


constexpr bool Should_Delete_Exiting_Car(Point car_cell, Point exit_outer_cell, bool has_navcom, bool in_local_radar, bool in_radar)
{
	if (!in_radar) {
		return(true);
	}
	if (car_cell == exit_outer_cell) {
		return(true);
	}
	if (!has_navcom && !in_local_radar) {
		return(true);
	}
	return(false);
}


constexpr CollisionAction Evaluate_Collision(CollisionPolicy policy, ObstacleProbe const & probe)
{
	if (!probe.HasOccupier || probe.IsOwnCar || probe.IsGroundCover || probe.IsSpared) {
		return(CollisionAction::None);
	}
	if (policy == CollisionPolicy::BrakeForHeavy) {
		if (!probe.IsCrushable && probe.DistanceCells >= 0 && probe.DistanceCells <= BRAKE_LOOKAHEAD_CELLS) {
			return(CollisionAction::BrakeYield);
		}
		if (probe.IsCrushable && probe.DistanceCells >= NUDGE_AHEAD_MIN_CELLS && probe.DistanceCells <= NUDGE_AHEAD_MAX_CELLS) {
			return(CollisionAction::NudgeClear);
		}
		return(CollisionAction::None);
	}
	// CollisionPolicy::Crush (default Option A)
	if (probe.DistanceCells == 0 && !probe.IsCrushable) {
		return(CollisionAction::CrushImpact);
	}
	if (probe.DistanceCells >= NUDGE_AHEAD_MIN_CELLS && probe.DistanceCells <= NUDGE_AHEAD_MAX_CELLS) {
		return(CollisionAction::NudgeClear);
	}
	return(CollisionAction::None);
}


inline bool All_Bridges_Intact(std::vector<bool> const & intact)
{
	for (bool ok : intact) {
		if (!ok) return(false);
	}
	return(true);
}


inline int Find_Broken_Bridge_Ahead(std::vector<int> const & bridge_indices, std::vector<bool> const & intact, int loco_idx, int corridor_len, bool is_loop, bool forward)
{
	int best = -1;
	std::size_t const n = std::min(bridge_indices.size(), intact.size());
	for (std::size_t i = 0; i < n; i++) {
		if (intact[i]) continue;
		int const dist = Corridor_Forward_Distance(loco_idx, bridge_indices[i], corridor_len, is_loop, forward);
		if (dist >= 0 && (best < 0 || dist < best)) {
			best = dist;
		}
	}
	return(best);
}


constexpr bool Advance_Stranded_Timer(int & remaining_ticks, int step = 1)
{
	remaining_ticks -= step;
	if (remaining_ticks <= 0) {
		remaining_ticks = 0;
		return(true);
	}
	return(false);
}


namespace Detail {

inline bool Point_Less(Point a, Point b)
{
	return(a.Y != b.Y ? a.Y < b.Y : a.X < b.X);
}


inline Point Transform_Symmetry(Point p, int sum_x, int sum_y, int mode)
{
	// mode 0: Rot180; mode 1: Rot90CW; mode 2: Rot270CW; mode 3: MirrorX; mode 4: MirrorY.
	// Using doubled coordinates avoids half-integer center rounding.
	int const dx2 = 2 * p.X - sum_x;
	int const dy2 = 2 * p.Y - sum_y;
	switch (mode) {
		case 0: return { (sum_x - dx2) / 2, (sum_y - dy2) / 2 };
		case 1: return { (sum_x - dy2) / 2, (sum_y + dx2) / 2 };
		case 2: return { (sum_x + dy2) / 2, (sum_y - dx2) / 2 };
		case 3: return { (sum_x - dx2) / 2, p.Y };
		case 4: return { p.X, (sum_y - dy2) / 2 };
		default: return(p);
	}
}


inline bool Match_Corridor_Transform(CorridorDef const & a, CorridorDef const & b, int sum_x, int sum_y, int mode, bool & out_reverse)
{
	if (a.Kind != b.Kind || a.Nodes.size() != b.Nodes.size() || a.Nodes.empty()) {
		return(false);
	}
	std::size_t const n = a.Nodes.size();
	if (a.Kind == CorridorKind::Mainline) {
		auto check = [&](bool rev) {
			for (std::size_t i = 0; i < n; i++) {
				Point const mapped = Transform_Symmetry(a.Nodes[i], sum_x, sum_y, mode);
				Point const target = b.Nodes[rev ? (n - 1 - i) : i];
				if (Chebyshev(mapped, target) > 1) {
					return(false);
				}
			}
			return(true);
		};
		if (check(false)) {
			out_reverse = false;
			return(true);
		}
		if (check(true)) {
			out_reverse = true;
			return(true);
		}
		return(false);
	}

	// Closed loop: match starting at the node of b nearest Transform_Symmetry(a.Nodes[0]).
	Point const m0 = Transform_Symmetry(a.Nodes[0], sum_x, sum_y, mode);
	for (std::size_t start = 0; start < n; start++) {
		if (Chebyshev(m0, b.Nodes[start]) > 1) {
			continue;
		}
		for (int dir = 0; dir < 2; dir++) {
			bool const rev = (dir == 1);
			bool ok = true;
			for (std::size_t i = 0; i < n; i++) {
				std::size_t const j = rev ? ((start + n - i) % n) : ((start + i) % n);
				if (Chebyshev(Transform_Symmetry(a.Nodes[i], sum_x, sum_y, mode), b.Nodes[j]) > 1) {
					ok = false;
					break;
				}
			}
			if (ok) {
				out_reverse = rev;
				return(true);
			}
		}
	}
	return(false);
}

} // namespace Detail


inline void Detect_Symmetric_Pairs(std::vector<CorridorDef> & corridors, int play_min_x, int play_min_y, int play_max_x, int play_max_y)
{
	int const sum_x = play_min_x + play_max_x;
	int const sum_y = play_min_y + play_max_y;
	int next_group = 0;

	for (std::size_t i = 0; i < corridors.size(); i++) {
		corridors[i].SyncGroup = -1;
		corridors[i].SyncMaster = -1;
		corridors[i].SyncReverse = false;
	}

	for (std::size_t i = 0; i < corridors.size(); i++) {
		if (corridors[i].SyncGroup >= 0) continue;
		std::vector<std::pair<std::size_t, bool>> matches;
		for (std::size_t j = i + 1; j < corridors.size(); j++) {
			if (corridors[j].SyncGroup >= 0) continue;
			for (int mode = 0; mode < 5; mode++) {
				bool rev = false;
				if (Detail::Match_Corridor_Transform(corridors[i], corridors[j], sum_x, sum_y, mode, rev)) {
					matches.push_back({ j, rev });
					break;
				}
			}
		}
		if (!matches.empty()) {
			int const gid = next_group++;
			corridors[i].SyncGroup = gid;
			corridors[i].SyncMaster = static_cast<int>(i);
			corridors[i].SyncReverse = false;
			for (auto const & m : matches) {
				corridors[m.first].SyncGroup = gid;
				corridors[m.first].SyncMaster = static_cast<int>(i);
				corridors[m.first].SyncReverse = m.second;
			}
		}
	}
}


inline std::vector<CorridorDef> Discover_Corridors(TrackGraph const & graph)
{
	std::vector<CorridorDef> result;
	if (graph.Width <= 0 || graph.Height <= 0) {
		return(result);
	}

	std::size_t const total = static_cast<std::size_t>(graph.Width) * static_cast<std::size_t>(graph.Height);
	std::vector<std::vector<int>> adj(total);

	auto add_edge = [&](int u, int v) {
		if (u == v) return;
		auto & au = adj[static_cast<std::size_t>(u)];
		if (std::find(au.begin(), au.end(), v) == au.end()) {
			au.push_back(v);
		}
		auto & av = adj[static_cast<std::size_t>(v)];
		if (std::find(av.begin(), av.end(), u) == av.end()) {
			av.push_back(u);
		}
	};

	int play_min_x = std::numeric_limits<int>::max();
	int play_min_y = std::numeric_limits<int>::max();
	int play_max_x = std::numeric_limits<int>::min();
	int play_max_y = std::numeric_limits<int>::min();

	for (int y = 0; y < graph.Height; y++) {
		for (int x = 0; x < graph.Width; x++) {
			std::size_t const u = graph.Index(x, y);
			if ((graph.Flags[u] & CELL_PLAYABLE) != 0u) {
				play_min_x = std::min(play_min_x, x);
				play_min_y = std::min(play_min_y, y);
				play_max_x = std::max(play_max_x, x);
				play_max_y = std::max(play_max_y, y);
			}
			if (!graph.Is_Rail(x, y)) continue;
			std::uint8_t const mask_u = graph.AllowedDirs[u];
			for (int h = 0; h < HEADING_COUNT; h++) {
				if ((mask_u & static_cast<std::uint8_t>(1u << h)) == 0u) continue;
				int const nx = x + DX[h];
				int const ny = y + DY[h];
				if (!graph.Is_Rail(nx, ny)) continue;
				std::size_t const v = graph.Index(nx, ny);
				int const opp = Opposite_Heading(h);
				std::uint8_t const mask_v = graph.AllowedDirs[v];
				if ((mask_v & static_cast<std::uint8_t>(1u << opp)) == 0u) continue;
				// Avoid spurious diagonal shortcuts across 90-degree cardinal bends on unconstrained cells.
				if ((h & 1) != 0 && mask_u == 0xFFu && mask_v == 0xFFu) {
					if (graph.Is_Rail(x + DX[h], y) || graph.Is_Rail(x, y + DY[h])) {
						continue;
					}
				}
				add_edge(static_cast<int>(u), static_cast<int>(v));
			}
		}
	}

	for (TunnelJump const & tj : graph.Tunnels) {
		if (graph.Is_Rail(tj.Enter.X, tj.Enter.Y) && graph.Is_Rail(tj.Exit.X, tj.Exit.Y)) {
			add_edge(static_cast<int>(graph.Index(tj.Enter.X, tj.Enter.Y)),
				static_cast<int>(graph.Index(tj.Exit.X, tj.Exit.Y)));
		}
	}

	// Deterministic neighbor order.
	for (auto & list : adj) {
		std::sort(list.begin(), list.end());
	}

	std::vector<std::uint8_t> visited(total, 0u);
	auto to_point = [&](int id) -> Point {
		return { id % graph.Width, id / graph.Width };
	};

	auto finalize_corridor = [&](std::vector<int> const & chain, bool is_loop) {
		if (is_loop && static_cast<int>(chain.size()) < MIN_LOOP_LEN) return;
		if (!is_loop && static_cast<int>(chain.size()) < MIN_MAINLINE_LEN) return;

		CorridorDef cor;
		cor.Kind = is_loop ? CorridorKind::ClosedLoop : CorridorKind::Mainline;
		cor.Nodes.reserve(chain.size());
		for (int id : chain) {
			cor.Nodes.push_back(to_point(id));
		}

		if (is_loop) {
			// Canonicalize closed loop: start at minimum (Y, X) node.
			std::size_t best = 0;
			for (std::size_t i = 1; i < cor.Nodes.size(); i++) {
				if (Detail::Point_Less(cor.Nodes[i], cor.Nodes[best])) {
					best = i;
				}
			}
			std::rotate(cor.Nodes.begin(), cor.Nodes.begin() + static_cast<std::ptrdiff_t>(best), cor.Nodes.end());
			if (cor.Nodes.size() >= 3 && Detail::Point_Less(cor.Nodes.back(), cor.Nodes[1])) {
				std::reverse(cor.Nodes.begin() + 1, cor.Nodes.end());
			}

			int playable_count = 0;
			for (Point const & p : cor.Nodes) {
				if ((graph.Flags[graph.Index(p.X, p.Y)] & CELL_PLAYABLE) != 0u) {
					playable_count++;
				}
			}
			if (playable_count < static_cast<int>(cor.Nodes.size()) / 2) {
				return;
			}
			int const n = static_cast<int>(cor.Nodes.size());
			cor.LoopWaypoints = { 0, n / 4, n / 2, (3 * n) / 4 };
			cor.EntryInnerIdx = 0;
			cor.ExitInnerIdx = n - 1;
		} else {
			if (Detail::Point_Less(cor.Nodes.back(), cor.Nodes.front())) {
				std::reverse(cor.Nodes.begin(), cor.Nodes.end());
			}
			Point const first = cor.Nodes.front();
			Point const last = cor.Nodes.back();
			bool const first_outside = (graph.Flags[graph.Index(first.X, first.Y)] & CELL_PLAYABLE) == 0u;
			bool const last_outside = (graph.Flags[graph.Index(last.X, last.Y)] & CELL_PLAYABLE) == 0u;
			if (!first_outside || !last_outside) {
				return;
			}

			int entry_inner = -1;
			int exit_inner = -1;
			for (int i = 0; i < static_cast<int>(cor.Nodes.size()); i++) {
				if ((graph.Flags[graph.Index(cor.Nodes[static_cast<std::size_t>(i)].X, cor.Nodes[static_cast<std::size_t>(i)].Y)] & CELL_PLAYABLE) != 0u) {
					if (entry_inner < 0) entry_inner = i;
					exit_inner = i;
				}
			}
			if (entry_inner < 0 || exit_inner <= entry_inner) {
				return;
			}
			cor.EntryInnerIdx = entry_inner;
			cor.ExitInnerIdx = exit_inner;
		}

		// Record grade crossings and bridge deck indices along the finalized node order.
		for (int i = 0; i < static_cast<int>(cor.Nodes.size()); i++) {
			Point const p = cor.Nodes[static_cast<std::size_t>(i)];
			std::uint8_t const f = graph.Flags[graph.Index(p.X, p.Y)];
			if ((f & CELL_BRIDGE_DECK) != 0u) {
				cor.BridgeIndices.push_back(i);
			}
			if ((f & CELL_PLAYABLE) != 0u && (f & CELL_STRAIGHT) != 0u && (f & CELL_ROAD_ADJ) != 0u && (f & CELL_BRIDGE_DECK) == 0u) {
				cor.Crossings.push_back(i);
			}
		}

		result.push_back(std::move(cor));
	};

	// 1. Trace open chains starting from degree-1 endpoints.
	for (std::size_t start = 0; start < total; start++) {
		if (visited[start] != 0u || adj[start].size() != 1u) continue;
		std::vector<int> chain;
		int prev = -1;
		int curr = static_cast<int>(start);
		bool clean = true;
		while (curr >= 0) {
			if (visited[static_cast<std::size_t>(curr)] != 0u) {
				clean = false;
				break;
			}
			visited[static_cast<std::size_t>(curr)] = 1u;
			chain.push_back(curr);
			auto const & nb = adj[static_cast<std::size_t>(curr)];
			if (nb.size() > 2u) {
				clean = false;
				break;
			}
			int next = -1;
			for (int cand : nb) {
				if (cand != prev) {
					next = cand;
					break;
				}
			}
			prev = curr;
			curr = next;
		}
		if (clean && chain.size() >= 2u && adj[static_cast<std::size_t>(chain.back())].size() == 1u) {
			finalize_corridor(chain, false);
		}
	}

	// 2. Trace closed loops from remaining unvisited degree-2 nodes.
	for (std::size_t start = 0; start < total; start++) {
		if (visited[start] != 0u || adj[start].size() != 2u) continue;
		std::vector<int> chain;
		int prev = -1;
		int curr = static_cast<int>(start);
		bool closed = false;
		while (curr >= 0) {
			if (curr == static_cast<int>(start) && !chain.empty()) {
				closed = true;
				break;
			}
			if (visited[static_cast<std::size_t>(curr)] != 0u || adj[static_cast<std::size_t>(curr)].size() != 2u) {
				break;
			}
			visited[static_cast<std::size_t>(curr)] = 1u;
			chain.push_back(curr);
			auto const & nb = adj[static_cast<std::size_t>(curr)];
			int next = (nb[0] != prev) ? nb[0] : nb[1];
			prev = curr;
			curr = next;
		}
		if (closed) {
			finalize_corridor(chain, true);
		}
	}

	if (play_min_x <= play_max_x && play_min_y <= play_max_y) {
		Detect_Symmetric_Pairs(result, play_min_x, play_min_y, play_max_x, play_max_y);
	}
	return(result);
}


inline unsigned int Mix_Hash(unsigned int h, unsigned int v)
{
	h ^= v + 0x9E3779B9u + (h << 6) + (h >> 2);
	return(h);
}


inline unsigned int Compute_State_CRC(DirectorState const & state)
{
	if (!state.Active) {
		return(0u);
	}
	unsigned int h = 0x5241494Cu;
	h = Mix_Hash(h, static_cast<unsigned int>(state.Policy));
	h = Mix_Hash(h, static_cast<unsigned int>(state.TickCount));
	h = Mix_Hash(h, static_cast<unsigned int>(state.CratesDropped));
	h = Mix_Hash(h, static_cast<unsigned int>(state.CrateCap));
	h = Mix_Hash(h, static_cast<unsigned int>(state.Corridors.size()));
	for (CorridorRuntime const & cr : state.Corridors) {
		h = Mix_Hash(h, static_cast<unsigned int>(cr.Def.Kind));
		h = Mix_Hash(h, static_cast<unsigned int>(cr.Def.Nodes.size()));
		h = Mix_Hash(h, cr.Suspended ? 1u : 0u);
		h = Mix_Hash(h, cr.NextForward ? 1u : 0u);
		h = Mix_Hash(h, static_cast<unsigned int>(cr.NextDispatchTick));
		h = Mix_Hash(h, cr.LoopInitialized ? 1u : 0u);
		h = Mix_Hash(h, static_cast<unsigned int>(cr.Def.SyncGroup + 1));
	}
	h = Mix_Hash(h, static_cast<unsigned int>(state.Trains.size()));
	for (ActiveTrainState const & t : state.Trains) {
		h = Mix_Hash(h, static_cast<unsigned int>(t.Phase));
		h = Mix_Hash(h, static_cast<unsigned int>(t.CorridorIdx + 1));
		h = Mix_Hash(h, t.Forward ? 1u : 0u);
		h = Mix_Hash(h, static_cast<unsigned int>(t.LocoID + 1));
		h = Mix_Hash(h, static_cast<unsigned int>(t.CarIDs.size()));
		for (int id : t.CarIDs) {
			h = Mix_Hash(h, static_cast<unsigned int>(id + 1));
		}
		h = Mix_Hash(h, static_cast<unsigned int>(t.NextFeedIdx));
		h = Mix_Hash(h, static_cast<unsigned int>(t.LocoNodeIdx));
		h = Mix_Hash(h, static_cast<unsigned int>(t.TargetNodeIdx));
		h = Mix_Hash(h, static_cast<unsigned int>(t.LoopWaypointSlot));
		h = Mix_Hash(h, t.IsYielding ? 1u : 0u);
		h = Mix_Hash(h, t.HaltedForBridge ? 1u : 0u);
		h = Mix_Hash(h, static_cast<unsigned int>(t.OrphanTimer));
	}
	h = Mix_Hash(h, static_cast<unsigned int>(state.Orphans.size()));
	for (OrphanGroup const & og : state.Orphans) {
		h = Mix_Hash(h, static_cast<unsigned int>(og.CorridorIdx + 1));
		h = Mix_Hash(h, static_cast<unsigned int>(og.RemainingTicks));
		h = Mix_Hash(h, static_cast<unsigned int>(og.CarIDs.size()));
		for (int id : og.CarIDs) {
			h = Mix_Hash(h, static_cast<unsigned int>(id + 1));
		}
	}
	return(h == 0u ? 1u : h);
}


template<typename S>
void Serialize_Point(S & stream, Point & p)
{
	stream.Serialize(p.X);
	stream.Serialize(p.Y);
}


template<typename S>
void Serialize_Int_Vec(S & stream, std::vector<int> & vec, std::uint32_t max_len = 8192u)
{
	std::uint32_t count = static_cast<std::uint32_t>(vec.size());
	stream.Serialize(count);
	if (stream.Is_Loading()) {
		if (count > max_len) {
			vec.clear();
			stream.Fail();
			return;
		}
		vec.resize(count);
	}
	for (std::uint32_t i = 0; i < count; i++) {
		stream.Serialize(vec[i]);
	}
}


template<typename S>
void Serialize_State(S & stream, DirectorState & state)
{
	stream.Serialize(state.Active);
	std::uint8_t policy_u8 = static_cast<std::uint8_t>(state.Policy);
	stream.Serialize(policy_u8);
	if (stream.Is_Loading()) {
		state.Policy = policy_u8 == static_cast<std::uint8_t>(CollisionPolicy::BrakeForHeavy)
			? CollisionPolicy::BrakeForHeavy : CollisionPolicy::Crush;
	}
	stream.Serialize(state.TickCount);
	stream.Serialize(state.CratesDropped);
	stream.Serialize(state.CrateCap);

	std::uint32_t cor_count = static_cast<std::uint32_t>(state.Corridors.size());
	stream.Serialize(cor_count);
	if (stream.Is_Loading()) {
		if (cor_count > 128u) {
			state.Corridors.clear();
			stream.Fail();
			return;
		}
		state.Corridors.resize(cor_count);
	}
	for (std::uint32_t i = 0; i < cor_count; i++) {
		CorridorRuntime & cr = state.Corridors[i];
		std::uint8_t kind_u8 = static_cast<std::uint8_t>(cr.Def.Kind);
		stream.Serialize(kind_u8);
		if (stream.Is_Loading()) {
			cr.Def.Kind = kind_u8 == static_cast<std::uint8_t>(CorridorKind::ClosedLoop)
				? CorridorKind::ClosedLoop : CorridorKind::Mainline;
		}
		std::uint32_t node_count = static_cast<std::uint32_t>(cr.Def.Nodes.size());
		stream.Serialize(node_count);
		if (stream.Is_Loading()) {
			if (node_count > 4096u) {
				cr.Def.Nodes.clear();
				stream.Fail();
				return;
			}
			cr.Def.Nodes.resize(node_count);
		}
		for (std::uint32_t j = 0; j < node_count; j++) {
			Serialize_Point(stream, cr.Def.Nodes[j]);
		}
		Serialize_Int_Vec(stream, cr.Def.Crossings, 4096u);
		Serialize_Int_Vec(stream, cr.Def.BridgeIndices, 4096u);
		for (int k = 0; k < 4; k++) {
			stream.Serialize(cr.Def.LoopWaypoints[static_cast<std::size_t>(k)]);
		}
		stream.Serialize(cr.Def.EntryInnerIdx);
		stream.Serialize(cr.Def.ExitInnerIdx);
		stream.Serialize(cr.Def.SyncGroup);
		stream.Serialize(cr.Def.SyncMaster);
		stream.Serialize(cr.Def.SyncReverse);
		stream.Serialize(cr.Suspended);
		stream.Serialize(cr.NextForward);
		stream.Serialize(cr.NextDispatchTick);
		stream.Serialize(cr.LoopInitialized);
	}

	std::uint32_t train_count = static_cast<std::uint32_t>(state.Trains.size());
	stream.Serialize(train_count);
	if (stream.Is_Loading()) {
		if (train_count > 256u) {
			state.Trains.clear();
			stream.Fail();
			return;
		}
		state.Trains.resize(train_count);
	}
	for (std::uint32_t i = 0; i < train_count; i++) {
		ActiveTrainState & t = state.Trains[i];
		std::uint8_t phase_u8 = static_cast<std::uint8_t>(t.Phase);
		stream.Serialize(phase_u8);
		if (stream.Is_Loading()) {
			t.Phase = phase_u8 <= static_cast<std::uint8_t>(TrainPhase::Orphaned)
				? static_cast<TrainPhase>(phase_u8) : TrainPhase::Inactive;
		}
		stream.Serialize(t.CorridorIdx);
		stream.Serialize(t.Forward);
		stream.Serialize(t.LocoID);
		Serialize_Int_Vec(stream, t.CarIDs, 64u);

		std::uint32_t plan_count = static_cast<std::uint32_t>(t.PlannedCars.size());
		stream.Serialize(plan_count);
		if (stream.Is_Loading()) {
			if (plan_count > 64u) {
				t.PlannedCars.clear();
				stream.Fail();
				return;
			}
			t.PlannedCars.resize(plan_count);
		}
		for (std::uint32_t j = 0; j < plan_count; j++) {
			std::uint8_t ck = static_cast<std::uint8_t>(t.PlannedCars[j]);
			stream.Serialize(ck);
			if (stream.Is_Loading()) {
				t.PlannedCars[j] = ck <= static_cast<std::uint8_t>(CarKind::MaintCar)
					? static_cast<CarKind>(ck) : CarKind::TrainCar;
			}
		}
		stream.Serialize(t.NextFeedIdx);
		stream.Serialize(t.LocoNodeIdx);
		stream.Serialize(t.TargetNodeIdx);
		stream.Serialize(t.LoopWaypointSlot);
		stream.Serialize(t.LastWarnedCrossingIdx);
		stream.Serialize(t.IsYielding);
		stream.Serialize(t.BrakeHornTimer);
		stream.Serialize(t.HaltedForBridge);
		stream.Serialize(t.OrphanTimer);
		stream.Serialize(t.StuckTicks);
		Serialize_Point(stream, t.LastLocoCell);
	}

	std::uint32_t orphan_count = static_cast<std::uint32_t>(state.Orphans.size());
	stream.Serialize(orphan_count);
	if (stream.Is_Loading()) {
		if (orphan_count > 256u) {
			state.Orphans.clear();
			stream.Fail();
			return;
		}
		state.Orphans.resize(orphan_count);
	}
	for (std::uint32_t i = 0; i < orphan_count; i++) {
		OrphanGroup & og = state.Orphans[i];
		stream.Serialize(og.CorridorIdx);
		stream.Serialize(og.RemainingTicks);
		Serialize_Int_Vec(stream, og.CarIDs, 64u);
	}
}


// ---- Engine Simulation & Lifecycle API (implemented in code/railtraffic.cpp) ----

/// Resets rules-level [RailTraffic] settings before loading rules files.
void Reset_Rules(void);

/// Reads [RailTraffic] BrakeForHeavy= from rules INI.
void Read_Rules(CCINIClass const & ini);

/// Reads [RailTraffic] BrakeForHeavy= from theater INI (e.g. future JAPAN.INI).
void Read_Theater(CCINIClass const & ini);

/// Reads [RailTraffic] BrakeForHeavy= from map INI.
void Read_Map(CCINIClass const & ini);

/// Clears all runtime rail traffic state and map overrides at scenario reset.
void Reset(void);

/// Discovers map railway corridors and arms deterministic train dispatch when eligible.
void Init(void);

/// Advances rail traffic scheduling, portal feeding, waypoints, warnings, braking, and recovery once per tick.
void Tick(void);

/// Under BrakeForHeavy policy, returns true if loco must yield instead of dealing C4 impact on next_cell.
bool Should_Brake_For_Heavy(UnitClass const * loco, Cell const & next_cell, bool is_bridge);

/// Returns true iff car is a managed RailTraffic CARGOCAR eligible to drop a crate under the match cap.
bool Allow_Cargo_Crate(UnitClass const * car);

/// Notifies the director when a train unit is destroyed in combat or bridge collapse.
void On_Unit_Destroyed(UnitClass const * unit);

/// Notifies the director when a unit is removed from the game (e.g. off-map exit deletion).
void On_Unit_Removed(UnitClass const * unit);

/// Serializes or loads full RailTraffic state (guarded on SaveStamps::Rail_Traffic).
void Serialize(SaveStreamClass & stream);

/// Returns deterministic sync CRC for active RailTraffic state, or 0 when inactive.
unsigned CRC(void);

// ---- Read-Only Presentation & Event Hook API (for Wave 2 Join) ----

/// True while an active train is approaching or traversing this grade crossing cell.
bool Is_Crossing_Warning_Active(Cell const & cell);

/// Appends every grade crossing cell currently in active warning state to out.
void Collect_Warning_Crossings(std::vector<Cell> & out);

/// Returns the active collision policy for the current match.
CollisionPolicy Active_Policy(void);

/// Registers an optional presentation-only callback for train horn, crossing bell, and brake events.
void Set_Event_Sink(void (*sink)(EventKind, Coord const &));

} // namespace RailTraffic
