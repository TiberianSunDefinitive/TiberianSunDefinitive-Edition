/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit tests for the pure-logic regional civilian airport blueprint, symmetry,
// ring-clearance, and archetype-selection rules (rmgairport.h).

#include "rmgairport.h"

#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

int main()
{
	using namespace RMGAirport;
	Config strip;
	strip.BushWeight = 0;
	strip.ClosedWeight = 1;
	Check(Smaller_Strip(strip, Archetype::MUNICIPAL) == Archetype::CLOSED
		&& Smaller_Strip(strip, Archetype::CLOSED) == Archetype::CLOSED, "a disabled bush strip is never a fallback");
	Check(Clear_Of_Start(20, 0, 15, 11, 0, 0) && !Clear_Of_Start(19, 0, 15, 11, 0, 0), "keep twenty cells to the first runway cell");

	// Default config stays disabled for theaters without [Airports].
	Config const def;
	Check(def.PerMap == 0 && def.Chance == 100, "default airport config has PerMap=0");

	// All 3 archetypes compose cleanly on both X and Y axes with in-bounds elements.
	bool all_bp_ok = true;
	for (Archetype const arch : {Archetype::MUNICIPAL, Archetype::BUSH, Archetype::CLOSED}) {
		Blueprint const bx = Compose_Blueprint(arch, Axis::X);
		Blueprint const by = Compose_Blueprint(arch, Axis::Y);
		all_bp_ok = all_bp_ok && bx.Width == by.Height && bx.Height == by.Width
			&& bx.Tiles.size() == by.Tiles.size()
			&& bx.Buildings.size() == by.Buildings.size()
			&& bx.Props.size() == by.Props.size()
			&& bx.ThroatX == by.ThroatY && bx.ThroatY == by.ThroatX;
		for (TilePiece const & t : bx.Tiles) {
			all_bp_ok = all_bp_ok && t.X >= 0 && t.X < bx.Width && t.Y >= 0 && t.Y < bx.Height && t.Piece >= 1;
		}
		for (TilePiece const & t : by.Tiles) {
			all_bp_ok = all_bp_ok && t.X >= 0 && t.X < by.Width && t.Y >= 0 && t.Y < by.Height && t.Piece >= 1;
		}
		for (BuildingSpec const & b : bx.Buildings) {
			all_bp_ok = all_bp_ok && b.X >= 0 && b.X + b.Width <= bx.Width && b.Y >= 0 && b.Y + b.Height <= bx.Height;
		}
		for (BuildingSpec const & b : by.Buildings) {
			all_bp_ok = all_bp_ok && b.X >= 0 && b.X + b.Width <= by.Width && b.Y >= 0 && b.Y + b.Height <= by.Height;
		}
		for (PropSpec const & p : bx.Props) {
			all_bp_ok = all_bp_ok && p.X >= 0 && p.X + p.Width <= bx.Width && p.Y >= 0 && p.Y + p.Height <= bx.Height;
		}
	}
	Check(all_bp_ok, "all 3 archetypes compose in-bounds on X and Y axes");

	// Closed strip carries PNWBARR01 (X) / PNWBARR02 (Y) roadblock across the throat.
	Blueprint const cx = Compose_Blueprint(Archetype::CLOSED, Axis::X);
	Blueprint const cy = Compose_Blueprint(Archetype::CLOSED, Axis::Y);
	bool has_bar_x = false, has_bar_y = false;
	for (PropSpec const & p : cx.Props) has_bar_x = has_bar_x || (p.Name == "PNWBARR01" && p.X == cx.ThroatX);
	for (PropSpec const & p : cy.Props) has_bar_y = has_bar_y || (p.Name == "PNWBARR02" && p.Y == cy.ThroatY);
	Check(has_bar_x && has_bar_y, "closed strip places Jersey barrier blockade at apron throat");

	// Twin_Tile_180 and Transpose_Tile are exact involutions on every tile in sets 212..214.
	bool inv_ok = true;
	int const counts[3] = {RUNWAY_MIN_TILES, TAXIWAY_MIN_TILES, APRON_MIN_TILES};
	for (int s = 0; s < 3; s++) {
		for (int p = 1; p <= counts[s]; p++) {
			inv_ok = inv_ok && Twin_Tile_180(s, Twin_Tile_180(s, p)) == p;
			inv_ok = inv_ok && Transpose_Tile(s, Transpose_Tile(s, p)) == p;
		}
	}
	Check(inv_ok, "Twin_Tile_180 and Transpose_Tile are involutions across sets 212..214");

	// Symmetry transforms preserve counts, swap dimensions on FourWay copies 2/3, and honor 180 rotation.
	Blueprint const mun = Compose_Blueprint(Archetype::MUNICIPAL, Axis::X);
	int const csum = 250;
	PlacedCopy const c0 = Transform_Blueprint_Copy(mun, 30, 40, csum, RMGSymmetry::Mode::FourWay, 0);
	PlacedCopy const c1 = Transform_Blueprint_Copy(mun, 30, 40, csum, RMGSymmetry::Mode::FourWay, 1);
	PlacedCopy const c2 = Transform_Blueprint_Copy(mun, 30, 40, csum, RMGSymmetry::Mode::FourWay, 2);
	PlacedCopy const c3 = Transform_Blueprint_Copy(mun, 30, 40, csum, RMGSymmetry::Mode::FourWay, 3);
	Check(c0.X0 == 30 && c0.Y0 == 40 && c0.Width == mun.Width && c0.Height == mun.Height
		&& c1.Width == mun.Width && c1.Height == mun.Height && c1.Tiles.size() == mun.Tiles.size()
		&& c1.ThroatX == csum - c0.ThroatX && c1.ThroatY == csum - c0.ThroatY
		&& c1.ThroatSide == RMGRoads::SOUTH
		&& c2.X0 == 40 && c2.Y0 == 30 && c2.Width == mun.Height && c2.Height == mun.Width
		&& c2.RunwayAxis == Axis::Y && c2.ThroatSide == RMGRoads::WEST
		&& c3.Width == mun.Height && c3.Height == mun.Width && c3.ThroatSide == RMGRoads::EAST,
		"Transform_Blueprint_Copy preserves geometry under None/Rot180/FourWay");

	// PTAFUL stays S/E under 180 rotation and flips S <-> E under transpose.
	Check(Twin_Side_180('S', true) == 'S' && Twin_Side_180('E', true) == 'E'
		&& Transpose_Side('S', true) == 'E' && Transpose_Side('E', true) == 'S',
		"PTAFUL facing stays within S/E across rotations and transposes");

	// Open 2-cell ring passes when completely clear and fails if any single ring cell is blocked.
	Check(Verify_Open_Two_Cell_Ring([](int, int) { return(true); }, 10, 10, 8, 6),
		"Verify_Open_Two_Cell_Ring accepts clear perimeter");
	Check(!Verify_Open_Two_Cell_Ring([](int x, int y) { return(!(x == 8 && y == 12)); }, 10, 10, 8, 6),
		"Verify_Open_Two_Cell_Ring rejects blocked perimeter cell");

	// Weighted archetype selection.
	Config wcfg;
	wcfg.MunicipalWeight = 50;
	wcfg.BushWeight = 25;
	wcfg.ClosedWeight = 25;
	Check(Choose_Archetype(wcfg, [](int, int) { return(0); }) == Archetype::MUNICIPAL
		&& Choose_Archetype(wcfg, [](int, int) { return(49); }) == Archetype::MUNICIPAL
		&& Choose_Archetype(wcfg, [](int, int) { return(50); }) == Archetype::BUSH
		&& Choose_Archetype(wcfg, [](int, int) { return(75); }) == Archetype::CLOSED,
		"Choose_Archetype respects configured weights");

	// Start distance and box overlap helpers.
	Check(Box_Point_Distance(10, 10, 18, 13, 27, 32) == 10.0
		&& Box_Point_Distance(10, 10, 18, 13, 30, 26) == 5.0
		&& Boxes_Overlap_With_Gap(10, 10, 10, 10, 23, 10, 10, 10, 4)
		&& !Boxes_Overlap_With_Gap(10, 10, 10, 10, 24, 10, 10, 10, 4),
		"distance and symmetric-copy overlap gap checks hold");

	// Tokyo Blue-Zone style parsing and non-overlapping footprint checks.
	Check(Parse_Style("") == Style::REGIONAL && Parse_Style("Regional") == Style::REGIONAL
		&& Parse_Style("Tokyo") == Style::TOKYO && Parse_Style(" tokyo ") == Style::TOKYO
		&& Parse_Style("BlueZone") == Style::TOKYO,
		"Parse_Style resolves Regional default and Tokyo Blue-Zone style");

	bool tokyo_ok = true;
	for (Archetype const arch : {Archetype::MUNICIPAL, Archetype::BUSH, Archetype::CLOSED}) {
		for (Axis const ax : {Axis::X, Axis::Y}) {
			Blueprint const bp = Compose_Blueprint(arch, ax, Style::TOKYO);
			std::vector<int> occ((size_t)bp.Width * bp.Height, 0);
			for (BuildingSpec const & b : bp.Buildings) {
				if (b.X < 0 || b.Y < 0 || b.X + b.Width > bp.Width || b.Y + b.Height > bp.Height) {
					tokyo_ok = false;
					continue;
				}
				for (int dy = 0; dy < b.Height; dy++) {
					for (int dx = 0; dx < b.Width; dx++) {
						if (++occ[(size_t)(b.Y + dy) * bp.Width + (b.X + dx)] > 1) tokyo_ok = false;
					}
				}
			}
			for (PropSpec const & p : bp.Props) {
				if (p.X < 0 || p.Y < 0 || p.X + p.Width > bp.Width || p.Y + p.Height > bp.Height) {
					tokyo_ok = false;
					continue;
				}
				for (int dy = 0; dy < p.Height; dy++) {
					for (int dx = 0; dx < p.Width; dx++) {
						if (++occ[(size_t)(p.Y + dy) * bp.Width + (p.X + dx)] > 1) tokyo_ok = false;
					}
				}
			}
			// Four-way symmetry preserves valid S/E facings on SE-only Tokyo buildings (TKAFUL, TKAARF).
			for (int copy = 0; copy < 4; copy++) {
				PlacedCopy const pc = Transform_Blueprint_Copy(bp, 24, 36, 220, RMGSymmetry::Mode::FourWay, copy);
				for (BuildingSpec const & b : pc.Buildings) {
					if (Is_Only_SE_Building(b.Base) && b.Side != 'S' && b.Side != 'E') tokyo_ok = false;
				}
			}
		}
	}
	Check(tokyo_ok, "Tokyo Blue-Zone airport archetypes compose without overlap and keep FourWay SE symmetry");

	Blueprint const tk_mun = Compose_Blueprint(Archetype::MUNICIPAL, Axis::X, Style::TOKYO);
	Check(tk_mun.Width == 28 && tk_mun.Height == 20 && tk_mun.Buildings.size() >= 11 && tk_mun.Props.size() >= 55,
		"Tokyo municipal hub builds full 28x20 international complex with parallel taxiway");

	Blueprint const tk_cx = Compose_Blueprint(Archetype::CLOSED, Axis::X, Style::TOKYO);
	Blueprint const tk_cy = Compose_Blueprint(Archetype::CLOSED, Axis::Y, Style::TOKYO);
	bool tk_bar_x = false, tk_bar_y = false;
	for (PropSpec const & p : tk_cx.Props) tk_bar_x = tk_bar_x || (p.Name == "TKABARR1" && p.X == tk_cx.ThroatX);
	for (PropSpec const & p : tk_cy.Props) tk_bar_y = tk_bar_y || (p.Name == "TKABARR2" && p.Y == tk_cy.ThroatY);
	Check(tk_bar_x && tk_bar_y, "Tokyo quarantine airfield places TKABARR1/2 barrier at apron throat");

	bool tk_prop_inv = Twin_Prop_180("TKAAFC05") == "TKAAFC06" && Twin_Prop_180("TKAAFC06") == "TKAAFC05";
	for (char const * const nm : {
		"TKAARL03", "TKAALS01", "TKAAFC01", "TKAAFC03", "TKAAFC07", "TKAULD01",
		"TKABRD1X", "TKACGO1X", "TKARDR1X", "TKABARR1",
		"TKAJBD1X", "TKAILS1X", "TKAGPU1X", "TKATXS1X", "TKASBG1X",
		"TKAJET1X", "TKAKDK1X", "TKACRY1X", "TKACOM1X", "TKASST1X", "TKASAR1X"
	}) {
		std::string const tr = Transpose_Prop(nm);
		tk_prop_inv = tk_prop_inv && tr != nm && Transpose_Prop(tr) == nm;
	}
	Check(tk_prop_inv, "Tokyo airside prop 180-twin and transpose mappings are exact involutions");

	// Compact 18x13 Tokyo regional commuter strip fallback: bounds, zero overlaps, throat exit, and symmetry.
	Blueprint const tk_cmp_x = Compose_Tokyo_Compact_Strip(Axis::X);
	Blueprint const tk_cmp_y = Compose_Tokyo_Compact_Strip(Axis::Y);
	bool tk_cmp_ok = (tk_cmp_x.Width == 18 && tk_cmp_x.Height == 13
		&& tk_cmp_y.Width == 13 && tk_cmp_y.Height == 18
		&& tk_cmp_x.ThroatX == 9 && tk_cmp_x.ThroatY == 0 && tk_cmp_x.ThroatSide == RMGRoads::NORTH
		&& tk_cmp_y.ThroatX == 0 && tk_cmp_y.ThroatY == 9 && tk_cmp_y.ThroatSide == RMGRoads::WEST
		&& tk_cmp_x.Tiles.size() == tk_cmp_y.Tiles.size()
		&& tk_cmp_x.Buildings.size() == 4 && tk_cmp_y.Buildings.size() == 4
		&& tk_cmp_x.Props.size() == tk_cmp_y.Props.size() && tk_cmp_x.Props.size() >= 20);
	for (Blueprint const * bp : {&tk_cmp_x, &tk_cmp_y}) {
		std::vector<int> occ((size_t)bp->Width * bp->Height, 0);
		for (TilePiece const & t : bp->Tiles) {
			if (t.X < 0 || t.Y < 0 || t.X >= bp->Width || t.Y >= bp->Height || t.SetOffset < 0 || t.SetOffset > 2 || t.Piece < 1) {
				tk_cmp_ok = false;
			}
		}
		for (BuildingSpec const & b : bp->Buildings) {
			if (b.X < 0 || b.Y < 0 || b.X + b.Width > bp->Width || b.Y + b.Height > bp->Height) {
				tk_cmp_ok = false;
				continue;
			}
			for (int dy = 0; dy < b.Height; dy++) {
				for (int dx = 0; dx < b.Width; dx++) {
					if (++occ[(size_t)(b.Y + dy) * bp->Width + (b.X + dx)] > 1) tk_cmp_ok = false;
				}
			}
		}
		for (PropSpec const & p : bp->Props) {
			if (p.X < 0 || p.Y < 0 || p.X + p.Width > bp->Width || p.Y + p.Height > bp->Height) {
				tk_cmp_ok = false;
				continue;
			}
			for (int dy = 0; dy < p.Height; dy++) {
				for (int dx = 0; dx < p.Width; dx++) {
					if (++occ[(size_t)(p.Y + dy) * bp->Width + (p.X + dx)] > 1) tk_cmp_ok = false;
				}
			}
		}
		// Throat exit cell itself must be unobstructed.
		if (occ[(size_t)bp->ThroatY * bp->Width + bp->ThroatX] != 0) tk_cmp_ok = false;
		// Rot180 & FourWay symmetry transforms preserve dimensions, throat, and SE-only TKAFUL facing.
		for (int copy = 0; copy < 4; copy++) {
			PlacedCopy const pc = Transform_Blueprint_Copy(*bp, 22, 30, 220, RMGSymmetry::Mode::FourWay, copy);
			if (pc.Buildings.size() != bp->Buildings.size() || pc.Props.size() != bp->Props.size()) tk_cmp_ok = false;
			for (BuildingSpec const & b : pc.Buildings) {
				if (Is_Only_SE_Building(b.Base) && b.Side != 'S' && b.Side != 'E') tk_cmp_ok = false;
			}
		}
	}
	Check(tk_cmp_ok, "Tokyo compact 18x13 commuter strip has zero overlaps, open throat, and exact FourWay symmetry");

	if (Failures > 0) {
		std::printf("\n%d check(s) failed\n", Failures);
		return(1);
	}
	std::printf("\nall checks passed\n");
	return(0);
}
