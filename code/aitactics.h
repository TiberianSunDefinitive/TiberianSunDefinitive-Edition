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
 * Stage 9 Part A of the computer-player overhaul (modernization/docs/_triage/plan-ai-overhaul-v2.md):
 * tactical powers (EMP, Firestorm, Radar Scan), waves timed to an offensive superweapon, retreat for
 * aircraft and fast raiders, fallback to nearby base defences for hurt slow ground units, faction tools
 * (subterranean APC drops, grouped strike aircraft), and far-side raid target scoring. Free of engine
 * types so tests/aitactics runs every rule alone. Saved as the TACT record in AIMemory. Whole numbers only.
 */
namespace AITactics
{
	constexpr uint32_t RECORD_VERSION = 1;
	constexpr int LEVELS = 3;
	constexpr int MAX_COOLDOWNS = 32;
	constexpr int MAX_PASSENGERS = 8;
	constexpr int MAX_FIELDS = 16;

	struct Values
	{
		bool Powers = true;						// AINewPowers=
		int EMPMinWorth = 1500;					// AIEMPMinWorth=: credits disabled before EMP fires
		int FirestormTriggerCells = 5;			// AIFirestormTriggerCells=: cells around a Firestorm wall that trigger activation
		int FirestormMinChargePct = 20;			// AIFirestormMinChargePct=: minimum charge percent required to switch Firestorm on
		int FirestormMinOnFrames = 75;			// AIFirestormMinOnFrames=: minimum frames Firestorm stays on before conserving charge
		int FirestormQuietFrames = 120;			// AIFirestormQuietFrames=: quiet frames before Firestorm switches off to save charge
		int ScanStaleFrames = 900;				// AIScanStaleFrames=: frames unseen before a known base sector warrants a radar scan

		int SuperWaveHold = 600;				// AISuperWaveHold=: max frames a ready wave holds for an almost-charged superweapon
		int LevelSuperWave[LEVELS] = { 0, 0, 1 };	// AILevelSuperWave=: Easy, Medium, Hard

		bool Retreat = true;					// AINewRetreat=
		int RetreatHealthPct = 35;				// AIRetreatHealthPct=: health percent below which aircraft and fast raiders disengage
		int RetreatFastSpeed = 7;				// AIRetreatFastSpeed=: rules Speed= threshold for a fast ground raider
		int RetreatCooldown = 450;				// AIRetreatCooldown=: frames a retreating unit stays off team recruitment
		int FallbackRange = 14;					// AIFallbackRange=: max cells to friendly armed base defences for slow unit fallback
		int FallbackHealthPct = 40;				// AIFallbackHealthPct=: health percent at or below which outnumbered slow units fall back

		bool FactionTools = true;				// AINewFactionTools=
		int SubDropMaxGuard = 600;				// AISubDropMaxGuard=: max seen enemy defence worth near a subterranean drop cell
		int SubDropCooldown = 900;				// AISubDropCooldown=: frames between subterranean drop launches
		int AirStrikeMin = 2;					// AIAirStrikeMin=: ready strike aircraft grouped together for a coordinated run
		int AirGroupWait = 240;					// AIAirGroupWait=: max frames a lone ready strike aircraft waits for a wingman
		int AirThreatRadius = 10;				// AIAirThreatRadius=: cells around a target whose seen anti-air is summed
		int AirMaxThreatPct = 150;				// AIAirMaxThreatPct=: max local anti-air worth as a percent of the strike group's worth

		bool SearchFields = true;				// AISearchFields=: Stage 1b Tiberium fields, crossings, age scoring, allied split
		int SearchFieldRadius = 12;				// AISearchFieldRadius=: cells within which Tiberium tiles merge into one field centre
		int SearchAgeFramesPerCell = 30;		// AISearchAgeFramesPerCell=: frames unseen worth one cell of travel in secondary search
	};

	enum : int { COOLDOWN_NONE = 0, COOLDOWN_RETREAT = 1, COOLDOWN_FALLBACK = 2 };

	enum : int { SUB_NONE = 0, SUB_LOADING = 1, SUB_MOVING = 2, SUB_UNLOADING = 3 };

	enum : int { FS_NONE = 0, FS_ACTIVATE = 1, FS_DEACTIVATE = 2 };

	enum : int
	{
		SCAN_NONE = 0,
		SCAN_WALL_START = 1,
		SCAN_UNKNOWN_START = 2,
		SCAN_CLOAK_BASE = 3,
		SCAN_STALE_BASE = 4,
		SCAN_UNSEEN_FIELD = 5,
	};

	enum : int
	{
		SW_KIND_NONE = 0,
		SW_KIND_EMP = 1,
		SW_KIND_CHEM = 2,
		SW_KIND_MULTI = 3,
		SW_KIND_ION = 4,
	};

