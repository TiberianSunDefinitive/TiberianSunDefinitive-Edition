/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks the rules of the generator's creeks: the pieces and what stands for them on a copy of the map, how many creeks a
// map gets, and the ways found over small pieces of land.

#include "rmgcreek.h"

#include <cstdint>
#include <cstdio>
#include <set>
#include <vector>

using namespace RMGCreek;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

struct Source
{
	std::uint32_t State;
	int operator()(int lo, int hi)
	{
		State ^= State << 13;
		State ^= State >> 17;
		State ^= State << 5;
		return lo + (int)(State % (std::uint32_t)(hi - lo + 1));
	}
};

int Count(Kind kind)
{
	int count = 0;
	for (Piece const & piece : PIECES) count += piece.Is == kind ? 1 : 0;
	return count;
}

int First(Kind kind)
{
	int piece = 0;
	while (PIECES[piece].Is != kind) piece++;
	return piece;
}

void Check_Pieces()
{
	Check(PIECE_COUNT == 38 && Count(Kind::RUN) == 2 && Count(Kind::BEND) == 4 && Count(Kind::MEET) == 4 && Count(Kind::END) == 4 && Count(Kind::SLOPE) == 4
		&& Count(Kind::SWING) == 4 && Count(Kind::WIDE) == 4 && Count(Kind::SPRING) == 4 && Count(Kind::POOL) == 2 && Count(Kind::MOUTH) == 4 && Count(Kind::FALL) == 2,
		"the set has its 38 pieces");
	bool is_on_rim = true;
	bool is_apart = true;
	for (Piece const & piece : PIECES) {
		for (int n = 0; n < piece.Count; n++) {
			Opening const & open = piece.Open[n];
			Offset const step = Step(open.At);
			int const x = open.X + step.X;
			int const y = open.Y + step.Y;
			is_on_rim = is_on_rim && open.X >= 0 && open.Y >= 0 && open.X < piece.Width && open.Y < piece.Height
				&& (x < 0 || y < 0 || x >= piece.Width || y >= piece.Height);
			for (int k = 0; k < n; k++) is_apart = is_apart && piece.Open[k].At != open.At;
		}
	}
	Check(is_on_rim, "every open side lies on the rim of its piece");
	Check(is_apart, "and no piece has two on one side");
	Check(Opposite(NORTH) == SOUTH && Opposite(WEST) == EAST && Turned(NORTH, 0) == NORTH && Turned(EAST, 1) == WEST && Turned(NORTH, 2) == WEST && Turned(EAST, 2) == SOUTH
		&& Turned(NORTH, 3) == EAST, "sides turn with the copies of a map");
	Check(Cells_Along(PIECES[0]) == 1 && Cells_Along(PIECES[First(Kind::SWING)]) == 3 && Cells_Along(PIECES[First(Kind::WIDE)]) == 2 && Cells_Along(PIECES[First(Kind::POOL)]) == 3
		&& Cells_Along(PIECES[First(Kind::SPRING)]) == 2 && Cells_Along(PIECES[First(Kind::MOUTH)]) == 2 && Cells_Along(PIECES[First(Kind::END)]) == 1, "a piece is as long as its way");
	Check(Original(32) == 3 && Original(33) == 11 && Original(34) == 19 && Original(35) == 27 && Original(36) == 1 && Original(37) == 21 && Original(31) == NO_PIECE && Original(38) == NO_PIECE
		&& Original(NO_PIECE) == NO_PIECE, "mouths and falls know the pieces they stand for");
}

