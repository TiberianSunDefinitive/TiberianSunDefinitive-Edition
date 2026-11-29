/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "viewdiag.h"

#include "_map.h"
#include "_rect.h"
#include "_tactica.h"
#include "tactical.h"
#include "coord.h"
#include "dbgprint.h"
#include "aircraft.h"
#include "anim.h"
#include "bgfxbackend.h"
#include "ion.h"
#include "building.h"
#include "gpusprite.h"
#include "gpupost.h"
#include "shaderfx.h"
#include "gputerrain.h"
#include "infantry.h"
#include "objtype.h"
#include "techno.h"
#include "terrain.h"
#include "unit.h"
#include "house.h"
#include "buildqueue.h"
#include "factory.h"
#include "rules.h"
#include "_rules.h"
#include "vcursor.h"
#include "unittype.h"
#include "unitind.h"
#include "_surface.h"
#include "surface.h"
#include "infatype.h"
#include "builtype.h"
#include "cell.h"
#include "debug.h"
#include "globals.h"
#include "ini.h"
#include "observerzoom.h"
#include "surface.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>


namespace {

struct Shot
{
	int Frame;
	bool HasView;
	int CellX;
	int CellY;
	bool HasWeather;
	char Env[24];
	char Kind[32];
	int Level;
	int Hour;
	int Mode;
	bool WeatherDone;
	bool Flash;
};

std::vector<Shot> _Shots;

// Bench only: [Benchmark] BridgeTest<n>=hutX:hutY:destroyFrame:repairFrame[:aimX:aimY] brings down the bridge beside the aim cell (the hut cell if none) and repairs it
// the way an engineer entering the hut does. Changes the simulation of that run.
struct BridgeTest
{
	int HutX, HutY, DestroyFrame, RepairFrame, AimX, AimY;
};
std::vector<BridgeTest> _BridgeTests;

// Bench only: [Benchmark] Attack<n>=TYPE:x:y:targetX:targetY:frame makes a unit of that type for the local house at cell x,y, above ground and facing the target cell, and at
// that frame orders it to fire on the target cell, again every 40 frames. Changes the simulation of that run.
struct AttackTest
{
	char Type[24];
	int X, Y, TargetX, TargetY, StartFrame;
	UnitClass * Unit;
};
std::vector<AttackTest> _AttackTests;
bool _AttackMarks = false;
int _SpotDebug = 0;

// Bench only: [Benchmark] Place<n>=TYPE:x:y[:1] puts a finished structure of that type for the local house at cell x,y on frame 5; a trailing 1 keeps it selected. Changes the simulation of that run.
struct PlaceTest
{
	char Type[24];
	int X, Y, Select;
	BuildingClass * Building;
};
std::vector<PlaceTest> _PlaceTests;
std::string _ShotDir;
std::string _DetailType;
bool _SlotReserve = true;
int _EffectsOff = 0;
int _IonStrength = 100;
bool _RevealAll = false;
bool _LampDebug = false;
bool _LampMarks = false;
bool _LampsOff = false;
int _EdgeDebug = 0;
int _EdgeOverscroll = 0;
int _DriveFrame = 0;
int _DriveX = 0;
int _DriveY = 0;
int _DriveCount = 1;
int _DriveFromX = 0;
int _DriveFromY = 0;
char _DriveType[24] = {};
std::vector<UnitClass *> _Driven;
std::vector<int> _DrivenCell;
bool _Revealed = false;
bool _ForceSelect = false;
bool _ForceDamage = false;
bool _ForceRepair = false;
bool _ForcePowerOff = false;
bool _QueueBuilds = false;
bool _YardTest = false;
bool _YardExtra = false;
int _YardDoneBld = -1;
int _YardDoneDef = -1;
bool _CursorDump = false;
bool _ForceLoad = false;
bool _StatusSheet = false;
int _SelectEvery = 1;
float _Zoom = 1.0f;
size_t _Next = 0;
int _ArmedFrame = -1;
int _ShotLag = 6;
int _ArmedIndex = -1;
// Bench only: [Benchmark] ShotWx<n> forces the weather look this many frames before shot n, so the particles fill.
constexpr int WEATHER_LEAD_FRAMES = 150;
bool _Logging = false;
int _DumpShot = -1;
std::unordered_map<int, std::string> _Events;
bool _ScrollPath = false;
int _ScrollSpeed = 6;
bool _ScrollStarted = false;
Point2D _ScrollOrigin;

// Triangle wave between 0 and period.
int Triangle(int t, int period)
{
	int const m = t % (2 * period);
	return(m < period ? m : 2 * period - m);
}


// Bench only: draws the indicators of every placed object as if it were selected, and wounds a share of them so the bars show a partial fill. Changes the simulation of that run.
void Force_Indicators(void)
{
	int spread = 0;
	int picked = 0;
	auto pick = [&](TechnoClass * object) {
		if (_ForceSelect && (picked++ % _SelectEvery) == 0) object->IsSelected = true;
		else if (_ForceSelect) object->IsSelected = false;
	};
	auto wound = [&](TechnoClass * object) {
		if (!_ForceDamage || object == NULL || object->Strength <= 0) return;
		int const kind = spread++ % 3;
		int const full = object->TClass->MaxStrength;
		if (kind == 1) object->Strength = std::max(1, full * 60 / 100);
		else if (kind == 2) object->Strength = std::max(1, full * 25 / 100);
	};
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass * building = Buildings[index];
		if (building != NULL && !building->IsInLimbo && building->IsDown) {
			pick(building);
			wound(building);
			if (building->House == PlayerPtr && building->Strength > 0) {
				if (_ForceRepair && building->Strength < building->Class->MaxStrength) building->IsRepairing = true;
				if (_ForcePowerOff && building->Class->Drain > 0 && !building->Class->IsConstructionYard) building->IsOn = false;
			}
		}
	}
	for (int index = 0; index < Units.Count(); index++) {
		UnitClass * unit = Units[index];
		if (unit != NULL && !unit->IsInLimbo && unit->IsDown) {
			pick(unit);
			wound(unit);
			if (_ForceLoad && unit->Class->Capacity > 0 && unit->Storage.Get_Total_Amount() == 0) {
				// Bench only: a harvester carries a part load, so its row of pips shows full, empty and blue pips.
				unit->Storage.Increase_Amount(unit->Class->Capacity * (1 + (spread % 3)) / 4, 0);
				unit->Storage.Increase_Amount(unit->Class->Capacity / 5, 1);
			}
		}
	}
	for (int index = 0; index < Infantry.Count(); index++) {
		InfantryClass * infantry = Infantry[index];
		if (infantry != NULL && !infantry->IsInLimbo && infantry->IsDown) {
			pick(infantry);
			wound(infantry);
		}
	}
}

}