	enum : int
	{
		SWHOLD_NONE = 0,
		SWHOLD_WAIT = 1,
		SWHOLD_FIRE_AND_GO = 2,
		SWHOLD_GO = 3,
	};

	enum : int
	{
		UNIT_IGNORE = 0,
		UNIT_AIRCRAFT = 1,
		UNIT_FAST_RAIDER = 2,
		UNIT_SLOW_GROUND = 3,
	};

	enum : int
	{
		TACTIC_STAY = 0,
		TACTIC_RETREAT_REARM = 1,
		TACTIC_RETREAT_HURT = 2,
		TACTIC_FALLBACK = 3,
	};

	struct CooldownEntry
	{
		int Id = -1;
		int Until = -1;
		int Kind = COOLDOWN_NONE;

		bool operator==(CooldownEntry const & other) const = default;
	};

	struct FieldCell
	{
		int X = 0;
		int Y = 0;

		bool operator==(FieldCell const & other) const = default;
	};

	struct Record
	{
		int SetupKnown = 0;
		uint32_t SetupNodMask = 0;
		uint32_t SeenNodMask = 0;

		int FieldsKnown = 0;
		std::vector<FieldCell> Fields;

		int ScanX = -1;
		int ScanY = -1;
		int ScanRadius = 0;
		int ScanUntil = -1;

		int FirestormOnAt = -1;
		int FirestormThreatAt = -1;

		int SwHoldArmy = -1;
		int SwHoldPhase = 0;
		int SwHoldStart = -1;
		int SwHoldUntil = -1;
		int SwSuperSlot = -1;
		int SwFiredArmy = -1;

		std::vector<CooldownEntry> Cooldowns;
		std::vector<int> UnhealedRetreats;

		int SubState = SUB_NONE;
		int SubApcId = -1;
		int SubTargetId = -1;
		int SubTargetX = -1;
		int SubTargetY = -1;
		int SubStartedAt = -1;
		int SubNextAt = -1;
		std::vector<int> SubPassengers;

		int AirWaitSince = -1;
		int AirNextAt = -1;

		int EmpShots = 0;
		int FirestormOns = 0;
		int FirestormOffs = 0;
		int RadarScans = 0;
		int SuperWaveHolds = 0;
		int SuperWaveFires = 0;
		int Retreats = 0;
		int Fallbacks = 0;
		int SubDrops = 0;
		int AirStrikes = 0;

		bool operator==(Record const & other) const = default;
	};

	inline int Isqrt(int64_t value)
	{
		if (value <= 0) {
			return(0);
		}
		int64_t root = 0;
		int64_t bit = (int64_t)1 << 62;
		while (bit > value) {
			bit >>= 2;
		}
		while (bit != 0) {
			if (value >= root + bit) {
				value -= root + bit;
				root = (root >> 1) + bit;
			} else {
				root >>= 1;
			}
			bit >>= 2;
		}
		return((int)root);
	}

	inline int Straight(int x1, int y1, int x2, int y2)
	{
		int64_t const dx = x2 - x1;
		int64_t const dy = y2 - y1;
		return(Isqrt(dx * dx + dy * dy));
	}

	constexpr int Cell_Distance(int x1, int y1, int x2, int y2)
	{
		int const dx = x1 > x2 ? x1 - x2 : x2 - x1;
		int const dy = y1 > y2 ? y1 - y2 : y2 - y1;
		return(dx > dy ? dx + dy / 2 : dy + dx / 2);
	}

	constexpr int Speed_Scaled(int speed)
	{
		int const clamped = speed < 0 ? 0 : (speed > 100 ? 100 : speed);
		int const scaled = clamped * 256 / 100;
		return(scaled > 255 ? 255 : scaled);
	}

	inline int64_t Point_Segment_Distance_Sq(int ax, int ay, int bx, int by, int px, int py)
	{
		int64_t const dx = bx - ax;
		int64_t const dy = by - ay;
		int64_t const len2 = dx * dx + dy * dy;
		if (len2 <= 0) {
			int64_t const ex = px - ax;
			int64_t const ey = py - ay;
			return(ex * ex + ey * ey);
		}
		int64_t t = (int64_t)(px - ax) * dx + (int64_t)(py - ay) * dy;
		t = std::clamp<int64_t>(t, 0, len2);
		int64_t const nx = ax + dx * t / len2;
		int64_t const ny = ay + dy * t / len2;
		int64_t const ex = px - nx;
		int64_t const ey = py - ny;
		return(ex * ex + ey * ey);
	}

	// --- 1a. EMP targeting ---

	struct EmpCannon
	{
		int Id = -1;
		int X = 0;
		int Y = 0;
		int RangeCells = 0;
		int SpreadCells = 0;
	};

