/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "mapfix.h"

#include <lzo/lzo1x.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

int B64_Val(unsigned char c)
{
	if (c >= 'A' && c <= 'Z') return c - 'A';
	if (c >= 'a' && c <= 'z') return c - 'a' + 26;
	if (c >= '0' && c <= '9') return c - '0' + 52;
	if (c == '+') return 62;
	if (c == '/') return 63;
	return -1;
}

std::vector<uint8_t> B64_Decode(std::string const & s)
{
	std::vector<uint8_t> out;
	int val = 0;
	int valb = -8;
	for (unsigned char c : s) {
		if (c == '=') break;
		int const d = B64_Val(c);
		if (d < 0) continue;
		val = (val << 6) + d;
		valb += 6;
		if (valb >= 0) {
			out.push_back(uint8_t((val >> valb) & 0xFF));
			valb -= 8;
		}
	}
	return out;
}

#pragma pack(push, 1)
struct IsoCellRecord
{
	int16_t X;
	int16_t Y;
	int32_t ITType;
	uint8_t SubTile;
	uint8_t Height;
	uint8_t Ice;
};
#pragma pack(pop)

bool Is_Target_Basin_Cell(int x, int y)
{
	if (x < 27 || x > 40 || y < 93 || y > 108 || x + y < 130) {
		return false;
	}
	bool const outer_foot = (y == 106 && x >= 40) || (y == 107 && x >= 39) || (y == 108 && x >= 38);
	return !outer_foot;
}

void Test_Basic_Applies(void)
{
	Check(MapFix::Map_Matches("SEISMIC.MAP", "Maps\\Standards\\seismic.map"),
		"Map_Matches matches case-insensitive basename inside path");
	Check(!MapFix::Map_Matches("SEISMIC.MAP", "SEISMIC2.MAP"),
		"Map_Matches rejects different filename");

	bool all_non_empty = true;
	bool all_changed = true;
	for (auto const & e : MapFix::Entries) {
		all_non_empty = all_non_empty && e.Map && e.Section && e.Key && e.Stock && e.Fixed;
		all_changed = all_changed && std::strcmp(e.Stock, e.Fixed) != 0;
		if (std::strcmp(e.Map, "SEISMIC.MAP") == 0) {
			all_changed = all_changed && std::strlen(e.Stock) == std::strlen(e.Fixed);
		}
	}
	Check(all_non_empty && all_changed, "all MapFix entries are non-null, non-noop, and preserve SEISMIC line widths");

	bool applied_first = false;
	for (auto const & e : MapFix::Entries) {
		if (std::strcmp(e.Map, "SEISMIC.MAP") == 0) {
			applied_first = MapFix::Applies(e, "seismic.map", "isomappack5", e.Key, e.Stock);
			Check(applied_first, "Applies matches stock SEISMIC.MAP IsoMapPack5 line case-insensitively");
			Check(!MapFix::Applies(e, "seismic.map", "IsoMapPack5", e.Key, e.Fixed),
				"Applies leaves already-modified SEISMIC.MAP line untouched");
			break;
		}
	}
}

void Test_Seismic_IsoMapPack5_Decompression(void)
{
	Check(lzo_init() == LZO_E_OK, "LZO initializes");
	std::string stock_b64;
	std::string fixed_b64;
	int count = 0;
	for (auto const & e : MapFix::Entries) {
		if (std::strcmp(e.Map, "SEISMIC.MAP") == 0 && std::strcmp(e.Section, "IsoMapPack5") == 0) {
			stock_b64 += e.Stock;
			fixed_b64 += e.Fixed;
			++count;
		}
	}
	Check(count == 186, "SEISMIC.MAP patch covers all 186 tail IsoMapPack5 lines (2943..3128)");

	// Line 2943 begins 2942 * 70 * 3 / 4 = 154455 bytes into the stream; LZO block 39 starts at 154484 (offset 29).
	// Wait: the decoded tail starts with the last 2 bytes of line 2942? No, 2942 * 70 = 205940 chars -> 154455 exact!
	std::vector<uint8_t> const stock_bytes = B64_Decode(stock_b64);
	std::vector<uint8_t> const fixed_bytes = B64_Decode(fixed_b64);
	Check(stock_bytes.size() == fixed_bytes.size() && stock_bytes.size() == 164205u - 154455u,
		"recompressed tail preserves exact packed byte length");
	Check(std::memcmp(stock_bytes.data(), fixed_bytes.data(), 29) == 0,
		"bytes preceding block 39 (tail of block 38) are untouched");

	auto decode_three_blocks = [](std::vector<uint8_t> const & buf, std::vector<uint8_t> & out_raw) {
		size_t pos = 29;
		int blks = 0;
		while (pos + 4 <= buf.size()) {
			uint16_t const comp = uint16_t(buf[pos]) | (uint16_t(buf[pos + 1]) << 8);
			uint16_t const uncomp = uint16_t(buf[pos + 2]) | (uint16_t(buf[pos + 3]) << 8);
			if (pos + 4 + comp > buf.size()) return -1;
			std::vector<uint8_t> out(uncomp);
			lzo_uint out_len = out.size();
			if (lzo1x_decompress_safe(&buf[pos + 4], comp, out.data(), &out_len, nullptr) != LZO_E_OK || out_len != uncomp) {
				return -2;
			}
			out_raw.insert(out_raw.end(), out.begin(), out.end());
			pos += 4 + comp;
			++blks;
		}
		return (pos == buf.size()) ? blks : -3;
	};

	std::vector<uint8_t> stock_raw;
	std::vector<uint8_t> fixed_raw;
	Check(decode_three_blocks(stock_bytes, stock_raw) == 3 && decode_three_blocks(fixed_bytes, fixed_raw) == 3,
		"blocks 39..41 decompress cleanly with lzo1x_decompress_safe");

	// Fixed block 41 keeps all stock prefix records and inserts 136 11-byte records right before the 4-byte CELL_NONE tail.
	size_t const added = 136u * 11u;
	Check(fixed_raw.size() == stock_raw.size() + added, "fixed blocks add exact 136 cell records (1496 bytes)");
	Check(std::memcmp(stock_raw.data(), fixed_raw.data(), stock_raw.size() - 4) == 0,
		"stock records up to CELL_NONE are preserved verbatim");
	Check(std::memcmp(stock_raw.data() + stock_raw.size() - 4, fixed_raw.data() + fixed_raw.size() - 4, 4) == 0,
		"stock 4-byte trailer preserved at end of block 41");

	int16_t term_x = -1, term_y = -1;
	std::memcpy(&term_x, fixed_raw.data() + fixed_raw.size() - 4, 2);
	std::memcpy(&term_y, fixed_raw.data() + fixed_raw.size() - 2, 2);
	Check(term_x == 0 && term_y == 0, "trailing 4 bytes equal stock zero trailer (0, 0)");

	std::set<std::pair<int, int>> seen;
	bool all_basin_height10 = true;
	for (size_t i = 0; i < 136; ++i) {
		IsoCellRecord rec;
		std::memcpy(&rec, fixed_raw.data() + (stock_raw.size() - 4) + i * 11u, sizeof(rec));
		if (!Is_Target_Basin_Cell(rec.X, rec.Y) || rec.Height != 10) {
			all_basin_height10 = false;
		}
		seen.insert({ rec.X, rec.Y });
	}
	Check(all_basin_height10 && seen.size() == 136,
		"all 136 unique upper-basin sunken cells are raised to Height == 10");
}

}	// namespace

int main()
{
	Test_Basic_Applies();
	Test_Seismic_IsoMapPack5_Decompression();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
