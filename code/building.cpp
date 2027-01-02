/*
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

/* $Header: /CounterStrike/BUILDING.CPP 5     3/13/97 5:18p Joe_b $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : BUILDING.CPP                                                 *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : September 10, 1993                                           *
 *                                                                                             *
 *                  Last Update : October 27, 1996 [JLB]                                       *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   BuildingClass::AI -- Handles non-graphic AI processing for buildings.                     *
 *   BuildingClass::Active_Click_With -- Handles cell selection for buildings.                 *
 *   BuildingClass::Animation_AI -- Handles normal building animation processing.              *
 *   BuildingClass::Assign_Target -- Assigns a target to the building.                         *
 *   BuildingClass::Begin_Mode -- Begins an animation mode for the building.                   *
 *   BuildingClass::BuildingClass -- Constructor for buildings.                                *
 *   BuildingClass::Can_Demolish -- Can the player demolish (sell back) the building?          *
 *   BuildingClass::Can_Enter_Cell -- Determines if building can be placed down.               *
 *   BuildingClass::Can_Fire -- Determines if this building can fire.                          *
 *   BuildingClass::Can_Player_Move -- Can this building be moved?                             *
 *   BuildingClass::Captured -- Captures the building.                                         *
 *   BuildingClass::Center_Coord -- Fetches the center coordinate for the building.            *
 *   BuildingClass::Charging_AI -- Handles the special charging logic for Tesla coils.         *
 *   BuildingClass::Check_Point -- Fetches the landing checkpoint for the given flight pattern.*
 *   BuildingClass::Click_With -- Handles clicking on the map while the building is selected.  *
 *   BuildingClass::Crew_Type -- This determines the crew that this object generates.          *
 *   BuildingClass::Death_Announcement -- Announce the death of this building.                 *
 *   BuildingClass::Debug_Dump -- Displays building status to the monochrome screen.           *
 *   BuildingClass::Detach -- Handles target removal from the game system.                     *
 *   BuildingClass::Detach_All -- Possibly abandons production according to factory type.      *
 *   BuildingClass::Docking_Coord -- Fetches the coordinate to use for docking.                *
 *   BuildingClass::Draw_It -- Displays the building at the location specified.                *
 *   BuildingClass::Drop_Debris -- Drops rubble when building is destroyed.                    *
 *   BuildingClass::Enter_Idle_Mode -- The building will enter its idle mode.                  *
 *   BuildingClass::Exit_Coord -- Determines location where object will leave it.              *
 *   BuildingClass::Exit_Object -- Initiates an object to leave the building.                  *
 *   BuildingClass::Factory_AI -- Handle factory production and initiation.                    *
 *   BuildingClass::Find_Exit_Cell -- Find a clear location to exit an object from this buildin*
 *   BuildingClass::Fire_Direction -- Fetches the direction of firing.                         *
 *   BuildingClass::Fire_Out -- Handles when attached animation expires.                       *
 *   BuildingClass::Flush_For_Placement -- Handles clearing a zone for object placement.       *
 *   BuildingClass::Get_Image_Data -- Fetch the image pointer for the building.                *
 *   BuildingClass::Grand_Opening -- Handles construction completed special operations.        *
 *   BuildingClass::Greatest_Threat -- Searches for target that building can fire upon.        *
 *   BuildingClass::How_Many_Survivors -- This determine the maximum number of survivors.      *
 *   BuildingClass::Init -- Initialize the building system to an empty null state.             *
 *   BuildingClass::Limbo -- Handles power adjustment as building goes into limbo.             *
 *   BuildingClass::Mark -- Building interface to map rendering system.                        *
 *   BuildingClass::Mission_Attack -- Handles attack mission for building.                     *
 *   BuildingClass::Mission_Construction -- Handles mission construction.                      *
 *   BuildingClass::Mission_Deconstruction -- Handles building deconstruction.                 *
 *   BuildingClass::Mission_Guard -- Handles guard mission for combat buildings.               *
 *   BuildingClass::Mission_Harvest -- Handles refinery unloading harvesters.                  *
 *   BuildingClass::Mission_Missile -- State machine for nuclear missile launch.               *
 *   BuildingClass::Mission_Repair -- Handles the repair (active) state for building.          *
 *   BuildingClass::Mission_Unload -- Handles the unload mission for a building.               *
 *   BuildingClass::Pip_Count -- Determines "full" pips to display for building.               *
 *   BuildingClass::Power_Output -- Fetches the current power output from this building.       *
 *   BuildingClass::Read_INI -- Reads buildings from INI file.                                 *
 *   BuildingClass::Receive_Message -- Handle an incoming message to the building.             *
 *   BuildingClass::Remap_Table -- Fetches the remap table to use for this building.           *
 *   BuildingClass::Remove_Gap_Effect -- Stop a gap generator from jamming cells               *
 *   BuildingClass::Repair -- Initiates or terminates the repair process.                      *
 *   BuildingClass::Repair_AI -- Handle the repair (and sell) logic for the building.          *
 *   BuildingClass::Revealed -- Reveals the building to the specified house.                   *
 *   BuildingClass::Rotation_AI -- Process any turret rotation required of this building.      *
 *   BuildingClass::Sell_Back -- Controls the sell back (demolish) operation.                  *
 *   BuildingClass::Shape_Number -- Fetch the shape number for this building.                  *
 *   BuildingClass::Sort_Y -- Returns the building coordinate used for sorting.                *
 *   BuildingClass::Take_Damage -- Inflicts damage points upon a building.                     *
 *   BuildingClass::Target_Coord -- Return the coordinate to use when firing on this building. *
 *   BuildingClass::Toggle_Primary -- Toggles the primary factory state.                       *
 *   BuildingClass::Turret_Facing -- Fetches the turret facing for this building.              *
 *   BuildingClass::Unlimbo -- Removes a building from limbo state.                            *
 *   BuildingClass::Update_Buildables -- Informs sidebar of additional construction options.   *
 *   BuildingClass::Value -- Determine the value of this building.                             *
 *   BuildingClass::What_Action -- Determines action to perform if click on specified object.  *
 *   BuildingClass::What_Action -- Determines what action will occur.                          *
 *   BuildingClass::Write_INI -- Write out the building data to the INI file specified.        *
 *   BuildingClass::delete -- Deallocates building object.                                     *
 *   BuildingClass::new -- Allocates a building object from building pool.                     *
 *   BuildingClass::~BuildingClass -- Destructor for building type objects.                    *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#define INCLUDE_COM
#include "always.h"
#include "animcreate.h"
#include "aieconomy.h"
#include "aifix.h"
#include "maprules.h"
#include "savestamps.h"
#include "_theater.h"
#include "shpmeta.h"
#include "simcrowd.h"
#include "urbandirector.h"
#include "ailog.h"
#include "aipersonality.h"
#include "urbanplan.h"
// --- base-2442 ---
#include "aibasectl.h"
#include "airepairrules.h"
// --- base-2442 end ---

#include "building.h"
#include "foundryart.h"
#include "foundrylogic.h"
#include "buildinganimlogic.h"
#include "repairpause.h"

extern bool Phase2_Optimisations;	// defined in logic.cpp (benchmark-only switch)

#include "_convert.h"
#include "_keyboar.h"
#include "_map.h"
#include "_rect.h"
#include "_rtti.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "_weapon.h"
#include "achievements.h"
#include "airharv.h"
#include "aircraft.h"
#include "airctype.h"
#include "anim.h"
#include "animtype.h"
#include "artfile.h"
#include "blight.h"
#include "bsurface.h"
#include "buildqueue.h"
#include "builtype.h"
#include "buildingflame.h"
#include "bullet.h"
#include "bullettype.h"
#include "burstsound.h"
#include "tertiary.h"
#include "ccfile.h"
#include "ccrand.h"
#include "cell.h"
#include "cheats.h"
#include "classlist.h"
#include "combat.h"
#include "conquer.h"
#include "data.h"
#include "dbgprint.h"
#include "defenceresponse.h"
#include "defencetarget.h"
#include "depotrally.h"
#include "harvesterexit.h"
#include "htol.h"
#include "upgradepreq.h"
#include "deployedvehicle.h"
#include "dialog.h"
#include "draw.h"
#include "drive.h"
#include "dsurface.h"
#include "empulse.h"
#include "event.h"
#include "factory.h"
#include "factorydoor.h"
#include "fog.h"
#include "garrisonhold.h"
#include "barracksflaglogic.h"
#include "techflaglogic.h"
#include "garrisonlook.h"
#include "turretsinklogic.h"
#include "tc_engine_glue.h"
#include "viewdiag.h"
#include "turretsink.h"
#include "leaverubble.h"
#include "globals.h"
#include "goptions.h"
#include "gpumaterial.h"
#include "barracksdoor.h"
#include "handstairs.h"
#include "hdpictures.h"
#include "horde.h"
#include "house.h"
#include "hud.h"
#include "houstype.h"
#include "iloco.h"
#include "ilocos.h"
#include "incdec.h"
#include "infantry.h"
#include "infatype.h"
#include "inline.h"
#include "ion.h"
#include "ipiggy.h"
#include "isotile.h"
#include "isotype.h"
#include "light.h"
#include "lightcon.h"
#include "missiontrace.h"
#include "mono.h"
#include "musicalchairs.h"
#include "objective.h"
#include "overlay.h"
#include "overtype.h"
#include "partsys.h"
#include "queue.h"
#include "revent.h"
#include "rmgtech.h"
#include "rules.h"
#include "savestream.h"
#include "scheme.h"
#include "selllogic.h"
#include "session.h"
#include "shaderfx.h"
#include "shapeset.h"
#include "smudtype.h"
#include "stimer.h"
#include "structfx.h"
#include "sun.h"
#include "super.h"
#include "suprtype.h"
#include "swizzle.h"
#include "tactical.h"
#include "tag.h"
#include "tagtype.h"
#include "techcapture.h"
#include "tevent.h"
#include "trigger.h"
#include "trigtype.h"
#include "techtype.h"
#include "threatsensor.h"
#include "tiberium.h"
#include "tibstorage.h"
#include "tracker.h"
#include "tube.hh"
#include "unit.h"
#include "unitchatter.h"
#include "unittype.h"
#include "building3d.h"
#include "gputerrain.h"
#include "vehicle3d.h"
#include "veteranlogic.h"
#include "video.h"
#include "vox.h"
#include "wallsight.h"
#include "warhead.h"
#include "weapon.h"
#include "convert.h"
#include "palette.h"
#include "_palette.h"
#include "voc.h"

#include "color.hh"

#include "renderinterp.h"
#include "gamemode.h"
#include "rulegate.h"
#include "techpower.h"
#include "paveplan.h"
#include "wallrise.h"
#include "collapsefx.h"
#include "cloak.h"
#include "gpusprite.h"
#include "gpulight.h"
#include "gpupost.h"
#include "devoptions.h"
#include "compositedirty.h"
#include "spritefx.h"

#include <algorithm>
#include "voxel.h"
#include "spawner.h"
#include "unitind.h"
#include "unitindlogic.h"
#include "hitsparks.h"

#include <cctype>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>


char const * const BuildingClass::INI_NAME = "Structures";


DynamicVectorClass<BuildingClass *> UnitRepairFacilities;


static bool Has_Firestorm_Hood_Anim_For(BuildingTypeClass const * cls)
{
	if (cls == NULL) {
		return(false);
	}
	auto const is_fs = [](int super) {
		return(super >= 0 && super < SuperWeaponTypes.Count() && SuperWeaponTypes[super]->Type == SUPER_FIRESTORM);
	};
	return(BuildingAnimLogic::Has_Firestorm_Hood_Anim(
		is_fs(cls->SuperWeapon) || is_fs(cls->SuperWeapon2) || is_fs(cls->SuperWeapon3),
		cls->AnimData[BANIM_SPECIAL_ONE].Anim));
}


enum SAMState {
	SAM_READY,					// Launcher can be facing any direction tracking targets.
	SAM_FIRING					// Stationary while missile is being fired.
};


static HouseClass * Find_Garrison_Revert_House(void);

static bool Is_Neutral_Or_Special_House(HouseClass const * house)
{
	if (house == NULL || house->Class == NULL) {
		return(true);
	}
	if (house->Class->House == HOUSE_NEUTRAL || house->Class->Side == SIDE_CIVILIAN) {
		return(true);
	}
	if (house->Class->IniName[0] != '\0') {
		if (stricmp(house->Class->IniName, "Neutral") == 0 || stricmp(house->Class->IniName, "Special") == 0) {
			return(true);
		}
	}
	return(false);
}


// Announcer lines for structures. Presentation only: these read synced state, write none,
// and every new line falls back to what the original game said at the same event.
static BuildingClass const * BreachedGarrison = NULL;	// garrison an assaulter is clearing this frame
static int BreachedGarrisonFrame = -1;
static int GarrisonTransferDepth = 0;	// above zero while a garrison hands a structure over

struct GarrisonTransferScope {
	GarrisonTransferScope(void) {GarrisonTransferDepth++;}
	~GarrisonTransferScope(void) {GarrisonTransferDepth--;}
};

bool BuildingClass::Is_Garrison_Transfer(void)
{
	return(GarrisonTransferDepth > 0);
}


static VoxType Tech_Capture_Line(BuildingTypeClass const * type)
{
	unsigned char const names = type->Tech_Name_Flags();
	if (type->IsHospital || (names & (BuildingTypeClass::TECHNAME_HOSPITAL | BuildingTypeClass::TECHNAME_HOSP)) != 0) return(VOX_HOSPITAL_CAPTURED);
	if (type->IsArmory || (type->GrantsVeterancy > 0 && type->ToBuild != RTTI_UNITTYPE)) return(VOX_ARMORY_CAPTURED);
	if (Rulesets::Is_Definitive() && (names & BuildingTypeClass::TECHNAME_MECH_BAY) != 0) return(VOX_MECH_BAY_CAPTURED);
	if ((names & BuildingTypeClass::TECHNAME_MUTANT_HOVEL) != 0) return(VOX_MUTANT_HOVEL_CAPTURED);
	if ((names & BuildingTypeClass::TECHNAME_CIVILIAN_ARRAY) != 0) return(VOX_ARRAY_CAPTURED);
	return(VOX_NONE);
}


static VoxType Structure_Lost_Line(BuildingClass const * building, bool destroyed)
{
	BuildingTypeClass const * type = building->Class;
	if (destroyed && GameModes::Is_Drop_Bay_Type(type)) return(VOX_DROP_BAY_LOST);
	if (type->CanBeOccupied) return(VOX_GARRISON_LOST);
	if (type->IsConstructionYard) return(VOX_CONYARD_LOST);
	if (type->IsWeaponsFactory) return(VOX_WAR_FACTORY_LOST);
	if (type->IsRefinery) return(VOX_REFINERY_LOST);
	if (stricmp(type->IniName, "TSPIKE") == 0) return(Extended_Voice_Or(VOX_DERRICK_LOST, destroyed ? VOX_TECH_DESTROYED : VOX_TECH_LOST));
	if (type->IsTechBuilding || Tech_Capture_Line(type) != VOX_NONE) return(destroyed ? VOX_TECH_DESTROYED : VOX_TECH_LOST);
	return(VOX_NONE);
}


/// <summary>
/// Will the owner have exactly one structure left once this one is gone? Counts what the
/// short-game defeat check counts (HouseClass::Tracking_Add).
/// </summary>
static bool Is_Last_Structure_Left(BuildingClass const * building)
{
	if (building->Class->IsInsignificant || building->Considered_Vehicle()) return(false);
	int left = 0;
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * other = Buildings[index];
		if (other == building || other->House != building->House || !other->IsActive || other->Strength <= 0) continue;
		if (other->Class->IsInsignificant || other->Considered_Vehicle()) continue;
		if (++left > 1) return(false);
	}
	return(left == 1);
}


/// <summary>
/// Picks the line for a capture that the local player makes or suffers.
/// </summary>
static VoxType Capture_Voice(BuildingClass const * building, HouseClass const * newowner)
{
	BuildingTypeClass const * type = building->Class;
	if (newowner->Is_Player_Control()) {
		if (type->CanBeOccupied) return(Extended_Voice_Or(VOX_STRUCTURE_GARRISONED, VOX_BUILDING_CAPTURED));
		if (stricmp(type->IniName, "TSPIKE") == 0) return(Extended_Voice_Or(VOX_DERRICK_CAPTURED, VOX_BUILDING_CAPTURED));
		VoxType const specific = Tech_Capture_Line(type);
		if (type->IsTechBuilding || specific != VOX_NONE) {
			return(Extended_Voice_Or(specific, Extended_Voice_Or(VOX_TECH_CAPTURED, VOX_BUILDING_CAPTURED)));
		}
		return(VOX_BUILDING_CAPTURED);
	}

	bool const breached = BreachedGarrison == building && BreachedGarrisonFrame == Frame;
	if (type->CanBeOccupied) {
		bool const abandoned = !breached && Is_Neutral_Or_Special_House(newowner);
		return(Extended_Voice_Or(abandoned ? VOX_STRUCTURE_ABANDONED : VOX_GARRISON_LOST, VOX_BUILDING_CAPTURED));
	}
	if (Is_Neutral_Or_Special_House(newowner)) return(VOX_BUILDING_CAPTURED);
	VoxType voice = Extended_Voice_Or(Structure_Lost_Line(building, false), Extended_Voice_Or(VOX_OUR_BUILDING_CAPTURED, VOX_BUILDING_CAPTURED));
	if (Is_Extended_Voice_Ready(VOX_LAST_STRUCTURE) && Is_Last_Structure_Left(building)) {
		voice = VOX_LAST_STRUCTURE;
	}
	return(voice);
}


/// <summary>
/// Speaks the under-attack line for a garrison or tech structure of the local player. These
/// types are Insignificant, so HouseClass::Attacked (and its base alert) never sees them.
/// </summary>
static void Announce_Structure_Attacked(BuildingClass const * building, TechnoClass const * source)
{
	static CDTimerClass<SystemTimerClass> _garrison_delay;
	static CDTimerClass<SystemTimerClass> _tech_delay;

	if (!building->House->Is_Player_Control() || building->House->Is_Ally(source)) return;
	bool const garrison = building->Class->CanBeOccupied && building->Cargo.How_Many() > 0;
	VoxType voice = garrison ? VOX_GARRISON_UNDER_ATTACK : (building->Class->IsTechBuilding ? VOX_TECH_UNDER_ATTACK : VOX_NONE);
	if (voice == VOX_TECH_UNDER_ATTACK && stricmp(building->Class->IniName, "TSPIKE") == 0) {
		voice = Extended_Voice_Or(VOX_DERRICK_UNDER_ATTACK, VOX_TECH_UNDER_ATTACK);
	}
	CDTimerClass<SystemTimerClass> & delay = garrison ? _garrison_delay : _tech_delay;
	if (voice == VOX_NONE || delay > 0 || !Is_Extended_Voice_Ready(voice)) return;
	Speak(voice);
	delay = int(TIMER_MINUTE * Rule->SpeakDelay);
}


/*
**	Garrison fire bookkeeping. While a garrisoned structure lets one of its occupants
**	shoot, these name that occupant and its cargo slot so the weapon, range, rate of fire
**	and muzzle queries answer for that soldier. They are set and cleared within a single
**	call of BuildingClass::Garrison_Fire_AI (never across ticks), so they hold no game
**	state and need no saving.
*/
static BuildingClass const * GarrisonShooterHost = NULL;
static InfantryClass const * GarrisonShooter = NULL;
static int GarrisonShooterSlot = 0;

enum {
	GARRISON_PIP_STEP = 4,			// Pixels between occupant pips, as a unit's transport pips.
	GARRISON_PIP_MAX = 20
};


/*
**	Garrison sandbag ring (render only; defined beside BuildingClass::Draw_Garrison_Look).
*/
static bool Garrison_Sandbags_Shown(BuildingClass const * building);
static bool Garrison_Held(BuildingClass const * building);
static HouseClass const * Garrison_Look_House(BuildingClass const * building);
static void Pave_Around(BuildingClass * building);
static void Draw_Garrison_Sandbags(BuildingClass const * building, Point2D const & point, Rect const & cliprect, bool back);
static Rect Garrison_Sandbag_Rect(BuildingClass const * building);
static void Garrison_Sandbag_Change_Check(BuildingClass const * building);
static bool Tech_Flag_Type(BuildingTypeClass const * type);
static bool Tech_Flag_Owned(BuildingClass const * building);
static bool Tech_Flag_Shown(BuildingClass const * building);
static void Draw_Garrison_Flag(BuildingClass const * building, Point2D const & point, Rect const & cliprect);
static Rect Garrison_Flag_Rect(BuildingClass const * building);
static void Draw_Garrison_Barricades(BuildingClass const * building, Point2D const & point, Rect const & cliprect);
static void Draw_Garrison_Accent(BuildingClass const * building, ShapeSet const * art, int frame, Point2D const & point, Rect const & cliprect);
static Rect Garrison_Barricade_Rect(BuildingClass const * building);
struct GarrisonArtStruct
{
	ShapeSet const * Shape = NULL;		// The garrison drawing.
	int Body = 0;						// Its body frame for the state (fortified or clean, intact or damaged).
	bool Damaged = false;
	bool Fortified = true;
	ShapeSet const * Depth = NULL;		// The z-shape made for that frame, on the same canvas.
	Point2D Stock;						// The pixel of the building z-shape that lies at the draw point.
	int Lift = 0;						// Rows the drawing reaches below the original body.
};
static GarrisonArtStruct const * Garrison_Art(BuildingClass const * building);
static Rect Garrison_Art_Rect(BuildingClass const * building);
static Rect Garrison_Art_Area(BuildingClass const * building, Point2D const & size);
static void Draw_Garrison_Art(BuildingClass const * building, GarrisonArtStruct const & art, ShapeSet const * body, int frame, Point2D const & point, Rect const & cliprect);
static bool Garrison_Damaged_Look(BuildingClass const * building);
static bool Garrison_Muzzle_Coord(BuildingClass const * building, int slot, Coord & coord);
static void Garrison_Note_Shot(BuildingClass const * building, Coord const & target, WeaponTypeClass const * weapon);
static void Draw_Garrison_Effects(BuildingClass const * building, Point2D const & point, Rect const & cliprect);


/// <summary>
/// Fetches the weapon a garrison occupant fires from inside a structure: the elite or
/// normal OccupyWeapon of its type, falling back to its own primary weapon.
/// </summary>
static WeaponTypeClass * Garrison_Occupant_Weapon(InfantryClass const * inf)
{
	if (inf == NULL) return(NULL);
	TechnoTypeClass const * itype = inf->Techno_Type_Class();
	if (itype != NULL) {
		if (inf->Veterancy.Is_Elite() && itype->EliteOccupyWeapon != NULL) {
			return(itype->EliteOccupyWeapon);
		}
		if (itype->OccupyWeapon != NULL) {
			return(itype->OccupyWeapon);
		}
	}
	WeaponDataStruct const * wdata = inf->Get_Class_Weapon_Data(0);
	if (wdata != NULL && wdata->Weapon != NULL && wdata->Weapon->Attack > 0) {
		return(wdata->Weapon);
	}
	return(NULL);
}


/// <summary>
/// The range of a weapon fired from a garrison: 120% of the weapon's own range.
/// </summary>
static int Garrison_Range(WeaponTypeClass const * weapon)
{
	if (weapon == NULL) return(0);
	return((weapon->Range * 6) / 5);
}


static RGBClass Get_House_Garrison_RGB(HouseClass const * house)
{
	if (house != NULL) {
		RGBClass const & rgb = house->RemapColorRGB;
		if (rgb.Get_Red() != 0 || rgb.Get_Green() != 0 || rgb.Get_Blue() != 0) {
			return(rgb);
		}
		if (house->Class != NULL) {
			if (house->Class->House == HOUSE_GOOD || house->Class->Side == SIDE_GDI || house->ActLike == HOUSE_GOOD) {
				return(RGBClass(255, 210, 48));
			}
			if (house->Class->House == HOUSE_BAD || house->Class->Side == SIDE_NOD || house->ActLike == HOUSE_BAD) {
				return(RGBClass(230, 32, 32));
			}
			if (house->Class->House == HOUSE_MUTANT || house->Class->Side == SIDE_MUTANT) {
				return(RGBClass(64, 210, 80));
			}
		}
		if (house->Is_Player_Control()) {
			return(RGBClass(255, 210, 48));
		}
	}
	return(RGBClass(200, 200, 200));
}


bool Building_Uses_Gpu_3D_Light(BuildingTypeClass const * bclass, bool gpu_lights)
{
	if (!gpu_lights || bclass == NULL || bclass->LightIntensity <= 0) {
		return false;
	}
	char const * n = bclass->IniName;
	if (n == NULL) {
		return false;
	}
	if (bclass->IsInvisibleInGame) {
		return false;
	}
	return stricmp(n, "GALITE") == 0 || stricmp(n, "GATECH") == 0;
}


[[maybe_unused]] static PipEnum Get_House_Garrison_Pip(HouseClass const * house)
{
	RGBClass rgb = Get_House_Garrison_RGB(house);
	int r = rgb.Get_Red();
	int g = rgb.Get_Green();
	int b = rgb.Get_Blue();

	if (r > 160 && g > 130 && b < 110) {
		return(PIP_YELLOW);
	}
	if (r > g + 40 && r > b + 40) {
		return(PIP_RED);
	}
	if (b > r + 30 && b >= g) {
		return(PIP_BLUE);
	}
	if (g > r + 20 && g > b + 20) {
		return(PIP_GREEN);
	}
	if (r > 180 && g > 180 && b > 180) {
		return(PIP_WHITE);
	}
	if (house != NULL && house->Class != NULL) {
		if (house->Class->House == HOUSE_GOOD || house->Class->Side == SIDE_GDI || house->ActLike == HOUSE_GOOD) {
			return(PIP_YELLOW);
		}
		if (house->Class->House == HOUSE_BAD || house->Class->Side == SIDE_NOD || house->ActLike == HOUSE_BAD) {
			return(PIP_RED);
		}
	}
	return(house != NULL && house->Is_Player_Control() ? PIP_GREEN : PIP_BLUE);
}


/***********************************************************************************************
 * BuildingClass::BuildingClass -- Constructor for buildings.                                  *
 *                                                                                             *
 *    This routine inserts a building into the object tracking system.                         *
 *    It is placed into a limbo state unless a location is provided for                        *
 *    it to unlimbo at.                                                                        *
 *                                                                                             *
 * INPUT:   type  -- The structure type to make this object.                                   *
 *                                                                                             *
 *          house -- The owner of this building.                                               *
 *                                                                                             *
 *          pos   -- The position to unlimbo the building. If -1 is                            *
 *                   specified, then the building remains in a limbo                           *
 *                   state.                                                                    *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   04/21/1994 JLB : Created.                                                                 *
 *   08/07/1995 JLB : Fixed act like value to match expected value.                            *
 *=============================================================================================*/
BuildingClass::BuildingClass(BuildingTypeClass const * type, HouseClass * house) :
	BASECLASS(house),
	Class((BuildingTypeClass* )type),
	Factory(0),
	IsToRebuild(false),
	IsToRepair(false),
	IsAllowedToSell(true),
	IsReadyToCommence(false),
	IsRepairing(false),
	IsWrenchVisible(false),
	IsGoingToBlow(false),
	IsSurvivorless(false),
	IsCharging(false),
	IsCharged(false),
	IsCaptured(false),
	HasOpened(false),
	CountDown(0),
	BState(BSTATE_NONE),
	QueueBState(BSTATE_NONE),
	WhoLastHurtMe(HOUSE_FIRST),
	WhomToRepay(NULL),
	AnimToTrack(NULL),
	LastStrength(0),
	PlacementDelay(0),
	IsOn(true),
	IsNominal(false),
	LastSuperWeaponIndex(-1),
	TurretIndex(-1),
	BuildingLight(NULL),
	GateTimer(0),
	LightSource(NULL),
	LaserFenceFrame(0),
	LaserFenceRise(0),
	FirestormWallFrame(0),
	LastRenderRect(RECT_NONE),
	LastRenderCoord(COORD_NONE),
	LastRenderOffset(Point2D(0,0)),
	IsTargetOrdered(false),
	IsIonHijacked(false),
	IsDamagedAnims(false),
	IsFogged(false),
	HasBuildupData(false),
	IsPoweredOn(true),
	CloakGeneratorState(0),
	CurrentCloakRadius(0),
	TranslucencyLevel(0),
	Brightness(NORMAL_LIGHT),
	UpgradeLevel(0),
	GateFrame(-1),
	QueueNumber(0),
	LampColor(0),
	LastFlameSpawnFrame(-1),
	IsRubble(false),
	IsCaptureFreeUnitSpawned(false)
{
	Create_ID();
	if (house != NULL) {
		ActLike = ProductionFaction::House_Origin(house);
	}

	for (int i = 0; i < BUILDING_UPGRADE_MAX; i++) {
		Upgrades[i] = NULL;
	}

	if (Class != NULL) {
		BarrelPitch.Set_Desired(Class->StartPitch);
	}
	BuildingStage.Set_Stage(0);

	Buildings.Add(this);

	Init();

	memset(Anims, 0, sizeof(Anims));

	FactoryPtrTracker.Add(this);
	AnimPtrTracker.Add(this);
	TargetTracker.Add_Index(Fetch_ID(), this);

	if (Class != NULL) {
		if (Class->IsCanUnitRepair) {
			UnitRepairFacilities.Add(this);
		}
		IsCloakable = Class->IsCloakable;
	}
}


/***********************************************************************************************
 * BuildingClass::~BuildingClass -- Destructor for building type objects.                      *
 *                                                                                             *
 *    This destructor for building objects will put the building in limbo if possible.         *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/18/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
BuildingClass::~BuildingClass(void)
{
	// A refused load leaves buildings without type or house.
	bool const linked = (Class != NULL && House != NULL);

	if (LightSource != NULL) {
		LightSource->Disable(false);
		delete LightSource;
		LightSource = NULL;
	}

	Detach_This_From_All(this, true);
	if (linked) {
		Limbo();
	}
	Buildings.Delete(this);
	End_Anim(BANIM_ALL);

	if (GameActive && linked && Class->IsCloakGenerator) {
		Disable_Cloak_Generator();
		CurrentCloakRadius = 1;
		Cloaking_AI(true);
	}

	if (linked) {
		House->Update_Present_Super_Weapons();
	}

	if (GameActive && linked) {
		if (Strength != LastStrength) {
			House->RecalcPower = true;
		}
		if (GameActive && Class) {
			if (!IsRubble && House) {
				House->Tracking_Remove(this);
			}
			Limbo();
		}
	}

	delete Factory;
	Factory = NULL;

	AnimPtrTracker.Delete(this);
	FactoryPtrTracker.Delete(this);
	TargetTracker.Remove_Index(Fetch_ID());

	if (linked && Class->IsCanUnitRepair) {
		UnitRepairFacilities.Delete(this);
	}

	Class = NULL;
	IsActive = false;
}


/***********************************************************************************************
 * BuildingClass::Receive_Message -- Handle an incoming message to the building.               *
 *                                                                                             *
 *    This routine handles an incoming message to the building. Messages regulate the          *
 *    various cooperative ventures between buildings and units. This might include such        *
 *    actions as coordinating the construction yard animation with the actual building's       *
 *    construction animation.                                                                  *
 *                                                                                             *
 * INPUT:   from     -- The originator of the message received.                                *
 *                                                                                             *
 *          message  -- The radio message received.                                            *
 *                                                                                             *
 *          param    -- Reference to an optional parameter that might be used to return        *
 *                      extra information to the message originator.                           *
 *                                                                                             *
 * OUTPUT:  Returns with the response to the message (typically, this is just RADIO_OK).       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/09/1994 JLB : Created.                                                                 *
 *   06/26/1995 JLB : Forces refinery load anim to start immediately.                          *
 *   08/13/1995 JLB : Uses ScenarioInit for special loose "CAN_LOAD" check.                    *
 *=============================================================================================*/
RadioMessageType BuildingClass::Receive_Message(RadioClass * from, RadioMessageType message, intptr_t & param)
{
	switch (message) {

		case RADIO_HELLO:
			if (Class->IsAerialRefinery && Strength > 0 && from != NULL && from->RTTI == RTTI_UNIT) {
				UnitClass const * from_unit = static_cast<UnitClass const *>(from);
				bool const from_passive = from_unit->House != NULL && from_unit->House->Class != NULL && from_unit->House->Class->IsMultiplayPassive;
				if (AirHarv::Can_Dock_At_Aerial_Refinery(from_unit->Class->IsAerialHarvester, from_passive, true, from_unit->Class->Dock.Is_In_List(Class), from_unit->House->Is_Ally(House))) {
					if (Contact_With_Whom() == NULL || Contact_With_Whom() == from) {
						Set_Radio_Contact(from);
						return(RADIO_ROGER);
					}
					return(RADIO_NEGATIVE);
				}
			}
			if (Is_Multi_Dock() && from != NULL && from->RTTI == RTTI_AIRCRAFT) {
				if (Strength == 0 || !House->Is_Ally(from) || !static_cast<TechnoClass *>(from)->House->Is_Ally(this)) {
					return(RADIO_NEGATIVE);
				}
				int const slot = MultiDock::Assign_Slot(DockSlots, Dock_Capacity(), from);
				if (slot < 0) {
					return(RADIO_NEGATIVE);
				}
				DockReloadTimers[slot] = 0;
				Set_Radio_Contact(MultiDock::Primary_Occupant(DockSlots, Dock_Capacity()));
				return(RADIO_ROGER);
			}
			break;

		/*
		**	This message is received as a request to attach/load/dock with this building.
		**	Verify that this is allowed and return the appropriate response.
		*/
		case RADIO_CAN_LOAD: {
			BASECLASS::Receive_Message(from, message, param);
			if (Class->CanBeOccupied && from != NULL && from->RTTI == RTTI_INFANTRY) {
				/*
				**	Garrison: the decision is shared with the mouse-action query so that the
				**	cursor and the simulation always agree.
				*/
				if (Garrison_Entry_Type(static_cast<InfantryClass *>(from)) != 0) {
					return(RADIO_ROGER);
				}
				return(RADIO_NEGATIVE);
			}
			bool const civ_aerial_can_load = (Class->IsAerialRefinery && from != NULL && from->RTTI == RTTI_UNIT
				&& AirHarv::Can_Dock_At_Aerial_Refinery(
					((UnitClass *)from)->Class->IsAerialHarvester,
					((UnitClass *)from)->House != NULL && ((UnitClass *)from)->House->Class != NULL && ((UnitClass *)from)->House->Class->IsMultiplayPassive,
					true,
					((UnitClass *)from)->Class->Dock.Is_In_List(Class),
					((UnitClass *)from)->House->Is_Ally(House)));
			if (!civ_aerial_can_load && !House->Is_Ally(from)) return(RADIO_STATIC);
			if (Mission == MISSION_CONSTRUCTION || Mission == MISSION_DECONSTRUCTION || BState == BSTATE_CONSTRUCTION) return(RADIO_NEGATIVE);
			if (!IsOn || StunDuration > 0) return(RADIO_NEGATIVE);
			if ((Class->IsArmory || Class->IsHospital) && from != NULL && from->RTTI == RTTI_INFANTRY) {
				if (Ammo == 0) {
					return(RADIO_NEGATIVE);
				}
				InfantryClass const * inf = static_cast<InfantryClass const *>(from);
				if (Class->IsArmory && inf->Veterancy.Is_Elite()) {
					return(RADIO_NEGATIVE);
				}
				if (Class->IsHospital && inf->Strength >= inf->Class->MaxStrength) {
					return(RADIO_NEGATIVE);
				}
				return(RADIO_ROGER);
			}
			if (!ScenarioInit && !Has_Free_Dock(from)) return(RADIO_NEGATIVE);
			if (Class->IsCanUnitRepair) {
				if (Class->IsTechBuilding && Is_Neutral_Or_Special_House(House)) {
					return(RADIO_STATIC);
				}
				if (from->RTTI == RTTI_UNIT || (from->RTTI == RTTI_AIRCRAFT)) {
					if (Transmit_Message(RADIO_ON_DEPOT, from) != RADIO_ROGER) {
						return(RADIO_ROGER);
					}
				}
				return(RADIO_NEGATIVE);
			}
			if (CarryallRules::Rejects_Non_Repair_Dock(
				Class->IsCanUnitRepair,
				from->RTTI == RTTI_AIRCRAFT,
				from->RTTI == RTTI_AIRCRAFT && ((AircraftClass *)from)->Has_Toted_Vehicle())) {
				return(RADIO_NEGATIVE);
			}
			if (Class->IsHelipad) {
				if (CarryallRules::Can_Dock_Helipad(
					from->What_Am_I() == RTTI_AIRCRAFT,
					from->What_Am_I() == RTTI_AIRCRAFT && ((AircraftClass *)from)->Class->IsHTOL,
					from->What_Am_I() == RTTI_AIRCRAFT && ((AircraftClass *)from)->Class->Dock.Is_In_List(Class))) {
					return(RADIO_ROGER);
				}
				return(RADIO_NEGATIVE);
			}
			if (Class->IsAirstrip) {
				if (CarryallRules::Can_Dock_Airstrip(
					from->What_Am_I() == RTTI_AIRCRAFT,
					from->What_Am_I() == RTTI_AIRCRAFT && ((AircraftClass *)from)->Class->IsHTOL,
					from->What_Am_I() == RTTI_AIRCRAFT && ((AircraftClass *)from)->Class->Dock.Is_In_List(Class))) {
					return(RADIO_ROGER);
				}
				return(RADIO_NEGATIVE);
			}
			bool const aerial_dock_ok = (Class->IsAerialRefinery && from->RTTI == RTTI_UNIT
				&& AirHarv::Can_Dock_At_Aerial_Refinery(
					((UnitClass *)from)->Class->IsAerialHarvester,
					((UnitClass *)from)->House != NULL && ((UnitClass *)from)->House->Class != NULL && ((UnitClass *)from)->House->Class->IsMultiplayPassive,
					true,
					((UnitClass *)from)->Class->Dock.Is_In_List(Class),
					((UnitClass *)from)->House->Is_Ally(House)));
			if (Class->IsDockUnload && CarryallRules::Can_Dock_Resource(
				from->RTTI == RTTI_UNIT,
				from->RTTI == RTTI_UNIT && ((UnitClass *)from)->Class->IsToHarvest,
				from->RTTI == RTTI_UNIT && ((UnitClass *)from)->Class->Dock.Is_In_List(Class),
				aerial_dock_ok || (from->RTTI == RTTI_UNIT && ((UnitClass *)from)->House->Is_Ally(House)),
				ScenarioInit != 0,
				Cargo.Is_Something_Attached())) {
				if (Class->IsAerialRefinery && !ScenarioInit) {
					Coord const pad = Docking_Coord();
					for (int i = 0; i < Units.Count(); i++) {
						UnitClass const * other = Units[i];
						if (other == NULL || other == from || !other->IsActive || other->IsInLimbo || other->Strength <= 0) {
							continue;
						}
						if (other->Is_Aerial_Perched() && Point2D(other->PositionCoord).Distance_To(Point2D(pad)) <= 96) {
							return(RADIO_NEGATIVE);
						}
					}
				}
				return(RADIO_ROGER);
			}
			if (Class->IsWeeder && CarryallRules::Can_Dock_Resource(
				from->RTTI == RTTI_UNIT,
				from->RTTI == RTTI_UNIT && ((UnitClass *)from)->Class->IsToVeinHarvest,
				from->RTTI == RTTI_UNIT && ((UnitClass *)from)->Class->Dock.Is_In_List(Class),
				from->RTTI == RTTI_UNIT && ((UnitClass *)from)->House->Is_Ally(House),
				ScenarioInit != 0,
				Cargo.Is_Something_Attached())) {
				return(RADIO_ROGER);
			}
			return(RADIO_STATIC);
		}

		/*
		**	This message is received when the object has attached itself to this
		**	building.
		*/
		case RADIO_IM_IN:
			if (Mission == MISSION_DECONSTRUCTION) {
				return(RADIO_NEGATIVE);
			}
			if (Class->CanBeOccupied && from != NULL && from->RTTI == RTTI_INFANTRY) {
				InfantryClass * inf = static_cast<InfantryClass *>(from);
				int entry = Garrison_Entry_Type(inf);
				if (entry == 0) {
					return(RADIO_NEGATIVE);
				}
				if (entry == 2) {
					/*
					**	Assaulter breach: the enemy garrison is wiped out and the
					**	assaulter takes the building over.
					*/
					Achievements_Note_Garrison_Breach(inf, House);
					BreachedGarrison = this;
					BreachedGarrisonFrame = Frame;
					Eject_Garrison(false, true);
					Kill_Cargo(inf);
					Assign_Target(NULL);
					if (inf->Class == NULL || !inf->Class->IsOccupier) {
						/*
						**	A pure assaulter (not an occupier) only clears the structure;
						**	it reverts to neutral and the assaulter steps back out.
						*/
						Eject_Garrison(true);
						return(RADIO_NEGATIVE);
					}
				}
				if (Cargo.How_Many() >= Max_Occupants()) {
					return(RADIO_NEGATIVE);
				}
				if (GarrisonHold::Entry_Takes_Over(House == inf->House, Cargo.How_Many(), House->Is_Ally(inf))) {

					/*
					**	The change of owner detaches this structure from every navigation
					**	computer in the game, which would leave the rest of a squad that was
					**	ordered in together standing outside. Remember the soldiers of the
					**	new owner's side still walking in (scanned in the fixed Infantry
					**	vector order) and hand them their destination back afterwards.
					*/
					enum { MAX_ENTRANTS = 64 };
					InfantryClass * entrants[MAX_ENTRANTS];
					int entrantcount = 0;
					for (int index = 0; index < Infantry.Count() && entrantcount < MAX_ENTRANTS; index++) {
						InfantryClass * other = Infantry[index];
						if (other == NULL || other == inf || !other->IsActive || other->IsInLimbo) continue;
						if (other->NavCom != this) continue;
						if (other->Mission != MISSION_ENTER && other->MissionQueue != MISSION_ENTER) continue;
						if (other->House == NULL || !other->House->Is_Ally(inf->House)) continue;
						entrants[entrantcount++] = other;
					}

					{
						GarrisonTransferScope transfer;
						Captured(inf->House);
					}

					for (int index = 0; index < entrantcount; index++) {
						InfantryClass * other = entrants[index];
						if (other->IsActive && !other->IsInLimbo && other->NavCom == NULL) {
							other->NavCom = this;
						}
					}
				}
				if (Mission != MISSION_ATTACK) {
					Assign_Mission(MISSION_GUARD);
				}
				IsReadyToCommence = true;
				Mark(MARK_CHANGE);
				return(RADIO_ROGER);
			}
			if (Is_Multi_Dock() && Class->IsCanUnitReload && !Class->IsCanUnitRepair && !Class->IsHospital && !Class->IsArmory) {
				if (from != NULL && Transmit_Message(RADIO_PREPARED, from) == RADIO_NEGATIVE) {
					from->Assign_Mission(MISSION_SLEEP);
				}
				return(RADIO_ROGER);
			}
			if (Class->IsCanUnitRepair || Class->IsCanUnitReload || Class->IsHospital || Class->IsArmory) {
				IsReadyToCommence = true;
				Assign_Mission(MISSION_REPAIR);
				from->Assign_Mission(MISSION_SLEEP);
				return(RADIO_ROGER);
			}
			if (Class->IsDockUnload || Class->IsWeeder) {
				from->Assign_Mission(MISSION_UNLOAD);
				return(RADIO_ROGER);
			}
			break;

		/*
		**	Docking maneuver maintenance message. See if new order should be given to the
		**	unit trying to dock.
		*/
		case RADIO_DOCKING: {
			BASECLASS::Receive_Message(from, message, param);

			if ((Class->IsHospital || Class->IsArmory) && (Ammo == 0 || !IsOn || StunDuration > 0)) {
				TechnoClass * tech = dynamic_cast<TechnoClass *>(from);
				if (tech != NULL) {
					tech->Assign_Archive_Target(NULL);
					tech->NearbyObject = NULL;
					if (ArchiveTarget != NULL) {
						tech->Assign_Mission(MISSION_MOVE);
						tech->Assign_Destination(ArchiveTarget);
					}
				}
				return(RADIO_NEGATIVE);
			}

			if (!IsOn || StunDuration > 0) {
				return(RADIO_NEGATIVE);
			}

			if (Class->IsCanUnitRepair) {
				if (Class->IsTechBuilding && Is_Neutral_Or_Special_House(House)) {
					return(RADIO_NEGATIVE);
				}
				RadioClass * radio = Contact_With_Whom();
				if (radio != NULL && radio == from) {
					if (Transmit_Message(RADIO_NEED_REPAIR) == RADIO_NEGATIVE) {
						return(RADIO_NEGATIVE);
					}
				}
			}

			if (Is_Multi_Dock() && Class->IsCanUnitReload) {
				if (!Is_In_Dock_Contact(from)) {
					if (Find_Free_Dock_Slot() < 0) {
						for (int i = 0; i < Dock_Capacity(); i++) {
							FootClass * occupant = dynamic_cast<FootClass *>(DockSlots[i]);
							if (occupant != NULL && occupant != from
								&& Transmit_Message(RADIO_ON_DEPOT, occupant) == RADIO_ROGER
								&& Transmit_Message(RADIO_ALL_DONE, occupant) == RADIO_ROGER) {
								occupant->Assign_Destination(&Map[occupant->Nearby_Location(this)]);
								occupant->Assign_Mission(MISSION_MOVE);
								return(RADIO_ROGER);
							}
						}
						return(RADIO_NEGATIVE);
					}
					if (!Establish_Dock_Contact(from)) {
						return(RADIO_NEGATIVE);
					}
				}
				if (Transmit_Message(RADIO_NEED_TO_MOVE, from) == RADIO_ROGER) {
					param = (intptr_t)this;
					if (Transmit_Message(RADIO_MOVE_HERE, param, from) == RADIO_YEA_NOW_WHAT) {
						Transmit_Message(RADIO_TETHER, from);
					}
				}
				return(RADIO_ROGER);
			}

			/*
			**	If this building is already in radio contact, then it might
			**	be able to satisfy the request to load by bumping off any
			**	preoccupying task.
			*/
			if (Class->IsCanUnitReload && !Is_Multi_Dock()) {
				FootClass * radio = (FootClass *)Contact_With_Whom();
				if (radio != NULL && radio != from) {
					if (Transmit_Message(RADIO_ON_DEPOT) == RADIO_ROGER) {
						if (Transmit_Message(RADIO_ALL_DONE) == RADIO_ROGER) {
							radio->Assign_Destination(&Map[radio->Nearby_Location(this)]);
							radio->Assign_Mission(MISSION_MOVE);
							return(RADIO_ROGER);
						}
					}
					return(RADIO_NEGATIVE);
				}
			}

			if (Class->IsHospital || Class->IsArmory) {
				if (Contact_With_Whom() != from) {
					if (Transmit_Message(RADIO_NEED_REPAIR) != RADIO_NEGATIVE) {
						return(RADIO_ROGER);
					}
					Transmit_Message(RADIO_RUN_AWAY);
				} else {
					param = (intptr_t)&Map[Get_Coord()];
					Transmit_Message(RADIO_MOVE_HERE, param);
				}
				return(RADIO_ROGER);
			}

			/*
			**	Establish contact with the object if this building isn't already in contact
			**	with another.
			*/
			if (!In_Radio_Contact()) {
				Transmit_Message(RADIO_HELLO, from);
			}

			bool needs_to_move = false;

			if (Contact_With_Whom() != NULL) {
				if (Class->IsAerialRefinery) {
					AbstractClass * navcom = ((FootClass *)Contact_With_Whom())->NavCom;
					if (navcom != this) {
						needs_to_move = true;
					}
				} else if (Class->IsDockUnload || Class->IsWeeder) {
					CellClass * docking_cell = &Map[Docking_Coord()];
					AbstractClass * navcom = ((FootClass *)Contact_With_Whom())->NavCom;
					if (navcom != NULL && docking_cell != navcom) {
						needs_to_move = true;
					}
				}
			}

			if (Contact_With_Whom() != NULL) {
				if (Class->IsCanUnitRepair) {
					if (Distance_To(Contact_With_Whom()) > CELL_LEPTON / 2) {
						needs_to_move = true;
					}
				}
			}

			if (Transmit_Message(RADIO_NEED_TO_MOVE) == RADIO_ROGER || needs_to_move) {
				param = (intptr_t)this;
				if (Class->IsAerialRefinery) {
					param = (intptr_t)this;
					if (Transmit_Message(RADIO_MOVE_HERE, param) == RADIO_YEA_NOW_WHAT) {
						Transmit_Message(RADIO_TETHER);
					}
				} else if (Class->IsDockUnload || Class->IsWeeder) {
					param = (intptr_t)&Map[Get_Cell() + Cell(2, 1)];

					/*
					**	Tell the harvester to move to the docking pad of the building.
					*/
					if (Transmit_Message(RADIO_MOVE_HERE, param) == RADIO_YEA_NOW_WHAT) {

						/*
						**	Since the harvester is already there, tell it to begin the backup
						**	procedure now. If it can't, then tell it to get outta here.
						*/
						Transmit_Message(RADIO_TETHER);
						if (Transmit_Message(RADIO_BACKUP_NOW, from) != RADIO_ROGER) {
							from->Scatter(COORD_NONE, true, true);
						}
					}
				} else if (Class->IsHelipad || Class->IsAirstrip) {
					param = (intptr_t)this;
					if (Transmit_Message(RADIO_MOVE_HERE, param) == RADIO_YEA_NOW_WHAT) {
						Transmit_Message(RADIO_TETHER);
					}
				}
			}
			return(RADIO_ROGER);
		}

		/*
		**	If a transport or harvester is requesting permission to head toward, dock
		**	and load/unload, check to make sure that this is allowed given the current
		**	state of the building.
		*/
		case RADIO_ARE_REFINERY: {
			bool const civ_aerial_ok = (Class->IsAerialRefinery && from != NULL && from->RTTI == RTTI_UNIT
				&& AirHarv::Can_Dock_At_Aerial_Refinery(
					((UnitClass *)from)->Class->IsAerialHarvester,
					((UnitClass *)from)->House != NULL && ((UnitClass *)from)->House->Class != NULL && ((UnitClass *)from)->House->Class->IsMultiplayPassive,
					true,
					((UnitClass *)from)->Class->Dock.Is_In_List(Class),
					((UnitClass *)from)->House->Is_Ally(House)));
			if (Cargo.Is_Something_Attached() || In_Radio_Contact() || IsInLimbo
				|| (!civ_aerial_ok && House != from->Owner_HouseClass())
				|| (!Class->IsRefinery && !Class->IsAerialRefinery && !Class->IsCanUnitRepair && !Class->IsWeeder)) {
				return(RADIO_NEGATIVE);
			}
			return(RADIO_ROGER);
		}

		/*
		**	Someone is telling us that it is starting construction. This should only
		**	occur if this is a construction yard and a building was just placed on
		**	the map.
		*/
		case RADIO_BUILDING:
			Assign_Mission(MISSION_REPAIR);
			BASECLASS::Receive_Message(from, message, param);
			return(RADIO_ROGER);

		/*
		**	Someone is telling us that they have finished construction. This should
		**	only occur if this is a construction yard and the building that was being
		**	constructed has finished. In this case, stop the construction yard
		**	animation.
		*/
		case RADIO_COMPLETE:
			if (Mission != MISSION_DECONSTRUCTION) {
				Assign_Mission(MISSION_GUARD);
				if (Class->IsConstructionYard) {
					End_Anim(BANIM_PRE_PRODUCTION);
					Begin_Anim(BANIM_PRODUCTION, HealthRatio <= Rule->ConditionYellow);
				}
			}
			BASECLASS::Receive_Message(from, message, param);
			return(RADIO_ROGER);

		/*
		**	This message may occur unexpectedly if the unit in contact with this
		**	building is suddenly destroyed. Handle any cleanup necessary. For example,
		**	a construction yard should stop its construction animation in this case.
		*/
		case RADIO_OVER_OUT:
			if (Is_Multi_Dock() && from != NULL && Is_In_Dock_Contact(from)) {
				Release_Dock_Slot(from);
				if (Count_Occupied_Docks() == 0) {
					Begin_Mode(BSTATE_IDLE);
				}
				return(RADIO_ROGER);
			}
			Begin_Mode(BSTATE_IDLE);
			BASECLASS::Receive_Message(from, message, param);
			return(RADIO_ROGER);

		/*
		**	This message is received when an object has completely left
		**	building. Sometimes special cleanup action is required when
		**	this event occurs.
		*/
		case RADIO_UNLOADED:
			if (Class->IsCanUnitRepair) {
				if (Distance_To(from) < 3 * CELL_LEPTON / 2) {
					return(RADIO_ROGER);
				}
			}
			BASECLASS::Receive_Message(from, message, param);
			if (Class->IsWeaponsFactory || Class->IsCanUnitRepair) return(RADIO_RUN_AWAY);
			return(RADIO_ROGER);

		case RADIO_REDRAW:
			if (Class->IsWeaponsFactory) {
				return(RADIO_ROGER);
			}
			break;

		default:
			break;
	}

	/*
	**	Pass along the message to the default message handler in the radio itself.
	*/
	return(BASECLASS::Receive_Message(from, message, param));
}


#ifdef _DEBUG
/***********************************************************************************************
 * BuildingClass::Debug_Dump -- Displays building status to the monochrome screen.             *
 *                                                                                             *
 *    This utility function will output the current status of the building class to the        *
 *    monochrome screen. It is through this data that bugs may be fixed or detected.           *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/31/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void BuildingClass::Debug_Dump(MonoClass * mono) const
{
	mono->Set_Cursor(0, 0);
	mono->Fill_Attrib(66, 13, 12, 1, IsRepairing ? MonoClass::INVERSE : MonoClass::NORMAL);
	mono->Fill_Attrib(66, 14, 12, 1, IsToRebuild ? MonoClass::INVERSE : MonoClass::NORMAL);
	mono->Fill_Attrib(66, 15, 12, 1, IsAllowedToSell ? MonoClass::INVERSE : MonoClass::NORMAL);
	mono->Fill_Attrib(66, 16, 12, 1, IsCharging ? MonoClass::INVERSE : MonoClass::NORMAL);
	mono->Fill_Attrib(66, 17, 12, 1, IsCharged ? MonoClass::INVERSE : MonoClass::NORMAL);

	mono->Set_Cursor(1, 11);
	if (Factory != NULL) {
		mono->Printf("%s %d%%", Factory->Get_Object()->Class_Of()->IniName.c_str(), (100*Factory->Completion())/FactoryClass::STEP_COUNT);
	}

	BASECLASS::Debug_Dump(mono);
}
#endif


/// <summary>
/// Renders the building if it needs to be displayed.
/// This routine will determine whether the building falls inside the region being
/// redrawn and, if so, hand it to the drawing code. It is the entry point the layer
/// render uses; the attached decorations can be requested on their own so that they may
/// be laid down in a later pass than the structure itself.
/// </summary>
/// <param name="rect">The region being redrawn. It is clipped to the tactical view
/// before use and the clipped result is handed back to the caller.</param>
/// <param name="forced">Is this redraw forced by outside circumstances?</param>
/// <param name="extras_only">Should only the attached extras be drawn?</param>
/// <returns>bool; Was anything drawn?</returns>
bool BuildingClass::Render(Rect & rect, bool forced, bool extras_only) const
{
	if (Debug_Map || !MainWindow || ((forced || IsToDisplay) && IsDown && !IsInLimbo)) {
		if (MainWindow && !Debug_Map && Visual_Character() == VISUAL_HIDDEN) {
			return(false);
		}
		IsToDisplay = false;
		rect = Intersect(rect, TacticalRect);

		if (rect.Is_Overlapping(((BuildingClass *)this)->Get_Render_Rect() + TacticalRect.TopLeft)) {
			Point2D point;
			TacticalMap->Coord_To_Pixel(Render_Coord(), point);
			if (rect.X > TacticalRect.X) {
				point.X += TacticalRect.X - rect.X;
			}

			if (rect.Y > TacticalRect.Y) {
				point.Y += TacticalRect.Y - rect.Y;
			}

			// GPU world view: a cloaked or fading building is one stealth silhouette (cloak.h).
			int const cloak_group = StealthEngineClass::Gpu_Building_Group_Begin(this);
			if (extras_only) {
				if (!IsFogged) {
					((BuildingClass *)this)->Draw_Extras(point, rect);
				}
			} else {
				Draw_It(point, rect);
			}
			StealthEngineClass::Gpu_Building_Group_End(cloak_group);
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Draws the building without laying down a depth of its own.
/// This is the low level graphic routine used when the structure must be placed over
/// what has already been rendered. The shape is drawn in two bands -- the upper part
/// standing upright and the remainder lying flat on the ground -- so that it sorts
/// against the terrain the way the normal render does. A building in the middle of
/// opening up will not be drawn at all.
/// </summary>
/// <param name="xdrawpoint">The pixel location to draw the building at.</param>
/// <param name="xcliprect">The clipping rectangle to draw within.</param>
void BuildingClass::Editor_Draw_It(Point2D const & xdrawpoint, Rect const & xcliprect) const
{
	Cell cell = PositionCell;

	/*
	**	The shape file to use for rendering depends on whether the building
	**	is undergoing construction or not.
	*/
	ShapeSet const * shapefile = (ShapeSet const *)Get_Image_Data();
	if (shapefile == NULL) return;

	if (Class->IsInvisibleInGame) return;

	if (IsRubble) {
		int height = xdrawpoint.Y + shapefile->Get_Height() / 2;
		Rect cliprect = xcliprect;
		if (cliprect.Height > height) {
			cliprect.Height = height;
		}
		if (cliprect.Height > 0) {
			int const rubble_frame = LeaveRubble::Rubble_Frame(shapefile->Get_Count());
			Techno_Draw_Object(shapefile, rubble_frame, xdrawpoint, cliprect, DIR_N, 256, -1 - TacticalMap->Z_Lepton_To_Pixel(Height), ZGRAD_GROUND, true, Map[cell].Display_Object_Brightness() + Class->ExtraLight);
		}
		return;
	}

	if (Mission != MISSION_OPEN || Door.Is_Door_Closed()) {

		if (Mission == MISSION_UNLOAD) {
			if (Class->DeployingAnim != NULL) {
				shapefile = Class->DeployingAnim;
			}
		}

		Point2D drawpoint = xdrawpoint;
		int shapeheight = shapefile->Get_Height();
		int height = drawpoint.Y - shapeheight / 2;

		Rect cliprect = xcliprect;
		if (cliprect.Height > height) {
			cliprect.Height = height;
		}

		if (cliprect.Height > 0) {

			/*
			**	Actually draw the building shape.
			*/
			Techno_Draw_Object(shapefile, Shape_Number(), drawpoint, cliprect, DIR_N, 256, -2 - TacticalMap->Z_Lepton_To_Pixel(Height), ZGRAD_90DEG, false, Map[cell].Display_Object_Brightness());
		}

		cliprect = xcliprect;
		cliprect.Y += height;
		cliprect.Height = shapeheight;
		Point2D xy = drawpoint;
		xy.Y -= height;
		if (cliprect.Y + cliprect.Height > xcliprect.Y + xcliprect.Height) {
			cliprect.Height = xcliprect.Y + xcliprect.Height - cliprect.Y;
		}
		if (cliprect.Y < xcliprect.Y) {
			cliprect.Height += cliprect.Y - xcliprect.Y;
			xy.Y += cliprect.Y - xcliprect.Y;
			cliprect.Y = xcliprect.Y;
		}

		if (cliprect.Height > 0) {
			Techno_Draw_Object(shapefile, Shape_Number(), xy, cliprect, DIR_N, 256, -TacticalMap->Z_Lepton_To_Pixel(Height), ZGRAD_GROUND, false, Map[cell].Display_Object_Brightness());
		}

	}
}


/*
 * Ground aprons painted into body art (gpusprite.h GpuSprite_Set_Apron, docs/gpu_lighting.md section 23),
 * measured on the art of both theatres. The apron is canvas rows Row0 .. Row1 left of
 * X0 + Slope * (row - Row0); body frames take it, build-up frames from BuildupFrom on, where the
 * build-up shows the finished apron pixel for pixel.
 */
struct BuildingApronRow
{
	char const * Image;
	int Row0;
	int Row1;
	int X0;
	float Slope;
	int BuildupFrom;
};

static BuildingApronRow const BuildingApronRows[] = {
	{ "GACNST", 99, 136, 44, 0.5f, 20 },
};

static BuildingApronRow const * Building_Apron_Row(BuildingTypeClass const * type, ShapeSet const * shapefile, int frame)
{
	if (type == NULL || shapefile == NULL || frame < 0 || frame >= shapefile->Get_Count() / 2) {
		return NULL;
	}
	bool const body = shapefile == static_cast<ShapeSet const *>(type->Get_Image_Data());
	bool const buildup = !body && shapefile == static_cast<ShapeSet const *>(type->Get_Buildup_Data());
	if (!body && !buildup) {
		return NULL;
	}
	for (BuildingApronRow const & row : BuildingApronRows) {
		if (stricmp(type->Graphic_Name(), row.Image) == 0) {
			return (body || frame >= row.BuildupFrom) ? &row : NULL;
		}
	}
	return NULL;
}

namespace FoundryArt {

static ShapeSet const * Sheet(char const * name, int frames)
{
	ShapeSet const * shape = HdPictures::Kept(name, [frames](ShapeSet const * data, size_t size) {
		return TurretSinkLogic::Shape_File_Fits(data, size, 192, 168, frames * 2);
	});
	if (shape != nullptr) {
		Tc32_On_Shp_Loaded(name, shape);
	}
	return shape;
}


// Either use the whole family or keep the original refinery, including its animations.
static Pictures const & Sheets(void)
{
	static Pictures const art = {
		Sheet("GAREFN.SHP", 3), Sheet("GAREFNBB.SHP", 3), Sheet("GAREFNMK.SHP", 20),
		Sheet("GAREFN_A.SHP", FoundryLogic::PORTAL + 2), Sheet("GAREFN_C.SHP", 8)
	};
	return art;
}


void Preload(void)
{
	Sheets();
}


static Pictures const * Select(BuildingTypeClass const * type, HouseClass const * house, HousesType act_like)
{
	if (type == nullptr || !type->IsRefinery || stricmp(type->IniName, "PROC") != 0 ||
		stricmp(type->Graphic_Name(), "NAREFN") != 0) {
		return nullptr;
	}
	HousesType const origin = act_like != HOUSE_NONE ? act_like : ProductionFaction::House_Origin(house);
	if (!FoundryLogic::Use_Foundry(origin == HOUSE_GOOD, origin == HOUSE_BAD, origin != HOUSE_GOOD && origin != HOUSE_BAD)) {
		return nullptr;
	}

	Pictures const & art = Sheets();
	return art.Body && art.Apron && art.Buildup && art.Loader && art.Fans ? &art : nullptr;
}


Pictures const * Select(BuildingTypeClass const * type, HouseClass const * house)
{
	// Only a local placement preview may consult a live yard. Fog records have just the last seen owner.
	if (type && type->IsRefinery && house && house == PlayerPtr) {
		if (auto const * yard = ProductionFaction::Active(*type, *house)) {
			return Select(type, house, ProductionFaction::Producer_Origin(*yard));
		}
	}
	return Select(type, house, HOUSE_NONE);
}


Pictures const * Select(BuildingClass const & building)
{
	if (building.IsInLimbo && building.House == PlayerPtr && !Debug_Map) return Select(building.Class, building.House);
	return Select(building.Class, building.House, ProductionFaction::Object_Origin(
		building.ActLike, building.IsCaptured, ProductionFaction::House_Origin(building.House)));
}


bool Stock_Animation(char const * name)
{
	return name != nullptr && (stricmp(name, "NAREFN_A") == 0 || stricmp(name, "NAREFN_AR") == 0 ||
		stricmp(name, "NAREFN_B") == 0 || stricmp(name, "NAREFN_C") == 0);
}


bool Replaces(BuildingClass const * building, char const * name)
{
	return building != nullptr && Stock_Animation(name) && Select(*building) != nullptr;
}


static UnitClass const * Docked_Truck(BuildingClass const & building)
{
	TechnoClass const * contact = building.Contact_With_Whom();
	if (contact == nullptr || contact->RTTI != RTTI_UNIT || contact->House != building.House ||
		contact->Contact_With_Whom() != &building || building.IsRubble || building.BState == BSTATE_CONSTRUCTION) {
		return nullptr;
	}
	auto const * truck = static_cast<UnitClass const *>(contact);
	if (!truck->IsDumping || !truck->Is_Actively_Unloading() || !truck->Class->IsToHarvest ||
		truck->Visual_Character() == VISUAL_HIDDEN || building.Visual_Character() == VISUAL_HIDDEN) {
		return nullptr;
	}
	return truck;
}


static int Pose(BuildingClass const & building)
{
	UnitClass const * truck = Docked_Truck(building);
	if (truck == nullptr) {
		return FoundryLogic::PARKED;
	}
	AnimClass const * back = building.Anims[BANIM_PRODUCTION];
	AnimClass const * anim = back != nullptr ? back : building.Anims[BANIM_PRE_PRODUCTION];
	if (anim == nullptr) {
		return truck->Status == 4 ? FoundryLogic::FIRST : FoundryLogic::STORED;
	}
	return FoundryLogic::Loader_Frame(anim->Fetch_Stage(), anim->Fetch_Rate(), anim->Fetch_Timer(), back != nullptr);
}


bool At_Bay(UnitClass const & truck)
{
	if (!truck.Class->IsToHarvest || !truck.In_Radio_Contact()) {
		return false;
	}
	TechnoClass const * contact = truck.Contact_With_Whom();
	if (contact == nullptr || contact->RTTI != RTTI_BUILDING) {
		return false;
	}
	auto const * building = static_cast<BuildingClass const *>(contact);
	return building->House == truck.House && building->Contact_With_Whom() == &truck &&
		Select(*building) != nullptr &&
		(truck.IsDumping || Map[Adjacent_Cell(truck.PositionCell, FACING_W)].Cell_Building() == building);
}


int Truck_Frame(UnitClass const & truck)
{
	if (!truck.IsDumping || !At_Bay(truck)) {
		return FoundryLogic::PARKED;
	}
	TechnoClass const * const contact = truck.Contact_With_Whom();
	if (contact == nullptr || contact->RTTI != RTTI_BUILDING) {
		return FoundryLogic::PARKED;
	}
	BuildingClass const * const refinery = static_cast<BuildingClass const *>(contact);
	int const pose = Pose(*refinery);
	if (Building3D::Stands_In(*refinery)) {
		return std::clamp(pose, FoundryLogic::FIRST, FoundryLogic::TRANSFER - 1);
	}
	return pose;
}

}

static ShapeSet const * Load_Nod_Barracks_Buildup(bool snow, bool white_ink)
{
	static ShapeSet const * _shapes[4] = { NULL, NULL, NULL, NULL };
	static bool _loaded[4] = { false, false, false, false };

	int const slot = (snow ? 2 : 0) + (white_ink ? 1 : 0);
	if (!_loaded[slot]) {
		_loaded[slot] = true;
		char const * const file = BarracksFlagLogic::Nod_Buildup_File(snow, white_ink);
		ShapeSet const * const shape = HdPictures::Kept(file, [](ShapeSet const * read, size_t size) {
			return TurretSinkLogic::Shape_File_Fits(read, size,
				BarracksFlagLogic::FLAG_WIDTH, BarracksFlagLogic::FLAG_HEIGHT, BarracksFlagLogic::BUILDUP_FLAG_TOTAL_FRAMES);
		});
		if (shape != NULL) {
			Tc32_On_Shp_Loaded(file, shape);
		}
		_shapes[slot] = shape;
	}
	return(_shapes[slot]);
}


// Presentation only: swaps GAPILEMK frames 14..19 to Nod buildup flag art when a Nod house builds or sells it.
static void Swap_Nod_Barracks_Buildup(BuildingClass const * building, ShapeSet const * & shapefile, int & body_shapenum)
{
	if (building == NULL || building->Class == NULL || building->BState != BSTATE_CONSTRUCTION) {
		return;
	}
	if (!BarracksFlagLogic::Is_Barracks_Buildup(building->Class->IniName, building->Class->BuildupFilename.c_str())) {
		return;
	}
	int const local_frame = BarracksFlagLogic::Buildup_Flag_Frame(body_shapenum);
	if (local_frame < 0) {
		return;
	}
	HouseClass const * const house = building->House;
	if (house == NULL || house->Class == NULL) {
		return;
	}
	bool const neutral_or_special = Is_Neutral_Or_Special_House(house);
	bool const mutant = house->Class->House == HOUSE_MUTANT || house->Class->Side == SIDE_MUTANT;
	bool const nod = house->ActLike == HOUSE_BAD || house->Class->House == HOUSE_BAD || house->Class->Side == SIDE_NOD;
	if (!BarracksFlagLogic::Use_Nod_Flag(neutral_or_special, mutant, nod)) {
		return;
	}

	bool white_ink = false;
	if (house->Scheme >= 0 && house->Scheme < ColorSchemes.Count() && ColorSchemes[house->Scheme] != NULL) {
		RGBClass const colour = ColorSchemes[house->Scheme]->HSV;
		white_ink = GarrisonLook::Art_White_Ink(colour.Get_Red(), colour.Get_Green(), colour.Get_Blue());
	}
	bool const snow = (Scen != NULL && Scen->Theater == THEATER_SNOW);
	ShapeSet const * shape = Load_Nod_Barracks_Buildup(snow, white_ink);
	if (shape == NULL && white_ink) {
		shape = Load_Nod_Barracks_Buildup(snow, false);
	}
	if (shape == NULL && snow) {
		shape = Load_Nod_Barracks_Buildup(false, white_ink);
		if (shape == NULL && white_ink) {
			shape = Load_Nod_Barracks_Buildup(false, false);
		}
	}
	if (shape != NULL) {
		shapefile = shape;
		body_shapenum = local_frame;
	}
}

static bool _BodyOwed = false;			// Draw_Extras draws the body itself, in place of a 3D model (vehicle3d.h) that could not be added.
static int const MODEL_REACH = 96;		// Pixels a deployed machine's 3D model reaches from its middle at the most (ICBM reaches 83 up).

/***********************************************************************************************
 * BuildingClass::Draw_It -- Displays the building at the location specified.                  *
 *                                                                                             *
 *    This is the low level graphic routine that displays the building at the location         *
 *    specified.                                                                               *
 *                                                                                             *
 * INPUT:   x,y   -- The coordinate to draw the building at.                                   *
 *                                                                                             *
 *          window   -- The clipping window to use.                                            *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/20/1994 JLB : Created.                                                                 *
 *   06/27/1994 JLB : Takes a clipping window parameter.                                       *
 *   07/06/1995 JLB : Handles damaged silos correctly.                                         *
 *=============================================================================================*/
void BuildingClass::Draw_It(Point2D const & xdrawpoint, Rect const & xcliprect) const
{
	Cell cell = PositionCell;

	/*
	**	The shape file to use for rendering depends on whether the building
	**	is undergoing construction or not.
	*/
	ShapeSet const * shapefile = (ShapeSet const *)Get_Image_Data();

	if (Class->IsInvisibleInGame) return;

	// A deployed machine with a 3D model is that model, which Draw_Extras adds in every picture.
	if (!_BodyOwed && Vehicle3D::Takes_Over(*this)) return;

	if (Building3D::Draw(*this, xdrawpoint, xcliprect)) {
		if (!IsRubble && BState != BSTATE_CONSTRUCTION) {
			if (Class->BibShape && !Building3D::Hides_Bib(*this)) {
				Techno_Draw_Object(Class->BibShape, Shape_Number(), xdrawpoint, xcliprect, DIR_N, 256, -1 - TacticalMap->Z_Lepton_To_Pixel(Height), ZGRAD_GROUND, true, Map[cell].Display_Object_Brightness() + Class->ExtraLight);
			}
		}
		return;
	}

	if (shapefile == NULL) return;

	if (IsRubble) {
		int height = xdrawpoint.Y + shapefile->Get_Height() / 2;
		Rect cliprect = xcliprect;
		if (cliprect.Height > height) {
			cliprect.Height = height;
		}
		if (cliprect.Height > 0) {
			int const rubble_frame = LeaveRubble::Rubble_Frame(shapefile->Get_Count());
			Techno_Draw_Object(shapefile, rubble_frame, xdrawpoint, cliprect, DIR_N, 256, -1 - TacticalMap->Z_Lepton_To_Pixel(Height), ZGRAD_GROUND, true, Map[cell].Display_Object_Brightness() + Class->ExtraLight);
		}
		return;
	}

	// A lowered laser turret is drawn with its own build-up frame (turretsink.h, render only).
	int body_shapenum = Shape_Number();
	TurretSink::Body(this, shapefile, body_shapenum);
	Swap_Nod_Barracks_Buildup(this, shapefile, body_shapenum);

	Point2D zdrawpoint(144, 172);
	int zadjust = HdPictures::Body_ZAdjust(*Class, shapefile);
	if (Class->IsBridgeRepairHut && Building3D::Enabled()) zadjust += Building3D::HUT_PICTURE_ZADJUST;

	if (Mission == MISSION_OPEN && !Door.Is_Ready_To_Open()) {

		int shapenum = int(Door.Percent_Complete() * Class->GateStages);
		if (Door.Is_Door_Closing()) {
			shapenum = Class->GateStages - shapenum;
		}
		if (Door.Is_Door_Closed()) {
			shapenum = 0;
		}
		if (Door.Is_Door_Open()) {
			shapenum = Class->GateStages - 1;
		}
		if (shapenum >= Class->GateStages) {
			shapenum = Class->GateStages - 1;
		}
		if (shapenum < 0) {
			shapenum = 0;
		}

		ShapeSet const * shapefile = (ShapeSet const *)Get_Image_Data();

		/// The z-shape offset built here is not used by the draw call below.
		zdrawpoint += Class->ZShapePointMove;
		Point2D zsizeoffset((Class->Width() * CELL_LEPTON) - CELL_LEPTON, (Class->Height() * CELL_LEPTON) - CELL_LEPTON);
		zdrawpoint -= TacticalMap->Coord_To_Pixel_Absolute(zsizeoffset);

		ZGradientType zgrad = ZGRAD_GROUND;
		if (FactoryDoor::Gate_Is_Upright(Class->IsBarGate, shapenum, Class->GateStages)) {
			zgrad = ZGRAD_90DEG;
		}

		shapenum += (HealthRatio <= Rule->ConditionYellow ? (Class->GateStages + 1) : 0);
		Techno_Draw_Object(shapefile, shapenum, xdrawpoint, xcliprect, DIR_N, 256, zadjust - TacticalMap->Z_Lepton_To_Pixel(Height), zgrad, true, Map[cell].Display_Object_Brightness());

		return;
	}

	bool exiting_jumpjet = false;
	if (Mission == MISSION_UNLOAD) {
		TechnoClass const * const radio = Contact_With_Whom();
		if (radio != NULL && radio->TClass != NULL && radio->TClass->Locomotor == CLSID_JumpjetLocomotion) {
			exiting_jumpjet = true;
		}
	}
	auto const unload_art = FactoryDoor::Select_Unload_Art(
		Mission == MISSION_UNLOAD,
		exiting_jumpjet,
		Class->DeployingAnim,
		Class->UnderDoorAnim,
		Class->RoofDeployingAnim,
		Class->UnderRoofDoorAnim);

	if (unload_art.BodyOverride != NULL) {
		shapefile = unload_art.BodyOverride;
	}
	if (unload_art.ResetZAdjust) {
		zadjust = 0;
	}

	/*
	**	Garrison sandbag ring, back half: the segments that lie behind the structure in the
	**	isometric view are laid down before the body so the body paints over them.
	*/
	GarrisonArtStruct const * garrison_art = Class->CanBeOccupied ? Garrison_Art(this) : NULL;
	if ((garrison_art == NULL || !garrison_art->Fortified) && Garrison_Sandbags_Shown(this)) {
		Draw_Garrison_Sandbags(this, xdrawpoint, xcliprect, true);
	}

	Point2D drawpoint = xdrawpoint;
	int height = drawpoint.Y + shapefile->Get_Height() / 2;

	Rect cliprect = xcliprect;
	if (cliprect.Height > height) {
		cliprect.Height = height;
	}

	zdrawpoint += Class->ZShapePointMove;
	Point2D zsizeoffset((Class->Width() * CELL_LEPTON) - CELL_LEPTON, (Class->Height() * CELL_LEPTON) - CELL_LEPTON);
	zdrawpoint -= TacticalMap->Coord_To_Pixel_Absolute(zsizeoffset);

	ShapeSet const * zshapefile = (ShapeSet const *)BuildingTypeClass::BuildingZShape;
	if (Class->Width() >= 6) {
		zshapefile = NULL;
	}
	bool body_keyed = false;

	if (garrison_art != NULL) {
		Draw_Garrison_Art(this, *garrison_art, shapefile, body_shapenum, drawpoint, xcliprect);
	} else if (cliprect.Height > 0) {

		/*
		**	Actually draw the building shape.
		*/
		if ((Class->IsLaserFence && (LaserFenceFrame == 12 || LaserFenceFrame == 8)) || Class->IsFirestormWall) {
			if (!Laser_Fence_Rise_Draw(shapefile, drawpoint, cliprect, Map[cell].Display_Object_Brightness() + Class->ExtraLight)) {
				Techno_Draw_Object(shapefile, Shape_Number(), drawpoint, cliprect, DIR_N, 256, -1 - TacticalMap->Z_Lepton_To_Pixel(Height), ZGRAD_GROUND, true, Map[cell].Display_Object_Brightness() + Class->ExtraLight);
			}
		} else {
			int const body_frame = body_shapenum < shapefile->Get_Count() / 2 ? body_shapenum : shapefile->Get_Count() / 2;
			bool const dome_fx = SpriteFx_Tag_Dome(*this, shapefile, body_frame);
			BuildingApronRow const * apron = (TranslucencyLevel == 0) ? Building_Apron_Row(Class, shapefile, body_frame) : NULL;
			if (apron != NULL) {
				// The bib's z adjust (-1 less the height) less the body's (zadjust less the height).
				GpuSprite_Set_Apron(true, apron->Row0, apron->Row1, apron->X0, apron->Slope, -1 - zadjust);
			}
			GpuSprite_Begin_Body_Key();
			ShapeSet const * const drawn_shape = Vehicle3D::Buildup_Shape(*this, shapefile);
			Techno_Draw_Object(drawn_shape, body_frame, drawpoint, cliprect, DIR_N, 256, zadjust - TacticalMap->Z_Lepton_To_Pixel(Height), ZGRAD_90DEG, true, Map[cell].Display_Object_Brightness() + Class->ExtraLight, zshapefile, 0, zdrawpoint);
			int body_key = 0;
			int body_zox = 0;
			int body_zoy = 0;
			if (GpuSprite_End_Body_Key(body_key, body_zox, body_zoy) && zshapefile != NULL) {
				body_keyed = true;
				Rect const zrect = zshapefile->Get_Rect(0);
				GpuLight_Set_Building_Body(this, body_key, body_zox, body_zoy, static_cast<unsigned char const *>(zshapefile->Get_Data(0)), zrect.Width, zrect.Height);
				if (!Class->IsWall && !Class->IsLaserFence && !Class->IsFirestormWall && !Class->IsGate && drawn_shape != NULL) {
					Building3D::Note_2D_Cover(*this, body_key, body_zox, body_zoy, drawn_shape->Get_Rect(body_frame), drawpoint, drawn_shape->Get_Width(), drawn_shape->Get_Height(), zshapefile);
				}
			} else if (GpuSprite_Skip_Cpu && !Class->IsWall && !Class->IsLaserFence && !Class->IsFirestormWall && !Class->IsGate && drawn_shape != NULL) {
				Rect const frect = drawn_shape->Get_Rect(body_frame);
				int const bottom_y = drawpoint.Y - drawn_shape->Get_Height() / 2 + frect.Y + frect.Height - 1;
				float const z0 = float(0x8000 - bottom_y + zadjust - TacticalMap->Z_Lepton_To_Pixel(Height));
				Building3D::Note_2D_Box_Cover(*this, z0 - float(std::max(0, frect.Height - 1)) / 3.0f);
			}
			if (apron != NULL) {
				GpuSprite_Set_Apron(false, 0, 0, 0, 0.0f, 0);
			}
			SpriteFx_Clear(dome_fx);
			Draw_Garrison_Accent(this, shapefile, body_frame, drawpoint, cliprect);
		}
	}

	/*
	**	Draw the weapon factory custom overlay graphic.
	*/
	auto const * foundry = FoundryArt::Select(*this);
	ShapeSet const * bib = foundry != nullptr ? foundry->Apron : Class->BibShape;
	if (bib != nullptr && BState != BSTATE_CONSTRUCTION && (foundry == nullptr || shapefile == foundry->Body)) {
		WeatheringState const outer_wx = GpuSprite_Get_Weathering();
		WeatheringState bib_wx = outer_wx;
		if (bib_wx.active) {
			bib_wx.flat_pad = true;
			bib_wx.heat = (outer_wx.heat >= 0.65f) ? outer_wx.heat : 0.0f;
		}
		WeatheringScope const bib_weather(bib_wx, outer_wx.active);
		Techno_Draw_Object(bib, Shape_Number(), xdrawpoint, xcliprect, DIR_N, 256, -1 - TacticalMap->Z_Lepton_To_Pixel(Height), ZGRAD_GROUND, true, Map[cell].Display_Object_Brightness() + Class->ExtraLight);
	}

	if (foundry != nullptr && shapefile == foundry->Body) {
		int const light = Map[cell].Display_Object_Brightness() + Class->ExtraLight;
		int const z = TacticalMap->Z_Lepton_To_Pixel(Height);
		int const fan = Lights_Dark() || StunDuration > 0 ? 0 : (static_cast<int>(Frame) & 7);
		Techno_Draw_Object(foundry->Fans, fan, xdrawpoint, xcliprect, DIR_N, 256, -120 - z, ZGRAD_90DEG, true, light);
		int const grip = FoundryArt::Pose(*this);
		Techno_Draw_Object(foundry->Loader, grip + FoundryLogic::POSES, xdrawpoint, xcliprect, DIR_N, 256, -1 - z, ZGRAD_90DEG, true, light);
		Techno_Draw_Object(foundry->Loader, grip, xdrawpoint, xcliprect, DIR_N, 256, -110 - z, ZGRAD_90DEG, true, light);
		if (In_Radio_Contact()) {
			int const portal = FoundryLogic::PORTAL + (Shape_Number() == 1 ? 1 : 0);
			Techno_Draw_Object(foundry->Loader, portal, xdrawpoint, xcliprect, DIR_N, 256, -96 - z, ZGRAD_90DEG, true, light);
		}
	}

	if (unload_art.UnderDoor != NULL) {
		WeatheringState indoor_wx;
		indoor_wx.active = false;
		WeatheringScope const indoor_no_weather(indoor_wx);
		Techno_Draw_Object(unload_art.UnderDoor, HealthRatio <= Rule->ConditionYellow ? 1 : 0, xdrawpoint, xcliprect, DIR_N, 256, -TacticalMap->Z_Lepton_To_Pixel(Height), ZGRAD_GROUND, true, Map[cell].Display_Object_Brightness() + Class->ExtraLight);
	}

	/*
	**	Garrisoned look: window barricades and the front half of the sandbag ring
	**	around its footprint.
	*/
	if ((garrison_art == NULL || !garrison_art->Fortified) && Class->CanBeOccupied && Garrison_Held(this)) {
		if (!Map.Is_Shrouded_Apparent(Center_Coord()) && (!Scen->Special.IsFogOfWar || !IsFogged)) {
			// GPU world view: the body's own depth never hides the front sandbags where they overlap it.
			GpuSprite_Set_Body_Front(body_keyed);
			Draw_Garrison_Look(xdrawpoint, xcliprect);
			GpuSprite_Set_Body_Front(false);
		}
	}
}


/// <summary>
/// Draws the extra imagery that belongs on top of this building.
/// This is the second pass of the render, used for everything that must appear over the
/// structure itself -- the vehicle passing out through the factory door, the door
/// animation, and the voxel turret and barrel. It is skipped for a fogged building.
/// </summary>
/// <param name="xy">Pixel position to draw the building at.</param>
/// <param name="rect">Clipping rectangle to draw within.</param>
void BuildingClass::Draw_Extras(Point2D & xy, Rect & rect)
{
	if (IsRubble) return;

	Cell cell = PositionCell;

	/*
	 * If a vehicle is currently exiting through the factory door, draw it through
	 * the door opening.
	 */
	if (Mission == MISSION_UNLOAD
		&& (Door.Is_Door_Opening() || Door.Is_Door_Open() || Door.Is_Door_Closed() || Door.Is_Door_Closing())
		&& IsTethered) {

		if (In_Radio_Contact() && !Contact_With_Whom()->IsInLimbo && Contact_With_Whom()->RTTI != RTTI_BUILDING) {
			TechnoClass * techno = Contact_With_Whom();

			Coord coord = techno->Destination_Coord();
			coord.Z = techno->PositionCoord.Z;

			if (!MainWindow || Debug_Map || !Scen->Special.IsFogOfWar || (!Map.Is_Fogged_Apparent(techno->PositionCoord) && !Map.Is_Fogged_Apparent(coord))) {

				/*
				 * The leaving vehicle is drawn here rather than by the layer pass, which
				 * smooths every other vehicle between logic ticks and draws this one's
				 * shadow and selection box at the smoothed spot. Apply the same shift so
				 * the body stays with them instead of stepping once per tick.
				 */
				Coord drawcoord;
				if (RenderInterp::Lerp(techno, drawcoord)) {
					Coord const simcoord = techno->Center_Coord();
					RenderInterp::DrawOffset = TacticalMap->Coord_To_Pixel_Absolute(drawcoord) - TacticalMap->Coord_To_Pixel_Absolute(simcoord);
					RenderInterp::DrawZAdjust = -(TacticalMap->Z_Lepton_To_Pixel(drawcoord.Z) - TacticalMap->Z_Lepton_To_Pixel(simcoord.Z));
					RenderInterp::Set_Draw_Rest(&drawcoord);
				}
				Point2D point;
				TacticalMap->Coord_To_Pixel(techno->Render_Coord(), point);
				int const cloak_group = GpuSprite_Suspend_Cloak_Group();	// The vehicle is not part of the building's silhouette.
				techno->Draw_It(point, rect);
				GpuSprite_End_Cloak_Group(cloak_group);
				RenderInterp::DrawOffset = Point2D(0, 0);
				RenderInterp::DrawZAdjust = 0;
				RenderInterp::Set_Draw_Rest(nullptr);
			}
		}
	}

	/*
	 * Draw the factory door animation.
	 */
	if ((Mission == MISSION_UNLOAD || (!Class->IsWeaponsFactory && !Door.Is_Door_Closed())) && Class->DoorAnim != NULL && !Building3D::Hides_Door(*this)) {

		if (Door.Is_Door_Closed() || Door.Is_Door_Opening() || Door.Is_Door_Closing() || Door.Is_Door_Open()) {

			int shapenum = (int)(Door.Percent_Complete() * Class->DoorStages);
			if (Door.Is_Door_Closing()) {
				shapenum = Class->DoorStages - shapenum;
			}
			if (Door.Is_Door_Closed()) {
				shapenum = 0;
			}
			if (shapenum >= Class->DoorStages) {
				shapenum = Class->DoorStages - 1;
			}
			if (shapenum < 0) {
				shapenum = 0;
			}

			if (HealthRatio <= Rule->ConditionYellow && Class->IsDamagedDoor) {
				shapenum += Class->DoorStages;
			}

			if (!Class->IsWeaponsFactory) {
				Point2D zdrawpoint(144, 172);
				zdrawpoint += Class->ZShapePointMove;
				Point2D zsizeoffset((Class->Width() * CELL_LEPTON) - CELL_LEPTON, (Class->Height() * CELL_LEPTON) - CELL_LEPTON);
				zdrawpoint -= TacticalMap->Coord_To_Pixel_Absolute(zsizeoffset);
				ShapeSet const * zshapefile = (Class->Width() >= 6) ? NULL : (ShapeSet const *)BuildingTypeClass::BuildingZShape;
				ShapeSet const * body_shape = (ShapeSet const *)Get_Image_Data();
				int bottom_delta = 0;
				if (body_shape != NULL) {
					int const body_frame = Shape_Number();
					int const bf = body_frame < body_shape->Get_Count() / 2 ? body_frame : body_shape->Get_Count() / 2;
					Rect const brect = body_shape->Get_Rect(bf);
					Rect const drect = Class->DoorAnim->Get_Rect(shapenum);
					int const body_bottom = brect.Y + brect.Height - body_shape->Get_Height() / 2;
					int const door_bottom = drect.Y + drect.Height - Class->DoorAnim->Get_Height() / 2;
					bottom_delta = body_bottom - door_bottom;
				}
				int const door_zadjust = HdPictures::Body_ZAdjust(*Class, body_shape) - bottom_delta - 2 - Tactical::Z_Lepton_To_Pixel(Height);
				Techno_Draw_Object(Class->DoorAnim, shapenum, xy, rect, DIR_N, 256, door_zadjust, ZGRAD_90DEG, false, Map[cell].Display_Object_Brightness() + Class->ExtraLight, zshapefile, 0, zdrawpoint);
			} else {
				int zadjust = -5 - Tactical::Z_Lepton_To_Pixel(Height);
				Techno_Draw_Object(Class->DoorAnim, shapenum, xy, rect, DIR_N, 256, zadjust, ZGRAD_GROUND, false, Map[cell].Display_Object_Brightness());
			}

			if (Door.Is_Door_Closing() && shapenum == 0) {
				IsToDisplay = true;
			}
		}
	}

	// A laser turret with pictures of its own for the gun (turretsink.h, render only); its pose then hides the voxel turret.
	if (!Building3D::Hides_Voxel_Turret(*this)) TurretSink::Draw_Gun(this, xy, rect);

	// A deployed machine as its 3D model. One the picture has no room for has its body drawn now, which Draw_It left out.
	bool as_model = false;
	if (Vehicle3D::Takes_Over(*this)) {
		as_model = Vehicle3D::Draw(*this, xy, rect);
		if (!as_model) {
			_BodyOwed = true;
			Draw_It(xy, rect);
			_BodyOwed = false;
		}
	}

	if (as_model || Building3D::Hides_Voxel_Turret(*this)) {
		// Its gun is part of it.
	} else if (Class->IsTurretAnimAVoxel) {

		bool construction = false;
		if ((CurrentMission == MISSION_CONSTRUCTION || MissionQueue == MISSION_CONSTRUCTION) && Fetch_Stage() < Class->Anims[BSTATE_CONSTRUCTION].Count + Class->Anims[BSTATE_CONSTRUCTION].Start - 1) {
			construction = true;
		}

		/*
		 * A lowering laser turret retracts into its pylon: drawn lower and clipped at its foot, and not at all
		 * once inside (turretsink.h, render only).
		 */
		TurretSinkLogic::Pose const sink = TurretSink::Pose(this);
		Rect turret_rect = rect;
		Point2D turret_xy = xy;
		if (sink.TurretDrop > 0) {
			turret_rect.Height = std::clamp(xy.Y + TurretSink::Turret_Foot(this), 0, rect.Height);
			turret_xy.Y += sink.TurretDrop;
		}

		if (!sink.TurretHidden && ((CurrentMission != MISSION_DECONSTRUCTION || Fetch_Stage() <= 0) && !construction || Class->IsArtillary)) {

			int key = UseVoxelCache ? 0 : -1;

			Matrix3D matrix;
			matrix.Make_Identity();

			if (key != 0 && key != -1) {
				PrimaryFacing.Current();
			}

			if (Class->AuxVoxel.VoxLib != NULL) {

				/// Turrets are drawn uncached, so draw them at the exact facing (render-only, voxel.h).
				matrix.Rotate_Z(VoxelFacing::Exact_Radian(PrimaryFacing.Current()));
				matrix.Translate_X(Class->TurretOffset / 8);

				/*
				**	A recoiling turret moves "backward" one pixel.
				*/
				if (IsInRecoilState) {
					matrix.Translate_X(-2);
				}

				Matrix3D barrel_matrix = matrix;
				Vector3 vec2 = Vector3(matrix.Get_X_Translation(), matrix.Get_Y_Translation(), matrix.Get_Z_Translation());
				barrel_matrix.Translate(-vec2);

				Vector3 flh;
				if (Class->TurretNotExportedOnGround) {
					flh = Vector3(Get_Class_Weapon_Data(0)->FireFLH.X / -8, 0, Get_Class_Weapon_Data(0)->FireFLH.Z / -8);
					barrel_matrix.Translate(-flh);
				} else {
					flh = Vector3(Get_Class_Weapon_Data(0)->FireFLH.X / 8, 0, Get_Class_Weapon_Data(0)->FireFLH.Z / 8);
				}

				barrel_matrix.Rotate_Y(-(BarrelPitch.Current().As_Radian32()));
				barrel_matrix.Translate(flh);
				barrel_matrix.Translate(vec2);

				Point2D drawpoint = turret_xy + Class->AnimData[BANIM_TURRET].Location;

				VoxelDataStruct * voxl;
				bool draw_barrel;
				if (PrimaryFacing.Current().As_Dir4() <= 0 || PrimaryFacing.Current().As_Dir4() >= 3) {
					draw_barrel = false;
					voxl = &Class->AuxVoxel2;
					if (voxl->VoxLib != NULL && voxl->MotLib != NULL) {
						Draw_Voxel(Class->AuxVoxel2, 0, -1, &Class->VoxelIndex, turret_rect, drawpoint, Get_Isometric_View_Matrix() * barrel_matrix, Map[cell].Display_Object_Brightness(), SHAPE_NORMAL);
					}
				} else {
					draw_barrel = true;
				}

				Draw_Voxel(Class->AuxVoxel, 0, -1, &Class->AuxVoxelIndex, turret_rect, drawpoint, Get_Isometric_View_Matrix() * matrix, Map[cell].Display_Object_Brightness(), SHAPE_NORMAL);

				if (draw_barrel) {
					voxl = &Class->AuxVoxel2;
					if (voxl->VoxLib != NULL && voxl->MotLib != NULL) {
						Draw_Voxel(Class->AuxVoxel2, 0, -1, &Class->VoxelIndex, turret_rect, drawpoint, Get_Isometric_View_Matrix() * barrel_matrix, Map[cell].Display_Object_Brightness(), SHAPE_NORMAL);
					}
				}

			} else if (Class->AuxVoxel2.VoxLib != NULL && Class->AuxVoxel2.MotLib != NULL) {

				Vector3 vec2 = Vector3(matrix.Get_X_Translation(), matrix.Get_Y_Translation(), matrix.Get_Z_Translation());
				matrix.Translate(-vec2);

				matrix.Rotate_Z(VoxelFacing::Exact_Radian(PrimaryFacing.Current()));

				Vector3 flh;
				if (Class->TurretNotExportedOnGround) {
					flh = Vector3(Get_Class_Weapon_Data(0)->FireFLH.X / -8, 0, Get_Class_Weapon_Data(0)->FireFLH.Z / -8);
					matrix.Translate(-flh);
				} else {
					flh = Vector3(Get_Class_Weapon_Data(0)->FireFLH.X / 8, 0, Get_Class_Weapon_Data(0)->FireFLH.Z / 8);
				}

				matrix.Rotate_Y(-(BarrelPitch.Current().As_Radian32()));
				matrix.Translate(flh);
				matrix.Translate(vec2);

				Draw_Voxel(Class->AuxVoxel2, 0, -1, &Class->VoxelIndex, turret_rect, turret_xy + Class->AnimData[BANIM_TURRET].Location, Get_Isometric_View_Matrix() * matrix, Map[cell].Display_Object_Brightness(), SHAPE_NORMAL);
			}
		}

	} else if (Class->IsBarrelAnimAVoxel) {

		bool construction = false;
		if ((CurrentMission == MISSION_CONSTRUCTION || MissionQueue == MISSION_CONSTRUCTION) && Fetch_Stage() < Class->Anims[BSTATE_CONSTRUCTION].Count + Class->Anims[BSTATE_CONSTRUCTION].Start - 1) {
			construction = true;
		}

		if ((CurrentMission != MISSION_DECONSTRUCTION || Fetch_Stage() <= 0) && !construction) {

			static int _dir_adjust = 28;
			static bool _make_visible = true;

			Matrix3D matrix = Get_Barrel_Matrix();

			int dir = (_dir_adjust + PrimaryFacing.Current().As_Dir32()) % (FACING_COUNT * 4);
			bool in_front = (dir <= 16);
			AnimClass * anim = Anims[BANIM_TURRET];

			if (in_front) {
				if (anim != NULL) {
					if (_make_visible) {
						anim->Make_Visible();
					}
					anim->Render(TacticalRect, true, false);
					anim->Make_Invisible();
				}
			}

			Draw_Voxel(Class->AuxVoxel2, 0, -1, &Class->VoxelIndex, rect, xy + Class->AnimData[BANIM_TURRET].Location, Get_Isometric_View_Matrix() * matrix, Map[cell].Display_Object_Brightness(), SHAPE_NORMAL);

			if (!in_front) {
				if (anim != NULL) {
					if (_make_visible) {
						anim->Make_Visible();
					}
					anim->Render(TacticalRect, true, false);
					anim->Make_Invisible();
				}
			}
		}
	}

	// The flag animates, so it is drawn here every frame rather than into the cached background.
	Draw_Garrison_Flag(this, xy, rect);
	Draw_Garrison_Effects(this, xy, rect);
}


static void Spy_Intel_Line(char const * text, Point2D const & point, int & row, Rect const & cliprect)
{
	Plain_Text_Print(text, *LogicalSurface, cliprect, point + Point2D(0, 28 + row * 12), WHITE, TBLACK, TextPrintType(TPF_CENTER|TPF_FULLSHADOW|TPF_EFNT), 0, 1);
	row++;
}


static void Spy_Intel_Clock(char * buffer, size_t size, char const * label, int frames)
{
	int const seconds = (std::max(frames, 0) + TICKS_PER_SECOND - 1) / TICKS_PER_SECOND;
	snprintf(buffer, size, "%s %d:%02d", label, seconds / 60, seconds % 60);
}


/// <summary>
/// Draws the intelligence an infiltrated enemy building gives away under its selection: what
/// its factory is building and how far along, the owner's money at a refinery or silo, its
/// super weapon's charge, and any spy blackout the owner is under. Presentation only.
/// </summary>
static void Draw_Spy_Intel(BuildingClass const * building, FactoryClass * factory, Point2D const & point, Rect const & cliprect)
{
	HouseClass * owner = building->House;
	BuildingTypeClass const * type = building->Class;
	char buffer[128];
	int row = 0;

	if (factory != NULL && type->ToBuild != RTTI_NONE) {
		TechnoClass const * obj = factory->Get_Object();
		if (obj != NULL) {
			int const percent = std::clamp(factory->Completion() * 100 / FactoryClass::STEP_COUNT, 0, 100);
			snprintf(buffer, sizeof(buffer), "%s %d%%", obj->TClass->Full_Name(), percent);
			Spy_Intel_Line(buffer, point, row, cliprect);
		}
	}

	if (type->IsRefinery || type->Capacity > 0) {
		snprintf(buffer, sizeof(buffer), "Credits: %d", owner->Available_Money());
		Spy_Intel_Line(buffer, point, row, cliprect);
	}

	SuperWeaponType const supers[3] = {type->SuperWeapon, type->SuperWeapon2, type->SuperWeapon3};
	for (SuperWeaponType special : supers) {
		if (special < 0 || special >= owner->SuperWeapon.Count()) continue;
		SuperClass const * super = owner->SuperWeapon[special];
		if (super == NULL || !super->Is_Present()) continue;
		if (super->Is_Ready()) {
			snprintf(buffer, sizeof(buffer), "%s: Ready", super->Class->Full_Name());
		} else {
			char label[96];
			snprintf(label, sizeof(label), "%s:", super->Class->Full_Name());
			Spy_Intel_Clock(buffer, sizeof(buffer), label, (int)super->Control);
		}
		Spy_Intel_Line(buffer, point, row, cliprect);
	}

	if (type->Power > 0 && owner->Is_Power_Blacked_Out()) {
		Spy_Intel_Clock(buffer, sizeof(buffer), "Power blackout", owner->SpyPowerBlackoutEnd - Frame);
		Spy_Intel_Line(buffer, point, row, cliprect);
	}
	if (type->IsRadar && owner->Is_Radar_Blacked_Out()) {
		Spy_Intel_Clock(buffer, sizeof(buffer), "Radar offline", owner->SpyRadarBlackoutEnd - Frame);
		Spy_Intel_Line(buffer, point, row, cliprect);
	}
}


/// <summary>
/// Where a readout under the building is centred (the power figures of a power plant, the queue number of a factory):
/// under the near corner of its foundation, clear of the body and the selection brackets, by the interface scale only.
/// </summary>
/// <param name="point">The pixel location the overlays are centred about.</param>
Point2D BuildingClass::Readout_Point(Point2D const & point) const
{
	Point2D const near_corner = TacticalMap->Coord_To_Pixel_Absolute(Coord(Class->Width() * CELL_LEPTON, Class->Height(false) * CELL_LEPTON, 0));
	return(point + near_corner + Point2D(0, (int)(9.0f + 5.5f * UnitInd_Scale())));
}


/// <summary>
/// Draws the informational overlays that sit on top of the building.
/// This routine handles the repair wrench, the power-off warning, the selection text
/// and, for a factory the player has managed to infiltrate, the cameo of whatever is
/// currently being produced there. Nothing is shown through shroud or fog.
/// </summary>
/// <param name="point">The pixel location to center the overlays about.</param>
/// <param name="cliprect">The clipping rectangle to draw within.</param>
void BuildingClass::Draw_Overlays(Point2D const & point, Rect const & cliprect) const
{
	if (IsRubble) return;

	Cell cell = PositionCell;

	/*
	**	Garrison sandbags live in the cached background; dirty them once when the garrison
	**	state (occupied / owner) flips, never per frame. When the GPU world view draws every
	**	frame in full, CPU tile dirty-rect registration is unused.
	*/
	if (!GpuSprite_Skip_Cpu && (Class->CanBeOccupied || Tech_Flag_Type(Class))) {
		Garrison_Sandbag_Change_Check(this);
	}

	// HUD/UI overlays (spied factory cameo, occupant pips, status icons) must never take surface weather.
	WeatheringState ui_wx;
	ui_wx.active = false;
	WeatheringScope const ui_no_weather(ui_wx);

	/*
	**	Patch for adding overlay onto weapon factory.  Only add the overlay if
	**	the building has more than 1 hp.  Also, if the building's in radio
	**	contact, he must be unloading a constructed vehicle, so draw that
	**	vehicle before drawing the overlay.
	*/
	if (IsSelected && (House->Shares_View_With(PlayerPtr) || Is_Spied_By_Player())) {
		Draw_Text_Overlay(point + Point2D(-10, 10), point, cliprect);
	}

	/*
	**	The queue number of a vehicle or infantry factory building, the number its sidebar tab shows,
	**	while the building is selected. Only its owner,
	**	the owner's allies and an observer see it.
	*/
	if (UnitIndLogic::Queue_Number_Shows(IsSelected, Class->ToBuild == RTTI_BUILDINGTYPE || Class->ToBuild == RTTI_AIRCRAFTTYPE, QueueNumber) && BState != BSTATE_CONSTRUCTION && (House->Shares_View_With(PlayerPtr) || Session.ObiWan) && House->Has_Build_Queues()
		&& !Map.Is_Shrouded_Apparent(Center_Coord()) && (!Scen->Special.IsFogOfWar || !IsFogged) && Visual_Character() != VISUAL_HIDDEN) {
		char number[8];
		sprintf(number, "%d", QueueNumber);
		// The same size and place as the power readout of a power plant (TechnoClass::Draw_Text_Overlay): the interface scale only, never the camera zoom, under the footprint's near corner.
		if (!(UnitInd_Active() && UnitInd_Text(Readout_Point(point), number, 0xF4F8FC, READOUT_TEXT_SIZE, 1))) {
			Plain_Text_Print(number, *LogicalSurface, cliprect, point + Point2D(IsOn ? 0 : -14, 8), WHITE, TBLACK, TextPrintType(TPF_CENTER|TPF_FULLSHADOW|TPF_EFNT), 0, 1);
		}
	}

	/*
	**	If this is a factory that we're spying on, or the player has the whole map, show what
	**	it's producing
	*/
	if ((Is_Spied_By_Player() || Session.ObiWan) && IsSelected) {

		/*
		**	Fetch the factory that is associate with this building. For computer controlled buildings, the
		**	factory pointer is integral to the building itself. For human controlled buildings, the factory
		**	pointer is part of the house structure and must be retrieved from there.
		*/
		FactoryClass * factory = NULL;
		if (House->Is_Human_Player()) {
			if (ProductionFaction::Uses_Per_Factory_Queue(House->Has_Build_Queues(), Class->ToBuild)) {
				int const slot = Class->ToBuild == RTTI_INFANTRYTYPE ? BuildQueue::SLOT_INFANTRY : BuildQueue::SLOT_UNIT;
				factory = QueueNumber >= 1 ? House->Build_Queue_Factory(slot, QueueNumber - 1) : NULL;
			} else {
				factory = House->Fetch_Factory(Class->ToBuild);
			}
		} else {
			factory = Factory;
		}

		/*
		**	If there is a factory associated with this building, then fetch any attached
		**	object under production and display its cameo image over the top of this building.
		*/
		if (factory != NULL) {
			TechnoClass * obj = factory->Get_Object();
			if (obj != NULL) {
				HousesType const look = (Class->ToBuild == RTTI_BUILDINGTYPE)
					? obj->ActLike
					: ProductionFaction::Producer_Origin(*this);
				ShapeSet const * cameo = (look != HOUSE_NONE)
					? Sidebar_Cameo_For_Look(obj->TClass, look, House)
					: Sidebar_Cameo_For_Object(obj);
				Draw_Shape(*LogicalSurface, *CameoDrawer, cameo, 0, point, cliprect, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_ALPHA), NULL);
			}
		}

		if (Rule->SpyEffects && !House->Shares_View_With(PlayerPtr)) {
			Draw_Spy_Intel(this, factory, point, cliprect);
		}
	}

	/*
	**	Occupant pips over a garrisoned structure, as the transport pips of a unit: one per place,
	**	filled with the occupant's own pip, empty for a free place. Everyone who can see the
	**	structure sees them, as they see the flag and the manned window barricades.
	*/
	if (Class->CanBeOccupied && Cargo.How_Many() > 0 && BState != BSTATE_CONSTRUCTION) {
		ShapeSet const * pip_shapes = (ShapeSet const *)ObjectTypeClass::Pip2Shapes;
		int const places = std::min(Max_Occupants(), (int)GARRISON_PIP_MAX);
		if (pip_shapes != NULL && places > 0 && !Map.Is_Shrouded_Apparent(Center_Coord()) && (!Scen->Special.IsFogOfWar || !IsFogged)) {
			int top_offset = -28;
			if (Class->DrawRect != RECT_NONE && Class->DrawRect.Y < 0) {
				top_offset = Class->DrawRect.Y - 6;
			} else {
				Point3D dims = Class->Pixel_Dimensions();
				if (dims.Y > 0) {
					top_offset = -(dims.Y / 2) - 6;
				}
			}

			int const pip_step = GARRISON_PIP_STEP;
			Point2D const first = point + Point2D(-((places - 1) * pip_step) / 2, top_offset);
			ObjectClass const * object = Cargo.Attached_Object();
			for (int index = 0; index < places; index++) {
				int pip = PIP_EMPTY;
				if (object != NULL) {
					pip = PIP_GREEN;
					if (object->RTTI == RTTI_INFANTRY) {
						pip = static_cast<InfantryClass const *>(object)->Class->Pip;
					}
					object = object->Next;
				}
				if (UnitInd_Active()) {
					UnitInd_Pip(first + Point2D(index * pip_step, 0), (pip >= UNITIND_PIP_EMPTY && pip <= UNITIND_PIP_BLUE) ? pip : UNITIND_PIP_GREEN);
				} else {
					Draw_Shape(*LogicalSurface, *NormalDrawer, pip_shapes, pip, first + Point2D(index * pip_step, 0), cliprect, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL));
				}
			}
		}
	}

	// Classic icons use the CPU overlay above world sprites.
	struct IconsOnTop {
		bool Saved;
		IconsOnTop(void) : Saved(GpuSprite_Active) { GpuSprite_Active = false; }
		~IconsOnTop(void) { GpuSprite_Active = Saved; }
	};
	{
		IconsOnTop const icons_on_top;
		if (BState != BSTATE_CONSTRUCTION) {

			/*
			**	Draw any repair feedback graphic required.
			*/
			// A repair held for want of money shows its wrench still and blinking, to the owner and allies only.
			bool const held = IsRepairing && House->Is_Ally(PlayerPtr) && Holds_Unpaid_Repair();
			if (IsRepairing && (!held || (Frame / (TICKS_PER_SECOND / 2)) % 2 == 0)) {
				if (!Map.Is_Shrouded_Apparent(Center_Coord()) && (!Scen->Special.IsFogOfWar || !IsFogged) && Visual_Character() != VISUAL_HIDDEN) {
					Point2D drawpoint = point;
					if (!IsOn) drawpoint = point - Point2D(5, 5);
					if (UnitInd_Active()) {
						UnitInd_Repair_Wrench_Icon(drawpoint, held);
					} else {
						int frame = Options.Normalize_Delay(14) / 4;
						if (frame < 2) frame = 2;
						Draw_Shape(*LogicalSurface, *MouseDrawer, (ShapeSet const *)BuildingTypeClass::WrenchShapes, held ? 0 : 6 * (Frame % frame) / (frame - 1), drawpoint, cliprect, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_ALPHA));
					}

				}
			}

			if (!IsOn && House->Is_Player_Control()) {
				if (!Map.Is_Shrouded_Apparent(Center_Coord()) && (!Scen->Special.IsFogOfWar || !IsFogged)) {
					Point2D drawpoint = point;
					if (IsRepairing) drawpoint = point + Point2D(10, 10);
					if (UnitInd_Active()) {
						UnitInd_Power_Off_Icon(drawpoint);
					} else {
						int frame = Options.Normalize_Delay(14) / 4;
						if (frame < 2) frame = 2;
						Draw_Shape(*LogicalSurface, *MouseDrawer, (ShapeSet const *)BuildingTypeClass::PowerOffShapes, 6 * (Frame % frame) / (frame - 1), drawpoint, cliprect, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_ALPHA));
					}

				}
			}
	}
	}
}


/*
**	Garrison sandbag ring.
**
**	A garrisoned civilian structure is ringed by the game's own sandbag wall art
**	(OverlayTypes[OVERLAY_SANDBAG_WALL] = GASAND.SHP; frames 0-15 are the healthy
**	connection frames). The ring stands round the type's ground outline
**	(Garrison_Wall_Bags), in the holder's scheme. The cell ring below is the fallback for art
**	without walls: every cell 8-adjacent to the footprint that is not part
**	of it (cells holding another building, a real wall or a bridge deck are left out). Each
**	ring cell takes the wall connection frame from its ring neighbours exactly as
**	CellClass::Wall_Update builds it (N=1, E=2, S=4, W=8), so the wall closes around the
**	corners. Each segment is drawn the way CellClass::Draw_Overlay draws a wall overlay: at
**	its own cell height, through the player's scheme converter with the cell's Brightness,
**	depth-written with ZGRAD_90DEG.
**
**	Drawing happens only in the background pass (BuildingClass::Draw_It, into the cached
**	tile surface): segments behind the structure before its body, and of those only the ones
**	whose foot the drawn art leaves free, the rest after it, leaving gaps where the art has a yard,
**	porch, fence or debris in front of a wall (Garrison_Bags_Look). While
**	garrisoned, the render rectangle covers exactly the ring, and a change of garrison state
**	dirties the ring area once, so the cache never keeps a partial or stale ring.
*/
struct GarrisonBagStruct
{
	Cell Pos;
	int Frame;
	bool Back;
};

// A sandbag segment of the ring round the structure's art: its ground point, pixels from the draw point.
struct GarrisonWallBagStruct
{
	Point2D At;
	int Frame;		// Joined to both neighbours; an art frame with a gap beside it ends the run (Garrison_Bags_Look).
	int Next;		// Wall connection bit toward the next segment along the ring ...
	int Prev;		// ... and toward the previous one.
	bool Back;		// Behind the structure: drawn before its body.
	int Order;		// Place along the ring, from the left corner clockwise.
};

// Which segments of a type's ring one art frame draws, and with which sandbag shape frame.
struct GarrisonBagsLookStruct
{
	void const * Data = NULL;
	Rect Box;
	std::vector<bool> Shown;
	std::vector<int> Frame;
};

enum {
	GARRISON_BAG_OUT = 4,			// How far out from the wall base a segment lies (twice this across, iso).
	GARRISON_BAG_PITCH = 24			// One segment per this many pixels of wall, a cell edge's width.
};

static std::vector<GarrisonWallBagStruct> const & Garrison_Wall_Bags(BuildingTypeClass const * type);
static GarrisonBagsLookStruct const & Garrison_Bags_Look(BuildingTypeClass const * type, ShapeSet const * art, int frame);
static int Garrison_Flag_Art_Frame(BuildingClass const * building, ShapeSet const * art, bool & damaged);
static bool Shape_Frame_Pixels(ShapeSet const * shape, int frame, std::vector<unsigned char> & out);

struct GarrisonRingCacheStruct
{
	int ID = -1;
	int Frame = -1;
	int X = -1;
	int Y = -1;
	std::vector<GarrisonBagStruct> Bags;
};


static ShapeSet const * Garrison_Sandbag_Shape(void)
{
	if (OverlayTypes.Count() <= (int)OVERLAY_SANDBAG_WALL) return(NULL);
	OverlayTypeClass * otype = OverlayTypes[OVERLAY_SANDBAG_WALL];
	if (otype == NULL) return(NULL);
	ShapeSet const * shape = (ShapeSet const *)otype->Get_Image_Data();
	if (shape == NULL || shape->Get_Count() < 16) return(NULL);
	return(shape);
}


/// <summary>
/// Fetches the ring of sandbag segments around a structure's footprint, in back-to-front
/// draw order. Recomputed at most once per game frame per structure.
/// </summary>
static std::vector<GarrisonBagStruct> const & Garrison_Ring(BuildingClass const * building)
{
	static std::unordered_map<int, GarrisonRingCacheStruct> _cache;
	static int _cache_frame = -1;
	if (Frame != _cache_frame) {
		if (Frame != _cache_frame + 1 || _cache.size() > 4096) _cache.clear();
		_cache_frame = Frame;
	}

	GarrisonRingCacheStruct & entry = _cache[building->ID];
	if (entry.ID == building->ID && entry.Frame == Frame && entry.X == building->PositionCell.X && entry.Y == building->PositionCell.Y) {
		return(entry.Bags);
	}
	entry.ID = building->ID;
	entry.Frame = Frame;
	entry.X = building->PositionCell.X;
	entry.Y = building->PositionCell.Y;
	entry.Bags.clear();

	enum { FOOT_MAX = 128 };
	Cell foot[FOOT_MAX];
	int nfoot = 0;
	Cell const * occ = building->Occupy_List();
	if (occ != NULL) {
		while (*occ != REFRESH_EOL && nfoot < FOOT_MAX) {
			foot[nfoot++] = building->PositionCell + *occ;
			occ++;
		}
	}
	if (nfoot == 0) {
		return(entry.Bags);
	}

	auto in_foot = [&](int x, int y) -> bool {
		for (int i = 0; i < nfoot; i++) {
			if (foot[i].X == x && foot[i].Y == y) return(true);
		}
		return(false);
	};
	auto in_ring = [&](int x, int y) -> bool {
		for (GarrisonBagStruct const & bag : entry.Bags) {
			if (bag.Pos.X == x && bag.Pos.Y == y) return(true);
		}
		return(false);
	};

	for (int i = 0; i < nfoot; i++) {
		for (int f = 0; f < FACING_COUNT; f++) {
			Cell c = foot[i] + AdjacentCell[f];
			if (in_foot(c.X, c.Y) || in_ring(c.X, c.Y)) continue;
			if (!Map.In_Radar(c)) continue;
			CellClass & cellref = Map[c];
			if (cellref.Cell_Building() != NULL) continue;
			if (cellref.IsBridgeDeck) continue;
			if (cellref.Overlay != OVERLAY_NONE && OverlayTypes[cellref.Overlay]->IsWall) continue;

			GarrisonBagStruct bag;
			bag.Pos = c;
			bag.Frame = 0;
			/*
			**	A segment is behind the structure when a footprint cell lies to its south,
			**	east or south-east (i.e. further down the screen).
			*/
			bag.Back = in_foot(c.X + 1, c.Y) || in_foot(c.X, c.Y + 1) || in_foot(c.X + 1, c.Y + 1);
			entry.Bags.push_back(bag);
		}
	}

	for (GarrisonBagStruct & bag : entry.Bags) {
		int frame = 0;
		if (in_ring(bag.Pos.X, bag.Pos.Y - 1)) frame |= 1;		// N
		if (in_ring(bag.Pos.X + 1, bag.Pos.Y)) frame |= 2;		// E
		if (in_ring(bag.Pos.X, bag.Pos.Y + 1)) frame |= 4;		// S
		if (in_ring(bag.Pos.X - 1, bag.Pos.Y)) frame |= 8;		// W
		bag.Frame = frame;
	}

	std::sort(entry.Bags.begin(), entry.Bags.end(), [](GarrisonBagStruct const & a, GarrisonBagStruct const & b) {
		int da = a.Pos.X + a.Pos.Y;
		int db = b.Pos.X + b.Pos.Y;
		if (da != db) return(da < db);
		return(a.Pos.X < b.Pos.X);
	});

	return(entry.Bags);
}


/// <summary>
/// Fetches the absolute map pixel a sandbag segment on this cell is drawn centred on;
/// the same placement CellClass::Draw_Overlay gives a wall overlay on that cell.
/// </summary>
static Point2D Garrison_Bag_Point(Cell const & cell)
{
	CellClass & cellref = Map[cell];
	Point2D point = TacticalMap->Coord_To_Pixel_Absolute(Coord_Whole(Coord(cell)));
	point += ::Overlay_Draw_Offset(OVERLAY_SANDBAG_WALL);
	point.Y += ISO_TILE_PIXEL_H / 2 - LEVEL_PIXEL_H_1 * cellref.Height;
	return(point);
}


/// <summary>
/// Fetches the offset from a ground point to where a sandbag segment standing on it is drawn
/// centred, as Garrison_Bag_Point places one on a cell's centre.
/// </summary>
static Point2D Garrison_Bag_Anchor(void)
{
	Cell const cell(1, 1);
	Point2D point = TacticalMap->Coord_To_Pixel_Absolute(Coord_Whole(Coord(cell)));
	point += ::Overlay_Draw_Offset(OVERLAY_SANDBAG_WALL);
	point.Y += ISO_TILE_PIXEL_H / 2;
	return(point - TacticalMap->Coord_To_Pixel_Absolute(Coord(cell)));
}


// Does the structure show the held look? With soldiers inside; a bench launch can show it on every structure ([Benchmark] GarrisonShow, viewdiag.h).
static bool Garrison_Held(BuildingClass const * building)
{
	return(building->Cargo.How_Many() > 0 || Viewdiag_Garrison_Show());
}


// The house whose colour the held look takes: the owner, or the player under [Benchmark] GarrisonShow (unless GarrisonOwner).
static HouseClass const * Garrison_Look_House(BuildingClass const * building)
{
	return((Viewdiag_Garrison_Show() && !Viewdiag_Garrison_Owner() && PlayerPtr != NULL) ? PlayerPtr : building->House);
}


/// <summary>
/// Is the sandbag ring of this structure to be drawn at all?
/// </summary>
static bool Garrison_Sandbags_Shown(BuildingClass const * building)
{
	if (building->Class == NULL || !building->Class->CanBeOccupied) return(false);
	if (!Garrison_Held(building) || building->BState == BSTATE_CONSTRUCTION) return(false);
	if (Map.Is_Shrouded_Apparent(building->Center_Coord())) return(false);
	if (Scen->Special.IsFogOfWar && building->IsFogged) return(false);
	return(true);
}


/// <summary>
/// Plays the garrison sound at a structure whose occupants changed since its last logic frame:
/// GarrisonEnterSound when it is taken (first occupant, or a new holder), GarrisonJoinSound for each
/// further occupant, GarrisonLeaveSound when occupants leave or are killed inside. The keys are
/// [AudioVisual] entries of the rules (YRPARITY.INI sets them); a missing key is silent. Heard only
/// where the local player may see the structure, as for the flag. Reads synced state and keeps its
/// own record; writes nothing the simulation reads.
/// </summary>
static void Garrison_Sound_AI(BuildingClass const * building)
{
	struct StateStruct
	{
		int ID;
		int Count;
		int HouseID;
	};
	static std::unordered_map<int, StateStruct> _state;
	static int _frame = -1;

	// A break in the frame count is a new or loaded game, whose structures must not be compared with the last one's.
	if (Frame != _frame && Frame != _frame + 1) _state.clear();
	_frame = Frame;

	if (building->Class == NULL || !building->Class->CanBeOccupied) return;
	int const count = building->Cargo.How_Many();
	int const house_id = (building->House != NULL ? building->House->ID : -1);
	auto found = _state.find(building->ID);
	if (found == _state.end() || found->second.ID != building->ID) {
		_state[building->ID] = StateStruct{ building->ID, count, house_id };
		return;
	}
	StateStruct & state = found->second;
	if (count == state.Count && (count == 0 || house_id == state.HouseID)) return;

	char const * key = NULL;
	char const * context = NULL;
	if (count > 0 && (state.Count == 0 || house_id != state.HouseID)) {
		key = "GarrisonEnterSound";
		context = "GarrisonEnter";
	} else if (count > state.Count) {
		key = "GarrisonJoinSound";
		context = "GarrisonJoin";
	} else {
		key = "GarrisonLeaveSound";
		context = "GarrisonLeave";
	}
	state.Count = count;
	state.HouseID = house_id;

	if (RuleINI == NULL || Map.Is_Shrouded_Apparent(building->Center_Coord())) return;
	if (Scen->Special.IsFogOfWar && building->IsFogged) return;
	VocType const voc = RuleINI->Get_VocType("AudioVisual", key, VOC_NONE);
	if (voc != VOC_NONE) {
		Sound_Effect(voc, building->Center_Coord(), WORLD_OTHER, context);
	}
}


/// <summary>
/// Draws the back (or front) half of a structure's sandbag ring.
/// </summary>
/// <param name="point">The structure's draw point, as handed to Draw_It.</param>
/// <param name="cliprect">The clipping rectangle to draw within.</param>
/// <param name="back">Draw the segments behind the structure rather than those in front?</param>
static void Draw_Garrison_Sandbags(BuildingClass const * building, Point2D const & point, Rect const & cliprect, bool back)
{
	if (LogicalSurface == NULL || TacticalMap == NULL || PlayerPtr == NULL) return;

	ShapeSet const * shape = Garrison_Sandbag_Shape();
	if (shape == NULL) return;

	ColorScheme * scheme = ColorSchemes[PlayerPtr->Scheme];
	if (scheme == NULL || scheme->Converter == NULL) return;

	/*
	**	The ring follows the walls of the art: the camera-facing runs go over the body and the
	**	barricades, the runs behind the structure are laid down before the body.
	*/
	std::vector<GarrisonWallBagStruct> const & wall_bags = Garrison_Wall_Bags(building->Class);
	if (!wall_bags.empty()) {
		HouseClass const * house = Garrison_Look_House(building);
		if (house != NULL && house->Scheme >= 0 && house->Scheme < ColorSchemes.Count() && ColorSchemes[house->Scheme] != NULL && ColorSchemes[house->Scheme]->Converter != NULL) {
			scheme = ColorSchemes[house->Scheme];
		}
		CellClass & cellref = Map[building->PositionCell];
		int yoffset = LEVEL_PIXEL_H_1 * cellref.Height;
		Point2D const anchor = Garrison_Bag_Anchor();

		// Only the segments the drawn art frame leaves room for are laid down, each run ending at a gap.
		GarrisonBagsLookStruct const * look = NULL;
		ShapeSet const * art = (ShapeSet const *)building->Get_Image_Data();
		if (art != NULL && art->Get_Count() > 0) {
			bool damaged;
			look = &Garrison_Bags_Look(building->Class, art, Garrison_Flag_Art_Frame(building, art, damaged));
		}
		for (size_t index = 0; index < wall_bags.size(); index++) {
			GarrisonWallBagStruct const & bag = wall_bags[index];
			if (bag.Back != back) continue;
			bool const known = look != NULL && index < look->Shown.size();
			if (known && !look->Shown[index]) continue;
			Draw_Shape(*LogicalSurface, *scheme->Converter, shape, known ? look->Frame[index] : bag.Frame, point + bag.At + anchor, cliprect,
				ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZWRITE),
				0, -2 - yoffset, ZGRAD_90DEG, cellref.Display_Brightness());
		}
		return;
	}

	std::vector<GarrisonBagStruct> const & bags = Garrison_Ring(building);
	if (bags.empty()) return;

	Point2D origin = point - TacticalMap->Coord_To_Pixel_Absolute(building->Render_Coord());

	for (GarrisonBagStruct const & bag : bags) {
		if (bag.Back != back) continue;
		CellClass & cellref = Map[bag.Pos];
		Point2D at = origin + Garrison_Bag_Point(bag.Pos);
		int yoffset = LEVEL_PIXEL_H_1 * cellref.Height;
		Draw_Shape(*LogicalSurface, *scheme->Converter, shape, bag.Frame, at, cliprect,
			ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZWRITE),
			0, -2 - yoffset, ZGRAD_90DEG, cellref.Display_Brightness());
	}
}


/// <summary>
/// Fetches the screen rectangle (tactical-relative, like Get_Render_Rect) the structure's
/// sandbag ring covers, whether or not it is currently garrisoned.
/// </summary>
static Rect Garrison_Sandbag_Rect(BuildingClass const * building)
{
	Rect result(0, 0, 0, 0);
	if (TacticalMap == NULL) return(result);

	ShapeSet const * shape = Garrison_Sandbag_Shape();
	if (shape == NULL) return(result);

	int w = shape->Get_Width();
	int h = shape->Get_Height();
	Point2D tac(TacticalMap->TacPixelX, TacticalMap->TacPixelY);

	std::vector<GarrisonWallBagStruct> const & wall_bags = Garrison_Wall_Bags(building->Class);
	if (!wall_bags.empty()) {
		Point2D const base = TacticalMap->Coord_To_Pixel_Absolute(building->Render_Coord()) - tac + Garrison_Bag_Anchor();
		for (GarrisonWallBagStruct const & bag : wall_bags) {
			Point2D const at = base + bag.At;
			Rect r(at.X - w / 2 - 1, at.Y - h / 2 - 1, w + 2, h + 2);
			result = result.Is_Valid() ? Union(result, r) : r;
		}
		return(result);
	}

	std::vector<GarrisonBagStruct> const & bags = Garrison_Ring(building);
	for (GarrisonBagStruct const & bag : bags) {
		Point2D at = Garrison_Bag_Point(bag.Pos) - tac;
		Rect r(at.X - w / 2 - 1, at.Y - h / 2 - 1, w + 2, h + 2);
		result = result.Is_Valid() ? Union(result, r) : r;
	}
	return(result);
}


/// <summary>
/// Dirties the ring area once whenever the structure's garrison look changes (occupied or
/// not, and by whom), so the cached background is rebuilt with or without the ring.
/// Called every frame from the foreground decoration pass; costs one hash lookup.
/// </summary>
static void Garrison_Sandbag_Change_Check(BuildingClass const * building)
{
	if (GpuSprite_Skip_Cpu) {
		return;
	}
	struct StateStruct
	{
		int ID;
		int Signature;
		Point2D Art;		// The size of the garrison drawing it was last drawn from, 0 none.
	};
	static std::unordered_map<int, StateStruct> _state;
	static int _frame = -1;
	if (Frame != _frame && Frame != _frame + 1) _state.clear();
	_frame = Frame;

	/*
	**	The window barricades show which slots are manned and whether the art is damaged, so
	**	the occupant count and the damaged look are part of the signature as well.
	*/
	int signature = 0;
	if (Garrison_Held(building) && building->BState != BSTATE_CONSTRUCTION) {
		int house = (building->House != NULL ? building->House->ID + 1 : 0);
		int manned = std::min(building->Cargo.How_Many(), 63);
		GarrisonArtStruct const * art_state = Garrison_Art(building);
		int art_code = art_state != NULL ? (art_state->Fortified ? 2 : 1) : 0;
		signature = 1 + (((house * 64 + manned) * 2 + (Garrison_Damaged_Look(building) ? 1 : 0)) * 3 + art_code);
	} else if (Tech_Flag_Owned(building) && building->House != NULL) {
		// A tech structure's roof takes its owner's colour, so a capture redraws it.
		signature = 1 + (building->House->ID + 1) * 2 + (Garrison_Damaged_Look(building) ? 1 : 0);
	} else if (building->Class != NULL && building->Class->CanBeOccupied && building->BState != BSTATE_CONSTRUCTION) {
		GarrisonArtStruct const * clean_art = Garrison_Art(building);
		if (clean_art != NULL) {
			signature = -1 - (clean_art->Damaged ? 1 : 0);
		}
	}

	Rect art = Garrison_Art_Rect(building);
	Point2D const art_size(art.Width, art.Height);
	Point2D old_size(0, 0);
	bool changed;
	auto found = _state.find(building->ID);
	if (found == _state.end() || found->second.ID != building->ID) {
		changed = (signature != 0);
		_state[building->ID] = StateStruct{ building->ID, signature, art_size };
	} else {
		changed = (found->second.Signature != signature);
		found->second.Signature = signature;
		old_size = found->second.Art;
		found->second.Art = art_size;
	}

	if (!changed || TacticalMap == NULL) return;

	Rect area = const_cast<BuildingClass *>(building)->Get_Render_Rect();
	Rect bags = Garrison_Sandbag_Rect(building);
	if (bags.Is_Valid()) {
		area = area.Is_Valid() ? Union(area, bags) : bags;
	}
	Rect bars = Garrison_Barricade_Rect(building);
	if (bars.Is_Valid()) {
		area = area.Is_Valid() ? Union(area, bars) : bars;
	}
	if (art.Is_Valid()) {
		area = area.Is_Valid() ? Union(area, art) : art;
	}
	if (Tech_Flag_Owned(building)) {
		Rect const flag = Garrison_Flag_Rect(building);
		if (flag.Is_Valid()) {
			area = area.Is_Valid() ? Union(area, flag) : flag;
		}
	}
	// The drawing can reach past the plain look that takes its place.
	if (old_size.X > 0 && old_size.Y > 0) {
		Rect const old_art = Garrison_Art_Area(building, old_size);
		area = area.Is_Valid() ? Union(area, old_art) : old_art;
	}
	if (area.Is_Valid()) {
		TacticalMap->Register_Dirty_Area(area);
	}
}


//----------------------------------------------------------------------------------------------
// Garrison roof flag and tech structure flag (render only). GARFLAG.SHP (22x37 canvas) holds a
// 7-frame intact waving loop followed by a 7-frame tattered loop; the cloth uses the remap
// ramp (17-31) and the pole base - the attachment point - is canvas (1,36).
//----------------------------------------------------------------------------------------------
enum {
	GARRISON_FLAG_LOOP = 7,
	GARRISON_FLAG_FRAMES = GARRISON_FLAG_LOOP * 2,
	GARRISON_FLAG_WIDTH = 22,
	GARRISON_FLAG_HEIGHT = 37,
	GARRISON_FLAG_POLE_X = 1,
	GARRISON_FLAG_POLE_Y = 36,
	GARRISON_FLAG_RATE = 220		// Rate= of the GDI barracks flag, GAPILE_C.
};

struct GarrisonFlagStruct
{
	char const * Image;		// The type's art name.
	char Theater;			// 'T' temperate or 'A' snow art only; 0 both.
	int Frame;				// Art frame: 0 normal, 1 damaged.
	bool Shown;				// false: this frame flies no flag.
	int X, Y;				// The pole foot, pixels from the draw point.
};

/*
**	Art frames whose pole does not stand where Garrison_Flag_Base finds a footing. Twin of FLAG_FIX in
**	modernization/tools/garrison_accent/accent.py, which writes the table ("accent.py emit").
*/
static GarrisonFlagStruct const GarrisonFlagTable[] = {
	{ "ABAN05", 0, 0, true, 4, -16 },
};


static ShapeSet const * Garrison_Flag_Shape(void)
{
	static ShapeSet const * _shape = NULL;
	static bool _loaded = false;

	if (!_loaded) {
		_loaded = true;
		CCFileClass file("GARFLAG.SHP");
		if (file.Is_Available()) {
			ShapeSet const * shape = (ShapeSet const *)Load_Alloc_Data(file);
			// The anchor maths assumes the 22x37 canvas with at least 14 frames; any other GARFLAG.SHP is refused.
			if (shape != NULL && shape->Get_Count() >= GARRISON_FLAG_FRAMES && shape->Get_Width() == GARRISON_FLAG_WIDTH && shape->Get_Height() == GARRISON_FLAG_HEIGHT) {
				_shape = shape;
				GpuMaterial_On_Shp_Retrieved("GARFLAG.SHP", shape);
			}
		}
	}
	return(_shape);
}


/// <summary>
/// Fetches the art frame the structure body is drawn with (as BuildingClass::Draw_It picks
/// it) and whether that frame is the damaged art.
/// </summary>
static int Garrison_Flag_Art_Frame(BuildingClass const * building, ShapeSet const * art, bool & damaged)
{
	int count = art->Get_Count();
	int shapenum = building->Shape_Number();
	int frame = (shapenum < count / 2) ? shapenum : count / 2;
	if (frame < 0 || frame >= count) frame = 0;
	damaged = (building->HealthRatio <= Rule->ConditionYellow) && shapenum < count / 2;
	return(frame);
}


static bool Garrison_Art_Is_Snow(void)
{
	return(Scen != NULL && Scen->Theater == THEATER_SNOW);
}


/// <summary>
/// Fetches where the flag's pole base stands on one art frame of a type, relative to the structure's
/// draw point: the highest solid footing of that frame near the middle of the foundation
/// (GarrisonLook::Flag_Foot), so the pole never stands on a spar or in the air, or the place
/// GarrisonFlagTable gives. Worked out once per frame of art.
/// </summary>
/// <returns>false when that frame flies no flag.</returns>
static bool Garrison_Flag_Base(BuildingTypeClass const * type, ShapeSet const * art, int frame, Point2D & base)
{
	struct EntryStruct
	{
		void const * Data = NULL;
		bool Shown = false;
		Point2D Base;
	};
	static std::map<std::tuple<void const *, void const *, int>, EntryStruct> _cache;

	void const * const data = art->Get_Data(frame);
	EntryStruct & entry = _cache[std::make_tuple((void const *)type, (void const *)art, frame)];
	if (entry.Data != NULL && entry.Data == data) {
		base = entry.Base;
		return(entry.Shown);
	}
	entry = EntryStruct{ data, false, Point2D(0, 0) };

	for (GarrisonFlagStruct const & fix : GarrisonFlagTable) {
		if (fix.Frame != frame || stricmp(fix.Image, type->Graphic_Name()) != 0) continue;
		if (fix.Theater != 0 && (fix.Theater == 'A') != Garrison_Art_Is_Snow()) continue;
		entry.Shown = fix.Shown;
		entry.Base = Point2D(fix.X, fix.Y);
		base = entry.Base;
		return(entry.Shown);
	}

	std::vector<unsigned char> pix;
	if (!Shape_Frame_Pixels(art, frame, pix)) return(false);
	Rect const rect = art->Get_Rect(frame);
	int const middle = (type->Width() - type->Height()) * (ISO_TILE_PIXEL_W / 4);
	int offset = 0;
	int row = 0;
	if (GarrisonLook::Flag_Foot(pix.data(), rect.Width, rect.Height, art->Get_Width() / 2 + middle - rect.X, offset, row)) {
		entry.Shown = true;
		entry.Base = Point2D(middle + offset, rect.Y + row - art->Get_Height() / 2);
	}
	base = entry.Base;
	return(entry.Shown);
}


/// <summary>
/// Does this type fly its owner's flag while a player holds it? Every capturable civilian
/// tech structure does (Tech Hospital, Tech Mech Bay, Mutant Hovel, oil derrick, Civilian
/// Array...): not house-remapped art and no faction owner. The Civilian Armory is left out
/// because its own art already carries a flagpole.
/// </summary>
static bool Tech_Flag_Type(BuildingTypeClass const * type);


// A type no player faction builds: no Owner=, or an Owner= naming only neutral or civilian houses.
static bool Owned_Only_By_Passive_Houses(BuildingTypeClass const * type)
{
	int const ownable = type->Get_Ownable();
	if (ownable == 0) return(true);
	for (int index = 0; index < HouseTypes.Count(); index++) {
		HouseTypeClass const * house = HouseTypes[index];
		if (house != NULL && (ownable & (1 << index)) != 0 && house->House != HOUSE_NEUTRAL && house->Side != SIDE_CIVILIAN) {
			return(false);
		}
	}
	return(true);
}


static ShapeSet const * Tech_Flag_Shape(bool white_ink)
{
	static ShapeSet const * _shapes[2] = { NULL, NULL };
	static bool _loaded[2] = { false, false };

	int const slot = white_ink ? 1 : 0;
	if (!_loaded[slot]) {
		_loaded[slot] = true;
		char const * const file = TechFlagLogic::Flag_File(white_ink);
		ShapeSet const * const shape = HdPictures::Kept(file, [](ShapeSet const * read, size_t size) {
			return(TurretSinkLogic::Shape_File_Fits(read, size,
				TechFlagLogic::FLAG_WIDTH, TechFlagLogic::FLAG_HEIGHT, TechFlagLogic::FLAG_TOTAL_FRAMES));
		});
		if (shape != NULL) {
			Tc32_On_Shp_Loaded(file, shape);
		}
		_shapes[slot] = shape;
	}
	if (_shapes[slot] == NULL && white_ink) {
		return(Tech_Flag_Shape(false));
	}
	return(_shapes[slot]);
}


static double Tech_Flag_Wave_Cycles(void)
{
	static double _last_seconds = -1.0;
	static double _cycles = 0.0;

	double const now = RenderInterp::Game_Seconds();
	if (_last_seconds < 0.0 || now < _last_seconds) {
		_last_seconds = now;
		return(_cycles);
	}
	double const dt = std::clamp(now - _last_seconds, 0.0, 0.25);
	_last_seconds = now;
	_cycles += dt * static_cast<double>(TechFlagLogic::Wave_Cycles_Per_Second(IonStormClass::Render_Wind_Storm()));
	return(_cycles);
}


static bool Tech_Flag_Type(BuildingTypeClass const * type)
{
	if (type == NULL) return(false);

	// Not cached: Is_Tech_Structure follows rules a later game may read differently.
	unsigned char const named = BuildingTypeClass::TECHNAME_OIL_DERRICK | BuildingTypeClass::TECHNAME_HOSPITAL |
		BuildingTypeClass::TECHNAME_MECH_BAY | BuildingTypeClass::TECHNAME_MUTANT_HOVEL | BuildingTypeClass::TECHNAME_MACHINE_SHOP |
		BuildingTypeClass::TECHNAME_CIVILIAN_ARRAY;
	TechFlagLogic::TypeFacts facts;
	facts.IsWall = type->IsWall;
	facts.IsGate = type->IsGate;
	facts.HasLight = type->LightIntensity != 0;
	facts.IsInvisible = type->IsInvisibleInGame;
	facts.IsBridgeRepairHut = type->IsBridgeRepairHut;
	facts.IsTechStructure = type->Is_Tech_Structure();
	facts.IsNamedTech = (type->Tech_Name_Flags() & named) != 0
		|| TechFlagLogic::Use_Deck_Mast(type->IniName) || TechFlagLogic::Use_Roof_Pole(type->IniName);
	facts.IsOriginalCivilianArray = type->Is_Original_Civilian_Array();
	facts.OwnedOnlyByPassiveHouses = Owned_Only_By_Passive_Houses(type);
	facts.IsUnbuildableTechBuilding = type->IsTechBuilding && type->Level < 0;
	return(TechFlagLogic::Should_Fly_Tech_Flag(facts));
}

/// <summary>
/// Is the structure's tech flag to be drawn? Always for a tech structure: in default yellow
/// while a neutral/civilian house holds it (see Draw_Garrison_Flag), in the owner's colour once
/// captured. Never on top of a garrison flag, and not on an original Civilian Array (CAARAY) that
/// cannot be captured (most campaign missions).
/// </summary>
static bool Tech_Flag_Owned(BuildingClass const * building)
{
	if (building->Class == NULL || !Tech_Flag_Type(building->Class)) return(false);
	if (!building->Class->Is_Captureable_Here() && building->Class->Is_Original_Civilian_Array()) return(false);
	if (building->BState == BSTATE_CONSTRUCTION) return(false);
	if (building->Class->CanBeOccupied && Garrison_Held(building)) return(false);
	return(true);
}


bool Tech_Flag_Replaces_Armory_Anim(BuildingClass const * building)
{
	return(building != NULL && building->Class != NULL
		&& TechFlagLogic::Use_Built_In_Armory_Pole(building->Class->IniName)
		&& Tech_Flag_Owned(building)
		&& Tech_Flag_Shape(false) != NULL);
}


int Tech_Flag_Scheme(BuildingClass const & building)
{
	if (!Tech_Flag_Owned(&building)) return(-1);
	HouseClass const * const house = Garrison_Look_House(&building);
	if (house == NULL) return(-1);
	if (Is_Neutral_Or_Special_House(house)) {
		for (char const * name : TechFlagLogic::Default_Scheme_Names()) {
			int const candidate = Fetch_Scheme_Index_By_Name(name, NUM_INTENSITY_LEVELS);
			if (candidate >= 0) return(candidate);
		}
	}
	return(house->Scheme);
}


static bool Tech_Flag_Shown(BuildingClass const * building)
{
	if (!Tech_Flag_Owned(building)) return(false);
	if (Map.Is_Shrouded_Apparent(building->Center_Coord())) return(false);
	if (Scen->Special.IsFogOfWar && building->IsFogged) return(false);
	return(true);
}


// Relative to the foundation origin, shared by drawing and dirty rectangles.
static bool Flag_Anchor(BuildingClass const * building, ShapeSet const * art, int frame, Point2D & anchor)
{
	if (!Tech_Flag_Owned(building)) {
		return(Garrison_Flag_Base(building->Class, art, frame, anchor));
	}
	if (TechFlagLogic::Use_Deck_Mast(building->Class->IniName) || TechFlagLogic::Use_Deck_Mast(building->Class->Graphic_Name())) {
		anchor = Point2D(TechFlagLogic::PLATFORM_MAST_X, TechFlagLogic::PLATFORM_MAST_Y);
		return(true);
	}
	if (TechFlagLogic::Use_Roof_Pole(building->Class->IniName) || TechFlagLogic::Use_Roof_Pole(building->Class->Graphic_Name())) {
		anchor = Point2D(TechFlagLogic::ROOF_POLE_X, TechFlagLogic::ROOF_POLE_Y);
		return(true);
	}
	if (TechFlagLogic::Use_Built_In_Armory_Pole(building->Class->IniName)) {
		anchor = Point2D(TechFlagLogic::ARMORY_POLE_X, TechFlagLogic::ARMORY_POLE_Y);
		return(true);
	}
	if (TechFlagLogic::Use_Hospital_Corner_Anchor(building->Class->IniName)) {
		anchor = Point2D(TechFlagLogic::HOSPITAL_POLE_X, TechFlagLogic::HOSPITAL_POLE_Y);
		return(true);
	}

	// The occupied cell furthest right on the screen (x - y), the lowest of a tie; a footprint that is not a rectangle has no box corner to use.
	enum { INSET = 48 };		// Leptons the pole stands inside the cell's edges.
	int best_right = INT_MIN;
	int best_low = INT_MIN;
	int cell_x = 0;
	int cell_y = 0;
	Cell const * occ = building->Occupy_List();
	if (occ != NULL) {
		for (; *occ != REFRESH_EOL; occ++) {
			int const right = occ->X - occ->Y;
			int const low = occ->X + occ->Y;
			if (right > best_right || (right == best_right && low > best_low)) {
				best_right = right;
				best_low = low;
				cell_x = occ->X;
				cell_y = occ->Y;
			}
		}
	}
	Point2D const corner(cell_x * CELL_LEPTON + CELL_LEPTON - INSET, cell_y * CELL_LEPTON + INSET);
	anchor = TacticalMap->Coord_To_Pixel_Absolute(corner) - TacticalMap->Coord_To_Pixel_Absolute(Point2D(0, 0));
	return(true);
}


/// <summary>
/// Fetches the screen rectangle (tactical-relative, like Get_Render_Rect) the structure's
/// flag covers, or an invalid rectangle when no flag can be drawn.
/// </summary>
static Rect Garrison_Flag_Rect(BuildingClass const * building)
{
	bool const is_tech = Tech_Flag_Owned(building);
	ShapeSet const * flag = is_tech ? Tech_Flag_Shape(false) : NULL;
	int pole_x = TechFlagLogic::POLE_X;
	int pole_y = TechFlagLogic::POLE_Y;
	if (flag == NULL) {
		flag = Garrison_Flag_Shape();
		pole_x = GARRISON_FLAG_POLE_X;
		pole_y = GARRISON_FLAG_POLE_Y;
	}
	ShapeSet const * art = (ShapeSet const *)building->Get_Image_Data();
	if (flag == NULL || art == NULL || art->Get_Count() <= 0 || TacticalMap == NULL) return(Rect(0, 0, 0, 0));

	bool damaged;
	int frame = Garrison_Flag_Art_Frame(building, art, damaged);
	Point2D tac(TacticalMap->TacPixelX, TacticalMap->TacPixelY);
	Point2D anchor;
	if (!Flag_Anchor(building, art, frame, anchor)) return(Rect(0, 0, 0, 0));
	Point2D base = TacticalMap->Coord_To_Pixel_Absolute(building->Render_Coord()) - tac + anchor;
	return(Rect(base.X - pole_x - 1, base.Y - pole_y - 1, flag->Get_Width() + 2, flag->Get_Height() + 2));
}


/// <summary>
/// Draws the waving flag of the occupying house on the roof of a garrisoned structure, as
/// seen by every player that can see the structure, and likewise the yellow wrench flag of a tech
/// structure (Tech_Flag_Shown): default yellow while unowned, the owner's colour once captured.
/// None where the garrison drawing or a 3D model is shown, whose banner takes its place.
/// </summary>
static void Draw_Garrison_Flag(BuildingClass const * building, Point2D const & point, Rect const & cliprect)
{
	if (LogicalSurface == NULL || TacticalMap == NULL) return;

	bool const is_tech = Tech_Flag_Shown(building);
	if (!Garrison_Sandbags_Shown(building) && !is_tech) return;
	if (!is_tech && Building3D::Stands_In(*building)) return;
	// The garrison drawing shows the holder on its wall banner.
	GarrisonArtStruct const * garrison_art = building->Class->CanBeOccupied ? Garrison_Art(building) : NULL;
	if (garrison_art != NULL && garrison_art->Fortified) return;

	HouseClass const * house = Garrison_Look_House(building);
	if (house == NULL) return;
	bool const neutral = Is_Neutral_Or_Special_House(house);
	// A neutral or special house holds no flag on a structure that is not a tech structure.
	if (neutral && !is_tech) return;

	int const schemeindex = is_tech ? Tech_Flag_Scheme(*building) : house->Scheme;
	if (schemeindex < 0 || schemeindex >= ColorSchemes.Count()) return;
	ColorScheme * scheme = ColorSchemes[schemeindex];
	ShapeSet const * art = (ShapeSet const *)building->Get_Image_Data();
	if (scheme == NULL || art == NULL || art->Get_Count() <= 0) return;

	bool use_tech_art = false;
	ShapeSet const * flag = NULL;
	if (is_tech) {
		RGBClass const rgb = scheme->HSV;
		bool const white_ink = TechFlagLogic::Use_White_Ink(neutral, rgb.Get_Red(), rgb.Get_Green(), rgb.Get_Blue());
		flag = Tech_Flag_Shape(white_ink);
		use_tech_art = (flag != NULL);
	}
	if (flag == NULL) {
		flag = Garrison_Flag_Shape();
	}
	if (flag == NULL) return;

	// Civilian structures use the terrain palette; the flag always takes the unit palette remap.
	CellClass * cell = building->Get_Cell_Ptr();
	int r_tint, g_tint, b_tint;
	cell->Display_Tint(r_tint, g_tint, b_tint);
	ConvertClass * convert = scheme->Converter_For_Tint(r_tint, g_tint, b_tint);
	if (convert == NULL) return;

	bool damaged;
	int artframe = Garrison_Flag_Art_Frame(building, art, damaged);
	Point2D anchor;
	if (!Flag_Anchor(building, art, artframe, anchor)) return;
	Point2D base = point + anchor;

	bool const deck = TechFlagLogic::Use_Deck_Mast(building->Class->IniName) || TechFlagLogic::Use_Deck_Mast(building->Class->Graphic_Name());
	bool const roof = is_tech && (TechFlagLogic::Use_Roof_Pole(building->Class->IniName) || TechFlagLogic::Use_Roof_Pole(building->Class->Graphic_Name()));
	if (is_tech && Building3D::Draw_Tech_Flag(*building, base, cliprect, schemeindex, deck || roof)) return;

	int shapenum = 0;
	int pole_x = GARRISON_FLAG_POLE_X;
	int pole_y = GARRISON_FLAG_POLE_Y;
	if (use_tech_art) {
		shapenum = TechFlagLogic::Wave_Frame(Tech_Flag_Wave_Cycles(), static_cast<unsigned>(building->ID), damaged);
		pole_x = TechFlagLogic::POLE_X;
		pole_y = TechFlagLogic::POLE_Y;
	} else {
		int delay = std::max(1, Options.Normalize_Delay(TICKS_PER_MINUTE / GARRISON_FLAG_RATE));
		unsigned stage = (unsigned(Frame) / unsigned(delay) + unsigned(building->ID) * 3u) % GARRISON_FLAG_LOOP;
		shapenum = int(stage) + (damaged ? GARRISON_FLAG_LOOP : 0);
	}

	Point2D at = base + Point2D(flag->Get_Width() / 2 - pole_x, flag->Get_Height() / 2 - pole_y);
	int const brightness = building->Apparent_Brightness(cell->Display_Object_Brightness());
	int const height_px = TacticalMap->Z_Lepton_To_Pixel(building->Height);

	if (use_tech_art && !deck && !roof && !TechFlagLogic::Use_Built_In_Armory_Pole(building->Class->IniName)) {
		Draw_Shape(*LogicalSurface, *convert, flag, TechFlagLogic::Shadow_Frame(shapenum), at, cliprect,
			ShapeFlags_Type(SHAPE_DARKEN | SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ZGRAD),
			NULL, -2 - height_px, ZGRAD_GROUND, brightness);
	}

	// Depth level with the bottom of the body art, so the body never hides the flag but
	// anything standing in front of the structure still does.
	Rect artrect = art->Get_Rect(artframe);
	Rect flagrect = flag->Get_Rect(shapenum);
	int artbottom = point.Y - art->Get_Height() / 2 + artrect.Y + artrect.Height - 1;
	int flagbottom = at.Y - flag->Get_Height() / 2 + flagrect.Y + flagrect.Height - 1;
	int zadjust = (flagbottom - artbottom) + building->Class->NormalZAdjust - height_px - 4;
	// A pole on the body itself stands in front of the art's foot by up to the height of the building z shape.
	if (use_tech_art && (deck || roof || TechFlagLogic::Use_Built_In_Armory_Pole(building->Class->IniName))) {
		zadjust -= TechFlagLogic::ARMORY_ZADJUST_EXTRA;
	}

	Draw_Shape(*LogicalSurface, *convert, flag, shapenum, at, cliprect,
		ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZGRAD),
		NULL, zadjust, ZGRAD_90DEG, brightness);
}


//----------------------------------------------------------------------------------------------
// Garrison window barricades.
//
// While garrisoned, the camera-facing walls of a civilian structure are fortified: each slot is
// a sheet-metal plate over a ground-floor window with sandbags at its foot (GARBARR.SHP, built
// only from Westwood pixels - GTWALL slab, GTSAND bags, E1 helmet - by
// modernization/tools/garbarr/make_art.py). There is one slot per occupant the walls can hold
// (MaxNumberOccupants, capped by how many fit at GARRISON_BAR_PITCH spacing). A manned slot (an
// occupant fills it) carries a house-coloured painted stripe and a dark firing slit with a
// helmet in it; an empty slot is a plain plate. The damaged art (HealthRatio <= ConditionYellow,
// as for the flag) switches to torn, holed plates with burst bags and scratched paint.
//
// The art records no windows, so each type's wall bases are taken from a table: GarrisonAutoV
// is the art's bottom edge fitted with the two iso wall slopes by tools/garbarr/vfit.py (bottom
// corner + left/right wall lengths, pixels from the draw point); GarrisonSegTable overrides it
// for multi-block or face-on art. Any other type uses its foundation's two front edges. Every
// figure is plain integer maths on type data, so the shooter's muzzle (Turret_Coord) stands at
// its own slot and all peers agree.
//
// Drawn in the cached background (Draw_Garrison_Look) between the body and the front sandbags,
// with no depth write, so the plates share the facade's depth. Garrison_Sandbag_Change_Check
// dirties the area when the manned count, owner or damaged look changes; nothing is per frame.
//
// GARBARR.SHP frame = variant*12 + face*4 + damaged*2 + manned (face 0 = south-west wall "\",
// 1 = south-east wall "/", 2 = face-on wall); 24x24 canvas, wall-base point at canvas (12,16).
//----------------------------------------------------------------------------------------------
enum {
	GARRISON_BAR_FRAMES = 24,
	GARRISON_BAR_VARIANT = 12,
	GARRISON_BAR_LIFT = 4,			// canvas centre (12,12) sits 4 px above the wall-base point (12,16)
	GARRISON_BAR_EXTENT = 13,		// half the canvas, plus a pixel of slack
	GARRISON_BAR_PITCH = 15,		// minimum spacing between slots, in pixels along the wall
	GARRISON_BAR_MARGIN = 6,		// clearance at each end of a wall
	GARRISON_BAR_SLIT = 6,			// firing slit height above the wall base, in pixels
	GARRISON_BAR_MAX_SEGS = 4,
	GARRISON_BAR_MAX_SLOTS = 16
};

struct GarrisonSegStruct
{
	int Face;		// 0 = "\" wall, 1 = "/" wall, 2 = face-on wall
	int X;			// left end of the wall base, pixels from the draw point
	int Y;
	int Len;		// horizontal extent in pixels
};

struct GarrisonAutoVStruct
{
	char const * Name;
	int X, Y;		// bottom corner of the two camera-facing walls
	int Left;		// horizontal extent of the "\" wall, left of the corner
	int Right;		// horizontal extent of the "/" wall, right of the corner
};

struct GarrisonSegTableStruct
{
	char const * Name;
	int Count;
	GarrisonSegStruct Segs[GARRISON_BAR_MAX_SEGS];
};

/*
**	Fitted by tools/garbarr/vfit.py on each type's art (CA* on the temperate CT* art).
*/
static GarrisonAutoVStruct const GarrisonAutoV[] = {
	{ "ABAN01", -96, 81, 28, 121 },
	{ "ABAN02", 62, 86, 64, 46 },
	{ "ABAN03", -59, 66, 60, 85 },
	{ "ABAN04", 52, 61, 80, 20 },
	{ "ABAN05", 22, 55, 25, 38 },
	{ "ABAN06", 1, 41, 20, 35 },
	{ "ABAN07", 0, 43, 40, 37 },
	{ "ABAN08", 0, 43, 44, 43 },
	{ "ABAN09", 2, 32, 42, 15 },
	{ "ABAN10", 2, 35, 31, 34 },
	{ "ABAN11", 0, 37, 30, 22 },
	{ "ABAN12", -6, 35, 30, 30 },
	{ "ABAN13", 5, 15, 15, 12 },
	{ "ABAN14", 3, 21, 21, 16 },
	{ "ABAN15", 3, 17, 20, 14 },
	{ "CA0002", 0, 66, 27, 24 },
	{ "CA0004", -21, 33, 25, 36 },
	{ "CA0005", -25, 31, 21, 42 },
	{ "CA0006", -26, 31, 20, 43 },
	{ "CA0010", -1, 42, 45, 14 },
	{ "CA0015", 0, 19, 22, 21 },
	{ "CA0016", 0, 19, 22, 21 },
	{ "CITY01", 36, 50, 68, 31 },
	{ "CITY02", -30, 54, 27, 54 },
	{ "CITY03", 29, 55, 69, 30 },
	{ "CITY04", 18, 53, 46, 15 },
	{ "CITY05", 27, 52, 65, 13 },
	{ "CITY07", 34, 59, 78, 27 },
	{ "CITY09", 2, 44, 40, 41 },
	{ "CITY10", 0, 46, 48, 47 },
	{ "CITY11", 1, 45, 32, 9 },
	{ "CITY12", 1, 38, 33, 10 },
	{ "CITY13", 5, 36, 39, 9 },
	{ "CITY14", 0, 22, 22, 21 },
	{ "CITY15", 51, 69, 96, 41 },
	{ "CITY16", 48, 57, 82, 27 },
	{ "CITY22", 0, 43, 38, 40 },
};

/*
**	Per-type overrides where one V does not describe the walls (checked by eye on the
**	contact sheets in modernization/assets/garrison_barricades).
*/
static GarrisonSegTableStruct const GarrisonSegTable[] = {
	{ "CITY17", 2, { { 0, -69, 35, 49 }, { 2, -15, 59, 77 } } },						// low block + face-on tower
	{ "CITY18", 3, { { 0, -99, 64, 36 }, { 1, -63, 82, 27 }, { 1, -23, 77, 79 } } },	// L-shaped block
	{ "CITY06", 2, { { 2, -2, 53, 64 }, { 1, 64, 62, 21 } } },							// face-on blocks + east block
	{ "CITY08", 1, { { 2, -25, 36, 49 } } },												// face-on block
	{ "CA0003", 3, { { 0, -40, 25, 24 }, { 2, -16, 33, 32 }, { 1, 16, 33, 22 } } },		// pod, not the crate below it
	{ "CA0001", 2, { { 0, -48, 35, 40 }, { 1, -8, 54, 44 } } },							// hull edge, not the debris
};

struct GarrisonRingStruct
{
	char const * Name;
	int Front;					// Front corners of the lot's ground outline, left to right ...
	int Count;					// ... then the corners behind the body, right to left; none completes the back as for wall ends.
	Point2D Corner[GARRISON_BAR_MAX_SEGS * 2];
};

/*
**	The outline the sandbag ring hugs, per type: the front corners lie on the camera-facing wall
**	bases of the body (not its yard, forecourt or apron), the corners behind it close the ring round
**	the body (for a box body the back edges of the foundation, which meet at the draw point). Twin of
**	ring_points() in modernization/tools/garrison_accent/accent.py, which writes the table
**	("accent.py emit").
*/
static GarrisonRingStruct const GarrisonRingTable[] = {
	{ "ABAN01", 3, 4, { Point2D(-129, 65), Point2D(-96, 81), Point2D(33, 17), Point2D(0, 0) } },
	{ "ABAN02", 3, 4, { Point2D(-55, 28), Point2D(62, 86), Point2D(117, 59), Point2D(0, 0) } },
	{ "ABAN03", 3, 4, { Point2D(-95, 48), Point2D(-59, 66), Point2D(37, 18), Point2D(0, 0) } },
	{ "ABAN04", 3, 4, { Point2D(-35, 18), Point2D(52, 61), Point2D(87, 44), Point2D(0, 0) } },
	{ "ABAN05", 3, 4, { Point2D(-32, 16), Point2D(16, 40), Point2D(48, 24), Point2D(0, 0) } },
	{ "ABAN06", 3, 4, { Point2D(-40, 20), Point2D(1, 41), Point2D(42, 21), Point2D(0, 0) } },
	{ "ABAN07", 3, 4, { Point2D(-43, 22), Point2D(0, 43), Point2D(43, 22), Point2D(0, 0) } },
	{ "ABAN08", 3, 4, { Point2D(-43, 22), Point2D(0, 43), Point2D(43, 22), Point2D(0, 0) } },
	{ "ABAN09", 3, 4, { Point2D(-31, 16), Point2D(2, 32), Point2D(33, 17), Point2D(0, 0) } },
	{ "ABAN10", 3, 4, { Point2D(-34, 17), Point2D(2, 35), Point2D(36, 18), Point2D(0, 0) } },
	{ "ABAN11", 3, 4, { Point2D(-37, 19), Point2D(0, 37), Point2D(37, 19), Point2D(0, 0) } },
	{ "ABAN12", 3, 4, { Point2D(-38, 19), Point2D(-6, 35), Point2D(32, 16), Point2D(0, 0) } },
	{ "ABAN13", 3, 4, { Point2D(-12, 6), Point2D(5, 15), Point2D(18, 9), Point2D(0, 0) } },
	{ "ABAN14", 3, 4, { Point2D(-19, 10), Point2D(3, 21), Point2D(23, 11), Point2D(0, 0) } },
	{ "ABAN15", 3, 4, { Point2D(-15, 8), Point2D(3, 17), Point2D(19, 9), Point2D(0, 0) } },
	{ "CA0001", 3, 4, { Point2D(-48, 35), Point2D(-8, 55), Point2D(36, 32), Point2D(-20, 12) } },
	{ "CA0002", 3, 4, { Point2D(-36, 18), Point2D(0, 36), Point2D(36, 18), Point2D(0, 0) } },
	{ "CA0003", 4, 6, { Point2D(-40, 23), Point2D(-16, 35), Point2D(16, 35), Point2D(38, 24), Point2D(14, 12), Point2D(-18, 12) } },
	{ "CA0004", 3, 4, { Point2D(-43, 22), Point2D(-21, 33), Point2D(23, 11), Point2D(0, 0) } },
	{ "CA0005", 3, 4, { Point2D(-43, 22), Point2D(-25, 31), Point2D(19, 9), Point2D(0, 0) } },
	{ "CA0006", 3, 4, { Point2D(-44, 22), Point2D(-26, 31), Point2D(18, 9), Point2D(0, 0) } },
	{ "CA0010", 3, 4, { Point2D(-42, 21), Point2D(-1, 42), Point2D(42, 21), Point2D(0, 0) } },
	{ "CA0015", 3, 4, { Point2D(-19, 10), Point2D(0, 19), Point2D(19, 10), Point2D(0, 0) } },
	{ "CA0016", 3, 4, { Point2D(-19, 10), Point2D(0, 19), Point2D(19, 10), Point2D(0, 0) } },
	{ "CITY01", 3, 4, { Point2D(-32, 16), Point2D(36, 50), Point2D(68, 34), Point2D(0, 0) } },
	{ "CITY02", 3, 4, { Point2D(-69, 35), Point2D(-30, 54), Point2D(39, 20), Point2D(0, 0) } },
	{ "CITY03", 3, 4, { Point2D(-40, 20), Point2D(29, 55), Point2D(70, 35), Point2D(0, 0) } },
	{ "CITY04", 3, 4, { Point2D(-44, 22), Point2D(18, 53), Point2D(62, 31), Point2D(0, 0) } },
	{ "CITY05", 3, 4, { Point2D(-38, 19), Point2D(27, 52), Point2D(66, 33), Point2D(0, 0) } },
	{ "CITY06", 3, 5, { Point2D(-2, 53), Point2D(64, 62), Point2D(85, 52), Point2D(43, 31), Point2D(-2, 45) } },
	{ "CITY07", 3, 4, { Point2D(-42, 21), Point2D(34, 59), Point2D(76, 38), Point2D(0, 0) } },
	{ "CITY08", 2, 4, { Point2D(-25, 36), Point2D(24, 36), Point2D(24, 28), Point2D(-25, 28) } },
	{ "CITY09", 3, 4, { Point2D(-43, 22), Point2D(2, 44), Point2D(45, 23), Point2D(0, 0) } },
	{ "CITY10", 3, 4, { Point2D(-46, 23), Point2D(0, 46), Point2D(46, 23), Point2D(0, 0) } },
	{ "CITY11", 3, 4, { Point2D(-44, 22), Point2D(1, 45), Point2D(46, 23), Point2D(0, 0) } },
	{ "CITY12", 3, 4, { Point2D(-37, 19), Point2D(1, 38), Point2D(39, 19), Point2D(0, 0) } },
	{ "CITY13", 3, 4, { Point2D(-33, 17), Point2D(5, 36), Point2D(39, 19), Point2D(0, 0) } },
	{ "CITY14", 3, 4, { Point2D(-22, 11), Point2D(0, 22), Point2D(22, 11), Point2D(0, 0) } },
	{ "CITY15", 3, 4, { Point2D(-44, 22), Point2D(26, 57), Point2D(70, 35), Point2D(0, 0) } },
	{ "CITY16", 3, 4, { Point2D(-33, 17), Point2D(48, 57), Point2D(81, 41), Point2D(0, 0) } },
	{ "CITY17", 3, 5, { Point2D(-69, 35), Point2D(-20, 59), Point2D(62, 59), Point2D(62, 51), Point2D(-27, 14) } },
	{ "CITY18", 5, 6, { Point2D(-99, 64), Point2D(-63, 82), Point2D(-36, 69), Point2D(-23, 77), Point2D(56, 38), Point2D(5, 12) } },
	{ "CITY22", 3, 4, { Point2D(-43, 22), Point2D(0, 43), Point2D(43, 22), Point2D(0, 0) } },
};

struct GarrisonSlotStruct
{
	int Face;
	int X;			// wall-base point of the slot, pixels from the draw point
	int Y;
};

struct GarrisonLayoutStruct
{
	int Count = 0;
	GarrisonSlotStruct Slots[GARRISON_BAR_MAX_SLOTS];	// in manning order
	int DrawOrder[GARRISON_BAR_MAX_SLOTS];				// back to front
	Rect Bounds;										// sprite area, relative to the draw point
};


static Point2D Garrison_Seg_Point(GarrisonSegStruct const & seg, int t)
{
	if (seg.Face == 0) return(Point2D(seg.X + t, seg.Y + t / 2));
	if (seg.Face == 1) return(Point2D(seg.X + t, seg.Y - t / 2));
	return(Point2D(seg.X + t, seg.Y));
}


/// <summary>
/// Fetches the camera-facing wall bases of a structure type, pixels from its draw point: the
/// per-type table where one exists, else the fitted V, else the foundation's two front edges.
/// </summary>
static int Garrison_Wall_Segs(BuildingTypeClass const * type, GarrisonSegStruct * segs)
{
	int nsegs = 0;
	for (GarrisonSegTableStruct const & entry : GarrisonSegTable) {
		if (stricmp(entry.Name, type->IniName) == 0) {
			for (int i = 0; i < entry.Count && nsegs < GARRISON_BAR_MAX_SEGS; i++) {
				segs[nsegs++] = entry.Segs[i];
			}
			break;
		}
	}
	if (nsegs == 0) {
		GarrisonLook::FrontEdgesStruct const edges = GarrisonLook::Front_Edges(type->Width(), type->Height());
		int bx = edges.X;
		int by = edges.Y;
		int left = edges.Left;
		int right = edges.Right;
		for (GarrisonAutoVStruct const & entry : GarrisonAutoV) {
			if (stricmp(entry.Name, type->IniName) == 0) {
				bx = entry.X;
				by = entry.Y;
				left = entry.Left;
				right = entry.Right;
				break;
			}
		}
		if (left > 0) segs[nsegs++] = GarrisonSegStruct{ 0, bx - left, by - left / 2, left };
		if (right > 0) segs[nsegs++] = GarrisonSegStruct{ 1, bx, by, right };
	}
	return(nsegs);
}


/// <summary>
/// Fetches the step bits of a sandbag ring edge running (dx, dy) on screen (the wall connection
/// bits toward the next and the previous segment) and its outward offset from the walls.
/// </summary>
static void Garrison_Bag_Step(double dx, double dy, int & forward, int & backward, Point2D & out)
{
	if (dy == 0 || std::fabs(dx) >= 4 * std::fabs(dy)) {
		// Face-on, joined east and west as the face-on wall runs are.
		forward = dx > 0 ? 2 : 8;
		backward = dx > 0 ? 8 : 2;
		out = Point2D(0, dx > 0 ? GARRISON_BAG_OUT + 2 : -(GARRISON_BAG_OUT + 2));
	} else if (dx >= 0 && dy > 0) {
		forward = 2;
		backward = 8;
		out = Point2D(-GARRISON_BAG_OUT * 2, GARRISON_BAG_OUT);
	} else if (dx >= 0) {
		forward = 1;
		backward = 4;
		out = Point2D(GARRISON_BAG_OUT * 2, GARRISON_BAG_OUT);
	} else if (dy < 0) {
		forward = 8;
		backward = 2;
		out = Point2D(GARRISON_BAG_OUT * 2, -GARRISON_BAG_OUT);
	} else {
		forward = 4;
		backward = 1;
		out = Point2D(-GARRISON_BAG_OUT * 2, -GARRISON_BAG_OUT);
	}
}


/// <summary>
/// Fetches the sandbag ring of a garrisoned structure type, in back-to-front order: round the type's
/// ground outline (GarrisonRingTable), or for a type without one along the camera-facing wall bases of
/// the barricades, closed behind the structure by two runs parallel to them that meet at the back
/// corner. The segments stand a little out from the outline, one at every corner and at most a cell
/// length apart. Worked out once per type. Mirrors ring_bags() and wall_bags() in
/// modernization/tools/garrison_accent/accent.py.
/// </summary>
static std::vector<GarrisonWallBagStruct> const & Garrison_Wall_Bags(BuildingTypeClass const * type)
{
	// The types are made anew for every scenario, so a ring is kept under what it is worked out from.
	static std::map<std::tuple<std::string, int, int>, std::vector<GarrisonWallBagStruct>> _cache;

	auto const key = std::make_tuple(std::string(type->IniName), type->Width(), type->Height());
	auto found = _cache.find(key);
	if (found != _cache.end()) {
		return(found->second);
	}
	std::vector<GarrisonWallBagStruct> & bags = _cache[key];

	GarrisonSegStruct segs[GARRISON_BAR_MAX_SEGS];
	int const nsegs = Garrison_Wall_Segs(type, segs);
	std::stable_sort(segs, segs + nsegs, [](GarrisonSegStruct const & a, GarrisonSegStruct const & b) { return(a.X < b.X); });

	/*
	**	Ring corners, clockwise on screen: the wall ends from left to right, then the back corner,
	**	where a "/" run up from the left end meets a "\" run up from the right end.
	*/
	enum { CORNER_MAX = GARRISON_BAR_MAX_SEGS * 2 + 1 };
	double cx[CORNER_MAX];
	double cy[CORNER_MAX];
	int n = 0;
	for (int i = 0; i < nsegs; i++) {
		for (int t : { 0, segs[i].Len }) {
			Point2D const p = Garrison_Seg_Point(segs[i], t);
			if (n > 0 && cx[n - 1] == p.X && cy[n - 1] == p.Y) continue;
			cx[n] = p.X;
			cy[n] = p.Y;
			n++;
		}
	}
	int nfront = n;
	bool complete = true;
	for (GarrisonRingStruct const & ring : GarrisonRingTable) {
		if (stricmp(ring.Name, type->IniName) != 0) continue;
		n = 0;
		for (int i = 0; i < ring.Count && i < GARRISON_BAR_MAX_SEGS * 2; i++) {
			cx[n] = ring.Corner[i].X;
			cy[n] = ring.Corner[i].Y;
			n++;
		}
		nfront = std::min(ring.Front, n);
		complete = (n == nfront);
		break;
	}
	if (nfront < 2) return(bags);
	if (complete) {
		cx[n] = (cx[0] + cx[nfront - 1]) / 2 + (cy[0] - cy[nfront - 1]);
		cy[n] = (cy[0] + cy[nfront - 1]) / 2 - (cx[nfront - 1] - cx[0]) / 4;
		n++;
	}

	// Each edge moved out from the walls; neighbouring moved edges meet at the moved corners.
	double ox[CORNER_MAX];
	double oy[CORNER_MAX];
	for (int i = 0; i < n; i++) {
		int const j = (i + 1) % n;
		int fwd, bwd;
		Point2D out;
		Garrison_Bag_Step(cx[j] - cx[i], cy[j] - cy[i], fwd, bwd, out);
		ox[i] = cx[i] + out.X;
		oy[i] = cy[i] + out.Y;
	}
	double mx[CORNER_MAX];
	double my[CORNER_MAX];
	for (int i = 0; i < n; i++) {
		int const p = (i + n - 1) % n;
		double const d1x = cx[i] - cx[p];
		double const d1y = cy[i] - cy[p];
		double const d2x = cx[(i + 1) % n] - cx[i];
		double const d2y = cy[(i + 1) % n] - cy[i];
		double const den = d1x * d2y - d1y * d2x;
		if (den == 0) {
			mx[i] = ox[i];
			my[i] = oy[i];
		} else {
			double const s = ((ox[i] - ox[p]) * d2y - (oy[i] - oy[p]) * d2x) / den;
			mx[i] = ox[p] + s * d1x;
			my[i] = oy[p] + s * d1y;
		}
	}

	for (int i = 0; i < n; i++) {
		int const j = (i + 1) % n;
		int const p = (i + n - 1) % n;
		double const dx = mx[j] - mx[i];
		double const dy = my[j] - my[i];
		int fwd, bwd, pfwd, pbwd;
		Point2D out;
		Garrison_Bag_Step(dx, dy, fwd, bwd, out);
		Garrison_Bag_Step(mx[i] - mx[p], my[i] - my[p], pfwd, pbwd, out);
		int const run = int(std::floor(std::fabs(dx) + 0.5));
		int const count = std::max(1, (run + GARRISON_BAG_PITCH - 1) / GARRISON_BAG_PITCH);
		bool const back = (i >= nfront - 1);
		for (int k = 0; k < count; k++) {
			GarrisonWallBagStruct bag;
			bag.At = Point2D(int(std::floor(mx[i] + dx * k / count + 0.5)), int(std::floor(my[i] + dy * k / count + 0.5)));
			bag.Next = fwd;
			bag.Prev = (k == 0 ? pbwd : bwd);
			bag.Frame = bag.Next | bag.Prev;
			// The right-hand corner stands beside the body, so it is drawn with the front runs.
			bag.Back = back && !(k == 0 && i == nfront - 1);
			bag.Order = int(bags.size());
			bags.push_back(bag);
		}
	}

	std::stable_sort(bags.begin(), bags.end(), [](GarrisonWallBagStruct const & a, GarrisonWallBagStruct const & b) {
		if (a.At.Y != b.At.Y) return(a.At.Y < b.At.Y);
		return(a.At.X < b.At.X);
	});
	return(bags);
}


/// <summary>
/// Fetches which segments of a type's sandbag ring one frame of its art draws, and with which
/// shape frame, parallel to Garrison_Wall_Bags. A segment along the walls is left out where that
/// frame has art in its way (GarrisonLook::Bag_Front_Blocked: a yard, forecourt, porch, fence or
/// debris field), and its neighbours end their runs there. Behind the body the ring is followed
/// from each side corner only as far as the segments have a free foot on that frame
/// (GarrisonLook::Bag_Foot_Hidden): the body hides the rest, and a ruin that has fallen away shows
/// more of the ring. Worked out once per frame of art. Mirrors frame_segments() in
/// modernization/tools/garrison_accent/accent.py.
/// </summary>
static GarrisonBagsLookStruct const & Garrison_Bags_Look(BuildingTypeClass const * type, ShapeSet const * art, int frame)
{
	static std::map<std::tuple<void const *, void const *, int>, GarrisonBagsLookStruct> _cache;

	void const * const data = art->Get_Data(frame);
	Rect const rect = art->Get_Rect(frame);
	GarrisonBagsLookStruct & entry = _cache[std::make_tuple((void const *)type, (void const *)art, frame)];
	if (entry.Data != NULL && entry.Data == data && entry.Box == rect) {
		return(entry);
	}
	entry.Data = data;
	entry.Box = rect;

	std::vector<GarrisonWallBagStruct> const & bags = Garrison_Wall_Bags(type);
	entry.Shown.assign(bags.size(), true);
	entry.Frame.resize(bags.size());
	for (size_t i = 0; i < bags.size(); i++) {
		entry.Frame[i] = bags[i].Frame;
	}
	std::vector<unsigned char> pix;
	if (!Shape_Frame_Pixels(art, frame, pix)) return(entry);
	int const ox = art->Get_Width() / 2 - rect.X;
	int const oy = art->Get_Height() / 2 - rect.Y;

	// The ring in its own order, from the left corner clockwise.
	std::vector<int> order(bags.size());
	for (int i = 0; i < int(bags.size()); i++) {
		order[i] = i;
	}
	std::sort(order.begin(), order.end(), [&bags](int a, int b) { return(bags[a].Order < bags[b].Order); });
	std::vector<GarrisonLook::RingBagStruct> ring(bags.size());
	std::vector<bool> blocked(bags.size());
	std::vector<bool> hidden(bags.size());
	for (size_t k = 0; k < order.size(); k++) {
		GarrisonWallBagStruct const & bag = bags[order[k]];
		ring[k] = GarrisonLook::RingBagStruct{ bag.Back, bag.Next, bag.Prev };
		int const x = bag.At.X + ox;
		int const y = bag.At.Y + oy;
		if (bag.Back) {
			hidden[k] = GarrisonLook::Bag_Foot_Hidden(pix.data(), rect.Width, rect.Height, x, y);
		} else {
			blocked[k] = GarrisonLook::Bag_Front_Blocked(pix.data(), rect.Width, rect.Height, x, y);
		}
	}
	std::vector<bool> shown;
	std::vector<int> shapes;
	GarrisonLook::Ring_Look(ring, blocked, hidden, shown, shapes);
	for (size_t k = 0; k < order.size(); k++) {
		entry.Shown[order[k]] = shown[k];
		entry.Frame[order[k]] = shapes[k];
	}
	return(entry);
}


// Bench aid ([Benchmark] GarrisonShow, viewdiag.h): one "[GARRISONLOOK]" line for every art frame of every
// garrisonable type with the pole foot and the sandbag segments drawn, to compare with audit.py of the design tool.
void Garrison_Look_Dump(void)
{
	for (int index = 0; index < BuildingTypes.Count(); index++) {
		BuildingTypeClass const * type = BuildingTypes[index];
		if (type == NULL || !type->CanBeOccupied) continue;
		ShapeSet const * art = (ShapeSet const *)type->Get_Image_Data();
		if (art == NULL || art->Get_Count() <= 0) continue;
		std::vector<GarrisonWallBagStruct> const & bags = Garrison_Wall_Bags(type);
		for (int frame = 0; frame < (art->Get_Count() > 2 ? 2 : 1); frame++) {
			Point2D foot(0, 0);
			bool const flag = Garrison_Flag_Base(type, art, frame, foot);
			GarrisonBagsLookStruct const & look = Garrison_Bags_Look(type, art, frame);
			DebugString("[GARRISONLOOK] type=%s image=%s snow=%d frame=%d flag=%d,%d,%d bags=%d\n", type->IniName, type->Graphic_Name(),
				Garrison_Art_Is_Snow() ? 1 : 0, frame, flag ? 1 : 0, foot.X, foot.Y, int(bags.size()));
			for (size_t i = 0; i < bags.size(); i++) {
				if (!look.Shown[i]) continue;
				DebugString("[GARRISONBAG] type=%s frame=%d at=%d,%d shape=%d back=%d\n", type->IniName, frame, bags[i].At.X, bags[i].At.Y, look.Frame[i], bags[i].Back ? 1 : 0);
			}
		}
	}
}


/// <summary>
/// Fetches the barricade slots of a structure type: where each slot stands, the order in
/// which occupants man them (the front-most first, then always the slot farthest from those
/// already manned, so a part-filled garrison spreads over the facade) and the order to draw
/// them in. Worked out once per type. Mirrors slots.layout() in tools/garbarr/slots.py.
/// </summary>
static GarrisonLayoutStruct const & Garrison_Slot_Layout(BuildingClass const * building)
{
	// The types are made anew for every scenario, so a layout is kept under what it is worked out from.
	static std::map<std::tuple<std::string, int, int, int>, GarrisonLayoutStruct> _cache;

	BuildingTypeClass const * type = building->Class;
	auto const key = std::make_tuple(std::string(type->IniName), type->Width(), type->Height(), building->Max_Occupants());
	auto found = _cache.find(key);
	if (found != _cache.end()) {
		return(found->second);
	}
	GarrisonLayoutStruct & layout = _cache[key];

	GarrisonSegStruct segs[GARRISON_BAR_MAX_SEGS];
	int const nsegs = Garrison_Wall_Segs(type, segs);

	/*
	**	Capacity of each wall, then the slots dealt one at a time to the wall with the most
	**	capacity left per slot already given to it.
	*/
	int caps[GARRISON_BAR_MAX_SEGS] = {};
	int share[GARRISON_BAR_MAX_SEGS] = {};
	int total = 0;
	for (int i = 0; i < nsegs; i++) {
		int usable = segs[i].Len - 2 * GARRISON_BAR_MARGIN;
		caps[i] = (usable >= 0) ? (usable / GARRISON_BAR_PITCH + 1) : (segs[i].Len >= 8 ? 1 : 0);
		total += caps[i];
	}
	int count = std::min(std::min(building->Max_Occupants(), total), (int)GARRISON_BAR_MAX_SLOTS);
	for (int n = 0; n < count; n++) {
		int best = -1;
		for (int i = 0; i < nsegs; i++) {
			if (share[i] >= caps[i]) continue;
			if (best < 0 || caps[i] * (share[best] + 1) > caps[best] * (share[i] + 1)) best = i;
		}
		if (best < 0) break;
		share[best]++;
	}

	GarrisonSlotStruct pts[GARRISON_BAR_MAX_SLOTS];
	int npts = 0;
	for (int i = 0; i < nsegs; i++) {
		int usable = segs[i].Len - 2 * GARRISON_BAR_MARGIN;
		for (int j = 0; j < share[i] && npts < GARRISON_BAR_MAX_SLOTS; j++) {
			int t;
			if (usable < 0) {
				t = segs[i].Len / 2;
			} else if (share[i] == 1) {
				t = GARRISON_BAR_MARGIN + usable / 2;
			} else {
				t = GARRISON_BAR_MARGIN + usable * j / (share[i] - 1);
			}
			Point2D at = Garrison_Seg_Point(segs[i], t);
			pts[npts++] = GarrisonSlotStruct{ segs[i].Face, at.X, at.Y };
		}
	}

	/*
	**	Manning order.
	*/
	bool taken[GARRISON_BAR_MAX_SLOTS] = {};
	for (int k = 0; k < npts; k++) {
		int best = -1;
		int bestgap = -1;
		for (int i = 0; i < npts; i++) {
			if (taken[i]) continue;
			int gap;
			if (k == 0) {
				gap = pts[i].Y;
			} else {
				gap = 0x7FFFFFFF;
				for (int j = 0; j < k; j++) {
					int dx = pts[i].X - layout.Slots[j].X;
					int dy = pts[i].Y - layout.Slots[j].Y;
					gap = std::min(gap, dx * dx + dy * dy);
				}
			}
			if (best < 0 || gap > bestgap) {
				best = i;
				bestgap = gap;
			}
		}
		taken[best] = true;
		layout.Slots[k] = pts[best];
	}
	layout.Count = npts;

	for (int k = 0; k < npts; k++) layout.DrawOrder[k] = k;
	std::sort(layout.DrawOrder, layout.DrawOrder + npts, [&layout](int a, int b) {
		GarrisonSlotStruct const & sa = layout.Slots[a];
		GarrisonSlotStruct const & sb = layout.Slots[b];
		if (sa.Y != sb.Y) return(sa.Y < sb.Y);
		if (sa.X != sb.X) return(sa.X < sb.X);
		return(a < b);
	});

	layout.Bounds = Rect(0, 0, 0, 0);
	for (int k = 0; k < npts; k++) {
		Rect r(layout.Slots[k].X - GARRISON_BAR_EXTENT, layout.Slots[k].Y - GARRISON_BAR_LIFT - GARRISON_BAR_EXTENT, GARRISON_BAR_EXTENT * 2, GARRISON_BAR_EXTENT * 2);
		layout.Bounds = layout.Bounds.Is_Valid() ? Union(layout.Bounds, r) : r;
	}
	return(layout);
}


static ShapeSet const * Garrison_Barricade_Shape(void)
{
	static ShapeSet const * _shape = NULL;
	static bool _loaded = false;

	if (!_loaded) {
		_loaded = true;
		CCFileClass file("GARBARR.SHP");
		if (file.Is_Available()) {
			ShapeSet const * shape = (ShapeSet const *)Load_Alloc_Data(file);
			if (shape != NULL && shape->Get_Count() >= GARRISON_BAR_FRAMES) {
				_shape = shape;
				GpuMaterial_On_Shp_Retrieved("GARBARR.SHP", shape);
			}
		}
	}
	return(_shape);
}


static bool Shape_Frame_Pixels(ShapeSet const * shape, int frame, std::vector<unsigned char> & out);
static int Garrison_Ramp_Index(int bright);
static void Garrison_Luma_Table(PaletteClass const & palette, int lum[256], int sat[256]);
static unsigned Garrison_Palette_Key(PaletteClass const & palette);


/// <summary>
/// Fetches the window barricades with their plate metal in the house ramp, for art drawn through
/// the given palette (the house remap ramp of the palette is ignored). The plates keep their own
/// shading; the sandbags, slit and occupant keep their colours. NULL when the art is missing.
/// Mirrors bar_plate() in modernization/tools/garrison_accent/accent.py.
/// </summary>
static ShapeSet const * Garrison_Barricade_House_Shape(PaletteClass const & palette)
{
	enum {
		PLATE_SAT = 8,			// A pixel this grey ...
		PLATE_LIGHT = 60,		// ... and at least this bright is plate metal.
		PLATE_DARK = 60,		// Plate luma PLATE_DARK..PLATE_BRIGHT spans ramp brightness 51..243.
		PLATE_BRIGHT = 180
	};
	static std::map<unsigned, ShapeSet const *> _cache;

	ShapeSet const * plain = Garrison_Barricade_Shape();
	if (plain == NULL) return(NULL);
	unsigned const key = Garrison_Palette_Key(palette);
	auto found = _cache.find(key);
	if (found != _cache.end()) return(found->second);
	_cache[key] = NULL;

	CCFileClass file("GARBARR.SHP");
	if (!file.Is_Available()) return(NULL);
	ShapeSet * shape = (ShapeSet *)Load_Alloc_Data(file);
	if (shape == NULL || shape->Get_Count() != plain->Get_Count()) return(NULL);

	int lum[256];
	int sat[256];
	Garrison_Luma_Table(palette, lum, sat);
	unsigned char map[256];
	for (int i = 0; i < 256; i++) {
		map[i] = (unsigned char)i;
		if (i == 0 || (i >= 16 && i <= 31) || sat[i] > PLATE_SAT || lum[i] < PLATE_LIGHT) continue;
		int const t = std::clamp((lum[i] - PLATE_DARK) * 256 / (PLATE_BRIGHT - PLATE_DARK), 0, 256);
		map[i] = (unsigned char)Garrison_Ramp_Index(51 + t * 192 / 256);
	}

	// Only colour bytes change, so an RLE frame keeps its layout.
	for (int frame = 0; frame < shape->Get_Count(); frame++) {
		Rect const rect = shape->Get_Rect(frame);
		unsigned char * data = (unsigned char *)shape->Get_Data(frame);
		if (data == NULL || rect.Width <= 0 || rect.Height <= 0) continue;
		if (!shape->Is_RLE_Compressed(frame)) {
			for (int k = 0; k < rect.Width * rect.Height; k++) data[k] = map[data[k]];
			continue;
		}
		unsigned char * line = data;
		for (int row = 0; row < rect.Height; row++) {
			int const length = line[0] | (line[1] << 8);
			if (length < 2) break;
			unsigned char * p = line + 2;
			unsigned char * end = line + length;
			while (p < end) {
				if (*p == 0) {
					p += 2;
				} else {
					*p = map[*p];
					p++;
				}
			}
			line = end;
		}
	}
	GpuMaterial_On_Shp_Retrieved("GARBARR.SHP", shape);
	_cache[key] = shape;
	return(shape);
}


/// <summary>
/// Is the structure showing its damaged art (as Draw_It picks it)?
/// </summary>
static bool Garrison_Damaged_Look(BuildingClass const * building)
{
	ShapeSet const * art = (ShapeSet const *)building->Get_Image_Data();
	if (art == NULL || art->Get_Count() <= 0) return(false);
	bool damaged = false;
	Garrison_Flag_Art_Frame(building, art, damaged);
	return(damaged);
}


/// <summary>
/// Fetches the spot the garrison occupant in the given cargo slot fires from: the firing slit
/// of the barricade it mans. Integer maths on type data only (no art), so it is safe to use
/// for the projectile's launch point on every peer.
/// </summary>
/// <returns>false when the type has no barricade slots.</returns>
static bool Garrison_Muzzle_Coord(BuildingClass const * building, int slot, Coord & coord)
{
	if (building->Class == NULL || !building->Class->CanBeOccupied) return(false);
	GarrisonLayoutStruct const & layout = Garrison_Slot_Layout(building);
	if (layout.Count <= 0) return(false);

	GarrisonSlotStruct const & spot = layout.Slots[slot % layout.Count];

	/*
	**	Screen offset to ground leptons: x = (X - Y) * 24 / 256, y = (X + Y) * 12 / 256.
	*/
	int lx = (spot.X * 16 + spot.Y * 32) / 3;
	int ly = (spot.Y * 32 - spot.X * 16) / 3;
	coord = building->Render_Coord();
	coord.X += lx;
	coord.Y += ly;
	coord.Z += GARRISON_BAR_SLIT * LEVEL_LEPTON_H / LEVEL_PIXEL_H_1;
	return(true);
}


/// <summary>
/// Fetches the screen rectangle (tactical-relative, like Get_Render_Rect) the structure's
/// window barricades cover, whether or not it is currently garrisoned.
/// </summary>
static Rect Garrison_Barricade_Rect(BuildingClass const * building)
{
	if (TacticalMap == NULL || building->Class == NULL || !building->Class->CanBeOccupied) return(Rect(0, 0, 0, 0));
	GarrisonLayoutStruct const & layout = Garrison_Slot_Layout(building);
	if (layout.Count <= 0) return(Rect(0, 0, 0, 0));
	Point2D tac(TacticalMap->TacPixelX, TacticalMap->TacPixelY);
	Point2D base = TacticalMap->Coord_To_Pixel_Absolute(building->Render_Coord()) - tac;
	return(layout.Bounds + base);
}


/// <summary>
/// Draws the window barricades of a garrisoned structure (see the block comment above).
/// Takes the structure's draw point; drawn into the cached background.
/// </summary>
static void Draw_Garrison_Barricades(BuildingClass const * building, Point2D const & point, Rect const & cliprect)
{
	if (LogicalSurface == NULL || TacticalMap == NULL || building->Class == NULL) return;

	HouseClass const * house = Garrison_Look_House(building);
	if (house == NULL || house->Scheme < 0 || house->Scheme >= ColorSchemes.Count()) return;
	ColorScheme * scheme = ColorSchemes[house->Scheme];
	ShapeSet const * shape = Garrison_Barricade_Shape();
	if (scheme == NULL || shape == NULL) return;

	GarrisonLayoutStruct const & layout = Garrison_Slot_Layout(building);
	if (layout.Count <= 0) return;

	// Civilian structures use the terrain palette; the barricades take the unit palette remap.
	CellClass * cell = building->Get_Cell_Ptr();
	int r_tint, g_tint, b_tint;
	cell->Display_Tint(r_tint, g_tint, b_tint);
	LightConvertClass * convert = scheme->Converter_For_Tint(r_tint, g_tint, b_tint);
	if (convert == NULL) return;
	ShapeSet const * painted = Garrison_Barricade_House_Shape(convert->Get_Art_Palette());
	if (painted != NULL) shape = painted;

	int manned = building->Cargo.How_Many();
	int damaged = Garrison_Damaged_Look(building) ? 2 : 0;
	int brightness = building->Apparent_Brightness(cell->Display_Object_Brightness());

	for (int d = 0; d < layout.Count; d++) {
		int k = layout.DrawOrder[d];
		GarrisonSlotStruct const & slot = layout.Slots[k];
		int frame = (k & 1) * GARRISON_BAR_VARIANT + slot.Face * 4 + damaged + (k < manned ? 1 : 0);
		Draw_Shape(*LogicalSurface, *convert, shape, frame, point + Point2D(slot.X, slot.Y - GARRISON_BAR_LIFT), cliprect,
			ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA), NULL, 0, ZGRAD_90DEG, brightness);
	}
}


//----------------------------------------------------------------------------------------------
// Garrison house colour on the roof (render only).
//
// While a non-neutral house holds a civilian structure, its roof carries the house colour the way
// Red Alert 2 shows it: the parapet as one continuous band round the roof outline, and the rooftop
// fixtures (huts, tanks) as solid blocks. The walls keep their own colours. Every painted pixel
// takes the house ramp entry for the art's own luma, so the art's shading stays. The outlines are
// designed per art frame in GarrisonRoofs; pitched roofs and glass modules carry a fixture along
// the top few rows of their silhouette (ridge and eaves). A frame without a row (most ruins) has no
// accent, and the barricades and the flag carry the colour there. The table and the
// mask rules are the twins of ROOFS and roof_mask() in modernization/tools/garrison_accent/accent.py,
// which also writes the table ("accent.py emit").
//----------------------------------------------------------------------------------------------
struct GarrisonRoofStruct
{
	char const * Image;		// The type's art name.
	char Theater;			// 'T' temperate or 'A' snow art only; 0 both.
	int Frame;				// Art frame: 0 normal, 1 damaged.
	bool Fixture;			// A filled fixture rather than a parapet outline.
	char const * Points;	// "x,y ..." in pixels from the draw point; "x,y!" leaves the edge from that point unpainted.
};

static GarrisonRoofStruct const GarrisonRoofs[] = {
	{ "ABAN01", 0, 0, true, "-122,35 -86,18 -86,23 -122,40" },
	{ "ABAN01", 0, 0, true, "-85,-9 -42,-30 -29,-30 -28,-29 -25,-29 -23,-28 -19,-24 -18,-24 -12,-19 -12,-14 -18,-19 -19,-19 -23,-23 -25,-24 -28,-24 -29,-25 -42,-25 -85,-4" },
	{ "ABAN02", 0, 0, true, "-41,-7 -34,-13 -33,-15 -31,-17 -30,-17 -26,-21 -25,-21 -23,-23 -17,-24 -17,-19 -23,-18 -25,-16 -26,-16 -30,-12 -31,-12 -33,-10 -34,-8 -41,-2" },
	{ "ABAN02", 0, 0, true, "76,18 108,34 111,34 111,39 108,39 76,23" },
	{ "ABAN04", 0, 0, false, "-31,-37 -14,-44 -13,-48 2,-55 21,-43 41,-33 55,-27 67,-21 35,-6" },
	{ "ABAN05", 0, 0, true, "-40,-7 -29,-16 -28,-16 -25,-19 -24,-19 -23,-22 -21,-26 -19,-26 -18,-25 -16,-26 -10,-26 9,-17 9,-12 -10,-21 -16,-21 -18,-20 -19,-21 -21,-21 -23,-17 -24,-14 -25,-14 -28,-11 -29,-11 -40,-2" },
	{ "ABAN05", 0, 0, true, "19,-11 36,-3 36,2 19,-6" },
	{ "ABAN06", 0, 0, true, "-31,-15 -27,-17 -26,-22 -25,-23 -23,-23 -21,-26 -14,-27 -13,-26 -6,-25 19,-38 22,-38 24,-36 28,-29 36,-19 36,-14 28,-24 24,-31 22,-33 19,-33 -6,-20 -13,-21 -14,-22 -21,-21 -23,-18 -25,-18 -26,-17 -27,-12 -31,-10" },
	{ "ABAN07", 0, 0, true, "-41,4 -37,1 -34,-5 -31,-15 -24,-27 -15,-22 -9,-26 -8,-28 -3,-49 -2,-49 3,-27 8,-24 9,-21 18,-27 21,-25 29,-6 33,2 37,7 40,19 40,24 37,12 33,7 29,-1 21,-20 18,-22 9,-16 8,-19 3,-22 -2,-44 -3,-44 -8,-23 -9,-21 -15,-17 -24,-22 -31,-10 -34,0 -37,6 -41,9" },
	{ "ABAN08", 0, 0, false, "-44,-25 -1,-46 43,-24 0,-3" },
	{ "ABAN09", 0, 0, true, "-41,7 -38,4 -35,-2 -31,-8 -25,-19 -23,-20 18,1 22,2 25,5 26,5 29,8 31,8 31,13 29,13 26,10 25,10 22,7 18,6 -23,-15 -25,-14 -31,-3 -35,3 -38,9 -41,12" },
	{ "ABAN10", 0, 0, false, "-25,-22 2,-35 29,-22 2,-9" },
	{ "ABAN11", 0, 0, false, "-30,-3 -8,-14 22,1 0,12" },
	{ "ABAN12", 0, 0, true, "-31,-5 -28,-5 -24,-7 -22,-9 -14,-13 -12,-13 -10,-22 -8,-23 -5,-23 -3,-20 -2,-21 2,-20 9,-24 11,-24 14,-22 20,-13 22,-9 26,-5 26,0 22,-4 20,-8 14,-17 11,-19 9,-19 2,-15 -2,-16 -3,-15 -5,-18 -8,-18 -10,-17 -12,-8 -14,-8 -22,-4 -24,-2 -28,0 -31,0" },
	{ "ABAN13", 0, 0, true, "-23,-5 -14,-17 -13,-18 -10,-18 19,-4 19,1 -10,-13 -13,-13 -14,-12 -23,0" },
	{ "ABAN14", 0, 0, false, "-18,-2 -2,-10 19,0 3,8" },
	{ "ABAN15", 0, 0, true, "-23,-5 -17,-13 -12,-19 3,-11 8,-10 19,-5 19,0 8,-5 3,-6 -12,-14 -17,-8 -23,0" },
	{ "CA0002", 0, 0, true, "-36,11 -33,9 -32,9 -30,7 -29,7 -27,5 -26,5 -22,2 7,2 9,0 13,0 15,2 32,2 34,9 36,11 36,16 34,14 32,7 15,7 13,5 9,5 7,7 -22,7 -26,10 -27,10 -29,12 -30,12 -32,14 -33,14 -36,16" },
	{ "CA0003", 'T', 0, true, "-37,11 -35,11 -33,9 -32,9 -30,7 -29,7 -27,5 -26,5 -22,2 22,2 25,5 26,5 34,11 36,11 36,16 34,16 26,10 25,10 22,7 -22,7 -26,10 -27,10 -29,12 -30,12 -32,14 -33,14 -35,16 -37,16" },
	{ "CA0003", 'A', 0, true, "-37,11 -35,11 -27,5 -26,5 -23,2 7,2 9,0 13,0 15,2 32,2 34,9 36,11 36,16 34,14 32,7 15,7 13,5 9,5 7,7 -23,7 -26,10 -27,10 -35,16 -37,16" },
	{ "CA0004", 0, 0, false, "-42,7 -10,-9 13,2 -19,18" },
	{ "CA0005", 0, 0, false, "-42,8 -5,-11 13,-2 -24,17" },
	{ "CA0006", 0, 0, false, "-46,11 -3,-10 17,0 -26,21" },
	{ "CA0008", 0, 0, false, "-57,27 2,-2 9,-3 18,5 18,11 -4,25 -36,40 -60,31" },
	{ "CA0010", 'T', 0, true, "-49,8 -40,0 -26,-7 -23,-7 -14,-2 -12,-5 -7,-7 -7,-2 -12,0 -14,3 -23,-2 -26,-2 -40,5 -49,13" },
	{ "CA0010", 'T', 0, true, "1,-12 5,-9 9,-7 12,-7 15,-4 19,-2 22,-2 25,1 29,3 32,3 35,6 39,8 42,8 48,13 48,18 42,13 39,13 35,11 32,8 29,8 25,6 22,3 19,3 15,1 12,-2 9,-2 5,-4 1,-7" },
	{ "CA0010", 'A', 0, true, "-49,8 -40,0 -26,-7 -23,-7 -14,-2 -10,-6 -7,-7 -7,-2 -10,-1 -14,3 -23,-2 -26,-2 -40,5 -49,13" },
	{ "CA0010", 'A', 0, true, "1,-12 5,-9 9,-7 12,-7 15,-4 19,-2 22,-2 25,1 29,3 32,3 35,6 39,8 42,8 48,13 48,18 42,13 39,13 35,11 32,8 29,8 25,6 22,3 19,3 15,1 12,-2 9,-2 5,-4 1,-7" },
	{ "CA0015", 0, 0, false, "-22,-7 -1,-17 21,-6 0,4" },
	{ "CA0016", 0, 0, false, "-22,-31 -1,-41 21,-30 0,-20" },
	{ "CAHOSP", 'T', 0, false, "-79,30 -57,19! -5,24 5,29 5,30 -29,47 -46,48 -78,32" },
	{ "CAHOSP", 'T', 0, false, "-48,-4 -25,-15 -8,-7 11,-16 21,-8 25,12 14,18! -30,18 -48,9" },
	{ "CAHOSP", 'A', 0, false, "-79,30 -57,19! -7,23 5,30 -5,36 -30,47 -46,48 -71,36" },
	{ "CAHOSP", 'A', 0, false, "-48,-4 -25,-15 -8,-7 11,-16 21,-8 25,12 14,18! -30,18 -48,9" },
	{ "CAHOSP", 0, 1, false, "-42,-5! -34,-9! -19,-10! -8,-7 11,-16 21,-8 25,12 14,18! -30,18! -42,12!" },
	{ "CITY01", 0, 0, false, "-31,-43 0,-58 67,-25 36,-10" },
	{ "CITY01", 0, 0, true, "-15,-52 -2,-59 8,-54 8,-50 -6,-43 -15,-47" },
	{ "CITY01", 0, 1, false, "-31,-41 0,-56 67,-23 36,-8" },
	{ "CITY02", 0, 0, false, "-58,-29 -35,-17 -6,-31! -3,-56" },
	{ "CITY02", 0, 0, true, "-30,-55 -21,-62 -10,-59 -10,-52 -26,-47 -30,-49" },
	{ "CITY03", 0, 0, false, "-40,-51 -10,-66 59,-32 29,-17" },
	{ "CITY04", 0, 0, false, "-22,-75 -10,-81 21,-66 9,-60" },
	{ "CITY05", 0, 0, false, "-20,-77 0,-87 37,-68 17,-58" },
	{ "CITY07", 0, 0, false, "-44,-40 -17,-53 61,-14 34,-1" },
	{ "CITY08", 0, 0, true, "-27,1 17,1 18,-21 22,-23 23,-23 25,-21 25,-16 23,-18 22,-18 18,-16 17,6 -27,6" },
	{ "CITY09", 0, 0, false, "-27,-22 1,-35 29,-22 0,-8" },
	{ "CITY10", 0, 0, false, "-43,-25 0,-47 46,-24 2,-2" },
	{ "CITY11", 0, 0, false, "11,-45! 9,-42! 5,-39! -3,-37 -11,-36 -19,-37 -27,-39 -31,-42 -33,-45 -31,-48 -27,-51 -19,-53 -11,-54 -3,-53 5,-51! 9,-48!" },
	{ "CITY11", 0, 0, false, "46,-47 44,-43 40,-40 34,-38 26,-37 18,-38 12,-40 8,-43! 6,-47! 8,-51! 12,-54 18,-56 26,-57 34,-56 40,-54 44,-51" },
	{ "CITY12", 0, 0, false, "20,-60 18,-57 14,-54 7,-52 -1,-51 -9,-52 -16,-54 -20,-57 -22,-60 -20,-63 -16,-66 -9,-68 -1,-69 7,-68 14,-66 18,-63" },
	{ "CITY13", 0, 0, false, "20,-61 18,-58 14,-55 8,-54 0,-53 -8,-54 -14,-55 -18,-58 -20,-61 -18,-64 -14,-67 -8,-68 0,-69 8,-68 14,-67 18,-64" },
	{ "CITY13", 0, 0, false, "-8,-46! -9,-44! -12,-42! -16,-40! -21,-40! -26,-40 -30,-42 -33,-44 -34,-46 -33,-48 -30,-50 -26,-52 -21,-52! -16,-52! -12,-50! -9,-48!" },
	{ "CITY14", 0, 0, false, "21,-58 19,-54 15,-50 8,-48 0,-47 -8,-48 -15,-50 -19,-54 -21,-58 -19,-62 -15,-66 -8,-68 0,-69 8,-68 15,-66 19,-62" },
	{ "CITY15", 0, 0, false, "-45,-6 -4,-26 66,9 25,29" },
	{ "CITY16", 0, 0, false, "-34,-51 -7,-64 75,-23 48,-10" },
	{ "CITY17", 0, 0, false, "-15,-79 60,-79 60,-43 -15,-43" },
	{ "CITY17", 0, 0, false, "-72,-14 -37,-32! -21,-25! -21,11" },
	{ "CITY17", 0, 0, true, "-13,-83 1,-83 1,-69 -13,-69" },
	{ "CITY18", 0, 0, false, "-99,-12 -63,6 -36,-8 -23,1 56,-38 -20,-63 -78,-34 -78,-23" },
	{ "CITY18", 0, 0, true, "-2,-38 2,-41 10,-41 14,-38 14,-27 -2,-27" },
	{ "CITY19", 0, 0, false, "-39,10 -3,-8 1,-8 41,12 41,15 26,24 23,24! -28,16" },
	{ "CITY22", 0, 0, true, "-36,4 -32,-1 -29,-11 -23,-23 -11,-17 -10,-21 -6,-23 -1,-46 0,-46 2,-36 5,-24 6,-22 9,-21 10,-18 11,-18 22,-23 26,-16 31,-3 36,5 36,10 31,2 26,-11 22,-18 11,-13 10,-13 9,-16 6,-17 5,-19 2,-31 0,-41 -1,-41 -6,-18 -10,-16 -11,-12 -23,-18 -29,-6 -32,4 -36,9" },
};

enum {
	GARRISON_ROOF_MIX = 128,		// Band brightness: own luma and its edge's median luma mixed, own share of 256.
	GARRISON_ROOF_GAIN = 420,		// Band ramp brightness = luma * gain / 256.
	GARRISON_FIXTURE_GAIN = 360,
	GARRISON_ROOF_MAX_POINTS = 40,
	GARRISON_REMAP_FIRST = 16,
	GARRISON_REMAP_LAST = 31
};

static float const GARRISON_ROOF_BAND_IN = 1.6f;	// The band reaches this far inside the outline ...
static float const GARRISON_ROOF_BAND_OUT = 2.2f;	// ... and this far below a front edge (the parapet's face).


/// <summary>
/// Fetches the house ramp index (16 brightest .. 31 darkest) for a brightness 0..255.
/// </summary>
static int Garrison_Ramp_Index(int bright)
{
	bright = std::clamp(bright, 0, 255);
	return(GARRISON_REMAP_FIRST + std::clamp((255 - bright) * 15 / 255, 0, 15));
}


/// <summary>
/// Fills the luma and saturation (0..255) of every palette entry, scaled so the brightest entry
/// outside the remap ramp is 255.
/// </summary>
static void Garrison_Luma_Table(PaletteClass const & palette, int lum[256], int sat[256])
{
	int top = 1;
	for (int i = 1; i < 256; i++) {
		if (i >= GARRISON_REMAP_FIRST && i <= GARRISON_REMAP_LAST) continue;
		top = std::max({ top, (int)palette[i].Get_Red(), (int)palette[i].Get_Green(), (int)palette[i].Get_Blue() });
	}
	for (int i = 0; i < 256; i++) {
		int const r = palette[i].Get_Red() * 255 / top;
		int const g = palette[i].Get_Green() * 255 / top;
		int const b = palette[i].Get_Blue() * 255 / top;
		lum[i] = (r * 77 + g * 150 + b * 29) >> 8;
		int const hi = std::max({ r, g, b });
		int const lo = std::min({ r, g, b });
		sat[i] = (hi == 0) ? 0 : (hi - lo) * 255 / hi;
	}
}


/// <summary>
/// Fetches a checksum of the palette outside its remap ramp: houses drawing the same art share it.
/// </summary>
static unsigned Garrison_Palette_Key(PaletteClass const & palette)
{
	unsigned sum = 0;
	for (int i = 0; i < 256; i++) {
		if (i >= GARRISON_REMAP_FIRST && i <= GARRISON_REMAP_LAST) continue;
		sum = sum * 31 + (unsigned(palette[i].Get_Red()) << 16 | unsigned(palette[i].Get_Green()) << 8 | unsigned(palette[i].Get_Blue()));
	}
	return(sum);
}


static bool Shape_Frame_Pixels(ShapeSet const * shape, int frame, std::vector<unsigned char> & out)
{
	Rect rect = shape->Get_Rect(frame);
	unsigned char const * data = (unsigned char const *)shape->Get_Data(frame);
	if (data == NULL || rect.Width <= 0 || rect.Height <= 0) return(false);
	out.assign(size_t(rect.Width) * rect.Height, 0);

	if (!shape->Is_RLE_Compressed(frame)) {
		std::memcpy(out.data(), data, out.size());
		return(true);
	}

	unsigned char const * line = data;
	for (int row = 0; row < rect.Height; row++) {
		int length = line[0] | (line[1] << 8);
		if (length < 2) return(false);
		unsigned char const * p = line + 2;
		unsigned char const * end = line + length;
		int x = 0;
		while (p < end && x < rect.Width) {
			unsigned char value = *p++;
			if (value == 0) {
				if (p >= end) break;
				x += *p++;
			} else {
				out[size_t(row) * rect.Width + x++] = value;
			}
		}
		line = end;
	}
	return(true);
}


/// <summary>
/// Builds a shape of one uncompressed frame in the ShapeSet file layout: an 8-byte header, one 24-byte frame record
/// (rectangle, flags, size, colour, data offset at byte 20), then the pixels. The caller keeps it for the session.
/// </summary>
static ShapeSet const * One_Frame_Shape(int canvas_w, int canvas_h, Rect const & rect, std::vector<unsigned char> const & pixels)
{
	static_assert(sizeof(ShapeSet) == 8, "ShapeSet header layout");
	size_t const header = 8 + 24;
	unsigned char * memory = new unsigned char[header + pixels.size()]();
	short * head = reinterpret_cast<short *>(memory);
	head[0] = 0;
	head[1] = short(canvas_w);
	head[2] = short(canvas_h);
	head[3] = 1;
	short * record = reinterpret_cast<short *>(memory + 8);
	record[0] = short(rect.X);
	record[1] = short(rect.Y);
	record[2] = short(rect.Width);
	record[3] = short(rect.Height);
	record[4] = 0x01;		// transparent pixels, not RLE
	record[5] = short(std::min<size_t>(pixels.size(), 0x7FFF));
	int const offset = int(header);
	std::memcpy(memory + 8 + 20, &offset, sizeof(offset));
	std::memcpy(memory + header, pixels.data(), pixels.size());
	return(reinterpret_cast<ShapeSet const *>(memory));
}


static bool Garrison_Roof_Inside(float const * px, float const * py, int n, float x, float y)
{
	bool in = false;
	for (int i = 0; i < n; i++) {
		int const j = (i + 1) % n;
		if ((py[i] > y) != (py[j] > y)) {
			float const xc = px[i] + (y - py[i]) * (px[j] - px[i]) / (py[j] - py[i]);
			if (x < xc) in = !in;
		}
	}
	return(in);
}


static float Garrison_Segment_Distance(float x, float y, float ax, float ay, float bx, float by)
{
	float const dx = bx - ax;
	float const dy = by - ay;
	float const ll = dx * dx + dy * dy;
	float const t = (ll == 0.0f) ? 0.0f : std::clamp(((x - ax) * dx + (y - ay) * dy) / ll, 0.0f, 1.0f);
	return(std::hypot(x - (ax + t * dx), y - (ay + t * dy)));
}


/// <summary>
/// Fetches the roof accent of one art frame of a type (see the block comment above): a one-frame
/// shape on the art's canvas holding the painted pixels as house ramp indices, or NULL when the
/// type and frame have no roof design or nothing of it is drawn. The palette is the one the art is
/// drawn with. The result lives for the whole session.
/// </summary>
static bool Garrison_Roof_Applies(GarrisonRoofStruct const & roof, char const * image, int frame)
{
	if (roof.Frame != frame || stricmp(roof.Image, image) != 0) return(false);
	return(roof.Theater == 0 || (roof.Theater == 'A') == Garrison_Art_Is_Snow());
}


static ShapeSet const * Garrison_Roof_Shape(char const * image, ShapeSet const * art, int frame, PaletteClass const & palette, bool garrisoned)
{
	struct CacheKey
	{
		void const * Art = NULL;
		int Theater = 0;
		int Frame = 0;
		int FrameCount = 0;
		int CanvasW = 0;
		int CanvasH = 0;
		unsigned PaletteKey = 0;
		std::uint64_t ImageHash = 0;

		bool operator<(CacheKey const & other) const
		{
			return(std::tie(Art, Theater, Frame, FrameCount, CanvasW, CanvasH, PaletteKey, ImageHash)
				< std::tie(other.Art, other.Theater, other.Frame, other.FrameCount, other.CanvasW, other.CanvasH, other.PaletteKey, other.ImageHash));
		}
	};
	struct EntryStruct
	{
		bool Built = false;
		void const * Data = NULL;
		int X = 0, Y = 0, W = 0, H = 0;
		std::uint64_t LastUse = 0;
		ShapeSet const * Shape = NULL;
	};
	struct RetiredShape
	{
		std::uint64_t RetireTick = 0;
		ShapeSet const * Shape = NULL;
	};
	static constexpr size_t MAX_CACHE_ENTRIES = 512;
	static std::map<CacheKey, EntryStruct> _cache;
	static std::vector<RetiredShape> _retired;
	static int _last_theater = static_cast<int>(THEATER_NONE);
	static int _last_frame = -1;
	static std::uint64_t _frame_ticks = 0;
	static std::uint64_t _use_seq = 0;

	if (image == NULL || art == NULL || frame < 0 || frame >= art->Get_Count()) return(NULL);
	bool designed = false;
	bool designed_any = false;
	for (GarrisonRoofStruct const & roof : GarrisonRoofs) {
		if (stricmp(roof.Image, image) == 0 && (roof.Theater == 0 || (roof.Theater == 'A') == Garrison_Art_Is_Snow())) {
			designed_any = true;
		}
		if (Garrison_Roof_Applies(roof, image, frame)) designed = true;
	}
	// The outline band is a sign of occupants; a captured tech structure without a roof design has its flag alone.
	if (!designed && (designed_any || !garrisoned)) return(NULL);

	int const cur_theater = (Scen != NULL) ? static_cast<int>(Scen->Theater) : static_cast<int>(THEATER_NONE);
	int const cur_frame = static_cast<int>(Frame);
	if (cur_frame != _last_frame) {
		_last_frame = cur_frame;
		++_frame_ticks;
	}
	if (cur_theater != _last_theater) {
		// Theater change occurs between scenarios after GPU frame flush: retire stale cache cleanly.
		for (auto const & kv : _cache) {
			if (kv.second.Shape != NULL) {
				_retired.push_back(RetiredShape{ _frame_ticks, kv.second.Shape });
			}
		}
		_cache.clear();
		for (RetiredShape const & r : _retired) {
			delete[] reinterpret_cast<unsigned char const *>(r.Shape);
		}
		_retired.clear();
		_last_theater = cur_theater;
	} else if (!_retired.empty()) {
		// Drain retired masks only after several frames have elapsed so GPU draw passes are done with them.
		auto it = _retired.begin();
		while (it != _retired.end()) {
			if (_frame_ticks >= it->RetireTick + 4u) {
				delete[] reinterpret_cast<unsigned char const *>(it->Shape);
				it = _retired.erase(it);
			} else {
				++it;
			}
		}
	}

	std::uint64_t img_hash = 14695981039346656037ull;
	for (char const * p = image; *p != '\0'; ++p) {
		unsigned char const c = static_cast<unsigned char>(std::toupper(static_cast<unsigned char>(*p)));
		img_hash ^= static_cast<std::uint64_t>(c);
		img_hash *= 1099511628211ull;
	}

	void const * data = art->Get_Data(frame);
	Rect const rect = art->Get_Rect(frame);
	CacheKey const key{
		static_cast<void const *>(art),
		cur_theater,
		frame,
		art->Get_Count(),
		art->Get_Width(),
		art->Get_Height(),
		Garrison_Palette_Key(palette),
		img_hash
	};

	auto found = _cache.find(key);
	if (found != _cache.end() && found->second.Built && found->second.Data == data
		&& found->second.X == rect.X && found->second.Y == rect.Y
		&& found->second.W == rect.Width && found->second.H == rect.Height) {
		found->second.LastUse = ++_use_seq;
		return(found->second.Shape);
	}
	if (found != _cache.end() && found->second.Shape != NULL) {
		_retired.push_back(RetiredShape{ _frame_ticks, found->second.Shape });
		found->second.Shape = NULL;
	}
	if (found == _cache.end() && _cache.size() >= MAX_CACHE_ENTRIES) {
		auto victim = _cache.begin();
		for (auto it = _cache.begin(); it != _cache.end(); ++it) {
			if (it->second.LastUse < victim->second.LastUse) {
				victim = it;
			}
		}
		if (victim->second.Shape != NULL) {
			_retired.push_back(RetiredShape{ _frame_ticks, victim->second.Shape });
		}
		_cache.erase(victim);
	}
	EntryStruct & entry = _cache[key];
	entry = EntryStruct{ true, data, rect.X, rect.Y, rect.Width, rect.Height, ++_use_seq, NULL };

	std::vector<unsigned char> pix;
	if (!Shape_Frame_Pixels(art, frame, pix)) return(NULL);
	int const w = rect.Width;
	int const h = rect.Height;
	int const ox = rect.X - art->Get_Width() / 2;
	int const oy = rect.Y - art->Get_Height() / 2;

	int lum[256];
	int sat[256];
	Garrison_Luma_Table(palette, lum, sat);

	std::vector<unsigned char> out(pix.size(), 0);
	bool any = false;
	if (!designed) {
		// Procedural upper-roofline / parapet silhouette accent for buildings without a static GarrisonRoofs[] entry (e.g. TK*, P*).
		std::vector<int> top_y(static_cast<size_t>(w), -1);
		int min_y = h;
		int max_y = -1;
		for (int x = 0; x < w; ++x) {
			for (int y = 0; y < h; ++y) {
				if (pix[static_cast<size_t>(y) * w + x] != 0) {
					top_y[static_cast<size_t>(x)] = y;
					min_y = std::min(min_y, y);
					break;
				}
			}
			for (int y = h - 1; y >= 0; --y) {
				if (pix[static_cast<size_t>(y) * w + x] != 0) {
					max_y = std::max(max_y, y);
					break;
				}
			}
		}
		if (max_y - min_y >= 6) {
			int const y_cutoff = min_y + std::max(10, ((max_y - min_y) * 55) / 100);
			std::vector<int> band_lums;
			std::vector<size_t> band_idx;
			band_lums.reserve(static_cast<size_t>(w) * 3u);
			band_idx.reserve(static_cast<size_t>(w) * 3u);
			for (int x = 0; x < w; ++x) {
				int const ty = top_y[static_cast<size_t>(x)];
				if (ty < 0 || ty > y_cutoff || ty + 1 >= h || pix[static_cast<size_t>(ty + 1) * w + x] == 0) {
					continue;
				}
				// Skip isolated 1px spires/antennas whose immediate neighbors sit much lower.
				int const ly = (x > 0) ? top_y[static_cast<size_t>(x - 1)] : -1;
				int const ry = (x + 1 < w) ? top_y[static_cast<size_t>(x + 1)] : -1;
				bool const has_neighbor = (ly >= 0 && std::abs(ly - ty) <= 4) || (ry >= 0 && std::abs(ry - ty) <= 4);
				if (!has_neighbor) {
					continue;
				}
				for (int dy = 0; dy < 3 && ty + dy < h; ++dy) {
					size_t const k = static_cast<size_t>(ty + dy) * w + x;
					unsigned char const v = pix[k];
					if (v == 0) break;
					band_idx.push_back(k);
					band_lums.push_back(lum[v]);
				}
			}
			if (!band_lums.empty()) {
				std::sort(band_lums.begin(), band_lums.end());
				int const median_lum = band_lums[band_lums.size() / 2];
				for (size_t const k : band_idx) {
					int const b = (lum[pix[k]] * GARRISON_ROOF_MIX + median_lum * (256 - GARRISON_ROOF_MIX)) / 256;
					out[k] = static_cast<unsigned char>(Garrison_Ramp_Index(b * GARRISON_ROOF_GAIN / 256));
					any = true;
				}
			}
		}
		if (!any) return(NULL);
		entry.Shape = One_Frame_Shape(art->Get_Width(), art->Get_Height(), Rect(rect.X, rect.Y, w, h), out);
		return(entry.Shape);
	}
	for (GarrisonRoofStruct const & roof : GarrisonRoofs) {
		if (!Garrison_Roof_Applies(roof, image, frame)) continue;

		float px[GARRISON_ROOF_MAX_POINTS];
		float py[GARRISON_ROOF_MAX_POINTS];
		bool painted[GARRISON_ROOF_MAX_POINTS];
		int n = 0;
		for (char const * s = roof.Points; *s != '\0' && n < GARRISON_ROOF_MAX_POINTS;) {
			char * next = NULL;
			long const x = std::strtol(s, &next, 10);
			if (next == s || *next != ',') break;
			s = next + 1;
			long const y = std::strtol(s, &next, 10);
			if (next == s) break;
			s = next;
			px[n] = (float)x;
			py[n] = (float)y;
			painted[n] = true;
			if (*s == '!') {
				painted[n] = false;
				s++;
			}
			n++;
			while (*s == ' ') s++;
		}
		if (n < 3) continue;

		int left = INT_MAX, right = INT_MIN, top = INT_MAX, bottom = INT_MIN;
		for (int i = 0; i < n; i++) {
			left = std::min(left, (int)px[i]);
			right = std::max(right, (int)px[i]);
			top = std::min(top, (int)py[i]);
			bottom = std::max(bottom, (int)py[i]);
		}

		if (roof.Fixture) {
			for (int y = std::max(0, top - oy); y < std::min(h, bottom - oy + 1); y++) {
				for (int x = std::max(0, left - ox); x < std::min(w, right - ox + 1); x++) {
					int const v = pix[size_t(y) * w + x];
					if (v == 0 || !Garrison_Roof_Inside(px, py, n, (float)(x + ox), (float)(y + oy))) continue;
					out[size_t(y) * w + x] = (unsigned char)Garrison_Ramp_Index(lum[v] * GARRISON_FIXTURE_GAIN / 256);
					any = true;
				}
			}
			continue;
		}

		// An edge is a front edge when the outline's outside lies below it.
		float area = 0.0f;
		for (int i = 0; i < n; i++) {
			int const j = (i + 1) % n;
			area += px[i] * py[j] - px[j] * py[i];
		}
		bool front[GARRISON_ROOF_MAX_POINTS];
		for (int i = 0; i < n; i++) {
			int const j = (i + 1) % n;
			float const dx = px[j] - px[i];
			float const dy = py[j] - py[i];
			float const ny = (area > 0.0f) ? -dx : dx;
			front[i] = ny > 0.3f * std::hypot(dx, dy);
		}

		std::vector<signed char> hit(pix.size(), -1);
		std::vector<int> lums[GARRISON_ROOF_MAX_POINTS];
		for (int y = std::max(0, top - oy - 3); y < std::min(h, bottom - oy + 4); y++) {
			for (int x = std::max(0, left - ox - 3); x < std::min(w, right - ox + 4); x++) {
				int const v = pix[size_t(y) * w + x];
				if (v == 0) continue;
				float const fx = (float)(x + ox);
				float const fy = (float)(y + oy);
				float best = 1e9f;
				int edge = -1;
				for (int i = 0; i < n; i++) {
					if (!painted[i]) continue;
					int const j = (i + 1) % n;
					float const d = Garrison_Segment_Distance(fx, fy, px[i], py[i], px[j], py[j]);
					if (d < best) {
						best = d;
						edge = i;
					}
				}
				if (edge < 0) continue;
				bool const band = Garrison_Roof_Inside(px, py, n, fx, fy) ? (best <= GARRISON_ROOF_BAND_IN) : (best <= GARRISON_ROOF_BAND_OUT && front[edge]);
				if (!band) continue;
				hit[size_t(y) * w + x] = (signed char)edge;
				lums[edge].push_back(lum[v]);
			}
		}

		// Each edge is shaded towards its median luma, so a face reads as one painted strip.
		int median[GARRISON_ROOF_MAX_POINTS];
		for (int i = 0; i < n; i++) {
			std::sort(lums[i].begin(), lums[i].end());
			median[i] = lums[i].empty() ? 0 : lums[i][lums[i].size() / 2];
		}
		for (size_t k = 0; k < pix.size(); k++) {
			if (hit[k] < 0) continue;
			int const b = (lum[pix[k]] * GARRISON_ROOF_MIX + median[hit[k]] * (256 - GARRISON_ROOF_MIX)) / 256;
			out[k] = (unsigned char)Garrison_Ramp_Index(b * GARRISON_ROOF_GAIN / 256);
			any = true;
		}
	}
	if (!any) return(NULL);

	entry.Shape = One_Frame_Shape(art->Get_Width(), art->Get_Height(), Rect(rect.X, rect.Y, w, h), out);
	return(entry.Shape);
}


/// <summary>
/// Draws the house-colour roof accent over the body of a garrisoned structure or of a tech structure
/// a player has captured. Takes the art and frame the body was just drawn with, its draw point and
/// clipping rectangle. Shown to whoever sees the flag (Garrison_Sandbags_Shown, Tech_Flag_Shown);
/// not for a neutral holder, nor while the structure is cloaked.
/// </summary>
static void Draw_Garrison_Accent(BuildingClass const * building, ShapeSet const * art, int frame, Point2D const & point, Rect const & cliprect)
{
	bool const garrisoned = Garrison_Sandbags_Shown(building);
	if (LogicalSurface == NULL || (!garrisoned && !Tech_Flag_Shown(building))) return;
	if (building->Visual_Character() != VISUAL_NORMAL) return;

	HouseClass const * house = Garrison_Look_House(building);
	if (house == NULL || Is_Neutral_Or_Special_House(house) || house->Scheme < 0 || house->Scheme >= ColorSchemes.Count()) return;
	ColorScheme * scheme = ColorSchemes[house->Scheme];
	if (scheme == NULL) return;

	LightConvertClass const * body = dynamic_cast<LightConvertClass const *>(building->Object_Converter());
	if (body == NULL) return;
	ShapeSet const * accent = Garrison_Roof_Shape(building->Class->Graphic_Name(), art, frame, body->Get_Art_Palette(), garrisoned);
	if (accent == NULL) return;

	// The art may use the terrain palette; the accent always takes the unit palette remap.
	CellClass * cell = building->Get_Cell_Ptr();
	int r_tint, g_tint, b_tint;
	cell->Display_Tint(r_tint, g_tint, b_tint);
	ConvertClass * convert = scheme->Converter_For_Tint(r_tint, g_tint, b_tint);
	if (convert == NULL) return;

	Draw_Shape(*LogicalSurface, *convert, accent, 0, point, cliprect,
		ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA), NULL, 0, ZGRAD_90DEG, building->Apparent_Brightness(cell->Display_Object_Brightness()));
}


//----------------------------------------------------------------------------------------------
// Garrison art (render only).
//
// A held structure whose type has a garrison drawing for the theatre and the health state is drawn from it: the body
// with sandbags, crates and the banner in the holder's colour, in place of the sandbag ring, the window plates, the
// roof accent and the roof flag. The occupant pips, fire effects, shadow and animations stay as they are. Anything missing (no
// file, the damaged frame not delivered, the structure cloaked or in another state) keeps the plain look, whole.
//
// <art>_GT.SHP (temperate) or _GA.SHP (snow), with a .TC32 twin for true colour, loose or in a MIX file; the frames are
// GarrisonLook::ArtFrameType. The canvas is centred on the draw point.
//----------------------------------------------------------------------------------------------


/// <summary>
/// Fetches the garrison drawing of an art name in this theatre, or NULL. Read once for the session.
/// </summary>
static ShapeSet const * Garrison_Art_Shape(char const * image)
{
	static std::map<std::string, ShapeSet const *> _cache;

	std::string const name = std::string(image) + (Garrison_Art_Is_Snow() ? "_GA.SHP" : "_GT.SHP");
	auto const found = _cache.find(name);
	if (found != _cache.end()) return(found->second);

	ShapeSet const *& entry = _cache[name];
	entry = NULL;
	ArtFileClass file(name.c_str());
	if (file.Is_Available()) {
		ShapeSet const * shape = (ShapeSet const *)Load_Alloc_Data(file);
		if (shape != NULL && shape->Get_Count() >= GarrisonLook::ART_FRAMES) {
			entry = shape;
			Tc32_On_Shp_Loaded(name.c_str(), shape);
		} else {
			delete[] const_cast<char *>(reinterpret_cast<char const *>(shape));
		}
	}
	return(entry);
}


/// <summary>
/// Fetches what the held structure is drawn from, or NULL when it keeps the plain look.
/// </summary>
static GarrisonArtStruct const * Garrison_Art(BuildingClass const * building)
{
	struct EntryStruct
	{
		std::string Image;
		void const * Data = NULL;		// The original frame, its z-shape and the place in it the entry was made for.
		void const * ZShape = NULL;
		GarrisonArtStruct Art;
	};
	static std::map<std::tuple<BuildingTypeClass const *, bool, int>, EntryStruct> _cache;

	if (!Tc32_Is_Shown() || !Options.GarrisonArt || building->IsRubble || building->Class == NULL || !building->Class->CanBeOccupied || building->BState == BSTATE_CONSTRUCTION) return(NULL);
	if (building->Mission == MISSION_OPEN || building->Mission == MISSION_UNLOAD || building->Visual_Character() != VISUAL_NORMAL) return(NULL);
	bool const fortified = Garrison_Sandbags_Shown(building);
	if (fortified) {
		HouseClass const * house = Garrison_Look_House(building);
		if (house == NULL || house->Scheme < 0 || house->Scheme >= ColorSchemes.Count() || ColorSchemes[house->Scheme] == NULL) return(NULL);
	}

	BuildingTypeClass const * type = building->Class;
	ShapeSet const * body = (ShapeSet const *)building->Get_Image_Data();
	if (type->IsInvisibleInGame || body == NULL || body->Get_Count() <= 0) return(NULL);
	bool damaged = false;
	int const frame = Garrison_Flag_Art_Frame(building, body, damaged);
	if (frame != (damaged ? 1 : 0)) return(NULL);

	ShapeSet const * shape = Garrison_Art_Shape(type->Graphic_Name());
	if (shape == NULL) return(NULL);
	int const art_body = GarrisonLook::Art_Body_Frame(fortified, damaged);
	if (art_body >= shape->Get_Count() || shape->Get_Rect(art_body).Width <= 0) return(NULL);

	void const * const data = body->Get_Data(frame);
	ShapeSet const * const zshape = (type->Width() >= 6) ? NULL : (ShapeSet const *)BuildingTypeClass::BuildingZShape;
	Point2D stock = Point2D(144, 172) + type->ZShapePointMove;
	stock -= TacticalMap->Coord_To_Pixel_Absolute(Point2D((type->Width() * CELL_LEPTON) - CELL_LEPTON, (type->Height() * CELL_LEPTON) - CELL_LEPTON));

	EntryStruct & entry = _cache[std::make_tuple(type, Garrison_Art_Is_Snow(), art_body)];
	if (entry.Data == data && data != NULL && entry.ZShape == zshape && entry.Art.Stock == stock && entry.Image == type->Graphic_Name()) {
		return(entry.Art.Depth != NULL ? &entry.Art : NULL);
	}
	struct RetiredDepthStruct
	{
		ShapeSet const * Shape;
		long Frame;
	};
	static std::vector<RetiredDepthStruct> _retired_depth;
	if (!_retired_depth.empty()) {
		long const now_frame = static_cast<long>(Frame);
		for (auto it = _retired_depth.begin(); it != _retired_depth.end();) {
			if (now_frame < it->Frame || now_frame - it->Frame > 120) {
				delete[] const_cast<unsigned char *>(reinterpret_cast<unsigned char const *>(it->Shape));
				it = _retired_depth.erase(it);
			} else {
				++it;
			}
		}
	}
	if (entry.Art.Depth != NULL) {
		_retired_depth.push_back({ entry.Art.Depth, static_cast<long>(Frame) });
	}
	entry = EntryStruct();
	entry.Image = type->Graphic_Name();
	entry.Data = data;
	entry.ZShape = zshape;
	entry.Art.Stock = stock;
	entry.Art.Shape = shape;
	entry.Art.Damaged = damaged;
	entry.Art.Fortified = fortified;
	entry.Art.Body = art_body;

	std::vector<unsigned char> old_pixels;
	std::vector<unsigned char> new_pixels;
	if (!Shape_Frame_Pixels(body, frame, old_pixels) || !Shape_Frame_Pixels(shape, entry.Art.Body, new_pixels)) return(NULL);
	int const width = shape->Get_Width();
	int const height = shape->Get_Height();
	Rect const old_rect = body->Get_Rect(frame);
	Rect const new_rect = shape->Get_Rect(entry.Art.Body);
	GarrisonLook::ArtImageStruct const old_image = { old_pixels.data(), old_rect.X - body->Get_Width() / 2, old_rect.Y - body->Get_Height() / 2, old_rect.Width, old_rect.Height };
	GarrisonLook::ArtImageStruct const new_image = { new_pixels.data(), new_rect.X - width / 2, new_rect.Y - height / 2, new_rect.Width, new_rect.Height };
	Rect const zrect = (zshape != NULL) ? zshape->Get_Rect(0) : Rect(0, 0, 0, 0);
	entry.Art.Lift = (new_image.Y + new_image.H) - (old_image.Y + old_image.H);
	entry.Art.Depth = One_Frame_Shape(width, height, Rect(0, 0, width, height), GarrisonLook::Art_Depth(old_image, new_image,
		(zshape != NULL) ? static_cast<signed char const *>(zshape->Get_Data(0)) : NULL, zrect.Width, zrect.Height, stock.X, stock.Y, -width / 2, -height / 2, width, height));
	return(&entry.Art);
}


/// <summary>
/// Fetches the screen rectangle (tactical-relative, like Get_Render_Rect) the structure's garrison drawing covers;
/// not valid when it is drawn with the plain look.
/// </summary>
static Rect Garrison_Art_Rect(BuildingClass const * building)
{
	GarrisonArtStruct const * art = (TacticalMap != NULL) ? Garrison_Art(building) : NULL;
	if (art == NULL) return(Rect(0, 0, 0, 0));
	return(Garrison_Art_Area(building, Point2D(art->Shape->Get_Width(), art->Shape->Get_Height())));
}


// The screen rectangle a drawing of that size covers, centred on the structure's draw point.
static Rect Garrison_Art_Area(BuildingClass const * building, Point2D const & size)
{
	Point2D const at = TacticalMap->Coord_To_Pixel_Absolute(building->Render_Coord()) - Point2D(TacticalMap->TacPixelX, TacticalMap->TacPixelY);
	return(Rect(at.X - size.X / 2, at.Y - size.Y / 2, size.X, size.Y));
}


/// <summary>
/// Whose mark the banner of a holder carries. [Nod] can stand with Side=GDI in the rules, so Nod is asked first, as the HUD does.
/// </summary>
static GarrisonLook::BannerSideType Garrison_Banner_Side(HouseClass const * house)
{
	// The campaign's mutant houses can act like GDI.
	if (Is_Neutral_Or_Special_House(house) || house->Class->House == HOUSE_MUTANT || house->Class->Side == SIDE_MUTANT) return(GarrisonLook::BANNER_PLAIN);
	if (house->ActLike == HOUSE_BAD || house->Class->House == HOUSE_BAD || house->Class->Side == SIDE_NOD) return(GarrisonLook::BANNER_NOD);
	if (house->ActLike == HOUSE_GOOD || house->Class->House == HOUSE_GOOD || house->Class->Side == SIDE_GDI) return(GarrisonLook::BANNER_GDI);
	return(GarrisonLook::BANNER_PLAIN);
}


bool Building3D::Garrison_Pane_Art(BuildingClass const & building, ShapeSet const * & shape, int & frame)
{
	GarrisonArtStruct const * art = Garrison_Art(&building);
	if (art == NULL || !art->Fortified) return false;
	shape = art->Shape;
	frame = art->Body;
	return true;
}


/// <summary>
/// Draws a held structure from its garrison drawing: the body in the holder's colour, the original shadow, then the mark
/// on the banner. Takes the place of the Techno_Draw_Object call of Draw_It and uses its depth and brightness.
/// </summary>
static void Draw_Garrison_Art(BuildingClass const * building, GarrisonArtStruct const & art, ShapeSet const * body, int frame, Point2D const & point, Rect const & cliprect)
{
	if (LogicalSurface == NULL) return;
	CellClass * cell = building->Get_Cell_Ptr();
	// Only the fortified drawing takes the holder's colour. Object_Converter keeps the terrain palette for the plain
	// look, the roof accent mask, the animations and the classic fallback.
	HouseClass const * house = NULL;
	ColorScheme * scheme = NULL;
	ConvertClass * convert = NULL;
	if (art.Fortified) {
		house = Garrison_Look_House(building);
		if (house != NULL && house->Scheme >= 0 && house->Scheme < ColorSchemes.Count()) {
			scheme = ColorSchemes[house->Scheme];
		}
		if (scheme == NULL) return;
		int r_tint, g_tint, b_tint;
		cell->Display_Tint(r_tint, g_tint, b_tint);
		convert = scheme->Converter_For_Tint(r_tint, g_tint, b_tint);
	} else {
		convert = building->Object_Converter();
	}
	if (convert == NULL) return;

	int const lift = TacticalMap->Z_Lepton_To_Pixel(building->Height);
	int const brightness = building->Apparent_Brightness(cell->Display_Object_Brightness() + (building->Class->IsTerrainPalette ? 0 : building->Class->ExtraLight));
	ShapeFlags_Type const flags = ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZGRAD | SHAPE_ZWRITE);
	Point2D const centre(art.Shape->Get_Width() / 2, art.Shape->Get_Height() / 2);

	GpuSprite_Begin_Body_Key();
	Draw_Shape(*LogicalSurface, *convert, art.Shape, art.Body, point, cliprect, flags, NULL, building->Class->NormalZAdjust - lift - 2, ZGRAD_90DEG, brightness, art.Depth, 0, centre);
	int key = 0;
	int zox = 0;
	int zoy = 0;
	ShapeSet const * stock = (ShapeSet const *)BuildingTypeClass::BuildingZShape;
	if (GpuSprite_End_Body_Key(key, zox, zoy) && stock != NULL && building->Class->Width() < 6) {
		// The light pass knows the original body's pixels by their depth, which the drawing keeps.
		Rect const zrect = stock->Get_Rect(0);
		GpuLight_Set_Building_Body(building, key + art.Lift, zox + centre.X - art.Stock.X, zoy + centre.Y - art.Stock.Y,
			static_cast<unsigned char const *>(stock->Get_Data(0)), zrect.Width, zrect.Height);
	}

	ConvertClass * own = building->Object_Converter();
	if (DrawShapeShadows && own != NULL) {
		Draw_Shape(*LogicalSurface, *own, body, frame + body->Get_Count() / 2, point, cliprect, ShapeFlags_Type(flags | SHAPE_DARKEN), NULL, -4 - lift);
	}

	if (art.Fortified && house != NULL) {
		RGBClass const colour = scheme->HSV;
		int const mark = GarrisonLook::Art_Mark_Frame(Garrison_Banner_Side(house),
			GarrisonLook::Art_White_Ink(colour.Get_Red(), colour.Get_Green(), colour.Get_Blue()), art.Damaged);
		if (mark >= 0 && art.Shape->Get_Rect(mark).Width > 0) {
			Draw_Shape(*LogicalSurface, *convert, art.Shape, mark, point, cliprect,
				ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA), NULL, 0, ZGRAD_90DEG, brightness);
		}
	}
}


/// <summary>
/// Draws the garrisoned appearance of an occupied civilian structure: the window barricades,
/// then the front half of the sandbag ring (the back half and the house-colour accent are drawn
/// with the body in Draw_It).
/// </summary>
void BuildingClass::Draw_Garrison_Look(Point2D const & point, Rect const & cliprect) const
{
	if (LogicalSurface == NULL || TacticalMap == NULL || Class == NULL) return;

	/*
	**	Window barricades on the camera-facing walls, then the front half of the sandbag ring:
	**	the ring segments in front of the structure in the isometric view go over the body and
	**	the barricades (the back half was laid down before the body).
	*/
	if (BState != BSTATE_CONSTRUCTION) {
		if (Mission != MISSION_OPEN && !Class->IsInvisibleInGame) {
			Draw_Garrison_Barricades(this, point, cliprect);
		}
		Draw_Garrison_Sandbags(this, point, cliprect, false);
	}
}


//----------------------------------------------------------------------------------------------
// Garrison fire and door dust, GPU world view only.
//
// Garrison_Fire_AI notes each shot in a small ring that nothing in the simulation reads. The
// structure's per-frame draw then flashes a manned window on the wall face nearest the target
// (the barricade slots, so the positions come from the building's own walls) and, for an
// instant-hit weapon, sends a tracer streak at the target. A change in the occupant count raises
// dust at the door, the front corner of the walls. The projectile itself still leaves from the
// shooter's own slot (Garrison_Muzzle_Coord), as before.
//----------------------------------------------------------------------------------------------
enum {
	GARRISON_SHOT_RING = 64,
	GARRISON_FLASH_FRAMES = 3,		// Game frames a muzzle flash and its tracer last.
	GARRISON_TRACER_LENGTH = 36,	// Longest tracer streak, in pixels.
	GARRISON_DUST_FRAMES = 24,
	GARRISON_DUST_PUFFS = 5
};

struct GarrisonShotStruct
{
	BuildingClass const * Building = NULL;
	int ID = -1;
	int Frame = -1;
	int Order = 0;			// Shots the structure fired earlier in the same frame.
	Coord Target;
	bool Tracer = false;
};

static GarrisonShotStruct GarrisonShots[GARRISON_SHOT_RING];
static int GarrisonShotHead = 0;


static void Garrison_Note_Shot(BuildingClass const * building, Coord const & target, WeaponTypeClass const * weapon)
{
	int order = 0;
	for (GarrisonShotStruct const & shot : GarrisonShots) {
		if (shot.Building == building && shot.ID == building->ID && shot.Frame == Frame) order++;
	}
	GarrisonShotStruct & shot = GarrisonShots[GarrisonShotHead];
	GarrisonShotHead = (GarrisonShotHead + 1) % GARRISON_SHOT_RING;
	shot.Building = building;
	shot.ID = building->ID;
	shot.Frame = Frame;
	shot.Order = order;
	shot.Target = target;
	shot.Tracer = weapon != NULL && weapon->Bullet != NULL && weapon->Bullet->IsInvisible;
}


/// <summary>
/// Fetches the door of a structure, pixels from its draw point: the lowest point of its
/// camera-facing wall bases.
/// </summary>
static Point2D Garrison_Door_Point(BuildingTypeClass const * type)
{
	GarrisonSegStruct segs[GARRISON_BAR_MAX_SEGS];
	int const nsegs = Garrison_Wall_Segs(type, segs);
	Point2D door(0, 0);
	bool found = false;
	for (int i = 0; i < nsegs; i++) {
		Point2D const ends[2] = { Garrison_Seg_Point(segs[i], 0), Garrison_Seg_Point(segs[i], segs[i].Len) };
		for (Point2D const & end : ends) {
			if (!found || end.Y > door.Y) {
				door = end;
				found = true;
			}
		}
	}
	return(door);
}


/// <summary>
/// Draws a garrisoned structure's window fire and the dust of soldiers entering or leaving
/// (see the block comment above). Takes the structure's draw point; render only, records
/// nothing outside the GPU world view.
/// </summary>
static void Draw_Garrison_Effects(BuildingClass const * building, Point2D const & point, Rect const & cliprect)
{
	if (!GpuPost_Fx_Recording() || TacticalMap == NULL || building->Class == NULL || !building->Class->CanBeOccupied) return;

	struct StateStruct
	{
		int ID;
		int Count;
		int Seen;
		int DustFrame;
		unsigned Serial;
	};
	static std::unordered_map<int, StateStruct> _state;
	static int _frame = -1;
	if (Frame != _frame && Frame != _frame + 1) _state.clear();
	_frame = Frame;

	unsigned const serial = GpuPost_Fx_Serial();
	int const count = building->Cargo.How_Many();
	auto found = _state.find(building->ID);
	if (found == _state.end() || found->second.ID != building->ID) {
		found = _state.insert_or_assign(building->ID, StateStruct{ building->ID, count, Frame, -1, serial - 1u }).first;
	}
	StateStruct & state = found->second;
	if (state.Serial == serial) return;
	state.Serial = serial;

	// A count that changed while the structure was out of view raises no dust.
	if (count != state.Count) {
		if (Frame - state.Seen <= 2 && building->BState != BSTATE_CONSTRUCTION) state.DustFrame = Frame;
		state.Count = count;
	}
	state.Seen = Frame;

	if (Map.Is_Shrouded_Apparent(building->Center_Coord())) return;
	if (Scen->Special.IsFogOfWar && building->IsFogged) return;
	float const look = Dev_Look(DEVLOOK_GARRISON);
	if (look <= 0.0f) return;

	float const ox = (float)(cliprect.X - TacticalRect.X + point.X);
	float const oy = (float)(cliprect.Y - TacticalRect.Y + point.Y);

	int const dust_age = Frame - state.DustFrame;
	if (state.DustFrame >= 0 && dust_age >= 0 && dust_age < GARRISON_DUST_FRAMES) {
		bool const snow = Scen->Theater == THEATER_SNOW;
		float const dr = (snow ? 216 : 168) / 255.0f;
		float const dg = (snow ? 228 : 148) / 255.0f;
		float const db = (snow ? 240 : 114) / 255.0f;
		Point2D const door = Garrison_Door_Point(building->Class);
		float const p = (float)dust_age / (float)GARRISON_DUST_FRAMES;
		for (int i = 0; i < GARRISON_DUST_PUFFS; i++) {
			int const turn = (building->ID * 37 + state.DustFrame * 11 + i * (256 / GARRISON_DUST_PUFFS)) & 0xFF;
			float const angle = (float)turn * (6.2831853f / 256.0f);
			float const reach = 3.0f + 11.0f * p + (float)(i & 1) * 2.0f;
			float const cx = ox + (float)door.X + std::cos(angle) * reach;
			float const cy = oy + (float)door.Y + std::sin(angle) * reach * 0.5f - 4.0f * p;
			float const radius = 2.5f + 5.5f * p + (float)(i % 3);
			float const alpha = std::min(1.0f, 0.42f * (1.0f - p) * (1.0f - p) * look);
			GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ALPHA, cx, cy, radius, radius * 0.7f, 1.0f, dr, dg, db, alpha);
		}
	}

	if (count <= 0) return;
	GarrisonLayoutStruct const & layout = Garrison_Slot_Layout(building);
	int const manned = std::min(count, layout.Count);
	if (manned <= 0) return;

	Point2D const origin = TacticalMap->Coord_To_Pixel_Absolute(building->Render_Coord());
	Point2D const middle = TacticalMap->Coord_To_Pixel_Absolute(building->Center_Coord()) - origin;

	for (GarrisonShotStruct const & shot : GarrisonShots) {
		if (shot.Building != building || shot.ID != building->ID) continue;
		int const age = Frame - shot.Frame;
		if (age < 0 || age >= GARRISON_FLASH_FRAMES) continue;

		// The manned window whose wall faces the target best, then the others on that wall in turn.
		Point2D const aim = TacticalMap->Coord_To_Pixel_Absolute(shot.Target) - origin;
		float const ax = (float)(aim.X - middle.X);
		float const ay = (float)(aim.Y - middle.Y) * 2.0f;
		int best = 0;
		float best_score = 0.0f;
		for (int k = 0; k < manned; k++) {
			float const sx = (float)(layout.Slots[k].X - middle.X);
			float const sy = (float)(layout.Slots[k].Y - middle.Y) * 2.0f;
			float const length = std::max(1.0f, std::sqrt(sx * sx + sy * sy));
			float const score = (sx * ax + sy * ay) / length;
			if (k == 0 || score > best_score) {
				best = k;
				best_score = score;
			}
		}
		int same[GARRISON_BAR_MAX_SLOTS];
		int nsame = 0;
		for (int k = 0; k < manned; k++) {
			if (layout.Slots[k].Face == layout.Slots[best].Face) same[nsame++] = k;
		}
		GarrisonSlotStruct const & slot = layout.Slots[same[shot.Order % nsame]];

		float const mx0 = ox + (float)slot.X;
		float const my0 = oy + (float)(slot.Y - GARRISON_BAR_SLIT);
		float dx = ox + (float)aim.X - mx0;
		float dy = oy + (float)aim.Y - my0;
		float const distance = std::sqrt(dx * dx + dy * dy);
		if (distance < 1.0f) continue;
		dx /= distance;
		dy /= distance;
		float const mx = mx0 + dx * 2.0f;
		float const my = my0 + dy;
		float const fade = 1.0f - (float)age / (float)GARRISON_FLASH_FRAMES;

		GpuPost_Fx_Ellipse(GPU_FX_LIGHT, GPU_FX_ADD, mx + dx * 2.0f, my + dy, 5.0f, 3.5f, 1.5f, 1.0f, 0.78f, 0.38f, std::min(1.0f, 0.9f * fade * look));
		if (age == 0) {
			GpuPost_Fx_Ellipse(GPU_FX_LIGHT, GPU_FX_ADD, mx, my, 2.0f, 1.5f, 1.0f, 1.0f, 0.97f, 0.85f, std::min(1.0f, look));
		}

		if (shot.Tracer) {
			float const head = distance * (float)(age + 1) / (float)GARRISON_FLASH_FRAMES;
			float const tail = std::max(0.0f, head - (float)GARRISON_TRACER_LENGTH);
			GpuPost_Fx_Line(GPU_FX_LIGHT, GPU_FX_ADD, mx0 + dx * tail, my0 + dy * tail, mx0 + dx * head, my0 + dy * head, 0.7f,
				1.0f, 0.85f, 0.5f, std::min(1.0f, 0.15f * look), std::min(1.0f, 0.85f * look));
		}
	}
}


/// <summary>
/// Fetches the depth adjustment to draw this building with.
/// This routine is used by the render code to nudge the structure forward or back within
/// the depth buffer, so that a voxel turret or barrel sorts correctly against the
/// building it is mounted on.
/// </summary>
/// <returns>Returns with the depth bias to apply, expressed in pixels.</returns>
int BuildingClass::Get_Z_Adjust(void) const
{
	static int _barrel_z_adj = -21;

	int pixel = -Tactical::Z_Lepton_To_Pixel(Height);

	if (Class->IsTurretAnimAVoxel) {
		return(Class->AnimData[BANIM_TURRET].ZAdjust + pixel);
	}
	if (Class->IsBarrelAnimAVoxel) {
		return(_barrel_z_adj + pixel);
	}
	return(pixel);
}


/// <summary>
/// Determines the pitch the barrel must adopt to hit the target.
/// A laser weapon merely elevates to point straight at the aim point, while the EM pulse
/// cannon has to solve for a ballistic arc that will drop its shot on the target. Any
/// other building leaves the decision to the normal barrel handling.
/// </summary>
/// <returns>Returns with the pitch to elevate the barrel to.</returns>
DirType BuildingClass::Barrel_Pitch(AbstractClass * target) const
{
	DirType pitch;
	if (PrimaryWeapon->IsLaser) {
		TechnoTypeClass const * tclass = TClass;
		if (target != NULL) {
			Coord predicted = Predict_Target_Coord();
			const WeaponDataStruct *weap = Get_Class_Weapon_Data();
			int z = weap->FireFLH.Z;
			Coord rc = Render_Coord();

			Coord coord = Coord(rc.X, rc.Y, rc.Z + z);
			Coord pt = Coord(TacticalMap->Pixel_To_Lepton(Point2D(Class->AnimData[BANIM_TURRET].Location.X, Class->AnimData[BANIM_TURRET].Location.Y)), 0);
			coord += pt;
			Coord fire = predicted - coord;

			if (fire.Z == 0) {
				return(DIR_E);
			}

			double dr;
			int d;

			d = fire.X * fire.X + fire.Y * fire.Y;
			dr = std::sqrt(d);
			d = fire.Length();
			dr = dr / d;
			if (dr > 1) {
				dr = 1;
			}

			DirType dir = (int)((std::asin(dr) * 16384.0) * M_2_PI);
			if (fire.Z < 0) {
				dir = DirType(DIR_S) - dir;
			}

			return(dir);

		} else {
			return(BarrelPitch.Current());
		}

	} else if (Class->IsEMPulseCannon) {
		int z = Map.Get_Height_GL(target->Center_Coord());

		Point2D tcoord = target->Center_Coord();
		Coord fcoord = Fire_Coord(0);
		DirType dir = ::Direction(fcoord, tcoord);
		int max_speed = Calculate_Projectile_Speed(Distance(target), Rule->Gravity);

		Coord ucoord = Turret_Coord();
		Coord disp = target->Center_Coord() - ucoord;
		int distance2 = disp.X * disp.X + disp.Y * disp.Y;

		DirType pitch;
		bool valid = Calculate_Projectile_Pitch(Should_Use_High_Arc(0), max_speed, std::sqrt(distance2), disp.Z, Rule->Gravity, pitch);
		if (!valid) {
			valid = Calculate_Projectile_Pitch(Should_Use_High_Arc(0), max_speed * 10 / 8, std::sqrt(distance2), disp.Z, Rule->Gravity, pitch);
		}
		return(pitch);
	} else {
		return(BASECLASS::Barrel_Pitch(target));
	}
}


/// <summary>
/// Determines the direction the turret must face to aim at the target.
/// The angle is measured from wherever the turret actually sits rather than from the
/// center of the building, so that structures with an offset turret still track their
/// target properly.
/// </summary>
/// <returns>Returns with the facing that points at the target.</returns>
DirType BuildingClass::Aim_Direction(AbstractClass * target) const
{
	Coord coord = COORD_NONE;

	if (Class->PrimaryFirePixelOffset != Point2D(0xFFFF, 0xFFFF)) {
		coord = Coord(TacticalMap->Pixel_To_Lepton(Class->PrimaryFirePixelOffset), 0);
	} else {
		Point2D pt(Class->AnimData[BANIM_TURRET].Location.X, Class->AnimData[BANIM_TURRET].Location.Y);
		if (pt != Point2D(0, 0)) {
			coord = Coord(TacticalMap->Pixel_To_Lepton(pt), 0);
		}
	}
	coord = coord + Center_Coord();
	return(::Direction(coord, target->Center_Coord()));
}


/// <summary>
/// Sets the turret animation to the frame that matches the building.
/// A charging weapon drives its turret from the charge sequence; anything else shows the
/// frame appropriate to where the turret is currently pointed.
/// </summary>
/// <returns>Returns with the animation stage selected, or zero if there was no turret to
/// update.</returns>
int BuildingClass::Set_Turret_Frame(void)
{
	int stage = 0;
	int reset_step = false;

	if (Is_Turret_Equipped() || Class->IsHasChargeAnim) {
		if (Anims[BANIM_TURRET] != NULL) {
			if (Class->IsHasChargeAnim) {
				stage = BuildingStage.Fetch_Stage();
			} else {
				DirType dir = PrimaryFacing.Current();
				stage = BASECLASS::BodyShape[dir.As_Dir32()];
				reset_step = true;
			}

			AnimClass * anim = Anims[BANIM_TURRET];
			if (anim != NULL) {
				anim->Set_Stage(stage);
				if (reset_step) {
					anim->Set_Step(0);
				}
			}
		}
	}
	return(stage);
}


/// <summary>
/// Sets which turret animation the building displays.
/// Buildings whose turret is drawn as an animation rather than a voxel carry a set of
/// lettered variants, one per facing group. This routine takes down the turret currently
/// showing and brings up the variant asked for.
/// </summary>
/// <param name="index">The turret variant to display, or -1 to leave the turret down.</param>
void BuildingClass::Set_Turret_Index(int index)
{
	char buffer[64];
	if (index != TurretIndex && !Class->IsTurretAnimAVoxel) {
		End_Anim(BANIM_TURRET);
		if (index != -1) {
			strcpy(buffer, Class->GraphicName);
			strcat(buffer, "_");
			int len = strlen(buffer);
			buffer[len] = index + 'B';
			buffer[len + 1] = '\0';
			if (!Class->IsTurretAnimExclusive || IsCharging || IsCharged) {
				Create_Anim(buffer, BANIM_TURRET, HealthRatio <= Rule->ConditionYellow, 0);
			}
			TurretIndex = index;
		}
	}
}


/***********************************************************************************************
 * BuildingClass::Shape_Number -- Fetch the shape number for this building.                    *
 *                                                                                             *
 *    This routine will examine the current state of the building and return with the shape    *
 *    number to use. The shape number is subordinate to the building graphic image data.       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the shape number to use when rendering this building.                 *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
int BuildingClass::Shape_Number(void) const
{
	if (IsRubble) {
		ShapeSet const * shapefile = (ShapeSet const *)Get_Image_Data();
		return(LeaveRubble::Rubble_Frame(shapefile != NULL ? shapefile->Get_Count() : 0));
	}

	int shapenum = Fetch_Stage();

	if (Class->IsLaserFence) {
		return(LaserFenceFrame);
	}

	if (Class->IsFirestormWall) {
		return(FirestormWallFrame);
	}

	/*
	**	The shape file to use for rendering depends on whether the building
	**	is undergoing construction or not.
	*/
	if (BState == BSTATE_CONSTRUCTION) {

		if (Class->IsGate) {
			shapenum = (Class->Anims[BSTATE_CONSTRUCTION].Start+Class->Anims[BSTATE_CONSTRUCTION].Count-1)-shapenum;
		}

		/*
		**	If the building is deconstructing, then the display frame progresses
		**	from the end to the beginning. Reverse the shape number accordingly.
		*/
		if (Mission == MISSION_DECONSTRUCTION && Class->Anims[BState].Count > 0) {
			shapenum = (Class->Anims[BState].Start+Class->Anims[BState].Count-1)-shapenum;
		}

	} else if (Class->IsGate) {

		if (HealthRatio <= Rule->ConditionYellow) {
			return(Class->GateStages + 1);
		} else {
			return(0);
		}

	} else {

		/*
		**	If below half strenth, then show the damage frames of the
		**	building.
		*/
		if (HealthRatio <= Rule->ConditionYellow) {
			if (BState == BSTATE_IDLE) {
				shapenum++;
			} else {
				int last1 = Class->Anims[BSTATE_IDLE].Start + Class->Anims[BSTATE_IDLE].Count;
				int last2 = Class->Anims[BSTATE_ACTIVE].Start + Class->Anims[BSTATE_ACTIVE].Count;
				int largest = std::max(last1, last2);
				last2 = Class->Anims[BSTATE_AUX1].Start + Class->Anims[BSTATE_AUX1].Count;
				largest = std::max(largest, last2);
				last2 = Class->Anims[BSTATE_AUX2].Start + Class->Anims[BSTATE_AUX2].Count;
				largest = std::max(largest, last2);
				shapenum += largest;
			}
		}
	}
	return(shapenum);
}


/// <summary>
/// Lays the type's tile (ToTile) on one cell for the house, as a placed pad does: the cell must
/// pass the stock placement test, or stand under the house's own structure (PavePlan::Under_Ok),
/// and be neither the tile already nor road. Its smudge and ground cover are removed
/// and the owner sees round it. Returns true when the tile was laid.
/// </summary>
bool Pave_Cell(BuildingTypeClass const * type, HouseClass * house, Cell const & cell)
{
	CellClass * cptr = &Map[cell];
	if (!cptr->Is_Clear_To_Build(type->Speed, (BuildingTypeClass *)type, house) && !PavePlan::Under_Ok(house, type, *cptr)) {
		return(false);
	}
	if (cptr->ITType == type->ToTile->HeapID || cptr->Land_Type() == LAND_ROAD) {
		return(false);
	}
	if (cptr->Smudge != SMUDGE_NONE) {
		SmudgeTypeClass *sptr = SmudgeTypes[cptr->Smudge];
		Cell position = cptr->CellID;
		int width = sptr->Width;
		int xx = cptr->SmudgeData % width;
		int yy = cptr->SmudgeData / width;
		position -= Cell(xx, yy);
		for (int smy = 0; smy < sptr->Height; smy++) {
			for (int smx = 0; smx < sptr->Width; smx++) {
				Map[position + Cell(smx, smy)].Smudge = SMUDGE_NONE;
				Map[position + Cell(smx, smy)].Register_As_Dirty();
			}
		}
	}
	cptr->Remove_Ground_Cover();
	IsometricTileClass *iptr = (IsometricTileClass *)type->ToTile->Create_One_Of(house);
	iptr->Unlimbo(Coord(cell));
	if (!ScenarioInit) GpuTerrain_Note_Ground_Change(cell.Y, cell.Y);
	if (house == PlayerPtr || (Session.Type != GAME_NORMAL && Rule->IsAllyReveal && house != NULL && house->Is_Ally(PlayerPtr))) {
		Map.Sight_From(cell, 1, PlayerPtr);
	}
	return(true);
}


/***********************************************************************************************
 * BuildingClass::Mark -- Building interface to map rendering system.                          *
 *                                                                                             *
 *    This routine is used to mark the map cells so that when it renders                       *
 *    the underlying icons will also be updated as necessary.                                  *
 *                                                                                             *
 * INPUT:   mark  -- Type of image change (MARK_UP, _DOWN, _CHANGE)                            *
 *             MARK_UP  -- Building is removed.                                                *
 *             MARK_CHANGE -- Building changes shape.                                          *
 *             MARK_DOWN -- Building is added.                                                 *
 *                                                                                             *
 * OUTPUT:  bool; Did the mark operation succeed? Failure could be the result of marking down  *
 *                when the building is already marked down, or visa versa.                     *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/31/1994 JLB : Created.                                                                 *
 *   04/15/1994 JLB : Converted to member function.                                            *
 *   04/16/1994 JLB : Added health bar tracking.                                               *
 *   12/23/1994 JLB : Calls low level check before proceeding.                                 *
 *   01/27/1995 JLB : Special road spacer template added.                                      *
 *=============================================================================================*/
bool BuildingClass::Mark(MarkType mark)
{
	int x;
	int y;

	if (BASECLASS::Mark(mark)) {
		Cell cell = PositionCell;
		if (!ScenarioInit && (mark == MARK_UP || mark == MARK_DOWN || mark == MARK_DOWN_FORCED)) {
			GpuTerrain_Note_Ground_Change(cell.Y, cell.Y + Class->Height() - 1);
		}

		switch (mark) {
			case MARK_UP:
				Map.Pick_Up(cell, this);
				break;

			case MARK_DOWN:
			case MARK_DOWN_FORCED:

				if (Class->ToTile != NULL) {
					if (Can_Enter_Cell(&Map[cell]) == MOVE_OK) {
						int w = Class->Width();
						int h = Class->Height();
						bool any_created = false;

						for (y = 0; y < h; y++) {
							for (x = 0; x < w; x++) {
								Cell newcell = cell + Cell(x, y);
								if (Pave_Cell(Class, House, newcell)) {
									any_created = true;
								}
							}
						}

						for (y = 0; y < h + 2; y++) {
							for (x = 0; x < w + 2; x++) {
								Cell snewcell = cell + Cell(x - 1, y - 1);
								Map[snewcell].Register_For_Redraw();
							}
						}

						if (any_created) {
							Transmit_Message(RADIO_OVER_OUT);
							Delete_Me();
						} else {
							BASECLASS::Mark(MARK_UP);
							return(false);
						}
					} else {
						BASECLASS::Mark(MARK_UP);
						return(false);
					}
				}
				/*
				**	Special wall logic is handled here. A building that is really a wall
				**	gets converted into an overlay wall type when it is placed down. The
				**	actual building object itself is destroyed.
				*/
				else if (Class->IsWall) {
					new OverlayClass(Class->ToOverlay, cell, House->Class->House);
					Transmit_Message(RADIO_OVER_OUT);
					Delete_Me();

				} else {
					if (mark != MARK_DOWN_FORCED) {
						if (Can_Enter_Cell(&Map[cell]) != MOVE_OK) {
							return(false);
						}
					}
					// Low growth gives way to the structure. A mine leaves it, or the gap would show where the mine lies.
					if (!Class->IsLandmine) {
						for (Cell const * list = Class->Occupy_List(); *list != REFRESH_EOL; list++) {
							if (Map.In_Radar(cell + *list)) {
								Map[cell + *list].Remove_Ground_Cover();
							}
						}
					}
					Map.Place_Down(cell, this);
					PositionCoord = Class->Coord_Fixup(cell);
					Set_Anim_Coords();
				}
				break;

			case MARK_CHANGE:
				Update_Anim_Appearance();
				break;

			default:
				break;
		}
		return(true);
	}
	return(false);
}


namespace {

struct ProximityMineHit
{
	BuildingClass * Mine;
	TechnoClass * Victim;
	Coord Where;
};


// A hostile vehicle or soldier on the ground: not airborne, underground, in a tunnel or on a bridge.
bool Sets_Off_Proximity_Mine(BuildingClass const * mine, ObjectClass const * object)
{
	if (object->RTTI != RTTI_UNIT && object->RTTI != RTTI_INFANTRY) {
		return(false);
	}
	FootClass const * foot = (FootClass const *)object;
	if (!foot->IsActive || foot->IsInLimbo || !foot->IsDown || foot->Strength <= 0) {
		return(false);
	}
	if (foot->IsOnBridge || foot->In_Air() || foot->CurrentTube != TUBE_NONE || foot->In_Which_Layer() == LAYER_UNDERGROUND) {
		return(false);
	}
	if (foot->House == NULL || mine->House->Is_Ally(foot->House)) {
		return(false);
	}
	// A mode's truce: the blast could not hurt this player and the pulse would break the ceasefire.
	return(!GameModes::Truce_Between(mine->House, foot->House));
}


// The nearest such unit within the mine's range, the lowest ID on a tie.
TechnoClass * Proximity_Mine_Victim(BuildingClass const * mine, Coord const & center)
{
	int const range = mine->Class->ProximityMineRange;
	if (range <= 0) {
		return(NULL);
	}
	long long const limit = (long long)range * range;
	int const reach = range / CELL_LEPTON_W + 1;
	Cell const middle = center.As_Cell();

	TechnoClass * best = NULL;
	long long best_distance = 0;
	for (int y = -reach; y <= reach; y++) {
		for (int x = -reach; x <= reach; x++) {
			Cell const cell = Cell(x, y) + middle;
			if (cell.X < 0 || cell.X >= MAP_CELL_W || cell.Y < 0 || cell.Y >= MAP_CELL_H || !Map.Is_Valid(cell)) {
				continue;
			}
			for (ObjectClass * object = Map[cell].Cell_Occupier(false); object != NULL; object = object->Next) {
				if (!Sets_Off_Proximity_Mine(mine, object)) {
					continue;
				}
				Coord const at = object->Center_Coord();
				long long const dx = at.X - center.X;
				long long const dy = at.Y - center.Y;
				long long const distance = dx * dx + dy * dy;
				if (distance > limit) {
					continue;
				}
				if (best == NULL || distance < best_distance || (distance == best_distance && object->ID < best->ID)) {
					best = (TechnoClass *)object;
					best_distance = distance;
				}
			}
		}
	}
	return(best);
}


void Detonate_Proximity_Mine(ProximityMineHit const & hit)
{
	BuildingClass * mine = hit.Mine;
	Cell const cell = hit.Where.As_Cell();

	WeaponTypeClass const * weapon = mine->Get_Primary_Weapon();
	WarheadTypeClass const * warhead = (weapon != NULL) ? weapon->WarheadPtr : NULL;
	int damage = (weapon != NULL) ? weapon->Attack : 0;
	if (warhead == NULL || warhead->LimpetFactor > 0 || damage <= 1) {
		warhead = Rule->C4Warhead;
		damage = 300;
	}

	DebugString("Limpet mine %s detonated by %s\n", (char const *)mine->Class->IniName, (char const *)hit.Victim->TClass->IniName);
	Achievements_Note_Limpet(mine->House, hit.Victim);

	// A mine an earlier blast this frame already destroyed still goes off, but credits nobody.
	bool const standing = mine->IsActive && !mine->IsInLimbo && mine->Strength > 0;
	if (warhead != NULL) {
		Explosion_Damage(hit.Where, damage, standing ? mine : NULL, warhead, true);

		AnimTypeClass const * anim = Combat_Anim(damage, warhead, Map[cell].Land_Type(), hit.Where);
		if (anim != NULL) {
			new AnimClass(anim, hit.Where, 0, 1, ShapeFlags_Type(SHAPE_ZGRAD|SHAPE_WIN_REL|SHAPE_CENTER), Get_Explosion_Z(hit.Where));
		}
	}

	if (mine->IsActive && !mine->IsInLimbo && mine->Strength > 0) {
		int kill = mine->Strength;
		mine->Take_Damage(kill, 0, Rule->C4Warhead, NULL, true);
	}
	if (mine->IsActive && !mine->IsInLimbo && mine->Strength > 0) {
		mine->Do_Destruction(NULL, NULL, true, mine->Occupy_List());
	}
}

}


/// <summary>
/// Sets off every land mine (BuildingTypeClass::IsLandmine) with a hostile ground vehicle in its range. Each hostile
/// vehicle in that range is hurt; nothing else is. Mines go off in ID order. Called once per logic frame.
/// </summary>
void Landmines_AI(void)
{
	std::vector<BuildingClass *> mines;
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass * mine = Buildings[index];
		if (mine != NULL && mine->Class->IsLandmine && mine->IsActive && !mine->IsInLimbo && mine->Strength > 0 && mine->House != NULL
			&& mine->Mission != MISSION_CONSTRUCTION) {
			mines.push_back(mine);
		}
	}
	std::sort(mines.begin(), mines.end(), [](BuildingClass const * a, BuildingClass const * b) {return(a->ID < b->ID);});

	for (BuildingClass * mine : mines) {
		if (!mine->IsActive || mine->IsInLimbo || mine->Strength <= 0) {
			continue;
		}
		Coord const center = mine->Center_Coord();
		Cell const middle = center.As_Cell();
		long long const range = mine->Class->LandmineRange;
		int const reach = (int)(range / CELL_LEPTON_W) + 1;
		std::vector<TechnoClass *> victims;
		for (int y = -reach; y <= reach; y++) {
			for (int x = -reach; x <= reach; x++) {
				Cell const cell = Cell(x, y) + middle;
				if (cell.X < 0 || cell.X >= MAP_CELL_W || cell.Y < 0 || cell.Y >= MAP_CELL_H || !Map.Is_Valid(cell)) {
					continue;
				}
				for (ObjectClass * object = Map[cell].Cell_Occupier(false); object != NULL; object = object->Next) {
					if (object->RTTI != RTTI_UNIT || !Sets_Off_Proximity_Mine(mine, object)) {
						continue;
					}
					Coord const at = object->Center_Coord();
					long long const dx = at.X - center.X;
					long long const dy = at.Y - center.Y;
					if (dx * dx + dy * dy <= range * range && std::find(victims.begin(), victims.end(), object) == victims.end()) {
						victims.push_back((TechnoClass *)object);
					}
				}
			}
		}
		if (victims.empty()) {
			continue;
		}

		std::sort(victims.begin(), victims.end(), [](TechnoClass const * a, TechnoClass const * b) {return(a->ID < b->ID);});
		for (TechnoClass * victim : victims) {
			if (!victim->IsActive || victim->IsInLimbo || victim->Strength <= 0) {
				continue;
			}
			int damage = mine->Class->LandmineDamage;
			DebugString("[MINE] frame=%d %s at %d,%d hits %s #%d strength %d\n", (int)Frame, mine->Class->Name(), (int)middle.X, (int)middle.Y,
				victim->TClass->Name(), victim->Fetch_ID(), victim->Strength);
			victim->Take_Damage(damage, 0, Rule->C4Warhead, mine, true);		// Forced: the same loss whatever the armour.
			if (!mine->IsActive) {
				break;
			}
		}

		AnimTypeClass const * anim = Combat_Anim(mine->Class->LandmineDamage, Rule->C4Warhead, Map[middle].Land_Type(), center);
		if (anim != NULL) {
			new AnimClass(anim, center, 0, 1, ShapeFlags_Type(SHAPE_ZGRAD|SHAPE_WIN_REL|SHAPE_CENTER), Get_Explosion_Z(center));
		}
		if (mine->IsActive && !mine->IsInLimbo && mine->Strength > 0) {
			int kill = mine->Strength;
			mine->Take_Damage(kill, 0, Rule->C4Warhead, NULL, true);
		}
	}
}


/// <summary>
/// Detonates every ProximityMine limpet mine that has a hostile ground unit within its range.
/// Called once per logic frame. Which mines go off is decided for all of them before any
/// blast, so a neighbour's blast or pulse never sets a mine off or stops one; mines then
/// detonate in ID order, and their EM pulses follow once every blast is done, each affecting
/// everything in its radius (the owner's units and any remaining mines included).
/// </summary>
void Proximity_Mines_AI(void)
{
	std::vector<ProximityMineHit> hits;
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass * mine = Buildings[index];
		if (mine == NULL || !mine->Class->IsLimpetMine || !mine->Class->IsProximityMine) {
			continue;
		}
		if (!mine->IsActive || mine->IsInLimbo || mine->Strength <= 0 || mine->House == NULL) {
			continue;
		}
		Coord const center = mine->Center_Coord();
		if (!Map.Is_Valid(center.As_Cell())) {
			continue;
		}
		TechnoClass * victim = Proximity_Mine_Victim(mine, center);
		if (victim != NULL) {
			hits.push_back({mine, victim, center});
		}
	}
	if (hits.empty()) {
		return;
	}

	std::sort(hits.begin(), hits.end(), [](ProximityMineHit const & a, ProximityMineHit const & b) {return(a.Mine->ID < b.Mine->ID);});
	for (ProximityMineHit const & hit : hits) {
		Detonate_Proximity_Mine(hit);
	}
	for (ProximityMineHit const & hit : hits) {
		BuildingTypeClass const * mclass = hit.Mine->Class;
		if (mclass->ProximityMineEMPRadius > 0 && mclass->ProximityMineEMPDuration > 0) {
			new EMPulseClass(hit.Where.As_Cell(), mclass->ProximityMineEMPRadius, mclass->ProximityMineEMPDuration, NULL);
		}
	}
}


/***********************************************************************************************
 * BuildingClass::AI -- Handles non-graphic AI processing for buildings.                       *
 *                                                                                             *
 *    This function is to handle the AI logic for the building. The graphic logic (facing,     *
 *    firing, and animation) is handled elsewhere.                                             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/31/1994 JLB : Created.                                                                 *
 *   12/26/1994 JLB : Handles production.                                                      *
 *   06/11/1995 JLB : Revamped.                                                                *
 *=============================================================================================*/
void BuildingClass::AI(void)
{
	if (Class->IsSAM && TarCom != NULL && !TarCom->In_Air()) {
		Assign_Target(NULL);
	}

	/*
	**	Process building animation state changes. Transition to a following state
	**	if there is one specified and the current animation sequence has expired.
	**	This process must occur before mission AI since the mission AI relies on
	**	the bstate change to occur immediately before the MissionClass::AI.
	*/
	Animation_AI();

	/*
	**	If now is a good time to act on a new mission, then do so. This process occurs
	**	here because some outside event may have requested a mission change for the building.
	**	Such outside requests (player input) must be initiated BEFORE the normal AI process.
	*/
	if (Ready_To_Commence() && BState != BSTATE_CONSTRUCTION) {

		/*
		**	Clear the commencement flag ONLY if something actually occurred. By acting
		**	this way, a building can set the IsReadyToCommence flag before it goes
		**	to "sleep" knowing that it will wake up as soon as a new mission comes
		**	along.
		*/
		if (Commence()) {
			IsReadyToCommence = false;
		}
	}

	/*
	**	Proceed with normal logic processing. This is where the mission processing
	**	occurs. This call must be located after the animation sequence makes the
	**	transition to the next frame (see above) in order for the mission logic to
	**	act at the exact moment of graphic transition BEFORE it has a chance to
	**	be displayed.
	*/
	BASECLASS::AI();

	/*
	**	Bail if the object died in the AI routine.
	*/
	if (!IsActive) {
		return;
	}

	if (Class->IsLaserFence && LaserFenceRise > 0) {
		Laser_Fence_Rise_AI();
		if (!IsActive) {
			return;
		}
	}

	if (Is_Multi_Dock() && Class->IsCanUnitReload) {
		Multi_Dock_Reload_AI();
	}

	/*
	** Auto-evacuate civilian garrison if heavily damaged
	*/
	if (Class->CanBeOccupied && Cargo.How_Many() > 0 && Get_Health_Ratio() <= Rule->ConditionRed) {
		Evacuate_Garrison();
	}
	Garrison_Sound_AI(this);

	/*
	** Tech Structure Periodic Mechanics (active, non-limbo, non-neutral owner):
	** 1. Oil Derrick (CAOIILD): Periodic cash production
	** The hospital (infantry) and mech bay (vehicle) map-wide healing is applied per house,
	** not per building, so owning two of them is capped: see Tech_Structure_Heal_AI, called
	** from HouseClass::AI.
	*/
	if (!IsInLimbo && House != NULL && !Is_Neutral_Or_Special_House(House)) {
		const unsigned char tech_flags = Phase2_Optimisations ? Class->Tech_Name_Flags() : 0;
		if (Class->ProduceCashAmount > 0 || (Phase2_Optimisations ? (tech_flags & BuildingTypeClass::TECHNAME_OIL_DERRICK) != 0 : stricmp(Class->IniName, "CAOIILD") == 0)) {
			int cash_delay = Class->ProduceCashDelay > 0 ? Class->ProduceCashDelay : 100;
			int cash_amount = Class->ProduceCashAmount > 0 ? Class->ProduceCashAmount : 20;
			if (Frame > 0 && (Frame % cash_delay) == 0) {
				House->Refund_Money(GameModes::Income_Cash(Class, cash_amount, cash_delay));
			}
		}
	}

	/*
	**	Building ammo is instantly reloaded.
	*/
	if (!Ammo && !Class->IsHospital && !Class->IsArmory) {
		Ammo = Class->MaxAmmo;
	}

	/*
	**	If now is a good time to act on a new mission, then do so. This occurs here because
	**	some AI event may have requested a mission change (usually from another mission
	**	state machine). This must occur here before it has a chance to render.
	*/
	if (Ready_To_Commence()) {

		/*
		**	Clear the commencement flag ONLY if something actually occurred. By acting
		**	this way, a building can set the IsReadyToCommence flag before it goes
		**	to "sleep" knowing that it will wake up as soon as a new mission comes
		**	along.
		*/
		if (Commence()) {
			IsReadyToCommence = false;
		}
	}

	/*
	**	If a change of animation was requested, then make the change
	**	now. The building animation system acts independently but subordinate
	**	to the mission state machine system. By performing the animation change-up
	**	here, the mission AI system is ensured of immediate visual affect when it
	**	decides to change the animation state of the building.
	*/
	if (QueueBState != BSTATE_NONE) {
		if (BState != QueueBState) {
			BState = QueueBState;
			BuildingTypeClass::AnimControlType const * ctrl = Fetch_Anim_Control();
			if (BState == BSTATE_CONSTRUCTION || BState == BSTATE_IDLE) {
				Set_Rate(Options.Normalize_Delay(ctrl->Rate));
			} else {
				Set_Rate(ctrl->Rate);
			}
			Set_Stage(ctrl->Start);
		}
		QueueBState = BSTATE_NONE;
	}

	/*
	**	If the building's strength has changed, then update the power
	**	accordingly.
	*/
	if (Strength != LastStrength) {
		House->RecalcPower = true;
		House->RecalcRadar = true;
		LastStrength = Strength;
		Adjust_House_Power(House);
	}

	/*
	**	Check to see if the destruction countdown timer is active. If so, then decrement it.
	**	When this timer reaches zero, the building is removed from the map. All the explosions
	**	are presumed to be in progress at this time.
	*/
	if (Strength == 0) {
		if (IsRubble) {
			return;
		}
		if (CountDown == 0) {
			if (LeaveRubble::Should_Convert_On_Death(Class->LeaveRubble, IsRubble)) {
				Turn_Into_Rubble();
				return;
			}
			Limbo();
			Drop_Debris(WhomToRepay);
			Delete_Me();
		}
		return;
	}

	/*
	**	Charging logic.
	*/
	Charging_AI();

	/*
	**	Handle any repair process that may be going on.
	*/
	Repair_AI();

	/*
	**	For computer controlled buildings, determine what should be produced and start
	**	production accordingly.
	*/
	if (Class->ToBuild != RTTI_NONE) {
		Factory_AI();
	}

	/*
	**	Check for demolition timeout. When timeout has expired, the building explodes.
	*/
	if (IsGoingToBlow && CountDown == 0) {
		TechnoClass *saboteur = (TechnoClass *)(WhomToRepay);
		int damage = Strength;
		if (Class->IsBridgeRepairHut) {
			// The hut survives its charge so that an engineer can repair the bridge it took down.
			IsGoingToBlow = false;
			if (Map.Destroy_Bridge_Near(Center_Coord().As_Cell())) {
				Achievements_Note_Hazard(Center_Coord(), saboteur, ACH_HAZARD_BRIDGE);
			}
		} else {
			Take_Damage(damage, 0, Rule->C4Warhead, saboteur, true);
		}
		if (!IsActive) {
			return;
		}
		Mark(MARK_CHANGE);
	}

	/*
	**	Turret equiped buildings must handle turret rotation logic here. This entails
	**	rotating the turret to the desired facing as well as figuring out what that
	**	desired facing should be.
	*/
	Rotation_AI();

	if (Class->IsFirestormWall && (Frame & 7) == 0)  {
		int frame = FirestormWallFrame & MAX_FIRESTORM_WALL_FRAMES;
		if (House->FirestormDefenseActivated) {
			if (frame != 10 && frame != 5 && Anims[BANIM_SPECIAL_TWO] == NULL && (Scen->RandomNumber() & MAX_FIRESTORM_WALL_FRAMES) == 0 && Rule->FirestormIdleAnim != NULL) {
				Anims[BANIM_SPECIAL_TWO] = new AnimClass(Rule->FirestormIdleAnim, PositionCoord - Coord(740,740,0), 0, 1, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_CENTER|SHAPE_TRANSLUCENT50), -10);
			}
		}
	}

	if (Has_Firestorm_Hood_Anim_For(Class)
		&& BState != BSTATE_CONSTRUCTION
		&& Mission != MISSION_CONSTRUCTION
		&& Mission != MISSION_DECONSTRUCTION
		&& Strength > 0) {
		bool const firestorm_active = (House != NULL && House->FirestormDefenseActivated);
		AnimClass * hood = Anims[BANIM_SPECIAL_ONE];
		if (firestorm_active) {
			if (Anims[BANIM_ACTIVE_TWO] == NULL) {
				if (hood == NULL) {
					Begin_Anim(BANIM_SPECIAL_ONE, false);
				} else if (hood->Fetch_Rate() == 0 || hood->Fetch_Step() < 0) {
					int const delay = hood->Class->IsNormalized
						? Options.Normalize_Delay(hood->Class->Delay)
						: hood->Class->Delay;
					hood->Set_Step(1);
					hood->Set_Rate(delay > 0 ? delay : 1);
				}
			}
		} else {
			if (Anims[BANIM_ACTIVE_TWO] != NULL) {
				End_Anim(BANIM_ACTIVE_TWO);
				Begin_Anim(BANIM_SPECIAL_ONE, false);
				hood = Anims[BANIM_SPECIAL_ONE];
				if (hood != NULL) {
					int const last_stage = hood->Class->Stages > 0 ? hood->Class->Stages - 1 : 0;
					hood->Set_Stage(last_stage);
					hood->Set_Step(-1);
				}
			} else if (hood == NULL) {
				Begin_Anim(BANIM_SPECIAL_ONE, false);
				hood = Anims[BANIM_SPECIAL_ONE];
				if (hood != NULL) {
					hood->Set_Stage(0);
					hood->Set_Step(1);
					hood->Set_Rate(0);
				}
			} else if (hood->Fetch_Step() > 0 && hood->Fetch_Rate() > 0) {
				hood->Set_Step(-1);
			} else if (hood->Fetch_Step() < 0 && hood->Fetch_Stage() <= 0) {
				hood->Set_Stage(0);
				hood->Set_Step(1);
				hood->Set_Rate(0);
			}
		}
	}

	if (TarCom != NULL && !In_Range(TarCom) && (TarCom->RTTI != RTTI_AIRCRAFT || TarCom->On_Ground())) {
		Assign_Target(NULL);
	}
}


/***********************************************************************************************
 * BuildingClass::Unlimbo -- Removes a building from limbo state.                              *
 *                                                                                             *
 *    Use this routine to transform a building that has been held in limbo                     *
 *    state, into one that really exists on the map. Once a building as                        *
 *    been unlimboed, then it becomes a normal object in the game world.                       *
 *                                                                                             *
 * INPUT:   pos   -- The position to place the building on the map.                            *
 *                                                                                             *
 *          dir (optional) -- not used for this class                                          *
 *                                                                                             *
 * OUTPUT:  bool; Was the unlimbo successful?                                                  *
 *                                                                                             *
 * WARNINGS:   The unlimbo operation might not be successful if the                            *
 *             building could not be placed at the location specified.                         *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   04/16/1994 JLB : Created.                                                                 *
 *   06/07/1994 JLB : Matches virtual function format for base class.                          *
 *   05/09/1995 JLB : Handles wall placement.                                                  *
 *   06/18/1995 JLB : Checks for wall legality before placing down.                            *
 *=============================================================================================*/
bool BuildingClass::Unlimbo(Coord const & coord, Dir256 dir)
{
	bool ok = Can_Enter_Cell(&Map[coord], FACING_NONE) == MOVE_OK;
	bool renewed = false;

	if (ok) {
		if (Class == Rule->WallTower) {
			CellClass * cellptr = &Map[coord];
			HouseClass * owner = NULL;
			if (cellptr->Owner >= HOUSE_FIRST) {
				owner = Houses[cellptr->Owner];
			}
			if (owner == House) {
				if (cellptr->Overlay == OVERLAY_BRICK_WALL || cellptr->Overlay == OVERLAY_SANDBAG_WALL) {
					House->Sell_Wall(cellptr->CellID, true, true);
				}
			}
		} else if (Class->ToOverlay != NULL) {
			CellClass * cellptr = &Map[coord];
			HouseClass * owner = NULL;
			if (cellptr->Owner >= HOUSE_FIRST) {
				owner = Houses[cellptr->Owner];
			}
			if (owner == House) {
				if (cellptr->Overlay == Class->ToOverlay->HeapID) {
					House->Sell_Wall(cellptr->CellID, true, true);
					renewed = true;
				}
			}
		} else if (Class->IsGate) {
			Cell cell = coord.As_Cell();
			Cell const * occupy = Class->Occupy_List(true);
			while (*occupy != REFRESH_EOL) {
				CellClass * cellptr = &Map[cell + *occupy];
				HouseClass * owner = NULL;
				if (cellptr->Owner >= HOUSE_FIRST) {
					owner = Houses[cellptr->Owner];
				}
				if (owner == House) {
					if (cellptr->Overlay == OVERLAY_BRICK_WALL || cellptr->Overlay == OVERLAY_SANDBAG_WALL || cellptr->Overlay == OVERLAY_NOD_WALL) {
						House->Sell_Wall(cellptr->CellID, true, true);
					}
				}
				BuildingClass * building = cellptr->Cell_Building();
				if (building != NULL && building->Class->IsLaserFence && building->Owner() == Owner()) {
					Unlimbo_Laser_Fence_Helper(cellptr->Fetch_CellID());
				}
				occupy++;
			}
		}
	}

	/*
	**	If this is a wall type building, then it never gets unlimboed. Instead, it gets
	**	converted to an overlay type.
	*/
	if (Class->IsWall) {
		if (Class->ToOverlay != NULL && Can_Enter_Cell(&Map[coord], FACING_NONE) == MOVE_OK) {
			ObjectClass * o = Class->ToOverlay->Create_One_Of(House);
			if (o && o->Unlimbo(coord)) {
				Map[coord].Owner = House->HeapID;
				Transmit_Message(RADIO_OVER_OUT);
				Map.Sight_From(coord, IonStormClass::Sim_Sight_Range(Class->SightRange), House);
				// A renewed section is replaced where it stands; a new one is drawn rising (presentation only).
				if (!renewed) {
					WallRise::Start(coord.As_Cell(), true);
				}
				UrbanDirector::Mark_Base_Dirty(House, coord.As_Cell(), false);
				Delete_Me();
				return(true);
			}
		}
		return(false);
	}

	if (!Class->PowersUpBuilding.empty()) {
		ObjectClass * object = Map.Cell_Object(coord.As_Cell(), Point2D(0, 0));
		if (object != NULL && object->RTTI == RTTI_BUILDING) {
			BuildingClass * building = (BuildingClass *)object;
			BuildingTypeClass *btype = Class;
			if (House == building->House && stricmp(btype->PowersUpBuilding, building->Class->IniName) == 0) {
				bool ok = false;
				if (btype->PowersUpToLevel != -1) {
					if (btype->PowersUpToLevel <= 0 || btype->PowersUpToLevel > BUILDING_UPGRADE_MAX) {
						return(false);
					}
				} else {
					if (building->UpgradeLevel < building->Class->Upgrades) {
						ok = true;
					}
				}
				if (!ok && building->UpgradeLevel) {
					return(false);
				}
				// Every host but the component tower takes an upgrade only into a free slot.
				if (building->Class != Rule->WallTower && building->UpgradeLevel >= building->Class->Upgrades) {
					return(false);
				}

				House->RecalcRadar = true;
				House->RecalcPower = true;
				int levels = Class->PowersUpToLevel;
				if (levels == -1) {
					levels = 1;
				}
				char * anim = building->Class->AnimData[building->UpgradeLevel].Anim;
				if (stricmp(anim, Class->GraphicName) != 0) {
					strncpy(anim, Class->GraphicName, sizeof(building->Class->AnimData[0].Anim));
					anim[sizeof(building->Class->AnimData[0].Anim) - 1] = '\0';
				}
				while (levels) {
					building->Add_Upgrade();
					levels--;
				}
				building->Upgrades[building->UpgradeLevel - 1] = Class;
				int const upgrade_slot = building->UpgradeLevel - 1;
				if (upgrade_slot >= 0 && upgrade_slot < BANIM_COUNT && building->Anims[upgrade_slot] != NULL && building->Class->AnimData[upgrade_slot].Powered) {
					if ((RuleGate::Disabled_Structure_Anims_Hold() && !building->Is_Upgrade_Powered_On(Class))
						|| (Class->IsPowered && Class->Drain > 0 && Class->IsCanTogglePower && House != NULL && House->Power_Fraction() < 1.0)) {
						building->Anims[upgrade_slot]->Disable();
					}
				}
				if (RuleGate::Tower_Upgrade_Ready_Timer() && building->Class == Rule->WallTower
					&& !ScenarioInit && Frame > 0 && building->BState != BSTATE_CONSTRUCTION
					&& building->Mission == MISSION_GUARD) {
					int const ready_ticks = std::max(1, MissionControl[MISSION_GUARD].AA_Delay());
					building->Set_Mission_Timer(ready_ticks);
					building->IsReadyToCommence = false;
				}
				// Every upgrade comes down onto its place; the component tower's weapon is its turret animation.
				StructFX::Upgrade_Installed(*building, building->Class == Rule->WallTower ? (int)BANIM_TURRET : upgrade_slot);
				Adjust_House_Power(House);
				House->Enable_Available_Super_Weapons();
				House->IsRecalcNeeded = true;
				if (Class->IsThreatRatingNode) {
					House->Activate_Threat_Node();
				}
				if (Class->IsThreatNode) {
					House->Threat_Node_Placed(building);
				}
				if (House == PlayerPtr && !ScenarioInit) {
					Speak(VOX_UPGRADE_INSTALLED);
				}
				Delete_Me();
				return(true);
			}
		}

		return(false);
	}

	if (Class->IsLaserFence) {
		if ((DirType(dir).As_Dir8() & 3) == FACING_E) {
			LaserFenceFrame = 8;
		} else {
			LaserFenceFrame = 12;
		}
	}

	if (ok && Class->IsLaserFencePost) {
		LaserFenceFrame = 0;
		BuildingClass * building = Map[coord.As_Cell()].Cell_Building();
		if (building != NULL && building->Class->IsLaserFence && Owner() == building->Owner()) {
			building->Delete_Me();
		}
	}

	/*
	**	Normal building unlimbo process.
	**	Initialize construction state early so the building never renders
	**	its completed shape for a single frame before buildup begins.
	*/
	bool const gate_goes_up = Class->IsGate && !Class->BuildupFilename.empty() && RuleGate::Gate_Builds_Once();
	if (!ScenarioInit && (Class->IsDemandLoadBuildup || gate_goes_up) && !Class->IsLandmine) {
		BState = BSTATE_CONSTRUCTION;
		CurrentMission = MISSION_CONSTRUCTION;
	}
	if (BASECLASS::Unlimbo(coord, dir)) {

		if (Class->IsCloakGenerator) {
			House->HasCloakGenerator = true;
		}

		if (!IsActive) {
			return(true);
		}

		if (Should_Enable_AI_Repair()) {
			IsToRepair = true;
		}

		bool fogged = true;
		if (Scen->Special.IsFogOfWar) {
			if (Should_Fog()) {
				Make_Fogged();
			}
		}

		if (!Considered_Vehicle()) {
			Reserve_Base_Area();
			Pave_Around(this);
		}

		int width = Class->Width();
		int height = Class->Height();
		Cell cell = coord.As_Cell();

		for (int y = 0; y < height + 2; y++) {
			for (int x = 0; x < width + 2; x++) {
				CellClass * cptr = &Map[Cell(x, y) + (cell - Cell(1,1))];
				cptr->AdjacentObjectCount++;
			}
		}

		if (Class->IsFirestormWall) {
			Update_FS_Wall_State();
			WallRise::Start(coord.As_Cell(), false);
			CellClass * cellptr = &Map[coord];
			for (int facing = FACING_N; facing < FACING_COUNT; facing += FACING_90) {
				BuildingClass * building = cellptr->Adjacent_Cell((FacingType)facing).Cell_Building();
				if (building != NULL && building->Class->IsFirestormWall) {
					building->Update_FS_Wall_State();
				}
			}
		}

		/*
		**	Recalculate the center point of the house's base.
		*/
		House->Recalc_Center();
		UrbanDirector::Mark_Base_Dirty(House, coord.As_Cell(), false);

		if (Class->IsConstructionYard && !House->Is_Human_Player() && House->Base.PlacementCenter == Cell(0, 0)) {
			House->Base.PlacementCenter = (House->Center != COORD_NONE) ? House->Center.As_Cell() : Center_Coord().As_Cell();
		}

		/*
		**	Update the total factory type, assuming this building has a factory.
		*/
		House->Active_Add(this);

		/*
		**	Possibly the sidebar will be affected by this addition.
		*/
		House->IsRecalcNeeded = true;
		LastStrength = 0;

		if (Session.Type != GAME_NORMAL || IsOwnedByPlayer) {
			Revealed(PlayerPtr);
		} else if (Class->LightIntensity != 0) {
			if (LightSource == NULL) {
				LightSource = new LightSourceClass(Center_Coord(), Class->LightVisibility, Class->LightIntensity, Class->LightRedTint, Class->LightGreenTint, Class->LightBlueTint);
			}
			LightSource->IsGpu3DLight = Building_Uses_Gpu_3D_Light(Class, GpuSprite_Light_Frame());
			Update_Light_Source_Tint();
			LightSource->Enable();
		}

		if (Class->IsLaserFencePost && !ScenarioInit) {
			if (IsActive && !IsInLimbo) {
				// A post being built lays its runs once it is finished (Grand_Opening).
				if (!RuleGate::Laser_Fence_Rise() || LaserFence::Links_On_Placement(Laser_Fence_Post_State())) {
					Connect_Laser_Fence(FACING_N, false);
					Connect_Laser_Fence(FACING_E, false);
					Connect_Laser_Fence(FACING_S, false);
					Connect_Laser_Fence(FACING_W, false);
				}
				Toggle_Laser_Fence_Post(true);
			}
		}

		if (!House->Is_Human_Player()) {
			Revealed(House);
		}

		if (IsOwnedByPlayer) {
			Map.PowerClass::IsToRedraw = true;
			Map.Flag_To_Redraw();
		}

		if (Class->NaturalParticleSystem != NULL && ParticleSystems[ATTACHED_PARTICLE_NATURAL] == NULL) {
			Coord sysloc = Class->NaturalParticleLocation;
			ParticleSystems[ATTACHED_PARTICLE_NATURAL] = new ParticleSystemClass(Class->NaturalParticleSystem, sysloc + PositionCoord, &Map[(Coord const &)PositionCoord], NULL);
		}

		if (Class == Rule->WallTower) {
			Cell cell = Map[coord].Fetch_CellID();
			Map[cell + Cell(1, 0)].Wall_Update();
			Map[cell + Cell(-1, 0)].Wall_Update();
			Map[cell + Cell(0, 1)].Wall_Update();
			Map[cell + Cell(0, -1)].Wall_Update();
		}

		if (Class == Rule->GDIGateOne || Class == Rule->NodGateOne) {
			Cell cell = Map[coord].Fetch_CellID();
			Map[cell + Cell(-1, 0)].Wall_Update();
			Map[cell + Cell(3, 0)].Wall_Update();
		}

		if (Class == Rule->GDIGateTwo || Class == Rule->NodGateTwo) {
			Cell cell = Map[coord].Fetch_CellID();
			Map[cell + Cell(0, -1)].Wall_Update();
			Map[cell + Cell(0, 3)].Wall_Update();
		}

		if (Class->HasSpotlight) {
			BuildingLight = new BuildingLightClass(this);
		}

		if (Class->ToBuild != RTTI_NONE && House->ABQuantity.Value(Class->RTTI) > 1 && !House->Has_Build_Queues()) {
			IsLeader = true;
		}

		if (Class == Rule->BuildConst[0]) {
			House->ConYards.Add(this);
		}

		if (Class->ToBuild != RTTI_NONE) {
			House->Update_Factories(Class->ToBuild);
		}

		// Offshore aerial refineries with a civilian FreeUnit= aerial harvester spawn one
		// perched on their helipad immediately so it harvests autonomously before and after capture.
		if (AirHarv::Can_Spawn_Initial_Aerial_Unit(
				Class->FreeUnit != NULL,
				Class->IsAerialRefinery,
				Class->FreeUnit != NULL && Class->FreeUnit->IsAerialHarvester,
				Class->IsFreeUnitOnCapture,
				IsCaptureFreeUnitSpawned,
				Debug_Map)) {
			Coord const pad = Docking_Coord();
			bool already_on_pad = false;
			for (int i = 0; i < Units.Count(); i++) {
				UnitClass const * existing = Units[i];
				if (existing != NULL && existing->IsActive && !existing->IsInLimbo && existing->Class == Class->FreeUnit
					&& Point2D(existing->PositionCoord).Distance_To(Point2D(pad)) <= 96) {
					already_on_pad = true;
					break;
				}
			}
			IsCaptureFreeUnitSpawned = true;
			if (!already_on_pad) {
				HouseClass * civ_house = Is_Neutral_Or_Special_House(House) ? House : Find_Garrison_Revert_House();
				if (civ_house == NULL) {
					civ_house = House;
				}
				UnitClass * unit = new UnitClass(Class->FreeUnit, civ_house);
				if (unit != NULL) {
					if (unit->Unlimbo_On_Aerial_Dock(this)) {
						unit->LastRefinery = this;
						unit->Assign_Mission(MISSION_HARVEST);
						unit->Commence();
					} else {
						delete unit;
					}
				}
			}
		}

		return(true);
	}
	return(false);
}


/// <summary>
/// Handles the destruction of the building.
/// This routine performs everything that must happen the moment a structure is reduced
/// to rubble. The occupants die with it, the ground is scorched, fire and explosions are
/// strewn across the footprint, any stored tiberium spills back onto the map, the screen
/// is shaken, and the survivors are turned loose.
/// </summary>
/// <param name="source">The object responsible for the destruction.</param>
/// <param name="forced">Should the destruction be forced, leaving no survivors?</param>
/// <param name="offset">Pointer to the REFRESH_EOL terminated list of cell offsets that
/// make up the building's footprint.</param>
void BuildingClass::Do_Destruction(TechnoClass *last_contact, TechnoClass *source, bool forced, Cell const *offset)
{
	int shakes;
	int i;

	/*
	**	A garrisoned civilian structure throws its occupants out before it collapses
	**	(RA2 behaviour); only those that cannot be placed die with it below. Mission-critical
	**	occupants leave even a forced destruction.
	*/
	if (Class->CanBeOccupied && Cargo.How_Many() > 0) {
		Eject_Garrison(false, forced);
	}

	/*
	**	Destroy all attached objects.
	*/
	Kill_Cargo(source);

	/*
	**	Destruction of a radar facility or advanced communications
	**	center will cause the spiedby field to change...
	*/
	if (SpiedBy) {
		SpiedBy = 0;
		if (Class->IsRadar) {
			Update_Radar_Spied();
		}
	}

	if (Class->IsCloakGenerator) {
		Disable_Cloak_Generator();
		CurrentCloakRadius = 1;
		Cloaking_AI(true);
	}

	if (Class->IsLaserFencePost) {
		Update_Laser_Fence_Connections(true);
	}

	Sound_Effect(Rule->CrumbleSound, PositionCoord, WORLD_EXPLOSION);

	if (Class->Width() >= 2 && Class->Height() >= 2) {
		if (Class->Width() > 2) {
			Random_Pick(0, Class->Width() - 2);
		}
		if (Class->Height() > 2) {
			Random_Pick(0, Class->Height() - 2);
		}
		if (Percent_Chance(50)) {
			SmudgeTypeClass::Scorch_The_Ground(PositionCoord.As_Cell(), 100, 100, true);
		} else {
			SmudgeTypeClass::Crater_The_Ground(PositionCoord.As_Cell(), 100, 100, true);
		}
	}

	while (*offset != REFRESH_EOL) {
		Coord pos;
		Coord coord(0,0,0);
		Cell cell = Render_Coord().As_Cell() + *offset++;

		/*
		**	If the building is destroyed, then lots of
		**	explosions occur.
		*/
		if (Percent_Chance(50)) {
			coord.Z = PositionCoord.Z;
			Coord ccoord = cell;
			pos = coord + Coord_Scatter(ccoord, CELL_LEPTON / 2);
			new AnimClass(Rule->SmallFire, pos, Random_Pick(0, 7), Random_Pick(1, 3));
			if (Percent_Chance(50)) {
				coord.Z = PositionCoord.Z;
				Coord ccoord = cell;
				pos = coord + Coord_Scatter(ccoord, CELL_LEPTON / 4);
				new AnimClass(Rule->LargeFire, pos, Random_Pick(0, 7), Random_Pick(1, 3));
			}
		}
		if (Class->Explosion.Count() > 0) {
			coord.Z = PositionCoord.Z;
			Coord ccoord = cell;
			pos = coord + Coord_Scatter(ccoord, CELL_LEPTON / 4);
			new AnimClass((Class->Explosion.Pick(Scen->RandomNumber())), pos, Random_Pick(0, 3), 1);
		}
	}

	if (Class->IsExploding) {
		static FacingType _facings[] = { FACING_N, FACING_E, FACING_S, FACING_W };
		for (i = 0; i < ARRAY_SIZE(_facings); i++) {
			Coord coord = Adjacent_Coord_With_Height(PositionCoord, _facings[i]);
			if (Map[coord].Overlay != OVERLAY_NONE) {
				if (OverlayTypes[Map[coord].Overlay]->IsExplosive) {
					if (AnimTypeClass const * anim = AnimCreate::Resolve_Indexed(AnimTypeClass::From_Name("FIRE3"), AnimTypes.Count() > 0 ? &AnimTypes[0] : nullptr, AnimTypes.Count())) {
						new AnimClass(anim, coord, Random_Pick(1, 3) + 3);
					}
				}
			}
		}
	}

	if (Storage.Get_Total_Amount() > 0 && Class != NULL && Class->Capacity > 0) {
		int const total_stored = Storage.Get_Total_Amount();
		int blue_stored = 0;
		for (int s = 0; s < Tiberiums.Count(); ++s) {
			if (Is_Blue_Tiberium_Type(Tiberiums[s])) {
				blue_stored += std::max(0, Storage.Get_Amount(s));
			}
		}
		ShaderFX::Tiberium_Storage_Rupture(Center_Coord(), total_stored, blue_stored, Class->Capacity, true, Class->IsRefinery);
	}

	while (Storage.Get_Total_Amount() != 0) {
		int slot = Storage.First_Used_Slot();
		Storage.Decrease_Amount(1, slot);
		House->Tiberium.Decrease_Amount(1, slot);
		Coord coord = Coord_Scatter(PositionCoord, Random_Pick(CELL_LEPTON, 3 * CELL_LEPTON), true);
		Map[coord].Place_Tiberium((TiberiumType)slot, 1);
	}

	if (Rule->ShakeScreen > 0) {
		shakes = Class->Cost_Of(House) / Rule->ShakeScreen;
		if (shakes > 0) {
			Shake_The_Screen(shakes, Class);
		}
	}

	if (Mission == MISSION_DECONSTRUCTION || Class->IsExploding) {
		CountDown = 0;
		Set_Rate(0);
	} else {
		CountDown = 8;
	}

	Strength = 0;

	/*
	**	A force destruction will not generate survivors.
	*/
	if (forced) {
		IsSurvivorless = true;
	}

	Drop_Debris(WhomToRepay);
}


/***********************************************************************************************
 * BuildingClass::Take_Damage -- Inflicts damage points upon a building.                       *
 *                                                                                             *
 *    This routine will inflict damage points upon the specified building.                     *
 *    It will handle the damage animation and building destruction. Use                        *
 *    this routine whenever a building is attacked.                                            *
 *                                                                                             *
 * INPUT:   damage   -- Amount of damage to inflict.                                           *
 *                                                                                             *
 *          distance -- The distance from the damage center point to the object's center point.*
 *                                                                                             *
 *          warhead  -- The kind of damage to inflict.                                         *
 *                                                                                             *
 *          source   -- The source of the damage. This is used to change targeting.            *
 *                                                                                             *
 *          forced   -- Is the damage forced upon the object regardless of whether it          *
 *                      is normally immune?                                                    *
 *                                                                                             *
 * OUTPUT:  true/false; Was the building destroyed?                                            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/21/1991     : Created.                                                                 *
 *   04/15/1994 JLB : Converted to member function.                                            *
 *   04/16/1994 JLB : Added warhead modifier to damage.                                        *
 *   06/03/1994 JLB : Added source of damage as target value.                                  *
 *   06/20/1994 JLB : Source is a base class pointer.                                          *
 *   11/22/1994 JLB : Shares base damage handler for techno objects.                           *
 *   07/15/1995 JLB : Power ratio gets adjusted.                                               *
 *=============================================================================================*/
ResultType BuildingClass::Take_Damage(int & damage, int distance, WarheadTypeClass const * warhead, TechnoClass * source, bool forced, bool no_crew)
{
	ResultType res = RESULT_NONE;
	int i;

	if (IsRubble || (Class->IsIndestructible && damage > 0)) {
		damage = 0;
		return(RESULT_NONE);
	}

	if (Friendly_Fire_Spares(damage, warhead, source, forced)) {
		damage = 0;
		return(RESULT_NONE);
	}

	if (this != source /*&& !Class->IsInsignificant*/) {

		float healthratio = HealthRatio;
		int shapenum = Shape_Number();

		if (source && !Considered_Vehicle()) {
			House->LATime = Frame;
			House->LAEnemy = source->Owner_HouseClass()->HeapID;
			Base_Is_Attacked(source);
			if (damage > 0) {
				DefenceResponse::Structure_Attacked(this, source);
			}
		}

		Cell const * offset = Occupy_List();

		/*
		**	Memorize who they used to be in radio contact with.
		*/
		TechnoClass *tech = Contact_With_Whom();

		if (Class->IsLaserFence && !forced) {
			return(RESULT_NONE);
		}

		if (Class->IsBridgeRepairHut && Class->IsImmune) {
			return(RESULT_NONE);
		}

		if (Class->IsFirestormWall && House->FirestormDefenseActivated) {
			// God mode keeps the wall's charge as it keeps any other structure's strength.
			if (Cheats::Turns_Away(Cheats::Is_On(House, CHEAT_GOD_MODE), damage, forced, source != NULL, source != NULL && source->House == House)) {
				damage = 0;
				return(RESULT_NONE);
			}
			for (i = 0; i < House->SuperWeapon.Count(); i++) {
				if (House->SuperWeapon[i]->Class->Type == SUPER_FIRESTORM) {
					double const drain = (warhead != NULL && !forced) ? (double)damage / warhead->DamageSplit : (double)damage;
					double delay = House->SuperWeapon[i]->Control - drain * Rule->DamageToFirestormDamageCoefficient;
					House->SuperWeapon[i]->Control = std::max<double>(0.0, delay);
					return(RESULT_NONE);
				}
			}
		}

		if (Strength != 0) {
			if (!forced) {
				Hurt_Garrison(damage, warhead, source);
			}

			/*
			**	Buried landmines are fragile once hit by a damaging close-range warhead:
			**	without setting forced=true (so immunity, Iron Curtain, God Mode, Truce,
			**	warhead kind modifiers, and damage splitting remain enforced), prevent
			**	close-range falloff and heavy/concrete armor from reducing positive
			**	warheads below their unarmored (ARMOR_NONE) close-range damage.
			*/
			int eff_damage = damage;
			int eff_distance = distance;
			bool landmine_floor = false;
			if (Class->IsLandmine && !forced && damage > 0 && warhead != NULL
				&& !warhead->IsEMEffect && !Class->IsImmune && !Is_Iron_Curtained()
				&& distance <= CELL_LEPTON_W) {
				double const cur_mod = warhead->Armor_Modifier(Class->Armor);
				double const floor_mod = std::max(cur_mod, warhead->Armor_Modifier(ARMOR_NONE));
				if (cur_mod > 0.0 && floor_mod > 0.0) {
					eff_distance = 0;
					if (cur_mod < floor_mod) {
						double const scaled = std::ceil(static_cast<double>(eff_damage) * (floor_mod / cur_mod));
						int const max_dmg = (Rule != NULL && Rule->MaxDamage > 0) ? Rule->MaxDamage : INT_MAX;
						eff_damage = (scaled >= static_cast<double>(max_dmg)) ? max_dmg : std::max(eff_damage, static_cast<int>(scaled));
					}
					landmine_floor = true;
				}
			}

			/*
			**	Perform the low level damage assessment.
			*/
			res = BASECLASS::Take_Damage(eff_damage, eff_distance, warhead, source, forced, no_crew);
			if (!landmine_floor || res != RESULT_NONE || eff_damage == 0) {
				damage = eff_damage;
			}
			if (!IsActive) {
				return(res);
			}
			switch (res) {

				case RESULT_ALREADY_DESTROYED:
					return(res);

				case RESULT_DESTROYED:
					Death_Announcement(source);
					SimCrowd::On_Building_Destroyed(this, source);

					/*
					 * A unit that is in radio contact with this building (e.g., docked
					 * on it) is destroyed along with it if it is close enough.
					 * Otherwise it is told to get out of the way.
					 */
					if (tech != NULL) {
						if (::Distance(Center_Coord(), tech->Center_Coord()) < CELL_LEPTON && !Cheats::Spares(tech) && !tech->Class_Of()->IsImmune) {
							int strength = tech->Strength;
							tech->Take_Damage(strength, 0, Rule->C4Warhead, NULL, true, true);
						} else {
							Transmit_Message(RADIO_RUN_AWAY, tech);
							tech->NearbyObject = NULL;
						}
					}

					if (LightSource != NULL) {
						LightSource->Disable(false);
					}

					Do_Destruction(tech, source, forced, offset);

					if (LeaveRubble::Should_Convert_On_Death(Class->LeaveRubble, IsRubble)) {
						Turn_Into_Rubble();
					} else if (CountDown > 0) {
						Delete_Me();
					}

					break;

				case RESULT_HALF:
					if (ParticleSystems[2] != NULL) {
						ParticleSystems[2]->SpawnFrames *= 1.5f;
					}
					// Fall into next case.

				case RESULT_MAJOR:
					Sound_Effect(Rule->BlowupSound, PositionCoord, WORLD_EXPLOSION);
					if (!BuildingFlame::Should_Block_Spawn(Rule->BuildingFlameSpawnBlockFrames, LastFlameSpawnFrame, (int)Frame)) {
						bool spawned_flame = false;
						while (*offset != REFRESH_EOL) {
							Cell cell = Cell(*offset++) + PositionCell;
							AnimClass * anim = NULL;

							Coord coord(cell);
							coord.Z = Map.Get_Height_GL(coord);
							/*
							**	Show pieces of fire to indicate that a significant change in
							**	damage level has occurred.
							*/
							if (warhead != NULL && warhead->IsSparky) {
								switch (Random_Pick(0, 5+Class->Width()+Class->Height())) {
									case 0:
										break;

									case 1:
									case 2:
									case 3:
									case 4:
									case 5:
										anim = new AnimClass(Rule->OnFire.Pick(0), Coord_Scatter(coord, 3 * CELL_LEPTON / 8), 0, Random_Pick(1, 3));
										break;

									case 6:
									case 7:
									case 8:
										anim = new AnimClass(Rule->OnFire.Pick(1), Coord_Scatter(coord, 3 * CELL_LEPTON / 8), 0, Random_Pick(1, 3));
										break;

									case 9:
										anim = new AnimClass(Rule->OnFire.Pick(2), Coord_Scatter(coord, 3 * CELL_LEPTON / 8), 0, 1);
										break;

									default:
										break;
								}
							} else {
								if (Percent_Chance(50)) {
									/*
									**	Building may catch on fire, but only if it wasn't a
									**	renovator that caused the damage.
									*/
									if (source == NULL || !source->Is_Renovator()) {
										anim = new AnimClass(Rule->SmallFire, Coord_Scatter(coord, 3 * CELL_LEPTON / 8), Random_Pick(0, 7), Random_Pick(1, 3));
									}
								}
							}
							/*
							**	If the animation was created, then attach it to the building.
							*/
							if (anim && anim->IsActive) {
								spawned_flame = true;
								anim->Attach_To(this);
							}
						}
						LastFlameSpawnFrame = BuildingFlame::Updated_Last_Spawn_Frame(Rule->BuildingFlameSpawnBlockFrames, LastFlameSpawnFrame, (int)Frame, spawned_flame);
					}
					break;

				case RESULT_NONE:
					break;

				case RESULT_LIGHT:
					break;
			}
		}

		if (!IsActive) {
			return(RESULT_DESTROYED);
		}

		if (source && res != RESULT_NONE) {
			// --- base-2442 ---
			AIBaseControl::Note_Damaged(this, source);
			// --- base-2442 end ---

			/*
			**	If any damage occurred, then inform the house of this fact. If it is the player's
			**	house, it might announce this fact.
			*/
			if (!Class->IsInsignificant && !Considered_Vehicle()) {
				House->Attacked(this);
			} else {
				Announce_Structure_Attacked(this, source);
			}

			/*
			**	Save the type of the house that's doing the damage, so if the building burns
			**	to death credit can still be given for the kill
			*/
			WhoLastHurtMe = source->Owner_HouseClass()->HeapID;

			/*
			**	When certain buildings are hit, they "snap out of it" and
			**	return fire if they are able and allowed.
			*/
			if (CurrentMission != MISSION_DECONSTRUCTION &&
				!House->Is_Ally(source) &&
				PrimaryWeapon != NULL && PrimaryWeapon->Bullet != NULL &&
				!PrimaryWeapon->Bullet->IsAntiAircraft &&
				(TarCom == NULL || !In_Range(TarCom))) {

				if (Has_Weapon_That_May_Hit_Layer(source) && (!House->Is_Human_Player() || Rule->IsSmartDefense)) {
					Assign_Target(source);
				} else {

					/*
					**	Generate a random rotation effect since there is nothing else that this
					**	building can do.
					*/
					if (!PrimaryFacing.Is_Rotating()) {
						PrimaryFacing.Set_Desired(Random_Dir(DIR_N, DIR_MAX));
					}
				}
			}
		}

		if (res != RESULT_NONE) {
			Set_Anim_Damage_State(HealthRatio <= Rule->ConditionYellow);
			if (IsActive && res != RESULT_DESTROYED && Class->CanBeOccupied && Cargo.How_Many() > 0 && Get_Health_Ratio() <= Rule->ConditionRed) {
				Evacuate_Garrison();
			}
		}

		if (shapenum != Shape_Number()) {
			IsToDisplay = true;
		}
	}

	return(res);
}


/// <summary>
/// Initializes the building to its starting condition.
/// This routine brings the building up to full strength and ammunition, registers it
/// with the owning house, and settles whether it will ever be allowed to sell -- a
/// structure with no buildup animation cannot be taken down again.
/// </summary>
void BuildingClass::Init(void)
{
	BASECLASS::Init();
	if (House != NULL) {
		WhoLastHurtMe = House->Class->House;
		House->Tracking_Add(this);
	}
	if (Class != NULL) {
		Strength = Class->MaxStrength;
		Ammo = Class->MaxAmmo;
		PrimaryFacing.Set_ROT(Class->ROT);

		/*
		**	If the building could never be built, then it can never be sold either. This
		**	is due to the lack of buildup animation.
		*/
		bool has_buildup = (Class->Get_Buildup_Data() != NULL);
		if (!has_buildup && !Class->BuildupFilename.empty() && Scen != NULL) {
			char mk_name[MAX_PATH] = {};
			char mk_fallback[MAX_PATH] = {};
			if (Class->IsTheater) {
				_makepath(mk_name, NULL, NULL, Class->BuildupFilename, Theater_Art_Suffix(Class->BuildupFilename, Scen->Theater));
				_makepath(mk_fallback, NULL, NULL, Class->BuildupFilename, Theater_Art_Suffix(Class->BuildupFilename, THEATER_TEMPERATE));
			} else {
				_makepath(mk_name, NULL, NULL, Class->BuildupFilename, ".SHP");
				Class->Theater_Naming_Convention(mk_name, Scen->Theater);
				_makepath(mk_fallback, NULL, NULL, Class->BuildupFilename, ".SHP");
				Class->Theater_Naming_Convention(mk_fallback, THEATER_TEMPERATE);
			}
			has_buildup = (ShpMeta::Find_Loaded(mk_name, mk_fallback) != nullptr);
		}
		if (!has_buildup) {
			IsAllowedToSell = false;
		} else {
			HasBuildupData  = true;
		}
	}
}


/***********************************************************************************************
 * BuildingClass::Drop_Debris -- Drops rubble when building is destroyed.                      *
 *                                                                                             *
 *    This routine is called when a building is destroyed. It handles                          *
 *    placing the rubble down.                                                                 *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/14/1994 JLB : Created.                                                                 *
 *   06/13/1995 JLB : Added smoke and normal infantry survivor possibility.                    *
 *   07/16/1995 JLB : Survival rate depends on if captured or sabotaged.                       *
 *=============================================================================================*/
void BuildingClass::Drop_Debris(AbstractClass * source)
{
	Cell const * offset;
	Cell cell;

	/*
	**	Generate random survivors from the destroyed building.
	*/
	cell = PositionCell;
	offset = Occupy_List();
	int odds = 2;
	if (WhomToRepay != NULL) odds -= 1;
	if (IsCaptured) odds += 6;
	int count = How_Many_Survivors();
	if (count == 0) return;
	while (*offset != REFRESH_EOL) {
		Cell	newcell;

		newcell = cell + *offset++;
		CellClass const * cellptr = &Map[newcell];

		/*
		**	Infantry could run out of a destroyed building.
		*/
		if (!House->IsToDie && count > 0) {
			InfantryClass * i = NULL;

			if (Random_Pick(0, odds) == 1) {
				i = NULL;
				const InfantryTypeClass * typ = Crew_Type();
				if (typ != NULL) i = new InfantryClass(typ, House);
				if (i != NULL) {
					DebugString("Creating survivor type '%s' from building type '%s'\n", i->Class->GivenName.c_str(), Class->GivenName.c_str());
					if (HasBuildupData && i->Class->IsNominal) i->IsTechnician = true;
					ScenarioInit++;
					Coord newcoord = Coord(newcell) + Coord(0, 36, 0);
					newcoord = Map[newcoord].Closest_Free_Spot(newcoord);

					if (newcoord != COORD_NONE && i->Unlimbo(newcoord, DIR_N)) {
						DebugString("Survivor unlimbo OK\n");
						count--;
						i->Strength = Random_Pick(5, (int)i->Class->MaxStrength);
						i->Scatter(COORD_NONE, true);
						if (source != NULL && !House->Is_Ally(source)) {
							i->Assign_Mission(MISSION_ATTACK);
							i->Assign_Target(source);
						} else {
							if (House->Is_Human_Player()) {
								i->Assign_Mission(MISSION_MOVE);
							} else {
								i->Assign_Mission(MISSION_HUNT);
							}
						}
					} else {
						delete i;
					}
					ScenarioInit--;
				}
			}
		}

		/*
		**	Smoke and fire only appear on terrestrail cells. They should not appear on
		**	rivers, clifs, or water cells.
		*/
		if (cellptr->Is_Clear_To_Move(SPEED_TRACK, true, true)) {

			/*
			**	Possibly add some smoke rising from the ashes of the building.
			*/
			/*switch (Random_Pick(0, 5)) {
				case 0:
				case 1:
				case 2:
					new AnimClass(ANIM_SMOKE_M, Coord_Scatter(newcell.As_Coord(), 5 * CELL_LEPTON / 16, false), Random_Pick(0, 5), Random_Pick(1, 2));
					break;

				default:
					break;
			}*/

			/*
			**	The building always scars the ground in some fashion.
			*/
			if (Percent_Chance(50)) {
				SmudgeTypeClass::Scorch_The_Ground(Coord_Scatter(newcell, CELL_LEPTON / 2, false).As_Cell());
			} else {
				SmudgeTypeClass::Crater_The_Ground(Coord_Scatter(newcell, CELL_LEPTON / 2, false).As_Cell());
			}
		}
	}
}


/***********************************************************************************************
 * BuildingClass::Active_Click_With -- Handles clicking on the map while the building is selected.*
 *                                                                                             *
 *    This interface routine handles when the player clicks on the map while this building     *
 *    is currently selected. This is used to assign an override target to a turret or          *
 *    guard tower.                                                                             *
 *                                                                                             *
 * INPUT:   target   -- The target that was clicked upon.                                      *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/28/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool BuildingClass::Active_Click_With(ActionType action, ObjectClass * object, bool)
{
	if (action == ACTION_ATTACK) {
		if (object != NULL) {
			Player_Assign_Mission(MISSION_ATTACK, object);
			return(true);
		}
		return(true);
	}

	if (action == ACTION_SELF) {
		if (Class->CanBeOccupied && Cargo.How_Many() > 0) {
			Player_Assign_Mission(MISSION_UNLOAD);
			return(true);
		}
		if (BuildingLight_Mode_Order(this)) {
			return(true);
		}
		if (Class->Is_Factory() && !ProductionFaction::Uses_Per_Factory_Queue(House->Has_Build_Queues(), Class->ToBuild)) {
			OutList.push_back(EventClass(Owner(), EventClass::PRIMARY, TargetClass(this)));
			return(true);
		}
		return(true);
	}

	if (action == ACTION_MOVE) {
		OutList.push_back(EventClass(Owner(), EventClass::ARCHIVE, TargetClass(this), TargetClass(object)));
		if (Is_Move_Override() && House == PlayerPtr) {
			Speak(VOX_RALLY_POINT_SET);
		}
		return(true);
	}

	if (action == ACTION_RALLY_TO_POINT) {
		// The owner hears the rally point confirmed; the line is silent outside the Definitive ruleset (vox.hh).
		if (Assign_Rally_Point(object->Center_Coord().As_Cell()) && House == PlayerPtr) {
			Speak(VOX_RALLY_POINT_SET);
		}
		return(true);
	}

	return(true);
}


/***********************************************************************************************
 * BuildingClass::Active_Click_With -- Handles cell selection for buildings.                   *
 *                                                                                             *
 *    This routine really only serves one purpose -- to allow targeting of the ground for      *
 *    buildings that are equipped with weapons.                                                *
 *                                                                                             *
 * INPUT:   action   -- The requested action to perform.                                       *
 *                                                                                             *
 *          cell     -- The cell location to perform the action upon.                          *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/04/1995 JLB : Created.                                                                 *
 *   10/04/1995 JLB : Handles construction yard undeploy to move logic.                        *
 *=============================================================================================*/
bool BuildingClass::Active_Click_With(ActionType action, Cell const & cell, bool)
{
	if (action == ACTION_ATTACK) {
		Player_Assign_Mission(MISSION_ATTACK, &Map[cell]);
		return(true);
	}

	if (action == ACTION_MOVE && (!Class->IsConstructionYard || Can_Redeploy_Yard())) {
		if (Class->UndeploysInto != NULL) {
			Assign_Rally_Point(cell);
			OutList.push_back(EventClass(Owner(), EventClass::SELL, TargetClass(this)));
			if (Considered_Vehicle()) {
				UnitChatter::Note_Order(this, MISSION_MOVE, NULL, &Map[cell]);
				if (AllowVoice) {
					Response_Move();
				}
			}
		}
		return(true);
	}

	if (action == ACTION_RALLY_TO_POINT) {
		if (Assign_Rally_Point(cell) && House == PlayerPtr) {
			Speak(VOX_RALLY_POINT_SET);
		}
		return(true);
	}

	return(true);
}


/// <summary>
/// Assigns the rally point for the units this building produces.
/// The cell asked for is nudged to somewhere the produced object could actually reach,
/// and the result is submitted to the event queue rather than stored directly, so that
/// every machine in the game agrees on where the rally point ended up.
/// </summary>
/// <param name="cell">The map cell designated as the rally point.</param>
/// <returns>bool; Was a rally point submitted? The construction yard's own-centre fallback does not count.</returns>
bool BuildingClass::Assign_Rally_Point(Cell const & cell)
{
	SpeedType speed = SPEED_FOOT;
	MZoneType mzone = MZONE_NORMAL;

	bool underbridge = Map[cell].IsUnderBridge;

	if (Class->ToBuild == RTTI_AIRCRAFTTYPE) {
		speed = SPEED_WINGED;
		mzone = MZONE_FLYER;
	}

	int zone = Map.Get_Cell_Zone(Get_Coord().As_Cell(), mzone, underbridge);

	Cell nearbyloc = Map.Nearby_Location(cell, speed, zone, mzone, underbridge);

	if (nearbyloc != CELL_NONE) {
		OutList.push_back(EventClass(Owner(), EventClass::ARCHIVE, TargetClass(this), TargetClass(&Map[nearbyloc])));
		return(true);
	}
	if (Class->IsConstructionYard && Can_Redeploy_Yard()) {
		OutList.push_back(EventClass(Owner(), EventClass::ARCHIVE, TargetClass(this), TargetClass(&Map[Center_Coord()])));
	}
	return(false);
}


/***********************************************************************************************
 * BuildingClass::Assign_Target -- Assigns a target to the building.                           *
 *                                                                                             *
 *    Assigning of a target to a building makes sense if the building is one that can attack.  *
 *    This routine would be used to assign the attack target to a turret or guard tower.       *
 *                                                                                             *
 * INPUT:   target   -- The target that was clicked on while this building was selected.       *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/28/1994 JLB : Created.                                                                 *
 *   11/02/1994 JLB : Checks for range before assigning target.                                *
 *=============================================================================================*/
void BuildingClass::Assign_Target(AbstractClass * target)
{
	if (target != TarCom) {
		IsTargetOrdered = false;
	}
	if (CurrentMission == MISSION_DECONSTRUCTION) {
		if (target != NULL) {
			target = NULL;
		}
	} else {
		if (target != NULL && PrimaryWeapon != NULL && PrimaryWeapon->Bullet != NULL && !PrimaryWeapon->Bullet->IsAntiAircraft && !In_Range(target)) {
			target = NULL;
			BASECLASS::Assign_Target(target);
			if (Class->IsTickTank || Class->IsArtillary || Class->IsJuggernaut) {
				if (!House->Is_Human_Player() && !Is_Immobilized() && Class->UndeploysInto != NULL) {
					Assign_Mission(MISSION_DECONSTRUCTION);
					Commence();
				}
			}
			return;
		}
	}
	BASECLASS::Assign_Target(target);
}


// Nearest legal spot within a few cells of the base centre, ignoring base spacing; CELL_NONE if there is none.
static Cell AI_Fallback_Placement(HouseClass * house, BuildingTypeClass * type)
{
	Cell center = house->Base.PlacementCenter;
	if (center == Cell(0, 0)) {
		center = house->Center.As_Cell();
	}
	// --- base-2442 ---
	center = AIBaseControl::Placement_Anchor(house, type, center);
	// --- base-2442 end ---
	if (!Map.In_Radar(center)) {
		return(CELL_NONE);
	}
	int const base_height = Map[center].Height;
	// --- base-2442 ---
	Cell layout_fallback = CELL_NONE;
	bool layout_skipped = false;
	// --- base-2442 end ---
	for (int radius = 1; radius <= AIEconomy::PLACEMENT_FALLBACK_RADIUS; radius++) {
		for (int index = 0; index < AIEconomy::Ring_Cell_Count(radius); index++) {
			int dx = 0;
			int dy = 0;
			AIEconomy::Ring_Cell(radius, index, dx, dy);
			Cell pos(center.X + dx, center.Y + dy);
			if (Map.In_Radar(pos) && type->Legal_Placement(pos, house) && abs(base_height - Map[pos].Height) < 3 && house->Can_Build_Here(type, pos)) {
				// --- base-2442 ---
				if (AIBaseControl::Layout_Rejects_Placement(house, type, pos)) {
					if (layout_fallback == CELL_NONE) {
						layout_fallback = pos;
					}
					layout_skipped = true;
					continue;
				}
				if (layout_skipped) {
					AIBaseControl::Note_Layout_Skip(house, type, pos);
				}
				// --- base-2442 end ---
				return(pos);
			}
		}
	}
	// --- base-2442 ---
	if (layout_fallback != CELL_NONE) {
		return(layout_fallback);
	}
	// --- base-2442 end ---
	return(CELL_NONE);
}


// Where_To_Place_Building reports no room as Cell(0,0), which Coord() turns into a real coordinate rather than COORD_NONE.
static Coord AI_Placement_Coord(HouseClass * house, BuildingTypeClass * type)
{
	Cell cell = house->Where_To_Place_Building(type, HouseClass::Base_Cell_Weight_By_Distance, -1);
	// A base plan the map made keeps the original search and the original failure.
	if (!AIFix::Placement_Fallback() || Scen->Is_Campaign_Base_AI()) {
		return(Coord(cell));
	}
	if (cell == CELL_NONE) {
		cell = AI_Fallback_Placement(house, type);
		if (cell == CELL_NONE) {
			AI_Log(house, "build: no room for %s, structure refunded", (char const *)type->IniName);
		} else {
			AI_Log(house, "build: fallback search found a spot for %s at %d,%d", (char const *)type->IniName, (int)cell.X, (int)cell.Y);
		}
	}
	return(cell == CELL_NONE ? COORD_NONE : Coord(cell));
}


// Takes a node that fits nowhere out of the way of the plan. A factory or refinery goes to the back
// to be tried again, since dropping it would end that production for the match.
static void AI_Shelve_Node(HouseClass * house, BaseNodeClass * node)
{
	StructType const type = node->Type;
	house->Base.Nodes.Delete_Index(house->Base.Nodes.ID(node));
	if (type >= STRUCT_FIRST && (BuildingTypes[type]->Is_Factory() || BuildingTypes[type]->IsRefinery)) {
		house->Base.Nodes.Add(BaseNodeClass(type, Cell(0, 0)));
		AI_Log(house, "build: %s goes to the back of the plan", (char const *)BuildingTypes[type]->IniName);
	}
}


/***********************************************************************************************
 * BuildingClass::Exit_Object -- Initiates an object to leave the building.                    *
 *                                                                                             *
 *    This function is used to cause an object to exit the building. It is called when a       *
 *    factory produces a vehicle or other mobile object and that object needs to exit the      *
 *    building to join the ranks of a regular unit. Typically, the object is placed down on    *
 *    the map such that it overlaps the building and then it is given a movement order so that *
 *    it will move to an adjacent free cell.                                                   *
 *                                                                                             *
 * INPUT:   base  -- Pointer to the object that is to exit the building.                       *
 *                                                                                             *
 * OUTPUT:  Returns the success rating for the exit attempt;                                   *
 *             0  = complete failure (refund money please)                                     *
 *             1  = temporarily prevented (try again later please)                             *
 *             2  = successful                                                                 *
 *                                                                                             *
 * WARNINGS:   The building is placed in radio contact with the object. The object is in a     *
 *             tethered condition. This condition will be automatically broken when the        *
 *             object reaches the adjacent square.                                             *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   11/28/1994 JLB : Created.                                                                 *
 *   04/10/1995 JLB : Handles building production by computer.                                 *
 *   06/17/1995 JLB : Handles refinery exit.                                                   *
 *=============================================================================================*/
int BuildingClass::Exit_Object(TechnoClass * base)
{
	if (!base) return(0);

	// Hospitals and armories also release existing units through this path.
	if (base->TClass && Class->ToBuild == base->TClass->RTTI && !Class->IsHospital && !Class->IsArmory) {
		ProductionFaction::Inherit(*base, *this);
	}

	/*
	**	A unit exiting a building is always considered to be "locked". That means, it
	**	will be considered as to have legally entered the visible map domain.
	*/
	base->IsLocked = true;

	/*
	**	Find a good cell to unload the object to. The object, probably a vehicle
	**	will drive/walk to the adjacent free cell.
	*/
	Cell cell;

	switch (base->Fetch_RTTI()) {

		case RTTI_AIRCRAFT:

			House->Update_Production_Mode(RTTI_AIRCRAFT);
			House->BuildAircraft = AIRCRAFT_NONE;

			if (Has_Free_Dock() || IonStormClass::Is_Ion_Storm_Active()) {
				AircraftClass * air = (AircraftClass *)base;

				air->Set_Height(0);
				ScenarioInit++;

				if (IonStormClass::Is_Ion_Storm_Active()) {
					Cell nearby = air->Nearby_Location(this);
					if (air->Unlimbo(Coord(nearby, 0), air->Pose_Dir())) {
						ScenarioInit--;
						return(2);
					}
				} else {
					int const slot = Is_Multi_Dock() ? Find_Free_Dock_Slot() : 0;
					Coord const spawn_coord = Is_Multi_Dock() ? Docking_Coord_For_Slot(slot) : Docking_Coord();
					Dir256 const spawn_dir = Class->IsAirstrip
						? (Is_Multi_Dock()
							? Dir256(HTOL::Stand_Parking_Facing_Dir256(DirType(Class->RunwayFacing).As_Dir256()))
							: DirType(Class->RunwayFacing).As_Dir256())
						: air->Pose_Dir();
					// Unlimbo runs the aircraft's idle logic, which otherwise sends an unassigned HTOL craft back to base.
					bool const reserve_bay = Is_Multi_Dock() && Class->IsAirstrip && air->Class->IsHTOL;
					if (reserve_bay && !Establish_Dock_Contact(air, slot)) {
						ScenarioInit--;
						return(1);
					}
					if (air->Unlimbo(spawn_coord, spawn_dir)) {
						if (Is_Multi_Dock()) {
							Establish_Dock_Contact(air, slot);
							Transmit_Message(RADIO_TETHER, air);
						} else {
							Transmit_Message(RADIO_HELLO, air);
							Transmit_Message(RADIO_TETHER);
						}

						if (ArchiveTarget != NULL) {
							air->Assign_Destination(ArchiveTarget);
							air->Assign_Mission(MISSION_MOVE);
						}
						ScenarioInit--;
						return(2);
					}
					if (reserve_bay) {
						air->Transmit_Message(RADIO_OVER_OUT);
					}
				}
				ScenarioInit--;

			} else {

				/*
				 * The aircraft has a pad to land on, so spawn it at the edge of the
				 * visible map and let it fly in.
				 */
				int x = Map.LocalRect.X;
				cell = Cell(x, -x) + Cell(1, Map.PlayRect.Width) + Cell(Map.LocalRect.Y, Map.LocalRect.Y);

				Cell diff;
				diff = Center_Coord().As_Cell() - cell;

				if (diff.X - diff.Y > Map.LocalRect.Width) {
					cell = Cell(cell.X - 1, cell.Y) + Cell(Map.LocalRect.Width, -Map.LocalRect.Width);
				} else {
					cell = Cell(cell.X - 1, cell.Y);
				}

				Cell spawncell = cell;
				if (RuleGate::Start_Side_Arrivals()) {
					Cell const entry = SuperClass::Support_Arrival_Cell(House, Center_Coord().As_Cell());
					spawncell = Adjacent_Cell(entry, FacingType(Random_Pick(0, FACING_COUNT - 1)));
					if (!Map.In_Radar(spawncell)) {
						spawncell = entry;
					}
				} else {
					int random = Random_Pick(0, Map.LocalRect.Height);
					spawncell = spawncell + Cell(random, random);
				}

				ScenarioInit++;
				AircraftClass * air = (AircraftClass *)base;
				Coord spawn_pos(spawncell, 0);
				Dir256 spawn_dir = DIR_N;
				if (air->Class->IsHTOL) {
					spawn_pos.Z = Map.Get_Height_GL(spawn_pos) + air->Class->Flight_Level();
					spawn_dir = ::Direction(spawn_pos, Center_Coord()).As_Dir256();
				}
				if (base->Unlimbo(spawn_pos, spawn_dir)) {
					if (air->Class->IsHTOL) {
						air->Set_Height_AGL(air->Class->Flight_Level());
					}
					if (ArchiveTarget != NULL) {
						base->Assign_Destination(ArchiveTarget);
						base->Assign_Mission(MISSION_MOVE);
					} else if (air->Class->IsHTOL) {
						air->ArchiveTarget = this;
						base->Assign_Destination(&Map[Center_Coord()]);
						base->Assign_Mission(MISSION_MOVE);
					} else {
						cell = base->Nearby_Location(this);
						if (cell != CELL_NONE) {
							base->Assign_Destination(&Map[cell]);
							base->Assign_Mission(MISSION_MOVE);
						} else {
							base->Assign_Destination(NULL);
							base->Assign_Mission(MISSION_MOVE);
						}
					}
					ScenarioInit--;
					return(2);
				}
				ScenarioInit--;
			}
			break;

		case RTTI_INFANTRY:
		case RTTI_UNIT:

			// The end of the buildup breaks the radio contact and replaces the mission that an exit starts.
			if (Mission == MISSION_CONSTRUCTION || MissionQueue == MISSION_CONSTRUCTION) {
				return(1);
			}

			if (!Class->IsHospital) {

				/*
				 * If a unit is already exiting and this building doesn't allow more than
				 * one exit at a time, then refuse the exit attempt for now.
				 */
				if (!Class->IsArmory && !Class->IsWeaponsFactory && In_Radio_Contact()) {
					return(1);
				}
			}

			if (!Class->IsHospital && !Class->IsArmory) {
				House->Update_Production_Mode(base->Fetch_RTTI());

				if (base->Fetch_RTTI() == RTTI_UNIT) {
					House->BuildUnit = UNIT_NONE;
				}
				if (base->Fetch_RTTI() == RTTI_INFANTRY) {
					House->BuildInfantry = INFANTRY_NONE;
				}
			}

			if (!Class->IsRefinery && !Class->IsWeeder) {

				if (Class->IsWeaponsFactory) {

					base->ArchiveTarget = ArchiveTarget;

					if (Mission == MISSION_UNLOAD) {
						for (int index = 0; index < Buildings.Count(); index++) {
							BuildingClass * bldg = Buildings[index];
							if (bldg->House == House && bldg->Class == Class && bldg != this && bldg->Mission == MISSION_GUARD && !bldg->Factory) {
								FactoryClass * temp = Factory;
								bldg->Factory = Factory;
								Factory = NULL;
								int retval = (bldg->Exit_Object(base));
								bldg->Factory = NULL;
								Factory = temp;
								return(retval);
							}
						}
						return(1);	// fail while we're still unloading previous
					}
					ScenarioInit++;
					if (base->Unlimbo(Exit_Coord(), DIR_E)) {
						base->Mark(MARK_UP);
						base->Set_Coord(Exit_Coord());
						base->Mark(MARK_DOWN);
						Transmit_Message(RADIO_HELLO, base);
						Transmit_Message(RADIO_TETHER);
						Assign_Mission(MISSION_UNLOAD);
						ScenarioInit--;
						return(2);
					}

				} else if (Class->ToBuild != RTTI_INFANTRYTYPE && !Class->IsHospital && !Class->IsArmory) {

					Cell exitcell = Find_Exit_Cell(base);
					if (exitcell == CELL_NONE) {
						return(0);
					}

					Dir256 dir = ::Direction(Center_Coord(), Coord(exitcell)).As_Dir256();

					Cell to = exitcell;
					cell = Get_Cell();
					int x = cell.X;
					if (to.X >= x + Class->Width()) {
						to.X -= 1;
					} else if (to.X < cell.X) {
						to.X += 1;
					}
					int y = cell.Y;
					if (to.Y >= y + Class->Height()) {
						to.Y -= 1;
					} else if (to.Y < cell.Y) {
						to.Y += 1;
					}

					/*
					 * The barracks types have a special exit door location that the
					 * exiting object should be placed at.
					 */
					Coord exitcoord = Coord(to, 0);
					if (Class->IsGDIBarracks) {
						if (exitcell.X == x + 1 && exitcell.Y == y + 2) {
							exitcoord = exitcoord + Class->ExitCoordinate;
						}
					}
					if (Class->IsNODBarracks && exitcell.X == x + 2 && exitcell.Y == y + 2) {
						exitcoord = exitcoord + Class->ExitCoordinate;
					}

					if (!Class->IsWeaponsFactory && Class->DoorAnim != NULL && Class->ToBuild == RTTI_UNITTYPE) {
						if (!Door.Is_Door_Open()) {
							if (!Door.Is_Door_Opening()) {
								Door.Open_Door(Class->DeployTime);
								IsToDisplay = true;
							}
							return(1);
						}
					}

					ScenarioInit++;
					if (base->Unlimbo(exitcoord, dir)) {

						if (!Class->IsWeaponsFactory && Class->DoorAnim != NULL && !Door.Is_Door_Open()) {
							Door.Open_Door(Class->DeployTime);
							IsToDisplay = true;
						}

						base->Assign_Mission(MISSION_MOVE);
						base->Assign_Destination(&Map[exitcell]);

						/*
						 * When the computer produces a unit, it has the unit guard an
						 * area around the spot it should head to.
						 */
						if (!House->Is_Human_Player()) {
							base->Assign_Mission(MISSION_GUARD_AREA);

							cell = House->Where_To_Go((FootClass *)base);
							if (cell != CELL_NONE && Class->ToBuild != RTTI_NONE) {
								base->Assign_Archive_Target(&Map[cell]);
								((FootClass *)base)->Queue_Navigation_List(&Map[cell]);
							} else {
								base->Assign_Archive_Target(NULL);
							}
						} else if (Class->ToBuild == RTTI_UNITTYPE && RuleGate::Generic_Exit_Moves_On()) {

							// A vehicle left on the exit ring takes a cell the next one needs, and a full ring refunds it.
							FootClass * foot = (FootClass *)base;
							if (Rule->IsHarvesterAutoSeek && base->RTTI == RTTI_UNIT) {
								UnitClass * unit = static_cast<UnitClass *>(base);
								if (unit->Class->IsToHarvest || unit->Class->IsToVeinHarvest) {
									AbstractClass * rally = ArchiveTarget;
									CellClass const * rally_cell = (rally != NULL && rally->RTTI == RTTI_CELL) ? static_cast<CellClass const *>(rally) : NULL;
									bool const match = (rally_cell != NULL) && HarvesterExit::Matches_Resource_Rally(
										unit->Class->IsToHarvest,
										unit->Class->IsToVeinHarvest,
										rally_cell->Land_Type() == LAND_TIBERIUM,
										rally_cell->Land_Type() == LAND_WEEDS);
									unit->Assign_Mission(MISSION_HARVEST);
									if (match) {
										unit->Queue_Navigation_List(rally);
									} else {
										unit->Assign_Archive_Target(NULL);
									}
									ScenarioInit--;
									return(2);
								}
							}
							if (ArchiveTarget != NULL) {
								foot->Queue_Navigation_List(ArchiveTarget);
							} else {
								Cell beyond(exitcell.X + 2 * (exitcell.X - to.X), exitcell.Y + 2 * (exitcell.Y - to.Y));
								if (!Map.In_Radar(beyond)) {
									beyond = exitcell;
								}
								TechnoTypeClass const * ttype = base->Techno_Type_Class();
								Cell clear = Map.Nearby_Location(beyond, ttype->Speed, Map.Get_Cell_Zone(exitcell, ttype->MZone), ttype->MZone);
								if (clear != CELL_NONE && clear != exitcell) {
									foot->Queue_Navigation_List(&Map[clear]);
								}
							}
						}

						ScenarioInit--;
						return(2);
					}

				} else {

					base->ArchiveTarget = ArchiveTarget;
					Coord exitcoord;

					Cell exitcell = Find_Exit_Cell(base);
					if (exitcell == CELL_NONE) {
						return(0);
					}

					Coord exitcellcoord(exitcell);
					Dir256 dir = ::Direction(Center_Coord(), exitcellcoord).As_Dir256();

					Cell to = exitcell;
					cell = Get_Cell();
					int x = cell.X;
					if (to.X >= x + Class->Width()) {
						to.X -= 1;
					} else if (to.X < cell.X) {
						to.X += 1;
					}
					int y = cell.Y;
					if (to.Y >= y + Class->Height()) {
						to.Y -= 1;
					} else if (to.Y < cell.Y) {
						to.Y += 1;
					}

					/*
					 * The barracks types have a special exit door location that the
					 * exiting object should be placed at.
					 */
					exitcoord = Coord(to, 0);
					if (Class->IsGDIBarracks) {
						if (exitcell.X == x + 1 && exitcell.Y == y + 2) {
							exitcoord = exitcoord + Class->ExitCoordinate;
						}
					}
					if (Class->IsNODBarracks && exitcell.X == x + 2 && exitcell.Y == y + 2) {
						exitcoord = exitcoord + Class->ExitCoordinate;
					}

					ScenarioInit++;
					if (base->Unlimbo(exitcoord, dir)) {
						if (exitcell.X == x + 2 && exitcell.Y == y + 2) HandStairs::Note(*this, *base);
						if (exitcell.X == x + 1 && exitcell.Y == y + 2) Building3D::Note_Barracks_Exit(*this, *base);

						if (((FootClass *)base)->NavCom != NULL) {
							base->ArchiveTarget = ((FootClass *)base)->NavCom;
						}

						InfantryClass * flying_jumpjet = NULL;
						if (base->Fetch_RTTI() == RTTI_INFANTRY && base->ArchiveTarget != NULL) {
							InfantryClass * infantry = (InfantryClass *)base;
							if (infantry->Class->IsJumpJet &&
								infantry->Should_JumpJet_Fly(infantry->Get_Coord().As_Cell(), base->ArchiveTarget->Center_Coord().As_Cell())) {
								flying_jumpjet = infantry;
							}
						}

						base->Assign_Mission(MISSION_MOVE);
						if (flying_jumpjet == NULL) {
						base->Assign_Destination(&Map[exitcell]);
						}

						/*
						 * When the computer produces infantry, it has the infantry guard
						 * an area around the spot it should head to.
						 */
						if (!House->Is_Human_Player()) {
							base->Assign_Mission(MISSION_GUARD_AREA);

							cell = House->Where_To_Go((FootClass *)base);
							if (cell != CELL_NONE && Class->ToBuild != RTTI_NONE) {
								base->ArchiveTarget = &Map[cell];
								((FootClass *)base)->Queue_Navigation_List(&Map[cell]);
							} else {
								base->Assign_Archive_Target(NULL);
							}
						}

						/*
						**	Establish radio contact so unload coordination can occur. This
						**	radio contact should always succeed.
						*/
						if (Transmit_Message(RADIO_HELLO, base) == RADIO_ROGER) {
							Transmit_Message(RADIO_UNLOAD);
							if (flying_jumpjet != NULL) {
								flying_jumpjet->Transmit_Message(RADIO_OVER_OUT);
							}
						}
						ScenarioInit--;
						return(2);
					}
				}

			} else {

				/*
				 * A unit exits a refinery to the south west corner and heads off to
				 * harvest. Infantry just scatters out.
				 */
				if (base->Fetch_RTTI() == RTTI_UNIT) {

					cell = Adjacent_Cell(Center_Coord().As_Cell(), FACING_SW);

					ScenarioInit++;
					if (base->Unlimbo(Coord(Adjacent_Cell(cell, FACING_S), 0), DIR_SW)) {
						base->PrimaryFacing.Set(DirType(DIR_S));
						base->Assign_Mission(MISSION_HARVEST);
					}

				} else {
					base->Scatter(COORD_NONE, true, false);
					return(0);
				}
			}
			ScenarioInit--;
			break;

		case RTTI_BUILDING:

			if (!House->Is_Human_Player()) {

				House->Update_Production_Mode(RTTI_BUILDING);
				House->BuildStructure = STRUCT_NONE;

				/*
				**	Find the next available spot to place this newly created building. If the
				**	building could be placed at the desired location, fine. If not, then this
				**	routine will return failure. The calling routine will probably abandon this
				**	building in preference to building another.
				*/
				BuildingClass * building = (BuildingClass *)base;
				BaseNodeClass * node = House->Base.Next_Buildable(building->Class->HeapID);
				Coord placementcoord(0, 0, 0);
				BuildingTypeClass * buildingtype = building->Class;

				if (node != NULL && node->CellID != Cell(0, 0)) {

					if (!buildingtype->PowersUpBuilding.empty() || House->Can_Build_Here(buildingtype, node->CellID)) {
						placementcoord = Coord(node->CellID);
					} else {

						/*
						**	Find a suitable new spot to place.
						*/
						placementcoord = AI_Placement_Coord(House, buildingtype);
						if (placementcoord == COORD_NONE) {
							// Otherwise the plan would rebuild this structure forever and never reach what follows it.
							if (AIFix::Placement_Fallback() && !Scen->Is_Campaign_Base_AI()) {
								AI_Shelve_Node(House, node);
							}
							return(0);
						}
						node->CellID = placementcoord.As_Cell();
					}

				} else {

					if (buildingtype->PowersUpBuilding.empty()) {
						placementcoord = AI_Placement_Coord(House, buildingtype);
					} else {
						cell = House->Where_To_Place_Upgrade(buildingtype);
						if (cell != CELL_NONE) {
							placementcoord = Coord(cell);
						}
					}

					if (node != NULL && placementcoord != COORD_NONE) {
						node->CellID = placementcoord.As_Cell();
					}
				}

				if (placementcoord != COORD_NONE) {

					Cell cellnum = placementcoord.As_Cell();
					switch (((BuildingTypeClass *)base->Class_Of())->Flush_For_Placement(cellnum, House)) {

						default:
							return(0);

						case 1:
							return(1);

						case 0:
							if (base->Unlimbo(placementcoord)) {
								if (node != NULL) {
									if (building->Class->HeapID == House->BuildStructure) {
										House->BuildStructure = STRUCT_NONE;
									}
								}

								if (base->CurrentMission == MISSION_NONE && base->MissionQueue == MISSION_CONSTRUCTION) {
									base->Commence();
								}

								/*
								 * When a wall tower is placed, the next base defense node is
								 * moved to the spot the tower actually appeared at.
								 */
								if (node != NULL && building->Class == Rule->WallTower) {
									int index = House->Base.Nodes.ID(node) + 1;
									int count = House->Base.Nodes.Count();
									for (; index < count; index++) {
										if (House->Base.Nodes[index].Type >= STRUCT_FIRST && BuildingTypes[House->Base.Nodes[index].Type]->IsBaseDefense) {
											House->Base.Nodes[index].CellID = base->Get_Coord().As_Cell();
											break;
										}
									}
								}
								return(2);
							}
							// fall through

						case 2:
							if (node == NULL) {
								return(0);
							} else {
								int index = House->Base.Nodes.ID(node);

								BuildingTypeClass * nodetype = BuildingTypes[node->Type];
								if (!nodetype->IsWall && !nodetype->IsGate) {
									Cell placecell = placementcoord.As_Cell();
									for (int i = 0; i < House->Base.Nodes.Count(); i++) {
										if (House->Base.Nodes[i].CellID == placecell) {
											House->Base.Nodes[i].CellID = Cell(0, 0);
										}
									}
									return(0);
								}
								House->Base.Nodes.Delete_Index(index);
							}
							break;
					}

				} else {

					if (!buildingtype->PowersUpBuilding.empty()) {
						if (House->Base.Next_Buildable(STRUCT_NONE) == node) {
							int const waiting = House->Base.Next_Buildable_Index(STRUCT_NONE);
							if (waiting >= 0) {
								House->Base.Nodes.Delete_Index(waiting);
							}
						}
					} else if (AIFix::Placement_Fallback() && !Scen->Is_Campaign_Base_AI() && node != NULL) {
						AI_Shelve_Node(House, node);
					}
				}
			}
			break;

		default:
			break;
	}

	/*
	**	Failure to exit the object results in a false return value.
	*/
	return(0);
}


/***********************************************************************************************
 * BuildingClass::Update_Buildables -- Informs sidebar of additional construction options.     *
 *                                                                                             *
 *    This routine will tell the sidebar of objects that can be built. The function is called  *
 *    whenever a building matures.                                                             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   11/11/1994 JLB : Created.                                                                 *
 *   12/23/1994 JLB : Only updates for PLAYER buildings.                                       *
 *=============================================================================================*/
void BuildingClass::Update_Buildables(void)
{
	if (House == PlayerPtr && !IsInLimbo && IsDiscoveredByPlayer && IsOn) {
		switch (Class->ToBuild) {
			StructType i;
			UnitType u;
			InfantryType f;
			AircraftType a;

			case RTTI_BUILDINGTYPE:
				for (i = STRUCT_FIRST; i < BuildingTypes.Count(); i++) {
					if (PlayerPtr->Can_Build((const ObjectTypeClass *)BuildingTypes[i], false, true) && BuildingTypes[i]->Who_Can_Build_Me(true, false, false, PlayerPtr) != NULL) {
						Map.Add(RTTI_BUILDINGTYPE, i);
					}
				}
				break;

			case RTTI_UNITTYPE:
				for (u = UNIT_FIRST; u < UnitTypes.Count(); u++) {
					if (PlayerPtr->Can_Build((const ObjectTypeClass *)UnitTypes[u], false, true) && UnitTypes[u]->Who_Can_Build_Me(true, false, false, PlayerPtr) != NULL) {
						Map.Add(RTTI_UNITTYPE, u);
					}
				}
				break;

			case RTTI_INFANTRYTYPE:
				for (f = INFANTRY_FIRST; f < InfantryTypes.Count(); f++) {
					if (PlayerPtr->Can_Build((const ObjectTypeClass *)InfantryTypes[f], false, true) && InfantryTypes[f]->Who_Can_Build_Me(true, false, false, PlayerPtr) != NULL) {
						Map.Add(RTTI_INFANTRYTYPE, f);
					}
				}
				break;

			case RTTI_AIRCRAFTTYPE:
				for (a = AIRCRAFT_FIRST; a < AircraftTypes.Count(); a++) {
					if (PlayerPtr->Can_Build((const ObjectTypeClass *)AircraftTypes[a], false, true) && AircraftTypes[a]->Who_Can_Build_Me(true, false, false, PlayerPtr) != NULL) {
						Map.Add(RTTI_AIRCRAFTTYPE, a);
					}
				}
				break;

			default:
				break;
		}
	}
}


// A spy shares a house's radar view only while that house owns a radar the spy is in.
static void Recalc_Radar_Spied(HouseClass * house, BuildingClass const * gone)
{
	house->RadarSpied = 0;
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * obj = Buildings[index];
		if (obj != NULL && obj != gone && !obj->IsInLimbo && obj->House == house && obj->Class->IsRadar) {
			house->RadarSpied |= obj->SpiedBy;
		}
	}
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
}


/***********************************************************************************************
 * BuildingClass::Limbo -- Handles power adjustment as building goes into limbo.               *
 *                                                                                             *
 *    This routine will handle the power adjustments for the associated house when the         *
 *    building goes into limbo. This means that its power drain or production is subtracted    *
 *    from the house accumulated totals.                                                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Was the building limboed?                                                    *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/24/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool BuildingClass::Limbo(void)
{
	Coord coord = PositionCoord;
	bool threatnode = false;
	bool res = false;
	Cell cell = coord;
	int i;

	if (IsInLimbo) {
		return(false);
	} else {
		if (LightSource != NULL) {
			LightSource->Disable(false);
			delete LightSource;
			LightSource = NULL;
		}

		// A destroyed structure leaves the map here (Take_Damage's Delete_Me, or AI once its count runs out). Render only:
		// keeps its last picture to draw it collapsing (collapsefx.h); reads nothing back and draws no random numbers.
		if (Strength == 0 && !IsRubble) {
			CollapseFX::Building_Removed(*this);
		}

		if (Class->IsLaserFencePost) {
			Update_Laser_Fence_Connections(false);
		}

		if (!ScenarioInit && GameActive) {
			if (Class->IsSensorArray) {
				Disable_Sensor_Array();
			}
			if (!Considered_Vehicle()) {
				Release_Base_Area();
			}
		}

		for (i = 0; i < BUILDING_UPGRADE_MAX; i++) {
			if (Upgrades[i] != NULL && Upgrades[i]->IsThreatRatingNode) {
				threatnode = true;
				break;
			}
		}

		// Destroyed or sold, the structure takes its owner's Threat Rating Node with it for good.
		if (GameActive && !IsRubble && House->Is_Threat_Node_Host(this)) {
			House->Threat_Node_Lost(false);
		}

		if (!GameActive) {
			if (IsDown) {
				if (Class != NULL && Class->IsFootprint && In_Which_Layer() == LAYER_GROUND) {
					Cell xlist[64];
					List_Copy(Occupy_List(), ARRAY_SIZE(xlist), xlist);
					Cell const * list = xlist;
					while (*list != REFRESH_EOL) {
						Cell newcell = PositionCell + *list++;
						if (Map.Is_Valid(newcell)) {
							Map[newcell].Occupy_Up(this, IsOnBridge);
						}
					}
				} else {
					Map.Pick_Up(PositionCell, this);
				}
				IsDown = false;
			}
			IsInLimbo = true;
			res = true;
		}

		if (!res) {
			/*
			 * A wall tower that is removed from the map will cause the wall
			 * segments next to it to recalculate their connection state.
			 */
			if (Class == Rule->WallTower) {
				for (i = 0; i < FACING_COUNT; i += FACING_COUNT / 4) {
					Cell c = Adjacent_Cell(cell, (FacingType)i);
					CellClass * cptr = &Map[c];
					cptr->Wall_Update(false);
					if (cptr->Overlay != OVERLAY_NONE && OverlayTypes[cptr->Overlay]->IsWall && cptr->OverlayData < OVERLAYDATA_WALL_DAMAGE_STAGE) {
						cptr->Reduce_Wall(200);
					}
				}
			}

			/*
			 * Gates update the wall segments that they were connected to.
			 */
			if (Class == Rule->GDIGateOne || Class == Rule->NodGateOne) {
				Map[Cell(cell - Cell(1, 0))].Wall_Update(false);
				Map[Cell(cell + Cell(3, 0))].Wall_Update(false);
			}

			if (Class == Rule->GDIGateTwo || Class == Rule->NodGateTwo) {
				Map[Cell(cell - Cell(0, 1))].Wall_Update(false);
				Map[Cell(cell + Cell(0, 3))].Wall_Update(false);
			}

			if (Class->ToTile == NULL) {
				int w = Class->Width();
				int h = Class->Height();
				Cell position = PositionCell;

				for (int y = 0; y < h + 2; y++) {
					for (int x = 0; x < w + 2; x++) {
						CellClass *cptr = &Map[(position - Cell(1, 1)) + Cell(x, y)];
						cptr->AdjacentObjectCount--;
					}
				}
			}

			if (TacticalMap != NULL) {
				TacticalMap->Register_Dirty_Area(Get_Render_Rect());
			}

			if (BuildingLight != NULL) {
				BuildingLight->Delete_Me();
			}

			/*
			**	Update the total factory type, assuming this building has a factory.
			*/
			if (!IsRubble) {
				House->Active_Remove(this);
				House->IsRecalcNeeded = true;
				House->Recalc_Center();
				UrbanDirector::Mark_Base_Dirty(House, PositionCell, Strength > 0 && Class != NULL && Class->UndeploysInto != NULL);
			}

			/*
			**	Update the power status of the owner's house.
			*/
			if (House == PlayerPtr) {
				Map.PowerClass::IsToRedraw = true;
				Map.Flag_To_Redraw();
			}

			House->Invalidate_Base_Node_Position(this);

			if (Rule->SpyEffects && Class->IsRadar && SpiedBy != 0) {
				Recalc_Radar_Spied(House, this);
			}
		}
	}

	if (!res) {
		if (Is_Multi_Dock()) {
			Release_All_Docks(false);
		}
		res = BASECLASS::Limbo();

		if (threatnode) {
			House->Activate_Threat_Node();
		}

		/*
		 * Firestorm wall sections next to this one update their connection
		 * state to reflect the new gap.
		 */
		if (Class->IsFirestormWall) {
			CellClass * cptr = &Map[cell];
			for (i = 0; i < FACING_COUNT; i += FACING_COUNT / 4) {
				BuildingClass * building = cptr->Adjacent_Cell((FacingType)i).Cell_Building();
				if (building != NULL && building->Class->IsFirestormWall) {
					building->Update_FS_Wall_State();
				}
			}
		}

		if (Class->ToBuild != RTTI_NONE) {
			House->Update_Factories(Class->ToBuild);
		}

		if (Class == Rule->GDIFirestormGenerator) {
			House->Lost_Firestorm_Generator();
		}
	}

	if (Class->IsLaserFencePost && !ScenarioInit) {
		LaserFenceFrame = 0;
	}

	return(res);
}


/***********************************************************************************************
 * BuildingClass::Turret_Facing -- Fetches the turret facing for this building.                *
 *                                                                                             *
 *    This will return the turret facing for this building. Some buildings don't have a        *
 *    visual turret (e.g., pillbox) so they return a turret facing that always faces their     *
 *    current target.                                                                          *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the current facing of the turret.                                     *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
DirType BuildingClass::Turret_Facing(void) const
{
	if (!Is_Turret_Equipped() && TarCom != NULL) {
		return(::Direction(Center_Coord(), TarCom->Center_Coord()));
	}
	return(PrimaryFacing.Current());
}


/***********************************************************************************************
 * BuildingClass::Greatest_Threat -- Searches for target that building can fire upon.          *
 *                                                                                             *
 *    This routine intercepts the Greatest_Threat function so that it can add the ability      *
 *    to search for ground targets, if this isn't a SAM site.                                  *
 *                                                                                             *
 * INPUT:   threat   -- The base threat control value. Typically, it might be THREAT_RANGE     *
 *                      or THREAT_NORMAL.                                                      *
 *                                                                                             *
 * OUTPUT:  Returns with a suitable target. If none could be found, then TARGET_NONE is        *
 *          returned instead.                                                                  *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/01/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
AbstractClass * BuildingClass::Greatest_Threat(ThreatType threat, Coord const & coord, bool onlyenemy) const
{
	if (PrimaryWeapon != NULL) {
		threat = ThreatType(threat | PrimaryWeapon->Allowed_Threats());
	}
	if (SecondaryWeapon != NULL) {
		threat = ThreatType(threat | SecondaryWeapon->Allowed_Threats());
	}
	// Outside the campaign a human's defences take enemy structures too, after everything else (defencetarget.h).
	if (House->Is_Human_Player() && Session.Type == GAME_NORMAL) {
		threat = ThreatType(threat & ~THREAT_BUILDINGS);
	}
	threat = ThreatType(threat | THREAT_RANGE);

//	if (Class->PrimaryWeapon != NULL) {
//		if (Class->PrimaryWeapon->Bullet->IsAntiAircraft) {
//			threat = threat | THREAT_AIR;
//		}
//		if (Class->PrimaryWeapon->Bullet->IsAntiGround) {
//			threat = threat | THREAT_BUILDINGS|THREAT_INFANTRY|THREAT_BOATS|THREAT_VEHICLES;
//		}
//		threat = threat | THREAT_RANGE;
//	}
	return(BASECLASS::Greatest_Threat(threat, coord, onlyenemy));
}


/***********************************************************************************************
 * BuildingClass::Grand_Opening -- Handles construction completed special operations.          *
 *                                                                                             *
 *    This routine is called when construction has finished. Typically, this enables           *
 *    new production options for factories.                                                    *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/08/1995 JLB : Created.                                                                 *
 *   06/13/1995 JLB : Added helipad.                                                           *
 *=============================================================================================*/
void BuildingClass::Grand_Opening(bool captured)
{
	if (!HasOpened || captured) {
		if (!HasOpened) {
			Begin_Anim(BANIM_ACTIVE_ONE, HealthRatio <= Rule->ConditionYellow, Class->IsSensorArray ? 30 : 0);
			if (!BuildingAnimLogic::Firestorm_Hood_Displaces_Active_Two(Has_Firestorm_Hood_Anim_For(Class), House != NULL && House->FirestormDefenseActivated, Anims[BANIM_SPECIAL_ONE] != NULL)) {
				Begin_Anim(BANIM_ACTIVE_TWO, HealthRatio <= Rule->ConditionYellow);
			}
			Begin_Anim(BANIM_ACTIVE_THREE, HealthRatio <= Rule->ConditionYellow);
			Begin_Anim(BANIM_ACTIVE_FOUR, HealthRatio <= Rule->ConditionYellow);

			if (Is_Turret_Equipped() || Class->IsHasChargeAnim) {
				if (!Class->IsTurretAnimAVoxel) {
					if (TurretIndex != -1 && !Class->IsHasChargeAnim) {
						int idx = TurretIndex;
						TurretIndex = -1;
						Set_Turret_Index(idx);
					} else {
						if (IsCharged || IsCharging || !Class->IsTurretAnimExclusive) {
							Begin_Anim(BANIM_TURRET, HealthRatio <= Rule->ConditionYellow);
						}
						if (Class->IsTurretAnimExclusive && (IsCharged || IsCharging)) {
							End_Anim(BANIM_ACTIVE_TWO);
						}
					}
					Set_Turret_Frame();
				}
			}
			if (Class->LightIntensity) {
				if (LightSource == NULL) {
					LightSource = new LightSourceClass(Center_Coord(), Class->LightVisibility, Class->LightIntensity, Class->LightRedTint, Class->LightGreenTint, Class->LightBlueTint);
				}
				LightSource->IsGpu3DLight = Building_Uses_Gpu_3D_Light(Class, GpuSprite_Light_Frame());
				Update_Light_Source_Tint();
				LightSource->Enable();
			}
			if (Class->IsLaserFencePost) {
				// Runs are laid once a post is finished, toward posts that are finished too (laserfence.h).
				if (RuleGate::Laser_Fence_Rise()) {
					Connect_Laser_Fence(FACING_N, true);
					Connect_Laser_Fence(FACING_E, true);
					Connect_Laser_Fence(FACING_S, true);
					Connect_Laser_Fence(FACING_W, true);
				}
				Toggle_Laser_Fence_Post(false);
			}
			if (Class->IsSensorArray) {
				Enable_Sensor_Array();
			}
			if (Class->IsMobileWar) {
				Toggle_Primary();
			}
			IsReadyToCommence = true;
		}

		House->IsRecalcNeeded = true;

		HasOpened = true;

		/*
		**	Adjust the owning house according to the power, drain, and Tiberium capacity that
		**	this building has.
		*/
		House->RecalcPower = true;
		House->RecalcRadar = true;

		House->IsRecalcNeeded = true;

		/*	SPECIAL CASE:
		**	Tiberium Refineries get a free harvester. Add a harvester to the
		**	reinforcement list at this time.
		*/
		if (Class->FreeUnit != NULL && !Class->IsAerialRefinery && !ScenarioInit && !captured && !Debug_Map && (!House->Is_Human_Player() || PurchasePrice == 0 || PurchasePrice > Class->Raw_Cost())) {
			Cell cell = Adjacent_Cell(Center_Coord().As_Cell(), DIR_S);

			bool placed = false;
			UnitClass * unit = new UnitClass(Class->FreeUnit, House);
			if (unit != NULL) {
				if (Class->IsRefinery) ProductionFaction::Inherit(*unit, *this);

				/*
				**	Try to place down the harvesters. If it could not be placed, then try
				**	to place it in a nearby location.
				*/
				if (!unit->Unlimbo(cell, DIR_W)) {
					cell = Map.Nearby_Location(PositionCoord.As_Cell(), SPEED_WHEEL, Map.Get_Cell_Zone(PositionCoord.As_Cell(), unit->Class->MZone), unit->Class->MZone, false, Point2D(1,1), true, true, false, false);

					if (cell == CELL_NONE || !unit->Unlimbo(cell, DIR_SW)) {
						Cell newcell = Map.Nearby_Location(PositionCoord.As_Cell(), SPEED_WHEEL, Map.Get_Cell_Zone(PositionCoord.As_Cell(), unit->Class->MZone), unit->Class->MZone, false, Point2D(1,1), false, true, false, false);

						/*
						**	If the harvester could still not be placed, then refund the money
						**	to the owner and then bail.
						*/
						if (newcell == CELL_NONE || !unit->Unlimbo(newcell, DIR_SW)) {
							House->Refund_Money(unit->Class->Raw_Cost());
							delete unit;
						} else {
							placed = true;
						}
					} else {
						placed = true;
					}
				} else {
					placed = true;
				}

				if (placed) {
					if (Class->IsRefinery) {
						unit->LastRefinery = this;
					}
					unit->Assign_Mission(MISSION_HARVEST);
					unit->Commence();
				}
			} else {

				/*
				**	If the harvester could not be created in the first place, then give
				**	the full refund price to the owning player.
				*/
				House->Refund_Money(Class->FreeUnit->Cost_Of(House));
			}
		}

		/*
		**	Helicopter pads get a free attack helicopter.
		*/
		if (!Rule->IsSeparate && Class->IsHoverPad && !captured) {
			ScenarioInit++;
			AircraftClass * air = new AircraftClass(Rule->PadAircraft[0], House);
			if (air) {
				air->HeightAGL = 0;
				if (air->Unlimbo(Center_Coord(), air->Pose_Dir())) {
					air->Assign_Mission(MISSION_GUARD);
					air->Transmit_Message(RADIO_HELLO, this);
					Transmit_Message(RADIO_TETHER);
				}
			}
			ScenarioInit--;
		}
	}
}


/***********************************************************************************************
 * BuildingClass::Repair -- Initiates or terminates the repair process.                        *
 *                                                                                             *
 *    This routine will start, stop, or toggle the repair process. When a building repairs, it *
 *    occurs incrementally over time.                                                          *
 *                                                                                             *
 * INPUT:   control  -- Determines how to control the repair process.                          *
 *                      0: Turns repair process off (if it was on).                            *
 *                      1: Turns repair process on (if it was off).                            *
 *                      -1:Toggles repair process to other state.                              *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/08/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void BuildingClass::Repair(int control)
{
	switch (control) {
		case -1:
			IsRepairing = (IsRepairing == false);
			break;

		case 1:
			if (IsRepairing) return;
			IsRepairing = true;
			break;

		case 0:
			if (!IsRepairing) return;
			IsRepairing = false;
			break;

		default:
			break;
	}

	/*
	**	At this point, we know that the repair state has changed. Perform
	**	appropriate action.
	*/
	VocType soundid = VOC_NONE;
	if (IsRepairing) {
		if (Strength == Class->MaxStrength) {
			soundid = Rule->ScoldSound;
		} else {
			soundid = Rule->GenericClick;
			if (House->Is_Player_Control()) {
				Clicked_As_Target();
			}
			IsWrenchVisible = true;
		}
	} else {
		soundid = Rule->GenericClick;
	}
	if (House->Is_Player_Control()) {
		Sound_Effect(soundid, PositionCoord);
	}
}


static SellLogic::BuildingFlags Sell_Flags_For(BuildingClass const * building)
{
	BuildingTypeClass const * const cls = building->Class;
	SellLogic::BuildingFlags flags;
	flags.Level = cls->Level;
	flags.IsUnsellable = cls->IsUnsellable;
	flags.IsTechBuilding = cls->IsTechBuilding;
	flags.KeepsYard = Horde::Keeps_Yard(building);
	flags.IsWall = cls->IsWall;
	flags.IsGate = cls->IsGate;
	flags.IsInsignificant = cls->IsInsignificant;
	flags.IsInvisibleInGame = cls->IsInvisibleInGame;
	flags.IsLaserFence = cls->IsLaserFence;
	flags.IsFirestormWall = cls->IsFirestormWall;
	flags.IsSelectable = cls->IsSelectable;
	flags.IsPlugUpgrade = !cls->PowersUpBuilding.empty();
	return(flags);
}


/***********************************************************************************************
 * BuildingClass::Sell_Back -- Controls the sell back (demolish) operation.                    *
 *                                                                                             *
 *    This routine will initiate or stop the sell back process for a building. It is called    *
 *    when the player clicks on a building when the sell mode is active.                       *
 *                                                                                             *
 * INPUT:   control  -- The action to perform. 0 = turn deconstruction off, 1 = deconstruct,   *
 *                      -1 = toggle deconstruction state.                                      *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/25/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void BuildingClass::Sell_Back(int control)
{
	// Every sale passes through here (player event, computer, capture, trigger), so this is the one gate.
	if (control != 0 && Class->IsTechBuilding) return;
	if (control != 0 && Horde::Keeps_Yard(this)) return;

	if (HasBuildupData || SellLogic::Can_Sell_Without_Buildup(Sell_Flags_For(this))) {
		bool decon = false;
		switch (control) {
			case -1:
				decon = (Mission != MISSION_DECONSTRUCTION);
				break;

			case 1:
				if (Mission == MISSION_DECONSTRUCTION) return;
				if (IsGoingToBlow) return;
				decon = true;
				break;

			case 0:
				if (Mission != MISSION_DECONSTRUCTION) return;
				decon = false;
				break;

			default:
				break;
		}

		/*
		**	At this point, we know that the repair state has changed. Perform
		**	appropriate action.
		*/
		if (decon) {
			IsRepairing = false;
			Assign_Mission(MISSION_DECONSTRUCTION);
			Commence();
			//if (House->Is_Player_Control()) {
			//	Clicked_As_Target(PlayerPtr->Class->House);
			//}
		}
		if (House->Is_Player_Control()) {
			Sound_Effect(Rule->GenericClick);
		}
	} else {
		if (Class->IsFirestormWall) {
			/// The results of these two calls are discarded.
			Class->Cost_Of(House);
			House->Is_Human_Player();
			//
			Limbo();
			Delete_Me();
		}
	}
}


/***********************************************************************************************
 * BuildingClass::What_Action -- Determines action to perform if click on specified object.    *
 *                                                                                             *
 *    This routine will determine what action to perform if the mouse was clicked on the       *
 *    object specified. This determination is used to control the mouse imagery and the        *
 *    function process when the mouse button is pressed.                                       *
 *                                                                                             *
 * INPUT:   object   -- Pointer to the object that, if clicked on, will control what action    *
 *                      is to be performed.                                                    *
 *                                                                                             *
 * OUTPUT:  Returns with the ActionType that will occur if the mouse is clicked over the       *
 *          object specified while the building is currently selected.                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/18/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
ActionType BuildingClass::What_Action(ObjectClass const * object, bool disallow_force) const
{
	if (IsRubble || Class->IsInvisibleInGame) {
		return(ACTION_NONE);
	}

	if (object->RTTI == RTTI_BUILDING && (((BuildingClass *)object)->Class->IsInvisibleInGame || ((BuildingClass *)object)->IsRubble)) {
		return(ACTION_NONE);
	}

	ActionType action = BASECLASS::What_Action(object, disallow_force);

	if (action == ACTION_SELF) {
		int index;
		if (StunDuration == 0 && Class->CanBeOccupied && Cargo.How_Many() > 0 && PlayerPtr == House) {
			action = ACTION_SELF;
		} else if (PlayerPtr == House && ((BuildingLight != NULL && BuildingLight->Player_Next_Mode() >= 0)
			|| (Class != NULL && LampPost::Is_Colorable_Post(Class->IniName, Class->LightIntensity, Class->IsInvisibleInGame)))) {
			action = ACTION_SELF;	// A click on the selected Light Tower or Light Post steps its mode or color.
		} else if (StunDuration == 0 && Class->Is_Factory() && PlayerPtr == House && !ProductionFaction::Uses_Per_Factory_Queue(House->Has_Build_Queues(), Class->ToBuild) && *House->Factory_Counter(Class->ToBuild) > 1) {
			switch (Class->ToBuild) {
				case RTTI_INFANTRYTYPE:
				case RTTI_INFANTRY:
					action = ACTION_NONE;
					for (index = 0; index < Buildings.Count(); index++) {
						BuildingClass *bldg = Buildings[index];
						if (bldg != this && bldg->House == House && bldg->Class->ToBuild == RTTI_INFANTRYTYPE) {
							action = ACTION_SELF;
							break;
						}
					}
					break;

				case RTTI_NONE:
					action = ACTION_NONE;
					break;

				default:
					break;
			}

		} else {
			action = ACTION_NONE;
		}
	}

	/*
	**	Don't allow targeting of SAM sites, even if the CTRL key
	**	is held down. Also don't allow targeting if the object is too
	**	far away.
	*/
	if (action == ACTION_ATTACK && PrimaryWeapon != NULL) {
		if (!In_Range((ObjectClass *)object, 0) || PrimaryWeapon->Bullet == NULL || !PrimaryWeapon->Bullet->IsAntiGround) {
			action = ACTION_NONE;
		} else if (Class->IsEMPulseCannon || Class->IsLimpetMine) {
			action = ACTION_NONE;
		}
		if (CurrentMission == MISSION_DECONSTRUCTION) {
			action = ACTION_NONE;
		}
	}

	if (action == ACTION_MOVE || action == ACTION_NOMOVE) {
		if (!Can_Player_Move()) {
			action = ACTION_SELECT;
		} else if (Is_Move_Override()) {
			bool altdown = (Keyboard->Down(Options.KeyForceMove1) || Keyboard->Down(Options.KeyForceMove2) || Hud_Force_Move());
			if (!altdown) {
				action = ACTION_SELECT;
			} else {
				Cell cell = object->Center_Coord().As_Cell();
				if (Class->ToBuild != RTTI_AIRCRAFTTYPE) {
					if (!Is_In_Same_Zone(cell)) {
						action = ACTION_NOMOVE;
					}
					if (!Map[cell].IsUnderBridge && Map[cell].Passability != PASSABLE_LAND) {
						action = ACTION_NOMOVE;
					}
				}
			}
		}
	}

	return(action);
}


/***********************************************************************************************
 * BuildingClass::What_Action -- Determines what action will occur.                            *
 *                                                                                             *
 *    This routine examines the cell specified and returns with the action that will be        *
 *    performed if that cell were clicked upon while the building is selected.                 *
 *                                                                                             *
 * INPUT:   cell  -- The cell to examine.                                                      *
 *                                                                                             *
 * OUTPUT:  Returns the ActionType that indicates what should occur if the mouse is clicked    *
 *          on this cell.                                                                      *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/18/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
ActionType BuildingClass::What_Action(Cell const & cell, bool check_fog, bool disallow_force) const
{
	if (IsRubble || Class->IsInvisibleInGame) {
		return(ACTION_NONE);
	}

	ActionType action;

	if (Class->UndeploysInto != NULL && check_fog) {
		action = BASECLASS::What_Action(cell, false, disallow_force);
	} else {
		action = BASECLASS::What_Action(cell, check_fog, disallow_force);
	}

	if (action == ACTION_RALLY_TO_POINT) {
		if (Class->ToBuild != RTTI_AIRCRAFTTYPE) {
			if (!Is_In_Same_Zone(cell)) {
				action = ACTION_NOMOVE;
			}
			if (!Map[cell].IsUnderBridge && Map[cell].Passability != PASSABLE_LAND) {
				action = ACTION_NOMOVE;
			}
		}
	}

	/*
	**	Don't allow targeting of SAM sites, even if the CTRL key
	**	is held down.
	*/
	if (action == ACTION_ATTACK && PrimaryWeapon != NULL) {
		if (PrimaryWeapon->Bullet == NULL || !PrimaryWeapon->Bullet->IsAntiGround) {
			action = ACTION_NONE;
		} else if (Class->IsEMPulseCannon || Class->IsLimpetMine) {
			action = ACTION_NONE;
		}
		if (CurrentMission == MISSION_DECONSTRUCTION) {
			action = ACTION_NONE;
		}
	}

	return(action);
}


/***********************************************************************************************
 * BuildingClass::Begin_Mode -- Begins an animation mode for the building.                     *
 *                                                                                             *
 *    This routine will start the building animating. This animation will loop indefinitely    *
 *    until explicitly stopped.                                                                *
 *                                                                                             *
 * INPUT:   bstate   -- The animation state to initiate.                                       *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   The building graphic state will reflect the first stage of this animation the   *
 *             very next time it is rendered.                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/25/1995 JLB : Created.                                                                 *
 *   07/02/1995 JLB : Uses normalize animation rate where applicable.                          *
 *=============================================================================================*/
void BuildingClass::Begin_Mode(BStateType bstate)
{
	QueueBState = bstate;
	if (BState == BSTATE_NONE || bstate == BSTATE_CONSTRUCTION || ScenarioInit) {
		bool const first_idle = (BState == BSTATE_NONE && bstate == BSTATE_IDLE && Class->BuildupFilename.empty());
		bool const start_active = ScenarioInit || first_idle;
		BState = bstate;
		QueueBState = BSTATE_NONE;
		BuildingTypeClass::AnimControlType const * ctrl = Fetch_Anim_Control();

		if (start_active) {
			Begin_Anim(BANIM_ACTIVE_ONE, HealthRatio <= Rule->ConditionYellow);
		}

		if (!IsCharging && !IsCharged || !Class->IsTurretAnimExclusive) {
			if (start_active && !BuildingAnimLogic::Firestorm_Hood_Displaces_Active_Two(Has_Firestorm_Hood_Anim_For(Class), House != NULL && House->FirestormDefenseActivated, Anims[BANIM_SPECIAL_ONE] != NULL)) {
				Begin_Anim(BANIM_ACTIVE_TWO, HealthRatio <= Rule->ConditionYellow);
			}
		}

		if (start_active) {
			Begin_Anim(BANIM_ACTIVE_THREE, HealthRatio <= Rule->ConditionYellow);
		}

		if (start_active) {
			Begin_Anim(BANIM_ACTIVE_FOUR, HealthRatio <= Rule->ConditionYellow);
		}

		int rate = ctrl->Rate;
		if (Class->IsRegulated && bstate != BSTATE_CONSTRUCTION) {
			rate = Options.Normalize_Delay(rate);
		}
		Set_Rate(rate);
		Set_Stage(ctrl->Start);
	}
}


/***********************************************************************************************
 * BuildingClass::Center_Coord -- Fetches the center coordinate for the building.              *
 *                                                                                             *
 *    This routine is used to set the center coordinate for this building.                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the coordinate for the center location for the building.              *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/10/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
Coord BuildingClass::Center_Coord(void) const
{
	int h = (Class->Height(0) * (CELL_LEPTON/2)) - (CELL_LEPTON/2);
	int w = (Class->Width() * (CELL_LEPTON/2)) - (CELL_LEPTON/2);

	return(PositionCoord + Coord(w, h));
}


/***********************************************************************************************
 * BuildingClass::Docking_Coord -- Fetches the coordinate to use for docking.                  *
 *                                                                                             *
 *    This routine will return the coordinate to use when an object wishes to dock with this   *
 *    building. Normally the docking coordinate would be the center of the building.           *
 *    Exceptions to this would be the airfield and helipad. Their docking coordinates are      *
 *    offset to match the building artwork.                                                    *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the coordinate to head to when trying to dock with this building.     *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/21/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
Coord BuildingClass::Docking_Coord(void) const
{
	if (Class->IsWeeder) {
		Cell cell = PositionCell + Cell(2, 1);
		Coord coord = cell.As_Coord();
		coord.Z = PositionCoord.Z;
		return(coord);
	}
	if (Class->IsAerialRefinery) {
		Coord coord = Center_Coord();
		coord.X += Class->DockingOffsets[0].X;
		coord.Y += Class->DockingOffsets[0].Y;
		coord.Z = AirHarv::Aerial_Dock_Z(Map.Get_Height_GL(PositionCoord), Class->DockingAltitude);
		return(coord);
	}
	if (Class->IsRefinery) {
		Coord coord = Center_Coord();
		return(coord + Coord(CELL_LEPTON_W/2, 0, 0));
	}
	if (Class->IsAirstrip) {
		Coord coord = Center_Coord();
		return(coord + Coord(Class->RunwayDockOffset.X, Class->RunwayDockOffset.Y, 0));
	}
	if (Is_Multi_Dock()) {
		return(Docking_Coord_For_Slot(0));
	}
	return(Center_Coord());
}


bool BuildingClass::Is_Multi_Dock(void) const
{
	return(Class != NULL && MultiDock::Is_Multi_Dock(Class->NumberOfDocks));
}


int BuildingClass::Dock_Capacity(void) const
{
	return(Class != NULL ? MultiDock::Clamp_Capacity(Class->NumberOfDocks) : 1);
}


int BuildingClass::Find_Dock_Slot(RadioClass const * obj) const
{
	if (!Is_Multi_Dock()) {
		return((obj != NULL && Contact_With_Whom() == obj) ? 0 : -1);
	}
	return(MultiDock::Find_Slot(DockSlots, Dock_Capacity(), obj));
}


int BuildingClass::Find_Free_Dock_Slot(void) const
{
	if (!Is_Multi_Dock()) {
		return(In_Radio_Contact() ? -1 : 0);
	}
	return(MultiDock::Find_Free_Slot(DockSlots, Dock_Capacity()));
}


int BuildingClass::Count_Occupied_Docks(void) const
{
	if (!Is_Multi_Dock()) {
		return(In_Radio_Contact() ? 1 : 0);
	}
	return(MultiDock::Count_Occupied(DockSlots, Dock_Capacity()));
}


bool BuildingClass::Has_Free_Dock(RadioClass const * requester) const
{
	if (!Is_Multi_Dock()) {
		return(!In_Radio_Contact() || (requester != NULL && Contact_With_Whom() == requester));
	}
	return(MultiDock::Has_Free_Slot(DockSlots, Dock_Capacity(), requester));
}


bool BuildingClass::Is_In_Dock_Contact(RadioClass const * obj) const
{
	if (obj == NULL) {
		return(false);
	}
	if (!Is_Multi_Dock()) {
		return(Contact_With_Whom() == obj);
	}
	return(MultiDock::Find_Slot(DockSlots, Dock_Capacity(), obj) >= 0);
}


bool BuildingClass::Establish_Dock_Contact(RadioClass * obj, int preferred_slot)
{
	if (obj == NULL) {
		return(false);
	}
	if (!Is_Multi_Dock()) {
		return(obj->Transmit_Message(RADIO_HELLO, this) == RADIO_ROGER);
	}
	if (Is_In_Dock_Contact(obj) && obj->Contact_With_Whom() == this) {
		return(true);
	}
	if (obj->In_Radio_Contact()) {
		obj->Transmit_Message(RADIO_OVER_OUT);
	}
	int const slot = MultiDock::Assign_Slot(DockSlots, Dock_Capacity(), obj, preferred_slot);
	if (slot < 0) {
		return(false);
	}
	DockReloadTimers[slot] = 0;
	Set_Radio_Contact(MultiDock::Primary_Occupant(DockSlots, Dock_Capacity()));
	if (obj->Transmit_Message(RADIO_HELLO, this) != RADIO_ROGER) {
		Release_Dock_Slot(obj);
		return(false);
	}
	return(true);
}


void BuildingClass::Release_Dock_Slot(RadioClass const * obj)
{
	if (!Is_Multi_Dock() || obj == NULL) {
		return;
	}
	int const slot = MultiDock::Release_Slot(DockSlots, Dock_Capacity(), obj);
	if (slot >= 0) {
		DockReloadTimers[slot] = 0;
		Set_Radio_Contact(MultiDock::Primary_Occupant(DockSlots, Dock_Capacity()));
	}
}


void BuildingClass::Release_All_Docks(bool non_allies_only)
{
	if (!Is_Multi_Dock()) {
		if (!non_allies_only || (In_Radio_Contact() && !House->Is_Ally(Contact_With_Whom()))) {
			Transmit_Message(RADIO_OVER_OUT);
		}
		return;
	}
	int const cap = Dock_Capacity();
	for (int i = 0; i < cap; i++) {
		RadioClass * occupant = DockSlots[i];
		if (occupant == NULL) {
			continue;
		}
		if (non_allies_only && House != NULL && House->Is_Ally(static_cast<TechnoClass *>(occupant))) {
			continue;
		}
		DockSlots[i] = NULL;
		DockReloadTimers[i] = 0;
		Set_Radio_Contact(MultiDock::Primary_Occupant(DockSlots, cap));
		Transmit_Message(RADIO_OVER_OUT, occupant);
	}
}


void BuildingClass::Rebuild_Dock_Slot_From_Load(RadioClass * obj)
{
	if (!Is_Multi_Dock() || obj == NULL || Find_Dock_Slot(obj) >= 0) {
		return;
	}
	MultiDock::Offset offsets[MultiDock::MAX_SLOTS];
	int const cap = Dock_Capacity();
	for (int i = 0; i < cap; i++) {
		offsets[i].X = Class->DockingOffsets[i].X;
		offsets[i].Y = Class->DockingOffsets[i].Y;
	}
	Coord const center = Center_Coord();
	Coord pos = obj->Center_Coord();
	if (obj->RTTI == RTTI_AIRCRAFT) {
		// On its way it already has a pad to go to, and reloads on no other.
		Coord const bound_for = static_cast<AircraftClass *>(obj)->Locomotion->Destination();
		if (bound_for != COORD_NONE) {
			pos = bound_for;
		}
	}
	int const slot = MultiDock::Assign_Closest_Free_Slot(DockSlots, cap, obj, pos.X, pos.Y, center.X, center.Y, offsets);
	if (slot >= 0) {
		DockReloadTimers[slot] = 0;
		Set_Radio_Contact(MultiDock::Primary_Occupant(DockSlots, cap));
	}
}


void BuildingClass::Post_Load_Multi_Docks(void)
{
	// The rules may have fewer pads now than when the game was saved.
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass * b = Buildings[i];
		if (b == NULL) {
			continue;
		}
		for (int s = b->Is_Multi_Dock() ? b->Dock_Capacity() : 0; s < MultiDock::MAX_SLOTS; s++) {
			b->DockSlots[s] = NULL;
			b->DockReloadTimers[s] = 0;
		}
	}

	// In an older save no aircraft has a pad yet. Those that stand on one come first.
	for (bool const parked : {true, false}) {
		for (int i = 0; i < Aircraft.Count(); i++) {
			AircraftClass * air = Aircraft[i];
			if (air == NULL || !air->IsActive || air->IsInLimbo || !air->In_Radio_Contact()
				|| (air->HeightAGL <= 0 && !air->Locomotion->Is_Moving()) != parked) {
				continue;
			}
			TechnoClass * contact = air->Contact_With_Whom();
			if (contact != NULL && contact->RTTI == RTTI_BUILDING) {
				BuildingClass * b = static_cast<BuildingClass *>(contact);
				if (b->Is_Multi_Dock()) {
					b->Rebuild_Dock_Slot_From_Load(air);
				}
			}
		}
	}
}


Coord BuildingClass::Docking_Coord_For_Slot(int slot) const
{
	if (!Is_Multi_Dock()) {
		return(Docking_Coord());
	}
	int const cap = Dock_Capacity();
	int const idx = (slot >= 0 && slot < cap) ? slot : 0;
	Coord const center = Center_Coord();
	return(center + Coord(Class->DockingOffsets[idx].X, Class->DockingOffsets[idx].Y, 0));
}


Coord BuildingClass::Docking_Coord_For(RadioClass const * visitor) const
{
	if (!Is_Multi_Dock()) {
		return(Docking_Coord());
	}
	int slot = Find_Dock_Slot(visitor);
	if (slot < 0) {
		slot = Find_Free_Dock_Slot();
	}
	return(Docking_Coord_For_Slot(slot));
}


void BuildingClass::Multi_Dock_Reload_AI(void)
{
	if (!Is_Multi_Dock() || !Class->IsCanUnitReload || IsInLimbo || Strength == 0) {
		return;
	}
	if (Mission == MISSION_CONSTRUCTION || Mission == MISSION_DECONSTRUCTION || BState == BSTATE_CONSTRUCTION) {
		return;
	}
	if (!IsOn || StunDuration > 0) {
		return;
	}
	int const cap = Dock_Capacity();
	for (int s = 0; s < cap; s++) {
		RadioClass * slot_obj = DockSlots[s];
		if (slot_obj == NULL) {
			DockReloadTimers[s] = 0;
			continue;
		}
		TechnoClass * client = dynamic_cast<TechnoClass *>(slot_obj);
		if (client == NULL || !client->IsActive || client->IsInLimbo || client->Strength == 0 || client->Contact_With_Whom() != this) {
			Release_Dock_Slot(slot_obj);
			continue;
		}
		bool const on_pad = (client->RTTI != RTTI_AIRCRAFT || static_cast<AircraftClass *>(client)->HeightAGL == 0)
			&& ::Distance(Point2D(Docking_Coord_For_Slot(s)), Point2D(client->Center_Coord())) < 0x96
			&& Transmit_Message(RADIO_NEED_TO_MOVE, client) == RADIO_ROGER;
		if (!on_pad) {
			DockReloadTimers[s] = 0;
			continue;
		}
		MissionType const cur_m = client->CurrentMission;
		MissionType const q_m = client->MissionQueue;
		auto is_idle_or_dock = [](MissionType m) {
			return m == MISSION_NONE || m == MISSION_SLEEP || m == MISSION_GUARD || m == MISSION_ENTER;
		};
		if (!is_idle_or_dock(q_m) || !is_idle_or_dock(cur_m)) {
			DockReloadTimers[s] = 0;
			continue;
		}
		bool const has_ammo_cap = (client->TClass != NULL && client->TClass->MaxAmmo > 0);
		bool const needs_reload = has_ammo_cap
			? (client->Ammo < client->TClass->MaxAmmo)
			: (Transmit_Message(RADIO_PREPARED, client) == RADIO_NEGATIVE);
		if (needs_reload) {
			if (DockReloadTimers[s] <= 0) {
				Begin_Mode(BSTATE_ACTIVE);
				client->Assign_Mission(MISSION_SLEEP);
				double const rate = (client->RTTI == RTTI_AIRCRAFT)
					? static_cast<AircraftClass *>(client)->Class->Reload_Rate()
					: Rule->ReloadRate;
				DockReloadTimers[s] = std::max(1, int(rate * TICKS_PER_MINUTE));
			} else {
				DockReloadTimers[s]--;
				if (DockReloadTimers[s] == 0) {
					bool const reload_ok = (Transmit_Message(RADIO_RELOAD, client) == RADIO_ROGER);
					bool const now_full = has_ammo_cap
						? (client->Ammo >= client->TClass->MaxAmmo)
						: (Transmit_Message(RADIO_PREPARED, client) == RADIO_ROGER);
					if (!reload_ok || now_full) {
						client->Assign_Mission(MISSION_GUARD);
						client->Enter_Idle_Mode();
						client->Advance_Waypoint_Path();
					} else {
						double const rate = (client->RTTI == RTTI_AIRCRAFT)
							? static_cast<AircraftClass *>(client)->Class->Reload_Rate()
							: Rule->ReloadRate;
						DockReloadTimers[s] = std::max(1, int(rate * TICKS_PER_MINUTE));
					}
				}
			}
		} else if (DockReloadTimers[s] > 0 || cur_m == MISSION_SLEEP) {
			DockReloadTimers[s] = 0;
			client->Assign_Mission(MISSION_GUARD);
			client->Enter_Idle_Mode();
			client->Advance_Waypoint_Path();
		}
	}
}


/// <summary>
/// Fetches the coordinate that an object should travel to.
/// This routine is used when something has been ordered to this building. A helipad
/// sends the visitor to its docking spot; every other building is approached at its
/// center.
/// </summary>
/// <returns>Returns with the coordinate to move to.</returns>
Coord BuildingClass::Destination_Coord(void) const
{
	if (Class->IsHelipad || Class->IsAirstrip || Class->IsAerialRefinery) {
		return(Docking_Coord());
	}
	return(Center_Coord());
}


/***********************************************************************************************
 * BuildingClass::Can_Fire -- Determines if this building can fire.                            *
 *                                                                                             *
 *    Use this routine to see if the building can fire its weapon.                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:   target   -- The target that firing upon is desired.                                *
 *                                                                                             *
 *          which    -- Which weapon to use when firing. 0=primary, 1=secondary.               *
 *                                                                                             *
 * OUTPUT:  Returns with the fire possibility code. If firing is allowed, then FIRE_OK is      *
 *          returned. Other cases will result in appropriate fire code value that indicates    *
 *          why firing is not allowed.                                                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/03/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
FireErrorType BuildingClass::Can_Fire(AbstractClass * target, int which) const
{
	// A ProximityMine limpet mine never fires its latch weapon; Proximity_Mines_AI sets it off.
	if (Class->IsEMPulseCannon || (Class->IsLimpetMine && Class->IsProximityMine)) {
		return(FIRE_CANT);
	}

	if (!Is_Weapon_Powered_On(which) && (!Class->CanBeOccupied || Cargo.How_Many() == 0)) {
		return(FIRE_CANT);
	}

	FireErrorType canfire = BASECLASS::Can_Fire(target, which);

	if (canfire == FIRE_OK) {

		/*
		**	Double check to make sure that the facing is roughly toward
		**	the target. If the difference is too great, then firing is
		**	temporarily postponed.
		*/
		if (Is_Turret_Equipped()) {
			DirType towards = Aim_Direction(target);
			DirType by = Class->IsTurretAnimAVoxel ? DIR_MIN : DIR_STEP_32;
			if (!PrimaryFacing.Current().Is_Complete_Turn(towards, by)) {
				return(FIRE_FACING);
			}

			/*
			**	If the turret is rotating then firing must be delayed.
			*/
//			if (PrimaryFacing.Is_Rotating()) {
//				return(FIRE_ROTATING);
//			}
		}

		/*
		**	Certain buildings cannot fire if there is insufficient power.
		*/
		BuildingTypeClass const * weapon_source = Weapon_Source_Type(which);
		if (((Class->IsPowered && Class->Drain > 0) || (weapon_source != NULL && weapon_source->IsPowered && weapon_source->Drain > 0)) && House->Power_Fraction() < 1) {
			return(FIRE_BUSY);
		}

		/*
		**	If an obelisk can fire, check the state of charge.
		*/
		if (PrimaryWeapon != NULL && PrimaryWeapon->IsElectric && !IsCharged) {
			return(FIRE_REARM);
		}
	}
	return(canfire);
}


/***********************************************************************************************
 * BuildingClass::Toggle_Primary -- Toggles the primary factory state.                         *
 *                                                                                             *
 *    This routine will change the primary factory state of this building. The primary         *
 *    factory is the one that units will be produced from (by default).                        *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Is this building NOW the primary factory?                                          *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/03/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool BuildingClass::Toggle_Primary(void)
{
	if (Class->ToBuild == RTTI_NONE) {
		return(IsLeader);
	}

	// With a queue per factory building there is no primary: every factory owns its queue.
	if (ProductionFaction::Uses_Per_Factory_Queue(House->Has_Build_Queues(), Class->ToBuild)) {
		return(false);
	}

	if (IsLeader) {
		IsLeader = false;
	} else {
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass * building = Buildings[index];

			if (!building->IsInLimbo && building->House == House && building->Class->ToBuild == Class->ToBuild
				&& (!RuleGate::Primary_Per_Roster() || building->Class->IsTechBuilding == Class->IsTechBuilding)) {
				if (building->IsLeader) {
					building->IsLeader = false;
					building->Mark(MARK_CHANGE);
				}
			}
		}
		IsLeader = true;
		if (House->Is_Player_Control()) {
			Speak(VOX_PRIMARY_SELECTED);
		}
	}
	Mark(MARK_CHANGE);
	if (House == PlayerPtr) {
		Map.Column[0].IsToRedraw = true;
		Map.Column[1].IsToRedraw = true;
		Map.SidebarClass::IsToRedraw = true;
		Map.IsToBlitSidebar = true;
		Map.Flag_To_Redraw();
	}
	return(IsLeader);
}


// Is one of the soldiers garrisoning the structure no friend of the house given?
static bool Garrison_Has_Foe_Of(BuildingClass const * building, HouseClass * house)
{
	int const count = building->Cargo.How_Many();
	int seen = 0;
	for (ObjectClass const * object = building->Cargo.Attached_Object(); object != NULL && seen < count; object = object->Next, seen++) {
		TechnoClass const * occupant = object->Is_Techno() ? static_cast<TechnoClass const *>(object) : NULL;
		if (occupant != NULL && occupant->House != NULL && !house->Is_Ally(occupant->House)) {
			return(true);
		}
	}
	return(false);
}


/***********************************************************************************************
 * BuildingClass::Captured -- Captures the building.                                           *
 *                                                                                             *
 *    This routine will change the owner of the building. It handles updating any related      *
 *    game systems as a result. Factories are the most prone to have great game related        *
 *    consequences when captured. This could also affect the sidebar and building ownership.   *
 *                                                                                             *
 * INPUT:   newowner -- Pointer to the house that is now the new owner.                        *
 *                                                                                             *
 * OUTPUT:  Was the capture attempt successful?                                                *
 *                                                                                             *
 * WARNINGS:   Capturing could fail if the house is already owned by the one specified or      *
 *             the building isn't allowed to be captured.                                      *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/03/1995 JLB : Created.                                                                 *
 *   07/05/1995 JLB : Fixed production problem with capturing enemy buildings.                 *
 *=============================================================================================*/
bool BuildingClass::Captured(HouseClass * newowner)
{
	if (newowner != House) {

		IsIonHijacked = false;

		if (Class->IsCloakGenerator) {
			newowner->HasCloakGenerator = true;
		}

		/*
		**	Make sure the capturer isn't spying on his own building, and if
		**	it was a radar facility, update the target house's RadarSpied field.
		*/
		if (SpiedBy & (1<<(newowner->HeapID)) ) {
			SpiedBy -= (1<<(newowner->HeapID));
			if (Class->IsRadar) {
				Update_Radar_Spied();
			}
		}

		IsLeader = false;
		QueueNumber = 0;

		if (Class->IsLaserFencePost) {
			Update_Laser_Fence_Connections(0);
		}

		// A Musical Chairs swap hands a whole base over: no voice, record or capture pay per building.
		bool const swap = MusicalChairs::Is_Swapping();
		if (House->Is_Player_Control() || newowner->Is_Player_Control()) {
			if (!swap) {
				Speak(Capture_Voice(this, newowner));
			}
			Map.PowerClass::IsToRedraw = true;
			Map.Flag_To_Redraw(GS_REDRAW_DIRTY);
		}

		IsToDisplay = true;

		if (!swap) {
			Achievements_Note_Capture(this, House, newowner, nullptr);
			ThreatSensor_Note_Capture(this, House, newowner);
		}
		// The captor gets the structure, never the Threat Rating Node plugged into it.
		if (House->Is_Threat_Node_Host(this)) {
			House->Threat_Node_Lost(false);
		}

		/*
		** Tech structure capture bonus:
		** Oil Derrick (CAOIILD): startup credits
		*/
		int startup = Class->ProduceCashStartup;
		if (startup == 0 && (Phase2_Optimisations ? (Class->Tech_Name_Flags() & BuildingTypeClass::TECHNAME_OIL_DERRICK) != 0 : stricmp(Class->IniName, "CAOIILD") == 0)) {
			startup = 1000;
		}
		if (startup > 0 && newowner != NULL && !Is_Neutral_Or_Special_House(newowner) && !swap) {
			newowner->Refund_Money(startup);
		}

		/*
		**	Add this building to the list of buildings captured this game. For internet stats purposes.
		*/
		if (newowner != NULL && newowner->CapturedBuildings != NULL && !swap) {
			newowner->CapturedBuildings->Increment_Unit_Total (Class->HeapID);
		}

		/*
		**	If there is something loaded, then it gets captured as well. The soldiers of a
		**	garrison are not: they keep their own house, and when one of them is no friend of
		**	the new owner the garrison is put out first.
		*/
		TechnoClass * tech = Cargo.Attached_Object();
		if (Class->CanBeOccupied) {
			if (!swap && Garrison_Has_Foe_Of(this, newowner)) {
				Eject_Garrison(false);
			}
		} else if (tech) {
			tech->Captured(newowner);
		}

		/*
		**	If something isn't technically attached, but is sitting on this
		**	building for another reason (e.g., helicopter on helipad), then it
		**	gets captured as well.
		*/
		TechnoClass * captured_slots[MultiDock::MAX_SLOTS] = {};
		bool captured_tethered[MultiDock::MAX_SLOTS] = {};
		int captured_slot_indices[MultiDock::MAX_SLOTS] = {};
		int captured_slot_count = 0;
		tech = NULL;
		bool was_in_radio_contact = false;
		bool was_tethered = false;
		if (Is_Multi_Dock()) {
			int const cap = Dock_Capacity();
			for (int s = 0; s < cap; s++) {
				TechnoClass * occupant = dynamic_cast<TechnoClass *>(DockSlots[s]);
				if (occupant == NULL) {
					continue;
				}
				if (Transmit_Message(RADIO_NEED_TO_MOVE, occupant) == RADIO_ROGER
					&& ::Distance(Point2D(occupant->Center_Coord()), Point2D(Docking_Coord_For_Slot(s))) < CELL_LEPTON / 4) {
					captured_slots[captured_slot_count] = occupant;
					captured_tethered[captured_slot_count] = occupant->IsTethered;
					captured_slot_indices[captured_slot_count] = s;
					captured_slot_count++;
					occupant->Captured(newowner);
				} else {
					Release_Dock_Slot(occupant);
					Transmit_Message(RADIO_RUN_AWAY, occupant);
					Transmit_Message(RADIO_OVER_OUT, occupant);
				}
			}
		} else {
			tech = Contact_With_Whom();
			if (tech) {
				bool const civ_aerial = (Class->IsAerialRefinery && tech->RTTI == RTTI_UNIT
					&& static_cast<UnitClass const *>(tech)->Class->IsAerialHarvester
					&& tech->House != NULL && tech->House->Class != NULL
					&& tech->House->Class->IsMultiplayPassive);
				if (civ_aerial) {
					// Civilian aerial harvesters keep their neutral house and stay docked across rig capture.
					was_tethered = tech->IsTethered;
					was_in_radio_contact = true;
				} else if (Transmit_Message(RADIO_NEED_TO_MOVE) == RADIO_ROGER && (Class->IsWeaponsFactory || ::Distance(tech->Center_Coord(), Docking_Coord()) < CELL_LEPTON / 4) ) {
					was_tethered = tech->IsTethered;
					tech->Captured(newowner);
					was_in_radio_contact = true;
				} else {
					Transmit_Message(RADIO_RUN_AWAY);
					Transmit_Message(RADIO_OVER_OUT);
				}
			}
		}

		for (int u = 0; u < Units.Count(); u++) {
			UnitClass * unit = Units[u];
			if (unit != NULL && unit->IsActive && unit->NearbyObject == this && (unit->House == NULL || !newowner->Is_Ally(unit->House))) {
				if (Class->IsAerialRefinery && unit->Class->IsAerialHarvester && unit->House != NULL && unit->House->Class != NULL && unit->House->Class->IsMultiplayPassive) {
					continue;
				}
				unit->NearbyObject = NULL;
			}
		}

		/*
		**	Abort any computer production in progress.
		*/
		if (Factory) {
			Factory->Abandon();
			delete (FactoryClass *)Factory;
			Factory = NULL;
		}

		/*
		**	Decrement the factory counter for the original owner.
		*/
		House->Active_Remove(this);

		/*
		**	Flag that both owners now need to update their buildable lists.
		*/
		House->IsRecalcNeeded = true;
		newowner->IsRecalcNeeded = true;
		HouseClass * oldowner = House;
		TargetClass tocap = this;

		if (!IsCaptured) {
			ActLike = ProductionFaction::Object_Origin(ActLike, false, ProductionFaction::House_Origin(House));
		}
		IsCaptured = true;
		if (Class == Rule->BuildConst[0]) {
			oldowner->ConYards.Delete(this);
		}

		if (Class->IsCloakGenerator) {
			Disable_Cloak_Generator();
			CurrentCloakRadius = 1;
			Cloaking_AI(true);
		}
		if (Class->IsSensorArray) {
			Disable_Sensor_Array();
		}

		BASECLASS::Captured(newowner);
		UrbanDirector::Mark_Base_Dirty(oldowner, PositionCell, false);
		UrbanDirector::Mark_Base_Dirty(newowner, PositionCell, false);

		if (Class->IsCloakGenerator && Is_Powered_On()) {
			Enable_Cloak_Generator();
		}
		if (Class->IsSensorArray && Is_Powered_On()) {
			Enable_Sensor_Array();
		}

		oldowner->ToCapture = this;
		oldowner->Recalc_Center();
		House->Recalc_Center();

		if (House->ToCapture == this) {
			House->ToCapture = NULL;
		}

		if (oldowner->Is_Player_Control() && Map.PendingObject != NULL) {
			bool const lost_cy = Class->IsConstructionYard && oldowner->BQuantity.Value(Rule->BuildConst[0]->HeapID) == 0;
			TechnoTypeClass const * ptype = (Map.PendingObject->RTTI == RTTI_BUILDINGTYPE || Map.PendingObject->RTTI == RTTI_UNITTYPE
				|| Map.PendingObject->RTTI == RTTI_INFANTRYTYPE || Map.PendingObject->RTTI == RTTI_AIRCRAFTTYPE)
				? static_cast<TechnoTypeClass const *>(Map.PendingObject) : NULL;
			bool const lost_builder = ptype != NULL && (ptype->Who_Can_Build_Me(true, false, true, oldowner) == NULL || !oldowner->Keeps_Prerequisites(ptype));
			if (lost_cy || lost_builder) {
				Map.Cancel_Pending_Placement();
			}
		}

		/*
		**	Increment the factory count for the new owner.
		*/
		House->Active_Add(this);

		if (Class->IsAerialRefinery && !Is_Neutral_Or_Special_House(House) && Storage.Get_Total_Amount() > 0) {
			// Captured offshore processing platforms refine directly into spendable credits with
			// no silage cap: immediately cash out any neutral-stockpiled Tiberium on capture so
			// it yields an instant windfall instead of filling silos or triggering "Silos needed".
			int slot = Storage.First_Used_Slot();
			while (slot != -1) {
				int const amount = Storage.Decrease_Amount(0x7FFFFFFF, slot);
				if (amount <= 0) {
					break;
				}
				House->Tiberium.Decrease_Amount(amount, slot);
				if (slot >= 0 && slot < Tiberiums.Count() && Tiberiums[slot] != NULL) {
					House->PointTotal += amount * 5;
					House->HarvestedCredits += amount * Tiberiums[slot]->CreditValue;
					House->Credits = TiberiumStorage::Add_Credits(House->Credits, amount, Tiberiums[slot]->CreditValue);
				}
				slot = Storage.First_Used_Slot();
			}
			Mark(MARK_CHANGE);
			for (int index = 0; index < Buildings.Count(); index++) {
				BuildingClass * b = Buildings[index];
				if (b != NULL && !b->IsInLimbo && b->House == House && b->Class->IsSiloDamage) {
					b->Mark(MARK_CHANGE);
				}
			}
		}

		IsRepairing = false;
		Grand_Opening(true);

		if (Class->IsLaserFencePost) {
			Init_Laser_Fence(RuleGate::Laser_Fence_Rise());
			Init_Laser_Fence_Frame();
		}

		/*
		**	Perform a look operation when captured if it was the player
		**	that performed the capture.
		*/
		if (House->Is_Player_Control() || (Session.Type != GAME_NORMAL && Rule->IsAllyReveal && House->Is_Ally(PlayerPtr))) {
			Look(false);
		}

		/*
		**	If it was spied upon by the player who just captured it, clear the
		**	spiedby flag for that house.
		*/
		if (SpiedBy & (1 << (newowner->HeapID))) {
			SpiedBy &= ~(1 << (newowner->HeapID));
		}
		if (Rule->SpyEffects) {
			// A change of owner ends every spy's access; running blackouts on the old owner keep their timers.
			SpiedBy = 0;
			if (Class->IsRadar) {
				Recalc_Radar_Spied(oldowner, NULL);
				Recalc_Radar_Spied(House, NULL);
			}
		}

		Update_Anim_Appearance();

		if (Class == Rule->BuildConst[0]) {
			newowner->ConYards.Add(this);
		}

		if (Class->ToBuild != RTTI_NONE) {
			oldowner->Update_Factories(Class->ToBuild);
			newowner->Update_Factories(Class->ToBuild);
		}

		if (captured_slot_count > 0) {
			for (int c = 0; c < captured_slot_count; c++) {
				if (captured_slots[c] != NULL && Establish_Dock_Contact(captured_slots[c], captured_slot_indices[c]) && captured_tethered[c]) {
					IsTethered = true;
					captured_slots[c]->IsTethered = true;
				}
			}
		} else if (was_in_radio_contact && tech != NULL) {
			Transmit_Message(RADIO_HELLO, tech);
			if (was_tethered) {
				IsTethered = true;
				tech->IsTethered = true;
			}
		}

		if (Session.Type != GAME_NORMAL && !newowner->Is_Human_Player() && !swap) {
			if (newowner->ABQuantity.Value(Class->HeapID) > 1 || Class->ToBuild != RTTI_BUILDINGTYPE) {
				Sell_All_Upgrades();
			}
		}

		if (TechPower::Capture_Switches_On(RuleGate::Power_Plant_Toggle() && Rule->PowerPlantToggle, newowner->Is_Human_Player(), IsOn, Supplies_Power())) {
			Turn_On(true);
		}

		// First capture by a non-passive house spawns one free aerial harvester perched on the rig's helipad.
		if (!ScenarioInit && !Debug_Map && AirHarv::Can_Capture_Spawn_Free_Unit(
				Class->FreeUnit != NULL,
				Class->IsFreeUnitOnCapture,
				IsCaptureFreeUnitSpawned,
				newowner->Class != NULL && newowner->Class->IsMultiplayPassive)) {
			IsCaptureFreeUnitSpawned = true;
			UnitClass * unit = new UnitClass(Class->FreeUnit, House);
			if (unit != NULL) {
				if (Class->IsAerialRefinery && unit->Class->IsAerialHarvester) {
					if (unit->Unlimbo_On_Aerial_Dock(this)) {
						unit->LastRefinery = this;
						unit->Assign_Mission(MISSION_HARVEST);
						unit->Commence();
					} else {
						delete unit;
					}
				} else {
					Cell const spot = Map.Nearby_Location(PositionCoord.As_Cell(), unit->Class->Speed, -1, unit->Class->MZone, false, Point2D(1, 1), false, true, false, false);
					if (spot != CELL_NONE && unit->Unlimbo(spot.As_Coord(), DIR_SW)) {
						unit->Assign_Mission(MISSION_HARVEST);
						unit->Commence();
					} else {
						delete unit;
					}
				}
			}
		}

		oldowner->IsRecalcNeeded = true;
		newowner->IsRecalcNeeded = true;

		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * BuildingClass::Sort_Y -- Returns the building coordinate used for sorting.                  *
 *                                                                                             *
 *    The coordinate value returned from this function should be used for sorting purposes.    *
 *    It has special offset adjustment applied so that vehicles don't overlap (as much).       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with a coordinate value suitable to be used for sorting.                   *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/23/1995 JLB : Created.                                                                 *
 *   06/19/1995 JLB : Handles buildings that come with bibs built-in.                          *
 *=============================================================================================*/
int BuildingClass::Sort_Y(void) const
{
	int y = BASECLASS::Sort_Y();
	return(y + (Class->IsTurretAnimAVoxel != 0 ? 32 : 0) - (Class->IsGate != 0 ? 16 : 0));
}


/***********************************************************************************************
 * BuildingClass::Can_Enter_Cell -- Determines if building can be placed down.                 *
 *                                                                                             *
 *    This routine will determine if the building can be placed down at the location           *
 *    specified.                                                                               *
 *                                                                                             *
 * INPUT:   cell  -- The cell to examine. This is usually the cell of the upper left corner    *
 *                   of the building if it were to be placed down.                             *
 *                                                                                             *
 * OUTPUT:  Returns with the move legality value for placement at the location specified. This *
 *          will either be MOVE_OK or MOVE_NO.                                                 *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/25/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
MoveType BuildingClass::Can_Enter_Cell(CellClass const * cell, FacingType dir, int cell_height, CellClass const *, bool) const
{
	Cell c = cell->CellID;
	if (Class->UndeploysInto && IsDown && !IsInLimbo) {
		if (ScenarioInit) {
			return(MOVE_OK);
		}
		if (!Map.In_Local_Radar(c)) {
			return(MOVE_NO);
		}
		SpeedType const speed = (Class->UndeploysInto->Speed != SPEED_NONE) ? Class->UndeploysInto->Speed : Class->Speed;
		if (speed == SPEED_FLOAT) {
			return((cell->Passability == PASSABLE_WATER && !cell->Is_Bridge_Here()) ? MOVE_OK : MOVE_NO);
		}
		if (speed == SPEED_HOVER || speed == SPEED_AMPHIBIOUS) {
			return((cell->Passability == PASSABLE_LAND || cell->Passability == PASSABLE_WATER || cell->Is_Bridge_Here()) ? MOVE_OK : MOVE_NO);
		}
		if (speed == SPEED_WINGED) {
			return(MOVE_OK);
		}
		return((cell->Passability == PASSABLE_LAND || cell->Is_Bridge_Here()) ? MOVE_OK : MOVE_NO);
	}

#if 0
	if (!Debug_Map && ScenarioInit == 0 && Session.Type == GAME_NORMAL && House->IsPlayerControl && !Map[cell].IsMapped) {
		return(MOVE_NO);
	}
#endif

	return(Class->Legal_Placement(c, House) ? MOVE_OK : MOVE_NO);
}


/***********************************************************************************************
 * BuildingClass::Can_Demolish -- Can the player demolish (sell back) the building?            *
 *                                                                                             *
 *    Determines if the player can sell this building. Selling is possible if the building     *
 *    is not currently in construction or deconstruction animation.                            *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Can the building be demolished at this time?                                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/25/1995 JLB : Created.                                                                 *
 *   07/01/1995 JLB : If there is no buildup data, then the building can't be sold.            *
 *   07/17/1995 JLB : Cannot sell a refinery that has a harvester attached.                    *
 *=============================================================================================*/
bool BuildingClass::Can_Demolish(void) const
{
	if (IsRubble) {
		return(false);
	}
	bool const busy = BState == BSTATE_CONSTRUCTION || Mission == MISSION_DECONSTRUCTION || Mission == MISSION_CONSTRUCTION;
	return(SellLogic::Can_Demolish(HasBuildupData, Sell_Flags_For(this), House->FirestormDefenseActivated, busy));
}


/// <summary>
/// Clears any object loitering on the weapons factory door.
/// This routine is used to make room for a vehicle that is about to drive out of the
/// factory. Whatever is sitting on the exit cell, along with anything in the cells
/// immediately around it, is told to scatter.
/// </summary>
/// <returns>bool; Was something found blocking the door and moved along?</returns>
bool BuildingClass::Clear_Weapons_Factory_Bib(void)
{
	if (Class->IsWeaponsFactory) {

		Cell exit = Class->ExitList[8];
		Cell cell = exit + PositionCell;
		Cell cell2 = cell;
		Coord coord = cell.As_Coord();
		CellClass * cellptr = &Map[cell2];

		TechnoClass * tech = cellptr->Cell_Techno(Point2D(0,0), false, this);
		if (tech != NULL) {
			DebugString("Weapons factory clearing %s from bib\n", (const char *)tech->TClass->IniName);
			cellptr->Incoming(COORD_NONE, true, true);

			/*
			**	Scatter everything around the weapon's factory door.
			*/
			for (FacingType f = FACING_FIRST; f < FACING_COUNT; f++) {
				CellClass * cptr = &cellptr->Adjacent_Cell(f);
				TechnoClass * tech = cptr->Cell_Techno(Point2D(0,0), false, this);
				if (tech != NULL) {
					DebugString("Weapons factory clearing %s from bib area\n", (const char *)tech->TClass->IniName);
					cptr->Incoming(coord, true, true);
				}
			}
			return(true);
		}
	}
	return(false);
}


/*
**	Idle turret sweep for turreted defenses (component tower + Vulcan/RPG/SAM upgrades, Nod
**	laser turret, SAM site, any building with a rotating turret). Obelisk-style structures
**	(Turret=no, or a charge animation that is driven off PrimaryFacing) are left alone.
**
**	This is simulation state, not render-only: PrimaryFacing decides how long a turret must
**	turn before it may fire (Can_Fire FIRE_FACING), so the sweep runs from the guard mission
**	in the fixed building processing order and draws from the scenario RNG (Random_Pick).
**	The hold interval lives in TechnoClass::IdleTimer, which buildings did not otherwise use
**	and which is already saved and CRC'd.
**
**	Every 5..8 seconds the turret turns by 45..135 degrees at its normal ROT and then holds.
**	It runs only under [General] DefenseIdleSweep=yes, which only the Definitive overlay sets.
**	Note: DirType(int) is a raw 16-bit binary angle, so a 0..255 pick must go through Dir256
**	(the earlier 'static_cast<DirType>(Random_Pick(0, 255))' turned turrets by < 1.5 degrees).
*/
static bool Building_Has_Idle_Turret(BuildingClass const * bld)
{
	if (bld == NULL || bld->Class == NULL) return(false);
	if (!bld->Is_Turret_Equipped() || !bld->Is_Weapon_Equipped()) return(false);
	if (bld->Class->IsHasChargeAnim || bld->Class->IsEMPulseCannon) return(false);
	if (_stricmp(bld->Class->IniName, "NAOBEL") == 0) return(false);
	return(true);
}

/*
**	Hold time between idle turns: 5..8 s from the sim RNG, plus a fixed per-building phase
**	(ID*37 mod 1 s) so turrets placed together never turn on the same frame.
*/
static int Building_Idle_Turret_Delay(BuildingClass const * bld)
{
	return(Random_Pick(5 * TICKS_PER_SECOND, 8 * TICKS_PER_SECOND) + (int)(((unsigned)bld->Fetch_ID() * 37u) % TICKS_PER_SECOND));
}

static void Building_Idle_Turret_Hold(BuildingClass * bld)
{
	if (Building_Has_Idle_Turret(bld)) {
		bld->IdleTimer = Building_Idle_Turret_Delay(bld);
	}
}

static void Building_Idle_Turret_Sweep(BuildingClass * bld)
{
	if (!Building_Has_Idle_Turret(bld)) return;
	if (!bld->IsActive || bld->IsInLimbo || !bld->Is_Weapon_Powered_On(0)) return;
	if (bld->PrimaryFacing.Is_Rotating()) return;
	if (bld->IdleTimer != 0) return;

	/*
	**	Turn 45..135 degrees either way (short turns keep the rotating -- and so redrawn --
	**	time down to well under a second at stock ROT), then hold.
	*/
	int const current = (int)bld->PrimaryFacing.Current().As_Dir256();
	int turn = Random_Pick((int)DIR_STEP_8, (int)(DIR_STEP_8 + DIR_STEP_4));
	if (Random_Pick(0, 1) == 0) turn = -turn;
	bld->PrimaryFacing.Set_Desired(DirType((Dir256)((current + turn) & DIR_MAX)));
	bld->IdleTimer = Building_Idle_Turret_Delay(bld);
}

/***********************************************************************************************
 * BuildingClass::Mission_Guard -- Handles guard mission for combat buildings.                 *
 *                                                                                             *
 *    Buildings that can attack are given this mission. They will wait until a suitable target *
 *    comes within range and then launch into the attack mission. Buildings that have no       *
 *    weaponry will just sit in this routine forever.                                          *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of game frames to delay before this routine will be called *
 *          again.                                                                             *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/25/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int BuildingClass::Do_MISSION_GUARD(void)
{
	bool isfacility;
	bool hascontact;
	bool istechno;
	bool entermission;
	bool inrange;
	bool tomove;

	/*
	**	If this building has a weapon, then search for a target to attack. When
	**	a target is found, switch into attack mode to deal with the threat.
	*/
	if (Is_Weapon_Equipped()) {

		/*
		**	Weapon equipped buildings are ALWAYS ready to launch into another mission if
		**	they are sitting around in guard mode.
		*/
		IsReadyToCommence = true;

		auto is_chem = [](SuperWeaponType sw) {
			return(sw != SUPER_NONE && sw >= 0 && sw < SuperWeaponTypes.Count() && SuperWeaponTypes[sw]->Type == SUPER_CHEM_MISSILE);
		};
		if (!Class->IsEMPulseCannon && !is_chem(Fetch_Super_Weapon()) && !is_chem(Fetch_Super_Weapon2()) && !is_chem(Fetch_Super_Weapon3())) {

			/*
			**	If there is no target available, then search for one.
			*/
			if (TarCom == NULL && TClass->IsCanPassiveAcquire && !(Class->IsTechBuilding && Is_Neutral_Or_Special_House(House))) {
				ThreatType threat = THREAT_NORMAL;
				Assign_Target(Greatest_Threat(threat, PositionCoord, false));

				// Idle turret sweep (see Building_Idle_Turret_Sweep); Definitive rules only, the original turret holds still.
				if (Rule->DefenseIdleSweep) {
					if (TarCom == NULL) {
						Building_Idle_Turret_Sweep(this);
					} else {
						Building_Idle_Turret_Hold(this);
					}
				}
			}

			/*
			**	There is a valid target. Switch into attack mode right away.
			*/
			if (TarCom != NULL) {
				Assign_Mission(MISSION_ATTACK);
				Commence();
				return(1);
			}
		}
	} else {

		if (Class->IsHasStupidGuardMode) {
			return(100);
		}

		/*
		**	This is the very simple state machine that basically does
		**	nothing. This is the mode that non weapon equipped buildings
		**	are normally in.
		*/
		enum {
			INITIAL_ENTRY,
			IDLE
		};
		switch (Status) {
			case INITIAL_ENTRY:
				Begin_Mode(BSTATE_IDLE);
				Status = IDLE;
				break;

			case IDLE:

				/*
				**	Special case to break out of guard mode if this is a repair
				**	facility and there is a customer waiting at the grease pit.
				*/
				isfacility = Class->IsCanUnitRepair || Class->IsCanUnitReload;
				hascontact = Contact_With_Whom() != 0;

				istechno = false;
				if (hascontact) {
					istechno = Contact_With_Whom()->Is_Techno();
				}

				entermission = false;
				if (istechno) {
					entermission = ((TechnoClass *)Contact_With_Whom())->Mission == MISSION_ENTER;
				}

				inrange = false;
				if (entermission) {
					inrange = ::Distance(Point2D(Docking_Coord()), Point2D(Contact_With_Whom()->Center_Coord())) < 0x96;
				}

				tomove = false;
				if (inrange) {
					tomove = Transmit_Message(RADIO_NEED_TO_MOVE) == RADIO_ROGER;
				}

				if (isfacility && hascontact && istechno && entermission && inrange && tomove) {

					Assign_Mission(MISSION_REPAIR);
					return(1);
				}

				if (Class->IsWeaponsFactory) {
					Clear_Weapons_Factory_Bib();
				}

				break;

			default:
				break;
		}

		if (Class->IsCanUnitReload && !Is_Multi_Dock() && In_Radio_Contact()) {
			if (Transmit_Message(RADIO_PREPARED) != RADIO_ROGER &&
				Transmit_Message(RADIO_NEED_TO_MOVE) == RADIO_ROGER) {
				Assign_Mission(MISSION_REPAIR);
			}
		}

		if (Class->IsCanUnitRepair) {
			return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
		} else {
			return(Current_Mission_Control().Normal_Delay() * 3 + Random_Pick(0, 2));
		}
	}

	return(Current_Mission_Control().AA_Delay() + Random_Pick(0, 2));
}


/// <summary>
/// Handles the guard area mission for a building.
/// A building cannot leave its foundation, so guarding an area amounts to the same thing
/// as guarding itself. This routine defers to the normal guard mission.
/// </summary>
/// <returns>Returns with the delay in game frames before this mission should be processed
/// again.</returns>
int BuildingClass::Do_MISSION_GUARD_AREA(void)
{
	return(Do_MISSION_GUARD());
}


/***********************************************************************************************
 * BuildingClass::Mission_Construction -- Handles mission construction.                        *
 *                                                                                             *
 *    This routine will handle mission construction. When this mission is complete, the        *
 *    building will begin normal operation.                                                    *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of game frames to delay before calling this routine        *
 *          again.                                                                             *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/25/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int BuildingClass::Do_MISSION_CONSTRUCTION(void)
{
	enum {
		INITIAL,
		DURING
	};
	switch (Status) {
		case INITIAL:
			Begin_Mode(BSTATE_CONSTRUCTION);
			Transmit_Message(RADIO_BUILDING);
			if (Class->AuxSound1 != VOC_NONE /*&& House->IsPlayerControl*/) {
				Sound_Effect(Class->AuxSound1, PositionCoord);
			}
			IsToDisplay = true;
			Status = DURING;
			break;

		case DURING:
			IsToDisplay = true;
			if (IsReadyToCommence) {

				/*
				**	When construction is complete, then transmit this
				**	to the construction yard so that it can stop its
				**	construction animation.
				*/
				Transmit_Message(RADIO_COMPLETE);		// "I'm finished."
				Transmit_Message(RADIO_OVER_OUT);		// "You're free."
				Begin_Mode(BSTATE_IDLE);
				Grand_Opening();
				Assign_Mission(MISSION_GUARD);
				if (!Class->IsLaserFence) {
					PrimaryFacing.Set(Class->StartFace);
				}
			}
			break;

		default:
			break;
	}
	return(1);
}


/// <summary>
/// Can this building be undeployed back into a vehicle?
/// A building only undeploys if its type names something to undeploy into. Mobile
/// deployers and types that always allow it agree immediately, otherwise the game
/// options decide whether the owner is permitted to pack up and move on.
/// </summary>
bool BuildingClass::Can_Be_Undeployed(void)
{
	if (Class->UndeploysInto != NULL) {

		if (Class->Is_Mobile_Deployer()) {
			return(true);
		}

		if (Class->Can_Always_Undeploy()) {
			return(true);
		}

		if (ArchiveTarget != NULL && Can_Redeploy_Yard()) {
			return(true);
		}
	}

	return(false);
}


/***********************************************************************************************
 * BuildingClass::Mission_Deconstruction -- Handles building deconstruction.                   *
 *                                                                                             *
 *    This state machine is only used when the building is deconstructing as a result of       *
 *    selling.  When this mission is finished, the building will no longer exist.              *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of game frames to delay before calling this routine again. *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/25/1995 JLB : Created.                                                                 *
 *   08/13/1995 JLB : Enable selling of units on a repair bay.                                 *
 *   08/20/1995 JLB : Scatters infantry from scattered starting points.                        *
 *=============================================================================================*/
int BuildingClass::Do_MISSION_DECONSTRUCTION(void)
{
	int i;

	/*
	**	Always force repair off.
	*/
	Repair(0);

	bool selected = IsSelected;

	enum {
		INITIAL,
		HOLDING,
		DURING
	};
	switch (Status) {
		case INITIAL:

			if (Can_Be_Undeployed() && Class->Is_Mobile_Deployer()) {
				Assign_Target(NULL);
			}

			/*
			**	Special check for the repair bay which has the ability to sell
			**	whatever is on it. If there is something on the repair bay, then
			**	it will be sold. If there is nothing on the repair bay, then
			**	the repair bay itself will be sold.
			*/
			// A commandeered vehicle cannot be sold (FootClass::Sell_Back), so the bay under one is sold itself.
			if (Class->IsCanUnitRepair && Transmit_Message(RADIO_NEED_TO_MOVE) == RADIO_ROGER && ::Distance(Center_Coord(), Contact_With_Whom()->Center_Coord()) < 0x96
				&& !(Contact_With_Whom()->RTTI == RTTI_UNIT && ((UnitClass *)Contact_With_Whom())->CommandeeredFrom != HOUSE_NONE)) {
				TechnoClass * tech = Contact_With_Whom();
				Transmit_Message(RADIO_OVER_OUT);
				if (IsOwnedByPlayer) Speak(VOX_UNIT_SOLD);
				tech->Sell_Back(1);
				Assign_Mission(MISSION_GUARD);
				return(1);
			}

			if (UpgradeLevel) {
				const BuildingTypeClass *upgrade = Upgrades[UpgradeLevel - 1];
				BuildingClass *uptr = (BuildingClass *)upgrade->Create_One_Of(House);
				House->Refund_Money(uptr->Refund_Amount());
				delete uptr;
				Remove_Upgrade();
				House->RecalcPower = true;
				House->RecalcRadar = true;
				Adjust_House_Power(House);
				if (IsOwnedByPlayer) Speak(VOX_STRUCTURE_SOLD);
				Assign_Mission(MISSION_GUARD);
				return(1);
			}

			/*
			 * A juggernaut must rotate back to its starting facing before the
			 * deconstruction can proceed.
			 */
			if (Class->IsJuggernaut && (BarrelPitch.Current() != Class->StartPitch || PrimaryFacing.Current() != Class->StartFace)) {
				BarrelPitch.Set_Desired(Class->StartPitch);
				PrimaryFacing.Set_Desired(Class->StartFace);
				return(1);
			}

			End_Anim(BANIM_ALL);

			IsReadyToCommence = false;
			if (Class->IsCanUnitRepair) {
				for (int u = 0; u < Units.Count(); u++) {
					UnitClass * unit = Units[u];
					if (unit != NULL && unit->IsActive && unit->NearbyObject == this) {
						unit->NearbyObject = NULL;
					}
				}
			}
			Transmit_Message(RADIO_RUN_AWAY);

			if (Class->IsLaserFencePost) {
				Toggle_Laser_Fence_Post(false);
			}

			if (Class->IsJuggernaut && (BarrelPitch.Current() != Class->StartPitch || PrimaryFacing.Current() != Class->StartFace)) {
				BarrelPitch.Set_Desired(Class->StartPitch);
				PrimaryFacing.Set_Desired(Class->StartFace);
				return(1);
			}

			if (Class->AuxSound2 != VOC_NONE) {
				Sound_Effect(Class->AuxSound2, PositionCoord);
			}

			Status = HOLDING;
			break;

		case HOLDING:
			if (Is_Multi_Dock()) {
				Release_All_Docks(false);
			} else {
				Transmit_Message(RADIO_OVER_OUT);
			}
			if (!IsTethered) {

				/*
				**	The crew will evacuate from the building. The number of crew
				**	members leaving is equal to the unrecovered cost of the building
				**	divided by 100 (the typical cost of a minigunner infantryman).
				*/
				if (!Can_Be_Undeployed()) {
					int count = How_Many_Survivors();
					bool engineer = false;

					const Cell * list = Occupy_List();
					const Cell * occupy = list;
					int num_cells = 0;
					while (*occupy != REFRESH_EOL) {
						num_cells++;
						occupy++;
					}

					while (count) {

						/*
						**	Ensure that the player only gets ONE engineer and not from a captured
						**	construction yard.
						*/
						const InfantryTypeClass * typ = Crew_Type();
						// After a hundred engineers in a row the survivor does not appear.
						for (int pick = 0; typ != NULL && typ->IsEngineer && engineer; pick++) {
							typ = (pick < 100) ? Crew_Type() : NULL;
						}
						if (typ != NULL && typ->IsEngineer) engineer = true;

						InfantryClass * infantry = NULL;
						if (typ != NULL) infantry = new InfantryClass(typ, House);
						if (infantry != NULL) {
							ScenarioInit++;

							/*
							 * The exit point is biased 36 leptons south of the cell center.
							 */
							Cell newcell = PositionCell + list[Scen->RandomNumber(0, num_cells - 1)];
							Coord coord = Coord(newcell) + Coord(0, 36, 0);
							coord = Map[coord].Closest_Free_Spot(coord, false);

							if (coord != COORD_NONE && infantry->Unlimbo(coord, DIR_N)) {
								if (infantry->Class->IsNominal) infantry->IsTechnician = true;
								ScenarioInit--;
								infantry->Scatter(COORD_NONE, true);
								ScenarioInit++;
								infantry->Assign_Mission(MISSION_MOVE);
							} else {
								delete infantry;
							}
							ScenarioInit--;
						}
						count--;
					}
				}
				IsSurvivorless = true;

				if (House->Is_Player_Control() && !Considered_Vehicle()) {
					Sound_Effect(Rule->SellSound, PositionCoord);
				}
				Status = DURING;
				bool const has_buildup_art = HasBuildupData && Class->Get_Buildup_Data() != NULL;
				if (SellLogic::Uses_Instant_Deconstruction(has_buildup_art, Class->IsFirestormWall)) {
					IsReadyToCommence = true;
				} else {
					Begin_Mode(BSTATE_CONSTRUCTION);
					//Detach_All(true);
					//Transmit_Message(RADIO_OVER_OUT);
					IsReadyToCommence = false;

					if (selected) {
						Select();
					}
				}
				break;
			}
			//Transmit_Message(RADIO_RUN_AWAY);
			break;

		case DURING:
			if (IsReadyToCommence) {
				House->IsRecalcNeeded = true;
				Assign_Target(NULL);
				if (IsOwnedByPlayer && !Can_Be_Undeployed()) Speak(VOX_STRUCTURE_SOLD);

				/*
				**	Construction yards that deconstruct, really just revert back
				**	to an MCV.
				*/
				if (Class->UndeploysInto != NULL &&
					(Class->Is_Mobile_Deployer() ||
					Class->Can_Always_Undeploy() ||
					(ArchiveTarget != NULL && Can_Redeploy_Yard()))
				) {

					if (Class->IsArtillary && (BarrelPitch.Current() != Class->StartPitch || PrimaryFacing.Current() != Class->StartFace)) {
						BarrelPitch.Set_Desired(Class->StartPitch);
						PrimaryFacing.Set_Desired(Class->StartFace);
						return(1);
					}

					/*
					**	A construction yard reverts to its side's own base unit: a yard that
					**	acts like Nod undeploys into NMCV, a GDI one into MCV (see BaseUnit=).
					*/
					UnitTypeClass const * undeploy = Class->UndeploysInto;
					if (Rule->Is_Base_Unit(undeploy) && Rule->Base_Unit_For(ActLike) != NULL) {
						undeploy = Rule->Base_Unit_For(ActLike);
					}
					ScenarioInit++;
					UnitClass * unit = new UnitClass(undeploy, House);
					ScenarioInit--;
					if (unit != NULL) {

						/*
						**	Unlimbo the MCV onto the map. The MCV should start in the same
						**	health condition that the construction yard was in.
						*/
						double ratio = HealthRatio;
						int money = Refund_Amount();
						AbstractClass * arch = ArchiveTarget;

						Coord place;
						if (Class->Is_Mobile_Deployer()) {
							place = PositionCoord;
						} else {
							Coord adjacent = Adjacent_Cell(PositionCoord, DIR_SE);
							place = Coord_Snap(adjacent);
						}

						if (LightSource != NULL) {
							LightSource->Disable(false);
						}

						DynamicVectorClass<TechnoClass *> targetters;

						/*
						 * Collect everything that was targeting this building so that it
						 * can be retargeted onto the undeployed unit. Engineers that were
						 * trying to capture the building just lose their target.
						 */
						for (i = 0; i < Technos.Count(); i++) {
							TechnoClass * tptr = Technos[i];
							if (tptr->TarCom != NULL && tptr->TarCom->RTTI == RTTI_BUILDING && tptr->TarCom == this && tptr->IsActive && tptr != this && tptr != unit) {
								if (tptr->Is_Renovator()) {
									tptr->Assign_Target(NULL);
								} else {
									targetters.Add(tptr);
								}
							}
						}

						Limbo();
						Dir256 dir = Class->Deploy_Facing();
						if (unit->Unlimbo(place, dir)) {
							unit->Strength = (int)(unit->Class_Of()->MaxStrength * ratio);
							unit->Strength = std::max(unit->Strength, 1);
							unit->ActLike = ActLike;
							unit->Group = Group;
							unit->Veterancy.Experience = Veterancy.Experience;
							unit->LimpetType = LimpetType;
							unit->LimpetSpeedFactor = LimpetSpeedFactor;
							unit->VoiceSeed = DeployedVehicle::Carry_Voice_Seed(VoiceSeed, ID);

							if (Class->IsArtillary || Class->IsJuggernaut) {
								unit->BarrelPitch.Set(Class->StartPitch);
							}

							/*
							**	Lift the move destination from the building and assign
							**	it to the unit.
							*/
							if (arch != NULL) {
								unit->Assign_Destination(arch);
								unit->Assign_Mission(MISSION_MOVE);
							}

							if (Tag != NULL) {
								unit->Attach_Tag(Tag);
								Tag->AttachCount--;
								Tag = NULL;
							}

							if (selected) {
								unit->Select();
							}

							for (i = 0; i < targetters.Count(); i++) {
								targetters[i]->Assign_Target(unit);
							}

						} else {

							/*
							**	If, for some strange reason, the MCV could not be placed on the
							**	map, then give the player some money to compensate.
							*/
							House->Refund_Money(money);
							delete unit;
						}
					} else {
						House->Refund_Money(Refund_Amount());
					}
					Detach_All();
					Delete_Me();
					Adjust_House_Power(House);

				} else {

					#if 0
					/*
					**	Selling off a gap generator will cause the cells it affects
					**	to stop being jammed.
					*/
					if (*this == STRUCT_GAP) {
						Remove_Gap_Effect();
					}
					#endif

					/*
					**	A sold building still counts as a kill, but it just isn't directly
					**	attributed to the enemy.
					*/
					WhoLastHurtMe = HOUSE_NONE;
					Record_The_Kill(NULL);

					if (LightSource != NULL) {
						LightSource->Disable(false);
					}

					/*
					**	The player gets part of the money back for the sell.
					*/
					House->Refund_Money(Refund_Amount());
					//House->Stole(-Refund_Amount());
					Limbo();

					StorageClass *storage = &Storage;
					int i = storage->First_Used_Slot();
					while (i != -1) {
						int amount = storage->Decrease_Amount(storage->Get_Amount(i), i);
						House->Harvested(amount, TiberiumType(i));
						i = storage->First_Used_Slot();
					}

					/*
					**	Finally, delete the building from the game.
					*/
					Delete_Me();

					Adjust_House_Power(House);
					if (Class->IsCloakGenerator) {
						Disable_Cloak_Generator();
						CurrentCloakRadius = 1;
						Cloaking_AI(true);
					}
				}
			}
			break;

		default:
			break;
	}
	return(1);
}


/// <summary>
/// Outside the campaign, a defence shooting at a structure that is no defence itself looks around again about as often
/// as it does on guard, and changes to a unit or an armed structure that has come into range. A human's order stands.
/// </summary>
void BuildingClass::Look_For_Better_Target(void)
{
	if (Session.Type == GAME_NORMAL || TarCom == NULL || !DefenceTarget::Look_Due(Frame, Fetch_ID(), MissionControl[MISSION_GUARD].AA_Delay())) {
		return;
	}
	TechnoClass const * const target = Dynamic_Cast<TechnoClass const *>((AbstractClass const *)TarCom);
	if (target == NULL || !TClass->IsCanPassiveAcquire || !DefenceTarget::Looks_Again(Is_First_Defence_Target(target), IsTargetOrdered)) {
		return;
	}
	AbstractClass * const found = Greatest_Threat(THREAT_NORMAL, PositionCoord, false);
	TechnoClass const * const better = Dynamic_Cast<TechnoClass const *>((AbstractClass const *)found);
	if (better != NULL && Is_First_Defence_Target(better)) {
		Assign_Target(found);
	}
}


/***********************************************************************************************
 * BuildingClass::Mission_Attack -- Handles attack mission for building.                       *
 *                                                                                             *
 *    Buildings that can attack are processed by this attack mission state machine.            *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of game frames to delay before calling this routine        *
 *          again.                                                                             *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/25/1995 JLB : Created.                                                                 *
 *   02/22/1996 JLB : SAM doesn't lower back into ground.                                      *
 *=============================================================================================*/
int BuildingClass::Do_MISSION_ATTACK(void)
{
	AircraftClass *air;

	if (Class->IsSAM) {
		switch (Status) {

			/*
			**	This is the target tracking state of the launcher. It will rotate
			**	to face the current TarCom of the launcher.
			*/
			case SAM_READY:
				{
					BuildingTypeClass const * weapon_source = Weapon_Source_Type(0);
					if (((Class->IsPowered && Class->Drain > 0) || (weapon_source != NULL && weapon_source->IsPowered && weapon_source->Drain > 0)) && House->Power_Fraction() < 1) {
						return(1);
					}
				}
				//if (TarCom == NULL || !Is_Target_Aircraft(TarCom) || As_Aircraft(TarCom)->Height == 0) {
				air = dynamic_cast<AircraftClass *>(TarCom);
				if (TarCom == NULL || CarryallRules::SAM_Drops_Target(air != NULL, air != NULL ? air->Height : 0, air != NULL && air->Is_Low_Loaded_Carryall())) {
					Assign_Target(NULL);
					Status = SAM_READY;
					Assign_Mission(MISSION_GUARD);
					Commence();
					return(1);
				} else {
					/*
					**	SAMTracksWhileTurning re-aims every pass so the turret tracks a moving aircraft
					**	continuously; the original finishes each turn before it looks again.
					*/
					if (!Rule->SAMTracksWhileTurning) {
						if (!PrimaryFacing.Is_Rotating()) {
							if (DIR_STEP_8 >= (PrimaryFacing.Current() - Aim_Direction(TarCom))) {
								Status = SAM_FIRING;
							} else {
								PrimaryFacing.Set_Desired(Aim_Direction(TarCom));
							}
						}
					} else {
						DirType aim = Aim_Direction(TarCom);
						if (DIR_STEP_8 >= (PrimaryFacing.Current() - aim)) {
							Status = SAM_FIRING;
						}
						PrimaryFacing.Set_Desired(aim);
					}
				}
				return(1);

			/*
			**	The launcher is in the process of firing.
			*/
			case SAM_FIRING:
				air = dynamic_cast<AircraftClass *>(TarCom);
				//if (TarCom == NULL || !Is_Target_Aircraft(TarCom) || As_Aircraft(TarCom)->Height == 0) {
				if (TarCom == NULL || CarryallRules::SAM_Drops_Target(air != NULL, air != NULL ? air->Height : 0, air != NULL && air->Is_Low_Loaded_Carryall())) {
					Assign_Target(NULL);
					Status = SAM_READY;
				} else {
					FireErrorType error = Can_Fire(TarCom, 0);
					if (error == FIRE_ILLEGAL || error == FIRE_CANT || error == FIRE_RANGE) {
						Assign_Target(NULL);
						Status = SAM_READY;
					} else {
						if (error == FIRE_FACING) {
							Status = SAM_READY;
						} else {
							if (error == FIRE_OK) {
								Fire_At(TarCom, 0);
								Fire_At(TarCom, 1);
								Status = SAM_READY;
							}
						}
					}
				}
				return(1);

			default:
				break;
		}

		return(Current_Mission_Control().AA_Delay() + Random_Pick(0, 2));

	}

	Look_For_Better_Target();

	/*
	**	A garrisoned civilian structure: every soldier inside fires on its own.
	*/
	if (Is_Garrison_Firing()) {
		return(Garrison_Fire_AI());
	}

	if (TarCom == NULL) {
		Assign_Target(NULL);
		Assign_Mission(MISSION_GUARD);
		Commence();
		return(1);
	}

	int primary = What_Weapon_Should_I_Use(TarCom);
	IsReadyToCommence = true;

	FireErrorType fire = Can_Fire(TarCom, primary);

	if (fire == FIRE_FACING && Is_Turret_Equipped()) {
		DirType dir = Aim_Direction(TarCom);
		DirType dir2(Class->IsTurretAnimAVoxel ? DIR_MIN : DIR_STEP_32);
		if (dir2 < (PrimaryFacing.Current() - dir) && Class->IsTurretAnimAVoxel && DIR_STEP_128 >= (PrimaryFacing.Current() - dir)) {
			PrimaryFacing.Set(dir);
			fire = Can_Fire(TarCom, primary);
		}
	}

	switch (fire) {
		case FIRE_ILLEGAL:
		case FIRE_CANT:
		case FIRE_RANGE:
		case FIRE_AMMO:
			Assign_Target(NULL);
			Assign_Mission(MISSION_GUARD);
			Commence();
			break;

		case FIRE_FACING:
			if (TarCom != NULL) {
				PrimaryFacing.Set_Desired(Aim_Direction(TarCom));
			}
			return(2);

		case FIRE_REARM:
			if (TarCom != NULL) {
				PrimaryFacing.Set_Desired(Aim_Direction(TarCom));
			}
			return(2);

		case FIRE_BUSY:
			return(1);

		case FIRE_CLOAKED:
			Do_Uncloak();
			break;

		case FIRE_OK:
			if (UpgradeLevel != 0 && Upgrades[0] != NULL) {
				if (Upgrades[0]->Is_Two_Shooter()) {
					Fire_At(TarCom, 0);
					Fire_At(TarCom, 1);
				}
			} else {
				Fire_At(TarCom, primary);
			}
			return(1);

		default:
			break;
	}
	if (TarCom != NULL) {
		PrimaryFacing.Set_Desired(Aim_Direction(TarCom));
		return(1);
	}

	return(1);
}


/***********************************************************************************************
 * BuildingClass::Mission_Harvest -- Handles refinery unloading harvesters.                    *
 *                                                                                             *
 *    This state machine handles the refinery when it unloads the harvester.                   *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of game frames to delay before calling this routine        *
 *          again.                                                                             *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/25/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int BuildingClass::Do_MISSION_HARVEST(void)
{
	/// This state machine was removed in Tiberian Sun.
	#if 0
	//assert(IsActive);

	enum {
		INITIAL,					// Dock the Tiberium cannister.
		WAIT_FOR_DOCK,			// Waiting for docking to complete.
		MIDDLE,					// Offload "bails" of tiberium.
		WAIT_FOR_UNDOCK		// Waiting for undocking to complete.
	};
	switch (Status) {
		case INITIAL:
			Status = WAIT_FOR_DOCK;
			break;

		case WAIT_FOR_DOCK:
			if (IsReadyToCommence) {
				IsReadyToCommence = false;
				Status = MIDDLE;
			}
			break;

		case MIDDLE:
			if (IsReadyToCommence) {
				IsReadyToCommence = false;

				/*
				**	Force any bib squatters to scatter.
				*/
				Map[Adjacent_Cell(Center_Coord().As_Cell(), DIR_S)].Incoming(0, true, true);

				FootClass * techno = Attached_Object();
				if (techno) {
					int bail = techno->Offload_Tiberium_Bail();

					if (bail) {
						House->Harvested(bail);
						if (techno->Tiberium_Load() > 0) {
							return(1);
						}
					}
				}
				Status = WAIT_FOR_UNDOCK;
			}
			break;

		case WAIT_FOR_UNDOCK:
			if (IsReadyToCommence) {

				/*
				**	Detach harvester and go back into idle state.
				*/
				Assign_Mission(MISSION_GUARD);
			}
			break;

		default:
			break;
	}
	#endif
	return(BASECLASS::Do_MISSION_HARVEST());
}


// The reload rate of the aircraft this building is serving, which may set its own ReloadRate=.
static double Contact_Reload_Rate(BuildingClass * building)
{
	RadioClass * contact = building->Contact_With_Whom();
	if (contact != NULL && contact->RTTI == RTTI_AIRCRAFT) {
		return(((AircraftClass *)contact)->Class->Reload_Rate());
	}
	return(Rule->ReloadRate);
}


// Stop active service depot repair animations and return the bay visual to idle.
static void Stop_Depot_Repair_Anims(BuildingClass * depot)
{
	if (depot->Anims[BANIM_PRODUCTION] != NULL || depot->Anims[BANIM_SPECIAL_ONE] != NULL || depot->Anims[BANIM_SPECIAL_TWO] != NULL) {
		bool const damaged = depot->HealthRatio <= Rule->ConditionYellow;
		depot->End_Anim(BANIM_PRODUCTION);
		depot->End_Anim(BANIM_SPECIAL_ONE);
		depot->End_Anim(BANIM_SPECIAL_TWO);
		depot->Begin_Anim(BANIM_SPECIAL_THREE, damaged);
		if (depot->Anims[BANIM_SPECIAL_THREE] == NULL) {
			depot->Begin_Anim(BANIM_ACTIVE_ONE, damaged);
		}
	}
}


// Eject a finished, full, or unaffordable AI client off a service depot pad without leaving it stuck.
static bool Exit_Depot_Client(BuildingClass * depot, FootClass * foot)
{
	if (depot == NULL || foot == NULL) {
		return(false);
	}
	if (foot->Locomotion != NULL && (!IonStormClass::Is_Ion_Storm_Active() || !foot->Locomotion->Is_Ion_Sensitive()) && !foot->Locomotion->Is_Powered()) {
		foot->Locomotion->Power_On();
	}
	if (foot->What_Am_I() == RTTI_AIRCRAFT) {
		AircraftClass * air = static_cast<AircraftClass *>(foot);
		BuildingClass * dock = NULL;
		for (int i = 0; i < air->Class->Dock.Count() && dock == NULL; i++) {
			dock = air->Find_Docking_Bay(air->Class->Dock[i], false);
		}
		if (dock != NULL) {
			depot->Transmit_Message(RADIO_OVER_OUT);
			air->NearbyObject = NULL;
			air->ArchiveTarget = NULL;
			air->Assign_Mission(MISSION_ENTER);
			air->Assign_Destination(dock);
			return(true);
		}
	} else if (Rule->IsHarvesterAutoSeek && foot->What_Am_I() == RTTI_UNIT) {
		UnitTypeClass const * uclass = static_cast<UnitClass *>(foot)->Class;
		if (uclass->IsToHarvest || uclass->IsToVeinHarvest) {
			depot->Transmit_Message(RADIO_OVER_OUT);
			foot->NearbyObject = NULL;
			foot->ArchiveTarget = NULL;
			foot->Assign_Destination(NULL);
			foot->Assign_Mission(MISSION_HARVEST);
			return(true);
		}
	}
	if (foot->ArchiveTarget != NULL && !foot->House->Is_Human_Player()) {
		foot->Assign_Mission(MISSION_MOVE);
		foot->Assign_Destination(foot->ArchiveTarget);
		foot->ArchiveTarget = NULL;
		depot->Transmit_Message(RADIO_OVER_OUT);
		foot->NearbyObject = NULL;
		return(true);
	}
	bool rally_reachable = false;
	if (depot->ArchiveTarget != NULL) {
		Coord const rally_coord = depot->ArchiveTarget->Destination_Coord();
		Cell const rally_cell = rally_coord.As_Cell();
		ObjectClass const * rally_obj = depot->ArchiveTarget->As_ObjectClass();
		bool const target_live = (rally_obj == NULL) || (rally_obj->IsActive && !rally_obj->IsInLimbo && rally_obj->IsDown);
		rally_reachable = target_live && rally_coord != COORD_NONE && Map.In_Playable_Radar(rally_cell) && foot->Is_In_Same_Zone(rally_coord);
	}
	DepotRally::ExitContext const exit_ctx{
		false,
		false,
		foot->ArchiveTarget != NULL,
		foot->House->Is_Human_Player(),
		depot->ArchiveTarget != NULL,
		foot->House == depot->House,
		rally_reachable,
	};
	if (DepotRally::Choose_Exit_Action(exit_ctx) == DepotRally::ExitAction::DepotRallyPoint) {
		foot->Assign_Mission(MISSION_MOVE);
		foot->Assign_Destination(depot->ArchiveTarget);
		foot->ArchiveTarget = NULL;
		depot->Transmit_Message(RADIO_OVER_OUT);
		foot->NearbyObject = NULL;
		return(true);
	}
	Cell exit = depot->Find_Exit_Cell(foot);
	if (exit == CELL_NONE) {
		Cell const origin = depot->Get_Cell();
		int const w = depot->Class->Width();
		int const h = depot->Class->Height();
		for (int y = -1; y <= h && exit == CELL_NONE; y++) {
			for (int x = -1; x <= w && exit == CELL_NONE; x++) {
				if (x >= 0 && x < w && y >= 0 && y < h) {
					continue;
				}
				Cell const cell = origin + Cell(x, y);
				if (!Map.In_Radar(cell) || !Map.In_Playable_Radar(cell)) {
					continue;
				}
				MoveType const move = foot->Can_Enter_Cell(&Map[cell]);
				if (move == MOVE_OK || move == MOVE_TEMP || move == MOVE_MOVING_BLOCK) {
					exit = cell;
				}
			}
		}
		if (exit != CELL_NONE) {
			Map[exit].Incoming(depot->Center_Coord(), true, false);
		}
	}
	if (exit != CELL_NONE) {
		foot->Assign_Mission(MISSION_MOVE);
		foot->Assign_Destination(&Map[exit]);
		foot->ArchiveTarget = NULL;
		depot->Transmit_Message(RADIO_OVER_OUT);
		foot->NearbyObject = NULL;
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * BuildingClass::Mission_Repair -- Handles the repair (active) state for building.            *
 *                                                                                             *
 *    This state machine is used when the building is active in some sort of repair or         *
 *    construction mode. The construction yard will animate. The repair facility will repair   *
 *    anything that it docked on it.                                                           *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of game frames to delay before calling this routine again. *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/25/1995 JLB : Created.                                                                 *
 *   06/25/1995 JLB : Handles repair facility                                                  *
 *   07/29/1995 JLB : Repair rate is controlled by power rating.                               *
 *=============================================================================================*/
int BuildingClass::Do_MISSION_REPAIR(void)
{
	if (Class->IsConstructionYard) {
		enum {
			INITIAL,
			IDLE,
			DURING
		};
		switch (Status) {
			case INITIAL:
				Begin_Mode(BSTATE_ACTIVE);
				Begin_Anim(BANIM_PRE_PRODUCTION, HealthRatio <= Rule->ConditionYellow);
				Status = DURING;
				break;

			case DURING:
				if (!In_Radio_Contact()) {
					Assign_Mission(MISSION_GUARD);
					End_Anim(BANIM_PRE_PRODUCTION);
				}
				break;

			default:
				break;
		}
		return(1);
	}

	if (Class->IsHospital) {
		enum {
			INITIAL,
			IDLE,
			DURING
		};
		switch (Status) {
			case INITIAL:
				Status = DURING;
				IsReadyToCommence = false;
				BuildingStage.Set_Stage(0);
				BuildingStage.Set_Rate(1);
				/*
				**	A hospital with Ammo=-1 (the RA2 tech hospital) treats patients without
				**	limit; a positive Ammo is a fixed number of treatments, as in stock TS.
				*/
				if (Class->MaxAmmo > 0) {
					Ammo--;
					Ammo = std::max(Ammo, 0);
				}
				break;

			case DURING:
				BuildingStage.Graphic_Logic();
				if (BuildingStage.Fetch_Stage() >= (Rule->IRepairRate * TICKS_PER_MINUTE)) {
					IsReadyToCommence = false;
					BuildingStage.Set_Stage(0);
					// With no patient in contact there is nobody left to treat.
					RadioMessageType radio = In_Radio_Contact() ? Transmit_Message(RADIO_REPAIR) : RADIO_NEGATIVE;
					if (radio != RADIO_NEGATIVE) {
						if (radio != RADIO_ALL_DONE) {
							return(1);
						}
						if (IsOwnedByPlayer) Speak(VOX_UNIT_REPAIRED);
					}
					Exit_Object(Cargo.Detach_Object());
					Assign_Mission(MISSION_GUARD);
				}
				return(1);

			default:
				break;
		}

		return(Current_Mission_Control().Normal_Delay());
	}

	if (Class->IsArmory) {
		enum {
			INITIAL,
			IDLE,
			DURING
		};
		switch (Status) {
			case INITIAL:
				Status = DURING;
				IsReadyToCommence = false;
				BuildingStage.Set_Stage(0);
				BuildingStage.Set_Rate(1);
				if (Ammo > 0) {
					Ammo--;
				}
				break;

			case DURING:
				BuildingStage.Graphic_Logic();
				if (BuildingStage.Fetch_Stage() >= (Rule->IRepairRate * TICKS_PER_MINUTE)) {
					FootClass *contact = (FootClass *)Contact_With_Whom();
					// With no soldier in contact nobody is promoted.
					if (contact != NULL) {
						if (contact->IsOwnedByPlayer && !contact->Veterancy.Is_Elite()) {
							Speak(VOX_CRATE_VETERAN);
						}
						if (contact->Veterancy.Is_Dumbass()) {
							contact->Veterancy.Set_Veteran(true);
						} else {
							contact->Veterancy.Set_Elite(true);
						}
					}
					Exit_Object(Cargo.Detach_Object());
					Assign_Mission(MISSION_GUARD);
				}

			default:
				break;
		}

		return(Current_Mission_Control().Normal_Delay());
	}

	if (Class->IsCanUnitRepair) {
		static int _last_no_cash_frame = -1000;
		static int _last_repairing_frame = -1000;
		int const vox_cooldown = 8 * TICKS_PER_SECOND;
		enum {
			INITIAL,
			IDLE,
			DURING
		};
		if (In_Radio_Contact() && (!IsOn || StunDuration > 0)) {
			Stop_Depot_Repair_Anims(this);
			if (Status == DURING) {
				Status = IDLE;
			}
			return(Current_Mission_Control().Normal_Delay());
		}
		switch (Status) {
			case INITIAL:
				{
					if (!In_Radio_Contact()) {
						Stop_Depot_Repair_Anims(this);
						Assign_Mission(MISSION_GUARD);
						return(1);
					}
					IsReadyToCommence = false;
					FootClass * tech = (FootClass *)Contact_With_Whom();
					int const distance = 0x96;
					if (Transmit_Message(RADIO_NEED_TO_MOVE) == RADIO_ROGER && ::Distance(Point2D(Docking_Coord()), Point2D(tech->Center_Coord())) < distance) {
						Status = IDLE;
						return(TICKS_PER_SECOND / 4);
					}
					if (tech != NULL && tech->Locomotion != NULL && (!IonStormClass::Is_Ion_Storm_Active() || !tech->Locomotion->Is_Ion_Sensitive())) {
						tech->Locomotion->Power_On();
					}
					break;
				}

			case IDLE:
				{
					FootClass * radio = (FootClass *)Contact_With_Whom();
					if (radio == NULL) {
						Stop_Depot_Repair_Anims(this);
						Assign_Mission(MISSION_GUARD);
						return(1);
					}

					if (::Distance(Point2D(Docking_Coord()), Point2D(radio->Center_Coord())) < 0x96) {
						if (radio->Locomotion->Is_Powered()) {
							if (radio->Locomotion->Is_Moving()) {
								return(1);
							} else {
								radio->Locomotion->Power_Off();
								return(1);
							}
						}
						if (!radio->Locomotion->Is_Powered() && radio->NavCom != NULL) {
							radio->NavCom = NULL;
						}
					}

					if (Transmit_Message(RADIO_NEED_TO_MOVE) == RADIO_ROGER) {
						TechnoClass * client = Contact_With_Whom();
						bool const damaged = client->HealthRatio < Rule->ConditionGreen;
						bool const needs_rearm = client->TClass->IsManualReload && client->TClass->MaxAmmo > 0 && client->Ammo < client->TClass->MaxAmmo;
						bool const needs_work = damaged || needs_rearm;
						bool const can_afford = !damaged || (client->House != NULL && client->House->Available_Money() >= client->TClass->Repair_Cost());

						if (!needs_work || (!can_afford && !client->House->Is_Human_Player())) {
							if (Exit_Depot_Client(this, static_cast<FootClass *>(client))) {
								Assign_Mission(MISSION_GUARD);
								return(1);
							}
						} else if (!can_afford) {
							int const now_frame = (int)Frame;
							if (client->IsOwnedByPlayer && (now_frame < _last_no_cash_frame || now_frame - _last_no_cash_frame >= vox_cooldown)) {
								_last_no_cash_frame = now_frame;
								Speak(VOX_NO_CASH);
							}
							return(Current_Mission_Control().Normal_Delay());
						} else if (client->IsUseless && !client->House->Is_Human_Player()) {
							client->Sell_Back(1);
							Status = INITIAL;
							IsReadyToCommence = true;
						} else {
							int const now_frame = (int)Frame;
							if ((IsOwnedByPlayer || client->IsOwnedByPlayer) && (now_frame < _last_repairing_frame || now_frame - _last_repairing_frame >= vox_cooldown)) {
								_last_repairing_frame = now_frame;
								Speak(VOX_REPAIRING);
							}
							Status = DURING;
							Begin_Anim(BANIM_PRODUCTION, HealthRatio <= Rule->ConditionYellow);
							Begin_Anim(BANIM_SPECIAL_ONE, HealthRatio <= Rule->ConditionYellow);
							End_Anim(BANIM_ACTIVE_ONE);
							IsReadyToCommence = false;
							BuildingStage.Set_Stage(0);
							BuildingStage.Set_Rate(1);
						}
					} else if (radio->Locomotion != NULL && (!IonStormClass::Is_Ion_Storm_Active() || !radio->Locomotion->Is_Ion_Sensitive()) && !radio->Locomotion->Is_Powered()) {
						radio->Locomotion->Power_On();
					}
				}
				break;

			case DURING:
				if (!In_Radio_Contact()) {
					Stop_Depot_Repair_Anims(this);
					Status = IDLE;
					return(1);
				}

				BuildingStage.Graphic_Logic();

				/*
				**	Check to see if the repair light blink has completed and the attached
				**	unit is not doing something else. If these conditions are favorable,
				**	the repair can proceed another step.
				*/
				if (BuildingStage.Fetch_Stage() >= (Rule->URepairRate * TICKS_PER_MINUTE) && Transmit_Message(RADIO_NEED_TO_MOVE) == RADIO_ROGER) {
					IsReadyToCommence = false;
					BuildingStage.Set_Stage(0);

					/*
					**	Tell the attached unit to repair one step. It will respond with how
					**	it fared.
					*/
					switch (Transmit_Message(RADIO_REPAIR)) {

						/*
						**	The repair step proceeded smoothly. Proceed normally with the
						**	repair process.
						*/
						case RADIO_ROGER:
							break;

						/*
						**	The repair operation was aborted because of low cash.
						*/
						case RADIO_CANT:
							{
								FootClass * client = dynamic_cast<FootClass *>(Contact_With_Whom());
								int const now_frame = (int)Frame;
								if (client != NULL && client->IsOwnedByPlayer && (now_frame < _last_no_cash_frame || now_frame - _last_no_cash_frame >= vox_cooldown)) {
									_last_no_cash_frame = now_frame;
									Speak(VOX_NO_CASH);
								}
								Stop_Depot_Repair_Anims(this);
								Status = IDLE;
								if (client != NULL && !client->House->Is_Human_Player() && Exit_Depot_Client(this, client)) {
									Assign_Mission(MISSION_GUARD);
									return(1);
								}
							}
							break;

						/*
						**	The repair step resulted in a completely repaired unit.
						*/
						case RADIO_ALL_DONE:
						default:
							{
								FootClass * foot = dynamic_cast<FootClass *>(Contact_With_Whom());
								if (IsOwnedByPlayer || (foot != NULL && foot->IsOwnedByPlayer)) {
									Speak(VOX_UNIT_REPAIRED);
								}
								Stop_Depot_Repair_Anims(this);
								Status = IDLE;
								if (Exit_Depot_Client(this, foot)) {
									Assign_Mission(MISSION_GUARD);
									return(1);
								}
								return(1);
							}
							break;

					}
				}
				return(1);

			default:
				break;
		}
		return(Current_Mission_Control().Normal_Delay());
	}

	if (Class->IsCanUnitReload && !Is_Multi_Dock()) {
		enum {
			INITIAL,
			DURING
		};
		switch (Status) {
			case INITIAL:
				if (Transmit_Message(RADIO_NEED_TO_MOVE) == RADIO_ROGER && Transmit_Message(RADIO_PREPARED) == RADIO_NEGATIVE) {
					Begin_Mode(BSTATE_ACTIVE);
					Contact_With_Whom()->Assign_Mission(MISSION_SLEEP);
					Status = DURING;
					return(int(Contact_Reload_Rate(this) * TICKS_PER_MINUTE)); //return(1);
				}
				if (In_Radio_Contact()) {
					Contact_With_Whom()->Advance_Waypoint_Path();
				}
				Assign_Mission(MISSION_GUARD);
				break;

			case DURING:
				//if (IsReadyToCommence) {
					if (!In_Radio_Contact() || Transmit_Message(RADIO_NEED_TO_MOVE) == RADIO_NEGATIVE) {
						if (In_Radio_Contact()) {
							TechnoClass *contact = Contact_With_Whom();
							contact->Enter_Idle_Mode();
							contact->Advance_Waypoint_Path();
						}
						Assign_Mission(MISSION_GUARD);
						return(1);
					}

					if (Transmit_Message(RADIO_PREPARED) == RADIO_ROGER) {
						if (In_Radio_Contact()) {
							TechnoClass *contact = Contact_With_Whom();
							contact->Assign_Mission(MISSION_GUARD);
							contact->Enter_Idle_Mode();
							contact->Advance_Waypoint_Path();
						}
						Assign_Mission(MISSION_GUARD);
						return(1);
					}

					if (Transmit_Message(RADIO_RELOAD) != RADIO_ROGER) {
						if (In_Radio_Contact()) {
							TechnoClass *contact = Contact_With_Whom();
							contact->Assign_Mission(MISSION_GUARD);
							contact->Enter_Idle_Mode();
							contact->Advance_Waypoint_Path();
						}
						Assign_Mission(MISSION_GUARD);
						return(1);
					} else {
						//fixed pfrac = Saturate(House->Power_Fraction(), 1);
						//if (pfrac < fixed::_1_2) pfrac = fixed::_1_2;
						//int time;// = Inverse(pfrac) * Rule->ReloadRate * TICKS_PER_MINUTE;
//						int time = std::clamp((int)(TICKS_PER_SECOND * Saturate(House->Power_Fraction(), 1)), 0, TICKS_PER_SECOND);
//						time = (TICKS_PER_SECOND*3) - time;
						//IsReadyToCommence = false;
						//return(time);
						return(int(Contact_Reload_Rate(this) * TICKS_PER_MINUTE)); //return(1);
					}
				//}
				break;

			default:
				break;
		}
		return(3);
	}
	return(TICKS_PER_SECOND);
}


/***********************************************************************************************
 * BuildingClass::Mission_Missile -- State machine for nuclear missile launch.                 *
 *                                                                                             *
 *    This handles the Temple of Nod launching its nuclear missile.                            *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of frames to delay before calling this routine again.      *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/04/1995 JLB : Commented.                                                               *
 *=============================================================================================*/
int BuildingClass::Do_MISSION_MISSILE(void)
{
	bool const has_super = LastSuperWeaponIndex >= 0 && LastSuperWeaponIndex < SuperWeaponTypes.Count();

	if (Class->IsNukeSilo) {
		enum {
			INITIAL,
			DOOR_OPENING,
			LAUNCH_UP,
			LAUNCH_DOWN,
			DONE_LAUNCH
		};

		switch (Status) {

			/*
			**	The initial case is responsible for starting the door
			**	opening on the building.
			*/
			case INITIAL:
				if (BuildingAnimLogic::Has_Silo_Launch_Anim(Class->IsNukeSilo, Class->AnimData[BANIM_SPECIAL_ONE].Anim, Class->AnimData[BANIM_SPECIAL_ONE].AnimDamaged)) {
					End_Anim(BANIM_SPECIAL_ONE);
					Begin_Anim(BANIM_SPECIAL_ONE, HealthRatio <= Rule->ConditionYellow);
					if (BuildingAnimLogic::Silo_Launch_Displaces_Active_One(Class->IsNukeSilo, Anims[BANIM_SPECIAL_ONE] != NULL)) {
						End_Anim(BANIM_ACTIVE_ONE);
					}
				}
				IsReadyToCommence = false;
				Begin_Mode(BSTATE_ACTIVE);	// open the door
				Status = DOOR_OPENING;
				return(1);

			/*
			**	This polls for the case when the door is actually open and
			**	then kicks off the missile smoke.
			*/
			case DOOR_OPENING:
				if (IsReadyToCommence) {
					Begin_Mode(BSTATE_AUX1);	// hold the door open
					Status = LAUNCH_UP;
					return(14);
				}
				return(1);

			/*
			**	Once the smoke has been going for a little while this
			**	actually handles launching the missile into the air.
			*/
			case LAUNCH_UP:
				{
					// With no weapon to launch, the silo closes and goes back to guard.
					if (!has_super || SuperWeaponTypes[LastSuperWeaponIndex]->Weapon == NULL || SuperWeaponTypes[LastSuperWeaponIndex]->Weapon->Bullet == NULL) {
						Status = LAUNCH_DOWN;
						return(1);
					}
					//Cell center = Center_Coord().As_Cell();
					Cell center = Center_Coord();
					//Cell cell = Cell( Cell_X(center), 1);
					AbstractClass * targ = &Map[House->NukeDest];
					WeaponTypeClass const * weap = SuperWeaponTypes[LastSuperWeaponIndex]->Weapon;
					BulletTypeClass const * bullet_type = weap->Bullet;
					WarheadTypeClass const * warhead = weap->WarheadPtr;
					MPHType max_speed = weap->MaxSpeed;
					LEPTON range = weap->ProjectileRange;
					BulletClass * bullet = Create_Bullet(bullet_type, targ, this, 200, warhead, max_speed, range, true);
					if (bullet) {
						bullet->Limbo();
						Coord launch = Move_Coord(Center_Coord(), DIR_N, 5 * CELL_LEPTON / 8);
						/*
						 * The nuke takes off straight up (pitch DIR_N).
						 */
						if (!bullet->Unlimbo(launch, TVelocity3D<double>(DirType(DIR_N), DirType(DIR_N), 100))) {
							delete bullet;
							bullet = NULL;
						} else {
							if (!House->Is_Player_Control()) {
								SuperWeaponTypeClass const * sw = SuperWeaponTypes[LastSuperWeaponIndex];
								if (!sw->MissileLaunchedVoiceName.empty()) {
									if (_stricmp(sw->MissileLaunchedVoiceName.c_str(), "none") != 0) {
										Speak_By_Name(sw->MissileLaunchedVoiceName.c_str());
									}
								} else if (sw->MissileLaunchedVoice != VOX_NONE) {
									Speak(sw->MissileLaunchedVoice);
								}
							}
							Status = LAUNCH_DOWN;
						}
					}
				}
				return(1);

			/*
			**	Once the missile is in the air, this handles waiting for
			**	the missile to be off the screen and then launching one down
			**	over the target.
			*/
			case LAUNCH_DOWN:
				Begin_Mode(BSTATE_AUX2);	// start the door closing
				Status = DONE_LAUNCH;
				return(6);

			/*
			**	Once the missile is done launching this handles allowing
			**	the building to sit there with its door closed.
			*/
			case DONE_LAUNCH:
				Begin_Mode(BSTATE_IDLE);	// keep the door closed.
				Assign_Mission(MISSION_GUARD);
				return(4 * TICKS_PER_SECOND);
		}
	}

	if (has_super && SuperWeaponTypes[LastSuperWeaponIndex]->Type == SUPER_CHEM_MISSILE) {
		Fire_At(&Map[House->NukeDest], 0);
		Assign_Mission(MISSION_GUARD);
	}

	if (Class->IsEMPulseCannon) {
		enum {
			INITIAL,
			EM_PULSE,
			FIRE,
			DONE
		};

		switch (Status) {
			case INITIAL: {
					// With no weapon to fire, the cannon goes back to guard.
					if (PrimaryWeapon == NULL || PrimaryWeapon->Bullet == NULL) {
						Assign_Mission(MISSION_GUARD);
						return(1);
					}
					DirType aim_direction = Aim_Direction(&Map[House->EMPDest]);
					DirType barrel_pitch = Barrel_Pitch(&Map[House->EMPDest]);

					if (DIR_MIN < (PrimaryFacing.Current() - aim_direction)) {
						PrimaryFacing.Set_Desired(aim_direction);
					} else {
						if (DIR_MIN < (BarrelPitch.Current() - barrel_pitch)) {
							BarrelPitch.Set_Desired(barrel_pitch);
						} else {
							Status = EM_PULSE;
						}
					}
				}
				return(1);

			case EM_PULSE:
				if (AnimTypeClass const * anim = AnimCreate::Resolve_Indexed(Anim_From_Name("PULSBALL"), AnimTypes.Count() > 0 ? &AnimTypes[0] : nullptr, AnimTypes.Count())) {
					new AnimClass(anim, Fire_Coord(0));
				}
				Status = FIRE;
				return(32);

			case FIRE: {
					WeaponTypeClass const * weap = PrimaryWeapon;
					CellClass * targ = &Map[House->EMPDest];
					CellClass * targ2 = &Map[House->EMPDest];

					// The plug that carried the weapon can be sold while the pulse builds up.
					if (!Debug_Map && House->EMPDest != CELL_NONE && weap != NULL && weap->Bullet != NULL) {
						BarrelPitch.Set_Desired(Barrel_Pitch(targ));

						Coord fire = Fire_Coord(0);
						Map.Get_Height_GL(House->EMPDest); /// result discarded
						DirType yaw = ::Direction(fire, House->EMPDest.As_Coord());
						MPHType speed = Calculate_Projectile_Speed(Distance(targ), Rule->Gravity);

						BulletClass * bullet = Create_Bullet(weap->Bullet, targ, this, weap->Attack, weap->WarheadPtr, 3 * speed / 4, weap->ProjectileRange, weap->IsBright);

						TVelocity3D<double> velocity;
						velocity.Set(0, 0, 0);
						velocity.Set_Yaw(yaw);
						velocity.Set_Speed(speed);

						Coord ucoord = Turret_Coord();
						Coord disp = targ2->Center_Coord() - ucoord;
						int distance2 = disp.X * disp.X + disp.Y * disp.Y;

						DirType pitch;
						bool valid = Calculate_Projectile_Pitch(Should_Use_High_Arc(0), speed, std::sqrt(distance2), disp.Z, Rule->Gravity, pitch);
						if (!valid) {
							valid = Calculate_Projectile_Pitch(Should_Use_High_Arc(0), speed * 10 / 8, std::sqrt(distance2), disp.Z, Rule->Gravity, pitch);
							if (!valid) {
								pitch = DirType(Dir256(DIR_NW + 26));
								valid = true;
							}
						}

						velocity.Set_Pitch(pitch);

						if (valid && bullet->Unlimbo(ucoord, velocity)) {
							if (Get_Class_Weapon_Data(0)->BarrelLength > 0) {
								bullet->AI();
								if (bullet->IsActive) {
									bullet->AI();
								}
							}

							if (Is_Turret_Equipped()) {
								IsInRecoilState = true;
							}
							Sound_Effect((VocType)weap->Sound.Pick(NonCriticalRandomNumber), Fire_Coord(0), WORLD_WEAPON, weap->Name());
							Status = DONE;
							return(1);
						} else {
							bullet->Release();
							Begin_Mode(BSTATE_IDLE);	// keep the door closed.
							Assign_Mission(MISSION_GUARD);
							return(4 * TICKS_PER_SECOND);
						}
					}
				}
				Begin_Mode(BSTATE_IDLE);	// keep the door closed.
				Assign_Mission(MISSION_GUARD);
				return(4 * TICKS_PER_SECOND);

			case DONE:
				BarrelPitch.Set_Desired(DIR_E);
				Begin_Mode(BSTATE_IDLE);	// keep the door closed.
				Assign_Mission(MISSION_GUARD);
				return(4 * TICKS_PER_SECOND);
		}
	}

	return(Current_Mission_Control().Normal_Delay());
}


/***********************************************************************************************
 * BuildingClass::Revealed -- Reveals the building to the specified house.                     *
 *                                                                                             *
 *    This routine will reveal the building to the specified house. It will handle updating    *
 *    the sidebar for player owned buildings. A player owned building that hasn't been         *
 *    revealed, is in a state of pseudo-limbo. It cannot be used for any of its special        *
 *    abilities even though it exists on the map for all other purposes.                       *
 *                                                                                             *
 * INPUT:   house -- The house that this building is being revealed to.                        *
 *                                                                                             *
 * OUTPUT:  Was this building revealed by this procedure?                                      *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/25/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool BuildingClass::Revealed(HouseClass * house)
{
	if (BASECLASS::Revealed(house)) {

		if (!ScenarioInit) {
			House->JustBuiltStructure = Class->HeapID;
			House->IsBuiltSomething = true;
		}
		House->IsRecalcNeeded = true;

		/*
		**	Perform any grand opening here so that in the scenarios where a player
		**	owned house is not yet revealed, it won't be reflected in the sidebar
		**	selection icons.
		*/
		if (!In_Radio_Contact() && House->Is_Human_Player() && Mission != MISSION_CONSTRUCTION && MissionQueue != MISSION_CONSTRUCTION) {
			Grand_Opening();
		} else {
			if (!In_Radio_Contact() && !House->Is_Human_Player() && house == House && Mission != MISSION_CONSTRUCTION) {
				Grand_Opening();
			}
		}

		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * BuildingClass::Enter_Idle_Mode -- The building will enter its idle mode.                    *
 *                                                                                             *
 *    This routine is called when the exact mode of the building isn't known. By examining     *
 *    the building's condition, this routine will assign an appropriate mission.               *
 *                                                                                             *
 * INPUT:   initial  -- This this being called during scenario init?                           *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/25/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool BuildingClass::Enter_Idle_Mode(bool initial, bool)
{
	/*
	**	Assign an appropriate mission for the building. If the ScenarioInit flag is true, then
	**	this must be an initial building. Start such buildings in idle state. For other buildings
	**	it indicates that it is being placed during game play and thus it must start in
	**	the "construction" mission.
	*/
	MissionType mission = MISSION_GUARD;

	if (!initial || ScenarioInit || Debug_Map) {
		Begin_Mode(BSTATE_IDLE);
		mission = MISSION_GUARD;
	} else {
		Begin_Mode(BSTATE_CONSTRUCTION);
		mission = MISSION_CONSTRUCTION;
	}
	Assign_Mission(mission);
	return(false);
}


/***********************************************************************************************
 * BuildingClass::Pip_Count -- Determines "full" pips to display for building.                 *
 *                                                                                             *
 *    This routine will determine the number of pips that should be filled in when rendering   *
 *    the building.                                                                            *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns the number of pips to display as filled in.                                *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/28/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int BuildingClass::Pip_Count(void) const
{
	switch (Class->PipScale) {
		case PIPSCALE_TIBERIUM:
			if (Class->IsWeeder) {
				return(int(Class->Max_Pips() * House->Weed_Fraction()));
			}

			if (Class->Capacity > 0) {
				return(int(Class->Max_Pips() * Storage.Get_Total_Amount() / Class->Capacity));
			}
			return(int(Class->Max_Pips() * House->Tiberium_Fraction()));
	}

	return(BASECLASS::Pip_Count());
}


/***********************************************************************************************
 * BuildingClass::Death_Announcement -- Announce the death of this building.                   *
 *                                                                                             *
 *    This routine is called when the building is destroyed by "unnatural" means. Typically    *
 *    as a result of combat. If the building is known to the player, then it should be         *
 *    announced.                                                                               *
 *                                                                                             *
 * INPUT:   source   -- The object most directly responsible for the building's death.         *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/04/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void BuildingClass::Death_Announcement(TechnoClass const * source) const
{
	MissionTrace::Log("death of %s (house %d, own %d, source %d)", Class->IniName.c_str(), (int)House->HeapID, (int)House->Is_Player_Control(), (int)(source != NULL));
	// A deployed unit (one that packs up into a vehicle: Tick Tank, artillery, Juggernaut, sensor array and the like) is a
	// unit to the player, so it says "unit lost" as that vehicle does, whatever destroyed it. A proximity mine that has
	// gone off is destroyed without a source: it did its work and is no loss.
	UnitTypeClass const * const vehicle = Considered_Vehicle() ? Class->UndeploysInto : NULL;
	bool const spent_mine = source == NULL && Class->IsLimpetMine && Class->IsProximityMine;
	bool const deployed_unit = vehicle != NULL && !vehicle->IsInsignificant && !spent_mine;

	if ((source != NULL || deployed_unit) && House->Is_Player_Control()) {
		// The original game never announced a destroyed structure, so only the new lines speak here.
		VoxType voice = Extended_Voice_Or(Structure_Lost_Line(this, true), deployed_unit ? VOX_UNIT_LOST : VOX_NONE);
		if (Is_Extended_Voice_Ready(VOX_LAST_STRUCTURE) && Is_Last_Structure_Left(this)) {
			voice = VOX_LAST_STRUCTURE;
		}
		if (voice != VOX_NONE) {
			LastRadarEventCell = Destination_Coord().As_Cell();
			Speak(voice);
		}
	}
}


/***********************************************************************************************
 * BuildingClass::Fire_Direction -- Fetches the direction of firing.                           *
 *                                                                                             *
 *    This routine will return with the default direction to use when firing from this         *
 *    building. This is the facing of the turret except for the case of non-turret equipped    *
 *    buildings that have a weapon (e.g., guard tower).                                        *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the default firing direction for this building.                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/04/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
DirType BuildingClass::Fire_Direction(void) const
{
	if (TarCom == NULL) {
		return((Dir256)DirType(PrimaryFacing.Current()).Round_To_256());
	}
	if (Is_Turret_Equipped() && !Class->IsTurretAnimAVoxel) {
		return(PrimaryFacing.Current().As_Dir32());
	}
	return(Aim_Direction(TarCom));
}


/***********************************************************************************************
 * BuildingClass::Mission_Unload -- Handles the unload mission for a building.                 *
 *                                                                                             *
 *    This is the unload mission for a building. This really only applies to the weapon's      *
 *    factory, since it needs the sophistication of an unload mission due to the door          *
 *    animation.                                                                               *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of game frames to delay before calling this routine        *
 *          again.                                                                             *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int BuildingClass::Do_MISSION_UNLOAD(void)
{
	if (Class->CanBeOccupied && Cargo.How_Many() > 0) {
		Evacuate_Garrison();
		Assign_Mission(MISSION_GUARD);
		return(1);
	}

	if (Class->IsWeaponsFactory) {
		Cell exitcell(Class->ExitList[8]);
		Coord coord(exitcell + PositionCell);
		enum {
			INITIAL,
			CLEAR_BIB,
			OPEN,
			LEAVE,
			CLOSE
		};
		UnitClass * unit;
		switch (Status) {
			/*
			**	Start the door opening.
			*/
			case INITIAL:
				unit = (UnitClass *)Contact_With_Whom();
				if (unit) {
					unit->Assign_Mission(MISSION_GUARD);
					unit->Commence();
				}
				Door.Open_Door(Class->DeployTime);
				Status = CLEAR_BIB;
				IsToDisplay = true;
				if (Anims[BANIM_PRODUCTION] == NULL) {
					Begin_Anim(BANIM_PRODUCTION, HealthRatio <= Rule->ConditionYellow);
				}
				break;

			/*
			**	Now that the occupants can peek out the door, they will tell
			**	everyone that could be blocking the way, that they should
			**	scatter away.
			*/
			case CLEAR_BIB:
				if (!Clear_Weapons_Factory_Bib()) {
					DebugString("Weapons factory bib clear - kicking out unit\n");
					Status = OPEN;
				}
				break;

			/*
			**	When the door is finally open and the way is clear, tell the
			**	unit to drive out.
			*/
			case OPEN:
				if (Door.Is_Door_Open()) {
					unit = (UnitClass *)Contact_With_Whom();
					if (unit) {
						unit->Assign_Mission(MISSION_MOVE);

						IPersistPtr persist(unit->Locomotion);
						CLSID clsid;
						persist->GetClassID(&clsid);

						if (clsid == CLSID_TunnelLocomotion) {
							IPiggybackPtr piggy(unit->Locomotion);
							if (piggy != NULL && piggy->Is_Piggybacking()) {
								piggy->End_Piggyback(&unit->Locomotion);
							}
							ILocomotionPtr walk = Create_Locomotor(CLSID_DriveLocomotion);
							walk->Link_To_Object(unit);
							piggy = IPiggybackPtr(walk);
							if (piggy != NULL) {
								piggy->Begin_Piggyback(unit->Locomotion);
								unit->Locomotion = walk;
								unit->Locomotion->Force_Track(DriveLocomotionClass::OUT_OF_WEAPON_FACTORY, coord);
							} else {
								int damage = unit->Strength;
								unit->Take_Damage(damage, 0, Rule->C4Warhead, NULL, true);
							}
						} else if (clsid != CLSID_DriveLocomotion && !Is_Wheeled_Locomotion(clsid)) {
							unit->Assign_Destination(&Map[Factory_Exit_Cell(unit)]);
						} else {
							Coord cs;
							cs.X = coord.X;
							cs.Y = coord.Y;
							cs.Z = 0;
							unit->Locomotion->Force_Track(DriveLocomotionClass::OUT_OF_WEAPON_FACTORY, cs);
						}
						unit->Set_Speed(0.5);
						Status = LEAVE;
					} else {
						Door.Close_Door(Class->DeployTime);
						Status = CLOSE;
					}
				}
				break;

			/*
			**	Wait until the unit has completely left the building.
			*/
			case LEAVE:
				if (!IsTethered) {
					Door.Close_Door(Class->DeployTime);
					Status = CLOSE;
				}
				break;

			/*
			**	Wait while the door closes.
			*/
			case CLOSE:
				if (Door.Is_Door_Closed()) {
					Enter_Idle_Mode();
					IsToDisplay = true;
				}
				break;

			default:
				break;
		}
		return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
	}

	Assign_Mission(MISSION_GUARD);
	return(1);
}


/// <summary>
/// Is some other object standing in this building's footprint?
/// This routine is used by the gate logic to find out whether anything would be
/// crushed or trapped by closing.
/// </summary>
bool BuildingClass::Is_Blocked_By_Occupier(void)
{
	Cell cell = Get_Cell();
	Cell const * list = Occupy_List();

	bool blocked = false;

	while (*list != REFRESH_EOL) {

		Cell newcell = cell + *list;
		list++;
		ObjectClass * optr = Map[newcell].Cell_Occupier();

		while (optr != NULL) {
			if (this != optr) {
				blocked = true;
				break;
			}
			optr = optr->Next;
		}
	}
	return(blocked);
}


/// <summary>
/// Handles the gate opening and closing mission.
/// This routine walks a gate through its opening, open, and closing states, playing
/// the appropriate sound and animation frame for each. The gate holds itself open
/// while something stands in the way and closes again once its timer expires. A
/// building that is not a gate is put back onto guard duty.
/// </summary>
/// <returns>The delay in game frames before this mission should be processed again.</returns>
int BuildingClass::Do_MISSION_OPEN(void)
{
	if (Class->IsGate) {
		enum {
			START_OPENING,
			OPENING,
			OPEN,
			START_CLOSING,
			CLOSING,
			CLOSED
		};
		switch (Status) {
			case START_OPENING:
				if (Door.Is_Door_Open()) {
					GateTimer = int(Class->GateCloseDelay * TICKS_PER_MINUTE);
					Status = OPEN;
					break;
				}
				if (!Door.Is_Door_Opening()) {
					if (Door.Is_Door_Closing()) {
						Door.Reverse();
					} else {
						Door.Open_Door(Class->DeployTime);
						Sound_Effect(Class->GateDownSound != VOC_NONE ? Class->GateDownSound : Rule->GateDownSound, PositionCoord);
						Rect redrawrect = Get_Render_Rect();
						TacticalMap->Register_Dirty_Area(redrawrect);
					}
				}
				Status = OPENING;
				GateTimer = int(Class->GateCloseDelay * TICKS_PER_MINUTE);
				return(0);

			case START_CLOSING:
				Door.Close_Door(Class->DeployTime);
				Status = CLOSING;
				Sound_Effect(Class->GateUpSound != VOC_NONE ? Class->GateUpSound : Rule->GateUpSound, PositionCoord);
				return(0);

			case OPEN:
				if (!Is_Blocked_By_Occupier()) {
					if (GateTimer.Progress() == 1.0) {
						Status = START_CLOSING;
					}
				} else {
					GateTimer = int(Class->GateCloseDelay * TICKS_PER_MINUTE);
				}
				break;

			case OPENING:
				if (Door.Is_Door_Open()) {
					Status = OPEN;
				}
				// fall through

			case CLOSING:
				if (Door.Is_Door_Closed()) {
					Enter_Idle_Mode();
					Status = CLOSED;
					IsToDisplay = true;
				}
				if (!Door.Is_Ready_To_Open()) {
					int stage = int(Door.Percent_Complete() * Class->GateStages);
					if (stage != GateFrame) {
						GateFrame = stage;
						IsToDisplay = true;
					}
				}
				return(0);
		}

		return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
	}

	Assign_Mission(MISSION_GUARD);
	return(1);
}


/***********************************************************************************************
 * BuildingClass::Power_Output -- Fetches the current power output from this building.         *
 *                                                                                             *
 *    This routine will return the current power output for this building. The power output    *
 *    is adjusted according to the damage level of the building.                               *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns the current power output for this building.                                *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int BuildingClass::Power_Output(void) const
{
	/*
	**	A garrisonable civilian structure is never part of anyone's base: whoever holds it
	**	gets neither its power nor its drain.
	*/
	if (Class->CanBeOccupied) {
		return(0);
	}
	int power = Class->Power;
	if (UpgradeLevel != 0) {
		for (int i = 0; i < BUILDING_UPGRADE_MAX; i++) {
			if (Upgrades[i] != NULL) {
				power += Upgrades[i]->Power;
			}
		}
	}

	if (power > 0 && IsOn) {
		return(int(power * HealthRatio));
	}
	return(0);
}


/// <summary>
/// Fetches the power drain of this building.
/// This routine tallies the power this building takes from its house, including the
/// drain of any upgrades plugged into it. A building that has been switched off draws
/// nothing at all.
/// </summary>
/// <returns>Returns with the amount of power drained from the owning house.</returns>
int BuildingClass::Power_Drain(void) const
{
	if (Class->CanBeOccupied) {
		return(0);
	}
	if (IsOn) {
		int drain = Class->Drain;
		if (UpgradeLevel != 0) {
			for (int i = 0; i < BUILDING_UPGRADE_MAX; i++) {
				if (Upgrades[i] != NULL) {
					drain += Upgrades[i]->Drain;
				}
			}
		}
		return(drain);
	}
	return(0);
}


/***********************************************************************************************
 * BuildingClass::Detach -- Handles target removal from the game system.                       *
 *                                                                                             *
 *    This routine is called when the specified target is about to be removed from the game    *
 *    system.                                                                                  *
 *                                                                                             *
 * INPUT:   target   -- The target to be removed from this building's targeting computer.      *
 *                                                                                             *
 *          all      -- Is the target about to be completely eliminated?                       *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void BuildingClass::Detach(AbstractClass const * target, bool all)
{
	int i;

	BASECLASS::Detach(target, all);

	// An ally's aircraft that only drops out of sight stays in contact, and so keeps its pad.
	if (all && Is_Multi_Dock()) {
		Release_Dock_Slot(static_cast<RadioClass const *>(target));
	}

	if (WhomToRepay == target) {
		WhomToRepay = NULL;
	}
	if (AnimToTrack == target) {
		AnimToTrack = NULL;
	}
	if (Factory == target) {
		Factory = NULL;
	}
	if (BuildingLight == target) {
		BuildingLight = NULL;
	}
	if (LightSource == target) {
		LightSource = NULL;
	}
	if (((AbstractClass *)target)->What_Am_I() == RTTI_ANIM && IsActive) {
		Detach_Anim((AnimClass *)target);
	}
	if (Class == target) {
		Class = NULL;
	}
	for (i = 0; i < BUILDING_UPGRADE_MAX; i++) {
		if (Upgrades[i] == target) {
			Upgrades[i] = NULL;
		}
	}
}


/***********************************************************************************************
 * BuildingClass::Crew_Type -- This determines the crew that this object generates.            *
 *                                                                                             *
 *    When selling very cheap buildings (such as the silo), a technician will pop out since    *
 *    generating minigunners would be overkill -- the player could use this loophole to        *
 *    gain an advantage.                                                                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns the infantry type that this building will generate as a survivor.          *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/05/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
InfantryTypeClass const * BuildingClass::Crew_Type(void) const
{
	if (!IsCaptured && Percent_Chance(25) && Class->ToBuild == RTTI_BUILDINGTYPE) {
		return(Rule->Engineer);
	}
	return(BASECLASS::Crew_Type());
}


/***********************************************************************************************
 * BuildingClass::Detach_All -- Possibly abandons production according to factory type.        *
 *                                                                                             *
 *    When this routine is called, it indicates that the building is about to be destroyed     *
 *    or captured. In such a case any production it may be doing, must be abandoned.           *
 *                                                                                             *
 * INPUT:   all   -- Is the object about the be completely destroyed?                          *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/05/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void BuildingClass::Detach_All(bool all)
{
	if (all) {
		/*
		**	If it is producing something, then it must be abandoned.
		*/
		if (Factory) {
			Factory->Abandon();
			delete (FactoryClass *)Factory;
			Factory = 0;
		}

		/*
		**	If the owner HouseClass is building something, and this building can
		**	build that thing, we may be the last building for that house that can
		**	build that thing; if so, abandon production of it.
		*/
		if (House) {
			auto check_factory = [this](FactoryClass * factory) {
				if (!factory) return;
				TechnoClass * object = factory->Get_Object();
				bool limbo = IsInLimbo;
				IsInLimbo = true;
				if (object && !object->TClass->Who_Can_Build_Me(true, false, false, House)) {
					if (House == PlayerPtr && (Map.PendingObjectPtr == object || Map.PendingObject == object->TClass)) {
						Map.Cancel_Pending_Placement();
					}
					if (factory == House->Fetch_Factory(Class->ToBuild)) {
						House->Abandon_Production(Class->ToBuild, -1);
					} else {
						Map.Abandon_Production(RTTI_BUILDINGTYPE, factory);
						factory->Abandon();
						factory->Resume_Queue();
						if (factory->Pending_Count() == 0) {
							delete factory;
							House->DefenseFactory = NULL;
						}
					}
				}
				IsInLimbo = limbo;
			};
			check_factory(House->Fetch_Factory(Class->ToBuild));
			if (Class->ToBuild == RTTI_BUILDINGTYPE && House->DefenseFactory != House->Fetch_Factory(Class->ToBuild)) {
				check_factory(House->DefenseFactory);
			}
		}
	}

	if (Is_Multi_Dock()) {
		Release_All_Docks(!all);
	} else if (!all) {
		if (In_Radio_Contact() && !House->Is_Ally(Contact_With_Whom())) {
			Transmit_Message(RADIO_OVER_OUT);
		}
	} else {
		Transmit_Message(RADIO_OVER_OUT);
	}

	BASECLASS::Detach_All(all);
}


/***********************************************************************************************
 * BuildingClass::Flush_For_Placement -- Handles clearing a zone for object placement.         *
 *                                                                                             *
 *    This routine is used to clear the way for placement of the specified object (usually     *
 *    a building). If there are friendly units blocking the placement area, they are told      *
 *    to scatter. Enemy blocking units are attacked.                                           *
 *                                                                                             *
 * INPUT:   techno   -- Pointer to the object that is desired to be placed.                    *
 *                                                                                             *
 *          cell     -- The cell that placement wants to occur at.                             *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/06/1995 JLB : Created.                                                                 *
 *   09/27/1995 JLB : Revised to use type class function.                                      *
 *=============================================================================================*/
int BuildingClass::Flush_For_Placement(TechnoClass * techno, Cell const & cell)
{
	if (techno) {
		return(((BuildingTypeClass const *)techno->Class_Of())->Flush_For_Placement(cell, House));
	}
	return(-1);
}


/***********************************************************************************************
 * BuildingClass::Find_Exit_Cell -- Find a clear location to exit an object from this building *
 *                                                                                             *
 *    This routine is called when the building needs to discharge a unit. It will find a       *
 *    nearby (adjacent) cell that is clear enough for the specified object to enter. Typical   *
 *    use of this routine is when the airfield disgorges its cargo.                            *
 *                                                                                             *
 * INPUT:   techno   -- Pointer to the object that wishes to exit this building.               *
 *                                                                                             *
 * OUTPUT:  Returns with the cell number to use for object placement. If no free location      *
 *          could be found, then zero (0) is returned.                                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/21/1995 JLB : Created.                                                                 *
 *   02/20/1996 JLB : Added default case for exit cell calculation.                            *
 *=============================================================================================*/
Cell BuildingClass::Find_Exit_Cell(TechnoClass const * techno) const
{
	Cell const * ptr;
	Cell origin = PositionCell;

	if (Class->IsGDIBarracks) {
		Cell cell = origin + Cell(1,2);
		if (Map.In_Radar(cell) && techno->Can_Enter_Cell(&Map[cell]) == MOVE_OK) {
			return(cell);
		}
	}

	if (Class->IsNODBarracks) {
		Cell cell = origin + Cell(2,2);
		if (Map.In_Radar(cell) && techno->Can_Enter_Cell(&Map[cell]) == MOVE_OK) {
			return(cell);
		}
	}

	if (Class->Size == BSIZE_44 && Class->DoorAnim != NULL) {
		static Cell const front_cells[4] = {Cell(1, 4), Cell(2, 4), Cell(0, 4), Cell(3, 4)};
		for (Cell const & offset : front_cells) {
			Cell cell = origin + offset;
			if (Map.In_Radar(cell) && techno->Can_Enter_Cell(&Map[cell], FACING_NONE, -1, NULL, false) == MOVE_OK) {
				return(cell);
			}
		}
	}

	ptr = Class->ExitList;
	if (ptr != NULL) {
		while (*ptr != REFRESH_EOL) {
			Cell cell = origin + *ptr++;
			if (Map.In_Radar(cell) && techno->Can_Enter_Cell(&Map[cell], FACING_NONE, -1, NULL, false) == MOVE_OK) {
				return(cell);
			}
		}
	} else {
		int x1, x2;
		int y1, y2;
		Cell cell;

		y1 = -1;
		y2 = Class->Height();
		for (x1 = -1; x1 <= Class->Width(); x1++) {
			cell = origin + Cell(x1, y1);
			if (Map.In_Radar(cell) && techno->Can_Enter_Cell(&Map[cell]) == MOVE_OK) {
				return(cell);
			}
			cell = origin + Cell(x1, y2);
			if (Map.In_Radar(cell) && techno->Can_Enter_Cell(&Map[cell]) == MOVE_OK) {
				return(cell);
			}
		}

		x1 = -1;
		x2 = Class->Width();
		for (y1 = -1; y1 <= Class->Height(); y1++) {
			cell = origin + Cell(x1, y1);
			if (Map.In_Radar(cell) && techno->Can_Enter_Cell(&Map[cell]) == MOVE_OK) {
				return(cell);
			}
			cell = origin + Cell(x2, y1);
			if (Map.In_Radar(cell) && techno->Can_Enter_Cell(&Map[cell]) == MOVE_OK) {
				return(cell);
			}
		}
	}
	return(CELL_NONE);
}


/***********************************************************************************************
 * BuildingClass::Can_Player_Move -- Can this building be moved?                               *
 *                                                                                             *
 *    This routine answers the question 'can this building be moved?' Typically, only the      *
 *    construction yard can be moved and it does this by undeploying back into a MCV.          *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Can the building move to a new location under player control?                      *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/04/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool BuildingClass::Can_Player_Move(void) const
{
	if (IsRubble || StunDuration > 0) {
		return(false);
	}

	if (Class->IsConstructionYard && !Can_Redeploy_Yard()) {
		return(false);
	}

	return(Class->UndeploysInto != NULL);
}


bool BuildingClass::Can_Redeploy_Yard(void) const
{
	bool const campaign_deploy = (Scen != NULL && Scen->Special.IsMCVDeploy) || Special.IsMCVDeploy;
	return(TechCapture::Can_ConYard_Redeploy(
		House != NULL && House->Is_Human_Player(),
		Session.Type == GAME_NORMAL,
		campaign_deploy,
		Session.Options.MCVRedeploy));
}


bool BuildingClass::Is_Engineer_Capturable_Ally(HouseClass const * capturer) const
{
	if (Class == NULL || Class->IsBridgeRepairHut || capturer == NULL || House == NULL) {
		return(false);
	}
	unsigned char const tech_names = BuildingTypeClass::TECHNAME_OIL_DERRICK
		| BuildingTypeClass::TECHNAME_HOSPITAL
		| BuildingTypeClass::TECHNAME_HOSP
		| BuildingTypeClass::TECHNAME_MACHINE_SHOP
		| BuildingTypeClass::TECHNAME_MECH_BAY
		| BuildingTypeClass::TECHNAME_MUTANT_HOVEL
		| BuildingTypeClass::TECHNAME_CIVILIAN_ARRAY;
	bool const is_tech = Class->Is_Tech_Structure() || (Class->Tech_Name_Flags() & tech_names) != 0;
	bool const is_objective = (Session.Type == GAME_NORMAL) && Objective::Is_Objective(this, capturer);
	bool const passive_owner = Is_Neutral_Or_Special_House(House) || (House->Class != NULL && House->Class->IsMultiplayPassive);
	return(TechCapture::Engineer_Can_Capture_Ally(
		Class->Is_Captureable_Here(),
		is_tech,
		is_objective,
		passive_owner,
		House == capturer));
}


/// <summary>
/// Picks the weapons-factory exit cell for a freshly built unit. Water-only vessels produced
/// by a factory use the first passable water cell in Exit_List() instead of landing at Cell(3, 1).
/// </summary>
Cell BuildingClass::Factory_Exit_Cell(UnitClass const * unit) const
{
	if (unit != NULL && (unit->Class->Locomotor == CLSID_ShipLocomotion || unit->Class->Speed == SPEED_FLOAT)) {
		Cell const * ptr = Class->Exit_List();
		if (ptr != NULL) {
			while (*ptr != REFRESH_EOL) {
				Cell const exit = Get_Cell() + *ptr++;
				if (Map.In_Local_Radar(exit)
					&& Map[exit].Land_Type() == LAND_WATER
					&& Map[exit].Is_Clear_To_Move(unit->Class->Speed, true, true, -1, unit->Class->MZone, Map[exit].Height, false)) {
					return(exit);
				}
			}
		}
	}
	return(Get_Cell() + Cell(3, 1));
}


/***********************************************************************************************
 * BuildingClass::Exit_Coord -- Determines location where object will leave it.                *
 *                                                                                             *
 *    This routine will return the coordinate where an object that wishes to leave the         *
 *    building will exit at.                                                                   *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the coordinate that the object should be created at.                  *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   02/20/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
Coord BuildingClass::Exit_Coord(void) const
{
	if (Class->IsWeaponsFactory) {
		return(PositionCoord + Coord(98, 188, 0));
	}

	if (Class->ExitCoordinate != COORD_NONE) {
		return(Class->ExitCoordinate + PositionCoord);
	}

	return(Center_Coord());
}


/***********************************************************************************************
 * BuildingClass::Check_Point -- Fetches the landing checkpoint for the given flight pattern.  *
 *                                                                                             *
 *    Use this routine to coordinate a landing operation. The specified checkpoint is          *
 *    converted into a cell number. The landing aircraft should fly over that cell and then    *
 *    request the next check point.                                                            *
 *                                                                                             *
 * INPUT:   cp    -- The check point to convert to a cell number.                              *
 *                                                                                             *
 * OUTPUT:  Returns with the cell that the aircraft should fly over in order to complete       *
 *          that portion of the landing pattern.                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/06/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
Cell BuildingClass::Check_Point(CheckPointType cp) const
{
	int xoffset = 6;		// Downwind offset.
	int yoffset = 5;		// Crosswind offset.
	Cell cell = Center_Coord().As_Cell();

	switch (cp) {
		case CHECK_STACK:
			xoffset = 0;
			break;

		case CHECK_CROSSWIND:
			yoffset = 0;
			break;

		case CHECK_DOWNWIND:
		default:
			break;
	}

	if ((cell.X - Map.MapRect.X) > Map.MapRect.Width/2)  {
		xoffset = -xoffset;
	}

	if ((cell.Y - Map.MapRect.Y) > Map.MapRect.Height/2)  {
		yoffset = -yoffset;
	}

	return(cell + Cell(xoffset, yoffset));
}


/***********************************************************************************************
 * BuildingClass::Update_Radar_Spied - set house's RadarSpied field appropriately.             *
 *                                                                                             *
 *    This routine is called when a radar facility is captured or destroyed.  It fills in the  *
 *    RadarSpied field of the house based on whether there's a spied-upon radar facility or not*
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  House->RadarSpied field gets set appropriately.                                    *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/22/1996 BWG : Created.                                                                 *
 *=============================================================================================*/
void BuildingClass::Update_Radar_Spied(void)
{
	House->RadarSpied = 0;
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass * obj = Buildings[index];
		if (obj && !obj->IsInLimbo && obj->House == House) {
			if (obj->Class->IsRadar) {
				House->RadarSpied |= obj->SpiedBy;
			}
		}
	}
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
}


/***********************************************************************************************
 * BuildingClass::Read_INI -- Reads buildings from INI file.                                   *
 *                                                                                             *
 *    This is the basic scenario initialization of building function. It                       *
 *    is called when reading the scenario startup INI file and it handles                      *
 *    creation of all specified buildings.                                                     *
 *                                                                                             *
 *    INI entry format:                                                                        *
 *      Housename, Typename, Strength, Cell, Facing, Triggername                               *
 *                                                                                             *
 * INPUT:   buffer   -- Pointer to the loaded INI file data.                                   *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/24/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void BuildingClass::Read_INI(CCINIClass const & ini)
{
	BuildingClass			* b;        // Working unit pointer.
	HouseClass				* bhptr;    // Building house.
	StructType				classid;    // Building type.
	Cell						cell;   // Cell of building.
	char						buf[128];
	char						* trigname;	// building's trigger's name

	int i;
	StructType upgrades[ARRAY_SIZE(b->Upgrades)];

	int len = ini.Entry_Count(INI_NAME);
	for (int index = 0; index < len; index++) {
		char const * entry = ini.Get_Entry(INI_NAME, index);

		/*
		**	Get a building entry.
		*/
		ini.Get_String(INI_NAME, entry, NULL, buf, sizeof(buf));
		if (MapRules::Field_Count(buf) < MapRules::Object_Fields(NewINIFormat >= 4)) {
			DebugString("[%s] entry %s is incomplete and is skipped\n", INI_NAME, entry);
			continue;
		}

		/*
		**	1st token: house name.
		*/
		bhptr = House_From_Name(strtok(buf, ","));

		if (bhptr == NULL) {
			continue;
		}

		/*
		**	2nd token: building name.
		*/
		classid = BuildingTypeClass::Scenario_Placed_Type(BuildingTypeClass::From_Name(strtok(NULL, ",")));

		if (classid != STRUCT_NONE) {
			int	strength;
			Dir256 facing;

			/*
			**	3rd token: strength.
			*/
			strength = atoi(strtok(NULL, ","));

			/*
			**	4th token: cell #.
			*/
			if (NewINIFormat >= 4) {
				int x = atoi(strtok(NULL, ","));
				int y = atoi(strtok(NULL, ","));
				cell = Cell(x,y);
			} else {
				cell = Cell(atoi(strtok(NULL, ",")));
			}

			/*
			**	5th token: facing.
			*/
			facing = (Dir256)atoi(strtok(NULL, ","));

			/*
			**	6th token: triggername (can be NULL).
			*/
			trigname = strtok(NULL, ",");

			bool sellable = false;
			char * token_pointer = strtok(NULL, ",");
			if (token_pointer) {
				sellable = atoi(token_pointer) != 0;
			}

			bool rebuild = false;
			token_pointer = strtok(NULL, ",");
			if (token_pointer) {
				rebuild = atoi(token_pointer) != 0;
			}

			bool online = true;
			token_pointer = strtok(NULL, ",");
			if (token_pointer) {
				online = atoi(token_pointer) != 0;
			}

			int upgradecount = 0;
			token_pointer = strtok(NULL, ",");
			if (token_pointer) {
				upgradecount = std::clamp(atoi(token_pointer), 0, ARRAY_SIZE(upgrades));
			}

			int spotlight = LIGHT_BEHAVIOR_SWEEP;
			token_pointer = strtok(NULL, ",");
			if (token_pointer) {
				spotlight = atoi(token_pointer);
			}

			for (i = 0; i < ARRAY_SIZE(upgrades); i++) {
				upgrades[i] = STRUCT_NONE;
				token_pointer = strtok(NULL, ",");
				if (token_pointer) {
					upgrades[i] = BuildingTypeClass::From_Name(token_pointer);
				}
			}

			bool repair = false;
			token_pointer = strtok(NULL, ",");
			if (token_pointer) {
				repair = atoi(token_pointer) != 0;
			}

			bool nominal = false;
			token_pointer = strtok(NULL, ",");
			if (token_pointer) {
				nominal = atoi(token_pointer) != 0;
			}

			b = new BuildingClass(BuildingTypes[classid], bhptr);
			if (b) {

				TagTypeClass * tp = TagTypeClass::From_Name(trigname);
				if (tp) {
					TagClass * tt = Find_Or_Make(tp);
					if (tt) {
						b->Attach_Tag(tt);
					}
				}
				b->IsAllowedToSell = sellable;
				b->IsToRebuild = rebuild;
				b->IsToRepair = repair;
				b->IsNominal = nominal;

				strength = std::min(strength, 256);
				strength = b->Class->MaxStrength * (strength / 256.0);
				b->Strength = strength;
				if (b->Strength > b->Class->MaxStrength-3) b->Strength = b->Class->MaxStrength;

				bool const passive_owner = bhptr->Class != NULL
					&& (bhptr->Class->House == HOUSE_NEUTRAL || bhptr->Class->Side == SIDE_CIVILIAN);
				int const initial_bails = RMGTech::Initial_Tech_Silo_Bails(
					b->Class->IsTechBuilding, passive_owner, b->Class->Capacity);
				if (initial_bails > 0) {
					int const tib_type = RMGTech::Initial_Tech_Silo_Tiberium(b->Class->InitialTiberium, Tiberiums.Count());
					b->Storage.Increase_Amount(initial_bails, tib_type);
				}

				if (b->Unlimbo(cell, facing)) {

					if (b->BuildingLight) {
						b->BuildingLight->Set_Behavior_Type((LightBehaviorType)spotlight);
					}

					if (online) {
						if (!b->IsOn && b->StunDuration == 0) {
							b->Turn_On();
						}
					} else {
						b->Turn_Off();
					}

					b->IsALemon = false;

					if (upgradecount) {
						for (i = 0; i < upgradecount; i++) {
							if (upgrades[i] != STRUCT_NONE) {
								BuildingTypeClass *utype = BuildingTypes[upgrades[i]];
								BuildingClass *u = new BuildingClass(utype, bhptr);
								u->Unlimbo(cell, facing);
							}
						}
					}
					if (b->Is_Turret_Equipped() || b->Class->IsHasChargeAnim) {
						b->Set_Turret_Frame();
					}
				} else {

					/*
					**	If the building could not be unlimboed on the map, then this indicates
					**	a serious error. Delete the building.
					*/
					delete b;
				}
			}
		}
	}
}


/// <summary>
/// Writes all of the buildings out to the INI file specified.
/// This routine is used when saving a scenario. Buildings that are in limbo and laser
/// fence segments are skipped, since those are recreated rather than stored.
/// </summary>
/// <param name="ini">The INI file to write the building data to.</param>
void BuildingClass::Write_All(CCINIClass & ini)
{
	/*
	**	First, clear out all existing building data from the ini file.
	*/
	ini.Clear(INI_NAME);

	/*
	**	Write the data out.
	*/
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass * building = Buildings[index];
		if (!building->IsInLimbo && !building->Class->IsLaserFence) {
			building->Write_INI(ini);
		}
	}
}


/***********************************************************************************************
 * BuildingClass::Write_INI -- Write out the building data to the INI file specified.          *
 *                                                                                             *
 *    This will store the building data (as it relates to scenario initialization) to the      *
 *    INI database specified.                                                                  *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database that the building data will be stored to.   *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/06/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void BuildingClass::Write_INI(CCINIClass & ini)
{
	char	uname[10];
	char	buf[127];

	sprintf(uname, "%d", Fetch_ID());
	int behavior;
	if (BuildingLight != NULL) {
		behavior = BuildingLight->Behavior;
	} else {
		behavior = 0;
	}

	char const * tag_name;
	if (Tag != NULL && Tag->Class != NULL) {
		tag_name = (char const *)Tag->Class->IniName;
	} else {
		tag_name = "None";
	}
	Dir256 facing = PrimaryFacing.Current().As_Dir256();
	sprintf(buf, "%s,%s,%d,%d,%d,%d,%s,%d,%d,%d,%d,%d",
		(char const *)House->Class->IniName,
		(char const *)Class->IniName,
		(int)(HealthRatio*256 + .5),
		Get_Cell().X,
		Get_Cell().Y,
		facing,
		tag_name,
		IsAllowedToSell,
		IsToRebuild,
		IsOn,
		UpgradeLevel,
		behavior
	);

	for (int i = 0; i < BUILDING_UPGRADE_MAX; i++) {
		sprintf(&buf[strlen(buf)], ",%s", Upgrades[i] != NULL ? (char const *)Upgrades[i]->IniName : "None");
	}

	sprintf(&buf[strlen(buf)], ",%d", IsToRepair != 0);
	sprintf(&buf[strlen(buf)], ",%d", IsNominal != 0);
	ini.Put_String(INI_NAME, uname, buf);
}


/***********************************************************************************************
 * BuildingClass::Target_Coord -- Return the coordinate to use when firing on this building.   *
 *                                                                                             *
 *    This routine will determine the "center" location of this building for purposes of       *
 *    targeting. Usually, this location is somewhere near the foundation of the building.      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the coordinate to use when firing upon this building (or trying to    *
 *          walk onto it).                                                                     *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/19/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
Coord BuildingClass::Target_Coord(void) const
{
	return(BASECLASS::Target_Coord());
}


/***********************************************************************************************
 * BuildingClass::Factory_AI -- Handle factory production and initiation.                      *
 *                                                                                             *
 *    Some building (notably the computer controlled ones) can have a factory object attached. *
 *    This routine handles processing of that factory and also detecting when production       *
 *    should begin in order to initiate production.                                            *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Only call this routine once per building per game logic loop.                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void BuildingClass::Factory_AI(void)
{
	/*
	**	Handle any production tied to this building. Only computer controlled buildings have
	**	production attached to the building itself. The player uses the sidebar interface for
	**	all production control.
	*/
	if (Factory != NULL && Factory->Has_Completed() && PlacementDelay == 0) {
		TechnoClass * product = Factory->Get_Object();
//		FactoryClass * fact = Factory;

		switch (Exit_Object(product)) {

			/*
			**	If the object could not leave the factory, then either request
			**	a transport, place the (what must be a) building using another method, or
			**	abort the production and refund money.
			*/
			case 0:
				if (product != NULL && product->RTTI != RTTI_BUILDING) {
					PlacementDelay = int(Rule->PlacementDelay * TICKS_PER_MINUTE);
				} else {
					Factory->Abandon();
					delete (FactoryClass *)Factory;
					Factory = 0;
				}
				break;

			/*
			**	Exiting this building is prevented by some temporary blockage. Wait
			**	a bit before trying again.
			*/
			case 1:
				if (!Class->IsWeaponsFactory && Class->DoorAnim != NULL && (Door.Is_Door_Opening() || Door.Is_Door_Open())) {
					PlacementDelay = 1;
				} else {
					PlacementDelay = int(Rule->PlacementDelay * TICKS_PER_MINUTE);
				}
				break;

			/*
			**	The object was successfully sent from this factory. Inform the house
			**	tracking logic that the requested object has been produced.
			*/
			case 2:
				House->Just_Built(product);
				if (product->RTTI == RTTI_INFANTRY) {
					((InfantryClass *)product)->Take_Soldier_Variant();
				}
//				fact->Completed();
				Factory->Completed();
//				delete fact;
				delete (FactoryClass *)Factory;
				Factory = 0;
				break;

			default:
				break;
		}
	}

	/*
	**	Pick something to create for this factory.
	*/
	if (House->IsStarted && Mission != MISSION_CONSTRUCTION && Mission != MISSION_DECONSTRUCTION) {

		/*
		**	Buildings that produce other objects have special factory logic handled here.
		*/
		if (Class->ToBuild != RTTI_NONE) {
			if (Factory != NULL) {

				/*
				**	If production has halted, then just abort production and make the
				**	funds available for something else.
				*/
				if (PlacementDelay == 0 && !Factory->Is_Building()) {
					Factory->Abandon();
					delete (FactoryClass *)Factory;
					Factory = 0;
				}

			} else {

				/*
				**	Only look to start production if there is at least a small amount of
				**	money available. In cases where there is no practical money left, then
				**	production can never complete -- don't bother starting it.
				*/
				if (House->IsStarted && House->Available_Money() > 10 && !(Class->IsTechBuilding && AIFix::Tech_Factories_Idle())) {
					TechnoTypeClass const * techno = House->Suggest_New_Object(Class->ToBuild, false);

					/*
					**	Reject queued types that do not belong to this factory's owner/actlike/pad class.
					*/
					if (techno != NULL) {
						int const ownable = techno->Get_Ownable();
						bool const any_yard = Cheats::Is_On(House, CHEAT_SOCIAL_ENGINEERING) && (ownable & ((1 << HOUSE_GOOD) | (1 << HOUSE_BAD))) != 0;
						bool const ok_owner = (Class->Get_Ownable() & ownable) != 0;
						bool const ok_yard = (Class != Rule->BuildConst[0] || any_yard || ((1L << ActLike) & ownable) != 0);
						bool const ok_pad = (Class->ToBuild != RTTI_AIRCRAFTTYPE || Class->IsAirstrip == ((AircraftTypeClass const *)techno)->IsHTOL);
						if (!ok_owner || !ok_yard || !ok_pad) {
							techno = NULL;
						}
					}
					if (techno != NULL) {
						Factory = new FactoryClass;
						if (Factory != NULL) {
							if (!Factory->Set(*techno, *House, false)) {
								delete (FactoryClass *)Factory;
								Factory = 0;
							} else {
								House->Production_Begun(Factory->Get_Object());
								Factory->Start(false);
							}
						}
					}
				}
			}
		}
	}
}


/***********************************************************************************************
 * BuildingClass::Charging_AI -- Handles the special charging logic for Tesla coils.           *
 *                                                                                             *
 *    This handles the special logic required of the charging tesla coil. It requires special  *
 *    processing since its charge up is dependant upon the target and power surplus of the     *
 *    owning house.                                                                            *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void BuildingClass::Charging_AI(void)
{
	if (PrimaryWeapon != NULL && PrimaryWeapon->IsElectric && BState != BSTATE_CONSTRUCTION) {
		if (TarCom != NULL && (House->Power_Fraction() >= 1 || (RuleGate::Charge_Through_Low_Power() && Rule->ChargeThroughLowPower)) && IsOn) {
			if (!IsCharged) {
				if (IsCharging) {
					BuildingStage.Graphic_Logic();
//					if (stagechange) {
						if (BuildingStage.Fetch_Stage() >= (Anims[BANIM_TURRET] != NULL ? Anims[BANIM_TURRET]->Class->LoopEnd : 12)) {
							IsCharged = true;
							IsCharging = false;
							Set_Rate(0);
							BuildingStage.Set_Rate(0);
						}
//					}
				} else if (!Arm) {
					if (Can_Fire(TarCom, 0) < FIRE_ILLEGAL || Can_Fire(TarCom, 1) < FIRE_ILLEGAL) {
						Charge_Turret();
						BuildingStage.Set_Rate(Class->TurretChargeAnimRate);
						Sound_Effect(Rule->TeslaCharge, PositionCoord);
					}
					return;
				}
			}
		} else {
			if (IsCharging || IsCharged) {
				Discharge_Turret();
			}
		}
	}
}


/// <summary>
/// Reports whether a requested repair waits because its owner cannot pay for the next step.
/// </summary>
bool BuildingClass::Holds_Unpaid_Repair(void) const
{
	return(RepairPause::Should_Hold_Unpaid(
		RuleGate::Pause_Repairs(),
		Rule->PauseRepairs,
		IsRepairing,
		House->Is_Human_Player(),
		House->Available_Money(),
		Class->Repair_Cost()));
}


/***********************************************************************************************
 * BuildingClass::Repair_AI -- Handle the repair (and sell) logic for the building.            *
 *                                                                                             *
 *    This routine handle the repair animation and healing logic. It also detects when the     *
 *    (computer controlled) building should begin repair or sell itself.                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Only call this routine once per building per game logic loop.                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void BuildingClass::Repair_AI(void)
{
	if (House->IQ >= Rule->IQRepairSell && Mission != MISSION_CONSTRUCTION && Mission != MISSION_DECONSTRUCTION) {
		/*
		**	Possibly start repair process if the building is below half strength.
		*/
//		unsigned ratio = MIN(House->Smartness, 0x00F0);
		if (Can_Repair()) {
			if (House->Available_Money() >= Rule->RepairThreshhold) {
				if (!House->DidRepair) {
					if (!IsRepairing && (IsCaptured || IsToRepair || House->Is_Human_Player())) {
						House->DidRepair = true;	// flag that this house did its repair allocation for this frame
						Repair(1);

						if (!House->Is_Human_Player()) {
							House->RepairTimer = Random_Pick((int)(House->RepairDelay * (TICKS_PER_MINUTE/4)), (int)(House->RepairDelay * TICKS_PER_MINUTE * 2));
						}
					}
				}
			} else {
				if ((Session.Type != GAME_NORMAL || IsAllowedToSell) &&
					IsTickedOff &&
					(unsigned)House->Control.TechLevel >= (unsigned)Rule->IQSellBack &&
					(unsigned)Random_Pick(0, 50) < (unsigned)House->Control.TechLevel &&
					Tag == NULL &&
					Class->ToBuild != RTTI_BUILDINGTYPE &&
					HealthRatio < Rule->ConditionRed)
				{
					Sell_Back(1);
				}
			}
		}
	}

	/*
	**	If it is repairing, then apply any repair effects as necessary.
	*/
	if (IsRepairing && (Frame % MapRules::Divisor((int)(Rule->RepairRate * TICKS_PER_MINUTE))) == 0) {
		IsWrenchVisible = (IsWrenchVisible == false);
		int cost = Class->Repair_Cost();
		int step = Class->Repair_Step();

		int shapenum = Shape_Number();

		/*
		**	Check for and expend any necessary monies to continue the repair.
		*/
		if (House->Available_Money() >= cost) {
			House->Spend_Money(cost);
			Strength += step;

			if (Strength >= Class->MaxStrength) {
				Strength = Class->MaxStrength;
				IsRepairing = false;
			}

			Set_Anim_Damage_State(HealthRatio <= Rule->ConditionYellow);

			if (HealthRatio > Rule->ConditionYellow && ParticleSystems[ATTACHED_PARTICLE_DAMAGE] != NULL) {
				ParticleSystems[ATTACHED_PARTICLE_DAMAGE]->Delete_Me();
			}

			if (Anims[BANIM_ACTIVE_ONE] == NULL && !BuildingAnimLogic::Silo_Launch_Displaces_Active_One(Class->IsNukeSilo, Anims[BANIM_SPECIAL_ONE] != NULL, Anims[BANIM_SPECIAL_TWO] != NULL, Anims[BANIM_SPECIAL_THREE] != NULL)) {
				Begin_Anim(BANIM_ACTIVE_ONE, HealthRatio <= Rule->ConditionYellow);
			}

			if (!IsCharging && !IsCharged || !Class->IsTurretAnimExclusive) {
				if (Anims[BANIM_ACTIVE_TWO] == NULL && !BuildingAnimLogic::Firestorm_Hood_Displaces_Active_Two(Has_Firestorm_Hood_Anim_For(Class), House != NULL && House->FirestormDefenseActivated, Anims[BANIM_SPECIAL_ONE] != NULL)) {
					Begin_Anim(BANIM_ACTIVE_TWO, HealthRatio <= Rule->ConditionYellow);
				}
			}

			if (Anims[BANIM_ACTIVE_THREE] == NULL) {
				Begin_Anim(BANIM_ACTIVE_THREE, HealthRatio <= Rule->ConditionYellow);
			}

			if (Anims[BANIM_ACTIVE_FOUR] == NULL) {
				Begin_Anim(BANIM_ACTIVE_FOUR, HealthRatio <= Rule->ConditionYellow);
			}

			if (Shape_Number() != shapenum) {
				IsToDisplay = true;
			}
		} else if (!Holds_Unpaid_Repair()) {
			IsRepairing = false;
		}
	}
}


/***********************************************************************************************
 * BuildingClass::Animation_AI -- Handles normal building animation processing.                *
 *                                                                                             *
 *    This will process the general building animation mechanism. It detects when the          *
 *    building animation sequence has completed and flags the building to perform mission      *
 *    changes as a result.                                                                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Call this routine only once per building per game logic loop.                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
// Also read (only read) by structfx.cpp for a war factory whose art has no production animation.
bool Weapons_Factory_Producing(BuildingClass const * bldg)
{
	if (!(bldg->Class->IsWeaponsFactory || bldg->Class->ToBuild == RTTI_UNITTYPE) || bldg->BState == BSTATE_CONSTRUCTION || bldg->Mission == MISSION_DECONSTRUCTION || bldg->Strength <= 0) {
		return(false);
	}
	if (bldg->Mission == MISSION_UNLOAD) {
		return(true);
	}
	if (bldg->Factory != NULL) {
		return(bldg->Factory->Is_Building());
	}
	if (bldg->House == NULL || !bldg->House->Is_Human_Player()) {
		return(false);
	}
	if (bldg->House->Has_Build_Queues()) {
		if (bldg->QueueNumber >= 1) {
			FactoryClass * f = bldg->House->Build_Queue_Factory(BuildQueue::SLOT_UNIT, bldg->QueueNumber - 1);
			return(f != NULL && f->Is_Building());
		}
		return(false);
	}
	FactoryClass * f = bldg->House->Fetch_Factory(bldg->Class->ToBuild);
	if (f == NULL || !f->Is_Building()) {
		return(false);
	}
	TechnoClass * obj = f->Get_Object();
	if (obj != NULL && obj->TClass != NULL) {
		if (auto const * producer = ProductionFaction::Active(*obj->TClass, *bldg->House)) return producer == bldg;
		return(obj->TClass->Who_Can_Build_Me(true, false, false, bldg->House) == bldg);
	}
	return(bldg->IsLeader || *bldg->House->Factory_Counter(bldg->Class->ToBuild) <= 1);
}


void BuildingClass::Animation_AI(void)
{
	bool stagechange = Graphic_Logic();
	bool toloop = false;

	Update_Anim_Appearance();

	if (Class->IsCanUnitRepair && Mission != MISSION_REPAIR && (Anims[BANIM_PRODUCTION] != NULL || Anims[BANIM_SPECIAL_ONE] != NULL || Anims[BANIM_SPECIAL_TWO] != NULL)) {
		Stop_Depot_Repair_Anims(this);
	}

	if ((Class->IsWeaponsFactory || Class->ToBuild == RTTI_UNITTYPE) && (Class->AnimData[BANIM_PRODUCTION].Anim[0] != '\0' || Class->AnimData[BANIM_PRODUCTION].AnimDamaged[0] != '\0')) {
		bool const producing = Weapons_Factory_Producing(this);
		if (producing && Anims[BANIM_PRODUCTION] == NULL) {
			Begin_Anim(BANIM_PRODUCTION, HealthRatio <= Rule->ConditionYellow);
		} else if (!producing && Anims[BANIM_PRODUCTION] != NULL) {
			End_Anim(BANIM_PRODUCTION);
		}
	}

	if (!Class->IsWeaponsFactory && Class->DoorAnim != NULL) {
		if (Door.Is_Door_Open()) {
			bool hold_open = (Factory != NULL && Factory->Has_Completed());
			if (!hold_open && Class->Size == BSIZE_44) {
				Cell const origin = Get_Cell();
				static Cell const threshold[4] = {Cell(1, 3), Cell(2, 3), Cell(1, 4), Cell(2, 4)};
				for (int i = 0; i < 4 && !hold_open; i++) {
					Cell const c = origin + threshold[i];
					if (!Map.In_Radar(c)) continue;
					UnitClass const * occ = Map[c].Cell_Unit();
					if (occ != NULL) {
						if (i < 2 || occ->Mission == MISSION_MOVE) {
							hold_open = true;
						}
					}
				}
			}
			if (!hold_open) {
				Door.Close_Door(Class->DeployTime);
				IsToDisplay = true;
			}
		} else if (Door.Is_Door_Opening() || Door.Is_Door_Closing()) {
			IsToDisplay = true;
		}
	}

	if (Class->IsSiloDamage) {
		int amount = 0;
		if (Class->Capacity > 0) {
			amount = (int)((double)(4 * Storage.Get_Total_Amount()) / Class->Capacity + 0.5);
		}
		int stage = amount < 0 ? 0 : (amount > 3 ? 3 : amount);
		AnimClass * anim = Anims[BANIM_SPECIAL_ONE];
		if (stage != 0) {
			if (anim == NULL) {
				Begin_Anim(BANIM_SPECIAL_ONE, HealthRatio <= Rule->ConditionYellow);
			}
			if (Anims[BANIM_SPECIAL_ONE] != NULL) {
				Anims[BANIM_SPECIAL_ONE]->Set_Stage(stage);
			}
		} else {
			if (anim != NULL) {
				End_Anim(BANIM_SPECIAL_ONE);
			}
		}

	}

	if ((!Is_Turret_Equipped() && !Class->IsHasChargeAnim) || Mission == MISSION_CONSTRUCTION || Mission == MISSION_DECONSTRUCTION) {
		if (stagechange) {

			/*
			**	Check for animation end or if special case of MCV deconstructing when it is allowed
			**	to convert back into an MCV.
			*/
			BuildingTypeClass::AnimControlType const * ctrl = Fetch_Anim_Control();

			/*
			**	When the last frame of the current animation sequence is reached, flag that
			**	a new mission may be started. This must occur before the animation actually
			**	loops so that if a mission change does occur, it will have a chance to change
			**	the building graphic before the last frame is replaced by the first frame of
			**	the loop.
			*/
			if (Fetch_Stage() == ctrl->Start+ctrl->Count-1  || (ArchiveTarget == NULL && Class->UndeploysInto != NULL && Mission == MISSION_DECONSTRUCTION && Fetch_Stage() == (42-19))) {
				IsReadyToCommence = true;
			}

			/*
			**	If the animation advances beyond the last frame, then start the animation
			**	sequence over from the beginning.
			*/
			if (Fetch_Stage() >= ctrl->Start+ctrl->Count) {
				toloop = true;
			}
			IsToDisplay = true;
		} else {
			if (BState == BSTATE_NONE || Fetch_Rate() == 0) {
				IsReadyToCommence = true;
			}
		}
	}

	if (Is_Turret_Equipped() || Class->IsHasChargeAnim) {
		Set_Turret_Frame();
	}

	/*
	**	The animation sequence has looped. Restart it and flag this loop condition.
	**	This is used to tell the mission system that the animation has completed. It
	**	also signals that now is a good time to act on any pending mission.
	*/
	if (toloop) {
		BuildingTypeClass::AnimControlType const * ctrl = Fetch_Anim_Control();
		if (BState == BSTATE_CONSTRUCTION || BState == BSTATE_IDLE) {
			Set_Rate(Options.Normalize_Delay(ctrl->Rate));
		} else {
			Set_Rate(ctrl->Rate);
		}
		Set_Stage(ctrl->Start);
		Mark(MARK_CHANGE);
	}
}


/***********************************************************************************************
 * BuildingClass::How_Many_Survivors -- This determine the maximum number of survivors.        *
 *                                                                                             *
 *    This routine is called to determine how many survivors should run from this building     *
 *    when it is either sold or destroyed. Buildings that are captured have fewer survivors.   *
 *    The number of survivors is a portion of the cost of the building divided by the cost     *
 *    of a minigunner.                                                                         *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of soldiers that should run from this building.            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/04/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
int BuildingClass::How_Many_Survivors(void) const
{
	if (IsSurvivorless || !Class->IsCrew) return(0);

	int divisor = Rule->SurvivorDivisor;
	if (divisor == 0) return(0);
	if (IsCaptured) divisor *= 2;
	int count = (Class->Cost_Of(House) * Rule->SurvivorFraction) / divisor;
	return(std::clamp(count, 1, 5));
}


/***********************************************************************************************
 * BuildingClass::Get_Image_Data -- Fetch the image pointer for the building.                  *
 *                                                                                             *
 *    This routine will return with a pointer to the shape data for the building. The shape    *
 *    data is different than normal when the building is undergoing construction and           *
 *    disassembly.                                                                             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with a pointer to the shape data for this building.                        *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/06/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void const * BuildingClass::Get_Image_Data(void) const
{
	auto const * foundry = FoundryArt::Select(*this);
	if (BState == BSTATE_CONSTRUCTION || CurrentMission == MISSION_CONSTRUCTION || MissionQueue == MISSION_CONSTRUCTION) {
		void const * buildup = Class->Get_Buildup_Data();
		if (buildup != NULL) {
			return(foundry != nullptr ? foundry->Buildup : buildup);
		}
	}
	return(foundry != nullptr ? foundry->Body : Class->Get_Image_Data());
}


/// <summary>
/// Adds an upgrade to this building.
/// This routine plugs another upgrade into the building, preserving its current health
/// and keeping damage animations consistent with its actual condition. A wall tower cycles
/// its turret instead.
/// </summary>
/// <returns>bool; Was the upgrade accepted?</returns>
bool BuildingClass::Add_Upgrade(void)
{
	bool const damaged = HealthRatio <= Rule->ConditionYellow;

	if (Class == Rule->WallTower) {
		int index = TurretIndex + 1;
		if (index > 2) index = 0;
		Set_Turret_Index(index);
		UpgradeLevel++;
		Set_Anim_Damage_State(damaged);
		IsToDisplay = true;
		return(true);
	}

	if (UpgradeLevel == Class->Upgrades) {
		return(false);
	}

	UpgradeLevel++;
	Begin_Anim((BAnimType)(UpgradeLevel - 1), damaged);
	Set_Anim_Damage_State(damaged);
	IsToDisplay = true;

	return(true);
}


/// <summary>
/// Removes the most recent upgrade from this building.
/// This routine is used when an upgrade is sold or destroyed. Its animation is
/// stopped, and any super weapon that came with it is taken away from the house.
/// </summary>
/// <returns>bool; Was an upgrade actually removed?</returns>
bool BuildingClass::Remove_Upgrade(void)
{
	if (UpgradeLevel == 0) {
		return(false);
	}

	bool super = false;
	if (Upgrades[UpgradeLevel-1] != NULL && (Upgrades[UpgradeLevel-1]->SuperWeapon != SUPER_NONE
		|| Upgrades[UpgradeLevel-1]->SuperWeapon2 != SUPER_NONE
		|| Upgrades[UpgradeLevel-1]->SuperWeapon3 != SUPER_NONE)) {
		super = true;
	}

	// A Threat Rating Node sold off its host is gone for good.
	if (Upgrades[UpgradeLevel-1] != NULL && Upgrades[UpgradeLevel-1]->IsThreatNode && House->Is_Threat_Node_Host(this)) {
		House->Threat_Node_Lost(false);
	}

	if (Upgrades[UpgradeLevel-1] != NULL && Upgrades[UpgradeLevel-1]->IsTurretEquipped) {
		End_Anim(BANIM_TURRET);
		Upgrades[UpgradeLevel-1] = NULL;
		UpgradeLevel = 0;
		TurretIndex = -1;
		if (super) House->Update_Present_Super_Weapons();
		return(true);
	}

	End_Anim((BAnimType)(UpgradeLevel-1));
	Upgrades[--UpgradeLevel] = NULL;
	// The empty slots beneath a plug that took several go with it.
	while (UpgradeLevel > 0 && Upgrades[UpgradeLevel-1] == NULL) {
		End_Anim((BAnimType)(UpgradeLevel-1));
		UpgradeLevel--;
	}
	if (super) House->Update_Present_Super_Weapons();
	return(true);

}


/// <summary>
/// Starts one of this building's attached animations.
/// This routine is used when the building enters a state that its type provides an
/// animation for. Slots the type leaves blank are quietly ignored, so a caller may
/// begin an animation without first checking that the building has one.
/// </summary>
/// <param name="anim">The animation slot to start.</param>
/// <param name="damaged">Should the damaged form of the animation be used?</param>
/// <param name="delay">The delay in game frames before the animation begins.</param>
void BuildingClass::Begin_Anim(BAnimType anim, bool damaged, int delay)
{
	if (Class->AnimData[anim].PoweredLight && (Powered_Anims_Held() || (RuleGate::Disabled_Structure_Anims_Hold() && Lights_Dark()))) {
		return;
	}

	char const * name = NULL;
	if (damaged) {
		name = Class->AnimData[anim].AnimDamaged ;
	} else {
		name = Class->AnimData[anim].Anim;
		// An upgrade slot shows the plug this building holds, not the name its type last had written (upgradesell.h).
		if (anim >= 0 && anim < BUILDING_UPGRADE_MAX && anim < UpgradeLevel && Upgrades[anim] != NULL && Class != Rule->WallTower) {
			name = Upgrades[anim]->GraphicName;
		}
	}
	if (name != NULL && name[0] != '\0') {
		Create_Anim(name, anim, damaged, delay);
	}
}


/// <summary>
/// Moves this building's animations to follow the building.
/// This routine is used after the building's render position changes so that its
/// attached animations stay pinned to the offsets the type specifies for them.
/// </summary>
void BuildingClass::Set_Anim_Coords(void)
{
	Coord render = Render_Coord();
	for (int i = 0; i < BANIM_COUNT; i++) {
		AnimClass * anim = Anims[i];
		if (anim != NULL) {
			anim->Set_Coord(render + TacticalMap->Pixel_To_Coord_Absolute(Class->AnimData[i].Location));
		}
	}
}


/// <summary>
/// Creates one of this building's attached animations.
/// This is the low level routine that Begin_Anim uses. The animation is placed at the
/// offset the type specifies, inherits the building's fog and translucency, and
/// replaces whatever was running in the slot -- keeping its stage so that the swap
/// does not show.
/// </summary>
/// <param name="name">The name of the animation type to create.</param>
/// <param name="anim">The animation slot to fill.</param>
/// <param name="damaged">Should the damaged form of the animation be used?</param>
/// <param name="delay">The delay in game frames before the animation begins.</param>
void BuildingClass::Create_Anim(char const * name, BAnimType anim, bool damaged, int delay)
{
	Set_Anim_Damage_State(damaged);

	AnimType animtype = AnimTypeClass::From_Name(name);
	if (animtype != ANIM_NONE) {
		Coord coord (Render_Coord() + TacticalMap->Pixel_To_Coord_Absolute(Class->AnimData[anim].Location));
		AnimClass * animptr = new AnimClass(AnimTypes[animtype], coord, delay, 1, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_ZREAD));

		animptr->ZAdjust = Class->AnimData[anim].ZAdjust;
		animptr->YSortAdjust = Class->AnimData[anim].YSort;
		animptr->IsBuildingAnim = true;
		animptr->BuildingOwner = this;

		if (IsFogged) {
			animptr->IsFogged = true;
		}

		Set_Anim_Translucency(TranslucencyLevel);

		if (Anims[anim] != NULL) {
			animptr->Set_Stage(Anims[anim]->Fetch_Stage());
			AnimClass * oldanim = Anims[anim];
			Anims[anim] = NULL;
			oldanim->BuildingOwner = NULL;
			delete oldanim;
		}
		if (Class->AnimData[anim].Powered && Ambient_Anims_Held(anim)) {
			animptr->Disable();
		}

		Anims[anim] = animptr;

		if (animptr->Class->IsShouldUseCellDrawer) {
			animptr->AlternativeDrawer = ColorSchemes[House->Scheme]->Converter;
			animptr->AlternativeBrightness = Apparent_Brightness();
		}

		if (anim == BANIM_TURRET && Class->IsBarrelAnimAVoxel) {
			animptr->Make_Invisible();
		}
		Update_Anim_Appearance();
	}
}


/// <summary>
/// Handles an attached animation being removed from the game.
/// This routine is called as one of the building's animations expires so that the
/// building forgets its pointer. A repair bay takes the opportunity to start the next
/// stage of its repair animation.
/// </summary>
/// <param name="anim">The animation that is going away.</param>
void BuildingClass::Detach_Anim(AnimClass * anim)
{
	if (anim != NULL && anim->BuildingOwner == this) {
		anim->BuildingOwner = NULL;
	}
	if (IsActive) {
		for (int i = 0; i < BANIM_COUNT; i++) {
			if (Anims[i] == anim) {
				Anims[i] = NULL;
				if (i == BANIM_SPECIAL_ONE && Class->IsCanUnitRepair) {
					if (In_Radio_Contact() && Mission == MISSION_REPAIR) {
						Begin_Anim(BANIM_SPECIAL_TWO, HealthRatio <= Rule->ConditionYellow);
					}
				} else if (i == BANIM_SPECIAL_THREE && Class->IsCanUnitRepair) {
					if (Strength > 0 && BState != BSTATE_CONSTRUCTION && Mission != MISSION_CONSTRUCTION && Mission != MISSION_DECONSTRUCTION
						&& Anims[BANIM_ACTIVE_ONE] == NULL && Anims[BANIM_SPECIAL_ONE] == NULL && Anims[BANIM_SPECIAL_TWO] == NULL) {
						Begin_Anim(BANIM_ACTIVE_ONE, HealthRatio <= Rule->ConditionYellow);
					}
				} else if (i == BANIM_SPECIAL_ONE || i == BANIM_SPECIAL_TWO || i == BANIM_SPECIAL_THREE) {
					BuildingAnimLogic::SiloAnimAction const action = BuildingAnimLogic::Silo_Next_Anim_On_Detach(
						i,
						Class->IsNukeSilo,
						BState == BSTATE_CONSTRUCTION || Mission == MISSION_CONSTRUCTION || Mission == MISSION_DECONSTRUCTION,
						Strength,
						Anims[BANIM_ACTIVE_ONE] != NULL,
						BuildingAnimLogic::Has_Anim_Spec(Class->AnimData[BANIM_SPECIAL_TWO].Anim, Class->AnimData[BANIM_SPECIAL_TWO].AnimDamaged),
						BuildingAnimLogic::Has_Anim_Spec(Class->AnimData[BANIM_SPECIAL_THREE].Anim, Class->AnimData[BANIM_SPECIAL_THREE].AnimDamaged));
					if (action == BuildingAnimLogic::SiloAnimAction::StartSpecialTwo) {
						Begin_Anim(BANIM_SPECIAL_TWO, HealthRatio <= Rule->ConditionYellow);
					} else if (action == BuildingAnimLogic::SiloAnimAction::StartSpecialThree) {
						Begin_Anim(BANIM_SPECIAL_THREE, HealthRatio <= Rule->ConditionYellow);
					} else if (action == BuildingAnimLogic::SiloAnimAction::RestoreActiveOne) {
						Begin_Anim(BANIM_ACTIVE_ONE, HealthRatio <= Rule->ConditionYellow);
					} else if (BuildingAnimLogic::Firestorm_Hood_Starts_Active_Two(i, Has_Firestorm_Hood_Anim_For(Class), House != NULL && House->FirestormDefenseActivated, BState == BSTATE_CONSTRUCTION || Mission == MISSION_CONSTRUCTION || Mission == MISSION_DECONSTRUCTION, Strength, Anims[BANIM_ACTIVE_TWO] != NULL)) {
						Begin_Anim(BANIM_ACTIVE_TWO, HealthRatio <= Rule->ConditionYellow);
					}
				} else if (BuildingAnimLogic::Firestorm_Hood_Starts_Active_Two(i, Has_Firestorm_Hood_Anim_For(Class), House != NULL && House->FirestormDefenseActivated, BState == BSTATE_CONSTRUCTION || Mission == MISSION_CONSTRUCTION || Mission == MISSION_DECONSTRUCTION, Strength, Anims[BANIM_ACTIVE_TWO] != NULL)) {
					Begin_Anim(BANIM_ACTIVE_TWO, HealthRatio <= Rule->ConditionYellow);
				}
				break;
			}
		}
	}
}


/// <summary>
/// Stops one of this building's attached animations.
/// Pass BANIM_ALL to stop every animation the building is running.
/// </summary>
/// <param name="anim">The animation slot to stop, or BANIM_ALL for all of them.</param>
void BuildingClass::End_Anim(BAnimType anim)
{
	if (anim == BANIM_ALL) {
		for (int i = 0; i < BANIM_COUNT; i++) {
			AnimClass * animation = Anims[i];
			if (animation != NULL) {
				Anims[i] = NULL;
				animation->BuildingOwner = NULL;
				delete animation;
			}
		}
	} else {
		AnimClass * animation = Anims[anim];
		if (animation != NULL) {
			Anims[anim] = NULL;
			animation->BuildingOwner = NULL;
			delete animation;
		}
	}
}


/// <summary>
/// Switches this building's animations to their damaged form.
/// Each building animation may have a separate damaged version. This routine is used
/// as the building crosses a damage threshold so that every animation it is running is
/// restarted in the matching form.
/// </summary>
/// <param name="damaged">Should the damaged versions of the animations be used?</param>
void BuildingClass::Set_Anim_Damage_State(bool damaged)
{
	if (IsDamagedAnims != damaged) {
		IsDamagedAnims = damaged;
		for (int i = 0; i < BANIM_COUNT; i++) {
			if (Anims[i] != NULL) {
				if (i == BANIM_SPECIAL_ONE && Has_Firestorm_Hood_Anim_For(Class)) {
					continue;
				}
				Begin_Anim((BAnimType)i, damaged);
			}
		}
	}
}


/// <summary>
/// Sets the drawer that this building's animations render with.
/// Only the animations that ask for the cell drawer are affected -- the rest keep
/// their own appearance.
/// </summary>
/// <param name="drawer">The color converter for the animations to draw with.</param>
/// <param name="brightness">The brightness level to draw the animations at.</param>
void BuildingClass::Set_Anim_Drawer(ConvertClass * drawer, int brightness)
{
	for (int i = 0; i < BANIM_COUNT; i++) {
		AnimClass * anim = Anims[i];
		if (anim != NULL) {
			if (anim->Class->IsShouldUseCellDrawer) {
				anim->AlternativeDrawer = drawer;
				anim->AlternativeBrightness = brightness;
			}
			Set_Anim_Translucency(TranslucencyLevel);
		}
	}
}


/// <summary>
/// Brings this building's animations back in line with its appearance.
/// Use this routine after the lighting on the building changes, so that the
/// animations attached to it are drawn with the same brightness and translucency as
/// the building itself.
/// </summary>
void BuildingClass::Update_Anim_Appearance(void)
{
	Brightness = Apparent_Brightness(Get_Cell_Ptr()->TileBrightness);
	ConvertClass * converter = Object_Converter();
	Set_Anim_Drawer(converter, Brightness);
	Set_Anim_Translucency(TranslucencyLevel);
	HousesType const owner = Owner();
	for (int i = 0; i < BANIM_COUNT; i++) {
		if (Anims[i] != NULL) {
			Anims[i]->OwnerHouse = owner;
		}
	}
}


/// <summary>
/// Sets the translucency of this building's animations.
/// This routine keeps the attached animations as transparent as the building they
/// belong to. A building hidden from the local player keeps its animations off.
/// </summary>
/// <param name="translucency">The translucency level to apply.</param>
void BuildingClass::Set_Anim_Translucency(int translucency)
{
	int trans = translucency;
	if (MainWindow && !Debug_Map && Visual_Character() == VISUAL_HIDDEN) {
		trans = 16;
	}

	for (int i = 0; i < BANIM_COUNT; i++) {
		if (Anims[i] != NULL) {
			Anims[i]->TranslucencyLevel = trans;
		}
	}
}


/// <summary>
/// Makes this building's animations its own again after a load.
/// A save does not say whom an animation belongs to nor what colors it is drawn with. The building
/// can tell once the load has put its pointers back in place, which Post_Load is too early for.
/// </summary>
void BuildingClass::Reclaim_Anims(void)
{
	for (int i = 0; i < BANIM_COUNT; i++) {
		if (Anims[i] != NULL) {
			Anims[i]->IsBuildingAnim = true;
			Anims[i]->BuildingOwner = this;
		}
	}
	if (!IsInLimbo) {
		Update_Anim_Appearance();
	}
}


/// <summary>
/// Hooks this building back to the light it owns, or makes one if none is left.
/// A save drops the pointer, so power changes after a load would otherwise leave
/// the loaded light running with no owner. A ruin has given its light up for good.
/// </summary>
void BuildingClass::Restore_Light_Source(void)
{
	if (!IsActive || IsInLimbo || Class == NULL || Class->LightIntensity == 0 || IsRubble) {
		return;
	}

	Coord center = Center_Coord();
	if (LightSource == NULL) {
		for (int i = 0; i < LightSources.Count(); i++) {
			LightSourceClass * light = LightSources[i];
			if (light == NULL || light->Position != center || light->Visibility != Class->LightVisibility || light->Intensity != Class->LightIntensity) {
				continue;
			}
			bool claimed = false;
			for (int j = 0; j < Buildings.Count(); j++) {
				BuildingClass * other = Buildings[j];
				if (other != NULL && other != this && other->LightSource == light) {
					claimed = true;
					break;
				}
			}
			if (!claimed) {
				LightSource = light;
				break;
			}
		}
	}

	if (LightSource == NULL) {
		if (!HasOpened && !(Session.Type == GAME_NORMAL && !IsOwnedByPlayer)) {
			return;
		}
		LightSource = new LightSourceClass(center, Class->LightVisibility, Class->LightIntensity, Class->LightRedTint, Class->LightGreenTint, Class->LightBlueTint);
	}

	LightSource->IsGpu3DLight = Building_Uses_Gpu_3D_Light(Class, GpuSprite_Light_Frame());
	Update_Light_Source_Tint();

	if (IsPoweredOn) {
		LightSource->Enable();
	} else {
		LightSource->Disable(false);
	}
}


/// <summary>
/// Applies this building's synced LampColor preset (if it is a colorable light post) to its CPU LightSourceClass.
/// </summary>
void BuildingClass::Update_Light_Source_Tint(void)
{
	if (LightSource == NULL || Class == NULL) {
		return;
	}

	int red = Class->LightRedTint;
	int green = Class->LightGreenTint;
	int blue = Class->LightBlueTint;

	if (LampColor != 0 && LampPost::Is_Colorable_Post(Class->IniName, Class->LightIntensity, Class->IsInvisibleInGame)) {
		int const peak = std::max({Class->LightRedTint, Class->LightGreenTint, Class->LightBlueTint, 0});
		if (peak > 0) {
			float pr = 1.0f, pg = 1.0f, pb = 1.0f;
			LampPost::Resolve_Tint(
				LampColor,
				static_cast<float>(std::max(0, Class->LightRedTint)),
				static_cast<float>(std::max(0, Class->LightGreenTint)),
				static_cast<float>(std::max(0, Class->LightBlueTint)),
				pr,
				pg,
				pb);
			red = static_cast<int>(std::lround(pr * static_cast<float>(peak)));
			green = static_cast<int>(std::lround(pg * static_cast<float>(peak)));
			blue = static_cast<int>(std::lround(pb * static_cast<float>(peak)));
		}
	}

	if (LightSource->RedTint == red && LightSource->GreenTint == green && LightSource->BlueTint == blue) {
		return;
	}

	bool const was_enabled = LightSource->Is_Enabled();
	if (was_enabled) {
		LightSource->Disable(false);
	}
	LightSource->RedTint = red;
	LightSource->GreenTint = green;
	LightSource->BlueTint = blue;
	if (was_enabled) {
		LightSource->Enable(false);
	}
}


/// <summary>
/// Repaints the tiles under this building so a skipped draw cannot leave its last frame.
/// Buildings are laid into the cached tile surface; hiding one without this pass leaves
/// the structure standing for every house that should no longer see it.
/// </summary>
void BuildingClass::Refresh_Hidden_Footprint(void)
{
	if (TacticalMap == NULL) {
		return;
	}

	IsToDisplay = true;
	TacticalMap->Register_Dirty_Area(Get_Render_Rect(), true);

	Cell const * list = Occupy_List();
	if (list == NULL) {
		return;
	}

	while (*list != REFRESH_EOL) {
		Cell cell = PositionCell + *list++;
		if (Map.Is_Valid(cell)) {
			Map[cell].Register_For_Redraw();
			TacticalMap->Flag_Cell(Map[cell]);
		}
	}
}


/// <summary>
/// Answers an unidentified virtual query about the building.
/// This routine has never been given a purpose -- it simply answers zero.
/// </summary>
unsigned int BuildingClass::entry_380(void)
{
	/// Nothing in the game calls this routine.
	return(0);
}


/// <summary>
/// Turns this building on.
/// This routine brings the building back into service, powers it up, and tells the
/// house to recalculate its power and radar coverage. Production that depends on this
/// building is re-examined and the player is told the good news. A building that is
/// still stunned refuses to come back on, unless its owner switches a power supplier that the
/// PowerPlantToggle rule lets them toggle (by_owner).
/// </summary>
void BuildingClass::Turn_On(bool by_owner)
{
	bool const owner_plant = by_owner && RuleGate::Power_Plant_Toggle() && Rule->PowerPlantToggle && Supplies_Power() && Owner_May_Toggle_Power();
	if (TechPower::May_Turn_On(IsOn, StunDuration != 0, owner_plant)) {
		IsOn = true;
		IsToDisplay = true;
		House->RecalcPower = true;
		House->RecalcRadar = true;
		House->IsRecalcNeeded = true;
		// A stunned plant supplies again at once; the end of the stun powers its animations on.
		if (StunDuration == 0) {
			Power_On();
		}

		if (Class->ToBuild != RTTI_NONE) {
			House->Update_Factories(Class->ToBuild);
		}

		if (House->Is_Player_Control()) {
			Speak(VOX_BUILDING_ONLINE);
		}
	}
}


/// <summary>
/// Turns this building off.
/// This routine takes a powered building out of service and tells the house to
/// recalculate its power and radar coverage. Production that depends on this building
/// is re-examined and the player is told the bad news.
/// </summary>
void BuildingClass::Turn_Off(bool by_owner)
{
	if (IsOn && (Class->Drain > 0 || Class->IsPowered || Has_Powered_Or_Draining_Upgrade() || (by_owner && Owner_May_Toggle_Power()))) {
		IsOn = 0;
		IsToDisplay = 1;
		House->RecalcPower = 1;
		House->RecalcRadar = 1;
		House->IsRecalcNeeded = 1;
		Power_Off();

		if (House->Is_Player_Control()) {
			Speak(VOX_BUILDING_OFFLINE);
		}

		if (Class->ToBuild != RTTI_NONE) {
			House->Update_Factories(Class->ToBuild);
		}

		if (Class == Rule->GDIFirestormGenerator) {
			House->Lost_Firestorm_Generator();
		}
	}
}


/// <summary>
/// Puts this building back onto the power grid.
/// This routine restores the building's contribution to the house power tally and
/// wakes up everything that only runs while the building is powered -- its light
/// source, its laser fence, and its powered animations.
/// </summary>
void BuildingClass::Power_On(void)
{
	IsPoweredOn = true;
	Adjust_House_Power(House);

	if (LightSource) {
		LightSource->Enable();
	}

	if (Class->IsLaserFencePost) {
		Toggle_Laser_Fence_Post(false);
	}

	for (int i = 0; i < BANIM_COUNT; i++) {
		if (Class->AnimData[i].Powered && Anims[i] != NULL && !Ambient_Anims_Held(i)) {
			Anims[i]->Enable();
		}
	}
}


/// <summary>
/// Takes this building off of the power grid.
/// This routine withdraws the building's contribution to the house power tally and
/// shuts down everything that depends upon power -- its light source, its cloaking
/// field, its laser fence, and its powered animations.
/// </summary>
void BuildingClass::Power_Off(void)
{
	IsPoweredOn = false;
	Adjust_House_Power(House);

	if (LightSource) {
		LightSource->Disable(false);
	}

	Disable_Cloak_Generator();

	if (Class->IsLaserFencePost) {
		Toggle_Laser_Fence_Post(false);
	}

	for (int i = 0; i < BANIM_COUNT; i++) {
		if (Class->AnimData[i].Powered && Anims[i] != NULL) {
			Anims[i]->Disable();
		} else if (Class->AnimData[i].PoweredLight && RuleGate::Disabled_Structure_Anims_Hold()) {
			End_Anim((BAnimType)i);
		}
	}
}


/// <summary>
/// Requests that this gate be opened.
/// This routine is called by a unit that wishes to pass through. A building that is
/// not a gate agrees at once, but a real gate is put onto its opening mission and the
/// caller is told to wait until the gate reports itself open.
/// </summary>
/// <returns>bool; Is the gate open and ready to be passed through?</returns>
bool BuildingClass::Open_Gate(void)
{
	if (!Class->IsGate) {
		return(true);
	}

	if (Mission == MISSION_DECONSTRUCTION) {
		return(false);
	}

	if (Mission == MISSION_OPEN && !Door.Is_Door_Closing() && !Door.Is_Door_Closed()) {
		return(Is_Gate_Open());
	}

	Set_Mission(MISSION_NONE);
	Assign_Mission(MISSION_OPEN);
	Commence();

	return(false);

}


/// <summary>
/// Pushes back the moment an open gate will start to close, so it stays up for a unit that is
/// still on its way.
/// </summary>
void BuildingClass::Hold_Gate_Open(void)
{
	if (Class->IsGate && Mission == MISSION_OPEN && (Status == 1 || Status == 2)) {
		GateTimer = int(Class->GateCloseDelay * TICKS_PER_MINUTE);
	}
}


/// <summary>
/// Opens friendly gates ahead of the units that are about to use them.
/// Units used to ask for a gate only on reaching its cell and then wait for it to open. Here
/// every few frames each moving friendly ground unit's planned path is read a few cells ahead
/// (the path is what it will actually walk, so a unit that merely passes close by does not
/// trigger anything) and a gate on it is told to open, so it is up by the time the unit
/// arrives. Fast vehicles look further ahead than infantry. A gate already open is kept open
/// while a unit is still coming. Enemy gates are left alone, as in MapClass::Try_Open_Gate.
/// Derived each pass from the units' paths, so nothing is saved; the work is spread over
/// frames and does nothing on a map with no gates, or without [General] AnticipateGates.
/// </summary>
void BuildingClass::Anticipate_Gates(void)
{
	if (!Rule->AnticipateGates || Frame % 3 != 0) {
		return;
	}

	bool any_gate = false;
	for (int index = 0; index < Buildings.Count() && !any_gate; index++) {
		BuildingClass * gate = Buildings[index];
		any_gate = gate != NULL && gate->Class->IsGate && !gate->IsInLimbo && gate->Strength > 0;
	}
	if (!any_gate) {
		return;
	}

	auto look = [](FootClass * foot) {
		if (foot == NULL || foot->IsInLimbo || foot->Strength <= 0 || foot->NavCom == NULL) {
			return;
		}
		if (foot->Path[0] == FACING_NONE) {
			return;
		}

		int const ahead = foot->RTTI == RTTI_UNIT ? 12 : 6;
		Cell cell = foot->Center_Coord().As_Cell();
		for (int step = 0; step < ahead && step < (int)ARRAY_SIZE(foot->Path); step++) {
			FacingType face = foot->Path[step];
			if (face == FACING_NONE || face < FACING_FIRST || face >= FACING_COUNT) {
				break;
			}
			cell = Adjacent_Cell(cell, face);
			if (!Map.In_Radar(cell)) {
				break;
			}
			BuildingClass * gate = Map[cell].Get_Gate();
			if (gate != NULL && !gate->IsInLimbo && gate->Strength > 0 && gate->House->Is_Ally(foot)) {
				if (gate->Is_Gate_Open()) {
					gate->Hold_Gate_Open();
				} else {
					gate->Open_Gate();
				}
				break;
			}
		}
	};

	for (int index = 0; index < Units.Count(); index++) look(Units[index]);
	for (int index = 0; index < Infantry.Count(); index++) look(Infantry[index]);
}


/// <summary>
/// Is this gate standing open?
/// Anything that is not a gate is considered permanently open, so that the movement
/// code may ask this question of any building it meets.
/// </summary>
bool BuildingClass::Is_Gate_Open(void) const
{
	if (!Class->IsGate) {
		return(true);
	}

	if (Mission == MISSION_OPEN && Door.Is_Door_Open()) {
		return(true);
	}

	return(false);
}


/// <summary>
/// Can this building be repaired?
/// A destroyed building cannot be repaired, and neither can one that is really a
/// vehicle wearing a building's clothes. Everything else falls back on the normal
/// damage test.
/// </summary>
bool BuildingClass::Can_Repair(void) const
{
	if (IsRubble || Strength == 0) {
		return(false);
	}

	if (Considered_Vehicle()) {
		return(false);
	}

	return(BASECLASS::Can_Repair());
}


/// <summary>
/// Can the specified upgrade be plugged into this building?
/// This routine is used when deciding whether an upgrade may be placed upon this
/// building. The upgrade must name this building as its host, the house asking must
/// own it, and there must still be room for another upgrade.
/// </summary>
/// <param name="upgrade">The upgrade building type that wishes to be installed.</param>
/// <param name="upgrader">The house that wishes to install the upgrade.</param>
bool BuildingClass::Can_Upgrade(BuildingTypeClass const * upgrade, HouseClass const * upgrader) const
{
	if (upgrader != House || stricmp(upgrade->PowersUpBuilding, Class->IniName)) {
		goto failed;
	}

	if (upgrade->PowersUpToLevel != -1) {
		if (upgrade->PowersUpToLevel <= 0 || upgrade->PowersUpToLevel > BUILDING_UPGRADE_MAX) {
			goto failed;
		}
	} else {
		if (UpgradeLevel < Class->Upgrades) {
			return(true);
		}
	}

	if (UpgradeLevel == 0) {
		return(true);
	}

failed:
	return(false);
}


/// <summary>
/// Fetches the weapon data for the weapon slot specified.
/// An upgrade plugged into the building brings its own weapon along, and that weapon
/// takes precedence over the building's own. This routine is how the combat code
/// discovers what the building really shoots with.
/// </summary>
/// <param name="which">The weapon slot to fetch the data for.</param>
/// <returns>Returns with a pointer to the weapon data that applies to this building.</returns>
WeaponDataStruct const * BuildingClass::Get_Class_Weapon_Data(int which) const
{
	if (UpgradeLevel != 0) {
		for (int i = 0; i < UpgradeLevel; i++) {
			if (Upgrades[i] != NULL) {
				WeaponDataStruct const * weapon = Upgrades[i]->Get_Weapon(which);
				if (weapon->Weapon != NULL) {
					return(weapon);
				}
			}
		}
	}

	if (which == 0 && Is_Garrison_Firing()) {
		static WeaponDataStruct s_garrison_weapon_data;
		FootClass * occ = Cargo.Attached_Object();
		if (occ != NULL) {
			WeaponTypeClass * wtype = NULL;
			if (GarrisonShooterHost == this && GarrisonShooter != NULL) {

				/*
				**	One occupant is taking its shot right now: answer with its weapon.
				*/
				wtype = Garrison_Occupant_Weapon(GarrisonShooter);
			} else {

				/*
				**	Otherwise the structure is described by the longest reaching weapon among
				**	its occupants (first in cargo order on a tie), so that target acquisition
				**	and range checks consider everything any soldier inside could hit.
				*/
				int best = -1;
				for (ObjectClass const * o = occ; o != NULL; o = o->Next) {
					if (o->RTTI != RTTI_INFANTRY) continue;
					WeaponTypeClass * w = Garrison_Occupant_Weapon(static_cast<InfantryClass const *>(o));
					if (w != NULL && w->Range > best) {
						best = w->Range;
						wtype = w;
					}
				}
			}
			if (wtype == NULL) {
				WeaponType wt = WeaponTypeClass::From_Name("UCM1Carbine");
				if (wt == WEAPON_NONE) {
					wt = WeaponTypeClass::From_Name("Minigun");
				}
				if (wt != WEAPON_NONE && (int)wt < Weapons.Count()) {
					wtype = Weapons[(int)wt];
				}
			}
			if (wtype != NULL) {
				s_garrison_weapon_data.Weapon = wtype;
				s_garrison_weapon_data.FireFLH = TPoint3D<int>(0, 0, 32);
				s_garrison_weapon_data.BarrelLength = 0;
				s_garrison_weapon_data.BarrelThickness = 0;
				return(&s_garrison_weapon_data);
			}
		}
	}

	return(BASECLASS::Get_Class_Weapon_Data(which));
}


/***********************************************************************************************
 * BuildingClass::Fire_At -- Fires weapon at target specified.                                 *
 *                                                                                             *
 * INPUT:   target -- Target to fire at.                                                       *
 *          which  -- Which weapon slot to fire (0=primary).                                   *
 *                                                                                             *
 * OUTPUT:  Returns pointer to the bullet created.                                             *
 *=============================================================================================*/
BulletClass * BuildingClass::Fire_At(AbstractClass * target, int which)
{
	int const pre_shot_burst_index = BurstIndex;
	BulletClass * bullet = BASECLASS::Fire_At(target, which);
	if (bullet != NULL && Class != NULL && Class->CanBeOccupied && Cargo.How_Many() > 0) {
		AnimType anim_type = AnimTypeClass::From_Name("GUNFIRE");
		if (anim_type != ANIM_NONE && (int)anim_type < AnimTypes.Count()) {
			new AnimClass(AnimTypes[anim_type], Fire_Coord(which));
		}

		/*
		**	TechnoClass::Fire_At already played the weapon's Report sound. Occupy weapons whose
		**	Report names a sound this game does not have (RA2 names such as GUN11) parse to an
		**	empty list and would fire silently, so fall back to the occupant's own primary
		**	weapon report, and finally to the standard infantry rifle report.
		*/
		WeaponTypeClass const * weapon = Get_Class_Weapon_Data(which)->Weapon;
		if (weapon != NULL && weapon->Sound.Count() == 0 && BurstSound::Should_Play_Report(
			weapon->IsSingleBurstReport, weapon->Burst, pre_shot_burst_index, which == TertiaryWeapon::Slot)) {
			VocType voc = VOC_NONE;
			char const * context = weapon->Name();
			if (GarrisonShooterHost == this && GarrisonShooter != NULL) {
				WeaponDataStruct const * own = GarrisonShooter->Get_Class_Weapon_Data(0);
				if (own != NULL && own->Weapon != NULL && own->Weapon->Sound.Count() > 0) {
					voc = (VocType)own->Weapon->Sound.Pick(SoundRandomSeed);
					context = own->Weapon->Name();
				}
			}
			if (voc == VOC_NONE) {
				static bool _looked = false;
				static VocType _rifle = VOC_NONE;
				if (!_looked) {
					_looked = true;
					VocClass * rifle = VocClass_From_Name("INFGUN3");
					if (rifle != NULL) _rifle = rifle->Voc_Type();
				}
				voc = _rifle;
			}
			if (voc != VOC_NONE) {
				Sound_Effect(voc, Fire_Coord(which), WORLD_WEAPON, context);
			}
		}
	}
	return(bullet);
}


/// <summary>
/// Is this a garrisoned civilian structure whose occupants fire out of it?
/// </summary>
bool BuildingClass::Is_Garrison_Firing(void) const
{
	return(Class != NULL && Class->CanBeOccupied && Class->CanOccupyFire && Cargo.How_Many() > 0);
}


/// <summary>
/// Weapon range of a garrisoned structure: 120% of the occupant weapon's range (the shooter
/// taking its shot, otherwise the longest reaching occupant).
/// </summary>
int BuildingClass::Weapon_Range(int which) const
{
	if (which == 0 && Is_Garrison_Firing()) {
		return(Garrison_Range(Get_Class_Weapon_Data(0)->Weapon));
	}
	return(BASECLASS::Weapon_Range(which));
}


/// <summary>
/// Range check for a garrisoned structure. Each occupant reaches 120% of its weapon's range,
/// measured from the structure's center (plus the usual allowance for a target building's
/// size). With no shooter selected, the target counts as in range if any occupant reaches it.
/// </summary>
bool BuildingClass::In_Range(AbstractClass * target, int which) const
{
	if (target == NULL || which != 0 || !Is_Garrison_Firing()) {
		return(BASECLASS::In_Range(target, which));
	}

	Coord coord = Center_Coord();
	Coord tcoord = target->Center_Coord();
	int dist = (coord - tcoord).Length();
	int bonus = 0;
	BuildingClass const * building = target->As_BuildingClass();
	if (building != NULL) {
		bonus = (building->Class->Width() + building->Class->Height()) * (CELL_LEPTON_W / 4);
	}

	for (ObjectClass const * o = Cargo.Attached_Object(); o != NULL; o = o->Next) {
		if (o->RTTI != RTTI_INFANTRY) continue;
		InfantryClass const * inf = static_cast<InfantryClass const *>(o);
		if (GarrisonShooterHost == this && GarrisonShooter != NULL && inf != GarrisonShooter) continue;
		WeaponTypeClass const * weapon = Garrison_Occupant_Weapon(inf);
		if (weapon == NULL) continue;
		if (weapon->MinimumRange != 0 && dist < weapon->MinimumRange) continue;
		int range = Garrison_Range(weapon) - CELL_LEPTON / 3 + bonus;
		if (dist <= range) {
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Attack handling for a garrisoned structure: every occupant is one shooter. The occupants
/// are walked in cargo order and each one that has re-armed and can reach the target fires
/// its own occupy weapon from its own spot on the structure. Each soldier's re-arm countdown
/// is kept in that soldier's own (saved) Arm timer and its burst position in its own
/// BurstIndex, so no new structure state is needed and every peer fires the same shots in
/// the same order.
/// </summary>
/// <returns>Returns with the number of game frames to delay before calling again.</returns>
int BuildingClass::Garrison_Fire_AI(void)
{
	if (TarCom == NULL) {
		Assign_Target(NULL);
		Assign_Mission(MISSION_GUARD);
		Commence();
		return(1);
	}

	IsReadyToCommence = true;

	bool any_reaches = false;
	double const firepower_bias = FirepowerBias;
	int const burst_index = BurstIndex;
	int slot = 0;

	for (ObjectClass * o = Cargo.Attached_Object(); o != NULL && TarCom != NULL; o = o->Next, slot++) {
		if (o->RTTI != RTTI_INFANTRY) continue;
		InfantryClass * inf = static_cast<InfantryClass *>(o);

		GarrisonShooterHost = this;
		GarrisonShooter = inf;
		GarrisonShooterSlot = slot;

		/*
		**	The structure's own re-arm timer plays no part in garrison fire; the soldier's
		**	timer below is what paces each shooter.
		*/
		Arm = 0;
		FireErrorType fire = Can_Fire(TarCom, 0);

		if (fire == FIRE_CLOAKED) {
			Do_Uncloak();
			fire = Can_Fire(TarCom, 0);
		}

		if (fire == FIRE_OK) {
			any_reaches = true;
			if (inf->Arm == 0) {

				/*
				**	The soldier's veterancy drives its firepower (and, through Rearm_Delay, its
				**	rate of fire); its burst position travels with it.
				*/
				if (inf->Has_Ability(ABILITY_FIREPOWER) && !Has_Ability(ABILITY_FIREPOWER)) {
					FirepowerBias = VeteranLogic::Firepower_Bias(firepower_bias, Rule->VeteranCombat);
				}
				BurstIndex = inf->BurstIndex;
				Coord const aimed = TarCom->Center_Coord();
				BulletClass const * const shot = Fire_At(TarCom, 0);
				FirepowerBias = firepower_bias;

				// The shot may have brought the structure down or emptied it: go on only while the soldier is inside.
				if (!Has_Passenger(inf)) {
					break;
				}
				if (shot != NULL) {
					inf->Arm = (int)Arm;
					Garrison_Note_Shot(this, aimed, Garrison_Occupant_Weapon(inf));
				}
				inf->BurstIndex = BurstIndex;
			}
		} else if (fire == FIRE_REARM || fire == FIRE_BUSY || fire == FIRE_FACING) {
			any_reaches = true;
		}
	}

	GarrisonShooterHost = NULL;
	GarrisonShooter = NULL;
	GarrisonShooterSlot = 0;
	BurstIndex = burst_index;
	Arm = 0;

	if (TarCom != NULL && !any_reaches) {
		Assign_Target(NULL);
		Assign_Mission(MISSION_GUARD);
		Commence();
	}
	return(1);
}


/// <summary>
/// Shares a kill made by a garrisoned structure among the soldiers inside it, so that
/// occupants gain experience for what they shoot. Each trainable occupant is credited an
/// equal share of the victim's value, in cargo order.
/// </summary>
/// <param name="points">The point value of the victim.</param>
/// <param name="victim_house">The house of the victim (allied kills earn nothing).</param>
void BuildingClass::Garrison_Credit_Kill(int points, HouseClass const * victim_house)
{
	if (!Is_Garrison_Firing() || victim_house == NULL) return;

	int count = 0;
	for (ObjectClass const * o = Cargo.Attached_Object(); o != NULL; o = o->Next) {
		if (o->Is_Techno() && static_cast<TechnoClass const *>(o)->TClass->IsTrainable) count++;
	}
	if (count == 0) return;

	int share = points / count;
	if (share <= 0) return;
	bool promoted = false;
	for (ObjectClass * o = Cargo.Attached_Object(); o != NULL; o = o->Next) {
		if (!o->Is_Techno()) continue;
		TechnoClass * techno = static_cast<TechnoClass *>(o);
		if (techno->TClass->IsTrainable && !victim_house->Is_Ally(techno->House)) {
			int cost = techno->TClass->Cost_Of(techno->House);
			if (cost > 0) {
				bool const was_veteran = techno->Veterancy.Is_Veteran();
				bool const was_elite = techno->Veterancy.Is_Elite();
				techno->Veterancy.Made_A_Kill(cost, share);
				if (techno->IsOwnedByPlayer && !was_elite && (techno->Veterancy.Is_Elite() || (!was_veteran && techno->Veterancy.Is_Veteran()))) {
					promoted = true;
				}
			}
		}
	}
	if (promoted) {
		Speak(VOX_CRATE_VETERAN);
	}
}


/***********************************************************************************************
 * BuildingClass::Max_Occupants -- Maximum garrison passenger capacity.                        *
 *=============================================================================================*/
int BuildingClass::Max_Occupants(void) const
{
	if (Class != NULL && Class->MaxNumberOccupants > 0) {
		return(Class->MaxNumberOccupants);
	}
	return(5);
}


/***********************************************************************************************
 * BuildingClass::Evacuate_Garrison -- Evacuate all occupants and revert ownership to neutral. *
 *=============================================================================================*/
void BuildingClass::Evacuate_Garrison(void)
{
	Eject_Garrison(true);
}


/// <summary>
/// Is this occupant mission-critical (GarrisonHold::Is_Critical)? A trigger watches it die when its
/// tag carries a trigger with a destroyed event. An occupant God mode covers is kept the same way, so
/// a breach or a fall puts it out instead of killing it. Reads synced state only.
/// </summary>
static bool Is_Critical_Occupant(FootClass const * foot)
{
	if (foot == NULL || foot->House == NULL) return(false);
	if (Cheats::Spares(foot)) return(true);
	if (Session.Type != GAME_NORMAL) return(false);
	HouseClass const * house = foot->House;
	bool watched = false;
	if (foot->Tag != NULL) {
		for (TriggerClass const * trigger = foot->Tag->Trigger; trigger != NULL && !watched; trigger = trigger->LinkedTo) {
			if (trigger->Class == NULL) continue;
			for (TEventClass const * event = trigger->Class->FirstEvent; event != NULL; event = event->Next) {
				if (event->Event == TEVENT_DESTROYED || event->Event == TEVENT_DESTROYED_ANY || event->Event == TEVENT_DESTROYED_ANY_X) {
					watched = true;
					break;
				}
			}
		}
	}
	return(GarrisonHold::Is_Critical(true, house->IsHuman || house->IsPlayerControl, house->IsPlayerControl && !house->IsHuman, watched));
}


/// <summary>
/// Finds the house an emptied civilian structure reverts to.
/// The scenario house list is scanned in its fixed order (never by pointer), so every
/// peer picks the same house. The Neutral house is preferred, then any civilian-side
/// house, then Special. NULL means the scenario has none of them.
/// </summary>
static HouseClass * Find_Garrison_Revert_House(void)
{
	HouseClass * civilian = NULL;
	HouseClass * special = NULL;
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * housep = Houses[index];
		if (housep == NULL || housep->Class == NULL) continue;
		if (housep->Class->House == HOUSE_NEUTRAL || stricmp(housep->Class->IniName, "Neutral") == 0) {
			return(housep);
		}
		if (civilian == NULL && housep->Class->Side == SIDE_CIVILIAN) {
			civilian = housep;
		}
		if (special == NULL && stricmp(housep->Class->IniName, "Special") == 0) {
			special = housep;
		}
	}
	return(civilian != NULL ? civilian : special);
}


/// <summary>
/// Converts a destroyed LeaveRubble structure into permanent non-interactive rubble that stays
/// occupying its footprint cells so building and vehicles remain blocked while infantry may pass.
/// </summary>
void BuildingClass::Turn_Into_Rubble(void)
{
	if (IsRubble) {
		return;
	}

	// Capture the falling building before IsRubble flips the drawn frame.
	if (!IsInLimbo) {
		CollapseFX::Building_Removed(*this);
	}

	if (LightSource != NULL) {
		LightSource->Disable(false);
		delete LightSource;
		LightSource = NULL;
	}

	if (Class != NULL && Class->IsLaserFencePost) {
		Update_Laser_Fence_Connections(false);
	}

	if (!ScenarioInit && Class != NULL) {
		if (Class->IsSensorArray) {
			Disable_Sensor_Array();
		}
		if (!Considered_Vehicle()) {
			Release_Base_Area();
		}
	}

	if (GameActive && House != NULL && House->Is_Threat_Node_Host(this)) {
		House->Threat_Node_Lost(false);
	}

	if (BuildingLight != NULL) {
		BuildingLight->Delete_Me();
		BuildingLight = NULL;
	}

	End_Anim(BANIM_ALL);
	delete Factory;
	Factory = NULL;

	if (IsRadarTracked) {
		Radar_Untrack();
	}

	if (House != NULL) {
		House->Active_Remove(this);
		House->Tracking_Remove(this);
		House->IsRecalcNeeded = true;
		House->RecalcPower = true;
		House->RecalcRadar = true;
		House->Recalc_Center();
		UrbanDirector::Mark_Base_Dirty(House, PositionCell, false);
		House->Invalidate_Base_Node_Position(this);
		House->Update_Present_Super_Weapons();
		if (Rule != NULL && Rule->SpyEffects && Class != NULL && Class->IsRadar && SpiedBy != 0) {
			Recalc_Radar_Spied(House, this);
		}
		Adjust_House_Power(House);
		if (House == PlayerPtr) {
			Map.PowerClass::IsToRedraw = true;
			Map.Flag_To_Redraw();
		}
	}

	HouseClass * neutral = Find_Garrison_Revert_House();
	if (neutral != NULL) {
		House = neutral;
	}

	if (IsSelected) {
		Unselect();
	}
	Detach_This_From_All(this, false);

	IsRubble = true;
	Strength = 0;
	LastStrength = 0;
	CountDown = 0;
	BState = BSTATE_IDLE;
	QueueBState = BSTATE_NONE;
	Mission = MISSION_SLEEP;
	MissionQueue = MISSION_NONE;
	IsOn = false;
	IsPoweredOn = false;
	IsToRebuild = false;
	IsToRepair = false;
	IsRepairing = false;
	IsAllowedToSell = false;
	IsReadyToCommence = false;
	IsWrenchVisible = false;
	IsGoingToBlow = false;
	IsCharging = false;
	IsCharged = false;
	IsDamagedAnims = false;
	IsTargetOrdered = false;
	IsIonHijacked = false;
	Cloak = UNCLOAKED;
	TranslucencyLevel = 0;
	SpiedBy = 0;

	Mark(MARK_CHANGE);
	if (TacticalMap != NULL) {
		TacticalMap->Register_Dirty_Area(Get_Render_Rect());
	}
}


/// <summary>
/// Can the given object garrison this structure right now?
/// Shared by the mouse cursor query (InfantryClass::What_Action) and the radio protocol
/// (RADIO_CAN_LOAD / RADIO_IM_IN) so both always agree. Pure query: no side effects.
/// </summary>
/// <returns>0 = refused, 1 = may enter, 2 = may enter by breaching an enemy garrison.</returns>
int BuildingClass::Garrison_Entry_Type(TechnoClass const * occupant) const
{
	if (IsRubble || occupant == NULL || Class == NULL || !Class->CanBeOccupied) return(0);
	if (!IsActive || IsInLimbo || Strength <= 0 || House == NULL) return(0);
	if (occupant->RTTI != RTTI_INFANTRY) return(0);

	InfantryClass const * inf = static_cast<InfantryClass const *>(occupant);
	if (inf->Class == NULL || inf->House == NULL) return(0);
	if (!inf->Class->IsOccupier && !inf->Class->IsAssaulter) return(0);
	if (Mission == MISSION_DECONSTRUCTION || BState == BSTATE_CONSTRUCTION) return(0);
	if (HealthRatio <= Rule->ConditionRed) return(0);

	/*
	**	Enemy-held garrison: only an assaulter may go in (and clears it out).
	*/
	bool const unheld = GarrisonHold::Is_Unheld(Is_Neutral_Or_Special_House(House), Cargo.How_Many());
	return(GarrisonHold::Entry_Type(unheld, House->Is_Ally(occupant), Cargo.How_Many(), Max_Occupants(), inf->Class->IsOccupier, inf->Class->IsAssaulter));
}


/// <summary>
/// Puts every occupant back on the map in the free cells bordering the structure.
/// Cells are tried in a fixed order (foundation list, then facings) so every peer places
/// the same soldier in the same spot. Anyone who cannot be placed stays inside (a dying
/// structure then kills them through Kill_Cargo), except a mission-critical occupant, who
/// is placed in the nearest free cell further out.
/// </summary>
/// <param name="revert_owner">Hand an empty structure back to its neutral owner?</param>
/// <param name="critical_only">Put out only the mission-critical occupants?</param>
void BuildingClass::Eject_Garrison(bool revert_owner, bool critical_only)
{
	if (Class == NULL || !Class->CanBeOccupied) return;

	if (Cargo.How_Many() > 0) {

		/*
		**	Collect the distinct cells that touch the foundation.
		*/
		enum { MAX_EXITS = 64 };
		Cell exits[MAX_EXITS];
		int exitcount = 0;
		Cell base = Get_Cell();
		Cell const * list = Class->Occupy_List(false);
		while (list != NULL && *list != REFRESH_EOL && exitcount < MAX_EXITS) {
			Cell fcell = base + *list++;
			for (FacingType face = FACING_N; face < FACING_COUNT && exitcount < MAX_EXITS; face++) {
				Cell adj = Adjacent_Cell(fcell, face);
				if (!Map.In_Local_Radar(adj)) continue;
				CellClass const & cref = Map[adj];
				if (cref.Cell_Building() != NULL) continue;
				bool dup = false;
				for (int i = 0; i < exitcount; i++) {
					if (exits[i] == adj) {
						dup = true;
						break;
					}
				}
				if (!dup) exits[exitcount++] = adj;
			}
		}

		FootClass * stuck[32];
		int stuckcount = 0;
		int next = 0;

		while (Cargo.Is_Something_Attached()) {
			FootClass * passenger = Cargo.Detach_Object();
			if (passenger == NULL) break;

			bool const critical = Is_Critical_Occupant(passenger);
			if (critical_only && !critical) {
				if (stuckcount < 32) {
					stuck[stuckcount++] = passenger;
					continue;
				}
				Cargo.Attach(passenger);
				break;
			}

			SpeedType speed = passenger->Techno_Type_Class()->Speed;
			bool placed = false;
			for (int tries = 0; tries < exitcount && !placed; tries++) {
				int idx = (next + tries) % exitcount;
				CellClass & cellref = Map[exits[idx]];
				if (cellref.IsUnderBridge) continue;
				if (!cellref.Is_Clear_To_Move(speed, true, false)) continue;
				Coord coord = Map.Closest_Free_Spot(cellref.Cell_Coord());
				FacingType face = FacingType(idx % FACING_COUNT);
				if (passenger->Unlimbo(coord, Facing_Dir(face))) {
					placed = true;
					next = idx + 1;
				}
			}
			if (!placed && critical) {
				Cell const spot = Map.Nearby_Location(base, speed, -1, MZONE_NORMAL, false, Point2D(1, 1), false, false, false, false, base);
				if (spot != CELL_NONE && Map.In_Local_Radar(spot) && Map[spot].Cell_Building() == NULL) {
					placed = passenger->Unlimbo(Map.Closest_Free_Spot(Map[spot].Cell_Coord()), Facing_Dir(FACING_S));
				}
			}

			if (placed) {
				passenger->Assign_Target(NULL);
				passenger->Assign_Destination(NULL);
				passenger->Assign_Mission(MISSION_GUARD);
				passenger->Commence();
			} else if (stuckcount < 32) {
				stuck[stuckcount++] = passenger;
			} else {
				Cargo.Attach(passenger);
				break;
			}
		}

		for (int i = 0; i < stuckcount; i++) {
			Cargo.Attach(stuck[i]);
		}
		Mark(MARK_CHANGE);
	}

	if (Cargo.How_Many() == 0) {
		Assign_Target(NULL);
		if (revert_owner) {
			HouseClass * neutral = Find_Garrison_Revert_House();
			if (neutral != NULL && House != neutral) {
				GarrisonTransferScope transfer;
				Captured(neutral);
			}
		}
		Assign_Mission(MISSION_GUARD);
	}
}


bool BuildingClass::Eject_Passenger(FootClass * passenger)
{
	if (passenger == NULL || Class == NULL || !Class->CanBeOccupied || !IsActive || IsInLimbo || Strength <= 0 || IsTethered) {
		return(false);
	}
	if (Mission == MISSION_CONSTRUCTION || Mission == MISSION_DECONSTRUCTION) {
		return(false);
	}
	if (GarrisonShooterHost == this && GarrisonShooter != NULL) {
		return(false);
	}
	if (!Has_Passenger(passenger)) {
		return(false);
	}

	enum { MAX_EXITS = 64 };
	Cell exits[MAX_EXITS];
	int exitcount = 0;
	Cell const base = Get_Cell();
	Cell const * list = Class->Occupy_List(false);
	while (list != NULL && *list != REFRESH_EOL && exitcount < MAX_EXITS) {
		Cell const fcell = base + *list++;
		for (FacingType face = FACING_N; face < FACING_COUNT && exitcount < MAX_EXITS; face++) {
			Cell const adj = Adjacent_Cell(fcell, face);
			if (!Map.In_Local_Radar(adj)) continue;
			if (Map[adj].Cell_Building() != NULL) continue;
			bool dup = false;
			for (int i = 0; i < exitcount; i++) {
				if (exits[i] == adj) {
					dup = true;
					break;
				}
			}
			if (!dup) exits[exitcount++] = adj;
		}
	}

	Cargo.Detach(passenger);
	SpeedType const speed = passenger->Techno_Type_Class()->Speed;
	bool placed = false;
	for (int idx = 0; idx < exitcount && !placed; idx++) {
		CellClass & cellref = Map[exits[idx]];
		if (cellref.IsUnderBridge) continue;
		if (!cellref.Is_Clear_To_Move(speed, true, false)) continue;
		Coord const coord = Map.Closest_Free_Spot(cellref.Cell_Coord());
		FacingType const face = FacingType(idx % FACING_COUNT);
		if (passenger->Unlimbo(coord, Facing_Dir(face))) {
			placed = true;
		}
	}
	if (!placed && Is_Critical_Occupant(passenger)) {
		Cell const spot = Map.Nearby_Location(base, speed, -1, MZONE_NORMAL, false, Point2D(1, 1), false, false, false, false, base);
		if (spot != CELL_NONE && Map.In_Local_Radar(spot) && Map[spot].Cell_Building() == NULL) {
			placed = passenger->Unlimbo(Map.Closest_Free_Spot(Map[spot].Cell_Coord()), Facing_Dir(FACING_S));
		}
	}
	if (!placed) {
		Cargo.Attach(passenger);
		return(false);
	}

	TechnoClass::Play_Transport_Sound(this, false);
	passenger->Assign_Target(NULL);
	passenger->Assign_Destination(NULL);
	passenger->Assign_Mission(MISSION_GUARD);
	passenger->Commence();
	Mark(MARK_CHANGE);

	if (Cargo.How_Many() == 0) {
		Assign_Target(NULL);
		HouseClass * neutral = Find_Garrison_Revert_House();
		if (neutral != NULL && House != neutral) {
			GarrisonTransferScope transfer;
			Captured(neutral);
		}
		Assign_Mission(MISSION_GUARD);
	}
	return(true);
}


/// <summary>
/// Passes the warhead's GarrisonDamage share of a raw hit on this building to every occupant,
/// through the occupant's own armour, house and veteran armour; a Tiberium-healing warhead heals
/// the occupants Tiberium is kind to instead. An occupant it kills is credited to source and
/// removed; an emptied building reverts to neutral as after an assault.
/// </summary>
void BuildingClass::Hurt_Garrison(int damage, WarheadTypeClass const * warhead, TechnoClass * source)
{
	if (damage <= 0 || warhead == NULL || warhead->GarrisonDamage <= 0 || Class == NULL || !Class->CanBeOccupied || Cargo.How_Many() == 0) return;

	// Garrison_Fire_AI still points at an occupant while it takes its shot.
	if (GarrisonShooterHost == this && GarrisonShooter != NULL) return;

	// What spares an object on the map (TechnoClass::Take_Damage) spares an occupant too.
	if (source != NULL && GameModes::Truce_Between(source->House, House)) return;

	enum { MAX_HELD = 64 };
	FootClass * held[MAX_HELD];
	int count = 0;
	for (ObjectClass * object = Cargo.Attached_Object(); object != NULL && object->Is_Foot() && count < MAX_HELD; object = object->Next) {
		held[count++] = static_cast<FootClass *>(object);
		if (count >= Cargo.How_Many()) break;
	}

	bool killed = false;
	bool spared = false;
	for (int i = 0; i < count; i++) {
		FootClass * foot = held[i];
		if (foot->Strength <= 0 || foot->Class_Of()->IsImmune) continue;
		int const max_strength = (int)foot->Techno_Type_Class()->MaxStrength;
		int const armoured = Modify_Damage(damage, warhead, foot->Class_Of()->Armor, 0);
		if (armoured <= 0) continue;

		if (warhead->TiberiumFriendlyHeal > 0 && foot->Is_Tiberium_Friendly()) {
			int const heal = std::max(1, (int)(armoured * warhead->GarrisonDamage * warhead->TiberiumFriendlyHeal / warhead->DamageSplit + 0.5));
			foot->Strength = std::min(max_strength, foot->Strength + heal);
			continue;
		}

		if (Cheats::Is_On(foot->House, CHEAT_GOD_MODE)) continue;
		double share = armoured * warhead->GarrisonDamage / (foot->House->ArmorBias * foot->ArmorBias * warhead->DamageSplit);
		if (foot->Has_Ability(ABILITY_STRONGER)) {
			share = VeteranLogic::Armor_Share(share, Rule->VeteranArmor);
		}
		int const hurt = std::max(1, (int)(share + 0.5));
		if (hurt < foot->Strength) {
			foot->Strength -= hurt;
			continue;
		}

		// A mission-critical occupant is not killed inside: it is left at its last point and put out.
		if (Is_Critical_Occupant(foot)) {
			foot->Strength = 1;
			spared = true;
			continue;
		}

		Cargo.Detach(foot);
		foot->Remove_From_Team();
		foot->Record_The_Kill(source);
		delete foot;
		killed = true;
	}

	if (spared) {
		Eject_Garrison(false, true);
	}
	if (killed || spared) {
		Mark(MARK_CHANGE);
		if (Cargo.How_Many() == 0) {
			Eject_Garrison(true);
		}
	}
}


/// <summary>
/// Re-arm delay. While a garrison occupant takes its shot (Garrison_Fire_AI), the delay is
/// that soldier's: its occupy weapon's burst delay or ROF, scaled by the house ROF bias and
/// by the soldier's own veteran rate-of-fire ability. Otherwise the normal rules apply.
/// </summary>
int BuildingClass::Rearm_Delay(int which) const
{
	if (which == 0 && GarrisonShooterHost == this && GarrisonShooter != NULL && Is_Garrison_Firing()) {
		WeaponTypeClass const * weapon = Get_Class_Weapon_Data(0)->Weapon;
		if (weapon == NULL) {
			return(1);
		}
		if (BurstIndex < weapon->Burst) {
			int delay = -1;
			if (BurstIndex > 0 && BurstIndex <= 4) {
				delay = weapon->BurstDelay[BurstIndex - 1];
			}
			if (delay == -1) delay = Random_Pick(3, 5);
			return(delay);
		}
		int delay = weapon->ROF * House->ROFBias + Random_Pick(0, 2);
		if (GarrisonShooter->Has_Ability(ABILITY_ROF)) {
			delay = VeteranLogic::Rof_Delay(delay, Rule->VeteranROF);
		}
		return(std::max(delay, 1));
	}
	return(BASECLASS::Rearm_Delay(which));
}


/***********************************************************************************************
 * BuildingClass::Draw_Pips -- Draw occupant pips in owning house color when selected.         *
 *=============================================================================================*/
void BuildingClass::Draw_Pips(Point2D const & bottomleft, Point2D const & center, Rect const & rect) const
{
	if (IsRubble) return;

	if (Class != NULL && Class->CanBeOccupied && Cargo.How_Many() > 0) {
		/*
		**	The garrison marker (per-occupant pips) is drawn
		**	permanently by Draw_Overlays whenever the structure is occupied, so the
		**	selection-time pip row would only duplicate it.
		*/
		return;
	}
	BASECLASS::Draw_Pips(bottomleft, center, rect);
}


/// <summary>
/// Does this building have a turret?
/// An upgrade can bring a turret with it, so this routine considers both the
/// building's own type and everything that has been plugged into it.
/// </summary>
bool BuildingClass::Is_Turret_Equipped(void) const
{
	if (Class->IsTurretEquipped) {
		return(true);
	}
	if (UpgradeLevel != 0) {
		for (int i = 0; i < UpgradeLevel; i++) {
			if (Upgrades[i] != NULL && Upgrades[i]->IsTurretEquipped) {
				return(true);
			}
		}
	}
	return(false);
}


/// <summary>
/// Links this laser fence post up with its neighbors.
/// This routine runs a fence out in each of the four cardinal directions and then
/// switches the post on.
/// </summary>
/// <param name="rise">Laid during play: only toward finished posts, and the new sections rise
/// before the run may go live (laserfence.h). Otherwise laid complete, as at scenario start.</param>
void BuildingClass::Init_Laser_Fence(bool rise)
{
	if (!ScenarioInit && Class->IsLaserFencePost) {
		if (IsActive && !IsInLimbo) {
			Connect_Laser_Fence(FACING_N, rise);
			Connect_Laser_Fence(FACING_E, rise);
			Connect_Laser_Fence(FACING_S, rise);
			Connect_Laser_Fence(FACING_W, rise);
			Toggle_Laser_Fence_Post(true);
		}
	}
}


/// <summary>
/// Reports how far this laser fence post is in its life, for linking runs (laserfence.h).
/// </summary>
LaserFence::PostState BuildingClass::Laser_Fence_Post_State(void) const
{
	return(LaserFence::State_Of(Mission == MISSION_DECONSTRUCTION, HasOpened, BState == BSTATE_CONSTRUCTION || Mission == MISSION_CONSTRUCTION));
}


/// <summary>
/// Counts down a rising laser fence section. Once it has risen, the post at one end of its run
/// re-evaluates the run, which goes live when no section in it is still rising and both posts
/// are operational.
/// </summary>
void BuildingClass::Laser_Fence_Rise_AI(void)
{
	IsToDisplay = true;
	if (--LaserFenceRise > 0) {
		return;
	}

	int const axis = PrimaryFacing.Current().As_Axis();
	Cell const origin = Center_Coord().As_Cell();
	FacingType const ends[2] = { (FacingType)axis, (FacingType)(axis | FACING_180) };
	for (FacingType const dir : ends) {
		Cell working_cell = origin;
		for (int i = 0; i < MAP_CELL_W; i++) {
			working_cell = Adjacent_Cell(working_cell, dir);
			if (!Map.In_Radar(working_cell)) break;
			BuildingClass * building = Map[working_cell].Cell_Building();
			if (building == NULL || building->Owner() != Owner()) break;
			if (building->Class->IsLaserFencePost) {
				building->Toggle_Laser_Fence_Post(false);
				return;
			}
			if (!building->Class->IsLaserFence || building->PrimaryFacing.Current().As_Axis() != axis) break;
		}
	}
}


/// <summary>
/// Finds the posts at the two ends of this laser fence section's run: [0] toward -X or -Y, [1] toward +X or +Y
/// (laserfence.h Low_End, High_End), each with the number of sections between this one and it.
/// </summary>
void BuildingClass::Laser_Fence_Run_Ends(BuildingClass const * posts[2], int gaps[2]) const
{
	int const axis = PrimaryFacing.Current().As_Axis();
	Cell const origin = Center_Coord().As_Cell();
	FacingType const ends[2] = { (FacingType)LaserFence::Low_End(axis), (FacingType)LaserFence::High_End(axis) };
	for (int e = 0; e < 2; e++) {
		posts[e] = NULL;
		gaps[e] = 0;
		Cell working_cell = origin;
		for (int i = 0; i < MAP_CELL_W; i++) {
			working_cell = Adjacent_Cell(working_cell, ends[e]);
			if (!Map.In_Radar(working_cell)) break;
			BuildingClass const * building = Map[working_cell].Cell_Building();
			if (building == NULL || building->Owner() != Owner()) break;
			if (building->Class->IsLaserFencePost) {
				posts[e] = building;
				break;
			}
			if (!building->Class->IsLaserFence || building->PrimaryFacing.Current().As_Axis() != axis) break;
			gaps[e]++;
		}
	}
}


/// <summary>
/// Whether both posts of a rising run are powered, so its beam charges (presentation only).
/// </summary>
static bool Laser_Fence_Charged(BuildingClass const * const posts[2])
{
	return(posts[0] != NULL && posts[1] != NULL
		&& posts[0]->Is_Powered_On() && posts[0]->IsPoweredOn && posts[1]->Is_Powered_On() && posts[1]->IsPoweredOn);
}


/// <summary>
/// Draws a laser fence section that is still rising (presentation only; laserfence.h Rise_Look):
/// the slack track fades in from the posts outward, then the beam charges up.
/// </summary>
/// <returns>Returns false, drawing nothing, when the section is not rising.</returns>
bool BuildingClass::Laser_Fence_Rise_Draw(ShapeSet const * shapefile, Point2D const & drawpoint, Rect const & cliprect, int brightness) const
{
	if (!Class->IsLaserFence || LaserFenceRise <= 0 || shapefile == NULL) {
		return(false);
	}

	int const axis = PrimaryFacing.Current().As_Axis();
	BuildingClass const * posts[2];
	int gaps[2];
	Laser_Fence_Run_Ends(posts, gaps);

	int const near_gap = (posts[0] != NULL && (posts[1] == NULL || gaps[0] <= gaps[1])) ? gaps[0] : gaps[1];
	int const half = (gaps[0] + gaps[1] + 2) / 2;
	LaserFence::RiseLook const look = LaserFence::Rise_Look(LaserFenceRise, LaserFence::RISE_FRAMES, near_gap + 1, half);

	static ShapeFlags_Type const _level_flags[5] = { SHAPE_NORMAL, SHAPE_TRANSLUCENT75, SHAPE_TRANSLUCENT50, SHAPE_TRANSLUCENT25, SHAPE_NORMAL };
	if (look.Track > 0) {
		Techno_Draw_Object(shapefile, Shape_Number(), drawpoint, cliprect, DIR_N, 256, -1 - TacticalMap->Z_Lepton_To_Pixel(Height), ZGRAD_GROUND, look.Track == 4, brightness, NULL, 0, Point2D(0, 0), SHAPE_NORMAL, _level_flags[look.Track]);
	}

	if (look.Beam > 0 && Laser_Fence_Charged(posts)) {
		int const frame = LaserFence::Live_Frame(axis == (FACING_E & 3), gaps[0] == 0, gaps[1] == 0);
		Techno_Draw_Object(shapefile, frame, drawpoint, cliprect, DIR_N, 256, Class->NormalZAdjust - TacticalMap->Z_Lepton_To_Pixel(Height), ZGRAD_90DEG, false, brightness, NULL, 0, Point2D(0, 0), SHAPE_NORMAL, _level_flags[look.Beam]);
	}
	return(true);
}


/// <summary>
/// How strongly a rising laser fence section's beam glows (presentation only; laserfence.h Rise_Glow): 0 while
/// its track grows in or while a post of its run is unpowered, then growing with the beam's charge.
/// </summary>
/// <param name="into">How far into the current game frame the picture is, 0..1.</param>
float BuildingClass::Laser_Fence_Rise_Glow(float into) const
{
	if (!Class->IsLaserFence || LaserFenceRise <= 0) {
		return(0.0f);
	}
	float const glow = LaserFence::Rise_Glow(LaserFenceRise, LaserFence::RISE_FRAMES, into);
	if (glow <= 0.0f) {
		return(0.0f);
	}
	BuildingClass const * posts[2];
	int gaps[2];
	Laser_Fence_Run_Ends(posts, gaps);
	return(Laser_Fence_Charged(posts) ? glow : 0.0f);
}


/// <summary>
/// Notes which sides of this fence post carry fence, and clears those runs away.
/// Use this routine when the post is about to change state. The sides it records are
/// what allows the fence to be laid down again afterwards.
/// </summary>
/// <param name="explode">Should the fence segments be blown up rather than quietly
/// removed?</param>
void BuildingClass::Update_Laser_Fence_Connections(int explode)
{
	if (!ScenarioInit && Class->IsLaserFencePost) {
		bool do_explode = false;
		if (explode == (int)true) {
			do_explode = true;
		}
		FacingType dir = FACING_N;
		Cell origin = Center_Coord().As_Cell();

		static int _facing_bits[] = { 1 << 0, 1 << 1, 1 << 2, 1 << 3 };

		for (int i = 0; i < ARRAY_SIZE(_facing_bits); i++) {
			Cell adjacent = Adjacent_Cell(origin, dir);
			BuildingClass * building = Map[adjacent].Cell_Building();
			if (building != NULL && building->Class->IsLaserFence) {
				if (Owner() == building->Owner()) {
					if ((building->PrimaryFacing.Current().As_Axis()) == (dir & 3)) {
						LaserFenceFrame |= _facing_bits[i];
						Disconnect_Laser_Fence(dir, do_explode);
					}
				}
			}
			dir = Facing_Add(dir, FACING_90);
		}
	}
}


/// <summary>
/// Finds the friendly laser fence post lying in the direction specified.
/// This routine is used to discover which post this one should be linked with. The
/// search can be required to follow unbroken fence, so that a post beyond a gap is not
/// mistaken for a neighbor.
/// </summary>
/// <param name="dir">The direction to search in.</param>
/// <param name="connected">Must the search stop at the first break in the fence?</param>
/// <param name="xrange">How many cells to search; a negative value means this post's
/// own range.</param>
/// <returns>Returns with a pointer to the fence post found, or NULL if none.</returns>
BuildingClass * BuildingClass::Find_Laser_Fence_Post(FacingType dir, bool connected, int xrange)
{
	int range = 1;

	if (xrange < 0) {
		if (Class->IsLaserFencePost) {
			range = Class->ThreatRange >> 8;
			range = std::max(range, 1);
		}
	} else {
		range = xrange;
	}

	unsigned face = (unsigned)dir % 4;
	Cell working_cell = Center_Coord().As_Cell();
	BuildingClass * result = NULL;

	for (int i = 0; i < range; i++) {
		working_cell = Adjacent_Cell(working_cell, dir);
		BuildingClass * building = Map[working_cell].Cell_Building();

		if (building) {
			if (building->Class->IsLaserFencePost) {
				if (Owner() == building->Owner()) {
					result = building;
				}
			}

			if (!connected) break;
			if (!building->Class->IsLaserFence)	break;
			if (Owner() != building->Owner()) break;
			if ((building->PrimaryFacing.Current().As_Axis()) != (int)face) break;
		}
	}

	return(result);
}


/// <summary>
/// Initializes the laser fences for every building in play.
/// Use this routine to bring every laser fence post on the map into a connected state
/// in one sweep.
/// </summary>
void BuildingClass::Init_All_Laser_Fences(void)
{
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass * building = Buildings[i];
		if (building != NULL && building->Class->IsLaserFencePost) {
			building->Init_Laser_Fence(false);
		}
	}
}


/// <summary>
/// Builds a laser fence run toward the neighboring post.
/// This routine fills the gap between this fence post and the friendly post lying in
/// the direction specified. Fence segments are created cell by cell, and any tiberium
/// or veins caught underneath them is burned away. If a segment cannot be placed, the
/// whole run is torn down again.
/// </summary>
/// <param name="dir">The direction of the neighboring fence post to link with.</param>
/// <param name="rise">Laid during play: the neighbor must have finished building, and the new
/// sections rise before the run may go live (laserfence.h).</param>
void BuildingClass::Connect_Laser_Fence(FacingType dir, bool rise)
{
	BuildingClass * building;

	if (!ScenarioInit && Class->IsLaserFencePost) {
		int range;
		if (Class->IsLaserFencePost) {
			range = Class->ThreatRange >> 8;
			range = std::max(range, 1);
		} else {
			range = 1;
		}

		BuildingClass * post = Find_Laser_Fence_Post(dir, false, -1);
		if (post != NULL && LaserFence::May_Link(post->Laser_Fence_Post_State(), rise)) {
			int fenceid;
			for (fenceid = 0; fenceid < BuildingTypes.Count(); fenceid++) {
				if (BuildingTypes[fenceid]->IsLaserFence) {
					break;
				}
			}

			if (fenceid < BuildingTypes.Count()) {
				Cell working_cell = Center_Coord().As_Cell();
				while (range > 0) {
					working_cell = Adjacent_Cell(working_cell, dir);
					building = Map[working_cell].Cell_Building();
					if (building == post) break;

					building = (BuildingClass *)BuildingTypes[fenceid]->Create_One_Of(Owner_HouseClass());
					if (!building->Unlimbo(Coord(working_cell), DirType((FacingType)(dir & 3)).As_Dir256())) {
						delete building;
						Disconnect_Laser_Fence(dir, false);
						return;
					}
					if (rise) {
						building->LaserFenceRise = LaserFence::RISE_FRAMES;
					}
				}

				working_cell = Center_Coord().As_Cell();
				do {
					CellClass * cptr = &Map[working_cell];
					if (cptr->Tiberium_Type_Here() != TIBERIUM_NONE) {
						cptr->Reduce_Tiberium(12);
					}
					if (cptr->Overlay == OVERLAY_VEINS) {
						cptr->Reduce_Weed();
					}
					working_cell = Adjacent_Cell(working_cell, dir);
					building = Map[working_cell].Cell_Building();
				} while (building != post);
			}
		}
	}
}


/// <summary>
/// Removes the laser fence run lying in the direction specified.
/// This routine is used when a fence post loses one of its links. The segments
/// between this post and its neighbor are either quietly removed or destroyed in a
/// suitably spectacular fashion.
/// </summary>
/// <param name="dir">The direction of the fence run to remove.</param>
/// <param name="explode">Should the fence segments be destroyed rather than quietly
/// removed?</param>
void BuildingClass::Disconnect_Laser_Fence(FacingType dir, bool explode)
{
	if (Class->IsLaserFencePost) {
		int range = Class->ThreatRange >> 8;
		range = std::max(range, 1);
		unsigned face = (unsigned)dir % 4;
		Cell working_cell = Center_Coord().As_Cell();

		for (int i = 0; i < range; i++) {
			working_cell = Adjacent_Cell(working_cell, dir);
			BuildingClass * building = Map[working_cell].Cell_Building();

			if (building != NULL) {
				if (!building->Class->IsLaserFence) return;
				if (Owner() != building->Owner()) return;
				if ((building->PrimaryFacing.Current().As_Axis()) != (int)face) return;

				if (explode) {
					Coord coord = building->Center_Coord();
					Combat_Lighting(coord, building->Strength, Rule->C4Warhead, false);
					building->Take_Damage(building->Strength, 0, Rule->C4Warhead, NULL, true, true);
				} else {
					building->Delete_Me();
				}
			}
		}
	}
}


/// <summary>
/// Validates the laser fence segment occupying the cell specified.
/// This routine is used as something is placed onto the map beside a laser fence. The
/// run of fence leading away from the cell is followed, and unless it terminates in a
/// fence post the segment is removed rather than left dangling.
/// </summary>
/// <param name="cell">The cell holding the fence segment to check.</param>
void BuildingClass::Unlimbo_Laser_Fence_Helper(Cell const & cell)
{
	CellClass * cptr = &Map[cell];
	if (cptr != NULL) {
		BuildingClass * fence = cptr->Cell_Building();
		if (fence != NULL && fence->Class->IsLaserFence) {
			int facing = fence->PrimaryFacing.Current().As_Axis();
			BuildingClass * building = NULL;
			Cell old_cell = cell;

			/*
			 * Walk along the fence facing. A run that terminates in a friendly
			 * fence post keeps the new segment; a gap or a foreign building
			 * deletes it. The adjacent-cell compare is only a no-movement guard.
			 */
			Cell working_cell = Adjacent_Cell(old_cell, (FacingType)facing);
			while (working_cell != old_cell) {
				building = Map[working_cell].Cell_Building();
				if (building == NULL) {
					break;
				}
				if (building->Class->IsLaserFencePost) {
					building->Disconnect_Laser_Fence(FacingType(facing | FACING_180), false);
					break;
				}
				if (!building->Class->IsLaserFence) {
					building = NULL;
					break;
				}
				old_cell = working_cell;
				working_cell = Adjacent_Cell(old_cell, (FacingType)facing);
			}
			if (building == NULL) {
				fence->Delete_Me();
			}
		}
	}
}


/// <summary>
/// Clears the laser fence connections recorded for this post.
/// Use this routine to make the post forget which of its sides carry fence, so that
/// the connections may be worked out afresh.
/// </summary>
void BuildingClass::Init_Laser_Fence_Frame(void)
{
	if (!ScenarioInit && Class->IsLaserFencePost) {
		LaserFenceFrame = 0;
	}
}


/// <summary>
/// Raises or lowers the laser fences strung from this post.
/// This routine is used whenever the post's power or mission state changes. A fence run
/// that reaches another live post energizes; the rest go slack. Units, aircraft and
/// infantry caught in a fence as it energizes are destroyed.
/// </summary>
/// <param name="force">Should the fence be updated even when it already looks correct?</param>
void BuildingClass::Toggle_Laser_Fence_Post(bool force)
{
	if (Class->IsLaserFencePost && IsActive && !IsInLimbo) {

		int range = Class->ThreatRange >> 8;
		range = std::max(range, 1);

		/*
		 * The fence should be up only if this post is powered up, online, and
		 * not in the process of construction or deconstruction.
		 */
		bool on = false;
		if (Is_Powered_On() && IsPoweredOn && Mission != MISSION_DECONSTRUCTION && Mission != MISSION_CONSTRUCTION) {
			on = true;
		}

		FacingType dir = FACING_N;
		for (int i = 0; i < FACING_COUNT / 2; i++, dir = Facing_Add(dir, FACING_90)) {

			Cell working_cell = Adjacent_Cell(Center_Coord().As_Cell(), dir);
			BuildingClass * building = Map[working_cell].Cell_Building();
			int face = dir & 3;

			if (building == NULL) continue;
			if (!building->Class->IsLaserFence) continue;
			if (Owner() != building->Owner()) continue;
			if ((building->PrimaryFacing.Current().As_Axis()) != face) continue;

			BuildingClass * first = building;
			BuildingClass * last = building;

			/*
			 * Only toggle the fence if its current state disagrees with the
			 * desired state (or when forced).
			 */
			if (!force) {
				if (on) {
					if (building->LaserFenceFrame < 8) continue;
				} else {
					if (building->LaserFenceFrame >= 8) continue;
				}
			}

			BuildingClass * post = NULL;
			if (on) {
				post = Find_Laser_Fence_Post(dir, true, -1);
			}

			int first_frame = 12;
			int mid_frame = 12;
			int last_frame = 12;
			if (face == 2) {
				first_frame = 8;
				mid_frame = 8;
				last_frame = 8;
			}

			/*
			 * The fence only energizes if the post at the far end of this
			 * fence run is also powered up and online, and no section of the
			 * run is still rising (laserfence.h).
			 */
			bool risen = true;
			if (on && post != NULL) {
				Cell scan_cell = working_cell;
				BuildingClass const * scan = building;
				for (int index = 0; scan != NULL && index < range; index++) {
					if (!scan->Class->IsLaserFence || Owner() != scan->Owner() || scan->PrimaryFacing.Current().As_Axis() != face) break;
					if (scan->LaserFenceRise > 0) {
						risen = false;
						break;
					}
					scan_cell = Adjacent_Cell(scan_cell, dir);
					scan = Map[scan_cell].Cell_Building();
				}
			}

			bool post_on = false;
			if (on && risen && post != NULL && post->Is_Powered_On() && post->IsPoweredOn
					&& post->Mission != MISSION_DECONSTRUCTION && post->Mission != MISSION_CONSTRUCTION) {

				post_on = true;
				switch (dir) {
					case FACING_N:
						first_frame = 5;
						mid_frame = 4;
						last_frame = 6;
						break;

					case FACING_S:
						first_frame = 6;
						mid_frame = 4;
						last_frame = 5;
						break;

					case FACING_E:
						first_frame = 1;
						mid_frame = 0;
						last_frame = 2;
						break;

					case FACING_W:
						first_frame = 2;
						mid_frame = 0;
						last_frame = 1;
						break;

					default:
						break;
				}
			}

			int index = 0;
			while (building != NULL) {
				if (index >= range) break;
				if (!building->Class->IsLaserFence) break;
				if (Owner() != building->Owner()) break;
				if ((building->PrimaryFacing.Current().As_Axis()) != face) break;

				last = building;
				if (building == first) {
					building->LaserFenceFrame = first_frame;
				} else {
					building->LaserFenceFrame = mid_frame;
				}
				building->IsToDisplay = true;

				/*
				 * An energizing fence segment destroys any unit, aircraft, or
				 * infantry caught in its cell.
				 */
				if (post_on) {
					ObjectClass * occupier = Map[working_cell].Cell_Occupier();
					while (occupier != NULL) {
						RTTIType rtti = occupier->RTTI;
						if (rtti > RTTI_NONE && (rtti <= RTTI_AIRCRAFT || rtti == RTTI_INFANTRY)) {
							ObjectClass * next = occupier->Next;
							if (occupier->Strength > 0) {
								occupier->Take_Damage(occupier->Strength, 0, Rule->C4Warhead, building, true, true);
							}
							occupier = next;
						} else {
							occupier = occupier->Next;
						}
					}
				}

				index++;
				working_cell = Adjacent_Cell(working_cell, dir);
				building = Map[working_cell].Cell_Building();
			}

			if (post_on && last != NULL) {
				if (first == last) {
					if (face == 2) {
						last->LaserFenceFrame = 3;
					} else {
						last->LaserFenceFrame = 7;
					}
				} else {
					last->LaserFenceFrame = last_frame;
				}
				last->IsToDisplay = true;
			}
		}
	}
}


/// <summary>
/// Fetches the coordinate that this building fires from.
/// The building type may pin the muzzle to an explicit offset; failing that, the
/// position of the turret or the voxel barrel is taken into account so that the shot
/// leaves the weapon rather than the middle of the building.
/// </summary>
/// <param name="slot">The weapon slot that is doing the firing.</param>
/// <returns>Returns with the coordinate that the projectile should appear at.</returns>
Coord BuildingClass::Fire_Coord(int slot) const
{
	if (slot == 0 && GarrisonShooterHost == this && GarrisonShooter != NULL) {
		return(Turret_Coord(0));
	}
	if (Class->PrimaryFirePixelOffset != Point2D(0xFFFF, 0xFFFF)) {
		Coord pt(TacticalMap->Pixel_To_Lepton(Class->PrimaryFirePixelOffset), 0);
		return(Render_Coord() + pt);
	}
	if (Class->IsBarrelAnimAVoxel) {
		return(Voxel_Fire_Coord(slot, true));
	}

	Coord coord = BASECLASS::Fire_Coord(slot);
	if (Class->IsTurretAnimAVoxel) {
		Point2D pt(Class->AnimData[BANIM_TURRET].Location.X, Class->AnimData[BANIM_TURRET].Location.Y);
		coord += TacticalMap->Pixel_To_Lepton(pt);
	}
	return(coord);
}


/// <summary>
/// Fetches the coordinate that this building's weapon is mounted at.
/// The building type may pin the mounting to an explicit offset; failing that, the position
/// of the turret or the voxel barrel is taken into account, so that the shot originates from
/// the weapon rather than from the middle of the building.
/// </summary>
/// <param name="slot">The weapon slot to fetch the mounting for.</param>
/// <returns>Returns with the coordinate that the projectile should appear at.</returns>
Coord BuildingClass::Turret_Coord(int slot) const
{
	/*
	**	A garrison occupant shoots from its own window: the firing slit of the barricade its
	**	cargo slot mans (Garrison_Muzzle_Coord). A type without barricade slots falls back to
	**	one of nine fixed spots spread over the footprint (corners first, then edge midpoints,
	**	then the middle), raised to about half the structure's height. Both are pure integer
	**	math on type data, so every peer launches the shot from the same place.
	*/
	if (slot == 0 && GarrisonShooterHost == this && GarrisonShooter != NULL) {
		Coord muzzle;
		if (Garrison_Muzzle_Coord(this, GarrisonShooterSlot, muzzle)) {
			return(muzzle);
		}
		static int const _spot[9][2] = {
			{-1, -1}, {1, 1}, {1, -1}, {-1, 1}, {0, -1}, {0, 1}, {-1, 0}, {1, 0}, {0, 0}
		};
		int index = GarrisonShooterSlot % 9;
		int halfx = (Class->Width() * CELL_LEPTON) / 3;
		int halfy = (Class->Height() * CELL_LEPTON) / 3;
		int z = std::clamp(Class->ZHeight * 100, (int)LEVEL_LEPTON_H, 4 * (int)LEVEL_LEPTON_H);
		Coord coord = Center_Coord();
		coord.X += _spot[index][0] * halfx;
		coord.Y += _spot[index][1] * halfy;
		coord.Z += z;
		return(coord);
	}
	if (Class->PrimaryFirePixelOffset != Point2D(0xFFFF, 0xFFFF)) {
		Coord pt(TacticalMap->Pixel_To_Lepton(Class->PrimaryFirePixelOffset), 0);
		return(Render_Coord() + pt);
	}
	if (Class->IsBarrelAnimAVoxel) {
		return(Voxel_Fire_Coord(slot, false));
	}

	Coord coord = BASECLASS::Turret_Coord(slot);
	if (Class->IsTurretAnimAVoxel) {
		Point2D pt(Class->AnimData[BANIM_TURRET].Location.X, Class->AnimData[BANIM_TURRET].Location.Y);
		coord += TacticalMap->Pixel_To_Lepton(pt);
	}
	return(coord);
}


/// <summary>
/// Fetches the barrel end coordinate of a voxel barreled weapon.
/// This routine runs the type's barrel offset through the building's current barrel
/// matrix, so that a projectile appears at the end of the barrel wherever the weapon
/// happens to be aimed. A weapon that alternates barrels between shots is offset to
/// whichever barrel is its turn.
/// </summary>
/// <param name="which">The weapon slot to fetch the barrel for.</param>
/// <param name="just_fired">Should the barrel of the shot just fired be used rather than
/// the next one?</param>
/// <returns>Returns with the coordinate of the barrel end.</returns>
Coord BuildingClass::Voxel_Fire_Coord(int which, bool just_fired) const
{
	WeaponTypeClass *weapon = Get_Class_Weapon_Data(which)->Weapon;
	int burst;
	if (just_fired) {
		if (BurstIndex == 0) {
			burst = weapon->Burst - 1;
		} else {
			burst = BurstIndex - 1;
		}
	} else {
		burst = BurstIndex;
	}

	int yoffset;
	if (burst == 0) {
		yoffset = +Class->VoxelBarrelOffsetToBarrelEnd.Y;
	}
	else if (burst == 1) {
		yoffset = -Class->VoxelBarrelOffsetToBarrelEnd.Y;
	} else {
		yoffset = 0;
	}
	Vector3 vec(Class->VoxelBarrelOffsetToBarrelEnd.X, yoffset, Class->VoxelBarrelOffsetToBarrelEnd.Z);

	Vector3 v = Get_Barrel_Matrix() * vec;

	Coord coord = Coord(v.X, -v.Y, v.Z);

	coord = Render_Coord() + coord;

	Point2D lpt(Class->AnimData[BANIM_TURRET].Location.X, Class->AnimData[BANIM_TURRET].Location.Y);
	coord += TacticalMap->Pixel_To_Lepton(lpt);

	return(coord);
}


/// <summary>
/// Flags the cell at the coordinate specified as occupied by a building.
/// </summary>
/// <param name="coord">The coordinate of the cell to flag.</param>
void BuildingClass::Set_Occupy_Bit(Coord const & coord)
{
	Map[coord.As_Cell()].Flag.Occupy.Building = true;
}


/// <summary>
/// Clears the building occupation flag from the cell at the coordinate specified.
/// This routine is used as a building vacates a cell, so that the cell no longer
/// reports a building sitting upon it.
/// </summary>
/// <param name="coord">The coordinate of the cell to clear.</param>
void BuildingClass::Clear_Occupy_Bit(Coord const & coord)
{
	Map[coord.As_Cell()].Flag.Occupy.Building = false;
}


/// <summary>
/// Reads this building back in from a save game stream.
/// The building is withdrawn from the target tracker under the identity it is carrying now,
/// since the one it is about to be given is the one it was saved with. Post_Load enters it
/// again once that identity has arrived.
/// </summary>
/// <returns>Returns with S_OK if the building was read, or the failure code from the
/// underlying stream.</returns>
HRESULT STDMETHODCALLTYPE BuildingClass::Load(IStream *stream)
{
	TargetTracker.Remove_Index(Fetch_ID());
	return(BASECLASS::Load(stream));
}


/// <summary>
/// Lists the members this building carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void BuildingClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(Class);
	stream.Serialize(Factory);
	stream.Serialize(CountDown);
	stream.Serialize(BState);
	stream.Serialize(QueueBState);
	stream.Serialize(WhoLastHurtMe);
	stream.Serialize(WhomToRepay);
	stream.Serialize(LastStrength);
	stream.Serialize(AnimToTrack);
	stream.Serialize(PlacementDelay);
	stream.Serialize(Anims);
	stream.Serialize(Upgrades);
	stream.Serialize(LastSuperWeaponIndex);
	stream.Serialize(TurretIndex);
	stream.Serialize(BuildingLight);
	stream.Serialize(GateTimer);
	// LightSource -- the lighting is rebuilt from scratch, so Post_Load drops it.
	stream.Serialize(LaserFenceFrame);
	stream.Serialize(FirestormWallFrame);
	stream.Serialize(BuildingStage);
	stream.Serialize(LastRenderRect);
	stream.Serialize(LastRenderCoord);
	stream.Serialize(LastRenderOffset);
	stream.Serialize(IsOn);
	stream.Serialize(IsNominal);
	stream.Serialize(IsToRebuild);
	stream.Serialize(IsToRepair);
	stream.Serialize(IsAllowedToSell);
	stream.Serialize(IsReadyToCommence);
	stream.Serialize(IsWrenchVisible);
	stream.Serialize(IsGoingToBlow);
	stream.Serialize(IsSurvivorless);
	stream.Serialize(IsCharging);
	stream.Serialize(IsCharged);
	stream.Serialize(IsCaptured);
	stream.Serialize(HasOpened);
	stream.Serialize(IsTargetOrdered);
	stream.Serialize(IsDamagedAnims);
	stream.Serialize(IsFogged);
	stream.Serialize(IsRepairing);
	stream.Serialize(HasBuildupData);
	stream.Serialize(IsPoweredOn);
	stream.Serialize(CloakGeneratorState);
	stream.Serialize(CurrentCloakRadius);
	stream.Serialize(TranslucencyLevel);
	stream.Serialize(Brightness);
	stream.Serialize(UpgradeLevel);
	if (stream.Is_Loading()) {
		UpgradeLevel = (char)std::clamp((int)UpgradeLevel, 0, BUILDING_UPGRADE_MAX);
	}
	stream.Serialize(GateFrame);
	if (stream.Version() >= 0x00022B) {
		stream.Serialize(IsIonHijacked);
	} else if (stream.Is_Loading()) {
		IsIonHijacked = false;
	}
	if (stream.Version() >= SaveStamps::Build_Queue_Numbers) {
		stream.Serialize(QueueNumber);
	} else if (stream.Is_Loading()) {
		QueueNumber = 0;
	}
	if (stream.Version() >= SaveStamps::Laser_Fence_Rise) {
		stream.Serialize(LaserFenceRise);
	} else if (stream.Is_Loading()) {
		LaserFenceRise = 0;
	}
	if (stream.Version() >= 0x000243) {
		stream.Serialize(LampColor);
	} else if (stream.Is_Loading()) {
		LampColor = 0;
	}
	if (stream.Version() >= SaveStamps::Combat_Options) {
		stream.Serialize(LastFlameSpawnFrame);
	} else if (stream.Is_Loading()) {
		LastFlameSpawnFrame = -1;
	}
	if (stream.Version() >= SaveStamps::Leave_Rubble) {
		stream.Serialize(IsRubble);
	} else if (stream.Is_Loading()) {
		IsRubble = false;
	}
	if (stream.Version() >= SaveStamps::Aerial_Harvester) {
		stream.Serialize(IsCaptureFreeUnitSpawned);
	} else if (stream.Is_Loading()) {
		IsCaptureFreeUnitSpawned = false;
	}
	if (stream.Version() >= SaveStamps::Turns_Posts_Pads) {
		stream.Serialize(DockSlots);
		stream.Serialize(DockReloadTimers);
	}
}


/// <summary>
/// Enters this building in the target tracker under the identity it was saved with, and
/// lets go of the light source it was tinting the terrain with.
/// </summary>
void BuildingClass::Post_Load(void)
{
	BASECLASS::Post_Load();

	TargetTracker.Add_Index(Fetch_ID(), this);

	LightSource = NULL;
}


/// <summary>
/// Is this building waiting to be told to get on with it?
/// A building that has finished its current animation stage sits idle until the mission
/// logic acknowledges the fact and moves it along.
/// </summary>
/// <returns>bool; Is the building ready to commence its next action?</returns>
bool BuildingClass::Ready_To_Commence(void)
{
	if (IsReadyToCommence) {
		return(true);
	}
	return(false);
}


/// <summary>
/// Adds this building's state into the game checksum.
/// The multiplayer sync check uses this routine to prove that every machine agrees about
/// the building. Only state that must stay in step across the network is contributed;
/// purely cosmetic values are left out.
/// </summary>
/// <param name="crc">The checksum engine to submit the building's state to.</param>
void BuildingClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc((int)CountDown);
	crc(BState);
	crc(QueueBState);
	crc(WhoLastHurtMe);
	if (WhomToRepay != NULL) {
		crc(WhomToRepay->Fetch_ID());
	}
	crc(LastStrength);
	if (AnimToTrack != NULL) {
		crc(AnimToTrack->Fetch_ID());
	}
	crc((int)PlacementDelay);
	crc(TurretIndex);
	crc(LaserFenceFrame);
	if (Class->IsLaserFence) {
		crc(LaserFenceRise);
	}
	crc(FirestormWallFrame);
	if (Is_Multi_Dock()) {
		int const cap = Dock_Capacity();
		for (int i = 0; i < cap; i++) {
			crc(DockReloadTimers[i]);
			if (DockSlots[i] != NULL) {
				crc(DockSlots[i]->Fetch_ID());
			}
		}
	}
	crc(IsOn);
	crc(IsPoweredOn);
	crc(IsToRebuild);
	crc(IsToRepair);
	crc(IsAllowedToSell);
	crc(IsReadyToCommence);
	crc(IsRepairing);
	crc(IsWrenchVisible);
	crc(IsGoingToBlow);
	crc(IsSurvivorless);
	crc(IsCharging);
	crc(IsCharged);
	crc(IsCaptured);
	crc(HasOpened);
	crc(IsTargetOrdered);
	if (IsIonHijacked) {
		crc(IsIonHijacked);
	}
	crc(IsDamagedAnims);
	crc(Brightness);
	crc(UpgradeLevel);
	if (QueueNumber != 0) {
		crc(QueueNumber);
	}
	if (LampColor != 0) {
		crc(LampColor);
	}
	if (LastFlameSpawnFrame >= 0) {
		crc(LastFlameSpawnFrame);
	}
	if (IsRubble) {
		crc(IsRubble);
	}
}


/// <summary>
/// Determines how visible this building appears.
/// An unallied observer sees the fade and is shown nothing once the cloak is
/// complete. A building part way through cloaking is drawn progressively dimmer
/// for a house that may see it. Anything not cloaked falls back to the normal
/// object visibility rules.
/// </summary>
/// <param name="raw">Should the answer be given for the specified house rather than for
/// the local player?</param>
/// <param name="house">The house doing the observing.</param>
/// <returns>Returns with the visual style the building should be rendered with.</returns>
VisualType BuildingClass::Visual_Character(bool raw, HouseClass const * house) const
{
	if (Class->IsLandmine && House != NULL) {
		HouseClass const * viewer = raw ? house : PlayerPtr;
		if (viewer != NULL && viewer != House && !viewer->Is_Ally(House) && !viewer->IsObserver
			&& (raw || (!Debug_Map && !Session.ObiWan))) {
			bool sensed = raw
				? Is_Sensed_By_House(viewer)
				: (Is_Sensed_By_Player() || Is_Sensed_By_House(viewer));
			if (!sensed) {
				Cell const mine_cell = Center_Coord().As_Cell();
				for (int i = 0; i < Houses.Count() && !sensed; i++) {
					HouseClass const * ally = Houses[i];
					if (ally != NULL && ally != viewer && viewer->Is_Ally(ally) && Map[mine_cell].Is_Sensed(ally->HeapID)) {
						sensed = true;
					}
				}
			}
			if (!sensed) {
				// Mine-laying sappers spot hostile landmines at close range (within 3 cells).
				Coord const mine_coord = Center_Coord();
				int const detect_range = 3 * CELL_LEPTON_W;
				for (int i = 0; i < Infantry.Count() && !sensed; i++) {
					InfantryClass const * inf = Infantry[i];
					if (inf != NULL && inf->IsActive && !inf->IsInLimbo && inf->Strength > 0
						&& inf->House != NULL && (inf->House == viewer || viewer->Is_Ally(inf->House))
						&& inf->Class != NULL && inf->Class->MineType != NULL && inf->Class->MaxMines > 0
						&& ::Distance(inf->Center_Coord(), mine_coord) <= detect_range) {
						sensed = true;
					}
				}
			}
			if (sensed) {
				return(VISUAL_SHADOWY);
			}
			return(VISUAL_HIDDEN);
		}
	}
	bool hidden = (Cloak == CLOAKED || TranslucencyLevel > 10);
	if (hidden) {
		if (!raw && !Is_Cloak_Visible_To_Local_Player()) {
			return(VISUAL_HIDDEN);
		}
		if (raw && house != NULL && house != House
			&& !Map[Center_Coord()].Is_Sensed(house->HeapID)
			&& !house->Is_Ally(House)) {
			return(VISUAL_HIDDEN);
		}
	}

	if (TranslucencyLevel != 0) {
		if (TranslucencyLevel > 10) {
			if (raw) {
				if (house != NULL) {
					if (Map[Center_Coord()].Is_Sensed(house->HeapID)) {
						return(VISUAL_SHADOWY);
					}
				}
			} else {
				if (Is_Cloak_Visible_To_Local_Player()) {
					return(VISUAL_SHADOWY);
				}
			}
			return(VISUAL_HIDDEN);
		}

		if (TranslucencyLevel > 5) {
			return(VISUAL_DARKEN);
		}

		return(VISUAL_INDISTINCT);
	}

	return(BASECLASS::Visual_Character(raw, house));
}


/// <summary>
/// Brings a house's buildings into line with its power supply.
/// Call this routine whenever the power balance of a house changes. Buildings that need
/// power have their animations, laser fences and cloak generators started or stopped to
/// suit, so that a browning out base visibly goes dark.
/// </summary>
/// <param name="house">The house whose buildings are to be adjusted.</param>
void Adjust_House_Power(HouseClass * house)
{
	double fraction = house->Power_Fraction();

	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass * bptr = Buildings[i];
		if (bptr->House == house && bptr->IsActive && !bptr->IsInLimbo) {
			if (bptr->Class->IsLaserFencePost) {
				bptr->Toggle_Laser_Fence_Post(false);
			}
			if (fraction >= 1.0 || !bptr->Class->IsPowered) {
				if (bptr->Class->IsCloakGenerator && bptr->CloakGeneratorState <= 0) {
					if (bptr->Is_Powered_On()) {
						if (bptr->CurrentCloakRadius != bptr->Class->CloakRadiusInCells) {
							bptr->Enable_Cloak_Generator();
						}
					}
				}
			}

			if (fraction < 1.0 && bptr->Class->IsCloakGenerator && bptr->CloakGeneratorState >= 0 && !bptr->Is_Powered_On()) {
				if (bptr->CurrentCloakRadius != 0) {
					bptr->Disable_Cloak_Generator();
				}
			}

			bool const low_power = fraction < 1.0;
			bool const host_power_anims_off = low_power && bptr->Class->IsPowered && bptr->Class->Drain > 0 && bptr->Class->IsCanTogglePower;
			bool const lights_off = (low_power || RuleGate::Disabled_Structure_Anims_Hold()) && bptr->Lights_Dark();
			for (int banim = 0; banim < BANIM_COUNT; banim++) {
				if (bptr->Class->AnimData[banim].Powered) {
					if (bptr->Anims[banim] != NULL) {
						// Asked only where there is an animation to hold: a city has hundreds of buildings without one.
						BuildingTypeClass const * upgrade = (low_power && banim < BUILDING_UPGRADE_MAX) ? bptr->Upgrades[banim] : NULL;
						bool const upgrade_power_anims_off = (upgrade != NULL && upgrade->IsPowered && upgrade->Drain > 0 && upgrade->IsCanTogglePower);
						bool const slot_held = bptr->Ambient_Anims_Held(banim) || host_power_anims_off || upgrade_power_anims_off;
						if (slot_held) {
							bptr->Anims[banim]->Disable();
						} else {
							bptr->Anims[banim]->Enable();
						}
					}
				} else if (bptr->Class->AnimData[banim].PoweredLight) {
					if (lights_off) {
						if (bptr->Anims[banim] != NULL) {
							bptr->End_Anim((BAnimType)banim);
						}
					} else if (bptr->Anims[banim] == NULL) {
						bptr->Begin_Anim((BAnimType)banim, bptr->HealthRatio <= Rule->ConditionYellow);
					}
				}
			}
		}
	}
}


/// <summary>
/// Starts this cloak generator's field growing.
/// The field is not thrown up at once; the cloaking logic pushes it outward a ring at a
/// time on subsequent game frames.
/// </summary>
void BuildingClass::Enable_Cloak_Generator(void)
{
	if (Class->IsCloakGenerator) {
		CloakGeneratorState = 1;
		if (CurrentCloakRadius == Class->CloakRadiusInCells) {
			CurrentCloakRadius = 0;
		}
		IsToDisplay = true;
	}
}


/// <summary>
/// Starts this cloak generator's field collapsing.
/// The field is not withdrawn at once; the cloaking logic peels it back a ring at a time
/// on subsequent game frames.
/// </summary>
void BuildingClass::Disable_Cloak_Generator(void)
{
	if (Class->IsCloakGenerator) {
		CloakGeneratorState = -1;
		if (CurrentCloakRadius == 0) {
			CurrentCloakRadius = Class->CloakRadiusInCells;
		}
		IsToDisplay = true;
	}
}


/// <summary>
/// Asks everything standing in the cell to reconsider cloaking.
/// Use this routine after the cloak coverage of a cell has changed. Mobile
/// occupants are asked to hide. A structure that is now hidden from the local
/// player has its animations taken down and its footprint repainted.
/// </summary>
/// <param name="cellptr">Pointer to the cell whose occupants are to be prompted.</param>
void Cloak_Cell_Occupiers(CellClass * cellptr)
{
	ObjectClass * occupier = cellptr->Cell_Occupier();
	while (occupier != NULL) {
		RTTIType rtti = occupier->RTTI;
		if (rtti == RTTI_UNIT || rtti == RTTI_INFANTRY || rtti == RTTI_AIRCRAFT) {
			FootClass * foot = (FootClass *)occupier;
			if (!RuleGate::Field_Uncloaks_Occupants() || cellptr->Is_Cloaked(foot->House->HeapID)) {
				foot->Try_To_Cloak();
			} else if (foot->Should_Uncloak()) {
				foot->Do_Uncloak();
			}
		} else if (rtti == RTTI_BUILDING) {
			BuildingClass * building = (BuildingClass *)occupier;
			building->Set_Anim_Translucency(building->TranslucencyLevel);
			if (building->Visual_Character() == VISUAL_HIDDEN) {
				building->Refresh_Hidden_Footprint();
			}
		}
		occupier = occupier->Next;
	}
}


/// <summary>
/// Handles the cloaking logic for this building.
/// This routine fades the building in and out of view as it cloaks and uncloaks, and it
/// grows or collapses the field of a cloak generator one ring of cells at a time. Any unit
/// standing in a cell the field reaches is asked to hide itself.
/// </summary>
/// <param name="fast">Should a collapsing field be given up in one pass rather than
/// yielding at another cloaked building?</param>
void BuildingClass::Cloaking_AI(bool fast)
{
	if (Class == NULL) {
		return;
	}

	Cell center = Center_Coord().As_Cell();

	if (Cloak == CLOAKING) {
		if (TranslucencyLevel < 15) {
			TranslucencyLevel++;
			if (TranslucencyLevel == 1 || TranslucencyLevel == 6 || TranslucencyLevel == 11) {
				IsToDisplay = true;
				if (Visual_Character() == VISUAL_HIDDEN) {
					Refresh_Hidden_Footprint();
				}
			}
			Set_Anim_Translucency(TranslucencyLevel);
			if (TranslucencyLevel == 15) {
				Cloak = CLOAKED;
				if (ParticleSystems[ATTACHED_PARTICLE_NATURAL] != NULL) {
					delete ParticleSystems[ATTACHED_PARTICLE_NATURAL];
					ParticleSystems[ATTACHED_PARTICLE_NATURAL] = NULL;
				}
			}
		}
	}
	else if (Cloak == UNCLOAKING) {
		if (TranslucencyLevel >= 0) {
			if (TranslucencyLevel > 0) {
				TranslucencyLevel--;
			}
			if (TranslucencyLevel == 0 || TranslucencyLevel == 5 || TranslucencyLevel == 10) {
				IsToDisplay = true;
			}
			Set_Anim_Translucency(TranslucencyLevel);
			if (TranslucencyLevel == 0) {
				Cloak = UNCLOAKED;
				if (ParticleSystems[ATTACHED_PARTICLE_NATURAL] == NULL && Class->NaturalParticleSystem != NULL && Class->NaturalParticleLocation != COORD_NONE) {
					Coord coord = Coord(Class->NaturalParticleLocation);
					ParticleSystems[ATTACHED_PARTICLE_NATURAL] = new ParticleSystemClass(Class->NaturalParticleSystem, PositionCoord + coord, &Map[Get_Coord()], NULL);
				}
			}
		}
	}

	if (Cloak == CLOAKED && Should_Uncloak()) {
		Do_Uncloak();
	}

	if (Cloak == UNCLOAKED && Is_Ready_To_Cloak()) {
		Do_Cloak();
	}

	if (CloakGeneratorState != 0 && Class->IsCloakGenerator) {
		HousesType houseid = House->HeapID;
		BSurface * cloaking_surface = CloakingSurface;
		int width = cloaking_surface->Get_Width();
		int width_half = width / 2;

		if (CloakGeneratorState > 0) {
			if (CurrentCloakRadius == Class->CloakRadiusInCells) {
				CloakGeneratorState = 0;
				for (int i = 0; i < Buildings.Count(); i++) {
					BuildingClass * building = Buildings[i];
					if (building->IsActive && building->Class->IsSensorArray && building->Is_Powered_On()) {
						building->Enable_Sensor_Array();
					}
				}
			} else {
				CurrentCloakRadius++;
				cloaking_surface->Fill(0);
				cloaking_surface->Draw_Circle(Point2D(width_half, width_half), CurrentCloakRadius, cloaking_surface->Get_Rect(), 1);
				char * data = (char *)cloaking_surface->Lock();
				Cell origin = center - Cell(width_half, width_half);

				for (int y = 0; y < width; y++) {
					for (int x = 0; x < width; x++) {
						if (*data++ != 0) {
							Cell current = origin + Cell(x, y);
							CellClass * cellptr = &Map[current];
							if (!cellptr->Is_Cloaked(houseid)) {
								cellptr->Cloaked_By(houseid);
								Cloak_Cell_Occupiers(cellptr);
								BuildingClass * building = cellptr->Cell_Building();
								if (building != NULL && building->House->HeapID == houseid) {
									if (building->Center_Coord().As_Cell() == current) {
										CurrentCloakRadius--;
										return;
									}
								}
							}
						}
					}
				}
			}
		}
		else if (CurrentCloakRadius == 0) {
			CloakGeneratorState = 0;
		}
		else {
			CurrentCloakRadius--;
			cloaking_surface->Fill(2);
			cloaking_surface->Draw_Circle(Point2D(width_half, width_half), Class->CloakRadiusInCells, cloaking_surface->Get_Rect(), 0);
			if (CurrentCloakRadius != 0) {
				cloaking_surface->Draw_Circle(Point2D(width_half, width_half), CurrentCloakRadius, cloaking_surface->Get_Rect(), 1);
			}
			char * data = (char *)cloaking_surface->Lock();
			Cell origin = center - Cell(width_half, width_half);

			struct Cover {
				Cell Center;
				int RadiusSq;
			};
			std::vector<Cover> neighbours;
			for (int i = 0; i < Buildings.Count(); i++) {
				BuildingClass * other = Buildings[i];
				if (other != NULL && other != this && other->IsActive && !other->IsInLimbo && other->House == House
					&& other->Class->IsCloakGenerator && other->Is_Powered_On()
					&& (other->CloakGeneratorState > 0
						|| (other->CloakGeneratorState == 0 && other->CurrentCloakRadius == other->Class->CloakRadiusInCells))) {
					int const r = other->Class->CloakRadiusInCells;
					neighbours.push_back(Cover{ other->Center_Coord().As_Cell(), r * r });
				}
			}

			for (int y = 0; y < width; y++) {
				for (int x = 0; x < width; x++) {
					if (*data++ == 0) {
						Cell current = origin + Cell(x, y);
						bool covered = false;
						for (Cover const & n : neighbours) {
							int const dx = current.X - n.Center.X;
							int const dy = current.Y - n.Center.Y;
							if (dx * dx + dy * dy < n.RadiusSq) {
								covered = true;
								break;
							}
						}
						if (covered) {
							continue;
						}
						CellClass * cellptr = &Map[current];
						if (cellptr->Is_Cloaked(houseid)) {
							cellptr->Uncloaked_By(houseid);
							Cloak_Cell_Occupiers(cellptr);
							BuildingClass * building = cellptr->Cell_Building();
							if (building != NULL && building->House->HeapID == houseid) {
								if (building->Center_Coord().As_Cell() == current && !fast) {
									CurrentCloakRadius++;
									return;
								}
							}
						}
					}
				}
			}

			if (CurrentCloakRadius == 0) {
				for (int i = 0; i < Buildings.Count(); i++) {
					BuildingClass * building = Buildings[i];
					if (building != NULL && building->IsActive && building != this && !building->IsInLimbo && building->House == House && building->Class->IsCloakGenerator && building->Is_Powered_On()) {
						if (building->CloakGeneratorState == 0) {
							Cell diff = center - building->Center_Coord().As_Cell();
							int const reach = std::max(2 * (Class->CloakRadiusInCells + 2), Class->CloakRadiusInCells + building->Class->CloakRadiusInCells);
							if (diff.X * diff.X + diff.Y * diff.Y < reach * reach) {
								building->Enable_Cloak_Generator();
								if (building->CurrentCloakRadius != 0) {
									building->CurrentCloakRadius--;
								}
							}
						}
					}
				}
			}
		}
	}
}


/// <summary>
/// Is this building up and running?
/// A building is only considered operational when the player has not switched it off, it
/// is not stunned, it is still standing, and the owning house is supplying enough power to
/// run it.
/// </summary>
/// <returns>bool; Is the building powered on and able to perform its function?</returns>
bool BuildingClass::Is_Powered_On(void) const
{
	if (!IsOn) {
		return(false);
	}
	if (StunDuration > 0) {
		return(false);
	}
	if (Strength == 0) {
		return(false);
	}
	if (Class->IsPowered && Class->Drain > 0) {
		if (Class->IsCanTogglePower) {
			if (House->Power_Fraction() < 1.0) {
				return(false);
			}
		}
	}
	return(true);
}


/// <summary>
/// Returns the type supplying the given weapon slot: the first installed upgrade providing a
/// weapon for that slot, or this building's own type if none does.
/// </summary>
BuildingTypeClass const * BuildingClass::Weapon_Source_Type(int which) const
{
	if (UpgradeLevel != 0) {
		for (int i = 0; i < UpgradeLevel && i < BUILDING_UPGRADE_MAX; i++) {
			if (Upgrades[i] != NULL) {
				WeaponDataStruct const * weapon = Upgrades[i]->Get_Weapon(which);
				if (weapon != NULL && weapon->Weapon != NULL) {
					return(Upgrades[i]);
				}
			}
		}
	}
	return(Class);
}


/// <summary>
/// Returns true when the given upgrade type can operate: the host is switched on, unstunned and
/// intact, and if the upgrade is powered with positive power drain it has sufficient house power.
/// </summary>
bool BuildingClass::Is_Upgrade_Powered_On(BuildingTypeClass const * upgrade) const
{
	if (!IsOn || StunDuration > 0 || Strength == 0) {
		return(false);
	}
	if (upgrade != NULL && upgrade->IsPowered && upgrade->Drain > 0 && upgrade->IsCanTogglePower) {
		if (House != NULL && House->Power_Fraction() < 1.0) {
			return(false);
		}
	}
	return(true);
}


/// <summary>
/// Returns true when all installed upgrades on this building are powered on.
/// </summary>
bool BuildingClass::Is_Upgrade_Powered_On(void) const
{
	if (!IsOn || StunDuration > 0 || Strength == 0) {
		return(false);
	}
	for (int i = 0; i < UpgradeLevel && i < BUILDING_UPGRADE_MAX; i++) {
		if (!Is_Upgrade_Powered_On(Upgrades[i])) {
			return(false);
		}
	}
	return(true);
}


/// <summary>
/// Returns true when both the host building and the source supplying the given weapon slot are
/// powered on.
/// </summary>
bool BuildingClass::Is_Weapon_Powered_On(int which) const
{
	if (!Is_Powered_On()) {
		return(false);
	}
	BuildingTypeClass const * source = Weapon_Source_Type(which);
	if (source != NULL && source != Class && !Is_Upgrade_Powered_On(source)) {
		return(false);
	}
	return(true);
}


/// <summary>
/// Returns true when any installed upgrade consumes or requires power.
/// </summary>
bool BuildingClass::Has_Powered_Or_Draining_Upgrade(void) const
{
	for (int i = 0; i < UpgradeLevel && i < BUILDING_UPGRADE_MAX; i++) {
		BuildingTypeClass const * upgrade = Upgrades[i];
		if (upgrade != NULL && (upgrade->Drain > 0 || upgrade->IsPowered)) {
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// True when the type or an installed upgrade supplies power (Power > 0), whether or not the
/// building is switched on. A garrisonable structure supplies nobody.
/// </summary>
bool BuildingClass::Supplies_Power(void) const
{
	if (Class->CanBeOccupied) {
		return(false);
	}
	if (Class->Power > 0) {
		return(true);
	}
	for (int i = 0; i < BUILDING_UPGRADE_MAX; i++) {
		if (Upgrades[i] != NULL && Upgrades[i]->Power > 0) {
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Whether the owner's power toggle (power-mode cursor, POWEROFF and POWERON orders) may switch
/// this building. A structure that only supplies power qualifies under the PowerPlantToggle rule.
/// </summary>
bool BuildingClass::Owner_May_Toggle_Power(void) const
{
	TechPower::PowerToggleFacts const facts = {Class->IsCanTogglePower, Class->Drain > 0, Class->IsPowered, Has_Powered_Or_Draining_Upgrade(), Supplies_Power()};
	return(TechPower::May_Toggle(facts, RuleGate::Power_Plant_Toggle() && Rule->PowerPlantToggle));
}


/// <summary>
/// Whether the command bar offers its power button for this building: TogglePower=, and for a
/// structure that supplies power also Owner_May_Toggle_Power.
/// </summary>
bool BuildingClass::Offers_Power_Button(void) const
{
	TechPower::PowerToggleFacts const facts = {Class->IsCanTogglePower, Class->Drain > 0, Class->IsPowered, Has_Powered_Or_Draining_Upgrade(), Supplies_Power()};
	return(TechPower::Offers_Button(facts, RuleGate::Power_Plant_Toggle() && Rule->PowerPlantToggle));
}


/// <summary>
/// Must this building's Powered= animations stand still and its PoweredLight= ones stay out?
/// True under the Definitive rules while the building is not powered on (switched off, stunned by
/// an EM pulse, or a consumer short of power); always false under the other rulesets, which keep
/// the original restarts. Reads synced state only.
/// </summary>
bool BuildingClass::Powered_Anims_Held(void) const
{
	return(RuleGate::Disabled_Structure_Anims_Hold() && !Is_Powered_On());
}


/// <summary>
/// True for decorative/ambient building animation slots (upgrades and active loops) that freeze
/// during low-power brownout; false for functional production, turret and special-stage slots.
/// </summary>
bool BuildingClass::Is_Ambient_Anim_Slot(int slot)
{
	return(BuildingAnimLogic::Is_Ambient_Anim_Slot(slot));
}


/// <summary>
/// Must this building animation slot stand still while off, stunned, or browned out?
/// Holds Powered= ambient and upgrade animations during brownout without altering Is_Powered_On().
/// </summary>
bool BuildingClass::Ambient_Anims_Held(int slot) const
{
	bool const has_upgrade = (slot >= 0 && slot < BUILDING_UPGRADE_MAX && Upgrades[slot] != NULL);
	bool const upgrade_on = has_upgrade ? Is_Upgrade_Powered_On(Upgrades[slot]) : true;
	return(BuildingAnimLogic::Ambient_Anims_Held(
		RuleGate::Disabled_Structure_Anims_Hold(),
		Powered_Anims_Held(),
		has_upgrade,
		upgrade_on,
		Lights_Dark(),
		slot));
}


/// <summary>
/// Render-only: true when this structure's lamps and blinking light art should be dark, that is
/// when it is switched off, stunned, dead, or a non-power-plant structure (Power <= 0, excluding
/// map-placed lamp posts with LightIntensity > 0, Drain == 0 and PurchasePrice == 0) while its
/// house is short of power. Reads synced state and changes none.
/// </summary>
bool BuildingClass::Lights_Dark(void) const
{
	bool const neutral_house = Is_Neutral_Or_Special_House(House)
		|| (House != NULL && House->Class != NULL
			&& (House->Class->IsMultiplayPassive
				|| (House->Class->IniName[0] != '\0' && stricmp(House->Class->IniName, "Civilian") == 0)));
	bool const has_house = (House != NULL);
	double const pfrac = has_house ? House->Power_Fraction() : 1.0;
	return(BuildingAnimLogic::Lights_Dark(
		IsOn,
		StunDuration,
		Strength,
		Class->IsPowered,
		Class->LightIntensity,
		Class->Drain,
		PurchasePrice,
		Class->Power,
		neutral_house,
		Has_Powered_Or_Draining_Upgrade(),
		Class->IsInsignificant,
		Class->IsNominal,
		Class->Level,
		has_house,
		pfrac));
}


/// <summary>
/// Switches this sensor array off.
/// The sensed flag is lifted from every cell within the array's radius, so that cloaked
/// objects standing there are hidden again. The house's other sensor arrays are then
/// re-enabled, since their coverage may well have overlapped the area just given up.
/// </summary>
void BuildingClass::Disable_Sensor_Array(void)
{
	int radius = Class->CloakRadiusInCells;
	int dist = radius * radius;
	HousesType houseid = House->HeapID;
	Cell origin = Center_Coord().As_Cell();
	for (int y = -radius; y < radius; y++) {
		for (int x = -radius; x < radius; x++) {
			Cell newcell = Cell(origin.X + x, origin.Y + y);
			if (x * x + y * y < dist) {
				CellClass * cellptr = &Map[newcell];
				if (cellptr->Is_Sensed(houseid)) {
					cellptr->Unsensed_By(houseid);
					Cloak_Cell_Occupiers(cellptr);
					BuildingClass * building = cellptr->Cell_Building();
					if (building != NULL && building->House != PlayerPtr) {
						if (building->Visual_Character() != VISUAL_NORMAL) {
							building->IsToDisplay = true;
						}
					}
				}
			}
		}
	}

	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass * building = Buildings[i];
		if (building->IsActive && building != +this && building->Class->IsSensorArray && building->Is_Powered_On()) {
			building->Enable_Sensor_Array();
		}
	}
}


/// <summary>
/// Switches this sensor array on.
/// Every cell within the array's radius is marked as sensed by the owning house, which
/// reveals cloaked objects standing there and forces any cloaked unit in the area to
/// reconsider whether it can stay hidden. A powered down array does nothing.
/// </summary>
void BuildingClass::Enable_Sensor_Array(void)
{
	if (Is_Powered_On()) {
		int radius = Class->CloakRadiusInCells;
		int dist = radius * radius;
		HousesType houseid = House->HeapID;
		Cell origin = Center_Coord().As_Cell();
		for (int y = -radius; y < radius; y++) {
			for (int x = -radius; x < radius; x++) {
				Cell newcell = Cell(origin.X + x, origin.Y + y);
				if (x * x + y * y < dist) {
					CellClass * cellptr = &Map[newcell];
					cellptr->Sensed_By(houseid);
					Cloak_Cell_Occupiers(cellptr);
					BuildingClass * building = cellptr->Cell_Building();
					if (building != NULL && building->House != PlayerPtr) {
						if (building->Visual_Character() != VISUAL_NORMAL) {
							building->IsToDisplay = true;
						}
					}
				}
			}
		}
		WallSight::Reveal_Sensor_Range(this);
	}
}


/// <summary>
/// Determines which firestorm wall shape this section should use.
/// The four cardinal neighbors are examined for other firestorm wall sections, so that the
/// wall can knit itself together into corners, tees and straight runs.
/// </summary>
/// <returns>Returns with the connection bits describing which neighbors are wall.</returns>
int BuildingClass::Get_Firestorm_Wall_Frame(void)
{
	unsigned frame = 0;
	CellClass * cellptr = &Map[Get_Coord()];
	for (int i = FACING_N; i < FACING_COUNT; i += FACING_90) {
		BuildingClass * building = cellptr->Adjacent_Cell((FacingType)i).Cell_Building();
		if (building != NULL && building->Class->IsFirestormWall) {
			if (!building->IsInLimbo && building->IsActive) {
				frame |= 1 << (i >> 1);
			}
		}
	}
	return(frame);
}


/// <summary>
/// Updates the state of this firestorm wall section.
/// The section picks the shape that matches its neighbors and whether the house has the
/// firestorm defense switched on. While the defense is active, anything sharing the wall's
/// cell -- or trying to move into one of the cells nearby -- is destroyed.
/// </summary>
void BuildingClass::Update_FS_Wall_State(void)
{
	bool active = false;

	if (!Class->IsFirestormWall) {
		return;
	}

	unsigned frame = Get_Firestorm_Wall_Frame();
	if (House->FirestormDefenseActivated) {
		frame += 32;
		active = true;
	} else {
		active = active;
	}

	CellClass * cellptr = &Map[Get_Coord()];
	if (frame != (unsigned)FirestormWallFrame) {
		FirestormWallFrame = frame;
		IsToDisplay = true;
		cellptr->Recalc_Attributes();
	}

	unsigned frame_mod_16 = frame % 16;
	if (!active || (frame_mod_16 == 10) || (frame_mod_16 == 5) || Anims[BANIM_SPECIAL_ONE] != NULL) {
		if (Anims[BANIM_SPECIAL_ONE] != NULL) {
			delete Anims[BANIM_SPECIAL_ONE];
			Anims[BANIM_SPECIAL_ONE] = NULL;
		}
	} else if (Rule->FirestormActiveAnim != NULL) {
		Anims[BANIM_SPECIAL_ONE] = new AnimClass(Rule->FirestormActiveAnim, PositionCoord - Coord(CELL_LEPTON_W / 2, CELL_LEPTON_H / 2, 0), 1, 0, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_CENTER), -10);
		Anims[BANIM_SPECIAL_ONE]->IsFogged = IsFogged;
	}

	if (active) {
		ObjectClass * object = cellptr->Cell_Occupier();
		while (object != NULL) {
			if (object != this && object->Class_Of() != NULL && !object->Class_Of()->IsIgnoresFirestorm) {
				ObjectClass * next;
				switch ((RTTIType)object->RTTI) {
					case RTTI_UNIT:
					case RTTI_AIRCRAFT:
					case RTTI_INFANTRY:
						next = object->Next;
						Crossing_Firestorm(object, true);
						if (next != NULL) {
							object = next;
							continue;
						}
						break;
				}
			}
			object = object->Next;
		}

		Coord coord = cellptr->Cell_Coord();
		for (int x = -2; x < 3; x++) {
			for (int y = -2; y < 3; y++) {
				Cell cell = Cell(x, y);
				CellClass * cptr = &Map[cell + cellptr->CellID];
				if (cptr != cellptr) {
					ObjectClass * occupier = cptr->Cell_Occupier();
					while (occupier != NULL) {
						ObjectClass * next = occupier->Next;
						if (occupier->Is_Foot() && ((FootClass *)occupier)->Locomotion->Is_Moving_Here(coord) && !occupier->TClass->IsIgnoresFirestorm && !Cheats::Spares(occupier)) {
							int damage = occupier->Strength;
							occupier->Take_Damage(damage, 0, Rule->C4Warhead, NULL, true, true);
						}
						occupier = next;
					}
				}
			}
		}
	}
}


/// <summary>
/// Handles an object caught in the firestorm wall.
/// The victim is destroyed outright and an appropriate flare is spawned, one flavor for
/// something caught in the air and another for something caught on the ground.
/// </summary>
/// <param name="do_damage">Should the object be destroyed, or only the flare shown?</param>
/// <returns>bool; Was the object caught by the firestorm?</returns>
bool BuildingClass::Crossing_Firestorm(ObjectClass * object, bool do_damage)
{
	if (object && object->Strength > 0) {
		// God mode: the wall does not touch the object at all, so it shows no flare either.
		if (do_damage && Cheats::Spares(object)) {
			return(false);
		}
		Achievements_Note_Firestorm(House, object);
		if (do_damage) {
			int const credit = GameModes::Arena_Credit(House->HeapID);
			HitSparks::Struck_Direct(*object, Center_Coord(), NULL, Rule->FirestormWarhead);	// Render-only.
			object->Take_Damage(object->Strength, 0, Rule->FirestormWarhead, NULL, true, true);
			GameModes::Arena_Credit(credit);
		}
		if (object->HeightAGL > 100) {
			new AnimClass(Rule->FirestormAirAnim, object->PositionCoord, 0, 1, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_CENTER), -10);
		} else {
			new AnimClass(Rule->FirestormGroundAnim, PositionCoord, 0, 1, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_CENTER), -10);
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// Fetches the area a held structure or one with a tech flag covers, from its draw point: the body with all that its
/// soldiers have put up. It takes many look-ups and every pass over the buildings asks for it, so it is kept until the
/// holder, the soldiers or the health change, and never for long, since its pictures may still be on their way.
/// </summary>
static Rect Garrison_Area(BuildingClass const * building, bool is_held)
{
	enum { KEPT_TICKS = 15 };
	struct AreaStruct
	{
		BuildingTypeClass const * Type = NULL;
		HouseClass const * House = NULL;
		int Taken = 0;
		int Strength = 0;
		int Soldiers = 0;
		Rect Area;
	};
	static std::unordered_map<int, AreaStruct> _areas;

	int const soldiers = is_held ? building->Cargo.How_Many() : -1;
	if (_areas.size() >= 1024) {
		_areas.clear();
	}
	AreaStruct & kept = _areas[building->ID];
	if (kept.Type == building->Class && kept.House == building->House && kept.Strength == building->Strength && kept.Soldiers == soldiers
		&& Frame >= kept.Taken && Frame - kept.Taken < KEPT_TICKS) {
		return(kept.Area);
	}

	Point2D const pixel = TacticalMap->Coord_To_Pixel_Absolute(building->Render_Coord()) - Point2D(TacticalMap->TacPixelX, TacticalMap->TacPixelY);
	Rect const body = building->Class->Get_Draw_Rect() + pixel;
	Rect area = body;
	auto const add = [&area](Rect const & part) {
		if (part.Is_Valid()) {
			area = Union(area, part);
		}
	};
	add(Garrison_Flag_Rect(building));
	if (is_held) {
		add(Garrison_Sandbag_Rect(building));
		add(Garrison_Barricade_Rect(building));
		add(Garrison_Art_Rect(building));
		// The occupant pip row sits just above the body rectangle (Draw_Overlays).
		add(Rect(pixel.X - (GARRISON_PIP_MAX * GARRISON_PIP_STEP) / 2 - 4, body.Y - 14, GARRISON_PIP_MAX * GARRISON_PIP_STEP + 8, 14));
	}
	kept.Type = building->Class;
	kept.House = building->House;
	kept.Taken = Frame;
	kept.Strength = building->Strength;
	kept.Soldiers = soldiers;
	kept.Area = area + Point2D(-pixel.X, -pixel.Y);
	return(kept.Area);
}


/// <summary>
/// Fetches the screen rectangle this building draws into.
/// The answer is remembered between calls, so that the render pass can ask for it as often
/// as it likes without paying for the coordinate conversion each time.
/// </summary>
/// <returns>Returns with the rectangle, in screen pixels, that the building occupies.</returns>
Rect BuildingClass::Get_Render_Rect(void)
{
	Coord render = Render_Coord();
	Point2D tac(TacticalMap->TacPixelX, TacticalMap->TacPixelY);
	Rect rect;

	/*
	**	A garrisoned structure also covers its sandbag ring, window barricades and roof flag, and a tech structure flies
	**	its flag (neutral or owner's) above the roof. That rectangle never goes into the cache below, so the cache always
	**	holds the plain body rectangle and a change of garrison state can never leave a stale size behind.
	*/
	bool const is_held = Class->CanBeOccupied && Garrison_Held(this) && BState != BSTATE_CONSTRUCTION;
	if (is_held || Tech_Flag_Owned(this)) {
		return(Garrison_Area(this, is_held) + (TacticalMap->Coord_To_Pixel_Absolute(render) - tac));
	}

	/*
	**	A deployed machine's 3D model reaches farther than the pictures it stands for (uncached, as above).
	*/
	if (Vehicle3D::Stands_In(*this)) {
		Point2D stands = TacticalMap->Coord_To_Pixel_Absolute(PositionCoord) - tac;
		rect = Class->Get_Draw_Rect() + (TacticalMap->Coord_To_Pixel_Absolute(render) - tac);
		return(Union(rect, Rect(stands.X - MODEL_REACH, stands.Y - MODEL_REACH, 2 * MODEL_REACH, 2 * MODEL_REACH)));
	}

	if (render == LastRenderCoord && tac == LastRenderOffset) {
		rect = LastRenderRect;
	} else {
		/*
		 * Coord_To_Pixel adds the render smoothing shift of whatever mobile object is being
		 * drawn at the time. A building never moves, and this rectangle is cached, so work
		 * from the unshifted position or a rect asked for mid-draw would stick off target.
		 */
		Point2D pixel = TacticalMap->Coord_To_Pixel_Absolute(render) - tac;
		rect = Class->Get_Draw_Rect() + pixel;
		LastRenderCoord = render;
		LastRenderOffset = tac;
		LastRenderRect = rect;
	}

	return(rect);
}


/// <summary>
/// Assigns the destination for this building.
/// A building cannot travel, so the destination serves as the rally point for whatever it
/// produces. Factories and construction yards remember it as their archive target as well.
/// A building that is busy deconstructing itself ignores the order entirely.
/// </summary>
void BuildingClass::Assign_Destination(AbstractClass * target, bool immediate)
{
	if (CurrentMission != MISSION_DECONSTRUCTION) {
		if (Is_Move_Override() || Class->IsConstructionYard) {
			ArchiveTarget = target;
		}
		BASECLASS::Assign_Destination(target, immediate);
	}
}


/// <summary>
/// Can this building be given a movement order even though it cannot move?
/// A factory accepts a move order as a rally point for whatever it produces, so the cursor
/// logic must offer the move action for it in spite of the building being rooted in place.
/// </summary>
/// <returns>bool; Does a movement order to this building mean a rally point?</returns>
bool BuildingClass::Is_Move_Override(void) const
{
	return DepotRally::Accepts_Rally_Point(
		Class->ToBuild == RTTI_INFANTRYTYPE,
		Class->ToBuild == RTTI_UNITTYPE,
		Class->ToBuild == RTTI_AIRCRAFTTYPE,
		Class->IsCanUnitRepair);
}


/// <summary>
/// Finds the nearest repair facility that will take the object.
/// Only facilities belonging to the specified house and willing to accept the object over
/// the radio are considered, and only those close enough to be worth the trip.
/// </summary>
/// <param name="house">The house whose repair facilities are to be searched.</param>
/// <param name="obj">The object that wishes to be repaired.</param>
/// <returns>Returns with a pointer to the best repair facility found. Otherwise, NULL is
/// returned.</returns>
BuildingClass * Find_Unit_Repair_Facility(HouseClass * house, TechnoClass * obj)
{
	BuildingClass * best_bld = NULL;
	int best_dist = 0x7FFFFFFF;

	static int max_dist = int(CELL_LEPTON_DIAG * 20.0);

	for (int i = 0; i < UnitRepairFacilities.Count(); i++) {
		if (UnitRepairFacilities[i]->House == house && obj->Transmit_Message(RADIO_CAN_LOAD, UnitRepairFacilities[i]) != RADIO_STATIC) {
			int dist = (UnitRepairFacilities[i]->Get_Coord() - obj->Get_Coord()).Length();
			if (dist < best_dist && dist < max_dist) {
				best_dist = dist;
				best_bld = UnitRepairFacilities[i];
			}
		}
	}
	return(best_bld);
}


/// <summary>
/// Reserves the base area occupied by this building.
/// The computer player's base planner uses these reservations to keep its structures a
/// civilized distance apart and to know which cells lie inside the base perimeter. The
/// owning house's base rectangle is grown to take the new building in.
/// </summary>
/// <param name="skip_inner_cells">Should the base's inner cell list be left alone?</param>
void BuildingClass::Reserve_Base_Area(bool skip_inner_cells)
{
	int spacing = Rule->AIBaseSpacing;
	int width = 2 * spacing + Class->Width();
	int height = 2 * spacing + Class->Height();

	unsigned owner = 1 << House->HeapID;
	Cell top_left = PositionCoord.As_Cell() - Cell(spacing, spacing);

	for (int x = top_left.X; x < top_left.X + width; x++) {
		for (int y = top_left.Y; y < top_left.Y + height; y++) {
			Map[Cell(x, y)].OccupiedBy |= owner;
		}
	}

	Rect & base_rect = House->Base.BaseAreaRect;
	if (base_rect.X == 0) {
		base_rect.X = top_left.X;
	}
	if (base_rect.Y == 0) {
		base_rect.Y = top_left.Y;
	}
	if (top_left.X < base_rect.X) {
		int old_x = base_rect.X;
		base_rect.X = top_left.X;
		base_rect.Width += old_x - top_left.X;
	}
	if (top_left.X + width > base_rect.Width + base_rect.X) {
		base_rect.Width = top_left.X - base_rect.X + width;
	}
	if (top_left.Y < base_rect.Y) {
		int old_y = base_rect.Y;
		base_rect.Y = top_left.Y;
		base_rect.Height += old_y - top_left.Y;
	}
	if (top_left.Y + height > base_rect.Height + base_rect.Y) {
		base_rect.Height = top_left.Y - base_rect.Y + height;
	}

	if (!skip_inner_cells) {
		for (int x = top_left.X - 1; x < top_left.X + width + 2; x++) {
			for (int y = top_left.Y - 1; y < top_left.Y + height + 2; y++) {
				Cell cell = Cell(x, y);
				int mask = Map[cell].Occupation_Mask(House->HeapID);
				if (mask == (1 << FACING_COUNT) - 1) {
					House->Base.InnerCells.Delete(cell);
				} else if (mask > 0) {
					if (House->Base.InnerCells.ID(cell) == -1) {
						House->Base.InnerCells.Add(cell);
					}
				}
			}
		}
	}
}


/// <summary>
/// Releases the base area this building had reserved.
/// This routine is the counterpart of Reserve_Base_Area and is used when the building leaves
/// the map. The neighboring buildings re-reserve themselves afterwards, since they may well
/// still be claiming the cells that were just given up.
/// </summary>
void BuildingClass::Release_Base_Area(void)
{
	int spacing = Rule->AIBaseSpacing;
	int width = 2 * spacing + Class->Width();
	int height = 2 * spacing + Class->Height();

	unsigned owner = 1 << House->HeapID;
	Cell top_left = PositionCoord.As_Cell() - Cell(spacing, spacing);

	int x, y;

	for (x = top_left.X; x < top_left.X + width; x++) {
		for (y = top_left.Y; y < top_left.Y + height; y++) {
			Map[Cell(x, y)].OccupiedBy &= ~owner;
		}
	}

	for (x = top_left.X - spacing; x < top_left.X + width + spacing * 2; x++) {
		for (y = top_left.Y - spacing; y < top_left.Y + height + spacing * 2; y++) {
			BuildingClass * building = Map[Cell(x, y)].Cell_Building();
			if (building != NULL && building != this) {
				building->Reserve_Base_Area(true);
			}
		}
	}

	for (x = top_left.X - 1; x < top_left.X + width + 2; x++) {
		for (y = top_left.Y - 1; y < top_left.Y + height + 2; y++) {
			Cell cell = Cell(x, y);
			int mask = Map[cell].Occupation_Mask(House->HeapID);
			if (mask == (1 << FACING_COUNT) - 1) {
				House->Base.InnerCells.Delete(cell);
			} else if (mask > 0) {
				if (House->Base.InnerCells.ID(cell) == -1) {
					House->Base.InnerCells.Add(cell);
				}
			} else {
				House->Base.InnerCells.Delete(cell);
				Map[cell].OccupiedBy &= ~owner;
			}
		}
	}
}


/// <summary>
/// Fetches this building's worth as an anti-aircraft defense.
/// The computer player uses this rating when deciding whether its base is adequately
/// defended against aircraft. Any upgrade plugged into the building can supply the rating
/// if the building itself does not.
/// </summary>
/// <returns>Returns with the anti-aircraft defense value, or zero if it defends against no
/// aircraft at all.</returns>
int BuildingClass::Anti_Air_Defense_Value(void)
{
	if (Class->AntiAirValue > 0) {
		return(Class->AntiAirValue);
	}

	for (int i = 0; i < BUILDING_UPGRADE_MAX; i++) {
		if (Upgrades[i] != NULL && Upgrades[i]->AntiAirValue > 0) {
			return(Upgrades[i]->AntiAirValue);
			break;
		}
	}

	return(0);
}


/// <summary>
/// Fetches this building's worth as an anti-armor defense.
/// The computer player uses this rating when deciding whether its base is adequately
/// defended against vehicles. Any upgrade plugged into the building can supply the rating
/// if the building itself does not.
/// </summary>
/// <returns>Returns with the anti-armor defense value, or zero if it defends against no
/// armor at all.</returns>
int BuildingClass::Anti_Armor_Defense_Value(void)
{
	if (Class->AntiArmorValue > 0) {
		return(Class->AntiArmorValue);
	}

	for (int i = 0; i < BUILDING_UPGRADE_MAX; i++) {
		if (Upgrades[i] != NULL && Upgrades[i]->AntiArmorValue > 0) {
			return(Upgrades[i]->AntiArmorValue);
		}
	}

	return(0);
}


/// <summary>
/// Fetches this building's worth as an anti-infantry defense.
/// The computer player uses this rating when deciding whether its base is adequately
/// defended against infantry. Any upgrade plugged into the building can supply the rating
/// if the building itself does not.
/// </summary>
/// <returns>Returns with the anti-infantry defense value, or zero if it defends against
/// no infantry at all.</returns>
int BuildingClass::Anti_Infantry_Defense_Value(void)
{
	if (Class->AntiInfantryValue > 0) {
		return(Class->AntiInfantryValue);
	}

	for (int i = 0; i < BUILDING_UPGRADE_MAX; i++) {
		if (Upgrades[i] != NULL && Upgrades[i]->AntiInfantryValue > 0) {
			return(Upgrades[i]->AntiInfantryValue);
		}
	}

	return(0);
}


/// <summary>
/// Registers this building with the radar tracking list.
/// The radar keeps a record of every cell a tracked building covers, so that the radar map
/// can resolve a click back to the building that owns that cell.
/// </summary>
void BuildingClass::Radar_Track(void)
{
	if (IsRubble) return;

	const FOUNDATION_LIST & list = Map.Get_Foundation(Class);
	for (int i = 0; i < list.Count(); i++) {
		Point2D pt = list[i] + RadarPos;
		Map.Radar_Track(this, pt);
	}
	IsRadarTracked = true;
}


/// <summary>
/// Removes this building from the radar tracking list.
/// Use this routine when the building is being removed from the map or is no longer to be
/// shown on the radar. Every cell of its foundation is untracked.
/// </summary>
void BuildingClass::Radar_Untrack(void)
{
	const FOUNDATION_LIST & list = Map.Get_Foundation(Class);
	for (int i = 0; i < list.Count(); i++) {
		Point2D pt = list[i] + RadarPos;
		Map.Radar_Untrack(this, pt);
	}
	IsRadarTracked = false;
}


/// <summary>
/// Plots this building onto the radar map.
/// Every cell of the building's foundation is drawn, so that a large structure shows up on
/// the radar with its true footprint.
/// </summary>
void BuildingClass::Plot_On_Radar(void) const
{
	const FOUNDATION_LIST & list = Map.Get_Foundation(Class);
	for (int i = 0; i < list.Count(); i++) {
		Point2D pt = list[i] + RadarPos;
		Map.Radar_Pixel(pt);
	}
}


/// <summary>
/// Draws the radial range indicator for this building.
/// Sensor arrays and cloak generators show the extent of their field as an ellipse on the
/// tactical map, with a few spokes sweeping around it. Only the owning player sees it, and
/// only while the building is switched on.
/// </summary>
void BuildingClass::Draw_Radial_Indicator(void) const
{
	static const int _iso_tile_edge = 34;

	// The GPU view draws a sensor array's radius with the range rings (rangering.cpp).
	if (GpuSprite_Skip_Cpu && Class->IsSensorArray && !Class->IsCloakGenerator) {
		return;
	}

	if (Class->IsSensorArray || Class->IsCloakGenerator) {

		/*
		 * Project the radius onto the isometric axes and express it in pixels. The
		 * 16/17 factor is cos(atan(1/4)) squared, so the spans are the radius resolved
		 * along the view axes, and 0.265625 is 34/128 -- one isometric tile edge per
		 * half cell. The final tile edge comes back off to cancel the half cell that
		 * was added to the radius.
		 */
		int leptons = Class->CloakRadiusInCells * CELL_LEPTON + CELL_LEPTON / 2;
		double xspan = std::sqrt((double)(leptons * leptons) * (16.0 / 17.0));
		double yspan = xspan * 0.25;
		double spansq = 0.25 * (4.0 * yspan * yspan + xspan * xspan);
		int radius = (int)(std::sqrt(spansq) * 0.265625 - _iso_tile_edge);

		if (radius != 0) {
			if (IsOn && House->Is_Player_Control()) {

				Point2D center;
				TacticalMap->Coord_To_Pixel(Center_Coord(), center);
				center += TacticalRect.TopLeft;

				Point2D top_left;
				top_left.X = center.X - radius;
				top_left.Y = center.Y - radius / 2;

				Rect bounds = Rect(top_left, 2 * radius, radius);
				Rect clipped = Intersect(bounds, TacticalRect);

				if (clipped.Is_Valid()) {
					Video_Ui_Scope_Rect(clipped.X - 2, clipped.Y - 2, clipped.Width + 4, clipped.Height + 4);	// Interface: kept out of the weather grade.
					LogicalSurface->Draw_Ellipse(center, radius, radius / 2, TacticalRect, DSurface::Build_Hicolor_Pixel(Class->RadialColor.Get_Red(), Class->RadialColor.Get_Green(), Class->RadialColor.Get_Blue()));

					static double _transparencies[] = { 0.05, 0.2, 0.4, 1.0 };

					double radius_x = radius;
					double radius_y = radius / 2;

					for (int i = 0; i < 4; i++) {

						/// The subtracted term is (angle / (2 * PI)) truncated, so this wraps
						/// the sweep angle back into a single revolution.
						double angle = ((double)(i + Frame) * 0.005) - (double)(int)((double)((i + Frame) * 0.005) / DEG_TO_RAD(360)) * DEG_TO_RAD(360);
						Point2D end;

						if (fabs(angle - M_PI / 2) < 0.001) {
							end = center + Point2D(0, -radius_y);
						} else {
							if (fabs(angle - 3 * M_PI / 2) < 0.001) {
								end = center + Point2D(0, radius_y);
							} else {

								/// Intersect the spoke with the ellipse, then put the signs
								/// back on according to which quadrant the angle lands in.
								double slope = std::tan(angle);
								double radius_y_sq = radius_y * radius_y;
								double radius_x_sq = radius_x * radius_x;
								double xdist = std::sqrt(1.0 / (slope * slope / radius_y_sq + 1.0 / radius_x_sq));
								double ydist = std::sqrt((1.0 - xdist * xdist / radius_x_sq) * radius_y_sq);
								double xoffset = angle > M_PI / 2 && angle < 3 * M_PI / 2 ? -xdist : xdist;

								if (angle < M_PI) {
									ydist = -ydist;
								}

								end = center + Point2D(xoffset, ydist);
							}
						}

						LogicalSurface->Draw_Depth_Antialiased_Line(TacticalRect, center - TacticalRect.TopLeft, end - TacticalRect.TopLeft, Class->RadialColor, -500, -500, 0, 0, 1, 0, _transparencies[i]);
					}
				}
			}
		}
	}
}


/// <summary>
/// Flashes the building to acknowledge that it was clicked on.
/// This routine is called by the sidebar and the tactical map when the player designates
/// this building as a target. The building refreshes its animation appearance as well, so
/// that any state tied to being the current target is picked up right away.
/// </summary>
/// <param name="count">The number of times the building should flash.</param>
void BuildingClass::Clicked_As_Target(int count)
{
	if (count) {
		IsToDisplay = true;
	}

	BASECLASS::Clicked_As_Target(count);

	Update_Anim_Appearance();
}


/// <summary>
/// Adjusts the brightness that this building is drawn with.
/// A building that is flashing has its lighting pushed away from the norm, so that the
/// flash reads against both bright and dark surroundings.
/// </summary>
/// <param name="brightness">The brightness the building would otherwise be drawn with.</param>
/// <returns>Returns with the brightness to actually draw the building with.</returns>
int BuildingClass::Apparent_Brightness(int brightness) const
{
	if ((FlashCount & 2) == 2) {
		return(brightness > 1500 ? brightness - 500 : brightness + 500);
	}
	return(brightness);
}


/// <summary>
/// Should this building show up on the radar map?
/// This routine is used by the radar drawing code. A building that is known only through
/// a sensor rather than by sight is still reported as visible, but the caller is told so
/// that it can be plotted differently.
/// </summary>
/// <param name="detected">Set to DETECTED_CLOAKED when the building is merely sensed.</param>
/// <returns>bool; Should the building be plotted on the radar?</returns>
bool BuildingClass::Is_Radar_Visible(DetectedType & detected) const
{
	if (!Class->IsInvisible) {
		if (Class->IsRadarVisible) {
			return(true);
		}
		if (House->Is_Player_Control()) {
			return(IsDiscoveredByPlayer ? true : false);
		}

		int height = Class->Height() * CELL_LEPTON_H - CELL_LEPTON;
		int width = Class->Width() * CELL_LEPTON_W - CELL_LEPTON;
		bool shrouded = Map.Is_Shrouded_Apparent(PositionCoord) && Map.Is_Shrouded_Apparent(PositionCoord + Coord(width, height)) && MainWindow;

		if (Visual_Character() != VISUAL_HIDDEN && !IsFogged && !shrouded) {
			return(true);
		}
		if (!Is_Sensed_By_Player()) {
			return(false);
		}
		if (!PlayerPtr->Shares_View_With(House) && !IsFogged && !shrouded) {
			detected = DETECTED_CLOAKED;
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// Records that a spy has infiltrated this building.
/// This routine is called when a spy makes it inside. The spying house is handed whatever
/// intelligence this building type is worth -- radar coverage and power plant readings.
/// With Rule->SpyEffects the owner also suffers a radar or power blackout, and a refinery or
/// silo hands the spying house a share of the owner's money.
/// </summary>
/// <param name="house">The house that has gained the intelligence.</param>
/// <returns>Returns with the credits stolen.</returns>
int BuildingClass::Spied_By(HouseClass * house)
{
	// Keyed by house, not side: several players in one match can share a side.
	SpiedBy |= 1 << house->HeapID;
	if (Class->IsRadar) {
		House->Update_Spied_Radar(house);
	}
	if (Class->Power > 0) {
		House->Update_Spied_Power_Plants();
	}
	if (!House->Is_Ally(house) && House->Is_Threat_Node_Host(this)) {
		House->Threat_Node_Lost(true);
	}
	bool ion_hijacked = false;
	if (RuleGate::Spy_Ion_Hijack() && !House->Is_Ally(house) && Is_Ion_Host()) {
		IsIonHijacked = true;
		ion_hijacked = true;
	}
	Achievements_Note_Spy(this, house, ion_hijacked);

	int stolen = 0;
	if (Rule->SpyEffects && !House->Is_Ally(house)) {
		House->Spy_Blackout(Class->IsRadar, Class->Power > 0);

		if (Class->IsRefinery || Class->Capacity > 0) {
			long long share = (long long)std::max(House->Own_Money(), 0) * Rule->SpyMoneyStealPercent / 100;
			if (Rule->SpyMoneyStealMax > 0) {
				share = std::min<long long>(share, Rule->SpyMoneyStealMax);
			}
			stolen = (int)share;
			if (stolen > 0) {
				// The theft is the owner's alone, not a pool's, and only what the owner really lost changes hands.
				stolen = Cheats::Is_On(House, CHEAT_MONEYBAGS) ? 0 : House->Take_Money(stolen);
				house->Refund_Money(stolen);
			}
		}
	}
	Mark(MARK_CHANGE);
	return(stolen);
}


/// <summary>
/// Reports whether this building hosts an Ion Cannon: a plug that powers it up, or the building
/// itself, grants a super weapon of the Ion Cannon kind (the GDI Upgrade Center and its uplink).
/// </summary>
bool BuildingClass::Is_Ion_Host(void) const
{
	auto const is_ion = [](int super) {
		return(super >= 0 && super < SuperWeaponTypes.Count() && SuperWeaponTypes[super]->Type == SUPER_ION_CANNON);
	};
	if (is_ion(Class->SuperWeapon) || is_ion(Class->SuperWeapon2) || is_ion(Class->SuperWeapon3)) {
		return(true);
	}
	for (int index = 0; index < BuildingTypes.Count(); index++) {
		BuildingTypeClass const * plug = BuildingTypes[index];
		if (plug != NULL && !plug->PowersUpBuilding.empty() && stricmp(plug->PowersUpBuilding, Class->IniName) == 0
			&& (is_ion(plug->SuperWeapon) || is_ion(plug->SuperWeapon2) || is_ion(plug->SuperWeapon3))) {
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Reports whether the local player's house, or with Rule->SpyEffects one of its allies, has
/// infiltrated this building. Presentation only.
/// </summary>
bool BuildingClass::Is_Spied_By_Player(void) const
{
	if (PlayerPtr == NULL || SpiedBy == 0) {
		return(false);
	}
	if (SpiedBy & (1 << PlayerPtr->HeapID)) {
		return(true);
	}
	if (Rule->SpyEffects) {
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * house = Houses[index];
			if (house != NULL && house != PlayerPtr && (SpiedBy & (1 << house->HeapID)) && PlayerPtr->Is_Ally(house)) {
				return(true);
			}
		}
	}
	return(false);
}


/// <summary>
/// Sells this building along with everything plugged into it.
/// Every upgrade is refunded and removed before the building itself is sold back, so the
/// owner is not shortchanged for the plugs he paid for.
/// </summary>
void BuildingClass::Sell_All_Upgrades(void)
{
	if (Class->IsTechBuilding) return;

	char level = UpgradeLevel;
	while (level > 0) {
		int cost = Upgrades[level - 1]->Cost_Of(House);
		House->Refund_Money(cost);
		Remove_Upgrade();
		House->RecalcPower = true;
		House->RecalcRadar = true;
		Adjust_House_Power(House);
		level = UpgradeLevel;
	}
	Sell_Back(true);
}


/// <summary>
/// Fetches the extra damage this building deals when it is destroyed.
/// Any tiberium sitting in the building's storage adds to the blast, which is why a full
/// refinery makes such a spectacular wreck.
/// </summary>
/// <returns>Returns with the collateral damage to inflict on the surroundings.</returns>
int BuildingClass::Get_Collateral_Damage(void) const
{
	int damage = 0;

	if (Storage.Get_Total_Amount() > 0) {
		for (int i = 0; i < Tiberiums.Count(); i++) {
			damage += Storage.Get_Amount(i) * Tiberiums[i]->Power;
		}
	}
	damage += BASECLASS::Get_Collateral_Damage();

	return(damage);
}


/// <summary>
/// Is this building really a vehicle that happens to be deployed?
/// A building that can undeploy back into a unit is counted as a vehicle rather than as a
/// structure. The construction yard is the deliberate exception to this.
/// </summary>
/// <returns>bool; Should this building be treated as a vehicle?</returns>
bool BuildingClass::Considered_Vehicle(void) const
{
	if (Class->UndeploysInto == NULL) {
		return(false);
	}
	if (Class->IsConstructionYard) {
		return(false);
	}
	return(true);
}


/// <summary>
/// Fetches the super weapon that this building grants.
/// A super weapon that names an auxiliary building is only granted while the owner
/// actually has one of those buildings standing.
/// </summary>
/// <returns>Returns with the super weapon granted, or SUPER_NONE if there is none.</returns>
SuperWeaponType BuildingClass::Fetch_Super_Weapon(void) const
{
	if (Class->SuperWeapon != SUPER_NONE) {
		BuildingTypeClass const * aux = SuperWeapons[Class->SuperWeapon]->Class->AuxBuilding;
		if (aux != NULL) {
			bool const aux_is_upgrade = !aux->PowersUpBuilding.empty();
			if (!UpgradePreq::Is_Aux_Building_Satisfied(
					true,
					aux_is_upgrade,
					House->ABQuantity.Value(aux->HeapID),
					aux_is_upgrade && House->Has_Installed_Upgrade(aux))) {
				return(SUPER_NONE);
			}
		}
	}
	return(Class->SuperWeapon);
}


/// <summary>
/// Fetches the second super weapon that this building grants.
/// A super weapon that names an auxiliary building is only granted while the owner
/// actually has one of those buildings standing.
/// </summary>
/// <returns>Returns with the super weapon granted, or SUPER_NONE if there is none.</returns>
SuperWeaponType BuildingClass::Fetch_Super_Weapon2(void) const
{
	if (Class->SuperWeapon2 != SUPER_NONE) {
		BuildingTypeClass const * aux = SuperWeapons[Class->SuperWeapon2]->Class->AuxBuilding;
		if (aux != NULL) {
			bool const aux_is_upgrade = !aux->PowersUpBuilding.empty();
			if (!UpgradePreq::Is_Aux_Building_Satisfied(
					true,
					aux_is_upgrade,
					House->ABQuantity.Value(aux->HeapID),
					aux_is_upgrade && House->Has_Installed_Upgrade(aux))) {
				return(SUPER_NONE);
			}
		}
	}
	return(Class->SuperWeapon2);
}


/// <summary>
/// Fetches the third super weapon that this building grants (rules-only SuperWeapon3).
/// A super weapon that names an auxiliary building is only granted while the owner
/// actually has one of those buildings standing.
/// </summary>
/// <returns>Returns with the super weapon granted, or SUPER_NONE if there is none.</returns>
SuperWeaponType BuildingClass::Fetch_Super_Weapon3(void) const
{
	if (Class->SuperWeapon3 != SUPER_NONE) {
		BuildingTypeClass const * aux = SuperWeapons[Class->SuperWeapon3]->Class->AuxBuilding;
		if (aux != NULL) {
			bool const aux_is_upgrade = !aux->PowersUpBuilding.empty();
			if (!UpgradePreq::Is_Aux_Building_Satisfied(
					true,
					aux_is_upgrade,
					House->ABQuantity.Value(aux->HeapID),
					aux_is_upgrade && House->Has_Installed_Upgrade(aux))) {
				return(SUPER_NONE);
			}
		}
	}
	return(Class->SuperWeapon3);
}


/// <summary>
/// Free-function wrapper forwarding to BuildingClass::Fetch_Super_Weapon3().
/// </summary>
SuperWeaponType Fetch_Building_Super_Weapon3(BuildingClass const * building)
{
	if (building == NULL || building->Class == NULL) {
		return(SUPER_NONE);
	}
	return(building->Fetch_Super_Weapon3());
}


/// <summary>
/// Scatters any infantry that were heading into this building.
/// This routine is used when the building can no longer take the infantry that were on
/// their way to it, so that they do not gather on its doorstep.
/// </summary>
void BuildingClass::Scatter_Incoming_Infantry(void) const
{
	for (int i = 0; i < Infantry.Count(); i++) {
		InfantryClass * infantry = Infantry[i];
		BuildingClass * building = Map[infantry->Destination_Coord()].Cell_Building();
		if (infantry->IsActive && building != NULL && building == this) {
			if (infantry->NavCom == NULL || infantry->NavCom == building) {
				infantry->Scatter(COORD_NONE, true, true);
			}
		}
	}
	if (RuleGate::Smart_Engineer_Dispatch() && Class != NULL && Tag == NULL) {
		bool const bridge_hut = Class->IsBridgeRepairHut;
		bool const bridge_done = bridge_hut && !Map.Can_Repair_Bridge(Center_Coord());
		for (int i = 0; i < Infantry.Count(); i++) {
			InfantryClass * infantry = Infantry[i];
			if (infantry == NULL || !infantry->IsActive || infantry->IsInLimbo || infantry->Strength <= 0) {
				continue;
			}
			if (infantry->Class == NULL || !infantry->Class->IsEngineer || infantry->Mission != MISSION_CAPTURE) {
				continue;
			}
			if (infantry->NavCom != this && infantry->TarCom != this) {
				continue;
			}
			bool const stop_engineer = bridge_hut
				? bridge_done
				: (House != NULL && infantry->House != NULL && House->Is_Ally(infantry->House) && !Is_Engineer_Capturable_Ally(infantry->House));
			if (stop_engineer) {
				infantry->Assign_Target(NULL);
				infantry->Assign_Destination(NULL);
				infantry->Enter_Idle_Mode();
				if (Map[infantry->Get_Coord()].Cell_Building() == this) {
					infantry->Scatter(COORD_NONE, true, true);
				}
			}
		}
	}
	for (int i = 0; i < Units.Count(); i++) {
		UnitClass * unit = Units[i];
		if (unit != NULL && unit->IsActive && unit->Class->IsEngineer) {
			BuildingClass * building = Map[unit->Destination_Coord()].Cell_Building();
			if (building != NULL && building == this && (unit->NavCom == NULL || unit->NavCom == building)) {
				unit->Scatter(COORD_NONE, true, true);
			}
		}
	}
}


/// <summary>
/// Can this building cloak itself at this time?
/// A building will not bother cloaking while an enemy detector is standing alongside it,
/// since it would only be revealed again straight away.
/// </summary>
/// <returns>bool; May the building cloak now?</returns>
bool BuildingClass::Is_Ready_To_Cloak(void) const
{
	if (BASECLASS::Is_Ready_To_Cloak()) {
		Cell cell = PositionCell;
		int width = Class->Width();
		int height = Class->Height();
		for (int x = -1; x <= width; x++) {
			for (int y = -1; y <= height; y++) {
				TechnoClass * tech = Map[cell + Cell(x, y)].Cell_Techno();
				if (tech == (TechnoClass *)this) {
					tech = Map[cell + Cell(x, y)].Cell_Infantry();
				}
				if (tech != NULL && !tech->House->Is_Ally(this)) {
					if (tech->TClass->IsScanner) {
						return(false);
					}
				}
			}
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// Should this cloaked building reveal itself?
/// On top of the usual reasons a cloaked object decloaks, a building is given away by an
/// enemy detector standing alongside it.
/// </summary>
/// <returns>bool; Should the building drop its cloak?</returns>
bool BuildingClass::Should_Uncloak(void) const
{
	if (!BASECLASS::Should_Uncloak()) {
		Cell cell = PositionCell;
		int width = Class->Width();
		int height = Class->Height();
		for (int x = -1; x <= width; x++) {
			for (int y = -1; y <= height; y++) {
				TechnoClass * tech = Map[cell + Cell(x, y)].Cell_Techno();
				if (tech == (TechnoClass *)this) {
					tech = Map[cell + Cell(x, y)].Cell_Infantry();
				}
				if (tech != NULL && !tech->House->Is_Ally(this)) {
					if (tech->TClass->IsScanner) {
						return(true);
					}
				}
			}
		}
		return(false);
	}
	return(true);
}


/// <summary>
/// Should this building be handed over to the fog of war?
/// A building only fogs once every cell it occupies has been fogged. One that is still
/// partly in view is left alone.
/// </summary>
/// <returns>bool; Is the building completely fogged over?</returns>
bool BuildingClass::Should_Fog(void) const
{
	Cell cell = PositionCell;
	Cell const * occupy = Class->Occupy_List();
	while (*occupy != REFRESH_EOL) {
		if (!Map[*occupy + cell].IsFogged) {
			return(false);
		}
		occupy++;
	}
	return(true);
}


/// <summary>
/// Hands this building over to the fog of war.
/// A fogged stand-in is created and attached to every cell of the building's footprint so
/// that the shrouded map still shows the building after the real object has passed out of
/// view. The building is deselected as part of the process.
/// </summary>
/// <param name="fogged_objects">The fogged object list the caller is building up for the
/// cell below. May be NULL.</param>
/// <param name="cellptr">The cell whose list is supplied above. May be NULL.</param>
/// <param name="fade">Should the fogged stand-in be drawn?</param>
void BuildingClass::Make_Fogged(DynamicVectorClass<FoggedObjectClass *> * fogged_objects, CellClass * cellptr, bool fade)
{
	Cell const * occupy = Class->Occupy_List();

	Unselect();
	FoggedObjectClass * fogged_object = new FoggedObjectClass(this, fade);

	Cell cell = PositionCell;
	while (*occupy != REFRESH_EOL) {
		CellClass * cptr = &Map[cell + *occupy];
		if (cellptr != NULL && cptr == cellptr) {
			fogged_objects->Add(fogged_object);
		} else {
			DynamicVectorClass<FoggedObjectClass *> * new_fogged_objects = cptr->FoggedObjects;
			if (new_fogged_objects != NULL) {
				new_fogged_objects->Add(fogged_object);
			} else {
				cptr->FoggedObjects = new DynamicVectorClass<FoggedObjectClass *>;
				cptr->FoggedObjects->Resize(1);
				cptr->FoggedObjects->Set_Growth_Step(1);
				cptr->FoggedObjects->Add(fogged_object);
			}
		}
		occupy++;
	}
}


/// <summary>
/// Builds the transformation matrix for this building's voxel barrel.
/// This routine is used by the voxel draw code to place the barrel. The pivot offsets and
/// the scale come from the building type, while the rotation and pitch track the turret
/// as it aims.
/// </summary>
/// <returns>Returns with the matrix that positions the barrel on the building.</returns>
Matrix3D BuildingClass::Get_Barrel_Matrix(void) const
{
	Matrix3D matrix;
	matrix.Make_Identity();

	matrix.Translate_X(Class->VoxelBarrelOffsetToBuildingPivotPoint.X);
	matrix.Translate_Y(Class->VoxelBarrelOffsetToBuildingPivotPoint.Y);
	matrix.Translate_Z(Class->VoxelBarrelOffsetToBuildingPivotPoint.Z);

	matrix.Rotate_Z(PrimaryFacing.Current().As_Radian32());

	matrix.Translate_X(Class->VoxelBarrelOffsetToRotatePivotPoint.X);
	matrix.Translate_Y(Class->VoxelBarrelOffsetToRotatePivotPoint.Y);
	matrix.Translate_Z(Class->VoxelBarrelOffsetToRotatePivotPoint.Z);

	matrix.Rotate_Y(-(BarrelPitch.Current().As_Radian32()));

	matrix.Translate_X(Class->VoxelBarrelOffsetToPitchPivotPoint.X);
	matrix.Translate_Y(Class->VoxelBarrelOffsetToPitchPivotPoint.Y);
	matrix.Translate_Z(Class->VoxelBarrelOffsetToPitchPivotPoint.Z);

	float scale = Class->VoxelBarrelScale;
	matrix.Scale_X(scale);
	matrix.Scale_Y(scale);
	matrix.Scale_Z(scale);

	return(matrix);
}


/// <summary>
/// Starts this building's turret charging up.
/// A building with a charge up weapon plays its turret animation while the charge builds,
/// which is what warns everyone nearby that the obelisk is about to fire. The request is
/// ignored if the turret is already charged.
/// </summary>
void BuildingClass::Charge_Turret(void)
{
	if (!IsCharged) {
		Begin_Anim(BANIM_TURRET, HealthRatio <= Rule->ConditionYellow);
		BuildingStage.Set_Stage(Anims[BANIM_TURRET] != NULL ? Anims[BANIM_TURRET]->Class->Start : 0);
		Set_Turret_Frame();
		IsCharging = true;
		if (Class->IsTurretAnimExclusive) {
			End_Anim(BANIM_ACTIVE_TWO);
		}
	}
}


/// <summary>
/// Dumps whatever charge this building's turret was holding.
/// This routine is called once the charged weapon has fired, or when the charge up must
/// be abandoned. Buildings whose turret animation locks out the active animation have
/// that animation started up again here.
/// </summary>
void BuildingClass::Discharge_Turret(void)
{
	IsCharging = false;
	IsCharged = false;
	BuildingStage.Set_Stage(0);
	BuildingStage.Set_Rate(0);
	if (Class->IsTurretAnimExclusive) {
		End_Anim(BANIM_TURRET);
		Begin_Anim(BANIM_ACTIVE_TWO, HealthRatio <= Rule->ConditionYellow);
	} else {
		Set_Turret_Frame();
	}
}


/// <summary>
/// Fetches the persistent class identifier for this building.
/// This routine is part of the persistence support. The save code writes this identifier
/// ahead of the object so that the loader knows what kind of object to create.
/// </summary>
/// <param name="retval">Pointer to the identifier to fill in.</param>
/// <returns>Returns with S_OK, or E_POINTER if no destination was supplied.</returns>
HRESULT STDMETHODCALLTYPE BuildingClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_BuildingClass;
	return(S_OK);
}


/// <summary>
/// Determines what kind of object this is.
/// </summary>
/// <returns>Returns with RTTI_BUILDING.</returns>
RTTIType BuildingClass::Fetch_RTTI(void) const
{
	return(RTTI_BUILDING);
}


/// <summary>
/// Fetches the displayable name of this building.
/// </summary>
/// <returns>Returns with a pointer to the human readable name of this building.</returns>
char const * BuildingClass::Full_Name(void) const
{
	return(Class->GivenName);
}


/// <summary>
/// Fetches the type class this building was created from.
/// </summary>
/// <returns>Returns with a pointer to the building type class that holds this building's
/// static data.</returns>
ObjectTypeClass const * BuildingClass::Class_Of(void) const
{
	return(Class);
}


/// <summary>
/// Fetches the coordinate that this building is rendered about.
/// The drawing code works from the upper left corner of the building's footprint rather
/// than from the center of its cell, so the position is shifted back by half a cell.
/// </summary>
/// <returns>Returns with the coordinate to render this building at.</returns>
Coord BuildingClass::Render_Coord(void) const
{
	return(PositionCoord - Coord(CELL_LEPTON/2,CELL_LEPTON/2,0));
}


/*
**	RA2/Yuri's Revenge tech structures.
**
**	  Tech Hospital  -- any Hospital=yes type (CAHOSP). While a house owns one, all of its
**	                    infantry anywhere on the map heal gradually (YR Tech Hospital).
**	                    Injured infantry may still be ordered inside for a full heal.
**	  Tech Mech Bay  -- CAMACH (OLL Tech Mech Bay / Machine Shop). While a house owns one,
**	                    all of its ground/naval vehicles repair gradually anywhere on the map
**	                    (YR Tech Machine Shop), in addition to drive-on pad repair. Aircraft
**	                    and infantry (cyborgs included) are not repaired by it.
**	  Mutant Hovel   -- the subterranean dwelling CA0008. A Prerequisite= naming
**	                    either is met by owning any hovel; it gates the mutant infantry for
**	                    human and computer houses alike (see HouseClass::Can_Build).
**
**	All three are neutral map objects captured by engineers. The kind of a type comes from its
**	saved Hospital= flag or from its fixed IniName (Tech_Name_Flags), so no saved state is
**	added. Ownership is read from the house's ABQuantity counters, which follow capture and
**	destruction. Several hospitals (or mech bays) stack, as in YR, but only up to
**	TECH_STACK_CAP of them count.
*/
// An owned hospital heals its owner's infantry map-wide only under the Definitive rules.
static inline bool Hospital_Heals_Map_Wide(void) { return(Rulesets::Is_Definitive()); }

static bool Tech_Kind_Match(BuildingTypeClass const * btype, int kind)
{
	switch (kind) {
		case TECHKIND_HOSPITAL:
			return(Hospital_Heals_Map_Wide() && btype->IsHospital);
		case TECHKIND_MECH_BAY:
			// Passive map-wide vehicle repair applies only under Definitive rules.
			return(Rulesets::Is_Definitive() && (btype->Tech_Name_Flags() & BuildingTypeClass::TECHNAME_MECH_BAY) != 0);
		case TECHKIND_MUTANT_HOVEL:
			return((btype->Tech_Name_Flags() & BuildingTypeClass::TECHNAME_MUTANT_HOVEL) != 0);
		default:
			return(false);
	}
}


/// <summary>
/// Counts the active tech structures of one kind that a house owns (TECHKIND_*).
/// </summary>
int Tech_Structure_Count(HouseClass const * house, int kind)
{
	if (house == NULL) return(0);
	int count = 0;
	for (int index = 0; index < BuildingTypes.Count(); index++) {
		BuildingTypeClass const * btype = BuildingTypes[index];
		if (btype != NULL && Tech_Kind_Match(btype, kind)) {
			count += house->ABQuantity.Value(btype->Fetch_Heap_ID());
		}
	}
	return(count);
}


/// <summary>
/// Is a building-type prerequisite met by this house? A Mutant Hovel prerequisite is met by
/// owning any hovel type; every other type must be owned itself.
/// </summary>
bool Tech_Prerequisite_Met(HouseClass const * house, BuildingTypeClass const * btype)
{
	if (house == NULL || btype == NULL) return(false);
	if (house->ABQuantity.Value(btype->Fetch_Heap_ID()) > 0) return(true);
	if (Tech_Kind_Match(btype, TECHKIND_MUTANT_HOVEL)) {
		// A mode with the Forgotten on every side waives the hovel.
		return(GameModes::Active().Forgotten || Tech_Structure_Count(house, TECHKIND_MUTANT_HOVEL) > 0);
	}
	return(false);
}


enum { TECH_STACK_CAP = 2 };


/// <summary>
/// Map-wide healing granted by owned tech structures. Called by HouseClass::AI every frame;
/// a house only does work on its own staggered tick ([General] SelfHealInfantryFrames /
/// SelfHealUnitFrames, offset by the house ID), then makes one pass over the fixed-order
/// Infantry or Units vector. Integer math only, no random numbers.
/// </summary>
void Tech_Structure_Heal_AI(HouseClass * house)
{
	if (house == NULL || house->IsDefeated || Frame <= 0 || Is_Neutral_Or_Special_House(house)) return;

	int const inf_frames = Rule->SelfHealInfantryFrames > 0 ? Rule->SelfHealInfantryFrames : 50;
	int const unit_frames = Rule->SelfHealUnitFrames > 0 ? Rule->SelfHealUnitFrames : 75;
	int const stagger = (house->ID & 0xFF) * 7;
	bool const inf_tick = ((Frame + stagger) % inf_frames) == 0;
	bool const unit_tick = ((Frame + stagger) % unit_frames) == 0;
	if (!inf_tick && !unit_tick) return;

	if (inf_tick) {
		int const hospitals = std::min<int>(Tech_Structure_Count(house, TECHKIND_HOSPITAL), TECH_STACK_CAP);
		if (hospitals > 0) {
			int const amount = (Rule->SelfHealInfantryAmount > 0 ? Rule->SelfHealInfantryAmount : 20) * hospitals;
			for (int index = 0; index < Infantry.Count(); index++) {
				InfantryClass * inf = Infantry[index];
				if (inf == NULL || inf->House != house || !inf->IsActive || inf->IsInLimbo || inf->Strength <= 0) continue;
				int const max = inf->Class->MaxStrength;
				if (inf->Strength < max) {
					inf->Strength = std::min(max, (int)inf->Strength + amount);
				}
			}
		}
	}

	if (unit_tick) {
		int const bays = std::min<int>(Tech_Structure_Count(house, TECHKIND_MECH_BAY), TECH_STACK_CAP);
		if (bays > 0) {
			int const amount = (Rule->SelfHealUnitAmount > 0 ? Rule->SelfHealUnitAmount : 5) * bays;
			for (int index = 0; index < Units.Count(); index++) {
				UnitClass * unit = Units[index];
				if (unit == NULL || unit->House != house || !unit->IsActive || unit->IsInLimbo || unit->Strength <= 0) continue;
				if (!unit->Considered_Vehicle()) continue;
				int const max = unit->Class->MaxStrength;
				if (unit->Strength < max) {
					unit->Strength = std::min(max, (int)unit->Strength + amount);
					/*
					**	As with SelfHealing=yes: a vehicle repaired out of the yellow stops smoking.
					*/
					if (unit->HealthRatio > Rule->ConditionYellow && unit->ParticleSystems[ATTACHED_PARTICLE_DAMAGE] != NULL) {
						unit->ParticleSystems[ATTACHED_PARTICLE_DAMAGE]->Delete_Me();
					}
				}
			}
		}
	}
}


/// <summary>
/// Render-only query for the healing indicator drawn by TechnoClass::Draw_Insignia.
/// Returns 1 for an injured infantryman whose house owns a hospital (red cross), 2 for a
/// damaged vehicle whose house owns a mech bay (wrench), otherwise 0. House ownership is
/// cached per house for one game frame; the cache is presentation state only.
/// </summary>
int Tech_Heal_Indicator(TechnoClass const * techno)
{
	if (techno == NULL || techno->House == NULL || techno->TClass == NULL) return(0);
	if (techno->Strength <= 0 || techno->Strength >= techno->TClass->MaxStrength) return(0);

	int kind;
	if (techno->RTTI == RTTI_INFANTRY) {
		kind = TECHKIND_HOSPITAL;
	} else if (techno->RTTI == RTTI_UNIT && techno->Considered_Vehicle()) {
		kind = TECHKIND_MECH_BAY;
	} else {
		return(0);
	}

	struct TechHealCacheStruct {
		HouseClass const * House = NULL;
		int Frame = -1;
		bool Hospital = false;
		bool MechBay = false;
	};
	static std::vector<TechHealCacheStruct> _cache;

	HouseClass const * house = techno->House;
	int const slot = (int)house->HeapID;
	if (slot < 0 || slot > 255) return(0);
	if ((int)_cache.size() <= slot) _cache.resize(slot + 1);
	TechHealCacheStruct & entry = _cache[slot];
	if (entry.House != house || entry.Frame != Frame) {
		entry.House = house;
		entry.Frame = Frame;
		bool const eligible = !house->IsDefeated && !Is_Neutral_Or_Special_House(house);
		entry.Hospital = eligible && Tech_Structure_Count(house, TECHKIND_HOSPITAL) > 0;
		entry.MechBay = eligible && Tech_Structure_Count(house, TECHKIND_MECH_BAY) > 0;
	}

	if (kind == TECHKIND_HOSPITAL) return(entry.Hospital ? 1 : 0);
	return(entry.MechBay ? 2 : 0);
}

/// <summary>
/// Paves the open ground bordering a structure.
/// A house that keeps a paved base (see aipersonality.h) calls this as each structure goes
/// up, so that the spacing its planner leaves between structures fills in as streets. Only
/// level, clear ground at the structure's own height is paved.
/// </summary>
static void Pave_Around(BuildingClass * building)
{
	HouseClass * house = building->House;
	if (ScenarioInit || house == NULL || !AIPersonality::Of(house).PavesBase) {
		return;
	}

	BuildingTypeClass const * type = building->Class;
	if (type->IsWall || type->IsGate || type->IsLaserFence || type->IsLaserFencePost || type->IsFirestormWall || type->ToTile != NULL || type->IsInvisibleInGame) {
		return;
	}

	/*
	**	The pavement the house's own side builds, or failing that anyone's.
	*/
	BuildingTypeClass * paver = NULL;
	int ownable = 1 << HouseTypes.ID(house->Class);
	for (int index = 0; index < BuildingTypes.Count(); index++) {
		BuildingTypeClass * candidate = BuildingTypes[index];
		if (candidate != NULL && candidate->ToTile != NULL) {
			if (candidate->Ownable & ownable) {
				paver = candidate;
				break;
			}
			if (paver == NULL) {
				paver = candidate;
			}
		}
	}
	if (paver == NULL) {
		return;
	}

	Cell origin = building->PositionCoord.As_Cell();
	int width = type->Width();
	int height = type->Height();
	int level = Map[origin].Height;

	/*
	**	Normally the one cell border of the structure. In a planned base it is the whole
	**	district the structure stands in, with the roads around it.
	*/
	int left = -1;
	int top = -1;
	int right = width;
	int bottom = height;
	Rect tile;
	if (AIPersonality::Of(house).GridBase && UrbanPlan::Tile_Rect(house, origin, tile)) {
		left = tile.X - origin.X;
		top = tile.Y - origin.Y;
		right = left + tile.Width - 1;
		bottom = top + tile.Height - 1;
	}

	for (int y = top; y <= bottom; y++) {
		for (int x = left; x <= right; x++) {
			if (x >= 0 && x < width && y >= 0 && y < height) {
				continue;
			}
			Cell cell = origin + Cell(x, y);
			if (!Map.In_Radar(cell) || !Map.In_Local_Radar(cell, false)) {
				continue;
			}
			CellClass * cptr = &Map[cell];
			if (cptr->Ramp != 0 || cptr->Height != level || cptr->Smudge != SMUDGE_NONE) {
				continue;
			}
			if (cptr->ITType == paver->ToTile->HeapID || cptr->Land_Type() == LAND_ROAD || cptr->Land_Type() == LAND_TIBERIUM) {
				continue;
			}
			if (!cptr->Is_Clear_To_Build(paver->Speed, paver, house)) {
				continue;
			}
			IsometricTileClass * paving = (IsometricTileClass *)paver->ToTile->Create_One_Of(house);
			if (paving != NULL) {
				paving->Unlimbo(Coord(cell));
			}
		}
	}

	for (int y = top - 1; y <= bottom + 1; y++) {
		for (int x = left - 1; x <= right + 1; x++) {
			Cell cell = origin + Cell(x, y);
			if (Map.In_Radar(cell)) {
				Map[cell].Register_For_Redraw();
			}
		}
	}
}


bool BuildingClass::Should_Enable_AI_Repair(void) const
{
	return(AIRepairRules::Should_Enable_AI_Repair(
		House == NULL || House->Is_Human_Player(),
		Session.Type == GAME_NORMAL,
		House == NULL || House->Class == NULL || House->Class->IsMultiplayPassive,
		ScenarioInit != 0,
		Rule != NULL && Rule->IsAIRepairBaseNodes));
}
