/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "aiknowctl.h"

#include "_map.h"
#include "_rules.h"
#include "aiarmy.h"
#include "aibase.h"
#include "aifix.h"
#include "aiknow.h"
#include "ailog.h"
#include "aimemory.h"
#include "aitacticsctl.h"	// tactics-2441
#include "aivision.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "map.h"
#include "rules.h"
#include "session.h"
#include "team.h"
#include "teamtype.h"
#include "techno.h"
#include "techtype.h"

#include <algorithm>
#include <vector>

/*
 * Simulation code for "new" houses only. Whole numbers, no random numbers. Objects are walked in the order of the
 * game's lists, a house's look in the order its vision pass meets the objects.
 */
namespace
{
	// One group of a look: objects of one kind and owner in one 6-cell square, merged into one sighting.
	struct Group
	{
		int Kind = AISight::KIND_NONE;
		int Owner = -1;
		int Square = -1;
		int SumX = 0;
		int SumY = 0;
		int Count = 0;
		int Strength = 0;
		int BestRisk = -1;
		int Type = -1;
		int Object = -1;
	};

	struct HouseState
	{
		AIKnow::Record Record;
		uint32_t SightDigest = 0;
		uint32_t KnowDigest = 0;
		bool SightDirty = false;
		bool KnowDirty = false;
		bool Looking = false;				// a look of a house where stage 5 runs is open (Begin_Look to End_Look; never spans a save)
		std::vector<Group> Groups;			// the open look; never saved, never kept past End_Look

		// Log only: never read by a decision.
		int LogSightings = 0;
		int LogShots = 0;
		int LogOwnsHeld = 0;
		int LogPowerHeld = 0;
		int LogMoneyHeld = 0;
		int LogAims = 0;
		int LogTeamLeads = 0;
		int LogTeamGiveUps = 0;
		int LogDanger = 0;
		int LogLimpets = 0;
		int LogScoutDeaths = 0;
	};

	HouseState States[AIKnow::SLOTS];

	int Slot_Of(HouseClass const * house)
	{
		if (house == NULL) {
			return(-1);
		}
		int const slot = (int)house->HeapID;
		return(slot >= 0 && slot < AIKnow::SLOTS && slot < AIVision::HOUSE_SLOTS ? slot : -1);
	}

	HouseState * State_Of(HouseClass const * house)
	{
		int const slot = Slot_Of(house);
		return(slot >= 0 ? &States[slot] : NULL);
	}

	AIKnow::Values const & Values(void)
	{
		return(Rule->Know);
	}

	void Sight_Changed(HouseState & state) { state.SightDirty = true; }
	void Know_Changed(HouseState & state) { state.KnowDirty = true; }

	// The object kind of a type: 1 soldier, 2 vehicle, 3 aircraft, 4 structure, 0 anything else.
	int Object_Kind(TechnoTypeClass const * type)
	{
		if (type == NULL) {
			return(0);
		}
		switch (type->RTTI) {
			case RTTI_INFANTRYTYPE: return(1);
			case RTTI_UNITTYPE: return(2);
			case RTTI_AIRCRAFTTYPE: return(3);
			case RTTI_BUILDINGTYPE: return(4);
			default: return(0);
		}
	}

	bool Is_Enemy_Object(TechnoClass const * object, HouseClass const * house)
	{
		return(object != NULL && object->House != NULL && object->House != house
			&& AIArmy::Enemy_Owner(house->Is_Ally(object->House), object->House->Class != NULL && object->House->Class->IsMultiplayPassive, Session.Type == GAME_NORMAL));
	}

	Cell Cell_Of(TechnoClass const * object)
	{
		return(object->Center_Coord().As_Cell());
	}

	// The SGHT record: the sightings list.
	void Write_Sight(HouseClass const * house, AIBlock::Writer & out)
	{
		HouseState const * state = State_Of(house);
		AISight::Write(state != NULL ? state->Record.Sightings : AISight::List{}, out);
	}

