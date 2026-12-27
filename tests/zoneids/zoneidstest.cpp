/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// 32-bit zone and subzone ids: the staged links come out in the order the old packed 16-bit table gave
// them in, ids past 65535 stay distinct, banned edges ignore the order of their ends, and the 16-bit ids
// of an older save widen correctly.

#include "savestamps.h"
#include "zoneids.h"
#include "zonelinks.h"

#include <cstdio>
#include <cstring>
#include <utility>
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


// The table the old build staged subzone links in: a packed 32-bit key (second | first << 16), 256
// buckets chosen by the low four bits of each id, a pair kept once, and the links read out bucket by bucket.
struct LegacyTable {
	struct Entry {
		unsigned int Key;
		bool CrossBlock;
	};

	std::vector<Entry> Buckets[256];

	void Add(int first, int second, bool crossblock)
	{
		unsigned int const key = (unsigned int)second | ((unsigned int)first << 16);
		unsigned int const bucket = ((unsigned int)second & 0xF) | (((unsigned int)first & 0xF) << 4);
		for (Entry const & entry : Buckets[bucket]) {
			if (entry.Key == key) {
				return;
			}
		}
		Buckets[bucket].push_back(Entry{key, crossblock});
	}
};


unsigned int Random_State = 12345;

unsigned int Next_Random(void)
{
	Random_State = Random_State * 1664525u + 1013904223u;
	return(Random_State >> 8);
}


void Test_Link_Order_Matches_The_Old_Table()
{
	for (int round = 0; round < 20; round++) {
		LegacyTable legacy;
		ZoneLinkStaging staging;
		int const count = 50 + round * 400;
		int const range = round % 2 == 0 ? 40 : 65536;
		for (int i = 0; i < count; i++) {
			int const first = (int)(Next_Random() % range);
			int const second = (int)(Next_Random() % range);
			bool const cross = (Next_Random() & 1) != 0;
			legacy.Add(first, second, cross);
			staging.Add(first, second, cross);
		}

		std::vector<ZoneLinkStaging::Link> expected;
		for (std::vector<LegacyTable::Entry> const & bucket : legacy.Buckets) {
			for (LegacyTable::Entry const & entry : bucket) {
				expected.push_back(ZoneLinkStaging::Link{(int)(entry.Key >> 16), (int)(entry.Key & 0xFFFF), entry.CrossBlock});
			}
		}

		std::vector<ZoneLinkStaging::Link> actual;
		staging.For_Each([&actual](ZoneLinkStaging::Link const & link) {actual.push_back(link);});

		bool same = actual.size() == expected.size() && (int)actual.size() == staging.Count();
		for (size_t i = 0; same && i < actual.size(); i++) {
			same = actual[i].First == expected[i].First && actual[i].Second == expected[i].Second && actual[i].CrossBlock == expected[i].CrossBlock;
		}
		char what[96];
		std::snprintf(what, sizeof(what), "staged links come out in the old order (round %d, %d links)", round, (int)actual.size());
		Check(same, what);
	}

	ZoneLinkStaging staging;
	staging.Add(3, 9, true);
	staging.Add(3, 9, false);
	staging.Add(9, 3, false);
	int seen = 0;
	bool first_flag = false;
	staging.For_Each([&seen, &first_flag](ZoneLinkStaging::Link const & link) {
		if (link.First == 3 && link.Second == 9) {
			first_flag = link.CrossBlock;
		}
		seen++;
	});
	Check(seen == 2 && first_flag, "a pair is kept once, the first flag wins, and (a,b) is not (b,a)");

	staging.Clear();
	Check(staging.Count() == 0, "clearing the staging empties it");
	staging.Add(3, 9, false);
	Check(staging.Count() == 1, "a cleared staging takes a pair again");
}


void Test_Wide_Ids()
{
	ZoneLinkStaging staging;
	// 16-bit packing would have made (70000, 5) the same pair as (4464, 5).
	staging.Add(70000, 5, false);
	staging.Add(70000 - 65536, 5, false);
	staging.Add(100000, 200000, true);
	staging.Add(2000000000, 2147483647, false);
	std::vector<ZoneLinkStaging::Link> links;
	staging.For_Each([&links](ZoneLinkStaging::Link const & link) {links.push_back(link);});
	Check(links.size() == 4, "ids that differ only above bit 15 stay distinct pairs");
	bool kept = false;
	for (ZoneLinkStaging::Link const & link : links) {
		kept = kept || (link.First == 2000000000 && link.Second == 2147483647);
	}
	Check(kept, "ids past 65535 and up to INT_MAX come out unchanged");
	Check(ZoneLinkStaging::Bucket_Of(0x12345, 0x6789A) == (0xA | (0x5 << 4)), "the bucket is chosen by the low four bits of each id");

	ZonePairSet pairs;
	pairs.emplace(70000, 5);
	pairs.emplace(4464, 5);
	pairs.emplace(70000, 5);
	Check(pairs.size() == 2, "the zone adjacency set tells 70000 from 4464");
}


