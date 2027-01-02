/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure integer blueprint, symmetry, and ring-clearance rules for regional
// civilian airports in the random map generator (rmgairport.cpp).

#pragma once

#include "rmgroads.h"
#include "rmgsymmetry.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <string>
#include <string_view>
#include <vector>

namespace RMGAirport
{
	enum class Archetype : unsigned char
	{
		MUNICIPAL = 0,
		BUSH = 1,
		CLOSED = 2
	};

	enum class Axis : unsigned char
	{
		X = 0,
		Y = 1
	};

	enum class Style : unsigned char
	{
		REGIONAL = 0,
		TOKYO = 1
	};

	constexpr int START_ROOM = 20;		// Minimum Euclidean distance in cells from any player start.
	constexpr int TIB_ROOM = 5;			// Minimum Chebyshev distance in cells from any Tiberium.
	constexpr int COPY_GAP = 4;			// Minimum free cells between symmetric airport copies.
	constexpr int RUNWAY_MIN_TILES = 24;
	constexpr int TAXIWAY_MIN_TILES = 14;
	constexpr int APRON_MIN_TILES = 18;

	struct Config
	{
		int PerMap = 0;
		int Chance = 100;
		int MunicipalWeight = 50;
		int BushWeight = 25;
		int ClosedWeight = 25;
		Style Theme = Style::REGIONAL;
	};

	inline Style Parse_Style(std::string_view text)
	{
		while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
		while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
		auto eq_ci = [](std::string_view a, std::string_view b) {
			if (a.size() != b.size()) return(false);
			for (size_t i = 0; i < a.size(); i++) {
				char ca = a[i];
				char cb = b[i];
				if (ca >= 'A' && ca <= 'Z') ca = char(ca - 'A' + 'a');
				if (cb >= 'A' && cb <= 'Z') cb = char(cb - 'A' + 'a');
				if (ca != cb) return(false);
			}
			return(true);
		};
		if (eq_ci(text, "tokyo") || eq_ci(text, "bluezone") || eq_ci(text, "haneda")) {
			return(Style::TOKYO);
		}
		return(Style::REGIONAL);
	}

	inline bool Is_Only_SE_Building(std::string_view base)
	{
		return(base == "PTAFUL" || base == "TKAFUL" || base == "TKAARF" || base == "TKAPWR" || base == "TKATNK");
	}

	// SetOffset: 0 = APRWY (Set 212), 1 = APTXY (Set 213), 2 = APAPR (Set 214); Piece is 1-based.
	struct TilePiece
	{
		int X = 0;
		int Y = 0;
		int SetOffset = 0;
		int Piece = 1;
	};

	struct BuildingSpec
	{
		std::string Base;
		char Side = 'S';
		int X = 0;
		int Y = 0;
		int Width = 1;
		int Height = 1;

		std::string Full_Name(void) const
		{
			std::string name = Base;
			name.push_back(Side);
			return(name);
		}
	};

	struct PropSpec
	{
		std::string Name;
		int X = 0;
		int Y = 0;
		int Width = 1;
		int Height = 1;
		int Bits = 0;
	};

	struct Blueprint
	{
		Archetype Kind = Archetype::MUNICIPAL;
		Axis RunwayAxis = Axis::X;
		int Width = 0;
		int Height = 0;
		std::vector<TilePiece> Tiles;
		std::vector<BuildingSpec> Buildings;
		std::vector<PropSpec> Props;
		int ThroatX = 0;
		int ThroatY = 0;
		int ThroatSide = RMGRoads::NORTH;
	};

	inline int Twin_Tile_180(int set_offset, int piece)
	{
		static constexpr int RWY[25] = {
			0,
			3, 2, 1, 4, 5, 6, 9, 8, 7, 10, 11, 12,
			14, 13, 16, 15, 17, 18, 19, 20, 22, 21, 24, 23
		};
		static constexpr int TXY[15] = {
			0,
			1, 2, 4, 3, 6, 5, 9, 10, 7, 8, 13, 14, 11, 12
		};
		static constexpr int APR[19] = {
			0,
			1, 2, 3, 4, 7, 8, 5, 6, 11, 12, 9, 10, 15, 16, 13, 14, 17, 18
		};
		if (set_offset == 0 && piece >= 1 && piece <= 24) return(RWY[piece]);
		if (set_offset == 1 && piece >= 1 && piece <= 14) return(TXY[piece]);
		if (set_offset == 2 && piece >= 1 && piece <= 18) return(APR[piece]);
		return(piece);
	}

	inline int Transpose_Tile(int set_offset, int piece)
	{
		static constexpr int RWY[25] = {
			0,
			7, 8, 9, 10, 11, 12, 1, 2, 3, 4, 5, 6,
			15, 16, 13, 14, 18, 17, 20, 19, 23, 24, 21, 22
		};
		static constexpr int TXY[15] = {
			0,
			2, 1, 5, 6, 3, 4, 8, 7, 10, 9, 12, 11, 14, 13
		};
		static constexpr int APR[19] = {
			0,
			1, 2, 4, 3, 8, 7, 6, 5, 11, 10, 9, 12, 16, 15, 14, 13, 18, 17
		};
		if (set_offset == 0 && piece >= 1 && piece <= 24) return(RWY[piece]);
		if (set_offset == 1 && piece >= 1 && piece <= 14) return(TXY[piece]);
		if (set_offset == 2 && piece >= 1 && piece <= 18) return(APR[piece]);
		return(piece);
	}

	inline char Twin_Side_180(char side, bool only_se)
	{
		char out = side;
		switch (side) {
			case 'S': out = 'N'; break;
			case 'N': out = 'S'; break;
			case 'E': out = 'W'; break;
			case 'W': out = 'E'; break;
			default: break;
		}
		if (only_se && out != 'S' && out != 'E') {
			return(side);
		}
		return(out);
	}

	inline char Transpose_Side(char side, bool only_se)
	{
		char out = side;
		switch (side) {
			case 'S': out = 'E'; break;
			case 'E': out = 'S'; break;
			case 'N': out = 'W'; break;
			case 'W': out = 'N'; break;
			default: break;
		}
		if (only_se && out != 'S' && out != 'E') {
			return('E');
		}
		return(out);
	}

	inline int Twin_Road_Side_180(int side)
	{
		return(RMGRoads::Opposite(side));
	}

	inline int Transpose_Road_Side(int side)
	{
		switch (side) {
			case RMGRoads::NORTH: return(RMGRoads::WEST);
			case RMGRoads::WEST: return(RMGRoads::NORTH);
			case RMGRoads::SOUTH: return(RMGRoads::EAST);
			case RMGRoads::EAST: return(RMGRoads::SOUTH);
			default: return(side);
		}
	}