	void Read_Sight(HouseClass * house, AIBlock::Reader & in)
	{
		HouseState * state = State_Of(house);
		if (state != NULL) {
			AISight::Read(state->Record.Sightings, in);
			Sight_Changed(*state);
		}
	}

	void Clear_Sight(HouseClass * house)
	{
		HouseState * state = State_Of(house);
		if (state != NULL) {
			state->Record.Sightings = AISight::List{};
			state->Groups.clear();
			state->Looking = false;
			state->SightDigest = 0;
			state->SightDirty = false;
			state->LogSightings = state->LogShots = state->LogScoutDeaths = 0;
		}
	}

	uint32_t Digest_Sight(HouseClass const * house)
	{
		HouseState * state = State_Of(house);
		if (state == NULL) {
			return(0);
		}
		if (state->SightDirty) {
			state->SightDigest = AISight::Digest(state->Record.Sightings);
			state->SightDirty = false;
		}
		return(state->SightDigest);
	}

	// The KNOW record: the places, what it saw each enemy own, the power and money evidence.
	void Write_Know(HouseClass const * house, AIBlock::Writer & out)
	{
		HouseState const * state = State_Of(house);
		AIKnow::Write(state != NULL ? state->Record : AIKnow::Record{}, out);
	}

	void Read_Know(HouseClass * house, AIBlock::Reader & in)
	{
		HouseState * state = State_Of(house);
		if (state != NULL) {
			AIKnow::Read(state->Record, in);
			Know_Changed(*state);
		}
	}

	void Clear_Know(HouseClass * house)
	{
		HouseState * state = State_Of(house);
		if (state != NULL) {
			AISight::List const keep = state->Record.Sightings;
			state->Record = AIKnow::Record{};
			state->Record.Sightings = keep;
			state->KnowDigest = 0;
			state->KnowDirty = false;
			state->LogOwnsHeld = state->LogPowerHeld = state->LogMoneyHeld = state->LogAims = 0;
			state->LogTeamLeads = state->LogTeamGiveUps = state->LogDanger = state->LogLimpets = 0;
		}
	}

	uint32_t Digest_Know(HouseClass const * house)
	{
		HouseState * state = State_Of(house);
		if (state == NULL) {
			return(0);
		}
		if (state->KnowDirty) {
			state->KnowDigest = AIKnow::Digest(state->Record);
			state->KnowDirty = false;
		}
		return(state->KnowDigest);
	}

	bool const Registered = AIMemory::Register({ AIBlock::Tag('S', 'G', 'H', 'T'), Write_Sight, Read_Sight, Clear_Sight, Digest_Sight })
		&& AIMemory::Register({ AIBlock::Tag('K', 'N', 'O', 'W'), Write_Know, Read_Know, Clear_Know, Digest_Know });

	char const * Kind_Name(int kind)
	{
		switch (kind) {
			case AISight::KIND_INFANTRY: return("infantry");
			case AISight::KIND_VEHICLE: return("vehicle");
			case AISight::KIND_AIRCRAFT: return("aircraft");
			case AISight::KIND_BUILDING: return("building");
			case AISight::KIND_DEFENCE: return("defence");
			case AISight::KIND_SHOT: return("shot");
			case AISight::KIND_SCOUT_DEATH: return("scout_death");
			default: return("none");
		}
	}

	// Adds one look to the list and logs a new entry.
	void Note_Sighting(HouseClass const * house, HouseState & state, AISight::Sighting const & look)
	{
		size_t const before = state.Record.Sightings.Items.size();
		int const at = AISight::Note(state.Record.Sightings, look, Values().Sight);
		Sight_Changed(state);
		bool const fresh = state.Record.Sightings.Items[at].First == look.Frame && (state.Record.Sightings.Items.size() > before
			|| (int)state.Record.Sightings.Items.size() >= std::max(1, Values().Sight.Max));
		if (fresh) {
			state.LogSightings++;
			AI_Log(house, "KNOW sighting kind=%s owner=%d at=%d,%d strength=%d count=%d object=%d entries=%d", Kind_Name(look.Kind), look.Owner,
				look.X, look.Y, look.Strength, look.Count, look.Object, (int)state.Record.Sightings.Items.size());
		}
	}

