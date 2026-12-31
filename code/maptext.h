// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace MapText {

struct Entry {
	std::string Key, Value;

	bool operator==(Entry const &) const = default;
};

// The text of a map file. Everything that is not changed stays as it was, byte for byte: comments, order, spacing, line endings, sections
// nobody knows, repeated sections and what follows the digest.
class Document {
public:
	explicit Document(std::string bytes = {});
	std::string const & Bytes() const noexcept;							// The file as it would be written now.

	// What the engine reads (ini.cpp, ccini.cpp): the same names, trimming, comments, repeated keys and repeated sections.
	std::vector<std::string> Sections() const;							// Each name once, in the order of the file.
	bool Has(std::string_view section) const;
	std::vector<Entry> Entries(std::string_view section) const;
	std::optional<std::string> Get(std::string_view section, std::string_view key) const;

	// After each of these the engine reads the new value. The least possible is changed.
	void Set(std::string_view section, std::string_view key, std::string_view value);	// Makes the section and the key if need be.
	bool Rename(std::string_view section, std::string_view key, std::string_view to);	// Keeps its place and its value.
	bool Remove(std::string_view section, std::string_view key);
	bool Remove_Section(std::string_view section);
	void Reorder(std::string_view section, std::vector<std::string> const & keys);		// The keys given, in this order, where the first of them stood.

	// INIClass::Load keeps a line of any length (ini.h:150-152, ini.cpp:163-209); callers using fixed Get_String buffers have their own limits.
	static std::size_t Longest_Line() noexcept;

private:
	static constexpr std::size_t NPOS = static_cast<std::size_t>(-1);

	enum class LineKind : unsigned char { OTHER, HEADER, ENTRY };

	struct Line {
		std::size_t Start = 0;
		std::size_t End = 0;
		std::size_t KeyStart = 0;
		std::size_t KeyEnd = 0;
		std::size_t ValStart = 0;
		std::size_t ValEnd = 0;
		std::size_t PrevSameKey = NPOS;
		LineKind Kind = LineKind::OTHER;
		bool LastForKey = false;
		bool HasCR = false;
	};

	struct Block {
		std::size_t HeaderLine = 0;
		std::size_t EndLine = 0;
	};

	struct Section {
		std::size_t FirstHeaderLine = 0;
		std::vector<Block> Blocks;
		std::vector<std::size_t> Buckets;
		std::size_t EntryCount = 0;
	};

	void Rebuild_Index();
	std::string_view File_Eol() const noexcept;
	std::string_view Line_Eol(std::size_t line_idx) const noexcept;
	bool Is_Blank_Line(std::size_t line_idx) const noexcept;
	std::string Extract_Slice(std::size_t start, std::size_t end, bool has_cr) const;
	bool Slice_Equals(std::size_t start, std::size_t end, bool has_cr, std::string_view target) const noexcept;
	std::size_t Slice_Hash(std::size_t start, std::size_t end, bool has_cr) const noexcept;
	std::size_t Find_Section(std::string_view section) const noexcept;
	std::size_t Find_Entry(Section const & section, std::string_view key) const noexcept;
	std::size_t Insert_Section_Bucket(std::size_t sec_idx);
	std::size_t Insert_Entry_Bucket(Section & section, std::size_t line_idx);
	void Grow_Section_Buckets();
	void Grow_Entry_Buckets(Section & section);
	bool Line_Would_Be_Header(std::size_t line_idx, std::string_view replacement, std::size_t rep_start, std::size_t rep_end) const noexcept;

	std::string Text;
	std::vector<Line> Lines;
	std::vector<Section> SectionList;
	std::vector<std::size_t> SectionBuckets;
};

}
