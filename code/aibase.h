/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "aiblock.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

/*
 * Stage 9 Part B of the computer-player overhaul: base management, economy, resilience, layout, paving, and
 * expansion (modernization/docs/_triage/plan-ai-overhaul-v2.md). Free of engine types so tests/aibase runs alone.
 * Whole-number maths only, zero random draws, fixed iteration order, saved in AIMemory under tag BASE.
 */
namespace AIBase
{
	constexpr uint32_t TAG = AIBlock::Tag('B', 'A', 'S', 'E');
	constexpr uint32_t RECORD_VERSION = 1;
	constexpr int LEVELS = 3;			// 0 Easy, 1 Medium, 2 Hard
	constexpr int QUADRANTS = 4;		// DirType::As_Dir4()
	constexpr int MAX_ENG_WATCH = 8;
	constexpr int MAX_ESCORTS = 4;
	constexpr int MAX_LANE_LEN = 8;
	constexpr int MAX_LANE_CELLS = 24;		// Up to 3 rows x MAX_LANE_LEN cols (Refinery dock corridor)
	constexpr int EXPAND_MIN_BUILDABLE_CELLS = 16;
	constexpr int EXPAND_BUILDABLE_RADIUS = 6;
	constexpr int RALLY_OPEN_RADIUS = 6;
	constexpr int HOP_SNAP_RADIUS = 8;

	enum : int
	{
		MCV_NONE = 0,
		MCV_ORDERED = 1,
		MCV_MOVING = 2,
		MCV_DEPLOYED = 3
	};

	enum class YardAction : int
	{
		NONE = 0,
		ORDER_MCV = 1,
		ALL_OUT = 2
	};

	enum class ExitKind : int
	{
		NONE = 0,
		WEAPONS_FACTORY = 1,
		GDI_BARRACKS = 2,
		NOD_BARRACKS = 3,
		GENERIC_BARRACKS = 4,
		REFINERY = 5
	};

	enum class LayoutReject : int
	{
		NONE = 0,
		URBAN_SOFT = 1,			// Road overlap or rail proximity on urban maps
		EXIT_HARD = 2			// Blocks friendly/own War Factory, Barracks, or Refinery exit lane / alley pinch
	};

	constexpr int COVER_GARRISON_MAX_OCCUPANTS = 3;

	struct Values
	{
		bool Enabled = true;					// AINewBase=
		// 1. lowpower
		bool LowPowerInterrupt = true;			// AILowPowerInterrupt=
		int LowPowerKeepPct = 85;				// AILowPowerKeepPct=
		// 2. eng_sell
		bool EngineerSell = true;				// AIEngineerSell=
		int EngineerSellCells = 2;				// AIEngineerSellCells=
		int EngineerSellDelay[LEVELS] = { 0, 45, 15 };	// AIEngineerSellDelay= (Easy, Medium, Hard)
		int EngineerSellLevels[LEVELS] = { 0, 1, 1 };	// AIEngineerSellLevels= (Easy, Medium, Hard)
		// 3. yard_rebuild
		bool YardRebuild = true;				// AIYardRebuild=
		int YardRebuildMax = 1;					// AIYardRebuildMax=
		// 4. harvesters
		bool HarvestersByDistance = true;		// AIHarvestersByDistance=
		int HarvCloseCells = 14;				// AIHarvCloseCells=
		int HarvMedCells = 30;					// AIHarvMedCells=
		int HarvestersPerRefMax = 3;			// AIHarvestersPerRefMax=
		int HarvestersEasyMax = 2;				// AIHarvestersEasyMax=
		int HarvestersTotalMax = 8;				// AIHarvestersTotalMax=
		// 5. layout_pave
		bool BaseLayoutCare = true;				// AIBaseLayoutCare=
		int ExitLaneCells = 3;					// AIBaseExitLaneCells=
		bool PaveAgainstSub = true;				// AIPaveAgainstSub=
		int PaveMinCredits = 2500;				// AIPaveMinCredits=
		int PavePeriod = 90;					// AIPavePeriod=
		int PaveBatch = 4;						// AIPaveBatch=
		int PaveRadius = 2;						// AIPaveRadius=
		// 6. expand
		bool BaseCreep = true;					// AIBaseCreep=
		int CreepLocalCells = 16;				// AICreepLocalCells=
		int CreepThinCells = 12;				// AICreepThinCells=
		int CreepMinCells = 18;					// AICreepMinCells=
		int CreepMaxCells = 35;					// AICreepMaxCells=
		int CreepFieldMinCells = 8;				// AICreepFieldMinCells=
		bool SecondBase = true;					// AISecondBase=
		int SecondBaseCredits = 5000;			// AISecondBaseCredits=
		int SecondBaseMinFrame = 12000;			// AISecondBaseMinFrame=
		int SecondBaseMax = 1;					// AISecondBaseMax=
		int SecondBaseLevels[LEVELS] = { 0, 1, 1 };	// AISecondBaseLevels= (Easy, Medium, Hard)
		int SecondBaseFieldMinCells = 12;		// AISecondBaseFieldMinCells=
		int SecondBaseEscortsMin = 2;			// AISecondBaseEscortsMin=
		int SecondBaseEscortsMax = 4;			// AISecondBaseEscortsMax=
	};