void Check_Sisters()
{
	bool is_same = true;
	bool is_back = true;
	bool has_all = true;
	for (int piece = 0; piece < PIECE_COUNT; piece++) {
		is_same = is_same && Sister(piece, 0) == piece;
		for (int copy = 1; copy < 4; copy++) {
			int const sister = Sister(piece, copy);
			is_back = is_back && (sister == NO_PIECE || (PIECES[sister].Is == PIECES[piece].Is && Sister(sister, copy) == piece));
		}
		has_all = has_all && Has_Sisters(piece, 4) == (!Is_Kind(piece, Kind::FALL) && !Is_Kind(piece, Kind::MEET) && !Is_Kind(piece, Kind::SPRING));
	}
	Check(is_same, "a piece is its own copy where nothing is turned");
	Check(is_back, "the sister of a sister is the piece itself");
	Check(has_all, "all but falls, meetings and springs have a sister on every copy");
	Check(Has_Sisters(26, 1) && Has_Sisters(26, 2) && Has_Sisters(29, 2) && !Has_Sisters(6, 2) && !Has_Sisters(36, 2), "springs have one where the map is turned by a half, the others not even there");
	Check(Sister(14, 1) == 16 && Sister(15, 1) == 17 && Sister(14, 2) == 17 && Sister(15, 2) == 16, "a slope falls the way its copy does");
	Check(Sister(32, 1) == 34 && Sister(33, 1) == 35 && Sister(32, 2) == 33 && Sister(34, 2) == 35, "a mouth opens to the water of its copy");
	Check(Sister(36, 1) == NO_PIECE && Sister(37, 1) == NO_PIECE && Sister(36, 2) == 37 && Sister(36, 3) == NO_PIECE, "no fall runs away from the viewer");
	Check(Sister(6, 1) == NO_PIECE && Sister(6, 3) == 7 && Sister(9, 2) == NO_PIECE, "a meeting keeps the side the water leaves by");
}

void Check_Meetings()
{
	Check(Meeting(EAST, WEST, NORTH) == 6 && Meeting(NORTH, WEST, EAST) == 6 && Meeting(NORTH, SOUTH, EAST) == 7 && Meeting(EAST, WEST, SOUTH) == 8 && Meeting(NORTH, WEST, SOUTH) == 9,
		"a creek joins another where the water can leave by the last side");
	Check(Meeting(WEST, EAST, NORTH) == NO_PIECE && Meeting(NORTH, SOUTH, WEST) == NO_PIECE && Meeting(SOUTH, NORTH, EAST) == NO_PIECE && Meeting(EAST, WEST, EAST) == NO_PIECE,
		"and nowhere else");
}

void Check_Number()
{
	Source roll{77};
	bool is_in = true;
	int few = 0;
	int many = 0;
	int wet = 0;
	for (int i = 0; i < 2000; i++) {
		int const small = Creeks_For(300, 0, 1, roll);
		int const large = Creeks_For(400000, 100, 1, roll);
		int const quarter = Creeks_For(400000, 100, 4, roll);
		is_in = is_in && small == 1 && large == MOST_CREEKS && quarter == MOST_CREEKS / 4;
		few += Creeks_For(27000, 0, 1, roll);
		many += Creeks_For(27000, 50, 1, roll);
		wet += Creeks_For(27000, 100, 1, roll);
	}
	Check(is_in, "a map has one creek at the least and eight at the most, its copies among them");
	Check(many > 2000 * 29 / 10 && many < 2000 * 31 / 10, "one creek for 9000 dry cells");
	Check(few < many && many < wet, "the more the more water is asked for");
	Check(Creeks_For(0, 0, 2, roll) == 1 && Creeks_For(-5, -5, 1, roll) == 1, "never none");
}


// Free ground all over, level with itself.
Field Flat(int size, int level = 0)
{
	Field field;
	field.Width = size;
	field.Height = size;
	Ground ground;
	ground.IsFree = true;
	ground.Level = (signed char)level;
	field.Cells.assign((std::size_t)size * size, ground);
	return field;
}

Ground & At(Field & field, int x, int y)
{
	return field.Cells[(std::size_t)y * field.Width + x];
}

