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
#include "aidefend.h"
#include "aiattack.h"
#include "aiarmyctl.h"
#include "aiattackctl.h"
#include "aiknowctl.h"	// know-2430
#include "ailearnctl.h"	// learn-2431
// --- profile-2440 ---
#include "aiprofilectl.h"
// --- end profile-2440 ---
// --- tactics-2441 ---
#include "aitacticsctl.h"
// --- tactics-2441 ---
// --- base-2442 ---
#include "aibasectl.h"
// --- base-2442 end ---

#include "_map.h"
#include "_rules.h"
#include "aipersonality.h"
#include "aisearchctl.h"
#include "aiseat.h"
#include "aiwatch.h"
#include "benchplay.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "computerlevel.h"
#include "dbgprint.h"
#include "gamemode.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "inline.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "team.h"
#include "teamtype.h"
#include "target.h"
#include "techno.h"
#include "unit.h"
#include "unittype.h"

#include <stdarg.h>
#include <stdio.h>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace
{
	constexpr int SLOTS = 32;
	constexpr int CHANNELS = 32;	// channels 0-31 (16-19 profile-2440, 20-23 tactics-2441, 24-27 base-2442)

	int LastValue[SLOTS][CHANNELS];
	bool HasValue[SLOTS][CHANNELS];
	int DueFrame[SLOTS][CHANNELS];
	unsigned SeenHouses[SLOTS];
	unsigned SeenBases[SLOTS];
	int FirstSightFrame[SLOTS];
	int FirstAttackFrame[SLOTS];
	bool Summarised = false;

	// The measurement lines ([Benchmark] AIWatch=yes, benchplay.h): log only, never read by the game.
	constexpr int HARV_EVERY = 150;		// frames between two HARVSTATE lines of a house
	constexpr int HARASS_RADIUS = 25;	// cells from a computer's base within which a fight with a human counts as harassment
	constexpr int HARASS_GAP = 450;		// frames without such a fight that end a harassment span
	struct HitPair
	{
		int By;
		int On;
		bool Base;		// hits on buildings within HARASS_RADIUS of the victim's base only (FIRSTBASEHIT)
		AIWatch::Hit_Window Window;
	};
	std::vector<HitPair> HitPairs;
	std::vector<int> HarvesterHits;		// by * SLOTS + on: pairs whose first hit on a harvester is logged
	AIWatch::Span Harass[SLOTS];
	int LossCount[SLOTS];
	int LossBeyond[SLOTS];
	int CaptureId = -1;		// the object TechnoClass::Captured is about to record as a loss (AI_Log_Capture)

	// Stage 3's measures (log only): spare credits are the money above the fewest credits the house has held so far in
	// the match (for a "new" house its record's minimum, the one its decisions use; for any other the log's own, kept the
	// same way every frame).
	constexpr int SPARE_EVERY = 150;	// frames between two SPARE lines of a computer house
	constexpr int SPARE_RICH = 4000;	// spare credits counted with an idle factory for the summary
	int LowMoney[SLOTS];
	int RichIdleFrames[SLOTS];
	std::vector<int> TeamSizes[SLOTS];	// attack teams sent, their size at the first launch
	// Teams by their address and making frame (log only; a team has no ID): the trigger that made it, and those sent.
	using TeamLogKey = std::pair<void const *, int>;
	std::vector<std::pair<TeamLogKey, std::string>> TeamTriggers;
	std::vector<TeamLogKey> TeamsSent;

	int Slot_Of(HouseClass const * house)
	{
		if (house == NULL || (int)house->HeapID < 0 || (int)house->HeapID >= SLOTS) {
			return(-1);
		}
		return((int)house->HeapID);
	}


	int Spare_Of(HouseClass const * house)
	{
		int const slot = Slot_Of(house);
		int low = AIAttackControl::Low_Money(house);
		if (low < 0 && slot >= 0) {
			low = LowMoney[slot];
		}
		int const money = const_cast<HouseClass *>(house)->Available_Money();
		return(low < 0 ? 0 : std::max(0, money - low));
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

	bool Is_Computer(HouseClass const * house)
	{
		return(house != NULL && !house->Is_Human_Player() && !house->IsObserver && !house->Class->IsMultiplayPassive);
	}

	// Leptons from the house's base: its centre (HouseClass::Center, what the base defence measures its leash against),
	// else its nearest construction yard. -1 and "none" when it has neither.
	int Base_Leptons(HouseClass const * house, Coord const & at, char const * & from)
	{
		if (house->Center != COORD_NONE) {
			from = "center";
			return(::Distance(at, house->Center));
		}
		int best = -1;
		for (int index = 0; index < house->ConYards.Count(); index++) {
			BuildingClass const * yard = house->ConYards[index];
			if (yard == NULL || yard->IsInLimbo) {
				continue;
			}
			int const d = ::Distance(at, yard->Center_Coord());
			if (best < 0 || d < best) {
				best = d;
			}
		}
		from = best < 0 ? "none" : "yard";
		return(best);
	}

	int Cells_Of(int leptons)
	{
		return(leptons < 0 ? -1 : leptons / CELL_LEPTON);
	}

	void Close_Windows(HouseClass const * victim, bool force)
	{
		for (HitPair & pair : HitPairs) {
			if ((victim == NULL || pair.On == (int)victim->HeapID) && pair.Window.Due(Frame, force)) {
				AI_Log(Houses[pair.On], "%s by=%d on=%d byname=%s onname=%s first=%d units=%d", pair.Base ? "FIRSTBASEHITSIZE" : "FIRSTHITSIZE",
					pair.By, pair.On, House_Name(pair.By), House_Name(pair.On), pair.Window.First, pair.Window.Count);
			}
		}
	}

	// The window of the pair (attacker, victim) and kind (any building, or one in the victim's base area), made if new.
	HitPair & Pair_Of(int by, int on, bool base)
	{
		for (HitPair & p : HitPairs) {
			if (p.By == by && p.On == on && p.Base == base) {
				return(p);
			}
		}
		HitPairs.push_back(HitPair{ by, on, base, AIWatch::Hit_Window() });
		return(HitPairs.back());
	}

	void Close_Harass(HouseClass const * house, bool force)
	{
		int const slot = Slot_Of(house);
		int start = 0;
		int end = 0;
		if (slot >= 0 && Harass[slot].Ends(Frame, HARASS_GAP, force, start, end)) {
			AI_Log(house, "HARASSOFF start=%d end=%d frames=%d total=%d spans=%d", start, end, end - start, Harass[slot].Total, Harass[slot].Count);
		}
	}

	// One HARVSTATE line: the house's harvesters and what each is doing (aiwatch.h).
	void Log_Harvesters(HouseClass const * house)
	{
		int count[AIWatch::WORK_COUNT] = {};
		int owned = 0;
		for (int index = 0; index < Units.Count(); index++) {
			UnitClass const * unit = Units[index];
			if (unit == NULL || unit->House != house || !unit->IsActive || unit->Strength <= 0 || !unit->Class->IsToHarvest) {
				continue;
			}
			owned++;
			AIWatch::HarvesterFacts facts{};
			MissionType const mission = unit->Get_Mission();
			TechnoClass const * contact = unit->Contact_With_Whom();
			facts.Harvest = mission == MISSION_HARVEST;
			facts.Docking = mission == MISSION_ENTER || mission == MISSION_UNLOAD ||
				(contact != NULL && contact->RTTI == RTTI_BUILDING && ((BuildingClass const *)contact)->Class->IsRefinery);
			facts.Status = unit->Status;
			facts.Moving = unit->NavCom != NULL;
			facts.ToTiberium = Is_Target_Cell(unit->NavCom) && ((CellClass const *)unit->NavCom)->Land_Type() == LAND_TIBERIUM;
			facts.OnTiberium = !unit->IsInLimbo && Map[unit->Center_Coord().As_Cell()].Land_Type() == LAND_TIBERIUM;
			count[unit->IsInLimbo && !facts.Docking ? AIWatch::IDLE : AIWatch::Harvester_Work(facts)]++;
		}
		AI_Log(house, "HARVSTATE owned=%d working=%d idle=%d field=%d tofield=%d home=%d unload=%d", owned, owned - count[AIWatch::IDLE],
			count[AIWatch::IDLE], count[AIWatch::FIELD], count[AIWatch::TO_FIELD], count[AIWatch::HOME], count[AIWatch::UNLOAD]);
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
		SeenBases[slot] = 0;
		FirstSightFrame[slot] = -1;
		FirstAttackFrame[slot] = -1;
		Harass[slot] = AIWatch::Span();
		LossCount[slot] = 0;
		LossBeyond[slot] = 0;
		LowMoney[slot] = -1;
		RichIdleFrames[slot] = 0;
		TeamSizes[slot].clear();
	}
	TeamTriggers.clear();
	TeamsSent.clear();
	HitPairs.clear();
	HarvesterHits.clear();
	CaptureId = -1;
	Summarised = false;
	AIPersonality::Log_Match_Start();	// styles-2432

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
		if (Slot_Of(house) >= 0) {
			LowMoney[Slot_Of(house)] = house->Available_Money();
		}
		AI_Log(house, "MATCH computer: level %s, handicap %d, style %s, IQ %d, credits %d, spawn %d, allies 0x%X, enemy %s, seat %s",
			Computer_Level_Name(Computer_Level(house->Difficulty)), (int)house->Difficulty,
			AIPersonality::Of(house).Name, house->IQ, house->Available_Money(), house->SpawnWaypoint,
			allies, House_Name(house->Enemy), AISeat::Name(house->AISeat));
		AIPersonality::Log_Table(house);	// styles-2432
	}
}