	struct EngWatch
	{
		int BuildingId = -1;
		int EngineerId = -1;
		int SeenFrame = -1;
		int FirstDist = 0;

		bool operator==(EngWatch const & other) const = default;
	};

	struct Record
	{
		// Home anchor (fixed once the house first owns a yard or base centre)
		int HomeX = -1;
		int HomeY = -1;

		// 1. lowpower
		int HeldStructure = -1;
		int LowPowerFrame = -1;
		int LowPowerCount = 0;

		// 2. eng_sell
		std::vector<EngWatch> Watches;
		int EngSellCount = 0;

		// 3. yard_rebuild
		int YardHadAny = 0;
		int YardRebuilds = 0;
		int YardMcvState = MCV_NONE;
		int YardMcvType = -1;
		int YardMcvId = -1;
		int YardDeployX = -1;
		int YardDeployY = -1;
		int AllOutDone = 0;

		// 4. harvesters
		int LastHarvQuota = -1;

		// 5. layout_pave
		int LayoutLaneSkips = 0;
		int LayoutAASpreads = 0;
		int SubThreat = 0;
		int NextPaveFrame = 0;
		int PavedCells = 0;

		// 6. expand (cached field scan + creep + second base)
		int FieldScanFrame = -1;
		int LocalTibCells = -1;
		int CreepX = -1;
		int CreepY = -1;
		int CreepRefQueued = 0;
		int CreepPlacements = 0;
		int ExpandFieldX = -1;
		int ExpandFieldY = -1;
		int SecondBases = 0;
		int ExpandState = MCV_NONE;
		int ExpandMcvType = -1;
		int ExpandMcvId = -1;
		int ExpandDeployX = -1;
		int ExpandDeployY = -1;
		int ExpandCenterX = -1;
		int ExpandCenterY = -1;
		int ExpandBuildLeft = 0;
		int EscortIds[MAX_ESCORTS] = { -1, -1, -1, -1 };
	};

	constexpr int Clamp_Level(int level)
	{
		return(level < 0 ? 0 : (level >= LEVELS ? LEVELS - 1 : level));
	}

	constexpr int Tile_Distance(int x1, int y1, int x2, int y2)
	{
		int const dx = x1 >= x2 ? x1 - x2 : x2 - x1;
		int const dy = y1 >= y2 ? y1 - y2 : y2 - y1;
		return(dx >= dy ? dx : dy);
	}

	/// Chebyshev tile distance from cell (px, py) to building footprint [bx .. bx+bw-1, by .. by+bh-1]; 0 inside.
	constexpr int Footprint_Distance(int px, int py, int bx, int by, int bw, int bh)
	{
		int const rx0 = bx;
		int const ry0 = by;
		int const rx1 = bx + (bw > 1 ? bw - 1 : 0);
		int const ry1 = by + (bh > 1 ? bh - 1 : 0);
		int const dx = px < rx0 ? (rx0 - px) : (px > rx1 ? (px - rx1) : 0);
		int const dy = py < ry0 ? (ry0 - py) : (py > ry1 ? (py - ry1) : 0);
		return(dx >= dy ? dx : dy);
	}

	// -------------------------------------------------------------------------
	// 1. Low-power interrupt
	// -------------------------------------------------------------------------

	inline bool Should_Interrupt_For_Power(
		Values const & values,
		int power,
		int drain,
		bool has_conyard,
		bool already_building_power,
		int active_type,
		int completion_step,
		int step_count,
		int available_money,
		int refund_if_abandoned,
		int power_cost,
		bool has_income)
	{
		if (!values.Enabled || !values.LowPowerInterrupt || !has_conyard || already_building_power) {
			return(false);
		}
		if (power >= drain) {
			return(false);
		}
		if (active_type >= 0 && step_count > 0) {
			int const keep_pct = std::clamp(values.LowPowerKeepPct, 0, 100);
			if ((int64_t)completion_step * 100 >= (int64_t)step_count * keep_pct) {
				return(false);
			}
		}
		int const min_cash = std::max(1, power_cost / 4);
		if (available_money + std::max(0, refund_if_abandoned) < min_cash && !has_income) {
			return(false);
		}
		return(true);
	}

	// -------------------------------------------------------------------------
	// 2. Selling a building an engineer is about to capture
	// -------------------------------------------------------------------------

	inline int Engineer_Delay_For_Level(Values const & values, int level, bool & enabled)
	{
		int const lvl = Clamp_Level(level);
		if (!values.Enabled || !values.EngineerSell || values.EngineerSellLevels[lvl] == 0) {
			enabled = false;
			return(0);
		}
		int const delay = values.EngineerSellDelay[lvl];
		if (delay < 0) {
			enabled = false;
			return(0);
		}
		enabled = true;
		return(delay);
	}

