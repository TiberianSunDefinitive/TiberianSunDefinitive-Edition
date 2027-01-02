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
#include "accessoptions.h"
#include "combatfx.h"
#include "mechprint.h"
#include "renderinterp.h"
#include "stimer.h"
#include "vfxdemo.h"
#include <unordered_map>
#include <unordered_set>

#include "_map.h"
#include "_rect.h"
#include "_tactica.h"
#include "tactical.h"
#include "coord.h"
#include "dbgprint.h"
#include "aircraft.h"
#include "airctype.h"
#include "ambience.h"
#include "anim.h"
#include "animtype.h"
#include "beacon.h"
#include "empulse.h"
#include "event.h"
#include "flare.h"
#include "bgfxbackend.h"
#include "bgfxhooks.h"
#include "shroudfx.h"
#include "ion.h"
#include "mutatedlook.h"
#include "blight.h"
#include "building.h"
#include "crate.h"
#include "gpusprite.h"
#include "gpupost.h"
#include "gpulight.h"
#include "overlay.h"
#include "overtype.h"
#include "palette.h"
#include "shaderfx.h"
#include "spritefx.h"
#include "tunnelroofgpu.h"
#include "gputerrain.h"
#include "waterbody.h"
#include "watershore.h"
#include "theatertraits.h"
#include "gpufield.h"
#include "infantry.h"
#include "infantryanim.h"
#include "objtype.h"
#include "options.h"
#include "goptions.h"
#include "techno.h"
#include "terrain.h"
#include "turretsink.h"
#include "vanim.h"
#include "vanimtype.h"
#include "warhead.h"
#include "unit.h"
#include "team.h"
#include "house.h"
#include "structfx.h"
#include "upgradesellorder.h"
#include "mainloop.h"
#include "structfxmath.h"
#include "houstype.h"
#include "vox.h"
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
#include "ccini.h"
#include "cell.h"
#include "cheats.h"
#include "combat.h"
#include "conquer.h"
#include "damagefx.h"
#include "debug.h"
#include "globals.h"
#include "hitsparks.h"
#include "ini.h"
#include "liqtibfxmath.h"
#include "nukefxmath.h"
#include "observerzoom.h"
#include "devoptions.h"
#include "fpscamera.h"
#include "paveplan.h"
#include "ramp.hh"
#include "startdelivery.h"
#include "tiberium.h"
#include "vein.h"
#include "voc.h"
#include "particle.h"
#include "partsys.h"
#include "ptype.h"
#include "rawfile.h"
#include "astar.h"
#include "isotype.h"
#include "moveprev.h"
#include "surface.h"
#include "action.hh"
#include "gamemode.h"
#include "objective.h"
#include "rulegate.h"
#include "scenario.h"
#include "saveload.h"
#include "session.h"
#include "spawner.h"
#include "special.h"
#include "super.h"
#include "suprtype.h"
#include "trigger.h"
#include "urbandirector.h"
#include "veteran.h"
#include "_keyboar.h"
#include "keyboard.h"
#include "gpucfx.h"
#include "movies.h"
#include "video.h"
#include "campaign.h"
#include "init.h"
#include "addon.h"
#include "shellmissions.h"
#include "shellscreen.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>
#include <mmsystem.h>


void Bandbox_Selection_Callback(ObjectClass * object);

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

// Bench only: [Benchmark] BridgeBlast<n>=x:y:frame:strength:levels[:shots] sets off an HE blast over the cell, that many levels above its ground, once a frame. Changes the simulation
// of that run.
struct BridgeBlast
{
	int X, Y, Frame, Strength, Levels, Shots;
};
std::vector<BridgeBlast> _BridgeBlasts;

// Bench only: [Benchmark] Attack<n>=TYPE:x:y:targetX:targetY:frame (n up to 63) makes a vehicle, soldier or structure of that type for the local house at cell x,y, a
// vehicle facing the target cell, and at that frame orders it to fire on the target cell, again every 40 frames. Changes the simulation of that run.
// HitBld<n> has the same fields but fires on the structure standing on the target cell, as a player's attack order does.
struct AttackTest
{
	char Type[24];
	int X, Y, TargetX, TargetY, StartFrame;
	TechnoClass * Unit;
	bool AtBuilding;
	int PrevArm;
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
// percent of full strength), off (switched off), on or kill (destroyed by a C4 charge). Changes the simulation of that run.
struct BldEventTest
{
	char Kind[8];
	int X, Y, Frame, Value;
};
std::vector<BldEventTest> _BldEvents;

// Bench only: [Benchmark] Upgrade<n>=TYPE:x:y:frame (n up to 15) installs an upgrade of that type on the structure at cell x,y on frame, as a
// placed upgrade does. Changes the simulation of that run.
struct UpgradeTest
{
	char Type[24];
	int X, Y, Frame;
};
std::vector<UpgradeTest> _UpgradeTests;

// Bench only: [Benchmark] UpgradeSell<n>=TYPE:x:y:frame (n up to 7) is a sell-mode click on frame on the middle of the picture of
// that upgrade on the structure at cell x,y, through the click's own pick (upgradesell.h): the one-upgrade order, or the stock sale
// of the structure when the pick finds nothing or the rule is off. UpgradeSellHover<n>=TYPE:x:y:frame holds the mouse there in
// sell mode from frame on, so the hover mark shows (render only).
std::vector<UpgradeTest> _UpgradeSellTests;

// Bench only: [Benchmark] Place<n>=TYPE:x:y[:select[:lamp_color]] puts a finished structure of that type for the local house ('!TYPE' for the first non-allied combat house) at cell x,y on frame 5; select=1 keeps it selected; lamp_color sets GALITE LampColor (0..7). Changes the simulation of that run.
struct PlaceTest
{
	char Type[24];
	int X, Y, Select, LampColor;
	BuildingClass * Building;
};
std::vector<PlaceTest> _PlaceTests;

// Bench only: [Benchmark] MassBattle=per_house:cx:cy:radius:frame spawns an extreme no-unit-cap multi-army clash around cell cx,cy across up to 4 combat houses.
struct MassBattleTest
{
	bool Enabled;
	bool Spawned;
	int PerHouse;
	int CX, CY;
	int Radius;
	int Frame;
	int InitialTotal;
};
MassBattleTest _MassBattle = {};

// Bench only: [Benchmark] StructStress=count:cx:cy:radius:frame spawns a dense multi-faction structure & base-defense cluster around cell cx,cy,
// exercising slanted building health bars, damage ghosts, repair/power-off icons, Firestorm walls, active defense turrets, and periodic C4 collapses.
struct StructStressTest
{
	bool Enabled = false;
	bool Spawned = false;
	int Count = 0;
	int CX = 0;
	int CY = 0;
	int Radius = 24;
	int Frame = 12;
	int InitialBld = 0;
	int Collapsed = 0;
	bool PowerOffApplied = false;
	std::vector<BuildingClass *> Placed;
	std::vector<BuildingClass *> Sacrificial;
	std::vector<BuildingClass *> ToTurnOff;
};
StructStressTest _StructStress;

// Bench only: [Benchmark] LightStress=lamps:spots:cx:cy:radius:frame builds a powered night-lighting arena with 150+ multi-tint GALITE streetlamps,
// sweeping GASPOT searchlight towers (occluder shadows), headlight-casting vehicle patrols, and night combat weapon flashes.
struct LightStressTest
{
	bool Enabled = false;
	bool Spawned = false;
	bool Swept = false;
	int Lamps = 0;
	int Spots = 0;
	int CX = 0;
	int CY = 0;
	int Radius = 22;
	int Frame = 10;
	std::vector<BuildingClass *> SpotTowers;
};
LightStressTest _LightStress;

// Bench only: [Benchmark] CombinedArms=cx:cy:radius:frame spawns a multi-domain stress battle around (cx,cy):
// aircraft + AA/helipads + Jumpjets, Hover/amphibious squads across water, subterranean APCs/Devil's Tongues + tunnel traffic,
// Stealth Generator + Stealth Tanks + Mobile Sensor cloak/reveal churn, and mid-run EMP/Ion/Cluster superweapon strikes.
struct CombinedArmsTest
{
	bool Enabled = false;
	bool Spawned = false;
	bool EmpFired = false;
	bool IonFired = false;
	bool MultiFired = false;
	int CX = 0;
	int CY = 0;
	int Radius = 24;
	int Frame = 15;
	int PeakAir = 0;
	int PeakSub = 0;
	int PeakHover = 0;
	int PeakCloaked = 0;
	int PeakStunned = 0;
	int PeakTunnel = 0;
};
CombinedArmsTest _CombinedArms;

// Bench only: [Benchmark] SaveLoadFrame=save_frame:load_frame performs an unattended mid-mission Save_Game -> Load_Game round-trip.
// A save_frame of 0 saves nothing and loads the _BENCH_CAMP.SAV an earlier run left in the user folder (a load forward in time).
struct SaveLoadTest
{
	int SaveFrame = 0;
	int LoadFrame = 0;
	bool SaveDone = false;
	bool LoadDone = false;
	bool PostLogged = false;
};
SaveLoadTest _SaveLoad;
bool _SkipMovies = false;
// Bench only: [Benchmark] Face<n>=TYPE:x:y:dir puts a vehicle of the local house at cell x,y on frame 10, hull turned to dir (0 north .. 255); it stands on guard.
struct FaceTest
{
	char Type[24];
	int X, Y, Dir;
	bool Done;
};
std::vector<FaceTest> _FaceTests;
// Bench only: [Benchmark] Fly<n>=TYPE:x:y:toX:toY:frame[:CARGO] puts an aircraft of the local house in the air over cell x,y on frame and
// sends it to cell toX,toY (the same cell: it hovers or lands there); CARGO is a vehicle on its hook or in its hold. !TYPE is the enemy's.
// Dump=x:y keeps the harvester at that cell in the state of unloading; Dump=x:y:1 fills it on frame 30 and sends it to a refinery. Wreck<n>=TYPE:frame destroys the local house's first of that type.
// Each changes the simulation of that run.
struct FlyTest
{
	char Type[24];
	char Cargo[24];
	int X, Y, ToX, ToY, Frame;
};
std::vector<FlyTest> _FlyTests;
// Bench only: [Benchmark] Air<n>=TYPE[#k]:order:x:y:frame gives the local house's k-th aircraft of that type (0, the first,
// if none is named) an order on frame, as the player's click would: go (fly to the cell), on (what a click on the thing at
// the cell does: a pad is entered, a vehicle picked up), fire (attack what stands there, or an enemy aircraft within eight cells, or the ground), out (unload), in
// (its infantry within four cells of x,y board it).
struct AirOrder
{
	char Type[24];
	char Order[8];
	int Which, X, Y, Frame;
};
std::vector<AirOrder> _AirOrders;
// Bench only: [Benchmark] Click<n>=x:y:toX:toY:frame (n up to 63) gives the vehicle or soldier of the local house at cell x,y on frame the
// order that a click on cell toX,toY would: on what stands there, else on the ground. The same cell twice is a click on itself, which
// deploys or unloads it: the unit is selected for it, as only the one selected unit takes a click on itself for a deploy order. With :1 or
// :2 behind the frame the click goes through the mouse handler where the unit is drawn, as two clicks (select, order) or as a double click;
// the camera must be on it. A deployed vehicle (Tick Tank, Artillery ...) is taken as well: a click on the ground folds it in. Super<n>=TYPE:x:y:frame (n up to 7) charges that superweapon of the local house on frame and fires it at
// cell x,y. Each changes the simulation of that run.
struct ClickOrder
{
	int X, Y, ToX, ToY, Frame, Mouse;
};
std::vector<ClickOrder> _ClickOrders;
struct SuperOrder
{
	char Type[24];
	int X, Y, Frame;
};
std::vector<SuperOrder> _SuperOrders;
struct WreckTest
{
	char Type[24];
	int Frame;
};
std::vector<WreckTest> _WreckTests;
Cell _DumpCell(0, 0);
bool _DumpHome = false;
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
// Bench only: [Benchmark] DepotTest=TYPE[:frame] places a service depot (Rule->RepairBay) of the local house near its
// construction yard on that frame (default 60) and five damaged vehicles of the type at growing distances. Vehicle 0
// is sent onto the free pad; once it is on, vehicles 1 to 4 are sent one by one, 40 frames apart and the nearest
// last, through What_Action and Active_Click_With as a click does, and vehicle 2 is then sent elsewhere. Logs the
// mouse action of each order, the line every 30 frames, each change of the pad's occupant and any vehicle of the line
// standing on the depot while another has it. Changes the simulation of that run; works with SaveLoadFrame.
struct DepotTest
{
	char Type[24];
	int Frame;
	int DepotID;
	int VehicleID[5];
	int Step;
	int StepFrame;
	int LastContact;
};
DepotTest _DepotTest = {};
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

// Bench only: [Benchmark] Kill<n>=x:y:frame[:tib_slot:fill_pct] destroys the structure or unit at/near cell x,y at that frame
// (optionally pre-filling its Tiberium storage on frame 25: tib_slot 0=Green, 1=Blue, 2=Mixed). Changes the simulation of that run.
struct KillTest
{
	int X = 0, Y = 0, Frame = 0, TibSlot = -1, FillPct = 0;
};
std::vector<KillTest> _KillTests;
std::vector<KillTest> _IonStrikes;
std::vector<KillTest> _HarmlessStrikes;

// Bench only: [Benchmark] CrateDemo=x:y:appear_frame:capture_frame:disappear_frame spawns demo crates near (x,y)
// (or near the local house's ConYard / map center when x <= 0) and triggers appear, capture, and disappear FX.
struct CrateDemoConfig
{
	bool Enabled = false;
	int X = 0;
	int Y = 0;
	int AppearFrame = 0;
	int CaptureFrame = 0;
	int DisappearFrame = 0;
	bool Resolved = false;
	Cell CAppear = CELL_NONE;
	Cell CCapture = CELL_NONE;
	Cell CDisappear = CELL_NONE;
	bool AppearDone = false;
	bool CaptureDone = false;
	bool DisappearDone = false;
};
CrateDemoConfig _CrateDemo;

// Bench only: [Benchmark] Jumpjet<n>=x:y:toX:toY:frame makes a jumpjet soldier for the local house at cell x,y from frame 10 and at
// that frame orders it to cell toX,toY (12 or more cells away, so it flies). Changes the simulation of that run.
struct JumpjetTest
{
	int X, Y, ToX, ToY, Frame;
	InfantryClass * Soldier;
	bool Tried;
};
std::vector<JumpjetTest> _JumpjetTests;

// Bench only: [Benchmark] Trace=TYPE/TYPE logs every unit and soldier of those types every TraceEvery frames: where it is,
// where it travelled since the last line, its body and turret facings, the facing its picture is drawn with, its mission,
// target and destination. BoxSelect=frame:x:y centres the view on cell x,y ten frames before and at that frame selects
// what a drag box over the whole view takes, then lists the selection. Neither changes the simulation.
std::string _TraceTypes;
int _TraceEvery = 5;
std::unordered_map<int, Coord> _TraceLast;
int _BoxSelectFrame = 0;
int _BoxSelectX = 0;
int _BoxSelectY = 0;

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
std::vector<std::pair<int, int>> _EffectsOffAt;	// A frame, and the values of EffectsOff from there on.
int _IonStrength = 100;
int _MutatedLook = MutatedLook::VARIANT_DEFAULT;
int _GodRays = -1;
float _GodRaysGain = 1.0f;
int _GasHaste = 1;
bool _IsGasLog = false;
bool _RevealAll = false;
bool _LampDebug = false;
bool _LampMarks = false;
bool _LampsOff = false;
bool _HoldDetail = false;
float _AnimGroundShare = -1.0f;
bool _GarrisonShow = false;
bool _GarrisonOwner = false;
bool _AirTrace = false;
bool _AirClearOff = false;
int _DriveCross = 0;
int _EdgeDebug = 0;
int _ContactDebug = 0;
int _SoftTerrain = -1;
int _ReflectDebug = 0;
int _EdgeOverscroll = 0;
int _ZoomTestUntil = -1;				// ShotViews entry 901:n: the last frame of the camera zoom test.

/*
 * Bench only: ZoomPlay=<frame>/<ms>:<step>/... plays the wheel by the clock from that frame on, without a scroll or a picture of its own.
 * A step is a number of notches, gX.Y (go to a cell), eN (scroll east for N frames) or q (end the run).
 */
struct ZoomPlayStep
{
	int Ms = 0;
	char Kind = 'z';
	int A = 0;
	int B = 0;
};
std::vector<ZoomPlayStep> _ZoomPlay;
size_t _ZoomPlayNext = 0;
int _ZoomPlayFrame = -1;
unsigned _ZoomPlayFrom = 0;
bool _ZoomPlayOver = false;
int _DriveFrame = 0;
int _DriveX = 0;
int _DriveY = 0;
int _DriveCount = 1;
int _DriveFromX = 0;
int _DriveFromY = 0;
char _DriveType[96] = {};
std::vector<UnitClass *> _Driven;
std::vector<InfantryClass *> _DrivenInf;
std::vector<int> _DrivenInfCell;
// Bench only: [Benchmark] CellProbe=x:y,x:y,... logs, at frame CellProbeFrame (default 30) and then every CellProbeEvery
// frames (0 = once), each cell's tile, height, ramp, land type, passability, whether a structure may stand on it,
// whether the local player has it mapped, and the object on it. Reads only.
std::vector<Cell> _CellProbe;
int _CellProbeFrame = 30;
int _CellProbeEvery = 0;
// Bench only: [Benchmark] WriteMap=<frame> writes the ground, waypoints and overlays as they stand at that frame to
// BENCHMAP.MAP, for a generated map has no file of its own.
int _WriteMapFrame = 0;
std::vector<int> _DrivenCell;
bool _Revealed = false;
bool _ForceSelect = false;
bool _ForceDamage = false;
bool _ForceRepair = false;
bool _ForcePowerOff = false;
int _HudTabCycle = 0;		// [Benchmark] HudTabCycle=N: from frame N the sidebar's build tab steps on every 60 frames (HUD stills).
int _HudWeatherCycle = 0;	// [Benchmark] HudWeatherCycle=N: from frame N the HUD head's weather readout steps through every
							// weather word every 8 frames (HUD stills; hud.cpp reads it; the weather itself is not touched).
bool _QueueBuilds = false;
// Bench only: [Benchmark] Train<n>=TYPE:frame (n up to 7) has the local house start training a soldier of that type on frame.
struct TrainTest
{
	char Type[24];
	int Frame;
};
std::vector<TrainTest> _TrainTests;
bool _YardTest = false;
bool _YardExtra = false;
int _YardDoneBld = -1;
int _YardDoneDef = -1;
bool _CursorDump = false;
bool _ForceLoad = false;
bool _StatusSheet = false;
// Bench only: [Benchmark] Banner=<frame> keeps the visual-mode banner (screen interface, lifted over a zoomed view) up
// from that frame for 300 frames, so a capture holds interface text over the battlefield (HDR10 zoom check).
int _BannerFrame = -1;
// Bench only: [Benchmark] HdrToggle=<frame>:<setting>[:<frame>:<setting>...] sets the HDR output row (0 Auto, 1 On, 2 Off)
// at those frames as the options page does (hdrmenu-3002: the HDR10 to SDR switch in a match).
int _HdrToggleAt[4] = {};
int _HdrToggleTo[4] = {};
bool _CampaignProbe = false;
// Bench only: [Benchmark] MissionStartProbe=yes logs at frame 5 how every mission of the campaigns
// of the rules in force (Tiberian Sun or Firestorm) starts from the mission record: the stage it
// leads on from, or a one-off (shellmissions.h Shell_Missions_Start_Probe).
bool _MissionStartProbe = false;
bool _ReplayAdvanceProbe = false;
int _ReplayAdvanceStep = 0;
int _ReplayScreenPasses = 0;
struct HudDemoConfig
{
	bool Enabled = false;
	int CX = 0;
	int CY = 0;
	int HitFrame = 77;
	TechnoClass * Victims[2] = { NULL, NULL };
	BuildingClass * BldRepair = NULL;
	BuildingClass * BldOff = NULL;
};
HudDemoConfig _HudDemo;

// Bench only: [Benchmark] IndDemo=cx:cy:mode (1 = Mixed Tactical Squad + Base, 2 = Dense 28-Unit Mass-Group)
// and [Benchmark] ShotIndStyles=0:1:2:3 (cycles Options.UnitIndicatorStyle per shot for A/B captures).
struct IndDemoConfig
{
	bool Enabled = false;
	bool Spawned = false;
	int CX = 0;
	int CY = 0;
	int Mode = 1;
	std::vector<int> Units;		// Their IDs.
};
IndDemoConfig _IndDemo;
std::vector<int> _ShotIndStyles;
// Bench only: [Benchmark] WheelDemo=<script>:<frame> drives the HUD wheels from that frame on (hud.h Hud_Wheel_Demo); the ten frames before it only show the power cards a script asks for.
char _WheelDemoScript[32] = "";
int _WheelDemoFrame = -1;
int _SelectEvery = 1;
int _ForceGroup = 0;		// ForceGroup=<n> puts what ForceSelect selects into group n (1..10).
float _Zoom = 1.0f;
size_t _Next = 0;
int _ArmedFrame = -1;
int _ShotLag = 6;
int _DrawEvery = 1;
int _VeinholeKill = 0;
int _VeinholeWake = 0;
bool _WeatherTrace = false;
// Bench only: VeinCensus=<N> logs every veinhole's growth records and vein cells every N frames; VeinDump=<N> logs
// the cells round each veinhole every N frames.
int _VeinCensus = 0;
int _VeinDump = 0;
// Bench only: DefeatProbe=<frame> defeats the first computer house then, and 60 frames later resigns and defeats the next one.
int _DefeatProbe = 0;
// Bench only: DefeatProbeName=<name>|<name> renames the first and the second probed house; DefeatProbeHuman=yes counts both as human.
static char _DefeatProbeName[2][32] = {};
static bool _DefeatProbeHuman = false;
// Bench only: BridgeHit=<frame>:<x>:<y> damages the bridge at that cell until a span falls; BridgeRepair=<frame> repairs it from that cell.
int _BridgeHitFrame = 0;
int _BridgeHitX = 0;
int _BridgeHitY = 0;
int _BridgeRepair = 0;
// Bench only: SoilDemo0..7=<kind>:<frame>:<x>:<y>[:<x1>:<y1>] changes the ground there through the game's own causes, for the
// soil collapse and raise effect: blast (an HE explosion), storm (ion storm bolts until the ground moves), meteor (a
// METEOR01 impact), veinhole (a veinhole overlay placed in play, which sinks its pit) or level (the pavement levelling of
// the rectangle to x1,y1 at the height of x,y, as a GAPAVE drag by the owner of the nearest building).
struct SoilDemo
{
	char Kind[16];
	int Frame;
	int X, Y, X1, Y1;
};
std::vector<SoilDemo> _SoilDemos;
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
bool _PauseScreenCapture = false;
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
int _ScrollFrom = 2;
bool _ScrollStarted = false;
Point2D _ScrollOrigin;
int _UrbanDiagFrame = -60;

void Urban_Soak_Tick(void)
{
	if (!Spawner_Background() || !UrbanDirector::Is_Active()) {
		return;
	}
	int const now = static_cast<int>(Frame);
	if (now < _UrbanDiagFrame) {
		_UrbanDiagFrame = -60;
	}
	if (now - _UrbanDiagFrame < 60) {
		return;
	}
	_UrbanDiagFrame = now;
	UrbanDirector::TelemetryStats const ts = UrbanDirector::Get_Telemetry_Stats();
	UrbanDirector::DiagStats const ds = UrbanDirector::Get_Diag_Stats();
	UrbanDirectorMath::PresentationSnapshot const & snap = UrbanDirector::Get_Presentation_Snapshot();
	DebugString(
		"[URBAN] frame=%d cap=%d sync=%d diurnal=%d wx=%d crowd_pct=%d "
		"crossings=%d/%d warn=%d cordons=%d incidents=%d arrivals=%d civs=%d gpupeds=%d "
		"clusters=%d/%d/%d sup_pct=%d dirty=%d rast=%d tib_ovf=%u dyn=%d auth=%d crc=%08X\n",
		now,
		static_cast<int>(snap.Cap),
		static_cast<int>(UrbanDirector::Scenario_Overrides().FenceSyncMode),
		static_cast<int>(snap.Diurnal),
		static_cast<int>(snap.Weather),
		UrbanDirector::Active_Crowd_Density_Percent(),
		ts.ActiveCrossings, ds.CrossingCount, ts.ActiveTrainWarn,
		ts.ActiveCordons, ts.ActiveIncidents, ts.ArrivalWaves,
		ts.ActiveCivilians, ts.ActiveGpuPeds,
		ds.ActiveClusters, ds.DecayingClusters, ds.SuppressedClusters,
		ds.SuppressedPercent, ts.DirtyGeoSectors, ds.DirtySectorsRasterized,
		ds.TibDirtyOverflows, ds.DynamicFenceCount, ds.AuthoredFenceCount,
		UrbanDirector::CRC());
}

// Triangle wave between 0 and period.
int Triangle(int t, int period)
{
	int const m = t % (2 * period);
	return(m < period ? m : 2 * period - m);
}


// Bench only: [Benchmark] FpsShot<n>=frame:free:x:y:z_agl:yaw_deg:pitch_deg[:fov] | frame:unit[:yaw:pitch[:fov]] | frame:off | frame:toggle
// Captures full-window native PNG screenshots (FPS_<n>.PNG in ShotDir) for automated isolated FPS view verification.
std::vector<FpsShotSpec> _FpsShots;
size_t _FpsNext = 0;
int _FpsArmedIndex = -1;
int _FpsArmedFrame = -1;
FpsShotSpec _FpsArmedSpec;

char const * Fps_Shot_Kind_Name(FpsShotKind kind)
{
	switch (kind) {
		case FpsShotKind::FreeRoam: return("free");
		case FpsShotKind::UnitPov: return("unit");
		case FpsShotKind::Off: return("off");
		case FpsShotKind::Toggle: return("toggle");
		default: return("invalid");
	}
}

void Resolve_Fps_Base_Cell(int & out_x, int & out_y)
{
	auto find_for = [&](HouseClass const * house) -> bool {
		BuildingClass const * fallback_bld = nullptr;
		for (int i = 0; i < Buildings.Count(); ++i) {
			BuildingClass const * b = Buildings[i];
			if (b == nullptr || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->Class == nullptr) {
				continue;
			}
			if (house != nullptr && b->House != house) {
				continue;
			}
			if (b->Class->IsConstructionYard || (Rule != nullptr && Rule->BuildConst.Is_In_List(b->Class))) {
				Cell const c = b->Center_Coord().As_Cell();
				out_x = c.X;
				out_y = c.Y;
				return(true);
			}
			if (fallback_bld == nullptr && !b->Class->IsInsignificant) {
				fallback_bld = b;
			}
		}
		if (fallback_bld != nullptr) {
			Cell const c = fallback_bld->Center_Coord().As_Cell();
			out_x = c.X;
			out_y = c.Y;
			return(true);
		}
		for (int i = 0; i < Units.Count(); ++i) {
			UnitClass const * u = Units[i];
			if (u != nullptr && u->IsActive && !u->IsInLimbo && u->Strength > 0 && (house == nullptr || u->House == house)) {
				Cell const c = u->Center_Coord().As_Cell();
				out_x = c.X;
				out_y = c.Y;
				return(true);
			}
		}
		for (int i = 0; i < Infantry.Count(); ++i) {
			InfantryClass const * inf = Infantry[i];
			if (inf != nullptr && inf->IsActive && !inf->IsInLimbo && inf->Strength > 0 && (house == nullptr || inf->House == house)) {
				Cell const c = inf->Center_Coord().As_Cell();
				out_x = c.X;
				out_y = c.Y;
				return(true);
			}
		}
		return(false);
	};

	if (PlayerPtr != nullptr && find_for(PlayerPtr)) {
		return;
	}
	if (find_for(nullptr)) {
		return;
	}
	out_x = 48;
	out_y = 48;
}

void Fps_Bench_Tick(void)
{
	if (_FpsShots.empty() || TacticalMap == NULL) {
		return;
	}
	if (_RevealAll && !_Revealed && Frame >= 2) {
		Map.Reveal_The_Map(true);
		_Revealed = true;
	}
	if (_FpsArmedIndex >= 0 && Frame >= _FpsArmedFrame) {
		char path[320];
		std::snprintf(path, sizeof(path), "%s%sFPS_%d.PNG", _ShotDir.c_str(), _ShotDir.empty() ? "" : "\\", _FpsArmedIndex);
		Backend_Request_Screenshot(path, 0, 0, 0, 0, 0, 0);
		FpsViewState const & st = FpsCamera::State();
		DebugString("[VIEWDIAG] shot=fps_%d frame=%d kind=%s dev=%d active=%d mode=%d eye=%.1f,%.1f,%.1f yaw=%.1f pitch=%.1f fov=%.1f image=%s\n",
			_FpsArmedIndex, (int)Frame, Fps_Shot_Kind_Name(_FpsArmedSpec.Kind),
			Dev_Fps_View_Enabled() ? 1 : 0,
			st.Active ? 1 : 0, (int)st.Mode,
			st.EyeWorld[0], st.EyeWorld[1], st.EyeWorld[2],
			st.YawRad * FpsCoord::RAD_TO_DEG_F, st.PitchRad * FpsCoord::RAD_TO_DEG_F, st.FovYDeg,
			path);
		_FpsArmedIndex = -1;
		return;
	}
	if (_FpsNext < _FpsShots.size() && Frame >= _FpsShots[_FpsNext].Frame && _FpsArmedIndex < 0) {
		FpsShotSpec const & spec = _FpsShots[_FpsNext];
		if (spec.Kind == FpsShotKind::FreeRoam) {
			int base_x = 0;
			int base_y = 0;
			if (spec.RelBaseX || spec.RelBaseY) {
				Resolve_Fps_Base_Cell(base_x, base_y);
			}
			int const cx = spec.RelBaseX ? (base_x + spec.CellX) : spec.CellX;
			int const cy = spec.RelBaseY ? (base_y + spec.CellY) : spec.CellY;
			double lx = 0.0;
			double ly = 0.0;
			FpsCoord::Cell_To_Lepton_Center(cx, cy, lx, ly);
			FpsCamera::Bench_Set_Free_Pose(lx, ly, spec.HeightAglLeptons, spec.YawDeg, spec.PitchDeg, spec.HasFov ? spec.FovDeg : -1.0f);
		} else if (spec.Kind == FpsShotKind::UnitPov) {
			bool const ok = FpsCamera::Bench_Set_Unit_Pov(spec.YawDeg, spec.PitchDeg, spec.HasFov ? spec.FovDeg : -1.0f);
			if (!ok && Dev_Fps_View_Enabled()) {
				int bx = 48;
				int by = 48;
				Resolve_Fps_Base_Cell(bx, by);
				double lx = 0.0;
				double ly = 0.0;
				FpsCoord::Cell_To_Lepton_Center(bx, by, lx, ly);
				FpsCamera::Bench_Set_Free_Pose(lx, ly, FpsEyeHeight::FREE_ROAM_DEFAULT, spec.YawDeg, spec.PitchDeg, spec.HasFov ? spec.FovDeg : -1.0f);
			}
		} else if (spec.Kind == FpsShotKind::Toggle) {
			FpsCamera::Toggle();
		} else if (spec.Kind == FpsShotKind::Off) {
			FpsCamera::Bench_Exit();
		}
		FpsViewState const & st = FpsCamera::State();
		DebugString("[VIEWDIAG] fps_arm shot=%d frame=%d kind=%s dev=%d active=%d eye=%.1f,%.1f,%.1f yaw=%.1f pitch=%.1f\n",
			(int)_FpsNext, (int)Frame, Fps_Shot_Kind_Name(spec.Kind),
			Dev_Fps_View_Enabled() ? 1 : 0,
			st.Active ? 1 : 0, st.EyeWorld[0], st.EyeWorld[1], st.EyeWorld[2],
			st.YawRad * FpsCoord::RAD_TO_DEG_F, st.PitchRad * FpsCoord::RAD_TO_DEG_F);
		_FpsArmedIndex = (int)_FpsNext;
		_FpsArmedSpec = spec;
		_FpsArmedFrame = Frame + std::min(_ShotLag, 3);
		_FpsNext++;
	}
}


/*
 * Soft shroud bench keys (Benchmark section): ShroudPattern=<frame> maps a test pattern of explored and unexplored
 * cells at the view's centre; ShroudChurn=<frame> (ShroudChurnLength cells) maps a new line of cells every frame
 * from then on, a fast reveal front; ShroudCost=yes logs the mask rebuild cost and the playable corners.
 * Bench runs only.
 */
static int _ShroudPattern = -1;
static int _ShroudChurn = -1;
static int _ShroudChurnLength = 24;
static Cell _ShroudChurnCentre;
static bool _ShroudCostLog = false;


static void Shroud_Bench_Configure(INIClass const & ini)
{
	_ShroudPattern = ini.Get_Int("Benchmark", "ShroudPattern", -1);
	_ShroudChurn = ini.Get_Int("Benchmark", "ShroudChurn", -1);
	_ShroudChurnLength = std::max(1, std::min(64, ini.Get_Int("Benchmark", "ShroudChurnLength", 24)));
	_ShroudCostLog = ini.Get_Bool("Benchmark", "ShroudCost", false);
	ShroudFX_Set_Bench(_ShroudCostLog);
}


static void Shroud_Bench_Tick(void)
{
	// Once: the playable area's four corner cells (for ShotViews), when any of these keys is set.
	if ((int)Frame == 1 && (_ShroudPattern >= 0 || _ShroudChurn >= 0 || _ShroudCostLog)) {
		Cell ext[4] = {};
		int best[4] = { 1 << 30, -(1 << 30), 1 << 30, -(1 << 30) };
		for (int y = 0; y < MAP_CELL_H; y++) {
			for (int x = 0; x < MAP_CELL_W; x++) {
				Cell const c(x, y);
				if (!Map.In_Playable_Radar(c)) {
					continue;
				}
				int const d = x - y;
				int const s = x + y;
				if (d < best[0]) { best[0] = d; ext[0] = c; }
				if (d > best[1]) { best[1] = d; ext[1] = c; }
				if (s < best[2]) { best[2] = s; ext[2] = c; }
				if (s > best[3]) { best[3] = s; ext[3] = c; }
			}
		}
		DebugString("[VIEWDIAG] shroud corners x-y min %d,%d max %d,%d; x+y min %d,%d max %d,%d\n", (int)ext[0].X, (int)ext[0].Y,
			(int)ext[1].X, (int)ext[1].Y, (int)ext[2].X, (int)ext[2].Y, (int)ext[3].X, (int)ext[3].Y);
	}
	// An explored 19 x 19 cell square at the view's centre holding two lone unexplored cells,
	// an unexplored strip one cell wide and one two cells wide; beside it a lone explored cell and an explored strip
	// one cell wide in the unexplored ground.
	if (_ShroudPattern >= 0 && (int)Frame == _ShroudPattern && PlayerPtr != NULL) {
		Point2D const mid(TacticalRect.X + TacticalRect.Width / 2, TacticalRect.Y + TacticalRect.Height / 2);
		Cell const c = TacticalMap->Pixel_To_Cell(mid);
		int mapped = 0;
		auto map = [&](int dx, int dy) {
			mapped += Map.Map_Cell(Cell(c.X + dx, c.Y + dy), PlayerPtr) ? 1 : 0;
		};
		for (int dy = -9; dy <= 9; dy++) {
			for (int dx = -9; dx <= 9; dx++) {
				bool const lone = (dx == -6 && dy == -5) || (dx == -6 && dy == 5);
				bool const strip1 = dx == -2 && dy >= -6 && dy <= 6;
				bool const strip2 = (dx == 3 || dx == 4) && dy >= -6 && dy <= 6;
				if (!lone && !strip1 && !strip2) {
					map(dx, dy);
				}
			}
		}
		map(-14, 0);
		for (int dx = -6; dx <= 6; dx++) {
			map(dx, 14);
		}
		DebugString("[VIEWDIAG] shroud pattern at %d,%d frame=%d mapped=%d\n", (int)c.X, (int)c.Y, (int)Frame, mapped);
	}
	// A reveal front sweeping across the view's unexplored ground, one cell column per frame.
	if (_ShroudChurn >= 0 && (int)Frame >= _ShroudChurn && PlayerPtr != NULL) {
		if ((int)Frame == _ShroudChurn) {
			Point2D const mid(TacticalRect.X + TacticalRect.Width / 2, TacticalRect.Y + TacticalRect.Height / 2);
			_ShroudChurnCentre = TacticalMap->Pixel_To_Cell(mid);
		}
		int const k = ((int)Frame - _ShroudChurn) % 48;
		int const pass = ((int)Frame - _ShroudChurn) / 48;
		int mapped = 0;
		for (int j = 0; j < _ShroudChurnLength; j++) {
			// Each pass sweeps a new band further along y, so every frame maps cells not mapped before.
			int const x = _ShroudChurnCentre.X - 24 + k;
			int const y = _ShroudChurnCentre.Y - 40 + pass * (_ShroudChurnLength + 2) + j;
			mapped += Map.Map_Cell(Cell(x, y), PlayerPtr) ? 1 : 0;
		}
		if (k == 0) {
			DebugString("[VIEWDIAG] shroud churn pass=%d frame=%d mapped=%d\n", pass, (int)Frame, mapped);
		}
	}
}


// Bench only: draws the indicators of every placed object as if it were selected, and wounds a share of them so the bars show a partial fill. Changes the simulation of that run.
void Force_Indicators(void)
{
	int spread = 0;
	int picked = 0;
	auto pick = [&](TechnoClass * object) {
		if (_ForceSelect && (picked++ % _SelectEvery) == 0) {
			object->IsSelected = true;
			if (_ForceGroup > 0) object->Group = _ForceGroup - 1;
		}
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
	for (int index = 0; index < Aircraft.Count(); index++) {
		AircraftClass * craft = Aircraft[index];
		if (craft != NULL && !craft->IsInLimbo && craft->IsDown) {
			pick(craft);
			wound(craft);
		}
	}
}

}


void Play_Ingame_Movie(const char * name);

namespace {

/*
 * Bench scenes for the transmission window, the light occluders under shroud, the wake sprite past the effects
 * budget and raised ricochets (viewdiag.h: TxTest, GroundShift, WakeDemo, CfxBudget, RicochetDemo).
 */
struct TxTestState
{
	int Frame = 0;
	int PlayMs = 2500;
	char Movie[32] = {};
	bool Queued = false;
	int Phase = 0;			// 0 playing, 1 image asked, 2 Escape pressed, 3 end screen up, 4 end image asked, 5 Enter pressed.
	unsigned Start = 0;
	unsigned PhaseAt = 0;
};
TxTestState _TxTest;

struct GroundShiftState
{
	int Frame = 0;
	int X = -1;
	int Y = -1;
	int Radius = 10;
	int Levels = 4;
	bool Done = false;
};
GroundShiftState _GroundShift;

struct EmpDemoState
{
	int Frame = 0;
	int X = -1;
	int Y = -1;
	int Spread = 10;
	int Duration = 300;
	bool Done = false;
};
EmpDemoState _EmpDemo;

struct NukeDemoState
{
	int Frame = 0;
	int X = -1;
	int Y = -1;
	int Radius = NukeFxMath::DEFAULT_RADIUS_CELLS;
	int Damage = NukeFxMath::DEFAULT_PEAK_DAMAGE;
	bool Armed = false;
	bool Done = false;
	int LastStep = -1;
	Cell Target = CELL_NONE;
	std::vector<unsigned> HitObjects;
};
NukeDemoState _NukeDemo;
NukeDemoState _LiqTibDemo;

struct WakeDemoState
{
	int Frame = 0;
	int Every = 20;
	int X = -1;
	int Y = -1;
	bool Searched = false;
	Cell Centre = CELL_NONE;
	std::vector<Cell> Cells;
};
WakeDemoState _WakeDemo;

int _RicochetFrom = 0;
int _RicochetEvery = 12;
char _RicochetAnim[24] = "PIFF";
int _RicochetMark = 0;
int _RicochetX = -1;					// RicochetDemo fields 5 and 6: hits on the nearest bridge deck to this cell as well.
int _RicochetY = -1;
Cell _RicochetDeck = CELL_NONE;


// The local house's first structure, else its first vehicle or soldier: where its explored ground is.
bool Player_Centre(Cell & centre)
{
	if (PlayerPtr == NULL) {
		return(false);
	}
	for (int i = 0; i < Buildings.Count(); i++) {
		if (Buildings[i] != NULL && Buildings[i]->House == PlayerPtr && !Buildings[i]->IsInLimbo) {
			centre = Buildings[i]->Center_Coord().As_Cell();
			return(true);
		}
	}
	for (int i = 0; i < Units.Count(); i++) {
		if (Units[i] != NULL && Units[i]->House == PlayerPtr && !Units[i]->IsInLimbo) {
			centre = Units[i]->Center_Coord().As_Cell();
			return(true);
		}
	}
	for (int i = 0; i < Infantry.Count(); i++) {
		if (Infantry[i] != NULL && Infantry[i]->House == PlayerPtr && !Infantry[i]->IsInLimbo) {
			centre = Infantry[i]->Center_Coord().As_Cell();
			return(true);
		}
	}
	return(false);
}


bool Open_Water(Cell const & cell)
{
	for (int dy = -1; dy <= 1; dy++) {
		for (int dx = -1; dx <= 1; dx++) {
			Cell const c(cell.X + dx, cell.Y + dy);
			if (!Map.In_Radar(c) || Map[c].Land_Type() != LAND_WATER || Map[c].IsUnderBridge) {
				return(false);
			}
		}
	}
	return(true);
}


void Regress_Bench_Tick(void)
{
	if (_TxTest.Frame > 0 && !_TxTest.Queued && Frame >= _TxTest.Frame) {
		_TxTest.Queued = true;
		Play_Ingame_Movie(_TxTest.Movie);
		DebugString("[TXTEST] queued %s at frame %d: %d in the queue\n", _TxTest.Movie, (int)Frame, IngameVQ.Count());
	}
	if (_EmpDemo.Frame > 0 && !_EmpDemo.Done && Frame >= _EmpDemo.Frame) {
		_EmpDemo.Done = true;
		Cell const target(_EmpDemo.X, _EmpDemo.Y);
		if (Map.In_Radar(target)) {
			new EMPulseClass(target, std::clamp(_EmpDemo.Spread, 1, 30), std::clamp(_EmpDemo.Duration, 15, 2000), NULL);
			DebugString("[EMPDEMO] fired EMPulse at cell %d,%d spread=%d duration=%d on frame %d\n",
				(int)target.X, (int)target.Y, _EmpDemo.Spread, _EmpDemo.Duration, (int)Frame);
		}
	}
	if (_NukeDemo.Frame > 0 && !_NukeDemo.Done) {
		int const arm_frame = std::max(1, _NukeDemo.Frame - static_cast<int>(NukeFxMath::REENTRY_FRAMES));
		if (!_NukeDemo.Armed && Frame >= arm_frame) {
			_NukeDemo.Armed = true;
			Cell target(_NukeDemo.X, _NukeDemo.Y);
			if (_NukeDemo.X < 0 && !Player_Centre(target)) {
				_NukeDemo.Done = true;
			} else if (Map.In_Radar(target)) {
				if (StartDelivery::Is_Active()) {
					StartDelivery::Reset();
				}
				_NukeDemo.Target = target;
				ShaderFX::Nuke_Detonation(target.As_Coord(), _NukeDemo.Radius, _NukeDemo.Frame);
				Sound_Effect(VOC_ICBM1, target.As_Coord(), WORLD_WEAPON);
				DebugString("[NUKEDEMO] armed warhead re-entry toward cell %d,%d radius=%d damage=%d detonate_frame=%d\n",
					(int)target.X, (int)target.Y, _NukeDemo.Radius, _NukeDemo.Damage, _NukeDemo.Frame);
			} else {
				_NukeDemo.Done = true;
			}
		}
		if (!_NukeDemo.Done && _NukeDemo.Armed && Frame >= _NukeDemo.Frame && Map.In_Radar(_NukeDemo.Target)) {
			int const cur_step = std::min(static_cast<int>(Frame - _NukeDemo.Frame), NukeFxMath::BLAST_STEPS);
			Coord center = _NukeDemo.Target.As_Coord();
			center.Z = Map.Get_Height_GL(center);

			WarheadTypeClass const * wh_he = WarheadTypeClass::From_Name("HE");
			if (wh_he == NULL && Rule != NULL) {
				wh_he = Rule->C4Warhead;
			}
			WarheadTypeClass const * wh_super = (Rule != NULL && Rule->C4Warhead != NULL) ? Rule->C4Warhead : wh_he;
			WarheadTypeClass const * wh_fire = WarheadTypeClass::From_Name("Fire");
			if (wh_fire == NULL) {
				wh_fire = wh_he;
			}

			if (_NukeDemo.LastStep < 0) {
				for (int dy = -2; dy <= 2; dy++) {
					for (int dx = -2; dx <= 2; dx++) {
						if (dx * dx + dy * dy <= 4) {
							Cell const c(_NukeDemo.Target.X + dx, _NukeDemo.Target.Y + dy);
							if (Map.In_Radar(c)) {
								Map.Deform_Terrain(c, false);
							}
						}
					}
				}
				Shake_The_Screen(8);
				Sound_Effect(VOC_METHIT1, center, WORLD_EXPLOSION);
				if (wh_he != NULL) {
					Combat_Lighting(center, std::max(_NukeDemo.Damage, 800), wh_he, true);
					if (AnimTypeClass const * gz_anim = Combat_Anim(900, wh_he, Map[center].Land_Type(), center)) {
						new AnimClass(gz_anim, center);
					}
				}
			}

			if (_NukeDemo.Damage > 0 && cur_step > _NukeDemo.LastStep && wh_he != NULL) {
				int const prev_lep = (_NukeDemo.LastStep < 0) ? -1 : NukeFxMath::Blast_Band_Radius_Leptons(_NukeDemo.LastStep, _NukeDemo.Radius);
				int const curr_lep = NukeFxMath::Blast_Band_Radius_Leptons(cur_step, _NukeDemo.Radius);
				int const max_lep = std::max(1, _NukeDemo.Radius * CELL_LEPTON);

				auto dist_2d = [](Coord const & a, Coord const & b) -> int {
					long long const dx = static_cast<long long>(a.X) - static_cast<long long>(b.X);
					long long const dy = static_cast<long long>(a.Y) - static_cast<long long>(b.Y);
					return static_cast<int>(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
				};

				auto mark_hit = [&](int rtti, int id) -> bool {
					unsigned const key = (static_cast<unsigned>(rtti) << 24) | (static_cast<unsigned>(id) & 0xFFFFFFu);
					for (unsigned k : _NukeDemo.HitObjects) {
						if (k == key) {
							return false;
						}
					}
					_NukeDemo.HitObjects.push_back(key);
					return true;
				};

				struct BlastTarget
				{
					ObjectClass * Obj = NULL;
					int Rtti = 0;
					int Id = 0;
					int Dist = 0;
				};
				std::vector<BlastTarget> wave_hits;

				for (int i = 0; i < Buildings.Count(); i++) {
					BuildingClass * b = Buildings[i];
					if (b == NULL || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || (b->Class != NULL && b->Class->IsInvisibleInGame)) {
						continue;
					}
					int best_d = dist_2d(center, b->Center_Coord());
					Cell const * occ = b->Occupy_List();
					for (int k = 0; occ != NULL && occ[k] != REFRESH_EOL; k++) {
						Coord const cc = Cell(b->PositionCell + occ[k]).As_Coord();
						best_d = std::min(best_d, dist_2d(center, cc));
					}
					if (best_d <= curr_lep && best_d <= max_lep && mark_hit(b->RTTI, b->Fetch_ID())) {
						wave_hits.push_back(BlastTarget{ b, b->RTTI, b->Fetch_ID(), best_d });
					}
				}
				for (int i = 0; i < Units.Count(); i++) {
					UnitClass * u = Units[i];
					if (u == NULL || !u->IsActive || u->IsInLimbo || u->Strength <= 0) {
						continue;
					}
					int const d = dist_2d(center, u->Center_Coord());
					if (d <= curr_lep && d <= max_lep && mark_hit(u->RTTI, u->Fetch_ID())) {
						wave_hits.push_back(BlastTarget{ u, u->RTTI, u->Fetch_ID(), d });
					}
				}
				for (int i = 0; i < Infantry.Count(); i++) {
					InfantryClass * inf = Infantry[i];
					if (inf == NULL || !inf->IsActive || inf->IsInLimbo || inf->Strength <= 0) {
						continue;
					}
					int const d = dist_2d(center, inf->Center_Coord());
					if (d <= curr_lep && d <= max_lep && mark_hit(inf->RTTI, inf->Fetch_ID())) {
						wave_hits.push_back(BlastTarget{ inf, inf->RTTI, inf->Fetch_ID(), d });
					}
				}
				for (int i = 0; i < Terrains.Count(); i++) {
					TerrainClass * tr = Terrains[i];
					if (tr == NULL || !tr->IsActive || tr->IsInLimbo || tr->Strength <= 0) {
						continue;
					}
					int const d = dist_2d(center, tr->Center_Coord());
					if (d <= curr_lep && d <= max_lep && mark_hit(tr->RTTI, tr->Fetch_ID())) {
						wave_hits.push_back(BlastTarget{ tr, tr->RTTI, tr->Fetch_ID(), d });
					}
				}

				for (BlastTarget const & bt : wave_hits) {
					// Re-validate in case a neighboring explosion chain-destroyed this object earlier in the loop.
					bool still_alive = false;
					if (bt.Rtti == RTTI_BUILDING) {
						for (int i = 0; i < Buildings.Count(); i++) if (Buildings[i] == bt.Obj) { still_alive = true; break; }
					} else if (bt.Rtti == RTTI_UNIT) {
						for (int i = 0; i < Units.Count(); i++) if (Units[i] == bt.Obj) { still_alive = true; break; }
					} else if (bt.Rtti == RTTI_INFANTRY) {
						for (int i = 0; i < Infantry.Count(); i++) if (Infantry[i] == bt.Obj) { still_alive = true; break; }
					} else if (bt.Rtti == RTTI_TERRAIN) {
						for (int i = 0; i < Terrains.Count(); i++) if (Terrains[i] == bt.Obj) { still_alive = true; break; }
					}
					if (!still_alive || bt.Obj == NULL || !bt.Obj->IsActive || bt.Obj->IsInLimbo || bt.Obj->Strength <= 0) {
						continue;
					}

					float const ratio = static_cast<float>(bt.Dist) / static_cast<float>(max_lep);
					int const raw_dmg = NukeFxMath::Blast_Damage_At_Ratio(ratio, _NukeDemo.Damage);
					if (raw_dmg <= 0) {
						continue;
					}

					if (bt.Rtti == RTTI_TERRAIN) {
						TerrainClass * tree = static_cast<TerrainClass *>(bt.Obj);
						if (tree->Catch_Fire()) {
							ShaderFX::Tree_Lit(*tree, center);
						}
						if (ratio < 0.42f && wh_fire != NULL) {
							int tdmg = raw_dmg;
							tree->Take_Damage(tdmg, 0, wh_fire, NULL);
						}
						continue;
					}

					WarheadTypeClass const * wh = wh_he;
					if (bt.Rtti == RTTI_INFANTRY && ratio > 0.30f && wh_fire != NULL) {
						wh = wh_fire;
					} else if (ratio <= 0.84f && wh_super != NULL) {
						wh = wh_super;
					}
					int dealt = raw_dmg;
					ShaderFX::HitInfo const fx_hit = ShaderFX::Hit_Prepare(*bt.Obj, center);
					ResultType const res = bt.Obj->Take_Damage(dealt, 0, wh, NULL, true);
					ShaderFX::Object_Hit(fx_hit, dealt, wh, res == RESULT_DESTROYED);
					DamageFX::Object_Hit(fx_hit, (res == RESULT_DESTROYED) ? NULL : bt.Obj, dealt, wh, res == RESULT_DESTROYED);
					HitSparks::Struck(fx_hit, dealt, wh, NULL);

					if (res == RESULT_DESTROYED && wh_he != NULL) {
						if (AnimTypeClass const * ka = Combat_Anim(std::min(raw_dmg, 450), wh_he, Map[fx_hit.Center].Land_Type(), fx_hit.Center)) {
							new AnimClass(ka, fx_hit.Center);
						}
					} else if (res != RESULT_DESTROYED && bt.Rtti == RTTI_UNIT) {
						UnitClass * u = static_cast<UnitClass *>(bt.Obj);
						if (u->IsActive && !u->IsInLimbo && u->Strength > 0) {
							u->Rock(center, std::clamp(static_cast<double>(raw_dmg) * 0.012, 0.9, 3.8));
						}
					}
				}

				// Shatter walls and explosive barrels as the circular shockfront crosses their cells.
				int const r_cells = _NukeDemo.Radius;
				for (int dy = -r_cells; dy <= r_cells; dy++) {
					for (int dx = -r_cells; dx <= r_cells; dx++) {
						Cell const c(_NukeDemo.Target.X + dx, _NukeDemo.Target.Y + dy);
						if (!Map.In_Radar(c)) {
							continue;
						}
						Coord cc = c.As_Coord();
						int const cd = dist_2d(center, cc);
						if (cd <= prev_lep || cd > curr_lep || cd > max_lep) {
							continue;
						}
						CellClass const & cell = Map[c];
						if (cell.Overlay != OVERLAY_NONE && OverlayTypes[cell.Overlay] != NULL
							&& (OverlayTypes[cell.Overlay]->IsWall || OverlayTypes[cell.Overlay]->IsExplosive)) {
							cc.Z = Map.Get_Height_GL(cc);
							int const odmg = NukeFxMath::Blast_Damage_At_Ratio(static_cast<float>(cd) / static_cast<float>(max_lep), _NukeDemo.Damage);
							Explosion_Damage(cc, std::min(odmg, 260), NULL, wh_he, true);
						}
					}
				}

				if (cur_step == 12) {
					Shake_The_Screen(4);
				}
			}

			_NukeDemo.LastStep = cur_step;
			if (cur_step >= NukeFxMath::BLAST_STEPS) {
				_NukeDemo.Done = true;
				DebugString("[NUKEDEMO] completed %d-cell radial blast wave at cell %d,%d (%d objects struck) on frame %d\n",
					_NukeDemo.Radius, (int)_NukeDemo.Target.X, (int)_NukeDemo.Target.Y, (int)_NukeDemo.HitObjects.size(), (int)Frame);
			}
		}
	}
	if (_LiqTibDemo.Frame > 0 && !_LiqTibDemo.Done) {
		int const arm_frame = std::max(1, _LiqTibDemo.Frame - static_cast<int>(LiqTibFxMath::MISSILE_FRAMES));
		if (!_LiqTibDemo.Armed && Frame >= arm_frame) {
			_LiqTibDemo.Armed = true;
			Cell target(_LiqTibDemo.X, _LiqTibDemo.Y);
			if (_LiqTibDemo.X < 0 && !Player_Centre(target)) {
				_LiqTibDemo.Done = true;
			} else if (Map.In_Radar(target)) {
				if (StartDelivery::Is_Active()) {
					StartDelivery::Reset();
				}
				_LiqTibDemo.Target = target;
				ShaderFX::Liquid_Tiberium_Detonation(target.As_Coord(), _LiqTibDemo.Radius, _LiqTibDemo.Frame);
				Sound_Effect(VOC_ICBM1, target.As_Coord(), WORLD_WEAPON);
				DebugString("[LIQTIBDEMO] armed Liquid-T missile toward cell %d,%d radius=%d damage=%d detonate_frame=%d\n",
					(int)target.X, (int)target.Y, _LiqTibDemo.Radius, _LiqTibDemo.Damage, _LiqTibDemo.Frame);
			} else {
				_LiqTibDemo.Done = true;
			}
		}
		if (!_LiqTibDemo.Done && _LiqTibDemo.Armed && Frame >= _LiqTibDemo.Frame && Map.In_Radar(_LiqTibDemo.Target)) {
			int const cur_step = std::min(static_cast<int>(Frame - _LiqTibDemo.Frame), LiqTibFxMath::BLAST_STEPS);
			Coord center = _LiqTibDemo.Target.As_Coord();
			center.Z = Map.Get_Height_GL(center);

			WarheadTypeClass const * wh_he = WarheadTypeClass::From_Name("HE");
			if (wh_he == NULL && Rule != NULL) {
				wh_he = Rule->C4Warhead;
			}
			WarheadTypeClass const * wh_super = (Rule != NULL && Rule->C4Warhead != NULL) ? Rule->C4Warhead : wh_he;
			WarheadTypeClass const * wh_gas = WarheadTypeClass::From_Name("Gas");
			if (wh_gas == NULL) {
				wh_gas = WarheadTypeClass::From_Name("Slimer");
			}
			TiberiumClass const * riparius = (Tiberiums.Count() > TIBERIUM_RIPARIUS) ? Tiberiums[TIBERIUM_RIPARIUS] : NULL;

			if (_LiqTibDemo.LastStep < 0) {
				for (int dy = -2; dy <= 2; dy++) {
					for (int dx = -2; dx <= 2; dx++) {
						if (dx * dx + dy * dy <= 4) {
							Cell const c(_LiqTibDemo.Target.X + dx, _LiqTibDemo.Target.Y + dy);
							if (Map.In_Radar(c)) {
								Map.Deform_Terrain(c, false);
							}
						}
					}
				}
				Shake_The_Screen(9);
				Sound_Effect(VOC_METHIT1, center, WORLD_EXPLOSION);
				if (riparius != NULL) {
					Spawn_Tiberium_Crystal_Shards(riparius, center, Map[center].Brightness, 20);
				}
				if (GasSystem != NULL) {
					for (int k = 0; k < 6; k++) {
						float const ang = 6.2831853f * static_cast<float>(k) / 6.0f;
						Coord gc = center + Coord(static_cast<int>(std::cos(ang) * 180.0f), static_cast<int>(std::sin(ang) * 180.0f), 0);
						gc.Z = Map.Get_Height_GL(gc);
						GasSystem->Spawn_Held_Particle(gc, gc);
					}
				}
			}

			if (_LiqTibDemo.Damage > 0 && cur_step > _LiqTibDemo.LastStep && wh_he != NULL) {
				int const prev_lep = (_LiqTibDemo.LastStep < 0) ? -1 : LiqTibFxMath::Blast_Band_Radius_Leptons(_LiqTibDemo.LastStep, _LiqTibDemo.Radius);
				int const curr_lep = LiqTibFxMath::Blast_Band_Radius_Leptons(cur_step, _LiqTibDemo.Radius);
				int const max_lep = std::max(1, _LiqTibDemo.Radius * CELL_LEPTON);

				auto dist_2d = [](Coord const & a, Coord const & b) -> int {
					long long const dx = static_cast<long long>(a.X) - static_cast<long long>(b.X);
					long long const dy = static_cast<long long>(a.Y) - static_cast<long long>(b.Y);
					return static_cast<int>(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
				};

				auto mark_hit = [&](int rtti, int id) -> bool {
					unsigned const key = (static_cast<unsigned>(rtti) << 24) | (static_cast<unsigned>(id) & 0xFFFFFFu);
					for (unsigned k : _LiqTibDemo.HitObjects) {
						if (k == key) {
							return false;
						}
					}
					_LiqTibDemo.HitObjects.push_back(key);
					return true;
				};

				struct BlastTarget
				{
					ObjectClass * Obj = NULL;
					int Rtti = 0;
					int Dist = 0;
				};
				std::vector<BlastTarget> wave_hits;

				for (int i = 0; i < Buildings.Count(); i++) {
					BuildingClass * b = Buildings[i];
					if (b == NULL || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || (b->Class != NULL && b->Class->IsInvisibleInGame)) {
						continue;
					}
					int best_d = dist_2d(center, b->Center_Coord());
					Cell const * occ = b->Occupy_List();
					for (int k = 0; occ != NULL && occ[k] != REFRESH_EOL; k++) {
						best_d = std::min(best_d, dist_2d(center, Cell(b->PositionCell + occ[k]).As_Coord()));
					}
					if (best_d <= curr_lep && best_d <= max_lep && mark_hit(b->RTTI, b->Fetch_ID())) {
						wave_hits.push_back(BlastTarget{ b, b->RTTI, best_d });
					}
				}
				for (int i = 0; i < Units.Count(); i++) {
					UnitClass * u = Units[i];
					if (u != NULL && u->IsActive && !u->IsInLimbo && u->Strength > 0) {
						int const d = dist_2d(center, u->Center_Coord());
						if (d <= curr_lep && d <= max_lep && mark_hit(u->RTTI, u->Fetch_ID())) {
							wave_hits.push_back(BlastTarget{ u, u->RTTI, d });
						}
					}
				}
				for (int i = 0; i < Infantry.Count(); i++) {
					InfantryClass * inf = Infantry[i];
					if (inf != NULL && inf->IsActive && !inf->IsInLimbo && inf->Strength > 0) {
						int const d = dist_2d(center, inf->Center_Coord());
						if (d <= curr_lep && d <= max_lep && mark_hit(inf->RTTI, inf->Fetch_ID())) {
							wave_hits.push_back(BlastTarget{ inf, inf->RTTI, d });
						}
					}
				}
				for (int i = 0; i < Terrains.Count(); i++) {
					TerrainClass * tr = Terrains[i];
					if (tr != NULL && tr->IsActive && !tr->IsInLimbo && tr->Strength > 0) {
						int const d = dist_2d(center, tr->Center_Coord());
						if (d <= curr_lep && d <= max_lep && mark_hit(tr->RTTI, tr->Fetch_ID())) {
							wave_hits.push_back(BlastTarget{ tr, tr->RTTI, d });
						}
					}
				}

				for (BlastTarget const & bt : wave_hits) {
					bool still_alive = false;
					if (bt.Rtti == RTTI_BUILDING) {
						for (int i = 0; i < Buildings.Count(); i++) if (Buildings[i] == bt.Obj) { still_alive = true; break; }
					} else if (bt.Rtti == RTTI_UNIT) {
						for (int i = 0; i < Units.Count(); i++) if (Units[i] == bt.Obj) { still_alive = true; break; }
					} else if (bt.Rtti == RTTI_INFANTRY) {
						for (int i = 0; i < Infantry.Count(); i++) if (Infantry[i] == bt.Obj) { still_alive = true; break; }
					} else if (bt.Rtti == RTTI_TERRAIN) {
						for (int i = 0; i < Terrains.Count(); i++) if (Terrains[i] == bt.Obj) { still_alive = true; break; }
					}
					if (!still_alive || bt.Obj == NULL || !bt.Obj->IsActive || bt.Obj->IsInLimbo || bt.Obj->Strength <= 0) {
						continue;
					}

					float const ratio = static_cast<float>(bt.Dist) / static_cast<float>(max_lep);
					int const raw_dmg = LiqTibFxMath::Blast_Damage_At_Ratio(ratio, _LiqTibDemo.Damage);
					if (raw_dmg <= 0) {
						continue;
					}

					if (bt.Rtti == RTTI_TERRAIN) {
						TerrainClass * tree = static_cast<TerrainClass *>(bt.Obj);
						if (ratio < 0.65f && wh_super != NULL) {
							int tdmg = raw_dmg;
							tree->Take_Damage(tdmg, 0, wh_super, NULL, true);
						}
						continue;
					}

					WarheadTypeClass const * wh = wh_he;
					if (bt.Rtti == RTTI_INFANTRY && wh_gas != NULL) {
						wh = wh_gas;
					} else if ((bt.Rtti == RTTI_BUILDING || ratio <= 0.85f) && wh_super != NULL) {
						wh = wh_super;
					}
					int dealt = (bt.Rtti == RTTI_BUILDING) ? std::max(raw_dmg, 1200) : raw_dmg;
					ShaderFX::HitInfo const fx_hit = ShaderFX::Hit_Prepare(*bt.Obj, center);
					ResultType const res = bt.Obj->Take_Damage(dealt, 0, wh, NULL, true);
					ShaderFX::Object_Hit(fx_hit, dealt, wh, res == RESULT_DESTROYED);
					DamageFX::Object_Hit(fx_hit, (res == RESULT_DESTROYED) ? NULL : bt.Obj, dealt, wh, res == RESULT_DESTROYED);
					HitSparks::Struck(fx_hit, dealt, wh, NULL);

					if (res == RESULT_DESTROYED) {
						if (riparius != NULL) {
							Spawn_Tiberium_Crystal_Shards(riparius, fx_hit.Center, Map[fx_hit.Center].Brightness, (bt.Rtti == RTTI_BUILDING) ? 12 : 6);
						}
					} else if (bt.Rtti == RTTI_UNIT) {
						UnitClass * u = static_cast<UnitClass *>(bt.Obj);
						if (u->IsActive && !u->IsInLimbo && u->Strength > 0) {
							u->Rock(center, std::clamp(static_cast<double>(raw_dmg) * 0.012, 0.9, 3.8));
						}
					}
				}

				// C&C 3 Catalyst Chain-Reaction on existing Tiberium cells + Fallout Riparius Crystal Seeding in the crater wake!
				int const r_cells = _LiqTibDemo.Radius;
				for (int dy = -r_cells; dy <= r_cells; dy++) {
					for (int dx = -r_cells; dx <= r_cells; dx++) {
						Cell const c(_LiqTibDemo.Target.X + dx, _LiqTibDemo.Target.Y + dy);
						if (!Map.In_Radar(c)) {
							continue;
						}
						Coord cc = c.As_Coord();
						int const cd = dist_2d(center, cc);
						if (cd <= prev_lep || cd > curr_lep || cd > max_lep) {
							continue;
						}
						CellClass & cell = Map[c];
						float const cratio = static_cast<float>(cd) / static_cast<float>(max_lep);

						TiberiumType const existing_tib = cell.Tiberium_Type_Here();
						if (existing_tib != TIBERIUM_NONE && Tiberiums.Count() > existing_tib && Tiberiums[existing_tib] != NULL) {
							// Exothermic catalyst sympathetic detonation on existing Tiberium deposits!
							cc.Z = Map.Get_Height_GL(cc);
							Spawn_Tiberium_Crystal_Shards(Tiberiums[existing_tib], cc, cell.Brightness, 4);
							continue;
						}

						if (cell.Overlay != OVERLAY_NONE && OverlayTypes[cell.Overlay] != NULL
							&& (OverlayTypes[cell.Overlay]->IsWall || OverlayTypes[cell.Overlay]->IsExplosive)) {
							cc.Z = Map.Get_Height_GL(cc);
							int const odmg = LiqTibFxMath::Blast_Damage_At_Ratio(cratio, _LiqTibDemo.Damage);
							Explosion_Damage(cc, std::min(odmg, 260), NULL, wh_he, true);
							continue;
						}

						// Seed fresh glowing Riparius Tiberium crystals across bare scorched Ground Zero & mid-ring earth!
						uint32_t const chash = static_cast<uint32_t>(c.X) * 73856093u ^ static_cast<uint32_t>(c.Y) * 19349663u ^ 0x51C0FFEEu;
						int seed_stage = 0;
						if (LiqTibFxMath::Should_Seed_Fallout_Crystal(cratio, chash, seed_stage)) {
							cell.Place_Tiberium(TIBERIUM_RIPARIUS, seed_stage);
						}
					}
				}

				if (cur_step == 10) {
					Shake_The_Screen(5);
				}
			}

			_LiqTibDemo.LastStep = cur_step;
			if (cur_step >= LiqTibFxMath::BLAST_STEPS) {
				_LiqTibDemo.Done = true;
				DebugString("[LIQTIBDEMO] completed %d-cell Liquid Tiberium blast wave at cell %d,%d (%d objects struck) on frame %d\n",
					_LiqTibDemo.Radius, (int)_LiqTibDemo.Target.X, (int)_LiqTibDemo.Target.Y, (int)_LiqTibDemo.HitObjects.size(), (int)Frame);
			}
		}
	}
	if (_GroundShift.Frame > 0 && !_GroundShift.Done && Frame >= _GroundShift.Frame && PlayerPtr != NULL) {
		_GroundShift.Done = true;
		Cell centre(_GroundShift.X, _GroundShift.Y);
		if (_GroundShift.X < 0 && !Player_Centre(centre)) {
			DebugString("[GROUNDSHIFT] no centre\n");
			return;
		}
		int const r = std::clamp(_GroundShift.Radius, 1, 40);
		std::vector<Cell> picks;
		for (int dy = -r; dy <= r; dy++) {
			for (int dx = -r; dx <= r; dx++) {
				Cell const c(centre.X + dx, centre.Y + dy);
				if (!Map.In_Radar(c) || !Map.Is_Shrouded_Apparent(Map[c].Cell_Coord())) {
					continue;
				}
				bool seen_near = false;
				for (int ny = -2; ny <= 2 && !seen_near; ny++) {
					for (int nx = -2; nx <= 2 && !seen_near; nx++) {
						Cell const n(c.X + nx, c.Y + ny);
						seen_near = Map.In_Radar(n) && !Map.Is_Shrouded_Apparent(Map[n].Cell_Coord());
					}
				}
				if (seen_near) {
					picks.push_back(c);
				}
			}
		}
		int x0 = 9999, y0 = 9999, x1 = -1, y1 = -1;
		for (Cell const & c : picks) {
			CellClass & cell = Map[c];
			cell.Height = static_cast<char>(std::clamp(static_cast<int>(cell.Height) + _GroundShift.Levels, 0, 14));
			x0 = std::min(x0, (int)c.X);
			y0 = std::min(y0, (int)c.Y);
			x1 = std::max(x1, (int)c.X);
			y1 = std::max(y1, (int)c.Y);
		}
		// The apparent shroud depends on the cell's level, so a raised cell may come out of it.
		int still = 0;
		for (Cell const & c : picks) {
			still += Map.Is_Shrouded_Apparent(Map[c].Cell_Coord()) ? 1 : 0;
		}
		DebugString("[GROUNDSHIFT] frame=%d centre=%d,%d shrouded cells by explored ground=%d shifted by %d levels, cells %d,%d..%d,%d; still shrouded after the raise=%d\n",
			(int)Frame, (int)centre.X, (int)centre.Y, (int)picks.size(), _GroundShift.Levels, x0, y0, x1, y1, still);
	}
	if (_WakeDemo.Frame > 0 && Frame >= _WakeDemo.Frame && Rule != NULL && Rule->Wake != NULL) {
		if (!_WakeDemo.Searched) {
			_WakeDemo.Searched = true;
			Cell from(_WakeDemo.X, _WakeDemo.Y);
			if (_WakeDemo.X < 0) {
				Player_Centre(from);
			}
			for (int ring = 0; ring <= 80 && _WakeDemo.Centre == CELL_NONE; ring++) {
				for (int dy = -ring; dy <= ring && _WakeDemo.Centre == CELL_NONE; dy++) {
					for (int dx = -ring; dx <= ring && _WakeDemo.Centre == CELL_NONE; dx++) {
						Cell const c(from.X + dx, from.Y + dy);
						if (std::max(std::abs(dx), std::abs(dy)) == ring && Open_Water(c)) {
							_WakeDemo.Centre = c;
						}
					}
				}
			}
			for (int dy = -4; dy <= 4 && _WakeDemo.Centre != CELL_NONE; dy += 2) {
				for (int dx = -4; dx <= 4 && _WakeDemo.Cells.size() < 8; dx += 2) {
					Cell const c(_WakeDemo.Centre.X + dx, _WakeDemo.Centre.Y + dy);
					if (Open_Water(c)) {
						_WakeDemo.Cells.push_back(c);
					}
				}
			}
			DebugString("[WAKEDEMO] centre=%d,%d water cells=%d\n", (int)_WakeDemo.Centre.X, (int)_WakeDemo.Centre.Y, (int)_WakeDemo.Cells.size());
		}
		if (!_WakeDemo.Cells.empty() && (Frame - _WakeDemo.Frame) % _WakeDemo.Every == 0) {
			for (Cell const & c : _WakeDemo.Cells) {
				Coord const at = c.As_Coord();
				new AnimClass(Rule->Wake, Coord(at.X, at.Y, Map.Get_Height_GL(at)));
			}
			DebugString("[WAKEDEMO] frame=%d %d wakes\n", (int)Frame, (int)_WakeDemo.Cells.size());
		}
	}
	if (_RicochetFrom > 0 && Frame >= _RicochetFrom && (Frame - _RicochetFrom) % _RicochetEvery == 0) {
		AnimType const type = AnimTypeClass::From_Name(_RicochetAnim);
		for (JumpjetTest const & j : _JumpjetTests) {
			if (type == ANIM_NONE || j.Soldier == NULL || !j.Soldier->IsActive || j.Soldier->IsInLimbo) {
				continue;
			}
			Coord const at = j.Soldier->Center_Coord();
			new AnimClass(AnimTypes[type], at);
			DebugString("[RICOCHETDEMO] frame=%d %s at=%d,%d,%d height=%d\n", (int)Frame, _RicochetAnim, at.X, at.Y, at.Z, j.Soldier->HeightAGL);
		}
		if (type != ANIM_NONE && _RicochetX >= 0 && _RicochetDeck == CELL_NONE) {
			for (int ring = 0; ring <= 80 && _RicochetDeck == CELL_NONE; ring++) {
				for (int dy = -ring; dy <= ring && _RicochetDeck == CELL_NONE; dy++) {
					for (int dx = -ring; dx <= ring && _RicochetDeck == CELL_NONE; dx++) {
						Cell const c(_RicochetX + dx, _RicochetY + dy);
						if (std::max(std::abs(dx), std::abs(dy)) == ring && Map.In_Radar(c) && Map[c].IsUnderBridge) {
							_RicochetDeck = c;
						}
					}
				}
			}
			DebugString("[RICOCHETDEMO] bridge deck cell=%d,%d\n", (int)_RicochetDeck.X, (int)_RicochetDeck.Y);
			if (_RicochetDeck == CELL_NONE) {
				_RicochetX = -1;
			}
		}
		if (type != ANIM_NONE && _RicochetDeck != CELL_NONE) {
			Coord at = _RicochetDeck.As_Coord();
			at.Z = Map.Get_Height_GL(at) + BRIDGE_LEPTON_HEIGHT;
			new AnimClass(AnimTypes[type], at);
			DebugString("[RICOCHETDEMO] frame=%d %s on the deck at=%d,%d,%d\n", (int)Frame, _RicochetAnim, at.X, at.Y, at.Z);
		}
	}
}

}


bool Viewdiag_Tx_Test(void)
{
	return(_TxTest.Queued);
}


void Viewdiag_Tx_Dressed(int width, int height, int picture_w, int picture_h, int zoom, bool title, bool hint)
{
	if (_TxTest.Queued) {
		DebugString("[TXTEST] dressed window=%dx%d picture=%dx%d zoom=%d title=%d hint=%d\n", width, height, picture_w, picture_h, zoom, title ? 1 : 0, hint ? 1 : 0);
	}
}


void Viewdiag_Tx_Pass(bool ended)
{
	if (!_TxTest.Queued) {
		return;
	}
	unsigned const now = timeGetTime();
	char path[300];
	if (_TxTest.Start == 0) {
		_TxTest.Start = now;
		DebugString("[TXTEST] modal loop entered at frame %d\n", (int)Frame);
	}
	if (!ended) {
		if (_TxTest.Phase == 0 && now - _TxTest.Start >= static_cast<unsigned>(_TxTest.PlayMs)) {
			snprintf(path, sizeof(path), "%s%sTXTEST_PLAY.BMP", _ShotDir.c_str(), _ShotDir.empty() ? "" : "\\");
			Backend_Request_Screenshot(path, 0, 0, 0, 0, 0, 0);
			_TxTest.Phase = 1;
			_TxTest.PhaseAt = now;
			DebugString("[TXTEST] playing: image %s\n", path);
		} else if (_TxTest.Phase == 1 && now - _TxTest.PhaseAt >= 500u) {
			Keyboard->Put(KN_ESC);
			_TxTest.Phase = 2;
			_TxTest.PhaseAt = now;
			DebugString("[TXTEST] Escape pressed %u ms into the transmission\n", now - _TxTest.Start);
		}
		return;
	}
	if (_TxTest.Phase < 3) {
		DebugString("[TXTEST] end screen up (REPLAY / RESUME) after phase %d\n", _TxTest.Phase);
		_TxTest.Phase = 3;
		_TxTest.PhaseAt = now;
	} else if (_TxTest.Phase == 3 && now - _TxTest.PhaseAt >= 700u) {
		snprintf(path, sizeof(path), "%s%sTXTEST_END.BMP", _ShotDir.c_str(), _ShotDir.empty() ? "" : "\\");
		Backend_Request_Screenshot(path, 0, 0, 0, 0, 0, 0);
		_TxTest.Phase = 4;
		_TxTest.PhaseAt = now;
		DebugString("[TXTEST] end screen: image %s\n", path);
	} else if (_TxTest.Phase == 4 && now - _TxTest.PhaseAt >= 700u) {
		Keyboard->Put(KN_RETURN);
		_TxTest.Phase = 5;
		DebugString("[TXTEST] Enter pressed on the end screen\n");
	}
}


void Viewdiag_Tx_Done(bool ended)
{
	if (!_TxTest.Queued) {
		return;
	}
	char path[300];
	snprintf(path, sizeof(path), "%s%sTXTEST_AFTER.BMP", _ShotDir.c_str(), _ShotDir.empty() ? "" : "\\");
	Backend_Request_Screenshot(path, 0, 0, 0, 0, 0, 0);
	DebugString("[TXTEST] modal loop over at frame %d: ended=%d phase=%d, next frame image %s\n", (int)Frame, ended ? 1 : 0, _TxTest.Phase, path);
}


bool Viewdiag_Ricochet_Mark(void)
{
	return(_RicochetFrom > 0 && _RicochetMark != 0);
}


bool Viewdiag_Occluder_Log(void)
{
	return(_GroundShift.Frame > 0);
}


static bool _FlareShowcase = false;
static bool _FlareShowcaseDone = false;

static void Flare_Showcase_Tick(void)
{
	if (!_FlareShowcase || _FlareShowcaseDone || Frame < 18 || PlayerPtr == nullptr || TacticalMap == nullptr) {
		return;
	}
	_FlareShowcaseDone = true;
	Cell base = TacticalMap->Pixel_To_Cell(Point2D(TacticalRect.Width / 2, TacticalRect.Height / 2));
	if (!Map.In_Local_Radar(base)) {
		return;
	}
	auto clamp_cell = [&](int dx, int dy) -> Cell {
		Cell c(static_cast<short>(base.X + dx), static_cast<short>(base.Y + dy));
		return Map.In_Local_Radar(c) ? c : base;
	};
	int const hid = PlayerPtr->HeapID;
	// 1. Reworked BEACON.TC32 drop-zone strobe bollard.
	if (Rule != nullptr && Rule->FlareAnim != nullptr) {
		Cell const c = clamp_cell(-1, -1);
		Coord at = c.As_Coord();
		at.Z = Map.Get_Height_GL(at);
		AnimClass * a = new AnimClass(Rule->FlareAnim, at);
		if (a != nullptr) a->IsInert = true;
	}
	// 2. Upgraded SMOKLAND landing zone smoke animation.
	AnimType const smok_id = AnimTypeClass::From_Name("SMOKLAND");
	if (smok_id != ANIM_NONE && AnimTypes[smok_id] != nullptr) {
		Cell const c = clamp_cell(3, -1);
		Coord at = c.As_Coord();
		at.Z = Map.Get_Height_GL(at);
		AnimClass * a = new AnimClass(AnimTypes[smok_id], at);
		if (a != nullptr) a->IsInert = true;
	}
	// 3. Illumination parachute flare, crimson emergency road flare, and contested amber landing flare.
	Flare::Spawn(hid, FlareLogic::FlareKind::ILLUMINATION, clamp_cell(-3, -4), 500, 0);
	Flare::Spawn(hid, FlareLogic::FlareKind::EMERGENCY, clamp_cell(-4, 2), 500, 0);
	Flare::Spawn(hid, FlareLogic::FlareKind::LANDING, clamp_cell(4, 2), 500, FlareLogic::FLARE_FLAG_CONTESTED);
	// 4. Two reworked Team Map Beacons: steady tactical ("Defend here") + urgent ("Need help here").
	auto place_team_beacon = [&](int slot, Cell const & c, char const * label) {
		EventClass ev;
		std::memset(&ev, 0, sizeof(ev));
		ev.Type = static_cast<unsigned char>(EventClass::BEACON_PLACE);
		ev.ID = hid;
		ev.Frame = Frame;
		ev.Data.Beacon.Slot = static_cast<unsigned char>(slot);
		ev.Data.Beacon.Where = c;
		Beacon_Execute_Event(ev);
		ev.Type = static_cast<unsigned char>(EventClass::BEACON_TEXT);
		ev.Data.Beacon.Offset = 0;
		std::strncpy(ev.Data.Beacon.Text, label, sizeof(ev.Data.Beacon.Text));
		Beacon_Execute_Event(ev);
	};
	place_team_beacon(0, clamp_cell(-1, 3), "Defend here");
	place_team_beacon(1, clamp_cell(5, -3), "Need help here");
}

extern PaletteClass IsoTilePalette;

namespace VfxDemo {

Presentation Picture{};
bool WeatherStudy = false;
bool Plume = false;
bool FluidSim = false;
bool RainSim = false;
int FilmSamples = 1;
float FilmBehind = 0.0f;
static int FilmRate = 1;
static int LastGasFrame = -1;
static int LastClusterFrame = -1;
static int LastChemFrame = -1;
static float LastChemAlpha = -1.0f;
static int LastChemTacX = INT_MIN;
static int LastChemTacY = INT_MIN;
static int LastVoxFrame[ChemFluid::MAX_DOMAINS] = { -9999, -9999 };
static bool ChemLookValid = false;
static int ChemLookFrame = -1;
static ChemFrame Chem{};
static std::unordered_set<int> FluidIds;
static std::vector<int> DomainPids[ChemFluid::MAX_DOMAINS];
static RainFrame Rain{};
static std::vector<RainLight> RainLights;
static RainImpulse RainImpulses[RainPhysics::MAX_IMPULSES]{};
static int RainImpNext = 0;
static double LastRainImpSec = -1.0;
static std::vector<RainImpulse> ActiveRainImpulses;
static std::vector<RainVert> RainAlphaBuf;
static std::vector<RainVert> RainAddBuf;

bool WaterSim = false;
static WaterFrame Water{};
struct WaterFootRef {
	float X0, Y0, X1, Y1;
	float DirX, DirY;
	float HalfW;
	int FootH, TopH;
};
struct WaterRimNode {
	float LipX, LipY, TopZ, FootZ;
	float DirX, DirY;
	float ThrowLep;
	float UWorld;
	float EdgeMask;
	bool HasUpstream;
};
struct WaterRimChain {
	std::vector<WaterRimNode> Nodes;
	float ChainInvTf;
	float DropFactor;
	float PlungePower;
	uint32_t Seed;
	bool IsSnow;
};
static std::vector<WaterCascade> WaterCascades;
static std::vector<WaterFootRef> WaterFeet;
static std::vector<WaterRimChain> WaterRimChains;
static std::vector<float> WaterBrinkCache;
static std::vector<float> WaterBrinkDepthCache;
static int WaterBrinkSide = 0;
static WaterImpact WaterImpacts[WaterPhysics::MAX_WATER_IMPACTS]{};
static uint32_t WaterImpSeq = 1u;
static double LastWaterSec = -1.0;
static int WaterMapTheater = -1;
static int WaterMapSide = 0;
static int WaterMapLastFrame = -9999;
static int WaterMapScanRow = 0;
static std::vector<uint32_t> WaterRowSig;
static bool WaterMapDirty = true;
static int PrevWaterSimOriginX = 0;
static int PrevWaterSimOriginY = 0;
static int PrevFineDepthOriginX = -99999;
static int PrevFineDepthOriginY = -99999;
static uint32_t PrevFineDepthHydroVersion = 0;
static bool WaterSimInitialized = false;
static double LastWaterSimSec = -1.0;


void Clear_Rain()
{
	Rain = {};
	RainLights.clear();
	for (auto & imp : RainImpulses) imp = {};
	RainImpNext = 0;
	ActiveRainImpulses.clear();
	RainAlphaBuf.clear();
	RainAddBuf.clear();
	LastRainImpSec = -1.0;
}


void Begin_Rain_Lights()
{
	RainLights.clear();
}


void Record_Rain_Light(float wx, float wy, float wz, float reach, float r, float g, float b, bool flash)
{
	if ((!RainSim && !WaterSim) || reach < 32.0f) return;
	float const peak = std::max({ r, g, b });
	if (peak < 0.03f) return;
	RainLight const rl{ wx, wy, wz, reach, r, g, b, flash };
	if (RainLights.size() < size_t(RainPhysics::MAX_LIGHTS)) {
		RainLights.push_back(rl);
		return;
	}
	float const lum = peak * (flash ? 1.5f : 1.0f);
	size_t weak_idx = 0;
	float weak_lum = std::max({ RainLights[0].R, RainLights[0].G, RainLights[0].B }) * (RainLights[0].Flash ? 1.5f : 1.0f);
	for (size_t i = 1; i < RainLights.size(); ++i) {
		float const cur = std::max({ RainLights[i].R, RainLights[i].G, RainLights[i].B }) * (RainLights[i].Flash ? 1.5f : 1.0f);
		if (cur < weak_lum) {
			weak_lum = cur;
			weak_idx = i;
		}
	}
	if (lum > weak_lum) {
		RainLights[weak_idx] = rl;
	}
}


void Record_Rain_Impulse(Coord const & where, int strength, bool swirl)
{
	if (!RainSim || strength < 35) return;
	RainImpulse & slot = RainImpulses[RainImpNext];
	RainImpNext = (RainImpNext + 1) % RainPhysics::MAX_IMPULSES;
	slot.WX = float(where.X);
	slot.WY = float(where.Y);
	slot.WZ = float(where.Z);
	slot.Age = 0.0f;
	slot.MaxAge = swirl ? 0.45f : std::clamp(0.75f + float(strength) * 0.008f, 0.75f, 1.8f);
	slot.Radius = swirl ? 360.0f : std::clamp(280.0f + float(strength) * 5.2f, 320.0f, 1280.0f);
	slot.Strength = swirl ? 420.0f : std::clamp(320.0f + float(strength) * 6.5f, 350.0f, 1450.0f);
	slot.Swirl = swirl;
}


int Get_Rain_Impulses(RainImpulse const * & out_impulses)
{
	out_impulses = ActiveRainImpulses.empty() ? nullptr : ActiveRainImpulses.data();
	return int(ActiveRainImpulses.size());
}


RainFrame & Get_Rain_Frame()
{
	return Rain;
}


std::vector<RainVert> & Rain_Alpha_Verts()
{
	return RainAlphaBuf;
}


std::vector<RainVert> & Rain_Add_Verts()
{
	return RainAddBuf;
}


static void Rebuild_Light_Grid(float tac_px, float tac_py, float world_w, float world_h, float zpix,
	float flash_x, float flash_y, float flash_env, float flash_radius,
	float flash_r, float flash_g, float flash_b)
{
	constexpr int GW = RainPhysics::LIGHT_GRID_W;
	constexpr int GH = RainPhysics::LIGHT_GRID_H;
	size_t const grid_floats = size_t(GW) * size_t(GH) * 4u;
	if (Rain.LightGrid.size() != grid_floats) {
		Rain.LightGrid.resize(grid_floats);
	}
	std::fill(Rain.LightGrid.begin(), Rain.LightGrid.end(), 0.0f);

	if (world_w > 0.0f && world_h > 0.0f) {
		float const scale_x = float(ISO_TILE_PIXEL_W) * 0.5f / float(CELL_LEPTON);
		float const scale_y = float(ISO_TILE_PIXEL_H) * 0.5f / float(CELL_LEPTON);
		auto project_xy = [scale_x, scale_y, tac_px, tac_py, zpix](float wx, float wy, float wz, float & out_sx, float & out_sy) {
			out_sx = (wx - wy) * scale_x - tac_px;
			float const z_px = (zpix > 0.0f) ? (wz * zpix) : float(Tactical::Z_Lepton_To_Pixel(int(wz)));
			out_sy = (wx + wy) * scale_y - z_px - tac_py;
		};
		float const rad_per_lep = float(ISO_TILE_PIXEL_W) * 0.70710678f / float(CELL_LEPTON);
		auto splat_uv = [world_w, world_h](float u, float v, float rad_px, float r, float g, float b) {
			float const peak = std::max({ r, g, b });
			if (rad_px <= 1.0f || peak <= 0.001f) return;
			float const rx = std::max(0.75f, (rad_px / world_w) * float(GW));
			float const ry = std::max(0.75f, (rad_px / world_h) * float(GH));
			float const gcx = u * float(GW);
			float const gcy = v * float(GH);
			int const x0 = std::max(0, int(std::floor(gcx - rx * 1.25f)));
			int const x1 = std::min(GW - 1, int(std::ceil(gcx + rx * 1.25f)));
			int const y0 = std::max(0, int(std::floor(gcy - ry * 1.25f)));
			int const y1 = std::min(GH - 1, int(std::ceil(gcy + ry * 1.25f)));
			if (x0 > x1 || y0 > y1) return;
			float const inv_rx = 1.0f / rx;
			float const inv_ry = 1.0f / ry;
			for (int gy = y0; gy <= y1; ++gy) {
				float const dy = (float(gy) + 0.5f - gcy) * inv_ry;
				float const dy2 = dy * dy;
				if (dy2 > 1.5f) continue;
				for (int gx = x0; gx <= x1; ++gx) {
					float const dx = (float(gx) + 0.5f - gcx) * inv_rx;
					float const d2 = dx * dx + dy2;
					if (d2 > 1.5f) continue;
					float const w = std::exp(-2.6f * d2);
					size_t const idx = (size_t(gy) * size_t(GW) + size_t(gx)) * 4u;
					Rain.LightGrid[idx + 0] = std::min(4.0f, Rain.LightGrid[idx + 0] + r * w);
					Rain.LightGrid[idx + 1] = std::min(4.0f, Rain.LightGrid[idx + 1] + g * w);
					Rain.LightGrid[idx + 2] = std::min(4.0f, Rain.LightGrid[idx + 2] + b * w);
					Rain.LightGrid[idx + 3] = std::min(4.0f, Rain.LightGrid[idx + 3] + peak * w);
				}
			}
		};

		for (RainLight const & rl : RainLights) {
			float sx = 0.0f, sy = 0.0f;
			project_xy(rl.WX, rl.WY, rl.WZ, sx, sy);
			float const boost = rl.Flash ? 1.4f : 1.0f;
			splat_uv(sx / world_w, sy / world_h, rl.Reach * rad_per_lep,
				std::max(0.0f, rl.R) * boost,
				std::max(0.0f, rl.G) * boost,
				std::max(0.0f, rl.B) * boost);
		}

		if (flash_env > 0.01f && flash_radius > 1.0f) {
			splat_uv(flash_x / world_w, flash_y / world_h, flash_radius,
				std::max(0.0f, flash_r) * flash_env,
				std::max(0.0f, flash_g) * flash_env,
				std::max(0.0f, flash_b) * flash_env);
		}
	}
	Rain.LightGridDirty = true;
}


void Prepare_Rain_Frame(double game_s, float precip, float wind_e, float wind_n, float wind_speed, float wind_storm,
	float drift_along, float drift_across, uint32_t seed,
	float base_r, float base_g, float base_b, float night_dark,
	float flash_x, float flash_y, float flash_env, float flash_radius,
	float flash_r, float flash_g, float flash_b,
	float tac_px, float tac_py, float world_w, float world_h, float depth_bias, float zpix,
	int occ_side, bool occ_ready)
{
	if (!RainSim) {
		Rain.Enabled = false;
		Rain.ImpulseCount = 0;
		Rain.LightGridDirty = false;
		ActiveRainImpulses.clear();
		return;
	}

	double dt = 0.0;
	if (LastRainImpSec < 0.0 || game_s < LastRainImpSec || (game_s - LastRainImpSec) > 2.0) {
		LastRainImpSec = game_s;
	} else {
		dt = std::clamp(game_s - LastRainImpSec, 0.0, 0.15);
		LastRainImpSec = game_s;
	}
	float const dt_f = float(dt);

	ActiveRainImpulses.clear();
	for (int i = 0; i < RainPhysics::MAX_IMPULSES; ++i) {
		RainImpulse & imp = RainImpulses[i];
		if (imp.MaxAge <= 0.0f) continue;
		imp.Age += dt_f;
		if (imp.Age >= imp.MaxAge) {
			imp = {};
			continue;
		}
		ActiveRainImpulses.push_back(imp);
	}

	float const scale_x = float(ISO_TILE_PIXEL_W) * 0.5f / float(CELL_LEPTON);
	float const scale_y = float(ISO_TILE_PIXEL_H) * 0.5f / float(CELL_LEPTON);
	auto project_xy = [scale_x, scale_y, tac_px, tac_py, zpix](float wx, float wy, float wz, float & out_sx, float & out_sy) {
		out_sx = (wx - wy) * scale_x - tac_px;
		float const z_px = (zpix > 0.0f) ? (wz * zpix) : float(Tactical::Z_Lepton_To_Pixel(int(wz)));
		out_sy = (wx + wy) * scale_y - z_px - tac_py;
	};

	// Append temporary rotor-downwash swirling impulses for visible low-flying aircraft without touching persistent blast slots.
	for (int i = 0; i < Aircraft.Count(); ++i) {
		AircraftClass * a = Aircraft[i];
		if (a == nullptr || !a->IsActive || a->IsInLimbo || a->Strength <= 0) continue;
		int const agl = a->Get_Height_AGL();
		if (agl <= 0 || agl >= 420) continue;
		if (a->Cloak != UNCLOAKED) continue;
		if (MainWindow && !Debug_Map && a->Visual_Character() == VISUAL_HIDDEN) continue;
		Coord const c = a->Center_Coord();
		if (Map.Is_Shrouded_Apparent(c) || Map.Is_Fogged_Apparent(c)) continue;
		float const gz = float(std::max(0, c.Z - agl));
		float sx = 0.0f, sy = 0.0f;
		project_xy(float(c.X), float(c.Y), gz, sx, sy);
		if (world_w > 0.0f && world_h > 0.0f && (sx < -400.0f || sy < -400.0f || sx > world_w + 400.0f || sy > world_h + 400.0f)) {
			continue;
		}
		float const h_k = std::clamp(1.0f - float(agl) / 420.0f, 0.15f, 1.0f);
		RainImpulse wash{};
		wash.WX = float(c.X);
		wash.WY = float(c.Y);
		wash.WZ = gz;
		wash.Age = 0.0f;
		wash.MaxAge = 0.45f;
		wash.Radius = 360.0f;
		wash.Strength = 420.0f * h_k;
		wash.Swirl = true;
		ActiveRainImpulses.push_back(wash);
	}

	// Pack up to MAX_SHEET_IMPULSES strongest active impulses for the GPU rain sheet shader.
	for (int k = 0; k < RainPhysics::MAX_SHEET_IMPULSES; ++k) {
		Rain.ImpPos[k][0] = Rain.ImpPos[k][1] = Rain.ImpPos[k][2] = Rain.ImpPos[k][3] = 0.0f;
	}
	struct ImpRank {
		size_t Index;
		float Front;
		float ActiveStrength;
	};
	std::vector<ImpRank> ranks;
	ranks.reserve(ActiveRainImpulses.size());
	for (size_t i = 0; i < ActiveRainImpulses.size(); ++i) {
		RainImpulse const & imp = ActiveRainImpulses[i];
		float const front = imp.Swirl ? imp.Radius : (imp.Radius * (1.0f - std::exp(-imp.Age * 5.2f)));
		float const active_str = imp.Strength * std::exp(-imp.Age * 1.9f);
		if (active_str > 1.0f) {
			ranks.push_back(ImpRank{ i, front, active_str });
		}
	}
	std::sort(ranks.begin(), ranks.end(), [](ImpRank const & a, ImpRank const & b) {
		return a.ActiveStrength > b.ActiveStrength;
	});
	int const imp_count = std::min(int(ranks.size()), RainPhysics::MAX_SHEET_IMPULSES);
	for (int k = 0; k < imp_count; ++k) {
		RainImpulse const & imp = ActiveRainImpulses[ranks[k].Index];
		Rain.ImpPos[k][0] = imp.WX;
		Rain.ImpPos[k][1] = imp.WY;
		Rain.ImpPos[k][2] = ranks[k].Front;
		Rain.ImpPos[k][3] = ranks[k].ActiveStrength;
	}
	Rain.ImpulseCount = imp_count;

	// Build 64x36 view-aligned light scatter grid.
	Rebuild_Light_Grid(tac_px, tac_py, world_w, world_h, zpix,
		flash_x, flash_y, flash_env, flash_radius, flash_r, flash_g, flash_b);

	Rain.Enabled = true;
	Rain.GameSeconds = game_s;
	Rain.Precip = precip;
	Rain.WindE = wind_e;
	Rain.WindN = wind_n;
	Rain.WindSpeed = wind_speed;
	Rain.WindStorm = wind_storm;
	Rain.DriftAlong = drift_along;
	Rain.DriftAcross = drift_across;
	Rain.Seed = seed;
	Rain.BaseR = base_r;
	Rain.BaseG = base_g;
	Rain.BaseB = base_b;
	Rain.NightDark = night_dark;
	Rain.SheetAlphaMax = 0.16f + 0.06f * std::clamp(wind_storm, 0.0f, 1.0f);
	Rain.UnitProtect = 0.55f;
	Rain.FlashX = flash_x;
	Rain.FlashY = flash_y;
	Rain.FlashEnv = flash_env;
	Rain.FlashRadius = flash_radius;
	Rain.FlashR = flash_r;
	Rain.FlashG = flash_g;
	Rain.FlashB = flash_b;
	Rain.TacPixelX = tac_px;
	Rain.TacPixelY = tac_py;
	Rain.WorldW = world_w;
	Rain.WorldH = world_h;
	Rain.DepthBias = depth_bias;
	Rain.ZPixPerLep = zpix;
	Rain.OccSide = occ_side;
	Rain.OccReady = occ_ready;
}


static uint32_t Water_Hash32(uint32_t x)
{
	x ^= x >> 16;
	x *= 0x7feb352du;
	x ^= x >> 15;
	x *= 0x846ca68bu;
	x ^= x >> 16;
	return x;
}


static float Water_Hash01(uint32_t seed, uint32_t salt)
{
	return float(Water_Hash32(seed ^ (salt * 0x9e3779b9u)) & 0x00FFFFFFu) / 16777216.0f;
}


static bool Water_Tile_In(CellClass const & cc, IsometricTileType first, int count)
{
	return first != ISOTILE_INVALID && int(cc.ITType) >= int(first) && int(cc.ITType) < int(first) + count;
}


static bool Water_Is_Fall_Tile(CellClass const & cc)
{
	return Water_Tile_In(cc, IsometricTileTypeClass::WaterfallEast, WATERFALL_EAST_COUNT)
		|| Water_Tile_In(cc, IsometricTileTypeClass::WaterfallWest, WATERFALL_WEST_COUNT)
		|| Water_Tile_In(cc, IsometricTileTypeClass::WaterfallNorth, WATERFALL_NORTH_COUNT)
		|| Water_Tile_In(cc, IsometricTileTypeClass::WaterfallSouth, WATERFALL_SOUTH_COUNT);
}


static bool Water_Is_WSlope_Tile(CellClass const & cc)
{
	int const count = IsometricTileTypes.Count();
	if (cc.ITType == ISOTILE_NONE || int(cc.ITType) < 0 || int(cc.ITType) >= count) return false;
	IsometricTileTypeClass const * const tile = IsometricTileTypes[cc.ITType];
	return tile != nullptr && WaterShore::Slope_File(tile->Filename);
}


static bool Water_Is_Pier_Tile(CellClass const & cc)
{
	if (IsometricTileTypeClass::BridgeSet != ISOTILE_INVALID) {
		int const off = int(cc.ITType) - int(IsometricTileTypeClass::BridgeSet);
		if ((off >= 6 && off <= 9) || (off >= 11 && off <= 14)) return true;
	}
	if (IsometricTileTypeClass::TrainBridgeSet != ISOTILE_INVALID) {
		int const off = int(cc.ITType) - int(IsometricTileTypeClass::TrainBridgeSet);
		if ((off >= 6 && off <= 9) || (off >= 11 && off <= 14)) return true;
	}
	return cc.Is_Tile_Narrow_Bridge() && !cc.IsBridgeDeck && cc.IsUnderBridge;
}


static bool Water_Tile_Has_Rock_Subtile(CellClass const & cc, std::vector<int8_t> & rock_cache)
{
	int const count = IsometricTileTypes.Count();
	if (cc.ITType == ISOTILE_NONE || int(cc.ITType) < 0 || int(cc.ITType) >= count) return false;
	IsometricTileTypeClass const * const tile = IsometricTileTypes[cc.ITType];
	if (tile == nullptr) return false;
	if (IsometricTileTypeClass::MountainSet != ISOTILE_INVALID && IsometricTileTypeClass::MountainCount >= 24) {
		int const place = int(cc.ITType) - int(IsometricTileTypeClass::MountainSet);
		if (place >= 21 && place <= 23 && _strnicmp(tile->Filename, "pmount", 6) == 0) {
			return true;
		}
	}
	if (!Water_Tile_In(cc, IsometricTileTypeClass::WaterSet, WATER_COUNT)) return false;
	if (rock_cache.size() != size_t(count)) {
		rock_cache.assign(size_t(count), int8_t(-1));
	}
	int8_t & known = rock_cache[size_t(cc.ITType)];
	if (known < 0) {
		known = 0;
		IsoTileSet const * const set = static_cast<IsoTileSet const *>(tile->ObjectTypeClass::Get_Image_Data());
		for (int k = 0; set != nullptr && k < set->Tile_Count() && known == 0; ++k) {
			if (set->Fetch_Record_Pointer(k) != nullptr && tile->Land_Type(k) == LAND_ROCK) {
				known = 1;
			}
		}
	}
	return known > 0;
}


static float Water_Fall_Wet_Share(CellClass const & cc, bool snow, std::unordered_map<uint32_t, float> & wet_cache)
{
	int const count = IsometricTileTypes.Count();
	if (cc.ITType == ISOTILE_NONE || int(cc.ITType) < 0 || int(cc.ITType) >= count) return 1.0f;
	uint32_t const key = (uint32_t(cc.ITType) << 8) | uint32_t(cc.SubTile);
	auto it = wet_cache.find(key);
	if (it != wet_cache.end()) return it->second;

	float share = 1.0f;
	IsometricTileTypeClass const * const tile = IsometricTileTypes[cc.ITType];
	IsoTileSet const * const set = (tile != nullptr) ? static_cast<IsoTileSet const *>(tile->ObjectTypeClass::Get_Image_Data()) : nullptr;
	IsoTileRecord const * const record = (set != nullptr && cc.SubTile < set->Tile_Count()) ? set->Fetch_Record_Pointer(cc.SubTile) : nullptr;
	if (record != nullptr) {
		bool const extra = record->IsHasExtraData != 0;
		int const w = extra ? record->ExtraWidth : 48;
		int const h = extra ? record->ExtraHeight : 24;
		if (w > 0 && h > 0 && w <= 256 && h <= 256) {
			std::vector<uint8_t> rg(size_t(w) * size_t(h) * 2u, 0u);
			uint8_t const * base = reinterpret_cast<uint8_t const *>(record);
			if (extra) {
				GpuTerrain_Unpack_Extra_Index_Z(base + record->ExtraOffset, nullptr, w, h, rg.data());
			} else {
				GpuTerrain_Unpack_Diamond_Index_Z(reinterpret_cast<uint8_t const *>(record + 1), nullptr, rg.data());
			}
			float score[256];
			score[0] = 0.0f;
			for (int p = 1; p < 256; ++p) {
				float const r = float(IsoTilePalette[p].Get_Red()) / 255.0f;
				float const g = float(IsoTilePalette[p].Get_Green()) / 255.0f;
				float const b = float(IsoTilePalette[p].Get_Blue()) / 255.0f;
				float const aw = WaterShore::Art_Water(r, g, b, snow);
				float const foam = ((r + g + b) > 1.75f && std::fabs(r - g) < 0.16f && b >= r - 0.05f) ? 0.90f : 0.0f;
				score[p] = std::max(aw, foam);
			}
			double sum = 0.0;
			int n = 0;
			for (int k = 0; k < w * h; ++k) {
				uint8_t const pidx = rg[size_t(k) * 2u];
				if (pidx > 0u) {
					sum += double(score[pidx]);
					++n;
				}
			}
			share = (n > 0) ? float(sum / double(n)) : 0.0f;
		}
	}
	wet_cache.emplace(key, share);
	return share;
}


static uint32_t Water_Compute_Row_Sig(int y, int n)
{
	uint32_t h = 2166136261u;
	for (int x = 0; x < n; ++x) {
		Cell const c(x, y);
		uint32_t v = 0u;
		if (x < MAP_CELL_W && y < MAP_CELL_H && Map.Is_Valid(c)) {
			CellClass const & cc = Map[c];
			bool const is_w = GpuTerrain_Cell_Is_Water(cc);
			bool const is_f = Water_Is_Fall_Tile(cc);
			bool const is_d = is_f && GpuTerrain_Fall_Is_Dammed(x, y);
			bool const is_s = Water_Is_WSlope_Tile(cc);
			bool const is_p = Water_Is_Pier_Tile(cc);
			v = 1u
				| (is_w ? 2u : 0u)
				| (is_f ? 4u : 0u)
				| (is_d ? 8u : 0u)
				| (is_s ? 16u : 0u)
				| (is_p ? 32u : 0u)
				| (uint32_t(uint8_t(cc.Height)) << 8);
		}
		h = (h ^ v) * 16777619u;
	}
	return h;
}


void Clear_Water()
{
	Water = {};
	WaterCascades.clear();
	WaterFeet.clear();
	WaterRimChains.clear();
	WaterBrinkCache.clear();
	WaterBrinkDepthCache.clear();
	WaterBrinkSide = 0;
	for (auto & imp : WaterImpacts) imp = {};
	WaterImpSeq = 1u;
	LastWaterSec = -1.0;
	WaterMapTheater = -1;
	WaterMapSide = 0;
	WaterMapLastFrame = -9999;
	WaterMapScanRow = 0;
	WaterRowSig.clear();
	WaterMapDirty = true;
	PrevWaterSimOriginX = 0;
	PrevWaterSimOriginY = 0;
	PrevFineDepthOriginX = -99999;
	PrevFineDepthOriginY = -99999;
	PrevFineDepthHydroVersion = 0;
	WaterSimInitialized = false;
	LastWaterSimSec = -1.0;
}


WaterFrame & Get_Water_Frame()
{
	return Water;
}


std::vector<WaterVert> & Water_Fall_Verts()
{
	return Water.FallVerts;
}


std::vector<WaterVert> & Water_Spray_Verts()
{
	return Water.SprayVerts;
}


static void Populate_Water_Impact_From_Profile(WaterImpact & slot, WaterPhysics::SplashProfile const & prof,
	WaterImpactRegime regime, float strength, float depth_cells, float skew_cx, float skew_cy, float footprint_override_lep)
{
	slot.MaxAge = prof.LifeSec;
	slot.Radius = prof.CrownRMaxLep;
	slot.Strength = strength;
	slot.FootprintLep = (std::isfinite(footprint_override_lep) && footprint_override_lep > 1.0f)
		? std::clamp(footprint_override_lep, 6.0f, 120.0f) : prof.CrownR0Lep;
	slot.SkewCellX = skew_cx;
	slot.SkewCellY = skew_cy;
	slot.DepthCells = depth_cells;
	slot.WaveSpeedLepS = prof.WaveLeadSpeed;
	slot.TCollapse = prof.CollapseDelaySec;
	slot.CrownDur = prof.CrownDurSec;
	slot.CrownMaxH = prof.CrownHeightLep;
	slot.JetDur = prof.JetDurSec;
	slot.JetMaxH = prof.JetHeightLep;
	slot.JetRadius = prof.JetRadiusLep;
	slot.BubbleStart = prof.BubbleStartSec;
	slot.BubbleDur = prof.BubbleDurSec;
	slot.BubbleRadius = prof.BubbleRadiusLep;
	slot.FlareRad = prof.FlareRad;
	slot.AxisTiltRad = prof.AxisTiltRad;
	slot.AzSkew = prof.AzSkew;
	slot.SiltK = prof.MudFraction;
	slot.CuspCount = prof.CuspCount;
	slot.Regime = regime;
}


static float Water_Impact_Salience(WaterImpact const & imp)
{
	if (imp.MaxAge <= 0.0f || imp.Age >= imp.MaxAge) return 0.0f;
	float const rw = (imp.Regime == WATER_IMP_HEAVY) ? 1.85f
		: ((imp.Regime == WATER_IMP_BLUFF) ? 1.45f
		: ((imp.Regime == WATER_IMP_SMALL_ARMS) ? 0.40f : 1.15f));
	// Protect active vertical plumes (crown / Worthington spire / geyser) against eviction by late waves or bullets.
	float const active_plume_end = std::max(imp.CrownDur, imp.TCollapse + imp.JetDur);
	float const plume_boost = (imp.Age < active_plume_end && imp.Regime != WATER_IMP_SMALL_ARMS) ? 2.25f : 1.0f;
	return rw * plume_boost * imp.Strength * std::clamp(1.0f - imp.Age / imp.MaxAge, 0.0f, 1.0f);
}


void Record_Water_Impact_Ex(WaterImpactDesc const & desc)
{
	if (!WaterSim) return;
	if (!std::isfinite(desc.WX) || !std::isfinite(desc.WY)) return;

	float const wx = desc.WX;
	float const wy = desc.WY;
	float const strength = std::isfinite(desc.Strength) ? std::clamp(desc.Strength, 0.15f, 2.2f) : 0.7f;
	Cell const ic(int(wx) / CELL_LEPTON, int(wy) / CELL_LEPTON);
	float const cell_z = (ic.X >= 0 && ic.Y >= 0 && ic.X < MAP_CELL_W && ic.Y < MAP_CELL_H && Map.In_Radar(ic))
		? float(Map[ic].Height * LEVEL_LEPTON_H) : 0.0f;
	float const wz = cell_z;

	// Query 4x fine water depth (fallback to coarse HydroRGBA, then 1.0 cell).
	float depth_cells = 1.0f;
	float const raw_d = GpuTerrain_Water_Depth_At(int(wx), int(wy));
	if (raw_d >= 0.0f) {
		depth_cells = std::clamp(raw_d, 0.02f, 4.0f);
	} else if (ic.X >= 0 && ic.Y >= 0 && ic.X < MAP_CELL_W && ic.Y < MAP_CELL_H && Water.HydroSide > 0) {
		size_t const hi = (size_t(ic.X) + size_t(ic.Y) * size_t(Water.HydroSide)) * 4u;
		if (hi + 2u < Water.HydroRGBA.size()) {
			depth_cells = std::clamp(float(Water.HydroRGBA[hi + 2u]) * (4.0f / 255.0f), 0.02f, 4.0f);
		}
	}

	float const vx = (desc.HasVelocity && std::isfinite(desc.VelX)) ? desc.VelX : 0.0f;
	float const vy = (desc.HasVelocity && std::isfinite(desc.VelY)) ? desc.VelY : 0.0f;
	float const vz = (desc.HasVelocity && std::isfinite(desc.VelZ)) ? std::min(desc.VelZ, -1.0f) : -420.0f;
	float dir_x = 0.0f, dir_y = 0.0f, beta = 0.0f;
	WaterPhysics::Impact_Obliquity(vx, vy, vz, dir_x, dir_y, beta);
	float const skew_cx = dir_x * beta;
	float const skew_cy = dir_y * beta;
	float const fp_in = (std::isfinite(desc.FootprintLep) && desc.FootprintLep > 1.0f) ? desc.FootprintLep : 0.0f;
	WaterPhysics::SplashProfile const prof = WaterPhysics::Build_Splash_Profile(
		desc.Regime, strength, depth_cells, vx, vy, vz, fp_in);

	// 1) Exact SourceKey dedup: prevent multi-frame AnimClass / Water_Splash callers from respawning.
	if (desc.SourceKey != 0u) {
		for (int i = 0; i < WaterPhysics::MAX_WATER_IMPACTS; ++i) {
			WaterImpact & slot = WaterImpacts[i];
			if (slot.MaxAge <= 0.0f || slot.SourceKey != desc.SourceKey) continue;
			// Allow late velocity enrichment once if the slot had no velocity yet.
			if (desc.HasVelocity && (slot.SkewCellX == 0.0f && slot.SkewCellY == 0.0f) && beta > 0.02f) {
				WaterPhysics::SplashProfile const enriched = WaterPhysics::Build_Splash_Profile(
					slot.Regime, slot.Strength, slot.DepthCells, vx, vy, vz, slot.FootprintLep);
				Populate_Water_Impact_From_Profile(slot, enriched, slot.Regime, slot.Strength,
					slot.DepthCells, skew_cx, skew_cy, slot.FootprintLep);
			}
			return;
		}
	}

	// 2) Spatial-temporal AllowMerge dedup: merges same-tick CombatFX + SplashList into 1 coherent splash.
	//    NEVER merge WATER_IMP_HEAVY into an older slot (>0.06s) so prior rockets/bullets cannot throttle 155mm artillery!
	if (desc.AllowMerge) {
		float const max_merge_age = (desc.Regime == WATER_IMP_HEAVY) ? 0.06f : 0.08f;
		int merge_idx = -1;
		float best_d2 = 1.0e20f;
		for (int i = 0; i < WaterPhysics::MAX_WATER_IMPACTS; ++i) {
			WaterImpact const & slot = WaterImpacts[i];
			if (slot.MaxAge <= 0.0f || slot.Age >= max_merge_age) continue;
			if (desc.SourceKey != 0u && slot.SourceKey != 0u && slot.SourceKey != desc.SourceKey) continue;
			float const mr = std::max(64.0f, 0.75f * (slot.FootprintLep + prof.CrownR0Lep));
			float const dx = slot.WX - wx;
			float const dy = slot.WY - wy;
			float const d2 = dx * dx + dy * dy;
			if (d2 <= mr * mr && d2 < best_d2) {
				best_d2 = d2;
				merge_idx = i;
			}
		}
		if (merge_idx >= 0) {
			WaterImpact & slot = WaterImpacts[merge_idx];
			if (slot.SourceKey == 0u && desc.SourceKey != 0u) {
				slot.SourceKey = desc.SourceKey;
			}
			bool const slot_has_vel = (slot.SkewCellX != 0.0f || slot.SkewCellY != 0.0f);
			bool const adopt_vel = desc.HasVelocity && (!slot_has_vel || beta > std::hypot(slot.SkewCellX, slot.SkewCellY));
			WaterImpactRegime merged_regime = slot.Regime;
			// Preserve exact Channel A SmallArms regime against undirected SplashList fallback merges.
			if (desc.Regime == WATER_IMP_HEAVY) {
				merged_regime = WATER_IMP_HEAVY;
			} else if (desc.Regime == WATER_IMP_BLUFF && slot.Regime != WATER_IMP_HEAVY) {
				merged_regime = WATER_IMP_BLUFF;
			} else if (adopt_vel && slot.Regime != WATER_IMP_HEAVY && slot.Regime != WATER_IMP_BLUFF) {
				merged_regime = desc.Regime;
			} else if (strength > slot.Strength * 1.25f && desc.HasVelocity && slot.Regime == WATER_IMP_SMALL_ARMS) {
				merged_regime = desc.Regime;
			}
			bool const upgraded = (merged_regime != slot.Regime) || (strength > slot.Strength * 1.25f);
			if (upgraded) {
				// Reset age when upgraded to a stronger/higher regime so full crown -> geyser lifecycle plays out!
				slot.Age = 0.0f;
				slot.WX = wx;
				slot.WY = wy;
				slot.WZ = wz;
				slot.DepthCells = depth_cells;
			}
			float const merged_str = std::max(slot.Strength, strength);
			float const merged_fp = std::max(slot.FootprintLep, fp_in);
			float const use_scx = adopt_vel ? skew_cx : slot.SkewCellX;
			float const use_scy = adopt_vel ? skew_cy : slot.SkewCellY;
			float const use_beta = std::clamp(std::hypot(use_scx, use_scy), 0.0f, 0.94f);
			float const use_vx = (use_beta > 1.0e-3f) ? (use_scx * 420.0f / std::max(std::sqrt(std::max(1.0f - use_beta * use_beta, 0.01f)), 0.1f)) : 0.0f;
			float const use_vy = (use_beta > 1.0e-3f) ? (use_scy * 420.0f / std::max(std::sqrt(std::max(1.0f - use_beta * use_beta, 0.01f)), 0.1f)) : 0.0f;
			WaterPhysics::SplashProfile const mprof = WaterPhysics::Build_Splash_Profile(
				merged_regime, merged_str, slot.DepthCells, use_vx, use_vy, -420.0f, merged_fp);
			Populate_Water_Impact_From_Profile(slot, mprof, merged_regime, merged_str,
				slot.DepthCells, use_scx, use_scy, merged_fp);
			return;
		}
	}

	// 3) Choose free slot or evict lowest salience active slot.
	int dst_idx = -1;
	float worst_sal = 1.0e20f;
	for (int i = 0; i < WaterPhysics::MAX_WATER_IMPACTS; ++i) {
		if (WaterImpacts[i].MaxAge <= 0.0f) {
			dst_idx = i;
			break;
		}
		float const sal = Water_Impact_Salience(WaterImpacts[i]);
		if (sal < worst_sal) {
			worst_sal = sal;
			dst_idx = i;
		}
	}
	if (dst_idx < 0) dst_idx = 0;

	WaterImpact & slot = WaterImpacts[dst_idx];
	slot = {};
	slot.SourceKey = desc.SourceKey;
	slot.Seed = Water_Hash32((WaterImpSeq++) * 2654435761u
		^ uint32_t(int(wx) * 73856093) ^ uint32_t(int(wy) * 19349663));
	slot.WX = wx;
	slot.WY = wy;
	slot.WZ = wz;
	float const init_age = std::isfinite(desc.InitialAgeSec) ? std::max(desc.InitialAgeSec, 0.0f) : 0.0f;
	slot.Age = std::clamp(init_age, 0.0f, prof.LifeSec * 0.85f);
	Populate_Water_Impact_From_Profile(slot, prof, desc.Regime, strength, depth_cells, skew_cx, skew_cy, fp_in);
}


void Record_Water_Impact(Coord const & where, int strength)
{
	if (!WaterSim || strength <= 0) return;
	WaterImpactDesc desc{};
	desc.WX = float(where.X);
	desc.WY = float(where.Y);
	desc.WZ = float(where.Z);
	desc.Regime = WaterPhysics::Classify_Impact_Regime(strength, false, strength >= 70, 0.0f);
	if (desc.Regime == WATER_IMP_SMALL_ARMS) {
		desc.Strength = std::clamp(0.42f + float(strength) * 0.025f, 0.35f, 1.15f);
	} else if (desc.Regime == WATER_IMP_HEAVY) {
		desc.Strength = std::clamp(0.95f + float(strength - 90) * 0.009f, 0.90f, 2.0f);
	} else {
		desc.Strength = std::clamp(0.45f + float(strength) * 0.009f, 0.40f, 1.45f);
	}
	desc.AllowMerge = true;
	Record_Water_Impact_Ex(desc);
}


bool Has_Recent_Water_Impact(Coord const & where, float radius_lep, float max_age_s)
{
	if (!WaterSim || radius_lep <= 0.0f || max_age_s <= 0.0f) return false;
	float const wx = float(where.X);
	float const wy = float(where.Y);
	float const r2 = radius_lep * radius_lep;
	for (int i = 0; i < WaterPhysics::MAX_WATER_IMPACTS; ++i) {
		WaterImpact const & imp = WaterImpacts[i];
		if (imp.MaxAge <= 0.0f || imp.Age > max_age_s) continue;
		float const dx = imp.WX - wx;
		float const dy = imp.WY - wy;
		if (dx * dx + dy * dy <= r2) return true;
	}
	return false;
}


static void Build_Water_Map_Features()
{
	int const n = GpuField::Side;
	if (n <= 0 || n > 1024) return;
	int const theater = (Scen != nullptr) ? int(Scen->Theater) : int(THEATER_TEMPERATE);
	int const now_frame = int(Frame);

	if (!WaterMapDirty && WaterMapTheater == theater && WaterMapSide == n
		&& now_frame >= WaterMapLastFrame && (now_frame - WaterMapLastFrame) <= 120
		&& int(WaterRowSig.size()) == n) {
		for (int step = 0; step < 32; ++step) {
			int const y = (WaterMapScanRow + step) % n;
			if (Water_Compute_Row_Sig(y, n) != WaterRowSig[size_t(y)]) {
				WaterMapDirty = true;
				break;
			}
		}
		WaterMapScanRow = (WaterMapScanRow + 32) % n;
		if (!WaterMapDirty) return;
	}

	size_t const count = size_t(n) * size_t(n);
	std::vector<uint8_t> on_map(count, 0u);
	std::vector<uint8_t> is_water(count, 0u);
	std::vector<uint8_t> is_fall(count, 0u);
	std::vector<uint8_t> is_active_fall(count, 0u);
	std::vector<uint8_t> is_wslope(count, 0u);
	std::vector<uint8_t> is_cliff(count, 0u);
	std::vector<uint8_t> is_rock(count, 0u);
	std::vector<uint8_t> is_pier(count, 0u);
	std::vector<uint8_t> is_beach(count, 0u);
	std::vector<int8_t> height(count, 0);
	std::vector<int8_t> rock_cache;
	WaterRowSig.assign(size_t(n), 0u);

	// Pass 1: Read map cells (100% read-only) and cache row signatures.
	for (int y = 0; y < n; ++y) {
		uint32_t h = 2166136261u;
		for (int x = 0; x < n; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			Cell const c(x, y);
			uint32_t v = 0u;
			if (x < MAP_CELL_W && y < MAP_CELL_H && Map.Is_Valid(c)) {
				CellClass const & cc = Map[c];
				bool const w = GpuTerrain_Cell_Is_Water(cc);
				bool const f = Water_Is_Fall_Tile(cc);
				bool const d = f && GpuTerrain_Fall_Is_Dammed(x, y);
				bool const s = Water_Is_WSlope_Tile(cc);
				bool const p = Water_Is_Pier_Tile(cc);
				bool const wc = Water_Tile_In(cc, IsometricTileTypeClass::WaterCliffs, WATER_CLIFFS_COUNT);
				on_map[i] = 1u;
				is_water[i] = w ? 1u : 0u;
				is_fall[i] = f ? 1u : 0u;
				is_active_fall[i] = (f && !d) ? 1u : 0u;
				is_wslope[i] = s ? 1u : 0u;
				is_cliff[i] = wc ? 1u : 0u;
				is_pier[i] = p ? 1u : 0u;
				is_beach[i] = (cc.Land_Type() == LAND_BEACH) ? 1u : 0u;
				height[i] = int8_t(cc.Height);
				if (w && Water_Tile_Has_Rock_Subtile(cc, rock_cache)) {
					is_rock[i] = 1u;
				}
				v = 1u
					| (w ? 2u : 0u)
					| (f ? 4u : 0u)
					| (d ? 8u : 0u)
					| (s ? 16u : 0u)
					| (p ? 32u : 0u)
					| (uint32_t(uint8_t(cc.Height)) << 8);
			}
			h = (h ^ v) * 16777619u;
		}
		WaterRowSig[size_t(y)] = h;
	}

	// Track cliff-adjacent water separately so open canyon channels keep their true bathymetric depth.
	std::vector<uint8_t> is_cliff_edge(count, 0u);
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			if (!is_water[i] || is_rock[i]) continue;
			for (int dy = -1; dy <= 1 && !is_cliff_edge[i]; ++dy) {
				int const ny = y + dy;
				if (ny < 0 || ny >= n) continue;
				for (int dx = -1; dx <= 1; ++dx) {
					int const nx = x + dx;
					if (nx < 0 || nx >= n) continue;
					if (is_cliff[size_t(nx) + size_t(ny) * size_t(n)]) {
						is_cliff_edge[i] = 1u;
						break;
					}
				}
			}
		}
	}

	// Compute highest active waterfall height in a 5x5 neighborhood around each fall cell.
	std::vector<int8_t> fall_top(height);
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			if (!is_active_fall[i]) continue;
			int const y0 = std::max(0, y - 2);
			int const y1 = std::min(n - 1, y + 2);
			int const x0 = std::max(0, x - 2);
			int const x1 = std::min(n - 1, x + 2);
			for (int ny = y0; ny <= y1; ++ny) {
				for (int nx = x0; nx <= x1; ++nx) {
					size_t const j = size_t(nx) + size_t(ny) * size_t(n);
					if (is_active_fall[j]) {
						fall_top[i] = std::max(fall_top[i], height[j]);
					}
				}
			}
		}
	}

	// Pass 2: Extract WaterBody::Fall list and run WaterBody::Analyse.
	std::vector<size_t> foot_seeds;
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			if (!is_water[i]) continue;
			bool foot = false;
			int const y0 = std::max(0, y - 2);
			int const y1 = std::min(n - 1, y + 2);
			int const x0 = std::max(0, x - 2);
			int const x1 = std::min(n - 1, x + 2);
			for (int ny = y0; ny <= y1 && !foot; ++ny) {
				for (int nx = x0; nx <= x1; ++nx) {
					size_t const j = size_t(nx) + size_t(ny) * size_t(n);
					if (is_active_fall[j] && fall_top[j] > height[i]) {
						foot = true;
						break;
					}
				}
			}
			if (foot) foot_seeds.push_back(i);
		}
	}

	std::vector<WaterBody::Fall> falls;
	std::vector<uint8_t> seed_used(foot_seeds.size(), 0u);
	for (size_t s = 0; s < foot_seeds.size(); ++s) {
		if (seed_used[s]) continue;
		int const sx = int(foot_seeds[s] % size_t(n));
		int const sy = int(foot_seeds[s] / size_t(n));
		int8_t const sh = height[foot_seeds[s]];
		float ax = 0.0f, ay = 0.0f, fax = 0.0f, fay = 0.0f;
		int m = 0, fm = 0, top = int(sh);
		for (size_t t = s; t < foot_seeds.size(); ++t) {
			if (seed_used[t]) continue;
			int const tx = int(foot_seeds[t] % size_t(n));
			int const ty = int(foot_seeds[t] / size_t(n));
			if (std::abs(tx - sx) <= 3 && std::abs(ty - sy) <= 3 && height[foot_seeds[t]] == sh) {
				seed_used[t] = 1u;
				ax += float(tx) + 0.5f;
				ay += float(ty) + 0.5f;
				++m;
				int const y0 = std::max(0, ty - 2);
				int const y1 = std::min(n - 1, ty + 2);
				int const x0 = std::max(0, tx - 2);
				int const x1 = std::min(n - 1, tx + 2);
				for (int ny = y0; ny <= y1; ++ny) {
					for (int nx = x0; nx <= x1; ++nx) {
						size_t const j = size_t(nx) + size_t(ny) * size_t(n);
						if (is_active_fall[j] && fall_top[j] > sh) {
							fax += float(nx) + 0.5f;
							fay += float(ny) + 0.5f;
							++fm;
							top = std::max(top, int(fall_top[j]));
						}
					}
				}
			}
		}
		if (m > 0) {
			WaterBody::Fall wf;
			wf.X = ax / float(m);
			wf.Y = ay / float(m);
			wf.Height = int(sh);
			wf.TopHeight = top;
			if (fm > 0) {
				float const dx = wf.X - fax / float(fm);
				float const dy = wf.Y - fay / float(fm);
				float const len = std::hypot(dx, dy);
				if (len > 0.25f) {
					wf.DirX = dx / len;
					wf.DirY = dy / len;
					wf.LipX = fax / float(fm) - wf.DirX * 1.5f;
					wf.LipY = fay / float(fm) - wf.DirY * 1.5f;
					wf.HasLip = true;
				}
			}
			falls.push_back(wf);
		}
	}

	WaterBody::Analysis bodies;
	WaterBody::Analyse(n, is_water.data(), height.data(), falls, bodies, on_map.data());

	// Pass 3: Extract Chaikin-smoothed curved WaterRimChains per (TopH, FootH) tier with local normals & dry-flank rejection.
	WaterCascades.clear();
	WaterFeet.clear();
	WaterRimChains.clear();
	struct CascadeCand {
		WaterCascade Cascade;
		WaterFootRef Foot;
		float Rank;
	};
	std::vector<CascadeCand> cands;
	std::vector<uint8_t> visited(count, 0u);
	std::vector<size_t> stack;
	std::unordered_map<uint32_t, float> wet_cache;
	bool const is_snow = (theater == int(THEATER_SNOW));
	float const cell_lep = float(CELL_LEPTON);
	auto smoothstep_f = [](float e0, float e1, float x) -> float {
		float const t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	};

	for (size_t i0 = 0; i0 < count; ++i0) {
		if (!is_active_fall[i0] || visited[i0]) continue;
		std::vector<size_t> cluster;
		visited[i0] = 1u;
		stack.push_back(i0);
		int min_x = n, min_y = n, max_x = 0, max_y = 0;
		int top_h = int(height[i0]);
		int foot_h = int(height[i0]);
		while (!stack.empty()) {
			size_t const cur = stack.back();
			stack.pop_back();
			cluster.push_back(cur);
			int const cx = int(cur % size_t(n));
			int const cy = int(cur / size_t(n));
			min_x = std::min(min_x, cx);
			min_y = std::min(min_y, cy);
			max_x = std::max(max_x, cx);
			max_y = std::max(max_y, cy);
			top_h = std::max(top_h, int(height[cur]));
			foot_h = std::min(foot_h, int(height[cur]));
			for (int dy = -1; dy <= 1; ++dy) {
				int const ny = cy + dy;
				if (ny < 0 || ny >= n) continue;
				for (int dx = -1; dx <= 1; ++dx) {
					int const nx = cx + dx;
					if (nx < 0 || nx >= n || (dx == 0 && dy == 0)) continue;
					size_t const nb = size_t(nx) + size_t(ny) * size_t(n);
					if (is_active_fall[nb] && !visited[nb]) {
						visited[nb] = 1u;
						stack.push_back(nb);
					}
				}
			}
		}

		float sum_cx = 0.0f, sum_cy = 0.0f;
		float sum_ux = 0.0f, sum_uy = 0.0f;
		int cnt_u = 0;
		float sum_lx = 0.0f, sum_ly = 0.0f;
		int cnt_l = 0;
		int const by0 = std::max(0, min_y - 2);
		int const by1 = std::min(n - 1, max_y + 2);
		int const bx0 = std::max(0, min_x - 2);
		int const bx1 = std::min(n - 1, max_x + 2);
		for (int ny = by0; ny <= by1; ++ny) {
			for (int nx = bx0; nx <= bx1; ++nx) {
				size_t const j = size_t(nx) + size_t(ny) * size_t(n);
				if (is_water[j]) {
					if (int(height[j]) < foot_h) foot_h = int(height[j]);
					if (int(height[j]) > top_h) top_h = int(height[j]);
				}
			}
		}
		for (size_t cur : cluster) {
			float const fx = float(cur % size_t(n)) + 0.5f;
			float const fy = float(cur / size_t(n)) + 0.5f;
			sum_cx += fx;
			sum_cy += fy;
			if (int(height[cur]) >= top_h) {
				sum_ux += fx;
				sum_uy += fy;
				++cnt_u;
			}
		}
		for (int ny = by0; ny <= by1; ++ny) {
			for (int nx = bx0; nx <= bx1; ++nx) {
				size_t const j = size_t(nx) + size_t(ny) * size_t(n);
				if (is_water[j] && int(height[j]) <= foot_h) {
					sum_lx += float(nx) + 0.5f;
					sum_ly += float(ny) + 0.5f;
					++cnt_l;
				}
			}
		}
		float const mid_x = sum_cx / float(cluster.size());
		float const mid_y = sum_cy / float(cluster.size());
		float dir_x = 0.0f, dir_y = 0.0f;
		if (cnt_u > 0 && cnt_l > 0) {
			dir_x = (sum_lx / float(cnt_l)) - (sum_ux / float(cnt_u));
			dir_y = (sum_ly / float(cnt_l)) - (sum_uy / float(cnt_u));
		} else if (cnt_l > 0) {
			dir_x = (sum_lx / float(cnt_l)) - mid_x;
			dir_y = (sum_ly / float(cnt_l)) - mid_y;
		} else if (cnt_u > 0) {
			dir_x = mid_x - (sum_ux / float(cnt_u));
			dir_y = mid_y - (sum_uy / float(cnt_u));
		}
		float dir_len = std::hypot(dir_x, dir_y);
		if (dir_len < 0.20f) {
			dir_x = 0.70710678f;
			dir_y = 0.70710678f;
		} else {
			dir_x /= dir_len;
			dir_y /= dir_len;
		}

		float const perp_x = -dir_y;
		float const perp_y = dir_x;
		float min_t = 1.0e9f, max_t = -1.0e9f;
		float min_a = 1.0e9f, max_a = -1.0e9f;
		for (size_t cur : cluster) {
			float const dx = float(cur % size_t(n)) + 0.5f - mid_x;
			float const dy = float(cur / size_t(n)) + 0.5f - mid_y;
			float const t = dx * perp_x + dy * perp_y;
			float const a = dx * dir_x + dy * dir_y;
			min_t = std::min(min_t, t);
			max_t = std::max(max_t, t);
			min_a = std::min(min_a, a);
			max_a = std::max(max_a, a);
		}
		float const mid_t = 0.5f * (min_t + max_t);
		float const half_w = std::max(0.55f, 0.5f * (max_t - min_t) + 0.45f);
		float const lip_a = min_a - 0.15f;
		float foot_a = max_a + 0.30f;
		if (cnt_l > 0) {
			float const l_a = ((sum_lx / float(cnt_l)) - mid_x) * dir_x + ((sum_ly / float(cnt_l)) - mid_y) * dir_y;
			if (l_a > lip_a + 0.4f) {
				foot_a = std::clamp(l_a, max_a, max_a + 1.0f);
			}
		}

		float const foot_z = float(foot_h) * float(LEVEL_LEPTON_H);
		float const top_z = std::max(float(top_h) * float(LEVEL_LEPTON_H), foot_z + float(LEVEL_LEPTON_H));
		float const lc_x = mid_x + dir_x * lip_a + perp_x * mid_t;
		float const lc_y = mid_y + dir_y * lip_a + perp_y * mid_t;
		float const fc_x = mid_x + dir_x * foot_a + perp_x * mid_t;
		float const fc_y = mid_y + dir_y * foot_a + perp_y * mid_t;

		uint32_t seed = 2166136261u;
		seed = (seed ^ uint32_t(min_x)) * 16777619u;
		seed = (seed ^ uint32_t(min_y)) * 16777619u;
		seed = (seed ^ uint32_t(max_x)) * 16777619u;
		seed = (seed ^ uint32_t(max_y)) * 16777619u;
		seed = (seed ^ uint32_t(top_h)) * 16777619u;
		seed = (seed ^ uint32_t(foot_h)) * 16777619u;
		seed = (seed ^ uint32_t(theater)) * 16777619u;
		seed = Water_Hash32(seed);

		WaterCascade wc{};
		wc.LipX0 = (lc_x - perp_x * half_w) * cell_lep;
		wc.LipY0 = (lc_y - perp_y * half_w) * cell_lep;
		wc.LipX1 = (lc_x + perp_x * half_w) * cell_lep;
		wc.LipY1 = (lc_y + perp_y * half_w) * cell_lep;
		wc.FootX0 = (fc_x - perp_x * half_w) * cell_lep;
		wc.FootY0 = (fc_y - perp_y * half_w) * cell_lep;
		wc.FootX1 = (fc_x + perp_x * half_w) * cell_lep;
		wc.FootY1 = (fc_y + perp_y * half_w) * cell_lep;
		wc.TopZ = top_z;
		wc.FootZ = foot_z;
		wc.DirX = dir_x;
		wc.DirY = dir_y;
		wc.WidthCells = half_w * 2.0f;
		wc.Seed = seed;
		wc.IsSnow = is_snow;

		WaterFootRef wf{};
		wf.X0 = fc_x - perp_x * half_w;
		wf.Y0 = fc_y - perp_y * half_w;
		wf.X1 = fc_x + perp_x * half_w;
		wf.Y1 = fc_y + perp_y * half_w;
		wf.DirX = dir_x;
		wf.DirY = dir_y;
		wf.HalfW = half_w;
		wf.FootH = foot_h;
		wf.TopH = top_h;
		WaterFeet.push_back(wf);
		cands.push_back(CascadeCand{ wc, wf, wc.WidthCells * (wc.TopZ - wc.FootZ) });

		// Extract wet rim nodes with local directions (supports both W-A/W-B multi-row and W-C/W-D compact falls).
		struct RawRim {
			int CX, CY, TopH, FootH;
			float LipX, LipY, DirX, DirY, ThrowLep;
			bool HasUp;
		};
		std::vector<RawRim> raw_rims;
		auto gather_rims = [&](bool filter_wet) {
			raw_rims.clear();
			for (size_t cur : cluster) {
				int const cx = int(cur % size_t(n));
				int const cy = int(cur / size_t(n));
				if (filter_wet && cx >= 0 && cy >= 0 && cx < MAP_CELL_W && cy < MAP_CELL_H && Map.Is_Valid(Cell(cx, cy))) {
					int nb_falls = 0;
					for (int fdy = -1; fdy <= 1; ++fdy) {
						int const fny = cy + fdy;
						if (fny < 0 || fny >= n) continue;
						for (int fdx = -1; fdx <= 1; ++fdx) {
							int const fnx = cx + fdx;
							if (fnx < 0 || fnx >= n || (fdx == 0 && fdy == 0)) continue;
							if (is_active_fall[size_t(fnx) + size_t(fny) * size_t(n)]) ++nb_falls;
						}
					}
					if (nb_falls <= 1 && Water_Fall_Wet_Share(Map[Cell(cx, cy)], is_snow, wet_cache) < 0.08f) continue;
				}
				float ux = 0.0f, uy = 0.0f; int cu = 0; int local_top = std::max(int(height[cur]), int(fall_top[cur]));
				float lx = 0.0f, ly = 0.0f; int cl = 0; int local_foot = foot_h;
				bool touches_low = false;
				for (int dy = -2; dy <= 2; ++dy) {
					int const ny = cy + dy;
					if (ny < 0 || ny >= n) continue;
					for (int dx = -2; dx <= 2; ++dx) {
						int const nx = cx + dx;
						if (nx < 0 || nx >= n) continue;
						size_t const nb = size_t(nx) + size_t(ny) * size_t(n);
						if (!is_water[nb]) continue;
						if (std::abs(dx) <= 1 && std::abs(dy) <= 1 && int(height[nb]) >= int(height[cur])) {
							ux += float(nx) + 0.5f; uy += float(ny) + 0.5f; ++cu;
							local_top = std::max(local_top, int(height[nb]));
						}
						if (int(height[nb]) < int(height[cur]) || (fall_top[cur] == height[cur] && int(height[nb]) <= int(height[cur]))) {
							if (int(height[nb]) < int(height[cur])) {
								touches_low = true;
								local_foot = (cl == 0) ? int(height[nb]) : std::min(local_foot, int(height[nb]));
								lx += float(nx) + 0.5f; ly += float(ny) + 0.5f; ++cl;
							}
						}
					}
				}
				if (cu == 0 && !touches_low && int(height[cur]) < top_h) continue;
				float ndx = dir_x, ndy = dir_y;
				if (cu > 0 && cl > 0) {
					float const tx = (lx / float(cl)) - (ux / float(cu));
					float const ty = (ly / float(cl)) - (uy / float(cu));
					float const tl = std::hypot(tx, ty);
					if (tl > 0.25f) { ndx = tx / tl; ndy = ty / tl; }
				} else if (cl > 0) {
					float const tx = (lx / float(cl)) - (float(cx) + 0.5f);
					float const ty = (ly / float(cl)) - (float(cy) + 0.5f);
					float const tl = std::hypot(tx, ty);
					if (tl > 0.25f) { ndx = tx / tl; ndy = ty / tl; }
				}
				float lip_cx = float(cx) + 0.5f;
				float lip_cy = float(cy) + 0.5f;
				if (cu > 0) {
					// Anchor continuously right between the adjacent upper water cell and the fall cell.
					lip_cx = 0.55f * (float(cx) + 0.5f) + 0.45f * (ux / float(cu));
					lip_cy = 0.55f * (float(cy) + 0.5f) + 0.45f * (uy / float(cu));
				}
				if (local_top <= local_foot) local_top = std::max(top_h, local_foot + 1);
				// Measure local horizontal throw distance to nearest lower water cell along (ndx, ndy).
				float throw_lep = 185.0f;
				for (int step = 1; step <= 6; ++step) {
					float const probe = 0.35f + float(step) * 0.22f;
					int const px = int(std::floor(lip_cx + ndx * probe));
					int const py = int(std::floor(lip_cy + ndy * probe));
					if (px >= 0 && py >= 0 && px < n && py < n) {
						size_t const pj = size_t(px) + size_t(py) * size_t(n);
						if (is_water[pj] && int(height[pj]) <= local_foot) {
							throw_lep = std::clamp(probe * cell_lep, 135.0f, 340.0f);
							break;
						}
					}
				}
				raw_rims.push_back(RawRim{ cx, cy, local_top, local_foot, lip_cx * cell_lep, lip_cy * cell_lep, ndx, ndy, throw_lep, cu > 0 });
			}
		};
		gather_rims(true);
		if (raw_rims.empty()) gather_rims(false);

		// Two passes of neighbor normal smoothing for curved/L-shaped rims.
		for (int pass = 0; pass < 2; ++pass) {
			std::vector<std::pair<float, float>> next_d(raw_rims.size());
			for (size_t a = 0; a < raw_rims.size(); ++a) {
				float sx = raw_rims[a].DirX * 2.0f, sy = raw_rims[a].DirY * 2.0f;
				for (size_t b = 0; b < raw_rims.size(); ++b) {
					if (a == b) continue;
					if (std::hypot(float(raw_rims[b].CX - raw_rims[a].CX), float(raw_rims[b].CY - raw_rims[a].CY)) <= 1.55f) {
						if (raw_rims[a].DirX * raw_rims[b].DirX + raw_rims[a].DirY * raw_rims[b].DirY > 0.15f) {
							sx += raw_rims[b].DirX;
							sy += raw_rims[b].DirY;
						}
					}
				}
				float const sl = std::hypot(sx, sy);
				next_d[a] = (sl > 1.0e-4f) ? std::make_pair(sx / sl, sy / sl) : std::make_pair(raw_rims[a].DirX, raw_rims[a].DirY);
			}
			for (size_t a = 0; a < raw_rims.size(); ++a) {
				raw_rims[a].DirX = next_d[a].first;
				raw_rims[a].DirY = next_d[a].second;
			}
		}

		// Split into connected chains by exact (TopH, FootH) tier pair.
		std::vector<uint8_t> rim_used(raw_rims.size(), 0u);
		for (size_t r0 = 0; r0 < raw_rims.size(); ++r0) {
			if (rim_used[r0]) continue;
			std::vector<RawRim> grp;
			std::vector<size_t> q{ r0 };
			rim_used[r0] = 1u;
			while (!q.empty()) {
				size_t const idx = q.back();
				q.pop_back();
				grp.push_back(raw_rims[idx]);
				for (size_t j = 0; j < raw_rims.size(); ++j) {
					if (rim_used[j]) continue;
					if (std::abs(raw_rims[j].TopH - raw_rims[idx].TopH) > 1 || std::abs(raw_rims[j].FootH - raw_rims[idx].FootH) > 1) continue;
					if (std::hypot(float(raw_rims[j].CX - raw_rims[idx].CX), float(raw_rims[j].CY - raw_rims[idx].CY)) <= 1.65f) {
						rim_used[j] = 1u;
						q.push_back(j);
					}
				}
			}
			float adx = 0.0f, ady = 0.0f;
			for (auto const & rm : grp) { adx += rm.DirX; ady += rm.DirY; }
			float const alen = std::max(std::hypot(adx, ady), 1.0e-4f);
			adx /= alen; ady /= alen;
			float const tx_axis = -ady, ty_axis = adx;
			std::sort(grp.begin(), grp.end(), [tx_axis, ty_axis](RawRim const & a, RawRim const & b) {
				float const pa = a.LipX * tx_axis + a.LipY * ty_axis;
				float const pb = b.LipX * tx_axis + b.LipY * ty_axis;
				return pa < pb;
			});

			std::vector<WaterRimNode> nodes;
			float avg_top_z = 0.0f, avg_foot_z = 0.0f;
			for (auto const & rm : grp) {
				avg_top_z += float(rm.TopH) * float(LEVEL_LEPTON_H);
				avg_foot_z += float(rm.FootH) * float(LEVEL_LEPTON_H);
			}
			avg_top_z /= float(grp.size());
			avg_foot_z /= float(grp.size());
			float const drop_lep = std::max(avg_top_z - avg_foot_z, float(LEVEL_LEPTON_H));
			if (grp.size() == 1u) {
				RawRim const & rm = grp[0];
				float const ch_tz = float(rm.TopH) * float(LEVEL_LEPTON_H);
				float const ch_fz = float(rm.FootH) * float(LEVEL_LEPTON_H);
				float const px = -rm.DirY * 0.48f * cell_lep;
				float const py =  rm.DirX * 0.48f * cell_lep;
				nodes.push_back(WaterRimNode{ rm.LipX - px, rm.LipY - py, ch_tz, ch_fz, rm.DirX, rm.DirY, rm.ThrowLep, 0.0f, 0.0f, rm.HasUp });
				nodes.push_back(WaterRimNode{ rm.LipX,      rm.LipY,      ch_tz, ch_fz, rm.DirX, rm.DirY, rm.ThrowLep, 0.48f, 1.0f, rm.HasUp });
				nodes.push_back(WaterRimNode{ rm.LipX + px, rm.LipY + py, ch_tz, ch_fz, rm.DirX, rm.DirY, rm.ThrowLep, 0.96f, 0.0f, rm.HasUp });
			} else {
				nodes.reserve(grp.size());
				for (auto const & rm : grp) {
					float const n_tz = float(rm.TopH) * float(LEVEL_LEPTON_H);
					float const n_fz = float(rm.FootH) * float(LEVEL_LEPTON_H);
					nodes.push_back(WaterRimNode{ rm.LipX, rm.LipY, n_tz, n_fz, rm.DirX, rm.DirY, rm.ThrowLep, 0.0f, 1.0f, rm.HasUp });
				}
				// Extend outer endpoints slightly by 0.32 cell so sheet hugs cliff flanks cleanly.
				auto ext_end = [&](WaterRimNode & end_n, WaterRimNode const & adj_n) {
					float ex = end_n.LipX - adj_n.LipX;
					float ey = end_n.LipY - adj_n.LipY;
					float const el = std::hypot(ex, ey);
					if (el > 1.0f) {
						ex /= el; ey /= el;
						end_n.LipX += ex * 0.32f * cell_lep;
						end_n.LipY += ey * 0.32f * cell_lep;
					}
				};
				ext_end(nodes.front(), nodes[1]);
				ext_end(nodes.back(), nodes[nodes.size() - 2]);
				// 1 pass of Chaikin smoothing preserving endpoints for smooth curved rims & heights.
				if (nodes.size() >= 3u) {
					std::vector<WaterRimNode> sm;
					sm.reserve(nodes.size() * 2u);
					sm.push_back(nodes.front());
					for (size_t i = 0; i + 1 < nodes.size(); ++i) {
						WaterRimNode const & a = nodes[i];
						WaterRimNode const & b = nodes[i + 1];
						auto blend = [](WaterRimNode const & p, WaterRimNode const & q, float t) -> WaterRimNode {
							float dx = p.DirX * (1.0f - t) + q.DirX * t;
							float dy = p.DirY * (1.0f - t) + q.DirY * t;
							float const dl = std::max(std::hypot(dx, dy), 1.0e-4f);
							return WaterRimNode{
								p.LipX * (1.0f - t) + q.LipX * t,
								p.LipY * (1.0f - t) + q.LipY * t,
								p.TopZ * (1.0f - t) + q.TopZ * t,
								p.FootZ * (1.0f - t) + q.FootZ * t,
								dx / dl, dy / dl,
								p.ThrowLep * (1.0f - t) + q.ThrowLep * t,
								0.0f, 1.0f, p.HasUpstream || q.HasUpstream
							};
						};
						sm.push_back(blend(a, b, 0.25f));
						sm.push_back(blend(a, b, 0.75f));
					}
					sm.push_back(nodes.back());
					nodes.swap(sm);
				}
			}

			// Concave-corner fold guard & arc-length UWorld / EdgeMask.
			float total_u = 0.0f;
			nodes[0].UWorld = 0.0f;
			for (size_t i = 1; i < nodes.size(); ++i) {
				float const lx = nodes[i].LipX - nodes[i - 1].LipX;
				float const ly = nodes[i].LipY - nodes[i - 1].LipY;
				total_u += std::hypot(lx, ly) / cell_lep;
				nodes[i].UWorld = total_u;
				float const f0x = nodes[i - 1].LipX + nodes[i - 1].DirX * nodes[i - 1].ThrowLep;
				float const f0y = nodes[i - 1].LipY + nodes[i - 1].DirY * nodes[i - 1].ThrowLep;
				float const f1x = nodes[i].LipX + nodes[i].DirX * nodes[i].ThrowLep;
				float const f1y = nodes[i].LipY + nodes[i].DirY * nodes[i].ThrowLep;
				float const l2 = lx * lx + ly * ly;
				if (l2 > 1.0f && ((f1x - f0x) * lx + (f1y - f0y) * ly) < 0.25f * l2) {
					nodes[i - 1].ThrowLep = std::min(nodes[i - 1].ThrowLep, 155.0f);
					nodes[i].ThrowLep = std::min(nodes[i].ThrowLep, 155.0f);
				}
			}
			float const end_feather = std::min(0.65f, std::max(total_u * 0.25f, 0.20f));
			for (auto & nd : nodes) {
				nd.EdgeMask = std::min(smoothstep_f(0.0f, end_feather, nd.UWorld),
					smoothstep_f(0.0f, end_feather, total_u - nd.UWorld));
			}

			float avg_throw = 0.0f;
			for (auto const & nd : nodes) avg_throw += nd.ThrowLep;
			avg_throw = std::max(avg_throw / float(nodes.size()), 120.0f);
			float const g_acc = WaterPhysics::GRAVITY_LEP_S2;
			float const tf = std::sqrt(std::max(2.0f * drop_lep / g_acc, 0.04f));
			float const v0 = std::max(avg_throw / tf, 40.0f);
			float const df = std::clamp((g_acc * tf / v0) * (g_acc * tf / v0), 0.25f, 36.0f);
			float const plunge_pow = std::clamp(std::sqrt(float(std::max(grp[0].TopH - grp[0].FootH, 1)) / 4.0f), 0.55f, 1.45f);
			WaterRimChains.push_back(WaterRimChain{ std::move(nodes), 1.0f / tf, df, plunge_pow, seed ^ uint32_t(WaterRimChains.size() * 7919u), is_snow });
		}
	}

	std::sort(cands.begin(), cands.end(), [](CascadeCand const & a, CascadeCand const & b) {
		if (a.Rank != b.Rank) return a.Rank > b.Rank;
		return a.Cascade.Seed < b.Cascade.Seed;
	});
	size_t const keep = std::min(cands.size(), size_t(WaterPhysics::MAX_CASCADES));
	WaterCascades.reserve(keep);
	for (size_t i = 0; i < keep; ++i) {
		WaterCascades.push_back(cands[i].Cascade);
	}

	// Pass 4: Dual-band HydroRGBA (N x 2N x 4) + TierRGBA (N x N x 4) with strict elevation-tier isolation.
	std::vector<float> plunge(count, 0.0f);
	std::vector<float> plunge_flux(count, 0.0f);
	std::vector<float> jet_x(count, 0.0f);
	std::vector<float> jet_y(count, 0.0f);
	std::vector<float> jet_w(count, 0.0f);
	std::vector<float> rapids_boost(count, 0.0f);
	std::vector<float> wake(count, 0.0f);
	std::vector<float> brink(count, 0.0f);
	std::vector<float> brink_depth(count, 1.35f);

	// 4a. Upstream Rouse M2 brink drawdown (3.5 cells upstream, dilated to 1.0 onto adjacent upper wet fall cells).
	struct BrinkNode { size_t Idx; float Dist; int TierH; float RefDepth; };
	std::vector<BrinkNode> bqueue;
	std::vector<float> bdist(count, 99.0f);
	for (WaterRimChain const & ch : WaterRimChains) {
		for (WaterRimNode const & nd : ch.Nodes) {
			if (!nd.HasUpstream) continue;
			int const top_h = int(std::lround(nd.TopZ / float(LEVEL_LEPTON_H)));
			int const rx = int(std::floor(nd.LipX / cell_lep));
			int const ry = int(std::floor(nd.LipY / cell_lep));
			for (int dy = -2; dy <= 2; ++dy) {
				int const ny = ry + dy;
				if (ny < 0 || ny >= n) continue;
				for (int dx = -2; dx <= 2; ++dx) {
					int const nx = rx + dx;
					if (nx < 0 || nx >= n) continue;
					size_t const j = size_t(nx) + size_t(ny) * size_t(n);
					if (is_water[j] && int(height[j]) == top_h) {
						float const d = std::hypot(float(nx) + 0.5f - nd.LipX / cell_lep, float(ny) + 0.5f - nd.LipY / cell_lep);
						if (d < bdist[j] && d <= 2.1f) {
							float const raw_d = GpuTerrain_Water_Depth_At(nx * CELL_LEPTON + CELL_LEPTON / 2, ny * CELL_LEPTON + CELL_LEPTON / 2);
							float const ref_d = std::max(raw_d > 0.0f ? raw_d : bodies.Half[j], 1.15f);
							bdist[j] = d;
							brink_depth[j] = ref_d;
							bqueue.push_back(BrinkNode{ j, d, top_h, ref_d });
						}
					}
				}
			}
		}
	}
	for (size_t qi = 0; qi < bqueue.size(); ++qi) {
		BrinkNode const cur = bqueue[qi];
		if (cur.Dist > bdist[cur.Idx] + 1.0e-4f || cur.Dist >= 3.5f) continue;
		int const cx = int(cur.Idx % size_t(n));
		int const cy = int(cur.Idx / size_t(n));
		for (int dy = -1; dy <= 1; ++dy) {
			int const ny = cy + dy;
			if (ny < 0 || ny >= n) continue;
			for (int dx = -1; dx <= 1; ++dx) {
				if (dx == 0 && dy == 0) continue;
				int const nx = cx + dx;
				if (nx < 0 || nx >= n) continue;
				size_t const nb = size_t(nx) + size_t(ny) * size_t(n);
				if (!is_water[nb] || int(height[nb]) != cur.TierH) continue;
				float const ndist = cur.Dist + ((dx != 0 && dy != 0) ? 1.41421356f : 1.0f);
				if (ndist < bdist[nb] && ndist <= 3.5f) {
					float const raw_d = GpuTerrain_Water_Depth_At(nx * CELL_LEPTON + CELL_LEPTON / 2, ny * CELL_LEPTON + CELL_LEPTON / 2);
					float const ref_d = std::max(cur.RefDepth, raw_d > 0.0f ? raw_d : 0.0f);
					bdist[nb] = ndist;
					brink_depth[nb] = std::max(ref_d, 1.15f);
					bqueue.push_back(BrinkNode{ nb, ndist, cur.TierH, brink_depth[nb] });
				}
			}
		}
	}
	for (size_t i = 0; i < count; ++i) {
		if (bdist[i] < 3.5f) {
			brink[i] = smoothstep_f(3.5f, 0.0f, bdist[i]);
		}
	}
	// Dilate brink = 1.0 onto adjacent active waterfall cells so bilinear filtering never drops at lip borders.
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			if (!is_active_fall[i]) continue;
			brink[i] = 1.0f;
			brink_depth[i] = 1.35f;
		}
	}

	// 4b. Curved plunge impact splat STRICTLY on lower-tier FootH water + 14-cell downstream momentum corridor BFS.
	struct PlungeNode { size_t Idx; float Dist; int FootH; float Power; float DX, DY; };
	std::vector<PlungeNode> pqueue;
	std::vector<float> pdist(count, 99.0f);
	for (WaterRimChain const & ch : WaterRimChains) {
		for (WaterRimNode const & nd : ch.Nodes) {
			int const foot_h = int(std::lround(nd.FootZ / float(LEVEL_LEPTON_H)));
			float const px_c = (nd.LipX + nd.DirX * nd.ThrowLep) / cell_lep;
			float const py_c = (nd.LipY + nd.DirY * nd.ThrowLep) / cell_lep;
			int const x0 = std::max(0, int(std::floor(px_c - 3.0f)));
			int const x1 = std::min(n - 1, int(std::ceil(px_c + 3.0f)));
			int const y0 = std::max(0, int(std::floor(py_c - 3.0f)));
			int const y1 = std::min(n - 1, int(std::ceil(py_c + 3.0f)));
			for (int y = y0; y <= y1; ++y) {
				for (int x = x0; x <= x1; ++x) {
					size_t const j = size_t(x) + size_t(y) * size_t(n);
					if (!is_water[j] || int(height[j]) != foot_h) continue;
					float const d = std::hypot(float(x) + 0.5f - px_c, float(y) + 0.5f - py_c);
					if (d <= 2.15f) {
						float const pval = std::clamp(ch.PlungePower * std::exp(-(d * d) / 1.45f), 0.0f, 1.0f);
						if (pval > plunge[j]) plunge[j] = pval;
						jet_x[j] += nd.DirX * pval;
						jet_y[j] += nd.DirY * pval;
						jet_w[j] += pval;
						if (d < pdist[j]) {
							pdist[j] = d;
							pqueue.push_back(PlungeNode{ j, d, foot_h, ch.PlungePower, nd.DirX, nd.DirY });
						}
					}
				}
			}
		}
	}
	for (size_t qi = 0; qi < pqueue.size(); ++qi) {
		PlungeNode const cur = pqueue[qi];
		if (cur.Dist > pdist[cur.Idx] + 1.0e-4f || cur.Dist >= 14.0f) continue;
		float const flux = std::clamp(cur.Power * std::exp(-cur.Dist / 7.5f), 0.0f, 1.0f);
		if (flux > plunge_flux[cur.Idx]) {
			plunge_flux[cur.Idx] = flux;
		}
		float const fm = std::hypot(bodies.FlowX[cur.Idx], bodies.FlowY[cur.Idx]);
		float bdx = cur.DX, bdy = cur.DY;
		if (fm > 0.08f) {
			float const blend = smoothstep_f(1.0f, 4.5f, cur.Dist);
			float const fx = bodies.FlowX[cur.Idx] / fm;
			float const fy = bodies.FlowY[cur.Idx] / fm;
			float const tx = bdx * (1.0f - blend) + fx * blend;
			float const ty = bdy * (1.0f - blend) + fy * blend;
			float const tl = std::hypot(tx, ty);
			if (tl > 1.0e-4f) { bdx = tx / tl; bdy = ty / tl; }
		}
		if (cur.Dist > 2.4f) {
			jet_x[cur.Idx] += bdx * flux;
			jet_y[cur.Idx] += bdy * flux;
			jet_w[cur.Idx] += flux;
		}
		float const r_b = 0.42f * cur.Power * std::exp(-cur.Dist / 3.4f);
		if (r_b > 0.02f) {
			rapids_boost[cur.Idx] = std::max(rapids_boost[cur.Idx], r_b);
		}
		int const cx = int(cur.Idx % size_t(n));
		int const cy = int(cur.Idx / size_t(n));
		for (int dy = -1; dy <= 1; ++dy) {
			int const ny = cy + dy;
			if (ny < 0 || ny >= n) continue;
			for (int dx = -1; dx <= 1; ++dx) {
				if (dx == 0 && dy == 0) continue;
				int const nx = cx + dx;
				if (nx < 0 || nx >= n) continue;
				size_t const nb = size_t(nx) + size_t(ny) * size_t(n);
				if (!is_water[nb] || int(height[nb]) != cur.FootH) continue;
				float const ndist = cur.Dist + ((dx != 0 && dy != 0) ? 1.41421356f : 1.0f);
				if (ndist < pdist[nb] && ndist <= 14.0f) {
					pdist[nb] = ndist;
					pqueue.push_back(PlungeNode{ nb, ndist, cur.FootH, cur.Power, bdx, bdy });
				}
			}
		}
	}

	// Obstacle bow cushion & Kelvin-like V-wake + lee eddy (STRICTLY same height tier!).
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			if (!is_rock[i] && !is_pier[i] && !is_cliff_edge[i]) continue;
			float fx = 0.0f, fy = 0.0f;
			int fc = 0;
			bool near_wslope = false;
			int const my_h = int(height[i]);
			int const ny0 = std::max(0, y - 2);
			int const ny1 = std::min(n - 1, y + 2);
			int const nx0 = std::max(0, x - 2);
			int const nx1 = std::min(n - 1, x + 2);
			for (int ny = ny0; ny <= ny1; ++ny) {
				for (int nx = nx0; nx <= nx1; ++nx) {
					size_t const j = size_t(nx) + size_t(ny) * size_t(n);
					if (is_wslope[j]) near_wslope = true;
					if (is_water[j] && int(height[j]) == my_h) {
						float const fm = std::hypot(bodies.FlowX[j], bodies.FlowY[j]);
						if (fm > 0.05f) {
							fx += bodies.FlowX[j];
							fy += bodies.FlowY[j];
							++fc;
						}
					}
				}
			}
			float fmag = (fc > 0) ? (std::hypot(fx, fy) / float(fc)) : 0.0f;
			if (near_wslope && fmag < 0.5f && fc > 0) fmag = 0.5f;
			if (is_cliff_edge[i] && !is_rock[i] && !is_pier[i]) {
				wake[i] = std::max(wake[i], std::clamp(fmag * 0.28f, 0.0f, 0.28f));
				continue;
			}
			if (fmag > 0.08f) {
				float const flen = std::max(std::hypot(fx, fy), 1.0e-4f);
				float const ux = fx / flen;
				float const uy = fy / flen;
				int const wy0 = std::max(0, y - 4);
				int const wy1 = std::min(n - 1, y + 4);
				int const wx0 = std::max(0, x - 4);
				int const wx1 = std::min(n - 1, x + 4);
				for (int ny = wy0; ny <= wy1; ++ny) {
					for (int nx = wx0; nx <= wx1; ++nx) {
						size_t const j = size_t(nx) + size_t(ny) * size_t(n);
						if (!is_water[j] || int(height[j]) != my_h) continue;
						float const dx = float(nx - x);
						float const dy = float(ny - y);
						float const along = dx * ux + dy * uy;
						float const across = std::fabs(-dx * uy + dy * ux);
						float w = 0.0f;
						if (along >= -1.6f && along <= 0.4f) {
							float const bd = std::hypot((along + 0.8f) / 0.75f, across / 0.95f);
							w = std::max(w, 0.85f * std::exp(-bd * bd * 1.6f));
						}
						if (along > -0.1f && along <= 4.3f) {
							float const t = along / 4.2f;
							float const arm_off = 0.42f + along * 0.48f;
							float const d_arm = std::fabs(across - arm_off);
							float const arm = (0.45f + 0.50f * (1.0f - t)) * std::exp(-(d_arm * d_arm) / (0.38f * 0.38f)) * (1.0f - 0.65f * t);
							float const lee = (along < 2.3f) ? (0.55f * (1.0f - along / 2.3f) * std::exp(-(across * across) / (0.70f * 0.70f))) : 0.0f;
							w = std::max(w, std::max(arm, lee));
						}
						if (w > wake[j]) wake[j] = w;
					}
				}
			} else {
				for (int ny = std::max(0, y - 1); ny <= std::min(n - 1, y + 1); ++ny) {
					for (int nx = std::max(0, x - 1); nx <= std::min(n - 1, x + 1); ++nx) {
						size_t const j = size_t(nx) + size_t(ny) * size_t(n);
						if (is_water[j] && int(height[j]) == my_h && wake[j] < 0.20f) wake[j] = 0.20f;
					}
				}
			}
		}
	}

	Water.HydroRGBA.assign(count * 2u * 4u, 0u);
	Water.TierRGBA.assign(count * 4u, 0u);
	WaterBrinkCache = brink;
	WaterBrinkDepthCache = brink_depth;
	WaterBrinkSide = n;
	size_t const band1_off = count * 4u;

	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			bool const w = (is_water[i] != 0u);
			bool const af = (is_active_fall[i] != 0u);
			float const flow_mag = std::hypot(bodies.FlowX[i], bodies.FlowY[i]);
			float const half_w = bodies.Half[i];
			float r_f = w ? WaterPhysics::Froude_Rapids(flow_mag, half_w, 0.0f, is_wslope[i] != 0u) : (is_wslope[i] ? 0.85f : 0.0f);
			r_f = std::max(r_f, rapids_boost[i]);
			float const g_f = w ? std::clamp(wake[i], 0.0f, 1.0f) : 0.0f;
			uint8_t b_u8 = 0u;
			if (w && is_rock[i] == 0u && is_pier[i] == 0u) {
				float const d_raw = GpuTerrain_Water_Depth_At(x * CELL_LEPTON + CELL_LEPTON / 2, y * CELL_LEPTON + CELL_LEPTON / 2);
				float d_val = (d_raw >= 0.0f) ? d_raw : half_w;
				if (brink[i] > 0.01f) {
					d_val = std::max(d_val, WaterPhysics::Brink_Drawdown_Depth(brink_depth[i], brink[i]));
				}
				float const b_f = std::clamp(d_val / 4.0f, 0.0f, 1.0f);
				b_u8 = uint8_t(std::clamp(int(std::lround(b_f * 255.0f)), 0, 255));
				b_u8 = std::max<uint8_t>(b_u8, 6u);
			}
			uint8_t a_u8 = 0u;
			if (plunge[i] > 0.001f) {
				a_u8 = uint8_t(std::clamp(int(std::lround(128.0f + plunge[i] * 127.0f)), 128, 255));
			} else if (w) {
				int max_dh = 0;
				bool adj_land = false, adj_cliff = false, adj_beach = false;
				for (int dy = -1; dy <= 1; ++dy) {
					int const ny = y + dy;
					if (ny < 0 || ny >= n) continue;
					for (int dx = -1; dx <= 1; ++dx) {
						int const nx = x + dx;
						if (nx < 0 || nx >= n || (dx == 0 && dy == 0)) continue;
						size_t const j = size_t(nx) + size_t(ny) * size_t(n);
						if (!is_water[j] && on_map[j] && !is_active_fall[j]) {
							adj_land = true;
							max_dh = std::max(max_dh, std::abs(int(height[j]) - int(height[i])));
							if (is_cliff[j]) adj_cliff = true;
							if (is_beach[j]) adj_beach = true;
						}
					}
				}
				if (adj_cliff || max_dh >= 2) {
					a_u8 = uint8_t(std::clamp(95 + std::min(max_dh, 4) * 8, 95, 127));
				} else if (adj_beach) {
					a_u8 = uint8_t(std::clamp(20 + std::min(max_dh, 1) * 25, 15, 55));
				} else if (adj_land) {
					a_u8 = uint8_t(std::clamp(58 + max_dh * 18, 55, 85));
				}
			}
			// Band 0 (Hydro0, top N rows).
			Water.HydroRGBA[i * 4u + 0u] = uint8_t(std::clamp(int(std::lround(std::clamp(r_f, 0.0f, 1.0f) * 255.0f)), 0, 255));
			Water.HydroRGBA[i * 4u + 1u] = uint8_t(std::clamp(int(std::lround(g_f * 255.0f)), 0, 255));
			Water.HydroRGBA[i * 4u + 2u] = b_u8;
			Water.HydroRGBA[i * 4u + 3u] = a_u8;

			// Band 1 (Hydro1, bottom N rows): R=brinkDrawdown, GB=jetDir, A=plungeFlux.
			float jx = 0.0f, jy = 0.0f;
			if (jet_w[i] > 1.0e-4f) {
				float const jl = std::hypot(jet_x[i], jet_y[i]);
				if (jl > 1.0e-4f) {
					jx = jet_x[i] / jl;
					jy = jet_y[i] / jl;
				}
			}
			Water.HydroRGBA[band1_off + i * 4u + 0u] = uint8_t(std::clamp(int(std::lround(brink[i] * 255.0f)), 0, 255));
			Water.HydroRGBA[band1_off + i * 4u + 1u] = uint8_t(std::clamp(int(std::lround(128.0f + jx * 127.0f)), 0, 255));
			Water.HydroRGBA[band1_off + i * 4u + 2u] = uint8_t(std::clamp(int(std::lround(128.0f + jy * 127.0f)), 0, 255));
			Water.HydroRGBA[band1_off + i * 4u + 3u] = uint8_t(std::clamp(int(std::lround(plunge_flux[i] * 255.0f)), 0, 255));

			// TierRGBA (POINT-sampled): R=tierByte, GB=16-bit 4x4 subcell fluid mask, A=plungeJetAngle.
			uint8_t tier_b = WaterPhysics::Pack_Tier_Byte(w, af, af ? int(fall_top[i]) : int(height[i]));
			uint16_t sub_mask = 0u;
			if (w) {
				for (int sy = 0; sy < 4; ++sy) {
					for (int sx = 0; sx < 4; ++sx) {
						int const lx = x * CELL_LEPTON + sx * 64 + 32;
						int const ly = y * CELL_LEPTON + sy * 64 + 32;
						float const raw_s = GpuTerrain_Water_Share_At(lx, ly);
						float const d_sub = GpuTerrain_Water_Depth_At(lx, ly);
						bool const sub_wet = (raw_s >= 0.0f) ? (raw_s > 0.12f) : (d_sub > 0.0f || d_sub < 0.0f);
						if (sub_wet) {
							sub_mask |= uint16_t(1u << (sy * 4 + sx));
						}
					}
				}
				if (is_pier[i] || (is_rock[i] && sub_mask == 0xFFFFu)) {
					sub_mask &= uint16_t(~0x0660u);
				}
			} else if (!af && on_map[i]) {
				for (int sy = 0; sy < 4; ++sy) {
					for (int sx = 0; sx < 4; ++sx) {
						int const lx = x * CELL_LEPTON + sx * 64 + 32;
						int const ly = y * CELL_LEPTON + sy * 64 + 32;
						float const raw_s = GpuTerrain_Water_Share_At(lx, ly);
						float const d_sub = GpuTerrain_Water_Depth_At(lx, ly);
						if (raw_s > 0.15f || (raw_s < 0.0f && d_sub > 0.01f)) {
							sub_mask |= uint16_t(1u << (sy * 4 + sx));
						}
					}
				}
				if (sub_mask != 0u) {
					bool found_same = false, found_any = false;
					int adj_water_h = int(height[i]);
					for (int dy = -1; dy <= 1; ++dy) {
						int const ny = y + dy;
						if (ny < 0 || ny >= n) continue;
						for (int dx = -1; dx <= 1; ++dx) {
							if (dx == 0 && dy == 0) continue;
							int const nx = x + dx;
							if (nx < 0 || nx >= n) continue;
							size_t const j = size_t(nx) + size_t(ny) * size_t(n);
							if (!is_water[j]) continue;
							if (int(height[j]) == int(height[i])) {
								adj_water_h = int(height[j]);
								found_same = true;
								found_any = true;
							} else if (!found_same && (!found_any || int(height[j]) < adj_water_h)) {
								adj_water_h = int(height[j]);
								found_any = true;
							}
						}
					}
					if (found_any) {
						tier_b = WaterPhysics::Pack_Tier_Byte(true, false, adj_water_h);
					} else {
						sub_mask = 0u;
					}
				}
			}
			uint8_t j_ang = 0u;
			if (w && (plunge[i] > 0.01f || plunge_flux[i] > 0.12f) && jet_w[i] > 1.0e-4f) {
				float ang = std::atan2(jy, jx);
				if (ang < 0.0f) ang += 6.2831853f;
				j_ang = uint8_t(std::clamp(1 + int(std::lround(ang * 254.0f / 6.2831853f)), 1, 255));
			}
			Water.TierRGBA[i * 4u + 0u] = tier_b;
			Water.TierRGBA[i * 4u + 1u] = uint8_t(sub_mask & 0xFFu);
			Water.TierRGBA[i * 4u + 2u] = uint8_t((sub_mask >> 8) & 0xFFu);
			Water.TierRGBA[i * 4u + 3u] = j_ang;
		}
	}

	Water.HydroSide = n;
	++Water.HydroVersion;
	WaterMapTheater = theater;
	WaterMapSide = n;
	WaterMapLastFrame = now_frame;
	WaterMapDirty = false;
}


void Prepare_Water_Frame(double game_s, float water_clock, float flow_clock, float wind_x, float wind_y, float wind,
	float sea_state, float sea_offset, float wet, float rain, float night, float ion, float flash, float low_sun,
	bool snow_theatre, float const storm_tint[3], float const sky_rel[3], float const sun_rel[3],
	float const sun_dir[3], float const moon_dir[3], float moon_strength, float sun_up,
	float const shallow_tint[3], float const deep_tint[3], float const bed_tint[3],
	float tac_px, float tac_py, float world_w, float world_h, float depth_bias, float zpix,
	float shown_x, float shown_y, float shown_w, float shown_h, int field_side, bool occ_ready)
{
	if (!WaterSim) {
		Water.Enabled = false;
		Water.SimReset = true;
		Water.SimDt = 0.0f;
		Water.LightCount = 0;
		Water.ImpactCount = 0;
		Water.FallVerts.clear();
		Water.SprayVerts.clear();
		return;
	}

	float const cx_px = (shown_w > 1.0f && shown_h > 1.0f) ? (shown_x + shown_w * 0.5f) : (world_w * 0.5f);
	float const cy_px = (shown_w > 1.0f && shown_h > 1.0f) ? (shown_y + shown_h * 0.5f) : (world_h * 0.5f);
	float const px_mid = tac_px + cx_px;
	float const py_mid = tac_py + cy_px;
	float const a_mid = py_mid * (256.0f / 12.0f);
	float const b_mid = px_mid * (256.0f / 24.0f);
	int const cam_cx = int(std::floor((a_mid + b_mid) * 0.5f / 256.0f));
	int const cam_cy = int(std::floor((a_mid - b_mid) * 0.5f / 256.0f));
	int const ox = cam_cx - 32;
	int const oy = cam_cy - 32;
	Water.SimOriginCellX = ox;
	Water.SimOriginCellY = oy;

	int const dx = ox - PrevWaterSimOriginX;
	int const dy = oy - PrevWaterSimOriginY;
	if (!WaterSimInitialized || game_s < LastWaterSimSec || (game_s - LastWaterSimSec) > 1.5 || std::abs(dx) > 48 || std::abs(dy) > 48) {
		Water.SimReset = true;
		Water.SimShiftTexX = 0;
		Water.SimShiftTexY = 0;
		Water.SimDt = 0.0f;
	} else {
		float const sim_dt = (game_s <= LastWaterSimSec) ? 0.0f : std::clamp(float(game_s - LastWaterSimSec), 0.0f, 0.05f);
		Water.SimReset = false;
		Water.SimShiftTexX = dx * int(WaterPhysics::SIM_TEXELS_PER_CELL);
		Water.SimShiftTexY = dy * int(WaterPhysics::SIM_TEXELS_PER_CELL);
		Water.SimDt = sim_dt;
	}
	PrevWaterSimOriginX = ox;
	PrevWaterSimOriginY = oy;
	LastWaterSimSec = game_s;
	WaterSimInitialized = true;

	double dt = 0.0;
	if (LastWaterSec < 0.0 || game_s < LastWaterSec || (game_s - LastWaterSec) > 2.0) {
		LastWaterSec = game_s;
	} else {
		dt = std::clamp(game_s - LastWaterSec, 0.0, 0.15);
		LastWaterSec = game_s;
	}
	float const dt_f = float(dt);

	std::vector<int> active_imps;
	active_imps.reserve(WaterPhysics::MAX_WATER_IMPACTS);
	for (int i = 0; i < WaterPhysics::MAX_WATER_IMPACTS; ++i) {
		WaterImpact & imp = WaterImpacts[i];
		if (imp.MaxAge <= 0.0f) continue;
		imp.Age += dt_f;
		if (imp.Age >= imp.MaxAge) {
			imp = {};
			continue;
		}
		active_imps.push_back(i);
	}
	std::sort(active_imps.begin(), active_imps.end(), [](int a, int b) {
		return Water_Impact_Salience(WaterImpacts[a]) > Water_Impact_Salience(WaterImpacts[b]);
	});

	Build_Water_Map_Features();

	// Camera-centered 256x256 4x sub-cell fine bathymetry + waterShare atlas (matches GpuTerrain _DepthFine 1:1).
	if (Water.FineDepthRG.empty() || ox != PrevFineDepthOriginX || oy != PrevFineDepthOriginY
		|| Water.HydroVersion != PrevFineDepthHydroVersion) {
		constexpr int FN = WaterPhysics::SIM_N;
		std::vector<float> d_tmp(size_t(FN) * size_t(FN), 0.0f);
		std::vector<float> s_tmp(size_t(FN) * size_t(FN), 0.0f);
		int const bside = WaterBrinkSide;
		bool const has_brink = (bside > 0 && WaterBrinkCache.size() == size_t(bside) * size_t(bside));
		for (int ty = 0; ty < FN; ++ty) {
			int const ly = (oy * 4 + ty) * 64 + 32;
			int const cy = ly >> 8;
			for (int tx = 0; tx < FN; ++tx) {
				int const lx = (ox * 4 + tx) * 64 + 32;
				int const cx = lx >> 8;
				size_t const idx = size_t(tx) + size_t(ty) * size_t(FN);
				float d = 0.0f, sh = 0.0f;
				if (cx >= 0 && cy >= 0 && cx < bside && cy < bside) {
					float const raw_d = GpuTerrain_Water_Depth_At(lx, ly);
					float const raw_s = GpuTerrain_Water_Share_At(lx, ly);
					if (raw_d >= 0.0f) {
						d = raw_d;
					} else {
						size_t const hi = (size_t(cx) + size_t(cy) * size_t(bside)) * 4u;
						d = (hi + 2u < Water.HydroRGBA.size()) ? (float(Water.HydroRGBA[hi + 2u]) * (4.0f / 255.0f)) : 0.0f;
					}
					sh = (raw_s >= 0.0f) ? raw_s : (d > 0.01f ? 1.0f : 0.0f);
					if (has_brink) {
						float const bk = WaterBrinkCache[size_t(cx) + size_t(cy) * size_t(bside)];
						if (bk > 0.05f) {
							float const bfloor = WaterPhysics::Brink_Drawdown_Depth(WaterBrinkDepthCache[size_t(cx) + size_t(cy) * size_t(bside)], bk);
							d = std::max(d, bfloor * bk + d * (1.0f - bk));
							sh = std::max(sh, bk);
						}
					}
				}
				d_tmp[idx] = std::clamp(d, 0.0f, 4.0f);
				s_tmp[idx] = std::clamp(sh, 0.0f, 1.0f);
			}
		}
		// One separable [1, 2, 1] / 4 binomial smooth over wet depth texels to eliminate chamfer creases.
		std::vector<float> d_h(d_tmp);
		for (int ty = 0; ty < FN; ++ty) {
			size_t const row = size_t(ty) * size_t(FN);
			for (int tx = 1; tx < FN - 1; ++tx) {
				if (s_tmp[row + size_t(tx)] > 0.05f) {
					d_h[row + size_t(tx)] = 0.25f * d_tmp[row + size_t(tx - 1)] + 0.50f * d_tmp[row + size_t(tx)] + 0.25f * d_tmp[row + size_t(tx + 1)];
				}
			}
		}
		Water.FineDepthRG.assign(size_t(FN) * size_t(FN) * 2u, 0u);
		for (int ty = 0; ty < FN; ++ty) {
			int const y0 = std::max(0, ty - 1);
			int const y1 = std::min(FN - 1, ty + 1);
			for (int tx = 0; tx < FN; ++tx) {
				size_t const idx = size_t(tx) + size_t(ty) * size_t(FN);
				float ds = d_h[idx];
				if (s_tmp[idx] > 0.05f) {
					ds = 0.25f * d_h[size_t(tx) + size_t(y0) * size_t(FN)] + 0.50f * ds + 0.25f * d_h[size_t(tx) + size_t(y1) * size_t(FN)];
				}
				Water.FineDepthRG[idx * 2u + 0u] = uint8_t(std::clamp(int(std::lround(ds * (255.0f / 4.0f))), 0, 255));
				Water.FineDepthRG[idx * 2u + 1u] = uint8_t(std::clamp(int(std::lround(s_tmp[idx] * 255.0f)), 0, 255));
			}
		}
		PrevFineDepthOriginX = ox;
		PrevFineDepthOriginY = oy;
		PrevFineDepthHydroVersion = Water.HydroVersion;
		++Water.FineDepthVersion;
	}

	Water.Enabled = true;
	Water.GameSeconds = game_s;
	Water.WaterClock = water_clock;
	Water.FlowClock = flow_clock;
	float const wlen = std::hypot(wind_x, wind_y);
	Water.WindX = (wlen > 1.0e-4f) ? (wind_x / wlen) : 0.70710678f;
	Water.WindY = (wlen > 1.0e-4f) ? (wind_y / wlen) : 0.70710678f;
	Water.Wind = std::clamp(wind, 0.0f, 1.0f);
	Water.SeaState = std::clamp(sea_state, 0.0f, 1.5f);
	Water.SeaOffset = sea_offset;
	Water.Wet = std::clamp(wet, 0.0f, 1.0f);
	Water.Rain = std::clamp(rain, 0.0f, 1.0f);
	Water.Night = std::clamp(night, 0.0f, 1.0f);
	Water.Ion = std::clamp(ion, 0.0f, 1.0f);
	Water.Flash = std::clamp(flash, 0.0f, 1.0f);
	Water.LowSun = std::clamp(low_sun, 0.0f, 1.0f);
	Water.SnowTheatre = snow_theatre;
	for (int c = 0; c < 3; ++c) {
		Water.StormTint[c] = storm_tint[c];
		Water.SkyRel[c] = sky_rel[c];
		Water.SunRel[c] = sun_rel[c];
		Water.SunDir[c] = sun_dir[c];
		Water.MoonDir[c] = moon_dir[c];
		Water.ShallowTint[c] = shallow_tint[c];
		Water.DeepTint[c] = deep_tint[c];
		Water.BedTint[c] = bed_tint[c];
	}
	Water.MoonStrength = std::clamp(moon_strength, 0.0f, 1.0f);
	Water.SunUp = std::clamp(sun_up, 0.0f, 1.0f);
	Water.TacPixelX = tac_px;
	Water.TacPixelY = tac_py;
	Water.WorldW = world_w;
	Water.WorldH = world_h;
	Water.DepthBias = depth_bias;
	Water.ZPixPerLep = (zpix > 0.0001f) ? zpix : ChemFluid::Z_PX_PER_LEP;
	Water.ShownX = shown_x;
	Water.ShownY = shown_y;
	Water.ShownW = shown_w;
	Water.ShownH = shown_h;
	Water.FieldSide = field_side;
	Water.OccReady = occ_ready && GpuLight_Get_Occluder_Texture(nullptr);

	// Keep s_waterLight (Rain.LightGrid) fresh even when VfxRain=no or before Prepare_Rain_Frame runs.
	float const grid_flash_env = (RainSim && Water.Flash > 0.01f) ? Rain.FlashEnv : 0.0f;
	Rebuild_Light_Grid(tac_px, tac_py, world_w, world_h, Water.ZPixPerLep,
		Rain.FlashX, Rain.FlashY, grid_flash_env, Rain.FlashRadius, Rain.FlashR, Rain.FlashG, Rain.FlashB);

	float const scale_x = float(ISO_TILE_PIXEL_W) * 0.5f / float(CELL_LEPTON);
	float const scale_y = float(ISO_TILE_PIXEL_H) * 0.5f / float(CELL_LEPTON);
	float const zpix_eff = Water.ZPixPerLep;
	float const rad_per_lep = float(ISO_TILE_PIXEL_W) * 0.70710678f / float(CELL_LEPTON);
	auto project_xy = [scale_x, scale_y, tac_px, tac_py, zpix_eff](float wx, float wy, float wz, float & sx, float & sy) {
		sx = (wx - wy) * scale_x - tac_px;
		sy = (wx + wy) * scale_y - wz * zpix_eff - tac_py;
	};
	auto depth_key = [scale_y, tac_py, depth_bias](float wx, float wy, float bias_rows) -> float {
		float const ground_row = (wx + wy) * scale_y - tac_py;
		int const key = std::clamp(int(std::floor(32768.0f + depth_bias - ground_row - bias_rows + 0.5f)), 1, 65534);
		return float(key);
	};
	auto pack_kind = [](int kind, float param01) -> float {
		return float(kind) + 0.5f * std::clamp(param01, 0.0f, 0.98f);
	};

	// Select up to MAX_WATER_LIGHTS brightest/closest on-screen lights.
	struct LightRank {
		size_t Index;
		float Score;
		float Strength;
	};
	std::vector<LightRank> lrank;
	lrank.reserve(RainLights.size());
	float const vcx = world_w * 0.5f;
	float const vcy = world_h * 0.5f;
	float const vdiag = std::max(std::hypot(vcx, vcy), 1.0f);
	for (size_t i = 0; i < RainLights.size(); ++i) {
		RainLight const & rl = RainLights[i];
		float sx = 0.0f, sy = 0.0f;
		project_xy(rl.WX, rl.WY, rl.WZ, sx, sy);
		float const reach_px = rl.Reach * rad_per_lep;
		float const pad = reach_px + 240.0f;
		if (world_w > 0.0f && world_h > 0.0f && (sx < -pad || sy < -pad || sx > world_w + pad || sy > world_h + pad)) {
			continue;
		}
		float const peak = std::max({ std::max(0.0f, rl.R), std::max(0.0f, rl.G), std::max(0.0f, rl.B) });
		if (peak <= 0.01f) continue;
		float const strength = std::clamp(peak * (rl.Flash ? 1.4f : 1.0f), 0.0f, 4.0f);
		float const dist_k = 1.0f / (1.0f + std::hypot(sx - vcx, sy - vcy) / vdiag);
		bool const is_lamp = rl.Flash || (std::max(rl.R, rl.B) >= rl.G * 0.72f);
		lrank.push_back(LightRank{ i, strength * dist_k * (is_lamp ? 2.4f : 1.0f), strength });
	}
	std::sort(lrank.begin(), lrank.end(), [](LightRank const & a, LightRank const & b) {
		return a.Score > b.Score;
	});
	Water.LightCount = std::min(int(lrank.size()), WaterPhysics::MAX_WATER_LIGHTS);
	for (int k = 0; k < Water.LightCount; ++k) {
		RainLight const & rl = RainLights[lrank[size_t(k)].Index];
		WaterLight & wl = Water.Lights[k];
		wl.WX = rl.WX;
		wl.WY = rl.WY;
		wl.WZ = rl.WZ;
		wl.Reach = rl.Reach;
		wl.R = std::max(0.0f, rl.R);
		wl.G = std::max(0.0f, rl.G);
		wl.B = std::max(0.0f, rl.B);
		wl.Strength = lrank[size_t(k)].Strength;
	}
	for (int k = Water.LightCount; k < WaterPhysics::MAX_WATER_LIGHTS; ++k) {
		Water.Lights[k] = {};
	}

	// Pack active impacts (newest/strongest first).
	Water.ImpactCount = std::min(int(active_imps.size()), WaterPhysics::MAX_WATER_IMPACTS);
	for (int k = 0; k < Water.ImpactCount; ++k) {
		Water.Impacts[k] = WaterImpacts[active_imps[size_t(k)]];
	}
	for (int k = Water.ImpactCount; k < WaterPhysics::MAX_WATER_IMPACTS; ++k) {
		Water.Impacts[k] = {};
	}

	// Emit deterministic camera-visible waterfall curtains, boils, spray droplets, and mist billows.
	Water.FallVerts.clear();
	Water.SprayVerts.clear();
	auto can_push = []() {
		return (Water.FallVerts.size() + Water.SprayVerts.size() + 4u) <= size_t(WaterPhysics::MAX_WATER_VERTS);
	};
	auto push_quad = [&can_push](std::vector<WaterVert> & out, WaterVert const & a, WaterVert const & b, WaterVert const & c, WaterVert const & d) {
		if (!can_push()) return;
		out.push_back(a);
		out.push_back(b);
		out.push_back(c);
		out.push_back(d);
	};
	auto emit_streak = [&push_quad](std::vector<WaterVert> & out, float hx, float hy, float tx, float ty, float k0, float half_w, float k3, float r, float g, float b, float a) {
		if (a <= 0.004f) return;
		float dx = hx - tx;
		float dy = hy - ty;
		float const len = std::hypot(dx, dy);
		if (len < 0.75f) return;
		dx /= len;
		dy /= len;
		float const nx = -dy;
		float const ny = dx;
		float const wd = std::max(half_w, 0.65f);
		push_quad(out,
			WaterVert{ hx + nx * wd, hy + ny * wd,  1.0f, 0.0f, k0, wd, len, k3, r, g, b, a },
			WaterVert{ hx - nx * wd, hy - ny * wd, -1.0f, 0.0f, k0, wd, len, k3, r, g, b, a },
			WaterVert{ tx - nx * wd, ty - ny * wd, -1.0f, 1.0f, k0, wd, len, k3, r, g, b, a },
			WaterVert{ tx + nx * wd, ty + ny * wd,  1.0f, 1.0f, k0, wd, len, k3, r, g, b, a });
	};
	auto emit_billboard = [&push_quad](std::vector<WaterVert> & out, float cx, float cy, float rx, float ry, float k0, float k1, float k2, float k3, float r, float g, float b, float a) {
		if (a <= 0.004f || rx < 1.0f || ry < 1.0f) return;
		push_quad(out,
			WaterVert{ cx - rx, cy - ry, -1.0f, -1.0f, k0, k1, k2, k3, r, g, b, a },
			WaterVert{ cx + rx, cy - ry,  1.0f, -1.0f, k0, k1, k2, k3, r, g, b, a },
			WaterVert{ cx + rx, cy + ry,  1.0f,  1.0f, k0, k1, k2, k3, r, g, b, a },
			WaterVert{ cx - rx, cy + ry, -1.0f,  1.0f, k0, k1, k2, k3, r, g, b, a });
	};

	float const day_k = 1.0f - Water.Night;
	float const amb_base = 0.24f + 0.76f * day_k;
	// Cool blue-white aerated water tint so falls/boils/mist never blow out to yellow cream.
	float const base_r = std::clamp((Water.SkyRel[0] * 0.65f + Water.SunRel[0] * 0.35f) * amb_base * 0.74f + Water.StormTint[0] * Water.Flash * 0.40f, 0.10f, 0.86f);
	float const base_g = std::clamp((Water.SkyRel[1] * 0.65f + Water.SunRel[1] * 0.35f) * amb_base * 0.86f + Water.StormTint[1] * Water.Flash * 0.40f, 0.12f, 0.94f);
	float const base_b = std::clamp((Water.SkyRel[2] * 0.65f + Water.SunRel[2] * 0.35f) * amb_base * 0.96f + Water.StormTint[2] * Water.Flash * 0.40f, 0.16f, 1.04f);
	float const wet_vigor = 1.0f + 0.55f * Water.Wet + 0.35f * Water.Rain;
	float const mist_cap = (0.10f + 0.07f * std::clamp(Water.Wet * 0.6f + Water.Rain * 0.4f, 0.0f, 1.0f)) * day_k
		+ (0.042f + 0.032f * std::clamp(Water.Wet * 0.6f + Water.Rain * 0.4f, 0.0f, 1.0f)) * Water.Night;
	float const t_s = float(game_s);
	float const wind_lep = 45.0f + 180.0f * Water.Wind;
	// Map wind screen/ground vector back roughly to world-lepton drift for spray & mist advection.
	float const wd_x = (Water.WindX + Water.WindY) * 0.70710678f * wind_lep;
	float const wd_y = (Water.WindY - Water.WindX) * 0.70710678f * wind_lep;
	bool const ignore_shroud = Debug_Map || Debug_Unshroud;

	// Continuous curved parabolic nappe strips (Kind 0), curved plunge boil crowns (Kind 1),
	// and ballistic rebounding spray streaks (Kind 2). Kind 3 mist is reserved for combat water impacts
	// so we never double-stack mist over Stock FallMist in VIEW_WORLD_WEATHER.
	static constexpr float TAU_ALL[9] = { -0.56f, -0.28f, 0.00f, 0.16f, 0.34f, 0.54f, 0.76f, 1.00f, 1.12f };
	float const vigor_param = std::clamp((wet_vigor - 0.5f) / 1.5f, 0.0f, 0.98f);
	float const k3_nappe = pack_kind(0, vigor_param);
	float const k3_boil  = pack_kind(1, vigor_param);

	for (size_t ci = 0; ci < WaterRimChains.size(); ++ci) {
		WaterRimChain const & ch = WaterRimChains[ci];
		if (ch.Nodes.size() < 2u) continue;
		// Quick shroud + viewport reject.
		WaterRimNode const & mid_n = ch.Nodes[ch.Nodes.size() / 2u];
		if (!ignore_shroud) {
			Coord const cc(int(mid_n.LipX), int(mid_n.LipY), int(mid_n.FootZ));
			if (Map.Is_Shrouded_Apparent(cc)) continue;
		}
		float mx0 = 0.0f, my0 = 0.0f, mx1 = 0.0f, my1 = 0.0f;
		project_xy(ch.Nodes.front().LipX, ch.Nodes.front().LipY, ch.Nodes.front().TopZ, mx0, my0);
		project_xy(ch.Nodes.back().LipX, ch.Nodes.back().LipY, ch.Nodes.back().FootZ, mx1, my1);
		if (world_w > 0.0f && world_h > 0.0f && (std::max(mx0, mx1) < -360.0f || std::min(mx0, mx1) > world_w + 360.0f || std::max(my0, my1) < -360.0f || std::min(my0, my1) > world_h + 360.0f)) {
			continue;
		}

		// Kind 0: connected M x 8 parabolic nappe strip with per-vertex continuous depthKey.
		for (size_t ni = 0; ni + 1 < ch.Nodes.size(); ++ni) {
			WaterRimNode const & n0 = ch.Nodes[ni];
			WaterRimNode const & n1 = ch.Nodes[ni + 1];
			bool const both_up = n0.HasUpstream && n1.HasUpstream;
			int const s0_start = both_up ? 0 : 2;
			float const dg0l = std::max(std::hypot(n0.DirX - n0.DirY, n0.DirX + n0.DirY), 1.0e-4f);
			float const dg0x = (n0.DirX - n0.DirY) / dg0l, dg0y = (n0.DirX + n0.DirY) / dg0l;
			float const dg1l = std::max(std::hypot(n1.DirX - n1.DirY, n1.DirX + n1.DirY), 1.0e-4f);
			float const dg1x = (n1.DirX - n1.DirY) / dg1l, dg1y = (n1.DirX + n1.DirY) / dg1l;
			float const back0 = (n0.DirX + n0.DirY < -0.1f) ? 1.0f : 3.5f;
			float const back1 = (n1.DirX + n1.DirY < -0.1f) ? 1.0f : 3.5f;

			auto eval_vert = [&](WaterRimNode const & nd, float dgx, float dgy, float back_bias, float tau) -> WaterVert {
				float wx = nd.LipX, wy = nd.LipY, wz = nd.TopZ;
				if (tau < 0.0f) {
					float const u_apron = 1.0f + tau / 0.56f;
					wx += nd.DirX * (320.0f * tau);
					wy += nd.DirY * (320.0f * tau);
					wz -= 8.0f * u_apron * u_apron;
				} else {
					float const drop_lep = std::max(nd.TopZ - nd.FootZ, float(LEVEL_LEPTON_H));
					wx += nd.DirX * (nd.ThrowLep * tau);
					wy += nd.DirY * (nd.ThrowLep * tau);
					wz -= drop_lep * tau * tau;
				}
				float sx = 0.0f, sy = 0.0f;
				project_xy(wx, wy, wz, sx, sy);
				float const bias = 1.0f + (back_bias - 1.0f) * (1.0f - std::clamp(tau, 0.0f, 1.0f));
				float const k0 = depth_key(wx, wy, bias);
				return WaterVert{ sx, sy, nd.UWorld, tau, k0, ch.ChainInvTf, ch.DropFactor, k3_nappe,
					dgx, dgy, nd.EdgeMask, nd.HasUpstream ? 1.0f : 0.0f };
			};
			for (int si = s0_start; si < 8; ++si) {
				float const tA = TAU_ALL[si];
				float const tB = TAU_ALL[si + 1];
				push_quad(Water.FallVerts,
					eval_vert(n0, dg0x, dg0y, back0, tA),
					eval_vert(n1, dg1x, dg1y, back1, tA),
					eval_vert(n1, dg1x, dg1y, back1, tB),
					eval_vert(n0, dg0x, dg0y, back0, tB));
			}
		}

		// Kind 1: continuous overlapping plunge boil crowns along the curved impact line (tau = 1.0).
		float const cell_lep_f = float(CELL_LEPTON);
		for (size_t ni = 0; ni < ch.Nodes.size(); ++ni) {
			WaterRimNode const & nd = ch.Nodes[ni];
			if (ni > 0 && (nd.UWorld - ch.Nodes[ni - 1].UWorld) < 0.35f && (ni & 1u) != 0u) continue;
			float const fwx = nd.LipX + nd.DirX * nd.ThrowLep;
			float const fwy = nd.LipY + nd.DirY * nd.ThrowLep;
			if (!ignore_shroud && Map.Is_Shrouded_Apparent(Coord(int(fwx), int(fwy), int(nd.FootZ)))) continue;
			float fx = 0.0f, fy = 0.0f;
			project_xy(fwx, fwy, nd.FootZ, fx, fy);
			float const k0_boil = depth_key(fwx, fwy, 4.5f);
			float const seed_f = float((ch.Seed + uint32_t(ni) * 977u) & 1023u) * 0.67f;
			float const boil_hw = (24.0f + 10.0f * ch.PlungePower);
			float const boil_hh = boil_hw * 0.50f;
			float const dgl = std::max(std::hypot(nd.DirX - nd.DirY, nd.DirX + nd.DirY), 1.0e-4f);
			emit_billboard(Water.FallVerts, fx, fy - 2.0f, boil_hw, boil_hh,
				k0_boil, ch.PlungePower, seed_f, k3_boil,
				(nd.DirX - nd.DirY) / dgl, (nd.DirX + nd.DirY) / dgl, ch.PlungePower, 0.46f);
		}

		// Kind 2: ballistic rebound spray droplets leaping continuously along the curved plunge line.
		int const num_drops = std::min(int(ch.Nodes.size()) * 2 + 4, 36);
		for (int di = 0; di < num_drops; ++di) {
			uint32_t const ds = ch.Seed + uint32_t(di) * 7919u;
			size_t const ni = size_t(Water_Hash01(ds, 1u) * float(ch.Nodes.size() - 1u));
			WaterRimNode const & nd = ch.Nodes[std::min(ni, ch.Nodes.size() - 1u)];
			float const fwx = nd.LipX + nd.DirX * nd.ThrowLep;
			float const fwy = nd.LipY + nd.DirY * nd.ThrowLep;
			float const drop_lep = std::max(nd.TopZ - nd.FootZ, float(LEVEL_LEPTON_H));
			float const period = 0.80f + 0.50f * Water_Hash01(ds, 2u);
			float const phase = Water_Hash01(ds, 3u);
			float const age01 = std::fmod(t_s / period + phase, 1.0f);
			float const age = age01 * period;
			float const spread = (Water_Hash01(ds, 4u) - 0.5f) * 1.15f;
			float const vh = 95.0f + 150.0f * Water_Hash01(ds, 5u);
			float const vx = nd.DirX * vh - nd.DirY * vh * spread * 0.5f + wd_x * 0.40f;
			float const vy = nd.DirY * vh + nd.DirX * vh * spread * 0.5f + wd_y * 0.40f;
			float const g = WaterPhysics::GRAVITY_LEP_S2;
			float const vz_reb = 0.35f * std::sqrt(2.0f * g * drop_lep);
			float const vz0 = vz_reb * (0.65f + 0.70f * Water_Hash01(ds, 6u));
			float const wx = fwx + vx * age + (-nd.DirY) * ((Water_Hash01(ds, 8u) - 0.5f) * 0.45f * cell_lep_f);
			float const wy = fwy + vy * age + ( nd.DirX) * ((Water_Hash01(ds, 8u) - 0.5f) * 0.45f * cell_lep_f);
			float const wz = nd.FootZ + 12.0f + vz0 * age - 0.5f * g * age * age;
			if (wz < nd.FootZ - 12.0f) continue;
			float const vz = vz0 - g * age;
			float psx = 0.0f, psy = 0.0f;
			project_xy(wx, wy, wz, psx, psy);
			float const vsx = (vx - vy) * scale_x;
			float const vsy = (vx + vy) * scale_y - vz * zpix_eff;
			float const vlen = std::max(std::hypot(vsx, vsy), 1.0f);
			float const slen = std::clamp(vlen * 0.042f, 3.0f, 14.0f);
			float const dhw = 1.2f + 0.9f * Water_Hash01(ds, 7u);
			float const arc_fade = std::clamp(age01 / 0.12f, 0.0f, 1.0f) * std::clamp((1.0f - age01) / 0.30f, 0.0f, 1.0f);
			float const alpha = std::clamp(arc_fade * (0.34f + 0.18f * std::min(wet_vigor - 1.0f, 0.9f)), 0.0f, 0.62f);
			float const k0_drop = depth_key(wx, wy, 6.0f);
			float const k3_drop = pack_kind(2, Water_Hash01(ds, 9u));
			emit_streak(Water.SprayVerts, psx, psy, psx - (vsx / vlen) * slen, psy - (vsy / vlen) * slen,
				k0_drop, dhw, k3_drop, base_r, base_g, base_b, alpha);
		}
	}

	// Multiphase 3D water impact splashes sorted NW -> SE for crisp painter's layering:
	// Per impact: Kind 6 (subsurface cavity/bubble dome) -> Kind 4 back-half (3D milk-crown/skirt)
	//          -> Kind 5 (Worthington spire / towering artillery column) -> Kind 4 front-half
	//          -> Kind 3 (shock-mist / shallow silt puff) in FallVerts; Kind 2 droplets in SprayVerts.
	std::vector<int> emit_order;
	emit_order.reserve(size_t(Water.ImpactCount));
	for (int k = 0; k < Water.ImpactCount; ++k) {
		emit_order.push_back(k);
	}
	std::sort(emit_order.begin(), emit_order.end(), [](int a, int b) {
		return (Water.Impacts[a].WX + Water.Impacts[a].WY) < (Water.Impacts[b].WX + Water.Impacts[b].WY);
	});

	// Pure neutral cool white-blue splash droplet tint (zero green drift!) + warm earthy ochre shallow mud tint.
	float const splash_r = std::clamp(0.88f * amb_base + Water.StormTint[0] * Water.Flash * 0.32f, 0.18f, 0.96f);
	float const splash_g = std::clamp(0.93f * amb_base + Water.StormTint[1] * Water.Flash * 0.32f, 0.22f, 0.98f);
	float const splash_b = std::clamp(0.99f * amb_base + Water.StormTint[2] * Water.Flash * 0.32f, 0.28f, 1.00f);
	float const mud_base_r = std::clamp((Water.SnowTheatre ? (Water.BedTint[0] * 0.80f + 0.18f) : (Water.BedTint[0] * 1.55f + 0.22f)) * amb_base, 0.12f, 0.90f);
	float const mud_base_g = std::clamp((Water.SnowTheatre ? (Water.BedTint[1] * 0.80f + 0.18f) : (Water.BedTint[1] * 1.15f + 0.11f)) * amb_base, 0.10f, 0.72f);
	float const mud_base_b = std::clamp((Water.SnowTheatre ? (Water.BedTint[2] * 0.84f + 0.20f) : (Water.BedTint[2] * 0.62f + 0.02f)) * amb_base, 0.05f, 0.46f);

	for (int idx_e : emit_order) {
		WaterImpact const & imp = Water.Impacts[idx_e];
		if (imp.MaxAge <= 0.0f || imp.Age >= imp.MaxAge) continue;
		float const gz = imp.WZ;
		if (!ignore_shroud) {
			Coord const cc(int(imp.WX), int(imp.WY), int(gz));
			if (Map.Is_Shrouded_Apparent(cc) || Map.Is_Fogged_Apparent(cc)) continue;
		}
		float csx = 0.0f, csy = 0.0f;
		project_xy(imp.WX, imp.WY, gz, csx, csy);
		if (world_w > 0.0f && world_h > 0.0f
			&& (csx < -360.0f || csx > world_w + 360.0f || csy < -360.0f || csy > world_h + 360.0f)) {
			continue;
		}

		uint32_t const iseed = imp.Seed;
		float const seed_f = float(iseed & 1023u) * 0.37f;
		float const silt_k = std::clamp(imp.SiltK, 0.0f, 0.98f);
		float const skew_len = std::hypot(imp.SkewCellX, imp.SkewCellY);
		float const skew_dx = (skew_len > 1.0e-4f) ? (imp.SkewCellX / skew_len) : 0.0f;
		float const skew_dy = (skew_len > 1.0e-4f) ? (imp.SkewCellY / skew_len) : 0.0f;
		float skew_gx = 0.0f, skew_gy = 0.0f;
		WaterPhysics::Cell_To_Ground_Flow(imp.SkewCellX, imp.SkewCellY, skew_gx, skew_gy);

		float jet_mul = 1.0f, spread_mul = 1.0f, elev_mul = 1.0f, mud_chk = 0.0f, wave_c_chk = 1.0f;
		WaterPhysics::Impact_Shallow_Factors(imp.DepthCells, std::clamp((imp.Strength - 0.15f) / 1.85f, 0.0f, 1.0f),
			jet_mul, spread_mul, elev_mul, mud_chk, wave_c_chk);
		(void)jet_mul;
		(void)mud_chk;
		(void)wave_c_chk;

		float const drop_r = std::lerp(splash_r, mud_base_r, silt_k * 0.92f);
		float const drop_g = std::lerp(splash_g, mud_base_g, silt_k * 0.92f);
		float const drop_b = std::lerp(splash_b, mud_base_b, silt_k * 0.92f);

		// ---- Kind 6: Subsurface Cavity / Buoyant Bubble Plume & Boiling Foam Collar ----
		float const collar_end = std::max(imp.TCollapse + 0.35f, imp.BubbleStart + imp.BubbleDur);
		bool const want_collar = (imp.Regime != WATER_IMP_SMALL_ARMS) || (silt_k > 0.20f) || (imp.Age < 0.28f);
		if (want_collar && collar_end > 0.05f && imp.Age < collar_end) {
			float const c_age01 = std::clamp(imp.Age / collar_end, 0.0f, 1.0f);
			float const coll01 = std::clamp((imp.Age / std::max(imp.TCollapse, 0.06f)) * 0.5f, 0.0f, 1.0f);
			float const b_tau = (imp.BubbleDur > 0.01f && imp.Age > imp.BubbleStart)
				? std::clamp((imp.Age - imp.BubbleStart) / imp.BubbleDur, 0.0f, 1.0f) : 0.0f;
			float const base_rad_lep = (imp.BubbleRadius > 1.0f)
				? std::lerp(std::max(imp.FootprintLep * 1.25f, 22.0f), imp.BubbleRadius * (1.0f + 0.55f * std::sqrt(b_tau)), std::max(coll01, b_tau))
				: std::max(imp.FootprintLep * (1.15f + 0.95f * std::sqrt(c_age01)), 18.0f);
			float const rx = std::max(base_rad_lep * rad_per_lep, 8.0f);
			float const ry = rx * 0.50f;
			float const c_env = WaterPhysics::Impact_Smoothstep(0.0f, 0.05f, c_age01)
				* (1.0f - WaterPhysics::Impact_Smoothstep(0.64f, 1.0f, c_age01));
			float const reg_a = (imp.Regime == WATER_IMP_HEAVY) ? 0.94f
				: ((imp.Regime == WATER_IMP_BLUFF) ? 0.90f
				: ((imp.Regime == WATER_IMP_SMALL_ARMS) ? 0.68f : 0.86f));
			float const k0_col = depth_key(imp.WX, imp.WY, 2.5f);
			float const k3_col = pack_kind(6, silt_k);
			emit_billboard(Water.FallVerts, csx, csy, rx, ry, k0_col, c_age01, seed_f, k3_col,
				coll01, skew_gx, skew_gy, c_env * reg_a);
			if (imp.Regime != WATER_IMP_SMALL_ARMS) {
				// Wider outer buoyant bubble dome halo during post-collapse bloom.
				float const halo_env = WaterPhysics::Impact_Smoothstep(0.12f, 0.36f, c_age01)
					* (1.0f - WaterPhysics::Impact_Smoothstep(0.68f, 1.0f, c_age01));
				if (halo_env > 0.02f) {
					float const hrx = rx * ((imp.Regime == WATER_IMP_ORDNANCE) ? 1.38f : 1.54f);
					float const ha = (imp.Regime == WATER_IMP_ORDNANCE) ? 0.48f : 0.60f;
					emit_billboard(Water.FallVerts, csx, csy, hrx, hrx * 0.50f,
						depth_key(imp.WX, imp.WY, 2.0f), c_age01, seed_f + 13.7f, k3_col,
						std::max(coll01, 0.68f), skew_gx, skew_gy, halo_env * reg_a * ha);
				}
			}
		}

		// Compute Stage 1 crown & Stage 2 Worthington spire states once.
		float cr_r = 0.0f, cr_h = 0.0f, cr_cusp = 0.0f;
		WaterPhysics::Impact_Crown_State(imp.Age, imp.CrownDur, imp.FootprintLep, imp.Radius, imp.CrownMaxH,
			cr_r, cr_h, cr_cusp);
		float jt_h = 0.0f, jt_r = 0.0f, jt_apical = 0.0f;
		WaterPhysics::Impact_Worthington_State(imp.Age, imp.TCollapse, imp.JetDur, imp.JetMaxH, imp.JetRadius,
			jt_h, jt_r, jt_apical);

		bool const draw_crown = (cr_h > 3.0f && imp.CrownDur > 0.01f && imp.Age < imp.CrownDur);
		float const cr_age01 = draw_crown ? std::clamp(imp.Age / imp.CrownDur, 0.0f, 1.0f) : 1.0f;
		int const cr_segs = (imp.Regime == WATER_IMP_SMALL_ARMS) ? 8 : 12;
		float const cr_alpha = draw_crown
			? (WaterPhysics::Impact_Smoothstep(0.0f, 0.06f, cr_age01)
				* (1.0f - WaterPhysics::Impact_Smoothstep(0.70f, 1.0f, cr_age01))
				* ((imp.Regime == WATER_IMP_SMALL_ARMS) ? 0.88f : ((imp.Regime == WATER_IMP_HEAVY) ? 0.96f : 0.92f)))
			: 0.0f;
		float const tan_flare = std::tan(std::clamp(imp.FlareRad * (0.64f + 0.50f * cr_age01), 0.16f, 1.20f));
		float const tan_tilt = std::tan(std::clamp(imp.AxisTiltRad, 0.0f, 0.78f));
		float const k3_crown = pack_kind(4, silt_k);
		float const phase_off = Water_Hash01(iseed, 11u) * 6.2831853f;
		float const cusp_rad_total = 6.2831853f * float(std::max(imp.CuspCount, 3));
		static constexpr float V_RING[3] = { 0.0f, 0.50f, 1.0f };

		float const az_min = (imp.Regime == WATER_IMP_SMALL_ARMS && skew_len > 0.12f) ? 0.14f : 0.28f;
		float const ir_ph1 = Water_Hash01(iseed, 23u) * 6.2831853f;
		float const ir_ph2 = Water_Hash01(iseed, 29u) * 6.2831853f;

		auto emit_crown_half = [&](bool front_half) {
			if (!draw_crown || cr_alpha <= 0.01f) return;
			float const facing = front_half ? 1.0f : 0.0f;
			for (int si = 0; si < cr_segs; ++si) {
				float const f0 = float(si) / float(cr_segs);
				float const f1 = float(si + 1) / float(cr_segs);
				float const th0 = f0 * 6.2831853f + phase_off;
				float const th1 = f1 * 6.2831853f + phase_off;
				float const th_m = 0.5f * (th0 + th1);
				// In isometric view, (wx + wy) increases toward the camera (SE = front, NW = back).
				bool const seg_front = (std::cos(th_m) + std::sin(th_m)) >= 0.0f;
				if (seg_front != front_half) continue;

				float const c0 = std::cos(th0), s0 = std::sin(th0);
				float const c1 = std::cos(th1), s1 = std::sin(th1);
				float const dot0 = (skew_len > 1.0e-4f) ? (c0 * skew_dx + s0 * skew_dy) : 0.0f;
				float const dot1 = (skew_len > 1.0e-4f) ? (c1 * skew_dx + s1 * skew_dy) : 0.0f;
				// Organic low-frequency circumference irregularity (kills rigid uniform polygon/lotus symmetry).
				float const org0 = 1.0f + 0.11f * std::sin(th0 * 2.0f + ir_ph1) + 0.08f * std::cos(th0 * 3.0f + ir_ph2);
				float const org1 = 1.0f + 0.11f * std::sin(th1 * 2.0f + ir_ph1) + 0.08f * std::cos(th1 * 3.0f + ir_ph2);
				float const az0 = std::clamp(1.0f + imp.AzSkew * dot0, az_min, 1.85f) * org0;
				float const az1 = std::clamp(1.0f + imp.AzSkew * dot1, az_min, 1.85f) * org1;
				float const h0 = cr_h * az0;
				float const h1 = cr_h * az1;
				float const u0 = f0 * cusp_rad_total;
				float const u1 = f1 * cusp_rad_total;
				float n0gx = 0.0f, n0gy = 0.0f, n1gx = 0.0f, n1gy = 0.0f;
				WaterPhysics::Cell_To_Ground_Flow(c0, s0, n0gx, n0gy);
				WaterPhysics::Cell_To_Ground_Flow(c1, s1, n1gx, n1gy);

				auto make_cv = [&](float ca, float sa, float hl, float uu, float vv, float ngx, float ngy, float org) -> WaterVert {
					float const r_base_o = cr_r * (0.94f + 0.06f * org);
					float const r_rim = r_base_o + hl * tan_flare;
					float const rv = r_base_o + (r_rim - r_base_o) * std::pow(vv, 1.35f);
					float const lean = tan_tilt * hl * vv;
					float const wdrift = imp.Age * 0.16f * vv;
					float const vx_w = imp.WX + ca * rv + skew_dx * lean + wd_x * wdrift;
					float const vy_w = imp.WY + sa * rv + skew_dy * lean + wd_y * wdrift;
					float const vz_w = gz + hl * vv;
					float psx = 0.0f, psy = 0.0f;
					project_xy(vx_w, vy_w, vz_w, psx, psy);
					float const k0 = depth_key(vx_w, vy_w, 2.0f + 3.0f * vv);
					return WaterVert{ psx, psy, uu, vv, k0, cr_age01, seed_f, k3_crown,
						ngx, ngy, facing, cr_alpha };
				};
				for (int ri = 0; ri < 2; ++ri) {
					float const vA = V_RING[ri];
					float const vB = V_RING[ri + 1];
					push_quad(Water.FallVerts,
						make_cv(c0, s0, h0, u0, vA, n0gx, n0gy, org0),
						make_cv(c1, s1, h1, u1, vA, n1gx, n1gy, org1),
						make_cv(c1, s1, h1, u1, vB, n1gx, n1gy, org1),
						make_cv(c0, s0, h0, u0, vB, n0gx, n0gy, org0));
				}
			}
		};

		// ---- Kind 4 back-half (farther NW half of 3D Edgerton milk-crown / skirt) ----
		emit_crown_half(false);

		// ---- Kind 5: Sculpted Worthington Spire / Multi-Lobe Towering Artillery Geyser / Broad Bluff Boil ----
		float const min_jet_h = (imp.Regime == WATER_IMP_SMALL_ARMS) ? 8.0f : 6.0f;
		if (jt_h >= min_jet_h && imp.JetDur > 0.01f) {
			float const jet_age = imp.Age - imp.TCollapse;
			float const tau_j = std::clamp(jet_age / imp.JetDur, 0.0f, 1.0f);
			float const collapse_k = WaterPhysics::Impact_Smoothstep(0.36f, 0.92f, tau_j);
			float const col_style = (imp.Regime == WATER_IMP_SMALL_ARMS) ? 0.32f
				: ((imp.Regime == WATER_IMP_ORDNANCE) ? 0.44f
				: ((imp.Regime == WATER_IMP_BLUFF) ? 0.82f : 0.92f));
			float const backlit_b = ((imp.Regime == WATER_IMP_ORDNANCE || imp.Regime == WATER_IMP_SMALL_ARMS) ? 0.92f : 0.72f)
				* (1.0f - 0.65f * silt_k);
			float const jt_alpha = WaterPhysics::Impact_Smoothstep(0.0f, 0.08f, tau_j)
				* (1.0f - WaterPhysics::Impact_Smoothstep(0.76f, 1.0f, tau_j))
				* ((imp.Regime == WATER_IMP_SMALL_ARMS) ? 0.86f : 0.97f);
			float const lean_k = (imp.Regime == WATER_IMP_HEAVY) ? 0.14f
				: ((imp.Regime == WATER_IMP_SMALL_ARMS) ? 0.58f : 0.24f);
			int const n_vsegs = (imp.Regime == WATER_IMP_SMALL_ARMS) ? 3
				: ((imp.Regime == WATER_IMP_HEAVY) ? 6 : ((imp.Regime == WATER_IMP_BLUFF) ? 4 : 5));
			float const k3_jet = pack_kind(5, silt_k);

			auto emit_column_strip = [&](int segs, float base_ox, float base_oy, float flare_dx, float flare_dy,
				float flare_lep, float height_mul, float width_mul, float style_val,
				float coll_val, float alpha_val, float seed_off) {
				if (alpha_val <= 0.01f) return;
				float const h_use = jt_h * height_mul;
				auto eval_row = [&](float vv, WaterVert & outL, WaterVert & outR) {
					float const lean = lean_k * tan_tilt * h_use * vv;
					float const fl = flare_lep * std::pow(vv, 1.15f);
					float const wx = imp.WX + base_ox + flare_dx * fl + skew_dx * lean + wd_x * (jet_age * 0.22f * vv * vv);
					float const wy = imp.WY + base_oy + flare_dy * fl + skew_dy * lean + wd_y * (jet_age * 0.22f * vv * vv);
					float const wz = gz + h_use * vv;
					float psx = 0.0f, psy = 0.0f;
					project_xy(wx, wy, wz, psx, psy);
					float prof_r = 1.0f;
					if (imp.Regime == WATER_IMP_HEAVY) {
						prof_r = 0.68f * std::exp(-3.4f * vv) + (1.0f - 0.36f * vv)
							+ 0.28f * WaterPhysics::Impact_Smoothstep(0.38f, 0.95f, vv) * tau_j;
					} else if (imp.Regime == WATER_IMP_BLUFF) {
						prof_r = 0.58f * std::exp(-3.0f * vv) + (1.0f - 0.44f * vv);
					} else {
						float const ap = (vv - 0.90f) / 0.10f;
						prof_r = 0.62f * std::exp(-4.0f * vv) + (1.0f - 0.62f * vv)
							+ 0.20f * std::exp(-(ap * ap)) * (1.0f - tau_j);
					}
					float const hw_px = std::max(jt_r * prof_r * width_mul * rad_per_lep, 3.0f);
					float const k0 = depth_key(wx, wy, 4.0f + 2.5f * vv);
					outL = WaterVert{ psx - hw_px, psy, -1.0f, vv, k0, tau_j, seed_f + seed_off, k3_jet,
						style_val, coll_val, backlit_b, alpha_val };
					outR = WaterVert{ psx + hw_px, psy,  1.0f, vv, k0, tau_j, seed_f + seed_off, k3_jet,
						style_val, coll_val, backlit_b, alpha_val };
				};
				WaterVert prevL{}, prevR{}, curL{}, curR{};
				eval_row(0.0f, prevL, prevR);
				for (int vi = 1; vi <= segs; ++vi) {
					float const vv = float(vi) / float(segs);
					eval_row(vv, curL, curR);
					push_quad(Water.FallVerts, prevL, prevR, curR, curL);
					prevL = curL;
					prevR = curR;
				}
			};

			// Multi-lobe billowing spray sheets sorted NW -> SE around the central column for true 3D geyser mass.
			struct JetLobe {
				int Segs;
				float Ox, Oy, Fdx, Fdy, FlareLep, HMul, WMul, Style, Coll, Alpha, SeedOff;
				float SortKey;
			};
			JetLobe lobes[6]{};
			int n_lobes = 0;
			lobes[n_lobes++] = JetLobe{ n_vsegs, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f,
				col_style, collapse_k, jt_alpha, 0.0f, 0.0f };

			if (imp.Regime == WATER_IMP_HEAVY) {
				// 3 angled billowing flanking spray lobes + outer falling gravity-curtain rain-down skirt!
				static constexpr float LOBE_H[3] = { 0.76f, 0.68f, 0.60f };
				static constexpr float LOBE_W[3] = { 0.78f, 0.74f, 0.70f };
				for (int li = 0; li < 3; ++li) {
					float const ang = phase_off + float(li) * 2.0943951f + 0.35f;
					float const ca = std::cos(ang), sa = std::sin(ang);
					float const off = jt_r * 0.58f;
					float const ox = ca * off, oy = sa * off;
					lobes[n_lobes++] = JetLobe{ 4, ox, oy, ca, sa, jt_h * 0.30f, LOBE_H[li], LOBE_W[li],
						0.94f, std::clamp(collapse_k * 1.08f, 0.0f, 1.0f), jt_alpha * 0.86f,
						11.3f * float(li + 1), ox + oy };
				}
				if (tau_j > 0.20f) {
					float const sk_env = WaterPhysics::Impact_Smoothstep(0.20f, 0.42f, tau_j)
						* (1.0f - WaterPhysics::Impact_Smoothstep(0.76f, 1.0f, tau_j));
					lobes[n_lobes++] = JetLobe{ 4, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.86f, 1.65f + 0.35f * collapse_k,
						0.96f, std::clamp(collapse_k * 1.15f + 0.20f, 0.0f, 1.0f), sk_env * 0.76f, 47.9f, 4.0f };
				}
			} else if (imp.Regime == WATER_IMP_ORDNANCE) {
				// 2 angled flanking splash-sheet plumes flanking the central Worthington spire.
				float const fl_env = WaterPhysics::Impact_Smoothstep(0.04f, 0.20f, tau_j)
					* (1.0f - WaterPhysics::Impact_Smoothstep(0.62f, 0.92f, tau_j));
				if (fl_env > 0.02f) {
					for (int li = 0; li < 2; ++li) {
						float const ang = phase_off + float(li) * 3.1415926f + 0.55f;
						float const ca = std::cos(ang), sa = std::sin(ang);
						float const off = jt_r * 0.55f;
						float const ox = ca * off, oy = sa * off;
						lobes[n_lobes++] = JetLobe{ 4, ox, oy, ca, sa, jt_h * 0.26f, 0.64f - 0.08f * float(li), 0.74f,
							0.58f, collapse_k, fl_env * 0.78f, 17.1f * float(li + 1), ox + oy };
					}
				}
			} else if (imp.Regime == WATER_IMP_BLUFF) {
				// 2 broad rolling rebound-boil shoulders giving heavy bluff-body width.
				for (int li = 0; li < 2; ++li) {
					float const ang = phase_off + float(li) * 3.1415926f + 0.40f;
					float const ca = std::cos(ang), sa = std::sin(ang);
					float const off = jt_r * 0.62f;
					float const ox = ca * off, oy = sa * off;
					lobes[n_lobes++] = JetLobe{ 3, ox, oy, ca, sa, jt_h * 0.28f, 0.72f - 0.06f * float(li), 0.80f,
						0.86f, collapse_k, jt_alpha * 0.84f, 23.7f * float(li + 1), ox + oy };
				}
			}

			std::sort(lobes, lobes + n_lobes, [](JetLobe const & a, JetLobe const & b) {
				return a.SortKey < b.SortKey;
			});
			for (int li = 0; li < n_lobes; ++li) {
				JetLobe const & lb = lobes[li];
				emit_column_strip(lb.Segs, lb.Ox, lb.Oy, lb.Fdx, lb.Fdy, lb.FlareLep,
					lb.HMul, lb.WMul, lb.Style, lb.Coll, lb.Alpha, lb.SeedOff);
			}
		}

		// ---- Kind 4 front-half (closer SE half of 3D Edgerton milk-crown / skirt) ----
		emit_crown_half(true);

		// ---- Kind 3: Impact Shock-Mist / Base-Surge Collar & Shallow Silt Plume ----
		int const num_mist = (imp.Regime == WATER_IMP_SMALL_ARMS) ? ((silt_k > 0.18f) ? 2 : 0)
			: ((imp.Regime == WATER_IMP_HEAVY) ? 4 : 2);
		float const mist_dur = (imp.Regime == WATER_IMP_HEAVY) ? 1.95f
			: ((imp.Regime == WATER_IMP_BLUFF) ? 1.50f : ((imp.Regime == WATER_IMP_SMALL_ARMS) ? 0.50f : 1.20f));
		if (num_mist > 0 && imp.Age < mist_dur) {
			float const m_age01 = std::clamp(imp.Age / mist_dur, 0.0f, 1.0f);
			float const k3_mist = pack_kind(3, silt_k);
			for (int mi = 0; mi < num_mist; ++mi) {
				uint32_t const ms = iseed + uint32_t(mi) * 6151u;
				float const mang = (float(mi) / float(num_mist)) * 6.2831853f + Water_Hash01(ms, 1u) * 1.1f;
				// Keep SmallArms shallow silt tight and skewed downrange (away from shore bank!).
				float const m_rad_out = ((imp.Regime == WATER_IMP_HEAVY) ? (58.0f + 175.0f * std::sqrt(m_age01))
					: ((imp.Regime == WATER_IMP_SMALL_ARMS) ? (6.0f + 14.0f * std::sqrt(m_age01))
					: (20.0f + 60.0f * std::sqrt(m_age01)))) * spread_mul;
				float const mwx = imp.WX + std::cos(mang) * m_rad_out + skew_dx * (m_rad_out * 0.48f) + wd_x * (imp.Age * 0.28f);
				float const mwy = imp.WY + std::sin(mang) * m_rad_out + skew_dy * (m_rad_out * 0.48f) + wd_y * (imp.Age * 0.28f);
				float const mwz = gz + (10.0f + m_age01 * ((imp.Regime == WATER_IMP_HEAVY) ? 115.0f
					: ((imp.Regime == WATER_IMP_SMALL_ARMS) ? 26.0f : 56.0f)) * elev_mul);
				float msx = 0.0f, msy = 0.0f;
				project_xy(mwx, mwy, mwz, msx, msy);
				float const rad_px = ((imp.Regime == WATER_IMP_HEAVY) ? (30.0f + 50.0f * m_age01)
					: ((imp.Regime == WATER_IMP_SMALL_ARMS) ? (9.0f + 12.0f * m_age01) : (18.0f + 32.0f * m_age01)))
					* (0.78f + 0.30f * std::min(imp.Strength, 1.8f));
				float const m_alpha = std::min(mist_cap * ((imp.Regime == WATER_IMP_HEAVY) ? 1.65f : 1.25f),
					(Water.Night > 0.5f) ? 0.16f : 0.36f) * (1.0f - m_age01);
				emit_billboard(Water.FallVerts, msx, msy, rad_px, rad_px * 0.68f,
					depth_key(mwx, mwy, 9.0f), m_age01, seed_f + float(mi) * 9.37f, k3_mist,
					drop_r, drop_g, drop_b, m_alpha);
			}
		}

		// ---- Kind 2: Anisotropic Shutter-Blurred Ballistic Droplet Beads (Rim + Apical + Rain-Down) ----
		int const n_rim = (imp.Regime == WATER_IMP_SMALL_ARMS) ? 12
			: ((imp.Regime == WATER_IMP_HEAVY) ? 20 : 18);
		int const n_apical = (imp.Regime == WATER_IMP_SMALL_ARMS || imp.JetMaxH < 32.0f) ? 0
			: ((imp.Regime == WATER_IMP_HEAVY) ? 26 : 10);
		float const tau_rim = (imp.Regime == WATER_IMP_SMALL_ARMS) ? 0.55f
			: ((imp.Regime == WATER_IMP_BLUFF) ? 1.55f : ((imp.Regime == WATER_IMP_HEAVY) ? 1.15f : 0.90f));
		float const tau_apical = (imp.Regime == WATER_IMP_HEAVY) ? 1.45f
			: ((imp.Regime == WATER_IMP_BLUFF) ? 1.55f : 1.25f);
		float const s_drop = std::pow(std::clamp(imp.Strength, 0.25f, 2.2f), 0.38f);

		auto emit_drop = [&](uint32_t ds, float t_launch, float x0, float y0, float z0,
			float vx0, float vy0, float vz0, float drag_tau, float hw_base, float alpha_mul, float bead_param) {
			float const dt_d = imp.Age - t_launch;
			if (dt_d <= 0.004f || dt_d > 2.3f) return;
			float dx = 0.0f, dy = 0.0f, dz = 0.0f, vx = 0.0f, vy = 0.0f, vz = 0.0f;
			WaterPhysics::Impact_Drag_Ballistic(dt_d, vx0, vy0, vz0, wd_x * 0.55f, wd_y * 0.55f, drag_tau,
				dx, dy, dz, vx, vy, vz);
			float const wx = x0 + dx;
			float const wy = y0 + dy;
			float const wz = z0 + dz;
			if (wz < gz - 10.0f) return;
			float psx = 0.0f, psy = 0.0f;
			project_xy(wx, wy, wz, psx, psy);
			float const vsx = (vx - vy) * scale_x;
			float const vsy = (vx + vy) * scale_y - vz * zpix_eff;
			float const vlen = std::max(std::hypot(vsx, vsy), 1.0f);
			float const slen = std::clamp(vlen * 0.048f, 3.8f, 20.0f);
			float const life_est = std::max(2.0f * std::max(vz0, 80.0f) / WaterPhysics::GRAVITY_LEP_S2, 0.28f);
			float const dage01 = std::clamp(dt_d / life_est, 0.0f, 1.0f);
			float const a = std::clamp(WaterPhysics::Impact_Smoothstep(0.0f, 0.06f, dage01)
				* (1.0f - WaterPhysics::Impact_Smoothstep(0.74f, 1.0f, dage01)) * alpha_mul, 0.0f, 0.96f);
			float const k0 = depth_key(wx, wy, 8.0f);
			float const k3 = pack_kind(2, bead_param);
			(void)ds;
			emit_streak(Water.SprayVerts, psx, psy, psx - (vsx / vlen) * slen, psy - (vsy / vlen) * slen,
				k0, hw_base, k3, drop_r, drop_g, drop_b, a);
		};

		// Population 1: Crown rim-cusp pinch-off beads.
		for (int di = 0; di < n_rim; ++di) {
			uint32_t const ds = iseed + uint32_t(di) * 3571u + 17u;
			float const t_launch = imp.CrownDur * (0.03f + 0.24f * Water_Hash01(ds, 1u));
			if (imp.Age <= t_launch) continue;
			float const ang = (float(di) / float(n_rim)) * 6.2831853f + (Water_Hash01(ds, 2u) - 0.5f) * 0.42f + phase_off;
			float const ca = std::cos(ang), sa = std::sin(ang);
			float const d_dot = (skew_len > 1.0e-4f) ? (ca * skew_dx + sa * skew_dy) : 0.0f;
			float const az = std::clamp(1.0f + imp.AzSkew * d_dot, 0.30f, 1.85f);
			float lr = 0.0f, lh = 0.0f, lc = 0.0f;
			WaterPhysics::Impact_Crown_State(t_launch, imp.CrownDur, imp.FootprintLep, imp.Radius, imp.CrownMaxH, lr, lh, lc);
			float const x0 = imp.WX + ca * (lr + lh * tan_flare * 0.7f);
			float const y0 = imp.WY + sa * (lr + lh * tan_flare * 0.7f);
			float const z0 = gz + 6.0f + lh * az * 0.75f;
			float const vh_base = ((imp.Regime == WATER_IMP_SMALL_ARMS) ? (72.0f + 108.0f * Water_Hash01(ds, 3u))
				: ((imp.Regime == WATER_IMP_HEAVY) ? (145.0f + 235.0f * Water_Hash01(ds, 3u))
				: (100.0f + 175.0f * Water_Hash01(ds, 3u)))) * s_drop * spread_mul * az;
			float const vz_base = ((imp.Regime == WATER_IMP_SMALL_ARMS) ? (220.0f + 205.0f * Water_Hash01(ds, 4u))
				: ((imp.Regime == WATER_IMP_HEAVY) ? (350.0f + 330.0f * Water_Hash01(ds, 4u))
				: ((imp.Regime == WATER_IMP_BLUFF) ? (220.0f + 225.0f * Water_Hash01(ds, 4u))
				: (280.0f + 260.0f * Water_Hash01(ds, 4u))))) * s_drop * elev_mul * (0.72f + 0.32f * az);
			float const vx0 = ca * vh_base + skew_dx * (vh_base * 0.56f * skew_len);
			float const vy0 = sa * vh_base + skew_dy * (vh_base * 0.56f * skew_len);
			float const hw = (imp.Regime == WATER_IMP_SMALL_ARMS) ? (0.72f + 0.38f * Water_Hash01(ds, 5u))
				: ((imp.Regime == WATER_IMP_BLUFF) ? (0.98f + 0.58f * Water_Hash01(ds, 5u))
				: (0.86f + 0.48f * Water_Hash01(ds, 5u)));
			emit_drop(ds, t_launch, x0, y0, z0, vx0, vy0, vz_base, tau_rim, hw, 0.92f, Water_Hash01(ds, 6u));
		}

		// Population 2: Apical Worthington pinch-off drops & heavy gravity-curtain rain-down beads.
		for (int ai = 0; ai < n_apical; ++ai) {
			uint32_t const ds = iseed + uint32_t(ai) * 5381u + 997u;
			bool const is_curtain = (imp.Regime == WATER_IMP_HEAVY && ai >= 12);
			float const t_launch = imp.TCollapse + imp.JetDur * (is_curtain
				? (0.30f + 0.44f * Water_Hash01(ds, 1u))
				: (0.12f + 0.30f * Water_Hash01(ds, 1u)));
			if (imp.Age <= t_launch) continue;
			float lh = 0.0f, lr = 0.0f, la = 0.0f;
			WaterPhysics::Impact_Worthington_State(t_launch, imp.TCollapse, imp.JetDur, imp.JetMaxH, imp.JetRadius, lh, lr, la);
			float const ang = Water_Hash01(ds, 2u) * 6.2831853f;
			float const ca = std::cos(ang), sa = std::sin(ang);
			float const r_off = lr * (is_curtain ? (0.65f + 0.95f * Water_Hash01(ds, 3u)) : (0.18f + 0.52f * Water_Hash01(ds, 3u)));
			float const x0 = imp.WX + ca * r_off + skew_dx * (tan_tilt * lh * 0.22f);
			float const y0 = imp.WY + sa * r_off + skew_dy * (tan_tilt * lh * 0.22f);
			float const z0 = gz + lh * (is_curtain ? (0.45f + 0.48f * Water_Hash01(ds, 4u)) : (0.80f + 0.18f * Water_Hash01(ds, 4u)));
			float const vh0 = (is_curtain ? (105.0f + 185.0f * Water_Hash01(ds, 5u)) : (45.0f + 110.0f * Water_Hash01(ds, 5u))) * s_drop * spread_mul;
			float const vz0 = (is_curtain ? (70.0f + 195.0f * Water_Hash01(ds, 6u))
				: ((imp.Regime == WATER_IMP_HEAVY) ? (240.0f + 320.0f * Water_Hash01(ds, 6u))
				: (165.0f + 225.0f * Water_Hash01(ds, 6u)))) * s_drop * elev_mul;
			float const hw = (imp.Regime == WATER_IMP_BLUFF || imp.Regime == WATER_IMP_HEAVY)
				? (0.98f + 0.58f * Water_Hash01(ds, 7u)) : (0.82f + 0.46f * Water_Hash01(ds, 7u));
			emit_drop(ds, t_launch, x0, y0, z0, ca * vh0, sa * vh0, vz0, tau_apical, hw, 0.94f,
				std::clamp(0.45f + 0.50f * jt_apical, 0.0f, 0.98f));
		}
	}
}


void Film_Sample(int sample)
{
	FilmBehind = 1.0f - float(sample + 1) / float(FilmSamples);
	char path[300];
	snprintf(path, sizeof(path), "%s%sBURST_%d.BMP", _ShotDir.c_str(), _ShotDir.empty() ? "" : "\\", int(Frame) * FilmSamples + sample);
	Backend_Request_Screenshot(path, 0, 0, 0, 0, 0, 0);
}


static int Surface_Z(Coord const & c)
{
	int z = Map.Get_Height_GL(c);
	Cell const cell = c.As_Cell();
	if (Map.In_Radar(cell) && Map[cell].IsUnderBridge && c.Z >= z + Map[cell].Bridge_Height_Leptons(c) / 2) {
		z += Map[cell].Bridge_Height_Leptons(c);
	}
	return z;
}


struct CloudTime {
	ParticleTypeClass const * Type = nullptr;
	int Born = 0;
	int Seen = 0;
	uint32_t ChainSeed = 0;
	bool HadPred = false;
	bool Taken = false;
	Coord Previous{};
	Coord Current{};

	// Projected heights in pixels, independent of camera and render rate.
	GasSpill From{}, To{};
	int Surface = 0;

	// World-space surface tracking for the 3D fluid solver (smooth uphill climb / downhill cascade).
	float ClimbZPrev = 0.0f;
	float ClimbZ = 0.0f;
	float UpdraftPrev = 0.0f;
	float Updraft = 0.0f;
	float AgeOffset = 0.0f;

	void Follow_Surface(bool born)
	{
		int const z = Surface_Z(Current);
		int const target = Tactical::Z_Lepton_To_Pixel(z);
		From = To;
		// Pass ordinary slope motion through. Keep both layers continuous on reversals.
		if (born || (To.Tail == Surface && To.Front == Surface && std::abs(target - Surface) < 10)) {
			To = {float(target), float(target), 0.0f};
			if (born) From = To;
		} else {
			// The leading edge drops faster than it climbs. The pool drains more slowly uphill.
			float const step = std::clamp(0.32f * (target - To.Front), -6.5f, 4.8f);
			To.Front += step;
			To.Speed = std::abs(step);
			float const gap = To.Front - To.Tail;
			To.Tail += gap * (gap > 0.0f ? 0.084f : 0.11f);
			if (std::abs(To.Front - target) < 0.25f) To.Front = float(target);
			if (To.Front == target && std::abs(To.Tail - target) < 0.25f) To.Tail = float(target);
		}
		Surface = target;
	}
};
static std::unordered_map<int, CloudTime> CloudTimes;


Coord Gas_Previous(int id, Coord const & current)
{
	auto it = CloudTimes.find(id);
	return (it == CloudTimes.end() || it->second.Seen != int(Frame)) ? current : it->second.Previous;
}


int Gas_Age(int id)
{
	auto const it = CloudTimes.find(id);
	return (it != CloudTimes.end() && it->second.Seen == int(Frame)) ? int(Frame) - it->second.Born : 0;
}


bool Gas_Spill(int id, float alpha, GasSpill & spill)
{
	auto const it = CloudTimes.find(id);
	if (it == CloudTimes.end() || it->second.Seen != int(Frame)) return false;
	auto const & c = it->second;
	if (c.From.Front == c.From.Tail && c.To.Front == c.To.Tail) return false;
	spill.Front = c.From.Front + (c.To.Front - c.From.Front) * alpha;
	spill.Tail = c.From.Tail + (c.To.Tail - c.From.Tail) * alpha;
	spill.Speed = c.From.Speed + (c.To.Speed - c.From.Speed) * alpha;
	return true;
}


static void Update_Cover();


void Clear_Gas()
{
	CloudTimes.clear();
	LastGasFrame = -1;
	LastClusterFrame = -1;
	LastChemFrame = -1;
	LastChemAlpha = -1.0f;
	LastChemTacX = INT_MIN;
	LastChemTacY = INT_MIN;
	ChemLookValid = false;
	ChemLookFrame = -1;
	FluidIds.clear();
	Chem = {};
	for (int s = 0; s < ChemFluid::MAX_DOMAINS; ++s) {
		Chem.Domains[s].ResetFluid = true;
		LastVoxFrame[s] = -9999;
		DomainPids[s].clear();
	}
	Clear_Rain();
	Update_Cover();
}


void Capture_Gas()
{
	if (!WeatherStudy && !Plume && !FluidSim) return;
	int const now = int(Frame);
	if (LastGasFrame >= 0 && now == LastGasFrame) return;
	if (LastGasFrame >= 0 && (now < LastGasFrame || now != LastGasFrame + 1)) {
		Clear_Gas();
	}
	LastGasFrame = now;
	LastChemFrame = -1;

	// Track each gas cloud even when off camera, chaining predecessors across 1..4 dead ticks.
	for (int i = 0; i < Particles.Count(); ++i) {
		ParticleClass const * p = Particles[i];
		if (!p || !p->Class || (p->Class->BehavesLike != BEHAVIOR_GAS && p->Class->BehavesLike != BEHAVIOR_WEAKGAS)) continue;
		int const pid = p->Fetch_ID();
		auto it = CloudTimes.find(pid);
		if (it != CloudTimes.end() && it->second.Seen == now) continue;

		bool born = false;
		if (it != CloudTimes.end() && (it->second.Seen != now - 1 || it->second.Type != p->Class)) {
			CloudTimes.erase(it);
			it = CloudTimes.end();
		}

		if (it == CloudTimes.end()) {
			born = true;
			CloudTime fresh{};
			fresh.Type = p->Class;
			fresh.Born = now;
			fresh.Seen = now;
			fresh.ChainSeed = static_cast<uint32_t>(pid);
			fresh.HadPred = false;
			fresh.Taken = false;
			fresh.Previous = p->PositionCoord;
			fresh.Current = p->PositionCoord;

			int index = -1;
			for (int j = 0; j < ParticleTypes.Count(); ++j) {
				if (ParticleTypes[j] == p->Class) {
					index = j;
					break;
				}
			}
			CloudTime * from = nullptr;
			int best = 129;
			if (index >= 0) {
				for (auto & entry : CloudTimes) {
					CloudTime & e = entry.second;
					if (e.Taken || e.Type == nullptr || e.Seen >= now || (now - e.Seen) > 4 || static_cast<int>(e.Type->NextParticle) != index) {
						continue;
					}
					Point3D const off = e.Type->NextParticleOffset;
					int const d = std::abs(e.Current.X + off.X - p->PositionCoord.X)
						+ std::abs(e.Current.Y + off.Y - p->PositionCoord.Y)
						+ std::abs(e.Current.Z + off.Z - p->PositionCoord.Z);
					if (d < best) {
						best = d;
						from = &e;
					}
				}
			}
			if (from != nullptr) {
				from->Taken = true;
				fresh.HadPred = true;
				fresh.Born = from->Born;
				fresh.ChainSeed = from->ChainSeed;
				fresh.ClimbZ = from->ClimbZ;
				fresh.ClimbZPrev = from->ClimbZPrev;
				fresh.Updraft = from->Updraft;
				fresh.UpdraftPrev = from->UpdraftPrev;
				fresh.Surface = from->Surface;
				fresh.From = from->From;
				fresh.To = from->To;
			}
			it = CloudTimes.emplace(pid, fresh).first;
		} else {
			CloudTime & cloud = it->second;
			cloud.Previous = cloud.Current;
			cloud.Current = p->PositionCoord;
			cloud.Seen = now;
		}

		CloudTime & cloud = it->second;
		if (p->Class->BehavesLike == BEHAVIOR_GAS) {
			if (Plume) {
				cloud.Follow_Surface(born && !cloud.HadPred);
			}
			if (FluidSim) {
				float const surf_z = float(Surface_Z(cloud.Current));
				if (born && !cloud.HadPred) {
					cloud.ClimbZ = cloud.ClimbZPrev = surf_z;
					cloud.Updraft = cloud.UpdraftPrev = 0.0f;
				} else {
					cloud.ClimbZPrev = cloud.ClimbZ;
					cloud.UpdraftPrev = cloud.Updraft;
					if (surf_z > cloud.ClimbZ + 90.0f) {
						cloud.ClimbZ = ChemFluid::Climb_Step(cloud.ClimbZ, surf_z, 36.0f);
						cloud.Updraft = std::clamp((surf_z - cloud.ClimbZ) / 260.0f, 0.0f, 1.0f);
					} else if (surf_z < cloud.ClimbZ - 90.0f) {
						cloud.ClimbZ = std::max(surf_z, std::min(cloud.ClimbZ, float(cloud.Current.Z)));
						cloud.Updraft = 0.0f;
					} else {
						cloud.ClimbZ = surf_z;
						cloud.Updraft *= 0.65f;
					}
				}
			}
		}
	}

	std::erase_if(CloudTimes, [now](auto const & entry) {
		int const dead_ticks = now - entry.second.Seen;
		return entry.second.Taken ? (dead_ticks > 1) : (dead_ticks > 4);
	});
}


static void Voxelize_Domain(ChemDomain & dom, int slot)
{
	std::vector<uint8_t> solid(size_t(ChemFluid::NX) * size_t(ChemFluid::NY) * size_t(ChemFluid::NZ), 0u);
	dom.SolidRGBA.assign(size_t(ChemFluid::DOM_W) * size_t(ChemFluid::DOM_H) * 4u, 0u);

	for (int iy = 0; iy < ChemFluid::NY; ++iy) {
		int const cell_y = dom.OriginCellY + (iy >> 1);
		if (cell_y < 0) continue;
		int const wy = cell_y * 256 + (iy & 1) * 128 + 64;
		for (int ix = 0; ix < ChemFluid::NX; ++ix) {
			int const cell_x = dom.OriginCellX + (ix >> 1);
			if (cell_x < 0) continue;
			Cell const cell(cell_x, cell_y);
			if (!Map.In_Radar(cell)) continue;
			int const wx = cell_x * 256 + (ix & 1) * 128 + 64;
			CellClass & tile = Map[cell];
			int const z_gl = tile.Get_Height(Point2D((ix & 1) * 128 + 64, (iy & 1) * 128 + 64));
			bool const has_bridge = tile.IsUnderBridge;
			int const z_deck = has_bridge ? (z_gl + tile.Bridge_Height_Leptons(Coord(wx, wy, z_gl))) : 0;
			int bh = 0;
			if (BuildingClass const * b = tile.Cell_Building();
				b != nullptr && b->Class != nullptr && !b->Considered_Vehicle() && !(b->Class->IsLaserFence && b->LaserFenceFrame >= 8)) {
				bh = std::clamp(int(b->Class->ZHeight), 1, 8) * 200;
			}
			bool const has_wall = tile.Has_Wall_Or_Gate() || tile.Land_Type() == LAND_WALL;

			for (int iz = 0; iz < ChemFluid::NZ; ++iz) {
				float const z_center = (float(dom.OriginLevelZ) + (float(iz) + 0.5f) * 0.5f) * ChemFluid::LEVEL_LEP;
				bool is_solid = (z_center <= float(z_gl));
				if (!is_solid && has_bridge && z_center >= float(z_deck) - 78.0f && z_center <= float(z_deck)) {
					is_solid = true;
				}
				if (!is_solid && bh > 0 && z_center > float(z_gl) && z_center <= float(z_gl + bh)) {
					is_solid = true;
				}
				if (!is_solid && has_wall && z_center > float(z_gl) && z_center <= float(z_gl + 104)) {
					is_solid = true;
				}
				if (is_solid) {
					solid[(size_t(iz) * ChemFluid::NY + size_t(iy)) * ChemFluid::NX + size_t(ix)] = 1u;
				}
			}
		}
	}

	auto sample_s = [&solid](int x, int y, int z) -> float {
		int const cx = std::clamp(x, 0, ChemFluid::NX - 1);
		int const cy = std::clamp(y, 0, ChemFluid::NY - 1);
		int const cz = std::clamp(z, 0, ChemFluid::NZ - 1);
		return float(solid[(size_t(cz) * ChemFluid::NY + size_t(cy)) * ChemFluid::NX + size_t(cx)]);
	};

	for (int iz = 0; iz < ChemFluid::NZ; ++iz) {
		int ox = 0, oy = 0;
		ChemFluid::Atlas_Slice_Origin(0, iz, ox, oy);
		for (int iy = 0; iy < ChemFluid::NY; ++iy) {
			for (int ix = 0; ix < ChemFluid::NX; ++ix) {
				float nx = sample_s(ix - 1, iy, iz) - sample_s(ix + 1, iy, iz);
				float ny = sample_s(ix, iy - 1, iz) - sample_s(ix, iy + 1, iz);
				float nz = sample_s(ix, iy, iz - 1) - sample_s(ix, iy, iz + 1);
				float const len = std::sqrt(nx * nx + ny * ny + nz * nz);
				if (len > 1.0e-4f) {
					nx /= len; ny /= len; nz /= len;
				} else {
					nx = 0.0f; ny = 0.0f; nz = 1.0f;
				}
				uint8_t g = 128, b = 128, a = 255;
				ChemFluid::Vox_Normal_Encode(nx, ny, nz, g, b, a);
				uint8_t const r = solid[(size_t(iz) * ChemFluid::NY + size_t(iy)) * ChemFluid::NX + size_t(ix)] ? 255u : 0u;
				size_t const idx = (size_t(oy + iy) * size_t(ChemFluid::DOM_W) + size_t(ox + ix)) * 4u;
				dom.SolidRGBA[idx + 0] = r;
				dom.SolidRGBA[idx + 1] = g;
				dom.SolidRGBA[idx + 2] = b;
				dom.SolidRGBA[idx + 3] = a;
			}
		}
	}
	dom.SolidVersion++;
	LastVoxFrame[slot] = int(Frame);
}


ChemFrame & Get_Chem_Frame()
{
	return Chem;
}


void Set_Chem_Look(float sun_x, float sun_y, float sun_z,
	float shade_r, float shade_g, float shade_b,
	float base_r, float base_g, float base_b,
	float night_dark)
{
	float const len = std::sqrt(sun_x * sun_x + sun_y * sun_y + sun_z * sun_z);
	if (len > 1.0e-4f) {
		Chem.SunX = sun_x / len;
		Chem.SunY = sun_y / len;
		Chem.SunZ = sun_z / len;
	} else {
		Chem.SunX = -0.60f;
		Chem.SunY = -0.25f;
		Chem.SunZ = 0.76f;
	}
	Chem.ShadeR = shade_r;
	Chem.ShadeG = shade_g;
	Chem.ShadeB = shade_b;
	Chem.BaseR = base_r;
	Chem.BaseG = base_g;
	Chem.BaseB = base_b;
	Chem.NightDarkness = night_dark;
	ChemLookValid = true;
	ChemLookFrame = int(Frame);
}


bool Gas_In_Fluid(int id)
{
	if (!FluidSim || !WeatherStudy) return false;
	if (TacticalMap != nullptr && (LastChemFrame != int(Frame) || LastChemAlpha != RenderInterp::Alpha())) {
		Prepare_Chem_Frame();
	}
	return FluidIds.find(id) != FluidIds.end();
}

namespace {
struct Event {
	Point2D Pixel;
	int Born;
	int Strength;
	bool Charged;
	Coord Place;
};
Event Events[CAPACITY]{};
int Used = 0;
int Start = 0;
int Theatre = 0;
bool Waves = true;
bool WeatherCover = true;
int AnchorX = 0;
int AnchorY = 0;
struct Line { Point2D A, B; int Born, Kind; };
Line Lines[MAX_TRACES]{};
int LineCount = 0;
int Lightning = -9999;
Point2D StrikeAt{};
}

// Reclaim only after the shader fades its contribution to zero.
static void Retire()
{
	int kept = 0;
	for (int i = 0; i < Used; ++i) {
		if (Frame - Events[i].Born < MARK_LIFE * TICKS_PER_SECOND) Events[kept++] = Events[i];
	}
	Used = kept;
	kept = 0;
	for (int i = 0; i < LineCount; ++i) {
		auto const & l = Lines[i];
		float const age = float(Frame - l.Born) / TICKS_PER_SECOND;
		if (age < (l.Kind == 2 ? .74f : l.Kind == 4 ? .48f : .22f)) Lines[kept++] = l;
	}
	LineCount = kept;
}

// Project the wave onto individual cell surfaces. Never span a height discontinuity
// with a triangle. A ray from the epicentre stops at a cliff even if the terrain
// further out returns to the same height.
std::vector<GroundPoint> Wave[CAPACITY];

static bool Reaches(Coord const & start, Cell const & dest)
{
	Coord end(dest);
	int const dx = end.X - start.X, dy = end.Y - start.Y;
	int const steps = 1 + std::max(std::abs(dx), std::abs(dy)) / (CELL_LEPTON / 4);
	int last = Map.Get_Height_GL(start);
	for (int j = 1; j <= steps; ++j) {
		Coord probe(start.X + dx*j/steps, start.Y + dy*j/steps, 0);
		auto const cell = probe.As_Cell();
		if (!Map.In_Radar(cell)) return false;
		auto const & tile = Map[cell];
		if (tile.Is_Tile_Cliff() || tile.IsUnderBridge) return false;
		int const height = tile.Get_Height(probe);
		if (std::abs(height-last) > LEVEL_LEPTON_H*3/4) return false;
		last = height;
	}
	return true;
}

static void Ground_Wave(int i, Coord const & start)
{
	auto & mesh = Wave[i];
	mesh.clear();
	if (!Waves || !(Picture.Mask & 1) || Picture.Pressure[i] < .004f) return;
	auto const origin = start.As_Cell();
	if (!Map.In_Radar(origin) || Map[origin].IsUnderBridge) return;
	float const radius = Picture.Radius[i];
	float const factor = SCALE / Picture.Hits[i].Size;
	int const reach = 1 + int((radius+65)/(33.94f*factor));
	float const start_x = (start.X-start.Y)*(24.0f/CELL_LEPTON);
	float const start_y = (start.X+start.Y)*(12.0f/CELL_LEPTON);
	int const base = Map.Get_Height_GL(start);
	for (int y = origin.Y-reach; y <= origin.Y+reach; ++y) {
		for (int x = origin.X-reach; x <= origin.X+reach; ++x) {
			Cell const c(x,y);
			if (!Map.In_Radar(c)) continue;
			auto const & tile = Map[c];
			if (tile.IsUnderBridge || tile.Is_Tile_Cliff() || tile.Cell_Building()) continue;
			LandType const land = tile.Land_Type();
			if (land == LAND_WATER || land == LAND_ROCK || land == LAND_WALL) continue;
			float const col = (x-y)*24.0f, row = (x+y)*12.0f;
			float const u = (col-start_x)*factor, v = (row+12-start_y)*2*factor;
			float const d = std::sqrt(u*u+v*v);
			if (d > radius+50+25*factor || d < radius*.75f-75-25*factor || !Reaches(start,c)) continue;
			auto point = [&](int a, int b) {
				float const px = col+(a-b)*12.0f, py = row+(a+b)*6.0f;
				int const z = tile.Get_Height(Point2D(std::min(a*128,255),std::min(b*128,255)));
				float const lift = z*(12.0f/LEVEL_LEPTON_H);
				float const height = (z-base)*(12.0f/LEVEL_LEPTON_H);
				float const ox = px-start_x, oy = 2*(py-start_y);
				float const scale = std::sqrt(1.0f+height*height/std::max(1.0f,ox*ox+oy*oy));
				return GroundPoint{px-TacticalMap->TacPixelX, py-TacticalMap->TacPixelY-lift,
					ox*factor*scale, oy*factor*scale, 32768.0f-py+TacticalMap->TacPixelY};
			};
			auto const n=point(0,0), e=point(2,0), s=point(2,2), w=point(0,2);
			if (tile.Ramp == RAMP_NONE) mesh.insert(mesh.end(),{n,e,s,n,s,w});
			else {
				auto const m=point(1,1);
				mesh.insert(mesh.end(),{n,e,m,e,s,m,s,w,m,w,n,m});
			}
		}
	}
}

void Trail(Coord const & from, Coord const & to, int kind)
{
	if (!Theatre || Frame < Start || !TacticalMap) return;
	if (LineCount == MAX_TRACES) return;
	Lines[LineCount++] = { TacticalMap->Coord_To_Pixel_Absolute(from), TacticalMap->Coord_To_Pixel_Absolute(to), int(Frame), kind };
	if (kind < 3 || kind == 4) DebugString("[VFX22] trace frame=%d kind=%d\n", int(Frame), kind);
}

static void Strike(Cell cell)
{
	if (Theatre != 5 || !TacticalMap) return;
	Coord place(cell, LEVEL_LEPTON_H * Map[cell].Height + (Map[cell].IsUnderBridge ? BRIDGE_LEPTON_HEIGHT : 0));
	StrikeAt = TacticalMap->Coord_To_Pixel_Absolute(place);
	Lightning = Frame;
}


void Impact(Coord const & where, int strength)
{
	if (!Theatre || Frame < Start || !TacticalMap) return;
	if (strength < 45) {
		Trail(where, where, 4);
		return;
	}
	Point2D const p = TacticalMap->Coord_To_Pixel_Absolute(where);
	for (int i = Used - 1; i >= 0 && Frame - Events[i].Born <= 2; --i) {
		if (std::abs(p.X - Events[i].Pixel.X) < 22 && std::abs(p.Y - Events[i].Pixel.Y) < 19) {
			Events[i].Strength = std::max(Events[i].Strength, strength);
			return;
		}
	}
	if (Used == CAPACITY) {
		DebugString("[VFX22] skipped extra impact at %d\n", int(Frame));
		return;
	}
	Events[Used++] = { p, int(Frame), strength, Theatre == 5 && Lightning == Frame && p.X == StrikeAt.X && p.Y == StrikeAt.Y, where };
	if (Events[Used-1].Charged) DebugString("[VFX22] charged impact at %d\n", int(Frame));
	DebugString("[VFX22] impact frame=%d cell=%d,%d strength=%d\n", int(Frame), int(where.As_Cell().X), int(where.As_Cell().Y), strength);
}


static void Update_Cover()
{
	bool const chem_cover = FluidSim && WeatherStudy && Chem.ActiveDomains > 0;
	Picture.Cover = WeatherCover && Options.ShowHiddenObjects
		&& (chem_cover || (Theatre != 0 && ((Picture.Mask & 2) || (Theatre != 6 && (Picture.Mask & 8)))));
}


void Prepare_Chem_Frame()
{
	bool const enabled = FluidSim && WeatherStudy;
	Chem.Enabled = enabled;
	if (!enabled || TacticalMap == nullptr) {
		Chem.ActiveDomains = 0;
		FluidIds.clear();
		for (int s = 0; s < ChemFluid::MAX_DOMAINS; ++s) {
			if (Chem.Domains[s].Active) {
				Chem.Domains[s].Active = false;
				Chem.Domains[s].SourceCount = 0;
				Chem.Domains[s].ResetFluid = true;
				Chem.Domains[s].ShiftVx = Chem.Domains[s].ShiftVy = Chem.Domains[s].ShiftVz = 0;
				DomainPids[s].clear();
			}
		}
		Update_Cover();
		return;
	}

	Capture_Gas();
	int const now = int(Frame);
	float const alpha = RenderInterp::Alpha();
	int const tac_x = TacticalMap->TacPixelX - RenderInterp::DrawOffset.X;
	int const tac_y = TacticalMap->TacPixelY - RenderInterp::DrawOffset.Y;
	if (LastChemFrame == now && LastChemAlpha == alpha && LastChemTacX == tac_x && LastChemTacY == tac_y) {
		return;
	}
	LastChemFrame = now;
	LastChemAlpha = alpha;
	LastChemTacX = tac_x;
	LastChemTacY = tac_y;

	Chem.GameSeconds = RenderInterp::Game_Seconds();
	Chem.TacPixelX = float(tac_x);
	Chem.TacPixelY = float(tac_y);
	Chem.WorldW = float(TacticalRect.Width);
	Chem.WorldH = float(TacticalRect.Height);

	float east = 1.0f, north = 0.0f;
	IonStormClass::Render_Wind(east, north);
	float const wind_norm = std::clamp(float(IonStormClass::Sim_Wind_Speed()) / 1024.0f, 0.0f, 1.0f);
	float const storm = std::clamp(IonStormClass::Render_Wind_Storm(), 0.0f, 1.0f);
	Chem.WindX = east;
	Chem.WindY = -north;
	Chem.WindSpeed = std::min(6.5f, 2.5f + 2.5f * wind_norm + 2.0f * storm);
	Chem.WindStorm = storm;

	if (!ChemLookValid) {
		float tint[3]{ 1.0f, 1.0f, 1.0f };
		float shade[3]{ 1.0f, 1.0f, 1.0f };
		IonStormClass::Render_Night_Tint(tint);
		NightShade::Scale(IonStormClass::Render_Night_Headroom(false), tint, shade);
		float const luma = NightShade::Luma(shade);
		float const night_dark = std::clamp((0.85f - luma) / 0.55f, 0.0f, 1.0f);
		float sx = -0.60f, sy = -0.25f, sz = 0.76f;
		GpuSunState sun{};
		if (GpuSprite_Get_Sun(sun)) {
			float const g0 = sun.Ground[0];
			float const g1 = sun.Ground[1];
			float const g2 = sun.Ground[2];
			sx = (g0 - g1) * 0.70710678f;
			sy = (-g0 - g1) * 0.70710678f;
			sz = g2;
			float const sl = std::sqrt(sx * sx + sy * sy + sz * sz);
			if (sl > 1.0e-4f) { sx /= sl; sy /= sl; sz /= sl; }
		}
		Chem.SunX = sx;
		Chem.SunY = sy;
		Chem.SunZ = sz;
		Chem.ShadeR = shade[0];
		Chem.ShadeG = shade[1];
		Chem.ShadeB = shade[2];
		Chem.BaseR = ShaderFxLook::Tib::GAS_R * 0.90f;
		Chem.BaseG = ShaderFxLook::Tib::GAS_G * 1.05f;
		Chem.BaseB = ShaderFxLook::Tib::GAS_B * 1.16f;
		Chem.NightDarkness = night_dark;
	}

	std::unordered_map<int, ParticleClass const *> live_map;
	live_map.reserve(Particles.Count());
	struct GasCand {
		int Id;
		int Cx, Cy, Lz;
		bool ActiveDmg;
		int RemainingEC;
	};
	std::vector<GasCand> cands;
	for (int i = 0; i < Particles.Count(); ++i) {
		ParticleClass const * p = Particles[i];
		if (!p || !p->Class || p->Class->BehavesLike != BEHAVIOR_GAS) continue;
		int const pid = p->Fetch_ID();
		auto it = CloudTimes.find(pid);
		if (it == CloudTimes.end() || it->second.Seen != now) continue;
		live_map.emplace(pid, p);
		auto const & c = it->second;
		cands.push_back(GasCand{
			pid,
			int(std::floor(float(c.Current.X) / ChemFluid::CELL_LEP)),
			int(std::floor(float(c.Current.Y) / ChemFluid::CELL_LEP)),
			int(std::floor(c.ClimbZ / ChemFluid::LEVEL_LEP)),
			p->Class->Damage != 0 && p->StateAI <= char(p->Class->FinalDamageState),
			int(p->RemainingEC)
		});
	}

	if (LastClusterFrame != now) {
		LastClusterFrame = now;
		for (int s = 0; s < ChemFluid::MAX_DOMAINS; ++s) {
			DomainPids[s].clear();
		}
		FluidIds.clear();

		struct Cluster {
			std::vector<GasCand> Items;
			int MinX = INT_MAX, MinY = INT_MAX, MinZ = INT_MAX;
			int MaxX = INT_MIN, MaxY = INT_MIN, MaxZ = INT_MIN;
			float CenX = 0.0f, CenY = 0.0f, CenZ = 0.0f;
			bool Can_Add(GasCand const & g) const {
				int const nx0 = std::min(MinX, g.Cx), nx1 = std::max(MaxX, g.Cx);
				int const ny0 = std::min(MinY, g.Cy), ny1 = std::max(MaxY, g.Cy);
				int const nz0 = std::min(MinZ, g.Lz), nz1 = std::max(MaxZ, g.Lz);
				return ChemFluid::Cluster_Span_Fits(nx0, ny0, nx1, ny1, 28) && (nz1 - nz0) < 10;
			}
			void Add(GasCand const & g) {
				Items.push_back(g);
				MinX = std::min(MinX, g.Cx); MaxX = std::max(MaxX, g.Cx);
				MinY = std::min(MinY, g.Cy); MaxY = std::max(MaxY, g.Cy);
				MinZ = std::min(MinZ, g.Lz); MaxZ = std::max(MaxZ, g.Lz);
			}
			void Finalize() {
				if (Items.empty()) return;
				double sx = 0.0, sy = 0.0, sz = 0.0;
				for (auto const & g : Items) { sx += g.Cx; sy += g.Cy; sz += g.Lz; }
				CenX = float(sx / Items.size());
				CenY = float(sy / Items.size());
				CenZ = float(sz / Items.size());
			}
		};

		std::vector<Cluster> clusters;
		if (!cands.empty()) {
			int g_min_x = INT_MAX, g_min_y = INT_MAX, g_min_z = INT_MAX;
			int g_max_x = INT_MIN, g_max_y = INT_MIN, g_max_z = INT_MIN;
			for (auto const & g : cands) {
				g_min_x = std::min(g_min_x, g.Cx); g_max_x = std::max(g_max_x, g.Cx);
				g_min_y = std::min(g_min_y, g.Cy); g_max_y = std::max(g_max_y, g.Cy);
				g_min_z = std::min(g_min_z, g.Lz); g_max_z = std::max(g_max_z, g.Lz);
			}
			if (ChemFluid::Cluster_Span_Fits(g_min_x, g_min_y, g_max_x, g_max_y, 28) && (g_max_z - g_min_z) < 10) {
				Cluster c;
				for (auto const & g : cands) c.Add(g);
				c.Finalize();
				clusters.push_back(std::move(c));
			} else {
				bool const split_x = (g_max_x - g_min_x) >= (g_max_y - g_min_y);
				std::sort(cands.begin(), cands.end(), [split_x](GasCand const & a, GasCand const & b) {
					int const ka = split_x ? a.Cx : a.Cy;
					int const kb = split_x ? b.Cx : b.Cy;
					if (ka != kb) return ka < kb;
					return a.Id < b.Id;
				});
				Cluster c0, c1;
				c0.Add(cands.front());
				c1.Add(cands.back());
				for (size_t i = 1; i + 1 < cands.size(); ++i) {
					auto const & g = cands[i];
					int const d0 = std::abs(g.Cx - cands.front().Cx) + std::abs(g.Cy - cands.front().Cy);
					int const d1 = std::abs(g.Cx - cands.back().Cx) + std::abs(g.Cy - cands.back().Cy);
					if (d0 <= d1) {
						if (c0.Can_Add(g)) c0.Add(g);
						else if (c1.Can_Add(g)) c1.Add(g);
					} else {
						if (c1.Can_Add(g)) c1.Add(g);
						else if (c0.Can_Add(g)) c0.Add(g);
					}
				}
				c0.Finalize();
				c1.Finalize();
				if (!c0.Items.empty()) clusters.push_back(std::move(c0));
				if (!c1.Items.empty()) clusters.push_back(std::move(c1));
			}
		}

		// Cap each cluster to MAX_SOURCES deterministically; overflow particles fall back to sprites.
		for (auto & cl : clusters) {
			if (cl.Items.size() > size_t(ChemFluid::MAX_SOURCES)) {
				std::sort(cl.Items.begin(), cl.Items.end(), [](GasCand const & a, GasCand const & b) {
					if (a.ActiveDmg != b.ActiveDmg) return a.ActiveDmg > b.ActiveDmg;
					if (a.RemainingEC != b.RemainingEC) return a.RemainingEC > b.RemainingEC;
					return a.Id < b.Id;
				});
				cl.Items.resize(size_t(ChemFluid::MAX_SOURCES));
				cl.MinX = cl.MinY = cl.MinZ = INT_MAX;
				cl.MaxX = cl.MaxY = cl.MaxZ = INT_MIN;
				for (auto const & g : cl.Items) {
					cl.MinX = std::min(cl.MinX, g.Cx); cl.MaxX = std::max(cl.MaxX, g.Cx);
					cl.MinY = std::min(cl.MinY, g.Cy); cl.MaxY = std::max(cl.MaxY, g.Cy);
					cl.MinZ = std::min(cl.MinZ, g.Lz); cl.MaxZ = std::max(cl.MaxZ, g.Lz);
				}
				cl.Finalize();
			}
		}

		// Match clusters to existing active domain slots within 16 cells (Chebyshev).
		int cluster_slot[ChemFluid::MAX_DOMAINS] = { -1, -1 };
		bool slot_used[ChemFluid::MAX_DOMAINS] = { false, false };
		auto slot_dist = [](ChemDomain const & dom, Cluster const & cl) -> float {
			if (!dom.Active) return 1.0e9f;
			float const px = float(dom.OriginCellX) + 16.0f;
			float const py = float(dom.OriginCellY) + 16.0f;
			return std::max(std::abs(cl.CenX - px), std::abs(cl.CenY - py));
		};
		if (clusters.size() == 2 && Chem.Domains[0].Active && Chem.Domains[1].Active) {
			float const d00 = slot_dist(Chem.Domains[0], clusters[0]);
			float const d11 = slot_dist(Chem.Domains[1], clusters[1]);
			float const d01 = slot_dist(Chem.Domains[1], clusters[0]);
			float const d10 = slot_dist(Chem.Domains[0], clusters[1]);
			bool const straight_ok = (d00 <= 16.0f) && (d11 <= 16.0f);
			bool const cross_ok = (d01 <= 16.0f) && (d10 <= 16.0f);
			if (straight_ok && (!cross_ok || (d00 + d11) <= (d01 + d10))) {
				cluster_slot[0] = 0; cluster_slot[1] = 1;
				slot_used[0] = slot_used[1] = true;
			} else if (cross_ok) {
				cluster_slot[0] = 1; cluster_slot[1] = 0;
				slot_used[0] = slot_used[1] = true;
			}
		}
		for (size_t ci = 0; ci < clusters.size(); ++ci) {
			if (cluster_slot[ci] >= 0) continue;
			float best_d = 16.0001f;
			int best_s = -1;
			for (int s = 0; s < ChemFluid::MAX_DOMAINS; ++s) {
				if (slot_used[s] || !Chem.Domains[s].Active) continue;
				float const d = slot_dist(Chem.Domains[s], clusters[ci]);
				if (d < best_d) {
					best_d = d;
					best_s = s;
				}
			}
			if (best_s >= 0) {
				cluster_slot[ci] = best_s;
				slot_used[best_s] = true;
			}
		}
		for (size_t ci = 0; ci < clusters.size(); ++ci) {
			if (cluster_slot[ci] >= 0) continue;
			for (int s = 0; s < ChemFluid::MAX_DOMAINS; ++s) {
				if (!slot_used[s]) {
					cluster_slot[ci] = s;
					slot_used[s] = true;
					break;
				}
			}
		}

		// Deactivate unused slots.
		for (int s = 0; s < ChemFluid::MAX_DOMAINS; ++s) {
			if (!slot_used[s]) {
				ChemDomain & dom = Chem.Domains[s];
				dom.Active = false;
				dom.SourceCount = 0;
				dom.ResetFluid = true;
				dom.ShiftVx = dom.ShiftVy = dom.ShiftVz = 0;
				LastVoxFrame[s] = -9999;
			}
		}

		// Update matched / newly activated slots (preserve ShiftVx/Vy/Vz and ResetFluid for Lane 4!).
		for (size_t ci = 0; ci < clusters.size(); ++ci) {
			int const s = cluster_slot[ci];
			if (s < 0) continue;
			Cluster const & cl = clusters[ci];
			ChemDomain & dom = Chem.Domains[s];
			bool need_vox = false;
			if (!dom.Active) {
				dom.Active = true;
				dom.OriginCellX = int(std::floor(cl.CenX)) - 16;
				dom.OriginCellY = int(std::floor(cl.CenY)) - 16;
				dom.OriginLevelZ = std::max(0, int(std::floor(cl.CenZ)) - 6);
				dom.ShiftVx = dom.ShiftVy = dom.ShiftVz = 0;
				dom.ResetFluid = true;
				need_vox = true;
			} else {
				int dx_cells = 0, dy_cells = 0, dz_levels = 0;
				if (cl.MinX < dom.OriginCellX + 3 || cl.MaxX > dom.OriginCellX + 29) {
					int const tx = int(std::floor(0.5f * float(cl.MinX + cl.MaxX))) - 16;
					dx_cells = tx - dom.OriginCellX;
				}
				if (cl.MinY < dom.OriginCellY + 3 || cl.MaxY > dom.OriginCellY + 29) {
					int const ty = int(std::floor(0.5f * float(cl.MinY + cl.MaxY))) - 16;
					dy_cells = ty - dom.OriginCellY;
				}
				if ((dom.OriginLevelZ > 0 && cl.MinZ < dom.OriginLevelZ + 2) || cl.MaxZ > dom.OriginLevelZ + 10) {
					int const tz = std::max(0, int(std::floor(0.5f * float(cl.MinZ + cl.MaxZ))) - 6);
					dz_levels = tz - dom.OriginLevelZ;
				}
				if (dx_cells != 0 || dy_cells != 0 || dz_levels != 0) {
					dom.OriginCellX += dx_cells;
					dom.OriginCellY += dy_cells;
					dom.OriginLevelZ += dz_levels;
					if (std::abs(dx_cells) >= 32 || std::abs(dy_cells) >= 32 || std::abs(dz_levels) >= 12) {
						dom.ResetFluid = true;
						dom.ShiftVx = dom.ShiftVy = dom.ShiftVz = 0;
					} else {
						dom.ShiftVx += dx_cells * 2;
						dom.ShiftVy += dy_cells * 2;
						dom.ShiftVz += dz_levels * 2;
					}
					need_vox = true;
				}
			}

			if (need_vox || dom.SolidRGBA.size() != size_t(ChemFluid::DOM_W) * size_t(ChemFluid::DOM_H) * 4u || (now - LastVoxFrame[s]) >= 15) {
				Voxelize_Domain(dom, s);
			}

			for (auto const & g : cl.Items) {
				DomainPids[s].push_back(g.Id);
				FluidIds.insert(g.Id);
			}
		}
	}

	// Rebuild interpolated sources and tight raymarch bounds for each active domain.
	int active_domains = 0;
	double const behind = RenderInterp::Behind();
	for (int s = 0; s < ChemFluid::MAX_DOMAINS; ++s) {
		ChemDomain & dom = Chem.Domains[s];
		dom.SourceCount = 0;
		for (int k = 0; k < ChemFluid::MAX_SOURCES; ++k) {
			dom.Sources[k] = {};
		}
		if (!dom.Active) continue;

		float min_vx = float(ChemFluid::NX), min_vy = float(ChemFluid::NY), min_vz = float(ChemFluid::NZ);
		float max_vx = 0.0f, max_vy = 0.0f, max_vz = 0.0f;
		int count = 0;
		for (int pid : DomainPids[s]) {
			if (count >= ChemFluid::MAX_SOURCES) break;
			auto pit = live_map.find(pid);
			auto cit = CloudTimes.find(pid);
			if (pit == live_map.end() || cit == CloudTimes.end() || cit->second.Seen != now) continue;
			ParticleClass const * p = pit->second;
			CloudTime const & c = cit->second;

			Coord pos(
				int(std::lround(float(c.Previous.X) + (float(c.Current.X) - float(c.Previous.X)) * alpha)),
				int(std::lround(float(c.Previous.Y) + (float(c.Current.Y) - float(c.Previous.Y)) * alpha)),
				int(std::lround(float(c.Previous.Z) + (float(c.Current.Z) - float(c.Previous.Z)) * alpha)));
			float const vx = (float(pos.X) - float(dom.OriginCellX) * ChemFluid::CELL_LEP) / ChemFluid::VOX_XY_LEP;
			float const vy = (float(pos.Y) - float(dom.OriginCellY) * ChemFluid::CELL_LEP) / ChemFluid::VOX_XY_LEP;
			float vz_lep = c.ClimbZPrev + (c.ClimbZ - c.ClimbZPrev) * alpha;
			float const surf_lep = float(Surface_Z(pos));
			if (float(pos.Z) < surf_lep) {
				vz_lep = surf_lep;
			} else {
				vz_lep = std::max(vz_lep, surf_lep);
			}
			float const vz = (vz_lep - float(dom.OriginLevelZ) * ChemFluid::LEVEL_LEP) / ChemFluid::VOX_Z_LEP;

			float const age_ticks = std::max(0.0f, float(now - c.Born) - float(behind));
			float const left = (p->Class->MaxEC > 0) ? std::clamp(float(p->RemainingEC) / float(p->Class->MaxEC), 0.0f, 1.0f) : 1.0f;
			bool const last_stage = p->Class->NextParticle == PARTICLE_NONE;
			float eff_left = left;
			if (last_stage) {
				float const stage = float(p->StateAI) / float(std::max(1, int(p->Class->EndStateAI)));
				float const period = float(std::max(1, int(p->Class->StateAIAdvance) + (pid & 1)));
				float const life = std::max(1.0f, period * float(p->Class->EndStateAI) - period + 1.0f);
				eff_left = std::clamp(std::min({left, std::max(0.0f, 1.0f - stage), 1.0f - age_ticks / life}), 0.0f, 1.0f);
			}
			bool const direct_release = !c.HadPred && (p->Class->NextParticle != PARTICLE_NONE) && !p->Class->DeleteOnStateLimit;
			float const age_sec = age_ticks / 15.0f;
			bool const active_dmg = p->Class->Damage != 0 && p->StateAI <= char(p->Class->FinalDamageState);

			ChemSource & src = dom.Sources[count++];
			src.Vx = vx;
			src.Vy = vy;
			src.Vz = vz;
			src.VelX = float(c.Current.X - c.Previous.X) * (15.0f / 128.0f);
			src.VelY = float(c.Current.Y - c.Previous.Y) * (15.0f / 128.0f);
			src.VelZ = (c.ClimbZ - c.ClimbZPrev) * (15.0f / 52.0f);
			src.AgeSec = age_sec;
			src.LifeLeft = eff_left;
			src.DirectRelease = direct_release;
			src.Heat = direct_release ? std::exp(-age_sec * 1.15f) : 0.0f;
			src.Updraft = c.UpdraftPrev + (c.Updraft - c.UpdraftPrev) * alpha;
			src.Seed = ShaderFX::Hash(c.ChainSeed, 87u);
			src.Strength = (active_dmg ? 1.0f : 0.65f) * std::min(1.0f, eff_left / 0.25f);
			src.Active = true;

			min_vx = std::min(min_vx, vx - 14.0f);
			max_vx = std::max(max_vx, vx + 14.0f);
			min_vy = std::min(min_vy, vy - 14.0f);
			max_vy = std::max(max_vy, vy + 14.0f);
			min_vz = std::min(min_vz, vz - 10.0f);
			max_vz = std::max(max_vz, vz + 12.0f);
		}
		dom.SourceCount = count;
		if (count > 0) {
			dom.MinVx = std::clamp(min_vx, 0.0f, float(ChemFluid::NX));
			dom.MaxVx = std::clamp(max_vx, 0.0f, float(ChemFluid::NX));
			dom.MinVy = std::clamp(min_vy, 0.0f, float(ChemFluid::NY));
			dom.MaxVy = std::clamp(max_vy, 0.0f, float(ChemFluid::NY));
			dom.MinVz = std::clamp(min_vz, 0.0f, float(ChemFluid::NZ));
			dom.MaxVz = std::clamp(max_vz, 0.0f, float(ChemFluid::NZ));
			active_domains++;
		} else {
			dom.MinVx = dom.MinVy = dom.MinVz = 0.0f;
			dom.MaxVx = dom.MaxVy = dom.MaxVz = 0.0f;
		}
	}
	Chem.ActiveDomains = active_domains;
	Update_Cover();
}


static void Configure(INIClass const & ini)
{
	Picture = {};
	Used = Theatre = LineCount = 0;
	Lightning = -9999;
	Picture.Mask = ini.Get_Int("Benchmark", "VfxMask", 15);
	Waves = ini.Get_Bool("Benchmark", "VfxWaves", true);
	WeatherCover = ini.Get_Bool("Benchmark", "VfxCover", true);
	WeatherStudy = Plume = FluidSim = RainSim = WaterSim = false;
	FilmSamples = FilmRate = 1;
	FilmBehind = 0.0f;
	Clear_Gas();
	Clear_Rain();
	Clear_Water();
	if (ini.Get_Int("Benchmark", "BenchmarkFrames", 0) <= 0 || !ini.Get_Bool("Benchmark", "Background", false)) return;
	WeatherStudy = ini.Get_Bool("Benchmark", "VfxWeather", false);
	RainSim = WeatherStudy && ini.Get_Bool("Benchmark", "VfxRain", true);
	WaterSim = WeatherStudy && ini.Get_Bool("Benchmark", "VfxWater", true);
	Plume = WeatherStudy && ini.Get_Bool("Benchmark", "VfxPlume", false);
	FluidSim = Plume && ini.Get_Bool("Benchmark", "VfxFluid", true);
	FilmRate = std::clamp(ini.Get_Int("Benchmark", "VfxSamples", 1), 1, 8);
	if (Plume || FluidSim || FilmRate > 1) DebugString("[VFX22] gas motion=%d fluid=%d samples=%d\n", int(Plume), int(FluidSim), FilmRate);
	if (WeatherStudy) DebugString("[VFX22] rain and gas enabled\n");
	if (RainSim) DebugString("[VFX22] rain physics=1\n");
	if (WaterSim) DebugString("[VFX22] water physics=1\n");
	char field[96]{};
	ini.Get_String("Benchmark", "VfxDemo", "", field, sizeof(field));
	int id = 0;
	if (sscanf(field, "%d:%d:%d:%d", &id, &AnchorX, &AnchorY, &Start) == 4 && id >= 1 && id <= 6 && Start > 0
		&& AnchorX >= 0 && AnchorX < 512 && AnchorY >= 0 && AnchorY < 512) {
		Theatre = id;
		DebugString("[VFX22] theatre=%d anchor=%d,%d start=%d\n", id, AnchorX, AnchorY, Start);
	}
}


static void Tick()
{
	if (WeatherStudy) Capture_Gas();
	Update_Cover();
	if (!Theatre || !TacticalMap) return;
	if (Frame < Start) { Picture.Time = -1; return; }
	Point2D const centre = TacticalMap->Coord_To_Pixel_Absolute(Coord(Cell(AnchorX, AnchorY), 0));
	Picture.Biome = Theatre;
	Update_Cover();
	Picture.OriginX = 560.0f + float(TacticalMap->TacPixelX - centre.X) * SCALE;
	Picture.OriginY = 315.0f + float(TacticalMap->TacPixelY - centre.Y) * SCALE;
	Picture.Time = float(Frame - Start) / TICKS_PER_SECOND;
	Picture.Flash = AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED ? 0.10f : 1.0f;
	auto xy = [&](Point2D p) { return Sample{560.0f + (p.X-centre.X)*SCALE,315.0f + (p.Y-centre.Y)*SCALE,0,0}; };
	Retire();
	Picture.TraceCount = 0;
	for (int i = 0; i < LineCount; ++i) {
		auto const & line = Lines[i];
		float const age = float(Frame - line.Born) / TICKS_PER_SECOND;
		if (age < 0) continue;
		auto a = xy(line.A), b = xy(line.B);
		Picture.Traces[Picture.TraceCount++] = { {a.X,a.Y,b.X,b.Y}, age, float(line.Kind) };
	}
	Picture.Strike = xy(StrikeAt);
	Picture.Strike.Age = float(Frame - Lightning) / TICKS_PER_SECOND;
	if (Theatre == 5) {
		Picture.Strike.Size = IonStormClass::Render_Ion_Storm();
		StormPaletteType sky{};
		IonStormClass::Render_Storm_Palette(sky);
		for (int c = 0; c < 3; ++c) {
			Picture.Palette[0][c] = sky.Cloud[c];
			Picture.Palette[1][c] = sky.CloudGlow[c];
			Picture.Palette[2][c] = sky.Bolt[c];
			Picture.Palette[3][c] = sky.StrikeRing[c];
		}
		Picture.Palette[0][3] = sky.Veins;
		Picture.Palette[1][3] = IonStormClass::Render_Lightning_Flash();
		if (Frame % 60 == 0) DebugString("[VFX22] ion frame=%d level=%.2f\n", int(Frame), Picture.Strike.Size);
		unsigned serial, ms;
		float x,y;
		if (Lightning < 0 && IonStormClass::Render_Ion_Strike(serial, ms, x, y)) {
			Picture.Strike = { Picture.OriginX+x*SCALE, Picture.OriginY+y*SCALE, ms*.001f, Picture.Strike.Size };
		}
	}
	Picture.Count = Used;
	for (int i = 0; i < Used; ++i) {
		auto const & e = Events[i];
		Picture.Hits[i] = { 560.0f + float(e.Pixel.X - centre.X) * SCALE, 315.0f + float(e.Pixel.Y - centre.Y) * SCALE,
			float(Frame - e.Born) / TICKS_PER_SECOND, std::clamp(0.44f + e.Strength * 0.002f, 0.50f, 1.12f) };
		Picture.Seeds[i] = float(e.Born % 137) * 0.29f;
		if (e.Charged) Picture.Hits[i].Size = .78f;
		float const age = Picture.Hits[i].Age;
		float const power = std::clamp((e.Strength-45)/270.0f,.08f,1.0f);
		float const phase = std::clamp(age/(.5f+.78f*power),0.0f,1.0f);
		Picture.Radius[i] = (188+114*power)*(1-std::pow(1-phase,2.75f));
		Picture.Pressure[i] = power*std::min(1.0f,age*9)*(1-phase)*(1-phase);
		Ground_Wave(i,e.Place);
		if (Frame == e.Born+6) DebugString("[VFX22] wave tick=%d triangles=%d\n", int(Frame), int(Wave[i].size()/3));
		if (Frame == 338 || Frame == 339 || Frame == 375) {
			DebugString("[VFX22] retained tick=%d born=%d age=%.3f\n", int(Frame), e.Born, age);
		}
		Picture.Materials[i] = e.Charged ? 3 : e.Strength >= 700 ? 2 : (e.Strength >= 220 ? 1 : 0);
	}
}

}


void Viewdiag_Configure(INIClass const & ini)
{
	VfxDemo::Configure(ini);
	char frames[2048];
	char views[2048];
	char dir[260];
	ini.Get_String("Benchmark", "ShotFrames", "", frames, sizeof(frames));
	ini.Get_String("Benchmark", "ShotViews", "", views, sizeof(views));
	ini.Get_String("Benchmark", "ShotDir", "", dir, sizeof(dir));
	_ShotDir = dir;
	_ScrollPath = ini.Get_Bool("Benchmark", "ScrollPath", false);
	_ScrollSpeed = std::max(1, std::min(64, ini.Get_Int("Benchmark", "ScrollSpeed", 6)));
	_ScrollFrom = std::max(2, ini.Get_Int("Benchmark", "ScrollFrom", 2));
	_RevealAll = ini.Get_Bool("Benchmark", "RevealAll", false);
	_UrbanDiagFrame = -60;
	Shroud_Bench_Configure(ini);
	_FlareShowcase = ini.Get_Bool("Benchmark", "FlareShowcase", false);
	_FlareShowcaseDone = false;
	_LampDebug = ini.Get_Bool("Benchmark", "LampDebug", false);
	_LampMarks = ini.Get_Bool("Benchmark", "LampMarks", false);
	_LampsOff = ini.Get_Bool("Benchmark", "LampsOff", false);
	_HoldDetail = ini.Get_Bool("Benchmark", "HoldDetail", false);
	_AnimGroundShare = std::min(static_cast<float>(ini.Get_Float("Benchmark", "AnimGroundShare", -1.0)), 1.0f);
	_GarrisonShow = ini.Get_Bool("Benchmark", "GarrisonShow", false);
	_GarrisonOwner = ini.Get_Bool("Benchmark", "GarrisonOwner", false);
	_AirTrace = ini.Get_Bool("Benchmark", "AirTrace", false);
	_AirClearOff = ini.Get_Bool("Benchmark", "AirClearOff", false);
	_DriveFrame = ini.Get_Int("Benchmark", "DriveFrame", 0);
	_DriveCross = ini.Get_Int("Benchmark", "DriveCross", 0);
	_DriveX = ini.Get_Int("Benchmark", "DriveX", 0);
	_DriveY = ini.Get_Int("Benchmark", "DriveY", 0);
	_DriveCount = std::max(1, ini.Get_Int("Benchmark", "DriveCount", 1));
	_DriveFromX = ini.Get_Int("Benchmark", "DriveFromX", 0);
	_DriveFromY = ini.Get_Int("Benchmark", "DriveFromY", 0);
	ini.Get_String("Benchmark", "DriveType", "", _DriveType, sizeof(_DriveType));
	_CellProbe.clear();
	{
		char probe[1024];
		ini.Get_String("Benchmark", "CellProbe", "", probe, sizeof(probe));
		for (char const * at = probe; *at != 0;) {
			int x = 0;
			int y = 0;
			if (sscanf(at, "%d:%d", &x, &y) == 2) {
				_CellProbe.push_back(Cell((short)x, (short)y));
			}
			at = strchr(at, ',');
			if (at == NULL) {
				break;
			}
			at++;
		}
	}
	_CellProbeFrame = ini.Get_Int("Benchmark", "CellProbeFrame", 30);
	_CellProbeEvery = std::max(0, ini.Get_Int("Benchmark", "CellProbeEvery", 0));
	_WriteMapFrame = ini.Get_Int("Benchmark", "WriteMap", 0);
	_EdgeDebug = std::clamp(ini.Get_Int("Benchmark", "EdgeDebug", 0), 0, 9);
	_ContactDebug = std::clamp(ini.Get_Int("Benchmark", "ContactDebug", 0), 0, 4);
	_SoftTerrain = std::clamp(ini.Get_Int("Benchmark", "SoftTerrain", -1), -1, 2);
	_ReflectDebug = std::clamp(ini.Get_Int("Benchmark", "ReflectDebug", 0), 0, 3);
	_ZoomTestUntil = -1;
	{
		static char text[4096];
		ini.Get_String("Benchmark", "ZoomPlay", "", text, sizeof(text));
		_ZoomPlay.clear();
		_ZoomPlayNext = 0;
		_ZoomPlayOver = false;
		_ZoomPlayFrame = (text[0] != 0) ? atoi(text) : -1;
		if (_ZoomPlayFrame >= 0) {
			g_bgfxHooks.Target_Made = [](uint32_t width, uint32_t height, uint32_t format, bool was_kept) {
				DebugString("[TARGET] %ux%u format %u%s\n", width, height, format, was_kept ? " kept" : "");
			};
		}
		for (char const * at = strchr(text, '/'); at != NULL; at = strchr(at, '/')) {
			++at;
			ZoomPlayStep step;
			char const * const what = strchr(at, ':');
			if (what == NULL) {
				break;
			}
			step.Ms = atoi(at);
			if (what[1] == 'g') {
				step.Kind = 'g';
				sscanf(what + 2, "%d.%d", &step.A, &step.B);
			} else if (what[1] == 'e' || what[1] == 'q') {
				step.Kind = what[1];
				step.A = atoi(what + 2);
			} else {
				step.A = atoi(what + 1);
			}
			_ZoomPlay.push_back(step);
		}
	}
	_EdgeOverscroll = std::clamp(ini.Get_Int("Benchmark", "EdgeOverscroll", 0), 0, 512);
	_ShotLag = std::clamp(ini.Get_Int("Benchmark", "ShotLag", 6), 1, 6);
	_DrawEvery = std::clamp(ini.Get_Int("Benchmark", "DrawEvery", 1), 1, 4);
	_WeatherTrace = ini.Get_Bool("Benchmark", "WeatherTrace", false);
	_VeinholeWake = ini.Get_Int("Benchmark", "VeinholeWake", 0);
	_VeinholeKill = ini.Get_Int("Benchmark", "VeinholeKill", 0);
	_VeinCensus = std::max(0, ini.Get_Int("Benchmark", "VeinCensus", 0));
	_VeinDump = ini.Get_Int("Benchmark", "VeinDump", 0);
	_DefeatProbe = ini.Get_Int("Benchmark", "DefeatProbe", 0);
	{
		char names[64] = "";
		ini.Get_String("Benchmark", "DefeatProbeName", "", names, sizeof(names));
		char const * split = std::strchr(names, '|');
		size_t const first = split != NULL ? (size_t)(split - names) : std::strlen(names);
		std::snprintf(_DefeatProbeName[0], sizeof(_DefeatProbeName[0]), "%.*s", (int)first, names);
		std::snprintf(_DefeatProbeName[1], sizeof(_DefeatProbeName[1]), "%s", split != NULL ? split + 1 : "");
		_DefeatProbeHuman = ini.Get_Bool("Benchmark", "DefeatProbeHuman", false);
	}
	{
		char hit[64] = "";
		ini.Get_String("Benchmark", "BridgeHit", "", hit, sizeof(hit));
		if (std::sscanf(hit, "%d:%d:%d", &_BridgeHitFrame, &_BridgeHitX, &_BridgeHitY) != 3) {
			_BridgeHitFrame = 0;
		}
		_BridgeRepair = ini.Get_Int("Benchmark", "BridgeRepair", 0);
		_SoilDemos.clear();
		for (int i = 0; i < 8; i++) {
			char key[32];
			char text[96] = "";
			std::snprintf(key, sizeof(key), "SoilDemo%d", i);
			ini.Get_String("Benchmark", key, "", text, sizeof(text));
			SoilDemo d = {};
			if (text[0] != '\0' && std::sscanf(text, "%15[^:]:%d:%d:%d:%d:%d", d.Kind, &d.Frame, &d.X, &d.Y, &d.X1, &d.Y1) >= 4) {
				_SoilDemos.push_back(d);
			}
		}
		char demo[600] = {};
		ini.Get_String("Benchmark", "AnimDemo", "", demo, sizeof(demo));
		_AnimDemoFrom = 0;
		if (demo[0] != '\0' && std::sscanf(demo, "%d:%d:%d:%d:%511s", &_AnimDemoFrom, &_AnimDemoEvery, &_AnimDemoX, &_AnimDemoY, _AnimDemoNames) != 5) {
			_AnimDemoFrom = 0;
		}
		char text[48];
		_CheatFlags = 0;
		_CheatFrame = 0;
		bool bench_opt_cheats = false;
		ini.Get_String("Benchmark", "Cheats", "", text, sizeof(text));
		if (strcmp(text, "options") == 0 || strcmp(text, "Options") == 0) {
			bench_opt_cheats = true;
		} else if (text[0] == 0 || sscanf(text, "%d:%d", &_CheatFlags, &_CheatFrame) != 2) {
			_CheatFlags = 0;
		}
		Cheats::Bench_Allow_Options(bench_opt_cheats);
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
	{
		char text[64];
		ini.Get_String("Benchmark", "HdrToggle", "", text, sizeof(text));
		for (int i = 0; i < 4; i++) _HdrToggleAt[i] = _HdrToggleTo[i] = 0;
		std::sscanf(text, "%d:%d:%d:%d:%d:%d:%d:%d", &_HdrToggleAt[0], &_HdrToggleTo[0], &_HdrToggleAt[1], &_HdrToggleTo[1],
			&_HdrToggleAt[2], &_HdrToggleTo[2], &_HdrToggleAt[3], &_HdrToggleTo[3]);
		GpuSprite_Set_Twin_Log(ini.Get_Bool("Benchmark", "TwinLog", false));
	}
	_PauseAt = ini.Get_Int("Benchmark", "PauseAt", 0);
	_PauseHold = std::clamp(ini.Get_Int("Benchmark", "PauseHold", 90), 4, 5000);
	_PauseScreenCapture = ini.Get_Bool("Benchmark", "PauseScreenCapture", false);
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
	TunnelRoofGpu_Set_Debug(ini.Get_Int("Benchmark", "TunRoof", 0));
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
	_EffectsOffAt.clear();
	for (int n = 1; n <= 16; n++) {
		char key[16];
		char text[32];
		int frame = 0;
		int values = 0;
		std::snprintf(key, sizeof(key), "EffectsOff%d", n);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		if (std::sscanf(text, "%d:%d", &frame, &values) == 2) {
			_EffectsOffAt.emplace_back(frame, values);
		}
	}
	_IonStrength = std::clamp(ini.Get_Int("Benchmark", "IonStrength", 100), 25, 250);
	_MutatedLook = std::clamp(ini.Get_Int("Benchmark", "MutatedLook", MutatedLook::VARIANT_DEFAULT), 0, MutatedLook::VARIANT_COUNT - 1);
	{
		int const raw_rays = ini.Get_Int("Benchmark", "GodRays", -1);
		_GodRays = (raw_rays >= 0) ? (raw_rays > 0 ? 1 : 0) : -1;
	}
	_GodRaysGain = std::clamp(static_cast<float>(ini.Get_Float("Benchmark", "GodRaysGain", 1.0)), 0.1f, 4.0f);
	if (ini.Is_Present("Benchmark", "GodRays") || ini.Is_Present("Benchmark", "GodRaysGain")) {
		DebugString("Viewdiag: [Benchmark] GodRays and GodRaysGain are ignored: the weather decides on god rays\n");
	}
	_GasHaste = std::clamp(ini.Get_Int("Benchmark", "GasHaste", 1), 1, 20);
	_IsGasLog = ini.Get_Bool("Benchmark", "GasLog", false);
	_ForceSelect = ini.Get_Bool("Benchmark", "ForceSelect", false);
	_ForceDamage = ini.Get_Bool("Benchmark", "ForceDamage", false);
	_ForceRepair = ini.Get_Bool("Benchmark", "ForceRepair", false);
	_ForcePowerOff = ini.Get_Bool("Benchmark", "ForcePowerOff", false);
	_HudTabCycle = ini.Get_Int("Benchmark", "HudTabCycle", 0);
	_HudWeatherCycle = ini.Get_Int("Benchmark", "HudWeatherCycle", 0);
	_QueueBuilds = ini.Get_Bool("Benchmark", "QueueBuilds", false);
	_TrainTests.clear();
	for (int i = 0; i < 8; i++) {
		char key[32];
		char text[64];
		snprintf(key, sizeof(key), "Train%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		TrainTest t = {};
		if (text[0] != 0 && sscanf(text, "%23[^:]:%d", t.Type, &t.Frame) == 2) {
			_TrainTests.push_back(t);
		}
	}
	_YardTest = ini.Get_Bool("Benchmark", "YardTest", false);
	_YardExtra = ini.Get_Bool("Benchmark", "YardExtra", false);
	_CursorDump = ini.Get_Bool("Benchmark", "CursorDump", false);
	_ForceLoad = ini.Get_Bool("Benchmark", "ForceLoad", false);
	_StatusSheet = ini.Get_Bool("Benchmark", "StatusSheet", false);
	_BannerFrame = ini.Get_Int("Benchmark", "Banner", -1);
	_CampaignProbe = ini.Get_Bool("Benchmark", "CampaignProbe", false);
	_MissionStartProbe = ini.Get_Bool("Benchmark", "MissionStartProbe", false);
	_ReplayAdvanceProbe = ini.Get_Bool("Benchmark", "ReplayAdvanceProbe", false);
	_ReplayAdvanceStep = 0;
	_ReplayScreenPasses = 0;
	_SkipMovies = ini.Get_Bool("Benchmark", "SkipMovies", false);
	_SaveLoad = {};
	{
		char sltxt[64];
		ini.Get_String("Benchmark", "SaveLoadFrame", "", sltxt, sizeof(sltxt));
		int sf = 0, lf = 0;
		if (sltxt[0] != 0 && sscanf(sltxt, "%d:%d", &sf, &lf) == 2 && sf >= 0 && lf > sf) {
			_SaveLoad.SaveFrame = sf;
			_SaveLoad.LoadFrame = lf;
		}
	}
	_HudDemo = {};
	{
		char htxt[64];
		ini.Get_String("Benchmark", "HudDemo", "", htxt, sizeof(htxt));
		int hx = 0, hy = 0, hf = 77;
		if (htxt[0] != 0 && sscanf(htxt, "%d:%d:%d", &hx, &hy, &hf) >= 2) {
			_HudDemo.Enabled = true;
			_HudDemo.CX = hx;
			_HudDemo.CY = hy;
			_HudDemo.HitFrame = hf;
		}
	}
	_IndDemo = {};
	{
		char itxt[64];
		ini.Get_String("Benchmark", "IndDemo", "", itxt, sizeof(itxt));
		int ix = 0, iy = 0, im = 1;
		if (itxt[0] != 0 && sscanf(itxt, "%d:%d:%d", &ix, &iy, &im) >= 2) {
			_IndDemo.Enabled = true;
			_IndDemo.CX = ix;
			_IndDemo.CY = iy;
			_IndDemo.Mode = std::clamp(im, 1, 2);
		}
	}
	_ShotIndStyles.clear();
	{
		char stxt[128];
		ini.Get_String("Benchmark", "ShotIndStyles", "", stxt, sizeof(stxt));
		for (char const * p = stxt; *p != '\0';) {
			char * end = nullptr;
			long v = std::strtol(p, &end, 10);
			if (end == p) break;
			_ShotIndStyles.push_back(std::clamp((int)v, 0, 3));
			p = (*end == ':' || *end == ';' || *end == ',') ? end + 1 : end;
		}
	}
	_WheelDemoScript[0] = '\0';
	_WheelDemoFrame = -1;
	{
		char wtxt[64];
		ini.Get_String("Benchmark", "WheelDemo", "", wtxt, sizeof(wtxt));
		char const * colon = strrchr(wtxt, ':');
		if (colon != NULL && colon > wtxt && (size_t)(colon - wtxt) < sizeof(_WheelDemoScript)) {
			memcpy(_WheelDemoScript, wtxt, (size_t)(colon - wtxt));
			_WheelDemoScript[colon - wtxt] = '\0';
			_WheelDemoFrame = atoi(colon + 1);
		}
	}
	_SelectEvery = std::max(1, ini.Get_Int("Benchmark", "SelectEvery", 1));
	_ForceGroup = std::clamp(ini.Get_Int("Benchmark", "ForceGroup", 0), 0, 10);
	Backend_Set_Screenshot_Full(ini.Get_Bool("Benchmark", "ShotFull", false));
	_FpsShots.clear();
	_FpsNext = 0;
	_FpsArmedIndex = -1;
	_FpsArmedFrame = -1;
	for (int i = 0; i < 16; ++i) {
		char key[32];
		char text[160];
		std::snprintf(key, sizeof(key), "FpsShot%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		FpsShotSpec spec;
		if (text[0] != '\0' && FpsShot_Parse(text, spec)) {
			_FpsShots.push_back(spec);
		}
	}
	std::stable_sort(_FpsShots.begin(), _FpsShots.end(), [](FpsShotSpec const & a, FpsShotSpec const & b) {
		return(a.Frame < b.Frame);
	});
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
	_BridgeBlasts.clear();
	for (int i = 0; i < 8; i++) {
		char key[32];
		char text[96];
		snprintf(key, sizeof(key), "BridgeBlast%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		BridgeBlast t = {};
		t.Shots = 1;
		if (text[0] != 0 && sscanf(text, "%d:%d:%d:%d:%d:%d", &t.X, &t.Y, &t.Frame, &t.Strength, &t.Levels, &t.Shots) >= 5) {
			_BridgeBlasts.push_back(t);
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
	_UpgradeTests.clear();
	for (int i = 0; i < 16; i++) {
		char key[32];
		char text[96];
		snprintf(key, sizeof(key), "Upgrade%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		UpgradeTest t = {};
		if (text[0] != 0 && sscanf(text, "%23[^:]:%d:%d:%d", t.Type, &t.X, &t.Y, &t.Frame) == 4) {
			_UpgradeTests.push_back(t);
		}
	}
	_UpgradeSellTests.clear();
	for (int i = 0; i < 8; i++) {
		char key[32];
		char text[96];
		UpgradeTest t = {};
		snprintf(key, sizeof(key), "UpgradeSell%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		if (text[0] != 0 && sscanf(text, "%23[^:]:%d:%d:%d", t.Type, &t.X, &t.Y, &t.Frame) == 4) {
			_UpgradeSellTests.push_back(t);
		}
		snprintf(key, sizeof(key), "UpgradeSellHover%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		if (text[0] != 0 && sscanf(text, "%23[^:]:%d:%d:%d", t.Type, &t.X, &t.Y, &t.Frame) == 4) {
			UpgradeSell::Bench_Hover(t.X, t.Y, t.Type, t.Frame);
		}
	}
	// Bench only: [Benchmark] UpgradeDropLook=0..4 (structfxmath.h DROP_LOOKS, default 4) draws installs in that look;
	// UpgradeDropTrace=yes writes each posed frame as an [UPGRADEDROP] line. Render only.
	StructFX::Set_Drop_Look(ini.Get_Int("Benchmark", "UpgradeDropLook", StructFxMath::DROP_LOOK_DEFAULT), ini.Get_Bool("Benchmark", "UpgradeDropTrace", false));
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
		t.LampColor = -1;
		if (text[0] != 0 && sscanf(text, "%23[^:]:%d:%d:%d:%d", t.Type, &t.X, &t.Y, &t.Select, &t.LampColor) >= 3) {
			_PlaceTests.push_back(t);
		}
	}
	_MassBattle = {};
	{
		char text[96];
		ini.Get_String("Benchmark", "MassBattle", "", text, sizeof(text));
		int per = 0, cx = 0, cy = 0, rad = 14, fr = 15;
		if (text[0] != 0 && sscanf(text, "%d:%d:%d:%d:%d", &per, &cx, &cy, &rad, &fr) >= 4) {
			_MassBattle.Enabled = (per > 0);
			_MassBattle.PerHouse = std::clamp(per, 1, 10000);
			_MassBattle.CX = cx;
			_MassBattle.CY = cy;
			_MassBattle.Radius = std::clamp(rad, 4, 64);
			_MassBattle.Frame = std::max(5, fr);
		}
	}
	_StructStress = {};
	{
		char text[96];
		ini.Get_String("Benchmark", "StructStress", "", text, sizeof(text));
		int cnt = 0, cx = 0, cy = 0, rad = 26, fr = 12;
		if (text[0] != 0 && sscanf(text, "%d:%d:%d:%d:%d", &cnt, &cx, &cy, &rad, &fr) >= 4) {
			_StructStress.Enabled = (cnt > 0);
			_StructStress.Count = std::clamp(cnt, 8, 2000);
			_StructStress.CX = cx;
			_StructStress.CY = cy;
			_StructStress.Radius = std::clamp(rad, 8, 72);
			_StructStress.Frame = std::max(5, fr);
		}
	}
	_LightStress = {};
	{
		char text[96];
		ini.Get_String("Benchmark", "LightStress", "", text, sizeof(text));
		int lamps = 0, spots = 0, cx = 0, cy = 0, rad = 24, fr = 10;
		if (text[0] != 0 && sscanf(text, "%d:%d:%d:%d:%d:%d", &lamps, &spots, &cx, &cy, &rad, &fr) >= 5) {
			_LightStress.Enabled = (lamps > 0 || spots > 0);
			_LightStress.Lamps = std::clamp(lamps, 0, 1000);
			_LightStress.Spots = std::clamp(spots, 0, 256);
			_LightStress.CX = cx;
			_LightStress.CY = cy;
			_LightStress.Radius = std::clamp(rad, 8, 72);
			_LightStress.Frame = std::max(5, fr);
		}
	}
	_CombinedArms = {};
	{
		char text[96];
		ini.Get_String("Benchmark", "CombinedArms", "", text, sizeof(text));
		int cx = 0, cy = 0, rad = 24, fr = 15;
		if (text[0] != 0 && sscanf(text, "%d:%d:%d:%d", &cx, &cy, &rad, &fr) >= 2) {
			_CombinedArms.Enabled = (cx > 0 && cy > 0);
			_CombinedArms.CX = cx;
			_CombinedArms.CY = cy;
			_CombinedArms.Radius = std::clamp(rad, 10, 72);
			_CombinedArms.Frame = std::max(5, fr);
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
	_AirOrders.clear();
	for (int i = 0; i < 24; i++) {
		char key[32];
		char text[96];
		snprintf(key, sizeof(key), "Air%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		AirOrder order = {};
		if (text[0] != 0 && sscanf(text, "%23[^:]:%7[^:]:%d:%d:%d", order.Type, order.Order, &order.X, &order.Y, &order.Frame) == 5) {
			char * const mark = strchr(order.Type, '#');
			if (mark != NULL) {
				order.Which = atoi(mark + 1);
				*mark = 0;
			}
			_AirOrders.push_back(order);
		}
	}
	_ClickOrders.clear();
	_SuperOrders.clear();
	for (int i = 0; i < 64; i++) {
		char key[32];
		char text[96];
		snprintf(key, sizeof(key), "Click%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		ClickOrder click = {};
		if (text[0] != 0 && sscanf(text, "%d:%d:%d:%d:%d:%d", &click.X, &click.Y, &click.ToX, &click.ToY, &click.Frame, &click.Mouse) >= 5) {
			_ClickOrders.push_back(click);
		}
		if (i >= 8) continue;
		snprintf(key, sizeof(key), "Super%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		SuperOrder fire = {};
		if (text[0] != 0 && sscanf(text, "%23[^:]:%d:%d:%d", fire.Type, &fire.X, &fire.Y, &fire.Frame) == 4) {
			_SuperOrders.push_back(fire);
		}
	}
	_FlyTests.clear();
	_WreckTests.clear();
	for (int i = 0; i < 16; i++) {
		char key[32];
		char text[96];
		snprintf(key, sizeof(key), "Fly%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		FlyTest fly = {};
		if (text[0] != 0 && sscanf(text, "%23[^:]:%d:%d:%d:%d:%d:%23s", fly.Type, &fly.X, &fly.Y, &fly.ToX, &fly.ToY, &fly.Frame, fly.Cargo) >= 6) {
			_FlyTests.push_back(fly);
		}
		snprintf(key, sizeof(key), "Wreck%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		WreckTest wreck = {};
		if (text[0] != 0 && sscanf(text, "%23[^:]:%d", wreck.Type, &wreck.Frame) == 2) {
			_WreckTests.push_back(wreck);
		}
	}
	{
		char text[96];
		int x = 0, y = 0, home = 0;
		ini.Get_String("Benchmark", "Dump", "", text, sizeof(text));
		_DumpCell = (sscanf(text, "%d:%d:%d", &x, &y, &home) >= 2) ? Cell(x, y) : Cell(0, 0);
		_DumpHome = home != 0;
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
	_DepotTest = {};
	{
		char text[64];
		ini.Get_String("Benchmark", "DepotTest", "", text, sizeof(text));
		_DepotTest.Frame = 60;
		if (text[0] == 0 || sscanf(text, "%23[^:]:%d", _DepotTest.Type, &_DepotTest.Frame) < 1) {
			_DepotTest.Type[0] = 0;
		}
	}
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
	_IonStrikes.clear();
	_HarmlessStrikes.clear();
	_JumpjetTests.clear();
	_KillTests.clear();
	for (int i = 0; i < 16; i++) {
		char key[32];
		char text[96];
		snprintf(key, sizeof(key), "Kill%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		KillTest k = {};
		if (text[0] != 0 && sscanf(text, "%d:%d:%d:%d:%d", &k.X, &k.Y, &k.Frame, &k.TibSlot, &k.FillPct) >= 3) {
			k.FillPct = std::clamp(k.FillPct, 0, 100);
			_KillTests.push_back(k);
		}
		snprintf(key, sizeof(key), "IonStrike%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		KillTest ist = {};
		if (text[0] != 0 && sscanf(text, "%d:%d:%d", &ist.X, &ist.Y, &ist.Frame) == 3) {
			_IonStrikes.push_back(ist);
		}
		snprintf(key, sizeof(key), "HarmlessStrike%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		KillTest hst = {};
		if (text[0] != 0 && sscanf(text, "%d:%d:%d", &hst.X, &hst.Y, &hst.Frame) == 3) {
			_HarmlessStrikes.push_back(hst);
		}
	}
	ShaderFX::Bench_Tree_Burn(!ini.Get_Bool("Benchmark", "TreeBurnOff", false));
	ShaderFX::Bench_Jumpjet_Trails(!ini.Get_Bool("Benchmark", "JumpjetTrailOff", false));
	ShaderFX::Bench_Contrails(!ini.Get_Bool("Benchmark", "ContrailOff", false));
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
	{
		char text[256];
		ini.Get_String("Benchmark", "Trace", "", text, sizeof(text));
		_TraceTypes = text[0] != 0 ? std::string("/") + text + "/" : std::string();
		_TraceEvery = std::clamp(ini.Get_Int("Benchmark", "TraceEvery", 5), 1, 300);
		_TraceLast.clear();
		ini.Get_String("Benchmark", "BoxSelect", "", text, sizeof(text));
		if (text[0] == 0 || sscanf(text, "%d:%d:%d", &_BoxSelectFrame, &_BoxSelectX, &_BoxSelectY) != 3) {
			_BoxSelectFrame = 0;
		}
	}
	_CrateDemo = {};
	{
		char text[96];
		ini.Get_String("Benchmark", "CrateDemo", "", text, sizeof(text));
		int x = 0, y = 0, af = 0, cf = 0, df = 0;
		if (text[0] != 0 && sscanf(text, "%d:%d:%d:%d:%d", &x, &y, &af, &cf, &df) == 5) {
			_CrateDemo.Enabled = true;
			_CrateDemo.X = x;
			_CrateDemo.Y = y;
			_CrateDemo.AppearFrame = af;
			_CrateDemo.CaptureFrame = cf;
			_CrateDemo.DisappearFrame = df;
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
	for (int i = 0; i < 16; i++) {
		char key[32];
		char text[96];
		snprintf(key, sizeof(key), "HitBld%d", i);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		AttackTest t = {};
		t.AtBuilding = true;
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
	{
		// Bench scenes for the transmission window, occluders under shroud, the wake fallback and raised ricochets.
		char text[96];
		_TxTest = {};
		ini.Get_String("Benchmark", "TxTest", "", text, sizeof(text));
		if (text[0] != 0 && sscanf(text, "%d:%31[^:]:%d", &_TxTest.Frame, _TxTest.Movie, &_TxTest.PlayMs) < 2) {
			_TxTest.Frame = 0;
		}
		_TxTest.PlayMs = std::clamp(_TxTest.PlayMs, 200, 20000);
		_EmpDemo = {};
		ini.Get_String("Benchmark", "EmpDemo", "", text, sizeof(text));
		if (text[0] != 0 && sscanf(text, "%d:%d:%d:%d:%d", &_EmpDemo.Frame, &_EmpDemo.X, &_EmpDemo.Y, &_EmpDemo.Spread, &_EmpDemo.Duration) != 5) {
			_EmpDemo.Frame = 0;
		}
		_NukeDemo = {};
		ini.Get_String("Benchmark", "NukeDemo", "", text, sizeof(text));
		if (text[0] != 0) {
			int const n = sscanf(text, "%d:%d:%d:%d:%d", &_NukeDemo.Frame, &_NukeDemo.X, &_NukeDemo.Y, &_NukeDemo.Radius, &_NukeDemo.Damage);
			if (n < 3) {
				_NukeDemo.Frame = 0;
			} else {
				if (n < 4) {
					_NukeDemo.Radius = NukeFxMath::DEFAULT_RADIUS_CELLS;
				}
				if (n < 5) {
					_NukeDemo.Damage = NukeFxMath::DEFAULT_PEAK_DAMAGE;
				}
				_NukeDemo.Radius = std::clamp(_NukeDemo.Radius, 3, 25);
				_NukeDemo.Damage = std::clamp(_NukeDemo.Damage, 0, 5000);
			}
		}
		_LiqTibDemo = {};
		ini.Get_String("Benchmark", "LiquidTibDemo", "", text, sizeof(text));
		if (text[0] != 0) {
			int const n = sscanf(text, "%d:%d:%d:%d:%d", &_LiqTibDemo.Frame, &_LiqTibDemo.X, &_LiqTibDemo.Y, &_LiqTibDemo.Radius, &_LiqTibDemo.Damage);
			if (n < 3) {
				_LiqTibDemo.Frame = 0;
			} else {
				if (n < 4) {
					_LiqTibDemo.Radius = LiqTibFxMath::DEFAULT_RADIUS_CELLS;
				}
				if (n < 5) {
					_LiqTibDemo.Damage = LiqTibFxMath::DEFAULT_PEAK_DAMAGE;
				}
				_LiqTibDemo.Radius = std::clamp(_LiqTibDemo.Radius, 3, 25);
				_LiqTibDemo.Damage = std::clamp(_LiqTibDemo.Damage, 0, 5000);
			}
		}
		_GroundShift = {};
		ini.Get_String("Benchmark", "GroundShift", "", text, sizeof(text));
		if (text[0] != 0 && sscanf(text, "%d:%d:%d:%d:%d", &_GroundShift.Frame, &_GroundShift.X, &_GroundShift.Y, &_GroundShift.Radius, &_GroundShift.Levels) != 5) {
			_GroundShift.Frame = 0;
		}
		_WakeDemo = {};
		ini.Get_String("Benchmark", "WakeDemo", "", text, sizeof(text));
		if (text[0] != 0 && sscanf(text, "%d:%d:%d:%d", &_WakeDemo.Frame, &_WakeDemo.Every, &_WakeDemo.X, &_WakeDemo.Y) != 4) {
			_WakeDemo.Frame = 0;
		}
		_WakeDemo.Every = std::max(1, _WakeDemo.Every);
		_RicochetFrom = 0;
		_RicochetEvery = 12;
		_RicochetMark = 0;
		_RicochetX = -1;
		_RicochetY = -1;
		_RicochetDeck = CELL_NONE;
		snprintf(_RicochetAnim, sizeof(_RicochetAnim), "%s", "PIFF");
		ini.Get_String("Benchmark", "RicochetDemo", "", text, sizeof(text));
		if (text[0] != 0 && sscanf(text, "%d:%d:%23[^:]:%d:%d:%d", &_RicochetFrom, &_RicochetEvery, _RicochetAnim, &_RicochetMark, &_RicochetX, &_RicochetY) < 2) {
			_RicochetFrom = 0;
		}
		_RicochetEvery = std::max(1, _RicochetEvery);
		GpuCfx_Bench_Budget(ini.Get_Int("Benchmark", "CfxBudget", -1));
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


static void Mission_Start_Probe_Tick(void)
{
	if (_ReplayAdvanceProbe && Scen != NULL && Frame == 5) {
		if (_ReplayAdvanceStep == 0) {
			_ReplayAdvanceStep = 1;
			_ReplayScreenPasses = 0;
			bool const nod = Scen->PlayerHouse != HOUSE_NONE && HouseTypes[Scen->PlayerHouse] != NULL
				&& _stricmp((char const *)HouseTypes[Scen->PlayerHouse]->IniName, "Nod") == 0;
			bool const picked = Shell_Missions_Replay_Bench((int)Scen->Campaign, nod, Scen->ScenarioName);
			Mission_Replay_Bench_Apply();
			DebugString("[REPLAYADV] before_win picked=%d scen=%s number=%d stage=%d one_time=%d\n",
				(int)picked, Scen->ScenarioName, Scen->Scenario, (int)Scen->Stage, (int)Scen->IsOneTimeOnly);
			Scen->IsSkipScore = false;
			PlayerWins = true;
		} else if (_ReplayAdvanceStep == 1) {
			_ReplayAdvanceStep = 2;
			DebugString("[REPLAYADV] after_win scen=%s number=%d stage=%d one_time=%d\n",
				Scen->ScenarioName, Scen->Scenario, (int)Scen->Stage, (int)Scen->IsOneTimeOnly);
		}
	}
	if (!_MissionStartProbe || Frame != 5) return;
	if (Campaigns.Count() == 0) Init_Campaigns();
	bool const firestorm = Get_Required_Addon() == ADDON_FIRESTORM;
	DebugString("[MISSIONSTART] rules=%s\n", firestorm ? "firestorm" : "tiberian_sun");
	struct {char const * Name; bool Nod; bool FS;} const all[] = {{"GDI1", false, false}, {"NOD1", true, false}, {"GDIFS", false, true}, {"NODFS", true, true}};
	for (auto const & entry : all) {
		int const id = (int)CampaignClass::From_Name(entry.Name);
		if (id == (int)CAMPAIGN_NONE || entry.FS != firestorm) continue;
		Shell_Missions_Start_Probe(id, entry.Nod);
	}
}


static void Campaign_Probe_Tick(void)
{
	if (!_CampaignProbe || PlayerPtr == NULL) return;
	if (Frame == 5) {
		DebugString("[CAMPAIGNPROBE] frame=%d scen=%s session=%d definitive=%d ion_rules=%d storm_before=%d vet_cap=%.2f mcv_scen=%d mcv_global=%d\n",
			(int)Frame, Scen != NULL ? Scen->ScenarioName : "", (int)Session.Type,
			(int)Rulesets::Is_Definitive(), (int)RuleGate::Ion_Storm_Rules(),
			(int)IonStormClass::Is_Ion_Storm_Active(),
			Rule != NULL ? Rule->VeteranCap : -1.0,
			Scen != NULL ? (int)Scen->Special.IsMCVDeploy : -1,
			(int)Special.IsMCVDeploy);

		for (char const * uname : {"LPST", "NLPST", "MCV", "NMCV"}) {
			UnitType const ut = UnitTypeClass::From_Name(uname);
			int const lvl = (ut != UNIT_NONE) ? UnitTypes[(int)ut]->Level : -999;
			DebugString("[CAMPAIGNPROBE] unittype %s id=%d level=%d\n", uname, (int)ut, lvl);
		}

		{
			VeterancyClass vet;
			int kills = 0;
			while (!vet.Is_Elite() && kills < 50) {
				vet.Made_A_Kill(100, 1000);
				kills++;
			}
			DebugString("[CAMPAIGNPROBE] vet_probe kills=%d exp=%.2f is_vet=%d is_elite=%d\n",
				kills, vet.Experience, (int)vet.Is_Veteran(), (int)vet.Is_Elite());
		}

		bool found_yard = false;
		for (int i = 0; i < Buildings.Count(); i++) {
			BuildingClass * b = Buildings[i];
			if (b == NULL || b->IsInLimbo || b->House != PlayerPtr || !b->Class->IsConstructionYard) continue;
			found_yard = true;
			DebugString("[CAMPAIGNPROBE] yard %s owner=%s can_redeploy=%d can_move=%d self_action=%d\n",
				b->Class->IniName.c_str(), b->House->Class->IniName.c_str(),
				(int)b->Can_Redeploy_Yard(), (int)b->Can_Player_Move(), (int)b->What_Action(b));
		}
		if (!found_yard) {
			StructType const cy_id = BuildingTypeClass::From_Name("GACNST");
			BuildingClass * cy = (cy_id != STRUCT_NONE) ? (BuildingClass *)BuildingTypes[(int)cy_id]->Create_One_Of(PlayerPtr) : NULL;
			if (cy != NULL) {
				DebugString("[CAMPAIGNPROBE] yard %s owner=%s can_redeploy=%d can_move=%d self_action=%d\n",
					cy->Class->IniName.c_str(), cy->House->Class->IniName.c_str(),
					(int)cy->Can_Redeploy_Yard(), (int)cy->Can_Player_Move(), (int)cy->What_Action(cy));
				delete cy;
			}
		}

		InfantryType const eng_id = InfantryTypeClass::From_Name("ENGINEER");
		InfantryClass * eng = (eng_id != INFANTRY_NONE) ? (InfantryClass *)InfantryTypes[(int)eng_id]->Create_One_Of(PlayerPtr) : NULL;
		for (int i = 0; eng != NULL && i < Buildings.Count(); i++) {
			BuildingClass * b = Buildings[i];
			if (b == NULL || b->IsInLimbo) continue;
			char const * bname = b->Class->IniName.c_str();
			bool const interesting = (_stricmp(bname, "CAMACH") == 0 || _stricmp(bname, "CA0008") == 0 || _stricmp(bname, "CAHOSP") == 0 || _stricmp(bname, "CA0004") == 0);
			if (!interesting) continue;
			DebugString("[CAMPAIGNPROBE] tech_pre %s cell=%d,%d owner=%s ally=%d obj=%d cap_ally=%d eng_action=%d is_capture=%d\n",
				bname, (int)b->Center_Coord().As_Cell().X, (int)b->Center_Coord().As_Cell().Y,
				b->House->Class->IniName.c_str(), (int)PlayerPtr->Is_Ally(b),
				(int)Objective::Is_Objective(b, PlayerPtr), (int)b->Is_Engineer_Capturable_Ally(PlayerPtr),
				(int)eng->What_Action(b), (int)(eng->What_Action(b) == ACTION_CAPTURE));
			if (_stricmp(bname, "CA0004") == 0) {
				InfantryType const e1_id = InfantryTypeClass::From_Name("E1");
				InfantryClass * e1 = (e1_id != INFANTRY_NONE) ? (InfantryClass *)InfantryTypes[(int)e1_id]->Create_One_Of(PlayerPtr) : NULL;
				if (e1 != NULL) {
					b->Cargo.Attach(e1);
					b->House = PlayerPtr;
					b->Eject_Garrison(true);
				}
				DebugString("[CAMPAIGNPROBE] ca0004_post_eject owner=%s ally=%d obj=%d cap_ally=%d eng_action=%d is_capture=%d\n",
					b->House->Class->IniName.c_str(), (int)PlayerPtr->Is_Ally(b),
					(int)Objective::Is_Objective(b, PlayerPtr), (int)b->Is_Engineer_Capturable_Ally(PlayerPtr),
					(int)eng->What_Action(b), (int)(eng->What_Action(b) == ACTION_CAPTURE));
			}
		}
		if (eng != NULL) {
			delete eng;
		}

		if (!IonStormClass::Is_Ion_Storm_Active()) {
			IonStormClass::Ion_Storm_Begin(300, 0);
		}
	}

	if (Frame == 8 && CurrentObject.Count() == 0) {
		for (int i = 0; i < Infantry.Count(); i++) {
			InfantryClass * inf = Infantry[i];
			if (inf != NULL && !inf->IsInLimbo && inf->IsDown && inf->House == PlayerPtr && inf->Stance == STANCE_GUARD) {
				inf->IsSelected = false;
				inf->Select();
			}
		}
		for (int i = 0; i < Units.Count(); i++) {
			UnitClass * unit = Units[i];
			if (unit != NULL && !unit->IsInLimbo && unit->IsDown && unit->House == PlayerPtr && unit->Stance == STANCE_GUARD) {
				unit->IsSelected = false;
				unit->Select();
			}
		}
		DebugString("[CAMPAIGNPROBE] guard_selected count=%d\n", CurrentObject.Count());
	}

	if (Frame == 10) {
		DebugString("[CAMPAIGNPROBE] frame=10 storm_active=%d\n", (int)IonStormClass::Is_Ion_Storm_Active());
		for (int i = 0; i < PlayerPtr->SuperWeapon.Count(); i++) {
			SuperClass * sw = PlayerPtr->SuperWeapon[i];
			if (sw == NULL || sw->Class == NULL) continue;
			char const * sname = sw->Class->IniName.c_str();
			if (!SuperClass::Support_Arrives_From_Edge(sw->Class) && _stricmp(sname, "GDIAirRaid") != 0 && _stricmp(sname, "GDIDropship") != 0) continue;
			bool const was_present = sw->Is_Present();
			sw->Enable(false, false, true);
			sw->Forced_Charge(false);
			DebugString("[CAMPAIGNPROBE] super %s ready=%d storm_bound=%d can_place=%d\n",
				sname, (int)sw->Is_Ready(), (int)sw->Is_Storm_Bound(), (int)sw->Can_Place());
			if (!was_present) {
				sw->Remove();
			}
		}
	}

	if (Frame == 15) {
		for (int i = 0; i < Buildings.Count(); i++) {
			BuildingClass * b = Buildings[i];
			if (b == NULL || b->IsInLimbo) continue;
			char const * bname = b->Class->IniName.c_str();
			if (_stricmp(bname, "CAMACH") != 0 && _stricmp(bname, "CA0008") != 0 && _stricmp(bname, "CAHOSP") != 0 && _stricmp(bname, "CA0004") != 0) continue;
			bool const cap = b->Captured(PlayerPtr);
			DebugString("[CAMPAIGNPROBE] capture_exec %s ok=%d new_owner=%s\n",
				bname, (int)cap, b->House->Class->IniName.c_str());
		}
	}
}


static UnitClass * Depot_Test_Unit(int id)
{
	for (int i = 0; i < Units.Count(); i++) {
		UnitClass * unit = Units[i];
		if (unit != NULL && unit->IsActive && unit->Fetch_ID() == id) {
			return(unit);
		}
	}
	return(NULL);
}


static BuildingClass * Depot_Test_Depot(void)
{
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass * b = Buildings[i];
		if (b != NULL && b->IsActive && b->Fetch_ID() == _DepotTest.DepotID) {
			return(b);
		}
	}
	return(NULL);
}


static int Depot_Test_Index(TechnoClass const * techno)
{
	for (int k = 0; k < 5; k++) {
		if (techno != NULL && techno->Fetch_ID() == _DepotTest.VehicleID[k]) {
			return(k);
		}
	}
	return(techno == NULL ? -1 : 9);
}


static void Depot_Test_Order(int k, BuildingClass * depot)
{
	UnitClass * unit = Depot_Test_Unit(_DepotTest.VehicleID[k]);
	if (unit == NULL || depot == NULL) {
		DebugString("[VIEWDIAG] depottest frame=%d order v%d: missing\n", (int)Frame, k);
		return;
	}
	// The depot's own answer, which alone decided the action before the line took busy depots.
	RadioMessageType const can_load = unit->Transmit_Message(RADIO_CAN_LOAD, depot);
	ActionType const action = unit->What_Action(depot, false);
	bool const taken = unit->Active_Click_With(action, depot, false);
	DebugString("[VIEWDIAG] depottest frame=%d order v%d id=%d action=%d (enter=%d select=%d) can_load_roger=%d accepted=%d pad_busy=%d pad_holder=v%d dist=%d\n",
		(int)Frame, k, unit->Fetch_ID(), (int)action, (int)ACTION_ENTER, (int)ACTION_SELECT, (int)(can_load == RADIO_ROGER), (int)taken, (int)depot->In_Radio_Contact(),
		Depot_Test_Index(depot->Contact_With_Whom()), unit->Distance(depot->Center_Coord()) / CELL_LEPTON_W);
}


static void Depot_Test_Tick(void)
{
	DepotTest & t = _DepotTest;
	if (t.Type[0] == 0 || PlayerPtr == NULL) {
		return;
	}
	if (t.Step == 0) {
		if (Frame != t.Frame) {
			return;
		}
		t.Step = 1;
		UnitType const id = UnitTypeClass::From_Name(t.Type);
		BuildingTypeClass const * type = Rule->RepairBay;
		Cell yard = CELL_NONE;
		if (PlayerPtr->ConYards.Count() > 0) {
			yard = PlayerPtr->ConYards[0]->Center_Coord().As_Cell();
		}
		for (int i = 0; i < Buildings.Count() && yard == CELL_NONE; i++) {
			if (Buildings[i] != NULL && Buildings[i]->House == PlayerPtr && !Buildings[i]->IsInLimbo) {
				yard = Buildings[i]->Center_Coord().As_Cell();
			}
		}
		for (int i = 0; i < Units.Count() && yard == CELL_NONE; i++) {
			if (Units[i] != NULL && Units[i]->House == PlayerPtr && !Units[i]->IsInLimbo) {
				yard = Units[i]->Center_Coord().As_Cell();
			}
		}
		if (id == UNIT_NONE || type == NULL || yard == CELL_NONE) {
			DebugString("[VIEWDIAG] depottest: no type %s, depot type or base\n", t.Type);
			t.Type[0] = 0;
			return;
		}
		PlayerPtr->Refund_Money(20000);
		BuildingClass * depot = NULL;
		Cell at = CELL_NONE;
		for (int ring = 5; ring < 14 && depot == NULL; ring++) {
			for (int side = 0; side < 4 && depot == NULL; side++) {
				Cell const cell(yard.X + (side == 0 ? ring : side == 1 ? -ring - 2 : 0), yard.Y + (side == 2 ? ring : side == 3 ? -ring - 2 : 0));
				if (!Map.In_Radar(cell) || !type->Legal_Placement(cell, PlayerPtr)) {
					continue;
				}
				BuildingClass * b = (BuildingClass *)type->Create_One_Of(PlayerPtr);
				if (b != NULL && b->Unlimbo(Coord(cell), DIR_N)) {
					depot = b;
					at = cell;
				} else if (b != NULL) {
					delete b;
				}
			}
		}
		if (depot == NULL) {
			DebugString("[VIEWDIAG] depottest: no place for the depot\n");
			t.Type[0] = 0;
			return;
		}
		t.DepotID = depot->Fetch_ID();
		int const dx = (at.X > yard.X) ? 1 : (at.X < yard.X ? -1 : 0);
		int const dy = (at.Y > yard.Y) ? 1 : (at.Y < yard.Y ? -1 : 0);
		static int const reach[5] = {5, 16, 13, 10, 7};
		for (int k = 0; k < 5; k++) {
			for (int tries = 0; tries < 24 && t.VehicleID[k] == 0; tries++) {
				int const side = (tries % 2 == 0) ? tries / 2 : -(tries / 2) - 1;
				Cell const cell(at.X + 1 + dx * reach[k] + dy * side, at.Y + 1 + dy * reach[k] + dx * side);
				UnitClass * unit = (UnitClass *)UnitTypes[(int)id]->Create_One_Of(PlayerPtr);
				if (unit != NULL && Map.In_Radar(cell) && unit->Unlimbo(Coord(cell, 0), DIR_SE)) {
					unit->Strength = std::max(1, (int)unit->Class->MaxStrength / 8);
					unit->Assign_Mission(MISSION_GUARD);
					t.VehicleID[k] = unit->Fetch_ID();
					DebugString("[VIEWDIAG] depottest made v%d id=%d %s at %d,%d strength=%d\n", k, unit->Fetch_ID(), t.Type, (int)cell.X, (int)cell.Y, unit->Strength);
				} else if (unit != NULL) {
					delete unit;
				}
			}
		}
		DebugString("[VIEWDIAG] depottest depot id=%d %s at %d,%d yard %d,%d\n", t.DepotID, type->IniName.c_str(), (int)at.X, (int)at.Y, (int)yard.X, (int)yard.Y);
		t.StepFrame = Frame;
		t.LastContact = -1;
		return;
	}
	BuildingClass * depot = Depot_Test_Depot();
	if (depot == NULL) {
		if (t.Step < 99) {
			DebugString("[VIEWDIAG] depottest frame=%d depot gone\n", (int)Frame);
			t.Step = 99;
		}
		return;
	}
	if (t.Step == 1 && Frame >= t.StepFrame + 90 && depot->Mission != MISSION_CONSTRUCTION) {
		Depot_Test_Order(0, depot);
		t.Step = 2;
		t.StepFrame = Frame;
	} else if (t.Step == 2) {
		if (Depot_Test_Index(depot->Contact_With_Whom()) == 0) {
			t.Step = 3;
			t.StepFrame = Frame;
		} else if (Frame > t.StepFrame + 900) {
			DebugString("[VIEWDIAG] depottest frame=%d v0 never reached the pad\n", (int)Frame);
			t.Step = 3;
			t.StepFrame = Frame;
		}
	} else if (t.Step >= 3 && t.Step <= 6 && Frame >= t.StepFrame + 40) {
		Depot_Test_Order(t.Step - 2, depot);
		t.Step++;
		t.StepFrame = Frame;
	} else if (t.Step == 7 && Frame >= t.StepFrame + 40) {
		UnitClass * unit = Depot_Test_Unit(t.VehicleID[2]);
		if (unit != NULL) {
			Cell const away = Cell(unit->Center_Coord().As_Cell().X - 6, unit->Center_Coord().As_Cell().Y + 6);
			bool const taken = unit->Active_Click_With(ACTION_MOVE, away, false);
			DebugString("[VIEWDIAG] depottest frame=%d reorder v2 to %d,%d accepted=%d\n", (int)Frame, (int)away.X, (int)away.Y, (int)taken);
		}
		t.Step = 8;
		t.StepFrame = Frame;
	}

	int const holder = Depot_Test_Index(depot->Contact_With_Whom());
	if (holder != t.LastContact) {
		UnitClass const * h = (UnitClass const *)depot->Contact_With_Whom();
		DebugString("[VIEWDIAG] depottest frame=%d pad holder v%d -> v%d strength=%d\n", (int)Frame, t.LastContact, holder,
			(h != NULL && h->RTTI == RTTI_UNIT) ? h->Strength : -1);
		t.LastContact = holder;
	}
	for (int k = 0; k < 5; k++) {
		UnitClass const * unit = Depot_Test_Unit(t.VehicleID[k]);
		if (unit == NULL || unit->IsInLimbo) {
			continue;
		}
		Cell const at = unit->Center_Coord().As_Cell();
		if (unit->NearbyObject == depot && depot->Contact_With_Whom() != unit && Map[at].Cell_Building() == depot) {
			if (at == depot->Center_Coord().As_Cell()) {
				DebugString("[VIEWDIAG] depottest frame=%d VIOLATION v%d on the pad while v%d has it\n", (int)Frame, k, holder);
			} else {
				DebugString("[VIEWDIAG] depottest frame=%d v%d crosses depot cell %d,%d off the pad while v%d has it\n", (int)Frame, k, (int)at.X, (int)at.Y, holder);
			}
		}
	}
	if (Frame % 30 == 0) {
		std::string line;
		for (int k = 0; k < 5; k++) {
			UnitClass const * unit = Depot_Test_Unit(t.VehicleID[k]);
			char part[160];
			if (unit == NULL) {
				std::snprintf(part, sizeof(part), " v%d:gone", k);
			} else {
				Cell const c = unit->Center_Coord().As_Cell();
				std::snprintf(part, sizeof(part), " v%d:%d,%d hp=%d m=%d line=%d sent=%d turn=%d nav=%d", k, (int)c.X, (int)c.Y, unit->Strength, (int)unit->Mission,
					(int)(unit->NearbyObject == depot), unit->DepotLineFrame, (int)(unit->NearbyObject == depot && unit->Depot_Has_Turn(depot)), (int)(unit->NavCom != NULL));
			}
			line += part;
		}
		DebugString("[VIEWDIAG] depottest frame=%d step=%d holder=v%d%s\n", (int)Frame, t.Step, holder, line.c_str());
	}
}


// SaveLoadFrame probe: the chatter voice seeds of vehicles and structures, so a log shows whether a
// save and load keep them (SaveStamps::Voice_Seed). Order independent; IDs are saved with the objects.
static void Log_Voice_Seeds(char const * when)
{
	int seeded = 0;
	unsigned sum = 0;
	auto add = [&](TechnoClass const * t) {
		if (t == NULL || t->VoiceSeed < 0) return;
		seeded++;
		sum += (static_cast<unsigned>(t->ID) * 2654435761u) ^ static_cast<unsigned>(t->VoiceSeed);
	};
	for (int i = 0; i < Units.Count(); i++) add(Units[i]);
	for (int i = 0; i < Buildings.Count(); i++) add(Buildings[i]);
	DebugString("[VIEWDIAG] saveload_voice when=%s seeded=%d sum=%08x\n", when, seeded, sum);
}


void Viewdiag_Tick(void)
{
	Urban_Soak_Tick();
	Regress_Bench_Tick();
	Flare_Showcase_Tick();
	Campaign_Probe_Tick();
	Mission_Start_Probe_Tick();
	for (std::pair<int, int> const & at : _EffectsOffAt) {
		if ((int)Frame >= at.first) {
			_EffectsOff = at.second;
		}
	}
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
	static int wheel_demo_seen = -1;
	if (_WheelDemoScript[0] != '\0' && _WheelDemoFrame >= 0 && (int)Frame >= _WheelDemoFrame - 10 && (int)Frame != wheel_demo_seen) {
		wheel_demo_seen = (int)Frame;
		Hud_Wheel_Demo(_WheelDemoScript, (int)Frame - _WheelDemoFrame);
	}
	if (_ScrollPath && TacticalMap != NULL && Frame >= _ScrollFrom) {
		// A fixed path around the starting view: the camera is presentation state, not simulation state.
		if (!_ScrollStarted) {
			_ScrollOrigin = TacticalMap->Get_Tactical_Position();
			_ScrollStarted = true;
		}
		int const t = ((int)Frame - _ScrollFrom) * _ScrollSpeed;
		TacticalMap->Set_Tactical_Position(_ScrollOrigin + Point2D(Triangle(t, 1400) - 700, Triangle(t * 5 / 8, 800) - 400));
	}
	if (_ZoomPlayFrame >= 0 && Frame >= _ZoomPlayFrame && TacticalMap != NULL) {
		if (_ZoomPlayNext == 0) {
			_ZoomPlayFrom = timeGetTime();
		}
		for (; _ZoomPlayNext < _ZoomPlay.size() && int(timeGetTime() - _ZoomPlayFrom) >= _ZoomPlay[_ZoomPlayNext].Ms; ++_ZoomPlayNext) {
			ZoomPlayStep const & step = _ZoomPlay[_ZoomPlayNext];
			DebugString("[ZOOMPLAY] frame=%d ms=%d step=%c %d %d from zoom %.2f\n", (int)Frame, int(timeGetTime() - _ZoomPlayFrom), step.Kind, step.A, step.B, Camera_Zoom());
			if (step.Kind == 'g') {
				TacticalMap->Set_Tactical_Position(Coord(Cell(short(step.A), short(step.B)), 0));
			} else if (step.Kind == 'e') {
				_ZoomTestUntil = Frame + step.A;
			} else if (step.Kind == 'q') {
				_ZoomPlayOver = true;
			} else {
				Camera_Zoom_Step(float(step.A), false);
			}
		}
	}
	if (_ZoomTestUntil >= 0 && Frame <= _ZoomTestUntil && TacticalMap != NULL) {
		// Scroll input every frame of the test, applied as the main loop applies it before a frame is drawn.
		int distance = 16;
		Map.Scroll_Map(FACING_E, distance, true);
		TacticalMap->AI();
	}
	if (_Zoom > 1.0f && TacticalMap != NULL && Frame >= 3 && Frame <= 90 && Camera_Zoom_Target() < _Zoom - 0.01f) {
		// Asked again while the target is short of it: the start of a match puts the zoom back to its starting value.
		Camera_Zoom_Step(1.0f, false);
		DebugString("[VIEWDIAG] zoom asked=%.2f takes_input=%d target=%.2f\n", _Zoom, (int)Camera_Zoom_Takes_Input(), Camera_Zoom_Target());
	}
	if (_BannerFrame >= 0 && TacticalMap != NULL && Frame >= _BannerFrame && Frame <= _BannerFrame + 300) {
		TacticalMap->Flash_Visual_Mode_Banner("INTERFACE TEXT OVER THE BATTLEFIELD - HDR10 ZOOM CHECK");
	}
	for (int i = 0; i < 4; i++) {
		if (_HdrToggleAt[i] > 0 && Frame == _HdrToggleAt[i]) {
			Options.HdrOutput = std::clamp(_HdrToggleTo[i], 0, 2);
			Video_Apply_Display_Options();
			DebugString("[VIEWDIAG] HDR output setting %d at frame %d\n", Options.HdrOutput, (int)Frame);
		}
	}
	if (_HudTabCycle > 0 && Frame >= _HudTabCycle && ((Frame - _HudTabCycle) % 60) == 0) {
		// A test run's stills only: the tab shown is interface state, never the simulation's.
		Map.Set_Active_Tab(((Frame - _HudTabCycle) / 60) % 4);
	}
	if ((_ForceSelect || _ForceDamage || _ForceRepair || _ForcePowerOff || _ForceLoad) && TacticalMap != NULL && Frame >= 2) {
		Force_Indicators();
	}
	if (_PauseAt > 0 && Frame >= _PauseAt && _PauseState == 0 && SpecialDialog == SDLG_NONE) {
		SpecialDialog = SDLG_OPTIONS;
		_PauseState = 1;
		DebugString("[VIEWDIAG] pause: menu asked at frame %d\n", (int)Frame);
	}
	bool const recording = _BurstCount > 0 && Frame >= _BurstFrom && Frame < _BurstFrom + _BurstCount;
	VfxDemo::FilmSamples = recording ? VfxDemo::FilmRate : 1;
	if (recording && Frame != _BurstLast && VfxDemo::FilmSamples == 1) {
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
	for (SoilDemo const & d : _SoilDemos) {
		if (Frame != d.Frame || !Map.In_Radar(Cell(d.X, d.Y))) {
			continue;
		}
		Cell const at(d.X, d.Y);
		int const before = Map[at].Height * 32 + Map[at].Ramp;
		Coord ground = at.As_Coord();
		ground.Z = Map.Get_Height_GL(ground);
		int tries = 0;
		if (std::strcmp(d.Kind, "blast") == 0) {
			WarheadTypeClass const * warhead = WarheadTypeClass::From_Name("HE");
			if (warhead != NULL) {
				Explosion_Damage(ground, 1000, NULL, warhead);
				tries = 1;
			}
		} else if (std::strcmp(d.Kind, "storm") == 0) {
			while (tries < 12 && Map[at].Height * 32 + Map[at].Ramp == before) {
				IonStormClass::Lightning_Bolt(at);
				tries++;
			}
		} else if (std::strcmp(d.Kind, "meteor") == 0) {
			VoxelAnimType const type = VoxelAnimTypeClass::From_Name("METEOR01");
			if (type != VANIM_NONE) {
				new VoxelAnimClass(VoxelAnimTypes[type], ground, NULL);
				tries = 1;
			}
		} else if (std::strcmp(d.Kind, "veinhole") == 0) {
			new OverlayClass(OverlayTypes[OVERLAY_VEINHOLE], at);
			tries = 1;
		} else if (std::strcmp(d.Kind, "level") == 0) {
			StructType const type = BuildingTypeClass::From_Name("GAPAVE");
			// The levelling reaches only near a base: the owner of the nearest building levels (the bench player only watches).
			HouseClass * owner = NULL;
			int best = INT_MAX;
			for (int index = 0; index < Buildings.Count(); index++) {
				BuildingClass const * building = Buildings[index];
				if (building == NULL || building->IsInLimbo || building->House == NULL) {
					continue;
				}
				int const dist = std::abs(building->PositionCell.X - d.X) + std::abs(building->PositionCell.Y - d.Y);
				if (dist < best) {
					best = dist;
					owner = building->House;
				}
			}
			if (type != STRUCT_NONE && owner != NULL) {
				tries = PavePlan::Bench_Level(owner, BuildingTypes[type], at, Cell(d.X1, d.Y1));
			}
		}
		DebugString("[VIEWDIAG] soil demo %s at %d,%d frame %d: %d (height %d -> %d, ramp %d)\n", d.Kind, d.X, d.Y, (int)Frame, tries,
			before / 32, (int)Map[at].Height, (int)Map[at].Ramp);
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
	if ((_VeinCensus > 0 && Frame % _VeinCensus == 0) || (_VeinDump > 0 && Frame % _VeinDump == 0)) {
		for (int i = 0; i < VeinholeMonsterClass::VeinholeMonsters.Count(); i++) {
			VeinholeMonsterClass const * m = VeinholeMonsterClass::VeinholeMonsters[i];
			if (m == NULL || m->GrowthState == NULL) continue;
			int owned = 0, full = 0, ramps = 0, claimed = 0;
			for (int dy = -48; dy <= 48; dy++) {
				for (int dx = -48; dx <= 48; dx++) {
					Cell const c(m->CellID.X + dx, m->CellID.Y + dy);
					if (!Map.Is_Valid(c)) continue;
					int const index = Map_Cell_Index(c);
					if (index < 0 || index >= Map_Cell_Count() || !m->GrowthState[index]) continue;
					CellClass const & cc = Map[c];
					claimed++;
					if (cc.Overlay != OVERLAY_VEINS) continue;
					owned++;
					if (cc.OverlayData >= OVERLAYDATA_FIRST_SOLID_VEIN) full++;
					if (cc.Ramp != RAMP_NONE) ramps++;
				}
			}
			DebugString("[VEINCENSUS] frame=%d hole=%d at=%d,%d dead=%d growthcount=%d veincount=%d queue=%d claimed=%d veins=%d full=%d ramps=%d\n",
				(int)Frame, i, (int)m->CellID.X, (int)m->CellID.Y, m->IsDead ? 1 : 0, m->GrowthCount, m->VeinCount,
				m->GrowthQueue != NULL ? m->GrowthQueue->Count() : -1, claimed, owned, full, ramps);
			if (_VeinDump > 0 && Frame % _VeinDump == 0) {
				// One token a cell: overlay:data:ramp:land:height:can_place:tile:tile name:owned by this hole.
				DebugString("[VEINDUMP] hole %d %d,%d\n", i, (int)m->CellID.X, (int)m->CellID.Y);
				for (int dy = -28; dy <= 28; dy++) {
					char line[5200];
					int n = 0;
					for (int dx = -28; dx <= 28 && n < 4400; dx++) {
						Cell const c(m->CellID.X + dx, m->CellID.Y + dy);
						if (!Map.Is_Valid(c)) { n += std::snprintf(line + n, sizeof(line) - n, " x"); continue; }
						CellClass & cc = Map[c];
						int const t = (cc.ITType >= 0 && cc.ITType < IsometricTileTypes.Count()) ? int(cc.ITType) : -1;
						int const index = Map_Cell_Index(c);
						n += std::snprintf(line + n, sizeof(line) - n, " %d:%d:%d:%d:%d:%d:%d:%s:%d",
							(int)cc.Overlay, (int)cc.OverlayData, (int)cc.Ramp, (int)cc.Land_Type(), (int)cc.Height, cc.Can_Place_Veins() ? 1 : 0, t,
							t >= 0 ? (char const *)IsometricTileTypes[t]->IniName : "-",
							(index >= 0 && index < Map_Cell_Count() && m->GrowthState[index]) ? 1 : 0);
					}
					DebugString("[VEINDUMP] %d %d%s\n", i, dy, line);
				}
			}
		}
	}
	if (_WeatherTrace) {
		DebugString("[WXTRACE] frame=%d wind=%d type=%d precip=%d rain=%d dust=%d ion=%d storm=%d light=%d windspd=%d gashalf=%d\n",
			(int)Frame, IonStormClass::Sim_Wind_Direction(), (int)IonStormClass::Get_Weather(),
			IonStormClass::Weather_Precip_Level(), IonStormClass::Sim_Rain_Level(), IonStormClass::Sim_Dust_Level(),
			IonStormClass::Weather_Ion_Level(), IonStormClass::Weather_Storm_Level(), IonStormClass::Weather_Daylight(),
			IonStormClass::Sim_Wind_Speed(), ParticleClass::Sim_Gas_Wind_Half_Step());
		if (GasSystem != nullptr) {
			auto const & clouds = GasSystem->Particles();
			for (int i = 0; i < clouds.Count(); ++i) {
				auto const & p = *clouds[i];
				if (p.Class->BehavesLike != BEHAVIOR_GAS) continue;
				DebugString("[GASTRACE] frame=%d id=%d pos=%d,%d,%d drift=%d,%d effect=%d damage=%d\n",
					(int)Frame, (int)p.Fetch_ID(), p.PositionCoord.X, p.PositionCoord.Y, p.PositionCoord.Z,
					p.GasDrift.X, p.GasDrift.Y, p.Class->WindEffect, p.Class->Damage);
			}
		}
	}
	if (_VeinholeWake > 0 && Frame == _VeinholeWake) {
		for (int i = 0; i < VeinholeMonsterClass::VeinholeMonsters.Count(); ++i) {
			VeinholeMonsterClass * m = VeinholeMonsterClass::VeinholeMonsters[i];
			if (m && !m->IsDead && m->Strength > 1) {
				int damage = 1;
				m->Take_Damage(damage, 0, Rule->C4Warhead, NULL, true, false);
			}
		}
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
	if (_DefeatProbe > 0 && (Frame == _DefeatProbe || Frame == _DefeatProbe + 60)) {
		bool const resign = Frame != _DefeatProbe;
		for (int i = 0; i < Houses.Count(); i++) {
			HouseClass * house = Houses[i];
			if (house == NULL || house == PlayerPtr || house->IsDefeated || house->Is_Human_Player() || house->Class->IsMultiplayPassive || !house->Class->IsMultiplay) continue;
			if (_DefeatProbeName[resign ? 1 : 0][0] != '\0') {
				house->IniName = _DefeatProbeName[resign ? 1 : 0];
			}
			if (_DefeatProbeHuman) {
				house->IsHuman = true;
			}
			DebugString("[VIEWDIAG] defeat_probe frame=%d house=%s resign=%d human=%d\n", (int)Frame, (char const *)house->IniName, (int)resign, (int)house->Is_Human_Player());
			if (resign) Speech_Note_Resign(house);
			house->MPlayer_Defeated();
			break;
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
	for (TrainTest const & t : _TrainTests) {
		if (PlayerPtr == NULL || Frame != t.Frame) continue;
		InfantryType const id = InfantryTypeClass::From_Name(t.Type);
		if (id != INFANTRY_NONE) {
			DebugString("[VIEWDIAG] train %s frame=%d -> %d\n", t.Type, (int)Frame, (int)PlayerPtr->Begin_Production(RTTI_INFANTRYTYPE, id));
		} else {
			UnitType const uid = UnitTypeClass::From_Name(t.Type);
			if (uid != UNIT_NONE) {
				bool const on_sidebar = Map.Is_On_Sidebar(RTTI_UNITTYPE, uid);
				ProdFailType const res = PlayerPtr->Begin_Production(RTTI_UNITTYPE, uid);
				DebugString("[VIEWDIAG] build %s frame=%d on_sidebar=%d -> %d credits=%d tib=%d/%d\n",
					t.Type, (int)Frame, (int)on_sidebar, (int)res,
					PlayerPtr->Credits, PlayerPtr->Tiberium.Get_Total_Amount(), PlayerPtr->Capacity);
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
	if (_IndDemo.Enabled && PlayerPtr != NULL && (Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH)) {
		if (!_IndDemo.Spawned && Frame == 15) {
			_IndDemo.Spawned = true;
			while (CurrentObject.Count() > 0) {
				CurrentObject[0]->Unselect();
			}
			// Auto-anchor near player ConYard / first unit when CX <= 0.
			int cx = _IndDemo.CX;
			int cy = _IndDemo.CY;
			if (cx <= 0 || cy <= 0) {
				if (PlayerPtr->ConYards.Count() > 0) {
					Cell const b = PlayerPtr->ConYards[0]->Center_Coord().As_Cell();
					cx = b.X + 4;
					cy = b.Y + 4;
				} else if (Units.Count() > 0) {
					Cell const b = Units[0]->Center_Coord().As_Cell();
					cx = b.X;
					cy = b.Y;
				} else {
					cx = 64; cy = 64;
				}
				_IndDemo.CX = cx;
				_IndDemo.CY = cy;
			}
			auto place_u = [&](char const * uname, int ox, int oy, Dir256 dir) -> UnitClass * {
				UnitType const uid = UnitTypeClass::From_Name(uname);
				if (uid == UNIT_NONE) return NULL;
				for (int r = 0; r < 6; r++) {
					for (int dy = -r; dy <= r; dy++) {
						for (int dx = -r; dx <= r; dx++) {
							if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
							Cell const c(cx + ox + dx, cy + oy + dy);
							if (!Map.In_Radar(c) || !Map.In_Playable_Radar(c)) continue;
							if (Map[c].Cell_Techno() != NULL || Map[c].Cell_Building() != NULL) continue;
							UnitClass * u = (UnitClass *)UnitTypes[(int)uid]->Create_One_Of(PlayerPtr);
							if (u != NULL && u->Unlimbo(Coord(c, 0), dir)) {
								u->Assign_Mission(MISSION_GUARD);
								_IndDemo.Units.push_back(u->Fetch_ID());
								return u;
							}
							delete u;
						}
					}
				}
				return NULL;
			};
			auto place_i = [&](char const * iname, int ox, int oy, Dir256 dir) -> InfantryClass * {
				InfantryType const iid = InfantryTypeClass::From_Name(iname);
				if (iid == INFANTRY_NONE) return NULL;
				for (int r = 0; r < 5; r++) {
					for (int dy = -r; dy <= r; dy++) {
						for (int dx = -r; dx <= r; dx++) {
							if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
							Cell const c(cx + ox + dx, cy + oy + dy);
							if (!Map.In_Radar(c) || !Map.In_Playable_Radar(c)) continue;
							if (Map[c].Cell_Building() != NULL) continue;
							InfantryClass * inf = (InfantryClass *)InfantryTypes[(int)iid]->Create_One_Of(PlayerPtr);
							if (inf != NULL && inf->Unlimbo(Coord(c, 0), dir)) {
								inf->Assign_Mission(MISSION_GUARD);
								_IndDemo.Units.push_back(inf->Fetch_ID());
								return inf;
							}
							delete inf;
						}
					}
				}
				return NULL;
			};
			auto place_b = [&](char const * bname, int ox, int oy) -> BuildingClass * {
				StructType const sid = BuildingTypeClass::From_Name(bname);
				if (sid == STRUCT_NONE) return NULL;
				for (int r = 0; r < 6; r++) {
					for (int dy = -r; dy <= r; dy++) {
						for (int dx = -r; dx <= r; dx++) {
							if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
							Cell const c(cx + ox + dx, cy + oy + dy);
							if (!Map.In_Radar(c) || !Map.In_Playable_Radar(c)) continue;
							BuildingClass * b = (BuildingClass *)BuildingTypes[(int)sid]->Create_One_Of(PlayerPtr);
							if (b != NULL && b->Unlimbo(Coord(c), DIR_N)) {
								_IndDemo.Units.push_back(b->Fetch_ID());
								return b;
							}
							delete b;
						}
					}
				}
				return NULL;
			};

			if (_IndDemo.Mode == 1) {
				// Mode 1: Mixed Tactical Squad + Base (every single gameplay mechanic & telemetry channel visible!)
				UnitClass * t_elite  = place_u("MMCH",  -2,  0, DIR_SE);
				UnitClass * t_crit   = place_u("MMCH",   0,  1, DIR_E);
				UnitClass * t_emp    = place_u("SMECH",  2, -1, DIR_SE);
				UnitClass * t_iron   = place_u("SONIC", -3,  2, DIR_NE);
				UnitClass * t_limp   = place_u("HVR",    3,  1, DIR_S);
				UnitClass * u_harv   = place_u("HARV",  -4, -1, DIR_SE);
				UnitClass * u_apc    = place_u("APC",    1,  3, DIR_E);
				InfantryClass * i_e1 = place_i("E1",    -1,  3, DIR_SE);
				InfantryClass * i_e2 = place_i("E2",     0,  3, DIR_SE);
				InfantryClass * i_m  = place_i("MEDIC", -2,  3, DIR_E);
				BuildingClass * b_wf = place_b("GAWEAP", -5, -5);
				BuildingClass * b_pw = place_b("GAPOWR",  2, -5);

				if (t_elite != NULL) {
					t_elite->Veterancy.Set_Elite(true);
					t_elite->ArmorBias = 1.25;
					t_elite->FirepowerBias = 1.25;
					t_elite->Group = 0;
					t_elite->Strength = std::max(1, (int)t_elite->TClass->MaxStrength * 88 / 100);
					t_elite->Select();
				}
				if (t_crit != NULL) {
					t_crit->Veterancy.Experience = 1.65;
					t_crit->Group = 0;
					t_crit->Stance = STANCE_HOLD_GROUND;
					t_crit->Strength = std::max(1, (int)t_crit->TClass->MaxStrength * 19 / 100);
					t_crit->Select();
				}
				if (t_emp != NULL) {
					t_emp->StunDuration = 240;
					t_emp->Group = 0;
					t_emp->Strength = std::max(1, (int)t_emp->TClass->MaxStrength * 52 / 100);
					t_emp->Select();
				}
				if (t_iron != NULL) {
					t_iron->IronCurtainFrames = 360;
					t_iron->Veterancy.Experience = 0.72;
					t_iron->Group = 0;
					t_iron->Strength = std::max(1, (int)t_iron->TClass->MaxStrength * 74 / 100);
					t_iron->Select();
				}
				if (t_limp != NULL) {
					t_limp->LimpetType = 1;
					t_limp->SpeedBias = 1.25;
					t_limp->Group = 1;
					t_limp->Strength = std::max(1, (int)t_limp->TClass->MaxStrength * 44 / 100);
					t_limp->Select();
				}
				if (u_harv != NULL) {
					if (u_harv->Class->Capacity > 0) {
						u_harv->Storage.Increase_Amount(u_harv->Class->Capacity * 42 / 100, 0);
						u_harv->Storage.Increase_Amount(u_harv->Class->Capacity * 32 / 100, 1);
					}
					u_harv->Group = 2;
					u_harv->Strength = std::max(1, (int)u_harv->TClass->MaxStrength * 66 / 100);
					u_harv->Select();
				}
				if (u_apc != NULL) {
					InfantryType const ie1 = InfantryTypeClass::From_Name("E1");
					InfantryType const ie2 = InfantryTypeClass::From_Name("E2");
					InfantryType const imed = InfantryTypeClass::From_Name("MEDIC");
					InfantryType const crew[4] = { ie1, ie1, ie2 != INFANTRY_NONE ? ie2 : ie1, imed != INFANTRY_NONE ? imed : ie1 };
					for (int p = 0; p < 4; ++p) {
						if (crew[p] != INFANTRY_NONE) {
							InfantryClass * pass = (InfantryClass *)InfantryTypes[(int)crew[p]]->Create_One_Of(PlayerPtr);
							if (pass != NULL) u_apc->Cargo.Attach(pass);
						}
					}
					u_apc->Group = 1;
					u_apc->Select();
				}
				if (i_e1 != NULL) { i_e1->Group = 1; i_e1->Stance = STANCE_HOLD_FIRE; i_e1->Strength = std::max(1, (int)i_e1->TClass->MaxStrength * 55 / 100); i_e1->Select(); }
				if (i_e2 != NULL) { i_e2->Group = 1; i_e2->Veterancy.Set_Veteran(true); i_e2->Strength = std::max(1, (int)i_e2->TClass->MaxStrength * 22 / 100); i_e2->Select(); }
				if (i_m  != NULL) { i_m->Group = 1; i_m->Select(); }
				if (b_wf != NULL) {
					b_wf->IsLeader = true;
					b_wf->Strength = std::max(1, (int)b_wf->Class->MaxStrength * 68 / 100);
					b_wf->IsRepairing = true;
					b_wf->IsSelected = true;
				}
				if (b_pw != NULL) {
					b_pw->IsSelected = true;
				}
			} else {
				// Mode 2: Dense 28-Unit Mass-Group Selection (anti-clutter stress test!)
				char const * const veh_types[16] = {
					"MMCH", "MMCH", "MMCH", "MMCH",
					"SMECH", "SMECH", "SMECH", "SMECH",
					"SONIC", "SONIC", "HVR", "HVR",
					"APC", "APC", "HARV", "MMCH"
				};
				int const voff[16][2] = {
					{-3,-2}, {-1,-2}, {1,-2}, {3,-2},
					{-3,-1}, {-1,-1}, {1,-1}, {3,-1},
					{-3, 0}, {-1, 0}, {1, 0}, {3, 0},
					{-2, 1}, { 0, 1}, {2, 1}, {4, 0}
				};
				for (int i = 0; i < 16; ++i) {
					UnitClass * u = place_u(veh_types[i], voff[i][0], voff[i][1], DIR_SE);
					if (u == NULL) continue;
					u->Group = 0;
					if (i == 1 || i == 6 || i == 11) {
						u->Strength = std::max(1, (int)u->TClass->MaxStrength * 18 / 100); // Critical triage targets
					} else if (i == 3 || i == 8 || i == 13) {
						u->Strength = std::max(1, (int)u->TClass->MaxStrength * 52 / 100); // Wounded
					} else if (i == 5 || i == 9) {
						u->Strength = std::max(1, (int)u->TClass->MaxStrength * 78 / 100);
					}
					if (i == 0 || i == 4) u->Veterancy.Set_Elite(true);
					if (i == 2 || i == 10) u->Veterancy.Experience = 1.45;
					if (i == 7 || i == 11) u->StunDuration = 260;
					if (i == 8) u->IronCurtainFrames = 360;
					if (i == 10) u->LimpetType = 1;
					if (i == 0) { u->ArmorBias = 1.25; u->FirepowerBias = 1.25; }
					if (strcmp(veh_types[i], "HARV") == 0 && u->Class->Capacity > 0) {
						u->Storage.Increase_Amount(u->Class->Capacity * 45 / 100, 0);
						u->Storage.Increase_Amount(u->Class->Capacity * 28 / 100, 1);
					}
					if (strcmp(veh_types[i], "APC") == 0) {
						InfantryType const ie1 = InfantryTypeClass::From_Name("E1");
						for (int p = 0; p < 3 && ie1 != INFANTRY_NONE; ++p) {
							InfantryClass * pass = (InfantryClass *)InfantryTypes[(int)ie1]->Create_One_Of(PlayerPtr);
							if (pass != NULL) u->Cargo.Attach(pass);
						}
					}
					u->Select();
				}
				// 12 tightly packed infantry right beside the armor column -> 28 total selected units!
				for (int k = 0; k < 12; ++k) {
					char const * const itype = (k % 4 == 3) ? "MEDIC" : ((k % 3 == 0) ? "E2" : "E1");
					InfantryClass * inf = place_i(itype, -3 + (k % 6), 2 + (k / 6), DIR_SE);
					if (inf == NULL) continue;
					inf->Group = 0;
					if (k == 2 || k == 9) {
						inf->Strength = std::max(1, (int)inf->TClass->MaxStrength * 20 / 100);
					} else if (k == 5) {
						inf->Strength = std::max(1, (int)inf->TClass->MaxStrength * 55 / 100);
					}
					if (k == 0) inf->Veterancy.Set_Veteran(true);
					inf->Select();
				}
			}
			DebugString("[VIEWDIAG] inddemo mode=%d at=%d,%d spawned=%d selected=%d\n", _IndDemo.Mode, cx, cy, (int)_IndDemo.Units.size(), CurrentObject.Count());
		}
		if (_IndDemo.Spawned && Frame > 15) {
			for (int index = 0; index < Technos.Count(); index++) {
				TechnoClass * t = Technos[index];
				if (t != NULL && t->IsActive && !t->IsInLimbo && t->Strength > 0
					&& std::find(_IndDemo.Units.begin(), _IndDemo.Units.end(), t->Fetch_ID()) != _IndDemo.Units.end()) {
					t->IsSelected = true;
				}
			}
		}
	}
	if (_HudDemo.Enabled && PlayerPtr != NULL) {
		if (Frame == 25) {
			while (CurrentObject.Count() > 0) {
				CurrentObject[0]->Unselect();
			}
			auto place_unit = [&](char const * uname, int ox, int oy) -> UnitClass * {
				UnitType const uid = UnitTypeClass::From_Name(uname);
				if (uid == UNIT_NONE) return NULL;
				for (int r = 0; r < 6; r++) {
					for (int dy = -r; dy <= r; dy++) {
						for (int dx = -r; dx <= r; dx++) {
							if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
							Cell const c(_HudDemo.CX + ox + dx, _HudDemo.CY + oy + dy);
							if (!Map.In_Radar(c) || Map[c].Cell_Techno() != NULL || Map[c].Cell_Building() != NULL) continue;
							UnitClass * u = (UnitClass *)UnitTypes[(int)uid]->Create_One_Of(PlayerPtr);
							if (u != NULL && u->Unlimbo(Coord(c, 0), DIR_SE)) {
								u->Assign_Mission(MISSION_GUARD);
								return u;
							}
							delete u;
						}
					}
				}
				return NULL;
			};
			UnitClass * t0 = place_unit("MMCH", -2, 1);
			UnitClass * t1 = place_unit("MMCH",  0, 1);
			UnitClass * t2 = place_unit("MMCH",  2, 1);
			UnitClass * s0 = place_unit("SONIC", -1, 3);
			UnitClass * s1 = place_unit("SONIC",  1, 3);
			UnitClass * h0 = place_unit("HARV",  -4, 2);
			UnitClass * apc = place_unit("APC",   4, 2);
			_HudDemo.Victims[0] = t1;
			_HudDemo.Victims[1] = s0;
			UnitClass * squad[] = { t0, t1, t2, s0, s1 };
			for (int k = 0; k < 5; k++) {
				if (squad[k] != NULL) {
					squad[k]->Group = 0;
					squad[k]->Stance = (k < 3) ? STANCE_AGGRESSIVE : STANCE_GUARD;
					squad[k]->Select();
				}
			}
			InfantryType const e1 = InfantryTypeClass::From_Name("E1");
			InfantryType const e3 = InfantryTypeClass::From_Name("E3");
			for (int k = 0; k < 3; k++) {
				InfantryType const iid = (k == 2 && e3 != INFANTRY_NONE) ? e3 : e1;
				if (iid == INFANTRY_NONE) continue;
				Cell const ic(_HudDemo.CX - 1 + k, _HudDemo.CY + 4);
				if (!Map.In_Radar(ic)) continue;
				InfantryClass * inf = (InfantryClass *)InfantryTypes[(int)iid]->Create_One_Of(PlayerPtr);
				if (inf != NULL && inf->Unlimbo(Coord(ic, 0), DIR_SE)) {
					inf->Assign_Mission(MISSION_GUARD);
					inf->Group = 1;
					inf->Stance = STANCE_GUARD;
					inf->Select();
				} else {
					delete inf;
				}
			}
			if (h0 != NULL && h0->Class->Capacity > 0) {
				h0->Storage.Increase_Amount(h0->Class->Capacity * 2 / 5, 0);
				h0->Storage.Increase_Amount(h0->Class->Capacity / 4, 1);
			}
			if (apc != NULL && e1 != INFANTRY_NONE) {
				for (int p = 0; p < 3; p++) {
					InfantryClass * pass = (InfantryClass *)InfantryTypes[(int)e1]->Create_One_Of(PlayerPtr);
					if (pass != NULL) apc->Cargo.Attach(pass);
				}
			}
			for (int bi = 0; bi < Buildings.Count(); bi++) {
				BuildingClass * b = Buildings[bi];
				if (b == NULL || b->IsInLimbo || b->House != PlayerPtr) continue;
				if (_HudDemo.BldRepair == NULL && b->Class->IniName == "GAWEAP") _HudDemo.BldRepair = b;
				else if (_HudDemo.BldOff == NULL && b->Class->Drain > 0 && !b->Class->IsConstructionYard && b->Class->IniName == "GAPILE") _HudDemo.BldOff = b;
			}
			if (_HudDemo.BldOff != NULL) {
				_HudDemo.BldOff->IsOn = false;
			}
			int sw_shown = 0;
			for (int si = 0; si < PlayerPtr->SuperWeapon.Count() && sw_shown < 3; si++) {
				SuperClass * sw = PlayerPtr->SuperWeapon[si];
				if (sw == NULL || sw->Class == NULL || sw->Class->IsSupportPower || !sw->Class->Shows_In_Alert_List()) continue;
				sw->NeedsBuilding = false;
				sw->Enable(false, false, false);
				if (sw_shown == 0) {
					sw->Forced_Charge(false);
				} else if (sw_shown == 1) {
					sw->Restore_Charge(64, 100);
				} else {
					sw->Restore_Charge(38, 100);
					sw->NeedsBuilding = true;
					sw->Suspend(true);
					sw->NeedsBuilding = false;
				}
				sw_shown++;
			}
			int ai_sw_houses = 0;
			int msg_idx = 0;
			for (int hi = 0; hi < Houses.Count() && ai_sw_houses < 2; hi++) {
				HouseClass * ai = Houses[hi];
				if (ai == NULL || ai == PlayerPtr || ai->IsDefeated || ai->IsObserver || ai->Class == NULL || ai->Class->IsMultiplayPassive) continue;
				int added = 0;
				for (int si = 0; si < ai->SuperWeapon.Count() && added < 2; si++) {
					SuperClass * sw = ai->SuperWeapon[si];
					if (sw == NULL || sw->Class == NULL || sw->Class->IsSupportPower || !sw->Class->Shows_In_Alert_List()) continue;
					sw->NeedsBuilding = false;
					sw->Enable(false, false, false);
					if (added == 0) {
						sw->Restore_Charge(64, 100);
					} else {
						sw->Forced_Charge(false);
					}
					added++;
				}
				if (added > 0) ai_sw_houses++;
				if (msg_idx == 0) {
					Session.Messages.Add_Message(NULL, 0, "[Player]: Perimeter secure - watch the ridge.", PlayerPtr->Scheme,
						TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW), TICKS_PER_MINUTE * 2);
				}
				char const * const ai_msgs[2] = {
					"[Col. Traynor]: Moving armor column to the eastern ford.",
					"[Cdr. Mercer]: Stealth grid online. Hold fire until contact."
				};
				if (msg_idx < 2) {
					Session.Messages.Add_Message(NULL, 0, ai_msgs[msg_idx], ai->Scheme,
						TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW), TICKS_PER_MINUTE * 2);
				}
				msg_idx++;
			}
		}
		if (Frame > 25) {
			for (int ui = 0; ui < Units.Count(); ui++) {
				UnitClass * u = Units[ui];
				if (u != NULL && !u->IsInLimbo && u->House == PlayerPtr && (u->Class->IniName == "HARV" || u->Class->IniName == "APC")) {
					u->IsSelected = true;
				}
			}
			if (_HudDemo.BldRepair != NULL && !_HudDemo.BldRepair->IsInLimbo) _HudDemo.BldRepair->IsSelected = true;
			if (_HudDemo.BldOff != NULL && !_HudDemo.BldOff->IsInLimbo) _HudDemo.BldOff->IsSelected = true;
		}
		if (Frame == 42) {
			PlayerPtr->Refund_Money(12450);
			char const * const ts_units[] = { "MMCH", "SONIC", "HVR", "JUGG" };
			for (char const * uname : ts_units) {
				UnitType const uid = UnitTypeClass::From_Name(uname);
				if (uid != UNIT_NONE) PlayerPtr->Begin_Production(RTTI_UNITTYPE, uid);
			}
			FactoryClass * ufac = PlayerPtr->Fetch_Factory(RTTI_UNITTYPE);
			if (ufac != NULL) {
				for (int step = 0; step < 340; step++) {
					ufac->AI();
					if (ufac->Completion() >= 31) break;
				}
			}
			if (PlayerPtr->Capacity > 0) {
				int const want_tib = PlayerPtr->Capacity * 86 / 100 - PlayerPtr->Tiberium.Get_Total_Amount();
				if (want_tib > 0) {
					PlayerPtr->Tiberium.Increase_Amount(want_tib, 0);
				}
			}
			Map.Set_Active_Tab(3);
		}
		if (Frame == _HudDemo.HitFrame) {
			if (_HudDemo.Victims[0] != NULL && !_HudDemo.Victims[0]->IsInLimbo) {
				_HudDemo.Victims[0]->Strength = std::max(1, _HudDemo.Victims[0]->TClass->MaxStrength * 58 / 100);
			}
			if (_HudDemo.Victims[1] != NULL && !_HudDemo.Victims[1]->IsInLimbo) {
				_HudDemo.Victims[1]->Strength = std::max(1, _HudDemo.Victims[1]->TClass->MaxStrength * 24 / 100);
			}
			if (_HudDemo.BldRepair != NULL && !_HudDemo.BldRepair->IsInLimbo) {
				_HudDemo.BldRepair->Strength = std::max(1, _HudDemo.BldRepair->Class->MaxStrength * 62 / 100);
				_HudDemo.BldRepair->IsRepairing = true;
			}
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
			bool train = false;		// As an engineer chooses (infantry.cpp).
			for (int y = -2; y < 3; y++) {
				for (int x = -2; x < 3; x++) {
					train |= Map[hut + Cell(x, y)].Is_Tile_Train_Bridge();
				}
			}
			if (train) {
				Map.Repair_Train_Bridge(hut);
			} else {
				Map.Repair_Bridge(hut);
			}
			DebugString("[VIEWDIAG] bridge test: repair at %d,%d\n", t.HutX, t.HutY);
		}
	}
	for (BridgeBlast const & t : _BridgeBlasts) {
		if (Frame >= t.Frame && Frame < t.Frame + t.Shots) {
			Cell const cell(t.X, t.Y);
			CellClass const * deck = Map[cell].Get_Bridge_Deck_CellClass();
			int const before = deck != NULL ? (int)deck->OverlayData : -1;
			if (VfxDemo::Theatre) {
				Coord const origin(cell, LEVEL_LEPTON_H * (Map[cell].Height + t.Levels));
				CombatFX::Blast(origin, t.Strength, WarheadTypeClass::From_Name("HE"));
			}
			Explosion_Damage(Coord(cell, LEVEL_LEPTON_H * (Map[cell].Height + t.Levels)), t.Strength, NULL, WarheadTypeClass::From_Name("HE"));
			deck = Map[cell].Get_Bridge_Deck_CellClass();
			DebugString("[VIEWDIAG] bridge blast %d,%d levels=%d frame=%d deck %d -> %d\n", t.X, t.Y, t.Levels, (int)Frame, before, deck != NULL ? (int)deck->OverlayData : -1);
		}
	}
	VfxDemo::Tick();
	for (PlaceTest & t : _PlaceTests) {
		if (PlayerPtr == NULL) break;
		if (Frame == 5 && t.Building == NULL) {
			bool const enemy = t.Type[0] == '!';
			char const * const type_name = enemy ? (t.Type + 1) : t.Type;
			HouseClass * owner = PlayerPtr;
			if (enemy) {
				owner = NULL;
				for (int hi = 0; hi < Houses.Count(); hi++) {
					HouseClass * h = Houses[hi];
					if (h != NULL && h != PlayerPtr && !PlayerPtr->Is_Ally(h) && !h->IsDefeated && (h->Class == NULL || !h->Class->IsMultiplayPassive)) {
						owner = h;
						break;
					}
				}
				if (owner == NULL) continue;
			}
			StructType const id = BuildingTypeClass::From_Name(type_name);
			if (id != STRUCT_NONE) {
				// The nearest cell to the one asked for that takes it (a ring search, as for the second yard above).
				for (int ring = 0; ring < 6 && t.Building == NULL; ring++) {
					for (int dy = -ring; dy <= ring && t.Building == NULL; dy++) {
						for (int dx = -ring; dx <= ring && t.Building == NULL; dx++) {
							if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
							BuildingClass * building = (BuildingClass *)BuildingTypes[(int)id]->Create_One_Of(owner);
							if (building != NULL && building->Unlimbo(Coord(Cell(t.X + dx, t.Y + dy)), DIR_N)) {
								if (t.LampColor >= 0) {
									building->LampColor = static_cast<unsigned char>(t.LampColor);
								}
								owner->RecalcPower = true;
								t.Building = building;
								DebugString("[VIEWDIAG] placed %s (%s) at %d,%d lamp=%d\n", type_name, enemy ? "enemy" : "player", t.X + dx, t.Y + dy, t.LampColor);
							} else if (building != NULL) {
								delete building;
							}
						}
					}
				}
				if (t.Building == NULL) DebugString("[VIEWDIAG] could not place %s near %d,%d\n", type_name, t.X, t.Y);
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
	for (FlyTest const & t : _FlyTests) {
		if (PlayerPtr == NULL || Frame != t.Frame) continue;
		bool const enemy = t.Type[0] == '!';
		AircraftType const id = AircraftTypeClass::From_Name(t.Type + (enemy ? 1 : 0));
		if (id == AIRCRAFT_NONE) continue;
		HouseClass * owner = enemy ? NULL : PlayerPtr;
		for (int index = 0; index < Houses.Count() && owner == NULL; index++) {
			HouseClass * const each = Houses[index];
			if (each != NULL && !PlayerPtr->Is_Ally(each) && !each->IsDefeated && each->Class != NULL && !each->Class->IsMultiplayPassive) owner = each;
		}
		if (owner == NULL) continue;
		AircraftClass * craft = (AircraftClass *)AircraftTypes[(int)id]->Create_One_Of(owner);
		if (craft == NULL) continue;
		UnitType const load = UnitTypeClass::From_Name(t.Cargo);
		if (load != UNIT_NONE) {
			UnitClass * unit = (UnitClass *)UnitTypes[(int)load]->Create_One_Of(PlayerPtr);
			if (unit != NULL) {
				unit->IsInTransport = true;
				craft->Cargo.Attach(unit);
			}
		}
		Coord from(Cell(t.X, t.Y), 0);
		Coord const to(Cell(t.ToX, t.ToY), 0);
		from.Z = Map.Get_Height_GL(from) + craft->TClass->Flight_Level();
		Dir256 const facing = (t.X == t.ToX && t.Y == t.ToY) ? DIR_E : (Dir256)(DirType(std::atan2((double)(from.Y - to.Y), (double)(to.X - from.X))).Round_To_256() & 255);
		if (craft->Unlimbo(from, facing)) {
			craft->Assign_Mission(MISSION_MOVE);
			craft->Assign_Destination(&Map[Cell(t.ToX, t.ToY)]);
			craft->Commence();
			DebugString("[VIEWDIAG] fly %s over %d,%d height=%d cargo=%s\n", t.Type, t.X, t.Y, (int)craft->HeightAGL, t.Cargo);
		} else {
			delete craft;
		}
	}
	for (AirOrder const & t : _AirOrders) {
		if (PlayerPtr == NULL || Frame != t.Frame) continue;
		AircraftClass * craft = NULL;
		for (int index = 0, which = 0; index < Aircraft.Count() && craft == NULL; index++) {
			AircraftClass * const each = Aircraft[index];
			if (each != NULL && each->IsActive && !each->IsInLimbo && each->House == PlayerPtr && _stricmp(each->Class->IniName.c_str(), t.Type) == 0 && which++ == t.Which) {
				craft = each;
			}
		}
		if (craft == NULL) {
			DebugString("[VIEWDIAG] air %s#%d is not there\n", t.Type, t.Which);
			continue;
		}
		Cell const cell(t.X, t.Y);
		TechnoClass * there = Map[cell].Cell_Techno();
		if (there == craft) there = Map[cell].Cell_Building();
		int action = -1;
		size_t const queued = OutList.size();
		if (strcmp(t.Order, "in") == 0) {
			action = 0;
			for (int index = 0; index < Infantry.Count(); index++) {
				InfantryClass * soldier = Infantry[index];
				if (soldier == NULL || !soldier->IsActive || soldier->IsInLimbo || soldier->House != PlayerPtr) continue;
				Cell const at = soldier->Center_Coord().As_Cell();
				if (std::max(std::abs(at.X - cell.X), std::abs(at.Y - cell.Y)) <= 4 && soldier->Active_Click_With(soldier->What_Action(craft, false), craft, false)) {
					action++;
				}
			}
		} else if (strcmp(t.Order, "out") == 0) {
			craft->Player_Assign_Mission(MISSION_UNLOAD, NULL, NULL);
		} else if (strcmp(t.Order, "fire") == 0) {
			int best = 8 * CELL_LEPTON_W;
			for (int index = 0; index < Aircraft.Count() && Map[cell].Cell_Techno() == NULL; index++) {
				AircraftClass * const each = Aircraft[index];
				if (each == NULL || !each->IsActive || each->IsInLimbo || each->House == NULL || PlayerPtr->Is_Ally(each->House)) continue;
				Coord const away = each->Center_Coord();
				Coord const middle(cell, 0);
				int const range = Point2D(away.X, away.Y).Distance_To(Point2D(middle.X, middle.Y));
				if (range < best) {
					best = range;
					there = each;
				}
			}
			craft->Player_Assign_Mission(MISSION_ATTACK, there != NULL ? (AbstractClass *)there : (AbstractClass *)&Map[cell], NULL);
		} else if (strcmp(t.Order, "on") == 0 && there != NULL) {
			action = (int)craft->What_Action(there, false);
			craft->Active_Click_With((ActionType)action, there, false);
		} else {
			action = (int)craft->What_Action(cell, false, false);
			craft->Active_Click_With((ActionType)action, cell, false);
		}
		// Carried out here: a bench run takes no orders from the list of the player's own.
		int orders = 0;
		for (; OutList.size() > queued; orders++) {
			EventClass event = OutList[queued];
			OutList.erase(OutList.begin() + queued);
			event.Execute();
		}
		DebugString("[VIEWDIAG] air %s#%d %s %d,%d on %s action=%d orders=%d mission=%d next=%d going=%d height=%d\n", t.Type, t.Which, t.Order, t.X, t.Y,
			there != NULL ? there->TClass->IniName.c_str() : "ground", action, orders, (int)craft->Mission, (int)craft->MissionQueue, (int)(craft->NavCom != NULL), (int)craft->HeightAGL);
	}
	for (ClickOrder const & t : _ClickOrders) {
		if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH) break;
		if (PlayerPtr == NULL || Frame != t.Frame) continue;
		Cell const to(t.ToX, t.ToY);
		TechnoClass * const who = Map[Cell(t.X, t.Y)].Cell_Techno();
		if (who == NULL || who->House != PlayerPtr || (who->RTTI != RTTI_UNIT && who->RTTI != RTTI_INFANTRY && who->RTTI != RTTI_BUILDING)) {
			DebugString("[VIEWDIAG] click %d,%d frame=%d: nobody there\n", t.X, t.Y, (int)Frame);
			continue;
		}
		TechnoClass * const there = Map[to].Cell_Techno();
		size_t const queued = OutList.size();
		if (t.Mouse != 0 || there == who) {
			Unselect_All();
			if (t.Mouse == 0) who->Select();
		}
		ActionType action = there != NULL ? who->What_Action(there, false) : who->What_Action(to, false, false);
		bool taken = false;
		if (t.Mouse == 0) {
			taken = there != NULL ? who->Active_Click_With(action, there, false) : who->Active_Click_With(action, to, false);
		} else if (TacticalMap != NULL) {
			Point2D at;
			TacticalMap->Coord_To_Pixel(who->Center_Coord(), at);
			Point2D const spot = Observer_Zoom_View_To_Screen(at + TacticalRect.Top_Left());
			UINT const presses[4] = { WM_LBUTTONDOWN, WM_LBUTTONUP, (UINT)(t.Mouse == 2 ? WM_LBUTTONDBLCLK : WM_LBUTTONDOWN), WM_LBUTTONUP };
			for (UINT message : presses) {
				WPARAM keys = 0;
				LPARAM where = MAKELPARAM(spot.X, spot.Y);
				Map.Message_Handler(MainWindow, message, keys, where);
				if (message == WM_LBUTTONUP && !taken) {
					taken = who->IsSelected;
					action = who->What_Action(who, false);
				}
			}
			DebugString("[VIEWDIAG] mouse %s click at %d,%d selected=%d count=%d\n", t.Mouse == 2 ? "double" : "second", spot.X, spot.Y, (int)who->IsSelected, CurrentObject.Count());
		}
		int orders = 0;
		for (; OutList.size() > queued; orders++) {
			EventClass event = OutList[queued];
			OutList.erase(OutList.begin() + queued);
			event.Execute();
		}
		DebugString("[VIEWDIAG] click %s %d,%d on %s %d,%d frame=%d action=%d taken=%d orders=%d mission=%d next=%d\n", who->TClass->IniName.c_str(), t.X, t.Y,
			there != NULL ? there->TClass->IniName.c_str() : "ground", t.ToX, t.ToY, (int)Frame, (int)action, (int)taken, orders, (int)who->Mission, (int)who->MissionQueue);
	}
	for (SuperOrder const & t : _SuperOrders) {
		if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH) break;
		if (PlayerPtr == NULL || Frame != t.Frame) continue;
		SuperWeaponType const id = SuperWeaponTypeClass::From_Name(t.Type);
		SuperClass * const sup = (id != SUPER_NONE && (int)id < PlayerPtr->SuperWeapon.Count()) ? PlayerPtr->SuperWeapon[(int)id] : NULL;
		if (sup != NULL) {
			sup->Enable();
			sup->Forced_Charge(false);
			sup->Place(Cell(t.X, t.Y), false);
		}
		DebugString("[VIEWDIAG] super %s at %d,%d frame=%d %s\n", t.Type, t.X, t.Y, (int)Frame, sup != NULL ? "fired" : "unknown");
	}
	if (_DumpCell.X > 0 && (_DumpHome ? Frame == 30 : Frame > 12)) {
		UnitClass * unit = Map[_DumpCell].Cell_Unit(false);
		if (unit != NULL && unit->Class->IsToHarvest) {
			if (_DumpHome) {
				unit->Storage.Increase_Amount(unit->Class->Capacity, 0);
				unit->Assign_Mission(MISSION_HARVEST);
			} else {
				unit->IsDumping = true;
			}
		}
	}
	for (WreckTest const & t : _WreckTests) {
		if (PlayerPtr == NULL || Frame != t.Frame) continue;
		for (int index = 0; index < Technos.Count(); index++) {
			TechnoClass * techno = Technos[index];
			if (techno == NULL || !techno->IsActive || techno->IsInLimbo || techno->House != PlayerPtr || _stricmp(techno->TClass->IniName.c_str(), t.Type) != 0) continue;
			int damage = techno->Strength + 1;
			ResultType const r = techno->Take_Damage(damage, 0, Rule->C4Warhead, NULL, true);
			DebugString("[VIEWDIAG] wreck %s result=%d\n", t.Type, (int)r);
			break;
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
	for (KillTest const & s : _IonStrikes) {
		if (Frame == s.Frame && Map.In_Radar(Cell(s.X, s.Y))) {
			VfxDemo::Strike(Cell(s.X, s.Y));
			IonStormClass::Lightning_Bolt(Cell(s.X, s.Y));
			DebugString("[VIEWDIAG] ion_strike frame=%d cell=%d,%d\n", (int)Frame, s.X, s.Y);
		}
	}
	for (KillTest const & s : _HarmlessStrikes) {
		if (Frame == s.Frame && Map.In_Radar(Cell(s.X, s.Y))) {
			unsigned const seed = static_cast<unsigned>(s.X) * 73856093u ^ static_cast<unsigned>(s.Y) * 19349663u ^ static_cast<unsigned>(s.Frame) * 83492791u;
			IonStormClass::Bench_Harmless_Bolt(Cell(s.X, s.Y), seed);
			DebugString("[VIEWDIAG] harmless_strike frame=%d cell=%d,%d\n", (int)Frame, s.X, s.Y);
		}
	}
	if (_MassBattle.Enabled) {
		if (!_MassBattle.Spawned && Frame == _MassBattle.Frame) {
			_MassBattle.Spawned = true;
			std::vector<HouseClass *> armies;
			for (int h = 0; h < Houses.Count() && armies.size() < 4; h++) {
				HouseClass * const hc = Houses[h];
				if (hc == NULL || hc->IsObserver || hc->Class == NULL || hc->Class->IsMultiplayPassive || hc->IsDefeated) {
					continue;
				}
				armies.push_back(hc);
			}
			for (size_t a = 0; a < armies.size(); a++) {
				for (size_t b = 0; b < armies.size(); b++) {
					if (a != b) {
						armies[a]->Make_Enemy(armies[b]);
					}
				}
			}
			static char const * const gdi_mix[] = {
				"MMCH", "MMCH", "SMECH", "SMECH", "HVR", "HVR", "SONIC", "JUGG", "APC",
				"E1", "E1", "E2", "E2", "E3", "E3", "JUMPJET"
			};
			static char const * const nod_mix[] = {
				"TTNK", "TTNK", "BGGY", "BGGY", "BIKE", "BIKE", "ART2", "DLTN", "STNK",
				"E1", "E1", "E3", "E3", "CYBORG", "CYBORG", "E1"
			};
			static int const corner_dx[4] = { -1,  1,  1, -1 };
			static int const corner_dy[4] = { -1,  1, -1,  1 };
			static Dir256 const corner_dir[4] = { DIR_SE, DIR_NW, DIR_SW, DIR_NE };
			int total_spawned = 0;
			int total_veh = 0;
			int total_inf = 0;
			for (size_t ai = 0; ai < armies.size(); ai++) {
				HouseClass * const army = armies[ai];
				bool const use_nod = (ai % 2) == 1;
				char const * const * const roster = use_nod ? nod_mix : gdi_mix;
				int const roster_len = use_nod ? (int)(sizeof(nod_mix) / sizeof(nod_mix[0])) : (int)(sizeof(gdi_mix) / sizeof(gdi_mix[0]));
				int const ax = _MassBattle.CX + corner_dx[ai] * _MassBattle.Radius;
				int const ay = _MassBattle.CY + corner_dy[ai] * _MassBattle.Radius;
				int const opp_x = _MassBattle.CX - corner_dx[ai] * 3;
				int const opp_y = _MassBattle.CY - corner_dy[ai] * 3;
				Cell dest_cell(opp_x, opp_y);
				if (!Map.In_Radar(dest_cell)) {
					dest_cell = Cell(_MassBattle.CX, _MassBattle.CY);
				}
				int made_for_army = 0;
				int pick_idx = 0;
				for (int ring = 0; ring <= 44 && made_for_army < _MassBattle.PerHouse; ring++) {
					for (int dy = -ring; dy <= ring && made_for_army < _MassBattle.PerHouse; dy++) {
						for (int dx = -ring; dx <= ring && made_for_army < _MassBattle.PerHouse; dx++) {
							if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
							Cell const cell(ax + dx, ay + dy);
							if (!Map.In_Radar(cell) || Map[cell].Cell_Building() != NULL) continue;
							char const * tname = roster[pick_idx % roster_len];
							pick_idx++;
							UnitType uid = UnitTypeClass::From_Name(tname);
							InfantryType const iid = (uid == UNIT_NONE) ? InfantryTypeClass::From_Name(tname) : INFANTRY_NONE;
							if (uid == UNIT_NONE && iid == INFANTRY_NONE) {
								uid = UnitTypeClass::From_Name(use_nod ? "TTNK" : "MMCH");
							}
							if (uid != UNIT_NONE) {
								if (Map[cell].Cell_Techno() != NULL) continue;
								UnitClass * u = (UnitClass *)UnitTypes[(int)uid]->Create_One_Of(army);
								if (u != NULL && u->Unlimbo(Map[cell].Cell_Coord(), corner_dir[ai])) {
									if ((made_for_army % 2) == 0) {
										u->Assign_Mission(MISSION_HUNT);
									} else {
										u->Assign_Mission(MISSION_MOVE);
										u->Assign_Destination(&Map[dest_cell]);
									}
									u->Commence();
									made_for_army++;
									total_spawned++;
									total_veh++;
								} else if (u != NULL) {
									delete u;
								}
							} else if (iid != INFANTRY_NONE) {
								// Pack up to 4 infantry sub-cell slots per infantry tile for multi-thousand-unit no-cap RTS density.
								static int const sub_dx[4] = { 0, -64,  64, -64 };
								static int const sub_dy[4] = { 0,  64, -64, -64 };
								for (int slot = 0; slot < 4 && made_for_army < _MassBattle.PerHouse; slot++) {
									Coord ic = Map[cell].Cell_Coord();
									ic.X += sub_dx[slot];
									ic.Y += sub_dy[slot];
									InfantryClass * inf = (InfantryClass *)InfantryTypes[(int)iid]->Create_One_Of(army);
									if (inf != NULL && inf->Unlimbo(ic, corner_dir[ai])) {
										if ((made_for_army % 2) == 0) {
											inf->Assign_Mission(MISSION_HUNT);
										} else {
											inf->Assign_Mission(MISSION_MOVE);
											inf->Assign_Destination(&Map[dest_cell]);
										}
										inf->Commence();
										made_for_army++;
										total_spawned++;
										total_inf++;
									} else if (inf != NULL) {
										delete inf;
									}
								}
							}
						}
					}
				}
				DebugString("[VIEWDIAG] mass_battle army=%d house=%s made=%d near=%d,%d\n",
					(int)ai, army->Class->IniName.c_str(), made_for_army, ax, ay);
			}
			_MassBattle.InitialTotal = Units.Count() + Infantry.Count();
			DebugString("[VIEWDIAG] mass_battle_spawned frame=%d armies=%d spawned=%d (veh=%d inf=%d) total_units=%d total_inf=%d\n",
				(int)Frame, (int)armies.size(), total_spawned, total_veh, total_inf, Units.Count(), Infantry.Count());
		}
		if (_MassBattle.Spawned && Frame > _MassBattle.Frame && (Frame - _MassBattle.Frame) % 20 == 0) {
			Cell const center_cell(_MassBattle.CX, _MassBattle.CY);
			bool const combat_phase = (Frame >= _MassBattle.Frame + 40);
			std::vector<TechnoClass *> center_targets;
			center_targets.reserve(128);
			if (combat_phase) {
				int const ustep = std::max(1, Units.Count() / 64);
				for (int i = 0; i < Units.Count() && (int)center_targets.size() < 64; i += ustep) {
					UnitClass * const u = Units[i];
					if (u == NULL || !u->IsActive || u->IsInLimbo || u->Strength <= 0 || u->House == NULL) continue;
					Cell const uc = u->Get_Cell();
					if (std::max(std::abs(uc.X - _MassBattle.CX), std::abs(uc.Y - _MassBattle.CY)) <= 24) {
						center_targets.push_back(u);
					}
				}
				int const istep = std::max(1, Infantry.Count() / 64);
				for (int i = 0; i < Infantry.Count() && (int)center_targets.size() < 128; i += istep) {
					InfantryClass * const inf = Infantry[i];
					if (inf == NULL || !inf->IsActive || inf->IsInLimbo || inf->Strength <= 0 || inf->House == NULL) continue;
					Cell const ic = inf->Get_Cell();
					if (std::max(std::abs(ic.X - _MassBattle.CX), std::abs(ic.Y - _MassBattle.CY)) <= 24) {
						center_targets.push_back(inf);
					}
				}
			}
			auto pick_enemy = [&](TechnoClass * self, int seed_idx) -> TechnoClass * {
				if (center_targets.empty() || self->House == NULL) return NULL;
				size_t const n = center_targets.size();
				TechnoClass * best = NULL;
				int best_d = 999999;
				Cell const sc = self->Get_Cell();
				for (size_t k = 0; k < std::min<size_t>(n, 16); k++) {
					TechnoClass * const cand = center_targets[((size_t)seed_idx * 7u + k * 5u) % n];
					if (cand == NULL || cand == self || !cand->IsActive || cand->IsInLimbo || cand->Strength <= 0) continue;
					if (self->House->Is_Ally(cand)) continue;
					Cell const cc = cand->Get_Cell();
					int const d = std::abs(cc.X - sc.X) + std::abs(cc.Y - sc.Y);
					if (d < best_d) {
						best_d = d;
						best = cand;
					}
				}
				return best;
			};
			int live_veh = 0;
			int live_inf = 0;
			int firing = 0;
			for (int i = 0; i < Units.Count(); i++) {
				UnitClass * const u = Units[i];
				if (u == NULL || !u->IsActive || u->IsInLimbo || u->Strength <= 0) continue;
				live_veh++;
				if (u->TarCom != NULL) firing++;
				if (u->Class != NULL && (u->Class->IsToHarvest || strcmp(u->Class->IniName.c_str(), "MCV") == 0)) continue;
				Cell const uc = u->Get_Cell();
				int const cheb = std::max(std::abs(uc.X - _MassBattle.CX), std::abs(uc.Y - _MassBattle.CY));
				MissionType const m = u->Get_Mission();
				if (combat_phase && u->TarCom == NULL && (cheb <= 22 || m == MISSION_GUARD || m == MISSION_NONE || m == MISSION_GUARD_AREA)) {
					TechnoClass * const foe = pick_enemy(u, i);
					if (foe != NULL && cheb <= 18) {
						u->Assign_Target(foe);
						u->Assign_Mission(MISSION_ATTACK);
					} else {
						u->Assign_Mission(MISSION_HUNT);
					}
					u->Commence();
				} else if (m == MISSION_GUARD || m == MISSION_NONE || m == MISSION_GUARD_AREA) {
					if (Map.In_Radar(center_cell) && cheb > 14) {
						u->Assign_Mission(MISSION_MOVE);
						u->Assign_Destination(&Map[center_cell]);
					} else {
						u->Assign_Mission(MISSION_HUNT);
					}
					u->Commence();
				}
			}
			for (int i = 0; i < Infantry.Count(); i++) {
				InfantryClass * const inf = Infantry[i];
				if (inf == NULL || !inf->IsActive || inf->IsInLimbo || inf->Strength <= 0) continue;
				live_inf++;
				if (inf->TarCom != NULL) firing++;
				Cell const ic = inf->Get_Cell();
				int const cheb = std::max(std::abs(ic.X - _MassBattle.CX), std::abs(ic.Y - _MassBattle.CY));
				MissionType const m = inf->Get_Mission();
				if (combat_phase && inf->TarCom == NULL && (cheb <= 20 || m == MISSION_GUARD || m == MISSION_NONE || m == MISSION_GUARD_AREA)) {
					TechnoClass * const foe = pick_enemy(inf, i + 17);
					if (foe != NULL && cheb <= 16) {
						inf->Assign_Target(foe);
						inf->Assign_Mission(MISSION_ATTACK);
					} else {
						inf->Assign_Mission(MISSION_HUNT);
					}
					inf->Commence();
				} else if (m == MISSION_GUARD || m == MISSION_NONE || m == MISSION_GUARD_AREA) {
					if (Map.In_Radar(center_cell) && cheb > 12) {
						inf->Assign_Mission(MISSION_MOVE);
						inf->Assign_Destination(&Map[center_cell]);
					} else {
						inf->Assign_Mission(MISSION_HUNT);
					}
					inf->Commence();
				}
			}
			int const kills = std::max(0, _MassBattle.InitialTotal - (live_veh + live_inf));
			DebugString("[VIEWDIAG] mass_battle_tick frame=%d live_veh=%d live_inf=%d live_total=%d firing=%d bullets=%d anims=%d kills=%d\n",
				(int)Frame, live_veh, live_inf, live_veh + live_inf, firing, Bullets.Count(), Anims.Count(), kills);
		}
	}
	if (_StructStress.Enabled) {
		if (!_StructStress.Spawned && Frame == _StructStress.Frame && PlayerPtr != NULL) {
			_StructStress.Spawned = true;
			HouseClass * enemy = NULL;
			for (int h = 0; h < Houses.Count(); h++) {
				HouseClass * const hc = Houses[h];
				if (hc != NULL && hc != PlayerPtr && !hc->IsObserver && hc->Class != NULL && !hc->Class->IsMultiplayPassive && !hc->IsDefeated) {
					enemy = hc;
					break;
				}
			}
			if (enemy != NULL) {
				PlayerPtr->Make_Enemy(enemy);
				enemy->Make_Enemy(PlayerPtr);
			}
			// GAPLUG is an upgrade center (drains power); use actual power plants so the fortress stays energized.
			static char const * const power_types[] = { "NAAPWR", "NAAPWR", "GAPOWR", "NAPOWR" };
			static char const * const base_types[] = {
				"GAPILE", "NAHAND", "GAWEAP", "NAWEAP", "GAREFN", "GASILO", "GASILO",
				"GARADR", "NARADR", "GATECH", "NATECH", "GAHPAD", "GADEPT",
				"GAVULC", "GAVULC", "GAROCK", "GAROCK", "NASAM", "NAOBEL",
				"GASPOT", "GALITE", "GAFIRE", "GALASR", "NALASR"
			};
			int placed_total = 0, placed_pwr = 0, placed_prod = 0, placed_def = 0, placed_wall = 0;
			int const want_power = std::max(28, _StructStress.Count / 5);
			auto try_place_bld = [&](HouseClass * owner, char const * bname, Cell c) -> BuildingClass * {
				StructType const sid = BuildingTypeClass::From_Name(bname);
				if (sid == STRUCT_NONE || !Map.In_Radar(c) || Map[c].Cell_Building() != NULL || Map[c].Cell_Techno() != NULL) return NULL;
				BuildingClass * b = (BuildingClass *)BuildingTypes[(int)sid]->Create_One_Of(owner);
				if (b != NULL && b->Unlimbo(Coord(c), DIR_N)) {
					return b;
				}
				delete b;
				return NULL;
			};
			// First lay down high-output power plants so base defenses, Firestorm generators, and lamps stay energized.
			for (int ring = _StructStress.Radius; ring >= 2 && placed_pwr < want_power; ring -= 2) {
				for (int dy = -ring; dy <= ring && placed_pwr < want_power; dy += 3) {
					for (int dx = -ring; dx <= ring && placed_pwr < want_power; dx += 3) {
						if (std::max(std::abs(dx), std::abs(dy)) < ring - 1) continue;
						HouseClass * const owner = (enemy != NULL && dx > 8) ? enemy : PlayerPtr;
						char const * const ptype = power_types[placed_pwr % 4];
						BuildingClass * const b = try_place_bld(owner, ptype, Cell(_StructStress.CX + dx, _StructStress.CY + dy));
						if (b != NULL) {
							_StructStress.Placed.push_back(b);
							placed_total++;
							placed_pwr++;
						}
					}
				}
			}
			// Fill the fortress cluster with factories, refineries, silos, tech centers, turrets, Firestorm generators, and fence posts.
			int pick = 0;
			int const base_len = (int)(sizeof(base_types) / sizeof(base_types[0]));
			for (int ring = 0; ring <= _StructStress.Radius + 14 && placed_total < _StructStress.Count; ring += 2) {
				for (int dy = -ring; dy <= ring && placed_total < _StructStress.Count; dy += 2) {
					for (int dx = -ring; dx <= ring && placed_total < _StructStress.Count; dx += 2) {
						if (ring > 0 && std::max(std::abs(dx), std::abs(dy)) < ring - 1) continue;
						HouseClass * const owner = (enemy != NULL && dx > 10) ? enemy : PlayerPtr;
						char const * const bname = base_types[pick % base_len];
						pick++;
						BuildingClass * const b = try_place_bld(owner, bname, Cell(_StructStress.CX + dx, _StructStress.CY + dy));
						if (b == NULL) continue;
						_StructStress.Placed.push_back(b);
						placed_total++;
						if (b->Class->IsFirestormWall || b->Class->IsLaserFencePost || b->Class->IsWall) {
							placed_wall++;
						} else if (b->Class->Get_Weapon(0) != NULL && b->Class->Get_Weapon(0)->Weapon != NULL) {
							placed_def++;
						} else {
							placed_prod++;
						}
						if (b->Class->Capacity > 0) {
							int const fill = b->Class->Capacity * 3 / 4;
							b->Storage.Increase_Amount(fill - fill / 3, 0);
							b->Storage.Increase_Amount(fill / 3, 1);
						}
						if ((placed_total % 3) == 0) {
							b->IsSelected = true;
						}
						if ((placed_total % 4) == 1) {
							b->Strength = std::max(1, (int)b->Class->MaxStrength * 58 / 100);
							if (owner == PlayerPtr && (placed_total % 8) == 1) {
								b->IsRepairing = true;
							}
						} else if ((placed_total % 7) == 2) {
							b->Strength = std::max(1, (int)b->Class->MaxStrength * 26 / 100);
							if (!b->Class->IsConstructionYard) {
								_StructStress.Sacrificial.push_back(b);
							}
						}
						if (owner == PlayerPtr && (placed_total % 11) == 3 && (b->Class->Drain > 0 || b->Class->IsPowered) && !b->Class->IsConstructionYard && (b->Class->Get_Weapon(0) == NULL || b->Class->Get_Weapon(0)->Weapon == NULL)) {
							_StructStress.ToTurnOff.push_back(b);
						}
					}
				}
			}
			// Top up outer-ring Advanced Power Plants so both houses have surplus power and Firestorm/defenses stay online.
			auto ensure_surplus_power = [&](HouseClass * owner, int margin) {
				if (owner == NULL) return;
				owner->Recalc_Power_Drain();
				for (int ring = _StructStress.Radius + 2; ring <= _StructStress.Radius + 36 && owner->Power_Output() < owner->Power_Drain() + margin; ring += 3) {
					for (int dy = -ring; dy <= ring && owner->Power_Output() < owner->Power_Drain() + margin; dy += 3) {
						for (int dx = -ring; dx <= ring && owner->Power_Output() < owner->Power_Drain() + margin; dx += 3) {
							if (std::max(std::abs(dx), std::abs(dy)) < ring - 2) continue;
							BuildingClass * const bp = try_place_bld(owner, "NAAPWR", Cell(_StructStress.CX + dx, _StructStress.CY + dy));
							if (bp != NULL) {
								_StructStress.Placed.push_back(bp);
								placed_total++;
								placed_pwr++;
								owner->Recalc_Power_Drain();
							}
						}
					}
				}
			};
			ensure_surplus_power(PlayerPtr, 600);
			if (enemy != NULL) {
				ensure_surplus_power(enemy, 400);
			}
			PlayerPtr->Recalc_Power_Drain();
			PlayerPtr->Activate_Firestorm();
			if (enemy != NULL) {
				enemy->Recalc_Power_Drain();
				// Spawn an attacking enemy tank & infantry strike group on the eastern edge so base defenses open fire live.
				static char const * const raiders[] = { "TTNK", "MMCH", "BGGY", "HVR", "CYBORG", "E3" };
				int spawned_raiders = 0;
				for (int ry = -12; ry <= 12 && spawned_raiders < 28; ry += 2) {
					for (int rx = 6; rx <= 14 && spawned_raiders < 28; rx += 2) {
						Cell const rc(_StructStress.CX + rx, _StructStress.CY + ry);
						if (!Map.In_Radar(rc) || Map[rc].Cell_Building() != NULL || Map[rc].Cell_Techno() != NULL) continue;
						char const * const rname = raiders[spawned_raiders % 6];
						UnitType const ruid = UnitTypeClass::From_Name(rname);
						InfantryType const riid = (ruid == UNIT_NONE) ? InfantryTypeClass::From_Name(rname) : INFANTRY_NONE;
						TechnoClass * rtech = NULL;
						if (ruid != UNIT_NONE) rtech = (TechnoClass *)UnitTypes[(int)ruid]->Create_One_Of(enemy);
						else if (riid != INFANTRY_NONE) rtech = (TechnoClass *)InfantryTypes[(int)riid]->Create_One_Of(enemy);
						if (rtech != NULL && rtech->Unlimbo(Map[rc].Cell_Coord(), DIR_W)) {
							rtech->Assign_Mission(MISSION_HUNT);
							rtech->Commence();
							spawned_raiders++;
						} else {
							delete rtech;
						}
					}
				}
			}
			_StructStress.InitialBld = Buildings.Count();
			DebugString("[VIEWDIAG] struct_stress_spawned frame=%d target=%d placed=%d (power=%d prod=%d def=%d wall=%d) total_bld=%d pwr_out=%d pwr_drain=%d\n",
				(int)Frame, _StructStress.Count, placed_total, placed_pwr, placed_prod, placed_def, placed_wall,
				Buildings.Count(), PlayerPtr->Power_Output(), PlayerPtr->Power_Drain());
		}
		if (_StructStress.Spawned && !_StructStress.PowerOffApplied && Frame >= _StructStress.Frame + 5) {
			_StructStress.PowerOffApplied = true;
			int turned_off = 0;
			for (BuildingClass * const b : _StructStress.ToTurnOff) {
				if (b != NULL && b->IsActive && !b->IsInLimbo && b->Strength > 0 && b->IsOn) {
					b->Turn_Off(true);
					if (!b->IsOn) turned_off++;
				}
			}
			// Fallback: if none of the modulo picks stayed off, toggle up to 8 draining non-defense player buildings off.
			for (int i = 0; i < Buildings.Count() && turned_off < 8; i++) {
				BuildingClass * const b = Buildings[i];
				if (b == NULL || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->House != PlayerPtr || !b->IsOn) continue;
				if ((b->Class->Drain > 0 || b->Class->IsPowered) && !b->Class->IsConstructionYard && (b->Class->Get_Weapon(0) == NULL || b->Class->Get_Weapon(0)->Weapon == NULL)) {
					b->Turn_Off(true);
					if (!b->IsOn) turned_off++;
				}
			}
			if (PlayerPtr != NULL) {
				PlayerPtr->Recalc_Power_Drain();
				PlayerPtr->Activate_Firestorm();
			}
		}
		if (_StructStress.Spawned && Frame > _StructStress.Frame && (Frame - _StructStress.Frame) % 25 == 0) {
			// Periodically detonate up to 2 wounded sacrificial structures to exercise CollapseFX debris, craters, and power recalculation.
			int blown = 0;
			while (!_StructStress.Sacrificial.empty() && blown < 2) {
				BuildingClass * const victim = _StructStress.Sacrificial.back();
				_StructStress.Sacrificial.pop_back();
				if (victim != NULL && victim->IsActive && !victim->IsInLimbo && victim->Strength > 0) {
					int dmg = (int)victim->Strength + 500;
					victim->Take_Damage(dmg, 0, Rule->C4Warhead, NULL, true);
					_StructStress.Collapsed++;
					blown++;
				}
			}
			int live_bld = 0, sel_bld = 0, rep_bld = 0, off_bld = 0;
			for (int i = 0; i < Buildings.Count(); i++) {
				BuildingClass * const b = Buildings[i];
				if (b == NULL || !b->IsActive || b->IsInLimbo || b->Strength <= 0) continue;
				live_bld++;
				if (b->IsSelected) sel_bld++;
				if (b->IsRepairing) rep_bld++;
				if (!b->IsOn) off_bld++;
			}
			DebugString("[VIEWDIAG] struct_stress_tick frame=%d live_bld=%d selected=%d repairing=%d power_off=%d collapsed=%d bullets=%d anims=%d pwr_out=%d pwr_drain=%d\n",
				(int)Frame, live_bld, sel_bld, rep_bld, off_bld, _StructStress.Collapsed,
				Bullets.Count(), Anims.Count(),
				PlayerPtr != NULL ? PlayerPtr->Power_Output() : 0,
				PlayerPtr != NULL ? PlayerPtr->Power_Drain() : 0);
		}
	}
	if (_LightStress.Enabled) {
		if (!_LightStress.Spawned && Frame == _LightStress.Frame && PlayerPtr != NULL) {
			_LightStress.Spawned = true;
			HouseClass * enemy = NULL;
			for (int h = 0; h < Houses.Count(); h++) {
				HouseClass * const hc = Houses[h];
				if (hc != NULL && hc != PlayerPtr && !hc->IsObserver && hc->Class != NULL && !hc->Class->IsMultiplayPassive && !hc->IsDefeated) {
					enemy = hc;
					break;
				}
			}
			if (enemy != NULL) {
				PlayerPtr->Make_Enemy(enemy);
				enemy->Make_Enemy(PlayerPtr);
			}
			auto place_for = [&](HouseClass * owner, StructType sid, Cell c) -> BuildingClass * {
				if (sid == STRUCT_NONE || !Map.In_Radar(c) || Map[c].Cell_Building() != NULL || Map[c].Cell_Techno() != NULL) return NULL;
				BuildingClass * b = (BuildingClass *)BuildingTypes[(int)sid]->Create_One_Of(owner);
				if (b != NULL && b->Unlimbo(Coord(c), DIR_N)) {
					return b;
				}
				delete b;
				return NULL;
			};
			StructType const id_apwr = BuildingTypeClass::From_Name("NAAPWR");
			StructType const id_gpwr = BuildingTypeClass::From_Name("GAPOWR");
			StructType const id_lite = BuildingTypeClass::From_Name("GALITE");
			StructType const id_spot = BuildingTypeClass::From_Name("GASPOT");
			StructType const pwr_id = (id_apwr != STRUCT_NONE) ? id_apwr : id_gpwr;
			int pwr_made = 0;
			int const want_pwr = std::max(18, (_LightStress.Lamps + _LightStress.Spots * 3) / 8);
			for (int ring = _LightStress.Radius + 4; ring <= _LightStress.Radius + 14 && pwr_made < want_pwr; ring += 3) {
				for (int dy = -ring; dy <= ring && pwr_made < want_pwr; dy += 3) {
					for (int dx = -ring; dx <= ring && pwr_made < want_pwr; dx += 3) {
						if (std::max(std::abs(dx), std::abs(dy)) < ring - 1) continue;
						if (place_for(PlayerPtr, pwr_id, Cell(_LightStress.CX + dx, _LightStress.CY + dy)) != NULL) {
							pwr_made++;
						}
					}
				}
			}
			// Place sweeping GASPOT searchlight towers first so their 2x2 footprints reserve clean sightlines.
			int spots_made = 0;
			for (int ring = 3; ring <= _LightStress.Radius && spots_made < _LightStress.Spots; ring += 5) {
				for (int dy = -ring; dy <= ring && spots_made < _LightStress.Spots; dy += 5) {
					for (int dx = -ring; dx <= ring && spots_made < _LightStress.Spots; dx += 5) {
						if (std::max(std::abs(dx), std::abs(dy)) < ring - 2) continue;
						BuildingClass * const sp = place_for(PlayerPtr, id_spot, Cell(_LightStress.CX + dx, _LightStress.CY + dy));
						if (sp != NULL) {
							_LightStress.SpotTowers.push_back(sp);
							spots_made++;
						}
					}
				}
			}
			// Fill overlapping avenues of GALITE lamp posts cycling all 8 ground-tinting LampColor palettes (0..7).
			int lamps_made = 0;
			for (int ring = 1; ring <= _LightStress.Radius + 6 && lamps_made < _LightStress.Lamps; ring += 2) {
				for (int dy = -ring; dy <= ring && lamps_made < _LightStress.Lamps; dy += 2) {
					for (int dx = -ring; dx <= ring && lamps_made < _LightStress.Lamps; dx += 2) {
						if (std::max(std::abs(dx), std::abs(dy)) < ring - 1) continue;
						BuildingClass * const lp = place_for(PlayerPtr, id_lite, Cell(_LightStress.CX + dx, _LightStress.CY + dy));
						if (lp != NULL) {
							lp->LampColor = static_cast<unsigned char>(lamps_made % 8);
							lamps_made++;
						}
					}
				}
			}
			PlayerPtr->Recalc_Power_Drain();
			// Add headlight-casting night vehicle patrols & skirmishers for dynamic GPU_LIGHT_POOL + GPU_LIGHT_FLASH overlap.
			static char const * const gdi_night[] = { "MMCH", "SONIC", "HVR", "APC", "SMECH" };
			static char const * const nod_night[] = { "TTNK", "BGGY", "BIKE", "STNK" };
			int patrol_veh = 0;
			for (int ring = 2; ring <= _LightStress.Radius && patrol_veh < 40; ring += 3) {
				for (int step = 0; step < 8 && patrol_veh < 40; step++) {
					static int const sdx[8] = { 1, 1, 0, -1, -1, -1, 0, 1 };
					static int const sdy[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
					Cell const vc(_LightStress.CX + sdx[step] * ring, _LightStress.CY + sdy[step] * ring);
					if (!Map.In_Radar(vc) || Map[vc].Cell_Building() != NULL || Map[vc].Cell_Techno() != NULL) continue;
					bool const make_foe = (enemy != NULL && (patrol_veh % 3) == 2);
					HouseClass * const vh = make_foe ? enemy : PlayerPtr;
					char const * const vname = make_foe ? nod_night[patrol_veh % 4] : gdi_night[patrol_veh % 5];
					UnitType const vuid = UnitTypeClass::From_Name(vname);
					if (vuid == UNIT_NONE) continue;
					UnitClass * const vu = (UnitClass *)UnitTypes[(int)vuid]->Create_One_Of(vh);
					if (vu != NULL && vu->Unlimbo(Map[vc].Cell_Coord(), (Dir256)((step * 32) & 255))) {
						vu->Assign_Mission(MISSION_HUNT);
						vu->Commence();
						patrol_veh++;
					} else {
						delete vu;
					}
				}
			}
			DebugString("[VIEWDIAG] light_stress_spawned frame=%d power_bld=%d lamps=%d spots=%d patrol_veh=%d pwr_out=%d pwr_drain=%d\n",
				(int)Frame, pwr_made, lamps_made, spots_made, patrol_veh,
				PlayerPtr->Power_Output(), PlayerPtr->Power_Drain());
		}
		if (_LightStress.Spawned && !_LightStress.Swept && Frame >= _LightStress.Frame + 12) {
			_LightStress.Swept = true;
			int mode_orders = 0;
			for (size_t i = 0; i < _LightStress.SpotTowers.size(); i++) {
				BuildingClass * const sp = _LightStress.SpotTowers[i];
				if (sp != NULL && sp->IsActive && !sp->IsInLimbo && (i % 2) == 0) {
					mode_orders += BuildingLight_Mode_Order(sp) ? 1 : 0;
				}
			}
			DebugString("[VIEWDIAG] light_stress_modes frame=%d orders=%d\n", (int)Frame, mode_orders);
		}
		if (_LightStress.Spawned && Frame > _LightStress.Frame && (Frame - _LightStress.Frame) % 30 == 0) {
			int powered_lamps = 0, powered_spots = 0;
			for (int i = 0; i < Buildings.Count(); i++) {
				BuildingClass const * const b = Buildings[i];
				if (b == NULL || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || !b->Is_Powered_On()) continue;
				char const * const bn = b->Class->IniName.c_str();
				if (_stricmp(bn, "GALITE") == 0) powered_lamps++;
				else if (_stricmp(bn, "GASPOT") == 0) powered_spots++;
			}
			DebugString("[VIEWDIAG] light_stress_tick frame=%d live_bld=%d powered_lamps=%d powered_spots=%d veh=%d bullets=%d anims=%d\n",
				(int)Frame, Buildings.Count(), powered_lamps, powered_spots, Units.Count(), Bullets.Count(), Anims.Count());
		}
	}
	if (_CombinedArms.Enabled) {
		if (!_CombinedArms.Spawned && Frame == _CombinedArms.Frame && PlayerPtr != NULL) {
			_CombinedArms.Spawned = true;
			HouseClass * enemy = NULL;
			for (int h = 0; h < Houses.Count(); h++) {
				HouseClass * const hc = Houses[h];
				if (hc != NULL && hc != PlayerPtr && !hc->IsObserver && hc->Class != NULL && !hc->Class->IsMultiplayPassive && !hc->IsDefeated) {
					enemy = hc;
					break;
				}
			}
			if (enemy != NULL) {
				PlayerPtr->Make_Enemy(enemy);
				enemy->Make_Enemy(PlayerPtr);
			}
			auto place_ca_bld = [&](HouseClass * owner, char const * bname, int bx, int by, int max_ring) -> BuildingClass * {
				StructType const sid = BuildingTypeClass::From_Name(bname);
				if (sid == STRUCT_NONE || owner == NULL) return NULL;
				for (int ring = 0; ring <= max_ring; ring++) {
					for (int dy = -ring; dy <= ring; dy += 2) {
						for (int dx = -ring; dx <= ring; dx += 2) {
							if (ring > 0 && std::max(std::abs(dx), std::abs(dy)) < ring - 1) continue;
							Cell const c(bx + dx, by + dy);
							if (!Map.In_Radar(c) || Map[c].Cell_Building() != NULL || Map[c].Cell_Techno() != NULL) continue;
							BuildingClass * b = (BuildingClass *)BuildingTypes[(int)sid]->Create_One_Of(owner);
							if (b != NULL && b->Unlimbo(Coord(c), DIR_N)) {
								return b;
							}
							delete b;
						}
					}
				}
				return NULL;
			};
			auto spawn_ca_unit = [&](HouseClass * owner, char const * uname, int ux, int uy, int max_ring, Dir256 dir, Cell const & dest, bool hunt) -> UnitClass * {
				UnitType const uid = UnitTypeClass::From_Name(uname);
				if (uid == UNIT_NONE || owner == NULL) return NULL;
				for (int ring = 0; ring <= max_ring; ring++) {
					for (int dy = -ring; dy <= ring; dy++) {
						for (int dx = -ring; dx <= ring; dx++) {
							if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
							Cell const c(ux + dx, uy + dy);
							if (!Map.In_Radar(c) || Map[c].Cell_Building() != NULL || Map[c].Cell_Techno() != NULL) continue;
							UnitClass * u = (UnitClass *)UnitTypes[(int)uid]->Create_One_Of(owner);
							if (u != NULL && u->Unlimbo(Map[c].Cell_Coord(), dir)) {
								if (hunt) {
									u->Assign_Mission(MISSION_HUNT);
								} else if (Map.In_Radar(dest)) {
									u->Assign_Mission(MISSION_MOVE);
									u->Assign_Destination(&Map[dest]);
								}
								u->Commence();
								return u;
							}
							delete u;
						}
					}
				}
				return NULL;
			};
			auto spawn_ca_air = [&](HouseClass * owner, char const * aname, int ax, int ay, int max_ring, Dir256 dir, Cell const & target) -> AircraftClass * {
				AircraftType const aid = AircraftTypeClass::From_Name(aname);
				if (aid == AIRCRAFT_NONE || owner == NULL) return NULL;
				for (int ring = 0; ring <= max_ring; ring++) {
					for (int dy = -ring; dy <= ring; dy += 2) {
						for (int dx = -ring; dx <= ring; dx += 2) {
							if (ring > 0 && std::max(std::abs(dx), std::abs(dy)) < ring - 1) continue;
							Cell const c(ax + dx, ay + dy);
							if (!Map.In_Radar(c)) continue;
							AircraftClass * a = (AircraftClass *)AircraftTypes[(int)aid]->Create_One_Of(owner);
							Coord spawn_coord = Map[c].Cell_Coord();
							spawn_coord.Z = Map.Get_Height_GL(spawn_coord) + Rule->FlightLevel;
							if (a != NULL && a->Unlimbo(spawn_coord, dir)) {
								a->Assign_Mission(MISSION_HUNT);
								if (Map.In_Radar(target)) {
									a->Assign_Destination(&Map[target]);
								}
								a->Commence();
								return a;
							}
							delete a;
						}
					}
				}
				return NULL;
			};
			int const wx = _CombinedArms.CX - _CombinedArms.Radius;
			int const wy = _CombinedArms.CY - _CombinedArms.Radius / 2;
			int const ex = _CombinedArms.CX + _CombinedArms.Radius;
			int const ey = _CombinedArms.CY + _CombinedArms.Radius / 2;
			Cell const east_target(ex, ey);
			Cell const west_target(wx, wy);
			Cell const mid_target(_CombinedArms.CX, _CombinedArms.CY);
			int made_bld = 0, made_air = 0, made_hover = 0, made_sub = 0, made_stealth = 0, made_ground = 0, made_jj = 0;
			// Powered forward outposts: Helipads, AA defenses (SAM + Rocket Towers), EMP Cannon, Stealth Generator, Power.
			for (int i = 0; i < 6; i++) {
				if (place_ca_bld(PlayerPtr, "NAAPWR", wx - 6, wy - 6 + i * 3, 12) != NULL) made_bld++;
				if (enemy != NULL && place_ca_bld(enemy, "NAAPWR", ex + 6, ey - 6 + i * 3, 12) != NULL) made_bld++;
			}
			for (int i = 0; i < 4; i++) {
				if (place_ca_bld(PlayerPtr, "GAHPAD", wx - 2, wy - 4 + i * 3, 12) != NULL) made_bld++;
				if (place_ca_bld(PlayerPtr, "GAROCK", wx + 4, wy - 6 + i * 4, 12) != NULL) made_bld++;
				if (enemy != NULL && place_ca_bld(enemy, "NASAM", ex - 4, ey - 6 + i * 4, 12) != NULL) made_bld++;
			}
			if (place_ca_bld(PlayerPtr, "GAEMP", wx, wy + 2, 14) != NULL) made_bld++;
			if (enemy != NULL) {
				if (place_ca_bld(enemy, "NASTLH", ex - 2, ey, 14) != NULL) made_bld++;
				if (place_ca_bld(enemy, "NAOBEL", ex - 5, ey - 2, 14) != NULL) made_bld++;
			}
			PlayerPtr->Recalc_Power_Drain();
			if (enemy != NULL) enemy->Recalc_Power_Drain();

			// Air Wing: Orca Fighters, Orca Bombers, Banshees, Harpies.
			static char const * const gdi_air[] = { "ORCA", "ORCAB", "ORCA", "ORCAB" };
			static char const * const nod_air[] = { "SCRIN", "APACHE", "SCRIN", "APACHE" };
			for (int i = 0; i < 12; i++) {
				if (spawn_ca_air(PlayerPtr, gdi_air[i % 4], wx + (i % 4) * 3, wy - 8 + (i / 4) * 5, 10, DIR_SE, east_target) != NULL) made_air++;
				if (enemy != NULL && spawn_ca_air(enemy, nod_air[i % 4], ex - (i % 4) * 3, ey - 8 + (i / 4) * 5, 10, DIR_NW, west_target) != NULL) made_air++;
			}
			// Jumpjet infantry flying across rivers & cliffs.
			InfantryType const jj_id = InfantryTypeClass::From_Name("JUMPJET");
			if (jj_id != INFANTRY_NONE) {
				for (int i = 0; i < 16; i++) {
					Cell const jc(wx + 2 + (i % 4) * 2, wy - 4 + (i / 4) * 2);
					if (!Map.In_Radar(jc)) continue;
					InfantryClass * jj = (InfantryClass *)InfantryTypes[(int)jj_id]->Create_One_Of(PlayerPtr);
					if (jj != NULL && jj->Unlimbo(Map[jc].Cell_Coord(), DIR_SE)) {
						jj->Assign_Mission(MISSION_HUNT);
						jj->Commence();
						made_jj++;
					} else {
						delete jj;
					}
				}
			}
			// Amphibious Hover MLRS squads crossing water & engaging.
			for (int i = 0; i < 16; i++) {
				if (spawn_ca_unit(PlayerPtr, "HVR", _CombinedArms.CX - 14, _CombinedArms.CY - 12 + i * 2, 14, DIR_SE, east_target, (i % 2) == 0) != NULL) made_hover++;
				if (enemy != NULL && spawn_ca_unit(enemy, "HVR", _CombinedArms.CX + 14, _CombinedArms.CY - 12 + i * 2, 14, DIR_NW, west_target, (i % 2) == 0) != NULL) made_hover++;
			}
			// Subterranean APCs & Devil's Tongues burrowing to distant objectives + Stealth Tanks + Mobile Sensor.
			for (int i = 0; i < 10; i++) {
				char const * const stype = (i % 2 == 0) ? "DLTN" : "SAPC";
				if (enemy != NULL && spawn_ca_unit(enemy, stype, ex - 2, ey - 10 + i * 2, 14, DIR_NW, west_target, false) != NULL) made_sub++;
				if (spawn_ca_unit(PlayerPtr, "SENSOR", wx + 4, wy - 4 + (i % 4) * 3, 14, DIR_SE, east_target, false) != NULL && i < 4) made_stealth++;
			}
			for (int i = 0; i < 12; i++) {
				if (enemy != NULL && spawn_ca_unit(enemy, "STNK", ex - 6, ey - 12 + i * 2, 14, DIR_NW, mid_target, true) != NULL) made_stealth++;
			}
			// Ground & Tunnel Convoy: route units right across the central tunnel / bridge corridor.
			static char const * const ground_mix[] = { "MMCH", "SONIC", "TTNK", "BGGY", "SMECH", "JUGG" };
			for (int i = 0; i < 24; i++) {
				if (spawn_ca_unit(PlayerPtr, ground_mix[i % 6], _CombinedArms.CX - 2, _CombinedArms.CY - 14 + (i % 6) * 2, 12, DIR_S, Cell(_CombinedArms.CX, _CombinedArms.CY + 24), (i % 3) == 0) != NULL) made_ground++;
				if (enemy != NULL && spawn_ca_unit(enemy, ground_mix[(i + 2) % 6], _CombinedArms.CX + 2, _CombinedArms.CY + 24 - (i % 6) * 2, 12, DIR_N, Cell(_CombinedArms.CX, _CombinedArms.CY - 14), (i % 3) == 0) != NULL) made_ground++;
			}
			DebugString("[VIEWDIAG] combined_arms_spawned frame=%d bld=%d air=%d jj=%d hover=%d sub=%d stealth=%d ground=%d\n",
				(int)Frame, made_bld, made_air, made_jj, made_hover, made_sub, made_stealth, made_ground);
		}
		if (_CombinedArms.Spawned && PlayerPtr != NULL) {
			auto pick_live_foe_cell = [&](Cell const & fallback) -> Cell {
				for (int i = 0; i < Units.Count(); i++) {
					UnitClass const * const u = Units[i];
					if (u != NULL && u->IsActive && !u->IsInLimbo && u->Strength > 0 && u->House != NULL && !PlayerPtr->Is_Ally(u->House) && u->Get_Height_AGL() >= 0) {
						return u->Get_Cell();
					}
				}
				for (int i = 0; i < Buildings.Count(); i++) {
					BuildingClass const * const b = Buildings[i];
					if (b != NULL && b->IsActive && !b->IsInLimbo && b->Strength > 0 && b->House != NULL && !PlayerPtr->Is_Ally(b->House)) {
						return b->Center_Coord().As_Cell();
					}
				}
				return fallback;
			};
			auto fire_super = [&](SuperWeaponType stype, Cell const & at, char const * tag) {
				if (stype == SUPER_NONE || (int)stype >= PlayerPtr->SuperWeapon.Count()) return;
				SuperClass * const sup = PlayerPtr->SuperWeapon[(int)stype];
				if (sup == NULL || !Map.In_Radar(at)) return;
				sup->Enable();
				sup->Forced_Charge(false);
				sup->Place(at, false);
				DebugString("[VIEWDIAG] combined_arms_super frame=%d kind=%s at=%d,%d\n", (int)Frame, tag, (int)at.X, (int)at.Y);
			};
			if (!_CombinedArms.EmpFired && Frame >= _CombinedArms.Frame + 90) {
				_CombinedArms.EmpFired = true;
				fire_super(SUPER_EM_PULSE, pick_live_foe_cell(Cell(_CombinedArms.CX + _CombinedArms.Radius / 2, _CombinedArms.CY + _CombinedArms.Radius / 4)), "EMP");
			}
			if (!_CombinedArms.IonFired && Frame >= _CombinedArms.Frame + 180) {
				_CombinedArms.IonFired = true;
				fire_super(SUPER_ION_CANNON, pick_live_foe_cell(Cell(_CombinedArms.CX + _CombinedArms.Radius - 2, _CombinedArms.CY + _CombinedArms.Radius / 2)), "ION");
			}
			if (!_CombinedArms.MultiFired && Frame >= _CombinedArms.Frame + 260) {
				_CombinedArms.MultiFired = true;
				fire_super(SUPER_MULTI_MISSILE, pick_live_foe_cell(Cell(_CombinedArms.CX, _CombinedArms.CY)), "MULTI");
			}
			if (Frame > _CombinedArms.Frame && (Frame - _CombinedArms.Frame) % 45 == 0) {
				int live_air = 0, live_hover = 0, live_sub = 0, live_cloaked = 0, live_stunned = 0, in_tunnel = 0;
				for (int i = 0; i < Aircraft.Count(); i++) {
					AircraftClass * const a = Aircraft[i];
					if (a == NULL || !a->IsActive || a->IsInLimbo || a->Strength <= 0) continue;
					live_air++;
					if (a->Get_Mission() == MISSION_GUARD || a->Get_Mission() == MISSION_NONE) {
						a->Assign_Mission(MISSION_HUNT);
						a->Commence();
					}
				}
				for (int i = 0; i < Units.Count(); i++) {
					UnitClass * const u = Units[i];
					if (u == NULL || !u->IsActive || u->IsInLimbo || u->Strength <= 0) continue;
					if (u->Class->Speed == SPEED_HOVER) live_hover++;
					if (u->Get_Height_AGL() < 0) live_sub++;
					if (u->CurrentTube >= 0) in_tunnel++;
					if (u->Cloak != UNCLOAKED) live_cloaked++;
					if (u->StunDuration > 0) live_stunned++;
				}
				for (int i = 0; i < Buildings.Count(); i++) {
					BuildingClass const * const b = Buildings[i];
					if (b == NULL || !b->IsActive || b->IsInLimbo || b->Strength <= 0) continue;
					if (b->Cloak != UNCLOAKED) live_cloaked++;
					if (b->StunDuration > 0) live_stunned++;
				}
				_CombinedArms.PeakAir = std::max(_CombinedArms.PeakAir, live_air);
				_CombinedArms.PeakSub = std::max(_CombinedArms.PeakSub, live_sub);
				_CombinedArms.PeakHover = std::max(_CombinedArms.PeakHover, live_hover);
				_CombinedArms.PeakCloaked = std::max(_CombinedArms.PeakCloaked, live_cloaked);
				_CombinedArms.PeakStunned = std::max(_CombinedArms.PeakStunned, live_stunned);
				_CombinedArms.PeakTunnel = std::max(_CombinedArms.PeakTunnel, in_tunnel);
				DebugString("[VIEWDIAG] combined_arms_tick frame=%d air=%d(pk=%d) hover=%d(pk=%d) sub=%d(pk=%d) tunnel=%d(pk=%d) cloaked=%d(pk=%d) stunned=%d(pk=%d) bullets=%d anims=%d\n",
					(int)Frame, live_air, _CombinedArms.PeakAir, live_hover, _CombinedArms.PeakHover,
					live_sub, _CombinedArms.PeakSub, in_tunnel, _CombinedArms.PeakTunnel,
					live_cloaked, _CombinedArms.PeakCloaked, live_stunned, _CombinedArms.PeakStunned,
					Bullets.Count(), Anims.Count());
			}
		}
	}
	Depot_Test_Tick();
	if (_SaveLoad.SaveFrame > 0 && !_SaveLoad.SaveDone && Frame == _SaveLoad.SaveFrame && PlayerPtr != NULL) {
		_SaveLoad.SaveDone = true;
		int const pre_u = Units.Count();
		int const pre_i = Infantry.Count();
		int const pre_b = Buildings.Count();
		int const pre_a = Aircraft.Count();
		int const pre_tm = Teams.Count();
		int const pre_tr = Triggers.Count();
		bool const ok = Save_Game("_BENCH_CAMP.SAV", "Benchmark Campaign Stability Probe");
		Random2Class save_rng = Scen->RandomNumber;
		DebugString("[VIEWDIAG] saveload_save frame=%d scen=%s ok=%d units=%d inf=%d bld=%d air=%d teams=%d triggers=%d bullets=%d rng=%08x\n",
			(int)Frame, Scen != NULL ? Scen->ScenarioName : "", (int)ok, pre_u, pre_i, pre_b, pre_a, pre_tm, pre_tr, Bullets.Count(), (unsigned)save_rng());
		Log_Voice_Seeds("save");
	}
	if (_SaveLoad.LoadFrame > 0 && (_SaveLoad.SaveDone || _SaveLoad.SaveFrame == 0) && !_SaveLoad.LoadDone && Frame == _SaveLoad.LoadFrame) {
		_SaveLoad.LoadDone = true;
		int const ask_frame = (int)Frame;
		_ArmedIndex = -1;
		Clear_Active_Playthrough_Run();	// Read as from the main menu: the save may be another run's.
		bool const ok = Load_Game("_BENCH_CAMP.SAV");
		if (_RevealAll) {
			_Revealed = false;
		}
		// The loaded game has new objects: an attack test follows whatever now stands on its start cell.
		for (AttackTest & t : _AttackTests) {
			if (t.Unit != NULL) {
				t.Unit = Map[Cell(t.X, t.Y)].Cell_Techno();
			}
		}
		Random2Class load_rng = Scen->RandomNumber;
		DebugString("[VIEWDIAG] saveload_load ask_frame=%d restored_frame=%d scen=%s ok=%d units=%d inf=%d bld=%d air=%d teams=%d triggers=%d bullets=%d rng=%08x\n",
			ask_frame, (int)Frame, Scen != NULL ? Scen->ScenarioName : "", (int)ok,
			Units.Count(), Infantry.Count(), Buildings.Count(), Aircraft.Count(), Teams.Count(), Triggers.Count(), Bullets.Count(), (unsigned)load_rng());
		Log_Voice_Seeds("load");
	}
	if (_SaveLoad.LoadDone && !_SaveLoad.PostLogged && Frame >= _SaveLoad.LoadFrame + 20) {
		_SaveLoad.PostLogged = true;
		DebugString("[VIEWDIAG] saveload_post frame=%d scen=%s units=%d inf=%d bld=%d air=%d teams=%d triggers=%d bullets=%d anims=%d\n",
			(int)Frame, Scen != NULL ? Scen->ScenarioName : "",
			Units.Count(), Infantry.Count(), Buildings.Count(), Aircraft.Count(), Teams.Count(), Triggers.Count(), Bullets.Count(), Anims.Count());
	}
	if (_CrateDemo.Enabled) {
		if (!_CrateDemo.Resolved && Frame >= 5) {
			_CrateDemo.Resolved = true;
			Cell origin(_CrateDemo.X, _CrateDemo.Y);
			if (_CrateDemo.X <= 0 || _CrateDemo.Y <= 0) {
				bool found_origin = false;
				if (PlayerPtr != NULL && PlayerPtr->ConYards.Count() > 0 && PlayerPtr->ConYards[0] != NULL) {
					origin = PlayerPtr->ConYards[0]->Center_Coord().As_Cell() + Cell(3, 3);
					found_origin = true;
				}
				if (!found_origin && PlayerPtr != NULL) {
					for (int bi = 0; bi < Buildings.Count(); bi++) {
						BuildingClass * const b = Buildings[bi];
						if (b != NULL && b->IsActive && !b->IsInLimbo && b->House == PlayerPtr) {
							origin = b->Center_Coord().As_Cell() + Cell(3, 3);
							found_origin = true;
							break;
						}
					}
				}
				if (!found_origin && PlayerPtr != NULL) {
					for (int ui = 0; ui < Units.Count(); ui++) {
						UnitClass * const u = Units[ui];
						if (u != NULL && u->IsActive && !u->IsInLimbo && u->House == PlayerPtr) {
							origin = u->Center_Coord().As_Cell() + Cell(3, 3);
							found_origin = true;
							break;
						}
					}
				}
				if (!found_origin && TacticalMap != NULL) {
					origin = Cell(Map.MapRect.X + Map.MapRect.Width / 2, Map.MapRect.Y + Map.MapRect.Height / 2);
				}
			}
			auto find_spot = [&](Cell base) -> Cell {
				for (int r = 0; r < 10; r++) {
					for (int dy = -r; dy <= r; dy++) {
						for (int dx = -r; dx <= r; dx++) {
							Cell const cand = base + Cell(dx, dy);
							if (Map.In_Radar(cand) && Map[cand].Overlay == OVERLAY_NONE && Map[cand].Cell_Building() == NULL && Map[cand].Is_Clear_To_Build(SPEED_TRACK)) {
								return(cand);
							}
						}
					}
				}
				return(CELL_NONE);
			};
			_CrateDemo.CAppear = find_spot(origin);
			_CrateDemo.CCapture = find_spot(origin + Cell(-3, 1));
			_CrateDemo.CDisappear = find_spot(origin + Cell(3, -1));
			if (_CrateDemo.CCapture != CELL_NONE && Rule->CrateImg != NULL) {
				int const old_init = ScenarioInit;
				ScenarioInit = 0;
				new OverlayClass(Rule->CrateImg, _CrateDemo.CCapture);
				ScenarioInit = old_init;
			}
			if (_CrateDemo.CDisappear != CELL_NONE && Rule->WoodCrateImg != NULL) {
				int const old_init = ScenarioInit;
				ScenarioInit = 0;
				new OverlayClass(Rule->WoodCrateImg, _CrateDemo.CDisappear);
				ScenarioInit = old_init;
			}
			DebugString("[VIEWDIAG] cratedemo origin=%d,%d appear=%d,%d capture=%d,%d disappear=%d,%d\n",
				(int)origin.X, (int)origin.Y,
				(int)_CrateDemo.CAppear.X, (int)_CrateDemo.CAppear.Y,
				(int)_CrateDemo.CCapture.X, (int)_CrateDemo.CCapture.Y,
				(int)_CrateDemo.CDisappear.X, (int)_CrateDemo.CDisappear.Y);
		}
		if (_CrateDemo.Resolved && !_CrateDemo.AppearDone && Frame == _CrateDemo.AppearFrame && _CrateDemo.CAppear != CELL_NONE && Rule->WoodCrateImg != NULL) {
			_CrateDemo.AppearDone = true;
			int const old_init = ScenarioInit;
			ScenarioInit = 0;
			new OverlayClass(Rule->WoodCrateImg, _CrateDemo.CAppear);
			ScenarioInit = old_init;
			SpriteFx_Crate_Appear(_CrateDemo.CAppear);
			ShaderFX::Crate_Appear(Map[_CrateDemo.CAppear].Cell_Coord(), _CrateDemo.CAppear);
			DebugString("[VIEWDIAG] cratedemo appear at %d,%d frame=%d\n", (int)_CrateDemo.CAppear.X, (int)_CrateDemo.CAppear.Y, (int)Frame);
		}
		if (_CrateDemo.Resolved && !_CrateDemo.CaptureDone && Frame == _CrateDemo.CaptureFrame && _CrateDemo.CCapture != CELL_NONE) {
			_CrateDemo.CaptureDone = true;
			CellClass & c = Map[_CrateDemo.CCapture];
			OverlayType const ov = c.Overlay;
			int const od = static_cast<int>(c.OverlayData);
			Map.Remove_Crate(_CrateDemo.CCapture);
			if (ov != OVERLAY_NONE) {
				SpriteFx_Crate_Capture(c, static_cast<int>(ov), od);
			}
			ShaderFX::Crate_Capture(c.Cell_Coord(), 12, true);
			DebugString("[VIEWDIAG] cratedemo capture at %d,%d frame=%d\n", (int)_CrateDemo.CCapture.X, (int)_CrateDemo.CCapture.Y, (int)Frame);
		}
		if (_CrateDemo.Resolved && !_CrateDemo.DisappearDone && Frame == _CrateDemo.DisappearFrame && _CrateDemo.CDisappear != CELL_NONE) {
			_CrateDemo.DisappearDone = true;
			CellClass & c = Map[_CrateDemo.CDisappear];
			if (c.Overlay != OVERLAY_NONE) {
				SpriteFx_Crate_Disappear(c);
				ShaderFX::Crate_Disappear(c.Cell_Coord(), _CrateDemo.CDisappear);
				Map.Remove_Crate(_CrateDemo.CDisappear);
			}
			DebugString("[VIEWDIAG] cratedemo disappear at %d,%d frame=%d\n", (int)_CrateDemo.CDisappear.X, (int)_CrateDemo.CDisappear.Y, (int)Frame);
		}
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
		if (!Map.In_Radar(Cell(k.X, k.Y))) continue;
		auto find_target = [&]() -> TechnoClass * {
			BuildingClass * b = Map[Cell(k.X, k.Y)].Cell_Building();
			if (b != NULL && b->IsActive && !b->IsInLimbo && b->Strength > 0) return b;
			UnitClass * best_u = NULL;
			int best_d = 512;
			Coord const c0 = Cell(k.X, k.Y).As_Coord();
			for (int ui = 0; ui < Units.Count(); ui++) {
				UnitClass * u = Units[ui];
				if (u == NULL || !u->IsActive || u->IsInLimbo || u->Strength <= 0) continue;
				int const d = Point2D(u->Center_Coord().X, u->Center_Coord().Y).Distance_To(Point2D(c0.X, c0.Y));
				if (d < best_d) { best_d = d; best_u = u; }
			}
			return best_u;
		};
		auto fill_target = [&](TechnoClass * t) {
			if (t == NULL || k.FillPct <= 0 || k.TibSlot < 0) return;
			StorageClass * st = (t->RTTI == RTTI_BUILDING) ? &static_cast<BuildingClass *>(t)->Storage
				: (t->RTTI == RTTI_UNIT ? &static_cast<UnitClass *>(t)->Storage : NULL);
			int const cap = (t->RTTI == RTTI_BUILDING) ? static_cast<BuildingClass *>(t)->Class->Capacity
				: (t->RTTI == RTTI_UNIT ? static_cast<UnitClass *>(t)->Class->Capacity : 0);
			if (st == NULL || cap <= 0) return;
			int const want = cap * k.FillPct / 100 - st->Get_Total_Amount();
			if (want > 0) {
				if (k.TibSlot == 2) {
					st->Increase_Amount(want - want / 2, 0);
					st->Increase_Amount(want / 2, 1);
				} else {
					st->Increase_Amount(want, std::clamp(k.TibSlot, 0, 3));
				}
			}
		};
		if (Frame == 25 && k.FillPct > 0) {
			fill_target(find_target());
		}
		if (Frame != k.Frame) continue;
		if (StartDelivery::Is_Active()) {
			StartDelivery::Reset();
		}
		TechnoClass * target = find_target();
		fill_target(target);
		int damage = (target != NULL) ? ((int)target->Strength + 500) : 0;
		ResultType const r = (target != NULL && damage > 0) ? target->Take_Damage(damage, 0, Rule->C4Warhead, NULL, true) : RESULT_NONE;
		DebugString("[VIEWDIAG] kill target at %d,%d: %s result=%d\n", k.X, k.Y, target != NULL ? target->TClass->IniName.c_str() : "none", (int)r);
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
	if (!_TraceTypes.empty() && Frame % _TraceEvery == 0) {
		auto trace = [](FootClass * foot, char const * type_name, int turret, int drawn, int stock) {
			if (foot == NULL || !foot->IsActive || foot->IsInLimbo || _TraceTypes.find(std::string("/") + type_name + "/") == std::string::npos) {
				return;
			}
			Coord const at = foot->Center_Coord();
			auto found = _TraceLast.find(foot->ID);
			int travel = -1;
			int step = 0;
			if (found != _TraceLast.end()) {
				step = Point2D(found->second).Distance_To(Point2D(at));
				if (step > 0) {
					travel = (int)DirType().Direction(found->second, at).Round_To_256();
				}
			}
			_TraceLast[foot->ID] = at;
			Cell const nav = foot->NavCom != NULL ? foot->NavCom->Center_Coord().As_Cell() : Cell(-1, -1);
			Cell const tar = foot->TarCom != NULL ? foot->TarCom->Center_Coord().As_Cell() : Cell(-1, -1);
			int const tar_dir = foot->TarCom != NULL ? (int)foot->Direction(foot->TarCom).Round_To_256() : -1;
			Coord const head = foot->Locomotion->Head_To_Coord();
			DebugString("[TRACE] frame=%d id=%d type=%s house=%d at=%d,%d,%d height=%d travel=%d step=%d facing=%d turret=%d drawn=%d stock=%d firing=%d mission=%s nav=%d,%d tar=%d,%d tardir=%d head=%d,%d moving=%d now=%d\n",
				(int)Frame, foot->ID, type_name, foot->House != NULL ? (int)foot->House->HeapID : -1, at.X, at.Y, at.Z, foot->HeightAGL, travel, step,
				(int)foot->PrimaryFacing.Current().Round_To_256(), turret, drawn, stock, (int)foot->IsFiring, MissionClass::Mission_Name(foot->Get_Mission()), (int)nav.X, (int)nav.Y, (int)tar.X, (int)tar.Y, tar_dir,
				head != COORD_NONE ? (int)head.As_Cell().X : -1, head != COORD_NONE ? (int)head.As_Cell().Y : -1,
				(int)foot->Locomotion->Is_Moving(), (int)foot->Locomotion->Is_Moving_Now());
		};
		for (int index = 0; index < Units.Count(); index++) {
			UnitClass * unit = Units[index];
			if (unit != NULL) {
				int const facing = (int)unit->PrimaryFacing.Current().Round_To_256();
				trace(unit, unit->Class->IniName.c_str(), (int)unit->SecondaryFacing.Current().Round_To_256(), facing, facing);
				if (unit->IsActive && !unit->IsInLimbo && unit->Class->IsToHarvest
					&& _TraceTypes.find(std::string("/") + unit->Class->IniName.c_str() + "/") != std::string::npos) {
					HouseClass * h = unit->House;
					Cell const c = unit->Center_Coord().As_Cell();
					DebugString("[TRACE_HARV] frame=%d id=%d type=%s house=%d cell=%d,%d hp=%d/%d bails=%d/%d air=%d perched=%d dumping=%d mission=%s status=%d credits=%d tib=%d/%d avail=%d\n",
						(int)Frame, unit->ID, unit->Class->IniName.c_str(), h != NULL ? (int)h->HeapID : -1,
						(int)c.X, (int)c.Y, unit->Strength, unit->Class->MaxStrength,
						unit->Storage.Get_Total_Amount(), unit->Class->Capacity,
						(int)unit->Is_Aerial_Flight_Active(), (int)unit->Is_Aerial_Perched(), (int)unit->IsDumping,
						MissionClass::Mission_Name(unit->Get_Mission()), unit->Status,
						h != NULL ? h->Credits : 0,
						h != NULL ? h->Tiberium.Get_Total_Amount() : 0,
						h != NULL ? h->Capacity : 0,
						h != NULL ? (int)h->Available_Money() : 0);
				}
			}
		}
		for (int index = 0; index < Infantry.Count(); index++) {
			InfantryClass * soldier = Infantry[index];
			if (soldier != NULL) {
				// The facing InfantryClass::Shape_Number draws the soldier with (drawn), and the one the stock rule drew it
				// with (stock: toward any target a jumpjet holds).
				int const own = (int)soldier->PrimaryFacing.Current().Round_To_256();
				int const at_target = soldier->TarCom != NULL ? (int)soldier->Direction(soldier->TarCom).Round_To_256() : own;
				bool const travelling = soldier->Locomotion->Is_Really_Moving_Now();
				bool const by_target = soldier->Is_JumpJet() && InfantryAnim::Jumpjet_Faces_Target(soldier->TarCom != NULL, travelling, soldier->IsFiring);
				int const stock = (soldier->Is_JumpJet() && soldier->TarCom != NULL) ? at_target : own;
				trace(soldier, soldier->Class->IniName.c_str(), -1, by_target ? at_target : own, stock);
			}
		}
	}
	if (_BoxSelectFrame > 0 && TacticalMap != NULL) {
		if (Frame == _BoxSelectFrame - 10) {
			TacticalMap->Set_Tactical_Position(Coord(Cell(_BoxSelectX, _BoxSelectY), 0));
		}
		if (Frame == _BoxSelectFrame) {
			// The sweep decision of 71314f3a for the same box: it stopped at the first other unit in draw order, so a
			// harvester drawn after that unit never counted and no harvester was left out.
			bool stock_harvesters = false;
			bool stock_others = false;
			int order = 0;
			for (int index = 0; index < (int)Tactical::SelectableObjects.size() && !stock_others; index++) {
				ObjectClass const * object = Tactical::SelectableObjects[index].Object;
				Point2D const at = Tactical::SelectableObjects[index].Position - Point2D(TacticalMap->TacPixelX, TacticalMap->TacPixelY);
				if (object == NULL || !object->IsActive || object->IsInLimbo || !TacticalRect.Is_Point_Within(at) || object->Owner_HouseClass() == NULL
					|| !object->Owner_HouseClass()->Is_Player_Control() || !object->Class_Of()->IsSelectable || object->RTTI == RTTI_BUILDING) {
					continue;
				}
				bool const harvester = object->RTTI == RTTI_UNIT && (static_cast<UnitClass const *>(object)->Class->IsToHarvest || static_cast<UnitClass const *>(object)->Class->IsToVeinHarvest);
				DebugString("[BOXSELECT] frame=%d draw_order=%d %s harvester=%d\n", (int)Frame, order++, object->Class_Of()->IniName.c_str(), (int)harvester);
				(harvester ? stock_harvesters : stock_others) = true;
			}
			DebugString("[BOXSELECT] frame=%d stock_rule_skips_harvesters=%d\n", (int)Frame, (int)(Options.BoxSelectSkipsHarvesters && stock_harvesters && stock_others));
			Unselect_All();
			TacticalMap->Select_These(TacticalRect, Bandbox_Selection_Callback);
			int harvesters = 0;
			for (int index = 0; index < CurrentObject.Count(); index++) {
				ObjectClass const * object = CurrentObject[index];
				bool const harvester = object->RTTI == RTTI_UNIT && (static_cast<UnitClass const *>(object)->Class->IsToHarvest || static_cast<UnitClass const *>(object)->Class->IsToVeinHarvest);
				harvesters += harvester ? 1 : 0;
				Cell const at = object->Center_Coord().As_Cell();
				DebugString("[BOXSELECT] frame=%d selected %s at %d,%d harvester=%d\n", (int)Frame, object->Class_Of()->IniName.c_str(), (int)at.X, (int)at.Y, (int)harvester);
			}
			int candidates = 0;
			for (int index = 0; index < (int)Tactical::SelectableObjects.size(); index++) {
				ObjectClass const * object = Tactical::SelectableObjects[index].Object;
				if (object != NULL && object->IsActive && object->Owner_HouseClass() != NULL && object->Owner_HouseClass()->Is_Player_Control()) {
					Cell const at = object->Center_Coord().As_Cell();
					DebugString("[BOXSELECT] frame=%d in view %s at %d,%d\n", (int)Frame, object->Class_Of()->IniName.c_str(), (int)at.X, (int)at.Y);
					candidates++;
				}
			}
			DebugString("[BOXSELECT] frame=%d option=%d selected=%d harvesters=%d own_in_view=%d\n", (int)Frame, (int)Options.BoxSelectSkipsHarvesters, CurrentObject.Count(), harvesters, candidates);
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
		} else if (_stricmp(t.Kind, "kill") == 0) {
			DebugString("[VIEWDIAG] structure event %s at %d,%d: %s\n", t.Kind, t.X, t.Y, building->Class->IniName.c_str());
			int damage = building->Strength * 10;
			building->Take_Damage(damage, 0, Rule->C4Warhead, NULL, true);
			continue;
		}
		DebugString("[VIEWDIAG] structure event %s at %d,%d: %s\n", t.Kind, t.X, t.Y, building->Class->IniName.c_str());
	}
	for (UpgradeTest const & t : _UpgradeTests) {
		if (Frame != t.Frame) continue;
		BuildingClass * building = Map.In_Radar(Cell(t.X, t.Y)) ? Map[Cell(t.X, t.Y)].Cell_Building() : NULL;
		StructType const id = BuildingTypeClass::From_Name(t.Type);
		bool done = false;
		if (building != NULL && id != STRUCT_NONE) {
			BuildingClass * upgrade = (BuildingClass *)BuildingTypes[(int)id]->Create_One_Of(building->House);
			done = upgrade != NULL && upgrade->Unlimbo(Coord(Cell(t.X, t.Y)), DIR_N);
			if (!done && upgrade != NULL) {
				delete upgrade;
			}
		}
		DebugString("[VIEWDIAG] upgrade %s at %d,%d frame=%d: %s\n", t.Type, t.X, t.Y, (int)Frame, done ? "installed" : "refused");
	}
	for (UpgradeTest const & t : _UpgradeSellTests) {
		if (Frame != t.Frame) continue;
		BuildingClass * building = Map.In_Radar(Cell(t.X, t.Y)) ? Map[Cell(t.X, t.Y)].Cell_Building() : NULL;
		char const * const sent = (building != NULL && building->Strength > 0) ? UpgradeSell::Bench_Click(t.X, t.Y, t.Type) : "no host";
		DebugString("[VIEWDIAG] upgrade sell %s at %d,%d frame=%d: %s\n", t.Type, t.X, t.Y, (int)Frame, sent);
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
				if (unit != NULL && Technos.ID(unit) >= 0 && unit->IsActive && !unit->IsInLimbo && unit->Strength > 0) {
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
		if (t.Unit != NULL && Technos.ID(t.Unit) < 0) {
			t.Unit = NULL;
		}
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
			BuildingClass * const aim = t.AtBuilding ? Map[Cell(t.TargetX, t.TargetY)].Cell_Building() : NULL;
			if (aim != NULL) {
				t.Unit->Assign_Target(aim);
			} else {
				t.Unit->Assign_Target(&Map[Cell(t.TargetX, t.TargetY)]);
			}
			t.Unit->Assign_Mission(MISSION_ATTACK);
		}
		if (VfxDemo::Theatre && t.Unit && Frame >= t.StartFrame && t.Unit->IsActive && !t.Unit->IsInLimbo) {
			int const arm = t.Unit->Arm.Value();
			if (arm > t.PrevArm && (strcmp(t.Type,"BGGY") == 0 || strcmp(t.Type,"E1") == 0 || strcmp(t.Type,"SMECH") == 0 || strcmp(t.Type,"MMCH") == 0)) {
				Coord target(Cell(t.TargetX,t.TargetY),0);
				target.Z = Map.Get_Height_GL(target);
				VfxDemo::Trail(t.Unit->Fire_Coord(0), target, strcmp(t.Type,"MMCH") == 0 ? 6 : 5);
				DebugString("[VFX22] muzzle %s frame=%d\n",t.Type,int(Frame));
			}
			t.PrevArm = arm;
		}
		if (t.Unit != NULL && Frame >= t.StartFrame && Frame % 10 == 0 && t.Unit->IsActive) {
			Coord const at = t.Unit->Center_Coord();
			Coord const fire = t.Unit->Fire_Coord(0);
			Coord const mount = t.Unit->Turret_Coord(0);
			BuildingClass const * const struck = t.AtBuilding ? Map[Cell(t.TargetX, t.TargetY)].Cell_Building() : NULL;
			DebugString("[VIEWDIAG] attack %s frame=%d at=%d,%d,%d fire=%d,%d,%d mount=%d,%d,%d facing=%d turret=%d mission=%d arm=%d target=%d\n", t.Type, (int)Frame, at.X, at.Y, at.Z, fire.X, fire.Y, fire.Z, mount.X, mount.Y, mount.Z, (int)t.Unit->PrimaryFacing.Current().Round_To_256(), (int)t.Unit->Turret_Facing().Round_To_256(), (int)t.Unit->Get_Mission(), (int)t.Unit->Arm.Value(), struck != NULL ? (int)struck->Strength : -1);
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
				// An infantry name places that many soldiers and walks them there (they are not tracked like the vehicles).
				InfantryType const inf_id = (id == UNIT_NONE) ? InfantryTypeClass::From_Name(_DriveType) : INFANTRY_NONE;
				// Aircraft names joined by '+' (ORCA+APACHE) put DriveCount of each in the air near DriveFrom and fly them there.
				if (id == UNIT_NONE && inf_id == INFANTRY_NONE) {
					std::string names(_DriveType);
					int row = 0;
					for (size_t at = 0; at <= names.size(); row++) {
						size_t const end = std::min(names.find('+', at), names.size());
						std::string const name = names.substr(at, end - at);
						at = end + 1;
						AircraftType const air_id = AircraftTypeClass::From_Name(name.c_str());
						for (int k = 0; air_id != AIRCRAFT_NONE && k < _DriveCount; k++) {
							// DriveCross=<x> sends every second name down across the others' way, along column x.
							bool const cross = _DriveCross > 0 && (row & 1) != 0;
							Cell const cell = cross ? Cell(_DriveCross + row * 2 + k * 2, _DriveFromY - 14) : Cell(_DriveFromX + k * 2, _DriveFromY + row * 2);
							AircraftClass * air = (AircraftClass *)AircraftTypes[(int)air_id]->Create_One_Of(PlayerPtr);
							if (air != NULL && air->Unlimbo(Coord(cell, 0), DIR_SE)) {
								DebugString("[VIEWDIAG] drive made %s at %d,%d\n", name.c_str(), (int)cell.X, (int)cell.Y);
								air->Assign_Mission(MISSION_MOVE);
								air->Assign_Destination(&Map[cross ? Cell(cell.X, _DriveFromY + 24) : Cell(_DriveX + k * 2, _DriveY + row * 2)]);
							} else if (air != NULL) {
								delete air;
							}
						}
					}
				}
				for (int made = 0, k = 0; inf_id != INFANTRY_NONE && made < _DriveCount && k < 48; k++) {
					Cell const cell(_DriveFromX + (k % 7) - 3, _DriveFromY + (k / 7) - 3);
					InfantryClass * inf = (InfantryClass *)InfantryTypes[(int)inf_id]->Create_One_Of(PlayerPtr);
					if (inf != NULL && inf->Unlimbo(Coord(cell, 0), DIR_SE)) {
						DebugString("[VIEWDIAG] drive made %s at %d,%d\n", _DriveType, (int)cell.X, (int)cell.Y);
						inf->Assign_Mission(MISSION_MOVE);
						inf->Assign_Destination(&Map[Cell(_DriveX, _DriveY)]);
						_DrivenInf.push_back(inf);
						_DrivenInfCell.push_back(-1);
						made++;
					} else if (inf != NULL) {
						delete inf;
					}
				}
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
			UnitClass * const drv = _Driven[n];
			if (drv == NULL) {
				continue;
			}
			bool alive = false;
			for (int index = 0; index < Units.Count(); index++) {
				if (Units[index] == drv && drv->IsActive && !drv->IsInLimbo) {
					alive = true;
					break;
				}
			}
			if (!alive) {
				_Driven[n] = NULL;
				DebugString("[VIEWDIAG] driven %d frame=%d destroyed\n", (int)n, (int)Frame);
				continue;
			}
			Cell const at = drv->Center_Coord().As_Cell();
			// The unit's strength is part of the record, so a hurt unit logs a line too.
			int const code = ((int)at.X * 1000 + (int)at.Y) * 4096 + std::clamp(drv->Strength, 0, 4095);
			if (code != _DrivenCell[n]) {
				_DrivenCell[n] = code;
				CellClass const & here = Map[at];
				DebugString("[VIEWDIAG] driven %d frame=%d cell=%d,%d strength=%d ramp=%d veins=%d\n", (int)n, (int)Frame, (int)at.X, (int)at.Y,
					drv->Strength, (int)here.Ramp, here.Overlay == OVERLAY_VEINS ? (int)here.OverlayData : -1);
			}
		}
	}
	for (size_t n = 0; n < _DrivenInf.size(); n++) {
		InfantryClass * const inf = _DrivenInf[n];
		if (inf == NULL) {
			continue;
		}
		bool alive = false;
		for (int index = 0; index < Infantry.Count(); index++) {
			if (Infantry[index] == inf && inf->IsActive && !inf->IsInLimbo) {
				alive = true;
				break;
			}
		}
		if (!alive) {
			_DrivenInf[n] = NULL;
			DebugString("[VIEWDIAG] driven soldier %d frame=%d gone\n", (int)n, (int)Frame);
			continue;
		}
		Coord const where = inf->Center_Coord();
		Cell const at = where.As_Cell();
		int const code = (int)at.X * 1000 + (int)at.Y;
		// On a rock cell of the half cliff sets every frame is logged, with the place inside the cell (0..255 each
		// way), so a soldier that clips a corner can be told from one that walks through.
		bool const on_rock = Map[at].Is_Half_Cliff_Rock();
		if (code != _DrivenInfCell[n] || on_rock) {
			_DrivenInfCell[n] = code;
			DebugString("[VIEWDIAG] driven soldier %d frame=%d cell=%d,%d ramp=%d height=%d in_cell=%d,%d z=%d halfrock=%d\n", (int)n, (int)Frame, (int)at.X, (int)at.Y,
				(int)Map[at].Ramp, (int)Map[at].Height, (int)(where.X % CELL_LEPTON), (int)(where.Y % CELL_LEPTON), (int)where.Z, on_rock ? 1 : 0);
		}
	}
	if (!_CellProbe.empty() && Frame >= _CellProbeFrame && (Frame == _CellProbeFrame || (_CellProbeEvery > 0 && (Frame - _CellProbeFrame) % _CellProbeEvery == 0))) {
		for (Cell const & at : _CellProbe) {
			if (!Map.In_Radar(at)) {
				DebugString("[VIEWDIAG] cellprobe frame=%d cell=%d,%d off the map\n", (int)Frame, (int)at.X, (int)at.Y);
				continue;
			}
			CellClass const & here = Map[at];
			TechnoClass const * const techno = here.Cell_Techno();
			DebugString("[VIEWDIAG] cellprobe frame=%d cell=%d,%d tile=%d sub=%d height=%d ramp=%d land=%d passable=%d build=%d mapped=%d visible=%d halfrock=%d behindhalf=%d techno=%s\n",
				(int)Frame, (int)at.X, (int)at.Y, (int)here.ITType, (int)here.SubTile, (int)here.Height, (int)here.Ramp, (int)here.Land_Type(), (int)here.Passability,
				here.Is_Clear_To_Build() ? 1 : 0, here.IsMapped ? 1 : 0, here.IsVisible ? 1 : 0, here.Is_Half_Cliff_Rock() ? 1 : 0, here.Is_Behind_Half_Cliff() ? 1 : 0,
				techno != NULL ? techno->Class_Of()->Name() : "none");
			if (Frame == _CellProbeFrame) {
				Ambience::Log_Environment(at);
			}
		}
	}
	if (_WriteMapFrame > 0 && Frame == _WriteMapFrame) {
		CCINIClass map;
		Map.Write_INI(map);
		OverlayClass::Write_INI(map);
		RawFileClass file("BENCHMAP.MAP");
		map.Save(file, true);
	}
	Fps_Bench_Tick();
	if (_Shots.empty() || TacticalMap == NULL) {
		return;
	}
	if (_RevealAll && !_Revealed && Frame >= 2) {
		Map.Reveal_The_Map(true);
		_Revealed = true;
	}
	Shroud_Bench_Tick();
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
		if (_Next < _ShotIndStyles.size()) {
			Options.HdUnitIndicators = true;
			Options.UnitIndicatorStyle = _ShotIndStyles[_Next];
			DebugString("[VIEWDIAG] shot=%d indicator_style=%d\n", (int)_Next, Options.UnitIndicatorStyle);
		}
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
			} else if (shot.CellX == 902 && _CrateDemo.Enabled && _CrateDemo.CAppear != CELL_NONE) {
				Cell const target = (shot.CellY == 1 && _CrateDemo.CCapture != CELL_NONE) ? _CrateDemo.CCapture
					: ((shot.CellY == 2 && _CrateDemo.CDisappear != CELL_NONE) ? _CrateDemo.CDisappear : _CrateDemo.CAppear);
				TacticalMap->Set_Tactical_Position(Coord(target, 0));
			} else if (shot.CellX == 904) {
				// Bench only: view 904:n centres on the bridge deck RicochetDemo found.
				if (_RicochetDeck != CELL_NONE) {
					TacticalMap->Set_Tactical_Position(Coord(_RicochetDeck, 0));
				}
			} else if (shot.CellX == 903) {
				// Bench only: view 903:n centres on the water the WakeDemo key found.
				if (_WakeDemo.Centre != CELL_NONE) {
					TacticalMap->Set_Tactical_Position(Coord(_WakeDemo.Centre, 0));
				}
			} else if (shot.CellX == 905 && _IndDemo.Enabled) {
				// Bench only: view 905:n centres on the IndDemo squad/formation cluster.
				int const oy = (_IndDemo.Mode == 1) ? -2 : 0;
				TacticalMap->Set_Tactical_Position(Coord(Cell(_IndDemo.CX - 1, _IndDemo.CY + oy), 0));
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
	if (_ReplayAdvanceProbe && _ReplayAdvanceStep == 1) {
		if (++_ReplayScreenPasses >= 5) {
			_ReplayScreenPasses = 0;
			return(true);
		}
		return(false);
	}
	if (_PauseState != 1) {
		return(false);
	}
	if (_PausePasses == 0) {
		DebugString("[VIEWDIAG] pause: menu up at frame %d\n", (int)Frame);
	}
	++_PausePasses;
	if (_PausePasses == _PauseHold / 2) {
		if (_PauseScreenCapture) {
			unsigned short const key = ScreenCapture_Bound_Key();
			DebugString("[VIEWDIAG] pause: screen capture key=0x%X at frame %d\n", (unsigned)key, (int)Frame);
			if (key != 0) {
				Shell_Push_Key(key);
			} else {
				Execute_Command("ScreenCapture");
			}
		} else {
			char path[300];
			snprintf(path, sizeof(path), "%s%sPAUSE_%d.BMP", _ShotDir.c_str(), _ShotDir.empty() ? "" : "\\", (int)Frame);
			Backend_Request_Screenshot(path, 0, 0, 0, 0, 0, 0);
		}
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


bool Viewdiag_Garrison_Owner(void)
{
	return(_GarrisonOwner);
}


bool Viewdiag_Air_Trace(void)
{
	return(_AirTrace);
}


bool Viewdiag_Air_Clear_Off(void)
{
	return(_AirClearOff);
}


bool Viewdiag_Lamp_Debug(void)
{
	return(_LampDebug && _Logging);
}


bool Viewdiag_Lamp_Marks(void)
{
	return(_LampMarks && _Logging);
}


bool Viewdiag_Hold_Detail(void)
{
	return(_HoldDetail);
}


int Viewdiag_Edge_Debug(void)
{
	return(_EdgeDebug);
}


int Viewdiag_Contact_Debug(void)
{
	return(_ContactDebug);
}


int Viewdiag_Soft_Terrain(void)
{
	return(_SoftTerrain);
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


bool Viewdiag_Play_Over(void)
{
	return(_ZoomPlayOver);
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


float Viewdiag_Anim_Ground_Share(void)
{
	return(_AnimGroundShare);
}


bool Viewdiag_Slot_Reserve(void)
{
	return(_SlotReserve);
}


int Viewdiag_Hud_Weather_Cycle(void)
{
	return(_HudWeatherCycle);
}


int Viewdiag_Effects_Off(void)
{
	return(_EffectsOff);
}


int Viewdiag_Gas_Haste(void)
{
	return(_GasHaste);
}


bool Viewdiag_Gas_Log(void)
{
	return(_IsGasLog);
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


int Viewdiag_God_Rays(void)
{
	return(_GodRays);
}


float Viewdiag_God_Rays_Gain(void)
{
	return(_GodRaysGain);
}


bool Viewdiag_Active(void)
{
	return(!_Shots.empty() || !_FpsShots.empty() || _SkipMovies);
}


bool Viewdiag_Skip_Movies(void)
{
	return(_SkipMovies || _ReplayAdvanceProbe);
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
	if (UrbanDirector::Is_Active()) {
		UrbanDirector::TelemetryStats const ts = UrbanDirector::Get_Telemetry_Stats();
		UrbanDirector::DiagStats const ds = UrbanDirector::Get_Diag_Stats();
		UrbanDirectorMath::PresentationSnapshot const & snap = UrbanDirector::Get_Presentation_Snapshot();
		DebugString(
			"[VIEWDIAG_URBAN] shot=%d frame=%d cap=%d sync=%d diurnal=%d wx=%d crowd_pct=%d "
			"crossings=%d/%d warn=%d cordons=%d incidents=%d arrivals=%d civs=%d gpupeds=%d "
			"clusters=%d/%d/%d sup_pct=%d dirty=%d rast=%d tib_ovf=%u dyn=%d auth=%d crc=%08X\n",
			shot, static_cast<int>(Frame),
			static_cast<int>(snap.Cap),
			static_cast<int>(UrbanDirector::Scenario_Overrides().FenceSyncMode),
			static_cast<int>(snap.Diurnal),
			static_cast<int>(snap.Weather),
			UrbanDirector::Active_Crowd_Density_Percent(),
			ts.ActiveCrossings, ds.CrossingCount, ts.ActiveTrainWarn,
			ts.ActiveCordons, ts.ActiveIncidents, ts.ArrivalWaves,
			ts.ActiveCivilians, ts.ActiveGpuPeds,
			ds.ActiveClusters, ds.DecayingClusters, ds.SuppressedClusters,
			ds.SuppressedPercent, ts.DirtyGeoSectors, ds.DirtySectorsRasterized,
			ds.TibDirtyOverflows, ds.DynamicFenceCount, ds.AuthoredFenceCount,
			UrbanDirector::CRC());
	}
	for (int index = 0; index < Buildings.Count(); index++) Dump_Object(Buildings[index], "BUILDING", shot);
	for (int index = 0; index < Terrains.Count(); index++) Dump_Object(Terrains[index], "TERRAIN", shot);
	for (int index = 0; index < Infantry.Count(); index++) Dump_Object(Infantry[index], "INFANTRY", shot);
	for (int index = 0; index < Units.Count(); index++) Dump_Object(Units[index], "UNIT", shot);
	for (int index = 0; index < Aircraft.Count(); index++) Dump_Object(Aircraft[index], "AIRCRAFT", shot);
	for (int index = 0; index < Anims.Count(); index++) Dump_Object(Anims[index], "ANIM", shot);
	_Events.clear();
}
