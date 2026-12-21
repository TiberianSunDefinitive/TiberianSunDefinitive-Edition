/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "point.h"
#include "rect.h"


/*
 * Camera zoom. Observers in every ruleset, and players under the Definitive rules with the
 * "Camera zoom" option on, can magnify the battlefield 1x to 4x, never below 1x.
 *
 * Two numbers drive it. The shown zoom is a float eased every rendered frame; only the presenter
 * and the mouse mapping read it. The view zoom is what the drawn view (TacticalRect) is sized for:
 * the top left ceil(1/z) of the tactical area, so a closer view costs less to draw. It changes at
 * most once per gesture and never exceeds the shown zoom, so the drawn view always holds the part
 * shown, which sits at a fractional offset inside it. The presenter magnifies that part over the
 * whole area as the last step of the scene: point sampled at a whole factor on whole pixels, sharp
 * bilinear otherwise. The wheel and keys rest only on whole factors, so the blended picture shows
 * only while the zoom moves (and at a starting zoom between two of them). The interface over the battlefield (messages, tooltips, the HUD readouts)
 * stays native on every display path (video.h Video_Ui_Screen_Layer), and layout that belongs to
 * the screen rather than the view (sidebar, tab strip, radar button, tooltips, the message area,
 * the HUD readouts in hud.cpp) reads Tactical_Screen_Rect.
 *
 * With the option off, observers keep whole steps applied at once and players have no zoom. The
 * zoom is held at 1x while a mission's scripted zoom or input lock runs. When starting units
 * arrive by transport (StartDelivery), a player opens at 2x on their starting position and glides
 * back to Options.CameraZoomStart once orders open, unless they zoom manually first.
 *
 * Render and input only: nothing here touches the simulation, no event, nothing saved.
 */

float const CAMERA_ZOOM_MIN = 1.0f;
float const CAMERA_ZOOM_MAX = 4.0f;

// May the local player zoom in this match (an observer, or a player as described above)?
bool Observer_Zoom_Allowed(void);

// Does a zoom step from the wheel or keys take effect now (allowed and not held)?
bool Camera_Zoom_Takes_Input(void);

// The shown zoom this frame, 1 when the zoom is not in use.
float Camera_Zoom(void);

// The zoom the shown zoom is easing towards.
float Camera_Zoom_Target(void);

// Moves the target by one stop (1x, 2x, 3x, 4x) per notch; fractions of a notch add up. The battlefield point under the mouse stays put when it is over the tactical area and
// at_mouse is set; otherwise the centre of the view does.
void Camera_Zoom_Step(float notches, bool at_mouse);

// Sends the target back to 1x about the centre of the view.
void Camera_Zoom_Reset_View(void);

// The shown part of the drawn view, composite pixels, fractional.
void Camera_Zoom_Shown(float & x, float & y, float & w, float & h);

// The whole composite pixels that cover the shown part: what is on screen this frame.
Rect Camera_Zoom_Shown_Rect(void);

// Eases the zoom and resizes the view when a gesture needs it. Called at the start of each
// rendered frame (gscreen.cpp).
void Observer_Zoom_Apply(void);

// A new match or load: the next allowed frame starts at the starting zoom (Options.CameraZoomStart).
void Observer_Zoom_Reset(void);

// Records the unclamped absolute map pixel the starting zoom centres on for a new match.
void Observer_Zoom_Set_Start_Focus(Point2D const & focus);

// The part of the given tactical screen area the view is drawn into at the current view zoom.
Rect Observer_Zoom_View_Rect(Rect const & full);

// Maps a composite pixel over the tactical screen area to the pixel of the drawn view that
// shows the same spot of the battlefield, through the shown part. Points outside the area are
// returned unchanged.
Point2D Observer_Zoom_Screen_To_View(Point2D const & screen);

// As Observer_Zoom_Screen_To_View, but for any point, so that a drag which leaves the tactical
// area keeps the scale it started with.
Point2D Observer_Zoom_Screen_To_View_Any(Point2D const & screen);

// The composite pixel that shows a given pixel of the drawn view: the reverse mapping.
Point2D Observer_Zoom_View_To_Screen(Point2D const & point);

// The mouse mapped into the drawn view (Observer_Zoom_Screen_To_View), and whether it is over the
// tactical area. Use this, not the raw mouse against TacticalRect, for anything on the battlefield.
bool Camera_Zoom_Mouse(Point2D & view_point);

// Is a zoom step resizing the view right now? (The screen layout itself is unchanged.)
bool Observer_Zoom_Is_Resizing(void);

// Hands the current view and screen rectangles to the presenter (video.h).
void Observer_Zoom_Publish(void);

// The screen area the tactical view fills, whether or not it is zoomed.
Rect & Tactical_Screen_Rect(void);
