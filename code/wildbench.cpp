/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "wildbench.h"
#include "_map.h"
#include "benchplay.h"
#include "cell.h"
#include "dbgprint.h"
#include "foot.h"
#include "globals.h"
#include "habitatmap.h"
#include "ion.h"
#include "rules.h"
#include "_rules.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "ini.h"
#include "map.h"
#include "scenario.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"
#include "warhead.h"
#include "weapon.h"
#include "wildlife.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <set>
#include <vector>


namespace {

int _PlaceFrame = 10;
int _TryFrame = 12;
int _LogEvery = 100;
int _NearX = 2;
int _NearY = 1;

struct Entry
{
	char Type[24];
	int X;
	int Y;
	int Count;
};

std::vector<Entry> _Entries;
int _Orders = 0;
char _PreyType[24] = {};
int _PreyHold = 0;
int _PreyWalk = 0;
int _Try = 0;
int _HideFrom = 0;
int _HideTo = 0;
bool _Attack = false;
int _StormFrom = 0;
int _StormLength = 0;
char _BoltType[24] = {};
int _BoltFrom = 0;
int _BoltEvery = 0;
char _KillType[24] = {};
int _KillFrame = 0;
Entry _Pod = {};

struct Rest { Cell At; int Frames; };
std::map<int, Rest> _Rests;		// By identity: how long an animal with a destination has not left its cell.
int _LongestRest = 0;
int _LongestRestID = 0;

int _Violations = 0;
int _Checked = 0;
int _OffMapOrders = 0;
std::set<int> _CellsSeen;
std::vector<int> _Prey;			// Identities of the prey, as each may die.
std::vector<int> _Originals;	// Identities of the placed creatures without a habitat.


TechnoTypeClass const * Find_Type(char const * name)
{
	UnitType const unit = UnitTypeClass::From_Name(name);
	if (unit != UNIT_NONE) return(UnitTypes[(int)unit]);
	InfantryType const infantry = InfantryTypeClass::From_Name(name);
	if (infantry != INFANTRY_NONE) return(InfantryTypes[(int)infantry]);
	return(NULL);
}


HouseClass * Neutral(void)
{
	return(House_From_HousesType(HouseTypeClass::From_Name("Neutral")));
}


Cell Middle(void)
{
	return(Cell((Map.PlayRect.Width + Map.PlayRect.Height) / 2, (Map.PlayRect.Width + Map.PlayRect.Height) / 2));
}


template<typename Function>
void For_Each_Animal(Function function)
{
	for (int index = 0; index < Units.Count(); index++) {
		if (Units[index]->Class->HabitatTerms.IsLocked && !Units[index]->IsInLimbo) function(*(FootClass *)Units[index]);
	}
	for (int index = 0; index < Infantry.Count(); index++) {
		if (Infantry[index]->Class->HabitatTerms.IsLocked && !Infantry[index]->IsInLimbo) function(*(FootClass *)Infantry[index]);
	}
}


void Place(Entry const & entry)
{
	TechnoTypeClass const * type = Find_Type(entry.Type);
	if (type == NULL) {
		DebugString("[WILDBENCH] no type %s\n", entry.Type);
		return;
	}
	bool const automatic = entry.X == 0 && entry.Y == 0;
	Cell const spot = Habitat::Nearest(*type, automatic ? Middle() : Cell(entry.X, entry.Y), automatic ? 90 : 12);
	DebugString("[WILDBENCH] %s: %d cells of habitat, spot %d,%d\n", entry.Type, Habitat::Count_Cells(type->HabitatTerms), spot.X, spot.Y);
	if (spot == CELL_NONE) {
		return;
	}
	for (int number = 0; number < entry.Count; number++) {
		TechnoClass * animal = Benchplay_Make_Techno(entry.Type, Neutral(), spot);
		if (animal == NULL) {
			DebugString("[WILDBENCH] %s %d of %d found no room\n", entry.Type, number + 1, entry.Count);
			break;
		}
		animal->PrimaryFacing.Set(DirType(Dir256(number * 32 % 256)));
		DebugString("[WILDBENCH] placed %s %d at %d,%d\n", entry.Type, animal->Fetch_ID(), animal->PositionCell.X, animal->PositionCell.Y);
		if (!type->HabitatTerms.IsLocked) _Originals.push_back(animal->Fetch_ID());
		if (number == 0 && _PreyType[0] != '\0') {
			for (int index = 0; index < Houses.Count(); index++) {
				HouseClass * house = Houses[index];
				if (house == NULL || house == PlayerPtr || house->Class->IsMultiplayPassive || house->IsObserver) continue;
				TechnoClass * prey = Benchplay_Make_Techno(_PreyType, house, Cell(spot.X + _NearX, spot.Y + _NearY));
				if (prey != NULL) {
					prey->Assign_Mission(MISSION_STICKY);
					_Prey.push_back(prey->Fetch_ID());
					DebugString("[WILDBENCH] prey %s %d at %d,%d\n", _PreyType, prey->Fetch_ID(), prey->PositionCell.X, prey->PositionCell.Y);
				}
				break;
			}
		}
	}
}


void Drop_Pods(void)
{
	TechnoTypeClass const * const type = Find_Type(_Pod.Type);
	for (int number = 0; type != NULL && type->RTTI == RTTI_INFANTRYTYPE && number < _Pod.Count; number++) {
		Cell const landing = Habitat::Landing_Cell(*type, Cell(_Pod.X + number, _Pod.Y));
		if (landing == CELL_NONE) {
			DebugString("[WILDBENCH] pod: no ground for %s at %d,%d\n", _Pod.Type, _Pod.X + number, _Pod.Y);
			continue;
		}
		FootClass * const animal = static_cast<FootClass *>(type->Create_One_Of(Neutral()));
		ScenarioInit++;
		animal->Link_DropPod();
		animal->PositionCoord = landing;
		animal->Assign_Destination(&Map[landing]);
		animal->Locomotion->Move_To(landing.As_Coord());
		ScenarioInit--;
		_Prey.push_back(animal->Fetch_ID());
		Cell const entry = animal->PositionCoord.As_Cell();
		DebugString("[WILDBENCH] pod: %s %d comes in over %d,%d (habitat %d) for %d,%d, limbo %d\n", _Pod.Type, animal->Fetch_ID(), entry.X, entry.Y,
			(int)Habitat::Allows(*type, Map[entry]), landing.X, landing.Y, (int)animal->IsInLimbo);
	}
}


void Try_Ride(TechnoTypeClass const & type)
{
	UnitType const transport = UnitTypeClass::From_Name("APC");
	if (transport == UNIT_NONE) return;
	TechnoClass * const carrier = (TechnoClass *)UnitTypes[(int)transport]->Create_One_Of(Neutral());
	TechnoClass * const animal = (TechnoClass *)type.Create_One_Of(Neutral());
	if (carrier != NULL && animal != NULL) {
		intptr_t param = 0;
		DebugString("[WILDBENCH] ride: an APC answers %s with %d (roger is %d)\n", type.Name(), (int)carrier->Receive_Message(animal, RADIO_CAN_LOAD, param), (int)RADIO_ROGER);
	}
	delete animal;
	delete carrier;
}


void Try_Forbidden(Entry const & entry)
{
	TechnoTypeClass const * type = Find_Type(entry.Type);
	if (type == NULL) {
		return;
	}
	int tried = 0;
	int entered = 0;
	int enterable = 0;
	int allowed = 0;
	FootClass * free_animal = NULL;
	For_Each_Animal([&](FootClass & foot) { if (foot.TClass == type && free_animal == NULL) free_animal = &foot; });
	for (int y = 0; y < MAP_CELL_H && tried < _Try; y += 3) {
		for (int x = 0; x < MAP_CELL_W && tried < _Try; x += 3) {
			Cell const cell(x, y);
			if (!Map.In_Radar(cell)) continue;
			if (Habitat::Allows(*type, Map[cell])) {
				allowed++;
				continue;
			}
			tried++;
			TechnoClass * animal = (TechnoClass *)type->Create_One_Of(Neutral());
			if (animal == NULL) return;
			enterable += animal->Can_Enter_Cell(&Map[cell], FACING_NONE, -1, NULL, false) != MOVE_NO;
			ScenarioInit++;
			bool const in = animal->Unlimbo(Coord(cell, 0), DIR_SE);
			ScenarioInit--;
			if (in) {
				entered++;
				animal->Delete_Me();
			} else {
				delete animal;
			}
			if (free_animal != NULL && tried % 16 == 0) {
				free_animal->Assign_Destination(&Map[cell]);
				AbstractClass * const goal = free_animal->NavCom;
				if (goal != NULL && !Habitat::Allows(*type, Map[goal->Center_Coord().As_Cell()])) _OffMapOrders++;
				free_animal->Assign_Destination(NULL);
			}
		}
	}
	DebugString("[WILDBENCH] try %s: %d forbidden cells tried, %d taken, %d enterable, %d orders kept, %d allowed cells passed over\n",
		entry.Type, tried, entered, enterable, _OffMapOrders, allowed);
}

}


