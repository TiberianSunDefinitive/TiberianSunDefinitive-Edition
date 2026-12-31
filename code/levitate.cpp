/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "levitate.h"

#include "_map.h"
#include "_rules.h"
#include "ambience.h"
#include "anim.h"
#include "carpath.h"
#include "ccrand.h"
#include "cell.h"
#include "foot.h"
#include "inline.h"
#include "ion.h"
#include "map.h"
#include "mouse.h"
#include "particle.h"
#include "partsys.h"
#include "psystype.h"
#include "rulegate.h"
#include "rules.h"
#include "savestream.h"
#include "techtype.h"
#include "terrain.h"
#include "unit.h"
#include "unittype.h"

#include "layer.hh"
#include "wildlife.h"

#include <cmath>


LevitateLocomotionClass::GlobalControlsStruct LevitateLocomotionClass::GlobalControls = {
	0.05,	/// Drag
	4.0,	/// MaxVelocityWhenHappy
	5.0,	/// MaxVelocityWhenFollowing
	6.5,	/// MaxVelocityWhenPissedOff
	0.01,	/// AccelerationProbability
	20,		/// AccelerationDuration
	0.5,	/// Acceleration
	1.5,	/// InitialBoost
	4,		/// MaxBlockCount
	0.15,	/// IntentionalDeacceleration
	0.3,	/// IntentionalDriftVelocity
	1.5,	/// ProximityDistance
};

TypeList<int> LevitateLocomotionClass::PropulsionSoundEffects;
int PropulsionSoundEffectIndex;

char const * LevitateLocomotionClass::INI_NAME = "LEVITATION";


/// <summary>
/// Creates a levitation locomotor.
/// The locomotor comes into being idle and motionless. It is of no use until it has been
/// linked to the object that it is to carry about.
/// </summary>
LevitateLocomotionClass::LevitateLocomotionClass(void) :
	BASECLASS(),
	State(STATE_IDLE),
	Speed(0),
	MoveX(0),
	MoveY(0),
	AccelerationX(0),
	AccelerationY(0),
	AccelerationsRemaining(0),
	BlockTriesRemaining(4),
	MoveRate(0),
	Dampen(0)
{

}


/// <summary>
/// Attaches this locomotor to the object that it will drift about.
/// The levitation drive has nothing of its own to prime, so the base class does all of
/// the work.
/// </summary>
/// <param name="pointer">Pointer to the object this locomotor will drive.</param>
/// <returns>Returns with the result of the attach operation.</returns>
HRESULT LevitateLocomotionClass::Link_To_Object(void *pointer)
{
	return(BASECLASS::Link_To_Object(pointer));
}


/// <summary>
/// Destroys the levitation locomotor.
/// </summary>
LevitateLocomotionClass::~LevitateLocomotionClass(void)
{

}


static int Drift_Wave(int id, unsigned rate)
{
	unsigned const phase = unsigned(Frame) * rate + unsigned(id) * 23917u;
	return(CarPath::Sin_Q(int(phase & 0xffffu)));
}


/// <summary>
/// Per-frame vertical/hover update for the levitation locomotor. Computes a sine-based
/// "bob" offset from Rule->HoverBob, applies gravity and hover damping via the Dampen
/// field, clamps negative heights, and writes the result to the LinkedTo unit's height.
/// Also lowers the target hover height when the next path cell's terrain is higher.
/// </summary>
void LevitateLocomotionClass::Hover_AI(void)
{
	int height = LinkedTo->HeightAGL;
	int target_height = height;
	int const hover_height = LinkedTo->TClass->WildTraits.Height > 0 ? LinkedTo->TClass->WildTraits.Height : Rule->HoverHeight;

	if (LinkedTo->Path[0] != FACING_NONE) {
		int here_terrain = Map.Get_Height_GL(LinkedTo->PositionCoord);
		if (Map.Get_Height_GL(Adjacent_Cell(LinkedTo->PositionCoord, (FacingType)LinkedTo->Path[0])) > here_terrain) {
			target_height = height - hover_height;
		}
	}

	height = (int)((double)height + Dampen);

	int const id = LinkedTo->Fetch_ID();
	double const bob_time = ((id & 1) ? 1.0 : 1.1) * Rule->HoverBob * TICKS_PER_MINUTE;
	int const period = std::max(1, int(bob_time));
	int final_height;
	if (RuleGate::Floater_Free_Drift()) {
		int const phase = int(((unsigned(Frame) + 2u * unsigned(id)) % unsigned(period)) * 65536ull / unsigned(period));
		int const bob = 2 * CarPath::Sin_Q(phase) + Drift_Wave(id, 397u + (unsigned(id) % 17u) * 12u);
		final_height = height + int(bob / (1 << CarPath::UNIT_Q));
	} else {
		double const bob = std::sinf((double)((Frame + 2 * id) % period) * DEG_TO_RAD(360) / bob_time);
		final_height = (int)(bob + bob + (double)height);
	}
	if (final_height < 0) {
		Dampen = 0;
		final_height = 0;
	}

	bool was_down = LinkedTo->IsDown;
	LinkedTo->IsDown = false;
	LinkedTo->Set_Height_AGL(final_height);
	LinkedTo->IsDown = was_down;

	if (target_height < hover_height) {
		if (BASECLASS::Is_Powered()) {
			Dampen = ((double)hover_height + (double)hover_height - (double)target_height) / (double)hover_height * (double)Rule->Gravity + Dampen;
		}
		if (target_height < hover_height / 4) {
			Dampen = (double)(Rule->Gravity / 3) + Dampen;
		}
	}

	Dampen = Dampen - (double)Rule->Gravity;
	Dampen = Dampen * Rule->HoverDampen;
}


