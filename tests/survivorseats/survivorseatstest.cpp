/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Sole Survivor for sixteen: how many seats a map and a mode offer, the sixteen player colours,
// and where the players past a map's start positions begin.

#include "extrastarts.h"
#include "mpscorelayout.h"
#include "playercolors.h"
#include "seatlimit.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Seats(void)
{
	Check(SeatLimit::Seats(4, 8, false) == 4, "a mode of eight on a four-start map seats four");
	Check(SeatLimit::Seats(0, 8, false) == 8, "a map naming no starts seats eight");
	Check(SeatLimit::Seats(6, 4, false) == 4, "the mode's own limit holds (Horde Defence)");
	Check(SeatLimit::Seats(12, 8, false) == 8, "a map cannot claim more than the eight numbered starts");
	Check(SeatLimit::Seats(2, 16, true) == 16, "Sole Survivor seats sixteen on a two-start map");
	Check(SeatLimit::Seats(8, 16, true) == 16, "Sole Survivor seats sixteen on an eight-start map");
	Check(SeatLimit::Seats(4, 40, true) == 16, "no mode seats more than sixteen");
	Check(SeatLimit::Seats(4, 0, true) == 1, "a broken mode still seats one");

	Check(SeatLimit::Table_Seats(4) == 8 && SeatLimit::Table_Seats(8) == 8, "the table lists eight rows for modes of up to eight");
	Check(SeatLimit::Table_Seats(16) == 16 && SeatLimit::Table_Seats(12) == 12, "the table lists every seat of a larger mode");
	Check(SeatLimit::Table_Columns(8) == 1 && SeatLimit::Table_Columns(9) == 1, "eight seats, or eight and an observer row, stay in one column");
	Check(SeatLimit::Table_Columns(16) == 2 && SeatLimit::Rows_Per_Column(16) == 8, "sixteen seats are two columns of eight");
	Check(SeatLimit::Rows_Per_Column(17) == 9, "sixteen seats and an observer row are two columns of nine");

	Check(SeatLimit::Join_Limit(8, 8) == 8, "a hosted Battle takes eight players, as before");
	Check(SeatLimit::Join_Limit(8, 4) == 8, "Horde Defence still lets eight join and refuses at the start");
	Check(SeatLimit::Join_Limit(8, 16) == 16, "a hosted Sole Survivor takes sixteen");
}