	/// True when Multi-Engineer is active and even if all nearby_engineers enter sequentially, every one of them only
	/// deals pre-capture damage and is consumed without any engineer reaching the capture threshold.
	inline bool Engineers_Only_Damage(
		bool multi_engineer,
		bool indestructible,
		int strength,
		int max_strength,
		int nearby_engineers,
		float capture_level,
		float engineer_damage)
	{
		if (nearby_engineers <= 0) {
			return(true);
		}
		if (!multi_engineer || indestructible || max_strength <= 0) {
			return(false);
		}
		int hp = strength;
		int const floor_hp = static_cast<int>(static_cast<double>(max_strength) * (static_cast<double>(capture_level) / 2.0));
		int const desired = static_cast<int>(static_cast<double>(max_strength) * static_cast<double>(engineer_damage));
		for (int i = 0; i < nearby_engineers; i++) {
			double const ratio = static_cast<double>(hp) / static_cast<double>(max_strength);
			if (!(ratio > static_cast<double>(capture_level))) {
				return(false);
			}
			int const max_dmg = std::max(0, hp - floor_hp);
			int const dmg = (engineer_damage > 0.0f) ? std::min(desired, max_dmg) : 0;
			hp = std::max(1, hp - dmg);
		}
		return(true);
	}

	/// True when nearby ready armed defenders/turrets have enough imminent anti-infantry damage to kill the engineer
	/// before it reaches the building. At dist == 0 (on the building perimeter/door), requires overwhelming ready fire.
	constexpr bool Defender_Poised_To_Kill(int eng_hp, int eng_dist, int ready_anti_inf_damage, bool aimed_at_engineer)
	{
		if (eng_hp <= 0) {
			return(true);
		}
		if (ready_anti_inf_damage <= 0) {
			return(false);
		}
		if (eng_dist <= 0) {
			return(aimed_at_engineer && ready_anti_inf_damage >= eng_hp * 2);
		}
		int const volleys = std::clamp(eng_dist, 1, 3);
		int64_t const projected = (int64_t)ready_anti_inf_damage * volleys;
		if (aimed_at_engineer) {
			return(projected >= eng_hp);
		}
		return(projected >= (int64_t)eng_hp * 3 / 2);
	}

	/// Updates the saved watch entry for (building_id, engineer_id) and returns true when the reaction delay has
	/// elapsed and the building should be sold now.
	inline bool Check_Engineer_Sell(
		Record & record,
		Values const & values,
		int level,
		int frame,
		int building_id,
		int engineer_id,
		int dist,
		bool defender_poised,
		bool multi_eng_only_damages)
	{
		bool enabled = false;
		int const delay = Engineer_Delay_For_Level(values, level, enabled);
		if (!enabled || building_id < 0 || engineer_id < 0) {
			return(false);
		}
		int const max_cells = std::max(1, values.EngineerSellCells);
		if (dist > max_cells) {
			return(false);
		}

		EngWatch * found = nullptr;
		for (EngWatch & w : record.Watches) {
			if (w.BuildingId == building_id && w.EngineerId == engineer_id) {
				found = &w;
				break;
			}
		}

		if (found == nullptr) {
			if ((int)record.Watches.size() >= MAX_ENG_WATCH) {
				record.Watches.erase(record.Watches.begin());
			}
			EngWatch added;
			added.BuildingId = building_id;
			added.EngineerId = engineer_id;
			added.SeenFrame = frame;
			added.FirstDist = dist;
			record.Watches.push_back(added);
			found = &record.Watches.back();
		}

		if (frame - found->SeenFrame < delay) {
			return(false);
		}
		// Must not be walking away after the reaction delay, unless already adjacent (dist <= 1).
		if (dist > 1 && dist > found->FirstDist) {
			return(false);
		}
		if (defender_poised || multi_eng_only_damages) {
			return(false);
		}
		return(true);
	}

	/// Removes watch entries whose engineer moved out of range, vanished, or whose building is gone.
	template<typename AliveFn>
	inline bool Prune_Engineer_Watches(Record & record, int max_keep_cells, AliveFn && keep_fn)
	{
		bool changed = false;
		for (size_t i = 0; i < record.Watches.size(); ) {
			EngWatch const & w = record.Watches[i];
			if (!keep_fn(w.BuildingId, w.EngineerId, max_keep_cells)) {
				record.Watches.erase(record.Watches.begin() + (ptrdiff_t)i);
				changed = true;
			} else {
				i++;
			}
		}
		return(changed);
	}

	// -------------------------------------------------------------------------
	// 3. One Construction Yard rebuild, then all-out
	// -------------------------------------------------------------------------

	inline YardAction Decide_Yard_Action(
		Record const & record,
		Values const & values,
		bool has_conyard,
		bool has_mcv_alive_or_building,
		bool can_build_mcv,
		bool can_fund_mcv,
		bool has_viable_combat_production)
	{
		if (!values.Enabled || !values.YardRebuild) {
			return(YardAction::NONE);
		}
		if (record.YardHadAny == 0 || has_conyard || has_mcv_alive_or_building) {
			return(YardAction::NONE);
		}
		if (record.YardMcvState == MCV_ORDERED) {
			return(YardAction::NONE);
		}
		int const max_rebuilds = std::max(0, values.YardRebuildMax);
		if (record.YardRebuilds < max_rebuilds && can_build_mcv && can_fund_mcv) {
			return(YardAction::ORDER_MCV);
		}
		if (record.AllOutDone == 0 && (record.YardRebuilds >= max_rebuilds || !has_viable_combat_production)) {
			return(YardAction::ALL_OUT);
		}
		return(YardAction::NONE);
	}

	// -------------------------------------------------------------------------
	// 4. Harvesters per refinery by field distance
	// -------------------------------------------------------------------------

