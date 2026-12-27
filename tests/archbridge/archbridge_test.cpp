/*
 * The layout of the arch pictures, the choice of crossings and the places of the piers (archlayout.h).
 */

#include "archlayout.h"

#include <cstdio>
#include <set>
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


/*
 * The lengths of the arches a crossing falls into.
 */
std::vector<int> Arches(std::vector<int> const & footing)
{
	std::vector<int> cells;
	int from = 0;
	for (int const pier : ArchBridge::Piers(footing)) {
		cells.push_back(pier - from);
		from = pier;
	}
	cells.push_back(int(footing.size()) - from);
	return(cells);
}


void Test_Frames(void)
{
	using namespace ArchBridge;
	std::set<int> seen;
	for (int axis = 0; axis < 2; axis++) {
		for (int cells = SHORTEST; cells <= LONGEST; cells++) {
			for (int slice = 0; slice < cells; slice++) {
				int const index = Slice_Index(axis == 0, cells, slice);
				for (int const frame : { index, SHAKEN + index, MIRROR + index, TORN + 2 * index, TORN + 2 * index + 1 }) {
					seen.insert(frame);
				}
			}
		}
		for (int wet = 0; wet < 2; wet++) {
			for (int part = PART_WALL; part <= PART_MIRROR; part++) {
				seen.insert(Pier_Frame(axis == 0, wet != 0, PierPartType(part)));
			}
		}
	}
	Check(int(seen.size()) == FRAMES && *seen.begin() == 0 && *seen.rbegin() == FRAMES - 1, "every frame has one meaning, none is left over");
}


void Test_Choice(void)
{
	int chosen = 0;
	int none = 0;
	int all = 0;
	int grows = 0;
	for (int y = 0; y < 100; y++) {
		for (int x = 0; x < 100; x++) {
			chosen += ArchBridge::Is_Chosen(x, y, 65);
			none += ArchBridge::Is_Chosen(x, y, 0);
			all += ArchBridge::Is_Chosen(x, y, 100);
			grows += ArchBridge::Is_Chosen(x, y, 30) && !ArchBridge::Is_Chosen(x, y, 65);
		}
	}
	Check(chosen > 6300 && chosen < 6700, "a share of 65 takes about 65 crossings of a hundred");
	Check(none == 0 && all == 10000, "a share of 0 takes none, one of 100 all");
	Check(grows == 0, "a greater share keeps the crossings of a smaller one");
}


void Test_Piers(void)
{
	using namespace ArchBridge;
	bool single = true;
	bool sound = true;
	bool equal = true;
	for (int length = 0; length <= 60; length++) {
		std::vector<int> const cells = Arches(std::vector<int>(length, FOOTING_DRY));
		int least = LONGEST;
		int most = 0;
		int total = 0;
		for (int const n : cells) {
			least = std::min(least, n);
			most = std::max(most, n);
			total += n;
		}
		single = single && (length > LONGEST || cells.size() == 1);
		sound = sound && total == length && (length <= LONGEST || (least >= 3 && most <= LONGEST));
		equal = equal && most - least <= 1;
	}
	Check(single, "up to eight cells are one arch");
	Check(sound, "the arches of a longer crossing fill it and have pictures");
	Check(equal, "on even ground they differ by a cell at most");

	Check(Arches(std::vector<int>(23, FOOTING_DRY)).size() == 3, "a canyon of 23 cells is crossed in three arches");

	std::vector<int> river(12, FOOTING_DRY);
	river[8] = FOOTING_WATER;
	Check(ArchBridge::Piers(river) == std::vector<int>({ 8 }), "a pier moves two cells to stand in the water");
	river[8] = FOOTING_DRY;
	river[5] = FOOTING_SHORE;
	Check(ArchBridge::Piers(river) == std::vector<int>({ 5 }), "a shore is as good as water");

	std::vector<int> road(12, FOOTING_DRY);
	road[6] = FOOTING_BLOCKED;
	std::vector<int> const beside = ArchBridge::Piers(road);
	Check(beside.size() == 1 && (beside[0] == 5 || beside[0] == 7), "no pier on a road where there is ground beside it");
}

}

int main()
{
	Test_Frames();
	Test_Choice();
	Test_Piers();
	std::printf("%d failures\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