void Viewdiag_Configure(INIClass const & ini)
{
	char frames[2048];
	char views[2048];
	char dir[260];
	ini.Get_String("Benchmark", "ShotFrames", "", frames, sizeof(frames));
	ini.Get_String("Benchmark", "ShotViews", "", views, sizeof(views));
	ini.Get_String("Benchmark", "ShotDir", "", dir, sizeof(dir));
	_ShotDir = dir;
	_ScrollPath = ini.Get_Bool("Benchmark", "ScrollPath", false);
	_ScrollSpeed = std::max(1, std::min(64, ini.Get_Int("Benchmark", "ScrollSpeed", 6)));
	_RevealAll = ini.Get_Bool("Benchmark", "RevealAll", false);
	_LampDebug = ini.Get_Bool("Benchmark", "LampDebug", false);
	_LampMarks = ini.Get_Bool("Benchmark", "LampMarks", false);
	_LampsOff = ini.Get_Bool("Benchmark", "LampsOff", false);
	_DriveFrame = ini.Get_Int("Benchmark", "DriveFrame", 0);
	_DriveX = ini.Get_Int("Benchmark", "DriveX", 0);
	_DriveY = ini.Get_Int("Benchmark", "DriveY", 0);
	_DriveCount = std::max(1, ini.Get_Int("Benchmark", "DriveCount", 1));
	_DriveFromX = ini.Get_Int("Benchmark", "DriveFromX", 0);
	_DriveFromY = ini.Get_Int("Benchmark", "DriveFromY", 0);
	ini.Get_String("Benchmark", "DriveType", "", _DriveType, sizeof(_DriveType));
	_EdgeDebug = std::clamp(ini.Get_Int("Benchmark", "EdgeDebug", 0), 0, 9);
	_EdgeOverscroll = std::clamp(ini.Get_Int("Benchmark", "EdgeOverscroll", 0), 0, 512);
	_ShotLag = std::clamp(ini.Get_Int("Benchmark", "ShotLag", 6), 1, 6);
	GpuTerrain_Set_Debug_View(ini.Get_Int("Benchmark", "LatDebug", 0));
	{
		// Bench only: a comma list replacing the ground blend constants, for tuning without a rebuild.
		char tune[384];
		ini.Get_String("Benchmark", "LatTune", "", tune, sizeof(tune));
		float values[23];
		int count = 0;
		for (char const * p = tune; *p != '\0' && count < 23;) {
			char * end = nullptr;
			values[count++] = std::strtof(p, &end);
			if (end == p) {
				--count;
				break;
			}
			p = (*end == ',') ? end + 1 : end;
		}
		GpuTerrain_Set_Blend_Tuning(values, count);
	}
	_SlotReserve = ini.Get_Bool("Benchmark", "SlotReserve", true);
	_EffectsOff = ini.Get_Int("Benchmark", "EffectsOff", 0);
	_IonStrength = std::clamp(ini.Get_Int("Benchmark", "IonStrength", 100), 25, 250);
	_ForceSelect = ini.Get_Bool("Benchmark", "ForceSelect", false);
	_ForceDamage = ini.Get_Bool("Benchmark", "ForceDamage", false);
	_ForceRepair = ini.Get_Bool("Benchmark", "ForceRepair", false);
	_ForcePowerOff = ini.Get_Bool("Benchmark", "ForcePowerOff", false);
	_QueueBuilds = ini.Get_Bool("Benchmark", "QueueBuilds", false);
	_YardTest = ini.Get_Bool("Benchmark", "YardTest", false);
	_YardExtra = ini.Get_Bool("Benchmark", "YardExtra", false);
	_CursorDump = ini.Get_Bool("Benchmark", "CursorDump", false);
	_ForceLoad = ini.Get_Bool("Benchmark", "ForceLoad", false);
	_StatusSheet = ini.Get_Bool("Benchmark", "StatusSheet", false);
	_SelectEvery = std::max(1, ini.Get_Int("Benchmark", "SelectEvery", 1));
	Backend_Set_Screenshot_Full(ini.Get_Bool("Benchmark", "ShotFull", false));
	_Zoom = std::max(1.0f, std::min(4.0f, (float)ini.Get_Int("Benchmark", "Zoom", 1)));
	_DetailType = ini.Get_String("Benchmark", "ShotType", "");
	_BridgeTests.clear();
	for (int i = 0; i < 8; i++) {
		char key[32];
		char text[96];
		snprintf(key, sizeof(key), "BridgeTest%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		BridgeTest t = {};
		t.AimX = -1;
		t.AimY = -1;
		if (text[0] != 0 && sscanf(text, "%d:%d:%d:%d:%d:%d", &t.HutX, &t.HutY, &t.DestroyFrame, &t.RepairFrame, &t.AimX, &t.AimY) >= 4) {
			_BridgeTests.push_back(t);
		}
	}
	_PlaceTests.clear();
	for (int i = 0; i < 32; i++) {
		char key[32];
		char text[96];
		snprintf(key, sizeof(key), "Place%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		PlaceTest t = {};
		if (text[0] != 0 && sscanf(text, "%23[^:]:%d:%d:%d", t.Type, &t.X, &t.Y, &t.Select) >= 3) {
			_PlaceTests.push_back(t);
		}
	}
	_AttackTests.clear();
	_AttackMarks = ini.Get_Bool("Benchmark", "AttackMarks", false);
	_SpotDebug = ini.Get_Int("Benchmark", "SpotDebug", 0);
	{
		// Bench only: NozzleTune=forward:side:up (leptons) replaces the Devil's Tongue's nozzle place.
		char text[64];
		float f = 0.0f, s = 0.0f, u = 0.0f;
		ini.Get_String("Benchmark", "NozzleTune", "", text, sizeof(text));
		if (text[0] != 0 && sscanf(text, "%f:%f:%f", &f, &s, &u) == 3) {
			ShaderFX::Bench_Nozzle(f, s, u);
		}
	}
	for (int i = 0; i < 8; i++) {
		char key[32];
		char text[96];
		snprintf(key, sizeof(key), "Attack%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		AttackTest t = {};
		if (text[0] != 0 && sscanf(text, "%23[^:]:%d:%d:%d:%d:%d", t.Type, &t.X, &t.Y, &t.TargetX, &t.TargetY, &t.StartFrame) == 6) {
			_AttackTests.push_back(t);
		}
	}
	_Shots.clear();
	_Next = 0;
	for (char * token = strtok(frames, ","); token != NULL; token = strtok(NULL, ",")) {
		Shot shot = {atoi(token), false, 0, 0, false, "", "", -1, -1, -1, false, false};
		_Shots.push_back(shot);
	}
	size_t index = 0;
	for (char * token = strtok(views, ","); token != NULL && index < _Shots.size(); token = strtok(NULL, ","), index++) {
		int x = 0;
		int y = 0;
		if (sscanf(token, "%d:%d", &x, &y) == 2) {
			_Shots[index].HasView = true;
			_Shots[index].CellX = x;
			_Shots[index].CellY = y;
		}
	}
	// ShotWx<n>=Env:Kind:Level:Hour:Mode (bench only, see viewdiag.h): the weather look for shot n.
	for (size_t i = 0; i < _Shots.size(); i++) {
		char key[24];
		char text[160];
		snprintf(key, sizeof(key), "ShotWx%d", (int)i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		if (text[0] == 0) {
			continue;
		}
		Shot & shot = _Shots[i];
		char env[24] = "Auto";
		char kind[32] = "Keep";
		int level = -1;
		int hour = -1;
		int mode = -1;
		if (sscanf(text, "%23[^:]:%31[^:]:%d:%d:%d", env, kind, &level, &hour, &mode) >= 2) {
			shot.HasWeather = true;
			snprintf(shot.Env, sizeof(shot.Env), "%s", env);
			snprintf(shot.Kind, sizeof(shot.Kind), "%s", kind);
			shot.Level = level;
			shot.Hour = hour;
			shot.Mode = mode;
			size_t const bang = strlen(shot.Kind);
			if (bang > 0 && shot.Kind[bang - 1] == '!') {
				shot.Kind[bang - 1] = 0;
				shot.Flash = true;
			}
		}
	}
}


void Viewdiag_Tick(void)
{
	if (_ScrollPath && TacticalMap != NULL && Frame >= 2) {
		// A fixed path around the starting view: the camera is presentation state, not simulation state.
		if (!_ScrollStarted) {
			_ScrollOrigin = TacticalMap->Get_Tactical_Position();
			_ScrollStarted = true;
		}
		int const t = ((int)Frame - 2) * _ScrollSpeed;
		TacticalMap->Set_Tactical_Position(_ScrollOrigin + Point2D(Triangle(t, 1400) - 700, Triangle(t * 5 / 8, 800) - 400));
	}
	if (_Zoom > 1.0f && TacticalMap != NULL && Frame >= 3 && Frame <= 90 && Camera_Zoom_Target() < _Zoom - 0.01f) {
		// Asked again while the target is short of it: the start of a match puts the zoom back to its starting value.
		Camera_Zoom_Step(4.0f * std::log2(_Zoom / Camera_Zoom_Target()), false);
		DebugString("[VIEWDIAG] zoom asked=%.2f takes_input=%d target=%.2f\n", _Zoom, (int)Camera_Zoom_Takes_Input(), Camera_Zoom_Target());
	}
	if ((_ForceSelect || _ForceDamage || _ForceRepair || _ForcePowerOff || _ForceLoad) && TacticalMap != NULL && Frame >= 2) {
		Force_Indicators();
	}
	if (_ForceLoad && PlayerPtr != NULL && Frame == 30) {
		// Bench only: two harvesters and an APC of the local house stand near the view centre, so their pip rows show.
		char const * const names[] = {"HARV", "HARV", "APC"};
		int next = 0;
		for (int ring = 2; ring < 14 && next < 3; ring++) {
			for (int step = 0; step < 16 && next < 3; step++) {
				Cell const cell(128 + (step % 4 - 2) * ring / 2 + ring / 3, 36 + (step / 4 - 2) * ring / 2 + ring / 4);
				UnitType const id = UnitTypeClass::From_Name(names[next]);
				if (id == UNIT_NONE) { next++; continue; }
				UnitClass * unit = (UnitClass *)UnitTypes[(int)id]->Create_One_Of(PlayerPtr);
				if (unit != NULL && unit->Unlimbo(Coord(cell, 0), DIR_SE)) {
					DebugString("[VIEWDIAG] placed %s at %d,%d\n", names[next], (int)cell.X, (int)cell.Y);
					next++;
				} else if (unit != NULL) {
					delete unit;
				}
			}
		}
	}
	if (_QueueBuilds && PlayerPtr != NULL && Frame == 40) {
		// Bench only: the local house starts a vehicle, an infantry and a structure so the build queues show.
		char const * const units[] = {"MTNK", "HTNK", "APC", "HARV"};
		for (char const * name : units) {
			UnitType const id = UnitTypeClass::From_Name(name);
			if (id != UNIT_NONE) DebugString("[VIEWDIAG] queue %s -> %d\n", name, (int)PlayerPtr->Begin_Production(RTTI_UNITTYPE, id));
		}
		char const * const infantry[] = {"E1", "E2"};
		for (char const * name : infantry) {
			InfantryType const id = InfantryTypeClass::From_Name(name);
			if (id != INFANTRY_NONE) DebugString("[VIEWDIAG] queue %s -> %d\n", name, (int)PlayerPtr->Begin_Production(RTTI_INFANTRYTYPE, id));
		}
		char const * const structures[] = {"GAPOWR", "GAPILE"};
		for (char const * name : structures) {
			StructType const id = BuildingTypeClass::From_Name(name);
			if (id != STRUCT_NONE) DebugString("[VIEWDIAG] queue %s -> %d\n", name, (int)PlayerPtr->Begin_Production(RTTI_BUILDINGTYPE, id));
		}
	}
	if (_YardTest && _YardExtra && PlayerPtr != NULL && Frame == 20 && PlayerPtr->ConYards.Count() > 0) {
		// Bench only: a second Construction Yard of the local house, placed beside the first.
		Cell const base = PlayerPtr->ConYards[0]->Center_Coord().As_Cell();
		bool placed = false;
		for (int ring = 4; ring < 20 && !placed; ring += 2) {
			for (int step = 0; step < 16 && !placed; step++) {
				Cell const cell((int)base.X + (step % 4 - 2) * ring / 2, (int)base.Y + (step / 4 - 2) * ring / 2);
				BuildingClass * yard = (BuildingClass *)Rule->BuildConst[0]->Create_One_Of(PlayerPtr);
				if (yard != NULL && yard->Unlimbo(Coord(cell), DIR_N)) {
					placed = true;
					DebugString("[YARDTEST] second yard at %d,%d\n", (int)cell.X, (int)cell.Y);
				} else if (yard != NULL) {
					delete yard;
				}
			}
		}
	}
	if (_YardTest && PlayerPtr != NULL && Frame >= 40) {
		// Bench only: the local house starts a power plant and a defence on the same frame and the frame each finishes is logged, so the speed with one and with several yards can be compared.
		if (Frame == 40) {
			StructType const power = BuildingTypeClass::From_Name("GAPOWR");
			StructType const defence = BuildingTypeClass::From_Name("GASPOT");
			DebugString("[YARDTEST] yards=%d structure queues=%d MultipleFactory=%.2f\n", PlayerPtr->Factory_Count(RTTI_BUILDINGTYPE), PlayerPtr->Build_Queue_Count(BuildQueue::KIND_STRUCTURE), Rule->MultipleFactory);
			DebugString("[YARDTEST] begin GAPOWR -> %d, GASPOT -> %d\n", (int)PlayerPtr->Begin_Production(RTTI_BUILDINGTYPE, power), (int)PlayerPtr->Begin_Production(RTTI_BUILDINGTYPE, defence));
		}
		if (_YardDoneBld < 0 && PlayerPtr->BuildingFactory != NULL && PlayerPtr->BuildingFactory->Has_Completed()) {
			_YardDoneBld = (int)Frame;
			DebugString("[YARDTEST] structure done at frame %d (%d frames)\n", _YardDoneBld, _YardDoneBld - 40);
		}
		if (_YardDoneDef < 0 && PlayerPtr->DefenseFactory != NULL && PlayerPtr->DefenseFactory->Has_Completed()) {
			_YardDoneDef = (int)Frame;
			DebugString("[YARDTEST] defence done at frame %d (%d frames)\n", _YardDoneDef, _YardDoneDef - 40);
		}
		if (Frame % 100 == 0) {
			DebugString("[YARDTEST] frame %d structure %d%% defence %d%% queues=%d\n", (int)Frame, PlayerPtr->BuildingFactory != NULL ? PlayerPtr->BuildingFactory->Completion() * 100 / FactoryClass::STEP_COUNT : -1, PlayerPtr->DefenseFactory != NULL ? PlayerPtr->DefenseFactory->Completion() * 100 / FactoryClass::STEP_COUNT : -1, PlayerPtr->Build_Queue_Count(BuildQueue::KIND_STRUCTURE));
		}
	}
	for (BridgeTest const & t : _BridgeTests) {
		Cell const hut(t.HutX, t.HutY);
		Cell const aim = t.AimX >= 0 ? Cell(t.AimX, t.AimY) : hut;
		if (Frame == t.DestroyFrame) {
			bool down = false;
			for (int pass = 0; pass < 4 && !down; pass++) {
				down = Map.Destroy_Bridge_Near(aim);
			}
			DebugString("[VIEWDIAG] bridge test: destroy near %d,%d -> %d\n", t.HutX, t.HutY, (int)down);
		}
		if (Frame == t.RepairFrame) {
			Map.Repair_Bridge(hut);
			DebugString("[VIEWDIAG] bridge test: repair at %d,%d\n", t.HutX, t.HutY);
		}
	}
	for (PlaceTest & t : _PlaceTests) {
		if (PlayerPtr == NULL) break;
		if (Frame == 5 && t.Building == NULL) {
			StructType const id = BuildingTypeClass::From_Name(t.Type);
			if (id != STRUCT_NONE) {
				// The nearest cell to the one asked for that takes it (a ring search, as for the second yard above).
				for (int ring = 0; ring < 6 && t.Building == NULL; ring++) {
					for (int dy = -ring; dy <= ring && t.Building == NULL; dy++) {
						for (int dx = -ring; dx <= ring && t.Building == NULL; dx++) {
							if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
							BuildingClass * building = (BuildingClass *)BuildingTypes[(int)id]->Create_One_Of(PlayerPtr);
							if (building != NULL && building->Unlimbo(Coord(Cell(t.X + dx, t.Y + dy)), DIR_N)) {
								t.Building = building;
								DebugString("[VIEWDIAG] placed %s at %d,%d\n", t.Type, t.X + dx, t.Y + dy);
							} else if (building != NULL) {
								delete building;
							}
						}
					}
				}
				if (t.Building == NULL) DebugString("[VIEWDIAG] could not place %s near %d,%d\n", t.Type, t.X, t.Y);
			}
		}
		if (t.Building != NULL && t.Select != 0 && Frame > 5 && t.Building->IsActive) {
			t.Building->IsSelected = true;
		}
	}
	for (AttackTest & t : _AttackTests) {
		if (PlayerPtr == NULL) break;
		if (Frame == 10 && t.Unit == NULL) {
			UnitType const id = UnitTypeClass::From_Name(t.Type);
			if (id != UNIT_NONE) {
				UnitClass * unit = (UnitClass *)UnitTypes[(int)id]->Create_One_Of(PlayerPtr);
				Coord const from(Cell(t.X, t.Y), 0);
				Coord const to(Cell(t.TargetX, t.TargetY), 0);
				if (unit != NULL && unit->Unlimbo(from, (Dir256)(DirType(std::atan2((double)(from.Y - to.Y), (double)(to.X - from.X))).Round_To_256() & 255))) {
					t.Unit = unit;
					unit->Assign_Mission(MISSION_GUARD);
					DebugString("[VIEWDIAG] attack made %s at %d,%d\n", t.Type, t.X, t.Y);
				} else if (unit != NULL) {
					delete unit;
				}
			}
		}
		if (t.Unit != NULL && Frame >= t.StartFrame && (Frame - t.StartFrame) % 40 == 0 && t.Unit->IsActive && !t.Unit->IsInLimbo) {
			t.Unit->Assign_Target(&Map[Cell(t.TargetX, t.TargetY)]);
			t.Unit->Assign_Mission(MISSION_ATTACK);
		}
		if (t.Unit != NULL && Frame >= t.StartFrame && Frame % 10 == 0 && t.Unit->IsActive) {
			Coord const at = t.Unit->Center_Coord();
			Coord const fire = t.Unit->Fire_Coord(0);
			DebugString("[VIEWDIAG] attack %s frame=%d at=%d,%d,%d fire=%d,%d,%d facing=%d mission=%d arm=%d\n", t.Type, (int)Frame, at.X, at.Y, at.Z, fire.X, fire.Y, fire.Z, (int)t.Unit->PrimaryFacing.Current().Round_To_256(), (int)t.Unit->Get_Mission(), (int)t.Unit->Arm.Value());
		}
	}
	if (_CursorDump && Frame == 3) {
		// Bench only: every frame of the pointers that animate, drawn at 256 px, for comparison with MOUSE.SHP.
		int const ranges[][2] = {{18, 13}, {89, 10}, {129, 20}, {150, 20}, {170, 20}, {249, 10}, {299, 30}, {329, 16}, {346, 10}, {357, 20}};
		for (auto const & range : ranges) {
			for (int step = 0; step < range[1]; step++) {
				char path[300];
				snprintf(path, sizeof(path), "%s%sCURSOR_%03d.BIN", _ShotDir.c_str(), _ShotDir.empty() ? "" : "\\", range[0] + step);
				Vector_Cursor_Dump(range[0] + step, 256, path);
			}
		}
	}
	if (_DriveFrame > 0 && PlayerPtr != NULL) {
		// Bench only: at DriveFrame the local house's first DriveCount vehicles that can move are ordered to cell DriveX,DriveY, so shroud is revealed by a unit moving into it. Changes the simulation of that run.
		if (Frame == _DriveFrame) {
			if (_DriveType[0] != 0) {
				// DriveType=<unit> makes DriveCount of them for the local house on free cells near DriveFromX,DriveFromY and drives those.
				UnitType const id = UnitTypeClass::From_Name(_DriveType);
				for (int ring = 0; ring < 8 && id != UNIT_NONE && (int)_Driven.size() < _DriveCount; ring++) {
					for (int step = 0; step < 8 && (int)_Driven.size() < _DriveCount; step++) {
						Cell const cell(_DriveFromX + (step % 3 - 1) * (ring + 1), _DriveFromY + (step / 3 - 1) * (ring + 1));
						UnitClass * unit = (UnitClass *)UnitTypes[(int)id]->Create_One_Of(PlayerPtr);
						if (unit != NULL && unit->Unlimbo(Coord(cell, 0), DIR_SE)) {
							DebugString("[VIEWDIAG] drive made %s at %d,%d\n", _DriveType, (int)cell.X, (int)cell.Y);
							unit->Assign_Mission(MISSION_MOVE);
							unit->Assign_Destination(&Map[Cell(_DriveX, _DriveY)]);
							_Driven.push_back(unit);
							_DrivenCell.push_back(-1);
						} else if (unit != NULL) {
							delete unit;
						}
					}
				}
			}
			for (int index = 0; index < Units.Count() && (int)_Driven.size() < _DriveCount; index++) {
				UnitClass * unit = Units[index];
				if (unit != NULL && !unit->IsInLimbo && unit->IsDown && unit->House == PlayerPtr && !unit->Class->IsToHarvest && strcmp(unit->Class->IniName.c_str(), "MCV") != 0) {
					Cell const from = unit->Center_Coord().As_Cell();
					DebugString("[VIEWDIAG] drive %s from %d,%d to %d,%d\n", unit->Class->IniName.c_str(), (int)from.X, (int)from.Y, _DriveX, _DriveY);
					unit->Assign_Mission(MISSION_MOVE);
					unit->Assign_Destination(&Map[Cell(_DriveX, _DriveY)]);
					_Driven.push_back(unit);
					_DrivenCell.push_back(-1);
				}
			}
		}
		for (size_t n = 0; n < _Driven.size(); n++) {
			Cell const at = _Driven[n]->Center_Coord().As_Cell();
			int const code = (int)at.X * 1000 + (int)at.Y;
			if (code != _DrivenCell[n]) {
				_DrivenCell[n] = code;
				DebugString("[VIEWDIAG] driven %d frame=%d cell=%d,%d\n", (int)n, (int)Frame, (int)at.X, (int)at.Y);
			}
		}
	}
	if (_Shots.empty() || TacticalMap == NULL) {
		return;
	}
	if (_RevealAll && !_Revealed && Frame >= 2) {
		Map.Reveal_The_Map(true);
		_Revealed = true;
	}
	for (Shot & shot : _Shots) {
		if (shot.HasWeather && !shot.WeatherDone && Frame >= shot.Frame - WEATHER_LEAD_FRAMES) {
			IonStormClass::Bench_Set_Atmosphere(shot.Env, shot.Kind, shot.Level, shot.Hour, shot.Mode);
			DebugString("[VIEWDIAG] weather env=%s kind=%s level=%d hour=%d mode=%d frame=%d\n", shot.Env, shot.Kind, shot.Level, shot.Hour, shot.Mode, (int)Frame);
			shot.WeatherDone = true;
			if (shot.Flash) {
				IonStormClass::Bench_Force_Flash(shot.Frame);
			}
			break;
		}
	}
	if (_ArmedIndex >= 0 && Frame >= _ArmedFrame) {
		// The view was moved a few frames ago and has been drawn since: take the picture of what is on screen now.
		char path[300];
		snprintf(path, sizeof(path), "%s%sVIEWDIAG_%d.BMP", _ShotDir.c_str(), _ShotDir.empty() ? "" : "\\", _ArmedIndex);
		Backend_Request_Screenshot(path, 0, 0, 0, 0, 0, 0);
		_DumpShot = _ArmedIndex;
		DebugString("[VIEWDIAG] shot=%d frame=%d image=%s\n", _ArmedIndex, (int)Frame, path);
		_ArmedIndex = -1;
		return;
	}
	if (_Next < _Shots.size() && Frame >= _Shots[_Next].Frame && _ArmedIndex < 0) {
		Shot const & shot = _Shots[_Next];
		if (shot.HasView) {
			if (shot.CellX == 900) {
				// Bench only: view 900:n goes to a scroll limit: 1 left, 2 right, 3 top, 4 bottom, 5 top left, 6 top right, 7 bottom left, 8 bottom right.
				Point2D lo;
				Point2D hi;
				TacticalMap->Tactical_Position_Limits(lo, hi);
				int const n = shot.CellY;
				int const x = (n == 1 || n == 5 || n == 7) ? std::min(lo.X, hi.X) : ((n == 2 || n == 6 || n == 8) ? std::max(lo.X, hi.X) : (lo.X + hi.X) / 2);
				int const y = (n == 3 || n == 5 || n == 6) ? std::min(lo.Y, hi.Y) : ((n == 4 || n == 7 || n == 8) ? std::max(lo.Y, hi.Y) : (lo.Y + hi.Y) / 2);
				TacticalMap->Set_Tactical_Position(Point2D(x, y));
			} else {
				Cell const cell(shot.CellX, shot.CellY);
				TacticalMap->Set_Tactical_Position(Coord(cell, 0));
			}
		}
		Point2D const position = TacticalMap->Get_Tactical_Position();
		Point2D limit_min;
		Point2D limit_max;
		TacticalMap->Tactical_Position_Limits(limit_min, limit_max);
		DebugString("[VIEWDIAG] arm shot=%d frame=%d view_cell=%d,%d tactical_position=%d,%d tactical_rect=%d,%d,%d,%d limits=%d,%d..%d,%d\n",
			(int)_Next, (int)Frame, shot.CellX, shot.CellY, position.X, position.Y,
			TacticalRect.X, TacticalRect.Y, TacticalRect.Width, TacticalRect.Height, limit_min.X, limit_min.Y, limit_max.X, limit_max.Y);
		_ArmedIndex = (int)_Next;
		_ArmedFrame = Frame + _ShotLag;
		_Events.clear();
		_Logging = true;
		_Next++;
	}
}


bool Viewdiag_Lamp_Debug(void)
{
	return(_LampDebug && _Logging);
}


bool Viewdiag_Lamp_Marks(void)
{
	return(_LampMarks && _Logging);
}


int Viewdiag_Edge_Debug(void)
{
	return(_EdgeDebug);
}


int Viewdiag_Spot_Debug(void)
{
	return(_SpotDebug);
}


int Viewdiag_Edge_Overscroll(void)
{
	return(_EdgeOverscroll);
}


bool Viewdiag_Lamps_Off(void)
{
	return(_LampsOff);
}


bool Viewdiag_Slot_Reserve(void)
{
	return(_SlotReserve);
}


int Viewdiag_Effects_Off(void)
{
	return(_EffectsOff);
}


float Viewdiag_Ion_Strength(void)
{
	return(static_cast<float>(_IonStrength) / 100.0f);
}


bool Viewdiag_Active(void)
{
	return(!_Shots.empty());
}


bool Viewdiag_Logging(void)
{
	return(_Logging);
}


void Viewdiag_Dump(int shot);


void Viewdiag_Frame_Drawn(void)
{
	if (_StatusSheet) {
		static bool logged = false;
		if (!logged && CompositeSurface != NULL) {
			logged = true;
			DebugString("[VIEWDIAG] sheet zoom=%.3f scale=%.3f composite=%dx%d tactical=%d,%d,%d,%d\n", Camera_Zoom(), UnitInd_Scale(), CompositeSurface->Get_Width(), CompositeSurface->Get_Height(), TacticalRect.X, TacticalRect.Y, TacticalRect.Width, TacticalRect.Height);
		}

		UnitInd_Status_Sheet(Point2D(TacticalRect.X + 40, TacticalRect.Y + 40));
	}
	if (_AttackMarks && TacticalMap != NULL) {
		// Bench only: one pixel marks on each attack unit: white its own place, green the weapon's muzzle, magenta the two nozzles the flames are drawn from.
		auto mark = [](Coord const & at, float r, float g, float b) {
			Point2D p(0, 0);
			TacticalMap->Coord_To_Pixel(at, p);
			float const x = (float)(p.X + TacticalRect.X), y = (float)(p.Y + TacticalRect.Y);
			GpuPost_Add_Overlay_Rect(x, y, x + 1.0f, y + 1.0f, r, g, b, 1.0f);
		};
		for (AttackTest const & t : _AttackTests) {
			if (t.Unit == NULL || !t.Unit->IsActive || t.Unit->IsInLimbo) continue;
			mark(t.Unit->Render_Coord(), 1.0f, 1.0f, 1.0f);
			mark(t.Unit->Fire_Coord(0), 0.0f, 1.0f, 0.0f);
			Coord nozzle[2];
			if (ShaderFX::Nozzle_Points(*t.Unit, nozzle)) {
				mark(nozzle[0], 1.0f, 0.0f, 1.0f);
				mark(nozzle[1], 1.0f, 0.0f, 1.0f);
			}
		}
	}
	if (_Logging && _DumpShot >= 0) {
		Viewdiag_Dump(_DumpShot);
		_DumpShot = -1;
		_Logging = false;
	}
}


void Viewdiag_Describe(ObjectClass const * object, char const * pass, int before)
{
	if (!_Logging || _DetailType.empty() || object == NULL) {
		return;
	}
	ObjectTypeClass const * type = object->Class_Of();
	if (type == NULL || _DetailType != (char const *)type->Name()) {
		return;
	}
	for (int index = before; index < GpuSprite_Record_Count(); index++) {
		char text[300];
		if (GpuSprite_Describe_Record(index, text, sizeof(text))) {
			DebugString("[VIEWDIAG_REC] frame=%d type=%s id=%d pass=%s %s\n", (int)Frame, (char const *)type->Name(), object->Fetch_ID(), pass, text);
		}
	}
}


int Viewdiag_Records(void)
{
	return(_Logging ? GpuSprite_Record_Count() : 0);
}


void Viewdiag_Event(ObjectClass const * object, char const * what, int value)
{
	if (!_Logging || object == NULL) {
		return;
	}
	std::string & text = _Events[object->Fetch_ID()];
	if (text.size() > 1500) {
		return;
	}
	char piece[96];
	snprintf(piece, sizeof(piece), "%s%s=%d", text.empty() ? "" : " ", what, value);
	text += piece;
}


static void Dump_Object(ObjectClass * object, char const * kind, int shot)
{
	Coord const center = object->Center_Coord();
	Cell const cell = center.As_Cell();
	bool const valid = cell.X >= 0 && cell.Y >= 0 && cell.X < MAP_CELL_W && cell.Y < MAP_CELL_H && Map.Is_Valid(cell);
	int mapped = -1;
	int fogmapped = -1;
	int visible = -1;
	if (valid) {
		mapped = Map[cell].IsMapped ? 1 : 0;
		fogmapped = Map[cell].IsFogMapped ? 1 : 0;
		visible = Map[cell].IsVisible ? 1 : 0;
	}
	Rect const render = object->Get_Render_Rect();
	Rect const placed = render + Point2D(TacticalRect.X, TacticalRect.Y);
	bool const in_view = placed.Is_Valid() && Intersect(placed, TacticalRect).Is_Valid();
	ObjectTypeClass const * type = object->Class_Of();
	auto const found = _Events.find(object->Fetch_ID());
	DebugString("[VIEWDIAG_OBJ] shot=%d kind=%s type=%s id=%d cell=%d,%d local_true=%d local_false=%d mapped=%d fogmapped=%d visible=%d cell_visible=%d render=%d,%d,%d,%d in_view=%d limbo=%d down=%d events=%s\n",
		shot, kind, type != NULL ? type->Name() : "?", object->Fetch_ID(), (int)cell.X, (int)cell.Y,
		Map.In_Local_Radar(cell, true) ? 1 : 0, Map.In_Local_Radar(cell, false) ? 1 : 0, mapped, fogmapped, visible,
		TacticalMap->Is_Cell_Visible(cell) ? 1 : 0, render.X, render.Y, render.Width, render.Height,
		in_view ? 1 : 0, object->IsInLimbo ? 1 : 0, object->IsDown ? 1 : 0,
		found != _Events.end() ? found->second.c_str() : "none");
}


void Viewdiag_Dump(int shot)
{
	DebugString("[VIEWDIAG_RECORDS] shot=%d records=%d\n", shot, GpuSprite_Record_Count());
	for (int index = 0; index < Buildings.Count(); index++) Dump_Object(Buildings[index], "BUILDING", shot);
	for (int index = 0; index < Terrains.Count(); index++) Dump_Object(Terrains[index], "TERRAIN", shot);
	for (int index = 0; index < Infantry.Count(); index++) Dump_Object(Infantry[index], "INFANTRY", shot);
	for (int index = 0; index < Units.Count(); index++) Dump_Object(Units[index], "UNIT", shot);
	for (int index = 0; index < Aircraft.Count(); index++) Dump_Object(Aircraft[index], "AIRCRAFT", shot);
	for (int index = 0; index < Anims.Count(); index++) Dump_Object(Anims[index], "ANIM", shot);
	_Events.clear();
}
