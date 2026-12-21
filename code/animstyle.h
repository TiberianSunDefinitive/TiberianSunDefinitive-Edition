/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "layer.hh"

#include <cctype>

namespace AnimStyle {

inline constexpr int Resolve_ZAdjust(int caller_zadjust, int type_zadjust) noexcept
{
	return (caller_zadjust != 0) ? caller_zadjust : type_zadjust;
}

inline bool Match_Layer_Token(char const * start, char const * end, char const * token) noexcept
{
	char const * p = start;
	char const * t = token;
	while (p < end && *t != '\0') {
		unsigned char const c = static_cast<unsigned char>(*p++);
		if (std::tolower(c) != static_cast<unsigned char>(*t++)) {
			return false;
		}
	}
	return p == end && *t == '\0';
}

inline LayerType Parse_Layer_Name(char const * name, LayerType current) noexcept
{
	if (name == nullptr) {
		return current;
	}
	char const * start = name;
	while (*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n') {
		start++;
	}
	char const * end = start;
	while (*end != '\0') {
		end++;
	}
	while (end > start && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n')) {
		end--;
	}
	if (start == end) {
		return current;
	}
	if (Match_Layer_Token(start, end, "underground")) return LAYER_UNDERGROUND;
	if (Match_Layer_Token(start, end, "surface")) return LAYER_SURFACE;
	if (Match_Layer_Token(start, end, "ground")) return LAYER_GROUND;
	if (Match_Layer_Token(start, end, "air")) return LAYER_AIR;
	if (Match_Layer_Token(start, end, "top")) return LAYER_TOP;
	return current;
}

inline constexpr LayerType Resolve_Layer(bool is_attached, bool is_ground_layer, LayerType layer_override) noexcept
{
	if (is_attached) {
		return LAYER_GROUND;
	}
	if (layer_override >= LAYER_FIRST && layer_override < LAYER_COUNT) {
		return layer_override;
	}
	return is_ground_layer ? LAYER_GROUND : LAYER_AIR;
}

inline constexpr bool Uses_Flight_Level(bool is_ground_layer, LayerType layer_override) noexcept
{
	LayerType const layer = Resolve_Layer(false, is_ground_layer, layer_override);
	return layer == LAYER_AIR || layer == LAYER_TOP;
}

inline constexpr int Usable_Frame_Count(int total_frames, bool has_shadow) noexcept
{
	if (total_frames <= 0) {
		return 0;
	}
	if (!has_shadow || total_frames < 2) {
		return total_frames;
	}
	return total_frames / 2;
}

inline constexpr int Clamp_Stages_For_Shadow(int stages, int total_frames, bool has_shadow) noexcept
{
	if (!has_shadow || total_frames < 2) {
		return stages;
	}
	int const usable = total_frames / 2;
	if (stages <= 0 || stages > usable) {
		return usable;
	}
	return stages;
}

inline constexpr int Shadow_Frame_Index(
	int body_frame,
	int total_frames,
	bool has_shadow,
	bool is_tiled,
	bool is_flaming_guy) noexcept
{
	if (!has_shadow || is_tiled || is_flaming_guy || total_frames < 2) {
		return -1;
	}
	int const half = total_frames / 2;
	if (body_frame < 0 || body_frame >= half) {
		return -1;
	}
	return body_frame + half;
}

}
