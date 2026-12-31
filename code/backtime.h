/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "backout.h"
#include "carpath.h"
#include "facing.hh"
#include "vehicledynamics.h"
#include "wheelturn.h"

#include <algorithm>
#include <cmath>

/*
 * How many ticks a vehicle needs to its goal when it backs all the way, and how many when it comes round first (backout.h). It drives the way
 * here in advance as DriveLocomotionClass::While_Moving and WheeledLocomotionClass::Apply_Car_Speed do it: the turn, the speeds in whole
 * units, getting under way, and slowing down before the goal. Bends count as straight and slopes as level, for they cost both ways the same.
 *
 * Made of the state of the match alone and by the same steps as the movement itself, so every machine in a network game gets the same number.
 */
namespace BackOut
{

inline constexpr int STRAIGHT_UNITS = 163;			// Speed units a cell takes (wheelturn.h), straight across
inline constexpr int SLANT_UNITS = 227;				// and from corner to corner.
inline constexpr int MOST_TICKS = 2000;

// A car's U-turn is so many leptons longer than the way back itself, its hairpin counted at the speed it is taken at.
inline constexpr int U_TURN_STRAIGHT = 350;
inline constexpr int U_TURN_SLANT = 160;

// It backs only into the cell right behind it, and only where that takes at most 55 percent of the time. Without the first limit one made
// faster by a crate would back two or three cells in the open, for it turns no faster than before.
inline constexpr int SOONER_WAY = 1;
inline constexpr int SOONER_BACK = 11;
inline constexpr int SOONER_ROUND = 20;

struct Pace
{
	int Full = 0;					// Speed units a tick, all out and forwards.
	double Reverse = 1.0;			// The share of that in reverse.
	double Target = 1.0;			// The share the ground allows.
	double Now = 0.0;				// The share it has now.
	int TurnRate = 0;				// ROT
	bool Accelerates = true;
	double Acceleration = 0.0;
	double Deceleration = 0.0;
	int Slowdown = 0;				// Leptons before the goal where it begins to slow down.
	bool Dynamics = false;			// It gathers speed by its weight (vehicledynamics.h).
	VehicleDynamics::ChassisKind Chassis = VehicleDynamics::ChassisKind::Tracked;
	int Weight = VehicleDynamics::Q8;
	int Grip = VehicleDynamics::Q8;
	bool Car = false;				// It drives curves (wheel.h).
};


// As FacingClass::Set_Desired times it.
constexpr int Turn_Ticks(int rate, int arc)
{
	return(rate > 0 ? (arc < 0 ? -arc : arc) / (rate * 256) : 0);
}


inline int Three_Point_Ticks(Pace const & pace, int heading16, int desired16)
{
	CarPath::ThreePointTurn const turn = CarPath::Plan_Fitted_Three_Point_Turn(CarPath::Vec2{CarPath::HALF_CELL, CarPath::HALF_CELL}, heading16, desired16);
	int ticks = 0;
	for (int leg = 0; leg < turn.Count; leg++) {
		for (int way = 0; way < turn.Leg[leg].Length && ticks < MOST_TICKS; ticks++) {
			way += WheeledTurn::Car_Three_Point_Turn_Step(std::max(1, pace.Full), way, turn.Leg[leg].Length);
		}
	}
	return(ticks);
}


inline int Way_Units(FacingType const * path, int steps)
{
	int units = 0;
	for (int i = 0; i < steps; i++) {
		units += (path[i] & 1) != 0 ? SLANT_UNITS : STRAIGHT_UNITS;
	}
	return(units);
}


// Its speed in the next tick, so many leptons before its goal.
inline double Next_Speed(Pace const & pace, double speed, int leptons)
{
	int const stop = !pace.Car ? pace.Slowdown : pace.Dynamics ? VehicleDynamics::Wheeled_Stop_Distance(WheeledTurn::CAR_STOP_DISTANCE, pace.Grip, pace.Weight) : WheeledTurn::CAR_STOP_DISTANCE;
	double const cap = (pace.Car && leptons < stop) ? static_cast<double>(CarPath::Isqrt(static_cast<std::int64_t>(leptons) * 65536 / stop)) / 256.0 : 1.0;
	double const target = std::min(pace.Target, cap);
	if (!pace.Accelerates) {
		return(target);
	}
	if (pace.Dynamics) {
		VehicleDynamics::DriveStepInput in{};
		in.Chassis = pace.Chassis;
		in.CurSpeedQ8 = static_cast<int>(std::lround(speed * VehicleDynamics::Q8));
		in.FlatTargetQ8 = static_cast<int>(std::lround(pace.Target * VehicleDynamics::Q8));
		in.UphillRuleQ8 = in.DownhillRuleQ8 = VehicleDynamics::Q8;
		in.EffectiveWeightQ8 = pace.Weight;
		in.SurfaceMuQ8 = pace.Grip;
		in.TrackCapQ8 = static_cast<int>(cap * VehicleDynamics::Q8);
		in.SlowdownDistance = pace.Car ? WheeledTurn::CAR_STOP_DISTANCE : pace.Slowdown;
		in.StopDistLep = leptons < in.SlowdownDistance ? leptons : -1;
		return(static_cast<double>(VehicleDynamics::Step_Drive_Speed_Q8(in)) / VehicleDynamics::Q8);
	}
	if (!pace.Car && leptons < pace.Slowdown) {
		return(std::max(static_cast<double>(0.3f), speed - pace.Full * pace.Deceleration));
	}
	return(speed < target ? std::min(target, speed + pace.Acceleration) : target);
}


inline int Way_Ticks(Pace const & pace, int units, bool back, double speed)
{
	int ticks = 0;
	for (; units > 0 && ticks < MOST_TICKS; ticks++) {
		speed = std::clamp(Next_Speed(pace, speed, units * WheeledTurn::CAR_STEP_NUM / WheeledTurn::CAR_STEP_DEN), 0.0, 1.0);
		int step = static_cast<int>(pace.Full * speed);
		if (back) {
			step = static_cast<int>(step * pace.Reverse);
		}
		units -= std::max(1, step);
	}
	return(ticks);
}


/*
 * Is its way so short that it gets to the end of it clearly sooner in reverse than by coming round? A car with the room for it comes round on a U-turn, any
 * other in its own cell. One that is still driving has to stop before it can back, and loses that time.
 */
inline bool Is_Sooner_Back(Pace const & pace, int heading16, FacingType const * path, int steps, bool u_turn, int * back_ticks = nullptr, int * round_ticks = nullptr)
{
	if (steps <= 0) {
		return(false);
	}
	int const units = Way_Units(path, steps);
	int const line_up = Off(heading16, Opposite(path[0]));
	int back = Turn_Ticks(pace.TurnRate, line_up) + Way_Ticks(pace, units, true, 0.0)
		+ static_cast<int>(pace.Now * (STOPS_WITHIN * WheeledTurn::CAR_STEP_DEN / WheeledTurn::CAR_STEP_NUM) / std::max(1, pace.Full));
	int round;
	if (u_turn) {
		int const more = (path[0] & 1) != 0 ? U_TURN_SLANT : U_TURN_STRAIGHT;
		round = Way_Ticks(pace, units + more * WheeledTurn::CAR_STEP_DEN / WheeledTurn::CAR_STEP_NUM, false, pace.Now);
	} else if (pace.Car) {
		round = Three_Point_Ticks(pace, heading16, path[0] * 0x2000) + Way_Ticks(pace, units, false, 0.0);
	} else {
		round = Turn_Ticks(pace.TurnRate, Off(heading16, path[0])) + Way_Ticks(pace, units, false, pace.Now);
	}
	if (back_ticks != nullptr) {
		*back_ticks = back;
	}
	if (round_ticks != nullptr) {
		*round_ticks = round;
	}
	return(steps <= SOONER_WAY && back * SOONER_ROUND <= round * SOONER_BACK);
}

}
