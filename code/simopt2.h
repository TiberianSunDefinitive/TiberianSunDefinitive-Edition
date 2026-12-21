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
#include <bit>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

/// <summary>
/// Engine-independent, bit-exact acceleration structures and mathematical bounds
/// for Phase 2 simulation optimizations (AIVision stamp grid & 16x16 wall-chunk
/// counter, deterministic AirborneTechnos sub-lists, Greatest_Threat score upper
/// bounds & 16x16 sector tie-breaking, AStar HypotTable & Test_Cell_Walk memo).
/// Kept free of engine globals so unit tests can verify exact parity directly.
/// </summary>
namespace SimOpt2
{
	/*=========================================================================
	 * 2.1a: 16x16 Wall-Chunk Counter + Per-Cell Wall Bitset
	 *=======================================================================*/
	template <int MapW = 512, int MapH = 512, int ChunkShift = 4>
	class WallChunkGrid
	{
	public:
		static constexpr int ChunkSize = 1 << ChunkShift;
		static constexpr int ChunksW = (MapW + ChunkSize - 1) >> ChunkShift;
		static constexpr int ChunksH = (MapH + ChunkSize - 1) >> ChunkShift;
		static constexpr int TotalCells = MapW * MapH;
		static constexpr int BitWords = (TotalCells + 63) / 64;

		void Reset(void)
		{
			Valid = false;
			std::memset(Bits, 0, sizeof(Bits));
			std::memset(ChunkCounts, 0, sizeof(ChunkCounts));
		}

		bool Is_Valid(void) const { return Valid; }

		bool Get_Bit(int x, int y) const
		{
			if ((unsigned)x >= (unsigned)MapW || (unsigned)y >= (unsigned)MapH) {
				return false;
			}
			const int idx = y * MapW + x;
			return ((Bits[idx >> 6] >> (idx & 63)) & 1ull) != 0ull;
		}

		// Idempotently synchronizes cell (x, y) with its authoritative wall state.
		void Sync_Cell(int x, int y, bool is_wall)
		{
			if (!Valid || (unsigned)x >= (unsigned)MapW || (unsigned)y >= (unsigned)MapH) {
				return;
			}
			Set_Cell_Internal(x, y, is_wall);
		}

		template <typename IsWallFn>
		void Rebuild(int limit_w, int limit_h, IsWallFn && is_wall_fn)
		{
			std::memset(Bits, 0, sizeof(Bits));
			std::memset(ChunkCounts, 0, sizeof(ChunkCounts));
			const int max_x = std::clamp(limit_w, 0, MapW);
			const int max_y = std::clamp(limit_h, 0, MapH);
			for (int y = 0; y < max_y; y++) {
				for (int x = 0; x < max_x; x++) {
					if (is_wall_fn(x, y)) {
						const int idx = y * MapW + x;
						Bits[idx >> 6] |= (1ull << (idx & 63));
						ChunkCounts[y >> ChunkShift][x >> ChunkShift]++;
					}
				}
			}
			Valid = true;
		}

		bool Any_Wall_Near(int center_x, int center_y, int radius) const
		{
			if (radius < 0) {
				return false;
			}
			const int x0 = std::max(0, center_x - radius);
			const int x1 = std::min(MapW - 1, center_x + radius);
			const int y0 = std::max(0, center_y - radius);
			const int y1 = std::min(MapH - 1, center_y + radius);
			if (x0 > x1 || y0 > y1) {
				return false;
			}

			const int cx0 = x0 >> ChunkShift;
			const int cx1 = x1 >> ChunkShift;
			const int cy0 = y0 >> ChunkShift;
			const int cy1 = y1 >> ChunkShift;

			for (int cy = cy0; cy <= cy1; cy++) {
				for (int cx = cx0; cx <= cx1; cx++) {
					if (ChunkCounts[cy][cx] == 0) {
						continue;
					}
					const int sub_x0 = std::max(x0, cx << ChunkShift);
					const int sub_x1 = std::min(x1, (cx << ChunkShift) + ChunkSize - 1);
					const int sub_y0 = std::max(y0, cy << ChunkShift);
					const int sub_y1 = std::min(y1, (cy << ChunkShift) + ChunkSize - 1);
					for (int y = sub_y0; y <= sub_y1; y++) {
						const int row_base = y * MapW;
						for (int x = sub_x0; x <= sub_x1; x++) {
							const int idx = row_base + x;
							if (((Bits[idx >> 6] >> (idx & 63)) & 1ull) != 0ull) {
								return true;
							}
						}
					}
				}
			}
			return false;
		}

