/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "leap.h"

#include "_map.h"
#include "_rules.h"
#include "anim.h"
#include "animtype.h"
#include "cell.h"
#include "classlist.h"
#include "cliffleap.h"
#include "crc.h"
#include "foot.h"
#include "dbgprint.h"
#include "globals.h"
#include "hover.h"
#include "ilocos.h"
#include "inline.h"
#include "leapfx.h"
#include "matrix3d.h"
#include "rulegate.h"
#include "rules.h"
#include "savestream.h"
#include "unit.h"
#include "unittype.h"

#include "layer.hh"

#include <algorithm>
#include <cmath>
#include <cstdlib>


LeapLocomotionClass::LeapLocomotionClass(void) :
	BASECLASS(),
	From(COORD_NONE),
	To(COORD_NONE),
	Tick(0),
	Ticks(0),
	Apex(0),
	Piggybacker(NULL)
{
}


LeapLocomotionClass::~LeapLocomotionClass(void)
{
}


bool LeapLocomotionClass::Is_Hover_Piggyback(void)
{
	if (Piggybacker == NULL) {
		return(false);
	}
	CLSID clsid = CLSID_NULL;
	IPersistPtr ptr(Piggybacker);
	return(ptr != NULL && SUCCEEDED(ptr->GetClassID(&clsid)) && clsid == CLSID_HoverLocomotion);
}


int LeapLocomotionClass::Target_Hover_AGL(void)
{
	return((Is_Hover_Piggyback() && Piggybacker->Is_Powered()) ? Rule->HoverHeight : 0);
}


/// <summary>
/// Aims the leap from where the object stands to the landing coordinate and turns it to face the landing.
/// </summary>
void LeapLocomotionClass::Launch(Coord const & to)
{
	From = LinkedTo->PositionCoord;
	int const from_agl = Is_Hover_Piggyback() ? std::max(0, LinkedTo->HeightAGL) : 0;
	int const to_agl = Target_Hover_AGL();
	From.Z = Map.Get_Height_GL(From) + from_agl;
	To = to;
	To.Z = Map.Get_Height_GL(To) + to_agl;

	CliffLeap::Flight const flight = CliffLeap::Plan(Is_Spring() ? CliffLeap::STYLE_SPRING : CliffLeap::STYLE_DROP,
		To.X - From.X, To.Y - From.Y, To.Z - From.Z, LEVEL_LEPTON_H);
	Ticks = flight.Ticks();
	Apex = flight.Apex;
	Tick = 0;

	LinkedTo->PrimaryFacing.Set_Desired(Direction(From, To));
}


bool LeapLocomotionClass::Is_Spring(void) const
{
	return(LinkedTo->RTTI == RTTI_UNIT && static_cast<UnitTypeClass const *>(LinkedTo->TClass)->IsCliffLeapUp);
}


/// <summary>
/// The timeline of the leap in progress. A leap loaded from a save made before leaps had a run-up or crouch has
/// another length, and flies on as the plain arc it was.
/// </summary>
CliffLeap::Flight LeapLocomotionClass::Flight_Plan(void) const
{
	int const ground_delta = To.Z - From.Z;
	CliffLeap::Style const style = CliffLeap::Is_Side_Step(ground_delta, LEVEL_LEPTON_H) ? CliffLeap::STYLE_HOP
		: (Is_Spring() ? CliffLeap::STYLE_SPRING : CliffLeap::STYLE_DROP);
	CliffLeap::Flight const flight = CliffLeap::Plan(style, To.X - From.X, To.Y - From.Y, To.Z - From.Z, LEVEL_LEPTON_H);
	if (flight.Ticks() != Ticks || flight.Apex != Apex) {
		return(CliffLeap::Flight{0, Ticks, Apex, 0, 0});
	}
	return(flight);
}


Coord LeapLocomotionClass::Coord_At(CliffLeap::Flight const & flight, int tick) const
{
	CliffLeap::Point const at = CliffLeap::Position(flight, {From.X, From.Y, From.Z}, {To.X, To.Y, To.Z}, tick);
	return(Coord(at.X, at.Y, at.Z));
}


/// <summary>
/// Is the leap still under way? It counts as moving until it has landed.
/// </summary>
boolean STDMETHODCALLTYPE LeapLocomotionClass::Is_Moving(void)
{
	return(Ticks > 0 && Tick < Ticks);
}


Coord STDMETHODCALLTYPE LeapLocomotionClass::Destination(void)
{
	return(To);
}


