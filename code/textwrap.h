/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cstddef>

namespace TextWrap {

inline std::size_t Utf8_Codepoint_Length(char const * s)
{
	if (s == nullptr || *s == '\0') {
		return(0);
	}
	auto const b0 = static_cast<unsigned char>(s[0]);
	if (b0 < 0x80) {
		return(1);
	}
	auto is_cont = [](char c) -> bool {
		auto const b = static_cast<unsigned char>(c);
		return((b & 0xC0) == 0x80);
	};
	if (b0 >= 0xC2 && b0 <= 0xDF) {
		if (s[1] != '\0' && is_cont(s[1])) {
			return(2);
		}
		return(1);
	}
	if (b0 >= 0xE0 && b0 <= 0xEF) {
		if (s[1] != '\0' && s[2] != '\0' && is_cont(s[1]) && is_cont(s[2])) {
			return(3);
		}
		return(1);
	}
	if (b0 >= 0xF0 && b0 <= 0xF4) {
		if (s[1] != '\0' && s[2] != '\0' && s[3] != '\0' && is_cont(s[1]) && is_cont(s[2]) && is_cont(s[3])) {
			return(4);
		}
		return(1);
	}
	return(1);
}

// Where to cut a line that overflows its area at index `overflow`: at the last space or line
// break from there back to the end of its first `prefix` characters, else at the overflow itself.
// Cutting there always uses up a character after the prefix. Returns `length` for no cut.
inline std::size_t Cut_Position(char const * line, std::size_t length, std::size_t overflow, std::size_t prefix)
{
	if (prefix >= length || overflow >= length) {
		return(length);
	}

	std::size_t cut = overflow;
	for (std::size_t at = overflow; at > 0 && at >= prefix; at--) {
		if (line[at] == ' ' || line[at] == '\n') {
			cut = at;
			break;
		}
	}

	// A space at the cut is dropped; any other character there starts the next line.
	if (cut < prefix || (cut == prefix && (static_cast<unsigned char>(line[cut]) > ' ' || prefix == 0))) {
		cut = prefix + 1;
	}
	return(cut);
}

// How many characters of a text too long for one message buffer go into the next message: at
// most `room`, cut at a space where there is one. The text left over is always shorter.
template <typename MeasureCharFn>
inline int Long_Text_Cut(char const * text, int room, int area_width, MeasureCharFn && measure_char)
{
	int length = 0;
	int width = 0;
	while (length < room) {
		if (width > area_width || text[length] == '\n' || text[length] == '\0') {
			break;
		}
		width += measure_char(text[length++]);
	}

	int const measured = length;
	while (length > 0 && text[length] != ' ') {
		length--;
	}

	if (length == 0) {
		length = measured;
		while (length > 0 && width > area_width) {
			width -= measure_char(text[length--]);
		}
	}

	// A leading blank is skipped by the caller; anything else has to be taken here.
	if (length == 0 && (text[0] < '\0' || text[0] > ' ')) {
		length = 1;
	}
	return(length);
}

template <typename MeasureByteFn>
inline int Measure_Codepoint(char const * s, std::size_t len, MeasureByteFn && measure_byte)
{
	int total = 0;
	for (std::size_t i = 0; i < len; ++i) {
		total += std::max(0, measure_byte(static_cast<unsigned char>(s[i])));
	}
	return(total);
}

template <typename MeasureByteFn>
inline int Format_Window_String_Core(
	char * string,
	int maxlinelen,
	int line_height,
	MeasureByteFn && measure_byte,
	int & width,
	int & height)
{
	width = 0;
	height = 0;
	if (string == nullptr || *string == '\0') {
		return(0);
	}

	int const safe_line_height = std::max(0, line_height);
	int lines = 0;
	char * p = string;

	while (*p != '\0') {
		height += safe_line_height;
		lines++;

		int linelen = 0;
		char * last_space = nullptr;
		int width_at_last_space = 0;
		bool broke_line = false;

		while (*p != '\0' && *p != '\r' && *p != '@') {
			std::size_t const cp_len = Utf8_Codepoint_Length(p);
			int const cp_w = Measure_Codepoint(p, cp_len, measure_byte);
			bool const is_space = (cp_len == 1 && *p == ' ');

			if (maxlinelen <= 0) {
				if (is_space) {
					*p = '\r';
					p++;
					broke_line = true;
					break;
				}
				linelen += cp_w;
				p += cp_len;
			} else if (linelen + cp_w > maxlinelen) {
				if (is_space) {
					*p = '\r';
					p++;
					broke_line = true;
					break;
				}
				if (last_space != nullptr) {
					*last_space = '\r';
					linelen = width_at_last_space;
					p = last_space + 1;
					broke_line = true;
					break;
				}
				// In-place buffer cannot insert a break mid-word without overwriting a glyph.
				linelen += cp_w;
				p += cp_len;
				while (*p != '\0' && *p != '\r' && *p != '@' && *p != ' ') {
					std::size_t const rest_len = Utf8_Codepoint_Length(p);
					linelen += Measure_Codepoint(p, rest_len, measure_byte);
					p += rest_len;
				}
				if (*p == ' ' || *p == '@' || *p == '\r') {
					*p = '\r';
					p++;
					broke_line = true;
				}
				break;
			} else {
				if (is_space) {
					last_space = p;
					width_at_last_space = linelen;
				}
				linelen += cp_w;
				p += cp_len;
			}
		}

		if (!broke_line && (*p == '\r' || *p == '@')) {
			*p = '\r';
			p++;
		}
		if (linelen > width) {
			width = linelen;
		}
	}

	return(lines);
}

}
