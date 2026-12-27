/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Exercises the folding that builds the match identity two machines compare at the start of a match.

#include "rulesmatch.h"
#include "shroudart.h"

#include <cstdint>
#include <cstdio>
#include <vector>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


unsigned int Identity(unsigned int rules, unsigned int art, char const * ruleset, char const * mode,
	unsigned int map = 0, char const * tree = "00000000")
{
	unsigned int hash = RulesMatch::Seed;
	hash = RulesMatch::Fold_Text(hash, ruleset);
	hash = RulesMatch::Fold(hash, rules);
	hash = RulesMatch::Fold(hash, art);
	hash = RulesMatch::Fold_Text(hash, mode);
	hash = RulesMatch::Fold(hash, map);
	hash = RulesMatch::Fold_Text(hash, tree);
	return(hash);
}


void Put_U16(std::vector<std::uint8_t> & buf, std::size_t off, std::uint16_t v)
{
	buf[off + 0] = static_cast<std::uint8_t>(v & 0xFFu);
	buf[off + 1] = static_cast<std::uint8_t>((v >> 8) & 0xFFu);
}


void Put_I32(std::vector<std::uint8_t> & buf, std::size_t off, std::int32_t v)
{
	std::uint32_t const u = static_cast<std::uint32_t>(v);
	buf[off + 0] = static_cast<std::uint8_t>(u & 0xFFu);
	buf[off + 1] = static_cast<std::uint8_t>((u >> 8) & 0xFFu);
	buf[off + 2] = static_cast<std::uint8_t>((u >> 16) & 0xFFu);
	buf[off + 3] = static_cast<std::uint8_t>((u >> 24) & 0xFFu);
}


std::vector<std::uint8_t> Make_Test_Shp(std::int16_t width, std::int16_t height, std::int16_t count,
	std::uint8_t fill_base, std::uint16_t frame_flags = 0u)
{
	std::size_t const header_bytes = 8;
	std::size_t const record_bytes = 24;
	std::size_t const table_end = header_bytes + static_cast<std::size_t>(count) * record_bytes;
	std::size_t const frame_pixels = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
	std::vector<std::uint8_t> buf(table_end + static_cast<std::size_t>(count) * frame_pixels, 0);

	Put_U16(buf, 0, 0);
	Put_U16(buf, 2, static_cast<std::uint16_t>(width));
	Put_U16(buf, 4, static_cast<std::uint16_t>(height));
	Put_U16(buf, 6, static_cast<std::uint16_t>(count));

	for (std::int16_t i = 0; i < count; ++i) {
		std::size_t const rec = header_bytes + static_cast<std::size_t>(i) * record_bytes;
		std::size_t const data_off = table_end + static_cast<std::size_t>(i) * frame_pixels;
		Put_U16(buf, rec + 0, 0);
		Put_U16(buf, rec + 2, 0);
		Put_U16(buf, rec + 4, static_cast<std::uint16_t>(width));
		Put_U16(buf, rec + 6, static_cast<std::uint16_t>(height));
		Put_U16(buf, rec + 8, frame_flags);
		Put_I32(buf, rec + 20, static_cast<std::int32_t>(data_off));
		for (std::size_t p = 0; p < frame_pixels; ++p) {
			buf[data_off + p] = static_cast<std::uint8_t>(fill_base + i + p);
		}
	}
	return(buf);
}

}	// namespace