void Wildbench_Configure(INIClass const & ini)
{
	_Entries.clear();
	_Prey.clear();
	_Originals.clear();
	_CellsSeen.clear();
	_Violations = _Checked = _OffMapOrders = 0;
	char text[96];
	for (int index = 0; index < 16; index++) {
		char key[16];
		snprintf(key, sizeof(key), "Wild%d", index);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		Entry entry = {};
		if (sscanf(text, "%23[^:]:%d:%d:%d", entry.Type, &entry.X, &entry.Y, &entry.Count) == 4) {
			_Entries.push_back(entry);
		}
	}
	_Orders = ini.Get_Int("Benchmark", "WildOrders", 0);
	_Try = ini.Get_Int("Benchmark", "WildTry", 0);
	_PreyType[0] = '\0';
	_PreyHold = _PreyWalk = 0;
	ini.Get_String("Benchmark", "WildPrey", "", text, sizeof(text));
	if (sscanf(text, "%23[^:]:%d:%d", _PreyType, &_PreyHold, &_PreyWalk) != 3) {
		_PreyType[0] = '\0';
	}
	_Attack = ini.Get_Bool("Benchmark", "WildAttack", false);
	_PlaceFrame = std::max(1, ini.Get_Int("Benchmark", "WildPlace", 10));
	_TryFrame = _PlaceFrame + 2;
	_LogEvery = std::max(1, ini.Get_Int("Benchmark", "WildLog", 100));
	_NearX = 2;
	_NearY = 1;
	ini.Get_String("Benchmark", "WildNear", "", text, sizeof(text));
	sscanf(text, "%d:%d", &_NearX, &_NearY);
	_StormFrom = _StormLength = _BoltFrom = _BoltEvery = _KillFrame = 0;
	ini.Get_String("Benchmark", "WildStorm", "", text, sizeof(text));
	sscanf(text, "%d:%d", &_StormFrom, &_StormLength);
	_BoltType[0] = _KillType[0] = '\0';
	ini.Get_String("Benchmark", "WildBolt", "", text, sizeof(text));
	if (sscanf(text, "%23[^:]:%d:%d", _BoltType, &_BoltFrom, &_BoltEvery) != 3 || _BoltEvery <= 0) _BoltType[0] = '\0';
	ini.Get_String("Benchmark", "WildKill", "", text, sizeof(text));
	if (sscanf(text, "%23[^:]:%d", _KillType, &_KillFrame) != 2) _KillType[0] = '\0';
	ini.Get_String("Benchmark", "WildPod", "", text, sizeof(text));
	_Pod = Entry();
	if (sscanf(text, "%23[^:]:%d:%d:%d", _Pod.Type, &_Pod.X, &_Pod.Y, &_Pod.Count) != 4) _Pod.Count = 0;
	_Rests.clear();
	_LongestRest = _LongestRestID = 0;
	_HideFrom = _HideTo = 0;
	ini.Get_String("Benchmark", "WildHide", "", text, sizeof(text));
	sscanf(text, "%d:%d", &_HideFrom, &_HideTo);
}


