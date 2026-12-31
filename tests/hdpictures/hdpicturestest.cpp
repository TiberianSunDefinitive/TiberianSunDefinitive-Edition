/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// When a true-colour twin is read, dropped and decided afresh, and which frame an HD-only picture shows.

#include "hdpicturelogic.h"
#include "memstats.h"
#include "tc32/tc_budget.hpp"
#include "tc32/tc_read_policy.hpp"
#include "tc32/tc_registry.hpp"

#include <chrono>
#include <cstdint>
#include <cstdio>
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
bool AskedMixed = false;
std::map<std::string, std::string> Located;


bool Read(char const * name, std::vector<std::uint8_t> & out)
{
	if (std::string(name).find("_2.") == std::string::npos) {	// The search for a further look is tests/tc32looks's.
		Asked.push_back(name);
	}
	AskedMixed = tc32::TcRegistry::Instance().Reading_Mixed();
	auto const found = Files.find(name);
	if (found == Files.end()) {
		return(false);
	}
	out = found->second;
	return(true);
}


std::vector<std::uint8_t> Picture(int width, int height, int frames)
{
	tc32::Tc32File file;
	file.canvas_w = std::uint16_t(width);
	file.canvas_h = std::uint16_t(height);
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
	tc32::TcRegistry & registry = tc32::TcRegistry::Instance();
	registry.ResetForTests();
	registry.SetReader(Read);
	return(registry);
}


void Test_Registry(void)
{
	Shape body = { { 0, 48, 24, 4 } };
	Shape other = { { 0, 96, 48, 6 } };

	{
		tc32::TcRegistry & registry = Fresh();
		Files["NTOBEL.TC32"] = Picture(48, 24, 4);
		registry.OnShpRetrieved("NTOBEL.SHP", &body, {.read_now = false});
		registry.OnShpRetrieved("NTOBEL.SHP", &body, {.read_now = false});
		Check(Asked.empty() && registry.loaded() == 0, "noted only: no file is read");
		tc32::TcSprite const * const sprite = registry.Find(&body);
		Check(sprite != nullptr && sprite->name == "NTOBEL.TC32", "asked for: read then, also for a picture loaded long before");
		Check(registry.Find(&body) == sprite && Asked.size() == 1, "and read once");
		Check(registry.Find(&other) == nullptr, "an address never noted has none");
	}
	{
		tc32::TcRegistry & registry = Fresh();
		Files["NTOBEL.TC32"] = Picture(48, 24, 4);
		registry.OnShpRetrieved("ntobel.shp", &body);
		Check(Asked.size() == 1, "HD artwork on: read with the picture");
		Check(registry.Release() && registry.loaded() == 1, "released: there was one to drop");
		Check(!registry.Release(), "released again: nothing left to drop");
		Check(registry.Find(&body) != nullptr && Asked.size() == 2, "wanted again: read again");
	}
	{
		tc32::TcRegistry & registry = Fresh();
		Files["NTOBEL.TC32"] = Picture(48, 24, 4);
		Files["NTPOWR.TC32"] = Picture(48, 24, 4);
		registry.OnShpRetrieved("NTOBEL.SHP", &body);
		tc32::TcSprite const * const first = registry.Find(&body);
		registry.OnShpRetrieved("NTPOWR.SHP", &body);
		Check(registry.Find(&body) != nullptr && registry.Find(&body)->name == "NTPOWR.TC32", "another file at the address: its own twin, not the old one");
		registry.OnShpRetrieved("NTPOWR.PAL", &body);
		Check(registry.Find(&body) == nullptr, "a file that is no picture at the address: none");
		registry.Forget(&body);
		Check(registry.Find(&body) == nullptr, "freed: the address has none");
		Shape again = body;
		std::size_t const asked = Asked.size();
		registry.OnShpRetrieved("NTOBEL.SHP", &again, {.read_now = false});
		Check(registry.Find(&again) == first && Asked.size() == asked, "loaded again elsewhere: the same sprite, no second read");
	}
	{
		tc32::TcRegistry & registry = Fresh();
		Files["NTOBEL.TC32"] = Picture(48, 24, 4);
		registry.OnShpRetrieved("NTOBEL.SHP", &other);
		Check(registry.Find(&other) == nullptr && registry.rejected() == 1, "a twin of another size or frame count is not used");
		registry.OnShpRetrieved("NTOBEL.SHP", &body);
		Check(registry.Find(&body) != nullptr, "but still is for the picture it fits");
		registry.OnShpRetrieved("NTPOWR.SHP", &other);
		Check(registry.Find(&other) == nullptr && registry.Find(&other) == nullptr && Asked.size() == 2, "a missing twin is looked for once");
	}
	{
		tc32::TcRegistry & registry = Fresh();
		Files["NTLASR.TC32"] = Picture(48, 24, 4);
		registry.OnShpRetrieved("NTLASR.SHP", &body);
		registry.Refuse("ntlasr.shp");
		Check(registry.Find(&body) == nullptr, "refused: not drawn with its twin any more");
		registry.Release();
		registry.OnShpRetrieved("NTLASR.SHP", &other, {.read_now = false});
		Check(registry.Find(&body) == nullptr && registry.Find(&other) == nullptr, "nor after a release, nor at another address");
	}
	{
		tc32::TcRegistry & registry = Fresh();
		registry.OnShpRetrieved("NTGAR.SHP", &body);
		Check(!AskedMixed, "a retrieved picture's twin is looked for loose only");
		registry.OnShpRetrieved("NTGAR.SHP", &other, {.read_now = false, .mixed = true});
		Files["NTGAR.TC32"] = Picture(96, 48, 6);
		Check(registry.Find(&other) != nullptr && AskedMixed, "one read by its module also in the MIX files, whenever that happens");
	}
}


