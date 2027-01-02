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

/* $Header: /CounterStrike/TERRAIN.CPP 1     3/03/97 10:25a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : TERRAIN.CPP                                                  *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : April 29, 1994                                               *
 *                                                                                             *
 *                  Last Update : October 4, 1996 [JLB]                                        *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   TerrainClass::AI -- Process the terrain object AI.                                        *
 *   TerrainClass::Can_Enter_Cell -- Determines if the terrain object can exist in the cell.   *
 *   TerrainClass::Catch_Fire -- Catches the terrain object on fire.                           *
 *   TerrainClass::Center_Coord -- Fetches the center point coordinate for terrain object.     *
 *   TerrainClass::Debug_Dump -- Displays the status of the terrain object.                    *
 *   TerrainClass::Draw_It -- Renders the terrain object at the location specified.            *
 *   TerrainClass::Fire_Out -- Handles when fire has gone out.                                 *
 *   TerrainClass::Heath_Ratio -- Determines the health ratio for the terrain object.          *
 *   TerrainClass::Init -- Initialize the terrain object tracking system.                      *
 *   TerrainClass::Limbo -- Handles terrain specific limbo action.                             *
 *   TerrainClass::Mark -- Marks the terrain object on the map.                                *
 *   TerrainClass::Radar_Icon -- Fetches pointer to radar icon to use.                         *
 *   TerrainClass::Read_INI -- Reads terrain objects from INI file.                            *
 *   TerrainClass::Start_To_Crumble -- Initiates crumbling of terrain (tree) object.           *
 *   TerrainClass::Take_Damage -- Damages the terrain object as specified.                     *
 *   TerrainClass::Target_Coord -- Returns with the target coordinate.                         *
 *   TerrainClass::TerrainClass -- This is the constructor for a terrain object.               *
 *   TerrainClass::Unlimbo -- Unlimbo terrain object onto the map.                             *
 *   TerrainClass::Write_INI -- Write all terrain objects to the INI database specified.       *
 *   TerrainClass::delete -- Deletes a terrain object.                                         *
 *   TerrainClass::new -- Creates a new terrain object.                                        *
 *   TerrainClass::~TerrainClass -- Default destructor for terrain class objects.              *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#define INCLUDE_COM
#include "always.h"

#include "terrain.h"

#include "_convert.h"
#include "_map.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "_theater.h"
#include "anim.h"
#include "builtype.h"
#include "ccrand.h"
#include "cell.h"
#include "combat.h"
#include "daylift.h"
#include "draw.h"
#include "findmake.h"
#include "gasvents.h"
#include "globals.h"
#include "gpumesh.h"
#include "tiberium3d.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "hdpictures.h"
#include "scenario.h"
#include "shapeset.h"
#include "shpmeta.h"
#include "treemesh.h"
#include "groundblock.h"
#include "incdec.h"
#include "inline.h"
#include "ion.h"
#include "isotype.h"
#include "gamemode.h"
#include "light.h"
#include "renderinterp.h"
#include "trafficsignal.h"
#include "weathersurface.h"
#include "lightcon.h"
#include "modelahead.h"
#include "observerzoom.h"
#include "picturerow.h"
#include "plantfall.h"
#include "raindouse.h"
#include "rect.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "scenario.h"
#include "scheme.h"
#include "shaderfx.h"
#include "shapeset.h"
#include "spritefx.h"
#include "streamsched.h"
#include "damagefx.h"
#include "sun.h"
#include "tactical.h"
#include "tc_engine_glue.h"
#include "terrainanim.h"
#include "terrainlight.h"
#include "terrainspreader.h"
#include "terrtype.h"
#include "theatertraits.h"
#include "tiberium.h"
#include "wallsight.h"
#include "tibflora.h"
#include "tracker.h"
#include "treeburn.h"
#include "treelift.h"
#include "warhead.h"


static uint32_t _TerrainStaticGridRev = 1u;
static int _TerrainRectEpoch = 1;
static int _TerrainRectLastLoadCount = -1;
static int _TerrainRectLastFloraRev = -1;
static uint32_t _TerrainRectLastGroundRev = 0u;

static int Current_Terrain_Rect_Epoch(void)
{
	int const load_count = IsometricTileTypeClass::LoadCount;
	int const flora_rev = TiberiumFlora::Revision();
	uint32_t const ground_rev = GpuTerrain_Ground_Change_Revision();
	if (load_count != _TerrainRectLastLoadCount || flora_rev != _TerrainRectLastFloraRev || ground_rev != _TerrainRectLastGroundRev) {
		_TerrainRectLastLoadCount = load_count;
		_TerrainRectLastFloraRev = flora_rev;
		_TerrainRectLastGroundRev = ground_rev;
		if (++_TerrainRectEpoch == 0) {
			_TerrainRectEpoch = 1;
		}
		++_TerrainStaticGridRev;
	}
	return(_TerrainRectEpoch);
}

uint32_t Terrain_Static_Grid_Revision(void)
{
	Current_Terrain_Rect_Epoch();
	return(_TerrainStaticGridRev);
}

#include "draw.hh"
#include "ramp.hh"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_map>
#include <vector>

// How much brighter than its art a living plant that seeds Tiberium glows at full night.
static constexpr float SEEDER_GLOW = 1.0f;
static constexpr float SEEDER_LIFT = 0.35f;		// And how much of the color of its light comes on top.
static constexpr float TRODDEN_DOWN = 0.75f;	// So much of its height the model of low growth loses under a unit.


char const * const TerrainClass::INI_NAME = "Terrain";


/***********************************************************************************************
 * TerrainClass::~TerrainClass -- Default destructor for terrain class objects.                *
 *                                                                                             *
 *    This is the default destructor for terrain objects. It will remove the object from the   *
 *    map and tracking systems, but only if the game is running. Otherwise, it does nothing.   *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/23/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
TerrainClass::~TerrainClass(void)
{
	++_TerrainStaticGridRev;
	Destroy_Light_Source();
	Detach_This_From_All(this);
	Terrains.Delete(this);

	if (GameActive && Class) {
		IsActive = true;
		TerrainClass::Limbo();
	}

	TargetTracker.Remove_Index(Fetch_ID());
}


void TerrainClass::Destroy_Light_Source(void)
{
	if (LightSource != NULL) {
		LightSource->Disable(false);
		delete LightSource;
		LightSource = NULL;
	}
}


/// <summary>
/// Gives this terrain object the light its type has, in place of the one it had.
/// </summary>
void TerrainClass::Renew_Light_Source(void)
{
	++_TerrainStaticGridRev;
	Destroy_Light_Source();
	if (Class != NULL && TerrainLight::Should_Emit_Light(Class->IsLightEnabled, Class->LightIntensity, Class->LightVisibility)) {
		LightSource = new LightSourceClass(Center_Coord(), Class->LightVisibility, Class->LightIntensity, Class->LightRedTint, Class->LightGreenTint, Class->LightBlueTint);
		LightSource->Enable();
	}
}


/***********************************************************************************************
 * TerrainClass::Take_Damage -- Damages the terrain object as specified.                       *
 *                                                                                             *
 *    This routine is called when damage is to be inflicted upon the terrain object. It is     *
 *    through this routine that terrain objects are attacked and thereby destroyed. Not all    *
 *    terrain objects can be damaged by this routine however.                                  *
 *                                                                                             *
 * INPUT:   damage      -- The damage points to inflict (raw).                                 *
 *                                                                                             *
 *          warhead     -- The warhead type the indicates the kind of damage. This is used to  *
 *                         determine if the terrain object is damaged and if so, by how much.  *
 *                                                                                             *
 * OUTPUT:  bool; Was the terrain object destroyed by this damage?                             *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/24/1994 JLB : Created.                                                                 *
 *   11/22/1994 JLB : Shares base damage handler for techno objects.                           *
 *   12/11/1994 JLB : Shortens attached burning animations.                                    *
 *=============================================================================================*/
ResultType TerrainClass::Take_Damage(int & damage, int distance, WarheadTypeClass const * warhead, TechnoClass * source, bool forced, bool no_crew)
{
	ResultType res = RESULT_NONE;

	if (!warhead) return(RESULT_NONE);

	/*
	**	Small arms can never destroy a terrain element.
	*/
	if (warhead->IsWoodDestroyer && !Class->IsImmune) {

		res = BASECLASS::Take_Damage(damage, distance, warhead, source, forced, no_crew);

		if (res == RESULT_ALREADY_DESTROYED) {
			return(res);
		}

		if (!IsOnFire && damage > 0 && warhead->IsSparky) {
			if (Catch_Fire()) {
				ShaderFX::Tree_Lit(*this, COORD_NONE);
			}
		}

		/*
		**	If the terrain object is destroyed by this damage, then only remove it if it
		**	currently isn't on fire and isn't in the process of crumbling.
		*/
		if (res == RESULT_DESTROYED) {

			if (Class->IsTiberiumSpawn) {

				static int const _damage = 100;

				if (AnimTypeClass const * anim = Combat_Anim(_damage, Rule->C4Warhead, Map[Get_Coord()].Land_Type(), Get_Coord())) {
					new AnimClass(anim, Get_Coord(), 0, 1, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_ZGRAD), Get_Explosion_Z(Get_Coord()));
				}
				Explosion_Damage(Get_Coord(), _damage, NULL, Rule->C4Warhead, true);
				Chain_Reaction_Damage(Get_Cell());
			} else if (IsOnFire) {

				/*
				**	Attached flame animation should be shortened as much as possible so that
				**	crumbling can begin soon.
				*/
				Shorten_Attached_Anims(this);
			} else {
				Start_To_Crumble();
			}

			PlantFall::Destroyed(*this, source);	// Presentation only: it is seen falling (plantfall.h).
			TacticalMap->Register_Dirty_Area(Get_Render_Rect(), false);

			/*
			**	Remove this terrain object from the targeting computers of all other
			**	game objects. No use beating a dead horse.
			*/

			Detach_All();
			Delete_Me();
		}
	}
	return(res);
}


