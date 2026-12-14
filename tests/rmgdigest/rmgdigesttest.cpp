/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Verifies the generated map digest: the setting pairs the old shift-and-add sum confused now differ,
// settings that do not change the map do not change the digest, and old cache names are told apart.

#include "rmgdigest.h"

#include <cstdint>
#include <cstdio>
#include <cstring>


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


// The digest the game used before: c = rotl(c, 1) + word over the packed fields, the 128-byte
// description zeroed, and the three bools before UseTransitions as one last short word.
uint32_t Old_Sum(RMGDigest::Settings const & s)
{
	int const head[] = {s.Biome, s.Hills, s.Time, s.WaterAmount, s.NumPlayers, s.Tiberium, s.TiberiumLayout,
		s.Vegetation, s.Cities, s.Width, s.Height, s.Accessibility, s.Cliffs, s.Seed};
	int const tail[] = {s.TiberiumWildlife, s.VeinholeMonsters, s.TechStructures, s.Symmetry};
	uint32_t sum = 0;
	auto step = [&sum](uint32_t word) {
		uint32_t const hibit = sum >> 31;
		sum = (sum << 1) + word + hibit;
	};
	for (int value : head) step((uint32_t)value);
	for (int word = 0; word < 32; word++) step(0);
	for (int value : tail) step((uint32_t)value);
	step(((uint32_t)s.UseTechStructures << 16) | ((uint32_t)s.UseIonStorms << 8) | (uint32_t)s.UseBlueTiberium);
	return(sum);
}


// The settings of the map behind the crash report of 2026-12-12: Medium x Large, seed 2376, 4-way.
RMGDigest::Settings Base(void)
{
	RMGDigest::Settings s;
	s.Biome = 0;
	s.Hills = 68;
	s.Time = 2;
	s.WaterAmount = 30;
	s.NumPlayers = 4;
	s.Tiberium = 50;
	s.TiberiumLayout = 50;
	s.Vegetation = 40;
	s.Cities = 20;
	s.Width = 1;
	s.Height = 2;
	s.Accessibility = 50;
	s.Cliffs = 39;
	s.Seed = 2376;
	s.TechStructures = 4;
	s.Symmetry = 2;
	s.UseTechStructures = true;
	return(s);
}


void Pair(RMGDigest::Settings const & a, RMGDigest::Settings const & b, char const * what)
{
	char line[128];
	std::snprintf(line, sizeof(line), "old sum confused: %s", what);
	Check(Old_Sum(a) == Old_Sum(b), line);
	std::snprintf(line, sizeof(line), "new digest tells apart: %s", what);
	Check(RMGDigest::Hash(a) != RMGDigest::Hash(b), line);
}

}


int main()
{
	RMGDigest::Settings const base = Base();

	{
		RMGDigest::Settings a = base;
		RMGDigest::Settings b = base;
		b.Width = 2;
		b.Height = 0;
		Pair(a, b, "Medium x Large and Large x Small");
	}
	{
		RMGDigest::Settings b = base;
		b.Hills = 69;
		b.Time = 0;
		Pair(base, b, "Hills 68 at dusk and Hills 69 in the morning");
	}
	{
		RMGDigest::Settings b = base;
		b.Cliffs = 40;
		b.Seed = 2374;
		Pair(base, b, "Cliffs 39 seed 2376 and Cliffs 40 seed 2374");
	}
	{
		RMGDigest::Settings b = base;
		b.TechStructures = 5;
		b.Symmetry = 0;
		Pair(base, b, "TechStructures+1 with Symmetry-2");
	}
	{
		RMGDigest::Settings a = base;
		RMGDigest::Settings b = base;
		a.Seed = 2377;
		b.TechStructures = 12;
		Pair(a, b, "Seed+1 and TechStructures+8");
	}

	{
		RMGDigest::Settings a = base;
		RMGDigest::Settings b = base;
		a.UseTechStructures = false;
		b.UseTechStructures = false;
		b.TechStructures = 7;
		Check(RMGDigest::Hash(a) == RMGDigest::Hash(b), "tech structure count does not count when they are off");
		Check(RMGDigest::Hash(a) != RMGDigest::Hash(base), "turning tech structures off changes the digest");
	}
	{
		RMGDigest::Settings b = base;
		b.UseTransitions = true;
		Check(RMGDigest::Hash(b) != RMGDigest::Hash(base), "day and night changes the digest");
		RMGDigest::Settings c = base;
		c.IonApplied = true;
		Check(RMGDigest::Hash(c) != RMGDigest::Hash(base), "ion storms applied changes the digest");
		RMGDigest::Settings d = base;
		d.CacheVersion = 3;
		RMGDigest::Settings e = base;
		e.CacheVersion = 4;
		Check(RMGDigest::Hash(d) != RMGDigest::Hash(base) && RMGDigest::Hash(d) != RMGDigest::Hash(e),
			"preview cache version changes the cache name");
		Check(RMGDigest::Hash(base) == RMGDigest::Hash(Base()), "same settings give the same digest");
	}

	// One step of every field from the base gives a digest of its own.
	{
		int distinct = 0;
		int const steps = 16;
		uint64_t seen[steps + 1] = {RMGDigest::Hash(base)};
		int count = 1;
		for (int field = 0; field < steps; field++) {
			RMGDigest::Settings s = base;
			int * fields[] = {&s.Biome, &s.Hills, &s.Time, &s.WaterAmount, &s.NumPlayers, &s.Tiberium,
				&s.TiberiumLayout, &s.Vegetation, &s.Cities, &s.Width, &s.Height, &s.Accessibility, &s.Cliffs,
				&s.Seed, &s.TiberiumWildlife, &s.VeinholeMonsters};
			*fields[field] += 1;
			uint64_t const hash = RMGDigest::Hash(s);
			bool fresh = true;
			for (int index = 0; index < count; index++) {
				if (seen[index] == hash) fresh = false;
			}
			if (fresh) distinct++;
			seen[count++] = hash;
		}
		Check(distinct == steps, "a one-step change of any field changes the digest");
	}

	char text[24];
	RMGDigest::Format(0x00C579B8ull, text, sizeof(text));
	Check(std::strcmp(text, "0000000000C579B8") == 0, "digest is sixteen hex digits");

	Check(RMGDigest::Is_Current_Cache_Name("0123456789ABCDEF-r5.mmp", 5), "current cache name");
	Check(RMGDigest::Is_Current_Cache_Name("0123456789abcdef-R5C.MMP", 5), "current cache name, classic dressing");
	Check(!RMGDigest::Is_Current_Cache_Name("0123456789ABCDEF-r4.mmp", 5), "older revision is stale");
	Check(!RMGDigest::Is_Current_Cache_Name("00BA7C4F-r5.mmp", 5), "old 8-digit name is stale");
	Check(!RMGDigest::Is_Current_Cache_Name("0123456789ABCDEF-r55.mmp", 5), "revision 55 is not 5");

	std::printf("%s\n", Failures == 0 ? "ALL PASSED" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