Coord STDMETHODCALLTYPE LeapLocomotionClass::Head_To_Coord(void)
{
	return(To);
}


/// <summary>
/// A new order cannot turn a leap in mid air: the vehicle's own locomotor takes it and follows it after landing.
/// </summary>
void STDMETHODCALLTYPE LeapLocomotionClass::Move_To(Coord to)
{
	if (Piggybacker != NULL) {
		Piggybacker->Move_To(to);
	}
}


void STDMETHODCALLTYPE LeapLocomotionClass::Stop_Moving(void)
{
	if (Piggybacker != NULL) {
		Piggybacker->Stop_Moving();
	}
}


/// <summary>
/// Restores power to the leap and to the vehicle's own locomotor it carries.
/// </summary>
/// <returns>bool; Is the leap powered after the change?</returns>
boolean STDMETHODCALLTYPE LeapLocomotionClass::Power_On(void)
{
	if (Piggybacker != NULL) {
		Piggybacker->Power_On();
	}
	return(BASECLASS::Power_On());
}


/// <summary>
/// Removes power from the leap and from the vehicle's own locomotor it carries, so a vehicle caught by an EMP in
/// mid air lands with its own locomotor still unpowered. The leap itself flies on: a vehicle in the air comes down
/// whatever its engine does.
/// </summary>
/// <returns>bool; Is the leap powered after the change?</returns>
boolean STDMETHODCALLTYPE LeapLocomotionClass::Power_Off(void)
{
	if (Piggybacker != NULL) {
		Piggybacker->Power_Off();
	}
	return(BASECLASS::Power_Off());
}


/// <summary>
/// Moves the object one tick along the arc: whole leptons along the ground and in height, the same on every machine.
/// </summary>
boolean STDMETHODCALLTYPE LeapLocomotionClass::Process(void)
{
	if (LinkedTo == NULL || Ticks <= 0 || Tick >= Ticks) {
		return(false);
	}
	LocomotorHold hold(this);

	/*
	**	Turn to face the landing before leaving the ground.
	*/
	if (Tick == 0 && LinkedTo->PrimaryFacing.Is_Rotating()) {
		return(true);
	}

	Tick++;

	CliffLeap::Flight const flight = Flight_Plan();
	Coord const coord = Coord_At(flight, Tick);

	if (coord.As_Cell() != LinkedTo->PositionCoord.As_Cell()) {
		LinkedTo->Mark(MARK_UP);
		LinkedTo->PositionCoord = coord;
		LinkedTo->Mark(MARK_DOWN);
	} else {
		bool down = LinkedTo->IsDown;
		LinkedTo->IsDown = false;
		LinkedTo->PositionCoord = coord;
		LinkedTo->IsDown = down;
	}
	if (!Is_Still_Owned() || LinkedTo == NULL || !LinkedTo->IsActive) {
		return(false);
	}

	int const ground_delta = To.Z - From.Z;
	bool const is_side_step = CliffLeap::Is_Side_Step(ground_delta, LEVEL_LEPTON_H);
	if (!is_side_step && LinkedTo->RTTI == RTTI_UNIT) {
		UnitClass const & unit = *static_cast<UnitClass const *>(LinkedTo);
		LeapFX::Progress(unit, Is_Spring(), Tick, flight, From, To);
		if (Tick == flight.Lead + 1) {
			LeapFX::Takeoff(unit, Is_Spring(), Coord_At(flight, flight.Lead));
		}
		if (Tick >= Ticks) {
			LeapFX::Landed(unit, Is_Spring(), coord, std::max(From.Z, To.Z) + Apex / 4 - To.Z);
		}
	}

	if (Tick >= Ticks) {
		if (!is_side_step) {
			Hurt_On_Landing();
			// A trigger sprung by the damage may have removed the vehicle or replaced its locomotor.
			if (!Is_Still_Owned() || LinkedTo == NULL || !LinkedTo->IsActive) {
				return(false);
			}
		}

		/*
		**	Something took the landing cell during the flight: side-step to the first free cell beside it on the same
		**	level (directions 0..7 in order) with a short hop. A side step that finds its cell taken too lands there and
		**	pushes the others off (Land), so a leap side-steps at most once.
		*/
		Cell const cell = To.As_Cell();
		if (Is_Landing_Blocked(cell) && !is_side_step) {
			Cell const beside = Free_Landing_Beside(cell);
			if (beside != CELL_NONE) {
				DebugString("[CLIFFLEAP] frame=%d %s #%d landing %d,%d taken, steps to %d,%d\n", (int)Frame, LinkedTo->TClass->Name(),
					LinkedTo->Fetch_ID(), (int)cell.X, (int)cell.Y, (int)beside.X, (int)beside.Y);
				From = To;
				To = Map[beside].Cell_Coord();
				To.Z = Map.Get_Height_GL(To) + Target_Hover_AGL();
				LinkedTo->Path[0] = FACING_NONE;
				CliffLeap::Flight const hop = CliffLeap::Plan(CliffLeap::STYLE_HOP, To.X - From.X, To.Y - From.Y, To.Z - From.Z, LEVEL_LEPTON_H);
				Ticks = hop.Ticks();
				Apex = hop.Apex;
				Tick = 0;
				return(true);
			}
		}
		Land();
	}
	return(true);
}


