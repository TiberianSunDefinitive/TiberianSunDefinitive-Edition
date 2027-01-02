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
#include <cctype>
#include <cstdint>
#include <cstring>

/// <summary>
/// Pure-integer deterministic shared pedestrian navigation, Tokyo LHT sub-lane
/// steering, pure-pursuit cornering, 1-cell spatial-hash ORCA-lite TTC avoidance,
/// ambient car sidestepping, Kosenkyo overpass Z interpolation, doorway threshold
/// facing, doorway crush load balancing, orthogonal LOF alley-dive, leeward wall
/// cover-hugging, and bounded 48-pop walk-graph A* waypoint planning.
///
/// Strictly SimLint-clean: zero floats, zero CRT trig/rand, zero wallclock,
/// zero per-tick heap allocations, zero engine includes. Shared by both
/// SimCrowd (Tier 2 synced) and GpuCrowds (Tier 1 visual).
/// </summary>
namespace CrowdSteer {

	constexpr int32_t LEPTONS_PER_CELL = 256;
	constexpr int32_t LEVEL_LEPTON_H_STEER = 104;
	constexpr int32_t KOSENKYO_MAX_LIFT_LEP = 260;		// +2.5 levels smooth Z interpolation over JPRP10/11.
	constexpr int32_t CRUSHER_Z_TOLERANCE_LEP = 160;	// <= ~1.5 levels; keeps +2/+4 monorails & +2.5 Kosenkyo walkers safe.
	constexpr int32_t CRUSHER_MAX_AGL_LEP = 64;			// Airborne/high-hovering units above 64 lep AGL cannot crush ground crowds.
	constexpr int32_t DOOR_THRESHOLD_INSET_LEP = 76;	// DoorOut inset from sidewalk center toward wall (52 lep clear of wall).
	constexpr int32_t DOOR_EMERGE_ARRIVAL_LEP = 36;		// Strictly < DOOR_THRESHOLD_INSET_LEP so DoorOut -> Door walks cleanly out.
	constexpr int32_t CROSSWALK_SURGE_PCT = 115;		// +15% Shibuya-style brisk green-light crosswalk surge.

	constexpr int32_t TOKYO_LHT_PASS_SIGN = -1;			// Keep-left passing in both SimCrowd and GpuCrowds.
	constexpr int32_t LHT_SUBLANE_MIN_LEP = 44;			// Continuous Tokyo LHT sub-lane offset (-44..-68 lep).
	constexpr int32_t LHT_SUBLANE_MAX_LEP = 68;

	// Pure-pursuit curved cornering turn-rate limits (Q8 cos/sin per 15 Hz tick):
	// Calm <= 24 deg/tick (cos 24 = 0.9135 -> 234, sin 24 = 0.4067 -> 104).
	// Flee <= 55 deg/tick (cos 55 = 0.5736 -> 147, sin 55 = 0.8192 -> 210).
	constexpr int32_t CALM_MAX_TURN_COS_Q8 = 234;
	constexpr int32_t CALM_MAX_TURN_SIN_Q8 = 104;
	constexpr int32_t FLEE_MAX_TURN_COS_Q8 = 147;
	constexpr int32_t FLEE_MAX_TURN_SIN_Q8 = 210;

	constexpr int32_t AVOID_RADIUS_LEP = 160;
	constexpr int32_t ORCA_HORIZON_TICKS = 15;			// 1.0 s TTC lookahead horizon at 15 Hz.
	constexpr int32_t AMBIENT_CAR_SIDESTEP_LEP = 560;	// ~2.2 cells lookahead for civilian car sidestepping.
	constexpr int32_t AMBIENT_CAR_LANE_HALF_LEP = 152;

	constexpr uint16_t ROAD_WAIT_TIMEOUT_TICKS = 180u;	// 12 s max wait at crosswalk before clean detour.
	constexpr uint16_t RAIL_WAIT_TIMEOUT_TICKS = 225u;	// 15 s max wait at rail crossing before clean detour.
	constexpr uint16_t BOXED_EGRESS_FADE_TICKS = 60u;	// 4 s boxed-in fade to SIM_SHELTERING (Rule S2).

	constexpr int MAX_WAYPOINTS_RING = 4;				// 4-waypoint lookahead ring (16 bytes coords/actor).
	constexpr int MAX_REPLANS_PER_TICK = 4;				// Amortized bounded replanning budget per tick.
	constexpr int MAX_ASTAR_POPS = 48;					// Hard expansion budget per replan.
	constexpr int MAX_ASTAR_WINDOW = 25;				// 25x25 local cell window (625 cells, zero heap churn).
	constexpr int ASTAR_WINDOW_CELLS = MAX_ASTAR_WINDOW * MAX_ASTAR_WINDOW;

	constexpr int32_t LOF_CROSS_PENALTY = 1200;			// -1200 lep LOF crossing penalty in shelter scoring.
	constexpr int32_t LEEWARD_COVER_COST_PCT = 65;		// -35% walk-graph edge cost when hugging leeward walls.
	constexpr int32_t ALLEY_DIVE_PERP_PCT = 70;			// 70% perpendicular to LOF + 30% away from threat.

	enum WalkCellBits : uint8_t {
		WCELL_NONE      = 0x00u,
		WCELL_WALKABLE  = 0x01u,
		WCELL_SIDEWALK  = 0x02u,
		WCELL_ROAD      = 0x04u,
		WCELL_CONTAM    = 0x08u,
		WCELL_CROSSWALK = 0x10u,
		WCELL_RAIL_XING = 0x20u,	// Open guarded ground rail crossing cell (passable when unwarned).
		WCELL_KOSENKYO  = 0x40u,	// JPRP10/11 Kosenkyo pedestrian overpass (+2.5-level Z interpolation).
		WCELL_VOID      = 0x80u
	};

	enum DoorFacing : uint8_t {
		DFACE_NONE  = 0u,
		DFACE_SOUTH = 1u,	// +Y front face (most Tokyo buildings without suffix or _S / S)
		DFACE_EAST  = 2u,	// +X front face (_E / E)
		DFACE_NORTH = 3u,	// -Y front face (_N / N)
		DFACE_WEST  = 4u	// -X front face (_W / W)
	};

