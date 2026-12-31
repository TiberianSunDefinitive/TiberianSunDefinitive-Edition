/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "observerzoom.h"

#include "_map.h"
#include "_rect.h"
#include "_tactica.h"
#include "_xmouse.h"
#include "autodetail.h"
#include "compositedirty.h"
#include "dbgprint.h"
#include "globals.h"
#include "goptions.h"
#include "gscreen.h"
#include "house.h"
#include "liveplay.h"
#include "misc.h"
#include "options.h"
#include "rulegate.h"
#include "scenario.h"
#include "session.h"
#include "shellscreen.h"
#include "startdelivery.h"
#include "tactical.h"
#include "video.h"
#include "viewdiag.h"
#include "zoomview.h"

#include <algorithm>
#include <chrono>
#include <cmath>


static float _Shown = 1.0f;			// Eased every frame; the presenter and the mouse mapping read it.
static float _Target = 1.0f;		// Where _Shown is heading: a whole factor, or the starting zoom.
static float _Pending = 0.0f;		// Wheel travel short of a whole notch, from a fine wheel or a touchpad.
static ZoomView::Glide _Glide;
static float _ViewZoom = 1.0f;		// What TacticalRect is sized for; never above _Shown.
static float _OffsetX = 0.0f;		// The shown part's top left inside the drawn view, view pixels.
static float _OffsetY = 0.0f;
static bool _Resizing = false;
static bool _StartPending = true;
static bool _HeldLast = false;
static bool _HasStartFocus = false;
static Point2D _StartFocus(0, 0);

// The absolute map pixel held under a point of the tactical area while a gesture runs.
static bool _Anchored = false;
static ZoomView::Anchor _AnchorX;
static ZoomView::Anchor _AnchorY;

// Where the last frame of the gesture left the view, to tell how far it has been scrolled since.
static bool _Placed = false;
static Point2D _PlacedAt(0, 0);
static int _PlacedWidth = 0;
static int _PlacedHeight = 0;

static std::chrono::steady_clock::time_point _LastTick;
static bool _Ticked = false;
static float _SettledSec = 0.0f;


bool Observer_Zoom_Is_Resizing(void)
{
	return(_Resizing);
}


bool Observer_Zoom_Allowed(void)
{
	if (!ScenarioActive || Debug_Map || PlayerPtr == NULL || TacticalMap == NULL) {
		return(false);
	}
	if (Session.Type != GAME_NORMAL && PlayerPtr->IsObserver) {
		return(true);
	}
	return(Options.CameraZoom && RuleGate::Player_Camera_Zoom());
}


/// <summary>
/// Is the camera zoom held at 1x by the mission: its scripted zoom, or its input lock?
/// </summary>
static bool Zoom_Held(void)
{
	return(TacticalMap->ZoomFactor != 1.0 || (Scen != NULL && Scen->IsInputLocked && !LivePlay::Editing()));
}


bool Camera_Zoom_Takes_Input(void)
{
	return(Observer_Zoom_Allowed() && !Zoom_Held());
}


float Camera_Zoom(void)
{
	return(_Shown);
}


float Camera_Buffer_Zoom(void)
{
	return _ViewZoom;
}


float Camera_Zoom_Target(void)
{
	return(_Target);
}


Rect & Tactical_Screen_Rect(void)
{
	return(TacticalScreenRect.Width > 0 && TacticalScreenRect.Height > 0 ? TacticalScreenRect : TacticalRect);
}


Rect Observer_Zoom_View_Rect(Rect const & full)
{
	if (_ViewZoom <= 1.0f || full.Width <= 0 || full.Height <= 0) {
		return(full);
	}
	int const width = (int)std::ceil(full.Width / _ViewZoom - 0.001f);
	int const height = (int)std::ceil(full.Height / _ViewZoom - 0.001f);
	return(Rect(full.X, full.Y, std::clamp(width, 1, full.Width), std::clamp(height, 1, full.Height)));
}


void Camera_Zoom_Shown(float & x, float & y, float & w, float & h)
{
	Rect const & full = Tactical_Screen_Rect();
	x = TacticalRect.X + _OffsetX;
	y = TacticalRect.Y + _OffsetY;
	w = full.Width / _Shown;
	h = full.Height / _Shown;
}