	struct EmpObject
	{
		int X = 0;
		int Y = 0;
		int Worth = 0;
		bool Enemy = true;
	};

	struct EmpPick
	{
		bool Valid = false;
		int X = -1;
		int Y = -1;
		int EnemyWorth = 0;
		int OwnWorth = 0;
		int Count = 0;
		int CannonId = -1;
		int Score = 0;
	};

	// True when target cell (tx,ty) lies strictly within an EMP cannon's Euclidean weapon range (matching suprtype.cpp).
	constexpr bool Emp_Cannon_Reaches(EmpCannon const & cannon, int tx, int ty)
	{
		if (cannon.RangeCells <= 0) {
			return(false);
		}
		int64_t const dx = tx - cannon.X;
		int64_t const dy = ty - cannon.Y;
		return(dx * dx + dy * dy < (int64_t)cannon.RangeCells * cannon.RangeCells);
	}

	/*
	 * Scores candidate EMP blast centres (each seen enemy target's cell) within the house's powered
	 * EMP cannon range. Excludes any aim cell where own/allied units in the circular blast radius are
	 * worth half or more of the disabled enemy value, or where enemy value is below min_worth.
	 */
	inline EmpPick Pick_EMP_Target(std::vector<EmpCannon> const & cannons, std::vector<EmpObject> const & objects, int min_worth)
	{
		EmpPick best;
		min_worth = std::max(1, min_worth);
		if (cannons.empty() || objects.empty()) {
			return(best);
		}
		for (EmpObject const & centre : objects) {
			if (!centre.Enemy || centre.Worth <= 0) {
				continue;
			}
			int cannon_id = -1;
			int spread = 0;
			int64_t nearest_cannon_sq = 0;
			for (EmpCannon const & cannon : cannons) {
				if (cannon.RangeCells <= 0 || cannon.SpreadCells <= 0 || !Emp_Cannon_Reaches(cannon, centre.X, centre.Y)) {
					continue;
				}
				int64_t const cdx = centre.X - cannon.X;
				int64_t const cdy = centre.Y - cannon.Y;
				int64_t const dist_sq = cdx * cdx + cdy * cdy;
				if (cannon_id < 0 || dist_sq < nearest_cannon_sq) {
					cannon_id = cannon.Id;
					spread = cannon.SpreadCells;
					nearest_cannon_sq = dist_sq;
				}
			}
			if (cannon_id < 0) {
				continue;
			}
			int const spread_sq = spread * spread;
			int enemy_worth = 0;
			int own_worth = 0;
			int count = 0;
			for (EmpObject const & item : objects) {
				if (item.Worth <= 0) {
					continue;
				}
				int const dx = item.X - centre.X;
				int const dy = item.Y - centre.Y;
				if (dx * dx + dy * dy > spread_sq) {
					continue;
				}
				if (item.Enemy) {
					enemy_worth += item.Worth;
					count++;
				} else {
					own_worth += item.Worth;
				}
			}
			if (enemy_worth < min_worth || (int64_t)own_worth * 2 >= (int64_t)enemy_worth) {
				continue;
			}
			int const score = enemy_worth - own_worth;
			if (!best.Valid || score > best.Score || (score == best.Score && enemy_worth > best.EnemyWorth)) {
				best.Valid = true;
				best.X = centre.X;
				best.Y = centre.Y;
				best.EnemyWorth = enemy_worth;
				best.OwnWorth = own_worth;
				best.Count = count;
				best.CannonId = cannon_id;
				best.Score = score;
			}
		}
		return(best);
	}

	// --- 1b. Firestorm Defense ---

	struct WallPoint
	{
		int X = 0;
		int Y = 0;
	};

	struct IncomingThreat
	{
		int FromX = 0;
		int FromY = 0;
		int ToX = 0;
		int ToY = 0;
		bool IsMissile = false;
	};

	inline int Firestorm_Charge_Pct(bool is_draining, bool is_ready, int control_val, int recharge_time, int drain_ratio)
	{
		if (recharge_time <= 0) {
			return(is_ready || is_draining ? 100 : 0);
		}
		if (is_draining) {
			int64_t const max_drain = (int64_t)recharge_time * std::max(1, drain_ratio);
			return((int)std::clamp<int64_t>((int64_t)std::max(0, control_val) * 100 / max_drain, 0, 100));
		}
		if (!is_ready) {
			return(0);
		}
		int const charged = std::clamp(recharge_time - std::max(0, control_val), 0, recharge_time);
		return((int)((int64_t)charged * 100 / recharge_time));
	}

