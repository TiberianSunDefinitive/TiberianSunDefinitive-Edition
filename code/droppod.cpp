/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "badlandsfloodruntime.h"
#include "animcreate.h"

#include "droppod.h"

#include "_map.h"
#include "_rand.h"
#include "_rules.h"
#include "anim.h"
#include "cell.h"
#include "classlist.h"
#include "combat.h"
#include "coord.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "map.h"
#include "rules.h"
#include "savestream.h"
#include "shaderfx.h"
#include "sun.h"
#include "vehdroppod.h"
#include "voc.h"
#include "weapon.h"

#include <cmath>

#include "layer.hh"


/// <summary>
/// Constructs a drop pod locomotor.
/// The pod has no landing site until Move_To assigns one.
/// </summary>
DropPodLocomotionClass::DropPodLocomotionClass(void) :
	BASECLASS(),
	Direction(DPOD_DIR_NE),
	DestinationCoord(COORD_NONE),
	Piggybacker(NULL)
{
}


/// <summary>
/// Destroys the drop pod locomotor.
/// </summary>
DropPodLocomotionClass::~DropPodLocomotionClass(void)
{
}


/// <summary>
/// Is the drop pod in motion?
/// A pod exists only for the duration of its fall, so it always reports movement.
/// </summary>
boolean STDMETHODCALLTYPE DropPodLocomotionClass::Is_Moving(void)
{
	return(true);
}


/// <summary>
/// Fetches the coordinate the pod is falling toward.
/// </summary>
/// <returns>Returns with the landing coordinate, or COORD_NONE if no destination has
/// been assigned yet.</returns>
Coord STDMETHODCALLTYPE DropPodLocomotionClass::Destination(void)
{
	return(DestinationCoord);
}


