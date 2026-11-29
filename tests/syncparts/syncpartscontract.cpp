/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Exercises the checksum parts and the sliced Tiberium digest of the per-frame sync check.

#include "syncparts.h"

#include <cstdio>
#include <cstring>
#include <functional>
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


SyncParts::Digests Make(unsigned int units, unsigned int credits, unsigned int power, unsigned int ore)
{
	SyncParts::Digests digests;
	digests.Value[SyncParts::UNITS] = units;
	digests.Value[SyncParts::CREDITS] = credits;
	digests.Value[SyncParts::POWER] = power;
	digests.Value[SyncParts::ORE] = ore;
	return(digests);
}


constexpr int CELLS = 4096;

// A map of Tiberium cells; zero is bare ground.
struct Field
{
	std::vector<unsigned int> Cells = std::vector<unsigned int>(CELLS, 0u);
	long long Reads = 0;

	unsigned int operator()(int index)
	{
		Reads++;
		return(Cells[static_cast<std::size_t>(index)]);
	}
};

}	// namespace


int main(void)
{
	SyncParts::Digests const base = Make(1, 2, 3, 4);
	for (int part = 0; part < SyncParts::COUNT; part++) {
		SyncParts::Digests changed = base;
		changed.Value[part] += 1;
		Check(changed.Combined() != base.Combined(), "a change to any one part changes the combined checksum");
		Check(SyncParts::Differing(changed, base) == (1u << part), "the exact difference names only the part that changed");
	}
	Check(base.Combined() == Make(1, 2, 3, 4).Combined(), "the combined checksum is a pure function of the parts");
	Check(Make(1, 2, 3, 4).Combined() != Make(1, 3, 2, 4).Combined(), "swapping two parts' digests changes the checksum");

	// A part that is equal is never named; one that differs is named in most cases and never wrongly.
	unsigned int seed = 12345u;
	int missed = 0;
	int tried = 0;
	bool wrong_name = false;
	for (int trial = 0; trial < 4000; trial++) {
		seed = seed * 1664525u + 1013904223u;
		SyncParts::Digests a = Make(seed, seed * 3u, seed * 7u, seed * 11u);
		SyncParts::Digests b = a;
		int const part = static_cast<int>((seed >> 24) % SyncParts::COUNT);
		b.Value[part] ^= (seed >> 3) | 1u;
		unsigned int const named = SyncParts::Differing(a.Hint(), b.Hint());
		if ((named & ~(1u << part)) != 0) {
			wrong_name = true;
		}
		tried++;
		if (named == 0) {
			missed++;
		}
	}
	Check(!wrong_name, "the hint never names a part that is equal");
	Check(missed < tried / 3, "the hint names the differing part in most cases (three in four)");
	Check(SyncParts::Differing(base.Hint(), base.Hint()) == 0, "equal digests give no difference");

	char text[64];
	SyncParts::Describe((1u << SyncParts::CREDITS) | (1u << SyncParts::ORE), text, sizeof(text));
	Check(std::strcmp(text, "credits, ore") == 0, "parts are named in order, comma separated");
	SyncParts::Describe(0, text, sizeof(text));
	Check(text[0] == '\0', "no part gives empty text");
	char tiny[8];
	SyncParts::Describe(0xFu, tiny, sizeof(tiny));
	Check(std::strlen(tiny) < sizeof(tiny), "a short buffer is never overrun");

	Check(SyncParts::OreDigest::Pack(0, 0) != 0, "a Tiberium cell never packs to zero (bare ground)");
	Check(SyncParts::OreDigest::Pack(1, 2) != SyncParts::OreDigest::Pack(2, 1), "type and stage are told apart");

	// The sliced digest.
	Field field;
	for (int index = 0; index < CELLS; index += 7) {
		field.Cells[static_cast<std::size_t>(index)] = SyncParts::OreDigest::Pack(index % 3, index % 12);
	}

	SyncParts::OreDigest first;
	SyncParts::OreDigest second;
	first.Step(100, CELLS, std::ref(field));
	second.Step(100, CELLS, std::ref(field));
	Check(first.Value() == second.Value(), "two machines with the same map get the same digest");
	Check(field.Reads == 2 * CELLS, "the first step reads every cell once");

	field.Reads = 0;
	first.Step(101, CELLS, std::ref(field));
	Check(field.Reads == CELLS / SyncParts::OreDigest::SLICES, "a later step reads one slice of the map");
	first.Step(101, CELLS, std::ref(field));
	Check(field.Reads == CELLS / SyncParts::OreDigest::SLICES, "a frame stepped twice is computed once");

	// A machine that came to the frame by another way agrees once every slice has come round.
	SyncParts::OreDigest late;
	late.Step(5, CELLS, std::ref(field));
	for (int frame = 6; frame <= 101; frame++) {
		late.Step(frame, CELLS, std::ref(field));
	}
	second.Step(101, CELLS, std::ref(field));
	Check(late.Value() == first.Value() && second.Value() == first.Value(), "the digest at a frame does not depend on how it was reached");

	// A change shows within one round of slices, in whichever slice it lies.
	bool every_cell_seen = true;
	for (int cell : { 0, 1, 63, 64, 1000, 2047, 4095 }) {
		SyncParts::OreDigest a;
		SyncParts::OreDigest b;
		Field mine = field;
		Field theirs = field;
		a.Step(200, CELLS, std::ref(mine));
		b.Step(200, CELLS, std::ref(theirs));
		unsigned int & target = theirs.Cells[static_cast<std::size_t>(cell)];
		target = target == 0 ? SyncParts::OreDigest::Pack(0, 5) : target + 1;
		int seen_after = -1;
		for (int frame = 201; frame < 201 + SyncParts::OreDigest::SLICES; frame++) {
			a.Step(frame, CELLS, std::ref(mine));
			b.Step(frame, CELLS, std::ref(theirs));
			if (a.Value() != b.Value()) {
				seen_after = frame - 200;
				break;
			}
		}
		if (seen_after < 1) {
			every_cell_seen = false;
		}
	}
	Check(every_cell_seen, "a changed cell anywhere on the map shows within one round of 64 frames");

	// A growth stage counts, and so does the same Tiberium in a neighbouring cell.
	Field other = field;
	SyncParts::OreDigest base_digest;
	SyncParts::OreDigest stage_digest;
	SyncParts::OreDigest moved_digest;
	other.Cells[7] = SyncParts::OreDigest::Pack(7 % 3, (7 % 12) + 1);
	base_digest.Step(0, CELLS, std::ref(field));
	stage_digest.Step(0, CELLS, std::ref(other));
	Check(base_digest.Value() != stage_digest.Value(), "a different growth stage gives a different digest");
	Field moved = field;
	std::swap(moved.Cells[7], moved.Cells[8]);
	moved_digest.Step(0, CELLS, std::ref(moved));
	Check(base_digest.Value() != moved_digest.Value(), "the same Tiberium in another cell gives a different digest");

	// Reset forgets it all: the next step is a full pass.
	field.Reads = 0;
	first.Reset();
	first.Step(300, CELLS, std::ref(field));
	Check(field.Reads == CELLS, "after a reset the next step reads the whole map");

	// A map with no Tiberium still gives a stable digest.
	Field bare;
	SyncParts::OreDigest empty_a;
	SyncParts::OreDigest empty_b;
	empty_a.Step(9, CELLS, std::ref(bare));
	empty_b.Step(9, CELLS, std::ref(bare));
	Check(empty_a.Value() == empty_b.Value() && empty_a.Value() != base_digest.Value(), "a bare map has its own stable digest");

	// Frame numbers below zero do not index out of range.
	SyncParts::OreDigest negative;
	negative.Step(0, CELLS, std::ref(bare));
	negative.Step(-3, CELLS, std::ref(bare));
	Check(true, "a negative frame number steps without error");

	if (Failures != 0) {
		std::printf("%d check(s) FAILED\n", Failures);
		return(1);
	}
	std::printf("all checks passed\n");
	return(0);
}
