/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rmgsymmetry.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <queue>
#include <string_view>
#include <vector>

/*
 * Blue-Zone Tiberium quarantine rules for THEATER_TOKYO (pure logic; tests/quarantine).
 *
 * Unlike Yellow-Zone theatres where contamination is ambient across the map, a GDI Blue Zone
 * confines Tiberium effects strictly to active proximity rings:
 *   - Neutral commercial/residential structures black out within BLACKOUT_REACH cells while
 *     GDI, civil-defense, quarantine, and tech structures stay powered.
 *   - Terrain tiles with ~1/~2 stages switch strictly by live Tiberium distance, never noise.
 *   - Contained urban and Vinifera (Blue) fields receive engineered ferro-concrete containment
 *     pads (TileSet0215, TKQPD01..24) with wide vehicle-passable harvester entry throats and
 *     buildable decon shoulders for OLL Blue Tiberium Silos and GDI scrubbers.
 */
namespace Quarantine
{
	constexpr int BLACKOUT_REACH = 5;			// Cells from mapped Tiberium within which neutral civilian buildings cut power.
	constexpr int FALLOUT_REACH = 5;			// Cells from mapped Tiberium within which Blue-Zone buildings accrue ash/mineral patina.
	constexpr int CROWD_EXCLUSION_REACH = 3;	// Cells around Tiberium that SimCrowd pedestrians avoid walking or sheltering in.
	constexpr int CORDON_RING_MIN = 2;			// Inner and outer cell rings for WARD_QUARANTINE / WARD_BREACH urban placement.
	constexpr int CORDON_RING_MAX = 7;
	constexpr int THROAT_MIN_WIDTH = 4;			// Minimum open harvester throat span along a containment pad perimeter.

	// Proximity distance thresholds (cells) for Blue-Zone terrain ~1/~2 stages.
	constexpr float PROX_CHANGED = 3.0f;
	constexpr float PROX_TOUCHED = 6.5f;
	constexpr float PROX_JITTER  = 0.5f;
	constexpr int   PROX_REACH   = 8;			// Integer search radius covering PROX_TOUCHED + PROX_JITTER.

	// Tighter tree blight belt in hundredths of a cell for Blue-Zone parks & hill rims.
	constexpr int TREE_CHANGED = 220;
	constexpr int TREE_TOUCHED = 480;
	constexpr int TREE_LAST    = 580;

	// TileSet0215 (TKQPD01..24) piece indices (0-based offsets from FURTHER_QUARANTINE_PAD FirstTile).
	constexpr uint8_t PAD_NONE         = 255;
	constexpr uint8_t PAD_INTERIOR     = 0;		// TKQPD01: brushed ferro-concrete containment floor (Green municipal pad)
	constexpr uint8_t PAD_EDGE_N       = 1;		// TKQPD02: outer hazard chevron curb on North (-Y)
	constexpr uint8_t PAD_EDGE_E       = 2;		// TKQPD03: outer hazard chevron curb on East (+X)
	constexpr uint8_t PAD_EDGE_S       = 3;		// TKQPD04: outer hazard chevron curb on South (+Y)
	constexpr uint8_t PAD_EDGE_W       = 4;		// TKQPD05: outer hazard chevron curb on West (-X)
	constexpr uint8_t PAD_CORNER_NE    = 5;		// TKQPD06: outer corner bollard curb NE
	constexpr uint8_t PAD_CORNER_SE    = 6;		// TKQPD07: outer corner bollard curb SE
	constexpr uint8_t PAD_CORNER_SW    = 7;		// TKQPD08: outer corner bollard curb SW
	constexpr uint8_t PAD_CORNER_NW    = 8;		// TKQPD09: outer corner bollard curb NW
	constexpr uint8_t PAD_INNER_NE     = 9;		// TKQPD10: inner concave corner curb NE
	constexpr uint8_t PAD_INNER_SE     = 10;	// TKQPD11: inner concave corner curb SE
	constexpr uint8_t PAD_INNER_SW     = 11;	// TKQPD12: inner concave corner curb SW
	constexpr uint8_t PAD_INNER_NW     = 12;	// TKQPD13: inner concave corner curb NW
	constexpr uint8_t PAD_THROAT_N     = 13;	// TKQPD14: flush harvester entry ramp & decon grate (North)
	constexpr uint8_t PAD_THROAT_E     = 14;	// TKQPD15: flush harvester entry ramp & decon grate (East)
	constexpr uint8_t PAD_THROAT_S     = 15;	// TKQPD16: flush harvester entry ramp & decon grate (South)
	constexpr uint8_t PAD_THROAT_W     = 16;	// TKQPD17: flush harvester entry ramp & decon grate (West)
	constexpr uint8_t PAD_BLUE_0       = 17;	// TKQPD18..21: OLL Blue Tiberium (Vinifera) heavy ribbed blast-basin slabs
	constexpr uint8_t PAD_BLUE_COUNT   = 4;
	constexpr uint8_t PAD_SHOULDER_0   = 21;	// TKQPD22..24: buildable decon apron shoulder slabs
	constexpr uint8_t PAD_SHOULDER_CNT = 3;
	constexpr int     PAD_TILE_COUNT   = 24;

