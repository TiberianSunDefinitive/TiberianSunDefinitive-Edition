/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

/* $Header: /CounterStrike/AIRCRAFT.CPP 1     3/03/97 10:24a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : AIRCRAFT.CPP                                                 *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : July 22, 1994                                                *
 *                                                                                             *
 *                  Last Update : November 2, 1996 [JLB]                                       *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   AircraftClass::AI -- Processes the normal non-graphic AI for the aircraft.                *
 *   AircraftClass::Active_Click_With -- Handles clicking over specified cell.                 *
 *   AircraftClass::Active_Click_With -- Handles clicking over specified object.               *
 *   AircraftClass::AircraftClass -- The constructor for aircraft objects.                     *
 *   AircraftClass::Can_Enter_Cell -- Determines if the aircraft can land at this location.    *
 *   AircraftClass::Can_Fire -- Checks to see if the aircraft can fire.                        *
 *   AircraftClass::Cell_Seems_Ok -- Checks to see if a cell is good to enter.                 *
 *   AircraftClass::Desired_Load_Dir -- Determines where passengers should line up.            *
 *   AircraftClass::Draw_It -- Renders an aircraft object at the location specified.           *
 *   AircraftClass::Draw_Rotors -- Draw rotor blades on the aircraft.                          *
 *   AircraftClass::Edge_Of_World_AI -- Detect if aircraft has exited the map.                 *
 *   AircraftClass::Enter_Idle_Mode -- Gives the aircraft an appropriate mission.              *
 *   AircraftClass::Exit_Object -- Unloads passenger from aircraft.                            *
 *   AircraftClass::Fire_At -- Handles firing a projectile from an aircraft.                   *
 *   AircraftClass::Fire_Direction -- Determines the direction of fire.                        *
 *   AircraftClass::Good_Fire_Location -- Searches for and finds a good spot to fire from.     *
 *   AircraftClass::Good_LZ -- Locates a good spot ot land.                                    *
 *   AircraftClass::In_Which_Layer -- Calculates the display layer of the aircraft.            *
 *   AircraftClass::Init -- Initialize the aircraft system to an empty state.                  *
 *   AircraftClass::Is_LZ_Clear -- Determines if landing zone is free for landing.             *
 *   AircraftClass::Landing_Takeoff_AI -- Handle aircraft take off and landing processing.     *
 *   AircraftClass::Look -- Aircraft will look if they are on the ground always.               *
 *   AircraftClass::Mission_Attack -- Handles the attack mission for aircraft.                 *
 *   AircraftClass::Mission_Enter -- Control aircraft to fly to the helipad or repair center.  *
 *   AircraftClass::Mission_Guard -- Handles aircraft in guard mode.                           *
 *   AircraftClass::Mission_Guard_Area -- Handles the aircraft guard area logic.               *
 *   AircraftClass::Mission_Hunt -- Maintains hunt AI for the aircraft.                        *
 *   AircraftClass::Mission_Move -- Handles movement mission.                                  *
 *   AircraftClass::Mission_Retreat -- Handles the aircraft logic for leaving the battlefield. *
 *   AircraftClass::Mission_Unload -- Handles unloading cargo.                                 *
 *   AircraftClass::Movement_AI -- Handles aircraft physical movement logic.                   *
 *   AircraftClass::New_LZ -- Find a good landing zone.                                        *
 *   AircraftClass::Overlap_List -- Returns with list of cells the aircraft overlaps.          *
 *   AircraftClass::Paradrop_Cargo -- Drop a passenger by parachute.                           *
 *   AircraftClass::Per_Cell_Process -- Handle the aircraft per cell process.                  *
 *   AircraftClass::Pip_Count -- Returns the number of "objects" in aircraft.                  *
 *   AircraftClass::Player_Assign_Mission -- Handles player input to assign a mission.         *
 *   AircraftClass::Pose_Dir -- Fetches the natural landing facing.                            *
 *   AircraftClass::Process_Fly_To -- Handles state machine for flying to destination.         *
 *   AircraftClass::Process_Landing -- Landing process state machine handler.                  *
 *   AircraftClass::Process_Take_Off -- State machine support for taking off.                  *
 *   AircraftClass::Read_INI -- Reads aircraft object data from an INI file.                   *
 *   AircraftClass::Receive_Message -- Handles receipt of radio messages.                      *
 *   AircraftClass::Response_Attack -- Gives audio response to attack order.                   *
 *   AircraftClass::Response_Move -- Gives audio response to move request.                     *
 *   AircraftClass::Response_Select -- Gives audio response when selected.                     *
 *   AircraftClass::Rotation_AI -- Handle aircraft body and flight rotation.                   *
 *   AircraftClass::Scatter -- Causes the aircraft to move away a bit.                         *
 *   AircraftClass::Set_Speed -- Sets the speed for the aircraft.                              *
 *   AircraftClass::Shape_Number -- Fetch the shape number to use for the aircraft.            *
 *   AircraftClass::Sort_Y -- Figures the sorting coordinate.                                  *
 *   AircraftClass::Take_Damage -- Applies damage to the aircraft.                             *
 *   AircraftClass::Unlimbo -- Removes an aircraft from the limbo state.                       *
 *   AircraftClass::What_Action -- Determines what action to perform.                          *
 *   AircraftClass::What_Action -- Determines what action to perform.                          *
 *   AircraftClass::operator delete -- Deletes the aircraft object.                            *
 *   AircraftClass::operator new -- Allocates a new aircraft object from the pool              *
 *   AircraftClass::~AircraftClass -- Destructor for aircraft object.                          *
 *   _Counts_As_Civ_Evac -- Is the specified object a candidate for civilian evac logic?       *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#define INCLUDE_COM
#include "always.h"
#include "badlandsfloodruntime.h"
#include "animcreate.h"
#include "aivision.h"
#include "droplz.h"

#include "aircraft.h"
#include "maprules.h"
#include "rulegate.h"
#include "savestamps.h"

#include "_convert.h"
#include "_keyboar.h"
#include "_map.h"
#include "_rtti.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "achievements.h"
#include "airclear.h"
#include "suspension.h"
#include "airctype.h"
#include "anim.h"
#include "animtype.h"
#include "compositedirty.h"
#include "airboard.h"
#include "airbounds.h"
#include "airdeploy.h"
#include "airsalvo.h"
#include "bgfxbackend.h"
#include "building.h"
#include "collapsefx.h"
#include "goptions.h"
#include "builtype.h"
#include "bullet.h"
#include "bullettype.h"
#include "ccrand.h"
#include "carryallrules.h"
#include "cell.h"
#include "classlist.h"
#include "dbgprint.h"
#include "draw.h"
#include "dsurface.h"
#include "findmake.h"
#include "fly.h"
#include "flightattitude.h"
#include "flightdynamics.h"
#include "fog.h"
#include "gamemode.h"
#include "gpupost.h"
#include "house.h"
#include "hdpictures.h"
#include "horde.h"
#include "hoverhold.h"
#include "htol.h"
#include "hud.h"
#include "spritefx.h"
#include "houstype.h"
#include "incdec.h"
#include "infantry.h"
#include "infatype.h"
#include "inline.h"
#include "ion.h"
#include "kamikazetracker.h"
#include "rocketloco.h"
#include "map.h"
#include "mono.h"
#include "particle.h"
#include "partsys.h"
#include "passengersize.h"
#include "psystype.h"
#include "queue.h"
#include "renderinterp.h"
#include "rules.h"
#include "savestream.h"
#include "scenario.h"
#include "session.h"
#include "simcache.h"
#include "shaderfx.h"
#include "startdelivery.h"
#include "stimer.h"
#include "suprtype.h"
#include "super.h"
#include "sun.h"
#include "swizzle.h"
#include "tactical.h"
#include "tag.h"
#include "tagtype.h"
#include "team.h"
#include "terrain.h"
#include "tracker.h"
#include "tube.hh"
#include "unit.h"
#include "unittype.h"
#include "unitchatter.h"
#include "vehicle3d.h"
#include "gpusprite.h"
#include "voxlib.h"
#include "waypoint.h"
#include "weapon.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <climits>
#include <numbers>
#include "voxel.h"
#include "viewdiag.h"

#include <string>
#include <unordered_map>
#include <vector>


char const * const AircraftClass::INI_NAME = "Aircraft";

/***********************************************************************************************
 * _Counts_As_Civ_Evac -- Is the specified object a candidate for civilian evac logic?         *
 *                                                                                             *
 *    Examines the specified object to see if it qualifies to be a civilian evacuation. This   *
 *    can only occur if it is a civilian (or Tanya) and the special evacuation flag has been   *
 *    set in the scenario control structure.                                                   *
 *                                                                                             *
 * INPUT:   candidate   -- Candidate object to examine for civilian evacuation legality.       *
 *                                                                                             *
 * OUTPUT:  bool; Is the specified object considered a civilian that must be auto-evacuated?   *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/24/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool Counts_As_Civ_Evac(ObjectClass const * candidate)
{
	/*
	**	If the candidate pointer is missing, then return with failure code.
	*/
	if (candidate == NULL) return(false);

	/*
	**	Only infantry objects can be considered for civilian evacuation action.
	*/
	InfantryClass const * inf = (candidate->RTTI == RTTI_INFANTRY) ? (InfantryClass const *)candidate : NULL;

	if (inf == NULL) return(false);

	/*
	**	If the infantry is not a civilian, then it isn't allowed to be a civilian evacuation.
	*/
	if (!inf->Class->IsCivilian) return(false);

	/*
	**	Technicians look like civilians, but are not considered a legal evacuation candidate.
	*/
	if (inf->IsTechnician) return(false);

	/*
	**	All tests pass, so return the success of the infantry as a civilian evacuation candidate.
	*/
	return(true);
}


/***********************************************************************************************
 * AircraftClass::AircraftClass -- The constructor for aircraft objects.                       *
 *                                                                                             *
 *    This routine is the constructor for aircraft objects. An aircraft object can be          *
 *    created and possibly placed into the game system by this routine.                        *
 *                                                                                             *
 * INPUT:   classid  -- The type of aircraft to create.                                        *
 *                                                                                             *
 *          house    -- The owner of this aircraft.                                            *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/26/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
AircraftClass::AircraftClass(AircraftTypeClass const * type, HouseClass * house) :
	BASECLASS(house),
	IsToSpendAmmo(false),
	SalvoShotsRemaining(0),
	Class((AircraftTypeClass *)type),
	Passenger(false),
	IsKamikaze(false),
	field_35B(false),
	IsLockedStraight(false),
	SightTimer(0),
	AttacksRemaining(1),
	IsReadyToCommence(true),
	CantFireFrames(0),
	ActiveWeapon(0),
	WaterHoverTicks(0),
	CantFireLogFrame(-1000),
	HTOLWantsDock(false),
	SpawnOwner(NULL)
{
	Create_ID();

	if (Class != NULL) {
		Locomotion = Create_Locomotor(Class->Locomotor);
		Locomotion->Link_To_Object(this);
	}

	Init();

	Aircraft.Add(this);
	SimCache::On_Aircraft_Added(this);

	TargetTracker.Add_Index(Fetch_ID(), this);
}


static bool Share_Hover_Cell(int self_id, int other_id)
{
	auto const * self = dynamic_cast<AircraftClass const *>(TargetTracker[self_id]);
	auto const * other = dynamic_cast<AircraftClass const *>(TargetTracker[other_id]);
	if (self == nullptr || other == nullptr || self->Get_Cell() != other->Get_Cell()) {
		return(false);
	}

	auto const settled = [](AircraftClass const & craft) {
		auto const * flight = dynamic_cast<FlyLocomotionClass const *>(craft.Locomotion.GetInterfacePtr());
		return(flight != nullptr && flight->Target_Speed_Frac() == 0.0 && flight->Current_Speed_Frac() == 0.0
			&& (craft.NavCom == NULL || craft.NavCom->Center_Coord().As_Cell() == craft.Get_Cell()) && craft.Holds_Hover());
	};
	return(settled(*self) && settled(*other));
}

static bool const _ShareHoverCellBound = (FlightDynamics::Share_Hover_Cell = Share_Hover_Cell, true);


/***********************************************************************************************
 * AircraftClass::Init -- Initialize the aircraft system to an empty state.                    *
 *                                                                                             *
 *    This routine is used to clear out the aircraft allocation system. It is called in        *
 *    preparation for a scenario load or save game load.                                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/24/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void AircraftClass::Init(void)
{
	BASECLASS::Init();
	FlightDynamics::Share_Hover_Cell = Share_Hover_Cell;
	if (Class != NULL) {
		PrimaryFacing.Set_ROT(Class->ROT);
		SecondaryFacing.Set_ROT(Class->ROT);
		SecondaryFacing.Set(PrimaryFacing.Current());
		HeightAGL = Class->Flight_Level();
		Ammo = Class->MaxAmmo;
		Strength = Class->MaxStrength;
		IsCloakable = Class->IsCloakable;
	}

	if (House != NULL) {
		House->Tracking_Add(this);
	}
}


/// <summary>
/// Fetches the requested interface from this aircraft.
/// Aircraft add the fly control interface to the set that every game object supports, so
/// that the flying locomotor can interrogate them about how they wish to be flown.
/// </summary>
/// <param name="guid">The identifier of the interface being asked for.</param>
/// <param name="ppv">Pointer to the pointer to fill in with the interface.</param>
/// <returns>Returns with S_OK if the interface was supplied.</returns>
HRESULT STDMETHODCALLTYPE AircraftClass::QueryInterface(struct _GUID const &guid, void **ppv)
{
	HRESULT res = BASECLASS::QueryInterface(guid, ppv);
	if (FAILED(res)) {
		if (guid == IID_IFlyControl) {
			*ppv = (IFlyControl *)(this);
		}
		res = S_OK;
		AddRef();
	}
	return(res);
}


/// <summary>
/// Adds a reference to this aircraft.
/// </summary>
/// <returns>Returns with the new number of references outstanding.</returns>
ULONG STDMETHODCALLTYPE AircraftClass::AddRef(void)
{
	return(BASECLASS::AddRef());
}


/// <summary>
/// Releases a reference to this aircraft.
/// </summary>
/// <returns>Returns with the number of references still outstanding.</returns>
ULONG STDMETHODCALLTYPE AircraftClass::Release(void)
{
	return(BASECLASS::Release());
}


/***********************************************************************************************
 * AircraftClass::Unlimbo -- Removes an aircraft from the limbo state.                         *
 *                                                                                             *
 *    This routine is used to transition the aircraft from the limbo to the non limbo state.   *
 *    It occurs when the aircraft is placed on the map for whatever reason. When it is         *
 *    unlimboed, only then will normal game processing recognize it.                           *
 *                                                                                             *
 * INPUT:   coord -- The coordinate that the aircraft should appear at.                        *
 *                                                                                             *
 *          dir   -- The direction it should start facing.                                     *
 *                                                                                             *
 *            strength (optional) -- sets initial strength                                     *
 *                                                                                             *
 *            mission (optional) -- sets initial mission                                       *
 *                                                                                             *
 * OUTPUT:  bool; Was the aircraft unlimboed successfully?                                     *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/26/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool AircraftClass::Unlimbo(Coord const & coord, Dir256 dir)
{
	Coord ucoord = coord;
	if (IsALoaner || !Map.In_Local_Radar(coord)) {
		ucoord.Z = Class->Flight_Level() + Map.Get_Height_GL(coord);
	} else {
		ucoord.Z = Map.Get_Height_GL(coord);
	}

	if (BASECLASS::Unlimbo(ucoord, dir)) {

		if (!Class->IsSelectable || !Class->IsLandable || (PrimaryWeapon != NULL && PrimaryWeapon->IsCamera)) {
			IsALoaner = true;
		}

		/*
		**	Hack it so that aircraft that are both passenger and cargo carrying
		**	will carry passengers at the expense of ammo.
		*/
		if (Cargo.Is_Something_Attached()) {
			Ammo = 0;
			Passenger = true;
		}

		/*
		**	Forces the body of the helicopter to face the correct direction.
		*/
		SecondaryFacing.Set(dir);

		/*
		**	Start rotor animation.
		*/
		Set_Rate(1);
		Set_Stage(0);

		/*
		**	When starting at flight level, then give it speed. When landed
		**	then it must be stationary.
		*/
		if (HeightAGL == Class->Flight_Level()) {
			Set_Speed(1);
		} else {
			Set_Speed(0);
		}
		return(true);
	}
	return(false);
}


static bool Contains_Ignore_Case(char const * haystack, char const * needle);
static inline uint16_t Blend_Rotor_Pixel_Hicolor(uint16_t dst_pixel, int src_r, int src_g, int src_b, int alpha_256);


/*
**	GPU world view (gpupost.h GPU effects). The rotor discs, blades and the main rotor's ground
**	shadow are per-pixel alpha blends into the composite. On the frames the GPU draws the world,
**	the composite under them holds only the overlay key colour, so blended there every touched
**	pixel became an opaque mix of rotor and key colour: no translucency, and the faint outer disc
**	showed as a solid ellipse the full disc size (2026-11-15, "rotor and fan effects have no alpha
**	and look oversized"). On those frames the same per-pixel opacities go to the GPU's WORLD
**	effect list instead, as runs of equal colour and opacity per row, alpha-blended over the world
**	there exactly as Blend_Rotor_Pixel_Hicolor blends (opacity steps of 4 / 256 merge the runs).
**	View off or compare frames: the CPU blend as before.
*/
struct RotorFxRow
{
	std::vector<int> Alpha;		// Per pixel of the row from X0, 0 = untouched.
	int X0 = 0;

	void Begin(int x0, int count)
	{
		X0 = x0;
		Alpha.assign(size_t(std::max(count, 0)), 0);
	}

	void Put(int x, int alpha_256)
	{
		int const i = x - X0;
		if (i >= 0 && i < int(Alpha.size())) {
			Alpha[size_t(i)] = alpha_256;
		}
	}

	void Emit(int y, int r, int g, int b) const
	{
		size_t i = 0;
		while (i < Alpha.size()) {
			int const a = Quantized(Alpha[i]);
			size_t j = i + 1;
			while (j < Alpha.size() && Quantized(Alpha[j]) == a) {
				++j;
			}
			if (a > 0) {
				GpuPost_Fx_Span(GPU_FX_WORLD, GPU_FX_ALPHA, X0 + int(i) - TacticalRect.X, X0 + int(j) - TacticalRect.X, y - TacticalRect.Y,
					float(r) / 255.0f, float(g) / 255.0f, float(b) / 255.0f, float(a) / 256.0f);
			}
			i = j;
		}
	}

	static int Quantized(int a)
	{
		if (a <= 0) return 0;
		if (a >= 256) return 256;
		return a & ~3;
	}
};

static bool Rotor_Fx_On_Gpu(Surface const * surf)
{
	return surf != NULL && surf == CompositeSurface && GpuPost_Fx_Recording();
}


/*
**	Procedural main rotor support (render only).
**
**	Stock Tiberian Sun ships the Harpy (APACHE.VXL) as a single voxel section whose HVA has a
**	single frame, with a static "+" of rotor blades baked into the top voxel layer. Nothing in
**	the stock data or engine ever animates it. For single main rotor helicopters the engine
**	therefore strips those baked, one voxel thick blade columns out of the loaded voxel (once,
**	at first draw) and draws a spinning procedural rotor in their place, sized and placed from
**	the stripped geometry. None of this touches simulation state, RNG or the CRC.
*/
struct MainRotorRigStruct
{
	bool Analyzed = false;
	bool Stripped = false;
	int StrippedColumns = 0;
	float RadiusPx = 17.0f;
	int HubHeightPx = 8;
	VoxelLibrary const * Lib = nullptr;
	std::string IniName;
};

struct MainRotorSpinStruct
{
	float LastTime = -1.0f;
	float Angle = 0.0f;			// Degrees.
	float Speed = 0.0f;			// Degrees per game tick.
};

static std::unordered_map<int, MainRotorRigStruct> _MainRotorRigs;
static std::unordered_map<int, MainRotorSpinStruct> _MainRotorSpins;

static float const MAIN_ROTOR_FLIGHT_SPEED = 32.0f;	// Degrees per tick at full power (4 blades => < 45 deg, no wagon-wheel reversal).
static float const MAIN_ROTOR_IDLE_SPEED = 0.0f;
static int const MAIN_ROTOR_BLADES = 4;
static constexpr float ROTOR_DISC_ALPHA_SCALE = 0.62f;


/*
**	Is this aircraft type a single main rotor helicopter (as opposed to the twin rotor
**	transports/carryalls and the Orca's ducted fans, which keep their own rotor effects)?
*/
static bool Is_Single_Main_Rotor_Type(AircraftTypeClass const * type)
{
	if (type == NULL) return false;
	char const * gname = type->Graphic_Name();
	bool is_dual = (type->HeapID == AIRCRAFT_ORCATRAN || type->HeapID == AIRCRAFT_TRNSPORT ||
	                type->IsCarryall || Contains_Ignore_Case(gname, "CARRY") || Contains_Ignore_Case(gname, "ORCATRAN"));
	bool is_orca = !is_dual &&
	               (type->HeapID == AIRCRAFT_ORCA || type->HeapID == AIRCRAFT_ORCAB ||
	                (Contains_Ignore_Case(gname, "ORCA") && !type->IsRotorEquipped));
	return !is_dual && !is_orca;
}


/*
**	Analyzes the type's voxel once. Columns that hold only a thin (<= 2 voxel) run of voxels
**	in the upper part of the model are the baked rotor blades; they are removed from the
**	loaded voxel (both span tables marked empty) so the static blades no longer draw or cast
**	a shadow. The blade extent and height give the procedural rotor's size and hub height.
*/
static MainRotorRigStruct const & Main_Rotor_Rig(AircraftTypeClass const * type)
{
	if (type == NULL) {
		static MainRotorRigStruct const empty{};
		return empty;
	}
	VoxelLibrary * lib = type->IsVoxel ? type->Voxel.VoxLib : NULL;
	char const * raw_name = (char const *)type->IniName;
	std::string const ini_name = (raw_name != NULL) ? raw_name : "";

	MainRotorRigStruct & rig = _MainRotorRigs[static_cast<int>(type->HeapID)];
	if (rig.Analyzed && rig.Lib == lib && rig.IniName == ini_name) return rig;
	rig = MainRotorRigStruct{};
	rig.Analyzed = true;
	rig.Lib = lib;
	rig.IniName = ini_name;

	if (lib == NULL || lib->Load_Failed() || lib->Get_Layer_Count() != 1) return rig;

	VoxelLibrary::LayerInfoStruct const & info = lib->Get_Layer_Info(0, 0);
	int xs = info.XSize;
	int ys = info.YSize;
	int zs = info.ZSize;
	if (xs <= 0 || ys <= 0 || zs < 4 || info.StartOffset == NULL || info.EndOffset == NULL || info.DataOffset == NULL) return rig;

	float minx = info.BoxCorner[0].X, maxx = info.BoxCorner[0].X;
	float miny = info.BoxCorner[0].Y, maxy = info.BoxCorner[0].Y;
	float minz = info.BoxCorner[0].Z, maxz = info.BoxCorner[0].Z;
	for (int i = 1; i < VOXEL_BOUNDS_COUNT; i++) {
		minx = std::min(minx, info.BoxCorner[i].X); maxx = std::max(maxx, info.BoxCorner[i].X);
		miny = std::min(miny, info.BoxCorner[i].Y); maxy = std::max(maxy, info.BoxCorner[i].Y);
		minz = std::min(minz, info.BoxCorner[i].Z); maxz = std::max(maxz, info.BoxCorner[i].Z);
	}
	float dx = (maxx - minx) / xs;
	float dy = (maxy - miny) / ys;
	float dz = (maxz - minz) / zs;

	unsigned int * starts = (unsigned int *)info.StartOffset;
	unsigned int * ends = (unsigned int *)info.EndOffset;
	int zthreshold = (zs * 55) / 100;

	std::vector<int> strip;
	std::vector<int> col_hits(xs, 0);
	std::vector<int> row_hits(ys, 0);
	std::vector<int> z_hits(zs, 0);
	int body_minx = INT_MAX, body_maxx = -1, body_miny = INT_MAX, body_maxy = -1;	// Extent of the non-blade voxels.

	for (int y = 0; y < ys; y++) {
		for (int x = 0; x < xs; x++) {
			int index = y * xs + x;
			unsigned int offset = starts[index];
			if (offset == UINT_MAX) continue;

			unsigned char const * ptr = info.DataOffset + offset;
			int z = 0;
			int zmin = INT_MAX;
			int zmax = -1;
			int count = 0;
			int guard = 0;
			while (z < zs && guard++ < 256) {
				int skip = ptr[0];
				int run = ptr[1];
				ptr += 2;
				z += skip;
				if (run > 0) {
					zmin = std::min(zmin, z);
					zmax = std::max(zmax, z + run - 1);
					count += run;
				}
				ptr += run * 2 + 1;
				z += run;
			}
			if (count > 0 && count <= 2 && zmin >= zthreshold && (zmax - zmin) <= 1) {
				strip.push_back(index);
				col_hits[x]++;
				row_hits[y]++;
				z_hits[zmin]++;
			} else if (count > 0) {
				body_minx = std::min(body_minx, x); body_maxx = std::max(body_maxx, x);
				body_miny = std::min(body_miny, y); body_maxy = std::max(body_maxy, y);
			}
		}
	}

	/*
	**	Too few thin top columns: there is no baked rotor to replace. Keep the model intact
	**	and use default rotor dimensions.
	*/
	if (strip.size() < 16) return rig;

	int hub_x = int(std::max_element(col_hits.begin(), col_hits.end()) - col_hits.begin());
	float hub_y = float(std::max_element(row_hits.begin(), row_hits.end()) - row_hits.begin());
	{
		/*
		**	The blade running through the hub column is symmetric about the hub, so the mean
		**	of its stripped rows is a better hub row than the busiest row.
		*/
		int sum = 0;
		int n = 0;
		for (int index : strip) {
			if (index % xs == hub_x) {
				sum += index / xs;
				n++;
			}
		}
		if (n >= 4) hub_y = float(sum) / float(n);
	}
	int hub_z = int(std::max_element(z_hits.begin(), z_hits.end()) - z_hits.begin());

	float radius = 0.0f;
	for (int index : strip) {
		float ox = ((index % xs) - hub_x) * dx;
		float oy = ((index / xs) - hub_y) * dy;
		radius = std::max(radius, std::sqrt(ox * ox + oy * oy));
	}

	for (int index : strip) {
		starts[index] = UINT_MAX;
		ends[index] = UINT_MAX;
	}

	rig.Stripped = true;
	rig.StrippedColumns = int(strip.size());
	/*
	**	A single-main-rotor helicopter's tip-to-tail length is about 1.2x its rotor diameter,
	**	so the radius is the body length / 2.4 (one voxel is about one pixel). The stripped
	**	baked blades are the fallback when the body extent is unknown.
	*/
	float body_len = 0.0f;
	if (body_maxx >= body_minx && body_maxy >= body_miny) {
		body_len = std::max((body_maxx - body_minx + 1) * dx, (body_maxy - body_miny + 1) * dy);
	}
	float const wanted = (body_len > 0.0f) ? body_len / 2.4f : radius + 1.0f;
	rig.RadiusPx = std::clamp(wanted, 10.0f, 40.0f);
	/*
	**	TS voxel models sit on their origin (HVA translation lifts the bottom to z=0); one
	**	voxel unit is about one screen pixel, and the 60 degree isometric tilt shortens
	**	heights by cos(30) (~0.87).
	*/
	rig.HubHeightPx = std::clamp(int(((hub_z + 1.0f) * dz) * 0.87f + 0.5f), 4, 24);

	/*
	**	Any cached renders of this voxel still show the old blades.
	*/
	ObjectTypeClass::Clear_Voxel_Indexes();

	DebugString("Rotor: %s baked rotor stripped (%d columns), radius %.1f px, hub %d px\n",
		(char const *)type->IniName, rig.StrippedColumns, rig.RadiusPx, rig.HubHeightPx);
	return rig;
}


/*
**	Advances (render time only) and returns the rotor angle in radians and the spin fraction
**	(0 = stopped, 1 = full flight speed). Time is the game frame plus the render
**	interpolation fraction, so the rotor turns smoothly between ticks and stops while paused.
*/
static float Main_Rotor_Spin(AircraftClass const * aircraft, bool in_flight, float & angle_rad)
{
	if (_MainRotorSpins.size() > 1024) _MainRotorSpins.clear();

	float now = float(Frame - 1) + RenderInterp::Alpha();
	auto found = _MainRotorSpins.find(aircraft->Fetch_ID());
	if (found == _MainRotorSpins.end()) {
		MainRotorSpinStruct init;
		init.LastTime = now;
		init.Angle = float((aircraft->Fetch_ID() * 37) % 90);
		init.Speed = in_flight ? MAIN_ROTOR_FLIGHT_SPEED : MAIN_ROTOR_IDLE_SPEED;
		found = _MainRotorSpins.emplace(aircraft->Fetch_ID(), init).first;
	}
	MainRotorSpinStruct & spin = found->second;

	float dt = now - spin.LastTime;
	if (dt < 0.0f || dt > 60.0f) dt = 0.0f;
	spin.LastTime = now;

	float target = in_flight ? MAIN_ROTOR_FLIGHT_SPEED : MAIN_ROTOR_IDLE_SPEED;
	if (target > spin.Speed) {
		spin.Speed = target;
	} else {
		spin.Speed += (target - spin.Speed) * std::min(1.0f, dt * 0.035f);
	}
	if (spin.Speed < 0.05f && target == 0.0f) spin.Speed = 0.0f;
	spin.Angle = std::fmod(spin.Angle + spin.Speed * dt, 360.0f);

	angle_rad = spin.Angle * 3.14159265f / 180.0f;
	return std::clamp(spin.Speed / MAIN_ROTOR_FLIGHT_SPEED, 0.0f, 1.0f);
}


struct RotorPlane {
	Vector3 X = Vector3(1, 0, 0);
	Vector3 Y = Vector3(0, -0.5f, 0);
	bool Tail = false;
	bool Reverse = false;
};


/*
**	Draws a main rotor (or its ground shadow) as an isometric disc: thin dark blades with
**	motion-blur trails that grow with rotor speed, a faint blurred disc and tip-path ring at
**	speed, and a hub cap. 16 bit surfaces only (as the other alpha effects).
*/
static void Draw_Main_Rotor(Surface * surf, Rect const & cliprect, Point2D const & hub_win_rel,
	float radius, float angle_rad, float spin, int blades, bool shadow, RotorPlane plane = {})
{
	if (surf == NULL || surf->Bytes_Per_Pixel() != 2 || radius < 3.0f) return;

	Vector3 & u = plane.X;
	Vector3 const & v = plane.Y;
	float det = u.X * v.Y - u.Y * v.X;
	// Give an edge-on disc a pixel of thickness so a blade cannot disappear between samples.
	float const min_area = 0.8f / radius;
	if (std::abs(det) < min_area) {
		float const area = std::copysign(min_area, det);
		float const adjust = (area - det) / std::max(v.X * v.X + v.Y * v.Y, 1.0e-6f);
		u.X += adjust * v.Y;
		u.Y -= adjust * v.X;
		det = area;
	}
	float const inv = 1.0f / det;
	int const rx = int(radius * std::hypot(u.X, v.X) + 1.0f);
	int const ry = int(radius * std::hypot(u.Y, v.Y) + 1.0f);

	Rect clip = Intersect(cliprect, surf->Get_Rect());
	if (!clip.Is_Valid()) return;

	int cx = hub_win_rel.X + cliprect.X;
	int cy = hub_win_rel.Y + cliprect.Y;
	if (cx + rx < clip.X || cx - rx >= clip.X + clip.Width ||
	    cy + ry < clip.Y || cy - ry >= clip.Y + clip.Height) {
		return;
	}

	int x0 = std::max(clip.X, cx - rx);
	int x1 = std::min(clip.X + clip.Width - 1, cx + rx);
	int y0 = std::max(clip.Y, cy - ry);
	int y1 = std::min(clip.Y + clip.Height - 1, cy + ry);
	if (x0 > x1 || y0 > y1) return;

	bool const gpu = Rotor_Fx_On_Gpu(surf);
	static RotorFxRow disc_row;
	static RotorFxRow blade_row;
	void * buffer = NULL;
	int stride = 0;
	if (!gpu) {
		{
			CompositeDirtyKnownLockScope known_lock;
			buffer = surf->Lock();
		}
		if (buffer == NULL) return;
		CompositeDirty_Mark_Surface(surf, Rect(x0, y0, x1 - x0 + 1, y1 - y0 + 1));
		stride = surf->Stride();
	}

	float const two_pi = 6.2831853f;
	float const blade_step = two_pi / float(blades);
	// The Apache tail has two opposed pairs 55 degrees apart.
	float const odd_shift = plane.Tail && blades == 4 ? -35.0f * std::numbers::pi_v<float> / 180.0f : 0.0f;
	float trail = (0.10f + 0.95f * spin) * blade_step * 0.75f;		// Angular length of the blur trail behind each blade.
	float core_alpha = 230.0f * (1.0f - 0.12f * spin);		// ~200-230 at the blade core.
	float trail_alpha = 130.0f * spin;						// ~100-140 trails at speed.
	float disc_alpha = 60.0f * spin;						// ~50-70 blur disc at speed.

	int br = shadow ? 0 : 22, bg = shadow ? 0 : 23, bb = shadow ? 0 : 26;		// Blades.
	int dr = shadow ? 0 : 80, dg = shadow ? 0 : 84, db = shadow ? 0 : 90;		// Blur disc.
	float shadow_scale = shadow ? 0.40f : 1.0f;				// Shadow core ~90.

	for (int py = y0; py <= y1; py++) {
		float const row_y = float(py - cy);
		uint16_t * row = gpu ? NULL : reinterpret_cast<uint16_t *>(static_cast<char *>(buffer) + py * stride);
		if (gpu) {
			disc_row.Begin(x0, x1 - x0 + 1);
			blade_row.Begin(x0, x1 - x0 + 1);
		}
		for (int px = x0; px <= x1; px++) {
			float const dx = float(px - cx);
			float const fx = (v.Y * dx + v.X * row_y) * inv;
			float const fy = (-u.Y * dx - u.X * row_y) * inv;
			float r = std::sqrt(fx * fx + fy * fy);
			if (r > radius + 0.75f) continue;

			float edge = std::clamp(radius + 0.75f - r, 0.0f, 1.0f);
			float rn = r / radius;

			if (r < (plane.Tail ? 0.74f : 2.2f)) {
				int a = int(220.0f * shadow_scale);
				if (gpu) {
					blade_row.Put(px, a);
				} else {
					row[px] = Blend_Rotor_Pixel_Hicolor(row[px], br, bg, bb, a);
				}
				continue;
			}

			float theta = std::atan2(fy, fx);
			float blade = 0.0f;
			for (int k = 0; k < blades; k++) {
				float d = theta - (angle_rad + k * blade_step + (k % 2 ? odd_shift : 0.0f));
				if (plane.Reverse) d = -d;
				d = d - two_pi * std::floor((d + 3.14159265f) / two_pi);	// Wrap to [-pi, pi).

				/*
				**	Blade core: about 2 px wide, anti-aliased (perpendicular distance in the
				**	rotor plane; the vertical axis was doubled so this is roughly in pixels).
				*/
				if (std::abs(d) < 1.5f) {
					float perp = r * std::abs(std::sin(d));
					float core = std::clamp((plane.Tail ? 1.14f : 2.0f) - perp, 0.0f, 1.0f) * core_alpha;
					blade = std::max(blade, core);
				}

				if (d < 0.0f && -d < trail) {
					float t = 1.0f + d / trail;
					blade = std::max(blade, t * t * trail_alpha * (0.55f + 0.45f * rn));
				}
			}

			float disc = disc_alpha;
			if (rn > 0.86f) disc += (rn - 0.86f) / 0.14f * 30.0f * spin;		// Tip path ring.

			if (disc > 1.0f) {
				int const a = int(disc * edge * shadow_scale * ROTOR_DISC_ALPHA_SCALE);
				if (gpu) {
					disc_row.Put(px, a);
				} else {
					row[px] = Blend_Rotor_Pixel_Hicolor(row[px], dr, dg, db, a);
				}
			}
			if (blade > 1.0f) {
				float tip = (rn > 0.9f) ? (1.0f - (rn - 0.9f) * 4.0f) : 1.0f;
				int const a = int(blade * edge * tip * shadow_scale);
				if (gpu) {
					blade_row.Put(px, a);
				} else {
					row[px] = Blend_Rotor_Pixel_Hicolor(row[px], br, bg, bb, a);
				}
			}
		}
		if (gpu) {
			// The disc under the blades, per pixel, as the CPU blends them.
			disc_row.Emit(py, dr, dg, db);
			blade_row.Emit(py, br, bg, bb);
		}
	}

	if (!gpu) {
		surf->Unlock();
	}
}