// Hills of tolls, as the generator lays them over a map.
void Set_Tolls(Field & field, std::uint32_t seed)
{
	Source roll{seed};
	int const size = field.Width / 8 + 2;
	std::vector<int> knots((std::size_t)size * size);
	for (int & knot : knots) knot = roll(0, 64);
	for (int y = 0; y < field.Height; y++) {
		for (int x = 0; x < field.Width; x++) {
			int const i = y / 8 * size + x / 8;
			int const upper = knots[i] * (8 - x % 8) + knots[i + 1] * (x % 8);
			int const lower = knots[i + size] * (8 - x % 8) + knots[i + size + 1] * (x % 8);
			At(field, x, y).Toll = (unsigned char)((upper * (8 - y % 8) + lower * (y % 8)) / 64);
		}
	}
}

/*
 * Is this a creek as it should be: piece joined to piece, all of them on ground made for them, nowhere uphill, and never
 * so near to itself that two of its banks would run together?
 */
bool Is_Sound(Field const & field, Course const & course)
{
	for (int n = 0; n < (int)course.size(); n++) {
		Part const & part = course[n];
		if (!Is_Kind(part.Piece, Kind::MEET) && !Is_Room(field, part)) return false;
		for (int k = 0; k < n; k++) {
			if (Cells_Between(part, course[k]) < (n - k < 3 ? 0 : 1)) return false;
		}
		if (n == 0) continue;
		int const in = Way_In(course, n);
		if (in < 0 || (in != 0 && Is_One_Way(PIECES[part.Piece].Is))) return false;
		Part const & before = course[n - 1];
		int out = 0;
		while (!(Gate_At(before, out) == Across(Gate_At(part, in)))) out++;
		if (Level_At(field, before, out) != Level_At(field, part, in)) return false;
	}
	return Way_In(course, 0) == -1;
}

int Cells_Of(Course const & course)
{
	int cells = 0;
	for (Part const & part : course) cells += Cells_Along(PIECES[part.Piece]);
	return cells;
}

bool Has(Course const & course, Kind kind)
{
	for (Part const & part : course) {
		if (Is_Kind(part.Piece, kind)) return true;
	}
	return false;
}

