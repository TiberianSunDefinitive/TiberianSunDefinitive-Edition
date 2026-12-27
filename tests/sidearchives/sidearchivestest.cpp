/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Regression coverage for #284: MixFileClass::Is_Valid() hardening against corrupt/truncated
// mix headers, MixFileClass::Contains_Cached_Pointer() range checks, and stage-then-commit
// preservation of existing side archives when a present replacement archive fails validation.

#include "always.h"
#include "_mixfile.h"
#include "crc.h"
#include "mixfile.h"
#include "pk.h"
#include "random.h"
#include "rndstraw.h"
#include "tc_engine_glue.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

// Symbols expected by MixFileClass / RandomStraw
PKey FastKey;
RandomStraw CryptRandom;
MFCD * IsometricTheaterData = NULL;

void Call_Back(void)
{
}

void Tc32_On_Shp_Retrieved(char const *, void const *)
{
}

Random3Class::Random3Class(unsigned seed1, unsigned seed2) :
	Seed(static_cast<int>(seed1 ^ seed2)),
	Index(0)
{
}

int Random3Class::operator()(void)
{
	Seed = Seed * 1103515245 + 12345;
	Index++;
	return(Seed);
}

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

struct MixInputEntry {
	std::string Name;
	std::vector<uint8_t> Data;
};

int Compute_Mix_CRC(std::string upper_name)
{
	for (char & c : upper_name) {
		if (c >= 'a' && c <= 'z') {
			c = static_cast<char>(c - 'a' + 'A');
		}
	}
	return(CRCEngine()(upper_name.c_str(), upper_name.size()));
}

bool Write_Valid_Mix(std::string const & path, std::vector<MixInputEntry> const & entries, bool truncate_body = false)
{
	struct Record {
		int Crc;
		int Offset;
		int Size;
		std::vector<uint8_t> Data;
	};
	std::vector<Record> records;
	records.reserve(entries.size());
	for (auto const & e : entries) {
		records.push_back(Record{Compute_Mix_CRC(e.Name), 0, static_cast<int>(e.Data.size()), e.Data});
	}
	std::sort(records.begin(), records.end(), [](Record const & a, Record const & b) {
		return(a.Crc < b.Crc);
	});

	int offset = 0;
	for (auto & r : records) {
		r.Offset = offset;
		offset += r.Size;
	}

	FILE * f = std::fopen(path.c_str(), "wb");
	if (f == nullptr) {
		return(false);
	}

	uint32_t const flags = 0;
	std::fwrite(&flags, sizeof(flags), 1, f);

	int16_t const count = static_cast<int16_t>(records.size());
	int32_t const total_size = offset;
	std::fwrite(&count, sizeof(count), 1, f);
	std::fwrite(&total_size, sizeof(total_size), 1, f);

	for (auto const & r : records) {
		int32_t fields[3] = { r.Crc, r.Offset, r.Size };
		std::fwrite(fields, sizeof(fields), 1, f);
	}

	for (size_t i = 0; i < records.size(); ++i) {
		size_t to_write = records[i].Data.size();
		if (truncate_body && i == records.size() - 1 && to_write > 2) {
			to_write -= 2;
		}
		if (to_write > 0) {
			std::fwrite(records[i].Data.data(), 1, to_write, f);
		}
	}

	std::fclose(f);
	return(true);
}

bool Write_Raw_Bytes(std::string const & path, std::vector<uint8_t> const & bytes)
{
	FILE * f = std::fopen(path.c_str(), "wb");
	if (f == nullptr) {
		return(false);
	}
	if (!bytes.empty()) {
		std::fwrite(bytes.data(), 1, bytes.size(), f);
	}
	std::fclose(f);
	return(true);
}

} // namespace