	enum class FieldKind : uint8_t
	{
		None = 0,
		OLL_Blue_Pad = 1,		// Vinifera Blue Tiberium: engineered OLL blast basin + decon shoulder
		Municipal_Pad = 2,		// Urban Green Tiberium: ferro-concrete GDI containment pad
		Breach_Cordon = 3		// Park/riverbank Green Tiberium: natural soil + breach cordon on rim
	};

	namespace Detail
	{
		inline bool Starts_With_NoCase(std::string_view text, std::string_view prefix)
		{
			if (text.size() < prefix.size()) return(false);
			for (size_t i = 0; i < prefix.size(); ++i) {
				if (std::toupper(static_cast<unsigned char>(text[i])) != std::toupper(static_cast<unsigned char>(prefix[i]))) {
					return(false);
				}
			}
			return(true);
		}
	}

	/// Returns the Tiberium-spawning TerrainType INI name for a field species so both
	/// Riparius (green, TIBTRE01..03) and Vinifera (blue, BIGBLUE3) regenerate sustainably.
	inline char const * Spawner_Name_For_Species(bool is_primary_riparius, int variant_0_2)
	{
		if (!is_primary_riparius) {
			return("BIGBLUE3");
		}
		static char const * const RIPARIUS_TREES[3] = { "TIBTRE01", "TIBTRE02", "TIBTRE03" };
		int const idx = (variant_0_2 >= 0) ? (variant_0_2 % 3) : 0;
		return(RIPARIUS_TREES[idx]);
	}

	/// True if this structure stays powered even inside a Blue-Zone Tiberium quarantine ring.
	/// Player-owned structures, tech buildings, GDI/OLL facilities, emergency services, and
	/// dedicated quarantine structures (whose only lights are hazard beacons) remain lit.
	inline bool Is_Exempt_Structure(char const * ini_name, bool is_tech_building, bool is_neutral_house)
	{
		if (!is_neutral_house || is_tech_building) {
			return(true);
		}
		if (ini_name == nullptr || ini_name[0] == '\0') {
			return(false);
		}
		std::string_view const name(ini_name);
		static constexpr std::string_view EXEMPT_PREFIXES[] = {
			"TKQ",		// Dedicated Blue-Zone quarantine & containment structures (hazard beacons stay live)
			"TKGDIC",	// GDI Blue-Zone Security Checkpoint
			"TKSCRB",	// GDI Sonic Air-Scrubber Tower
			"TKMIC4",	// GDI Blue-Zone Sensor Pylon
			"TKDUGR",	// GDI Subterranean Civil-Shelter Hatch
			"TKKOBN",	// Neighborhood Koban Police Box
			"TKFIRE",	// Tokyo Fire Station
			"TKHOSP",	// Tokyo Metro Hospital
			"TKWARD",	// Ward Municipal Office Hall
			"TKGRID",	// Clean Power Grid Substation
			"TKARMR",	// GDI Civil-Defense Field Depot
			"TKSLUC",	// Canal Floodgate Sluice House
			"CAOSLO",	// OLL Blue Tiberium Silo
			"GAOLL",	// OLL War Factory / facilities
			"GA",		// Any GDI military structure placed neutrally
			"NA"		// Any Nod military structure placed neutrally
		};
		for (std::string_view const pfx : EXEMPT_PREFIXES) {
			if (Detail::Starts_With_NoCase(name, pfx)) {
				return(true);
			}
		}
		return(false);
	}