		uint16_t Chunk_Count(int cx, int cy) const
		{
			if ((unsigned)cx >= (unsigned)ChunksW || (unsigned)cy >= (unsigned)ChunksH) {
				return 0;
			}
			return ChunkCounts[cy][cx];
		}

	private:
		void Set_Cell_Internal(int x, int y, bool is_wall)
		{
			const int idx = y * MapW + x;
			const uint64_t mask = (1ull << (idx & 63));
			const bool was_wall = (Bits[idx >> 6] & mask) != 0ull;
			if (was_wall == is_wall) {
				return;
			}
			if (is_wall) {
				Bits[idx >> 6] |= mask;
				ChunkCounts[y >> ChunkShift][x >> ChunkShift]++;
			} else {
				Bits[idx >> 6] &= ~mask;
				ChunkCounts[y >> ChunkShift][x >> ChunkShift]--;
			}
		}

		uint64_t Bits[BitWords] = {};
		uint16_t ChunkCounts[ChunksH][ChunksW] = {};
		bool Valid = false;
	};

	/*=========================================================================
	 * 2.1b: Monotonic Stamp Grid + Spatial Wall-Looker Bins for AIVision
	 *=======================================================================*/
	inline int Exact_Cell_Distance(int dx, int dy)
	{
		const short sdx = static_cast<short>(dx);
		const short sdy = static_cast<short>(dy);
		const short len = static_cast<short>(std::sqrt(static_cast<double>(sdx) * static_cast<double>(sdx) + static_cast<double>(sdy) * static_cast<double>(sdy)));
		return static_cast<int>(len);
	}

	template <int MapW = 512, int MapH = 512, int ChunkShift = 4, int MaxStampRange = 32>
	class VisionStampGrid
	{
	public:
		static constexpr int ChunkSize = 1 << ChunkShift;
		static constexpr int ChunksW = (MapW + ChunkSize - 1) >> ChunkShift;
		static constexpr int ChunksH = (MapH + ChunkSize - 1) >> ChunkShift;

		struct LookerEntry
		{
			int X;
			int Y;
			int Range;
			bool IsWallBlocked;
		};

		VisionStampGrid(void)
		{
			Init_Disk_Table();
		}

		void Reset(void)
		{
			Generation = 0;
			std::memset(SeenStamp, 0, sizeof(SeenStamp));
			std::memset(LookerCellStamp, 0, sizeof(LookerCellStamp));
			std::memset(WallChunkStamp, 0, sizeof(WallChunkStamp));
			AllLookers.clear();
			WallLookers.clear();
			FallbackLookers.clear();
		}

		void Begin_Pass(void)
		{
			if (!DiskTableReady) {
				Init_Disk_Table();
			}
			Generation++;
			if (Generation == 0) {
				std::memset(SeenStamp, 0, sizeof(SeenStamp));
				std::memset(LookerCellStamp, 0, sizeof(LookerCellStamp));
				std::memset(WallChunkStamp, 0, sizeof(WallChunkStamp));
				Generation = 1;
			}
			AllLookers.clear();
			WallLookers.clear();
			FallbackLookers.clear();
		}

