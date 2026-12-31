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

/*
 * The light on the models of the veins (presentation only; tests/veinlight). Their paint is that of a clear noon, so what they take is the
 * light of their cell now as a share of the light the same cell has at noon: the ground beside them darkens and turns blue by the same factor.
 */
namespace VeinLight {

// brightness: the cell's ground now, 1000 is full light. tint: its colour, 1000 is none. ambient: of a clear noon on this map, percent.
// height, level, ground: the cell's height and what the map gives a level of it and takes off everywhere, in thousandths.
inline void Share(int brightness, int const (&tint)[3], int ambient, int height, int level, int ground, float (&out)[3])
{
	int const noon = std::max(ambient * 10 + height * (level * std::clamp(ambient, 20, 100) / 100) - ground, 100);
	for (int c = 0; c < 3; ++c) {
		out[c] = std::clamp(float(brightness) / float(noon) * float(tint[c]) / 1000.0f, 0.0f, 2.0f);
	}
}

}