/// <summary>
/// Handles the drop pod's descent for one game logic frame.
/// The pod slides in along its fixed approach angle, trailing smoke and shelling the
/// landing zone as it comes. On touchdown the carried locomotor is handed back and the
/// passenger is unlimboed, or destroyed along with its surroundings if there is nowhere
/// for it to stand.
/// </summary>
boolean STDMETHODCALLTYPE DropPodLocomotionClass::Process(void)
{
	Coord coord = LinkedTo->PositionCoord;
	Coord smoke_coord = coord;
	FootClass * linked = LinkedTo;
	bool const is_vehicle = (linked != NULL && linked->RTTI == RTTI_UNIT);
	int const height = linked->HeightAGL;

	int const speed = VehDropPod::Descent_Speed(height, Rule->DropPodSpeed, is_vehicle);
	double const horspeed = std::cos(Rule->DropPodAngle) * speed;
	double const vertspeed = std::sin(Rule->DropPodAngle) * speed;
	int const hor_step = is_vehicle ? static_cast<int>(std::lround(horspeed)) : static_cast<int>(horspeed);
	int const vert_step = is_vehicle ? static_cast<int>(std::lround(vertspeed)) : static_cast<int>(vertspeed);

	switch (Direction) {
		case DPOD_DIR_NE:
		default:
			coord.X -= hor_step;
			break;
		case DPOD_DIR_NW:
			coord.X += hor_step;
			break;
		case DPOD_DIR_SE:
			coord.Y -= hor_step;
			break;
		case DPOD_DIR_SW:
			coord.Y += hor_step;
			break;
	}

	coord.Z -= vert_step;
	if (is_vehicle && DestinationCoord != COORD_NONE && coord.Z <= DestinationCoord.Z) {
		coord = DestinationCoord;
	}

	if (height <= 0) {
		// A wash that closed during descent must not turn a failed Unlimbo into a lethal impact.
		if (BadlandsFlood::Blocks_Move(CELL_NONE, linked->PositionCell, linked->TClass->Speed, false, linked->IsOnBridge, false)) {
			Cell const alt = Map.Nearby_Location(linked->PositionCell, linked->TClass->Speed, -1, linked->TClass->MZone, false, Point2D(1, 1), false, false, false, false);
			if (alt == CELL_NONE || BadlandsFlood::Blocks_Move(CELL_NONE, alt, linked->TClass->Speed, false, false, false)) {
				return true;
			}
			Coord diverted = alt.As_Coord();
			diverted.Z = Map.Get_Height_GL(diverted);
			linked->PositionCoord = diverted;
			DestinationCoord = diverted;
		}
		linked->HeightAGL = 0;
		coord = linked->PositionCoord;
		linked->Limbo();

		AddRef();
		if (Is_Piggybacking()) {
			End_Piggyback(&LinkedTo->Locomotion);
		} else {
			// A type whose rules name the pod as its own locomotor has none to be given back.
			ILocomotionPtr locomotion = Create_Locomotor(CLSID_TeleportLocomotion);
			locomotion->Link_To_Object(linked);
			linked->Locomotion = locomotion;
		}

		// Fire kinetic touchdown slam while the vehicle is still in limbo so it cannot hurt itself
		// and enemy infantry on the landing cell are cleared before Unlimbo.
		if (is_vehicle && Rule->VehicleDropPodWeapon != NULL && Rule->VehicleDropPodWeapon->WarheadPtr != NULL) {
			if (Map[coord.As_Cell()].Cell_Building() == NULL) {
				WeaponTypeClass const * slam = Rule->VehicleDropPodWeapon;
				if (slam->Sound.Count() > 0) {
					Sound_Effect((VocType)slam->Sound.Pick(NonCriticalRandomNumber), coord, WORLD_WEAPON, slam->Name());
				}
				Explosion_Damage(coord, slam->Attack, linked, slam->WarheadPtr);
			}
		}

		if (!linked->Unlimbo(coord, DIR_N)) {
			Explosion_Damage(coord, 100, LinkedTo, Rule->C4Warhead);
			if (AnimTypeClass const * anim = Combat_Anim(100, Rule->C4Warhead, LAND_CLEAR, coord)) {
				new AnimClass(anim, coord, 0, 1, ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ZGRAD), Get_Explosion_Z(coord));
			}
			linked->Delete_Me();
		} else {
			if (is_vehicle && Rule->VehicleDropPod != NULL) {
				new AnimClass(Rule->VehicleDropPod, coord);
			} else if (Rule->DropPod.Count() > 0) {
				new AnimClass(Rule->DropPod[Direction % Rule->DropPod.Count()], coord);
			}
			ShaderFX::Drop_Pod_Land(coord, is_vehicle);
			linked->Mark(MARK_DOWN);
			linked->HeightAGL = 0;
			linked->Enter_Idle_Mode();
			linked->Commence();
			linked->Scatter(COORD_NONE);
		}
		Release();
	} else {
		LinkedTo->PositionCoord = coord;
		int const new_height = LinkedTo->HeightAGL;
		bool const retro_ignited = VehDropPod::Just_Ignited_Retro(height, new_height, is_vehicle);
		bool const retro_active = VehDropPod::Is_Retro_Burning(new_height, is_vehicle);
		if (retro_ignited) {
			VocType const retro_voc = VocClass::From_Name("FLAMTNK1");
			if (retro_voc != VOC_NONE) {
				Sound_Effect(retro_voc, coord, WORLD_WEAPON, "VehDropRetro");
			}
		}
		WeaponTypeClass const * weapon = Rule->DropPodWeapon;

		if (weapon != NULL || is_vehicle) {
			int const smoke_period = retro_active ? 4 : 6;
			if (retro_ignited || Frame % smoke_period == 0) {
				if (AnimTypeClass const * smoke_type = AnimCreate::Resolve_Indexed(AnimTypeClass::From_Name("SMOKEY"), AnimTypes.Count() > 0 ? &AnimTypes[0] : nullptr, AnimTypes.Count())) {
					if (AnimClass * smoke = new AnimClass(smoke_type, smoke_coord)) {
						smoke->Mark_Gpu_Trailer();
					}
				}
			}
			if (weapon != NULL && VehDropPod::Should_Strafe_On_Descent(is_vehicle) && Frame % 3 == 0) {
				if (!LinkedTo->House->Is_Ally(Map[DestinationCoord].Cell_Techno())) {
					Coord scattered_coord = Coord_Scatter(DestinationCoord, CELL_LEPTON / 3, false);
					Sound_Effect((VocType)weapon->Sound.Pick(NonCriticalRandomNumber), coord, WORLD_WEAPON, weapon->Name());
					Explosion_Damage(scattered_coord, 2 * weapon->Attack, LinkedTo, weapon->WarheadPtr);
					if (AnimTypeClass const * anim = Combat_Anim(2 * weapon->Attack, weapon->WarheadPtr, LAND_CLEAR, scattered_coord)) {
						new AnimClass(anim, scattered_coord, 0, 1, ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ZGRAD), Get_Explosion_Z(scattered_coord));
					}
				}
			}
		}
	}
	return(true);
}