// These voxel hulls omit the moving blades, so their rotor planes follow the same draw matrix as the masts.
static void Draw_First_War_Rotors(AircraftClass const * craft, Matrix3D const & matrix, Point2D const & origin, Rect const & clip, bool shadow)
{
	Matrix3D view = Get_Isometric_View_Matrix() * matrix;
	bool const flying = craft->HeightAGL > 0 || (craft->Locomotion && craft->Locomotion->Is_Moving());
	float angle = 0;
	float const spin = Main_Rotor_Spin(craft, flying, angle);
	constexpr float DEG = std::numbers::pi_v<float> / 180.0f;
	auto draw = [&](Vector3 const & hub, float radius, int blades, float phase, bool tail = false, bool reverse = false) {
		Vector3 const p = view * hub;
		Point2D const here = origin + Point2D(int(std::lround(p.X)), -int(std::lround(p.Y)));
		RotorPlane const plane{view.Rotate_Vector(Vector3(1, 0, 0)),
			view.Rotate_Vector(tail ? Vector3(0, 0, -1) : Vector3(0, 1, 0)), tail, reverse};
		Draw_Main_Rotor(LogicalSurface, clip, here, radius, phase + (reverse ? -angle : angle), spin, blades, shadow, plane);
	};
	if (craft->Class->IniName == "TRAN") {
		draw(Vector3(15.906f, 0, 12.012f), 23.76f, 3, 50.0f * DEG);
		draw(Vector3(-14.454f, 0, 15.246f), 23.76f, 3, 40.0f * DEG, false, true);
	} else if (craft->Class->IniName == "HIND") {
		draw(Vector3(5.85f, 0, 11.57f), 21.71f, 5, 0.13f);
		draw(Vector3(-21.06f, 1.17f, 11.44f), 4.94f, 3, 0.26f, true);
	} else {
		draw(Vector3(5.88f, 0, 11.16f), 20.8f, 4, 9.0f * DEG);
		draw(Vector3(-20.56f, 2.32f, 8.64f), 4.16f, 4, 62.5f * DEG, true);
	}
}


static AircraftClass const * DrawnLiftOwner = NULL;
static int DrawnLift = 0;


static bool Building_Shown_To_Player(BuildingClass const & b)
{
	bool const full_map = !MainWindow || Debug_Map;
	bool const shrouded = !full_map && Map.Is_Shrouded_Apparent(b.Center_Coord());
	bool const fogged = !full_map && Scen != NULL && Scen->Special.IsFogOfWar && b.IsFogged;
	bool fog_snapshot_drawn = false;
	if (fogged && !shrouded) {
		FOGGED_OBJECT_LIST const * list = Map[b.PositionCell].FoggedObjects;
		if (list != NULL) {
			for (int i = 0; i < list->Count(); i++) {
				FoggedObjectClass const * rec = (*list)[i];
				if (rec != NULL && rec->RTTI == RTTI_BUILDING && rec->CanDraw && rec->Position.As_Cell() == b.PositionCell) {
					fog_snapshot_drawn = true;
					break;
				}
			}
		}
	}
	bool const cloak_hidden = !full_map && !fogged && b.Visual_Character() == VISUAL_HIDDEN;
	return AirClear::Structure_Visible(full_map, shrouded, fogged, fog_snapshot_drawn, cloak_hidden);
}


/// <summary>
/// The lift and depth an airborne aircraft is drawn with over the structures around it (airclear.h). Render only:
/// reads positions and art, writes nothing.
/// </summary>
static AirClear::Pass Air_Clear_Pass(AircraftClass const & air)
{
	AirClear::Pass pass;
	Coord const pos = RenderInterp::Drawn_Place(air);
	int const agl = air.HeightAGL + (pos.Z - air.PositionCoord.Z);
	int const agl_px = TacticalMap->Z_Lepton_To_Pixel(std::max(agl, 0));
	bool const has_susp = Suspension::Has_Any();
	if (air.IsInLimbo || agl_px < AirClear::MIN_HEIGHT_PX || (Buildings.Count() == 0 && !has_susp) || Viewdiag_Air_Clear_Off()) {
		return pass;
	}
	int const fl_px = TacticalMap->Z_Lepton_To_Pixel(air.Class->Flight_Level());
	int const air_px = TacticalMap->Z_Lepton_To_Pixel(std::max((int)pos.Z, 0));
	int const reach = 20 * CELL_LEPTON_W;

	struct Near { BuildingClass * B; Point2D At; Rect Art; int TopPx; };
	static std::vector<Near> nears;
	nears.clear();
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass * b = Buildings[index];
		if (b == NULL || b->IsInLimbo || !b->IsDown || b->Class->IsInvisibleInGame) {
			continue;
		}
		Coord const corner = b->Render_Coord();
		if (std::abs((int)corner.X - (int)pos.X) > reach || std::abs((int)corner.Y - (int)pos.Y) > reach) {
			continue;
		}
		if (!Building_Shown_To_Player(*b)) {
			continue;
		}
		Rect const art = b->Class->Get_Draw_Rect();
		if (!art.Is_Valid()) {
			continue;
		}
		Near n;
		n.B = b;
		n.At = TacticalMap->Coord_To_Pixel_Absolute(corner);
		n.Art = art;
		n.TopPx = TacticalMap->Z_Lepton_To_Pixel(std::max((int)corner.Z, 0)) - art.Y;
		nears.push_back(n);

		int const x0 = corner.X;
		int const y0 = corner.Y;
		int const dist = AirClear::Footprint_Distance(pos.X, pos.Y, x0, y0, x0 + b->Class->Width() * CELL_LEPTON_W, y0 + b->Class->Height() * CELL_LEPTON_H);
		pass.Lift = std::max(pass.Lift, AirClear::Lift_For(air_px, agl_px, fl_px, n.TopPx, dist));
	}

	if (has_susp) {
		Suspension::Query_Air_Lift(pos, air_px, agl_px, fl_px, pass.Lift);
	}

	Point2D const ref = TacticalMap->Coord_To_Pixel_Absolute(pos) - Point2D(0, pass.Lift);
	int const box_l = ref.X - AirClear::BOX_HALF_W;
	int const box_r = ref.X + AirClear::BOX_HALF_W;
	int const box_t = ref.Y - AirClear::BOX_UP;
	int const box_b = ref.Y + AirClear::BOX_DOWN;
	int guard = INT_MIN;
	bool const fog_snapshot_bias = MainWindow && !Debug_Map && Scen != NULL && Scen->Special.IsFogOfWar;
	for (Near const & n : nears) {
		int const art_l = n.At.X + n.Art.X;
		int const art_t = n.At.Y + n.Art.Y;
		int const art_b = art_t + n.Art.Height;
		if (!AirClear::Boxes_Overlap(box_l, box_t, box_r, box_b, art_l, art_t, art_l + n.Art.Width, art_b)) {
			continue;
		}
		Coord const corner = n.B->Render_Coord();
		int const air_xy = (int)pos.X + (int)pos.Y;
		int const front_xy = (int)corner.X + (int)corner.Y + n.B->Class->Width() * CELL_LEPTON_W + n.B->Class->Height() * CELL_LEPTON_H;
		int const zadjust = HdPictures::Body_ZAdjust(*n.B->Class, static_cast<ShapeSet const *>(n.B->Get_Image_Data())) - TacticalMap->Z_Lepton_To_Pixel(n.B->Height) - ((fog_snapshot_bias && n.B->IsFogged) ? 2 : 0);
		Coord const front(corner.X + n.B->Class->Width() * CELL_LEPTON_W, corner.Y + n.B->Class->Height() * CELL_LEPTON_H, corner.Z);
		int const front_row = TacticalMap->Coord_To_Pixel_Absolute(front).Y;
		if (!AirClear::Must_Win(air_px + pass.Lift, n.TopPx, air_xy, front_xy)) {
			if (air_xy < (int)corner.X + (int)corner.Y) {
				guard = std::max(guard, AirClear::Guard_For(ref.Y, art_b, zadjust));
			}
			continue;
		}
		int const nearness = AirClear::Structure_Nearness(art_b, front_row, zadjust, std::max(box_t, art_t));
		pass.Clamp = std::min(pass.Clamp, AirClear::Clamp_For(ref.Y, nearness));
	}
	if (has_susp) {
		Suspension::Query_Air_Clamp(pos, air_px, pass.Lift, pass.Clamp, guard, ref, box_l, box_t, box_r, box_b);
	}
	if (pass.Clamp != INT_MAX) {
		pass.Clamp = std::max(pass.Clamp, guard);
	}

	if (Viewdiag_Air_Trace() && (pass.Lift > 0 || pass.Clamp != INT_MAX)) {
		DebugString("[AIRCLEAR] f=%d id=%d %s agl=%d lift=%d clamp=%d cell=%d,%d\n", (int)Frame, (int)air.ID, air.Class->IniName.c_str(),
			agl, pass.Lift, pass.Clamp == INT_MAX ? 0 : pass.Clamp, (int)pos.As_Cell().X, (int)pos.As_Cell().Y);
	}
	return pass;
}


/// <summary>
/// The lift the aircraft was last drawn with (airclear.h), so that its selection box and bars follow the body.
/// </summary>
int AircraftClass::Drawn_Lift(void) const
{
	return(DrawnLiftOwner == this ? DrawnLift : 0);
}


/// <summary>
/// The lift the aircraft would be drawn with now, for what follows it while it is out of view.
/// </summary>
int AircraftClass::Clear_Lift(void) const
{
	return(Air_Clear_Pass(*this).Lift);
}


// Where the shadow of the carrier being drawn lies, for the load it draws.
static struct
{
	UnitClass const * Load = NULL;
	Point2D Pixel = Point2D(0, 0);
	float RestX = 0.0f;
	float RestY = 0.0f;
} _LoadShadow;


/// <summary>
/// Fetches where the shadow of a vehicle under a Carryall lies: where the carrier's does.
/// </summary>
/// <returns>bool; Is the carrier being drawn?</returns>
bool AircraftClass::Load_Shadow(UnitClass const & load, Point2D & pixel, float & rest_x, float & rest_y)
{
	if (_LoadShadow.Load != &load) {
		return(false);
	}
	pixel = _LoadShadow.Pixel;
	rest_x = _LoadShadow.RestX;
	rest_y = _LoadShadow.RestY;
	return(true);
}


void AircraftClass::Clear_Drawn_Lift(void)
{
	DrawnLiftOwner = NULL;
	DrawnLift = 0;
}


/***********************************************************************************************
 * AircraftClass::Draw_It -- Renders an aircraft object at the location specified.             *
 *                                                                                             *
 *    This routine is used to display the aircraft object at the coordinates specified.        *
 *    The tactical map display uses this routine for all aircraft rendering.                   *
 *                                                                                             *
 * INPUT:   x,y      -- The coordinates to render the aircraft at.                             *
 *                                                                                             *
 *          window   -- The window that the coordinates are based upon.                        *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/26/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void AircraftClass::Draw_It(Point2D const & xpoint, Rect const & cliprect) const
{
	DrawnLiftOwner = NULL;
	if (!Debug_Map && MainWindow && Scen->Special.IsFogOfWar) {
		Coord headto = (Coord)Locomotion->Head_To_Coord();
		headto.Z = PositionCoord.Z;
		if (Map.Is_Fogged_Apparent(headto) && Map.Is_Fogged_Apparent(PositionCoord) && !House->Is_Player_Control()) {
			return;
		}
	}

	if (Visual_Character() == VISUAL_HIDDEN) {
		return;
	}

	Point2D point = xpoint;
	Point2D const sunk = Locomotion->Draw_Point();
	point += sunk;

	// Models take the part of a pixel this leaves out.
	float const rest = RenderInterp::DrawRestY;
	FlyLocomotionClass const * const flying = dynamic_cast<FlyLocomotionClass const *>(Locomotion.GetInterfacePtr());
	float down = 0.0f;
	if (flying != NULL && flying->Drawn_Down(down)) {
		RenderInterp::Sink_Draw_Rest(down - static_cast<float>(sunk.Y));
	}

	// Over structures: drawn higher over a tall one and in front of every one it clears (airclear.h).
	AirClear::Pass const clear = Air_Clear_Pass(*this);
	point.Y -= clear.Lift;
	DrawnLiftOwner = this;
	DrawnLift = clear.Lift;

	// Its shadow lies on the ground, or the bridge, under the place it is drawn at.
	Coord coord = RenderInterp::Drawn_Place(*this);
	coord.Z = Map.Get_Height_GL(coord);
	CellClass * cellptr = &Map[coord];
	int const deck_lepton_h = cellptr->IsUnderBridge ? cellptr->Bridge_Height_Leptons(coord) : 0;
	bool const single_cell_rail_deck = cellptr->Is_Overlay_Elevated_Rail();
	bool const on_deck = deck_lepton_h > 0
		&& !((IsOnBridge || HeightAGL < deck_lepton_h) && (!IsOnBridge || HeightAGL < 0))
		&& cellptr->IsUnderBridge
		&& (single_cell_rail_deck
			|| (cellptr->IsBridgeEastWest && cellptr->Adjacent_Cell(FACING_N).IsUnderBridge)
			|| (!cellptr->IsBridgeEastWest && cellptr->Adjacent_Cell(FACING_W).IsUnderBridge));
	if (on_deck) {
		coord.Z += deck_lepton_h;
	}
	float shadow_rest_x = 0.0f;
	float shadow_rest_y = 0.0f;
	Point2D shadow = RenderInterp::Pixel_Under(*this, coord, shadow_rest_x, shadow_rest_y);

	if (UnitClass * toted = Toted_Vehicle()) {
		AirClear::Scope scope(clear);
		_LoadShadow = { toted, shadow, shadow_rest_x, shadow_rest_y };
		// A load without a model hangs lower than its depth says (UnitClass::Draw_It), which puts it before the carrier's jets: among the fliers it has its own place.
		GpuSprite_Set_Air_Cover(true, point.Y + int(GpuMeshPose::STACK_DROP), Get_Z_Adjust(), int(GpuMeshPose::STACK_DROP * 4.0f / 3.0f + 0.5f));
		toted->Draw_It(point, cliprect);
		GpuSprite_Set_Air_Cover(false);
		_LoadShadow = {};
	}

	if (Class->IsVoxel && (Class->Voxel.VoxLib != NULL || Vehicle3D::Has_Candidate(*Class))) {
		/*
		**	Single main rotor helicopters (Harpy): replace the static baked rotor of the voxel
		**	with a spinning procedural one. The one-time analysis strips the baked blades from
		**	the voxel before anything below renders or caches it.
		*/
		bool const first_war = Rulesets::Is_Definitive() && Class->IsRotorEquipped && !Class->IsHTOL
			&& (Class->IniName == "HELI" || Class->IniName == "HIND" || Class->IniName == "TRAN");
		bool main_rotor = !first_war && Is_Rotorcraft() && Is_Single_Main_Rotor_Type(Class);
		if (main_rotor) {
			Main_Rotor_Rig(Class);
		}

		shadow += Locomotion->Shadow_Point();

		int key = 0;

		// The shadow is drawn with the aircraft at ground or bridge level. The place is written
		// straight to the coordinate, since the HeightAGL setter takes the aircraft off the map
		// and puts it back, and a draw must not change the map.
		AircraftClass & self = const_cast<AircraftClass &>(*this);
		Coord const flying = Position;
		self.Position = coord;
		if (IsOnBridge) {
			self.Position.Z += BRIDGE_LEPTON_HEIGHT;
		}

		/// Render-only smooth rotation of the body and its shadow for this draw (voxel.h).
		VoxelFacing::Scope smooth_facing(this);

		/*
		**	Special manual shadow draw code.
		*/
		Matrix3D matrix;
		matrix = Locomotion->Shadow_Matrix(&key);
		// The 3D model of the voxel (vehicle3d.h), where there is one, casts its own shadow in the same place.
		Vehicle3D::Placement place;
		place.Model = Vehicle3D::Look(*this, Class->Graphic_Name());
		bool as_model = Vehicle3D::Takes_Over(*this, place.Model);
		if (as_model) {
			place.Shadow = matrix;
			place.CastShadow = Cloak == UNCLOAKED && Locomotion != NULL && Locomotion->Is_To_Have_Shadow() == (boolean)true;
			place.OverDeck = on_deck;
			place.ShadowPoint = shadow + Point2D(Locomotion->Shadow_Point());
			place.ShadowLaid = true;
			place.ShadowRestX = shadow_rest_x;
			place.ShadowRestY = shadow_rest_y;
			place.ShadowZAdjust = Get_Z_Adjust();
		} else if (Class->Voxel.VoxLib != NULL) {
			Draw_Voxel_Shadow(Class->Voxel, 0, key, &Class->ShadowVoxelIndex, cliprect, shadow, Get_Isometric_View_Matrix() * matrix, true);
		}

		self.Position = flying;

		/*
		**	Ground shadow of the procedural main rotor (the baked blades' shadow went with them). A model with a rotor of its own casts that one's.
		*/
		if (first_war && Cloak == UNCLOAKED && !(as_model && Vehicle3D::Has_Fans(place.Model)) && Locomotion->Is_To_Have_Shadow()) {
			Draw_First_War_Rotors(this, matrix, shadow + Point2D(Locomotion->Shadow_Point()), cliprect, true);
		} else if (main_rotor && Cloak == UNCLOAKED && !(as_model && Vehicle3D::Has_Fans(place.Model))) {
			MainRotorRigStruct const & rig = Main_Rotor_Rig(Class);
			bool in_flight = (HeightAGL > 0) || (Locomotion != NULL && Locomotion->Is_Moving());
			float angle_rad = 0.0f;
			float spin = Main_Rotor_Spin(this, in_flight, angle_rad);
			Draw_Main_Rotor(LogicalSurface, cliprect, shadow, rig.RadiusPx, angle_rad, spin, MAIN_ROTOR_BLADES, true);
		}

		TacticalMap->Add_To_Selectables((AircraftClass *)this, point);

		int brightness;
		if (IonStormClass::Is_Ion_Storm_Active()) {
			brightness = Scen->IonLevelLight;
		} else {
			brightness = Scen->LevelLight;
		}

		brightness *= (HeightAGL / (2 * LEVEL_LEPTON_H));
		int newbrightness = brightness + Map[coord].Display_Object_Brightness() + Rule->ExtraAircraftLight;

		/*
		**	Actually draw the root body of the unit.
		*/
		key = -1;
		matrix = Locomotion->Draw_Matrix(&key);
		if (Strength == 0 && HeightAGL > 0 && Options.VehicleDestruction && !IsInLimbo) {
			key = -1; // The bank and dive change continuously even at a fixed heading.
			CollapseFX::Update_Aircraft_Crash(*this, RenderInterp::Drawn_Place(*this), matrix);
		}
		// GPU world view: a Horde Defence raider's contaminated look (spritefx.cpp).
		bool const horde_fx = Horde::Is_Horde(House) && SpriteFx_Tag_Horde(*this);
		AirClear::Scope scope(clear);
		if (as_model) {
			place.DrawPoint = point;
			place.Clip = cliprect;
			place.Brightness = newbrightness;
			place.Hull = matrix;
			as_model = Vehicle3D::Draw(*this, place);
		}
		// Its image also covers what comes out of it (gpusprite.h): the voxel stands about the locomotor's own draw point once more (FootClass::Draw_Voxel).
		Point2D const drawn = as_model ? point : point + Locomotion->Draw_Point();
		GpuSprite_Set_Air_Cover(!as_model, drawn.Y, Get_Z_Adjust());
		// 3D fliers emit their own water mirror in GpuMesh_Submit_Mirror (e.Inst.Flies).
		if (!as_model && Class->Voxel.VoxLib != NULL) {
			Draw_Voxel(Class->Voxel, 0, key, &Class->VoxelIndex, cliprect, point, Get_Isometric_View_Matrix() * matrix, newbrightness, SHAPE_NORMAL);
		}
		GpuSprite_Set_Air_Cover(false);
		ShaderFX::Note_Aircraft(*this, matrix, drawn, Get_Z_Adjust(), clear.Lift, as_model);
		SpriteFx_Clear(horde_fx);

		// A model with fans of its own turns them itself.
		if (Is_Rotorcraft() && !(as_model && Vehicle3D::Has_Fans(place.Model))) {
			if (first_war) {
				if (Visual_Character() != VISUAL_HIDDEN) {
					Draw_First_War_Rotors(this, matrix, drawn, cliprect, false);
				}
			} else {
				Draw_Rotors(point, cliprect);
			}
		}
	}

	RenderInterp::DrawRestY = rest;

	/*
	**	This draws any overlay graphics on the aircraft.
	*/
	BASECLASS::Draw_It(xpoint, cliprect);
}


static bool Contains_Ignore_Case(char const * haystack, char const * needle)
{
	if (haystack == NULL || needle == NULL || *needle == '\0') return false;
	for (char const * h = haystack; *h != '\0'; ++h) {
		char const * p = h;
		char const * n = needle;
		while (*p != '\0' && *n != '\0' &&
		       std::tolower(static_cast<unsigned char>(*p)) == std::tolower(static_cast<unsigned char>(*n))) {
			++p;
			++n;
		}
		if (*n == '\0') return true;
	}
	return false;
}


static inline uint16_t Blend_Rotor_Pixel_Hicolor(uint16_t dst_pixel, int src_r, int src_g, int src_b, int alpha_256)
{
	if (alpha_256 <= 0) return dst_pixel;
	if (alpha_256 >= 256) return static_cast<uint16_t>(DSurface::Build_Hicolor_Pixel(src_r, src_g, src_b));
	int dr = ((dst_pixel >> DSurface::RedRight) << DSurface::RedLeft) & 0xFF;
	int dg = ((dst_pixel >> DSurface::GreenRight) << DSurface::GreenLeft) & 0xFF;
	int db = ((dst_pixel >> DSurface::BlueRight) << DSurface::BlueLeft) & 0xFF;
	int inv = 256 - alpha_256;
	int nr = (dr * inv + src_r * alpha_256) >> 8;
	int ng = (dg * inv + src_g * alpha_256) >> 8;
	int nb = (db * inv + src_b * alpha_256) >> 8;
	return static_cast<uint16_t>(DSurface::Build_Hicolor_Pixel(nr, ng, nb));
}


static void Draw_Rotor_Blur_Disc(
	Surface * surf, Rect const & cliprect, Point2D const & hub_win_rel,
	int rx, int ry, float base_angle_rad, int blade_count, bool ducted_fan)
{
	if (surf == NULL || surf->Bytes_Per_Pixel() != 2 || rx <= 2 || ry <= 1) return;

	Rect clip = Intersect(cliprect, surf->Get_Rect());
	if (!clip.Is_Valid()) return;

	int cx = hub_win_rel.X + cliprect.X;
	int cy = hub_win_rel.Y + cliprect.Y;
	if (cx + rx < clip.X || cx - rx >= clip.X + clip.Width ||
	    cy + ry < clip.Y || cy - ry >= clip.Y + clip.Height) {
		return;
	}

	bool const gpu = Rotor_Fx_On_Gpu(surf);	// GPU world view: the WORLD effect list (RotorFxRow).
	static RotorFxRow disc_row;
	void * buffer = NULL;
	if (!gpu) {
		CompositeDirtyKnownLockScope known_lock;
		buffer = surf->Lock();
		if (buffer == NULL) return;
	}

	int stride = gpu ? 0 : surf->Stride();
	int x0 = std::max(clip.X, cx - rx);
	int x1 = std::min(clip.X + clip.Width - 1, cx + rx);
	int y0 = std::max(clip.Y, cy - ry);
	int y1 = std::min(clip.Y + clip.Height - 1, cy + ry);
	if (!gpu && x0 <= x1 && y0 <= y1) {
		CompositeDirty_Mark_Surface(surf, Rect(x0, y0, x1 - x0 + 1, y1 - y0 + 1));
	}

	float inv_rx = 1.0f / static_cast<float>(rx);
	float inv_ry = 1.0f / static_cast<float>(ry);

	int disc_r = ducted_fan ? 175 : 192;
	int disc_g = ducted_fan ? 198 : 206;
	int disc_b = ducted_fan ? 222 : 220;

	for (int py = y0; py <= y1; py++) {
		float ny = static_cast<float>(py - cy) * inv_ry;
		float ny2 = ny * ny;
		if (ny2 > 1.0f) continue;

		uint16_t * row = gpu ? NULL : reinterpret_cast<uint16_t *>(static_cast<char *>(buffer) + py * stride);
		if (gpu) {
			disc_row.Begin(x0, x1 - x0 + 1);
		}
		for (int px = x0; px <= x1; px++) {
			float nx = static_cast<float>(px - cx) * inv_rx;
			float r2 = nx * nx + ny2;
			if (r2 > 1.0f) continue;

			float r_norm = std::sqrt(r2);
			int alpha = ducted_fan ? 26 : 32;

			// Subtle outer tip-path highlight ring
			if (r_norm > 0.84f) {
				float rim = (r_norm - 0.84f) / 0.16f;
				alpha += static_cast<int>(rim * (ducted_fan ? 46.0f : 38.0f));
			}

			// Swept motion-blurred spinning rotor blades
			if (r_norm > 0.12f) {
				float theta = std::atan2(ny, nx);
				float sector = std::sin(static_cast<float>(blade_count) * 0.5f * (theta - base_angle_rad));
				float closeness = 1.0f - std::abs(sector);
				if (closeness > 0.62f) {
					float sweep = (closeness - 0.62f) / 0.38f;
					alpha += static_cast<int>(sweep * sweep * (ducted_fan ? 54.0f : 68.0f) * (1.0f - 0.25f * r_norm));
				}
			} else {
				// Rotor mast hub cap
				alpha = 96;
			}

			alpha = static_cast<int>(std::min(alpha, 140) * ROTOR_DISC_ALPHA_SCALE);
			if (alpha > 2) {
				if (gpu) {
					disc_row.Put(px, alpha);
				} else {
					row[px] = Blend_Rotor_Pixel_Hicolor(row[px], disc_r, disc_g, disc_b, alpha);
				}
			}
		}
		if (gpu) {
			disc_row.Emit(py, disc_r, disc_g, disc_b);
		}
	}

	if (!gpu) {
		surf->Unlock();
	}
}


/***********************************************************************************************
 * AircraftClass::Is_Rotorcraft -- Tests if the aircraft has rotor blades or VTOL propulsion.  *
 *                                                                                             *
 *    Examines type settings, HeapID, and graphic names to identify Harpy, Orca, Carryall,     *
 *    and other rotor/VTOL-equipped aircraft.                                                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Is this aircraft a rotorcraft or VTOL vehicle?                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *=============================================================================================*/
bool AircraftClass::Is_Rotorcraft(void) const
{
	if (Class == NULL || Class->IsHTOL) return false;
	if (Class->IsRotorEquipped || Class->IsCarryall) return true;
	if (Class->HeapID == AIRCRAFT_APACHE || Class->HeapID == AIRCRAFT_ORCA ||
		Class->HeapID == AIRCRAFT_ORCAB || Class->HeapID == AIRCRAFT_ORCATRAN ||
		Class->HeapID == AIRCRAFT_TRNSPORT) {
		return true;
	}
	char const * name = Class->Graphic_Name();
	if (name != NULL) {
		if (Contains_Ignore_Case(name, "ORCA") || Contains_Ignore_Case(name, "HARPY") ||
		    Contains_Ignore_Case(name, "APACHE") || Contains_Ignore_Case(name, "CARRY") ||
		    Contains_Ignore_Case(name, "TRNS")) {
			return true;
		}
	}
	if (Contains_Ignore_Case(Class->IniName, "ORCA") || Contains_Ignore_Case(Class->IniName, "APACHE") ||
	    Contains_Ignore_Case(Class->IniName, "CARRY") || Contains_Ignore_Case(Class->IniName, "TRNS")) {
		return true;
	}
	return false;
}


/***********************************************************************************************
 * AircraftClass::Draw_Rotors -- Draw rotor blades and blur effects on the aircraft.           *
 *                                                                                             *
 *    Renders spinning rotor blur animations / subframe rotor disc effects when flying,        *
 *    hovering, or taking off/landing, or slow idling blades when on the ground.               *
 *                                                                                             *
 * INPUT:   xy        -- Pixel coordinates of the aircraft root.                               *
 *          cliprect  -- Clipping rectangle.                                                   *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/26/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void AircraftClass::Draw_Rotors(Point2D const & xy, Rect const & cliprect) const
{
	if (!Is_Rotorcraft()) return;
	if (LogicalSurface == NULL) return;

	/*
	**	Single main rotor helicopters (Harpy) get the procedural spinning rotor,
	**	since their static baked blades were removed from the voxel.
	*/
	if (Is_Single_Main_Rotor_Type(Class)) {
		if (Visual_Character() == VISUAL_HIDDEN) return;
		MainRotorRigStruct const & rig = Main_Rotor_Rig(Class);
		bool rotor_in_flight = (HeightAGL > 0) || (Locomotion != NULL && Locomotion->Is_Moving());
		float angle_rad = 0.0f;
		float spin = Main_Rotor_Spin(this, rotor_in_flight, angle_rad);
		Draw_Main_Rotor(LogicalSurface, cliprect, xy + Point2D(0, -rig.HubHeightPx), rig.RadiusPx, angle_rad, spin, MAIN_ROTOR_BLADES, false);
		return;
	}

	ShapeFlags_Type flags = ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL);
	int shapenum;

	bool in_flight = (HeightAGL > 0) || (Locomotion != NULL && Locomotion->Is_Moving());

	/*
	**	The rotor shape number depends on whether the helicopter is idling
	**	or not. A landed helicopter uses slow moving "idling" blades.
	*/
	if (!in_flight) {
		shapenum = (Fetch_Stage() % 8) + 4;
	} else {
		shapenum = (Frame * 2 + Fetch_Stage()) % 4;
		flags = ShapeFlags_Type(flags | SHAPE_PREDATOR);
	}

	char const * gname = Class->Graphic_Name();
	bool is_dual_rotor = (Class->HeapID == AIRCRAFT_ORCATRAN || Class->HeapID == AIRCRAFT_TRNSPORT ||
	                      Class->IsCarryall || Contains_Ignore_Case(gname, "CARRY") || Contains_Ignore_Case(gname, "ORCATRAN"));

	// The Orca Transport and the Carryall are four-turbine craft: no rotor shapes or discs (their
	// duct glows are ShaderFX lift jets on the GPU view).
	if (is_dual_rotor) return;

	DirType body_dir = SecondaryFacing.Current();
	Dir256 facing = body_dir.As_Dir256();

	bool is_orca = (Class->HeapID == AIRCRAFT_ORCA || Class->HeapID == AIRCRAFT_ORCAB ||
	                (Contains_Ignore_Case(gname, "ORCA") && !Class->IsRotorEquipped));

	int rotor_count = 1;
	Point2D hubs[2];
	int disc_rad_x = 24;
	int disc_rad_y = 12;

	Point2D base_px(0, 0);
	bool have_map = (TacticalMap != NULL);
	if (have_map) {
		TacticalMap->Coord_To_Pixel(PositionCoord, base_px);
	}

	if (is_orca) {
		rotor_count = 2;
		disc_rad_x = 11;
		disc_rad_y = 6;
		if (have_map) {
			DirType port_dir(static_cast<Dir256>((static_cast<int>(facing) + 192) & 0xFF));
			DirType stbd_dir(static_cast<Dir256>((static_cast<int>(facing) + 64) & 0xFF));
			Coord port_c = Move_Coord(PositionCoord, port_dir, 72);
			Coord stbd_c = Move_Coord(PositionCoord, stbd_dir, 72);
			Point2D port_px, stbd_px;
			TacticalMap->Coord_To_Pixel(port_c, port_px);
			TacticalMap->Coord_To_Pixel(stbd_c, stbd_px);
			hubs[0] = xy + (port_px - base_px) + Point2D(0, -5);
			hubs[1] = xy + (stbd_px - base_px) + Point2D(0, -5);
		} else {
			hubs[0] = xy + Point2D(-12, -5);
			hubs[1] = xy + Point2D(12, -5);
		}
	} else {
		rotor_count = 1;
		disc_rad_x = 24;
		disc_rad_y = 12;
		hubs[0] = xy + Point2D(0, -8);
	}

	for (int r = 0; r < rotor_count; r++) {
		Point2D hub = hubs[r];

		if (!is_orca && AircraftTypeClass::RRotorData != NULL && AnimDrawer != NULL) {
			ShapeSet const * rdata = (ShapeSet const *)AircraftTypeClass::RRotorData;
			Draw_Shape(*LogicalSurface, *AnimDrawer, rdata, shapenum, hub, cliprect, flags, NULL, Get_Z_Adjust() - 2);

			if (in_flight) {
				Draw_Shape(*LogicalSurface, *AnimDrawer, rdata, (shapenum + 1) % 4, hub, cliprect,
					ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_TRANSLUCENT50), NULL, Get_Z_Adjust() - 2);
				Draw_Shape(*LogicalSurface, *AnimDrawer, rdata, (shapenum + 2) % 4, hub, cliprect,
					ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_TRANSLUCENT25), NULL, Get_Z_Adjust() - 2);
			}
		}

		// GPU world view: the Orca fan discs are replaced by the shader jets (shaderfx.h).
		if (in_flight && !(is_orca && Rotor_Fx_On_Gpu(LogicalSurface) && ShaderFX::Replaces_Orca_Fans(*this))) {
			float spin_sign = (r == 1) ? -1.0f : 1.0f;
			float angle_rad = spin_sign * (static_cast<float>((Frame * 47 + Fetch_ID() * 19 + r * 67) % 360) * 3.14159265f / 180.0f);
			Draw_Rotor_Blur_Disc(LogicalSurface, cliprect, hub, disc_rad_x, disc_rad_y, angle_rad, is_orca ? 3 : 4, is_orca);
		}
	}
}


