/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Rules for map lines, rules values and archive indexes, and the block decompressor the map
// layers are read through.

#include "maprules.h"

#include "lcw.h"
#include "lcwstraw.h"
#include "xstraw.h"

#include <cstdio>
#include <cstring>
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


void Test_Fields(void)
{
	Check(MapRules::Field_Count("") == 0, "an empty line has no field");
	Check(MapRules::Field_Count(",,,") == 0, "commas alone make no field");
	Check(MapRules::Field_Count("a,,b,c,") == 3, "empty fields do not count");
	Check(MapRules::Field_Number("0000000000000000004") == 4, "a number with leading zeros is read whole");
	Check(MapRules::Object_Fields(true) == 6 && MapRules::Object_Fields(false) == 5, "a cell takes one field or two");
}


void Test_Trigger_Counts(void)
{
	Check(MapRules::Event_Count("1,8,0,0") == 1, "one event is read");
	Check(MapRules::Event_Count("2,8,0,0,13,3,5,7,1,0,0") == 2, "a longer event is passed over whole");
	Check(MapRules::Event_Count("1,13,4,5") == 1, "the extra parameters may be absent");
	Check(MapRules::Event_Count("3,8,0,0,13,0") == 1, "an event cut short is not counted");
	Check(MapRules::Event_Count("-1,8,0,0") == 0, "a negative count is nothing");
	Check(MapRules::Event_Count(",,") == 0, "a line without a count has no event");

	Check(MapRules::Action_Count("1,11,4,Text:1,0,0,0,0,A") == 1, "one action is read");
	Check(MapRules::Action_Count("2,11,4,x,0,0,0,0,A,53,2,y,0,0,0,0,A") == 2, "two actions are read");
	Check(MapRules::Action_Count("1000000,11,4") == 1, "no more actions than the line has fields for");
	Check(MapRules::Action_Count("-5,11,4") == 0, "a negative action count is nothing");
	Check(MapRules::Action_Count("") == 0, "an empty line has no action");
}


struct LinkedItem
{
	LinkedItem const * Next;
};


void Test_Paths_And_Links(void)
{
	int const path[2] = {0, 7};
	int const beyond[2] = {0, 8};
	Check(MapRules::Path_Usable(path, 2, false), "a tunnel leads through steps in the eight directions");
	Check(!MapRules::Path_Usable(beyond, 2, false), "another number is no step");
	Check(MapRules::Path_Usable(path, 0, true), "a mouth that is its own exit has no step");
	Check(!MapRules::Path_Usable(path, 0, false), "a tunnel to another place has steps");

	auto const next = [](LinkedItem const * item) {return(item->Next);};
	LinkedItem last = {nullptr};
	LinkedItem const middle = {&last};
	LinkedItem const first = {&middle};
	Check(!MapRules::Chain_Reaches(first.Next, &first, 3, next), "a chain with an end does not come back");
	last.Next = &first;
	Check(MapRules::Chain_Reaches(first.Next, &first, 3, next), "a ring comes back to its first item");
	last.Next = &middle;
	Check(!MapRules::Chain_Reaches(first.Next, &first, 3, next), "a ring further on does not hold the first item");
}


void Test_Values(void)
{
	Check(MapRules::Sub_Cell(0) == 0 && MapRules::Sub_Cell(4) == 4, "the five places in a cell stay");
	Check(MapRules::Sub_Cell(-1) == 0 && MapRules::Sub_Cell(5) == 0, "another number means the middle");

	Check(MapRules::Divisor(0) == 1, "zero divides as one");
	Check(MapRules::Divisor(-1) == 1, "minus one divides as one");
	Check(MapRules::Divisor(7) == 7 && MapRules::Divisor(-20) == -20, "other divisors stay");

	int full[4] = {1, 2, 3, 4};
	Check(MapRules::End_Path(full, -1) == 3 && full[3] == -1, "a full path is ended at its last place");
	int shorter[4] = {1, -1, 3, 4};
	Check(MapRules::End_Path(shorter, -1) == 1 && shorter[1] == -1, "an ended path keeps its length");
	Check(shorter[2] == -1 && shorter[3] == -1, "nothing follows the end of a path");

	Check(MapRules::Entry_Inside(0, 100, 100), "an entry may fill the data");
	Check(MapRules::Entry_Inside(100, 0, 100), "an empty entry may sit at the end");
	Check(!MapRules::Entry_Inside(1, 100, 100), "an entry may not pass the end");
	Check(!MapRules::Entry_Inside(-1, 1, 100), "an entry may not start before the data");
	Check(!MapRules::Entry_Inside(0, -1, 100), "an entry has no negative size");
}


// Unpacks a stream of blocks and returns what arrived.
std::vector<char> Unpack(std::vector<char> & packed, int wanted, bool & damaged)
{
	BufferStraw source(packed.data(), static_cast<int>(packed.size()));
	LCWStraw straw(LCWStraw::DECOMPRESS, 64);
	straw.Get_From(&source);
	std::vector<char> out(wanted);
	out.resize(straw.Get(out.data(), wanted));
	damaged = straw.Is_Damaged();
	return(out);
}


void Test_Blocks(void)
{
	std::vector<char> plain(200);
	for (int index = 0; index < 200; index++) {
		plain[index] = static_cast<char>((index / 7) % 5);
	}

	BufferStraw source(plain.data(), static_cast<int>(plain.size()));
	LCWStraw pack(LCWStraw::COMPRESS, 64);
	pack.Get_From(&source);
	std::vector<char> packed(1024);
	packed.resize(pack.Get(packed.data(), static_cast<int>(packed.size())));

	bool damaged = false;
	std::vector<char> out = Unpack(packed, 200, damaged);
	Check(out == plain && !damaged, "packed data unpacks to the same bytes");

	std::vector<char> cut(packed.begin(), packed.end() - 3);
	out = Unpack(cut, 200, damaged);
	Check(out.size() == 192 && std::memcmp(out.data(), plain.data(), out.size()) == 0, "a cut stream ends after its last whole block");

	// A block that announces more data than its commands give.
	std::vector<char> small = {2, 0, 8, 0, '\x81', 'a', 3, 0, 1, 0, '\x81', 'b', '\x80'};
	out = Unpack(small, 16, damaged);
	Check(out.empty() && damaged, "a damaged block ends the data");

	std::vector<char> huge = {1, 0, '\xff', '\x7f', 'a'};
	out = Unpack(huge, 16, damaged);
	Check(out.empty() && damaged, "a block larger than the block size is refused");
}

}


int main(void)
{
	Test_Fields();
	Test_Trigger_Counts();
	Test_Paths_And_Links();
	Test_Values();
	Test_Blocks();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