/// <summary>
/// Sets the ground position that the pod is to land on.
/// This routine picks the compass direction the pod will fall in, preferring one whose
/// approach begins on screen, then lifts the object to the drop height above that
/// approach and unlimbos it there with the atmosphere entry effect. A pod that already
/// has a destination ignores any later request.
/// </summary>
/// <param name="to">The coordinate the pod should land on.</param>
void STDMETHODCALLTYPE DropPodLocomotionClass::Move_To(Coord to)
{
	if (DestinationCoord == COORD_NONE) {

		DestinationCoord = to;
		DestinationCoord.Z = Map.Get_Height_GL(DestinationCoord);

		Coord dropcoord = DestinationCoord;
		dropcoord.Z += Rule->DropPodHeight;
		double dropradius = (double)Rule->DropPodHeight / std::tan(Rule->DropPodAngle);
		dropcoord.X += dropradius;

		CellClass * cptr = &Map[dropcoord];

		if (Map.In_Local_Radar(dropcoord)) {
			Direction = DPOD_DIR_NE;
		} else {
			dropcoord.X = DestinationCoord.X - dropradius;
			cptr = &Map[dropcoord];

			if (Map.In_Local_Radar(dropcoord)) {
				Direction = DPOD_DIR_NW;
			} else {
				dropcoord.X = DestinationCoord.X;
				dropcoord.Y = DestinationCoord.Y + dropradius;
				cptr = &Map[dropcoord];

				if (Map.In_Local_Radar(dropcoord)) {
					Direction = DPOD_DIR_SE;
				} else {
					dropcoord.Y = DestinationCoord.Y - dropradius;
					cptr = &Map[dropcoord];
					Direction = DPOD_DIR_SW;
				}
			}
		}

		LinkedTo->PositionCoord = dropcoord;

		if (LinkedTo->Unlimbo(dropcoord, DIR_S)) {
			LinkedTo->PositionCoord = dropcoord;
			LinkedTo->PrimaryFacing.Set(DIR_S << 8);
			if (Rule->AtmosphereEntry != NULL) {
				new AnimClass(Rule->AtmosphereEntry, dropcoord);
			}
		} else {
			LinkedTo->Unlimbo(dropcoord, DIR_S);
		}
	}
}


/// <summary>
/// Fetches the class ID that this locomotor is persisted under.
/// </summary>
/// <returns>Returns with S_OK, or E_POINTER if no return pointer was supplied.</returns>
HRESULT STDMETHODCALLTYPE DropPodLocomotionClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_BallisticLocomotion;
	return(S_OK);
}


/// <summary>
/// Lists the members this drop pod locomotor carries.
/// The locomotor set aside while the pod descends is a separate persistent object rather
/// than a member, so it still travels framed by OLE and is recreated as the class it was
/// saved as.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void DropPodLocomotionClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(Direction);
	if (stream.Is_Loading() && (Direction < DPOD_DIR_NE || Direction > DPOD_DIR_SW)) {
		Direction = DPOD_DIR_NE;
	}
	stream.Serialize(DestinationCoord);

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