	inline bool Threatens_Firestorm_Walls(std::vector<WallPoint> const & walls, std::vector<IncomingThreat> const & threats, int trigger_cells)
	{
		if (walls.empty() || threats.empty()) {
			return(false);
		}
		trigger_cells = std::max(1, trigger_cells);
		for (IncomingThreat const & threat : threats) {
			for (WallPoint const & wall : walls) {
				if (Cell_Distance(threat.ToX, threat.ToY, wall.X, wall.Y) <= trigger_cells) {
					return(true);
				}
				if (threat.IsMissile) {
					if (Cell_Distance(threat.FromX, threat.FromY, wall.X, wall.Y) <= trigger_cells) {
						return(true);
					}
					if (Point_Segment_Distance_Sq(threat.FromX, threat.FromY, threat.ToX, threat.ToY, wall.X, wall.Y) <= 4) {
						return(true);
					}
				}
			}
		}
		return(false);
	}

	inline int Firestorm_Decide(bool active_now, bool is_ready, bool has_walls, bool threatened, int charge_pct, int frame,
		int on_at, int threat_at, Values const & values)
	{
		if (!active_now) {
			if (!is_ready || !has_walls || !threatened || charge_pct < std::max(1, values.FirestormMinChargePct)) {
				return(FS_NONE);
			}
			return(FS_ACTIVATE);
		}
		if (!has_walls) {
			return(FS_DEACTIVATE);
		}
		if (threatened) {
			return(FS_NONE);
		}
		if (on_at >= 0 && frame - on_at < std::max(0, values.FirestormMinOnFrames)) {
			return(FS_NONE);
		}
		int const last_threat = threat_at >= 0 ? threat_at : on_at;
		if (last_threat >= 0 && frame - last_threat < std::max(0, values.FirestormQuietFrames)) {
			return(FS_NONE);
		}
		return(FS_DEACTIVATE);
	}

	// --- 1c. Radar Scan ---

	struct ScanCandidate
	{
		int Kind = SCAN_NONE;
		int X = -1;
		int Y = -1;
		int Age = 0;
		int Distance = 0;
	};

	inline char const * Scan_Why_Name(int kind)
	{
		switch (kind) {
			case SCAN_WALL_START: return("unconfirmed_start");
			case SCAN_UNKNOWN_START: return("unknown_start");
			case SCAN_CLOAK_BASE: return("cloaked_base");
			case SCAN_STALE_BASE: return("stale_base");
			case SCAN_UNSEEN_FIELD: return("unseen_field");
			default: return("none");
		}
	}

	/*
	 * Picks the best target for a ready Radar Scan:
	 * 1. Unconfirmed/probable start needing a look over walls (settled honestly by the real reveal),
	 * 2. Unknown start not yet visited,
	 * 3. Suspected cloaked or partially destroyed enemy base,
	 * 4. Longest-unseen known enemy base sector (at least stale_min_frames old),
	 * 5. Unseen Tiberium field or crossing when enemies remain unfound.
	 */
	inline int Pick_Radar_Scan(std::vector<ScanCandidate> const & candidates, int stale_min_frames)
	{
		int best = -1;
		int best_rank = 999;
		int64_t best_score = INT64_MIN;
		stale_min_frames = std::max(0, stale_min_frames);
		for (int index = 0; index < (int)candidates.size(); index++) {
			ScanCandidate const & c = candidates[index];
			if (c.Kind <= SCAN_NONE || c.Kind > SCAN_UNSEEN_FIELD) {
				continue;
			}
			if (c.Kind == SCAN_STALE_BASE && c.Age < stale_min_frames) {
				continue;
			}
			int const rank = c.Kind;
			int64_t const score = (c.Kind == SCAN_WALL_START || c.Kind == SCAN_UNKNOWN_START)
				? -(int64_t)c.Distance
				: ((int64_t)c.Age - (int64_t)c.Distance * 15);
			if (rank < best_rank || (rank == best_rank && score > best_score)) {
				best = index;
				best_rank = rank;
				best_score = score;
			}
		}
		return(best);
	}

	// --- 2. Superweapon-timed wave ---

	constexpr bool Level_Allows_Super_Wave(Values const & values, int level)
	{
		int const idx = level < 0 ? 0 : (level >= LEVELS ? LEVELS - 1 : level);
		return(values.SuperWaveHold > 0 && values.LevelSuperWave[idx] != 0);
	}

	struct SuperCandidate
	{
		int Slot = -1;
		int Kind = SW_KIND_NONE;
		int FramesLeft = -1;
		bool InRange = false;
	};

	inline int Pick_Wave_Super(std::vector<SuperCandidate> const & supers, int max_hold)
	{
		int best = -1;
		int best_left = max_hold + 1;
		int best_kind = SW_KIND_NONE;
		max_hold = std::max(0, max_hold);
		for (int index = 0; index < (int)supers.size(); index++) {
			SuperCandidate const & s = supers[index];
			if (!s.InRange || s.Kind <= SW_KIND_NONE || s.FramesLeft < 0 || s.FramesLeft > max_hold) {
				continue;
			}
			if (best < 0 || s.FramesLeft < best_left || (s.FramesLeft == best_left && s.Kind > best_kind)) {
				best = index;
				best_left = s.FramesLeft;
				best_kind = s.Kind;
			}
		}
		return(best);
	}

