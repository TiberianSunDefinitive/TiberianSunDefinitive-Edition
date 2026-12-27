/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Shore cells of the GPU water look (watershore.h): the neighbour rule, the painted-water art test and the slope file names.

#include "watershore.h"

#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

using namespace WaterShore;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

// A small grid, all land of no candidate at height 0.
struct Grid
{
	int N;
	std::vector<uint8_t> Kind;
	std::vector<uint8_t> Cand;
	std::vector<int8_t> Height;
	std::vector<uint8_t> Painted;

	explicit Grid(int n) : N(n), Kind(size_t(n) * n, K_LAND), Cand(size_t(n) * n, CAND_NONE), Height(size_t(n) * n, 0), Painted(size_t(n) * n, 0) {}
	size_t At(int x, int y) const { return size_t(x) + size_t(y) * size_t(N); }
	void Set(int x, int y, uint8_t kind, uint8_t cand, int h = 0, bool painted = false)
	{
		Kind[At(x, y)] = kind;
		Cand[At(x, y)] = cand;
		Height[At(x, y)] = int8_t(h);
		Painted[At(x, y)] = painted ? 1 : 0;
	}
	bool Wet(int x, int y) const { return Cell_Wet(Kind.data(), Cand.data(), Height.data(), Painted.data(), N, x, y); }
};

void Test_Beside_Water()
{
	Grid g(7);
	g.Set(3, 3, K_WATER, CAND_NONE);
	g.Set(2, 2, K_LAND, CAND_SHORE);			// Diagonal to the water.
	g.Set(4, 3, K_LAND, CAND_SHORE, 2);			// Another height: a shore still touches it.
	g.Set(3, 4, K_LAND, CAND_PIECE, 2);			// A piece needs water of its own height.
	g.Set(2, 4, K_LAND, CAND_PIECE, 0);
	g.Set(3, 2, K_LAND, CAND_NONE);				// No candidate: plain land.
	g.Set(1, 1, K_LAND, CAND_SHORE);			// Two cells away.
	g.Set(4, 4, K_FALL, CAND_SHORE);			// A fall rock beside water.
	Check(g.Wet(2, 2), "a shore cell diagonal to water is wet");
	Check(g.Wet(4, 3), "a shore cell beside water of another height is wet");
	Check(!g.Wet(3, 4), "a piece beside water of another height is not");
	Check(g.Wet(2, 4), "a piece beside water of its height is wet");
	Check(!g.Wet(3, 2), "land that is no candidate is never wet");
	Check(!g.Wet(1, 1), "a shore cell two cells from water is not");
	Check(g.Wet(4, 4), "a fall rock beside water is wet");
	Check(!g.Wet(3, 3), "a water cell is not a shore cell");
}

void Test_Painted_Stream()
{
	Grid g(8);
	// A stream painted on shore pieces at height 1, no water tile anywhere.
	for (int x = 1; x <= 5; ++x) {
		g.Set(x, 3, K_LAND, CAND_SHORE, 1, true);
	}
	g.Set(6, 3, K_LAND, CAND_PIECE, 1);			// A water slope at the stream's end, its height.
	g.Set(6, 4, K_LAND, CAND_PIECE, 2);			// One a level higher.
	g.Set(3, 2, K_LAND, CAND_SHORE, 1);			// The dry sand sub-tile of a shore piece beside it.
	g.Set(3, 4, K_FALL, CAND_SHORE, 1);			// A fall rock beside it (falls take only water).
	Check(g.Wet(1, 3) && g.Wet(3, 3) && g.Wet(5, 3), "shore pieces that paint water are wet beside each other");
	Check(g.Wet(6, 3), "a piece beside a painted shore piece of its height is wet");
	Check(!g.Wet(6, 4), "a piece beside one of another height is not");
	Check(!g.Wet(3, 2), "dry sand beside a painted stream stays ground");
	Check(!g.Wet(3, 4), "a fall rock beside a painted stream is not");
	g.Set(1, 6, K_LAND, CAND_SHORE, 1, true);	// A lone painted piece.
	Check(!g.Wet(1, 6), "a lone painted shore piece is not");
	g.Set(2, 6, K_LAND, CAND_SHORE, 2, true);	// ... with a painted neighbour at another height.
	Check(!g.Wet(1, 6), "painted neighbours at another height do not count");
}