		void Add_Looker(int x, int y, int range, bool is_wall_blocked)
		{
			if (range <= 0) {
				return;
			}
			LookerEntry entry{ x, y, range, is_wall_blocked };
			AllLookers.push_back(entry);

			if (!is_wall_blocked && (unsigned)x < (unsigned)MapW && (unsigned)y < (unsigned)MapH && range <= MaxStampRange) {
				const int cidx = y * MapW + x;
				if (LookerCellStamp[cidx] == Generation && LookerCellMaxRange[cidx] >= range) {
					return;
				}
				LookerCellStamp[cidx] = Generation;
				LookerCellMaxRange[cidx] = static_cast<int16_t>(range);

				for (int dy = -range; dy <= range; dy++) {
					const int ty = y + dy;
					if ((unsigned)ty >= (unsigned)MapH) {
						continue;
					}
					const int hw = DiskHalfWidth[range][dy < 0 ? -dy : dy];
					if (hw < 0) {
						continue;
					}
					const int x0 = std::max(0, x - hw);
					const int x1 = std::min(MapW - 1, x + hw);
					uint32_t * row = &SeenStamp[ty * MapW];
					for (int tx = x0; tx <= x1; tx++) {
						row[tx] = Generation;
					}
				}
				return;
			}

			if (is_wall_blocked) {
				const int widx = static_cast<int>(WallLookers.size());
				WallLookers.push_back(entry);

				const int x0 = std::max(0, x - range);
				const int x1 = std::min(MapW - 1, x + range);
				const int y0 = std::max(0, y - range);
				const int y1 = std::min(MapH - 1, y + range);
				if (x0 <= x1 && y0 <= y1) {
					const int cx0 = x0 >> ChunkShift;
					const int cx1 = x1 >> ChunkShift;
					const int cy0 = y0 >> ChunkShift;
					const int cy1 = y1 >> ChunkShift;
					for (int cy = cy0; cy <= cy1; cy++) {
						for (int cx = cx0; cx <= cx1; cx++) {
							if (WallChunkStamp[cy][cx] != Generation) {
								WallChunkStamp[cy][cx] = Generation;
								WallChunkLookers[cy][cx].clear();
							}
							WallChunkLookers[cy][cx].push_back(widx);
						}
					}
				}
				if (x - range < 0 || x + range >= MapW || y - range < 0 || y + range >= MapH) {
					FallbackLookers.push_back(entry);
				}
			} else {
				FallbackLookers.push_back(entry);
			}
		}

		template <typename BlockedFn>
		bool Is_Cell_Visible(int target_x, int target_y, BlockedFn && blocked_fn) const
		{
			if ((unsigned)target_x < (unsigned)MapW && (unsigned)target_y < (unsigned)MapH) {
				if (SeenStamp[target_y * MapW + target_x] == Generation) {
					return true;
				}
				const int cx = target_x >> ChunkShift;
				const int cy = target_y >> ChunkShift;
				if (WallChunkStamp[cy][cx] == Generation) {
					const std::vector<int> & indices = WallChunkLookers[cy][cx];
					for (size_t i = 0; i < indices.size(); i++) {
						const LookerEntry & looker = WallLookers[indices[i]];
						const int dx = target_x - looker.X;
						const int dy = target_y - looker.Y;
						if (dx > looker.Range || dx < -looker.Range || dy > looker.Range || dy < -looker.Range) {
							continue;
						}
						if (Exact_Cell_Distance(dx, dy) <= looker.Range) {
							if (!blocked_fn(looker.X, looker.Y, target_x, target_y)) {
								return true;
							}
						}
					}
				}
				for (size_t i = 0; i < FallbackLookers.size(); i++) {
					const LookerEntry & looker = FallbackLookers[i];
					const int dx = target_x - looker.X;
					const int dy = target_y - looker.Y;
					if (dx > looker.Range || dx < -looker.Range || dy > looker.Range || dy < -looker.Range) {
						continue;
					}
					if (Exact_Cell_Distance(dx, dy) <= looker.Range) {
						if (looker.IsWallBlocked && blocked_fn(looker.X, looker.Y, target_x, target_y)) {
							continue;
						}
						return true;
					}
				}
				return false;
			}

			// Out-of-bounds target cell fallback: test all lookers identically to baseline.
			for (size_t i = 0; i < AllLookers.size(); i++) {
				const LookerEntry & looker = AllLookers[i];
				const int dx = target_x - looker.X;
				const int dy = target_y - looker.Y;
				if (dx > looker.Range || dx < -looker.Range || dy > looker.Range || dy < -looker.Range) {
					continue;
				}
				if (Exact_Cell_Distance(dx, dy) <= looker.Range) {
					if (looker.IsWallBlocked && blocked_fn(looker.X, looker.Y, target_x, target_y)) {
						continue;
					}
					return true;
				}
			}
			return false;
		}

	private:
		void Init_Disk_Table(void)
		{
			for (int r = 0; r <= MaxStampRange; r++) {
				for (int dy = 0; dy <= MaxStampRange; dy++) {
					int best_dx = -1;
					if (dy <= r) {
						for (int dx = 0; dx <= r; dx++) {
							if (Exact_Cell_Distance(dx, dy) <= r) {
								best_dx = dx;
							} else {
								break;
							}
						}
					}
					DiskHalfWidth[r][dy] = static_cast<int16_t>(best_dx);
				}
			}
			DiskTableReady = true;
		}