	/// True if this structure is an actively maintained GDI/OLL/civic containment facility that scrubs
	/// heavy fallout off its upper facade (still accrues subtle base ash/leach patina near Tiberium).
	/// Evacuated civilian towers, shrouded TKQ residential/shop blocks, and TKQBR* breach blocks take full patina.
	inline bool Is_Actively_Scrubbed(char const * ini_name, bool is_tech_building, bool is_neutral_house)
	{
		if (!Is_Exempt_Structure(ini_name, is_tech_building, is_neutral_house)) {
			return(false);
		}
		if (ini_name != nullptr && Detail::Starts_With_NoCase(ini_name, "TKQ")) {
			// Only active GDI/OLL hardware (decon, monitor, sonic pylon, blast barrier) is actively scrubbed;
			// shrouded/breached civilian TKQ structures carry full fallout patina.
			return(Detail::Starts_With_NoCase(ini_name, "TKQDCN")
				|| Detail::Starts_With_NoCase(ini_name, "TKQMON")
				|| Detail::Starts_With_NoCase(ini_name, "TKQPYL")
				|| Detail::Starts_With_NoCase(ini_name, "TKQBAR"));
		}
		return(true);
	}

	/// Render-only Blue-Zone Tiberium fallout patina strength (0..1) by minimum Chebyshev cell distance
	/// from live Tiberium. Strictly 0 outside FALLOUT_REACH so clean city blocks stay pristine.
	inline float Fallout_Factor(int min_dist_cells, bool scrubbed_facility)
	{
		if (min_dist_cells < 0 || min_dist_cells > FALLOUT_REACH) {
			return(0.0f);
		}
		static constexpr float CURVE[FALLOUT_REACH + 1] = {
			1.00f,	// 0: footprint overlaps Tiberium
			1.00f,	// 1: directly bordering crystals
			0.84f,	// 2: inner quarantine block
			0.64f,	// 3: mid quarantine belt
			0.42f,	// 4: outer quarantine belt
			0.22f	// 5: cordon fringe
		};
		return(CURVE[min_dist_cells] * (scrubbed_facility ? 0.58f : 1.00f));
	}

	/// Proximity stage (0 healthy, 1 touched, 2 changed) for Blue-Zone terrain tiles.
	inline int Proximity_Stage(float cells, uint32_t hash)
	{
		float const d = cells + (float(hash & 0xFFFFu) * (2.0f / 65535.0f) - 1.0f) * PROX_JITTER;
		return((d < PROX_CHANGED) ? 2 : ((d < PROX_TOUCHED) ? 1 : 0));
	}

	/// True when Sheet_Pick_Of should choose tile stage strictly from live Tiberium proximity
	/// instead of ambient slow map noise.
	inline bool Should_Use_Proximity_Stage(bool is_blue_zone, bool is_farm, bool tile_has_stages)
	{
		return(is_farm || (is_blue_zone && tile_has_stages));
	}

	/// Blue-Zone tree blight stage by distance to nearest Tiberium (in hundredths of a cell).
	template<class Roll>
	int BlueZone_Tree_Stage(int distance, int noise, Roll && roll)
	{
		int const jitter = (int)roll(-35, 35);
		int const chance = (int)roll(0, 99);
		int const edge = distance + noise * 9 / 10 + jitter;
		if (edge < TREE_CHANGED && chance < 78) return(2);
		if (edge < TREE_TOUCHED && chance < 84) return(1);
		return((edge < TREE_LAST && chance < 20) ? 1 : 0);
	}

	struct PadPlanInput
	{
		int Width = 0;
		int Height = 0;
		RMGSymmetry::Mode Symmetry = RMGSymmetry::Mode::None;
		int CenterSum = 0;
		std::vector<uint8_t> ValidMask;		// 1 = playable cell
		std::vector<uint8_t> WaterMask;		// 1 = water
		std::vector<uint8_t> HillMask;		// 1 = cliff/ramp/slope
		std::vector<uint8_t> ParkMask;		// 1 = buildable autumn park pocket
		std::vector<uint8_t> RiverbankMask;	// 1 = kasenjiki riverbank
		std::vector<uint8_t> TiberiumMask;	// 0 = none, 1 = green Riparius, 2 = blue Vinifera
		std::vector<uint8_t> RailReserveMask;	// Optional 1 = planned rail right-of-way (excluded from pads, curbs, and decon shoulders)
	};

