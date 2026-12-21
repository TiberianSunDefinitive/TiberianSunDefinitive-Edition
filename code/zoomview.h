/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// The stops of the camera zoom and the glide between them, where it puts the shown part of the view while a gesture runs, and the pull of a right-button
// scroll drag under a zoom. Pure: no engine types. Presentation and input only.

#include "mapbounds.h"

#include <algorithm>
#include <cmath>


namespace ZoomView
{
	// The zoom a number of stops away from a target. The stops are the whole factors, where the picture is point
	// sampled; from a target between two of them (a starting zoom of 1.5x) the first step lands on the next one.
	inline float Step_Stop(float target, int steps, float low, float high)
	{
		float const nearest = std::round(target);
		float const at = std::fabs(target - nearest) < 0.001f ? nearest : (steps > 0 ? std::floor(target) : std::ceil(target));
		return(std::clamp(at + float(steps), low, high));
	}


	// Whole steps out of wheel notches that may come in fractions. What is left over waits in `pending`; turning
	// the wheel back drops it.
	inline int Take_Steps(float & pending, float notches)
	{
		if (pending * notches < 0.0f) {
			pending = 0.0f;
		}
		pending += notches;
		int const steps = int(pending + (pending < 0.0f ? -0.001f : 0.001f));
		pending -= float(steps);
		return(steps);
	}


	// The glide of the shown zoom, in log2 space: a critically damped spring. It keeps its speed when the target
	// moves on, so a spin of the wheel runs through the stops in one movement.
	struct Glide
	{
		double Speed = 0.0;		// Doublings per second.
	};

	inline double const GLIDE_RATE = 20.0;		// Per second; one stop from 1x to 2x takes just under half a second.
	inline double const GLIDE_DONE = 0.0015;	// Closer than this, in doublings, is there: two pixels at the edge of a 4K view.


	// The longest time one frame moves the glide. The frame that draws the larger view of a zoom out takes longer;
	// the glide waits for it instead of leaping to catch up.
	inline double const GLIDE_FRAME = 0.02;


	// The shown zoom after a frame of dt seconds.
	inline float Glide_To(Glide & glide, float shown, float goal, double dt)
	{
		dt = std::min(dt, GLIDE_FRAME);
		double const away = std::log2(double(shown) / double(goal));
		double const pull = glide.Speed + GLIDE_RATE * away;
		double const decay = std::exp(-GLIDE_RATE * dt);
		double const now = (away + pull * dt) * decay;
		glide.Speed = (glide.Speed - GLIDE_RATE * pull * dt) * decay;
		if (std::fabs(now) < GLIDE_DONE && std::fabs(glide.Speed) < GLIDE_DONE * GLIDE_RATE * 2.0) {
			glide.Speed = 0.0;
			return(goal);
		}
		return(float(double(goal) * std::exp2(now)));
	}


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


	inline float const DELIVERY_START_ZOOM = 2.0f;


	// Temporary zoom held while starting units are delivered in skirmish and multiplayer.
	// Cancels on any manual zoom input and returns to the configured starting zoom once orders open.
	struct DeliveryZoom
	{
		bool Active = false;

		float Begin(float base_zoom, bool delivery_active, float delivery_zoom = DELIVERY_START_ZOOM)
		{
			Active = delivery_active;
			return(delivery_active ? std::max(base_zoom, delivery_zoom) : base_zoom);
		}

		void Cancel(void)
		{
			Active = false;
		}

		// Returns true and writes base_zoom into target when delivery finishes and the target changes.
		bool Update(bool delivery_active, float base_zoom, float & target)
		{
			if (!Active || delivery_active) {
				return(false);
			}
			Active = false;
			if (std::fabs(target - base_zoom) < 0.001f) {
				return(false);
			}
			target = base_zoom;
			return(true);
		}
	};
}
