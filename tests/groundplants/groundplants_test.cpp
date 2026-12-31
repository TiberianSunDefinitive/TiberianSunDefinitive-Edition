/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "groundplants.h"

#include <cstdio>
#include <set>

using namespace GroundPlants;

static int Failures = 0;


static void Check(bool ok, char const * what)
{
	if (!ok) {
		std::printf("FAILED: %s\n", what);
		Failures++;
	}
}


static std::vector<Picture> Test_List(void)
{
	static char const * const lines[] = {
		"A0,0,green:rough:mold,4", "B0,0,green:mold,1", "C0,0,clear:rough:green:earth:dry,4", "D0,0,clear:green:mold,4", "E0,0,swamp:dry,4", "F0,0,sand:earth:dry:rough,4",
		"A1,1,green:rough:mold,4", "B1,1,green:mold,1", "C1,1,clear:rough:green:earth:dry,4", "D1,1,clear:green:mold,4", "E1,1,swamp:dry,4", "F1,1,sand:earth:dry:rough,4",
		"A2,2,green:rough:mold,4", "B2,2,green:mold,1", "C2,2,clear:rough:green:earth:dry,4", "D2,2,clear:green:mold,4", "E2,2,swamp:dry,4", "F2,2,sand:earth:dry:rough,4"
	};
	std::vector<Picture> list;
	for (char const * const line : lines) {
		Picture picture;
		Check(Parse(line, picture), "a line of the list is read");
		list.push_back(picture);
	}
	return list;
}


/// A field whose pictures are ovals of several sizes with a shadow to the right.
static Field Test_Field(void)
{
	std::vector<Picture> const list = Test_List();
	Field field;
	field.Set_List(list);
	int const w = 36;
	int const h = 24;
	for (size_t i = 0; i < list.size(); ++i) {
		std::vector<uint8_t> solid(size_t(w * h), uint8_t(0));
		float const size = 0.6f + 0.08f * float(i % 6);
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				float const dx = (float(x) - 14.0f) / (12.0f * size);
				float const dy = (float(y) - 11.0f) / (9.0f * size);
				float const sx = (float(x) - 21.0f) / (11.0f * size);
				float const sy = (float(y) - 14.0f) / (5.0f * size);
				solid[size_t(y * w + x)] = (dx * dx + dy * dy < 1.0f || sx * sx + sy * sy < 1.0f) ? 1 : 0;
			}
		}
		field.Set_Shape(int(i), solid.data(), w, h, 14, 12);
	}
	return field;
}


static Spot Open_Spot(unsigned ground)
{
	Spot spot;
	spot.Ground = ground;
	spot.IsOpen = true;
	return spot;
}


static void Show_All(Field & field, int stage)
{
	for (int y = 0; y < field.Dimension(); ++y) {
		for (int x = 0; x < field.Dimension(); ++x) {
			field.Set_State(x, y, stage);
		}
	}
}


static std::vector<uint16_t> All_Lists(Field const & field)
{
	size_t const blocks = size_t(field.Dimension() * SUB) * size_t(field.Dimension() * SUB);
	return std::vector<uint16_t>(field.List(0, 0), field.List(0, 0) + blocks * ENTRIES);
}


static void Test_Lines(void)
{
	Picture picture;
	Check(Parse(" PLOWG03 , 1 , Green : MOLD , 4 ", picture) && picture.Name == "PLOWG03" && picture.Stage == 1 && picture.Grounds == (GREEN | MOLD) && picture.Weight == 4,
		"blanks and capitals of a line do not matter");
	Check(!Parse("", picture), "an empty line is refused");
	Check(Parse("ABCDEFGHIJKLMNO,0,green,4", picture) && !Parse("ABCDEFGHIJKLMNOP,0,green,4", picture) && !Parse(std::string(300, 'A') + ",0,green,4", picture),
		"a name too long for a file is refused");
	Check(!Parse("A,3,green,4", picture), "a fourth stage is refused");
	Check(!Parse("A,0,grass,4", picture), "an unknown ground is refused");
	Check(!Parse("A,0,green,0", picture), "a weight of nothing is refused");
	Check(!Parse("A,0,green", picture), "a line without a weight is refused");
}