	struct PadPlanOutput
	{
		std::vector<uint8_t> PadTile;			// PAD_NONE (255) or 0..23 (TKQPD01..24)
		std::vector<uint8_t> QuarantineZone;	// 0 = clean, 1 = cordon ring (pad), 2 = breach ring (park/riverbank), 3 = decon shoulder
		int BluePadFields = 0;
		int MunicipalPadFields = 0;
		int BreachFields = 0;
		int PadCells = 0;
		int ThroatCells = 0;
		int ShoulderCells = 0;
	};

	/// Plans Blue-Zone engineered containment pads, wide harvester entry throats, decon shoulders,
	/// and urban quarantine/breach cordon rings around every Tiberium field.
	inline PadPlanOutput Plan_Quarantine_Pads(PadPlanInput const & in)
	{
		PadPlanOutput out;
		int const W = in.Width;
		int const H = in.Height;
		if (W <= 0 || H <= 0) return(out);
		size_t const N = size_t(W) * size_t(H);
		out.PadTile.assign(N, PAD_NONE);
		out.QuarantineZone.assign(N, 0);
		if (in.TiberiumMask.size() != N) return(out);

		auto in_grid = [&](int x, int y) { return(x >= 0 && y >= 0 && x < W && y < H); };
		auto idx = [&](int x, int y) { return(size_t(y) * size_t(W) + size_t(x)); };
		auto is_flat_k = [&](size_t k) {
			if (in.ValidMask.size() == N && !in.ValidMask[k]) return(false);
			if (in.WaterMask.size() == N && in.WaterMask[k]) return(false);
			if (in.HillMask.size() == N && in.HillMask[k]) return(false);
			if (in.RailReserveMask.size() == N && in.RailReserveMask[k]) return(false);
			return(true);
		};
		auto is_flat = [&](int x, int y) {
			if (!in_grid(x, y)) return(false);
			return(is_flat_k(idx(x, y)));
		};
		auto is_park_or_river = [&](int x, int y) {
			size_t const k = idx(x, y);
			bool const pk = (in.ParkMask.size() == N && in.ParkMask[k] != 0);
			bool const rv = (in.RiverbankMask.size() == N && in.RiverbankMask[k] != 0);
			return(pk || rv);
		};

		// 1. Group contiguous Tiberium cells (Chebyshev radius 2) into fields.
		std::vector<int> field_of(N, -1);
		struct FieldInfo {
			std::vector<RMGSymmetry::Point> Cells;
			int BlueCount = 0;
			int NaturalCount = 0;
			FieldKind Kind = FieldKind::None;
		};
		std::vector<FieldInfo> fields;

		for (int y = 0; y < H; ++y) {
			for (int x = 0; x < W; ++x) {
				size_t const k = idx(x, y);
				if (in.TiberiumMask[k] == 0 || field_of[k] >= 0) continue;
				int const fid = int(fields.size());
				fields.emplace_back();
				FieldInfo & fi = fields.back();
				std::queue<RMGSymmetry::Point> q;
				field_of[k] = fid;
				q.push(RMGSymmetry::Point{ x, y });
				while (!q.empty()) {
					RMGSymmetry::Point const cur = q.front(); q.pop();
					size_t const ck = idx(cur.X, cur.Y);
					fi.Cells.push_back(cur);
					if (in.TiberiumMask[ck] == 2) ++fi.BlueCount;
					if (is_park_or_river(cur.X, cur.Y)) ++fi.NaturalCount;
					for (int dy = -2; dy <= 2; ++dy) {
						for (int dx = -2; dx <= 2; ++dx) {
							int const nx = cur.X + dx, ny = cur.Y + dy;
							if (!in_grid(nx, ny)) continue;
							size_t const nk = idx(nx, ny);
							if (in.TiberiumMask[nk] != 0 && field_of[nk] < 0) {
								field_of[nk] = fid;
								q.push(RMGSymmetry::Point{ nx, ny });
							}
						}
					}
				}
				if (fi.BlueCount > 0) {
					fi.Kind = FieldKind::OLL_Blue_Pad;
					++out.BluePadFields;
				} else if (fi.NaturalCount * 2 >= int(fi.Cells.size())) {
					fi.Kind = FieldKind::Breach_Cordon;
					++out.BreachFields;
				} else {
					fi.Kind = FieldKind::Municipal_Pad;
					++out.MunicipalPadFields;
				}
			}
		}

		// Precompute clearance masks:
		//   curb_ok     : flat playable cell >= 1 cell clear of water/shores/cliffs/ramps/bridges.
		//   interior_ok : cell whose entire 3x3 neighborhood is curb_ok (>= 2 cells clear of water/hills,
		//                 guaranteeing room for an unbroken 1-cell perimeter curb ring).
		std::vector<uint8_t> curb_ok(N, 0);
		for (int y = 0; y < H; ++y) {
			for (int x = 0; x < W; ++x) {
				size_t const k = idx(x, y);
				if (!is_flat_k(k)) continue;
				bool clear = true;
				for (int dy = -1; dy <= 1 && clear; ++dy) {
					for (int dx = -1; dx <= 1; ++dx) {
						int const nx = x + dx, ny = y + dy;
						if (!in_grid(nx, ny)) continue;
						size_t const nk = idx(nx, ny);
						if ((in.WaterMask.size() == N && in.WaterMask[nk] != 0)
							|| (in.HillMask.size() == N && in.HillMask[nk] != 0)) {
							clear = false;
							break;
						}
					}
				}
				if (clear) curb_ok[k] = 1;
			}
		}
		std::vector<uint8_t> interior_ok(N, 0);
		for (int y = 1; y + 1 < H; ++y) {
			for (int x = 1; x + 1 < W; ++x) {
				bool all_curb = true;
				for (int dy = -1; dy <= 1 && all_curb; ++dy) {
					for (int dx = -1; dx <= 1; ++dx) {
						if (!curb_ok[idx(x + dx, y + dy)]) {
							all_curb = false;
							break;
						}
					}
				}
				if (all_curb) interior_ok[idx(x, y)] = 1;
			}
		}

		// 2. Build engineered axis-aligned rectangular pad basins (0=none, 1=municipal, 2=OLL blue)
		//    and QuarantineZone cordon/breach rings around every field.
		std::vector<uint8_t> interior(N, 0);

		auto rect_all_interior_ok = [&](int x0, int x1, int y0, int y1) -> bool {
			if (x0 < 0 || y0 < 0 || x1 >= W || y1 >= H || x0 > x1 || y0 > y1) return(false);
			for (int yy = y0; yy <= y1; ++yy) {
				for (int xx = x0; xx <= x1; ++xx) {
					if (!interior_ok[idx(xx, yy)]) return(false);
				}
			}
			return(true);
		};
		auto fill_rect_interior = [&](int x0, int x1, int y0, int y1, uint8_t val) {
			for (int yy = y0; yy <= y1; ++yy) {
				for (int xx = x0; xx <= x1; ++xx) {
					size_t const nk = idx(xx, yy);
					if (interior_ok[nk] && interior[nk] < val) {
						interior[nk] = val;
					}
				}
			}
		};

		auto stamp_basin_rects = [&](auto & self, std::vector<RMGSymmetry::Point> const & pts, uint8_t val, int depth) -> void {
			if (pts.empty()) return;
			int x0 = pts[0].X, x1 = pts[0].X;
			int y0 = pts[0].Y, y1 = pts[0].Y;
			for (RMGSymmetry::Point const & p : pts) {
				x0 = std::min(x0, p.X); x1 = std::max(x1, p.X);
				y0 = std::min(y0, p.Y); y1 = std::max(y1, p.Y);
			}
			// Expand each side by 1 cell for clean basin margin where the whole side is interior_ok.
			int ex0 = x0, ex1 = x1, ey0 = y0, ey1 = y1;
			if (rect_all_interior_ok(ex0 - 1, ex0 - 1, ey0, ey1)) --ex0;
			if (rect_all_interior_ok(ex1 + 1, ex1 + 1, ey0, ey1)) ++ex1;
			if (rect_all_interior_ok(ex0, ex1, ey0 - 1, ey0 - 1)) --ey0;
			if (rect_all_interior_ok(ex0, ex1, ey1 + 1, ey1 + 1)) ++ey1;

			int const rw = ex1 - ex0 + 1;
			int const rh = ey1 - ey0 + 1;
			bool const all_ok = rect_all_interior_ok(ex0, ex1, ey0, ey1);
			bool const compact = (rw * rh <= int(pts.size()) * 3 + 20);
			if (all_ok && compact && rw >= 3 && rh >= 3) {
				fill_rect_interior(ex0, ex1, ey0, ey1, val);
				return;
			}
			if (pts.size() >= 4u && depth < 4 && (x1 > x0 || y1 > y0)) {
				std::vector<RMGSymmetry::Point> a, b;
				if ((x1 - x0) >= (y1 - y0)) {
					int const mid = (x0 + x1) / 2;
					for (RMGSymmetry::Point const & p : pts) {
						if (p.X <= mid) a.push_back(p);
						else b.push_back(p);
					}
				} else {
					int const mid = (y0 + y1) / 2;
					for (RMGSymmetry::Point const & p : pts) {
						if (p.Y <= mid) a.push_back(p);
						else b.push_back(p);
					}
				}
				if (!a.empty() && !b.empty()) {
					self(self, a, val, depth + 1);
					self(self, b, val, depth + 1);
					return;
				}
			}
			// Fallback for small pockets beside irregular obstacles: stamp clean 3x3 blocks (zero 1-cell teeth).
			for (RMGSymmetry::Point const & p : pts) {
				if (rect_all_interior_ok(p.X - 1, p.X + 1, p.Y - 1, p.Y + 1)) {
					fill_rect_interior(p.X - 1, p.X + 1, p.Y - 1, p.Y + 1, val);
				}
			}
		};

		for (FieldInfo const & fi : fields) {
			bool const is_pad = (fi.Kind == FieldKind::OLL_Blue_Pad || fi.Kind == FieldKind::Municipal_Pad);
			bool const is_blue = (fi.Kind == FieldKind::OLL_Blue_Pad);
			if (is_pad) {
				std::vector<RMGSymmetry::Point> ok_pts;
				ok_pts.reserve(fi.Cells.size());
				for (RMGSymmetry::Point const & c : fi.Cells) {
					if (interior_ok[idx(c.X, c.Y)]) {
						ok_pts.push_back(c);
					}
				}
				stamp_basin_rects(stamp_basin_rects, ok_pts, uint8_t(is_blue ? 2 : 1), 0);
			}

			// Mark urban cordon / breach ring (CORDON_RING_MIN..CORDON_RING_MAX around every field),
			// keeping >= 1 cell clear of water/shores/cliffs/bridges via curb_ok.
			uint8_t const ring_tag = (fi.Kind == FieldKind::Breach_Cordon) ? 2 : 1;
			for (RMGSymmetry::Point const & c : fi.Cells) {
				for (int dy = -CORDON_RING_MAX; dy <= CORDON_RING_MAX; ++dy) {
					for (int dx = -CORDON_RING_MAX; dx <= CORDON_RING_MAX; ++dx) {
						int const dist = std::max(std::abs(dx), std::abs(dy));
						if (dist < CORDON_RING_MIN || dist > CORDON_RING_MAX) continue;
						int const nx = c.X + dx, ny = c.Y + dy;
						if (!in_grid(nx, ny)) continue;
						size_t const nk = idx(nx, ny);
						if (!curb_ok[nk] || in.TiberiumMask[nk] != 0) continue;
						if (out.QuarantineZone[nk] == 0 || (out.QuarantineZone[nk] == 1 && ring_tag == 2)) {
							out.QuarantineZone[nk] = ring_tag;
						}
					}
				}
			}
		}

		auto apply_symmetry = [&]() {
			int const copies = RMGSymmetry::Copy_Count(in.Symmetry);
			if (copies <= 1 || in.CenterSum <= 0) return;
			std::vector<uint8_t> sym_int = interior;
			std::vector<uint8_t> sym_qz = out.QuarantineZone;
			for (int y = 0; y < H; ++y) {
				for (int x = 0; x < W; ++x) {
					size_t const k = idx(x, y);
					uint8_t const v = interior[k];
					uint8_t const q = out.QuarantineZone[k];
					if (v == 0 && q == 0) continue;
					for (int c = 1; c < copies; ++c) {
						RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{ x, y }, in.CenterSum, in.Symmetry, c);
						if (!in_grid(tp.X, tp.Y)) continue;
						size_t const tk = idx(tp.X, tp.Y);
						if (v != 0 && interior_ok[tk]) sym_int[tk] = std::max(sym_int[tk], v);
						if (q != 0 && curb_ok[tk] && in.TiberiumMask[tk] == 0) sym_qz[tk] = std::max(sym_qz[tk], q);
					}
				}
			}
			interior.swap(sym_int);
			out.QuarantineZone.swap(sym_qz);
		};
		apply_symmetry();

