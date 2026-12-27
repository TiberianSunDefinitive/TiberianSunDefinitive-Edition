/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Several true-colour looks of one SHP: which files count, and which look an object wears.

#include "tc32/tc_look.hpp"
#include "tc32/tc_registry.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


std::map<std::string, std::vector<std::uint8_t>> Files;
std::vector<std::string> Asked;
std::vector<std::string> Lines;


bool Read(char const * name, std::vector<std::uint8_t> & out)
{
	Asked.push_back(name);
	auto const found = Files.find(name);
	if (found == Files.end()) {
		return(false);
	}
	out = found->second;
	return(true);
}


void Log(char const * line)
{
	Lines.push_back(line);
}


std::vector<std::uint8_t> Picture(int width, int height, int frames, std::uint32_t crc)
{
	tc32::Tc32File file;
	file.canvas_w = std::uint16_t(width);
	file.canvas_h = std::uint16_t(height);
	file.src_shp_crc32 = crc;
	file.frames.resize(std::size_t(frames));
	return(file.Serialize());
}


// The head of a loaded SHP: flags, width, height, frames.
struct Shape
{
	short Head[4];
};


tc32::TcRegistry & Fresh(void)
{
	Files.clear();
	Asked.clear();
	Lines.clear();
	tc32::TcRegistry & registry = tc32::TcRegistry::Instance();
	registry.ResetForTests();
	registry.SetReader(Read);
	registry.SetLog(Log);
	return(registry);
}


std::string Name_For(tc32::TcRegistry & registry, Shape const & shape, std::uint32_t object)
{
	auto const before = registry.SetWearer(object);
	tc32::TcSprite const * const sprite = registry.Find(&shape);
	registry.SetWearer(before);
	return(sprite != nullptr ? sprite->name : std::string());
}


void Test_Spread(void)
{
	std::uint32_t const starts[] = { 0u, 1000001u, 1234567u, 0xfffff000u };
	bool even = true;
	bool in_range = true;
	bool short_runs = true;
	bool mixed_order = true;
	for (std::uint32_t const start : starts) {
		// Objects of a kind are seldom numbered without gaps: steps of other lengths have to spread as well.
		for (std::uint32_t step = 1; step <= 7; step++) {
			int counts[3] = {};
			int longest = 0;
			int run = 0;
			int last = -1;
			int cycles = 0;
			for (std::uint32_t number = 0; number < 3000; number++) {
				int const look = tc32::LookOf(start + number * step, 3);
				if (look < 0 || look > 2) {
					in_range = false;
					continue;
				}
				counts[look]++;
				cycles += last >= 0 && look == (last + 1) % 3;
				run = look == last ? run + 1 : 1;
				longest = std::max(longest, run);
				last = look;
			}
			for (int const count : counts) {
				even = even && count >= 750 && count <= 1260;
			}
			short_runs = short_runs && longest <= (step == 1 ? 2 : 14);
			mixed_order = mixed_order && cycles < 2000;
		}
	}
	Check(in_range, "every number gets one of the looks");
	Check(even, "each of three looks is worn by 25 to 42 per cent of 3000 objects");
	Check(short_runs, "no long runs of one look, at most 2 among objects numbered in a row");
	Check(mixed_order, "the looks do not simply take turns");
}


void Test_Pick(void)
{
	bool zero = true;
	bool same = true;
	for (std::uint32_t number = 0; number < 3000; number++) {
		zero = zero && tc32::LookOf(number, 1) == 0 && tc32::LookOf(number, 0) == 0;
		same = same && tc32::LookOf(number, 3) == tc32::LookOf(number, 3);
	}
	Check(zero, "one look is always look 0");
	Check(same, "an object keeps its look");
	bool all = true;
	for (int count = 2; count <= tc32::kMaxLooks; count++) {
		for (std::uint32_t group = 0; group < 50; group++) {
			unsigned seen = 0;
			for (int slot = 0; slot < count; slot++) {
				seen |= 1u << tc32::LookOf(group * std::uint32_t(count) + std::uint32_t(slot), count);
			}
			all = all && seen == (1u << count) - 1u;
		}
	}
	Check(all, "every run of as many numbers as there are looks holds each look once");
}