double Lab_Distance(PlayerColors::ColorType const & a, PlayerColors::ColorType const & b)
{
	auto lab = [](PlayerColors::ColorType const & c, double out[3]) {
		auto lin = [](double u) {
			u /= 255.0;
			return(u > 0.04045 ? std::pow((u + 0.055) / 1.055, 2.4) : u / 12.92);
		};
		double const r = lin(c.Red);
		double const g = lin(c.Green);
		double const b = lin(c.Blue);
		double const x = (0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047;
		double const y = 0.2126 * r + 0.7152 * g + 0.0722 * b;
		double const z = (0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883;
		auto f = [](double t) {
			return(t > 0.008856 ? std::cbrt(t) : 7.787 * t + 16.0 / 116.0);
		};
		out[0] = 116.0 * f(y) - 16.0;
		out[1] = 500.0 * (f(x) - f(y));
		out[2] = 200.0 * (f(y) - f(z));
	};
	double la[3];
	double lb[3];
	lab(a, la);
	lab(b, lb);
	return(std::sqrt((la[0] - lb[0]) * (la[0] - lb[0]) + (la[1] - lb[1]) * (la[1] - lb[1]) + (la[2] - lb[2]) * (la[2] - lb[2])));
}


void Colors(void)
{
	static_assert(PlayerColors::COUNT == SeatLimit::MAX_SEATS, "a colour for every seat");

	// The game's own eight, unchanged.
	unsigned char const game[8][3] = {
		{255, 223, 94}, {255, 26, 20}, {39, 60, 179}, {11, 148, 11},
		{218, 137, 26}, {20, 177, 255}, {185, 20, 255}, {255, 70, 173},
	};
	char const * const schemes[8] = {"Gold", "DarkRed", "DarkBlue", "DarkGreen", "Orange", "DarkSky", "Purple", "Magenta"};
	bool same = true;
	for (int color = 0; color < 8; color++) {
		PlayerColors::ColorType const & entry = PlayerColors::Table[color];
		same = same && entry.Red == game[color][0] && entry.Green == game[color][1] && entry.Blue == game[color][2];
		same = same && std::strcmp(entry.Scheme, schemes[color]) == 0;
	}
	Check(same, "the first eight colours keep their swatches and schemes");

	bool own = true;
	bool named = true;
	for (int color = PlayerColors::DRAWN; color < PlayerColors::COUNT; color++) {
		own = own && std::strncmp(PlayerColors::Table[color].Scheme, "Player", 6) == 0;
		for (int other = 0; other < color; other++) {
			named = named && std::strcmp(PlayerColors::Table[color].Scheme, PlayerColors::Table[other].Scheme) != 0
				&& std::strcmp(PlayerColors::Table[color].Name, PlayerColors::Table[other].Name) != 0;
		}
	}
	Check(own, "the added eight are schemes of their own, not rules entries");
	Check(named, "every colour has its own name and scheme");

	// Apart from each other and from the neutral house's light grey, at least as far as the
	// game's own closest pair would allow, give or take.
	PlayerColors::ColorType const neutral{"Neutral", "LightGrey", 0, 0, 220, 220, 220, 220};
	double nearest = 1e9;
	for (int color = PlayerColors::DRAWN; color < PlayerColors::COUNT; color++) {
		for (int other = 0; other < color; other++) {
			nearest = std::min(nearest, Lab_Distance(PlayerColors::Table[color], PlayerColors::Table[other]));
		}
		nearest = std::min(nearest, Lab_Distance(PlayerColors::Table[color], neutral));
	}
	std::printf("  closest added colour pair: %.1f (CIE76)\n", nearest);
	Check(nearest >= 25.0, "every added colour is clearly apart from the others and the neutral grey");

	bool used[PlayerColors::COUNT] = {};
	Check(PlayerColors::First_Free(used) == 0 && PlayerColors::First_Free_Undrawn(used) == 8, "nothing taken: the first colour, and the first added one");
	for (int color = 0; color < PlayerColors::DRAWN; color++) {
		used[color] = true;
	}
	used[8] = true;
	Check(PlayerColors::First_Free(used) == 9 && PlayerColors::First_Free_Undrawn(used) == 9, "with the drawn eight and Teal taken, Aqua comes next");
	for (int color = 0; color < PlayerColors::COUNT; color++) {
		used[color] = true;
	}
	Check(PlayerColors::First_Free(used) == -1 && PlayerColors::First_Free_Undrawn(used) == -1, "all sixteen taken: none");

	// The lobby host's answer to a colour request (Net2FirstFreeColor): never -1 or past the sixteen.
	bool held[PlayerColors::COUNT] = {};
	Check(PlayerColors::Free_From(11, held) == 11, "a free colour asked for is given");
	held[11] = true;
	held[12] = true;
	Check(PlayerColors::Free_From(11, held) == 13, "a held colour gives the next free one after it");
	held[15] = true;
	held[0] = true;
	Check(PlayerColors::Free_From(15, held) == 1, "the search wraps past the sixteenth colour");
	Check(PlayerColors::Free_From(-1, held) == 1, "a cleared picker's -1 gets the first free colour");
	Check(PlayerColors::Free_From(16, held) == 1 && PlayerColors::Free_From(1000, held) == 1, "a request past the sixteen gets a free colour");
	for (int color = 0; color < PlayerColors::COUNT; color++) {
		held[color] = true;
	}
	Check(PlayerColors::Free_From(3, held) == -1, "all sixteen held: none");
	for (int request = -3; request < 20; request++) {
		bool some[PlayerColors::COUNT] = {};
		some[5] = true;
		int const given = PlayerColors::Free_From(request, some);
		if (!PlayerColors::Is_Valid(given) || some[given]) {
			Check(false, "every request gets a free colour");
		}
	}

	Check(PlayerColors::Step(15, 1, -1) == -1 && PlayerColors::Step(-1, -1, -1) == 15, "the colour cycler wraps through Random");
	Check(PlayerColors::Step(15, 1, 0) == 0 && PlayerColors::Step(0, -1, 0) == 15, "the player's own cycler wraps without Random");
}


ExtraStarts::GridType Open_Grid(int width, int height, int zone)
{
	ExtraStarts::GridType grid;
	grid.Resize(width, height);
	for (size_t at = 0; at < grid.Zone.size(); at++) {
		grid.Zone[at] = zone;
		grid.Site[at] = zone >= 0 ? 1 : 0;
	}
	return(grid);
}


long long Nearest(std::vector<ExtraStarts::PointType> const & points, size_t index)
{
	long long best = -1;
	for (size_t other = 0; other < points.size(); other++) {
		if (other == index) continue;
		long long const dx = points[index].X - points[other].X;
		long long const dy = points[index].Y - points[other].Y;
		long long const distance = dx * dx + dy * dy;
		if (best < 0 || distance < best) best = distance;
	}
	return(best);
}


void Starts(void)
{
	// An empty square: the first extra start goes to the corner farthest from the one taken.
	ExtraStarts::GridType grid = Open_Grid(40, 40, 1);
	std::vector<ExtraStarts::PointType> taken = {{0, 0}};
	std::vector<ExtraStarts::PointType> picked = ExtraStarts::Pick(grid, taken, 1, 1);
	Check(picked.size() == 1 && picked[0] == ExtraStarts::PointType{39, 39}, "one start opposite the only taken one");

	// Eight starts in a ring, eight more wanted: every one placed, none on a taken cell, all apart.
	grid = Open_Grid(64, 64, 1);
	taken = {{8, 8}, {32, 4}, {56, 8}, {60, 32}, {56, 56}, {32, 60}, {8, 56}, {4, 32}};
	picked = ExtraStarts::Pick(grid, taken, 8, 1);
	Check(picked.size() == 8, "eight extra starts beside eight numbered ones");
	std::vector<ExtraStarts::PointType> all = taken;
	all.insert(all.end(), picked.begin(), picked.end());
	long long closest = 1LL << 40;
	for (size_t index = 0; index < all.size(); index++) {
		closest = std::min(closest, Nearest(all, index));
	}
	std::printf("  sixteen starts on a 64 by 64 square: closest pair %lld cells apart\n", (long long)std::sqrt((double)closest));
	Check(closest >= 12 * 12, "sixteen starts on a 64-cell square keep at least 12 cells apart");

	// Determinism: the same grid gives the same cells, and taking them in another order changes nothing.
	std::vector<ExtraStarts::PointType> again = ExtraStarts::Pick(grid, taken, 8, 1);
	std::vector<ExtraStarts::PointType> reversed(taken.rbegin(), taken.rend());
	std::vector<ExtraStarts::PointType> other = ExtraStarts::Pick(grid, reversed, 8, 1);
	Check(again == picked && other == picked, "the same map gives the same starts, whatever the order of the taken ones");

	// Water and cliffs: only open cells of the starts' own zone are used.
	grid = Open_Grid(30, 10, 1);
	for (int y = 0; y < 10; y++) {
		for (int x = 10; x < 20; x++) grid.Zone[(size_t)y * 30 + x] = -1;		// a river
		for (int x = 20; x < 30; x++) grid.Zone[(size_t)y * 30 + x] = 2;		// an island
	}
	taken = {{0, 0}};
	Check(ExtraStarts::Main_Zone(grid, taken) == 1, "the extra players start in the zone of the taken starts");
	picked = ExtraStarts::Pick(grid, taken, 3, ExtraStarts::Main_Zone(grid, taken));
	bool landed = picked.size() == 3;
	for (ExtraStarts::PointType const & point : picked) {
		landed = landed && grid.At(point.X, point.Y) == 1;
	}
	Check(landed, "no extra start on the river or the island the starts cannot reach");

	// A start on a blocked cell counts for the open ground beside it.
	ExtraStarts::GridType blocked = grid;
	blocked.Zone[0] = -1;
	Check(ExtraStarts::Main_Zone(blocked, taken) == 1, "a start on a blocked cell still names its zone");

	// No taken start near open ground: the largest zone.
	taken = {{15, 5}};
	ExtraStarts::GridType wide = Open_Grid(30, 10, -1);
	for (int y = 0; y < 10; y++) {
		for (int x = 0; x < 4; x++) wide.Zone[(size_t)y * 30 + x] = 3;
		for (int x = 22; x < 30; x++) wide.Zone[(size_t)y * 30 + x] = 4;
	}
	for (size_t at = 0; at < wide.Zone.size(); at++) wide.Site[at] = wide.Zone[at] >= 0 ? 1 : 0;
	Check(ExtraStarts::Main_Zone(wide, taken) == 4, "with no start near open ground the largest zone is used");

	// Walkable ground that is no site (a narrow path) joins pieces but takes no start.
	grid = Open_Grid(20, 5, 1);
	for (size_t at = 0; at < grid.Site.size(); at++) {
		if ((int)(at % 20) >= 10) grid.Site[at] = 0;
	}
	picked = ExtraStarts::Pick(grid, {{0, 0}}, 2, 1);
	bool sited = picked.size() == 2;
	for (ExtraStarts::PointType const & point : picked) sited = sited && point.X < 10;
	Check(sited, "a start is placed only where a site is, however far the path runs");

	// Pieces of ground: a cliff (a step of two) splits a plateau from the low ground, a ramp joins them.
	ExtraStarts::GridType land = Open_Grid(12, 6, 0);
	std::vector<int> heights(land.Zone.size(), 0);
	for (int y = 0; y < 6; y++) {
		for (int x = 6; x < 12; x++) heights[(size_t)y * 12 + x] = 4;
		heights[(size_t)y * 12 + 5] = 2;
	}
	ExtraStarts::Join_Ground(land, heights);
	Check(land.At(0, 0) != land.At(11, 0) && land.At(0, 0) == land.At(4, 5), "a cliff splits the ground in two");
	ExtraStarts::GridType ramp = Open_Grid(12, 6, 0);
	for (int y = 0; y < 6; y++) {
		for (int x = 0; x < 12; x++) heights[(size_t)y * 12 + x] = x < 6 ? 0 : 4;
	}
	for (int x = 0; x < 12; x++) heights[(size_t)0 * 12 + x] = std::clamp(x - 3, 0, 4);
	ExtraStarts::Join_Ground(ramp, heights);
	Check(ramp.At(0, 5) == ramp.At(11, 5), "a ramp joins the low ground and the plateau");
	Check(ExtraStarts::Main_Zone(land, {{0, 0}, {1, 1}, {11, 3}}) == land.At(0, 0), "the extra players join the piece most starts stand on");

	// Running out of ground gives fewer starts, not a repeat.
	grid = Open_Grid(2, 2, 1);
	picked = ExtraStarts::Pick(grid, {}, 6, 1);
	Check(picked.size() == 4, "four open cells give four starts when six are wanted");
	Check(ExtraStarts::Pick(Open_Grid(0, 0, 1), {}, 3, -1).empty() && ExtraStarts::Main_Zone(Open_Grid(5, 5, -1), {}) == -1,
		"no open ground: no starts and no zone");

	// Zero-waypoint seeded spread: never anchors deterministically at top-left (0,0), varies with seed,
	// stays deterministic for identical seeds, and spaces 16 players cleanly across a 64x64 map.
	grid = Open_Grid(64, 64, 1);
	std::vector<ExtraStarts::PointType> const s0 = ExtraStarts::Pick(grid, {}, 16, 1, 0);
	std::vector<ExtraStarts::PointType> const s0_again = ExtraStarts::Pick(grid, {}, 16, 1, 0);
	std::vector<ExtraStarts::PointType> const s1 = ExtraStarts::Pick(grid, {}, 16, 1, 73);
	std::vector<ExtraStarts::PointType> const s2 = ExtraStarts::Pick(grid, {}, 16, 1, 511);
	Check(s0.size() == 16 && s1.size() == 16 && s2.size() == 16, "zero-waypoint spread places all 16 starts");
	Check(s0 == s0_again, "zero-waypoint spread is bit-identical for the same seed");
	Check(!(s0[0] == ExtraStarts::PointType{0, 0}) && !(s1[0] == ExtraStarts::PointType{0, 0}),
		"zero-waypoint first pick does not default to the top-left corner (0,0)");
	Check(!(s0[0] == s1[0]) || !(s1[0] == s2[0]), "different seeds anchor at different interior ring positions");
	long long min_d2 = 1LL << 40;
	for (size_t i = 0; i < s1.size(); i++) {
		min_d2 = std::min(min_d2, Nearest(s1, i));
	}
	Check(min_d2 >= 12 * 12, "16 zero-waypoint seeded starts on 64x64 keep at least 12 cells apart");
}


void Score_Safety(void)
{
	static_assert(MultiScoreLayout::MAX_NAMES == 16, "score table supports all 16 Sole Survivor seats");

	// Compact row layout for 1..16 players stays strictly inside [0..355] on the 640x400 Classic surface.
	bool fits = true;
	for (int n = 1; n <= MultiScoreLayout::MAX_NAMES; n++) {
		MultiScoreLayout::RowMetricsType const m = MultiScoreLayout::Compute_Rows(n);
		int const last_y = m.StartY + (n - 1) * m.StepY;
		int const band_top = m.StartY + m.BandOffY;
		int const band_bottom = last_y + m.BandOffY + m.BandH;
		int const bar_bottom = last_y + m.BarH;
		fits = fits && m.StepY >= m.BandH && m.BarH > 0 && band_top >= 40
			&& band_bottom <= MultiScoreLayout::PANEL_BOTTOM && bar_bottom <= MultiScoreLayout::PANEL_BOTTOM;
	}
	Check(fits, "Classic score rows 1..16 fit strictly inside 640x400 panel without overflow");

	// 16 active players tallied from 18 total houses (e.g. Neutral + Special skipped):
	// Best_Score_Index matches by tallied slot and never reads past MAX_NAMES.
	int scores[MultiScoreLayout::MAX_NAMES];
	int house_ids[MultiScoreLayout::MAX_NAMES];
	for (int i = 0; i < MultiScoreLayout::MAX_NAMES; i++) {
		scores[i] = 100 + i * 25;
		house_ids[i] = i + 2;	// Houses[0]=Neutral, Houses[1]=Special skipped in Tally_Score
	}
	scores[15] = 9999;			// 16th player (Houses[17]) is the Sole Survivor victor
	int const best = MultiScoreLayout::Best_Score_Index<int>(scores, house_ids, 20, MultiScoreLayout::MAX_NAMES, -1);
	Check(best == 15 && house_ids[best] == 17, "16-player leader selection handles offset Houses indices without OOB");
	Check(MultiScoreLayout::Best_Score_Index<int>(scores, house_ids, 0, MultiScoreLayout::MAX_NAMES, -1) == -1,
		"empty score list returns no leader");
}

}


int main(void)
{
	Seats();
	Colors();
	Starts();
	Score_Safety();
	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	std::printf("all checks passed\n");
	return(0);
}
