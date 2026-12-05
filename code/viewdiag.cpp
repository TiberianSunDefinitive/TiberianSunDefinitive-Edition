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
#include "airctype.h"
#include "anim.h"
#include "bgfxbackend.h"
#include "ion.h"
#include "mutatedlook.h"
#include "blight.h"
#include "building.h"
#include "gpusprite.h"
#include "gpupost.h"
#include "gpulight.h"
#include "shaderfx.h"
#include "gputerrain.h"
#include "infantry.h"
#include "objtype.h"
#include "techno.h"
#include "terrain.h"
#include "turretsink.h"
#include "unit.h"
#include "team.h"
#include "house.h"
#include "houstype.h"
#include "hud.h"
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
#include "cheats.h"
#include "debug.h"
#include "globals.h"
#include "ini.h"
#include "observerzoom.h"
#include "paveplan.h"
#include "ramp.hh"
#include "vein.h"
#include "moveprev.h"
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
	int Moon = -1;
};

std::vector<Shot> _Shots;

// Bench only: [Benchmark] BridgeTest<n>=hutX:hutY:destroyFrame:repairFrame[:aimX:aimY] brings down the bridge beside the aim cell (the hut cell if none) and repairs it
// the way an engineer entering the hut does. Changes the simulation of that run.
struct BridgeTest
{
	int HutX, HutY, DestroyFrame, RepairFrame, AimX, AimY;
};
std::vector<BridgeTest> _BridgeTests;

// Bench only: [Benchmark] Attack<n>=TYPE:x:y:targetX:targetY:frame (n up to 63) makes a vehicle, soldier or structure of that type for the local house at cell x,y, a
// vehicle facing the target cell, and at that frame orders it to fire on the target cell, again every 40 frames. Changes the simulation of that run.
struct AttackTest
{
	char Type[24];
	int X, Y, TargetX, TargetY, StartFrame;
	TechnoClass * Unit;
};
std::vector<AttackTest> _AttackTests;
bool _AttackMarks = false;
int _SpotDebug = 0;
float _LightTune[8] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
int _LightTuneCount = 0;

// Bench only: [Benchmark] Raid<n>=TYPE:x:y:toX:toY:frame:backFrame[:count] (n up to 15) makes count (default 1) vehicles or soldiers of
// that type for the first computer house that is not the local house's ally, near cell x,y on frame, orders them to cell toX,toY, and
// at backFrame (0: never) back to x,y. Changes the simulation of that run.
struct RaidTest
{
	char Type[24];
	int X, Y, ToX, ToY, Frame, BackFrame, Count;
	std::vector<TechnoClass *> Units;
};
std::vector<RaidTest> _RaidTests;
// Bench only: [Benchmark] BldEvent<n>=KIND:x:y:frame[:value] (n up to 15) acts on the structure at cell x,y on frame: sell, hurt (to value
// percent of full strength), off (switched off) or on. Changes the simulation of that run.
struct BldEventTest
{
	char Kind[8];
	int X, Y, Frame, Value;
};
std::vector<BldEventTest> _BldEvents;

// Bench only: [Benchmark] Place<n>=TYPE:x:y[:1] puts a finished structure of that type for the local house at cell x,y on frame 5; a trailing 1 keeps it selected. Changes the simulation of that run.
struct PlaceTest
{
	char Type[24];
	int X, Y, Select;
	BuildingClass * Building;
};
std::vector<PlaceTest> _PlaceTests;
// Bench only: [Benchmark] Face<n>=TYPE:x:y:dir puts a vehicle of the local house at cell x,y on frame 10, hull turned to dir (0 north .. 255); it stands on guard.
struct FaceTest
{
	char Type[24];
	int X, Y, Dir;
	bool Done;
};
std::vector<FaceTest> _FaceTests;
// Bench only: [Benchmark] WallSlope=TYPE:x:y:radius lays, from frame 5, short wall runs of the local house across up to
// six sloped cells within radius of cell x,y (x < 0: the house's first structure or else unit, once it has one), alternately along X and Y, and logs
// each run's cell and ramp. Changes the simulation of that run.
struct WallSlopeTest
{
	char Type[24];
	int X, Y, Radius;
	bool Done;
};
WallSlopeTest _WallSlope = {};
// Bench only: [Benchmark] PaveTest<n>=TYPE:x0:y0:x1:y1[:alt], one after another from frame 40: the local house is given
// 5000 credits, builds a pad of the type, and once it is ready the drag from x0,y0 to x1,y1 is run through
// PavePlan::Plan_Event (the PAVE_PLAN event's handler), with :alt as the Alt brush's removal (PLAN_REMOVE); the pavement
// cells of the rectangle and the credits before and after are logged. Changes the simulation of that run.
struct PaveTest
{
	char Type[24];
	int X0, Y0, X1, Y1;
	bool Alt;
	int State;		// 0 waiting, 1 building, 2 done.
};
std::vector<PaveTest> _PaveTests;
// Bench only: [Benchmark] PadTest=TYPE orders, on frames 40, 41 and 42, one aircraft of the type for the local house and
// logs each answer with the house's helipads, pad aircraft and queued pad aircraft (one helipad, one aircraft; padlimit.h); then turns the
// first helipad off (frame 44) and on (46), holds (48) and resumes (50) the order, rechecks the factories (52) and logs the card badge.
char _PadTest[24] = "";
// Bench only: [Benchmark] Fence<n>=TYPE:x:y:frame (n up to 15) places a structure of that type for the local house (or
// FenceHouse) at cell x,y on that frame as a player's placement does (it then builds up), or a vehicle of that type on guard;
// FenceWatch=x0:y0:x1:y1 logs, on every frame where it changes, each laser fence post and section in that rectangle
// and each vehicle or soldier there. Changes the simulation of that run.
struct FenceTest
{
	char Type[24];
	int X, Y, Frame;
};
std::vector<FenceTest> _FenceTests;
bool _FenceFromYard = false;		// FenceFromYard=yes: the cells of Fence<n> and FenceWatch are offsets from the local house's first construction yard (else its first vehicle).
int _FenceWatch[4] = { 0, 0, -1, -1 };
std::string _FenceWatchLast;
int _FenceCensus = 0;				// FenceCensus=N: every N frames, each house's laser fence posts and sections by state.
int _FenceHouse = -1;				// FenceHouse=N: Fence<n> places for house N (the same house on every copy of a network game), not the local house.
// Bench only: ForceFirestorm raises every house's Firestorm wall on frame 30; FillSilos=<percent> fills every storage structure that far on frame 30. Both change the simulation of that run.
bool _ForceFirestorm = false;
int _FillSilos = 0;

// Bench only: [Benchmark] BurnTrees<n>=x:y:radius:frame sets every tree within radius cells of cell x,y alight at that frame, as a
// sparky hit would. Changes the simulation of that run.
struct BurnTest
{
	int X, Y, Radius, Frame;
};
std::vector<BurnTest> _BurnTests;

// Bench only: [Benchmark] Kill<n>=x:y:frame destroys the structure standing on cell x,y at that frame, as a forced C4 charge
// would. Changes the simulation of that run.
struct KillTest
{
	int X, Y, Frame;
};
std::vector<KillTest> _KillTests;

// Bench only: [Benchmark] Jumpjet<n>=x:y:toX:toY:frame makes a jumpjet soldier for the local house at cell x,y from frame 10 and at
// that frame orders it to cell toX,toY (12 or more cells away, so it flies). Changes the simulation of that run.
struct JumpjetTest
{
	int X, Y, ToX, ToY, Frame;
	InfantryClass * Soldier;
	bool Tried;
};
std::vector<JumpjetTest> _JumpjetTests;

