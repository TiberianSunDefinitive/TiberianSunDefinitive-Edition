/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "shellskin.h"

#include <cstdio>

static int Failures = 0;

#define CHECK(expr) \
	do { \
		if (!(expr)) { \
			std::printf("FAIL: %s at %s:%d\n", #expr, __FILE__, __LINE__); \
			Failures++; \
		} \
	} while (0)

// The values Holo_Palette (shellholo.cpp) gives the skin, GDI and Nod.
static ShellSkin::SchemeType Gdi(void)
{
	ShellSkin::SchemeType s;
	s.Pr = 0x0E1216; s.RowBg = 0x0A0D10; s.RowBgAlpha = 148; s.RowHover = 0x1A2128; s.RowHoverAlpha = 184;
	s.Hair = 0x1C2228; s.Rule = 0x232B32; s.Rule2 = 0x2C353E; s.Muted = 0x7F8D89; s.Soft = 0xBFC9C5; s.White = 0xF4F6F5;
	s.Ink = 0x090C0E; s.InkSoft = 0x2C353E; s.Green = 0x63D297; s.Gdi = 0xD4A134; s.Red = 0xC62828; s.Blue = 0x56786A;
	s.Hot = 0; s.Popup = 0x090C0F; s.DisabledAlpha = 175;
	return(s);
}

static ShellSkin::SchemeType Nod(void)
{
	ShellSkin::SchemeType s = Gdi();
	s.Pr = 0x180D0C; s.RowBg = 0x120A09; s.RowHover = 0x2E1815; s.Hair = 0x2B1917; s.Rule = 0x3B211E; s.Rule2 = 0x4E2C28;
	s.Muted = 0x9E8B8A; s.Soft = 0xD4C2BE; s.Blue = 0x8A4E48; s.Hot = 0xFFB238; s.Popup = 0x140C0B;
	s.White = 0xF3F5ED; s.Green = 0xFFBC4C; s.Gdi = 0xFFC268; s.Red = 0xE5392A;
	s.Signal = 0xFFCC5C; s.WashInk = 0xE8541C; s.WashAlpha = 82;
	return(s);
}

static void Check_Scheme(ShellSkin::SchemeType const & scheme)
{
	using namespace ShellSkin;
	SkinType const skin = Build(scheme);
	if (scheme.Hot) {
		CHECK(skin.Signal == 0xFFCC5C && skin.WashInk == 0xE8541C && skin.WashAlpha == 82);
		for (unsigned surface : {scheme.Pr, scheme.RowBg, scheme.RowHover, scheme.Popup, scheme.Rule2}) {
			CHECK(Contrast(scheme.Hot, surface) >= 4.5);
			CHECK(Contrast(skin.Signal, Blend(surface, skin.WashInk, skin.WashAlpha)) >= 4.5);
		}
	}
	CHECK(skin.Count > 0 && skin.Count <= ENTRIES);

	// No output is a key: a colour mapped twice (a frame drawn as fills, a line drawn as a fill) is mapped once.
	for (int i = 0; i < skin.Count; i++) {
		for (int use = 0; use < USE_COUNT; use++) {
			unsigned const out = skin.Entries[i].Use[use].Rgb;
			for (int j = 0; j < skin.Count; j++) CHECK(out != skin.Entries[j].Key);
			unsigned rgb = out;
			int alpha = 200;
			skin.Map(use, rgb, alpha);
			CHECK(rgb == out && alpha == 200);
		}
	}
	// Every flat colour a page draws with is a key, and no key is listed twice.
	unsigned const flat[] = {SHELL_BLACK, SHELL_PANEL, SHELL_PANEL2, SHELL_GRID, SHELL_RULE, SHELL_RULE2, SHELL_MUTED, SHELL_SOFT, SHELL_WHITE,
		SHELL_GREEN, SHELL_AMBER, SHELL_RED, SHELL_BLUE, SHELL_TIBERIUM, 0x15181Cu};
	for (unsigned key : flat) {
		int found = 0;
		for (int i = 0; i < skin.Count; i++) found += skin.Entries[i].Key == key ? 1 : 0;
		CHECK(found == 1);
	}

	// A colour that is not the flat palette's passes unchanged (a player's colour, the map preview).
	unsigned rgb = 0x123456;
	int alpha = 77;
	skin.Map(FILL, rgb, alpha);
	CHECK(rgb == 0x123456 && alpha == 77);

	// Panels and rows are translucent: the panel at .66, the row ground at the menu's alpha, hover at its alpha.
	rgb = SHELL_PANEL; alpha = 255;
	skin.Map(FILL, rgb, alpha);
	CHECK(rgb == scheme.Pr && alpha == PANEL_ALPHA);
	rgb = SHELL_BLACK; alpha = 255;
	skin.Map(FILL, rgb, alpha);
	CHECK(rgb == scheme.RowBg && alpha == scheme.RowBgAlpha);
	rgb = SHELL_PANEL2; alpha = 255;
	skin.Map(FILL, rgb, alpha);
	CHECK(rgb == scheme.RowHover && alpha == scheme.RowHoverAlpha);
	// The page's own alpha multiplies: black at 200 over the row ground's 148.
	rgb = SHELL_BLACK; alpha = 200;
	skin.Map(FILL, rgb, alpha);
	CHECK(alpha == (200 * scheme.RowBgAlpha + 127) / 255);
	// An alpha of 0 stays 0.
	rgb = SHELL_PANEL; alpha = 0;
	skin.Map(FILL, rgb, alpha);
	CHECK(alpha == 0);

	// Black text (on the white block) is the scheme's ink; rule as text its soft ink.
	rgb = SHELL_BLACK; alpha = 255;
	skin.Map(TEXT, rgb, alpha);
	CHECK(rgb == scheme.Ink && alpha == 255);
	rgb = SHELL_RULE; alpha = 255;
	skin.Map(TEXT, rgb, alpha);
	CHECK(rgb == scheme.InkSoft);
	// Disabled text: muted at the disabled alpha (about 3:1, decision 31c); as a rule it stays opaque.
	rgb = SHELL_RULE2; alpha = 255;
	skin.Map(TEXT, rgb, alpha);
	CHECK(rgb == scheme.Muted && alpha == scheme.DisabledAlpha);
	rgb = SHELL_RULE2; alpha = 255;
	skin.Map(STROKE, rgb, alpha);
	CHECK(rgb == scheme.Rule2 && alpha == 255);

	// A taken entry of an open list, in the muted grey, reads no worse than the 3.3:1 it had on the boxed list's ground,
	// and stays weaker than a free one.
	CHECK(Contrast(scheme.Muted, List_Ground(scheme)) >= 3.3);
	CHECK(Contrast(scheme.Soft, List_Ground(scheme)) > 1.5 * Contrast(scheme.Muted, List_Ground(scheme)));

	// A player's colour as text on that ground: a dark one is lightened until it reads, a light one is left alone.
	for (unsigned ink : {0x0000C0u, 0x202020u, 0xA00000u, 0x7A4A20u, 0x005800u}) {
		CHECK(Contrast(Lighten(ink, List_Ground(scheme)), List_Ground(scheme)) >= 4.5);
	}
	CHECK(Lighten(0xE8D040, List_Ground(scheme)) == 0xE8D040);

	// The accent: the scheme's green, the Nod scheme's orange; amber is GDI's amber in both (decision 19).
	rgb = SHELL_GREEN; alpha = 255;
	skin.Map(FILL, rgb, alpha);
	CHECK(rgb == (scheme.Hot != 0 ? scheme.Hot : scheme.Green));
	rgb = SHELL_AMBER; alpha = 255;
	skin.Map(TEXT, rgb, alpha);
	CHECK(rgb == scheme.Gdi);
	// A hover border: Gemini's in GDI, the orange in Nod (decision 30).
	rgb = SHELL_SOFT; alpha = 255;
	skin.Map(STROKE, rgb, alpha);
	CHECK(rgb == (scheme.Hot != 0 ? scheme.Hot : HOVER_BORDER));
	rgb = SHELL_SOFT; alpha = 255;
	skin.Map(TEXT, rgb, alpha);
	CHECK(rgb == scheme.Soft);

	// The popups.
	CHECK(skin.PopupFill == scheme.Popup && skin.PopupAlpha == POPUP_ALPHA);
	CHECK(skin.PopupBorder == scheme.White && skin.PopupBorderAlpha == POPUP_BORDER_ALPHA);

	// The focus mark, style A (queue/w2/holoshell-2500-r6.md, decision 32). Its accent is what a page's green turns into,
	// so the bar and the accent text a skinned page draws match the menu's and the tour's.
	CHECK(skin.FocusAccent == Focus_Accent(scheme));
	rgb = SHELL_GREEN; alpha = 255;
	skin.Map(FILL, rgb, alpha);
	CHECK(rgb == skin.FocusAccent);
	// About 16 % toward the accent, a bar 3 CSS px (6 design units) thick.
	CHECK(FOCUS_TINT_ALPHA >= 40 && FOCUS_TINT_ALPHA <= 42);
	CHECK(FOCUS_BAR == 6.0f);
	// Over the darkest ground (the page) and a lit one (the globe, a panel, a list window under the row), the label (white),
	// the secondary text (soft) and the accent text keep at least 4.5:1 on the mark; the bar at least 3:1 against it.
	unsigned const backdrops[] = {0x000000, 0x050708, scheme.Pr, scheme.Popup, 0x1A2A30, 0x2A3A40};
	for (unsigned backdrop : backdrops) {
		unsigned const ground = Focus_Ground(scheme, backdrop);
		CHECK(Contrast(scheme.White, ground) >= 4.5);
		CHECK(Contrast(scheme.Soft, ground) >= 4.5);
		CHECK(Contrast(Focus_Accent(scheme), ground) >= 4.5);
		// The mark is tinted: it differs from the plain row ground on the same backdrop, toward the accent.
		unsigned const plain = Blend(backdrop, scheme.RowBg, scheme.RowBgAlpha);
		CHECK(ground != plain);
		// Hover (the row's hover ground, no bar) stays weaker than focus: the bar stands out from the hover ground more
		// than the hover ground does from the plain row.
		unsigned const hover = Blend(backdrop, scheme.RowHover, scheme.RowHoverAlpha);
		CHECK(Contrast(Focus_Accent(scheme), hover) >= 3.0);
		CHECK(Contrast(Focus_Accent(scheme), ground) > Contrast(hover, plain));
	}
	// The blend and contrast helpers.
	CHECK(Blend(0x000000, 0xFFFFFF, 255) == 0xFFFFFF);
	CHECK(Blend(0x000000, 0xFFFFFF, 0) == 0x000000);
	CHECK(Blend(0x000000, 0xFFFFFF, 128) == 0x808080);
	CHECK(Contrast(0xFFFFFF, 0x000000) > 20.9 && Contrast(0xFFFFFF, 0x000000) < 21.1);
	CHECK(Contrast(0x777777, 0x777777) == 1.0);
}

// The contrasts of the focus mark, printed for the progress notes.
static void Print_Focus(char const * name, ShellSkin::SchemeType const & scheme)
{
	using namespace ShellSkin;
	unsigned const ground = Focus_Ground(scheme, 0x050708);
	std::printf("shellskin: %s focus ground %06X: white %.2f, soft %.2f, accent %.2f, muted %.2f\n", name, ground, Contrast(scheme.White, ground),
		Contrast(scheme.Soft, ground), Contrast(Focus_Accent(scheme), ground), Contrast(scheme.Muted, ground));
}

// Run from the holotext harness (holotexttest.cpp): an executable of its own was taken by Windows Defender's
// machine-learning scan as malware (a false positive) and never ran.
int Shell_Skin_Checks(void)
{
	Check_Scheme(Gdi());
	Check_Scheme(Nod());
	Print_Focus("gdi", Gdi());
	Print_Focus("nod", Nod());
	if (Failures == 0) {
		std::printf("shellskin: all checks passed\n");
		return(0);
	}
	std::printf("shellskin: %d failures\n", Failures);
	return(Failures);
}
