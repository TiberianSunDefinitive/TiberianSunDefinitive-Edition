/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "ailog.h"

#include "aipersonality.h"
#include "computerlevel.h"
#include "dbgprint.h"
#include "gamemode.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "scenario.h"
#include "session.h"
#include "team.h"
#include "teamtype.h"
#include "techno.h"
#include "unit.h"
#include "unittype.h"

#include <stdarg.h>
#include <stdio.h>

namespace
{
	constexpr int SLOTS = 32;
	constexpr int CHANNELS = 8;

	int LastValue[SLOTS][CHANNELS];
	bool HasValue[SLOTS][CHANNELS];
	int DueFrame[SLOTS][CHANNELS];
	unsigned SeenHouses[SLOTS];
	int FirstSightFrame[SLOTS];
	int FirstAttackFrame[SLOTS];
	bool Summarised = false;

	int Slot_Of(HouseClass const * house)
	{
		if (house == NULL || (int)house->HeapID < 0 || (int)house->HeapID >= SLOTS) {
			return(-1);
		}
		return((int)house->HeapID);
	}

	char const * Session_Name(void)
	{
		switch (Session.Type) {
			case GAME_NORMAL: return("campaign");
			case GAME_IPX: return("lan");
			case GAME_INTERNET: return("internet");
			case GAME_SKIRMISH: return("skirmish");
			case GAME_WDT: return("tour");
			default: return("other");
		}
	}

	char const * House_Name(int id)
	{
		if (id < 0 || id >= Houses.Count() || Houses[id] == NULL) {
			return("none");
		}
		return((char const *)Houses[id]->IniName);
	}
}

void __cdecl AI_Log(HouseClass const * house, char const * format, ...)
{
	char text[400];
	va_list args;
	va_start(args, format);
	vsnprintf(text, sizeof(text), format, args);
	va_end(args);

	if (house != NULL) {
		DebugString("[AI] f=%d h=%d %s: %s\n", Frame, (int)house->HeapID, (char const *)house->IniName, text);
	} else {
		DebugString("[AI] f=%d: %s\n", Frame, text);
	}
}

bool AI_Log_Changed(HouseClass const * house, int channel, int value)
{
	int const slot = Slot_Of(house);
	if (slot < 0 || channel < 0 || channel >= CHANNELS) {
		return(true);
	}
	if (HasValue[slot][channel] && LastValue[slot][channel] == value) {
		return(false);
	}
	HasValue[slot][channel] = true;
	LastValue[slot][channel] = value;
	return(true);
}

bool AI_Log_Due(HouseClass const * house, int channel, int frames)
{
	int const slot = Slot_Of(house);
	if (slot < 0 || channel < 0 || channel >= CHANNELS) {
		return(false);
	}
	int const last = DueFrame[slot][channel];
	if (last >= 0 && Frame >= last && Frame - last < frames) {
		return(false);
	}
	DueFrame[slot][channel] = Frame;
	return(true);
}

void AI_Log_Match_Start(void)
{
	for (int slot = 0; slot < SLOTS; slot++) {
		for (int channel = 0; channel < CHANNELS; channel++) {
			HasValue[slot][channel] = false;
			DueFrame[slot][channel] = -1;
		}
		SeenHouses[slot] = 0;
		FirstSightFrame[slot] = -1;
		FirstAttackFrame[slot] = -1;
	}
	Summarised = false;

	AI_Log(NULL, "MATCH ruleset %s, mode %s, session %s, scenario %s, houses %d",
		Rulesets::Name(Rulesets::Active()), GameModes::Active().Name, Session_Name(),
		Scen->ScenarioName, Houses.Count());

	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * house = Houses[index];
		if (house == NULL || house->Is_Human_Player() || house->IsObserver || house->Class->IsMultiplayPassive) {
			continue;
		}
		unsigned allies = 0;
		for (int other = 0; other < Houses.Count() && other < SLOTS; other++) {
			if (Houses[other] != house && house->Is_Ally(Houses[other])) {
				allies |= (1u << other);
			}
		}
		AI_Log(house, "MATCH computer: level %s, handicap %d, style %s, IQ %d, credits %d, spawn %d, allies 0x%X, enemy %s",
			Computer_Level_Name(Computer_Level(house->Difficulty)), (int)house->Difficulty,
			AIPersonality::Of(house).Name, house->IQ, house->Available_Money(), house->SpawnWaypoint,
			allies, House_Name(house->Enemy));
	}
}

