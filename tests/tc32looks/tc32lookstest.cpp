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
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <string>
#include <thread>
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


tc32::Tc32Frame Make_Body_Frame(std::uint16_t w, std::uint16_t h, std::uint8_t seed, std::uint8_t comp,
	bool accent, bool emissive, bool legacy)
{
	tc32::Tc32Frame f;
	f.x = 1;
	f.y = 2;
	f.w = w;
	f.h = h;
	f.flags = tc32::FF_PRESENT
		| (accent ? tc32::FF_HAS_ACCENT : 0u)
		| (emissive ? tc32::FF_HAS_EMISSIVE : 0u)
		| (legacy ? tc32::FF_HAS_LEGACY : 0u);
	f.compression = comp;
	std::size_t const px = std::size_t(w) * h;
	f.rgba.resize(px * 4u);
	for (std::size_t y = 0; y < h; y++) {
		for (std::size_t x = 0; x < w; x++) {
			std::size_t const p = y * w + x;
			f.rgba[p * 4u + 0u] = std::uint8_t(seed + (x / 4u) * 16u);
			f.rgba[p * 4u + 1u] = std::uint8_t(seed + (y / 4u) * 16u);
			f.rgba[p * 4u + 2u] = std::uint8_t((x == y) ? 200u : 40u);
			f.rgba[p * 4u + 3u] = 255u;
		}
	}
	if (accent) {
		f.accent.resize(px);
		for (std::size_t p = 0; p < px; p++) {
			f.accent[p] = std::uint8_t((p / 8u) % 2u == 0u ? 255u : 0u);
		}
	}
	if (emissive) {
		f.emissive.resize(px);
		for (std::size_t p = 0; p < px; p++) {
			f.emissive[p] = std::uint8_t((p % 16u) < 4u ? 180u : 0u);
		}
	}
	if (legacy) {
		f.legacy.resize(px);
		for (std::size_t p = 0; p < px; p++) {
			f.legacy[p] = std::uint8_t(16u + ((p / 4u) % 16u));
		}
	}
	return(f);
}


tc32::Tc32Frame Make_Shadow_Frame(std::uint16_t w, std::uint16_t h, std::uint8_t seed, std::uint8_t comp, bool legacy)
{
	tc32::Tc32Frame f;
	f.x = 3;
	f.y = 4;
	f.w = w;
	f.h = h;
	f.flags = tc32::FF_PRESENT | tc32::FF_SHADOW | (legacy ? tc32::FF_HAS_LEGACY : 0u);
	f.compression = comp;
	std::size_t const px = std::size_t(w) * h;
	f.alpha.resize(px);
	for (std::size_t p = 0; p < px; p++) {
		f.alpha[p] = std::uint8_t(((p / 4u) + seed) % 3u == 0u ? 128u : 0u);
	}
	if (legacy) {
		f.legacy.resize(px);
		for (std::size_t p = 0; p < px; p++) {
			f.legacy[p] = f.alpha[p] ? 1u : 0u;
		}
	}
	return(f);
}


void Put_U16(std::vector<std::uint8_t> & buf, std::size_t off, std::uint16_t val)
{
	buf[off + 0u] = std::uint8_t(val & 0xFFu);
	buf[off + 1u] = std::uint8_t((val >> 8) & 0xFFu);
}


std::uint32_t Get_U32(std::vector<std::uint8_t> const & buf, std::size_t off)
{
	return(std::uint32_t(buf[off])
		| (std::uint32_t(buf[off + 1u]) << 8)
		| (std::uint32_t(buf[off + 2u]) << 16)
		| (std::uint32_t(buf[off + 3u]) << 24));
}


void Recompute_Crc(std::vector<std::uint8_t> & buf)
{
	std::uint32_t const crc = tc32::Crc32(buf.data() + 64u, buf.size() - 64u);
	for (int i = 0; i < 4; i++) {
		buf[60u + std::size_t(i)] = std::uint8_t((crc >> (8 * i)) & 0xFFu);
	}
}


