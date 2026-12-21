/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The holotable's skin for the flat shell pages (queue/w2/holopages-2520.md). A page keeps its one layout
// routine and draws in the flat v2 palette (SHELL_*); on the holotable its canvas carries a skin, and every
// colour the page draws is looked up here by what it is used for (a fill, a rule or border, text) and turned
// into the holotable scheme's colour and alpha. A colour that is not one of the flat palette's (a player's
// colour, a side's colour, a picture) passes unchanged. No output colour is a key, so a colour mapped twice
// (a frame drawn as fills) is mapped once. Pure: no engine state.

#pragma once

#include "shelldraw.h"

#include <cmath>

namespace ShellSkin {

enum UseType {
	FILL,		// a filled area
	STROKE,		// a rule, border or line
	TEXT,		// text
	USE_COUNT
};

struct InkType {
	unsigned Rgb = 0;
	int Alpha = 255;		// multiplies the alpha the page asked for
};

struct EntryType {
	unsigned Key = 0;
	InkType Use[USE_COUNT];
};

// The holotable scheme's values the skin draws with (Holo_Palette, shellholo.h).
struct SchemeType {
	unsigned Pr = 0;			// panel tint, the tour's .panel fill at .66
	unsigned RowBg = 0;			// the menu's row ground
	int RowBgAlpha = 255;
	unsigned RowHover = 0;		// the menu's row hover ground
	int RowHoverAlpha = 255;
	unsigned Hair = 0;
	unsigned Rule = 0;
	unsigned Rule2 = 0;
	unsigned Muted = 0;
	unsigned Soft = 0;
	unsigned White = 0;
	unsigned Ink = 0;			// text on a white block
	unsigned InkSoft = 0;		// secondary text on a white block
	unsigned Green = 0;
	unsigned Gdi = 0;			// GDI's amber, in both schemes (decision 19)
	unsigned Red = 0;
	unsigned Blue = 0;
	unsigned Hot = 0;			// the Nod scheme's highlight (decisions 26, 30); 0 in the GDI scheme
	unsigned Popup = 0;			// the ground of a list or tip box over the page
	int DisabledAlpha = 255;	// disabled text: muted at this alpha keeps about 3:1 (decision 31c)
	unsigned Signal = 0;		// MenuStudio luminous focus ink (0 = derive from White)
	unsigned WashInk = 0;		// MenuStudio gradient wash RGB (0 = derive from FocusAccent)
	int WashAlpha = 92;			// MenuStudio gradient wash peak alpha
};

// Gemini's row hover border (gemini-exact-css.md section 3), the hover border in the GDI scheme.
unsigned const HOVER_BORDER = 0x384450;
// The preview's #tip box (gemini-exact-css.md section 5): rgba(9,12,15,.94), border rgba(244,246,245,.68).
int const POPUP_ALPHA = 240;
int const POPUP_BORDER_ALPHA = 173;
// The tour's .panel at .66 (shellmapsel.cpp Holo_Panel).
int const PANEL_ALPHA = 168;

int const ENTRIES = 15;

// The focus mark on the holotable (queue/w2/holoshell-2500-r6.md, decision 32, the owner's style A): the item keeps
// its translucent row ground, mixed FOCUS_TINT_ALPHA / 255 (about 16 %) toward the scheme's accent, with a bar of the
// accent FOCUS_BAR design units thick on its left edge (along the bottom for a call to action). Its label stays the
// scheme's white, its secondary text the scheme's soft grey; its code, key cap and small value take the accent.
int const FOCUS_TINT_ALPHA = 41;
float const FOCUS_BAR = 6.0f;

// The rule grey's strength as a control's ground at rest, and under the pointer or as the ground of an open list or tip.
int const QUIET_REST = 110;
int const QUIET_HOVER = 230;

// The scheme's accent: GDI's green, the Nod scheme's strong orange.
inline unsigned Focus_Accent(SchemeType const & s) {return(s.Hot != 0 ? s.Hot : s.Green);}

// over drawn on under at alpha (0-255), as 0xRRGGBB.
inline unsigned Blend(unsigned under, unsigned over, int alpha)
{
	unsigned out = 0;
	for (int shift = 0; shift <= 16; shift += 8) {
		int const u = (int)((under >> shift) & 0xFF);
		int const o = (int)((over >> shift) & 0xFF);
		out |= (unsigned)((u * (255 - alpha) + o * alpha + 127) / 255) << shift;
	}
	return(out);
}

// WCAG relative luminance and contrast ratio of two opaque colours.
inline double Luminance(unsigned rgb)
{
	auto channel = [](unsigned v) {
		double const c = v / 255.0;
		return(c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4));
	};
	return(0.2126 * channel((rgb >> 16) & 0xFF) + 0.7152 * channel((rgb >> 8) & 0xFF) + 0.0722 * channel(rgb & 0xFF));
}

inline double Contrast(unsigned a, unsigned b)
{
	double const la = Luminance(a);
	double const lb = Luminance(b);
	return(la > lb ? (la + 0.05) / (lb + 0.05) : (lb + 0.05) / (la + 0.05));
}