void AI_Log_Status(HouseClass * house)
{
	if (house == NULL || house->Is_Human_Player() || house->IsObserver || house->IsDefeated) {
		return;
	}
	if ((Frame % 900) != (int)house->HeapID) {
		return;
	}

	int teams = 0;
	int moving = 0;
	int pool = 0;
	for (int index = 0; index < Teams.Count(); index++) {
		TeamClass const * team = Teams[index];
		if (team->House != house) {
			continue;
		}
		teams++;
		if (team->IsMoving) {
			moving++;
		}
		if (team->Class->IsBaseDefense) {
			pool++;
		}
	}

	int harvesters = 0;
	for (int index = 0; index < Units.Count(); index++) {
		UnitClass const * unit = Units[index];
		if (unit->House == house && !unit->IsInLimbo && unit->Class->IsToHarvest) {
			harvesters++;
		}
	}

	AI_Log(house, "AIS credits %d, power %d/%d, buildings %d, units %d, infantry %d, aircraft %d, harvesters %d, factories b%d u%d i%d a%d, enemy %s, teams %d (moving %d, pool %d), building %d, state %d",
		house->Available_Money(), house->Power, house->Drain, house->CurBuildings, house->CurUnits,
		house->CurInfantry, house->CurAircraft, harvesters, house->BuildingFactories, house->UnitFactories,
		house->InfantryFactories, house->AircraftFactories, House_Name(house->Enemy), teams, moving, pool,
		(int)house->BuildStructure, (int)house->State);
}

void AI_Log_First_Sight(HouseClass const * observer, TechnoClass const * seen)
{
	int const slot = Slot_Of(observer);
	int const other = seen != NULL ? Slot_Of(seen->House) : -1;
	if (slot < 0 || other < 0 || (SeenHouses[slot] & (1u << other)) != 0) {
		return;
	}
	SeenHouses[slot] |= (1u << other);
	if (FirstSightFrame[slot] < 0) {
		FirstSightFrame[slot] = Frame;
	}
	Cell const cell = seen->Center_Coord().As_Cell();
	AI_Log(observer, "SEEN first sight of %s: %s at %d,%d", (char const *)seen->House->IniName,
		seen->Class_Of()->Name(), cell.X, cell.Y);
}

void AI_Log_First_Attack(HouseClass const * house)
{
	int const slot = Slot_Of(house);
	if (slot >= 0 && FirstAttackFrame[slot] < 0) {
		FirstAttackFrame[slot] = Frame;
	}
}

void AI_Log_Match_End(void)
{
	if (Summarised) {
		return;
	}
	Summarised = true;

	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * house = Houses[index];
		if (house == NULL || house->IsObserver || house->Class->IsMultiplayPassive) {
			continue;
		}
		int killed = 0;
		for (int other = 0; other < 20; other++) {
			killed += house->UnitsKilled[other] + house->BuildingsKilled[other];
		}
		int const slot = Slot_Of(house);
		AI_Log(house, "SUMMARY %s, defeated %d, killed %d, lost %d units and %d buildings, harvested %u, spent %u, first sight %d, first attack %d",
			house->Is_Human_Player() ? "human" : "computer", house->IsDefeated ? 1 : 0, killed,
			house->UnitsLost, house->BuildingsLost, house->HarvestedCredits, house->CreditsSpent,
			slot >= 0 ? FirstSightFrame[slot] : -1, slot >= 0 ? FirstAttackFrame[slot] : -1);
	}
}
