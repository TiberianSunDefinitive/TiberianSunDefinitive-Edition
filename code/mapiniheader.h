/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Streaming filter that strips bulk packed map payload sections while keeping all metadata
// sections (including sections placed after bulk payloads, such as [Digest]).
// Pure: no engine types.

#include <array>
#include <cctype>
#include <concepts>
#include <cstddef>
#include <string>
#include <string_view>

namespace MapIniHeader {

inline bool Ascii_Equal_Ignore_Case(std::string_view a, std::string_view b)
{
	if (a.size() != b.size()) {
		return false;
	}
	for (std::size_t i = 0; i < a.size(); ++i) {
		if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
			return false;
		}
	}
	return true;
}

inline bool Ascii_Starts_With_Ignore_Case(std::string_view s, std::string_view prefix)
{
	if (s.size() < prefix.size()) {
		return false;
	}
	return Ascii_Equal_Ignore_Case(s.substr(0, prefix.size()), prefix);
}

inline std::string_view Trim_Ascii_Ws(std::string_view s)
{
	while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) {
		s.remove_prefix(1);
	}
	while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) {
		s.remove_suffix(1);
	}
	return s;
}

inline bool Is_Bulk_Section(std::string_view name, bool keep_preview_pack)
{
	name = Trim_Ascii_Ws(name);
	if (Ascii_Starts_With_Ignore_Case(name, "IsoMapPack")
		|| Ascii_Equal_Ignore_Case(name, "MapPack")
		|| Ascii_Equal_Ignore_Case(name, "OverlayPack")
		|| Ascii_Equal_Ignore_Case(name, "OverlayDataPack")) {
		return true;
	}
	if (!keep_preview_pack && Ascii_Equal_Ignore_Case(name, "PreviewPack")) {
		return true;
	}
	return false;
}

inline bool Parse_Section_Header(std::string_view line, std::string_view & name_out)
{
	std::string_view const trimmed = Trim_Ascii_Ws(line);
	if (trimmed.empty() || trimmed.front() != '[') {
		return false;
	}
	std::size_t const close = trimmed.find(']', 1);
	if (close == std::string_view::npos) {
		return false;
	}
	name_out = Trim_Ascii_Ws(trimmed.substr(1, close - 1));
	return true;
}

template<typename ReadChunkFn>
	requires std::invocable<ReadChunkFn &, char *, std::size_t>
std::string Strip_Bulk_Sections(ReadChunkFn && read_chunk, bool keep_preview_pack = false)
{
	std::array<char, 65536> buf;
	std::string out;
	std::string line_head;
	bool skipping = false;
	bool decided = false;
	bool line_kept = true;
	bool maybe_header = false;
	std::size_t name_len = 0;

	auto finish_line = [&](bool has_newline) {
		if (maybe_header) {
			if (!skipping) {
				out.append(line_head);
				if (has_newline) {
					out.push_back('\n');
				}
			}
		} else if (!decided) {
			// Whitespace-only or empty line.
			if (!skipping) {
				out.append(line_head);
				if (has_newline) {
					out.push_back('\n');
				}
			}
		} else if (line_kept && has_newline) {
			out.push_back('\n');
		}
		line_head.clear();
		decided = false;
		line_kept = !skipping;
		maybe_header = false;
		name_len = 0;
	};

	for (;;) {
		std::size_t const got = read_chunk(buf.data(), buf.size());
		if (got == 0) {
			break;
		}
		std::size_t i = 0;
		while (i < got) {
			if (decided) {
				// Fast path: stream or drop directly until the next newline.
				char const * start = buf.data() + i;
				std::size_t const rem = got - i;
				void const * nl_ptr = std::char_traits<char>::find(start, rem, '\n');
				if (nl_ptr == nullptr) {
					if (line_kept) {
						out.append(start, rem);
					}
					i = got;
				} else {
					std::size_t const len = static_cast<std::size_t>(static_cast<char const *>(nl_ptr) - start);
					if (line_kept) {
						out.append(start, len);
					}
					i += len + 1;
					finish_line(true);
				}
				continue;
			}

			char const ch = buf[i++];
			if (ch == '\n') {
				finish_line(true);
				continue;
			}
			if (maybe_header) {
				if (ch == ']') {
					line_head.push_back(ch);
					std::string_view section_name;
					if (Parse_Section_Header(line_head, section_name)) {
						skipping = Is_Bulk_Section(section_name, keep_preview_pack);
					}
					maybe_header = false;
					decided = true;
					line_kept = !skipping;
					if (line_kept) {
						out.append(line_head);
					}
					line_head.clear();
					name_len = 0;
				} else if (name_len < 512) {
					line_head.push_back(ch);
					++name_len;
				} else {
					// Overlong unclosed bracketed token is not a valid section header.
					maybe_header = false;
					decided = true;
					line_kept = !skipping;
					if (line_kept) {
						out.append(line_head);
						out.push_back(ch);
					}
					line_head.clear();
					name_len = 0;
				}
				continue;
			}
			if (ch == ' ' || ch == '\t' || ch == '\r') {
				line_head.push_back(ch);
				continue;
			}
			if (ch == '[') {
				line_head.push_back(ch);
				maybe_header = true;
				name_len = 0;
				continue;
			}
			decided = true;
			line_kept = !skipping;
			if (line_kept) {
				out.append(line_head);
				out.push_back(ch);
			}
			line_head.clear();
		}
	}

	if (!line_head.empty() || maybe_header) {
		finish_line(false);
	}
	return out;
}

inline std::string Strip_Bulk_Sections(std::string_view input, bool keep_preview_pack = false, std::size_t chunk_size = 65536)
{
	if (chunk_size == 0) {
		chunk_size = 1;
	}
	std::size_t pos = 0;
	return Strip_Bulk_Sections([&](char * dst, std::size_t cap) -> std::size_t {
		std::size_t const step = (cap < chunk_size) ? cap : chunk_size;
		std::size_t const rem = input.size() - pos;
		std::size_t const n = (rem < step) ? rem : step;
		if (n > 0) {
			std::char_traits<char>::copy(dst, input.data() + pos, n);
			pos += n;
		}
		return n;
	}, keep_preview_pack);
}

} // namespace MapIniHeader