/***********************************************************************************************
 * TerrainClass::TerrainClass -- This is the constructor for a terrain object                  *
 *                                                                                             *
 *    This constructor for a terrain object will initialize the terrain                        *
 *    object with it's proper type and insert it into the access                               *
 *    tracking system.                                                                         *
 *                                                                                             *
 * INPUT:   type  -- The terrain object type.                                                  *
 *                                                                                             *
 *          cell  -- The location of the terrain object.                                       *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/02/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
TerrainClass::TerrainClass(TerrainTypeClass const * type, Cell const & cell) :
	BASECLASS(),
	Class((TerrainTypeClass *)type),
	IsOnFire(false),
	IsCrumbling(false),
	TiberiumExposure(0),
	TiberiumThreshold(0),
	RenderPixelPos(0,0),
	LightSource(NULL),
	CachedRectValid(false),
	CachedRectLoadCount(-1),
	CachedRectClass(NULL),
	CachedRectShape(NULL),
	CachedRectCoord(COORD_NONE),
	CachedRectTile(-1),
	CachedRectSubTile(0),
	CachedAbsPoint(0, 0),
	CachedAbsRect(RECT_NONE)
{
	Create_ID();
	Strength = Class->MaxStrength;
	if (cell != CELL_NONE) {
		if (!Unlimbo(Coord(cell))) {
			Delete_Me();
		}
	}

	Set_Rate(0);	// turn off animation
	Terrains.Add(this);
	TargetTracker.Add_Index(Fetch_ID(), this);
}


/// <summary>
/// Default constructor for a terrain object.
/// This routine is used when the object will be filled in from somewhere else, such as
/// by the load process. The object still adds itself to the terrain list and the target
/// tracker, exactly as a normally constructed one would.
/// </summary>
TerrainClass::TerrainClass(void) :
	BASECLASS(),
	Class(NULL),
	IsOnFire(false),
	IsCrumbling(false),
	TiberiumExposure(0),
	TiberiumThreshold(0),
	RenderPixelPos(0,0),
	LightSource(NULL),
	CachedRectValid(false),
	CachedRectLoadCount(-1),
	CachedRectClass(NULL),
	CachedRectShape(NULL),
	CachedRectCoord(COORD_NONE),
	CachedRectTile(-1),
	CachedRectSubTile(0),
	CachedAbsPoint(0, 0),
	CachedAbsRect(RECT_NONE)
{
	Terrains.Add(this);
	TargetTracker.Add_Index(Fetch_ID(), this);
}


/***********************************************************************************************
 * TerrainClass::Mark -- Marks the terrain object on the map.                                  *
 *                                                                                             *
 *    This routine will mark or remove the terrain object from the map                         *
 *    tracking system. This is typically called when the terrain object                        *
 *    is first created, when it is destroyed, and whenever it needs to be                      *
 *    redrawn.                                                                                 *
 *                                                                                             *
 * INPUT:   mark  -- The marking operation to perform.                                         *
 *                                                                                             *
 * OUTPUT:  bool; Was the terrain object successfully marked?                                  *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/02/1994 JLB : Created.                                                                 *
 *   12/23/1994 JLB : Performs low level legality check before proceeding.                     *
 *=============================================================================================*/
