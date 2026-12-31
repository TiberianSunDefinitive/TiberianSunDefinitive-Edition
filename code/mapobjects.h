// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "landplan.h"
#include "mapland.h"
#include "maptext.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Map objects ([Units], [Infantry], [Aircraft], [Structures], [Terrain], [Smudge]), start positions ([Waypoints] 0..7),
// base nodes ([<House>] / [Spawn1..8]), multi-selection property edits, and overlay brushes/lines (Tiberium, veins, walls,
// crates, props). Pure C++20 over MapText::Document and MapLand::Land: untouched entries stay verbatim byte-for-byte.
namespace MapObjects {

using MapLand::Place;

inline constexpr int MAX_HEALTH = 256;				// Read_INI strength scale (unit.cpp:10221, building.cpp:12735).
inline constexpr int MAX_UPGRADES = 3;				// BUILDING_UPGRADE_MAX (building.h:47).
inline constexpr int RANK_ROOKIE = 0;				// VeterancyClass::To_Integer (veteran.cpp:253).
inline constexpr int RANK_VETERAN = 100;
inline constexpr int RANK_ELITE = 200;
inline constexpr int START_COUNT = 8;				// MAX_START_POSITIONS / SPAWN_HOUSE_COUNT (spawnhouse.cpp:13).
inline constexpr int INFANTRY_SPOTS = 5;			// StoppingCoordAbs 0..4 (infantry.cpp:3698).
inline constexpr int TIBERIUM_MAX_STAGE = 11;		// OVERLAYDATA_TIBERIUM_MAX (overlay.hh:534).
inline constexpr int VEIN_SOLID_DATA = 48;			// OVERLAYDATA_FIRST_SOLID_VEIN (overlay.hh:541).
inline constexpr int WALL_FRAME_MASK = 0x0F;		// OVERLAYDATA_WALL_FRAME_MASK (overlay.hh:526).
inline constexpr int SPOTLIGHT_COUNT = 9;			// LIGHT_BEHAVIOR_COUNT (blight.hh:23).
inline constexpr int COMPASS_COUNT = 8;				// 8-way compass headings in Dir256 (0..224 step 32).

enum class Section : std::uint8_t {
	NONE,
	UNITS,
	INFANTRY,
	AIRCRAFT,
	STRUCTURES,
	TERRAIN,
	SMUDGE
};

constexpr char const * Section_Name(Section section) noexcept
{
	switch (section) {
	case Section::UNITS: return "Units";
	case Section::INFANTRY: return "Infantry";
	case Section::AIRCRAFT: return "Aircraft";
	case Section::STRUCTURES: return "Structures";
	case Section::TERRAIN: return "Terrain";
	case Section::SMUDGE: return "Smudge";
	default: return "";
	}
}

Section Section_From_Name(std::string_view name) noexcept;

struct ObjectRef {
	Section Kind = Section::NONE;
	std::string Key;

