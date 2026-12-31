/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The HUD's colours from the holotable's palettes (queue/w2/hudrefresh-2530.md H2): "the lessons, not a redesign".
// The HUD keeps drawing in the flat v2 palette (SHELL_*); its canvases carry this skin, which turns each flat colour
// into the same role's colour of the holotable scheme of the player's side. Unlike the holotable's own skin
// (shellskin.h) it is opaque (the HUD sits over the battlefield: no translucency) and it maps a colour the same way
// whatever it is used for, so that a fill, a frame and text in one colour stay one colour. A colour that is not one
// of the flat palette's (a house colour, a picture) passes unchanged, and no output colour is a key. Pure: no engine
// state, so that the mapping can be tested alone.

#pragma once

#include "holodome.h"
#include "shellskin.h"

#include <cmath>

namespace HudSkin {

// The holotable values the HUD takes (HoloPaletteType, shellholo.h), for one scheme.
struct SchemeType {
	unsigned Page = 0;			// the deepest ground: plates, ink on accent blocks
	unsigned Panel = 0;			// panel fill
	unsigned Panel2 = 0;		// a tile's ground (the build tabs, the pager)
	unsigned RowHover = 0;		// an active or hovered ground, chips
	unsigned Rule = 0;
	unsigned Rule2 = 0;
	unsigned Muted = 0;
	unsigned Soft = 0;
	unsigned White = 0;
	unsigned Gdi = 0;			// GDI's amber: the GDI accent without house colours, caution
	unsigned Red = 0;			// the red base: the Nod accent without house colours, low power, refusals
	unsigned Green = 0;			// "fine": power in hand, radar online
	unsigned Signal = 0;		// focused control edge
	unsigned WashInk = 0;		// focused control gradient
	int WashAlpha = 92;
};

// The Nod scheme's strong orange (holodome.h HOT_ORANGE, decisions 26 and 30): bright and active marks of the Nod
// accent when the HUD follows the side, and the frames of what is on, selected or hovered. Blocks stay the red base.
unsigned const NOD_HOT = HoloDome::HOT_ORANGE;
// The Nod scheme's line orange (holodome.h LINE_ORANGE): grids and outlines drawn in the accent when the HUD follows
// the side (the offline radar face, the transmission end look, the outlines of the HUD's boxes).
unsigned const NOD_LINE = HoloDome::LINE_ORANGE;

// The LOW POWER tile's red (queue/w2/hudrefresh-2530-r2.md H5). The palette's red base (#C62828) carries the black
// ink at only 3.6:1; this is the same red lifted until the ink is back above the 4.8:1 the tile had before the palette
// change (4.97:1 on the page black of both schemes). Not a key, so the skin leaves it alone in either scheme.
unsigned const LOW_POWER_FILL = 0xF03030;

// The HUD's accent when it follows the player's side (queue/w2/hudrefresh-2530-r2.md H4, the HUD colours option),
// as flat colours the skin maps: GDI is its amber throughout; Nod is the red base for blocks, the hot orange for
// bright and active marks and frames, the line orange for grids and outlines, as on the holotable.
struct SideAccentType {
	unsigned Block = 0;		// filled blocks and bars
	unsigned Hi = 0;		// active ink on dark, the frames of what is on, selected or hovered
	unsigned Line = 0;		// grids and outlines
};

inline SideAccentType Side_Accent(bool nod)
{
	SideAccentType accent;
	accent.Block = nod ? SHELL_RED : SHELL_AMBER;
	accent.Hi = nod ? NOD_HOT : SHELL_AMBER;
	accent.Line = nod ? NOD_LINE : SHELL_AMBER;
	return(accent);
}

// Relative luminance and contrast ratio (WCAG 2), for the checks of the HUD's text on its tiles.
inline double Luminance(unsigned rgb)
{
	auto channel = [](unsigned value) {
		double const c = (double)(value & 0xFF) / 255.0;
		return(c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4));
	};
	return(0.2126 * channel(rgb >> 16) + 0.7152 * channel(rgb >> 8) + 0.0722 * channel(rgb));
}

inline double Contrast(unsigned a, unsigned b)
{
	double const la = Luminance(a);
	double const lb = Luminance(b);
	return(la > lb ? (la + 0.05) / (lb + 0.05) : (lb + 0.05) / (la + 0.05));
}

// Disabled ink is the muted grey at this alpha: about 3:1 on the panel in both schemes, the HUD's rule kept
// with the palette's darker grey (150 over the flat palette gave the same contrast).
int const DISABLED_ALPHA = 175;

inline ShellSkin::SkinType Build(SchemeType const & s)
{
	ShellSkin::SkinType skin;
	auto add = [&](unsigned key, unsigned rgb) {
		if (skin.Count >= ShellSkin::ENTRIES) return;
		ShellSkin::EntryType & e = skin.Entries[skin.Count++];
		e.Key = key;
		for (int use = 0; use < ShellSkin::USE_COUNT; use++) {
			e.Use[use] = ShellSkin::InkType{rgb, 255};
		}
	};
	add(SHELL_BLACK, s.Page);
	add(SHELL_PANEL, s.Panel);
	add(SHELL_GRID, s.Panel2);
	add(SHELL_PANEL2, s.RowHover);
	add(SHELL_RULE, s.Rule);
	add(SHELL_RULE2, s.Rule2);
	add(SHELL_MUTED, s.Muted);
	add(SHELL_SOFT, s.Soft);
	add(SHELL_WHITE, s.White);
	add(SHELL_AMBER, s.Gdi);
	add(SHELL_RED, s.Red);
	add(SHELL_GREEN, s.Green);
	skin.PopupFill = s.Panel;
	skin.PopupAlpha = 255;
	skin.PopupBorder = s.White;
	skin.PopupBorderAlpha = 255;
	// Shell_Focus reads the luminous edge and gradient separately from the status colours.
	skin.FocusAccent = s.Green;
	skin.Signal = s.Signal != 0 ? s.Signal : skin.FocusAccent;
	skin.WashInk = s.WashInk != 0 ? s.WashInk : skin.Signal;
	skin.WashAlpha = s.WashAlpha;
	return(skin);
}

// The colour a flat colour is drawn in under a skin (or itself without one).
inline unsigned Map(ShellSkin::SkinType const * skin, unsigned rgb)
{
	if (skin == nullptr) return(rgb);
	int alpha = 255;
	skin->Map(ShellSkin::FILL, rgb, alpha);
	return(rgb);
}

} // namespace HudSkin
