/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "gpufield.h"
#include "growthlight.h"

#include <cstdio>

static int Failures = 0;


static void Check(bool ok, char const * what)
{
	if (!ok) {
		std::printf("FAILED: %s\n", what);
		Failures++;
	}
}


static void Put_16(std::vector<uint8_t> & to, unsigned value)
{
	to.push_back(uint8_t(value));
	to.push_back(uint8_t(value >> 8));
}


static void Put_32(std::vector<uint8_t> & to, uint32_t value)
{
	Put_16(to, value & 0xFFFFu);
	Put_16(to, value >> 16);
}


struct TestMap
{
	char const * Name;
	int Slot, Part, W, H, Kind;
};


// Stands in for the inflater: a stream is one byte, and every texel of its picture has that byte as its kind.
static int Unpack(char * to, int size, char const * from, int from_size)
{
	if (from_size != 9 || from[8] == char(0xEE)) {
		return -1;
	}
	for (int i = 0; i < size; i += 4) {
		to[i] = char(200);
		to[i + 1] = char(28);
		to[i + 2] = from[8];
		to[i + 3] = char(255);
	}
	return size;
}


static std::vector<uint8_t> File_Of(std::vector<TestMap> const & maps)
{
	std::vector<uint8_t> file = { 'T', 'H', 'D', 'P' };
	Put_16(file, HdTerrain::HDP_VERSION_PACKED);
	Put_16(file, unsigned(HdTerrain::SCALE));
	Put_32(file, uint32_t(maps.size()));
	Put_32(file, 0);
	uint32_t at = uint32_t(HdTerrain::HDP_HEADER_BYTES + maps.size() * HdTerrain::HDP_ENTRY_BYTES);
	for (TestMap const & m : maps) {
		size_t const begin = file.size();
		for (char const * c = m.Name; *c != '\0'; ++c) {
			file.push_back(uint8_t(*c));
		}
		file.resize(begin + 24u, 0);
		Put_16(file, unsigned(m.Slot));
		file.push_back(uint8_t(m.Part));
		file.push_back(3);
		Put_16(file, unsigned(m.W));
		Put_16(file, unsigned(m.H));
		Put_32(file, at);
		Put_32(file, 8);		// The 4x stream holds nothing.
		Put_32(file, 9);
		Put_32(file, 9);
		at += 26;
	}
	for (TestMap const & m : maps) {
		file.resize(file.size() + 16u, 0);
		file.push_back(uint8_t(m.Kind));
		file.resize(file.size() + 8u, 0);
		file.push_back(uint8_t(m.Kind));
	}
	return file;
}


