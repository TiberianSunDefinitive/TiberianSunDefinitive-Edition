/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The price of a planned wall run: one purchase per stock line of GuardRange sections.

#include "wallcost.h"
#include "wallreach.h"

#include <cstdio>
#include <vector>


namespace {

using namespace WallCost;

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


int Lines(std::vector<Step> const & cells, int length, std::vector<bool> * leads = nullptr)
{
	bool marks[256] = {};
	int const lines = Split_Lines(cells.data(), (int)cells.size(), length, marks);
	if (leads != nullptr) {
		leads->assign(marks, marks + cells.size());
	}
	return(lines);
}


std::vector<Step> Row(int x, int y, int count, int dx = 1, int dy = 0)
{
	std::vector<Step> cells;
	for (int i = 0; i < count; i++) {
		cells.push_back(Step{ x + dx * i, y + dy * i, true });
	}
	return(cells);
}


void Test_Line_Length(void)
{
	Check(Line_Length(5, false) == 5, "a concrete or Firestorm wall lays five sections a purchase");
	Check(Line_Length(0, false) == 1, "a wall with no GuardRange lays one section a purchase");
	Check(Line_Length(8, true) == 1, "a laser fence post is one post a purchase");
}


void Test_Straight(void)
{
	Check(Lines({}, 5) == 0, "no cells cost nothing");
	Check(Lines(Row(0, 0, 1), 5) == 1, "one cell is one line");
	Check(Lines(Row(0, 0, 5), 5) == 1, "five cells in a row are one line");
	Check(Lines(Row(0, 0, 6), 5) == 2, "six cells in a row round up to two lines");
	Check(Lines(Row(0, 0, 10), 5) == 2, "ten cells in a row are two lines");
	Check(Lines(Row(0, 0, 11), 5) == 3, "eleven cells in a row round up to three lines");
	Check(Lines(Row(9, 4, 7, 0, -1), 5) == 2, "a column running up is split the same way");
	Check(Lines(Row(0, 0, 7), 1) == 7, "a one-section line costs one purchase a cell");

	std::vector<bool> leads;
	Lines(Row(0, 0, 11), 5, &leads);
	Check(leads[0] && leads[5] && leads[10] && !leads[1] && !leads[4] && !leads[9], "each line's first cell is marked");
}


void Test_Breaks(void)
{
	// An L: three east, then the corner cell carries on south for three more.
	std::vector<Step> bend = Row(0, 0, 4);
	std::vector<Step> down = Row(3, 1, 3, 0, 1);
	bend.insert(bend.end(), down.begin(), down.end());
	Check(Lines(bend, 5) == 2, "a bend starts a new line");

	std::vector<Step> gap = Row(0, 0, 5);
	gap[2].Ok = false;
	std::vector<bool> leads;
	Check(Lines(gap, 5, &leads) == 2, "a cell that cannot take a wall splits the line");
	Check(!leads[2] && leads[3], "the cell after the gap starts the next line");

	std::vector<Step> diagonal = { Step{ 0, 0, true }, Step{ 1, 1, true }, Step{ 2, 2, true } };
	Check(Lines(diagonal, 5) == 3, "diagonal steps never join a line");

	std::vector<Step> jump = { Step{ 0, 0, true }, Step{ 2, 0, true } };
	Check(Lines(jump, 5) == 2, "cells that do not touch are separate lines");

	std::vector<Step> back = { Step{ 0, 0, true }, Step{ 1, 0, true }, Step{ 1, 1, true } };
	Check(Lines(back, 5) == 2, "a turn after two cells starts a new line");
}


void Test_Box(void)
{
	// A 6 x 4 box outline walked clockwise from its top left: 7 + 4 + 6 + 3 cells.
	std::vector<Step> box;
	for (int x = 0; x <= 6; x++) box.push_back(Step{ x, 0, true });
	for (int y = 1; y <= 4; y++) box.push_back(Step{ 6, y, true });
	for (int x = 5; x >= 0; x--) box.push_back(Step{ x, 4, true });
	for (int y = 3; y >= 1; y--) box.push_back(Step{ 0, y, true });
	// Top 5 + 2, right 4, bottom 5, then the bottom left corner and the left side as one straight column of 4.
	Check(Lines(box, 5) == 5, "a box costs the straight lines its outline splits into");
}


bool Snaps_To(int ax, int ay, int bx, int by, int ex, int ey)
{
	int tx = -1;
	int ty = -1;
	Snap_Straight(ax, ay, bx, by, tx, ty);
	return(tx == ex && ty == ey);
}


void Test_Snap(void)
{
	Check(Snaps_To(10, 10, 16, 12, 16, 10), "a drag longer in X keeps the start's row");
	Check(Snaps_To(10, 10, 12, 17, 10, 17), "a drag longer in Y keeps the start's column");
	Check(Snaps_To(10, 10, 14, 14, 14, 10), "a tie goes to X");
	Check(Snaps_To(10, 10, 10, 10, 10, 10), "a drag of no length ends on its start");
	Check(Snaps_To(10, 10, 4, 11, 4, 10), "a drag west snaps to the row");
	Check(Snaps_To(10, 10, 9, 3, 10, 3), "a drag north snaps to the column");
	Check(Snaps_To(10, 10, 3, 4, 3, 10), "a drag north west longer in X snaps to the row");
	Check(Snaps_To(10, 10, 8, 2, 10, 2), "a drag north west longer in Y snaps to the column");
}


void Test_Purchase(void)
{
	Check(Purchase_Frames(18) == 54, "a concrete wall's 18 frames take one factory purchase of 54");
	Check(Purchase_Frames(9) == 54, "sandbags' 9 frames take 54");
	Check(Purchase_Frames(36) == 54, "a Firestorm section's 36 frames take 54");
	Check(Purchase_Frames(0) == 54, "no build time still takes 54");
	Check(Purchase_Frames(144) == 108, "a laser fence post's 144 frames take 108");
	Check(Purchase_Frames(288) == 270, "a post at low power takes 270");
	Check(Purchase_Frames(100000) == 255 * 54, "the step is capped at 255 frames");
}


void Test_Clock(void)
{
	Check(Clock_Stage(54, 54) == 0, "a line just started shows an empty clock");
	Check(Clock_Stage(27, 54) == 27, "half way shows stage 27");
	Check(Clock_Stage(1, 54) == 53, "one frame left shows 53");
	Check(Clock_Stage(0, 54) == 53, "a due line shows 53, not a full clock");
	Check(Clock_Stage(-30, 54) == 53, "a line waiting for credits stays at 53");
	Check(Clock_Stage(10, 0) == 0, "no line time shows an empty clock");
}


void Test_Plan_Stage(void)
{
	Check(Plan_Stage(12, 12) == 0, "a plan with every line left shows an empty clock");
	Check(Plan_Stage(6, 12) == 26, "half the lines paid shows stage 26");
	Check(Plan_Stage(0, 12) == 53, "every line paid shows 53");
	Check(Plan_Stage(3, 0) == 0, "no peak shows an empty clock");
	Check(Plan_Stage(15, 12) == 0, "more lines than the peak shows an empty clock");
}


void Test_Snapped_Label(void)
{
	// A wobbly 12 cell drag east is snapped to its row, so the label prices a straight run.
	int tx = 0;
	int ty = 0;
	Snap_Straight(0, 0, 11, 1, tx, ty);
	Check(Lines(Row(0, 0, tx + 1), 5) == 3 && ty == 0, "a snapped run of 12 is three lines");
}


// The furthest cell along a row a wall can be placed at, placing one by one outward from a base structure at 0.
int Wall_Creep(int reach, bool walls_not_base)
{
	bool owned[64] = {};
	int furthest = 0;
	for (int x = 1; x < 64; x++) {
		bool passes = false;
		for (int around = x - reach; around <= x + reach; around++) {
			if (around < 0 || around >= 64 || around == x) {
				continue;
			}
			bool const base_there = around == 0 && WallReach::Counts_As_Base(true, false, false, walls_not_base);
			passes = passes || WallReach::Is_Source(true, owned[around], base_there, walls_not_base);
		}
		if (!passes) {
			break;
		}
		owned[x] = true;
		furthest = x;
	}
	return(furthest);
}


void Test_Reach(void)
{
	Check(WallReach::Counts_As_Base(true, false, false, true), "a base structure counts under the Definitive rules");
	Check(!WallReach::Counts_As_Base(true, true, false, false), "a garrisonable structure never counts");
	Check(!WallReach::Counts_As_Base(false, false, false, false), "BaseNormal=no never counts");
	Check(WallReach::Counts_As_Base(true, false, true, false), "a wall kind with BaseNormal=yes counts in the original");
	Check(!WallReach::Counts_As_Base(true, false, true, true), "no wall, gate or post counts under the Definitive rules");
	Check(WallReach::Is_Source(true, true, false, false), "an owned cell lets a wall be placed in the original");
	Check(!WallReach::Is_Source(true, true, false, true), "an owned cell does not under the Definitive rules");
	Check(!WallReach::Is_Source(false, true, false, false), "an owned cell never lets a structure be placed");
	Check(WallReach::Is_Source(true, false, true, true), "a base structure lets a wall be placed under the Definitive rules");
	Check(WallReach::Is_Source(false, true, true, true), "a base structure lets a structure be placed");
	Check(WallReach::Plan_Chains(true, false) && !WallReach::Plan_Chains(true, true) && !WallReach::Plan_Chains(false, false), "a plan chains through its own cells in the original only");
	Check(Wall_Creep(5, false) == 63, "in the original walls creep across the whole row");
	Check(Wall_Creep(5, true) == 5, "under the Definitive rules walls stop at the base's reach");
}


bool Reaches(bool inside_counts, int at_x, int at_y)
{
	// A structure of 3 by 2 cells at 100,100 with Adjacent=2, which reaches three cells.
	return(WallReach::Any_Cell_In_Reach(100, 100, 3, 2, 3, inside_counts, 512, 512, [at_x, at_y](int x, int y) { return(x == at_x && y == at_y); }));
}


int Cells_Asked(int x, int y, int width, int height, int reach, bool inside_counts)
{
	int count = 0;
	bool off_map = false;
	WallReach::Any_Cell_In_Reach(x, y, width, height, reach, inside_counts, 512, 512, [&count, &off_map](int cx, int cy) {
		count++;
		off_map = off_map || cx < 0 || cy < 0 || cx >= 512 || cy >= 512;
		return(false);
	});
	return(off_map ? -1 : count);
}


void Test_Structure_Reach(void)
{
	Check(Reaches(false, 97, 100) && !Reaches(false, 96, 100), "the reach ends three cells to the west");
	Check(Reaches(false, 105, 101) && !Reaches(false, 106, 101), "the reach ends three cells to the east");
	Check(Reaches(false, 100, 97) && !Reaches(false, 100, 96), "the reach ends three cells to the north");
	Check(Reaches(false, 100, 104) && !Reaches(false, 100, 105), "the reach ends three cells to the south");
	Check(Reaches(false, 97, 97) && Reaches(false, 105, 104), "the corners count");
	Check(!Reaches(false, 101, 101) && Reaches(true, 101, 101), "the structure's own cells count only for a levelling pad");
	Check(Cells_Asked(100, 100, 3, 2, 3, false) == 9 * 8 - 6, "every other cell in reach is asked once");
	Check(Cells_Asked(0, 0, 1, 1, 3, false) == 15 && Cells_Asked(511, 511, 1, 1, 3, false) == 15, "no cell outside the map is asked");
	Check(Cells_Asked(100, 100, 2, 2, 513, false) == 512 * 512 - 4, "a very large reach covers the map and no more");
	Check(Cells_Asked(100, 100, 2, 2, 0, false) == 0 && Cells_Asked(100, 100, 2, 2, -4, true) == 0, "without a reach nothing is asked");
}

}


