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

#define INCLUDE_COM
#include "always.h"

#include "isotype.h"

#include "_alpha.h"
#include "_convert.h"
#include "_map.h"
#include "_mixfile.h"
#include "_palette.h"
#include "_rules.h"
#include "_surface.h"
#include "_theater.h"
#include "_zbuffer.h"
#include "abuffer.h"
#include "alphalighting.h"
#include "ambience.h"
#include "animtype.h"
#include "ccfile.h"
#include "ccini.h"
#include "cell.h"
#include "compositedirty.h"
#include "conquer.h"
#include "daylift.h"
#include "dbgprint.h"
#include "draw.h"
#include "dsurface.h"
#include "gamedirs.h"
#include "gasvents.h"
#include "globals.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "groundplants.h"
#include "isotile.h"
#include "latgensets.h"
#include "halfcliff.h"
#include "lightcon.h"
#include "mainthread.h"
#include "mapgen.h"
#include "mixfile.h"
#include "narrowhigh.h"
#include "palette.h"
#include "railtraffic.h"
#include "rawfile.h"
#include "rmgcoast.h"
#include "rmgpeaks.h"
#include "rmgveinhole.h"
#include "rockrise.h"
#include "treelift.h"
#include "savestamps.h"
#include "tileallowlist.h"
#include "rules.h"
#include "savestream.h"
#include "scenario.h"
#include "shapeset.h"
#include "spritefx.h"
#include "sun.h"
#include "swizzle.h"
#include "theatertraits.h"
#include "tiledigest.h"
#include "tracker.h"
#include "tunnelroof.h"
#include "vector.h"
#include "zbuffer.h"

#include <algorithm>
#include <cctype>
#include <emmintrin.h>
#include <limits>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

extern bool Phase1_Optimisations;	// Benchmark-only switch, defined in tactical.cpp.

enum {
	ISO_WIDTH = 48,
	ISO_HEIGHT = 24,
	ISO_DRAW_WIDTH = ISO_WIDTH,
	ISO_DRAW_HEIGHT = ISO_HEIGHT-1,
};

/// Handy macro to shorten all the tileset checks
#define IS_SET_VALID(setname) (IsometricTileTypeClass::setname != ISOTILE_INVALID)
#define IS_TILE_IN_SET(setname, setsize) (ITType >= IsometricTileTypeClass::setname && ITType < IsometricTileTypeClass::setname + setsize)
#define IS_TILE_IN_VALID_SET(setname, setsize) (IS_SET_VALID(setname) && IS_TILE_IN_SET(setname, setsize))

/*
 * Z-depth shape data for the four straight ramp directions, loaded from
 * SLOP01Z through SLOP04Z for the current theater. Passed to Draw_Shape
 * as the z-shape file for depth-correct rendering on ramped cells,
 * indexed as SlopeZShapes[Ramp - 1].
 */
ShapeSet * SlopeZShapes[4];

void * IsometricTileTypeClass::CellShadowShapes;

extern void Clamp_Tile_RGB(int & r, int & g, int & b);


PaletteClass IsoTilePalette;

// The ground colours of the theatre the loaded one builds on, for the art it takes from there.
static PaletteClass BorrowedPalette;
bool IsometricTileTypeClass::IsBorrowingPalette = false;
int IsometricTileTypeClass::LoadCount = 0;

DayLiftStruct TheaterDayLift;
std::vector<GroundPlants::Picture> TheaterPlants;

DynamicVectorClass<IsometricTileTypeClass::TileInsertType *> IsometricTileTypeClass::TileInsertTypes;

struct ShadowCasterInfo {
	int Frame;
	int Index;
	int XOffset;
	int YOffset;

	ShadowCasterInfo(int frame = 0, int index = 0, int x = 0, int y = 0) : Frame(frame), Index(index), XOffset(x), YOffset(y) {}
};


ShadowCasterInfo ShadowCasterCliffInfo[CLIFF_COUNT] = {
	/* Cliff 00 */ ShadowCasterInfo(),
	/* Cliff 01 */ ShadowCasterInfo(),
	/* Cliff 02 */ ShadowCasterInfo(),
	/* Cliff 03 */ ShadowCasterInfo(),
	/* Cliff 04 */ ShadowCasterInfo(),
	/* Cliff 05 */ ShadowCasterInfo(),
	/* Cliff 06 */ ShadowCasterInfo(),
	/* Cliff 07 */ ShadowCasterInfo(),
	/* Cliff 08 */ ShadowCasterInfo(),
	/* Cliff 09 */ ShadowCasterInfo(),
	/* Cliff 10 */ ShadowCasterInfo(),
	/* Cliff 11 */ ShadowCasterInfo(),
	/* Cliff 12 */ ShadowCasterInfo(),
	/* Cliff 13 */ ShadowCasterInfo(),
	/* Cliff 14 */ ShadowCasterInfo(),
	/* Cliff 15 */ ShadowCasterInfo(),
	/* Cliff 16 */ ShadowCasterInfo(),
	/* Cliff 17 */ ShadowCasterInfo(0,0,ISO_WIDTH/2,ISO_HEIGHT),
	/* Cliff 18 */ ShadowCasterInfo(0,0,ISO_WIDTH/2,ISO_HEIGHT),
	/* Cliff 19 */ ShadowCasterInfo(0,0,ISO_WIDTH/2,ISO_HEIGHT),
	/* Cliff 20 */ ShadowCasterInfo(1,0,ISO_WIDTH/2,ISO_HEIGHT),
	/* Cliff 21 */ ShadowCasterInfo(1,0,ISO_WIDTH/2,ISO_HEIGHT),
	/* Cliff 22 */ ShadowCasterInfo(2,1,ISO_WIDTH,ISO_HEIGHT/2),
	/* Cliff 23 */ ShadowCasterInfo(3,1,ISO_WIDTH,ISO_HEIGHT/2),
	/* Cliff 24 */ ShadowCasterInfo(4,1,ISO_WIDTH,ISO_HEIGHT/2),
	/* Cliff 25 */ ShadowCasterInfo(5,0,(ISO_WIDTH/2)*3,ISO_HEIGHT),
	/* Cliff 26 */ ShadowCasterInfo(6,0,ISO_WIDTH,ISO_HEIGHT/2),
	/* Cliff 27 */ ShadowCasterInfo(7,1,ISO_WIDTH/2,0),
	/* Cliff 28 */ ShadowCasterInfo(8,0,ISO_WIDTH,ISO_HEIGHT/2),
	/* Cliff 29 */ ShadowCasterInfo(9,0,ISO_WIDTH,ISO_HEIGHT/2),
	/* Cliff 30 */ ShadowCasterInfo(10,1,0,-(ISO_HEIGHT/2)),
	/* Cliff 31 */ ShadowCasterInfo(11,1,0,-(ISO_HEIGHT/2)),
	/* Cliff 32 */ ShadowCasterInfo(12,0,ISO_WIDTH,ISO_HEIGHT/2),
	/* Cliff 33 */ ShadowCasterInfo(),
	/* Cliff 34 */ ShadowCasterInfo(),
	/* Cliff 35 */ ShadowCasterInfo(),
	/* Cliff 36 */ ShadowCasterInfo(),
	/* Cliff 37 */ ShadowCasterInfo(),
	/* Cliff 38 */ ShadowCasterInfo(),
	/* Cliff 39 */ ShadowCasterInfo(),
};


ShadowCasterInfo ShadowCasterSlopeInfo[SLOPE_COUNT] = {
	/* Slope 00 */ ShadowCasterInfo(),
	/* Slope 01 */ ShadowCasterInfo(),
	/* Slope 02 */ ShadowCasterInfo(),
	/* Slope 03 */ ShadowCasterInfo(),
	/* Slope 04 */ ShadowCasterInfo(13,6,ISO_WIDTH,ISO_HEIGHT/2),
	/* Slope 05 */ ShadowCasterInfo(),
	/* Slope 06 */ ShadowCasterInfo(14,1,ISO_WIDTH,ISO_HEIGHT/2),
	/* Slope 07 */ ShadowCasterInfo(),
	/* Slope 08 */ ShadowCasterInfo(),
	/* Slope 09 */ ShadowCasterInfo(),
};


IsometricTileType IsometricTileTypeClass::RampStart;
IsometricTileType IsometricTileTypeClass::RampSmooth;
IsometricTileType IsometricTileTypeClass::MMRampBase;
IsometricTileType IsometricTileTypeClass::ClearTile;
IsometricTileType IsometricTileTypeClass::RoughTile;
IsometricTileType IsometricTileTypeClass::SandTile;
IsometricTileType IsometricTileTypeClass::GreenTile;
IsometricTileType IsometricTileTypeClass::PaveTile;
IsometricTileType IsometricTileTypeClass::MiscPaveTile;
IsometricTileType IsometricTileTypeClass::ClearToRoughLat;
IsometricTileType IsometricTileTypeClass::ClearToSandLat;
IsometricTileType IsometricTileTypeClass::ClearToGreenLat;
IsometricTileType IsometricTileTypeClass::ClearToPaveLat;
IsometricTileType IsometricTileTypeClass::HeightBase;
IsometricTileType IsometricTileTypeClass::BlackTile;
IsometricTileType IsometricTileTypeClass::BridgeSet;
IsometricTileType IsometricTileTypeClass::TrainBridgeSet;
IsometricTileType IsometricTileTypeClass::NarrowBridgeSet = ISOTILE_INVALID;
IsometricTileType IsometricTileTypeClass::CliffSet;
IsometricTileType IsometricTileTypeClass::HalfCliffSet;
IsometricTileType IsometricTileTypeClass::HalfCliffRamps;
bool IsometricTileTypeClass::IsGenerateVeinholesInRMG = true;
int IsometricTileTypeClass::ArchBridgeShare = 0;
int IsometricTileTypeClass::SuspensionBridgeShare = 0;
bool IsometricTileTypeClass::TreeFudge = true;
int IsometricTileTypeClass::HalfCliffSetCount = 0;
int IsometricTileTypeClass::HalfCliffRampsCount = 0;
unsigned int IsometricTileTypeClass::TheaterDigest = 0;
IsometricTileType IsometricTileTypeClass::ShorePieces;
IsometricTileType IsometricTileTypeClass::WaterSet;
IsometricTileType IsometricTileTypeClass::Ice1Set;
IsometricTileType IsometricTileTypeClass::Ice2Set;
IsometricTileType IsometricTileTypeClass::Ice3Set;
IsometricTileType IsometricTileTypeClass::IceShoreSet;
IsometricTileType IsometricTileTypeClass::SlopeSetPieces;
IsometricTileType IsometricTileTypeClass::SlopeSetPieces2;
IsometricTileType IsometricTileTypeClass::MonorailSlopes;
IsometricTileType IsometricTileTypeClass::Tunnels;
IsometricTileType IsometricTileTypeClass::TrackTunnels;
IsometricTileType IsometricTileTypeClass::DirtTunnels;
IsometricTileType IsometricTileTypeClass::DirtTrackTunnels;
IsometricTileType IsometricTileTypeClass::WaterfallEast;
IsometricTileType IsometricTileTypeClass::WaterfallWest;
IsometricTileType IsometricTileTypeClass::WaterfallNorth;
IsometricTileType IsometricTileTypeClass::WaterfallSouth;
IsometricTileType IsometricTileTypeClass::CliffRamps;
IsometricTileType IsometricTileTypeClass::PavedRoads;
IsometricTileType IsometricTileTypeClass::PavedRoadEnds;
IsometricTileType IsometricTileTypeClass::Medians;
IsometricTileType IsometricTileTypeClass::RoughGround;
IsometricTileType IsometricTileTypeClass::DirtRoadJunction;
IsometricTileType IsometricTileTypeClass::DirtRoadCurve;
IsometricTileType IsometricTileTypeClass::DirtRoadStraight;
IsometricTileType IsometricTileTypeClass::DestroyableCliffs;
IsometricTileType IsometricTileTypeClass::WaterCaves;
IsometricTileType IsometricTileTypeClass::WaterCliffs;
IsometricTileType IsometricTileTypeClass::PavedRoadSlopes;
IsometricTileType IsometricTileTypeClass::DirtRoadSlopes;
IsometricTileType IsometricTileTypeClass::Rocks;
IsometricTileType IsometricTileTypeClass::CrystalTile;
IsometricTileType IsometricTileTypeClass::ClearToCrystalLat;
IsometricTileType IsometricTileTypeClass::CrystalCliff;
IsometricTileType IsometricTileTypeClass::DryShoreSet = ISOTILE_INVALID;
IsometricTileType IsometricTileTypeClass::DryRiverSet = ISOTILE_INVALID;
IsometricTileType IsometricTileTypeClass::SwampPatchSet = ISOTILE_INVALID;
IsometricTileType IsometricTileTypeClass::BeachPieceSet = ISOTILE_INVALID;
IsometricTileType IsometricTileTypeClass::MountainSet = ISOTILE_INVALID;
int IsometricTileTypeClass::SwampPatchCount = 0;
int IsometricTileTypeClass::BeachPieceCount = 0;
int IsometricTileTypeClass::MountainCount = 0;
int IsometricTileTypeClass::PeakChance = RMGPeaks::DEFAULT_CHANCE;
int IsometricTileTypeClass::PeakCascadesWeight = RMGPeaks::DEFAULT_CASCADES_WEIGHT;
int IsometricTileTypeClass::PeakOlympicsWeight = RMGPeaks::DEFAULT_OLYMPICS_WEIGHT;
int IsometricTileTypeClass::PeakGaribaldiWeight = RMGPeaks::DEFAULT_GARIBALDI_WEIGHT;
int IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_COUNT];
IsometricTileType IsometricTileTypeClass::SwampTile;
IsometricTileType IsometricTileTypeClass::WaterToSwampLat;
IsometricTileType IsometricTileTypeClass::BlueMoldTile;
IsometricTileType IsometricTileTypeClass::ClearToBlueMoldLat;
IsometricTileType IsometricTileTypeClass::BridgeTopLeft1;
IsometricTileType IsometricTileTypeClass::BridgeTopLeft2;
IsometricTileType IsometricTileTypeClass::BridgeBottomRight1;
IsometricTileType IsometricTileTypeClass::BridgeBottomRight2;
IsometricTileType IsometricTileTypeClass::BridgeTopRight1;
IsometricTileType IsometricTileTypeClass::BridgeTopRight2;
IsometricTileType IsometricTileTypeClass::BridgeBottomLeft1;
IsometricTileType IsometricTileTypeClass::BridgeBottomLeft2;
IsometricTileType IsometricTileTypeClass::BridgeMiddle1;
IsometricTileType IsometricTileTypeClass::BridgeMiddle2;

IsometricTileType IsometricTileTypeClass::ShadowCasterTiles[5];


/***********************************************************************************************
 * TemplateTypeClass::TemplateTypeClass -- Constructor for template type objects.              *
 *                                                                                             *
 *    This is the constructor for the template types.                                          *
 *                                                                                             *
 * INPUT:   see below...                                                                       *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
IsometricTileTypeClass::IsometricTileTypeClass(IsometricTileType type, int unknown1, unsigned char unknown2, char const * ininame, bool skip_registration) :
	BASECLASS(ininame),
	HeapID(type),
	MarbleMadness(ISOTILE_NONE),
	NonMarbleMadness(ISOTILE_NONE),
	TileSetBaseID(0),
	PreviewTiles(),
	NextTileTypeInSet(NULL),
	ToSnowTheater(-1),
	ToTemperateTheater(-1),
	Anim(ANIM_NONE),
	Offset(Point2D(0,0)),
	AttachesTo(-1),
	ZAdjust(0),
	Unused1((unsigned char)unknown1),
	IsMorphable(false),
	IsShadowCaster(false),
	IsAllowToPlace(true),
	IsRequiredForRMG(false),
	Width(0),
	Height(0),
	Unused2(unknown2),
	NumTileTypesInSet(1),
	IsFileLoaded(false),
	//Filename(),
	IsAllowBurrowing(true),
	IsAllowTiberium(false),
	IsAllowBuilding(true),
	IsAllowVeins(true),
	IsWaterTunnel(false),
	AllowedTiberiumsRaw(),
	AllowedSmudgesRaw(),
	UseCount(0)
{
	AbstractTypePtrTracker.Add(this);
	if (!skip_registration) {
		IsometricTileTypes.Add(this);
	}

	GivenName = ininame;

	Filename[0] = '\0';

	IsStealthy = true;
	IsSelectable = false;
	IsLegalTarget = false;
	IsInsignificant = true;
	IsImmune = true;
	IsFootprint = false;
}


/// <summary>
/// Destroys this tile type and everything hanging off it.
/// The rest of the variation chain goes with it, along with any artwork and preview colors
/// it owns, and the tile type is unhooked from the type heaps so that nothing is left
/// pointing at it.
/// </summary>
IsometricTileTypeClass::~IsometricTileTypeClass(void)
{
	Detach_This_From_All(this, true);

	IsometricTileTypeClass * next = NextTileTypeInSet;

	if (next != NULL) {
		NextTileTypeInSet = NULL;
		delete next;
	}

	if (ImageData != NULL && IsFileLoaded) {
		delete [] (unsigned char *)ImageData;
	}

	ImageData = NULL;

	IsometricTileTypes.Delete(this);
	AbstractTypePtrTracker.Delete(this);

	for (int i = PreviewTiles.Count() - 1; i >= 0; i--) {
		if (PreviewTiles[i] != NULL) {
			delete [] PreviewTiles[i];
		}
		PreviewTiles.Delete_Index(i);
	}
}


/***********************************************************************************************
 * TemplateTypeClass::Land_Type -- Determines land type from template and icon number.         *
 *                                                                                             *
 *    This routine will convert the specified icon number into the appropriate land type. The  *
 *    land type can be determined from the embedded colors in the "control template" section   *
 *    of the original art file. This control information is encoded into the icon data file    *
 *    to be retrieved and interpreted as the program sees fit. The engine only recognizes      *
 *    the first 16 colors as control colors, so the control map color value serves as an       *
 *    index into a simple lookup table.                                                        *
 *                                                                                             *
 * INPUT:   icon  -- The icon number within this template that is to be examined and used      *
 *                   to determine the land type.                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the land type that corresponds to the icon number specified.          *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/12/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
LandType IsometricTileTypeClass::Land_Type(int tile) const
{
	IsoTileSet const * tileset = (IsoTileSet const *)Get_Image_Data();

	if (tileset != NULL) {
		IsoTileRecord const * record = tileset->Fetch_Record_Pointer(tile);
		if (record != NULL) {
			static LandType _land[16] = {
				LAND_CLEAR,
				LAND_ICE,
				LAND_ICE,
				LAND_ICE,
				LAND_ICE,
				LAND_TUNNEL,
				LAND_RAILROAD,
				LAND_ROCK,
				LAND_ROCK,			// Rock
				LAND_WATER,
				LAND_BEACH,
				LAND_ROAD,
				LAND_ROAD,
				LAND_CLEAR,
				LAND_ROUGH,			// Rough
				LAND_ROCK,
			};

			return(_land[record->TileType]);
		}
	}
	return(LAND_CLEAR);
}


/// <summary>
/// Does this tile set hold the specified sub-tile?
/// </summary>
/// <param name="tile">The sub-tile index to look for.</param>
/// <param name="load">Should the artwork be loaded first if it is not resident?</param>
/// <returns>bool; Does the sub-tile exist?</returns>
bool IsometricTileTypeClass::Is_Tile_Index_Valid(int tile, bool load)
{
	if (load) {
		Load_Tile_Image();
	}

	IsoTileSet const * tileset = (IsoTileSet const *)Get_Image_Data();
	if (tileset != NULL && tile < (tileset->Tile_Count()) && tileset->Record(tile) != NULL) {
		return(true);
	}
	return(false);
}


/// <summary>
/// Ensures that this tile type's artwork is resident.
/// </summary>
/// <returns>bool; Is the artwork loaded and ready to draw?</returns>
bool IsometricTileTypeClass::Load_Tile_Image(void)
{
	if (ImageData == NULL && IsFileLoaded) {
		Load_Tile_Data();
	}
	return(ImageData != NULL);
}


/// <summary>
/// Fetches this tile type's artwork.
/// The artwork is loaded on demand, so a tile type whose image was trimmed out of memory
/// will quietly reload itself the moment something asks to draw it.
/// </summary>
/// <returns>Returns with a pointer to the tile set data. Otherwise, NULL is returned if
/// the artwork could not be loaded.</returns>
void const * IsometricTileTypeClass::Get_Image_Data(void) const
{
	void const * data = BASECLASS::Get_Image_Data();
	if (data == NULL && IsFileLoaded) {
		MAIN_THREAD_ASSERT("IsometricTileTypeClass::Get_Image_Data load");
		((IsometricTileTypeClass *)this)->Load_Tile_Data();
		data = BASECLASS::Get_Image_Data();
	}
	return(data);
}


/***********************************************************************************************
 * TemplateTypeClass::From_Name -- Determine template from ASCII name.                         *
 *                                                                                             *
 *    This routine is used to determine the template number given only                         *
 *    an ASCII representation. The scenario loader uses this routine                           *
 *    to construct the map from the INI control file.                                          *
 *                                                                                             *
 * INPUT:   name  -- Pointer to the ASCII name of the template.                                *
 *                                                                                             *
 * OUTPUT:  Returns with the template number. If the name had no match,                        *
 *          then returns with TEMPLATE_NONE.                                                   *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/23/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
IsometricTileType IsometricTileTypeClass::From_Name(char const * name)
{
	if (name != NULL) {
		for (int index = ISOTILE_FIRST; index < IsometricTileTypes.Count(); index++) {
			if (stricmp(IsometricTileTypes[index]->IniName, name) == 0) {
				return(IsometricTileType(index));
			}
		}
	}
	return(ISOTILE_NONE);
}


/***********************************************************************************************
 * TemplateTypeClass::Occupy_List -- Determines occupation list.                               *
 *                                                                                             *
 *    This routine is used to examine the template map and build an                            *
 *    occupation list. This list is used to render a template cursor as                        *
 *    well as placement of icon numbers.                                                       *
 *                                                                                             *
 * INPUT:   placement   -- Is this for placement legality checking only? The normal condition  *
 *                         is for marking occupation flags.                                    *
 *                                                                                             *
 * OUTPUT:  Returns with a pointer to the template occupation list.                            *
 *                                                                                             *
 * WARNINGS:   The return pointer is valid only until the next time that                       *
 *             this routine is called.                                                         *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/23/1994 JLB : Created.                                                                 *
 *   12/12/1995 JLB : Optimized for direct access to iconset data.                             *
 *=============================================================================================*/
Cell const * IsometricTileTypeClass::Occupy_List(bool placement) const
{
	static Cell _occupy[13*8+5+11];
	Cell	* ptr;

	IsoTileSet const * tileset = (IsoTileSet const *)Get_Image_Data();
	uint32_t const * map = tileset->TileOffsets;

	ptr = &_occupy[0];
	for (int index = 0; index < Width * Height; index++) {
		if (*map++ != 0) {
			*ptr++ = Cell(index % Width, index / Width);
		}
	}
	*ptr = REFRESH_EOL;

	return((Cell const *)&_occupy[0]);
}


/// <summary>
/// Fetches one of the variations of this tile type.
/// A tile type that has several visual variations keeps them on a chain, and this routine
/// walks along to the one asked for. The index wraps around the chain, so the caller may
/// hand in any value at all.
/// </summary>
/// <param name="index">The variation wanted.</param>
/// <returns>Returns with a pointer to the tile type for that variation.</returns>
IsometricTileTypeClass * IsometricTileTypeClass::Next_Tile_From_Set(int index)
{
	int num = NumTileTypesInSet;
	int i = index;
	if (i > num - 1) {
		i = i % num;
	}

	if (i == 0) {
		return(this);
	}

	IsometricTileTypeClass * next = this;
	do {
		next = next->NextTileTypeInSet;
	} while (--i != 0);
	return(next);
}