	inline std::string Twin_Prop_180(std::string_view name)
	{
		if (name == "PNWAFC05") return("PNWAFC06");
		if (name == "PNWAFC06") return("PNWAFC05");
		if (name == "TKAAFC05") return("TKAAFC06");
		if (name == "TKAAFC06") return("TKAAFC05");
		return(std::string(name));
	}

	inline std::string Transpose_Prop(std::string_view name)
	{
		static constexpr std::array<std::pair<std::string_view, std::string_view>, 30> PAIRS = {{
			{"PNWARL03", "PNWARL04"},
			{"PNWAFC01", "PNWAFC02"},
			{"PNWAFC03", "PNWAFC04"},
			{"PNWAFC07", "PNWAFC08"},
			{"PNWATG01", "PNWATG02"},
			{"PNWBARR01", "PNWBARR02"},
			{"PNWPLN1X", "PNWPLN1Y"},
			{"PNWPLN2X", "PNWPLN2Y"},
			{"PNWPLN3X", "PNWPLN3Y"},
			{"TKAARL03", "TKAARL04"},
			{"TKAALS01", "TKAALS02"},
			{"TKAAFC01", "TKAAFC02"},
			{"TKAAFC03", "TKAAFC04"},
			{"TKAAFC07", "TKAAFC08"},
			{"TKAULD01", "TKAULD02"},
			{"TKABRD1X", "TKABRD1Y"},
			{"TKACGO1X", "TKACGO1Y"},
			{"TKARDR1X", "TKARDR1Y"},
			{"TKABARR1", "TKABARR2"},
			{"TKAJBD1X", "TKAJBD1Y"},
			{"TKAILS1X", "TKAILS1Y"},
			{"TKAGPU1X", "TKAGPU1Y"},
			{"TKATXS1X", "TKATXS1Y"},
			{"TKASBG1X", "TKASBG1Y"},
			{"TKAJET1X", "TKAJET1Y"},
			{"TKAKDK1X", "TKAKDK1Y"},
			{"TKACRY1X", "TKACRY1Y"},
			{"TKACOM1X", "TKACOM1Y"},
			{"TKASST1X", "TKASST1Y"},
			{"TKASAR1X", "TKASAR1Y"}
		}};
		for (auto const & pair : PAIRS) {
			if (name == pair.first) return(std::string(pair.second));
			if (name == pair.second) return(std::string(pair.first));
		}
		return(std::string(name));
	}

	inline void Set_Tile_At(std::vector<TilePiece> & tiles, int x, int y, int set_offset, int piece)
	{
		for (TilePiece & existing : tiles) {
			if (existing.X == x && existing.Y == y) {
				existing.SetOffset = set_offset;
				existing.Piece = piece;
				return;
			}
		}
		tiles.push_back({x, y, set_offset, piece});
	}

	inline void Add_Apron_Rect(std::vector<TilePiece> & tiles, int x0, int y0, int w, int h,
		std::vector<TilePiece> const & overrides = {})
	{
		for (int dy = 0; dy < h; dy++) {
			for (int dx = 0; dx < w; dx++) {
				bool const n_ed = (dy == 0);
				bool const s_ed = (dy == h - 1);
				bool const w_ed = (dx == 0);
				bool const e_ed = (dx == w - 1);
				int piece = 1;
				if (n_ed && e_ed) piece = 9;
				else if (e_ed && s_ed) piece = 10;
				else if (s_ed && w_ed) piece = 11;
				else if (w_ed && n_ed) piece = 12;
				else if (n_ed) piece = 5;
				else if (e_ed) piece = 6;
				else if (s_ed) piece = 7;
				else if (w_ed) piece = 8;
				Set_Tile_At(tiles, x0 + dx, y0 + dy, 2, piece);
			}
		}
		for (TilePiece const & ov : overrides) {
			Set_Tile_At(tiles, x0 + ov.X, y0 + ov.Y, ov.SetOffset, ov.Piece);
		}
	}

	inline Blueprint Transpose_Blueprint(Blueprint const & src)
	{
		Blueprint out;
		out.Kind = src.Kind;
		out.RunwayAxis = src.RunwayAxis == Axis::X ? Axis::Y : Axis::X;
		out.Width = src.Height;
		out.Height = src.Width;
		out.Tiles.reserve(src.Tiles.size());
		for (TilePiece const & t : src.Tiles) {
			out.Tiles.push_back({t.Y, t.X, t.SetOffset, Transpose_Tile(t.SetOffset, t.Piece)});
		}
		out.Buildings.reserve(src.Buildings.size());
		for (BuildingSpec const & b : src.Buildings) {
			bool const only_se = Is_Only_SE_Building(b.Base);
			out.Buildings.push_back({b.Base, Transpose_Side(b.Side, only_se), b.Y, b.X, b.Height, b.Width});
		}
		out.Props.reserve(src.Props.size());
		for (PropSpec const & p : src.Props) {
			out.Props.push_back({Transpose_Prop(p.Name), p.Y, p.X, p.Height, p.Width, p.Bits});
		}
		out.ThroatX = src.ThroatY;
		out.ThroatY = src.ThroatX;
		out.ThroatSide = Transpose_Road_Side(src.ThroatSide);
		return(out);
	}

