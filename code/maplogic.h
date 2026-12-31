// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "maptext.h"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The logic of a map (triggers, tags, teams, task forces, scripts, AI triggers, variables, houses) read from its text and written back to it.
// Only the lines that differ are written; the engine's own writers lose data and are not used.
namespace MapLogic {

enum class Kind {TRIGGER, TAG, TEAM, TASKFORCE, SCRIPT, AI_TRIGGER, VARIABLE, HOUSE, WAYPOINT};

// One event, action or script line as the file has it. Events and actions: [0] what it is, [1] the parameter code, [2] and on the parameters.
// Script lines: [0] what it is, [1] the parameter.
struct Step {
	std::vector<std::string> Slot;

	int Id() const;							// -1 if there is none.
	std::string Get(size_t slot) const;		// Empty if there is none.
	void Set(size_t slot, std::string_view value);

	bool operator==(Step const &) const = default;
};

struct Trigger {
	std::string Id, House, Linked, Name;	// Linked: the trigger that follows; empty for none.
	bool Disabled = false, Easy = true, Medium = true, Hard = true, Inherit = false;
	std::vector<Step> Events, Actions;

	bool operator==(Trigger const &) const = default;
};

struct Tag {
	std::string Id, Name, Trigger;
	int Repeat = 0;							// 0 once, 1 once all it is attached to are done, 2 again and again.

	bool operator==(Tag const &) const = default;
};

struct Member {
	int Count = 1;
	std::string Type;

	bool operator==(Member const &) const = default;
};

struct TaskForce {
	std::string Id, Name;
	int Group = -1;
	std::vector<Member> Members;			// At most MAX_MEMBERS.

	bool operator==(TaskForce const &) const = default;
};

struct Script {
	std::string Id, Name;
	std::vector<Step> Steps;				// At most MAX_STEPS.

	bool operator==(Script const &) const = default;
};

struct AITrigger {
	std::string Id, Name, Team, SecondTeam, House, Object;	// House: a name, <all> or <none>. Empty team or object: none.
	int TechLevel = 0;
	int Condition = -1;
	int Number = 0, Compare = 0;
	std::string Weight, Lowest, Highest;	// As written.
	bool Skirmish = true, BaseDefense = false, Easy = true, Medium = true, Hard = true;
	int Side = 0;
	bool Enabled = true;					// [AITriggerTypesEnable]
	std::string Spare;						// What the engine does not read, kept.

	bool operator==(AITrigger const &) const = default;
};

struct Variable {
	int Index = 0;
	std::string Name;
	int Initial = 0;

	bool operator==(Variable const &) const = default;
};

struct Place {
	int X = -1, Y = -1;

	bool operator==(Place const &) const = default;
};

struct Waypoint {
	int Number = 0;							// 0 to 7 are the starting places, 98 the camera's, 99 where reinforcements come in, 100 is taken by the game.
	Place At;
};

struct CellTag {
	Place At;
	std::string Tag;
};

// A unit, building or tree the map's file places.
struct MapObject {
	std::string Section, Key;				// Units, Infantry, Aircraft, Structures, Terrain.
	std::string House, Type, Tag;			// Tag empty: none. Terrain has neither house nor tag.
	Place At;
	int Spot = -1;							// Infantry: where in the cell.
};

// The house of an event or action whose house was removed. No house of a battle has the number, so nothing answers to it;
// -1 would mean any house.
int constexpr HOUSE_GONE = -2;

int constexpr MAX_TRIGGER_EVENTS = 32, MAX_MEMBERS = 6, MAX_STEPS = 50, MAX_VARIABLES = 500, MAX_NAME = 48;

// What lies under every map: the names the game's own files bring, in the engine's order. Map files count through these before their own.
struct Base {
	std::vector<std::string> Houses, Teams, Scripts, TaskForces, AITriggers;
	std::vector<std::string> TeamsAfterMap;	// [TeamTypesAfterMap]: come after the map's own.
};

struct Row {
	std::string Id, Name;
	std::string House;						// Triggers, teams, AI triggers.
	bool Disabled = false;
};

// Somebody who names a thing. Where: a trigger's event or action or a script's line, counted from 0, otherwise -1.
struct Reference {
	enum class By {TRIGGER_LINK, TRIGGER_EVENT, TRIGGER_ACTION, TRIGGER_HOUSE, TAG, TEAM, SCRIPT, AI_TRIGGER, CELL, OBJECT, HOUSE} From = By::TAG;
	std::string Id;							// Of the one who names it; for a cell or an object its key in the file.
	std::string Section;					// For an object: Units, Infantry, Aircraft, Structures, Terrain.
	int Where = -1;
};

class Map {
public:
	Map(MapText::Document & text, Base const & base) : Text(text), Under(base) {}