	/*
	 * Decides what a wave ready to leave home or staging does when an offensive superweapon is near ready:
	 * - SWHOLD_WAIT: hold the wave (up to max_hold frames from SwHoldStart) while FramesLeft > 0;
	 * - SWHOLD_FIRE_AND_GO: superweapon is ready (FramesLeft == 0), fire it on the wave's target cluster and commit;
	 * - SWHOLD_GO: no superweapon within max_hold, under fire at staging, or hold budget spent — proceed normally.
	 */
	inline int Wave_Super_Step(Record & record, int army_id, int phase, int frame, bool under_fire,
		SuperCandidate const * super, int max_hold)
	{
		max_hold = std::max(0, max_hold);
		if (army_id < 0 || max_hold <= 0 || record.SwFiredArmy == army_id) {
			return(SWHOLD_GO);
		}
		if (under_fire) {
			if (record.SwHoldArmy == army_id) {
				record.SwHoldArmy = -1;
				record.SwSuperSlot = -1;
			}
			if (super != nullptr && super->InRange && super->FramesLeft == 0) {
				record.SwFiredArmy = army_id;
				record.SuperWaveFires++;
				return(SWHOLD_FIRE_AND_GO);
			}
			return(SWHOLD_GO);
		}
		if (super == nullptr || !super->InRange || super->FramesLeft < 0 || super->FramesLeft > max_hold) {
			if (record.SwHoldArmy == army_id) {
				record.SwHoldArmy = -1;
				record.SwSuperSlot = -1;
			}
			return(SWHOLD_GO);
		}
		if (super->FramesLeft == 0) {
			record.SwHoldArmy = -1;
			record.SwSuperSlot = -1;
			record.SwFiredArmy = army_id;
			record.SuperWaveFires++;
			return(SWHOLD_FIRE_AND_GO);
		}
		if (record.SwHoldArmy != army_id || record.SwHoldPhase != phase) {
			record.SwHoldArmy = army_id;
			record.SwHoldPhase = phase;
			record.SwHoldStart = frame;
			record.SwHoldUntil = frame + std::min(max_hold, super->FramesLeft);
			record.SwSuperSlot = super->Slot;
			record.SuperWaveHolds++;
			return(SWHOLD_WAIT);
		}
		if (frame - record.SwHoldStart >= max_hold) {
			record.SwHoldArmy = -1;
			record.SwSuperSlot = -1;
			return(SWHOLD_GO);
		}
		record.SwSuperSlot = super->Slot;
		record.SwHoldUntil = std::min(record.SwHoldStart + max_hold, frame + super->FramesLeft);
		return(SWHOLD_WAIT);
	}

	// --- 3. Retreat & Fallback ---

	struct UnitFacts
	{
		bool Armed = false;
		bool IsAircraft = false;
		bool IsHarvester = false;
		bool IsDeployer = false;
		bool IsEngineer = false;
		bool IsLoaner = false;
		bool HasCargo = false;
		bool InRaidOrSmallTeam = false;
		bool AllOut = false;
		bool CanRepair = true;
		bool CanRearm = true;
		bool RetreatedUnhealed = false;
		int Speed = 0;
		int HealthPct = 100;
		int Ammo = -1;
		int MaxAmmo = 0;
	};

	inline int Classify_Unit(UnitFacts const & facts, Values const & values)
	{
		if (facts.IsLoaner || facts.IsHarvester || facts.IsDeployer || facts.IsEngineer || facts.HasCargo || !facts.Armed) {
			return(UNIT_IGNORE);
		}
		if (facts.IsAircraft) {
			return(UNIT_AIRCRAFT);
		}
		if (facts.InRaidOrSmallTeam && facts.Speed >= Speed_Scaled(values.RetreatFastSpeed)) {
			return(UNIT_FAST_RAIDER);
		}
		return(UNIT_SLOW_GROUND);
	}