/***********************************************************************************************
 * AircraftClass::Process_Rotor_Wash -- Spawns dynamic rotor wash effects on the terrain.      *
 *                                                                                             *
 *    Generates water ripple spray over water or concentric circular dust/debris puffs         *
 *    over dirt/sand terrain directly beneath hovering or low-flying rotorcraft.               *
 *    Uses 100% deterministic non-sync visual emitters to preserve multiplayer lockstep.       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *=============================================================================================*/
void AircraftClass::Process_Rotor_Wash(void)
{
	if (!Is_Rotorcraft()) return;
	if (!IsActive || IsInLimbo) return;
	/*
	**	Downwash only reaches the ground near take-off and landing. The old 8 level ceiling
	**	(832 leptons) sat above the 600 lepton cruise height, so every Orca threw dust rings
	**	under itself for the whole flight, which read as an oversized effect radius.
	*/
	if (HeightAGL <= 0 || HeightAGL > 3 * LEVEL_LEPTON_H) return;

	if (((Frame + Fetch_ID()) % 4) != 0) return;

	Coord ground_coord = PositionCoord;
	int ground_z = Map.Get_Height_GL(PositionCoord);
	Cell cell = ground_coord.As_Cell();
	if (!Map.In_Radar(cell)) return;

	CellClass const * cellptr = &Map[cell];
	int const deck_h = cellptr->IsUnderBridge ? cellptr->Bridge_Height_Leptons(PositionCoord) : 0;
	bool on_bridge = deck_h > 0 && (PositionCoord.Z >= ground_z + deck_h);
	ground_coord.Z = on_bridge ? (ground_z + deck_h) : ground_z;

	int max_wash_alt = 3 * LEVEL_LEPTON_H;
	int strength_pct = 100 - ((HeightAGL * 65) / max_wash_alt);
	if (Class->IsCarryall || Class->HeapID == AIRCRAFT_ORCATRAN || Class->HeapID == AIRCRAFT_TRNSPORT) {
		strength_pct += 20;
	}
	strength_pct = std::clamp(strength_pct, 25, 125);
	strength_pct = std::max(1, (strength_pct * 65 + 50) / 100);

	bool over_water = !on_bridge && (cellptr->Land_Type() == LAND_WATER);
	Spawn_Rotor_Wash(ground_coord, over_water, strength_pct);
}


/***********************************************************************************************
 * AircraftClass::Mission_Hunt -- Maintains hunt AI for the aircraft.                          *
 *                                                                                             *
 *    Hunt AI consists of finding a target and attacking it. If there is no target assigned    *
 *    and this unit doesn't automatically hunt for more targets, then it will change           *
 *    mission to a more passive (land and await further orders) type.                          *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of ticks before calling this routine again.                *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/26/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
int AircraftClass::Do_MISSION_HUNT(void)
{
	if (!Ammo) {
		if (Team) Team->Remove(this);
		Enter_Idle_Mode();
	} else {
		if (TarCom == NULL) {
			if (Session.Type != GAME_NORMAL) {
				Assign_Target(Greatest_Threat(THREAT_TIBERIUM, PositionCoord, false));
			}
			if (TarCom == NULL) {
				Assign_Target(Greatest_Threat(THREAT_NORMAL, PositionCoord, false));
			}
			if (TarCom == NULL) {
				Enter_Idle_Mode();
				return(1);
			}
		}

		Assign_Mission(MISSION_ATTACK);
		return(1);
	}
	return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
}


// Under the Definitive rules a target hidden from this house is dropped; the original drops only a cloaked one it does not sense.
static inline bool Drop_Target_By_Visibility(void) { return(Rulesets::Is_Definitive()); }


/***********************************************************************************************
 * AircraftClass::AI -- Processes the normal non-graphic AI for the aircraft.                  *
 *                                                                                             *
 *    This handles the non-graphic AI processing for the aircraft. This usually entails        *
 *    maintenance and other AI functions.                                                      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/26/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void AircraftClass::AI(void)
{
	if (SpawnOwner != NULL) {
		if (!SpawnOwner->IsActive || SpawnOwner->IsInLimbo) {
			SpawnOwner = NULL;
			if (!IsKamikaze) {
				if (Strength > 0) {
					int dmg = Strength;
					Take_Damage(dmg, 0, Rule->C4Warhead, NULL, true);
				}
				return;
			}
		} else if (!IsKamikaze && TarCom == NULL && CurrentMission == MISSION_MOVE && NavCom != SpawnOwner) {
			Assign_Destination(SpawnOwner);
		}
	}

	if ((Mission == MISSION_SLEEP || CurrentMission == MISSION_SLEEP) &&
		MissionQueue == MISSION_NONE &&
		(HeightAGL > 0 || (Class->IsHTOL && !In_Radio_Contact() && !IsTethered))) {
		Assign_Mission(MISSION_GUARD);
	}

	if (CurrentMission != MISSION_ATTACK) {
		IsLockedStraight = false;
	}

	if (TarCom != NULL) {

		/*
		**	Airborne targets are dropped unless this aircraft carries an anti-aircraft capable
		**	weapon (air-to-air combat: Orca Fighter, Harpy).
		*/
		if (TarCom->In_Air() && !Can_Engage_Air() && !(Rule->AircraftGiveUpFrames > 0 && Secondary_Engages_Air())) {
			Assign_Target(NULL);
		} else if (Rule->AircraftGiveUpFrames > 0) {
			if (!Is_Target_Unfirable()) {
				CantFireFrames = 0;
			} else if (++CantFireFrames >= Rule->AircraftGiveUpFrames) {
				AbstractClass * lost = TarCom;
				Assign_Target(NULL);
				bool const support = SuperClass::Is_Support_Loaner(this);
				if (support) {
					ArchiveTarget = NULL;	// It leaves instead of taking up the area again.
				}

				// Computer aircraft look for something else to hit; a human's aircraft returns to base and a support power's leaves.
				if (!support && !House->Is_Human_Player() && CurrentMission == MISSION_ATTACK && Ammo != 0) {
					AbstractClass * threat = Greatest_Threat(THREAT_NORMAL, PositionCoord, false);
					if (threat != NULL && threat != lost && (Weapon_Can_Hit(threat, 0) || Weapon_Can_Hit(threat, 1))) {
						Assign_Target(threat);
					}
				}
			}
		} else if (!Drop_Target_By_Visibility()) {
			if (TarCom->Is_Techno() && !House->Is_Ally(TarCom) && ((TechnoClass*)TarCom)->Cloak == CLOAKED && !((TechnoClass*)TarCom)->Is_Sensed_By_House(House)) {
				Assign_Target(NULL);
			}
		} else if (TarCom->Is_Techno() && !House->Is_Ally(TarCom) && ((TechnoClass*)TarCom)->Visual_Character(true, House) == VISUAL_HIDDEN) {
			Assign_Target(NULL);
		}
	}
	if (TarCom == NULL) {
		CantFireFrames = 0;
		ActiveWeapon = 0;
	}

	if (WaterHoverTicks > 0) {
		WaterHoverTicks = HoverHold::Water_Tick(WaterHoverTicks, CurrentMission == MISSION_MOVE, HeightAGL >= LEVEL_LEPTON_H);
		if (WaterHoverTicks == 0) {
			DebugString("[HOVER] frame=%d %s #%d water hover ends agl=%d ammo=%d\n", (int)Frame, Class->Name(), Fetch_ID(), HeightAGL, Ammo);
		}
	}

	/*
	**	Perform any base class AI processing. If during this process, the aircraft was
	**	destroyed, then detect this and bail from this AI routine early.
	*/
	BASECLASS::AI();
	if (!IsActive) {
		return;
	}

	if (Rule != NULL && Rulesets::Is_Definitive() && Rule->IonStormAutoRTBAI
		&& House != NULL && !House->Is_Human_Player()
		&& !IonStormClass::Is_Ion_Storm_Active() && IonStormClass::Sim_Ion_Warning_Frames() > 0
		&& HeightAGL > 0 && ((Frame + Fetch_ID()) % 15) == 0
		&& Locomotion != NULL && Locomotion->Is_Ion_Sensitive()
		&& CurrentMission != MISSION_RETURN && CurrentMission != MISSION_ENTER
		&& !In_Radio_Contact()) {
		if (Class != NULL && Class->IsHTOL && Find_Free_Airstrip() != NULL) {
			HTOL_Return_To_Base();
		} else {
			Assign_Mission(MISSION_RETURN);
		}
	}

	if (!Map.In_Local_Radar(PositionCell) && Should_Delete_Off_Map()) {
		SuperClass::Support_Leaves(this);
		if (Viewdiag_Air_Trace() && Class->IsDropship) DebugString("[AIRTRACE] f=%d id=%d ai-delete agl=%d\n", (int)Frame, (int)Fetch_ID(), HeightAGL);
		Delete_Me();
		return;
	}

	if (SuperClass::Support_Loaner_AI(this)) {
		return;
	}

	if (NavCom == &BlubCell) {
		Assign_Destination(NULL);
		Assign_Target(NULL);
		Enter_Idle_Mode();
	}

	if (TarCom == &BlubCell) {
		Assign_Destination(NULL);
		Assign_Target(NULL);
		Enter_Idle_Mode();
	}

	if (Ready_To_Commence()) {
		Commence();
	}

	if (CurrentMission != MISSION_ATTACK) {
		if (IsToSpendAmmo) {
			Spend_Pending_Ammo();
		} else {
			SalvoShotsRemaining = 0;
		}
	}

	if ((House->Is_Ally(PlayerPtr) || (Session.Type != GAME_NORMAL && PlayerPtr != NULL && (House->RadarSpied & (1 << PlayerPtr->HeapID)) != 0)) && SightTimer == 0) {
		Look();
		int interval = TICKS_PER_SECOND;
		if (Rule->AircraftLookPerCell) {
			// Look again by the time the aircraft has flown a cell, so the sight disc keeps up with it.
			int const speed = Locomotion->Apparent_Speed();
			if (speed > 0) {
				interval = std::clamp(CELL_LEPTON_W / speed, 1, (int)TICKS_PER_SECOND);
			}
		}
		SightTimer = interval;
	}

	if (HealthRatio < Rule->ConditionRed && HeightAGL > 0) {
		if (Percent_Chance(Strength != 0 ? 10 : 80)) {
			if (AnimTypeClass const * smoke_type = AnimCreate::Resolve_Indexed(AnimTypeClass::From_Name("SGRYSMK1"), AnimTypes.Count() > 0 ? &AnimTypes[0] : nullptr, AnimTypes.Count())) {
				AnimClass * smoke = new AnimClass(smoke_type, PositionCoord);
				if (smoke != NULL && Strength == 0 && Options.VehicleDestruction) {
					smoke->Mark_Gpu_Trailer();
				}
			}
		}
	}

	Process_Rotor_Wash();

	if (UnitClass * toted = Toted_Vehicle()) {
		toted->PrimaryFacing.Set(SecondaryFacing.Current());
		toted->SecondaryFacing.Set(SecondaryFacing.Current());
		toted->PositionCoord = PositionCoord;
	}
}


/***********************************************************************************************
 * AircraftClass::Mission_Unload -- Handles unloading cargo.                                   *
 *                                                                                             *
 *    This function is used to handle finding, heading toward, landing, and unloading the      *
 *    cargo from the aircraft. Once unloading of cargo has occurred, then the aircraft follows *
 *    a different mission.                                                                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns the number of game ticks to delay before calling this function again.      *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/31/94   JLB : Created.                                                                 *
 *=============================================================================================*/
namespace
{
	bool Is_Movement_Paused(AircraftClass const & craft)
	{
		return craft.Is_Immobilized() || (craft.Locomotion != NULL && !craft.Locomotion->Is_Powered());
	}
}

int AircraftClass::Do_MISSION_UNLOAD(void)
{
	enum {
		SEARCH_FOR_LZ,
		FLY_TO_LZ,
		LAND_ON_LZ,
		UNLOAD_PASSENGERS,
		TAKE_OFF
	};

	switch (Status) {

		/*
		**	Search for an appropriate destination spot if one isn't already assigned.
		*/
		case SEARCH_FOR_LZ:
			if (HeightAGL == 0 && (double)PitchAngle == 0 && (NavCom == NULL || (PositionCoord == NavCom->Center_Coord()))) {
				if (Cargo.Is_Something_Attached() && Map[(Coord const &)PositionCoord].Cell_Building() != NULL) {
					if (House->Is_Human_Player()) {
						Assign_Destination(NULL);
						Assign_Mission(MISSION_GUARD);
						if (Ready_To_Commence()) {
							Commence();
						}
					} else {
						Assign_Destination(Good_LZ());
						Status = TAKE_OFF;
					}
					return(1);
				}
				Status = UNLOAD_PASSENGERS;
			} else {
				if (NavCom == NULL && Class->IsDropship && HeightAGL > 0) {
					// Keep Orbital Drop / loaned dropships steered toward their intended drop zone
					// rather than hijacking them to a docking bay or random map-edge LZ.
					if (IsALoaner && Team == NULL && ArchiveTarget != NULL) {
						Assign_Mission(MISSION_MOVE);
						Assign_Destination(New_LZ(ArchiveTarget));
						if (Ready_To_Commence()) {
							Commence();
						}
						return(1);
					}
					BuildingClass * building = NULL;
					for (int index = 0; index < Class->Dock.Count(); index++) {
						building = Find_Docking_Bay(Class->Dock[index], false);
						if (building != NULL) {
							break;
						}
					}

					if (building != NULL) {
						Assign_Destination(building);
						break;
					} else {
						Assign_Destination(Good_LZ());
						break;
					}
				} else if (NavCom == NULL) {
					Status = LAND_ON_LZ;
				} else if (Is_LZ_Clear(NavCom)) {

					if (Class->IsDropship) {

						Cell const cell = NavCom->Center_Coord().As_Cell();
						bool blocked_by_building = false;
						if (cell != CELL_NONE && Map.In_Radar(cell)) {
							ObjectClass * occupier = Map[cell].Cell_Occupier();
							while (occupier != NULL) {
								ObjectClass * next_occ = occupier->Next;
								if (occupier->RTTI != RTTI_BUILDING) {
									if (occupier != this) {
										occupier->Scatter(PositionCoord, true, true);
									}
								} else {
									// A building cannot be scattered; pick another LZ near the intended drop zone.
									AbstractClass * anchor = (IsALoaner && Team == NULL && ArchiveTarget != NULL) ? ArchiveTarget : NavCom;
									AbstractClass * alt = New_LZ(anchor);
									Assign_Destination((alt != NULL && alt != NavCom) ? alt : Good_LZ());
									blocked_by_building = true;
									break;
								}
								occupier = next_occ;
							}
						}
						if (!blocked_by_building && NavCom != NULL) {
							Coord const dest_coord = (NavCom->RTTI == RTTI_BUILDING && static_cast<BuildingClass const *>(NavCom)->Is_Multi_Dock())
								? static_cast<BuildingClass const *>(NavCom)->Docking_Coord_For(this)
								: NavCom->Destination_Coord();
							Locomotion->Move_To(dest_coord);
							Status = FLY_TO_LZ;
						}

					} else {

						FootClass * foot = Cargo.Attached_Object();
						if (foot != NULL && foot->Team && foot->Team->Class->Get_Origin() != CELL_NONE) {
							Assign_Destination(New_LZ(&Map[foot->Team->Class->Get_Origin()]));
						} else {
							Assign_Destination(New_LZ(&Map[Scen->Get_Waypoint_Cell(WAYPT_REINF)]));
							if (Team != NULL) {
								Team->Assign_Mission_Target(NavCom);
							}
						}
					}

				} else {

					if (HeightAGL != Class->Flight_Level()) {
						Status = TAKE_OFF;
					} else {
						Status = FLY_TO_LZ;
					}
				}

			}
			break;

		/*
		**	Fly to destination.
		*/
		case FLY_TO_LZ:
			if (!Locomotion->Is_Moving()) {
				if (Is_Movement_Paused(*this)) {
					return(1);
				}
				Status = LAND_ON_LZ;
			}
			if (!Is_LZ_Clear(NavCom)){
				Status = SEARCH_FOR_LZ;
			}
			break;

		/*
		**	Landing phase. Just delay until landing is complete. At that time,
		**	transition to the unloading phase.
		*/
		case LAND_ON_LZ:
			if (DropLZ::Land_Must_Search_Again(NavCom != NULL, NavCom != NULL && Is_LZ_Clear(NavCom))) {
				Status = SEARCH_FOR_LZ;
				return(1);
			}
			if (!Locomotion->Is_Moving()) {
				if (Is_Movement_Paused(*this)) {
					return(1);
				}
				Status = UNLOAD_PASSENGERS;
			}
			return(1);

		/*
		**	Hold while unloading passengers. When passengers are unloaded the order for this
		**	transport gets changed to MISSION_RETREAT.
		*/
		case UNLOAD_PASSENGERS:
			if (Cargo.Is_Something_Attached() && Map[(Coord const &)PositionCoord].Cell_Building() != NULL) {
				if (House->Is_Human_Player()) {
					Assign_Destination(NULL);
					Assign_Mission(MISSION_GUARD);
					if (Ready_To_Commence()) {
						Commence();
					}
				} else {
					Assign_Destination(Good_LZ());
					Status = TAKE_OFF;
				}
				return(1);
			}

			if (!IsTethered) {
				if (Cargo.Is_Something_Attached()) {
					if (Has_Toted_Vehicle()) {
						Mark(MARK_UP);
						Drop_Off_Cargo();
						Mark(MARK_DOWN);

					} else {
						if (HeightAGL > 0) {
							Status = SEARCH_FOR_LZ;
							break;
						}
						FootClass * unit = (FootClass *)Cargo.Detach_Object();

						/*
						**	First thing is to lift the transport off of the map so that the unlimbo
						**	process for the passengers is more likely to succeed.
						*/
						Map.Pick_Up(PositionCell, this);

						if (Exit_Object(unit)) {
							unit->IsInTransport = false;
						} else {
							Cargo.Attach(unit);
							if (Class->IsDropship) {
								// All adjacent cells are crowded; ask allied ground units around the
								// dropship to step aside so remaining cargo can disembark smoothly.
								for (FacingType face = FACING_FIRST; face < FACING_COUNT; face++) {
									Cell const adj = Adjacent_Cell(PositionCell, face);
									if (!Map.In_Playable_Radar(adj)) continue;
									for (ObjectClass * occ = Map[adj].Cell_Occupier(); occ != NULL; ) {
										ObjectClass * next_occ = occ->Next;
										if (occ != this && occ->Is_Foot() && occ->RTTI != RTTI_AIRCRAFT && House != NULL && House->Is_Ally(occ)) {
											occ->Scatter(PositionCoord, true, true);
										}
										occ = next_occ;
									}
								}
							}
						}

						/*
						**	Restore the transport back down on the map.
						*/
						Map.Place_Down(PositionCell, this);

						if (!unit->IsInTransport) {
							if (unit->Team != NULL && Team != NULL) {
								Team->Add(unit);
							}
						}

						if (!Cargo.Is_Something_Attached()) {
							Enter_Idle_Mode();
						}
					}
				} else {

					Enter_Idle_Mode();
				}
			}
			break;

		/*
		**	Aircraft is now taking off. Once the aircraft reaches flying altitude then it
		**	will either take off or look for another landing spot to try again.
		*/
		case TAKE_OFF:
			if (Is_Movement_Paused(*this)) {
				return(1);
			}
			Status = SEARCH_FOR_LZ;
			return(1);

		default:
			break;
	}
	return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
}


bool AircraftClass::Eject_Passenger(FootClass * passenger)
{
	if (passenger == NULL || Class == NULL || Class->Max_Passengers() <= 0) {
		return(false);
	}
	if (!IsActive || IsInLimbo || Strength <= 0 || IsTethered || !On_Ground() || In_Air() || IsALoaner || SuperClass::Is_Support_Loaner(this)) {
		return(false);
	}
	if (Map[(Coord const &)PositionCoord].Cell_Building() != NULL || !Has_Passenger(passenger)) {
		return(false);
	}

	if (Has_Toted_Vehicle() && passenger == Toted_Vehicle()) {
		Mark(MARK_UP);
		Drop_Off_Cargo();
		Mark(MARK_DOWN);
		return(!Has_Passenger(passenger));
	}
	if (HeightAGL > 0) {
		return(false);
	}

	Cargo.Detach(passenger);
	Map.Pick_Up(PositionCell, this);
	bool const placed = (Exit_Object(passenger) != 0);
	if (placed) {
		passenger->IsInTransport = false;
	} else {
		Cargo.Attach(passenger);
	}
	Map.Place_Down(PositionCell, this);
	if (placed && passenger->Team != NULL && Team != NULL) {
		Team->Add(passenger);
	}
	return(placed);
}


/***********************************************************************************************
 * AircraftClass::Mission_Retreat -- Handles the aircraft logic for leaving the battlefield.   *
 *                                                                                             *
 *    This mission will be followed when the aircraft decides that it is time to leave the     *
 *    battle. Typically, this occurs when a loaner transport has dropped off its load or when  *
 *    an attack air vehicle has expended its ordinance.                                        *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of game ticks to delay before calling this routine again.  *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/19/1995 JLB : Created.                                                                 *
 *   08/13/1995 JLB : Handles aircraft altitude gain after takeoff logic.                      *
 *=============================================================================================*/
int AircraftClass::Do_MISSION_RETREAT(void)
{
	if (StartDelivery::Is_Held(this)) {
		return(1);
	}

	/*
	 * A support power's aircraft flies off the nearest map edge, where the edge check deletes it.
	 * Without a margin past that edge it is removed where it is.
	 */
	if (SuperClass::Is_Support_Loaner(this)) {
		enum {
			SET_COURSE,
			LEAVING
		};
		Assign_Target(NULL);

		/*
		 * The course is set as the mission starts. An aircraft whose attack has just ended is
		 * still under way to the spot it was told to stop at, where it would set down first.
		 */
		if (Status == SET_COURSE || !Locomotion->Is_Moving()) {
			if (Is_Movement_Paused(*this)) {
				return(1);
			}
			Cell const out = SuperClass::Support_Exit_Cell(PositionCoord.As_Cell());
			if (Map.In_Local_Radar(out)) {
				SuperClass::Support_Leaves(this);
				Stun();
				Delete_Me();
				return(1);
			}
			Coord exit(out);
			exit.Z = Map.Get_Height_GL(exit) + Class->Flight_Level();
			if (NavCom != NULL) {
				Assign_Destination(NULL);
			}
			Locomotion->Move_To(exit);
			Status = LEAVING;
		}
		return(TICKS_PER_SECOND / 2);
	}
	return(0);
#if NEVER
	//assert(IsActive);

	if (Class->IsFixedWing) {
		if (Class->IsFixedWing && Height < FLIGHT_LEVEL) {
			Height += 1;
			return(3);
		}
		return(TICKS_PER_SECOND*10);
	}

	enum {
		TAKE_OFF,
		FACE_MAP_EDGE,
		KEEP_FLYING
	};
	switch (Status) {

		/*
		**	Take off if landed.
		*/
		case TAKE_OFF:
			if (Process_Take_Off()) {
				Status = FACE_MAP_EDGE;
			}
			return(1);

		/*
		**	Set facing and speed toward the friendly map edge.
		*/
		case FACE_MAP_EDGE:
			Set_Speed(MPH_LIGHT_SPEED);

			/*
			**	Take advantage of the fact that the source map edge enumerations happen to
			**	occur in a clockwise order and are the first four enumerations of the map
			**	edge default for the house. If this value is masked and then shifted, a
			**	normalized direction value results. Use this value to head the aircraft
			**	toward the "friendly" map edge.
			*/
			PrimaryFacing.Set_Desired((Dir256)((House->Control.Edge & 0x03) << 6));
			SecondaryFacing.Set_Desired(PrimaryFacing.Desired());
			Status = KEEP_FLYING;
			break;

		/*
		**	Just do nothing since we are headed toward the map edge. When the edge is
		**	reached, the aircraft should be automatically eliminated.
		*/
		case KEEP_FLYING:
			break;

		default:
			break;
	}
	return(MissionControl[Mission].Normal_Delay() + Random_Pick(0, 2));
#endif
}


/***********************************************************************************************
 * AircraftClass::Exit_Object -- Unloads passenger from aircraft.                              *
 *                                                                                             *
 *    This routine is called when the aircraft is to unload a passenger. The passenger must    *
 *    be able to move under its own power. Typical situation is when a transport helicopter    *
 *    is to unload an infantry unit.                                                           *
 *                                                                                             *
 * INPUT:   unit  -- Pointer to the unit that is to be unloaded from this aircraft.            *
 *                                                                                             *
 * OUTPUT:  bool; Was the unit unloaded successfully?                                          *
 *                                                                                             *
 * WARNINGS:   The unload process is merely started by this routine. Radio contact is          *
 *             established with the unloading unit and when the unit is clear of the aircraft  *
 *             the radio contact will be broken and then the aircraft is free to pursue        *
 *             other.                                                                          *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/10/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int AircraftClass::Exit_Object(TechnoClass * unit)
{
	if (BadlandsFlood::Blocks_Move(CELL_NONE, PositionCell, unit->TClass->Speed, false, IsOnBridge, false)) return false;
	static FacingType _toface[FACING_COUNT] = {FACING_S, FACING_SW, FACING_SE, FACING_NW, FACING_NE, FACING_N, FACING_W, FACING_E};
	Cell	cell(0,0);

	/*
	**	Find a free cell to drop the unit off at.
	*/
	FacingType face;
	for (face = FACING_N; face < FACING_COUNT; face++) {
		cell = Adjacent_Cell(PositionCell, _toface[face]);
		if (unit->Can_Enter_Cell(&Map[cell]) == MOVE_OK) break;
	}

	if (face == FACING_COUNT) {
		return(false);
	}

	/*
	**	If the passenger can be placed on the map, then start it moving toward the
	**	destination cell and establish radio contact with the transport. This is used
	**	to make sure that the transport waits until the passenger is clear before
	**	unloading the next passenger or taking off.
	*/
	if (unit->Unlimbo(PositionCoord, Facing_Dir(_toface[face]))) {
		TechnoClass::Play_Transport_Sound(this, false);
		unit->Assign_Mission(MISSION_MOVE);
		unit->Assign_Destination(&Map[cell]);
		if (Transmit_Message(RADIO_HELLO, unit) == RADIO_ROGER) {
			Transmit_Message(RADIO_UNLOAD);
		}
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * AircraftClass::Paradrop_Cargo -- Drop a passenger by parachute.                             *
 *                                                                                             *
 *    Call this routine when a passenger needs to be dropped off by parachute. One passenger   *
 *    is offloaded by a call to this routine.                                                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the delay time that it is safe to wait before processing any further  *
 *          paradrop actions.                                                                  *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/26/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
int AircraftClass::Paradrop_Cargo(void)
{
	FootClass * passenger = Cargo.Detach_Object();
	if (passenger) {
		if (!passenger->Paradrop(Center_Coord())) {
			Cargo.Attach(passenger);
			passenger->Hidden();
		} else {
			// A passenger of a support power's transport (super.cpp) carries the mark only while aboard.
			if (IsALoaner) {
				passenger->IsInTransport = false;
			}

			/*
			**	Play a sound effect of the parachute opening.
			*/
			Sound_Effect(Rule->ChuteSound, PositionCoord);

			if (Team != NULL) {
				Team->Remove(passenger);
				if (passenger->House->Is_Human_Player()) {
					Assign_Mission(MISSION_GUARD);
				} else {
					Assign_Mission(MISSION_HUNT);
				}
			}
//			Arm = Rearm_Delay(IsSecondShot);
			Arm = 0;
		}
	}
	return(Arm);
}


/***********************************************************************************************
 * AircraftClass::Fire_At -- Handles firing a projectile from an aircraft.                     *
 *                                                                                             *
 *    Sometimes, aircraft firing needs special handling. Example: for napalm bombs, the        *
 *    bomb travels forward at nearly the speed of the delivery aircraft, not necessarily the   *
 *    default speed defined in the BulletTypeClass structure.                                  *
 *                                                                                             *
 * INPUT:   target   -- The target that the projectile is heading for.                         *
 *                                                                                             *
 *          which    -- Which weapon to use in the attack. 0=primary, 1=secondary.             *
 *                                                                                             *
 * OUTPUT:  Returns with a pointer to the bullet that was created as a result of this attack.  *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
static inline bool Aircraft_Fire_Shrouded(Coord const & coord)
{
	return(Map.Is_Shrouded(coord + Coord(2 * CELL_LEPTON_W, -2 * CELL_LEPTON_H)));
}


/// <summary>
/// Fires this aircraft's weapon at the target specified.
/// An aircraft with passengers aboard paradrops them instead of firing. The projectile
/// is launched with a velocity that suits the aircraft's own motion, and a human owner
/// is shown the ground around the attack if any of it lies under shroud.
/// </summary>
/// <param name="target">The object or cell to fire upon.</param>
/// <param name="which">Which of the weapons to fire.</param>
/// <returns>Returns with a pointer to the projectile created, or NULL if the aircraft
/// did not fire.</returns>
BulletClass * AircraftClass::Fire_At(AbstractClass * target, int which)
{
	/*
	**	Passenger aircraft will actually paradrop their cargo instead of
	**	firing their weapon.
	*/
	if (Cargo.Is_Something_Attached()) {
		Paradrop_Cargo();
		return(0);
	}

#if OBSOLETE
	/*
	**	If the weapon is actually a camera, then perform the "snapshot" of the
	**	ground instead of normal weapon fire.
	*/
	if (PrimaryWeapon != NULL && PrimaryWeapon->IsCamera) {
		if (House->Is_Ally(PlayerPtr)) {
			Map.Sight_From(Center_Coord().As_Cell(), 9, House, false);
		}
		Ammo = 0;
		Arm = Rearm_Delay(IsSecondShot);
		return(0);
	}
#endif

	BulletClass * bullet = BASECLASS::Fire_At(target, which);

	if (bullet) {
		FlightAttitude::Note_Fire(this, 0.06f);

		if (bullet->Class->ROT == 0) {
			bullet->Velocity.Set_Speed(Locomotion->Apparent_Speed());
			bullet->Velocity.Set_Pitch(DIR_E);
			bullet->Velocity.Set_Yaw(SecondaryFacing.Current());
		}

		if (bullet->Class->ROT == 1) {
			Coord diff = target->Center_Coord() - Center_Coord();
			TVelocity3D<double> dir(diff.X, diff.Y, diff.Z);
			bullet->Velocity.Set_Yaw(dir.Get_Yaw());
			bullet->Velocity.Set_Pitch(dir.Get_Pitch());
			bullet->Velocity.Set_Speed(Get_Class_Weapon_Data(which)->Weapon->MaxSpeed);
		}

		if (House->Is_Player_Control()) {
			if (Map.Is_Shrouded(PositionCoord) ||
				Map.Is_Shrouded(PositionCoord + Coord(2 * CELL_LEPTON_W, 2 * CELL_LEPTON_H)) ||
				Map.Is_Shrouded(PositionCoord + Coord(-2 * CELL_LEPTON_W, -2 * CELL_LEPTON_H)) ||
				Map.Is_Shrouded(PositionCoord + Coord(2 * CELL_LEPTON_W, -2 * CELL_LEPTON_H)) ||
				Aircraft_Fire_Shrouded(PositionCoord) ||
				Map.Is_Shrouded(target->Center_Coord())) {
				Map.Sight_From(PositionCoord, Rule->AttackingAircraftSightRange, House);
			}
		}
	}
	return(bullet);
}


