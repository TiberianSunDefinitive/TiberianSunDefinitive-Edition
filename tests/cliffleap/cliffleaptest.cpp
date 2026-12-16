/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Cliff leap links, leap zones, route hops and the leap arc (cliffleap.h).

#include "cliffleap.h"

#include <cstdlib>
#include <algorithm>
#include <cstdio>
#include <vector>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

// A small map: H holds heights, '#' a cell that is not landing ground (cliff face, water, bridge).
struct Grid
{
	int Width, Height;
	std::vector<int> Levels;
	std::vector<bool> Open;

	Grid(int width, int height, char const * const * rows) : Width(width), Height(height), Levels(width * height), Open(width * height)
	{
		for (int y = 0; y < height; y++) {
			for (int x = 0; x < width; x++) {
				char const c = rows[y][x];
				Open[y * width + x] = c != '#';
				Levels[y * width + x] = c == '#' ? 0 : c - '0';
			}
		}
	}

	CliffLeap::Probe operator()(int x, int y) const
	{
		if (x < 0 || y < 0 || x >= Width || y >= Height) return(CliffLeap::Probe{false, false, 0});
		return(CliffLeap::Probe{true, Open[y * Width + x], Levels[y * Width + x]});
	}
};

static bool Has_Link(std::vector<CliffLeap::Link> const & links, int lx, int ly, int hx, int hy)
{
	for (CliffLeap::Link const & link : links) {
		if (link.LowX == lx && link.LowY == ly && link.HighX == hx && link.HighY == hy) return(true);
	}
	return(false);
}