	inline uint32_t Hash_U32(uint32_t x)
	{
		x ^= x >> 16;
		x *= 0x7FEB352Du;
		x ^= x >> 15;
		x *= 0x846CA68Bu;
		x ^= x >> 16;
		return x;
	}

	inline uint32_t Int_Sqrt(uint64_t v)
	{
		if (v == 0ull) {
			return 0u;
		}
		uint64_t x = v;
		uint64_t y = (x + 1ull) >> 1;
		while (y < x) {
			x = y;
			y = (x + v / x) >> 1;
		}
		return static_cast<uint32_t>(x);
	}

	inline int32_t Dist2D_Leptons(int32_t dx, int32_t dy)
	{
		uint64_t const d2 = static_cast<uint64_t>(static_cast<int64_t>(dx) * static_cast<int64_t>(dx))
			+ static_cast<uint64_t>(static_cast<int64_t>(dy) * static_cast<int64_t>(dy));
		return static_cast<int32_t>(Int_Sqrt(d2));
	}

	inline void Normalize_Dir256(int32_t dx, int32_t dy, int16_t & out_fx, int16_t & out_fy)
	{
		int32_t const dist = Dist2D_Leptons(dx, dy);
		if (dist <= 0) {
			out_fx = 256;
			out_fy = 0;
			return;
		}
		out_fx = static_cast<int16_t>(std::clamp((static_cast<int64_t>(dx) * 256ll) / dist, -256ll, 256ll));
		out_fy = static_cast<int16_t>(std::clamp((static_cast<int64_t>(dy) * 256ll) / dist, -256ll, 256ll));
	}

	/// <summary>
	/// Keep-left (-1) in Tokyo urban theaters across BOTH SimCrowd and GpuCrowds; keep-right (+1) otherwise.
	/// </summary>
	constexpr int32_t Pass_Sign(bool is_urban_tokyo)
	{
		return is_urban_tokyo ? TOKYO_LHT_PASS_SIGN : 1;
	}

	/// <summary>
	/// Shared Walker_Must_Wait ticks-per-cell calculation ensuring SimCrowd and GpuCrowds parity.
	/// </summary>
	constexpr int Compute_Walker_Ticks_Per_Cell(int speed_lep_per_tick)
	{
		int const spd = speed_lep_per_tick > 0 ? speed_lep_per_tick : 1;
		return (LEPTONS_PER_CELL + spd - 1) / spd;
	}

	constexpr bool Wait_Timed_Out(uint16_t wait_ticks, bool is_rail_crossing)
	{
		return wait_ticks >= (is_rail_crossing ? RAIL_WAIT_TIMEOUT_TICKS : ROAD_WAIT_TIMEOUT_TICKS);
	}

	constexpr bool Has_Cliff_Delta(int32_t from_z, int32_t to_z, int32_t level_h = LEVEL_LEPTON_H_STEER)
	{
		int32_t const dz = to_z >= from_z ? (to_z - from_z) : (from_z - to_z);
		return dz > level_h;
	}

	/// <summary>
	/// 3D elevation-aware crusher/sidestep vertical alignment test:
	/// rejects airborne units (HeightAGL > 64 lep) and vertical separation > 160 lep
	/// so +2/+4 elevated monorails never squish ground crowds and ground JR trains
	/// never squish +2.5-level JPRP10/11 Kosenkyo overpass walkers.
	/// </summary>
	constexpr bool Is_Crusher_Z_Aligned(int32_t actor_z, int32_t unit_z, int32_t unit_height_agl = 0)
	{
		if (unit_height_agl > CRUSHER_MAX_AGL_LEP) {
			return false;
		}
		int32_t const dz = actor_z >= unit_z ? (actor_z - unit_z) : (unit_z - actor_z);
		return dz <= CRUSHER_Z_TOLERANCE_LEP;
	}

	/// <summary>
	/// Grants a +15% brisk step-off speed surge while crossing WCELL_CROSSWALK on green.
	/// </summary>
	constexpr int Apply_Crosswalk_Surge_Speed(int base_speed_lep, bool on_crosswalk)
	{
		return on_crosswalk ? ((base_speed_lep * CROSSWALK_SURGE_PCT + 50) / 100) : base_speed_lep;
	}

	/// <summary>
	/// Shared Shibuya-style 2-abreast x depth-row crosswalk curb clumping offset behind TKYPED curbs.
	/// </summary>
	inline void Compute_Crosswalk_Queue_Offset_Int(
		int16_t fx, int16_t fy,
		uint32_t seed_u,
		int queue_rank,
		int32_t & out_dx, int32_t & out_dy)
	{
		int const rank = std::clamp(queue_rank, 0, 7);
		int32_t const lane_sign = (((rank + static_cast<int>(seed_u & 1u)) & 1) == 0) ? -1 : 1;
		int32_t const lateral = lane_sign * 48;
		int32_t const depth = (rank / 2) * 84;
		out_dx = (static_cast<int32_t>(-fy) * lateral - static_cast<int32_t>(fx) * depth) / 256;
		out_dy = (static_cast<int32_t>(fx) * lateral - static_cast<int32_t>(fy) * depth) / 256;
	}

	/// <summary>
	/// Compact 4-waypoint lookahead ring stored inline on each actor (16 bytes coordinates, zero heap alloc).
	/// </summary>
	struct WaypointCoords {
		int16_t X[MAX_WAYPOINTS_RING] = {};
		int16_t Y[MAX_WAYPOINTS_RING] = {};
	};
	static_assert(sizeof(WaypointCoords) == 16, "4-waypoint coordinate ring must be 16 bytes");

	struct WaypointRing {
		WaypointCoords Coords{};
		uint8_t Head = 0u;
		uint8_t Count = 0u;

		void Clear(void)
		{
			Head = 0u;
			Count = 0u;
			Coords = WaypointCoords{};
		}

		bool Empty(void) const { return Count == 0u; }

		bool Push(int16_t cx, int16_t cy)
		{
			if (Count >= static_cast<uint8_t>(MAX_WAYPOINTS_RING)) {
				return false;
			}
			uint8_t const slot = static_cast<uint8_t>((Head + Count) % MAX_WAYPOINTS_RING);
			Coords.X[slot] = cx;
			Coords.Y[slot] = cy;
			++Count;
			return true;
		}

