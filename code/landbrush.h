// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "landplan.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

// Step 4 ground tools (Tiles, Height, Cliffs, Shores) planned on the map's text alone, matching landplan.h.
// Nothing here changes a map: hover previews the plan on the field, a click or pressed drag lays it down in
// one undo step and shows it through MapLive.
//
// One rule for what stands on the ground across all four tools:
//   - Bridges, tunnels, roads, walls and rail overlays are never overwritten, clipped or tilted: protected
//     everywhere (remove them with Remove first).
//   - Standing cliffs, half cliffs, water cliffs, cliff ramps and shores are structural: Tiles and Height
//     never tear them (Cliffs and Shores may join their open ends; Remove clears them whole).
//   - Buildings (Structures) and trees/rocks (Terrain) are never moved, deleted, tilted or placed on water,
//     rock, cliff or beach ground. Painting flat passable ground at the same height underneath them is allowed
//     (AllowBuilding sets for buildings; Clear/Rough for trees); any height change, slope, single multi-cell
//     tile, cliff, shore or impassable ground refuses them with a plain reason.
//   - Units (Units, Infantry, Aircraft) ride flat and smooth-ramp changes (MapLive re-seats them) and allow
//     passable ground tiles; refused if a cell under them becomes impassable (water, rock, cliff, behind-cliff
//     closed or an unwalkable step).
//   - Tiberium overlays do not block; cleared where a cell becomes water, rock or Ramp > RAMP_SOUTH (cell.cpp:1502).
//   - Atomic actions (1x1 brush, single tile piece, Flood Fill, Height, Cliffs, Shores) refuse the whole plan
//     with Why and red Shown cells if a required cell is blocked. A multi-cell ground brush (> 1x1) skips
//     protected cells and paints the rest, refusing only when every cell in the brush is blocked.
namespace LandBrush {

using LandPlan::Choice;
using LandPlan::Ground;
using LandPlan::Plan;
using LandPlan::Side;
using LandPlan::Standing;
using MapLand::Land;
using MapLand::Place;

// Safe height ceiling matching smartdeform.cpp:34, cell.cpp:611 and IsometricTileTypeClass::Build_Preview_Tiles (isotype.cpp:4218,4236).
inline constexpr int MAX_HEIGHT = 12;

inline constexpr int BRUSH_SIZE_COUNT = 5;
inline constexpr int BRUSH_SIZES[BRUSH_SIZE_COUNT] = {1, 2, 3, 5, 7};

// 8-neighbour bitmask (N=0 .. NW=7 clockwise), matching MapClass::Get_High_Ground_Mask / Get_Water_Mask.
enum Dir8 : std::uint8_t {
	DIR_N = 1u << 0,
	DIR_NE = 1u << 1,
	DIR_E = 1u << 2,
	DIR_SE = 1u << 3,
	DIR_S = 1u << 4,
	DIR_SW = 1u << 5,
	DIR_W = 1u << 6,
	DIR_NW = 1u << 7
};

// Extra per-set flags read from the theatre INI and LATGEN.INI (isotype.cpp:1179,1236,1774-1778).
struct SetMeta {
	int Number = -1;
	bool Morphable = false;
	bool AllowBuilding = true;
	bool AllowTiberium = false;
	bool MarbleMadness = false;		// NonMarbleMadness >= 0 in the theatre INI.
	bool HasTiles = false;			// At least one tile in the set has an existing TileShape.
};

// One automatic ground-transition (LAT) family of the theatre, stock or LATGEN.
struct LatFamily {
	int Id = -1;
	std::string Name;				// Plain English card label ("Rough", "Sand", "Green", "Pavement", ...).
	int PlainSet = -1;				// Set number of the plain ground tile (e.g. RoughTile, or appended LATGEN set).
	int PlainTile = -1;				// First tile of PlainSet in LandPlan::Book.
	int LatSet = -1;				// Set number of the 16-tile transition set (equals PlainSet when Generated).
	int LatFirst = -1;				// First tile of the 16-tile transition block (offset 1..15 by N=1,E=2,S=4,W=8 mismatch).
	int BaseSet = -1;				// Set number of the ground it transitions onto (ClearTile, WaterSet, GreenTile, ...).
	int SlopeSet = -1;				// Optional 20-tile matching slope set (e.g. LATGEN SandSlopes, GreenSlopes), or -1.
	bool Morphable = false;
	bool Generated = false;			// True for LATGEN appended 16-tile sets (tile 0 plain, 1..15 transitions).
};

// One open contour end of a cliff or shore piece where the next piece (or an existing one on the map) joins it.
struct EdgePort {
	int DX = 0, DY = 0;				// Cell inside (0..Width-1, 0..Height-1) carrying this end.
	Side Toward = Side::NORTH;		// Direction the contour leaves this cell along.
	Side HighOrLand = Side::NORTH;	// Which side of the contour is high ground (cliff) or dry land (shore).
};

// One piece of a cliff family (CliffSet, HalfCliffSet, WaterCliffs, slopes, retaining walls, crystal cliffs).
// Tile number, size, Drop, PresentMask, HighMask, LowMask and BackFace come from LandPlan::Book::Shape(Tile);
// WaterSides comes from TMP art via ArtProbe when supplied. Never hardcoded tile numbers.
struct CliffPiece {
	int Tile = -1;
	int SetNumber = -1;
	int Slot = -1;					// Index inside its set (0..Count-1).
	int Width = 0, Height = 0;
	int Drop = 0;					// Level drop across the cliff face (4 full, 2 half).
	std::uint32_t PresentMask = 0;	// Bit (y * Width + x): subtile present in TMP.
	std::uint32_t HighMask = 0;		// Bit (y * Width + x): subtile sits at top rim (Height == Drop).
	std::uint32_t LowMask = 0;		// Bit (y * Width + x): subtile sits at foot (Height == 0).
	int AnchorDX = 0, AnchorDY = 0;	// Offset from the walled contour cell to the tile's top-left (0,0).
	std::uint8_t HighNeighbors = 0;	// Dir8 mask of high-ground neighbours matched at the contour cell.
	std::uint8_t WaterSides = 0;	// 4-bit Side mask (1<<NORTH..1<<WEST) of water-painted edges on low subtiles.
	EdgePort Ends[2] = {};
	int EndCount = 0;
	int Group = -1;					// Interchangeable variant group for anti-repetition.
	bool BackFace = false;			// All present subtiles sit at top rim (North/West faces).
	bool WaterFoot = false;			// Low cells stand in water (WaterCliffs).
	bool Joiner = false;			// Transition piece between water cliff and dry cliff/shore (WCliff23..28).
};

// One piece of a shore family (ShorePieces, DryShoreSet, SeaWalls, SeaPaths, IceShoreSet).
// Tile number, size, PresentMask and Land/Water masks come from LandPlan::Book::Shape(Tile) and optional ArtProbe.
struct ShorePiece {
	int Tile = -1;
	int SetNumber = -1;
	int Slot = -1;
	int Width = 0, Height = 0;
	std::uint32_t PresentMask = 0;
	std::uint32_t WaterSubMask = 0;	// Subtiles whose TMP Land is WATER or whose diamond art is all water.
	std::uint32_t LandSubMask = 0;	// Subtiles whose TMP Land is CLEAR/ROAD/ROUGH with dry rim.
	int AnchorDX = 0, AnchorDY = 0;	// Offset from the contour cell to the tile's top-left (like ShorePieceOffsets).
	std::uint8_t WaterNeighbors = 0;// Dir8 mask of water neighbours matched at the contour cell.
	std::uint8_t WaterSides = 0;	// 4-bit Side mask of water-facing sides derived from TMP art/subtiles.
	EdgePort Ends[2] = {};
	int EndCount = 0;
	int Group = -1;					// Interchangeable variant group (e.g. ShorePieceGroups).
	int Pass = 1;					// 1 = straight/outer pass, 2 = inner corner pass (matches Place_Shore).
};

// Optional raw-art callback so Build_Edge_Book can inspect TMP diamond pixels with the theatre palette
// (WaterShore::Art_Water) to derive water-facing edges directly from the tiles' art without engine globals.
struct ArtProbe {
	std::function<bool(int tile, std::vector<unsigned char> & out_tmp)> ReadTile;
	std::array<std::uint8_t, 768> PaletteRgb = {};		// 8-bit RGB theatre palette (256 x 3).
	bool HasPalette = false;
	bool SnowTheatre = false;
};

// What step 4 needs besides LandPlan::Book. Ground metadata and cliff/shore edge tables populate independently
// so pure tests and sibling lanes need not link each other.
class Book {
public:
	std::vector<SetMeta> Sets;
	std::vector<LatFamily> LatFamilies;
	std::vector<CliffPiece> Cliffs;
	std::vector<ShorePiece> Shores;

