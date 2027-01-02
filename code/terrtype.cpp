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

/* $Header: /CounterStrike/TDATA.CPP 1     3/03/97 10:25a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : TDATA.CPP                                                    *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : May 2, 1994                                                  *
 *                                                                                             *
 *                  Last Update : July 19, 1996 [JLB]                                          *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   TerrainTypeClass::As_Reference -- Fetches a reference to the terrain type object specified*
 *   TerrainTypeClass::Create_And_Place -- Creates and places terrain object on map.           *
 *   TerrainTypeClass::Create_On_Of -- Creates a terrain object from type.                     *
 *   TerrainTypeClass::Display -- Display a generic terrain object.                            *
 *   TerrainTypeClass::From_Name -- Convert name to terrain type.                              *
 *   TerrainTypeClass::Init -- Loads terrain object shape files.                               *
 *   TerrainTypeClass::Init_Heap -- Initialize the terrain object heap.                        *
 *   TerrainTypeClass::Occupy_List -- Returns with the occupy list for the terrain object type.*
 *   TerrainTypeClass::One_Time -- Performs any special one time processing for terrain types. *
 *   TerrainTypeClass::Overlap_List -- Fetches the overlap list for the terrain type.          *
 *   TerrainTypeClass::Prep_For_Add -- Prepares to add terrain object.                         *
 *   TerrainTypeClass::TerrainTypeClass -- The general constructor for the terrain type objects*
 *   TerrainTypeClass::operator delete -- Returns a terrain type object back to the mem pool.  *
 *   TerrainTypeClass::operator new -- Allocates a terrain type object from special pool.      *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#define INCLUDE_COM
#include "always.h"

#include "terrtype.h"

#include "_map.h"
#include "_mixfile.h"
#include "_rules.h"
#include "_theater.h"
#include "artfile.h"
#include "builtype.h"
#include "ccfile.h"
#include "cell.h"
#include "data.h"
#include "dbgprint.h"
#include "findmake.h"
#include "globals.h"
#include "gpumaterial.h"
#include "house.h"
#include "incdec.h"
#include "isotype.h"
#include "lightcon.h"
#include "mixfile.h"
#include "railfx.h"
#include "railtraffic.h"
#include "renderinterp.h"
#include "roadsignals.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "scenario.h"
#include "scheme.h"
#include "shapeset.h"
#include "shpmeta.h"
#include "sun.h"
#include "tc_engine_glue.h"
#include "terrain.h"
#include "terrainlight.h"
#include "terrainspreader.h"
#include "terrtype.h"
#include "theatertraits.h"
#include "tracker.h"
#include "trafficsignal.h"
#include "unit.h"
#include "unittype.h"
#include "urbandirector.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <unordered_map>
#include <vector>

/// The cells a terrain object of that foundation stands on: those of a structure of the same size, and its own cell where such a structure has none.
static Cell const * Foundation_Cells(BSizeType size)
{
	static Cell const _own_cell[] = { Cell(0, 0), REFRESH_EOL };
	return((size == BSIZE_00) ? _own_cell : BuildingTypeClass::OccupyLists[size]);
}


/***********************************************************************************************
 * TerrainTypeClass::TerrainTypeClass -- The general constructor for the terrain type objects. *
 *                                                                                             *
 *    This is the constructor for terrain type objects. It is only used to construct the       *
 *    static (constant) terrain type objects.                                                  *
 *                                                                                             *
 * INPUT:   see below..                                                                        *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/19/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
TerrainTypeClass::TerrainTypeClass(char const * ininame) :
	BASECLASS(ininame),
	HeapID(TERRAIN_NONE),
	Foundation(BSIZE_FIRST),
	RadarColor(0,0,0),
	TemperateOccupationBits(7),
	SnowOccupationBits(7),
	AnimationRate(0),
	AnimationProbability(0),
	YDrawFudge(0),
	TiberiumToSpawn(0),
	IsWaterBased(false),
	IsRailPillar(false),
	IsTiberiumSpawn(false),
	IsFlammable(false),
	IsAnimated(false),
	IsVeinhole(false),
	IsGasVent(false),
	LivingSeconds(0.0),
	TrafficSignalMode(TrafficSignal::Mode::NONE),
	IsLightEnabled(false),
	LightVisibility(TerrainLight::DEFAULT_VISIBILITY),
	LightIntensity(TerrainLight::DEFAULT_INTENSITY),
	LightRedTint(NORMAL_LIGHT),
	LightGreenTint(NORMAL_LIGHT),
	LightBlueTint(NORMAL_LIGHT),
	TiberiumSpawnRange(1),
	TiberiumSpawnStageMin(5),
	TiberiumSpawnStageMax(5),
	TiberiumSpawnStageFalloff(0.0),
	TiberiumSpawnCountMin(1),
	TiberiumSpawnCountMax(1),
	IsTiberiumScatterSpawn(false),
	Occupy(NULL),
	IsImageOwn(false),
	IsImageSought(false)

{
	Create_ID();
	IsSentient = true;
	IsStealthy = true;
	IsSelectable = false;
	IsLegalTarget = false;
	IsInsignificant = true;

	TerrainTypes.Add(this);

	HeapID = (TerrainType)TerrainTypes.ID(this);

	MaxStrength = -1;
	Armor = ARMOR_WOOD;
}


/// <summary>
/// Removes this terrain type from the game.
/// This routine will detach the type from everything that refers to it before it
/// drops out of the terrain type heap.
/// </summary>
TerrainTypeClass::~TerrainTypeClass(void)
{
	Free_Image();
	Detach_This_From_All(this, true);
	TerrainTypes.Delete(this);
}


/// <summary>
/// Fetches theater artwork for a terrain type: first from the cached mixfiles (the stock
/// path), then as a loose file in the game folders. The loose fallback is how the batch 14
/// Tiberium-mutated tree art (TREEnnTI / TREEnnTC .TEM/.SNO) is found. Loose images are read
/// once and kept for the session; a miss is remembered too so it is not probed again.
/// </summary>
static ShapeSet const * Terrain_Image(char const * filename)
{
	ShapeSet const * image = (ShapeSet const *)MFCD::Retrieve(filename);
	if (image != NULL) return(image);

	static std::unordered_map<std::string, ShapeSet const *> _loose;
	std::string key(filename);
	for (char & c : key) c = (char)toupper((unsigned char)c);
	auto found = _loose.find(key);
	if (found != _loose.end()) return(found->second);

	ShapeSet const * loaded = NULL;
	ArtFileClass file(filename);
	if (file.Is_Available()) {
		loaded = (ShapeSet const *)Load_Alloc_Data(file);
	}
	_loose[key] = loaded;
	if (loaded != NULL) {
		Tc32_On_Shp_Retrieved(filename, loaded);	// HD art (HD\Terrain\<suffix>\Items) and baked maps.
	}
	return(loaded);
}


// A new scenario can recreate the types while keeping the previous theater.
static constexpr bool Needs_Theater_Image(TheaterType theater, TheaterType last_theater, bool has_image)
{
	return(theater != last_theater || !has_image);
}

static_assert(Needs_Theater_Image(THEATER_TEMPERATE, THEATER_TEMPERATE, false));
static_assert(!Needs_Theater_Image(THEATER_TEMPERATE, THEATER_TEMPERATE, true));
static_assert(Needs_Theater_Image(THEATER_SNOW, THEATER_TEMPERATE, true));


/***********************************************************************************************
 * TerrainTypeClass::Init -- Loads terrain object shape files.                                 *
 *                                                                                             *
 *    This routine is used to load up the terrain object shape files.                          *
 *    The shape files loaded depends on theater.                                               *
 *                                                                                             *
 * INPUT:   theater  -- The theater to load the terrain shape data for.                        *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/16/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void TerrainTypeClass::Init(TheaterType theater)
{
	for (TerrainType index = TERRAIN_FIRST; index < TerrainTypes.Count(); index++) {
		TerrainTypeClass * terrain = TerrainTypes[index];
		if (terrain->IsTheater && (Debug_Map || Needs_Theater_Image(theater, LastTheater, terrain->ImageData != nullptr))) {
			char fullname[_MAX_FNAME+_MAX_EXT];
			_makepath(fullname, NULL, NULL, terrain->Name(), Theater_Art_Suffix(terrain->Name(), theater));
			terrain->ImageData = Terrain_Image(fullname);
			if (terrain->ImageData == nullptr) {
				char fallback[_MAX_FNAME+_MAX_EXT];
				_makepath(fallback, NULL, NULL, terrain->Name(), Theater_Art_Suffix(terrain->Name(), THEATER_TEMPERATE));
				if (ShpMeta::Entry const * const meta = ShpMeta::Find_Loaded(fullname, fallback)) {
					terrain->RadarColor = RGBClass(meta->Color0.R, meta->Color0.G, meta->Color0.B);
				}
			}
		}
	}
}


/***********************************************************************************************
 * TerrainTypeClass::From_Name -- Convert name to terrain type.                                *
 *                                                                                             *
 *    This routine is used to convert a text name into the matching                            *
 *    terrain type number. This is used during scenario initialization.                        *
 *                                                                                             *
 * INPUT:   name  -- The name to convert.                                                      *
 *                                                                                             *
 * OUTPUT:  Returns the TerrainType that matches the name specified. If                        *
 *          no match was found, then TERRAIN_NONE is returned.                                 *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/16/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
TerrainType TerrainTypeClass::From_Name(char const * name)
{
	TerrainType	index;

	if (name != NULL) {
		for (index = TERRAIN_FIRST; index < TerrainTypes.Count(); index++) {
			if (stricmp(name, TerrainTypes[index]->Name()) == 0) {
				return(index);
			}
		}
	}
	return(TERRAIN_NONE);
}


/***********************************************************************************************
 * TerrainTypeClass::Create_And_Place -- Creates and places terrain object on map.             *
 *                                                                                             *
 *    This support routine is used by the scenario editor to add a terrain object to the map.  *
 *                                                                                             *
 * INPUT:   cell  -- The cell to place the terrain object in.                                  *
 *                                                                                             *
 * OUTPUT:  bool; Was the placement successful?                                                *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/28/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TerrainTypeClass::Create_And_Place(Cell const & cell, HouseClass *) const
{
	if (new TerrainClass(this, cell)) {
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * TerrainTypeClass::Create_One_Of -- Creates a terrain object from type.                      *
 *                                                                                             *
 *    This is used to create a terrain object by using the terrain type as a guide. This       *
 *    routine is typically used by the scenario editor in order to place a terrain object      *
 *    onto the map.                                                                            *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with a pointer to the created terrain object or NULL if one couldn't be    *
 *          created.                                                                           *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/19/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
ObjectClass * TerrainTypeClass::Create_One_Of(HouseClass *) const
{
	return(new TerrainClass(this, CELL_NONE));
}


/***********************************************************************************************
 * TerrainTypeClass::Occupy_List -- Returns with the occupy list for the terrain object type.  *
 *                                                                                             *
 *    This routine will return with the occupy list for the terrain object type. If there is   *
 *    no occupy list for this terrain object type, then a special zero length occupy list      *
 *    pointer is returned.                                                                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with a pointer to the terrain object's occupy list. A zero length list is  *
 *          returned in the case of no occupy list.                                            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/20/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
Cell const * TerrainTypeClass::Occupy_List(bool ) const
{
	if (Occupy != NULL) return(Occupy);

	static Cell const _simple[1] = {
		REFRESH_EOL
	};
	return(&_simple[0]);
}


/// <summary>
/// Fetches the terrain type data from the INI database specified.
/// This routine reads the rules that make a terrain object what it is -- whether it is a
/// veinhole, whether it must sit on water, whether it burns or spawns tiberium -- along
/// with the artwork, foundation and animation settings it draws with.
/// </summary>
/// <returns>bool; Was the terrain type data read?</returns>
bool TerrainTypeClass::Read_INI(CCINIClass const & ini)
{
	if (BASECLASS::Read_INI(ini)) {
		Free_Image();		// The rules may name other art.

		Read_Living_Round(ini);
		Read_Traffic_Signal(ini);

		if (MaxStrength == -1) {
			MaxStrength = Rule->TreeStrength;
		}

		IsVeinhole = ini.Get_Bool(Name(), "IsVeinhole", IsVeinhole);
		if (IsVeinhole) {
			IsSentient = false;
			IsLegalTarget = true;
		}

		IsWaterBased = ini.Get_Bool(Name(), "WaterBound", IsWaterBased);
		Read_Rail_Pillar(ini);
		IsTiberiumSpawn = ini.Get_Bool(Name(), "SpawnsTiberium", IsTiberiumSpawn);
		IsFlammable = ini.Get_Bool(Name(), "IsFlammable", IsFlammable);

		Foundation = ArtINI.Get_BSizeType(Graphic_Name(), "Foundation", Foundation);
		Occupy = Foundation_Cells(Foundation);

		if (!IsTheater) {
			char filename[512];
			_makepath(filename, 0, 0, Graphic_Name(), ".SHP");
			ImageData = (ShapeSet const *)MFCD::Retrieve(filename);
		}

		ShapeSet const * image = (ShapeSet const *)ImageData;
		if (image) {
			RadarColor = image->Get_Color(0);
		} else if (Scen != NULL) {
			char meta_name[MAX_PATH] = {};
			char meta_fallback[MAX_PATH] = {};
			if (IsTheater) {
				_makepath(meta_name, NULL, NULL, Graphic_Name(), Theater_Art_Suffix(Graphic_Name(), Scen->Theater));
				_makepath(meta_fallback, NULL, NULL, Graphic_Name(), Theater_Art_Suffix(Graphic_Name(), THEATER_TEMPERATE));
			} else {
				_makepath(meta_name, NULL, NULL, Graphic_Name(), ".SHP");
			}
			if (ShpMeta::Entry const * const meta = ShpMeta::Find_Loaded(meta_name, meta_fallback)) {
				RadarColor = RGBClass(meta->Color0.R, meta->Color0.G, meta->Color0.B);
			}
		}

		IsAnimated = ini.Get_Bool(Name(), "IsAnimated", IsAnimated);
		AnimationRate = ini.Get_Int(Name(), "AnimationRate", AnimationRate);
		AnimationProbability = ini.Get_Float(Name(), "AnimationProbability", AnimationProbability);

		TemperateOccupationBits = ini.Get_Int(IniName, "TemperateOccupationBits", TemperateOccupationBits);
		SnowOccupationBits = ini.Get_Int(IniName, "SnowOccupationBits", SnowOccupationBits);
		YDrawFudge = ini.Get_Int(IniName, "YDrawFudge", YDrawFudge);
		TiberiumToSpawn = ini.Get_Int(IniName, "TiberiumToSpawn", TiberiumToSpawn);
		IsLightEnabled = ini.Get_Bool(Name(), "IsLightEnabled", IsLightEnabled);
		LightVisibility = ini.Get_Int(Name(), "LightVisibility", LightVisibility);
		LightIntensity = TerrainLight::Scale_Light_Float(ini.Get_Float(Name(), "LightIntensity", LightIntensity / (double)NORMAL_LIGHT), NORMAL_LIGHT);
		LightRedTint = TerrainLight::Scale_Light_Float(ini.Get_Float(Name(), "LightRedTint", LightRedTint / (double)NORMAL_LIGHT), NORMAL_LIGHT);
		LightGreenTint = TerrainLight::Scale_Light_Float(ini.Get_Float(Name(), "LightGreenTint", LightGreenTint / (double)NORMAL_LIGHT), NORMAL_LIGHT);
		LightBlueTint = TerrainLight::Scale_Light_Float(ini.Get_Float(Name(), "LightBlueTint", LightBlueTint / (double)NORMAL_LIGHT), NORMAL_LIGHT);

		TiberiumSpawnRange = ini.Get_Int(Name(), "SpawnsTiberiumRange", TiberiumSpawnRange);
		char spreader_buf[64];
		if (ini.Get_String(Name(), "SpawnsTiberiumStage", "", spreader_buf, sizeof(spreader_buf)) > 0) {
			TerrainSpreader::Parse_Pair(spreader_buf, TiberiumSpawnStageMin, TiberiumSpawnStageMax, TiberiumSpawnStageMin, TiberiumSpawnStageMax);
		}
		TiberiumSpawnStageFalloff = ini.Get_Float(Name(), "SpawnsTiberiumStageFalloff", TiberiumSpawnStageFalloff);
		if (ini.Get_String(Name(), "SpawnsTiberiumCount", "", spreader_buf, sizeof(spreader_buf)) > 0) {
			TerrainSpreader::Parse_Pair(spreader_buf, TiberiumSpawnCountMin, TiberiumSpawnCountMax, TiberiumSpawnCountMin, TiberiumSpawnCountMax);
		}
		IsTiberiumScatterSpawn = ini.Get_Bool(Name(), "SpawnsTiberiumScattered", IsTiberiumScatterSpawn);
		TerrainSpreader::Config const spreader = TerrainSpreader::Sanitize(TerrainSpreader::Config{
			TiberiumSpawnRange,
			TiberiumSpawnStageMin,
			TiberiumSpawnStageMax,
			TiberiumSpawnStageFalloff,
			TiberiumSpawnCountMin,
			TiberiumSpawnCountMax,
			IsTiberiumScatterSpawn
		});
		TiberiumSpawnRange = spreader.Range;
		TiberiumSpawnStageMin = spreader.StageMin;
		TiberiumSpawnStageMax = spreader.StageMax;
		TiberiumSpawnStageFalloff = spreader.StageFalloff;
		TiberiumSpawnCountMin = spreader.CountMin;
		TiberiumSpawnCountMax = spreader.CountMax;
		IsTiberiumScatterSpawn = spreader.Scattered;

		Read_Gas_Vent(ini);

		return(true);
	}
	return(false);
}


void TerrainTypeClass::Read_Gas_Vent(CCINIClass const & ini)
{
	IsGasVent = ini.Get_Bool(Name(), "GasVent", IsGasVent);
}


void TerrainTypeClass::Read_Rail_Pillar(CCINIClass const & ini)
{
	IsRailPillar = ini.Get_Bool(Name(), "RailPillar", IsRailPillar);
}


void TerrainTypeClass::Read_Living_Round(CCINIClass const & ini)
{
	LivingSeconds = ini.Get_Float(Name(), "LivingRound", LivingSeconds);
	LivingSeconds = LivingRound::Seconds_Of(LivingSeconds);
}


void TerrainTypeClass::Read_Traffic_Signal(CCINIClass const & ini)
{
	char buf[32] = {};
	if (ini.Get_String(Name(), "TrafficSignal", "", buf, sizeof(buf)) > 0) {
		TrafficSignalMode = TrafficSignal::Parse_Mode(buf);
	} else {
		TrafficSignalMode = TrafficSignal::Mode::NONE;
	}
}


/// <summary>
/// Fetches the artwork of this type. That of a plant with a living round is read here when it is first asked for, so a map
/// without one never costs its memory.
/// </summary>
void const * TerrainTypeClass::Get_Image_Data(void) const
{
	if (ImageData == NULL && Is_Living() && !IsTheater && !IsImageSought) {
		IsImageSought = true;		// The draw routines ask for every plant and frame, and a missing file stays missing.
		char fullname[_MAX_FNAME + _MAX_EXT];
		_makepath(fullname, NULL, NULL, Graphic_Name(), ".SHP");
		ArtFileClass file(fullname);
		if (file.Is_Available()) {
			TerrainTypeClass * const self = const_cast<TerrainTypeClass *>(this);
			self->ImageData = Load_Alloc_Data(file);
			self->IsImageOwn = ImageData != NULL;
			if (IsImageOwn) {
				self->RadarColor = ((ShapeSet const *)ImageData)->Get_Color(0);
				Tc32_On_Shp_Demand_Loaded(fullname, ImageData);
			}
		} else if (Scen != NULL) {
			if (ShpMeta::Entry const * const meta = ShpMeta::Find_Loaded(fullname)) {
				const_cast<TerrainTypeClass *>(this)->RadarColor = RGBClass(meta->Color0.R, meta->Color0.G, meta->Color0.B);
			}
		}
	}
	return(ImageData);
}


void TerrainTypeClass::Free_Image(void)
{
	IsImageSought = false;
	if (IsImageOwn) {
		Tc32_Drop_Twin(ImageData);
		delete [] (char *)ImageData;
		ImageData = NULL;
		IsImageOwn = false;
	}
}


/// <summary>
/// Reads the art of the living plants that stand on the map, with its true-colour twins, so that none is read in the middle of a match.
/// </summary>
void TerrainTypeClass::Load_Living_Art(void)
{
	int plants = 0;
	std::vector<TerrainTypeClass const *> types;
	for (int index = 0; index < Terrains.Count(); index++) {
		TerrainTypeClass const * const type = Terrains[index]->Class;
		if (type->Is_Living()) {
			plants++;
			if (std::find(types.begin(), types.end(), type) == types.end()) {
				types.push_back(type);
				Tc32_Has_Twin(type->Get_Image_Data());
			}
		}
	}
	if (plants > 0) {
		DebugString("[LIVINGROUND] %d plants of %d types stand on the map\n", plants, (int)types.size());
	}
}


void TerrainTypeClass::Free_Living_Art(void)
{
	for (int index = 0; index < TerrainTypes.Count(); index++) {
		TerrainTypes[index]->Free_Image();
	}
}


/// <summary>
/// What a living plant in this cell shows now.
/// </summary>
LivingRound::Moment TerrainTypeClass::Living_Moment(Cell const & cell) const
{
	ShapeSet const * const image = (ShapeSet const *)Get_Image_Data();
	int count = (image != NULL) ? image->Get_Count() : 0;
	if (count == 0 && Scen != NULL) {
		char meta_name[MAX_PATH] = {};
		char meta_fallback[MAX_PATH] = {};
		if (IsTheater) {
			_makepath(meta_name, NULL, NULL, Graphic_Name(), Theater_Art_Suffix(Graphic_Name(), Scen->Theater));
			_makepath(meta_fallback, NULL, NULL, Graphic_Name(), Theater_Art_Suffix(Graphic_Name(), THEATER_TEMPERATE));
		} else {
			_makepath(meta_name, NULL, NULL, Graphic_Name(), ".SHP");
		}
		if (ShpMeta::Entry const * const meta = ShpMeta::Find_Loaded(meta_name, meta_fallback)) {
			count = meta->Count;
		}
	}
	return(LivingRound::At(RenderInterp::Game_Seconds(), LivingSeconds, count / 2, cell.X, cell.Y));
}


namespace {

bool Query_Rail_Approach_Near(Cell const & cell, float & dist01, double & clock_s)
{
	dist01 = 1.0f;
	double const shown_tick = static_cast<double>(Frame) - RenderInterp::Behind();
	clock_s = std::max(0.0, shown_tick / static_cast<double>(TrafficSignal::CLOCK_TICKS));

	UrbanDirectorMath::PresentationSnapshot const & snap = UrbanDirector::Get_Presentation_Snapshot();
	if (snap.Cap != UrbanDirectorMath::Capability::Disabled) {
		int const prop_h = Map.In_Radar(cell) ? static_cast<int>(Map[cell].Height) : 0;
		int best_cross_dist = 99;
		int best_ci = -1;
		for (uint8_t ci = 0u; ci < snap.CrossingCount; ++ci) {
			UrbanDirectorMath::CrossingRuntime const & rt = snap.CrossingStates[ci];
			if ((rt.Flags & UrbanDirectorMath::XFLAG_ACTIVE) == 0u) {
				continue;
			}
			UrbanDirectorMath::GradeCrossingDef const & def = snap.Crossings[ci];
			Cell const cross_c(def.CellX, def.CellY);
			if (Map.In_Radar(cell) && Map.In_Radar(cross_c)) {
				int const dh = prop_h - static_cast<int>(Map[cross_c].Height);
				if (dh < -2 || dh > 2) {
					continue;
				}
			}
			int dx = 0;
			if (cell.X < def.SpanMinX) dx = def.SpanMinX - cell.X;
			else if (cell.X > def.SpanMaxX) dx = cell.X - def.SpanMaxX;
			int dy = 0;
			if (cell.Y < def.SpanMinY) dy = def.SpanMinY - cell.Y;
			else if (cell.Y > def.SpanMaxY) dy = cell.Y - def.SpanMaxY;
			int const d = std::max(dx, dy);
			if (d <= 3 && d < best_cross_dist) {
				best_cross_dist = d;
				best_ci = static_cast<int>(ci);
			}
		}
		if (best_ci < 0) {
			return(false);
		}
		UrbanDirectorMath::CrossingRuntime const & rt = snap.CrossingStates[static_cast<size_t>(best_ci)];
		int const r = std::max(1, RailFX::CROSSING_APPROACH_CELLS);
		if (rt.MinDistCells < 255u) {
			dist01 = std::clamp(static_cast<float>(rt.MinDistCells) / static_cast<float>(r), 0.0f, 1.0f);
		} else {
			dist01 = 0.5f;
		}
		clock_s = std::max(0.0, (shown_tick - static_cast<double>(rt.WarnStartFrame)) / static_cast<double>(TrafficSignal::CLOCK_TICKS));
		return(true);
	}

	// Fallback when UrbanDirector is disabled (Classic/non-urban map): zero-alloc 5x5 crossing check.
	for (int dy = -2; dy <= 2; ++dy) {
		for (int dx = -2; dx <= 2; ++dx) {
			Cell const probe(static_cast<short>(cell.X + dx), static_cast<short>(cell.Y + dy));
			if (Map.In_Radar(probe) && RailTraffic::Is_Crossing_Warning_Active(probe)) {
				dist01 = 0.5f;
				return(true);
			}
		}
	}
	return(false);
}

}


int TerrainTypeClass::Traffic_Signal_Frame(Cell const & cell, int body_frames) const
{
	if (TrafficSignalMode == TrafficSignal::Mode::NONE || body_frames <= 1) {
		return(0);
	}
	if (TrafficSignalMode == TrafficSignal::Mode::RAIL_BLOCK) {
		return(TrafficSignal::Rail_Block_Frame(RailTraffic::Query_Block_Aspect_At(cell), body_frames));
	}
	bool rail_near = false;
	float rail_dist01 = 1.0f;
	double signal_clock_s = RenderInterp::Game_Seconds();
	if (TrafficSignalMode == TrafficSignal::Mode::RAIL_GATE) {
		rail_near = Query_Rail_Approach_Near(cell, rail_dist01, signal_clock_s);
		return(TrafficSignal::Frame_Of(TrafficSignalMode, signal_clock_s, cell.X, cell.Y, body_frames, rail_near, rail_dist01));
	}
	int frame = 0;
	if (RoadSignals::Pole_Frame(*this, cell, RoadSignals::Shown_Tick(), frame)) {
		return(std::min(frame, body_frames - 1));
	}
	return(TrafficSignal::Frame_Of(TrafficSignalMode, signal_clock_s, cell.X, cell.Y, body_frames, rail_near, rail_dist01));
}


/// <summary>
/// Fetches the drawer of a living plant: the unit palette in the light of its cell. Its art leaves the remap colors out, so any
/// color scheme gives that, and the player's shares its converters with the veins.
/// </summary>
/// <returns>Returns with the drawer, or NULL without a color scheme.</returns>
ConvertClass * TerrainTypeClass::Living_Drawer(CellClass const & cell) const
{
	if (PlayerPtr == NULL || PlayerPtr->Scheme < 0 || PlayerPtr->Scheme >= ColorSchemes.Count()) {
		return(NULL);
	}
	ColorScheme * const scheme = ColorSchemes[PlayerPtr->Scheme];
	int red, green, blue;
	cell.Display_Tint(red, green, blue);
	ConvertClass * const drawer = scheme->Converter_For_Tint(red, green, blue);
	return(drawer != NULL ? drawer : scheme->Converter);
}


/// <summary>
/// Fetches the color this type has on the radar and on a map's preview. It comes from the art.
/// </summary>
RGBClass const & TerrainTypeClass::Radar_Color(void) const
{
	Get_Image_Data();
	return(RadarColor);
}


/// <summary>
/// Adjusts the coordinate so that the object will rest on the ground.
/// This routine is used when a terrain object is placed, so that it never ends up
/// buried in the terrain at that location.
/// </summary>
/// <returns>Returns with the coordinate raised to ground level if it was below it.</returns>
Coord const TerrainTypeClass::Coord_Fixup(Coord const & coord) const
{
	Coord tmp = coord;
	if (tmp.Z < Map.Get_Height_GL(tmp)) {
		tmp.Z = Map.Get_Height_GL(tmp);
	}
	return(tmp);
}


/// <summary>
/// Adds this terrain type's data to the CRC engine specified.
/// This routine is used by the multiplayer sync checking logic to prove that every
/// machine in the game loaded the same terrain rules.
/// </summary>
void TerrainTypeClass::Compute_CRC(CRCEngine &crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc(HeapID);
	crc(IsWaterBased);
	if (IsRailPillar) {
		crc(IsRailPillar);
	}
	crc(IsTiberiumSpawn);
	crc(IsFlammable);
	crc(Foundation);
	crc(IsAnimated);
	crc(AnimationRate);
	crc(AnimationProbability);
	if (IsGasVent) {
		crc(IsGasVent);
	}
	if (TerrainLight::Has_Non_Default_Light_Config(IsLightEnabled, LightVisibility, LightIntensity, LightRedTint, LightGreenTint, LightBlueTint)) {
		crc(IsLightEnabled);
		crc(LightVisibility);
		crc(LightIntensity);
		crc(LightRedTint);
		crc(LightGreenTint);
		crc(LightBlueTint);
	}
	TerrainSpreader::Config const spreader{
		TiberiumSpawnRange,
		TiberiumSpawnStageMin,
		TiberiumSpawnStageMax,
		TiberiumSpawnStageFalloff,
		TiberiumSpawnCountMin,
		TiberiumSpawnCountMax,
		IsTiberiumScatterSpawn
	};
	if (!TerrainSpreader::Is_Default(spreader)) {
		crc(TiberiumSpawnRange);
		crc(TiberiumSpawnStageMin);
		crc(TiberiumSpawnStageMax);
		crc(TiberiumSpawnStageFalloff);
		crc(TiberiumSpawnCountMin);
		crc(TiberiumSpawnCountMax);
		crc(IsTiberiumScatterSpawn);
	}
}


/// <summary>
/// Fetches the infantry sub-positions this terrain object fills in the theater given.
/// </summary>
/// <returns>Returns with a three bit mask, 7 for the whole cell.</returns>
int TerrainTypeClass::Occupation_Bits(TheaterType theater) const
{
	return(Theater_Traits(theater).IsSnow ? SnowOccupationBits : TemperateOccupationBits);
}


/// <summary>
/// Re-attaches the artwork and occupy list this terrain type names.
/// The artwork is fetched again once the members have been read, and the occupy list is
/// picked back out of the static table that the restored foundation selects.
/// </summary>
void TerrainTypeClass::Post_Load(void)
{
	BASECLASS::Post_Load();

	Fetch_Voxel_Image();
	Fetch_Normal_Image();
	if (ImageData == NULL && IsTheater) {
		char fullname[_MAX_FNAME+_MAX_EXT];
		_makepath(fullname, NULL, NULL, Name(), Theater_Art_Suffix(Name(), Scen->Theater));
		ImageData = Terrain_Image(fullname);
	}
	Occupy = Foundation_Cells(Foundation);
}


/// <summary>
/// Lists the members this terrain type carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void TerrainTypeClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(HeapID);
	stream.Serialize(Foundation);
	if (stream.Is_Loading() && (Foundation < BSIZE_FIRST || Foundation >= BSIZE_COUNT)) {
		stream.Fail();
		return;
	}
	stream.Serialize(RadarColor);
	stream.Serialize(AnimationRate);
	stream.Serialize(AnimationProbability);
	stream.Serialize(YDrawFudge);
	stream.Serialize(TiberiumToSpawn);
	stream.Serialize(TemperateOccupationBits);
	stream.Serialize(SnowOccupationBits);
	stream.Serialize(IsWaterBased);
	stream.Serialize(IsTiberiumSpawn);
	stream.Serialize(IsFlammable);
	stream.Serialize(IsAnimated);
	stream.Serialize(IsVeinhole);
	if (stream.Version() >= SaveStamps::Anim_And_Visual_Options) {
		stream.Serialize(IsLightEnabled);
		stream.Serialize(LightVisibility);
		stream.Serialize(LightIntensity);
		stream.Serialize(LightRedTint);
		stream.Serialize(LightGreenTint);
		stream.Serialize(LightBlueTint);
	} else if (stream.Is_Loading()) {
		IsLightEnabled = false;
		LightVisibility = TerrainLight::DEFAULT_VISIBILITY;
		LightIntensity = TerrainLight::DEFAULT_INTENSITY;
		LightRedTint = NORMAL_LIGHT;
		LightGreenTint = NORMAL_LIGHT;
		LightBlueTint = NORMAL_LIGHT;
	}
	if (stream.Version() >= SaveStamps::Terrain_And_Tiberium_Options) {
		stream.Serialize(TiberiumSpawnRange);
		stream.Serialize(TiberiumSpawnStageMin);
		stream.Serialize(TiberiumSpawnStageMax);
		stream.Serialize(TiberiumSpawnStageFalloff);
		stream.Serialize(TiberiumSpawnCountMin);
		stream.Serialize(TiberiumSpawnCountMax);
		stream.Serialize(IsTiberiumScatterSpawn);
		if (stream.Is_Loading()) {
			TerrainSpreader::Config const spreader = TerrainSpreader::Sanitize(TerrainSpreader::Config{
				TiberiumSpawnRange,
				TiberiumSpawnStageMin,
				TiberiumSpawnStageMax,
				TiberiumSpawnStageFalloff,
				TiberiumSpawnCountMin,
				TiberiumSpawnCountMax,
				IsTiberiumScatterSpawn
			});
			TiberiumSpawnRange = spreader.Range;
			TiberiumSpawnStageMin = spreader.StageMin;
			TiberiumSpawnStageMax = spreader.StageMax;
			TiberiumSpawnStageFalloff = spreader.StageFalloff;
			TiberiumSpawnCountMin = spreader.CountMin;
			TiberiumSpawnCountMax = spreader.CountMax;
			IsTiberiumScatterSpawn = spreader.Scattered;
		}
	} else if (stream.Is_Loading()) {
		TiberiumSpawnRange = 1;
		TiberiumSpawnStageMin = 5;
		TiberiumSpawnStageMax = 5;
		TiberiumSpawnStageFalloff = 0.0;
		TiberiumSpawnCountMin = 1;
		TiberiumSpawnCountMax = 1;
		IsTiberiumScatterSpawn = false;
	}
	// Occupy -- points into a static table, picked again from Foundation as this loads.
}


/// <summary>
/// Fetches the class identifier of this object.
/// The save system uses this identifier to know what kind of object to create when the
/// save file is loaded back in.
/// </summary>
/// <param name="retval">Pointer to the buffer to fill in with the class identifier.</param>
/// <returns>Returns with S_OK, or E_POINTER if no buffer was supplied.</returns>
HRESULT STDMETHODCALLTYPE TerrainTypeClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_TerrainTypeClass;
	return(S_OK);
}


/// <summary>
/// Fetches the terrain type of the name specified, creating it if necessary.
/// This routine is used while the rules are being parsed, so that a terrain type may be
/// referred to before its own section has been reached.
/// </summary>
/// <returns>Returns with a pointer to the terrain type found or created.</returns>
TerrainTypeClass * TerrainTypeClass::Find_Or_Make(const char *name)
{
	return(TFind_Or_Make<TerrainTypeClass>(name, TerrainTypes));
}


/// <summary>
/// Fetches the RTTI type of this object.
/// </summary>
/// <returns>Returns with RTTI_TERRAINTYPE.</returns>
RTTIType TerrainTypeClass::Fetch_RTTI(void) const
{
	return(RTTI_TERRAINTYPE);
}


/// <summary>
/// Fetches the heap identifier of this terrain type.
/// </summary>
/// <returns>Returns with the index of this type within the terrain type heap.</returns>
int TerrainTypeClass::Fetch_Heap_ID(void) const
{
	return(HeapID);
}


/***********************************************************************************************
 * TerrainTypeClass::Draw_Fudge -- The vertical offset this type is drawn with.                *
 *=============================================================================================*/
int TerrainTypeClass::Draw_Fudge(void) const
{
	if (YDrawFudge == 0 || IsometricTileTypeClass::TreeFudge) {
		return YDrawFudge;
	}

	std::string_view const name = Name();
	return name.starts_with("TREE") && name.ends_with("TC") ? 0 : YDrawFudge;
}
