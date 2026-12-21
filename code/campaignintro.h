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
#include <string>
#include <string_view>

namespace CampaignIntro {

inline bool Equals_ICase(std::string_view a, std::string_view b) noexcept
{
	if (a.size() != b.size()) {
		return false;
	}
	for (std::size_t i = 0; i < a.size(); i++) {
		if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
			return false;
		}
	}
	return true;
}

inline std::string Normalize_Movie_Name(char const * raw)
{
	if (raw == nullptr) {
		return {};
	}
	std::string_view view(raw);
	while (!view.empty() && std::isspace(static_cast<unsigned char>(view.front()))) {
		view.remove_prefix(1);
	}
	while (!view.empty() && std::isspace(static_cast<unsigned char>(view.back()))) {
		view.remove_suffix(1);
	}
	if (view.empty() || Equals_ICase(view, "none")) {
		return {};
	}
	if (view.find('/') != std::string_view::npos
		|| view.find('\\') != std::string_view::npos
		|| view.find(':') != std::string_view::npos
		|| view.find("..") != std::string_view::npos) {
		return {};
	}
	std::string result(view);
	if (result.size() < 4 || !Equals_ICase(std::string_view(result).substr(result.size() - 4), ".VQA")) {
		result += ".VQA";
	}
	return result;
}

inline constexpr bool Eligible_For_CD_Fallback(int cd_number) noexcept
{
	return cd_number >= 0 && cd_number < 2;
}

inline char const * Select_Campaign_Intro(
	char const * custom_movie,
	bool custom_available,
	int cd_number,
	char const * fallback_movie) noexcept
{
	if (custom_movie != nullptr && custom_movie[0] != '\0' && custom_available) {
		return custom_movie;
	}
	if (Eligible_For_CD_Fallback(cd_number) && fallback_movie != nullptr && fallback_movie[0] != '\0') {
		return fallback_movie;
	}
	return nullptr;
}

inline int Collect_Menu_Intros(
	char const * side0,
	bool side0_available,
	char const * side1,
	bool side1_available,
	char const * (&out)[2]) noexcept
{
	int count = 0;
	if (side0 != nullptr && side0[0] != '\0' && side0_available) {
		out[count++] = side0;
	}
	if (side1 != nullptr && side1[0] != '\0' && side1_available) {
		bool const duplicate = (count > 0 && Equals_ICase(out[0], side1));
		if (!duplicate) {
			out[count++] = side1;
		}
	}
	return count;
}

}