void Check_Ways()
{
	bool is_sound = true;
	bool is_long = true;
	bool is_there = true;
	bool is_alike = true;
	bool is_counted = true;
	int pieces = 0;
	int runs = 0;
	int seconds = 0;
	int bent = 0;
	int winding = 0;
	int pools = 0;
	std::set<int> lengths;
	Source roll{4711};
	for (int n = 0; n < 60; n++) {
		Field field = Flat(120);
		Set_Tolls(field, 1000 + n);
		for (int i = 0; i < 40; i++) At(field, roll(5, 114), roll(5, 114)).Ends = i % 2 ? Goal::THICKET : Goal::BOG;
		Part const source = {First(Kind::SPRING) + n % 4, 60, 60};
		Search const search(field, source, 70, 99 + n);
		Search const again(field, source, 70, 99 + n);
		is_alike = is_alike && search.Arrivals.size() == again.Arrivals.size();
		int const pick = Choose_Arrival(search.Arrivals, 50, roll);
		if (pick < 0) {
			is_there = false;
			continue;
		}
		Course const course = search.Way_To(search.Arrivals[pick]);
		Course const other = is_alike ? again.Way_To(again.Arrivals[pick]) : Course();
		is_alike = is_alike && course.size() == other.size();
		for (std::size_t i = 0; is_alike && i < course.size(); i++) {
			is_alike = course[i].Piece == other[i].Piece && course[i].X == other[i].X && course[i].Y == other[i].Y;
		}
		is_sound = is_sound && Is_Sound(field, course);
		int const cells = Cells_Of(course);
		is_long = is_long && cells >= LEAST_CELLS && cells <= MOST_CELLS && cells == search.Arrivals[pick].Cells;
		Part const & last = course.back();
		is_there = is_there && Is_Kind(last.Piece, Kind::END) && field.At(last.X, last.Y).Ends == search.Arrivals[pick].At && course.front().Piece == source.Piece;
		lengths.insert(cells);
		int const seconds_before = seconds;
		for (std::size_t i = 0; i < course.size(); i++) {
			pieces++;
			runs += Is_Kind(course[i].Piece, Kind::RUN);
			seconds += i > 0 && Is_Kind(course[i].Piece, Kind::RUN) && Is_Kind(course[i - 1].Piece, Kind::RUN);
			winding += Is_Kind(course[i].Piece, Kind::SWING) || Is_Kind(course[i].Piece, Kind::WIDE);
			pools += Is_Kind(course[i].Piece, Kind::POOL);
		}
		int const away = Cells_Away(course.front(), course.back());
		bent += cells > 2 * away;
		is_counted = is_counted && search.Arrivals[pick].Away == away && search.Arrivals[pick].SecondRuns == seconds - seconds_before;
	}
	Check(is_there, "a spring on open ground finds a way to a bog or a thicket");
	Check(is_sound, "its pieces join, lie on free ground and keep off each other");
	Check(is_long, "it is 12 to 70 cells long");
	Check(is_counted && bent < 6, "it leads away from its spring");
	Check(is_alike, "the same numbers give the same creek");
	Check(lengths.size() > 15, "creeks differ in length");
	std::printf("    of %d pieces %d runs, %d a second one, %d swings and wide bends, %d pools\n", pieces, runs, seconds, winding, pools);
	Check(winding * 5 > pieces * 2 && winding > 2 * runs, "swings and wide bends are the rule");
	Check(seconds * 12 < pieces, "two runs in a row are the exception");
	Check(pools > 0 && pools < 60, "now and then there is a pool");

	Field field = Flat(120);
	At(field, 60, 55).Ends = Goal::BOG;
	Search const near_by(field, Part{First(Kind::SPRING), 60, 62}, 70, 1);
	bool is_winding = true;
	for (Search::Arrival const & arrival : near_by.Arrivals) is_winding = is_winding && Cells_Of(near_by.Way_To(arrival)) >= LEAST_CELLS;
	Check(is_winding, "no creek goes straight to an end that is too near");
	field = Flat(200);
	At(field, 100, 10).Ends = Goal::BOG;
	Check(Search(field, Part{First(Kind::SPRING), 100, 100}, 70, 1).Arrivals.empty(), "nor is one too far");
	field = Flat(120);
	At(field, 60, 30).Ends = Goal::BOG;
	for (int x = 0; x < 120; x++) At(field, x, 45).IsFree = false;
	Check(Search(field, Part{First(Kind::SPRING), 60, 62}, 70, 1).Arrivals.empty(), "nor one behind ground no creek may cover");
}

void Check_Slopes()
{
	// High ground in the north, low ground in the south, and a slope between them that falls to the south.
	Field field = Flat(100, 1);
	Set_Tolls(field, 5);
	for (int y = 50; y < 100; y++) {
		for (int x = 0; x < 100; x++) At(field, x, y).Level = 0;
	}
	for (int x = 0; x < 100; x++) At(field, x, 50).Down = SOUTH;
	Field low = field;
	At(field, 48, 75).Ends = Goal::BOG;
	At(low, 48, 25).Ends = Goal::BOG;
	Search const down(field, Part{26 + SOUTH, 48, 30}, 70, 3);
	bool is_sound = !down.Arrivals.empty();
	for (Search::Arrival const & arrival : down.Arrivals) {
		Course const course = down.Way_To(arrival);
		is_sound = is_sound && Is_Sound(field, course) && Has(course, Kind::SLOPE);
	}
	Check(is_sound, "a creek goes down a slope by the piece made for it");
	Check(Search(low, Part{26 + NORTH, 48, 70}, 70, 3).Arrivals.empty(), "and never up one");

	Field level = field;
	for (int x = 0; x < 100; x++) At(level, x, 50).Down = NO_SIDE;
	Check(Search(level, Part{26 + SOUTH, 48, 30}, 70, 3).Arrivals.empty(), "a step without a slope stops it");
}

