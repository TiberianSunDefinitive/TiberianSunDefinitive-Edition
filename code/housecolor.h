/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cctype>
#include <climits>
#include <cstddef>
#include <string_view>

namespace HouseColor {

struct SchemeEntry {
	char const * Name;
	int IntensityLevels;
	bool HasConverter;
};

inline bool Equals_Ignore_Case(char const * a, std::string_view b)
{
	if (a == nullptr) {
		return(false);
	}
	std::size_t i = 0;
	for (; a[i] != '\0' && i < b.size(); ++i) {
		if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
			return(false);
		}
	}
	return(a[i] == '\0' && i == b.size());
}

inline std::string_view Trim_Ascii(std::string_view text)
{
	std::size_t start = 0;
	while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start]))) {
		++start;
	}
	std::size_t end = text.size();
	while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
		--end;
	}
	return(text.substr(start, end - start));
}

inline bool Parse_NonNegative_Int(std::string_view text, int & out)
{
	if (text.empty()) {
		return(false);
	}
	long long acc = 0;
	for (char ch : text) {
		if (ch < '0' || ch > '9') {
			return(false);
		}
		acc = acc * 10 + (ch - '0');
		if (acc > INT_MAX) {
			return(false);
		}
	}
	out = static_cast<int>(acc);
	return(true);
}

// Resolves a [Colors] name (case-insensitive) or 0-based [Colors] entry index to its lit
// ColorSchemes index (IntensityLevels != 1 and Converter present), or -1 if invalid.
// When text_key is empty, falls back to numeric_fallback as a 0-based [Colors] entry index.
template<typename FetchFn>
inline int Resolve_Lit_Scheme(std::string_view text_key, long numeric_fallback, int scheme_count, FetchFn && fetch)
{
	auto resolve_color_index = [&](long color_index) -> int {
		if (color_index < 0 || scheme_count < 2 || color_index >= scheme_count / 2) {
			return(-1);
		}
		int const idx = static_cast<int>(color_index) * 2 + 1;
		SchemeEntry const entry = fetch(idx);
		if (entry.IntensityLevels == 1 || !entry.HasConverter) {
			return(-1);
		}
		return(idx);
	};

	std::string_view const trimmed = Trim_Ascii(text_key);
	if (!trimmed.empty()) {
		for (int i = 0; i < scheme_count; ++i) {
			SchemeEntry const entry = fetch(i);
			if (entry.IntensityLevels != 1 && entry.HasConverter && Equals_Ignore_Case(entry.Name, trimmed)) {
				return(i);
			}
		}
		int color_index = -1;
		if (Parse_NonNegative_Int(trimmed, color_index)) {
			return(resolve_color_index(color_index));
		}
		return(-1);
	}
	return(resolve_color_index(numeric_fallback));
}

}