	inline int Decide_Retreat(UnitFacts const & facts, bool near_friendly_defence, bool outnumbered, Values const & values)
	{
		int const kind = Classify_Unit(facts, values);
		if (kind == UNIT_IGNORE) {
			return(TACTIC_STAY);
		}
		int const retreat_hp = std::clamp(values.RetreatHealthPct, 1, 99);
		if (kind == UNIT_AIRCRAFT) {
			if (facts.MaxAmmo > 0 && facts.Ammo == 0 && facts.CanRearm) {
				return(TACTIC_RETREAT_REARM);
			}
			if (facts.HealthPct < retreat_hp && facts.CanRepair && !facts.RetreatedUnhealed) {
				return(TACTIC_RETREAT_HURT);
			}
			return(TACTIC_STAY);
		}
		if (kind == UNIT_FAST_RAIDER) {
			if (facts.HealthPct < retreat_hp && facts.CanRepair && !facts.RetreatedUnhealed) {
				return(TACTIC_RETREAT_HURT);
			}
			return(TACTIC_STAY);
		}
		// Slow ground unit: never falls back during an all-out remnant push.
		if (facts.AllOut || !near_friendly_defence) {
			return(TACTIC_STAY);
		}
		int const fallback_hp = std::clamp(values.FallbackHealthPct, 1, 99);
		if (facts.HealthPct <= fallback_hp && (outnumbered || facts.HealthPct < retreat_hp)) {
			return(TACTIC_FALLBACK);
		}
		return(TACTIC_STAY);
	}

	/*
	 * Computes a cell step_cells behind a friendly base defence at (dx,dy) relative to the enemy at (ex,ey),
	 * or toward home (hx,hy) when enemy and defence coincide.
	 */
	inline void Fallback_Point(int ex, int ey, int dx, int dy, int hx, int hy, int step_cells, int & out_x, int & out_y)
	{
		step_cells = std::max(1, step_cells);
		int vx = dx - ex;
		int vy = dy - ey;
		int len = Straight(ex, ey, dx, dy);
		if (len <= 0) {
			vx = hx - dx;
			vy = hy - dy;
			len = Straight(dx, dy, hx, hy);
		}
		if (len <= 0) {
			out_x = dx;
			out_y = dy;
			return;
		}
		out_x = dx + (int)((int64_t)vx * step_cells / len);
		out_y = dy + (int)((int64_t)vy * step_cells / len);
	}

	inline bool Is_On_Cooldown(Record const & record, int id, int frame, int * kind_out = nullptr)
	{
		for (CooldownEntry const & entry : record.Cooldowns) {
			if (entry.Id == id && frame < entry.Until) {
				if (kind_out != nullptr) {
					*kind_out = entry.Kind;
				}
				return(true);
			}
		}
		return(false);
	}

	inline int Set_Cooldown(Record & record, int id, int kind, int until)
	{
		for (CooldownEntry & entry : record.Cooldowns) {
			if (entry.Id == id) {
				entry.Kind = kind;
				entry.Until = until;
				return(-1);
			}
		}
		int evicted = -1;
		if ((int)record.Cooldowns.size() >= MAX_COOLDOWNS) {
			evicted = record.Cooldowns.front().Id;
			record.Cooldowns.erase(record.Cooldowns.begin());
		}
		record.Cooldowns.push_back(CooldownEntry{ id, until, kind });
		return(evicted);
	}

	inline bool Has_Unhealed_Retreat(Record const & record, int id)
	{
		return(std::find(record.UnhealedRetreats.begin(), record.UnhealedRetreats.end(), id) != record.UnhealedRetreats.end());
	}

	inline void Mark_Unhealed_Retreat(Record & record, int id)
	{
		if (id < 0 || Has_Unhealed_Retreat(record, id)) {
			return;
		}
		if ((int)record.UnhealedRetreats.size() >= MAX_COOLDOWNS) {
			record.UnhealedRetreats.erase(record.UnhealedRetreats.begin());
		}
		record.UnhealedRetreats.push_back(id);
	}

	inline bool Clear_Unhealed_Retreat(Record & record, int id)
	{
		auto const it = std::find(record.UnhealedRetreats.begin(), record.UnhealedRetreats.end(), id);
		if (it == record.UnhealedRetreats.end()) {
			return(false);
		}
		record.UnhealedRetreats.erase(it);
		return(true);
	}

	inline bool Prune_Cooldowns(Record & record, int frame, std::vector<int> * expired_ids = nullptr)
	{
		size_t const before = record.Cooldowns.size();
		for (size_t index = record.Cooldowns.size(); index-- > 0; ) {
			if (frame >= record.Cooldowns[index].Until) {
				if (expired_ids != nullptr) {
					expired_ids->push_back(record.Cooldowns[index].Id);
				}
				record.Cooldowns.erase(record.Cooldowns.begin() + index);
			}
		}
		return(record.Cooldowns.size() != before);
	}

	// --- 4. Faction tools (subterranean drops & aircraft strike leader) ---

	constexpr bool Is_Subterranean_Transport(bool is_subterranean, int max_passengers, bool is_harvester, bool deploys)
	{
		return(is_subterranean && max_passengers > 0 && !is_harvester && !deploys);
	}