/// <summary>
/// Takes CliffLeapDamage= percent of the vehicle's full strength when a leap (not a side step) comes down, under the
/// Definitive rules. The landing never destroys it: the last point of strength is kept. The damage goes through
/// Take_Damage (forced, no attacker, as the crush damage in drive.cpp does), so a landing that drops the vehicle into
/// yellow or red health has the usual damage-state effects and trigger events.
/// </summary>
void LeapLocomotionClass::Hurt_On_Landing(void)
{
	// A soldier who jumped off a cliff (cliffjump.h) does not survive it.
	if (LinkedTo->RTTI == RTTI_INFANTRY) {
		DebugString("[CLIFFJUMP] frame=%d %s #%d hits the ground\n", (int)Frame, LinkedTo->TClass->Name(), LinkedTo->Fetch_ID());
		int damage = LinkedTo->Strength;
		LinkedTo->Take_Damage(damage, 0, Rule->C4Warhead, NULL, true);
		return;
	}
	if (!RuleGate::Cliff_Leap_Rules() || LinkedTo->RTTI != RTTI_UNIT) {
		return;
	}
	UnitTypeClass const * type = static_cast<UnitTypeClass const *>(LinkedTo->TClass);
	int damage = CliffLeap::Landing_Damage(type->MaxStrength, type->CliffLeapDamage, LinkedTo->Strength);
	if (damage > 0) {
		LinkedTo->Take_Damage(damage, 0, Rule->C4Warhead, NULL, true, true);
		DebugString("[CLIFFLEAP] frame=%d %s #%d landing costs %d, strength %d of %d\n", (int)Frame, type->Name(), LinkedTo->Fetch_ID(),
			damage, LinkedTo->Strength, type->MaxStrength);
	}
}


/// <summary>
/// Is the landing cell taken by another object or a building? The leaper itself stands in it from the moment its
/// arc crosses into the cell, so it does not count.
/// </summary>
bool LeapLocomotionClass::Is_Landing_Blocked(Cell const & cell) const
{
	CellClass const & cptr = Map[cell];
	return(cptr.Cell_Building() != NULL || cptr.Cell_Techno(Point2D(0, 0), false, LinkedTo) != NULL);
}


/// <summary>
/// The first cell beside the landing, in direction order 0..7, that the vehicle could stand on: inside the map, the
/// same height and movement zone as the landing, open to the vehicle's speed type and empty. Whole cells, no random.
/// </summary>
/// <returns>Cell; The free cell, or CELL_NONE when every neighbour is blocked.</returns>
Cell LeapLocomotionClass::Free_Landing_Beside(Cell const & cell) const
{
	TechnoTypeClass const * type = LinkedTo->TClass;
	int const zone = Map.Get_Cell_Zone(cell, type->MZone, false);
	int const height = Map[cell].Height;

	int const dir = CliffLeap::First_Free_Direction([&](int facing) {
		Cell const next = Adjacent_Cell(cell, (FacingType)facing);
		if (!Map.In_Radar(next)) {
			return(false);
		}
		CellClass const & cptr = Map[next];
		return(cptr.Is_Clear_To_Move(type->Speed, false, false, zone, type->MZone, height, false) && !Is_Landing_Blocked(next));
	});
	return(dir < 0 ? CELL_NONE : Adjacent_Cell(cell, (FacingType)dir));
}


