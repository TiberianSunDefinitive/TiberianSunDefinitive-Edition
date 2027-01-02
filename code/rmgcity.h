/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "quarantine.h"
#include "rmgsize.h"
#include "rmgsymmetry.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <queue>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/*
 * Inverted urban Random Map Generator for THEATER_TOKYO / BIOME_TOKYO.
 *
 * Unlike PNW's small rural towns (rmgtown.h, capped at 150 lines / 8-16 houses), Tokyo maps are
 * city-dominant: flat playable land is partitioned into arterial avenues and dense city blocks
 * filled with multi-tier urban structures, while scarce buildable pockets live in guaranteed
 * Autumn Parks around every start cell, grassy kasenjiki riverbanks along water, and 1-2
 * contested mid-map parks.
 *
 * Pure integer/deterministic C++ header with zero game globals so unit tests verify symmetry,
 * park buildability, avenue BFS connectivity, anti-repetition, and density directly.
 */
namespace RMGCity
{
	// Ward bitmask tags for [City] catalog entries and urban block zoning.
	constexpr unsigned WARD_CORE   = 1u << 0;	// High-rise neon commercial downtown
	constexpr unsigned WARD_MID    = 1u << 1;	// Shitamachi, residential, retail infill
	constexpr unsigned WARD_CIVIC  = 1u << 2;	// Transit, schools, ward hall, GDI checkpoints
	constexpr unsigned WARD_PARK   = 1u << 3;	// Shrines, pagodas, park pavilions (rims)
	constexpr unsigned WARD_RIVER  = 1u << 4;	// Kasenjiki floodgates & riverbank dugouts
	constexpr unsigned WARD_MICRO  = 1u << 5;	// 1x1 tight urban fillers
	constexpr unsigned WARD_TECH       = 1u << 6;	// Capturable tech / landmark structures
	constexpr unsigned WARD_CORNER     = 1u << 7;	// Corner-preferred block anchors (dept stores, konbini)
	constexpr unsigned WARD_QUARANTINE = 1u << 8;	// Hazmat-shrouded & GDI containment perimeter structures
	constexpr unsigned WARD_BREACH     = 1u << 9;	// Tiberium-breached structures on park/riverbank cordon rims

	constexpr int ALIKE_ROOM_DEFAULT = 5;
	constexpr int MIN_START_PARK_CELLS = 110;
	constexpr int RAIL_FRONT_HEIGHT_CAP = 4;
	constexpr int RAIL_FRONT_CAP_DEPTH = 3;
	constexpr int RAIL_LOT_START_CLEAR = 18;

	// Giant-map scaling helpers (pure integer math matching RMGSize::REFERENCE_CELLS = 175 * 175 = 30625).
	// Gives Classic maps full metropolitan density across every block while keeping Huge (230),
	// Gigantic (350), and Colossal (480) Tokyo maps richly populated within a bounded budget.
	constexpr int CLASSIC_MAX_PLACEMENTS = 2400;
	constexpr int COLOSSAL_CELLS = 480 * 480;
	constexpr int COLOSSAL_MAX_PLACEMENTS = 5600;
	constexpr int MAX_PLACEMENTS_CEILING = 5800;

	constexpr int Target_Max_Placements(int playable_cells, int explicit_cap = 0)
	{
		if (explicit_cap > 0) {
			return(explicit_cap);
		}
		if (playable_cells <= RMGSize::REFERENCE_CELLS) {
			return(CLASSIC_MAX_PLACEMENTS);
		}
		long long const extra = (long long)(COLOSSAL_MAX_PLACEMENTS - CLASSIC_MAX_PLACEMENTS)
			* (long long)(playable_cells - RMGSize::REFERENCE_CELLS)
			/ (long long)(COLOSSAL_CELLS - RMGSize::REFERENCE_CELLS);
		int const scaled = CLASSIC_MAX_PLACEMENTS + (int)extra;
		return(std::clamp(scaled, CLASSIC_MAX_PLACEMENTS, MAX_PLACEMENTS_CEILING));
	}

	// Minimum buildable cells guaranteed inside each player's Start Park by map area tier.
	constexpr int Target_Start_Park_Cells(int playable_cells)
	{
		if (playable_cells >= 200000) return(320);	// Colossal (480x480)
		if (playable_cells >= 100000) return(270);	// Gigantic (350x350)
		if (playable_cells >= 45000)  return(220);	// Huge (230x230)
		if (playable_cells >= 20000)  return(150);	// Classic Large / Extra Large
		return(MIN_START_PARK_CELLS);				// Small / Medium / compact grids
	}

	// Number of symmetric contested district park orbits (each orbit yields 1..4 parks under RMGSymmetry).
	constexpr int Target_District_Park_Orbits(int playable_cells)
	{
		if (playable_cells >= 200000) return(5);	// Colossal: 10-20 district parks + Central Park
		if (playable_cells >= 100000) return(3);	// Gigantic: 6-12 district parks + Central Park
		if (playable_cells >= 45000)  return(2);	// Huge: 4-8 district parks + Central Park
		return(1);									// Classic: 2-4 flank parks (+ Central Park when roomy)
	}

	constexpr int Target_District_Park_Radius(int playable_cells)
	{
		if (playable_cells >= 200000) return(9);	// ~250 buildable cells per district park
		if (playable_cells >= 100000) return(8);	// ~195 buildable cells per district park
		if (playable_cells >= 45000)  return(7);	// ~150 buildable cells per district park
		return(6);									// ~110 buildable cells per district park
	}

	// Scales per-kind Most caps with map area (and low symmetry copy count) so dense urban palettes
	// never exhaust before filling blocks across Classic and Giant Tokyo maps.
	constexpr int Scaled_Kind_Most(int base_most, int playable_cells, int copies = 2)
	{
		int const sym_mult = (copies <= 1) ? 2 : 1;
		int area_mult = 2;
		if (playable_cells >= 200000) area_mult = 8;
		else if (playable_cells >= 100000) area_mult = 6;
		else if (playable_cells >= 45000) area_mult = 4;
		else if (playable_cells >= 15000) area_mult = 3;
		return(std::min(256, base_most * area_mult * sym_mult));
	}

	// Direction a building's main facade looks on the isometric map.
	// Matches towncommon.py / tkcommon.py: S lower-left (+Y), E lower-right (+X), N upper-right (-Y), W upper-left (-X).
	enum class Front : uint8_t
	{
		S = 0,
		E = 1,
		N = 2,
		W = 3,
		ANY = 4
	};

	inline Front Rotate_Front(Front f, RMGSymmetry::Mode mode, int copy)
	{
		if (f == Front::ANY || copy <= 0 || mode == RMGSymmetry::Mode::None) {
			return(f);
		}
		if (copy == 1) {
			// Rot180: (S-x, S-y)
			switch (f) {
				case Front::S: return(Front::N);
				case Front::N: return(Front::S);
				case Front::E: return(Front::W);
				case Front::W: return(Front::E);
				default: return(f);
			}
		}
		if (mode != RMGSymmetry::Mode::FourWay) {
			return(f);
		}
		if (copy == 2) {
			// X <-> Y reflection: (y, x)
			switch (f) {
				case Front::S: return(Front::E);
				case Front::E: return(Front::S);
				case Front::N: return(Front::W);
				case Front::W: return(Front::N);
				default: return(f);
			}
		}
		// copy == 3: (S-y, S-x)
		switch (f) {
			case Front::S: return(Front::W);
			case Front::W: return(Front::S);
			case Front::N: return(Front::E);
			case Front::E: return(Front::N);
			default: return(f);
		}
	}

	inline bool Swaps_Axes(RMGSymmetry::Mode mode, int copy)
	{
		return(mode == RMGSymmetry::Mode::FourWay && (copy == 2 || copy == 3));
	}

	inline RMGSymmetry::Point Transform_Rect_Anchor(int x, int y, int w, int h, int center_sum, RMGSymmetry::Mode mode, int copy, int & out_w, int & out_h)
	{
		if (Swaps_Axes(mode, copy)) {
			out_w = h;
			out_h = w;
			if (copy == 2) {
				return(RMGSymmetry::Point{ y, x });
			}
			return(RMGSymmetry::Point{ center_sum - y - (h - 1), center_sum - x - (w - 1) });
		}
		out_w = w;
		out_h = h;
		return(RMGSymmetry::Transform_Footprint(RMGSymmetry::Point{ x, y }, w, h, center_sum, mode, copy));
	}

	struct Entry
	{
		std::string Name;
		std::string Kind;		// Shared key across S/E/N/W orientations (e.g. TKCRP1)
		int FootW = 1;
		int FootH = 1;
		Front Facing = Front::ANY;
		unsigned Wards = 0;
		int Weight = 10;
		int Most = 8;			// Max instances per map (before symmetry copies)
		int Garrison = 0;
		int ZHeight = 0;		// Elevation levels from ART/YRPARITY Height= (0 = uncapped)
	};

	using Catalog = std::vector<Entry>;

