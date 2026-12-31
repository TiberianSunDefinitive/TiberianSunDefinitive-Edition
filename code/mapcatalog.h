// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include <span>
#include <string_view>

// What the engine knows of events, actions and script lines, and the keys of teams and houses. The tables come from tools/mapeditor/catalog.json.
namespace MapCatalog {

enum class Value {
	NONE, NUMBER, FLOAT_BITS, FRAMES, SECONDS, CREDITS, YESNO,
	HOUSE, TEAM, TRIGGER, TAG, SCRIPT, TASKFORCE, GLOBAL, LOCAL,
	BUILDING, UNIT, INFANTRY, AIRCRAFT, SUPERWEAPON, WEAPON, ANIMATION, VOXEL_ANIMATION, PARTICLE, COLOUR,
	WAYPOINT, WAYPOINT_LETTER, CELL,
	TEXT, SPEECH, SOUND, THEME, MOVIE,
	BUILDING_PROPERTY, ANIMATION_LOOPS, CHOICE,
	NAME, HOUSE_NAME, HOUSE_NAMES, COLOUR_NAME, TECHNO_NAME, CHOICE_NAME		// Only in fields: by name instead of by number.
};

struct Choice {
	int Number;
	char const * Name;						// What the player reads.
	char const * Key = nullptr;				// CHOICE_NAME: what the file has.
};

struct Param {
	int Slot;								// As in MapLogic::Step.
	Value Kind;
	char const * Label;
	char const * Help;
	std::span<Choice const> Choices;
	bool AnyHouse = false, AnyHuman = false;	// HOUSE: -1 and -4 are allowed as well.
	bool Optional = false;
};

struct Entry {
	int Id;
	char const * Name;
	char const * Help;
	std::span<Param const> Params;
	int Code;								// The parameter code that belongs to it; the value may ask for another, see MapValue::Set.
	bool Dead = false;						// Never does anything; offered to nobody, shown if a map has it.
};

struct Field {
	char const * Key;
	char const * Label;
	char const * Help;
	Value Kind;
	char const * Default;					// What the engine takes if the key is missing.
	std::span<Choice const> Choices;
	int Lowest = 0, Highest = 0;			// Both 0: no limit.
	bool Unused = false;					// Read by nobody.
};

std::span<Entry const> Events();
std::span<Entry const> Actions();
std::span<Entry const> Script_Actions();
Entry const * Event(int id);				// Null if there is none.
Entry const * Action(int id);
Entry const * Script_Action(int id);

std::span<Field const> Team_Fields();
std::span<Field const> House_Fields();
std::span<Choice const> AI_Conditions();
std::span<Choice const> AI_Compares();
std::span<Choice const> AI_Sides();
std::span<Choice const> Repeats();

}