// Bench only: [Benchmark] Cheats=flags:frame turns those cheats (cheats.h) on for the player at that frame of a campaign
// scenario. GodProbe=frame:check, at the first frame, walks one soldier of every house the player controls through the
// nearest Tiberium (a new Tiberium cell every 45 frames) and drives an enemy crusher at one more soldier; at both frames
// it logs every controlled house's objects and strength, and at the second each probe soldier. Both change the
// simulation of that run.
int _CheatFlags = 0;
int _CheatFrame = 0;
int _GodProbeFrame = 0;
int _GodProbeCheck = 0;
struct GodProbe
{
	int ID;				// The soldier's object ID (it may be deleted, so no pointer is kept).
	bool Crush;			// A crusher drives at it; otherwise it walks the Tiberium.
	int Start;
	char House[24];
};
std::vector<GodProbe> _GodProbes;
std::string _ShotDir;
std::string _DetailType;
bool _SlotReserve = true;
int _EffectsOff = 0;
int _IonStrength = 100;
int _MutatedLook = MutatedLook::VARIANT_DEFAULT;
bool _RevealAll = false;
bool _LampDebug = false;
bool _LampMarks = false;
bool _LampsOff = false;
bool _GarrisonShow = false;
int _EdgeDebug = 0;
int _ReflectDebug = 0;
int _EdgeOverscroll = 0;
int _ZoomTestUntil = -1;				// ShotViews entry 901:n: the last frame of the camera zoom test.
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
int _DrawEvery = 1;
int _VeinholeKill = 0;
// Bench only: BridgeHit=<frame>:<x>:<y> damages the bridge at that cell until a span falls; BridgeRepair=<frame> repairs it from that cell.
int _BridgeHitFrame = 0;
int _BridgeHitX = 0;
int _BridgeHitY = 0;
int _BridgeRepair = 0;
// Bench only: AnimDemo=<first frame>:<every>:<cell x>:<cell y>:<NAME/NAME/...> starts each named animation in a row
// of cells two apart from the cell, again every <every> frames, so a burst of shots shows all their stages.
int _AnimDemoFrom = 0;
int _AnimDemoEvery = 0;
int _AnimDemoX = 0;
int _AnimDemoY = 0;
char _AnimDemoNames[512] = {};
int _FirestormOn = 0;
int _LightModeAt[4] = {};		// Bench only: LightMode=<frame>[:<frame>...] steps the local house's Light Towers then (spotlight.h).
int _ArmedIndex = -1;
// Bench only: PauseAt opens the in-game menu at that frame and closes it after PauseHold passes of its loop; ShotBurst=<frame>:<count> takes an image every frame.
int _PauseAt = 0;
int _PauseHold = 90;
int _PauseState = 0;					// 0 not yet, 1 the menu is up, 2 done.
int _PausePasses = 0;
int _BurstFrom = 0;
int _BurstCount = 0;
int _BurstLast = -1;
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
	_GarrisonShow = ini.Get_Bool("Benchmark", "GarrisonShow", false);
	_DriveFrame = ini.Get_Int("Benchmark", "DriveFrame", 0);
	_DriveX = ini.Get_Int("Benchmark", "DriveX", 0);
	_DriveY = ini.Get_Int("Benchmark", "DriveY", 0);
	_DriveCount = std::max(1, ini.Get_Int("Benchmark", "DriveCount", 1));
	_DriveFromX = ini.Get_Int("Benchmark", "DriveFromX", 0);
	_DriveFromY = ini.Get_Int("Benchmark", "DriveFromY", 0);
	ini.Get_String("Benchmark", "DriveType", "", _DriveType, sizeof(_DriveType));
	_EdgeDebug = std::clamp(ini.Get_Int("Benchmark", "EdgeDebug", 0), 0, 9);
	_ReflectDebug = std::clamp(ini.Get_Int("Benchmark", "ReflectDebug", 0), 0, 3);
	_ZoomTestUntil = -1;
	_EdgeOverscroll = std::clamp(ini.Get_Int("Benchmark", "EdgeOverscroll", 0), 0, 512);
	_ShotLag = std::clamp(ini.Get_Int("Benchmark", "ShotLag", 6), 1, 6);
	_DrawEvery = std::clamp(ini.Get_Int("Benchmark", "DrawEvery", 1), 1, 4);
	_VeinholeKill = ini.Get_Int("Benchmark", "VeinholeKill", 0);
	{
		char hit[64] = "";
		ini.Get_String("Benchmark", "BridgeHit", "", hit, sizeof(hit));
		if (std::sscanf(hit, "%d:%d:%d", &_BridgeHitFrame, &_BridgeHitX, &_BridgeHitY) != 3) {
			_BridgeHitFrame = 0;
		}
		_BridgeRepair = ini.Get_Int("Benchmark", "BridgeRepair", 0);
		char demo[600] = {};
		ini.Get_String("Benchmark", "AnimDemo", "", demo, sizeof(demo));
		_AnimDemoFrom = 0;
		if (demo[0] != '\0' && std::sscanf(demo, "%d:%d:%d:%d:%511s", &_AnimDemoFrom, &_AnimDemoEvery, &_AnimDemoX, &_AnimDemoY, _AnimDemoNames) != 5) {
			_AnimDemoFrom = 0;
		}
		char text[48];
		_CheatFlags = 0;
		_CheatFrame = 0;
		ini.Get_String("Benchmark", "Cheats", "", text, sizeof(text));
		if (text[0] == 0 || sscanf(text, "%d:%d", &_CheatFlags, &_CheatFrame) != 2) {
			_CheatFlags = 0;
		}
		_GodProbeFrame = 0;
		_GodProbeCheck = 0;
		_GodProbes.clear();
		ini.Get_String("Benchmark", "GodProbe", "", text, sizeof(text));
		if (text[0] == 0 || sscanf(text, "%d:%d", &_GodProbeFrame, &_GodProbeCheck) != 2) {
			_GodProbeFrame = 0;
		}
	}
	_FirestormOn = ini.Get_Int("Benchmark", "FirestormOn", 0);
	{
		char text[64];
		ini.Get_String("Benchmark", "LightMode", "", text, sizeof(text));
		for (int & f : _LightModeAt) f = 0;
		std::sscanf(text, "%d:%d:%d:%d", &_LightModeAt[0], &_LightModeAt[1], &_LightModeAt[2], &_LightModeAt[3]);
	}
	_PauseAt = ini.Get_Int("Benchmark", "PauseAt", 0);
	_PauseHold = std::clamp(ini.Get_Int("Benchmark", "PauseHold", 90), 4, 5000);
	_PauseState = 0;
	_PausePasses = 0;
	{
		char burst[48];
		ini.Get_String("Benchmark", "ShotBurst", "", burst, sizeof(burst));
		_BurstFrom = 0;
		_BurstCount = 0;
		_BurstLast = -1;
		if (sscanf(burst, "%d:%d", &_BurstFrom, &_BurstCount) != 2) {
			_BurstCount = 0;
		}
	}
	MovePreview::Bench_Configure(ini);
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
	_MutatedLook = std::clamp(ini.Get_Int("Benchmark", "MutatedLook", MutatedLook::VARIANT_DEFAULT), 0, MutatedLook::VARIANT_COUNT - 1);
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
	_BldEvents.clear();
	for (int i = 0; i < 16; i++) {
		char key[32];
		char text[96];
		snprintf(key, sizeof(key), "BldEvent%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		BldEventTest t = {};
		if (text[0] != 0 && sscanf(text, "%7[^:]:%d:%d:%d:%d", t.Kind, &t.X, &t.Y, &t.Frame, &t.Value) >= 4) {
			_BldEvents.push_back(t);
		}
	}
	_RaidTests.clear();
	for (int i = 0; i < 16; i++) {
		char key[32];
		char text[96];
		snprintf(key, sizeof(key), "Raid%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		RaidTest t = {};
		t.Count = 1;
		if (text[0] != 0 && sscanf(text, "%23[^:]:%d:%d:%d:%d:%d:%d:%d", t.Type, &t.X, &t.Y, &t.ToX, &t.ToY, &t.Frame, &t.BackFrame, &t.Count) >= 7) {
			t.Count = std::clamp(t.Count, 1, 12);
			_RaidTests.push_back(t);
		}
	}
	{
		// Bench only: SinkTune=turretPixels:foot replaces the sinking laser turret's turret travel and foot line; SinkForce=0..1 holds every one at that sink amount.
		char text[64];
		int travel = 0;
		int foot = 0;
		ini.Get_String("Benchmark", "SinkTune", "", text, sizeof(text));
		if (text[0] != 0 && sscanf(text, "%d:%d", &travel, &foot) == 2) {
			TurretSink::Bench_Tune(travel, foot);
		}
		ini.Get_String("Benchmark", "SinkForce", "", text, sizeof(text));
		TurretSink::Bench_Force(text[0] != 0 ? static_cast<float>(atof(text)) : -1.0f);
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
	_FaceTests.clear();
	for (int i = 0; i < 16; i++) {
		char key[32];
		char text[96];
		snprintf(key, sizeof(key), "Face%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		FaceTest t = {};
		if (text[0] != 0 && sscanf(text, "%23[^:]:%d:%d:%d", t.Type, &t.X, &t.Y, &t.Dir) == 4) {
			_FaceTests.push_back(t);
		}
	}
	{
		char text[96];
		_WallSlope = {};
		ini.Get_String("Benchmark", "WallSlope", "", text, sizeof(text));
		if (text[0] == 0 || sscanf(text, "%23[^:]:%d:%d:%d", _WallSlope.Type, &_WallSlope.X, &_WallSlope.Y, &_WallSlope.Radius) != 4) {
			_WallSlope.Done = true;
		}
	}
	ini.Get_String("Benchmark", "PadTest", "", _PadTest, sizeof(_PadTest));
	_PaveTests.clear();
	for (int i = 0; i < 8; i++) {
		char key[32];
		char text[96];
		snprintf(key, sizeof(key), "PaveTest%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		PaveTest t = {};
		char mode[8] = "";
		int const fields = (text[0] != 0) ? sscanf(text, "%23[^:]:%d:%d:%d:%d:%7s", t.Type, &t.X0, &t.Y0, &t.X1, &t.Y1, mode) : 0;
		if (fields >= 5) {
			t.Alt = (fields == 6 && _stricmp(mode, "alt") == 0);
			_PaveTests.push_back(t);
		}
	}
	_FenceTests.clear();
	for (int i = 0; i < 16; i++) {
		char key[32];
		char text[96];
		snprintf(key, sizeof(key), "Fence%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		FenceTest t = {};
		if (text[0] != 0 && sscanf(text, "%23[^:]:%d:%d:%d", t.Type, &t.X, &t.Y, &t.Frame) == 4) {
			_FenceTests.push_back(t);
		}
	}
	{
		char text[96];
		ini.Get_String("Benchmark", "FenceWatch", "", text, sizeof(text));
		if (text[0] == 0 || sscanf(text, "%d:%d:%d:%d", &_FenceWatch[0], &_FenceWatch[1], &_FenceWatch[2], &_FenceWatch[3]) != 4) {
			_FenceWatch[2] = -1;
		}
		_FenceWatchLast.clear();
		_FenceFromYard = ini.Get_Bool("Benchmark", "FenceFromYard", false);
		_FenceCensus = std::max(0, ini.Get_Int("Benchmark", "FenceCensus", 0));
		_FenceHouse = ini.Get_Int("Benchmark", "FenceHouse", -1);
	}
	_ForceFirestorm = ini.Get_Bool("Benchmark", "ForceFirestorm", false);
	_FillSilos = std::clamp(ini.Get_Int("Benchmark", "FillSilos", 0), 0, 100);
	_BurnTests.clear();
	_JumpjetTests.clear();
	_KillTests.clear();
	for (int i = 0; i < 16; i++) {
		char key[32];
		char text[96];
		snprintf(key, sizeof(key), "Kill%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		KillTest k = {};
		if (text[0] != 0 && sscanf(text, "%d:%d:%d", &k.X, &k.Y, &k.Frame) == 3) {
			_KillTests.push_back(k);
		}
	}
	ShaderFX::Bench_Tree_Burn(!ini.Get_Bool("Benchmark", "TreeBurnOff", false));
	ShaderFX::Bench_Jumpjet_Trails(!ini.Get_Bool("Benchmark", "JumpjetTrailOff", false));
	for (int i = 0; i < 8; i++) {
		char key[32];
		char text[96];
		snprintf(key, sizeof(key), "BurnTrees%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		BurnTest b = {};
		if (text[0] != 0 && sscanf(text, "%d:%d:%d:%d", &b.X, &b.Y, &b.Radius, &b.Frame) == 4) {
			_BurnTests.push_back(b);
		}
		snprintf(key, sizeof(key), "Jumpjet%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		JumpjetTest j = {};
		if (text[0] != 0 && sscanf(text, "%d:%d:%d:%d:%d", &j.X, &j.Y, &j.ToX, &j.ToY, &j.Frame) == 5) {
			_JumpjetTests.push_back(j);
		}
	}
	_AttackTests.clear();
	_AttackMarks = ini.Get_Bool("Benchmark", "AttackMarks", false);
	_SpotDebug = ini.Get_Int("Benchmark", "SpotDebug", 0);
	// Bench only: LightDebug=1 draws how the light pass places the pixels near a tower pool; LightTune=a,b,... replaces look constants under test.
	GpuLight_Set_Debug(ini.Get_Int("Benchmark", "LightDebug", 0));
	{
		char tune[128];
		ini.Get_String("Benchmark", "LightTune", "", tune, sizeof(tune));
		_LightTuneCount = 0;
		for (char * tok = strtok(tune, ","); tok != NULL && _LightTuneCount < 8; tok = strtok(NULL, ",")) {
			_LightTune[_LightTuneCount++] = static_cast<float>(atof(tok));
		}
	}
	{
		// Bench only: NozzleTune=forward:side:up (leptons) replaces the Devil's Tongue's nozzle place.
		char text[64];
		float f = 0.0f, s = 0.0f, u = 0.0f;
		ini.Get_String("Benchmark", "NozzleTune", "", text, sizeof(text));
		if (text[0] != 0 && sscanf(text, "%f:%f:%f", &f, &s, &u) == 3) {
			ShaderFX::Bench_Nozzle(f, s, u);
		}
	}
	for (int i = 0; i < 64; i++) {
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
		int moon = -1;
		if (sscanf(text, "%23[^:]:%31[^:]:%d:%d:%d:%d", env, kind, &level, &hour, &mode, &moon) >= 2) {
			shot.HasWeather = true;
			snprintf(shot.Env, sizeof(shot.Env), "%s", env);
			snprintf(shot.Kind, sizeof(shot.Kind), "%s", kind);
			shot.Level = level;
			shot.Hour = hour;
			shot.Mode = mode;
			shot.Moon = moon;
			size_t const bang = strlen(shot.Kind);
			if (bang > 0 && shot.Kind[bang - 1] == '!') {
				shot.Kind[bang - 1] = 0;
				shot.Flash = true;
			}
		}
	}
}


static InfantryClass * God_Probe_Soldier(int id)
{
	for (int i = 0; i < Infantry.Count(); i++) {
		if (Infantry[i]->Fetch_ID() == id) return(Infantry[i]);
	}
	return(NULL);
}


// The Tiberium cell nearest to the soldier other than its own, that a soldier can stand on.
static Cell God_Probe_Tiberium(InfantryClass const * soldier)
{
	Cell const at = soldier->Get_Cell();
	Cell best = CELL_NONE;
	int bestdist = 0x7FFFFFFF;
	for (int y = -64; y <= 64; y++) {
		for (int x = -64; x <= 64; x++) {
			if (x == 0 && y == 0) continue;
			Cell const cell(at.X + x, at.Y + y);
			if (!Map.In_Local_Radar(cell)) continue;
			CellClass const & cref = Map[cell];
			if (cref.Tiberium_Type_Here() == TIBERIUM_NONE || !cref.Is_Clear_To_Move(SPEED_FOOT, true, true)) continue;
			int const dist = x * x + y * y;
			if (dist < bestdist) {
				bestdist = dist;
				best = cell;
			}
		}
	}
	return(best);
}


static void God_Census(char const * when)
{
	for (int h = 0; h < Houses.Count(); h++) {
		HouseClass const * house = Houses[h];
		if (!house->Is_Player_Control()) continue;
		int objects = 0;
		int strength = 0;
		int maximum = 0;
		for (int i = 0; i < Technos.Count(); i++) {
			TechnoClass const * techno = Technos[i];
			if (techno->House != house || techno->Strength <= 0) continue;
			objects++;
			strength += techno->Strength;
			maximum += (int)techno->Techno_Type_Class()->MaxStrength;
		}
		DebugString("[VIEWDIAG] god %s frame=%d house=%s god=%d objects=%d strength=%d/%d\n", when, (int)Frame, house->Class->IniName.c_str(),
			(int)Cheats::Is_On(house, CHEAT_GOD_MODE), objects, strength, maximum);
	}
}


static void God_Probe_Start(void)
{
	God_Census("start");
	for (int h = 0; h < Houses.Count(); h++) {
		HouseClass * house = Houses[h];
		if (!house->Is_Player_Control()) continue;
		for (int pass = 0; pass < 2; pass++) {
			bool const crush = pass == 1;
			if (crush && !_GodProbes.empty() && std::any_of(_GodProbes.begin(), _GodProbes.end(), [](GodProbe const & p) { return(p.Crush); })) break;
			InfantryClass * soldier = NULL;
			for (int i = 0; i < Infantry.Count() && soldier == NULL; i++) {
				InfantryClass * inf = Infantry[i];
				if (inf->House != house || inf->IsInLimbo || !inf->IsDown || inf->Strength <= 0) continue;
				bool used = false;
				for (GodProbe const & p : _GodProbes) used = used || p.ID == inf->Fetch_ID();
				if (!used) soldier = inf;
			}
			if (soldier == NULL) break;
			if (soldier->Team != NULL) soldier->Team->Remove(soldier);

			GodProbe probe = {};
			probe.ID = soldier->Fetch_ID();
			probe.Crush = crush;
			probe.Start = soldier->Strength;
			snprintf(probe.House, sizeof(probe.House), "%s", house->Class->IniName.c_str());

			if (!crush) {
				Cell const cell = God_Probe_Tiberium(soldier);
				if (cell == CELL_NONE) {
					DebugString("[VIEWDIAG] god probe tiberium: no Tiberium within 64 cells of soldier %d of %s\n", probe.ID, probe.House);
					continue;
				}
				soldier->Assign_Target(NULL);
				soldier->Assign_Mission(MISSION_MOVE);
				soldier->Assign_Destination(&Map[cell]);
				soldier->Commence();
				DebugString("[VIEWDIAG] god probe tiberium soldier=%d %s of %s at %d,%d to %d,%d strength=%d\n", probe.ID, soldier->Class->IniName.c_str(),
					probe.House, (int)soldier->Get_Cell().X, (int)soldier->Get_Cell().Y, (int)cell.X, (int)cell.Y, probe.Start);
			} else {
				HouseClass * enemy = NULL;
				for (int e = 0; e < Houses.Count() && enemy == NULL; e++) {
					if (!Houses[e]->Is_Player_Control() && !Houses[e]->Is_Ally(soldier) && !Houses[e]->Class->IsMultiplayPassive) enemy = Houses[e];
				}
				UnitTypeClass const * crusher = NULL;
				for (int u = 0; u < UnitTypes.Count() && crusher == NULL; u++) {
					UnitTypeClass const * type = UnitTypes[u];
					if (type->IsCrusher && !type->IsTrain && type->Speed == SPEED_TRACK && (type->Get_Weapon(0) == NULL || type->Get_Weapon(0)->Weapon == NULL) && !type->IsToHarvest && !type->IsToVeinHarvest) crusher = type;
				}
				if (enemy == NULL || crusher == NULL) break;
				UnitClass * unit = NULL;
				Cell const at = soldier->Get_Cell();
				for (int ring = 4; ring < 10 && unit == NULL; ring++) {
					for (int step = 0; step < 8 && unit == NULL; step++) {
						static int const dx[8] = {1, 1, 0, -1, -1, -1, 0, 1};
						static int const dy[8] = {0, 1, 1, 1, 0, -1, -1, -1};
						Cell const cell(at.X + dx[step] * ring, at.Y + dy[step] * ring);
						if (!Map.In_Local_Radar(cell) || !Map[cell].Is_Clear_To_Move(SPEED_TRACK, false, false)) continue;
						unit = (UnitClass *)crusher->Create_One_Of(enemy);
						if (unit != NULL && !unit->Unlimbo(Map[cell].Cell_Coord(), DIR_N)) {
							delete unit;
							unit = NULL;
						}
					}
				}
				if (unit == NULL) break;
				soldier->Assign_Target(NULL);
				soldier->Assign_Destination(NULL);
				soldier->Assign_Mission(MISSION_SLEEP);
				unit->Assign_Mission(MISSION_MOVE);
				unit->Assign_Destination(&Map[at]);
				unit->Commence();
				DebugString("[VIEWDIAG] god probe crush soldier=%d %s of %s at %d,%d by %s of %s at %d,%d strength=%d\n", probe.ID, soldier->Class->IniName.c_str(),
					probe.House, (int)at.X, (int)at.Y, unit->Class->IniName.c_str(), enemy->Class->IniName.c_str(), (int)unit->Get_Cell().X, (int)unit->Get_Cell().Y, probe.Start);
			}
			_GodProbes.push_back(probe);
		}
	}
}


static void God_Probe_Walk(void)
{
	for (GodProbe const & probe : _GodProbes) {
		InfantryClass * soldier = probe.Crush ? NULL : God_Probe_Soldier(probe.ID);
		if (soldier == NULL || soldier->IsInLimbo || soldier->Strength <= 0) continue;
		Cell const cell = God_Probe_Tiberium(soldier);
		if (cell == CELL_NONE) continue;
		soldier->Assign_Mission(MISSION_MOVE);
		soldier->Assign_Destination(&Map[cell]);
		soldier->Commence();
	}
}


static void God_Probe_Check(void)
{
	God_Census("check");
	for (GodProbe const & probe : _GodProbes) {
		InfantryClass const * soldier = God_Probe_Soldier(probe.ID);
		DebugString("[VIEWDIAG] god result soldier=%d of %s %s alive=%d strength=%d start=%d\n", probe.ID, probe.House, probe.Crush ? "crush" : "tiberium",
			(int)(soldier != NULL && soldier->Strength > 0), soldier != NULL ? (int)soldier->Strength : 0, probe.Start);
	}
}


void Viewdiag_Tick(void)
{
	if (_CheatFlags != 0 && Frame == _CheatFrame) {
		Cheats::Bench_Turn_On(_CheatFlags);
	}
	if (_GodProbeFrame > 0 && Frame == _GodProbeFrame) {
		God_Probe_Start();
	} else if (_GodProbeFrame > 0 && Frame > _GodProbeFrame && Frame < _GodProbeCheck && (Frame - _GodProbeFrame) % 45 == 0) {
		God_Probe_Walk();
	}
	if (_GodProbeCheck > 0 && Frame == _GodProbeCheck) {
		God_Probe_Check();
	}
	MovePreview::Bench_Tick();
	if (_ScrollPath && TacticalMap != NULL && Frame >= 2) {
		// A fixed path around the starting view: the camera is presentation state, not simulation state.
		if (!_ScrollStarted) {
			_ScrollOrigin = TacticalMap->Get_Tactical_Position();
			_ScrollStarted = true;
		}
		int const t = ((int)Frame - 2) * _ScrollSpeed;
		TacticalMap->Set_Tactical_Position(_ScrollOrigin + Point2D(Triangle(t, 1400) - 700, Triangle(t * 5 / 8, 800) - 400));
	}
	if (_ZoomTestUntil >= 0 && Frame <= _ZoomTestUntil && TacticalMap != NULL) {
		// Scroll input every frame of the test, applied as the main loop applies it before a frame is drawn.
		int distance = 16;
		Map.Scroll_Map(FACING_E, distance, true);
		TacticalMap->AI();
	}
	if (_Zoom > 1.0f && TacticalMap != NULL && Frame >= 3 && Frame <= 90 && Camera_Zoom_Target() < _Zoom - 0.01f) {
		// Asked again while the target is short of it: the start of a match puts the zoom back to its starting value.
		Camera_Zoom_Step(4.0f * std::log2(_Zoom / Camera_Zoom_Target()), false);
		DebugString("[VIEWDIAG] zoom asked=%.2f takes_input=%d target=%.2f\n", _Zoom, (int)Camera_Zoom_Takes_Input(), Camera_Zoom_Target());
	}
	if ((_ForceSelect || _ForceDamage || _ForceRepair || _ForcePowerOff || _ForceLoad) && TacticalMap != NULL && Frame >= 2) {
		Force_Indicators();
	}
	if (_PauseAt > 0 && Frame >= _PauseAt && _PauseState == 0 && SpecialDialog == SDLG_NONE) {
		SpecialDialog = SDLG_OPTIONS;
		_PauseState = 1;
		DebugString("[VIEWDIAG] pause: menu asked at frame %d\n", (int)Frame);
	}
	if (_BurstCount > 0 && Frame >= _BurstFrom && Frame < _BurstFrom + _BurstCount && Frame != _BurstLast) {
		_BurstLast = Frame;
		char path[300];
		snprintf(path, sizeof(path), "%s%sBURST_%d.BMP", _ShotDir.c_str(), _ShotDir.empty() ? "" : "\\", (int)Frame);
		Backend_Request_Screenshot(path, 0, 0, 0, 0, 0, 0);
	}
	if (_GarrisonShow && Frame == 10) {
		Garrison_Look_Dump();
	}
	for (int const at : _LightModeAt) {
		if (at > 0 && Frame == at && PlayerPtr != NULL) {
			// The order a click on the selected tower sends, for each of the local house's Light Towers.
			int sent = 0;
			for (int i = 0; i < Buildings.Count(); i++) {
				sent += BuildingLight_Mode_Order(Buildings[i]) ? 1 : 0;
			}
			DebugString("[VIEWDIAG] light mode orders: %d\n", sent);
		}
	}
	if (_FirestormOn > 0 && Frame == _FirestormOn && PlayerPtr != NULL) {
		// Bench only: FirestormOn=<frame> turns the local house's Firestorm defence on then (its generators glow).
		PlayerPtr->Activate_Firestorm();
		DebugString("[VIEWDIAG] firestorm on: %d\n", PlayerPtr->FirestormDefenseActivated ? 1 : 0);
	}
	if (_BridgeHitFrame > 0 && Frame == _BridgeHitFrame) {
		Cell const at(_BridgeHitX, _BridgeHitY);
		int hits = 0;
		bool fell = false;
		while (!fell && hits < 16 && Map.Is_Valid(at)) {
			fell = Map.Damage_Bridge(at);
			hits++;
		}
		DebugString("[VIEWDIAG] bridge hit at %d,%d: %d hits, span fell=%d\n", _BridgeHitX, _BridgeHitY, hits, fell ? 1 : 0);
	}
	if (_BridgeRepair > 0 && Frame == _BridgeRepair && _BridgeHitFrame > 0) {
		Map.Repair_Bridge(Cell(_BridgeHitX, _BridgeHitY));
		DebugString("[VIEWDIAG] bridge repaired from the hit cell\n");
	}
	if (_AnimDemoFrom > 0 && Frame >= _AnimDemoFrom && (_AnimDemoEvery <= 0 ? Frame == _AnimDemoFrom : (Frame - _AnimDemoFrom) % _AnimDemoEvery == 0)) {
		char names[512];
		std::snprintf(names, sizeof(names), "%s", _AnimDemoNames);
		int slot = 0;
		for (char * name = std::strtok(names, "/"); name != NULL; name = std::strtok(NULL, "/"), slot++) {
			AnimType const type = AnimTypeClass::From_Name(name);
			if (type == ANIM_NONE) {
				DebugString("[VIEWDIAG] anim demo: no animation %s\n", name);
				continue;
			}
			Coord const at = Cell(_AnimDemoX + 2 * slot, _AnimDemoY).As_Coord();
			new AnimClass(AnimTypes[type], Coord(at.X, at.Y, Map.Get_Height_GL(at)));
		}
		DebugString("[VIEWDIAG] anim demo at frame %d: %d names\n", (int)Frame, slot);
	}
	if (_VeinholeKill > 0 && Frame == _VeinholeKill) {
		// Bench only: VeinholeKill=<frame> destroys every veinhole monster then, so its patch withers.
		for (int i = VeinholeMonsterClass::VeinholeMonsters.Count() - 1; i >= 0; i--) {
			VeinholeMonsterClass * m = VeinholeMonsterClass::VeinholeMonsters[i];
			int damage = 1000000;
			ResultType const r = (m != NULL && !m->IsDead) ? m->Take_Damage(damage, 0, Rule->C4Warhead, NULL, true, false) : RESULT_NONE;
			DebugString("[VIEWDIAG] veinhole %d at %d,%d result=%d\n", i, m != NULL ? (int)m->CellID.X : -1, m != NULL ? (int)m->CellID.Y : -1, (int)r);
		}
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
	if (!_WallSlope.Done && PlayerPtr != NULL && Frame >= 5) {
		StructType const id = BuildingTypeClass::From_Name(_WallSlope.Type);
		Cell centre(_WallSlope.X, _WallSlope.Y);
		bool found = _WallSlope.X >= 0;
		for (int index = 0; index < Buildings.Count() && !found; index++) {
			if (Buildings[index] != NULL && Buildings[index]->House == PlayerPtr && !Buildings[index]->IsInLimbo) {
				centre = Buildings[index]->Center_Coord().As_Cell();
				found = true;
			}
		}
		for (int index = 0; index < Units.Count() && !found; index++) {
			if (Units[index] != NULL && Units[index]->House == PlayerPtr && !Units[index]->IsInLimbo) {
				centre = Units[index]->Center_Coord().As_Cell();
				found = true;
			}
		}
		_WallSlope.Done = found || Frame >= 300;
		std::vector<Cell> picks;
		int const r = found ? std::clamp(_WallSlope.Radius, 1, 80) : -1;
		for (int dy = -r; dy <= r && id != STRUCT_NONE && picks.size() < 6; dy++) {
			for (int dx = -r; dx <= r && picks.size() < 6; dx++) {
				Cell const cell((int)centre.X + dx, (int)centre.Y + dy);
				if (!Map.In_Radar(cell) || Map[cell].Ramp == RAMP_NONE || Map[cell].Cell_Building() != NULL || Map[cell].Overlay != OVERLAY_NONE) continue;
				bool apart = true;
				for (Cell const & other : picks) {
					apart = apart && std::max(std::abs((int)other.X - (int)cell.X), std::abs((int)other.Y - (int)cell.Y)) >= 5;
				}
				if (!apart) continue;
				bool const along_x = (picks.size() % 2) == 0;
				int laid = 0;
				for (int k = -2; k <= 2; k++) {
					Cell const at = along_x ? Cell((int)cell.X + k, (int)cell.Y) : Cell((int)cell.X, (int)cell.Y + k);
					if (!Map.In_Radar(at) || Map[at].Cell_Building() != NULL || Map[at].Overlay != OVERLAY_NONE) continue;
					BuildingClass * wall = (BuildingClass *)BuildingTypes[(int)id]->Create_One_Of(PlayerPtr);
					if (wall != NULL && wall->Unlimbo(Coord(at), DIR_N)) {
						laid++;
					} else if (wall != NULL) {
						delete wall;
					}
				}
				picks.push_back(cell);
				DebugString("[VIEWDIAG] wallslope run %d at %d,%d ramp=%d along=%c laid=%d\n", (int)picks.size(), (int)cell.X, (int)cell.Y, (int)Map[cell].Ramp, along_x ? 'X' : 'Y', laid);
			}
		}
		if (_WallSlope.Done) {
			DebugString("[VIEWDIAG] wallslope frame %d centre %d,%d runs=%d\n", (int)Frame, (int)centre.X, (int)centre.Y, (int)picks.size());
		}
	}
	if (_PadTest[0] != 0 && PlayerPtr != NULL && (Frame == 40 || Frame == 41 || Frame == 42 || Frame == 600)) {
		AircraftType const id = AircraftTypeClass::From_Name(_PadTest);
		if (id != AIRCRAFT_NONE) {
			AircraftTypeClass const * type = AircraftTypes[(int)id];
			int const before_full = (int)PlayerPtr->Is_Pad_Aircraft_Full(type);
			int const answer = (Frame == 600) ? -1 : (int)PlayerPtr->Begin_Production(RTTI_AIRCRAFTTYPE, (int)id);
			DebugString("[VIEWDIAG] padtest frame %d %s can_build=%d full_before=%d begin=%d pads=%d owned=%d queued=%d full_after=%d\n", (int)Frame, _PadTest,
				PlayerPtr->Can_Build(type, false, false), before_full, answer, PlayerPtr->Pads_Owned(), PlayerPtr->Pad_Aircraft_Owned(), PlayerPtr->Pad_Aircraft_Queued(), (int)PlayerPtr->Is_Pad_Aircraft_Full(type));
			if (Frame == 600) {
				char badge[24];
				bool const lock = Hud_Card_Badge(RTTI_AIRCRAFTTYPE, (int)id, NULL, badge, sizeof(badge));
				DebugString("[VIEWDIAG] padtest frame 600 %s card badge=%s lock=%d\n", _PadTest, badge, (int)lock);
			}
		}
	}
	// Then, with every pad taken: a pad's power off and on again (Update_Factories), a hold and a resume of the order in production.
	if (_PadTest[0] != 0 && PlayerPtr != NULL && (Frame == 44 || Frame == 46 || Frame == 48 || Frame == 50 || Frame == 52)) {
		AircraftType const id = AircraftTypeClass::From_Name(_PadTest);
		if (id != AIRCRAFT_NONE) {
			AircraftTypeClass const * type = AircraftTypes[(int)id];
			BuildingClass * pad = NULL;
			for (int i = 0; i < Buildings.Count() && pad == NULL; i++) {
				BuildingClass * b = Buildings[i];
				if (b != NULL && b->House == PlayerPtr && !b->IsInLimbo && b->Class->ToBuild == RTTI_AIRCRAFTTYPE) {
					pad = b;
				}
			}
			char const * step = "";
			int answer = -1;
			if (Frame == 44) {
				step = "pad power off";
				if (pad != NULL) pad->Turn_Off();
			} else if (Frame == 46) {
				step = "pad power on";
				if (pad != NULL) pad->Turn_On();
			} else if (Frame == 48) {
				step = "hold";
				answer = (int)PlayerPtr->Suspend_Production(RTTI_AIRCRAFTTYPE, (int)id);
			} else if (Frame == 50) {
				step = "resume (PRODUCE)";
				answer = (int)PlayerPtr->Begin_Production(RTTI_AIRCRAFTTYPE, (int)id);
			} else {
				step = "factories rechecked";
				PlayerPtr->Update_Factories(RTTI_AIRCRAFTTYPE);
			}
			FactoryClass * f = PlayerPtr->Fetch_Factory(RTTI_AIRCRAFTTYPE, (int)id);
			TechnoClass const * object = (f != NULL) ? f->Get_Object() : NULL;
			char badge[24];
			bool const lock = Hud_Card_Badge(RTTI_AIRCRAFTTYPE, (int)id, (object != NULL && object->TClass == type) ? f : NULL, badge, sizeof(badge));
			DebugString("[VIEWDIAG] padtest frame %d %s: %s answer=%d pad_on=%d in_production=%s suspended=%d building=%d completion=%d queued_in_factory=%d pads=%d owned=%d queued=%d full=%d card=%s lock=%d\n",
				(int)Frame, _PadTest, step, answer, (pad != NULL) ? (int)pad->IsOn : -1, (object != NULL) ? object->TClass->Name() : "none",
				(f != NULL) ? (int)f->Is_Suspended() : -1, (f != NULL) ? (int)f->Is_Building() : -1, (f != NULL) ? f->Completion() : -1,
				(f != NULL) ? f->Pending_Count() - ((object != NULL) ? 1 : 0) : -1, PlayerPtr->Pads_Owned(), PlayerPtr->Pad_Aircraft_Owned(), PlayerPtr->Pad_Aircraft_Queued(),
				(int)PlayerPtr->Is_Pad_Aircraft_Full(type), badge, (int)lock);
		}
	}
	for (size_t i = 0; i < _PaveTests.size() && PlayerPtr != NULL && Frame >= 40; i++) {
		PaveTest & t = _PaveTests[i];
		if (t.State == 2) continue;
		StructType const id = BuildingTypeClass::From_Name(t.Type);
		if (id == STRUCT_NONE) {
			DebugString("[VIEWDIAG] pavetest %d: no type %s\n", (int)i, t.Type);
			t.State = 2;
			continue;
		}
		BuildingTypeClass * type = BuildingTypes[(int)id];
		auto count = [&](void) {
			int paved = 0;
			for (int y = std::min(t.Y0, t.Y1); y <= std::max(t.Y0, t.Y1); y++) {
				for (int x = std::min(t.X0, t.X1); x <= std::max(t.X0, t.X1); x++) {
					paved += (Map.In_Radar(Cell(x, y)) && PavePlan::Is_Pavement(Map[Cell(x, y)], type)) ? 1 : 0;
				}
			}
			return(paved);
		};
		if (t.State == 0) {
			// The sidebar shows the type's tab, and the log lists that tab's structure cards.
			int const tab = SidebarClass::Tab_For_Type(RTTI_BUILDINGTYPE, (int)id);
			Map.Set_Active_Tab(tab);
			std::string cards;
			for (int c = 0; c < SidebarClass::COLUMNS; c++) {
				for (int b = 0; b < Map.Column[c].BuildableCount; b++) {
					auto const & card = Map.Column[c].Buildables[b];
					if (card.BuildableType == RTTI_BUILDINGTYPE && SidebarClass::Tab_For_Type(RTTI_BUILDINGTYPE, card.BuildableID) == tab) {
						cards += std::string(cards.empty() ? "" : " ") + BuildingTypes[card.BuildableID]->Name();
					}
				}
			}
			DebugString("[VIEWDIAG] pavetest %d: sidebar tab %d cards: %s\n", (int)i, tab, cards.c_str());
			PlayerPtr->Refund_Money(5000);
			int const begun = (int)PlayerPtr->Begin_Production(RTTI_BUILDINGTYPE, (int)id);
			DebugString("[VIEWDIAG] pavetest %d: %s can_build=%d remove=%d begin=%d\n", (int)i, t.Type, PlayerPtr->Can_Build(type, false, false), (int)type->IsPaveRemove, begun);
			t.State = 1;
		} else if (PavePlan::Pad_Ready(PlayerPtr, type)) {
			int const before = count();
			int const money = PlayerPtr->Available_Money();
			PavePlan::Plan_Event(PlayerPtr, (int)id, t.Alt ? PavePlan::PLAN_REMOVE : 0, Cell(t.X0, t.Y0), Cell(t.X1, t.Y1));
			DebugString("[VIEWDIAG] pavetest %d: %s%s frame %d pavement %d -> %d credits %d -> %d pad_kept=%d\n", (int)i, t.Type, t.Alt ? " alt" : "", (int)Frame, before, count(), money, PlayerPtr->Available_Money(), (int)PavePlan::Pad_Ready(PlayerPtr, type));
			PlayerPtr->Abandon_Production(RTTI_BUILDING, (int)id, true);	// A drag keeps the pad; the next test needs the factory.
			t.State = 2;
		} else if (Frame % 200 == 0) {
			DebugString("[VIEWDIAG] pavetest %d: waiting for the pad\n", (int)i);
		}
		break;
	}
	for (FaceTest & t : _FaceTests) {
		if (PlayerPtr == NULL || t.Done || Frame != 10) continue;
		t.Done = true;
		UnitType const id = UnitTypeClass::From_Name(t.Type);
		if (id == UNIT_NONE) continue;
		UnitClass * unit = (UnitClass *)UnitTypes[(int)id]->Create_One_Of(PlayerPtr);
		if (unit != NULL && unit->Unlimbo(Coord(Cell(t.X, t.Y), 0), (Dir256)(t.Dir & 255))) {
			unit->Assign_Mission(MISSION_GUARD);
			DebugString("[VIEWDIAG] face made %s at %d,%d dir=%d\n", t.Type, t.X, t.Y, t.Dir & 255);
		} else if (unit != NULL) {
			delete unit;
		}
	}
	if (_ForceFirestorm && Frame == 30) {
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass * building = Buildings[index];
			if (building != NULL && building->IsActive && building->Class->IsFirestormWall && building->House != NULL && !building->House->FirestormDefenseActivated) {
				building->House->Activate_Firestorm();
				DebugString("[VIEWDIAG] firestorm raised for house %d\n", (int)building->House->HeapID);
			}
		}
	}
	if (_FillSilos > 0 && Frame == 30) {
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass * building = Buildings[index];
			if (building != NULL && building->IsActive && !building->IsInLimbo && building->Class->Capacity > 0) {
				// Three parts of the first Tiberium to one of the second, so a silo's colour mix shows.
				int const want = building->Class->Capacity * _FillSilos / 100 - building->Storage.Get_Total_Amount();
				if (want > 0) {
					building->Storage.Increase_Amount(want - want / 4, 0);
					building->Storage.Increase_Amount(want / 4, 1);
					DebugString("[VIEWDIAG] filled %s to %d of %d\n", building->Class->IniName.c_str(), building->Storage.Get_Total_Amount(), building->Class->Capacity);
				}
			}
		}
	}
	for (BurnTest const & b : _BurnTests) {
		if (Frame > b.Frame && (Frame - b.Frame) % 100 == 0) {
			int fires = 0;
			int trees = 0;
			int strength = 0;
			for (int i = 0; i < Anims.Count(); i++) {
				AnimClass const * a = Anims[i];
				if (a != NULL && a->IsActive && a->xObject != NULL && a->xObject->RTTI == RTTI_TERRAIN) fires++;
			}
			for (int i = 0; i < Terrains.Count(); i++) {
				TerrainClass const * tree = Terrains[i];
				if (tree == NULL || !tree->IsActive || tree->IsInLimbo) continue;
				Cell const at = tree->Get_Cell();
				if (std::max(std::abs(at.X - b.X), std::abs(at.Y - b.Y)) > b.Radius + 2) continue;
				trees++;
				strength += tree->Strength;
			}
			DebugString("[VIEWDIAG] burn frame=%d tree fires=%d trees near=%d strength=%d rain=%d\n", (int)Frame, fires, trees, strength, IonStormClass::Sim_Rain_Level());
		}
		if (Frame != b.Frame) continue;
		int lit = 0;
		for (int i = 0; i < Terrains.Count(); i++) {
			TerrainClass * tree = Terrains[i];
			if (tree == NULL || !tree->IsActive || tree->IsInLimbo) continue;
			Cell const at = tree->Get_Cell();
			if (std::max(std::abs(at.X - b.X), std::abs(at.Y - b.Y)) > b.Radius) continue;
			if (tree->Catch_Fire()) {
				ShaderFX::Tree_Lit(*tree, COORD_NONE);
				lit++;
			}
		}
		DebugString("[VIEWDIAG] burn trees near %d,%d r=%d: %d lit, rain %d\n", b.X, b.Y, b.Radius, lit, IonStormClass::Sim_Rain_Level());
	}
	HouseClass * fence_house = (_FenceHouse >= 0 && _FenceHouse < Houses.Count()) ? Houses[_FenceHouse] : PlayerPtr;
	Cell fence_origin(0, 0);
	if (_FenceFromYard && fence_house != NULL) {
		if (fence_house->ConYards.Count() > 0) {
			fence_origin = fence_house->ConYards[0]->Center_Coord().As_Cell();
		} else {
			for (int index = 0; index < Units.Count(); index++) {
				if (Units[index] != NULL && Units[index]->House == fence_house && !Units[index]->IsInLimbo) {
					fence_origin = Units[index]->Center_Coord().As_Cell();
					break;
				}
			}
		}
		if (Frame == 1 || Frame % 100 == 0) DebugString("[FENCE] yard at %d,%d\n", (int)fence_origin.X, (int)fence_origin.Y);
	}
	for (FenceTest const & t : _FenceTests) {
		if (fence_house == NULL || Frame != t.Frame) continue;
		StructType const id = BuildingTypeClass::From_Name(t.Type);
		Cell const at((int)fence_origin.X + t.X, (int)fence_origin.Y + t.Y);
		UnitType const unit_id = UnitTypeClass::From_Name(t.Type);
		bool placed = false;
		if (id != STRUCT_NONE && Map.In_Radar(at)) {
			BuildingClass * building = (BuildingClass *)BuildingTypes[(int)id]->Create_One_Of(fence_house);
			if (building != NULL && building->Unlimbo(Coord(at), DIR_N)) {
				placed = true;
			} else if (building != NULL) {
				delete building;
			}
		} else if (unit_id != UNIT_NONE && Map.In_Radar(at)) {
			UnitClass * unit = (UnitClass *)UnitTypes[(int)unit_id]->Create_One_Of(fence_house);
			if (unit != NULL && unit->Unlimbo(Coord(at, 0), DIR_N)) {
				unit->Assign_Mission(MISSION_GUARD);
				placed = true;
			} else if (unit != NULL) {
				delete unit;
			}
		}
		DebugString("[FENCE] frame %d place %s at %d,%d -> %d\n", (int)Frame, t.Type, (int)at.X, (int)at.Y, (int)placed);
	}
	if (_FenceWatch[2] >= _FenceWatch[0] && fence_house != NULL) {
		std::string state;
		char part[96];
		int sections = 0;
		for (int y = fence_origin.Y + _FenceWatch[1]; y <= fence_origin.Y + _FenceWatch[3]; y++) {
			for (int x = fence_origin.X + _FenceWatch[0]; x <= fence_origin.X + _FenceWatch[2]; x++) {
				Cell const cell(x, y);
				if (!Map.In_Radar(cell)) continue;
				CellClass const & cptr = Map[cell];
				BuildingClass const * b = cptr.Cell_Building();
				if (b != NULL && b->Class->IsLaserFencePost) {
					snprintf(part, sizeof(part), " P%d,%d:%s:b%d:on%d", x, y, MissionClass::Mission_Name(b->Get_Mission()), (int)b->BState, (int)b->Is_Powered_On());
					state += part;
				} else if (b != NULL && b->Class->IsLaserFence) {
					snprintf(part, sizeof(part), " S%d,%d:f%d:%s:r%d", x, y, b->LaserFenceFrame, (b->LaserFenceFrame == 8 || b->LaserFenceFrame == 12) ? "open" : "LIVE", b->LaserFenceRise);
					state += part;
					sections++;
				}
				for (ObjectClass const * o = cptr.Cell_Occupier(); o != NULL; o = o->Next) {
					if (o->RTTI == RTTI_UNIT || o->RTTI == RTTI_INFANTRY) {
						snprintf(part, sizeof(part), " U%d,%d:%s:%d", x, y, o->Class_Of()->IniName.c_str(), (int)o->Strength);
						state += part;
					}
				}
			}
		}
		if (state != _FenceWatchLast) {
			_FenceWatchLast = state;
			DebugString("[FENCE] frame %d sections=%d credits=%d%s\n", (int)Frame, sections, (int)fence_house->Available_Money(), state.c_str());
		}
	}
	if (_FenceCensus > 0 && Frame > 0 && Frame % _FenceCensus == 0) {
		for (int h = 0; h < Houses.Count(); h++) {
			HouseClass const * house = Houses[h];
			int building = 0, ready = 0, rising = 0, live = 0, slack = 0;
			for (int index = 0; index < Buildings.Count(); index++) {
				BuildingClass const * b = Buildings[index];
				if (b == NULL || b->House != house || b->IsInLimbo) continue;
				if (b->Class->IsLaserFencePost) {
					(b->HasOpened ? ready : building)++;
				} else if (b->Class->IsLaserFence) {
					if (b->LaserFenceRise > 0) rising++;
					else if (b->LaserFenceFrame == 8 || b->LaserFenceFrame == 12) slack++;
					else live++;
				}
			}
			if (building + ready + rising + live + slack > 0) {
				DebugString("[FENCE] census frame %d house %s posts building=%d ready=%d sections rising=%d live=%d slack=%d\n", (int)Frame, house->Class->IniName.c_str(), building, ready, rising, live, slack);
			}
		}
	}
	for (KillTest const & k : _KillTests) {
		if (Frame != k.Frame) continue;
		BuildingClass * building = Map.In_Radar(Cell(k.X, k.Y)) ? Map[Cell(k.X, k.Y)].Cell_Building() : NULL;
		int damage = (building != NULL) ? (int)building->Strength : 0;
		ResultType const r = (building != NULL && damage > 0) ? building->Take_Damage(damage, 0, Rule->C4Warhead, NULL, true) : RESULT_NONE;
		DebugString("[VIEWDIAG] kill structure at %d,%d: %s result=%d\n", k.X, k.Y, building != NULL ? building->Class->IniName.c_str() : "none", (int)r);
	}
	for (JumpjetTest & j : _JumpjetTests) {
		if (PlayerPtr == NULL) break;
		if (Frame >= 10 && !j.Tried) {
			j.Tried = true;
			InfantryType const id = InfantryTypeClass::From_Name("JUMPJET");
			for (int ring = 0; id != INFANTRY_NONE && ring < 4 && j.Soldier == NULL; ring++) {
				for (int dy = -ring; dy <= ring && j.Soldier == NULL; dy++) {
					for (int dx = -ring; dx <= ring && j.Soldier == NULL; dx++) {
						if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
						InfantryClass * soldier = (InfantryClass *)InfantryTypes[(int)id]->Create_One_Of(PlayerPtr);
						if (soldier != NULL && soldier->Unlimbo(Coord(Cell(j.X + dx, j.Y + dy), 0), DIR_N)) {
							j.Soldier = soldier;
							DebugString("[VIEWDIAG] jumpjet made at %d,%d\n", j.X + dx, j.Y + dy);
						} else if (soldier != NULL) {
							delete soldier;
						}
					}
				}
			}
			if (j.Soldier == NULL) DebugString("[VIEWDIAG] could not make a jumpjet near %d,%d (type %d)\n", j.X, j.Y, (int)id);
		}
		if (j.Soldier != NULL && Frame == j.Frame && j.Soldier->IsActive) {
			j.Soldier->Assign_Destination(&Map[Cell(j.ToX, j.ToY)]);
			j.Soldier->Assign_Mission(MISSION_MOVE);
		}
		if (j.Soldier != NULL && Frame >= j.Frame && Frame % 10 == 0 && j.Soldier->IsActive) {
			Coord const at = j.Soldier->Center_Coord();
			DebugString("[VIEWDIAG] jumpjet frame=%d at=%d,%d,%d height=%d\n", (int)Frame, at.X, at.Y, at.Z, j.Soldier->HeightAGL);
		}
	}
	for (BldEventTest const & t : _BldEvents) {
		if (Frame != t.Frame) continue;
		BuildingClass * building = Map.In_Radar(Cell(t.X, t.Y)) ? Map[Cell(t.X, t.Y)].Cell_Building() : NULL;
		if (building == NULL || building->Strength <= 0) continue;
		if (_stricmp(t.Kind, "sell") == 0) {
			building->Sell_Back(1);
		} else if (_stricmp(t.Kind, "hurt") == 0) {
			building->Strength = std::clamp((int)building->Class->MaxStrength * t.Value / 100, 1, (int)building->Class->MaxStrength);
		} else if (_stricmp(t.Kind, "off") == 0) {
			building->IsOn = false;
		} else if (_stricmp(t.Kind, "on") == 0) {
			building->IsOn = true;
		}
		DebugString("[VIEWDIAG] structure event %s at %d,%d: %s\n", t.Kind, t.X, t.Y, building->Class->IniName.c_str());
	}
	for (RaidTest & t : _RaidTests) {
		if (PlayerPtr == NULL) break;
		if (Frame == t.Frame && t.Units.empty()) {
			HouseClass * enemy = NULL;
			for (int e = 0; e < Houses.Count() && enemy == NULL; e++) {
				if (Houses[e] != PlayerPtr && !Houses[e]->Is_Player_Control() && !Houses[e]->Is_Ally(PlayerPtr) && !Houses[e]->Class->IsMultiplayPassive) enemy = Houses[e];
			}
			UnitType const id = UnitTypeClass::From_Name(t.Type);
			InfantryType const inf = (id == UNIT_NONE) ? InfantryTypeClass::From_Name(t.Type) : INFANTRY_NONE;
			for (int ring = 0; ring < 8 && enemy != NULL && (int)t.Units.size() < t.Count; ring++) {
				for (int dy = -ring; dy <= ring && (int)t.Units.size() < t.Count; dy++) {
					for (int dx = -ring; dx <= ring && (int)t.Units.size() < t.Count; dx++) {
						if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
						Cell const cell(t.X + dx, t.Y + dy);
						if (!Map.In_Radar(cell) || Map[cell].Cell_Techno() != NULL || Map[cell].Cell_Building() != NULL) continue;
						TechnoClass * made = NULL;
						if (id != UNIT_NONE) {
							made = (TechnoClass *)UnitTypes[(int)id]->Create_One_Of(enemy);
						} else if (inf != INFANTRY_NONE) {
							made = (TechnoClass *)InfantryTypes[(int)inf]->Create_One_Of(enemy);
						}
						if (made != NULL && made->Unlimbo(Map[cell].Cell_Coord(), DIR_N)) {
							made->Assign_Mission(MISSION_MOVE);
							made->Assign_Destination(&Map[Cell(t.ToX, t.ToY)]);
							made->Commence();
							t.Units.push_back(made);
						} else if (made != NULL) {
							delete made;
						}
					}
				}
			}
			DebugString("[VIEWDIAG] raid made %d %s of %s near %d,%d to %d,%d\n", (int)t.Units.size(), t.Type, enemy != NULL ? enemy->Class->IniName.c_str() : "none", t.X, t.Y, t.ToX, t.ToY);
		}
		if (t.BackFrame > 0 && Frame == t.BackFrame) {
			for (TechnoClass * unit : t.Units) {
				if (unit != NULL && unit->IsActive && !unit->IsInLimbo && unit->Strength > 0) {
					unit->Assign_Target(NULL);
					unit->Assign_Mission(MISSION_MOVE);
					unit->Assign_Destination(&Map[Cell(t.X, t.Y)]);
					unit->Commence();
				}
			}
			DebugString("[VIEWDIAG] raid back to %d,%d\n", t.X, t.Y);
		}
	}
	for (AttackTest & t : _AttackTests) {
		if (PlayerPtr == NULL) break;
		if (Frame == 10 && t.Unit == NULL) {
			Coord const from(Cell(t.X, t.Y), 0);
			Coord const to(Cell(t.TargetX, t.TargetY), 0);
			Dir256 const facing = (Dir256)(DirType(std::atan2((double)(from.Y - to.Y), (double)(to.X - from.X))).Round_To_256() & 255);
			TechnoClass * made = NULL;
			UnitType const id = UnitTypeClass::From_Name(t.Type);
			InfantryType const inf = (id == UNIT_NONE) ? InfantryTypeClass::From_Name(t.Type) : INFANTRY_NONE;
			StructType const bld = (id == UNIT_NONE && inf == INFANTRY_NONE) ? BuildingTypeClass::From_Name(t.Type) : STRUCT_NONE;
			if (id != UNIT_NONE) {
				made = (TechnoClass *)UnitTypes[(int)id]->Create_One_Of(PlayerPtr);
			} else if (inf != INFANTRY_NONE) {
				made = (TechnoClass *)InfantryTypes[(int)inf]->Create_One_Of(PlayerPtr);
			} else if (bld != STRUCT_NONE) {
				made = (TechnoClass *)BuildingTypes[(int)bld]->Create_One_Of(PlayerPtr);
			}
			if (made != NULL && made->Unlimbo(bld != STRUCT_NONE ? Coord(Cell(t.X, t.Y)) : from, bld != STRUCT_NONE ? DIR_N : facing)) {
				t.Unit = made;
				made->Assign_Mission(MISSION_GUARD);
				DebugString("[VIEWDIAG] attack made %s at %d,%d\n", t.Type, t.X, t.Y);
			} else if (made != NULL) {
				delete made;
			}
		}
		if (t.Unit != NULL && Frame >= t.StartFrame && (Frame - t.StartFrame) % 40 == 0 && t.Unit->IsActive && !t.Unit->IsInLimbo) {
			t.Unit->Assign_Target(&Map[Cell(t.TargetX, t.TargetY)]);
			t.Unit->Assign_Mission(MISSION_ATTACK);
		}
		if (t.Unit != NULL && Frame >= t.StartFrame && Frame % 10 == 0 && t.Unit->IsActive) {
			Coord const at = t.Unit->Center_Coord();
			Coord const fire = t.Unit->Fire_Coord(0);
			Coord const mount = t.Unit->Turret_Coord(0);
			DebugString("[VIEWDIAG] attack %s frame=%d at=%d,%d,%d fire=%d,%d,%d mount=%d,%d,%d facing=%d turret=%d mission=%d arm=%d\n", t.Type, (int)Frame, at.X, at.Y, at.Z, fire.X, fire.Y, fire.Z, mount.X, mount.Y, mount.Z, (int)t.Unit->PrimaryFacing.Current().Round_To_256(), (int)t.Unit->Turret_Facing().Round_To_256(), (int)t.Unit->Get_Mission(), (int)t.Unit->Arm.Value());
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
			if (shot.Moon >= 0) {
				IonStormClass::Bench_Set_Moon(shot.Moon);
			}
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
			} else if (shot.CellX == 901) {
				// Bench only: view 901:n steps the camera zoom by n - 8 notches about the view's centre and scrolls east for 120 frames.
				Camera_Zoom_Step(float(shot.CellY - 8), false);
				_ZoomTestUntil = Frame + 120;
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
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * building = Buildings[index];
			if (building != NULL && building->IsActive && building->Class->HasSpotlight) {
				Cell const at = building->Center_Coord().As_Cell();
				DebugString("[VIEWDIAG] spotlight %s at %d,%d cloak=%d light=%d behavior=%d lights_total=%d\n", building->Class->IniName.c_str(), (int)at.X, (int)at.Y, (int)building->Cloak,
					building->BuildingLight != NULL ? 1 : 0, building->BuildingLight != NULL ? (int)building->BuildingLight->Behavior : -1, BuildingLights.Count());
			}
		}
		_ArmedIndex = (int)_Next;
		_ArmedFrame = Frame + _ShotLag;
		_Events.clear();
		_Logging = true;
		_Next++;
	}
}


bool Viewdiag_Menu_Done(void)
{
	if (_PauseState != 1) {
		return(false);
	}
	if (_PausePasses == 0) {
		DebugString("[VIEWDIAG] pause: menu up at frame %d\n", (int)Frame);
	}
	++_PausePasses;
	if (_PausePasses == _PauseHold / 2) {
		char path[300];
		snprintf(path, sizeof(path), "%s%sPAUSE_%d.BMP", _ShotDir.c_str(), _ShotDir.empty() ? "" : "\\", (int)Frame);
		Backend_Request_Screenshot(path, 0, 0, 0, 0, 0, 0);
	}
	if (_PausePasses >= _PauseHold) {
		_PauseState = 2;
		DebugString("[VIEWDIAG] pause: menu closed at frame %d\n", (int)Frame);
		return(true);
	}
	return(false);
}


bool Viewdiag_Garrison_Show(void)
{
	return(_GarrisonShow);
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


int Viewdiag_Reflect_Debug(void)
{
	return(_ReflectDebug);
}


int Viewdiag_Spot_Debug(void)
{
	return(_SpotDebug);
}


float Viewdiag_Light_Tune(int index, float fallback)
{
	return((index >= 0 && index < _LightTuneCount) ? _LightTune[index] : fallback);
}


int Viewdiag_Edge_Overscroll(void)
{
	return(_EdgeOverscroll);
}


void Viewdiag_Zoom_Placed(float zoom, double left, double top, bool gesture)
{
	if (_ZoomTestUntil >= 0 && Frame <= _ZoomTestUntil + 30) {
		DebugString("[ZOOMTEST] frame=%d zoom=%.4f left=%.2f top=%.2f gesture=%d\n", (int)Frame, zoom, left, top, gesture ? 1 : 0);
	}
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


int Viewdiag_Draw_Every(void)
{
	return(_DrawEvery);
}


float Viewdiag_Ion_Strength(void)
{
	return(static_cast<float>(_IonStrength) / 100.0f);
}


int Viewdiag_Mutated_Look(void)
{
	return(_MutatedLook);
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
			if (t.Unit->RTTI == RTTI_UNIT && ShaderFX::Nozzle_Points(*static_cast<UnitClass const *>(t.Unit), nozzle)) {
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