void Wildbench_Tick(void)
{
	if (_StormLength > 0 && Frame == _StormFrom) {
		IonStormClass::Ion_Storm_Begin(_StormLength, 0);
	}
	auto const last_of = [](char const * name) -> FootClass * {
		FootClass * found = NULL;
		For_Each_Animal([&](FootClass & foot) { if (stricmp(foot.TClass->Name(), name) == 0) found = &foot; });
		return(found);
	};
	if (_BoltType[0] != '\0' && Frame >= _BoltFrom && Frame < _BoltFrom + 10 * _BoltEvery && (Frame - _BoltFrom) % _BoltEvery == 0) {
		if (FootClass * const animal = last_of(_BoltType)) {
			IonStormClass::Lightning_Bolt(Wildlife::Rod_Cell(Cell(animal->PositionCell.X + 4, animal->PositionCell.Y)));
			DebugString("[WILDBENCH] bolt beside %s %d, strength %d, frame %d\n", _BoltType, animal->Fetch_ID(), animal->Strength, (int)Frame);
		}
	}
	if (_KillType[0] != '\0' && Frame == _KillFrame) {
		if (FootClass * const animal = last_of(_KillType)) {
			int damage = animal->Strength;
			Cell const at = animal->PositionCell;
			animal->Take_Damage(damage, 0, Rule->C4Warhead, NULL, true);
			DebugString("[WILDBENCH] killed %s at %d,%d height %d, overlay %d, frame %d\n", _KillType, at.X, at.Y, animal->HeightAGL, (int)Map[at].Overlay, (int)Frame);
		}
	}
	if (_Pod.Count > 0 && Frame == _PlaceFrame) {
		Drop_Pods();
	}
	if (_Entries.empty()) {
		return;
	}
	for (Entry const & entry : _Entries) {
		TechnoTypeClass const * type = Find_Type(entry.Type);
		bool const of_storm = type != NULL && type->HabitatTerms.IsStormOnly;
		if (Frame == (of_storm ? _StormFrom + 3 : _PlaceFrame)) Place(entry);
	}
	if (Frame == _TryFrame && _Try > 0) {
		for (Entry const & entry : _Entries) {
			_OffMapOrders = 0;
			Try_Forbidden(entry);
			if (TechnoTypeClass const * const type = Find_Type(entry.Type)) Try_Ride(*type);
		}
	}
	if (Frame <= _TryFrame) {
		return;
	}

	if (_Orders > 0 && Frame % _Orders == 0) {
		For_Each_Animal([&](FootClass & foot) {
			static constexpr int dx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
			static constexpr int dy[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
			int const way = (Frame / _Orders + foot.Fetch_ID()) % 8;
			int const reach = 3 + (Frame / _Orders * 5 + foot.Fetch_ID()) % 14;
			Cell const goal(foot.PositionCell.X + dx[way] * reach, foot.PositionCell.Y + dy[way] * reach);
			if (Map.In_Radar(goal)) {
				foot.Assign_Mission(MISSION_MOVE);
				foot.Assign_Destination(&Map[goal]);
			}
		});
	}
	if (_PreyType[0] != '\0' && Frame == _PlaceFrame + _PreyHold) {
		for (int const id : _Prey) {
			for (int index = 0; index < Units.Count() + Infantry.Count(); index++) {
				FootClass * foot = index < Units.Count() ? (FootClass *)Units[index] : (FootClass *)Infantry[index - Units.Count()];
				if (foot->Fetch_ID() != id || foot->IsInLimbo) continue;
				Cell const goal = Map.Nearby_Location(Cell(foot->PositionCell.X + _PreyWalk, foot->PositionCell.Y + _PreyWalk / 2), foot->TClass->Speed);
				DebugString("[WILDBENCH] prey %d strength %d walks from %d,%d to %d,%d\n", id, foot->Strength, foot->PositionCell.X, foot->PositionCell.Y, goal.X, goal.Y);
				if (goal != CELL_NONE) {
					foot->Assign_Mission(MISSION_MOVE);
					foot->Assign_Destination(&Map[goal]);
				}
			}
		}
	}

	int animals = 0;
	int hunting = 0;
	For_Each_Animal([&](FootClass & foot) {
		animals++;
		_Checked++;
		hunting += foot.TarCom != NULL;
		if (_Attack && foot.TarCom != NULL && foot.Mission == MISSION_GUARD) {
			foot.Assign_Mission(MISSION_ATTACK);
		}
		_CellsSeen.insert(foot.PositionCell.Y * MAP_CELL_W + foot.PositionCell.X);
		Rest & rest = _Rests[foot.Fetch_ID()];
		rest.Frames = foot.NavCom != NULL && rest.At == foot.PositionCell ? rest.Frames + 1 : 0;
		rest.At = foot.PositionCell;
		if (rest.Frames > _LongestRest) {
			_LongestRest = rest.Frames;
			_LongestRestID = foot.Fetch_ID();
		}
		_Violations += !Wildlife::Is_Drying(foot) && !Habitat::Is_In_Pod(foot) && !Habitat::Allows(*foot.TClass, *foot.Get_Cell_Ptr(), foot.IsOnBridge);
		if (foot.RTTI == RTTI_UNIT && _HideFrom > 0 && foot.TClass->WildTraits.Behavior == WildRules::BEHAVIOR_NONE) {
			((UnitClass &)foot).IsToHide = ((UnitClass &)foot).Class->HideFrames > 0 && Frame >= _HideFrom && Frame < _HideTo;
		}
	});
	if (Frame % _LogEvery == 0) {
		DebugString("[WILDBENCH] frame %d: %d animals, %d hunting, %d cells visited, %d of %d animal frames off the habitat, longest halt on the way %d (%d), map %08x\n",
			(int)Frame, animals, hunting, (int)_CellsSeen.size(), _Violations, _Checked, _LongestRest, _LongestRestID, Habitat::CRC());
		For_Each_Animal([&](FootClass & foot) {
			DebugString("[WILDBENCH]   %s %d high %d depth %d at %d,%d facing %d strength %d mission %d target %d fire %d %s\n", foot.TClass->Name(), foot.Fetch_ID(),
				foot.HeightAGL, foot.RTTI == RTTI_UNIT ? ((UnitClass &)foot).HideDepth : 0, foot.PositionCell.X, foot.PositionCell.Y, (int)foot.PrimaryFacing.Current().As_Dir8(), foot.Strength, (int)foot.Mission, foot.TarCom != NULL ? foot.TarCom->Fetch_ID() : -1,
				foot.TarCom != NULL ? (int)foot.Can_Fire(foot.TarCom, foot.What_Weapon_Should_I_Use(foot.TarCom)) : -1,
				foot.Get_Class_Weapon_Data(0)->Weapon != NULL ? foot.Get_Class_Weapon_Data(0)->Weapon->Name() : "-");
		});
		for (int const id : _Originals) {
			for (int index = 0; index < Units.Count() + Infantry.Count(); index++) {
				FootClass * foot = index < Units.Count() ? (FootClass *)Units[index] : (FootClass *)Infantry[index - Units.Count()];
				if (foot->Fetch_ID() == id) DebugString("[WILDBENCH]   %s %d high %d at %d,%d facing %d strength %d mission %d target %d frame %d\n", foot->TClass->Name(), id, foot->HeightAGL,
					foot->PositionCoord.X, foot->PositionCoord.Y, (int)foot->PrimaryFacing.Current().As_Dir8(), foot->Strength, (int)foot->Mission, foot->TarCom != NULL ? foot->TarCom->Fetch_ID() : -1, (int)Frame);
			}
		}
		for (int const id : _Prey) {
			for (int index = 0; index < Units.Count() + Infantry.Count(); index++) {
				FootClass * foot = index < Units.Count() ? (FootClass *)Units[index] : (FootClass *)Infantry[index - Units.Count()];
				if (foot->Fetch_ID() == id) DebugString("[WILDBENCH]   prey %d at %d,%d strength %d\n", id, foot->PositionCell.X, foot->PositionCell.Y, foot->Strength);
			}
		}
	}
}
