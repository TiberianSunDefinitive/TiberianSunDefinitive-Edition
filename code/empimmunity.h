/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <optional>

// ImmuneToEMP= is unset, yes or no. Unset, a structure or vehicle follows IsCoreDefender and
// anything else is not immune.
namespace EMPImmunity
{
	inline bool Resolve(std::optional<bool> setting, bool core_defender)
	{
		return(setting.value_or(core_defender));
	}

	// Saves before SaveStamps::Immunity_Tristate stored a plain flag. Yes stays yes. No means the
	// key was absent or off, and a core defender was immune whatever the flag said, so it becomes unset.
	inline std::optional<bool> From_Legacy_Flag(bool flag)
	{
		if (flag) {
			return(true);
		}
		return(std::nullopt);
	}
}
