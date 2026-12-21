/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstddef>
#include <string>

namespace DeployBrand {

inline constexpr char const * DEFAULT_WINDOW_TITLE = "Tiberian Sun";
inline constexpr std::size_t MAX_NAME_LEN = 96;
inline constexpr std::size_t MAX_VERSION_LEN = 48;

inline std::string Sanitize_Field(char const * raw, std::size_t max_len)
{
	if (raw == nullptr || max_len == 0) {
		return {};
	}
	std::string out;
	for (unsigned char const * p = reinterpret_cast<unsigned char const *>(raw); *p != '\0'; ++p) {
		char ch = static_cast<char>(*p);
		if (*p < 0x20u || *p == 0x7Fu) {
			ch = ' ';
		}
		if (ch == ' ' && out.empty()) {
			continue;
		}
		out.push_back(ch);
	}
	while (!out.empty() && out.back() == ' ') {
		out.pop_back();
	}
	if (out.size() > max_len) {
		out.resize(max_len);
		while (!out.empty() && out.back() == ' ') {
			out.pop_back();
		}
	}
	return out;
}

inline std::string Format_Window_Title(std::string const & project_name, std::string const & project_version)
{
	if (project_name.empty()) {
		return DEFAULT_WINDOW_TITLE;
	}
	if (project_version.empty()) {
		return project_name;
	}
	return project_name + " " + project_version;
}

inline std::string Format_Diagnostic_Label(std::string const & project_name, std::string const & project_version)
{
	if (project_name.empty() && project_version.empty()) {
		return {};
	}
	if (project_name.empty()) {
		return project_version;
	}
	if (project_version.empty()) {
		return project_name;
	}
	return project_name + " (" + project_version + ")";
}

}
