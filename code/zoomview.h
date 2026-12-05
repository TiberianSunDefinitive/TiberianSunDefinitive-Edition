/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Where the camera zoom puts the shown part of the view while a gesture runs, and the pull of a right-button
// scroll drag under a zoom. Pure: no engine types. Presentation and input only.

#include "mapbounds.h"

#include <algorithm>


namespace ZoomView
{
	// One axis of a zoom gesture: the map pixel held under a point of the tactical area.
	struct Anchor
	{
		double Map = 0.0;		// Absolute map pixel.
		double Screen = 0.0;	// Its place in the tactical area, screen pixels from the area's low edge.
	};


	// The low edge of the shown part that holds the anchor at a zoom.
	inline double Shown_Low(Anchor const & anchor, double zoom)
	{
		return(anchor.Map - anchor.Screen / zoom);
	}


	// The low edge of the shown part for this frame of a gesture. The view was scrolled by `scrolled` map pixels
	// since the last frame: the anchor moves with it, so the zoom neither holds a scroll back nor undoes it. With
	// `boxed` the shown part, `shown` long, stays inside the camera box, and an anchor the box overrules is moved
	// to where the view ended up, so nothing is left to jump when the gesture settles.
	inline double Place(Anchor & anchor, double zoom, double scrolled, double shown, bool boxed, double box_low, double box_extent)
	{
		anchor.Map += scrolled;
		double low = Shown_Low(anchor, zoom);
		if (boxed) {
			double const kept = MapBounds::Clamp_View_Edge(box_low, box_extent, shown, low);
			if (kept != low) {
				low = kept;
				anchor.Map = low + anchor.Screen / zoom;
			}
		}
		return(low);
	}


	// The pull of a right-button scroll drag along one axis, in view pixels: how far the hand has moved on the
	// screen since the press, at the zoom shown now. It depends on nothing else, so a zoom that eases, resizes
	// the view or settles during the drag cannot change it while the hand is still.
	inline int Drag_Pull(int press_screen, int mouse_screen, float zoom)
	{
		return(int(float(mouse_screen - press_screen) / std::max(zoom, 1.0f)));
	}
}