	inline int Wanted_Harvesters(
		Values const & values,
		int level,
		int const * ref_field_distances,
		int ref_count,
		int current_harvesters,
		bool base_under_attack)
	{
		if (ref_count <= 0) {
			return(0);
		}
		int const lvl = Clamp_Level(level);
		int const base_per_ref = (lvl == 0) ? 1 : 2;
		if (!values.Enabled || !values.HarvestersByDistance) {
			return(ref_count * base_per_ref);
		}

		int const per_ref_cap = std::max(1, (lvl == 0)
			? std::min(values.HarvestersEasyMax, values.HarvestersPerRefMax)
			: values.HarvestersPerRefMax);
		int const close_d = std::max(1, values.HarvCloseCells);
		int const med_d = std::max(close_d, values.HarvMedCells);

		int total = 0;
		for (int i = 0; i < ref_count; i++) {
			int const d = (ref_field_distances != nullptr) ? ref_field_distances[i] : close_d;
			int want_i = base_per_ref;
			if (d < 0) {
				// No known safe Tiberium cell yet: keep 1 harvester per refinery, do not stack distance extras.
				want_i = 1;
			} else if (d <= close_d) {
				want_i = base_per_ref;
			} else if (d <= med_d) {
				want_i = base_per_ref + 1;
			} else {
				want_i = base_per_ref + 2;
			}
			total += std::clamp(want_i, 1, per_ref_cap);
		}

		int const total_cap = std::max(1, values.HarvestersTotalMax);
		total = std::min(total, total_cap);

		// While the home base is actively under attack, do not order extra distance harvesters once every refinery
		// already has at least one working harvester.
		if (base_under_attack && current_harvesters >= ref_count) {
			total = std::min(total, std::max(ref_count, current_harvesters));
		}
		return(total);
	}

	// -------------------------------------------------------------------------
	// 5. Base layout care & paving against subterranean units
	// -------------------------------------------------------------------------

	/// Fills out_x/out_y with the clear exit lane cells directly in front of a War Factory, Barracks, or Refinery door/bib.
	/// For REFINERY, covers the 3-row East dock corridor [bx+bw .. bx+bw+len-1, by .. by+2] matching HarvWait::Lane_Of.
	/// Returns the number of lane cells written (up to max_out).
	inline int Exit_Lane_Cells(
		ExitKind kind,
		int bx,
		int by,
		int bw,
		int bh,
		int lane_len,
		int * out_x,
		int * out_y,
		int max_out)
	{
		if (kind == ExitKind::NONE || out_x == nullptr || out_y == nullptr || max_out <= 0 || lane_len <= 0) {
			return(0);
		}
		int const len = std::min(lane_len, MAX_LANE_LEN);
		if (kind == ExitKind::REFINERY) {
			int const start_x = bx + std::max(1, bw);
			int const cap = std::min(max_out, MAX_LANE_CELLS);
			int written = 0;
			for (int dx = 0; dx < len && written < cap; dx++) {
				for (int dy = 0; dy < 3 && written < cap; dy++) {
					out_x[written] = start_x + dx;
					out_y[written] = by + dy;
					written++;
				}
			}
			return(written);
		}

		int const count = std::min({ len, max_out, MAX_LANE_CELLS });
		int start_x = bx;
		int start_y = by;
		int step_x = 0;
		int step_y = 0;

		switch (kind) {
			case ExitKind::WEAPONS_FACTORY:
				// GAWEAP/NAWEAP (4x3): bib exit is (bx + 3, by + 1), units roll out east (+X) into (bx + 4..6, by + 1).
				start_x = bx + std::max(1, bw);
				start_y = by + (bh >= 3 ? 1 : 0);
				step_x = 1;
				step_y = 0;
				break;

			case ExitKind::GDI_BARRACKS:
				// GAPILE (2x2): door exit cell is (bx + 1, by + 2), soldiers step south (+Y).
				start_x = bx + std::min(1, std::max(0, bw - 1));
				start_y = by + std::max(1, bh);
				step_x = 0;
				step_y = 1;
				break;

			case ExitKind::NOD_BARRACKS:
				// NAHAND (3x2): door exit cell is (bx + 2, by + 2), soldiers step south (+Y).
				start_x = bx + std::min(2, std::max(0, bw - 1));
				start_y = by + std::max(1, bh);
				step_x = 0;
				step_y = 1;
				break;

			case ExitKind::GENERIC_BARRACKS:
				start_x = bx + std::max(0, bw / 2);
				start_y = by + std::max(1, bh);
				step_x = 0;
				step_y = 1;
				break;

			default:
				return(0);
		}

		for (int i = 0; i < count; i++) {
			out_x[i] = start_x + step_x * i;
			out_y[i] = start_y + step_y * i;
		}
		return(count);
	}

