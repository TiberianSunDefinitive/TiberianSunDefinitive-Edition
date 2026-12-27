/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "latgen.h"
#include "theater.h"

#include <cstdint>
#include <string>
#include <vector>

class CCINIClass;
struct IsoTileRecord;

/*
 * The generated ground families of the loaded theatre (docs/lat_generation.md), declared in LATGEN.INI. A family
 * either owns a tile set of 16 tiles appended after the theatre's own sets (tile 0 its plain ground, tiles 1 to 15
 * its transition pieces, chosen by CellClass::Fixup_LAT), or, with Stock= set, gives picture-only variants of the
 * pieces of a stock transition set. Tile numbers are heap ids (-1: none).
 */
struct LatGenFamily
{
	char Section[32];
	char SetName[48];
	char FileName[16];
	int PlainSet;			// The theatre's tile set of the new ground.
	int BaseSet;			// The tile set of the ground it meets.
	int StockSet;			// -1, or the stock transition set whose pieces this family varies.
	int MixPercent;			// Share of cells that draw the generated variant of a stock piece.
	int SetNumber;			// The number of the appended set in the theatre (-1 for a variant family).
	int First;				// The first of the appended tiles.
	int Count;				// How many tiles the appended set holds: 16, or one a stock slope for a slope family.
	bool Slopes;			// A set of slopes: each stock slope (the theatre's ramp set) with the new ground laid on all of it.
	int TemplateTile;		// A slope family: the first tile of the theatre's ramp set.
	int PlainTile;			// The first tile of PlainSet and, where the theatre has one, of its stock transition set.
	int PlainPieces;
	int BaseTile;
	int BasePieces;
	int StockTile;			// The first tile of StockSet.
	bool Morphable;
	bool AllowTiberium;
	bool AllowBuilding = true;
	bool AllowBurrowing;
	bool AllowVeins;
	bool WaterTunnel;
	std::string AllowedTiberiumsRaw;
	std::string AllowedSmudgesRaw;
	bool Ready;				// All fifteen masks were read.
	LatGen::Mask Masks[LatGen::CASES];
};

/// Reads LATGEN.INI for a theatre and the masks its families name. Call before the theatre's tile sets are read.
void LatGen_Read(TheaterType theater);

int LatGen_Family_Count(void);
LatGenFamily & LatGen_Family(int index);

/// Where LATGEN.INI wants the first appended set of the loaded theatre (-1: right after the theatre's last set).
int LatGen_Wanted_First_Set(void);
int LatGen_Wanted_First_Tile(void);

/// Records the placeholder tiles laid before the first appended set (heap ids first to first + count - 1).
void LatGen_Set_Placeholders(int first, int count);

/// Is the tile a placeholder or a tile of an appended set? Such a tile has no file: its image is built on demand.
bool LatGen_Owns_Tile(int tile);

/// The appended family a tile belongs to, or -1.
int LatGen_Family_Of_Tile(int tile);

/// The tile file of an appended tile. False for a placeholder, and when the masks or the plain tiles cannot be read.
bool LatGen_Build_Tile(int tile, std::vector<uint8_t> & file);

/// Is `neighbour` the same ground as a cell of the appended family: its own set, or the stock ground it is made of?
bool LatGen_Same_Ground(LatGenFamily const & family, int neighbour);

/// Does a tile of an appended family count as the stock ground whose plain tile is `plain` (the family's new ground or the ground it meets)?
bool LatGen_Joins(int tile, int plain);

/*
 * Picture only (the GPU ground). The records are owned here and stay until LatGen_Picture_Reset; each is a copy
 * of a tile record with other pixels, so the terrain pass draws it as any tile.
 */

/// The generated variant of a stock transition piece (the record of the stock piece is copied with a composed diamond), or null.
/// missed: null on the game thread, which makes a variant not made yet. A worker of the terrain walk passes it and only
/// reads: a variant not made yet sets it and returns null, and the cell is left for the game thread.
IsoTileRecord const * LatGen_Mix_Record(int family, int piece_case, IsoTileRecord const * stock, bool * missed = nullptr);

/// A corner ramp with the flat ground beside it let in along the edges named in `edges` (bit 0 north ... bit 3 west); ground[e] is the record whose art edge e takes. Null when nothing can be made.
IsoTileRecord const * LatGen_Fixup_Record(IsoTileRecord const * ramp, int edges, IsoTileRecord const * const ground[LatGen::EDGE_COUNT]);

/// Does LATGEN.INI name ramp edge fix-up masks?
bool LatGen_Has_Fixups(void);

/*
 * The light of a stock slope's art for ground drawn on it by the blend: per pixel of its art box (LatGen::TILE_W wide,
 * `rows` high, the diamond's rows at the bottom and the raised art above them from row `top`, zero or negative), the
 * art's mean brightness within 3 pixels over flat clear ground's, times 128 (LatGen::Slope_Shade halved). False when
 * the theatre has no clear ground to compare with.
 */
bool LatGen_Slope_Light(IsoTileRecord const * ramp, std::vector<uint8_t> & out, int & top, int & rows, int ref_tile = -1);

/*
 * A flat transition piece of a ground (piece: its record; ground: that ground's plain flat tile number) whose rim
 * on the sides in `edges` (bit 0 north ... 8 west) faces a slope laid with the same ground: the ground is let in
 * from those edges with a soft, irregular fade (LatGen::Join_Alpha, LatGen::Feather), so the flat ground runs on
 * into the slope's. variant (0 to LatGen::SLOPE_VARIANTS - 1, LatGen::Slope_Variant of the cell) picks the plain
 * tile's variation and the fade's noise, so pieces side by side differ. Null when nothing can be made.
 */
IsoTileRecord const * LatGen_Join_Record(IsoTileRecord const * piece, int ground, int edges, int variant);

void LatGen_Picture_Reset(void);

/// Writes the appended sets as tile files and theatre INI sections for a map editor into `folder`, unless the folder already holds exactly these. Returns the number of files written.
int LatGen_Export(char const * folder);

/// Keeps Cache/LatGen/editor/<theatre> in step with the appended sets of the loaded theatre.
void LatGen_Export_Editor_Files(void);
