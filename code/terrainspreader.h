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
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <utility>
#include <vector>

namespace TerrainSpreader {

inline constexpr int MAX_RANGE = 32;

struct Config
{
	int Range = 1;
	int StageMin = 5;
	int StageMax = 5;
	double StageFalloff = 0.0;
	int CountMin = 1;
	int CountMax = 1;
	bool Scattered = false;
};

constexpr bool Is_Default(Config const & cfg)
{
	return(cfg.Range == 1
		&& cfg.StageMin == 5
		&& cfg.StageMax == 5
		&& cfg.StageFalloff == 0.0
		&& cfg.CountMin == 1
		&& cfg.CountMax == 1
		&& !cfg.Scattered);
}

inline Config Sanitize(Config cfg)
{
	cfg.Range = std::clamp(cfg.Range, 0, MAX_RANGE);
	cfg.StageMin = std::max(0, cfg.StageMin);
	cfg.StageMax = std::max(0, cfg.StageMax);
	if (cfg.StageMin > cfg.StageMax) {
		std::swap(cfg.StageMin, cfg.StageMax);
	}
	cfg.CountMin = std::max(0, cfg.CountMin);
	cfg.CountMax = std::max(0, cfg.CountMax);
	if (cfg.CountMin > cfg.CountMax) {
		std::swap(cfg.CountMin, cfg.CountMax);
	}
	if (!std::isfinite(cfg.StageFalloff) || cfg.StageFalloff < 0.0) {
		cfg.StageFalloff = 0.0;
	}
	return(cfg);
}

// Parses "min,max" or "single" (sets both min and max). Empty or malformed input leaves defaults.
inline bool Parse_Pair(char const * text, int def_min, int def_max, int & out_min, int & out_max)
{
	out_min = def_min;
	out_max = def_max;
	if (text == nullptr) {
		return(false);
	}
	char const * p = text;
	while (*p != '\0' && std::isspace(static_cast<unsigned char>(*p))) {
		p++;
	}
	if (*p == '\0') {
		return(false);
	}
	char * end1 = nullptr;
	long const first = std::strtol(p, &end1, 10);
	if (end1 == p) {
		return(false);
	}
	char const * q = end1;
	while (*q != '\0' && std::isspace(static_cast<unsigned char>(*q))) {
		q++;
	}
	if (*q == '\0') {
		out_min = static_cast<int>(first);
		out_max = static_cast<int>(first);
		return(true);
	}
	if (*q != ',') {
		return(false);
	}
	q++;
	while (*q != '\0' && std::isspace(static_cast<unsigned char>(*q))) {
		q++;
	}
	char * end2 = nullptr;
	long const second = std::strtol(q, &end2, 10);
	if (end2 == q) {
		out_min = static_cast<int>(first);
		out_max = static_cast<int>(first);
		return(true);
	}
	out_min = static_cast<int>(first);
	out_max = static_cast<int>(second);
	return(true);
}

inline int Stage_For_Ring(int rolled_stage, double falloff, int ring, int frame_count)
{
	int const max_stage = std::max(0, frame_count - 1);
	double const safe_falloff = (!std::isfinite(falloff) || falloff < 0.0) ? 0.0 : falloff;
	int const safe_ring = std::max(0, ring);
	int const adjusted = static_cast<int>(std::floor(double(rolled_stage) - safe_falloff * double(safe_ring) + 1e-9));
	return(std::clamp(adjusted, 0, max_stage));
}

constexpr bool In_Disc(int dx, int dy, int r)
{
	return(r >= 0 && (dx * dx + dy * dy) <= (r * r));
}

constexpr bool In_Ring(int dx, int dy, int r)
{
	if (r <= 0) {
		return(dx == 0 && dy == 0);
	}
	double const d2 = double(dx * dx + dy * dy);
	double const r_min = double(r) - 0.5;
	double const r_max = double(r) + 0.5;
	return(d2 >= r_min * r_min && d2 < r_max * r_max);
}

template <typename T, typename RandRangeFn>
void Deterministic_Shuffle(std::vector<T> & items, RandRangeFn && rand_inclusive)
{
	for (size_t i = items.size(); i > 1; i--) {
		size_t const j = static_cast<size_t>(rand_inclusive(0, static_cast<int>(i - 1)));
		std::swap(items[i - 1], items[j]);
	}
}

}