	/// Fills out_x/out_y with the outward orthogonal exit cells just beyond the tip of a factory/barracks/refinery exit
	/// lane (excluding cells inside the lane itself). Used to detect 1-cell NRD1 alley pinches (< 2 passable exits).
	inline int Exit_Lane_Tip_Exits(
		ExitKind kind,
		int bx,
		int by,
		int bw,
		int bh,
		int lane_len,
		int * out_x,
		int * out_y,
		int max_out)
	{
		if (kind == ExitKind::NONE || out_x == nullptr || out_y == nullptr || max_out <= 0 || lane_len <= 0) {
			return(0);
		}
		int const len = std::min(lane_len, MAX_LANE_LEN);
		int written = 0;
		auto emit = [&](int x, int y) {
			if (written < max_out) {
				out_x[written] = x;
				out_y[written] = y;
				written++;
			}
		};

		switch (kind) {
			case ExitKind::WEAPONS_FACTORY:
			{
				int const tx = bx + std::max(1, bw) + len - 1;
				int const ty = by + (bh >= 3 ? 1 : 0);
				emit(tx + 1, ty);
				emit(tx, ty - 1);
				emit(tx, ty + 1);
				return(written);
			}

			case ExitKind::GDI_BARRACKS:
			case ExitKind::NOD_BARRACKS:
			case ExitKind::GENERIC_BARRACKS:
			{
				int const tx = (kind == ExitKind::GDI_BARRACKS)
					? bx + std::min(1, std::max(0, bw - 1))
					: ((kind == ExitKind::NOD_BARRACKS)
						? bx + std::min(2, std::max(0, bw - 1))
						: bx + std::max(0, bw / 2));
				int const ty = by + std::max(1, bh) + len - 1;
				emit(tx, ty + 1);
				emit(tx - 1, ty);
				emit(tx + 1, ty);
				return(written);
			}

			case ExitKind::REFINERY:
			{
				int const tx = bx + std::max(1, bw) + len - 1;
				emit(tx + 1, by);
				emit(tx + 1, by + 1);
				emit(tx + 1, by + 2);
				emit(tx, by - 1);
				emit(tx, by + 3);
				return(written);
			}

			default:
				return(0);
		}
	}

	constexpr bool Exit_Lane_Tip_Pinched(int passable_exits)
	{
		return(passable_exits < 2);
	}

	constexpr LayoutReject Combine_Layout_Reject(LayoutReject a, LayoutReject b)
	{
		return(static_cast<int>(a) >= static_cast<int>(b) ? a : b);
	}

	/// True when a candidate rejected placement slot should replace the saved fallback slot:
	/// any fallback beats none, and URBAN_SOFT always beats EXIT_HARD so crowded urban parks
	/// prefer soft road overlap over sealing a War Factory, Barracks, or Refinery exit lane.
	constexpr bool Better_Layout_Fallback(bool has_fallback, LayoutReject current_reject, LayoutReject candidate_reject)
	{
		if (candidate_reject == LayoutReject::NONE) {
			return(false);
		}
		if (!has_fallback) {
			return(true);
		}
		return(static_cast<int>(candidate_reject) < static_cast<int>(current_reject));
	}

	/// True when a cell's bridge deck is a walkable surface for the given mover:
	/// standard bridges are walkable for non-water units; elevated rail decks/ramps are train-only.
	constexpr bool Is_Walkable_Bridge_For(bool is_under_bridge, bool is_elev_rail, bool is_train, bool water_only = false)
	{
		return(!water_only && is_under_bridge && (!is_elev_rail || is_train));
	}

	// -------------------------------------------------------------------------
	// Urban & Tokyo stateless AI helpers (zero AIMemory change, pure integer)
	// -------------------------------------------------------------------------

	constexpr bool Is_Rail_Only_Endpoint(
		bool is_land_railroad,
		bool is_elev_rail_overlay,
		bool is_rail_bridge_overlay,
		bool is_elev_rail_tunnel,
		bool is_further_rail_tunnel,
		bool is_narrow_rail_deck,
		bool is_narrow_rail_span,
		bool is_tile_train_bridge)
	{
		return(is_land_railroad || is_elev_rail_overlay || is_rail_bridge_overlay
			|| is_elev_rail_tunnel || is_further_rail_tunnel
			|| is_narrow_rail_deck || is_narrow_rail_span || is_tile_train_bridge);
	}

	constexpr bool Is_Rail_Only_Crossing(bool from_rail, bool to_rail, bool deck_rail)
	{
		return(from_rail || to_rail || deck_rail);
	}

	constexpr bool Rally_Cell_Allowed(
		bool passable,
		bool on_railroad,
		bool on_tunnel,
		bool under_bridge,
		bool high_bridge_tile,
		bool small_bridge_tile,
		bool canal_bridgehead)
	{
		return(passable && !on_railroad && !on_tunnel && !under_bridge
			&& !high_bridge_tile && !small_bridge_tile && !canal_bridgehead);
	}

	/// Scores candidate rally/hop cells by 3x3 passable openness (0..9) minus ring distance; prefers NRD2 boulevards
	/// and open plazas (open 6..9) over 1-cell NRD1 alleys (open <= 3) while avoiding Tiberium when infantry are present.
	constexpr int Rally_Cell_Score(int open_3x3, int ring, bool tiberium_hazard)
	{
		int const open = open_3x3 < 0 ? 0 : (open_3x3 > 9 ? 9 : open_3x3);
		int const r = ring < 0 ? 0 : ring;
		return(open * 16 - r * 5 - (tiberium_hazard ? 200 : 0));
	}

	constexpr bool Building_Is_Armed(bool weapon_equipped, bool garrison_firing)
	{
		return(weapon_equipped || garrison_firing);
	}

