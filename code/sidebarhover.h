#pragma once

#include "sideuicolors.h"

// Pure sidebar hover outline eligibility and active-side color lookup (#446).
namespace SidebarHover {

struct ItemState {
	bool Hovered = false;
	bool Usable = false;
	bool Darkened = false;
	bool InputLocked = false;
	bool Active = false;
};

inline bool Should_Draw_Card_Outline(ItemState const & s)
{
	return(s.Hovered && s.Usable && !s.Darkened && !s.InputLocked);
}

inline bool Should_Draw_Tab_Outline(ItemState const & s)
{
	return(s.Hovered && s.Usable && !s.Active && !s.Darkened && !s.InputLocked);
}

inline unsigned Resolve_Outline_Rgb24(SideUIColors::ColorSet const & colors, unsigned fallback_rgb24)
{
	if (!colors.HasHoverHighlight) {
		return(fallback_rgb24);
	}
	unsigned const r = static_cast<unsigned>(colors.HoverHighlight.R);
	unsigned const g = static_cast<unsigned>(colors.HoverHighlight.G);
	unsigned const b = static_cast<unsigned>(colors.HoverHighlight.B);
	return((r << 16) | (g << 8) | b);
}

}