bool TerrainClass::Mark(MarkType mark)
{
	if (BASECLASS::Mark(mark)) {
		Cell cell = Get_Cell();

		switch (mark) {
			case MARK_UP:
				Map.Pick_Up(cell, this);
				break;

			case MARK_DOWN:
			case MARK_DOWN_FORCED:
				Map.Place_Down(cell, this);
				break;

			default:
				break;
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// Tells whether an object is low growth or the like that fills none of its cell. Nothing bumps into it, and whatever
/// is built in its place takes it away.
/// </summary>
/// <param name="object">The object to examine, or NULL for none.</param>
/// <returns>bool; May everything pass and be built as if the object were not there?</returns>
bool Is_Ground_Cover(ObjectClass const * object)
{
	return(object != NULL && object->RTTI == RTTI_TERRAIN
		&& ((TerrainClass const *)object)->Class != NULL
		&& !((TerrainClass const *)object)->Class->IsRailPillar
		&& ((TerrainClass const *)object)->Class->Occupation_Bits(Scen->Theater) == 0);
}


/// <summary>
/// Clears the occupation bits for this terrain object in the cell.
/// This routine releases the sub-positions of the cell that the terrain object was
/// filling, so that infantry may stand there once the object is gone. Which
/// sub-positions are freed comes from the type class and differs between theaters.
/// </summary>
/// <param name="coord">The coordinate of the cell to clear.</param>
void TerrainClass::Clear_Occupy_Bit(Coord const & coord)
{
	int bits = Class->Occupation_Bits(Scen->Theater);

	CellClass &cell = Map[coord.As_Cell()];

	if (bits & 1) {
		cell.Flag.Composite &= ~(1 << 2);
	}

	if (bits & 2) {
		cell.Flag.Composite &= ~(1 << 3);
	}

	if (bits & 4) {
		cell.Flag.Composite &= ~(1 << 4);
	}
}


/// <summary>
/// Sets the occupation bits for this terrain object in the cell.
/// This routine marks the sub-positions of the cell that the terrain object physically
/// fills, so that infantry cannot stand where the object is. Which sub-positions are
/// blocked comes from the type class and differs between theaters.
/// </summary>
/// <param name="coord">The coordinate of the cell to mark.</param>
void TerrainClass::Set_Occupy_Bit(Coord const & coord)
{
	int bits = Class->Occupation_Bits(Scen->Theater);

	CellClass &cell = Map[coord.As_Cell()];

	if (bits & 1) {
		cell.Flag.Composite |= (1 << 2);
	}

	if (bits & 2) {
		cell.Flag.Composite |= (1 << 3);
	}

	if (bits & 4) {
		cell.Flag.Composite |= (1 << 4);
	}
}


/// <summary>
/// Does a unit stand on the ground of this cell?
/// </summary>
static bool Is_Foot_In_Cell(CellClass const & cell)
{
	for (ObjectClass const * object = cell.Cell_Occupier(); object != NULL; object = object->Next) {
		if (object->Is_Foot()) {
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Is this something hard that fills its cells, as a wreck, a barrier, or a multi-cell pile does?
/// </summary>
static bool Is_Block(TerrainTypeClass const & type)
{
	if (type.IsAnimated || type.IsTiberiumSpawn || type.Occupation_Bits(Scen->Theater) != 7) {
		return(false);
	}
	if (type.IsImmune) {
		return(true);
	}
	return(type.Foundation >= BSIZE_FIRST && type.Foundation < BSIZE_COUNT
		&& (BuildingTypeClass::SizeWidth[type.Foundation] > 1 || BuildingTypeClass::SizeHeight[type.Foundation] > 1));
}


/// <summary>
/// Which of the forms of its true-colour picture does a thing show in this cell? It hangs on the cell and on the healthy plant alone, so a
/// plant keeps its form when it sickens.
/// </summary>
static int Picture_Form(TerrainTypeClass const & type, Cell const & cell)
{
	TerrainTypeClass const * const first = TiberiumFlora::First(&type);
	int forms = (first != NULL) ? Tc32_Forms((ShapeSet const *)first->Get_Image_Data()) : 1;
	if (forms < 2 && first != &type) {
		forms = Tc32_Forms((ShapeSet const *)type.Get_Image_Data());
	}
	return(PictureRow::Pick(cell.X, cell.Y, 1, 1, forms));
}


struct TroddenGrowth { double Seconds; float Share; };
static std::unordered_map<int, TroddenGrowth> _growths;

void TerrainClass::Clear_Trodden(void)
{
	_growths.clear();
}

/// <summary>
/// How far is the low growth of a cell trodden down? It gives way at once when a unit comes and gets up again slowly. Picture only.
/// </summary>
static float Trodden_Share(Cell const & cell, bool is_trodden)
{
	double const now = RenderInterp::Game_Seconds();
	int const key = (int(cell.X) << 16) | (int(cell.Y) & 0xFFFF);
	auto found = _growths.find(key);
	if (found == _growths.end()) {
		if (!is_trodden) {
			return(0.0f);
		}
		if (_growths.size() >= 1024) {
			_growths.clear();
		}
		found = _growths.emplace(key, TroddenGrowth{now, 0.0f}).first;
	}
	TroddenGrowth & growth = found->second;
	double const passed = now - growth.Seconds;
	growth.Seconds = now;
	if (passed < 0.0 || passed > 2.0) {
		growth.Share = is_trodden ? 1.0f : 0.0f;		// Out of sight since, or of another match.
	} else {
		growth.Share = std::clamp(growth.Share + float(passed) * (is_trodden ? 6.0f : -0.7f), 0.0f, 1.0f);
	}
	float const share = growth.Share;
	if (share <= 0.0f && !is_trodden) {
		_growths.erase(found);
	}
	return(share * share * (3.0f - 2.0f * share));
}


int TerrainClass::Shown_Form(void) const
{
	return(Picture_Form(*Class, Get_Coord().As_Cell()));
}


/***********************************************************************************************
 * TerrainClass::Draw_It -- Renders the terrain object at the location specified.              *
 *                                                                                             *
 *    This routine is used to render the terrain object at the location specified and          *
 *    clipped to the window specified. This is the gruntwork drawing routine for the           *
 *    terrain objects as they are displayed on the map.                                        *
 *                                                                                             *
 * INPUT:   x,y      -- The coordinate to draw the terrain object at (centered).               *
 *                                                                                             *
 *          window   -- The clipping window to draw to.                                        *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/27/1994 JLB : Created.                                                                 *
 *   11/09/1994 JLB : Changed selected terrain highlight method.                               *
 *=============================================================================================*/
void TerrainClass::Draw_It(Point2D const & point, Rect const & cliprect) const
{
	ShapeSet const * shapedata;

	Cell cell = Get_Cell();
	CellClass & cellptr = Map[cell];

	shapedata = (ShapeSet const *)Get_Image_Data();
	int const frame = (shapedata != NULL) ? shapedata->Get_Count() : 0;
	(void)frame;
	char meta_name[MAX_PATH] = {};
	char meta_fallback[MAX_PATH] = {};
	ShpMeta::Entry const * meta = nullptr;
	if (shapedata == NULL && Class != NULL && Scen != NULL) {
		if (Class->IsTheater) {
			_makepath(meta_name, NULL, NULL, Class->Graphic_Name(), Theater_Art_Suffix(Class->Graphic_Name(), Scen->Theater));
			_makepath(meta_fallback, NULL, NULL, Class->Graphic_Name(), Theater_Art_Suffix(Class->Graphic_Name(), THEATER_TEMPERATE));
		} else {
			_makepath(meta_name, NULL, NULL, Class->Graphic_Name(), ".SHP");
		}
		meta = ShpMeta::Find_Loaded(meta_name, meta_fallback);
	}
	int const shape_count = (shapedata != NULL) ? shapedata->Get_Count() : (meta != nullptr ? meta->Count : 0);
	if (shapedata != NULL || shape_count > 0 || Class != NULL) {
		int	shapenum = 0;
		bool const is_signal = Class->Has_Traffic_Signal();
		bool const is_living = !is_signal && Class->Is_Living();
		LivingRound::Moment moment;

		/*
		**	Determine the animation stage to render the terrain object. If it is crumbling, then
		**	it will display the crumbling animation.
		*/
		if (is_signal) {
			shapenum = Class->Traffic_Signal_Frame(cell, std::max(1, shape_count / 2));
		} else if (is_living) {
			// All its body frames belong to its round, so it has none for being hurt or crumbling.
			moment = Class->Living_Moment(cell);
			shapenum = moment.Frame;
		} else if (Class->IsAnimated) {
			shapenum = Fetch_Stage();
			// GPU world view: art whose frames loop (the blue Tiberium tree's shimmer) plays it on the render clock.
			shapenum = SpriteFx_Flora_Frame(*Class, int(cell.X), int(cell.Y), shapenum);
		} else if (IsCrumbling) {
			shapenum = Fetch_Stage() + IsCrumbling;
		} else {
			if (Strength < 2) {
				shapenum++;
			}
		}

		Point2D drawpoint = point;
		int zadjust = -TacticalMap->Z_Lepton_To_Pixel(Height) + RenderInterp::DrawZAdjust;

		if (cellptr.Drawer == NULL) {
			cellptr.Init_Drawer();
		}

		drawpoint.Y += Class->Draw_Fudge();
		zadjust += Class->Draw_Fudge() / 3;

		// On a slope a tree stands on the ground that is painted there (treelift.h).
		int const lift = TreeLift_Pixels(cellptr);
		drawpoint.Y -= lift;
		zadjust += TreeLift::Depth(lift);

		bool is_overhead_span = false;
		bool const is_overhead = TrafficSignal::Is_Rail_Overhead_Prop(Class->IniName, &is_overhead_span);
		// Ground cover lies flat while a unit stands in its cell, so that it hides no part of it.
		// Overhead railway catenary and Kosenkyo pedestrian overpasses arch above trains instead.
		bool const is_flat = !is_overhead && Is_Ground_Cover(this) && Is_Foot_In_Cell(cellptr);

		int tint;
		ConvertClass * drawer;

		LightConvertClass * base_drawer = NULL;
		int base_b, base_tb, base_ab, base_r, base_g, base_bl;
		cellptr.Pick_Gpu_Base_Drawer(base_drawer, base_b, base_tb, base_ab, base_r, base_g, base_bl);

		if (Class->IsTiberiumSpawn && !Class->Is_Living()) {
			drawer = TiberiumDrawer;
			tint = base_b;
			drawpoint -= Point2D(0,16);
		} else {
			drawer = Class->Ground_Drawer((base_drawer != NULL) ? base_drawer : cellptr.Drawer);
			tint = base_tb;

			/*
			**	Tiberium-mutated vegetation is authored in the unit palette with its crystals on
			**	the remap ramp, so it draws through the Riparius colour scheme (tinted to the
			**	cell's light like the veins) and the crystals come out the field's own green.
			*/
			if (TiberiumFlora::Stage(Class) > 0) {
				ConvertClass * flora = TiberiumFlora::Drawer(cellptr);
				if (flora != NULL) drawer = flora;
			}
			if (is_living && !Class->IsTheater) {
				ConvertClass * const living = Class->Living_Drawer(cellptr);
				if (living != NULL) drawer = living;
			}
		}

		int const picture_form = Picture_Form(*Class, cell);
		// One that seeds Tiberium stands in the light of its own field, which would drown its glow at night.
		float const night = (is_living && Class->IsTiberiumSpawn) ? std::clamp(float(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f) : 0.0f;

		/*
		**	GPU world view: an object that has a model is one in every state (treemesh.h). Its signals alone are still lit in the picture.
		*/
		bool mesh_drawn = false;
		float mesh_horiz_rows = 0.0f;	// Nearest horizontal forward reach of the 3D tree mesh, screen rows.
		float mesh_foot_x = 0.0f;
		float mesh_foot_y = 0.0f;
		int mesh_zadjust = 0;
		float mesh_burn[8] = {};
		bool has_mesh_burn = false;
		TreeMesh::Model model;
		if (!is_signal && GpuSprite_Skip_Cpu && GpuTerrain_World_View_Active() && !GpuSprite_Ghost_Open() && GpuMesh_Has_Room()
			&& GpuMesh_Remaining_Room() > TreeMesh::ROOM_FOR_OTHERS && TreeMesh::Find(*Class, picture_form, model)) {
			GpuMeshInstance plant;
			Point2D const place = cliprect.Top_Left() - TacticalRect.Top_Left() + point - Point2D(0, lift);
			plant.DrawX = float(place.X);
			plant.DrawY = float(place.Y);
			plant.ClipX0 = cliprect.X - TacticalRect.X;
			plant.ClipY0 = cliprect.Y - TacticalRect.Y;
			plant.ClipX1 = plant.ClipX0 + cliprect.Width;
			plant.ClipY1 = plant.ClipY0 + cliprect.Height;
			plant.ZAdjust = zadjust - Class->Draw_Fudge() / 3 - 1;
			plant.SteppedDepthKey = float(0x8000 - place.Y + plant.ZAdjust);
			plant.CastShadow = true; // 3D trees cast mesh shadows directly (with wind sway in vs_gpumesh.sc).
			float light = std::clamp(float(tint) / 1000.0f, 0.0f, 2.0f);
			if (Class->IsTheater) {
				float day[4];		// The theatre gives its own art more light by day (daylift.h).
				TheaterDayLift.Row(1.0f - float(IonStormClass::Render_Night_Level()) / 1024.0f, day);
				light *= day[0];
			}
			for (float & channel : plant.Light) channel = light;
			if (base_drawer) {
				bool const ion = base_drawer->UseIonLighting;
				plant.Light[0] *= float(ion ? base_drawer->IonRedTint : base_drawer->NormalRedTint) / 1000.0f;
				plant.Light[1] *= float(ion ? base_drawer->IonGreenTint : base_drawer->NormalGreenTint) / 1000.0f;
				plant.Light[2] *= float(ion ? base_drawer->IonBlueTint : base_drawer->NormalBlueTint) / 1000.0f;
			}
			plant.FixtureScale = TreeMesh::Glow(*Class, int(cell.X), int(cell.Y)) * (1.0f + SEEDER_GLOW * night);

			if (Scen->Theater == THEATER_BADLANDS) {
				bool bank = cellptr.Land_Type() == LAND_BEACH;
				bool contaminated = TiberiumFlora::Stage(Class) > 0 || cellptr.Tiberium_Value() > 0;
				for (FacingType facing = FACING_FIRST; facing < FACING_COUNT && !(bank && contaminated); facing++) {
					CellClass const & near_cell = cellptr.Adjacent_Cell(facing);
					bank |= near_cell.Land_Type() == LAND_WATER || near_cell.Land_Type() == LAND_BEACH;
					contaminated |= near_cell.Tiberium_Value() > 0;
				}
				plant.TreeStress = TreeMesh::Stress(int(cell.X), int(cell.Y), bank, contaminated);
			}
			// What is hit loses leaves, and what burns loses them as far as the fire has come.
			plant.TreeStress = std::clamp(plant.TreeStress + ((Strength < 2) ? 1.0f : 0.5f * float(1.0 - Get_Health_Ratio())), 0.0f, 1.0f);
			if (ShaderFX::Tree_Burn_Look(*this, mesh_burn)) {
				has_mesh_burn = true;
				float const burnt = std::clamp(mesh_burn[4] / std::max(mesh_burn[6], 1.0f), 0.0f, 1.0f);
				plant.TreeStress = std::max(plant.TreeStress, burnt);
				plant.Burnt = 1.2f * burnt;
				plant.BurntSeed = mesh_burn[1] - std::floor(mesh_burn[1]);
			}

			if (is_living) {
				plant.Round = (float(moment.Frame) + moment.Share) / float(std::max(shape_count / 2, 1));
			} else if (Class->IsAnimated) {
				plant.Round = 0.5f * float(shapenum) / float(std::max(shape_count / 2 - 1, 1));		// A puff opens and closes it once.
			}
			GpuMeshPose::Mat34 root = GpuMeshPose::Mat34::Identity();
			root.M[10] = 1.0f - TRODDEN_DOWN * Trodden_Share(cell, is_flat);
			plant.Parts = &root;

			WeatheringState const weather = Gpu_Weathering_For_Overlay(false);
			WeatheringScope const film(weather, weather.active);
			mesh_drawn = TreeMesh::Draw(*Class, model, int(cell.X), int(cell.Y), plant);
			if (!mesh_drawn && TreeMesh::Is_Coming(model)) {
				return;
			}
			if (mesh_drawn && IsOnFire) {
				// Burning-tree flames, embers, smoke, and char are driven in ShaderFX (no GpuSprite_Set_Flames_Only 2D fallback).
				(void)mesh_horiz_rows;
				(void)mesh_foot_x;
				(void)mesh_foot_y;
				(void)mesh_zadjust;
				(void)has_mesh_burn;
			}
		} else if (Tiberium3D::Is_Large_Crystal(*Class) && !IsCrumbling && !IsOnFire && Strength >= 2
			&& Tiberium3D::Draw_Monolith(cellptr, point - Point2D(0, lift), cliprect, zadjust - Class->Draw_Fudge() / 3 - 1)) {
			return;
		}

		if (mesh_drawn) {
			return;
		}
		if (shapedata == NULL) {
			return;
		}
		bool const flames_only = false;
		ShapeFlags_Type flags = ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_ALPHA);
		if (!Is_Animating() || (is_living && GpuSprite_Skip_Cpu) || flames_only || (IsOnFire && GpuSprite_Skip_Cpu)) {
			flags = ShapeFlags_Type(flags | SHAPE_ZWRITE);
		}
		/*
		**	GPU world view: living trees sway (spritefx.cpp). The tag covers the tree sprite only; its shadow
		**	is a separate, untagged draw. Not while crumbling, dying or animating.
		*/
		bool const is_picture = !mesh_drawn || flames_only;
		bool const fx = is_picture && !is_signal && !is_living && Strength >= 2 && !IsCrumbling && !Class->IsAnimated && !Is_Animating()
			&& SpriteFx_Tag_Foliage(*Class, int(cell.X), int(cell.Y));
		// Tiberium flora: its crystals light and pulse like the field; it sways while the simulation plays none of its frames.
		bool const flora_fx = is_picture && !is_signal && !fx && Strength >= 2 && !IsCrumbling
			&& SpriteFx_Tag_Flora(*Class, int(cell.X), int(cell.Y), !Class->IsAnimated || (Fetch_Rate() == 0 && Fetch_Stage() == 0));
		bool const damage_look = is_picture && DamageFX::Begin_Terrain(*this);	// Damage marks by health (render only).
		TheaterArtScope const theater_art(true);
		Tc32FormScope const form(picture_form);
		// Only the art of a theatre that builds on another one has soil painted around it, and that of the living plants. On a slope a plant's
		// stays upright.
		bool const own_art = Theater_Traits(Scen->Theater).Base != THEATER_NONE || is_living;
		// A living vent's translucent plume rises above the stone. Only its soil belongs on the ground.
		bool const is_block = !is_living && Is_Block(*Class) && !Class->IsRailPillar;
		bool const is_slope = cellptr.Is_Tile_Rock_Slope();
		bool const has_soil = own_art && !is_flat && !is_overhead && !is_slope && !Class->IsRailPillar && (is_block || cellptr.Ramp == RAMP_NONE);
		int const ground_z = -TacticalMap->Z_Lepton_To_Pixel(Height);
		if (has_soil && !mesh_drawn) {
			GpuSprite_Set_Block(is_block ? BuildingTypeClass::SizeWidth[Class->Foundation] : 0, is_block ? BuildingTypeClass::SizeHeight[Class->Foundation] : 0,
				cliprect.X + point.X, cliprect.Y + (is_block ? point.Y : drawpoint.Y), ground_z - GroundBlock::NEARER);
		}
		// The head of a worn lamp goes out together with its light on the ground (tactical.cpp Gpu_Light_Terrain_Lamps).
		float const lamp = SpriteFx_Lamp_Share(*Class, int(cell.X), int(cell.Y));
		if (lamp < 1.0f) {
			GpuSprite_Set_Emissive(lamp);
		}
		if (is_living) {
			GpuSprite_Set_Frame_Mix(moment.Next, moment.Share);
		}
		if (night > 0.0f) {
			int const tints[3] = { Class->LightRedTint, Class->LightGreenTint, Class->LightBlueTint };
			int const least = std::min({tints[0], tints[1], tints[2]});
			int const most = std::max({tints[0], tints[1], tints[2]});
			float lift[3] = { 0.0f, 0.0f, 0.0f };
			for (int c = 0; c < 3 && least >= 0 && most > least; c++) {		// Without a color of its own it has none.
				lift[c] = SEEDER_LIFT * night * float(tints[c]) / float(most);
			}
			GpuSprite_Set_Glow(lift, 1.0f + SEEDER_GLOW * night, night, true);
		}
		// Rail pillars support elevated viaducts from underneath: use ZGRAD_GROUND at zadjust - 3 (like ArchBridge::Draw
		// PART_WALL) so the base beats ground/water while the shaft and cap always sit behind elevated rail decks and trains.
		bool const ground_depth = is_flat || Class->IsRailPillar;
		int draw_z = zadjust - (ground_depth ? 3 : 12);
		if (is_overhead) {
			// Mirror archbridge.cpp draw_upright(): elevated overpass/catenary sprites have their lowest
			// opaque row well above the cell's near ground edge, so lift their depth closer to the camera
			// to arch cleanly over rolling stock passing underneath on the same cell.
			Rect const rect = shapedata->Get_Rect(shapenum);
			int const bottom_rel = rect.Y + rect.Height - shapedata->Get_Height() / 2;
			int const lift_over = std::max(ISO_TILE_PIXEL_H / 2 - bottom_rel, 0);
			draw_z -= lift_over + (is_overhead_span ? 8 : 5);
		}
		if (flames_only) {
			float const mesh_pull = TreeBurn::Mesh_Horiz_Pull(mesh_horiz_rows);
			draw_z = zadjust - std::max(12, int(std::ceil(mesh_pull)));
			if (damage_look && has_mesh_burn) {
				mesh_burn[7] = TreeBurn::Upright_Key0(mesh_foot_y, float(mesh_zadjust));
				float const span[4] = { mesh_foot_x, mesh_pull, 1.0f, 0.0f };
				GpuSprite_Set_Damage(mesh_burn, -1.0f, 0.0f, span);
			}
			GpuSprite_Set_Flames_Only(true);
		}
		if (is_picture) {
			Draw_Shape(*LogicalSurface, *drawer, shapedata, shapenum, drawpoint, cliprect, flags, NULL, draw_z, ground_depth ? ZGRAD_GROUND : ZGRAD_90DEG, tint);
		}
		GpuSprite_Set_Flames_Only(false);
		if (night > 0.0f) {
			GpuSprite_Set_Glow(NULL, 0.0f, 0.0f);
		}
		if (lamp < 1.0f) {
			GpuSprite_Set_Emissive(0.0f);
		}
		if (has_soil) {
			GpuSprite_Clear_Block();
		}
		DamageFX::End(damage_look);
		SpriteFx_Clear(fx || flora_fx);
		if (DrawShapeShadows) {
			// The shadow of a living plant goes over its soil, which fades out so softly that a bright rim would be left between the two.
			int const shadow_z = has_soil ? ground_z - (is_living ? GroundBlock::NEARER + 1 : GroundBlock::SHADOW_NEARER)
				: zadjust - (is_slope ? TreeLift::SHADOW_NEARER : 2);
			// There a shadow leaves the depth alone, as a unit's does: the roof of a tunnel, drawn after it, would have a hole where it falls.
			if (own_art && (flags & SHAPE_ZWRITE) != 0) {
				flags = ShapeFlags_Type((flags & ~SHAPE_ZWRITE) | SHAPE_ZGRAD);
			}
			// There a shadow moves with its plant, half as much.
			bool const is_moving = own_art && Strength >= 2 && !IsCrumbling;
			if (is_moving) {
				GpuSprite_Set_Shadow_Pull(SpriteFx_Shadow_Pull(*Class, int(cell.X), int(cell.Y), *shapedata, shapenum));
			}
			if (is_living) {
				GpuSprite_Set_Frame_Mix(moment.Next + shapedata->Get_Count() / 2, moment.Share);
			}
			Draw_Shape(*LogicalSurface, *cellptr.Drawer, shapedata, shapenum + shapedata->Get_Count() / 2, drawpoint, cliprect, ShapeFlags_Type(flags|SHAPE_DARKEN), NULL, shadow_z);
			if (is_moving) {
				GpuSprite_Set_Shadow_Pull(0.0f);
			}
		}
		GpuSprite_Set_Frame_Mix(-1, 0.0f);
	}
}


/// <summary>
/// Renders the terrain object without writing to the Z buffer.
/// This is the companion to Draw_It for objects that must not leave depth information
/// behind them, since a shape that changes from frame to frame would otherwise stamp a
/// stale silhouette into the buffer. The object's shadow is drawn along with it when
/// shape shadows are enabled.
/// </summary>
/// <param name="point">The screen location to draw the object at.</param>
/// <param name="cliprect">The clipping rectangle to draw within.</param>
void TerrainClass::Editor_Draw_It(Point2D const & point, Rect const & cliprect) const
{
	ShapeSet const * shapedata;

	Cell cell = Get_Cell();
	CellClass & cellptr = Map[cell];

	shapedata = (ShapeSet const *)Get_Image_Data();
	if (shapedata) {
		int	shapenum = 0;

		/*
		**	Determine the animation stage to render the terrain object. If it is crumbling, then
		**	it will display the crumbling animation.
		*/
		if (Class->Has_Traffic_Signal()) {
			shapenum = Class->Traffic_Signal_Frame(cell, std::max(1, shapedata->Get_Count() / 2));
		} else if (Class->Is_Living()) {
			shapenum = Class->Living_Moment(cell).Frame;
		} else if (IsCrumbling) {
			shapenum = Fetch_Stage() + IsCrumbling;
		}

		Point2D drawpoint = point;
		int zadjust = -TacticalMap->Z_Lepton_To_Pixel(Height) + RenderInterp::DrawZAdjust;

		if (cellptr.Drawer == NULL) {
			cellptr.Init_Drawer();
		}

		int const lift = TreeLift_Pixels(cellptr);
		drawpoint.Y += Class->Draw_Fudge() - lift;
		zadjust += Class->Draw_Fudge() + TreeLift::Depth(lift);

		int tint;
		ConvertClass * drawer;

		if (Class->IsTiberiumSpawn && !Class->Is_Living()) {
			drawer = TiberiumDrawer;
			tint = cellptr.Brightness;
			drawpoint -= Point2D(0,16);
		} else {
			drawer = Class->Ground_Drawer(cellptr.Drawer);
			tint = cellptr.TileBrightness;
			if (Class->Is_Living()) {
				ConvertClass * const living = Class->Living_Drawer(cellptr);
				if (living != NULL) drawer = living;
			}
		}

		ShapeFlags_Type flags = ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_ALPHA);
		Tc32FormScope const form(Picture_Form(*Class, cell));
		bool const ground_depth = Class->IsRailPillar;
		Draw_Shape(*LogicalSurface, *drawer, shapedata, shapenum, drawpoint, cliprect, flags, NULL, zadjust - (ground_depth ? 3 : 4), ground_depth ? ZGRAD_GROUND : ZGRAD_90DEG, tint);
		if (DrawShapeShadows) {
			flags = ShapeFlags_Type(flags & ~SHAPE_ALPHA);
			Draw_Shape(*LogicalSurface, *cellptr.Drawer, shapedata, shapenum + shapedata->Get_Count() / 2, drawpoint, cliprect, ShapeFlags_Type(flags|SHAPE_DARKEN), NULL, zadjust - 2);
		}
	}
}


/***********************************************************************************************
 * TerrainClass::Can_Enter_Cell -- Determines if the terrain object can exist in the cell.     *
 *                                                                                             *
 *    This routine will examine the cell specified and determine if the the terrain object     *
 *    can legally exist there.                                                                 *
 *                                                                                             *
 * INPUT:   cell  -- The cell to examine.                                                      *
 *                                                                                             *
 * OUTPUT:  If the terrain object can be placed in the cell specified, then a value less than  *
 *          256 will be returned.                                                              *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/24/1994 JLB : Created.                                                                 *
 *   01/01/1995 JLB : Actually works now.                                                      *
 *=============================================================================================*/
MoveType TerrainClass::Can_Enter_Cell(CellClass const * cell, FacingType, int cell_height, CellClass const *, bool) const
{
	Cell const * offset = Occupy_List();		// Pointer to cell offset list.
	Cell location = cell->CellID;

	while (*offset != REFRESH_EOL) {
		CellClass const & target = Map[location + *offset++];
		if (Class->IsRailPillar) {
			if (!Map.In_Radar(target.CellID) || target.Flag.Occupy.Building || target.Flag.Occupy.Monolith) {
				return(MOVE_NO);
			}
			continue;
		}
		if (Class->IsWaterBased) {
			if (!target.Is_Clear_To_Build(SPEED_FLOAT)) {
				return(MOVE_NO);
			}
		} else {
			if (!target.Is_Clear_To_Build()) {
				return(MOVE_NO);
			}
		}
	}
	return(MOVE_OK);
}


/***********************************************************************************************
 * TerrainClass::Catch_Fire -- Catches the terrain object on fire.                             *
 *                                                                                             *
 *    This routine is called if the terrain object is supposed to catch on fire. The routine   *
 *    performs checking to make sure that only flammable terrain objects that aren't already   *
 *    on fire get caught on fire.                                                              *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Was the terrain object caught on fire by this routine?                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/27/1994 JLB : Created.                                                                 *
 *   12/11/1994 JLB : Don't catch fire if already on fire or crumbling.                        *
 *=============================================================================================*/
bool TerrainClass::Catch_Fire(void)
{
	if (!IsCrumbling && !IsOnFire && Class->Armor == ARMOR_WOOD && !Class->IsTiberiumSpawn && TiberiumFlora::Stage(Class) < 2) {
		int randomnum = Scen->RandomNumber();
		AnimTypeClass const * fire = Rule->TreeFire.Pick(randomnum & 1);
		if (fire == NULL) return(false);
		AnimClass * anim = new AnimClass(fire, Center_Coord() + Coord(0, 0, 80), 0, 255);
		if (anim) {
			anim->Attach_To(this);
		}
		anim->ZAdjust -= 20;
		IsOnFire = true;
		// Presentation only: warm body/flame frames in the background for this burning plant and adjacent flammable
		// plants so drawing its flames never stalls while fire spreads.
		HdPictures::Prepare_Plant_Body(*this);
		CellClass & cellptr = Map[Get_Coord()];
		for (FacingType facing = FACING_FIRST; facing < FACING_COUNT; facing++) {
			TerrainClass const * const adj = cellptr.Adjacent_Cell(facing).Cell_Terrain();
			if (adj != NULL && !adj->IsOnFire && !adj->IsCrumbling && adj->Class != NULL
				&& adj->Class->Armor == ARMOR_WOOD && !adj->Class->IsTiberiumSpawn && TiberiumFlora::Stage(adj->Class) < 2) {
				HdPictures::Prepare_Plant_Body(*adj);
			}
		}
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * TerrainClass::Fire_Out -- Handles when fire has gone out.                                   *
 *                                                                                             *
 *    When the fire has gone out on a burning terrain object, this routine is called. The      *
 *    animation has already been terminated prior to calling this routine. All this routine    *
 *    needs to perform is any necessary local flag updating.                                   *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/27/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void TerrainClass::Fire_Out(void)
{
	if (IsOnFire) {
		IsOnFire = false;
		if (!IsCrumbling && !Strength) {
			Detach_All();
			Mark(MARK_CHANGE);
			Start_To_Crumble();
		}
	}
}


/***********************************************************************************************
 * TerrainClass::AI -- Process the terrain object AI.                                          *
 *                                                                                             *
 *    This is used to handle any AI processing necessary for terrain objects. This might       *
 *    include animation effects.                                                               *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/27/1994 JLB : Created.                                                                 *
 *   09/28/1994 JLB : Crumbling animation.                                                     *
 *   08/12/1996 JLB : Reset map zone when terrain object destroyed.                            *
 *   10/04/1996 JLB : Growth speed regulated by rules.                                         *
 *=============================================================================================*/
void TerrainClass::AI(void)
{
	BASECLASS::AI();

	if (Class->IsGasVent) {
		GasVents::AI(*this);
	}

	if (Class->IsAnimated) {
		if (Fetch_Rate() == 0) {
			double r = (abs(Scen->RandomNumber()) % 1000000) / 1000000.0;
			if (r < Class->AnimationProbability) {
				Set_Stage(0);
				Set_Rate(Class->AnimationRate);
			}
		}
	}

	if (StageClass::Graphic_Logic()) {

		/*
		**	If the terrain object is in the process of crumbling, then when at the
		**	last stage of the crumbling animation, delete the terrain object.
		*/
		ShapeSet const * const shape = (ShapeSet const *)Class->Get_Image_Data();
		int total_frames = (shape != NULL) ? shape->Get_Count() : 0;
		if (total_frames == 0 && Scen != NULL) {
			char meta_name[MAX_PATH] = {};
			char meta_fallback[MAX_PATH] = {};
			if (Class->IsTheater) {
				_makepath(meta_name, NULL, NULL, Class->Graphic_Name(), Theater_Art_Suffix(Class->Graphic_Name(), Scen->Theater));
				_makepath(meta_fallback, NULL, NULL, Class->Graphic_Name(), Theater_Art_Suffix(Class->Graphic_Name(), THEATER_TEMPERATE));
			} else {
				_makepath(meta_name, NULL, NULL, Class->Graphic_Name(), ".SHP");
			}
			if (ShpMeta::Entry const * const meta = ShpMeta::Find_Loaded(meta_name, meta_fallback)) {
				total_frames = meta->Count;
			}
		}
		if (IsCrumbling && (total_frames <= 0 || Fetch_Stage() == total_frames - 1)) {
			Delete_Me();
			return;
		}

		/*
		**	Animated terrain that spawns no Tiberium starts its pictures again, at once unless its rules leave that to chance.
		*/
		if (Class->IsAnimated && !Class->IsTiberiumSpawn && !IsCrumbling && total_frames > 0
			&& TerrainAnim::Is_Cycle_Over(Fetch_Stage(), total_frames)) {
			Set_Stage(0);
			if (Class->AnimationProbability < 1.0) {
				Set_Rate(0);
			}
		}

		if (Class->IsTiberiumSpawn && Class->IsAnimated && total_frames > 0 && Fetch_Stage() == (total_frames / 2)) {
			Set_Stage(0);
			Set_Rate(0);
			TerrainSpreader::Config const cfg = TerrainSpreader::Sanitize(TerrainSpreader::Config{
				Class->TiberiumSpawnRange,
				Class->TiberiumSpawnStageMin,
				Class->TiberiumSpawnStageMax,
				Class->TiberiumSpawnStageFalloff,
				Class->TiberiumSpawnCountMin,
				Class->TiberiumSpawnCountMax,
				Class->IsTiberiumScatterSpawn
			});
			if (TerrainSpreader::Is_Default(cfg)) {
				Map[Get_Coord()].Spread_Tiberium(true);
			} else if (Class->TiberiumToSpawn >= 0 && Class->TiberiumToSpawn < Tiberiums.Count()) {
				TiberiumType const tib_id = static_cast<TiberiumType>(Class->TiberiumToSpawn);
				TiberiumClass const * tib = Tiberiums[tib_id];
				if (tib != NULL) {
					auto rand_inclusive = [](int lo, int hi) {
						if (hi <= lo) {
							return(lo);
						}
						return(lo + (abs(Scen->RandomNumber()) % (hi - lo + 1)));
					};
					int const count = rand_inclusive(cfg.CountMin, cfg.CountMax);
					Cell const origin = Get_Coord().As_Cell();
					int spreads = 0;

					if (cfg.Scattered) {
						std::vector<Cell> cells;
						for (int dx = -cfg.Range; dx <= cfg.Range; dx++) {
							for (int dy = -cfg.Range; dy <= cfg.Range; dy++) {
								if (!TerrainSpreader::In_Disc(dx, dy, cfg.Range)) {
									continue;
								}
								Cell const candidate = origin + Cell(dx, dy);
								if (Map.In_Local_Radar(candidate) && Map[candidate].Can_Tiberium_Germinate(tib)) {
									cells.push_back(candidate);
								}
							}
						}
						while (spreads < count && !cells.empty()) {
							int const pick = rand_inclusive(0, static_cast<int>(cells.size() - 1));
							Cell const target = cells[static_cast<size_t>(pick)];
							cells.erase(cells.begin() + pick);
							int const stage = TerrainSpreader::Stage_For_Ring(rand_inclusive(cfg.StageMin, cfg.StageMax), 0.0, 0, tib->FrameCount);
							if (Map[target].Place_Tiberium(tib_id, stage)) {
								spreads++;
							}
						}
					} else {
						for (int i = 0; i < FACING_COUNT && spreads < count; i++) {
							int const stage = TerrainSpreader::Stage_For_Ring(rand_inclusive(cfg.StageMin, cfg.StageMax), cfg.StageFalloff, 0, tib->FrameCount);
							if (Map[origin].Spread_Tiberium(true, stage)) {
								spreads++;
							}
						}
						for (int ring = 1; ring <= cfg.Range - 1 && spreads < count; ring++) {
							std::vector<Cell> ring_cells;
							for (int dx = -ring; dx <= ring; dx++) {
								for (int dy = -ring; dy <= ring; dy++) {
									if (!TerrainSpreader::In_Ring(dx, dy, ring)) {
										continue;
									}
									Cell const candidate = origin + Cell(dx, dy);
									if (Map.In_Local_Radar(candidate)) {
										ring_cells.push_back(candidate);
									}
								}
							}
							TerrainSpreader::Deterministic_Shuffle(ring_cells, rand_inclusive);
							while (spreads < count) {
								bool progressed = false;
								for (Cell const & cell_id : ring_cells) {
									if (Map[cell_id].Tiberium_Type_Here() == tib_id) {
										int const stage = TerrainSpreader::Stage_For_Ring(rand_inclusive(cfg.StageMin, cfg.StageMax), cfg.StageFalloff, ring, tib->FrameCount);
										if (Map[cell_id].Spread_Tiberium(true, stage)) {
											spreads++;
											progressed = true;
											if (spreads >= count) {
												break;
											}
										}
									}
								}
								if (!progressed) {
									break;
								}
							}
						}
					}
				}
			}
		}
	}

	if (IsOnFire) {
		static int const _interval = 100;

		if (abs(Scen->RandomNumber()) % _interval == 0) {
			CellClass & cellptr = Map[Get_Coord()];
			double const base_flammability = Rule->TreeFlammability * (RainDouse::Spread_Scale(IonStormClass::Sim_Rain_Level()) / 1024.0);
			bool const wind_fire = Rulesets::Is_Definitive() && IonStormClass::Weather_Is_Active();
			int const wind_dir = wind_fire ? IonStormClass::Sim_Wind_Direction() : 0;
			int const wind_speed = wind_fire ? IonStormClass::Sim_Wind_Speed() : 0;
			for (FacingType facing = FACING_FIRST; facing < FACING_COUNT; facing++) {
				CellClass & adjacent = cellptr.Adjacent_Cell(facing);
				TerrainClass * terrain = adjacent.Cell_Terrain();
				double const flammability = wind_fire
					? (base_flammability * (WeatherSurface::Wind_Fire_Bias_Permille(wind_dir, static_cast<int>(facing), wind_speed) / 1000.0))
					: base_flammability;
				if (terrain && !terrain->IsOnFire && Random_Double(0.0, 1.0) < flammability) {
					if (terrain->Catch_Fire()) {
						ShaderFX::Tree_Lit(*terrain, Center_Coord());
					}
				}
			}
		}
	}
}


#ifdef _DEBUG
/***********************************************************************************************
 * TerrainClass::Debug_Dump -- Displays the status of the terrain object.                      *
 *                                                                                             *
 *    This debugging support routine is used to display the status of the terrain object to    *
 *    the debug screen.                                                                        *
 *                                                                                             *
 * INPUT:   mono  -- The mono screen to display the status to.                                 *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/27/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void TerrainClass::Debug_Dump(MonoClass * mono) const
{
	BASECLASS::Debug_Dump(mono);
}
#endif


/***********************************************************************************************
 * TerrainClass::Start_To_Crumble -- Initiates crumbling of terrain (tree) object.             *
 *                                                                                             *
 *    This routine is used to start the crumbling process for terrain object. This only        *
 *    applies to trees.                                                                        *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/22/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void TerrainClass::Start_To_Crumble(void)
{
	if (!IsCrumbling) {
		IsCrumbling = true;
		++_TerrainStaticGridRev;
		Set_Rate(2);
		Set_Stage(0);
		HdPictures::Prepare_Plant_Body(*this);
	}
}


/***********************************************************************************************
 * TerrainClass::Limbo -- Handles terrain specific limbo action.                               *
 *                                                                                             *
 *    This routine (called as a part of the limbo process) will remove the terrain occupation  *
 *    flag in the cell it occupies.                                                            *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Was the terrain object unlimboed?                                            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/22/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TerrainClass::Limbo(void)
{
	++_TerrainStaticGridRev;
	Destroy_Light_Source();
	if (!IsInLimbo) {
		Count_Next_To(-1);
		Map[Get_Coord()].Flag.Occupy.Monolith = false;
	}
	Cell cell = Get_Cell();
	bool result = BASECLASS::Limbo();
	for (Cell const * list = Occupy_List(); *list != REFRESH_EOL; list++) {
		Map[cell + *list].Recalc_Attributes();
	}
	if (!ScenarioInit) {
		for (Cell const * list = Occupy_List(); *list != REFRESH_EOL; list++) {
			Map.Update_Cell_Zone(cell + *list);
			Map.Update_Cell_Subzones(cell + *list);
			Map.Radar_Background(cell + *list);
		}
	}
	return(result);
}


/// <summary>
/// Counts this object in or out of the cells round its foundation, which the path search does not leave out.
/// </summary>
/// <param name="by">1 as it is placed, -1 as it goes.</param>
void TerrainClass::Count_Next_To(int by)
{
	Cell const cell = Get_Cell();
	int const width = std::max(BuildingTypeClass::SizeWidth[Class->Foundation], 1);
	int const height = std::max(BuildingTypeClass::SizeHeight[Class->Foundation], 1);
	for (int y = -1; y <= height; y++) {
		for (int x = -1; x <= width; x++) {
			if (x != 0 || y != 0) {
				Map[cell + Cell(x, y)].AdjacentObjectCount += by;
			}
		}
	}
}


/***********************************************************************************************
 * TerrainClass::Read_INI -- Reads terrain objects from INI file.                              *
 *                                                                                             *
 *    This routine reads a scenario control INI file and creates all                           *
 *    terrain objects specified therein. Objects so created are placed                         *
 *    upon the map.                                                                            *
 *                                                                                             *
 *      INI entry format:                                                                      *
 *      cellnum = TypeName, Triggername                                                        *
 *                                                                                             *
 * INPUT:   buffer   -- Pointer to the loaded scenario INI file data.                          *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/24/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void TerrainClass::Read_INI(CCINIClass const & ini)
{
	TerrainClass * tptr;

	int len = ini.Entry_Count(INI_NAME);

	for (int index = 0; index < len; index++) {
		char const * entry = ini.Get_Entry(INI_NAME, index);
		TerrainTypeClass const * terrain = TGet_Class<TerrainTypeClass>(ini, INI_NAME, entry, NULL);

		Cell cell;
		if (NewINIFormat >= 4) {
			int val = atoi(entry);
			cell = Cell(val % 1000, val / 1000);
		} else {
			int val = atoi(entry);
			cell = Cell(val % 128, val / 128);
		}

		if (terrain != NULL) {
			tptr = new TerrainClass(terrain, cell);
		}
	}
}


/***********************************************************************************************
 * TerrainClass::Write_INI -- Write all terrain objects to the INI database specified.         *
 *                                                                                             *
 *    This routine will clear out any old terrain data from the INI database and then          *
 *    fill it in with all the data from the terrain objects that currently exists.             *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database to store the terrain objects in.            *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/30/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void TerrainClass::Write_INI(CCINIClass & ini)
{
	/*
	**	First, clear out all existing terrain data from the ini file.
	*/
	ini.Clear(INI_NAME);

	/*
	**	Write the terrain data out.
	*/
	for (int index = 0; index < Terrains.Count(); index++) {
		TerrainClass * terrain;

		terrain = Terrains[index];
		if (terrain != NULL && !terrain->IsInLimbo && terrain->IsActive) {
			char	uname[10];
			Cell cell = terrain->Get_Cell();
			sprintf(uname, "%d", cell.X + cell.Y * 1000);
			TPut_Class<TerrainTypeClass>(ini, INI_NAME, uname, terrain->Class);
		}
	}
}


/// <summary>
/// Draws this terrain object if it is due to be redrawn.
/// This routine is called by the display system for each terrain object in the redraw
/// list. It handles the visibility and clipping tests and then hands the actual drawing
/// off to Draw_It.
/// </summary>
/// <param name="cliprect">The clipping rectangle to draw within. It is narrowed to the
/// tactical map before use.</param>
/// <param name="forced">Should the object be drawn even if it is not flagged for
/// redraw?</param>
/// <returns>bool; Was the terrain object drawn?</returns>
bool TerrainClass::Render(Rect & cliprect, bool forced, bool extras_only) const
{
	assert(this != NULL);

	if (Debug_Map || !MainWindow || ((forced || IsToDisplay) && IsDown && !IsInLimbo)) {
		IsToDisplay = false;

		cliprect = Intersect(cliprect, TacticalRect);

		if (!Ensure_Cached_Render_Rect()) {
			return(false);
		}

		Point2D const scroll(TacticalMap->TacPixelX, TacticalMap->TacPixelY);
		Rect const rect = CachedAbsRect - scroll + RenderInterp::DrawOffset + TacticalRect.Top_Left();

		if (cliprect.Is_Overlapping(rect)) {

			Point2D point = CachedAbsPoint - scroll + RenderInterp::DrawOffset;

			if (cliprect.X > TacticalRect.X) {
				point.X += TacticalRect.X - cliprect.X;
			}
			if (cliprect.Y > TacticalRect.Y) {
				point.Y += TacticalRect.Y - cliprect.Y;
			}

			/*
			**	Draw the object itself
			*/
			Draw_It(point, cliprect);

#ifdef _DEBUG
			/*
			**	Draw the trigger attached to the object. Draw_It is window-
			**	relative, so add the window's x-coord to 'x'.
			*/
			if (Debug_Map && Tag != NULL) {
				/*Fancy_Text_Print(Trigger->Class->IniName,
					x + (WinX), y,
					&ColorRemaps[PCOLOR_RED], TBLACK,
					TPF_CENTER | TPF_NOSHADOW | TPF_6POINT);*/
			}
#endif

			return(true);
		}
	}

	return(false);
}


/// <summary>
/// Loads this terrain object from the specified stream.
/// The object carries a different identity once it has been read, so its registration
/// under the identity it was constructed with is dropped before the members arrive.
/// </summary>
/// <param name="stream">The stream to read the object from.</param>
/// <returns>Returns with S_OK if the object was read successfully.</returns>
HRESULT STDMETHODCALLTYPE TerrainClass::Load(IStream * stream)
{
	TargetTracker.Remove_Index(Fetch_ID());

	return(BASECLASS::Load(stream));
}


/// <summary>
/// Re-registers this terrain object under its loaded identity.
/// </summary>
void TerrainClass::Post_Load(void)
{
	BASECLASS::Post_Load();

	CachedRectValid = false;
	++_TerrainStaticGridRev;
	TargetTracker.Add_Index(Fetch_ID(), this);
}


/// <summary>
/// Lists the members this terrain object carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void TerrainClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);
	StageClass::Serialize(stream);

	stream.Serialize(Class);
	stream.Serialize(IsOnFire);
	stream.Serialize(IsCrumbling);
	stream.Serialize(TiberiumExposure);		// Was Unused1 (always 0): same slot, same size.
	stream.Serialize(TiberiumThreshold);	// Was Unused2.
	stream.Serialize(RenderPixelPos);
	if (stream.Version() >= SaveStamps::Anim_And_Visual_Options) {
		stream.Serialize(LightSource);
	} else if (stream.Is_Loading()) {
		LightSource = NULL;
	}
}


/// <summary>
/// Is this terrain object animating?
/// A terrain type flagged as animated always is, and so is any object that has begun to
/// crumble. The draw routines consult this to decide whether the object is allowed to
/// write into the Z buffer. Outside of the Modern HD view, which draws everything anew each frame, a
/// living plant counts as well; it keeps its depth where the GPU builds that anew.
/// </summary>
/// <returns>bool; Is the terrain object animating?</returns>
bool TerrainClass::Is_Animating(void) const
{
	return(Class->IsAnimated || IsCrumbling || (Class->Is_Living() && !SpriteFx_Active()));
}


/// <summary>
/// Adds this terrain object's state to the running checksum.
/// The multiplayer sync checker uses this to notice when the games have drifted apart.
/// </summary>
/// <param name="crc">The checksum engine to submit this object's state to.</param>
void TerrainClass::Compute_CRC(CRCEngine &crc) const
{
	BASECLASS::Compute_CRC(crc);

	crc((RTTIType)Class->RTTI);
	crc(Class->Fetch_ID());
	crc(IsOnFire);
	crc(IsCrumbling);
	crc(TiberiumExposure);
	crc(TiberiumThreshold);
	if (LightSource != NULL) {
		crc(LightSource->Fetch_ID());
	}
}


/// <summary>
/// Removes any reference this object has to the specified target.
/// This routine is called when some other object is about to disappear, so that this
/// terrain object is not left holding a pointer to it.
/// </summary>
/// <param name="target">Pointer to the object that is going away.</param>
/// <param name="all">Should every kind of reference be severed?</param>
void TerrainClass::Detach(AbstractClass const * target, bool all)
{
	BASECLASS::Detach(target, all);
	if (Class == target) {
		Class = NULL;
	}
	if (LightSource == target) {
		LightSource = NULL;
	}
}


/***********************************************************************************************
 * TerrainClass::Unlimbo -- Unlimbo terrain object onto the map.                               *
 *                                                                                             *
 *    This routine is used to unlimbo the terrain object onto a location on the map. Normal    *
 *    unlimbo procedures are sufficient except that the coordinate location of a terrain       *
 *    object is based on the upper left corner of a cell rather than the center. Mask the      *
 *    coordinate value so that it snaps to the upper left corner and then proceed with a       *
 *    normal unlimbo process.                                                                  *
 *                                                                                             *
 * INPUT:   coord    -- The coordinate to mark as the terrain's location.                      *
 *                                                                                             *
 *          dir      -- unused                                                                 *
 *                                                                                             *
 * OUTPUT:  bool; Was the terrain object successful in the unlimbo process? Failure could be   *
 *                the result of illegal positioning.                                           *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   11/02/1994 JLB : Created.                                                                 *
 *   11/16/1994 JLB : Checks for theater legality.                                             *
 *=============================================================================================*/
bool TerrainClass::Unlimbo(Coord const & coord, Dir256 dir)
{
	if (BASECLASS::Unlimbo(coord, dir)) {
		Cell cell = coord.As_Cell();
		Count_Next_To(1);

		TacticalMap->Coord_To_Pixel(Render_Coord(), RenderPixelPos);
		RenderPixelPos += Point2D(TacticalMap->TacPixelX, TacticalMap->TacPixelY);
		RenderPixelPos.Y += Class->Draw_Fudge();
		CachedRectValid = false;
		++_TerrainStaticGridRev;

		if (Class->IsTiberiumSpawn) {
			Map[coord].Overlay = OVERLAY_NONE;
			Map[coord].OverlayData = 0;
			WallSight::Sync_Cell(cell);
		}
		Renew_Light_Source();
		return(true);
	}
	return(false);
}


/// <summary>
/// Fetches the type class of this terrain object.
/// </summary>
/// <returns>Returns with a pointer to the terrain type this object was created from.</returns>
ObjectTypeClass const * TerrainClass::Class_Of(void) const
{
	return(Class);
}


/// <summary>
/// Fetches the screen rectangle this terrain object draws into.
/// The rectangle covers the object's shape and its shadow both, so that the render
/// logic can tell whether any part of the object falls inside the clipping rectangle.
/// </summary>
/// <returns>Returns with the screen rectangle occupied. If the object has no shape data,
/// RECT_NONE is returned.</returns>
bool TerrainClass::Ensure_Cached_Render_Rect(void) const
{
	if (Class == NULL) {
		CachedRectValid = false;
		return(false);
	}
	Coord const rc = Render_Coord();
	int const epoch = Current_Terrain_Rect_Epoch();
	if (!Debug_Map && CachedRectValid && CachedRectClass == Class && CachedRectLoadCount == epoch
		&& CachedRectCoord.X == rc.X && CachedRectCoord.Y == rc.Y && CachedRectCoord.Z == rc.Z) {
		return(true);
	}
	ShapeSet const * const sdata = static_cast<ShapeSet const *>(Class->Get_Image_Data());
	CellClass const & cell = Map[Get_Cell()];
	if (!CachedRectValid || CachedRectClass != Class || CachedRectShape != sdata
		|| CachedRectCoord.X != rc.X || CachedRectCoord.Y != rc.Y || CachedRectCoord.Z != rc.Z
		|| CachedRectTile != static_cast<int>(cell.ITType) || CachedRectSubTile != cell.SubTile) {
		if (sdata == NULL) {
			ShpMeta::Entry const * meta = nullptr;
			if (Scen != NULL) {
				char meta_name[MAX_PATH] = {};
				char meta_fallback[MAX_PATH] = {};
				if (Class->IsTheater) {
					_makepath(meta_name, NULL, NULL, Class->Graphic_Name(), Theater_Art_Suffix(Class->Graphic_Name(), Scen->Theater));
					_makepath(meta_fallback, NULL, NULL, Class->Graphic_Name(), Theater_Art_Suffix(Class->Graphic_Name(), THEATER_TEMPERATE));
				} else {
					_makepath(meta_name, NULL, NULL, Class->Graphic_Name(), ".SHP");
				}
				meta = ShpMeta::Find_Loaded(meta_name, meta_fallback);
			}
			Point2D const abs_point = TacticalMap->Coord_To_Pixel_Absolute(rc);
			Point2D drawpoint = abs_point;
			drawpoint.Y += Class->Draw_Fudge() - TreeLift_Pixels(cell);
			if (meta != nullptr && meta->UnionRect.Is_Valid()) {
				CachedAbsPoint = abs_point;
				CachedAbsRect = Rect(drawpoint.X + meta->UnionRect.X - meta->W / 2, drawpoint.Y + meta->UnionRect.Y - meta->H / 2,
					meta->UnionRect.Width, meta->UnionRect.Height);
			} else if (Tiberium3D::Is_Large_Crystal(*Class)) {
				CachedAbsPoint = abs_point;
				CachedAbsRect = Rect(drawpoint.X - 64, drawpoint.Y - 96, 128, 128);
			} else {
				TreeMesh::Model model;
				if (!TreeMesh::Find(*Class, 0, model)) {
					CachedRectValid = false;
					return(false);
				}
				CachedAbsPoint = abs_point;
				CachedAbsRect = Rect(drawpoint.X - 96, drawpoint.Y - 144, 192, 192);
			}
		} else {
			Point2D const abs_point = TacticalMap->Coord_To_Pixel_Absolute(rc);
			Point2D drawpoint = abs_point;
			drawpoint.Y += Class->Draw_Fudge() - TreeLift_Pixels(cell);
			Rect const rect1 = sdata->Get_Rect(0);
			Rect const rect2 = sdata->Get_Rect(sdata->Get_Count() / 2);
			int const width = sdata->Get_Width();
			int const height = sdata->Get_Height();
			Rect const a = Union(rect1, rect2);
			CachedAbsPoint = abs_point;
			CachedAbsRect = Rect(drawpoint.X + a.X - width / 2, drawpoint.Y + a.Y - height / 2, a.Width, a.Height);
		}
		CachedRectClass = Class;
		CachedRectShape = sdata;
		CachedRectCoord = rc;
		CachedRectTile = static_cast<int>(cell.ITType);
		CachedRectSubTile = cell.SubTile;
		CachedRectValid = true;
		++_TerrainStaticGridRev;
	}
	CachedRectLoadCount = epoch;
	return(true);
}


Rect TerrainClass::Get_Render_Rect(void)
{
	if (!Ensure_Cached_Render_Rect()) {
		return(RECT_NONE);
	}
	return(CachedAbsRect - Point2D(TacticalMap->TacPixelX, TacticalMap->TacPixelY) + RenderInterp::DrawOffset);
}


/// <summary>
/// Fetches the run time type of this object.
/// </summary>
/// <returns>Returns with RTTI_TERRAIN.</returns>
RTTIType TerrainClass::Fetch_RTTI(void) const
{
	return(RTTI_TERRAIN);
}


/// <summary>
/// Fetches the class identifier for this object.
/// This routine is part of the IPersistStream implementation. The save system records
/// the identifier so that it knows what to recreate when the game is loaded back in.
/// </summary>
/// <param name="retval">Pointer to the identifier to fill in.</param>
/// <returns>Returns with S_OK, or E_POINTER if no destination was supplied.</returns>
HRESULT STDMETHODCALLTYPE TerrainClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_TerrainClass;
	return(S_OK);
}


/// <summary>
/// Runtime look-ahead for 3D terrain meshes (TreeMesh) using the unzoomed 1x world rect,
/// velocity bias, active predictive focus intents, and spare-budget Blossom/TiberiumFlora variants.
/// Presentation only; strictly read-only on simulation state.
/// </summary>
void Terrain_Look_Ahead_Trees(void)
{
	if (!GpuMesh_Available() || !GpuTerrain_World_View_Active() || TacticalMap == NULL
		|| TacticalRect.Width <= 0 || TacticalRect.Height <= 0 || Terrains.Count() <= 0) {
		return;
	}
	static ModelAhead::Round round;
	static bool hurry = false;
	static uint64_t last_epoch = 0u;
	static int last_terrain_count = -1;
	static int last_scan_x = 0;
	static int last_scan_y = 0;
	static int last_scan_w = 0;
	static int last_scan_h = 0;
	static double last_scan_sec = -1.0;
	static std::vector<uint64_t> seen_models;

	StreamSched::Scheduler const & sched = StreamSched::Global();
	StreamSched::CameraSnapshot cam = sched.Camera();
	if (!cam.Unzoomed1xView.Valid()) {
		Rect const & scr = Tactical_Screen_Rect();
		cam.Unzoomed1xView = StreamSched::Compute_Unzoomed_1x_Rect(
			int(TacticalMap->TacPixelX), int(TacticalMap->TacPixelY),
			TacticalRect.Width, TacticalRect.Height,
			scr.Width > 0 ? scr.Width : TacticalRect.Width,
			scr.Height > 0 ? scr.Height : TacticalRect.Height);
	}
	StreamSched::ViewRect const env1x = cam.Unzoomed1xView;
	double const now = cam.NowSec;
	bool const epoch_jumped = (cam.Epoch != last_epoch);
	if (epoch_jumped) {
		last_epoch = cam.Epoch;
	}

	GpuMeshAsking const ahead(GpuMeshAsking::AHEAD);
	hurry = GpuMeshAsking::Take_Left_Out() || hurry;
	// Trees are stationary: when the view has not jumped, moved > JUMP, or changed terrain count,
	// avoid re-sorting thousands of static TerrainClass objects 4x/sec; re-scan at 1 Hz when idle.
	float const dx_scr = float(std::abs(env1x.X - last_scan_x)) / float(std::max(env1x.Width, 1));
	float const dy_scr = float(std::abs(env1x.Y - last_scan_y)) / float(std::max(env1x.Height, 1));
	bool const view_shifted = (last_scan_sec < 0.0 || now < last_scan_sec
		|| env1x.Width != last_scan_w || env1x.Height != last_scan_h
		|| std::max(dx_scr, dy_scr) > ModelAhead::JUMP
		|| Terrains.Count() != last_terrain_count);
	bool const scan_due = epoch_jumped
		|| (view_shifted && round.Is_Due(now, env1x.X, env1x.Y, env1x.Width, env1x.Height, hurry))
		|| (hurry && round.Is_Due(now, env1x.X, env1x.Y, env1x.Width, env1x.Height, true))
		|| ((now - last_scan_sec) >= 1.0 && round.Is_Due(now, env1x.X, env1x.Y, env1x.Width, env1x.Height, false));
	if (scan_due) {
		hurry = false;
		last_scan_sec = now;
		last_scan_x = env1x.X;
		last_scan_y = env1x.Y;
		last_scan_w = env1x.Width;
		last_scan_h = env1x.Height;
		last_terrain_count = Terrains.Count();
		seen_models.clear();
		round.Begin(now, env1x.X, env1x.Y, env1x.Width, env1x.Height);
		std::vector<StreamSched::FocusIntent> const & foci = sched.Focus_Intents();
		bool const has_spare = GpuMeshAsking::Has_Spare();
		for (int i = 0; i < Terrains.Count(); ++i) {
			TerrainClass const * const t = Terrains[i];
			if (t == NULL || !t->IsActive || t->IsInLimbo || t->Class == NULL) {
				continue;
			}
			Point2D const abs_pt = TacticalMap->Coord_To_Pixel_Absolute(t->PositionCoord);
			float away = StreamSched::Velocity_Biased_Screens_Away(abs_pt.X, abs_pt.Y, cam);
			for (StreamSched::FocusIntent const & f : foci) {
				StreamSched::ViewRect const focus_rect{
					f.WorldX - env1x.Width / 2, f.WorldY - env1x.Height / 2, env1x.Width, env1x.Height
				};
				float const f_away = StreamSched::Screens_Away(abs_pt.X, abs_pt.Y, focus_rect);
				float const bonus = (f.Priority <= StreamSched::Band::P1_Imminent) ? 0.15f : 0.45f;
				away = std::min(away, f_away + bonus);
			}
			if (!has_spare && away > ModelAhead::REACH) {
				continue;
			}
			round.Add(i, t->Fetch_ID(), away, false, false);
		}
		round.Arrange();
	}

	auto const mark_seen = [](TerrainTypeClass const * cls, int form) -> bool {
		uint64_t const key = (static_cast<uint64_t>(static_cast<uint32_t>(cls->Fetch_Heap_ID())) << 32)
			| static_cast<uint64_t>(static_cast<uint32_t>(form));
		for (uint64_t existing : seen_models) {
			if (existing == key) {
				return false;
			}
		}
		seen_models.push_back(key);
		return true;
	};

	round.Go_On([&mark_seen](ModelAhead::Spot const & spot) {
		bool const is_far = spot.Away > ModelAhead::REACH;
		if (is_far && !GpuMeshAsking::Has_Spare()) {
			return false;
		}
		TerrainClass const * const t = (spot.Index >= 0 && spot.Index < Terrains.Count()) ? Terrains[spot.Index] : NULL;
		if (t == NULL || t->Fetch_ID() != spot.Id || !t->IsActive || t->IsInLimbo || t->Class == NULL) {
			return true;
		}
		Cell const cell = t->PositionCoord.As_Cell();
		if (!Map.Is_Valid(cell)) {
			return true;
		}
		int const form = Picture_Form(*t->Class, cell);
		if (mark_seen(t->Class, form)) {
			GpuMeshAsking const asking(is_far ? GpuMeshAsking::SPARE : GpuMeshAsking::AHEAD);
			TreeMesh::Model model;
			if (TreeMesh::Find(*t->Class, form, model)) {
				TreeMesh::Request(model);
			}
		}
		// P4 variant pre-warm: next TiberiumFlora / Blossom mutation stage when spare room exists.
		if (!is_far && GpuMeshAsking::Has_Spare()) {
			TerrainTypeClass const * const next_type = TiberiumFlora::Next(t->Class);
			if (next_type != NULL && mark_seen(next_type, form)) {
				GpuMeshAsking const spare(GpuMeshAsking::SPARE);
				TreeMesh::Model next_model;
				if (TreeMesh::Find(*next_type, form, next_model)) {
					TreeMesh::Request(next_model);
				}
			}
		}
		return true;
	});
}
