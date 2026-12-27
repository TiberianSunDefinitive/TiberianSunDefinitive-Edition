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
#include "devoptions.h"
#include "flightattitude.h"
#include "vehicleattitude.h"
#include "turretsink.h"
#include "infantryphysicsfx.h"
#include "hdpictures.h"
#include "display.h"
#include "framesmooth.h"
#include "gameclock.h"
#include "globals.h"
#include "idleanim.h"
#include "ilocos.h"
#include "infantry.h"
#include "layer.h"
#include "goptions.h"
#include "object.h"
#include "spawner.h"
#include "techno.h"
#include "turnsmooth.h"
#include "unit.h"
#include "unittype.h"
#include "building3d.h"
#include "vehicle3d.h"
#include "wheel.h"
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
	struct InterpState
	{
		Coord At;
		unsigned short Body = 0;
		unsigned short Turret = 0;
		InfantryFrames::Moment Soldier;	// Infantry only.
	};

	int const HISTORY = FrameSmooth::PRESENT_HISTORY;

	/*
	 * The object's state after each of the last HISTORY ticks, slot = capture number mod HISTORY. A snap fills
	 * every slot with the new state, so a picture drawn earlier than the snap shows the object where it is now.
	 */
	struct InterpEntry
	{
		// Compared against to catch a recycled ID; never dereferenced.
		ObjectClass const * Object = nullptr;
		InterpState Ring[FrameSmooth::PRESENT_HISTORY];
		unsigned int SnapCapture = 0;	// Capture number of the last snap: slots before it hold no real motion.
		unsigned int SeenCapture = 0;

		static size_t Slot(long long capture) { return(static_cast<size_t>(((capture % HISTORY) + HISTORY) % HISTORY)); }
		InterpState const & At(long long capture) const { return(Ring[Slot(capture)]); }
		InterpState & At(long long capture) { return(Ring[Slot(capture)]); }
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
	double _GameTicks = 0.0;	// GameClock: the tick the last frame showed, never running backwards.

	// Presentation clock: once per drawn frame, how many ticks behind the latest one the picture is drawn.
	FrameSmooth::PresentClock _Clock;
	double _Behind = 0.0;
	bool _Paused = false;
	int _PauseDepth = 0;
	LONGLONG _PauseAt = 0;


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


	bool Is_Interpolated(ObjectClass const & object)
	{
		if (object.RTTI == RTTI_INFANTRY) {
			return(static_cast<InfantryClass const &>(object).Has_Glide_Art());
		}
		// Projectiles too: shells and missiles glide between ticks instead of stepping.
		return(FrameSmooth::Is_Interpolated_Kind(object.RTTI));
	}


	InterpEntry const * Find_Entry(ObjectClass const * object)
	{
		if (object == nullptr) {
			return(nullptr);
		}
		auto found = _Entries.find(object->ID);
		if (found == _Entries.end() || found->second.Object != object) {
			return(nullptr);
		}
		if (object->RTTI == RTTI_INFANTRY && !static_cast<InfantryClass const *>(object)->Is_Gliding()) {
			return(nullptr);
		}
		return(&found->second);
	}


	InfantryFrames::Moment Soldier_Moment(InfantryClass const & soldier)
	{
		InfantryFrames::Moment moment;
		moment.Doing = soldier.Doing;
		moment.Stage = soldier.Fetch_Stage();
		moment.Timer = soldier.Fetch_Timer();
		moment.Rate = soldier.Fetch_Rate();
		moment.Slot = soldier.Shape_Slot();
		moment.Turn = static_cast<float>(moment.Slot);
		return(moment);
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
	FrameSmooth::Present_Capture(_Clock, static_cast<long long>(_CaptureCount), static_cast<double>(_CaptureTime) / Counts_Per_Ms(), tick_ms, snap_all);

	for (int layer = LAYER_FIRST; layer < LAYER_COUNT; layer++) {
		for (int i = 0; i < DisplayClass::Layer[layer].Count(); i++) {
			ObjectClass const * object = DisplayClass::Layer[layer][i];
			if (object == nullptr || object->ID <= 0 || !Is_Interpolated(*object)) {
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

			bool snap = snap_all || fresh || entry.Object != object || entry.SeenCapture != _CaptureCount - 1;
			if (!snap) {
				Coord const & last = entry.At(_CaptureCount - 1).At;
				snap = std::abs(coord.X - last.X) > CELL_LEPTON_W
					|| std::abs(coord.Y - last.Y) > CELL_LEPTON_H
					|| std::abs(coord.Z - last.Z) > CELL_LEPTON_W;
			}

			InterpState state;
			state.At = coord;
			state.Body = body;
			state.Turret = turret;
			if (object->RTTI == RTTI_INFANTRY) {
				state.Soldier = Soldier_Moment(*static_cast<InfantryClass const *>(object));
				if (!snap) {
					state.Soldier.Turn = InfantryFrames::Turn_Step(entry.At(_CaptureCount - 1).Soldier, state.Soldier.Doing, state.Soldier.Slot);
				}
			}
			entry.Object = object;
			if (snap) {
				for (InterpState & slot : entry.Ring) {
					slot = state;
				}
				entry.SnapCapture = _CaptureCount;
			} else {
				entry.At(_CaptureCount) = state;
			}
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


void RenderInterp::Pause(void)
{
	if (_PauseDepth++ == 0) {
		_Paused = true;
		_PauseAt = Now();
	}
}


void RenderInterp::Resume(void)
{
	if (_PauseDepth <= 0) {
		_Paused = false;
		_PauseAt = 0;
		return;
	}
	if (--_PauseDepth == 0 && _Paused) {
		LONGLONG const now = Now();
		LONGLONG const delta_qpc = (now > _PauseAt) ? (now - _PauseAt) : 0;
		double const now_ms = static_cast<double>(now) / Counts_Per_Ms();
		double const delta_ms = static_cast<double>(delta_qpc) / Counts_Per_Ms();
		if (_Clock.Valid) {
			_Clock.LatestStart = std::min(_Clock.LatestStart + delta_ms, now_ms);
			if (_Clock.Framed) {
				_Clock.LastFrame = std::min(_Clock.LastFrame + delta_ms, now_ms);
			}
		}
		if (_TickStart != 0) _TickStart = std::min(_TickStart + delta_qpc, now);
		if (_CaptureTime != 0) _CaptureTime = std::min(_CaptureTime + delta_qpc, now);
		if (_LastCaptureAt != 0) _LastCaptureAt = std::min(_LastCaptureAt + delta_qpc, now);
		if (_WallLast != 0) _WallLast = std::min(_WallLast + delta_qpc, now);
		_Paused = false;
		_PauseAt = 0;
	}
}


void RenderInterp::Begin_Frame(void)
{
	if (_Paused) {
		return;
	}
	_Behind = FrameSmooth::Present_Frame(_Clock, static_cast<double>(Now()) / Counts_Per_Ms());
	GameClock::Advance(_GameTicks, _Clock.Valid, _Clock.Pos, static_cast<long long>(_CaptureCount));
}


double RenderInterp::Behind(void)
{
	if (!_HasCapture || _TickMs <= 0.0) {
		return(0.0);
	}
	if (Backend_Get_Visual_Mode() == VISUAL_MODE_CLASSIC_1999 || Spawner_Frame_Checksum()) {
		return(0.0);
	}
	return(std::clamp(_Behind, 0.0, FrameSmooth::PRESENT_MAX_BEHIND));
}


float RenderInterp::Alpha(void)
{
	return(static_cast<float>(std::clamp(1.0 - Behind(), 0.0, 1.0)));
}


double RenderInterp::Wall_Seconds(void)
{
	// Checksum runs draw the GPU world on game time, so a repeated match gives the same frame images.
	if (Spawner_Frame_Checksum()) {
		return(static_cast<double>(Spawner_Render_Clock_Ms()) * 0.001);
	}
	if (_Paused) {
		return(_WallSeconds);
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


double RenderInterp::Game_Seconds(void)
{
	if (Spawner_Frame_Checksum()) {
		return(static_cast<double>(Spawner_Render_Clock_Ms()) * 0.001);
	}
	return(GameClock::Seconds(_GameTicks));
}


bool RenderInterp::Lerp(ObjectClass const * object, Coord & coord, unsigned short * body, unsigned short * turret)
{
	InterpEntry const * const found = Find_Entry(object);
	if (found == nullptr) {
		return(false);
	}

	/*
	 * The picture lies Behind() ticks before the latest capture: between capture hi - 1 and hi, alpha of the
	 * way. While frames come faster than ticks this is the last two captures, as it always was.
	 */
	InterpEntry const & entry = *found;
	double const behind = Behind();
	long long const back = static_cast<long long>(std::floor(behind));
	long long const hi = static_cast<long long>(_CaptureCount) - back;
	long long const lo = hi - 1;
	float const alpha = static_cast<float>(1.0 - (behind - static_cast<double>(back)));
	bool const has_lo = lo >= static_cast<long long>(entry.SnapCapture);
	InterpState const & curr_state = entry.At(hi);
	InterpState const & prev_state = has_lo ? entry.At(lo) : curr_state;
	bool const has_older = lo - 1 >= static_cast<long long>(entry.SnapCapture);
	InterpState const & older_state = has_older ? entry.At(lo - 1) : prev_state;
	Coord const & prev = prev_state.At;
	Coord const & curr = curr_state.At;

	coord = Coord(
		Lerp_Int(prev.X, curr.X, alpha),
		Lerp_Int(prev.Y, curr.Y, alpha),
		Lerp_Int(prev.Z, curr.Z, alpha));

	bool is_wheeled_car = false;
	if (object->RTTI == RTTI_UNIT) {
		UnitClass const * unit = static_cast<UnitClass const *>(object);
		is_wheeled_car = unit->Class != nullptr
			&& Is_Wheeled_Locomotion(unit->Class->Locomotor)
			&& !unit->Class->IsTrain
			&& unit->CurrentTube < 0
			&& unit->HeightAGL == 0
			&& !unit->IsFalling
			&& !unit->IsTethered
			&& WheeledLocomotionClass::Car_Mode_Allowed();
	}

	unsigned short body_angle = Lerp_Angle(prev_state.Body, curr_state.Body, alpha);

	/*
	 * Smooth turning: a moving vehicle follows a spline through its tick positions and heads along its
	 * tangent. The drawn point stays continuously clamped inside a cell the vehicle occupies. A car-mode
	 * wheeled vehicle already moves along a smooth curve in the simulation, so it is only interpolated.
	 */
	if (!is_wheeled_car && Options.SmoothTurning && object->RTTI == RTTI_UNIT && Backend_Get_Visual_Mode() != VISUAL_MODE_CLASSIC_1999
		&& !Spawner_Frame_Checksum() && (prev.X != curr.X || prev.Y != curr.Y)) {
		Coord const & older = older_state.At;
		TurnSmooth::Vec const linear{double(coord.X), double(coord.Y)};
		TurnSmooth::PathSample const sample = TurnSmooth::Sample_Path(
			TurnSmooth::Vec{double(older.X), double(older.Y)}, has_older,
			TurnSmooth::Vec{double(prev.X), double(prev.Y)}, TurnSmooth::Vec{double(curr.X), double(curr.Y)}, alpha);
		Cell const prev_cell = prev.As_Cell();
		Cell const curr_cell = curr.As_Cell();
		Cell const older_cell = older.As_Cell();
		TurnSmooth::Vec const clamped = TurnSmooth::Smooth_Cell_Clamp(
			linear, sample.Point,
			prev_cell.X, prev_cell.Y, curr_cell.X, curr_cell.Y,
			has_older, older_cell.X, older_cell.Y);
		coord.X = static_cast<int>(std::lround(clamped.X));
		coord.Y = static_cast<int>(std::lround(clamped.Y));
		double const step = std::hypot(double(curr.X - prev.X), double(curr.Y - prev.Y));
		body_angle = TurnSmooth::Tangent_Heading(body_angle, sample.Tangent, step);
	}

	if (body != nullptr) {
		*body = body_angle;
	}
	if (turret != nullptr) {
		*turret = Lerp_Angle(prev_state.Turret, curr_state.Turret, alpha);
	}
	return(true);
}


bool RenderInterp::Soldier_Pose(InfantryClass const & soldier, InfantryFrames::Moment & moment, float & share)
{
	InterpEntry const * const entry = Find_Entry(&soldier);
	if (entry == nullptr) {
		return(false);
	}

	// The tick at or before the one shown: the same moment Lerp places the body at, and never a stage it has not reached.
	double const behind = Behind();
	long long const back = static_cast<long long>(std::ceil(behind));
	long long const lo = static_cast<long long>(_CaptureCount) - back;
	long long const first = static_cast<long long>(entry->SnapCapture);
	share = (lo >= first) ? static_cast<float>(static_cast<double>(back) - behind) : 0.0f;
	moment = entry->At(std::max(lo, first)).Soldier;
	if (share > 0.0f) {
		InfantryFrames::Moment const & next = entry->At(lo + 1).Soldier;
		if (next.Doing == moment.Doing) {
			moment.Turn = InfantryFrames::Wrap_Turn(moment.Turn + InfantryFrames::Turn_Difference(moment.Turn, next.Turn) * share);
		}
	}
	return(true);
}


bool RenderInterp::Turn_Motion(ObjectClass const * object, double & speed, double & yaw16)
{
	speed = 0.0;
	yaw16 = 0.0;
	if (object == nullptr) {
		return(false);
	}
	auto found = _Entries.find(object->ID);
	if (found == _Entries.end() || found->second.Object != object) {
		return(false);
	}

	// The same tick the frame shows (as Lerp), and up to three ticks before it.
	InterpEntry const & entry = found->second;
	long long const hi = static_cast<long long>(_CaptureCount) - static_cast<long long>(std::floor(Behind()));
	long long const lo = std::max({hi - 3, static_cast<long long>(entry.SnapCapture), static_cast<long long>(_CaptureCount) - (HISTORY - 1)});
	if (lo >= hi) {
		return(false);
	}
	double distance = 0.0;
	int turn = 0;
	for (long long c = lo; c < hi; c++) {
		InterpState const & a = entry.At(c);
		InterpState const & b = entry.At(c + 1);
		distance += std::hypot(double(b.At.X - a.At.X), double(b.At.Y - a.At.Y));
		turn += static_cast<short>(static_cast<unsigned short>(b.Body - a.Body));
	}
	double const ticks = static_cast<double>(hi - lo);
	speed = distance / ticks;
	yaw16 = static_cast<double>(turn) / ticks;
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
	_Clock = FrameSmooth::PresentClock();
	_Behind = 0.0;
	_Paused = false;
	_PauseDepth = 0;
	_PauseAt = 0;
	DrawOffset = Point2D(0, 0);
	IdleAnim::Clear();	// Vehicle idle state is the same kind of per-object presentation memory.
	TurretSink::Clear();
	InfantryPhysicsFX::Clear();
	HdPictures::Clear();
	FlightAttitude::Clear();
	VehicleAttitude::Clear();
	Vehicle3D::Clear();
	Building3D::Clear();
}
