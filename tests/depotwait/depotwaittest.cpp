/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The waiting line at a service depot: distinct cells off the pad and its ring, the pad stays reachable
// for 8 and 16 waiting vehicles, and the line is served in order.

#include "depotwait.h"

#include <cstdio>
#include <vector>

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

constexpr Rect FOOTPRINT{10, 10, 3, 3};
constexpr Point PAD{11, 11};
constexpr Point MOUTH{13, 11};

struct Room
{
	bool Wall[64][64] = {};
	bool Open(int x, int y) const { return(x >= 0 && y >= 0 && x < 64 && y < 64 && !Wall[y][x]); }
};

// Places count vehicles one after another, each claiming its cell, and returns how many found a place.
int Place_Line(Room const & room, int count, std::vector<Point> & cells)
{
	HarvWait::Grid grid;
	bool const planned = HarvWait::Survey(grid, FOOTPRINT, PAD, [&room](int x, int y) { return(room.Open(x, y)); });
	if (!planned) {
		return(0);
	}
	int placed = 0;
	for (int v = 0; v < count; v++) {
		HarvWait::Request const req = DepotWait::Make_Request(FOOTPRINT, PAD, MOUTH, Point{30, 30});
		auto claimed = [&cells](int x, int y) {
			for (Point const & c : cells) {
				if (c.X == x && c.Y == y) {
					return(true);
				}
			}
			return(false);
		};
		Point spot;
		auto stand = [](int, int) { return(true); };
		if (HarvWait::Pick(grid, req, stand, claimed, spot) != HarvWait::Status::Ok) {
			break;
		}
		cells.push_back(spot);
		placed++;
	}
	return(placed);
}

void Check_Line(Room const & room, int count, char const * label)
{
	std::vector<Point> cells;
	int const placed = Place_Line(room, count, cells);
	char text[128];
	std::snprintf(text, sizeof(text), "%s: every vehicle gets a place (%d)", label, count);
	Check(placed == count, text);

	bool distinct = true;
	bool clear = true;
	for (size_t a = 0; a < cells.size(); a++) {
		Point const c = cells[a];
		for (size_t b = a + 1; b < cells.size(); b++) {
			distinct &= !(c.X == cells[b].X && c.Y == cells[b].Y);
		}
		clear &= !(c.X >= FOOTPRINT.X - 1 && c.X <= FOOTPRINT.X + FOOTPRINT.W && c.Y >= FOOTPRINT.Y - 1 && c.Y <= FOOTPRINT.Y + FOOTPRINT.H);
	}
	std::snprintf(text, sizeof(text), "%s: places are distinct", label);
	Check(distinct, text);
	std::snprintf(text, sizeof(text), "%s: none on the pad or the ring round it", label);
	Check(clear, text);

	// With every waiting cell closed, a vehicle outside can still drive onto the pad.
	Room blocked = room;
	for (Point const & c : cells) {
		blocked.Wall[c.Y][c.X] = true;
	}
	HarvWait::Grid grid;
	HarvWait::Survey(grid, FOOTPRINT, PAD, [&blocked](int x, int y) { return(blocked.Open(x, y)); });
	std::snprintf(text, sizeof(text), "%s: the pad stays reachable past the line", label);
	Check(grid.Border, text);
}

// Pad busy: vehicles are sent one after another, near ones later than far ones; one leaves on a new order. The
// pad then serves the rest strictly in the order they were sent.
void Check_Served_In_Order()
{
	struct Waiter { int Joined; int Distance; int ID; bool Gone; };
	std::vector<Waiter> line = {{100, 2000, 7, false}, {130, 300, 3, false}, {130, 600, 2, false}, {180, 256, 9, false}, {240, 900, 4, false}};
	line[3].Gone = true;
	std::vector<int> served;
	for (;;) {
		int head = -1;
		for (int i = 0; i < (int)line.size(); i++) {
			if (line[i].Gone) {
				continue;
			}
			bool first = true;
			for (int j = 0; j < (int)line.size(); j++) {
				if (j != i && !line[j].Gone && DepotWait::Ahead(line[j].Joined, line[j].Distance, line[j].ID, line[i].Joined, line[i].Distance, line[i].ID)) {
					first = false;
				}
			}
			if (first) {
				Check(head == -1, "exactly one waiting vehicle has the turn");
				head = i;
			}
		}
		if (head == -1) {
			break;
		}
		served.push_back(line[head].ID);
		line[head].Gone = true;
	}
	Check(served == std::vector<int>({7, 3, 2, 4}), "the pad serves the line in the order sent; the reordered vehicle is skipped");
}

}

int main()
{
	Room open;
	Check_Line(open, 8, "open ground, 8");
	Check_Line(open, 16, "open ground, 16");

	// A depot against a wall on three sides, open to the east only.
	Room tight;
	for (int i = 0; i < 64; i++) {
		tight.Wall[5][i] = true;
		tight.Wall[17][i] = true;
		tight.Wall[i][5] = true;
	}
	Check_Line(tight, 8, "walled depot, 8");
	Check_Line(tight, 16, "walled depot, 16");

	Check(DepotWait::Ahead(50, 900, 9, 70, 100, 1), "the vehicle sent first is ahead, however far");
	Check(!DepotWait::Ahead(70, 100, 1, 50, 900, 9), "a vehicle sent later is behind, however near");
	Check(DepotWait::Ahead(50, 100, 9, 50, 200, 1), "of two sent on one frame the nearer is ahead");
	Check(DepotWait::Ahead(50, 100, 1, 50, 100, 9), "the lower ID is ahead on a full tie");
	Check(!DepotWait::Ahead(50, 100, 9, 50, 100, 1), "the higher ID is behind on a full tie");
	Check(!DepotWait::Ahead(50, 100, 1, 50, 100, 1), "a vehicle is not ahead of itself");
	Check(DepotWait::Ahead(0, 900, 9, 50, 100, 1), "a vehicle of an older save (frame 0) is ahead of one sent since");

	Check_Served_In_Order();

	return(Failures == 0 ? 0 : 1);
}