void Check_Falls()
{
	// A cliff that faces south, four levels high: its rim in row 48, its two cells in rows 49 and 50.
	int const fall = First(Kind::FALL);
	Field field = Flat(100, 4);
	Set_Tolls(field, 6);
	for (int y = 50; y < 100; y++) {
		for (int x = 0; x < 100; x++) At(field, x, y).Level = 0;
	}
	for (int y = 48; y <= 50; y++) {
		for (int x = 0; x < 100; x++) At(field, x, y).IsFree = false;
	}
	At(field, 48, 75).Ends = Goal::THICKET;
	Check(Search(field, Part{26 + SOUTH, 48, 30}, 70, 3).Arrivals.empty(), "a cliff stops a creek");

	At(field, 50, 49).Twin = (signed char)fall;
	Check(Search(field, Part{26 + SOUTH, 48, 30}, 70, 3).Arrivals.empty(), "the rim behind its top as well");
	At(field, 50, 48).IsFree = true;
	At(field, 50, 48).Cut = SOUTH;
	Search const search(field, Part{26 + SOUTH, 48, 30}, 70, 3);
	bool is_sound = !search.Arrivals.empty();
	for (Search::Arrival const & arrival : search.Arrivals) {
		Course const course = search.Way_To(arrival);
		is_sound = is_sound && Is_Sound(field, course) && Has(course, Kind::FALL) && arrival.HasFall;
		for (std::size_t n = 1; n < course.size(); n++) {
			is_sound = is_sound && (!Is_Kind(course[n].Piece, Kind::FALL) || (course[n - 1].Piece == 1 && course[n - 1].X == 50 && course[n - 1].Y == 48));
		}
	}
	Check(is_sound, "but a run cuts through the rim to a fall");

	Field bare = field;
	for (int x = 0; x < 100; x++) At(bare, x, 48).IsFree = true;
	for (int x = 0; x < 100; x++) At(bare, x, 48).Cut = x == 50 ? SOUTH : EAST;
	bool is_straight = true;
	for (std::uint32_t salt = 1; salt < 20; salt++) {
		Search const other(bare, Part{26 + SOUTH, 48, 30}, 70, salt);
		for (Search::Arrival const & arrival : other.Arrivals) {
			for (Part const & part : other.Way_To(arrival)) {
				is_straight = is_straight && !(part.Y <= 48 && part.Y + PIECES[part.Piece].Height > 48 && part.Piece > 1);
			}
		}
	}
	Check(is_straight, "nothing but a run lies on a rim");
}

