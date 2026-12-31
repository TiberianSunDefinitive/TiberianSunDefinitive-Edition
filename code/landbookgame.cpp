// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"

#include "landbook.h"

#include "_mixfile.h"
#include "_theater.h"
#include "ccfile.h"
#include "globals.h"
#include "mixfile.h"
#include "rawfile.h"
#include "scenario.h"
#include "theatertraits.h"

#include <array>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace LandPlan {

namespace {

std::string Upper_Ascii(std::string_view s)
{
	std::string out(s.size(), '\0');
	for (std::size_t i = 0; i < s.size(); ++i) {
		unsigned char const u = static_cast<unsigned char>(s[i]);
		out[i] = static_cast<char>((u >= 'a' && u <= 'z') ? (u - ('a' - 'A')) : u);
	}
	return out;
}

bool Read_CC_Text(char const * filename, std::string & out)
{
	out.clear();
	CCFileClass file(filename);
	if (!file.Is_Available()) return false;
	int const size = file.Size();
	if (size <= 0) return false;
	out.resize(static_cast<std::size_t>(size));
	return file.Read(out.data(), size) == size;
}

struct MixStreamCache {
	struct Entry {
		MFCD * Mix = nullptr;
		std::unique_ptr<CCFileClass> Stream;
	};
	std::vector<Entry> Entries;

	CCFileClass * Get_Or_Open(MFCD * mixfile)
	{
		if (mixfile == nullptr) return nullptr;
		for (Entry const & e : Entries) {
			if (e.Mix == mixfile) return e.Stream.get();
		}
		auto opened = std::make_unique<CCFileClass>(mixfile->Filename);
		if (!opened->Open(FileClass::READ)) {
			opened.reset();
		} else if (!opened->Is_Resident()) {
			opened->Bias(0);
		}
		CCFileClass * raw = opened.get();
		Entries.push_back({mixfile, std::move(opened)});
		return raw;
	}
};

void Scan_Loose_Dir(std::string const & dir, std::unordered_map<std::string, std::string> & loose)
{
	if (dir.empty()) return;
	std::error_code ec;
	for (auto const & entry : std::filesystem::directory_iterator(dir, ec)) {
		if (ec || !entry.is_regular_file(ec)) continue;
		std::string const name = Upper_Ascii(entry.path().filename().string());
		loose.emplace(name, entry.path().string());
	}
}

std::unordered_map<std::string, std::string> Collect_Loose_Files()
{
	std::unordered_map<std::string, std::string> loose;
	std::error_code ec;
	std::filesystem::path const cwd = std::filesystem::current_path(ec);
	if (!ec) {
		Scan_Loose_Dir(cwd.string(), loose);
	}
	for (int idx = 0; ; ++idx) {
		char const * const sp = CDFileClass::Search_Path(idx);
		if (sp == nullptr) break;
		Scan_Loose_Dir(sp, loose);
	}
	return loose;
}

void Build_Theater_Book(TheaterType theater, Book & out)
{
	TheaterDataType const & data = Theaters[theater];
	TheaterTraitsType const & traits = Theater_Traits(theater);

	char ini_name[32];
	std::snprintf(ini_name, sizeof(ini_name), "%s.INI", data.Root);
	std::string control_text;
	if (!Read_CC_Text(ini_name, control_text)) {
		out = Book{};
		out.Theatre = data.Name;
		return;
	}

	std::string latgen_text;
	Read_CC_Text("LATGEN.INI", latgen_text);

	TheatreSpec spec;
	spec.Theatre = data.Name;
	spec.Suffix = data.Suffix;
	if (traits.Base != THEATER_NONE) {
		spec.BaseSuffix = Theaters[traits.Base].Suffix;
	}
	spec.MarbleSuffix = traits.MarbleSuffix;

	std::unordered_map<std::string, std::string> const loose = Collect_Loose_Files();
	MixStreamCache streams;

	auto read_file = [&](std::string_view filename, std::vector<unsigned char> & bytes) -> bool {
		bytes.clear();
		if (filename.empty()) return false;
		std::string const upper = Upper_Ascii(filename);

		auto const loose_it = loose.find(upper);
		if (loose_it != loose.end()) {
			RawFileClass raw(loose_it->second.c_str());
			long const size = raw.Size();
			if (size <= 0) return false;
			bytes.resize(static_cast<std::size_t>(size));
			return raw.Read(bytes.data(), size) == size;
		}

		void * pointer = nullptr;
		MFCD * mixfile = nullptr;
		int start = 0;
		int length = 0;
		if (MFCD::Offset(upper.c_str(), &pointer, &mixfile, &start, &length) && length > 0) {
			bytes.resize(static_cast<std::size_t>(length));
			if (pointer != nullptr) {
				std::memcpy(bytes.data(), pointer, static_cast<std::size_t>(length));
				return true;
			}
			CCFileClass * const stream = streams.Get_Or_Open(mixfile);
			if (stream == nullptr) return false;
			stream->Seek(start, SEEK_SET);
			return stream->Read(bytes.data(), length) == length;
		}
		return false;
	};

	Read_Book(spec, control_text, latgen_text, read_file, out);
}

} // namespace

Book const & Game_Book()
{
	static Book const empty;
	static std::array<Book, THEATER_COUNT> books;
	static std::array<bool, THEATER_COUNT> ready{};

	TheaterType theater = (Scen != nullptr) ? Scen->Theater : THEATER_NONE;
	if (theater < THEATER_FIRST || theater >= THEATER_COUNT) {
		theater = LastTheater;
	}
	if (theater < THEATER_FIRST || theater >= THEATER_COUNT) {
		return empty;
	}
	int const idx = static_cast<int>(theater);
	if (!ready[static_cast<std::size_t>(idx)]) {
		Build_Theater_Book(theater, books[static_cast<std::size_t>(idx)]);
		ready[static_cast<std::size_t>(idx)] = true;
	}
	return books[static_cast<std::size_t>(idx)];
}

}
