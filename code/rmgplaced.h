/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How many tech structures and veinhole monsters a random map got, for the generator page: a crowded map takes fewer
// than asked, and a mirrored one takes them in sets. The numbers are kept beside the map's cached picture.

#pragma once

#include <cstdio>
#include <string>

namespace RMGPlaced {

struct Counts {
	int Tech = -1;			// -1 while not known.
	int Veinholes = -1;
};


inline std::string Text(Counts const & counts)
{
	return("tech=" + std::to_string(counts.Tech) + " veinholes=" + std::to_string(counts.Veinholes));
}


inline Counts Parse(char const * text)
{
	Counts counts;
	if (text == nullptr || std::sscanf(text, "tech=%d veinholes=%d", &counts.Tech, &counts.Veinholes) != 2) {
		return(Counts());
	}
	return(counts);
}


// The number asked for, and an arrow to the number placed where it is another.
inline std::string Shown(int asked, int placed)
{
	std::string text = std::to_string(asked);
	if (placed >= 0 && placed != asked) {
		text += "\xE2\x86\x92" + std::to_string(placed);
	}
	return(text);
}

}