	/// Effective combat worth of a building: base structure worth plus 1.5x occupant cost while garrison-firing.
	constexpr int Building_Effective_Worth(int base_worth, int occupant_cost_sum, bool garrison_firing)
	{
		int const base = base_worth > 0 ? base_worth : 0;
		if (!garrison_firing || occupant_cost_sum <= 0) {
			return(base);
		}
		return(base + static_cast<int>((static_cast<int64_t>(occupant_cost_sum) * 3) / 2));
	}

	/// Effective AIKnowControl danger risk of a building: base structure risk plus summed occupant risk
	/// while garrison-firing (clamped to at least 1 when firing with 0-risk occupants so danger is never 0).
	constexpr int Building_Danger_Risk(int base_risk, int occupant_risk_sum, bool garrison_firing)
	{
		int const base = base_risk > 0 ? base_risk : 0;
		if (!garrison_firing) {
			return(base);
		}
		int const occ = occupant_risk_sum > 0 ? occupant_risk_sum : 1;
		return(base + occ);
	}

	/// True when a cover garrison building still has room below the selective cover cap (Cargo < 3).
	constexpr bool Cover_Garrison_Has_Room(int current_occupants)
	{
		return(current_occupants >= 0 && current_occupants < COVER_GARRISON_MAX_OCCUPANTS);
	}

	/// Returns 2 to breach an enemy-garrisoned structure (IsAssaulter only), 1 to garrison for cover (IsOccupier only,
	/// healthy, not burning, not rail-adjacent), or 0 for none.
	constexpr int Garrison_Opportunity_Action(
		bool is_occupier,
		bool is_assaulter,
		int entry_type,
		bool healthy_for_cover,
		bool burning,
		bool rail_adjacent)
	{
		if (entry_type == 2) {
			return(is_assaulter ? 2 : 0);
		}
		if (entry_type == 1) {
			return((is_occupier && healthy_for_cover && !burning && !rail_adjacent) ? 1 : 0);
		}
		return(0);
	}

	/// True when a passive house's objects/attacks are ignored (skirmish/MP: always; campaign: never).
	constexpr bool Passive_Owner_Ignored(bool passive_owner, bool campaign)
	{
		return(passive_owner && !campaign);
	}

	constexpr bool Active_Enemy_Owner(bool allied, bool passive_owner, bool campaign)
	{
		return(!allied && !Passive_Owner_Ignored(passive_owner, campaign));
	}

	/// True if placing a candidate building [cand_x..cand_x+cand_w-1, cand_y..cand_y+cand_h-1] covers any cell of
	/// the factory's exit lane.
	inline bool Footprint_Blocks_Exit_Lane(
		int cand_x,
		int cand_y,
		int cand_w,
		int cand_h,
		ExitKind fac_kind,
		int fac_x,
		int fac_y,
		int fac_w,
		int fac_h,
		int lane_len)
	{
		if (cand_w <= 0 || cand_h <= 0 || lane_len <= 0 || fac_kind == ExitKind::NONE) {
			return(false);
		}
		int lx[MAX_LANE_CELLS];
		int ly[MAX_LANE_CELLS];
		int const count = Exit_Lane_Cells(fac_kind, fac_x, fac_y, fac_w, fac_h, lane_len, lx, ly, MAX_LANE_CELLS);
		for (int i = 0; i < count; i++) {
			if (lx[i] >= cand_x && lx[i] < cand_x + cand_w && ly[i] >= cand_y && ly[i] < cand_y + cand_h) {
				return(true);
			}
		}
		return(false);
	}

	/// Picks the allowed base quadrant (0..3) that currently has the fewest anti-air structures, tie-breaking by
	/// lowest anti-air defense sum, then quadrant index.
	constexpr int Pick_AA_Quadrant(
		int const (&aa_count)[QUADRANTS],
		int const (&aa_value)[QUADRANTS],
		int allowed_mask,
		int fallback_quadrant)
	{
		int best_q = -1;
		for (int q = 0; q < QUADRANTS; q++) {
			if ((allowed_mask & (1 << q)) == 0) {
				continue;
			}
			if (best_q < 0
				|| aa_count[q] < aa_count[best_q]
				|| (aa_count[q] == aa_count[best_q] && aa_value[q] < aa_value[best_q])) {
				best_q = q;
			}
		}
		return(best_q >= 0 ? best_q : fallback_quadrant);
	}

	constexpr bool Should_Pave_Now(
		Record const & record,
		Values const & values,
		int frame,
		int credits,
		bool personality_paves,
		bool tile_blocks_burrow)
	{
		if (!values.Enabled || !values.PaveAgainstSub || !tile_blocks_burrow) {
			return(false);
		}
		if (!personality_paves && record.SubThreat <= 0) {
			return(false);
		}
		if (credits < values.PaveMinCredits) {
			return(false);
		}
		return(frame >= record.NextPaveFrame);
	}

	// -------------------------------------------------------------------------
	// 6. Field creep & escorted second base
	// -------------------------------------------------------------------------

	struct TibPatch
	{
		int CenterX = -1;
		int CenterY = -1;
		int Cells = 0;
	};

	struct FieldAnalysis
	{
		int LocalCells = 0;
		int CreepX = -1;
		int CreepY = -1;
		int CreepCells = 0;
		int ExpandX = -1;
		int ExpandY = -1;
		int ExpandCells = 0;
	};