	// Where the house last saw the object: the later of its sighting and its shot (fix round M3); NULL if neither.
	AISight::Place const * Last_Place(HouseState const & state, int object)
	{
		return(AISight::Latest(AISight::Find(state.Record.Seen, object), AISight::Find(state.Record.Fired, object)));
	}

	// The house forgets where it last saw the object: a team stood there and it was gone, or could not get there.
	void Forget_Place(HouseState & state, int object)
	{
		bool const seen = AISight::Remove(state.Record.Seen, object);
		bool const fired = AISight::Remove(state.Record.Fired, object);
		if (seen || fired) {
			Know_Changed(state);
		}
	}

	// The enemy house the AI trigger asks about, as a slot of the record; -1 if none.
	int Enemy_Slot(HouseClass const * enemy)
	{
		return(Slot_Of(enemy));
	}
}


bool AIKnowControl::Runs(HouseClass const * house)
{
	return(Registered && State_Of(house) != NULL && Values().Know && AIVision::Governs(house) && AIFix::New_Search(house));
}


AISight::List const * AIKnowControl::Sightings(HouseClass const * house)
{
	return(Runs(house) ? &State_Of(house)->Record.Sightings : NULL);
}


void AIKnowControl::Begin_Look(HouseClass const * house)
{
	HouseState * state = State_Of(house);
	if (state == NULL) {
		return;
	}
	state->Groups.clear();
	state->Looking = Runs(house);
}


void AIKnowControl::Note_Seen(HouseClass const * house, TechnoClass const * object)
{
	HouseState * state = State_Of(house);
	if (state == NULL || !state->Looking || !Is_Enemy_Object(object, house) || object->TClass == NULL) {
		return;
	}
	AITacticsControl::Note_Seen_Enemy(house, object);	// tactics-2441: latches SeenNodMask when Nod tech is seen.
	AIKnow::Values const & values = Values();
	AIKnow::Record & record = state->Record;
	int const owner = Slot_Of(object->House);
	Cell const cell = Cell_Of(object);
	TechnoTypeClass const * type = object->TClass;
	int const object_kind = Object_Kind(type);
	int const key = AISight::Type_Key(object_kind, type->Fetch_Heap_ID());
	bool const structure = object_kind == 4;

	// What it saw the enemy own; an object that changed hands moves to its new owner.
	if (owner >= 0) {
		int const storage = structure ? std::max(0, (int)type->Capacity) : 0;
		if (AIKnow::Note_Owned(record.Seen_Owned, AIKnow::Owned{ object->ID, owner, key, storage })) {
			Know_Changed(*state);
		}
	}

	// Where it is in sight now.
	if (!structure && AISight::Set(record.Seen, AISight::Place{ object->ID, owner, cell.X, cell.Y, (int)Frame })) {
		Know_Changed(*state);
	}

	// A structure that needs power, seen while its owner's power is short, stands dark.
	if (structure && owner >= 0) {
		BuildingClass const * building = static_cast<BuildingClass const *>(object);
		if (building->Class->Drain > 0 && object->House->Power_Output() < object->House->Power_Drain() && record.DarkAt[owner] != (int)Frame) {
			if (record.DarkAt[owner] < 0 || (int)Frame - record.DarkAt[owner] > values.DarkFrames) {
				AI_Log(house, "KNOW dark owner=%d at=%d,%d building=%s", owner, cell.X, cell.Y, type->Name());
			}
			record.DarkAt[owner] = (int)Frame;
			Know_Changed(*state);
		}
	}

	bool const garrison_firing = structure && static_cast<BuildingClass const *>(object)->Is_Garrison_Firing();
	int kind = AISight::KIND_NONE;
	switch (object_kind) {
		case 1: kind = AISight::KIND_INFANTRY; break;
		case 2: kind = AISight::KIND_VEHICLE; break;
		case 3: kind = AISight::KIND_AIRCRAFT; break;
		case 4: kind = AIBase::Building_Is_Armed(object->Is_Weapon_Equipped(), garrison_firing)
			? AISight::KIND_DEFENCE : AISight::KIND_BUILDING; break;
		default: return;
	}
	int const square = AIVision::Sector_At(cell.X, cell.Y);
	Group * group = NULL;
	for (Group & item : state->Groups) {
		if (item.Kind == kind && item.Owner == owner && item.Square == square) {
			group = &item;
			break;
		}
	}
	if (group == NULL) {
		state->Groups.push_back(Group{});
		group = &state->Groups.back();
		group->Kind = kind;
		group->Owner = owner;
		group->Square = square;
	}
	int occ_risk = 0;
	if (garrison_firing) {
		BuildingClass const * building = static_cast<BuildingClass const *>(object);
		for (ObjectClass const * occ = building->Cargo.Attached_Object(); occ != NULL; occ = occ->Next) {
			if (occ->Is_Techno()) {
				TechnoClass const * t = static_cast<TechnoClass const *>(occ);
				if (t->TClass != NULL) {
					occ_risk += std::max(0, (int)t->TClass->Risk);
				}
			}
		}
	}
	int const risk = structure
		? AIBase::Building_Danger_Risk(type->Risk, occ_risk, garrison_firing)
		: std::max(0, (int)type->Risk);
	group->SumX += cell.X;
	group->SumY += cell.Y;
	group->Count++;
	group->Strength += risk;
	if (risk > group->BestRisk) {
		group->BestRisk = risk;
		group->Type = key;
		group->Object = object->ID;
	}
}


