/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The computer houses' memory block: its round trip, records added later, and the digest's entry hash.

#include "aiblock.h"

#include <cstdio>
#include <map>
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


constexpr uint32_t GRND = AIBlock::Tag('G', 'R', 'N', 'D');
constexpr uint32_t UNIT = AIBlock::Tag('U', 'N', 'I', 'T');
constexpr uint32_t BLDG = AIBlock::Tag('B', 'L', 'D', 'G');
constexpr uint32_t LATE = AIBlock::Tag('L', 'A', 'T', 'E');


// One house's memory as the engine's records hold it.
struct Memory
{
	std::vector<std::pair<int, int>> Ground;	// sector, full frame
	std::vector<std::pair<int, int>> Units;		// object ID, full frame
	std::vector<int> Buildings;					// object IDs
	std::vector<std::pair<int, int>> Late;		// a record added by a later lane

	bool operator==(Memory const & other) const = default;
};


// Writes houses in the layout AIMemory::Save uses; with_late adds the later record.
std::vector<unsigned char> Write_Block(std::map<int, Memory> const & houses, bool with_late)
{
	AIBlock::Writer out;
	out.Put(AIBlock::MAGIC);
	out.Put(AIBlock::VERSION);
	out.Put((uint32_t)houses.size());
	for (auto const & [slot, memory] : houses) {
		out.Put_Int(slot);
		out.Put(with_late ? 4u : 3u);
		size_t at = out.Begin_Record(BLDG);
		AIBlock::Put_Keys(out, memory.Buildings);
		out.End_Record(at);
		at = out.Begin_Record(GRND);
		AIBlock::Put_Pairs(out, memory.Ground);
		out.End_Record(at);
		if (with_late) {
			at = out.Begin_Record(LATE);
			AIBlock::Put_Pairs(out, memory.Late);
			out.End_Record(at);
		}
		at = out.Begin_Record(UNIT);
		AIBlock::Put_Pairs(out, memory.Units);
		out.End_Record(at);
	}
	return(out.Bytes);
}


// Reads in the way AIMemory::Load does; knows_late says whether this reader registered the later record.
bool Read_Block(std::vector<unsigned char> const & bytes, bool knows_late, std::map<int, Memory> & houses, int & skipped)
{
	houses.clear();
	skipped = 0;
	AIBlock::Reader in(bytes.data(), bytes.size());
	uint32_t magic = 0;
	uint32_t version = 0;
	uint32_t count = 0;
	if (!in.Get(magic) || !in.Get(version) || !in.Get(count) || magic != AIBlock::MAGIC || version != AIBlock::VERSION) {
		return(false);
	}
	for (uint32_t index = 0; index < count; index++) {
		int slot = -1;
		uint32_t records = 0;
		if (!in.Get_Int(slot) || !in.Get(records)) {
			return(false);
		}
		Memory & memory = houses[slot];
		bool const ok = AIBlock::For_Each_Record(in, records, [&](uint32_t tag, AIBlock::Reader & body) {
			if (tag == GRND) {
				AIBlock::Get_Pairs(body, memory.Ground);
			} else if (tag == UNIT) {
				AIBlock::Get_Pairs(body, memory.Units);
			} else if (tag == BLDG) {
				AIBlock::Get_Keys(body, memory.Buildings);
			} else if (tag == LATE && knows_late) {
				AIBlock::Get_Pairs(body, memory.Late);
			} else {
				skipped++;
			}
		});
		if (!ok) {
			return(false);
		}
	}
	return(in.At_End());
}


uint32_t Digest_Of(std::vector<std::pair<int, int>> const & entries)
{
	uint32_t sum = 0;
	for (auto const & [key, value] : entries) {
		sum ^= AIBlock::Entry_Hash(1, key, value);
	}
	return(sum);
}

}