/// <summary>
/// Dispatches one frame of the horizontal state machine: calls the Process_* handler
/// matching the current State (STATE_IDLE -> Process_Idle, and so on).
/// </summary>
void LevitateLocomotionClass::State_AI(void)
{
	switch (State) {
		case STATE_IDLE:
			Process_Idle();
			break;
		case STATE_ACCELERATING:
			Process_Accelerating();
			break;
		case STATE_CRUISING:
			Process_Cruising();
			break;
		case STATE_DECELERATING:
			Process_Decelerating();
			break;
		case STATE_DRIFTING:
			Process_Drifting();
			break;
		case STATE_ARRIVED:
			Process_Arrived();
			break;
		case STATE_RECENTERING:
			Process_Recentering();
			break;
		case STATE_DEPARTING:
			Process_Departing();
			break;
	}
}


/// <summary>
/// STATE_IDLE handler. At rest on its own cell: steers toward a valid TarCom/NavCom if
/// one exists, otherwise fires an occasional random idle thrust (unless on a sticky or
/// sleep mission). Releases its cell occupation if it has left the idle state.
/// </summary>
void LevitateLocomotionClass::Process_Idle(void)
{
	if (Validate_TarCom()) {
		Steer_Towards(LinkedTo->TarCom->Center_Coord());
	} else if (Validate_NavCom()) {
		Steer_Towards(LinkedTo->NavCom->Center_Coord());
	} else {
		if (LinkedTo->Mission != MISSION_STICKY) {
			if (LinkedTo->Mission != MISSION_SLEEP && (AccelerationsRemaining == 0 || !RuleGate::Floater_Free_Drift())) {
				if (Random_Double(0.0, 1.0) < GlobalControls.AccelerationProbability) {
					double angle = DEG_TO_RAD(360) * (Random_Double(0.0, 1.0));
					Accelerate(angle);
				}
			}
		}
	}

	if (State != STATE_IDLE) {
		if (LinkedTo->IsOccupyingCell) {
			LinkedTo->IsOccupyingCell = false;
			LinkedTo->Clear_Occupy_Bit(LinkedTo->PositionCoord);
		}
	}
}


/// <summary>
/// STATE_ACCELERATING handler. Rides out a powered acceleration burst: decelerates if the
/// target is now within proximity, drops to STATE_CRUISING once the burst is spent.
/// </summary>
void LevitateLocomotionClass::Process_Accelerating(void)
{
	if (Validate_TarCom() && Is_In_Proximity(LinkedTo->TarCom->Center_Coord())) {
		Decelerate();
	} else if (Validate_NavCom() && Is_In_Proximity(LinkedTo->NavCom->Center_Coord())) {
		AccelerationsRemaining = 0;
		State = STATE_DECELERATING;
		MoveRate = GlobalControls.IntentionalDeacceleration;
	} else if (AccelerationsRemaining == 0) {
		// Negative ticks count down the pause between free-flight puffs.
		if (RuleGate::Floater_Free_Drift()) {
			AccelerationsRemaining = -Random_Pick(12, 43);
		}
		MoveRate = GlobalControls.Drag;
		State = STATE_CRUISING;
	}
}


/// <summary>
/// STATE_CRUISING handler. Main coasting/travel state: decelerates on reaching the target or
/// exceeding the mood-velocity cap; comes to rest (STATE_IDLE) when nearly stopped with no
/// target; re-thrusts at random while wandering below MaxVelocityWhenHappy.
/// </summary>
void LevitateLocomotionClass::Process_Cruising(void)
{
	if (Validate_TarCom()) {
		if (Speed < GlobalControls.MaxVelocityWhenPissedOff || Is_In_Proximity(LinkedTo->TarCom->Center_Coord())) {
			Decelerate();
		}
	} else if (Validate_NavCom()) {
		if (Speed < GlobalControls.MaxVelocityWhenFollowing || Is_In_Proximity(LinkedTo->NavCom->Center_Coord())) {
			Decelerate();
		}
	} else {
		if (Speed < 0.01) {
			MoveRate = GlobalControls.Drag;
			State = STATE_IDLE;
			MoveY = 0;
			MoveX = 0;
			if (!LinkedTo->IsOccupyingCell) {
				LinkedTo->IsOccupyingCell = true;
				LinkedTo->Set_Occupy_Bit(LinkedTo->PositionCoord);
			}
		} else {
			if (AccelerationsRemaining == 0) {
				if (Speed < GlobalControls.MaxVelocityWhenHappy) {
					if (Random_Double(0.0, 1.0) < GlobalControls.AccelerationProbability) {
						double angle = DEG_TO_RAD(360) * (Random_Double(0.0, 1.0));
						Accelerate(angle);
					}
				}
			}
		}
	}

}


