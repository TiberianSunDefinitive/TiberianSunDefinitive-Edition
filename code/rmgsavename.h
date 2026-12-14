/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Names of the generated maps the player saves. Each saved map is its own file (named from its settings);
// the name is what the map list shows, so two different maps must not share one.

#pragma once

#include <cctype>
#include <string>
#include <vector>

namespace RMGSaveName {

inline bool Same(std::string const & a, std::string const & b)
{
	if (a.size() != b.size()) {
		return(false);
	}
	for (size_t index = 0; index < a.size(); index++) {
		if (std::tolower((unsigned char)a[index]) != std::tolower((unsigned char)b[index])) {
			return(false);
		}
	}
	return(true);
}


// The name itself when no other saved map uses it, otherwise the name with " (2)", " (3)" ... added.
// 'others' are the names of the saved maps kept in other files; case does not tell names apart.
inline std::string Unique(std::string const & name, std::vector<std::string> const & others)
{
	auto taken = [&others](std::string const & candidate) {
		for (std::string const & other : others) {
			if (Same(other, candidate)) {
				return(true);
			}
		}
		return(false);
	};
	if (!taken(name)) {
		return(name);
	}
	for (int number = 2; ; number++) {
		std::string const candidate = name + " (" + std::to_string(number) + ")";
		if (!taken(candidate)) {
			return(candidate);
		}
	}
}

}
