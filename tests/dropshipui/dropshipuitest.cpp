/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #439 (dropship loadout instruction and music).

#include "dropshipui.h"

#include <cctype>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

std::string Read_File(char const * relative_path)
{
	std::string const full = std::string(OPENTS_SOURCE_DIR) + "/" + relative_path;
	std::ifstream file(full, std::ios::binary);
	if (!file) {
		return {};
	}
	return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

std::string To_Lower(char const * s)
{
	std::string out;
	if (s == nullptr) {
		return out;
	}
	for (unsigned char const * p = reinterpret_cast<unsigned char const *>(s); *p != '\0'; ++p) {
		out.push_back(static_cast<char>(std::tolower(*p)));
	}
	return out;
}

void Test_Theme_And_Instruction(void)
{
	ThemeType const dshpload = static_cast<ThemeType>(3);
	ThemeType const maps = static_cast<ThemeType>(7);
	Check(DropshipUI::Select_Theme(dshpload, maps) == dshpload, "DSHPLOAD preferred over MAPS");
	Check(DropshipUI::Select_Theme(dshpload, THEME_NONE) == dshpload, "DSHPLOAD used when MAPS missing");
	Check(DropshipUI::Select_Theme(THEME_NONE, maps) == maps, "MAPS used when DSHPLOAD missing");
	Check(DropshipUI::Select_Theme(THEME_NONE, THEME_NONE) == THEME_NONE, "returns THEME_NONE when both missing");
	Check(DropshipUI::Should_Stop_Music(dshpload), "stops music when a theme started");
	Check(!DropshipUI::Should_Stop_Music(THEME_NONE), "skips stopping music when no theme started");

	std::string const text = To_Lower(DropshipUI::START_INSTRUCTION);
	Check(!text.empty() && text.find("space") != std::string::npos && text.find("vinifera") == std::string::npos,
		"start instruction is non-empty, names Space, and carries no Vinifera branding");
}

void Test_Source_Contracts(void)
{
	std::string const ds = Read_File("code/dropship.cpp");
	Check(ds.find("DropshipUI::Select_Theme(Theme.Playlist_Theme(\"DSHPLOAD\"), Theme.Playlist_Theme(\"MAPS\"))") != std::string::npos
		&& ds.find("Theme.Queue_Song(loadout_theme);") != std::string::npos
		&& ds.find("DropshipUI::START_INSTRUCTION") != std::string::npos
		&& ds.find("DropshipUI::Should_Stop_Music(loadout_theme)") != std::string::npos
		&& ds.find("Theme.Stop(false);") != std::string::npos,
		"dropship.cpp queues DSHPLOAD/MAPS, draws start instruction, and stops theme on exit");
}

}

int main(void)
{
	Test_Theme_And_Instruction();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