void AI_Log_Status(HouseClass * house)
{
	if (house != NULL && Benchplay_AI_Watch()) {
		Close_Windows(house, false);
		Close_Harass(house, false);
		if (Is_Computer(house) && !house->IsDefeated && (int)Frame % HARV_EVERY == (int)house->HeapID % HARV_EVERY) {
			Log_Harvesters(house);
		}
	}
	// The log's own minimum of a computer house's credits, every frame (a "new" house's decisions use its record's).
	if (house != NULL && Is_Computer(house) && Slot_Of(house) >= 0) {
		int & low = LowMoney[Slot_Of(house)];
		int const money = house->Available_Money();
		if (low < 0 || money < low) {
			low = std::max(0, money);
		}
	}
	// Spare credits and an idle factory, every 150 frames per computer house (the line with AIWatch, the count always).
	if (house != NULL && Is_Computer(house) && !house->IsDefeated && Slot_Of(house) >= 0 && (int)Frame % SPARE_EVERY == (int)house->HeapID % SPARE_EVERY) {
		int const spare = Spare_Of(house);
		bool const idle = AIAttackControl::Factory_Idle(house);
		if (spare > SPARE_RICH && idle) {
			RichIdleFrames[Slot_Of(house)] += SPARE_EVERY;
		}
		if (Benchplay_AI_Watch()) {
			AI_Log(house, "SPARE credits=%d spare=%d idle=%d factories_u=%d factories_i=%d", house->Available_Money(), spare, idle ? 1 : 0,
				house->UnitFactories, house->InfantryFactories);
			int silos = 0;
			for (int i = 0; i < Buildings.Count(); i++) {
				BuildingClass const * b = Buildings[i];
				if (b->House == house && !b->IsInLimbo && b->Class->Capacity > 0 && !b->Class->IsRefinery) {
					silos++;
				}
			}
			AI_Log(house, "STORE capacity=%d stored=%d credits=%d silos=%d bound=%d", house->Capacity, house->Tiberium.Get_Total_Amount(),
				house->Credits, silos, AIBaseControl::Bound_By_Storage(house) ? 1 : 0);
		}
	}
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

void AI_Log_First_Building(HouseClass const * observer, TechnoClass const * seen)
{
	int const slot = Slot_Of(observer);
	int const other = seen != NULL ? Slot_Of(seen->House) : -1;
	if (slot < 0 || other < 0 || (SeenBases[slot] & (1u << other)) != 0) {
		return;
	}
	// Map decoration such as lamp posts belongs to a house but is nothing it built.
	TechnoTypeClass const * type = seen->Techno_Type_Class();
	if (type == NULL || type->Level < 0) {
		return;
	}
	SeenBases[slot] |= (1u << other);
	Cell const cell = seen->Center_Coord().As_Cell();
	AI_Log(observer, "SEEN first building of %s: %s at %d,%d", (char const *)seen->House->IniName,
		seen->Class_Of()->Name(), cell.X, cell.Y);
}

void AI_Log_First_Attack(HouseClass const * house)
{
	int const slot = Slot_Of(house);
	if (slot >= 0 && FirstAttackFrame[slot] < 0) {
		FirstAttackFrame[slot] = Frame;
	}
}

void AI_Log_Capture(TechnoClass const * victim)
{
	CaptureId = victim != NULL && Benchplay_AI_Watch() ? victim->Fetch_ID() : -1;
}

void AI_Log_Loss(TechnoClass const * victim, TechnoClass const * source)
{
	bool const captured = victim != NULL && CaptureId >= 0 && victim->Fetch_ID() == CaptureId;
	CaptureId = -1;
	if (victim == NULL || !Benchplay_AI_Watch() || victim->House == NULL) {
		return;
	}
	HouseClass const * house = victim->House;
	if (house->IsObserver || house->Class->IsMultiplayPassive) {
		return;
	}
	char const * kind = "unit";
	switch ((RTTIType)victim->RTTI) {
		case RTTI_BUILDING: kind = "building"; break;
		case RTTI_INFANTRY: kind = "infantry"; break;
		case RTTI_AIRCRAFT: kind = "aircraft"; break;
		default: break;
	}
	bool const building = victim->RTTI == RTTI_BUILDING;
	HousesType const hurt = building ? ((BuildingClass const *)victim)->WhoLastHurtMe : HOUSE_NONE;
	AIWatch::LossFacts facts{};
	facts.Building = building;
	facts.Insignificant = victim->TClass != NULL && victim->TClass->IsInsignificant;
	facts.HurtByNone = building && hurt == HOUSE_NONE;
	facts.Captured = captured;
	AIWatch::LossHow const how = AIWatch::Loss_How(facts);
	bool const counted = AIWatch::Loss_Counted(facts);

	char const * from = "none";
	Coord const at = victim->Center_Coord();
	int const leptons = Base_Leptons(house, at, from);
	int by = source != NULL && source->House != NULL ? (int)source->House->HeapID : -1;
	if (by < 0 && building && hurt != HOUSE_NONE && hurt != house->Class->House && (int)hurt != (int)house->HeapID) {
		by = (int)hurt;
	}
	bool const beyond = AIWatch::Beyond_Leash(leptons, Rule->AIOverhaul.DefenceLeash, CELL_LEPTON);
	int const slot = Slot_Of(house);
	if (slot >= 0 && counted && Is_Computer(house)) {
		LossCount[slot]++;
		LossBeyond[slot] += beyond ? 1 : 0;
	}
	Cell const cell = at.As_Cell();
	AI_Log(house, "LOST kind=%s type=%s id=%d at=%d,%d base=%d lep=%d from=%s beyond=%d how=%s counted=%d side=%s by=%d byname=%s killer=%s", kind,
		victim->Class_Of()->Name(), victim->Fetch_ID(), cell.X, cell.Y, Cells_Of(leptons), leptons, from, beyond ? 1 : 0,
		AIWatch::Loss_How_Name(how), counted ? 1 : 0, Is_Computer(house) ? "computer" : "human", by, House_Name(by),
		source != NULL ? source->Class_Of()->Name() : "none");
}

void AI_Log_Hit(TechnoClass const * victim, TechnoClass const * source)
{
	if (victim == NULL || source == NULL || !Benchplay_AI_Watch()) {
		return;
	}
	HouseClass * const on = victim->House;
	HouseClass * const by = source->House;
	if (on == NULL || by == NULL || on == by || on->Is_Ally(by) || on->IsObserver || by->IsObserver ||
			on->Class->IsMultiplayPassive || by->Class->IsMultiplayPassive) {
		return;
	}
	int const by_id = (int)by->HeapID;
	int const on_id = (int)on->HeapID;

	// Harassment: a fight between a human house and a computer house near the computer's base.
	if (on->Is_Human_Player() != by->Is_Human_Player()) {
		HouseClass const * const computer = on->Is_Human_Player() ? by : on;
		HouseClass const * const human = on->Is_Human_Player() ? on : by;
		TechnoClass const * const own = on->Is_Human_Player() ? source : victim;
		char const * from = "none";
		int const leptons = Base_Leptons(computer, own->Center_Coord(), from);
		int const slot = Slot_Of(computer);
		if (slot >= 0 && AIWatch::In_Base_Area(leptons, HARASS_RADIUS, CELL_LEPTON) && Harass[slot].Hit(Frame)) {
			Cell const at = victim->Center_Coord().As_Cell();
			AI_Log(computer, "HARASSON by=%d byname=%s unit=%s id=%d hit=%s at=%d,%d base=%d", (int)human->HeapID, (char const *)human->IniName,
				source->Class_Of()->Name(), source->Fetch_ID(), victim->Class_Of()->Name(), at.X, at.Y, Cells_Of(leptons));
		}
	}

	// The first hit of the attacker's units on a harvester of the victim (what a raider aims at).
	if (victim->RTTI == RTTI_UNIT && ((UnitClass const *)victim)->Class->IsToHarvest && source->Is_Foot()) {
		int const key = by_id * SLOTS + on_id;
		bool known = false;
		for (int k : HarvesterHits) {
			known = known || k == key;
		}
		if (!known) {
			HarvesterHits.push_back(key);
			char const * from = "none";
			Coord const at = victim->Center_Coord();
			int const base = Cells_Of(Base_Leptons(on, at, from));
			Cell const cell = at.As_Cell();
			AI_Log(on, "FIRSTHARV by=%d on=%d byname=%s onname=%s unit=%s id=%d harvester=%d at=%d,%d base=%d", by_id, on_id,
				(char const *)by->IniName, (char const *)on->IniName, source->Class_Of()->Name(), source->Fetch_ID(), victim->Fetch_ID(),
				cell.X, cell.Y, base);
		}
	}

	// The first hit of the attacker's units on a building of the victim, and the units that hit its buildings after it;
	// the same again for buildings within HARASS_RADIUS of the victim's base ("the first attack that reaches your base").
	if (victim->RTTI != RTTI_BUILDING || !source->Is_Foot()) {
		return;
	}
	char const * from = "none";
	Coord const at = victim->Center_Coord();
	int const leptons = Base_Leptons(on, at, from);
	Cell const cell = at.As_Cell();
	if (Pair_Of(by_id, on_id, false).Window.Note(Frame, source->Fetch_ID())) {
		AI_Log(on, "FIRSTHIT by=%d on=%d byname=%s onname=%s unit=%s id=%d building=%s at=%d,%d base=%d", by_id, on_id,
			(char const *)by->IniName, (char const *)on->IniName, source->Class_Of()->Name(), source->Fetch_ID(), victim->Class_Of()->Name(),
			cell.X, cell.Y, Cells_Of(leptons));
	}
	if (AIWatch::In_Base_Area(leptons, HARASS_RADIUS, CELL_LEPTON) && Pair_Of(by_id, on_id, true).Window.Note(Frame, source->Fetch_ID())) {
		AI_Log(on, "FIRSTBASEHIT by=%d on=%d byname=%s onname=%s unit=%s id=%d building=%s at=%d,%d base=%d from=%s", by_id, on_id,
			(char const *)by->IniName, (char const *)on->IniName, source->Class_Of()->Name(), source->Fetch_ID(), victim->Class_Of()->Name(),
			cell.X, cell.Y, Cells_Of(leptons), from);
	}
}

void AI_Log_Team_Made(HouseClass const * house, TeamClass const * team, char const * trigger)
{
	if (house == NULL || team == NULL) {
		return;
	}
	TeamTriggers.emplace_back(TeamLogKey(team, team->CreationFrame), std::string(trigger != NULL ? trigger : "none"));
}


void AI_Log_Team_Sent(TeamClass const * team, bool attack)
{
	if (team == NULL || team->House == NULL || !attack || !Is_Computer(team->House) || ScenarioInit) {
		return;
	}
	TeamLogKey const key(team, team->CreationFrame);
	if (std::find(TeamsSent.begin(), TeamsSent.end(), key) != TeamsSent.end()) {
		return;
	}
	TeamsSent.push_back(key);
	char const * trigger = "none";
	for (auto const & entry : TeamTriggers) {
		if (entry.first == key) {
			trigger = entry.second.c_str();
		}
	}
	int const slot = Slot_Of(team->House);
	if (slot >= 0) {
		TeamSizes[slot].push_back(team->Total);
	}
	AI_Log(team->House, "TEAMSENT team=%s key=%d made=%d size=%d trigger=%s full=%d seat=%s", team->Class->Name(), team->AttackKey, team->CreationFrame, team->Total, trigger,
		team->IsFullStrength ? 1 : 0, AISeat::Name(team->House->AISeat));
}


void AI_Log_Weight(HouseClass const * house, char const * trigger, int from, int to, char const * cause, int destroyed, int lost,
	char const * team, int age)
{
	AI_Log(house, "WEIGHT trigger=%s from=%d to=%d cause=%s destroyed=%d lost=%d team=%s age=%d seat=%s", trigger, from, to, cause, destroyed,
		lost, team, age, house != NULL ? AISeat::Name(house->AISeat) : "none");
}


void AI_Log_Match_End(void)
{
	if (Summarised) {
		return;
	}
	Summarised = true;

	if (Benchplay_AI_Watch()) {
		Close_Windows(NULL, true);
		for (int index = 0; index < Houses.Count(); index++) {
			Close_Harass(Houses[index], true);
		}
	}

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
		AI_Log(house, "SUMMARY %s, defeated %d, killed %d, lost %d units and %d buildings, harvested %u, spent %u, first sight %d, first attack %d, seat %s",
			house->Is_Human_Player() ? "human" : "computer", house->IsDefeated ? 1 : 0, killed,
			house->UnitsLost, house->BuildingsLost, house->HarvestedCredits, house->CreditsSpent,
			slot >= 0 ? FirstSightFrame[slot] : -1, slot >= 0 ? FirstAttackFrame[slot] : -1,
			house->Is_Human_Player() ? "none" : AISeat::Name(house->AISeat));

		// The search of a new computer house (aisearchctl.h): bases found, starts checked, scouts sent and lost.
		char search[512];
		AISearchControl::Summary(house, search, (int)sizeof(search));
		if (search[0] != '\0') {
			AI_Log(house, "%s", search);
		}
		AIDefend::Log_Summary(house);
		AIPersonality::Log_Summary(house);	// styles-2432
		if (slot >= 0 && Is_Computer(house)) {
			int const median = AIAttack::Median(TeamSizes[slot]);
			char attack[256];
			AIAttackControl::Summary(house, attack, (int)sizeof(attack));
			AI_Log(house, "ATTACKSUM sent=%d median_size=%d rich_idle_frames=%d%s%s", (int)TeamSizes[slot].size(), median, RichIdleFrames[slot],
				attack[0] != '\0' ? " " : "", attack);
			char army[512];
			AIArmyControl::Summary(house, army, (int)sizeof(army));
			if (army[0] != '\0') {
				AI_Log(house, "ARMYSUM %s", army);
			}
			AIKnowControl::Log_Match_End(house);	// know-2430: KNOWSUM
			// learn-2431: what stage 6 learned within the match.
			char learn[512];
			AILearnControl::Summary(house, learn, (int)sizeof(learn));
			if (learn[0] != '\0') {
				AI_Log(house, "LEARNSUM %s", learn);
			}
			// --- profile-2440 ---
			AIProfileControl::Log_Match_End(house);
			// --- end profile-2440 ---
			// --- tactics-2441 ---
			char tactics[512];
			AITacticsControl::Summary(house, tactics, (int)sizeof(tactics));
			if (tactics[0] != '\0') {
				AI_Log(house, "TACTSUM %s", tactics);
			}
			// --- tactics-2441 ---
			// --- base-2442 ---
			AIBaseControl::Log_Match_End(house);
			// --- base-2442 end ---
		}
		if (Benchplay_AI_Watch() && slot >= 0 && Is_Computer(house)) {
			AI_Log(house, "WATCHSUM lost=%d lost_beyond_leash=%d harass_frames=%d harass_spans=%d", LossCount[slot], LossBeyond[slot],
				Harass[slot].Total, Harass[slot].Count);
		}
	}
}
