/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "theme.hh"

namespace DropshipUI {

inline constexpr char const * START_INSTRUCTION = "PRESS SPACE TO LAUNCH";

inline constexpr ThemeType Select_Theme(ThemeType dshpload_theme, ThemeType maps_theme) noexcept
{
	return (dshpload_theme != THEME_NONE) ? dshpload_theme : maps_theme;
}

inline constexpr bool Should_Stop_Music(ThemeType started_theme) noexcept
{
	return started_theme != THEME_NONE;
}

}