void Test_Edge_Bans()
{
	ZoneEdgeBans bans;
	Check(!bans.Is_Banned(4, 9), "nothing is banned at first");
	Check(bans.Ban(9, 4), "a link can be banned");
	Check(bans.Is_Banned(4, 9) && bans.Is_Banned(9, 4), "a banned link is banned whichever way round its ends are asked");
	Check(!bans.Ban(4, 9), "banning it again adds nothing");
	Check(!bans.Ban(7, 7) && !bans.Is_Banned(7, 7), "a subzone is never banned from itself");
	Check(bans.Ban(70000, 4) && bans.Is_Banned(4, 70000) && !bans.Is_Banned(4464, 4), "banned ids past 65535 are not mistaken for their low halves");
	Check(bans.Count() == 2, "two links are banned");
	bans.Clear();
	Check(bans.Count() == 0 && !bans.Is_Banned(4, 9), "clearing lifts every ban");
}


struct WideCell {
	unsigned char Passability;
	unsigned char Height;
	unsigned short Padding;
	int ZoneID;
};


void Test_Widening_An_Older_Save()
{
	static_assert(sizeof(ZoneIds::NarrowCellRecord) == 4, "an older save's cell record is four bytes");
	static_assert(sizeof(WideCell) == 8, "the current cell record is eight bytes");

	// The bytes an older build wrote: passability, height, then the 16-bit zone id, little endian.
	unsigned char const bytes[] = {1, 2, 0x34, 0x12,  3, 4, 0xFF, 0xFF,  0, 0, 0, 0,  5, 6, 0xFE, 0xFF};
	ZoneIds::NarrowCellRecord narrow[4];
	std::memcpy(narrow, bytes, sizeof(bytes));
	WideCell wide[4];
	std::memset(wide, 0xCD, sizeof(wide));
	ZoneIds::Widen_Cell_Records(narrow, wide, 4);
	Check(wide[0].Passability == 1 && wide[0].Height == 2 && wide[0].ZoneID == 0x1234, "a cell record widens with its fields intact");
	Check(wide[1].ZoneID == 0xFFFF && wide[3].ZoneID == 0xFFFE, "a cell zone id is widened as an unsigned value");
	Check(wide[2].ZoneID == 0 && wide[0].Padding == 0 && wide[3].Padding == 0, "the padding is cleared so the saved bytes are the same each time");

	unsigned short const layer[] = {0xFFFF, 2, 3, 0xFFFF, 400};
	int widened[5];
	ZoneIds::Widen_Layer(layer, widened, 5);
	Check(widened[0] == ZoneIds::Void, "entry 0 of an older layer, 0xFFFF, becomes the void marker");
	Check(widened[1] == 2 && widened[2] == 3 && widened[4] == 400, "the other layer entries keep their values");
	Check(widened[3] == 0xFFFF, "a 0xFFFF past entry 0 is an ordinary zone number");

	Check(ZoneIds::Answer(ZoneIds::Void) == 0xFFFF, "a void cell answers the number it always did");
	Check(ZoneIds::Answer(5) == 5 && ZoneIds::Answer(0) == 0 && ZoneIds::Answer(70000) == 70000, "any other zone number is answered as stored");
	Check(ZoneIds::Answer(widened[0]) == 0xFFFF, "a widened old save answers a void cell as the old build did");
}


void Test_Records_Of_A_Save()
{
	int const side = 5;
	int const outside = 6;
	std::vector<WideCell> records(side * side, WideCell{outside, 0, 0, 0});
	for (int y = 1; y < side - 1; y++) {
		for (int x = 1; x < side - 1; x++) {
			records[x + y * side] = WideCell{0, 0, 0, x % 3};
		}
	}
	Check(ZoneIds::Records_Fit(records.data(), side, 3, outside), "the records of an ordinary map fit, zone 0 inside it included");
	Check(!ZoneIds::Records_Fit(records.data(), side, 2, outside), "a zone number needs its place in the tables");

	WideCell & inner = records[2 + 2 * side];
	inner.ZoneID = -1;
	Check(!ZoneIds::Records_Fit(records.data(), side, 3, outside), "a zone number is not negative");
	inner.ZoneID = 1;
	inner.Passability = outside + 1;
	Check(!ZoneIds::Records_Fit(records.data(), side, 3, outside), "a passability is one of the game's");
	inner.Passability = 0;
	records[2].Passability = 0;
	Check(!ZoneIds::Records_Fit(records.data(), side, 3, outside), "the rim lies outside the map");
}


void Test_Save_Stamp()
{
	Check(SaveStamps::Wide_Zones == 0x000236 && SaveStamps::Newest > SaveStamps::Wide_Zones, "wide zone ids take stamp 0x000236");
	Check(SaveStamps::Is_Known(0x000235) && SaveStamps::Is_Known(0x000234) && SaveStamps::Is_Known(0x000236), "the stamps up to it still load");
	Check(!SaveStamps::Is_Known(SaveStamps::Newest + 1), "a stamp past the newest does not");
}

}


int main()
{
	Test_Link_Order_Matches_The_Old_Table();
	Test_Wide_Ids();
	Test_Edge_Bans();
	Test_Widening_An_Older_Save();
	Test_Records_Of_A_Save();
	Test_Save_Stamp();
	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