/***********************************************************************************************
 * AircraftClass::Take_Damage -- Applies damage to the aircraft.                               *
 *                                                                                             *
 *    This routine is used to apply damage to the specified aircraft. This is where any        *
 *    special crash animation will be initiated.                                               *
 *                                                                                             *
 * INPUT:   damage   -- Reference to the damage that will be applied to the aircraft.          *
 *                      This value will be filled in with the actual damage that was           *
 *                      applied.                                                               *
 *                                                                                             *
 *          distance -- Distance from the source of the explosion to this aircraft.            *
 *                                                                                             *
 *          warhead  -- The warhead type that the damage occurs from.                          *
 *                                                                                             *
 *          source   -- Pointer to the originator of the damage. This can be used so that      *
 *                      proper "thank you" can be delivered.                                   *
 *                                                                                             *
 * OUTPUT:  Returns with the result of the damage as it affects this aircraft.                 *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/26/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
ResultType AircraftClass::Take_Damage(int & damage, int distance, WarheadTypeClass const * warhead, TechnoClass * source, bool forced, bool no_crew)
{
	ResultType res = RESULT_NONE;

	if (!forced && SuperClass::Is_Shielded_Dropship(this)) {
		damage = 0;
		return(RESULT_NONE);
	}

	/*
	**	Apply the damage to the aircraft.
	*/
	res = BASECLASS::Take_Damage(damage, distance, warhead, source, forced, no_crew);

	/*
	**	Special action is performed if the aircraft is killed -- the cargo is destroyed
	**	as well.
	*/
	switch (res) {
		case RESULT_ALREADY_DESTROYED:
			res = RESULT_ALREADY_DESTROYED;
			break;

		case RESULT_DESTROYED:
			if (IsKamikaze) {
				KamikazeTracker::Remove(this);
			}
			Death_Announcement();
			if (warhead == Rule->FirestormWarhead) {
				int count = abs(Scen->RandomNumber % 3) + 7;
				for (int i = 0; i < count && Rule->DefaultFirestormExplosionSystem != NULL; i++) {
					ParticleSystemClass * psys = new ParticleSystemClass(Rule->DefaultFirestormExplosionSystem, Center_Coord(), NULL, this);
					psys->Sparks_To_Use_Random_Direction();
				}
			} else if (Class->Explosion.Count() > 0) {
				AnimClass const * const burst = new AnimClass(Class->Explosion.Pick(Scen->RandomNumber), Target_Coord());
				Vehicle3D::Note_Struck(*burst, RenderInterp::Aside_Of(this));
			}

#if OBSOLETE
			/*
			**	Parachute a survivor if possible.
			*/
			if (Class->IsCrew && Percent_Chance(90) && Map[Center_Coord()].Is_Clear_To_Move(SPEED_FOOT, true, false)) {
				InfantryClass * infantry = new InfantryClass(INFANTRY_E1, House->Class->House);
				if (infantry != NULL) {
					if (!infantry->Paradrop(Center_Coord())) {
						delete infantry;
					}
				}
			}
#endif

			if (!Crash(source)){
				CollapseFX::Aircraft_Impacted(*this, warhead, source);
				Delete_Me();
			} else {
				CollapseFX::Aircraft_Crashing(*this, warhead, source);
			}

			break;

		default:
		case RESULT_HALF:
			break;
	}

	return(res);
}


/***********************************************************************************************
 * AircraftClass::Mission_Move -- Handles movement mission.                                    *
 *                                                                                             *
 *    This state machine routine is used when an aircraft (usually helicopter) is to move      *
 *    from one location to another. It will handle any necessary take off and landing this     *
 *    may require.                                                                             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of game frames that should elapse before this routine      *
 *          is called again.                                                                   *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int AircraftClass::Do_MISSION_MOVE(void)
{
	if (Class->IsCarryall) {
		return(Do_MISSION_MOVE_Carryall());
	}

	return(Do_MISSION_MOVE_Normal());
}


/// <summary>
/// Does a craft's waypoint path decide how it flies?
/// Only the machine that gave the order knows the path, so in a network match the flight
/// goes by what every machine knows, and the path only gives the next order.
/// </summary>
static bool Path_Decides_Flight(void)
{
	return(Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH);
}


/// <summary>
/// Handles the move mission for an aircraft.
/// This routine picks a suitable landing zone, gets the aircraft airborne, flies it to
/// the destination -- by way of the assigned waypoint path if there is one -- and then
/// either lands it or drops it back into idle mode.
/// </summary>
/// <returns>Returns with the delay in game frames before this mission should be
/// processed again.</returns>
int AircraftClass::Do_MISSION_MOVE_Normal(void)
{
	enum {
		VALIDATE_LZ,
		TAKE_OFF,
		FLY_TO_LZ,
		IDLE,
		LAND
	};
	if ((Status == FLY_TO_LZ || Status == LAND) && Passes_Queued_Point()) {
		Status = VALIDATE_LZ;
		return(1);
	}
	switch (Status) {

		/*
		**	Double check and change LZ if necessary.
		*/
		case VALIDATE_LZ:
			if (NavCom == NULL) {
				Enter_Idle_Mode();
			} else if (Has_Queued_Flight()) {
				// A point flown past on the way to the next one needs no landing spot.
				HTOLWantsDock = false;
				WaterHoverTicks = 0;
				Status = TAKE_OFF;
			} else if (Class->IsHTOL) {
				HTOLWantsDock = false;
				WaterHoverTicks = 0;
				if (Team != NULL) {
					Team->Assign_Mission_Target(NavCom);
				}
				Status = TAKE_OFF;
			} else {
				// Definitive rules: sent onto open water, it flies there and hovers on guard instead of landing ashore.
				CellClass const * water = NavCom->RTTI == RTTI_CELL ? (CellClass const *)NavCom : NULL;
				if (RuleGate::Aircraft_Water_Hover() && water != NULL && water->Land_Type() == LAND_WATER && !water->IsUnderBridge) {
					Start_Water_Hover();
					if (Team != NULL) {
						Team->Assign_Mission_Target(NavCom);
					}
					Status = TAKE_OFF;
					break;
				}
				WaterHoverTicks = 0;
				AbstractClass * next_lz = New_LZ(NavCom);
				if (next_lz == NULL || (next_lz == NavCom && (Team == NULL || !Team->Is_Leaving_Map()) && !Is_LZ_Clear(next_lz))) {
					if (Class->IsDropship && IsALoaner && Team == NULL && ArchiveTarget != NULL) {
						next_lz = New_LZ(ArchiveTarget);
					} else {
						next_lz = Good_LZ();
					}
				}
				Assign_Destination(next_lz);
				if (Team != NULL) {
					Team->Assign_Mission_Target(NavCom);
				}
				Status = TAKE_OFF;
			}
			break;

		/*
		**	Take off if necessary.
		*/
		case TAKE_OFF:
			if (NavCom == NULL) {
				Enter_Idle_Mode();
				return(1);
			} else if (Is_Movement_Paused(*this)) {
				return(1);
			} else {
				HTOLWantsDock = false;
				if (Class->IsHTOL) {
					if (FlyLocomotionClass * fly = dynamic_cast<FlyLocomotionClass *>(Locomotion.GetInterfacePtr())) {
						fly->Clear_HTOL_Orbit();
					}
				}
				Coord const move_dest = (NavCom->RTTI == RTTI_BUILDING && static_cast<BuildingClass const *>(NavCom)->Is_Multi_Dock())
					? static_cast<BuildingClass const *>(NavCom)->Docking_Coord_For(this)
					: NavCom->Destination_Coord();
				Locomotion->Move_To(move_dest);
				Status = FLY_TO_LZ;
				return(1);
			}
			break;

		/*
		**	Fly toward target.
		*/
		case FLY_TO_LZ:
			if (CurrentPath != PATH_NONE && (!Class->IsHTOL || Path_Decides_Flight())) {
				bool proceed_to_wp = false;
				if (NavCom != NULL) {
					Coord tar_coord = NavCom->Center_Coord();
					Coord here_coord = PositionCoord;
					int const wp_radius = Class->IsHTOL ? CELL_LEPTON * 2 : CELL_LEPTON;
					proceed_to_wp = Coord(here_coord.X, here_coord.Y, 0).Distance_To(Coord(tar_coord.X, tar_coord.Y, 0)) < wp_radius;
				} else {
					proceed_to_wp = true;
				}
				if (proceed_to_wp) {
					WaypointClass * wp = PlayerPtr->Paths[CurrentPath]->Get_Waypoint(NextWaypoint);
					WaypointClass * nwp = PlayerPtr->Paths[CurrentPath]->Get_Next_Waypoint(wp);
					Execute_Waypoint_Path(nwp);
				}
			}

			if (Class->IsHTOL) {
				if (NavCom == NULL) {
					Status = IDLE;
					return(1);
				}
				if ((CurrentPath == PATH_NONE || !Path_Decides_Flight()) && ::Distance(Point2D(Center_Coord()), Point2D(NavCom->Destination_Coord())) <= HTOL::ORBIT_RADIUS_LEPTONS) {
					if (Ammo == 0 || ArchiveTarget != NULL) {
						Assign_Destination(NULL);
						Enter_Idle_Mode();
					} else {
						Coord const anchor = NavCom->Center_Coord();
						HTOLWantsDock = false;
						Assign_Mission(MISSION_GUARD);
						if (FlyLocomotionClass * fly = dynamic_cast<FlyLocomotionClass *>(Locomotion.GetInterfacePtr())) {
							fly->Begin_HTOL_Orbit(anchor);
						}
						NavCom = NULL;
						Advance_Waypoint_Path();	// The path of the player at this machine goes on from here.
					}
				}
				return(1);
			}

			if (Locomotion->Is_Moving()) {
				bool need_recheck = false;
				if (NavCom != NULL) {
					Coord const nav_coord = NavCom->Destination_Coord();
					int const dist2d = Point2D(PositionCoord).Distance_To(Point2D(nav_coord));
					int const approach_dist = std::max(Class->SlowdownDistance, CELL_LEPTON * 4);
					bool const lz_blocked = !Has_Queued_Flight() && ((dist2d <= approach_dist && !Cell_Seems_Ok(nav_coord.As_Cell(), false))
						|| (WaterHoverTicks == 0 && (Team == NULL || !Team->Is_Leaving_Map()) && dist2d <= CELL_LEPTON * 2 && !Is_LZ_Clear(NavCom)));
					if (lz_blocked) {
						bool scattered_ally = false;
						bool friendly_only = false;
						Cell const nav_cell = nav_coord.As_Cell();
						if (Class->IsDropship && Map.In_Playable_Radar(nav_cell)) {
							CellClass & cptr = Map[nav_cell];
							friendly_only = (cptr.Cell_Building() == NULL && cptr.Is_Clear_To_Move(SPEED_TRACK, true, true));
							for (ObjectClass * occ = cptr.Cell_Occupier(); occ != NULL; ) {
								ObjectClass * next_occ = occ->Next;
								if (occ == this || Is_Ground_Cover(occ)) {
									occ = next_occ;
									continue;
								}
								if (occ->Is_Foot() && occ->RTTI != RTTI_AIRCRAFT && House->Is_Ally(occ)) {
									occ->Scatter(nav_coord, true, true);
									scattered_ally = true;
								} else {
									friendly_only = false;
								}
								occ = next_occ;
							}
						}
						FlyLocomotionClass * fly = dynamic_cast<FlyLocomotionClass *>(Locomotion.GetInterfacePtr());
						bool const is_landing = (fly != NULL && fly->Is_Landing_Now());
						if (!DropLZ::Should_Wait_For_Friendly_Scatter(Class->IsDropship, friendly_only, scattered_ally, HeightAGL, is_landing)) {
							need_recheck = true;
						}
					}
				}
				if (need_recheck) {
					Status = VALIDATE_LZ;
				} else {
					Status = LAND;
				}
			} else if (!Is_Movement_Paused(*this)) {
				Status = IDLE;
			}
			return(1);

		case IDLE:
			Enter_Idle_Mode();
			return(1);

		/*
		**	Land on target.
		*/
		case LAND:
			if (Locomotion->Is_Moving()) {
				if (NavCom != NULL) {
					Coord const nav_coord = NavCom->Destination_Coord();
					int const dist2d = Point2D(PositionCoord).Distance_To(Point2D(nav_coord));
					int const approach_dist = std::max(Class->SlowdownDistance, CELL_LEPTON * 4);
					bool const lz_blocked = !Has_Queued_Flight() && ((dist2d <= approach_dist && !Cell_Seems_Ok(nav_coord.As_Cell(), false))
						|| (WaterHoverTicks == 0 && (Team == NULL || !Team->Is_Leaving_Map()) && dist2d <= CELL_LEPTON * 2 && !Is_LZ_Clear(NavCom)));
					if (lz_blocked) {
						bool scattered_ally = false;
						bool friendly_only = false;
						Cell const nav_cell = nav_coord.As_Cell();
						if (Class->IsDropship && Map.In_Playable_Radar(nav_cell)) {
							CellClass & cptr = Map[nav_cell];
							friendly_only = (cptr.Cell_Building() == NULL && cptr.Is_Clear_To_Move(SPEED_TRACK, true, true));
							for (ObjectClass * occ = cptr.Cell_Occupier(); occ != NULL; ) {
								ObjectClass * next_occ = occ->Next;
								if (occ == this || Is_Ground_Cover(occ)) {
									occ = next_occ;
									continue;
								}
								if (occ->Is_Foot() && occ->RTTI != RTTI_AIRCRAFT && House->Is_Ally(occ)) {
									occ->Scatter(nav_coord, true, true);
									scattered_ally = true;
								} else {
									friendly_only = false;
								}
								occ = next_occ;
							}
						}
						FlyLocomotionClass * fly = dynamic_cast<FlyLocomotionClass *>(Locomotion.GetInterfacePtr());
						bool const is_landing = (fly != NULL && fly->Is_Landing_Now());
						if (!DropLZ::Should_Wait_For_Friendly_Scatter(Class->IsDropship, friendly_only, scattered_ally, HeightAGL, is_landing)) {
							Status = VALIDATE_LZ;
						}
					}
				}
			} else if (!Is_Movement_Paused(*this)) {
				Status = IDLE;
			}
			return(1);

		default:
			break;
	}

	return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
}


/// <summary>
/// Sets the carried unit down on the ground below.
/// This routine is used by the carryall move mission once the aircraft has arrived over
/// its destination. Should the unit prove impossible to place, it stays aboard and the
/// carryall goes looking for somewhere else to put it.
/// </summary>
static bool Carryall_Drop_Cell_Terrain_OK(UnitClass const * toted, CellClass const & cell)
{
	if (toted == NULL || toted->Class == NULL) {
		return(true);
	}
	bool const water_only = toted->Class->Is_Naval_Water_Only();
	if (water_only && cell.Land_Type() != LAND_WATER) {
		return(false);
	}
	bool const on_bridge = cell.IsUnderBridge && !cell.Is_Overlay_Elevated_Rail() && !water_only;
	if (BadlandsFlood::Is_Closed(cell.CellID) && !(on_bridge && cell.IsBridgeTraversable)) {
		return(false);
	}
	int const drop_h = on_bridge ? cell.Height + cell.Bridge_Height_Levels() : cell.Height;
	return(cell.Is_Clear_To_Move(toted->Class->Speed, false, false, -1, toted->Class->MZone, drop_h, !water_only));
}


bool AircraftClass::Is_LZ_Clear(AbstractClass * target) const
{
	if (Class == NULL || !Class->IsCarryall || !Has_Toted_Vehicle()) {
		return(BASECLASS::Is_LZ_Clear(target));
	}
	if (target == NULL) {
		return(false);
	}
	Cell const cell = target->Center_Coord().As_Cell();
	if (!Map.In_Playable_Radar(cell)) {
		return(false);
	}
	UnitClass const * toted = Toted_Vehicle();
	CellClass const & c = Map[cell];
	if (!Carryall_Drop_Cell_Terrain_OK(toted, c)) {
		return(false);
	}
	ObjectClass const * object = c.Cell_Object();
	if (object != NULL && object != this && object != Contact_With_Whom()) {
		return(false);
	}
	for (int i = 0; i < Aircraft.Count(); i++) {
		AircraftClass * aptr = Aircraft[i];
		if (aptr->IsActive && !aptr->IsInLimbo && aptr->NavCom == target && aptr != this) {
			return(false);
		}
	}
	return(true);
}


void AircraftClass::Drop_Off_Cargo(void)
{
	UnitClass * unit = Toted_Vehicle();
	if (unit == NULL) {
		return;
	}

	DebugString("Do_MISSION_MOVE_Carryall - LAND - Dropping off cargo\n");

	Cargo.Detach(unit);

	Coord coord = PositionCoord;
	coord.Z = Map.Get_Height_GL(coord);
	CellClass const & drop_cell = Map[coord];
	if (drop_cell.IsUnderBridge && !drop_cell.Is_Overlay_Elevated_Rail() && !unit->Class->Is_Naval_Water_Only()) {
		coord.Z += drop_cell.Bridge_Height_Leptons(coord);
		unit->IsOnBridge = true;
	} else {
		unit->IsOnBridge = false;
	}

	unit->Locomotion.Release();
	unit->Locomotion = Create_Locomotor(unit->TClass->Locomotor);
	unit->Locomotion->Link_To_Object(unit);

	Dir256 const facing = Rulesets::Is_Definitive() ? unit->PrimaryFacing.Current().As_Dir256() : DIR_N;
	if (!unit->Unlimbo(coord, facing)) {
		Cargo.Attach(unit);
	} else {
		unit->IsInTransport = false;
		Achievements_Note_Carryall(this, unit);
		TechnoClass::Play_Transport_Sound(this, false);
		unit->Look();
		Cell nearby = Nearby_Location();
		if (Contact_With_Whom() == unit) {
			Transmit_Message(RADIO_UNTETHER);
			Transmit_Message(RADIO_OVER_OUT);
		}
		if (nearby != CELL_NONE) {
			Assign_Destination(&Map[nearby]);
		} else {
			Assign_Destination(NULL);
		}
	}
}


/// <summary>
/// Handles the move mission for a carryall aircraft.
/// This routine arranges the ride by radio, flies the carryall over the unit or landing
/// zone it was sent to, and then either lifts the waiting unit aboard or sets down
/// whatever it is already carrying.
/// </summary>
/// <returns>Returns with the delay in game frames before this mission should be
/// processed again.</returns>
int AircraftClass::Do_MISSION_MOVE_Carryall(void)
{
	enum {
		VALIDATE_LZ,
		TAKE_OFF,
		FLY_TO_LZ,
		LAND
	};

	TechnoClass * target;

	switch (Status) {

		/*
		**	Double check and change LZ if necessary.
		*/
		case VALIDATE_LZ:
			DebugString("Do_MISSION_MOVE_Carryall - VALIDATE_LZ\n");
			if (NavCom == NULL) {
				DebugString("Do_MISSION_MOVE_Carryall - VALIDATE_LZ - NavCom == NULL\n");
				Enter_Idle_Mode();
				break;
			}
			WaterHoverTicks = 0;

			target = Dynamic_Cast<TechnoClass *>(NavCom);
			if (target != NULL &&
				!Has_Toted_Vehicle() &&
				House->Is_Ally(target) &&
				(!target->Is_Techno() || target->Owner_HouseClass()->Is_Ally(this))
				&& target->RTTI == RTTI_UNIT) {
				DebugString("Do_MISSION_MOVE_Carryall - VALIDATE_LZ - target != NULL\n");
				if (Contact_With_Whom() != target) {
					Transmit_Message(RADIO_OVER_OUT);
				}
				if (Transmit_Message(RADIO_HELLO, target) == RADIO_ROGER) {
					DebugString("Do_MISSION_MOVE_Carryall - VALIDATE_LZ - RADIO_HELLO got RADIO_ROGER\n");
					if (Transmit_Message(RADIO_WANT_RIDE) != RADIO_ROGER) {
						DebugString("Do_MISSION_MOVE_Carryall - VALIDATE_LZ - RADIO_WANT_RIDE did not get RADIO_ROGER\n");
						Transmit_Message(RADIO_OVER_OUT);
						Enter_Idle_Mode();
						break;
					} else {
						Transmit_Message(RADIO_HOLD_STILL);
					}
				} else {
					Assign_Destination(NULL);
					Enter_Idle_Mode();
					break;
				}
			}
			// A point flown past on the way to the next one needs no landing spot.
			if (!Has_Queued_Flight() || !Is_Target_Cell(NavCom)) {
				Assign_Destination(New_LZ(NavCom));
			}
			if (Team != NULL) {
				Team->Assign_Mission_Target(NavCom);
			}
			Status = TAKE_OFF;
			DebugString("Do_MISSION_MOVE_Carryall - VALIDATE_LZ - Status = TAKE_OFF\n");
			break;

		/*
		**	Take off if necessary.
		*/
		case TAKE_OFF:
			if (NavCom == NULL) {
				Enter_Idle_Mode();
				return(1);
			}
			if (Is_Movement_Paused(*this)) {
				return(1);
			}
			Locomotion->Move_To(NavCom->Center_Coord());
			Status = FLY_TO_LZ;
			return(1);

		/*
		**	Fly toward target.
		*/
		case FLY_TO_LZ:
			if (Passes_Queued_Point()) {
				IsReadyToCommence = true;
				Status = VALIDATE_LZ;
				return(1);
			}

			switch (CarryallRules::Evaluate_Pickup_Contact(
				NavCom != NULL,
				NavCom != NULL && Is_Target_Cell(NavCom),
				Contact_With_Whom() == NavCom,
				In_Radio_Contact(),
				MissionQueue != MISSION_NONE)) {
				case CarryallRules::PICKUP_REVALIDATE:
					DebugString("Do_MISSION_MOVE_Carryall - FLY_TO_LZ - Lost contact\n");
					Status = VALIDATE_LZ;
					return(1);

				case CarryallRules::PICKUP_CANCEL_TO_IDLE:
					DebugString("Do_MISSION_MOVE_Carryall - FLY_TO_LZ - Contact overridden, idling\n");
					Assign_Destination(NULL);
					IsReadyToCommence = true;
					Enter_Idle_Mode();
					return(1);

				case CarryallRules::PICKUP_CANCEL_TO_QUEUED:
					DebugString("Do_MISSION_MOVE_Carryall - FLY_TO_LZ - Contact overridden, commencing queued mission\n");
					Assign_Destination(NULL);
					IsReadyToCommence = true;
					Commence();
					return(1);

				case CarryallRules::PICKUP_KEEP_FLYING:
					break;
			}

			if (!Has_Queued_Flight() && Is_Target_Cell(NavCom) && !Is_LZ_Clear(NavCom)) {
				Status = VALIDATE_LZ;
				return(1);
			}

			if (Locomotion->Get_Status() == 1) {
				DebugString("Do_MISSION_MOVE_Carryall - FLY_TO_LZ - Begin landing\n");
				if (NavCom != NULL && NavCom->RTTI == RTTI_UNIT) {
					UnitClass *unit = ((UnitClass *)NavCom);
					if (unit->PositionCoord.As_Cell() != PositionCoord.As_Cell()) {
						Status = VALIDATE_LZ;
						DebugString("Do_MISSION_MOVE_Carryall - FLY_TO_LZ - Target moved\n");
						return(1);
					} else {
						IsReadyToCommence = false;
					}
				} else {
					IsReadyToCommence = false;
				}

			}
			if (!Locomotion->Is_Moving()) {
				if (Is_Movement_Paused(*this)) {
					return(1);
				}
				DebugString("Do_MISSION_MOVE_Carryall - FLY_TO_LZ - Stopped moving\n");
				Status = LAND;
			}
			return(1);

		/*
		**	Land on target.
		*/
		case LAND:
			DebugString("Do_MISSION_MOVE_Carryall - LAND\n");
			if (Has_Toted_Vehicle() && NearbyObject != NULL) {
				IsReadyToCommence = true;
			} else if (Has_Toted_Vehicle()) {
				Mark(MARK_UP);
				Drop_Off_Cargo();
				Mark(MARK_DOWN);
				Status = VALIDATE_LZ;
			} else {
				DebugString("Do_MISSION_MOVE_Carryall - LAND - Picking up cargo\n");
				Mark(MARK_UP);
				TechnoClass * contact = In_Radio_Contact() ? Contact_With_Whom() : NULL;
				CellClass const & pick_cell = Map[(Coord const &)PositionCoord];
				bool const contact_on_bridge = contact != NULL && contact->RTTI == RTTI_UNIT && contact->IsOnBridge != 0;
				UnitClass * unit = pick_cell.Cell_Unit(contact_on_bridge);
				if (unit != NULL && unit == contact) {
					int const pick_bh = pick_cell.IsUnderBridge ? pick_cell.Bridge_Height_Leptons(PositionCoord) : 0;
					int const eff_agl = (pick_cell.IsUnderBridge && !pick_cell.Is_Overlay_Elevated_Rail() && HeightAGL >= pick_bh)
						? (HeightAGL - pick_bh)
						: HeightAGL;
					if (eff_agl > Landing_Altitude() + 32) {
						// Still above pickup altitude: re-approach and descend instead of teleport-latching from cruise height.
						Mark(MARK_DOWN);
						Status = VALIDATE_LZ;
						return(1);
					}
					DebugString("Do_MISSION_MOVE_Carryall - LAND - Got Cell_Unit\n");
					if (Transmit_Message(RADIO_NEED_TO_MOVE) == RADIO_ROGER) {
						DebugString("Do_MISSION_MOVE_Carryall - LAND - RADIO_NEED_TO_MOVE got RADIO_ROGER\n");
						unit->Limbo();
						unit->IsOnBridge = false;
						unit->IsInTransport = true;
						Cargo.Attach(unit);
						TechnoClass::Play_Transport_Sound(this, true);
					} else {
						Status = VALIDATE_LZ;
					}
				} else if (contact != NULL && contact->RTTI == RTTI_UNIT && contact->IsActive && !contact->IsInLimbo
					&& !static_cast<UnitClass *>(contact)->IsSinking && NavCom == contact
					&& contact->PositionCoord.As_Cell() != PositionCoord.As_Cell()) {
					// A moving/coasting unit finished its cell step after RADIO_HOLD_STILL: re-track it instead of aborting.
					Mark(MARK_DOWN);
					Status = VALIDATE_LZ;
					return(1);
				} else {
					Status = VALIDATE_LZ;
				}
				Transmit_Message(RADIO_OVER_OUT);
				Mark(MARK_DOWN);
				IsReadyToCommence = true;
				Enter_Idle_Mode();
			}
			return(1);
	}

	return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
}


/// <summary>
/// Handles the patrol mission for an aircraft.
/// This routine walks the aircraft along its assigned waypoint path, breaking off to
/// engage any threat it spots on the way and heading for a docking bay to rearm when it
/// runs dry.
/// </summary>
/// <returns>Returns with the delay in game frames before this mission should be
/// processed again.</returns>
int AircraftClass::Do_MISSION_PATROL(void)
{
	enum {
		VALIDATE_LZ,
		TAKE_OFF,
		FLY_TO_LZ,
		IDLE,
		LAND,
	};

	int i;

	IsOnPatrol = true;

	switch (Status) {

		/*
		**	Double check and change LZ if necessary.
		*/
		case VALIDATE_LZ:
			if (NavCom == NULL) {
				Enter_Idle_Mode();
			} else if (Class->IsHTOL) {
				HTOLWantsDock = false;
				WaterHoverTicks = 0;
				if (Team != NULL) {
					Team->Assign_Mission_Target(NavCom);
				}
				Status = TAKE_OFF;
			} else {
				Assign_Destination(New_LZ(NavCom));
				if (Team != NULL) {
					Team->Assign_Mission_Target(NavCom);
				}
				Status = TAKE_OFF;
			}
			break;

		/*
		**	Take off if necessary.
		*/
		case TAKE_OFF:
			if (NavCom == NULL) {
				Enter_Idle_Mode();
				return(1);
			} else if (Is_Movement_Paused(*this)) {
				return(1);
			} else {
				HTOLWantsDock = false;
				if (Class->IsHTOL) {
					if (FlyLocomotionClass * fly = dynamic_cast<FlyLocomotionClass *>(Locomotion.GetInterfacePtr())) {
						fly->Clear_HTOL_Orbit();
					}
				}
				Coord const dest_coord = (NavCom->RTTI == RTTI_BUILDING && static_cast<BuildingClass const *>(NavCom)->Is_Multi_Dock())
					? static_cast<BuildingClass const *>(NavCom)->Docking_Coord_For(this)
					: NavCom->Destination_Coord();
				Locomotion->Move_To(dest_coord);
				Status = FLY_TO_LZ;
				return(1);
			}
			break;

		/*
		**	Fly toward target.
		*/
		case FLY_TO_LZ:
			if (Ammo == 0) {
				if (Class->IsHTOL) {
					HTOL_Return_To_Base();
					return(1);
				}
				BuildingClass * building = NULL;
				for (i = 0; i < Class->Dock.Count(); i++) {
					building = Find_Docking_Bay(Class->Dock[i], false);
					if (building != NULL) {
						break;
					}
				}

				if (building != NULL) {
					Override_Mission(MISSION_ENTER, NULL, building);
					Status = VALIDATE_LZ;
					return(1);
				}
			}

			if (Ammo != 0 && TClass->IsCanPassiveAcquire) {
				ObjectClass *threat = Greatest_Threat(THREAT_AREA, PositionCoord, false)->As_ObjectClass();
				if (threat != NULL) {
					Override_Mission(MISSION_ATTACK, threat, NULL);
					Status = VALIDATE_LZ;
					return(1);
				}
			}

			if (CurrentPath != PATH_NONE) {
				bool proceed_to_wp = false;
				if (NavCom != NULL) {
					Coord tar_coord = NavCom->Center_Coord();
					Coord here_coord = PositionCoord;
					proceed_to_wp = Coord(here_coord.X, here_coord.Y, 0).Distance_To(Coord(tar_coord.X, tar_coord.Y, 0)) < CELL_LEPTON;
				} else {
					proceed_to_wp = true;
				}
				if (proceed_to_wp) {
					WaypointClass * wp = PlayerPtr->Paths[CurrentPath]->Get_Waypoint(NextWaypoint);
					WaypointClass * nwp = PlayerPtr->Paths[CurrentPath]->Get_Next_Waypoint(wp);
					Execute_Waypoint_Path(nwp);
				}
			}

			if (!Locomotion->Is_Moving()) {
				if (Is_Movement_Paused(*this)) {
					return(1);
				}
				Status = IDLE;
			} else {
				Coord const nav_dest = (NavCom != NULL && NavCom->RTTI == RTTI_BUILDING && static_cast<BuildingClass const *>(NavCom)->Is_Multi_Dock())
					? static_cast<BuildingClass const *>(NavCom)->Docking_Coord_For(this)
					: (NavCom != NULL ? NavCom->Destination_Coord() : COORD_NONE);
				if (!Class->IsHTOL && NavCom != NULL && !Cell_Seems_Ok(nav_dest, true)) {
					Status = VALIDATE_LZ;
				} else {
					Status = LAND;
				}
			}
			return(1);

		case IDLE:
			Enter_Idle_Mode();
			return(1);

		/*
		**	Land on target.
		*/
		case LAND:
			if (!Locomotion->Is_Moving()) {
				if (Is_Movement_Paused(*this)) {
					return(1);
				}
				Status = IDLE;
			} else {
				if (!Class->IsHTOL && NavCom != NULL) {
					Coord const nav_dest = (NavCom->RTTI == RTTI_BUILDING && static_cast<BuildingClass const *>(NavCom)->Is_Multi_Dock())
						? static_cast<BuildingClass const *>(NavCom)->Docking_Coord_For(this)
						: NavCom->Destination_Coord();
					if (!Cell_Seems_Ok(nav_dest, true)) {
						Status = VALIDATE_LZ;
					}
				}
			}
			return(1);

		default:
			break;
	}

	return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
}


