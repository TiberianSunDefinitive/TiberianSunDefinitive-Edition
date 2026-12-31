// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "mapland.h"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

// What the ground tools of the map editor would do, worked out on the ground of the map's text alone. Nothing here
// changes a map: a plan is shown under the pointer first and laid down when the player clicks.
namespace LandPlan {

using MapLand::Land;
using MapLand::Place;

// The sides of a cell. North is the smaller Y, east the larger X.
enum Side {NORTH, EAST, SOUTH, WEST};

enum class Ground : std::uint8_t {CLEAR, ROUGH, ROAD, WATER, BEACH, ROCK, TUNNEL, RAIL, ICE, WEEDS};

// One cell of a tile, as its art file gives it.
struct SubShape {
	bool Present = false;
	int Height = 0;				// Above the tile's own level.
	Ground Kind = Ground::CLEAR;
	int Ramp = 0;				// 0 flat, else RampType (ramp.hh).
};

struct TileShape {
	int Width = 0, Height = 0;	// In cells. Zero: the theatre has no such tile.
	std::vector<SubShape> Subs;	// Row by row, Width x Height.

	bool Exists() const {return Width > 0;}
	SubShape const * At(int x, int y) const {return x < 0 || y < 0 || x >= Width || y >= Height ? nullptr : &Subs[size_t(y * Width + x)];}
};

struct TileSet {
	int Number = -1;
	std::string Name;
	int First = -1, Count = 0;	// Tile numbers as a map file has them.
	bool Placeable = true;
};

// The tiles of the theatre in play. The game fills it when the editor opens, a test from art files or by hand.
class Book {
public:
	std::string Theatre;
	std::vector<TileSet> Sets;
	std::vector<TileShape> Shapes;		// By tile number.
	std::map<std::string, int> Keys;	// [General] of the theatre's file: "SlopeSetPieces", "BridgeSet", "Tunnels" ... to the number of the set.

	TileShape const & Shape(int tile) const;	// An empty one for numbers the theatre has not.
	TileSet const * Set(int number) const;
	TileSet const * Set(std::string_view key) const;
};

struct Object {std::string Section, Type; Place At;};

struct GoneObject {
	std::string Section, Key;

	bool operator==(GoneObject const &) const = default;
};

// A unit, building or tree standing on the ground.
struct Standing {
	std::string Section, Key, Type;			// Units, Infantry, Aircraft, Structures, Terrain.
	std::vector<Place> Cells;
};

// What a tool would do. With a reason it cannot be done, and Shown says which cells to mark red.
struct Plan {
	MapLand::Change Cells;
	std::vector<MapLand::Tube> NewTubes;
	std::vector<int> GoneTubes;				// Positions in Land::Tubes().
	std::vector<Object> NewObjects;			// Repair huts.
	std::vector<GoneObject> GoneObjects;	// Repair huts of a removed bridge.
	std::vector<Place> Shown;				// Everything the plan covers, for the frame on the field.
	std::string Why;						// One short plain sentence. Empty: it can be done.

	bool Can() const {return Why.empty();}
};

// One choice of a kind, as a card in the sidebar offers it.
struct Choice {
	int Id = 0;
	std::string Name;		// Short, plain: "Dirt road", "Two-lane bridge".
	int CardTile = -1;		// The tile whose picture stands for it.
	int CardOverlay = -1;	// Or an overlay's.
	bool Drives = true;		// Vehicles can use it. Said in the tip if not.
};

// Ramps: one click on a slope's or cliff's edge. 'variant' turns through the forms that fit there.
std::vector<Choice> Ramp_Choices(Book const & book);
Plan Ramp(Land const & land, Book const & book, int choice, Place at, int variant, std::vector<Standing> const & standing = {});

// Roads: the way through the points the player has clicked, with curves, junctions, ends and pieces on slopes.
std::vector<Choice> Road_Choices(Book const & book);
Plan Road(Land const & land, Book const & book, int choice, std::vector<Place> const & way, std::vector<Standing> const & standing = {});
Plan Clear_Road(Land const & land, Book const & book, Place at, std::vector<Standing> const & standing = {});

// Bridges: from bank to bank in a straight line. With huts, a repair hut stands at each end if there is room.
std::vector<Choice> Bridge_Choices(Book const & book);
Plan Bridge(Land const & land, Book const & book, int choice, Place from, Place to, bool huts, std::vector<Standing> const & standing = {});
Plan Clear_Bridge(Land const & land, Book const & book, Place at, std::vector<Standing> const & standing = {});

// Tunnels: a mouth in a cliff, and the way under the ground between two mouths. Both ways unless 'one_way'.
std::vector<Choice> Tunnel_Choices(Book const & book);
Plan Tunnel_Mouth(Land const & land, Book const & book, int choice, Place at, std::vector<Standing> const & standing = {});
Plan Tunnel(Land const & land, Book const & book, std::vector<Place> const & way, bool one_way, std::vector<Standing> const & standing = {});
Plan Clear_Tunnel(Land const & land, Book const & book, Place at, std::vector<Standing> const & standing = {});		// The tube alone. The mouths stay.

}