		uint32_t SeenStamp[MapW * MapH] = {};
		uint32_t LookerCellStamp[MapW * MapH] = {};
		int16_t LookerCellMaxRange[MapW * MapH] = {};
		uint32_t WallChunkStamp[ChunksH][ChunksW] = {};
		std::vector<int> WallChunkLookers[ChunksH][ChunksW];
		std::vector<LookerEntry> AllLookers;
		std::vector<LookerEntry> WallLookers;
		std::vector<LookerEntry> FallbackLookers;
		int16_t DiskHalfWidth[MaxStampRange + 1][MaxStampRange + 1] = {};
		uint32_t Generation = 0;
		bool DiskTableReady = false;
	};

	/*=========================================================================
	 * 2.2: Deterministic Order-Preserving Sub-List
	 *=======================================================================*/
	template <typename T>
	class OrderedSubList
	{
	public:
		void Invalidate(void)
		{
			Valid = false;
			Items.clear();
		}

		void Clear_Valid(void)
		{
			Items.clear();
			Valid = true;
		}

		bool Is_Valid(void) const { return Valid; }

		void Append_If_Valid(T item)
		{
			if (Valid) {
				Items.push_back(item);
			}
		}

		void Append_Unique_If_Valid(T item)
		{
			if (Valid && std::find(Items.begin(), Items.end(), item) == Items.end()) {
				Items.push_back(item);
			}
		}

		// Removes the first matching occurrence while preserving exact relative order,
		// matching DynamicVectorClass<T>::Delete semantics bit-for-bit.
		void Remove_First_If_Valid(T item)
		{
			if (!Valid) {
				return;
			}
			for (size_t i = 0; i < Items.size(); i++) {
				if (Items[i] == item) {
					Items.erase(Items.begin() + static_cast<std::ptrdiff_t>(i));
					return;
				}
			}
		}

		void Remove_All_If_Valid(T item)
		{
			if (!Valid) {
				return;
			}
			Items.erase(std::remove(Items.begin(), Items.end(), item), Items.end());
		}

		template <typename CountFn, typename GetFn, typename PredFn>
		void Ensure(CountFn && count_fn, GetFn && get_fn, PredFn && pred_fn)
		{
			if (Valid) {
				return;
			}
			Items.clear();
			const int count = count_fn();
			for (int i = 0; i < count; i++) {
				T candidate = get_fn(i);
				if (candidate != nullptr && pred_fn(candidate)) {
					Items.push_back(candidate);
				}
			}
			Valid = true;
		}

		std::vector<T> const & Data(void) const { return Items; }
		int Count(void) const { return static_cast<int>(Items.size()); }
		T operator[](int index) const { return Items[static_cast<size_t>(index)]; }

	private:
		std::vector<T> Items;
		bool Valid = false;
	};

	/*=========================================================================
	 * 2.3: Mathematical Score Upper Bound & Sector Tie-Breaking for Hunt/Rings
	 *=======================================================================*/
	struct ThreatUpperBoundParams
	{
		double MaxTargetWeaponTerm = 0.0;       // >= max(0, max_target (+- targ_eff * wh_mod))
		double MaxSpecialThreatTerm = 0.0;      // >= max_target (targ_spec * SpecialThreatValue)
		double MaxEnemyHouseBonus = 0.0;        // >= (Enemy != NONE ? max(0, EnemyHouseThreatBonus) : 0)
		double MaxMyWeaponTerm = 0.0;           // >= max_{my_slot, armor} (my_eff * my_wh_mod)
		double MaxStrengthTerm = 0.0;           // >= max_target (HealthRatio * targ_str)
		double TargetDistanceCoeff = 0.0;       // target_distance_coefficient
		int MaxMyRangeCells = 0;                // max_{my_slot} (range_leptons / 256)
		int MaxPowerBonus = 0;                  // (method & THREAT_POWER) ? MaxPower * 1000 : 0
		int MaxTierBonus = 0;                   // ranks_targets ? max possible Target_Tier_Bonus : 0
		bool DistanceInCells = true;            // true when firing_coord == COORD_NONE or AIFix::Threat_Distance_In_Cells()
	};