Rect Camera_Zoom_Shown_Rect(void)
{
	if (_Shown <= 1.0f) {
		return(TacticalRect);
	}
	float x, y, w, h;
	Camera_Zoom_Shown(x, y, w, h);
	int const x0 = std::max((int)std::floor(x), TacticalRect.X);
	int const y0 = std::max((int)std::floor(y), TacticalRect.Y);
	int const x1 = std::min((int)std::ceil(x + w), TacticalRect.X + TacticalRect.Width);
	int const y1 = std::min((int)std::ceil(y + h), TacticalRect.Y + TacticalRect.Height);
	return(Rect(x0, y0, std::max(1, x1 - x0), std::max(1, y1 - y0)));
}


/// <summary>
/// Is the mapping between the tactical area and the drawn view the identity?
/// </summary>
static bool Zoom_Is_Identity(void)
{
	return(_Shown <= 1.0f && _OffsetX == 0.0f && _OffsetY == 0.0f);
}


Point2D Observer_Zoom_Screen_To_View(Point2D const & screen)
{
	if (!Tactical_Screen_Rect().Is_Point_Within(screen)) {
		return(screen);
	}
	return(Observer_Zoom_Screen_To_View_Any(screen));
}


Point2D Observer_Zoom_Screen_To_View_Any(Point2D const & screen)
{
	Rect const & full = Tactical_Screen_Rect();
	if (Zoom_Is_Identity() || full.Width <= 0 || full.Height <= 0) {
		return(screen);
	}
	return(Point2D(
		TacticalRect.X + (int)std::floor(_OffsetX + (screen.X - full.X) / _Shown),
		TacticalRect.Y + (int)std::floor(_OffsetY + (screen.Y - full.Y) / _Shown)));
}


void Observer_Zoom_Screen_To_View_Exact(Point2D const & screen, float & x, float & y)
{
	Rect const & full = Tactical_Screen_Rect();
	if (Zoom_Is_Identity() || full.Width <= 0 || full.Height <= 0) {
		x = static_cast<float>(screen.X - TacticalRect.X);
		y = static_cast<float>(screen.Y - TacticalRect.Y);
		return;
	}
	x = static_cast<float>(_OffsetX + (screen.X - full.X) / _Shown);
	y = static_cast<float>(_OffsetY + (screen.Y - full.Y) / _Shown);
}


Point2D Observer_Zoom_View_To_Screen(Point2D const & point)
{
	Rect const & full = Tactical_Screen_Rect();
	if (Zoom_Is_Identity() || full.Width <= 0 || full.Height <= 0) {
		return(point);
	}
	return(Point2D(
		full.X + (int)std::lround((point.X - TacticalRect.X - _OffsetX) * _Shown),
		full.Y + (int)std::lround((point.Y - TacticalRect.Y - _OffsetY) * _Shown)));
}


bool Camera_Zoom_Mouse(Point2D & view_point)
{
	view_point = Point2D(0, 0);
	if (MouseCursor == NULL) {
		return(false);
	}
	Point2D const mouse = MouseCursor->Get_Mouse_Point();
	view_point = Observer_Zoom_Screen_To_View(mouse);
	return(Tactical_Screen_Rect().Is_Point_Within(mouse));
}


Rect Camera_Zoom_Part(float zoom)
{
	float x, y, w, h;
	Camera_Zoom_Shown(x, y, w, h);
	Point2D mouse;
	bool const at_mouse = Camera_Zoom_Mouse(mouse);
	float const about_x = at_mouse ? (float)mouse.X : x + w * 0.5f;
	float const about_y = at_mouse ? (float)mouse.Y : y + h * 0.5f;
	float const grown = _Shown / std::max(zoom, CAMERA_ZOOM_MIN);
	int const left = (int)std::floor(about_x - (about_x - x) * grown) - TacticalRect.X;
	int const top = (int)std::floor(about_y - (about_y - y) * grown) - TacticalRect.Y;
	return(Rect(left, top, (int)std::ceil(w * grown), (int)std::ceil(h * grown)));
}


void Observer_Zoom_Publish(void)
{
	Rect const & full = Tactical_Screen_Rect();
	float x, y, w, h;
	Camera_Zoom_Shown(x, y, w, h);
	Video_Set_Tactical_Zoom(x, y, w, h, full.X, full.Y, full.Width, full.Height);
	if (TacticalMap != nullptr) {
		Video_Set_Tactical_Zoom_Origin((double)TacticalMap->TacPixelX + _OffsetX, (double)TacticalMap->TacPixelY + _OffsetY, _Anchored);
	} else {
		Video_Set_Tactical_Zoom_Origin(0.0, 0.0, false);
	}
}