	inline Blueprint Compose_Blueprint(Archetype kind, Axis axis, Style style = Style::REGIONAL)
	{
		Blueprint bp;
		bp.Kind = kind;
		bp.RunwayAxis = Axis::X;

		if (style == Style::TOKYO) {
			if (kind == Archetype::MUNICIPAL) {
				// Metropolitan Haneda Blue-Zone International Airport Hub (28x20):
				// Full-length parallel taxiway Alpha, 3 rapid-exit runway connectors, dual concourse piers,
				// 4 jetbridges, MRO + maintenance hangars, air-cargo hub, transit skybridge deck, cogen power,
				// bulk tank farm, ARFF station, jet-blast deflectors, high-mast floodlights, ILS & VOR/DME.
				bp.Width = 28;
				bp.Height = 20;
				int const rx0 = 3, rx1 = 24, ry = 15;

				for (int ty = 0; ty <= 5; ty++) {
					Set_Tile_At(bp.Tiles, 14, ty, 2, 18);
				}
				bp.ThroatX = 14;
				bp.ThroatY = 0;
				bp.ThroatSide = RMGRoads::NORTH;

				Add_Apron_Rect(bp.Tiles, 2, 6, 24, 5, {
					{2, 1, 2, 2}, {5, 1, 2, 3}, {8, 1, 2, 3}, {11, 2, 2, 2},
					{13, 1, 2, 3}, {16, 1, 2, 3}, {19, 1, 2, 4}, {21, 2, 2, 2}
				});
				Set_Tile_At(bp.Tiles, 14, 6, 2, 1);
				for (int ac : {4, 11, 17, 23}) {
					Set_Tile_At(bp.Tiles, ac, 10, 2, 1);
					Set_Tile_At(bp.Tiles, ac, 11, 1, 2);
				}

				// Parallel Taxiway Alpha (y=12) with seamless staggered tees (12=NES, 11=NEW, 13=ESW, 14=NSW)
				Set_Tile_At(bp.Tiles, 4, 12, 1, 12);
				Set_Tile_At(bp.Tiles, 23, 12, 1, 14);
				for (int x = 5; x <= 22; x++) {
					int const p = (x == 11 || x == 17) ? 11 : (x == 14 ? 13 : 1);
					Set_Tile_At(bp.Tiles, x, 12, 1, p);
				}
				for (int rc : {4, 14, 23}) {
					Set_Tile_At(bp.Tiles, rc, 13, 1, 2);
					Set_Tile_At(bp.Tiles, rc, 14, 1, 5);
				}

				// 22-cell grooved runway (x=3..24, y=15..17)
				Set_Tile_At(bp.Tiles, rx0, ry + 1, 0, 13);
				Set_Tile_At(bp.Tiles, rx1, ry + 1, 0, 14);
				for (int x = rx0 + 1; x < rx1; x++) {
					bool const is_thr = (x == rx0 + 1 || x == rx1 - 1);
					bool const is_aim = (x == rx0 + 3 || x == rx1 - 3);
					if (is_thr) {
						Set_Tile_At(bp.Tiles, x, ry, 0, 4);
						Set_Tile_At(bp.Tiles, x, ry + 1, 0, 5);
						Set_Tile_At(bp.Tiles, x, ry + 2, 0, 4);
					} else {
						Set_Tile_At(bp.Tiles, x, ry, 0, (x == 4 || x == 14 || x == 23) ? 21 : 1);
						Set_Tile_At(bp.Tiles, x, ry + 1, 0, is_aim ? 6 : ((x % 2 == 1) ? 19 : 2));
						Set_Tile_At(bp.Tiles, x, ry + 2, 0, 3);
					}
				}

				// 12 major airport hub buildings (all 11 Tokyo Airport models represented!)
				bp.Buildings.push_back({"TKAHNG", 'S', 2, 1, 3, 2});
				bp.Buildings.push_back({"TKAPRK", 'S', 7, 1, 4, 2});
				bp.Buildings.push_back({"TKAPWR", 'S', 16, 1, 3, 2});
				bp.Buildings.push_back({"TKATNK", 'S', 20, 1, 3, 2});
				bp.Buildings.push_back({"TKAFUL", 'S', 24, 2, 2, 1});
				bp.Buildings.push_back({"TKAMNT", 'S', 1, 3, 4, 3});
				bp.Buildings.push_back({"TKATWR", 'S', 5, 4, 2, 2});
				bp.Buildings.push_back({"TKACNC", 'S', 7, 4, 4, 2});
				bp.Buildings.push_back({"TKATRM", 'S', 11, 4, 2, 2});
				bp.Buildings.push_back({"TKACNC", 'S', 15, 4, 4, 2});
				bp.Buildings.push_back({"TKACGO", 'S', 19, 4, 4, 2});
				bp.Buildings.push_back({"TKAARF", 'S', 23, 4, 3, 2});

				// Landside perimeter security fence + automated gates + elevated glazed skybridge
				bp.Props.push_back({"TKAAFC05", 1, 0, 1, 1, 7});
				for (int fx : {2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25}) {
					bp.Props.push_back({"TKAAFC01", fx, 0, 1, 1, 7});
				}
				bp.Props.push_back({"TKAAFC03", 13, 0, 1, 1, 4});
				bp.Props.push_back({"TKAAFC03", 15, 0, 1, 1, 4});
				bp.Props.push_back({"TKAAFC06", 26, 0, 1, 1, 7});
				bp.Props.push_back({"TKASBG1X", 11, 2, 3, 1, 7});

				// Apron infrastructure: 4 jetbridges, ULD cargo platform, GPU stanchions, blast deflectors, high-mast floodlights
				bp.Props.push_back({"TKAFLG01", 2, 6, 1, 1, 4});
				bp.Props.push_back({"TKAFLG01", 13, 6, 1, 1, 4});
				bp.Props.push_back({"TKAFLG01", 25, 6, 1, 1, 4});
				bp.Props.push_back({"TKAFLG01", 4, 8, 1, 1, 4});
				bp.Props.push_back({"TKAFLG01", 12, 9, 1, 1, 4});
				bp.Props.push_back({"TKAFLG01", 18, 9, 1, 1, 4});
				bp.Props.push_back({"TKABRD1X", 7, 6, 2, 2, 7});
				bp.Props.push_back({"TKABRD1X", 10, 6, 2, 2, 7});
				bp.Props.push_back({"TKABRD1X", 15, 6, 2, 2, 7});
				bp.Props.push_back({"TKABRD1X", 18, 6, 2, 2, 7});
				bp.Props.push_back({"TKACGO1X", 20, 6, 2, 2, 7});
				bp.Props.push_back({"TKAULD01", 22, 6, 1, 1, 4});
				bp.Props.push_back({"TKAULD01", 22, 7, 1, 1, 4});
				for (int gx : {6, 12, 17, 23}) {
					bp.Props.push_back({"TKAGPU1X", gx, 7, 1, 1, 4});
				}
				bp.Props.push_back({"TKAJBD1X", 2, 8, 2, 1, 7});
				bp.Props.push_back({"TKAJBD1X", 23, 8, 2, 1, 7});
				// Parked GDI-inspired 2030 Blue-Zone fleet on Haneda apron stands (spaced clear of wings & all 4 taxiway exits)
				bp.Props.push_back({"TKACRY1X", 3, 6, 3, 2, 7});
				bp.Props.push_back({"TKAJET1X", 6, 8, 3, 3, 7});
				bp.Props.push_back({"TKACOM1X", 10, 8, 2, 2, 7});
				bp.Props.push_back({"TKASST1X", 14, 8, 3, 3, 7});
				bp.Props.push_back({"TKAKDK1X", 19, 8, 3, 3, 7});
				bp.Props.push_back({"TKASAR1X", 24, 9, 2, 2, 7});

				// Instrument strip: ICAO taxiway signs, blue edge LEDs, swaying windsock, AWOS mast
				for (int sx : {3, 13, 22}) bp.Props.push_back({"TKATXS1X", sx, 13, 1, 1, 0});
				for (int tx : {5, 15, 24}) bp.Props.push_back({"TKAARL02", tx, 13, 1, 1, 0});
				bp.Props.push_back({"TKAWND01", 8, 13, 1, 1, 4});
				bp.Props.push_back({"TKAWND02", 18, 13, 1, 1, 4});

				// Runway lighting, PAPI-4, Approach Strobe Crossbars, ILS Localizers, ASR-11 & VOR/DME
				bp.Props.push_back({"TKAARL03", 6, 14, 1, 1, 4});
				bp.Props.push_back({"TKAARL03", 21, 14, 1, 1, 4});
				for (int lx : {8, 11, 17, 20}) bp.Props.push_back({"TKAARL01", lx, 14, 1, 1, 0});
				for (int lx : {6, 10, 14, 18, 21}) bp.Props.push_back({"TKAARL01", lx, 18, 1, 1, 0});
				bp.Props.push_back({"TKAALS01", 2, 16, 1, 1, 0});
				bp.Props.push_back({"TKAALS01", 25, 16, 1, 1, 0});
				bp.Props.push_back({"TKAILS1Y", 0, 15, 1, 2, 4});
				bp.Props.push_back({"TKAILS1Y", 27, 15, 1, 2, 4});
				bp.Props.push_back({"TKARDR1Y", 2, 18, 2, 2, 7});
				bp.Props.push_back({"TKAVOR01", 24, 18, 2, 2, 7});
			} else if (kind == Archetype::BUSH) {
				// Haneda Regional Air-Cargo & Commuter Hub (24x17):
				// Parallel taxiway, 20-cell runway, MRO/cargo/terminal/ARFF/power/fuel/tower infrastructure.
				bp.Width = 24;
				bp.Height = 17;
				int const rx0 = 2, rx1 = 21, ry = 12;

				for (int ty = 0; ty <= 4; ty++) Set_Tile_At(bp.Tiles, 12, ty, 2, 18);
				bp.ThroatX = 12;
				bp.ThroatY = 0;
				bp.ThroatSide = RMGRoads::NORTH;

				Add_Apron_Rect(bp.Tiles, 2, 5, 20, 4, {
					{2, 1, 2, 3}, {6, 2, 2, 2}, {11, 1, 2, 3}, {15, 1, 2, 4}, {17, 2, 2, 2}
				});
				Set_Tile_At(bp.Tiles, 12, 5, 2, 1);
				for (int ac : {3, 10, 20}) {
					Set_Tile_At(bp.Tiles, ac, 8, 2, 1);
					Set_Tile_At(bp.Tiles, ac, 9, 1, 2);
				}
				Set_Tile_At(bp.Tiles, 3, 10, 1, 12);
				Set_Tile_At(bp.Tiles, 20, 10, 1, 14);
				for (int x = 4; x <= 19; x++) {
					int const p = (x == 10) ? 11 : (x == 13 ? 13 : 1);
					Set_Tile_At(bp.Tiles, x, 10, 1, p);
				}
				for (int rc : {3, 13, 20}) Set_Tile_At(bp.Tiles, rc, 11, 1, 5);

				Set_Tile_At(bp.Tiles, rx0, ry + 1, 0, 13);
				Set_Tile_At(bp.Tiles, rx1, ry + 1, 0, 14);
				for (int x = rx0 + 1; x < rx1; x++) {
					bool const is_thr = (x == rx0 + 1 || x == rx1 - 1);
					bool const is_aim = (x == rx0 + 3 || x == rx1 - 3);
					if (is_thr) {
						Set_Tile_At(bp.Tiles, x, ry, 0, 4);
						Set_Tile_At(bp.Tiles, x, ry + 1, 0, 5);
						Set_Tile_At(bp.Tiles, x, ry + 2, 0, 4);
					} else {
						Set_Tile_At(bp.Tiles, x, ry, 0, (x == 3 || x == 13 || x == 20) ? 21 : 1);
						Set_Tile_At(bp.Tiles, x, ry + 1, 0, is_aim ? 6 : ((x % 2 == 1) ? 19 : 2));
						Set_Tile_At(bp.Tiles, x, ry + 2, 0, 3);
					}
				}

				bp.Buildings.push_back({"TKATWR", 'S', 2, 3, 2, 2});
				bp.Buildings.push_back({"TKAHNG", 'S', 4, 3, 3, 2});
				bp.Buildings.push_back({"TKACGO", 'S', 7, 3, 4, 2});
				bp.Buildings.push_back({"TKATRM", 'S', 13, 3, 2, 2});
				bp.Buildings.push_back({"TKAARF", 'S', 15, 3, 3, 2});
				bp.Buildings.push_back({"TKAPWR", 'S', 18, 3, 3, 2});
				bp.Buildings.push_back({"TKAFUL", 'S', 18, 1, 2, 1});
				bp.Buildings.push_back({"TKAPRK", 'S', 7, 1, 4, 2});

				bp.Props.push_back({"TKAAFC05", 2, 0, 1, 1, 7});
				for (int fx : {3, 4, 5, 6, 8, 9, 10, 14, 15, 16, 17, 18, 19, 20}) {
					bp.Props.push_back({"TKAAFC01", fx, 0, 1, 1, 7});
				}
				bp.Props.push_back({"TKAAFC03", 11, 0, 1, 1, 4});
				bp.Props.push_back({"TKAAFC03", 13, 0, 1, 1, 4});
				bp.Props.push_back({"TKAAFC06", 21, 0, 1, 1, 7});
				bp.Props.push_back({"TKAFLG01", 2, 5, 1, 1, 4});
				bp.Props.push_back({"TKAFLG01", 21, 5, 1, 1, 4});
				bp.Props.push_back({"TKAFLG01", 11, 7, 1, 1, 4});
				bp.Props.push_back({"TKACGO1X", 7, 5, 2, 2, 7});
				bp.Props.push_back({"TKABRD1X", 13, 5, 2, 2, 7});
				bp.Props.push_back({"TKAULD01", 9, 5, 1, 1, 4});
				bp.Props.push_back({"TKAGPU1X", 15, 6, 1, 1, 4});
				bp.Props.push_back({"TKAJBD1X", 4, 7, 2, 1, 7});
				bp.Props.push_back({"TKACRY1X", 3, 5, 3, 2, 7});
				bp.Props.push_back({"TKACOM1X", 12, 7, 2, 2, 7});
				bp.Props.push_back({"TKAKDK1X", 16, 6, 3, 3, 7});
				bp.Props.push_back({"TKAWND01", 7, 11, 1, 1, 4});
				bp.Props.push_back({"TKAARL03", 5, 11, 1, 1, 4});
				bp.Props.push_back({"TKATXS1X", 12, 11, 1, 1, 0});
				bp.Props.push_back({"TKAARL02", 14, 11, 1, 1, 0});
				bp.Props.push_back({"TKAALS01", 1, 13, 1, 1, 0});
				bp.Props.push_back({"TKAALS01", 22, 13, 1, 1, 0});
				bp.Props.push_back({"TKAILS1Y", 0, 12, 1, 2, 4});
				bp.Props.push_back({"TKAILS1Y", 23, 12, 1, 2, 4});
				for (int lx : {5, 9, 15, 19}) bp.Props.push_back({"TKAARL01", lx, 15, 1, 1, 0});
				bp.Props.push_back({"TKARDR1Y", 2, 15, 2, 2, 7});
			} else {
				// GDI Blue-Zone Quarantine & Reserve Airbase (24x17):
				// Parallel taxiway, lighted X quarantine runway, TKABARR1 throat blockade, heavy MRO/concourse/tank farm.
				bp.Width = 24;
				bp.Height = 17;
				int const rx0 = 2, rx1 = 21, ry = 12;

				for (int ty = 0; ty <= 4; ty++) Set_Tile_At(bp.Tiles, 12, ty, 2, 18);
				bp.ThroatX = 12;
				bp.ThroatY = 0;
				bp.ThroatSide = RMGRoads::NORTH;

				Add_Apron_Rect(bp.Tiles, 2, 5, 20, 4, {
					{3, 1, 2, 3}, {7, 2, 2, 2}, {13, 1, 2, 3}, {16, 2, 2, 2}
				});
				Set_Tile_At(bp.Tiles, 12, 5, 2, 1);
				for (int ac : {4, 19}) {
					Set_Tile_At(bp.Tiles, ac, 8, 2, 1);
					Set_Tile_At(bp.Tiles, ac, 9, 1, 2);
				}
				Set_Tile_At(bp.Tiles, 4, 10, 1, 12);
				Set_Tile_At(bp.Tiles, 19, 10, 1, 14);
				for (int x = 5; x <= 18; x++) Set_Tile_At(bp.Tiles, x, 10, 1, x == 12 ? 13 : 1);
				for (int rc : {4, 12, 19}) Set_Tile_At(bp.Tiles, rc, 11, 1, 5);

				Set_Tile_At(bp.Tiles, rx0, ry + 1, 0, 13);
				Set_Tile_At(bp.Tiles, rx1, ry + 1, 0, 14);
				for (int x = rx0 + 1; x < rx1; x++) {
					if (x == rx0 + 1 || x == rx1 - 1) {
						Set_Tile_At(bp.Tiles, x, ry, 0, 4);
						Set_Tile_At(bp.Tiles, x, ry + 1, 0, 5);
						Set_Tile_At(bp.Tiles, x, ry + 2, 0, 4);
					} else if (x == rx0 + 2 || x == rx1 - 2) {
						Set_Tile_At(bp.Tiles, x, ry, 0, 1);
						Set_Tile_At(bp.Tiles, x, ry + 1, 0, 17);
						Set_Tile_At(bp.Tiles, x, ry + 2, 0, 3);
					} else {
						Set_Tile_At(bp.Tiles, x, ry, 0, (x == 4 || x == 12 || x == 19) ? 21 : 1);
						Set_Tile_At(bp.Tiles, x, ry + 1, 0, (x % 2 == 0) ? 19 : 2);
						Set_Tile_At(bp.Tiles, x, ry + 2, 0, 3);
					}
				}

				bp.Buildings.push_back({"TKAMNT", 'S', 2, 2, 4, 3});
				bp.Buildings.push_back({"TKACNC", 'S', 6, 3, 4, 2});
				bp.Buildings.push_back({"TKATWR", 'S', 13, 3, 2, 2});
				bp.Buildings.push_back({"TKAARF", 'S', 15, 3, 3, 2});
				bp.Buildings.push_back({"TKATNK", 'S', 18, 3, 3, 2});
				bp.Buildings.push_back({"TKAPWR", 'S', 15, 1, 3, 2});

				bp.Props.push_back({"TKABARR1", 12, 1, 1, 1, 4});
				bp.Props.push_back({"TKAAFC07", 2, 0, 1, 1, 0});
				bp.Props.push_back({"TKAAFC07", 3, 0, 1, 1, 0});
				for (int fx : {4, 5, 6, 7, 8, 9, 10, 11, 13, 14, 15, 16, 17, 18, 19, 20}) {
					bp.Props.push_back({"TKAAFC01", fx, 0, 1, 1, 7});
				}
				bp.Props.push_back({"TKAFLG01", 2, 5, 1, 1, 4});
				bp.Props.push_back({"TKAFLG01", 21, 5, 1, 1, 4});
				bp.Props.push_back({"TKACGO1X", 7, 5, 2, 2, 7});
				bp.Props.push_back({"TKAJBD1X", 15, 7, 2, 1, 7});
				bp.Props.push_back({"TKACRY1X", 3, 5, 3, 2, 7});
				bp.Props.push_back({"TKAKDK1X", 10, 6, 3, 3, 7});
				bp.Props.push_back({"TKASAR1X", 17, 6, 2, 2, 7});
				bp.Props.push_back({"TKAWND02", 8, 11, 1, 1, 4});
				bp.Props.push_back({"TKATXS1X", 11, 11, 1, 1, 0});
				for (int lx : {6, 10, 15, 18}) bp.Props.push_back({"TKAARL02", lx, 15, 1, 1, 0});
				bp.Props.push_back({"TKARDR1Y", 2, 15, 2, 2, 7});
				bp.Props.push_back({"TKAVOR01", 20, 15, 2, 2, 7});
			}
			return(axis == Axis::Y ? Transpose_Blueprint(bp) : bp);
		}

		if (kind == Archetype::MUNICIPAL) {
			bp.Width = 18;
			bp.Height = 13;
			int const rx0 = 1, rx1 = 16, ry = 9;
			int const tx_a = 5, tx_b = 12;

			Set_Tile_At(bp.Tiles, 9, 0, 2, 18);
			Set_Tile_At(bp.Tiles, 9, 1, 2, 18);
			Set_Tile_At(bp.Tiles, 9, 2, 2, 18);
			bp.ThroatX = 9;
			bp.ThroatY = 0;
			bp.ThroatSide = RMGRoads::NORTH;

			Add_Apron_Rect(bp.Tiles, 4, 3, 10, 4, {
				{2, 1, 2, 3}, {5, 2, 2, 3}, {7, 1, 2, 4},
				{1, 2, 2, 2}, {4, 1, 2, 2}, {8, 2, 2, 2}
			});
			Set_Tile_At(bp.Tiles, 9, 3, 2, 1);
			Set_Tile_At(bp.Tiles, tx_a, 6, 2, 1);
			Set_Tile_At(bp.Tiles, tx_b, 6, 2, 1);

			for (int tc : {tx_a, tx_b}) {
				Set_Tile_At(bp.Tiles, tc, 7, 1, 2);
				Set_Tile_At(bp.Tiles, tc, 8, 1, 5);
			}

			Set_Tile_At(bp.Tiles, rx0, ry + 1, 0, 13);
			Set_Tile_At(bp.Tiles, rx1, ry + 1, 0, 14);
			for (int x = rx0 + 1; x < rx1; x++) {
				bool const is_thr = (x == rx0 + 1 || x == rx1 - 1);
				bool const is_aim = (x == rx0 + 3 || x == rx1 - 3);
				if (is_thr) {
					Set_Tile_At(bp.Tiles, x, ry, 0, 4);
					Set_Tile_At(bp.Tiles, x, ry + 1, 0, 5);
					Set_Tile_At(bp.Tiles, x, ry + 2, 0, 4);
				} else {
					Set_Tile_At(bp.Tiles, x, ry, 0, (x == tx_a || x == tx_b) ? 21 : 1);
					int const mid = is_aim ? 6 : (x == 9 ? 19 : 2);
					Set_Tile_At(bp.Tiles, x, ry + 1, 0, mid);
					Set_Tile_At(bp.Tiles, x, ry + 2, 0, 3);
				}
			}

			bp.Buildings.push_back({"PTATWR", 'S', 2, 3, 2, 2});
			bp.Buildings.push_back({"PTAHNG", 'S', 5, 1, 3, 2});
			bp.Buildings.push_back({"PTAFBO", 'S', 11, 1, 2, 2});
			bp.Buildings.push_back({"PTAFUL", 'S', 14, 4, 2, 1});

			bp.Props.push_back({"PNWWND01", 8, 7, 1, 1, 4});
			bp.Props.push_back({"PNWARL03", 4, 8, 1, 1, 4});
			for (int lx : {3, 7, 10, 14}) {
				bp.Props.push_back({"PNWARL01", lx, 8, 1, 1, 0});
				bp.Props.push_back({"PNWARL01", lx, 12, 1, 1, 0});
			}
			bp.Props.push_back({"PNWATG01", 10, 4, 1, 1, 4});
			bp.Props.push_back({"PNWPLN1X", 6, 4, 2, 2, 7});
			bp.Props.push_back({"PNWPLN2Y", 14, 6, 2, 2, 7});
			bp.Props.push_back({"PNWAFC01", 3, 0, 1, 1, 7});
			bp.Props.push_back({"PNWAFC01", 4, 0, 1, 1, 7});
			bp.Props.push_back({"PNWAFC03", 8, 0, 1, 1, 4});
			bp.Props.push_back({"PNWAFC01", 10, 0, 1, 1, 7});
			bp.Props.push_back({"PNWAFC01", 13, 0, 1, 1, 7});
		} else if (kind == Archetype::BUSH) {
			bp.Width = 15;
			bp.Height = 11;
			int const rx0 = 1, rx1 = 13, ry = 7, tc = 7;

			Set_Tile_At(bp.Tiles, 8, 0, 2, 18);
			Set_Tile_At(bp.Tiles, 8, 1, 2, 18);
			Set_Tile_At(bp.Tiles, 8, 2, 2, 18);
			bp.ThroatX = 8;
			bp.ThroatY = 0;
			bp.ThroatSide = RMGRoads::NORTH;

			Add_Apron_Rect(bp.Tiles, 5, 3, 6, 3, {
				{1, 1, 2, 3}, {3, 1, 2, 2}
			});
			Set_Tile_At(bp.Tiles, 8, 3, 2, 1);
			Set_Tile_At(bp.Tiles, tc, 5, 2, 1);
			Set_Tile_At(bp.Tiles, tc, 6, 1, 5);

			Set_Tile_At(bp.Tiles, rx0, ry + 1, 0, 13);
			Set_Tile_At(bp.Tiles, rx1, ry + 1, 0, 14);
			for (int x = rx0 + 1; x < rx1; x++) {
				bool const is_thr = (x == rx0 + 1 || x == rx1 - 1);
				if (is_thr) {
					Set_Tile_At(bp.Tiles, x, ry, 0, 4);
					Set_Tile_At(bp.Tiles, x, ry + 1, 0, 5);
					Set_Tile_At(bp.Tiles, x, ry + 2, 0, 4);
				} else {
					Set_Tile_At(bp.Tiles, x, ry, 0, x == tc ? 21 : 1);
					Set_Tile_At(bp.Tiles, x, ry + 1, 0, (x == 5 || x == 8 || x == 10) ? 19 : 2);
					Set_Tile_At(bp.Tiles, x, ry + 2, 0, 3);
				}
			}

			bp.Buildings.push_back({"PTAHNG", 'S', 4, 1, 3, 2});
			bp.Buildings.push_back({"PTAFBO", 'S', 9, 1, 2, 2});
			bp.Buildings.push_back({"PTAFUL", 'S', 11, 4, 2, 1});

			bp.Props.push_back({"PNWWND01", 5, 6, 1, 1, 4});
			for (int lx : {4, 9, 11}) {
				bp.Props.push_back({"PNWARL01", lx, 10, 1, 1, 0});
			}
			bp.Props.push_back({"PNWARL02", 6, 6, 1, 1, 0});
			bp.Props.push_back({"PNWATG01", 9, 4, 1, 1, 4});
			bp.Props.push_back({"PNWPLN1X", 2, 3, 2, 2, 7});
		} else {
			bp.Width = 16;
			bp.Height = 12;
			int const rx0 = 1, rx1 = 14, ry = 8, tc = 7;

			Set_Tile_At(bp.Tiles, 8, 0, 2, 18);
			Set_Tile_At(bp.Tiles, 8, 1, 2, 18);
			Set_Tile_At(bp.Tiles, 8, 2, 2, 18);
			bp.ThroatX = 8;
			bp.ThroatY = 0;
			bp.ThroatSide = RMGRoads::NORTH;

			Add_Apron_Rect(bp.Tiles, 4, 3, 8, 4, {
				{2, 1, 2, 3}, {4, 2, 2, 2}, {6, 1, 2, 2}
			});
			Set_Tile_At(bp.Tiles, 8, 3, 2, 1);
			Set_Tile_At(bp.Tiles, tc, 6, 2, 1);
			Set_Tile_At(bp.Tiles, tc, 7, 1, 5);

			Set_Tile_At(bp.Tiles, rx0, ry + 1, 0, 13);
			Set_Tile_At(bp.Tiles, rx1, ry + 1, 0, 14);
			for (int x = rx0 + 1; x < rx1; x++) {
				if (x == rx0 + 1 || x == rx1 - 1) {
					Set_Tile_At(bp.Tiles, x, ry, 0, 4);
					Set_Tile_At(bp.Tiles, x, ry + 1, 0, 5);
					Set_Tile_At(bp.Tiles, x, ry + 2, 0, 4);
				} else if (x == rx0 + 2 || x == rx1 - 2) {
					Set_Tile_At(bp.Tiles, x, ry, 0, 1);
					Set_Tile_At(bp.Tiles, x, ry + 1, 0, 17);
					Set_Tile_At(bp.Tiles, x, ry + 2, 0, 3);
				} else {
					Set_Tile_At(bp.Tiles, x, ry, 0, x == tc ? 21 : 1);
					Set_Tile_At(bp.Tiles, x, ry + 1, 0, (x % 2 == 0) ? 19 : 2);
					Set_Tile_At(bp.Tiles, x, ry + 2, 0, 3);
				}
			}

			bp.Buildings.push_back({"PTAHNG", 'S', 4, 1, 3, 2});
			bp.Buildings.push_back({"PTAFBO", 'S', 10, 1, 2, 2});

			bp.Props.push_back({"PNWWND02", 5, 7, 1, 1, 4});
			for (int lx : {4, 8, 11}) {
				bp.Props.push_back({"PNWARL02", lx, 11, 1, 1, 0});
			}
			bp.Props.push_back({"PNWBARR01", 8, 1, 1, 1, 4});
			bp.Props.push_back({"PNWAFC07", 2, 0, 1, 1, 0});
			bp.Props.push_back({"PNWAFC07", 3, 0, 1, 1, 0});
			bp.Props.push_back({"PNWAFC01", 7, 0, 1, 1, 7});
			bp.Props.push_back({"PNWAFC01", 9, 0, 1, 1, 7});
			bp.Props.push_back({"PNWPLN3X", 5, 4, 2, 2, 7});
			bp.Props.push_back({"PNWPLN2Y", 12, 4, 2, 2, 7});
		}

		return(axis == Axis::Y ? Transpose_Blueprint(bp) : bp);
	}