	// Returns a mathematically proven upper bound V_max >= value for ANY valid target
	// whose 3D lepton distance from the reference coordinate is >= min_lepton_dist.
	inline int Compute_Threat_Upper_Bound(ThreatUpperBoundParams const & p, int min_lepton_dist)
	{
		const int safe_lepton_dist = std::max(0, min_lepton_dist);
		const int min_dist = p.DistanceInCells ? (safe_lepton_dist / 256) : safe_lepton_dist;
		const int excess_dist = std::max(0, min_dist - std::max(0, p.MaxMyRangeCells));

		double dist_term = 0.0;
		if (p.TargetDistanceCoeff < 0.0) {
			dist_term = static_cast<double>(excess_dist) * p.TargetDistanceCoeff;
		} else if (p.TargetDistanceCoeff > 0.0) {
			// Non-standard positive distance coefficient: threat grows with distance, so no finite distance cap.
			return INT_MAX;
		}

		const double upper_threat =
			p.MaxTargetWeaponTerm +
			p.MaxSpecialThreatTerm +
			p.MaxEnemyHouseBonus +
			p.MaxMyWeaponTerm +
			p.MaxStrengthTerm +
			dist_term +
			100000.0;

		// Add +1 safety margin against any IEEE-754 intermediate rounding order differences,
		// and apply max(1, raw) because Evaluate_Object clamps non-zero negative values to 1
		// (and IsAllToHunt can set value = 1).
		int64_t raw_upper = 1;
		if (upper_threat >= 1.0) {
			if (upper_threat >= static_cast<double>(INT_MAX - 2)) {
				return INT_MAX;
			}
			raw_upper = std::max<int64_t>(1, static_cast<int64_t>(std::floor(upper_threat)) + 1);
		}

		int64_t total_upper = raw_upper + static_cast<int64_t>(std::max(0, p.MaxPowerBonus)) + static_cast<int64_t>(std::max(0, p.MaxTierBonus));
		if (total_upper >= INT_MAX) {
			return INT_MAX;
		}
		return static_cast<int>(std::max<int64_t>(1, total_upper));
	}

	// Exact minimum possible 3D lepton distance from (ref_x, ref_y, ref_z) to ANY coordinate
	// whose As_Cell() = (X / 256, Y / 256) falls in 16x16 sector (sx, sy) (0 <= sx, sy < 32).
	// Note: for sx == 0, C++ integer division truncates toward zero so X in [-255, 4095] maps to cell 0..15.
	inline int Sector_Min_Lepton_Distance(int ref_x, int ref_y, int sx, int sy, int chunk_shift = 4)
	{
		const int chunk_cells = 1 << chunk_shift;
		const int chunk_leptons = chunk_cells * 256;
		const int x_min = (sx == 0) ? -255 : (sx * chunk_leptons);
		const int x_max = sx * chunk_leptons + chunk_leptons - 1;
		const int y_min = (sy == 0) ? -255 : (sy * chunk_leptons);
		const int y_max = sy * chunk_leptons + chunk_leptons - 1;

		const int dx = (ref_x < x_min) ? (x_min - ref_x) : ((ref_x > x_max) ? (ref_x - x_max) : 0);
		const int dy = (ref_y < y_min) ? (y_min - ref_y) : ((ref_y > y_max) ? (ref_y - y_max) : 0);
		return static_cast<int>(std::sqrt(static_cast<double>(dx) * static_cast<double>(dx) + static_cast<double>(dy) * static_cast<double>(dy)));
	}

	// Strict total order matching sequential Technos[0..N-1] tie-breaking bit-for-bit regardless of sector visit order.
	inline bool Is_Better_Hunt_Candidate(
		int cand_val, int cand_dist, int cand_idx,
		bool has_best, int best_val, int best_dist, int best_idx,
		bool dist_tiebreak)
	{
		if (!has_best || cand_val > best_val) {
			return true;
		}
		if (cand_val < best_val) {
			return false;
		}
		if (dist_tiebreak) {
			if (cand_dist != best_dist) {
				return cand_dist < best_dist;
			}
		}
		return cand_idx < best_idx;
	}