/// <summary>
/// STATE_DECELERATING handler. Brakes toward a stop; once nearly halted, re-steers toward the
/// TarCom/NavCom, or comes to rest (STATE_IDLE) and re-occupies its cell if there is none.
/// </summary>
void LevitateLocomotionClass::Process_Decelerating(void)
{
	if (Speed < 0.01) {
		if (Validate_TarCom()) {
			Steer_Towards(LinkedTo->TarCom->Center_Coord());
		} else if (Validate_NavCom()) {
			Steer_Towards(LinkedTo->NavCom->Center_Coord());
		} else {
			MoveRate = GlobalControls.Drag;
			State = STATE_IDLE;
			MoveY = 0;
			MoveX = 0;
			if (!LinkedTo->IsOccupyingCell) {
				LinkedTo->IsOccupyingCell = true;
				LinkedTo->Set_Occupy_Bit(LinkedTo->PositionCoord);
			}
		}
	}
}


/// <summary>
/// STATE_DRIFTING handler. While drifting toward a nearby target, keeps re-steering at it;
/// returns to STATE_CRUISING if the target is lost.
/// </summary>
void LevitateLocomotionClass::Process_Drifting(void)
{
	if (Validate_TarCom()) {
		Steer_Towards(LinkedTo->TarCom->Center_Coord());
	} else if (Validate_NavCom()) {
		Steer_Towards(LinkedTo->NavCom->Center_Coord());
	} else {
		MoveRate = GlobalControls.Drag;
		State = STATE_CRUISING;
	}
}


/// <summary>
/// STATE_ARRIVED handler. Reached the target (within half a cell, motion zeroed): re-steers if
/// the target has moved, otherwise comes to rest (STATE_IDLE) and re-occupies its cell.
/// </summary>
void LevitateLocomotionClass::Process_Arrived(void)
{
	if (Validate_TarCom()) {
		Steer_Towards(LinkedTo->TarCom->Center_Coord());
	} else if (Validate_NavCom()) {
		if (Has_Arrived(LinkedTo->NavCom->Center_Coord())) {
			if (!LinkedTo->NavCom->Is_Techno()) {
				LinkedTo->NavCom = NULL;
			}
		} else {
			Steer_Towards(LinkedTo->NavCom->Center_Coord());
		}
	} else {
		MoveRate = GlobalControls.Drag;
		State = STATE_IDLE;
		MoveY = 0;
		MoveX = 0;
		if (!LinkedTo->IsOccupyingCell) {
			LinkedTo->IsOccupyingCell = true;
			LinkedTo->Set_Occupy_Bit(LinkedTo->PositionCoord);
		}
	}
}


/// <summary>
/// Levitator state step that re-pins the unit onto its cell center and seeds an
/// intentional drift toward its TarCom/NavCom. If the unit is essentially on its cell
/// center, it requests a path toward the target and starts an intentional drift
/// (STATE_DEPARTING); otherwise it drifts back toward the cell center (STATE_RECENTERING).
/// </summary>
void LevitateLocomotionClass::Process_Recentering(void)
{
	Coord home = Coord_Snap(LinkedTo->PositionCoord);

	Point2D pt(home.X, home.Y);
	Point2D p(LinkedTo->Center_Coord());
	if (pt.Distance_To(p) < 5) {
		Coord center;
		if (Validate_TarCom()) {
			center = LinkedTo->TarCom->Center_Coord();
		} else if (Validate_NavCom()) {
			center = LinkedTo->NavCom->Center_Coord();
		} else {
			MoveRate = GlobalControls.Drag;
			State = STATE_CRUISING;
			return;
		}

		LinkedTo->Basic_Path(center.As_Cell(), 0, 0);
		Set_Coord(home);

		DirType dir;
		if (LinkedTo->Path[0] == FACING_NONE) {
			dir = Direction(LinkedTo->PositionCoord, center);
		} else {
			dir = DirType(LinkedTo->Path[0]);
		}

		AccelerationsRemaining = 0;
		MoveRate = 0;
		AccelerationY = 0;
		AccelerationX = 0;

		if (RuleGate::Floater_Free_Drift()) {
			int const heading = dir.As_Int() + Drift_Wave(LinkedTo->Fetch_ID(), 311u) / 12;
			CarPath::Vec2 const departure = CarPath::Unit_Of(heading);
			MoveX = GlobalControls.IntentionalDriftVelocity * departure.X / (1 << CarPath::UNIT_Q);
			MoveY = GlobalControls.IntentionalDriftVelocity * departure.Y / (1 << CarPath::UNIT_Q);
		} else {
			double const angle = dir.As_Radian();
			MoveX = GlobalControls.IntentionalDriftVelocity * std::cosf(angle);
			MoveY = -(GlobalControls.IntentionalDriftVelocity * std::sinf(angle));
		}
		Speed = GlobalControls.IntentionalDriftVelocity;
		State = STATE_DEPARTING;
		return;
	}

	Drift_Towards(home);
	State = STATE_RECENTERING;
}


/// <summary>
/// STATE_DEPARTING handler. No-op: the unit has been re-centered and seeded with a fresh drift;
/// Move_AI carries it out of the cell and flips it to STATE_CRUISING on the first good move.
/// </summary>
void LevitateLocomotionClass::Process_Departing(void)
{
	//nothing
}


/// <summary>
/// Tests whether the unit's TarCom is a live, active, deployed Techno worth steering at,
/// clearing a stale/invalid target on the way.
/// </summary>
bool LevitateLocomotionClass::Validate_TarCom(void)
{
	if (LinkedTo->TarCom != NULL) {
		if (!LinkedTo->TarCom->Is_Techno()) return(false);
		TechnoClass * techno = dynamic_cast<TechnoClass *>(LinkedTo->TarCom);
		if (techno != NULL && techno->IsActive && techno->IsDown) {
			return(true);
		}
		LinkedTo->Assign_Target(NULL);
	}
	return(false);
}