	// Compact 18x13 Tokyo regional commuter strip fallback for tight Medium/Rot180 maps where 24x17 cannot fit symmetrically.
	// Uses only verified existing Tokyo airport tiles (Sets 212..214), buildings (TKATWR, TKAHNG, TKATRM, TKAFUL),
	// and props (TKAAFC*, TKAFLG01, TKACOM1X, TKASAR1X, TKAWND01, TKAARL01..03, TKATXS1X).
	inline Blueprint Compose_Tokyo_Compact_Strip(Axis axis)
	{
		Blueprint bp;
		bp.Kind = Archetype::BUSH;
		bp.RunwayAxis = Axis::X;
		bp.Width = 18;
		bp.Height = 13;
		int const rx0 = 1, rx1 = 16, ry = 9;
		int const tx_a = 5, tx_b = 12;

		for (int ty = 0; ty <= 2; ty++) {
			Set_Tile_At(bp.Tiles, 9, ty, 2, 18);
		}
		bp.ThroatX = 9;
		bp.ThroatY = 0;
		bp.ThroatSide = RMGRoads::NORTH;

		Add_Apron_Rect(bp.Tiles, 4, 3, 10, 4, {
			{2, 1, 2, 3}, {5, 2, 2, 3}, {7, 1, 2, 4},
			{1, 2, 2, 2}, {4, 1, 2, 2}, {8, 2, 2, 2}
		});
		Set_Tile_At(bp.Tiles, 9, 3, 2, 1);
		Set_Tile_At(bp.Tiles, tx_a, 6, 2, 1);
		Set_Tile_At(bp.Tiles, tx_b, 6, 2, 1);

		for (int tc : {tx_a, tx_b}) {
			Set_Tile_At(bp.Tiles, tc, 7, 1, 2);
			Set_Tile_At(bp.Tiles, tc, 8, 1, 5);
		}

		Set_Tile_At(bp.Tiles, rx0, ry + 1, 0, 13);
		Set_Tile_At(bp.Tiles, rx1, ry + 1, 0, 14);
		for (int x = rx0 + 1; x < rx1; x++) {
			bool const is_thr = (x == rx0 + 1 || x == rx1 - 1);
			bool const is_aim = (x == rx0 + 3 || x == rx1 - 3);
			if (is_thr) {
				Set_Tile_At(bp.Tiles, x, ry, 0, 4);
				Set_Tile_At(bp.Tiles, x, ry + 1, 0, 5);
				Set_Tile_At(bp.Tiles, x, ry + 2, 0, 4);
			} else {
				Set_Tile_At(bp.Tiles, x, ry, 0, (x == tx_a || x == tx_b) ? 21 : 1);
				Set_Tile_At(bp.Tiles, x, ry + 1, 0, is_aim ? 6 : ((x % 2 == 1) ? 19 : 2));
				Set_Tile_At(bp.Tiles, x, ry + 2, 0, 3);
			}
		}

		bp.Buildings.push_back({"TKATWR", 'S', 2, 3, 2, 2});
		bp.Buildings.push_back({"TKAHNG", 'S', 5, 1, 3, 2});
		bp.Buildings.push_back({"TKATRM", 'S', 11, 1, 2, 2});
		bp.Buildings.push_back({"TKAFUL", 'S', 14, 4, 2, 1});

		bp.Props.push_back({"TKAAFC05", 2, 0, 1, 1, 7});
		for (int fx : {3, 4, 5, 6, 7, 11, 12, 13, 14}) {
			bp.Props.push_back({"TKAAFC01", fx, 0, 1, 1, 7});
		}
		bp.Props.push_back({"TKAAFC03", 8, 0, 1, 1, 4});
		bp.Props.push_back({"TKAAFC03", 10, 0, 1, 1, 4});
		bp.Props.push_back({"TKAAFC06", 15, 0, 1, 1, 7});

		bp.Props.push_back({"TKAFLG01", 4, 3, 1, 1, 4});
		bp.Props.push_back({"TKAFLG01", 13, 3, 1, 1, 4});
		bp.Props.push_back({"TKACOM1X", 6, 4, 2, 2, 7});
		bp.Props.push_back({"TKASAR1X", 10, 4, 2, 2, 7});

		bp.Props.push_back({"TKATXS1X", 6, 7, 1, 1, 0});
		bp.Props.push_back({"TKAWND01", 8, 7, 1, 1, 4});
		bp.Props.push_back({"TKAARL02", 11, 7, 1, 1, 0});
		bp.Props.push_back({"TKAARL03", 4, 8, 1, 1, 4});
		for (int lx : {3, 7, 10, 14}) {
			bp.Props.push_back({"TKAARL01", lx, 8, 1, 1, 0});
			bp.Props.push_back({"TKAARL01", lx, 12, 1, 1, 0});
		}

		return(axis == Axis::Y ? Transpose_Blueprint(bp) : bp);
	}