/// <summary>
/// Adjusts a tile type index for any inserted tile sets.
/// Extra tile sets can be spliced into the middle of the heap, which shifts everything
/// that follows them. Use this routine to bring an index that was recorded before the
/// insertion back into line with the heap as it now stands.
/// </summary>
/// <param name="current_type">The tile type index to adjust.</param>
/// <returns>Returns with the adjusted tile type index.</returns>
IsometricTileType IsometricTileTypeClass::Fixup_Tile_Type(IsometricTileType current_type)
{
	IsometricTileType new_type = current_type;
	if (current_type == ISOTILE_NONE) {
		return(new_type);
	}
	// A tile of the half cliff sets keeps its number: maps name it by the fixed numbering (halfcliff.h), which no
	// LastTilesInSet insert before it moves.
	if (HalfCliff::Lost_Role(int(current_type), int(HalfCliffSet), HalfCliffSetCount, int(HalfCliffRamps), HalfCliffRampsCount) == HalfCliff::Role::NONE
		&& HalfCliff::Role_Of_Tile(int(current_type)) != HalfCliff::Role::NONE) {
		return(new_type);
	}
	// The narrow bridge set stands at fixed numbers behind them, and the further sets behind that.
	if (NarrowBridgeSet == HalfCliff::FIXED_END && current_type >= HalfCliff::FIXED_END && current_type < HalfCliff::FIXED_END + NarrowHigh::SET_COUNT) {
		return(new_type);
	}
	if (Further_Set(current_type) >= 0) {
		return(new_type);
	}

	for (int i = 0; i < TileInsertTypes.Count(); i++) {
		TileInsertType *tileinsert = TileInsertTypes[i];
		if (tileinsert->Count > current_type) {
			break;
		}
		/*
		 * Apply the offset caused by this insert (shift tile ID forward).
		 */
		new_type += tileinsert->Offset;
	}
	return(new_type);
}


/// <summary>
/// Fetches a tile lighting converter for the specified tint.
/// This routine hands back the converter already built for that tint, making one if the
/// tint has not been asked for before. Cells share their converters this way instead of
/// each building its own set of remap tables.
/// </summary>
/// <param name="r">The red tint level of the lighting.</param>
/// <param name="g">The green tint level of the lighting.</param>
/// <param name="b">The blue tint level of the lighting.</param>
/// <returns>Returns with a pointer to the converter to draw with. Otherwise, NULL is
/// returned if there is no visible surface to build one for.</returns>
LightConvertClass * IsometricTileTypeClass::Find_Or_Make_Drawer(int r, int g, int b)
{
	LightConvertClass * drawer;

	if (VisibleSurface == NULL) {
		return(NULL);
	}

	if (r == NORMAL_LIGHT && g == NORMAL_LIGHT && b == NORMAL_LIGHT && TileDrawers.Count() != 0) {
		return(TileDrawers[0]);
	}

	Clamp_Tile_RGB(r,g,b);

	/*
	 * Perf: a map-wide relight (Relight_Map after a weather/day-night tint step) re-picks the
	 * drawer of every cell, and the plain search below is O(cells x drawers). A small direct
	 * mapped memo of (tint -> list index) answers almost every lookup at once. A memo entry is
	 * only trusted while the list still holds that same drawer at that index with that tint,
	 * so additions, frees and retints can never make it return a drawer the search would not.
	 * Drawers are only created when no match exists, so a tint has at most one drawer.
	 */
	static const int DRAWER_MEMO_SIZE = 64;
	static LightConvertClass * _memo_drawer[DRAWER_MEMO_SIZE] = { NULL };
	static int _memo_index[DRAWER_MEMO_SIZE] = { 0 };
	unsigned int const memo_slot = ((unsigned int)r * 73856093u ^ (unsigned int)g * 19349663u ^ (unsigned int)b * 83492791u) % DRAWER_MEMO_SIZE;
	{
		int const mi = _memo_index[memo_slot];
		LightConvertClass * const md = _memo_drawer[memo_slot];
		if (md != NULL && mi >= 1 && mi < TileDrawers.Count() && TileDrawers[mi] == md &&
			md->NormalRedTint == r && md->NormalGreenTint == g && md->NormalBlueTint == b) {
			return(md);
		}
	}

	for (int i = 1; i < TileDrawers.Count(); i++) {
		drawer = TileDrawers[i];
		if (drawer->NormalRedTint == r && drawer->NormalGreenTint == g && drawer->NormalBlueTint == b) {
			_memo_drawer[memo_slot] = drawer;
			_memo_index[memo_slot] = i;
			return(drawer);
		}
	}

	drawer = new LightConvertClass(IsoTilePalette, GamePalette, *VisibleSurface, r, g, b, TileDrawers.Count() != 0);
	TileDrawers.Add(drawer);
	_memo_drawer[memo_slot] = drawer;
	_memo_index[memo_slot] = TileDrawers.Count() - 1;

	return(drawer);
}


/// <summary>
/// Frees the tile drawers that no cell is drawing through any more.
/// Drawers accumulate as changing light mints new tints, so this routine is used to hand the
/// unreferenced ones back. The sweep is spread across calls so that reclaiming a large pool
/// does not stall the game loop.
/// </summary>
/// <param name="drawer_budget">The number of drawers this routine may examine before yielding.</param>
/// <param name="force">Should the whole pool be swept regardless of the budget?</param>
/// <returns>bool; Is there more left to free?</returns>
bool IsometricTileTypeClass::Free_Unused_Drawers(int drawer_budget, bool force)
{
	int remaining = drawer_budget;
	bool more = false;
	bool deleted_any = false;

	for (int i = TileDrawers.Count() - 1; i >= 1; i--) {
		if (!force && remaining <= 0) {
			more = true;
			break;
		}
		if (!force) {
			remaining--;
		}

		LightConvertClass * drawer = TileDrawers[i];
		if (drawer != NULL && drawer->ReferenceCount <= 0) {
			/*
			 * GPU world view: sprite records of the frame being recorded may still point at it
			 * (gpusprite.h GpuSprite_Defer_Delete); then the delete waits for them. With no
			 * record pending it is deleted here, as before.
			 */
			if (!GpuSprite_Defer_Delete([](void * p) { delete static_cast<LightConvertClass *>(p); }, drawer)) {
				delete drawer;
			}
			TileDrawers.Delete_Index(i);
			deleted_any = true;
		}
	}

	/*
	 * Still needed: the GPU terrain's colour table slots know tile drawers by their address
	 * (gputerrain.cpp Get_Drawer_Slot), and a drawer made later at a freed one's address must
	 * not pass for it. The GPU sprite pass is not touched by it beyond a counter: its slots
	 * compare ConvertClass::Generation, which a new drawer never shares.
	 */
	if (deleted_any) {
		GpuTerrain_Invalidate_Drawers();
	}

	return(more);
}


/// <summary>
/// Fetches the drawer for art the theatre takes from the one it builds on.
/// It gives the light of the drawer named, in the colors that art was painted for.
/// </summary>
/// <param name="drawer">The tile drawer for the light at that place, or NULL.</param>
/// <returns>Returns with the drawer named when the theatre has no art in other colors than its own.</returns>
LightConvertClass * IsometricTileTypeClass::Borrowed_Drawer(LightConvertClass * drawer)
{
	return(IsBorrowingPalette && drawer != NULL ? drawer->Twin_For(BorrowedPalette) : drawer);
}


/// <summary>
/// Fetches the colors of the ground, for a picture made for this theater or for one it borrows art from.
/// </summary>
PaletteClass const & IsometricTileTypeClass::Ground_Palette(bool is_borrowed)
{
	return(IsBorrowingPalette && is_borrowed ? BorrowedPalette : IsoTilePalette);
}


/// <summary>
/// Creates the default tile lighting converter.
/// This routine throws away the converters built for the previous theater and installs a
/// fresh untinted one in their place. Every cell is told to forget its cached converter
/// so that it will ask for a new one as it redraws.
/// </summary>
void IsometricTileTypeClass::Init_Drawers(void)
{
	for (int i = 0; i < TileDrawers.Count(); i++) {
		LightConvertClass *drawer = TileDrawers[i];
		delete drawer;
		TileDrawers.Delete_Index(i);
		i--;
	}

	TileDrawers.Add(new LightConvertClass(IsoTilePalette, GamePalette, *VisibleSurface));

	BlubCell.Drawer = NULL;
	BlubCell.Init_Drawer();

	Map.Reset_Iterator();
	CellClass * cptr = Map.Iterate();
	while (cptr != NULL) {
		cptr->Drawer = NULL;
		cptr = Map.Iterate();
	}

	GpuTerrain_Invalidate_Drawers();
}

// Indexes all loose files across UserDirectory, CWD, and search directories once per theater
// so Read_Control_File and Load_Tile_Data avoid tens of thousands of failed CreateFile probes.
static std::unordered_map<std::string, std::string> LooseTileFiles;
static TheaterType TileFileProbeTheater = THEATER_NONE;
static bool LooseTileScanDone = false;

static std::string Lower_Name(char const * name)
{
	std::string out;
	if (name != nullptr) {
		out.reserve(strlen(name));
		for (unsigned char ch : std::string_view(name)) {
			out.push_back((char)std::tolower(ch));
		}
	}
	return(out);
}

static void Scan_Loose_Tile_Dir(std::string const & dir)
{
	if (dir.empty()) {
		return;
	}
	std::string normalized = dir;
	char back = normalized.back();
	if (back != '\\' && back != '/' && back != ':') {
		normalized.push_back('\\');
	}
	std::string pattern = normalized + "*";
	WIN32_FIND_DATAA fd;
	HANDLE find = FindFirstFileA(pattern.c_str(), &fd);
	if (find == INVALID_HANDLE_VALUE) {
		return;
	}
	do {
		if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
			continue;
		}
		std::string key = Lower_Name(fd.cFileName);
		LooseTileFiles.try_emplace(std::move(key), normalized + fd.cFileName);
	} while (FindNextFileA(find, &fd));
	FindClose(find);
}

static void Ensure_Loose_Tile_Lookup(void)
{
	if (LooseTileScanDone) {
		return;
	}
	LooseTileScanDone = true;
	LooseTileFiles.clear();

	std::string const user_dir = User_Directory_Name();
	if (!user_dir.empty()) {
		Scan_Loose_Tile_Dir(user_dir);
	}
	char cwd[MAX_PATH] = {};
	if (GetCurrentDirectoryA(sizeof(cwd), cwd) > 0) {
		Scan_Loose_Tile_Dir(cwd);
	}
	for (int idx = 0; ; ++idx) {
		char const * sp = CDFileClass::Search_Path(idx);
		if (sp == nullptr) {
			break;
		}
		Scan_Loose_Tile_Dir(sp);
	}
}

static std::string const * Find_Loose_Tile_Path(char const * path)
{
	if (path == nullptr || path[0] == '\0' || strchr(path, '\\') != NULL || strchr(path, '/') != NULL) {
		return(nullptr);
	}
	Ensure_Loose_Tile_Lookup();
	auto const found = LooseTileFiles.find(Lower_Name(path));
	return(found != LooseTileFiles.end() ? &found->second : nullptr);
}

static bool Tile_File_Available(char const * path)
{
	if (path == nullptr || path[0] == '\0') {
		return(false);
	}
	if (strchr(path, '\\') != NULL || strchr(path, '/') != NULL) {
		CCFileClass file(path);
		return(file.Is_Available());
	}
	char upper[_MAX_PATH];
	snprintf(upper, sizeof(upper), "%s", path);
	if (MFCD::Offset(upper) != 0) {
		return(true);
	}
	return(Find_Loose_Tile_Path(path) != nullptr);
}



// Tile numbers that hold no tile: the room kept before the sets read at fixed numbers (halfcliff.h).
struct EmptyTileRun {
	int First;
	int Count;
};
static std::vector<EmptyTileRun> EmptyTileRuns;


// The animations the tiles of this theater carry, by name: the types behind the numbers change with the rules.
struct TileAnim {
	IsometricTileTypeClass * Tile;
	std::string Name;
};
static std::vector<TileAnim> TileAnims;


/// <summary>
/// Finds the animation a tile of the theater carries. One the rules do not list, such as the roof of a further tunnel
/// set, is made here and reads its own section of the art file; without that section a roof lies as the stock roofs do.
/// </summary>
static AnimTypeClass * Find_Tile_Anim(char const * name)
{
	int const known = AnimTypes.Count();
	AnimTypeClass * const type = AnimTypeClass::Find_Or_Make(name);
	if (type == NULL || AnimTypes.Count() == known || type->Read_INI(ArtINI) || !TunnelRoof::Is_Roof(name)) {
		return(type);
	}
	type->IsTheater = true;
	type->IsNormalized = true;
	type->IsGroundLayer = true;
	type->IsFlat = true;
	type->IsDemandLoad = true;
	type->IsShouldFogRemove = false;
	type->YSortAdjust = 1000;
	type->LoopStart = 0;
	type->LoopEnd = 0;
	type->Loops = -1;
	type->Delay = 0;
	type->DetailLevel = 0;
	return(type);
}