// The build-up of a structure: asked for when its production starts, drawn when it is placed.
void Test_Read_Ahead(void)
{
	namespace fs = std::filesystem;
	fs::path const folder = fs::temp_directory_path() / ("hdpicturestest" + std::to_string(std::random_device()()));
	fs::create_directories(folder);
	auto const put = [&folder](char const * name) {
		std::vector<std::uint8_t> const bytes = Picture(48, 24, 4);
		std::string const path = (folder / name).string();
		std::ofstream(path, std::ios::binary).write(reinterpret_cast<char const *>(bytes.data()), std::streamsize(bytes.size()));
		return(path);
	};
	auto const finish = [](tc32::TcRegistry & registry) {
		for (int i = 0; i < 5000 && registry.IsReading(); i++) {
			registry.PollAsyncIfDone();
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		return(!registry.IsReading());
	};
	auto const locate = [](char const * name, std::string & path) {
		auto const found = Located.find(name);
		if (found != Located.end()) {
			path = found->second;
		}
		return(found != Located.end());
	};
	Shape film = { { 0, 48, 24, 4 } };
	Shape again = film;
	{
		tc32::TcRegistry & registry = Fresh();
		Files["NAOBELMK.TC32"] = Picture(48, 24, 4);
		Check(!registry.KnowsPlain("NAOBELMK.SHP"), "a film nobody asked for is not known");
		registry.ReadAhead("NAOBELMK.SHP", put("NAOBELMK.TC32"));
		Check(registry.KnowsPlain("NAOBELMK.SHP"), "one asked for is, while it is read");
		registry.OnShpRetrieved("NAOBELMK.SHP", &film, {.read_now = false});
		// Nothing finished is taken in between here and the draw unless the reader was as fast as that.
		tc32::TcSprite const * const early = registry.FindForDraw(&film, true, -1, 0, 0);
		Check(early != nullptr || registry.IsPending(&film), "placed at once: its picture, or the 8-bit one while it is read");
		Check(Asked.empty(), "and the drawing thread reads nothing");
		Check(finish(registry) && !registry.IsPending(&film), "the read ends");
		tc32::TcSprite const * const sprite = registry.FindForDraw(&film, true, -1, 0, 1);
		Check(sprite != nullptr && sprite->name == "NAOBELMK.TC32" && Asked.empty(), "then the film is drawn, still without a read of its own");
		registry.Forget(&film);
		registry.ReadAhead("NAOBELMK.SHP", "nowhere");
		Check(!registry.IsReading(), "the second of its kind asks for nothing");
		registry.OnShpRetrieved("NAOBELMK.SHP", &again, {.read_now = false});
		Check(registry.FindForDraw(&again, true, -1, 0, 0) == sprite && Asked.empty() && registry.loaded() == 1, "and has the same film");
	}
	{
		tc32::TcRegistry & registry = Fresh();
		Files["NASAMMK.TC32"] = Picture(48, 24, 4);
		registry.ReadAhead("NASAMMK.SHP", (folder / "missing").string());
		registry.OnShpRetrieved("NASAMMK.SHP", &film, {.read_now = false});
		Check(finish(registry), "a film that cannot be read ahead does not hold anything up");
		Check(registry.FindForDraw(&film, true, -1, 0, 0) != nullptr && Asked.size() == 1, "and is read when it is drawn");
	}
	{
		tc32::TcRegistry & registry = Fresh();
		registry.SetReader(Read, Read);
		registry.SetLocator(locate);
		Located["SPRITES\\GAPOWRMK.TC32"] = put("GAPOWRMK.TC32");
		Check(registry.ReadAheadHd("GAPOWRMK.SHP", -1) && !registry.ReadAheadHd("GAFIREMK.SHP", -1), "HD art is asked for by its name alone, when there is any");
		registry.OnShpRetrieved("GAPOWRMK.SHP", &film, {.read_now = false});
		tc32::TcSprite const * const early = registry.FindForDraw(&film, true, -1, 0, 0);
		Check((early != nullptr || registry.IsPending(&film)) && Asked.empty(), "the first frame of a build-up is not read on the drawing thread either");
		Check(finish(registry) && registry.FindForDraw(&film, true, -1, 0, 0) != nullptr && Asked.empty(), "and is there after the read");
		Check(registry.ReadAheadHd("GAPOWRMK.SHP", -1) && !registry.IsReading(), "a second time it is not read");
		registry.SetLocator(nullptr);
		registry.SetReader(Read);
		Located.clear();
	}
	tc32::TcRegistry::Instance().ResetForTests();
	std::error_code error;
	fs::remove_all(folder, error);
}


void Test_Frames(void)
{
	using namespace HdPictureLogic;
	Row const & visor = ROWS[0];
	Row const & sam = ROWS[1];
	Check(visor.Frames / 2 == 36 && sam.Frames / 2 == 32, "36 pictures of the visor, 32 of the launcher, and their shadows");

	bool steps = true;
	bool inside = true;
	for (unsigned id = 0; id < 100; id++) {
		int last = Shown_Frame(visor, 0, 1000, id, true);
		for (unsigned clock = 1001; clock < 1100; clock++) {
			int const now = Shown_Frame(visor, 0, clock, id, true);
			steps = steps && now == (last + 1) % 36;
			inside = inside && now >= 0 && now < 36;
			last = now;
		}
	}
	Check(steps && inside, "the visor's light goes one picture on a game frame, round and round");
	Check(Shown_Frame(visor, 0, 1000, 1, true) != Shown_Frame(visor, 0, 1000, 2, true), "two Obelisks built one after the other are not in step");
	Check(Shown_Frame(visor, 0, 0xFFFFFFFFu, 0xFFFFFFFFu, true) >= 0, "any clock and ID give a picture");

	bool still = true;
	for (int frame = 0; frame < 12; frame++) {
		still = still && Shown_Frame(visor, frame, 1234, 5, false) == 3 * frame;
	}
	Check(still, "without power it stands at the picture of the 1999 step");
	Check(Shown_Frame(visor, 12, 0, 0, false) == -1 && Shown_Frame(visor, -1, 0, 0, false) == -1, "a step the 1999 loop has not: none");

	bool facings = true;
	for (int frame = 0; frame < 32; frame++) {
		facings = facings && Shown_Frame(sam, frame, 77, 3, true) == frame && Shown_Frame(sam, frame, 78, 4, false) == frame;
	}
	Check(facings, "the launcher shows the facing the game gives it");
	Check(Shown_Frame(sam, 32, 0, 0, true) == -1, "and never a shadow for a body");
}

void Test_Cache_Budget_And_Eviction(void)
{
	using tc32::CacheBudget;
	constexpr uint64_t gib = CacheBudget::GIB;
	constexpr uint64_t mib = CacheBudget::MIB;

	CacheBudget const b64 = CacheBudget::ForSystemMemory(64ull * gib, true);
	CacheBudget const b32 = CacheBudget::ForSystemMemory(32ull * gib, true);
	CacheBudget const b16 = CacheBudget::ForSystemMemory(16ull * gib, true);
	CacheBudget const b12 = CacheBudget::ForSystemMemory(12ull * gib, true);
	CacheBudget const b8 = CacheBudget::ForSystemMemory(8ull * gib, true);
	CacheBudget const b2 = CacheBudget::ForSystemMemory(2ull * gib, true);
	CacheBudget const b0 = CacheBudget::ForSystemMemory(0ull, true);
	CacheBudget const b32bit = CacheBudget::ForSystemMemory(32ull * gib, false);

	Check(b64.source_bytes == 64u * mib && b64.scaled_bytes == 512u * mib && b64.sign_standin_bytes == 48u * mib, "64 GiB PC uses 64 MB source / 512 MB scaled / 48 MB sign stand-in budgets");
	Check(b32.source_bytes == 64u * mib && b32.scaled_bytes == 512u * mib && b0.scaled_bytes == 512u * mib && b32.sign_standin_bytes == 48u * mib, "32 GiB and unknown RAM use full budgets");
	Check(b16.source_bytes == 32u * mib && b16.scaled_bytes == 256u * mib && b16.sign_standin_bytes == 24u * mib, "16 GiB PC halves all budgets proportionally");
	Check(b12.source_bytes == 24u * mib && b12.scaled_bytes == 192u * mib && b12.sign_standin_bytes == 18u * mib, "12 GiB PC scales all budgets to 3/8");
	Check(b8.source_bytes == 16u * mib && b8.scaled_bytes == 128u * mib && b8.sign_standin_bytes == 12u * mib, "8 GiB PC quarters all budgets proportionally");
	Check(b2.source_bytes == CacheBudget::SOURCE_MIN && b2.scaled_bytes == CacheBudget::SCALED_MIN && b2.sign_standin_bytes == CacheBudget::SIGN_STANDIN_MIN, "very small RAM clamps to safe minimums");
	Check(b32bit.source_bytes == 32u * mib && b32bit.scaled_bytes == 128u * mib && b32bit.sign_standin_bytes == 16u * mib, "32-bit builds keep compact budgets");

	// Build a 4x loose .TC32 file with 3 present 64x64 frames (16x16 logical -> 64x64 at 4x = 32 KB texels each).
	namespace fs = std::filesystem;
	fs::path const folder = fs::temp_directory_path() / ("hdpiccachetest" + std::to_string(std::random_device()()));
	fs::create_directories(folder);
	auto make_4x = [](uint8_t r) {
		tc32::Tc32File file;
		file.canvas_w = 16;
		file.canvas_h = 16;
		file.scale = 4;
		for (int i = 0; i < 3; ++i) {
			tc32::Tc32Frame f;
			f.w = 64;
			f.h = 64;
			f.flags = tc32::FF_PRESENT;
			f.rgba.assign(64u * 64u * 4u, 255u);
			for (size_t p = 0; p < 64u * 64u; ++p) f.rgba[p * 4u] = uint8_t(r + i);
			file.frames.push_back(std::move(f));
		}
		return file.Serialize();
	};
	auto write_tc = [&folder](char const * name, std::vector<uint8_t> const & bytes) {
		std::string const path = (folder / name).string();
		std::ofstream(path, std::ios::binary).write(reinterpret_cast<char const *>(bytes.data()), std::streamsize(bytes.size()));
		return path;
	};
	std::vector<uint8_t> const bytes_a = make_4x(40);
	std::vector<uint8_t> const bytes_b = make_4x(80);
	std::string const path_a = write_tc("CACHETESTA.TC32", bytes_a);
	std::string const path_b = write_tc("CACHETESTB.TC32", bytes_b);

	tc32::TcRegistry & registry = Fresh();
	// Loose reader that sets source path so SourceCache remembers the files.
	static std::map<std::string, std::pair<std::string, std::vector<uint8_t>>> loose;
	loose.clear();
	loose["CACHETESTA.TC32"] = { path_a, bytes_a };
	loose["CACHETESTB.TC32"] = { path_b, bytes_b };
	registry.SetReader([](char const * name, std::vector<uint8_t> & out) {
		auto const it = loose.find(name);
		if (it == loose.end()) return false;
		tc32::TcRegistry::Instance().SetSourcePath(it->second.first);
		out = it->second.second;
		return true;
	});

	// SourceCache budget: allow only one file (~49 KB), verify second evicts first and disk fallback still decodes.
	tc32::TcSpriteFile::SetBudgetForTests(bytes_a.size() + 1024u);
	Shape shp_a = { { 0, 16, 16, 3 } };
	Shape shp_b = { { 0, 16, 16, 3 } };
	registry.OnShpRetrieved("CACHETESTA.SHP", &shp_a);
	tc32::TcSprite const * const sp_a = registry.Find(&shp_a);
	int64_t const files_after_a = MemStats::Ram[MemStats::SPRITE_FILES].load();
	registry.OnShpRetrieved("CACHETESTB.SHP", &shp_b);
	tc32::TcSprite const * const sp_b = registry.Find(&shp_b);
	int64_t const files_after_b = MemStats::Ram[MemStats::SPRITE_FILES].load();
	Check(sp_a != nullptr && sp_b != nullptr && files_after_a == int64_t(bytes_a.size()) && files_after_b <= int64_t(bytes_a.size() + 1024u),
		"SourceCache tracks SPRITE_FILES and evicts oldest file when over budget");

	// Plain frames (1x) populate SPRITE_PLAIN even after source file was evicted from SourceCache (reads from disk).
	tc32::TcFrameRT const * const p_a0 = sp_a->GetFrame(0);
	int64_t const plain_after_a0 = MemStats::Ram[MemStats::SPRITE_PLAIN].load();
	Check(p_a0 != nullptr && p_a0->present && !p_a0->texels.empty() && plain_after_a0 > 0,
		"1x frame builds from evicted source on disk and counts in SPRITE_PLAIN");

	// ScaledCache: budget fits ~1.5 4x frames (~48 KB). Build frame 0 and frame 1 (32 KB each = 64 KB > 48 KB).
	size_t const one_frame_bytes = 64u * 64u * sizeof(tc32::TcTexel);
	tc32::TcSprite::SetBudgetForTests(one_frame_bytes + one_frame_bytes / 2u);
	int got0 = 0, got1 = 0;
	tc32::TcFrameRT const * const s0 = sp_a->GetFrameScaled(0, 4, &got0);
	tc32::TcFrameRT const * const s1 = sp_a->GetFrameScaled(1, 4, &got1);
	int64_t const scaled_both = MemStats::Ram[MemStats::SPRITE_SCALED].load();
	Check(s0 != nullptr && s1 != nullptr && got0 == 4 && got1 == 4 && scaled_both >= int64_t(2u * one_frame_bytes),
		"ScaledCache tracks SPRITE_SCALED for 4x frames");

	// Mark frame 1 as uploaded to GPU page; leave frame 0 unplaced even though frame 0 was built first.
	sp_a->NoteUploaded(1, 4);
	// Advance 120 frames while Looking at frame 1 every frame (simulating GPU page hit checks):
	// both must stay protected through frame 120 without refreshing frame 0's age.
	tc32::TcFrameRT const * looked = nullptr;
	for (uint64_t step = 0; step < CacheBudget::PROTECT_FRAMES; ++step) {
		sp_a->Look(1, 4, looked);
		tc32::TcSprite::BeginFrame();
	}
	Check(MemStats::Ram[MemStats::SPRITE_SCALED].load() == scaled_both
		&& sp_a->Look(1, 4, looked) == tc32::TcSprite::Held::TEXELS,
		"BeginFrame protects both on-page and unplaced frames for 120 pictures");

	// Frame 121: both frames are now eligible (frame 0 was even built earlier), so frame 1 (on the GPU page)
	// must be evicted FIRST, keeping its address (Held::SHAPE), while frame 0 stays TEXELS!
	tc32::TcSprite::BeginFrame();
	tc32::TcFrameRT const * after0 = nullptr;
	tc32::TcFrameRT const * after1 = nullptr;
	auto const h0 = sp_a->Look(0, 4, after0, false);
	auto const h1 = sp_a->Look(1, 4, after1, false);
	int64_t const scaled_after_evict = MemStats::Ram[MemStats::SPRITE_SCALED].load();
	Check(h1 == tc32::TcSprite::Held::SHAPE && after1 == s1 && after1->texels.empty()
		&& h0 == tc32::TcSprite::Held::TEXELS && after0 == s0 && scaled_after_evict < scaled_both,
		"on-page frame is evicted before unplaced frame and keeps its frame address");

	// Look(..., refresh=false) must NOT pin an unplaced frame across 120 BeginFrame calls.
	tc32::TcSprite::SetBudgetForTests(1u);
	tc32::TcFrameRT const * s2 = sp_a->GetFrameScaled(2, 4);
	for (uint64_t step = 0; step <= CacheBudget::PROTECT_FRAMES; ++step) {
		tc32::TcFrameRT const * peek = nullptr;
		sp_a->Look(2, 4, peek, false);
		tc32::TcSprite::BeginFrame();
	}
	tc32::TcFrameRT const * after2 = nullptr;
	Check(s2 != nullptr && sp_a->Look(2, 4, after2, false) == tc32::TcSprite::Held::SHAPE,
		"Look with refresh=false lets unplaced scaled frames age out and evict");

	// Per-frame eviction cap: 70 expired frames (> EVICT_FRAMES_PER_FRAME = 64) drain across two BeginFrame calls, not one.
	{
		tc32::Tc32File big;
		big.canvas_w = 4; big.canvas_h = 4; big.scale = 4;
		big.frames.resize(70);
		for (auto & fr : big.frames) {
			fr.w = 16; fr.h = 16; fr.flags = tc32::FF_PRESENT;
			fr.rgba.assign(16u * 16u * 4u, 255u);
		}
		std::vector<uint8_t> const big_bytes = big.Serialize();
		std::string const big_path = write_tc("CACHETESTBIG.TC32", big_bytes);
		loose["CACHETESTBIG.TC32"] = { big_path, big_bytes };
		Shape shp_big = { { 0, 4, 4, 70 } };
		registry.OnShpRetrieved("CACHETESTBIG.SHP", &shp_big);
		tc32::TcSprite const * const sp_big = registry.Find(&shp_big);
		tc32::TcSprite::SetBudgetForTests(1u);
		for (int i = 0; i < 70; ++i) sp_big->GetFrameScaled(i, 4);
		for (uint64_t step = 0; step < CacheBudget::PROTECT_FRAMES; ++step) tc32::TcSprite::BeginFrame();
		int64_t const before_drain = MemStats::Ram[MemStats::SPRITE_SCALED].load();
		tc32::TcSprite::BeginFrame();
		int64_t const after_one = MemStats::Ram[MemStats::SPRITE_SCALED].load();
		tc32::TcSprite::BeginFrame();
		int64_t const after_two = MemStats::Ram[MemStats::SPRITE_SCALED].load();
		Check(before_drain > after_one && after_one > 0 && after_two == 0,
			"BeginFrame caps per-frame evictions and finishes draining on the next frame");
	}

	// Sign 2x stand-in budget & eviction: AskSign2x builds 2x on side threads only, enforces its own RAM cap, and evicts after idle frames.
	{
		tc32::TcSprite::SetBudgetForTests(64u * mib);
		size_t const one_2x_bytes = 32u * 32u * sizeof(tc32::TcTexel);
		tc32::TcSprite::SetSignBudgetForTests(one_2x_bytes + one_2x_bytes / 2u);
		Check(sp_b->AskSign2x(0), "AskSign2x queues frame 0 at 2x on side threads");
		tc32::TcFrameRT const * f2_0 = nullptr;
		for (int w = 0; w < 500 && sp_b->Look(0, 2, f2_0, false) != tc32::TcSprite::Held::TEXELS; ++w) {
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		Check(f2_0 != nullptr && f2_0->present && f2_0->w == 32 && f2_0->h == 32
			&& tc32::TcSprite::SignStandInBytes() >= one_2x_bytes,
			"AskSign2x builds 2x frame asynchronously and tracks SignStandInBytes");
		// While frame 0 is fresh (<= 2 frames old), frame 1 would exceed the 1.5-frame stand-in budget and is refused.
		Check(!sp_b->AskSign2x(1), "AskSign2x enforces sign stand-in RAM cap against fresh frames");
		// Advance 3 frames: frame 0 is now reclaimable, so AskSign2x(1) reclaims frame 0 and builds frame 1.
		for (int step = 0; step < 3; ++step) tc32::TcSprite::BeginFrame();
		Check(sp_b->AskSign2x(1), "AskSign2x reclaims older stand-in frame to admit active frame within cap");
		tc32::TcFrameRT const * f2_1 = nullptr;
		for (int w = 0; w < 500 && sp_b->Look(1, 2, f2_1, false) != tc32::TcSprite::Held::TEXELS; ++w) {
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		Check(f2_1 != nullptr && f2_1->present && sp_b->Look(0, 2, f2_0, false) == tc32::TcSprite::Held::SHAPE
			&& tc32::TcSprite::SignStandInBytes() <= one_2x_bytes + one_2x_bytes / 2u,
			"reclaimed sign stand-in keeps its frame address while active frame builds within cap");
		sp_b->NoteUploaded(1, 2);
		tc32::TcSprite::ClearOnPage();
		// After SIGN_STANDIN_IDLE_FRAMES idle frames, BeginFrame evicts temporary sign stand-in RAM even when scaled budget is huge.
		for (uint64_t step = 0; step <= CacheBudget::SIGN_STANDIN_IDLE_FRAMES + 1u; ++step) {
			tc32::TcSprite::BeginFrame();
		}
		Check(tc32::TcSprite::SignStandInBytes() == 0u && sp_b->Look(1, 2, f2_1, false) == tc32::TcSprite::Held::SHAPE,
			"BeginFrame evicts idle sign 2x stand-in frames independently of the main scaled budget");
	}

	// Resetting clears all MemStats counters back to zero.
	registry.ResetForTests();
	Check(MemStats::Ram[MemStats::SPRITE_FILES].load() == 0
		&& MemStats::Ram[MemStats::SPRITE_SCALED].load() == 0
		&& MemStats::Ram[MemStats::SPRITE_PLAIN].load() == 0,
		"ResetForTests returns SPRITE_FILES, SPRITE_SCALED, and SPRITE_PLAIN to 0");

	std::error_code error;
	fs::remove_all(folder, error);
}

void Test_Read_Policy_And_Shadow_Only()
{
	using namespace tc32;
	namespace fs = std::filesystem;

	// 1. TerrainReadMode: 3D-covered plant is ShadowOnly; every fallback returns Full; monolith is Skip unless hurt/burning/crumbling.
	TerrainReadFacts tree;
	tree.gpu_mesh_available = true;
	tree.has_tree_mesh = true;
	Check(TerrainReadMode(tree) == ReadMode::ShadowOnly, "3D tree normally reads shadow frames only");

	TerrainReadFacts f = tree; f.is_on_fire = true;
	Check(TerrainReadMode(f) == ReadMode::Full, "burning 3D tree needs Full body for flames");
	f = tree; f.is_crumbling = true;
	Check(TerrainReadMode(f) == ReadMode::Full, "crumbling 3D tree needs Full body");
	f = tree; f.is_signal = true;
	Check(TerrainReadMode(f) == ReadMode::Full, "traffic signal always reads Full body");
	f = tree; f.is_ghost = true;
	Check(TerrainReadMode(f) == ReadMode::Full, "placement ghost reads Full body");
	f = tree; f.mesh_room_low = true;
	Check(TerrainReadMode(f) == ReadMode::Full, "low GPU mesh room falls back to Full body");
	f = tree; f.is_editor = true;
	Check(TerrainReadMode(f) == ReadMode::Full, "map editor always reads Full body");
	f = tree; f.gpu_mesh_available = false;
	Check(TerrainReadMode(f) == ReadMode::Full, "no GPU meshes always reads Full body");

	TerrainReadFacts plain_prop;
	plain_prop.gpu_mesh_available = true;
	Check(TerrainReadMode(plain_prop) == ReadMode::Full, "terrain prop without 3D model reads Full body");

	TerrainReadFacts mono;
	mono.gpu_mesh_available = true;
	mono.is_large_crystal = true;
	Check(TerrainReadMode(mono) == ReadMode::Skip, "healthy Tiberium3D monolith skips sprite completely");
	f = mono; f.is_damaged_monolith = true;
	Check(TerrainReadMode(f) == ReadMode::Full, "damaged monolith falls back to Full body");
	f = mono; f.is_crumbling = true;
	Check(TerrainReadMode(f) == ReadMode::Full, "crumbling monolith falls back to Full body");
	f = mono; f.is_on_fire = true;
	Check(TerrainReadMode(f) == ReadMode::Full, "burning monolith falls back to Full body");

	// 2. OverlayReadMode & AnimReadMode
	Check(OverlayReadMode({ true, true, false, false }) == ReadMode::Skip, "3D bridge overlay skips sprite");
	Check(OverlayReadMode({ true, false, true, false }) == ReadMode::Skip, "3D tiberium overlay skips sprite");
	Check(OverlayReadMode({ true, false, false, false }) == ReadMode::Full, "ordinary overlay reads Full");
	Check(OverlayReadMode({ false, true, true, false }) == ReadMode::Full, "no GPU meshes reads bridge/tib overlays Full");
	Check(OverlayReadMode({ true, true, false, true }) == ReadMode::Full, "map editor reads bridge overlays Full");

	Check(AnimReadMode({ true, true, true, false, false }) == ReadMode::Skip, "3D-hidden building anim skips sprite");
	Check(AnimReadMode({ true, true, false, false, false }) == ReadMode::Full, "visible building anim reads Full");
	Check(AnimReadMode({ true, false, true, false, false }) == ReadMode::Full, "non-building effect reads Full");
	Check(AnimReadMode({ true, false, false, true, false }) == ReadMode::Skip, "Tiberium3D large crystal anim skips sprite");
	Check(AnimReadMode({ false, true, true, true, false }) == ReadMode::Full, "no GPU meshes reads all anims Full");

	// 3. FrameRange, SignPanelListFrame, and BridgeWreckHas3D
	int a = -1, b = -1;
	FrameRange(FRAME_ALL, 6, a, b);
	Check(a == 0 && b == 6, "FRAME_ALL covers all frames");
	FrameRange(FRAME_1X_ONLY, 6, a, b);
	Check(a == 0 && b == 6, "FRAME_1X_ONLY covers all frames");
	FrameRange(FRAME_SHADOWS_ONLY, 6, a, b);
	Check(a == 3 && b == 6, "FRAME_SHADOWS_ONLY covers second half only");
	FrameRange(FRAME_SHADOWS_ONLY, 1, a, b);
	Check(a == 0 && b == 0, "FRAME_SHADOWS_ONLY with 1 frame produces empty range");
	FrameRange(2, 6, a, b);
	Check(a == 2 && b == 3, "explicit frame index covers single frame");
	FrameRange(9, 6, a, b);
	Check(a == 0 && b == 0, "out-of-range frame produces empty range");

	Check(SignPanelListFrame(true, false, true, true, true, true) == FRAME_1X_ONLY, "sign panel with sheet lists 1x-only");
	Check(SignPanelListFrame(true, true, true, true, true, true) == FRAME_ALL, "sign panel in editor lists full");
	Check(SignPanelListFrame(true, false, true, true, true, false) == FRAME_ALL, "sign panel refused/no-room by sheet lists full");
	Check(SignPanelListFrame(true, false, true, true, false, true) == FRAME_ALL, "sign panel on 2D building lists full");
	Check(SignPanelListFrame(true, false, true, false, true, true) == FRAME_ALL, "non-panel building anim lists full");

	Check(BridgeWreckHas3D(true, true, false, "", false) && BridgeWreckHas3D(true, true, false, "_W", false)
		&& BridgeWreckHas3D(true, true, false, "_PNW", false) && BridgeWreckHas3D(true, true, false, "_TKY", false),
		"3D wide/narrow bridge models cover collapse in Tem/Snow/PNW/Tokyo");
	Check(!BridgeWreckHas3D(true, true, false, "_BAD", false) && !BridgeWreckHas3D(true, true, true, "_TKY", false)
		&& !BridgeWreckHas3D(false, true, false, "_TKY", false) && !BridgeWreckHas3D(true, false, false, "_TKY", false),
		"2D bridge wrecks stay preloaded without 3D models or in editor");
	Check(BridgeWreckHas3D(true, true, false, "_PNW", true) && BridgeWreckHas3D(true, true, false, "_TKY", true)
		&& !BridgeWreckHas3D(true, true, false, "", true) && !BridgeWreckHas3D(true, true, false, "_W", true),
		"3D suspension models cover collapse in PNW and Tokyo only");

	// ViewJumped & ShouldReleaseModelOnTheaterChange
	Check(!ViewJumped(false, 0, 0, 5000, 5000, 800, 600) && !ViewJumped(true, 100, 100, 5000, 5000, 0, 600),
		"ViewJumped ignores first frame and invalid viewport size");
	Check(!ViewJumped(true, 1000, 1000, 1400, 1300, 800, 600) && !ViewJumped(true, 1000, 1000, 600, 700, 800, 600),
		"ViewJumped treats pans up to half a screen as smooth");
	Check(ViewJumped(true, 1000, 1000, 1401, 1000, 800, 600) && ViewJumped(true, 1000, 1000, 1000, 699, 800, 600),
		"ViewJumped fires when shown centre moves more than half a screen in X or Y");
	Check(ShouldReleaseModelOnTheaterChange(true, 99u, 100u, false)
		&& !ShouldReleaseModelOnTheaterChange(false, 99u, 100u, false)
		&& !ShouldReleaseModelOnTheaterChange(true, 100u, 100u, false)
		&& !ShouldReleaseModelOnTheaterChange(true, 99u, 100u, true),
		"ShouldReleaseModelOnTheaterChange frees only valid unqueued models older than preload mark");

	// 4. End-to-end SetShadowOnly & SetNoSourceCache on disk:
	//    shadow-only keeps 0 SourceCache bytes, prebuilds frame 0 (plant glow) + shadow n/2 even when hint < 0,
	//    leaves other body frames unbuilt, and decodes body on demand from disk for fallbacks.
	fs::path const folder = fs::temp_directory_path() / "opents_hdpictures_shadow_only";
	fs::create_directories(folder);
	Tc32File tc;
	tc.canvas_w = 16; tc.canvas_h = 16; tc.scale = 2; tc.flags = FL_SHADOW_HALF;
	std::strcpy(tc.palette_name, "UNITTKY.PAL");
	tc.frames.resize(4);
	// Frames 0, 1: body (32x32 RGBA, red=200); frames 2, 3: shadow (32x32 alpha=128)
	for (int idx = 0; idx < 2; ++idx) {
		tc.frames[size_t(idx)].w = 32; tc.frames[size_t(idx)].h = 32; tc.frames[size_t(idx)].flags = FF_PRESENT;
		tc.frames[size_t(idx)].rgba.assign(32u * 32u * 4u, 200u);
		tc.frames[size_t(idx + 2)].w = 32; tc.frames[size_t(idx + 2)].h = 32; tc.frames[size_t(idx + 2)].flags = FF_PRESENT | FF_SHADOW;
		tc.frames[size_t(idx + 2)].alpha.assign(32u * 32u, 128u);
	}
	std::vector<uint8_t> const raw = tc.Serialize();
	std::string const path = (folder / "TREE01.TKY.TC32").string();
	std::string const path_b = (folder / "TREE01~B.TKY.TC32").string();
	std::ofstream(path, std::ios::binary).write(reinterpret_cast<char const *>(raw.data()), std::streamsize(raw.size()));
	std::ofstream(path_b, std::ios::binary).write(reinterpret_cast<char const *>(raw.data()), std::streamsize(raw.size()));

	TcRegistry & reg = Fresh();
	static std::string s_path, s_path_b;
	static std::vector<uint8_t> s_raw;
	s_path = path;
	s_path_b = path_b;
	s_raw = raw;
	reg.SetTheaters({ { "TKY" } });
	reg.SetReader(nullptr, [](char const * name, std::vector<uint8_t> & out) {
		if (std::string(name) == "SPRITES\\TREE01.TKY.TC32") {
			TcRegistry::Instance().SetSourcePath(s_path);
			out = s_raw;
			return true;
		}
		if (std::string(name) == "SPRITES\\TREE01~B.TKY.TC32") {
			TcRegistry::Instance().SetSourcePath(s_path_b);
			out = s_raw;
			return true;
		}
		return false;
	});
	reg.SetLocator([](char const * name, std::string & out) {
		if (std::string(name) == "SPRITES\\TREE01.TKY.TC32") { out = s_path; return true; }
		if (std::string(name) == "SPRITES\\TREE01~B.TKY.TC32") { out = s_path_b; return true; }
		return false;
	});

	Shape tree_shp = { { 0, 16, 16, 4 } };
	reg.OnShpRetrieved("TREE01.TKY", &tree_shp, { .theater = 0, .hd = true, .read_now = false });
	reg.SetShadowOnly(&tree_shp, true);
	// Read-ahead with frame_hint=-1: must prebuild frame 0 (plant glow) + shadow n/2 (frame 2) on form 0,
	// shadow n/2 ONLY (not frame 0) on form ~B, leave body frame 1 unbuilt, and keep 0 bytes in SourceCache!
	Check(reg.FindForDraw(&tree_shp, true, 0, 0, -1) == nullptr && reg.IsPending(&tree_shp),
		"shadow-only tree queues async read-ahead on load");
	for (int step = 0; step < 200 && reg.IsReading(); ++step) {
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
		reg.PollAsync();
	}
	reg.PollAsync();
	TcSprite const * const sp = reg.FindForDraw(&tree_shp, true, 0, 0, -1);
	TcSprite const * const sp_b = reg.FindForDraw(&tree_shp, true, 0, 1, -1);
	TcFrameRT const * f0 = nullptr;
	TcFrameRT const * f1 = nullptr;
	TcFrameRT const * f2 = nullptr;
	TcFrameRT const * fb0 = nullptr;
	TcFrameRT const * fb2 = nullptr;
	Check(sp != nullptr && sp_b != nullptr && sp_b != sp
		&& MemStats::Ram[MemStats::SPRITE_FILES].load() == 0
		&& sp->Look(0, 1, f0) == TcSprite::Held::TEXELS && f0 != nullptr && !f0->shadow
		&& sp->Look(1, 1, f1) == TcSprite::Held::NO
		&& sp->Look(2, 1, f2) == TcSprite::Held::TEXELS && f2 != nullptr && f2->shadow
		&& sp_b->Look(0, 1, fb0) == TcSprite::Held::NO
		&& sp_b->Look(2, 1, fb2) == TcSprite::Held::TEXELS && fb2 != nullptr && fb2->shadow,
		"shadow-only read-ahead prebuilds form 0 body0+shadow and form ~B shadow with 0 SourceCache bytes");

	// Shadow at 2x builds from disk via offsets without putting raw bytes in SourceCache.
	int got_s2 = 0;
	TcFrameRT const * const s2 = sp->GetFrameScaled(2, 2, &got_s2);
	Check(s2 != nullptr && s2->present && s2->shadow && got_s2 == 2 && !s2->texels.empty() && s2->texels[0].a == 128
		&& MemStats::Ram[MemStats::SPRITE_FILES].load() == 0,
		"shadow-only 2x shadow frame builds accurately from disk with 0 SourceCache bytes");

	// Fallback: body frame 1 still decodes accurately on demand from disk via offsets (burning/ghost/editor/room-low).
	TcFrameRT const * const body1 = sp->GetFrame(1);
	int got_b2 = 0;
	TcFrameRT const * const body2 = sp->GetFrameScaled(1, 2, &got_b2);
	Check(body1 != nullptr && body1->present && !body1->shadow && body1->texels[0].r == 200
		&& body2 != nullptr && body2->present && !body2->shadow && got_b2 == 2 && body2->texels[0].r == 200,
		"shadow-only fallback decodes body frames cleanly on demand from disk");

	// SetNoSourceCache & ReadAheadHd keep build-ups and unplaced files out of SourceCache.
	TcRegistry & reg2 = Fresh();
	reg2.SetTheaters({ { "TKY" } });
	reg2.SetReader(nullptr, [](char const * name, std::vector<uint8_t> & out) {
		if (std::string(name) != "SPRITES\\TREE01.TKY.TC32") return false;
		TcRegistry::Instance().SetSourcePath(s_path);
		out = s_raw;
		return true;
	});
	reg2.SetLocator([](char const * name, std::string & out) {
		if (std::string(name) == "SPRITES\\GAPOWRMK.TC32") { out = s_path; return true; }
		return false;
	});
	Check(reg2.ReadAheadHd("GAPOWRMK.SHP", 0), "ReadAheadHd queues build-up read");
	for (int step = 0; step < 200 && reg2.IsReading(); ++step) {
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
		reg2.PollAsync();
	}
	reg2.PollAsync();
	Check(MemStats::Ram[MemStats::SPRITE_FILES].load() == 0,
		"ReadAheadHd (build-ups) keeps 0 bytes in SourceCache");
	reg2.OnShpRetrieved("TREE01.TKY", &tree_shp, { .theater = 0, .hd = true, .read_now = true });
	Check(MemStats::Ram[MemStats::SPRITE_FILES].load() == int64_t(raw.size()),
		"normal load caches raw file in SourceCache");
	reg2.SetNoSourceCache(&tree_shp, true);
	Check(MemStats::Ram[MemStats::SPRITE_FILES].load() == 0,
		"SetNoSourceCache(true) immediately evicts already-cached file from SourceCache");

	reg2.ResetForTests();
	std::error_code err;
	fs::remove_all(folder, err);
}

}


int main()
{
	Test_Registry();
	Test_Read_Ahead();
	Test_Frames();
	Test_Cache_Budget_And_Eviction();
	Test_Read_Policy_And_Shadow_Only();
	std::printf("%s\n", Failures == 0 ? "All HD picture tests passed." : "HD picture tests FAILED.");
	return Failures == 0 ? 0 : 1;
}