int main(void)
{
	unsigned int base = Identity(0x1234u, 0x5678u, "Definitive", "Standard");

	Check(base == Identity(0x1234u, 0x5678u, "Definitive", "Standard"), "the same parts give the same identity");
	Check(base != Identity(0x1235u, 0x5678u, "Definitive", "Standard"), "one changed rules digest changes it");
	Check(base != Identity(0x1234u, 0x5679u, "Definitive", "Standard"), "one changed art digest changes it");
	Check(base != Identity(0x1234u, 0x5678u, "Classic", "Standard"), "another ruleset changes it");
	Check(base != Identity(0x1234u, 0x5678u, "Definitive", "Horde"), "another mode changes it");
	Check(base != Identity(0x5678u, 0x1234u, "Definitive", "Standard"), "swapped parts change it");
	Check(base != Identity(0x1234u, 0x5678u, "Definitive", "Standard", 0xABCDu), "another map changes it");
	Check(Identity(0x1234u, 0x5678u, "Definitive", "Standard", 0xABCDu) != Identity(0x1234u, 0x5678u, "Definitive", "Standard", 0xABCEu),
		"one changed map digest changes it");
	Check(base != Identity(0x1234u, 0x5678u, "Definitive", "Standard", 0, "1A2B3C4D"), "a modified build differs from a clean one");
	Check(Identity(0x1234u, 0x5678u, "Definitive", "Standard", 0, "1A2B3C4D") != Identity(0x1234u, 0x5678u, "Definitive", "Standard", 0, "1A2B3C4E"),
		"two differently modified builds differ");
	Check(RulesMatch::Fold_Text(RulesMatch::Seed, "Horde") == RulesMatch::Fold_Text(RulesMatch::Seed, "HORDE"),
		"text folds ignore ASCII case");
	Check(RulesMatch::Fold_Text(RulesMatch::Fold_Text(RulesMatch::Seed, "ab"), "c")
			!= RulesMatch::Fold_Text(RulesMatch::Fold_Text(RulesMatch::Seed, "a"), "bc"),
		"adjacent texts cannot trade characters");
	Check(RulesMatch::Fold_Text(RulesMatch::Seed, nullptr) == RulesMatch::Fold_Text(RulesMatch::Seed, ""),
		"a missing text folds as an empty one");

	// ShroudArt shape validation and deterministic digest checks.
	std::vector<std::uint8_t> shroud_a = Make_Test_Shp(60, 30, 16, 0x10);
	std::vector<std::uint8_t> shroud_b = shroud_a;
	shroud_b[8 + 16] = 0xAA;	// Unused[1] padding byte inside frame 0 record.
	unsigned int shroud_dig_a = 0, shroud_dig_b = 0;
	Check(ShroudArt::Validate_Shape_Data(shroud_a.data(), shroud_a.size(), shroud_dig_a),
		"valid uncompressed shroud shape validates");
	Check(ShroudArt::Validate_Shape_Data(shroud_b.data(), shroud_b.size(), shroud_dig_b) && shroud_dig_a == shroud_dig_b,
		"unused padding bytes do not change shroud digest");

	std::vector<std::uint8_t> shroud_pix = shroud_a;
	shroud_pix.back() ^= 0x01;
	unsigned int shroud_dig_pix = 0;
	Check(ShroudArt::Validate_Shape_Data(shroud_pix.data(), shroud_pix.size(), shroud_dig_pix) && shroud_dig_pix != shroud_dig_a,
		"one altered shroud pixel changes shroud digest");

	std::vector<std::uint8_t> fog_a = Make_Test_Shp(60, 30, 16, 0x40);
	unsigned int fog_dig_a = 0;
	Check(ShroudArt::Validate_Shape_Data(fog_a.data(), fog_a.size(), fog_dig_a) && fog_dig_a != shroud_dig_a,
		"fog shape produces distinct digest");
	Check(ShroudArt::Combine_Digests(true, shroud_dig_a, true, fog_dig_a)
			!= ShroudArt::Combine_Digests(true, shroud_dig_pix, true, fog_dig_a),
		"combined digest changes when shroud art differs");
	Check(ShroudArt::Combine_Digests(false, 0, true, fog_dig_a)
			!= ShroudArt::Combine_Digests(true, shroud_dig_a, false, 0),
		"missing shroud differs from missing fog");

	unsigned int bad_dig = 0;
	Check(!ShroudArt::Validate_Shape_Data(nullptr, 0, bad_dig), "null buffer rejected");
	Check(!ShroudArt::Validate_Shape_Data(shroud_a.data(), shroud_a.size() - 1, bad_dig), "truncated pixel payload rejected");
	std::vector<std::uint8_t> bad_rle = Make_Test_Shp(8, 8, 2, 0x10, 0x02);
	Check(!ShroudArt::Validate_Shape_Data(bad_rle.data(), bad_rle.size(), bad_dig), "RLE shroud frame rejected");
	std::vector<std::uint8_t> bad_off = Make_Test_Shp(8, 8, 2, 0x10);
	Put_I32(bad_off, 8 + 20, 4);	// Points inside header.
	Check(!ShroudArt::Validate_Shape_Data(bad_off.data(), bad_off.size(), bad_dig), "frame data offset inside header rejected");

	// The same settings, and the ground two machines built from them.
	unsigned long long const ground = 0x0123456789ABCDEFull;
	Check(RulesMatch::Map_Identity(77, 0) == 77, "a map that is read keeps the digest of its file");
	Check(RulesMatch::Map_Identity(77, ground) == RulesMatch::Map_Identity(77, ground), "the same ground matches");
	Check(RulesMatch::Map_Identity(77, ground) != RulesMatch::Map_Identity(77, 0), "a map that is built does not match one that is read");
	bool caught = true;
	for (int bit = 0; bit < 64; bit++) {
		caught = caught && RulesMatch::Map_Identity(77, ground ^ (1ull << bit)) != RulesMatch::Map_Identity(77, ground);
	}
	Check(caught, "a ground that differs in any one bit of its checksum is refused");
	Check(RulesMatch::Map_Identity(78, ground) != RulesMatch::Map_Identity(77, ground), "the settings still count");

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	return(0);
}