int main()
{
	using namespace CliffLeap;

	// Low ground at level 0 on the left, a one-cell cliff face, a plateau at level 4 on the right.
	char const * const cliff[] = {
		"00#44",
		"00#44",
		"00#44",
	};
	Grid const grid(5, 3, cliff);

	std::vector<Link> links;
	Find_Links(grid.Width, grid.Height, 4, grid, links);
	Check(Has_Link(links, 1, 1, 3, 1), "a link crosses the cliff face from the low cell to the high cell");
	Check(!Has_Link(links, 0, 1, 3, 1), "only the nearest cell at the foot links (span stops at open ground)");
	Check(!Has_Link(links, 3, 1, 1, 1), "a link is stored once, from its low end");
	bool levels_ok = true;
	for (Link const & link : links) levels_ok = levels_ok && link.Levels == 4 && link.Span == 2;
	Check(!links.empty() && levels_ok, "every link records 4 levels over a span of 2");

	std::vector<Link> again;
	Find_Links(grid.Width, grid.Height, 4, grid, again);
	bool same = again.size() == links.size();
	for (size_t index = 0; same && index < links.size(); index++) {
		same = links[index].LowX == again[index].LowX && links[index].LowY == again[index].LowY
			&& links[index].HighX == again[index].HighX && links[index].HighY == again[index].HighY;
	}
	Check(same, "the scan gives the same links in the same order every time");

	std::vector<Link> low_limit;
	Find_Links(grid.Width, grid.Height, 3, grid, low_limit);
	Check(low_limit.empty(), "a type limited to 3 levels gets no link over a 4-level cliff");

	std::vector<Link> none;
	Find_Links(grid.Width, grid.Height, 0, grid, none);
	Check(none.empty() && Clamp_Levels(0) == 0 && Clamp_Levels(1) == 0, "CliffLeapLevels below 2 means no leaps");
	Check(Clamp_Levels(20) == LEVELS_MAX && Clamp_Levels(4) == 4, "CliffLeapLevels is clamped to the most a leap spans");

	// A ramp (heights 0,1,2,3,4) is ordinary ground: no link.
	char const * const ramp[] = {"01234"};
	Grid const ramp_grid(5, 1, ramp);
	std::vector<Link> ramp_links;
	Find_Links(ramp_grid.Width, ramp_grid.Height, 4, ramp_grid, ramp_links);
	Check(ramp_links.empty(), "a ramp of one-level steps gives no link");

	// Water or a bridge at the foot (marked '#') is no landing: no link to or from it.
	char const * const wet[] = {"##44"};
	Grid const wet_grid(4, 1, wet);
	std::vector<Link> wet_links;
	Find_Links(wet_grid.Width, wet_grid.Height, 4, wet_grid, wet_links);
	Check(wet_links.empty(), "no link ends on water, a bridge or blocked ground");

	// Cliffs up to SPAN_MAX (4) are leapt; cliffs wider than SPAN_MAX cells are not leapt.
	char const * const span4[] = {"0###4"};
	Grid const span4_grid(5, 1, span4);
	std::vector<Link> span4_links;
	Find_Links(span4_grid.Width, span4_grid.Height, 4, span4_grid, span4_links);
	Check(span4_links.size() == 1 && span4_links[0].Span == 4 && span4_links[0].HighX == 4, "a cliff spanning four cells is linked under SPAN_MAX=4");

	// When a hover unit's probe marks shallow water/ice open at level 0, links attach there too.
	char const * const hover_shore[] = {"0#44"};
	Grid const hover_grid(4, 1, hover_shore);
	std::vector<Link> hover_links;
	Find_Links(hover_grid.Width, hover_grid.Height, 4, hover_grid, hover_links);
	Check(hover_links.size() == 1 && hover_links[0].LowX == 0 && hover_links[0].HighX == 2,
		"open water/ice landing cells link when the probe accepts them");

	char const * const wide[] = {"0####4"};
	Grid const wide_grid(6, 1, wide);
	std::vector<Link> wide_links;
	Find_Links(wide_grid.Width, wide_grid.Height, 8, wide_grid, wide_links);
	Check(wide_links.empty(), "a cliff face wider than four cells is not leapt");

	// Per-cell CSR outgoing neighbor index (virtual A* edges) covers rises, drops, and multi-edge takeoffs.
	std::vector<int> offsets;
	std::vector<OutEdge> out_edges;
	std::vector<Link> const multi = {
		Link{2, 2, 2, 0, 4, 0, 2},	// (2,2) <-> (2,0)
		Link{2, 2, 5, 2, 4, 2, 3},	// (2,2) <-> (5,2)
	};
	Build_Cell_Index(6, multi, offsets, out_edges);
	int const c22_idx = 2 * 6 + 2;
	int const c20_idx = 0 * 6 + 2;
	Check(offsets[c22_idx + 1] - offsets[c22_idx] == 2
		&& out_edges[offsets[c22_idx]].Rising && out_edges[offsets[c22_idx] + 1].Rising,
		"low corner cell indexes both rising virtual leap edges in link order");
	Check(offsets[c20_idx + 1] - offsets[c20_idx] == 1
		&& !out_edges[offsets[c20_idx]].Rising && out_edges[offsets[c20_idx]].ToX == 2 && out_edges[offsets[c20_idx]].ToY == 2,
		"high cliff edge indexes its downward drop neighbor with flipped direction");

	// Zones: 0 below, 1 on the plateau, 2 an island no link reaches. Normal units keep three zones.
	Joiner join(3);
	join.Join(1, 0);
	Check(join.Root(0) == join.Root(1), "a leap link joins the zones below and above the cliff");
	Check(join.Root(2) != join.Root(0), "a zone no link reaches stays apart");
	Check(join.Root(1) == 0, "the smaller zone number is the root whatever the order of joins");

	// Route hops over zones 0-1-2-3 in a line plus a long way 0-4-5-3.
	std::vector<std::pair<int, int>> edges = {{0, 1}, {1, 2}, {2, 3}, {0, 4}, {4, 5}, {5, 3}};
	Check(First_Hop(6, edges, 0, 3) == 1, "the first hop follows the first shortest route in edge order");
	Check(First_Hop(6, edges, 0, 2) == 1, "the first hop toward a zone two leaps away");
	Check(First_Hop(6, edges, 3, 0) == 2, "routes work in both directions");
	std::vector<std::pair<int, int>> split = {{0, 1}, {2, 3}};
	Check(First_Hop(4, split, 0, 3) == -1, "no hop when no chain of leaps reaches the goal");
	Check(First_Hop(4, split, 0, 0) == -1, "no hop to the zone the unit is in");

	// CliffLeap= keys: BIKE says "down", REAPER says "both"; "yes" leaps both ways unless CliffLeapUp=no.
	Check(Parse_Mode("down", -1) == MODE_DOWN && Parse_Mode("Down ; drops only", -1) == MODE_DOWN, "CliffLeap=down drops only");
	Check(Parse_Mode("both", -1) == MODE_BOTH && Parse_Mode("BOTH", 0) == MODE_BOTH, "CliffLeap=both leaps up and down, whatever CliffLeapUp says");
	Check(Parse_Mode("yes", -1) == MODE_BOTH && Parse_Mode("yes", 1) == MODE_BOTH, "CliffLeap=yes leaps both ways by default");
	Check(Parse_Mode("yes", 0) == MODE_DOWN && Parse_Mode("true", 0) == MODE_DOWN, "CliffLeap=yes with CliffLeapUp=no drops only");
	Check(Parse_Mode("no", 1) == MODE_NONE && Parse_Mode("", -1) == MODE_NONE && Parse_Mode(nullptr, -1) == MODE_NONE, "CliffLeap=no, empty or absent: no leaps");

	// The demo cliff in zones: 0 is the low ground at the foot, 1 the plateau above it (a 4-level cliff between),
	// 2 a lower shelf below a second cliff off zone 0, 3 an island no link touches. Each link is stored once
	// (low, high); a down-only type gets only the edges high -> low, a two-way type both.
	std::vector<std::pair<int, int>> stored = {{0, 1}, {2, 0}};	// (low zone, high zone)
	std::vector<std::pair<int, int>> drops;						// BIKE: high -> low
	std::vector<std::pair<int, int>> both;						// REAPER: both ways
	Joiner reaper(4);
	for (std::pair<int, int> const & link : stored) {
		drops.emplace_back(link.second, link.first);
		both.emplace_back(link.first, link.second);
		both.emplace_back(link.second, link.first);
		reaper.Join(link.first, link.second);
	}
	Reach const bike(4, drops);
	Check(bike.Reaches(1, 0), "BIKE: the plateau reaches the foot of its cliff by a drop");
	Check(bike.Reaches(1, 2), "BIKE: two drops in a row reach the lower shelf");
	Check(!bike.Reaches(0, 1), "BIKE: the foot of the cliff does not reach the top (no bottom-to-top order)");
	Check(!bike.Reaches(2, 1) && !bike.Reaches(2, 0), "BIKE: the lowest shelf reaches nothing above it");
	Check(bike.Reaches(0, 0) && bike.Reaches(3, 3) && !bike.Reaches(1, 3), "BIKE: a zone reaches itself, never the island");
	Check(reaper.Root(0) == reaper.Root(1) && reaper.Root(0) == reaper.Root(2), "REAPER: the zones form one symmetric set, so up is allowed");
	Check(reaper.Root(3) != reaper.Root(0), "REAPER: the island stays apart");
	Check(First_Hop(4, drops, 1, 2, true) == 0, "BIKE route from the plateau to the shelf drops to the foot first");
	Check(First_Hop(4, drops, 0, 1, true) == -1, "BIKE route from the foot to the plateau does not exist");
	Check(First_Hop(4, drops, 2, 1, true) == -1, "BIKE route from the shelf up two cliffs does not exist");
	Check(First_Hop(4, both, 2, 1, true) == 0 && First_Hop(4, both, 0, 1, true) == 1, "REAPER routes go up cliffs");
	Check(First_Hop(4, both, 1, 2, true) == 0, "REAPER routes go down cliffs");

	// A normal unit's zones are not touched: no link edges, no joins, every zone reaches only itself.
	Reach const stock(4, {});
	Check(stock.Nodes() == 0 && !stock.Reaches(0, 1) && !stock.Reaches(1, 0), "a type that does not leap reaches no other zone");

	// The closure is the same whatever order the edges come in (the links are scanned in a fixed order anyway).
	std::vector<std::pair<int, int>> shuffled = {drops[1], drops[0]};
	Reach const again_bike(4, shuffled);
	bool closure_same = true;
	for (int a = 0; a < 4; a++) {
		for (int b = 0; b < 4; b++) {
			closure_same = closure_same && again_bike.Reaches(a, b) == bike.Reaches(a, b);
		}
	}
	Check(closure_same, "the drop closure does not depend on the order of the edges");

	// The arc: whole numbers, starts and ends on the ground, peaks over the cliff top going up.
	int const level = 104;
	int const z0 = 0;
	int const z1 = 4 * level;
	int const ground = Ground_Leptons(2, 2);
	int const ticks = Duration(ground, z1 - z0);
	int const apex = Apex(z1 - z0, level);
	Check(ticks >= TICKS_MIN && ticks <= TICKS_MAX, "a leap lasts a bounded number of ticks");
	Check(Arc_Z(z0, z1, apex, 0, ticks) == z0 && Arc_Z(z0, z1, apex, ticks, ticks) == z1, "the arc starts at take-off and ends at landing height");
	Check(Arc_Z(z0, z1, apex, ticks / 2, ticks) > z1, "the arc rises above the cliff top halfway along a leap up");
	Check(Arc_Z(z1, z0, apex, ticks / 2, ticks) > z1, "a leap down first rises off the edge");
	bool monotone_in_range = true;
	for (int tick = 0; tick <= ticks; tick++) {
		int const z = Arc_Z(z0, z1, apex, tick, ticks);
		monotone_in_range = monotone_in_range && z >= z0 && z <= z1 + apex;
	}
	Check(monotone_in_range, "no point of the arc is below take-off or above the peak");
	Check(Arc_Z(z0, z1, apex, 7, ticks) == Arc_Z(z0, z1, apex, 7, ticks), "the same tick gives the same height");
	Check(Lerp(0, 512, 1, 3) == 170 && Lerp(512, 0, 1, 3) == 342, "ground position moves in whole leptons, truncating toward the start");
	Check(Duration(10000, 0) == TICKS_MAX && Duration(0, 0) == TICKS_MIN, "duration is clamped");
	Check(Ground_Leptons(1, 2) == 724 && Ground_Leptons(2, 2) == 512, "a diagonal leap covers more ground");

	// Every leap a link allows: a drop runs up inside its cell gathering speed, then falls clear of the rim; a spring
	// waits where it stands. Both end exactly on the landing.
	bool ends = true, runs_up = true, clears = true, bounded = true, waits = true;
	for (int dir = 0; dir < 8; dir++) {
		for (int span = 1; span <= SPAN_MAX; span++) {
			for (int levels = LEVELS_MIN; levels <= LEVELS_MAX; levels++) {
				Point const a = {128, 128, levels * level};
				Point const b = {128 + DirX[dir] * span * 256, 128 + DirY[dir] * span * 256, 0};
				Flight const drop = Plan(STYLE_DROP, b.X - a.X, b.Y - a.Y, b.Z - a.Z, level);
				bounded = bounded && drop.Lead >= RUNUP_MIN && drop.Lead <= RUNUP_MAX && drop.Air >= DROP_AIR_MIN && drop.Air <= DROP_AIR_MAX;
				Point const end = Position(drop, a, b, drop.Ticks());
				ends = ends && end.X == b.X && end.Y == b.Y && end.Z == b.Z && Position(drop, a, b, 0).X == a.X;
				int last = 0, step = 0;
				for (int tick = 1; tick <= drop.Lead; tick++) {
					Point const p = Position(drop, a, b, tick);
					int const gone = std::max(std::abs(p.X - a.X), std::abs(p.Y - a.Y));
					runs_up = runs_up && p.Z == a.Z && p.X > 0 && p.X < 256 && p.Y > 0 && p.Y < 256 && gone - last >= step - 1;
					step = gone - last;
					last = gone;
				}
				for (int tick = drop.Lead; tick <= drop.Lead + drop.Air / 3; tick++) {
					clears = clears && Position(drop, a, b, tick).Z >= a.Z - level / 4;
				}
				for (int rise : {-levels * level, levels * level}) {
					Point const c = {b.X, b.Y, a.Z + rise};
					Flight const spring = Plan(STYLE_SPRING, c.X - a.X, c.Y - a.Y, rise, level);
					Point const held = Position(spring, a, c, CROUCH_TICKS - 1);
					waits = waits && spring.Lead == CROUCH_TICKS && held.X == a.X && held.Y == a.Y && held.Z == a.Z;
					waits = waits && Position(spring, a, c, CROUCH_TICKS + 1).Z > a.Z && Position(spring, a, c, spring.Ticks()).Z == c.Z;
				}
			}
		}
	}
	Check(bounded, "the run-up and fall of a drop last a bounded number of ticks");
	Check(ends, "a drop starts at the take-off and ends on the landing");
	Check(runs_up, "the run-up stays on the ground in its cell and never slows");
	Check(clears, "a drop is still at the rim's height a third of the way over");
	Check(waits, "a spring holds still for its crouch, rises at once and ends on the landing");
	Check(Plan(STYLE_HOP, 256, 0, 0, level).Lead == 0, "the side step to a free cell has no run-up or crouch");

	// A blocked landing: the side step goes to the first free neighbour in direction order, or nowhere.
	Check(First_Free_Direction([](int dir) {return(dir == 3 || dir == 6);}) == 3, "the first free neighbour in order 0..7 is taken");
	Check(First_Free_Direction([](int) {return(true);}) == 0, "with every neighbour free the side step goes north");
	Check(First_Free_Direction([](int) {return(false);}) == -1, "with every neighbour blocked there is no side step");
	Check(!Is_Side_Step(2 * level, level) && !Is_Side_Step(-2 * level, level), "a leap of two levels is not a side step");
	Check(Is_Side_Step(0, level) && Is_Side_Step(level / 2, level), "an arc on one level is a side step");

	// A leap between two cells the ground already joins: only when it saves SHORTCUT_GAIN_MIN cells of driving.
	Check(Steps(0, 0, 3, 7) == 7 && Steps(5, 5, 5, 5) == 0, "a diagonal step counts as one cell");
	Check(Shortcut_Pays(40, 5, 3, 5) && !Shortcut_Pays(22, 5, 3, 5), "a leap pays only when it saves ten or more cells");
	Check(Shortcut_Pays(23, 5, 3, 5) && !Shortcut_Pays(22, 5, 3, 5), "the gain is measured exactly at ten cells");
	Check(!Shortcut_Pays(0, 0, 1, 0) && !Shortcut_Pays(-1, 0, 1, 0) && !Shortcut_Pays(50, -1, 1, 0), "an unknown ground route never pays");
	Check(!Shortcut_Pays(2000000000, 2000000000, 2000000000, 2000000000), "huge walks do not overflow into a shortcut");

	// Two links on a ramped plateau: the start sits on top at 10,2, the goal at the foot at 10,12.
	std::vector<Link> const ramped = {
		Link{10, 9, 10, 6, 4, 0, 3},	// right below the start
		Link{30, 9, 30, 6, 4, 0, 3},	// far off to the east
	};
	auto all = [](int, int) {return(true);};
	std::vector<Shortcut> const down_only = Shortcut_Candidates(ramped, 4, false, 10, 2, 10, 12, all);
	Check(down_only.size() == 2 && down_only[0].Link == 0 && !down_only[0].Rising, "BIKE: the nearest link leads, taken from its high end");
	Check(down_only.size() == 2 && down_only[0].Bound == 4 + 3 + 3, "the bound is the straight drive plus the span");
	std::vector<Shortcut> const reaper_up = Shortcut_Candidates(ramped, 4, true, 10, 12, 10, 2, all);
	Check(reaper_up.size() == 2 && reaper_up[0].Link == 0 && reaper_up[0].Rising, "REAPER: going up takes off from the low end");
	std::vector<Shortcut> const bike_up = Shortcut_Candidates(ramped, 4, false, 10, 12, 10, 2, all);
	Check(bike_up.size() == 2 && !bike_up[0].Rising && bike_up[0].Bound > reaper_up[0].Bound, "BIKE going up only finds dearer drops");
	Check(Shortcut_Candidates(ramped, 3, true, 10, 2, 10, 12, all).empty(), "a link higher than the type leaps is no candidate");
	Check(Shortcut_Candidates(ramped, 4, true, 10, 2, 10, 12, [](int x, int) {return(x != 10);}).size() == 1,
		"a link with an end outside the start's movement zone is no candidate");
	std::vector<Shortcut> const tie = Shortcut_Candidates({ramped[1], ramped[0]}, 4, false, 20, 2, 20, 12, all);
	Check(tie.size() == 2 && tie[0].Bound == tie[1].Bound && tie[0].Link == 0, "equal bounds keep link order");

	// Take-off filter (Drive asks every frame a leaper waits for a path): only links that start on the start cell.
	int asked = 0;
	auto counting = [&](int, int) {asked++; return(true);};
	Check(Shortcut_Candidates(ramped, 4, true, 10, 2, 10, 12, counting, true).empty() && asked == 0,
		"standing off every take-off: no candidate and no zone lookup");
	std::vector<Shortcut> const on_top = Shortcut_Candidates(ramped, 4, true, 10, 6, 10, 12, all, true);
	Check(on_top.size() == 1 && on_top[0].Link == 0 && !on_top[0].Rising && on_top[0].Bound == 0 + 3 + 3,
		"on the high end of a link: only that link, taken downwards");
	std::vector<Shortcut> const at_foot = Shortcut_Candidates(ramped, 4, true, 10, 9, 10, 2, all, true);
	Check(at_foot.size() == 1 && at_foot[0].Rising, "REAPER on the low end: the link taken upwards");
	Check(Shortcut_Candidates(ramped, 4, false, 10, 9, 10, 2, all, true).empty(), "BIKE on the low end: no take-off there");
	std::vector<Shortcut> const down_here = Shortcut_Candidates(ramped, 4, true, 10, 6, 10, 2, all, true);
	Check(down_here.size() == 1 && !down_here[0].Rising, "on the high end going up: only the drop from here, never a rise from the far end");

	// Landing damage: a small share of full strength, at least 1, never the last point.
	Check(Landing_Damage(300, 2, 300) == 6, "a 300 strength bike loses 6 on landing");
	Check(Landing_Damage(40, 2, 40) == 1, "a light vehicle loses at least 1");
	Check(Landing_Damage(300, 2, 4) == 3 && Landing_Damage(300, 2, 1) == 0, "a landing never destroys the vehicle");
	Check(Landing_Damage(300, 0, 300) == 0 && Landing_Damage(300, -5, 300) == 0, "CliffLeapDamage=0 turns it off");
	Check(Landing_Damage(300, 100, 300) == 299, "even 100 percent keeps the last point");
	Check(Landing_Damage(2000000000, 100, 2000000000) == 1999999999, "the product does not overflow");

	return(Failures == 0 ? 0 : 1);
}