void AIKnowControl::End_Look(HouseClass const * house)
{
	HouseState * state = State_Of(house);
	if (state == NULL || !state->Looking) {
		return;
	}
	state->Looking = false;
	for (Group const & group : state->Groups) {
		AISight::Sighting look;
		look.Kind = group.Kind;
		look.Owner = group.Owner;
		look.X = group.SumX / std::max(1, group.Count);
		look.Y = group.SumY / std::max(1, group.Count);
		look.Frame = (int)Frame;
		look.Strength = group.Strength;
		look.Count = group.Count;
		look.Type = group.Type;
		look.Object = group.Object;
		Note_Sighting(house, *state, look);
	}
	state->Groups.clear();

	AIKnow::Values const & values = Values();
	if (AISight::Expire(state->Record.Seen, (int)Frame - values.PlaceFrames) > 0) {
		Know_Changed(*state);
	}
	if (AISight::Expire(state->Record.Fired, (int)Frame - values.ShotFrames) > 0) {
		Know_Changed(*state);
	}
}


bool AIKnowControl::Note_Attacker(TechnoClass const * attacker, HouseClass const * victim)
{
	HouseState * state = State_Of(victim);
	if (state == NULL || attacker == NULL || !Is_Enemy_Object(attacker, victim) || !Values().Shot || !Runs(victim)) {
		return(false);
	}
	Cell const cell = Cell_Of(attacker);
	int const owner = Slot_Of(attacker->House);
	TechnoTypeClass const * type = attacker->TClass;

	AISight::Sighting look;
	look.Kind = AISight::KIND_SHOT;
	look.Owner = owner;
	look.X = cell.X;
	look.Y = cell.Y;
	look.Frame = (int)Frame;
	look.Strength = type != NULL ? std::max(0, type->Risk) : 0;
	look.Count = 1;
	look.Type = type != NULL ? AISight::Type_Key(Object_Kind(type), type->Fetch_Heap_ID()) : -1;
	look.Object = attacker->ID;
	Note_Sighting(victim, *state, look);

	// A structure that fired stands where it fired: the game marks it as found, as before.
	if (attacker->RTTI == RTTI_BUILDING) {
		return(false);
	}
	bool const fresh = AISight::Find(state->Record.Fired, attacker->ID) == NULL;
	if (AISight::Set(state->Record.Fired, AISight::Place{ attacker->ID, owner, cell.X, cell.Y, (int)Frame })) {
		Know_Changed(*state);
	}
	if (fresh) {
		state->LogShots++;
		AI_Log(victim, "KNOW shot_from id=%d owner=%d at=%d,%d type=%s known_while_within=%d", attacker->ID, owner, cell.X, cell.Y,
			type != NULL ? type->Name() : "none", Values().ShotCells);
	}
	return(true);
}


