/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdlib>
#include <cstring>
#include <vector>

class ShellCanvasClass;

// The small line icons of the HUD's arch menus (taunts and quick replies) and of the quick reply page in the options.
// Each is a few paths in a box of about 22 units centred on (0, 0), y downwards, written as M, L, C and Z with absolute
// coordinates; a filled path is also stroked. The table and the path reader are pure; only Hud_Icon_Draw draws.
namespace HudIcon
{
	struct PartType
	{
		bool Fill;
		float Width;			// The stroke, in the icon's own units.
		char const * Path;		// nullptr ends the list.
	};

	int const MAX_PARTS = 4;

	struct IconType
	{
		char const * Name;		// As written in TAUNTS.INI and SUN.INI.
		PartType Parts[MAX_PARTS + 1];
	};

	inline IconType const Table[] = {
	{"check", {{false, 3.4f, "M-9 0L-3 7L9 -7"}}},
	{"cross", {{false, 3.4f, "M-7 -7L7 7M7 -7L-7 7"}}},
	{"heart", {{true, 2.2f, "M0 9C-15 -1 -9 -10 -4 -8.5C-1.5 -8 0 -5 0 -5C0 -5 1.5 -8 4 -8.5C9 -10 15 -1 0 9Z"}}},
	{"sad", {{false, 2.2f, "M-9.5 0C-9.5 -5.25 -5.25 -9.5 0 -9.5C5.25 -9.5 9.5 -5.25 9.5 0C9.5 5.25 5.25 9.5 0 9.5C-5.25 9.5 -9.5 5.25 -9.5 0Z"},
		{true, 2.2f, "M-4.3 -2.6C-4.3 -3.1 -3.9 -3.5 -3.4 -3.5C-2.9 -3.5 -2.5 -3.1 -2.5 -2.6C-2.5 -2.1 -2.9 -1.7 -3.4 -1.7C-3.9 -1.7 -4.3 -2.1 -4.3 -2.6Z"},
		{true, 2.2f, "M2.5 -2.6C2.5 -3.1 2.9 -3.5 3.4 -3.5C3.9 -3.5 4.3 -3.1 4.3 -2.6C4.3 -2.1 3.9 -1.7 3.4 -1.7C2.9 -1.7 2.5 -2.1 2.5 -2.6Z"},
		{false, 2.2f, "M-4.2 5.4C-2 2.4 2 2.4 4.2 5.4"}}},
	{"clock", {{false, 2.2f, "M-9.5 0C-9.5 -5.25 -5.25 -9.5 0 -9.5C5.25 -9.5 9.5 -5.25 9.5 0C9.5 5.25 5.25 9.5 0 9.5C-5.25 9.5 -9.5 5.25 -9.5 0Z"},
		{false, 2.2f, "M0 -5.5L0 0L4 3"}}},
	{"go", {{false, 3.0f, "M-10 0L8 0M1 -7L8.5 0L1 7"}}},
	{"help", {{false, 2.2f, "M-9.5 0C-9.5 -5.25 -5.25 -9.5 0 -9.5C5.25 -9.5 9.5 -5.25 9.5 0C9.5 5.25 5.25 9.5 0 9.5C-5.25 9.5 -9.5 5.25 -9.5 0Z"},
		{false, 3.0f, "M0 -5L0 1M0 4.6L0 5"}}},
	{"aim", {{false, 2.2f, "M-6.5 0C-6.5 -3.59 -3.59 -6.5 0 -6.5C3.59 -6.5 6.5 -3.59 6.5 0C6.5 3.59 3.59 6.5 0 6.5C-3.59 6.5 -6.5 3.59 -6.5 0Z"},
		{false, 2.2f, "M0 -11L0 -4M0 4L0 11M-11 0L-4 0M4 0L11 0"}}},
	{"back", {{false, 2.8f, "M-9 -3.5L3 -3.5C6.18 -3.5 8.75 -0.93 8.75 2.25C8.75 5.43 6.18 8 3 8L-4 8M-4 -9L-9.5 -3.5L-4 2"}}},
	{"star", {{true, 2.2f, "M0 -10.5L2.6 -3.6L10 -3.2L4.2 1.4L6.2 8.5L0 4.4L-6.2 8.5L-4.2 1.4L-10 -3.2L-2.6 -3.6Z"}}},
	{"cup", {{true, 2.2f, "M-5 -9L5 -9L5 -3C5 -0.24 2.76 2 0 2C-2.76 2 -5 -0.24 -5 -3Z"},
		{false, 2.2f, "M0 2L0 7M-5 9L5 9M-5 -7L-9.5 -7C-9.5 -3 -7.5 -1.5 -5 -1.5M5 -7L9.5 -7C9.5 -3 7.5 -1.5 5 -1.5"}}},
	{"shield", {{false, 2.2f, "M0 -9.5L8 -6.5L8 0C8 5.5 3.5 8.5 0 9.5C-3.5 8.5 -8 5.5 -8 0L-8 -6.5Z"}}},
	{"flag", {{false, 2.2f, "M-7 10L-7 -9"},
		{true, 2.2f, "M-7 -9L9 -9L5 -3.5L9 2L-7 2Z"}}},
	{"eye", {{false, 2.2f, "M-11 0C-6 -7.5 6 -7.5 11 0C6 7.5 -6 7.5 -11 0Z"},
		{true, 2.2f, "M-3 0C-3 -1.66 -1.66 -3 0 -3C1.66 -3 3 -1.66 3 0C3 1.66 1.66 3 0 3C-1.66 3 -3 1.66 -3 0Z"}}},
	{"skull", {{false, 2.2f, "M-8.5 -2C-8.5 -6.42 -4.69 -10 0 -10C4.69 -10 8.5 -6.42 8.5 -2C8.5 2 6.5 3 5 4L5 9L-5 9L-5 4C-6.5 3 -8.5 2 -8.5 -2ZM-1.6 9L-1.6 6M1.6 9L1.6 6"},
		{true, 2.2f, "M-5.3 -1C-5.3 -2.05 -4.45 -2.9 -3.4 -2.9C-2.35 -2.9 -1.5 -2.05 -1.5 -1C-1.5 0.05 -2.35 0.9 -3.4 0.9C-4.45 0.9 -5.3 0.05 -5.3 -1Z"},
		{true, 2.2f, "M1.5 -1C1.5 -2.05 2.35 -2.9 3.4 -2.9C4.45 -2.9 5.3 -2.05 5.3 -1C5.3 0.05 4.45 0.9 3.4 0.9C2.35 0.9 1.5 0.05 1.5 -1Z"}}},
	{"burst", {{true, 2.2f, "M0 -11L1.8 -4.2L7.8 -7.8L4.2 -1.8L11 0L4.2 1.8L7.8 7.8L1.8 4.2L0 11L-1.8 4.2L-7.8 7.8L-4.2 1.8L-11 0L-4.2 -1.8L-7.8 -7.8L-1.8 -4.2Z"}}},
	{"laugh", {{false, 2.2f, "M-9.5 0C-9.5 -5.25 -5.25 -9.5 0 -9.5C5.25 -9.5 9.5 -5.25 9.5 0C9.5 5.25 5.25 9.5 0 9.5C-5.25 9.5 -9.5 5.25 -9.5 0Z"},
		{true, 2.2f, "M-4.3 -2.6C-4.3 -3.1 -3.9 -3.5 -3.4 -3.5C-2.9 -3.5 -2.5 -3.1 -2.5 -2.6C-2.5 -2.1 -2.9 -1.7 -3.4 -1.7C-3.9 -1.7 -4.3 -2.1 -4.3 -2.6Z"},
		{true, 2.2f, "M2.5 -2.6C2.5 -3.1 2.9 -3.5 3.4 -3.5C3.9 -3.5 4.3 -3.1 4.3 -2.6C4.3 -2.1 3.9 -1.7 3.4 -1.7C2.9 -1.7 2.5 -2.1 2.5 -2.6Z"},
		{true, 2.2f, "M-5 1.4L5 1.4C4.6 7.4 -4.6 7.4 -5 1.4Z"}}},
	{"hand", {{true, 2.8f, "M-5.5 2L-5.5 -5M-2 0L-2 -8.5M1.8 0L1.8 -8.5M5.4 1L5.4 -6M-5.5 2C-5.5 11 5.4 11 5.4 1L-5.5 0M-5.5 4L-9.5 0"}}},
	{"low", {{false, 3.0f, "M-8 -8L0 -1L8 -8M-8 1L0 8L8 1"}}},
	{"fall", {{false, 2.8f, "M-10 -7L-3 0L1 -3.5L9 7M9.5 0L9.5 7.5L2 7.5"}}},
	{"mark", {{false, 2.6f, "M-10 -4L-10 -10L-4 -10M4 -10L10 -10L10 -4M10 4L10 10L4 10M-4 10L-10 10L-10 4"},
		{true, 2.2f, "M-3.2 0C-3.2 -1.77 -1.77 -3.2 0 -3.2C1.77 -3.2 3.2 -1.77 3.2 0C3.2 1.77 1.77 3.2 0 3.2C-1.77 3.2 -3.2 1.77 -3.2 0Z"}}},
	{"nohuman", {{true, 2.2f, "M-3.4 -5.5C-3.4 -7.38 -1.88 -8.9 0 -8.9C1.88 -8.9 3.4 -7.38 3.4 -5.5C3.4 -3.62 1.88 -2.1 0 -2.1C-1.88 -2.1 -3.4 -3.62 -3.4 -5.5Z"},
		{true, 2.2f, "M-6 9C-6 0 6 0 6 9Z"},
		{false, 3.0f, "M-10 10L10 -10"}}},
	{"human", {{true, 2.2f, "M-4 -5.5C-4 -7.71 -2.21 -9.5 0 -9.5C2.21 -9.5 4 -7.71 4 -5.5C4 -3.29 2.21 -1.5 0 -1.5C-2.21 -1.5 -4 -3.29 -4 -5.5Z"},
		{true, 2.2f, "M-7.5 9.5C-7.5 -0.5 7.5 -0.5 7.5 9.5Z"}}},
	{"rad", {{true, 2.2f, "M-1.8 0C-1.8 -0.99 -0.99 -1.8 0 -1.8C0.99 -1.8 1.8 -0.99 1.8 0C1.8 0.99 0.99 1.8 0 1.8C-0.99 1.8 -1.8 0.99 -1.8 0Z"},
		{true, 1.0f, "M2 3.5L5 8.7C1.91 10.49 -1.91 10.49 -5 8.7L-2 3.5C-0.76 4.21 0.76 4.21 2 3.5ZM2 -3.5L5 -8.7C8.11 -6.91 10.01 -3.59 10 0L4 0C4.01 -1.44 3.25 -2.78 2 -3.5ZM-4 0L-10 0C-10.01 -3.59 -8.11 -6.91 -5 -8.7L-2 -3.5C-3.25 -2.78 -4.01 -1.44 -4 0Z"}}},
	{"timer", {{false, 2.2f, "M-8 1.5C-8 -2.92 -4.42 -6.5 0 -6.5C4.42 -6.5 8 -2.92 8 1.5C8 5.92 4.42 9.5 0 9.5C-4.42 9.5 -8 5.92 -8 1.5Z"},
		{false, 2.2f, "M-3 -10.5L3 -10.5M0 -3.5L0 1.5L3 3.5"}}},
	{"zzz", {{false, 2.8f, "M-10 -8.5L-2 -8.5L-10 0.5L-2 0.5M2 0L9.5 0L2 8.5L9.5 8.5"}}},
	{"drop", {{true, 2.2f, "M0 -10.5C6 -2 7 1 7 4C7 7.31 3.87 10 0 10C-3.87 10 -7 7.31 -7 4C-7 1 -6 -2 0 -10.5Z"}}},
	{"sweep", {{false, 2.2f, "M-9.5 0C-9.5 -5.25 -5.25 -9.5 0 -9.5C5.25 -9.5 9.5 -5.25 9.5 0C9.5 5.25 5.25 9.5 0 9.5C-5.25 9.5 -9.5 5.25 -9.5 0Z"},
		{false, 2.2f, "M-4.5 0C-4.5 -2.49 -2.49 -4.5 0 -4.5C2.49 -4.5 4.5 -2.49 4.5 0C4.5 2.49 2.49 4.5 0 4.5C-2.49 4.5 -4.5 2.49 -4.5 0Z"},
		{true, 2.2f, "M0 0L0 -9.5C3.39 -9.48 6.52 -7.65 8.2 -4.7Z"}}},
	{"run", {{true, 2.2f, "M1.3 -8.5C1.3 -9.72 2.28 -10.7 3.5 -10.7C4.72 -10.7 5.7 -9.72 5.7 -8.5C5.7 -7.28 4.72 -6.3 3.5 -6.3C2.28 -6.3 1.3 -7.28 1.3 -8.5Z"},
		{false, 2.6f, "M2 -4L-1 2L4 4.5L3 10.5M-1 2L-4 6.5L-9.5 6.5M2 -4L-4 -3.5L-6.5 0M2 -4L5.5 0L9.5 -1"}}},
	{"coin", {{true, 2.2f, "M-8.5 -5.5C-8.5 -7.43 -4.69 -9 0 -9C4.69 -9 8.5 -7.43 8.5 -5.5C8.5 -3.57 4.69 -2 0 -2C-4.69 -2 -8.5 -3.57 -8.5 -5.5Z"},
		{false, 2.4f, "M-8.5 -0.8C-8.5 4 8.5 4 8.5 -0.8"},
		{false, 2.4f, "M-8.5 4.6C-8.5 9.4 8.5 9.4 8.5 4.6"}}},
	{"bubble", {{true, 2.2f, "M-10 -8L10 -8L10 5L0 5L-5 10L-5 5L-10 5Z"}}},
	};