	/// Pure field classification from home (home_x, home_y) over seen safe reachable Tiberium patches (e.g. 6x6 sector
	/// buckets of safe reachable Tiberium cells).
	inline FieldAnalysis Classify_Tiberium_Patches(
		Values const & values,
		int home_x,
		int home_y,
		int local_cells,
		TibPatch const * patches,
		int patch_count)
	{
		FieldAnalysis out;
		out.LocalCells = std::max(0, local_cells);
		if (patches == nullptr || patch_count <= 0 || home_x < 0 || home_y < 0) {
			return(out);
		}

		int const creep_min = std::max(1, values.CreepMinCells);
		int const creep_max = std::max(creep_min, values.CreepMaxCells);
		int const creep_need = std::max(1, values.CreepFieldMinCells);
		int const expand_need = std::max(1, values.SecondBaseFieldMinCells);

		int best_creep_score = -1;
		int best_expand_score = INT32_MIN;

		for (int i = 0; i < patch_count; i++) {
			TibPatch const & p = patches[i];
			if (p.Cells <= 0 || p.CenterX < 0 || p.CenterY < 0) {
				continue;
			}
			int const dist = Tile_Distance(home_x, home_y, p.CenterX, p.CenterY);
			if (dist >= creep_min && dist <= creep_max && p.Cells >= creep_need) {
				int const score = p.Cells * 64 - dist;
				if (out.CreepX < 0 || score > best_creep_score) {
					best_creep_score = score;
					out.CreepX = p.CenterX;
					out.CreepY = p.CenterY;
					out.CreepCells = p.Cells;
				}
			} else if (dist > creep_max && p.Cells >= expand_need) {
				// Prefer rich reachable fields that are not unnecessarily across the entire map.
				int const score = p.Cells * 64 - dist;
				if (out.ExpandX < 0 || score > best_expand_score) {
					best_expand_score = score;
					out.ExpandX = p.CenterX;
					out.ExpandY = p.CenterY;
					out.ExpandCells = p.Cells;
				}
			}
		}
		return(out);
	}

	constexpr bool Should_Creep_Toward_Field(Record const & record, Values const & values)
	{
		if (!values.Enabled || !values.BaseCreep) {
			return(false);
		}
		if (record.LocalTibCells < 0 || record.LocalTibCells >= values.CreepThinCells) {
			return(false);
		}
		return(record.CreepX >= 0 && record.CreepY >= 0);
	}

	/// Lower weight wins (matching HouseClass::Where_To_Place_Building): scores candidate inner cells closer to
	/// (target_x, target_y), with mild pull to base centre so structures stay connected.
	constexpr int Creep_Cell_Weight(int base_x, int base_y, int target_x, int target_y, int cell_x, int cell_y, int tie_breaker)
	{
		int const to_target = Tile_Distance(cell_x, cell_y, target_x, target_y);
		int const to_base = Tile_Distance(cell_x, cell_y, base_x, base_y);
		return(tie_breaker + to_target * 1000 + to_base * 125);
	}

	inline bool Should_Order_Second_Base(
		Record const & record,
		Values const & values,
		int level,
		int credits,
		bool under_attack,
		bool has_conyard,
		bool has_mcv_out,
		bool can_build_mcv,
		int frame = 0)
	{
		if (!values.Enabled || !values.SecondBase) {
			return(false);
		}
		if (frame < values.SecondBaseMinFrame) {
			return(false);
		}
		int const lvl = Clamp_Level(level);
		if (values.SecondBaseLevels[lvl] == 0) {
			return(false);
		}
		if (record.SecondBases >= std::max(0, values.SecondBaseMax) || record.ExpandState != MCV_NONE) {
			return(false);
		}
		if (!has_conyard || has_mcv_out || !can_build_mcv || under_attack) {
			return(false);
		}
		if (credits < values.SecondBaseCredits) {
			return(false);
		}
		if (record.LocalTibCells < 0 || record.LocalTibCells >= values.CreepThinCells) {
			return(false);
		}
		// Prefer creeping while a nearby secondary field (18..35 cells) still exists.
		if (values.BaseCreep && record.CreepX >= 0 && record.CreepY >= 0) {
			return(false);
		}
		return(record.ExpandFieldX >= 0 && record.ExpandFieldY >= 0);
	}

	// -------------------------------------------------------------------------
	// 7. Storage: a "new" computer, and any defending in Horde Defence, keeps the human storage rule
	//    (HouseClass::Harvested) and builds silos
	// -------------------------------------------------------------------------

	constexpr int SILO_FREE_LOADS = 2;	// a silo is queued while room is left for fewer than this many full loads
	constexpr int SILO_MAX = 10;		// no more silos than this standing

	/// True when the house should queue a storage building now: it has storage (a refinery), room for fewer than
	/// SILO_FREE_LOADS full harvester loads, fewer than SILO_MAX silos standing, and none already on the way.
	constexpr bool Wants_Silo(int capacity, int stored, int load, int silos, bool pending)
	{
		if (pending || capacity <= 0 || load <= 0 || silos >= SILO_MAX) {
			return(false);
		}
		return(capacity - stored < SILO_FREE_LOADS * load);
	}

	// -------------------------------------------------------------------------
	// Serialization & Digest (AIMemory tag BASE)
	// -------------------------------------------------------------------------

