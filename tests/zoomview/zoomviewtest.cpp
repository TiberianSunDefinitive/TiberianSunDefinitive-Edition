/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The camera zoom's view placement and the scroll drag under a zoom: no jump, no held-back scroll.

#include "zoomview.h"

#include <cmath>
#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


// A screen pixel of the tactical area as a view pixel, as observerzoom.cpp maps it: the press point of a drag
// was kept in these units.
int View_Pixel(int screen, float offset, float zoom)
{
	return(int(std::floor(offset + float(screen) / zoom)));
}

}


int main()
{
	// A right-button drag pressed while a zoom-in from 1x to 1.5x was still easing: the shown part sat 833 view
	// pixels into the old, larger view. When the zoom settled the view shrank to the shown part and the offset
	// went to 0. The hand never moved.
	{
		int const press_screen = 1000;
		int const mouse_screen = 1000;
		int const press_view = View_Pixel(press_screen, 833.0f, 1.5f);
		int const old_pull_easing = View_Pixel(mouse_screen, 833.0f, 1.5f) - press_view;
		int const old_pull_settled = View_Pixel(mouse_screen, 0.0f, 1.5f) - press_view;
		Check(old_pull_easing == 0 && old_pull_settled == -833, "a press point in view pixels jumps 833 pixels when the zoom settles");
		Check(ZoomView::Drag_Pull(press_screen, mouse_screen, 1.5f) == 0, "the pull measured on the screen stays 0 with the hand still");
		Check(ZoomView::Drag_Pull(press_screen, mouse_screen, 1.3f) == 0 && ZoomView::Drag_Pull(press_screen, mouse_screen, 4.0f) == 0, "at any zoom");
	}

	// The pull follows the hand and keeps the speed the picture moves on screen.
	{
		Check(ZoomView::Drag_Pull(1000, 1300, 1.0f) == 300, "300 pixels of travel pull 300 view pixels at 1x");
		Check(ZoomView::Drag_Pull(1000, 1300, 2.0f) == 150, "and 150 view pixels at 2x");
		Check(ZoomView::Drag_Pull(1000, 700, 2.0f) == -150, "the other way too");
		int last = 0;
		bool steady = true;
		for (float zoom = 1.0f; zoom <= 2.0f; zoom += 0.01f) {
			int const pull = ZoomView::Drag_Pull(1000, 1300, zoom);
			if (zoom > 1.0f && std::abs(pull - last) > 4) {
				steady = false;
			}
			last = pull;
		}
		Check(steady, "the pull changes by a few pixels a step while the zoom eases, never by a jump");
	}

	// A scroll during a zoom gesture. Before, the anchor put the view back every frame; now it moves with the scroll.
	{
		ZoomView::Anchor fixed;
		fixed.Map = 5000.0;
		fixed.Screen = 500.0;
		ZoomView::Anchor moving = fixed;
		double zoom = 1.0;
		bool kept = true;
		for (int frame = 1; frame <= 30; frame++) {
			zoom = 1.0 + frame / 30.0;
			double const low = ZoomView::Place(moving, zoom, 10.0, 2000.0 / zoom, false, 0.0, 0.0);
			double const pinned = ZoomView::Shown_Low(fixed, zoom);
			kept = kept && std::abs((low - pinned) - 10.0 * frame) < 1.0e-6;
		}
		Check(kept, "every pixel scrolled during the zoom shows in the view");
		Check(std::abs(ZoomView::Shown_Low(fixed, 2.0) - 4750.0) < 1.0e-9, "with no scroll the anchor stays under its screen point");
	}

	// Zooming out beside the edge of the camera box: the shown part stays in the box every frame, so the frame the
	// gesture settles on (the view becomes the shown part and is kept in the box) moves nothing.
	{
		double const box_low = 0.0;
		double const box_extent = 3000.0;
		double const full = 2000.0;
		ZoomView::Anchor anchor;
		anchor.Screen = 1800.0;		// The mouse near the far side of the screen.
		anchor.Map = 100.0 + anchor.Screen / 2.0;	// The view starts 100 pixels from the box's low edge at 2x.
		ZoomView::Anchor loose = anchor;
		bool inside = true;
		double low = 0.0;
		double zoom = 2.0;
		for (int frame = 1; frame <= 20; frame++) {
			zoom = 2.0 - frame * 0.05;
			low = ZoomView::Place(anchor, zoom, 0.0, full / zoom, true, box_low, box_extent);
			inside = inside && low >= box_low && low + full / zoom <= box_low + box_extent + 1.0e-9;
		}
		double const settled = MapBounds::Clamp_View_Edge(box_low, box_extent, full / zoom, low);
		Check(inside, "the shown part stays inside the camera box while the zoom eases");
		Check(std::abs(settled - low) < 1.0e-9, "and the settle frame moves nothing");

		double const loose_low = ZoomView::Place(loose, 1.0, 0.0, full, false, 0.0, 0.0);
		double const loose_settled = MapBounds::Clamp_View_Edge(box_low, box_extent, full, loose_low);
		Check(loose_low < box_low - 500.0 && std::abs(loose_settled - loose_low) > 500.0, "without the box the view ran past the edge and jumped back when it settled");
	}

	// A view longer than the box on an axis sits on the box's centre throughout.
	{
		ZoomView::Anchor anchor;
		anchor.Screen = 300.0;
		anchor.Map = 900.0;
		bool centred = true;
		for (double zoom = 1.6; zoom >= 1.0; zoom -= 0.05) {
			double const shown = 2000.0 / zoom;
			double const low = ZoomView::Place(anchor, zoom, 0.0, shown, true, 0.0, 1200.0);
			centred = centred && std::abs(low - (0.0 - (shown - 1200.0) * 0.5)) < 1.0e-9;
		}
		Check(centred, "a map the shown part cannot fill stays centred while the zoom eases");
	}

	// A scroll pushed against the box is not stored up: the anchor ends where the view is.
	{
		ZoomView::Anchor anchor;
		anchor.Screen = 0.0;
		anchor.Map = 10.0;
		for (int frame = 0; frame < 10; frame++) {
			ZoomView::Place(anchor, 1.0, -50.0, 1000.0, true, 0.0, 3000.0);
		}
		double const back = ZoomView::Place(anchor, 1.0, 50.0, 1000.0, true, 0.0, 3000.0);
		Check(back == 50.0, "scrolling back from the edge moves the view at once");
	}

	// One notch is one whole factor, a starting zoom between two of them leaves for the next, the ends hold.
	{
		Check(ZoomView::Step_Stop(1.0f, 1, 1.0f, 4.0f) == 2.0f && ZoomView::Step_Stop(3.0f, -1, 1.0f, 4.0f) == 2.0f, "a notch moves one whole factor");
		Check(ZoomView::Step_Stop(1.5f, 1, 1.0f, 4.0f) == 2.0f && ZoomView::Step_Stop(1.5f, -1, 1.0f, 4.0f) == 1.0f, "from 1.5x a notch lands on 2x or 1x");
		Check(ZoomView::Step_Stop(4.0f, 1, 1.0f, 4.0f) == 4.0f && ZoomView::Step_Stop(1.0f, -3, 1.0f, 4.0f) == 1.0f, "the ends hold");
		float pending = 0.0f;
		int steps = 0;
		for (int i = 0; i < 20; i++) {
			steps += ZoomView::Take_Steps(pending, 0.1f);
		}
		Check(steps == 2, "twenty tenths of a notch are two notches");
		ZoomView::Take_Steps(pending, 0.9f);
		Check(ZoomView::Take_Steps(pending, -0.5f) == 0 && pending == -0.5f, "turning back drops what was left over");
	}

	// The glide arrives exactly, never passes the goal from rest, and does not slow at a stop it runs through.
	{
		for (double dt : {1.0 / 240.0, 1.0 / 60.0, 1.0 / 50.0}) {
			ZoomView::Glide glide;
			float shown = 1.0f;
			float last = 1.0f;
			bool rising = true;
			double time = 0.0;
			while (shown != 2.0f && time < 2.0) {
				shown = ZoomView::Glide_To(glide, shown, 2.0f, dt);
				rising = rising && shown >= last && shown <= 2.0f;
				last = shown;
				time += dt;
			}
			Check(rising && shown == 2.0f && time < 0.55, "1x to 2x glides up and arrives within 0.55 s");
		}
		ZoomView::Glide slow;
		ZoomView::Glide usual;
		Check(ZoomView::Glide_To(slow, 4.0f, 1.0f, 0.2) == ZoomView::Glide_To(usual, 4.0f, 1.0f, ZoomView::GLIDE_FRAME), "a slow frame does not make the glide leap");
		ZoomView::Glide glide;
		float shown = 1.0f;
		for (int i = 0; i < 12; i++) {
			shown = ZoomView::Glide_To(glide, shown, 2.0f, 1.0 / 60.0);
		}
		double const speed = glide.Speed;
		ZoomView::Glide_To(glide, shown, 3.0f, 1.0 / 60.0);
		Check(speed > 0.0 && glide.Speed > speed, "a second notch on the way carries the speed on");
	}

	// Delivery starts at 2x over the starting position without zooming back out when orders open.
	{
		Check(ZoomView::Delivery_Start_Zoom(1.0f, true) == 2.0f, "delivery raises 1x start zoom to 2x");
		Check(ZoomView::Delivery_Start_Zoom(1.25f, true) == 2.0f && ZoomView::Delivery_Start_Zoom(1.5f, true) == 2.0f, "delivery raises 1.25x and 1.5x start zoom to 2x");
		Check(ZoomView::Delivery_Start_Zoom(2.0f, true) == 2.0f, "delivery keeps 2x start zoom at 2x");
		Check(ZoomView::Delivery_Start_Zoom(1.0f, false) == 1.0f, "without delivery 1x stays 1x");
		Check(ZoomView::Delivery_Start_Zoom(1.5f, false) == 1.5f, "without delivery 1.5x stays 1.5x");
	}

	// Anchoring on a corner start focus before clamping keeps the start position visible at 2x and glides out inside the box.
	{
		double const box_low = -2904.0;
		double const box_extent = 5808.0;
		double const full = 3400.0;
		double const focus = 2352.0;

		double const clamped_1x_low = MapBounds::Clamp_View_Edge(box_low, box_extent, full, focus - full * 0.5);
		double const clamped_1x_center = clamped_1x_low + full * 0.5;
		ZoomView::Anchor stale;
		stale.Map = clamped_1x_center;
		stale.Screen = full * 0.5;
		double const stale_low = ZoomView::Place(stale, 2.0, 0.0, full / 2.0, true, box_low, box_extent);
		Check(stale_low + full / 2.0 < focus, "clamping at 1x first pushes the corner start off-screen at 2x");

		ZoomView::Anchor anchor;
		anchor.Map = focus;
		anchor.Screen = full * 0.5;
		double const start_low = ZoomView::Place(anchor, 2.0, 0.0, full / 2.0, true, box_low, box_extent);
		Check(std::abs(start_low - 1204.0) < 1.0e-9 && start_low <= focus && focus <= start_low + full / 2.0, "anchoring directly on the corner focus keeps it on screen at 2x");

		bool inside = true;
		double low = start_low;
		double zoom = 2.0;
		for (int frame = 1; frame <= 20; frame++) {
			zoom = 2.0 - frame * 0.05;
			low = ZoomView::Place(anchor, zoom, 0.0, full / zoom, true, box_low, box_extent);
			inside = inside && low >= box_low && low + full / zoom <= box_low + box_extent + 1.0e-9;
		}
		double const settled = MapBounds::Clamp_View_Edge(box_low, box_extent, full / zoom, low);
		Check(inside && std::abs(settled - low) < 1.0e-9, "gliding out from 2x to 1x stays inside the box without a settle jump");
	}

	// The view drawn on the way between two stops, for each pair of them, as observerzoom.cpp runs the glide.
	{
		bool holds = true;
		bool bounded = true;
		bool early = true;
		bool smooth = true;
		for (int from = 1; from <= 4; from++) {
			for (int to = 1; to <= 4; to++) {
				ZoomView::Glide glide;
				float const goal = float(to);
				float shown = float(from);
				float view = shown;
				float rest = 0.0f;
				int changes = 0;
				int finer_at = -1;
				int still_at = -1;
				for (int frame = 0; frame < 90; frame++) {
					float const before = shown;
					shown = shown == goal ? goal : ZoomView::Glide_To(glide, shown, goal, 1.0 / 60.0);
					smooth = smooth && (shown != goal || 3400.0 * std::abs(shown / before - 1.0f) < 1.0);
					rest = shown == goal ? rest + 1.0f / 60.0f : 0.0f;
					float const next = ZoomView::View_Zoom(view, shown, goal, rest >= 0.15f);
					changes += next != view ? 1 : 0;
					view = next;
					double const drawn = std::ceil(3400.0 / view - 0.001);
					holds = holds && view >= 1.0f && drawn + 0.001 >= 3400.0 / shown + (shown == goal ? 0.0 : (view > float(from) ? 1.0 : 0.0));
					if (finer_at < 0 && ZoomView::Density(view) == to) {
						finer_at = frame;
					}
					if (still_at < 0 && shown == goal) {
						still_at = frame;
					}
				}
				int const half = std::min(from, to) == 1 && from != to ? 1 : 0;
				bounded = bounded && view == goal && changes <= std::abs(to - from) + (to > from ? 1 : 0) + half;
				early = early && finer_at >= 0 && (to <= from ? finer_at <= still_at : finer_at + 6 < still_at);
			}
		}
		Check(holds, "the drawn view always holds the part shown, with a pixel of room while it moves");
		Check(bounded, "at most one resize per stop crossed, the half stop and the closer arrival, ending at the goal");
		Check(smooth, "the last step travels less than a pixel across the tactical area at 60 Hz");
		Check(early, "the picture of a closer stop is there before the movement ends");
	}

	// The odd part of a map pixel is given up when a gesture starts, so its end is a whole pixel already.
	{
		bool whole = true;
		bool small = true;
		for (int i = 0; i < 200; i++) {
			ZoomView::Anchor anchor;
			anchor.Map = 5000.0 + i * 0.37;
			anchor.Screen = 1.5 + i * 13.0;
			double const goal = 1.0 + i % 4;
			double const before = anchor.Map;
			ZoomView::Rest_On_Pixels(anchor, goal);
			double const low = ZoomView::Place(anchor, goal, 0.0, 3400.0 / goal, false, 0.0, 0.0);
			whole = whole && std::abs(low - std::round(low)) < 1.0e-6;
			small = small && std::abs(anchor.Map - before) <= 0.5 + 1.0e-9;
		}
		Check(whole && small, "a gesture ends on whole map pixels and starts at most half of one aside");
	}

	// A long glide draws the same live view in both directions.
	for (float shown : { 2.1f, 2.6f, 3.1f, 3.6f }) {
		Check(ZoomView::View_Zoom(4.0f, shown, 1.0f, false) == std::floor(shown), "going out uses an intermediate stop");
		Check(ZoomView::View_Zoom(1.0f, shown, 4.0f, false) == std::floor(shown), "going in uses an intermediate stop");
	}

	// Between 2x and 1x the view stops half way, so the ground keeps two pixels to a map pixel for the first half.
	Check(ZoomView::View_Zoom(2.0f, 1.9f, 1.0f, false) == 1.5f && ZoomView::Density(1.5f) == 2, "leaving 2x keeps its density");
	Check(ZoomView::View_Zoom(1.5f, 1.4f, 1.0f, false) == 1.0f && ZoomView::View_Zoom(1.0f, 1.6f, 2.0f, false) == 1.5f, "the half stop is crossed both ways");

	// The models' own pictures: which screens can fill more than the largest texture of the first kind.
	Check(ZoomView::Can_Outgrow_Tiles(3840, 2160, 6144) && ZoomView::Can_Outgrow_Tiles(3440, 1440, 6144), "a 4K or a wide screen can need the largest texture");
	Check(!ZoomView::Can_Outgrow_Tiles(2560, 1440, 6144) && !ZoomView::Can_Outgrow_Tiles(1920, 1080, 6144), "a 1440p or a 1080p screen does not");
	Check(ZoomView::Can_Outgrow_Tiles(30000, 30000, 8192) && !ZoomView::Can_Outgrow_Tiles(0, 0, 6144), "no size overflows");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
