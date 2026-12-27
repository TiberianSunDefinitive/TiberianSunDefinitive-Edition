/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "aitarget.h"
#include "simopt2.h"
#include "stance.h"
#include "wallline.h"

#include <algorithm>
#include <bit>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace
{
	// Deterministic xorshift64* PRNG (no C library rand/srand).
	struct Rng
	{
		uint64_t State = 0x9E3779B97F4A7C15ull;

		explicit Rng(uint64_t seed) : State(seed ? seed : 1ull) {}

		uint64_t Next_U64(void)
		{
			uint64_t x = State;
			x ^= x >> 12;
			x ^= x << 25;
			x ^= x >> 27;
			State = x;
			return x * 0x2545F4914F6CDD1Dull;
		}

		int Range(int lo, int hi)
		{
			if (hi <= lo) return lo;
			uint64_t const span = static_cast<uint64_t>(hi - lo) + 1ull;
			return lo + static_cast<int>(Next_U64() % span);
		}

		double Uniform(double lo, double hi)
		{
			double const t = static_cast<double>(Next_U64() >> 11) * (1.0 / 9007199254740992.0);
			return lo + (hi - lo) * t;
		}
	};

	int Failures = 0;

	#define CHECK(cond, ...) \
		do { \
			if (!(cond)) { \
				std::printf("FAIL [%s:%d]: ", __FILE__, __LINE__); \
				std::printf(__VA_ARGS__); \
				std::printf("\n"); \
				Failures++; \
				return; \
			} \
		} while (0)

	/*-------------------------------------------------------------------------
	 * Test 1: 16x16 Wall-Chunk Counter + AIVision Stamp Grid vs Brute-Force
	 *-----------------------------------------------------------------------*/
	void Test_Wall_Chunks_And_Vision_Stamp_Grid(void)
	{
		constexpr int MapW = 128;
		constexpr int MapH = 128;

		struct MockCell
		{
			bool InRadar = false;
			bool IsWall = false;
			int WallOwner = -1;
			uint32_t SensedMask = 0;
		};

		std::vector<MockCell> map(MapW * MapH);
		auto cell_at = [&](int x, int y) -> MockCell & {
			return map[y * MapW + x];
		};

		Rng rng(0xA1715104ull);
		for (int y = 0; y < MapH; y++) {
			for (int x = 0; x < MapW; x++) {
				// Diamond radar region inside 128x128
				bool const in_radar = (x >= 4 && x < MapW - 4 && y >= 4 && y < MapH - 4 && std::abs(x - y) < 88);
				cell_at(x, y).InRadar = in_radar;
				if (in_radar && rng.Range(0, 19) == 0) {
					cell_at(x, y).IsWall = true;
					cell_at(x, y).WallOwner = rng.Range(0, 3);
				}
				if (in_radar && rng.Range(0, 14) == 0) {
					cell_at(x, y).SensedMask = (1u << rng.Range(0, 3));
				}
			}
		}
		// Place an explicit diagonal wall pinch to exercise corner blocking
		cell_at(40, 41).InRadar = true; cell_at(40, 41).IsWall = true; cell_at(40, 41).WallOwner = 2;
		cell_at(41, 40).InRadar = true; cell_at(41, 40).IsWall = true; cell_at(41, 40).WallOwner = 2;

		SimOpt2::WallChunkGrid<MapW, MapH, 4> wall_chunks;
		wall_chunks.Rebuild(MapW, MapH, [&](int x, int y) {
			return cell_at(x, y).InRadar && cell_at(x, y).IsWall;
		});

		auto brute_any_wall_near = [&](int cx, int cy, int radius) {
			for (int y = cy - radius; y <= cy + radius; y++) {
				for (int x = cx - radius; x <= cx + radius; x++) {
					if (x >= 0 && x < MapW && y >= 0 && y < MapH && cell_at(x, y).InRadar && cell_at(x, y).IsWall) {
						return true;
					}
				}
			}
			return false;
		};

		// Mutate walls incrementally (place, destroy, idempotent repeat) and verify parity
		for (int step = 0; step < 300; step++) {
			int const mx = rng.Range(0, MapW - 1);
			int const my = rng.Range(0, MapH - 1);
			if (cell_at(mx, my).InRadar) {
				cell_at(mx, my).IsWall = (rng.Range(0, 2) == 0);
				cell_at(mx, my).WallOwner = rng.Range(0, 3);
			}
			bool const now_wall = cell_at(mx, my).InRadar && cell_at(mx, my).IsWall;
			wall_chunks.Sync_Cell(mx, my, now_wall);
			wall_chunks.Sync_Cell(mx, my, now_wall); // Idempotent second call

			int const qx = rng.Range(-3, MapW + 3);
			int const qy = rng.Range(-3, MapH + 3);
			int const qr = rng.Range(0, 18);
			CHECK(wall_chunks.Any_Wall_Near(qx, qy, qr) == brute_any_wall_near(qx, qy, qr),
				"WallChunkGrid mismatch at (%d,%d) r=%d step=%d", qx, qy, qr, step);
		}

		// Now test AIVision::Update stamp grid + spatial wall-lookers vs brute-force across 40 passes
		SimOpt2::VisionStampGrid<MapW, MapH, 4, 20> vision_grid;

		struct MockObject
		{
			int X, Y;
			int House;
			int Range;
			bool IsAircraft;
			bool SeesOverWalls;
			bool Stealthed;
		};

		// House 0 & 1 allied; House 2 & 3 enemies
		auto is_ally = [](int h1, int h2) {
			return (h1 == h2) || ((h1 <= 1) && (h2 <= 1));
		};

		for (int pass = 0; pass < 40; pass++) {
			int const observer_house = pass % 2;
			std::vector<MockObject> objects;
			int const n_obj = 220;
			for (int i = 0; i < n_obj; i++) {
				MockObject o;
				o.X = (i % 25 == 0) ? rng.Range(-2, MapW + 2) : rng.Range(5, MapW - 6);
				o.Y = (i % 25 == 0) ? rng.Range(-2, MapH + 2) : rng.Range(5, MapH - 6);
				o.House = rng.Range(0, 3);
				o.Range = (i % 19 == 0) ? rng.Range(21, 26) : rng.Range(1, 14); // Include > MaxStampRange
				o.IsAircraft = (rng.Range(0, 5) == 0);
				o.SeesOverWalls = (rng.Range(0, 4) == 0);
				o.Stealthed = (rng.Range(0, 4) == 0);
				objects.push_back(o);
			}

			auto sensor_covers = [&](int tx, int ty, int house) {
				if (tx < 0 || tx >= MapW || ty < 0 || ty >= MapH || !cell_at(tx, ty).InRadar) {
					return false;
				}
				uint32_t const sm = cell_at(tx, ty).SensedMask;
				for (int h = 0; h < 4; h++) {
					if (is_ally(house, h) && ((sm >> h) & 1u) != 0) {
						return true;
					}
				}
				return false;
			};

			auto line_crosses_enemy_wall = [&](int fx, int fy, int tx, int ty, int house) {
				return WallLine::Crosses(fx, fy, tx, ty, [&](int wx, int wy) {
					if (wx < 0 || wx >= MapW || wy < 0 || wy >= MapH || !cell_at(wx, wy).IsWall) {
						return false;
					}
					return WallLine::Wall_Blocks(true, is_ally(house, cell_at(wx, wy).WallOwner));
				});
			};

			auto wall_blocked = [&](int fx, int fy, int tx, int ty) {
				return line_crosses_enemy_wall(fx, fy, tx, ty, observer_house) && !sensor_covers(tx, ty, observer_house);
			};

			auto stealth_hidden = [&](MockObject const & obj, int house) {
				if (!obj.Stealthed || is_ally(house, obj.House)) {
					return false;
				}
				if (obj.X >= 0 && obj.X < MapW && obj.Y >= 0 && obj.Y < MapH && ((cell_at(obj.X, obj.Y).SensedMask >> house) & 1u) != 0) {
					return false;
				}
				return true;
			};

			struct RefLooker { int X, Y, Range; bool WallBlocked; };
			std::vector<RefLooker> ref_lookers;
			vision_grid.Begin_Pass();

			for (MockObject const & o : objects) {
				if (!is_ally(observer_house, o.House) || o.Range <= 0) {
					continue;
				}
				bool const applies = !o.IsAircraft && !o.SeesOverWalls;
				bool const wb = applies && wall_chunks.Any_Wall_Near(o.X, o.Y, o.Range);
				CHECK(wb == (applies && brute_any_wall_near(o.X, o.Y, o.Range)), "Any_Wall_Near parity failed");
				ref_lookers.push_back(RefLooker{ o.X, o.Y, o.Range, wb });
				vision_grid.Add_Looker(o.X, o.Y, o.Range, wb);
			}

			for (size_t idx = 0; idx < objects.size(); idx++) {
				MockObject const & target = objects[idx];
				if (is_ally(observer_house, target.House)) {
					continue;
				}

				bool ref_vis = false;
				for (RefLooker const & l : ref_lookers) {
					int const dx = target.X - l.X;
					int const dy = target.Y - l.Y;
					if (dx > l.Range || dx < -l.Range || dy > l.Range || dy < -l.Range) {
						continue;
					}
					if (SimOpt2::Exact_Cell_Distance(dx, dy) <= l.Range) {
						if (l.WallBlocked && wall_blocked(l.X, l.Y, target.X, target.Y)) {
							continue;
						}
						ref_vis = true;
						break;
					}
				}
				bool const ref_seen = ref_vis && !stealth_hidden(target, observer_house);

				int sensor_cached = -1;
				bool const opt_vis = vision_grid.Is_Cell_Visible(target.X, target.Y, [&](int lx, int ly, int tx, int ty) {
					if (sensor_cached == 1) return false;
					if (!line_crosses_enemy_wall(lx, ly, tx, ty, observer_house)) return false;
					if (sensor_cached < 0) sensor_cached = sensor_covers(tx, ty, observer_house) ? 1 : 0;
					return sensor_cached == 0;
				});
				bool const opt_seen = opt_vis && !stealth_hidden(target, observer_house);

				CHECK(opt_vis == ref_vis && opt_seen == ref_seen,
					"AIVision parity mismatch pass=%d idx=%zu target=(%d,%d)", pass, idx, target.X, target.Y);
			}
		}
	}

	/*-------------------------------------------------------------------------
	 * Test 2: AStar HypotTable Exact 0-ULP Parity (double & float Score)
	 *-----------------------------------------------------------------------*/
	void Test_Hypot_Table_Zero_Ulp(void)
	{
		static SimOpt2::HypotTable2D<512> const hypot_table;

		// Full 512x512 table range + negative deltas + beyond-table fallback up to 540
		float const sample_costs[] = {
			0.0f, 1.0f, 1.001f, 1.4142135f, 3.007f, 17.125f, 123.45678f, 999.99994f, 4321.875f
		};

		for (int dy = -8; dy <= 540; dy += (dy < 512 && dy >= 0 ? 1 : 3)) {
			for (int dx = -8; dx <= 540; dx += (dx < 512 && dx >= 0 ? 1 : 3)) {
				int const adx = dx < 0 ? -dx : dx;
				int const ady = dy < 0 ? -dy : dy;
				double const ref_d = std::sqrt(adx * adx + ady * ady);
				double const got_d = hypot_table.Lookup(dx, dy);

				CHECK(std::bit_cast<uint64_t>(got_d) == std::bit_cast<uint64_t>(ref_d),
					"HypotTable double bit mismatch at (%d,%d)", dx, dy);

				// Check float Score = float(MovementCost + sqrt) bit-exactness across sample costs
				if (((adx + ady) & 15) == 0) {
					for (float mc : sample_costs) {
						float const ref_score = mc + std::sqrt(adx * adx + ady * ady);
						float const got_score = mc + hypot_table.Lookup(dx, dy);
						CHECK(std::bit_cast<uint32_t>(got_score) == std::bit_cast<uint32_t>(ref_score),
							"HypotTable float Score 1-ULP mismatch at (%d,%d) mc=%g", dx, dy, mc);
					}
				}
			}
		}
	}

	/*-------------------------------------------------------------------------
	 * Test 3: Test_Cell_Walk Memo Cache Hit, Key Discrimination & Invalidation
	 *-----------------------------------------------------------------------*/
	void Test_Walk_Memo_Cache(void)
	{
		SimOpt2::WalkMemoCache<64> memo;
		memo.Reset();
		memo.Sync_Frame(100);

		SimOpt2::WalkMemoKey k1;
		k1.StartSubzone[0] = 12; k1.StartSubzone[1] = 4; k1.StartSubzone[2] = 1;
		k1.EndSubzone[0] = 45;   k1.EndSubzone[1] = 11;  k1.EndSubzone[2] = 3;
		k1.MZone = 2;
		k1.PassabilityMask = 0x29; // Includes crushable bit

		SimOpt2::WalkMemoValue v1{ true, 7, 12, 18, 39, 45 };
		SimOpt2::WalkMemoValue out;

		CHECK(!memo.Lookup(k1, out), "Expected initial miss");
		memo.Insert(k1, v1);
		CHECK(memo.Lookup(k1, out), "Expected memo hit after insert");
		CHECK(out.Reachable && out.FineNodeCount == 7 && out.FinePath1 == 18 && out.FinePathPenult == 39,
			"Memo payload mismatch");

		// Crushable passability mask change must miss
		SimOpt2::WalkMemoKey k_crush = k1;
		k_crush.PassabilityMask ^= 0x20;
		CHECK(!memo.Lookup(k_crush, out), "Different crushable mask must not hit");

		// Tunnel penalty float bit change must miss
		SimOpt2::WalkMemoKey k_tube = k1;
		k_tube.TubeCount = 2;
		k_tube.TubeValidMask = 0x03;
		k_tube.TubePenaltyBits[0] = std::bit_cast<uint32_t>(12.5f);
		CHECK(!memo.Lookup(k_tube, out), "Penalized tunnel key must not hit non-tunnel entry");
		SimOpt2::WalkMemoValue v_tube{ true, 11, 12, 22, 41, 45 };
		memo.Insert(k_tube, v_tube);
		CHECK(memo.Lookup(k_tube, out) && out.FineNodeCount == 11, "Tunnel key hit failed");

		// Threat-avoiding key vs threat-ignoring key + selective threat invalidation
		SimOpt2::WalkMemoKey k_threat = k1;
		k_threat.AvoidThreats = 1;
		k_threat.HouseID = 3;
		k_threat.ThreatAvoidanceBits = std::bit_cast<uint64_t>(0.75);
		k_threat.ThreatEpoch = memo.Current_Threat_Epoch();
		SimOpt2::WalkMemoValue v_threat{ false, 0, 0, 0, 0, 0 };
		memo.Insert(k_threat, v_threat);
		CHECK(memo.Lookup(k_threat, out) && !out.Reachable, "Threat entry hit failed");

		// Bump threat epoch: non-threat k1 stays valid, updated threat epoch misses!
		memo.Invalidate_Threat();
		CHECK(memo.Lookup(k1, out) && out.FineNodeCount == 7, "Non-threat entry should survive threat bump");
		k_threat.ThreatEpoch = memo.Current_Threat_Epoch();
		CHECK(!memo.Lookup(k_threat, out), "Threat entry must miss after Invalidate_Threat");

		// Mid-frame subzone rebuild invalidates everything immediately
		memo.Invalidate();
		CHECK(!memo.Lookup(k1, out), "Entry must miss after subzone Invalidate()");
		CHECK(!memo.Lookup(k_tube, out), "Tunnel entry must miss after subzone Invalidate()");

		// Re-insert and verify per-frame advance invalidates cleanly
		memo.Insert(k1, v1);
		CHECK(memo.Lookup(k1, out), "Hit within same frame 100 failed");
		memo.Sync_Frame(101);
		CHECK(!memo.Lookup(k1, out), "Entry must miss after advancing to frame 101");

		// 2-way set-associative collision & LRU replacement (WalkMemoCache<1> has 1 set x 2 ways)
		SimOpt2::WalkMemoCache<1> small_memo;
		small_memo.Reset();
		small_memo.Sync_Frame(200);
		SimOpt2::WalkMemoKey ka = k1; ka.StartSubzone[0] = 101;
		SimOpt2::WalkMemoKey kb = k1; kb.StartSubzone[0] = 102;
		SimOpt2::WalkMemoKey kc = k1; kc.StartSubzone[0] = 103;
		SimOpt2::WalkMemoValue va{ true, 3, 1, 2, 3, 4 };
		SimOpt2::WalkMemoValue vb{ true, 4, 5, 6, 7, 8 };
		SimOpt2::WalkMemoValue vc{ true, 5, 9, 10, 11, 12 };
		small_memo.Insert(ka, va);
		small_memo.Insert(kb, vb);
		// Touch ka so kb becomes the LRU victim (NextWay = 1)
		CHECK(small_memo.Lookup(ka, out) && out.FineNodeCount == 3, "Way 0 lookup failed");
		small_memo.Insert(kc, vc);
		CHECK(small_memo.Lookup(kc, out) && out.FineNodeCount == 5, "Evicting insert lookup failed");
		CHECK(small_memo.Lookup(ka, out) && out.FineNodeCount == 3, "MRU entry ka must survive 2-way eviction");
		CHECK(!small_memo.Lookup(kb, out), "LRU entry kb must be evicted on 3rd insert into 2-way set");
	}

	/*-------------------------------------------------------------------------
	 * Test 4: Greatest_Threat Score Upper Bound & Sector Tie-Breaking Parity
	 *-----------------------------------------------------------------------*/
	void Test_Greatest_Threat_Bounds_And_Sector_Tiebreak(void)
	{
		Rng rng(0x5EC709B004Dull);

		struct MockTarget
		{
			int X, Y, Z;
			int Armor;
			int RTTI; // 0=bldg, 1=unit, 2=inf, 3=air
			bool Armed;
			bool ConsideredVehicle;
			bool IsEnemyHouse;
			bool TargetingScanner;
			double WarheadVsScanner;
			double SpecialThreat;
			double HealthRatio;
			double AreaMod;
			int Power;
		};

		for (int trial = 0; trial < 80; trial++) {
			int const scan_x = rng.Range(0, 512 * 256 - 1);
			int const scan_y = rng.Range(0, 512 * 256 - 1);
			int const scan_z = rng.Range(0, 512);
			bool const has_firing_coord = (trial % 3 != 0);
			int const fire_x = has_firing_coord ? (scan_x + rng.Range(-512, 512)) : 0;
			int const fire_y = has_firing_coord ? (scan_y + rng.Range(-512, 512)) : 0;
			int const fire_z = has_firing_coord ? scan_z : 0;

			bool const in_cells = (trial % 2 == 0);
			bool const ranks_targets = (trial % 3 == 0);
			bool const threat_power = (trial % 4 == 0);
			bool const all_to_hunt = (trial % 5 == 0);
			bool const has_enemy_house = (trial % 2 == 0);

			double const my_eff = rng.Uniform(-60.0, 220.0);
			double const targ_eff = rng.Uniform(-80.0, 240.0);
			double const targ_spec = rng.Uniform(-50.0, 150.0);
			double const targ_str = rng.Uniform(-120.0, 180.0);
			double const targ_dist = (trial % 15 == 0) ? rng.Uniform(0.0, 5.0) : rng.Uniform(-2500.0, -25.0);
			double const enemy_bonus = rng.Uniform(-20.0, 5000.0);

			double my_wh_mod[4];
			bool any_can_damage = false;
			for (int a = 0; a < 4; a++) {
				my_wh_mod[a] = (rng.Range(0, 5) == 0) ? 0.0 : rng.Uniform(0.25, 2.0);
				if (my_wh_mod[a] != 0.0) any_can_damage = true;
			}
			int const my_range_leptons = rng.Range(2, 12) * 256;

			int const n_targets = 160;
			std::vector<MockTarget> targets(n_targets);
			double global_max_wh_abs = 0.0;
			double global_max_spec = -1e300;
			double global_min_spec = 1e300;
			double global_max_hr = 1.0;
			int global_max_power = 0;

			for (int i = 0; i < n_targets; i++) {
				MockTarget & t = targets[i];
				if (i % 20 == 0) {
					// Include negative coordinates [-255, 0] in sector 0 and out-of-bounds targets
					t.X = rng.Range(-400, 500);
					t.Y = rng.Range(-400, 500);
				} else if (i % 7 == 0 && i > 0) {
					// Deliberately create exact ties at identical or symmetric coordinates!
					t = targets[i - 1];
					if (i % 14 == 0) {
						// Mirror around firing coord for equal distance in a different sector
						t.X = std::clamp(2 * (has_firing_coord ? fire_x : scan_x) - t.X, 0, 511 * 256);
						t.Y = std::clamp(2 * (has_firing_coord ? fire_y : scan_y) - t.Y, 0, 511 * 256);
					}
					continue;
				} else {
					t.X = rng.Range(0, 512 * 256 - 1);
					t.Y = rng.Range(0, 512 * 256 - 1);
				}
				t.Z = rng.Range(0, 512);
				t.Armor = rng.Range(0, 3);
				t.RTTI = rng.Range(0, 3);
				t.Armed = (rng.Range(0, 1) == 1);
				t.ConsideredVehicle = (t.RTTI == 1) || (t.RTTI == 0 && rng.Range(0, 6) == 0);
				t.IsEnemyHouse = has_enemy_house && (rng.Range(0, 1) == 1);
				t.TargetingScanner = (rng.Range(0, 3) == 0);
				t.WarheadVsScanner = rng.Uniform(0.0, 2.5);
				t.SpecialThreat = rng.Uniform(-20.0, 200.0);
				t.HealthRatio = (rng.Range(0, 15) == 0) ? rng.Uniform(1.0, 1.5) : rng.Uniform(0.05, 1.0);
				t.AreaMod = (rng.Range(0, 3) == 0) ? 0.25 : 1.0;
				t.Power = (t.RTTI == 0) ? rng.Range(-50, 300) : 0;

				global_max_wh_abs = std::max(global_max_wh_abs, std::abs(t.WarheadVsScanner));
				global_max_spec = std::max(global_max_spec, t.SpecialThreat);
				global_min_spec = std::min(global_min_spec, t.SpecialThreat);
				global_max_hr = std::max(global_max_hr, t.HealthRatio);
				if (t.RTTI == 0 && t.Power > global_max_power) global_max_power = t.Power;
			}
			for (int i = 0; i < n_targets; i++) {
				global_max_wh_abs = std::max(global_max_wh_abs, std::abs(targets[i].WarheadVsScanner));
				global_max_spec = std::max(global_max_spec, targets[i].SpecialThreat);
				global_min_spec = std::min(global_min_spec, targets[i].SpecialThreat);
				global_max_hr = std::max(global_max_hr, targets[i].HealthRatio);
				if (targets[i].RTTI == 0 && targets[i].Power > global_max_power) global_max_power = targets[i].Power;
			}

			auto dist_3d = [](int x1, int y1, int z1, int x2, int y2, int z2) -> int {
				double const dx = static_cast<double>(x1 - x2);
				double const dy = static_cast<double>(y1 - y2);
				double const dz = static_cast<double>(z1 - z2);
				return static_cast<int>(std::sqrt(dx * dx + dy * dy + dz * dz));
			};

			// Exact replica of Evaluate_Object + Target_Threat scoring pipeline
			auto eval_target = [&](MockTarget const & t, int & out_value) -> bool {
				double threat = 0.0;
				if (t.WarheadVsScanner > 0.0) {
					threat = (t.TargetingScanner ? -targ_eff : targ_eff) * t.WarheadVsScanner;
				}
				threat += targ_spec * t.SpecialThreat;
				if (has_enemy_house && t.IsEnemyHouse) {
					threat += enemy_bonus;
				}
				threat += my_eff * my_wh_mod[t.Armor];
				threat += t.HealthRatio * targ_str;

				int const range_cells = my_range_leptons / 256;
				int d = 0;
				if (has_firing_coord) {
					int const leptons = dist_3d(fire_x, fire_y, fire_z, t.X, t.Y, t.Z);
					d = AITarget::Threat_Distance(leptons, in_cells);
				} else {
					d = dist_3d(scan_x, scan_y, scan_z, t.X, t.Y, t.Z) / 256;
				}
				threat += std::max(0, d - range_cells) * targ_dist;

				int value = static_cast<int>(threat + 100000.0);
				if (all_to_hunt && has_enemy_house && !t.IsEnemyHouse) {
					value = 1;
				}
				if (threat_power && t.RTTI == 0) {
					if (t.Power > 0) {
						value += t.Power * 1000;
					} else {
						value = 0;
					}
				}
				if (t.AreaMod != 1.0) {
					value = static_cast<int>(t.AreaMod * value);
				}
				if (value != 0) {
					value = std::max(1, value);
					if (ranks_targets) {
						bool const can_dmg = (my_wh_mod[t.Armor] != 0.0);
						auto const tier = Stance::Target_Tier(
							t.RTTI == 1 || t.RTTI == 3 || t.ConsideredVehicle,
							t.RTTI == 2,
							t.RTTI == 0 && t.Armed,
							can_dmg);
						value += Stance::Target_Tier_Bonus(tier);
					}
					out_value = value;
					return true;
				}
				out_value = 0;
				return false;
			};

			SimOpt2::ThreatUpperBoundParams params;
			params.MaxTargetWeaponTerm = std::abs(targ_eff) * global_max_wh_abs;
			params.MaxSpecialThreatTerm = (targ_spec >= 0.0) ? (targ_spec * global_max_spec) : (targ_spec * global_min_spec);
			params.MaxEnemyHouseBonus = (has_enemy_house && enemy_bonus > 0.0) ? enemy_bonus : 0.0;
			params.MaxMyWeaponTerm = std::max({ my_eff * my_wh_mod[0], my_eff * my_wh_mod[1], my_eff * my_wh_mod[2], my_eff * my_wh_mod[3] });
			params.MaxStrengthTerm = (targ_str >= 0.0) ? (global_max_hr * targ_str) : 0.0;
			params.TargetDistanceCoeff = targ_dist;
			params.MaxMyRangeCells = my_range_leptons / 256;
			params.MaxPowerBonus = threat_power ? (global_max_power * 1000) : 0;
			params.MaxTierBonus = (ranks_targets && any_can_damage) ? Stance::Target_Tier_Bonus(Stance::TIER_UNIT_OR_DEFENSE) : 0;
			params.DistanceInCells = !has_firing_coord || in_cells;

			int const ref_x = has_firing_coord ? fire_x : scan_x;
			int const ref_y = has_firing_coord ? fire_y : scan_y;
			int const ref_z = has_firing_coord ? fire_z : scan_z;

			// 4a: Verify V_max >= actual score for EVERY target, AND brute-force sequential Hunt winner
			int brute_best_idx = -1;
			int brute_best_val = -1;
			for (int i = 0; i < n_targets; i++) {
				int val = 0;
				if (eval_target(targets[i], val)) {
					int const exact_3d = dist_3d(ref_x, ref_y, ref_z, targets[i].X, targets[i].Y, targets[i].Z);
					int const vmax = SimOpt2::Compute_Threat_Upper_Bound(params, exact_3d);
					CHECK(vmax >= val, "Upper bound violated! trial=%d target=%d val=%d vmax=%d", trial, i, val, vmax);

					if (val > brute_best_val) {
						brute_best_val = val;
						brute_best_idx = i;
					} else if (val == brute_best_val && brute_best_idx >= 0 && in_cells) {
						int const d_new = dist_3d(fire_x, fire_y, fire_z, targets[i].X, targets[i].Y, targets[i].Z);
						int const d_old = dist_3d(fire_x, fire_y, fire_z, targets[brute_best_idx].X, targets[brute_best_idx].Y, targets[brute_best_idx].Z);
						if (d_new < d_old) {
							brute_best_idx = i;
						}
					}
				}
			}

			// 4b: Bin into 16x16-cell sectors + OOB bucket, expand outward from searcher's sector with pruning,
			// and verify 100% identical winning Technos index, for the sectors of a 512 and a 1024 cell array and for
			// those of a map that fills only part of the array.
			for (int const across : { 32, 64, 11 }) {
			std::vector<std::vector<int>> sectors((size_t)across * across);
			std::vector<int> oob;
			for (int i = 0; i < n_targets; i++) {
				int const cx = targets[i].X / 256;
				int const cy = targets[i].Y / 256;
				if ((unsigned)cx < across * 16u && (unsigned)cy < across * 16u) {
					sectors[(size_t)(cy >> 4) * across + (cx >> 4)].push_back(i);
				} else {
					oob.push_back(i);
				}
			}

			bool opt_has_best = false;
			int opt_best_val = -1;
			int opt_best_dist = 0;
			int opt_best_idx = -1;

			auto eval_bucket = [&](std::vector<int> const & b) {
				for (int idx : b) {
					int val = 0;
					if (eval_target(targets[idx], val)) {
						int const cand_dist = in_cells ? dist_3d(fire_x, fire_y, fire_z, targets[idx].X, targets[idx].Y, targets[idx].Z) : 0;
						if (SimOpt2::Is_Better_Hunt_Candidate(val, cand_dist, idx, opt_has_best, opt_best_val, opt_best_dist, opt_best_idx, in_cells)) {
							opt_has_best = true;
							opt_best_val = val;
							opt_best_dist = cand_dist;
							opt_best_idx = idx;
						}
					}
				}
			};

			eval_bucket(oob);
			int const sx0 = std::clamp((ref_x / 256) >> 4, 0, across - 1);
			int const sy0 = std::clamp((ref_y / 256) >> 4, 0, across - 1);

			auto visit_sec = [&](int sx, int sy) {
				if ((unsigned)sx >= (unsigned)across || (unsigned)sy >= (unsigned)across) return;
				std::vector<int> const & b = sectors[(size_t)sy * across + sx];
				if (b.empty()) return;
				if (opt_has_best) {
					int const score_min_d = SimOpt2::Sector_Min_Lepton_Distance(ref_x, ref_y, sx, sy, 4);
					int const tie_min_d = in_cells ? SimOpt2::Sector_Min_Lepton_Distance(fire_x, fire_y, sx, sy, 4) : 0;
					int const sec_vmax = SimOpt2::Compute_Threat_Upper_Bound(params, score_min_d);
					if (SimOpt2::Can_Prune_Hunt_Sector(sec_vmax, tie_min_d, b[0], true, opt_best_val, opt_best_dist, opt_best_idx, in_cells)) {
						return;
					}
				}
				eval_bucket(b);
			};

			visit_sec(sx0, sy0);
			for (int r = 1; r < across; r++) {
				for (int sx = sx0 - r; sx <= sx0 + r; sx++) {
					visit_sec(sx, sy0 - r);
					visit_sec(sx, sy0 + r);
				}
				for (int sy = sy0 - r + 1; sy <= sy0 + r - 1; sy++) {
					visit_sec(sx0 - r, sy);
					visit_sec(sx0 + r, sy);
				}
			}

			CHECK(opt_best_idx == brute_best_idx && opt_best_val == brute_best_val,
				"Sector Hunt tie-break/pruning mismatch trial=%d: got idx=%d(val=%d) vs brute idx=%d(val=%d)",
				trial, opt_best_idx, opt_best_val, brute_best_idx, brute_best_val);
			}

			// 4c: Verify ring-pruning parity vs unpruned ring scan (including multi-cell/bibbed buildings,
			// !keep_best no-score-pruning, and Aircraft pre-pass best_idx = -1 tie-break priority).
			int const max_building_dim = 4;
			std::vector<int> rings[20];
			for (int i = 0; i < n_targets; i++) {
				// Simulate a multi-cell/bibbed building occupying a cell up to max_building_dim cells closer/farther
				int const occ_cell_x = (targets[i].X / 256) + ((i % 5 == 0) ? (max_building_dim - 1) : 0);
				int const occ_cell_y = (targets[i].Y / 256) + ((i % 7 == 0) ? (max_building_dim - 1) : 0);
				int const r = std::max(std::abs(occ_cell_x - (scan_x / 256)), std::abs(occ_cell_y - (scan_y / 256)));
				if (r >= 0 && r < 20) {
					rings[r].push_back(i);
				}
			}
			SimOpt2::ThreatUpperBoundParams ring_params = params;
			ring_params.DistanceInCells = true;
			int const ring_center_x = (scan_x / 256) * 256 + 128;
			int const ring_center_y = (scan_y / 256) * 256 + 128;
			int const center_slack = std::max(std::abs(ring_center_x - scan_x), std::abs(ring_center_y - scan_y));
			int const occ_slack = (max_building_dim + 1) * 256;

			int ref_ring_idx = -1, ref_ring_val = -1;
			for (int r = 0; r < 20; r++) {
				for (int idx : rings[r]) {
					int val = 0;
					if (!has_firing_coord && eval_target(targets[idx], val) && val > ref_ring_val) {
						ref_ring_val = val;
						ref_ring_idx = idx;
					}
				}
			}

			if (!has_firing_coord) {
				int pr_ring_idx = -1, pr_ring_val = -1;
				for (int r = 0; r < 20; r++) {
					for (int idx : rings[r]) {
						int val = 0;
						if (eval_target(targets[idx], val) && val > pr_ring_val) {
							pr_ring_val = val;
							pr_ring_idx = idx;
						}
					}
					if (pr_ring_idx >= 0 && r + 1 < 20) {
						int const min_d = std::max(0, (r + 1) * 256 - center_slack - occ_slack);
						if (pr_ring_val >= SimOpt2::Compute_Threat_Upper_Bound(ring_params, min_d)) {
							break;
						}
					}
				}
				CHECK(pr_ring_idx == ref_ring_idx && pr_ring_val == ref_ring_val,
					"Ring pruning mismatch trial=%d: got idx=%d(val=%d) vs ref idx=%d(val=%d)",
					trial, pr_ring_idx, pr_ring_val, ref_ring_idx, ref_ring_val);

				// Aircraft pre-pass tie-break priority: best_idx = -1 must beat any >= 0 TechnosIndex on equal score & distance
				if (pr_ring_idx >= 0) {
					CHECK(!SimOpt2::Is_Better_Hunt_Candidate(pr_ring_val, 512, 0, true, pr_ring_val, 512, -1, true),
						"Aircraft pre-pass (best_idx=-1) must win tie over TechnosIndex=0");
					CHECK(SimOpt2::Is_Better_Hunt_Candidate(pr_ring_val + 1, 512, 0, true, pr_ring_val, 512, -1, true),
						"Higher score must beat Aircraft pre-pass");
					CHECK(SimOpt2::Can_Prune_Hunt_Sector(pr_ring_val, 512, 0, true, pr_ring_val, 512, -1, true),
						"Aircraft pre-pass (best_idx=-1) can prune tied sector at equal or greater distance");
				}
			}
		}
	}

	/*-------------------------------------------------------------------------
	 * Test 5: AirborneTechnos OrderedSubList Deterministic Order Preservation
	 *-----------------------------------------------------------------------*/
	void Test_Airborne_Ordered_Sublist(void)
	{
		struct MockLayerObj
		{
			int ID;
			bool IsTechno;
		};

		std::vector<MockLayerObj> pool(120);
		for (int i = 0; i < 120; i++) {
			pool[i].ID = i;
			pool[i].IsTechno = (i % 7 == 0); // Sparse technos amidst many anims/bullets
		}

		std::vector<MockLayerObj *> layer;
		SimOpt2::OrderedSubList<MockLayerObj *> airborne_technos;
		airborne_technos.Clear_Valid();

		auto verify_order = [&](int step) {
			airborne_technos.Ensure(
				[&]() { return static_cast<int>(layer.size()); },
				[&](int idx) { return layer[static_cast<size_t>(idx)]; },
				[](MockLayerObj * o) { return o != nullptr && o->IsTechno; });

			std::vector<MockLayerObj *> expected;
			for (MockLayerObj * o : layer) {
				if (o != nullptr && o->IsTechno) {
					expected.push_back(o);
				}
			}
			CHECK(airborne_technos.Data() == expected, "OrderedSubList mismatch at step=%d", step);
		};

		Rng rng(0xA19B094Eull);
		for (int step = 0; step < 500; step++) {
			int const op = rng.Range(0, 9);
			if (op <= 4) {
				// Submit object to LAYER_TOP
				MockLayerObj * obj = &pool[static_cast<size_t>(rng.Range(0, 119))];
				layer.push_back(obj);
				if (obj->IsTechno) {
					airborne_technos.Append_If_Valid(obj);
				}
			} else if (op <= 7 && !layer.empty()) {
				// Remove first matching instance (DynamicVectorClass::Delete semantics)
				MockLayerObj * obj = layer[static_cast<size_t>(rng.Range(0, static_cast<int>(layer.size()) - 1))];
				auto it = std::find(layer.begin(), layer.end(), obj);
				if (it != layer.end()) {
					layer.erase(it);
				}
				airborne_technos.Remove_First_If_Valid(obj);
			} else if (op == 8) {
				// Simulate save/load invalidation + lazy rebuild
				airborne_technos.Invalidate();
			} else if (!layer.empty()) {
				// Fallback remove-all
				MockLayerObj * obj = layer[static_cast<size_t>(rng.Range(0, static_cast<int>(layer.size()) - 1))];
				layer.erase(std::remove(layer.begin(), layer.end(), obj), layer.end());
				airborne_technos.Remove_All_If_Valid(obj);
			}
			verify_order(step);
		}
	}
}

int main(void)
{
	Test_Wall_Chunks_And_Vision_Stamp_Grid();
	Test_Hypot_Table_Zero_Ulp();
	Test_Walk_Memo_Cache();
	Test_Greatest_Threat_Bounds_And_Sector_Tiebreak();
	Test_Airborne_Ordered_Sublist();

	if (Failures != 0) {
		std::printf("SimOpt2Test FAILED with %d failure(s).\n", Failures);
		return 1;
	}
	std::printf("SimOpt2Test PASSED all Phase 2 bit-exactness checks.\n");
	return 0;
}
