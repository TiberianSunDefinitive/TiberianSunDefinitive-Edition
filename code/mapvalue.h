// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "mapcatalog.h"
#include "maplogic.h"

#include <span>
#include <string>
#include <string_view>
#include <vector>

// Between a value in the file and what the player reads and picks.
namespace MapValue {

struct Item {
	int Number = 0;							// As map files count.
	std::string Id;							// As the rules name it.
	std::string Name;						// For the player; may be empty.
};

// What the running game brings: buildings, sounds, films, texts, places on the map. Not the logic, which MapLogic::Map has.
class Lists {
public:
	virtual ~Lists() = default;
	virtual std::vector<Item> const & All(MapCatalog::Value kind) const = 0;	// Empty for kinds it does not know.
};

struct Shown {
	std::string Text;						// "Convoy", "120", "GDI", "Waypoint 14". Empty if nothing is set.
	bool Missing = false;					// It names something that does not exist.
};

struct Choice {
	std::string Raw;						// What goes into the slot or the key.
	std::string Name, Sub;					// Sub: the id or number, quieter.
	bool Now = false;
};

Shown Show(MapLogic::Map const & map, Lists const & lists, MapCatalog::Value kind, std::span<MapCatalog::Choice const> choices, std::string_view raw);
Shown Show(MapLogic::Map const & map, Lists const & lists, MapCatalog::Param const & param, MapLogic::Step const & step);

// Everything that can be picked; empty for plain numbers. The one in force is marked, also if it does not exist (then it stands first, by what the file has).
std::vector<Choice> Choices(MapLogic::Map const & map, Lists const & lists, MapCatalog::Param const & param, MapLogic::Step const & step);
std::vector<Choice> Choices(MapLogic::Map const & map, Lists const & lists, MapCatalog::Field const & field, std::string_view raw);

// Puts a value into its slot, with the parameter code that goes with it and the slots stock maps mirror it in.
void Set(MapCatalog::Entry const & entry, MapCatalog::Param const & param, MapLogic::Step & step, std::string_view raw);
// Makes it an event, action or script line of this kind; parameters that mean the same in both are kept.
enum class Family {EVENT, ACTION, SCRIPT};
MapLogic::Step Make(Family family, int id, MapLogic::Step const * from = nullptr);

// One line for lists: "Reinforcements: Convoy", "Elapsed time: 120 seconds".
std::string Line(MapLogic::Map const & map, Lists const & lists, Family family, MapLogic::Step const & step);

std::string Waypoint_Letters(int number);	// 0 is A. Empty for a negative number.
int Waypoint_Number(std::string_view letters);	// -1 if it is none.

}