void Test_Cell_Price(void)
{
	Check(Cell_Price(250, 5) == 50, "a 250 credit wall that lays five cells costs 50 a cell");
	Check(Cell_Price(25, 5) == 5, "a 25 credit sandbag purchase costs 5 a cell");
	Check(Cell_Price(75, 16) == 5, "a 75 credit pad of sixteen cells shows 5 a cell");
	Check(Cell_Price(0, 5) == 0, "a free purchase stays free");
	Check(Cell_Price(3, 5) == 1, "a cell costs at least one credit");
	Check(Cell_Price(250, 1) == 250, "a one-cell purchase keeps its price");
	Check(5 * Cell_Price(250, 5) == 250, "five cells at the cell price equal one purchase");
	Check(Total_Price(5, 250, 5) == 250, "a full line costs exactly one purchase");
	Check(Total_Price(16, 75, 16) == 75, "a full pad costs exactly one purchase");
	Check(Total_Price(1, 75, 16) == 5, "one cell of a pad rounds up");
	Check(Total_Price(17, 75, 16) == 80, "seventeen cells of a pad cost a pad and a cell");
	Check(Total_Price(0, 75, 16) == 0, "no cells cost nothing");
	Check(Affordable_Cells(120, 50, 5) == 2, "120 credits pay for two 50 credit cells");
	Check(Affordable_Cells(500, 50, 5) == 5, "a rich purse pays for the whole plan");
	Check(Affordable_Cells(0, 50, 5) == 0, "an empty purse pays for nothing");
	Check(Affordable_Cells(10, 0, 5) == 5, "a free cell is always affordable");
}