	struct SubdropCandidate
	{
		int BuildingId = -1;
		int SurfaceX = -1;
		int SurfaceY = -1;
		int Priority = 0;
		int GuardWorth = 0;
		int Distance = 0;
		bool CanBurrow = false;
	};

	inline int Pick_Subdrop_Target(std::vector<SubdropCandidate> const & candidates, int max_guard)
	{
		int best = -1;
		int64_t best_score = INT64_MIN;
		max_guard = std::max(0, max_guard);
		for (int index = 0; index < (int)candidates.size(); index++) {
			SubdropCandidate const & c = candidates[index];
			if (!c.CanBurrow || c.BuildingId < 0 || c.Priority <= 0 || c.GuardWorth > max_guard) {
				continue;
			}
			int64_t const score = (int64_t)c.Priority * 10 - (int64_t)c.GuardWorth - (int64_t)c.Distance * 2;
			if (best < 0 || score > best_score) {
				best = index;
				best_score = score;
			}
		}
		return(best);
	}

	constexpr bool Is_Strike_Aircraft(bool is_aircraft, bool armed, bool is_dropship, bool is_carryall, int max_passengers, bool is_loaner)
	{
		return(is_aircraft && armed && !is_dropship && !is_carryall && max_passengers <= 0 && !is_loaner);
	}

	struct AirTargetCandidate
	{
		int TargetId = -1;
		int X = -1;
		int Y = -1;
		int Value = 0;
		int LocalAA = 0;
		int Distance = 0;
	};

	inline int Pick_Air_Strike_Target(std::vector<AirTargetCandidate> const & candidates, int strike_worth, int max_threat_pct)
	{
		int best = -1;
		int64_t best_score = INT64_MIN;
		strike_worth = std::max(1, strike_worth);
		max_threat_pct = std::max(0, max_threat_pct);
		for (int index = 0; index < (int)candidates.size(); index++) {
			AirTargetCandidate const & c = candidates[index];
			if (c.TargetId < 0 || c.Value <= 0) {
				continue;
			}
			if ((int64_t)std::max(0, c.LocalAA) * 100 > (int64_t)strike_worth * max_threat_pct) {
				continue;
			}
			int64_t const score = (int64_t)c.Value * 100 / (100 + std::max(0, c.LocalAA) / 10) - c.Distance;
			if (best < 0 || score > best_score) {
				best = index;
				best_score = score;
			}
		}
		return(best);
	}

	// --- 5a. Far-side wave raid target scoring ---

	/*
	 * Scores an economic raid target at (tx,ty) relative to the main wave marching from (hx,hy) toward
	 * enemy base (bx,by). Targets on the far side of (bx,by) along the wave vector score highest up to
	 * the back-line perimeter (28 cells); targets further outside the attacked base take a distance
	 * penalty so the raid hits the attacked base's back-line economy rather than wandering across the map.
	 */
	inline int Score_Far_Raid_Target(int hx, int hy, int bx, int by, int tx, int ty, bool is_harvester)
	{
		int const base_dist = Straight(hx, hy, bx, by);
		int const from_base = Straight(bx, by, tx, ty);
		int along = 0;
		int lateral = 0;
		if (base_dist > 0) {
			int64_t const vx = bx - hx;
			int64_t const vy = by - hy;
			along = (int)(((int64_t)(tx - bx) * vx + (int64_t)(ty - by) * vy) / base_dist);
			lateral = (int)(std::llabs((int64_t)(tx - bx) * (-vy) + (int64_t)(ty - by) * vx) / base_dist);
		} else {
			along = Straight(hx, hy, tx, ty);
		}
		int const clamped_along = std::clamp(along, -35, 28);
		int const excess = std::max(0, from_base - 28);
		return(clamped_along * 12 + std::min(lateral, 20) * 3 - excess * 20 + (is_harvester ? 25 : 0));
	}

	// --- Serialization & Digest (record TACT) ---

	inline void Write(Record const & record, AIBlock::Writer & out)
	{
		out.Put(RECORD_VERSION);
		out.Put_Int(record.SetupKnown);
		out.Put(record.SetupNodMask);
		out.Put(record.SeenNodMask);
		out.Put_Int(record.FieldsKnown);
		int const fields[] = {
			record.ScanX, record.ScanY, record.ScanRadius, record.ScanUntil,
			record.FirestormOnAt, record.FirestormThreatAt,
			record.SwHoldArmy, record.SwHoldPhase, record.SwHoldStart, record.SwHoldUntil, record.SwSuperSlot, record.SwFiredArmy,
			record.SubState, record.SubApcId, record.SubTargetId, record.SubTargetX, record.SubTargetY, record.SubStartedAt, record.SubNextAt,
			record.AirWaitSince, record.AirNextAt,
			record.EmpShots, record.FirestormOns, record.FirestormOffs, record.RadarScans,
			record.SuperWaveHolds, record.SuperWaveFires, record.Retreats, record.Fallbacks, record.SubDrops, record.AirStrikes
		};
		for (int field : fields) {
			out.Put_Int(field);
		}
		out.Put((uint32_t)record.Fields.size());
		for (FieldCell const & fc : record.Fields) {
			out.Put_Int(fc.X);
			out.Put_Int(fc.Y);
		}
		out.Put((uint32_t)record.Cooldowns.size());
		for (CooldownEntry const & entry : record.Cooldowns) {
			out.Put_Int(entry.Id);
			out.Put_Int(entry.Until);
			out.Put_Int(entry.Kind);
		}
		out.Put((uint32_t)record.UnhealedRetreats.size());
		for (int id : record.UnhealedRetreats) {
			out.Put_Int(id);
		}
		out.Put((uint32_t)record.SubPassengers.size());
		for (int id : record.SubPassengers) {
			out.Put_Int(id);
		}
	}

