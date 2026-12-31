/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "gpufield.h"
#include "motionmap.h"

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
	typedef MotionMap::Look L;
	std::vector<TestMap> const maps = {
		{ "Cliff06~2D.pnw", 3, 1, 35, 71, MotionMap::KIND_HANGS },
		{ "PMOUNT04.PNW", 12, 0, 48, 24, MotionMap::KIND_WHITE_WATER },
		{ "PMOUNT04.PNW", 12, 1, 48, 60, 9 },
		{ "PMOUNT04.PNW", 13, 1, 48, 60, 0xEE },
	};
	std::vector<uint8_t> const file = File_Of(maps);
	MotionMap::Pack pack;
	Check(pack.Load(file) && pack.Count() == 4, "a good file is taken");

	int const hangs = pack.Find("CLIFF06~2D.PNW", 3, 1, 35, 71);
	int const fall = pack.Find("PMOUNT04.PNW", 12, 0, 48, 24);
	Check(hangs >= 0 && fall >= 0 && hangs != fall, "a picture finds its map by name, slot and part");
	Check(pack.Find("CLIFF06.PNW", 3, 1, 35, 71) < 0 && pack.Find("CLIFF06~2D.PNW", 2, 1, 35, 71) < 0 && pack.Find("CLIFF06~2D.PNW", 3, 0, 35, 71) < 0,
		"another picture finds none");
	Check(pack.Find("CLIFF06~2D.PNW", 3, 1, 36, 71) < 0, "a map of another size is not used");

	for (int density = 4; density > 0; density /= 2) {
		size_t const stride = size_t(35 * density) * 4u;
		std::vector<uint8_t> to(stride * size_t(MotionMap::Rows(71) * density) + 64u, 7);
		Check(pack.Unpack(hangs, density, Unpack, to.data(), stride) == MotionMap::KIND_HANGS && to[2] == MotionMap::KIND_HANGS, "a map is unpacked and tells its kind");
		int const w = std::max(35 * density / 2, 1);
		int const h = std::max(71 * density / 2, 1);
		Check(to[size_t(h - 1) * stride + size_t(w - 1) * 4u] == 200 && to[size_t(w) * 4u] == 7 && (h % density != 0 || to[size_t(h) * stride] == 7), "it has half the size of its picture");
		bool clean = true;
		for (size_t i = to.size() - 64u; i < to.size(); ++i) {
			clean = clean && to[i] == 7;
		}
		Check(clean && h <= MotionMap::Rows(71) * density, "and stays in the rows kept for it");
	}

	std::vector<uint8_t> to(size_t(48 * 4) * 4u * size_t(30 * 4), 7);
	Check(pack.Unpack(pack.Find("PMOUNT04.PNW", 12, 1, 48, 60), 4, Unpack, to.data(), 48u * 16u) == MotionMap::KIND_NONE && to[0] == 7, "a motion that is not known rests");
	Check(pack.Unpack(pack.Find("PMOUNT04.PNW", 13, 1, 48, 60), 4, Unpack, to.data(), 48u * 16u) == MotionMap::KIND_NONE && to[0] == 7, "a broken stream rests");
	Check(pack.Unpack(-1, 4, Unpack, to.data(), 48u * 16u) == MotionMap::KIND_NONE && pack.Unpack(99, 4, Unpack, to.data(), 48u * 16u) == MotionMap::KIND_NONE, "no map, no motion");

	// Files that are none, cut short, or lie about themselves.
	MotionMap::Pack bad;
	Check(!bad.Load({}) && !bad.Load({ 'T', 'H', 'D', 'P' }) && bad.Count() == 0, "an empty file is none");
	for (size_t cut = 0; cut < file.size(); ++cut) {
		Check(!bad.Load(std::vector<uint8_t>(file.begin(), file.begin() + std::ptrdiff_t(cut))) && bad.Count() == 0 && bad.Find("PMOUNT04.PNW", 12, 0, 48, 24) < 0, "a file cut short is refused whole");
	}
	std::vector<uint8_t> wrong = file;
	wrong[4] = 2;
	Check(!bad.Load(wrong), "another version is refused");
	wrong = file;
	wrong[16 + 32 + 3] = 0x7F;
	Check(!bad.Load(wrong), "a map beyond the end is refused");
	wrong = file;
	wrong[16 + 36 + 3] = 0xFF;
	Check(!bad.Load(wrong), "a stream longer than its picture is refused");
	wrong = file;
	wrong[8] = 0xFF;
	wrong[9] = 0xFF;
	wrong[10] = 0xFF;
	Check(!bad.Load(wrong), "a count beyond the limit is refused");
	Check(pack.Load(file) && !pack.Load(wrong) && pack.Count() == 0, "a bad file leaves nothing of the one before");

	// What the instance carries of it.
	for (int kind = 0; kind < MotionMap::KIND_COUNT; ++kind) {
		for (int against = 0; against < 2; ++against) {
			int const motion = MotionMap::Instance_Code(kind, against != 0);
			Check(motion % 8 == kind && (motion > 7) == (against != 0) && motion < GpuField::MOTIONS, "an instance has room for its motion");
		}
	}
	Check(MotionMap::Is_Water(MotionMap::KIND_CREEK) && MotionMap::Is_Water(MotionMap::KIND_SEA_FOAM) && !MotionMap::Is_Water(MotionMap::KIND_HANGS) && !MotionMap::Is_Water(MotionMap::KIND_BREATHES),
		"what lives is not water");

	// The clocks.
	Check(std::fabs(MotionMap::Phase(2.0 * L::WHITE_PERIOD * 1000.0 + 0.25 * L::WHITE_PERIOD, L::WHITE_PERIOD) - 0.25f) < 1.0e-3f, "a period comes round");
	float calm[MotionMap::PARAM_ROWS * 4];
	float storm[MotionMap::PARAM_ROWS * 4];
	MotionMap::Fill_Params(86400.0, 0.0f, calm);
	MotionMap::Fill_Params(86400.0, 7.0f, storm);
	bool inside = true;
	for (int i : { 0, 1, 2, 8, 9, 10, 11 }) {
		inside = inside && calm[i] >= 0.0f && calm[i] < 1.0f;
	}
	Check(inside && calm[3] >= 0.0f && calm[3] < 1024.0f && calm[35] >= 0.0f && calm[35] < 1024.0f, "after a day the clocks are still small numbers");
	Check(calm[12] < storm[12] && storm[12] == L::SWING && calm[12] > 0.0f && calm[13] == storm[13], "wind swings what hangs and leaves breath alone");

	Check(MotionMap::Breath(0.0f) == 0.0f && std::fabs(MotionMap::Breath(L::BREATH_IN) - 1.0f) < 1.0e-5f && MotionMap::Breath(1.0f) < 1.0e-5f, "a breath begins and ends at rest");
	Check(L::BREATH_IN > 0.5f && MotionMap::Breath(0.3f) < MotionMap::Breath(0.4f) && MotionMap::Breath(0.8f) > MotionMap::Breath(0.9f), "it goes in slower than out");

	// Multi-pack shard appending, key override, and rollback on corrupt shard.
	{
		std::vector<uint8_t> const shard = File_Of({
			{ "HWHARF02.PNW", 0, 1, 48, 60, MotionMap::KIND_SEA_FOAM },
			{ "PMOUNT04.PNW", 12, 0, 48, 24, MotionMap::KIND_CREEK },	// Overrides base KIND_WHITE_WATER.
		});
		MotionMap::Pack multi;
		Check(multi.Load(file) && multi.Count() == 4, "multi-pack starts with base pack");
		Check(multi.Append(shard) && multi.Count() == 5, "appending a shard merges new and overriding keys");
		int const from_base = multi.Find("CLIFF06~2D.PNW", 3, 1, 35, 71);
		int const from_shard = multi.Find("HWHARF02.PNW", 0, 1, 48, 60);
		int const overridden = multi.Find("PMOUNT04.PNW", 12, 0, 48, 24);
		std::vector<uint8_t> buf(size_t(48 * 4) * 4u * size_t(MotionMap::Rows(71) * 4), 7);
		Check(from_base >= 0 && from_shard >= 0 && overridden >= 0
			&& multi.Unpack(from_base, 4, Unpack, buf.data(), 48u * 16u) == MotionMap::KIND_HANGS
			&& multi.Unpack(from_shard, 4, Unpack, buf.data(), 48u * 16u) == MotionMap::KIND_SEA_FOAM
			&& multi.Unpack(overridden, 4, Unpack, buf.data(), 48u * 16u) == MotionMap::KIND_CREEK,
			"base entries, shard entries, and overridden entries all unpack from their own buffers");
		Check(!multi.Append(wrong) && multi.Count() == 5 && multi.Find("HWHARF02.PNW", 0, 1, 48, 60) == from_shard,
			"a damaged shard leaves previously loaded packs intact");
		multi.Clear();
		Check(multi.Count() == 0 && multi.Find("HWHARF02.PNW", 0, 1, 48, 60) < 0, "Clear drops all shards");
	}

	// Oversized sprite light maps (e.g. TKSPIRS.TKY 736x608) require THING_LIGHT_MAX_1X while terrain packs keep 508 cap.
	{
		std::vector<uint8_t> const spire = File_Of({
			{ "TKSPIRS.TKY", 0, 1, 736, 608, 200 },
		});
		MotionMap::Pack terrain_pack;
		Check(!terrain_pack.Load(spire) && terrain_pack.Count() == 0, "default 508px terrain cap still rejects 736x608 entry");
		MotionMap::Pack thing_pack;
		Check(thing_pack.Load(spire, MotionMap::THING_LIGHT_MAX_1X)
			&& thing_pack.Find("TKSPIRS.TKY", 0, 1, 736, 608) == 0,
			"THING_LIGHT_MAX_1X allows 736x608 building light map in glow_things");
		std::vector<uint8_t> const too_big = File_Of({
			{ "HUGE.TKY", 0, 1, 1025, 608, 200 },
		});
		Check(!thing_pack.Append(too_big, MotionMap::THING_LIGHT_MAX_1X) && thing_pack.Count() == 1,
			"THING_LIGHT_MAX_1X still rejects maps exceeding 1024px 1x");
	}

	// Keep_Only compacts buffers down to flagged entries while preserving kept indices and dropping unflagged entries.
	{
		std::vector<uint8_t> const shard = File_Of({
			{ "HWHARF02.PNW", 0, 1, 48, 60, MotionMap::KIND_SEA_FOAM },
			{ "BRIDGE01.PNW", 1, 0, 48, 24, MotionMap::KIND_CREEK },
		});
		MotionMap::Pack compact;
		Check(compact.Load(file) && compact.Append(shard) && compact.Entry_Count() == 6, "compact test loads 6 entries across 2 shards");
		uint64_t const before_bytes = compact.Bytes();
		int const keep_hangs = compact.Find("CLIFF06~2D.PNW", 3, 1, 35, 71);
		int const keep_wharf = compact.Find("HWHARF02.PNW", 0, 1, 48, 60);
		int const drop_fall = compact.Find("PMOUNT04.PNW", 12, 0, 48, 24);
		std::vector<uint8_t> keep(size_t(compact.Entry_Count()), 0u);
		keep[size_t(keep_hangs)] = 1u;
		keep[size_t(keep_wharf)] = 1u;
		compact.Keep_Only(keep);
		std::vector<uint8_t> buf(size_t(48 * 4) * 4u * size_t(MotionMap::Rows(71) * 4), 7);
		Check(compact.Count() == 2 && compact.Bytes() > 0u && compact.Bytes() < before_bytes,
			"Keep_Only drops unused entries and shrinks held buffer bytes");
		Check(compact.Find("CLIFF06~2D.PNW", 3, 1, 35, 71) == keep_hangs
			&& compact.Find("HWHARF02.PNW", 0, 1, 48, 60) == keep_wharf
			&& compact.Find("PMOUNT04.PNW", 12, 0, 48, 24) < 0,
			"Keep_Only preserves kept entry indices and removes dropped keys");
		Check(compact.Unpack(keep_hangs, 4, Unpack, buf.data(), 48u * 16u) == MotionMap::KIND_HANGS
			&& compact.Unpack(keep_wharf, 4, Unpack, buf.data(), 48u * 16u) == MotionMap::KIND_SEA_FOAM
			&& compact.Unpack(drop_fall, 4, Unpack, buf.data(), 48u * 16u) == MotionMap::KIND_NONE,
			"Keep_Only unpacks kept entries cleanly and refuses dropped indices");
		compact.Keep_Only(std::vector<uint8_t>(size_t(compact.Entry_Count()), 0u));
		Check(compact.Count() == 0 && compact.Bytes() == 0u, "Keep_Only with empty mask frees all buffer bytes");
	}

	if (Failures == 0) {
		std::printf("motionmap: all checks passed\n");
	}
	return Failures == 0 ? 0 : 1;
}
