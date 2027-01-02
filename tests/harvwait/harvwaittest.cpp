/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Where a queued harvester waits round a refinery boxed in by structures.

#include "harvwait.h"

#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


using HarvWait::Point;
using HarvWait::Rect;
using HarvWait::Status;

constexpr int LO = -30;
constexpr int SIZE = 64;

// The survey window round the test refinery.
constexpr int WX0 = -HarvWait::MARGIN;
constexpr int WY0 = -HarvWait::MARGIN;
constexpr int WX1 = 3 + HarvWait::MARGIN;
constexpr int WY1 = 2 + HarvWait::MARGIN;
static_assert(LO < WX0 && LO < WY0 && LO + SIZE > WX1 + 1 && LO + SIZE > WY1 + 1, "the test map must hold the window");


// A test map round a 4x3 refinery at (0,0) with its pad at (2,1) and bib column at x=3, as the game sees it.
struct World
{
	bool Closed[SIZE][SIZE] = {};
	bool Claim[SIZE][SIZE] = {};
	bool Busy[SIZE][SIZE] = {};
	bool Rail[SIZE][SIZE] = {};
	int MinX = LO;

	World()
	{
		for (int x = 0; x < 4; x++) {
			for (int y = 0; y < 3; y++) {
				if (x != 3 && !(x == 2 && y == 1)) {
					Close(x, y);
				}
			}
		}
	}

	static bool Inside(int x, int y) { return(x >= LO && y >= LO && x < LO + SIZE && y < LO + SIZE); }
	void Close(int x, int y) { if (Inside(x, y)) Closed[x - LO][y - LO] = true; }
	void Open_Up(int x, int y) { if (Inside(x, y)) Closed[x - LO][y - LO] = false; }
	void Close_Box(int x0, int y0, int x1, int y1) { for (int x = x0; x <= x1; x++) for (int y = y0; y <= y1; y++) Close(x, y); }
	void Open_Box(int x0, int y0, int x1, int y1) { for (int x = x0; x <= x1; x++) for (int y = y0; y <= y1; y++) Open_Up(x, y); }
	void Mark_Claim(Point p) { if (Inside(p.X, p.Y)) Claim[p.X - LO][p.Y - LO] = true; }
	void Mark_Busy(int x, int y) { if (Inside(x, y)) Busy[x - LO][y - LO] = true; }
	void Mark_Rail(int x, int y) { if (Inside(x, y)) Rail[x - LO][y - LO] = true; }

	bool Open(int x, int y) const { return(Inside(x, y) && x >= MinX && !Closed[x - LO][y - LO]); }
	bool Claimed(int x, int y) const { return(Inside(x, y) && Claim[x - LO][y - LO]); }
	bool Is_Rail(int x, int y) const { return(Inside(x, y) && Rail[x - LO][y - LO]); }
	bool Is_Rail_Adjacent(int x, int y) const
	{
		return(Is_Rail(x + 1, y) || Is_Rail(x - 1, y) || Is_Rail(x, y + 1) || Is_Rail(x, y - 1));
	}
	bool Stand(int x, int y) const { return(Inside(x, y) && !Busy[x - LO][y - LO] && !Rail[x - LO][y - LO]); }
	bool Stand_Rail_Clear(int x, int y) const { return(Stand(x, y) && !Is_Rail_Adjacent(x, y)); }
};


constexpr Rect FOOTPRINT{0, 0, 4, 3};
constexpr Point PAD{2, 1};
constexpr Point MOUTH{4, 1};


HarvWait::Request Make_Request(World const & world, Point self)
{
	HarvWait::Request req;
	req.Footprint = FOOTPRINT;
	req.Pad = PAD;
	req.Mouth = MOUTH;
	req.Keep[0] = Rect{2, 0, 4, 3};
	req.KeepCount = 1;
	if (!world.Open(MOUTH.X, MOUTH.Y)) {
		req.Keep[1] = Rect{2, -1, 3, 1};
		req.Keep[2] = Rect{2, 3, 3, 1};
		req.KeepCount = 3;
	}
	req.Self = self;
	return(req);
}


void Survey(World const & world, HarvWait::Grid & grid)
{
	HarvWait::Survey(grid, FOOTPRINT, PAD, [&world](int x, int y) { return(world.Open(x, y)); });
}


