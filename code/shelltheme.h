/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

enum ShellThemeMode {
	SHELL_THEME_UNASSIGNED = 0,
	SHELL_THEME_GDI = 1,
	SHELL_THEME_NOD = 2
};

// Auto follows the current profile's World Domination Tour side.
constexpr ShellThemeMode Shell_Resolve_Theme_Option(int option_value, int tourside)
{
	switch (option_value) {
		case 1: return(SHELL_THEME_UNASSIGNED);
		case 2: return(SHELL_THEME_GDI);
		case 3: return(SHELL_THEME_NOD);
		case 0:
		default:
			if (tourside == 3 || tourside == 5) return(SHELL_THEME_NOD);
			if (tourside == 2) return(SHELL_THEME_GDI);
			return(SHELL_THEME_UNASSIGNED);
	}
}


constexpr char const * Shell_Intro_Stem(ShellThemeMode theme)
{
	switch (theme) {
		case SHELL_THEME_GDI: return("Startup-GDI");
		case SHELL_THEME_NOD: return("Startup-Nod");
		default: return("Startup-Green");
	}
}