void Observer_Zoom_Reset(void)
{
	WorldDetail = AutoDetail();
	_Shown = 1.0f;
	_Target = 1.0f;
	_Pending = 0.0f;
	_Glide = ZoomView::Glide();
	_ViewZoom = 1.0f;
	_OffsetX = 0.0f;
	_OffsetY = 0.0f;
	_Anchored = false;
	_Placed = false;
	_HeldLast = false;
	_StartPending = true;
	_HasStartFocus = false;
	_StartFocus = Point2D(0, 0);
	_SettledSec = 0.0f;
	Video_Reset_Tactical_Zoom();
	Video_Set_Tactical_Zoom_Origin(0.0, 0.0, false);
}


void Observer_Zoom_Set_Start_Focus(Point2D const & focus)
{
	_StartFocus = focus;
	_HasStartFocus = true;
}


static bool Want_Delivery_Zoom(void)
{
	return(Session.Type != GAME_NORMAL && !Session.Play && PlayerPtr != NULL && !PlayerPtr->IsObserver
		&& Options.CameraZoom && StartDelivery::Is_Active());
}


/// <summary>
/// The zoom a match starts at (Options.CameraZoomStart): automatic is 1.5x on a frame at least
/// 2160 pixels high and 1x below it. With the option off, 1x.
/// </summary>
static float Start_Zoom(void)
{
	if (!Options.CameraZoom) {
		return(CAMERA_ZOOM_MIN);
	}
	static float const picks[] = { 1.0f, 1.25f, 1.5f, 2.0f };
	int const pick = std::clamp(Options.CameraZoomStart, 0, 4);
	if (pick == 0) {
		return(VideoModeHeight >= 2160 ? 1.5f : 1.0f);
	}
	return(picks[pick - 1]);
}


/// <summary>
/// Holds the map point now under a point of the tactical area there while the zoom moves: the
/// mouse when at_mouse is set and it is over the area, else the centre.
/// </summary>
static void Capture_Anchor(bool at_mouse)
{
	_Glide.Tail = 0.0;	// Carry the speed into a new gesture from the position on screen.
	Rect const full = Tactical_Screen_Rect();
	float sx = full.Width * 0.5f;
	float sy = full.Height * 0.5f;
	if (at_mouse && MouseCursor != NULL) {
		Point2D const mouse = MouseCursor->Get_Mouse_Point();
		if (full.Is_Point_Within(mouse)) {
			sx = (float)(mouse.X - full.X) + 0.5f;
			sy = (float)(mouse.Y - full.Y) + 0.5f;
		}
	}
	_AnchorX.Screen = sx;
	_AnchorY.Screen = sy;
	_AnchorX.Map = (double)TacticalMap->TacPixelX + _OffsetX + sx / _Shown;
	_AnchorY.Map = (double)TacticalMap->TacPixelY + _OffsetY + sy / _Shown;
	double const goal = Zoom_Held() ? 1.0 : (double)_Target;
	ZoomView::Rest_On_Pixels(_AnchorX, goal);
	ZoomView::Rest_On_Pixels(_AnchorY, goal);
	_Anchored = true;
	_Placed = false;
	_SettledSec = 0.0f;
}


void Camera_Zoom_Step(float notches, bool at_mouse)
{
	if (notches == 0.0f || !Camera_Zoom_Takes_Input()) {
		return;
	}
	int const steps = ZoomView::Take_Steps(_Pending, notches);
	if (steps == 0) {
		return;
	}
	_Target = ZoomView::Step_Stop(_Target, steps, CAMERA_ZOOM_MIN, CAMERA_ZOOM_MAX);
	Capture_Anchor(at_mouse);
}


void Camera_Zoom_Reset_View(void)
{
	if (!Camera_Zoom_Takes_Input()) {
		return;
	}
	_Pending = 0.0f;
	_Target = CAMERA_ZOOM_MIN;
	Capture_Anchor(false);
}