bool AIKnowControl::Fired_Known(TechnoClass const * object, HouseClass const * by)
{
	HouseState const * state = State_Of(by);
	// Only a house where stage 5 runs ever fills Fired, and Fired is saved: no unsaved flag decides here (fix round B1).
	if (state == NULL || state->Record.Fired.empty() || object == NULL) {
		return(false);
	}
	AISight::Place const * place = AISight::Find(state->Record.Fired, object->ID);
	if (place == NULL) {
		return(false);
	}
	Cell const cell = Cell_Of(object);
	AIKnow::Values const & values = Values();
	return(AISight::Fired_Known(*place, cell.X, cell.Y, (int)Frame, values.ShotCells, values.ShotFrames));
}


void AIKnowControl::Note_Gone(TechnoClass const * object)
{
	if (object == NULL) {
		return;
	}
	// Called from the TechnoClass destructor: members and the type only, no virtual call on the object. The owner and
	// the type are read only once a record is found to hold the object.
	for (int slot = 0; slot < AIKnow::SLOTS; slot++) {
		HouseState & state = States[slot];
		AIKnow::Record & record = state.Record;
		if (record.Seen_Owned.empty() && record.Seen.empty() && record.Fired.empty()) {
			continue;
		}
		bool const owned = AIKnow::Forget_Owned(record.Seen_Owned, object->ID);
		bool const seen = AISight::Remove(record.Seen, object->ID);
		bool const fired = AISight::Remove(record.Fired, object->ID);
		if (owned || seen || fired) {
			Know_Changed(state);
		}
		if (!owned) {
			continue;
		}
		TechnoTypeClass const * type = object->TClass;
		bool const plant = type != NULL && type->RTTI == RTTI_BUILDINGTYPE && static_cast<BuildingTypeClass const *>(type)->Power > 0;
		int const owner = plant ? Slot_Of(object->House) : -1;
		// A power plant it had in sight as it fell: seen destroyed.
		if (plant && owner >= 0 && owner != slot && Rule != NULL) {
			int const mark = AIVision::Mark_Frame(object, slot);
			if (mark >= 0 && (int)Frame - mark <= Values().SeenDying) {
				record.PlantLostAt[owner] = (int)Frame;
				AI_Log(slot < Houses.Count() ? Houses[slot] : NULL, "KNOW plant_lost owner=%d id=%d", owner, object->ID);
			}
		}
	}
}


void AIKnowControl::Note_Scout_Died(HouseClass const * house, int x, int y, int object)
{
	HouseState * state = State_Of(house);
	if (state == NULL || !Runs(house)) {
		return;
	}
	AISight::Sighting look;
	look.Kind = AISight::KIND_SCOUT_DEATH;
	look.X = x;
	look.Y = y;
	look.Frame = (int)Frame;
	look.Count = 1;
	look.Object = object;
	state->LogScoutDeaths++;
	Note_Sighting(house, *state, look);
}


