/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "hudhead.h"
#include "hudicons.h"
#include "hudskin.h"

#include <cstdio>
#include <cstring>

static int Failures = 0;

#define CHECK(expr) \
	do { \
		if (!(expr)) { \
			std::printf("FAIL: %s at %s:%d\n", #expr, __FILE__, __LINE__); \
			Failures++; \
		} \
	} while (0)

int main(int, char **)
{
	// The table's order is the engine's (HudGlyphType in hud.cpp), then the four build tabs, then the 13 weather icons
	// of the head (round 3, H8) in the order of WeatherWord::Word.
	static char const * const order[] = {
		"REPAIR", "SELL", "POWER", "WAY", "GEAR", "BARRACKS", "TURRET", "INF", "TANK", "UP", "DOWN", "GDI", "NOD",
		"FLAGS", "CHAT", "GUARD", "STOP", "SCATTER", "DEPLOY", "GROUP", "BEACON", "TAUNT", "ATTACKMOVE", "HOLDGROUND",
		"REVERSE", "EYE", "SCOUT", "PRONE", "AGGRESSIVE", "HOLDFIRE",
		"TAB_STRUCTURES", "TAB_DEFENCES", "TAB_INFANTRY", "TAB_VEHICLES",
		"WX_CLEAR", "WX_OVERCAST", "WX_LIGHT_RAIN", "WX_HEAVY_RAIN", "WX_SNOW", "WX_HEAVY_SNOW", "WX_THUNDERSTORM",
		"WX_ION_STORM", "WX_DUST_STORM", "WX_BLIZZARD", "WX_FOG", "WX_SPORES", "WX_EVENT",
	};
	CHECK(HUD_ICON_COUNT == (int)(sizeof(order) / sizeof(order[0])));
	CHECK(HUD_ICON_COUNT == 34 + 13);
	CHECK(HUD_ICON_WEATHER_FIRST == 34 && HUD_ICON_WEATHER_COUNT == 13);

	int next = 0;
	int cuts = 0;
	for (int icon = 0; icon < HUD_ICON_COUNT; icon++) {
		HudIconEntry const & entry = HudIcons[icon];
		CHECK(std::strcmp(entry.Name, order[icon]) == 0);
		// Elements follow one another with no gap or overlap, and every icon has a solid first.
		CHECK(entry.First == next);
		CHECK(entry.Count > 0);
		next = entry.First + entry.Count;
		CHECK(HudIconElements[entry.First].Cut == 0);
		for (int index = 0; index < entry.Count; index++) {
			HudIconElement const & element = HudIconElements[entry.First + index];
			CHECK(element.Start + element.Count <= HUD_ICON_POINTS);
			if (element.Cut) cuts++;
			if (element.Kind == HUD_ICON_CIRCLE) {
				CHECK(element.Count == 2);
				float const * at = HudIconPoints + element.Start * 2;
				CHECK(at[2] > 0.0f && at[0] - at[2] >= 0.0f && at[0] + at[2] <= 48.0f);
				CHECK(at[1] - at[2] >= 0.0f && at[1] + at[2] <= 48.0f);
			} else {
				CHECK(element.Kind == HUD_ICON_POLYGON);
				// Draw_Glyph takes up to 32 points to a polygon.
				CHECK(element.Count >= 3 && element.Count <= 32);
				for (int point = 0; point < element.Count * 2; point++) {
					float const value = HudIconPoints[(element.Start * 2) + point];
					CHECK(value >= 0.0f && value <= 48.0f);
				}
			}
		}
	}
	CHECK(next == HUD_ICON_ELEMENTS);
	CHECK(cuts > 0);

	// The two the owner named: SELL is the s3 dollar (two solids), the tabs come from the round-two family f.
	CHECK(HudIcons[1].Count == 2);
	CHECK(HudIconElements[HudIcons[1].First].Cut == 0 && HudIconElements[HudIcons[1].First + 1].Cut == 0);
	// The command card's weak points keep their cut-outs: TANK's hull slot, the BARRACKS door.
	int tankcuts = 0;
	for (int index = 0; index < HudIcons[8].Count; index++) tankcuts += HudIconElements[HudIcons[8].First + index].Cut;
	CHECK(tankcuts == 3);

	// The HUD's skin (hudskin.h): every flat colour maps to its role's value, opaque, the same for every use.
	{
		HudSkin::SchemeType scheme;
		scheme.Page = 0x050708; scheme.Panel = 0x0E1216; scheme.Panel2 = 0x12171C; scheme.RowHover = 0x1A2128;
		scheme.Rule = 0x232B32; scheme.Rule2 = 0x2C353E; scheme.Muted = 0x7F8D89; scheme.Soft = 0xBFC9C5;
		scheme.White = 0xF4F6F5; scheme.Gdi = 0xD4A134; scheme.Red = 0xC62828; scheme.Green = 0x63D297;
		ShellSkin::SkinType const skin = HudSkin::Build(scheme);
		CHECK(skin.Signal == scheme.Green && skin.WashInk == scheme.Green);
		// Launch and Resume use Shell_Focus. Its edge and wash must survive without changing status green.
		scheme.Signal = 0xFFCC5C;
		scheme.WashInk = 0xE8541C;
		scheme.WashAlpha = 82;
		ShellSkin::SkinType const focus = HudSkin::Build(scheme);
		CHECK(focus.Signal == scheme.Signal && focus.WashInk == scheme.WashInk && focus.WashAlpha == scheme.WashAlpha);
		CHECK(HudSkin::Map(&focus, SHELL_GREEN) == scheme.Green);
		unsigned const keys[] = {SHELL_BLACK, SHELL_PANEL, SHELL_GRID, SHELL_PANEL2, SHELL_RULE, SHELL_RULE2, SHELL_MUTED,
			SHELL_SOFT, SHELL_WHITE, SHELL_AMBER, SHELL_RED, SHELL_GREEN};
		unsigned const want[] = {0x050708, 0x0E1216, 0x12171C, 0x1A2128, 0x232B32, 0x2C353E, 0x7F8D89, 0xBFC9C5, 0xF4F6F5,
			0xD4A134, 0xC62828, 0x63D297};
		for (int k = 0; k < 12; k++) {
			for (int use = 0; use < ShellSkin::USE_COUNT; use++) {
				unsigned rgb = keys[k];
				int alpha = 200;
				skin.Map(use, rgb, alpha);
				CHECK(rgb == want[k]);
				CHECK(alpha == 200);		// opaque: the alpha the HUD asked for is kept
			}
			// No output is a key, so a colour is never mapped twice.
			for (int j = 0; j < 12; j++) CHECK(want[k] != keys[j]);
			CHECK(HudSkin::Map(&skin, keys[k]) == want[k]);
		}
		// A house colour passes unchanged; without a skin nothing changes.
		CHECK(HudSkin::Map(&skin, 0x3355AA) == 0x3355AA);
		CHECK(HudSkin::Map(nullptr, SHELL_PANEL) == SHELL_PANEL);
		for (int j = 0; j < 12; j++) CHECK(HudSkin::NOD_HOT != keys[j]);
		CHECK(HudSkin::DISABLED_ALPHA > 150 && HudSkin::DISABLED_ALPHA < 255);

		// HUD colours at Side (round 2, H4): the menu's values, and none of them a key the skin would change.
		CHECK(HudSkin::NOD_HOT == 0xFFB238 && HudSkin::NOD_LINE == 0xE8501E);
		HudSkin::SideAccentType const gdi = HudSkin::Side_Accent(false);
		HudSkin::SideAccentType const nod = HudSkin::Side_Accent(true);
		CHECK(gdi.Block == SHELL_AMBER && gdi.Hi == SHELL_AMBER && gdi.Line == SHELL_AMBER);
		CHECK(HudSkin::Map(&skin, gdi.Block) == 0xD4A134);
		CHECK(nod.Block == SHELL_RED && HudSkin::Map(&skin, nod.Block) == 0xC62828);
		CHECK(nod.Hi == HudSkin::NOD_HOT && nod.Line == HudSkin::NOD_LINE);
		for (int j = 0; j < 12; j++) {
			CHECK(HudSkin::NOD_LINE != keys[j]);
			CHECK(HudSkin::LOW_POWER_FILL != keys[j]);
		}
		CHECK(HudSkin::Map(&skin, HudSkin::LOW_POWER_FILL) == HudSkin::LOW_POWER_FILL);

		// LOW POWER (H5): the black ink (the page colour, 050708 in both schemes) on the tile's red keeps at least the
		// 4.8:1 it had before the palette change; on the palette's red base it would be 3.6:1.
		double const lowpower = HudSkin::Contrast(HudSkin::LOW_POWER_FILL, 0x050708);
		std::printf("hudicons: LOW POWER ink 050708 on %06X = %.2f:1 (palette red C62828 %.2f:1, old E0403A %.2f:1)\n",
			HudSkin::LOW_POWER_FILL, lowpower, HudSkin::Contrast(0xC62828, 0x050708), HudSkin::Contrast(0xE0403A, 0x050708));
		CHECK(lowpower >= 4.8);
		CHECK(HudSkin::Contrast(0xC62828, 0x050708) < 4.8);
		// The offline radar's LOW POWER caption (round 3, H7) is drawn in the same red on the caption's black (the page,
		// 050708 in both schemes; the caption does not follow the accent mode).
		std::printf("hudicons: radar caption %06X on 050708 = %.2f:1 (was C62828 %.2f:1)\n", HudSkin::LOW_POWER_FILL,
			HudSkin::Contrast(HudSkin::LOW_POWER_FILL, 0x050708), HudSkin::Contrast(0xC62828, 0x050708));
		CHECK(HudSkin::Contrast(HudSkin::LOW_POWER_FILL, 0x050708) >= 4.8);
		// The radar pane header's OFFLINE for low power (round 5, H12) in the same red on the panel: the GDI panel
		// 0E1216 and the Nod panel 150D0D (shellholo.cpp), the same in both colour modes.
		std::printf("hudicons: radar header OFFLINE %06X on GDI panel 0E1216 = %.2f:1, Nod panel 150D0D = %.2f:1 (was C62828 %.2f:1, %.2f:1)\n",
			HudSkin::LOW_POWER_FILL, HudSkin::Contrast(HudSkin::LOW_POWER_FILL, 0x0E1216), HudSkin::Contrast(HudSkin::LOW_POWER_FILL, 0x150D0D),
			HudSkin::Contrast(0xC62828, 0x0E1216), HudSkin::Contrast(0xC62828, 0x150D0D));
		CHECK(HudSkin::Contrast(HudSkin::LOW_POWER_FILL, 0x0E1216) >= 4.5);
		CHECK(HudSkin::Contrast(HudSkin::LOW_POWER_FILL, 0x150D0D) >= 4.5);
		CHECK(HudSkin::Contrast(0xFFFFFF, 0x000000) > 20.9 && HudSkin::Contrast(0x000000, 0xFFFFFF) > 20.9);
	}

	// The weather icons (round 3, H8): every weather word has its own icon, named after the word (WX_EVENT for any
	// atmosphere event); no readout has none.
	{
		CHECK(HudHead::Weather_Icon(WeatherWord::WORD_NONE) == -1);
		CHECK(HudHead::Weather_Icon(WeatherWord::WORD_COUNT) == -1);
		bool used[HUD_ICON_COUNT] = {};
		for (int word = WeatherWord::WORD_CLEAR; word <= WeatherWord::WORD_EVENT; word++) {
			int const icon = HudHead::Weather_Icon(word);
			CHECK(icon >= HUD_ICON_WEATHER_FIRST && icon < HUD_ICON_WEATHER_FIRST + HUD_ICON_WEATHER_COUNT);
			if (icon < 0 || icon >= HUD_ICON_COUNT) continue;
			CHECK(!used[icon]);
			used[icon] = true;
			char name[32] = "WX_";
			char const * label = (word == WeatherWord::WORD_EVENT) ? "EVENT" : WeatherWord::Label(word);
			CHECK(label[0] != '\0');
			for (int at = 0; label[at] != '\0' && at < 28; at++) name[3 + at] = (label[at] == ' ') ? '_' : label[at];
			CHECK(std::strcmp(HudIcons[icon].Name, name) == 0);
		}
		// Drawn at the height of the row's stopwatch and sun (about 17-18 units): the drawings fill about 34 of 48.
		CHECK(HudHead::ICON_BOX * 34.0f / 48.0f >= 17.0f && HudHead::ICON_BOX * 34.0f / 48.0f <= 19.0f);
		CHECK(HudHead::ICON_SLOT > HudHead::ICON_BOX - HudHead::ICON_INSET - 6.0f);
	}

	// The head's second row (round 2, H6), measured as a monospace face (0.6 em a character plus the tracking).
	{
		auto mono = [](char const * text, float size, float track) {
			return((float)std::strlen(text) * size * (0.6f + track));
		};
		char const * const world = "14:00";
		char const * const words[] = {"FOG", "CLEAR", "OVERCAST", "LIGHT RAIN", "THUNDERSTORM", "TIBERIUM SPORES", "VINIFERA SPORES"};
		// The player's head is 408 units wide, the spectator's 240: the row's room from the game clock is 274 and 106.
		// Round 3 (H8): the same with the weather icon's slot before the word; the icon keeps its room in every case.
		float const rooms[] = {274.0f, 106.0f};
		float const icons[] = {0.0f, HudHead::ICON_SLOT};
		for (float icon : icons)
		for (float room : rooms) {
			for (char const * word : words) {
				auto ww = [&](float size) {return(mono(world, size, 0.0f));};
				auto wo = [&](float size, float track) {return(mono(word, size, track));};
				HudHead::RowTwoType const row = HudHead::Fit_Row_Two(ww, wo, true, true, room, icon);
				CHECK(row.WorldSize >= HudHead::WORLD_FLOOR && row.WorldSize <= HudHead::WORLD_SIZE);
				CHECK(row.WordSize >= HudHead::WORD_FLOOR && row.WordSize <= HudHead::WORD_SIZE);
				CHECK(row.IconX == row.WorldWidth + HudHead::GAP);
				CHECK(row.WordX == row.IconX + icon);
				// The icon's slot ends before the row's room: it is never pushed out or cut.
				CHECK(row.IconX + icon <= room);
				if (row.Scrolls) {
					// Only when nothing else gives: both at their floors and the word still too wide.
					CHECK(row.WorldSize == HudHead::WORLD_FLOOR && row.WordSize == HudHead::WORD_FLOOR);
					CHECK(mono(word, HudHead::WORD_FLOOR, HudHead::WORD_TRACK_TIGHT) > room - row.WordX);
				} else {
					CHECK(row.WordX + mono(word, row.WordSize, row.WordTrack) <= room);
				}
			}
			// The player's head fits every word without scrolling, the game clock at full size.
			if (room > 200.0f) {
				for (char const * word : words) {
					auto ww = [&](float size) {return(mono(world, size, 0.0f));};
					auto wo = [&](float size, float track) {return(mono(word, size, track));};
					HudHead::RowTwoType const row = HudHead::Fit_Row_Two(ww, wo, true, true, room, icon);
					CHECK(!row.Scrolls && row.WorldSize == HudHead::WORLD_SIZE);
				}
			}
		}
		// Without a day and night cycle the word starts at the row's edge; without weather only the clock is fitted.
		auto ww = [&](float size) {return(mono(world, size, 0.0f));};
		auto wo = [&](float size, float track) {return(mono("CLEAR", size, track));};
		HudHead::RowTwoType row = HudHead::Fit_Row_Two(ww, wo, false, true, 106.0f);
		CHECK(row.WorldSize == 0.0f && row.WordX == 0.0f && row.WordSize == HudHead::WORD_SIZE && !row.Scrolls);
		row = HudHead::Fit_Row_Two(ww, wo, false, true, 106.0f, HudHead::ICON_SLOT);
		CHECK(row.IconX == 0.0f && row.WordX == HudHead::ICON_SLOT && !row.Scrolls);
		// No weather word: no icon room either.
		row = HudHead::Fit_Row_Two(ww, wo, true, false, 106.0f, HudHead::ICON_SLOT);
		CHECK(row.WorldSize == HudHead::WORLD_SIZE && row.WordSize == 0.0f && row.WordX == row.IconX);
		row = HudHead::Fit_Row_Two(ww, wo, true, false, 106.0f);
		CHECK(row.WorldSize == HudHead::WORLD_SIZE && row.WordSize == 0.0f && !row.Scrolls);
		row = HudHead::Fit_Row_Two(ww, wo, true, false, 40.0f);
		CHECK(row.WorldSize == HudHead::WORLD_FLOOR);
	}

	if (Failures == 0) {
		std::printf("hudicons: all checks passed\n");
		return(0);
	}
	std::printf("hudicons: %d failure(s)\n", Failures);
	return(1);
}