bool Camera_Zoom_Bench_Set(float zoom)
{
	if (!Camera_Zoom_Takes_Input()) {
		return(false);
	}
	_StartPending = false;
	Capture_Anchor(false);
	_Pending = 0.0f;
	_Target = std::clamp(zoom, CAMERA_ZOOM_MIN, CAMERA_ZOOM_MAX);
	_Shown = _Target;
	_Glide = ZoomView::Glide();
	_SettledSec = 1.0f;
	return(true);
}


bool Camera_Zoom_Bench_At_Rest(void)
{
	return(!_StartPending && !_Anchored && _Shown == _Target && _ViewZoom == _Shown);
}


/// <summary>
/// Sizes the drawn view for a new view zoom. The caller sets the tactical position again.
/// </summary>
static void Resize_View(Rect const & full, float view_zoom)
{
	_ViewZoom = view_zoom;
	_Resizing = true;
	Map.Set_View_Dimensions(full);
	_Resizing = false;
}


void Camera_Zoom_Restore(Point2D const & center, float zoom)
{
	Observer_Zoom_Reset();
	_StartPending = false;
	if (Camera_Zoom_Takes_Input()) _Shown = _Target = std::clamp(zoom, CAMERA_ZOOM_MIN, CAMERA_ZOOM_MAX);
	Resize_View(Tactical_Screen_Rect(), _Shown);
	TacticalMap->Set_Tactical_Position(center);
	CompositeDirty_Reset();
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
	Observer_Zoom_Publish();
}


static bool View_Matches(Rect const & full)
{
	Rect const want = Observer_Zoom_View_Rect(full);
	return(TacticalRect.Width == want.Width && TacticalRect.Height == want.Height);
}


