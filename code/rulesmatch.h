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

/*
 * Folds the identities of the data that decides what a match computes into one 32 bit value. Two
 * machines that agree on every part get the same value, and a change to any part, or to the order
 * of the parts, changes it. The caller supplies the parts: the INI digests, the ruleset and mode
 * ids, and the build.
 */

namespace RulesMatch {

/// Folds one 32 bit part into a running value.
inline constexpr unsigned int Fold(unsigned int value, unsigned int part)
{
	for (int shift = 0; shift < 32; shift += 8) {
		value ^= (part >> shift) & 0xFFu;
		value *= 16777619u;
	}
	return(value);
}

/// Folds a text into a running value, case-insensitively for ASCII, with its length so that two
/// adjacent texts cannot trade characters unnoticed.
inline unsigned int Fold_Text(unsigned int value, char const * text)
{
	std::size_t length = 0;
	for (; text != nullptr && text[length] != '\0'; length++) {
		unsigned int c = static_cast<unsigned char>(text[length]);
		if (c >= 'a' && c <= 'z') {
			c -= 'a' - 'A';
		}
		value ^= c;
		value *= 16777619u;
	}
	return(Fold(value, static_cast<unsigned int>(length)));
}

inline constexpr unsigned int Seed = 2166136261u;

/// The identity of the map of a match. A random map's file holds only its settings, so the checksum of the ground
/// each machine built from them is part of it; 0 stands for a map that is read rather than built.
inline constexpr unsigned int Map_Identity(unsigned int file_digest, unsigned long long ground)
{
	if (ground == 0) return(file_digest);
	return(Fold(Fold(file_digest, (unsigned int)ground), (unsigned int)(ground >> 32)));
}

}