/// <summary>
/// Tests whether the unit's NavCom is a valid move destination (a non-Techno cell target, or a
/// live active Techno), clearing a stale NavCom on the way.
/// </summary>
bool LevitateLocomotionClass::Validate_NavCom(void)
{
	if (LinkedTo->NavCom != NULL) {
		if (!LinkedTo->NavCom->Is_Techno()) return(true);
		TechnoClass * techno = dynamic_cast<TechnoClass *>(LinkedTo->NavCom);
		if (techno != NULL && techno->IsActive && techno->IsDown) {
			return(true);
		}
		LinkedTo->NavCom = NULL;
	}
	return(false);
}


/// <summary>
/// Applies a powered thrust at the given angle: spawns a gas-puff particle (and occasional engine
/// sound), sets the acceleration vector plus an initial velocity boost, recomputes Speed, and
/// enters STATE_ACCELERATING.
/// </summary>
/// <param name="angle">Thrust direction, in radians.</param>
void LevitateLocomotionClass::Accelerate(double & angle)
{
	if (PropulsionSoundEffects.Count() > 0 && (PropulsionSoundEffectIndex++ & 3) == 0) {
		VocType const voc = (VocType)PropulsionSoundEffects.Pick(NonCriticalRandomNumber);
		if (LinkedTo != NULL) {
			Sound_Effect(voc, LinkedTo->Center_Coord(), Ambience::Is_Lifeform(LinkedTo) ? WORLD_LIFEFORM : WORLD_OTHER);
		} else {
			Sound_Effect(voc);
		}
	}

	double scale = 1.0;
	double sine;
	double cosine;
	if (RuleGate::Floater_Free_Drift()) {
		int const duration = std::max(0, GlobalControls.AccelerationDuration);
		int const variation = duration / 4;
		AccelerationsRemaining = duration + Random_Pick(-variation, variation);
		scale = Random_Pick(208, 304) / 256.0;
		int const phase = int(angle * (65536.0 / DEG_TO_RAD(360.0)));
		sine = double(CarPath::Sin_Q(phase)) / (1 << CarPath::UNIT_Q);
		cosine = double(CarPath::Sin_Q(phase + 16384)) / (1 << CarPath::UNIT_Q);
	} else {
		AccelerationsRemaining = GlobalControls.AccelerationDuration;
		sine = std::sinf(angle);
		cosine = std::cosf(angle);
	}

	AccelerationX = GlobalControls.Acceleration * scale * cosine;
	AccelerationY = -GlobalControls.Acceleration * scale * sine;

	MoveX += GlobalControls.InitialBoost * scale * cosine;
	MoveY -= GlobalControls.InitialBoost * scale * sine;
	Update_Speed();

	// The floater's gas belongs to it; the animals of a habitat leave none behind.
	if (LinkedTo != NULL && !LinkedTo->TClass->HabitatTerms.IsLocked) {
		int const psys_idx = ParticleSystemTypeClass::From_Name("GasPuffSys");
		if (psys_idx >= 0 && psys_idx < ParticleSystemTypes.Count()) {
			ParticleSystemClass * psys = new ParticleSystemClass(ParticleSystemTypes[psys_idx], LinkedTo->PositionCoord);
			ParticleClass * part = psys->Spawn_Held_Particle(LinkedTo->PositionCoord, LinkedTo->PositionCoord);
			if (part != NULL) {
				part->GasDrift.Z = -12;
				part->GasDrift.X = (int)(cosine * -16.0);
				part->GasDrift.Y = (int)(sine * 16.0);
			}
		}
	}
	MoveRate = GlobalControls.Drag;
	State = STATE_ACCELERATING;
}


/// <summary>
/// Thrusts toward the given coord by computing the direction to it and calling Accelerate().
/// </summary>
/// <param name="coord">World coordinate to accelerate toward.</param>
void LevitateLocomotionClass::Accelerate_Towards(Coord const & coord)
{
	DirType dir;
	dir.Direction(LinkedTo->PositionCoord, coord);
	double angle = dir.As_Radian();
	//double angle = Direction(LinkedTo->PositionCoord, coord).As_Radian(); // this gives wrong stack
	Accelerate(angle);
}


/// <summary>
/// Starts an intentional low-speed drift toward the given coord, clamping each velocity axis so
/// it never overshoots the remaining distance.
/// </summary>
/// <param name="coord">World coordinate to drift toward.</param>
void LevitateLocomotionClass::Drift_Towards(Coord const & coord)
{
	Coord position = LinkedTo->PositionCoord;
	Drift(DirType().Direction(position, coord));
	int dx = coord.X - position.X;
	int dy = coord.Y - position.Y;
	if (abs(MoveX) > abs(dx)) {
		MoveX = dx;
	}
	if (abs(MoveY) > abs(dy)) {
		MoveY = dy;
	}
}