	bool Valid() const noexcept { return Kind != Section::NONE && !Key.empty(); }
	bool operator==(ObjectRef const &) const = default;
};

constexpr int Compass_Dir(int index) noexcept
{
	int const wrapped = ((index % COMPASS_COUNT) + COMPASS_COUNT) % COMPASS_COUNT;
	return wrapped * 32;
}

constexpr int Nearest_Compass(int dir256) noexcept
{
	int const wrapped = ((dir256 % 256) + 256) % 256;
	return ((wrapped + 16) / 32) % COMPASS_COUNT;
}

constexpr char const * Compass_Label(int index) noexcept
{
	constexpr char const * LABELS[COMPASS_COUNT] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
	return LABELS[((index % COMPASS_COUNT) + COMPASS_COUNT) % COMPASS_COUNT];
}

constexpr char const * Rank_Label(int rank_int) noexcept
{
	if (rank_int >= RANK_ELITE) return "Elite";
	if (rank_int >= RANK_VETERAN) return "Veteran";
	return "Rookie";
}

constexpr int Step_Rank(int rank_int, int delta = 1) noexcept
{
	int cur = rank_int >= RANK_ELITE ? 2 : (rank_int >= RANK_VETERAN ? 1 : 0);
	cur = ((cur + delta) % 3 + 3) % 3;
	return cur == 2 ? RANK_ELITE : (cur == 1 ? RANK_VETERAN : RANK_ROOKIE);
}

constexpr char const * Spotlight_Label(int behavior) noexcept
{
	constexpr char const * LABELS[SPOTLIGHT_COUNT] = {
		"None", "Sweep", "Circle", "Follow", "Hold",
		"Sweep North", "Sweep East", "Sweep South", "Sweep West"
	};
	return (behavior >= 0 && behavior < SPOTLIGHT_COUNT) ? LABELS[behavior] : "None";
}

// Mission names recognised by MissionClass::Mission_From_Name (_mission.cpp:23-48).
inline constexpr std::array<char const *, 17> UNIT_MISSIONS = {
	"Guard", "Area Guard", "Sleep", "Ambush", "Hunt", "Harvest",
	"Sticky", "Harmless", "Move", "Attack", "Patrol", "Retreat",
	"Enter", "Unload", "Capture", "Repair", "Stop"
};

// [Units]: House,Type,Health,X,Y,Facing,Mission,Tag,Rank,Group,OnBridge,Follows,Recruitable,Autocreate (unit.cpp:10130-10315).
struct Unit {
	std::string Key;
	std::string House;
	std::string Type;
	int Health = MAX_HEALTH;
	Place At;
	int Facing = 0;
	std::string Mission = "Guard";
	std::string Tag = "None";
	int Rank = RANK_ROOKIE;
	int Group = -1;
	bool OnBridge = false;
	int Follows = -1;						// 0-based entry index in [Units], or -1 for none (unit.cpp:10250).
	bool Recruitable = true;
	bool Autocreate = true;
	std::vector<std::string> Extra;			// Unknown trailing fields preserved verbatim.

	bool operator==(Unit const &) const = default;
};

// [Infantry]: House,Type,Health,X,Y,Spot,Mission,Facing,Tag,Rank,Group,OnBridge,Recruitable,Autocreate (infantry.cpp:3632-3825).
struct Infantry {
	std::string Key;
	std::string House;
	std::string Type;
	int Health = MAX_HEALTH;
	Place At;
	int Spot = 0;							// Sub-cell 0..4 (StoppingCoordAbs).
	std::string Mission = "Guard";
	int Facing = 0;
	std::string Tag = "None";
	int Rank = RANK_ROOKIE;
	int Group = -1;
	bool OnBridge = false;
	bool Recruitable = true;
	bool Autocreate = true;
	std::vector<std::string> Extra;

	bool operator==(Infantry const &) const = default;
};

// [Aircraft]: House,Type,Health,X,Y,Facing,Mission,Tag,Rank,Group,Recruitable,Autocreate (aircraft.cpp:6184-6345).
struct Aircraft {
	std::string Key;
	std::string House;
	std::string Type;
	int Health = MAX_HEALTH;
	Place At;
	int Facing = 0;
	std::string Mission = "Guard";
	std::string Tag = "None";
	int Rank = RANK_ROOKIE;
	int Group = -1;
	bool Recruitable = true;
	bool Autocreate = true;
	std::vector<std::string> Extra;

	bool operator==(Aircraft const &) const = default;
};

// [Structures]: House,Type,Health,X,Y,Facing,Tag,Sellable,Rebuild,Powered,Upgrades,Spotlight,Upg0,Upg1,Upg2,AIRepairs,Nominal (building.cpp:12600-12875).
struct Structure {
	std::string Key;
	std::string House;
	std::string Type;
	int Health = MAX_HEALTH;
	Place At;
	int Facing = 0;
	std::string Tag = "None";
	bool Sellable = false;
	bool Rebuild = false;
	bool Powered = true;
	int UpgradeCount = 0;
	int Spotlight = 0;						// LightBehaviorType (blight.hh:12-21).
	std::array<std::string, MAX_UPGRADES> Upgrades = {"None", "None", "None"};
	bool AIRepairs = false;
	bool Nominal = false;
	std::vector<std::string> Extra;