	std::vector<Row> List(Kind kind) const;	// The map's own, in the order of the file.
	bool Has(Kind kind, std::string_view id) const;

	std::optional<Trigger> Get_Trigger(std::string_view id) const;
	std::optional<Tag> Get_Tag(std::string_view id) const;
	std::optional<TaskForce> Get_TaskForce(std::string_view id) const;
	std::optional<Script> Get_Script(std::string_view id) const;
	std::optional<AITrigger> Get_AITrigger(std::string_view id) const;
	std::optional<Variable> Get_Variable(int index) const;
	std::vector<Tag> Tags_Of(std::string_view trigger) const;

	// False, and nothing changed, if the engine could not read it back the same.
	bool Put(Trigger const & item);
	bool Put(Tag const & item);
	bool Put(TaskForce const & item);
	bool Put(Script const & item);
	bool Put(AITrigger const & item);
	bool Put(Variable const & item);

	// Teams and houses are sections with many keys; MapCatalog::Team_Fields and House_Fields say which.
	std::string Get_Field(Kind kind, std::string_view id, std::string_view key) const;		// Empty if the file does not say.
	bool Set_Field(Kind kind, std::string_view id, std::string_view key, std::string_view value);	// Empty takes the key out.

	std::string Add(Kind kind, std::string_view name);			// The new id. A trigger comes with its tag. For a variable the index, for a house its name.
	std::string Clone(Kind kind, std::string_view id);			// A trigger with its tag, never with what the old one is attached to.
	bool Rename(Kind kind, std::string_view id, std::string_view name);	// For a house everything that names it follows.
	bool Remove(Kind kind, std::string_view id);				// Whoever names it is left naming nothing; numbers that count past it are put right.
	void Move(Kind kind, std::string_view id, int by);			// Up or down in the list; numbers follow.

	std::vector<Reference> References(Kind kind, std::string_view id) const;

	std::vector<Waypoint> Waypoints() const;					// In the order of their numbers.
	std::optional<Place> Get_Waypoint(int number) const;
	bool Put_Waypoint(int number, Place at);					// Makes it or moves it.
	bool Remove_Waypoint(int number);							// Whoever names it is left naming nothing.
	int Free_Waypoint() const;									// The first free one from 8 on, never 98 to 100.

	std::vector<CellTag> Cell_Tags() const;
	bool Put_Cell_Tag(Place at, std::string_view tag);			// Empty takes it away.
	std::vector<MapObject> Objects() const;
	bool Put_Object_Tag(std::string_view section, std::string_view key, std::string_view tag);	// Empty takes it away.

	// Some places name a thing by its number in the engine's list.
	int Number(Kind kind, std::string_view id) const;			// -1 if there is none.
	std::vector<std::string> Numbered(Kind kind) const;		// The whole list, for many at once. None for variables and waypoints.
	std::string By_Number(Kind kind, int number) const;		// Empty if there is none.

	MapText::Document const & Document() const {return Text;}
	Base const & Below() const {return Under;}

private:
	MapText::Document & Text;
	Base const & Under;
};

// The map being edited: its text, the way back and forth, and whether the file and the battle have the latest state.
class Project {
public:
	explicit Project(std::string bytes = {});

	MapText::Document const & Text() const;
	// Runs the change; false if it changed nothing. 'what' is shown to the player: "Undo: <what>". With 'join' it becomes one
	// step with the change before, under the new name: the cells of one drag, or an item made for the field that names it.
	bool Change(std::string_view what, std::function<void(MapText::Document &)> const & change, bool join = false);

	std::string Undo_Name() const;			// Empty if there is nothing to undo.
	std::string Redo_Name() const;
	bool Undo();
	bool Redo();

	bool Is_Unsaved() const;
	void Mark_Saved();
	bool Is_Ahead_Of_Battle() const;
	void Mark_Battle();

private:
	struct Patch {std::string What; size_t At = 0; std::string Before, After;};

	MapText::Document Now;
	std::vector<Patch> Done, Undone;
	std::string Saved, Battle;
};

}