bool Frames_Pixels_Equal(tc32::Tc32Frame const & a, tc32::Tc32Frame const & b, bool check_legacy)
{
	return(a.w == b.w && a.h == b.h && a.flags == b.flags
		&& a.rgba == b.rgba && a.alpha == b.alpha
		&& a.accent == b.accent && a.emissive == b.emissive
		&& (!check_legacy || a.legacy == b.legacy));
}


void Test_Zstd_Roundtrip(void)
{
	tc32::Tc32File src;
	src.canvas_w = 32;
	src.canvas_h = 32;
	src.scale = 1;
	src.flags = tc32::FL_ANY_ACCENT | tc32::FL_ANY_EMISSIVE | tc32::FL_HAS_LEGACY | tc32::FL_SHADOW_HALF;
	src.frames.push_back(Make_Body_Frame(32, 32, 10, tc32::COMP_ZSTD, true, true, true));
	src.frames.push_back(Make_Shadow_Frame(32, 32, 5, tc32::COMP_ZSTD, true));

	// Tiny incompressible frame must fall back to COMP_NONE so small frames never bloat.
	tc32::Tc32Frame tiny;
	tiny.w = 2;
	tiny.h = 2;
	tiny.flags = tc32::FF_PRESENT;
	tiny.compression = tc32::COMP_ZSTD;
	tiny.rgba = { 1, 97, 213, 255, 44, 189, 7, 128, 251, 33, 140, 200, 72, 11, 99, 255 };
	src.frames.push_back(tiny);

	tc32::Tc32Frame empty;
	empty.compression = tc32::COMP_ZSTD;
	src.frames.push_back(empty);

	std::vector<std::uint8_t> const bytes = src.Serialize();
	tc32::Tc32File dst;
	std::string err;
	bool const ok = dst.Parse(bytes.data(), bytes.size(), err);
	Check(ok && dst.frames.size() == 4u, "COMP_ZSTD round-trip full Parse succeeds");
	Check(dst.frames[0].compression == tc32::COMP_ZSTD
		&& dst.frames[0].disk_size > 0u
		&& dst.frames[0].disk_size < tc32::FrameRawBytes(dst.frames[0])
		&& Frames_Pixels_Equal(dst.frames[0], src.frames[0], true),
		"COMP_ZSTD body frame (RGBA+accent+emissive+legacy) shrinks and round-trips bit-exact");
	Check(dst.frames[1].compression == tc32::COMP_ZSTD
		&& dst.frames[1].disk_size > 0u
		&& dst.frames[1].disk_size < tc32::FrameRawBytes(dst.frames[1])
		&& Frames_Pixels_Equal(dst.frames[1], src.frames[1], true),
		"COMP_ZSTD shadow frame (alpha+legacy) shrinks and round-trips bit-exact");
	Check(dst.frames[2].compression == tc32::COMP_NONE
		&& dst.frames[2].disk_size == tc32::FrameRawBytes(dst.frames[2])
		&& Frames_Pixels_Equal(dst.frames[2], src.frames[2], true),
		"tiny incompressible frame automatically falls back to COMP_NONE");
	Check((dst.frames[3].flags & tc32::FF_PRESENT) == 0u && dst.frames[3].disk_size == 0u,
		"absent frame keeps disk_size == 0");
}