void Test_Pavement_Brush(void)
{
	// A pad of sixteen cells at 75 credits shows 5 a cell; a click lays one cell for that, a drag pays each cell.
	int const price = Cell_Price(75, 16);
	Check(price == 5, "the pavement brush's cell costs the cameo price");
	Check(1 * price == Cell_Price(75, 16), "a one-cell click costs exactly the cameo price");
	Check(Affordable_Cells(12, price, 9) == 2, "twelve credits pave two cells of a nine cell drag");
	Check(Affordable_Cells(5, price, 1) == 1, "a click's cell is paid by the pad handed back");
	Check(Affordable_Cells(4, price, 9) == 0, "four credits do not reach one cell");
	Check(Affordable_Cells(-5, price, 9) == 0, "a level fee past the credits reaches no cell");
	Check(Affordable_Cells(1000, price, 9) == 9, "a rich purse paves the whole drag");
}


void Test_Cell_Build_Time(void)
{
	Check(Cell_Build_Time(500, 5, 54) == 100, "a cell takes its share of the purchase's time");
	Check(Cell_Build_Time(500, 16, 54) == 54, "the share is never under one frame a step");
	Check(Cell_Build_Time(18, 5, 54) == 18, "a purchase already under 54 frames keeps its time");
	Check(Cell_Build_Time(300, 1, 54) == 300, "one cell a purchase keeps the stock time");
	Check(Cell_Build_Time(0, 5, 54) == 0, "no build time stays none");
	Check(5 * Cell_Build_Time(500, 5, 54) == 500, "five cells take as long as one stock purchase");
	Check(Purchase_Frames(Cell_Build_Time(18, 5, 54)) == 54, "a wall cell still takes the factory's 54 frame minimum");
}


int main(void)
{
	Test_Line_Length();
	Test_Straight();
	Test_Breaks();
	Test_Box();
	Test_Snap();
	Test_Purchase();
	Test_Clock();
	Test_Plan_Stage();
	Test_Snapped_Label();
	Test_Reach();
	Test_Structure_Reach();
	Test_Cell_Price();
	Test_Pavement_Brush();
	Test_Cell_Build_Time();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