bool AIKnowControl::Enemy_Owns(HouseClass const * house, HouseClass const * enemy, TechnoTypeClass const * type, int condition, int number, bool & result)
{
	HouseState * state = State_Of(house);
	if (state == NULL || !Values().Owned || !Runs(house)) {
		return(false);
	}
	int const owner = Enemy_Slot(enemy);
	int count = 0;
	if (type != NULL && owner >= 0) {
		count = AIKnow::Count_Owned(state->Record.Seen_Owned, owner, AISight::Type_Key(Object_Kind(type), type->Fetch_Heap_ID()));
	}
	result = AIKnow::Compare(condition, count, number);
	// Log only: what the game's own count would have answered.
	if (type != NULL && enemy != NULL && !result) {
		int real = 0;
		int const id = type->Fetch_Heap_ID();
		switch (type->RTTI) {
			case RTTI_BUILDINGTYPE: real = const_cast<HouseClass *>(enemy)->ABQuantity.Value(id); break;
			case RTTI_UNITTYPE: real = const_cast<HouseClass *>(enemy)->AUQuantity.Value(id); break;
			case RTTI_INFANTRYTYPE: real = const_cast<HouseClass *>(enemy)->AIQuantity.Value(id); break;
			case RTTI_AIRCRAFTTYPE: real = const_cast<HouseClass *>(enemy)->AAQuantity.Value(id); break;
			default: break;
		}
		if (AIKnow::Compare(condition, real, number)) {
			state->LogOwnsHeld++;
			if (AI_Log_Due(house, 12, 450)) {
				AI_Log(house, "KNOW owns_held type=%s owner=%d seen=%d real=%d cond=%d number=%d held=%d", type->Name(), owner, count, real,
					condition, number, state->LogOwnsHeld);
			}
		}
	}
	return(true);
}


bool AIKnowControl::Enemy_Power(HouseClass const * house, HouseClass const * enemy, bool red, bool & result)
{
	HouseState * state = State_Of(house);
	if (state == NULL || !Values().PowerMoney || !Runs(house)) {
		return(false);
	}
	int const owner = Enemy_Slot(enemy);
	result = red ? AIKnow::Power_Red(state->Record, owner, (int)Frame, Values()) : AIKnow::Power_Yellow(state->Record, owner, (int)Frame, Values());
	if (enemy != NULL && !result) {
		HouseClass * real = const_cast<HouseClass *>(enemy);
		int const spare = real->Power_Output() - real->Power_Drain();
		if (red ? spare < 0 : spare < 100) {
			state->LogPowerHeld++;
			if (AI_Log_Due(house, 13, 450)) {
				AI_Log(house, "KNOW power_held which=%s owner=%d real_spare=%d held=%d", red ? "red" : "yellow", owner, spare, state->LogPowerHeld);
			}
		}
	}
	return(true);
}


bool AIKnowControl::Enemy_Money(HouseClass const * house, HouseClass const * enemy, int condition, int number, bool & result)
{
	HouseState * state = State_Of(house);
	if (state == NULL || !Values().PowerMoney || !Runs(house)) {
		return(false);
	}
	int const owner = Enemy_Slot(enemy);
	int const money = owner >= 0 ? AIKnow::Money_Seen(state->Record.Seen_Owned, owner, Values().MoneyPerBail) : 0;
	result = AIKnow::Compare(condition, money, number);
	if (enemy != NULL && result != AIKnow::Compare(condition, const_cast<HouseClass *>(enemy)->Available_Money(), number)) {
		state->LogMoneyHeld++;
		if (AI_Log_Due(house, 14, 450)) {
			AI_Log(house, "KNOW money owner=%d seen_storage_money=%d real=%d cond=%d number=%d answer=%d", owner, money,
				const_cast<HouseClass *>(enemy)->Available_Money(), condition, number, result ? 1 : 0);
		}
	}
	return(true);
}