	bool operator==(Structure const &) const = default;
};

// [Terrain]: <Y*stride+X>=<Type> (terrain.cpp:1237-1295).
struct Terrain {
	std::string Key;
	Place At;
	std::string Type;

	bool operator==(Terrain const &) const = default;
};

// [Smudge]: <Key>=<Type>,<X>,<Y>,<Data> (smudge.cpp:196-265).
struct Smudge {
	std::string Key;
	std::string Type;
	Place At;
	int Data = 0;

	bool operator==(Smudge const &) const = default;
};

// Base plan node in [<House>] or [Spawn1..8] (base.cpp:448-559).
struct BaseNode {
	std::string House;
	int Index = 0;
	std::string Type;						// Building INI name, or "-1" (defense), "-2" (stop), "-3" (wall).
	Place At;

	bool operator==(BaseNode const &) const = default;
};

// Multiplayer start position in [Waypoints] 0..7.
struct StartPos {
	int Index = 0;							// 0..7 (shown as 1..8 on screen).
	Place At;

	bool operator==(StartPos const &) const = default;
};

// ---- Lossless INI reading & surgical mutations ----

bool Uses_Two_Cell_Format(MapText::Document const & doc) noexcept;

std::vector<Unit> Read_Units(MapText::Document const & doc);
std::vector<Infantry> Read_Infantry(MapText::Document const & doc);
std::vector<Aircraft> Read_Aircraft(MapText::Document const & doc);
std::vector<Structure> Read_Structures(MapText::Document const & doc);
std::vector<Terrain> Read_Terrain(MapText::Document const & doc);
std::vector<Smudge> Read_Smudges(MapText::Document const & doc);

std::optional<Unit> Get_Unit(MapText::Document const & doc, std::string_view key);
std::optional<Infantry> Get_Infantry(MapText::Document const & doc, std::string_view key);
std::optional<Aircraft> Get_Aircraft(MapText::Document const & doc, std::string_view key);
std::optional<Structure> Get_Structure(MapText::Document const & doc, std::string_view key);
std::optional<Terrain> Get_Terrain(MapText::Document const & doc, std::string_view key);
std::optional<Smudge> Get_Smudge(MapText::Document const & doc, std::string_view key);

// Surgical add/update/move/remove. Only the affected entry line changes; all other entries keep their exact bytes.
// Add_* assigns an unused numeric key (or cell key for Terrain) when item.Key is empty, and returns the key written.
std::string Add_Unit(MapText::Document & doc, Unit item);
std::string Add_Infantry(MapText::Document & doc, Infantry item);
std::string Add_Aircraft(MapText::Document & doc, Aircraft item);
std::string Add_Structure(MapText::Document & doc, Structure item);
std::string Add_Terrain(MapText::Document & doc, Terrain item);
std::string Add_Smudge(MapText::Document & doc, Smudge item);

bool Put_Unit(MapText::Document & doc, Unit const & item);
bool Put_Infantry(MapText::Document & doc, Infantry const & item);
bool Put_Aircraft(MapText::Document & doc, Aircraft const & item);
bool Put_Structure(MapText::Document & doc, Structure const & item);

// Moves an existing object to 'to'. For Terrain, the key renames to the new cell and is returned in out_new_ref.
bool Move_Object(MapText::Document & doc, ObjectRef const & ref, Place to, int spot = -1,
	bool on_bridge = false, ObjectRef * out_new_ref = nullptr);
// Removes an existing object. For Units, remaps remaining entries' Follows indices (0-based entry order, unit.cpp:10250).
bool Remove_Object(MapText::Document & doc, ObjectRef const & ref);

// Structure upgrade slot helpers: keep UpgradeCount and Upgrades[0..2] consistent.
bool Add_Structure_Upgrade(MapText::Document & doc, std::string_view key, std::string_view upgrade_type, int max_slots = MAX_UPGRADES);
bool Set_Structure_Upgrade(MapText::Document & doc, std::string_view key, int slot, std::string_view upgrade_type);

// Returns true if setting unit 'entry_index' to follow 'target_index' would create a cycle (unit.cpp:10254).
bool Follows_Creates_Cycle(std::vector<Unit> const & units, int entry_index, int target_index) noexcept;

// [Terrain] / [Smudge] lookup at a single cell (for Remove/Move tools).
std::optional<ObjectRef> Find_Terrain_At(MapText::Document const & doc, Place at);
std::optional<ObjectRef> Find_Smudge_At(MapText::Document const & doc, Place at);

// Start positions ([Waypoints] 0..7).
std::vector<StartPos> Read_Starts(MapText::Document const & doc);
bool Set_Start(MapText::Document & doc, int index, Place at);
bool Remove_Start(MapText::Document & doc, int index);
int Find_Start_At(MapText::Document const & doc, Place at);

// Base plan nodes ([<House>] / [Spawn1..8] NodeCount, PercentBuilt, 000..%03d).
std::vector<std::string> Base_Node_Houses(MapText::Document const & doc);
std::vector<BaseNode> Read_Base_Nodes(MapText::Document const & doc, std::string_view house);
int Get_Percent_Built(MapText::Document const & doc, std::string_view house);
bool Set_Percent_Built(MapText::Document & doc, std::string_view house, int percent);
int Add_Base_Node(MapText::Document & doc, std::string_view house, std::string_view type, Place at, bool enable_mp_nodes = false);
bool Remove_Base_Node(MapText::Document & doc, std::string_view house, int index);

// ---- Multi-selection property aggregation & batch edit ----

template<typename T>
struct Tri {
	bool Present = false;					// At least one selected object has this field.
	bool Mixed = false;						// Selected objects with this field disagree.
	T Value{};