/// <summary>
/// Stops the pod's descent.
/// A pod cannot be halted in mid air, so this request is quietly ignored.
/// </summary>
void STDMETHODCALLTYPE DropPodLocomotionClass::Stop_Moving(void)
{
	// empty
}


/// <summary>
/// Takes charge of the object's existing locomotor.
/// The drop pod holds on to the locomotor it displaces so that the object can be given
/// it back when the pod touches down.
/// </summary>
/// <param name="pointer">The locomotor to carry.</param>
/// <returns>Returns with S_OK, or E_FAIL if something is already being carried.</returns>
HRESULT STDMETHODCALLTYPE DropPodLocomotionClass::Begin_Piggyback(ILocomotion * pointer)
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


/// <summary>
/// Hands the carried locomotor back to the caller.
/// The pod gives up its hold without destroying the locomotor, so the object can resume
/// using it once the pod has landed.
/// </summary>
/// <param name="pointer">Pointer to the location that receives the carried locomotor.</param>
/// <returns>Returns with S_OK, or S_FALSE if nothing was being carried.</returns>
HRESULT STDMETHODCALLTYPE DropPodLocomotionClass::End_Piggyback(ILocomotion ** pointer)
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
/// Can the piggyback be ended now?
/// The carried locomotor may only be given control back once the pod has come to rest.
/// </summary>
/// <returns>bool; May the carried locomotor take over again?</returns>
boolean STDMETHODCALLTYPE DropPodLocomotionClass::Is_Ok_To_End(void)
{
	if (!Is_Moving() && Piggybacker != NULL) {
		return(true);
	}
	return(false);
}


/// <summary>
/// Fetches an interface pointer from the drop pod locomotor.
/// This routine extends the base locomotor's interface set with IPiggyback, which is how
/// the pod carries the object's real locomotor while it falls.
/// </summary>
/// <returns>Returns with S_OK, or E_NOINTERFACE if this object does not offer the
/// interface asked for.</returns>
HRESULT STDMETHODCALLTYPE DropPodLocomotionClass::QueryInterface(REFIID riid, LPVOID * ppvObject)
{
	HRESULT result = BASECLASS::QueryInterface(riid, ppvObject);

	if (result == E_NOINTERFACE) {
		if (riid == IID_IPiggyback) {
			*ppvObject = (IPiggyback*)this;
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


/// <summary>
/// Determines which display layer the pod belongs in.
/// A pod is always falling, so it draws along with the other airborne objects right up
/// until it lands and gives its object back.
/// </summary>
LayerType STDMETHODCALLTYPE DropPodLocomotionClass::In_Which_Layer(void)
{
	return(LAYER_AIR);
}


/// <summary>
/// Fetches the class ID of the locomotor being carried.
/// The save system uses this to record which locomotor is to be restored underneath the
/// drop pod. When nothing is being carried, the pod supplies its own class ID instead.
/// </summary>
/// <returns>Returns with S_OK, or an error code if the class ID could not be
/// determined.</returns>
HRESULT STDMETHODCALLTYPE DropPodLocomotionClass::Piggyback_CLSID(GUID * classid)
{
	if (classid == NULL) {
		return(E_POINTER);
	}

	if (Piggybacker != NULL) {
		IPersistPtr ptr(Piggybacker);
		if (ptr == NULL) {
			return(E_FAIL);
		}
		return(ptr->GetClassID(classid));
	}

	IPersistPtr ptr(this);
	if (ptr == NULL) {
		return(E_FAIL);
	}
	return(ptr->GetClassID(classid));
}


/// <summary>
/// Fetches the drawing code for the drop pod.
/// The renderer uses this to choose the artwork that suits the pod's approach.
/// </summary>
int STDMETHODCALLTYPE DropPodLocomotionClass::Drawing_Code(void)
{
	bool const is_vehicle = (LinkedTo != NULL && LinkedTo->RTTI == RTTI_UNIT);
	return(VehDropPod::Drawing_Frame(Direction, is_vehicle));
}