static bool Is_Empty_Tile(int tile)
{
	for (EmptyTileRun const & run : EmptyTileRuns) {
		if (tile >= run.First && tile < run.First + run.Count) {
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Which of the further sets of fixed numbers (halfcliff.h FURTHER_SETS) holds this tile?
/// </summary>
/// <param name="tile">The tile type to ask about.</param>
/// <returns>Returns with the set's place in FURTHER_SETS, or -1 when no loaded one holds it.</returns>
int IsometricTileTypeClass::Further_Set(IsometricTileType tile)
{
	int const set = HalfCliff::Further_Of_Tile(int(tile));
	return(set >= 0 && int(tile) < HalfCliff::FURTHER_SETS[set].FirstTile + FurtherSetCounts[set] ? set : -1);
}


/// <summary>
/// Which tile does this one stand for? A shore or a half cliff with a wall on it, a shore with a quay, a shore a creek runs out of, a
/// cliff it falls over and a slope behave as the plain piece (halfcliff.h). Any other tile stands for itself.
/// </summary>
/// <param name="tile">The tile type to ask about.</param>
/// <returns>Returns with the plain piece's tile, or with the tile itself.</returns>
IsometricTileType IsometricTileTypeClass::Plain_Twin(IsometricTileType tile)
{
	int const set = tile < HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_CREEKS].FirstTile ? -1 : Further_Set(tile);
	if (set < 0) {
		return(tile);
	}
	HalfCliff::PlainPiece const plain = HalfCliff::Plain_Piece(set, int(tile) - HalfCliff::FURTHER_SETS[set].FirstTile);
	switch (plain.Set) {
	case HalfCliff::PlainSet::SHORE:
		return(ShorePieces == ISOTILE_INVALID ? tile : IsometricTileType(ShorePieces + plain.Piece));
	case HalfCliff::PlainSet::HALF_CLIFF:
		return(HalfCliffSet == ISOTILE_INVALID ? tile : IsometricTileType(HalfCliffSet + plain.Piece));
	case HalfCliff::PlainSet::CLIFF:
		return(CliffSet == ISOTILE_INVALID ? tile : IsometricTileType(CliffSet + plain.Piece));
	case HalfCliff::PlainSet::RAMP:
		return(SlopeSetPieces == ISOTILE_INVALID || plain.Piece < 0 || plain.Piece >= SLOPE_COUNT ? tile : IsometricTileType(SlopeSetPieces + plain.Piece));
	case HalfCliff::PlainSet::HALF_RAMP:
		return(HalfCliffRamps == ISOTILE_INVALID || plain.Piece < 0 || plain.Piece >= HalfCliffRampsCount ? tile : IsometricTileType(HalfCliffRamps + plain.Piece));
	case HalfCliff::PlainSet::NARROW_BRIDGE:
		return(NarrowBridgeSet == ISOTILE_INVALID ? tile : IsometricTileType(NarrowBridgeSet + plain.Piece));
	default:
		return(tile);
	}
}


/// <summary>
/// For an intact breakable slope (set 129, CSLOPE), returns its fallen partner (tile + 1) only if
/// both the intact and fallen tiles are loaded and have non-null image data; otherwise ISOTILE_INVALID.
/// </summary>
IsometricTileType IsometricTileTypeClass::Breakable_Partner(IsometricTileType tile)
{
	int const set = Further_Set(tile);
	if (set != HalfCliff::FURTHER_BREAKABLE_SLOPES) {
		return(ISOTILE_INVALID);
	}
	int const piece = int(tile) - HalfCliff::FURTHER_SETS[set].FirstTile;
	if (!HalfCliff::Is_Breakable_Intact(set, piece) || piece + 1 >= FurtherSetCounts[set]) {
		return(ISOTILE_INVALID);
	}
	int const partner = int(tile) + 1;
	if (int(tile) < 0 || int(tile) >= IsometricTileTypes.Count() || partner < 0 || partner >= IsometricTileTypes.Count()) {
		return(ISOTILE_INVALID);
	}
	if (Further_Set(IsometricTileType(partner)) != HalfCliff::FURTHER_BREAKABLE_SLOPES) {
		return(ISOTILE_INVALID);
	}
	IsometricTileTypeClass * const intact_type = IsometricTileTypes[tile];
	IsometricTileTypeClass * const fallen_type = IsometricTileTypes[partner];
	if (intact_type == nullptr || fallen_type == nullptr) {
		return(ISOTILE_INVALID);
	}
	if ((intact_type->IsFileLoaded && intact_type->Filename[0] == '\0')
		|| (fallen_type->IsFileLoaded && fallen_type->Filename[0] == '\0')) {
		return(ISOTILE_INVALID);
	}
	if (intact_type->Get_Image_Data() == nullptr || fallen_type->Get_Image_Data() == nullptr) {
		return(ISOTILE_INVALID);
	}
	return(IsometricTileType(partner));
}


/// <summary>
/// How high is the cliff this cell of a landslide lies in the place of?
/// </summary>
/// <param name="tile">The tile type to ask about.</param>
/// <param name="subtile">The cell of the tile.</param>
/// <returns>Returns with the levels from its rim to its low rock, or 0 when the tile is no landslide or the cell lies behind the rim or before the low rock.</returns>
int IsometricTileTypeClass::Slide_Levels(IsometricTileType tile, int subtile)
{
	int const set = Further_Set(tile);
	return(set < 0 ? 0 : HalfCliff::Slide_Face_Levels(set, int(tile) - HalfCliff::FURTHER_SETS[set].FirstTile, subtile));
}


/// <summary>
/// Does the theatre hold no tile under this number of the further sets, only the room kept for one?
/// </summary>
bool IsometricTileTypeClass::Is_Lost_Further_Tile(IsometricTileType tile)
{
	return(HalfCliff::Further_Of_Tile(int(tile)) >= 0 && Further_Set(tile) < 0 && (int(tile) >= IsometricTileTypes.Count() || Is_Empty_Tile(int(tile))));
}


/// <summary>
/// Which piece of a tunnel mouth is this tile, and what runs through it? The one place that knows every set of tunnels.
/// </summary>
/// <param name="tile">The tile type to ask about.</param>
/// <returns>Returns with the piece, or with none when the tile belongs to no tunnel (tunnelset.h).</returns>
TunnelSet::Tile IsometricTileTypeClass::Tunnel_At(IsometricTileType tile)
{
	if (tile < ISOTILE_FIRST || tile >= IsometricTileTypes.Count()) {
		return(TunnelSet::Tile());
	}
	if ((int)tile >= HalfCliff::CLIFF_FIRST_TILE) {
		int const set = Further_Set(tile);
		if (set >= 0) {
			return(TunnelSet::In_Further(set, (int)tile - HalfCliff::FURTHER_SETS[set].FirstTile));
		}
	}
	struct Named
	{
		IsometricTileType First;
		TunnelSet::Bed Is;
	};
	Named const named[] = {
		{Tunnels, TunnelSet::Bed::ROAD},
		{TrackTunnels, TunnelSet::Bed::RAIL},
		{DirtTunnels, TunnelSet::Bed::ROAD},
		{DirtTrackTunnels, TunnelSet::Bed::RAIL},
	};
	for (Named const & set : named) {
		TunnelSet::Tile const found = TunnelSet::In_Named(set.Is, set.First == ISOTILE_INVALID ? -1 : (int)set.First, (int)tile);
		if (found.Is_Tunnel()) {
			return(found);
		}
	}
	IsometricTileTypeClass const * const type = IsometricTileTypes[tile];
	return(TunnelSet::By_File(type->Filename, (int)tile - type->TileSetBaseID));
}


/// The first of the stock transition pieces of a plain ground tile, or -1 when the theatre has none for it.
static int Stock_Pieces_Of(int plain)
{
	if (plain < 0) {
		return(-1);
	}
	if (plain == IsometricTileTypeClass::RoughTile) return(IsometricTileTypeClass::ClearToRoughLat);
	if (plain == IsometricTileTypeClass::SandTile) return(IsometricTileTypeClass::ClearToSandLat);
	if (plain == IsometricTileTypeClass::GreenTile) return(IsometricTileTypeClass::ClearToGreenLat);
	if (plain == IsometricTileTypeClass::CrystalTile) return(IsometricTileTypeClass::ClearToCrystalLat);
	if (plain == IsometricTileTypeClass::BlueMoldTile) return(IsometricTileTypeClass::ClearToBlueMoldLat);
	return(-1);
}


/// <summary>
/// Appends the generated ground sets of LATGEN.INI (latgensets.h) after the theatre's own tile sets.
/// No stock tile number moves. Where LATGEN.INI names the place of the first set, the tile numbers
/// up to it are filled with placeholder tiles that have no image, so a map holding one of them
/// loses that tile as it did when the number was past the end of the theatre.
/// </summary>
template<typename AddSet, typename FirstOf>
static void Append_Generated_Sets(TheaterType theater, CCINIClass & ini, bool from_ccfile, int & setid, int & heapid, AddSet add_set, FirstOf first_of)
{
	LatGen_Read(theater);
	GpuTerrain_Invalidate_Theater();
	int const families = LatGen_Family_Count();
	bool appends = false;
	for (int f = 0; f < families; f++) {
		LatGenFamily & family = LatGen_Family(f);
		family.PlainTile = first_of(family.PlainSet);
		family.BaseTile = first_of(family.BaseSet);
		family.StockTile = first_of(family.StockSet);
		family.PlainPieces = Stock_Pieces_Of(family.PlainTile);
		family.BasePieces = Stock_Pieces_Of(family.BaseTile);
		appends = appends || family.StockSet < 0;
	}
	if (!appends) {
		return;
	}
	if (!from_ccfile) {
		DebugString("[LATGEN] generated sets need tile art loaded on demand; none appended\n");
		return;
	}

	int const wanted_set = LatGen_Wanted_First_Set();
	int const wanted_tile = LatGen_Wanted_First_Tile();
	if (wanted_set >= 0 || wanted_tile >= 0) {
		int const placeholders = LatGen::Placeholder_Tiles(heapid, wanted_tile);
		if (placeholders < 0 || wanted_set < setid) {
			DebugString("[LATGEN] %s holds %d sets and %d tiles, past FirstSet=%d FirstTile=%d: the generated sets follow its last set, and a map editor's tile numbers will not agree\n",
				Theaters[theater].Name, setid, heapid, wanted_set, wanted_tile);
		} else {
			LatGen_Set_Placeholders(heapid, placeholders);
			int const first = heapid;
			for (int i = 0; i < placeholders; i++) {
				IsometricTileTypeClass * const tile = new IsometricTileTypeClass((IsometricTileType)heapid++, 3, 0, "LGNONE", false);
				tile->IsAllowToPlace = false;
				tile->IsFileLoaded = true;
				tile->TileSetBaseID = first;
				tile->PreviewTiles.Clear();
			}
			while (setid < wanted_set) {
				add_set(heapid, 0);
				setid++;
			}
			DebugString("[LATGEN] %s: %d placeholder tiles %d..%d, first generated set is %d\n", Theaters[theater].Name, placeholders, first, heapid - 1, setid);
		}
	}

	int const ramp_set = ini.Get_Int("General", "RampBase", -1);
	int const ramp_first = first_of(ramp_set);
	for (int f = 0; f < families; f++) {
		LatGenFamily & family = LatGen_Family(f);
		if (family.StockSet >= 0) {
			continue;
		}
		if (family.Slopes) {
			// One tile a stock slope: the slope's file with the new ground laid on it. Its flags are the ramp set's.
			if (family.PlainTile < 0 || ramp_first < 0) {
				DebugString("[LATGEN] %s: tile set %d or the ramp set %d is not in the theatre; no set appended\n", family.Section, family.PlainSet, ramp_set);
				continue;
			}
			char section[64];
			sprintf(section, "TileSet%04d", ramp_set);
			family.Count = std::min(ini.Get_Int(section, "TilesInSet", RAMP_BASE_COUNT), int(RAMP_BASE_COUNT));
			family.TemplateTile = ramp_first;
			family.Morphable = ini.Get_Bool(section, "Morphable", false);
			family.AllowTiberium = ini.Get_Bool(section, "AllowTiberium", false);
			family.AllowBuilding = ini.Get_Bool(section, "AllowBuilding", true);
			family.AllowBurrowing = ini.Get_Bool(section, "AllowBurrowing", true);
			family.AllowVeins = ini.Get_Bool(section, "AllowVeins", true);
			family.WaterTunnel = ini.Get_Bool(section, "WaterTunnel", false);
			{
				char list_buf[512];
				if (ini.Get_String(section, "AllowedTiberiums", "", list_buf, sizeof(list_buf)) > 0) {
					family.AllowedTiberiumsRaw = TileAllowlist::Normalize_List(list_buf);
				} else {
					family.AllowedTiberiumsRaw.clear();
				}
				if (ini.Get_String(section, "AllowedSmudges", "", list_buf, sizeof(list_buf)) > 0) {
					family.AllowedSmudgesRaw = TileAllowlist::Normalize_List(list_buf);
				} else {
					family.AllowedSmudgesRaw.clear();
				}
			}
			family.SetNumber = setid;
			family.First = heapid;
			add_set(heapid, family.Count);
			for (int k = 0; k < family.Count; k++) {
				char tile_name[32];
				char given_name[128];
				_snprintf(tile_name, sizeof(tile_name), "%.8s%02d", family.FileName, k + 1);
				tile_name[sizeof(tile_name) - 1] = '\0';
				sprintf(given_name, "%.28s %02d", family.SetName, k + 1);
				IsometricTileTypeClass * const tile = new IsometricTileTypeClass((IsometricTileType)heapid++, 3, 0, tile_name, false);
				tile->GivenName = given_name;
				tile->IsMorphable = family.Morphable;
				tile->IsAllowTiberium = family.AllowTiberium;
				tile->IsAllowBuilding = family.AllowBuilding;
				tile->IsAllowBurrowing = family.AllowBurrowing;
				tile->IsAllowVeins = family.AllowVeins;
				tile->IsWaterTunnel = family.WaterTunnel;
				tile->AllowedTiberiumsRaw = family.AllowedTiberiumsRaw;
				tile->AllowedSmudgesRaw = family.AllowedSmudgesRaw;
				tile->ImageData = NULL;
				tile->IsFileLoaded = true;
				char file_path[512];
				_makepath(file_path, NULL, NULL, tile_name, Theaters[theater].Suffix);
				strncpy(tile->Filename, file_path, sizeof(tile->Filename)-2);
				tile->TileSetBaseID = family.First;
				tile->PreviewTiles.Clear();
			}
			DebugString("[LATGEN] %s: set %d \"%s\" tiles %d..%d, stock slopes %d..%d with ground tile %d\n", Theaters[theater].Name, setid, family.SetName,
				family.First, heapid - 1, ramp_first, ramp_first + family.Count - 1, family.PlainTile);
			setid++;
			continue;
		}
		if (family.PlainTile < 0 || family.BaseTile < 0) {
			DebugString("[LATGEN] %s: tile set %d or %d is not in the theatre; no set appended\n", family.Section, family.PlainSet, family.BaseSet);
			continue;
		}
		char section[64];
		sprintf(section, "TileSet%04d", family.PlainSet);
		family.Morphable = ini.Get_Bool(section, "Morphable", false);
		family.AllowTiberium = ini.Get_Bool(section, "AllowTiberium", false);
		family.AllowBuilding = ini.Get_Bool(section, "AllowBuilding", true);
		family.AllowBurrowing = ini.Get_Bool(section, "AllowBurrowing", true);
		family.AllowVeins = ini.Get_Bool(section, "AllowVeins", true);
		family.WaterTunnel = ini.Get_Bool(section, "WaterTunnel", false);
		{
			char list_buf[512];
			if (ini.Get_String(section, "AllowedTiberiums", "", list_buf, sizeof(list_buf)) > 0) {
				family.AllowedTiberiumsRaw = TileAllowlist::Normalize_List(list_buf);
			} else {
				family.AllowedTiberiumsRaw.clear();
			}
			if (ini.Get_String(section, "AllowedSmudges", "", list_buf, sizeof(list_buf)) > 0) {
				family.AllowedSmudgesRaw = TileAllowlist::Normalize_List(list_buf);
			} else {
				family.AllowedSmudgesRaw.clear();
			}
		}
		family.SetNumber = setid;
		family.First = heapid;
		add_set(heapid, LatGen::CASES);
		for (int k = 0; k < LatGen::CASES; k++) {
			char tile_name[32];
			char given_name[128];
			_snprintf(tile_name, sizeof(tile_name), "%.8s%02d", family.FileName, k + 1);
			tile_name[sizeof(tile_name) - 1] = '\0';
			sprintf(given_name, "%.28s %02d", family.SetName, k + 1);
			IsometricTileTypeClass * const tile = new IsometricTileTypeClass((IsometricTileType)heapid++, 3, 0, tile_name, false);
			tile->GivenName = given_name;
			tile->IsMorphable = family.Morphable;
			tile->IsAllowTiberium = family.AllowTiberium;
			tile->IsAllowBuilding = family.AllowBuilding;
			tile->IsAllowBurrowing = family.AllowBurrowing;
			tile->IsAllowVeins = family.AllowVeins;
			tile->IsWaterTunnel = family.WaterTunnel;
			tile->AllowedTiberiumsRaw = family.AllowedTiberiumsRaw;
			tile->AllowedSmudgesRaw = family.AllowedSmudgesRaw;
			tile->ImageData = NULL;
			tile->IsFileLoaded = true;
			char file_path[512];
			_makepath(file_path, NULL, NULL, tile_name, Theaters[theater].Suffix);
			strncpy(tile->Filename, file_path, sizeof(tile->Filename)-2);
			tile->TileSetBaseID = family.First;
			tile->PreviewTiles.Clear();
		}
		DebugString("[LATGEN] %s: set %d \"%s\" tiles %d..%d, new ground tile %d, meets tile %d, masks %s\n", Theaters[theater].Name, setid, family.SetName,
			family.First, heapid - 1, family.PlainTile, family.BaseTile, family.Ready ? "read" : "MISSING (every piece shows the plain ground)");
		setid++;
	}
	LatGen_Export_Editor_Files();
}


namespace
{
struct IsoMixStreamCache
{
	struct Entry
	{
		MFCD * Mix = nullptr;
		std::unique_ptr<CCFileClass> Stream;
	};
	std::vector<Entry> Entries;

	CCFileClass * Get_Or_Open(MFCD * mixfile)
	{
		if (mixfile == nullptr) {
			return(nullptr);
		}
		for (Entry const & entry : Entries) {
			if (entry.Mix == mixfile) {
				return(entry.Stream.get());
			}
		}
		auto opened = std::make_unique<CCFileClass>(mixfile->Filename);
		if (!opened->Open(FileClass::READ)) {
			opened.reset();
		} else if (!opened->Is_Resident()) {
			opened->Bias(0);
		}
		CCFileClass * raw = opened.get();
		Entries.push_back({mixfile, std::move(opened)});
		return(raw);
	}
};
}


static_assert(offsetof(IsoTileRecord, Height) == TileDigest::RECORD_HEIGHT && offsetof(IsoTileRecord, TileType) == TileDigest::RECORD_LAND
	&& offsetof(IsoTileRecord, RampType) == TileDigest::RECORD_RAMP, "tiledigest.h reads these bytes of the record");


/// <summary>
/// Folds the ground every tile file of the theater stands for into its digest (tiledigest.h).
/// The lettered alternates are left out: a cell's land type, height and ramp come from its tile's first picture.
/// </summary>
static unsigned int Fold_Tile_Ground(unsigned int digest)
{
	IsoMixStreamCache streams;
	std::vector<unsigned char> bytes;
	for (int index = 0; index < IsometricTileTypes.Count(); index++) {
		char filename[sizeof(IsometricTileTypeClass::Filename)];
		strcpy(filename, IsometricTileTypes[index]->Filename);

		bytes.clear();
		void * pointer = nullptr;
		MFCD * mixfile = nullptr;
		int start = 0;
		int length = 0;
		std::string const * loose = Find_Loose_Tile_Path(filename);
		if (loose != nullptr) {
			RawFileClass raw(loose->c_str());
			bytes.resize(std::max(raw.Size(), 0));
			raw.Read(bytes.data(), int(bytes.size()));
		} else if (filename[0] != '\0' && MFCD::Offset(filename, &pointer, &mixfile, &start, &length) && length > 0) {
			bytes.resize(length);
			CCFileClass * const stream = pointer == nullptr ? streams.Get_Or_Open(mixfile) : nullptr;
			if (pointer != nullptr) {
				memcpy(bytes.data(), pointer, length);
			} else if (stream != nullptr) {
				stream->Seek(start, SEEK_SET);
				stream->Read(bytes.data(), length);
			}
		}
		digest = TileDigest::Fold_Ground(digest, bytes.data(), bytes.size());
	}
	return(digest);
}


// The theater owns these copies. Draw_Shape accepts a missing shadow or slope depth shape.
static ShapeSet * Read_Tile_Shape(char const * name)
{
	CCFileClass file(name);
	int const size = file.Is_Available() ? file.Size() : 0;
	if (size <= 0) return(NULL);

	char * data = new char[size];
	if (file.Read(data, size) != size) {
		delete [] data;
		return(NULL);
	}
	return((ShapeSet *)data);
}


/// <summary>
/// Reads the tile control file for a theater.
/// This routine builds the isometric tile type heap from scratch: it loads the theater
/// palette, the cell shadow and slope depth shapes, and then creates a tile type for
/// every entry of every tile set named in the theater's INI file. Whatever theater was
/// loaded before is discarded first, so this is what a theater change goes through.
/// </summary>
/// <param name="theater">The theater to read the tile control file for.</param>
/// <param name="from_ccfile">Should the tile artwork be found as loose files and loaded on
/// demand, rather than pulled out of the mix files right away?</param>
void IsometricTileTypeClass::Read_Control_File(TheaterType theater, bool from_ccfile)
{
	int i;
	int j;
	int k;

	CCINIClass ini;
	IsometricTileTypeClass * tile = NULL;
	CDTimerClass<SystemTimerClass> callback_timer;
	int shadow_casters = 0;

	memset(ShadowCasterTiles, 0, sizeof(ShadowCasterTiles));

	if (theater != TileFileProbeTheater) {
		LooseTileFiles.clear();
		LooseTileScanDone = false;
		TileFileProbeTheater = theater;
	}
	Ensure_Loose_Tile_Lookup();

	if (CellShadowShapes) {
		delete [] ((char *)CellShadowShapes);
		CellShadowShapes = NULL;
	}
	CellShadowShapes = Read_Tile_Shape("C_SHADOW.SHP");

	if (TileInsertTypes.Count() != 0) {
		for (i = TileInsertTypes.Count() - 1; i >= 0; --i) {
			delete TileInsertTypes[i];
			TileInsertTypes.Delete_Index(i);
		}
	}

	for (i = 0; i < ARRAY_SIZE(SlopeZShapes); i++) {
		if (SlopeZShapes[i]) {
			delete [] ((char *)SlopeZShapes[i]);
			SlopeZShapes[i] = NULL;
		}
	}

	for (i = 0; i < ARRAY_SIZE(SlopeZShapes); i++) {
		char stem[16];
		char slopzname[32];
		sprintf(stem, "SLOP%02dZ", i + 1);
		_makepath(slopzname, NULL, NULL, stem, Theater_Art_Suffix(stem, theater));
		SlopeZShapes[i] = Read_Tile_Shape(slopzname);
	}

	while (IsometricTileTypes.Count() != 0) {
		delete IsometricTileTypes[0];
	}

	TheaterType const base = Theater_Traits(theater).Base;
	char palname[32];
	sprintf(palname, "ISO%s.PAL", Theaters[theater].Suffix);
	CCFileClass palette(palname);
	if (base != THEATER_NONE && !palette.Is_Available()) {
		sprintf(palname, "ISO%s.PAL", Theaters[base].Suffix);
		palette.Set_Name(palname);
	}
	auto read_palette = [](CCFileClass & file, PaletteClass & into) {
		file.Read(&into, sizeof(into));
		unsigned char * color = (unsigned char *)into;
		for (int index = 0; index < sizeof(PaletteClass); index++) {
			*color <<= 2;
			color++;
		}
	};
	if (palette.Is_Available()) {
		read_palette(palette, IsoTilePalette);
	}
	LoadCount++;
	IsBorrowingPalette = false;
	if (stricmp(palname, Theater_Traits(theater).ArtPalette) != 0) {
		CCFileClass borrowed(Theater_Traits(theater).ArtPalette);
		if (borrowed.Is_Available()) {
			read_palette(borrowed, BorrowedPalette);
			IsBorrowingPalette = true;
		}
	}
	IsometricTileTypeClass::Init_Drawers();

	char ininame[20];
	sprintf(ininame, "%s.INI", Theaters[theater].Root);
	CCFileClass inifile(ininame);
	ini.Load(inifile, false, false);

	int setid = 0;
	int heapid = 0;
	int tile_count = 0;

	IsometricTileType _RampStart = (IsometricTileType)ini.Get_Int("General", "RampBase", ISOTILE_INVALID);
	IsometricTileType _RampSmooth = (IsometricTileType)ini.Get_Int("General", "RampSmooth", ISOTILE_INVALID);
	IsometricTileType _MMRampBase = (IsometricTileType)ini.Get_Int("General", "MMRampBase", ISOTILE_INVALID);
	IsometricTileType _ClearTile = (IsometricTileType)ini.Get_Int("General", "ClearTile", ISOTILE_INVALID);
	IsometricTileType _RoughTile = (IsometricTileType)ini.Get_Int("General", "RoughTile", ISOTILE_INVALID);
	IsometricTileType _SandTile = (IsometricTileType)ini.Get_Int("General", "SandTile", ISOTILE_INVALID);
	IsometricTileType _GreenTile = (IsometricTileType)ini.Get_Int("General", "GreenTile", ISOTILE_INVALID);
	IsometricTileType _PaveTile = (IsometricTileType)ini.Get_Int("General", "PaveTile", ISOTILE_INVALID);
	IsometricTileType _MiscPaveTile = (IsometricTileType)ini.Get_Int("General", "MiscPaveTile", ISOTILE_INVALID);
	IsometricTileType _ClearToRoughLat = (IsometricTileType)ini.Get_Int("General", "ClearToRoughLat", ISOTILE_INVALID);
	IsometricTileType _ClearToSandLat = (IsometricTileType)ini.Get_Int("General", "ClearToSandLat", ISOTILE_INVALID);
	IsometricTileType _ClearToGreenLat = (IsometricTileType)ini.Get_Int("General", "ClearToGreenLat", ISOTILE_INVALID);
	IsometricTileType _ClearToPaveLat = (IsometricTileType)ini.Get_Int("General", "ClearToPaveLat", ISOTILE_INVALID);
	IsometricTileType _HeightBase = (IsometricTileType)ini.Get_Int("General", "HeightBase", ISOTILE_INVALID);
	IsometricTileType _BlackTile = (IsometricTileType)ini.Get_Int("General", "BlackTile", ISOTILE_INVALID);
	IsometricTileType _BridgeSet = (IsometricTileType)ini.Get_Int("General", "BridgeSet", ISOTILE_INVALID);
	IsometricTileType _TrainBridgeSet = (IsometricTileType)ini.Get_Int("General", "TrainBridgeSet", ISOTILE_INVALID);
	IsometricTileType _NarrowBridgeSet = (IsometricTileType)ini.Get_Int("General", "NarrowBridgeSet", ISOTILE_INVALID);
	IsometricTileType _CliffSet = (IsometricTileType)ini.Get_Int("General", "CliffSet", ISOTILE_INVALID);
	IsometricTileType _HalfCliffSet = (IsometricTileType)ini.Get_Int("General", "HalfCliffSet", ISOTILE_INVALID);
	IsometricTileType _HalfCliffRamps = (IsometricTileType)ini.Get_Int("General", "HalfCliffRamps", ISOTILE_INVALID);
	IsometricTileType _ShorePieces = (IsometricTileType)ini.Get_Int("General", "ShorePieces", ISOTILE_INVALID);
	IsometricTileType _WaterSet = (IsometricTileType)ini.Get_Int("General", "WaterSet", ISOTILE_INVALID);
	IsometricTileType _Ice1Set = (IsometricTileType)ini.Get_Int("General", "Ice1Set", ISOTILE_INVALID);
	IsometricTileType _Ice2Set = (IsometricTileType)ini.Get_Int("General", "Ice2Set", ISOTILE_INVALID);
	IsometricTileType _Ice3Set = (IsometricTileType)ini.Get_Int("General", "Ice3Set", ISOTILE_INVALID);
	IsometricTileType _IceShoreSet = (IsometricTileType)ini.Get_Int("General", "IceShoreSet", ISOTILE_INVALID);
	IsometricTileType _SlopeSetPieces = (IsometricTileType)ini.Get_Int("General", "SlopeSetPieces", ISOTILE_INVALID);
	IsometricTileType _SlopeSetPieces2 = (IsometricTileType)ini.Get_Int("General", "SlopeSetPieces2", ISOTILE_INVALID);
	IsometricTileType _MonorailSlopes = (IsometricTileType)ini.Get_Int("General", "MonorailSlopes", ISOTILE_INVALID);
	IsometricTileType _Tunnels = (IsometricTileType)ini.Get_Int("General", "Tunnels", ISOTILE_INVALID);
	IsometricTileType _TrackTunnels = (IsometricTileType)ini.Get_Int("General", "TrackTunnels", ISOTILE_INVALID);
	IsometricTileType _DirtTunnels = (IsometricTileType)ini.Get_Int("General", "DirtTunnels", ISOTILE_INVALID);
	IsometricTileType _DirtTrackTunnels = (IsometricTileType)ini.Get_Int("General", "DirtTrackTunnels", ISOTILE_INVALID);
	IsometricTileType _WaterfallEast = (IsometricTileType)ini.Get_Int("General", "WaterfallEast", ISOTILE_INVALID);
	IsometricTileType _WaterfallWest = (IsometricTileType)ini.Get_Int("General", "WaterfallWest", ISOTILE_INVALID);
	IsometricTileType _WaterfallNorth = (IsometricTileType)ini.Get_Int("General", "WaterfallNorth", ISOTILE_INVALID);
	IsometricTileType _WaterfallSouth = (IsometricTileType)ini.Get_Int("General", "WaterfallSouth", ISOTILE_INVALID);
	IsometricTileType _CliffRamps = (IsometricTileType)ini.Get_Int("General", "CliffRamps", ISOTILE_INVALID);
	IsometricTileType _PavedRoads = (IsometricTileType)ini.Get_Int("General", "PavedRoads", ISOTILE_INVALID);
	IsometricTileType _PavedRoadEnds = (IsometricTileType)ini.Get_Int("General", "PavedRoadEnds", ISOTILE_INVALID);
	IsometricTileType _Medians = (IsometricTileType)ini.Get_Int("General", "Medians", ISOTILE_INVALID);
	IsometricTileType _RoughGround = (IsometricTileType)ini.Get_Int("General", "RoughGround", ISOTILE_INVALID);
	IsometricTileType _DirtRoadJunction = (IsometricTileType)ini.Get_Int("General", "DirtRoadJunction", ISOTILE_INVALID);
	IsometricTileType _DirtRoadCurve = (IsometricTileType)ini.Get_Int("General", "DirtRoadCurve", ISOTILE_INVALID);
	IsometricTileType _DirtRoadStraight = (IsometricTileType)ini.Get_Int("General", "DirtRoadStraight", ISOTILE_INVALID);
	IsometricTileType _DestroyableCliffs = (IsometricTileType)ini.Get_Int("General", "DestroyableCliffs", ISOTILE_INVALID_CLIFF);
	IsometricTileType _WaterCaves = (IsometricTileType)ini.Get_Int("General", "WaterCaves", ISOTILE_INVALID);
	IsometricTileType _WaterCliffs = (IsometricTileType)ini.Get_Int("General", "WaterCliffs", ISOTILE_INVALID);
	IsometricTileType _PavedRoadSlopes = (IsometricTileType)ini.Get_Int("General", "PavedRoadSlopes", ISOTILE_INVALID);
	IsometricTileType _DirtRoadSlopes = (IsometricTileType)ini.Get_Int("General", "DirtRoadSlopes", ISOTILE_INVALID);
	IsometricTileType _Rocks = (IsometricTileType)ini.Get_Int("General", "Rocks", ISOTILE_INVALID);
	IsometricTileType _CrystalTile = (IsometricTileType)ini.Get_Int("General", "CrystalTile", ISOTILE_INVALID);
	IsometricTileType _ClearToCrystalLat = (IsometricTileType)ini.Get_Int("General", "ClearToCrystalLat", ISOTILE_INVALID);
	IsometricTileType _CrystalCliff = (IsometricTileType)ini.Get_Int("General", "CrystalCliff", ISOTILE_INVALID);
	IsometricTileType _DryShoreSet = (IsometricTileType)ini.Get_Int("General", "DryShoreSet", ISOTILE_INVALID);
	IsometricTileType _DryRiverSet = (IsometricTileType)ini.Get_Int("General", "DryRiverSet", ISOTILE_INVALID);
	IsometricTileType _SwampPatchSet = (IsometricTileType)ini.Get_Int("General", "SwampPatchSet", ISOTILE_INVALID);
	IsometricTileType _BeachPieceSet = (IsometricTileType)ini.Get_Int("General", "BeachPieceSet", ISOTILE_INVALID);
	IsometricTileType _MountainSet = (IsometricTileType)ini.Get_Int("General", "MountainSet", ISOTILE_INVALID);
	IsometricTileType _SwampTile = (IsometricTileType)ini.Get_Int("General", "SwampTile", ISOTILE_INVALID);
	IsometricTileType _WaterToSwampLat = (IsometricTileType)ini.Get_Int("General", "WaterToSwampLat", ISOTILE_INVALID);
	IsometricTileType _BlueMoldTile = (IsometricTileType)ini.Get_Int("General", "BlueMoldTile", ISOTILE_INVALID);
	IsometricTileType _ClearToBlueMoldLat = (IsometricTileType)ini.Get_Int("General", "ClearToBlueMoldLat", ISOTILE_INVALID);
	IsGenerateVeinholesInRMG = ini.Get_Bool("General", "IsGenerateVeinholesInRMG", RMGVeinhole::Default_For_Theater(theater));
	ArchBridgeShare = ini.Get_Int("General", "ArchBridgeShare", 0);
	SuspensionBridgeShare = ini.Get_Int("General", "SuspensionBridgeShare", 0);
	TreeFudge = ini.Get_Bool("General", "TreeFudge", true);
	TheaterDayLift.Set(static_cast<float>(ini.Get_Float("Look", "DayGain", 1.0)), static_cast<float>(ini.Get_Float("Look", "DayContrast", 1.0)));
	TheaterPlants.clear();
	for (int line = 0; line < ini.Entry_Count("GroundPlants"); line++) {
		std::string const text = ini.Get_String("GroundPlants", ini.Get_Entry("GroundPlants", line));
		GroundPlants::Picture picture;
		if (TheaterPlants.size() < static_cast<std::size_t>(GroundPlants::PICTURES) && GroundPlants::Parse(text, picture)) {
			TheaterPlants.push_back(picture);
		} else {
			DebugString("[PLANTS] ERROR %s: \"%s\" of [GroundPlants] is left out\n", Theaters[theater].Name, text.c_str());
		}
	}

	RampStart = ISOTILE_INVALID;
	RampSmooth = ISOTILE_INVALID;
	MMRampBase = ISOTILE_INVALID;
	ClearTile = ISOTILE_INVALID;
	RoughTile = ISOTILE_INVALID;
	SandTile = ISOTILE_INVALID;
	GreenTile = ISOTILE_INVALID;
	PaveTile = ISOTILE_INVALID;
	MiscPaveTile = ISOTILE_INVALID;
	ClearToRoughLat = ISOTILE_INVALID;
	ClearToSandLat = ISOTILE_INVALID;
	ClearToGreenLat = ISOTILE_INVALID;
	ClearToPaveLat = ISOTILE_INVALID;
	HeightBase = ISOTILE_INVALID;
	BlackTile = ISOTILE_INVALID;
	BridgeSet = ISOTILE_INVALID;
	TrainBridgeSet = ISOTILE_INVALID;
	NarrowBridgeSet = ISOTILE_INVALID;
	CliffSet = ISOTILE_INVALID;
	HalfCliffSet = ISOTILE_INVALID;
	HalfCliffRamps = ISOTILE_INVALID;
	HalfCliffSetCount = 0;
	HalfCliffRampsCount = 0;
	for (int & count : FurtherSetCounts) count = 0;
	TileAnims.clear();
	EmptyTileRuns.clear();
	ShorePieces = ISOTILE_INVALID;
	WaterSet = ISOTILE_INVALID;
	Ice1Set = ISOTILE_INVALID;
	Ice2Set = ISOTILE_INVALID;
	Ice3Set = ISOTILE_INVALID;
	IceShoreSet = ISOTILE_INVALID;
	SlopeSetPieces = ISOTILE_INVALID;
	SlopeSetPieces2 = ISOTILE_INVALID;
	MonorailSlopes = ISOTILE_INVALID;
	Tunnels = ISOTILE_INVALID;
	TrackTunnels = ISOTILE_INVALID;
	DirtTunnels = ISOTILE_INVALID;
	DirtTrackTunnels = ISOTILE_INVALID;
	WaterfallEast = ISOTILE_INVALID;
	WaterfallWest = ISOTILE_INVALID;
	WaterfallNorth = ISOTILE_INVALID;
	WaterfallSouth = ISOTILE_INVALID;
	CliffRamps = ISOTILE_INVALID;
	PavedRoads = ISOTILE_INVALID;
	PavedRoadEnds = ISOTILE_INVALID;
	Medians = ISOTILE_INVALID;
	RoughGround = ISOTILE_INVALID;
	DirtRoadJunction = ISOTILE_INVALID;
	DirtRoadCurve = ISOTILE_INVALID;
	DirtRoadStraight = ISOTILE_INVALID;
	DestroyableCliffs = ISOTILE_INVALID_CLIFF;
	WaterCaves = ISOTILE_INVALID;
	WaterCliffs = ISOTILE_INVALID;
	PavedRoadSlopes = ISOTILE_INVALID;
	DirtRoadSlopes = ISOTILE_INVALID;
	Rocks = ISOTILE_INVALID;
	CrystalTile = ISOTILE_INVALID;
	ClearToCrystalLat = ISOTILE_INVALID;
	CrystalCliff = ISOTILE_INVALID;
	DryShoreSet = ISOTILE_INVALID;
	DryRiverSet = ISOTILE_INVALID;
	SwampPatchSet = ISOTILE_INVALID;
	BeachPieceSet = ISOTILE_INVALID;
	MountainSet = ISOTILE_INVALID;
	SwampPatchCount = 0;
	BeachPieceCount = 0;
	MountainCount = 0;
	PeakChance = RMGPeaks::DEFAULT_CHANCE;
	PeakCascadesWeight = RMGPeaks::DEFAULT_CASCADES_WEIGHT;
	PeakOlympicsWeight = RMGPeaks::DEFAULT_OLYMPICS_WEIGHT;
	PeakGaribaldiWeight = RMGPeaks::DEFAULT_GARIBALDI_WEIGHT;
	int dry_shore_count = 0;
	int dry_river_count = 0;
	SwampTile = ISOTILE_INVALID;
	WaterToSwampLat = ISOTILE_INVALID;
	BlueMoldTile = ISOTILE_INVALID;
	ClearToBlueMoldLat = ISOTILE_INVALID;

	BridgeTopLeft1 = (IsometricTileType)ini.Get_Int("General", "BridgeTopLeft1", ISOTILE_INVALID);
	BridgeTopLeft2 = (IsometricTileType)ini.Get_Int("General", "BridgeTopLeft2", ISOTILE_INVALID);
	BridgeBottomRight1 = (IsometricTileType)ini.Get_Int("General", "BridgeBottomRight1", ISOTILE_INVALID);
	BridgeBottomRight2 = (IsometricTileType)ini.Get_Int("General", "BridgeBottomRight2", ISOTILE_INVALID);
	BridgeTopRight1 = (IsometricTileType)ini.Get_Int("General", "BridgeTopRight1", ISOTILE_INVALID);
	BridgeTopRight2 = (IsometricTileType)ini.Get_Int("General", "BridgeTopRight2", ISOTILE_INVALID);
	BridgeBottomLeft1 = (IsometricTileType)ini.Get_Int("General", "BridgeBottomLeft1", ISOTILE_INVALID);
	BridgeBottomLeft2 = (IsometricTileType)ini.Get_Int("General", "BridgeBottomLeft2", ISOTILE_INVALID);
	BridgeMiddle1 = (IsometricTileType)ini.Get_Int("General", "BridgeMiddle1", ISOTILE_INVALID);
	BridgeMiddle2 = (IsometricTileType)ini.Get_Int("General", "BridgeMiddle2", ISOTILE_INVALID);

	struct TileSetRange {
		int BaseID;
		int Count;
	};
	std::vector<TileSetRange> tile_set_lookup;
	callback_timer = 4;

	// Reads the section of set number setid and makes its tiles from heapid on. False when there is no such section.
	auto read_set = [&]() -> bool {
		if (callback_timer == 0) {
			Call_Back();
			callback_timer = 4;
		}

		char section[64];
		sprintf(section, "TileSet%04d", setid);
		int tiles_in_set = ini.Get_Int(section, "TilesInSet", -1);
		if (tiles_in_set == -1) {
			return(false);
		}
		if (tiles_in_set < 0) {
			DebugString("Tile set section %s has invalid TilesInSet value %d; ending the contiguous tile-set load.\n",
				section, tiles_in_set);
			return(false);
		}

		int const current_set_base_id = heapid;
		tile_set_lookup.push_back({ current_set_base_id, tiles_in_set });

		if (setid == _RampStart) RampStart = (IsometricTileType)heapid;
		if (setid == _RampSmooth) RampSmooth = (IsometricTileType)heapid;
		if (setid == _MMRampBase) MMRampBase = (IsometricTileType)heapid;
		if (setid == _ClearTile) ClearTile = (IsometricTileType)heapid;
		if (setid == _RoughTile) RoughTile = (IsometricTileType)heapid;
		if (setid == _SandTile) SandTile = (IsometricTileType)heapid;
		if (setid == _GreenTile) GreenTile = (IsometricTileType)heapid;
		if (setid == _PaveTile) PaveTile = (IsometricTileType)heapid;
		if (setid == _MiscPaveTile) MiscPaveTile = (IsometricTileType)heapid;
		if (setid == _ClearToRoughLat) ClearToRoughLat = (IsometricTileType)heapid;
		if (setid == _ClearToSandLat) ClearToSandLat = (IsometricTileType)heapid;
		if (setid == _ClearToGreenLat) ClearToGreenLat = (IsometricTileType)heapid;
		if (setid == _ClearToPaveLat) ClearToPaveLat = (IsometricTileType)heapid;
		if (setid == _HeightBase) HeightBase = (IsometricTileType)heapid;
		if (setid == _BlackTile) BlackTile = (IsometricTileType)heapid;
		if (setid == _BridgeSet) BridgeSet = (IsometricTileType)heapid;
		if (setid == _TrainBridgeSet) TrainBridgeSet = (IsometricTileType)heapid;
		if (setid == _NarrowBridgeSet && tiles_in_set == NarrowHigh::SET_COUNT) NarrowBridgeSet = (IsometricTileType)heapid;
		if (setid == _CliffSet) CliffSet = (IsometricTileType)heapid;
		if (setid == _HalfCliffSet) {
			HalfCliffSet = (IsometricTileType)heapid;
			HalfCliffSetCount = HalfCliff::Loaded_Count(tiles_in_set, HalfCliff::CLIFF_TILES);
		}
		if (setid == _HalfCliffRamps) {
			HalfCliffRamps = (IsometricTileType)heapid;
			HalfCliffRampsCount = HalfCliff::Loaded_Count(tiles_in_set, HalfCliff::FIXED_END - HalfCliff::RAMP_FIRST_TILE);
		}
		if (setid == _ShorePieces) ShorePieces = (IsometricTileType)heapid;
		if (setid == _WaterSet) WaterSet = (IsometricTileType)heapid;
		if (setid == _Ice1Set) Ice1Set = (IsometricTileType)heapid;
		if (setid == _Ice2Set) Ice2Set = (IsometricTileType)heapid;
		if (setid == _Ice3Set) Ice3Set = (IsometricTileType)heapid;
		if (setid == _IceShoreSet) IceShoreSet = (IsometricTileType)heapid;
		if (setid == _SlopeSetPieces) SlopeSetPieces = (IsometricTileType)heapid;
		if (setid == _SlopeSetPieces2) SlopeSetPieces2 = (IsometricTileType)heapid;
		if (setid == _MonorailSlopes) MonorailSlopes = (IsometricTileType)heapid;
		if (setid == _DirtTunnels) DirtTunnels = (IsometricTileType)heapid;
		if (setid == _DirtTrackTunnels) DirtTrackTunnels = (IsometricTileType)heapid;
		if (setid == _Tunnels) Tunnels = (IsometricTileType)heapid;
		if (setid == _TrackTunnels) TrackTunnels = (IsometricTileType)heapid;
		if (setid == _WaterfallEast) WaterfallEast = (IsometricTileType)heapid;
		if (setid == _WaterfallWest) WaterfallWest = (IsometricTileType)heapid;
		if (setid == _WaterfallNorth) WaterfallNorth = (IsometricTileType)heapid;
		if (setid == _WaterfallSouth) WaterfallSouth = (IsometricTileType)heapid;
		if (setid == _CliffRamps) CliffRamps = (IsometricTileType)heapid;
		if (setid == _PavedRoads) PavedRoads = (IsometricTileType)heapid;
		if (setid == _PavedRoadEnds) PavedRoadEnds = (IsometricTileType)heapid;
		if (setid == _Medians) Medians = (IsometricTileType)heapid;
		if (setid == _RoughGround) RoughGround = (IsometricTileType)heapid;
		if (setid == _DirtRoadJunction) DirtRoadJunction = (IsometricTileType)heapid;
		if (setid == _DirtRoadCurve) DirtRoadCurve = (IsometricTileType)heapid;
		if (setid == _DirtRoadStraight) DirtRoadStraight = (IsometricTileType)heapid;
		if (setid == _DestroyableCliffs) DestroyableCliffs = (IsometricTileType)heapid;
		if (setid == _WaterCliffs) WaterCliffs = (IsometricTileType)heapid;
		if (setid == _WaterCaves) WaterCaves = (IsometricTileType)heapid;
		if (setid == _PavedRoadSlopes) PavedRoadSlopes = (IsometricTileType)heapid;
		if (setid == _DirtRoadSlopes) DirtRoadSlopes = (IsometricTileType)heapid;
		if (setid == _Rocks) Rocks = (IsometricTileType)heapid;
		if (setid == _CrystalTile) CrystalTile = (IsometricTileType)heapid;
		if (setid == _ClearToCrystalLat) ClearToCrystalLat = (IsometricTileType)heapid;
		if (setid == _CrystalCliff) CrystalCliff = (IsometricTileType)heapid;
		if (setid == _DryShoreSet) {
			DryShoreSet = (IsometricTileType)heapid;
			dry_shore_count = tiles_in_set;
		}
		if (setid == _DryRiverSet) {
			DryRiverSet = (IsometricTileType)heapid;
			dry_river_count = tiles_in_set;
		}
		if (setid == _SwampPatchSet) {
			SwampPatchSet = (IsometricTileType)heapid;
			SwampPatchCount = tiles_in_set;
		}
		if (setid == _BeachPieceSet) {
			BeachPieceSet = (IsometricTileType)heapid;
			BeachPieceCount = tiles_in_set;
		}
		if (setid == _MountainSet) {
			MountainSet = (IsometricTileType)heapid;
			MountainCount = tiles_in_set;
		}
		if (setid == _SwampTile) SwampTile = (IsometricTileType)heapid;
		if (setid == _WaterToSwampLat) WaterToSwampLat = (IsometricTileType)heapid;
		if (setid == _BlueMoldTile) BlueMoldTile = (IsometricTileType)heapid;
		if (setid == _ClearToBlueMoldLat) ClearToBlueMoldLat = (IsometricTileType)heapid;

		int last_tiles_in_set = ini.Get_Int(section, "LastTilesInSet", -1);
		if (last_tiles_in_set == -1 || last_tiles_in_set == tiles_in_set) {
			tile_count += tiles_in_set;
		} else {
			TileInsertType * insert = new TileInsertType;
			insert->Count = tile_count + last_tiles_in_set;
			insert->Offset = tiles_in_set - last_tiles_in_set;
			TileInsertTypes.Add(insert);
			tile_count += last_tiles_in_set;
		}

		char set_name[64];
		char file_name[64];
		ini.Get_String(section, "SetName", "No Name", set_name, sizeof(set_name));
		ini.Get_String(section, "FileName", "TILE", file_name, sizeof(file_name));
		IsometricTileType _MarbleMadness = (IsometricTileType)ini.Get_Int(section, "MarbleMadness", ISOTILE_NONE);
		IsometricTileType _NonMarbleMadness = (IsometricTileType)ini.Get_Int(section, "NonMarbleMadness", ISOTILE_NONE);
		bool _Morphable = ini.Get_Bool(section, "Morphable", false);
		bool _AllowToPlace = ini.Get_Bool(section, "AllowToPlace", true);
		bool _AllowBurrowing = ini.Get_Bool(section, "AllowBurrowing", true);
		bool _AllowTiberium = ini.Get_Bool(section, "AllowTiberium", false);
		bool _AllowBuilding = ini.Get_Bool(section, "AllowBuilding", true);
		bool _AllowVeins = ini.Get_Bool(section, "AllowVeins", true);
		bool _WaterTunnel = ini.Get_Bool(section, "WaterTunnel", false);
		std::string _AllowedTiberiumsRaw;
		std::string _AllowedSmudgesRaw;
		{
			char list_buf[512];
			if (ini.Get_String(section, "AllowedTiberiums", "", list_buf, sizeof(list_buf)) > 0) {
				_AllowedTiberiumsRaw = TileAllowlist::Normalize_List(list_buf);
			}
			if (ini.Get_String(section, "AllowedSmudges", "", list_buf, sizeof(list_buf)) > 0) {
				_AllowedSmudgesRaw = TileAllowlist::Normalize_List(list_buf);
			}
		}
		// The sets the random map generator is told of by name are for it alone, so they stay loaded unless they say otherwise.
		bool const is_generators = setid == _DryShoreSet || setid == _DryRiverSet || setid == _SwampPatchSet || setid == _BeachPieceSet || setid == _MountainSet
			|| setid == _MonorailSlopes || setid == _TrainBridgeSet || setid == _NarrowBridgeSet
			|| setid == HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_STONE_RAIL_TUNNELS].Set
			|| setid == HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_LIT_RAIL_TUNNELS].Set;
		bool _RequiredForRMG = ini.Get_Bool(section, "RequiredForRMG", is_generators);
		IsometricTileType _ToSnowTheater = (IsometricTileType)ini.Get_Int(section, "ToSnowTheater", ISOTILE_INVALID);
		IsometricTileType _ToTemperateTheater = (IsometricTileType)ini.Get_Int(section, "ToTemperateTheater", ISOTILE_INVALID);

		bool is_shadow_caster = ini.Get_Bool(section, "ShadowCaster", false);
		if (is_shadow_caster) {
			if (shadow_casters < (int)ARRAY_SIZE(ShadowCasterTiles)) {
				ShadowCasterTiles[shadow_casters++] = (IsometricTileType)heapid;
			} else {
				DebugString("Tile set section %s is marked ShadowCaster past the %d sets the game keeps; its shadow shapes are not used.\n",
					section, (int)ARRAY_SIZE(ShadowCasterTiles));
			}
		}
		int shadow_tiles = 0;
		if (is_shadow_caster) {
			shadow_tiles = ini.Get_Int(section, "ShadowTiles", shadow_tiles);
		}

		char const * anim_section = set_name;
		if (!ini.Is_Present(anim_section)
			&& (_stricmp(set_name, "Tunnels") == 0 || _stricmp(set_name, "Tunnels Floor") == 0)
			&& ini.Is_Present("Tunnel Floor")) {
			anim_section = "Tunnel Floor";
		}
		bool has_section = ini.Is_Present(anim_section);

		for (i = 0; i < tiles_in_set; i++) {
			int tile_count = 0;

			IsometricTileTypeClass * head_tile = NULL;
			IsometricTileTypeClass * tail_tile = NULL;

			IsoTileSet * mixfile_set = NULL;
			bool found_image = false;
			char const * art_suffix = Theaters[theater].Suffix;

			do {
				char letter_suffix[2];
				char suffix[12];
				char tile_name[128];
				char given_name[128];

				if (tile_count != 0) {
					letter_suffix[0] = tile_count + 'a' - 1;
					letter_suffix[1] = 0;
				} else {
					letter_suffix[0] = 0;
				}

				sprintf(suffix, "%02d", i + 1);
				strcat(suffix, letter_suffix);
				strcpy(tile_name, file_name);
				strcat(tile_name, suffix);
				sprintf(given_name, "%.28s %02d", set_name, i + 1);

				int uninitialized_value = 0x00000003;

				if (tile_count == 0) {
					tile = new IsometricTileTypeClass((IsometricTileType)heapid++, uninitialized_value, 0, tile_name, false);

					tile->GivenName = given_name;
					tile->MarbleMadness = _MarbleMadness;
					tile->NonMarbleMadness = _NonMarbleMadness;
					tile->IsMorphable = _Morphable;
					tile->IsAllowToPlace = _AllowToPlace;
					tile->IsAllowBurrowing = _AllowBurrowing;
					tile->IsAllowTiberium = _AllowTiberium;
					tile->IsAllowBuilding = _AllowBuilding;
					tile->IsAllowVeins = _AllowVeins;
					tile->IsWaterTunnel = _WaterTunnel;
					tile->AllowedTiberiumsRaw = _AllowedTiberiumsRaw;
					tile->AllowedSmudgesRaw = _AllowedSmudgesRaw;
					tile->IsRequiredForRMG = _RequiredForRMG;
					tile->ImageData = NULL;
					tile->ToSnowTheater = _ToSnowTheater;
					tile->ToTemperateTheater = _ToTemperateTheater;
					if (is_shadow_caster && shadow_tiles) {
						tile->IsShadowCaster = is_shadow_caster;
					}
					if (from_ccfile) {
						tile->IsFileLoaded = true;
					}
					tile->TileSetBaseID = current_set_base_id;
					tile->PreviewTiles.Clear();
					if (has_section) {

						char entry[32];
						sprintf(entry, "Tile%02dAnim", i + 1);

						char anim_name[128];
						if (ini.Get_String(anim_section, entry, (const char *)"", anim_name, sizeof(anim_name))) {

							AnimTypeClass * animtype = Find_Tile_Anim(anim_name);
							if (animtype != NULL) {
								TileAnims.push_back({tile, anim_name});
								tile->Anim = (AnimType)animtype->Fetch_Heap_ID();
								sprintf(entry, "Tile%02dXOffset", i + 1);
								tile->Offset.X = ini.Get_Int(anim_section, entry, tile->Offset.X);
								sprintf(entry, "Tile%02dYOffset", i + 1);
								tile->Offset.Y = ini.Get_Int(anim_section, entry, tile->Offset.Y);
								sprintf(entry, "Tile%02dAttachesTo", i + 1);
								tile->AttachesTo = ini.Get_Int(anim_section, entry, tile->AttachesTo);
								sprintf(entry, "Tile%02dZAdjust", i + 1);
								tile->ZAdjust = ini.Get_Int(anim_section, entry, tile->ZAdjust);
							}
						}
					}
					head_tile = tile;
					tail_tile = tile;
				}

				char file_path[512];
				_makepath(file_path, NULL, NULL, tile_name, art_suffix);
				if (tile_count == 0 && base != THEATER_NONE && !Tile_File_Available(file_path)) {
					// The whole tile is the base theater's then: its lettered alternates are never mixed with this one's.
					char base_path[512];
					_makepath(base_path, NULL, NULL, tile_name, Theaters[base].Suffix);
					if (Tile_File_Available(base_path)) {
						art_suffix = Theaters[base].Suffix;
						strcpy(file_path, base_path);
					}
				}

				mixfile_set = NULL;
				found_image = false;

				if (from_ccfile) {
					found_image = Tile_File_Available(file_path);
					if (found_image && tile_count == 0) {
						strncpy(tile->Filename, file_path, sizeof(tile->Filename)-2);
					}
				} else {
					mixfile_set = (IsoTileSet *)MFCD::Retrieve(file_path);
					if (mixfile_set) {
						found_image = true;
					}
				}
				if (!found_image && _NonMarbleMadness) {
					_makepath(file_path, NULL, NULL, tile_name, Theater_Traits(theater).MarbleSuffix);
					if (from_ccfile) {
						found_image = Tile_File_Available(file_path);
						if (found_image && tile_count == 0) {
							strncpy(tile->Filename, file_path, sizeof(tile->Filename)-2);
						}
					} else {
						mixfile_set = (IsoTileSet *)MFCD::Retrieve(file_path);
						if (mixfile_set) {
							found_image = true;
						}
					}
				}

				if (tile_count != 0) {
					if (!mixfile_set && !found_image) {
						break;
					}
					tile = new IsometricTileTypeClass((IsometricTileType)(heapid - 1), uninitialized_value, 0, tile_name, true);

					tile->GivenName = given_name;
					tile->MarbleMadness = _MarbleMadness;
					tile->NonMarbleMadness = _NonMarbleMadness;
					tile->IsMorphable = _Morphable;
					tile->IsAllowToPlace = _AllowToPlace;
					tile->IsAllowBurrowing = _AllowBurrowing;
					tile->IsAllowTiberium = _AllowTiberium;
					tile->IsAllowBuilding = _AllowBuilding;
					tile->IsAllowVeins = _AllowVeins;
					tile->IsWaterTunnel = _WaterTunnel;
					tile->AllowedTiberiumsRaw = _AllowedTiberiumsRaw;
					tile->AllowedSmudgesRaw = _AllowedSmudgesRaw;
					tile->IsRequiredForRMG = _RequiredForRMG;
					if (from_ccfile) {
						tile->IsFileLoaded = true;
						strncpy(tile->Filename, file_path, sizeof(tile->Filename)-2);
					}
					if (is_shadow_caster && shadow_tiles) {
						tile->IsShadowCaster = is_shadow_caster;
					}
					tile->TileSetBaseID = current_set_base_id;
					tail_tile->NextTileTypeInSet = tile;
					tile->PreviewTiles.Clear();
					tail_tile = tile;
				}

				if (tile_count == 0 || mixfile_set) {
					tile->ImageData = mixfile_set;
				}

				if (mixfile_set != NULL) {
					tile->Width = (unsigned char)mixfile_set->MapWidth;
					tile->Height = (unsigned char)mixfile_set->MapHeight;
					tile->Build_Preview_Tiles();
				} else {
					if (tile_count == 0) {
						tile->Width = 0;
						tile->Height = 0;
					}
				}
				tile_count++;
			} while (mixfile_set != NULL || found_image);

			if (tile_count > 1) {
				IsometricTileTypeClass * tile = head_tile;
				for (char t = tile_count; t > 1; t--) {
					tile->NumTileTypesInSet = t;
					tile = tile->NextTileTypeInSet;
				}
			}
		}
		setid++;
		return(true);
	};
	while (read_set()) {
	}

	if (DryShoreSet != ISOTILE_INVALID || DryRiverSet != ISOTILE_INVALID) {
		RMGCoast::TileSet const banks = {(int)DryShoreSet, dry_shore_count};
		RMGCoast::TileSet const bed = {(int)DryRiverSet, dry_river_count};
		if (!RMGCoast::Is_Dry_Pair({(int)ShorePieces, SHORE_PIECES_COUNT}, {(int)WaterSet, WATER_COUNT}, banks, bed)) {
			DebugString("[COAST] ERROR %s: DryShoreSet (first tile %d, %d tiles) and DryRiverSet (first tile %d, %d tiles) cannot stand in for ShorePieces (%d tiles) and WaterSet (%d tiles); no river runs dry\n",
				Theaters[theater].Name, banks.First, banks.Count, bed.First, bed.Count, SHORE_PIECES_COUNT, WATER_COUNT);
			DryShoreSet = ISOTILE_INVALID;
			DryRiverSet = ISOTILE_INVALID;
		}
	}
	if (DryShoreSet != ISOTILE_INVALID || SwampPatchCount > 0 || BeachPieceCount > 0 || MountainCount > 0) {
		DebugString("[COAST] %s: dry banks at tile %d, dry bed at %d, swamp patches at %d (%d), beach pieces at %d (%d), mountains at %d (%d)\n",
			Theaters[theater].Name, (int)DryShoreSet, (int)DryRiverSet, (int)SwampPatchSet, SwampPatchCount, (int)BeachPieceSet, BeachPieceCount, (int)MountainSet, MountainCount);
	}
	GasVents::Read_Theater(ini);
	RailTraffic::Read_Theater(ini);
	PeakChance = std::clamp(ini.Get_Int("Mountains", "PeakChance", RMGPeaks::DEFAULT_CHANCE), 0, 100);
	PeakCascadesWeight = std::max(ini.Get_Int("Mountains", "PeakCascadesWeight", RMGPeaks::DEFAULT_CASCADES_WEIGHT), 0);
	PeakOlympicsWeight = std::max(ini.Get_Int("Mountains", "PeakOlympicsWeight", RMGPeaks::DEFAULT_OLYMPICS_WEIGHT), 0);
	PeakGaribaldiWeight = std::max(ini.Get_Int("Mountains", "PeakGaribaldiWeight", RMGPeaks::DEFAULT_GARIBALDI_WEIGHT), 0);
	RMG_Read_Mountains(ini, Theaters[theater].Name);
	Ambience::Read_Theater(ini, Theaters[theater].Name);
	RMG_Read_Undergrowth(ini, Theaters[theater].Name);
	RMG_Read_Roadside(ini, Theaters[theater].Name);
	SpriteFx_Read_Motion(ini, Theaters[theater].Name);
	RMG_Read_Town(ini, Theaters[theater].Name);
	RMG_Read_Farms(ini, Theaters[theater].Name);
	RMG_Read_Harbors(ini, Theaters[theater].Name);
	RMG_Read_Airports(ini, Theaters[theater].Name);

	Append_Generated_Sets(theater, ini, from_ccfile, setid, heapid, [&](int base, int count) {
		tile_set_lookup.push_back({ base, count });
	}, [&](int set) {
		return((set >= 0 && static_cast<std::size_t>(set) < tile_set_lookup.size() && tile_set_lookup[set].Count > 0) ? tile_set_lookup[set].BaseID : -1);
	});

	/*
	 * Half cliffs and narrow bridges use fixed tile numbers (halfcliff.h) whatever the theatre and LATGEN.INI hold before
	 * them. The numbers between are empty sets and tiles without an image.
	 */
	struct FixedSet {
		char const * Key;
		IsometricTileType Wanted;
		IsometricTileType * Role;
		int FirstTile;
		int Room;
	};
	static_assert(HalfCliff::FURTHER_SETS[0].FirstTile == HalfCliff::FIXED_END + NarrowHigh::SET_COUNT);
	FixedSet const fixed_sets[] = {
		{ "HalfCliffSet", _HalfCliffSet, &HalfCliffSet, HalfCliff::CLIFF_FIRST_TILE, HalfCliff::CLIFF_TILES },
		{ "HalfCliffRamps", _HalfCliffRamps, &HalfCliffRamps, HalfCliff::RAMP_FIRST_TILE, HalfCliff::FIXED_END - HalfCliff::RAMP_FIRST_TILE },
		{ "NarrowBridgeSet", _NarrowBridgeSet, &NarrowBridgeSet, HalfCliff::FIXED_END, NarrowHigh::SET_COUNT },
	};
	auto read_placed_set = [&](char const * key, HalfCliff::Placement const & place) -> bool {
		if (place.EmptyTiles > 0) {
			int const first = heapid;
			EmptyTileRuns.push_back({ first, place.EmptyTiles });
			for (int n = 0; n < place.EmptyTiles; n++) {
				IsometricTileTypeClass * const empty = new IsometricTileTypeClass((IsometricTileType)heapid++, 3, 0, "HCNONE", false);
				empty->IsAllowToPlace = false;
				empty->IsFileLoaded = true;
				empty->TileSetBaseID = first;
				empty->PreviewTiles.Clear();
			}
		}
		for (int n = 0; n < place.EmptySets; n++) {
			tile_set_lookup.push_back({ heapid, 0 });
			setid++;
		}
		int const first = heapid;
		int const set_number = setid;
		if (!read_set()) {
			return(false);
		}
		int missing = 0;
		for (int n = first; n < heapid; n++) {
			if (from_ccfile && IsometricTileTypes[n]->Filename[0] == '\0') {
				missing++;
			}
		}
		DebugString("[HALFCLIFF] %s: %s set %d tiles %d..%d, after %d empty sets and %d empty tiles\n",
			Theaters[theater].Name, key, set_number, first, heapid - 1, place.EmptySets, place.EmptyTiles);
		// These theaters populate only the authored variants in the reserved 80-slot sets.
		bool const sparse = (theater == THEATER_TOKYO || theater == THEATER_PACIFICNW || theater == THEATER_BADLANDS) && heapid - first == 80
			&& ((set_number == HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_BREAKABLE_SLOPES].Set && missing == 80 - 24)
				|| (set_number == HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SLOPE_FLANKS].Set && missing == 80 - 12));
		if (missing > 0 && !sparse) {
			DebugString("[HALFCLIFF] ERROR %s: %d of the %d tile files of set %d are missing; those pieces have no image and no land type\n",
				Theaters[theater].Name, missing, heapid - first, set_number);
		}
		return(true);
	};
	for (FixedSet const & fixed : fixed_sets) {
		if (fixed.Wanted == ISOTILE_INVALID) {
			continue;
		}
		if (*fixed.Role != ISOTILE_INVALID) {
			if (fixed.Role == &NarrowBridgeSet) continue;
			DebugString("[HALFCLIFF] %s%s: %s=%d was read in the theatre's own run of sets, first tile %d; maps expect it at %d\n",
				int(*fixed.Role) != fixed.FirstTile ? "ERROR " : "", Theaters[theater].Name, fixed.Key, int(fixed.Wanted), int(*fixed.Role), fixed.FirstTile);
			continue;
		}
		char section[64];
		sprintf(section, "TileSet%04d", int(fixed.Wanted));
		int const tiles_in_set = ini.Get_Int(section, "TilesInSet", -1);
		HalfCliff::Placement const place = HalfCliff::Place(setid, heapid, int(fixed.Wanted), fixed.FirstTile, tiles_in_set, fixed.Room);
		if (place.Result != HalfCliff::Fit::OK) {
			DebugString("[HALFCLIFF] ERROR %s: %s=%d not loaded: %s (theatre holds %d sets and %d tiles, [%s] TilesInSet=%d, fixed first tile %d)\n",
				Theaters[theater].Name, fixed.Key, int(fixed.Wanted), HalfCliff::Fit_Text(place.Result), setid, heapid, section, tiles_in_set, fixed.FirstTile);
			continue;
		}
		read_placed_set(fixed.Key, place);
	}

	/*
	 * The sets behind them, in the theatres whose control file has their sections. One that is missing or does not fit
	 * keeps its numbers empty, so the others stay where maps expect them. The roads and footpaths come together.
	 */
	{
		char section[64];
		bool present[HalfCliff::FURTHER_COUNT];
		bool has_roads = false;
		for (int n = 0; n < HalfCliff::FURTHER_COUNT; n++) {
			sprintf(section, "TileSet%04d", HalfCliff::FURTHER_SETS[n].Set);
			present[n] = ini.Is_Present(section) && setid <= HalfCliff::FURTHER_SETS[n].Set;
			has_roads = has_roads || (present[n] && n <= HalfCliff::FURTHER_FOOTPATHS);
		}
		for (int n = 0; n < HalfCliff::FURTHER_COUNT; n++) {
			HalfCliff::FurtherSet const & further = HalfCliff::FURTHER_SETS[n];
			sprintf(section, "TileSet%04d", further.Set);
			if (!present[n]) {
				if (has_roads && n <= HalfCliff::FURTHER_FOOTPATHS) {
					DebugString("[HALFCLIFF] ERROR %s: there is no [%s], tiles %d..%d stay empty\n", Theaters[theater].Name, section, further.FirstTile, further.FirstTile + further.Room - 1);
				}
				continue;
			}
			int const tiles_in_set = ini.Get_Int(section, "TilesInSet", 0);
			HalfCliff::Placement const place = HalfCliff::Place_Further(setid, heapid, further, tiles_in_set);
			if (place.Result != HalfCliff::Fit::OK) {
				DebugString("[HALFCLIFF] ERROR %s: [%s] not loaded: %s (theatre holds %d sets and %d tiles, TilesInSet=%d, fixed first tile %d, room for %d)\n",
					Theaters[theater].Name, section, HalfCliff::Fit_Text(place.Result), setid, heapid, tiles_in_set, further.FirstTile, further.Room);
				continue;
			}
			if (read_placed_set("further", place)) {
				FurtherSetCounts[n] = tiles_in_set;
			}
		}
		// Nothing surfaces on a mouth, a fall or a slope that could not on the shore or the cliff before, and falls and slopes cast the shadow of their cliff.
		for (int set = 0; set < HalfCliff::FURTHER_COUNT; set++) {
			if (set != HalfCliff::FURTHER_CREEKS && !HalfCliff::Is_Full_Slope(set) && !HalfCliff::Is_Half_Slope(set) && set != HalfCliff::FURTHER_SLOPE_FLANKS) continue;
			for (int piece = 0; piece < FurtherSetCounts[set]; piece++) {
				IsometricTileType const tile = IsometricTileType(HalfCliff::FURTHER_SETS[set].FirstTile + piece);
				IsometricTileType const original = Plain_Twin(tile);
				if (original != tile) {
					IsometricTileTypes[tile]->IsAllowBurrowing = IsometricTileTypes[original]->IsAllowBurrowing;
					IsometricTileTypes[tile]->IsShadowCaster = IsometricTileTypes[original]->IsShadowCaster;
				}
			}
		}
	}

	RockRise_Read(ini, Theaters[theater].Name);
	TreeLift_Read(ini, Theaters[theater].Name);

	/*
	 * What two machines must share to play this theatre together: the control file, where the half cliff sets
	 * landed, and the bytes of their tile files with every lettered alternate (halfcliff.h).
	 */
	{
		unsigned int digest = HalfCliff::Fold_Number(HalfCliff::DIGEST_SEED, (unsigned int)ini.Get_Fresh_Unique_ID());
		int files = 0;
		int absent = 0;
		std::vector<unsigned char> bytes;
		for (FixedSet const & fixed : fixed_sets) {
			digest = HalfCliff::Fold_Number(digest, (unsigned int)int(*fixed.Role));
			if (*fixed.Role == ISOTILE_INVALID) {
				continue;
			}
			char section[64];
			sprintf(section, "TileSet%04d", int(fixed.Wanted));
			char stem[64];
			ini.Get_String(section, "FileName", "TILE", stem, sizeof(stem));
			int const count = ini.Get_Int(section, "TilesInSet", 0);
			for (int n = 0; n < count; n++) {
				for (int letter = 0; letter <= 26; letter++) {
					char tile_name[128];
					if (letter == 0) {
						sprintf(tile_name, "%s%02d", stem, n + 1);
					} else {
						sprintf(tile_name, "%s%02d%c", stem, n + 1, 'a' + letter - 1);
					}
					char file_path[512];
					_makepath(file_path, NULL, NULL, tile_name, Theaters[theater].Suffix);
					std::string const * loose = Find_Loose_Tile_Path(file_path);
					if (loose != nullptr) {
						RawFileClass raw(loose->c_str());
						long const size = raw.Size();
						bytes.resize(size > 0 ? (std::size_t)size : 0);
						if (size > 0) {
							raw.Read(bytes.data(), size);
						}
					} else {
						CCFileClass file(file_path);
						if (!file.Is_Available()) {
							if (letter == 0) {
								digest = HalfCliff::Fold_Number(digest, HalfCliff::DIGEST_NO_FILE);
								absent++;
							}
							break;
						}
						long const size = file.Size();
						bytes.resize(size > 0 ? (std::size_t)size : 0);
						if (size > 0) {
							file.Read(bytes.data(), size);
						}
					}
					digest = HalfCliff::Fold_File(digest, bytes.data(), bytes.size());
					files++;
				}
			}
		}
		if (Theater_Traits(theater).IsTileDigest) {
			digest = Fold_Tile_Ground(digest);
		}
		TheaterDigest = digest;
		DebugString("[HALFCLIFF] %s: theatre digest %08X (control file, %d half cliff tile files, %d absent)\n", Theaters[theater].Name, digest, files, absent);
	}

	for (j = 0; j < IsometricTileTypes.Count(); ++j) {
		IsometricTileTypeClass * isotype = IsometricTileTypes[j];
		int offset = isotype->HeapID - isotype->TileSetBaseID;
		auto remap = [&](IsometricTileType & reference, char const * field) {
			if (reference == ISOTILE_NONE) {
				return;
			}

			int const referenced_set = static_cast<int>(reference);
			bool valid = referenced_set >= 0
				&& static_cast<std::size_t>(referenced_set) < tile_set_lookup.size();
			if (valid) {
				TileSetRange const & range = tile_set_lookup[referenced_set];
				valid = range.BaseID >= 0 && range.Count >= 0
					&& offset >= 0 && offset < range.Count
					&& range.BaseID <= std::numeric_limits<int>::max() - offset;
				if (valid) {
					reference = static_cast<IsometricTileType>(range.BaseID + offset);
				}
			}
			if (!valid) {
				DebugString("Tile type %d has invalid %s reference %d at offset %d; using ISOTILE_NONE.\n",
					static_cast<int>(isotype->HeapID), field, referenced_set, offset);
				reference = ISOTILE_NONE;
			}
		};

		remap(isotype->MarbleMadness, "MarbleMadness");
		remap(isotype->NonMarbleMadness, "NonMarbleMadness");
	}

	/// Remap ice tiles to water
	if (theater != THEATER_TEMPERATE && theater == THEATER_SNOW) {
		if (Ice1Set != ISOTILE_INVALID) {
			for (k = ICE_EDGE; k < ICE1_COUNT; k++) {
				IsoTileRecord * record = ((IsoTileSet *)IsometricTileTypes[Ice1Set + k]->Get_Image_Data())->Record(0);
				if (record) {
					record->TileType = 9;
				}
			}
		}
		if (Ice2Set != ISOTILE_INVALID) {
			for (k = ICE_EDGE; k < ICE2_COUNT; k++) {
				IsoTileRecord * record = (IsoTileRecord *)((IsoTileSet *)(IsometricTileTypes[Ice2Set + k])->Get_Image_Data())->Record(0);
				if (record) {
					record->TileType = 9;
				}
			}
		}
		if (Ice3Set != ISOTILE_INVALID) {
			for (k = ICE_EDGE; k < ICE3_COUNT; k++) {
				IsoTileRecord * record = (IsoTileRecord *)((IsoTileSet *)(IsometricTileTypes[Ice3Set + k])->Get_Image_Data())->Record(0);
				if (record) {
					record->TileType = 9;
				}
			}
		}
	}
}