void Test_Wide_Beach()
{
	// A beach of dry shore candidates (sand, water set rock, cliff/water) far from water: nothing turns wet.
	Grid g(9);
	for (int y = 1; y < 8; ++y) {
		for (int x = 1; x < 8; ++x) {
			g.Set(x, y, K_LAND, CAND_SHORE);
		}
	}
	g.Set(4, 4, K_LAND, CAND_PIECE);
	int wet = 0;
	for (int y = 1; y < 8; ++y) {
		for (int x = 1; x < 8; ++x) {
			wet += g.Wet(x, y) ? 1 : 0;
		}
	}
	Check(wet == 0, "a wide dry beach far from water stays ground");
	g.Set(0, 4, K_WATER, CAND_NONE);
	Check(g.Wet(1, 4) && g.Wet(1, 3) && !g.Wet(2, 4), "the sea wets only the beach row that touches it");
}

void Test_Art()
{
	// Temperate: water art blue share 0.27 to 0.46; sand, rock below 0.
	Check(Art_Water(0.20f, 0.35f, 0.55f, false) > 0.99f, "temperate water colour is water");
	Check(Art_Water(0.70f, 0.60f, 0.40f, false) < 0.01f, "sand is not");
	Check(Art_Water(0.40f, 0.40f, 0.40f, false) < 0.01f, "grey rock is not");
	// Snow: dark slate water, bright snow, blue ice shadow.
	Check(Art_Water(0.18f, 0.24f, 0.26f, true) > 0.99f, "snow theatre slate water is water");
	Check(Art_Water(0.24f, 0.44f, 0.58f, true) > 0.5f, "snow theatre bright cyan-blue water is water");
	Check(Art_Water(0.85f, 0.90f, 0.95f, true) < 0.01f, "snow is not");
	Check(Art_Water(0.20f, 0.20f, 0.40f, true) < 0.01f, "ice shadow (blue over green) is not");

	uint8_t pal[768] = {};
	pal[1 * 3 + 0] = 51; pal[1 * 3 + 1] = 89; pal[1 * 3 + 2] = 140;		// Water.
	pal[2 * 3 + 0] = 178; pal[2 * 3 + 1] = 153; pal[2 * 3 + 2] = 102;	// Sand.
	pal[0 * 3 + 2] = 255;												// Index 0 (no pixel) never counts, whatever its colour.
	std::vector<uint8_t> idx(48 * 24, 2);
	Check(!Paints_Water(idx.data(), idx.size(), pal, false), "a sand diamond paints no water");
	std::fill(idx.begin(), idx.end(), uint8_t(0));
	Check(!Paints_Water(idx.data(), idx.size(), pal, false), "an empty diamond paints no water");
	std::fill(idx.begin(), idx.end(), uint8_t(2));
	std::fill(idx.begin(), idx.begin() + (PAINTED_MIN_PIXELS - 1), uint8_t(1));
	Check(!Paints_Water(idx.data(), idx.size(), pal, false), "a few water pixels are not enough");
	idx[PAINTED_MIN_PIXELS - 1] = 1;
	Check(Paints_Water(idx.data(), idx.size(), pal, false), "a corner of water is");
}

void Test_Slope_Files()
{
	Check(Slope_File("wslope01.tem") && Slope_File("WSLOPE03.SNO") && Slope_File("MWSlop02.tem"), "water slope files are found in any case");
	Check(!Slope_File("slope01.tem") && !Slope_File("wslop") && !Slope_File("water01.tem") && !Slope_File(nullptr), "other files are not");
}

void Test_Bank_Files()
{
	Check(Bank_File("Shore01.PNW") && Bank_File("DBANK12.PNW") && Bank_File("beach07a.pnw"), "the pieces of a bank are known by their files in any case");
	Check(!Bank_File("shore") && !Bank_File("mshore01.pnw") && !Bank_File("shorty1.pnw") && !Bank_File("bank01.pnw") && !Bank_File("") && !Bank_File(nullptr),
		"other files are no banks");
}

}	// namespace

int main(void)
{
	Test_Beside_Water();
	Test_Painted_Stream();
	Test_Wide_Beach();
	Test_Art();
	Test_Slope_Files();
	Test_Bank_Files();

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return 1;
	}
	return 0;
}