		bool Front(int16_t & out_cx, int16_t & out_cy) const
		{
			if (Count == 0u) {
				return false;
			}
			out_cx = Coords.X[Head % MAX_WAYPOINTS_RING];
			out_cy = Coords.Y[Head % MAX_WAYPOINTS_RING];
			return true;
		}

		bool Peek(int idx, int16_t & out_cx, int16_t & out_cy) const
		{
			if (idx < 0 || idx >= static_cast<int>(Count)) {
				return false;
			}
			uint8_t const slot = static_cast<uint8_t>((Head + idx) % MAX_WAYPOINTS_RING);
			out_cx = Coords.X[slot];
			out_cy = Coords.Y[slot];
			return true;
		}

		void Pop(void)
		{
			if (Count == 0u) {
				return;
			}
			Head = static_cast<uint8_t>((Head + 1u) % MAX_WAYPOINTS_RING);
			--Count;
		}
	};

	/// <summary>
	/// Parses facing suffix (S/E/N/W or _S/_E/_N/_W) from Tokyo/stock building INI names so portals
	/// choose real front doorways and compute accurate (DoorOutX, DoorOutY) thresholds.
	/// </summary>
	inline DoorFacing Parse_Building_Facing(char const * ini_name)
	{
		if (ini_name == nullptr || ini_name[0] == '\0') {
			return DFACE_NONE;
		}
		size_t const len = std::strlen(ini_name);
		if (len < 3u) {
			return DFACE_NONE;
		}
		char const last = static_cast<char>(std::toupper(static_cast<unsigned char>(ini_name[len - 1u])));
		char const prev = static_cast<char>(std::toupper(static_cast<unsigned char>(ini_name[len - 2u])));

		// Explicit underscore facing suffix (_S, _E, _N, _W) — e.g. TKSTNH_E, JPSTNG_E, TKTERM_N.
		if (prev == '_') {
			if (last == 'S') return DFACE_SOUTH;
			if (last == 'E') return DFACE_EAST;
			if (last == 'N') return DFACE_NORTH;
			if (last == 'W') return DFACE_WEST;
		}
		// Trailing directional character following a digit or Tokyo prefix (e.g. TKCRP1S, TKKNB1E, TKKOBNS, TKPOSTW).
		bool const digit_before = (prev >= '0' && prev <= '9');
		bool const is_tokyo_pref = (std::toupper(static_cast<unsigned char>(ini_name[0])) == 'T'
			&& std::toupper(static_cast<unsigned char>(ini_name[1])) == 'K')
			|| (std::toupper(static_cast<unsigned char>(ini_name[0])) == 'J'
				&& std::toupper(static_cast<unsigned char>(ini_name[1])) == 'P');
		if (digit_before || (is_tokyo_pref && len >= 7u)) {
			if (last == 'S') return DFACE_SOUTH;
			if (last == 'E') return DFACE_EAST;
			if (last == 'N') return DFACE_NORTH;
			if (last == 'W') return DFACE_WEST;
		}
		// Known 2-facing S-default Tokyo rail stations (TKSTNH, TKSTNG, JPSTNG, TKTERM, TKCONC) without suffix face South (+Y).
		if (is_tokyo_pref) {
			return DFACE_SOUTH;
		}
		return DFACE_NONE;
	}

	inline void Facing_Outward_Delta(DoorFacing facing, int & out_dx, int & out_dy)
	{
		switch (facing) {
			case DFACE_SOUTH: out_dx = 0;  out_dy = 1;  break;
			case DFACE_EAST:  out_dx = 1;  out_dy = 0;  break;
			case DFACE_NORTH: out_dx = 0;  out_dy = -1; break;
			case DFACE_WEST:  out_dx = -1; out_dy = 0;  break;
			default:          out_dx = 0;  out_dy = 0;  break;
		}
	}