static void Test_Groups(void)
{
	int const n = 96;
	Field field = Test_Field();
	field.Strew(n, 7u, [](int, int) { return Open_Spot(GREEN); });
	int bare = 0;
	int most = 0;
	bool apart = true;
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			int count = 0;
			for (int i = 0; i < PER_CELL; ++i) {
				if (field.Plant_At(x, y, i).Kind == Field::NONE) {
					continue;
				}
				++count;
				for (int ny = std::max(y - 1, 0); ny <= std::min(y + 1, n - 1); ++ny) {
					for (int nx = std::max(x - 1, 0); nx <= std::min(x + 1, n - 1); ++nx) {
						for (int k = 0; k < PER_CELL; ++k) {
							Field::Plant const & one = field.Plant_At(x, y, i);
							Field::Plant const & other = field.Plant_At(nx, ny, k);
							if ((nx == x && ny == y && k == i) || other.Kind == Field::NONE) {
								continue;
							}
							float const dx = float((nx - x) * GRID + int(other.X) - int(one.X));
							float const dy = float((ny - y) * GRID + int(other.Y) - int(one.Y));
							float const far_off = std::sqrt((dx - dy) * (dx - dy) + (dx + dy) * (dx + dy)) * (24.0f / GRID);
							apart = apart && far_off >= Look::APART && (other.Kind != one.Kind || far_off >= Look::APART_ALIKE);
						}
					}
				}
			}
			bare += (count == 0) ? 1 : 0;
			most = std::max(most, count);
		}
	}
	std::printf("green: %d plants on %d cells, %d%% of them bare, at most %d on one\n", field.Count(), n * n, 100 * bare / (n * n), most);
	Check(bare > n * n * 40 / 100 && bare < n * n * 70 / 100, "about half of the ground is bare");
	Check(field.Count() > n * n / 2, "green ground has plenty");
	Check(most > 1, "a cell may have several");
	Check(apart, "none stand in one another, nor beside one of their own kind");

	Field again = Test_Field();
	again.Strew(n, 7u, [](int, int) { return Open_Spot(GREEN); });
	Show_All(field, 0);
	Show_All(again, 0);
	field.Update(1);
	again.Update(1);
	Check(All_Lists(field) == All_Lists(again), "the same map is strewn the same");
	again.Strew(n, 8u, [](int, int) { return Open_Spot(GREEN); });
	Show_All(again, 0);
	again.Update(1);
	Check(All_Lists(field) != All_Lists(again), "another one is not");

	int const on_green = field.Count();
	field.Strew(n, 7u, [](int, int) { return Open_Spot(CLEAR); });
	int const on_clear = field.Count();
	field.Strew(n, 7u, [](int x, int y) { Spot spot = Open_Spot(CLEAR); spot.IsTree = x % 5 == 0 && y % 5 == 0; return spot; });
	int const by_trees = field.Count();
	field.Strew(n, 7u, [](int, int) { return Open_Spot(SAND); });
	std::printf("green %d, clear %d, clear among trees %d, sand %d\n", on_green, on_clear, by_trees, field.Count());
	Check(on_clear < on_green * 4 / 5 && by_trees > on_clear * 5 / 4, "fewer on clear ground, more by trees");
	Check(field.Count() > 0 && field.Count() < on_clear, "few on sand");
	field.Strew(n, 7u, [](int, int) { return Spot(); });
	Check(field.Count() == 0, "nothing where nothing may stand");
}