bool AIKnowControl::Last_Seen_Cell(HouseClass const * house, TechnoClass const * object, Cell & cell)
{
	HouseState const * state = State_Of(house);
	if (state == NULL || object == NULL || object->RTTI == RTTI_BUILDING || !Values().LastSeen || !Runs(house)) {
		return(false);
	}
	AISight::Place const * place = Last_Place(*state, object->ID);
	cell = place != NULL ? Cell((short)place->X, (short)place->Y) : CELL_NONE;
	return(true);
}


bool AIKnowControl::Aim_Cell(HouseClass const * house, TechnoClass const * target, Cell & cell)
{
	if (!Last_Seen_Cell(house, target, cell)) {
		return(false);
	}
	HouseState * state = State_Of(house);
	AISight::Place const * place = Last_Place(*state, target->ID);
	Cell const now = Cell_Of(target);
	state->LogAims++;
	AI_Log(house, "KNOW aim id=%d last_seen=%d,%d frame=%d now_at=%d,%d%s", target->ID, place != NULL ? place->X : -1, place != NULL ? place->Y : -1,
		place != NULL ? place->Frame : -1, now.X, now.Y, place != NULL ? "" : " no_place_no_fire");
	return(true);
}


bool AIKnowControl::Danger(HouseClass const * house, Cell const & cell, int & danger)
{
	HouseState * state = State_Of(house);
	if (state == NULL || !Values().Danger || !Runs(house)) {
		return(false);
	}
	AIKnow::Values const & values = Values();
	danger = AISight::Danger_Near(state->Record.Sightings, AISight::MASK_UNITS | AISight::Mask(AISight::KIND_SHOT), cell.X, cell.Y,
		values.DangerCells, (int)Frame, values.DangerFrames);
	// Armed structures it has found stay where they are: their danger does not fade.
	int const slot = Slot_Of(house);
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * building = Buildings[index];
		if (building == NULL || !building->IsActive || building->IsInLimbo || !Is_Enemy_Object(building, house)
			|| !AIVision::Mark_Ever_Seen(building, slot) || building->Class->Risk <= 0) {
			continue;
		}
		Cell const at = Cell_Of(building);
		if (AISight::Cell_Distance(at.X, at.Y, cell.X, cell.Y) <= values.DangerCells) {
			danger += building->Class->Risk;
		}
	}
	state->LogDanger++;
	return(true);
}


bool AIKnowControl::Found_Base_Center(HouseClass const * house, HouseClass const * enemy, Cell & cell, bool & found)
{
	HouseState * state = State_Of(house);
	if (state == NULL || !Values().Limpet || !Runs(house)) {
		return(false);
	}
	int const slot = Slot_Of(house);
	int sumx = 0;
	int sumy = 0;
	int count = 0;
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * building = Buildings[index];
		if (building == NULL || building->House != enemy || !building->IsActive || building->IsInLimbo || !AIVision::Mark_Ever_Seen(building, slot)) {
			continue;
		}
		Cell const at = Cell_Of(building);
		sumx += at.X;
		sumy += at.Y;
		count++;
	}
	found = count > 0;
	if (found) {
		cell = Cell((short)(sumx / count), (short)(sumy / count));
	}
	state->LogLimpets++;
	AI_Log(house, "KNOW limpet enemy=%d found=%d structures=%d at=%d,%d", Slot_Of(enemy), found ? 1 : 0, count, found ? cell.X : -1, found ? cell.Y : -1);
	return(true);
}