	struct PlacedCopy
	{
		int X0 = 0;
		int Y0 = 0;
		int Width = 0;
		int Height = 0;
		Axis RunwayAxis = Axis::X;
		std::vector<TilePiece> Tiles;
		std::vector<BuildingSpec> Buildings;
		std::vector<PropSpec> Props;
		int ThroatX = 0;
		int ThroatY = 0;
		int ThroatSide = RMGRoads::NORTH;
	};

	inline PlacedCopy Transform_Blueprint_Copy(Blueprint const & bp, int x0, int y0, int center_sum, RMGSymmetry::Mode mode, int copy)
	{
		bool const do_rot = (copy == 1 || copy == 3) && mode != RMGSymmetry::Mode::None;
		bool const do_swap = (copy == 2 || copy == 3) && mode == RMGSymmetry::Mode::FourWay;

		PlacedCopy out;
		RMGSymmetry::Point const origin = RMGSymmetry::Transform_Footprint({x0, y0}, bp.Width, bp.Height, center_sum, mode, copy);
		out.X0 = origin.X;
		out.Y0 = origin.Y;
		out.Width = do_swap ? bp.Height : bp.Width;
		out.Height = do_swap ? bp.Width : bp.Height;
		out.RunwayAxis = do_swap ? (bp.RunwayAxis == Axis::X ? Axis::Y : Axis::X) : bp.RunwayAxis;

		out.Tiles.reserve(bp.Tiles.size());
		for (TilePiece const & t : bp.Tiles) {
			RMGSymmetry::Point const p = RMGSymmetry::Transform_Cell({x0 + t.X, y0 + t.Y}, center_sum, mode, copy);
			int piece = t.Piece;
			if (do_swap) piece = Transpose_Tile(t.SetOffset, piece);
			if (do_rot) piece = Twin_Tile_180(t.SetOffset, piece);
			out.Tiles.push_back({p.X, p.Y, t.SetOffset, piece});
		}

		out.Buildings.reserve(bp.Buildings.size());
		for (BuildingSpec const & b : bp.Buildings) {
			RMGSymmetry::Point const p = RMGSymmetry::Transform_Footprint({x0 + b.X, y0 + b.Y}, b.Width, b.Height, center_sum, mode, copy);
			bool const only_se = Is_Only_SE_Building(b.Base);
			char side = b.Side;
			if (do_swap) side = Transpose_Side(side, only_se);
			if (do_rot) side = Twin_Side_180(side, only_se);
			out.Buildings.push_back({b.Base, side, p.X, p.Y, do_swap ? b.Height : b.Width, do_swap ? b.Width : b.Height});
		}

		out.Props.reserve(bp.Props.size());
		for (PropSpec const & pr : bp.Props) {
			RMGSymmetry::Point const p = RMGSymmetry::Transform_Footprint({x0 + pr.X, y0 + pr.Y}, pr.Width, pr.Height, center_sum, mode, copy);
			std::string name = pr.Name;
			if (do_swap) name = Transpose_Prop(name);
			if (do_rot) name = Twin_Prop_180(name);
			out.Props.push_back({name, p.X, p.Y, do_swap ? pr.Height : pr.Width, do_swap ? pr.Width : pr.Height, pr.Bits});
		}

		RMGSymmetry::Point const th = RMGSymmetry::Transform_Cell({x0 + bp.ThroatX, y0 + bp.ThroatY}, center_sum, mode, copy);
		out.ThroatX = th.X;
		out.ThroatY = th.Y;
		int tside = bp.ThroatSide;
		if (do_swap) tside = Transpose_Road_Side(tside);
		if (do_rot) tside = Twin_Road_Side_180(tside);
		out.ThroatSide = tside;
		return(out);
	}

