/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "renderinterp.h"

#include "bgfxbackend.h"
#include "display.h"
#include "globals.h"
#include "idleanim.h"
#include "layer.h"
#include "goptions.h"
#include "object.h"
#include "spawner.h"
#include "techno.h"
#include "turnsmooth.h"
#include "win.h"

#include "special.hh"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <unordered_map>


namespace RenderInterp
{
	Point2D DrawOffset(0, 0);
}


namespace
{
	struct InterpEntry
	{
		// Compared against to catch a recycled ID; never dereferenced.
		ObjectClass const * Object = nullptr;
		Coord Older;
		Coord Prev;
		Coord Curr;
		bool HasOlder = false;
		unsigned short PrevBody = 0;
		unsigned short CurrBody = 0;
		unsigned short PrevTurret = 0;
		unsigned short CurrTurret = 0;
		unsigned int SeenCapture = 0;
	};

	std::unordered_map<int, InterpEntry> _Entries;
	unsigned int _CaptureCount = 0;
	int _LastFrame = -1;
	bool _HasCapture = false;
	double _TickMs = 0.0;
	LONGLONG _TickStart = 0;
	LONGLONG _CaptureTime = 0;
	double _CountsPerMs = 0.0;
	LONGLONG _LastCaptureAt = 0;
	LONGLONG _WallLast = 0;
	double _WallSeconds = 0.0;


	LONGLONG Now(void)
	{
		LARGE_INTEGER count;
		QueryPerformanceCounter(&count);
		return(count.QuadPart);
	}


	double Counts_Per_Ms(void)
	{
		if (_CountsPerMs <= 0.0) {
			LARGE_INTEGER freq;
			QueryPerformanceFrequency(&freq);
			_CountsPerMs = static_cast<double>(freq.QuadPart) / 1000.0;
		}
		return(_CountsPerMs);
	}


	bool Is_Interpolated_Kind(RTTIType rtti)
	{
		// Projectiles too: shells and missiles glide between ticks instead of stepping.
		return(rtti == RTTI_UNIT || rtti == RTTI_INFANTRY || rtti == RTTI_AIRCRAFT || rtti == RTTI_BULLET);
	}


	int Lerp_Int(int from, int to, float alpha)
	{
		return(from + static_cast<int>(std::lround(static_cast<double>(to - from) * alpha)));
	}


	// Turns the short way round the circle.
	unsigned short Lerp_Angle(unsigned short from, unsigned short to, float alpha)
	{
		int diff = static_cast<short>(static_cast<unsigned short>(to - from));
		return(static_cast<unsigned short>(from + static_cast<int>(std::lround(diff * alpha))));
	}
}


void RenderInterp::Mark_Tick_Start(void)
{
	_TickStart = Now();
}


void RenderInterp::Capture(int frame, double tick_ms)
{
	_TickMs = tick_ms;

	/*
	 * Frames are measured from the start of the tick, so the first frame drawn after it shows
	 * the fraction the tick's own logic already used up and motion carries on without a jump.
	 */
	LONGLONG now = Now();
	_LastCaptureAt = now;
	_CaptureTime = (_TickStart != 0 && _TickStart <= now) ? _TickStart : now;
	_TickStart = 0;

	// A frame that did not follow on from the last capture (a load, a restart) snaps everything.
	bool snap_all = !_HasCapture || frame != _LastFrame + 1;
	_LastFrame = frame;
	_CaptureCount++;

	for (int layer = LAYER_FIRST; layer < LAYER_COUNT; layer++) {
		for (int i = 0; i < DisplayClass::Layer[layer].Count(); i++) {
			ObjectClass const * object = DisplayClass::Layer[layer][i];
			if (object == nullptr || object->ID <= 0 || !Is_Interpolated_Kind(object->RTTI)) {
				continue;
			}

			Coord coord = object->Center_Coord();
			unsigned short body = 0;
			unsigned short turret = 0;
			if (object->Is_Techno()) {
				TechnoClass const * techno = static_cast<TechnoClass const *>(object);
				body = static_cast<unsigned short>(techno->PrimaryFacing.Current().As_Int());
				turret = static_cast<unsigned short>(techno->SecondaryFacing.Current().As_Int());
			}

			auto found = _Entries.find(object->ID);
			bool fresh = (found == _Entries.end());
			InterpEntry & entry = fresh ? _Entries[object->ID] : found->second;

			bool snap = snap_all || fresh || entry.Object != object || entry.SeenCapture != _CaptureCount - 1
				|| std::abs(coord.X - entry.Curr.X) > CELL_LEPTON_W
				|| std::abs(coord.Y - entry.Curr.Y) > CELL_LEPTON_H
				|| std::abs(coord.Z - entry.Curr.Z) > CELL_LEPTON_W;

			entry.Object = object;
			entry.HasOlder = !snap;
			entry.Older = entry.Prev;
			entry.Prev = snap ? coord : entry.Curr;
			entry.PrevBody = snap ? body : entry.CurrBody;
			entry.PrevTurret = snap ? turret : entry.CurrTurret;
			entry.Curr = coord;
			entry.CurrBody = body;
			entry.CurrTurret = turret;
			entry.SeenCapture = _CaptureCount;
		}
	}

	for (auto it = _Entries.begin(); it != _Entries.end(); ) {
		if (it->second.SeenCapture != _CaptureCount) {
			it = _Entries.erase(it);
		} else {
			++it;
		}
	}

	_HasCapture = true;
}


