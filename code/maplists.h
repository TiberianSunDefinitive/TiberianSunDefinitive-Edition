// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "mapvalue.h"

#include <string>
#include <vector>

class MapListsClass : public MapValue::Lists {
public:
	void Read(MapLogic::Map const * map);		// From the running game; waypoints, texts and variables of the map's text on top. Called after every start of the battle and after a change.
	std::vector<MapValue::Item> const & All(MapCatalog::Value kind) const override;

private:
	std::vector<MapValue::Item> ListBuildings, ListUnits, ListInfantry, ListAircraft, ListSuperWeapons;
	std::vector<MapValue::Item> ListWeapons, ListAnimations, ListVoxelAnimations, ListParticles;
	std::vector<MapValue::Item> ListColours, ListColourNames, ListWaypoints, ListTexts;
	std::vector<MapValue::Item> ListSpeech, ListSounds, ListThemes, ListMovies;
	std::vector<MapValue::Item> ListGlobals, ListLocals, ListHouses, ListTechnos;
};

MapLogic::Base Map_Base();						// What the game's files bring, in the engine's order, without the map's own.
bool Map_Lists_Agree(MapLogic::Map const & map, std::string & why);