static void Test_Lists(void)
{
	int const n = 40;
	Field field = Test_Field();
	auto const spots = [](int x, int y) { Spot spot = Open_Spot((x / 8 + y / 8) % 2 == 0 ? GREEN : ROUGH); spot.Level = x / 20; return spot; };
	field.Strew(n, 3u, spots);
	Show_All(field, 1);
	std::vector<Field::Box> const & boxes = field.Update(1);
	Check(boxes.size() == 1 && boxes[0].W == n * SUB && boxes[0].H == n * SUB, "the first update is of everything");
	Check(field.Update(1).empty(), "and nothing is left to do");

	bool complete = true;
	bool level = true;
	int longest = 0;
	for (int by = 0; by < n * SUB; ++by) {
		for (int bx = 0; bx < n * SUB; ++bx) {
			std::multiset<int> wanted;
			for (int y = std::max(by / SUB - 2, 0); y <= std::min(by / SUB + 2, n - 1); ++y) {
				for (int x = std::max(bx / SUB - 2, 0); x <= std::min(bx / SUB + 2, n - 1); ++x) {
					for (int i = 0; i < PER_CELL; ++i) {
						Field::Plant const & plant = field.Plant_At(x, y, i);
						int const picture = (plant.Kind != Field::NONE) ? field.Picture_Of(plant.Kind, 1) : -1;
						int const rx = x * GRID + plant.X;
						int const ry = y * GRID + plant.Y;
						if (picture >= 0 && field.Touches_Block(picture, rx, ry, bx, by)) {
							wanted.insert(Field::Entry_Of(picture, rx - bx * STEP, ry - by * STEP));
							level = level && x / 20 == bx / SUB / 20;
						}
					}
				}
			}
			std::multiset<int> got;
			int row = -1;
			for (int i = 0; i < ENTRIES; ++i) {
				int const entry = field.List(bx, by)[i];
				if (entry != 0) {
					got.insert(entry);
					complete = complete && (entry & 31) + (entry >> 5 & 31) >= row;
					row = (entry & 31) + (entry >> 5 & 31);
				}
			}
			longest = std::max(longest, int(wanted.size()));
			complete = complete && got == wanted;
		}
	}
	std::printf("%d plants, at most %d touch a block\n", field.Count(), longest);
	Check(complete, "a block lists all plants that touch it, back to front");
	Check(longest >= 2 && longest <= ENTRIES, "no list runs over");
	Check(level, "no plant lies over ground of another level");

	std::vector<uint16_t> const before = All_Lists(field);
	int cx = -1;
	int cy = -1;
	for (int y = 10; y < n && cx < 0; ++y) {
		for (int x = 10; x < n && cx < 0; ++x) {
			if (field.Has_Plants(x, y)) {
				cx = x;
				cy = y;
			}
		}
	}
	field.Set_State(cx, cy, CLOSED);
	Check(field.Update(10).size() == 1 && All_Lists(field) != before, "the plants of a closed cell go");
	field.Set_State(cx, cy, 1);
	field.Update(10);
	Check(All_Lists(field) == before, "and come back as they were");
	field.Set_State(cx, cy, 2);
	field.Update(10);
	Check(All_Lists(field) != before, "a stage has pictures of its own");
}


static void Test_Stages(void)
{
	int count[4][STAGES] = {};
	int boundary = 0;
	float const at[4] = { 1.0f, 2.0f, 4.0f, 9.0f };
	for (int i = 0; i < 4; ++i) {
		for (int k = 0; k < 1000; ++k) {
			uint32_t const hash = Hash(uint32_t(k), uint32_t(i), 5u);
			if (i == 0 && (hash & 0xffffu) == 0xffffu) ++boundary;
			++count[i][Stage_At(at[i], hash)];
		}
	}
	Check(count[0][2] == 1000 - boundary && count[0][1] == boundary, "at one cell only the outer boundary can be touched");
	Check(Stage_At(1.0f, 0xffffu) == 1 && Stage_At(1.0f, 0xfffeu) == 2, "the exact changed boundary belongs to the touched belt");
	Check(count[1][1] == 1000, "at two cells all plants are touched");
	Check(Stage_At(2.8f, 0u) == 1 && Stage_At(2.8f, 0xffffu) == 0, "the touched belt varies around 2.8 cells");
	Check(count[2][0] == 1000 && count[3][0] == 1000, "at four cells and beyond all plants are healthy");
}


int main(void)
{
	Test_Lines();
	Test_Groups();
	Test_Lists();
	Test_Stages();
	if (Failures == 0) {
		std::printf("groundplants: all passed\n");
	}
	return Failures == 0 ? 0 : 1;
}