	inline void Write(Record const & record, AIBlock::Writer & out)
	{
		out.Put(RECORD_VERSION);
		int const scalars[] = {
			record.HomeX, record.HomeY,
			record.HeldStructure, record.LowPowerFrame, record.LowPowerCount,
			record.EngSellCount,
			record.YardHadAny, record.YardRebuilds, record.YardMcvState, record.YardMcvType, record.YardMcvId,
			record.YardDeployX, record.YardDeployY, record.AllOutDone,
			record.LastHarvQuota,
			record.LayoutLaneSkips, record.LayoutAASpreads, record.SubThreat, record.NextPaveFrame, record.PavedCells,
			record.FieldScanFrame, record.LocalTibCells, record.CreepX, record.CreepY, record.CreepRefQueued,
			record.CreepPlacements, record.ExpandFieldX, record.ExpandFieldY, record.SecondBases, record.ExpandState,
			record.ExpandMcvType, record.ExpandMcvId, record.ExpandDeployX, record.ExpandDeployY,
			record.ExpandCenterX, record.ExpandCenterY, record.ExpandBuildLeft
		};
		for (int v : scalars) {
			out.Put_Int(v);
		}
		for (int i = 0; i < MAX_ESCORTS; i++) {
			out.Put_Int(record.EscortIds[i]);
		}
		out.Put((uint32_t)record.Watches.size());
		for (EngWatch const & w : record.Watches) {
			out.Put_Int(w.BuildingId);
			out.Put_Int(w.EngineerId);
			out.Put_Int(w.SeenFrame);
			out.Put_Int(w.FirstDist);
		}
	}

	inline bool Read(Record & record, AIBlock::Reader & in)
	{
		record = Record{};
		uint32_t version = 0;
		bool ok = in.Get(version) && version == RECORD_VERSION;
		int * const scalars[] = {
			&record.HomeX, &record.HomeY,
			&record.HeldStructure, &record.LowPowerFrame, &record.LowPowerCount,
			&record.EngSellCount,
			&record.YardHadAny, &record.YardRebuilds, &record.YardMcvState, &record.YardMcvType, &record.YardMcvId,
			&record.YardDeployX, &record.YardDeployY, &record.AllOutDone,
			&record.LastHarvQuota,
			&record.LayoutLaneSkips, &record.LayoutAASpreads, &record.SubThreat, &record.NextPaveFrame, &record.PavedCells,
			&record.FieldScanFrame, &record.LocalTibCells, &record.CreepX, &record.CreepY, &record.CreepRefQueued,
			&record.CreepPlacements, &record.ExpandFieldX, &record.ExpandFieldY, &record.SecondBases, &record.ExpandState,
			&record.ExpandMcvType, &record.ExpandMcvId, &record.ExpandDeployX, &record.ExpandDeployY,
			&record.ExpandCenterX, &record.ExpandCenterY, &record.ExpandBuildLeft
		};
		for (int * field : scalars) {
			ok = ok && in.Get_Int(*field);
		}
		for (int i = 0; ok && i < MAX_ESCORTS; i++) {
			ok = in.Get_Int(record.EscortIds[i]);
		}
		uint32_t watches = 0;
		ok = ok && in.Get(watches) && watches <= (uint32_t)MAX_ENG_WATCH;
		for (uint32_t i = 0; ok && i < watches; i++) {
			EngWatch w;
			ok = in.Get_Int(w.BuildingId) && in.Get_Int(w.EngineerId) && in.Get_Int(w.SeenFrame) && in.Get_Int(w.FirstDist);
			if (ok) {
				record.Watches.push_back(w);
			}
		}
		ok = ok && record.YardMcvState >= MCV_NONE && record.YardMcvState <= MCV_DEPLOYED
			&& record.ExpandState >= MCV_NONE && record.ExpandState <= MCV_DEPLOYED;
		if (!ok) {
			record = Record{};
			return(false);
		}
		return(true);
	}

	inline bool Empty(Record const & record)
	{
		AIBlock::Writer empty;
		Write(Record{}, empty);
		AIBlock::Writer mine;
		Write(record, mine);
		return(empty.Bytes == mine.Bytes);
	}

	/// Frame-check digest of the record: 0 when empty, deterministic non-zero hash otherwise.
	inline uint32_t Digest(Record const & record)
	{
		AIBlock::Writer out;
		Write(record, out);
		AIBlock::Writer empty;
		Write(Record{}, empty);
		if (out.Bytes == empty.Bytes) {
			return(0);
		}
		uint32_t digest = TAG;
		for (size_t at = 0; at + 4 <= out.Bytes.size(); at += 4) {
			uint32_t const word = (uint32_t)out.Bytes[at]
				| ((uint32_t)out.Bytes[at + 1] << 8)
				| ((uint32_t)out.Bytes[at + 2] << 16)
				| ((uint32_t)out.Bytes[at + 3] << 24);
			digest = AIBlock::Mix(digest, word);
		}
		return(digest == 0 ? 1u : digest);
	}
}

class BuildingTypeClass;
class Cell;
class HouseClass;

namespace AIBaseControl
{
	/// Two-tier placement rejection classification (NONE, URBAN_SOFT, EXIT_HARD); defined in code/aibasectl.cpp.
	AIBase::LayoutReject Layout_Reject_Kind(HouseClass const * house, BuildingTypeClass const * type, Cell const & pos);
}