/// <summary>
/// Loads the tile artwork that the scenario needs.
/// This routine walks the map to find which tile types are actually in use, loads the
/// artwork for those, and frees the artwork for the rest. It is called once the map has
/// been read, so that the unused half of a theater does not sit in memory.
/// </summary>
/// <param name="skipiteration">Should the map scan be skipped and every tile type kept?</param>
/// <param name="isrand">Is this a random map, where the tiles the generator needs must be
/// kept even if nothing on the map uses them yet?</param>
void IsometricTileTypeClass::Load_Tiles(bool skipiteration, bool isrand)
{
	CDTimerClass<SystemTimerClass> timer = 0;
	IsometricTileTypeClass *ptr;

	if (!skipiteration) {
		Map.Reset_Iterator();
		CellClass *cptr = Map.Iterate();
		while (cptr != NULL) {
			IsometricTileType type = cptr->ITType;
			int index = 0;
			int num;

			if (type != ISOTILE_NONE && type >= ISOTILE_FIRST && type < (IsometricTileType)IsometricTileTypes.Count()) {
				ptr = IsometricTileTypes[type];

				if (ptr->NumTileTypesInSet > 1) {
					num = ptr->NumTileTypesInSet;
					if (ptr->Is_Randomized(cptr->SubTile)) {
						index = cptr->IsBridgeDamaged;
					} else {
						num = ptr->NumTileTypesInSet;
						index = cptr->Clear_Icon(cptr->ITType, num);
					}
				}
			} else {
				ptr = IsometricTileTypes[TILE_CLEAR];
				num = ptr->NumTileTypesInSet;
				index = cptr->Clear_Icon(TILE_CLEAR, num);
			}
			ptr = ptr->Next_Tile_From_Set(index);
			ptr->UseCount++;
			cptr = Map.Iterate();
		}
	}

	int tile_count = 0;
	int bytes = 0;
	timer = 1;
	IsoMixStreamCache mix_streams;

	for (int i = 0; i < IsometricTileTypes.Count(); i++) {
		if (!timer) {
			Call_Back();
			timer = 4;
		}


		ptr = IsometricTileTypes[i];
		while (ptr != NULL) {
			if (ptr->IsFileLoaded && strlen(ptr->Filename)) {
				if (!skipiteration && ptr->UseCount == 0 && (!isrand || !ptr->IsRequiredForRMG)) {
					if (ptr->ImageData != NULL) {
						delete [] (unsigned char *)ptr->ImageData;
						ptr->ImageData = NULL;
					}
				} else {
					if (ptr->ImageData == NULL) {
						bytes += ptr->Load_Tile_Data(false, &mix_streams);
						tile_count++;
					}
				}
			}
			ptr = ptr->NextTileTypeInSet;
		}
	}

	DebugString("Loaded %d isometric tiles consuming %d Kb\n", tile_count, bytes / 1024);

	GpuTerrain_Invalidate_Theater();
}