int main(void)
{
	typedef GrowthLight::Look L;

	Check(GrowthLight::Has_Lamps(-1, true) && GrowthLight::Has_Lamps(HalfCliff::FURTHER_SMALL_BRIDGES, false)
		&& GrowthLight::Has_Lamps(HalfCliff::FURTHER_SUSPENSION_BRIDGES, false), "bridge lamps do not pulse or spawn wisps");
	Check(GrowthLight::Has_Lamps(HalfCliff::FURTHER_LIT_ROAD_TUNNELS, false)
		&& GrowthLight::Has_Lamps(HalfCliff::FURTHER_LIT_RAIL_TUNNELS, false), "lit tunnel mouths have steady lamps");
	Check(!GrowthLight::Has_Lamps(-1, false) && !GrowthLight::Has_Lamps(HalfCliff::FURTHER_CREEKS, false),
		"natural glow keeps its pulse and wisps");

	// By day nothing shows, at night all of it, in the dark of a storm by day a part.
	Check(GrowthLight::Share(0.0f, 0.0f) == 0.0f && GrowthLight::Share(L::DUSK, 0.0f) == 0.0f, "nothing shows by day");
	Check(GrowthLight::Share(1.0f, 0.0f) == 1.0f && GrowthLight::Share(1.0f, 1.0f) == 1.0f && GrowthLight::Share(7.0f, 7.0f) == 1.0f, "all of it does at night");
	Check(GrowthLight::Share(0.0f, 1.0f) == L::STORM && GrowthLight::Share(0.0f, 0.5f) < L::STORM, "an ion storm by day shows a part");
	float before = 0.0f;
	bool grows = true;
	for (int i = 0; i <= 100; ++i) {
		float const now = GrowthLight::Share(float(i) / 100.0f, 0.0f);
		grows = grows && now >= before && now - before < 0.03f;
		before = now;
	}
	Check(grows, "dusk brings it slowly");

	// The light.
	Check(GrowthLight::Decode(255, 255) == L::GAIN && GrowthLight::Decode(255, 0) == 0.0f && GrowthLight::Decode(0, 255) == 0.0f, "a full texel gives the full light");
	Check(std::fabs(GrowthLight::Decode(128, 128) - L::GAIN * 0.0635f) < 0.01f, "a middle one far less");
	Check(GrowthLight::Lit(0.1f, 0.0f, 1.0f) == 0.1f && GrowthLight::Lit(0.1f, 3.0f, 0.0f) == 0.1f, "without light or by day a picture stays as it is");
	Check(GrowthLight::Lit(0.1f, 1.0f, 1.0f) > 0.1f && GrowthLight::Lit(0.1f, 100.0f, 1.0f) <= 1.11f, "light adds, and never more than white");
	Check(GrowthLight::Pulse(0.0f) == L::REST && GrowthLight::Pulse(1.0f) == L::REST + L::SWELL && GrowthLight::Pulse(-3.0f) == L::REST, "a breath swells it");

	// A thing's frame has its own map or the first one.
	std::vector<TestMap> const maps = {
		{ "TREE01.PNW", 0, 1, 20, 30, 200 },
		{ "TREE01~B.PNW", 0, 1, 20, 30, 100 },
		{ "TREE01~B.PNW", 1, 1, 20, 30, 90 },
	};
	MotionMap::Pack pack;
	Check(pack.Load(File_Of(maps)) && pack.Count() == 3, "a file is read as that of the motion is");
	int const first = GrowthLight::Find_Thing(pack, "TREE01.PNW", 0, 20, 30);
	Check(first >= 0 && GrowthLight::Find_Thing(pack, "TREE01.PNW", 7, 20, 30) == first, "a frame without a map takes the first");
	Check(GrowthLight::Find_Thing(pack, "TREE01~B.PNW", 1, 20, 30) != GrowthLight::Find_Thing(pack, "TREE01~B.PNW", 0, 20, 30), "one with a map its own");
	Check(GrowthLight::Find_Thing(pack, "TREE02.PNW", 0, 20, 30) < 0 && GrowthLight::Find_Thing(pack, "TREE01.PNW", 0, 21, 30) < 0, "another thing or another size none");
	std::vector<uint8_t> map;
	int w = 0;
	int h = 0;
	Check(pack.Read(first, 4, Unpack, map, w, h) && w == 40 && h == 60 && map.size() == 40u * 60u * 4u, "sharp it has two texels a pixel");
	Check(pack.Read(first, 2, Unpack, map, w, h) && w == 20 && h == 30, "else one");
	Check(!pack.Read(-1, 4, Unpack, map, w, h) && !pack.Read(99, 4, Unpack, map, w, h), "no map, nothing read");

	// The lit part of a map.
	std::vector<uint8_t> dark(size_t(16 * 8) * 4u, 0);
	Check(GrowthLight::Lit_Box(dark.data(), 16, 8).W == 0, "a dark map has no part to draw");
	auto const light = [&dark](int x, int y) {
		uint8_t * const t = dark.data() + size_t(y * 16 + x) * 4u;
		t[1] = 90;
		t[3] = 200;
	};
	light(5, 3);
	light(7, 4);
	GrowthLight::Box box = GrowthLight::Lit_Box(dark.data(), 16, 8);
	Check(box.X == 4 && box.Y == 2 && box.W == 5 && box.H == 4, "the part has a dark rim");
	light(0, 0);
	light(15, 7);
	box = GrowthLight::Lit_Box(dark.data(), 16, 8);
	Check(box.X == 0 && box.Y == 0 && box.W == 16 && box.H == 8, "and stays inside the map");

	Check(GrowthLight::Ends([](int, int) { return true; }) == 0, "inside a block the light ends nowhere");
	Check(GrowthLight::Ends([](int, int) { return false; }) == 15, "alone it ends at all edges, and the corners are not told");
	Check(GrowthLight::Ends([](int dx, int dy) { return !(dx == 1 && dy == -1); }) == GrowthLight::CORNER_NE, "a cell missing across a corner is");
	bool fits = true;
	for (int cells = 0; cells < 256; ++cells) {
		int const ends = GrowthLight::Ends([cells](int dx, int dy) { int const i = (dy + 1) * 3 + dx + 1; return ((cells >> (i > 4 ? i - 1 : i)) & 1) != 0; });
		fits = fits && ends >= 0 && 1 + ends < GpuField::LIGHTS;
	}
	Check(fits, "an instance's word has room for them");

	float day[GrowthLight::PARAM_ROWS * 4];
	float late[GrowthLight::PARAM_ROWS * 4];
	GrowthLight::Fill_Params(0.0f, 1.0f, 86400.0, day);
	GrowthLight::Fill_Params(1.0f, 0.0f, 86400.25, late);
	Check(day[0] == 0.0f && day[7] == 0.0f && late[0] == 1.0f && late[7] == 0.0f, "the surf is dark by day and with its option off");
	Check(day[11] >= 0.0f && day[11] < 4096.0f && std::fabs(late[11] - day[11] - 0.5f) < 0.01f, "after a day the clock is still exact");

	// The light of lamps: steady, and in one number of a roof's record.
	Check(std::fabs(GrowthLight::Pulse(GrowthLight::Look::STEADY) - 1.0f) < 0.001f, "what burns steadily stands at its middle");
	bool word = true;
	for (float held : { 1.0f, 2.0f }) {
		for (float share : { 0.0f, 0.4f, 1.0f, 1.23f }) {
			float const both = GrowthLight::Roof_Word(held, share);
			word = word && std::floor(both / 4.0f) == held && std::fabs(both - 4.0f * held - share) < 0.0001f;
		}
	}
	Check(word, "a roof's number gives both back");

	// The lights over a bog.
	bool near_by = true;
	bool smooth = true;
	float most = 0.0f;
	for (uint32_t key = 1; key < 40; ++key) {
		GrowthLight::Wisp last = GrowthLight::Wisp_At(key, 86400.0);
		for (int i = 1; i < 1200; ++i) {
			GrowthLight::Wisp const w = GrowthLight::Wisp_At(key, 86400.0 + double(i) / 30.0);
			near_by = near_by && std::fabs(w.X) < 160.0f && std::fabs(w.Y) < 160.0f && w.Z > 20.0f && w.Z < 150.0f && w.Bright >= 0.0f && w.Bright <= 1.0f;
			smooth = smooth && std::fabs(w.Bright - last.Bright) < 0.05f && (w.Bright < 0.01f || last.Bright < 0.01f || std::fabs(w.X - last.X) + std::fabs(w.Y - last.Y) < 6.0f);
			most = std::max(most, w.Bright);
			last = w;
		}
	}
	Check(near_by && most > 0.8f, "a light stays about its cell");
	Check(smooth, "and moves on only while it is out");

	if (Failures == 0) {
		std::printf("growthlight: all checks passed\n");
	}
	return Failures == 0 ? 0 : 1;
}