void Test_Zstd_Lazy_And_Mixed(void)
{
	tc32::Tc32File src;
	src.canvas_w = 32;
	src.canvas_h = 32;
	src.scale = 1;
	src.flags = tc32::FL_ANY_ACCENT | tc32::FL_ANY_EMISSIVE | tc32::FL_HAS_LEGACY | tc32::FL_SHADOW_HALF;
	src.frames.push_back(Make_Body_Frame(32, 32, 20, tc32::COMP_NONE, true, true, true));
	src.frames.push_back(Make_Body_Frame(32, 32, 60, tc32::COMP_ZSTD, true, true, true));
	src.frames.push_back(Make_Shadow_Frame(32, 32, 1, tc32::COMP_NONE, true));
	src.frames.push_back(Make_Shadow_Frame(32, 32, 2, tc32::COMP_ZSTD, true));

	std::vector<std::uint8_t> const bytes = src.Serialize();

	tc32::Tc32File eager;
	std::string err;
	bool const eager_ok = eager.Parse(bytes.data(), bytes.size(), err);
	bool mixed_ok = eager_ok && eager.frames.size() == 4u
		&& eager.frames[0].compression == tc32::COMP_NONE
		&& eager.frames[1].compression == tc32::COMP_ZSTD
		&& eager.frames[2].compression == tc32::COMP_NONE
		&& eager.frames[3].compression == tc32::COMP_ZSTD;
	for (std::size_t i = 0; mixed_ok && i < 4u; i++) {
		mixed_ok = Frames_Pixels_Equal(eager.frames[i], src.frames[i], true);
	}
	Check(mixed_ok, "mixed COMP_NONE + COMP_ZSTD file round-trips bit-exact in full Parse");

	namespace fs = std::filesystem;
	fs::path const folder = fs::temp_directory_path() / ("tc32zstdtest_" + std::to_string(std::random_device()()));
	fs::create_directories(folder);
	std::string const path = (folder / "MIXZSTD.TC32").string();
	{
		std::ofstream out(path, std::ios::binary);
		out.write(reinterpret_cast<char const *>(bytes.data()), std::streamsize(bytes.size()));
	}

	tc32::TcSpriteFile::ForgetSources();
	tc32::TcSpriteFile lazy;
	lazy.path = path;
	bool const lazy_ok = lazy.Parse(bytes.data(), bytes.size(), err, &lazy.offsets);
	Check(lazy_ok && lazy.offsets.size() == 4u
		&& lazy.frames[1].rgba.empty() && lazy.frames[3].alpha.empty()
		&& lazy.frames[1].disk_size > 0u && lazy.frames[3].disk_size > 0u,
		"lazy Parse defers COMP_ZSTD decompression and records disk_size");

	lazy.Remember(std::vector<std::uint8_t>(bytes));
	bool cache_ok = true;
	for (int i = 0; i < 4; i++) {
		cache_ok = cache_ok && Frames_Pixels_Equal(lazy.Pixels(i), src.frames[std::size_t(i)], false);
	}
	Check(cache_ok, "lazy TcSpriteFile::Pixels(i) decodes mixed COMP_NONE+COMP_ZSTD from SourceCache");

	tc32::TcSpriteFile::ForgetSources();
	bool disk_ok = true;
	for (int i = 0; i < 4; i++) {
		disk_ok = disk_ok && Frames_Pixels_Equal(lazy.Pixels(i), src.frames[std::size_t(i)], false);
	}
	Check(disk_ok, "lazy TcSpriteFile::Pixels(i) decodes mixed COMP_NONE+COMP_ZSTD from cold disk seek");

	tc32::TcSpriteFile copied;
	copied = lazy;
	bool copy_ok = copied.offsets.empty() && copied.frames.size() == 4u;
	for (std::size_t i = 0; copy_ok && i < 4u; i++) {
		copy_ok = Frames_Pixels_Equal(copied.frames[i], src.frames[i], false);
	}
	Check(copy_ok, "TcSpriteFile::operator= materializes COMP_ZSTD frames from lazy file");

	// Exercise InlineSourceScope prebuild via async ReadAheadHd (no_source_cache = true) on a 2-frame COMP_ZSTD file.
	tc32::Tc32File async_src;
	async_src.canvas_w = 32;
	async_src.canvas_h = 32;
	async_src.scale = 1;
	async_src.flags = tc32::FL_ANY_ACCENT | tc32::FL_ANY_EMISSIVE | tc32::FL_HAS_LEGACY | tc32::FL_SHADOW_HALF;
	async_src.frames.push_back(Make_Body_Frame(32, 32, 90, tc32::COMP_ZSTD, true, true, true));
	async_src.frames.push_back(Make_Shadow_Frame(32, 32, 7, tc32::COMP_ZSTD, true));
	std::vector<std::uint8_t> const async_bytes = async_src.Serialize();
	static std::string async_path;
	async_path = (folder / "INLINEZSTD.TC32").string();
	{
		std::ofstream out(async_path, std::ios::binary);
		out.write(reinterpret_cast<char const *>(async_bytes.data()), std::streamsize(async_bytes.size()));
	}

	tc32::TcRegistry & registry = Fresh();
	registry.SetReader(nullptr, [](char const *, std::vector<std::uint8_t> &) { return(false); });
	registry.SetLocator([](char const * name, std::string & out_path) {
		if (std::string(name) == "SPRITES\\INLINEZSTD.TC32") {
			out_path = async_path;
			return(true);
		}
		return(false);
	});
	Shape const shape = { { 0, 32, 32, 2 } };
	registry.OnShpRetrieved("INLINEZSTD.SHP", &shape, {.hd = false, .read_now = false});
	bool const queued = registry.ReadAheadHd("INLINEZSTD.SHP", -1);
	for (int spin = 0; spin < 400 && registry.IsReading(); spin++) {
		registry.PollAsync();
		if (registry.IsReading()) {
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
		}
	}
	registry.PollAsync();
	tc32::TcSprite const * const sp = registry.Find(&shape, true, -1);
	tc32::TcFrameRT const * const f0 = sp != nullptr ? sp->GetFrame(0) : nullptr;
	tc32::TcFrameRT const * const f1 = sp != nullptr ? sp->GetFrame(1) : nullptr;
	bool const inline_ok = queued && sp != nullptr && f0 != nullptr && f1 != nullptr
		&& f0->present && !f0->texels.empty()
		&& f0->texels[0].r == async_src.frames[0].rgba[0]
		&& f0->texels[0].g == async_src.frames[0].rgba[1]
		&& f0->texels[0].b == async_src.frames[0].rgba[2]
		&& f0->texels[0].accent == async_src.frames[0].accent[0]
		&& f0->texels[0].emissive == async_src.frames[0].emissive[0]
		&& f1->present && f1->shadow && !f1->texels.empty()
		&& f1->texels[0].r == async_src.frames[1].alpha[0]
		&& Frames_Pixels_Equal(sp->file.Pixels(0), async_src.frames[0], false)
		&& Frames_Pixels_Equal(sp->file.Pixels(1), async_src.frames[1], false);
	Check(inline_ok, "async ReadAheadHd prebuilds COMP_ZSTD via InlineSourceScope and decodes cold from disk");

	registry.ResetForTests();
	std::error_code ec;
	fs::remove_all(folder, ec);
}