/// <summary>
/// Seeds an intentional drift in the given direction at IntentionalDriftVelocity (clearing any
/// queued acceleration) and enters STATE_DRIFTING.
/// </summary>
/// <param name="dir">Direction to drift in.</param>
void LevitateLocomotionClass::Drift(DirType const & dir)
{
	AccelerationsRemaining = 0;
	MoveRate = 0;
	AccelerationY = 0;
	AccelerationX = 0;

	if (RuleGate::Floater_Free_Drift()) {
		CarPath::Vec2 const drift = CarPath::Unit_Of(dir.As_Int());
		MoveX = GlobalControls.IntentionalDriftVelocity * drift.X / (1 << CarPath::UNIT_Q);
		MoveY = GlobalControls.IntentionalDriftVelocity * drift.Y / (1 << CarPath::UNIT_Q);
	} else {
		double const angle = dir.As_Radian();
		MoveX = GlobalControls.IntentionalDriftVelocity * std::cosf(angle);
		MoveY = -GlobalControls.IntentionalDriftVelocity * std::sinf(angle);
	}
	Speed = GlobalControls.IntentionalDriftVelocity;

	State = STATE_DRIFTING;
}


/// <summary>
/// Begins braking toward a stop (IntentionalDeacceleration) and enters STATE_DECELERATING.
/// </summary>
void LevitateLocomotionClass::Decelerate(void)
{
	AccelerationsRemaining = 0;
	State = STATE_DECELERATING;
	MoveRate = GlobalControls.IntentionalDeacceleration;
}


/// <summary>
/// Tests whether the coord is within ProximityDistance cells of the unit's center.
/// </summary>
/// <param name="coord">World coordinate to test against.</param>
/// <returns>True if within proximity range.</returns>
bool LevitateLocomotionClass::Is_In_Proximity(Coord const & coord)
{
	Point2D pt(coord.X, coord.Y);
	Point2D p(LinkedTo->Center_Coord());
	return(pt.Distance_To(p) < GlobalControls.ProximityDistance * CELL_LEPTON);
}


/// <summary>
/// Tests whether the unit has effectively arrived at coord -- close enough to its cell center
/// to stop. Crossing this is what flips Steer_Towards to STATE_ARRIVED and zeroes all velocity.
/// </summary>
/// <param name="coord">World coordinate to test against.</param>
/// <returns>True once the unit has effectively arrived.</returns>
bool LevitateLocomotionClass::Has_Arrived(Coord const & coord)
{
	Point2D pt(coord.X, coord.Y);
	Point2D p(LinkedTo->Center_Coord());
	return(pt.Distance_To(p) < CELL_LEPTON / 2);
}


/// <summary>
/// Steers toward the target coord: once it has arrived it snaps to STATE_ARRIVED and zeroes all
/// motion; within drift range it drifts toward the coord; otherwise it accelerates toward it.
/// </summary>
/// <param name="coord">World coordinate to steer toward.</param>
void LevitateLocomotionClass::Steer_Towards(Coord const & coord)
{
	if (Has_Arrived(coord)) {
		State = STATE_ARRIVED;
		AccelerationsRemaining = 0;
		AccelerationY = 0;
		AccelerationX = 0;
		Speed = 0;
		MoveY = 0;
		MoveX = 0;
	} else {
		if (Is_In_Proximity(coord)) {
			Drift_Towards(coord);
		} else {
			Accelerate_Towards(coord);
		}
	}
}


/// <summary>
/// Per-frame horizontal movement driver of the levitation locomotor (called from Process
/// right after State_AI). Applies drag to Speed/MoveX/MoveY, consumes one queued
/// acceleration, recomputes Speed, and computes the new coord. Commits it to the LinkedTo
/// unit if the destination cell is passable (falls back to an axis-split move if blocked).
/// Handles bridge-entry/exit flagging, blocked-target recovery via BlockTriesRemaining
/// (dropping a dead TarCom/NavCom and re-centering with a new drift direction), and the
/// STATE_DEPARTING -> STATE_CRUISING transition on a successful move.
/// </summary>
void LevitateLocomotionClass::Move_AI(void)
{
	bool const is_free_drift = RuleGate::Floater_Free_Drift();
	double drag = Speed - MoveRate;
	if (drag <= 0.0) {
		MoveY = 0;
		MoveX = 0;
	} else if (Speed > 0.0) {
		double scale = drag / Speed;
		MoveX *= scale;
		MoveY *= scale;
	}

	if (AccelerationsRemaining > 0) {
		MoveX += AccelerationX;
		MoveY += AccelerationY;
		AccelerationsRemaining--;
	} else if (AccelerationsRemaining < 0 && !is_free_drift) {
		// A pause from a game saved while it was taken under every ruleset.
		AccelerationsRemaining = 0;
	} else if (AccelerationsRemaining < 0 && Speed < GlobalControls.MaxVelocityWhenHappy) {
		AccelerationsRemaining++;
	}

	if (is_free_drift && (State == STATE_ACCELERATING || State == STATE_CRUISING) && LinkedTo->TarCom == NULL) {
		int const turn = Drift_Wave(LinkedTo->Fetch_ID(), 173u) / (LinkedTo->NavCom == NULL ? 96 : 320);
		double const sine = double(CarPath::Sin_Q(turn)) / (1 << CarPath::UNIT_Q);
		double const cosine = double(CarPath::Sin_Q(turn + 16384)) / (1 << CarPath::UNIT_Q);
		double const x = MoveX;
		MoveX = x * cosine - MoveY * sine;
		MoveY = x * sine + MoveY * cosine;
	}

	Update_Speed();

	Coord coord = LinkedTo->PositionCoord;
	int move_x = (int)MoveX;
	int move_y = (int)MoveY;
	if (is_free_drift && (State == STATE_RECENTERING || State == STATE_DEPARTING || State == STATE_DRIFTING)) {
		// Distribute sub-lepton motion over ticks without another saved accumulator.
		auto const step = [](double velocity) {
			unsigned const rate = static_cast<unsigned>(std::abs(velocity) * 256.0 + 0.5);
			int const distance = int(rate >> 8) + (((unsigned(Frame) * rate) & 255u) < (rate & 255u));
			return(velocity < 0.0 ? -distance : distance);
		};
		move_x = step(MoveX);
		move_y = step(MoveY);
	}
	coord.X += move_x;
	coord.Y += move_y;

	if (Is_Not_On_Cell(coord)) {
		bool move = false;
		if (Can_Move_Here(coord)) {
			move = true;
		} else {
			Coord newcoord = coord;
			if (move_x > 0) {
				// The original adds this lepton to the refused position, where it is lost.
				if (is_free_drift) {
					newcoord.X++;
				}
			} else if (move_x < 0) {
				newcoord.X--;
			}
			if (move_y > 0) {
				newcoord.Y++;
			} else if (move_y < 0) {
				newcoord.Y--;
			}
			if (Can_Move_Here(newcoord)) {
				move = true;
				coord = newcoord;
			}
		}

		if (move) {
			bool was_down = LinkedTo->IsDown;
			if (was_down) {
				LinkedTo->Mark(MARK_UP);
			}

			Set_Coord(coord);
			BlockTriesRemaining = GlobalControls.MaxBlockCount;

			Update_Bridge_State(coord);

			if (was_down) {
				LinkedTo->Mark(MARK_DOWN);
			}

			if (State == STATE_DEPARTING) {
				MoveRate = GlobalControls.Drag;
				State = STATE_CRUISING;
			}
			return;
		}

		if (BlockTriesRemaining-- <= 0) {
			BlockTriesRemaining = GlobalControls.MaxBlockCount;
			// An animal gives up what it cannot get to, and looks for something else to do.
			if (Needs_New_Target() || LinkedTo->TClass->HabitatTerms.IsLocked) {
				LinkedTo->NavCom = NULL;
			}
		}

		Drift_Towards(Coord_Snap(LinkedTo->PositionCoord));
		State = STATE_RECENTERING;
		return;
	}

	Set_Coord(coord);
}