float RenderInterp::Alpha(void)
{
	if (!_HasCapture || _TickMs <= 0.0) {
		return(1.0f);
	}
	if (Backend_Get_Visual_Mode() == VISUAL_MODE_CLASSIC_1999 || Spawner_Frame_Checksum()) {
		return(1.0f);
	}
	if (SpecialDialog != SDLG_NONE) {
		return(1.0f);
	}

	double elapsed = static_cast<double>(Now() - _CaptureTime) / Counts_Per_Ms();
	return(static_cast<float>(std::clamp(elapsed / _TickMs, 0.0, 1.0)));
}


double RenderInterp::Wall_Seconds(void)
{
	// Checksum runs draw the GPU world on game time, so a repeated match gives the same frame images.
	if (Spawner_Frame_Checksum()) {
		return(static_cast<double>(Spawner_Render_Clock_Ms()) * 0.001);
	}
	LONGLONG now = Now();
	if (_WallLast != 0 && now > _WallLast) {
		double dt = static_cast<double>(now - _WallLast) / (Counts_Per_Ms() * 1000.0);
		// No tick captured for half a second means the game is paused or held by a dialog.
		bool running = !_HasCapture || static_cast<double>(now - _LastCaptureAt) / (Counts_Per_Ms() * 1000.0) < 0.5;
		if (running) {
			_WallSeconds += std::min(dt, 0.25);
		}
	}
	_WallLast = now;
	return(_WallSeconds);
}


bool RenderInterp::Lerp(ObjectClass const * object, Coord & coord, unsigned short * body, unsigned short * turret)
{
	if (object == nullptr) {
		return(false);
	}

	auto found = _Entries.find(object->ID);
	if (found == _Entries.end() || found->second.Object != object) {
		return(false);
	}

	InterpEntry const & entry = found->second;
	float alpha = Alpha();

	coord = Coord(
		Lerp_Int(entry.Prev.X, entry.Curr.X, alpha),
		Lerp_Int(entry.Prev.Y, entry.Curr.Y, alpha),
		Lerp_Int(entry.Prev.Z, entry.Curr.Z, alpha));

	unsigned short body_angle = Lerp_Angle(entry.PrevBody, entry.CurrBody, alpha);

	/*
	 * Smooth turning: a moving vehicle follows a spline through its tick positions and heads along its
	 * tangent. The drawn point stays in a cell the vehicle occupies at one of the two ticks.
	 */
	if (Options.SmoothTurning && object->RTTI == RTTI_UNIT && Backend_Get_Visual_Mode() != VISUAL_MODE_CLASSIC_1999
		&& !Spawner_Frame_Checksum() && (entry.Prev.X != entry.Curr.X || entry.Prev.Y != entry.Curr.Y)) {
		TurnSmooth::PathSample const sample = TurnSmooth::Sample_Path(
			TurnSmooth::Vec{double(entry.Older.X), double(entry.Older.Y)}, entry.HasOlder,
			TurnSmooth::Vec{double(entry.Prev.X), double(entry.Prev.Y)}, TurnSmooth::Vec{double(entry.Curr.X), double(entry.Curr.Y)}, alpha);
		Coord drawn = coord;
		drawn.X = static_cast<int>(std::lround(sample.Point.X));
		drawn.Y = static_cast<int>(std::lround(sample.Point.Y));
		Cell const cell = drawn.As_Cell();
		if (cell == entry.Prev.As_Cell() || cell == entry.Curr.As_Cell()) {
			coord = drawn;
		}
		double const step = std::hypot(double(entry.Curr.X - entry.Prev.X), double(entry.Curr.Y - entry.Prev.Y));
		body_angle = TurnSmooth::Tangent_Heading(body_angle, sample.Tangent, step);
	}

	if (body != nullptr) {
		*body = body_angle;
	}
	if (turret != nullptr) {
		*turret = Lerp_Angle(entry.PrevTurret, entry.CurrTurret, alpha);
	}
	return(true);
}


bool RenderInterp::Host_Shift(ObjectClass const * host, int & dx, int & dy, int & dz)
{
	dx = dy = dz = 0;
	Coord smoothed;
	if (host == nullptr || !Options.SmoothStructureAnims || !Lerp(host, smoothed)) {
		return(false);
	}
	Coord const sim = host->Center_Coord();
	dx = smoothed.X - sim.X;
	dy = smoothed.Y - sim.Y;
	dz = smoothed.Z - sim.Z;
	return(true);
}


void RenderInterp::Clear(void)
{
	_Entries.clear();
	_HasCapture = false;
	_LastFrame = -1;
	_TickStart = 0;
	DrawOffset = Point2D(0, 0);
	IdleAnim::Clear();	// Vehicle idle state is the same kind of per-object presentation memory.
}