	inline bool Read(Record & record, AIBlock::Reader & in)
	{
		record = Record{};
		uint32_t version = 0;
		bool ok = in.Get(version) && version == RECORD_VERSION
			&& in.Get_Int(record.SetupKnown) && in.Get(record.SetupNodMask) && in.Get(record.SeenNodMask)
			&& in.Get_Int(record.FieldsKnown);
		int * const fields[] = {
			&record.ScanX, &record.ScanY, &record.ScanRadius, &record.ScanUntil,
			&record.FirestormOnAt, &record.FirestormThreatAt,
			&record.SwHoldArmy, &record.SwHoldPhase, &record.SwHoldStart, &record.SwHoldUntil, &record.SwSuperSlot, &record.SwFiredArmy,
			&record.SubState, &record.SubApcId, &record.SubTargetId, &record.SubTargetX, &record.SubTargetY, &record.SubStartedAt, &record.SubNextAt,
			&record.AirWaitSince, &record.AirNextAt,
			&record.EmpShots, &record.FirestormOns, &record.FirestormOffs, &record.RadarScans,
			&record.SuperWaveHolds, &record.SuperWaveFires, &record.Retreats, &record.Fallbacks, &record.SubDrops, &record.AirStrikes
		};
		for (int * field : fields) {
			ok = ok && in.Get_Int(*field);
		}
		uint32_t field_count = 0;
		ok = ok && in.Get(field_count) && field_count <= (uint32_t)MAX_FIELDS;
		for (uint32_t i = 0; ok && i < field_count; i++) {
			FieldCell fc;
			ok = in.Get_Int(fc.X) && in.Get_Int(fc.Y);
			if (ok) {
				record.Fields.push_back(fc);
			}
		}
		uint32_t cooldowns = 0;
		ok = ok && in.Get(cooldowns) && cooldowns <= (uint32_t)MAX_COOLDOWNS;
		for (uint32_t i = 0; ok && i < cooldowns; i++) {
			CooldownEntry entry;
			ok = in.Get_Int(entry.Id) && in.Get_Int(entry.Until) && in.Get_Int(entry.Kind);
			if (ok) {
				record.Cooldowns.push_back(entry);
			}
		}
		uint32_t unhealed = 0;
		ok = ok && in.Get(unhealed) && unhealed <= (uint32_t)MAX_COOLDOWNS;
		for (uint32_t i = 0; ok && i < unhealed; i++) {
			int id = -1;
			ok = in.Get_Int(id);
			if (ok) {
				record.UnhealedRetreats.push_back(id);
			}
		}
		uint32_t passengers = 0;
		ok = ok && in.Get(passengers) && passengers <= (uint32_t)MAX_PASSENGERS;
		for (uint32_t i = 0; ok && i < passengers; i++) {
			int id = -1;
			ok = in.Get_Int(id);
			if (ok) {
				record.SubPassengers.push_back(id);
			}
		}
		ok = ok && record.SubState >= SUB_NONE && record.SubState <= SUB_UNLOADING;
		if (!ok) {
			record = Record{};
			return(false);
		}
		return(true);
	}

	inline bool Empty(Record const & record)
	{
		return(record == Record{});
	}

	inline uint32_t Digest(Record const & record)
	{
		if (Empty(record)) {
			return(0);
		}
		AIBlock::Writer out;
		Write(record, out);
		uint32_t digest = 0x54414354u;
		for (size_t at = 0; at + 4 <= out.Bytes.size(); at += 4) {
			uint32_t const word = (uint32_t)out.Bytes[at] | ((uint32_t)out.Bytes[at + 1] << 8)
				| ((uint32_t)out.Bytes[at + 2] << 16) | ((uint32_t)out.Bytes[at + 3] << 24);
			digest = AIBlock::Mix(digest, word);
		}
		return(digest == 0 ? 1u : digest);
	}
}