	int const COUNT = (int)(sizeof(Table) / sizeof(Table[0]));
	int const FALLBACK = COUNT - 1;		// The speech bubble, for a name that is not in the table.


	// The icon of that name, or -1.
	inline int Find(char const * name)
	{
		for (int index = 0; name != nullptr && index < COUNT; index++) {
			if (std::strcmp(Table[index].Name, name) == 0) {
				return(index);
			}
		}
		return(-1);
	}


	// One run of a path: x, y pairs, with curves cut into short lines.
	struct RunType
	{
		std::vector<float> XY;
		bool Closed = false;
	};


	inline std::vector<RunType> Flatten(char const * path)
	{
		int const STEPS = 8;
		std::vector<RunType> runs;
		float x = 0.0f;
		float y = 0.0f;
		char const * at = path;
		auto number = [&at]() -> float {
			char * end = nullptr;
			float const value = std::strtof(at, &end);
			at = end;
			return(value);
		};
		while (at != nullptr && *at != '\0') {
			char const verb = *at++;
			if (verb == 'M') {
				x = number();
				y = number();
				runs.push_back(RunType{});
				runs.back().XY = {x, y};
			} else if (runs.empty()) {
				break;
			} else if (verb == 'L') {
				x = number();
				y = number();
				runs.back().XY.insert(runs.back().XY.end(), {x, y});
			} else if (verb == 'C') {
				float v[6];
				for (float & value : v) {
					value = number();
				}
				for (int step = 1; step <= STEPS; step++) {
					float const t = (float)step / STEPS;
					float const s = 1.0f - t;
					runs.back().XY.push_back(s * s * s * x + 3.0f * s * s * t * v[0] + 3.0f * s * t * t * v[2] + t * t * t * v[4]);
					runs.back().XY.push_back(s * s * s * y + 3.0f * s * s * t * v[1] + 3.0f * s * t * t * v[3] + t * t * t * v[5]);
				}
				x = v[4];
				y = v[5];
			} else if (verb == 'Z') {
				runs.back().Closed = true;
			} else {
				break;
			}
		}
		return(runs);
	}
}


/// <summary>
/// Draws an icon centred on a point; scale is the size of one of its units. A number outside the table draws the
/// speech bubble.
/// </summary>
void Hud_Icon_Draw(ShellCanvasClass & canvas, int icon, float cx, float cy, float scale, unsigned rgb);