/// <summary>
/// Recomputes Speed as the magnitude of the (MoveX, MoveY) velocity.
/// </summary>
/// <returns>The recomputed speed.</returns>
double LevitateLocomotionClass::Update_Speed(void)
{
	Speed = std::sqrt(MoveX * MoveX + MoveY * MoveY);
	return(Speed);
}


/// <summary>
/// Tests whether the coord lies in a different cell than the unit currently occupies.
/// </summary>
/// <param name="coord">World coordinate to test.</param>
/// <returns>True if the coord is on a different cell.</returns>
bool LevitateLocomotionClass::Is_Not_On_Cell(Coord const & coord)
{
	return(coord.As_Cell() != LinkedTo->PositionCoord.As_Cell());
}


/// <summary>
/// Moves the unit to the given coordinate without toggling its display/occupation state
/// (preserves the IsDown flag across the move).
/// </summary>
/// <param name="coord">New world coordinate.</param>
void LevitateLocomotionClass::Set_Coord(Coord const & coord)
{
	bool was_down = LinkedTo->IsDown;
	LinkedTo->IsDown = false;
	LinkedTo->PositionCoord = coord;
	LinkedTo->IsDown = was_down;
}


/// <summary>
/// Tests whether the unit may move into the cell containing the coord: resolves the facing from
/// its current cell and consults Can_Enter_Cell, treating destroyable occupants as passable only
/// when every one of them is a foot unit.
/// </summary>
/// <param name="coord">Destination world coordinate.</param>
/// <returns>True if the move is allowed.</returns>
bool LevitateLocomotionClass::Can_Move_Here(Coord const & coord)
{
	CellClass * here_cellptr = &Map[(Coord const &)LinkedTo->PositionCoord];
	CellClass * there_cellptr = &Map[coord];
	FacingType facing = FACING_NW;
	// A cell that is not one of the eight neighbors cannot be entered.
	while (facing != FACING_NONE) {
		if (&here_cellptr->Adjacent_Cell(facing) == there_cellptr) break;
		if (facing == FACING_N) return(false);
		facing = Facing_Sub(facing, FACING_45);
	}

	switch (LinkedTo->Can_Enter_Cell(&Map[coord], facing, LinkedTo->Get_Cell_Height())) {
		case MOVE_OK:
		case MOVE_MOVING_BLOCK:
			return(true);

		case MOVE_DESTROYABLE:
			{
				bool all_foot = true;
				ObjectClass * occupier;
				CellClass * cellptr = &Map[coord];
				if (abs(coord.Z - LinkedTo->PositionCoord.Z) < 2 * CELL_LEPTON) {
					occupier = cellptr->Cell_Occupier(false);
				} else if (cellptr->IsBridgeDeck) {
					occupier = cellptr->Cell_Occupier(true);
				} else {
					occupier = NULL;
				}
				while (all_foot && occupier != NULL) {
					if (occupier->IsActive && occupier->IsDown && !Is_Ground_Cover(occupier)) {
						all_foot = occupier->Is_Foot();
					}
					occupier = occupier->Next;
				}
				return(all_foot);
			}

		default:
			return(false);
	}
	return(false);
}