	// Returns true iff NO candidate in a sector with (sector_vmax, sector_min_dist, sector_min_idx)
	// can beat the current winner under Is_Better_Hunt_Candidate.
	inline bool Can_Prune_Hunt_Sector(
		int sector_vmax, int sector_min_dist, int sector_min_idx,
		bool has_best, int best_val, int best_dist, int best_idx,
		bool dist_tiebreak)
	{
		if (!has_best) {
			return false;
		}
		if (sector_vmax < best_val) {
			return true;
		}
		if (sector_vmax > best_val) {
			return false;
		}
		if (dist_tiebreak) {
			if (sector_min_dist > best_dist) {
				return true;
			}
			if (sector_min_dist < best_dist) {
				return false;
			}
		}
		return sector_min_idx > best_idx;
	}

	/*=========================================================================
	 * 2.4a: 0-ULP Bit-Exact A* Hypotenuse Table
	 *=======================================================================*/
	template <int Dim = 512>
	class HypotTable2D
	{
	public:
		HypotTable2D(void)
		{
			for (int dy = 0; dy < Dim; dy++) {
				for (int dx = 0; dx < Dim; dx++) {
					Table[dy][dx] = std::sqrt(dx * dx + dy * dy);
				}
			}
		}

		// Returns the exact double value of std::sqrt(dx * dx + dy * dy) so that
		// `float(MovementCost + Lookup(dx, dy))` executes the identical IEEE-754
		// double addition + single round-to-float as `MovementCost + std::sqrt(dx * dx + dy * dy)`.
		double Lookup(int dx, int dy) const
		{
			const int adx = dx < 0 ? -dx : dx;
			const int ady = dy < 0 ? -dy : dy;
			if ((unsigned)adx < (unsigned)Dim && (unsigned)ady < (unsigned)Dim) {
				return Table[ady][adx];
			}
			return std::sqrt(adx * adx + ady * ady);
		}

	private:
		double Table[Dim][Dim];
	};

	/*=========================================================================
	 * 2.4b: Deterministic 2-Way Set-Associative Test_Cell_Walk Memo Cache
	 *=======================================================================*/
	struct WalkMemoKey
	{
		static constexpr int MaxInlineTubes = 8;

		int32_t StartSubzone[3] = { -1, -1, -1 };
		int32_t EndSubzone[3] = { -1, -1, -1 };
		uint8_t MZone = 0;
		uint8_t PassabilityMask = 0;
		uint8_t AvoidThreats = 0;
		uint8_t TubeValidMask = 0;
		int16_t HouseID = -1;
		uint16_t TubeCount = 0;
		uint32_t ThreatEpoch = 0;
		uint64_t ThreatAvoidanceBits = 0;
		uint32_t TubePenaltyBits[MaxInlineTubes] = {};

		bool operator==(WalkMemoKey const & other) const
		{
			return StartSubzone[0] == other.StartSubzone[0]
				&& StartSubzone[1] == other.StartSubzone[1]
				&& StartSubzone[2] == other.StartSubzone[2]
				&& EndSubzone[0] == other.EndSubzone[0]
				&& EndSubzone[1] == other.EndSubzone[1]
				&& EndSubzone[2] == other.EndSubzone[2]
				&& MZone == other.MZone
				&& PassabilityMask == other.PassabilityMask
				&& AvoidThreats == other.AvoidThreats
				&& TubeValidMask == other.TubeValidMask
				&& HouseID == other.HouseID
				&& TubeCount == other.TubeCount
				&& ThreatEpoch == other.ThreatEpoch
				&& ThreatAvoidanceBits == other.ThreatAvoidanceBits
				&& std::memcmp(TubePenaltyBits, other.TubePenaltyBits, sizeof(TubePenaltyBits)) == 0;
		}
	};

	struct WalkMemoValue
	{
		bool Reachable = false;
		int32_t FineNodeCount = 0;
		int32_t FinePath0 = 0;
		int32_t FinePath1 = 0;
		int32_t FinePathPenult = 0;
		int32_t FinePathLast = 0;
	};

	template <size_t NumSets = 2048>
	class WalkMemoCache
	{
		static_assert((NumSets & (NumSets - 1)) == 0, "NumSets must be a power of two");

	public:
		void Reset(void)
		{
			Generation = 1;
			ThreatEpoch = 1;
			LastFrame = INT_MIN;
			Hits = 0;
			Misses = 0;
			for (size_t i = 0; i < NumSets; i++) {
				Sets[i].Ways[0].Stamp = 0;
				Sets[i].Ways[1].Stamp = 0;
				Sets[i].NextWay = 0;
			}
		}