Status Pick(World const & world, Point self, Point & out)
{
	HarvWait::Grid grid;
	Survey(world, grid);
	return(HarvWait::Pick(grid, Make_Request(world, self),
		[&world](int x, int y) { return(world.Stand(x, y)); },
		[&world](int x, int y) { return(world.Claimed(x, y)); }, out));
}


bool Park(World const & world, Point self, Point & out)
{
	HarvWait::Grid grid;
	Survey(world, grid);
	return(HarvWait::Park(grid, Make_Request(world, self),
		[&world](int x, int y) { return(world.Stand(x, y)); },
		[&world](int x, int y) { return(world.Claimed(x, y)); }, out));
}


bool Same(Point a, Point b) { return(a.X == b.X && a.Y == b.Y); }


constexpr Point FAR_AWAY{40, 40};

}	// namespace


int main()
{
	{
		// Open ground: the line forms on the cells beside the bib ends, as the old ring search had it.
		World world;
		Point const expect[6] = {{4, -1}, {4, 3}, {3, -1}, {3, 3}, {2, -1}, {2, 3}};
		bool same = true;
		for (int n = 0; n < 6; n++) {
			Point p;
			if (Pick(world, FAR_AWAY, p) != Status::Ok || !Same(p, expect[n])) {
				same = false;
			}
			world.Mark_Claim(p);
		}
		Check(same, "open ground: first six cells beside the bib ends, nearest the mouth first");
	}

	{
		// Structures hug three sides; one free cell beside the refinery is sealed off by them.
		World world;
		world.Close_Box(-2, -1, 3, -1);
		world.Close_Box(-2, 3, 3, 3);
		world.Close_Box(-2, 0, -2, 2);
		world.Close(-1, 0);
		world.Close(-1, 2);
		HarvWait::Grid grid;
		Survey(world, grid);
		bool pocket = false;
		bool reached = true;
		for (int n = 0; n < 12; n++) {
			Point p;
			if (Pick(world, FAR_AWAY, p) != Status::Ok) {
				reached = false;
				break;
			}
			pocket |= Same(p, Point{-1, 1});
			reached &= HarvWait::Ring_Of(grid, p) != HarvWait::UNREACHED;
			world.Mark_Claim(p);
		}
		Check(!pocket, "a free cell sealed off by structures is never chosen");
		Check(reached, "every chosen cell is reachable from the pad");
	}

	{
		// Every way onto the bib built over: the dock is sealed and the harvester parks nearest it outside.
		World world;
		world.Close_Box(2, -1, 4, -1);
		world.Close_Box(4, 0, 4, 2);
		world.Close_Box(2, 3, 4, 3);
		HarvWait::Grid grid;
		Survey(world, grid);
		Point p;
		Check(!HarvWait::Reachable(grid, FAR_AWAY), "dock entry built over: not reachable");
		Check(Pick(world, FAR_AWAY, p) == Status::Sealed, "dock entry built over: Pick says Sealed");
		Check(Park(world, FAR_AWAY, p) && Same(p, Point{1, -1}), "dock entry built over: parks on the nearest free cell outside");
	}

	{
		// A one-cell corridor leads from the dock lane to open ground; nobody waits in it.
		World world;
		world.Close_Box(WX0, WY0, WX1, WY1);
		world.Open_Up(2, 1);
		world.Open_Box(3, 0, 5, 2);
		world.Open_Box(6, 1, 8, 1);
		world.Open_Box(9, WY0, WX1, WY1);
		Point p;
		Status s = Pick(world, FAR_AWAY, p);
		Check(s == Status::Ok && p.X >= 9, "one-cell corridor: the first cell is beyond the corridor");

		// Close the open ground to a corridor too, out to the window's edge: the dock is reachable but nowhere is fit
		// to wait.
		for (int x = 9; x <= WX1; x++) {
			for (int y = WY0; y <= WY1; y++) {
				if (y != 1) {
					world.Close(x, y);
				}
			}
		}
		HarvWait::Grid grid;
		Survey(world, grid);
		Check(HarvWait::Reachable(grid, FAR_AWAY), "corridor only: dock still reachable");
		Check(Pick(world, FAR_AWAY, p) == Status::Full, "corridor only: Pick says Full");
	}

	{
		// A harvester in a walled pocket next to the refinery cannot dock and stays where it is.
		World world;
		world.Close_Box(-2, -1, 3, -1);
		world.Close_Box(-2, 3, 3, 3);
		world.Close_Box(-2, 0, -2, 2);
		world.Close(-1, 0);
		world.Close(-1, 2);
		HarvWait::Grid grid;
		Survey(world, grid);
		Point const self{-1, 1};
		Point p;
		Check(!HarvWait::Reachable(grid, self), "harvester in a walled pocket: not reachable");
		Check(Park(world, self, p) && Same(p, self), "harvester in a walled pocket: parks where it stands");
	}

	{
		// Regions joined only outside the window count as joined.
		World world;
		world.Close_Box(-3, WY0, -3, WY1);
		HarvWait::Grid grid;
		Survey(world, grid);
		Check(HarvWait::Reachable(grid, Point{-6, 1}), "regions joined outside the window: reachable");
	}

	{
		// The ring is the drive round a structure, not the straight line through it.
		World open;
		World walled;
		walled.Close_Box(5, -5, 5, -1);
		HarvWait::Grid a;
		HarvWait::Grid b;
		Survey(open, a);
		Survey(walled, b);
		Check(HarvWait::Ring_Of(a, Point{6, -3}) == 4 && HarvWait::Ring_Of(b, Point{6, -3}) > 4, "ring follows the ground round a structure");
	}

	{
		// A cell the caller refuses is passed over for the next in order.
		World world;
		world.Mark_Busy(4, -1);
		Point p;
		Check(Pick(world, FAR_AWAY, p) == Status::Ok && Same(p, Point{4, 3}), "a refused cell gives way to the next nearest");
	}

	{
		// A waiting harvester in a dead end is not shut in by the next one.
		World world;
		world.Close_Box(3, -3, 5, -3);
		world.Close(3, -2);
		world.Close(5, -2);
		world.Close(3, -1);
		world.Close(5, -1);
		world.Mark_Claim(Point{4, -2});
		Point p;
		Check(Pick(world, FAR_AWAY, p) == Status::Ok && Same(p, Point{4, 3}), "a waiting harvester is never shut in");
	}

	{
		// A window clipped by the map edge returns only cells on the map.
		World world;
		world.MinX = -1;
		bool on_map = true;
		for (int n = 0; n < 40; n++) {
			Point p;
			if (Pick(world, FAR_AWAY, p) != Status::Ok) {
				break;
			}
			on_map &= p.X >= -1;
			world.Mark_Claim(p);
		}
		Check(on_map, "clipped window: every cell on the map");
	}

	{
		// Every cell up to some ring is taken by other units: the search goes on ring by ring, nearest the mouth
		// first, until RADIUS.
		World bare;
		HarvWait::Grid grid;
		Survey(bare, grid);
		int const full[3] = {8, 16, HarvWait::RADIUS - 1};
		bool outward = true;
		for (int n = 0; n < 3; n++) {
			World world;
			for (int x = WX0; x <= WX1; x++) {
				for (int y = WY0; y <= WY1; y++) {
					int const r = HarvWait::Ring_Of(grid, Point{x, y});
					if (r >= 2 && r <= full[n]) {
						world.Mark_Busy(x, y);
					}
				}
			}
			Point p;
			outward &= Pick(world, FAR_AWAY, p) == Status::Ok && HarvWait::Ring_Of(grid, p) == full[n] + 1 && Same(p, Point{full[n] + 3, 1});
		}
		Check(outward, "near rings full: the next ring out, nearest the mouth");

		// The window still holds free cells past RADIUS; none of them is offered.
		World world;
		bool beyond = false;
		for (int x = WX0; x <= WX1; x++) {
			for (int y = WY0; y <= WY1; y++) {
				int const r = HarvWait::Ring_Of(grid, Point{x, y});
				if (r >= 2 && r <= HarvWait::RADIUS) {
					world.Mark_Busy(x, y);
				}
				beyond |= r > HarvWait::RADIUS;
			}
		}
		Point p;
		Check(beyond && Pick(world, FAR_AWAY, p) == Status::Full, "every ring to RADIUS full: Pick says Full");
	}

	{
		// Structures box in a small yard before the dock; a two-cell lane leads out past 8 steps to open ground. A long
		// line spills out along it: everyone gets a cell the pad can reach, nobody is shut in and the way stays open.
		World world;
		world.Close_Box(-9, -9, 12, 11);
		world.Open_Up(2, 1);
		world.Open_Box(3, 0, 3, 2);
		world.Open_Box(4, -1, 6, 3);
		world.Open_Box(7, 2, 12, 3);
		HarvWait::Grid grid;
		Survey(world, grid);
		Point line[20];
		bool all = true;
		bool reached = true;
		int farthest = 0;
		for (int n = 0; n < 20; n++) {
			if (Pick(world, FAR_AWAY, line[n]) != Status::Ok) {
				all = false;
				break;
			}
			int const r = HarvWait::Ring_Of(grid, line[n]);
			reached &= r != HarvWait::UNREACHED;
			farthest = r > farthest ? r : farthest;
			world.Mark_Claim(line[n]);
		}
		Check(all && reached, "boxed-in yard: twenty in line, every cell reachable");
		Check(farthest > 8, "boxed-in yard: the line goes on past 8 steps");

		World parked = world;
		for (int n = 0; n < 20 && all; n++) {
			parked.Close(line[n].X, line[n].Y);
		}
		HarvWait::Grid after;
		Survey(parked, after);
		bool clear = HarvWait::Ring_Of(after, MOUTH) != HarvWait::UNREACHED && HarvWait::Ring_Of(after, Point{20, 1}) != HarvWait::UNREACHED;
		for (int n = 0; n < 20 && all; n++) {
			bool touches = false;
			for (int dx = -1; dx <= 1; dx++) {
				for (int dy = -1; dy <= 1; dy++) {
					touches |= HarvWait::Ring_Of(after, Point{line[n].X + dx, line[n].Y + dy}) != HarvWait::UNREACHED;
				}
			}
			clear &= touches;
		}
		Check(all && clear, "boxed-in yard: nobody shut in, the way in and out stays open");
	}

	{
		// A harvester docks only when its whole load fits, or as much as the silos can ever hold.
		Check(!HarvWait::Room_Short(0, 100, 40), "room short: empty silos take the load");
		Check(!HarvWait::Room_Short(60, 100, 40), "room short: exactly enough room");
		Check(HarvWait::Room_Short(61, 100, 40), "room short: one bail too little");
		Check(HarvWait::Room_Short(99, 100, 40), "room short: one bail of room is not enough");
		Check(!HarvWait::Room_Short(0, 30, 40), "room short: a load bigger than the silos docks once they are empty");
		Check(HarvWait::Room_Short(1, 30, 40), "room short: ...but not before");
		Check(HarvWait::Room_Short(120, 100, 40), "room short: over capacity");
		Check(!HarvWait::Room_Short(100, 100, 0), "room short: an empty harvester never waits");
		Check(!HarvWait::Room_Short(0, 0, 40), "room short: no silos at all is not waited for here");
	}

	{
		// The lane covers the pad, the bib column, the mouth and both bib ends; the clearance runs CLEAR rings out.
		Rect const lane = HarvWait::Lane_Of(FOOTPRINT);
		Check(lane.Contains(PAD) && lane.Contains(MOUTH) && lane.Contains(Point{3, -0}) && lane.Contains(Point{5, 2}), "lane holds the pad, bib and mouth");
		Check(!lane.Contains(Point{1, 1}) && !lane.Contains(Point{6, 1}) && !lane.Contains(Point{3, 3}), "lane stops at its edges");
		bool ends = true;
		for (int x = 2; x <= 4; x++) {
			ends &= HarvWait::Near_Lane(lane, Point{x, -1}) && HarvWait::Near_Lane(lane, Point{x, 3});
		}
		Check(ends, "the cells across both bib ends are near the lane");
		Check(HarvWait::Near_Lane(lane, Point{5 + HarvWait::CLEAR, 1}) && !HarvWait::Near_Lane(lane, Point{6 + HarvWait::CLEAR, 1}), "clearance east of the mouth");
		Check(HarvWait::Near_Lane(lane, Point{2, -HarvWait::CLEAR}) && !HarvWait::Near_Lane(lane, Point{2, -1 - HarvWait::CLEAR}), "clearance north of the bib");
		Check(HarvWait::Lane_Reaches(lane, Rect{6 + HarvWait::CLEAR - 1, 0, 1, 1}) && !HarvWait::Lane_Reaches(lane, Rect{6 + HarvWait::CLEAR, 0, 5, 5}), "lane reaches an area only within the clearance");
		Check(HarvWait::Lane_Reaches(lane, Rect{-100, -100, 200, 200}) && !HarvWait::Lane_Reaches(lane, Rect{-20, -1 - HarvWait::CLEAR - 4, 40, 4}), "lane reaches a covering area, not one beyond it");
	}

	{
		// Sixteen harvesters wait by the first of two refineries side by side: every cell is clear of both lanes,
		// none is shared, each is reachable and the line fills nearest the pad first.
		World world;
		constexpr Rect SECOND{12, 0, 4, 3};
		for (int x = SECOND.X; x < SECOND.X + 3; x++) {
			for (int y = SECOND.Y; y < SECOND.Y + SECOND.H; y++) {
				if (!(x == SECOND.X + 2 && y == SECOND.Y + 1)) {
					world.Close(x, y);
				}
			}
		}
		Rect const lanes[2] = {HarvWait::Lane_Of(FOOTPRINT), HarvWait::Lane_Of(SECOND)};
		HarvWait::Grid grid;
		Survey(world, grid);
		Point line[16];
		bool all = true;
		bool clear = true;
		bool distinct = true;
		bool reached = true;
		bool ordered = true;
		int last = 0;
		for (int n = 0; n < 16; n++) {
			HarvWait::Request const req = Make_Request(world, FAR_AWAY);
			auto stand = [&world, &lanes](int x, int y) {
				return(world.Stand(x, y) && !HarvWait::Near_Lane(lanes[0], Point{x, y}) && !HarvWait::Near_Lane(lanes[1], Point{x, y}));
			};
			if (HarvWait::Pick(grid, req, stand, [&world](int x, int y) { return(world.Claimed(x, y)); }, line[n]) != Status::Ok) {
				all = false;
				break;
			}
			for (int b = 0; b < 2; b++) {
				clear &= !HarvWait::Near_Lane(lanes[b], line[n]);
			}
			for (int m = 0; m < n; m++) {
				distinct &= !Same(line[m], line[n]);
			}
			int const r = HarvWait::Ring_Of(grid, line[n]);
			reached &= r != HarvWait::UNREACHED;
			ordered &= r >= last;
			last = r;
			world.Mark_Claim(line[n]);
		}
		Check(all, "two refineries: sixteen harvesters all find a cell");
		Check(clear, "two refineries: no cell within the clearance of either lane");
		Check(distinct && reached, "two refineries: no cell shared, every cell reachable");
		Check(ordered, "two refineries: the line fills nearest the pad first");
	}

	{
		HarvWait::Grid grid;
		bool const big = HarvWait::Survey(grid, Rect{0, 0, HarvWait::MAX_SIDE + 1, 3}, Point{2, 1}, [](int, int) { return(true); });
		bool const pad = HarvWait::Survey(grid, Rect{0, 0, 4, 3}, Point{7, 1}, [](int, int) { return(true); });
		Point p;
		HarvWait::Request req;
		Check(!big && !pad, "oversized footprint or pad outside it: not surveyed");
		Check(HarvWait::Pick(grid, req, [](int, int) { return(true); }, [](int, int) { return(false); }, p) == Status::Unsupported,
			"Pick on an invalid grid says Unsupported");
	}

	{
		// LAND_RAILROAD / LAND_TUNNEL exclusion (AI-20): a railway runs directly across the bib/mouth approach.
		// Harvesters may still drive across open tracks to dock, but no queued harvester may wait on a rail cell.
		World world;
		for (int y = WY0; y <= WY1; y++) {
			world.Mark_Rail(4, y);
		}
		world.Mark_Rail(3, -1);
		world.Mark_Rail(3, 3);
		HarvWait::Grid grid;
		Survey(world, grid);
		Check(HarvWait::Reachable(grid, FAR_AWAY), "railway beside dock: dock remains reachable across tracks");

		Point line[16];
		bool all = true;
		bool off_rail = true;
		bool distinct = true;
		for (int n = 0; n < 16; n++) {
			if (Pick(world, FAR_AWAY, line[n]) != Status::Ok) {
				all = false;
				break;
			}
			off_rail &= !world.Is_Rail(line[n].X, line[n].Y);
			for (int m = 0; m < n; m++) {
				distinct &= !Same(line[m], line[n]);
			}
			world.Mark_Claim(line[n]);
		}
		Check(all && distinct, "railway beside dock: sixteen harvesters all find distinct waiting spots");
		Check(off_rail, "railway beside dock: no waiting harvester is placed on LAND_RAILROAD");

		// A harvester currently standing on a rail cell beside an open dock is moved off the tracks.
		Point moved;
		Check(Pick(world, Point{4, -1}, moved) == Status::Ok && !world.Is_Rail(moved.X, moved.Y),
			"railway beside dock: harvester on tracks is relocated off LAND_RAILROAD");
	}

	{
		// Sealed dock ringed by LAND_RAILROAD / LAND_TUNNEL on the nearest outside cells: Park skips tracks.
		World world;
		world.Close_Box(2, -1, 4, -1);
		world.Close_Box(4, 0, 4, 2);
		world.Close_Box(2, 3, 4, 3);
		world.Mark_Rail(1, -1);
		world.Mark_Rail(1, 3);
		Point p;
		Check(Park(world, FAR_AWAY, p) && !world.Is_Rail(p.X, p.Y),
			"sealed dock with tracks outside: Park skips LAND_RAILROAD / LAND_TUNNEL");
		Check(Park(world, Point{1, -1}, p) && !world.Is_Rail(p.X, p.Y),
			"sealed dock: harvester standing on tracks parks off LAND_RAILROAD");
	}

	{
		// Two-pass rail-crossing-adjacent wait buffer: prefer spots not orthogonally adjacent to LAND_RAILROAD
		// when clear spots exist, falling back cleanly when boxed in next to tracks.
		World world;
		for (int y = WY0; y <= WY1; y++) {
			world.Mark_Rail(5, y);
		}
		HarvWait::Grid grid;
		Survey(world, grid);
		auto pick_buffered = [&](World const & w, Point self, Point & out) -> Status {
			HarvWait::Grid g;
			Survey(w, g);
			HarvWait::Request const req = Make_Request(w, self);
			auto claimed = [&w](int x, int y) { return(w.Claimed(x, y)); };
			Status const s1 = HarvWait::Pick(g, req, [&w](int x, int y) { return(w.Stand_Rail_Clear(x, y)); }, claimed, out);
			if (s1 == Status::Ok) {
				return(s1);
			}
			return(HarvWait::Pick(g, req, [&w](int x, int y) { return(w.Stand(x, y)); }, claimed, out));
		};
		Point p;
		Check(pick_buffered(world, FAR_AWAY, p) == Status::Ok && !world.Is_Rail(p.X, p.Y) && !world.Is_Rail_Adjacent(p.X, p.Y),
			"crossing buffer: skips cells orthogonally adjacent to LAND_RAILROAD when clear spots exist");

		// When only rail-adjacent spots remain open, fallback still picks a non-rail spot rather than stalling.
		World tight;
		tight.Close_Box(WX0, WY0, WX1, WY1);
		tight.Open_Up(2, 1);
		tight.Open_Box(3, 0, 5, 2);
		tight.Open_Up(4, -1);
		tight.Open_Up(5, -1);
		tight.Mark_Rail(5, -1);
		Check(pick_buffered(tight, Point{3, 1}, p) == Status::Ok && Same(p, Point{4, -1}) && !tight.Is_Rail(p.X, p.Y),
			"crossing buffer: falls back to rail-adjacent non-rail spot when boxed in");
	}

	std::printf("%s\n", Failures == 0 ? "all checks passed" : "CHECKS FAILED");
	return(Failures == 0 ? 0 : 1);
}