/// <summary>
/// Sets the object down on the landing cell, raises a dust ring and lets the vehicle's own locomotor find its way
/// on at once. Its damage is taken when the arc ends (Hurt_On_Landing).
/// </summary>
void LeapLocomotionClass::Land(void)
{
	LinkedTo->PathDelay = 0;

	Coord const where = LinkedTo->PositionCoord;
	CellClass & cptr = Map[where.As_Cell()];
	bool effect_ok = false;
	if (cptr.Land_Type() == LAND_WATER) {
		if (Rule->Wake != NULL) {
			new AnimClass(Rule->Wake, where);
			effect_ok = true;
		}
	} else {
		AnimType const dust = AnimTypeClass::From_Name("CLDRNGSM");
		if (dust != ANIM_NONE) {
			new AnimClass(AnimTypes[dust], where);
			effect_ok = true;
		}
	}
	DebugString("[CLIFFLEAP] frame=%d %s #%d lands %d,%d %s=%d\n", (int)Frame, LinkedTo->TClass->Name(), LinkedTo->Fetch_ID(),
		(int)where.As_Cell().X, (int)where.As_Cell().Y, cptr.Land_Type() == LAND_WATER ? "wake" : "dust", (int)effect_ok);

	/*
	**	Landed on a cell that is still taken (every cell beside it was too): the others there are pushed off so two
	**	objects do not share it. A building cannot move and is left as it is.
	*/
	ObjectClass * others[16];
	int count = 0;
	for (ObjectClass * object = cptr.Cell_Occupier(); object != NULL && count < ARRAY_SIZE(others); object = object->Next) {
		if (object != LinkedTo && object->Is_Foot()) {
			others[count++] = object;
		}
	}
	if (count > 0) {
		DebugString("[CLIFFLEAP] frame=%d %s #%d landing %d,%d still taken, %d pushed off\n", (int)Frame, LinkedTo->TClass->Name(),
			LinkedTo->Fetch_ID(), (int)where.As_Cell().X, (int)where.As_Cell().Y, count);
	}
	for (int i = 0; i < count; i++) {
		if (others[i]->IsActive && !others[i]->IsInLimbo) {
			others[i]->Scatter(COORD_NONE, true, true);
		}
	}

	/*
	**	Clear pending move targets on direct landing so the restored locomotor does not
	**	re-enter a path or cliff-leap cycle back across the ridge it just cleared.
	*/
	Cell const landed = where.As_Cell();
	bool const at_dest = (Piggybacker != NULL && Piggybacker->Destination() != COORD_NONE && Piggybacker->Destination().As_Cell() == landed);
	bool const at_nav = (LinkedTo->NavCom != NULL && LinkedTo->NavCom->Destination_Coord() != COORD_NONE && LinkedTo->NavCom->Destination_Coord().As_Cell() == landed);
	if (at_dest || at_nav) {
		if (Piggybacker != NULL) {
			Piggybacker->Force_Immediate_Destination(COORD_NONE);
			Piggybacker->Stop_Moving();
		}
		LinkedTo->Path[0] = FACING_NONE;
		if (LinkedTo->RouteQueue.Count() == 0 && LinkedTo->NavCom != NULL) {
			LinkedTo->Assign_Destination(NULL);
		}
	} else if (RuleGate::Cliff_Leap_Rules() && !Is_Spring() && LinkedTo->NavCom != NULL) {
		/*
		**	A vehicle that crashes down keeps only a part of its speed and picks up the rest at its own acceleration.
		*/
		if (Is_Hover_Piggyback()) {
			if (Piggybacker->Is_Powered()) {
				static_cast<HoverLocomotionClass *>(Piggybacker.GetInterfacePtr())->Set_Throttle(CliffLeap::CRASH_THROTTLE);
			}
		} else {
			LinkedTo->Set_Speed(CliffLeap::CRASH_THROTTLE);
		}
	}
}


LayerType STDMETHODCALLTYPE LeapLocomotionClass::In_Which_Layer(void)
{
	return(LAYER_GROUND);
}