/// <summary>
/// Updates the unit's IsOnBridge flag for the coord's cell: sets it when entering an under-bridge
/// cell at bridge height, clears it when leaving the bridge.
/// </summary>
/// <param name="coord">World coordinate whose cell is examined.</param>
void LevitateLocomotionClass::Update_Bridge_State(Coord const & coord)
{
	CellClass * cellptr = &Map[coord];
	if (!LinkedTo->IsOnBridge && cellptr->IsUnderBridge && LinkedTo->HeightAGL >= BRIDGE_LEPTON_HEIGHT) {
		LinkedTo->IsOnBridge = true;
	}
	if (LinkedTo->IsOnBridge == true && !cellptr->IsUnderBridge) {
		LinkedTo->IsOnBridge = false;
	}
}


/// <summary>
/// Has the unit run out of anything to head for?
/// This routine is used by the movement handler once the unit has spent its retries against
/// an obstruction. With neither a target nor a destination left worth keeping, the move is
/// abandoned rather than ground out against the blockage.
/// </summary>
/// <returns>bool; Does the unit need a fresh objective?</returns>
/// <remarks>This is not a pure query -- a stale target or destination is cleared
/// in passing.</remarks>
bool LevitateLocomotionClass::Needs_New_Target(void)
{
	if (Validate_TarCom()) {
		return(false);
	}
	if (Validate_NavCom()) {
		return(false);
	}
	return(true);
}


/// <summary>
/// One frame of an animal of the storm: the wind carries it over whatever stands below, off the far edge of the map.
/// Once the storm is over it sinks where it is and is gone.
/// </summary>
void LevitateLocomotionClass::Wind_AI(void)
{
	bool const is_dying = LinkedTo->RTTI == RTTI_UNIT && static_cast<UnitClass *>(LinkedTo)->DeathCounter >= 0;
	bool const is_drying = Wildlife::Is_Drying(*LinkedTo);
	Coord coord = LinkedTo->PositionCoord;
	if (!is_dying && !is_drying) {
		int const facing = IonStormClass::Sim_Wind_Direction();
		WildRules::Step const step = WildRules::Drift_Step(facing, IonStormClass::Sim_Wind_Speed());
		coord.X += step.X;
		coord.Y += step.Y;
		if (!Map.In_Radar(coord.As_Cell())) {
			LinkedTo->Mark(MARK_UP);
			LinkedTo->Delete_Me();
			return;
		}
		LinkedTo->PrimaryFacing.Set_Desired(DirType(Dir256(facing * 32)));
	}
	int const ground = Map.Get_Height_GL(coord);
	int const wanted = ground + (is_drying ? 0 : LinkedTo->TClass->WildTraits.Height);
	coord.Z = std::max(ground, WildRules::Follow_Height(coord.Z, wanted, is_drying ? 5 : 10));
	bool const is_new_cell = Is_Not_On_Cell(coord);
	if (is_new_cell) {
		LinkedTo->Mark(MARK_UP);
	}
	Set_Coord(coord);
	if (is_new_cell) {
		LinkedTo->Mark(MARK_DOWN);
	}
	if (is_drying && !is_dying && coord.Z <= ground && LinkedTo->RTTI == RTTI_UNIT) {
		static_cast<UnitClass *>(LinkedTo)->DeathCounter = 0;
	}
}


/// <summary>
/// ILocomotion per-frame tick. Runs the horizontal state machine (State_AI), integrates horizontal
/// movement (Move_AI), spawns a water wake every tenth frame while moving over water, then updates
/// the vertical hover (Hover_AI).
/// </summary>
/// <returns>True while the unit is still moving.</returns>
boolean LevitateLocomotionClass::Process(void)
{
	if (LinkedTo->TClass->HabitatTerms.IsLocked) {
		if (LinkedTo->TClass->WildTraits.Behavior == WildRules::BEHAVIOR_DRIFT) {
			Wind_AI();
			return(true);
		}
		if (LinkedTo->RTTI == RTTI_UNIT && static_cast<UnitClass *>(LinkedTo)->DeathCounter >= 0) {
			return(false);
		}
		if (Speed > 0.5 && LinkedTo->TarCom == NULL) {
			Coord ahead = LinkedTo->PositionCoord;
			ahead.X += (int)(MoveX * 64.0);
			ahead.Y += (int)(MoveY * 64.0);
			LinkedTo->PrimaryFacing.Set_Desired(Direction(LinkedTo->PositionCoord, ahead));
		} else if (LinkedTo->TarCom != NULL) {
			LinkedTo->PrimaryFacing.Set_Desired(Direction(LinkedTo->PositionCoord, LinkedTo->TarCom->Center_Coord()));
		}
	}

	State_AI();

	Move_AI();
	if (Is_Moving_Now() && (Frame % 10) == 0) {
		if (!LinkedTo->IsOnBridge && !LinkedTo->TClass->HabitatTerms.IsLocked && LinkedTo->Get_Cell_Ptr()->Land_Type() == LAND_WATER && Rule->Wake != NULL) {
			new AnimClass(Rule->Wake, LinkedTo->PositionCoord);
		}

	}
	Hover_AI();

	return(Is_Moving());
}


/// <summary>
/// Reports whether the locomotor is in any state other than STATE_IDLE.
/// </summary>
/// <returns>True while moving.</returns>
boolean LevitateLocomotionClass::Is_Moving(void)
{
	return(State != STATE_IDLE);
}