void Check_Crossings()
{
	// A road from west to east in row 50 with a cell on both sides that no creek may cover, but for one place.
	Field field = Flat(100);
	Set_Tolls(field, 9);
	for (int y = 49; y <= 51; y++) {
		for (int x = 0; x < 100; x++) At(field, x, y).IsFree = false;
	}
	At(field, 48, 75).Ends = Goal::BOG;
	Check(Search(field, Part{26 + SOUTH, 48, 30}, 70, 3).Arrivals.empty(), "a road stops a creek");
	for (int y = 49; y <= 51; y++) {
		At(field, 51, y).IsFree = true;
		At(field, 51, y).IsCrossed = true;
		At(field, 51, y).Cut = SOUTH;
		At(field, 51, y).Toll = 0;
	}
	Search const search(field, Part{26 + SOUTH, 48, 30}, 70, 3);
	bool is_sound = !search.Arrivals.empty();
	bool is_free = is_sound;
	for (Search::Arrival const & arrival : search.Arrivals) {
		Course const course = search.Way_To(arrival);
		is_sound = is_sound && Is_Sound(field, course);
		int below = 0;
		int seconds = 0;
		for (std::size_t n = 0; n < course.size(); n++) {
			bool const is_run = Is_Kind(course[n].Piece, Kind::RUN);
			bool const is_below = course[n].X == 51 && course[n].Y >= 49 && course[n].Y <= 51;
			below += is_below && course[n].Piece == 1 ? 1 : 0;
			seconds += is_run && !is_below && n > 0 && Is_Kind(course[n - 1].Piece, Kind::RUN) ? 1 : 0;
		}
		is_sound = is_sound && below == 3 && arrival.HasBridge;
		is_free = is_free && arrival.SecondRuns == seconds;
	}
	Check(is_sound, "where a bridge can lie it runs straight across");
	Check(is_free, "and those runs do not count for a ditch");

	At(field, 40, 40).Ends = Goal::THICKET;
	Search const both(field, Part{26 + SOUTH, 48, 30}, 70, 3);
	bool is_told = !both.Arrivals.empty();
	for (Search::Arrival const & arrival : both.Arrivals) {
		is_told = is_told && arrival.HasBridge == (arrival.At == Goal::BOG);
	}
	Check(is_told, "an end tells whether a road lies on the way to it");

	auto passes_both = [](int second) {
		Field roads = Flat(100);
		Set_Tolls(roads, 9);
		for (int const road : {45, second}) {
			for (int y = road - 1; y <= road + 1; y++) {
				for (int x = 0; x < 100; x++) {
					At(roads, x, y).IsFree = x == 51;
					At(roads, x, y).IsCrossed = x == 51;
					At(roads, x, y).Cut = SOUTH;
				}
			}
		}
		for (int x = 44; x <= 58; x++) At(roads, x, second + 8).Ends = Goal::BOG;
		return !Search(roads, Part{26 + SOUTH, 48, 35}, 70, 3).Arrivals.empty();
	};
	Check(passes_both(70), "a creek passes under a second road far from the first");
	Check(!passes_both(55), "but not right behind it");

	// The only end lies so near behind a road that the creek would stop at the bridge.
	Field near_end = Flat(100);
	for (int y = 49; y <= 51; y++) {
		for (int x = 0; x < 100; x++) {
			At(near_end, x, y).IsFree = x == 51;
			At(near_end, x, y).IsCrossed = x == 51;
			At(near_end, x, y).Cut = SOUTH;
		}
	}
	At(near_end, 51, 54).Ends = Goal::THICKET;
	Check(Search(near_end, Part{26 + SOUTH, 48, 30}, 70, 3).Arrivals.empty(), "it goes on for some cells beyond a road");
	At(near_end, 51, 57).Ends = Goal::THICKET;
	Check(!Search(near_end, Part{26 + SOUTH, 48, 30}, 70, 3).Arrivals.empty(), "and may end then");
}

void Check_Mouths()
{
	int const mouth = First(Kind::MOUTH);		// opens to the south
	Field field = Flat(100);
	Set_Tolls(field, 7);
	for (int y = 60; y < 100; y++) {
		for (int x = 0; x < 100; x++) At(field, x, y).IsFree = false;
	}
	At(field, 40, 60).Twin = (signed char)mouth;
	At(field, 55, 60).Twin = (signed char)(mouth + 1);
	At(field, 50, 35).Ends = Goal::THICKET;
	Search const search(field, Part{26 + EAST, 30, 30}, 70, 3);
	int mouths = 0;
	bool is_sound = true;
	for (Search::Arrival const & arrival : search.Arrivals) {
		if (arrival.At != Goal::MOUTH) continue;
		mouths++;
		Course const course = search.Way_To(arrival);
		is_sound = is_sound && Is_Sound(field, course) && course.back().Piece == mouth && course.back().X == 40 && course.back().Y == 60;
	}
	Check(mouths > 0 && is_sound, "a creek comes out at a shore piece that faces its way");

	Source roll{99};
	int taken = 0;
	for (int i = 0; i < 1000; i++) taken += search.Arrivals[Choose_Arrival(search.Arrivals, 40, roll)].At == Goal::MOUTH ? 1 : 0;
	Check(taken > 650 && taken < 1000, "and likes that better than a thicket");
}