/// <summary>
/// Pitches the body along the arc: nose up while rising, nose down while falling. TechnoClass::Turret_Coord uses it
/// for where a shot fired in mid air starts. A hull is drawn with the tilt of LeapFX::Hull_Pose, which runs between
/// ticks and on into the landing, and this one is only for a leap that has not reported there yet (a loaded game).
/// </summary>
Matrix3D STDMETHODCALLTYPE LeapLocomotionClass::Draw_Matrix(int * key)
{
	Matrix3D base(BASECLASS::Draw_Matrix(key));
	if (Ticks <= 0 || Tick <= 0 || Tick >= Ticks) {
		return(base);
	}
	if (key != NULL) {
		*key = -1;
		if (LinkedTo->RTTI == RTTI_UNIT && LeapFX::Tilts(*static_cast<UnitClass const *>(LinkedTo))) {
			return(base);
		}
	}

	CliffLeap::Flight const flight = Flight_Plan();
	Coord const before = Coord_At(flight, Tick - 1);
	Coord const after = Coord_At(flight, Tick + 1);
	int const dx = std::abs(after.X - before.X);
	int const dy = std::abs(after.Y - before.Y);
	int const run_int = std::max(std::max(dx, dy) + std::min(dx, dy) / 2, 1);
	float angle;
	if (key == NULL) {
		// Integer slope quantization keeps Turret_Coord free of libm atan2 variance.
		int const deg = std::clamp((after.Z - before.Z) * 45 / run_int, -34, 34);
		angle = static_cast<float>(deg) * (3.14159265f / 180.0f);
	} else {
		angle = std::clamp(std::atan2(static_cast<float>(after.Z - before.Z), static_cast<float>(run_int)), -0.6f, 0.6f);
	}

	Matrix3D pitch(true);
	pitch.Rotate_Y(-angle);
	return(base * pitch);
}


int STDMETHODCALLTYPE LeapLocomotionClass::Apparent_Speed(void)
{
	return(LinkedTo != NULL ? (int)LinkedTo->TClass->MaxSpeed : 0);
}


HRESULT STDMETHODCALLTYPE LeapLocomotionClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_LeapLocomotion;
	return(S_OK);
}


/// <summary>
/// Lists the members of a leap in progress. The carried locomotor travels framed by OLE and is recreated as the
/// class it was saved as, as the drop pod's is.
/// </summary>
void LeapLocomotionClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(From);
	stream.Serialize(To);
	stream.Serialize(Tick);
	stream.Serialize(Ticks);
	stream.Serialize(Apex);

	bool haspiggy = (Piggybacker != NULL);
	stream.Serialize(haspiggy);

	if (haspiggy) {
		if (stream.Is_Saving()) {
			IPersistStreamPtr persist(Piggybacker);
			OleSaveToStream(persist, stream.Get_Stream());
		} else {
			if (FAILED(Load_Object(stream.Get_Stream(), IID_ILocomotion, (LPVOID *)&Piggybacker))) {
				stream.Fail();
			}
		}
	}
}


void LeapLocomotionClass::Compute_CRC(CRCEngine & crc) const
{
	crc(From.X);
	crc(From.Y);
	crc(From.Z);
	crc(To.X);
	crc(To.Y);
	crc(To.Z);
	crc(Tick);
	crc(Ticks);
	crc(Apex);
}


HRESULT STDMETHODCALLTYPE LeapLocomotionClass::Begin_Piggyback(ILocomotion * pointer)
{
	if (pointer == NULL) {
		return(E_POINTER);
	}
	if (Piggybacker == NULL) {
		Piggybacker = pointer;
		return(S_OK);
	}
	return(E_FAIL);
}


HRESULT STDMETHODCALLTYPE LeapLocomotionClass::End_Piggyback(ILocomotion ** pointer)
{
	if (pointer == NULL) {
		return(E_POINTER);
	}
	if (Piggybacker != NULL) {
		*pointer = Piggybacker;
		Piggybacker.Detach();
		return(S_OK);
	}
	return(S_FALSE);
}


/// <summary>
/// The vehicle's own locomotor takes over once the leap has landed.
/// </summary>
boolean STDMETHODCALLTYPE LeapLocomotionClass::Is_Ok_To_End(void)
{
	return(!Is_Moving() && Piggybacker != NULL);
}


HRESULT STDMETHODCALLTYPE LeapLocomotionClass::Piggyback_CLSID(GUID * classid)
{
	if (classid == NULL) {
		return(E_POINTER);
	}
	IPersistPtr ptr = Piggybacker != NULL ? IPersistPtr(Piggybacker) : IPersistPtr(this);
	if (ptr == NULL) {
		return(E_FAIL);
	}
	return(ptr->GetClassID(classid));
}


HRESULT STDMETHODCALLTYPE LeapLocomotionClass::QueryInterface(REFIID riid, LPVOID * ppvObject)
{
	HRESULT result = BASECLASS::QueryInterface(riid, ppvObject);

	if (result == E_NOINTERFACE) {
		if (riid == IID_IPiggyback) {
			*ppvObject = (IPiggyback *)this;
		}
		if (*ppvObject == NULL) {
			result = E_NOINTERFACE;
		} else {
			AddRef();
			result = S_OK;
		}
	}
	return(result);
}