int main(void)
{
	namespace fs = std::filesystem;
	fs::path const temp_dir = fs::temp_directory_path() / ("opents_sidearchives_" + std::to_string(GetCurrentProcessId()));
	std::error_code ec;
	fs::remove_all(temp_dir, ec);
	fs::create_directories(temp_dir, ec);

	wchar_t prev_cwd[MAX_PATH] = {};
	GetCurrentDirectoryW(MAX_PATH, prev_cwd);
	SetCurrentDirectoryW(temp_dir.c_str());

	std::vector<uint8_t> payload_a = { 'A', 'L', 'P', 'H', 'A', '_', 'O', 'K' };
	std::vector<uint8_t> payload_b = { 'B', 'E', 'T', 'A', '_', 'O', 'K', '!' };
	Check(Write_Valid_Mix("GOOD1.MIX", { {"ALPHA.DAT", payload_a}, {"BETA.DAT", payload_b} }),
		"wrote synthetic valid MIX GOOD1.MIX");

	/*
	 * Corrupt / negative-count / truncated MIX files must report Is_Valid() == false and stay off List.
	 */
	{
		Write_Raw_Bytes("BAD_TRUNC.MIX", { 0, 0, 0, 0, 5, 0 }); // flags + truncated FileHeader/index
		MixFileClass bad_trunc("BAD_TRUNC.MIX", &FastKey);
		Check(!bad_trunc.Is_Valid(), "truncated MIX header reports Is_Valid() == false");
		Check(!MixFileClass::Free("BAD_TRUNC.MIX"),
			"truncated invalid MIX is not added to MixFileClass::List");

		std::vector<uint8_t> neg_count = { 0, 0, 0, 0, static_cast<uint8_t>(0xFF), static_cast<uint8_t>(0xFF), 16, 0, 0, 0 };
		Write_Raw_Bytes("BAD_NEG.MIX", neg_count);
		MixFileClass bad_neg("BAD_NEG.MIX", &FastKey);
		Check(!bad_neg.Is_Valid(), "negative count MIX header reports Is_Valid() == false");

		// Valid index claiming more entries than bytes remaining in file
		std::vector<uint8_t> truncated_index = { 0, 0, 0, 0, 10, 0, 32, 0, 0, 0, 1, 2, 3, 4 };
		Write_Raw_Bytes("BAD_IDX.MIX", truncated_index);
		MixFileClass bad_idx("BAD_IDX.MIX", &FastKey);
		Check(!bad_idx.Is_Valid(), "MIX with truncated SubBlock index table reports Is_Valid() == false");
	}

	/*
	 * Valid MixFileClass staging + Contains_Cached_Pointer + rollback preservation on corrupt candidate.
	 */
	{
		MixFileClass * active = new MixFileClass("GOOD1.MIX", &FastKey);
		Check(active->Is_Valid(), "valid MIX reports Is_Valid() == true");
		MixFileClass * owner = nullptr;
		Check(MixFileClass::Offset("ALPHA.DAT", nullptr, &owner) && owner == active,
			"valid MIX is registered in MixFileClass::List and resolves ALPHA.DAT");

		char stack_buf[16] = {};
		Check(!active->Contains_Cached_Pointer(stack_buf),
			"uncached MixFileClass never claims external pointers");

		Check(active->Cache(), "valid MIX caches into memory cleanly");

		void const * ptr_alpha = MixFileClass::Retrieve("ALPHA.DAT");
		Check(ptr_alpha != nullptr && std::memcmp(ptr_alpha, payload_a.data(), payload_a.size()) == 0,
			"cached Retrieve returns valid payload bytes");
		Check(active->Contains_Cached_Pointer(ptr_alpha),
			"Contains_Cached_Pointer detects pointers inside cached MixFileClass data block");
		Check(!active->Contains_Cached_Pointer(stack_buf),
			"Contains_Cached_Pointer rejects pointers outside cached block");

		// Simulate stage-then-commit failing on a truncated body candidate
		Write_Valid_Mix("CORRUPT_CANDIDATE.MIX", { {"GAMMA.DAT", payload_a} }, true);
		MixFileClass * staged = new MixFileClass("CORRUPT_CANDIDATE.MIX", &FastKey);
		bool staged_ok = staged->Is_Valid() && staged->Cache();
		Check(!staged_ok, "truncated candidate MIX fails Cache() during staging");
		if (!staged_ok) {
			delete staged;
			staged = nullptr;
		}
		owner = nullptr;
		Check(MixFileClass::Offset("ALPHA.DAT", nullptr, &owner) && owner == active &&
			MixFileClass::Retrieve("ALPHA.DAT") == ptr_alpha,
			"failed staging preserves existing active cached MIX and pointers intact");

		delete active;
		owner = nullptr;
		Check(!MixFileClass::Offset("ALPHA.DAT", nullptr, &owner),
			"deleting MixFileClass removes it cleanly from List");
	}

	SetCurrentDirectoryW(prev_cwd);
	fs::remove_all(temp_dir, ec);

	std::printf("\n%s\n", Failures == 0 ? "PASSED" : "FAILED");
	return(Failures == 0 ? 0 : 1);
}