	SetMeta const * Meta(int set_number) const noexcept
	{
		for (SetMeta const & s : Sets) {
			if (s.Number == set_number) return &s;
		}
		return nullptr;
	}

	bool Morphable(int set_number) const noexcept
	{
		SetMeta const * m = Meta(set_number);
		return m != nullptr && m->Morphable;
	}

	CliffPiece const * Cliff_Of(int tile) const noexcept
	{
		for (CliffPiece const & p : Cliffs) {
			if (p.Tile == tile) return &p;
		}
		return nullptr;
	}

	ShorePiece const * Shore_Of(int tile) const noexcept
	{
		for (ShorePiece const & p : Shores) {
			if (p.Tile == tile) return &p;
		}
		return nullptr;
	}
};

// Pure builders: Read_Ground_Meta lives in plantile.cpp (brush-ground); Build_Edge_Book in plancliff.cpp (brush-edges).
bool Read_Ground_Meta(LandPlan::Book const & base, std::string_view control_ini, std::string_view latgen_ini, Book & out);
bool Build_Edge_Book(LandPlan::Book const & base, Book & out, ArtProbe const & art = {});

// Engine entry point (landbrushgame.cpp): Book for the theatre in play, built once per theatre alongside Game_Book().
Book const & Game_Brush_Book();

// ---- 1. Tiles ----

enum class TileChoiceKind : std::uint8_t { GROUND, SET };

struct TileChoice {
	Choice Card;
	TileChoiceKind Kind = TileChoiceKind::GROUND;
	int SetNumber = -1;				// For SET cards: TileSet::Number in LandPlan::Book.
	int PieceCount = 1;				// Existing pieces in a SET card (empty sparse slots skipped).
};

std::vector<TileChoice> Tile_Choices(LandPlan::Book const & base, Book const & book);
// Tile number for piece 'variant' (wrapped) of a SET choice, or CardTile for a GROUND choice.
int Tile_Variant(LandPlan::Book const & base, Book const & book, int choice, int variant, std::string * out_label = nullptr);
// Stamps a GROUND choice over a brush_size x brush_size footprint centered on 'at' (with Fixup_LAT),
// or stamps piece 'variant' of a SET choice anchored at 'at'.
Plan Tile_Stamp(Land const & land, LandPlan::Book const & base, Book const & book, int choice, Place at,
	int brush_size, int variant = 0, std::vector<Standing> const & standing = {});
// Flood-fills connected flat ground of the same height and ground family starting at 'at' (GROUND choices only).
Plan Tile_Fill(Land const & land, LandPlan::Book const & base, Book const & book, int choice, Place at,
	std::vector<Standing> const & standing = {});

// ---- 2. Height ----

enum class HeightOp : std::uint8_t { RAISE, LOWER, FLATTEN };

std::vector<Choice> Height_Choices();
// Square brush_size x brush_size cells centered on 'at' that lie inside land.In_Bounds.
std::vector<Place> Brush_Cells(Land const & land, Place at, int brush_size);
// Reshapes 'cells' (one brush stamp, or the deduplicated cells of a pressed drag planned against the stroke's
// starting Land so dragged Raise/Lower steps every touched cell by one level without double-spiking).
// target_height is used only by FLATTEN (sampled at the first clicked cell).
Plan Height(Land const & land, LandPlan::Book const & base, Book const & book, HeightOp op,
	std::vector<Place> const & cells, int target_height = 0, std::vector<Standing> const & standing = {});

// ---- 3. Cliffs ----

struct CliffOptions {
	bool FlipSide = false;			// Tab: flips which side is high ground (or lowers a basin on a closed ring).
	bool CloseRing = false;			// Also implied when way.size() >= 3 && way.back() == way.front().
	bool FillInside = true;			// Closed ring: lift (or lower when flipped) the interior by Drop.
	int Variant = 0;				// Deterministic variant offset (R cycles variation).
};

std::vector<Choice> Cliff_Choices(LandPlan::Book const & base, Book const & book);
Plan Cliff(Land const & land, LandPlan::Book const & base, Book const & book, int choice,
	std::vector<Place> const & way, CliffOptions const & opts = {}, std::vector<Standing> const & standing = {});
Plan Clear_Cliff(Land const & land, LandPlan::Book const & base, Book const & book, Place at,
	std::vector<Standing> const & standing = {});
std::vector<Place> Cliff_Open_Ends(Land const & land, LandPlan::Book const & base, Book const & book,
	int choice, Place around, int radius);

// ---- 4. Shores ----

struct ShoreOptions {
	bool FlipSide = false;			// Tab: flips which side is water (e.g. island inside water on a closed ring).
	bool CloseRing = false;			// Also implied when way.size() >= 3 && way.back() == way.front().
	bool FillInside = true;			// Closed ring: fill interior with water (or clear land when flipped).
	int Variant = 0;				// Deterministic variant offset (R cycles variation).
};

std::vector<Choice> Shore_Choices(LandPlan::Book const & base, Book const & book);
Plan Shore(Land const & land, LandPlan::Book const & base, Book const & book, int choice,
	std::vector<Place> const & way, ShoreOptions const & opts = {}, std::vector<Standing> const & standing = {});
Plan Clear_Shore(Land const & land, LandPlan::Book const & base, Book const & book, Place at,
	std::vector<Standing> const & standing = {});
std::vector<Place> Shore_Open_Ends(Land const & land, LandPlan::Book const & base, Book const & book,
	int choice, Place around, int radius);

}