void Test_Files(void)
{
	Shape const shape = { { 0, 40, 30, 8 } };

	tc32::TcRegistry & registry = Fresh();
	registry.OnShpRetrieved("BEAST.SHP", &shape);
	Check(registry.Find(&shape) == nullptr && registry.Looks(&shape) == 0 && Asked.size() == 1, "without a picture no look is searched for");

	Fresh();
	Files["BEAST_2.TC32"] = Picture(40, 30, 8, 77);
	registry.OnShpRetrieved("BEAST.SHP", &shape);
	Check(registry.Find(&shape) == nullptr, "a second look without the first picture is not used");

	Fresh();
	Files["BEAST.TC32"] = Picture(40, 30, 9, 77);
	Files["BEAST_2.TC32"] = Picture(40, 30, 8, 77);
	registry.OnShpRetrieved("BEAST.SHP", &shape);
	Check(registry.Find(&shape) == nullptr && registry.Looks(&shape) == 0 && Lines.size() == 1 && Lines[0].find("BEAST.TC32") == 0,
		"a first picture that does not fit has its line in the log, and no further look is used");

	Fresh();
	Files["BEAST.TC32"] = Picture(40, 30, 8, 77);
	registry.OnShpRetrieved("BEAST.SHP", &shape);
	bool plain = registry.Looks(&shape) == 1 && Lines.empty();
	for (std::uint32_t number = 0; number < 100; number++) {
		plain = plain && Name_For(registry, shape, number) == "BEAST.TC32";
	}
	Check(plain, "a single picture is worn by all, and nothing is logged");

	Fresh();
	Files["BEAST.TC32"] = Files["BEAST_2.TC32"] = Files["BEAST_3.TC32"] = Files["BEAST_5.TC32"] = Picture(40, 30, 8, 77);
	registry.OnShpRetrieved("BEAST.SHP", &shape);
	std::map<std::string, int> worn;
	for (std::uint32_t number = 0; number < 300; number++) {
		worn[Name_For(registry, shape, number)]++;
	}
	Check(registry.Looks(&shape) == 3 && worn.size() == 3 && worn.count("BEAST_5.TC32") == 0, "looks are counted up to the first gap");
	Check(worn["BEAST.TC32"] == 100 && worn["BEAST_2.TC32"] == 100 && worn["BEAST_3.TC32"] == 100, "all three looks are worn");
	Check(registry.Find(&shape) != nullptr && registry.Find(&shape)->name == "BEAST.TC32", "outside of an object it is look 0");

	auto const outer = registry.SetWearer(1u);
	std::string const own = registry.Find(&shape)->name;
	auto const before = registry.SetWearer(2u);
	registry.SetWearer(before);
	Check(!outer.has_value() && registry.Find(&shape)->name == own, "an object drawn within another hands the look back");
	registry.SetWearer(outer);

	Fresh();
	Files["BEAST.TC32"] = Files["BEAST_4.TC32"] = Picture(40, 30, 8, 77);
	Files["BEAST_2.TC32"] = Picture(40, 30, 9, 77);
	Files["BEAST_3.TC32"] = Picture(40, 30, 8, 78);
	Files["BEAST_5.TC32"] = { 1, 2, 3 };
	registry.OnShpRetrieved("BEAST.SHP", &shape);
	bool fits = registry.Looks(&shape) == 2;
	for (std::uint32_t number = 0; number < 100; number++) {
		std::string const name = Name_For(registry, shape, number);
		fits = fits && (name == "BEAST.TC32" || name == "BEAST_4.TC32");
	}
	Check(fits, "a look with other frames, of another SHP or unreadable is left out, the others stay");
	int left_out = 0;
	for (std::string const & line : Lines) {
		left_out += line.find("not used as a look of BEAST.SHP") != std::string::npos;
	}
	Check(left_out == 3, "each look left out has its line in the log");

	Fresh();
	Files["BEAST.TC32"] = Picture(40, 30, 8, 77);
	for (int look = 2; look <= 12; look++) {
		Files["BEAST_" + std::to_string(look) + ".TC32"] = Files["BEAST.TC32"];
	}
	registry.OnShpRetrieved("BEAST.SHP", &shape);
	Check(registry.Looks(&shape) == 9, "there are at most nine looks");
}



void Test_Look_Files(void)
{
	Shape const shape = { { 0, 40, 30, 8 } };
	tc32::TcRegistry & registry = Fresh();
	Files["BEAST.TC32"] = Files["BEAST_3.TC32"] = Picture(40, 30, 8, 77);
	Files["BEAST_2.TC32"] = Picture(40, 30, 9, 77);
	registry.OnShpRetrieved("BEAST.SHP", &shape);
	bool good = true;
	for (std::uint32_t number = 0; number < 300; number++) {
		good = good && Name_For(registry, shape, number) == tc32::LookFile("BEAST", registry.LookFileOf(&shape, number));
	}
	Check(good, "the number of the file an object's look comes from is told, also past a file left out");

	registry.KeepFirstLook(&shape);
	bool first = registry.Looks(&shape) == 1;
	for (std::uint32_t number = 0; number < 300; number++) {
		first = first && registry.LookFileOf(&shape, number) == 0 && Name_For(registry, shape, number) == "BEAST.TC32";
	}
	Check(first, "an SHP held to its first look gives everyone that one");

	Shape const other = {};
	registry.KeepFirstLook(&other);
	Check(registry.LookFileOf(&other, 5) == 0 && registry.Looks(&other) == 0, "an SHP without a picture stays without");
}


void Test_Late_Reading(void)
{
	Shape const shape = { { 0, 40, 30, 8 } };
	tc32::TcRegistry & registry = Fresh();
	Files["BEAST.TC32"] = Files["BEAST_2.TC32"] = Files["BEAST_3.TC32"] = Picture(40, 30, 8, 77);
	registry.OnShpRetrieved("BEAST.SHP", &shape, {.read_now = false});
	Check(Asked.empty(), "with the HD artwork off no look is read");
	Check(registry.Looks(&shape) == 3 && Asked.size() == 4, "all looks are read when the SHP is first asked about");

	std::string const own = Name_For(registry, shape, 2);
	Check(registry.Release() && registry.Looks(&shape) == 3 && Name_For(registry, shape, 2) == own, "read again after a release, an object wears the look it had");

	registry.KeepFirstLook(&shape);
	registry.Release();
	bool first = registry.Looks(&shape) == 1;
	for (std::uint32_t number = 0; number < 100; number++) {
		first = first && Name_For(registry, shape, number) == "BEAST.TC32";
	}
	Check(first, "an SHP held to its first look stays so after a release");

	registry.OnShpRetrieved("BEAST.SHP", &shape, {.read_now = false});
	Check(registry.Looks(&shape) == 1, "and when it is retrieved again");

	registry.Refuse("BEAST.SHP");
	Check(registry.Looks(&shape) == 0 && Name_For(registry, shape, 1).empty(), "a refused SHP has no look");
}

}


int main(void)
{
	Test_Pick();
	Test_Spread();
	Test_Files();
	Test_Look_Files();
	Test_Late_Reading();
	std::printf("%s\n", Failures == 0 ? "All tests passed." : "TESTS FAILED.");
	return(Failures == 0 ? 0 : 1);
}