/***********************************************************************************************
 * AircraftClass::Enter_Idle_Mode -- Gives the aircraft an appropriate mission.                *
 *                                                                                             *
 *    Use this routine when the mission for the aircraft is in doubt. This routine will find   *
 *    an appropriate mission for the aircraft and dispatch it.                                 *
 *                                                                                             *
 * INPUT:   initial  -- Is this called when the unit just leaves a factory or is initially     *
 *                      or is initially placed on the map?                                     *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/05/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool AircraftClass::Enter_Idle_Mode(bool initial, bool resume_waypoint)
{
	if (Has_Suspended_Mission()) {
		Restore_Mission();
		if (CurrentMission == MISSION_PATROL) {
			Status = 0;
			IsLockedStraight = false;
		}
		return(false);
	}

	// A craft with queued points left flies on instead of resting.
	if (!initial && Fly_To_Next_Queued()) {
		Assign_Mission(MISSION_MOVE);
		if (Ready_To_Commence()) {
			Commence();
		}
		return(false);
	}

	if (SpawnOwner != NULL && !IsKamikaze) {
		if (SpawnOwner->IsActive && !SpawnOwner->IsInLimbo) {
			Assign_Target(NULL);
			Assign_Mission(MISSION_MOVE);
			Assign_Destination(SpawnOwner);
			if (Ready_To_Commence()) {
				Commence();
			}
			return(true);
		}
		SpawnOwner = NULL;
	}

	bool result = BASECLASS::Enter_Idle_Mode(initial, resume_waypoint);

	MissionType mission = (House->Is_Human_Player() || Team || !Is_Weapon_Equipped()) ? MISSION_GUARD : MISSION_GUARD_AREA;

	int landingalt = Landing_Altitude();
	bool const carryall_docking = Mission == MISSION_ENTER || MissionQueue == MISSION_ENTER || In_Radio_Contact() != NULL
		|| (NavCom != NULL && NavCom->What_Am_I() == RTTI_BUILDING);
	if (CarryallRules::Holds_Loaded_Water_Hover(
		Class->IsCarryall,
		Has_Toted_Vehicle(),
		Is_Over_Open_Water(),
		true,
		Team != NULL,
		IsALoaner,
		carryall_docking,
		RuleGate::Aircraft_Water_Hover())) {
		WaterHoverTicks = 0;
		Assign_Destination(NULL);
		if (HeightAGL < Class->Flight_Level()) {
			Locomotion->Move_To(PositionCoord);
			if (FlyLocomotionClass * fly = dynamic_cast<FlyLocomotionClass *>(Locomotion.GetInterfacePtr())) {
				fly->Take_Off();
			}
		}
		mission = MISSION_GUARD;
	} else if (In_Which_Layer() == LAYER_GROUND || HeightAGL <= landingalt) {
		if (IsALoaner) {
			if (Cargo.Is_Something_Attached()) {

				/*
				**	In the case of a computer controlled helicopter that hold passengers,
				**	don't unload when landing. Wait for specific instructions from the
				**	controlling team.
				*/
				if (Team != NULL) {
					mission = MISSION_GUARD;
				} else {
					mission = MISSION_UNLOAD;
				}
			} else if (Team == NULL) {
				mission = MISSION_RETREAT;
			}
		} else {
			if (Class->IsHTOL && !In_Radio_Contact() && Team == NULL && !IonStormClass::Is_Ion_Storm_Active() && Find_Free_Airstrip() != NULL) {
				mission = HTOL_Return_To_Base() ? MISSION_ENTER : MISSION_GUARD;
			} else {
				Assign_Destination(NULL);
				Assign_Target(NULL);
				if (!House->Is_Human_Player() && Team == NULL && Is_Weapon_Equipped()) {
					mission = MISSION_GUARD_AREA;
				} else {
					mission = MISSION_GUARD;
				}
			}
		}
	} else if (Holds_Hover() && !((Ammo && TarCom != NULL && Mission == MISSION_ATTACK) || MissionQueue == MISSION_ATTACK)) {

		/*
		**	HoverInPlace=: hold the height where the move or attack ended and guard from there.
		*/
		Assign_Destination(NULL);
		mission = MISSION_GUARD;
		DebugString("[HOVER] frame=%d %s #%d guards in the air agl=%d ammo=%d\n", (int)Frame, Class->Name(), Fetch_ID(), HeightAGL, Ammo);
	} else {
		bool assign_move = false;
		MissionType move_mission;
		if (Cargo.Is_Something_Attached()) {
			if (IsALoaner) {
				if (Team != NULL) {
					mission = MISSION_GUARD;
				} else if (Class->IsDropship && ArchiveTarget != NULL) {
					// Keep Orbital Drop / loaned dropships steered toward their intended drop zone
					// instead of diverting them to a random Good_LZ() building across the map.
					mission = MISSION_MOVE;
					Assign_Destination(New_LZ(ArchiveTarget));
				} else {
					mission = MISSION_UNLOAD;
					Assign_Destination(Good_LZ());
				}
			} else {
				move_mission = MISSION_MOVE;
				assign_move = true;
			}
		} else {

			/*
			**	If this transport is a loaner and part of a team, then remove it from
			**	the team it is attached to.
			*/
			if ((IsALoaner && House->Is_Human_Player()) || (!House->Is_Human_Player() && !Class->MaxAmmo)) {
				if (Team != NULL && Team->Has_Entered_Map()) {
					Team->Remove(this);
				}
			}

			if (PrimaryWeapon != NULL) {

				/*
				**	Weapon equipped helicopters that run out of ammo and were
				**	brought in as reinforcements will leave the map.
				*/
				if (IsALoaner) {

					/*
					**	If it has no ammo, then break off of the team and leave the map.
					**	If it can fight, then give it fighting orders.
					*/
					AbstractClass * area = (Ammo != 0) ? SuperClass::Support_Next_Target(this) : NULL;
					if (area != NULL) {
						if (area == ArchiveTarget) {
							ArchiveTarget = NULL;	// The centre is struck once; after that the craft leaves.
						}
						Assign_Target(area);
						mission = MISSION_ATTACK;
					} else if (Ammo == 0 || (Team == NULL && SuperWeaponTypeClass::Is_Support_Aircraft(Class))) {
						if (Team != NULL) Team->Remove(this);
						mission = MISSION_RETREAT;
					} else {
						if (Team == NULL) {
							mission = MISSION_HUNT;
						}
					}

				} else if (Ammo && TarCom != NULL && Mission == MISSION_ATTACK || MissionQueue == MISSION_ATTACK) {
					mission = MISSION_ATTACK;
				} else if (In_Air() || (Class->IsHTOL && HeightAGL > 0)) {
					if (Class->IsHTOL) {
						if (IsLocked || Team == NULL) {
							Coord const fallback_anchor = (ArchiveTarget != NULL) ? ArchiveTarget->Center_Coord() : PositionCoord;
							mission = HTOL_Return_To_Base(fallback_anchor) ? MISSION_ENTER : MISSION_GUARD;
						}
					} else if (NavCom == NULL || (CurrentMission != MISSION_MOVE && CurrentMission != MISSION_ENTER)) {
						if (Class->Dock.Count() > 0 && (IsLocked || Team == NULL)) {

							/*
							**	Normal aircraft try to find a good landing spot to rest.
							*/
							BuildingClass * building = NULL;
							for (int i = 0; i < Class->Dock.Count(); i++) {
								building = Find_Docking_Bay(Class->Dock[i], false, false);
								if (building) break;
							}
							Assign_Destination(NULL);
							if (building && Transmit_Message(RADIO_HELLO, building) == RADIO_ROGER) {
								Assign_Destination(building);
								mission = MISSION_ENTER;
							} else {
								move_mission = MISSION_MOVE;
								assign_move = true;
							}
						}
					}
				}
			} else {
				if (Team != NULL) return(false);

				if (Class->IsHTOL) {
					Coord const fallback_anchor = (ArchiveTarget != NULL) ? ArchiveTarget->Center_Coord() : PositionCoord;
					mission = HTOL_Return_To_Base(fallback_anchor) ? MISSION_ENTER : MISSION_GUARD;
				} else {
					move_mission = MISSION_MOVE;
					assign_move = true;
				}
			}
		}

		if (assign_move) {
			Assign_Destination(Good_LZ());
			mission = move_mission;
		}
	}

	Assign_Mission(mission);
	if (Ready_To_Commence()) {
		Commence();
	}

	return(result);
}


#ifdef _DEBUG
/***********************************************************************************************
 * AircraftClass::Debug_Dump -- Displays the status of the aircraft to the mono monitor.       *
 *                                                                                             *
 *    This displays the current status of the aircraft class to the mono monitor. By this      *
 *    display bugs may be tracked down or prevented.                                           *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/02/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void AircraftClass::Debug_Dump(MonoClass * mono) const
{
	mono->Set_Cursor(0, 0);
	mono->Set_Cursor(1, 11);mono->Printf("%3d", AttacksRemaining);

	BASECLASS::Debug_Dump(mono);
}
#endif


/***********************************************************************************************
 * AircraftClass::Active_Click_With -- Handles clicking over specified object.                 *
 *                                                                                             *
 *    This routine is used when the player clicks over the speicifed object. It will assign    *
 *    the appropriate mission to the aircraft.                                                 *
 *                                                                                             *
 * INPUT:   action   -- The action that was nominally determined by the What_Action function.  *
 *                                                                                             *
 *          object   -- The object over which the mouse was clicked.                           *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   This routine will alter the game sequence and causes an event packet to be      *
 *             propagated to all connected machines.                                           *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool AircraftClass::Active_Click_With(ActionType action, ObjectClass * object, bool is_waypoint)
{
	action = What_Action(object, is_waypoint);

	switch (action) {

		case ACTION_TOTE:
			Player_Assign_Mission(MISSION_MOVE, NULL, object);
			return(true);

		case ACTION_NOMOVE:
			return(false);

		case ACTION_ENTER:
			Player_Assign_Mission(MISSION_ENTER, NULL, object);
			return(true);

		case ACTION_SELF:
			Player_Assign_Mission(MISSION_UNLOAD, NULL, NULL);
			return(true);

		default:
			break;
	}

	return(BASECLASS::Active_Click_With(action, object, is_waypoint));
}


/***********************************************************************************************
 * AircraftClass::Active_Click_With -- Handles clicking over specified cell.                   *
 *                                                                                             *
 *    This routine is used when the player clicks the mouse of the specified cell. It will     *
 *    assign the appropriate mission to the aircraft.                                          *
 *                                                                                             *
 * INPUT:   action   -- The action nominally determined by What_Action().                      *
 *                                                                                             *
 *          cell     -- The cell over which the mouse was clicked.                             *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   This routine will affect the game sequence and causes an event object to be     *
 *             propagated to all connected machines.                                           *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool AircraftClass::Active_Click_With(ActionType action, Cell const & cell, bool is_waypoint)
{
	return(BASECLASS::Active_Click_With(action, cell, is_waypoint));
}


/***********************************************************************************************
 * AircraftClass::Player_Assign_Mission -- Handles player input to assign a mission.           *
 *                                                                                             *
 *    This routine is called as a result of player input with the intent to change the         *
 *    mission of the aircraft.                                                                 *
 *                                                                                             *
 * INPUT:   mission  -- The mission requested of the aircraft.                                 *
 *                                                                                             *
 *          target   -- The value to assign to the aircraft's targeting computer.              *
 *                                                                                             *
 *          dest.    -- The value to assign to the aircraft's navigation computer.             *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   The mission specified will be executed at an indeterminate future game frame.   *
 *             This is controlled by net/modem propagation delay.                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void AircraftClass::Player_Assign_Mission(MissionType mission, AbstractClass * target, AbstractClass * destination)
{
	UnitChatter::Note_Order(this, mission, target, destination);
	if (AllowVoice) {
		if (mission == MISSION_ATTACK) {
			Response_Attack();
		} else if (!Response_Order(mission)) {
			Response_Move();
		}
	}
	if (mission == MISSION_MOVE && (Keyboard->Down(Options.KeyQueueMove1) || Keyboard->Down(Options.KeyQueueMove2) || Hud_Queue_Move())) {
		mission = MISSION_QMOVE;
		target = NULL;
	}
	TargetClass dest(destination);
	TargetClass targ(target);
	Queue_Mission(TargetClass(this), mission, targ, dest);
}


/// <summary>
/// Takes a player's queued move order.
/// A craft already flying a move keeps it and adds the point to its route; any other starts on the point at once.
/// </summary>
/// <param name="destination">The point to add.</param>
void AircraftClass::Queue_Flight(AbstractClass * destination)
{
	MissionType const order = (MissionQueue != MISSION_NONE) ? MissionQueue : CurrentMission;

	if (order == MISSION_MOVE && (NavCom != NULL || NavQueue.Count() > 0)) {
		Assign_Target(NULL);
		Queue_Navigation_List(destination);
		return;
	}

	Assign_Mission(MISSION_MOVE);
	Clear_Navigation_List();
	Assign_Target(NULL);
	Assign_Destination(destination);
}


/// <summary>
/// Does a player's craft have points left to fly to? A computer's craft uses the list for its guard post instead.
/// </summary>
bool AircraftClass::Has_Queued_Flight(void) const
{
	return(Team == NULL && NavQueue.Count() > 0 && House->Is_Human_Player());
}


/// <summary>
/// Makes the next queued point that can be flown to the destination.
/// </summary>
/// <returns>bool; Does the craft have a new destination?</returns>
bool AircraftClass::Fly_To_Next_Queued(void)
{
	if (!Has_Queued_Flight()) {
		return(false);
	}

	// Assign_Destination refuses a target in the air, so each entry is tried once.
	for (int tries = NavQueue.Count(); tries > 0; tries--) {
		NavCom = NULL;	// Set directly: clearing it through Assign_Destination would stop the craft in the air.
		Handle_Navigation_List();
		if (NavCom != NULL) {
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Turns the craft toward its next queued point once it is over the present one.
/// </summary>
/// <returns>bool; Did the craft take up the next point?</returns>
bool AircraftClass::Passes_Queued_Point(void)
{
	if (!Has_Queued_Flight() || NavCom == NULL || (CurrentPath != PATH_NONE && Path_Decides_Flight()) || MissionQueue != MISSION_NONE) {
		return(false);
	}

	// A carryall sent to a vehicle lifts it before it flies on.
	if (Class->IsCarryall && NavCom->RTTI == RTTI_UNIT && !Has_Toted_Vehicle()) {
		return(false);
	}

	int const reach = Class->IsHTOL ? HTOL::ORBIT_RADIUS_LEPTONS : CELL_LEPTON;
	if (::Distance(Point2D(Center_Coord()), Point2D(NavCom->Center_Coord())) > reach) {
		return(false);
	}
	return(Fly_To_Next_Queued());
}


/// <summary>
/// Reports whether a building is a helipad, airstrip or depot that would take this craft but now serves another.
/// The automatic dock search does not ask this; it keeps to free docks.
/// </summary>
bool AircraftClass::Is_Busy_Dock_For_Me(BuildingClass const * building) const
{
	if (building == NULL || building->Has_Free_Dock(this) || Cargo.Is_Something_Attached() || building->Cargo.Is_Something_Attached()) {
		return(false);
	}
	if (!building->House->Is_Ally(this) || !building->IsOn || building->StunDuration > 0
		|| building->Mission == MISSION_CONSTRUCTION || building->Mission == MISSION_DECONSTRUCTION || building->BState == BSTATE_CONSTRUCTION) {
		return(false);
	}
	if (building->Class->IsCanUnitRepair) {
		return(true);
	}
	bool const listed = Class->Dock.Is_In_List(building->Class);
	return((building->Class->IsHelipad && CarryallRules::Can_Dock_Helipad(true, Class->IsHTOL, listed))
		|| (building->Class->IsAirstrip && CarryallRules::Can_Dock_Airstrip(true, Class->IsHTOL, listed)));
}


/***********************************************************************************************
 * AircraftClass::What_Action -- Determines what action to perform.                            *
 *                                                                                             *
 *    This routine is used to determine what action will likely be performed if the mouse      *
 *    were clicked over the object specified. The display system calls this routine to         *
 *    control the mouse shape.                                                                 *
 *                                                                                             *
 * INPUT:   target   -- Pointer to the object that the mouse is currently over.                *
 *                                                                                             *
 * OUTPUT:  Returns with the action that will occur if the mouse were clicked over the         *
 *          object specified.                                                                  *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
ActionType AircraftClass::What_Action(ObjectClass const * target, bool disallow_force) const
{
	ActionType action = BASECLASS::What_Action(target, disallow_force);

	if (Class->IsCarryall && House->Is_Player_Control()) {
		if (action == ACTION_SELECT || action == ACTION_NONE) {
			if (House->Is_Ally(target)) {
				if (!target->Is_Techno() || target->Owner_HouseClass()->Is_Ally(this)) {
					if (!Has_Toted_Vehicle() && target->RTTI == RTTI_UNIT) {
						UnitClass const * u = static_cast<UnitClass const *>(target);
						Cell const ucell = u->PositionCell;
						CellClass const * cptr = (ucell != CELL_NONE && Map.In_Radar(ucell)) ? &Map[ucell] : NULL;
						bool const under_bridge_not_on_bridge = (cptr != NULL) && cptr->IsUnderBridge && !u->IsOnBridge;
						if (CarryallRules::Can_Tote_Unit(
							true,
							u->TClass->HabitatTerms.IsLocked,
							u->IsSinking,
							u->IsFalling,
							u->CurrentTube != TUBE_NONE,
							false,
							under_bridge_not_on_bridge,
							true,
							u->TClass->Is_Naval_Water_Only())) {
							action = ACTION_TOTE;
						}
					}
				}
			}
		}
	}

	if (action == ACTION_NONE) {
		action = What_Action(target->Center_Coord().As_Cell(), false, disallow_force);
	}

	if (action == ACTION_SELF) {
		if (!Cargo.How_Many()) {
			// An empty transport shows the no-deploy cursor rather than none.
			action = (Class->Max_Passengers() > 0) ? ACTION_NO_DEPLOY : ACTION_NONE;
		} else if (!Can_Deploy_Now()) {
			action = ACTION_NO_DEPLOY;
		}
	}

	if (action == ACTION_ATTACK && PrimaryWeapon == NULL) {
		action = ACTION_NONE;
	}

	// A dock that serves somebody else still takes the order: the craft waits its turn or goes to another pad.
	if (House->Is_Player_Control() && (action == ACTION_SELECT || action == ACTION_MOVE) && target->RTTI == RTTI_BUILDING && Is_Busy_Dock_For_Me((BuildingClass const *)target)) {
		action = ACTION_ENTER;
	}

	/*
	**	Special return to friendly repair factory action.
	*/
	if (House->Is_Player_Control() && (action == ACTION_SELECT || action == ACTION_MOVE) && target->RTTI == RTTI_BUILDING) {
		BuildingClass * building = (BuildingClass *)target;
		if ((building->Class->IsCanUnitRepair || (building->Class->IsHelipad && !Class->IsHTOL) || (building->Class->IsAirstrip && Class->IsHTOL)) && building->Has_Free_Dock(this) && !building->Cargo.Is_Something_Attached()) {
			if (((AircraftClass *)this)->Transmit_Message(RADIO_CAN_LOAD, building) == RADIO_ROGER) {
				action = ACTION_ENTER;
			}
		}
	}

	if (Class->IsCarryall && action == ACTION_TOTE) {
		Cell cell = target->PositionCell;
		if (cell != CELL_NONE) {
			BuildingClass * building = (BuildingClass *)Map[cell].Cell_Building();
			if (building != NULL && building->Class->IsWeaponsFactory) {
				action = ACTION_NONE;
			}
		}

	}

	return(action);
}


/***********************************************************************************************
 * AircraftClass::What_Action -- Determines what action to perform.                            *
 *                                                                                             *
 *    This routine will determine what action would occur if the mouse were clicked over the   *
 *    cell specified. The display system calls this routine to determine what mouse shape      *
 *    to use.                                                                                  *
 *                                                                                             *
 * INPUT:   cell  -- The cell over which the mouse is currently positioned.                    *
 *                                                                                             *
 * OUTPUT:  Returns with the action that will be performed if the mouse were clicked at the    *
 *          specified cell location.                                                           *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
ActionType AircraftClass::What_Action(Cell const & cell, bool check_fog, bool disallow_force) const
{
	if (!House->Is_Player_Control()) {
		return(ACTION_NONE);
	}

	ActionType action = BASECLASS::What_Action(cell, check_fog, disallow_force);

	if (action == ACTION_ATTACK && PrimaryWeapon == NULL) {
		action = ACTION_NONE;
	}

	return(action);
}


/***********************************************************************************************
 * AircraftClass::Pose_Dir -- Fetches the natural landing facing.                              *
 *                                                                                             *
 *    Use this routine to get the desired facing the aircraft should assume when landing.      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the normal default facing the aircraft should have when landed.       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/19/1995 JLB : Created.                                                                 *
 *   03/04/1996 JLB : Fixed wing aircraft always face down the runway.                         *
 *=============================================================================================*/
Dir256 AircraftClass::Pose_Dir(void) const
{
	return(Rule->PoseDir);
}


/***********************************************************************************************
 * AircraftClass::Mission_Attack -- Handles the attack mission for aircraft.                   *
 *                                                                                             *
 *    This routine is the state machine that handles the attack mission for aircraft. It will  *
 *    handling homing in on and firing on the target in the aircraft's targeting computer.     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of game ticks to pass before this routine must be called   *
 *          again.                                                                             *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/19/1995 JLB : Created.                                                                 *
 *   09/22/1995 JLB : Fixes brain dead helicopter for Nod scen #7.                             *
 *=============================================================================================*/
namespace {

enum HTOLAttackStatus {
	HTOL_STATUS_AIR_CHASE = 11,
	HTOL_STATUS_AIR_BREAKOFF = 12
};

void Air_Target_Velocity_Q8(AbstractClass const * target, int & vx_q8, int & vy_q8)
{
	vx_q8 = 0;
	vy_q8 = 0;
	if (target == NULL) {
		return;
	}
	FootClass const * const foot = target->As_FootClass();
	if (foot == NULL || foot->Locomotion == NULL) {
		return;
	}
	if (FlyLocomotionClass const * const fly = dynamic_cast<FlyLocomotionClass const *>(foot->Locomotion.GetInterfacePtr())) {
		if (fly->Has_Flight_Vel()) {
			vx_q8 = fly->Vel_X_Q8();
			vy_q8 = fly->Vel_Y_Q8();
			return;
		}
	}
	int const spd = const_cast<FootClass *>(foot)->Locomotion->Apparent_Speed();
	if (spd <= 0) {
		return;
	}
	int fx = 0;
	int fy = 0;
	FlightDynamics::Heading_Unit_Q12(static_cast<uint16_t>(foot->PrimaryFacing.Current().As_Int() & 0xFFFF), fx, fy);
	vx_q8 = static_cast<int>((int64_t(fx) * spd * FlightDynamics::Q8) / FlightDynamics::Q12);
	vy_q8 = static_cast<int>((int64_t(fy) * spd * FlightDynamics::Q8) / FlightDynamics::Q12);
}

HTOL::PlayBounds Current_HTOL_Bounds(void)
{
	return(HTOL::Make_Play_Bounds(Map.PlayRect.Width, Map.LocalRect.X, Map.LocalRect.Y, Map.LocalRect.Width, Map.LocalRect.Height));
}

}


bool AircraftClass::Is_HTOL_Air_Attack(void) const
{
	return(Class != NULL && Class->IsHTOL && RuleGate::HTOL_Air_Combat() &&
		TarCom != NULL && TarCom->In_Air() && Ammo != 0 && Can_Engage_Air());
}


bool AircraftClass::Is_HTOL_Air_Chasing(void) const
{
	return(CurrentMission == MISSION_ATTACK && Status == HTOL_STATUS_AIR_CHASE && Is_HTOL_Air_Attack());
}


bool AircraftClass::Is_HTOL_Air_Breaking_Off(void) const
{
	return(CurrentMission == MISSION_ATTACK && Status == HTOL_STATUS_AIR_BREAKOFF && Is_HTOL_Air_Attack());
}


int AircraftClass::Do_MISSION_ATTACK(void)
{
	enum {
		VALIDATE_AZ,
		PICK_ATTACK_LOCATION,
		TAKE_OFF,
		FLY_TO_POSITION,
		FIRE_AT_TARGET,
		FIRE_AT_TARGET2,

		/*
		 * A strafing run is five shots -- the first is fired by FIRE_AT_TARGET, then one
		 * by each of these states, spaced by the weapon's rate of fire.
		 */
		STRAFE_SHOT2,
		STRAFE_SHOT3,
		STRAFE_SHOT4,
		STRAFE_LAST_SHOT,

		RETURN_TO_BASE,
		HTOL_AIR_CHASE = HTOL_STATUS_AIR_CHASE,
		HTOL_AIR_BREAKOFF = HTOL_STATUS_AIR_BREAKOFF
	};
	switch (Status) {

		/*
		**	Double check target and validate the attack zone.
		*/
		case VALIDATE_AZ:
			IsLockedStraight = false;
			SalvoShotsRemaining = 0;

			if (TarCom == NULL) {
				Status = RETURN_TO_BASE;
			} else {
				Status = PICK_ATTACK_LOCATION;
			}
			return(1);

		/*
		**	Pick a good location to attack from.
		*/
		case PICK_ATTACK_LOCATION:
			IsLockedStraight = false;
			Spend_Pending_Ammo();

			if (TarCom == NULL || Ammo == 0) {
				Status = RETURN_TO_BASE;
			} else if (Is_HTOL_Air_Attack()) {
				ActiveWeapon = Pick_Attack_Weapon();
				if (!Weapon_Can_Hit(TarCom, ActiveWeapon)) {
					Status = RETURN_TO_BASE;
				} else {
					Assign_Destination(TarCom);
					if (NavCom != NULL) {
						Status = HTOL_AIR_CHASE;
						return(1);
					}
					Status = RETURN_TO_BASE;
				}
			} else {
				if (Rule->AircraftGiveUpFrames > 0) {
					ActiveWeapon = Pick_Attack_Weapon();
				}
				Assign_Destination(Good_Fire_Location(TarCom));
				if (NavCom != NULL) {
					Status = FLY_TO_POSITION;
				} else {
					Status = RETURN_TO_BASE;
				}
			}
			break;

#if OBSOLETE
		/*
		**	Take off (if necessary).
		*/
		case TAKE_OFF:
			if (TarCom == NULL) {
				Status = RETURN_TO_BASE;
			} else {
				if (Process_Take_Off()) {
					Status = FLY_TO_POSITION;

					/*
					**	Break off radio contact with the helipad it is taking off from.
					*/
					if (In_Radio_Contact() && Map[Coord].Cell_Building() == Contact_With_Whom()) {
						Transmit_Message(RADIO_OVER_OUT);
					}

					/*
					**	Start flying toward the destination by skewing at first.
					**	As the flight progresses, the body will rotate to face
					**	the direction of travel.
					*/
					int diff = SecondaryFacing.Difference(Direction(NavCom));
					diff = Bound(diff, -DIR_STEP_2, DIR_STEP_2);
					PrimaryFacing = Dir256((int)SecondaryFacing.Current()+diff);
				}
				return(1);
			}
			break;
#endif

		/*
		**	Fly to attack location.
		*/
		case FLY_TO_POSITION:

			Spend_Pending_Ammo();
			IsLockedStraight = false;

			if (TarCom != NULL && Ammo) {

				if (Is_HTOL_Air_Attack()) {
					Status = PICK_ATTACK_LOCATION;
					return(1);
				}

				bool const shoot_in_motion = !Is_Strafe() && Can_Shoot_In_Motion();

				if (Is_Strafe()) {
					if (Is_Movement_Paused(*this)) {
						return(1);
					}
					if (Planar_Distance(TarCom) < Active_Weapon()->Range) {
						Status = FIRE_AT_TARGET;
						return(1);
					}
					Assign_Destination(TarCom);
				} else {
					if (shoot_in_motion) {
						SecondaryFacing.Set_Desired(Direction(TarCom));
						if (Can_Fire(TarCom, ActiveWeapon) == FIRE_OK) {
							IsToSpendAmmo = true;
							SalvoShotsRemaining = AirSalvo::Remaining_After_First_Shot(Class->Salvo, false);
							Fire_At(TarCom, ActiveWeapon);
							if (TarCom != NULL) Map[TarCom->Center_Coord()].Incoming(PositionCoord, true);
							if (SalvoShotsRemaining > 0) {
								Status = FIRE_AT_TARGET2;
							} else if (Class->Is_Curley_Shuffle()) {
								Status = PICK_ATTACK_LOCATION;
							} else {
								Spend_Pending_Ammo();
								Status = Ammo ? FIRE_AT_TARGET : RETURN_TO_BASE;
							}
							return(1);
						}
					}
					if (!Locomotion->Is_Moving_Now()) {
						if (Is_Movement_Paused(*this)) {
							return(1);
						}
						Status = FIRE_AT_TARGET;
						return(1);
					}
				}

				/*
				**	If the navcom was cleared mysteriously, then try to pick
				**	a new attack location. This is a likely event if the player
				**	clicks on a new target while in flight to an existing target.
				*/
				if (NavCom == NULL) {
					Status = PICK_ATTACK_LOCATION;
					return(1);
				}

				int distance = Planar_Distance(NavCom);// = Process_Fly_To(true, NavCom);

				if (distance < 2 * CELL_LEPTON) {
					SecondaryFacing.Set_Desired(Direction(TarCom));

					if (distance < 0x0010) {
						Status = FIRE_AT_TARGET;
						Assign_Destination(NULL);
					}
				} else {
					if (!shoot_in_motion) {
						SecondaryFacing.Set_Desired(DirType().Direction(Fire_Coord(0), NavCom->Center_Coord()));
					}
					return(1);
				}
			} else {
				Status = RETURN_TO_BASE;
			}
			return(1);

		/*
		**	Fire at the target.
		*/
		case FIRE_AT_TARGET:
			if (TarCom == NULL || Ammo == 0) {
				Status = RETURN_TO_BASE;
				return(1);
			}

			if (!Is_Strafe()) {
				PrimaryFacing.Set_Desired(Direction(TarCom));
				SecondaryFacing.Set_Desired(Direction(TarCom));
			}
			switch (Can_Fire(TarCom, ActiveWeapon)) {
				case FIRE_CLOAKED:
					Do_Uncloak();
					break;

				case FIRE_REARM:
					break;

				case FIRE_FACING:
					if (!Ammo) {
						Status = RETURN_TO_BASE;
					} else {
						if (In_Range(TarCom, ActiveWeapon) && !Is_Strafe()) {
							Status = Class->Is_Curley_Shuffle() ? PICK_ATTACK_LOCATION : FIRE_AT_TARGET;
						} else {
							Status = PICK_ATTACK_LOCATION;
						}
						if (Is_Strafe()) {
							return(Class->IsHTOL ? 10 : 45);
						}
					}
					break;

				case FIRE_OK:
					IsToSpendAmmo = true;
					SalvoShotsRemaining = AirSalvo::Remaining_After_First_Shot(Class->Salvo, Is_Strafe() != 0);
					if (In_Range(TarCom, ActiveWeapon)) {
						Fire_At(TarCom, ActiveWeapon);
					}
					if (TarCom != NULL) Map[TarCom->Center_Coord()].Incoming(PositionCoord, true);
					if (Is_Strafe()) {
						IsLockedStraight = true;
						if (SalvoShotsRemaining <= 0) {
							Status = FLY_TO_POSITION;
							return((Active_Weapon()->Range + 4 * CELL_LEPTON) / MapRules::Divisor(Class->MaxSpeed));
						}
						Status = (SalvoShotsRemaining == 1) ? STRAFE_LAST_SHOT : STRAFE_SHOT2;
					} else {
						if (SalvoShotsRemaining > 0) {
							Status = FIRE_AT_TARGET2;
						} else if (Class->Is_Curley_Shuffle()) {
							Status = PICK_ATTACK_LOCATION;
						} else {
							Spend_Pending_Ammo();
							Status = Ammo ? FIRE_AT_TARGET : RETURN_TO_BASE;
						}
						break;
					}
					return(Active_Weapon()->ROF);

				default:
					Log_Cant_Fire("FIRE_AT_TARGET");
					if (!Ammo) {
						Status = RETURN_TO_BASE;
					} else if (Rule->AircraftGiveUpFrames > 0 && !Weapon_Can_Hit(TarCom, ActiveWeapon) && Pick_Attack_Weapon() != ActiveWeapon) {
						Status = PICK_ATTACK_LOCATION;
					} else {
						if (!Is_Strafe()) {
							Status = FIRE_AT_TARGET2;
						}
					}
					break;
			}
			return(1);

		/*
		**	Fire at the target.
		*/
		case FIRE_AT_TARGET2:
			if (TarCom == NULL) {
				Status = RETURN_TO_BASE;
				return(1);
			}

			/*
			 * After a shot on the move the aircraft keeps flying to its attack spot. The second
			 * shot waits until the target is again safe to shoot on the move or the aircraft
			 * has stopped, when the original hover attack takes over.
			 */
			if (Fires_While_Moving() && Locomotion->Is_Moving_Now()) {
				if (!Can_Shoot_In_Motion()) {
					return(1);
				}
			} else {
				PrimaryFacing.Set_Desired(Direction(TarCom));
			}
			SecondaryFacing.Set_Desired(Direction(TarCom));
			switch (Can_Fire(TarCom, ActiveWeapon)) {
				case FIRE_CLOAKED:
					Do_Uncloak();
					break;

				case FIRE_REARM:
					break;

				case FIRE_FACING:
					if (!Ammo) {
						Status = RETURN_TO_BASE;
					} else if (Fires_While_Moving() && Locomotion->Is_Moving_Now()) {
						return(1);
					} else {
						if (In_Range(TarCom, ActiveWeapon) && !Is_Strafe()) {
							Status = Class->Is_Curley_Shuffle() ? PICK_ATTACK_LOCATION : FIRE_AT_TARGET;
						} else {
							Status = PICK_ATTACK_LOCATION;
						}
						if (Is_Strafe()) {
							return(Class->IsHTOL ? 10 : 45);
						}
					}
					break;

				case FIRE_OK:
					if (In_Range(TarCom, ActiveWeapon)) {
						Fire_At(TarCom, ActiveWeapon);
					}
					if (TarCom != NULL) Map[TarCom->Center_Coord()].Incoming(PositionCoord, true);
					if (SalvoShotsRemaining > 0) {
						SalvoShotsRemaining--;
					}
					if (SalvoShotsRemaining > 0) {
						break;
					}
					if (!Class->Is_Curley_Shuffle()) {
						Spend_Pending_Ammo();
					}

					if (Ammo) {
						Status = Class->Is_Curley_Shuffle() ? PICK_ATTACK_LOCATION : FIRE_AT_TARGET;
					} else {
						Status = RETURN_TO_BASE;
					}
					break;

				default:
					Log_Cant_Fire("FIRE_AT_TARGET2");
					if (!Ammo) {
						Status = RETURN_TO_BASE;
					} else if (Rule->AircraftGiveUpFrames > 0 && !Weapon_Can_Hit(TarCom, ActiveWeapon) && Pick_Attack_Weapon() != ActiveWeapon) {
						Status = PICK_ATTACK_LOCATION;
					} else {
						if (!In_Range(TarCom, ActiveWeapon)) {
							Status = PICK_ATTACK_LOCATION;
						} else {
							Status = Class->Is_Curley_Shuffle() ? PICK_ATTACK_LOCATION : FIRE_AT_TARGET;
						}
					}
					break;
			}
			break;

		case STRAFE_SHOT2:
			if (TarCom == NULL) {
				Status = RETURN_TO_BASE;
				return(1);
			}
			switch (Can_Fire(TarCom, ActiveWeapon)) {
				case FIRE_OK:
				case FIRE_FACING:
				case FIRE_CLOAKED:
					break;

				case FIRE_RANGE:
					Assign_Destination(TarCom);
					break;

				default:
					if (!Ammo) {
						Status = RETURN_TO_BASE;
						IsLockedStraight = false;
					}
					return(1);
			}
			if (In_Range(TarCom, ActiveWeapon)) {
				Fire_At(TarCom, ActiveWeapon);
			}
			if (TarCom != NULL) {
				Map[TarCom->Center_Coord()].Incoming(PositionCoord, true);
				Assign_Destination(TarCom);
			}
			if (SalvoShotsRemaining > 0) {
				SalvoShotsRemaining--;
				Status = (SalvoShotsRemaining <= 1) ? STRAFE_LAST_SHOT : STRAFE_SHOT2;
			} else {
				Status = STRAFE_SHOT3;
			}
			return(Active_Weapon()->ROF);

		case STRAFE_SHOT3:
			if (TarCom == NULL) {
				Status = RETURN_TO_BASE;
				return(1);
			}
			switch (Can_Fire(TarCom, ActiveWeapon)) {
				case FIRE_OK:
				case FIRE_FACING:
				case FIRE_CLOAKED:
					break;

				case FIRE_RANGE:
					Assign_Destination(TarCom);
					break;

				default:
					if (!Ammo) {
						Status = RETURN_TO_BASE;
						IsLockedStraight = false;
					}
					return(1);
			}
			if (In_Range(TarCom, ActiveWeapon)) {
				Fire_At(TarCom, ActiveWeapon);
			}
			if (TarCom != NULL) {
				Map[TarCom->Center_Coord()].Incoming(PositionCoord, true);
				Assign_Destination(TarCom);
			}
			Status = STRAFE_SHOT4;
			return(Active_Weapon()->ROF);

		case STRAFE_SHOT4:
			if (TarCom == NULL) {
				Status = RETURN_TO_BASE;
				return(1);
			}
			switch (Can_Fire(TarCom, ActiveWeapon)) {
				case FIRE_OK:
				case FIRE_FACING:
				case FIRE_CLOAKED:
					break;

				case FIRE_RANGE:
					Assign_Destination(TarCom);
					break;

				default:
					if (!Ammo) {
						Status = RETURN_TO_BASE;
						IsLockedStraight = false;
					}
					return(1);
			}
			if (In_Range(TarCom, ActiveWeapon)) {
				Fire_At(TarCom, ActiveWeapon);
			}
			if (TarCom != NULL) {
				Map[TarCom->Center_Coord()].Incoming(PositionCoord, true);
				Assign_Destination(TarCom);
			}
			Status = STRAFE_LAST_SHOT;
			return(Active_Weapon()->ROF);

		case STRAFE_LAST_SHOT:
			if (TarCom == NULL) {
				Status = RETURN_TO_BASE;
				return(1);
			}
			switch (Can_Fire(TarCom, ActiveWeapon)) {
				case FIRE_OK:
				case FIRE_FACING:
				case FIRE_RANGE:
				case FIRE_CLOAKED:
					if (In_Range(TarCom, ActiveWeapon)) {
						Fire_At(TarCom, ActiveWeapon);
					}
					if (TarCom != NULL) Map[TarCom->Center_Coord()].Incoming(PositionCoord, true);
					SalvoShotsRemaining = 0;
					Status = FLY_TO_POSITION;
					return((Active_Weapon()->Range + 4 * CELL_LEPTON) / MapRules::Divisor(Class->MaxSpeed));

				default:
					if (!Ammo) {
						Status = RETURN_TO_BASE;
						IsLockedStraight = false;
					}
					break;
			}
			return(1);

		/*
		**	Fly back to landing spot.
		*/
		case RETURN_TO_BASE:

			IsLockedStraight = false;
			Spend_Pending_Ammo();
			/*
			**	Break off of firing at the target if there is no more
			**	point in attacking it this mission. The player will
			**	reassign a target for the next mission.
			*/
			if (!Ammo) {
				if (IsALoaner || House->Is_Human_Player() || (Class->IsHTOL && RuleGate::HTOL_Air_Combat())) {
					Assign_Target(NULL);
				}
			} else if (TarCom != NULL) {
				Status = PICK_ATTACK_LOCATION;
				return(1);
			}

			IsLockedStraight = false;
			// An order given while the heading was locked is still queued, and Enter_Idle_Mode would replace it.
			if (MissionQueue != MISSION_NONE) {
				return(1);
			}
			if (Class->IsHTOL) {
				HTOLWantsDock = true;
			}
			Assign_Destination(NULL);
			Enter_Idle_Mode();
			return(1);

		case HTOL_AIR_CHASE:
		{
			IsLockedStraight = false;
			if (TarCom == NULL || Ammo == 0) {
				Spend_Pending_Ammo();
				Status = RETURN_TO_BASE;
				return(1);
			}
			if (!TarCom->In_Air() || !Class->IsHTOL || !RuleGate::HTOL_Air_Combat()) {
				Spend_Pending_Ammo();
				Status = PICK_ATTACK_LOCATION;
				return(1);
			}
			if (!Weapon_Can_Hit(TarCom, ActiveWeapon)) {
				ActiveWeapon = Pick_Attack_Weapon();
				if (!Weapon_Can_Hit(TarCom, ActiveWeapon)) {
					Spend_Pending_Ammo();
					Status = RETURN_TO_BASE;
					return(1);
				}
			}
			if (Is_Movement_Paused(*this)) {
				return(1);
			}
			if (NavCom != TarCom) {
				Assign_Destination(TarCom);
				if (NavCom == NULL) {
					Spend_Pending_Ammo();
					Status = RETURN_TO_BASE;
					return(1);
				}
			}
			FlyLocomotionClass * const fly = dynamic_cast<FlyLocomotionClass *>(Locomotion.GetInterfacePtr());
			if (fly == NULL || fly->HTOL_Phase() != HTOL_NONE || fly->HTOL_Is_Taxiing() ||
				fly->Is_Taking_Off_Now() || HeightAGL < Class->Flight_Level() / 2) {
				return(1);
			}

			int self_vx = 0;
			int self_vy = 0;
			Air_Target_Velocity_Q8(this, self_vx, self_vy);
			int tgt_vx = 0;
			int tgt_vy = 0;
			Air_Target_Velocity_Q8(TarCom, tgt_vx, tgt_vy);
			int fx = 0;
			int fy = 0;
			FlightDynamics::Heading_Unit_Q12(static_cast<uint16_t>(PrimaryFacing.Current().As_Int() & 0xFFFF), fx, fy);
			int tfx = 0;
			int tfy = 0;
			int tgt_id = 0;
			int tgt_ammo = 0;
			if (TechnoClass const * const ttech = TarCom->As_TechnoClass()) {
				FlightDynamics::Heading_Unit_Q12(static_cast<uint16_t>(ttech->PrimaryFacing.Current().As_Int() & 0xFFFF), tfx, tfy);
				tgt_id = ttech->Fetch_ID();
				tgt_ammo = std::max(0, ttech->Ammo);
			}
			int const self_id = Fetch_ID();
			int const ammo_sum = std::max(0, Ammo) + tgt_ammo;
			HTOL::Vec3 const self_v = HTOL::To_Vec3(Center_Coord());
			HTOL::Vec3 const tgt_v = HTOL::To_Vec3(TarCom->Center_Coord());
			HTOL::AirGeometry const air_g = HTOL::Compute_Air_Geometry(
				self_v, self_vx, self_vy, fx, fy, tgt_v, tgt_vx, tgt_vy, tfx, tfy);
			if (HTOL::Should_Break_Off(
					self_v, self_vx, self_vy, fx, fy,
					tgt_v, tgt_vx, tgt_vy, tfx, tfy,
					self_id, tgt_id, ammo_sum)) {
				HTOL::Vec3 const bp = HTOL::Air_Breakoff_Point(
					self_v, fx, fy, tgt_v, tgt_vx, tgt_vy, tfx, tfy,
					self_id, tgt_id, ammo_sum, Current_HTOL_Bounds());
				Coord break_coord(bp.X, bp.Y, Map.Get_Height_GL(Coord(bp.X, bp.Y, 0)) + Class->Flight_Level());
				fly->Begin_HTOL_Air_Breakoff(break_coord);
				Status = HTOL_AIR_BREAKOFF;
				return(1);
			}

			if (In_Range(TarCom, ActiveWeapon)) {
				switch (Can_Fire(TarCom, ActiveWeapon)) {
					case FIRE_CLOAKED:
						Do_Uncloak();
						break;

					case FIRE_OK:
						if (!IsToSpendAmmo) {
							IsToSpendAmmo = true;
							SalvoShotsRemaining = AirSalvo::Remaining_After_First_Shot(Class->Salvo, Is_Strafe() != 0);
						} else if (SalvoShotsRemaining > 0) {
							SalvoShotsRemaining--;
						}
						Fire_At(TarCom, ActiveWeapon);
						if (TarCom != NULL) {
							Map[TarCom->Center_Coord()].Incoming(PositionCoord, true);
						}
						if (SalvoShotsRemaining <= 0) {
							Spend_Pending_Ammo();
							if (Ammo == 0 || TarCom == NULL) {
								Status = RETURN_TO_BASE;
								return(1);
							}
							if (!HTOL::Has_Tail_Advantage(air_g) && Planar_Distance(TarCom) < (5 * CELL_LEPTON) / 2 && air_g.Closing > 0) {
								HTOL::Vec3 const bp = HTOL::Air_Breakoff_Point(
									self_v, fx, fy, tgt_v, tgt_vx, tgt_vy, tfx, tfy,
									self_id, tgt_id, std::max(0, Ammo) + tgt_ammo, Current_HTOL_Bounds());
								Coord break_coord(bp.X, bp.Y, Map.Get_Height_GL(Coord(bp.X, bp.Y, 0)) + Class->Flight_Level());
								fly->Begin_HTOL_Air_Breakoff(break_coord);
								Status = HTOL_AIR_BREAKOFF;
								return(1);
							}
						}
						break;

					default:
						break;
				}
			}
			return(1);
		}

		case HTOL_AIR_BREAKOFF:
		{
			IsLockedStraight = false;
			if (TarCom == NULL || Ammo == 0) {
				Spend_Pending_Ammo();
				Status = RETURN_TO_BASE;
				return(1);
			}
			if (!TarCom->In_Air() || !Class->IsHTOL || !RuleGate::HTOL_Air_Combat()) {
				Spend_Pending_Ammo();
				Status = PICK_ATTACK_LOCATION;
				return(1);
			}
			if (Is_Movement_Paused(*this)) {
				return(1);
			}
			int fx = 0;
			int fy = 0;
			FlightDynamics::Heading_Unit_Q12(static_cast<uint16_t>(PrimaryFacing.Current().As_Int() & 0xFFFF), fx, fy);
			int tfx = 0;
			int tfy = 0;
			if (TechnoClass const * const ttech = TarCom->As_TechnoClass()) {
				FlightDynamics::Heading_Unit_Q12(static_cast<uint16_t>(ttech->PrimaryFacing.Current().As_Int() & 0xFFFF), tfx, tfy);
			}
			FlyLocomotionClass * const fly = dynamic_cast<FlyLocomotionClass *>(Locomotion.GetInterfacePtr());
			if (fly == NULL || HTOL::Should_End_Breakoff(
					HTOL::To_Vec3(Center_Coord()),
					fx, fy,
					HTOL::To_Vec3(fly->HTOL_Anchor()),
					HTOL::To_Vec3(TarCom->Center_Coord()),
					tfx, tfy)) {
				Status = HTOL_AIR_CHASE;
			}
			return(1);
		}

		default:
			// Retaliation via Override_Mission can enter MISSION_ATTACK with a non-attack Status (e.g. obsolete TAKE_OFF=2).
			if (Class->IsHTOL && RuleGate::HTOL_Air_Combat()) {
				Status = VALIDATE_AZ;
				return(1);
			}
			break;
	}

	return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
}


