// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "maptext.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <utility>

namespace MapText {

namespace {

// Matches strtrim (trim.cpp:54,67) and Is_A_Section (ini.cpp:2112): bytes 1..32, never 0 or >127.
bool Is_Trim_Byte(char ch) noexcept
{
	unsigned char const u = static_cast<unsigned char>(ch);
	return u != 0 && u <= 32;
}


std::size_t Hash_View(std::string_view text) noexcept
{
	std::size_t h = 14695981039346656037ull;
	for (char ch : text) {
		h ^= static_cast<unsigned char>(ch);
		h *= 1099511628211ull;
	}
	return h;
}


std::string_view Trim_View(std::string_view text) noexcept
{
	std::size_t first = 0;
	while (first < text.size() && Is_Trim_Byte(text[first])) ++first;
	std::size_t last = text.size();
	while (last > first && Is_Trim_Byte(text[last - 1])) --last;
	return text.substr(first, last - first);
}


bool Valid_Section_Name(std::string_view name) noexcept
{
	for (char ch : name) {
		if (ch == ']' || ch == '\r' || ch == '\n' || ch == '\0') return false;
	}
	return true;
}


bool Valid_Key_Name(std::string_view key) noexcept
{
	if (key.empty() || Is_Trim_Byte(key.front()) || Is_Trim_Byte(key.back())) return false;
	for (char ch : key) {
		if (ch == '=' || ch == ';' || ch == '\r' || ch == '\n' || ch == '\0') return false;
	}
	return true;
}


bool Valid_Value_Chars(std::string_view value) noexcept
{
	for (char ch : value) {
		if (ch == ';' || ch == '\r' || ch == '\n' || ch == '\0') return false;
	}
	return true;
}


// Is_A_Section (ini.cpp:2112-2116) triggers whenever the first byte > 32 is '[' and ']' appears anywhere on the line.
bool Starts_As_Header(std::string_view key, std::string_view value) noexcept
{
	if (key.empty() || key.front() != '[') return false;
	return key.find(']') != std::string_view::npos || value.find(']') != std::string_view::npos;
}


std::size_t Effective_Content_End(std::string const & text, std::size_t start, std::size_t line_end, bool & has_cr) noexcept
{
	std::size_t stop = line_end;
	if (stop > start && text[stop - 1] == '\n') --stop;
	while (stop > start && text[stop - 1] == '\r') --stop;

	// INIClass operates on C-strings after BufferedLineReader strips CR, so NUL ends a line's parseable text.
	if (void const * nul = std::memchr(text.data() + start, '\0', stop - start)) {
		stop = static_cast<std::size_t>(static_cast<char const *>(nul) - text.data());
	}
	has_cr = std::memchr(text.data() + start, '\r', stop - start) != nullptr;
	return stop;
}

}


Document::Document(std::string bytes) : Text(std::move(bytes))
{
	Rebuild_Index();
}


std::string const & Document::Bytes() const noexcept
{
	return Text;
}


std::size_t Document::Longest_Line() noexcept
{
	return std::numeric_limits<std::size_t>::max();
}


std::vector<std::string> Document::Sections() const
{
	std::vector<std::string> result;
	result.reserve(SectionList.size());
	for (Section const & sec : SectionList) {
		Line const & header = Lines[sec.FirstHeaderLine];
		result.push_back(Extract_Slice(header.KeyStart, header.KeyEnd, header.HasCR));
	}
	return result;
}


bool Document::Has(std::string_view section) const
{
	return Find_Section(section) != NPOS;
}


std::vector<Entry> Document::Entries(std::string_view section) const
{
	std::vector<Entry> result;
	std::size_t const sec_idx = Find_Section(section);
	if (sec_idx == NPOS) return result;

	Section const & sec = SectionList[sec_idx];
	result.reserve(sec.EntryCount);
	for (Block const & block : sec.Blocks) {
		for (std::size_t i = block.HeaderLine + 1; i < block.EndLine; ++i) {
			Line const & line = Lines[i];
			if (line.Kind == LineKind::ENTRY && line.LastForKey) {
				result.push_back(Entry{
					Extract_Slice(line.KeyStart, line.KeyEnd, line.HasCR),
					Extract_Slice(line.ValStart, line.ValEnd, line.HasCR)
				});
			}
		}
	}
	return result;
}


std::optional<std::string> Document::Get(std::string_view section, std::string_view key) const
{
	std::size_t const sec_idx = Find_Section(section);
	if (sec_idx == NPOS) return std::nullopt;
	std::size_t const line_idx = Find_Entry(SectionList[sec_idx], key);
	if (line_idx == NPOS) return std::nullopt;

	Line const & line = Lines[line_idx];
	return Extract_Slice(line.ValStart, line.ValEnd, line.HasCR);
}


void Document::Set(std::string_view section, std::string_view key, std::string_view value)
{
	if (!Valid_Section_Name(section) || !Valid_Key_Name(key) || !Valid_Value_Chars(value)) return;

	std::string_view const trimmed = Trim_View(value);
	if (trimmed.empty()) {
		// INIClass::Load ignores empty values (ini.cpp:440-441) and Put_String clears them (ini.cpp:1628-1633).
		Remove(section, key);
		return;
	}

	// Copy inputs up front in case a view aliases Text.
	std::string const sec_copy(section);
	std::string const key_copy(key);
	std::string const val_copy(trimmed);

	std::size_t const sec_idx = Find_Section(sec_copy);
	if (sec_idx != NPOS) {
		Section const & sec = SectionList[sec_idx];
		std::size_t const line_idx = Find_Entry(sec, key_copy);
		if (line_idx != NPOS) {
			Line & line = Lines[line_idx];
			if (!line.HasCR && std::string_view(Text.data() + line.ValStart, line.ValEnd - line.ValStart) == val_copy) {
				return;
			}
			if (Line_Would_Be_Header(line_idx, val_copy, line.ValStart, line.ValEnd)) return;

			std::size_t const old_len = line.ValEnd - line.ValStart;
			std::size_t const new_len = val_copy.size();
			std::size_t const eol_len = Line_Eol(line_idx).size();
			std::size_t const old_content_len = (line.End - line.Start) - eol_len;
			if (new_len > old_len && new_len - old_len > Longest_Line() - old_content_len) return;

			Text.replace(line.ValStart, old_len, val_copy);
			if (new_len != old_len) {
				auto adjust = [old_len, new_len](std::size_t & pos) noexcept {
					if (new_len > old_len) pos += new_len - old_len;
					else pos -= old_len - new_len;
				};
				adjust(line.ValEnd);
				adjust(line.End);
				for (std::size_t i = line_idx + 1; i < Lines.size(); ++i) {
					Line & next = Lines[i];
					adjust(next.Start);
					adjust(next.End);
					if (next.Kind != LineKind::OTHER) {
						adjust(next.KeyStart);
						adjust(next.KeyEnd);
						if (next.Kind == LineKind::ENTRY) {
							adjust(next.ValStart);
							adjust(next.ValEnd);
						}
					}
				}
			}
			if (line.HasCR) {
				bool cr = false;
				Effective_Content_End(Text, line.Start, line.End, cr);
				line.HasCR = cr;
			}
			return;
		}

		if (Starts_As_Header(key_copy, val_copy)) return;
		if (key_copy.size() > Longest_Line() || 1 > Longest_Line() - key_copy.size() ||
			val_copy.size() > Longest_Line() - key_copy.size() - 1) return;

		Block const & block = sec.Blocks.back();
		std::size_t anchor = block.HeaderLine;
		for (std::size_t i = block.EndLine; i > block.HeaderLine + 1; --i) {
			if (Lines[i - 1].Kind == LineKind::ENTRY) {
				anchor = i - 1;
				break;
			}
		}

		std::string_view eol = Line_Eol(anchor);
		if (eol.empty()) eol = File_Eol();

		std::size_t const insert_pos = Lines[anchor].End;
		bool const need_leading_eol = insert_pos > 0 && Text[insert_pos - 1] != '\n';

		std::string added;
		added.reserve((need_leading_eol ? eol.size() : 0) + key_copy.size() + 1 + val_copy.size() + eol.size());
		if (need_leading_eol) added.append(eol);
		added.append(key_copy);
		added.push_back('=');
		added.append(val_copy);
		added.append(eol);

		Text.insert(insert_pos, added);
		Rebuild_Index();
		return;
	}

	if (Starts_As_Header(key_copy, val_copy)) return;
	if (sec_copy.size() > Longest_Line() - 2) return;
	if (key_copy.size() > Longest_Line() || 1 > Longest_Line() - key_copy.size() ||
		val_copy.size() > Longest_Line() - key_copy.size() - 1) return;

	std::string_view const eol = File_Eol();
	std::size_t const digest_idx = Find_Section("Digest");
	bool const before_digest = digest_idx != NPOS;
	std::size_t const insert_line = before_digest ? SectionList[digest_idx].Blocks.front().HeaderLine : Lines.size();
	std::size_t const insert_pos = before_digest ? Lines[insert_line].Start : Text.size();

	std::string added;
	if (insert_pos > 0) {
		if (Text[insert_pos - 1] != '\n') {
			added.append(eol);
			added.append(eol);
		} else if (insert_line == 0 || !Is_Blank_Line(insert_line - 1)) {
			added.append(eol);
		}
	}
	added.push_back('[');
	added.append(sec_copy);
	added.push_back(']');
	added.append(eol);
	added.append(key_copy);
	added.push_back('=');
	added.append(val_copy);
	added.append(eol);
	if (before_digest) added.append(eol);

	Text.insert(insert_pos, added);
	Rebuild_Index();
}


bool Document::Rename(std::string_view section, std::string_view key, std::string_view to)
{
	if (!Valid_Key_Name(to)) return false;

	std::string const sec_copy(section);
	std::string const key_copy(key);
	std::string const to_copy(to);

	std::size_t const sec_idx = Find_Section(sec_copy);
	if (sec_idx == NPOS) return false;

	Section const & sec = SectionList[sec_idx];
	std::size_t const line_idx = Find_Entry(sec, key_copy);
	if (line_idx == NPOS) return false;
	if (key_copy == to_copy) return true;

	Line const & target = Lines[line_idx];
	if (Line_Would_Be_Header(line_idx, to_copy, target.KeyStart, target.KeyEnd)) return false;

	std::size_t const old_klen = target.KeyEnd - target.KeyStart;
	std::size_t const new_klen = to_copy.size();
	std::size_t const eol_len = Line_Eol(line_idx).size();
	std::size_t const old_content_len = (target.End - target.Start) - eol_len;
	if (new_klen > old_klen && new_klen - old_klen > Longest_Line() - old_content_len) return false;

	std::vector<std::size_t> drop;
	for (std::size_t p = target.PrevSameKey; p != NPOS; p = Lines[p].PrevSameKey) drop.push_back(p);
	std::size_t const existing_to = Find_Entry(sec, to_copy);
	for (std::size_t p = existing_to; p != NPOS; p = Lines[p].PrevSameKey) drop.push_back(p);

	if (drop.empty()) {
		Text.replace(target.KeyStart, old_klen, to_copy);
		Rebuild_Index();
		return true;
	}

	std::sort(drop.begin(), drop.end());
	drop.erase(std::unique(drop.begin(), drop.end()), drop.end());

	std::string out;
	out.reserve(Text.size() + new_klen);
	std::size_t cursor = 0;
	bool renamed = false;

	auto emit_rename = [&]() {
		out.append(Text, cursor, target.KeyStart - cursor);
		out.append(to_copy);
		cursor = target.KeyEnd;
		renamed = true;
	};

	for (std::size_t r : drop) {
		if (!renamed && r > line_idx) emit_rename();
		out.append(Text, cursor, Lines[r].Start - cursor);
		cursor = Lines[r].End;
	}
	if (!renamed) emit_rename();
	out.append(Text, cursor, Text.size() - cursor);

	Text = std::move(out);
	Rebuild_Index();
	return true;
}


bool Document::Remove(std::string_view section, std::string_view key)
{
	std::size_t const sec_idx = Find_Section(section);
	if (sec_idx == NPOS) return false;

	std::size_t line_idx = Find_Entry(SectionList[sec_idx], key);
	if (line_idx == NPOS) return false;

	std::vector<std::size_t> drop;
	for (std::size_t p = line_idx; p != NPOS; p = Lines[p].PrevSameKey) drop.push_back(p);
	std::reverse(drop.begin(), drop.end());

	std::string out;
	out.reserve(Text.size());
	std::size_t cursor = 0;
	for (std::size_t r : drop) {
		out.append(Text, cursor, Lines[r].Start - cursor);
		cursor = Lines[r].End;
	}
	out.append(Text, cursor, Text.size() - cursor);

	Text = std::move(out);
	Rebuild_Index();
	return true;
}


bool Document::Remove_Section(std::string_view section)
{
	std::size_t const sec_idx = Find_Section(section);
	if (sec_idx == NPOS) return false;

	std::vector<Block> const & blocks = SectionList[sec_idx].Blocks;
	std::vector<std::pair<std::size_t, std::size_t>> ranges;
	ranges.reserve(blocks.size());

	std::size_t eof_frontier = Lines.size();
	std::size_t next_start = Lines.size();

	for (std::size_t bi = blocks.size(); bi > 0; --bi) {
		Block const & block = blocks[bi - 1];
		std::size_t last_entry = block.HeaderLine;
		for (std::size_t i = block.EndLine; i > block.HeaderLine + 1; --i) {
			if (Lines[i - 1].Kind == LineKind::ENTRY) {
				last_entry = i - 1;
				break;
			}
		}

		// Preserve any non-blank comment lines after the last entry (they introduce the next section or trail the file).
		std::size_t erase_end = std::min(block.EndLine, next_start);
		for (std::size_t i = last_entry + 1; i < erase_end; ++i) {
			if (!Is_Blank_Line(i)) {
				erase_end = i;
				break;
			}
		}

		std::size_t erase_start = block.HeaderLine;
		bool const at_eof = erase_end == eof_frontier;
		if (at_eof && erase_start > 0 && Is_Blank_Line(erase_start - 1)) {
			--erase_start;
		}
		if (at_eof) eof_frontier = erase_start;
		next_start = erase_start;
		ranges.emplace_back(erase_start, erase_end);
	}

	std::reverse(ranges.begin(), ranges.end());

	std::string out;
	out.reserve(Text.size());
	std::size_t cursor = 0;
	for (auto const & [first_line, end_line] : ranges) {
		std::size_t const start_byte = Lines[first_line].Start;
		std::size_t const end_byte = end_line < Lines.size() ? Lines[end_line].Start : Text.size();
		out.append(Text, cursor, start_byte - cursor);
		cursor = end_byte;
	}
	out.append(Text, cursor, Text.size() - cursor);

	Text = std::move(out);
	Rebuild_Index();
	return true;
}


void Document::Reorder(std::string_view section, std::vector<std::string> const & keys)
{
	std::size_t const sec_idx = Find_Section(section);
	if (sec_idx == NPOS || keys.empty()) return;

	Section const & sec = SectionList[sec_idx];
	std::vector<std::size_t> ordered;
	ordered.reserve(keys.size());
	for (std::string const & key : keys) {
		std::size_t const line_idx = Find_Entry(sec, key);
		if (line_idx == NPOS) continue;
		if (std::find(ordered.begin(), ordered.end(), line_idx) != ordered.end()) continue;
		ordered.push_back(line_idx);
	}
	if (ordered.empty()) return;

	std::size_t const anchor = *std::min_element(ordered.begin(), ordered.end());

	bool has_dups = false;
	for (std::size_t idx : ordered) {
		if (Lines[idx].PrevSameKey != NPOS) {
			has_dups = true;
			break;
		}
	}
	if (!has_dups) {
		bool already = true;
		for (std::size_t i = 0; i < ordered.size(); ++i) {
			if (ordered[i] != anchor + i) {
				already = false;
				break;
			}
		}
		if (already) return;
	}

	std::string_view const eol = File_Eol();
	std::string replacement;
	for (std::size_t idx : ordered) {
		Line const & line = Lines[idx];
		replacement.append(Text, line.Start, line.End - line.Start);
		if (line.End == line.Start || Text[line.End - 1] != '\n') replacement.append(eol);
	}

	std::vector<std::size_t> removed;
	removed.reserve(ordered.size());
	for (std::size_t idx : ordered) {
		for (std::size_t p = idx; p != NPOS; p = Lines[p].PrevSameKey) removed.push_back(p);
	}
	std::sort(removed.begin(), removed.end());

	std::string out;
	out.reserve(Text.size() + eol.size());
	std::size_t cursor = 0;
	for (std::size_t r : removed) {
		out.append(Text, cursor, Lines[r].Start - cursor);
		if (r == anchor) out.append(replacement);
		cursor = Lines[r].End;
	}
	out.append(Text, cursor, Text.size() - cursor);

	Text = std::move(out);
	Rebuild_Index();
}


void Document::Rebuild_Index()
{
	Lines.clear();
	SectionList.clear();
	SectionBuckets.clear();

	std::size_t const total = Text.size();
	std::size_t pos = 0;
	std::size_t current_sec = NPOS;

	while (pos < total) {
		std::size_t end = total;
		if (void const * lf = std::memchr(Text.data() + pos, '\n', total - pos)) {
			end = static_cast<std::size_t>(static_cast<char const *>(lf) - Text.data()) + 1;
		}

		Line line;
		line.Start = pos;
		line.End = end;
		bool has_cr = false;
		std::size_t const content_end = Effective_Content_End(Text, pos, end, has_cr);
		line.HasCR = has_cr;

		std::size_t first = pos;
		while (first < content_end && Is_Trim_Byte(Text[first])) ++first;

		bool is_header = false;
		if (first < content_end && Text[first] == '[') {
			if (void const * close = std::memchr(Text.data() + first + 1, ']', content_end - (first + 1))) {
				std::size_t const close_pos = static_cast<std::size_t>(static_cast<char const *>(close) - Text.data());
				line.Kind = LineKind::HEADER;
				line.KeyStart = first + 1;
				line.KeyEnd = close_pos;
				is_header = true;
			}
		}

		std::size_t const line_idx = Lines.size();
		if (is_header) {
			if (current_sec != NPOS) SectionList[current_sec].Blocks.back().EndLine = line_idx;
			Lines.push_back(line);

			std::size_t const existing = Insert_Section_Bucket(SectionList.size());
			if (existing == NPOS) {
				current_sec = SectionList.size();
				Section sec;
				sec.FirstHeaderLine = line_idx;
				sec.Blocks.push_back(Block{line_idx, line_idx + 1});
				SectionList.push_back(std::move(sec));
			} else {
				current_sec = existing;
				SectionList[current_sec].Blocks.push_back(Block{line_idx, line_idx + 1});
			}
			pos = end;
			continue;
		}

		if (current_sec != NPOS) {
			std::size_t code_end = content_end;
			if (void const * semi = std::memchr(Text.data() + pos, ';', content_end - pos)) {
				code_end = static_cast<std::size_t>(static_cast<char const *>(semi) - Text.data());
			}
			if (void const * eq = std::memchr(Text.data() + pos, '=', code_end - pos)) {
				std::size_t const eq_pos = static_cast<std::size_t>(static_cast<char const *>(eq) - Text.data());
				std::size_t kstart = pos;
				while (kstart < eq_pos && Is_Trim_Byte(Text[kstart])) ++kstart;
				std::size_t kend = eq_pos;
				while (kend > kstart && Is_Trim_Byte(Text[kend - 1])) --kend;

				std::size_t vstart = eq_pos + 1;
				while (vstart < code_end && Is_Trim_Byte(Text[vstart])) ++vstart;
				std::size_t vend = code_end;
				while (vend > vstart && Is_Trim_Byte(Text[vend - 1])) --vend;

				if (kstart < kend && vstart < vend) {
					line.Kind = LineKind::ENTRY;
					line.KeyStart = kstart;
					line.KeyEnd = kend;
					line.ValStart = vstart;
					line.ValEnd = vend;
					line.LastForKey = true;
				}
			}
		}

		Lines.push_back(line);
		if (line.Kind == LineKind::ENTRY) {
			std::size_t const prev = Insert_Entry_Bucket(SectionList[current_sec], line_idx);
			if (prev != NPOS) {
				Lines[prev].LastForKey = false;
				Lines[line_idx].PrevSameKey = prev;
			}
		}

		pos = end;
	}

	if (current_sec != NPOS) SectionList[current_sec].Blocks.back().EndLine = Lines.size();
}


std::string_view Document::File_Eol() const noexcept
{
	if (void const * lf = std::memchr(Text.data(), '\n', Text.size())) {
		std::size_t const pos = static_cast<std::size_t>(static_cast<char const *>(lf) - Text.data());
		if (pos > 0 && Text[pos - 1] == '\r') return "\r\n";
		return "\n";
	}
	return "\r\n";
}


std::string_view Document::Line_Eol(std::size_t line_idx) const noexcept
{
	Line const & line = Lines[line_idx];
	if (line.End > line.Start && Text[line.End - 1] == '\n') {
		if (line.End - line.Start >= 2 && Text[line.End - 2] == '\r') return "\r\n";
		return "\n";
	}
	return {};
}


bool Document::Is_Blank_Line(std::size_t line_idx) const noexcept
{
	Line const & line = Lines[line_idx];
	std::size_t stop = line.End;
	if (stop > line.Start && Text[stop - 1] == '\n') --stop;
	while (stop > line.Start && Text[stop - 1] == '\r') --stop;
	return stop == line.Start;
}


std::string Document::Extract_Slice(std::size_t start, std::size_t end, bool has_cr) const
{
	if (!has_cr) return Text.substr(start, end - start);
	std::string out;
	out.reserve(end - start);
	for (std::size_t i = start; i < end; ++i) {
		if (Text[i] != '\r') out.push_back(Text[i]);
	}
	return out;
}


bool Document::Slice_Equals(std::size_t start, std::size_t end, bool has_cr, std::string_view target) const noexcept
{
	if (!has_cr) {
		return std::string_view(Text.data() + start, end - start) == target;
	}
	std::size_t t = 0;
	for (std::size_t i = start; i < end; ++i) {
		if (Text[i] == '\r') continue;
		if (t >= target.size() || Text[i] != target[t]) return false;
		++t;
	}
	return t == target.size();
}


std::size_t Document::Slice_Hash(std::size_t start, std::size_t end, bool has_cr) const noexcept
{
	if (!has_cr) return Hash_View(std::string_view(Text.data() + start, end - start));
	std::size_t h = 14695981039346656037ull;
	for (std::size_t i = start; i < end; ++i) {
		if (Text[i] == '\r') continue;
		h ^= static_cast<unsigned char>(Text[i]);
		h *= 1099511628211ull;
	}
	return h;
}


std::size_t Document::Find_Section(std::string_view section) const noexcept
{
	if (SectionBuckets.empty()) return NPOS;
	std::size_t const mask = SectionBuckets.size() - 1;
	std::size_t pos = Hash_View(section) & mask;
	while (SectionBuckets[pos] != NPOS) {
		std::size_t const sec_idx = SectionBuckets[pos];
		Line const & header = Lines[SectionList[sec_idx].FirstHeaderLine];
		if (Slice_Equals(header.KeyStart, header.KeyEnd, header.HasCR, section)) return sec_idx;
		pos = (pos + 1) & mask;
	}
	return NPOS;
}


std::size_t Document::Find_Entry(Section const & section, std::string_view key) const noexcept
{
	if (section.Buckets.empty()) return NPOS;
	std::size_t const mask = section.Buckets.size() - 1;
	std::size_t pos = Hash_View(key) & mask;
	while (section.Buckets[pos] != NPOS) {
		std::size_t const line_idx = section.Buckets[pos];
		Line const & line = Lines[line_idx];
		if (Slice_Equals(line.KeyStart, line.KeyEnd, line.HasCR, key)) return line_idx;
		pos = (pos + 1) & mask;
	}
	return NPOS;
}


std::size_t Document::Insert_Section_Bucket(std::size_t sec_idx)
{
	if ((SectionList.size() + 1) * 2 > SectionBuckets.size()) Grow_Section_Buckets();

	Line const & header = Lines.back();
	std::size_t const mask = SectionBuckets.size() - 1;
	std::size_t pos = Slice_Hash(header.KeyStart, header.KeyEnd, header.HasCR) & mask;
	while (SectionBuckets[pos] != NPOS) {
		std::size_t const existing = SectionBuckets[pos];
		Line const & other = Lines[SectionList[existing].FirstHeaderLine];
		if (!header.HasCR && !other.HasCR) {
			if (std::string_view(Text.data() + other.KeyStart, other.KeyEnd - other.KeyStart) ==
				std::string_view(Text.data() + header.KeyStart, header.KeyEnd - header.KeyStart)) {
				return existing;
			}
		} else if (Extract_Slice(other.KeyStart, other.KeyEnd, other.HasCR) ==
			Extract_Slice(header.KeyStart, header.KeyEnd, header.HasCR)) {
			return existing;
		}
		pos = (pos + 1) & mask;
	}
	SectionBuckets[pos] = sec_idx;
	return NPOS;
}


std::size_t Document::Insert_Entry_Bucket(Section & section, std::size_t line_idx)
{
	if ((section.EntryCount + 1) * 2 > section.Buckets.size()) Grow_Entry_Buckets(section);

	Line const & line = Lines[line_idx];
	std::size_t const mask = section.Buckets.size() - 1;
	std::size_t pos = Slice_Hash(line.KeyStart, line.KeyEnd, line.HasCR) & mask;
	while (section.Buckets[pos] != NPOS) {
		std::size_t const existing = section.Buckets[pos];
		Line const & other = Lines[existing];
		bool match = false;
		if (!line.HasCR && !other.HasCR) {
			match = std::string_view(Text.data() + other.KeyStart, other.KeyEnd - other.KeyStart) ==
				std::string_view(Text.data() + line.KeyStart, line.KeyEnd - line.KeyStart);
		} else {
			match = Extract_Slice(other.KeyStart, other.KeyEnd, other.HasCR) ==
				Extract_Slice(line.KeyStart, line.KeyEnd, line.HasCR);
		}
		if (match) {
			section.Buckets[pos] = line_idx;
			return existing;
		}
		pos = (pos + 1) & mask;
	}
	section.Buckets[pos] = line_idx;
	++section.EntryCount;
	return NPOS;
}


void Document::Grow_Section_Buckets()
{
	std::size_t const next_size = SectionBuckets.empty() ? 16 : SectionBuckets.size() * 2;
	std::vector<std::size_t> buckets(next_size, NPOS);
	std::size_t const mask = next_size - 1;
	for (std::size_t sec_idx : SectionBuckets) {
		if (sec_idx == NPOS) continue;
		Line const & header = Lines[SectionList[sec_idx].FirstHeaderLine];
		std::size_t pos = Slice_Hash(header.KeyStart, header.KeyEnd, header.HasCR) & mask;
		while (buckets[pos] != NPOS) pos = (pos + 1) & mask;
		buckets[pos] = sec_idx;
	}
	SectionBuckets = std::move(buckets);
}


void Document::Grow_Entry_Buckets(Section & section)
{
	std::size_t const next_size = section.Buckets.empty() ? 8 : section.Buckets.size() * 2;
	std::vector<std::size_t> buckets(next_size, NPOS);
	std::size_t const mask = next_size - 1;
	for (std::size_t line_idx : section.Buckets) {
		if (line_idx == NPOS) continue;
		Line const & line = Lines[line_idx];
		std::size_t pos = Slice_Hash(line.KeyStart, line.KeyEnd, line.HasCR) & mask;
		while (buckets[pos] != NPOS) pos = (pos + 1) & mask;
		buckets[pos] = line_idx;
	}
	section.Buckets = std::move(buckets);
}


bool Document::Line_Would_Be_Header(std::size_t line_idx, std::string_view replacement, std::size_t rep_start, std::size_t rep_end) const noexcept
{
	Line const & line = Lines[line_idx];
	bool has_cr = false;
	std::size_t const content_end = Effective_Content_End(Text, line.Start, line.End, has_cr);

	auto char_at = [&](std::size_t pos) noexcept -> char {
		if (pos < rep_start) return Text[pos];
		if (pos < rep_start + replacement.size()) return replacement[pos - rep_start];
		return Text[rep_end + (pos - (rep_start + replacement.size()))];
	};

	std::size_t const new_end = content_end - (rep_end - rep_start) + replacement.size();
	std::size_t first = line.Start;
	while (first < new_end && Is_Trim_Byte(char_at(first))) ++first;
	if (first >= new_end || char_at(first) != '[') return false;
	for (std::size_t i = first + 1; i < new_end; ++i) {
		if (char_at(i) == ']') return true;
	}
	return false;
}

}