		void Sync_Frame(int current_frame)
		{
			if (current_frame != LastFrame) {
				LastFrame = current_frame;
				Invalidate();
			}
		}

		void Invalidate(void)
		{
			Generation++;
			if (Generation == 0) {
				for (size_t i = 0; i < NumSets; i++) {
					Sets[i].Ways[0].Stamp = 0;
					Sets[i].Ways[1].Stamp = 0;
				}
				Generation = 1;
			}
		}

		void Invalidate_Threat(void)
		{
			ThreatEpoch++;
			if (ThreatEpoch == 0) {
				ThreatEpoch = 1;
				Invalidate();
			}
		}

		uint32_t Current_Threat_Epoch(void) const { return ThreatEpoch; }

		bool Lookup(WalkMemoKey const & key, WalkMemoValue & out_value)
		{
			const size_t set_idx = Hash_Key(key) & (NumSets - 1);
			Set & set = Sets[set_idx];
			for (int w = 0; w < 2; w++) {
				if (set.Ways[w].Stamp == Generation && set.Ways[w].Key == key) {
					set.NextWay = static_cast<uint8_t>(1 - w);
					out_value = set.Ways[w].Value;
					Hits++;
					return true;
				}
			}
			Misses++;
			return false;
		}

		void Insert(WalkMemoKey const & key, WalkMemoValue const & value)
		{
			const size_t set_idx = Hash_Key(key) & (NumSets - 1);
			Set & set = Sets[set_idx];
			for (int w = 0; w < 2; w++) {
				if (set.Ways[w].Stamp != Generation || set.Ways[w].Key == key) {
					set.Ways[w].Stamp = Generation;
					set.Ways[w].Key = key;
					set.Ways[w].Value = value;
					set.NextWay = static_cast<uint8_t>(1 - w);
					return;
				}
			}
			const int victim = set.NextWay & 1;
			set.Ways[victim].Stamp = Generation;
			set.Ways[victim].Key = key;
			set.Ways[victim].Value = value;
			set.NextWay = static_cast<uint8_t>(1 - victim);
		}

		uint64_t Hit_Count(void) const { return Hits; }
		uint64_t Miss_Count(void) const { return Misses; }

	private:
		struct Entry
		{
			uint32_t Stamp = 0;
			WalkMemoKey Key;
			WalkMemoValue Value;
		};

		struct Set
		{
			Entry Ways[2];
			uint8_t NextWay = 0;
		};

		static uint64_t Hash_Key(WalkMemoKey const & k)
		{
			uint64_t h = 14695981039346656037ull;
			auto mix = [&h](uint64_t v) {
				h ^= v;
				h *= 1099511628211ull;
			};
			mix(static_cast<uint32_t>(k.StartSubzone[0]));
			mix(static_cast<uint32_t>(k.StartSubzone[1]));
			mix(static_cast<uint32_t>(k.StartSubzone[2]));
			mix(static_cast<uint32_t>(k.EndSubzone[0]));
			mix(static_cast<uint32_t>(k.EndSubzone[1]));
			mix(static_cast<uint32_t>(k.EndSubzone[2]));
			mix((static_cast<uint64_t>(k.MZone) << 24)
				| (static_cast<uint64_t>(k.PassabilityMask) << 16)
				| (static_cast<uint64_t>(k.AvoidThreats) << 8)
				| static_cast<uint64_t>(k.TubeValidMask));
			if (k.AvoidThreats) {
				mix(static_cast<uint64_t>(static_cast<uint16_t>(k.HouseID)));
				mix(k.ThreatEpoch);
				mix(k.ThreatAvoidanceBits);
			}
			if (k.TubeCount > 0) {
				mix(k.TubeCount);
				for (int i = 0; i < WalkMemoKey::MaxInlineTubes; i++) {
					if (k.TubePenaltyBits[i] != 0) {
						mix((static_cast<uint64_t>(i) << 32) | k.TubePenaltyBits[i]);
					}
				}
			}
			return h ^ (h >> 32);
		}

		Set Sets[NumSets];
		uint32_t Generation = 1;
		uint32_t ThreatEpoch = 1;
		int LastFrame = INT_MIN;
		uint64_t Hits = 0;
		uint64_t Misses = 0;
	};
}