/***********************************************************************************************
 * AircraftClass::New_LZ -- Find a good landing zone.                                          *
 *                                                                                             *
 *    Use this routine to locate a good landing zone that is nearby the location specified.    *
 *    By using this routine it is possible to assign the same landing zone to several          *
 *    aircraft and they will land nearby without conflict.                                     *
 *                                                                                             *
 * INPUT:   oldlz -- Target value of desired landing zone (usually a cell target value).       *
 *                                                                                             *
 * OUTPUT:  Returns with the new good landing zone. It might be the same value passed in.      *
 *                                                                                             *
 * WARNINGS:   The landing zone might be a goodly distance away from the ideal if there is     *
 *             extensive blocking terrain in the vicinity.                                     *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
AbstractClass * AircraftClass::New_LZ(AbstractClass * oldlz) const
{
	if (oldlz != NULL && (Team == NULL || !Team->Is_Leaving_Map()) && (!Is_LZ_Clear(oldlz) || !Cell_Seems_Ok(oldlz->Destination_Coord().As_Cell()))) {
		Coord coord = oldlz->Center_Coord();

		if (Class->IsDropship) {
			Cell const anchor = coord.As_Cell();
			std::vector<DropLZ::CellCoord> reserved;
			reserved.reserve((size_t)Aircraft.Count());
			for (int i = 0; i < Aircraft.Count(); i++) {
				AircraftClass const * other = Aircraft[i];
				if (other == NULL || other == this || !other->IsActive || other->IsInLimbo || other->Strength <= 0) {
					continue;
				}
				if (other->NavCom != NULL && other->NavCom->RTTI == RTTI_CELL) {
					Cell const nav = other->NavCom->Center_Coord().As_Cell();
					reserved.push_back(DropLZ::CellCoord{ nav.X, nav.Y });
				} else if (other->Class->IsDropship && (other->HeightAGL == 0 || !other->Locomotion->Is_Moving())) {
					Cell const pos = other->PositionCoord.As_Cell();
					reserved.push_back(DropLZ::CellCoord{ pos.X, pos.Y });
				}
			}
			auto probe = [&](int x, int y) -> DropLZ::CellStatus {
				Cell const c(x, y);
				if (!Map.In_Playable_Radar(c)) {
					return(DropLZ::CELL_IMPASSABLE);
				}
				AbstractClass * cand = &Map[c];
				if (!Is_LZ_Clear(cand) || !Cell_Seems_Ok(c, false) || !Map[c].Is_Clear_To_Move(SPEED_WINGED, false, false)) {
					return(DropLZ::CELL_IMPASSABLE);
				}
				for (FacingType face = FACING_FIRST; face < FACING_COUNT; face++) {
					Cell const adj = Adjacent_Cell(c, face);
					if (Map.In_Playable_Radar(adj) &&
						(Map[adj].Is_Clear_To_Move(SPEED_TRACK, false, false) || Map[adj].Is_Clear_To_Move(SPEED_FOOT, false, false))) {
						return(DropLZ::CELL_OPEN_WITH_EXIT);
					}
				}
				return(DropLZ::CELL_OPEN_NO_EXIT);
			};
			DropLZ::CellCoord picked{};
			if (DropLZ::Find_Best_LZ(DropLZ::CellCoord{ anchor.X, anchor.Y }, reserved, DropLZ::MAX_SEARCH_RADIUS, false, probe, picked)) {
				return(&Map[Cell(picked.X, picked.Y)]);
			}
			return(oldlz);
		}

		/*
		**	Scan outward in a series of concentric rings up to certain distance
		**	in cells.
		*/
		for (int radius = 0; radius < (2 * Rule->LZScanRadius) / CELL_LEPTON_W; radius++) {
			FacingType modifier = Random_Pick(FACING_N, FACING_NW);
			Cell lastcell(0,0);

			/*
			**	Perform a radius scan out from the original center location. Try to
			**	find a cell that is allowed to be a legal LZ.
			*/
			for (FacingType facing = FACING_N; facing < FACING_COUNT; facing++) {
				Cell newcell = Move_Cell(Cell(coord), DirType(Facing_Dir(FacingType(facing+modifier))).As_Int() & -(DIR_STEP_8 << 8), radius/* * CELL_LEPTON_W*/);
				if (Map.In_Playable_Radar(newcell)) {
					AbstractClass * newtarget = &Map[newcell];

					if (newcell != lastcell && Is_LZ_Clear(newtarget) && Cell_Seems_Ok(newcell)) {
						return(newtarget);
					}
					lastcell = newcell;
				}
			}
		}
	}
	return(oldlz);
}


/***********************************************************************************************
 * AircraftClass::Receive_Message -- Handles receipt of radio messages.                        *
 *                                                                                             *
 *    This routine receives all radio messages directed at this aircraft. It is used to handle *
 *    all inter-object coordination. Typically, this would be for transport helicopters and    *
 *    other complex landing operations required of helicopters.                                *
 *                                                                                             *
 * INPUT:   from     -- The source of this radio message.                                      *
 *                                                                                             *
 *          message  -- The message itself.                                                    *
 *                                                                                             *
 *          param    -- An optional parameter that may be used to transfer additional          *
 *                      data.                                                                  *
 *                                                                                             *
 * OUTPUT:  Returns with the radio response from the aircraft.                                 *
 *                                                                                             *
 * WARNINGS:   Some radio messages are handled by the base classes.                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
RadioMessageType AircraftClass::Receive_Message(RadioClass * from, RadioMessageType message, intptr_t & param)
{
	AbstractClass * target;

	switch (message) {

		case RADIO_RELOAD:
			if (Ammo >= (Class->MaxAmmo / 2) && TarCom != NULL) {
				return(RADIO_ROGER);
			}
			return(BASECLASS::Receive_Message(from, message, param));

		case RADIO_PREPARED:
			if (TarCom != NULL) return(RADIO_NEGATIVE);
			if ((HeightAGL == 0 && Ammo == Class->MaxAmmo) || (HeightAGL > 0 && Ammo > 0)) return(RADIO_ROGER);
			return(RADIO_NEGATIVE);

		case RADIO_ALL_DONE:
			if (Ammo == Class->MaxAmmo) {
				return(RADIO_ROGER);
			}
			return(RADIO_NEGATIVE);

		/*
		**	Something disastrous has happened to the object in contact with. Fall back
		**	and regroup. This means that any landing process is immediately aborted.
		*/
		case RADIO_RUN_AWAY:
			Scatter(COORD_NONE, true);
			break;

		/*
		**	The ground control requests that this specified landing spot be used.
		*/
		case RADIO_MOVE_HERE:
			BASECLASS::Receive_Message(from, message, param);
			target = (AbstractClass *)param;
			if (target->As_BuildingClass() != NULL) {
				if (Transmit_Message(RADIO_CAN_LOAD, Dynamic_Cast<TechnoClass *>(target)) != RADIO_ROGER) {
					return(RADIO_NEGATIVE);
				}
				Assign_Mission(MISSION_ENTER);
				Assign_Destination(target);
			} else {
				Assign_Mission(MISSION_MOVE);
				Assign_Destination(target);
			}
			Commence();
			return(RADIO_ROGER);

		/*
		**	Ground control is requesting if the aircraft requires navigation direction.
		*/
		case RADIO_NEED_TO_MOVE:
			BASECLASS::Receive_Message(from, message, param);
			if (!Locomotion->Is_Moving() || NavCom == NULL) {
				return(RADIO_ROGER);
			}
			return(RADIO_NEGATIVE);

		/*
		**	This message is sent by the passenger when it determines that it has
		**	entered the transport.
		*/
		case RADIO_IM_IN:
			if (PassengerSize::Hold_Full(Cargo.Total_Size(), Class->Max_Passengers())) {
				Door.Close_Door(Class->DeployTime);
			}

			/*
			**	If a civilian has entered the transport, then the transport will immediately
			**	fly off the map.
			*/
			if (Counts_As_Civ_Evac(from)) {
				Assign_Mission(MISSION_RETREAT);
			}
			return(RADIO_ATTACH);

		/*
		**	Docking maintenance message received. Check to see if new orders should be given
		**	to the impatient unit.
		*/
		case RADIO_DOCKING:
			if (Class->Max_Passengers() > 0 && Has_Docking_Room(from)) {
				BASECLASS::Receive_Message(from, message, param);

				if (!Locomotion->Is_Moving()) {

					Door.Open_Door(Class->DeployTime);

					/*
					**	If the potential passenger needs someplace to go, then figure out a good
					**	spot and tell it to go.
					*/
					if (Transmit_Message(RADIO_NEED_TO_MOVE, from) == RADIO_ROGER) {

						/*
						**	Tell the potential passenger where it should go. If the passenger is
						**	already at the staging location, then tell it to move onto the transport
						**	directly.
						*/
						param = (intptr_t)this;
						if (Transmit_Message(RADIO_MOVE_HERE, param, from) != RADIO_ROGER) {
							Transmit_Message(RADIO_OVER_OUT, from);
						} else {
							Contact_With_Whom()->Unselect();
						}
					}
				}
				return(RADIO_ROGER);
			}
			break;

		/*
		**	Asks if the passenger can load on this transport.
		*/
		case RADIO_CAN_LOAD: {
			// No transport carries an animal out of its habitat.
			if (from != NULL && from->Is_Foot() && static_cast<FootClass *>(from)->TClass->HabitatTerms.IsLocked) return(RADIO_STATIC);
			AirBoard::Result const result = AirBoard::Evaluate_Can_Load(
				Class->Max_Passengers(),
				from != NULL,
				from != NULL && House->Is_Ally(from),
				from != NULL && from->RTTI == RTTI_UNIT,
				Carries_Vehicles(),
				IsTethered,
				Contact_With_Whom() != NULL && Contact_With_Whom()->RTTI == RTTI_BUILDING,
				Has_Toted_Vehicle(),
				from != NULL && Can_Fit_Passenger(from));
			if (result == AirBoard::Result::Static) return(RADIO_STATIC);
			if (result == AirBoard::Result::Roger) return(RADIO_ROGER);
			return(RADIO_NEGATIVE);
		}

		case RADIO_UNLOADED:
			if (Class->IsCarryall && Mission == MISSION_MOVE && IsTethered) {
				if (Toted_Vehicle() == from || NavCom == from) {
					return(RADIO_NEGATIVE);
				}
			}
			break;

		default:
			break;
	}

	/*
	**	Let the base class take over processing this message.
	*/
	return(BASECLASS::Receive_Message(from, message, param));
}


/***********************************************************************************************
 * AircraftClass::Desired_Load_Dir -- Determines where passengers should line up.              *
 *                                                                                             *
 *    This routine is used by the transport helicopter to determine the location where the     *
 *    infantry passengers should line up before loading.                                       *
 *                                                                                             *
 * INPUT:   object   -- The object that is trying to load up on this transport.                *
 *                                                                                             *
 *                   -- Reference to the cell that the passengers should move to before the    *
 *                      actual load process may begin.                                         *
 *                                                                                             *
 * OUTPUT:  Returns with the direction that the helicopter should face for the load operation. *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/12/1995 JLB : Created.                                                                 *
 *   07/30/1995 JLB : Revamped to scan all adjacent cells.                                     *
 *=============================================================================================*/
FacingType AircraftClass::Desired_Load_Dir(ObjectClass * object, Cell & moveto) const
{
	static FacingType _toface[FACING_COUNT] = {FACING_S, FACING_SW, FACING_SE, FACING_W, FACING_E, FACING_NW, FACING_NE, FACING_N};

	moveto = CELL_NONE;

	Cell center = Center_Coord().As_Cell();
	for (int face = FACING_FIRST; face < FACING_COUNT; face++) {
		moveto = Adjacent_Cell(center, _toface[face]);
		if (Map.In_Radar(moveto) && (object->Center_Coord().As_Cell() == moveto || Map[moveto].Is_Clear_To_Move(SPEED_FOOT, false, false))) return(FACING_N);
	}
	return(FACING_N);
}


/***********************************************************************************************
 * AircraftClass::Can_Enter_Cell -- Determines if the aircraft can land at this location.      *
 *                                                                                             *
 *    This routine is used when the passability of a cell needs to be determined. This is      *
 *    necessary when scanning for a location that the aircraft can land.                       *
 *                                                                                             *
 * INPUT:   cell  -- The cell location to check for landing.                                   *
 *                                                                                             *
 * OUTPUT:  Returns a value indicating if the cell is a legal landing spot or not.             *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/12/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
MoveType AircraftClass::Can_Enter_Cell(CellClass const * cell, FacingType, int cell_height, CellClass const *, bool) const
{
	if (BadlandsFlood::Is_Closed(cell->CellID) && !(cell->IsUnderBridge && cell->IsBridgeTraversable)) return MOVE_NO;
	if (Team && Team->Is_Leaving_Map() && !Map.In_Local_Radar(cell)) return(MOVE_OK);
	if (cell->Is_Overlay_Elevated_Rail()) {
		bool const carryall_pickup = Class->IsCarryall && !Has_Toted_Vehicle()
			&& NavCom != NULL && NavCom->RTTI == RTTI_UNIT && NavCom->Center_Coord().As_Cell() == cell->CellID;
		if (!carryall_pickup) {
			return(MOVE_NO);
		}
	}

	ObjectClass const * occupier = cell->Cell_Occupier();

	if (occupier == NULL ||
		!occupier->Is_Techno() ||
		((TechnoClass *)occupier)->House->Is_Ally(House) ||
		(((TechnoClass *)occupier)->Cloak != CLOAKED &&
			(ScenarioInit == 0 && (occupier->RTTI != RTTI_BUILDING || !((BuildingClass*)occupier)->Class->IsInvisible)) )
		) {

		if (!cell->Is_Clear_To_Move(SPEED_WINGED, false, false)) return(MOVE_NO);
	}

	if (Session.Type == GAME_NORMAL && IsOwnedByPlayer && !IsALoaner && Map.Is_Shrouded(cell->Center_Coord())) {
		return(MOVE_NO);
	}

	return(MOVE_OK);
}


/***********************************************************************************************
 * AircraftClass::Good_Fire_Location -- Searches for and finds a good spot to fire from.       *
 *                                                                                             *
 *    Given the specified target, this routine will locate a good spot for the aircraft to     *
 *    fire at the target.                                                                      *
 *                                                                                             *
 * INPUT:   target   -- The target that is desired to be attacked.                             *
 *                                                                                             *
 * OUTPUT:  Returns with the target location of the place that firing should be made from.     *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/12/1995 JLB : Created.                                                                 *
 *   06/14/1995 JLB : Finer resolution on ring scan.                                           *
 *   11/02/1996 JLB : Bias fire position to get closer to moving objects.                      *
 *=============================================================================================*/
AbstractClass * AircraftClass::Good_Fire_Location(AbstractClass * target) const
{
	if (target != NULL) {
		if (((AircraftClass *)this)->Is_Strafe()) {
			return(target);
		}

		int range = Weapon_Range(ActiveWeapon);
		Coord tcoord = target->Center_Coord();
		Cell bestcell = CELL_NONE;
		Cell best2cell = CELL_NONE;
		int bestval = -1;
		int best2val = -1;

		/*
		**	Try to get closer to a target that is moving.
		*/
		Coord altcoord = COORD_NONE;
		FootClass * foot = target->As_FootClass();
		if (foot != NULL) {
			AbstractClass * alttarg = foot->NavCom;
			if (alttarg != NULL) {
				altcoord = alttarg->Center_Coord();
			}
		}

		auto find_spot = [&](bool require_visible) {
			for (int r = range-CELL_LEPTON; r > CELL_LEPTON; r -= CELL_LEPTON) {
				for (int face = 0; face < DIR_MAX; face += DIR_STEP_16) {
					Coord newcoord = Move_Coord(tcoord, (Dir256)face, r);
					Cell newcell = newcoord.As_Cell();

					if (Map.In_Playable_Radar(newcell) && (!require_visible || Map[newcell].IsVisible) && Cell_Seems_Ok(newcell, true)) {
						int dist;
						if (altcoord != COORD_NONE) {
							dist = Point2D(newcoord).Distance_To(Point2D(altcoord));
						} else {
							dist = Point2D(Center_Coord()).Distance_To(Point2D(newcoord));
						}
						if (bestval == -1 || dist < bestval) {
							best2val = bestval;
							best2cell = bestcell;
							bestval = dist;
							bestcell = newcell;
						}
					}
				}
				if (bestval != -1) break;
			}
		};
		if (Session.Type == GAME_NORMAL) {
			find_spot(true);
			if (bestval == -1) {
				find_spot(false);
			}
		} else {
			find_spot(false);
		}

		if (best2val == -1) {
			best2cell = bestcell;
		}

		/*
		**	If it found a good firing location, then return this location as
		**	a target value.
		*/
		if (bestval != -1) {
			if (Percent_Chance(50)) {
				return(&Map[bestcell]);
			} else {
				return(&Map[best2cell]);
			}
		}
	}
	return(NULL);
}


/***********************************************************************************************
 * AircraftClass::Cell_Seems_Ok -- Checks to see if a cell is good to enter.                   *
 *                                                                                             *
 *    This routine examines the navigation computers of other aircraft in order to see if the  *
 *    specified cell is safe to fly to. The intent of this routine is to avoid unnecessary     *
 *    mid-air collisions.                                                                      *
 *                                                                                             *
 * INPUT:   cell     -- The cell to examine for clear airspace.                                *
 *                                                                                             *
 *          strict   -- Should the scan consider the aircraft, that is making this check, a    *
 *                      blocking aircraft. Typically, the aircraft itself is not considered    *
 *                      a blockage -- an aircraft can always exist where it is currently       *
 *                      located. A strict check is useful for helicopters that need to move    *
 *                      around at the slightest provocation.                                   *
 *                                                                                             *
 * OUTPUT:  Is the specified cell free from airspace conflicts?                                *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool AircraftClass::Cell_Seems_Ok(Cell const & cell, bool strict) const
{
	if (BadlandsFlood::Is_Closed(cell) && !(Map[cell].IsUnderBridge && Map[cell].IsBridgeTraversable)) return false;
	bool const team_leaving = (Team != NULL && Team->Is_Leaving_Map());
	bool const retreating = (Mission == MISSION_RETREAT || MissionQueue == MISSION_RETREAT);
	AirBounds::OffmapDecision const offmap = AirBounds::Evaluate_Offmap_Cell(
		Map.In_Playable_Radar(cell), strict, team_leaving, retreating);
	if (offmap == AirBounds::OffmapDecision::AllowOffmapTransit) {
		return(true);
	}
	if (offmap == AirBounds::OffmapDecision::RefuseOffmapLanding) {
		return(false);
	}

	bool is_toting = (Class->IsCarryall && NavCom != NULL && NavCom->RTTI == RTTI_UNIT);
	if (Map[cell].Is_Overlay_Elevated_Rail() && (!is_toting || NavCom->Center_Coord().As_Cell() != cell)) {
		return(false);
	}

	/*
	**	Make sure that no other aircraft are heading to the selected location. If they
	**	are, then don't consider the location as valid.
	*/
	AbstractClass * astarget = &Map[cell];
	for (int index = 0; index < Feet.Count(); index++) {
		FootClass * foot = Feet[index];
		if (foot && (!is_toting || NavCom != foot) && (strict || foot != this) && !foot->IsInLimbo && foot->IsDown) {
			if (foot->PositionCell == cell) {
				bool const airborne_flyover = !strict && foot->RTTI == RTTI_AIRCRAFT && foot->HeightAGL > 0 &&
					foot->Locomotion != NULL && foot->Locomotion->Is_Moving();
				if (!airborne_flyover) {
					return(false);
				}
			}

			if (foot->IsActive && foot->RTTI == RTTI_AIRCRAFT && foot->NavCom == astarget &&
				(foot->House == House || (House->Is_Ally(foot) && foot->House->Is_Ally(this)))) {
				return(false);
			}
		}
	}
	return(true);
}


/***********************************************************************************************
 * AircraftClass::Mission_Enter -- Control aircraft to fly to the helipad or repair center.    *
 *                                                                                             *
 *    This routine is used when the aircraft needs to fly for either rearming or repairing.    *
 *    It tries to establish contact with the support building. Once contact is established     *
 *    the ground controller takes care of commanding the aircraft.                             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the delay before this routine should be called again.                 *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/12/1995 JLB : Created.                                                                 *
 *   07/04/1995 JLB : Ground controller gives orders.                                          *
 *=============================================================================================*/