void Observer_Zoom_Apply(void)
{
	std::chrono::steady_clock::time_point const now = std::chrono::steady_clock::now();
	float const dt = _Ticked ? std::clamp(std::chrono::duration<float>(now - _LastTick).count(), 0.0f, 0.25f) : 0.0f;
	_LastTick = now;
	_Ticked = true;

	Rect const full = Tactical_Screen_Rect();
	bool const laid_out = ScenarioActive && TacticalMap != NULL && TacticalScreenRect.Width > 0 && TacticalScreenRect.Height > 0;

	if (!laid_out || !Observer_Zoom_Allowed()) {
		bool const was = _Shown != 1.0f || _ViewZoom != 1.0f || _OffsetX != 0.0f || _OffsetY != 0.0f || _Anchored;
		_Shown = 1.0f;
		_Target = 1.0f;
		_Pending = 0.0f;
		_Glide = ZoomView::Glide();
		_ViewZoom = 1.0f;
		_OffsetX = 0.0f;
		_OffsetY = 0.0f;
		_Anchored = false;
		_Placed = false;
		_SettledSec = 0.0f;
		if (laid_out && !View_Matches(full)) {
			Resize_View(full, 1.0f);
			Map.Flag_To_Redraw(GS_REDRAW_ALL);
			Observer_Zoom_Publish();
		} else if (was) {
			Observer_Zoom_Publish();
		}
		return;
	}

	bool const smooth = Options.CameraZoom;
	bool const held = Zoom_Held();
	if (_StartPending) {
		_StartPending = false;
		_Target = ZoomView::Delivery_Start_Zoom(Start_Zoom(), Want_Delivery_Zoom());
		// A loaded game brings the view origin of the size it was saved at; the anchor needs this view's.
		TacticalMap->Set_Tactical_Position(TacticalMap->Get_Tactical_Position());
		Capture_Anchor(false);
		if (_HasStartFocus) {
			_AnchorX.Map = (double)_StartFocus.X;
			_AnchorY.Map = (double)_StartFocus.Y;
			_HasStartFocus = false;
		}
		_Shown = held ? 1.0f : _Target;
	}
	if (held != _HeldLast) {
		_HeldLast = held;
		Capture_Anchor(false);
	}
	if (!smooth) {
		_Target = std::round(_Target);
	}

	float const goal = held ? 1.0f : _Target;
	float const before = _Shown;
	if (!smooth || held || _Shown == goal) {
		// A scripted zoom must not stack on the camera zoom, so the hold takes effect at once.
		_Shown = goal;
		_Glide = ZoomView::Glide();
	} else {
		_Shown = std::clamp(ZoomView::Glide_To(_Glide, _Shown, goal, dt), CAMERA_ZOOM_MIN, CAMERA_ZOOM_MAX);
	}
	bool const settled = _Shown == goal;
	if (!settled) {
		_SettledSec = 0.0f;
	} else {
		_SettledSec += dt;
	}

	// Where the shown part's top left must sit, absolute map pixels: under the anchor while a
	// gesture runs, else where it is. A scroll since the last frame of the gesture carries the anchor along.
	double want_x = (double)TacticalMap->TacPixelX + _OffsetX;
	double want_y = (double)TacticalMap->TacPixelY + _OffsetY;
	if (_Anchored) {
		double scrolled_x = 0.0;
		double scrolled_y = 0.0;
		bool const as_before = Viewdiag_Edge_Debug() == 7;	// Bench only.
		if (!as_before && _Placed && TacticalRect.Width == _PlacedWidth && TacticalRect.Height == _PlacedHeight) {
			Point2D const now_at = TacticalMap->Get_Tactical_Position();
			scrolled_x = now_at.X - _PlacedAt.X;
			scrolled_y = now_at.Y - _PlacedAt.Y;
		}
		Rect camera;
		bool const boxed = !as_before && TacticalMap->Camera_World_Rect(camera);
		want_x = ZoomView::Place(_AnchorX, _Shown, scrolled_x, full.Width / _Shown, boxed, camera.X, camera.Width);
		want_y = ZoomView::Place(_AnchorY, _Shown, scrolled_y, full.Height / _Shown, boxed, camera.Y, camera.Height);
	}

	// The drawn view changes only when the glide reaches another stop or comes to rest.
	bool const settled_long = !smooth || held || _SettledSec >= 0.15f;
	float const view_zoom = ZoomView::View_Zoom(_ViewZoom, _Shown, goal, settled_long);
	bool const resize = view_zoom != _ViewZoom || !View_Matches(full);
	// World supersampling = Auto gives detail up, or takes it back, only while the zoom rests.
	bool const eased = WorldDetail.Tick(dt, Video_Gpu_Time_Ms(), (Options.RenderFPS > 0) ? 1000.0 / Options.RenderFPS : 0.0,
		settled_long && !held && !resize && !Viewdiag_Hold_Detail());
	if (eased) {
		DebugString("Zoom %.2f: graphics %.1f ms a picture, World supersampling = Auto goes to step %d\n", _Shown, Video_Gpu_Time_Ms(), WorldDetail.Step());
	}
	if (resize) {
		Resize_View(full, view_zoom);
	}

	bool moved = false;
	if (_Anchored || resize) {
		double const left = settled ? std::round(want_x) : std::floor(want_x);
		double const top = settled ? std::round(want_y) : std::floor(want_y);
		Point2D const position((int)left + TacticalRect.Width / 2, (int)top + TacticalRect.Height / 2);
		Point2D const current = TacticalMap->Get_Tactical_Position();
		if (position.X != current.X || position.Y != current.Y) {
			TacticalMap->Set_Tactical_Position(position);
			moved = true;
		}
		_OffsetX = (float)(want_x - TacticalMap->TacPixelX);
		_OffsetY = (float)(want_y - TacticalMap->TacPixelY);
	}
	_Placed = _Anchored;
	_PlacedAt = TacticalMap->Get_Tactical_Position();
	_PlacedWidth = TacticalRect.Width;
	_PlacedHeight = TacticalRect.Height;
	if (settled && _ViewZoom == _Shown) {
		// At rest the drawn view is the shown part on whole pixels, so a whole factor stays point sampled.
		_OffsetX = 0.0f;
		_OffsetY = 0.0f;
		_Anchored = false;
		_Placed = false;
	} else {
		_OffsetX = std::clamp(_OffsetX, 0.0f, std::max(0.0f, TacticalRect.Width - full.Width / _Shown));
		_OffsetY = std::clamp(_OffsetY, 0.0f, std::max(0.0f, TacticalRect.Height - full.Height / _Shown));
	}

	if (resize) {
		CompositeDirty_Reset();
		Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
	} else if (moved || _Shown != before) {
		Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
	}
	Viewdiag_Zoom_Placed(_Shown, (double)TacticalMap->TacPixelX + _OffsetX, (double)TacticalMap->TacPixelY + _OffsetY, _Anchored);
	Observer_Zoom_Publish();
}