int main(void)
{
	std::map<int, Memory> houses;
	houses[2].Ground = { {0, 14}, {77, 6000}, {7395, 123456} };
	houses[2].Units = { {1000012, 5999}, {1000340, 5555} };
	houses[2].Buildings = { 1000003, 1000004 };
	houses[2].Late = { {1, 2} };
	houses[5].Ground = { {12, 30} };
	houses[5].Units = {};
	houses[5].Buildings = { 1000020 };
	houses[7] = Memory();

	std::map<int, Memory> back;
	int skipped = 0;
	std::vector<unsigned char> bytes = Write_Block(houses, true);
	Check(Read_Block(bytes, true, back, skipped) && back == houses && skipped == 0, "a block reads back exactly what was written");

	std::map<int, Memory> expected = houses;
	for (auto & entry : expected) {
		entry.second.Late.clear();
	}
	Check(Read_Block(bytes, false, back, skipped) && back == expected && skipped == 3,
		"a reader that does not know a later record skips it and reads the rest");

	bytes = Write_Block(houses, false);
	Check(Read_Block(bytes, true, back, skipped) && back == expected,
		"a block without a known record loads that record empty");

	bytes = Write_Block(houses, true);
	bool cut_all = true;
	for (size_t size = 0; size < bytes.size(); size++) {
		std::vector<unsigned char> cut(bytes.begin(), bytes.begin() + (long long)size);
		if (Read_Block(cut, true, back, skipped)) {
			cut_all = false;
		}
	}
	Check(cut_all, "a block cut short anywhere is refused");

	bytes[0] ^= 0xFF;
	Check(!Read_Block(bytes, true, back, skipped), "a block with the wrong magic is refused");

	// A mark kept as 16 bits goes out as a full frame and back to the same 16 bits, across the wrap too.
	bool marks_ok = true;
	int const nows[] = { 450, 65535, 65536, 65537, 70000, 131072, 200000 };
	for (int now : nows) {
		unsigned short const stamp = (unsigned short)(now & 0xFFFF) == 0 ? (unsigned short)1 : (unsigned short)(now & 0xFFFF);
		for (int age = 0; age <= 450; age += 3) {
			unsigned short mark = (unsigned short)((now - age) & 0xFFFF);
			if (mark == 0) {
				mark = 1;
			}
			int const frame = AIBlock::Mark_To_Frame(now, stamp, mark);
			if (AIBlock::Frame_To_Mark(now, stamp, frame) != mark || frame > now || now - frame > 451) {
				marks_ok = false;
			}
		}
	}
	Check(marks_ok, "a sighting mark survives the trip through a full frame");

	// The running digest (old entry out, new entry in) equals the digest rebuilt from the state.
	std::vector<std::pair<int, int>> state = { {3, 10}, {4, 11}, {9, 12} };
	uint32_t running = Digest_Of(state);
	running ^= AIBlock::Entry_Hash(1, 4, 11) ^ AIBlock::Entry_Hash(1, 4, 99);
	state[1].second = 99;
	running ^= AIBlock::Entry_Hash(1, 9, 12);
	state.erase(state.begin() + 2);
	Check(running == Digest_Of(state), "the running digest equals the digest rebuilt from the memory");
	std::vector<std::pair<int, int>> reordered = { state[1], state[0] };
	Check(Digest_Of(reordered) == Digest_Of(state), "the digest does not depend on the order of the entries");
	Check(Digest_Of({ {3, 10} }) != Digest_Of({ {3, 11} }) && Digest_Of({ {3, 10} }) != Digest_Of({ {4, 10} }),
		"a different frame or a different key changes the digest");
	Check(AIBlock::Entry_Hash(1, 5, 7) != AIBlock::Entry_Hash(2, 5, 7), "the kind of entry changes its hash");
	Check(AIBlock::Mix(AIBlock::Mix(0, 1), 2) != AIBlock::Mix(AIBlock::Mix(0, 2), 1), "the house mix depends on order");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