int AircraftClass::Do_MISSION_ENTER(void)
{
	enum {
		INITIAL,
		TAKEOFF,
		ALTITUDE,
		STACK,
		DOWNWIND,
		CROSSWIND,
		TRAVEL,
		LANDING
	};

	/*
	**	Verify that it has a valid NavCom. If it doesn't then request one from the
	**	building this building is trying to land upon. If that fails, then enter
	**	idle mode.
	*/
	if (NavCom == NULL && In_Which_Layer() != LAYER_GROUND) {
		if (Class->IsHTOL) {
			if (In_Radio_Contact() || Transmit_Message(RADIO_DOCKING) != RADIO_ROGER) {
				if (!HTOL_Return_To_Base() && Ready_To_Commence()) {
					Commence();
				}
				return(1);
			}
		} else if (Transmit_Message(RADIO_DOCKING) != RADIO_ROGER && !Move_To_Object_Nearby()) {
			Enter_Idle_Mode();
			return(1);
		}
	}

	switch (Status) {
		case INITIAL:
			Status = TRAVEL;
			IsReadyToCommence = true;
			break;

		case TAKEOFF:
		case ALTITUDE:
		case STACK:
		case DOWNWIND:
		case CROSSWIND:
			IsReadyToCommence = true;
			break;

		case TRAVEL:
			Transmit_Message(RADIO_DOCKING);
			if (Class->IsHTOL && NavCom != NULL && NavCom->RTTI == RTTI_BUILDING && ((BuildingClass *)NavCom)->Class->IsAirstrip) {
				BuildingClass * strip = (BuildingClass *)NavCom;
				if (!In_Radio_Contact() || Contact_With_Whom() != strip || !strip->IsActive || strip->IsInLimbo || strip->Strength == 0 ||
					strip->Mission == MISSION_DECONSTRUCTION || strip->MissionQueue == MISSION_DECONSTRUCTION || !strip->IsOn) {
					if (In_Radio_Contact()) {
						Transmit_Message(RADIO_OVER_OUT);
					}
					IsReadyToCommence = true;
					HTOL_Return_To_Base(strip->Center_Coord());
					if (Ready_To_Commence()) {
						Commence();
					}
					return(1);
				}
				FlyLocomotionClass * fly = dynamic_cast<FlyLocomotionClass *>(Locomotion.GetInterfacePtr());
				if (HeightAGL == 0 && ::Distance(Point2D(Center_Coord()), Point2D(strip->Docking_Coord_For(this))) <= HTOL::ROLLOUT_DONE_LEPTONS &&
					(fly == NULL || fly->HTOL_Phase() == HTOL_NONE)) {
					// A ground-level docking order skips the layer change that normally clears the destination.
					if (strip->Is_Multi_Dock()) {
						Assign_Destination(NULL);
					}
					Status = LANDING;
					IsReadyToCommence = false;
					return(1);
				}
				if (fly != NULL && fly->HTOL_Phase() == HTOL_NONE && !Is_Movement_Paused(*this)) {
					fly->Begin_Airstrip_Approach(strip);
				}
				if (Locomotion->Get_Status() == 1) {
					Status = LANDING;
					IsReadyToCommence = false;
				} else {
					IsReadyToCommence = true;
				}
				return(3);
			}
			if (!In_Radio_Contact()) {
				if (!Move_To_Object_Nearby()) {
					if (Locomotion->Get_Status() == 1) {
						Status = LANDING;
						IsReadyToCommence = true;
					}
					if (MissionQueue == MISSION_NONE) {
						Assign_Destination(NULL);
						Enter_Idle_Mode();
						IsReadyToCommence = true;
						break;
					} else {
						IsReadyToCommence = true;
					}
				}
				IsReadyToCommence = true;
				break;
			} else {
				if (Locomotion->Get_Status() == 1) {
					Status = LANDING;
					IsReadyToCommence = false;
				}
				return(3);
			}
			break;

		case LANDING:
			if (Locomotion->Get_Status() == 1) {
				if (NavCom != NULL && !Class->IsHTOL) {
					Coord nav = (NavCom->RTTI == RTTI_BUILDING && static_cast<BuildingClass const *>(NavCom)->Is_Multi_Dock())
						? static_cast<BuildingClass const *>(NavCom)->Docking_Coord_For(this)
						: NavCom->Center_Coord();
					Coord pos = PositionCoord;
					int x = nav.X - pos.X;
					int y = nav.Y - pos.Y;
					x = x > 0 ? std::min(5, x) : std::max(-5, x);
					y = y > 0 ? std::min(5, y) : std::max(-5, y);
					pos += Coord(x, y, 0);
					PositionCoord = pos;
				}
				IsReadyToCommence = !Class->IsHTOL;
			} else {
				IsReadyToCommence = true;
				switch (Transmit_Message(RADIO_IM_IN)) {
					case RADIO_ROGER:
						if (UnitClass * toted = Toted_Vehicle()) {
							TechnoClass * contact = Contact_With_Whom();
							Cargo.Detach(toted);
							Transmit_Message(RADIO_OVER_OUT);
							if (toted->Transmit_Message(RADIO_HELLO, contact) == RADIO_ROGER) {
								Cargo.Attach(toted);
								Mark(MARK_UP);
								Drop_Off_Cargo();
								Mark(MARK_DOWN);
							} else {
								Cargo.Attach(toted);
								Assign_Destination(Good_LZ());
							}
							Assign_Mission(MISSION_MOVE);
						} else {
							if (Class->IsHTOL) {
								HTOLWantsDock = false;
							}
							Assign_Mission(MISSION_GUARD);
						}
						break;

					case RADIO_ATTACH:
					{
						TechnoClass * carrier = Contact_With_Whom();
						Limbo();
						if (carrier != NULL) {
							carrier->Cargo.Attach(this);
							TechnoClass::Play_Transport_Sound(carrier, true);
						}
						break;
					}

					default:
						Enter_Idle_Mode();
				}
			}
			break;

		default:
			break;
	}
	return(1);
}


/***********************************************************************************************
 * AircraftClass::Good_LZ -- Locates a good spot to land.                                      *
 *                                                                                             *
 *    This routine is used when helicopters need a place to land, but there are no obvious     *
 *    spots (i.e., helipad) available. It will try to land near a friendly helipad or friendly *
 *    building if there are no helipads anywhere. In the event that there are no friendly      *
 *    buildings anywhere on the map, then just land right where it is flying.                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the target location where this aircraft should land. This value may   *
 *          not be a clear cell, but the normal landing logic will resolve that problem.       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/12/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
AbstractClass * AircraftClass::Good_LZ(void) const
{
	/*
	**	Scan through all of the buildings and try to land near
	**	the helipad (if there is one) or the nearest friendly building.
	*/
	Cell bestcell = Cell(0, 0);
	int bestdist = -1;

	if (Class->Dock.Count() > 0) {
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass * building = Buildings[index];

			if (building && !building->IsInLimbo && building->House == House) {
				int dist = Distance_To(building);
				if (building->Class == Class->Dock[0]) {
					dist /= 4;
				}
				if (bestdist == -1 || dist < bestdist) {
					Cell cell = building->PositionCell;
					cell = Map.Nearby_Location(cell, SPEED_FOOT, Map.Get_Cell_Zone(cell), MZONE_NORMAL, false, Point2D(3, 3));
					if (cell != CELL_NONE) {
						bestdist = dist;
						bestcell = cell;
					}
				}
			}
		}
	}

	if (bestdist != -1) {
		if (bestdist < CELL_LEPTON) {
			bestcell = Map.Nearby_Location(PositionCell, SPEED_FOOT, Map.Get_Cell_Zone(PositionCell));
			return(&Map[bestcell]);
		}
		return(&Map[bestcell]);
	}

	if (bestdist == -1) {
		for (int index = 0; index < Objects.Count(); index++) {
			TechnoClass * techno = Dynamic_Cast<TechnoClass *>(Objects[index]);
			if (techno && !techno->IsInLimbo && techno->House == House && techno != (AircraftClass *)this) {
				int dist = Distance_To(techno);
				if (bestdist == -1 || dist < bestdist) {
					Cell cell = techno->PositionCell;
					cell = Map.Nearby_Location(cell, SPEED_FOOT, Map.Get_Cell_Zone(cell));
					if (cell != CELL_NONE) {
						bestdist = dist;
						bestcell = cell;
					}
				}
			}
		}
	}

	/*
	**	Return with the suitable location if one was found.
	*/
	if (bestdist != -1) {
		return(&Map[bestcell]);
	}

	/*
	**	No good location was found. Just try to land here.
	*/
	return(&Map[(Coord const &)PositionCoord]);
}


/***********************************************************************************************
 * AircraftClass::Fire_Direction -- Determines the direction of fire.                          *
 *                                                                                             *
 *    This routine will determine what direction a projectile would take if it were fired      *
 *    from the aircraft. This is the direction that the aircraft's body is facing.             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the direction of projectile fire.                                     *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
DirType AircraftClass::Fire_Direction(void) const
{
	return(SecondaryFacing.Current());
}


/***********************************************************************************************
 * AircraftClass::~AircraftClass -- Destructor for aircraft object.                            *
 *                                                                                             *
 *    This is the destructor for aircraft. It will limbo the aircraft if it isn't already      *
 *    and also removes the aircraft from any team it may be attached to.                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/24/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
AircraftClass::~AircraftClass(void)
{
	if (GameActive && Class != NULL && House != NULL) {

		if (House->Can_Build(Class, false, false) == -1) {
			House->IsRecalcNeeded = true;
		}

		/*
		**	If there are any cargo members, delete them.
		*/
		Kill_Cargo(NULL);

		/*
		**	Remove this member from any team it may be associated with. This must occur at the
		**	top most level of the inheritance hierarchy because it may call virtual functions.
		*/
		if (Team) {
			Team->Remove(this);
			Team = NULL;
		}

		House->Tracking_Remove(this);

		AircraftClass::Limbo();
		Class = NULL;
	} else if (!GameActive && IsDown && !IsInLimbo && Class != NULL && Locomotion != NULL) {
		// A rebuilt airfield may outlive its parked aircraft in the deletion order.
		// Unlink the aircraft before the building walks the same cell during teardown.
		Map.Pick_Up(PositionCell, this);
		IsDown = false;
	}

	Detach_This_From_All(this);
	Aircraft.Delete(this);
	SimCache::On_Aircraft_Removed(this);
	TargetTracker.Remove_Index(Fetch_ID());
	IsActive = false;
}


/// <summary>
/// Returns the closest own active, powered airstrip with a free dock for this HTOL aircraft.
/// </summary>
BuildingClass * AircraftClass::Find_Free_Airstrip(void) const
{
	if (Class == NULL || !Class->IsHTOL || House == NULL) {
		return(NULL);
	}

	BuildingClass * best = NULL;
	long long bestval = -1;
	Coord const here = Center_Coord();

	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass * building = Buildings[index];
		if (building == NULL || !building->IsActive || building->IsInLimbo || building->Strength == 0) {
			continue;
		}
		if (building->House != House || !building->Class->IsAirstrip) {
			continue;
		}
		if (building->Mission == MISSION_CONSTRUCTION || building->Mission == MISSION_DECONSTRUCTION ||
			building->MissionQueue == MISSION_DECONSTRUCTION || building->BState == BSTATE_CONSTRUCTION ||
			!building->IsOn) {
			continue;
		}
		if (building->Cargo.Is_Something_Attached() || !building->Has_Free_Dock(this)) {
			continue;
		}
		if (((AircraftClass *)this)->Transmit_Message(RADIO_CAN_LOAD, building) != RADIO_ROGER) {
			continue;
		}

		// Skip airstrips whose free slots are already claimed by other returning friendly HTOL aircraft.
		if (building->Is_Multi_Dock()) {
			if (!building->Is_In_Dock_Contact(this)) {
				int claimed = building->Count_Occupied_Docks();
				for (int a = 0; a < Aircraft.Count(); a++) {
					AircraftClass const * other = Aircraft[a];
					if (other != NULL && other != this && other->IsActive && !other->IsInLimbo && other->House == House &&
						other->NavCom == building && (other->Mission == MISSION_ENTER || other->MissionQueue == MISSION_ENTER) &&
						!building->Is_In_Dock_Contact(other)) {
						claimed++;
					}
				}
				if (claimed >= building->Dock_Capacity()) {
					continue;
				}
			}
		} else {
			bool claimed = false;
			for (int a = 0; a < Aircraft.Count(); a++) {
				AircraftClass const * other = Aircraft[a];
				if (other != NULL && other != this && other->IsActive && !other->IsInLimbo && other->House == House &&
					other->NavCom == building && (other->Mission == MISSION_ENTER || other->MissionQueue == MISSION_ENTER)) {
					claimed = true;
					break;
				}
			}
			if (claimed) {
				continue;
			}
		}

		Coord const there = building->Center_Coord();
		long long const dx = here.X - there.X;
		long long const dy = here.Y - there.Y;
		long long const dist = (dx * dx) + (dy * dy);
		if (bestval == -1 || (building->IsLeader && !best->IsLeader) || (building->IsLeader == best->IsLeader && dist < bestval)) {
			best = building;
			bestval = dist;
		}
	}

	return(best);
}


/// <summary>
/// Sends an idle or returning HTOL aircraft to dock at a free airstrip if one exists, otherwise
/// holds in an overhead orbit with HTOLWantsDock set so Mission_Guard retries when a strip opens.
/// </summary>
bool AircraftClass::HTOL_Return_To_Base(Coord const & fallback_anchor)
{
	if (Class == NULL || !Class->IsHTOL) {
		return(false);
	}

	HTOLWantsDock = true;
	BuildingClass * strip = Find_Free_Airstrip();
	if (strip != NULL && Transmit_Message(RADIO_HELLO, strip) == RADIO_ROGER) {
		Assign_Target(NULL);
		ArchiveTarget = NULL;
		Assign_Mission(MISSION_ENTER);
		Assign_Destination(strip);
		if (CurrentMission == MISSION_ENTER) {
			Status = 0;
			IsReadyToCommence = true;
			if (FlyLocomotionClass * fly = dynamic_cast<FlyLocomotionClass *>(Locomotion.GetInterfacePtr())) {
				if (!Is_Movement_Paused(*this)) {
					fly->Begin_Airstrip_Approach(strip);
				}
			}
		}
		return(true);
	}

	if (In_Radio_Contact()) {
		Transmit_Message(RADIO_OVER_OUT);
	}

	if (HeightAGL > 0 || fallback_anchor != COORD_NONE) {
		Coord anchor = fallback_anchor;
		if (anchor == COORD_NONE) {
			anchor = (ArchiveTarget != NULL) ? ArchiveTarget->Center_Coord() : PositionCoord;
		}
		if (FlyLocomotionClass * fly = dynamic_cast<FlyLocomotionClass *>(Locomotion.GetInterfacePtr())) {
			if (!fly->Is_HTOL_Orbiting() || fallback_anchor != COORD_NONE) {
				fly->Begin_HTOL_Orbit(anchor);
			}
		}
		Assign_Destination(NULL);
		Assign_Target(NULL);
		Assign_Mission(MISSION_GUARD);
	}
	return(false);
}


/***********************************************************************************************
 * AircraftClass::Scatter -- Causes the aircraft to move away a bit.                           *
 *                                                                                             *
 *    This routine will cause the aircraft to move away from its current location and then     *
 *    enter some idle mode. Typically this is called when the aircraft is attacked while on    *
 *    the ground.                                                                              *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/08/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void AircraftClass::Scatter(Coord const & , bool forced, bool )
{
	/*
	**	Certain missions prevent scattering regardless of whether it would be
	**	a good idea or not.
	*/
	if (!(forced && Class != NULL && Class->IsHTOL) && !Current_Mission_Control().IsScatter) return;

	if (Class != NULL && Class->IsHTOL && HeightAGL == 0 && !IonStormClass::Is_Ion_Storm_Active()) {
		if (In_Radio_Contact()) {
			Transmit_Message(RADIO_OVER_OUT);
		}
		HTOL_Return_To_Base(PositionCoord);
		if (Ready_To_Commence()) {
			Commence();
		}
		return;
	}

	Enter_Idle_Mode();
}


/// <summary>
/// Is a structure of this aircraft's house or an ally within AIRCRAFT_BASE_RANGE cells?
/// </summary>
bool AircraftClass::Near_Friendly_Structure(void) const
{
	int const AIRCRAFT_BASE_RANGE = 10;
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * building = Buildings[index];
		if (building != NULL && building->IsActive && !building->IsInLimbo && building->House->Is_Ally(House) && House->Is_Ally(building->House)
			&& Distance(building->Center_Coord()) <= AIRCRAFT_BASE_RANGE * CELL_LEPTON) {
			return(true);
		}
	}
	return(false);
}


/***********************************************************************************************
 * AircraftClass::Mission_Guard -- Handles aircraft in guard mode.                             *
 *                                                                                             *
 *    Aircraft don't like to be in guard mode if in flight. If this situation is detected,     *
 *    then figure out what the aircraft should be doing and go do it.                          *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of game frames to delay before calling this routine again. *
 *                                                                                             *
 * WARNINGS:   This routine typically calls the normal guard logic for ground units.           *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/18/1995 JLB : Created.                                                                 *
 *   10/10/1995 JLB : Hunts for harvesters that are unescorted.                                *
 *=============================================================================================*/
int AircraftClass::Do_MISSION_GUARD(void)
{
	if (Class->IsHTOL) {
		if (HeightAGL == 0 && !In_Radio_Contact() && Team == NULL && !IonStormClass::Is_Ion_Storm_Active() &&
			MissionQueue == MISSION_NONE && NavCom == NULL && !Locomotion->Is_Moving()) {
			if (Find_Free_Airstrip() != NULL && HTOL_Return_To_Base()) {
				return(1);
			}
		}
		if (HeightAGL > 0) {
			if (Team) {
				if (NavCom != NULL) {
					Assign_Mission(MISSION_MOVE);
				}
				return(Current_Mission_Control().Normal_Delay());
			}
			if (PrimaryWeapon != NULL && Engage_Air_Threat()) {
				return(1);
			}
			FlyLocomotionClass * fly = dynamic_cast<FlyLocomotionClass *>(Locomotion.GetInterfacePtr());
			bool const idle_hovering = (fly != NULL && !fly->Is_HTOL_Orbiting() && !Locomotion->Is_Moving());
			if (HTOLWantsDock || Ammo == 0 || !House->Is_Human_Player() || idle_hovering) {
				if (HTOL_Return_To_Base()) {
					return(1);
				}
			}
			return(15);
		}
	}

	/*
	**	A HoverInPlace= aircraft with ammunition left stays up on guard: it skips the airborne branch that sends
	**	an idle aircraft home and takes the ordinary guard scan below.
	*/
	if (HeightAGL == Class->Flight_Level() && !Holds_Hover()) {

		/*
		**	If part of a team, then do nothing, since the team
		**	handler will take care of giving this aircraft a
		**	mission.
		*/
		if (Team) {
			if (NavCom != NULL) {
				Assign_Mission(MISSION_MOVE);
			}
			return(Current_Mission_Control().Normal_Delay());
		}

		if (PrimaryWeapon == NULL) {
			Assign_Destination(&Map[(Coord const &)PositionCoord]);
			Assign_Mission(MISSION_MOVE);
		} else {

			/*
			**	An armed gunship idling in the air first engages any enemy aircraft that is
			**	already within weapon range (air-to-air combat) before heading home.
			*/
			if (Engage_Air_Threat()) {
				return(1);
			}
			if (Team == NULL) Enter_Idle_Mode();
		}
		return(1);
	}
	//if (House->IsHuman) return(MissionControl[Mission].Normal_Delay());

	/*
	**	If the aircraft is very badly damaged, then it will search for a
	**	repair bay first.
	*/
	if (!House->Is_Human_Player() && House->Available_Money() >= 100 && HealthRatio <= Rule->ConditionYellow) {
		if (!In_Radio_Contact() ||
			(HeightAGL == 0 &&
				(Contact_With_Whom()->RTTI != RTTI_BUILDING || ((BuildingClass *)Contact_With_Whom())->Class_Of() != Rule->RepairBay))) {

			BuildingClass * building = Find_Docking_Bay(Rule->RepairBay, true);
			if (building != NULL) {
				Assign_Mission(MISSION_ENTER);
				Assign_Destination(building);
				Assign_Target(NULL);
				return(1);
			}
		}
	}

	/*
	**	If the aircraft cannot attack anything because of lack of ammo,
	**	abort any normal guard logic in order to look for a helipad
	**	to rearm.
	*/
	if (!House->Is_Human_Player() && Ammo == 0 && Is_Weapon_Equipped()) {
		if (!In_Radio_Contact()) {
			BuildingClass * building = NULL;
			for (int index = 0; index < Class->Dock.Count(); index++) {
				building = Find_Docking_Bay(Class->Dock[index], false);
				if (building != NULL) {
					break;
				}
			}

			if (building != NULL) {
				Assign_Mission(MISSION_ENTER);
				Assign_Destination(building);
				Assign_Target(NULL);
				return(1);
			}
		}
	}

	if (Ammo != -1 && Ammo < (Class->MaxAmmo / 2) && In_Radio_Contact()) {
		if (Contact_With_Whom()->RTTI == RTTI_BUILDING && ((BuildingClass *)Contact_With_Whom())->Class->IsCanUnitReload) {
			return(1);
		}
	}

	// A player's own aircraft idle on the ground short of ammunition near its side's base goes to rearm once a pad of its own is free.
	if (RuleGate::Idle_Aircraft_Seeks_Pad() && House->Is_Human_Player() && !IsALoaner && Team == NULL && HeightAGL == 0 && NavCom == NULL && TarCom == NULL
		&& !In_Radio_Contact() && Is_Weapon_Equipped() && Class->MaxAmmo > 0 && Ammo >= 0 && Ammo < Class->MaxAmmo && Near_Friendly_Structure()) {
		BuildingClass * building = NULL;
		for (int index = 0; index < Class->Dock.Count() && building == NULL; index++) {
			building = Find_Docking_Bay(Class->Dock[index], false);
		}
		if (building != NULL) {
			Assign_Mission(MISSION_ENTER);
			Assign_Destination(building);
			Assign_Target(NULL);
			return(1);
		}
	}

	/*
	**	If the aircraft already has a target, then attack it if possible.
	*/
	if (TarCom != NULL && Rule->AircraftGiveUpFrames > 0 && Target_Hidden_Unfirable()) {
		Assign_Target(NULL);
	}
	if (TarCom != NULL) {
		Assign_Mission(MISSION_ATTACK);
		return(1);
	}

	/*
	**	Transport helicopters don't really do anything but just sit there.
	*/
	if (!Is_Weapon_Equipped()) {
		return(TICKS_PER_SECOND*3);
	}

	/*
	**	Computer controlled helicopters will defend themselves by bouncing around
	**	and looking for a free helipad.
	*/
	if (HeightAGL == 0 && !In_Radio_Contact()) {
		//Scatter(COORD_NONE, true);
		return(TICKS_PER_SECOND*3);
	}

	/*
	**	Perform a special check to hunt for harvesters that are outside of the protective
	**	shield of their base.
	*/
	if (!House->Is_Human_Player() && House->State != STATE_ATTACKED) {
		AbstractClass * target = House->Find_Juicy_Target(PositionCoord);

		if (target != NULL) {
			Assign_Target(target);
			Assign_Mission(MISSION_ATTACK);
		}
	}

	if (House->Is_Human_Player() && !In_Air()) {
		return(MISSION_GUARD);
	}

	return(BASECLASS::Do_MISSION_GUARD());
}


/***********************************************************************************************
 * AircraftClass::Mission_Guard_Area -- Handles the aircraft guard area logic.                 *
 *                                                                                             *
 *    This routine handles area guard logic for aircraft. Aircraft require special handling    *
 *    for this mode since they are to guard area only if they are in a position to do so.      *
 *    Otherwise they just defend themselves.                                                   *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of game frames to delay before calling this routine        *
 *          again.                                                                             *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/10/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int AircraftClass::Do_MISSION_GUARD_AREA(void)
{
	if (Class->IsHTOL && HeightAGL > 0) {
		if (Team == NULL && Engage_Air_Threat()) {
			return(1);
		}
		FlyLocomotionClass * fly = dynamic_cast<FlyLocomotionClass *>(Locomotion.GetInterfacePtr());
		bool const idle_hovering = (fly != NULL && !fly->Is_HTOL_Orbiting() && !Locomotion->Is_Moving());
		if (Team == NULL && (HTOLWantsDock || Ammo == 0 || !House->Is_Human_Player() || idle_hovering)) {
			HTOL_Return_To_Base();
			return(1);
		}
		return(15);
	}
	if (HeightAGL == Class->Flight_Level() && !Holds_Hover()) {
		if (Team == NULL && Engage_Air_Threat()) {
			return(1);
		}
		if (Team == NULL) Enter_Idle_Mode();
		return(1);
	}
	if (TarCom != NULL && Rule->AircraftGiveUpFrames > 0 && Target_Hidden_Unfirable()) {
		Assign_Target(NULL);
	}
	if (TarCom != NULL) {
		Assign_Mission(MISSION_ATTACK);
		return(1);
	}
	return(BASECLASS::Do_MISSION_GUARD_AREA());
}


/// <summary>
/// Does this aircraft hold its height where it stands instead of landing or heading home? Only a type with
/// HoverInPlace=yes that is armed, has ammunition left, is airborne, belongs to no AI team, is not a loaner and is
/// not on its way to a building (hoverhold.h).
/// </summary>
bool AircraftClass::Holds_Hover(void) const
{
	bool const docking = Mission == MISSION_ENTER || MissionQueue == MISSION_ENTER || In_Radio_Contact() != NULL
		|| (NavCom != NULL && NavCom->What_Am_I() == RTTI_BUILDING);
	if (CarryallRules::Holds_Loaded_Water_Hover(
		Class->IsCarryall,
		Has_Toted_Vehicle(),
		Is_Over_Open_Water(),
		HeightAGL >= LEVEL_LEPTON_H,	// not In_Air(): that also asks IsDown, which a flying aircraft is not
		Team != NULL,
		IsALoaner,
		docking,
		RuleGate::Aircraft_Water_Hover())) {
		return(true);
	}
	int const water = RuleGate::Aircraft_Water_Hover() ? WaterHoverTicks : 0;
	if (!Class->IsHoverInPlace && water <= 0) {
		return(false);
	}
	HoverHold::State state;
	state.Key = Class->IsHoverInPlace;
	state.WaterTicks = water;
	state.Armed = Is_Weapon_Equipped();
	state.Ammo = Ammo;
	state.Loaner = IsALoaner;
	state.InTeam = Team != NULL;
	state.Docking = docking;
	state.InAir = HeightAGL >= LEVEL_LEPTON_H;	// not In_Air(): that also asks IsDown, which a flying aircraft is not
	return(HoverHold::Holds(state));
}


/// <summary>
/// Is the aircraft over water with no bridge deck below it?
/// </summary>
bool AircraftClass::Is_Over_Open_Water(void) const
{
	CellClass const & cell = Map[(Coord const &)PositionCoord];
	if (cell.Land_Type() != LAND_WATER) {
		return(false);
	}
	if (!cell.IsUnderBridge || cell.Is_Overlay_Elevated_Rail()) {
		return(true);
	}
	int const deck_h = cell.Bridge_Height_Leptons(PositionCoord);
	return(deck_h <= 0 || PositionCoord.Z < Map.Get_Height_GL(PositionCoord) + deck_h);
}


/// <summary>
/// Is this an empty carryall currently in radio contact to pick up its unit NavCom target?
/// </summary>
bool AircraftClass::Is_Picking_Up_Unit(void) const
{
	if (Class == NULL || !Class->IsCarryall || Has_Toted_Vehicle()) {
		return(false);
	}
	if (Mission != MISSION_MOVE || NavCom == NULL || NavCom->RTTI != RTTI_UNIT) {
		return(false);
	}
	return(In_Radio_Contact() && Contact_With_Whom() == NavCom);
}


/// <summary>
/// Must the aircraft stay up instead of setting down where it is? Under the Definitive rules nothing lands on open
/// water, except a carryall picking up or setting down its vehicle.
/// </summary>
bool AircraftClass::Refuses_Landing_Here(void) const
{
	return(CarryallRules::Refuses_Water_Landing(
		RuleGate::Aircraft_Water_Hover(),
		Is_Over_Open_Water(),
		Class != NULL && Class->IsCarryall,
		Has_Toted_Vehicle(),
		Is_Picking_Up_Unit()));
}


/// <summary>
/// Starts the time an aircraft sent onto water hovers there on guard before it flies home (hoverhold.h).
/// </summary>
void AircraftClass::Start_Water_Hover(void)
{
	WaterHoverTicks = HoverHold::WATER_TICKS;
	DebugString("[HOVER] frame=%d %s #%d hovers over water for %d ticks\n", (int)Frame, Class->Name(), Fetch_ID(), WaterHoverTicks);
}


/// <summary>
/// Can this aircraft engage targets that are in the air?
/// True for an armed aircraft (such as the Orca Fighter or Harpy) whose primary weapon fires
/// an anti-aircraft capable projectile (AA=yes) and does real damage.
/// </summary>
/// <returns>bool; Can this aircraft fight other aircraft?</returns>
bool AircraftClass::Can_Engage_Air(void) const
{
	// Without AircraftAirToAir every airborne target is dropped and none is sought, as in the original.
	if (!Rule->AircraftAirToAir) return(false);
	if (Class->IsCarryall) return(false);
	if (PrimaryWeapon != NULL && PrimaryWeapon->Bullet != NULL && PrimaryWeapon->Bullet->IsAntiAircraft && Combat_Damage(0) > 0) {
		return(true);
	}
	if (Class->IsHTOL && RuleGate::HTOL_Air_Combat() && SecondaryWeapon != NULL && SecondaryWeapon->Bullet != NULL &&
		SecondaryWeapon->Bullet->IsAntiAircraft && Combat_Damage(1) > 0) {
		return(true);
	}
	return(false);
}


/// <summary>
/// Air-to-air auto acquisition for an armed aircraft idling in the air. Looks only for enemy
/// aircraft already within weapon range and, when one is found, switches to the attack mission.
/// Simulation code; it uses the standard (deterministic) threat scan.
/// </summary>
/// <returns>bool; Was an air target acquired and the attack mission assigned?</returns>
bool AircraftClass::Engage_Air_Threat(void)
{
	if (!Can_Engage_Air() || Ammo == 0 || !In_Air()) return(false);

	if (Class->IsHTOL && RuleGate::HTOL_Air_Combat()) {
		int const aa_weapon = (PrimaryWeapon != NULL && PrimaryWeapon->Bullet != NULL && PrimaryWeapon->Bullet->IsAntiAircraft && Combat_Damage(0) > 0)
			? 0 : 1;
		int const max_range = Weapon_Range(aa_weapon);
		if (max_range <= 0) {
			return(false);
		}
		int const air_mask = (1 << RTTI_AIRCRAFT) | (1 << RTTI_INFANTRY);
		TechnoClass * best = NULL;
		int bestval = -1;
		auto consider = [&](TechnoClass * object) {
			if (object == NULL || object == this || !object->IsDown || object->In_Which_Layer() == LAYER_GROUND || !object->In_Air()) {
				return;
			}
			if (object->RTTI == RTTI_AIRCRAFT) {
				if (!CarryallRules::Air_Scan_Accepts(true, static_cast<AircraftClass const *>(object)->Is_Low_Loaded_Carryall())) {
					return;
				}
			} else if (object->RTTI != RTTI_INFANTRY || !static_cast<InfantryClass const *>(object)->Class->IsJumpJet) {
				return;
			}
			if (House->Is_Ally(object) || !In_Range(object, aa_weapon)) {
				return;
			}
			int value = 0;
			if (Evaluate_Object(ThreatType(THREAT_AIR | THREAT_RANGE), air_mask, max_range, object, value) && value > bestval) {
				best = object;
				bestval = value;
			}
		};
		for (int i = 0; i < Map.Layer[LAYER_TOP].Count(); i++) {
			ObjectClass * const obj = Map.Layer[LAYER_TOP][i];
			if (obj != NULL && obj->Is_Techno()) {
				consider(static_cast<TechnoClass *>(obj));
			}
		}
		for (int i = 0; i < Map.Layer[LAYER_AIR].Count(); i++) {
			ObjectClass * const obj = Map.Layer[LAYER_AIR][i];
			if (obj != NULL && obj->Is_Techno()) {
				consider(static_cast<TechnoClass *>(obj));
			}
		}
		if (best == NULL) {
			return(false);
		}
		Assign_Target(best);
		Assign_Mission(MISSION_ATTACK);
		return(true);
	}

	/*
	**	Call the techno level scan directly so that ground threat types are not added in;
	**	only flying targets in range qualify.
	*/
	AbstractClass * target = TechnoClass::Greatest_Threat(ThreatType(THREAT_AIR|THREAT_RANGE), PositionCoord, false);
	if (target == NULL || !target->Is_Techno() || !target->In_Air() || House->Is_Ally(target)) {
		return(false);
	}

	Assign_Target(target);
	Assign_Mission(MISSION_ATTACK);
	return(true);
}


/// <summary>
/// Reports whether the current target is a stealthed object this aircraft can neither see
/// nor fire on. It matches the hidden-target test in TechnoClass::Can_Fire, so a repair
/// weapon still treats a hidden ally as a valid target. Uses house-based visibility only,
/// never the local player's view, so every machine agrees.
/// </summary>
bool AircraftClass::Target_Hidden_Unfirable(void) const
{
	TechnoClass const * techno = Dynamic_Cast<TechnoClass const *>((AbstractClass const *)TarCom);
	if (techno == NULL || techno->House == House) return(false);
	if (techno->Visual_Character(true, House) != VISUAL_HIDDEN) return(false);
	if (Map[techno->Center_Coord()].Is_Sensed(House->HeapID)) return(false);
	return(Combat_Damage() > 0 || !techno->House->Is_Ally(House));
}


/// <summary>
/// Reports whether the current target is one this aircraft cannot fire on for a lasting
/// reason: it is hidden by stealth, or, during an attack, both weapons refuse it outright.
/// Facing, range, reloading, ion storms and this aircraft being stunned do not count.
/// </summary>
bool AircraftClass::Is_Target_Unfirable(void) const
{
	if (Target_Hidden_Unfirable()) return(true);
	if (CurrentMission != MISSION_ATTACK || !Is_Weapon_Equipped() || Ammo == 0) return(false);
	if (IonStormClass::Is_Ion_Storm_Active() || Is_Immobilized()) return(false);

	return(!Weapon_Can_Hit(TarCom, 0) && !Weapon_Can_Hit(TarCom, 1));
}


/// <summary>
/// Reports whether the given weapon could ever fire on the target: facing, range and
/// reloading are ignored, so only a lasting refusal (wrong layer for the projectile,
/// hidden target, no such weapon) counts as false.
/// </summary>
bool AircraftClass::Weapon_Can_Hit(AbstractClass * target, int which) const
{
	if (target == NULL) return(false);
	FireErrorType const error = BASECLASS::Can_Fire(target, which);
	return(error != FIRE_CANT && error != FIRE_ILLEGAL);
}


bool AircraftClass::Secondary_Engages_Air(void) const
{
	WeaponTypeClass const * weapon = Get_Class_Weapon_Data(1)->Weapon;
	if (weapon == NULL || weapon->Bullet == NULL || !weapon->Bullet->IsAntiAircraft) return(false);
	return(!Class->IsCarryall && Combat_Damage() > 0);
}


/// <summary>
/// Chooses the weapon for the next attack pass on the current target: the primary when it
/// can hit the target, otherwise the secondary when that can, otherwise the primary.
/// </summary>
int AircraftClass::Pick_Attack_Weapon(void) const
{
	if (Weapon_Can_Hit(TarCom, 0)) return(0);
	if (Weapon_Can_Hit(TarCom, 1)) return(1);
	return(0);
}


WeaponTypeClass const * AircraftClass::Active_Weapon(void) const
{
	WeaponTypeClass const * weapon = Get_Class_Weapon_Data(ActiveWeapon)->Weapon;
	return(weapon != NULL ? weapon : PrimaryWeapon);
}


/// <summary>
/// Reports whether the rules and this aircraft's type let it fire during the flight leg of
/// a hover attack. Strafing types, carriers, transports and unarmed aircraft never qualify.
/// </summary>
bool AircraftClass::Fires_While_Moving(void)
{
	if (!Rule->AircraftFireWhileMoving || !Class->IsFireWhileMoving) return(false);
	if (Class->IsCarryall || Class->IsHunterSeeker || Class->IsDropship) return(false);
	if (Passenger || Cargo.Is_Something_Attached()) return(false);
	if (!Is_Weapon_Equipped() || Combat_Damage(ActiveWeapon) <= 0) return(false);
	return(!Is_Strafe());
}