	inline bool Boxes_Overlap_With_Gap(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh, int gap)
	{
		return(ax < bx + bw + gap && ax + aw + gap > bx && ay < by + bh + gap && ay + ah + gap > by);
	}

	inline bool Clear_Of_Start(int x0, int y0, int w, int h, int px, int py)
	{
		int const dx = std::max({0, x0 - px, px - (x0 + w - 1)});
		int const dy = std::max({0, y0 - py, py - (y0 + h - 1)});
		return(dx * dx + dy * dy >= START_ROOM * START_ROOM);
	}


	// Keep the weighted choice first. Only another enabled, smaller strip can follow it.
	inline Archetype Smaller_Strip(Config const & cfg, Archetype first)
	{
		if (first != Archetype::BUSH && cfg.BushWeight > 0) return(Archetype::BUSH);
		if (first == Archetype::MUNICIPAL && cfg.ClosedWeight > 0) return(Archetype::CLOSED);
		return(first);
	}


	inline double Box_Point_Distance(int x0, int y0, int w, int h, int px, int py)
	{
		int const dx = std::max({0, x0 - px, px - (x0 + w - 1)});
		int const dy = std::max({0, y0 - py, py - (y0 + h - 1)});
		return(std::hypot(static_cast<double>(dx), static_cast<double>(dy)));
	}