void Check_Joining()
{
	// An older creek runs west along row 50, from one end of the land to the other.
	Field field = Flat(100);
	Set_Tolls(field, 8);
	for (int x = 0; x < 100; x++) {
		for (int y = 49; y <= 51; y++) At(field, x, y).IsBeside = true;
		At(field, x, 50).IsFree = false;
		At(field, x, 50).In = EAST;
		At(field, x, 50).Out = WEST;
	}
	At(field, 50, 80).Ends = Goal::BOG;
	Search const search(field, Part{26 + SOUTH, 50, 25}, 70, 3);
	bool is_sound = !search.Arrivals.empty();
	for (Search::Arrival const & arrival : search.Arrivals) {
		Course const course = search.Way_To(arrival);
		is_sound = is_sound && arrival.At == Goal::MEETING && Is_Sound(field, course) && course.back().Piece == 6 && course.back().Y == 50;
		for (std::size_t n = 0; n + 2 < course.size(); n++) is_sound = is_sound && course[n].Y + PIECES[course[n].Piece].Height <= 49;
	}
	Check(is_sound, "a creek that comes to an older one joins it");

	Field other = field;
	for (int x = 0; x < 100; x++) {
		At(other, x, 50).In = WEST;
		At(other, x, 50).Out = EAST;
	}
	bool crosses = false;
	Search const away(other, Part{26 + SOUTH, 50, 25}, 70, 3);
	for (Search::Arrival const & arrival : away.Arrivals) crosses = crosses || arrival.At == Goal::MEETING;
	Check(!crosses, "but not one whose water runs the other way");
}

void Check_Choice()
{
	Source roll{12345};
	std::vector<Search::Arrival> arrivals;
	Check(Choose_Arrival(arrivals, 40, roll) == -1, "without a place to end there is no creek");
	Search::Arrival arrival;
	arrival.At = Goal::THICKET;
	arrival.Cells = 14;
	arrival.Away = 30;
	arrivals.push_back(arrival);
	Check(Choose_Arrival(arrivals, 40, roll) == 0, "a single one is taken");
	arrival.Cells = 40;
	arrivals.push_back(arrival);
	arrival.Cells = 34;
	arrivals.push_back(arrival);
	arrival.Cells = 60;
	arrivals.push_back(arrival);
	int taken[4] = {};
	for (int i = 0; i < 3000; i++) taken[Choose_Arrival(arrivals, 40, roll)]++;
	Check(taken[0] == 0 && taken[1] > 800 && taken[2] > 800 && taken[3] > 800, "of several one that is long enough");
	arrival.Cells = 20;
	arrival.HasFall = true;
	Check(Worth(arrival, 40) > Worth(arrivals[1], 40), "a fall on the way counts more than length");
	arrival.HasFall = false;
	arrival.At = Goal::MOUTH;
	Check(Worth(arrival, 40) > Worth(arrivals[1], 40), "so does a shore");
	arrival.At = Goal::LOWLAND;
	Check(Worth(arrival, 40) > 0 && Worth(arrival, 40) < Worth(arrivals[1], 40), "low ground is the last choice");
	arrival = arrivals[1];
	arrival.Away = 10;
	Check(Worth(arrival, 40) * 2 < Worth(arrivals[1], 40), "a creek that comes back to its spring is worth little");
	arrival = arrivals[1];
	arrival.SecondRuns = 10;
	Check(Worth(arrival, 40) * 3 < Worth(arrivals[1], 40) * 2, "and a straight one less than one that winds");
}

}


int main()
{
	Check_Pieces();
	Check_Sisters();
	Check_Meetings();
	Check_Number();
	Check_Ways();
	Check_Slopes();
	Check_Falls();
	Check_Crossings();
	Check_Mouths();
	Check_Joining();
	Check_Choice();
	std::printf("%d failed\n", Failures);
	return Failures == 0 ? 0 : 1;
}