// ink moved toward white only as far as it takes to read on ground (4.5:1); a colour that already reads stays.
inline unsigned Lighten(unsigned ink, unsigned ground)
{
	unsigned out = ink;
	for (int alpha = 15; Contrast(out, ground) < 4.5 && alpha <= 255; alpha += 15) {
		out = Blend(ink, 0xFFFFFF, alpha);
	}
	return(out);
}

// The focused item's ground as seen over backdrop: the row ground at its alpha, then the accent tint.
inline unsigned Focus_Ground(SchemeType const & s, unsigned backdrop)
{
	return(Blend(Blend(backdrop, s.RowBg, s.RowBgAlpha), Focus_Accent(s), FOCUS_TINT_ALPHA));
}

// The ground of an open list or tip.
inline unsigned List_Ground(SchemeType const & s) {return(Blend(s.Popup, s.Rule, QUIET_HOVER));}

struct SkinType {
	EntryType Entries[ENTRIES];
	int Count = 0;
	unsigned PopupFill = 0;
	int PopupAlpha = 255;
	unsigned PopupBorder = 0;
	int PopupBorderAlpha = 255;
	unsigned FocusAccent = 0;	// the focus mark's tint, bar and accent text (Focus_Accent)
	unsigned Signal = 0;		// MenuStudio luminous focus ink
	unsigned WashInk = 0;		// MenuStudio gradient focus wash RGB
	int WashAlpha = 92;			// MenuStudio gradient wash peak alpha (0-255)

	// The colour and alpha a page's colour is drawn with, used as use.
	void Map(int use, unsigned & rgb, int & alpha) const
	{
		unsigned const key = rgb & 0xFFFFFF;
		for (int i = 0; i < Count; i++) {
			if (Entries[i].Key != key) continue;
			InkType const & ink = Entries[i].Use[use];
			rgb = ink.Rgb;
			alpha = (alpha * ink.Alpha + 127) / 255;
			return;
		}
	}
};

inline SkinType Build(SchemeType const & s)
{
	SkinType skin;
	unsigned const hi_green = s.Hot != 0 ? s.Hot : s.Green;
	unsigned const hover = s.Hot != 0 ? s.Hot : HOVER_BORDER;
	auto add = [&](unsigned key, InkType fill, InkType stroke, InkType text) {
		if (skin.Count >= ENTRIES) return;
		EntryType & e = skin.Entries[skin.Count++];
		e.Key = key;
		e.Use[FILL] = fill;
		e.Use[STROKE] = stroke;
		e.Use[TEXT] = text;
	};
	// The grounds: translucent, the lattice shows through (item 3 of the brief).
	add(SHELL_BLACK, {s.RowBg, s.RowBgAlpha}, {s.Ink, 255}, {s.Ink, 255});
	add(SHELL_PANEL, {s.Pr, PANEL_ALPHA}, {s.Rule, 255}, {s.Ink, 255});
	add(SHELL_PANEL2, {s.RowHover, s.RowHoverAlpha}, {s.Rule2, 255}, {s.Soft, 255});
	add(SHELL_GRID, {s.Hair, 255}, {s.Hair, 255}, {s.Muted, 255});
	add(0x15181C, {s.Hair, 255}, {s.Hair, 255}, {s.Muted, 255});		// the options rows' separators
	// Rules and greys. Rule as text is the secondary text on a white block; rule2 as text is disabled text.
	add(SHELL_RULE, {s.Rule, 255}, {s.Rule, 255}, {s.InkSoft, 255});
	add(SHELL_RULE2, {s.Rule2, 255}, {s.Rule2, 255}, {s.Muted, s.DisabledAlpha});
	add(SHELL_MUTED, {s.Muted, 255}, {s.Muted, 255}, {s.Muted, 255});
	add(SHELL_SOFT, {s.Soft, 255}, {hover, 255}, {s.Soft, 255});
	add(SHELL_WHITE, {s.White, 255}, {s.White, 255}, {s.White, 255});
	// The accents: the scheme's green (the Nod scheme's orange), GDI amber, red and the muted blue.
	add(SHELL_GREEN, {hi_green, 255}, {hi_green, 255}, {hi_green, 255});
	add(SHELL_AMBER, {s.Gdi, 255}, {s.Gdi, 255}, {s.Gdi, 255});
	add(SHELL_RED, {s.Red, 255}, {s.Red, 255}, {s.Red, 255});
	add(SHELL_BLUE, {s.Blue, 255}, {s.Blue, 255}, {s.Blue, 255});
	skin.PopupFill = s.Popup;
	skin.PopupAlpha = POPUP_ALPHA;
	skin.PopupBorder = s.White;
	skin.PopupBorderAlpha = POPUP_BORDER_ALPHA;
	skin.FocusAccent = Focus_Accent(s);
	skin.Signal = s.Signal != 0 ? s.Signal : s.White;
	skin.WashInk = s.WashInk != 0 ? s.WashInk : skin.FocusAccent;
	skin.WashAlpha = s.WashAlpha;
	return(skin);
}

} // namespace ShellSkin