/// <summary>
/// Reports whether the locomotor is in any state other than STATE_IDLE (identical to Is_Moving).
/// </summary>
/// <returns>True while moving.</returns>
boolean LevitateLocomotionClass::Is_Moving_Now(void)
{
	return(State != STATE_IDLE);
}


/// <summary>
/// ILocomotion destination query; the levitator reports none.
/// </summary>
/// <returns>COORD_NONE.</returns>
Coord LevitateLocomotionClass::Destination(void)
{
	return(COORD_NONE);
}


/// <summary>
/// Returns the unit's current position as its immediate heading target.
/// </summary>
/// <returns>The current position.</returns>
Coord LevitateLocomotionClass::Head_To_Coord(void)
{
	return(LinkedTo->PositionCoord);
}


/// <summary>
/// Cancels the unit's destination and zeroes its commanded speed.
/// </summary>
void LevitateLocomotionClass::Stop(void)
{
	LinkedTo->Assign_Destination(NULL);
	LinkedTo->Set_Speed(0);
}


/// <summary>
/// Fetches the class identifier of this locomotor.
/// The persistence system uses this identifier to create a locomotor of the right kind
/// when the object it drives is loaded back in.
/// </summary>
/// <param name="retval">Pointer to the identifier to fill in.</param>
/// <returns>Returns with S_OK, or E_POINTER if no destination was supplied.</returns>
HRESULT LevitateLocomotionClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_LevitateLocomotion;
	return(S_OK);
}


/// <summary>
/// Lists the members this levitation locomotor carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void LevitateLocomotionClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(State);
	stream.Serialize(Speed);
	stream.Serialize(MoveX);
	stream.Serialize(MoveY);
	stream.Serialize(AccelerationX);
	stream.Serialize(AccelerationY);
	stream.Serialize(AccelerationsRemaining);
	stream.Serialize(BlockTriesRemaining);
	stream.Serialize(MoveRate);
	stream.Serialize(Dampen);
	// GlobalControls -- shared by the whole class and read from the rules rather than held per
	// unit.
	// PropulsionSoundEffects
	// INI_NAME
}


/// <summary>
/// Reports the render layer; levitating units draw in the ground layer.
/// </summary>
/// <returns>LAYER_GROUND.</returns>
LayerType LevitateLocomotionClass::In_Which_Layer(void)
{
	return(LinkedTo != NULL && LinkedTo->TClass->WildTraits.Behavior == WildRules::BEHAVIOR_DRIFT ? LAYER_TOP : LAYER_GROUND);
}


/// <summary>
/// Loads the [LEVITATION] global tuning values (drag, velocity caps, acceleration, block count,
/// drift, proximity, and propulsion sounds) from the rules INI into GlobalControls.
/// </summary>
/// <param name="ini">Rules INI database to read from.</param>
void LevitateLocomotionClass::Read_INI(CCINIClass const & ini)
{
	GlobalControls.Drag = ini.Get_Float(INI_NAME, "Drag", GlobalControls.Drag);
	GlobalControls.MaxVelocityWhenHappy = ini.Get_Float(INI_NAME, "MaxVelocityWhenHappy", GlobalControls.MaxVelocityWhenHappy);
	GlobalControls.MaxVelocityWhenFollowing = ini.Get_Float(INI_NAME, "MaxVelocityWhenFollowing", GlobalControls.MaxVelocityWhenFollowing);
	GlobalControls.MaxVelocityWhenPissedOff = ini.Get_Float(INI_NAME, "MaxVelocityWhenPissedOff", GlobalControls.MaxVelocityWhenPissedOff);
	GlobalControls.AccelerationProbability = ini.Get_Float(INI_NAME, "AccelerationProbability", GlobalControls.AccelerationProbability);
	GlobalControls.AccelerationDuration = ini.Get_Int(INI_NAME, "AccelerationDuration", GlobalControls.AccelerationDuration);
	GlobalControls.Acceleration = ini.Get_Float(INI_NAME, "Acceleration", GlobalControls.Acceleration);
	GlobalControls.InitialBoost = ini.Get_Float(INI_NAME, "InitialBoost", GlobalControls.InitialBoost);
	GlobalControls.MaxBlockCount = ini.Get_Int(INI_NAME, "MaxBlockCount", GlobalControls.MaxBlockCount);
	PropulsionSoundEffects = ini.Get_VocType_List(ini, INI_NAME, "PropulsionSoundEffect", PropulsionSoundEffects);
	GlobalControls.IntentionalDeacceleration = ini.Get_Float(INI_NAME, "IntentionalDeacceleration", GlobalControls.IntentionalDeacceleration);
	GlobalControls.IntentionalDriftVelocity = ini.Get_Float(INI_NAME, "IntentionalDriftVelocity", GlobalControls.IntentionalDriftVelocity);
	GlobalControls.ProximityDistance = ini.Get_Float(INI_NAME, "ProximityDistance", GlobalControls.ProximityDistance);
}


/// <summary>
/// Sets or clears the unit's cell occupation bit for its current position, per the mark request.
/// </summary>
/// <param name="mark">MARK_UP to clear the occupation bit, otherwise set it.</param>
void LevitateLocomotionClass::Mark_All_Occupation_Bits(int mark)
{
	if (mark == MARK_UP) {
		LinkedTo->Clear_Occupy_Bit(LinkedTo->PositionCoord);
	} else {
		LinkedTo->Set_Occupy_Bit(LinkedTo->PositionCoord);
	}
}