void Test_Zstd_Errors(void)
{
	tc32::Tc32File src;
	src.canvas_w = 32;
	src.canvas_h = 32;
	src.scale = 1;
	src.flags = tc32::FL_ANY_ACCENT;
	src.frames.push_back(Make_Body_Frame(32, 32, 33, tc32::COMP_ZSTD, true, false, false));
	std::vector<std::uint8_t> const good = src.Serialize();
	std::uint32_t const off = Get_U32(good, 64u + 12u);
	std::uint32_t const dsz = Get_U32(good, 64u + 16u);
	Check(good[64u + 20u] == tc32::COMP_ZSTD && dsz > 4u, "test fixture uses COMP_ZSTD payload");

	// Corrupted zstd frame payload.
	{
		std::vector<std::uint8_t> bad = good;
		bad[off] ^= 0xFFu;
		bad[off + dsz - 1u] ^= 0xAAu;
		Recompute_Crc(bad);
		tc32::Tc32File parsed;
		std::string err;
		Check(!parsed.Parse(bad.data(), bad.size(), err), "corrupted COMP_ZSTD payload is rejected by full Parse");

		tc32::TcSpriteFile lazy;
		lazy.path = "corrupt_zstd_mem.tc32";
		bool const hdr_ok = lazy.Parse(bad.data(), bad.size(), err, &lazy.offsets);
		lazy.Remember(std::vector<std::uint8_t>(bad));
		tc32::Tc32Frame const & px = lazy.Pixels(0);
		Check(hdr_ok && px.rgba.empty() && px.alpha.empty(),
			"corrupted COMP_ZSTD payload fails cleanly in lazy Pixels(0)");
		tc32::TcSpriteFile::ForgetSources();
	}

	// Wrong uncompressed size (patched frame width so FrameRawBytes disagrees with zstd content size).
	{
		std::vector<std::uint8_t> bad = good;
		Put_U16(bad, 64u + 4u, 31u);
		Recompute_Crc(bad);
		tc32::Tc32File parsed;
		std::string err;
		Check(!parsed.Parse(bad.data(), bad.size(), err), "COMP_ZSTD frame with wrong uncompressed size is rejected");

		tc32::TcSpriteFile lazy;
		lazy.path = "wrongsize_zstd_mem.tc32";
		bool const hdr_ok = lazy.Parse(bad.data(), bad.size(), err, &lazy.offsets);
		lazy.Remember(std::vector<std::uint8_t>(bad));
		tc32::Tc32Frame const & px = lazy.Pixels(0);
		Check(hdr_ok && px.rgba.empty() && px.alpha.empty(),
			"COMP_ZSTD frame with wrong uncompressed size fails cleanly in lazy Pixels(0)");
		tc32::TcSpriteFile::ForgetSources();
	}

	// Unsupported compression = 2.
	{
		std::vector<std::uint8_t> bad = good;
		bad[64u + 20u] = 2u;
		Recompute_Crc(bad);
		tc32::Tc32File parsed;
		std::vector<std::uint32_t> offsets;
		std::string err;
		Check(!parsed.Parse(bad.data(), bad.size(), err) && !parsed.Parse(bad.data(), bad.size(), err, &offsets),
			"unsupported compression = 2 is rejected in full and lazy Parse");
	}

	// Zero-pixel frame claiming COMP_ZSTD.
	{
		std::vector<std::uint8_t> bad = good;
		Put_U16(bad, 64u + 4u, 0u);
		Put_U16(bad, 64u + 6u, 0u);
		Recompute_Crc(bad);
		tc32::Tc32File parsed;
		std::vector<std::uint32_t> offsets;
		std::string err;
		Check(!parsed.Parse(bad.data(), bad.size(), err) && !parsed.Parse(bad.data(), bad.size(), err, &offsets),
			"zero-pixel COMP_ZSTD frame is rejected");
	}

	// Absurd/overflowing dimensions (> 64 MiB).
	{
		std::vector<std::uint8_t> bad = good;
		Put_U16(bad, 64u + 4u, 65535u);
		Put_U16(bad, 64u + 6u, 65535u);
		Recompute_Crc(bad);
		tc32::Tc32File parsed;
		std::vector<std::uint32_t> offsets;
		std::string err;
		Check(!parsed.Parse(bad.data(), bad.size(), err) && !parsed.Parse(bad.data(), bad.size(), err, &offsets),
			"oversized COMP_ZSTD dimensions (> 64 MiB) are rejected");
	}
}

}


int main(void)
{
	Test_Pick();
	Test_Spread();
	Test_Files();
	Test_Look_Files();
	Test_Late_Reading();
	Test_Zstd_Roundtrip();
	Test_Zstd_Lazy_And_Mixed();
	Test_Zstd_Errors();
	std::printf("%s\n", Failures == 0 ? "All tests passed." : "TESTS FAILED.");
	return(Failures == 0 ? 0 : 1);
}
