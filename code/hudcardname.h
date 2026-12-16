/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The name under a build card (queue/w2/port-3250-map-sidebar.md C3). The name is shown in capitals, right-aligned inside
// the card. It stands on one line at 18 units, shrinking to 16; a name that does not fit even then is broken at a space
// into two lines at 15 units, shrinking to a floor of 12. It never scrolls. Pure: the measuring is passed in as a
// function of the text and the size, so that the split can be tested without a canvas.

#pragma once

#include <algorithm>
#include <cctype>
#include <string>

namespace HudCardName {

float const ONE_LINE_SIZE = 18.0f;
float const ONE_LINE_FLOOR = 16.0f;
float const TWO_LINE_SIZE = 15.0f;
float const TWO_LINE_FLOOR = 12.0f;

struct Layout {
	std::string First;		// The only line, or the upper one.
	std::string Second;		// Empty on one line.
	float Size = 0.0f;
	bool Fits = true;		// False when even the floor size leaves a word wider than the room (the line is clipped).
};

inline std::string Upper(char const * text)
{
	std::string out = (text != nullptr) ? text : "";
	for (char & c : out) {
		if ((unsigned char)c < 0x80) {
			c = (char)std::toupper((unsigned char)c);
		}
	}
	return(out);
}

// Lays a name out in a room. Measure(text, size) gives the width of a text at a size.
template<typename Measure>
Layout Lay_Out(char const * name, float room, Measure measure)
{
	Layout out;
	std::string text = Upper(name);

	for (float size = ONE_LINE_SIZE; size >= ONE_LINE_FLOOR; size -= 1.0f) {
		if (measure(text.c_str(), size) <= room) {
			out.First = text;
			out.Size = size;
			return(out);
		}
	}

	// Candidate breaks: each space. The best is the one whose wider line is narrowest (a balanced split).
	std::string bestfirst, bestsecond;
	float bestwidth = 0.0f;
	bool have = false;
	for (size_t at = 0; at < text.size(); at++) {
		if (text[at] != ' ' || at == 0 || at + 1 >= text.size() || text[at + 1] == ' ') continue;
		std::string first = text.substr(0, at);
		std::string second = text.substr(at + 1);
		float wide = std::max(measure(first.c_str(), TWO_LINE_SIZE), measure(second.c_str(), TWO_LINE_SIZE));
		if (!have || wide < bestwidth) {
			have = true;
			bestwidth = wide;
			bestfirst = first;
			bestsecond = second;
		}
	}

	if (!have) {
		// One word: one line, as large as fits down to the two-line floor.
		float size = TWO_LINE_SIZE;
		while (size > TWO_LINE_FLOOR && measure(text.c_str(), size) > room) size -= 1.0f;
		out.First = text;
		out.Size = size;
		out.Fits = (measure(text.c_str(), size) <= room);
		return(out);
	}

	float size = TWO_LINE_SIZE;
	while (size > TWO_LINE_FLOOR && (measure(bestfirst.c_str(), size) > room || measure(bestsecond.c_str(), size) > room)) {
		size -= 1.0f;
	}
	out.First = bestfirst;
	out.Second = bestsecond;
	out.Size = size;
	out.Fits = (measure(bestfirst.c_str(), size) <= room && measure(bestsecond.c_str(), size) <= room);
	return(out);
}

}