/// <summary>
/// Reports whether a fire-while-moving aircraft, airborne and under way on an attack
/// mission, holds its target where a shot on the move is safe: within weapon range, at least
/// two cells away, and no more than 90 degrees off its flight heading. Otherwise the
/// original stop-and-fire sequence handles the shot.
/// </summary>
bool AircraftClass::Can_Shoot_In_Motion(void)
{
	if (CurrentMission != MISSION_ATTACK || TarCom == NULL || Ammo == 0) return(false);
	if (!Fires_While_Moving() || !In_Air() || !Locomotion->Is_Moving_Now()) return(false);
	if (Planar_Distance(TarCom) < 2 * CELL_LEPTON) return(false);
	if (!In_Range(TarCom, ActiveWeapon)) return(false);

	DirType off = PrimaryFacing.Current();
	off -= Direction(TarCom);
	return(!(DirType(DIR_STEP_4) < off));
}


/// <summary>
/// Writes one debug log line, at most once a second per aircraft, describing why the attack
/// mission could not fire. It reads simulation state but never changes it.
/// </summary>
void AircraftClass::Log_Cant_Fire(char const * state)
{
	if (TarCom == NULL || (unsigned)(Frame - CantFireLogFrame) < 15) return;
	CantFireLogFrame = Frame;

	ObjectClass const * object = TarCom->As_ObjectClass();
	DebugString("AircraftAttack: %s #%d %s weapon %d, Can_Fire w0=%d w1=%d, target %s air=%d ground=%d, unfirable %d frames\n",
		Class->Name(), Fetch_ID(), state, ActiveWeapon,
		(int)Can_Fire(TarCom, 0), (int)Can_Fire(TarCom, 1),
		object != NULL ? object->Class_Of()->Name() : "(cell)",
		(int)TarCom->In_Air(), (int)TarCom->On_Ground(), CantFireFrames);
}


/// <summary>
/// Determines whether the player may give this aircraft a fire order.
/// A grounded aircraft with no ammunition must remain available for reloading instead of
/// accepting an attack that it cannot begin.
/// </summary>
/// <returns>Can the player give this aircraft a fire order?</returns>
bool AircraftClass::Can_Player_Fire(void) const
{
	if (Ammo == 0 && !In_Air()) {
		return(false);
	}
	return(BASECLASS::Can_Player_Fire());
}


/***********************************************************************************************
 * AircraftClass::Can_Fire -- Checks to see if the aircraft can fire.                          *
 *                                                                                             *
 *    This routine is used to determine if the aircraft can fire its weapon at the target      *
 *    specified. If it cannot, then the reason why is returned.                                *
 *                                                                                             *
 * INPUT:   target   -- The target that the aircraft might fire upon.                          *
 *                                                                                             *
 *          which    -- The weapon that will be used to fire.                                  *
 *                                                                                             *
 * OUTPUT:  Returns with the reason why it can't fire or with FIRE_OK.                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/05/1996 JLB : Created.                                                                 *
 *   07/11/1996 JLB : Fixed for camera carrying aircraft.                                      *
 *=============================================================================================*/
FireErrorType AircraftClass::Can_Fire(AbstractClass * target, int which) const
{
	if (IonStormClass::Is_Ion_Storm_Active()) {
		return(FIRE_CANT);
	}

	if (Passenger && !Cargo.Is_Something_Attached()) {
		return(FIRE_AMMO);
	}

	/*
	**	Double check to make sure that the facing is roughly toward
	**	the target. If the difference is too great, then firing is
	**	temporarily postponed.
	*/
	DirType dir = SecondaryFacing.Current();
	dir -= Direction(target);
	DirType const cone = (Class->IsHTOL && RuleGate::HTOL_Air_Combat() && target != NULL && target->In_Air())
		? DirType(DIR_STEP_16) : DirType(DIR_STEP_32);
	if (cone < dir) {
		return(FIRE_FACING);
	}

	return(BASECLASS::Can_Fire(target, which));
}


/***********************************************************************************************
 * AircraftClass::Assign_Destination -- Assigns movement destination to the object.            *
 *                                                                                             *
 *    This routine is called when the object needs to have a new movement destination          *
 *    assigned.  Aircraft have their own version of this routine because a fixed-wing plane    *
 *    trying to land will behave poorly if given a new destination while it's landing.         *
 *                                                                                             *
 * INPUT:   destination -- The destination to assign to this object.                           *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/24/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void AircraftClass::Assign_Destination(AbstractClass * dest, bool immediate)
{
	AbstractClass const * const was = NavCom;
	if (dest != NULL) {

		/*
		 * A flying aircraft that is told to go somewhere must abort any landing
		 * approach it might be in the middle of.
		 */
		bool const htol_air_target = (Class->IsHTOL && RuleGate::HTOL_Air_Combat() &&
			dest == TarCom && (Mission == MISSION_ATTACK || MissionQueue == MISSION_ATTACK) &&
			Ammo != 0 && Can_Engage_Air());
		if (dest->In_Air() && !htol_air_target) {
			dest = NULL;
		} else {

			/*
			 * Special docking logic applies when this aircraft has been ordered to
			 * enter a building (a helipad or a repair facility).
			 */
			if (dest->What_Am_I() == RTTI_BUILDING && (Mission == MISSION_ENTER || MissionQueue == MISSION_ENTER)) {
				BuildingClass * destination = (BuildingClass *)dest;

				// A person's order to a busy dock ends the craft's own dock contact, so the search below can place it.
				if (House->Is_Human_Player() && Contact_With_Whom() != destination && In_Radio_Contact() && Is_Busy_Dock_For_Me(destination)) {
					Transmit_Message(RADIO_OVER_OUT);
				}

				if (!In_Radio_Contact()) {

					/*
					 * The destination building is already occupied (no free dock slot).
					 * Try to find an alternate docking bay to head for instead.
					 */
					if (!destination->Has_Free_Dock(this)) {
						ArchiveTarget = dest;

						if (Class->IsHTOL && destination->Class->IsAirstrip) {
							HTOL_Return_To_Base(destination->Center_Coord());
							if (Ready_To_Commence()) {
								Commence();
							}
							return;
						}

						if (destination->Class->IsHelipad || destination->Class->IsAirstrip) {
							dest = NULL;
							for (int index = 0; index < Class->Dock.Count(); index++) {
								dest = Find_Docking_Bay(Class->Dock[index], false, true);
								if (dest != NULL) {
									break;
								}
							}

							Assign_Destination(NULL);

							MissionType mission = MISSION_MOVE;
							if (dest != NULL && Transmit_Message(RADIO_CAN_LOAD, (TechnoClass *)dest) == RADIO_ROGER) {
								Transmit_Message(RADIO_HELLO, (TechnoClass *)dest);
								mission = MISSION_ENTER;
							} else {
								dest = Good_LZ();
								// A person's craft asks for this pad again until it comes free, as a vehicle does at a depot.
								if (House->Is_Human_Player() && Team == NULL) {
									NearbyObject = destination;
								}
							}
							Assign_Mission(mission);
							if (Ready_To_Commence()) {
								Commence();
							}
						}

						if (destination->Class->IsCanUnitRepair) {
							NearbyObject = destination;
							dest = NULL;
						}

					} else {

						/*
						 * The destination is free. Ask permission to dock; if refused,
						 * break contact and fall back on the archive target.
						 */
						if (Transmit_Message(RADIO_DOCKING, (TechnoClass *)dest) != RADIO_ROGER) {
							Transmit_Message(RADIO_OVER_OUT, LParam, NULL);
							if (((BuildingClass *)dest)->Class->IsCanUnitRepair || ((BuildingClass *)dest)->Class->IsCanUnitReload) {
								ArchiveTarget = dest;
								dest = NULL;
							}
						}

						if (destination->Class->IsCanUnitRepair || destination->Class->IsCanUnitReload) {
							if (NavCom != NULL) {
								ArchiveTarget = NavCom;
							}
						} else {
							ArchiveTarget = dest;
						}
					}

				} else {

					/*
					 * This aircraft is already in radio contact. If the destination
					 * building is not yet in contact, perform the docking handshake. If
					 * it is already our own contact there is nothing to do; if it is in
					 * contact with someone else, just stash it as the archive target.
					 */
					TechnoClass * building = Dynamic_Cast<TechnoClass *>(dest);
					if (building != NULL) {
						bool const busy = (building->RTTI == RTTI_BUILDING)
							? !static_cast<BuildingClass *>(building)->Has_Free_Dock(this)
							: building->In_Radio_Contact();
						if (busy) {
							if (Contact_With_Whom() != building) {
								ArchiveTarget = dest;
							}
						} else if (Contact_With_Whom() != building) {
							if (Transmit_Message(RADIO_HELLO, building) == RADIO_ROGER) {
								if (Transmit_Message(RADIO_DOCKING, LParam, NULL) == RADIO_ROGER) {
									return;
								}
								Transmit_Message(RADIO_OVER_OUT, LParam, NULL);
								if (((BuildingClass *)dest)->Class->IsCanUnitRepair || ((BuildingClass *)dest)->Class->IsCanUnitReload) {
									ArchiveTarget = dest;
									dest = NULL;
								}
							}
						}
					}
				}
			}

			/*
			 * If sitting on top of a repair or reload building, make sure power is
			 * restored to the locomotion and break radio contact with it if this
			 * aircraft is being sent somewhere other than that building.
			 */
			CellClass * cellptr = Get_Cell_Ptr();
			BuildingClass * occupier = (BuildingClass *)cellptr->Cell_Occupier();

			while (occupier != NULL) {
				if (occupier != (BuildingClass *)this && occupier->RTTI == RTTI_BUILDING) {
					break;
				}
				occupier = (BuildingClass *)occupier->Next;
			}

			if (occupier != NULL && (occupier->Class->IsCanUnitRepair || occupier->Class->IsCanUnitReload)) {
				if (!Locomotion->Is_Powered() && !IonStormClass::Is_Ion_Storm_Active()) {
					Locomotion->Power_On();
				}

				BuildingClass * contact = (BuildingClass *)Contact_With_Whom();
				if ((FootClass *)contact == (FootClass *)occupier && (FootClass *)dest != (FootClass *)contact) {
					Transmit_Message(RADIO_OVER_OUT, LParam, NULL);
				}
			}
		}
	}

	BASECLASS::Assign_Destination(dest, immediate);

	/*
	**	A new cell given while the move mission already runs (a repeated move order) is checked like the first:
	**	the mission goes back to choosing its landing zone (status 0). Without this the new cell went straight to
	**	the locomotor, so an order onto water landed the aircraft on the water.
	*/
	if (RuleGate::Aircraft_Water_Hover() && dest != NULL && dest != was && dest->RTTI == RTTI_CELL && !Class->IsCarryall
		&& CurrentMission == MISSION_MOVE && MissionQueue == MISSION_NONE && Status != 0) {
		Status = 0;
	}
}


/***********************************************************************************************
 * AircraftClass::In_Which_Layer -- Calculates the display layer of the aircraft.              *
 *                                                                                             *
 *    This examines the aircraft to determine what display layer it should be located          *
 *    in. Fixed wing aircraft must always be in the top layer if they are flying even though   *
 *    they may be low to the ground.                                                           *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the layer that this aircraft resides in.                              *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/20/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
LayerType AircraftClass::In_Which_Layer(void) const
{
	return(Locomotion->In_Which_Layer());
}


int AircraftClass::Look_Range(void) const
{
	int sight_range = Rank_Sight_Range();
	if (HeightAGL == 0) {
		sight_range = 1;
	}
	return(IonStormClass::Sim_Sight_Range(std::min(sight_range, 10)));
}


/***********************************************************************************************
 * AircraftClass::Look -- Aircraft will look if they are on the ground always.                 *
 *                                                                                             *
 *    Aircraft perform a look operation according to their sight range. If the aircraft is     *
 *    on the ground, then it will look a distance of one cell regardless of what its           *
 *    specified sight range is.                                                                *
 *                                                                                             *
 * INPUT:   incremental -- Is this an incremental look?                                        *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/23/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void AircraftClass::Look(bool incremental, bool dont_map)
{
	assert(!IsInLimbo);

	int sight_range = Rank_Sight_Range();
	if (HeightAGL == 0) {
		sight_range = 1;
	}

	if (sight_range) {
		sight_range = IonStormClass::Sim_Sight_Range(std::min(sight_range, 10));	// Dust storms cut sight.
		Map.Sight_From(PositionCoord, sight_range, House, incremental, dont_map);
		Discover_Seen_Objects(sight_range);
	} else {
		if (Scen->Special.IsFogOfWar) {
			sight_range = Rule->AircraftFogReveal;
			Map.Sight_From(PositionCoord, sight_range, House, false, false, true, HeightAGL < (Rule->FlightLevel / 2));
		}
	}
}


/***********************************************************************************************
 * AircraftClass::Write_INI -- Store the units to the INI database.                            *
 *                                                                                             *
 *    This routine will store all the unit data to the INI database.                           *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database object to store to.                         *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void AircraftClass::Write_INI(CCINIClass & ini)
{
	/*
	 * First, clear out all existing aircraft data from the ini file.
	 */
	ini.Clear(INI_NAME);

	/*
	 * Write the aircraft data out.
	 */
	for (int index = 0; index < Aircraft.Count(); index++) {
		AircraftClass * air = Aircraft[index];
		if (air != NULL && !air->IsInLimbo && air->IsActive) {
			char	uname[10];
			char	buf[128];

			sprintf(uname, "%d", index);

			sprintf(buf, "%s,%s,%d,%d,%d,%d,%s,%s,%d,%d,%d,%d",
				(char const *)air->House->Class->IniName,
				(char const *)air->Class->IniName,
				(int)(air->HealthRatio*256),
				air->PositionCell.X,
				air->PositionCell.Y,
				air->PrimaryFacing.Current().As_Dir256(),
				MissionClass::Mission_Name(air->Mission),
				(air->Tag != NULL) ? (char const *)air->Tag->Class->IniName : "None",
				air->Veterancy.To_Integer(),
				air->Group,
				air->IsTeamRecruitable,
				air->IsAutocreateRecruitable
				);
			ini.Put_String(INI_NAME, uname, buf);
		}
	}
}


/***********************************************************************************************
 * AircraftClass::Read_INI -- Reads aircraft object data from an INI file.                     *
 *                                                                                             *
 *    This routine is used to read the aircraft object data from the INI file buffer           *
 *    specified. This is used by the scenario loader code to interpret the INI file and        *
 *    create the specified objects therein.                                                    *
 *                                                                                             *
 * INPUT:   buffer   -- Pointer to the INI buffer.                                             *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/26/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void AircraftClass::Read_INI(CCINIClass const & ini)
{
	AircraftClass	* air;      // Working unit pointer.
	AircraftType	classid;    // Unit class.
	char				buf[128];

	int counter = ini.Entry_Count(INI_NAME);

	for (int index = 0; index < counter; index++) {
		char const * entry = ini.Get_Entry(INI_NAME, index);

		ini.Get_String(INI_NAME, entry, NULL, buf, sizeof(buf));
		if (MapRules::Field_Count(buf) < MapRules::Object_Fields(NewINIFormat >= 4)) {
			DebugString("[%s] entry %s is incomplete and is skipped\n", INI_NAME, entry);
			continue;
		}

		HouseClass * inhousep = House_From_Name(strtok(buf, ","));
		if (inhousep != NULL) {
			classid = AircraftTypeClass::From_Name(strtok(NULL, ","));

			if (classid != AIRCRAFT_NONE) {
				air = new AircraftClass(AircraftTypes[classid], inhousep);
				if (air) {

					/*
					**	Read the raw data.
					*/
					int strength = atoi(strtok(NULL, ","));

					Cell cell;
					Coord coord;
					if (NewINIFormat >= 4) {
						unsigned short x = atoi(strtok(NULL, ","));
						unsigned short y = atoi(strtok(NULL, ","));
						cell = Cell(x,y);
					} else {
						int c = atoi(strtok(NULL, ","));
						cell = Cell(c);
					}

					coord = cell;

					Dir256 dir = (Dir256)atoi(strtok(NULL, ","));

					MissionType mission = MissionClass::Mission_From_Name(strtok(NULL, ","));

					TagTypeClass * tp = TagTypeClass::From_Name(strtok(NULL,","));
					if (tp != NULL) {
						TagClass * tt = Find_Or_Make(tp);
						if (tt != NULL) {
							air->Attach_Tag(tt);
						}
					}

					char * token = strtok(NULL, ",");
					if (token != NULL) {
						air->Veterancy.From_Integer(atoi(token));
					}

					token = strtok(NULL, ",");
					if (token != NULL) {
						air->Group = atoi(token);
					}

					token = strtok(NULL, ",");
					if (token != NULL) {
						air->IsTeamRecruitable = atoi(token) != 0;
					}

					token = strtok(NULL, ",");
					if (token != NULL) {
						air->IsAutocreateRecruitable = atoi(token) != 0;
					}

					if (Map.Is_Valid(cell) && air->Unlimbo(coord, dir)) {
						air->Strength = ((double)air->Class->MaxStrength) * strength / 256.0;
						if (air->Strength > air->Class->MaxStrength-3) air->Strength = air->Class->MaxStrength;
						if (air->Strength == 0) air->Strength = 1;
						if (mission != MISSION_NONE) {
							air->Assign_Mission(mission);
							air->Commence();
						} else {
							air->Enter_Idle_Mode();
						}
					} else {
						/*
						**	If the aircraft could not be unlimboed, then this is a catastrophic error
						**	condition. Delete the aircraft.
						*/
						delete air;
					}
				}
			}
		}
	}
}


/// <summary>
/// Reads this aircraft back in from the save game stream.
/// The aircraft is withdrawn from the target tracker under the identity it is carrying now,
/// since the one it is about to be given is the one it was saved with. Post_Load enters it
/// again once that identity has arrived.
/// </summary>
/// <param name="stream">The stream to read this object from.</param>
/// <returns>Returns with S_OK if the aircraft was loaded successfully.</returns>
HRESULT STDMETHODCALLTYPE AircraftClass::Load(IStream * stream)
{
	TargetTracker.Remove_Index(Fetch_ID());
	return(BASECLASS::Load(stream));
}


/// <summary>
/// Lists the members this aircraft carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void AircraftClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(Class);
	stream.Serialize(IsToSpendAmmo);
	stream.Serialize(Passenger);
	stream.Serialize(IsKamikaze);
	stream.Serialize(field_35B);
	stream.Serialize(IsLockedStraight);
	stream.Serialize(SightTimer);
	stream.Serialize(AttacksRemaining);
	stream.Serialize(IsReadyToCommence);
	if (stream.Version() >= 0x000205) {
		stream.Serialize(CantFireFrames);
	} else if (stream.Is_Loading()) {
		CantFireFrames = 0;
	}
	if (stream.Version() >= 0x000208) {
		stream.Serialize(ActiveWeapon);
	} else if (stream.Is_Loading()) {
		ActiveWeapon = 0;
	}
	if (stream.Version() >= SaveStamps::Leap_Damage_Water_Hover) {
		stream.Serialize(WaterHoverTicks);
	} else if (stream.Is_Loading()) {
		WaterHoverTicks = 0;
	}
	if (stream.Version() >= SaveStamps::HTOL_Airstrip) {
		stream.Serialize(HTOLWantsDock);
	} else if (stream.Is_Loading()) {
		HTOLWantsDock = false;
	}
	if (stream.Version() >= SaveStamps::Aircraft_Spawner_Lifecycle) {
		stream.Serialize(SpawnOwner);
	} else if (stream.Is_Loading()) {
		SpawnOwner = NULL;
	}
	if (stream.Version() >= SaveStamps::Upstream_Sync_1226) {
		stream.Serialize(SalvoShotsRemaining);
	} else if (stream.Is_Loading()) {
		SalvoShotsRemaining = 0;
	}
	if (stream.Is_Loading()) {
		CantFireLogFrame = -1000;
	}
}


/// <summary>
/// Enters this aircraft in the target tracker under the identity it was saved with.
/// </summary>
void AircraftClass::Post_Load(void)
{
	BASECLASS::Post_Load();

	FlightDynamics::Share_Hover_Cell = Share_Hover_Cell;
	TargetTracker.Add_Index(Fetch_ID(), this);
}


/// <summary>
/// Is this aircraft ready to move on to its next mission step?
/// An aircraft that is holding a locked heading, or that is on a sticky or rescue
/// mission, is left to finish what it is doing.
/// </summary>
/// <returns>bool; Is the aircraft ready to commence?</returns>
bool AircraftClass::Ready_To_Commence(void)
{
	if (CurrentMission != MISSION_STICKY && CurrentMission != MISSION_RESCUE && !IsLockedStraight) {
		if (IsReadyToCommence) {
			return(true);
		}
		return(false);
	}
	return(false);
}


/// <summary>
/// Adds this aircraft's state to the running checksum.
/// This routine is used by the network synchronization check to prove that every machine
/// agrees about the condition of this aircraft.
/// </summary>
/// <param name="crc">The checksum engine to submit this object's state to.</param>
void AircraftClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc(Passenger);
	crc(IsKamikaze);
	crc(field_35B);
	crc((int)SightTimer);
	crc(AttacksRemaining);
	crc(CantFireFrames);
	crc(ActiveWeapon);
	crc(WaterHoverTicks);
	if (Class != NULL && Class->Salvo > 0) {
		crc(SalvoShotsRemaining);
	}
	if (SpawnOwner != NULL) {
		crc(SpawnOwner->Fetch_RTTI());
		crc(SpawnOwner->Fetch_ID());
	}
	if (Locomotion != NULL) {
		if (RocketLocomotionClass const * rocket = dynamic_cast<RocketLocomotionClass const *>(Locomotion.GetInterfacePtr())) {
			rocket->Compute_CRC(crc);
		} else if (FlyLocomotionClass const * fly = dynamic_cast<FlyLocomotionClass const *>(Locomotion.GetInterfacePtr())) {
			fly->Compute_CRC(crc);
		}
	}
}


/// <summary>
/// Removes all references to the specified object.
/// This routine is called when an object is about to disappear, so that this aircraft is
/// not left holding a pointer to it.
/// </summary>
/// <param name="target">The object that is going away.</param>
/// <param name="all">Should even the loosest of references be severed?</param>
void AircraftClass::Detach(AbstractClass const * target, bool all)
{
	BASECLASS::Detach(target, all);
	if (Class == target) {
		Class = NULL;
	}
	if (SpawnOwner == target) {
		SpawnOwner = NULL;
	}
}


/// <summary>
/// Fetches the altitude that this aircraft should settle at.
/// An empty carryall touches right down when it has been sent to enter a helipad or
/// repair bay, but otherwise a carryall holds station just above the ground so that it
/// can pick up or set down its cargo.
/// </summary>
/// <returns>Returns with the height above ground level to settle at.</returns>
LONG STDMETHODCALLTYPE AircraftClass::Landing_Altitude(void)
{
	TechnoClass * contact = In_Radio_Contact() ? Contact_With_Whom() : NULL;
	bool const contact_is_building = contact != NULL && contact->RTTI == RTTI_BUILDING;
	bool const building_accepts_pad = contact_is_building &&
		(((BuildingClass *)contact)->Class->IsCanUnitRepair ||
		 ((BuildingClass *)contact)->Class->IsHelipad ||
		 ((BuildingClass *)contact)->Class->IsAirstrip);

	int const target_height_agl = (contact != NULL && !contact_is_building) ? contact->HeightAGL : 0;

	return(CarryallRules::Landing_Altitude(
		Class->IsCarryall,
		Has_Toted_Vehicle(),
		In_Radio_Contact(),
		Mission == MISSION_ENTER,
		contact_is_building,
		building_accepts_pad,
		target_height_agl,
		Class->Flight_Level()));
}


/// <summary>
/// Fetches the facing that this aircraft should land at.
/// The aircraft lines itself up with whatever it is in radio contact with, since that is
/// the helipad or unit it has come to service. Failing that it holds its present heading
/// while loaded, or settles into the default parked pose.
/// </summary>
/// <returns>Returns with the facing to land at.</returns>
LONG STDMETHODCALLTYPE AircraftClass::Landing_Direction(void)
{
	TechnoClass * tptr = Contact_With_Whom();
	if (tptr != NULL) {
		if (tptr->RTTI == RTTI_BUILDING && ((BuildingClass *)tptr)->Class->IsAirstrip) {
			return(DirType(((BuildingClass *)tptr)->Class->RunwayFacing).As_Dir8());
		}
		return(tptr->PrimaryFacing.Current().As_Dir8());
	}
	if (Cargo.Is_Something_Attached() || StartDelivery::Is_Held(this)) {
		return(SecondaryFacing.Current().As_Dir8());
	}
	return(Rule->PoseDir);
}


/// <summary>
/// Is this aircraft carrying anything?
/// The locomotor asks this so that it can fly a loaded aircraft differently from an
/// empty one.
/// </summary>
/// <returns>Returns with true if there is cargo aboard this aircraft.</returns>
BOOL STDMETHODCALLTYPE AircraftClass::Is_Loaded(void)
{
	return(Cargo.Is_Something_Attached());
}


/// <summary>
/// Should this aircraft attack by strafing?
/// The locomotor asks this in order to choose between a strafing run and an attack made
/// from a hover. Only a visible and unguided projectile is suited to strafing.
/// </summary>
/// <returns>Returns with true if the aircraft should make strafing attack runs.</returns>
LONG STDMETHODCALLTYPE AircraftClass::Is_Strafe(void)
{
	const WeaponDataStruct * data = Get_Class_Weapon_Data(ActiveWeapon);
	if (data == NULL) {
		return(false);
	}
	WeaponTypeClass *weapon = data->Weapon;
	if (weapon == NULL || weapon->Bullet == NULL) {
		return(false);
	}
	bool const projectile_strafes = (weapon->Bullet->ROT <= 1 && !weapon->Bullet->IsInvisible);
	return(AttackCtrl::Resolve_Strafe(Class->AttackController, true, projectile_strafes, Class->IsHTOL));
}


/// <summary>
/// Is this aircraft locked into straight and level flight?
/// The locomotor asks this so that it will not turn the aircraft while it is committed
/// to an attack run.
/// </summary>
/// <returns>Returns with true if the aircraft must hold its present heading.</returns>
LONG STDMETHODCALLTYPE AircraftClass::Is_Locked(void)
{
	return(IsLockedStraight);
}


/// <summary>
/// Starts this aircraft on its assigned mission.
/// The aircraft is released from any straight and level flight restriction before the
/// normal commence processing takes over.
/// </summary>
/// <returns>bool; Was the mission commenced?</returns>
bool AircraftClass::Commence(void)
{
	IsLockedStraight = false;
	return(BASECLASS::Commence());
}


/// <summary>
/// Should this aircraft be quietly removed once it leaves the map?
/// A loaner, or an aircraft belonging to a team that is on its way off the map, has no
/// further business in the scenario and is deleted rather than left to fly forever.
/// </summary>
/// <returns>bool; Should this aircraft be deleted when it flies off the map?</returns>
bool AircraftClass::Should_Delete_Off_Map(void)
{
	if (TarCom == NULL && IsLocked) {
		if ((Team == NULL && IsALoaner) || (Team != NULL && Team->Is_Leaving_Map())) {
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Spends a round of this aircraft's ammunition.
/// Aircraft do not lose ammunition through the normal firing sequence -- their supply is
/// accounted for by the mission code instead -- so this override does nothing at all.
/// </summary>
void AircraftClass::Reduce_Ammunition(void)
{
	//nothing
}


void AircraftClass::Spend_Pending_Ammo(void)
{
	SalvoShotsRemaining = 0;
	AirSalvo::Spend_Pending_Ammo(IsToSpendAmmo, Ammo);
}


int AircraftClass::Effective_Salvo_Shots(void)
{
	return(AirSalvo::Effective_Shots(Class != NULL ? Class->Salvo : -1, Is_Strafe() != 0));
}


void AircraftClass::Assign_Target(AbstractClass * target)
{
	AbstractClass * old_target = TarCom;
	BASECLASS::Assign_Target(target);
	if (TarCom != old_target) {
		SalvoShotsRemaining = 0;
		if (IsToSpendAmmo && !Is_Strafe() && (Class == NULL || !Class->Is_Curley_Shuffle())) {
			Spend_Pending_Ammo();
		}
	}
}


bool AircraftClass::Can_Deploy_Now(void) const
{
	if (Is_Immobilized()) {
		return(false);
	}
	if (On_Ground()) {
		CellClass const * cellptr = &Map[PositionCell];
		if (cellptr != NULL && cellptr->Is_Near_Tunnel_NW()) {
			return(false);
		}
	}
	bool const has_building = (Map[(Coord const &)PositionCoord].Cell_Building() != NULL);
	bool drop_cell_passable = true;
	if (Class != NULL && Class->IsCarryall && Has_Toted_Vehicle()) {
		drop_cell_passable = Carryall_Drop_Cell_Terrain_OK(Toted_Vehicle(), Map[(Coord const &)PositionCoord]);
	}
	return(AirDeploy::Allows_Aircraft_Can_Deploy_Now(
		Class != NULL && Class->IsCarryall,
		TClass->Max_Passengers(),
		Cargo.How_Many(),
		On_Ground(),
		has_building,
		drop_cell_passable));
}


/// <summary>
/// Is this aircraft to be treated as a ground vehicle?
/// An aircraft sitting on the ground occupies its cell and is handled like any other
/// vehicle by the code that asks this question.
/// </summary>
/// <returns>bool; Should this aircraft be considered a vehicle?</returns>
bool AircraftClass::Considered_Vehicle(void) const
{
	return(On_Ground());
}


UnitClass * AircraftClass::Toted_Vehicle(void) const
{
	if (Class == NULL || !Class->IsCarryall) {
		return(NULL);
	}
	for (ObjectClass * obj = Cargo.Attached_Object(); obj != NULL; obj = obj->Next) {
		if (obj->RTTI == RTTI_UNIT) {
			return((UnitClass *)obj);
		}
	}
	return(NULL);
}


bool AircraftClass::Has_Toted_Vehicle(void) const
{
	return(Toted_Vehicle() != NULL);
}


bool AircraftClass::Is_Low_Loaded_Carryall(void) const
{
	return(CarryallRules::Is_Low_Loaded_Carryall(IsDown, HeightAGL, Has_Toted_Vehicle()));
}


bool AircraftClass::On_Ground(void) const
{
	return(CarryallRules::On_Ground_State(IsDown, HeightAGL, Has_Toted_Vehicle(), BASECLASS::On_Ground()));
}


bool AircraftClass::In_Air(void) const
{
	return(CarryallRules::In_Air_State(IsDown, HeightAGL, Has_Toted_Vehicle(), BASECLASS::In_Air()));
}


/// <summary>
/// Sends this aircraft plummeting out of the sky.
/// This routine is used when an airborne aircraft is destroyed. Rather than simply
/// vanishing, the aircraft is stunned and set rocking so that it tumbles to the ground.
/// The kill is credited, any attached trigger is sprung, and the cargo dies with it.
/// </summary>
/// <param name="source">The object responsible for the kill. This may be NULL.</param>
/// <returns>bool; Was the aircraft sent into a crash?</returns>
bool AircraftClass::Crash(TechnoClass * source)
{
	if (HeightAGL > 0) {
		if (Strength > 0) {
			if (source != NULL && Tag != NULL) {
				Tag->Spring(TEVENT_FIRST_DAMAGED, this);
			}
			if (Tag != NULL && IsActive) {
				Tag->Spring(TEVENT_FIRST_DAMAGED_ANY, this);
			}
			if (Tag != NULL) {
				if (IsActive && source != NULL) {
					Tag->Spring(TEVENT_FIRST_DAMAGED_ANY, this, CELL_NONE, false, source);
				}
			}
			if (!IsActive) {
				return(true);
			}
			Record_The_Kill(source);
			if (!IsActive) {
				return(true);
			}
			Strength = 0;
		}
		IsRocking = true;
		Transmit_Message(RADIO_OVER_OUT);
		Stun();
		Kill_Cargo(source);

		RockingSidewaysPerFrame = Random_Double(0.10, 0.25);
		if (Random_Pick(0, 1) == 0) {
			RockingSidewaysPerFrame = -RockingSidewaysPerFrame;
		}
		RockingForwardsPerFrame = Random_Double(0.0, 0.1);

		Detach_This_From_All(this, false);
		return(true);
	}
	return(false);
}


/// <summary>
/// Fetches the run time type of this object.
/// </summary>
/// <returns>Returns with RTTI_AIRCRAFT.</returns>
RTTIType AircraftClass::Fetch_RTTI(void) const
{
	return(RTTI_AIRCRAFT);
}


/// <summary>
/// Fetches the class identifier of this object.
/// This routine is part of the persistence support. The save/load machinery uses the
/// class identifier to recreate an object of the correct type when a game is restored.
/// </summary>
/// <param name="retval">Pointer to the identifier to fill in.</param>
/// <returns>Returns with S_OK, or E_POINTER if no destination was supplied.</returns>
HRESULT STDMETHODCALLTYPE AircraftClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_AircraftClass;
	return(S_OK);
}


/// <summary>
/// Fetches the descriptive name of this aircraft.
/// </summary>
/// <returns>Returns with a pointer to the name given to this aircraft's type.</returns>
char const * AircraftClass::Full_Name(void) const
{
	return(Class->GivenName);
}


/// <summary>
/// Fetches the direction that this aircraft's weapon is pointing.
/// An aircraft carries its weapon on the secondary facing, so this is what the targeting
/// and rendering code is told when it asks about the turret.
/// </summary>
/// <returns>Returns with the current turret facing.</returns>
DirType AircraftClass::Turret_Facing(void) const
{
	return(SecondaryFacing.Current());
}


/***********************************************************************************************
 * AircraftClass::Class_Of -- Fetches a reference to the class type for this object.           *
 *                                                                                             *
 *    This routine will fetch a reference to the TypeClass of this object.                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with reference to the type class of this object.                           *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
ObjectTypeClass const * AircraftClass::Class_Of(void) const
{
	return(Class);
}
