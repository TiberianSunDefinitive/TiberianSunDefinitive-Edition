/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "leapfx.h"

#include "_map.h"
#include "cell.h"
#include "cliffleap.h"
#include "combatfx.h"
#include "globals.h"
#include "idleanim.h"
#include "ilocos.h"
#include "inline.h"
#include "leapfxmath.h"
#include "partsys.h"
#include "renderinterp.h"
#include "shaderfx.h"
#include "unit.h"
#include "unittype.h"
#include "walkfeet.h"

#include <cmath>
#include <unordered_map>


namespace {

	struct Leap
	{
		UnitClass const * Object = nullptr;		// Compared only.
		bool Spring = false;
		int Start = 0;			// Game frame of tick 0.
		CliffLeap::Flight Flight = {};
		CliffLeap::Point From = {};
		CliffLeap::Point To = {};
		int Land = -1;			// Game frame of the landing, -1 while in flight.
		float Power = 0.0f;
		float Pace = 1.0f;		// Of the bump (LeapFXMath::Crash_Pace).
	};

	// A leap that never reported its landing (the vehicle died in the air) is dropped after this many frames.
	constexpr int STALE_FRAMES = 120;

	std::unordered_map<int, Leap> _Leaps;


	bool Is_Over(Leap const & leap)
	{
		int const from = (leap.Land >= 0) ? leap.Land : leap.Start;
		int const span = (leap.Land >= 0) ? (int)(std::max(LeapFXMath::CRASH_TICKS, LeapFXMath::SPRING_TICKS) / leap.Pace) + 4 : STALE_FRAMES;
		return(Frame < from || Frame - from > span);
	}


	Leap const * Find(UnitClass const & unit)
	{
		if (_Leaps.empty()) {
			return(nullptr);
		}
		auto const it = _Leaps.find(unit.ID);
		if (it == _Leaps.end() || it->second.Object != &unit || Is_Over(it->second)) {
			return(nullptr);
		}
		return(&it->second);
	}


	// Game ticks since a frame, at the moment the picture shows.
	float Since(int frame)
	{
		return((float)((double)(Frame - frame) - RenderInterp::Behind()));
	}


	/*
	 * Ticks into the leap at the place the unit is drawn at (RenderInterp::Lerp). A picture shows it on its way to where the latest tick has
	 * put it, and the frame counter has gone on after that tick, so this is a tick behind Since.
	 */
	float Drawn_Tick(Leap const & leap)
	{
		return(Since(leap.Start) - 1.0f);
	}


	// t ticks after the landing.
	LeapFXMath::Body Landed_Body(UnitClass const & unit, Leap const & leap, float t)
	{
		return(leap.Spring ? LeapFXMath::Spring_Land(t, leap.Power)
			: LeapFXMath::Crash(LeapFXMath::Crash_Time(t, leap.Pace), leap.Power, (unit.ID & 1) ? 1.0f : -1.0f));
	}


	LeapFXMath::Body Body_Of(UnitClass const & unit, Leap const & leap)
	{
		if (leap.Land >= 0 && Since(leap.Land) >= 0.0f) {
			return(Landed_Body(unit, leap, Since(leap.Land)));
		}
		float const t = Since(leap.Start);
		if (leap.Spring) {
			return(LeapFXMath::Spring_Flight(t, leap.Flight.Lead));
		}
		return(t < (float)leap.Flight.Lead ? LeapFXMath::Run_Up(t, leap.Flight.Lead) : LeapFXMath::Body());
	}


	void Add(IdleAnim::DrawPose & pose, LeapFXMath::Body const & body)
	{
		if (body.Pitch == 0.0f && body.Roll == 0.0f && body.Lift == 0.0f) {
			return;
		}
		pose.Active = true;
		pose.Rotates = true;
		pose.Pitch += body.Pitch;
		pose.Roll += body.Roll;
		pose.Lift += (int)std::lround(body.Lift);
	}


	bool Over_Water(Coord const & at)
	{
		return(Map[at.As_Cell()].Land_Type() == LAND_WATER);
	}
}


void LeapFX::Progress(UnitClass const & unit, bool spring, int tick, CliffLeap::Flight const & flight, Coord const & from, Coord const & to)
{
	if (_Leaps.size() > 64) {
		std::erase_if(_Leaps, [](auto const & entry) {return(Is_Over(entry.second));});
	}
	Leap & leap = _Leaps[unit.ID];
	leap.Object = &unit;
	leap.Spring = spring;
	leap.Start = Frame - tick;
	leap.Flight = flight;
	leap.From = {from.X, from.Y, from.Z};
	leap.To = {to.X, to.Y, to.Z};
	leap.Land = -1;

	if (!spring && tick <= flight.Lead) {
		UnitClass * const vehicle = const_cast<UnitClass *>(&unit);
		Dir256 const facing = unit.PrimaryFacing.Current().As_Dir256();
		Spawn_Vehicle_Dust(vehicle, unit.PositionCoord, facing, 1.25);
		if ((tick & 1) != 0 && unit.Class->Locomotor != CLSID_HoverLocomotion) {
			Spawn_Vehicle_Exhaust(vehicle, unit.PositionCoord, facing, true);
		}
	}
}