/// <summary>
/// Loads this tile type's artwork from its file.
/// This routine reads the tile set into memory and rebuilds the preview colors from it. Any
/// artwork already resident is thrown away first, so a tile type never holds two copies.
/// </summary>
/// <returns>Returns with the number of bytes the artwork occupies.</returns>
int IsometricTileTypeClass::Load_Tile_Data(bool invalidate, void * mix_streams_ptr)
{
	int size = 0;
	bool const had_image = (ImageData != NULL);
	if (Is_Empty_Tile(HeapID)) {
		return(0);
	}
	if (LatGen_Owns_Tile(HeapID)) {
		// A generated tile has no file: its image is made from two plain tiles and a mask. A placeholder has none.
		std::vector<uint8_t> generated;
		if (!LatGen_Build_Tile(HeapID, generated)) {
			return(0);
		}
		size = static_cast<int>(generated.size());
		if (ImageData != NULL) {
			delete [] (unsigned char *)ImageData;
		}
		unsigned char * data = new unsigned char[size];
		ImageData = data;
		memcpy(data, generated.data(), generated.size());
	} else {
		std::string const * loose = Find_Loose_Tile_Path(Filename);
		if (loose != nullptr) {
			RawFileClass raw(loose->c_str());
			size = raw.Size();
			if (size <= 0) {
				return(0);
			}
			if (ImageData != NULL) {
				delete [] (unsigned char *)ImageData;
			}
			unsigned char * data = new unsigned char[size];
			ImageData = data;
			raw.Read(data, size);
		} else {
			char upper[_MAX_PATH];
			snprintf(upper, sizeof(upper), "%s", Filename);
			void * pointer = nullptr;
			MFCD * mixfile = nullptr;
			int start = 0;
			int length = 0;
			if (strchr(Filename, '\\') == NULL && strchr(Filename, '/') == NULL
				&& MFCD::Offset(upper, &pointer, &mixfile, &start, &length)) {
				if (length <= 0) {
					return(0);
				}
				size = length;
				if (ImageData != NULL) {
					delete [] (unsigned char *)ImageData;
				}
				unsigned char * data = new unsigned char[size];
				ImageData = data;
				if (pointer != nullptr) {
					memcpy(data, pointer, (size_t)size);
				} else if (mixfile != nullptr) {
					if (mix_streams_ptr != nullptr) {
						CCFileClass * stream = static_cast<IsoMixStreamCache *>(mix_streams_ptr)->Get_Or_Open(mixfile);
						if (stream != nullptr) {
							stream->Seek(start, SEEK_SET);
							stream->Read(data, length);
						}
					} else {
						CCFileClass mf(mixfile->Filename);
						if (mf.Open(FileClass::READ)) {
							if (!mf.Is_Resident()) {
								mf.Bias(0);
							}
							mf.Seek(start, SEEK_SET);
							mf.Read(data, length);
							mf.Close();
						}
					}
				}
			} else {
				CCFileClass file(Filename);
				size = file.Size();
				if (size <= 0) {
					return(0);
				}
				if (ImageData != NULL) {
					delete [] (unsigned char *)ImageData;
				}
				unsigned char * data = new unsigned char[size];
				ImageData = data;
				file.Read(data, size);
			}
		}
	}

	IsoTileSet * tileset = (IsoTileSet *)ImageData;

	Height = ((unsigned char)tileset->Map_Height());
	Width = ((unsigned char)tileset->Map_Width());

	Build_Preview_Tiles();

	if (invalidate) {
		if (had_image) {
			GpuTerrain_Invalidate_Theater();
		} else {
			GpuTerrain_On_Tile_Loaded(int(HeapID));
		}
	}

	return(size);
}


/// <summary>
/// Clears the usage count of every isometric tile type.
/// This routine is used before the map is scanned, so that the tile loader can tell which
/// tile types the scenario really needs and which may be dropped from memory.
/// </summary>
void IsometricTileTypeClass::Clear_Use_Counts(void)
{
	// The rules may have made the animation types anew since the theater was read, and then hold only those they name.
	for (TileAnim const & anim : TileAnims) {
		anim.Tile->Anim = (AnimType)Find_Tile_Anim(anim.Name.c_str())->Fetch_Heap_ID();
	}

	IsometricTileTypeClass * t;
	for (int i = 0; i < IsometricTileTypes.Count(); i++) {
		for (t = IsometricTileTypes[i]; t != NULL; t = t->NextTileTypeInSet) {
			t->UseCount = 0;
		}
	}
}