	void Observe(T const & v)
	{
		if (!Present) {
			Present = true;
			Value = v;
		} else if (!Mixed && !(Value == v)) {
			Mixed = true;
		}
	}

	bool operator==(Tri const &) const = default;
};

struct SelectionSummary {
	int Count = 0;
	Section SameSection = Section::NONE;	// Non-NONE when every object comes from one section.
	std::string SameType;					// Non-empty when every object shares one INI type.
	bool HasUnits = false;
	bool HasInfantry = false;
	bool HasAircraft = false;
	bool HasStructures = false;

	Tri<std::string> House;
	Tri<int> Facing;
	Tri<int> Health;
	Tri<int> Rank;
	Tri<std::string> Mission;
	Tri<std::string> Tag;
	Tri<int> Group;
	Tri<bool> OnBridge;
	Tri<int> Follows;
	Tri<bool> Recruitable;
	Tri<bool> Autocreate;
	Tri<bool> Sellable;
	Tri<bool> Rebuild;
	Tri<bool> Powered;
	Tri<bool> AIRepairs;
	Tri<bool> Nominal;
	Tri<int> Spotlight;
	std::array<Tri<std::string>, MAX_UPGRADES> Upgrades;
};

struct PropertyPatch {
	std::optional<std::string> House;
	std::optional<int> Facing;
	std::optional<int> Health;
	std::optional<int> Rank;
	std::optional<std::string> Mission;
	std::optional<std::string> Tag;
	std::optional<int> Group;
	std::optional<bool> OnBridge;
	std::optional<int> Follows;
	std::optional<bool> Recruitable;
	std::optional<bool> Autocreate;
	std::optional<bool> Sellable;
	std::optional<bool> Rebuild;
	std::optional<bool> Powered;
	std::optional<bool> AIRepairs;
	std::optional<bool> Nominal;
	std::optional<int> Spotlight;
	std::array<std::optional<std::string>, MAX_UPGRADES> Upgrades;
};

SelectionSummary Summarize_Selection(MapText::Document const & doc, std::vector<ObjectRef> const & refs);
bool Apply_Property_Patch(MapText::Document & doc, std::vector<ObjectRef> const & refs, PropertyPatch const & patch);

// ---- Pure overlay planners (Tiberium, veins, walls & fences, props & crates) ----

// Because MapClass::Overpass (scenario.cpp:3306, map.cpp:1477) always recomputes each Tiberium cell's
// growth stage from its 8-neighbour count (cell.cpp:4550-4582), brush density controls cell fill sparsity
// (Light ~35%, Medium ~65%, Full 100%), and OverlayData is computed by the same neighbour table so live
// display and fresh loads match cell-for-cell.
enum class TiberiumDensity : std::uint8_t { LIGHT, MEDIUM, FULL };

struct TiberiumBrush {
	int FirstOverlay = 102;					// First overlay ID in TiberiumClass::Overlay variety run.
	int Variety = 20;						// TiberiumClass::Variety count.
	int FrameCount = 12;					// TiberiumClass::FrameCount (max stage = FrameCount - 1).
};

struct WallSpec {
	int OverlayId = -1;						// OverlayType ID of the wall/fence to lay.
	std::vector<int> ConnectWith;			// Additional overlay IDs this wall joins with (e.g. matching gates/walls).
};

// Straight or orthogonal L-shaped wall line between 'from' and 'to' (preferring the longer axis first).
std::vector<Place> Wall_Line_Cells(Place from, Place to);

// Paints Tiberium over 'cells' at 'density' (skipping bridges, walls, water, rock and buildings) and updates
// OverlayData on painted cells and their 8-neighbours to match CellClass::Tiberium_Adjust(false).
LandPlan::Plan Paint_Tiberium(MapLand::Land const & land, std::vector<Place> const & cells,
	TiberiumBrush const & tib, TiberiumDensity density, std::uint32_t seed,
	std::vector<LandPlan::Standing> const & standing = {});

// Clears Tiberium overlays in 'cells' and re-adjusts remaining 8-neighbours' OverlayData.
LandPlan::Plan Clear_Tiberium(MapLand::Land const & land, std::vector<Place> const & cells,
	TiberiumBrush const & tib);

// Paints solid Tiberium veins (VEIN_SOLID_DATA) on flat clear/rough ground.
LandPlan::Plan Paint_Veins(MapLand::Land const & land, std::vector<Place> const & cells,
	int vein_overlay, std::vector<LandPlan::Standing> const & standing = {});

// Lays a wall/fence along Wall_Line_Cells(from, to) and updates 4-bit N/E/S/W connection frames on placed & adjacent wall cells.
LandPlan::Plan Plan_Wall_Line(MapLand::Land const & land, WallSpec const & wall,
	Place from, Place to, std::vector<LandPlan::Standing> const & standing = {});

// Places a single-cell non-bridge overlay (crate, rock, track, drum, pallet, crop).
LandPlan::Plan Place_Overlay(MapLand::Land const & land, int overlay_id, std::uint8_t overlay_data,
	Place at, bool allow_on_slope = false, std::vector<LandPlan::Standing> const & standing = {});

// Clears a non-bridge overlay at 'at'; if it was a wall, updates the 4-bit connection frames of adjacent walls.
LandPlan::Plan Clear_Overlay_At(MapLand::Land const & land, Place at,
	std::vector<int> const & wall_overlays = {});

// ---- Engine live-sync & dialog hooks (implemented by obj-live and obj-pages; zero engine headers needed here) ----

struct LiveSyncReport {
	int Added = 0;
	int Updated = 0;
	int Removed = 0;
	int Smudges = 0;
	bool NeedsReload = false;				// True if changes require Read_Scenario_INI before Play/Step/Mark.
};

void Bind_Live(MapText::Document const & doc);
void Clear_Live_Bindings();
LiveSyncReport Sync_Live(MapText::Document const & doc);
std::vector<ObjectRef> Live_Selected();
void Select_Live(std::vector<ObjectRef> const & refs);
bool Same_Live(MapText::Document const & doc, std::string & first_diff);

void Request_Properties_Dialog();
void Shell_Object_Properties_Page();

}