		// Fuse 1-cell orthogonal gaps between adjacent rectangular wings so curbs never pinch 1 cell wide.
		for (int pass = 0; pass < 2; ++pass) {
			std::vector<uint8_t> closed = interior;
			for (int y = 1; y + 1 < H; ++y) {
				for (int x = 1; x + 1 < W; ++x) {
					size_t const k = idx(x, y);
					if (interior[k] != 0 || !interior_ok[k]) continue;
					uint8_t const l = interior[idx(x - 1, y)], r = interior[idx(x + 1, y)];
					uint8_t const u = interior[idx(x, y - 1)], d = interior[idx(x, y + 1)];
					if ((l != 0 && r != 0) || (u != 0 && d != 0) || ((l != 0) + (r != 0) + (u != 0) + (d != 0) >= 3)) {
						closed[k] = std::max({ l, r, u, d });
					}
				}
			}
			interior.swap(closed);
		}
		apply_symmetry();

		// 3. Stamp interior slabs and 1-cell perimeter curb ring with wide harvester entry throats.
		auto has_int = [&](int x, int y) { return(in_grid(x, y) && interior[idx(x, y)] != 0); };

		for (int y = 0; y < H; ++y) {
			for (int x = 0; x < W; ++x) {
				size_t const k = idx(x, y);
				if (interior[k] != 0) {
					if (interior[k] == 2) {
						unsigned const variant = (unsigned(x) * 3u + unsigned(y) * 5u) % unsigned(PAD_BLUE_COUNT);
						out.PadTile[k] = uint8_t(PAD_BLUE_0 + variant);
					} else {
						out.PadTile[k] = PAD_INTERIOR;
					}
					++out.PadCells;
					continue;
				}
				if (!is_flat_k(k)) continue;
				bool const n = has_int(x, y - 1);
				bool const e = has_int(x + 1, y);
				bool const s = has_int(x, y + 1);
				bool const w = has_int(x - 1, y);
				int const card = int(n) + int(e) + int(s) + int(w);
				if (card == 0) {
					// Check diagonal outer corners of the pad perimeter.
					bool const ne = has_int(x + 1, y - 1);
					bool const se = has_int(x + 1, y + 1);
					bool const sw = has_int(x - 1, y + 1);
					bool const nw = has_int(x - 1, y - 1);
					if (sw && !ne) { out.PadTile[k] = PAD_CORNER_NE; ++out.PadCells; }
					else if (nw && !se) { out.PadTile[k] = PAD_CORNER_SE; ++out.PadCells; }
					else if (ne && !sw) { out.PadTile[k] = PAD_CORNER_SW; ++out.PadCells; }
					else if (se && !nw) { out.PadTile[k] = PAD_CORNER_NW; ++out.PadCells; }
					continue;
				}
				if (card == 1) {
					// Straight perimeter edge facing away from interior.
					if (s) out.PadTile[k] = PAD_EDGE_N;
					else if (w) out.PadTile[k] = PAD_EDGE_E;
					else if (n) out.PadTile[k] = PAD_EDGE_S;
					else out.PadTile[k] = PAD_EDGE_W;
					++out.PadCells;
				} else if (card == 2) {
					// Concave inner corner where two edges meet.
					if (s && w) out.PadTile[k] = PAD_INNER_NE;
					else if (n && w) out.PadTile[k] = PAD_INNER_SE;
					else if (n && e) out.PadTile[k] = PAD_INNER_SW;
					else if (s && e) out.PadTile[k] = PAD_INNER_NW;
					else out.PadTile[k] = PAD_INTERIOR;
					++out.PadCells;
				} else {
					out.PadTile[k] = PAD_INTERIOR;
					++out.PadCells;
				}
			}
		}