void LeapFX::Takeoff(UnitClass const & unit, bool spring, Coord const & at)
{
	if (Over_Water(at)) {
		return;
	}
	float const heading = (float)unit.PrimaryFacing.Current().As_Radian();
	if (spring) {
		Spawn_Leap_Dust(at, heading, 0.0f, 6, 3, 0.6f);
		ShaderFX::Leap_Front(at, 0.06f, 0.22f);
	} else {
		Spawn_Leap_Dust(at, heading, -0.8f, 4, 3, 0.7f);
	}
}


void LeapFX::Landed(UnitClass const & unit, bool spring, Coord const & at, int fall_leptons)
{
	Leap & leap = _Leaps[unit.ID];
	leap.Object = &unit;
	leap.Spring = spring;
	leap.Land = Frame;
	leap.Power = LeapFXMath::Power(fall_leptons, LEVEL_LEPTON_H);
	GpuMeshPose::WalkMotion motion;
	RenderInterp::Stride_Motion(&unit, motion);
	leap.Pace = spring ? 1.0f : LeapFXMath::Crash_Pace((float)motion.TickMs);

	Coord ground = at;
	ground.Z = Map.Get_Height_GL(at);
	float const power = leap.Power;
	float const heading = (float)unit.PrimaryFacing.Current().As_Radian();
	if (Over_Water(at)) {
		CombatFX::Impact(ground, 70, NULL, LAND_WATER, true);
		return;
	}
	if (spring) {
		Spawn_Leap_Dust(ground, heading, 0.0f, 9, 4, 0.8f * power);
		ShaderFX::Leap_Front(ground, 0.10f, 0.35f * power);
		return;
	}
	Spawn_Leap_Dust(ground, heading, 0.55f, 12, 8, power);
	ShaderFX::Leap_Front(ground, 0.18f, 0.60f * power);
	CombatFX::Crash(ground, heading, power);
}


void LeapFX::Pose(UnitClass const & unit, IdleAnim::DrawPose & pose)
{
	if (Leap const * const leap = Find(unit)) {
		Add(pose, Body_Of(unit, *leap));
	}
}


void LeapFX::Hull_Pose(UnitClass const & unit, IdleAnim::DrawPose & pose)
{
	Leap const * const leap = Find(unit);
	if (leap == nullptr) {
		return;
	}
	float const t = Drawn_Tick(*leap);
	float const down = t - (float)leap->Flight.Ticks();
	LeapFXMath::Body body;
	if (leap->Land >= 0 && down >= 0.0f) {
		body = Landed_Body(unit, *leap, down);
	} else if (!leap->Spring) {
		// Up with the first picture of the run-up, and held at the edge until the way through the air takes over.
		body = LeapFXMath::Run_Up(Since(leap->Start), leap->Flight.Lead);
	}
	body.Pitch = LeapFXMath::Hull_Pitch(body.Pitch, t, leap->Flight, leap->From, leap->To);
	Add(pose, body);
}


bool LeapFX::Tilts(UnitClass const & unit)
{
	return(Find(unit) != nullptr);
}


bool LeapFX::Falls_To(UnitClass const & unit, int & ground)
{
	Leap const * const leap = Find(unit);
	if (leap == nullptr || Drawn_Tick(*leap) < (float)leap->Flight.Lead || Drawn_Tick(*leap) >= (float)leap->Flight.Ticks()) {
		return(false);
	}
	ground = Map.Get_Height_GL(Coord(leap->To.X, leap->To.Y, leap->To.Z));
	return(true);
}


float LeapFX::Sprite_Height(UnitClass const & unit)
{
	Leap const * const leap = Find(unit);
	return(leap != nullptr ? Body_Of(unit, *leap).Height : 1.0f);
}


float LeapFX::Ground_Shade(UnitClass const & unit)
{
	Leap const * const leap = Find(unit);
	if (leap == nullptr || leap->Land >= 0) {
		return(1.0f);
	}
	return(LeapFXMath::Ground_Shade(Since(leap->Start), leap->Flight.Lead, leap->Flight.Air));
}


int LeapFX::Sprite_Walk_Frame(UnitClass const & unit, int walk_frames)
{
	Leap const * const leap = Find(unit);
	if (leap == nullptr || (leap->Land >= 0 && Since(leap->Land) >= 0.0f)) {
		return(-1);
	}
	float const flight = Since(leap->Start) - (float)leap->Flight.Lead;
	if (flight >= 0.0f && flight < LeapFXMath::PUSH_SHARE * (float)leap->Flight.Air && walk_frames > 1) {
		return(walk_frames / 4);
	}
	return(-2);
}


LeapFXMath::Legs LeapFX::Legs_Of(UnitClass const & unit)
{
	Leap const * const leap = Find(unit);
	if (leap == nullptr || !leap->Spring) {
		return(LeapFXMath::Legs());
	}
	if (leap->Land >= 0 && Since(leap->Land) >= 0.0f) {
		return(LeapFXMath::Spring_Legs_Land(Since(leap->Land), leap->Power));
	}
	return(LeapFXMath::Spring_Legs(Since(leap->Start), leap->Flight.Lead, leap->Flight.Air));
}


void LeapFX::Clear(void)
{
	_Leaps.clear();
}
