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
#include <cstdlib>
#include <string>
#include <string_view>

namespace ScenVarStore {

inline constexpr int LEGACY_FLAG_COUNT = 50;
inline constexpr int EXTENDED_FLAG_COUNT = 500;
inline constexpr size_t MAX_VAR_NAME_BUFFER = 40;

inline constexpr int EV_GLOBAL_SET = 27;
inline constexpr int EV_GLOBAL_CLEAR = 28;
inline constexpr int EV_LOCAL_SET = 36;
inline constexpr int EV_LOCAL_CLEAR = 37;
inline constexpr int EV_COMPARE_FIRST = 56;
inline constexpr int EV_COMPARE_LAST = 79;

struct ParsedVarEntry
{
	int Index = -1;
	std::string Name;
	int InitialValue = 0;
	bool HasInitialValue = false;
	bool Valid = false;
};

inline bool Equals_CI(std::string_view a, std::string_view b)
{
	if (a.size() != b.size()) {
		return(false);
	}
	for (size_t i = 0; i < a.size(); i++) {
		if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
			return(false);
		}
	}
	return(true);
}

inline std::string_view Trim(std::string_view view)
{
	while (!view.empty() && std::isspace(static_cast<unsigned char>(view.front()))) {
		view.remove_prefix(1);
	}
	while (!view.empty() && std::isspace(static_cast<unsigned char>(view.back()))) {
		view.remove_suffix(1);
	}
	return(view);
}

// Parses a non-negative decimal variable index strictly in [0, max_count - 1].
inline int Parse_Index(char const * key, int max_count)
{
	if (key == nullptr || max_count <= 0) {
		return(-1);
	}
	char const * p = key;
	while (*p != '\0' && std::isspace(static_cast<unsigned char>(*p))) {
		p++;
	}
	if (*p == '\0' || !std::isdigit(static_cast<unsigned char>(*p))) {
		return(-1);
	}
	long long value = 0;
	while (*p != '\0' && std::isdigit(static_cast<unsigned char>(*p))) {
		value = value * 10 + (*p - '0');
		if (value >= max_count) {
			return(-1);
		}
		p++;
	}
	while (*p != '\0' && std::isspace(static_cast<unsigned char>(*p))) {
		p++;
	}
	if (*p != '\0') {
		return(-1);
	}
	return(static_cast<int>(value));
}

// Parses a named global or local variable entry while rejecting missing or overlong names.
inline ParsedVarEntry Parse_Named_Entry(char const * key, char const * raw_value, int max_count, bool allow_initial_value)
{
	ParsedVarEntry result;
	result.Index = Parse_Index(key, max_count);
	if (result.Index < 0 || raw_value == nullptr) {
		return(result);
	}

	std::string_view full(raw_value);
	std::string_view name_part = full;
	std::string_view init_part;
	bool has_comma = false;
	if (allow_initial_value) {
		size_t const comma = full.find(',');
		if (comma != std::string_view::npos) {
			name_part = full.substr(0, comma);
			init_part = Trim(full.substr(comma + 1));
			has_comma = true;
		}
	}

	name_part = Trim(name_part);
	if (name_part.empty() || name_part.size() >= MAX_VAR_NAME_BUFFER) {
		return(result);
	}

	result.Name.assign(name_part);
	if (has_comma && !init_part.empty()) {
		std::string tmp(init_part);
		char * endp = nullptr;
		long long const parsed = std::strtoll(tmp.c_str(), &endp, 10);
		if (endp != tmp.c_str()) {
			while (*endp != '\0' && std::isspace(static_cast<unsigned char>(*endp))) {
				endp++;
			}
			if (*endp == '\0') {
				if (parsed < INT_MIN) {
					result.InitialValue = INT_MIN;
				} else if (parsed > INT_MAX) {
					result.InitialValue = INT_MAX;
				} else {
					result.InitialValue = static_cast<int>(parsed);
				}
				result.HasInitialValue = true;
			}
		}
	}
	result.Valid = true;
	return(result);
}

// Parses a spawn.ini GlobalFlag entry accepting booleans or signed 32-bit integers.
inline int Parse_Spawner_Flag(char const * raw_value)
{
	if (raw_value == nullptr) {
		return(0);
	}
	std::string_view const trimmed = Trim(raw_value);
	if (trimmed.empty()) {
		return(0);
	}
	if (Equals_CI(trimmed, "yes") || Equals_CI(trimmed, "true") || Equals_CI(trimmed, "on")) {
		return(1);
	}
	if (Equals_CI(trimmed, "no") || Equals_CI(trimmed, "false") || Equals_CI(trimmed, "off")) {
		return(0);
	}
	std::string tmp(trimmed);
	char * endp = nullptr;
	long long const parsed = std::strtoll(tmp.c_str(), &endp, 10);
	if (endp == tmp.c_str()) {
		return(0);
	}
	while (*endp != '\0' && std::isspace(static_cast<unsigned char>(*endp))) {
		endp++;
	}
	if (*endp != '\0') {
		return(0);
	}
	if (parsed < INT_MIN) {
		return(INT_MIN);
	}
	if (parsed > INT_MAX) {
		return(INT_MAX);
	}
	return(static_cast<int>(parsed));
}

constexpr bool Event_Links_Global(int event_id, int data_val, int data2, int data3, int target_global)
{
	if ((event_id == EV_GLOBAL_SET || event_id == EV_GLOBAL_CLEAR) && data_val == target_global) {
		return(true);
	}
	if (event_id >= EV_COMPARE_FIRST && event_id <= EV_COMPARE_LAST) {
		int const index = event_id - EV_COMPARE_FIRST;
		bool const is_local = index >= 12;
		int const group = (index % 12) / 3;
		int const operand_kind = index % 3;
		int const rhs = (group == 0) ? data3 : data2;
		if (!is_local && data_val == target_global) {
			return(true);
		}
		if (operand_kind == 1 && rhs == target_global) {
			return(true);
		}
	}
	return(false);
}

constexpr bool Event_Links_Local(int event_id, int data_val, int data2, int data3, int target_local)
{
	if ((event_id == EV_LOCAL_SET || event_id == EV_LOCAL_CLEAR) && data_val == target_local) {
		return(true);
	}
	if (event_id >= EV_COMPARE_FIRST && event_id <= EV_COMPARE_LAST) {
		int const index = event_id - EV_COMPARE_FIRST;
		bool const is_local = index >= 12;
		int const group = (index % 12) / 3;
		int const operand_kind = index % 3;
		int const rhs = (group == 0) ? data3 : data2;
		if (is_local && data_val == target_local) {
			return(true);
		}
		if (operand_kind == 2 && rhs == target_local) {
			return(true);
		}
	}
	return(false);
}

}