		// 4. Carve wide (>= THROAT_MIN_WIDTH) flush Harvester Entry Throats along straight pad rims
		//    and reserve clean buildable decon shoulders next to Blue pads for CAOSLO / TKSCRB.
		auto carve_run = [&](int x0, int y0, int dx, int dy, uint8_t edge_tile, uint8_t throat_tile, int len) {
			if (len < 2) return;
			int take = std::min(len, std::max(THROAT_MIN_WIDTH, len / 2));
			if (((len - take) & 1) != 0 && take < len) ++take;
			int const start = (len - take) / 2;
			for (int i = 0; i < take; ++i) {
				int const cx = x0 + dx * (start + i);
				int const cy = y0 + dy * (start + i);
				if (in_grid(cx, cy) && out.PadTile[idx(cx, cy)] == edge_tile) {
					out.PadTile[idx(cx, cy)] = throat_tile;
					++out.ThroatCells;
				}
			}
		};

		// Horizontal runs (North & South perimeter edges)
		for (int y = 0; y < H; ++y) {
			int x = 0;
			while (x < W) {
				uint8_t const t = out.PadTile[idx(x, y)];
				if (t != PAD_EDGE_N && t != PAD_EDGE_S) { ++x; continue; }
				int run = 0;
				while (x + run < W && out.PadTile[idx(x + run, y)] == t) ++run;
				carve_run(x, y, 1, 0, t, (t == PAD_EDGE_N) ? PAD_THROAT_N : PAD_THROAT_S, run);
				x += run;
			}
		}
		// Vertical runs (East & West perimeter edges)
		for (int x = 0; x < W; ++x) {
			int y = 0;
			while (y < H) {
				uint8_t const t = out.PadTile[idx(x, y)];
				if (t != PAD_EDGE_E && t != PAD_EDGE_W) { ++y; continue; }
				int run = 0;
				while (y + run < H && out.PadTile[idx(x, y + run)] == t) ++run;
				carve_run(x, y, 0, 1, t, (t == PAD_EDGE_E) ? PAD_THROAT_E : PAD_THROAT_W, run);
				y += run;
			}
		}