	template<class PassFn>
	bool Verify_Open_Two_Cell_Ring(PassFn && passable, int x0, int y0, int w, int h)
	{
		int const rw = w + 4;
		int const rh = h + 4;
		std::vector<unsigned char> ring((size_t)rw * rh, 0);
		std::vector<unsigned char> seen((size_t)rw * rh, 0);
		int total = 0;
		int sx = -1;
		int sy = -1;
		for (int ly = 0; ly < rh; ly++) {
			for (int lx = 0; lx < rw; lx++) {
				if (lx >= 2 && lx < w + 2 && ly >= 2 && ly < h + 2) {
					continue;
				}
				if (!passable(x0 - 2 + lx, y0 - 2 + ly)) {
					return(false);
				}
				ring[(size_t)ly * rw + lx] = 1;
				if (sx < 0) {
					sx = lx;
					sy = ly;
				}
				total++;
			}
		}
		if (total <= 0) {
			return(false);
		}
		std::deque<std::pair<int, int>> q;
		q.push_back({sx, sy});
		seen[(size_t)sy * rw + sx] = 1;
		int reached = 0;
		static constexpr int DX[4] = {1, -1, 0, 0};
		static constexpr int DY[4] = {0, 0, 1, -1};
		while (!q.empty()) {
			auto const [cx, cy] = q.front();
			q.pop_front();
			reached++;
			for (int d = 0; d < 4; d++) {
				int const nx = cx + DX[d];
				int const ny = cy + DY[d];
				if (nx < 0 || ny < 0 || nx >= rw || ny >= rh) continue;
				size_t const idx = (size_t)ny * rw + nx;
				if (ring[idx] != 0 && seen[idx] == 0) {
					seen[idx] = 1;
					q.push_back({nx, ny});
				}
			}
		}
		return(reached == total);
	}

	template<class Roll>
	Archetype Choose_Archetype(Config const & cfg, Roll && roll)
	{
		int const wm = std::max(0, cfg.MunicipalWeight);
		int const wb = std::max(0, cfg.BushWeight);
		int const wc = std::max(0, cfg.ClosedWeight);
		int const total = wm + wb + wc;
		if (total <= 0) {
			return(Archetype::MUNICIPAL);
		}
		int const pick = roll(0, total - 1);
		if (pick < wm) return(Archetype::MUNICIPAL);
		if (pick < wm + wb) return(Archetype::BUSH);
		return(Archetype::CLOSED);
	}

	inline char const * Archetype_Name(Archetype kind)
	{
		switch (kind) {
			case Archetype::MUNICIPAL: return("municipal");
			case Archetype::BUSH: return("bush");
			case Archetype::CLOSED: return("closed");
			default: return("unknown");
		}
	}
}