	/// <summary>
	/// Computes real doorway threshold (DoorOutX, DoorOutY) flush with the building wall inside the
	/// adjacent doorway cell, while (curb_x, curb_y) lies at the sidewalk center (128 lep from wall).
	/// Actors step OUT from DoorOut -> Door on spawn and INTO Door -> DoorOut on despawn/shelter.
	/// </summary>
	inline void Compute_Door_Threshold_Leptons(
		int bldg_origin_x, int bldg_origin_y, int bldg_w, int bldg_h,
		int door_cell_x, int door_cell_y,
		int32_t & out_door_x, int32_t & out_door_y,
		int32_t & out_threshold_x, int32_t & out_threshold_y)
	{
		out_door_x = door_cell_x * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2);
		out_door_y = door_cell_y * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2);

		int wall_dx = 0;
		int wall_dy = 0;
		if (door_cell_x < bldg_origin_x) wall_dx = 1;
		else if (door_cell_x >= bldg_origin_x + bldg_w) wall_dx = -1;
		if (door_cell_y < bldg_origin_y) wall_dy = 1;
		else if (door_cell_y >= bldg_origin_y + bldg_h) wall_dy = -1;

		// Threshold sits 76 leptons closer to the building wall (52 leptons clear of the footprint edge).
		out_threshold_x = out_door_x + wall_dx * DOOR_THRESHOLD_INSET_LEP;
		out_threshold_y = out_door_y + wall_dy * DOOR_THRESHOLD_INSET_LEP;
	}

	/// <summary>
	/// Computes doorway spawn jitter strictly TANGENTIAL (parallel) to the building wall
	/// so spawns at DoorOut (52 lep clear of wall) never penetrate WALL_MARGIN (48 lep).
	/// </summary>
	inline void Compute_Tangential_Door_Jitter_Leptons(
		int32_t door_x, int32_t door_y,
		int32_t door_out_x, int32_t door_out_y,
		int32_t jitter_lep,
		int32_t & out_dx, int32_t & out_dy)
	{
		int32_t const nx = door_x - door_out_x;
		int32_t const ny = door_y - door_out_y;
		if (nx == 0 && ny == 0) {
			out_dx = 0;
			out_dy = 0;
			return;
		}
		int16_t ux = 256;
		int16_t uy = 0;
		Normalize_Dir256(nx, ny, ux, uy);
		out_dx = (static_cast<int32_t>(-uy) * jitter_lep) / 256;
		out_dy = (static_cast<int32_t>(ux) * jitter_lep) / 256;
	}

	/// <summary>
	/// Continuous Tokyo LHT sub-lane lateral offset: -44..-68 leptons along the right normal (-fy, +fx),
	/// which shifts pedestrians onto the LEFT side of the sidewalk in travel direction (fx, fy) when pass_sign == -1.
	/// </summary>
	inline void Compute_LHT_Sublane_Offset(
		int16_t fx256, int16_t fy256,
		uint32_t seed_u,
		int32_t pass_sign,
		int32_t & out_dx, int32_t & out_dy)
	{
		constexpr uint32_t SPAN = static_cast<uint32_t>(LHT_SUBLANE_MAX_LEP - LHT_SUBLANE_MIN_LEP + 1);
		int32_t const mag = LHT_SUBLANE_MIN_LEP + static_cast<int32_t>(Hash_U32(seed_u ^ 0x4C485431u) % SPAN);
		// Right normal is (-fy, +fx). Multiplying by pass_sign (-1 in Tokyo LHT) yields (+fy, -fx) = LEFT!
		int32_t const signed_off = pass_sign * mag;
		out_dx = (static_cast<int32_t>(-fy256) * signed_off) / 256;
		out_dy = (static_cast<int32_t>(fx256) * signed_off) / 256;
	}

	/// <summary>
	/// Pure-pursuit curved cornering: smoothly rotates current heading (cur_fx, cur_fy) toward
	/// desired heading (des_fx, des_fy) by at most 24 deg/tick when calm (or 55 deg/tick when fleeing).
	/// </summary>
	inline void Steer_Heading_Rate_Limited(
		int16_t cur_fx, int16_t cur_fy,
		int16_t des_fx, int16_t des_fy,
		bool calm,
		int16_t & out_fx, int16_t & out_fy)
	{
		int32_t const c_len = Dist2D_Leptons(cur_fx, cur_fy);
		int32_t const d_len = Dist2D_Leptons(des_fx, des_fy);
		if (c_len <= 0 || d_len <= 0) {
			out_fx = des_fx;
			out_fy = des_fy;
			return;
		}
		int32_t const max_cos = calm ? CALM_MAX_TURN_COS_Q8 : FLEE_MAX_TURN_COS_Q8;
		int32_t const max_sin = calm ? CALM_MAX_TURN_SIN_Q8 : FLEE_MAX_TURN_SIN_Q8;

		int64_t const dot = static_cast<int64_t>(cur_fx) * static_cast<int64_t>(des_fx)
			+ static_cast<int64_t>(cur_fy) * static_cast<int64_t>(des_fy);
		if (dot >= static_cast<int64_t>(max_cos) * 256ll) {
			out_fx = des_fx;
			out_fy = des_fy;
			return;
		}
		int64_t const cross = static_cast<int64_t>(cur_fx) * static_cast<int64_t>(des_fy)
			- static_cast<int64_t>(cur_fy) * static_cast<int64_t>(des_fx);
		int32_t const sin_step = (cross >= 0ll) ? max_sin : -max_sin;
		int32_t const rx = (static_cast<int32_t>(cur_fx) * max_cos - static_cast<int32_t>(cur_fy) * sin_step) / 256;
		int32_t const ry = (static_cast<int32_t>(cur_fx) * sin_step + static_cast<int32_t>(cur_fy) * max_cos) / 256;
		Normalize_Dir256(rx, ry, out_fx, out_fy);
	}

	/// <summary>
	/// Fixed-capacity 1-cell spatial hash grid (zero heap allocations, SimLint-clean).
	/// </summary>
	template<int MAX_ITEMS, int BUCKETS>
	struct SpatialHash {
		static_assert((BUCKETS & (BUCKETS - 1)) == 0, "BUCKETS must be power of 2");
		static constexpr int MASK = BUCKETS - 1;

		std::array<int16_t, BUCKETS> Head{};
		std::array<int16_t, MAX_ITEMS> Next{};
		std::array<int16_t, MAX_ITEMS> CellX{};
		std::array<int16_t, MAX_ITEMS> CellY{};

		static int Hash_Cell(int cx, int cy)
		{
			return static_cast<int>(((static_cast<uint32_t>(cx) * 73856093u)
				^ (static_cast<uint32_t>(cy) * 19349663u)) & static_cast<uint32_t>(MASK));
		}

		void Clear(void)
		{
			Head.fill(-1);
			Next.fill(-1);
		}

		void Insert(int idx, int cx, int cy)
		{
			if (idx < 0 || idx >= MAX_ITEMS) return;
			CellX[idx] = static_cast<int16_t>(cx);
			CellY[idx] = static_cast<int16_t>(cy);
			int const b = Hash_Cell(cx, cy);
			Next[idx] = Head[b];
			Head[b] = static_cast<int16_t>(idx);
		}
	};

	/// <summary>
	/// Pure-integer ORCA-lite TTC + pairwise separation steering accumulation.
	/// Computes time-to-closest-approach over ORCA_HORIZON_TICKS and biases oncoming
	/// passing strictly along pass_sign (-1 = Tokyo LHT keep-left in both tiers).
	/// </summary>
	inline void Accumulate_Orca_Lite_Avoidance(
		int32_t ax, int32_t ay, int16_t avx, int16_t avy, int16_t afx, int16_t afy,
		int32_t bx, int32_t by, int16_t bvx, int16_t bvy, int16_t bfx, int16_t bfy,
		int32_t pass_sign,
		int32_t & steer_x, int32_t & steer_y)
	{
		int32_t const dx = ax - bx;
		int32_t const dy = ay - by;
		constexpr int32_t SEARCH_R = AVOID_RADIUS_LEP * 2;
		if (dx > SEARCH_R || dx < -SEARCH_R || dy > SEARCH_R || dy < -SEARCH_R) {
			return;
		}
		int32_t const dist = Dist2D_Leptons(dx, dy);

		// 1. Immediate proximity repulsion within AVOID_RADIUS_LEP.
		if (dist < AVOID_RADIUS_LEP) {
			int32_t const weight = AVOID_RADIUS_LEP - dist;
			int16_t rx = 256;
			int16_t ry = 0;
			if (dist > 0) {
				Normalize_Dir256(dx, dy, rx, ry);
			} else {
				rx = static_cast<int16_t>(-afy * pass_sign);
				ry = static_cast<int16_t>(afx * pass_sign);
			}
			steer_x += (static_cast<int32_t>(rx) * weight * 3) / (AVOID_RADIUS_LEP * 2);
			steer_y += (static_cast<int32_t>(ry) * weight * 3) / (AVOID_RADIUS_LEP * 2);

			int64_t const face_dot = static_cast<int64_t>(afx) * static_cast<int64_t>(bfx)
				+ static_cast<int64_t>(afy) * static_cast<int64_t>(bfy);
			if (face_dot < -16384ll) {
				int32_t const tx = -static_cast<int32_t>(afy) * pass_sign;
				int32_t const ty = static_cast<int32_t>(afx) * pass_sign;
				steer_x += (tx * weight) / AVOID_RADIUS_LEP;
				steer_y += (ty * weight) / AVOID_RADIUS_LEP;
			}
			return;
		}

		// 2. Predictive TTC lookahead for oncoming/crossing pedestrians up to 2 * AVOID_RADIUS_LEP.
		int32_t const rvx = static_cast<int32_t>(avx) - static_cast<int32_t>(bvx);
		int32_t const rvy = static_cast<int32_t>(avy) - static_cast<int32_t>(bvy);
		int64_t const rv2 = static_cast<int64_t>(rvx) * rvx + static_cast<int64_t>(rvy) * rvy;
		if (rv2 < 16ll) {
			return;
		}
		// Closing iff (p . rv) < 0 where p = A - B.
		int64_t const p_dot_rv = static_cast<int64_t>(dx) * rvx + static_cast<int64_t>(dy) * rvy;
		if (p_dot_rv >= 0ll) {
			return;
		}
		int32_t const t_ca = static_cast<int32_t>(std::clamp((-p_dot_rv) / rv2, 0ll, static_cast<int64_t>(ORCA_HORIZON_TICKS)));
		if (t_ca <= 0) {
			return;
		}
		int32_t const pred_dx = dx + rvx * t_ca;
		int32_t const pred_dy = dy + rvy * t_ca;
		int32_t const pred_dist = Dist2D_Leptons(pred_dx, pred_dy);
		if (pred_dist >= AVOID_RADIUS_LEP) {
			return;
		}
		int32_t const urgency = ((ORCA_HORIZON_TICKS + 1 - t_ca) * (AVOID_RADIUS_LEP - pred_dist)) / (ORCA_HORIZON_TICKS + 1);
		int32_t const tx = -static_cast<int32_t>(afy) * pass_sign;
		int32_t const ty = static_cast<int32_t>(afx) * pass_sign;
		steer_x += (tx * urgency) / AVOID_RADIUS_LEP;
		steer_y += (ty * urgency) / AVOID_RADIUS_LEP;
	}

	/// <summary>
	/// Pure-integer sidestepping around non-crusher ambient civilian cars so cars never clip pedestrians.
	/// Returns true and writes a Q8 lateral sidestep direction if the car is closing ahead.
	/// </summary>
	inline bool Compute_Ambient_Car_Sidestep(
		int32_t px, int32_t py,
		int32_t ux, int32_t uy,
		int16_t car_fx256, int16_t car_fy256,
		int32_t pass_sign,
		int16_t & out_step_fx, int16_t & out_step_fy)
	{
		out_step_fx = 0;
		out_step_fy = 0;
		int32_t const dx = px - ux;
		int32_t const dy = py - uy;
		if (dx > AMBIENT_CAR_SIDESTEP_LEP || dx < -AMBIENT_CAR_SIDESTEP_LEP
			|| dy > AMBIENT_CAR_SIDESTEP_LEP || dy < -AMBIENT_CAR_SIDESTEP_LEP) {
			return false;
		}
		int64_t const ahead = (static_cast<int64_t>(dx) * car_fx256 + static_cast<int64_t>(dy) * car_fy256) / 256ll;
		if (ahead < -64ll || ahead > AMBIENT_CAR_SIDESTEP_LEP) {
			return false;
		}
		int64_t const side = (static_cast<int64_t>(dx) * (-car_fy256) + static_cast<int64_t>(dy) * car_fx256) / 256ll;
		if (side > AMBIENT_CAR_LANE_HALF_LEP || side < -AMBIENT_CAR_LANE_HALF_LEP) {
			return false;
		}
		int32_t const sign = (side == 0ll) ? pass_sign : ((side > 0ll) ? 1 : -1);
		int32_t const lx = -static_cast<int32_t>(car_fy256) * sign;
		int32_t const ly = static_cast<int32_t>(car_fx256) * sign;
		Normalize_Dir256(lx, ly, out_step_fx, out_step_fy);
		return true;
	}

	/// <summary>
	/// Smooth cubic Hermite integer Z interpolation for JPRP10/11 Kosenkyo overpasses.
	/// u_256 in [0..256] (0 = ground entry/exit, 256 = full +2.5-level span height).
	/// </summary>
	inline int32_t Kosenkyo_Lift_Leptons(int32_t u_256)
	{
		int32_t const t = std::clamp(u_256, 0, 256);
		// Smoothstep(t) = (3*t^2 - 2*t^3) in Q8: (t*t*(768 - 2*t)) / (256*256*256)
		int64_t const smooth_q8 = (static_cast<int64_t>(t) * t * (768ll - 2ll * t)) / (256ll * 256ll);
		return static_cast<int32_t>((smooth_q8 * KOSENKYO_MAX_LIFT_LEP) / 256ll);
	}

	/// <summary>
	/// Smooth Kosenkyo overpass Z lift across BOTH ends:
	///   - self_kk == 1 (JPRP11 stair tower): ramps 0 -> +260 toward adjacent JPRP10 span.
	///   - self_kk == 2 (JPRP10 span): holds full +260 over tracks, and ramps smoothly +260 -> 0
	///     over the outer half-cell wherever the span meets an open ground-sidewalk exit
	///     (e.g. the JPSTNG station side without a JPRP11 tower), eliminating 2.5-level Z teleports.
	/// </summary>
	inline int32_t Compute_Kosenkyo_Cell_Lift(
		uint8_t self_kk,
		uint8_t east_kk, uint8_t west_kk, uint8_t south_kk, uint8_t north_kk,
		bool east_ground_exit, bool west_ground_exit, bool south_ground_exit, bool north_ground_exit,
		int32_t rx_256, int32_t ry_256)
	{
		int32_t const rx = std::clamp(rx_256, 0, 256);
		int32_t const ry = std::clamp(ry_256, 0, 256);
		if (self_kk == 1u) {
			int32_t u = 128;
			if (east_kk == 2u) u = rx;
			else if (west_kk == 2u) u = 256 - rx;
			else if (south_kk == 2u) u = ry;
			else if (north_kk == 2u) u = 256 - ry;
			return Kosenkyo_Lift_Leptons(u);
		}
		if (self_kk == 2u) {
			int32_t u = 256;
			if (east_kk == 0u && east_ground_exit && west_kk >= 1u && rx > 128) {
				u = std::min(u, (256 - rx) * 2);
			}
			if (west_kk == 0u && west_ground_exit && east_kk >= 1u && rx < 128) {
				u = std::min(u, rx * 2);
			}
			if (south_kk == 0u && south_ground_exit && north_kk >= 1u && ry > 128) {
				u = std::min(u, (256 - ry) * 2);
			}
			if (north_kk == 0u && north_ground_exit && south_kk >= 1u && ry < 128) {
				u = std::min(u, ry * 2);
			}
			return Kosenkyo_Lift_Leptons(u);
		}
		return 0;
	}

	/// <summary>
	/// Pure-integer test for whether path [P -> S] crosses or passes dangerously close to
	/// active line-of-fire [A -> B] or runs straight toward the threat origin.
	/// </summary>
	inline bool Path_Crosses_LOF_Int(
		int32_t px, int32_t py,
		int32_t sx, int32_t sy,
		int32_t lof_ax, int32_t lof_ay,
		int32_t lof_bx, int32_t lof_by)
	{
		// Sample 3 interior points along [P -> S] against segment [A -> B] within 1.5 cells (384 lep).
		constexpr int64_t THRESH_SQ = 384ll * 384ll;
		int64_t const abx = static_cast<int64_t>(lof_bx) - lof_ax;
		int64_t const aby = static_cast<int64_t>(lof_by) - lof_ay;
		int64_t const ab2 = abx * abx + aby * aby;

		for (int k = 1; k <= 3; ++k) {
			int64_t const mx = static_cast<int64_t>(px) + (static_cast<int64_t>(sx - px) * k) / 4ll;
			int64_t const my = static_cast<int64_t>(py) + (static_cast<int64_t>(sy - py) * k) / 4ll;
			int64_t d2 = 0ll;
			if (ab2 <= 16ll) {
				int64_t const ex = mx - lof_ax;
				int64_t const ey = my - lof_ay;
				d2 = ex * ex + ey * ey;
			} else {
				int64_t const apx = mx - lof_ax;
				int64_t const apy = my - lof_ay;
				int64_t const dot = apx * abx + apy * aby;
				if (dot <= 0ll) {
					d2 = apx * apx + apy * apy;
				} else if (dot >= ab2) {
					int64_t const bpx = mx - lof_bx;
					int64_t const bpy = my - lof_by;
					d2 = bpx * bpx + bpy * bpy;
				} else {
					int64_t const qx = lof_ax + (abx * dot) / ab2;
					int64_t const qy = lof_ay + (aby * dot) / ab2;
					int64_t const ex = mx - qx;
					int64_t const ey = my - qy;
					d2 = ex * ex + ey * ey;
				}
			}
			if (d2 <= THRESH_SQ) {
				return true;
			}
		}
		return false;
	}

	/// <summary>
	/// Doorway crush load-balanced shelter scoring with quadratic surge penalty past half-capacity
	/// and -1200-lep Line-of-Fire (LOF) crossing penalty.
	/// </summary>
	inline int32_t Score_Shelter_Balanced(
		int32_t px, int32_t py,
		int32_t threat_x, int32_t threat_y,
		int32_t sx, int32_t sy,
		uint16_t hub_weight,
		bool is_subway,
		uint8_t inbound_count,
		uint16_t sector_heat,
		bool has_lof,
		int32_t lof_src_x, int32_t lof_src_y)
	{
		int32_t const dist = Dist2D_Leptons(sx - px, sy - py);
		if (dist > 16 * LEPTONS_PER_CELL) {
			return -100000;
		}
		int32_t score = 4000 - dist + static_cast<int32_t>(hub_weight) * 80 + (is_subway ? 650 : 0);

		// Prefer shelters moving away from threat origin.
		int32_t const tdist = Dist2D_Leptons(px - threat_x, py - threat_y);
		if (tdist > 32 && dist > 32) {
			int64_t const dot = static_cast<int64_t>(px - threat_x) * (sx - px)
				+ static_cast<int64_t>(py - threat_y) * (sy - py);
			int64_t const denom = static_cast<int64_t>(tdist) * static_cast<int64_t>(dist);
			score += static_cast<int32_t>((dot * 1000ll) / std::max<int64_t>(denom, 1ll));
		}

		// Quadratic doorway crush load-balancing surge penalty past half-capacity.
		int32_t const cap = std::max<int32_t>(4, static_cast<int32_t>(hub_weight) + (is_subway ? 4 : 0));
		int32_t const half_cap = std::max<int32_t>(1, cap / 2);
		if (static_cast<int32_t>(inbound_count) > half_cap) {
			int32_t const over = static_cast<int32_t>(inbound_count) - half_cap;
			score -= over * over * 240;
		}

		// Penalize hot shelters in active combat sectors.
		score -= static_cast<int32_t>(sector_heat) * 2;

		// -1200-lep Line-of-Fire crossing penalty.
		if (has_lof && Path_Crosses_LOF_Int(px, py, sx, sy, lof_src_x, lof_src_y, threat_x, threat_y)) {
			score -= LOF_CROSS_PENALTY;
		} else if (!has_lof && tdist > 128 && Path_Crosses_LOF_Int(px, py, sx, sy, threat_x, threat_y, threat_x, threat_y)) {
			score -= LOF_CROSS_PENALTY;
		}

		return score;
	}

	/// <summary>
	/// Orthogonal LOF alley-dive direction: biases initial flee 70% perpendicular to [src -> impact]
	/// firing line (choosing the side the pedestrian is already on, or deterministic seed side)
	/// plus 30% away from the source so crowds dive sideways into alleys instead of down the LOF.
	/// </summary>
	inline void Compute_LOF_Alley_Dive_Dir(
		int32_t px, int32_t py,
		int32_t src_x, int32_t src_y,
		int32_t imp_x, int32_t imp_y,
		uint32_t seed_u,
		int16_t & out_fx, int16_t & out_fy)
	{
		int16_t away_x = 256, away_y = 0;
		Normalize_Dir256(px - src_x, py - src_y, away_x, away_y);

		int32_t lof_dx = imp_x - src_x;
		int32_t lof_dy = imp_y - src_y;
		if (Dist2D_Leptons(lof_dx, lof_dy) < 64) {
			// Point blast without distant source: use vector from blast to pedestrian as LOF axis.
			lof_dx = px - src_x;
			lof_dy = py - src_y;
		}
		int16_t lof_x = 256, lof_y = 0;
		Normalize_Dir256(lof_dx, lof_dy, lof_x, lof_y);

		// Side of LOF the pedestrian stands on.
		int64_t const side = static_cast<int64_t>(px - src_x) * (-lof_y) + static_cast<int64_t>(py - src_y) * lof_x;
		int32_t const sign = (side > 32ll) ? 1 : ((side < -32ll) ? -1 : ((Hash_U32(seed_u ^ 0x4C4F4631u) & 1u) ? 1 : -1));
		int32_t const perp_x = -static_cast<int32_t>(lof_y) * sign;
		int32_t const perp_y = static_cast<int32_t>(lof_x) * sign;

		int32_t const bx = (perp_x * ALLEY_DIVE_PERP_PCT + static_cast<int32_t>(away_x) * (100 - ALLEY_DIVE_PERP_PCT)) / 100;
		int32_t const by = (perp_y * ALLEY_DIVE_PERP_PCT + static_cast<int32_t>(away_y) * (100 - ALLEY_DIVE_PERP_PCT)) / 100;
		Normalize_Dir256(bx, by, out_fx, out_fy);
	}

	/// <summary>
	/// Leeward wall cover-hugging test: returns true if an adjacent building wall lies in the direction
	/// of (threat_cx, threat_cy), shielding cell (cx, cy) from direct line-of-sight/fire.
	/// </summary>
	template<typename HasWallFn>
	inline bool Is_Leeward_Cover_Cell(int cx, int cy, int threat_cx, int threat_cy, HasWallFn && has_wall)
	{
		int const dx = threat_cx - cx;
		int const dy = threat_cy - cy;
		if (dx == 0 && dy == 0) {
			return false;
		}
		int const sx = (dx > 0) ? 1 : ((dx < 0) ? -1 : 0);
		int const sy = (dy > 0) ? 1 : ((dy < 0) ? -1 : 0);
		if (sx != 0 && has_wall(cx + sx, cy)) {
			return true;
		}
		if (sy != 0 && has_wall(cx, cy + sy)) {
			return true;
		}
		return false;
	}

	/// <summary>
	/// Generation-stamped zero-allocation scratch buffer for bounded 48-pop UrbanWalkGraph A*.
	/// </summary>
	struct WalkPlannerScratch {
		uint32_t Gen = 0u;
		std::array<uint32_t, ASTAR_WINDOW_CELLS> SeenGen{};
		std::array<uint32_t, ASTAR_WINDOW_CELLS> ClosedGen{};
		std::array<int32_t, ASTAR_WINDOW_CELLS> GCost{};
		std::array<int16_t, ASTAR_WINDOW_CELLS> Parent{};
		std::array<int16_t, MAX_ASTAR_POPS * 4> OpenNode{};
		std::array<int32_t, MAX_ASTAR_POPS * 4> OpenF{};

		void Next_Gen(void)
		{
			++Gen;
			if (Gen == 0u) {
				SeenGen.fill(0u);
				ClosedGen.fill(0u);
				Gen = 1u;
			}
		}
	};

	/// <summary>
	/// Bounded pure-integer A* walk-graph planner (max 48 pops, zero heap allocation).
	/// Extracts up to 4 corner/turn waypoints into `out_ring`.
	///
	/// Callbacks:
	///   passable_fn(from_cx, from_cy, to_cx, to_cy) -> bool (includes cliff, diagonal flanks, MovePermit != Deny)
	///   step_cost_fn(from_cx, from_cy, to_cx, to_cy) -> int32_t (base sidewalk/crosswalk/rail_xing/kosenkyo + Ped_Node_Cost + leeward cover)
	/// </summary>
	template<typename PassableFn, typename StepCostFn>
	inline bool Plan_Walk_Waypoints(
		WalkPlannerScratch & scratch,
		int start_cx, int start_cy,
		int goal_cx, int goal_cy,
		PassableFn && passable_fn,
		StepCostFn && step_cost_fn,
		WaypointRing & out_ring,
		int max_pops = MAX_ASTAR_POPS)
	{
		out_ring.Clear();
		if (start_cx == goal_cx && start_cy == goal_cy) {
			return false;
		}
		constexpr int HALF = MAX_ASTAR_WINDOW / 2;
		int const mid_x = (start_cx + goal_cx) / 2;
		int const mid_y = (start_cy + goal_cy) / 2;
		int const orig_x = mid_x - HALF;
		int const orig_y = mid_y - HALF;

		// Clamp local goal into the 25x25 search window so long goals still generate clean lookahead corners.
		int const loc_sx = start_cx - orig_x;
		int const loc_sy = start_cy - orig_y;
		if (loc_sx < 0 || loc_sy < 0 || loc_sx >= MAX_ASTAR_WINDOW || loc_sy >= MAX_ASTAR_WINDOW) {
			return false;
		}
		int const loc_gx = std::clamp(goal_cx - orig_x, 0, MAX_ASTAR_WINDOW - 1);
		int const loc_gy = std::clamp(goal_cy - orig_y, 0, MAX_ASTAR_WINDOW - 1);
		int const eff_gx = orig_x + loc_gx;
		int const eff_gy = orig_y + loc_gy;

		scratch.Next_Gen();
		uint32_t const gen = scratch.Gen;

		auto idx_of = [](int lx, int ly) -> int16_t {
			return static_cast<int16_t>(ly * MAX_ASTAR_WINDOW + lx);
		};
		auto heuristic = [eff_gx, eff_gy](int cx, int cy) -> int32_t {
			int const dx = cx >= eff_gx ? (cx - eff_gx) : (eff_gx - cx);
			int const dy = cy >= eff_gy ? (cy - eff_gy) : (eff_gy - cy);
			int const mn = dx < dy ? dx : dy;
			int const mx = dx > dy ? dx : dy;
			return mn * 14 + (mx - mn) * 10;
		};

		int16_t const start_idx = idx_of(loc_sx, loc_sy);
		int16_t const goal_idx = idx_of(loc_gx, loc_gy);
		scratch.SeenGen[start_idx] = gen;
		scratch.GCost[start_idx] = 0;
		scratch.Parent[start_idx] = -1;

		int open_n = 0;
		int const open_cap = static_cast<int>(scratch.OpenNode.size());
		scratch.OpenNode[open_n] = start_idx;
		scratch.OpenF[open_n] = heuristic(start_cx, start_cy);
		++open_n;

		int16_t best_node = start_idx;
		int32_t best_h = heuristic(start_cx, start_cy);
		int pops = 0;
		int const pop_limit = std::clamp(max_pops, 1, MAX_ASTAR_POPS);

		static constexpr int DX8[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
		static constexpr int DY8[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };

		while (open_n > 0 && pops < pop_limit) {
			// Pop minimum-F node (bounded small open set).
			int best_slot = 0;
			int32_t min_f = scratch.OpenF[0];
			for (int i = 1; i < open_n; ++i) {
				if (scratch.OpenF[i] < min_f) {
					min_f = scratch.OpenF[i];
					best_slot = i;
				}
			}
			int16_t const cur = scratch.OpenNode[best_slot];
			--open_n;
			scratch.OpenNode[best_slot] = scratch.OpenNode[open_n];
			scratch.OpenF[best_slot] = scratch.OpenF[open_n];

			if (scratch.ClosedGen[cur] == gen) {
				continue;
			}
			scratch.ClosedGen[cur] = gen;
			++pops;

			int const cur_lx = cur % MAX_ASTAR_WINDOW;
			int const cur_ly = cur / MAX_ASTAR_WINDOW;
			int const cur_cx = orig_x + cur_lx;
			int const cur_cy = orig_y + cur_ly;
			int32_t const cur_h = heuristic(cur_cx, cur_cy);
			if (cur_h < best_h) {
				best_h = cur_h;
				best_node = cur;
			}
			if (cur == goal_idx) {
				best_node = cur;
				break;
			}

			int32_t const cur_g = scratch.GCost[cur];
			for (int d = 0; d < 8; ++d) {
				int const nlx = cur_lx + DX8[d];
				int const nly = cur_ly + DY8[d];
				if (nlx < 0 || nly < 0 || nlx >= MAX_ASTAR_WINDOW || nly >= MAX_ASTAR_WINDOW) {
					continue;
				}
				int16_t const nidx = idx_of(nlx, nly);
				if (scratch.ClosedGen[nidx] == gen) {
					continue;
				}
				int const ncx = orig_x + nlx;
				int const ncy = orig_y + nly;
				if (!passable_fn(cur_cx, cur_cy, ncx, ncy)) {
					continue;
				}
				int32_t const step = step_cost_fn(cur_cx, cur_cy, ncx, ncy);
				if (step >= 0x1FFFFFFF) {
					continue;
				}
				int32_t const diag_mul = (DX8[d] != 0 && DY8[d] != 0) ? 14 : 10;
				int32_t const ng = cur_g + (step * diag_mul) / 10;
				if (scratch.SeenGen[nidx] != gen || ng < scratch.GCost[nidx]) {
					scratch.SeenGen[nidx] = gen;
					scratch.GCost[nidx] = ng;
					scratch.Parent[nidx] = cur;
					if (open_n < open_cap) {
						scratch.OpenNode[open_n] = nidx;
						scratch.OpenF[open_n] = ng + heuristic(ncx, ncy);
						++open_n;
					}
				}
			}
		}

		if (best_node == start_idx) {
			return false;
		}

		// Reconstruct path backwards on fixed stack array (max 64 steps).
		int16_t rev_x[64];
		int16_t rev_y[64];
		int path_len = 0;
		int16_t walk = best_node;
		while (walk >= 0 && walk != start_idx && path_len < 64) {
			rev_x[path_len] = static_cast<int16_t>(orig_x + (walk % MAX_ASTAR_WINDOW));
			rev_y[path_len] = static_cast<int16_t>(orig_y + (walk / MAX_ASTAR_WINDOW));
			++path_len;
			walk = scratch.Parent[walk];
		}
		if (path_len <= 0) {
			return false;
		}

		// Compress straight runs into up to 4 corner/lookahead waypoints.
		int prev_x = start_cx;
		int prev_y = start_cy;
		int prev_dx = 0;
		int prev_dy = 0;
		for (int i = path_len - 1; i >= 0; --i) {
			int const cx = rev_x[i];
			int const cy = rev_y[i];
			int const dx = cx - prev_x;
			int const dy = cy - prev_y;
			bool const is_last = (i == 0);
			if (i < path_len - 1 && (dx != prev_dx || dy != prev_dy)) {
				if (!out_ring.Push(static_cast<int16_t>(prev_x), static_cast<int16_t>(prev_y))) {
					break;
				}
			}
			if (is_last) {
				out_ring.Push(static_cast<int16_t>(cx), static_cast<int16_t>(cy));
			}
			prev_x = cx;
			prev_y = cy;
			prev_dx = dx;
			prev_dy = dy;
		}
		return !out_ring.Empty();
	}

} // namespace CrowdSteer