		// Reserve 2-cell decon shoulders immediately outside Blue Tiberium pads so Generate_Tech_Structures
		// always has buildable room for CAOSLO OLL Blue Tiberium Silos beside Vinifera fields.
		std::vector<uint8_t> blue_reach(N, 0);
		for (int y = 0; y < H; ++y) {
			for (int x = 0; x < W; ++x) {
				if (interior[idx(x, y)] != 2) continue;
				int const y0 = std::max(0, y - 2);
				int const y1 = std::min(H - 1, y + 2);
				int const x0 = std::max(0, x - 2);
				int const x1 = std::min(W - 1, x + 2);
				for (int ny = y0; ny <= y1; ++ny) {
					for (int nx = x0; nx <= x1; ++nx) {
						blue_reach[idx(nx, ny)] = 1;
					}
				}
			}
		}
		for (int y = 0; y < H; ++y) {
			for (int x = 0; x < W; ++x) {
				size_t const k = idx(x, y);
				if (!blue_reach[k] || out.PadTile[k] != PAD_NONE || !curb_ok[k] || in.TiberiumMask[k] != 0
					|| (in.RailReserveMask.size() == N && in.RailReserveMask[k] != 0)) continue;
				unsigned const variant = (unsigned(x) * 7u + unsigned(y) * 11u) % unsigned(PAD_SHOULDER_CNT);
				out.PadTile[k] = uint8_t(PAD_SHOULDER_0 + variant);
				out.QuarantineZone[k] = 3;
				++out.ShoulderCells;
			}
		}

		return(out);
	}
}