	namespace Detail
	{
		inline std::string_view Trim(std::string_view s)
		{
			while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) s.remove_prefix(1);
			while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) s.remove_suffix(1);
			return(s);
		}

		inline std::string_view Next_Field(std::string_view & text, char sep)
		{
			size_t const pos = text.find(sep);
			if (pos == std::string_view::npos) {
				std::string_view out = Trim(text);
				text = std::string_view();
				return(out);
			}
			std::string_view out = Trim(text.substr(0, pos));
			text.remove_prefix(pos + 1);
			return(out);
		}

		inline bool Parse_Int(std::string_view s, int & out)
		{
			s = Trim(s);
			if (s.empty()) return(false);
			int val = 0;
			bool neg = false;
			size_t i = 0;
			if (s[0] == '-') { neg = true; i = 1; }
			if (i >= s.size()) return(false);
			for (; i < s.size(); ++i) {
				if (s[i] < '0' || s[i] > '9') return(false);
				val = val * 10 + (s[i] - '0');
			}
			out = neg ? -val : val;
			return(true);
		}

		inline bool Equals_NoCase(std::string_view a, std::string_view b)
		{
			if (a.size() != b.size()) return(false);
			for (size_t i = 0; i < a.size(); ++i) {
				if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return(false);
			}
			return(true);
		}
	}

	inline unsigned Parse_Wards(std::string_view spec)
	{
		unsigned mask = 0;
		while (!spec.empty()) {
			std::string_view tok = Detail::Next_Field(spec, '+');
			if (tok.empty()) continue;
			if (Detail::Equals_NoCase(tok, "core")) mask |= WARD_CORE;
			else if (Detail::Equals_NoCase(tok, "mid")) mask |= WARD_MID;
			else if (Detail::Equals_NoCase(tok, "civic")) mask |= WARD_CIVIC;
			else if (Detail::Equals_NoCase(tok, "park")) mask |= WARD_PARK;
			else if (Detail::Equals_NoCase(tok, "river")) mask |= WARD_RIVER;
			else if (Detail::Equals_NoCase(tok, "micro")) mask |= WARD_MICRO;
			else if (Detail::Equals_NoCase(tok, "tech")) mask |= WARD_TECH;
			else if (Detail::Equals_NoCase(tok, "corner")) mask |= WARD_CORNER;
			else if (Detail::Equals_NoCase(tok, "quarantine")) mask |= WARD_QUARANTINE;
			else if (Detail::Equals_NoCase(tok, "breach")) mask |= WARD_BREACH;
			else return(0);
		}
		return(mask);
	}

	inline bool Parse_Front(std::string_view s, Front & out)
	{
		s = Detail::Trim(s);
		if (s == "S" || s == "s") { out = Front::S; return(true); }
		if (s == "E" || s == "e") { out = Front::E; return(true); }
		if (s == "N" || s == "n") { out = Front::N; return(true); }
		if (s == "W" || s == "w") { out = Front::W; return(true); }
		if (s == "-") { out = Front::ANY; return(true); }
		return(false);
	}

	// Parses one [City] line: name,kind,front,footW,footH,wards,weight,most,garrison
	// (wards joined with '+', e.g. core+corner or mid+micro).
	inline bool Read_Entry(std::string_view line, Entry & out)
	{
		if (std::count(line.begin(), line.end(), ',') != 8) return(false);
		std::string_view rest = line;
		Entry e;
		e.Name = std::string(Detail::Next_Field(rest, ','));
		e.Kind = std::string(Detail::Next_Field(rest, ','));
		if (e.Name.empty() || e.Kind.empty()) return(false);
		if (!Parse_Front(Detail::Next_Field(rest, ','), e.Facing)) return(false);
		if (!Detail::Parse_Int(Detail::Next_Field(rest, ','), e.FootW)) return(false);
		if (!Detail::Parse_Int(Detail::Next_Field(rest, ','), e.FootH)) return(false);
		e.Wards = Parse_Wards(Detail::Next_Field(rest, ','));
		if (!Detail::Parse_Int(Detail::Next_Field(rest, ','), e.Weight)) return(false);
		if (!Detail::Parse_Int(Detail::Next_Field(rest, ','), e.Most)) return(false);
		if (!Detail::Parse_Int(Detail::Next_Field(rest, ','), e.Garrison)) return(false);
		if (e.Wards == 0 || e.FootW < 1 || e.FootW > 6 || e.FootH < 1 || e.FootH > 6) return(false);
		if (e.Weight < 1 || e.Weight > 200 || e.Most < 1 || e.Most > 128 || e.Garrison < 0 || e.Garrison > 30) return(false);
		out = std::move(e);
		return(true);
	}

	using RollFn = std::function<int(int lo, int hi)>;

	// Selects a coherent per-map subset of kinds (bounded VRAM under DemandLoad=true) while preserving
	// every directional twin of each selected kind and ensuring core/mid/micro/tech representation.
	inline Catalog Select_Map_Palette(Catalog const & full, int max_kinds, RollFn const & roll)
	{
		if (full.empty() || max_kinds <= 0) {
			return(full);
		}
		std::vector<std::string> kinds;
		std::vector<unsigned> kind_wards;
		for (Entry const & e : full) {
			auto it = std::find(kinds.begin(), kinds.end(), e.Kind);
			if (it == kinds.end()) {
				kinds.push_back(e.Kind);
				kind_wards.push_back(e.Wards);
			} else {
				kind_wards[size_t(it - kinds.begin())] |= e.Wards;
			}
		}
		if (int(kinds.size()) <= max_kinds) {
			return(full);
		}

		std::vector<bool> picked(kinds.size(), false);
		int picked_count = 0;
		auto pick_from = [&](unsigned ward_bit, int quota) {
			std::vector<size_t> pool;
			for (size_t i = 0; i < kinds.size(); ++i) {
				if (!picked[i] && (kind_wards[i] & ward_bit) != 0) pool.push_back(i);
			}
			while (quota > 0 && !pool.empty() && picked_count < max_kinds) {
				int const k = roll(0, int(pool.size()) - 1);
				picked[pool[size_t(k)]] = true;
				++picked_count;
				--quota;
				pool.erase(pool.begin() + k);
			}
		};

		// Guarantee healthy balance across wards before filling remaining budget randomly.
		pick_from(WARD_TECH, std::max(2, max_kinds / 12));
		pick_from(WARD_QUARANTINE, std::max(4, max_kinds / 10));
		pick_from(WARD_BREACH, std::max(2, max_kinds / 16));
		pick_from(WARD_MICRO, std::max(4, max_kinds / 10));
		pick_from(WARD_PARK, std::max(4, max_kinds / 10));
		pick_from(WARD_RIVER, std::max(2, max_kinds / 16));
		pick_from(WARD_CIVIC, std::max(5, max_kinds / 8));
		pick_from(WARD_CORE, std::max(10, max_kinds / 4));
		pick_from(WARD_MID, std::max(10, max_kinds / 4));

		std::vector<size_t> rest;
		for (size_t i = 0; i < kinds.size(); ++i) {
			if (!picked[i]) rest.push_back(i);
		}
		while (picked_count < max_kinds && !rest.empty()) {
			int const k = roll(0, int(rest.size()) - 1);
			picked[rest[size_t(k)]] = true;
			++picked_count;
			rest.erase(rest.begin() + k);
		}

		Catalog out;
		for (Entry const & e : full) {
			auto it = std::find(kinds.begin(), kinds.end(), e.Kind);
			if (it != kinds.end() && picked[size_t(it - kinds.begin())]) {
				out.push_back(e);
			}
		}
		return(out);
	}

	struct Placement
	{
		int EntryIndex = -1;
		int X = 0;
		int Y = 0;
		int W = 0;
		int H = 0;
		unsigned Ward = 0;
		int Group = 0;			// Symmetric orbit ID (identical across mirrored copies)
	};

	struct RoadTileStamp
	{
		uint8_t Kind = 0;		// 0 = none, 1 = NRD1 (1-lane narrow), 2 = NRD2 (2-lane wide)
		uint8_t Piece = 0;		// 0..14 matching RMGRoads::Piece_For(open)
		uint8_t SubTile = 0;	// 0 for NRD1; dy (1x2 EW), dx (2x1 NS), or dy*2+dx (2x2) for NRD2
	};

	enum class RailLotKind : uint8_t
	{
		STATION = 0,		// Flush trackside station lot (4x3 covers TKSTNH 4x2, TKTERM 4x3, JPSTNG 3x2)
		YARD    = 1			// Outer depot/freight yard lot behind 1-cell apron (TKDEPO, JPDEPO, JPFRGT)
	};

	struct RailLot
	{
		int X = 0;
		int Y = 0;
		int W = 0;
		int H = 0;
		int TrackX = 0;
		int TrackY = 0;
		int TrackLen = 0;
		int Apron = 0;
		Front Facing = Front::S;
		RailLotKind Kind = RailLotKind::STATION;
		int Group = 0;
	};

	struct PlanInput
	{
		int Width = 0;
		int Height = 0;
		int LocalX = 0;
		int LocalY = 0;
		int LocalW = 0;
		int LocalH = 0;
		RMGSymmetry::Mode Symmetry = RMGSymmetry::Mode::None;
		int CenterSum = 0;
		int StartParkRadius = 8;		// Base radius; auto-expands to hit Target_Start_Park_Cells
		int BlockSize = 8;				// Target city block span (6..10)
		int MaxPaletteKinds = 56;
		int MaxPlacements = 0;			// 0 = auto Target_Max_Placements(playable_cells)
		int AlikeRoom = ALIKE_ROOM_DEFAULT;
		bool ReserveAirport = false;
		bool ReserveFarm = false;
		std::vector<RMGSymmetry::Point> Starts;
		std::vector<uint8_t> ValidMask;		// Optional Width * Height (1 = playable diamond cell; empty = LocalRect box)
		std::vector<uint8_t> WaterMask;		// Width * Height (1 = water)
		std::vector<uint8_t> HillMask;		// Width * Height (1 = cliff/inaccessible)
		std::vector<uint8_t> BlockedMask;	// Width * Height (1 = pre-occupied e.g. Tiberium/bridges/farms)
		std::vector<uint8_t> TiberiumMask;	// Optional Width * Height (0 = none, 1 = Riparius green, 2 = Vinifera blue)
		std::vector<uint8_t> RailMask;		// Optional Width * Height (0 = none, 1 = reserved/curve, 2 = straight EW, 3 = straight NS)
		int const * GroundHeight = nullptr;
		uint8_t const * RampMask = nullptr;
	};

	struct Metrics
	{
		int PlayableCells = 0;
		int MaxPlacementsCap = 0;
		int TotalPlacements = 0;
		int UniqueKindsUsed = 0;
		int AvenueCells = 0;
		int WideRoadCells = 0;
		int NarrowRoadCells = 0;
		int RoadJunctionPieces = 0;
		int PaveCells = 0;
		int ParkCells = 0;
		int PlazaCells = 0;
		int RiverbankCells = 0;
		int HarborReserveCells = 0;
		int RailReserveCells = 0;
		int AirportReserveCells = 0;
		int ContainmentCells = 0;
		int WallCells = 0;
		int GateCells = 0;
		int SiloApronCells = 0;
		int ContainmentCompounds = 0;
		int DistrictParksPlaced = 0;
		int MinStartParkCells = 0;
		bool StartsConnected = false;
		int QuarantinePadCells = 0;
		int QuarantineThroatCells = 0;
		int QuarantineShoulderCells = 0;
		int QuarantinePlacements = 0;
		int CrossingCornerCells = 0;
		int RailFrontCapCells = 0;
		int RailLotCells = 0;
		int ReservedRailLotCount = 0;
	};

	struct PlanOutput
	{
		std::vector<uint8_t> SetbackMask;
		std::vector<uint8_t> AvenueMask;		// 1 = arterial 2-cell boulevard / ward expressway / 1-cell cross street
		std::vector<RoadTileStamp> RoadTiles;	// Multi-tier NRD2 (Kind=2) & NRD1 (Kind=1) road piece + SubTile stamps
		std::vector<uint8_t> PaveMask;			// 1 = urban asphalt/plaza/sidewalk (AllowBuilding=no)
		std::vector<uint8_t> ParkMask;			// 1 = buildable autumn park pocket (Start, Central, District)
		std::vector<uint8_t> PlazaMask;			// 1 = building-free paved civic/industrial plaza (hosts GAOLLW/CAMACH/CAHOSP)
		std::vector<uint8_t> RiverbankMask;		// 1 = buildable kasenjiki riverbank strip
		std::vector<uint8_t> PadTile;			// Quarantine::PAD_NONE (255) or 0..23 (TileSet0215 TKQPD01..24)
		std::vector<uint8_t> QuarantineZone;	// 0 = clean, 1 = cordon ring, 2 = breach ring, 3 = decon shoulder
		std::vector<uint8_t> HarborReserveMask;	// 1 = 6-cell LAND_CLEAR waterfront reserve along substantial water (>= 120 cells)
		std::vector<uint8_t> RailReserveMask;	// 1 = 5-cell LAND_CLEAR railway right-of-way around planned RailMask
		std::vector<uint8_t> AirportMask;		// full or short runway with clearance
		std::vector<uint8_t> FarmMask;		// open roadside plot on the outskirts
		std::vector<uint8_t> ContainmentMask;	// 1 = building-free & road-free walled Tiberium remediation interior
		std::vector<uint8_t> WallMask;			// 1 = GAWALL concrete containment perimeter segment
		std::vector<uint8_t> GateMask;			// 1 = wide open harvester access gate & approach throat
		std::vector<uint8_t> SiloApronMask;		// 1 = clear building-free tech pad for CASILO* / CAOSLO* silos
		std::vector<uint8_t> CrossingCornerMask;	// 1 = reserved LHT crossing gate corner (all 4 corners around NRD2/NRD1 x RailMask)
		std::vector<uint8_t> RailFrontHeightCapMask;	// 1 = 1..3-cell front-side (+X/+Y) height-cap band (ZHeight <= 4) along RailReserveMask
		std::vector<uint8_t> RailLotMask;			// 1 = reserved trackside station/yard building + apron footprint
		std::vector<RailLot> ReservedRailLots;		// Deterministic Same-Side Paired Mirroring trackside lots for Wave 2
		std::vector<Placement> Placements;
		Metrics Stats;
	};

	namespace RoadDetail
	{
		// Exact RMGRoads open-side bitmask & piece numbering: N=1(0,-1), E=2(+1,0), S=4(0,+1), W=8(-1,0).
		constexpr unsigned BIT_N = 1u;
		constexpr unsigned BIT_E = 2u;
		constexpr unsigned BIT_S = 4u;
		constexpr unsigned BIT_W = 8u;

		constexpr int Piece_For(unsigned open)
		{
			constexpr signed char PIECES[16] = { -1, 11, 12, 2, 13, 1, 3, 7, 14, 5, 0, 6, 4, 9, 8, 10 };
			return(PIECES[open & 15u]);
		}
	}

	/// The kinds of a catalog as numbers, entry by entry: equal numbers for equal kinds.
	inline std::vector<int> Number_Kinds(Catalog const & cat)
	{
		std::vector<int> numbers(cat.size());
		for (size_t i = 0; i < cat.size(); ++i) {
			numbers[i] = int(i);
			for (size_t j = 0; j < i; ++j) {
				if (cat[j].Kind == cat[i].Kind) {
					numbers[i] = numbers[j];
					break;
				}
			}
		}
		return(numbers);
	}

	inline Front Opposite_Front(Front f)
	{
		switch (f) {
			case Front::S: return(Front::N);
			case Front::N: return(Front::S);
			case Front::E: return(Front::W);
			case Front::W: return(Front::E);
			default: return(f);
		}
	}

	inline int Find_Twin_Index(Catalog const & cat, std::vector<int> const & kinds, int kind, Front desired, int w, int h)
	{
		for (size_t i = 0; i < cat.size(); ++i) {
			Entry const & e = cat[i];
			if (kinds[i] != kind) continue;
			if (e.FootW != w || e.FootH != h) continue;
			if (e.Facing == desired || e.Facing == Front::ANY) {
				return(int(i));
			}
		}
		// Fallback for 180-degree symmetric 2-orientation kinds (S+E without N/W, e.g. TKMIC1..3,
		// TKSTN1..2, TKTORI, TKGRNH, TKSKYB, TKQBAR) when no exact desired facing exists.
		Front const opp = Opposite_Front(desired);
		for (size_t i = 0; i < cat.size(); ++i) {
			Entry const & e = cat[i];
			if (kinds[i] == kind && e.FootW == w && e.FootH == h && e.Facing == opp) {
				return(int(i));
			}
		}
		// Fallback for single-front square symmetric kinds (e.g. TKMIC4 1x1, TKGRID 3x3, TKARMR 3x3).
		if (w == h) {
			for (size_t i = 0; i < cat.size(); ++i) {
				Entry const & e = cat[i];
				if (kinds[i] == kind && e.FootW == w && e.FootH == h) {
					return(int(i));
				}
			}
		}
		return(-1);
	}

	// Keep both lips of cliff faces and ungraded level steps free for mending. A ramp
	// blocks construction on its own footprint without closing the route up to it.
	template<class Valid, class Cliff, class Ramp, class Level>
	std::vector<uint8_t> Cliff_Setback(int w, int h, Valid valid, Cliff cliff, Ramp ramp, Level level)
	{
		std::vector<uint8_t> mask(size_t(w) * h, 0);
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				if (!valid(x, y)) continue;
				if (ramp(x, y)) {
					mask[size_t(y) * w + x] = 1;
					continue;
				}
				bool edge = cliff(x, y);
				int const z = level(x, y);
				for (int ny = y - 1; ny <= y + 1 && !edge; ++ny) {
					for (int nx = x - 1; nx <= x + 1; ++nx) {
						if (valid(nx, ny) && !ramp(nx, ny) && level(nx, ny) != z) {
							edge = true;
							break;
						}
					}
				}
				if (!edge) continue;
				for (int ny = std::max(0, y - 2); ny <= std::min(h - 1, y + 2); ++ny) {
					for (int nx = std::max(0, x - 2); nx <= std::min(w - 1, x + 2); ++nx) {
						mask[size_t(ny) * w + nx] = 1;
					}
				}
			}
		}
		return mask;
	}

	/// How many cells of a kind lie in a rectangle, whatever its size.
	class CellSum
	{
	public:
		template<class Is>
		CellSum(int w, int h, Is is)
			: Width(w)
			, Height(h)
			, Sum(size_t(w + 1) * size_t(h + 1), 0)
		{
			for (int y = 0; y < h; ++y) {
				int line = 0;
				for (int x = 0; x < w; ++x) {
					line += is(x, y) ? 1 : 0;
					Sum[At(x + 1, y + 1)] = Sum[At(x + 1, y)] + line;
				}
			}
		}

		/// x1 and y1 lie beyond it. What the rectangle has outside the grid does not count.
		int In(int x0, int y0, int x1, int y1) const
		{
			x0 = std::clamp(x0, 0, Width);
			y0 = std::clamp(y0, 0, Height);
			x1 = std::clamp(x1, x0, Width);
			y1 = std::clamp(y1, y0, Height);
			return(Sum[At(x1, y1)] - Sum[At(x0, y1)] - Sum[At(x1, y0)] + Sum[At(x0, y0)]);
		}

	private:
		size_t At(int x, int y) const { return(size_t(y) * size_t(Width + 1) + size_t(x)); }

		int Width;
		int Height;
		std::vector<int> Sum;
	};

	inline PlanOutput Plan_City(PlanInput const & in, Catalog const & full_catalog, RollFn const & roll)
	{
		PlanOutput out;
		int const W = in.Width;
		int const H = in.Height;
		if (W <= 0 || H <= 0) {
			return(out);
		}
		size_t const N = size_t(W) * size_t(H);
		out.AvenueMask.assign(N, 0);
		out.RoadTiles.assign(N, RoadTileStamp{});
		out.PaveMask.assign(N, 0);
		out.ParkMask.assign(N, 0);
		out.PlazaMask.assign(N, 0);
		out.RiverbankMask.assign(N, 0);
		out.PadTile.assign(N, Quarantine::PAD_NONE);
		out.QuarantineZone.assign(N, 0);
		out.HarborReserveMask.assign(N, 0);
		out.RailReserveMask.assign(N, 0);
		out.AirportMask.assign(N, 0);
		out.FarmMask.assign(N, 0);
		out.ContainmentMask.assign(N, 0);
		out.WallMask.assign(N, 0);
		out.GateMask.assign(N, 0);
		out.SiloApronMask.assign(N, 0);
		out.CrossingCornerMask.assign(N, 0);
		out.RailFrontHeightCapMask.assign(N, 0);
		out.RailLotMask.assign(N, 0);

		auto in_grid = [&](int x, int y) { return(x >= 0 && y >= 0 && x < W && y < H); };
		auto idx = [&](int x, int y) { return(size_t(y) * size_t(W) + size_t(x)); };
		auto in_local = [&](int x, int y) {
			if (!in_grid(x, y)) return(false);
			if (in.ValidMask.size() == N) return(in.ValidMask[idx(x, y)] != 0);
			return(x >= in.LocalX && y >= in.LocalY && x < in.LocalX + in.LocalW && y < in.LocalY + in.LocalH);
		};
		auto is_water = [&](int x, int y) { return(in_grid(x, y) && in.WaterMask.size() == N && in.WaterMask[idx(x, y)] != 0); };
		auto is_hill = [&](int x, int y) { return(in_grid(x, y) && in.HillMask.size() == N && in.HillMask[idx(x, y)] != 0); };
		auto is_blocked = [&](int x, int y) { return(in_grid(x, y) && in.BlockedMask.size() == N && in.BlockedMask[idx(x, y)] != 0); };
		auto is_tiberium = [&](int x, int y) { return(in_grid(x, y) && in.TiberiumMask.size() == N && in.TiberiumMask[idx(x, y)] != 0); };
		auto walkable = [&](int x, int y) { return(in_local(x, y) && !is_water(x, y) && !is_hill(x, y)); };
		auto ramp = [&](size_t k) { return in.RampMask && in.RampMask[k] != 0; };

		out.SetbackMask = Cliff_Setback(W, H, in_local, is_hill,
			[&](int x, int y) { return ramp(idx(x, y)); },
			[&](int x, int y) { return in.GroundHeight ? in.GroundHeight[idx(x, y)] : 0; });
		auto is_usable = [&](int x, int y) { return walkable(x, y) && !out.SetbackMask[idx(x, y)]; };
		auto can_step = [&](size_t from, int x, int y) {
			if (!walkable(x, y)) return false;
			size_t const to = idx(x, y);
			return !in.GroundHeight || in.GroundHeight[from] == in.GroundHeight[to] || ramp(from) || ramp(to);
		};

		int const center_sum = (in.CenterSum != 0)
			? in.CenterSum
			: (2 * in.LocalX + in.LocalW - 1);
		int const copies = RMGSymmetry::Copy_Count(in.Symmetry);
		int const mid_x = in.LocalX + in.LocalW / 2;
		int const mid_y = in.LocalY + in.LocalH / 2;
		int const cx0 = center_sum / 2;
		int const cx1 = cx0 + (center_sum & 1);

		int playable_cells = 0;
		for (int y = in.LocalY; y < in.LocalY + in.LocalH; ++y) {
			for (int x = in.LocalX; x < in.LocalX + in.LocalW; ++x) {
				if (in_local(x, y)) ++playable_cells;
			}
		}
		int const max_placements = Target_Max_Placements(playable_cells, in.MaxPlacements);
		bool const is_giant = (playable_cells > RMGSize::REFERENCE_CELLS);
		out.Stats.PlayableCells = playable_cells;
		out.Stats.MaxPlacementsCap = max_placements;

		// Symmetrize optional TiberiumMask so containment compounds mirror identically across copies.
		std::vector<uint8_t> tib_mask(N, 0);
		bool any_tiberium = false;
		if (in.TiberiumMask.size() == N) {
			for (int y = in.LocalY; y < in.LocalY + in.LocalH; ++y) {
				for (int x = in.LocalX; x < in.LocalX + in.LocalW; ++x) {
					uint8_t const tv = in.TiberiumMask[idx(x, y)];
					if (tv == 0) continue;
					any_tiberium = true;
					for (int c = 0; c < copies; ++c) {
						RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{ x, y }, center_sum, in.Symmetry, c);
						if (in_grid(tp.X, tp.Y)) {
							tib_mask[idx(tp.X, tp.Y)] = std::max(tib_mask[idx(tp.X, tp.Y)], tv);
						}
					}
				}
			}
		}

		CellSum const tib_cells(W, H, [&](int x, int y) { return(tib_mask[idx(x, y)] != 0); });
		auto near_tib = [&](int x, int y, int rad) -> bool {
			return(any_tiberium && tib_cells.In(x - rad, y - rad, x + rad + 1, y + rad + 1) != 0);
		};

		// Symmetrize optional RailMask (0=none, 1=reserved/curve, 2=straight EW rail, 3=straight NS rail)
		// and build 2-cell Chebyshev RailReserveMask (LAND_CLEAR right-of-way free of buildings, walls, and PaveTile).
		std::vector<uint8_t> rail_mask(N, 0);
		bool any_rail = false;
		if (in.RailMask.size() == N) {
			for (int y = 0; y < H; ++y) {
				for (int x = 0; x < W; ++x) {
					uint8_t const rv = in.RailMask[idx(x, y)];
					if (rv == 0) continue;
					any_rail = true;
					for (int c = 0; c < copies; ++c) {
						RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{ x, y }, center_sum, in.Symmetry, c);
						if (!in_grid(tp.X, tp.Y)) continue;
						uint8_t tv = rv;
						if (Swaps_Axes(in.Symmetry, c)) {
							if (rv == 2) tv = 3;
							else if (rv == 3) tv = 2;
						}
						uint8_t & dst = rail_mask[idx(tp.X, tp.Y)];
						if (dst == 0) dst = tv;
						else if (dst != tv) dst = 1;
					}
				}
			}
			if (any_rail) {
				for (int y = 0; y < H; ++y) {
					for (int x = 0; x < W; ++x) {
						if (rail_mask[idx(x, y)] == 0) continue;
						for (int dy = -2; dy <= 2; ++dy) {
							for (int dx = -2; dx <= 2; ++dx) {
								if (in_grid(x + dx, y + dy)) {
									out.RailReserveMask[idx(x + dx, y + dy)] = 1;
								}
							}
						}
					}
				}
			}
		}

		auto min_start_chebyshev = [&](int x, int y) -> int {
			int best = INT32_MAX;
			for (RMGSymmetry::Point const & s : in.Starts) {
				best = std::min(best, std::max(std::abs(x - s.X), std::abs(y - s.Y)));
			}
			return(best);
		};

		// 1. Mark guaranteed symmetric Autumn Park build pockets around every start cell,
		// plus Grand Central Park and size-scaled Contested District Parks for expansion bases.
		int const start_park_target = Target_Start_Park_Cells(playable_cells);
		int const base_r = std::clamp(in.StartParkRadius, 6, 14);
		auto mark_park_disk = [&](int cx, int cy, int r, bool avoid_reserves) -> int {
			int added = 0;
			int const r2 = r * r;
			for (int y = cy - r; y <= cy + r; ++y) {
				for (int x = cx - r; x <= cx + r; ++x) {
					int const dx = x - cx, dy = y - cy;
					if (dx * dx + dy * dy <= r2 && is_usable(x, y) && !is_blocked(x, y) && !near_tib(x, y, 1)
						&& (!avoid_reserves || (!out.RailReserveMask[idx(x, y)] && !out.AirportMask[idx(x, y)] && !out.FarmMask[idx(x, y)]))) {
						for (int c = 0; c < copies; ++c) {
							RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{ x, y }, center_sum, in.Symmetry, c);
							if (is_usable(tp.X, tp.Y) && !is_blocked(tp.X, tp.Y) && !near_tib(tp.X, tp.Y, 1)
								&& (!avoid_reserves || (!out.RailReserveMask[idx(tp.X, tp.Y)] && !out.AirportMask[idx(tp.X, tp.Y)] && !out.FarmMask[idx(tp.X, tp.Y)]))) {
								size_t const tk = idx(tp.X, tp.Y);
								if (!out.ParkMask[tk]) {
									out.ParkMask[tk] = 1;
									++added;
								}
							}
						}
					}
				}
			}
			return(added);
		};

		for (RMGSymmetry::Point const & s : in.Starts) {
			int r = base_r;
			int const max_r = is_giant ? 22 : 16;
			while (r <= max_r) {
				mark_park_disk(s.X, s.Y, r, true);
				int cnt = 0;
				for (int y = s.Y - r; y <= s.Y + r; ++y) {
					for (int x = s.X - r; x <= s.X + r; ++x) {
						if (in_grid(x, y) && out.ParkMask[idx(x, y)]) ++cnt;
					}
				}
				if (cnt >= start_park_target) break;
				++r;
			}
		}

		// 2. Build Walled Blue-Zone Tiberium Containment Compounds (GAWALL perimeter + wide harvester gates + Silo Aprons).
		std::vector<RMGSymmetry::Point> gate_connectors;
		if (any_tiberium) {
			for (int y = in.LocalY; y < in.LocalY + in.LocalH; ++y) {
				for (int x = in.LocalX; x < in.LocalX + in.LocalW; ++x) {
					if (!is_usable(x, y) || out.ParkMask[idx(x, y)]) continue;
					if (near_tib(x, y, 2)) {
						for (int c = 0; c < copies; ++c) {
							RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{ x, y }, center_sum, in.Symmetry, c);
							if (is_usable(tp.X, tp.Y) && !out.ParkMask[idx(tp.X, tp.Y)]) {
								out.ContainmentMask[idx(tp.X, tp.Y)] = 1;
							}
						}
					}
				}
			}

			// Discover 8-connected ContainmentMask components and process each symmetry orbit once.
			std::vector<int> comp_id(N, -1);
			std::vector<std::vector<RMGSymmetry::Point>> comps;
			for (int y = in.LocalY; y < in.LocalY + in.LocalH; ++y) {
				for (int x = in.LocalX; x < in.LocalX + in.LocalW; ++x) {
					size_t const k0 = idx(x, y);
					if (!out.ContainmentMask[k0] || comp_id[k0] >= 0) continue;
					int const cid = int(comps.size());
					std::vector<RMGSymmetry::Point> cells;
					std::queue<RMGSymmetry::Point> q;
					comp_id[k0] = cid;
					q.push(RMGSymmetry::Point{ x, y });
					while (!q.empty()) {
						RMGSymmetry::Point const cur = q.front(); q.pop();
						cells.push_back(cur);
						for (int dy = -1; dy <= 1; ++dy) {
							for (int dx = -1; dx <= 1; ++dx) {
								if (dx == 0 && dy == 0) continue;
								int const nx = cur.X + dx, ny = cur.Y + dy;
								if (!in_grid(nx, ny)) continue;
								size_t const nk = idx(nx, ny);
								if (out.ContainmentMask[nk] && comp_id[nk] < 0) {
									comp_id[nk] = cid;
									q.push(RMGSymmetry::Point{ nx, ny });
								}
							}
						}
					}
					comps.push_back(std::move(cells));
				}
			}

			auto point_less = [](RMGSymmetry::Point a, RMGSymmetry::Point b) {
				return(a.Y < b.Y || (a.Y == b.Y && a.X < b.X));
			};
			std::vector<uint8_t> comp_done(comps.size(), 0);
			int const gate_w = is_giant ? 4 : 3;

			for (size_t cid = 0; cid < comps.size(); ++cid) {
				if (comp_done[cid] || comps[cid].empty()) continue;

				// Mark every component in this symmetry orbit done and pick the one containing the canonical minimum cell.
				RMGSymmetry::Point best_canon = RMGSymmetry::Canonical_Cell(comps[cid][0], center_sum, in.Symmetry);
				for (RMGSymmetry::Point const & p : comps[cid]) {
					RMGSymmetry::Point const cc = RMGSymmetry::Canonical_Cell(p, center_sum, in.Symmetry);
					if (point_less(cc, best_canon)) best_canon = cc;
				}
				size_t rep_cid = cid;
				int orbit_comps = 0;
				for (int c = 0; c < copies; ++c) {
					RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(comps[cid][0], center_sum, in.Symmetry, c);
					if (in_grid(tp.X, tp.Y)) {
						int const tcid = comp_id[idx(tp.X, tp.Y)];
						if (tcid >= 0 && !comp_done[size_t(tcid)]) {
							comp_done[size_t(tcid)] = 1;
							++orbit_comps;
							for (RMGSymmetry::Point const & p : comps[size_t(tcid)]) {
								if (p.X == best_canon.X && p.Y == best_canon.Y) {
									rep_cid = size_t(tcid);
								}
							}
						}
					}
				}
				out.Stats.ContainmentCompounds += std::max(1, orbit_comps);

				std::vector<RMGSymmetry::Point> const & comp = comps[rep_cid];
				int bx0 = W, by0 = H, bx1 = -1, by1 = -1;
				for (RMGSymmetry::Point const & p : comp) {
					bx0 = std::min(bx0, p.X); by0 = std::min(by0, p.Y);
					bx1 = std::max(bx1, p.X); by1 = std::max(by1, p.Y);
				}

				// 1-cell concrete containment perimeter immediately outside ContainmentMask.
				std::vector<RMGSymmetry::Point> ring;
				std::vector<uint8_t> in_ring(N, 0);
				for (RMGSymmetry::Point const & p : comp) {
					for (int dy = -1; dy <= 1; ++dy) {
						for (int dx = -1; dx <= 1; ++dx) {
							if (dx == 0 && dy == 0) continue;
							int const rx = p.X + dx, ry = p.Y + dy;
							if (!is_usable(rx, ry)) continue;
							size_t const rk = idx(rx, ry);
							if (in_ring[rk] || out.ContainmentMask[rk] || out.ParkMask[rk] || is_blocked(rx, ry) || tib_mask[rk] != 0) continue;
							if (min_start_chebyshev(rx, ry) < 7) continue;
							in_ring[rk] = 1;
							ring.push_back(RMGSymmetry::Point{ rx, ry });
						}
					}
				}

				if (!ring.empty()) {
					// Classify perimeter cells into 4 cardinal sides (0=N, 1=S, 2=W, 3=E) to punch wide harvester gates.
					int const mid_cx = (bx0 + bx1) / 2;
					int const mid_cy = (by0 + by1) / 2;
					std::array<std::vector<RMGSymmetry::Point>, 4> sides;
					for (RMGSymmetry::Point const & rp : ring) {
						int const dx = rp.X - mid_cx;
						int const dy = rp.Y - mid_cy;
						int s = 0;
						if (std::abs(dy) >= std::abs(dx)) {
							s = (dy <= 0) ? 0 : 1;
						} else {
							s = (dx <= 0) ? 2 : 3;
						}
						sides[size_t(s)].push_back(rp);
					}
					for (int s = 0; s < 2; ++s) {
						std::sort(sides[size_t(s)].begin(), sides[size_t(s)].end(), [](RMGSymmetry::Point a, RMGSymmetry::Point b) { return(a.X < b.X || (a.X == b.X && a.Y < b.Y)); });
					}
					for (int s = 2; s < 4; ++s) {
						std::sort(sides[size_t(s)].begin(), sides[size_t(s)].end(), [](RMGSymmetry::Point a, RMGSymmetry::Point b) { return(a.Y < b.Y || (a.Y == b.Y && a.X < b.X)); });
					}

					static int const SDX[4] = { 0, 0, -1, 1 };
					static int const SDY[4] = { -1, 1, 0, 0 };
					struct SideRank { int side; int score; bool faces_park; };
					std::vector<SideRank> ranks;
					for (int s = 0; s < 4; ++s) {
						if (int(sides[size_t(s)].size()) < 2) continue;
						RMGSymmetry::Point const mid_p = sides[size_t(s)][sides[size_t(s)].size() / 2];
						int const ox = mid_p.X + SDX[s] * 2;
						int const oy = mid_p.Y + SDY[s] * 2;
						if (!is_usable(ox, oy)) continue;
						bool park_near = false;
						for (int step_out = 1; step_out <= 12 && !park_near; ++step_out) {
							int const px = mid_p.X + SDX[s] * step_out;
							int const py = mid_p.Y + SDY[s] * step_out;
							if (in_grid(px, py) && out.ParkMask[idx(px, py)]) park_near = true;
						}
						int const dist_center = std::abs(ox - cx0) + std::abs(oy - cx0);
						int const sc = (park_near ? 2000 : 800) - dist_center;
						ranks.push_back(SideRank{ s, sc, park_near });
					}
					std::sort(ranks.begin(), ranks.end(), [](SideRank const & a, SideRank const & b) {
						return(a.score > b.score || (a.score == b.score && a.side < b.side));
					});

					int const want_gates = (std::max(bx1 - bx0, by1 - by0) >= 12) ? 3 : 2;
					int opened = 0;
					for (SideRank const & sr : ranks) {
						if (opened >= want_gates && !sr.faces_park) continue;
						std::vector<RMGSymmetry::Point> const & sv = sides[size_t(sr.side)];
						int const center_i = int(sv.size()) / 2;
						int const lo = std::max(0, center_i - gate_w / 2);
						int const hi = std::min(int(sv.size()) - 1, lo + gate_w - 1);
						for (int gi = lo; gi <= hi; ++gi) {
							RMGSymmetry::Point const gp = sv[size_t(gi)];
							for (int throat = -1; throat <= 1; ++throat) {
								int const gx = gp.X + SDX[sr.side] * throat;
								int const gy = gp.Y + SDY[sr.side] * throat;
								if (!is_usable(gx, gy) || is_blocked(gx, gy) || tib_mask[idx(gx, gy)] != 0) continue;
								for (int c = 0; c < copies; ++c) {
									RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{ gx, gy }, center_sum, in.Symmetry, c);
									if (is_usable(tp.X, tp.Y) && !is_blocked(tp.X, tp.Y) && tib_mask[idx(tp.X, tp.Y)] == 0) {
										out.GateMask[idx(tp.X, tp.Y)] = 1;
									}
								}
							}
						}
						RMGSymmetry::Point const gmid = sv[size_t(center_i)];
						RMGSymmetry::Point const gout{ gmid.X + SDX[sr.side], gmid.Y + SDY[sr.side] };
						if (is_usable(gout.X, gout.Y)) {
							gate_connectors.push_back(gout);
						}
						++opened;
					}

					// Stamp concrete containment wall on all non-gate ring cells across symmetric copies.
					for (RMGSymmetry::Point const & rp : ring) {
						if (out.GateMask[idx(rp.X, rp.Y)]) continue;
						for (int c = 0; c < copies; ++c) {
							RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(rp, center_sum, in.Symmetry, c);
							if (is_usable(tp.X, tp.Y) && !is_blocked(tp.X, tp.Y) && tib_mask[idx(tp.X, tp.Y)] == 0
								&& !out.ParkMask[idx(tp.X, tp.Y)] && !out.GateMask[idx(tp.X, tp.Y)] && !out.RailReserveMask[idx(tp.X, tp.Y)]) {
								out.WallMask[idx(tp.X, tp.Y)] = 1;
							}
						}
					}
				}

				// Reserve built-in Silo Aprons (clear non-crystal remediation cells within 4 cells of Tiberium and >= 8 cells from starts,
				// plus a dedicated 3x3 exterior/interior tech pad beside the compound) for CASILO* and CAOSLO* silos.
				for (RMGSymmetry::Point const & cp : comp) {
					size_t const ck = idx(cp.X, cp.Y);
					if (tib_mask[ck] != 0 || is_blocked(cp.X, cp.Y) || out.GateMask[ck] || out.WallMask[ck] || out.RailReserveMask[ck]) continue;
					if (min_start_chebyshev(cp.X, cp.Y) < 8 || !near_tib(cp.X, cp.Y, 4)) continue;
					for (int c = 0; c < copies; ++c) {
						RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(cp, center_sum, in.Symmetry, c);
						if (is_usable(tp.X, tp.Y) && !is_blocked(tp.X, tp.Y) && tib_mask[idx(tp.X, tp.Y)] == 0 && !out.RailReserveMask[idx(tp.X, tp.Y)]) {
							out.SiloApronMask[idx(tp.X, tp.Y)] = 1;
						}
					}
				}
				// Also try stamping one contiguous 3x3 clear Silo Apron hugging the outside of the wall ring (within 4 cells of crystals).
				bool apron_placed = false;
				for (int y = std::max(in.LocalY, by0 - 3); y <= std::min(in.LocalY + in.LocalH - 3, by1 + 2) && !apron_placed; ++y) {
					for (int x = std::max(in.LocalX, bx0 - 3); x <= std::min(in.LocalX + in.LocalW - 3, bx1 + 2) && !apron_placed; ++x) {
						if (min_start_chebyshev(x + 1, y + 1) < 9 || !near_tib(x + 1, y + 1, 4)) continue;
						bool ok = true;
						for (int dy = 0; dy < 3 && ok; ++dy) {
							for (int dx = 0; dx < 3; ++dx) {
								size_t const ak = idx(x + dx, y + dy);
								if (!is_usable(x + dx, y + dy) || is_blocked(x + dx, y + dy) || tib_mask[ak] != 0
									|| out.ParkMask[ak] || out.WallMask[ak] || out.GateMask[ak] || out.ContainmentMask[ak] || out.RailReserveMask[ak]) {
									ok = false;
									break;
								}
							}
						}
						if (!ok) continue;
						for (int dy = 0; dy < 3; ++dy) {
							for (int dx = 0; dx < 3; ++dx) {
								for (int c = 0; c < copies; ++c) {
									RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{ x + dx, y + dy }, center_sum, in.Symmetry, c);
									if (is_usable(tp.X, tp.Y) && !is_blocked(tp.X, tp.Y) && tib_mask[idx(tp.X, tp.Y)] == 0
										&& !out.ParkMask[idx(tp.X, tp.Y)] && !out.WallMask[idx(tp.X, tp.Y)] && !out.RailReserveMask[idx(tp.X, tp.Y)]) {
										out.SiloApronMask[idx(tp.X, tp.Y)] = 1;
									}
								}
							}
						}
						apron_placed = true;
					}
				}
			}
		}

		// 2a-q. Plan Blue-Zone engineered containment pads, wide harvester throats, decon shoulders,
		//       and cordon/breach rings around all Tiberium fields before avenues and pavement are stamped.
		if (in.TiberiumMask.size() == N) {
			Quarantine::PadPlanInput qin;
			qin.Width = W;
			qin.Height = H;
			qin.Symmetry = in.Symmetry;
			qin.CenterSum = center_sum;
			qin.ValidMask = in.ValidMask;
			qin.WaterMask = in.WaterMask;
			qin.HillMask = out.SetbackMask;
			for (size_t k = 0; k < N; ++k) {
				if (in.HillMask.size() == N && in.HillMask[k]) qin.HillMask[k] = 1;
			}
			qin.ParkMask = out.ParkMask;
			qin.RiverbankMask = out.RiverbankMask;
			qin.TiberiumMask = in.TiberiumMask;
			qin.RailReserveMask = out.RailReserveMask;
			Quarantine::PadPlanOutput const qout = Quarantine::Plan_Quarantine_Pads(qin);
			out.PadTile = qout.PadTile;
			out.QuarantineZone = qout.QuarantineZone;
			out.Stats.QuarantinePadCells = qout.PadCells;
			out.Stats.QuarantineThroatCells = qout.ThroatCells;
			out.Stats.QuarantineShoulderCells = qout.ShoulderCells;
		}

		// 2b. Measure 4-connected water basins to distinguish substantial water bodies (>= 120 cells: Tokyo Bay / lakes
		// needing a 6-cell building-free LAND_CLEAR HarborReserveMask for RMG_Lay_Harbors) from narrow canals/rivers
		// (3-cell kasenjiki RiverbankMask where WARD_RIVER floodgates may stand).
		constexpr int SUBSTANTIAL_WATER_CELLS = 120;
		std::vector<int> water_basin_size(N, 0);
		if (in.WaterMask.size() == N) {
			std::vector<int> wvis(N, -1);
			std::vector<size_t> wcells;
			for (int y = 0; y < H; ++y) {
				for (int x = 0; x < W; ++x) {
					size_t const k0 = idx(x, y);
					if (!is_water(x, y) || wvis[k0] >= 0) continue;
					wcells.clear();
					std::queue<RMGSymmetry::Point> wq;
					wvis[k0] = 1;
					wq.push(RMGSymmetry::Point{ x, y });
					while (!wq.empty()) {
						RMGSymmetry::Point const cur = wq.front(); wq.pop();
						wcells.push_back(idx(cur.X, cur.Y));
						static int const WDX[4] = { 1, -1, 0, 0 };
						static int const WDY[4] = { 0, 0, 1, -1 };
						for (int d = 0; d < 4; ++d) {
							int const nx = cur.X + WDX[d], ny = cur.Y + WDY[d];
							if (!in_grid(nx, ny)) continue;
							size_t const nk = idx(nx, ny);
							if (is_water(nx, ny) && wvis[nk] < 0) {
								wvis[nk] = 1;
								wq.push(RMGSymmetry::Point{ nx, ny });
							}
						}
					}
					int const bsz = int(wcells.size());
					for (size_t wk : wcells) {
						water_basin_size[wk] = bsz;
					}
				}
			}
		}

		std::vector<uint8_t> harbor_shore_4(N, 0);
		for (int y = in.LocalY; y < in.LocalY + in.LocalH; ++y) {
			for (int x = in.LocalX; x < in.LocalX + in.LocalW; ++x) {
				size_t const k = idx(x, y);
				if (!is_usable(x, y) || is_blocked(x, y) || out.ParkMask[k] || out.ContainmentMask[k] || out.WallMask[k]
					|| out.SiloApronMask[k] || out.RailReserveMask[k]) {
					continue;
				}
				bool near_canal = false;
				bool near_harbor_6 = false;
				bool near_harbor_4 = false;
				for (int dy = -6; dy <= 6; ++dy) {
					for (int dx = -6; dx <= 6; ++dx) {
						if (!is_water(x + dx, y + dy)) continue;
						int const cheb = std::max(std::abs(dx), std::abs(dy));
						if (water_basin_size[idx(x + dx, y + dy)] >= SUBSTANTIAL_WATER_CELLS) {
							near_harbor_6 = true;
							if (cheb <= 4) near_harbor_4 = true;
						} else if (dx * dx + dy * dy <= 10) {
							near_canal = true;
						}
					}
				}
				if (near_harbor_6) {
					out.HarborReserveMask[k] = 1;
					out.RiverbankMask[k] = 1;
					if (near_harbor_4) harbor_shore_4[k] = 1;
				} else if (near_canal) {
					out.RiverbankMask[k] = 1;
				}
			}
		}

		// Keep one full plot and its copies clear before the avenues divide it into blocks.
		std::vector<RMGSymmetry::Point> plot_connectors;
		auto reserve_plot = [&](int width, int height, bool farm) {
			struct Plot { int x0, y0, w, h, score; };
			Plot best{ -1, -1, width, height, INT32_MIN };
			CellSum const taken_cells(W, H, [&](int x, int y) {
				size_t const k = idx(x, y);
				return(!is_usable(x, y) || is_blocked(x, y) || near_tib(x, y, farm ? 2 : 1) || ramp(k) || out.AirportMask[k] || out.PadTile[k] != Quarantine::PAD_NONE
					|| out.ParkMask[k] || out.ContainmentMask[k] || out.WallMask[k] || out.SiloApronMask[k]
					|| out.RailReserveMask[k] || out.HarborReserveMask[k]);
			});
			int const dims[2][2] = { { width, height }, { height, width } };
			for (int orient = 0; orient < 2; ++orient) {
				int const aw = dims[orient][0];
				int const ah = dims[orient][1];
				for (int y0 = in.LocalY + 2; y0 + ah + 2 <= in.LocalY + in.LocalH; ++y0) {
					for (int x0 = in.LocalX + 2; x0 + aw + 2 <= in.LocalX + in.LocalW; ++x0) {
						if (taken_cells.In(x0, y0, x0 + aw, y0 + ah)) continue;
						struct BoxRect { int x, y, w, h; };
						std::array<BoxRect, 4> boxes;
						bool ok = true;
						for (int c = 0; c < copies && ok; ++c) {
							int rw = 0, rh = 0;
							RMGSymmetry::Point const tp = Transform_Rect_Anchor(x0, y0, aw, ah, center_sum, in.Symmetry, c, rw, rh);
							for (int prev = 0; prev < c; ++prev) {
								int const gx = std::max(0, std::max(boxes[size_t(prev)].x - (tp.X + rw), tp.X - (boxes[size_t(prev)].x + boxes[size_t(prev)].w)));
								int const gy = std::max(0, std::max(boxes[size_t(prev)].y - (tp.Y + rh), tp.Y - (boxes[size_t(prev)].y + boxes[size_t(prev)].h)));
								if (std::max(gx, gy) < 6) { ok = false; break; }
							}
							if (!ok) break;
							// The runway has two clear cells and two more before buildings. A farm needs the latter.
							int const margin = farm ? 2 : 4;
							int const pad_x = tp.X + margin, pad_y = tp.Y + margin, pad_w = rw - 2 * margin, pad_h = rh - 2 * margin;
							for (RMGSymmetry::Point const & st : in.Starts) {
								int const dx = (st.X < pad_x) ? (pad_x - st.X) : (st.X >= pad_x + pad_w ? st.X - (pad_x + pad_w - 1) : 0);
								int const dy = (st.Y < pad_y) ? (pad_y - st.Y) : (st.Y >= pad_y + pad_h ? st.Y - (pad_y + pad_h - 1) : 0);
								if (farm ? std::max(dx, dy) <= 14 : dx * dx + dy * dy < 20 * 20) { ok = false; break; }
							}
							if (!ok) break;
							ok = in_grid(tp.X, tp.Y) && in_grid(tp.X + rw - 1, tp.Y + rh - 1)
								&& taken_cells.In(tp.X, tp.Y, tp.X + rw, tp.Y + rh) == 0;
							boxes[size_t(c)] = BoxRect{ tp.X, tp.Y, rw, rh };
						}
						if (!ok) continue;
						int const acx = x0 + aw / 2;
						int const acy = y0 + ah / 2;
						int const center_dist = std::max(std::abs(acx - cx0), std::abs(acy - cx0));
						int const target_flank = std::min(in.LocalW, in.LocalH) * (farm ? 2 : 1) / (farm ? 5 : 3);
						int const sc = 1000 - std::abs(center_dist - target_flank);
						if (sc > best.score) {
							best = Plot{ x0, y0, aw, ah, sc };
						}
					}
				}
			}
			if (best.x0 >= 0) {
				for (int c = 0; c < copies; ++c) {
					int rw = 0, rh = 0;
					RMGSymmetry::Point const tp = Transform_Rect_Anchor(best.x0, best.y0, best.w, best.h, center_sum, in.Symmetry, c, rw, rh);
					for (int dy = 0; dy < rh; ++dy) {
						for (int dx = 0; dx < rw; ++dx) {
							(farm ? out.FarmMask : out.AirportMask)[idx(tp.X + dx, tp.Y + dy)] = 1;
						}
					}
				}
				RMGSymmetry::Point const conn_cands[4] = {
					{ best.x0 + best.w / 2, best.y0 - 1 },
					{ best.x0 + best.w / 2, best.y0 + best.h },
					{ best.x0 - 1, best.y0 + best.h / 2 },
					{ best.x0 + best.w, best.y0 + best.h / 2 }
				};
				for (RMGSymmetry::Point const & cc : conn_cands) {
					if (is_usable(cc.X, cc.Y) && !is_blocked(cc.X, cc.Y) && !out.AirportMask[idx(cc.X, cc.Y)] && !out.FarmMask[idx(cc.X, cc.Y)]) {
						plot_connectors.push_back(cc);
						break;
					}
				}
			}
			return(best.x0 >= 0);
		};
		if (std::min(in.LocalW, in.LocalH) >= 96) {
			if (in.ReserveAirport && !reserve_plot(36, 28, false)) reserve_plot(32, 25, false);
			if (in.ReserveFarm) reserve_plot(19, 17, true);
		}

		// 2d. Carve Grand Central Park and size-scaled Contested District Parks after reserving plots
		// so 4-way symmetric maps fit both regional airports and district expansion parks without collision.
		int const central_r = (playable_cells >= 200000) ? 11 : (playable_cells >= 100000) ? 9 : (playable_cells >= 45000) ? 7 : 5;
		if (std::min(in.LocalW, in.LocalH) >= 76
			&& min_start_chebyshev(cx0, cx0) >= central_r + base_r + 10
			&& is_usable(cx0, cx0) && !is_blocked(cx0, cx0)
			&& !out.RailReserveMask[idx(cx0, cx0)] && !out.AirportMask[idx(cx0, cx0)] && !out.FarmMask[idx(cx0, cx0)] && !out.ContainmentMask[idx(cx0, cx0)]
			&& !near_tib(cx0, cx0, central_r + 2)) {
			if (mark_park_disk(cx0, cx0, central_r, true) > 0) {
				out.Stats.DistrictParksPlaced += 1;
			}
		}

		if (in.LocalW >= 48 && in.LocalH >= 48) {
			int const want_orbits = Target_District_Park_Orbits(playable_cells);
			int const dp_r = Target_District_Park_Radius(playable_cells);
			std::array<RMGSymmetry::Point, 6> const cand_parks = {{
				{ mid_x + std::max(10, in.LocalW / 5), mid_y - std::max(10, in.LocalH / 5) },
				{ mid_x + std::max(12, in.LocalW / 4), mid_y },
				{ mid_x, mid_y + std::max(12, in.LocalH / 4) },
				{ mid_x + std::max(16, (in.LocalW * 3) / 8), mid_y - std::max(8, in.LocalH / 7) },
				{ mid_x + std::max(8, in.LocalW / 7), mid_y + std::max(16, (in.LocalH * 3) / 8) },
				{ mid_x - std::max(14, in.LocalW / 3), mid_y + std::max(14, in.LocalH / 3) }
			}};
			int placed_orbits = 0;
			for (RMGSymmetry::Point const & cp : cand_parks) {
				if (placed_orbits >= want_orbits) break;
				if (!is_usable(cp.X, cp.Y) || is_blocked(cp.X, cp.Y)) continue;
				size_t const cpk = idx(cp.X, cp.Y);
				if (out.ParkMask[cpk] || out.RailReserveMask[cpk] || out.AirportMask[cpk] || out.FarmMask[cpk] || out.ContainmentMask[cpk] || out.WallMask[cpk]) continue;
				if (min_start_chebyshev(cp.X, cp.Y) < dp_r + base_r + 4) continue;
				if (near_tib(cp.X, cp.Y, dp_r + 2)) continue;
				int const added = mark_park_disk(cp.X, cp.Y, dp_r, true);
				if (added > 0) {
					++placed_orbits;
					std::array<RMGSymmetry::Point, 4> seen_orb;
					int distinct = 0;
					for (int c = 0; c < copies; ++c) {
						RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(cp, center_sum, in.Symmetry, c);
						bool dup = false;
						for (int j = 0; j < distinct; ++j) {
							if (std::max(std::abs(seen_orb[size_t(j)].X - tp.X), std::abs(seen_orb[size_t(j)].Y - tp.Y)) <= dp_r) {
								dup = true;
								break;
							}
						}
						if (!dup && distinct < 4) seen_orb[size_t(distinct++)] = tp;
					}
					out.Stats.DistrictParksPlaced += std::max(1, distinct);
				}
			}
		}

		// 3. Carve symmetric orthogonal arterial 2-cell NRD2 boulevards and 1-cell NRD1 cross streets,
		// respecting RailReserveMask (orthogonal straight crossings only), AirportMask, and HarborReserveMask.
		int const blk = std::clamp(in.BlockSize, 6, 10);
		int const step = blk + 1;

		// Collect symmetric 2-cell boulevard bands: {y0, y0+1} for EW boulevards, {x0, x0+1} for NS boulevards.
		std::vector<int> wide_axes;
		if ((center_sum & 1) == 1 && cx0 >= 0 && cx1 == cx0 + 1) {
			wide_axes.push_back(cx0);
		}
		int const wide_mod = is_giant ? 3 : 2;
		for (int g_idx = 1, d = step; d < std::max(in.LocalW, in.LocalH); d += step, ++g_idx) {
			if ((g_idx % wide_mod) == 0) {
				if (cx0 - d - 1 >= 0) wide_axes.push_back(cx0 - d - 1);
				if (cx1 + d < std::max(W, H) - 1) wide_axes.push_back(cx1 + d);
			}
		}
		std::sort(wide_axes.begin(), wide_axes.end());
		wide_axes.erase(std::unique(wide_axes.begin(), wide_axes.end()), wide_axes.end());

		std::vector<uint8_t> is_wide_band_start(size_t(std::max(W, H) + 2), 0);
		std::vector<uint8_t> is_in_wide_band(size_t(std::max(W, H) + 2), 0);
		for (int a0 : wide_axes) {
			if (a0 >= 0 && a0 + 1 < std::max(W, H)) {
				is_wide_band_start[size_t(a0)] = 1;
				is_in_wide_band[size_t(a0)] = 1;
				is_in_wide_band[size_t(a0 + 1)] = 1;
			}
		}

		// Checks whether cell (x, y) may carry a road running along axis_ew (true = EW along X, false = NS along Y).
		// Inside RailReserveMask, roads may ONLY traverse straight orthogonally across a straight rail cell (rail_mask 2 or 3)
		// and never inside a wide intersection box.
		auto can_road_cell = [&](int x, int y, bool axis_ew) -> bool {
			if (!is_usable(x, y) || is_blocked(x, y)) return(false);
			size_t const k = idx(x, y);
			if (tib_mask[k] != 0 || out.ParkMask[k] || out.ContainmentMask[k] || out.WallMask[k]
				|| out.SiloApronMask[k] || out.AirportMask[k] || out.FarmMask[k] || harbor_shore_4[k]
				|| out.PadTile[k] != Quarantine::PAD_NONE || out.QuarantineZone[k] == 3) {
				return(false);
			}
			if (!out.RailReserveMask[k]) {
				return(true);
			}
			if (axis_ew) {
				// EW road across RailReserveMask: must cross a straight NS rail cell (rail_mask == 3) within +/-2 in X,
				// with zero non-NS rail cells along that 5-cell horizontal span.
				bool found_ns_rail = false;
				for (int dx = -2; dx <= 2; ++dx) {
					if (!in_grid(x + dx, y)) return(false);
					uint8_t const rm = rail_mask[idx(x + dx, y)];
					if (rm == 3) found_ns_rail = true;
					else if (rm != 0) return(false);
				}
				return(found_ns_rail);
			}
			// NS road across RailReserveMask: must cross a straight EW rail cell (rail_mask == 2) within +/-2 in Y.
			bool found_ew_rail = false;
			for (int dy = -2; dy <= 2; ++dy) {
				if (!in_grid(x, y + dy)) return(false);
				uint8_t const rm = rail_mask[idx(x, y + dy)];
				if (rm == 2) found_ew_rail = true;
				else if (rm != 0) return(false);
			}
			return(found_ew_rail);
		};

		auto clear_riverbank_under_road = [&](size_t tk) {
			if (!out.HarborReserveMask[tk]) {
				out.RiverbankMask[tk] = 0;
			}
		};

		// Track intact 1x2 EW and 2x1 NS wide boulevard pairs so NRD2 never stamps a torn half-lane.
		std::vector<uint8_t> wide_ew_pair(N, 0);	// 1 at top cell (x, y0) of intact 1x2 EW slice
		std::vector<uint8_t> wide_ns_pair(N, 0);	// 1 at left cell (x0, y) of intact 2x1 NS slice

		auto stamp_wide_ew_slice = [&](int x, int y0) {
			if (!can_road_cell(x, y0, true) || !can_road_cell(x, y0 + 1, true)) return;
			for (int c = 0; c < copies; ++c) {
				int rw = 0, rh = 0;
				RMGSymmetry::Point const tp = Transform_Rect_Anchor(x, y0, 1, 2, center_sum, in.Symmetry, c, rw, rh);
				bool const copy_ew = (rw == 1 && rh == 2);
				if (!can_road_cell(tp.X, tp.Y, copy_ew)) return;
				if (!can_road_cell(tp.X + (copy_ew ? 0 : 1), tp.Y + (copy_ew ? 1 : 0), copy_ew)) return;
			}
			for (int c = 0; c < copies; ++c) {
				int rw = 0, rh = 0;
				RMGSymmetry::Point const tp = Transform_Rect_Anchor(x, y0, 1, 2, center_sum, in.Symmetry, c, rw, rh);
				if (rw == 1 && rh == 2) {
					wide_ew_pair[idx(tp.X, tp.Y)] = 1;
					out.AvenueMask[idx(tp.X, tp.Y)] = 1;
					out.AvenueMask[idx(tp.X, tp.Y + 1)] = 1;
					clear_riverbank_under_road(idx(tp.X, tp.Y));
					clear_riverbank_under_road(idx(tp.X, tp.Y + 1));
				} else {
					wide_ns_pair[idx(tp.X, tp.Y)] = 1;
					out.AvenueMask[idx(tp.X, tp.Y)] = 1;
					out.AvenueMask[idx(tp.X + 1, tp.Y)] = 1;
					clear_riverbank_under_road(idx(tp.X, tp.Y));
					clear_riverbank_under_road(idx(tp.X + 1, tp.Y));
				}
			}
		};

		auto stamp_wide_ns_slice = [&](int x0, int y) {
			if (!can_road_cell(x0, y, false) || !can_road_cell(x0 + 1, y, false)) return;
			for (int c = 0; c < copies; ++c) {
				int rw = 0, rh = 0;
				RMGSymmetry::Point const tp = Transform_Rect_Anchor(x0, y, 2, 1, center_sum, in.Symmetry, c, rw, rh);
				bool const copy_ew = (rw == 1 && rh == 2);
				if (!can_road_cell(tp.X, tp.Y, copy_ew)) return;
				if (!can_road_cell(tp.X + (copy_ew ? 0 : 1), tp.Y + (copy_ew ? 1 : 0), copy_ew)) return;
			}
			for (int c = 0; c < copies; ++c) {
				int rw = 0, rh = 0;
				RMGSymmetry::Point const tp = Transform_Rect_Anchor(x0, y, 2, 1, center_sum, in.Symmetry, c, rw, rh);
				if (rw == 2 && rh == 1) {
					wide_ns_pair[idx(tp.X, tp.Y)] = 1;
					out.AvenueMask[idx(tp.X, tp.Y)] = 1;
					out.AvenueMask[idx(tp.X + 1, tp.Y)] = 1;
					clear_riverbank_under_road(idx(tp.X, tp.Y));
					clear_riverbank_under_road(idx(tp.X + 1, tp.Y));
				} else {
					wide_ew_pair[idx(tp.X, tp.Y)] = 1;
					out.AvenueMask[idx(tp.X, tp.Y)] = 1;
					out.AvenueMask[idx(tp.X, tp.Y + 1)] = 1;
					clear_riverbank_under_road(idx(tp.X, tp.Y));
					clear_riverbank_under_road(idx(tp.X, tp.Y + 1));
				}
			}
		};

		auto stamp_narrow_ave = [&](int x, int y, bool axis_ew) {
			if (!can_road_cell(x, y, axis_ew)) return;
			for (int c = 0; c < copies; ++c) {
				RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{ x, y }, center_sum, in.Symmetry, c);
				bool const copy_ew = Swaps_Axes(in.Symmetry, c) ? !axis_ew : axis_ew;
				if (!can_road_cell(tp.X, tp.Y, copy_ew)) return;
			}
			for (int c = 0; c < copies; ++c) {
				RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{ x, y }, center_sum, in.Symmetry, c);
				size_t const tk = idx(tp.X, tp.Y);
				out.AvenueMask[tk] = 1;
				clear_riverbank_under_road(tk);
			}
		};

		// Stamp all 2-cell NRD2 wide arterial boulevards first.
		for (int a0 : wide_axes) {
			if (a0 >= in.LocalY && a0 + 1 < in.LocalY + in.LocalH) {
				for (int x = in.LocalX; x < in.LocalX + in.LocalW; ++x) {
					stamp_wide_ew_slice(x, a0);
				}
			}
			if (a0 >= in.LocalX && a0 + 1 < in.LocalX + in.LocalW) {
				for (int y = in.LocalY; y < in.LocalY + in.LocalH; ++y) {
					stamp_wide_ns_slice(a0, y);
				}
			}
		}
		// Stamp 2x2 wide intersection boxes where crossing wide EW and NS arms meet outside RailReserveMask.
		for (int y0 : wide_axes) {
			if (y0 < in.LocalY || y0 + 1 >= in.LocalY + in.LocalH) continue;
			for (int x0 : wide_axes) {
				if (x0 < in.LocalX || x0 + 1 >= in.LocalX + in.LocalW) continue;
				bool box_ok = true;
				for (int dy = 0; dy < 2 && box_ok; ++dy) {
					for (int dx = 0; dx < 2; ++dx) {
						size_t const bk = idx(x0 + dx, y0 + dy);
						if (!is_usable(x0 + dx, y0 + dy) || is_blocked(x0 + dx, y0 + dy) || tib_mask[bk] != 0
							|| out.ParkMask[bk] || out.ContainmentMask[bk] || out.WallMask[bk] || out.SiloApronMask[bk]
							|| out.AirportMask[bk] || out.FarmMask[bk] || out.RailReserveMask[bk] || harbor_shore_4[bk]
							|| out.PadTile[bk] != Quarantine::PAD_NONE || out.QuarantineZone[bk] == 3) {
							box_ok = false; break;
						}
					}
				}
				if (!box_ok) continue;
				bool const has_ew = (x0 > 0 && wide_ew_pair[idx(x0 - 1, y0)]) || (x0 + 2 < W && wide_ew_pair[idx(x0 + 2, y0)]);
				bool const has_ns = (y0 > 0 && wide_ns_pair[idx(x0, y0 - 1)]) || (y0 + 2 < H && wide_ns_pair[idx(x0, y0 + 2)]);
				if (has_ew || has_ns) {
					for (int dy = 0; dy < 2; ++dy) {
						for (int dx = 0; dx < 2; ++dx) {
							out.AvenueMask[idx(x0 + dx, y0 + dy)] = 1;
							clear_riverbank_under_road(idx(x0 + dx, y0 + dy));
						}
					}
				}
			}
		}

		// If center_sum is even (cx0 == cx1), stamp the 1-cell central cross street as NRD1.
		if (cx0 == cx1) {
			for (int x = in.LocalX; x < in.LocalX + in.LocalW; ++x) stamp_narrow_ave(x, cx0, true);
			for (int y = in.LocalY; y < in.LocalY + in.LocalH; ++y) stamp_narrow_ave(cx0, y, false);
		}

		// Stamp remaining 1-cell NRD1 grid cross streets on non-wide intervals.
		for (int g_idx = 1, d = step; d < std::max(in.LocalW, in.LocalH); d += step, ++g_idx) {
			if ((g_idx % wide_mod) == 0) continue;
			for (int t = in.LocalX; t < in.LocalX + in.LocalW; ++t) {
				if (cx0 - d >= 0 && !is_in_wide_band[size_t(cx0 - d)]) stamp_narrow_ave(t, cx0 - d, true);
				if (cx1 + d < H && !is_in_wide_band[size_t(cx1 + d)]) stamp_narrow_ave(t, cx1 + d, true);
			}
			for (int t = in.LocalY; t < in.LocalY + in.LocalH; ++t) {
				if (cx0 - d >= 0 && !is_in_wide_band[size_t(cx0 - d)]) stamp_narrow_ave(cx0 - d, t, false);
				if (cx1 + d < W && !is_in_wide_band[size_t(cx1 + d)]) stamp_narrow_ave(cx1 + d, t, false);
			}
		}

		// Pre-mark LHT crossing corners of grid NRD2/NRD1 rail crossings so carve_corridor never blocks TKYXNG gates.
		std::vector<uint8_t> pre_xing_corners(N, 0);
		if (any_rail) {
			auto mark_pre_corner = [&](int cx, int cy) {
				if (in_grid(cx, cy)) pre_xing_corners[idx(cx, cy)] = 1;
			};
			for (int y = 0; y < H; ++y) {
				for (int x = 0; x < W; ++x) {
					size_t const k = idx(x, y);
					if (rail_mask[k] == 3 && wide_ew_pair[k] && y + 1 < H && rail_mask[idx(x, y + 1)] == 3) {
						mark_pre_corner(x - 1, y - 1);
						mark_pre_corner(x + 1, y - 1);
						mark_pre_corner(x - 1, y + 2);
						mark_pre_corner(x + 1, y + 2);
					} else if (rail_mask[k] == 2 && wide_ns_pair[k] && x + 1 < W && rail_mask[idx(x + 1, y)] == 2) {
						mark_pre_corner(x - 1, y - 1);
						mark_pre_corner(x + 2, y - 1);
						mark_pre_corner(x - 1, y + 1);
						mark_pre_corner(x + 2, y + 1);
					} else if (out.AvenueMask[k] && rail_mask[k] >= 2
						&& !wide_ew_pair[k] && !(y > 0 && wide_ew_pair[idx(x, y - 1)])
						&& !wide_ns_pair[k] && !(x > 0 && wide_ns_pair[idx(x - 1, y)])) {
						mark_pre_corner(x - 1, y - 1);
						mark_pre_corner(x + 1, y - 1);
						mark_pre_corner(x - 1, y + 1);
						mark_pre_corner(x + 1, y + 1);
					}
				}
			}
		}

		// Guarantee an arterial connector from every Start Park rim, Containment Gate, and Airport Reserve pad to the avenue network.
		auto stamp_corridor_ave = [&](int x, int y, bool axis_ew) {
			if (!in_grid(x, y) || pre_xing_corners[idx(x, y)]) return;
			for (int c = 1; c < copies; ++c) {
				RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{ x, y }, center_sum, in.Symmetry, c);
				if (!in_grid(tp.X, tp.Y) || pre_xing_corners[idx(tp.X, tp.Y)]) return;
			}
			stamp_narrow_ave(x, y, axis_ew);
		};
		auto carve_corridor = [&](RMGSymmetry::Point a, RMGSymmetry::Point b, bool stop_on_ave) {
			int x = a.X, y = a.Y;
			while (x != b.X) {
				bool const already = in_grid(x, y) && out.AvenueMask[idx(x, y)] != 0;
				if (!already && (!in_grid(x, y) || !is_in_wide_band[size_t(y)])) {
					stamp_corridor_ave(x, y, true);
				}
				if (stop_on_ave && !(x == a.X && y == a.Y) && already) {
					return;
				}
				x += (b.X > x) ? 1 : -1;
			}
			while (y != b.Y) {
				bool const already = in_grid(x, y) && out.AvenueMask[idx(x, y)] != 0;
				if (!already && (!in_grid(x, y) || !is_in_wide_band[size_t(x)])) {
					stamp_corridor_ave(x, y, false);
				}
				if (stop_on_ave && already) {
					return;
				}
				y += (b.Y > y) ? 1 : -1;
			}
			if (in_grid(x, y) && !out.AvenueMask[idx(x, y)] && !is_in_wide_band[size_t(x)] && !is_in_wide_band[size_t(y)]) {
				stamp_corridor_ave(x, y, true);
			}
		};
		for (RMGSymmetry::Point const & s : in.Starts) {
			carve_corridor(s, RMGSymmetry::Point{ cx0, cx0 }, true);
		}
		for (RMGSymmetry::Point const & gc : gate_connectors) {
			carve_corridor(gc, RMGSymmetry::Point{ cx0, cx0 }, true);
		}
		for (RMGSymmetry::Point const & ac : plot_connectors) {
			carve_corridor(ac, RMGSymmetry::Point{ cx0, cx0 }, true);
		}

		// Apply exclusions to every transformed cell before grouping lanes into indivisible pieces.
		for (size_t k = 0; k < N; ++k) {
			if (tib_mask[k] || out.PadTile[k] != Quarantine::PAD_NONE || out.SetbackMask[k]) out.AvenueMask[k] = 0;
		}

		// Prune tiny orphan AvenueMask fragments (< 6 cells not touching a Park, Gate, or Airport pad)
		// and prevent orthogonal branch stubs inside RailReserveMask so grade crossings stay pure straights.
		if (any_rail) {
			for (int y = in.LocalY; y < in.LocalY + in.LocalH; ++y) {
				for (int x = in.LocalX; x < in.LocalX + in.LocalW; ++x) {
					size_t const k = idx(x, y);
					if (!out.AvenueMask[k] || !out.RailReserveMask[k]) continue;
					bool const ew_cross = can_road_cell(x, y, true);
					bool const ns_cross = can_road_cell(x, y, false);
					if (!ew_cross && !ns_cross) {
						out.AvenueMask[k] = 0;
						wide_ew_pair[k] = 0;
						wide_ns_pair[k] = 0;
					}
				}
			}
		}
		{
			std::vector<int> rvis(N, -1);
			std::vector<size_t> rcomp;
			for (int y = in.LocalY; y < in.LocalY + in.LocalH; ++y) {
				for (int x = in.LocalX; x < in.LocalX + in.LocalW; ++x) {
					size_t const k0 = idx(x, y);
					if (!out.AvenueMask[k0] || rvis[k0] >= 0) continue;
					rcomp.clear();
					bool touches_anchor = false;
					std::queue<RMGSymmetry::Point> rq;
					rvis[k0] = 1;
					rq.push(RMGSymmetry::Point{ x, y });
					while (!rq.empty()) {
						RMGSymmetry::Point const cur = rq.front(); rq.pop();
						rcomp.push_back(idx(cur.X, cur.Y));
						static int const RDX[4] = { 1, -1, 0, 0 };
						static int const RDY[4] = { 0, 0, 1, -1 };
						for (int d = 0; d < 4; ++d) {
							int const nx = cur.X + RDX[d], ny = cur.Y + RDY[d];
							if (!in_grid(nx, ny)) continue;
							size_t const nk = idx(nx, ny);
							if (out.ParkMask[nk] || out.GateMask[nk] || out.AirportMask[nk] || out.FarmMask[nk]) touches_anchor = true;
							if (out.AvenueMask[nk] && rvis[nk] < 0) {
								rvis[nk] = 1;
								rq.push(RMGSymmetry::Point{ nx, ny });
							}
						}
					}
					if (int(rcomp.size()) < 6 && !touches_anchor) {
						for (size_t rk : rcomp) {
							out.AvenueMask[rk] = 0;
							wide_ew_pair[rk] = 0;
							wide_ns_pair[rk] = 0;
						}
					}
				}
			}
		}

		// Compose AvenueMask into exact multi-cell NRD2 (Kind=2) and 1x1 NRD1 (Kind=1) tiles.
		// Step 3a: 2x2 wide intersection boxes (x0 in wide_axes, y0 in wide_axes) are pairwise disjoint from each other
		// and are the ONLY places where EW wide bands and NS wide bands intersect.
		// When a 2x2 box touches RailReserveMask or lacks all 4 cells, preserve an intact 2-lane NRD2 straight
		// corridor/approach or step back cleanly instead of collapsing into four glitched 1x1 NRD1 tiles.
		std::vector<uint8_t> in_wide_junction_box(N, 0);
		for (int y0 : wide_axes) {
			if (y0 < 0 || y0 + 1 >= H) continue;
			for (int x0 : wide_axes) {
				if (x0 < 0 || x0 + 1 >= W) continue;
				for (int dy = 0; dy < 2; ++dy) {
					for (int dx = 0; dx < 2; ++dx) {
						in_wide_junction_box[idx(x0 + dx, y0 + dy)] = 1;
					}
				}
				auto clear_box_cell = [&](int cx, int cy) {
					size_t const ck = idx(cx, cy);
					out.AvenueMask[ck] = 0;
					wide_ew_pair[ck] = 0;
					wide_ns_pair[ck] = 0;
				};
				auto clear_whole_box = [&]() {
					for (int dy = 0; dy < 2; ++dy) {
						for (int dx = 0; dx < 2; ++dx) {
							clear_box_cell(x0 + dx, y0 + dy);
						}
					}
				};
				bool const touches_rail = out.RailReserveMask[idx(x0, y0)] || out.RailReserveMask[idx(x0 + 1, y0)]
					|| out.RailReserveMask[idx(x0, y0 + 1)] || out.RailReserveMask[idx(x0 + 1, y0 + 1)];
				bool const all4 = out.AvenueMask[idx(x0, y0)] && out.AvenueMask[idx(x0 + 1, y0)]
					&& out.AvenueMask[idx(x0, y0 + 1)] && out.AvenueMask[idx(x0 + 1, y0 + 1)];

				if (all4 && !touches_rail) {
					auto has_ew_arm = [&](int ax) {
						return(ax >= 0 && ax < W && out.AvenueMask[idx(ax, y0)] && out.AvenueMask[idx(ax, y0 + 1)]);
					};
					auto has_ns_arm = [&](int ay) {
						return(ay >= 0 && ay < H && out.AvenueMask[idx(x0, ay)] && out.AvenueMask[idx(x0 + 1, ay)]);
					};
					unsigned open = 0;
					if (has_ns_arm(y0 - 1)) open |= RoadDetail::BIT_N;
					if (has_ew_arm(x0 + 2)) open |= RoadDetail::BIT_E;
					if (has_ns_arm(y0 + 2)) open |= RoadDetail::BIT_S;
					if (has_ew_arm(x0 - 1)) open |= RoadDetail::BIT_W;
					if (open == 0) {
						clear_whole_box();
						continue;
					}

					int const piece = RoadDetail::Piece_For(open);
					if (piece == 0) {
						// Pure EW straight through the 2x2 box -> two 1x2 EW straight pieces.
						for (int dx = 0; dx < 2; ++dx) {
							out.RoadTiles[idx(x0 + dx, y0)]     = RoadTileStamp{ 2, 0, 0 };
							out.RoadTiles[idx(x0 + dx, y0 + 1)] = RoadTileStamp{ 2, 0, 1 };
						}
					} else if (piece == 1) {
						// Pure NS straight through the 2x2 box -> two 2x1 NS straight pieces.
						for (int dy = 0; dy < 2; ++dy) {
							out.RoadTiles[idx(x0, y0 + dy)]     = RoadTileStamp{ 2, 1, 0 };
							out.RoadTiles[idx(x0 + 1, y0 + dy)] = RoadTileStamp{ 2, 1, 1 };
						}
					} else if (piece >= 2 && piece <= 14) {
						for (int dy = 0; dy < 2; ++dy) {
							for (int dx = 0; dx < 2; ++dx) {
								out.RoadTiles[idx(x0 + dx, y0 + dy)] = RoadTileStamp{ 2, uint8_t(piece), uint8_t(dy * 2 + dx) };
							}
						}
						if (piece >= 6 && piece <= 10) {
							++out.Stats.RoadJunctionPieces;
						}
					}
					continue;
				}

				bool const ew0 = wide_ew_pair[idx(x0, y0)] && out.AvenueMask[idx(x0, y0)] && out.AvenueMask[idx(x0, y0 + 1)];
				bool const ew1 = wide_ew_pair[idx(x0 + 1, y0)] && out.AvenueMask[idx(x0 + 1, y0)] && out.AvenueMask[idx(x0 + 1, y0 + 1)];
				bool const ns0 = wide_ns_pair[idx(x0, y0)] && out.AvenueMask[idx(x0, y0)] && out.AvenueMask[idx(x0 + 1, y0)];
				bool const ns1 = wide_ns_pair[idx(x0, y0 + 1)] && out.AvenueMask[idx(x0, y0 + 1)] && out.AvenueMask[idx(x0 + 1, y0 + 1)];

				bool const full_ew = ew0 && ew1;
				bool const full_ns = ns0 && ns1;
				if (full_ew && !full_ns) {
					wide_ns_pair[idx(x0, y0)] = 0;
					wide_ns_pair[idx(x0, y0 + 1)] = 0;
					for (int dx = 0; dx < 2; ++dx) {
						out.RoadTiles[idx(x0 + dx, y0)]     = RoadTileStamp{ 2, 0, 0 };
						out.RoadTiles[idx(x0 + dx, y0 + 1)] = RoadTileStamp{ 2, 0, 1 };
					}
				} else if (full_ns && !full_ew) {
					wide_ew_pair[idx(x0, y0)] = 0;
					wide_ew_pair[idx(x0 + 1, y0)] = 0;
					for (int dy = 0; dy < 2; ++dy) {
						out.RoadTiles[idx(x0, y0 + dy)]     = RoadTileStamp{ 2, 1, 0 };
						out.RoadTiles[idx(x0 + 1, y0 + dy)] = RoadTileStamp{ 2, 1, 1 };
					}
				} else if (!ns0 && !ns1 && (ew0 != ew1)) {
					int const keep_dx = ew0 ? 0 : 1;
					int const drop_dx = 1 - keep_dx;
					int const adj_x = ew0 ? (x0 - 1) : (x0 + 2);
					bool const connected = adj_x >= 0 && adj_x < W && wide_ew_pair[idx(adj_x, y0)]
						&& out.AvenueMask[idx(adj_x, y0)] && out.AvenueMask[idx(adj_x, y0 + 1)];
					if (connected) {
						clear_box_cell(x0 + drop_dx, y0);
						clear_box_cell(x0 + drop_dx, y0 + 1);
						out.RoadTiles[idx(x0 + keep_dx, y0)]     = RoadTileStamp{ 2, 0, 0 };
						out.RoadTiles[idx(x0 + keep_dx, y0 + 1)] = RoadTileStamp{ 2, 0, 1 };
					} else {
						clear_whole_box();
					}
				} else if (!ew0 && !ew1 && (ns0 != ns1)) {
					int const keep_dy = ns0 ? 0 : 1;
					int const drop_dy = 1 - keep_dy;
					int const adj_y = ns0 ? (y0 - 1) : (y0 + 2);
					bool const connected = adj_y >= 0 && adj_y < H && wide_ns_pair[idx(x0, adj_y)]
						&& out.AvenueMask[idx(x0, adj_y)] && out.AvenueMask[idx(x0 + 1, adj_y)];
					if (connected) {
						clear_box_cell(x0, y0 + drop_dy);
						clear_box_cell(x0 + 1, y0 + drop_dy);
						out.RoadTiles[idx(x0, y0 + keep_dy)]     = RoadTileStamp{ 2, 1, 0 };
						out.RoadTiles[idx(x0 + 1, y0 + keep_dy)] = RoadTileStamp{ 2, 1, 1 };
					} else {
						clear_whole_box();
					}
				} else {
					clear_whole_box();
				}
			}
		}

		// Step 3b: Stamp 1x2 EW straight NRD2 slices outside wide junction boxes.
		for (int y0 : wide_axes) {
			if (y0 < 0 || y0 + 1 >= H) continue;
			for (int x = 0; x < W; ++x) {
				if (in_wide_junction_box[idx(x, y0)] || in_wide_junction_box[idx(x, y0 + 1)]) continue;
				if (!wide_ew_pair[idx(x, y0)]) continue;
				if (!out.AvenueMask[idx(x, y0)] || !out.AvenueMask[idx(x, y0 + 1)]) continue;
				if (out.RoadTiles[idx(x, y0)].Kind != 0 || out.RoadTiles[idx(x, y0 + 1)].Kind != 0) continue;
				out.RoadTiles[idx(x, y0)]     = RoadTileStamp{ 2, 0, 0 };
				out.RoadTiles[idx(x, y0 + 1)] = RoadTileStamp{ 2, 0, 1 };
			}
		}

		// Step 3c: Stamp 2x1 NS straight NRD2 slices outside wide junction boxes.
		for (int x0 : wide_axes) {
			if (x0 < 0 || x0 + 1 >= W) continue;
			for (int y = 0; y < H; ++y) {
				if (in_wide_junction_box[idx(x0, y)] || in_wide_junction_box[idx(x0 + 1, y)]) continue;
				if (!wide_ns_pair[idx(x0, y)]) continue;
				if (!out.AvenueMask[idx(x0, y)] || !out.AvenueMask[idx(x0 + 1, y)]) continue;
				if (out.RoadTiles[idx(x0, y)].Kind != 0 || out.RoadTiles[idx(x0 + 1, y)].Kind != 0) continue;
				out.RoadTiles[idx(x0, y)]     = RoadTileStamp{ 2, 1, 0 };
				out.RoadTiles[idx(x0 + 1, y)] = RoadTileStamp{ 2, 1, 1 };
			}
		}

		// Step 3d: Stamp 1x1 NRD1 pieces on all remaining AvenueMask cells.
		auto is_mouth_target = [&](int mx, int my) {
			if (!in_grid(mx, my)) return(false);
			size_t const mk = idx(mx, my);
			return(out.ParkMask[mk] != 0 || out.GateMask[mk] != 0 || out.AirportMask[mk] || out.FarmMask[mk] != 0 || out.HarborReserveMask[mk] != 0);
		};
		for (int y = 0; y < H; ++y) {
			for (int x = 0; x < W; ++x) {
				size_t const k = idx(x, y);
				if (!out.AvenueMask[k] || out.RoadTiles[k].Kind != 0) continue;

				unsigned open = 0;
				if (rail_mask[k] == 2) {
					open = RoadDetail::BIT_N | RoadDetail::BIT_S;
				} else if (rail_mask[k] == 3) {
					open = RoadDetail::BIT_E | RoadDetail::BIT_W;
				} else if (out.RailReserveMask[k]) {
					if (can_road_cell(x, y, true)) open = RoadDetail::BIT_E | RoadDetail::BIT_W;
					else if (can_road_cell(x, y, false)) open = RoadDetail::BIT_N | RoadDetail::BIT_S;
				}
				if (open == 0) {
					if (in_grid(x, y - 1) && out.AvenueMask[idx(x, y - 1)]) open |= RoadDetail::BIT_N;
					if (in_grid(x + 1, y) && out.AvenueMask[idx(x + 1, y)]) open |= RoadDetail::BIT_E;
					if (in_grid(x, y + 1) && out.AvenueMask[idx(x, y + 1)]) open |= RoadDetail::BIT_S;
					if (in_grid(x - 1, y) && out.AvenueMask[idx(x - 1, y)]) open |= RoadDetail::BIT_W;

					// Keep park / gate / airport / harbor approach mouths and NRD2 T-joins straight rather than cul-de-sac caps.
					if (open == RoadDetail::BIT_N && is_mouth_target(x, y + 1)) open |= RoadDetail::BIT_S;
					else if (open == RoadDetail::BIT_S && is_mouth_target(x, y - 1)) open |= RoadDetail::BIT_N;
					else if (open == RoadDetail::BIT_E && is_mouth_target(x - 1, y)) open |= RoadDetail::BIT_W;
					else if (open == RoadDetail::BIT_W && is_mouth_target(x + 1, y)) open |= RoadDetail::BIT_E;
				}
				int const piece = RoadDetail::Piece_For(open);
				if (piece < 0) {
					out.AvenueMask[k] = 0;
					continue;
				}
				out.RoadTiles[k] = RoadTileStamp{ 1, uint8_t(piece), 0 };
				if (piece >= 6 && piece <= 10) {
					++out.Stats.RoadJunctionPieces;
				}
			}
		}

		// Step 3e: Reserve all 4 LHT crossing corners where NRD2/NRD1 crosses straight planned rail
		// so Wave 2 rmgroadside.cpp achieves 100% clean two-sided TKYXNG gates.
		if (any_rail) {
			auto mark_corner = [&](int cx, int cy) {
				if (!in_grid(cx, cy)) return;
				size_t const ck = idx(cx, cy);
				if (out.AvenueMask[ck] || rail_mask[ck] != 0) return;
				out.CrossingCornerMask[ck] = 1;
				out.RailReserveMask[ck] = 1;
				out.WallMask[ck] = 0;
			};
			for (int y = 0; y < H; ++y) {
				for (int x = 0; x < W; ++x) {
					size_t const k = idx(x, y);
					if (!out.AvenueMask[k] || rail_mask[k] < 2) continue;
					RoadTileStamp const rt = out.RoadTiles[k];
					if (rt.Kind == 2 && rt.SubTile == 0) {
						if (rt.Piece == 0 && rail_mask[k] == 3) {
							mark_corner(x - 1, y - 1);
							mark_corner(x + 1, y - 1);
							mark_corner(x - 1, y + 2);
							mark_corner(x + 1, y + 2);
						} else if (rt.Piece == 1 && rail_mask[k] == 2) {
							mark_corner(x - 1, y - 1);
							mark_corner(x + 2, y - 1);
							mark_corner(x - 1, y + 1);
							mark_corner(x + 2, y + 1);
						}
					} else if (rt.Kind == 1) {
						if ((rt.Piece == 0 && rail_mask[k] == 3) || (rt.Piece == 1 && rail_mask[k] == 2)) {
							mark_corner(x - 1, y - 1);
							mark_corner(x + 1, y - 1);
							mark_corner(x - 1, y + 1);
							mark_corner(x + 1, y + 1);
						}
					}
				}
			}
		}

		// Carve symmetric building-free Civic / Industrial Tech Plazas (5x5 roadside squares) at ward intersections
		// so GAOLLW (4x4 + rollout), CAMACH (3x3), and CAHOSP (4x4) have dedicated urban plazas outside Park lawns.
		for (int d = step * 2; d < std::min(in.LocalW, in.LocalH) / 2; d += step * 2) {
			std::array<RMGSymmetry::Point, 2> const plaza_origins = {{
				{ cx1 + 1, cx1 + d + 2 },
				{ cx1 + d + 2, cx1 + 1 }
			}};
			for (RMGSymmetry::Point const & po : plaza_origins) {
				if (min_start_chebyshev(po.X + 2, po.Y + 2) < 22) continue;
				std::vector<size_t> cells;
				bool ok = true;
				for (int dy = 0; dy < 5 && ok; ++dy) {
					for (int dx = 0; dx < 5 && ok; ++dx) {
						for (int c = 0; c < copies; ++c) {
							auto const tp = RMGSymmetry::Transform_Cell({po.X + dx, po.Y + dy}, center_sum, in.Symmetry, c);
							if (!is_usable(tp.X, tp.Y) || is_blocked(tp.X, tp.Y)) { ok = false; break; }
							size_t const k = idx(tp.X, tp.Y);
							if (tib_mask[k] || out.ParkMask[k] || out.AvenueMask[k] || out.ContainmentMask[k]
								|| out.WallMask[k] || out.SiloApronMask[k] || out.RailReserveMask[k] || out.AirportMask[k] || out.FarmMask[k]
								|| out.HarborReserveMask[k] || out.PadTile[k] != Quarantine::PAD_NONE || out.QuarantineZone[k] == 3) {
								ok = false;
								break;
							}
							cells.push_back(k);
						}
					}
				}
				if (ok) {
					for (size_t k : cells) out.PlazaMask[k] = 1;
				}
			}
		}

		// Connectivity safeguard on WallMask: if any wall ring pinched between water/cliffs would sever start-to-start reachability,
		// drop WallMask while keeping ContainmentMask & SiloApronMask intact.
		if (any_tiberium && in.Starts.size() > 1) {
			std::vector<uint8_t> seen(N, 0);
			std::queue<RMGSymmetry::Point> q;
			RMGSymmetry::Point const s0 = in.Starts[0];
			if (in_grid(s0.X, s0.Y) && !out.WallMask[idx(s0.X, s0.Y)]) {
				seen[idx(s0.X, s0.Y)] = 1;
				q.push(s0);
			}
			while (!q.empty()) {
				RMGSymmetry::Point const cur = q.front(); q.pop();
				static int const DX[4] = { 1, -1, 0, 0 };
				static int const DY[4] = { 0, 0, 1, -1 };
				for (int d = 0; d < 4; ++d) {
					int const nx = cur.X + DX[d], ny = cur.Y + DY[d];
					if (!in_grid(nx, ny)) continue;
					size_t const nk = idx(nx, ny);
					if (seen[nk] || !can_step(idx(cur.X, cur.Y), nx, ny) || out.WallMask[nk]) continue;
					seen[nk] = 1;
					q.push(RMGSymmetry::Point{ nx, ny });
				}
			}
			bool all_reached = true;
			for (size_t i = 1; i < in.Starts.size(); ++i) {
				if (!in_grid(in.Starts[i].X, in.Starts[i].Y) || !seen[idx(in.Starts[i].X, in.Starts[i].Y)]) {
					all_reached = false;
					break;
				}
			}
			if (!all_reached) {
				std::fill(out.WallMask.begin(), out.WallMask.end(), 0);
			}
		}

		// Step 3f: Reserve deterministic trackside station and yard/depot lots using Same-Side Paired Mirroring
		// (S on +Y of every E-W copy, E on +X of every N-S copy) with >= RAIL_LOT_START_CLEAR clearance from starts.
		if (any_rail) {
			// Group connected rail cells (and their symmetric orbit copies) into corridor components
			// so dual-corridor Large/Giant maps reserve >= 1 station lot per corridor.
			std::vector<int> rail_comp(N, -1);
			int comp_count = 0;
			for (int y = 0; y < H; ++y) {
				for (int x = 0; x < W; ++x) {
					size_t const k0 = idx(x, y);
					if (rail_mask[k0] == 0 || rail_comp[k0] >= 0) continue;
					int const cid = comp_count++;
					std::queue<RMGSymmetry::Point> rq;
					auto enqueue_orbit = [&](int px, int py) {
						for (int c = 0; c < copies; ++c) {
							RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{ px, py }, center_sum, in.Symmetry, c);
							if (!in_grid(tp.X, tp.Y)) continue;
							size_t const tk = idx(tp.X, tp.Y);
							if (rail_mask[tk] != 0 && rail_comp[tk] < 0) {
								rail_comp[tk] = cid;
								rq.push(tp);
							}
						}
					};
					enqueue_orbit(x, y);
					while (!rq.empty()) {
						RMGSymmetry::Point const cur = rq.front();
						rq.pop();
						for (int dy = -2; dy <= 2; ++dy) {
							for (int dx = -2; dx <= 2; ++dx) {
								if (dx == 0 && dy == 0) continue;
								int const nx = cur.X + dx, ny = cur.Y + dy;
								if (!in_grid(nx, ny)) continue;
								size_t const nk = idx(nx, ny);
								if (rail_mask[nk] != 0 && rail_comp[nk] < 0) {
									enqueue_orbit(nx, ny);
								}
							}
						}
					}
				}
			}

			struct LotOrbitCand
			{
				int TrackX = 0;
				int TrackY = 0;
				bool IsEW = true;
				int CompId = 0;
				int Score = 0;
				std::array<RailLot, 4> Lots;
				int LotCount = 0;
			};
			auto seg_less = [](int ax, int ay, bool aew, int bx, int by, bool bew) {
				if (ay != by) return ay < by;
				if (ax != bx) return ax < bx;
				return aew && !bew;
			};

			auto collect_lot_cands = [&](RailLotKind kind, int len, int depth, int apron) -> std::vector<LotOrbitCand> {
				std::vector<LotOrbitCand> cands;
				for (int y = in.LocalY; y < in.LocalY + in.LocalH; ++y) {
					for (int x = in.LocalX; x < in.LocalX + in.LocalW; ++x) {
						for (int orient = 0; orient < 2; ++orient) {
							bool const is_ew = (orient == 0);
							int const seg_w = is_ew ? len : 1;
							int const seg_h = is_ew ? 1 : len;
							if (!in_grid(x + seg_w - 1, y + seg_h - 1)) continue;

							uint8_t const want_rm = is_ew ? 2 : 3;
							bool seg_ok = true;
							for (int s = 0; s < len; ++s) {
								int const sx = x + (is_ew ? s : 0);
								int const sy = y + (is_ew ? 0 : s);
								size_t const sk = idx(sx, sy);
								if (rail_mask[sk] != want_rm || out.AvenueMask[sk]) {
									seg_ok = false;
									break;
								}
							}
							if (!seg_ok) continue;

							bool is_canon = true;
							LotOrbitCand cand;
							cand.TrackX = x;
							cand.TrackY = y;
							cand.IsEW = is_ew;
							cand.CompId = rail_comp[idx(x, y)];
							bool orbit_ok = true;
							int total_score = 0;

							for (int c = 0; c < copies && orbit_ok; ++c) {
								int trw = 0, trh = 0;
								RMGSymmetry::Point const tp = Transform_Rect_Anchor(x, y, seg_w, seg_h, center_sum, in.Symmetry, c, trw, trh);
								bool const copy_ew = (trw == len && trh == 1);
								if (c > 0 && seg_less(tp.X, tp.Y, copy_ew, x, y, is_ew)) {
									is_canon = false;
									break;
								}
								if (!in_grid(tp.X, tp.Y) || !in_grid(tp.X + trw - 1, tp.Y + trh - 1)) {
									orbit_ok = false;
									break;
								}
								uint8_t const copy_rm = copy_ew ? 2 : 3;
								int const track_h = in.GroundHeight ? in.GroundHeight[idx(tp.X, tp.Y)] : 0;
								for (int s = 0; s < len && orbit_ok; ++s) {
									int const sx = tp.X + (copy_ew ? s : 0);
									int const sy = tp.Y + (copy_ew ? 0 : s);
									size_t const sk = idx(sx, sy);
									if (rail_mask[sk] != copy_rm || out.AvenueMask[sk]
										|| min_start_chebyshev(sx, sy) < RAIL_LOT_START_CLEAR
										|| (in.GroundHeight && in.GroundHeight[sk] != track_h)) {
										orbit_ok = false;
									}
								}
								if (!orbit_ok) break;

								int const bx = copy_ew ? tp.X : (tp.X + 1 + apron);
								int const by = copy_ew ? (tp.Y + 1 + apron) : tp.Y;
								int const bw = copy_ew ? len : depth;
								int const bh = copy_ew ? depth : len;
								int const ex0 = copy_ew ? tp.X : (tp.X + 1);
								int const ey0 = copy_ew ? (tp.Y + 1) : tp.Y;
								int const ew = copy_ew ? len : (apron + depth);
								int const eh = copy_ew ? (apron + depth) : len;

								bool dup = false;
								for (int prev = 0; prev < cand.LotCount; ++prev) {
									if (cand.Lots[size_t(prev)].X == bx && cand.Lots[size_t(prev)].Y == by
										&& cand.Lots[size_t(prev)].W == bw && cand.Lots[size_t(prev)].H == bh) {
										dup = true;
										break;
									}
								}
								if (dup) continue;

								if (!in_grid(ex0, ey0) || !in_grid(ex0 + ew - 1, ey0 + eh - 1)) {
									orbit_ok = false;
									break;
								}
								for (int dy = 0; dy < eh && orbit_ok; ++dy) {
									for (int dx = 0; dx < ew && orbit_ok; ++dx) {
										int const cx = ex0 + dx;
										int const cy = ey0 + dy;
										size_t const ck = idx(cx, cy);
										if (!is_usable(cx, cy) || is_blocked(cx, cy) || is_tiberium(cx, cy)
											|| tib_mask[ck] != 0 || rail_mask[ck] != 0
											|| out.AvenueMask[ck] || out.CrossingCornerMask[ck] || out.RailLotMask[ck]
											|| out.ParkMask[ck] || out.PlazaMask[ck] || out.RiverbankMask[ck] || out.HarborReserveMask[ck]
											|| out.ContainmentMask[ck] || out.WallMask[ck] || out.GateMask[ck] || out.SiloApronMask[ck]
											|| out.AirportMask[ck] || out.FarmMask[ck]
											|| out.PadTile[ck] != Quarantine::PAD_NONE || out.QuarantineZone[ck] == 3
											|| min_start_chebyshev(cx, cy) < RAIL_LOT_START_CLEAR
											|| (in.GroundHeight && in.GroundHeight[ck] != track_h)) {
											orbit_ok = false;
										}
									}
								}
								if (!orbit_ok) break;

								for (int prev = 0; prev < cand.LotCount && orbit_ok; ++prev) {
									RailLot const & pl = cand.Lots[size_t(prev)];
									int const pex0 = (pl.Facing == Front::S) ? pl.TrackX : (pl.TrackX + 1);
									int const pey0 = (pl.Facing == Front::S) ? (pl.TrackY + 1) : pl.TrackY;
									int const pew = (pl.Facing == Front::S) ? pl.TrackLen : (pl.Apron + pl.W);
									int const peh = (pl.Facing == Front::S) ? (pl.Apron + pl.H) : pl.TrackLen;
									int const gx = std::max(0, std::max(pex0 - (ex0 + ew), ex0 - (pex0 + pew)));
									int const gy = std::max(0, std::max(pey0 - (ey0 + eh), ey0 - (pey0 + peh)));
									if (std::max(gx, gy) < 4) {
										orbit_ok = false;
									}
								}
								if (!orbit_ok) break;

								RailLot lot;
								lot.X = bx;
								lot.Y = by;
								lot.W = bw;
								lot.H = bh;
								lot.TrackX = tp.X;
								lot.TrackY = tp.Y;
								lot.TrackLen = len;
								lot.Apron = apron;
								lot.Facing = copy_ew ? Front::S : Front::E;
								lot.Kind = kind;
								cand.Lots[size_t(cand.LotCount++)] = lot;

								int const dcenter = std::max(std::abs(bx + bw / 2 - cx0), std::abs(by + bh / 2 - cx0));
								int sc = (kind == RailLotKind::STATION) ? (2000 - dcenter * 4) : (1000 + dcenter * 3);
								int const pre_x = tp.X - (copy_ew ? 1 : 0), pre_y = tp.Y - (copy_ew ? 0 : 1);
								int const post_x = tp.X + (copy_ew ? len : 0), post_y = tp.Y + (copy_ew ? 0 : len);
								if (in_grid(pre_x, pre_y) && rail_mask[idx(pre_x, pre_y)] == copy_rm
									&& in_grid(post_x, post_y) && rail_mask[idx(post_x, post_y)] == copy_rm) {
									sc += 150;
								}
								bool ave_near = false;
								for (int dy = -2; dy <= eh + 1 && !ave_near; ++dy) {
									for (int dx = -2; dx <= ew + 1 && !ave_near; ++dx) {
										if (in_grid(ex0 + dx, ey0 + dy) && out.AvenueMask[idx(ex0 + dx, ey0 + dy)]) {
											ave_near = true;
										}
									}
								}
								if (ave_near) sc += (kind == RailLotKind::STATION) ? 300 : 150;
								total_score += sc;
							}

							if (is_canon && orbit_ok && cand.LotCount > 0) {
								cand.Score = total_score / cand.LotCount;
								cands.push_back(cand);
							}
						}
					}
				}

				std::sort(cands.begin(), cands.end(), [](LotOrbitCand const & a, LotOrbitCand const & b) {
					if (a.Score != b.Score) return a.Score > b.Score;
					if (a.TrackY != b.TrackY) return a.TrackY < b.TrackY;
					if (a.TrackX != b.TrackX) return a.TrackX < b.TrackX;
					return a.IsEW && !b.IsEW;
				});
				return(cands);
			};

			int next_lot_group = 1;
			std::vector<uint8_t> station_comp_covered(size_t(std::max(1, comp_count)), 0);
			auto commit_lot_orbits = [&](std::vector<LotOrbitCand> const & cands, int max_orbits, int min_gap, bool prefer_new_comp) -> int {
				int committed = 0;
				int const passes = (prefer_new_comp && comp_count > 1) ? 2 : 1;
				for (int pass = 0; pass < passes && committed < max_orbits; ++pass) {
					bool const only_uncovered = (passes == 2 && pass == 0);
					for (LotOrbitCand const & cand : cands) {
						if (committed >= max_orbits) break;
						if (only_uncovered && cand.CompId >= 0 && cand.CompId < int(station_comp_covered.size())
							&& station_comp_covered[size_t(cand.CompId)] != 0) {
							continue;
						}
						bool clear = true;
						for (int i = 0; i < cand.LotCount && clear; ++i) {
							RailLot const & l = cand.Lots[size_t(i)];
							int const ex0 = (l.Facing == Front::S) ? l.TrackX : (l.TrackX + 1);
							int const ey0 = (l.Facing == Front::S) ? (l.TrackY + 1) : l.TrackY;
							int const ew = (l.Facing == Front::S) ? l.TrackLen : (l.Apron + l.W);
							int const eh = (l.Facing == Front::S) ? (l.Apron + l.H) : l.TrackLen;
							for (int dy = 0; dy < eh && clear; ++dy) {
								for (int dx = 0; dx < ew && clear; ++dx) {
									if (out.RailLotMask[idx(ex0 + dx, ey0 + dy)]) clear = false;
								}
							}
							for (RailLot const & prev : out.ReservedRailLots) {
								int const gx = std::max(0, std::max(prev.X - (l.X + l.W), l.X - (prev.X + prev.W)));
								int const gy = std::max(0, std::max(prev.Y - (l.Y + l.H), l.Y - (prev.Y + prev.H)));
								if (std::max(gx, gy) < min_gap) {
									clear = false;
									break;
								}
							}
						}
						if (!clear) continue;
						int const grp = next_lot_group++;
						for (int i = 0; i < cand.LotCount; ++i) {
							RailLot l = cand.Lots[size_t(i)];
							l.Group = grp;
							int const ex0 = (l.Facing == Front::S) ? l.TrackX : (l.TrackX + 1);
							int const ey0 = (l.Facing == Front::S) ? (l.TrackY + 1) : l.TrackY;
							int const ew = (l.Facing == Front::S) ? l.TrackLen : (l.Apron + l.W);
							int const eh = (l.Facing == Front::S) ? (l.Apron + l.H) : l.TrackLen;
							for (int dy = 0; dy < eh; ++dy) {
								for (int dx = 0; dx < ew; ++dx) {
									out.RailLotMask[idx(ex0 + dx, ey0 + dy)] = 1;
								}
							}
							out.ReservedRailLots.push_back(l);
						}
						if (prefer_new_comp && cand.CompId >= 0 && cand.CompId < int(station_comp_covered.size())) {
							station_comp_covered[size_t(cand.CompId)] = 1;
						}
						++committed;
					}
				}
				return(committed);
			};

			bool const is_large = (playable_cells >= 12000);
			int const want_stations = std::max(comp_count, is_giant ? 3 : (is_large ? 2 : 1));
			int stations_made = commit_lot_orbits(collect_lot_cands(RailLotKind::STATION, 4, 3, 0), want_stations, 14, true);
			if (stations_made < want_stations) {
				stations_made += commit_lot_orbits(collect_lot_cands(RailLotKind::STATION, 3, 2, 0), want_stations - stations_made, 14, true);
			}
			int yards_made = commit_lot_orbits(collect_lot_cands(RailLotKind::YARD, 4, 3, 1), 1, 14, false);
			if (yards_made == 0) {
				yards_made = commit_lot_orbits(collect_lot_cands(RailLotKind::YARD, 4, 3, 1), 1, 10, false);
			}
			if (yards_made == 0) {
				yards_made = commit_lot_orbits(collect_lot_cands(RailLotKind::YARD, 4, 3, 0), 1, 14, false);
			}
			if (yards_made == 0) {
				commit_lot_orbits(collect_lot_cands(RailLotKind::YARD, 4, 3, 0), 1, 10, false);
			}

			// Step 3g: Mark 1..3-cell front-side (+X/+Y) height-cap band along RailReserveMask corridors
			// so elevated +4 ERAILM and ground JR trains remain readable above foreground blocks (M-11).
			for (int y = 0; y < H; ++y) {
				for (int x = 0; x < W; ++x) {
					if (!out.RailReserveMask[idx(x, y)]) continue;
					for (int dy = 0; dy <= RAIL_FRONT_CAP_DEPTH; ++dy) {
						for (int dx = 0; dx <= RAIL_FRONT_CAP_DEPTH; ++dx) {
							if (dx == 0 && dy == 0) continue;
							int const fx = x + dx;
							int const fy = y + dy;
							if (!in_grid(fx, fy)) continue;
							size_t const fk = idx(fx, fy);
							if (!out.RailReserveMask[fk]) {
								out.RailFrontHeightCapMask[fk] = 1;
							}
						}
					}
				}
			}
		}

		// 4. Mark remaining urban cells as pavement (AllowBuilding=no), leaving Parks, Riverbanks/HarborReserves,
		// RailReserve right-of-way, Airport pads, Containment interiors, and SiloAprons clear of PaveMask.
		for (int y = in.LocalY; y < in.LocalY + in.LocalH; ++y) {
			for (int x = in.LocalX; x < in.LocalX + in.LocalW; ++x) {
				size_t const k = idx(x, y);
				if (is_usable(x, y) && !is_blocked(x, y) && tib_mask[k] == 0
					&& !out.ParkMask[k] && !out.RiverbankMask[k] && !out.HarborReserveMask[k]
					&& !out.RailReserveMask[k] && !out.CrossingCornerMask[k] && !out.RailLotMask[k]
					&& !out.AirportMask[k] && !out.FarmMask[k] && !out.ContainmentMask[k] && !out.SiloApronMask[k]
					&& out.PadTile[k] == Quarantine::PAD_NONE && out.QuarantineZone[k] != 3) {
					out.PaveMask[k] = 1;
				}
			}
		}

		// 5. Select coherent per-map palette and pack dense metropolitan blocks symmetrically up to max_placements.
		// Reserve 1x1 diagonal sidewalk corners outside Major x Major 2x2 NRD2 intersections so roadside
		// traffic signals and pedestrian crosswalks always have clean corner footing.
		std::vector<uint8_t> signal_corner(N, 0);
		for (int y0 : wide_axes) {
			if (y0 < in.LocalY || y0 + 1 >= in.LocalY + in.LocalH) continue;
			for (int x0 : wide_axes) {
				if (x0 < in.LocalX || x0 + 1 >= in.LocalX + in.LocalW) continue;
				RoadTileStamp const & rt = out.RoadTiles[idx(x0, y0)];
				if (rt.Kind != 2 || rt.SubTile != 0 || rt.Piece < 6 || rt.Piece > 10) continue;
				std::array<RMGSymmetry::Point, 4> const corners = {{
					{ x0 - 1, y0 - 1 },
					{ x0 + 2, y0 - 1 },
					{ x0 - 1, y0 + 2 },
					{ x0 + 2, y0 + 2 }
				}};
				for (RMGSymmetry::Point const & sc : corners) {
					if (!in_grid(sc.X, sc.Y)) continue;
					for (int c = 0; c < copies; ++c) {
						RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(sc, center_sum, in.Symmetry, c);
						if (in_grid(tp.X, tp.Y) && !out.AvenueMask[idx(tp.X, tp.Y)] && !out.ParkMask[idx(tp.X, tp.Y)]) {
							signal_corner[idx(tp.X, tp.Y)] = 1;
						}
					}
				}
			}
		}

		Catalog const cat = Select_Map_Palette(full_catalog, in.MaxPaletteKinds, roll);
		std::vector<uint8_t> occupied(N, 0);
		std::vector<int> kind_used(cat.size(), 0);
		std::vector<int> kind_cap(cat.size(), 0);
		for (size_t i = 0; i < cat.size(); ++i) {
			kind_cap[i] = Scaled_Kind_Most(cat[i].Most, playable_cells, copies);
		}
		std::vector<int> const kinds = Number_Kinds(cat);
		std::vector<uint8_t> twin_ok(cat.size(), 1);
		for (size_t i = 0; i < cat.size(); ++i) {
			Entry const & e = cat[i];
			for (int c = 1; c < copies; ++c) {
				int const rw = Swaps_Axes(in.Symmetry, c) ? e.FootH : e.FootW;
				int const rh = Swaps_Axes(in.Symmetry, c) ? e.FootW : e.FootH;
				Front const rf = Rotate_Front(e.Facing, in.Symmetry, c);
				if (Find_Twin_Index(cat, kinds, kinds[i], rf, rw, rh) < 0) {
					twin_ok[i] = 0;
					break;
				}
			}
		}
		std::vector<std::vector<int>> placed_of_kind(cat.size());	// Their numbers in out.Placements, by the number of the kind.
		int const alike_room = std::max(2, in.AlikeRoom);
		int next_group = 1;

		auto mark_rect = [&](int x, int y, int w, int h, uint8_t val) {
			for (int dy = 0; dy < h; ++dy) {
				for (int dx = 0; dx < w; ++dx) {
					occupied[idx(x + dx, y + dy)] = val;
				}
			}
		};

		auto cell_can_host = [&](int x, int y, bool allow_park_rim) -> bool {
			if (!is_usable(x, y) || is_blocked(x, y) || is_tiberium(x, y)) return(false);
			size_t const k = idx(x, y);
			if (tib_mask[k] != 0 || out.AvenueMask[k] || occupied[k] || signal_corner[k]) return(false);
			if (out.PadTile[k] != Quarantine::PAD_NONE || out.QuarantineZone[k] == 3) return(false);
			if (out.ParkMask[k] || out.PlazaMask[k] || out.ContainmentMask[k] || out.WallMask[k] || out.GateMask[k] || out.SiloApronMask[k]) return(false);
			if (out.RailReserveMask[k] || out.CrossingCornerMask[k] || out.RailLotMask[k] || out.AirportMask[k] || out.FarmMask[k] || out.HarborReserveMask[k]) return(false);
			if (out.RiverbankMask[k] && !allow_park_rim) return(false);
			return(true);
		};

		auto rect_fits_local = [&](int x, int y, int w, int h, bool allow_park_rim) -> bool {
			for (int dy = 0; dy < h; ++dy) {
				for (int dx = 0; dx < w; ++dx) {
					if (!cell_can_host(x + dx, y + dy, allow_park_rim)) return(false);
				}
			}
			return(true);
		};

		// Bitmask of Fronts (0=S, 1=E, 2=N, 3=W) bordering an avenue immediately outside footprint (x, y, w, h).
		auto avenue_facing_mask = [&](int x, int y, int w, int h) -> unsigned {
			unsigned mask = 0;
			for (int dx = 0; dx < w; ++dx) {
				if (in_grid(x + dx, y + h) && out.AvenueMask[idx(x + dx, y + h)]) mask |= (1u << unsigned(Front::S));
				if (in_grid(x + dx, y - 1) && out.AvenueMask[idx(x + dx, y - 1)]) mask |= (1u << unsigned(Front::N));
			}
			for (int dy = 0; dy < h; ++dy) {
				if (in_grid(x + w, y + dy) && out.AvenueMask[idx(x + w, y + dy)]) mask |= (1u << unsigned(Front::E));
				if (in_grid(x - 1, y + dy) && out.AvenueMask[idx(x - 1, y + dy)]) mask |= (1u << unsigned(Front::W));
			}
			return(mask);
		};

		auto is_corner_lot = [&](int x, int y, int w, int h) -> bool {
			unsigned const m = avenue_facing_mask(x, y, w, h);
			bool const ns = (m & ((1u << unsigned(Front::N)) | (1u << unsigned(Front::S)))) != 0;
			bool const ew = (m & ((1u << unsigned(Front::E)) | (1u << unsigned(Front::W)))) != 0;
			return(ns && ew);
		};

		// Fast stack-allocated local connectivity + zero-trapped-courtyard check matching Tokyo's avenue-aware WayWindow.
		// Avenues remain passable roadways even flush against building walls; non-road passages keep 2-cell clearance,
		// and no adjacent open cell may become sealed inside an unreachable courtyard pocket.
		auto local_way_ok = [&](int ax, int ay, int bw, int bh) -> bool {
			constexpr int MARGIN = 5;
			constexpr int MAX_DIM = 22;
			int const ww = bw + 2 * MARGIN;
			int const wh = bh + 2 * MARGIN;
			if (ww <= 0 || wh <= 0 || ww > MAX_DIM || wh > MAX_DIM) return(true);
			int const total = ww * wh;

			// 0 = CLOSED, 1 = OPEN, 2 = CLOSING (new footprint), 3 = ROAD (AvenueMask)
			uint8_t cells[MAX_DIM * MAX_DIM];
			for (int wy = 0; wy < wh; ++wy) {
				int const gy = ay - MARGIN + wy;
				for (int wx = 0; wx < ww; ++wx) {
					int const gx = ax - MARGIN + wx;
					uint8_t v = 0;
					if (in_grid(gx, gy)) {
						size_t const k = idx(gx, gy);
						if (walkable(gx, gy) && !occupied[k] && !out.WallMask[k]) {
							int const lx = wx - MARGIN;
							int const ly = wy - MARGIN;
							if (lx >= 0 && ly >= 0 && lx < bw && ly < bh) v = 2;
							else if (out.AvenueMask[k]) v = 3;
							else v = 1;
						}
					}
					cells[wy * ww + wx] = v;
				}
			}

			auto step_ok = [&](int x0, int y0, int x1, int y1) -> bool {
				if (!in.GroundHeight) return(true);
				int const gx0 = ax - MARGIN + x0, gy0 = ay - MARGIN + y0;
				int const gx1 = ax - MARGIN + x1, gy1 = ay - MARGIN + y1;
				return(can_step(idx(gx0, gy0), gx1, gy1));
			};

			static int const SDX[4] = { 0, 1, 0, -1 };
			static int const SDY[4] = { -1, 0, 1, 0 };

			// Check 1: Zero trapped open pockets adjacent to the new footprint.
			auto flood_to_exits = [&](bool allow_closing, uint8_t * reach) {
				std::fill(reach, reach + total, uint8_t(0));
				int stack[MAX_DIM * MAX_DIM];
				int sp = 0;
				for (int wy = 0; wy < wh; ++wy) {
					for (int wx = 0; wx < ww; ++wx) {
						int const i = wy * ww + wx;
						uint8_t const c = cells[i];
						bool const pass = (c == 3 || c == 1 || (allow_closing && c == 2));
						if (!pass) continue;
						if (c == 3 || wx == 0 || wy == 0 || wx == ww - 1 || wy == wh - 1) {
							reach[i] = 1;
							stack[sp++] = i;
						}
					}
				}
				while (sp > 0) {
					int const at = stack[--sp];
					int const x = at % ww, y = at / ww;
					for (int d = 0; d < 4; ++d) {
						int const nx = x + SDX[d], ny = y + SDY[d];
						if (nx < 0 || ny < 0 || nx >= ww || ny >= wh) continue;
						int const n = ny * ww + nx;
						uint8_t const c = cells[n];
						if (reach[n] || !(c == 3 || c == 1 || (allow_closing && c == 2))) continue;
						if (!step_ok(x, y, nx, ny)) continue;
						reach[n] = 1;
						stack[sp++] = n;
					}
				}
			};

			uint8_t reach_after[MAX_DIM * MAX_DIM];
			flood_to_exits(false, reach_after);
			bool any_trapped_candidate = false;
			int const ry0 = std::max(0, MARGIN - 1), ry1 = std::min(wh - 1, MARGIN + bh);
			int const rx0 = std::max(0, MARGIN - 1), rx1 = std::min(ww - 1, MARGIN + bw);
			for (int wy = ry0; wy <= ry1 && !any_trapped_candidate; ++wy) {
				for (int wx = rx0; wx <= rx1; ++wx) {
					int const i = wy * ww + wx;
					if (cells[i] == 1 && !reach_after[i]) {
						any_trapped_candidate = true;
						break;
					}
				}
			}
			if (any_trapped_candidate) {
				uint8_t reach_before[MAX_DIM * MAX_DIM];
				flood_to_exits(true, reach_before);
				for (int wy = ry0; wy <= ry1; ++wy) {
					for (int wx = rx0; wx <= rx1; ++wx) {
						int const i = wy * ww + wx;
						if (cells[i] == 1 && !reach_after[i] && reach_before[i]) {
							return(false);
						}
					}
				}
			}

			// Check 2: Avenue-aware WayWindow (1-cell halo around CLOSING on non-ROAD cells).
			uint8_t after[MAX_DIM * MAX_DIM];
			uint8_t before[MAX_DIM * MAX_DIM];
			for (int i = 0; i < total; ++i) {
				after[i] = cells[i];
				before[i] = (cells[i] != 0) ? 1 : 0;
			}
			for (int wy = 0; wy < wh; ++wy) {
				for (int wx = 0; wx < ww; ++wx) {
					if (cells[wy * ww + wx] != 2) continue;
					for (int dy = -1; dy <= 1; ++dy) {
						for (int dx = -1; dx <= 1; ++dx) {
							int const nx = wx + dx, ny = wy + dy;
							if (nx < 0 || ny < 0 || nx >= ww || ny >= wh) continue;
							if (after[ny * ww + nx] != 3) after[ny * ww + nx] = 0;
						}
					}
				}
			}
			for (int i = 0; i < total; ++i) {
				if (after[i] == 3) after[i] = 1;
			}

			auto label_comp = [&](uint8_t const * arr, int * lbl) {
				std::fill(lbl, lbl + total, 0);
				int stack[MAX_DIM * MAX_DIM];
				int next_lbl = 0;
				for (int i = 0; i < total; ++i) {
					if (arr[i] != 1 || lbl[i] != 0) continue;
					lbl[i] = ++next_lbl;
					int sp = 0;
					stack[sp++] = i;
					while (sp > 0) {
						int const at = stack[--sp];
						int const x = at % ww, y = at / ww;
						for (int d = 0; d < 4; ++d) {
							int const nx = x + SDX[d], ny = y + SDY[d];
							if (nx < 0 || ny < 0 || nx >= ww || ny >= wh) continue;
							int const n = ny * ww + nx;
							if (arr[n] == 1 && lbl[n] == 0 && step_ok(x, y, nx, ny)) {
								lbl[n] = next_lbl;
								stack[sp++] = n;
							}
						}
					}
				}
			};

			int was[MAX_DIM * MAX_DIM];
			int now[MAX_DIM * MAX_DIM];
			label_comp(before, was);
			label_comp(after, now);
			int mapped[MAX_DIM * MAX_DIM + 1];
			std::fill(mapped, mapped + total + 1, 0);
			for (int i = 0; i < total; ++i) {
				if (now[i] == 0) continue;
				int const w = was[i];
				if (mapped[w] == 0) mapped[w] = now[i];
				else if (mapped[w] != now[i]) return(false);
			}
			return(true);
		};

		bool has_quarantine_cat = false;
		bool has_breach_cat = false;
		for (Entry const & e : cat) {
			if ((e.Wards & WARD_QUARANTINE) != 0) has_quarantine_cat = true;
			if ((e.Wards & WARD_BREACH) != 0) has_breach_cat = true;
		}

		int const core_r = std::max(10, std::min(in.LocalW, in.LocalH) / (is_giant ? 6 : 4));
		int const sub_d = std::min(in.LocalW, in.LocalH) / 3;
		int const sub_r = std::max(8, (core_r * 2) / 3);
		auto zone_at = [&](int x, int y) -> unsigned {
			uint8_t const qz = out.QuarantineZone[idx(x, y)];
			if (qz == 2 && (has_breach_cat || has_quarantine_cat)) {
				return(has_breach_cat ? (WARD_BREACH | WARD_QUARANTINE) : WARD_QUARANTINE);
			}
			if (qz == 1 && has_quarantine_cat) {
				return(WARD_QUARANTINE);
			}
			bool near_park = false;
			for (int dy = -2; dy <= 2 && !near_park; ++dy) {
				for (int dx = -2; dx <= 2; ++dx) {
					if (in_grid(x + dx, y + dy) && out.ParkMask[idx(x + dx, y + dy)]) {
						near_park = true;
						break;
					}
				}
			}
			if (near_park) return(WARD_PARK);
			if (out.RiverbankMask[idx(x, y)]) return(WARD_RIVER);
			int const dx = std::abs(x - cx0);
			int const dy = std::abs(y - cx0);
			int const dist = std::max(dx, dy);
			if (dist <= core_r) return(WARD_CORE);
			// On Giant maps, place secondary Yamanote-style commercial skyline nodes (Shinjuku/Shibuya/Ikebukuro sub-wards).
			if (is_giant && std::max(std::abs(dx - sub_d), std::abs(dy - sub_d)) <= sub_r) {
				return(WARD_CORE);
			}
			if ((dx % (step * 2) <= 2) || (dy % (step * 2) <= 2)) return(WARD_CIVIC);
			return(WARD_MID);
		};

		auto violates_alike = [&](int kind, int x, int y, int w, int h) -> bool {
			for (int const placed : placed_of_kind[size_t(kind)]) {
				Placement const & p = out.Placements[size_t(placed)];
				int const ox = std::max(0, std::max(p.X - (x + w), x - (p.X + p.W)));
				int const oy = std::max(0, std::max(p.Y - (y + h), y - (p.Y + p.H)));
				if (std::max(ox, oy) < alike_room) {
					return(true);
				}
			}
			return(false);
		};

		auto try_place_orbit = [&](int eidx, int x, int y, unsigned ward) -> bool {
			if (int(out.Placements.size()) + copies > max_placements) return(false);
			Entry const & e = cat[size_t(eidx)];
			if (kind_used[size_t(eidx)] >= kind_cap[size_t(eidx)]) return(false);

			struct CopyPlan { int eidx, x, y, w, h; };
			std::array<CopyPlan, 4> plans;
			int count = 0;

			for (int c = 0; c < copies; ++c) {
				int rw = e.FootW, rh = e.FootH;
				RMGSymmetry::Point const tp = Transform_Rect_Anchor(x, y, e.FootW, e.FootH, center_sum, in.Symmetry, c, rw, rh);
				Front const rf = Rotate_Front(e.Facing, in.Symmetry, c);
				int const teidx = (c == 0) ? eidx : Find_Twin_Index(cat, kinds, kinds[size_t(eidx)], rf, rw, rh);
				if (teidx < 0) return(false);

				// Verify every cell inside the rotated footprint is open and free.
				for (int dy = 0; dy < rh; ++dy) {
					for (int dx = 0; dx < rw; ++dx) {
						if (!cell_can_host(tp.X + dx, tp.Y + dy, ward == WARD_RIVER)) {
							return(false);
						}
						if (cat[size_t(teidx)].ZHeight > RAIL_FRONT_HEIGHT_CAP && out.RailFrontHeightCapMask[idx(tp.X + dx, tp.Y + dy)]) {
							return(false);
						}
					}
				}
				// Reject overlap or alike-room violation with earlier copies in the same orbit.
				for (int prev = 0; prev < count; ++prev) {
					CopyPlan const & q = plans[size_t(prev)];
					int const ox = std::max(0, std::max(q.x - (tp.X + rw), tp.X - (q.x + q.w)));
					int const oy = std::max(0, std::max(q.y - (tp.Y + rh), tp.Y - (q.y + q.h)));
					if (std::max(ox, oy) < alike_room) {
						return(false);
					}
				}
				if (violates_alike(kinds[size_t(eidx)], tp.X, tp.Y, rw, rh)) return(false);
				plans[size_t(count++)] = { teidx, tp.X, tp.Y, rw, rh };
			}

			// Verify local passage & zero-trapped-courtyard invariants sequentially across every copy in the orbit.
			int marked = 0;
			bool ways_ok = true;
			for (int c = 0; c < count; ++c) {
				CopyPlan const & cp = plans[size_t(c)];
				if (!local_way_ok(cp.x, cp.y, cp.w, cp.h)) {
					ways_ok = false;
					break;
				}
				mark_rect(cp.x, cp.y, cp.w, cp.h, 1);
				++marked;
			}
			if (!ways_ok) {
				for (int c = 0; c < marked; ++c) {
					CopyPlan const & cp = plans[size_t(c)];
					mark_rect(cp.x, cp.y, cp.w, cp.h, 0);
				}
				return(false);
			}

			int const grp = next_group++;
			for (int c = 0; c < count; ++c) {
				CopyPlan const & cp = plans[size_t(c)];
				placed_of_kind[size_t(kinds[size_t(cp.eidx)])].push_back(int(out.Placements.size()));
				out.Placements.push_back(Placement{ cp.eidx, cp.x, cp.y, cp.w, cp.h, ward, grp });
			}
			// Share Most budget across all directional twins of this Kind.
			for (size_t i = 0; i < cat.size(); ++i) {
				if (kinds[i] == kinds[size_t(eidx)]) {
					kind_used[i] += 1;
				}
			}
			return(true);
		};

		// Partition canonical hostable cells into grid-aligned city blocks so buildings pack flush
		// along block corners, street fronts, and interiors without random-coordinate fragmentation.
		auto floor_div = [](int a, int b) -> int {
			int q = a / b;
			int const r = a % b;
			if (r != 0 && ((a < 0) != (b < 0))) --q;
			return(q);
		};

		struct CityBlock
		{
			int KeyX = 0;
			int KeyY = 0;
			bool Priority = false;		// Touches Start/District park rim, Quarantine cordon, or Downtown/Yamanote Core
			std::vector<RMGSymmetry::Point> Perim;
			std::vector<RMGSymmetry::Point> Inter;
			std::vector<RMGSymmetry::Point> All;
		};

		int const bx_min = floor_div(in.LocalX - cx0, step);
		int const bx_max = floor_div(in.LocalX + in.LocalW - 1 - cx0, step);
		int const by_min = floor_div(in.LocalY - cx0, step);
		int const by_max = floor_div(in.LocalY + in.LocalH - 1 - cx0, step);
		int const bgrid_w = std::max(1, bx_max - bx_min + 1);
		int const bgrid_h = std::max(1, by_max - by_min + 1);
		std::vector<int> block_index(size_t(bgrid_w) * size_t(bgrid_h), -1);
		std::vector<CityBlock> blocks;

		auto is_street_edge = [&](int x, int y) -> bool {
			return((in_grid(x, y - 1) && out.AvenueMask[idx(x, y - 1)])
				|| (in_grid(x, y + 1) && out.AvenueMask[idx(x, y + 1)])
				|| (in_grid(x - 1, y) && out.AvenueMask[idx(x - 1, y)])
				|| (in_grid(x + 1, y) && out.AvenueMask[idx(x + 1, y)]));
		};

		for (int y = in.LocalY; y < in.LocalY + in.LocalH; ++y) {
			for (int x = in.LocalX; x < in.LocalX + in.LocalW; ++x) {
				if (!cell_can_host(x, y, true)) continue;
				if (in.Symmetry != RMGSymmetry::Mode::None) {
					RMGSymmetry::Point const canon = RMGSymmetry::Canonical_Cell(RMGSymmetry::Point{ x, y }, center_sum, in.Symmetry);
					if (canon.X != x || canon.Y != y) continue;
				}
				int const bx = floor_div(x - cx0, step);
				int const by = floor_div(y - cx0, step);
				size_t const bslot = size_t(by - by_min) * size_t(bgrid_w) + size_t(bx - bx_min);
				int bi = block_index[bslot];
				if (bi < 0) {
					bi = int(blocks.size());
					block_index[bslot] = bi;
					CityBlock nb;
					nb.KeyX = bx;
					nb.KeyY = by;
					blocks.push_back(std::move(nb));
				}
				CityBlock & blk_ref = blocks[size_t(bi)];
				RMGSymmetry::Point const pt{ x, y };
				blk_ref.All.push_back(pt);
				if (is_street_edge(x, y)) blk_ref.Perim.push_back(pt);
				else blk_ref.Inter.push_back(pt);
				unsigned const z = zone_at(x, y);
				if ((z & (WARD_CORE | WARD_PARK | WARD_QUARANTINE | WARD_BREACH)) != 0) {
					blk_ref.Priority = true;
				}
			}
		}

		// Deterministically order blocks (priority wards first on huge maps, evenly shuffled across all 4 quadrants)
		// and rotate per-block perimeter scan orientation so city blocks have varied streetfront alignments.
		std::vector<int> pri_blocks;
		std::vector<int> std_blocks;
		for (int i = 0; i < int(blocks.size()); ++i) {
			if (blocks[size_t(i)].Priority) pri_blocks.push_back(i);
			else std_blocks.push_back(i);
		}
		auto shuffle_ints = [&](std::vector<int> & v) {
			for (int i = int(v.size()) - 1; i > 0; --i) {
				int const j = roll(0, i);
				std::swap(v[size_t(i)], v[size_t(j)]);
			}
		};
		shuffle_ints(pri_blocks);
		shuffle_ints(std_blocks);
		std::vector<int> block_order;
		block_order.reserve(blocks.size());
		block_order.insert(block_order.end(), pri_blocks.begin(), pri_blocks.end());
		block_order.insert(block_order.end(), std_blocks.begin(), std_blocks.end());

		for (CityBlock & b : blocks) {
			int const orient = roll(0, 3);
			if (orient == 1) {
				std::reverse(b.Perim.begin(), b.Perim.end());
			} else if (orient == 2) {
				std::sort(b.Perim.begin(), b.Perim.end(), [](RMGSymmetry::Point a, RMGSymmetry::Point c) {
					return(a.X < c.X || (a.X == c.X && a.Y < c.Y));
				});
			} else if (orient == 3) {
				std::sort(b.Perim.begin(), b.Perim.end(), [](RMGSymmetry::Point a, RMGSymmetry::Point c) {
					return(a.X > c.X || (a.X == c.X && a.Y > c.Y));
				});
			}
		}

		auto block_occ_cells = [&](CityBlock const & b) -> int {
			int cnt = 0;
			for (RMGSymmetry::Point const & pt : b.All) {
				if (occupied[idx(pt.X, pt.Y)]) ++cnt;
			}
			return(cnt);
		};

		auto block_perim_free = [&](CityBlock const & b) -> int {
			int cnt = 0;
			for (RMGSymmetry::Point const & pt : b.Perim) {
				if (!occupied[idx(pt.X, pt.Y)]) ++cnt;
			}
			return(cnt);
		};

		struct CandPick { int EIdx; int Weight; };
		std::vector<CandPick> cands;
		cands.reserve(cat.size());

		auto try_fill_anchor = [&](int x, int y, int wave) -> bool {
			if (!cell_can_host(x, y, true)) return(false);
			unsigned const ward = zone_at(x, y);
			if (ward == WARD_RIVER && wave == 4) return(false);
			bool const is_qzone = (ward & (WARD_QUARANTINE | WARD_BREACH)) != 0;
			bool const allow_river = (ward == WARD_RIVER);
			bool const want_corner = is_corner_lot(x, y, 2, 2);
			bool anchor_height_capped = false;
			if (any_rail) {
				for (int c = 0; c < copies && !anchor_height_capped; ++c) {
					RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{ x, y }, center_sum, in.Symmetry, c);
					if (in_grid(tp.X, tp.Y) && out.RailFrontHeightCapMask[idx(tp.X, tp.Y)]) {
						anchor_height_capped = true;
					}
				}
			}
			unsigned const fallback_ward = (ward == WARD_MID) ? (WARD_CORE | WARD_CIVIC) : (WARD_MID | WARD_CIVIC);
			// Give thematic Park & Quarantine wards first claim on strip/medium lots before falling back to generic urban infill.
			int const max_tier = (ward == WARD_RIVER || wave == 4 || ((ward == WARD_PARK || is_qzone) && wave < 2)) ? 0 : 1;

			for (int tier = 0; tier <= max_tier; ++tier) {
				cands.clear();
				int total_w = 0;
				unsigned const record_ward = (tier == 0) ? ward : fallback_ward;
				for (size_t i = 0; i < cat.size(); ++i) {
					if (!twin_ok[i] || kind_used[i] >= kind_cap[i]) continue;
					Entry const & e = cat[i];
					// Prevent detached [City] TKSTN1/TKSTN2 placements; track-anchored stations stamp via ReservedRailLots (M-07).
					if (Detail::Equals_NoCase(e.Kind, "TKSTN1") || Detail::Equals_NoCase(e.Kind, "TKSTN2")) continue;
					if (anchor_height_capped && e.ZHeight > RAIL_FRONT_HEIGHT_CAP) continue;
					int const area = e.FootW * e.FootH;
					if (wave <= 2) {
						// Waves 0-2: Major urban massing (>= 4 cells); thematic park/quarantine/river strips allowed in wave 2 tier 0.
						int const min_area = (tier == 0 && wave == 2 && (ward == WARD_PARK || ward == WARD_RIVER || is_qzone)) ? 2 : 4;
						if (area < min_area && !(anchor_height_capped && area >= 1)) continue;
					} else if (wave == 3) {
						// Wave 3: Medium & narrow streetfront infill (2x1, 1x2, 3x1, 2x2, etc.)
						if (area < 2 && !anchor_height_capped) continue;
					} else {
						// Wave 4: 1x1 Shibuya/Shinjuku pencil towers, koban boxes, vending kiosks, quarantine pylons
						if (area != 1) continue;
						if (is_qzone) {
							if ((e.Wards & (WARD_QUARANTINE | WARD_BREACH)) == 0) continue;
						} else if ((e.Wards & (WARD_MICRO | WARD_PARK)) == 0) {
							continue;
						}
					}

					if (tier == 0) {
						bool const rail_front_low_ok = anchor_height_capped && ((e.Wards & (WARD_MID | WARD_CIVIC | WARD_MICRO)) != 0);
						if (wave < 4) {
							if (!rail_front_low_ok && (e.Wards & ward) == 0 && (ward != WARD_MID || (e.Wards & WARD_CIVIC) == 0)) {
								continue;
							}
						} else if (ward == WARD_CORE && (e.Wards & (WARD_CORE | WARD_MICRO)) == 0) {
							continue;
						}
					} else {
						if ((e.Wards & fallback_ward) == 0) continue;
					}

					if (!rect_fits_local(x, y, e.FootW, e.FootH, allow_river)) continue;
					if (violates_alike(kinds[i], x, y, e.FootW, e.FootH)) continue;

					int w = e.Weight;
					if (want_corner && (e.Wards & WARD_CORNER) != 0) w *= 3;
					if ((ward & WARD_BREACH) != 0 && (e.Wards & WARD_BREACH) != 0) w *= 3;
					unsigned const fmask = avenue_facing_mask(x, y, e.FootW, e.FootH);
					if (e.Facing != Front::ANY && (fmask & (1u << unsigned(e.Facing))) != 0) w *= 2;
					if (wave <= 2 && area >= 6) w = (w * 3) / 2;
					cands.push_back(CandPick{ int(i), w });
					total_w += w;
				}
				if (cands.empty() || total_w <= 0) continue;

				for (int attempt = 0; attempt < 5 && !cands.empty() && total_w > 0; ++attempt) {
					int r = roll(0, total_w - 1);
					size_t pick_pos = 0;
					for (size_t j = 0; j < cands.size(); ++j) {
						if (r < cands[j].Weight) { pick_pos = j; break; }
						r -= cands[j].Weight;
					}
					int const eidx = cands[pick_pos].EIdx;
					if (try_place_orbit(eidx, x, y, record_ward)) {
						return(true);
					}
					total_w -= cands[pick_pos].Weight;
					cands.erase(cands.begin() + static_cast<std::ptrdiff_t>(pick_pos));
				}
			}
			return(false);
		};

		// Five progressive global waves so every block across Small..Colossal receives dense urban massing
		// without leaving barren blocks or suffocating street-edge sidewalks for lamps, signals, and crowds:
		//   Wave 0 (22%): Seed every block with major skyline/corner anchors (>= 2x2)
		//   Wave 1 (48%): Expand every block to multi-building density (>= 2x2)
		//   Wave 2 (70%): Pack Classic blocks to metropolitan density while keeping >= 22% street-edge sidewalks
		//   Wave 3 (74%): Medium & narrow-lot streetfront/interior infill (2x1, 1x2, 3x1, 2x2)
		//   Wave 4 (78%): 1x1 pencil towers & micro kiosks (interior first, keeping >= 18% street-edge sidewalks)
		struct WaveSpec { int Wave; int MaxFillPct; int MinPerimFreePct; };
		static constexpr WaveSpec WAVES[5] = {
			{ 0, 22, 30 },
			{ 1, 48, 25 },
			{ 2, 70, 22 },
			{ 3, 74, 20 },
			{ 4, 78, 18 }
		};
		for (WaveSpec const & ws : WAVES) {
			if (int(out.Placements.size()) + copies > max_placements) break;
			for (int const bi : block_order) {
				if (int(out.Placements.size()) + copies > max_placements) break;
				CityBlock const & b = blocks[size_t(bi)];
				int const total_blk = int(b.All.size());
				if (total_blk <= 0) continue;
				int const max_cells = std::max(4, (total_blk * ws.MaxFillPct) / 100);
				int const min_pfree = (int(b.Perim.size()) * ws.MinPerimFreePct) / 100;
				if (block_occ_cells(b) >= max_cells) continue;

				auto run_list = [&](std::vector<RMGSymmetry::Point> const & pts, bool is_perim_list) {
					for (RMGSymmetry::Point const & pt : pts) {
						if (int(out.Placements.size()) + copies > max_placements) break;
						int const cur_occ = block_occ_cells(b);
						if (cur_occ >= max_cells) break;
						if (is_perim_list && ws.Wave >= 2 && cur_occ > 0 && block_perim_free(b) <= min_pfree) {
							break;
						}
						try_fill_anchor(pt.X, pt.Y, ws.Wave);
					}
				};

				if (ws.Wave == 4) {
					run_list(b.Inter, false);
					run_list(b.Perim, true);
				} else {
					run_list(b.Perim, true);
					run_list(b.Inter, false);
				}
			}
		}

		// 6. Compute output metrics & BFS start-park connectivity (walls & buildings block traversal).
		int min_park = (in.Starts.empty() ? 0 : INT32_MAX);
		for (RMGSymmetry::Point const & s : in.Starts) {
			std::vector<uint8_t> seen(N, 0);
			std::queue<RMGSymmetry::Point> q;
			int cnt = 0;
			if (in_grid(s.X, s.Y) && out.ParkMask[idx(s.X, s.Y)]) {
				seen[idx(s.X, s.Y)] = 1;
				q.push(s);
			}
			while (!q.empty()) {
				RMGSymmetry::Point const cur = q.front(); q.pop();
				++cnt;
				static int const DX[4] = { 1, -1, 0, 0 };
				static int const DY[4] = { 0, 0, 1, -1 };
				for (int d = 0; d < 4; ++d) {
					int const nx = cur.X + DX[d], ny = cur.Y + DY[d];
					if (in_grid(nx, ny) && !seen[idx(nx, ny)] && out.ParkMask[idx(nx, ny)] && !occupied[idx(nx, ny)] && !out.WallMask[idx(nx, ny)]) {
						seen[idx(nx, ny)] = 1;
						q.push(RMGSymmetry::Point{ nx, ny });
					}
				}
			}
			min_park = std::min(min_park, cnt);
		}
		out.Stats.MinStartParkCells = (min_park == INT32_MAX) ? 0 : min_park;

		// BFS across traversable ground (avenues, parks, gates, containment aprons, clear pavement not blocked by buildings or walls).
		if (in.Starts.size() <= 1) {
			out.Stats.StartsConnected = true;
		} else {
			std::vector<uint8_t> seen(N, 0);
			std::queue<RMGSymmetry::Point> q;
			RMGSymmetry::Point const s0 = in.Starts[0];
			if (in_grid(s0.X, s0.Y) && !occupied[idx(s0.X, s0.Y)] && !out.WallMask[idx(s0.X, s0.Y)]) {
				seen[idx(s0.X, s0.Y)] = 1;
				q.push(s0);
			}
			while (!q.empty()) {
				RMGSymmetry::Point const cur = q.front(); q.pop();
				static int const DX[4] = { 1, -1, 0, 0 };
				static int const DY[4] = { 0, 0, 1, -1 };
				for (int d = 0; d < 4; ++d) {
					int const nx = cur.X + DX[d], ny = cur.Y + DY[d];
					if (!in_grid(nx, ny)) continue;
					size_t const nk = idx(nx, ny);
					if (seen[nk] || !can_step(idx(cur.X, cur.Y), nx, ny) || occupied[nk] || out.WallMask[nk]) continue;
					seen[nk] = 1;
					q.push(RMGSymmetry::Point{ nx, ny });
				}
			}
			bool all_ok = true;
			for (size_t i = 1; i < in.Starts.size(); ++i) {
				RMGSymmetry::Point const si = in.Starts[i];
				if (!in_grid(si.X, si.Y) || !seen[idx(si.X, si.Y)]) {
					all_ok = false;
					break;
				}
			}
			out.Stats.StartsConnected = all_ok;
		}

		for (size_t k = 0; k < N; ++k) {
			if (out.AvenueMask[k]) ++out.Stats.AvenueCells;
			if (out.RoadTiles[k].Kind == 2) ++out.Stats.WideRoadCells;
			else if (out.RoadTiles[k].Kind == 1) ++out.Stats.NarrowRoadCells;
			if (out.PaveMask[k]) ++out.Stats.PaveCells;
			if (out.ParkMask[k]) ++out.Stats.ParkCells;
			if (out.PlazaMask[k]) ++out.Stats.PlazaCells;
			if (out.RiverbankMask[k]) ++out.Stats.RiverbankCells;
			if (out.HarborReserveMask[k]) ++out.Stats.HarborReserveCells;
			if (out.RailReserveMask[k]) ++out.Stats.RailReserveCells;
			if (out.AirportMask[k]) ++out.Stats.AirportReserveCells;
			if (out.ContainmentMask[k]) ++out.Stats.ContainmentCells;
			if (out.WallMask[k]) ++out.Stats.WallCells;
			if (out.GateMask[k]) ++out.Stats.GateCells;
			if (out.SiloApronMask[k]) ++out.Stats.SiloApronCells;
			if (out.CrossingCornerMask[k]) ++out.Stats.CrossingCornerCells;
			if (out.RailFrontHeightCapMask[k]) ++out.Stats.RailFrontCapCells;
			if (out.RailLotMask[k]) ++out.Stats.RailLotCells;
		}
		out.Stats.ReservedRailLotCount = int(out.ReservedRailLots.size());
		out.Stats.TotalPlacements = int(out.Placements.size());
		std::vector<std::string> used_kinds;
		for (Placement const & p : out.Placements) {
			if ((p.Ward & (WARD_QUARANTINE | WARD_BREACH)) != 0) {
				++out.Stats.QuarantinePlacements;
			}
			std::string const & k = cat[size_t(p.EntryIndex)].Kind;
			if (std::find(used_kinds.begin(), used_kinds.end(), k) == used_kinds.end()) {
				used_kinds.push_back(k);
			}
		}
		out.Stats.UniqueKindsUsed = int(used_kinds.size());
		return(out);
	}

	// Deterministic helper returning the exact filtered palette for a given Plan_City call so game integration
	// maps Placement::EntryIndex directly to BuildingType names.
	struct PlanResult
	{
		Catalog Palette;
		PlanOutput Plan;
	};

	inline PlanResult Plan_City_With_Palette(PlanInput const & in, Catalog const & full_catalog, RollFn const & roll)
	{
		PlanResult res;
		res.Palette = Select_Map_Palette(full_catalog, in.MaxPaletteKinds, roll);
		PlanInput single = in;
		single.MaxPaletteKinds = int(res.Palette.size()) + 1;
		res.Plan = Plan_City(single, res.Palette, roll);
		return(res);
	}
}

bool RMG_Generate_Tokyo_City(int terrain_seed);
void RMG_Clear_Tokyo_City_State(void);
void RMG_Finish_Tokyo_Sidewalks(void);
void RMG_Prepare_PNW_Setback(void);
bool RMG_Is_Urban_Setback(int x, int y);
bool RMG_Is_Tokyo_Park_Cell(int x, int y);
bool RMG_Is_Tokyo_Silo_Pad_Cell(int x, int y);
bool RMG_Is_Tokyo_Plaza_Cell(int x, int y);
bool RMG_Is_Tokyo_Reserved_Cell(int x, int y);
bool RMG_Is_Tokyo_Crossing_Corner(int x, int y);
bool RMG_Is_Tokyo_Rail_Lot_Cell(int x, int y);
struct RMG_Tokyo_Rail_Lot;
std::vector<RMG_Tokyo_Rail_Lot> const & RMG_Tokyo_Reserved_Rail_Lots(void);