/// <summary>
/// Fetches the pixel dimensions of a sub-tile.
/// The height reported takes in any extra artwork that hangs above the tile diamond, so
/// the caller gets the full extent of what will be drawn.
/// </summary>
/// <param name="tile">The sub-tile index within this tile set.</param>
/// <param name="width">Receives the tile width in pixels.</param>
/// <param name="height">Receives the tile height in pixels.</param>
/// <returns>bool; Were the dimensions available?</returns>
bool IsometricTileTypeClass::Get_Tile_Pixel_Dimensions(int tile, int & width, int & height)
{
	IsoTileSet const * tileset = (IsoTileSet const *)Get_Image_Data();
	if (tileset != NULL) {
		IsoTileRecord const * record = tileset->Fetch_Record_Pointer(tile);
		width = tileset->Pixel_Width();
		height = tileset->Pixel_Height();
		if (record != NULL) {
			if ((record->IsHasExtraData) != 0) {
				height += (record->Y - record->ExtraY);
			}
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// Fetches the ramp type of a sub-tile.
/// The ramp type tells the movement and drawing code which way the ground slopes beneath
/// the tile.
/// </summary>
/// <param name="tile">The sub-tile index within this tile set.</param>
/// <returns>Returns with the ramp type, or zero if the ground there is flat.</returns>
int IsometricTileTypeClass::Ramp_Type(int tile) const
{
	IsoTileSet const * tileset = (IsoTileSet const *)Get_Image_Data();

	if (tileset != NULL) {
		IsoTileRecord const * record = tileset->Fetch_Record_Pointer(tile);
		if (record != NULL) {
			return(record->RampType);
		}
	}
	return(0);
}


/// <summary>
/// Is this sub-tile flagged as randomized?
/// A randomized tile takes its variation at random rather than from the usual clear
/// terrain pattern, so that large open areas do not repeat.
/// </summary>
/// <param name="tile">The sub-tile index within this tile set.</param>
/// <returns>bool; Is the sub-tile randomized?</returns>
bool IsometricTileTypeClass::Is_Randomized(int tile) const
{
	IsoTileSet const * tileset = (IsoTileSet const *)Get_Image_Data();

	if (tileset != NULL) {
		IsoTileRecord const * record = tileset->Fetch_Record_Pointer(tile);
		if (record != NULL) {
			return(record->IsRandomized);
		}
	}
	return(0);
}


/// <summary>
/// Draws the shadow that this tile casts.
/// Cliff and slope tiles have a shadow shape associated with them, taken from the shared
/// cell shadow shape file and nudged so that it falls away from the tile. A tile with no
/// shadow of its own draws nothing.
/// </summary>
/// <param name="index">The sub-tile index within this tile set.</param>
/// <param name="surf">The surface to draw the shadow onto.</param>
/// <param name="point">The tactical pixel position of the tile.</param>
/// <param name="cliprect">The clipping rectangle to draw within.</param>
/// <param name="offset">The depth offset to draw the shadow at.</param>
void IsometricTileTypeClass::Draw_Shadow_Caster(int index, Surface * surf, Point2D point, Rect cliprect, int offset)
{
	int x;
	int y;
	int frame;
	int caster_index;

	int tiletype = Plain_Twin(HeapID);

	bool flat = false;

	int pieces;
	if (tiletype >= SlopeSetPieces && tiletype < SlopeSetPieces + ARRAY_SIZE(ShadowCasterSlopeInfo)) {
		pieces = SlopeSetPieces;
		flat = true;
	} else {
		if (tiletype >= SlopeSetPieces2 && tiletype < SlopeSetPieces2 + ARRAY_SIZE(ShadowCasterSlopeInfo)) {
			pieces = SlopeSetPieces2;
			flat = true;
		}
	}

	bool can_draw = false;

	if (flat && tiletype - pieces != -1) {
		caster_index = tiletype - pieces;

		if (index == ShadowCasterSlopeInfo[caster_index].Index) {

			frame = ShadowCasterSlopeInfo[caster_index].Frame;

			if (frame != 0) {
				x = (ISO_TILE_PIXEL_W / 2) + ShadowCasterSlopeInfo[caster_index].XOffset;
				y = (ISO_TILE_PIXEL_H / 2) + ShadowCasterSlopeInfo[caster_index].YOffset;
				can_draw = true;
			}
		}
	} else if (IsShadowCaster && !GpuTerrain_Sun_Shadow_Casts()) {

		for (int i = 0; i < ARRAY_SIZE(ShadowCasterTiles); i++) {
			caster_index = tiletype - ShadowCasterTiles[i];

			if (caster_index >= 0 && caster_index < ARRAY_SIZE(ShadowCasterCliffInfo)) {
				if (index == ShadowCasterCliffInfo[caster_index].Index) {
					frame = ShadowCasterCliffInfo[caster_index].Frame;

					if (frame != 0) {
						x = (ISO_TILE_PIXEL_W / 2) + ShadowCasterCliffInfo[caster_index].XOffset;
						y = (ISO_TILE_PIXEL_H / 2) + ShadowCasterCliffInfo[caster_index].YOffset;
						can_draw = true;
					}
				}
				break;
			}
			if (i == 4) {
				can_draw = false;
				break;
			}
		}
	}

	if (can_draw) {
		point = Point2D((TacticalRect.X + x + point.X) - cliprect.X, (TacticalRect.Y + y + point.Y) - cliprect.Y);
		Draw_Shape(
			*surf,
			*TileDrawers[0],
			(const ShapeSet *)CellShadowShapes,
			frame - 1,
			point,
			cliprect,
			ShapeFlags_Type(SHAPE_ZWRITE|SHAPE_WIN_REL|SHAPE_CENTER|SHAPE_DARKEN),
			0,
			offset);
	}
}


/// <summary>
/// Fetches the list of cells that this tile casts its shadow over.
/// This routine is used by the redraw logic so that the cells darkened by a cliff shadow
/// are refreshed along with the cliff itself.
/// </summary>
/// <returns>Returns with a pointer to the cell offset list, terminated by REFRESH_EOL.
/// Otherwise, NULL is returned if this tile casts no shadow.</returns>
Cell const * IsometricTileTypeClass::Shadow_Caster_List(void) const
{
	if (IsShadowCaster) {
		static const Cell _list[CLIFF_COUNT][6] = {
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ Cell(0,-1), Cell(0,-1), Cell(-1,-2), CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ Cell(0,-1), Cell(0,-1), Cell(-1,-2), CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ Cell(-1,-3), Cell(0,-3), CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ Cell(-1,-3), Cell(0,-3), CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ Cell(-1,-3), Cell(0,-3), CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ Cell(0,-3), CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ Cell(0,-3), Cell(1,-3), Cell(-1,-3), Cell(-2,-3), CELL_NONE, REFRESH_EOL },
			{ Cell(0,-3), Cell(-1,-3), Cell(-2,-3), Cell(-3,-2), CELL_NONE, REFRESH_EOL },
			{ Cell(0,-3), Cell(-1,-3), Cell(-2,-3), CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ Cell(0,-3), Cell(-1,-3), Cell(-2,-3), CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ Cell(-2,-3), CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ Cell(-2,-3), CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ Cell(0,-3), CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
			{ CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, CELL_NONE, REFRESH_EOL },
		};

		for (int i = 0; i < ARRAY_SIZE(ShadowCasterTiles); i++) {
			int idx = Plain_Twin(HeapID) - ShadowCasterTiles[i];
			if (idx >= 0 && idx < CLIFF_COUNT) {
				return(_list[idx]);
			}
		}
	}
	return(NULL);
}

/// Scratch state for the iso-tile rasterizer, the C++ loop in
/// IsometricTileTypeClass::Draw_Tile. The field names below describe how that loop uses them.
///
/// The rasterizer walks the iso diamond one scanline at a time using three precomputed span
/// tables (RowSrcOffset/RowStartCol/RowRunLength), reading a palette index per pixel, looking
/// up a per-pixel light level from the alpha buffer (LightRemap), translating to 16bpp
/// (PixelTranslate) and depth-testing against the Z buffer.
/// Row tables (advance ISO_DRAW_WIDTH entries per scanline):
/// RowSrcOffset   per-row offset into the tile image / depth data
/// RowStartCol    per-row left column of the diamond span
/// RowRunLength   per-row pixel count of the diamond span
/// Image sources:
/// ImageBase      base of the tile's palette-index pixels (record + 1)
/// DepthBase      base of the tile's per-pixel depth bytes
/// SrcPixel       running source palette-index pointer
/// SrcDepth       running source depth-byte pointer
///     BaseDepth      depth value added to each source depth byte (from drawpoint.Y/height)
/// Destinations (running + per-row start):
/// DestPtr/RowDest    surface, DepthPtr/RowDepth  Z buffer, AlphaPtr/RowAlpha  alpha buffer
///   Strides: SurfacePitch (bytes), DepthWidth, AlphaWidth (u16 elements)
///   Lookups: LightRemap (alpha->light), PixelTranslate (palette+light -> 16bpp)
/// Clip/span: ClipLeft, ClipTop, SpanWidth, SpanHeight
/// Fill constants: FillDepth (depth-only / fill passes), FogColor (shroud fog), HalfbrightMask
#pragma pack(push, 1)
struct IsoBlitState {
	unsigned char *SrcPixel;
	unsigned char *SrcDepth;
	unsigned short *PixelTranslate;
	unsigned short *DepthPtr;
	unsigned short *AlphaPtr;
	unsigned short *DestPtr;
	unsigned short *LightRemap;
	unsigned short *RowSrcOffset;
	unsigned char *RowStartCol;
	unsigned char *RowRunLength;
	unsigned char *ImageBase;
	unsigned char *DepthBase;
	unsigned short *RowDest;
	unsigned short *RowDepth;
	unsigned short *RowAlpha;
	signed int SpanWidth;
	signed int SpanHeight;
	unsigned int ClipLeft;
	unsigned int ClipTop;
	unsigned int BaseDepth;
	unsigned int DepthWidth;
	unsigned int AlphaWidth;
	unsigned int SurfacePitch;
	int ImageRowStep;
	unsigned int FillDepth;
	unsigned int FogColor;
	unsigned short HalfbrightMask;
};
#pragma pack(pop)


IsoBlitState IsoDrawData;
unsigned short _iso_row_offsets[ISO_DRAW_WIDTH*ISO_DRAW_HEIGHT];
unsigned char _iso_start_cols[ISO_DRAW_WIDTH*ISO_DRAW_HEIGHT];
/*
 * The run-length span table is indexed [right_clip_shift][row*ISO_DRAW_WIDTH + col]. The one-time span
 * builder fills it from the last row (shift (ISO_DRAW_WIDTH-1)) downward; the blit reads the row selected by
 * the tile's right-edge clip (shift (ISO_DRAW_WIDTH-1) == unclipped).
 */
unsigned char _iso_run_lengths[ISO_DRAW_WIDTH][ISO_DRAW_WIDTH*ISO_DRAW_HEIGHT];
char IsoSpanTablesBuilt;


static void Draw_Lit_Tile_Pixels(int count)
{
	unsigned char * srcpx = (unsigned char *)IsoDrawData.SrcPixel;
	unsigned char * srcz = (unsigned char *)IsoDrawData.SrcDepth;
	unsigned short * dest = IsoDrawData.DestPtr;
	unsigned short * zptr = IsoDrawData.DepthPtr;
	unsigned short * aptr = IsoDrawData.AlphaPtr;
	unsigned short basedepth = (unsigned short)IsoDrawData.BaseDepth;
	unsigned short * translate = IsoDrawData.PixelTranslate;
	unsigned short * light = IsoDrawData.LightRemap;

	while (count >= 8) {
		__m128i z = _mm_loadu_si128((__m128i const *)zptr);
		__m128i d8 = _mm_loadl_epi64((__m128i const *)srcz);
		__m128i d16 = _mm_unpacklo_epi8(d8, _mm_setzero_si128());
		__m128i pd = _mm_add_epi16(_mm_set1_epi16((short)basedepth), d16);
		__m128i ge = _mm_cmpeq_epi16(_mm_subs_epu16(pd, z), _mm_setzero_si128());

		unsigned short colors[8];
		colors[0] = translate[srcpx[0] | light[aptr[0]]];
		colors[1] = translate[srcpx[1] | light[aptr[1]]];
		colors[2] = translate[srcpx[2] | light[aptr[2]]];
		colors[3] = translate[srcpx[3] | light[aptr[3]]];
		colors[4] = translate[srcpx[4] | light[aptr[4]]];
		colors[5] = translate[srcpx[5] | light[aptr[5]]];
		colors[6] = translate[srcpx[6] | light[aptr[6]]];
		colors[7] = translate[srcpx[7] | light[aptr[7]]];

		__m128i c = _mm_loadu_si128((__m128i const *)colors);
		__m128i oldc = _mm_loadu_si128((__m128i const *)dest);
		_mm_storeu_si128((__m128i *)dest, _mm_or_si128(_mm_and_si128(ge, c), _mm_andnot_si128(ge, oldc)));
		_mm_storeu_si128((__m128i *)zptr, _mm_or_si128(_mm_and_si128(ge, pd), _mm_andnot_si128(ge, z)));

		srcpx += 8;
		srcz += 8;
		dest += 8;
		zptr += 8;
		aptr += 8;
		count -= 8;
	}

	while (count > 0) {
		unsigned short pixeldepth = basedepth + *srcz;
		if (*zptr >= pixeldepth) {
			*zptr = pixeldepth;
			*dest = translate[*srcpx | light[*aptr]];
		}
		++srcz;
		++zptr;
		++srcpx;
		++dest;
		++aptr;
		--count;
	}

	IsoDrawData.SrcPixel = srcpx;
	IsoDrawData.SrcDepth = srcz;
	IsoDrawData.DestPtr = dest;
	IsoDrawData.DepthPtr = zptr;
	IsoDrawData.AlphaPtr = aptr;
}


/// <summary>
/// Draws a single isometric terrain tile.
/// This is the low level tile blitter that the map renderer relies on for every terrain
/// cell it lays down. The tile is clipped, lit, and optionally depth tested against the
/// Z buffer as it is drawn. The callers are CellClass::Draw_It for a normal tile and
/// CellClass::Wipe_Depth for the depth only pass.
/// </summary>
/// <param name="drawer">The lighting converter that supplies the palette tables.</param>
/// <param name="subtile">The sub-tile image index within the template set.</param>
/// <param name="surface">The destination surface to draw upon.</param>
/// <param name="x">The destination pixel X of the tile diamond.</param>
/// <param name="y">The destination pixel Y of the tile diamond.</param>
/// <param name="cliprect">The clipping rectangle to draw within.</param>
/// <param name="height">The cell height level, which biases the tile's base depth.</param>
/// <param name="brightness">The lighting level to remap the tile pixels with.</param>
/// <param name="use_z">Should the tile be depth tested and the Z buffer updated?</param>
/// <param name="cell_variation">The variant to draw from this tile's set. Zero draws
/// this tile.</param>
/// <param name="fill">Should the footprint be stamped solid with the fog color instead?</param>
/// <param name="depth_only">Should only the Z buffer be written?</param>
/// <param name="fog">Should the footprint be darkened as fog instead of drawn?</param>
/// <param name="fog_color">The tint to apply for the fill and fog passes.</param>
/// <remarks>
/// At most one of fill, depth_only and fog may be set on any one call. With none of them
/// set, the tile is drawn normally.
/// </remarks>
void IsometricTileTypeClass::Draw_Tile(LightConvertClass * drawer, int subtile, Surface & surface, int x, int y, Rect cliprect, int height, int brightness, bool use_z, int cell_variation, bool fill, bool depth_only, bool fog, signed int fog_color, bool draw_extra) const
{
	/*
	 * GPU world view, slice 2: the GPU terrain pass walks the cells in view itself, and the tile
	 * layer is not shown while the view draws the world, so nothing is written into it (nor
	 * into the depth buffer, whose only readers then are the overlay lines; see the plan).
	 */
	if (GpuSprite_Skip_Cpu && &surface == TileSurface) {
		return;
	}

	static int const _iso_row_bases[ISO_HEIGHT] = {
		0, 4, 12, 24, 40, 60, 84, 112, 144, 180, 220, 264, 312, 356, 396, 432, 464, 492, 516, 536, 552, 564, 572, 576
	};

	/// The table is spelled with literal 0x20 (space) and 0xDB (box) characters, written as
	/// escapes here so that the file stays plain ASCII.
	#define __ "\x20"
	#define XX "\xDB"

	static const unsigned char _tilemask[] = {
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __
		__ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __
		__ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __
		__ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __
		XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX
		__ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __
		__ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __
		__ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __
		__ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __
	};

	#undef __
	#undef XX

	LightConvertClass * drawtest = drawer;
	IsometricTileTypeClass const * tileptr;
	tileptr = this;
	if (drawtest != NULL) {
		/*
		 * If a random variation was requested, walk the tile-set list to the
		 * requested variation and draw that tile instead of this one.
		 */
		while (true) {
			IsoDrawData.HalfbrightMask = DSurface::Get_Halfbright_Mask();
			if (cell_variation == 0) {
				break;
			}
			int num = tileptr->NumTileTypesInSet;
			if (cell_variation > num - 1) {
				cell_variation %= num;
			}
			if (cell_variation == 0) {
				break;
			}
			IsometricTileTypeClass const * next = tileptr;
			do {
				next = next->NextTileTypeInSet;
			} while (--cell_variation != 0);
			if (next == tileptr) {
				break;
			}
			cell_variation = 0;
			tileptr = next;
		}
		Point2D work(x, y);
		bool clipped_out = false;
		AlphaLightingRemapClass * aremap = AlphaLightingRemapInit.Init(drawer->IntensityLevels);
		IsoDrawData.LightRemap = aremap->Get_Table(brightness);
		IsoDrawData.PixelTranslate = (unsigned short *)drawer->IntensityTranslator;

		/*
		 * One-time build of the iso-diamond span tables. For each of the ISO_DRAW_HEIGHT
		 * scanlines of the ISO_DRAW_WIDTH-wide tile diamond record the left column of the
		 * solid span (_iso_start_cols), the per-pixel source offset (_iso_row_offsets)
		 * and, for every possible right-edge clip, the run length (_iso_run_lengths).
		 * Driven by the diamond bitmap in _tilemask.
		 */
		if (!IsoSpanTablesBuilt) {
			int cell_offset = 0;
			const int * lut = _iso_row_bases;
			int loop_pos = 0;
			do {
				int span_count;

				/*
				 * Find the first non-space column of this mask row and the
				 * length of the solid span that follows it.
				 */
				int first_col = 0;
				while (first_col < ISO_DRAW_WIDTH && _tilemask[cell_offset + first_col] == 32) {
					++first_col;
				}
				span_count = 1;
				if (first_col + 1 < ISO_DRAW_WIDTH) {
					int scan = first_col + 1;
					const unsigned char * mask = &_tilemask[cell_offset + 1 + first_col];
					do {
						if (*mask == 32) {
							break;
						}
						++span_count;
						++scan;
						++mask;
					} while (scan < ISO_DRAW_WIDTH);
				}
				if (first_col >= ISO_DRAW_WIDTH) {
					first_col = 0;
					span_count = 0;
				}
				{
					int col = 0;
					unsigned short * shortp = (unsigned short *)&((char *)_iso_row_offsets)[loop_pos];
					int base = *lut;
					int startcol = first_col;
					do {
						_iso_start_cols[cell_offset + col] = startcol < 0 ? 0 : startcol;
						*shortp++ = (unsigned short)(base + std::max(0, col - first_col));
						++col;
						--startcol;
					} while (col < ISO_DRAW_WIDTH);
				}
				{
					unsigned char * runp = &_iso_run_lengths[ISO_DRAW_WIDTH-1][cell_offset];
					int left_clip = span_count + first_col - ISO_DRAW_WIDTH;
					for (int rowcount = ISO_DRAW_WIDTH; rowcount != 0; --rowcount) {
						for (int i = 0; i < ISO_DRAW_WIDTH; ++i) {
							int run = span_count - std::max(0, i - first_col) - std::max(0, left_clip);
							runp[i] = std::max(0, run);
						}
						runp -= (ISO_DRAW_WIDTH*ISO_DRAW_HEIGHT);
						++left_clip;
					}
				}
				cell_offset += ISO_DRAW_WIDTH;
				loop_pos += (ISO_DRAW_WIDTH * 2);
				++lut;
			} while (loop_pos < ((ISO_DRAW_WIDTH*ISO_DRAW_HEIGHT) *2));
			IsoSpanTablesBuilt = 1;
		}

		if (surface.Bytes_Per_Pixel() == 2) {
			cliprect = Intersect(cliprect, surface.Get_Rect());
			if (DepthBuffer != NULL) {
				cliprect = Intersect(cliprect, DepthBuffer->Get_Bounds());
			}
			if (AlphaBuffer != NULL) {
				cliprect = Intersect(cliprect, AlphaBuffer->Get_Bounds());
			}
			if (!cliprect.Is_Valid()) {
				AlphaLightingRemapInit.Deinit(aremap);
				return;
			}

			const IsoTileSet * set = (const IsoTileSet *)tileptr->Get_Image_Data();
			if (set != NULL) {
				if (use_z) {
					IsoDrawData.BaseDepth = (unsigned short)(LOWORD(DepthBuffer->Bounds.Y) + LOWORD(DepthBuffer->ScrollOffset) - y - LOWORD(set->Height));
					IsoDrawData.BaseDepth += height * set->Height / -2;
				}

				int spanw = ISO_DRAW_WIDTH;
				int spanh = ISO_DRAW_HEIGHT;
				const IsoTileRecord * record = set->Fetch_Record_Pointer(subtile);
				if (record == NULL) {
					AlphaLightingRemapInit.Deinit(aremap);
					return;
				}

				IsoDrawData.SpanWidth = spanw;
				IsoDrawData.SpanHeight = spanh;
				IsoDrawData.ClipLeft = 0;
				IsoDrawData.ClipTop = 0;
				IsoDrawData.RowSrcOffset = _iso_row_offsets;
				IsoDrawData.RowStartCol = (unsigned char *)_iso_start_cols;
				IsoDrawData.RowRunLength = (unsigned char *)_iso_run_lengths;

				/*
				 * Clip the ISO_DRAW_WIDTHxISO_DRAW_HEIGHT tile diamond against the clip rectangle, adjusting
				 * the span dimensions and the left/top source offsets. If the tile
				 * clips away entirely, skip straight to the extra-image pass.
				 */

				/// Initial left/top clipping uses the original draw coordinates.
				if (x < cliprect.X) {
					spanw = x - cliprect.X + IsoDrawData.SpanWidth;
					IsoDrawData.ClipLeft = cliprect.X - x;
					IsoDrawData.SpanWidth = spanw;
					work.X = cliprect.X;
					if (spanw <= 0) {
						clipped_out = true;
					}
				}
				if (y < cliprect.Y) {
					spanh = y - cliprect.Y + IsoDrawData.SpanHeight;
					IsoDrawData.ClipTop = cliprect.Y - y;
					IsoDrawData.SpanHeight = spanh;
					work.Y = cliprect.Y;
					if (spanh <= 0) {
						clipped_out = true;
					}
				}

				int right_clip = ISO_DRAW_WIDTH-1;
				int lock_x = work.X;
				int clip_right = cliprect.Width + cliprect.X;
				if (work.X + spanw > clip_right) {
					int overhang = spanw - cliprect.Width - cliprect.X + work.X;
					spanw -= overhang;
					right_clip -= overhang;
					IsoDrawData.SpanWidth = spanw;
					if (spanw <= 0) {
						clipped_out = true;
					}
				}
				int clip_bottom = cliprect.Y + cliprect.Height;
				if (IsoDrawData.SpanHeight + work.Y > clip_bottom) {
					IsoDrawData.SpanHeight = cliprect.Height - work.Y + cliprect.Y;
					if (IsoDrawData.SpanHeight <= 0) {
						clipped_out = true;
					}
				}

				bool skip_extra = false;
				if (!clipped_out) {
					{
						int clip_x = IsoDrawData.ClipLeft;
						if (clip_x > ISO_DRAW_WIDTH-1) {
							clip_x = ISO_DRAW_WIDTH-1;
							IsoDrawData.ClipLeft = clip_x;
						}
						int clip_y = IsoDrawData.ClipTop;
						if (clip_y > ISO_DRAW_HEIGHT-1) {
							clip_y = ISO_DRAW_HEIGHT-1;
							IsoDrawData.ClipTop = clip_y;
						}
						int table_off = clip_x + ISO_DRAW_WIDTH * clip_y;
						IsoDrawData.RowSrcOffset = &_iso_row_offsets[table_off];
						IsoDrawData.RowStartCol = (unsigned char *)&_iso_start_cols[table_off];
						IsoDrawData.RowRunLength = (unsigned char *)&_iso_run_lengths[std::max(0, right_clip)][table_off];
					}
					IsoDrawData.SurfacePitch = surface.Stride();
					{
						CompositeDirtyKnownLockScope known_lock;
						IsoDrawData.DestPtr = (unsigned short *)surface.Lock(Point2D(lock_x, work.Y));
					}
					if (IsoDrawData.DestPtr == NULL) {
						skip_extra = true;
					} else {
						CompositeDirty_Mark_Surface(&surface, Rect(lock_x, work.Y, IsoDrawData.SpanWidth, IsoDrawData.SpanHeight));
						unsigned short * zrow;
						unsigned short * arow;

						if (!record->IsHasZData) {
							use_z = 0;
						} else if (use_z) {
							IsoDrawData.DepthPtr = (unsigned short *)DepthBuffer->Get_Buffer_Offset(Point2D(lock_x - TacticalRect.X, work.Y - TacticalRect.Y));
							IsoDrawData.DepthWidth = DepthBuffer->BufferWidth;
						}
						arow = (unsigned short *)AlphaBuffer->Get_Buffer_Offset(Point2D(lock_x - TacticalRect.X, work.Y - TacticalRect.Y));
						IsoDrawData.AlphaPtr = arow;
						IsoDrawData.AlphaWidth = AlphaBuffer->Get_Buffer_Width();
						IsoDrawData.SrcPixel = (unsigned char *)(record + 1);
						drawer = (LightConvertClass *)IsoDrawData.SrcPixel;
						if (fill || fog) {
							IsoDrawData.FillDepth = 0;
						} else {
							IsoDrawData.FillDepth = 0xFFFF;
						}
						IsoDrawData.FogColor = IsoDrawData.HalfbrightMask & (fog_color >> 1);
						if (use_z && record->IsHasZData) {
							IsoDrawData.SrcDepth = (unsigned char *)record + record->ZDataOffset;
						}
						IsoDrawData.ImageBase = (unsigned char *)(record + 1);
						IsoDrawData.DepthBase = (unsigned char *)IsoDrawData.SrcDepth;

						if (use_z) {
							zrow = IsoDrawData.DepthPtr;
							if ((uintptr_t)&IsoDrawData.DepthPtr[IsoDrawData.SpanWidth + 2 + IsoDrawData.SpanHeight * DepthBuffer->BufferWidth] >= DepthBuffer->Get_Buffer_End()) {
								if (fill) {

									/*
									 * Fill pass: stamp FillDepth into the Z buffer and FogColor
									 * into the surface across the whole span.
									 */
									unsigned short * destrow = IsoDrawData.DestPtr;
									for (int row = 0; row < IsoDrawData.SpanHeight; ++row) {
										int start = *IsoDrawData.RowStartCol * 2;
										IsoDrawData.RowDest = (unsigned short *)destrow;
										IsoDrawData.RowDepth = zrow;
										IsoDrawData.DestPtr = (unsigned short *)((char *)destrow + start);
										IsoDrawData.DepthPtr = (unsigned short *)((char *)zrow + start);
										IsoDrawData.DepthPtr = (unsigned short *)DepthBuffer->Wrap_Overflow((uintptr_t)IsoDrawData.DepthPtr);
										int run = *IsoDrawData.RowRunLength;
										if (run > 0) {
											do {
												*IsoDrawData.DepthPtr = IsoDrawData.FillDepth;
												*IsoDrawData.DestPtr = (unsigned short)IsoDrawData.FogColor;
												++IsoDrawData.DestPtr;
												++IsoDrawData.DepthPtr;
												IsoDrawData.DepthPtr = (unsigned short *)DepthBuffer->Wrap_Overflow((uintptr_t)IsoDrawData.DepthPtr);
												--run;
											} while (run != 0);
										}
										destrow = (unsigned short *)((char *)IsoDrawData.RowDest + IsoDrawData.SurfacePitch);
										IsoDrawData.DestPtr = destrow;
										zrow = &IsoDrawData.RowDepth[IsoDrawData.DepthWidth];
										IsoDrawData.DepthPtr = zrow;
										IsoDrawData.RowStartCol += ISO_DRAW_WIDTH;
										IsoDrawData.RowRunLength += ISO_DRAW_WIDTH;
									}
								} else if (depth_only) {

									/*
									 * Depth-only fill: stamp FillDepth across the span without
									 * touching the surface (occludes without drawing).
									 */
									for (int row = 0; row < IsoDrawData.SpanHeight; ++row) {
										IsoDrawData.RowDepth = zrow;
										IsoDrawData.DepthPtr = &zrow[*IsoDrawData.RowStartCol];
										IsoDrawData.DepthPtr = (unsigned short *)DepthBuffer->Wrap_Overflow((uintptr_t)IsoDrawData.DepthPtr);
										int run = *IsoDrawData.RowRunLength;
										if (run > 0) {
											do {
												*IsoDrawData.DepthPtr = IsoDrawData.FillDepth;
												++IsoDrawData.DepthPtr;
												IsoDrawData.DepthPtr = (unsigned short *)DepthBuffer->Wrap_Overflow((uintptr_t)IsoDrawData.DepthPtr);
												--run;
											} while (run != 0);
										}
										zrow = &IsoDrawData.RowDepth[IsoDrawData.DepthWidth];
										IsoDrawData.RowStartCol += ISO_DRAW_WIDTH;
										IsoDrawData.RowRunLength += ISO_DRAW_WIDTH;
									}
								} else if (fog) {
									if (!Rule->IsBlendedFog) {

										/*
										 * Checkerboard fog: as above but only every other pixel of
										 * the span is darkened, so the fog reads as a dither.
										 */
										unsigned char * destrow = (unsigned char *)IsoDrawData.DestPtr;
										for (int row = 0; row < IsoDrawData.SpanHeight; ++row) {
											unsigned short rowoff = *IsoDrawData.RowSrcOffset;
											IsoDrawData.SrcPixel = IsoDrawData.ImageBase + rowoff;
											int start = *IsoDrawData.RowStartCol * 2;
											IsoDrawData.RowDest = (unsigned short *)destrow;
											IsoDrawData.RowDepth = zrow;
											IsoDrawData.DestPtr = (unsigned short *)&destrow[start];
											IsoDrawData.DepthPtr = (unsigned short *)((char *)zrow + start);
											IsoDrawData.DepthPtr = (unsigned short *)DepthBuffer->Wrap_Overflow((uintptr_t)IsoDrawData.DepthPtr);
											int checker = ((unsigned char *)IsoDrawData.SrcPixel - (unsigned char *)drawer + row + IsoDrawData.ClipTop) & 1;
											int run = *IsoDrawData.RowRunLength;
											if (run > 0) {
												do {
													if (checker) {
														*IsoDrawData.DestPtr = (unsigned short)IsoDrawData.FogColor;
													}
													*IsoDrawData.DepthPtr = 0;
													checker = checker == 0;
													++IsoDrawData.SrcPixel;
													++IsoDrawData.DestPtr;
													++IsoDrawData.DepthPtr;
													IsoDrawData.DepthPtr = (unsigned short *)DepthBuffer->Wrap_Overflow((uintptr_t)IsoDrawData.DepthPtr);
													--run;
												} while (run != 0);
											}
											destrow = (unsigned char *)((char *)IsoDrawData.RowDest + IsoDrawData.SurfacePitch);
											IsoDrawData.DestPtr = (unsigned short *)destrow;
											zrow = &IsoDrawData.RowDepth[IsoDrawData.DepthWidth];
											IsoDrawData.DepthPtr = zrow;
											IsoDrawData.RowStartCol += ISO_DRAW_WIDTH;
											IsoDrawData.RowRunLength += ISO_DRAW_WIDTH;
										}
									} else {

										/*
										 * Blended fog: where the tile pixel wins the depth test,
										 * darken the surface pixel and clear its depth to zero.
										 */
										unsigned char * destrow = (unsigned char *)IsoDrawData.DestPtr;
										for (int row = 0; row < IsoDrawData.SpanHeight; ++row) {
											IsoDrawData.SrcPixel = IsoDrawData.ImageBase + *IsoDrawData.RowSrcOffset;
											int start = *IsoDrawData.RowStartCol * 2;
											IsoDrawData.RowDest = (unsigned short *)destrow;
											IsoDrawData.RowDepth = zrow;
											IsoDrawData.DestPtr = (unsigned short *)&destrow[start];
											IsoDrawData.DepthPtr = (unsigned short *)((char *)zrow + start);
											IsoDrawData.DepthPtr = (unsigned short *)DepthBuffer->Wrap_Overflow((uintptr_t)IsoDrawData.DepthPtr);
											int run = *IsoDrawData.RowRunLength;
											if (run > 0) {
												do {
													if (*IsoDrawData.DepthPtr > (int)IsoDrawData.FillDepth) {
														*IsoDrawData.DestPtr = (unsigned short)IsoDrawData.FogColor + (IsoDrawData.HalfbrightMask & (*IsoDrawData.DestPtr >> 1));
													}
													*IsoDrawData.DepthPtr = 0;
													++IsoDrawData.SrcPixel;
													++IsoDrawData.DestPtr;
													++IsoDrawData.DepthPtr;
													IsoDrawData.DepthPtr = (unsigned short *)DepthBuffer->Wrap_Overflow((uintptr_t)IsoDrawData.DepthPtr);
													--run;
												} while (run != 0);
											}
											destrow = (unsigned char *)((char *)IsoDrawData.RowDest + IsoDrawData.SurfacePitch);
											IsoDrawData.DestPtr = (unsigned short *)destrow;
											zrow = &IsoDrawData.RowDepth[IsoDrawData.DepthWidth];
											IsoDrawData.DepthPtr = zrow;
											IsoDrawData.RowStartCol += ISO_DRAW_WIDTH;
											IsoDrawData.RowRunLength += ISO_DRAW_WIDTH;
										}
									}
								} else {

									/*
									 * Default depth-buffered draw: depth-test each tile pixel and,
									 * if it wins, write its lit color and update the Z buffer.
									 * Both the Z and alpha cursors wrap at their buffer ends.
									 */
									unsigned char * destrow = (unsigned char *)IsoDrawData.DestPtr;
									for (int row = 0; row < IsoDrawData.SpanHeight; ++row) {
										unsigned short rowoff = *IsoDrawData.RowSrcOffset;
										IsoDrawData.SrcPixel = IsoDrawData.ImageBase + rowoff;
										IsoDrawData.SrcDepth = IsoDrawData.DepthBase + rowoff;
										int startcol = *IsoDrawData.RowStartCol * 2;
										IsoDrawData.RowDest = (unsigned short *)destrow;
										IsoDrawData.RowDepth = zrow;
										IsoDrawData.DepthPtr = (unsigned short *)((char *)zrow + startcol);
										IsoDrawData.DestPtr = (unsigned short *)((char *)destrow + startcol);
										IsoDrawData.DepthPtr = (unsigned short *)DepthBuffer->Wrap_Overflow((uintptr_t)IsoDrawData.DepthPtr);
										IsoDrawData.RowAlpha = arow;
										IsoDrawData.AlphaPtr = (unsigned short *)((char *)arow + startcol);
										IsoDrawData.AlphaPtr = (unsigned short *)AlphaBuffer->Wrap_Overflow((uintptr_t)IsoDrawData.AlphaPtr);
										int run = *IsoDrawData.RowRunLength;
										while (run > 0) {
											IsoDrawData.DepthPtr = (unsigned short *)DepthBuffer->Wrap_Overflow((uintptr_t)IsoDrawData.DepthPtr);
											IsoDrawData.AlphaPtr = (unsigned short *)AlphaBuffer->Wrap_Overflow((uintptr_t)IsoDrawData.AlphaPtr);
											uintptr_t zaddr = (uintptr_t)IsoDrawData.DepthPtr;
											uintptr_t aaddr = (uintptr_t)IsoDrawData.AlphaPtr;
											int zroom = DepthBuffer->Contains_Address(zaddr) ? (int)((DepthBuffer->Get_Buffer_End() - zaddr) / sizeof(unsigned short)) : 0;
											int aroom = AlphaBuffer->Contains_Address(aaddr) ? (int)((AlphaBuffer->Get_Buffer_End() - aaddr) / sizeof(unsigned short)) : 0;
											int chunk = run;
											if (chunk > zroom) {
												chunk = zroom;
											}
											if (chunk > aroom) {
												chunk = aroom;
											}
											if (chunk <= 0) {
												Draw_Lit_Tile_Pixels(1);
												--run;
												continue;
											}
											Draw_Lit_Tile_Pixels(chunk);
											run -= chunk;
										}
										destrow = (unsigned char *)((char *)IsoDrawData.RowDest + IsoDrawData.SurfacePitch);
										IsoDrawData.DestPtr = (unsigned short *)destrow;
										zrow = &IsoDrawData.RowDepth[IsoDrawData.DepthWidth];
										IsoDrawData.DepthPtr = zrow;
										arow = &IsoDrawData.RowAlpha[IsoDrawData.AlphaWidth];
										IsoDrawData.AlphaPtr = arow;
										IsoDrawData.RowSrcOffset += ISO_DRAW_WIDTH;
										IsoDrawData.RowStartCol += ISO_DRAW_WIDTH;
										IsoDrawData.RowRunLength += ISO_DRAW_WIDTH;
									}
								}
							} else {
								if (fill) {
									unsigned char * destrow = (unsigned char *)IsoDrawData.DestPtr;
									for (int row = 0; row < IsoDrawData.SpanHeight; ++row) {
										int start = *IsoDrawData.RowStartCol * 2;
										IsoDrawData.RowDest = (unsigned short *)destrow;
										IsoDrawData.RowDepth = zrow;
										IsoDrawData.DepthPtr = (unsigned short *)((char *)zrow + start);
										IsoDrawData.DestPtr = (unsigned short *)&destrow[start];
										int run = *IsoDrawData.RowRunLength;
										if (run > 0) {
											do {
												*IsoDrawData.DepthPtr = IsoDrawData.FillDepth;
												*IsoDrawData.DestPtr = (unsigned short)IsoDrawData.FogColor;
												++IsoDrawData.DepthPtr;
												++IsoDrawData.DestPtr;
												--run;
											} while (run != 0);
										}
										destrow = (unsigned char *)((char *)IsoDrawData.RowDest + IsoDrawData.SurfacePitch);
										IsoDrawData.DestPtr = (unsigned short *)destrow;
										zrow = &IsoDrawData.RowDepth[IsoDrawData.DepthWidth];
										IsoDrawData.DepthPtr = zrow;
										IsoDrawData.RowStartCol += ISO_DRAW_WIDTH;
										IsoDrawData.RowRunLength += ISO_DRAW_WIDTH;
									}
								} else if (depth_only) {
									for (int row = 0; row < IsoDrawData.SpanHeight; ++row) {
										IsoDrawData.RowDepth = zrow;
										IsoDrawData.DepthPtr = &zrow[*IsoDrawData.RowStartCol];
										int run = *IsoDrawData.RowRunLength;
										if (run > 0) {
											do {
												*IsoDrawData.DepthPtr = IsoDrawData.FillDepth;
												++IsoDrawData.DepthPtr;
												--run;
											} while (run != 0);
										}
										zrow = &IsoDrawData.RowDepth[IsoDrawData.DepthWidth];
										IsoDrawData.RowStartCol += ISO_DRAW_WIDTH;
										IsoDrawData.RowRunLength += ISO_DRAW_WIDTH;
									}
								} else if (fog) {
									if (!Rule->IsBlendedFog) {
										unsigned char * destrow = (unsigned char *)IsoDrawData.DestPtr;
										for (int row = 0; row < IsoDrawData.SpanHeight; ++row) {
											unsigned short rowoff = *IsoDrawData.RowSrcOffset;
											IsoDrawData.SrcPixel = IsoDrawData.ImageBase + rowoff;
											int start = *IsoDrawData.RowStartCol;
											IsoDrawData.RowDest = (unsigned short *)destrow;
											IsoDrawData.RowDepth = zrow;
											IsoDrawData.DestPtr = (unsigned short *)&destrow[start * 2];
											IsoDrawData.DepthPtr = &zrow[start];
											int run = *IsoDrawData.RowRunLength;
											int checker = (int)((unsigned char *)IsoDrawData.SrcPixel - (unsigned char *)drawer);
											checker += row;
											checker += IsoDrawData.ClipTop;
											checker &= 1;
											if (run > 0) {
												do {
													if (checker) {
														*IsoDrawData.DestPtr = (unsigned short)IsoDrawData.FogColor;
													}
													*IsoDrawData.DepthPtr = 0;
													checker = checker == 0;
													++IsoDrawData.SrcPixel;
													++IsoDrawData.DestPtr;
													++IsoDrawData.DepthPtr;
													--run;
												} while (run != 0);
											}
											destrow = (unsigned char *)((char *)IsoDrawData.RowDest + IsoDrawData.SurfacePitch);
											IsoDrawData.DestPtr = (unsigned short *)destrow;
											zrow = &IsoDrawData.RowDepth[IsoDrawData.DepthWidth];
											IsoDrawData.DepthPtr = zrow;
											IsoDrawData.RowStartCol += ISO_DRAW_WIDTH;
											IsoDrawData.RowRunLength += ISO_DRAW_WIDTH;
										}
									} else {
										unsigned char * destrow = (unsigned char *)IsoDrawData.DestPtr;
										for (int row = 0; row < IsoDrawData.SpanHeight; ++row) {
											IsoDrawData.SrcPixel = IsoDrawData.ImageBase + *IsoDrawData.RowSrcOffset;
											int start = *IsoDrawData.RowStartCol;
											IsoDrawData.RowDest = (unsigned short *)destrow;
											IsoDrawData.RowDepth = zrow;
											IsoDrawData.DestPtr = (unsigned short *)&destrow[start * 2];
											IsoDrawData.DepthPtr = &zrow[start];
											int run = *IsoDrawData.RowRunLength;
											if (run > 0) {
												do {
													if (*IsoDrawData.DepthPtr > (int)IsoDrawData.FillDepth) {
														*IsoDrawData.DestPtr = (unsigned short)IsoDrawData.FogColor + (IsoDrawData.HalfbrightMask & (*IsoDrawData.DestPtr >> 1));
													}
													*IsoDrawData.DepthPtr = 0;
													++IsoDrawData.SrcPixel;
													++IsoDrawData.DestPtr;
													++IsoDrawData.DepthPtr;
													--run;
												} while (run != 0);
											}
											destrow = (unsigned char *)((char *)IsoDrawData.RowDest + IsoDrawData.SurfacePitch);
											IsoDrawData.DestPtr = (unsigned short *)destrow;
											zrow = &IsoDrawData.RowDepth[IsoDrawData.DepthWidth];
											IsoDrawData.DepthPtr = zrow;
											IsoDrawData.RowStartCol += ISO_DRAW_WIDTH;
											IsoDrawData.RowRunLength += ISO_DRAW_WIDTH;
										}
									}
								} else {
									unsigned char * destrow = (unsigned char *)IsoDrawData.DestPtr;
									for (int row = 0; row < IsoDrawData.SpanHeight; ++row) {
										unsigned short rowoff = *IsoDrawData.RowSrcOffset;
										IsoDrawData.SrcPixel = IsoDrawData.ImageBase + rowoff;
										IsoDrawData.SrcDepth = IsoDrawData.DepthBase + rowoff;
										int start = *IsoDrawData.RowStartCol * 2;
										IsoDrawData.RowDest = (unsigned short *)destrow;
										IsoDrawData.RowDepth = zrow;
										IsoDrawData.RowAlpha = arow;
										IsoDrawData.DestPtr = (unsigned short *)&destrow[start];
										IsoDrawData.DepthPtr = (unsigned short *)((char *)zrow + start);
										IsoDrawData.AlphaPtr = (unsigned short *)((char *)arow + start);
										int run = *IsoDrawData.RowRunLength;
										if (run > 0) {
											Draw_Lit_Tile_Pixels(run);
										}
										destrow = (unsigned char *)((char *)IsoDrawData.RowDest + IsoDrawData.SurfacePitch);
										IsoDrawData.DestPtr = (unsigned short *)destrow;
										zrow = &IsoDrawData.RowDepth[IsoDrawData.DepthWidth];
										IsoDrawData.DepthPtr = zrow;
										arow = &IsoDrawData.RowAlpha[IsoDrawData.AlphaWidth];
										IsoDrawData.AlphaPtr = arow;
										IsoDrawData.RowSrcOffset += ISO_DRAW_WIDTH;
										IsoDrawData.RowStartCol += ISO_DRAW_WIDTH;
										IsoDrawData.RowRunLength += ISO_DRAW_WIDTH;
									}
								}
							}
						} else {
							if ((uintptr_t)&arow[IsoDrawData.SpanWidth + 2 + IsoDrawData.SpanHeight * AlphaBuffer->Get_Buffer_Width()] >= AlphaBuffer->Get_Buffer_End()) {
								unsigned char * destrow = (unsigned char *)IsoDrawData.DestPtr;
								for (int row = 0; row < IsoDrawData.SpanHeight; ++row) {
									IsoDrawData.SrcPixel = IsoDrawData.ImageBase + *IsoDrawData.RowSrcOffset;
									int startcol = *IsoDrawData.RowStartCol * 2;
									IsoDrawData.RowDest = (unsigned short *)destrow;
									IsoDrawData.RowAlpha = arow;
									IsoDrawData.DestPtr = (unsigned short *)&destrow[startcol];
									IsoDrawData.AlphaPtr = (unsigned short *)((char *)arow + startcol);
									IsoDrawData.AlphaPtr = (unsigned short *)AlphaBuffer->Wrap_Overflow((uintptr_t)IsoDrawData.AlphaPtr);
									int run = *IsoDrawData.RowRunLength;
									/*
									 * Phase 1 (E): when this row's alpha run [first, last] lies wholly
									 * inside the ring, every per-pixel Wrap_Overflow is the identity, so
									 * the row is a plain contiguous loop. The pointers end where the
									 * per-pixel loop leaves them (the trailing AlphaPtr is wrapped once).
									 */
									uintptr_t alpha_first = (uintptr_t)IsoDrawData.AlphaPtr;
									uintptr_t alpha_last = alpha_first + (uintptr_t)(run - 1) * sizeof(unsigned short);
									if (Phase1_Optimisations && run > 0 && alpha_last >= alpha_first
											&& AlphaBuffer->Contains_Address(alpha_first) && AlphaBuffer->Contains_Address(alpha_last)) {
										unsigned short * fast_dest = IsoDrawData.DestPtr;
										unsigned char const * fast_src = (unsigned char const *)IsoDrawData.SrcPixel;
										unsigned short const * fast_alpha = IsoDrawData.AlphaPtr;
										unsigned short const * fast_translate = IsoDrawData.PixelTranslate;
										unsigned short const * fast_light = IsoDrawData.LightRemap;
										for (int col = 0; col < run; ++col) {
											fast_dest[col] = fast_translate[fast_src[col] | fast_light[fast_alpha[col]]];
										}
										IsoDrawData.DestPtr = fast_dest + run;
										IsoDrawData.SrcPixel += run;
										IsoDrawData.AlphaPtr = (unsigned short *)AlphaBuffer->Wrap_Overflow((uintptr_t)(fast_alpha + run));
									} else if (run > 0) {
										do {
											*IsoDrawData.DestPtr = IsoDrawData.PixelTranslate[*(unsigned char *)IsoDrawData.SrcPixel | IsoDrawData.LightRemap[*IsoDrawData.AlphaPtr]];
											++IsoDrawData.DestPtr;
											++IsoDrawData.SrcPixel;
											++IsoDrawData.AlphaPtr;
											IsoDrawData.AlphaPtr = (unsigned short *)AlphaBuffer->Wrap_Overflow((uintptr_t)IsoDrawData.AlphaPtr);
											--run;
										} while (run != 0);
									}
									destrow = (unsigned char *)((char *)IsoDrawData.RowDest + IsoDrawData.SurfacePitch);
									IsoDrawData.DestPtr = (unsigned short *)destrow;
									arow = &IsoDrawData.RowAlpha[IsoDrawData.AlphaWidth];
									IsoDrawData.AlphaPtr = arow;
									IsoDrawData.RowSrcOffset += ISO_DRAW_WIDTH;
									IsoDrawData.RowStartCol += ISO_DRAW_WIDTH;
									IsoDrawData.RowRunLength += ISO_DRAW_WIDTH;
								}
							} else {
								unsigned char * destrow = (unsigned char *)IsoDrawData.DestPtr;
								for (int row = 0; row < IsoDrawData.SpanHeight; ++row) {
									IsoDrawData.SrcPixel = IsoDrawData.ImageBase + *IsoDrawData.RowSrcOffset;
									int startcol = *IsoDrawData.RowStartCol * 2;
									IsoDrawData.RowDest = (unsigned short *)destrow;
									IsoDrawData.RowAlpha = arow;
									IsoDrawData.DestPtr = (unsigned short *)&destrow[startcol];
									IsoDrawData.AlphaPtr = (unsigned short *)((char *)arow + startcol);
									int run = *IsoDrawData.RowRunLength;
									if (run > 0) {
										do {
											*IsoDrawData.DestPtr = IsoDrawData.PixelTranslate[*(unsigned char *)IsoDrawData.SrcPixel | IsoDrawData.LightRemap[*IsoDrawData.AlphaPtr]];
											++IsoDrawData.DestPtr;
											++IsoDrawData.SrcPixel;
											++IsoDrawData.AlphaPtr;
											--run;
										} while (run != 0);
									}
									destrow = (unsigned char *)((char *)IsoDrawData.RowDest + IsoDrawData.SurfacePitch);
									IsoDrawData.RowSrcOffset += ISO_DRAW_WIDTH;
									arow = &IsoDrawData.RowAlpha[IsoDrawData.AlphaWidth];
									IsoDrawData.DestPtr = (unsigned short *)destrow;
									IsoDrawData.AlphaPtr = arow;
									IsoDrawData.RowStartCol += ISO_DRAW_WIDTH;
									IsoDrawData.RowRunLength += ISO_DRAW_WIDTH;
								}
							}
						}
						surface.Unlock();
					}
				}

				if (!skip_extra && draw_extra) {
					if (record->IsHasExtraData && !fill && !depth_only && !fog) {
						int ex = record->ExtraX - record->X + x;
						int ey = record->ExtraY - record->Y + y;
						IsoDrawData.SpanWidth = record->ExtraWidth;
						IsoDrawData.SpanHeight = record->ExtraHeight;
						IsoDrawData.ClipLeft = 0;
						IsoDrawData.ClipTop = 0;
						bool extra_ok = true;

						if (ex < cliprect.X) {
							IsoDrawData.SpanWidth = ex - cliprect.X + record->ExtraWidth;
							IsoDrawData.ClipLeft = cliprect.X - ex;
							ex = cliprect.X;
							if (IsoDrawData.SpanWidth <= 0) {
								extra_ok = false;
							}
						}
						if (extra_ok && ey < cliprect.Y) {
							IsoDrawData.SpanHeight = ey - cliprect.Y + IsoDrawData.SpanHeight;
							IsoDrawData.ClipTop = cliprect.Y - ey;
							ey = cliprect.Y;
							if (IsoDrawData.SpanHeight <= 0) {
								extra_ok = false;
							}
						}
						if (extra_ok && (int)IsoDrawData.SpanWidth + ex > clip_right) {
							IsoDrawData.SpanWidth = cliprect.Width - ex + cliprect.X;
							if (IsoDrawData.SpanWidth <= 0) {
								extra_ok = false;
							}
						}
						if (extra_ok && IsoDrawData.SpanHeight + ey > clip_bottom) {
							IsoDrawData.SpanHeight = cliprect.Height - ey + cliprect.Y;
							if (IsoDrawData.SpanHeight <= 0) {
								extra_ok = false;
							}
						}
						if (extra_ok) {
							IsoDrawData.ImageRowStep = record->ExtraWidth - IsoDrawData.SpanWidth;
							IsoDrawData.SurfacePitch = surface.Stride() - IsoDrawData.SpanWidth * surface.Bytes_Per_Pixel();
							if (use_z) {
								IsoDrawData.DepthPtr = (unsigned short *)DepthBuffer->Get_Buffer_Offset(Point2D(ex - TacticalRect.X, ey - TacticalRect.Y));
								IsoDrawData.DepthWidth = DepthBuffer->BufferWidth - IsoDrawData.SpanWidth;
							}
							IsoDrawData.AlphaPtr = (unsigned short *)AlphaBuffer->Get_Buffer_Offset(Point2D(ex - TacticalRect.X, ey - TacticalRect.Y));
							IsoDrawData.AlphaWidth = AlphaBuffer->Get_Buffer_Width() - IsoDrawData.SpanWidth;
							{
								CompositeDirtyKnownLockScope known_lock;
								IsoDrawData.DestPtr = (unsigned short *)surface.Lock(Point2D(ex, ey));
							}
							if (IsoDrawData.DestPtr != NULL) {
								CompositeDirty_Mark_Surface(&surface, Rect(ex, ey, IsoDrawData.SpanWidth, IsoDrawData.SpanHeight));
								IsoDrawData.SrcPixel = (unsigned char *)record + record->ExtraOffset + (int)IsoDrawData.ClipLeft;
								IsoDrawData.SrcPixel += (int)IsoDrawData.ClipTop * record->ExtraWidth;
								if (use_z) {
									IsoDrawData.SrcDepth = (unsigned char *)record + record->ExtraZOffset + (int)IsoDrawData.ClipLeft;
									IsoDrawData.SrcDepth += (int)IsoDrawData.ClipTop * record->ExtraWidth;
									if ((uintptr_t)&IsoDrawData.DepthPtr[IsoDrawData.SpanWidth + 2 + IsoDrawData.SpanHeight * DepthBuffer->BufferWidth] >= DepthBuffer->Get_Buffer_End()) {

										/*
										 * Depth-tested extra image, Z buffer wrapping.
										 */
										for (int row = 0; row < IsoDrawData.SpanHeight; ++row) {
											for (int col = 0; col < (int)IsoDrawData.SpanWidth; ++col) {
												if (*(unsigned char *)IsoDrawData.SrcPixel) {
													if (*IsoDrawData.DepthPtr >= (unsigned short)((unsigned short)IsoDrawData.BaseDepth + *(unsigned char *)IsoDrawData.SrcDepth)) {
														*IsoDrawData.DestPtr = IsoDrawData.PixelTranslate[*(unsigned char *)IsoDrawData.SrcPixel | IsoDrawData.LightRemap[*IsoDrawData.AlphaPtr]];
														*IsoDrawData.DepthPtr = (unsigned short)IsoDrawData.BaseDepth + *(unsigned char *)IsoDrawData.SrcDepth;
													}
												}
												++IsoDrawData.DestPtr;
												++IsoDrawData.SrcPixel;
												++IsoDrawData.SrcDepth;
												++IsoDrawData.DepthPtr;
												IsoDrawData.DepthPtr = (unsigned short *)DepthBuffer->Wrap_Overflow((uintptr_t)IsoDrawData.DepthPtr);
												++IsoDrawData.AlphaPtr;
												IsoDrawData.AlphaPtr = (unsigned short *)AlphaBuffer->Wrap_Overflow((uintptr_t)IsoDrawData.AlphaPtr);
											}
											IsoDrawData.DestPtr = (unsigned short *)((char *)IsoDrawData.DestPtr + IsoDrawData.SurfacePitch);
											IsoDrawData.SrcPixel += IsoDrawData.ImageRowStep;
											IsoDrawData.SrcDepth += IsoDrawData.ImageRowStep;
											IsoDrawData.DepthPtr = &IsoDrawData.DepthPtr[IsoDrawData.DepthWidth];
											IsoDrawData.DepthPtr = (unsigned short *)DepthBuffer->Wrap_Overflow((uintptr_t)IsoDrawData.DepthPtr);
											IsoDrawData.AlphaPtr = &IsoDrawData.AlphaPtr[IsoDrawData.AlphaWidth];
											IsoDrawData.AlphaPtr = (unsigned short *)AlphaBuffer->Wrap_Overflow((uintptr_t)IsoDrawData.AlphaPtr);
										}
									} else {

										/*
										 * Depth-tested extra image, no wrapping.
										 */
										for (int row = 0; row < IsoDrawData.SpanHeight; ++row) {
											for (int col = 0; col < (int)IsoDrawData.SpanWidth; ++col) {
												if (*(unsigned char *)IsoDrawData.SrcPixel) {
													if (*IsoDrawData.DepthPtr >= (unsigned short)((unsigned short)IsoDrawData.BaseDepth + *(unsigned char *)IsoDrawData.SrcDepth)) {
														*IsoDrawData.DestPtr = IsoDrawData.PixelTranslate[*(unsigned char *)IsoDrawData.SrcPixel | IsoDrawData.LightRemap[*IsoDrawData.AlphaPtr]];
														*IsoDrawData.DepthPtr = (unsigned short)IsoDrawData.BaseDepth + *(unsigned char *)IsoDrawData.SrcDepth;
													}
												}
												++IsoDrawData.DestPtr;
												++IsoDrawData.SrcPixel;
												++IsoDrawData.SrcDepth;
												++IsoDrawData.DepthPtr;
												++IsoDrawData.AlphaPtr;
											}
											IsoDrawData.DestPtr = (unsigned short *)((char *)IsoDrawData.DestPtr + IsoDrawData.SurfacePitch);
											IsoDrawData.SrcPixel += IsoDrawData.ImageRowStep;
											IsoDrawData.SrcDepth += IsoDrawData.ImageRowStep;
											IsoDrawData.DepthPtr = &IsoDrawData.DepthPtr[IsoDrawData.DepthWidth];
											IsoDrawData.AlphaPtr = &IsoDrawData.AlphaPtr[IsoDrawData.AlphaWidth];
										}
									}
								} else if ((uintptr_t)&IsoDrawData.AlphaPtr[IsoDrawData.SpanWidth + 2 + IsoDrawData.SpanHeight * AlphaBuffer->Get_Buffer_Width()] >= AlphaBuffer->Get_Buffer_End()) {

									/*
									 * Plain extra image (no depth), alpha buffer wrapping.
									 */
									for (int row = 0; row < IsoDrawData.SpanHeight; ++row) {
										for (int col = 0; col < (int)IsoDrawData.SpanWidth; ++col) {
											if (*(unsigned char *)IsoDrawData.SrcPixel) {
												*IsoDrawData.DestPtr = IsoDrawData.PixelTranslate[*(unsigned char *)IsoDrawData.SrcPixel | IsoDrawData.LightRemap[*IsoDrawData.AlphaPtr]];
											}
											++IsoDrawData.DestPtr;
											++IsoDrawData.AlphaPtr;
											IsoDrawData.AlphaPtr = (unsigned short *)AlphaBuffer->Wrap_Overflow((uintptr_t)IsoDrawData.AlphaPtr);
											++IsoDrawData.SrcPixel;
										}
										IsoDrawData.DestPtr = (unsigned short *)((char *)IsoDrawData.DestPtr + IsoDrawData.SurfacePitch);
										IsoDrawData.AlphaPtr = &IsoDrawData.AlphaPtr[IsoDrawData.AlphaWidth];
										IsoDrawData.AlphaPtr = (unsigned short *)AlphaBuffer->Wrap_Overflow((uintptr_t)IsoDrawData.AlphaPtr);
										IsoDrawData.SrcPixel += IsoDrawData.ImageRowStep;
									}
								} else {

									/*
									 * Plain extra image (no depth), no wrapping.
									 */
									for (int row = 0; row < IsoDrawData.SpanHeight; ++row) {
										for (int col = 0; col < (int)IsoDrawData.SpanWidth; ++col) {
											if (*(unsigned char *)IsoDrawData.SrcPixel) {
												*IsoDrawData.DestPtr = IsoDrawData.PixelTranslate[*(unsigned char *)IsoDrawData.SrcPixel | IsoDrawData.LightRemap[*IsoDrawData.AlphaPtr]];
											}
											++IsoDrawData.DestPtr;
											++IsoDrawData.SrcPixel;
											++IsoDrawData.AlphaPtr;
										}
										IsoDrawData.AlphaPtr = &IsoDrawData.AlphaPtr[IsoDrawData.AlphaWidth];
										IsoDrawData.DestPtr = (unsigned short *)((char *)IsoDrawData.DestPtr + IsoDrawData.SurfacePitch);
										IsoDrawData.SrcPixel += IsoDrawData.ImageRowStep;
									}
								}
								surface.Unlock();
							}
						}
					}
				}
			}
		}
		AlphaLightingRemapInit.Deinit(aremap);
	}
}


/// <summary>
/// Fetches a sub-tile's artwork as a plain rectangular image.
/// This routine unpacks the diamond shaped tile data, along with any extra artwork
/// attached to it, into a buffer the caller supplies. It is used where the tile is wanted
/// as an ordinary image rather than as a shape to blit.
/// </summary>
/// <param name="tilenum">The sub-tile index within this tile set.</param>
/// <param name="buffer">Pointer to the destination buffer to unpack the tile into.</param>
/// <param name="width">The width of the destination buffer in pixels.</param>
/// <param name="height">The height of the destination buffer in pixels.</param>
/// <returns>bool; Was the tile unpacked?</returns>
/// <remarks>The destination buffer is cleared first, so the caller need not do so.</remarks>
bool IsometricTileTypeClass::Get_Tile_Image(int tilenum, unsigned char **buffer, int width, int height)
{
	/// The table is spelled with literal 0x20 (space) and 0xDB (box) characters, written as
	/// escapes here so that the file stays plain ASCII.
	#define __ "\x20"
	#define XX "\xDB"

	static unsigned char _tilemask[] = {
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __
		__ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __
		__ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __
		__ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __
		XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX
		__ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __
		__ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __
		__ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __
		__ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ XX XX XX XX __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __
		__ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __ __
	};

	#undef __
	#undef XX

	int tilew = 0;
	int tileh = 0;
	memset(*buffer, 0, (size_t)width * (size_t)height);
	IsoTileSet *isotile = (IsoTileSet *)Get_Image_Data();

	if (isotile != NULL) {
		tilenum = tilenum % isotile->Tile_Count();
		const IsoTileRecord *record = ((const IsoTileRecord *)isotile->Fetch_Record_Pointer_Unsafe(tilenum));

		if (record != NULL) {
			Get_Tile_Pixel_Dimensions(tilenum, tilew, tileh);

			if (tilew <= width && tileh <= height) {

				unsigned char *buf = *buffer;
				unsigned char *end = &(*buffer)[width * height];

				if (record->IsHasExtraData) {
					buf += width * (record->Y - record->ExtraY);
					if (buf >= end) {
						return(false);
					}
				}

				unsigned char *mask = _tilemask;
				unsigned char *image = (unsigned char *)(record + 1);

				for (int py = 0; py < isotile->Pixel_Height(); py++) {
					for (int px = 0; px < isotile->Pixel_Width(); px++) {

						if (*mask++ != '\x20') {
							*buf = *image;
							image++;
						}

						buf++;
						if (buf >= end) {
							return(false);
						}
					}

					buf += width - isotile->Pixel_Width();
					if (buf >= end) {
						return(false);
					}
				}

				if (record->IsHasExtraData) {

					buf = &(*buffer)[record->ExtraX - record->X];
					if (buf >= end) {
						return(false);
					}

					unsigned char *extraimage = (unsigned char *)record + record->ExtraOffset;

					for (int ey = 0; ey < record->ExtraHeight; ey++) {
						for (int ex = 0; ex < record->ExtraWidth; ex++) {
							if (*extraimage != 0) {
								*buf = *extraimage;
							}
							buf++;
							extraimage++;
							if (buf >= end) {
								return(false);
							}

						}

						buf += width - record->ExtraWidth;
						if (buf >= end) {
							return(false);
						}

					}
				}
				return(true);
			}
		}
		return(false);
	}

	return(true);
}


/// <summary>
/// Converts a map position into isometric screen pixels.
/// </summary>
/// <param name="x">The map X position to convert.</param>
/// <param name="y">The map Y position to convert.</param>
/// <param name="xx">Receives the screen pixel X position.</param>
/// <param name="yy">Receives the screen pixel Y position.</param>
void World_To_Screen(int x, int y, int & xx, int & yy)
{
	xx = x * ISO_TILE_PIXEL_W / 2;
	yy = x * ISO_TILE_PIXEL_H / 2;
	xx += y * ISO_TILE_PIXEL_W / -2;
	yy += y * ISO_TILE_PIXEL_H / 2;
}


/// <summary>
/// Fetches the vertical draw offset of a sub-tile.
/// A tile that carries extra artwork reaches up above its own diamond, and this routine
/// reports how far. Plain tiles have no offset at all.
/// </summary>
/// <param name="tile">The sub-tile index within this tile set.</param>
/// <returns>Returns with the vertical offset in pixels, or zero if the tile is a plain
/// diamond.</returns>
int IsometricTileTypeClass::Get_Y_Offset(int tile)
{
	IsoTileSet const * tileset = (IsoTileSet const *)Get_Image_Data();
	if (tileset != NULL && tile < tileset->Tile_Count()) {
		IsoTileRecord const * record = tileset->Record(tile);
		if (record != NULL) {
			if ((record->IsHasExtraData) != 0) {
				return(record->ExtraY - record->Y);
			}
		}
	}

	return(0);
}


/***********************************************************************************************
 * TemplateTypeClass::Create_And_Place -- Creates and places a template object on the map.     *
 *                                                                                             *
 *    This support routine is used by the scenario editor to add a template object to the map  *
 *    and to the game.                                                                         *
 *                                                                                             *
 * INPUT:   cell  -- The cell to place the template object.                                    *
 *                                                                                             *
 * OUTPUT:  bool; Was the template object placed successfully?                                 *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/28/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool IsometricTileTypeClass::Create_And_Place(Cell const & cell, HouseClass * house) const
{
	if (new IsometricTileClass(HeapID, cell)) {
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * TemplateTypeClass::Create_One_Of -- Creates an object of this template type.                *
 *                                                                                             *
 *    This routine will create an object of this type. For certain template objects, such      *
 *    as walls, it is actually created as a building. The "building" wall is converted into    *
 *    a template at the moment of placing down on the map.                                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with a pointer to the appropriate object for this template type.           *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/18/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
ObjectClass * IsometricTileTypeClass::Create_One_Of(HouseClass * house) const
{
	((IsometricTileTypeClass *)this)->Load_Tile_Image();
	return(new IsometricTileClass(HeapID, CELL_NONE));
}


/// <summary>
/// Forgets the cached cliff shadow and slope depth shapes.
/// The shapes themselves are left alone; only the pointers to them are dropped.
/// </summary>
void IsometricTileTypeClass::Clear_Z_Shapes(void)
{
	CellShadowShapes = NULL;
	SlopeZShapes[0] = NULL;
	SlopeZShapes[1] = NULL;
	SlopeZShapes[2] = NULL;
	SlopeZShapes[3] = NULL;
}


/// <summary>
/// Adjusts a coordinate to the legal position for this object type.
/// A tile covers its whole cell, so any coordinate within it is as good as another and
/// the coordinate is handed straight back.
/// </summary>
/// <returns>Returns with the coordinate to use.</returns>
Coord const IsometricTileTypeClass::Coord_Fixup(Coord const & coord) const
{
	return(coord);
}


/// <summary>
/// Submits this tile type to the running game state checksum.
/// This routine is used by the multiplayer sync check to prove that every machine agrees
/// about the terrain.
/// </summary>
/// <param name="crc">The checksum engine to submit the object data to.</param>
void IsometricTileTypeClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc(HeapID);
	crc(MarbleMadness);
	crc(NonMarbleMadness);
	crc(TileSetBaseID);
	crc(PreviewTiles.Count());
	if (NextTileTypeInSet != NULL) {
		crc(NextTileTypeInSet->Fetch_ID());
	}
	crc(ToSnowTheater);
	crc(ToTemperateTheater);
	crc(AttachesTo);
	crc(ZAdjust);
	crc(Unused1);
	crc(IsMorphable);
	crc(IsShadowCaster);
	crc(Width);
	crc(Height);
	crc(Unused2);
	crc(NumTileTypesInSet);
	if (!IsAllowVeins) {
		crc(IsAllowVeins);
	}
	if (IsWaterTunnel) {
		crc(IsWaterTunnel);
	}
	if (!AllowedTiberiumsRaw.empty()) {
		crc(static_cast<int>(AllowedTiberiumsRaw.size()));
		for (char c : AllowedTiberiumsRaw) {
			crc(c);
		}
	}
	if (!AllowedSmudgesRaw.empty()) {
		crc(static_cast<int>(AllowedSmudgesRaw.size()));
		for (char c : AllowedSmudgesRaw) {
			crc(c);
		}
	}
}


/// <summary>
/// Rebuilds the presentation state this tile type carries.
/// The lighting converters and the preview colors do not survive a save game, so they are
/// discarded here and rebuilt from the artwork once the object has been read.
/// </summary>
void IsometricTileTypeClass::Post_Load(void)
{
	BASECLASS::Post_Load();

	for (int i = 0; i < TileDrawers.Count(); i++) {
		delete TileDrawers[i];
		TileDrawers[i] = NULL;
	}

	Build_Preview_Tiles();
}


/// <summary>
/// Lists the members this tile type carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void IsometricTileTypeClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(HeapID);
	stream.Serialize(MarbleMadness);
	stream.Serialize(NonMarbleMadness);
	stream.Serialize(TileSetBaseID);
	// PreviewTiles -- radar and preview colors, baked again as this loads.
	stream.Serialize(NextTileTypeInSet);
	stream.Serialize(ToSnowTheater);
	stream.Serialize(ToTemperateTheater);
	stream.Serialize(Anim);
	stream.Serialize(Offset);
	stream.Serialize(AttachesTo);
	stream.Serialize(ZAdjust);
	stream.Serialize(Unused1);
	stream.Serialize(IsMorphable);
	stream.Serialize(IsShadowCaster);
	stream.Serialize(IsAllowToPlace);
	stream.Serialize(IsRequiredForRMG);
	stream.Serialize(Width);
	stream.Serialize(Height);
	stream.Serialize(Unused2);
	stream.Serialize(NumTileTypesInSet);
	stream.Serialize(IsFileLoaded);
	stream.Serialize(Filename);
	stream.Serialize(IsAllowBurrowing);
	stream.Serialize(IsAllowTiberium);
	stream.Serialize(UseCount);
	if (stream.Version() >= SaveStamps::Terrain_And_Tiberium_Options) {
		stream.Serialize(IsAllowVeins);
		stream.Serialize(IsWaterTunnel);
		stream.Serialize(AllowedTiberiumsRaw);
		stream.Serialize(AllowedSmudgesRaw);
	} else if (stream.Is_Loading()) {
		IsAllowVeins = true;
		IsWaterTunnel = false;
		AllowedTiberiumsRaw.clear();
		AllowedSmudgesRaw.clear();
	}
	if (stream.Version() >= SaveStamps::Tile_Allow_Building) {
		stream.Serialize(IsAllowBuilding);
	} else if (stream.Is_Loading()) {
		IsAllowBuilding = true;
	}
}


/// <summary>
/// Fetches the class identifier that this tile type persists under.
/// </summary>
/// <param name="retval">Receives the class identifier.</param>
/// <returns>Returns with S_OK, or E_POINTER if no destination was supplied.</returns>
HRESULT STDMETHODCALLTYPE IsometricTileTypeClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_IsometricTileTypeClass;
	return(S_OK);
}


/// <summary>
/// Removes any reference this tile type has to the specified object.
/// This routine is called when an object is about to disappear, so that the tile type is
/// not left pointing at something that no longer exists.
/// </summary>
/// <param name="target">The object that is going away.</param>
void IsometricTileTypeClass::Detach(AbstractClass const * target, bool all)
{
	if (NextTileTypeInSet == target) {
		NextTileTypeInSet = NULL;
	}

	if (Anim != ANIM_NONE && AnimTypes[Anim] == target) {
		Anim = ANIM_NONE;
	}
}


/// <summary>
/// Fetches a single preview color of a sub-tile at the specified lighting level.
/// </summary>
/// <param name="tile">The sub-tile index within this tile set.</param>
/// <param name="level">The lighting level to fetch the preview color for.</param>
/// <param name="use_high_color">Should the high color be fetched rather than the low one?</param>
/// <returns>Returns with the 16bpp preview color.</returns>
unsigned short IsometricTileTypeClass::Preview_Tile_Color(int tile, int level, bool use_high_color)
{
	return(PreviewTiles[tile][(use_high_color ? 1 : 0) + level * 2]);
}


/// <summary>
/// Fetches the preview colors of a sub-tile at the specified lighting level.
/// The tile artwork is loaded on demand, so this routine is safe to call on a tile type
/// that has been trimmed out of memory.
/// </summary>
/// <param name="tile">The sub-tile index within this tile set.</param>
/// <param name="level">The lighting level to fetch the preview colors for.</param>
/// <returns>Returns with a pointer to the low and high preview colors for that level. A sub-tile
/// the set does not have is black.</returns>
unsigned short *IsometricTileTypeClass::Preview_Tile(int tile, int level)
{
	static unsigned short _none[2] = {0, 0};

	Load_Tile_Image();
	if (tile < 0 || tile >= PreviewTiles.Count() || PreviewTiles[tile] == NULL) {
		return(_none);
	}
	return(&PreviewTiles[tile][std::clamp(level, 0, 12) * 2]);
}


/// <summary>
/// Builds the preview colors for every sub-tile in this set.
/// This routine bakes the low and high control colors of each tile record into a small
/// ramp of 16bpp colors, one pair per lighting level, so that the radar and the map
/// preview can draw terrain without touching the tile artwork itself. Any ramps built
/// previously are discarded first.
/// </summary>
void IsometricTileTypeClass::Build_Preview_Tiles(void)
{
	int i;
	int j;

	IsoTileSet const * tileset = (IsoTileSet const *)ImageData;

	for (i = 0; i < PreviewTiles.Count(); i++) {
		if (PreviewTiles[i] != NULL) {
			delete [] PreviewTiles[i];
		}
	}

	PreviewTiles.Clear();

	for (i = 0; i < tileset->Tile_Count(); i++) {
		if (tileset->Record(i) != NULL) {
			unsigned short * buffer = new unsigned short[24 + 2];
			IsoTileRecord const * record = tileset->Record(i);

			PreviewTiles.Add(buffer);

			RGBClass low(record->LowColor.Red, record->LowColor.Green, record->LowColor.Blue);
			RGBClass high(record->HighColor.Red, record->HighColor.Green, record->HighColor.Blue);

			static float const _brightness_factor = 1.4f;

			RGBClass alow;
			alow.Set(low, _brightness_factor);

			RGBClass ahigh;
			ahigh.Set(high, _brightness_factor);

			unsigned short * ptr = buffer;

			for (j = 0; j <= 12; j++) {
				RGBClass tmp = RGBClass().Lerp(low, alow, float((double)j / 12.0f));
				ptr[0] = DSurface::Build_Hicolor_Pixel(tmp.Get_Red(), tmp.Get_Green(), tmp.Get_Blue());

				tmp = RGBClass().Lerp(high, ahigh, float((double)j / 12.0f));
				ptr[1] = DSurface::Build_Hicolor_Pixel(tmp.Get_Red(), tmp.Get_Green(), tmp.Get_Blue());

				ptr += 2;
			}
		} else {
			PreviewTiles.Add(NULL);
		}
	}
}


Random2Class * IceTileSetRandom = NULL;


/// <summary>
/// Picks one of the three ice tile sets at random.
/// This routine is used when ice is laid down so that a frozen stretch of map does not
/// end up paved with a single monotonous pattern. While the random map generator lays ice
/// the pick comes from its seeded IceTileSetRandom instead of the scenario's numbers.
/// </summary>
/// <returns>Returns with the tile set that was picked.</returns>
IsometricTileType Pick_Ice_Tile_Set(void)
{
	int r = (IceTileSetRandom != NULL) ? (*IceTileSetRandom)(0, 2) : Scen->RandomNumber(0,2);
	if (r == 0) {
		return(IsometricTileTypeClass::Ice1Set);
	}
	if (r == 1) {
		return(IsometricTileTypeClass::Ice2Set);
	}
	return(IsometricTileTypeClass::Ice3Set);
}
