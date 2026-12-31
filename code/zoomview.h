/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// The stops of the camera zoom and the glide between them, the size of the view drawn on the way, where the zoom puts the shown part of it while a
// gesture runs, and the pull of a right-button scroll drag under a zoom. Pure: no engine types. Presentation and input only.

#include "mapbounds.h"

#include <algorithm>
#include <cmath>
#include <cstdint>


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
		double Tail = 0.0;		// Part of the spring displacement eased off the picture near the stop.
		double Speed = 0.0;		// Doublings per second.
	};

	inline double const GLIDE_RATE = 20.0;		// Per second; one stop from 1x to 2x takes just under half a second.
	inline double const GLIDE_DONE = 0.0015;	// Raw spring displacement in doublings, before easing the last pixels.


	// The longest time one frame moves the glide. The frame that draws the larger view of a zoom out takes longer;
	// the glide waits for it instead of leaping to catch up.
	inline double const GLIDE_FRAME = 0.02;


	// The shown zoom after a frame of dt seconds.
	inline float Glide_To(Glide & glide, float shown, float goal, double dt)
	{
		dt = std::min(dt, GLIDE_FRAME);
		double const away = std::log2(double(shown) / double(goal)) + glide.Tail;
		double const pull = glide.Speed + GLIDE_RATE * away;
		double const decay = std::exp(-GLIDE_RATE * dt);
		double const now = (away + pull * dt) * decay;
		glide.Speed = (glide.Speed - GLIDE_RATE * pull * dt) * decay;
		if (std::fabs(now) < GLIDE_DONE && std::fabs(glide.Speed) < GLIDE_DONE * GLIDE_RATE * 2.0) {
			glide = Glide();
			return(goal);
		}
		// Let the last pixels come to rest before the spring stops. Keep its clock, speed and raw
		// displacement so this does not add frames or depend on how often the picture is drawn.
		double const end = std::max(0.0, 1.0 - std::fabs(now) / 0.02);
		glide.Tail = now * end * end;
		return(float(double(goal) * std::exp2(now - glide.Tail)));
	}


	// A gesture towards a closer stop draws the view it ends at a little early and a little large, so the finer
	// picture is there when the movement ends and not after it. The second share leaves the shown part a pixel of room.
	inline float const ARRIVE_VIEW = 0.92f;
	inline float const ARRIVE_SHOWN = 0.935f;


	// The view of a glide under way: the nearest whole stop that still holds the part shown, with room for the
	// fractional origin. Between the first two stops there is one half way, because the view of 1x has a quarter of
	// the pixels of 2x and the ground would lose its detail on the first frame out.
	inline float Stop_Below(float shown)
	{
		float const room = shown / 1.01f;
		return(room >= 2.0f ? std::floor(room) : (room >= 1.5f ? 1.5f : 1.0f));
	}


	// Cross a distant stop on its ordinary view, in either direction, and skip a stop altogether when one frame
	// crosses two.
	inline float View_Zoom(float view, float shown, float goal, bool rested)
	{
		if (shown == goal) {
			return(rested ? goal : std::min(view, goal));
		}
		float const through = Stop_Below(shown);
		if (shown > goal) {
			return(std::max(through, goal));
		}
		// A reversal can carry the spring below the view it had when the wheel turned.
		float const held = view <= shown ? view : 1.0f;
		float const arriving = shown >= goal * ARRIVE_SHOWN ? goal * ARRIVE_VIEW : through;
		return(std::max(held, arriving));
	}


	// The density a view is drawn with, target pixels to a view pixel (aa3d.h Auto_World_Supersample). Two views of one
	// density look the same.
	inline int Density(float view)
	{
		return(int(std::ceil(view - 0.001f)));
	}


	// Whether a view full of models can need a larger texture for their own pictures than one of `side` pixels: those have two
	// pixels a side for one of the screen, lie over one another in the view but not in the texture, and leave gaps there.
	inline bool Can_Outgrow_Tiles(int width, int height, int side)
	{
		return(2 * (int64_t(2 * width) * int64_t(2 * height)) > int64_t(side) * side);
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


	// Moves an anchor by the odd part of a map pixel that the view would have left at the zoom the gesture ends at. The
	// view rests on whole pixels: given up at the start the part is lost in the movement, at the end it is a jump.
	inline void Rest_On_Pixels(Anchor & anchor, double goal)
	{
		double const low = Shown_Low(anchor, goal);
		anchor.Map += std::round(low) - low;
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


	// Opening zoom when starting units are delivered in skirmish and multiplayer (does not auto zoom out afterwards).
	inline float Delivery_Start_Zoom(float base_zoom, bool delivery_active, float delivery_zoom = DELIVERY_START_ZOOM)
	{
		return(delivery_active ? std::max(base_zoom, delivery_zoom) : base_zoom);
	}
}