bool AIKnowControl::Team_Target(TeamClass & team, FootClass const * leader, bool picked)
{
	HouseClass const * house = team.House;
	HouseState * state = State_Of(house);
	AbstractClass * target = team.MissionTarget;
	if (state == NULL || leader == NULL || target == NULL || !target->Is_Techno() || target->RTTI == RTTI_BUILDING || !Values().LastSeen || !Runs(house)) {
		return(false);
	}
	TechnoClass const * techno = static_cast<TechnoClass const *>(target);
	if (!Is_Enemy_Object(techno, house) || (team.Target != NULL && team.Target != target)) {
		// Not an enemy unit, or the team answers something else first (Took_Damage): the step goes on as before.
		return(false);
	}
	AIKnow::Values const & values = Values();
	int const mark = AIVision::Mark_Frame(techno, Slot_Of(house));
	if (mark >= 0 && (int)Frame - mark <= values.SeenNow) {
		// In sight: the step attacks it as before (Coordinate_Attack turns walking members back to the attack).
		return(false);
	}
	AISight::Place const * place = Last_Place(*state, techno->ID);
	Cell const here = Cell_Of(leader);
	char const * why = NULL;
	if (place == NULL) {
		why = "no_place";
	} else if (AISight::Cell_Distance(here.X, here.Y, place->X, place->Y) <= values.ArriveCells) {
		why = "arrived";
	} else if (!picked) {
		// Held from an earlier frame. Under way: nothing to do. Walk ordered but the leader has no destination, or the
		// leader idles (a finished move ends in the idle mission): it stopped short. Still attacking: the unit went
		// out of sight since the last frame, and the walk starts now.
		bool const walk = leader->Mission == MISSION_MOVE || leader->MissionQueue == MISSION_MOVE;
		if (walk && leader->NavCom != NULL) {
			return(true);
		}
		if (walk || (leader->Mission != MISSION_ATTACK && leader->MissionQueue != MISSION_ATTACK)) {
			why = "stopped_short";
		}
	}
	if (why != NULL) {
		// There and it is gone, or no way there, or nowhere to go: the step goes on as if nothing were known, and the
		// place given up at is forgotten so that the next pick does not send a team back to it.
		state->LogTeamGiveUps++;
		AI_Log(house, "KNOW team_gone %s id=%d last_seen=%d,%d why=%s", team.Class->Name(), techno->ID, place != NULL ? place->X : -1,
			place != NULL ? place->Y : -1, why);
		if (place != NULL) {
			Forget_Place(*state, techno->ID);
		}
		team.Assign_Mission_Target(NULL);
		return(false);
	}
	// The team goes to the place, not after the unit: it keeps the unit as its target, the members move there with no
	// weapon target, and the step waits (no re-pick, no Coordinate_Attack) until it is in sight, the leader is there,
	// or the leader stopped. These orders are given once per walk.
	Cell const goal((short)place->X, (short)place->Y);
	int const seen_frame = place->Frame;
	for (FootClass * unit = team.Member; unit != NULL; unit = unit->Member) {
		if (unit->IsActive && !unit->IsInLimbo && unit->Strength > 0) {
			unit->Assign_Mission(MISSION_MOVE);
			if (unit->Ready_To_Commence()) {
				unit->Commence();
			}
			unit->Assign_Target(NULL);
			unit->Assign_Destination(&Map[goal]);
		}
	}
	state->LogTeamLeads++;
	AI_Log(house, "KNOW team_lastseen %s id=%d last_seen=%d,%d frame=%d %s", team.Class->Name(), techno->ID, goal.X, goal.Y, seen_frame,
		picked ? "picked" : "held");
	return(true);
}


void AIKnowControl::Log_Match_End(HouseClass const * house)
{
	HouseState const * state = State_Of(house);
	if (state == NULL || !Runs(house)) {
		return;
	}
	AIKnow::Record const & record = state->Record;
	AI_Log(house, "KNOWSUM sightings=%d entries=%d shots=%d scout_deaths=%d owned_seen=%d owns_held=%d power_held=%d money_differs=%d aims=%d team_lastseen=%d team_gone=%d danger_reads=%d limpet_aims=%d",
		state->LogSightings, (int)record.Sightings.Items.size(), state->LogShots, state->LogScoutDeaths, (int)record.Seen_Owned.size(), state->LogOwnsHeld,
		state->LogPowerHeld, state->LogMoneyHeld, state->LogAims, state->LogTeamLeads, state->LogTeamGiveUps, state->LogDanger, state->LogLimpets);
}
