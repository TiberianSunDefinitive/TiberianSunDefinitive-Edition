// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

// Test only. [Benchmark] HoloShotSet=liveplay opens MAP EDITOR from the main menu, starts a battle there and drives it
// through the game's own mouse and keyboard input. LivePlaySeed=<n> beside it repeats a battle, and LivePlayLong=yes has a
// long one instead, with bases and three marks on the way.
#include "always.h"

#include "liveplay.h"
#include "liveplayground.h"
#include "liveplayobjects.h"
#include "liveplayview.h"
#include "mapsettings.h"

#include "_command.h"
#include "_keyboar.h"
#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_script.h"
#include "_tactica.h"
#include "_vanim.h"
#include "addon.h"
#include "ccfile.h"
#include "maplists.h"
#include "mapsession.h"
#include "shelllogic.h"
#include "aircraft.h"
#include "airctype.h"
#include "anim.h"
#include "badlandsflood.h"
#include "badlandsfloodruntime.h"
#include "bgfxbackend.h"
#include "blight.h"
#include "building.h"
#include "builtype.h"
#include "bullet.h"
#include "cell.h"
#include "cheats.h"
#include "command.h"
#include "conquer.h"
#include "crc.h"
#include "dbgprint.h"
#include "empulse.h"
#include "event.h"
#include "factory.h"
#include "gamedirs.h"
#include "globals.h"
#include "goptions.h"
#include "house.h"
#include "houstype.h"
#include "gpumesh.h"
#include "voxmeta.h"
#include "hud.h"
#include "infantry.h"
#include "infatype.h"
#include "ion.h"
#include "ionblast.h"
#include "keyboard.h"
#include "landbook.h"
#include "landbrush.h"
#include "landplan.h"
#include "light.h"
#include "mapfile.h"
#include "mapland.h"
#include "mapname.h"
#include "overlay.hh"
#include "maplive.h"
#include "mapobjects.h"
#include "maptext.h"
#include "observerview.h"
#include "observerzoom.h"
#include "particle.h"
#include "partsys.h"
#include "profile.h"
#include "queue.h"
#include "scenario.h"
#include "scoutorder.h"
#include "script.h"
#include "session.h"
#include "shellholo.h"
#include "shellsetup.h"
#include "startdelivery.h"
#include "super.h"
#include "tactical.h"
#include "tag.h"
#include "target.h"
#include "team.h"
#include "terrain.h"
#include "trigger.h"
#include "tube.h"
#include "unit.h"
#include "unittype.h"
#include "vanim.h"
#include "waypoint.h"
#include "wheel.h"

#include "objheaps.hh"
#include "ramp.hh"
#include "taction.hh"
#include "tevent.hh"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace LivePlay {
namespace {

constexpr int TICKS = 400, LONG_TICKS = 900;

// What a unit or a building is about at one moment, in numbers that can be read.
using Stand = std::array<int, 24>;

// An object's own checksum. One without an ID, such as a team, goes by its place in the list: -1 for the first, -2 for the
// second and so on.
struct Sum {
	char const * Heap;
	int Id;
	int Value;
};

// The battle at one moment, for the comparison with another run.
struct Moment {
	unsigned Value = 0;			// The simulation's own checksum and all the stands, in the order in which they are listed.
	unsigned Objects = 0;		// All the objects' own checksums.
	std::string Parts;
	std::vector<Sum> Sums;
	std::vector<Stand> Stands;
};

// What the weather and the light look like: cloud and rain of 1024, then the ambient light and its three tints.
using Sky = std::array<int, 6>;

// One player file as Windows reports it, for verifying that opening and running a mission touches nothing on disk.
struct PlayerFile {
	std::string Path;
	uint64_t Size = 0;
	uint64_t WriteTime = 0;
};


// What a step leaves for the ones after it. Objects are noted by ID, for a return makes them all anew.
struct Notes {
	int Failed = 0;
	int Battle = 0;
	bool Long = false;
	bool Mission = false;
	bool Logic = false;			// The scripting page instead, in a battle or in a mission.
	bool Ground = false;		// The Ground tab: tiles, height, cliffs, shores, roads, ramps, bridges, tunnels, area, Play + Same_Ground.
	bool Objects = false;		// Objects, Buildings, Features, Properties, Settings, New Map, unified Undo & live sync.
	Cell O_Spot, O_Unit2, O_Inf, O_Air, O_Bldg, O_Civ, O_Tree, O_TibA, O_TibB, O_WallA, O_WallB, O_Overlay, O_Smudge, O_Start, O_Extra;
	int O_NeutralSeat = -1;
	int O_SpecialSeat = -1;
	int O_BaseBefore = 0;
	int O_TerrainBefore = 0;
	int O_SmudgeBefore = 0;
	int O_BldgBefore = 0;
	int O_AirBefore = 0;
	bool O_SawAircraft = false;
	bool O_AirAligned = true;
	bool O_VehAfterAir = false;
	bool O_AirStillShot = false;
	bool O_AirLastShot = false;
	bool O_PadReady = false;
	int O_StartIdx = 1;
	double O_PrevFrameMs = 0.0;
	double O_MaxTabMs = 0.0;
	double O_MaxVehMs = 0.0;
	double O_MaxStrMs = 0.0;
	double O_MaxCivMs = 0.0;
	double O_MaxFeatMs = 0.0;
	char const * O_MaxTabSec = "";
	int O_MaxTabStep = -1;
	int O_StillSkip = 0;
	int O_ArtWaits = 0;
	int O_SearchBefore = 0;
	int O_SearchFacing = 0;
	int O_SearchCamX = 0;
	int O_SearchCamY = 0;
	std::string O_SearchMapBefore;
	Cell O_SearchCell = CELL_NONE;
	Cell O_ListCell = CELL_NONE;
	int O_ListUnitsBefore = 0;
	std::string O_UndoBefore;
	std::string O_UndoAfter;
	int O_OrderUnit = 0;
	Cell G_TileA, G_TileB, G_WaterA, G_WaterB, G_CancelA, G_CancelB;
	int G_OrigTile = 0;
	Cell G_HeightA, G_HeightB, G_LowerA, G_LowerB, G_FlatRef, G_CliffRefuse;
	Cell G_CliffA, G_CliffB, G_CliffC, G_CliffD, G_CliffMid;
	Cell G_OpenCliffA, G_OpenCliffB, G_OpenJoinEnd, G_OpenJoinTo;
	Cell G_ShoreA, G_ShoreB, G_ShoreC, G_ShoreD, G_ShoreMid;
	Cell G_WaterCliffA, G_WaterCliffB;
	int G_CliffChoiceId = 0;
	int G_WaterCliffKind = int(GroundKind::CLIFFS);
	int G_WaterCliffSlot = 0;
	int G_WaterCliffChoiceId = -1;
	bool G_WaterCliffClosed = false;
	bool G_WaterCliffFlip = false;
	Cell G_RoadA, G_RoadB;
	Cell G_RampAt, G_RampLow, G_RampHigh;
	Cell G_BridgeA, G_BridgeB, G_BridgeStart, G_BridgeEnd;
	int G_BridgeChoice = 8;
	Cell G_MouthA, G_MouthB, G_MouthAClick, G_MouthBClick;
	Cell G_AreaA, G_AreaB, G_AreaPaste;
	int G_AreaBaseH = 0;
	int G_WaypointsBefore = 0, G_CellTagsBefore = 0, G_TreesBefore = 0;
	std::string G_Before, G_After;
	int G_Tank = 0;
	int G_LegStart = 0;
	bool G_CrossedMid = false;
	std::vector<int> G_RampOld;			// Tile types around the ramp before it is placed.
	std::vector<Cell> G_RampCells;		// Sloped cells the placed ramp brought.
	bool G_OnRamp = false;				// The tank has stood on one of them on this leg.
	Cell G_LastAt;
	Cell G_EdgeUnit;
	int G_ResizeUnits = 0;
	int G_OptBefore = 0;
	Point2D G_Hover;
	std::string Made;			// The trigger it made.
	std::string PickScript;		// The script made to check map picking.
	std::string PickBefore;		// Map bytes right before a map pick, for verifying one-step undo.
	int PickWaypoints = 0;
	int PickLine = -1;
	Cell PickCell = CELL_NONE;
	int NonFactionSide = -1;
	AddonType BeforeAddon = ADDON_BASE_GAME;
	bool BeforeFirestorm = false;
	std::vector<PlayerFile> FilesBefore;
	int Next = 1;				// How many steps to go on after this one: 0 runs it once more, and less goes back.
	int Frame = 0;
	int Units = 0;
	int Soldiers = 0;
	int Own = 0;
	int Rival = -1;
	int Placed = 0;
	int Copied = 0;
	int Strength = 0;
	int Mark = 0;
	int Orders = 0;
	int Hunter = 0;
	int Prey = 0;
	void const * Ghost = nullptr;
	int Leg = 0;
	int Idle = 0;
	int Scouts = 0;
	int Span = TICKS;			// How many ticks are run through several times,
	int From = 0;				// and where they begin.
	int Round = -1;				// The run through them under way, the first of them being 0.
	int Compared = 0;			// How far this one has come.
	int Differs = -1;			// The first tick at which the battle was another one,
	int Strays = -1;			// and the first at which an object was.
	std::vector<Moment> Run;	// The first run, tick by tick.
	Moment Start;
	Moment Marked;
	unsigned Regions = 0;
	int Turning = 0;
	int Depots = 0;
	int Signs = 0;
	int Pillars = 0;
	std::vector<short> Lamps;
	std::string Said;
	LivePlay::Sky Sky = {};
	ULONGLONG Clock = 0;
	float Zoom = 0;
	Cell Spot;
	Coord At;
	Point2D View;
	std::vector<int> Staged;
	std::vector<int> Group;
	std::vector<int> Flight;
	int Port = 0;
	std::vector<Coord> Places;
	SpecialDialogType Dialog = SDLG_NONE;
	char const * DialogStill = nullptr;
	int DialogCalls = 0;
	int DialogPhase = 0;
	bool DialogSeen = false;
	bool DialogTimedOut = false;
	bool Leaving = false;
	char const * CurSection = "";
	int CurStep = 0;
	int CurScriptSize = 0;
	void const * CurScriptPtr = nullptr;
	std::string SavedMap;
	std::string PlacedType;
	int Card = 0;
	int RestartUnits = 0;
	int RestartSoldiers = 0;
	int RestartCredits = 0;
	int RestartTriggers = 0;
	unsigned RestartRand = 0;
	unsigned RestartSum = 0;
	int LocalVar = -1;
	int RefuseFrame = 0;
	Moment RefuseMoment;
};

Notes S;


void Check(bool ok, char const * what)
{
	DebugString("LivePlay test: %s %s frame=%d units=%d infantry=%d\n", ok ? "PASS" : "FAIL", what, int(Frame),
		Units.Count(), Infantry.Count());
	if (!ok) ++S.Failed;
}


// Later steps cannot go on without this one.
void Need(bool ok, char const * what)
{
	Check(ok, what);
	if (ok) return;
	Backend_Wait_Screenshots(5000);
	ExitProcess(5);
}


void Still(char const * name)
{
	S.O_StillSkip = 2;
	auto const path = std::string(Holo_Shot_Folder()) + "\\" + name + ".png";
	Backend_Request_Screenshot_Report(path.c_str(), name);
}


void Press(int key)
{
	Keyboard->Put(static_cast<unsigned short>(key));
	Keyboard->Put(static_cast<unsigned short>(key | KN_RLSE_BIT));
}


// What the window procedure does with a mouse message once its position is one of the frame (winstub.cpp).
void Mouse(UINT message, Point2D const & at)
{
	WPARAM keys = 0;
	LPARAM where = MAKELPARAM(at.X, at.Y);
	Map.Message_Handler(MainWindow, message, keys, where);
	Keyboard->Message_Handler(MainWindow, message, keys, where);
}


void Click(Point2D const & at)
{
	Mouse(WM_LBUTTONDOWN, at);
	Mouse(WM_LBUTTONUP, at);
}


// Clicks a button of the bar, or a tool, a tab, a side or a card of the sidebar.
void Push(Action id, int slot = 0)
{
	if (Bar::Of(id).W > 0) {
		Box const button = Bar_Bounds(id);
		Click(Point2D(button.X + button.W / 2, button.Y + button.H / 2));
		return;
	}
	Rect const place = Hud_Palette_Rect({id, slot});
	if (!place.Is_Valid()) Need(false, "the sidebar shows what is to be clicked");
	Click(Point2D(place.X + place.Width / 2, place.Y + place.Height / 2));
}


void Right_Click(Point2D const & at)
{
	Mouse(WM_RBUTTONDOWN, at);
	Mouse(WM_RBUTTONUP, at);
}


// Gives the selected units an order the way the player's click scheme has it.
void Order(Point2D const & at)
{
	if (Options.ClickScheme == OptionsClass::CLICK_SCHEME_MODERN) Right_Click(at);
	else Click(at);
}


// The middle of the minimap.
Point2D Minimap()
{
	Rect const & view = Tactical_Screen_Rect();
	return Point2D((Options.IsSidebarOnRight ? view.X + view.Width : 0) + Map.RadX + Map.RadWidth / 2, Map.RadY + Map.RadHeight / 2);
}


Point2D Screen_Of(Coord const & at)
{
	Point2D pixel;
	TacticalMap->Coord_To_Pixel(at, pixel);
	return Observer_Zoom_View_To_Screen(pixel + TacticalRect.Top_Left());
}


Point2D Screen_Of(Cell const & cell)
{
	return Screen_Of(Map[cell].Cell_Coord());
}


Cell Near(int x, int y)
{
	return Cell(S.Spot.X + x, S.Spot.Y + y);
}


// Brings the place to the middle of the battlefield. A hidden test has no pointer there, and needs none: its clicks
// carry their own places.
void Look(Coord const & at)
{
	Rect const & view = Tactical_Screen_Rect();
	Point2D const middle(view.X + view.Width / 2, view.Y + view.Height / 2);
	Point2D const goal = TacticalMap->Coord_To_Pixel_Absolute(at);
	Camera_Zoom_Restore(goal, Camera_Zoom_Target());
	Point2D const shown = Observer_Zoom_Screen_To_View(middle) - TacticalRect.Top_Left()
		+ Point2D(TacticalMap->TacPixelX, TacticalMap->TacPixelY);
	Camera_Zoom_Restore(goal + goal - shown, Camera_Zoom_Target());
}


FootClass * Find(int id)
{
	for (int i = 0; i < Feet.Count(); ++i) if (Feet[i]->Fetch_ID() == id) return Feet[i];
	return nullptr;
}


UnitClass * Unit_At_Cell(Cell const & cell)
{
	for (int i = Units.Count() - 1; i >= 0; --i) {
		UnitClass * const u = Units[i];
		if (u && u->IsActive && !u->IsInLimbo && u->PositionCoord.As_Cell() == cell) return u;
	}
	return nullptr;
}


int Try_Card_Of(char const * name)
{
	for (int place = 0; Hud_Palette_Rect({Action::CARD, place}).Is_Valid(); ++place) {
		TechnoTypeClass const * const type = Palette_Type(place);
		if (type && stricmp(type->Name(), name) == 0) return place;
	}
	return -1;
}


// The card of a type on the page shown.
int Card_Of(char const * name)
{
	int const found = Try_Card_Of(name);
	if (found >= 0) return found;
	Need(false, "the card is on the page");
	return 0;
}


int First_Vehicle_Card()
{
	for (int place = 0; Hud_Palette_Rect({Action::CARD, place}).Is_Valid(); ++place) {
		auto const * const type = dynamic_cast<UnitTypeClass const *>(Palette_Type(place));
		if (type && !type->IsSmallVisceroid && !type->IsLargeVisceroid
			&& (type->Speed == SPEED_TRACK || type->Speed == SPEED_WHEEL)) return place;
	}
	return 0;
}


unsigned Peek_Random()
{
	Random2Class copy = Scen->RandomNumber;
	unsigned value = 2166136261u;
	for (int part : {copy(), Scen->RandomNumber.Index_1(), Scen->RandomNumber.Index_2()}) {
		value = (value ^ unsigned(part)) * 16777619u;
	}
	return value;
}


unsigned Unit_Random_Sum()
{
	unsigned value = Peek_Random();
	for (int i = 0; i < Feet.Count(); ++i) {
		FootClass const & unit = *Feet[i];
		for (int part : {int(unit.RTTI), int(unit.House->HeapID), unit.Strength, int(unit.PositionCoord.X),
			int(unit.PositionCoord.Y), int(unit.PositionCoord.Z), int(unit.PrimaryFacing.Current().As_Dir256()), int(unit.IsInLimbo)}) {
			value = (value ^ unsigned(part)) * 16777619u;
		}
	}
	return value;
}


/// <summary>Remembers the tiles around the ramp's place, or finds the sloped cells the new ramp brought.</summary>
constexpr int RAMP_REACH = 6;

void Note_Ramp_Cells(bool placed)
{
	if (!placed) S.G_RampOld.clear();
	S.G_RampCells.clear();
	std::size_t index = 0;
	for (int y = S.G_RampAt.Y - RAMP_REACH; y <= S.G_RampAt.Y + RAMP_REACH; ++y) {
		for (int x = S.G_RampAt.X - RAMP_REACH; x <= S.G_RampAt.X + RAMP_REACH; ++x, ++index) {
			CellClass const & cell = Map[Cell(x, y)];
			if (!placed) {
				S.G_RampOld.push_back(int(cell.ITType));
			} else if (index < S.G_RampOld.size() && S.G_RampOld[index] != int(cell.ITType) && cell.Ramp != RAMP_NONE) {
				S.G_RampCells.push_back(Cell(x, y));
			}
		}
	}
}


/// <summary>Follows the tank cell by cell and notes whether it stands on the new ramp.</summary>
void Trace_Ramp_Leg(Cell const & at)
{
	if (std::find(S.G_RampCells.begin(), S.G_RampCells.end(), at) != S.G_RampCells.end()) S.G_OnRamp = true;
	if (at == S.G_LastAt) return;
	S.G_LastAt = at;
	DebugString("LivePlay ground: tank at (%d,%d) h=%d slope=%d newramp=%d tick=%d\n", at.X, at.Y, int(Map[at].Height),
		int(Map[at].Ramp), int(S.G_OnRamp), int(Frame - S.G_LegStart));
}


bool Has_Unit_At(Coord const & at, char const * type_name, HouseClass const * house)
{
	for (int i = 0; i < Units.Count(); ++i) {
		UnitClass const & unit = *Units[i];
		if (!unit.IsActive || unit.IsInLimbo) continue;
		if (unit.House == house && unit.PositionCoord == at && stricmp(unit.TClass->Name(), type_name) == 0) return true;
	}
	return false;
}


std::string Free_Hex_Id(MapText::Document const & doc, unsigned & next_id)
{
	char buf[16];
	for (;;) {
		std::snprintf(buf, sizeof(buf), "%08X", next_id++);
		if (!doc.Get("Triggers", buf) && !doc.Get("Tags", buf) && !doc.Get("Events", buf) && !doc.Get("Actions", buf)) return buf;
	}
}


bool Open(Cell const & cell)
{
	return Map.In_Radar(cell) && Map.In_Local_Radar(cell) && !Map[cell].IsUnderBridge && Map[cell].Ramp == RAMP_NONE
		&& !Map[cell].Cell_Techno() && !Map[cell].Cell_Building() && !Map[cell].Cell_Solid_Terrain()
		&& Map[cell].Is_Clear_To_Move(SPEED_TRACK, false, false);
}


// Level open ground for the whole staging, as near to the cell as there is any that the view shows clear of the bar.
Cell Staging(Cell const & from)
{
	for (int ring = 3; ring < 40; ++ring) {
		for (int y = -ring; y <= ring; ++y) {
			for (int x = -ring; x <= ring; ++x) {
				if (std::max(std::abs(x), std::abs(y)) != ring) continue;
				Cell const at(from.X + x, from.Y + y);
				bool open = true;
				for (int j = -4; j <= 4 && open; ++j) {
					for (int i = -4; i <= 4 && open; ++i) {
						Cell const cell(at.X + i, at.Y + j);
						open = Open(cell) && Map[cell].Height == Map[at].Height;
					}
				}
				if (!open) continue;
				Look(Map[at].Cell_Coord());
				Box const bar = Bar_Bounds(true);
				if (Screen_Of(Cell(at.X - 4, at.Y - 4)).Y > bar.Y + bar.H) return at;
			}
		}
	}
	return CELL_NONE;
}


// The bar stands in the middle at the top of the battlefield, whatever the battle does.
bool Bar_In_Place()
{
	Rect const & view = Tactical_Screen_Rect();
	Box const bar = Bar_Bounds(false);
	return bar.X >= view.X && bar.X + bar.W <= view.X + view.Width && std::abs(2 * bar.X + bar.W - 2 * view.X - view.Width) <= 2
		&& bar.Y >= view.Y && bar.Y < view.Y + view.Height / 20;
}


// Does the sidebar show the editor's tools, or the game's own lists?
bool Sidebar_Is_Editors()
{
	return Palette_Shown() && Hud_Palette_Rect({Action::MOVE}).Is_Valid() && Hud_Palette_Rect({Action::CARD, 0}).Is_Valid();
}


std::vector<Stand> Stands()
{
	std::vector<Stand> stands;
	stands.reserve(Technos.Count());
	for (int i = 0; i < Technos.Count(); ++i) {
		TechnoClass const & unit = *Technos[i];
		Stand stand{unit.Fetch_ID(), int(unit.House->HeapID), int(unit.Strength), int(unit.Ammo), int(unit.Get_Mission()),
			int(unit.MissionQueue), int(unit.Status), TargetClass(unit.TarCom).Encode(), int(unit.PositionCoord.X),
			int(unit.PositionCoord.Y), int(unit.PositionCoord.Z), int(unit.PrimaryFacing.Current().As_Dir256()),
			int(unit.SecondaryFacing.Current().As_Dir256()), int(unit.IsInLimbo)};
		if (unit.Is_Foot()) {
			FootClass const & foot = static_cast<FootClass const &>(unit);
			int path[2] = {};
			for (int at = 0; at < 16; ++at) path[at / 8] = path[at / 8] * 16 + (int(foot.Path[at]) & 15);
			int const more[] = {TargetClass(foot.NavCom).Encode(), int(foot.HeadToCoord.X), int(foot.HeadToCoord.Y), foot.PathDelay.Value(),
				foot.BlockagePathDelay.Value(), path[0], path[1], int(foot.GuardOrigin.X), int(foot.GuardOrigin.Y), int(foot.IsOnBridge)};
			std::copy(std::begin(more), std::end(more), stand.end() - std::size(more));
		}
		stands.push_back(stand);
	}
	return stands;
}


void Mix(unsigned & value, int part)
{
	value = (value ^ unsigned(part)) * 16777619u;
}


Moment Now()
{
	Moment now;
	now.Stands = Stands();

	// A building takes the light of its cell in every tick, and after a load. At other times it may still have the light
	// of a moment ago, and that is in its sum.
	for (int i = 0; i < Buildings.Count(); ++i) if (!Buildings[i]->IsInLimbo) Buildings[i]->Update_Anim_Appearance();

	// The checksums a network game compares, which leave out what may differ from one player to the next, such as the
	// selection. Something that is only drawn has no ID of its own.
	auto const type = std::exchange(Session.Type, GAME_INTERNET);
	auto const add = [&now](char const * heap, auto const & objects) {
		for (int i = 0; i < objects.Count(); ++i) {
			int const id = objects[i]->Fetch_ID();
			if (id == -2) continue;
			CRCEngine crc;
			objects[i]->Compute_CRC(crc);
			now.Sums.push_back({heap, id == -1 ? -1 - i : id, crc()});
			Mix(now.Objects, now.Sums.back().Id);
			Mix(now.Objects, now.Sums.back().Value);
		}
	};
#define ADD_HEAP(HEAP) add(#HEAP, HEAP);
	OBJECT_HEAP_LIST_INSTANCES(ADD_HEAP)
#undef ADD_HEAP
	Session.Type = type;

	// The game's own checksum follows the Tiberium in a network game only, and the wet and the snow on the ground never.
	unsigned tiberium = 0;
	Map.Reset_Iterator();
	while (CellClass const * const cell = Map.Iterate()) {
		TiberiumType const kind = cell->Tiberium_Type_Here();
		if (kind == TIBERIUM_NONE) continue;
		for (int part : {cell->CellID.X * 1024 + cell->CellID.Y, int(kind), int(cell->OverlayData)}) Mix(tiberium, part);
	}
	now.Value = Queue_Game_CRC_Snapshot();
	for (int part : {int(tiberium), IonStormClass::Sim_Wetness(), IonStormClass::Sim_Snow_Cover()}) Mix(now.Value, part);
	for (Stand const & stand : now.Stands) for (int part : stand) Mix(now.Value, part);

	char parts[400];
	Queue_Game_CRC_Parts(parts, sizeof(parts));
	size_t const used = strlen(parts);
	snprintf(parts + used, sizeof(parts) - used, " tiberium=%08x wet=%d snow=%d objects=%08x", tiberium,
		IonStormClass::Sim_Wetness(), IonStormClass::Sim_Snow_Cover(), now.Objects);
	now.Parts = parts;
	return now;
}


Sky Shown_Sky()
{
	return {int(std::lround(IonStormClass::Render_Cloud_Cover() * 1024)), IonStormClass::Weather_Precip_Level(),
		int(Scen->CurrentAmbientLight), int(Scen->RedTint), int(Scen->GreenTint), int(Scen->BlueTint)};
}


// Is it the weather noted before, give or take what a few ticks change?
bool Same_Sky(char const * when)
{
	Sky const now = Shown_Sky();
	int apart = 0;
	for (int i = 0; i < int(now.size()); ++i) apart = std::max(apart, i < 2 ? std::abs(now[i] - S.Sky[i]) / 16 : std::abs(now[i] - S.Sky[i]));
	DebugString("LivePlay test: sky %s: cloud=%d rain=%d light=%d tint=%d/%d/%d, before cloud=%d rain=%d light=%d tint=%d/%d/%d\n", when,
		now[0], now[1], now[2], now[3], now[4], now[5], S.Sky[0], S.Sky[1], S.Sky[2], S.Sky[3], S.Sky[4], S.Sky[5]);
	return apart <= 1;
}


// What the route search goes by: what the cells let through, the zones, the regions, whose numbers and order decide between
// equal routes, and the leaps from cliffs.
unsigned Regions()
{
	unsigned value = 2166136261u;
	Map.Reset_Iterator();
	while (CellClass const * const cell = Map.Iterate()) Mix(value, cell->Passability);
	for (int i = 0; i < Map.CellZoneCount; ++i) {
		Mix(value, Map.CellZones[i].ZoneID);
		Mix(value, Map.CellZones[i].Passability);
	}
	for (int level = 0; level < SUBZONE_COUNT; ++level) {
		Mix(value, Map.SubzoneTrackingEntryCount[level]);
		for (int i = 0; i < Map.CellZoneCount; ++i) Mix(value, Map.CellSubzones[i].SubzoneID[level]);
		for (int i = 0; i < Map.SubzoneTracking[level].Count(); ++i) {
			SubzoneTrackingStruct const & region = Map.SubzoneTracking[level][i];
			for (int j = 0; j < region.Connections.Count(); ++j) Mix(value, region.Connections[j].SubzoneID);
		}
	}
	Mix(value, Map.Cliff_Leap_Link_Count());
	return value;
}


// How much light lamps and glowing plants give each cell. Shots at night are aimed by it.
std::vector<short> Lamps()
{
	std::vector<short> lamps;
	Map.Reset_Iterator();
	while (CellClass const * const cell = Map.Iterate()) lamps.push_back(cell->Ambient);
	return lamps;
}


bool Same_Lamps()
{
	std::vector<short> const now = Lamps();
	int lit = 0, before = 0, apart = 0, others = now.size() != S.Lamps.size();
	for (size_t i = 0; i < std::min(now.size(), S.Lamps.size()); ++i) {
		lit += now[i] != 0;
		before += S.Lamps[i] != 0;
		others += now[i] != S.Lamps[i];
		apart = std::max(apart, std::abs(now[i] - S.Lamps[i]));
	}
	DebugString("LivePlay test: %d cells lit by lamps, %d before, %d of them otherwise, by %d at most, night %d of 1024\n", lit, before,
		others, apart, IonStormClass::Render_Night_Level());
	return !others;
}


char const * Name_Of(int id)
{
	for (int i = 0; i < Technos.Count(); ++i) if (Technos[i]->Fetch_ID() == id) return Technos[i]->TClass->Name();
	return "";
}


void Log_Stand(char const * run, Moment const & moment, int id)
{
	for (Stand const & s : moment.Stands) {
		if (s[0] != id) continue;
		DebugString("LivePlay test:     %s house=%d hp=%d ammo=%d mission=%d,%d status=%d target=%x at=%d,%d,%d facing=%d,%d limbo=%d goal=%x head=%d,%d delay=%d,%d path=%08x%08x origin=%d,%d bridge=%d\n",
			run, s[1], s[2], s[3], s[4], s[5], s[6], s[7], s[8], s[9], s[10], s[11], s[12], s[13], s[14], s[15], s[16], s[17],
			s[18], s[19], s[20], s[21], s[22], s[23]);
	}
}


// What is not the same in two runs at the same moment.
void Log_Differences(char const * when, Moment const & first, Moment const & now)
{
	DebugString("LivePlay test: %s DIFFERS\nLivePlay test:   first %s\nLivePlay test:   now   %s\n", when, first.Parts.c_str(), now.Parts.c_str());
	std::map<std::pair<std::string_view, int>, int> others;
	for (Sum const & sum : first.Sums) others[{sum.Heap, sum.Id}] = sum.Value;
	int count = 0;
	std::set<int> told;
	auto const tell = [&](char const * how, std::string_view heap, int id) {
		told.insert(id);
		if (++count > 12) return;
		DebugString("LivePlay test:   %s in %s: id=%d %s\n", how, std::string(heap).c_str(), id, Name_Of(id));
		Log_Stand("first", first, id);
		Log_Stand("now  ", now, id);
	};
	for (Sum const & sum : now.Sums) {
		auto const it = others.find({sum.Heap, sum.Id});
		if (it == others.end()) {
			tell("new", sum.Heap, sum.Id);
			continue;
		}
		if (it->second != sum.Value) tell("changed", sum.Heap, sum.Id);
		others.erase(it);
	}
	for (auto const & [object, value] : others) tell("gone", object.first, object.second);

	// Targets, routes and facings are in no object's checksum.
	std::map<int, Stand const *> stands;
	for (Stand const & stand : first.Stands) stands[stand[0]] = &stand;
	for (Stand const & stand : now.Stands) {
		auto const it = stands.find(stand[0]);
		if (it != stands.end() && *it->second != stand && !told.contains(stand[0])) tell("another stand", "Technos", stand[0]);
	}
	DebugString("LivePlay test:   %d of %d objects\n", count, int(now.Sums.size()));
	for (size_t i = 0; i < std::min(first.Stands.size(), now.Stands.size()); ++i) {
		int const was = first.Stands[i][0], is = now.Stands[i][0];
		if (was == is) continue;
		DebugString("LivePlay test:   the lists part at place %d: first id=%d %s, now id=%d %s\n", int(i), was, Name_Of(was), is, Name_Of(is));
		break;
	}
}


// Is the battle what it was then?
bool Same(Moment const & first, char const * when)
{
	Moment const now = Now();
	if (now.Value == first.Value && now.Objects == first.Objects) return true;
	Log_Differences(when, first, now);
	return false;
}


void Compare(int tick)
{
	if (S.Round > 0 && tick >= int(S.Run.size())) return;
	S.Compared = tick;
	Moment now = Now();
	if (tick % 100 == 0) DebugString("LivePlay test: tick %d round %d sum %08x %s\n", tick, S.Round, now.Value, now.Parts.c_str());
	if (S.Round == 0) {
		S.Run.resize(tick + 1);
		S.Run[tick] = std::move(now);
		return;
	}
	Moment const & first = S.Run[tick];
	if (S.Differs < 0 && now.Value != first.Value) {
		S.Differs = tick;
		Log_Differences("the battle", first, now);
	}
	if (S.Strays < 0 && now.Objects != first.Objects) {
		S.Strays = tick;
		if (S.Differs != tick) Log_Differences("an object", first, now);
	}
}


void First_Round()
{
	S.Run.clear();
	S.Round = S.Compared = 0;
	S.From = Frame;
}


void Begin_Round()
{
	if (S.Round < 0) {
		First_Round();
	} else {
		if (S.Round > 0) Check(S.Compared >= int(S.Run.size()) - 2, "the round before ran to its end");
		++S.Round;
		S.Compared = 0;
		S.From = Frame;
	}
	Push(Action::PLAY);
}


// Have all runs from the same moment been the same? A new comparison starts afterwards.
void Judge_Rounds(int rounds, char const * what)
{
	int const ran = int(S.Run.size()) - 1;
	DebugString("LivePlay test: %d ticks compared of %d, first difference of the battle at tick %d, of an object at tick %d\n",
		S.Compared, ran, S.Differs, S.Strays);
	Check(S.Round == rounds - 1 && S.Differs < 0 && ran > 0 && S.Compared >= ran - 1, what);
	Check(S.Strays < 0, "down to every object's own checksum");
	S.Round = S.Differs = S.Strays = -1;
}


// How many vehicles are turning on the spot?
int Turning()
{
	int count = 0;
	for (int i = 0; i < Units.Count(); ++i) {
		auto const * const car = dynamic_cast<WheeledLocomotionClass const *>(Units[i]->Locomotion.GetInterfacePtr());
		count += car && car->Is_Turning();
	}
	return count;
}


// How many kinds of animation are neon signs, video screens or weather forecasts?
int Signs()
{
	int count = 0;
	for (int i = 0; i < AnimTypes.Count(); ++i) {
		count += AnimTypes[i]->IsNeonFlicker + AnimTypes[i]->IsScreenNoise + AnimTypes[i]->IsWeatherForecast;
	}
	return count;
}


// And how many kinds of terrain are pillars of an elevated railway?
int Pillars()
{
	int count = 0;
	for (int i = 0; i < TerrainTypes.Count(); ++i) count += TerrainTypes[i]->IsRailPillar;
	return count;
}


// Sets a mark while the battle runs. The next steps wait for it, go back to it, and run on from there once more.
void Set_Mark()
{
	Unselect_All();
	S.Said = Explain(Action::RETURN).Body;
	S.From = Frame;
	Press(KN_M | KN_CTRL_BIT);
}


void Await_Mark()
{
	bool const marked = Explain(Action::RETURN).Body != S.Said;
	S.Next = marked || Editing() || Frame >= S.From + 30;
	if (!S.Next) return;
	Need(marked && Can(Action::RETURN) && !Editing(), "a mark is set on the way, and the battle does not stop for it");
	S.Mark = Frame;
	S.Marked = Now();
	S.Regions = Regions();
	S.Turning = Turning();
	S.Depots = UnitRepairFacilities.Count();
	S.Signs = Signs();
	S.Pillars = Pillars();
	S.Lamps = Lamps();
	DebugString("LivePlay test: at the mark %d vehicles turn on the spot, %d repair depots are listed, and there are %d kinds of sign and %d of pillar\n",
		S.Turning, S.Depots, S.Signs, S.Pillars);
	First_Round();
}


// Has somebody won, so that the battle cannot go on from here?
bool Decided()
{
	return Editing() && !Can(Action::PLAY);
}


void Leave_Mark()
{
	Need(Editing() && (Frame >= S.Mark + S.Span / 2 || Decided()), "on from the mark on the way");
	Press(KN_B | KN_CTRL_BIT);
}


// Does every animation on a building know whose it is?
bool Anims_Are_Owned()
{
	for (int i = 0; i < Buildings.Count(); ++i) {
		for (AnimClass const * const anim : Buildings[i]->Anims) {
			if (anim && (!anim->IsBuildingAnim || anim->BuildingOwner != Buildings[i])) return false;
		}
	}
	return true;
}


void Back_At_Mark()
{
	Check(Frame == S.Mark && Same(S.Marked, "back at the mark"), "back at the mark on the way");
	Check(Regions() == S.Regions, "with the same zones and regions for the route search");
	Check(Turning() == S.Turning, "with the vehicles that were turning on the spot");
	Check(UnitRepairFacilities.Count() == S.Depots, "with the repair depots the computers look for");
	Check(S.Signs > 0 && Signs() == S.Signs && S.Pillars > 0 && Pillars() == S.Pillars, "with the signs and pillars known as such");
	Check(Same_Lamps(), "with the light of every lamp");
	Check(Anims_Are_Owned(), "and every building with its own animations");
	Begin_Round();
}


void Judge_Mark()
{
	Judge_Rounds(2, "a repeat from the mark on the way runs the same way");
}


void Log_Unit(char const * what, FootClass const & unit)
{
	Point2D const at = Screen_Of(unit.PositionCoord);
	Cell const cell = unit.PositionCoord.As_Cell();
	int listed = 0;
	for (Tactical::Selectable const & entry : Tactical::SelectableObjects) listed += entry.Object == &unit;
	DebugString("LivePlay test: %s: %s id=%d cell=%d,%d coord=%d,%d,%d screen=%d,%d camera=%d,%d view=%dx%d zoom=%.2f listed=%d of %d selected=%d visual=%d inside=%d\n",
		what, unit.TClass->Name(), unit.Fetch_ID(), cell.X, cell.Y, int(unit.PositionCoord.X), int(unit.PositionCoord.Y),
		int(unit.PositionCoord.Z), at.X, at.Y, TacticalMap->TacPixelX, TacticalMap->TacPixelY, TacticalRect.Width, TacticalRect.Height,
		Camera_Zoom_Target(), listed, int(Tactical::SelectableObjects.size()), CurrentObject.Count(), int(unit.Visual_Character()),
		int(Map.In_Local_Radar(cell)));
}


// How many units still name the object that is gone?
int Haunted()
{
	int count = 0;
	for (int i = 0; i < Feet.Count(); ++i) {
		FootClass const & unit = *Feet[i];
		for (void const * named : {static_cast<void const *>(unit.TarCom), static_cast<void const *>(unit.NavCom),
			static_cast<void const *>(unit.ArchiveTarget), static_cast<void const *>(unit.SuspendedTarCom)}) count += named == S.Ghost;
	}
	return count;
}


bool Tracked_On_Minimap()
{
	int seen = 0;
	for (int i = 0; i < Units.Count(); ++i) seen += Units[i]->IsRadarTracked;
	return seen > 0;
}


double Now_Ms()
{
	static LARGE_INTEGER freq = [] {
		LARGE_INTEGER f{};
		QueryPerformanceFrequency(&f);
		return f;
	}();
	LARGE_INTEGER now{};
	QueryPerformanceCounter(&now);
	return freq.QuadPart > 0 ? double(now.QuadPart) * 1000.0 / double(freq.QuadPart) : 0.0;
}


void Log_Rate(int frames)
{
	int const ms = std::max(1, int(ULONGLONG(Now_Ms()) - S.Clock));
	DebugString("LivePlay test: %d drawn frames per second while held\n", 1000 * frames / ms);
}


// A dialog has a loop of its own, so a timer takes the still and closes it with Escape.
void CALLBACK Dialog_Timer(HWND, UINT, UINT_PTR id, DWORD)
{
	S.DialogSeen = SpecialDialog == S.Dialog;
	if (++S.DialogCalls == 1) {
		Still(S.DialogStill);
		return;
	}
	KillTimer(nullptr, id);
	PostMessage(MainWindow, WM_KEYDOWN, VK_ESCAPE, 1);
	PostMessage(MainWindow, WM_KEYUP, VK_ESCAPE, 0xC0000001);
}


void Expect_Dialog(SpecialDialogType dialog, char const * still)
{
	S.Dialog = dialog;
	S.DialogStill = still;
	S.DialogCalls = 0;
	S.DialogSeen = false;
	SetTimer(nullptr, 0, 700, Dialog_Timer);
}


struct Step {
	int Wait;		// Calls to let pass first: drawn frames while time is held, ticks while it runs.
	void (*Run)();
	char const * Section = nullptr;	// Non-null marks the entry step of an independent section.
};


void Reset_Known_State()
{
	Ground::Set_Test_Pointer(nullptr);
	Ground::Cancel_Drag();
	Objects::Cancel_Drag();
	if (Objects::Is_Base_Plan_Mode()) Objects::Toggle_Base_Plan_Mode();
	if (Using_Tool()) Drop_Tool();
	Clear_Search(false);
	Unselect_All();
	S.Idle = 0;
}


void Skip_To_Section(char const * target_section, char const * reason)
{
	Step const * const steps = static_cast<Step const *>(S.CurScriptPtr);
	int dest = S.CurScriptSize;
	if (steps != nullptr) {
		for (int j = S.CurStep + 1; j < S.CurScriptSize; ++j) {
			if (steps[j].Section == nullptr) continue;
			if (target_section == nullptr || std::strcmp(steps[j].Section, target_section) == 0) {
				dest = j;
				break;
			}
		}
	}
	char const * const next_name = (steps != nullptr && dest < S.CurScriptSize && steps[dest].Section)
		? steps[dest].Section : "<end>";
	DebugString("LivePlay test: skipping remainder of section '%s' (%s) -> '%s'\n",
		S.CurSection ? S.CurSection : "", reason ? reason : "", next_name);
	Reset_Known_State();
	S.Next = std::max(1, dest - S.CurStep);
}


bool Section_Need(bool ok, char const * what)
{
	Check(ok, what);
	if (ok) return true;
	Skip_To_Section(nullptr, what);
	return false;
}


// Bounded wait for S.Next = 0 polling steps; logs the step's own name when it runs out.
bool Wait_Or_Timeout(int limit, char const * step_name)
{
	if (++S.Idle < limit) {
		S.Next = 0;
		return true;
	}
	S.Idle = 0;
	DebugString("LivePlay test: FAIL wait timed out: %s (polls=%d frame=%d editing=%d restart=%d dialog=%d)\n",
		step_name, limit, int(Frame), int(Editing()), int(Is_Restart_Due()), int(SpecialDialog));
	++S.Failed;
	return false;
}


bool Try_Push(Action id, int slot = 0, char const * what = "sidebar control is visible")
{
	if (Bar::Of(id).W > 0) {
		Box const button = Bar_Bounds(id);
		Click(Point2D(button.X + button.W / 2, button.Y + button.H / 2));
		return true;
	}
	Rect const place = Hud_Palette_Rect({id, slot});
	if (!place.Is_Valid()) return Section_Need(false, what);
	Click(Point2D(place.X + place.Width / 2, place.Y + place.Height / 2));
	return true;
}


bool Try_Click_Bar_Option(BarAction action, int value = 0, char const * what = "editor bottom bar shows option button")
{
	Box const b = Editor_Bar_Option_Bounds(action, value);
	if (b.W <= 0 || b.H <= 0) return Section_Need(false, what);
	Click(Point2D(b.X + b.W / 2, b.Y + b.H / 2));
	return true;
}


bool Point_Clear_Of_Hud(Point2D const & pt)
{
	return Tactical_Screen_Rect().Is_Point_Within(pt) && !Over_Panel(pt) && !Hud_Panel_At(pt);
}


void Ensure_Cell_Clear(Cell const & c)
{
	if (!Point_Clear_Of_Hud(Screen_Of(c))) {
		Look(Map[c].Cell_Coord());
	}
}


void Delete_Stale_Test_Map(char const * title)
{
	std::string const fname = MapFile::File_Name(title);
	if (fname.empty()) return;
	std::string_view const folder = MapName::BATTLE_FOLDER;
	std::string const rel_dir(folder.substr(0, folder.size() - 1));
	std::string const dir = User_File_Write_Name(rel_dir.c_str());
	std::string const dest = dir + "\\" + fname;
	DeleteFileA(dest.c_str());
	DeleteFileA((dest + ".bak").c_str());
}


Step const Script[] = {
	// The battle opens held, with the editor's tools in the game's own sidebar.
	{3, [] {
		S.Frame = Frame;
		S.Units = Units.Count();
		S.Soldiers = Infantry.Count();
		Need(Editing() && !StartDelivery::Is_Active(), "the battle opens held, with the armies ready");
		Check(Bar_In_Place(), "the bar stands at the top in the middle");
		Need(Sidebar_Is_Editors(), "the sidebar shows the editor's tools");
		Check(Palette_Side() == PlayerPtr->HeapID && Palette_Tab() == VEHICLE_TAB && Palette_Type(0), "and the player's vehicles");
		S.Clock = ULONGLONG(Now_Ms());
	}},
	{60, [] {
		Log_Rate(60);
		Check(Frame == S.Frame, "no tick runs while time is held");
		S.Sky = Shown_Sky();
		Still("live-01-ready");		// Not earlier, for a battle's first few frames are drawn without the armies.
	}},
	{3, [] {
		S.View = TacticalMap->Get_Tactical_Position();
		for (FacingType way : {FACING_W, FACING_E, FACING_N, FACING_S}) {
			int distance = 240;
			if (!Map.Scroll_Map(way, distance, false)) continue;
			Map.Scroll_Map(way, distance, true);
			break;
		}
	}},
	{5, [] {
		Point2D const now = TacticalMap->Get_Tactical_Position();
		Check(now.X != S.View.X || now.Y != S.View.Y, "the view scrolls while time is held");
		UnitClass * own = nullptr;
		for (int i = 0; i < Units.Count() && !own; ++i) {
			UnitClass * const unit = Units[i];
			if (unit->House == PlayerPtr && !unit->IsInLimbo && unit->Is_Weapon_Equipped()) own = unit;
		}
		Need(own != nullptr, "a unit to command");
		S.Own = own->Fetch_ID();
		Look(own->PositionCoord);
	}},

	// Select and order while time is held.
	{3, [] {
		Log_Unit("to be selected", *Find(S.Own));
		Click(Screen_Of(Find(S.Own)->PositionCoord));
	}},
	{5, [] {
		bool const selected = CurrentObject.Count() == 1 && CurrentObject[0]->Fetch_ID() == S.Own;
		if (!selected) {
			Log_Unit("not selected", *Find(S.Own));
			Still("live-02-not-selected");
		}
		Need(selected, "a click selects a unit");
		Cell const goal = Staging(CurrentObject[0]->PositionCoord.As_Cell());
		Need(goal != CELL_NONE, "open ground near the army");
		S.Spot = goal;
		Look(Map[goal].Cell_Coord());
	}},
	{3, [] {Order(Screen_Of(Near(0, 4)));}},
	{5, [] {
		Need(!OutList.empty() && Frame == S.Frame && !Find(S.Own)->NavCom, "an order waits");
		Still("live-02-order");

		// Look through the sidebar.
		int const page = Palette_Page();
		if (Palette_Pages() > page + 1) Push(Action::PAGE, 1);
	}},
	{5, [] {
		if (Palette_Pages() > 1) {
			Check(Palette_Page() == 1, "the pager turns the page");
			Push(Action::PAGE, -1);
		}
	}},
	{5, [] {Push(Action::TAB, STRUCTURES_TAB);}},
	{5, [] {
		Check(Palette_Page() == 0 && Palette_Tab() == STRUCTURES_TAB && Palette_Type(0) != nullptr, "the structures tab opens");
		Push(Action::TAB, VEHICLE_TAB);
	}},
	{5, [] {
		Check(Palette_Tab() == VEHICLE_TAB, "returns to the vehicle tab");
		Push(Action::CARD, Card_Of("MMCH"));
	}},

	// Place.
	{5, [] {
		Check(Using_Tool() && Tool_In_Hand() == Tool::PLACE && Palette_In_Hand(Palette_Type(Card_Of("MMCH"))), "a card takes a unit in hand");
		Still("live-03-place");
	}},
	{2, [] {Click(Screen_Of(S.Spot));}},
	{5, [] {
		Need(Units.Count() == S.Units + 1, "a vehicle is placed");
		UnitClass const & unit = *Units[S.Units];
		S.Placed = unit.Fetch_ID();
		S.Strength = unit.Strength;
		Check(unit.House == PlayerPtr && unit.Get_Mission() == MISSION_GUARD && unit.IsRadarTracked, "the player's stands guard");
		Click(Screen_Of(S.Spot));
	}},
	{5, [] {
		Check(Units.Count() == S.Units + 1, "an occupied cell is refused");
		for (int side : Palette_Sides()) {
			if (S.Rival < 0 && !PlayerPtr->Is_Ally(Houses[side])) S.Rival = side;
		}
		Need(S.Rival >= 0, "a computer's side in the row");
		Push(Action::SIDE, S.Rival);
	}},
	{5, [] {
		Check(Palette_Side() == S.Rival, "a click on a side chooses it");
		Push(Action::TAB, INFANTRY_TAB);
	}},
	{5, [] {
		Check(Palette_Tab() == INFANTRY_TAB, "and one on a tab opens it");
		Push(Action::CARD, 0);
	}},
	{5, [] {Click(Screen_Of(Near(3, 0)));}},
	{5, [] {Click(Screen_Of(Near(3, 0)));}},
	{5, [] {Click(Screen_Of(Near(3, 0)));}},
	{5, [] {
		Need(Infantry.Count() == S.Soldiers + 3, "three soldiers share a cell");
		InfantryClass const & soldier = *Infantry[S.Soldiers];
		Check(int(soldier.House->HeapID) == S.Rival && soldier.Get_Mission() == MISSION_GUARD_AREA, "the computer's guard their area");
		Click(Screen_Of(Near(3, 0)));
	}},
	{5, [] {
		Check(Infantry.Count() == S.Soldiers + 3, "a fourth is refused");
		Still("live-04-placed");
		Press(KN_Z | KN_CTRL_BIT);
	}},
	{5, [] {
		Need(Infantry.Count() == S.Soldiers + 2, "Undo takes one back");
		S.Staged = {S.Placed, Infantry[S.Soldiers]->Fetch_ID(), Infantry[S.Soldiers + 1]->Fetch_ID()};
		Press(KN_ESC);
	}},

	// Move one, and take it back.
	{5, [] {
		Check(!Using_Tool() && SpecialDialog == SDLG_NONE, "Escape puts the tool away");
		Click(Screen_Of(Find(S.Placed)->PositionCoord));
	}},
	{5, [] {
		Push(Action::MOVE);
		Push(Action::MOVE);
	}},
	{8, [] {
		Check(Tool_In_Hand() == Tool::MOVE, "Move lifts the selected unit, and a double click no less");
		S.At = Find(S.Placed)->PositionCoord;
		Still("live-05-move");
	}},
	{2, [] {
		S.Orders = int(OutList.size());
		Mouse(WM_LBUTTONDOWN, Screen_Of(Near(-2, 2)));
	}},
	{4, [] {Mouse(WM_LBUTTONUP, Screen_Of(Near(-2, 2)));}},
	{5, [] {
		UnitClass * const unit = Unit_At_Cell(Near(-2, 2));
		Need(unit && unit->IsSelected, "the unit is moved");
		S.Placed = unit->Fetch_ID();
		Check(!Using_Tool() && int(OutList.size()) == S.Orders, "and the tool is done with it, without an order at the release");
		Push(Action::UNDO);
	}},
	{5, [] {
		UnitClass * const back = Unit_At_Cell(S.At.As_Cell());
		Need(back != nullptr, "Undo moves it back");
		S.Placed = back->Fetch_ID();
		Unselect_All();
		Push(Action::MOVE);
	}},

	// The tool first: it takes the unit that is clicked, and stays in hand for the next one.
	{5, [] {
		Check(Tool_In_Hand() == Tool::MOVE, "Move waits for a unit when none is selected");
		Point2D const at = Screen_Of(Find(S.Placed)->PositionCoord);
		Click(at);
		Click(at);		// Used twice, the tool would set it down again.
	}},
	{5, [] {
		Check(Find(S.Placed)->IsSelected, "takes the one that is clicked");
		Click(Screen_Of(Near(-2, 2)));
	}},
	{5, [] {
		UnitClass * const unit = Unit_At_Cell(Near(-2, 2));
		Need(unit && Tool_In_Hand() == Tool::MOVE, "and stays in hand for the next one");
		S.Placed = unit->Fetch_ID();
		Press(KN_Z | KN_CTRL_BIT);
	}},
	{5, [] {
		UnitClass * const back = Unit_At_Cell(S.At.As_Cell());
		Need(back && Tool_In_Hand() == Tool::MOVE, "through an Undo too");
		S.Placed = back->Fetch_ID();
		Push(Action::MOVE);
	}},
	{5, [] {
		Check(!Using_Tool(), "until its button is pressed again");
		Unselect_All();
		Click(Screen_Of(Near(0, 4)));	// Open ground. Without it the next press would be the second half of a double click.
	}},

	// A group, with whatever it was doing.
	{5, [] {
		Check(!CurrentObject.Count(), "nobody is selected");
		for (int i = 0; i < Feet.Count() && S.Group.size() < 5; ++i) {
			FootClass * const unit = Feet[i];
			if (unit->House != PlayerPtr || unit->IsInLimbo || unit->Fetch_ID() == S.Placed || unit->In_Which_Layer() != LAYER_GROUND) continue;
			unit->Select();
			S.Group.push_back(unit->Fetch_ID());
			S.Places.push_back(unit->PositionCoord);
		}
		Push(Action::MOVE);
	}},
	{5, [] {
		S.View = TacticalMap->Get_Tactical_Position();
		S.Orders = int(OutList.size());
		Click(Minimap());
	}},
	{5, [] {
		Point2D const now = TacticalMap->Get_Tactical_Position();
		Check(now.X != S.View.X || now.Y != S.View.Y, "a click on the minimap moves the view with a tool in hand");
		Check(Tool_In_Hand() == Tool::MOVE && int(OutList.size()) == S.Orders, "and gives the lifted units no order");
		Look(Map[S.Spot].Cell_Coord());
	}},
	{3, [] {
		// While the right button is held to drag the view: neither release is an order.
		Point2D const at = Screen_Of(Near(0, -3));
		Mouse(WM_RBUTTONDOWN, at);
		Mouse(WM_LBUTTONDOWN, at);
		Mouse(WM_RBUTTONUP, at);
		Mouse(WM_LBUTTONUP, at);
	}},
	{5, [] {
		int moved = 0;
		for (size_t i = 0; i < S.Group.size(); ++i) {
			FootClass const * const unit = Find(S.Group[i]);
			moved += unit && !unit->IsInLimbo && unit->PositionCoord != S.Places[i];
		}
		Check(moved == int(S.Group.size()) && !Using_Tool() && int(OutList.size()) == S.Orders, "a group is moved together");
		Still("live-06-group");
		if (moved) Press(KN_Z | KN_CTRL_BIT);	// Otherwise it would take back what was placed before.
	}},
	{5, [] {
		int back = 0;
		for (size_t i = 0; i < S.Group.size(); ++i) back += Find(S.Group[i])->PositionCoord == S.Places[i];
		Check(back == int(S.Group.size()), "Undo returns the group");
		Push(Action::MOVE);
	}},
	{5, [] {
		Check(Tool_In_Hand() == Tool::MOVE, "the group is lifted again");
		Right_Click(Minimap());
	}},
	{5, [] {
		Check(!Using_Tool() && int(OutList.size()) == S.Orders && CurrentObject.Count() == int(S.Group.size()),
			"a right click on the minimap puts the tool away, and does no more");
		Unselect_All();
		Find(S.Placed)->Select();
		Push(Action::COPY);
	}},

	// Copy, remove, and what Undo leaves once time has a use for the change.
	{5, [] {
		Check(Palette_Side() == PlayerPtr->HeapID && Palette_Tab() == VEHICLE_TAB && Palette_In_Hand(Find(S.Placed)->TClass),
			"Copy shows the unit's own side, tab and card");
		Click(Screen_Of(Near(-3, -1)));
	}},
	{5, [] {
		Need(Units.Count() == S.Units + 2 && Units[S.Units + 1]->House == PlayerPtr
			&& Units[S.Units + 1]->Class == static_cast<UnitClass *>(Find(S.Placed))->Class, "a copy stands beside it");
		S.Copied = Units[S.Units + 1]->Fetch_ID();
		Press(KN_ESC);
	}},
	{5, [] {
		Unselect_All();
		Push(Action::REMOVE);
	}},
	{5, [] {
		Check(Tool_In_Hand() == Tool::REMOVE, "Remove waits for a unit when none is selected");
		Find(S.Copied)->Select();
		Press(KN_DELETE);
	}},
	{5, [] {
		Check(Units.Count() == S.Units + 1 && !Unit_At_Cell(Near(-3, -1)) && !CurrentObject.Count() && !Using_Tool(),
			"Delete takes away what is selected, whatever is in hand");
		Press(KN_Z | KN_CTRL_BIT);
	}},
	{5, [] {
		UnitClass * const back = Unit_At_Cell(Near(-3, -1));
		Need(back != nullptr && Units.Count() == S.Units + 2, "Undo brings it back");
		S.Copied = back->Fetch_ID();
		back->Select();
		Push(Action::REMOVE);
	}},

	// The battle, three times over: first as it was set up here, then twice from the setup that was kept.
	{5, [] {
		Check(Units.Count() == S.Units + 1 && !Unit_At_Cell(Near(-3, -1)), "and Remove takes it away again");
		if (!S.Staged.empty()) S.Staged[0] = S.Placed;
		Begin_Round();
	}},
	{3, [] {Push(Action::PLAY);}},
	{7, [] {
		Check(!Editing() && Frame > S.Frame + 5, "a double click on Play is no Pause");
		Check(Same_Sky("once time runs"), "the weather and the light are those shown before the first tick");
		Check(OutList.empty() && Find(S.Own) && Find(S.Own)->NavCom, "the order is carried out");
		Check(Bar_In_Place() && !Palette_Shown() && !Hud_Palette_Rect({Action::MOVE}).Is_Valid(), "the game has its sidebar back, below the same bar");
	}},
	{TICKS, [] {
		Check(!Unit_At_Cell(Near(-3, -1)) && Units.Count() <= S.Units + 1, "a removed unit is gone for good once time moves");
		Check(!Editing() && Cheats::Match_Unrated() && !Cheats::Is_On(PlayerPtr, CHEAT_ALL), "running, unrated");
		Still("live-07-running");
		Press(KN_SPACE);
	}},
	{8, [] {
		Need(Editing() && Frame > S.Frame + TICKS, "Space pauses");
		Check(Sidebar_Is_Editors() && Bar_In_Place(), "and the editor's tools are back");
		bool fought = false;
		for (int id : S.Staged) {
			FootClass const * const unit = Find(id);
			fought |= !unit || unit->Strength < unit->TClass->MaxStrength;
		}
		Check(fought, "the two sides fight");
		Still("live-08-battle");
		S.View = TacticalMap->Get_Tactical_Position();
		S.Zoom = Camera_Zoom_Target();
		Push(Action::RESET);
	}},
	{2, [] {Still("live-08-going-back");}},		// Right before the load. It shows the first picture after it, and none from the middle.
	{1, [] {
		// The battle is back, and nobody has seen it yet: what is clicked now was meant for the other one.
		if (FootClass const * const unit = Find(S.Placed)) Click(Screen_Of(unit->PositionCoord));
	}},
	{8, [] {
		Need(Frame == S.Frame && Units.Count() == S.Units + 1 && Infantry.Count() == S.Soldiers + 2, "Reset keeps what was staged");
		FootClass const * const unit = Find(S.Placed);
		Check(unit && unit->Strength == S.Strength && unit->PositionCoord == S.At, "with its place and health");
		Check(!CurrentObject.Count(), "and a click made on the way back is dropped");
		Check(!OutList.empty() && Find(S.Own) && !Find(S.Own)->NavCom, "and the order waits again");
		Check(Tracked_On_Minimap(), "units are on the minimap before a tick");
		for (int i = 0; i < UnitTypes.Count(); ++i) {
			UnitTypeClass & type = *UnitTypes[i];
			if (stricmp(type.Name(), "MMCH") == 0) {
				Check(type.AuxVoxel2.VoxLib != nullptr || GpuMesh_Has_Model(type.Name()) || VoxMeta::Global().Find("MMCHBARL") != nullptr,
					"the Titan keeps its barrel through a load");
			}
		}
		Point2D const now = TacticalMap->Get_Tactical_Position();
		Check(Camera_Zoom_Target() == S.Zoom && now.X == S.View.X && now.Y == S.View.Y, "the view stays where it was");
		S.Start = Now();
		Begin_Round();
	}},
	{TICKS + 6, [] {Press(KN_SPACE | KN_CTRL_BIT);}},
	{8, [] {Push(Action::RESET);}},
	{8, [] {
		Check(Same(S.Start, "the starting setup"), "the starting setup is the same every time");
		Begin_Round();
	}},
	{TICKS + 6, [] {Press(KN_SPACE);}},
	{8, [] {
		Judge_Rounds(3, "every repeat runs the same way");
		Push(Action::PLAY);
	}},

	// A mark on the way, which stops nothing. The first run from it is the battle at hand going on, the second the one
	// brought back.
	{30, [] {
		Check(!Can(Action::RETURN), "nothing is marked yet");
		Set_Mark();
	}},
	{1, Await_Mark},
	{TICKS / 2, [] {Press(KN_SPACE);}},
	{8, Leave_Mark},
	{8, Back_At_Mark},
	{TICKS / 2, [] {Press(KN_SPACE);}},
	{8, [] {
		Judge_Mark();

		// A mark while time is held, with an ion cannon's strike on its way to a computer's vehicle.
		for (int i = Units.Count() - 1; i >= 0; --i) {
			if (Units[i]->IsInLimbo || PlayerPtr->Is_Ally(Units[i]->House)) continue;
			new IonBlastClass(Units[i]->PositionCoord, PlayerPtr->HeapID);
			break;
		}
		S.Regions = Regions();
		Push(Action::BOOKMARK);
	}},
	{5, [] {
		DebugString("LivePlay test: the regions of the route search were %s before the mark\n", Regions() == S.Regions ? "the same" : "others");
		S.Mark = Frame;
		S.Marked = Now();
		S.Regions = Regions();
		Need(IonBlastClass::IonBlasts.Count() == 1, "a strike on its way");
		S.Sky = Shown_Sky();
		Still("live-09-mark");
		Begin_Round();
	}},
	{TICKS + 6, [] {Press(KN_SPACE | KN_CTRL_BIT);}},
	{8, [] {
		Need(Frame > S.Mark + TICKS && Editing(), "on from the mark");
		Push(Action::RETURN);
	}},
	{8, [] {
		Check(Frame == S.Mark && Same(S.Marked, "back at the mark") && IonBlastClass::IonBlasts.Count() == 1, "back at the mark");
		Check(Same_Sky("back at the mark"), "with its weather and its light");
		Check(Regions() == S.Regions, "with the regions of the route search as they were");
		Begin_Round();
	}},
	{TICKS + 6, [] {Press(KN_SPACE | KN_CTRL_BIT);}},
	{8, [] {
		Judge_Rounds(2, "a repeat from the mark runs the same way");
		Push(Action::RETURN);
	}},

	// What is changed at the mark is no part of it.
	{8, [] {
		Check(Same(S.Marked, "the mark once more") && !Can(Action::RETURN), "at the mark once more");
		Unselect_All();
		for (int i = 0; i < Units.Count() && !CurrentObject.Count(); ++i) {
			if (Units[i]->House == PlayerPtr && !Units[i]->IsInLimbo && Units[i]->In_Which_Layer() == LAYER_GROUND) Units[i]->Select();
		}
		Press(KN_DELETE);
	}},
	{5, [] {
		Check(Can(Action::UNDO) && Can(Action::RETURN), "a change is no part of the mark");
		Still("live-10-mark-changed");
		Push(Action::STEP);
	}},
	{5, [] {
		Check(Frame == S.Mark + 1, "on from the changed mark");
		Push(Action::RETURN);
	}},
	{8, [] {
		Check(Frame == S.Mark && Same(S.Marked, "the mark after a change"), "which still is what was marked");
		Push(Action::RESET);
	}},
	{8, [] {
		Check(Frame == S.Frame && Same(S.Start, "the starting setup after a mark"), "a mark leaves the starting setup alone");
		Push(Action::TAB, INFANTRY_TAB);
	}},
	{5, [] {Push(Action::CARD, 1);}},
	{5, [] {Click(Screen_Of(Near(3, 3)));}},
	{5, [] {
		Check(Infantry.Count() == S.Soldiers + 3, "a change after Reset");
		Push(Action::RETURN);
	}},
	{8, [] {
		Check(Frame == S.Mark && Same(S.Marked, "the mark after a Reset"), "the mark is still there");
		Push(Action::RESET);
	}},
	{8, [] {
		Check(Frame == S.Frame && Infantry.Count() == S.Soldiers + 3, "and the change was kept with the starting setup");
		Check(IonBlastClass::IonBlasts.Count() == 0, "without the strike of the mark");
		Push(Action::PLAY);
	}},

	// Whoever fights a unit goes on with it when it is moved, and forgets it once it is gone for good.
	{10, [] {
		bool aimed = false;
		for (int i = 0; i < Feet.Count(); ++i) {
			for (int id : S.Staged) aimed |= Feet[i]->TarCom && Feet[i]->TarCom == Find(id);
		}
		S.Next = !aimed && Frame < S.Frame + 60 ? 0 : 1;
		if (S.Next) Press(KN_SPACE);
	}},
	{8, [] {
		for (int i = 0; i < Feet.Count() && !S.Prey; ++i) {
			for (int id : S.Staged) {
				FootClass * const prey = Find(id);
				if (!prey || Feet[i]->TarCom != prey) continue;
				S.Hunter = Feet[i]->Fetch_ID();
				S.Prey = id;
			}
		}
		Need(S.Prey != 0, "one of the staged units is a target");
		Unselect_All();
		Find(S.Prey)->Select();
		Push(Action::MOVE);
	}},
	{5, [] {Click(Screen_Of(Near(-3, 3)));}},
	{5, [] {
		FootClass const * const prey = Find(S.Prey);
		Check(prey->PositionCoord.As_Cell() == Near(-3, 3) && Find(S.Hunter)->TarCom == prey, "a moved unit stays the target");
		Press(KN_DELETE);
	}},
	{5, [] {
		S.Ghost = Find(S.Prey);
		Check(Find(S.Prey)->IsInLimbo && Haunted() > 0, "and one taken away, as long as it can come back");
		Push(Action::STEP);
	}},
	{5, [] {
		Check(!Find(S.Prey) && Haunted() == 0, "but not once it is gone for good");
		Push(Action::RESET);
	}},
	{8, [] {
		Check(Frame == S.Frame && Find(S.Prey) && !Find(S.Prey)->IsInLimbo, "until the battle goes back to where it was there");

		// The options menu over a held battle, and the question it asks before the editor is left.
		Expect_Dialog(SDLG_OPTIONS, "live-11-options");
		Press(KN_ESC);
	}},
	{5, [] {
		Check(S.DialogSeen && SpecialDialog == SDLG_NONE && Editing() && Frame == S.Frame, "the options menu opens and closes while held");
		Expect_Dialog(SDLG_ABORT, "live-12-leave");
		SpecialDialog = SDLG_ABORT;
	}},

	// The editor goes on when the player's own side is beaten.
	{5, [] {
		Check(S.DialogSeen && SpecialDialog == SDLG_NONE && Editing() && !PlayerAborts, "leaving can be called off");
		Push(Action::PLAY);
	}},
	{10, [] {PlayerPtr->MPlayer_Defeated();}},
	{30, [] {
		Check(!Editing() && PlayerPtr->IsDefeated && !Observer_View_Spectating(), "the battle goes on without the player's side, and nobody becomes an observer");
		Press(KN_SPACE);
	}},
	{8, [] {
		Check(Editing() && Sidebar_Is_Editors() && Palette_Side() >= 0 && Palette_Side() != int(PlayerPtr->HeapID), "the editor offers units for the sides that are left");
		Still("live-13-beaten");
		Push(Action::RESET);
	}},

	// The end of a battle can be taken back, and the window can be closed at any time.
	{8, [] {
		Check(Frame == S.Frame && !PlayerPtr->IsDefeated && !Session.ObiWan && Palette_Side() == int(PlayerPtr->HeapID),
			"and Reset brings the player's side back, as the one chosen before");
		PlayerWins = true;
		Press(KN_PERIOD);
	}},
	{5, [] {
		Check(Editing() && Frame == S.Frame + 1 && !PlayerWins, "a won battle is held");
		Push(Action::PLAY);
	}},
	{5, [] {
		Check(Editing() && Frame == S.Frame + 1, "and does not go on");
		Push(Action::TAB, Palette_Tab() == INFANTRY_TAB ? VEHICLE_TAB : INFANTRY_TAB);
		S.Strength = Palette_Tab();
	}},
	{5, [] {
		Check(Palette_Tab() != S.Strength, "the player can still look through the units");
		Push(Action::CARD, 0);
	}},
	{5, [] {
		Check(!Using_Tool(), "but not place one");
		Still("live-14-over");
		PlayerPtr->IsToWin = true;		// As when time is stopped between the last shot and the end.
		Expect_Dialog(SDLG_OPTIONS, "live-15-over-options");
		Press(KN_ESC);
	}},
	{5, [] {
		Check(S.DialogSeen && SpecialDialog == SDLG_NONE && Editing(), "the options menu opens there too");
		Push(Action::RESET);
	}},
	{8, [] {
		Check(Editing() && Frame == S.Frame, "and the battle can start again");
		Check(Backend_Wait_Screenshots(5000), "stills saved");
		S.Leaving = true;
		Check(Queue_Exit() && PlayerAborts, "the editor can be left while time is held");
	}},
	{30, [] {Need(false, "the battle ends");}},
};


// The page starts a second battle by itself: nothing of the first may be left in it.
Step const Second[] = {
	{3, [] {
		Check(Editing() && Units.Count() > 0 && !Using_Tool() && OutList.empty() && !Can(Action::UNDO), "a second battle opens held");
		Check(Sidebar_Is_Editors() && Palette_Side() == PlayerPtr->HeapID && Palette_Tab() == VEHICLE_TAB, "with the sidebar as at first");
		S.Frame = Frame;
		S.Units = Units.Count();
		S.Start = Now();
		S.Clock = ULONGLONG(Now_Ms());
	}},
	{60, [] {
		Log_Rate(60);
		Push(Action::RESET);
	}},
	{5, [] {
		Check(Frame == S.Frame && Editing(), "with nothing to go back to");
		Push(Action::STEP);
	}},
	{5, [] {
		Check(Frame == S.Frame + 1 && Editing(), "and a tick of its own");
		Press(KN_PERIOD);
	}},
	{5, [] {
		Check(Frame == S.Frame + 2 && Editing(), "two single steps");
		Press(KN_R | KN_CTRL_BIT);
	}},
	{8, [] {
		Check(Frame == S.Frame && Units.Count() == S.Units && Same(S.Start, "before the first step"), "and Reset goes back to before the first");

		// Restart from map text: (a) unchanged text keeps units, credits, random number, triggers, placed unit and 60-tick replay.
		Need(Map_Text() != nullptr && !Map_Text()->empty(), "the battle keeps its map text");
		S.SavedMap = *Map_Text();
		Cell from = Feet.Count() ? Feet[0]->PositionCoord.As_Cell() : Cell(10, 10);
		for (int i = 0; i < Feet.Count(); ++i) {
			if (Feet[i]->House == PlayerPtr && !Feet[i]->IsInLimbo) {
				from = Feet[i]->PositionCoord.As_Cell();
				break;
			}
		}
		S.Spot = Staging(from);
		Need(S.Spot != CELL_NONE, "open ground for the restart test");
		S.Card = First_Vehicle_Card();
		Push(Action::CARD, S.Card);
	}},
	{5, [] {Click(Screen_Of(S.Spot));}},
	{5, [] {
		Need(Units.Count() == S.Units + 1, "a unit is placed before restart");
		UnitClass const * placed = nullptr;
		for (int i = Units.Count() - 1; i >= 0 && !placed; --i) {
			if (Units[i]->House == PlayerPtr && Units[i]->PositionCoord.As_Cell() == S.Spot) placed = Units[i];
		}
		Need(placed != nullptr, "the placed unit stands on the staging cell");
		S.PlacedType = placed->TClass->Name();
		S.At = placed->PositionCoord;
		S.RestartUnits = Units.Count();
		S.RestartSoldiers = Infantry.Count();
		S.RestartCredits = PlayerPtr->Available_Money();
		S.RestartTriggers = Triggers.Count();
		S.RestartRand = Peek_Random();
		if (MapSession::Is_Open()) S.SavedMap = MapSession::Project().Text().Bytes();
		Set_Map_Text(S.SavedMap);
		Check(Is_Restart_Due() && Map_Text() && *Map_Text() == S.SavedMap, "Set_Map_Text queues a restart and updates Map_Text at once");
	}},
	{5, [] {
		Need(!Is_Restart_Due() && Editing() && Frame == S.Frame, "restarted from unchanged text and held at frame zero");
		Check(Restart_Note().empty(), "nothing left undone on unchanged restart");
		Check(!Can(Action::RETURN) && !Can(Action::RESET), "mark gone, at starting setup");
		Check(Tool_In_Hand() == Tool::PLACE, "the tool palette stays across a restart");
		Check(Units.Count() == S.RestartUnits && Infantry.Count() == S.RestartSoldiers, "same unit counts after unchanged restart");
		Check(PlayerPtr->Available_Money() == S.RestartCredits, "same credits after unchanged restart");
		Check(Triggers.Count() == S.RestartTriggers, "same trigger count after unchanged restart");
		S.RestartRand = Peek_Random();
		Check(Has_Unit_At(S.At, S.PlacedType.c_str(), PlayerPtr), "the placed unit is still there after restart");
		Push(Action::PLAY);
	}},
	{1, [] {
		S.Next = Frame < S.Frame + 60 ? 0 : 1;
		if (!S.Next) return;
		S.RestartSum = Unit_Random_Sum();
		Press(KN_SPACE);
	}},
	{8, [] {
		Need(Editing() && Frame >= S.Frame + 60, "paused after 60 ticks of the first restart run");
		Set_Map_Text(S.SavedMap);
	}},
	{5, [] {
		Need(!Is_Restart_Due() && Editing() && Frame == S.Frame, "restarted a second time after time ran");
		Check(Peek_Random() == S.RestartRand, "same random number after unchanged restart");
		Check(Has_Unit_At(S.At, S.PlacedType.c_str(), PlayerPtr), "the placed unit survives a restart after time ran");
		Push(Action::PLAY);
	}},
	{1, [] {
		S.Next = Frame < S.Frame + 60 ? 0 : 1;
		if (!S.Next) return;
		Check(Unit_Random_Sum() == S.RestartSum, "60 ticks after a second restart give the same unit and random sum");
		Press(KN_SPACE);
	}},

	// (b) An edited text adds a 2-second trigger setting a local variable; restoring the old text clears it again.
	{8, [] {
		Need(Editing(), "paused before trigger edit");
		S.LocalVar = Scen->First_Unused_Local();
		Need(S.LocalVar >= 0, "a free local variable slot");
		MapText::Document doc(S.SavedMap);
		unsigned next_id = 0x01007F00u;
		std::string const trig_id = Free_Hex_Id(doc, next_id);
		std::string const tag_id = Free_Hex_Id(doc, next_id);
		doc.Set("VariableNames", std::to_string(S.LocalVar), "LivePlayRestart,0");
		doc.Set("Triggers", trig_id, std::string(PlayerPtr->Class->Name()) + ",<none>,LivePlayRestart,0,1,1,1,0");
		doc.Set("Events", trig_id, "1," + std::to_string(int(TEVENT_TIME)) + ",0,2");
		doc.Set("Actions", trig_id, "1," + std::to_string(int(TACTION_SET_LOCAL)) + ",0," + std::to_string(S.LocalVar) + ",0,0,0,0,A");
		doc.Set("Tags", tag_id, "0,LivePlayRestart," + trig_id);
		Set_Map_Text(doc.Bytes());
	}},
	{5, [] {
		Need(!Is_Restart_Due() && Editing() && Frame == S.Frame && Restart_Note().empty(), "restarted with the new trigger");
		bool set = true;
		Check(Scen->Fetch_Local_Value(S.LocalVar, set) && !set, "the local variable starts clear");
		Check(Triggers.Count() == S.RestartTriggers + 1, "the new trigger is live");
		Push(Action::PLAY);
	}},
	{1, [] {
		S.Next = Frame < S.Frame + 60 ? 0 : 1;
		if (!S.Next) return;
		bool set = false;
		Check(Scen->Fetch_Local_Value(S.LocalVar, set) && set, "after 60 ticks the 2-second trigger sets the local variable");
		Press(KN_SPACE);
	}},
	{8, [] {
		Need(Editing(), "paused before restoring the old map text");
		Set_Map_Text(S.SavedMap);
	}},
	{5, [] {
		Need(!Is_Restart_Due() && Editing() && Frame == S.Frame && Restart_Note().empty(), "restarted with the old map text");
		Push(Action::PLAY);
	}},
	{1, [] {
		S.Next = Frame < S.Frame + 60 ? 0 : 1;
		if (!S.Next) return;
		bool set = true;
		Check(Scen->Fetch_Local_Value(S.LocalVar, set) && !set, "after 60 ticks with the old text the local variable stays clear");
		Press(KN_SPACE);
	}},

	// (c) A text that is no map is refused before teardown and the battle still stands.
	{8, [] {
		Need(Editing(), "paused before invalid map text check");
		S.RefuseFrame = Frame;
		S.RefuseMoment = Now();
		Set_Map_Text("not a map at all\r\n");
		Check(Is_Restart_Due(), "invalid text waits for Hold_Tick");
	}},
	{5, [] {
		Check(!Is_Restart_Due() && !Restart_Note().empty(), "a text that is no map is refused");
		Check(Editing() && GameActive && ScenarioActive && Frame == S.RefuseFrame && Same(S.RefuseMoment, "after refused text"),
			"the battle still stands untouched");
		Check(Map_Text() && *Map_Text() == S.SavedMap, "the standing map text is kept");
		Set_Map_Text("[NotAMap]\r\nFoo=1\r\n");
	}},
	{5, [] {
		Check(!Is_Restart_Due() && !Restart_Note().empty(), "an INI without map sections is refused");
		Check(Editing() && GameActive && ScenarioActive && Frame == S.RefuseFrame && Same(S.RefuseMoment, "after refused INI"),
			"and the battle still stands untouched");
		S.Leaving = true;
		Queue_Exit();
	}},
	{30, [] {Need(false, "the second battle ends");}},
};


// Where the marks of the long battle are.
constexpr int LONG_MARKS[] = {1500, 6000, 12000};


int Scouts()
{
	int count = 0;
	for (int i = 0; i < Feet.Count(); ++i) count += Scout_Is_Scouting(Feet[i]);
	return count;
}


BuildingClass * Port()
{
	for (int i = 0; i < Buildings.Count(); ++i) if (Buildings[i]->Fetch_ID() == S.Port) return Buildings[i];
	return nullptr;
}


// A heliport with several pads, on the open ground closest to the player's units.
void Build_Port()
{
	int const index = BuildingTypeClass::From_Name("GAAIRC");
	if (index < 0 || !Feet.Count()) return;
	BuildingTypeClass & type = *BuildingTypes[index];
	Cell from = Feet[0]->PositionCoord.As_Cell();
	for (int i = 0; i < Feet.Count(); ++i) if (Feet[i]->House == PlayerPtr && !Feet[i]->IsInLimbo) from = Feet[i]->PositionCoord.As_Cell();
	for (int away = 3; away < 40; ++away) {
		for (int x = -away; x <= away; ++x) for (int y = -away; y <= away; ++y) {
			if (std::max(std::abs(x), std::abs(y)) != away) continue;
			Cell const cell(from.X + x, from.Y + y);
			if (!Map.In_Local_Radar(cell) || !type.Legal_Placement(cell, PlayerPtr)) continue;
			auto * const port = new BuildingClass(&type, PlayerPtr);
			++ScenarioInit;
			bool const placed = port->Unlimbo(Coord(cell, Map.Get_Height_GL(Coord(cell))));
			--ScenarioInit;
			if (placed) {
				S.Port = port->Fetch_ID();
				return;
			}
			delete port;
		}
	}
}


// Three aircraft that have used up their ammunition set out for it, each for a pad of its own.
void Send_Flight_Home()
{
	BuildingClass * const port = Port();
	int const index = AircraftTypeClass::From_Name("ORCA");
	if (!port || index < 0) return;
	Cell const home = port->Center_Coord().As_Cell();
	for (int x = -16; x <= 16 && S.Flight.size() < 3; x += 4) for (int y = -16; y <= 16 && S.Flight.size() < 3; y += 4) {
		Cell const cell(home.X + x, home.Y + y);
		if (std::max(std::abs(x), std::abs(y)) < 12 || !Map.In_Local_Radar(cell) || Map[cell].Cell_Occupier()) continue;
		auto * const craft = new AircraftClass(AircraftTypes[index], PlayerPtr);
		++ScenarioInit;
		bool const placed = craft->Unlimbo(Map[cell].Cell_Coord(), DIR_N);
		--ScenarioInit;
		if (!placed) {
			delete craft;
			continue;
		}
		craft->Ammo = 0;
		if (craft->Transmit_Message(RADIO_HELLO, port) == RADIO_ROGER) {
			craft->Assign_Destination(port);
			craft->Assign_Mission(MISSION_ENTER);
		}
		S.Flight.push_back(craft->Fetch_ID());
	}
}


int On_Their_Way()
{
	int count = 0;
	for (int id : S.Flight) {
		FootClass const * const craft = Find(id);
		count += craft && craft->HeightAGL > 0 && craft->Contact_With_Whom() == Port();
	}
	return count;
}


int Reloaded()
{
	int count = 0;
	for (int id : S.Flight) {
		FootClass const * const craft = Find(id);
		count += craft && craft->Ammo > 0;
	}
	return count;
}


// The computers build their bases and fight, and the player's units scout.
Step const Long[] = {
	{3, [] {
		Need(Editing(), "the battle opens held");
		S.Frame = Frame;
		S.Span = LONG_TICKS;
		for (int i = 0; i < Feet.Count(); ++i) if (Scout_Can(Feet[i])) Feet[i]->Select();
		for (int i = 0; i < AllCommands.Count(); ++i) {
			if (strcmp(AllCommands[i]->Get_Unique_Name(), "ScoutOrder") == 0) AllCommands[i]->Execute();
		}
		Unselect_All();
		S.Scouts = Scouts();
		Check(S.Scouts > 0, "the player's units scout");
		if (Scen->Theater == THEATER_BADLANDS) {
			int channel = 0;
			Map.Reset_Iterator();
			while (CellClass const * const cell = Map.Iterate()) channel += BadlandsFlood::Is_Channel_Cell(cell->CellID);
			DebugString("LivePlay test: %d cells of dry river\n", channel);
			Need(channel > 0, "a dry river to be flooded");
		}
		Build_Port();
		Check(Port() != nullptr, "a heliport with four pads");
		S.Start = Now();
		Push(Action::PLAY);
	}},

	// These steps are taken once for each mark.
	{1, [] {
		S.Idle = Editing() ? S.Idle + 1 : 0;
		if (S.Idle > 100) {
			Need(S.Leg > 0 && Decided(), "the battle goes on to the next mark, unless somebody has won");
			DebugString("LivePlay test: decided at frame %d, after %d marks\n", int(Frame), S.Leg);
			S.Next = 10;		// To the Reset at the end.
			return;
		}
		// The first mark is set while aircraft fly home to reload, the others in the middle of a vehicle's turn on the spot,
		// if one comes about soon.
		int const late = Frame - S.Frame - LONG_MARKS[S.Leg];
		if (late >= 0 && S.Leg == 0 && S.Flight.empty()) Send_Flight_Home();
		bool const ready = S.Leg == 0 ? late > 30 && On_Their_Way() > 1 : Turning() > 0;
		S.Next = late < 0 || (late < 400 && !ready) ? 0 : 1;
		if (!S.Next) return;
		if (S.Leg == 0) Check(On_Their_Way() > 1, "aircraft on their way to a pad each");
		DebugString("LivePlay test: %d buildings, %d vehicles, %d soldiers, %d aircraft, %d teams, %d scouts at frame %d\n",
			Buildings.Count(), Units.Count(), Infantry.Count(), Aircraft.Count(), Teams.Count(), Scouts(), int(Frame));
		for (int i = 0; i < Buildings.Count(); ++i) {		// A look at a base, for the stills.
			HouseClass const & owner = *Buildings[i]->House;
			if (owner.Class->IsMultiplayPassive || Buildings[i]->IsInLimbo) continue;
			Look(Buildings[i]->PositionCoord);
			break;
		}
		// The second mark lies in the middle of a flood, where there are any.
		if (S.Leg == 1 && Scen->Theater == THEATER_BADLANDS) {
			BadlandsFlood::Restore(BadlandsFlood::snapshot({BadlandsFlood::Phase::Closed, 30}));
		}
		Set_Mark();
	}},
	{1, [] {
		Await_Mark();
		if (!S.Next) return;
		S.Scouts = Scouts();
		if (S.Leg == 0) Check(S.Scouts > 0, "some still scout at the first mark");
	}},
	{3, [] {Still(("long-" + std::to_string(S.Leg + 1) + "-first").c_str());}},
	{LONG_TICKS, [] {Press(KN_SPACE);}},
	{8, Leave_Mark},
	{8, [] {
		Check(Scouts() == S.Scouts, "the scouts are out as they were");
		Back_At_Mark();
	}},
	{3, [] {Still(("long-" + std::to_string(S.Leg + 1) + "-again").c_str());}},
	{LONG_TICKS, [] {Press(KN_SPACE);}},
	{8, [] {
		Judge_Mark();
		if (S.Leg == 0) {
			DebugString("LivePlay test: %d of %d aircraft have reloaded\n", Reloaded(), int(S.Flight.size()));
			Check(Reloaded() > 1, "and the aircraft reload on their pads");
		}
		Push(Action::PLAY);
		if (++S.Leg < int(std::size(LONG_MARKS))) S.Next = -8;
	}},

	{30, [] {Press(KN_SPACE);}},
	{8, [] {Push(Action::RESET);}},
	{8, [] {
		Check(Frame == S.Frame && Same(S.Start, "the starting setup"), "the starting setup is still what it was");
		Check(Backend_Wait_Screenshots(5000), "stills saved");
		S.Leaving = true;
		Check(Queue_Exit() && PlayerAborts, "the editor can be left while time is held");
	}},
	{30, [] {Need(false, "the battle ends");}},
};


// Types into the save box as the player does, for the box has a loop of its own.
void CALLBACK Save_Box_Timer(HWND, UINT, UINT_PTR id, DWORD)
{
	S.DialogSeen = SpecialDialog == SDLG_MAP_SAVE;
	switch (++S.DialogCalls) {
	case 1: Still("logic-30-save-as"); return;
	case 2:		// By way of the window, as from a keyboard: two keys, then an accented letter and the rest as characters.
		for (int const key : {'B', 'R'}) {
			PostMessageW(MainWindow, WM_KEYDOWN, key, 1);
			PostMessageW(MainWindow, WM_KEYUP, key, 0xC0000001);
		}
		return;
	case 3: for (wchar_t const c : std::wstring_view(L"\u00FCcke")) PostMessageW(MainWindow, WM_CHAR, c, 1); return;
	case 4: Still("logic-31-save-as-typed"); return;
	default:
		KillTimer(nullptr, id);
		PostMessage(MainWindow, WM_KEYDOWN, VK_RETURN, 1);
		PostMessage(MainWindow, WM_KEYUP, VK_RETURN, 0xC0000001);
	}
}


std::string File_Bytes(std::string const & name)
{
	CCFileClass file(name.c_str());
	if (!file.Is_Available()) return "";
	std::string bytes(size_t(file.Size()), '\0');
	bytes.resize(size_t(std::max(0, int(file.Read(bytes.data(), int(bytes.size()))))));
	return bytes;
}


using Shooter = std::function<bool(char const *)>;


// Every tab with the item that has most to show, and what drawing the page costs.
void Tour(LogicPageClass & page, Shooter const & shoot)
{
	using MapLogic::Kind;
	struct Sight {
		Kind What;
		char const * Still;
	};
	for (Sight const & sight : {Sight{Kind::TRIGGER, "logic-10-triggers"}, Sight{Kind::TEAM, "logic-11-teams"},
		Sight{Kind::TASKFORCE, "logic-12-task-forces"}, Sight{Kind::SCRIPT, "logic-13-scripts"}, Sight{Kind::AI_TRIGGER, "logic-14-ai-triggers"},
		Sight{Kind::VARIABLE, "logic-15-variables"}, Sight{Kind::HOUSE, "logic-16-houses"}, Sight{Kind::WAYPOINT, "logic-17-waypoints"}}) {
		MapLogic::Map const map = MapSession::Map();
		std::string best;
		size_t most = 0;
		int rows = 0;
		for (MapLogic::Row const & row : map.List(sight.What)) {
			size_t weight = 1 + map.References(sight.What, row.Id).size();
			if (auto const trigger = sight.What == Kind::TRIGGER ? map.Get_Trigger(row.Id) : std::nullopt) weight += 4 * (trigger->Events.size() + trigger->Actions.size());
			if (auto const script = sight.What == Kind::SCRIPT ? map.Get_Script(row.Id) : std::nullopt) weight += 4 * script->Steps.size();
			if (weight > most) {
				most = weight;
				best = row.Id;
			}
			++rows;
		}
		page.Go_To(sight.What, best);
		for (int i = 0; i < 4; ++i) page.Step();
		DebugString("LivePlay logic: %s rows=%d item=%s page=%.2f ms\n", sight.Still, rows, best.c_str(), page.Holo_Shot_Passes(10, true));
		Check(shoot(sight.Still), "a still of the tab");
	}
	page.Go_To(Kind::TRIGGER, "");
}


// A trigger made with the page's own buttons and keys.
void Make(LogicPageClass & page, Shooter const & shoot)
{
	using MapLogic::Kind;
	constexpr int TAB = 1, NEW = 22, UNDO = 31, REDO = 32, NAME = 100, EVENTS = 120, EVENT_KIND = 121, ACTIONS = 130;
	Check(page.Shot_Click(TAB, 0) == -1, "the tab of the triggers");
	std::vector<MapLogic::Row> const before = MapSession::Map().List(Kind::TRIGGER);
	Check(page.Shot_Click(NEW, 0) == -1, "the button for a new trigger");
	std::vector<MapLogic::Row> after = MapSession::Map().List(Kind::TRIGGER);
	Need(after.size() == before.size() + 1, "makes one");
	for (MapLogic::Row const & row : after) {
		if (std::none_of(before.begin(), before.end(), [&](MapLogic::Row const & old) {return old.Id == row.Id;})) S.Made = row.Id;
	}
	page.Shot_Key(VK_BACK);			// The name is selected.
	page.Shot_Text("Br\xC3\xBC" "cke gesprengt");
	page.Shot_Key(VK_RETURN);
	auto trigger = MapSession::Map().Get_Trigger(S.Made);
	Need(trigger.has_value(), "the new trigger reads back");
	DebugString("LivePlay logic: made %s name='%s' house=%s\n", S.Made.c_str(), Shown_Name(trigger->Name).c_str(), trigger->House.c_str());
	Check(trigger->Name == "Br\xC3\xBC" "cke gesprengt", "its name is typed, umlaut and all");

	Check(page.Shot_Click(page.Shot_Line_Button(EVENTS, LogicPageClass::LINE_ADD), 0) == -1, "the button for another event");
	shoot("logic-20-event-kind");	// The list of the kinds of events is open.
	page.Shot_Text("elapsed time");
	shoot("logic-21-event-found");
	page.Shot_Key(VK_RETURN);
	trigger = MapSession::Map().Get_Trigger(S.Made);
	Check(trigger && trigger->Events.size() == 1 && trigger->Events[0].Id() == 13, "makes one of the kind that was typed");
	Check(page.Shot_Click(page.Shot_Line_Button(ACTIONS, LogicPageClass::LINE_ADD), 0) == -1, "the button for another action");
	page.Shot_Key(VK_ESCAPE);
	trigger = MapSession::Map().Get_Trigger(S.Made);
	Check(trigger && trigger->Actions.size() == 1, "makes one");
	shoot("logic-22-made");

	std::string const made = MapSession::Project().Text().Bytes();
	page.Shot_Click(UNDO, 0);
	Check(MapSession::Project().Text().Bytes() != made, "undo takes the last change back");
	page.Shot_Click(REDO, 0);
	Check(MapSession::Project().Text().Bytes() == made, "and redo brings it again");
}


// Free ground clear of existing waypoints and the top bar, so a click places a new waypoint.
Cell Free_Ground(Cell const & from)
{
	std::vector<MapLogic::Waypoint> const points = MapSession::Map().Waypoints();
	auto const far_from_waypoints = [&](Cell const & c) {
		for (MapLogic::Waypoint const & wp : points) {
			if (std::abs(wp.At.X - c.X) <= 2 && std::abs(wp.At.Y - c.Y) <= 2) return false;
		}
		return true;
	};
	Rect const & view = Tactical_Screen_Rect();
	for (bool strict : {true, false}) {
		for (int ring = 3; ring < 25; ++ring) {
			for (int y = -ring; y <= ring; ++y) {
				for (int x = -ring; x <= ring; ++x) {
					if (std::max(std::abs(x), std::abs(y)) != ring) continue;
					Cell const c(from.X + x, from.Y + y);
					if (strict ? !Open(c) : (!Map.In_Radar(c) || !Map.In_Local_Radar(c))) continue;
					if (!far_from_waypoints(c)) continue;
					Look(Map[c].Cell_Coord());
					Point2D const pt = Screen_Of(c);
					Box const bar = Bar_Bounds(true);
					if (pt.Y > bar.Y + bar.H + 8 && pt.Y < view.Y + view.Height - 8
						&& pt.X > view.X + 8 && pt.X < view.X + view.Width - 8) {
						return c;
					}
				}
			}
		}
	}
	return CELL_NONE;
}


int Waypoint_At_Cell(Cell const & c)
{
	for (MapLogic::Waypoint const & wp : MapSession::Map().Waypoints()) {
		if (wp.At.X == c.X && wp.At.Y == c.Y) return wp.Number;
	}
	return -1;
}


void Pick_Action_Map(LogicPageClass & page, Shooter const &)
{
	constexpr int ACTIONS = 130, ACTION_PARAM = 132;
	page.Go_To(MapLogic::Kind::TRIGGER, S.Made);
	for (int i = 0; i < 4; ++i) page.Step();
	Check(page.Shot_Click(page.Shot_Line_Button(ACTIONS, LogicPageClass::LINE_ADD), 0) == -1, "add action 17 for map pick");
	page.Shot_Text("reveal around waypoint");
	page.Shot_Key(VK_RETURN);
	auto const trig = MapSession::Map().Get_Trigger(S.Made);
	Need(trig && trig->Actions.size() >= 2 && trig->Actions.back().Id() == 17, "action 17 Reveal around waypoint is chosen");
	S.PickLine = int(trig->Actions.size()) - 1;
	Check(page.Shot_Current_Line(ACTIONS) == S.PickLine, "action 17 is the chosen line");
	for (int i = 0; i < 4; ++i) page.Step();
	int const map_btn = page.Shot_Value_Button(ACTION_PARAM, 0, 3);
	Need(map_btn >= 0, "action 17 shows its Map button");
	S.PickWaypoints = int(MapSession::Map().Waypoints().size());
	S.PickBefore = MapSession::Project().Text().Bytes();
	Check(page.Shot_Click(map_btn, 0) == 0, "action Map button closes the page to pick");
}


void Check_Action_Pick(LogicPageClass & page, Shooter const &)
{
	constexpr int UNDO = 31, ACTIONS = 130, ACTION_PARAM = 132;
	Check(page.Shot_Active_Tab() == 0 && page.Shot_Current_Id() == S.Made, "back on the new trigger after map pick");
	Check(page.Shot_Current_Line(ACTIONS) == S.PickLine, "back on action 17 after map pick");
	Check(page.Shot_Value_Button(ACTION_PARAM, 0, 3) >= 0, "action 17 waypoint field is still shown");
	page.Shot_Click(UNDO, 0);
	Check(MapSession::Project().Text().Bytes() == S.PickBefore, "one undo takes back both action 17 and the new waypoint");
	Check(int(MapSession::Map().Waypoints().size()) == S.PickWaypoints, "the new waypoint is gone after one undo");
}


void Pick_Script_Map(LogicPageClass & page, Shooter const &)
{
	using MapLogic::Kind;
	constexpr int TAB = 1, NEW = 22, SCRIPT_LINES = 101, SCRIPT_ACTION = 102, SCRIPT_PARAM = 110;
	Check(page.Shot_Click(TAB, 3) == -1, "the tab of the scripts");
	std::vector<MapLogic::Row> const before = MapSession::Map().List(Kind::SCRIPT);
	Check(page.Shot_Click(NEW, 0) == -1, "the button for a new script");
	std::vector<MapLogic::Row> const after = MapSession::Map().List(Kind::SCRIPT);
	Need(after.size() == before.size() + 1, "makes a script");
	S.PickScript.clear();
	for (MapLogic::Row const & row : after) {
		if (std::none_of(before.begin(), before.end(), [&](MapLogic::Row const & old) {return old.Id == row.Id;})) S.PickScript = row.Id;
	}
	Need(!S.PickScript.empty(), "new script has an id");
	Check(page.Shot_Click(page.Shot_Line_Button(SCRIPT_LINES, LogicPageClass::LINE_ADD), 0) == -1, "add first script step");
	Check(page.Shot_Click(page.Shot_Line_Button(SCRIPT_LINES, LogicPageClass::LINE_ADD), 0) == -1, "add second script step");
	Check(page.Shot_Click(SCRIPT_ACTION, 0) == -1, "open script action picker");
	page.Shot_Text("move to waypoint");
	page.Shot_Key(VK_RETURN);
	auto const sc = MapSession::Map().Get_Script(S.PickScript);
	Need(sc && sc->Steps.size() == 2 && sc->Steps[1].Id() == 3, "script step 2 is Move to waypoint");
	S.PickLine = 1;
	Check(page.Shot_Current_Line(SCRIPT_LINES) == S.PickLine, "script step 2 is the chosen line");
	for (int i = 0; i < 4; ++i) page.Step();
	int const map_btn = page.Shot_Value_Button(SCRIPT_PARAM, 0, 3);
	Need(map_btn >= 0, "script step shows its Map button");
	S.PickWaypoints = int(MapSession::Map().Waypoints().size());
	S.PickBefore = MapSession::Project().Text().Bytes();
	Check(page.Shot_Click(map_btn, 0) == 0, "script Map button closes the page to pick");
}


void Check_Script_Pick(LogicPageClass & page, Shooter const &)
{
	constexpr int UNDO = 31, SCRIPT_LINES = 101, SCRIPT_PARAM = 110;
	Check(page.Shot_Active_Tab() == 3 && page.Shot_Current_Id() == S.PickScript, "back on the script after map pick");
	Check(page.Shot_Current_Line(SCRIPT_LINES) == S.PickLine, "back on the same script step after map pick");
	Check(page.Shot_Value_Button(SCRIPT_PARAM, 0, 3) >= 0, "script step waypoint field is still shown");
	page.Shot_Click(UNDO, 0);
	Check(MapSession::Project().Text().Bytes() == S.PickBefore, "one undo takes back both the script step and the new waypoint");
	Check(int(MapSession::Map().Waypoints().size()) == S.PickWaypoints, "the script waypoint is gone after one undo");
}


// What the map editor adds to a map's scripting, in one battle: LivePlayLogic, on whatever map the run has.
Step const Logic[] = {
	{60, [] {
		S.Frame = Frame;
		Need(Editing() && MapSession::Is_Open(), "the map is open in the editor");
		Check(!MapSession::Is_Unsaved() && !MapSession::Is_Ahead_Of_Battle(), "with nothing changed");
		Check(Bar_In_Place(), "the bar stands at the top in the middle");
		for (Action id : {Action::SCRIPTING, Action::SAVE, Action::SAVE_AS}) Check(Can(id), "scripting and saving are offered");
		std::string why;
		Check(Map_Lists_Agree(MapSession::Map(), why), "the editor numbers the lists as the game does");
		if (!why.empty()) DebugString("LivePlay logic: lists: %s\n", why.c_str());
		S.RestartTriggers = Triggers.Count();
		S.SavedMap = MapSession::Project().Text().Bytes();
		DebugString("LivePlay logic: %s bytes=%d triggers=%d types=%d tags=%d\n", MapSession::File_Name().c_str(), int(S.SavedMap.size()),
			Triggers.Count(), TriggerTypes.Count(), Tags.Count());
		Still("logic-00-bar");
		Expect_Dialog(SDLG_SCRIPTING, "logic-01-page");
		Press(KN_F6);
	}},
	{8, [] {
		Check(S.DialogSeen && SpecialDialog == SDLG_NONE && Editing(), "F6 opens the page and Escape closes it");
		Need(Shot_Scripting(Tour), "the page opens");
	}},
	{8, [] {
		Check(Frame == S.Frame && !Is_Restart_Due() && MapSession::Project().Text().Bytes() == S.SavedMap, "looking changes nothing");
		S.RestartTriggers = TriggerTypes.Count();
		Need(Shot_Scripting(Make), "the page opens again");
	}},
	{8, [] {
		Need(!Is_Restart_Due() && Editing() && Frame == S.Frame, "the battle starts again from the edited map");
		Check(TriggerTypes.Count() == S.RestartTriggers + 1, "with the new trigger");
		Check(!MapSession::Is_Ahead_Of_Battle() && MapSession::Is_Unsaved(), "which is not saved yet");
		Still("logic-23-restarted");
		S.DialogCalls = 0;
		S.DialogSeen = false;
		SetTimer(nullptr, 0, 700, Save_Box_Timer);
		Press(KN_S | KN_CTRL_BIT | KN_SHIFT_BIT);
	}},

	// Saving.
	{8, [] {
		Check(S.DialogSeen && SpecialDialog == SDLG_NONE && Editing(), "the save box opens and closes");
		std::string const file = File_Bytes(MapSession::File_Name());
		DebugString("LivePlay logic: saved as %s, %d bytes\n", MapSession::File_Name().c_str(), int(file.size()));
		Need(MapSession::Is_Own_File() && !file.empty(), "the map is a file of the player's own");
		Check(!MapSession::Is_Unsaved() && file == MapSession::Project().Text().Bytes(), "and holds what the editor shows");
		Check(file.find("cke gesprengt") != std::string::npos, "with the new trigger in it");
		Check(MapSession::Project().Text().Get("Basic", "Name").value_or("") == "br\xFC" "cke", "under the name that was typed, each letter once");
		Check(!MapSession::Is_Ahead_Of_Battle() && Frame == S.Frame, "the battle stands as it was");
		Still("logic-32-saved");
		MapSession::Change("Rename trigger", [](MapLogic::Map & map) {map.Rename(MapLogic::Kind::TRIGGER, S.Made, "Second name");});
		Check(MapSession::Is_Unsaved(), "another change");
		Press(KN_S | KN_CTRL_BIT);
	}},
	{8, [] {
		std::string const file = File_Bytes(MapSession::File_Name());
		Check(!MapSession::Is_Unsaved() && file.find("Second name") != std::string::npos, "is saved without a question");
		Press(KN_SPACE);
	}},

	// A change made while the battle is under way waits for the next reset.
	{8, [] {
		Check(!MapSession::Is_Ahead_Of_Battle() && Frame == S.Frame && Editing(), "Play first takes the change into the battle");
		Press(KN_SPACE);
	}},
	{60, [] {Press(KN_SPACE);}},
	{5, [] {
		Need(Editing() && Frame > S.Frame, "held in the middle");
		S.Mark = Frame;
		MapSession::Change("Rename trigger", [](MapLogic::Map & map) {map.Rename(MapLogic::Kind::TRIGGER, S.Made, "Third name");});
		Scripting_Closed();
	}},
	{5, [] {
		Check(!Is_Restart_Due() && MapSession::Is_Ahead_Of_Battle() && Frame == S.Mark, "a change in the middle waits");
		Still("logic-40-reset-to-try");
		Press(KN_R | KN_CTRL_BIT);
	}},
	{8, [] {
		Need(Frame == S.Frame && Editing() && !MapSession::Is_Ahead_Of_Battle(), "Reset starts again with it");

		// A new waypoint by a click on the map.
		S.Signs = int(MapSession::Map().Waypoints().size());
		S.Spot = CELL_NONE;
		for (int i = 0; i < Feet.Count() && S.Spot == CELL_NONE; ++i) {
			if (Feet[i]->House == PlayerPtr && !Feet[i]->IsInLimbo) S.Spot = Staging(Feet[i]->PositionCoord.As_Cell());
		}
		for (int i = 0; i < Feet.Count() && S.Spot == CELL_NONE; ++i) {	// A crowded mission.
			Cell const at = Feet[i]->IsInLimbo ? CELL_NONE : Feet[i]->PositionCoord.As_Cell();
			if (at != CELL_NONE && Map.In_Radar(at) && Map.In_Radar(Cell(at.X + 2, at.Y))) S.Spot = at;
		}
		Need(S.Spot != CELL_NONE, "a place for a waypoint");
		Look(Map[S.Spot].Cell_Coord());
		MapSession::Request request;
		request.What = MapSession::Pick::WAYPOINT;
		request.Hint = "Click a place for the new waypoint.";
		MapSession::Pick_On_Map(request);
		Scripting_Closed();
	}},
	{5, [] {
		Need(Using_Tool() && Tool_In_Hand() == Tool::PICK, "the map waits for a click");
		Still("logic-41-pick-waypoint");
		Expect_Dialog(SDLG_SCRIPTING, "logic-42-picked");
		Click(Screen_Of(S.Spot));
	}},
	{12, [] {
		Check(S.DialogSeen, "the page comes back after the click");
		std::vector<MapLogic::Waypoint> const points = MapSession::Map().Waypoints();
		Check(int(points.size()) == S.Signs + 1, "a waypoint more");
		Check(std::any_of(points.begin(), points.end(), [](auto const & point) {return point.At.X == S.Spot.X && point.At.Y == S.Spot.Y;}),
			"where it was clicked");
		Check(!MapSession::Is_Ahead_Of_Battle() && Frame == S.Frame, "and the battle has it");

		// The cells of a tag.
		S.Pillars = int(MapSession::Map().Cell_Tags().size());
		std::vector<MapLogic::Tag> const tags = MapSession::Map().Tags_Of(S.Made);
		Need(!tags.empty(), "the new trigger has a tag");
		MapSession::Request request;
		request.What = MapSession::Pick::CELL_TAGS;
		request.Tag = tags[0].Id;
		request.Hint = "Click or drag over cells for this tag.";
		MapSession::Pick_On_Map(request);
		Scripting_Closed();
	}},
	{5, [] {Click(Screen_Of(S.Spot));}},
	{5, [] {Click(Screen_Of(Near(2, 0)));}},
	{5, [] {
		Check(int(MapSession::Map().Cell_Tags().size()) == S.Pillars + 2, "two cells get the tag");
		Still("logic-43-cell-tags");
		Click(Screen_Of(S.Spot));
	}},
	{5, [] {
		Check(int(MapSession::Map().Cell_Tags().size()) == S.Pillars + 1, "a second click takes it away");
		Expect_Dialog(SDLG_SCRIPTING, "logic-44-back-from-cells");
		Press(KN_ESC);
	}},
	{12, [] {
		Check(S.DialogSeen && !Using_Tool(), "Escape leads back to the page");
		Check(MapSession::Is_Unsaved(), "the last changes are not saved");

		// Map button on Action 17 ("Reveal around waypoint") of the new trigger -> free ground -> one undo.
		S.PickCell = Free_Ground(S.Spot);
		Need(S.PickCell != CELL_NONE, "free ground for action waypoint pick");
		Look(Map[S.PickCell].Cell_Coord());
		Need(Shot_Scripting(Pick_Action_Map), "page opens to pick action waypoint");
	}},
	{5, [] {
		Need(Using_Tool() && Tool_In_Hand() == Tool::PICK, "action map button waits for a click");
		Expect_Dialog(SDLG_SCRIPTING, "logic-46-action-picked");
		Click(Screen_Of(S.PickCell));
	}},
	{12, [] {
		Check(S.DialogSeen && !Using_Tool(), "the page comes back after action waypoint pick");
		int const wp = Waypoint_At_Cell(S.PickCell);
		Check(int(MapSession::Map().Waypoints().size()) == S.PickWaypoints + 1 && wp >= 0, "a new waypoint is placed on free ground");
		auto const trig = MapSession::Map().Get_Trigger(S.Made);
		Check(trig && S.PickLine >= 0 && S.PickLine < int(trig->Actions.size())
			&& trig->Actions[size_t(S.PickLine)].Id() == 17
			&& trig->Actions[size_t(S.PickLine)].Get(2) == std::to_string(wp)
			&& trig->Actions[size_t(S.PickLine)].Get(7) == MapValue::Waypoint_Letters(wp),
			"action 17 names the new waypoint");
		Need(Shot_Scripting(Check_Action_Pick), "page reopens on action 17 and undoes in one step");
	}},
	{8, [] {
		// Same for one step of a script ("Move to waypoint") -> free ground -> one undo.
		S.PickCell = Free_Ground(S.Spot);
		Need(S.PickCell != CELL_NONE, "free ground for script waypoint pick");
		Look(Map[S.PickCell].Cell_Coord());
		Need(Shot_Scripting(Pick_Script_Map), "page opens to pick script waypoint");
	}},
	{5, [] {
		Need(Using_Tool() && Tool_In_Hand() == Tool::PICK, "script map button waits for a click");
		Expect_Dialog(SDLG_SCRIPTING, "logic-47-script-picked");
		Click(Screen_Of(S.PickCell));
	}},
	{12, [] {
		Check(S.DialogSeen && !Using_Tool(), "the page comes back after script waypoint pick");
		int const wp = Waypoint_At_Cell(S.PickCell);
		Check(int(MapSession::Map().Waypoints().size()) == S.PickWaypoints + 1 && wp >= 0, "a new waypoint is placed for the script");
		auto const sc = MapSession::Map().Get_Script(S.PickScript);
		Check(sc && S.PickLine >= 0 && S.PickLine < int(sc->Steps.size())
			&& sc->Steps[size_t(S.PickLine)].Id() == 3
			&& sc->Steps[size_t(S.PickLine)].Get(1) == std::to_string(wp),
			"the script step names the new waypoint");
		Need(Shot_Scripting(Check_Script_Pick), "page reopens on the script step and undoes in one step");
	}},
	{8, [] {
		Expect_Dialog(SDLG_ABORT, "logic-45-leave");
		SpecialDialog = SDLG_ABORT;
	}},
	{8, [] {
		Check(S.DialogSeen && SpecialDialog == SDLG_NONE && Editing() && !PlayerAborts, "leaving asks about them and can be called off");
		S.Leaving = true;
		Queue_Exit();
	}},
	{30, [] {Need(false, "the battle ends");}},
};


void Walk_Player_Files(std::string const & folder, std::vector<PlayerFile> & out)
{
	if (folder.empty()) return;
	std::string base = folder;
	while (!base.empty() && (base.back() == '\\' || base.back() == '/')) base.pop_back();
	if (base.empty()) return;
	WIN32_FIND_DATAA data;
	HANDLE const handle = FindFirstFileA((base + "\\*").c_str(), &data);
	if (handle == INVALID_HANDLE_VALUE) return;
	do {
		if (strcmp(data.cFileName, ".") == 0 || strcmp(data.cFileName, "..") == 0) continue;
		std::string const path = base + "\\" + data.cFileName;
		if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
			Walk_Player_Files(path, out);
		} else {
			uint64_t const size = (uint64_t(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
			uint64_t const stamp = (uint64_t(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime;
			out.push_back({path, size, stamp});
		}
	} while (FindNextFileA(handle, &data));
	FindClose(handle);
}


std::vector<PlayerFile> Snapshot_Player_Files()
{
	std::vector<PlayerFile> files;
	Walk_Player_Files(Profiles.Root(), files);
	Walk_Player_Files(Profiles.Directory(), files);
	Walk_Player_Files(Profiles.Saves_Directory(), files);
	if (!Deployment_Saved_Games_Folder().empty()) {
		Walk_Player_Files(User_File_Write_Name(Deployment_Saved_Games_Folder().c_str()), files);
	}
	Walk_Player_Files(User_File_Write_Name("Saved Games"), files);
	std::sort(files.begin(), files.end(), [](PlayerFile const & a, PlayerFile const & b) {
		return _stricmp(a.Path.c_str(), b.Path.c_str()) < 0;
	});
	files.erase(std::unique(files.begin(), files.end(), [](PlayerFile const & a, PlayerFile const & b) {
		return _stricmp(a.Path.c_str(), b.Path.c_str()) == 0;
	}), files.end());
	return files;
}


bool Same_Player_Files(std::vector<PlayerFile> const & before, std::vector<PlayerFile> const & after)
{
	size_t i = 0, j = 0;
	bool same = true;
	while (i < before.size() || j < after.size()) {
		int const cmp = i == before.size() ? 1 : j == after.size() ? -1 : _stricmp(before[i].Path.c_str(), after[j].Path.c_str());
		if (cmp < 0) {
			DebugString("LivePlay test: player file removed: %s (size=%llu time=%llu)\n",
				before[i].Path.c_str(), static_cast<unsigned long long>(before[i].Size),
				static_cast<unsigned long long>(before[i].WriteTime));
			same = false;
			++i;
		} else if (cmp > 0) {
			DebugString("LivePlay test: player file added: %s (size=%llu time=%llu)\n",
				after[j].Path.c_str(), static_cast<unsigned long long>(after[j].Size),
				static_cast<unsigned long long>(after[j].WriteTime));
			same = false;
			++j;
		} else {
			if (before[i].Size != after[j].Size || before[i].WriteTime != after[j].WriteTime) {
				DebugString("LivePlay test: player file changed: %s (before size=%llu time=%llu, after size=%llu time=%llu)\n",
					after[j].Path.c_str(),
					static_cast<unsigned long long>(before[i].Size), static_cast<unsigned long long>(before[i].WriteTime),
					static_cast<unsigned long long>(after[j].Size), static_cast<unsigned long long>(after[j].WriteTime));
				same = false;
			}
			++i;
			++j;
		}
	}
	DebugString("LivePlay test: player files checked: before=%d after=%d unchanged=%d\n",
		int(before.size()), int(after.size()), int(same));
	return same;
}


// [Benchmark] HoloShotSet=mission: opens the first GDI mission from the MISSIONS tab, plays 300 ticks, marks, returns to
// the mark and to the start, restarts from the unchanged map text, leaves, and verifies that no player files changed.
Step const Mission[] = {
	{3, [] {
		S.Frame = Frame;
		Need(Editing() && Session.Type == GAME_NORMAL && Scen->Campaign == CAMPAIGN_NONE,
			"the mission opens held as a standalone mission");
		Check(!Scen->Special.IsShroud && !Special.IsShroud && PlayerPtr && PlayerPtr->IsVisionary, "shroud is away");
		Check(Bar_In_Place() && Sidebar_Is_Editors(), "the editor bar and sidebar are in place");
		Check(int(Palette_Sides().size()) == Houses.Count() && Palette_Side() == int(PlayerPtr->HeapID),
			"every mission house stands in the row of sides");
		Check(Palette_Type(0) != nullptr && Cheats::Match_Unrated(), "the palette offers units and the mission is unrated");
		S.NonFactionSide = -1;
		for (int side : Palette_Sides()) {
			HouseClass const * const h = side >= 0 && side < Houses.Count() ? Houses[side] : nullptr;
			if (!h || !h->Class) continue;
			if (h->ActLike != HOUSE_GOOD && h->ActLike != HOUSE_BAD
				&& h->Class->House != HOUSE_GOOD && h->Class->House != HOUSE_BAD
				&& Hud_Palette_Rect({Action::SIDE, side}).Is_Valid()) {
				S.NonFactionSide = side;
				break;
			}
		}
		S.Start = Now();
	}},
	{30, [] {
		Check(Frame == S.Frame, "no tick runs while the mission is held");
		Still("mission-01-held");
		if (S.NonFactionSide >= 0) Push(Action::SIDE, S.NonFactionSide);
	}},
	{5, [] {
		if (S.NonFactionSide >= 0) {
			Check(Palette_Side() == S.NonFactionSide && Palette_Type(0) != nullptr,
				"a non-GDI/non-Nod mission house gets a sensible catalog");
			Push(Action::SIDE, int(PlayerPtr->HeapID));
		}
	}},
	{5, [] {
		Check(Palette_Side() == int(PlayerPtr->HeapID), "back to the mission player side");
		Push(Action::PLAY);
	}},
	{300, [] {
		Still("mission-02-after-300");
		Push(Action::PLAY);
	}},
	{8, [] {
		Need(Editing() && Frame >= S.Frame + 300, "the mission plays 300 ticks and pauses via the bar");
		Check(Sidebar_Is_Editors() && Bar_In_Place(), "editor tools return after pause");
		Push(Action::BOOKMARK);
	}},
	{5, [] {
		Need(Can(Action::RESET) && !Can(Action::RETURN), "a mark is set in the mission");
		S.Mark = Frame;
		S.Marked = Now();
		S.Span = 150;
		S.Round = -1;
		Begin_Round();
	}},
	{150, [] {Push(Action::PLAY);}},
	{8, [] {
		Need(Editing() && Frame >= S.Mark + 150, "the mission runs on from the mark");
		Push(Action::RETURN);
	}},
	{8, [] {
		Check(Frame == S.Mark && Same(S.Marked, "mission back at mark"), "returning to the mark restores the mission");
		Begin_Round();
	}},
	{150, [] {Push(Action::PLAY);}},
	{8, [] {
		Judge_Rounds(2, "a mission repeat from the mark runs the same way");
		Push(Action::RESET);
	}},
	{8, [] {
		Check(Frame == S.Frame && Same(S.Start, "mission back at start"), "returning to start restores the mission");
		Need(Map_Text() != nullptr && !Map_Text()->empty(), "the mission keeps its map text");
		S.SavedMap = *Map_Text();
		S.RestartUnits = Units.Count();
		S.RestartSoldiers = Infantry.Count();
		S.RestartCredits = PlayerPtr->Available_Money();
		S.RestartTriggers = Triggers.Count();
		S.RestartRand = Peek_Random();
		Set_Map_Text(S.SavedMap);
	}},
	{5, [] {
		Need(!Is_Restart_Due() && Editing() && Frame == S.Frame && Restart_Note().empty(),
			"restarted mission from unchanged text");
		Check(!Scen->Special.IsShroud && !Special.IsShroud && PlayerPtr && PlayerPtr->IsVisionary,
			"shroud stays away after mission restart");
		Check(Units.Count() == S.RestartUnits && Infantry.Count() == S.RestartSoldiers,
			"same unit counts after unchanged mission restart");
		Check(PlayerPtr->Available_Money() == S.RestartCredits && Triggers.Count() == S.RestartTriggers,
			"same credits and triggers after unchanged mission restart");
		Check(Peek_Random() == S.RestartRand && Same(S.Start, "mission after unchanged restart"),
			"unchanged mission restart matches the starting state");
		S.Span = 60;
		S.Round = -1;
		Begin_Round();
	}},
	{60, [] {Push(Action::PLAY);}},
	{8, [] {
		Need(Editing() && Frame >= S.Frame + 60, "paused after 60 ticks of the restarted mission");
		Set_Map_Text(S.SavedMap);
	}},
	{5, [] {
		Need(!Is_Restart_Due() && Editing() && Frame == S.Frame && Restart_Note().empty(),
			"restarted mission a second time after time ran");
		Check(Same(S.Start, "mission after second restart"), "second restart matches the starting state");
		Begin_Round();
	}},
	{60, [] {Push(Action::PLAY);}},
	{8, [] {
		Judge_Rounds(2, "a mission repeats identically across restarts");
		Check(Backend_Wait_Screenshots(5000), "mission stills saved");
		S.Leaving = true;
		Check(Queue_Exit() && PlayerAborts, "the mission editor can be left while time is held");
	}},
	{30, [] {Need(false, "the mission ends");}},
};


// Types a new map name into the Save As box for the Ground test.
void CALLBACK Save_Ground_Timer(HWND, UINT, UINT_PTR id, DWORD)
{
	S.DialogSeen = SpecialDialog == SDLG_MAP_SAVE;
	switch (++S.DialogCalls) {
	case 1:
		return;
	case 2:
		for (wchar_t const c : std::wstring_view(L"GroundTest")) PostMessageW(MainWindow, WM_CHAR, c, 1);
		return;
	case 3:
		Still("ground-55-save-as");
		return;
	default:
		KillTimer(nullptr, id);
		PostMessage(MainWindow, WM_KEYDOWN, VK_RETURN, 1);
		PostMessage(MainWindow, WM_KEYUP, VK_RETURN, 0xC0000001);
	}
}


int Find_Ground_Card(Ground::CardKind kind, int choice_id)
{
	for (int slot = 0; Hud_Palette_Rect({Action::CARD, slot}).Is_Valid(); ++slot) {
		Ground::CardInfo info;
		if (Ground::Card_At(slot, true, info) && info.Kind == kind && (choice_id < 0 || info.ChoiceId == choice_id)) {
			return slot;
		}
	}
	Need(false, "ground card is on the page");
	return 0;
}


bool Contains_NoCase(std::string_view haystack, std::string_view needle)
{
	if (needle.empty()) return true;
	if (needle.size() > haystack.size()) return false;
	for (size_t i = 0; i + needle.size() <= haystack.size(); ++i) {
		if (Compare_NoCase(haystack.substr(i, needle.size()), needle) == 0) return true;
	}
	return false;
}


int Try_Find_Ground_Card_For_Set(Ground::CardKind kind, char const * set_key, char const * name_hint, int * out_choice_id = nullptr)
{
	LandPlan::Book const & book = LandPlan::Game_Book();
	LandPlan::TileSet const * const ts = (set_key != nullptr && set_key[0] != '\0') ? book.Set(set_key) : nullptr;
	int fallback = -1;
	int fallback_id = -1;
	int first_of_kind = -1;
	int first_id = -1;
	for (int slot = 0; Hud_Palette_Rect({Action::CARD, slot}).Is_Valid(); ++slot) {
		Ground::CardInfo info;
		if (!Ground::Card_At(slot, true, info) || info.Kind != kind) continue;
		if (first_of_kind < 0) {
			first_of_kind = slot;
			first_id = info.ChoiceId;
		}
		if (ts != nullptr && info.Tile >= ts->First && info.Tile < ts->First + ts->Count) {
			if (out_choice_id != nullptr) *out_choice_id = info.ChoiceId;
			return slot;
		}
		if (fallback < 0 && name_hint != nullptr && name_hint[0] != '\0' && Contains_NoCase(info.Name, name_hint)) {
			fallback = slot;
			fallback_id = info.ChoiceId;
		}
	}
	if (fallback >= 0) {
		if (out_choice_id != nullptr) *out_choice_id = fallback_id;
		return fallback;
	}
	if (name_hint == nullptr && set_key == nullptr && first_of_kind >= 0) {
		if (out_choice_id != nullptr) *out_choice_id = first_id;
		return first_of_kind;
	}
	return -1;
}


int Find_Ground_Card_For_Set(Ground::CardKind kind, char const * set_key, char const * name_hint, int * out_choice_id = nullptr)
{
	int const slot = Try_Find_Ground_Card_For_Set(kind, set_key, name_hint, out_choice_id);
	if (slot >= 0) return slot;
	int const any_slot = Try_Find_Ground_Card_For_Set(kind, nullptr, nullptr, out_choice_id);
	if (any_slot >= 0) return any_slot;
	Need(false, "ground brush card is on the page");
	return 0;
}


Cell Mid_Cell(Cell const & a, Cell const & b)
{
	return Cell((a.X + b.X) / 2, (a.Y + b.Y) / 2);
}


void Hover_Cell(Cell const & c)
{
	S.G_Hover = Screen_Of(c);
	Ground::Set_Test_Pointer(&S.G_Hover);
}


void Click_Bar_Option(BarAction action, int value = 0)
{
	Box const b = Editor_Bar_Option_Bounds(action, value);
	Need(b.W > 0 && b.H > 0, "editor bottom bar shows the option button");
	Click(Point2D(b.X + b.W / 2, b.Y + b.H / 2));
}


bool Time_Drag_Cells(char const * label, std::vector<Cell> const & cells)
{
	double total_ms = 0.0, max_ms = 0.0;
	int moved = 0;
	std::string msg;
	for (Cell const & c : cells) {
		Hover_Cell(c);
		double const t0 = Now_Ms();
		Ground::Drag_Move(c, msg);
		double const dt = Now_Ms() - t0;
		total_ms += dt;
		if (dt > max_ms) max_ms = dt;
		++moved;
	}
	double const avg_ms = moved > 0 ? (total_ms / double(moved)) : 99.0;
	DebugString("LivePlay ground: drag-move %s %d cells avg=%.3f ms max=%.3f ms\n", label, moved, avg_ms, max_ms);
	return moved > 0 && avg_ms < 4.0;
}


bool Is_Sand_Or_Lat(int tile, LandPlan::Book const & book)
{
	if (LandPlan::TileSet const * ts = book.Set("SandTile")) {
		if (tile >= ts->First && tile < ts->First + ts->Count) return true;
	}
	if (LandPlan::TileSet const * ts = book.Set("ClearToSandLat")) {
		if (tile >= ts->First && tile < ts->First + ts->Count) return true;
	}
	return false;
}


bool Is_Water_Tile(int tile, LandPlan::Book const & book)
{
	if (tile == MapLand::TILE_NONE) return true;
	if (LandPlan::TileSet const * ts = book.Set("WaterSet")) {
		if (tile >= ts->First && tile < ts->First + ts->Count) return true;
	}
	return false;
}


Cell Find_Low_Bridge_Cell(Cell const & around)
{
	MapLand::Land const * land = Ground::Current_Land();
	if (!land) return around;
	for (int r = 0; r <= 3; ++r) {
		for (int dy = -r; dy <= r; ++dy) {
			for (int dx = -r; dx <= r; ++dx) {
				MapLand::Cell const * c = land->Get(around.X + dx, around.Y + dy);
				if (c && c->Overlay != MapLand::OVERLAY_NONE
					&& Overlay_Is_Any_Low_Bridge(static_cast<OverlayType>(c->Overlay))) {
					return Cell(around.X + dx, around.Y + dy);
				}
			}
		}
	}
	return around;
}


Cell Find_Mouth_Tunnel_Cell(Cell const & around)
{
	MapLand::Land const * land = Ground::Current_Land();
	if (!land) return around;
	LandPlan::Book const & book = LandPlan::Game_Book();
	for (int r = 0; r <= 4; ++r) {
		for (int dy = -r; dy <= r; ++dy) {
			for (int dx = -r; dx <= r; ++dx) {
				MapLand::Cell const * c = land->Get(around.X + dx, around.Y + dy);
				if (!c || c->Tile == MapLand::TILE_NONE) continue;
				LandPlan::TileShape const & ts = book.Shape(c->Tile);
				if (ts.Exists() && c->SubTile < ts.Subs.size()
					&& ts.Subs[c->SubTile].Present && ts.Subs[c->SubTile].Kind == LandPlan::Ground::TUNNEL) {
					return Cell(around.X + dx, around.Y + dy);
				}
			}
		}
	}
	return around;
}


bool Has_Map_Object_At(Cell const & c)
{
	for (MapLogic::MapObject const & mo : MapSession::Map().Objects()) {
		if (mo.At.X == c.X && mo.At.Y == c.Y) return true;
	}
	return false;
}


int Terrain_Tree_Count()
{
	int count = 0;
	for (MapLogic::MapObject const & mo : MapSession::Map().Objects()) {
		if (Compare_NoCase(mo.Section, "Terrain") == 0) ++count;
	}
	return count;
}


// Types -8 into Left on the Map Size page, captures a still, then presses CHANGE SIZE.
void CALLBACK Map_Size_Timer(HWND, UINT, UINT_PTR id, DWORD)
{
	S.DialogSeen = S.DialogSeen || (SpecialDialog == SDLG_MAP_SIZE);
	auto tap = [](UINT vk) {
		PostMessage(MainWindow, WM_KEYDOWN, vk, 1);
		PostMessage(MainWindow, WM_KEYUP, vk, 0xC0000001);
	};
	switch (++S.DialogCalls) {
	case 1:
		return;
	case 2:
		PostMessageW(MainWindow, WM_CHAR, L'-', 1);
		PostMessageW(MainWindow, WM_CHAR, L'8', 1);
		tap(VK_TAB);
		return;
	case 3:
		Still("ground-70-map-size");
		return;
	case 4:
		for (int i = 0; i < 8; ++i) tap(VK_TAB);
		return;
	default:
		KillTimer(nullptr, id);
		tap(VK_RETURN);
	}
}


bool Has_Player_Titan_Near(Cell const & target, int radius)
{
	for (int i = 0; i < Units.Count(); ++i) {
		UnitClass const * const u = Units[i];
		if (!u || !u->IsActive || u->IsInLimbo || u->House != PlayerPtr) continue;
		if (stricmp(u->TClass->Name(), "MMCH") != 0) continue;
		Cell const c = u->PositionCoord.As_Cell();
		if (std::abs(c.X - target.X) <= radius && std::abs(c.Y - target.Y) <= radius) return true;
	}
	return false;
}


// [Benchmark] LivePlayGround on G_CANYON.MAP: first tile book timing, one piece of each kind by real mouse clicks,
// hover mouse-move timing, undo & redo of each, area copy with PgUp height, hand-placed unit refusal, save under
// a new name, Play with restart timing and MapLive::Same_Ground, tank over bridge & up ramp, and Map Size with undo/redo.
Step const GroundScript[] = {
	{60, [] {
		S.Frame = Frame;
		S.Units = Units.Count();
		Need(Editing() && MapSession::Is_Open(), "G_CANYON opens held with map text");
		Check(Bar_In_Place() && Sidebar_Is_Editors(), "bar and sidebar are ready");
		Need(Hud_Palette_Rect({Action::TAB, GROUND_TAB}).Is_Valid(), "the fifth Ground tab stands in the sidebar");
		double const t0 = Now_Ms();
		LandPlan::Book const & book = LandPlan::Game_Book();
		double const t1 = Now_Ms();
		LandBrush::Book const & bbook = LandBrush::Game_Brush_Book();
		double const t2 = Now_Ms();
		DebugString("LivePlay ground: first tile book built in %.2f ms (sets=%d shapes=%d); first brush book built in %.2f ms (meta=%d cliffs=%d shores=%d)\n",
			t1 - t0, int(book.Sets.size()), int(book.Shapes.size()),
			t2 - t1, int(bbook.Sets.size()), int(bbook.Cliffs.size()), int(bbook.Shores.size()));
		Check(!book.Sets.empty() && !book.Shapes.empty(), "first opening of the tile book succeeds");
		Check(!bbook.Sets.empty() && !bbook.Cliffs.empty() && !bbook.Shores.empty(), "first opening of the brush book succeeds");
		Push(Action::TAB, GROUND_TAB);
	}},
	{6, [] {
		Need(Palette_Tab() == GROUND_TAB, "clicking the Ground tab opens it");
		for (int k = 0; k < int(GroundKind::COUNT); ++k) {
			Check(Hud_Palette_Rect({Action::SIDE, k}).Is_Valid(), "each ground kind stands in the kind row");
		}
		Rect const k0 = Hud_Palette_Rect({Action::SIDE, 0});
		Rect const k4 = Hud_Palette_Rect({Action::SIDE, 4});
		Rect const k5 = Hud_Palette_Rect({Action::SIDE, 5});
		Rect const k8 = Hud_Palette_Rect({Action::SIDE, 8});
		Check(k0.Y == k4.Y && k5.Y > k0.Y && k5.Y == k8.Y, "nine ground kinds wrap cleanly into 5 + 4 rows");
		Check(!Can(Action::MOVE) && Can(Action::COPY) && Can(Action::REMOVE) && !Can(Action::UNDO),
			"ground tab mode buttons have expected permissions");
		Check(Editor_Bar_Shown() && Editor_Bar_Battle_Count() == 0,
			"editor bottom bar replaces battle controls while held");
		Still("ground-00-tab");

		// Verified G_CANYON Step 4 targets (all disjoint from Step 5 and safe from Left=-8 resize cut).
		S.G_TileA = Cell(193, 124);
		S.G_TileB = Cell(197, 124);
		S.G_WaterA = Cell(193, 114);
		S.G_WaterB = Cell(196, 114);
		S.G_CancelA = Cell(193, 127);
		S.G_CancelB = Cell(195, 127);
		S.G_HeightA = Cell(173, 121);
		S.G_HeightB = Cell(176, 121);
		S.G_LowerA = Cell(173, 126);
		S.G_LowerB = Cell(176, 126);
		S.G_FlatRef = Cell(171, 121);
		S.G_CliffRefuse = Cell(115, 141);
		S.G_CliffA = Cell(96, 188);
		S.G_CliffB = Cell(100, 188);
		S.G_CliffC = Cell(100, 192);
		S.G_CliffD = Cell(96, 192);
		S.G_CliffMid = Cell(98, 190);
		S.G_OpenCliffA = Cell(146, 146);
		S.G_OpenCliffB = Cell(148, 146);
		S.G_OpenJoinEnd = Cell(148, 146);
		S.G_OpenJoinTo = Cell(151, 146);
		S.G_ShoreA = Cell(201, 124);
		S.G_ShoreB = Cell(205, 124);
		S.G_ShoreC = Cell(205, 128);
		S.G_ShoreD = Cell(201, 128);
		S.G_ShoreMid = Cell(203, 126);
		S.G_WaterCliffA = Cell(94, 151);
		S.G_WaterCliffB = Cell(98, 151);

		// Verified G_CANYON Step 5 targets (disjoint, inside LocalSize, connected bridge -> ramp).
		S.G_RoadA = Cell(160, 60);
		S.G_RoadB = Cell(168, 60);
		S.G_RampAt = Cell(114, 126);
		S.G_RampLow = Cell(115, 125);
		S.G_RampHigh = Cell(115, 131);
		S.G_BridgeChoice = 8;		// Low bridge (2 lanes) across the canyon river.
		S.G_BridgeA = Cell(102, 119);
		S.G_BridgeB = Cell(102, 131);
		S.G_BridgeStart = Cell(103, 117);
		S.G_BridgeEnd = Cell(104, 133);
		S.G_MouthA = Cell(138, 64);
		S.G_MouthB = Cell(136, 74);
		S.G_AreaA = Cell(136, 40);
		S.G_AreaB = Cell(138, 42);
		S.G_AreaPaste = Cell(145, 41);

		// Capture the editor bar with nothing in hand and nothing selected (cell readout under pointer).
		Unselect_All();
		Look(Map[S.G_TileA].Cell_Coord());
		Hover_Cell(S.G_TileA);
	}},
	{4, [] {
		Check(!Using_Tool() && Editor_Bar_Options().empty(), "nothing in hand leaves option area empty");
		Still("bar-01-empty");
		Ground::Set_Test_Pointer(nullptr);
		Push(Action::SIDE, int(GroundKind::TILES));
	}},

	// 0a. Tiles: dragged Sand + Auto-LAT (2x2), 1-step Undo/Redo, Flood Fill (F), dragged Water, and mid-drag Esc cancel.
	{5, [] {
		Push(Action::CARD, Find_Ground_Card_For_Set(Ground::CardKind::TILE_GROUND, "SandTile", "Sand"));
	}},
	{5, [] {
		Need(Using_Tool() && Tool_In_Hand() == Tool::GROUND && Ground::Supports_Drag(), "Sand brush arms draggable ground tool");
		bool warn = false;
		std::string const adv = Ground::Advice(warn);
		Check(adv.find("[ / ]") == std::string::npos && adv.find("F:") == std::string::npos,
			"top advice line omits keys that have bottom-bar buttons");
		Still("bar-02-tiles");
		Click_Bar_Option(BarAction::BRUSH_SIZE, 2);		// Real click on size 2 button.
	}},
	{4, [] {
		Check(Ground::Brush_Size() == 2, "clicking size 2 on bottom bar sets 2x2 brush");
		Press(KN_LBRACKET);
	}},
	{4, [] {
		Check(Ground::Brush_Size() == 1, "[ steps brush size back to 1x1");
		Press(KN_RBRACKET);
	}},
	{4, [] {
		Check(Ground::Brush_Size() == 2, "] matches bottom bar size 2 button");
		Look(Map[Mid_Cell(S.G_TileA, S.G_TileB)].Cell_Coord());
		Hover_Cell(S.G_TileA);
	}},
	{4, [] {
		Still("ground-01-tiles-before");
		S.G_Before = MapSession::Project().Text().Bytes();
		Mouse(WM_LBUTTONDOWN, Screen_Of(S.G_TileA));
	}},
	{3, [] {
		Need(Ground::Is_Dragging(), "LMB press starts Sand drag stroke");
		Check(MapSession::Project().Text().Bytes() == S.G_Before, "drag stroke holds map text commit until mouse-up");
		bool const fast = Time_Drag_Cells("sand", {Cell(194, 124), Cell(195, 124), Cell(196, 124), S.G_TileB});
		Check(fast, "Sand drag moves stay under 4 ms");
		Mouse(WM_LBUTTONUP, Screen_Of(S.G_TileB));
	}},
	{5, [] {
		Ground::Set_Test_Pointer(nullptr);
		S.G_After = MapSession::Project().Text().Bytes();
		Need(!Ground::Is_Dragging() && S.G_After != S.G_Before && Can(Action::UNDO), "dragged Sand commits once on release");
		MapLand::Land const * land = Ground::Current_Land();
		LandPlan::Book const & book = LandPlan::Game_Book();
		int sand_count = 0, lat_count = 0;
		LandPlan::TileSet const * const lat_ts = book.Set("ClearToSandLat");
		if (land) {
			for (int y = 122; y <= 126; ++y) {
				for (int x = 191; x <= 199; ++x) {
					if (MapLand::Cell const * c = land->Get(x, y)) {
						if (Is_Sand_Or_Lat(c->Tile, book)) ++sand_count;
						if (lat_ts && c->Tile >= lat_ts->First && c->Tile < lat_ts->First + lat_ts->Count) ++lat_count;
					}
				}
			}
		}
		Check(sand_count >= 8 && lat_count > 0, "dragged Sand stamps ground with Auto-LAT transitions");
		Still("ground-02-tiles-sand-after");
		Push(Action::UNDO);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_Before, "dragged Sand undoes in one step");
		Press(KN_Y | KN_CTRL_BIT);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_After, "dragged Sand redoes cleanly");
		int const fill_slot = Try_Find_Ground_Card_For_Set(Ground::CardKind::TILE_GROUND, "GreenTile", "Green");
		Push(Action::CARD, fill_slot >= 0 ? fill_slot : Find_Ground_Card_For_Set(Ground::CardKind::TILE_GROUND, "RoughTile", "Rough"));
	}},
	{5, [] {
		Check(!Ground::Is_Tile_Fill(), "Fill starts off on fresh Tile brush");
		Click_Bar_Option(BarAction::TILE_FILL);		// Real click on Fill button.
	}},
	{4, [] {
		Check(Ground::Is_Tile_Fill() && !Ground::Supports_Drag(), "clicking Fill on bottom bar toggles Fill on");
		Press(KN_F);
	}},
	{4, [] {
		Check(!Ground::Is_Tile_Fill(), "F toggles Fill off matching bottom bar button");
		Click_Bar_Option(BarAction::TILE_FILL);
	}},
	{4, [] {
		Check(Ground::Is_Tile_Fill() && !Ground::Supports_Drag(), "bottom bar Fill button arms flood fill");
		Hover_Cell(Mid_Cell(S.G_TileA, S.G_TileB));
	}},
	{4, [] {
		Still("ground-03-fill-before");
		S.G_Before = MapSession::Project().Text().Bytes();
		Click(Screen_Of(Mid_Cell(S.G_TileA, S.G_TileB)));
	}},
	{5, [] {
		Ground::Set_Test_Pointer(nullptr);
		S.G_After = MapSession::Project().Text().Bytes();
		Need(S.G_After != S.G_Before, "Tile Fill repaints bounded Sand patch in one step");
		Still("ground-04-fill-after");
		Push(Action::UNDO);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_Before, "Tile Fill undo restores Sand patch");
		Press(KN_Y | KN_CTRL_BIT);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_After, "Tile Fill redo restores filled patch");
		Push(Action::CARD, Find_Ground_Card_For_Set(Ground::CardKind::TILE_GROUND, "WaterSet", "Water"));
	}},
	{5, [] {
		Look(Map[Mid_Cell(S.G_WaterA, S.G_WaterB)].Cell_Coord());
		Hover_Cell(S.G_WaterA);
		S.G_Before = MapSession::Project().Text().Bytes();
		Mouse(WM_LBUTTONDOWN, Screen_Of(S.G_WaterA));
	}},
	{3, [] {
		Need(Ground::Is_Dragging(), "LMB press starts Water drag stroke");
		bool const fast = Time_Drag_Cells("water", {Cell(194, 114), Cell(195, 114), S.G_WaterB});
		Check(fast, "Water drag moves stay under 4 ms with deferred GPU rebuild");
		Mouse(WM_LBUTTONUP, Screen_Of(S.G_WaterB));
	}},
	{5, [] {
		Ground::Set_Test_Pointer(nullptr);
		S.G_After = MapSession::Project().Text().Bytes();
		Need(!Ground::Is_Dragging() && S.G_After != S.G_Before, "dragged Water commits once on release");
		MapLand::Land const * land = Ground::Current_Land();
		MapLand::Cell const * wc = land ? land->Get(195, 114) : nullptr;
		Check(wc != nullptr && Is_Water_Tile(wc->Tile, LandPlan::Game_Book()), "dragged Water places water tiles");
		Still("ground-05-water-after");
		Push(Action::UNDO);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_Before, "dragged Water undoes in one step");
		Press(KN_Y | KN_CTRL_BIT);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_After, "dragged Water redoes cleanly");
		// Mid-drag Esc cancel must revert MapLive cleanly and leave map text untouched.
		Push(Action::CARD, Find_Ground_Card_For_Set(Ground::CardKind::TILE_GROUND, "SandTile", "Sand"));
	}},
	{5, [] {
		Look(Map[Mid_Cell(S.G_CancelA, S.G_CancelB)].Cell_Coord());
		S.G_Before = MapSession::Project().Text().Bytes();
		S.G_OrigTile = int(Map[S.G_CancelA].ITType);
		Hover_Cell(S.G_CancelA);
		Mouse(WM_LBUTTONDOWN, Screen_Of(S.G_CancelA));
	}},
	{3, [] {
		Need(Ground::Is_Dragging(), "cancel-test drag starts");
		Hover_Cell(S.G_CancelB);
	}},
	{3, [] {
		Press(KN_ESC);
	}},
	{5, [] {
		Mouse(WM_LBUTTONUP, Screen_Of(S.G_CancelB));
		Ground::Set_Test_Pointer(nullptr);
		Check(!Ground::Is_Dragging() && !Using_Tool(), "Esc mid-drag cancels stroke and drops tool");
		Check(MapSession::Project().Text().Bytes() == S.G_Before && int(Map[S.G_CancelA].ITType) == S.G_OrigTile,
			"Esc mid-drag reverts MapLive and leaves map text unchanged");
	}},

	// 0b. Height: dragged Raise, Lower, Flatten (1-step Undo/Redo each, < 4 ms drag-move) + standing-cliff refusal.
	{5, [] {Push(Action::SIDE, int(GroundKind::HEIGHT));}},
	{5, [] {Push(Action::CARD, Find_Ground_Card(Ground::CardKind::HEIGHT, int(LandBrush::HeightOp::RAISE)));}},
	{5, [] {
		Check(Editor_Bar_Option_Bounds(BarAction::TILE_FILL).W == 0, "Height shows brush sizes only, no Fill");
		Click_Bar_Option(BarAction::BRUSH_SIZE, 3);
	}},
	{4, [] {
		Check(Ground::Brush_Size() == 3, "Height bottom bar size 3 sets 3x3 brush");
		Click_Bar_Option(BarAction::BRUSH_SIZE, 2);
	}},
	{4, [] {
		Check(Ground::Brush_Size() == 2, "Height bottom bar size 2 sets 2x2 brush");
		Look(Map[Mid_Cell(S.G_HeightA, S.G_HeightB)].Cell_Coord());
		Hover_Cell(S.G_HeightA);
	}},
	{4, [] {
		Still("ground-06-height-before");
		S.G_Before = MapSession::Project().Text().Bytes();
		Mouse(WM_LBUTTONDOWN, Screen_Of(S.G_HeightA));
	}},
	{3, [] {
		Need(Ground::Is_Dragging(), "LMB press starts Height Raise drag");
		bool const fast = Time_Drag_Cells("height-raise", {Cell(174, 121), Cell(175, 121), S.G_HeightB});
		Check(fast, "Height Raise drag moves stay under 4 ms");
		Mouse(WM_LBUTTONUP, Screen_Of(S.G_HeightB));
	}},
	{5, [] {
		Ground::Set_Test_Pointer(nullptr);
		S.G_After = MapSession::Project().Text().Bytes();
		Need(!Ground::Is_Dragging() && S.G_After != S.G_Before, "dragged Height Raise commits once on release");
		MapLand::Land const * land = Ground::Current_Land();
		MapLand::Cell const * raised = land ? land->Get(174, 121) : nullptr;
		Check(raised != nullptr && raised->Height == 11, "dragged Raise steps every touched cell by +1 without double-spiking");
		Push(Action::UNDO);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_Before, "Height Raise undoes in one step");
		Press(KN_Y | KN_CTRL_BIT);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_After, "Height Raise redoes cleanly");
		Push(Action::CARD, Find_Ground_Card(Ground::CardKind::HEIGHT, int(LandBrush::HeightOp::LOWER)));
	}},
	{5, [] {
		Look(Map[Mid_Cell(S.G_LowerA, S.G_LowerB)].Cell_Coord());
		S.G_Before = MapSession::Project().Text().Bytes();
		Hover_Cell(S.G_LowerA);
		Mouse(WM_LBUTTONDOWN, Screen_Of(S.G_LowerA));
	}},
	{3, [] {
		Need(Ground::Is_Dragging(), "LMB press starts Height Lower drag");
		bool const fast = Time_Drag_Cells("height-lower", {Cell(174, 126), Cell(175, 126), S.G_LowerB});
		Check(fast, "Height Lower drag moves stay under 4 ms");
		Mouse(WM_LBUTTONUP, Screen_Of(S.G_LowerB));
	}},
	{5, [] {
		Ground::Set_Test_Pointer(nullptr);
		S.G_After = MapSession::Project().Text().Bytes();
		Need(!Ground::Is_Dragging() && S.G_After != S.G_Before, "dragged Height Lower commits once on release");
		MapLand::Land const * land = Ground::Current_Land();
		MapLand::Cell const * lowered = land ? land->Get(174, 126) : nullptr;
		Check(lowered != nullptr && lowered->Height == 9, "dragged Lower steps touched cells down by 1");
		Still("ground-07-height-after");
		Push(Action::UNDO);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_Before, "Height Lower undoes in one step");
		Press(KN_Y | KN_CTRL_BIT);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_After, "Height Lower redoes cleanly");
		Push(Action::CARD, Find_Ground_Card(Ground::CardKind::HEIGHT, int(LandBrush::HeightOp::FLATTEN)));
	}},
	{5, [] {
		Look(Map[Mid_Cell(S.G_FlatRef, S.G_HeightB)].Cell_Coord());
		S.G_Before = MapSession::Project().Text().Bytes();
		Hover_Cell(S.G_FlatRef);
		Mouse(WM_LBUTTONDOWN, Screen_Of(S.G_FlatRef));
	}},
	{3, [] {
		Need(Ground::Is_Dragging(), "LMB press starts Flatten drag at height 10");
		bool const fast = Time_Drag_Cells("height-flatten", {Cell(172, 121), S.G_HeightA, Cell(174, 121), Cell(175, 121), S.G_HeightB});
		Check(fast, "Height Flatten drag moves stay under 4 ms");
		Mouse(WM_LBUTTONUP, Screen_Of(S.G_HeightB));
	}},
	{5, [] {
		Ground::Set_Test_Pointer(nullptr);
		S.G_After = MapSession::Project().Text().Bytes();
		Need(!Ground::Is_Dragging() && S.G_After != S.G_Before, "dragged Flatten commits once on release");
		MapLand::Land const * land = Ground::Current_Land();
		MapLand::Cell const * flat = land ? land->Get(174, 121) : nullptr;
		Check(flat != nullptr && flat->Height == 10, "Flatten levels raised ridge back to sampled height 10");
		Still("ground-08-flatten-after");
		Push(Action::UNDO);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_Before, "Height Flatten undoes in one step");
		Press(KN_Y | KN_CTRL_BIT);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_After, "Height Flatten redoes cleanly");
		// Standing-cliff refusal check.
		Push(Action::CARD, Find_Ground_Card(Ground::CardKind::HEIGHT, int(LandBrush::HeightOp::RAISE)));
	}},
	{5, [] {
		Look(Map[S.G_CliffRefuse].Cell_Coord());
		S.G_Before = MapSession::Project().Text().Bytes();
		Ground::Update_Hover(Screen_Of(S.G_CliffRefuse), true, true);
		bool warn = false;
		std::string const adv = Ground::Advice(warn);
		DebugString("LivePlay ground: Height over standing cliff warn=%d advice='%s'\n", int(warn), adv.c_str());
		Check(warn && !adv.empty(), "Height refuses over standing cliff with plain reason");
		Click(Screen_Of(S.G_CliffRefuse));
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_Before, "Height click on standing cliff leaves map unchanged");
		Press(KN_ESC);
	}},

	// 0c. Cliffs: closed plateau lifting interior + open join, 1-step Undo/Redo each.
	{5, [] {Push(Action::SIDE, int(GroundKind::CLIFFS));}},
	{5, [] {
		Push(Action::CARD, Find_Ground_Card_For_Set(Ground::CardKind::CLIFF, "CliffSet", "Cliff", &S.G_CliffChoiceId));
	}},
	{5, [] {
		Look(Map[S.G_CliffMid].Cell_Coord());
		Still("bar-03-cliffs");
		Check(!Ground::Is_Flip_Side(), "Cliff starts with default high side");
		Click_Bar_Option(BarAction::FLIP_SIDE);		// Real click on Other side button.
	}},
	{4, [] {
		Check(Ground::Is_Flip_Side(), "clicking Other side on bottom bar flips Cliff side");
		Press(KN_TAB);
	}},
	{4, [] {
		Check(!Ground::Is_Flip_Side(), "Tab flips Cliff side back matching bottom bar button");
		S.G_Before = MapSession::Project().Text().Bytes();
		Click(Screen_Of(S.G_CliffA));
	}},
	{3, [] {Click(Screen_Of(S.G_CliffB));}},
	{3, [] {Click(Screen_Of(S.G_CliffC));}},
	{3, [] {Click(Screen_Of(S.G_CliffD));}},
	{4, [] {Hover_Cell(S.G_CliffA);}},
	{4, [] {
		Still("ground-09-cliff-before");
		Click(Screen_Of(S.G_CliffA));		// Closing click on first vertex commits plateau.
	}},
	{5, [] {
		Ground::Set_Test_Pointer(nullptr);
		S.G_After = MapSession::Project().Text().Bytes();
		Need(S.G_After != S.G_Before, "closed Cliff plateau commits in one step");
		MapLand::Land const * land = Ground::Current_Land();
		MapLand::Cell const * mid = land ? land->Get(S.G_CliffMid.X, S.G_CliffMid.Y) : nullptr;
		Check(mid != nullptr && mid->Height >= 8, "closed Cliff plateau lifts interior by cliff drop");
		Still("ground-10a-cliff-after");
		Push(Action::UNDO);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_Before, "Cliff plateau undoes in one step");
		Press(KN_Y | KN_CTRL_BIT);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_After, "Cliff plateau redoes cleanly");
		// Open cliff + open join via Cliff_Open_Ends.
		Look(Map[Mid_Cell(S.G_OpenCliffA, S.G_OpenJoinTo)].Cell_Coord());
		S.G_Before = MapSession::Project().Text().Bytes();
		Click(Screen_Of(S.G_OpenCliffA));
	}},
	{3, [] {Click(Screen_Of(S.G_OpenCliffB));}},
	{3, [] {Press(KN_RETURN);}},
	{5, [] {
		S.G_After = MapSession::Project().Text().Bytes();
		Need(S.G_After != S.G_Before, "open cliff segment laid");
		MapLand::Land const * land = Ground::Current_Land();
		std::vector<MapLand::Place> ends;
		if (land) {
			ends = LandBrush::Cliff_Open_Ends(*land, LandPlan::Game_Book(), LandBrush::Game_Brush_Book(),
				S.G_CliffChoiceId, {S.G_OpenCliffB.X, S.G_OpenCliffB.Y}, 6);
		}
		Check(!ends.empty(), "Cliff_Open_Ends finds open end on laid cliff");
		if (!ends.empty()) {
			MapLand::Place best = ends.front();
			int best_d = std::abs(best.X - S.G_OpenCliffB.X) + std::abs(best.Y - S.G_OpenCliffB.Y);
			for (MapLand::Place const & p : ends) {
				int const d = std::abs(p.X - S.G_OpenCliffB.X) + std::abs(p.Y - S.G_OpenCliffB.Y);
				if (d < best_d) { best = p; best_d = d; }
			}
			S.G_OpenJoinEnd = Cell(best.X, best.Y);
		}
		S.G_Before = MapSession::Project().Text().Bytes();
		Click(Screen_Of(S.G_OpenJoinEnd));
	}},
	{3, [] {Click(Screen_Of(S.G_OpenJoinTo));}},
	{3, [] {Press(KN_RETURN);}},
	{5, [] {
		S.G_After = MapSession::Project().Text().Bytes();
		Need(S.G_After != S.G_Before, "open cliff join commits in one step");
		Push(Action::UNDO);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_Before, "open cliff join undoes in one step");
		Press(KN_Y | KN_CTRL_BIT);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_After, "open cliff join redoes cleanly");
		Press(KN_ESC);
	}},

	// 0d. Shores: closed lake + Water cliff, 1-step Undo/Redo each.
	{5, [] {Push(Action::SIDE, int(GroundKind::SHORES));}},
	{5, [] {
		Push(Action::CARD, Find_Ground_Card_For_Set(Ground::CardKind::SHORE, "ShorePieces", "Shore"));
	}},
	{5, [] {
		Look(Map[S.G_ShoreMid].Cell_Coord());
		S.G_Before = MapSession::Project().Text().Bytes();
		Click(Screen_Of(S.G_ShoreA));
	}},
	{3, [] {Click(Screen_Of(S.G_ShoreB));}},
	{3, [] {Click(Screen_Of(S.G_ShoreC));}},
	{3, [] {Click(Screen_Of(S.G_ShoreD));}},
	{4, [] {Hover_Cell(S.G_ShoreA);}},
	{4, [] {
		Still("ground-10b-shore-before");
		Click(Screen_Of(S.G_ShoreA));		// Closing click on first vertex fills lake interior.
	}},
	{5, [] {
		Ground::Set_Test_Pointer(nullptr);
		S.G_After = MapSession::Project().Text().Bytes();
		Need(S.G_After != S.G_Before, "closed Shore lake commits in one step");
		MapLand::Land const * land = Ground::Current_Land();
		MapLand::Cell const * mid = land ? land->Get(S.G_ShoreMid.X, S.G_ShoreMid.Y) : nullptr;
		Check(mid != nullptr && Is_Water_Tile(mid->Tile, LandPlan::Game_Book()), "closed Shore lake fills interior with water");
		Still("ground-10c-shore-after");
		Push(Action::UNDO);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_Before, "Shore lake undoes in one step");
		Press(KN_Y | KN_CTRL_BIT);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_After, "Shore lake redoes cleanly");
		// Locate WaterCliffs card (in Cliffs per landbrush.h, falling back to Shores).
		S.G_WaterCliffKind = int(GroundKind::CLIFFS);
		S.G_WaterCliffSlot = -1;
		S.G_WaterCliffChoiceId = -1;
		Push(Action::SIDE, int(GroundKind::CLIFFS));
	}},
	{5, [] {
		S.G_WaterCliffSlot = Try_Find_Ground_Card_For_Set(Ground::CardKind::CLIFF, "WaterCliffs", "Water", &S.G_WaterCliffChoiceId);
		if (S.G_WaterCliffSlot < 0) {
			S.G_WaterCliffKind = int(GroundKind::SHORES);
			Push(Action::SIDE, int(GroundKind::SHORES));
		}
	}},
	{5, [] {
		if (S.G_WaterCliffSlot < 0) {
			S.G_WaterCliffSlot = Try_Find_Ground_Card_For_Set(Ground::CardKind::SHORE, "WaterCliffs", "Water", &S.G_WaterCliffChoiceId);
		}
		Need(S.G_WaterCliffSlot >= 0 && S.G_WaterCliffChoiceId >= 0, "Water cliff card stands in sidebar");
		Push(Action::CARD, S.G_WaterCliffSlot);
	}},
	{5, [] {
		// Pick an orientation/shape that fits open water at (94..98, 149..152) cleanly via the real tool.
		S.G_WaterCliffClosed = false;
		S.G_WaterCliffFlip = false;
		MapLand::Land const * land = Ground::Current_Land();
		LandPlan::Book const & book = LandPlan::Game_Book();
		LandBrush::Book const & bbook = LandBrush::Game_Brush_Book();
		if (land) {
			auto test_plan = [&](std::vector<MapLand::Place> const & way, bool closed, bool flip) -> bool {
				if (S.G_WaterCliffKind == int(GroundKind::CLIFFS)) {
					LandBrush::CliffOptions opts;
					opts.CloseRing = closed;
					opts.FlipSide = flip;
					return LandBrush::Cliff(*land, book, bbook, S.G_WaterCliffChoiceId, way, opts, {}).Can();
				}
				LandBrush::ShoreOptions opts;
				opts.CloseRing = closed;
				opts.FlipSide = flip;
				return LandBrush::Shore(*land, book, bbook, S.G_WaterCliffChoiceId, way, opts, {}).Can();
			};
			std::vector<MapLand::Place> const open_h = {{94, 151}, {98, 151}};
			std::vector<MapLand::Place> const open_v = {{96, 149}, {96, 153}};
			std::vector<MapLand::Place> const ring_way = {{95, 149}, {98, 149}, {98, 152}, {95, 152}, {95, 149}};
			if (test_plan(ring_way, true, false)) {
				S.G_WaterCliffA = Cell(95, 149); S.G_WaterCliffB = Cell(98, 152); S.G_WaterCliffClosed = true; S.G_WaterCliffFlip = false;
			} else if (test_plan(open_h, false, false)) {
				S.G_WaterCliffA = Cell(94, 151); S.G_WaterCliffB = Cell(98, 151); S.G_WaterCliffClosed = false; S.G_WaterCliffFlip = false;
			} else if (test_plan(open_h, false, true)) {
				S.G_WaterCliffA = Cell(94, 151); S.G_WaterCliffB = Cell(98, 151); S.G_WaterCliffClosed = false; S.G_WaterCliffFlip = true;
			} else if (test_plan(open_v, false, false)) {
				S.G_WaterCliffA = Cell(96, 149); S.G_WaterCliffB = Cell(96, 153); S.G_WaterCliffClosed = false; S.G_WaterCliffFlip = false;
			} else if (test_plan(open_v, false, true)) {
				S.G_WaterCliffA = Cell(96, 149); S.G_WaterCliffB = Cell(96, 153); S.G_WaterCliffClosed = false; S.G_WaterCliffFlip = true;
			}
		}
		if (S.G_WaterCliffFlip) Press(KN_TAB);
		Look(Map[Mid_Cell(S.G_WaterCliffA, S.G_WaterCliffB)].Cell_Coord());
	}},
	{4, [] {
		S.G_Before = MapSession::Project().Text().Bytes();
		Click(Screen_Of(S.G_WaterCliffClosed ? Cell(95, 149) : S.G_WaterCliffA));
	}},
	{3, [] {Click(Screen_Of(S.G_WaterCliffClosed ? Cell(98, 149) : S.G_WaterCliffB));}},
	{3, [] {
		if (S.G_WaterCliffClosed) Click(Screen_Of(Cell(98, 152)));
		else Press(KN_RETURN);
	}},
	{3, [] {
		if (S.G_WaterCliffClosed) Click(Screen_Of(Cell(95, 152)));
	}},
	{3, [] {
		if (S.G_WaterCliffClosed) Click(Screen_Of(Cell(95, 149)));
	}},
	{5, [] {
		S.G_After = MapSession::Project().Text().Bytes();
		Need(S.G_After != S.G_Before, "Water cliff commits in one step");
		Still("ground-10d-wcliff-after");
		Push(Action::UNDO);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_Before, "Water cliff undoes in one step");
		Press(KN_Y | KN_CTRL_BIT);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_After, "Water cliff redoes cleanly");
		Press(KN_ESC);
		Push(Action::SIDE, int(GroundKind::ROADS));
	}},

	// 1. Roads: paved road by real mouse clicks, before/after stills, undo and redo.
	{5, [] {
		Push(Action::CARD, Find_Ground_Card(Ground::CardKind::ROAD, 0));
	}},
	{5, [] {
		Need(Using_Tool() && Tool_In_Hand() == Tool::GROUND, "road card arms ground tool");
		Look(Map[Mid_Cell(S.G_RoadA, S.G_RoadB)].Cell_Coord());
		S.G_Before = MapSession::Project().Text().Bytes();
		Click(Screen_Of(S.G_RoadA));
	}},
	{4, [] {
		// Clicking empty space on the bottom bar mid-road must never reach the map below or disturb the road.
		Check(Editor_Bar_Options().empty(), "Road tool leaves option area empty");
		Box const bar = Editor_Bar_Bounds();
		Need(bar.W > 0 && bar.H > 0, "bottom bar bounds valid mid-road");
		Click(Point2D(bar.X + bar.W * 2 / 3, bar.Y + bar.H / 2));
	}},
	{4, [] {
		Check(Using_Tool() && Tool_In_Hand() == Tool::GROUND && MapSession::Project().Text().Bytes() == S.G_Before,
			"clicking bottom bar mid-road never reaches the map below");
		// Measure hover mouse-move cost across 50 distinct battlefield cells while the road tool is armed.
		double total_ms = 0.0, max_ms = 0.0;
		int samples = 0;
		for (int dy = -2; dy <= 2 && samples < 50; ++dy) {
			for (int dx = 0; dx < 10 && samples < 50; ++dx) {
				Cell const c(S.G_RoadA.X + dx, S.G_RoadA.Y + dy);
				if (!Map.In_Radar(c)) continue;
				Point2D const pt = Screen_Of(c);
				double const t0 = Now_Ms();
				Ground::Update_Hover(pt, true, true);
				double const dt = Now_Ms() - t0;
				total_ms += dt;
				if (dt > max_ms) max_ms = dt;
				++samples;
			}
		}
		double const avg_ms = samples > 0 ? (total_ms / double(samples)) : 99.0;
		DebugString("LivePlay ground: hover mouse-move %d cells avg=%.3f ms max=%.3f ms\n", samples, avg_ms, max_ms);
		Check(samples == 50 && avg_ms < 4.0, "mouse move costs under 4 ms");
		Hover_Cell(S.G_RoadB);
	}},
	{4, [] {
		Still("ground-10-road-before");
		Click(Screen_Of(S.G_RoadB));
	}},
	{3, [] {Click(Screen_Of(S.G_RoadB));}},		// Double-click end point commits the road.
	{5, [] {
		Ground::Set_Test_Pointer(nullptr);
		S.G_After = MapSession::Project().Text().Bytes();
		Need(S.G_After != S.G_Before && MapSession::Is_Ground_Dirty() && Can(Action::UNDO), "paved road placed in one undo step");
		Still("ground-11-road-after");
		Push(Action::UNDO);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_Before, "road undo restores map text");
		Press(KN_Y | KN_CTRL_BIT);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_After, "road redo restores paved road");
		Press(KN_ESC);
	}},
	{5, [] {
		Check(!Using_Tool(), "Escape puts the road tool away");
		Push(Action::REMOVE);
	}},
	{5, [] {
		Need(Using_Tool() && Tool_In_Hand() == Tool::GROUND && Ground::Is_Remove_Active(), "Remove arms on the laid road");
		S.G_Before = MapSession::Project().Text().Bytes();
		Click(Screen_Of(Mid_Cell(S.G_RoadA, S.G_RoadB)));
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() != S.G_Before, "Remove clears the laid road");
		Push(Action::UNDO);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_Before, "road remove undo restores paved road");
		Press(KN_ESC);
	}},

	// 2. Ramps: cliff ramp by one click, before/after stills, undo and redo.
	{5, [] {
		Push(Action::SIDE, int(GroundKind::RAMPS));
	}},
	{5, [] {
		Push(Action::CARD, Find_Ground_Card(Ground::CardKind::RAMP, 0));
	}},
	{5, [] {
		Need(Using_Tool() && Tool_In_Hand() == Tool::GROUND, "cliff ramp card arms ground tool");
		S.G_OptBefore = Ground::Ramp_Form();
		Click_Bar_Option(BarAction::RAMP_FORM);		// Real click on Form button.
	}},
	{4, [] {
		Check(Ground::Ramp_Form() == S.G_OptBefore + 1, "clicking Form on bottom bar advances ramp form");
		Press(KN_TAB | KN_SHIFT_BIT);
	}},
	{4, [] {
		Check(Ground::Ramp_Form() == S.G_OptBefore, "Shift+Tab steps ramp form back matching bottom bar button");
		Look(Map[S.G_RampAt].Cell_Coord());
		Hover_Cell(S.G_RampAt);
	}},
	{4, [] {
		Still("ground-20-ramp-before");
		Note_Ramp_Cells(false);
		S.G_Before = MapSession::Project().Text().Bytes();
		Click(Screen_Of(S.G_RampAt));
	}},
	{5, [] {
		Ground::Set_Test_Pointer(nullptr);
		S.G_After = MapSession::Project().Text().Bytes();
		Need(S.G_After != S.G_Before, "cliff ramp placed in one undo step");
		Still("ground-21-ramp-after");
		Push(Action::UNDO);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_Before, "ramp undo restores map text");
		Press(KN_Y | KN_CTRL_BIT);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_After, "ramp redo restores cliff ramp");
		Note_Ramp_Cells(true);
		for (Cell const & c : S.G_RampCells) {
			DebugString("LivePlay ground: new ramp cell (%d,%d) h=%d slope=%d\n", c.X, c.Y, int(Map[c].Height), int(Map[c].Ramp));
		}
		Check(!S.G_RampCells.empty(), "the placed ramp has sloped ground");
		Right_Click(Screen_Of(S.G_RampAt));
	}},

	// 3. Bridges: two-lane low bridge across the canyon river, before/after stills, undo and redo.
	{5, [] {
		Check(!Using_Tool(), "right-click puts the ramp tool away");
		Push(Action::SIDE, int(GroundKind::BRIDGES));
	}},
	{5, [] {
		Push(Action::CARD, Find_Ground_Card(Ground::CardKind::BRIDGE, S.G_BridgeChoice));
	}},
	{5, [] {
		Need(Using_Tool() && Tool_In_Hand() == Tool::GROUND, "bridge card arms ground tool");
		Look(Map[Mid_Cell(S.G_BridgeA, S.G_BridgeB)].Cell_Coord());
		Still("bar-04-bridges");
		Check(Ground::Has_Bridge_Huts(), "Bridge starts with repair huts on");
		Click_Bar_Option(BarAction::BRIDGE_HUTS);	// Real click on Repair huts button.
	}},
	{4, [] {
		Check(!Ground::Has_Bridge_Huts(), "clicking Repair huts on bottom bar toggles huts off");
		Press(KN_H);
	}},
	{4, [] {
		Check(Ground::Has_Bridge_Huts(), "H toggles bridge repair huts back on matching bottom bar button");
		S.G_Before = MapSession::Project().Text().Bytes();
		Click(Screen_Of(S.G_BridgeA));
	}},
	{4, [] {Hover_Cell(S.G_BridgeB);}},
	{4, [] {
		Still("ground-30-bridge-before");
		Click(Screen_Of(S.G_BridgeB));
	}},
	{5, [] {
		Ground::Set_Test_Pointer(nullptr);
		S.G_After = MapSession::Project().Text().Bytes();
		Need(S.G_After != S.G_Before, "bridge placed in one undo step");
		Still("ground-31-bridge-after");
		Push(Action::UNDO);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_Before, "bridge undo restores map text");
		Press(KN_Y | KN_CTRL_BIT);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_After, "bridge redo restores bridge");
		Push(Action::REMOVE);
	}},
	{5, [] {
		Need(Using_Tool() && Tool_In_Hand() == Tool::GROUND && Ground::Is_Remove_Active(), "Remove arms on the laid bridge");
		S.G_Before = MapSession::Project().Text().Bytes();
		Click(Screen_Of(Find_Low_Bridge_Cell(Mid_Cell(S.G_BridgeA, S.G_BridgeB))));
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() != S.G_Before, "Remove clears the laid bridge");
		Push(Action::UNDO);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_Before, "bridge remove undo restores bridge");
		Press(KN_ESC);
	}},

	// 4. Tunnels: two mouths + connect tunnel, before/after stills, undo and redo.
	{5, [] {Push(Action::SIDE, int(GroundKind::TUNNELS));}},
	{5, [] {Push(Action::CARD, Find_Ground_Card(Ground::CardKind::TUNNEL_MOUTH, 0));}},
	{5, [] {
		Look(Map[S.G_MouthA].Cell_Coord());
		Hover_Cell(S.G_MouthA);
	}},
	{4, [] {
		Still("ground-40-tunnel-before");
		S.G_Before = MapSession::Project().Text().Bytes();
		Click(Screen_Of(S.G_MouthA));
	}},
	{5, [] {
		Ground::Set_Test_Pointer(nullptr);
		S.G_After = MapSession::Project().Text().Bytes();
		Need(S.G_After != S.G_Before, "first tunnel mouth placed");
		S.G_MouthAClick = Find_Mouth_Tunnel_Cell(S.G_MouthA);
		Push(Action::UNDO);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_Before, "tunnel mouth undo restores text");
		Press(KN_Y | KN_CTRL_BIT);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_After, "tunnel mouth redo restores mouth");
		Look(Map[S.G_MouthB].Cell_Coord());
	}},
	{4, [] {Click(Screen_Of(S.G_MouthB));}},
	{5, [] {
		S.G_MouthBClick = Find_Mouth_Tunnel_Cell(S.G_MouthB);
		Push(Action::CARD, Find_Ground_Card(Ground::CardKind::TUNNEL_CONNECT, -1));
	}},
	{5, [] {
		Check(!Ground::Is_Tunnel_One_Way(), "Connect tunnel starts both ways");
		Click_Bar_Option(BarAction::TUNNEL_ONE_WAY);	// Real click on One way / Both ways button.
	}},
	{4, [] {
		Check(Ground::Is_Tunnel_One_Way(), "clicking One way on bottom bar toggles one-way tunnel");
		Press(KN_TAB);
	}},
	{4, [] {
		Check(!Ground::Is_Tunnel_One_Way(), "Tab toggles tunnel back to both ways matching bottom bar button");
		Look(Map[Mid_Cell(S.G_MouthAClick, S.G_MouthBClick)].Cell_Coord());
		S.G_Before = MapSession::Project().Text().Bytes();
		Click(Screen_Of(S.G_MouthAClick));
	}},
	{4, [] {Hover_Cell(S.G_MouthBClick);}},
	{4, [] {
		Still("ground-41-tunnel-connect-before");
		Click(Screen_Of(S.G_MouthBClick));
	}},
	{3, [] {Click(Screen_Of(S.G_MouthBClick));}},		// Double-click exit mouth connects both ways.
	{5, [] {
		Ground::Set_Test_Pointer(nullptr);
		S.G_After = MapSession::Project().Text().Bytes();
		MapLand::Land const * land = Ground::Current_Land();
		Need(S.G_After != S.G_Before && land != nullptr && !land->Tubes().empty(), "tunnel connected with tubes");
		Still("ground-42-tunnel-after");
		Push(Action::UNDO);
	}},
	{5, [] {
		MapLand::Land const * land = Ground::Current_Land();
		Check(MapSession::Project().Text().Bytes() == S.G_Before && land != nullptr && land->Tubes().empty(),
			"tunnel connect undo clears tubes");
		Press(KN_Y | KN_CTRL_BIT);
	}},
	{5, [] {
		MapLand::Land const * land = Ground::Current_Land();
		Check(MapSession::Project().Text().Bytes() == S.G_After && land != nullptr && !land->Tubes().empty(),
			"tunnel connect redo restores tubes");
		Press(KN_ESC);
	}},

	// 5. Area copy & paste: Copy button on Ground tab, two corners, PgUp height, paste with tree, undo and redo.
	{5, [] {Push(Action::SIDE, int(GroundKind::AREA));}},
	{5, [] {
		S.G_WaypointsBefore = int(MapSession::Map().Waypoints().size());
		S.G_CellTagsBefore = int(MapSession::Map().Cell_Tags().size());
		S.G_TreesBefore = Terrain_Tree_Count();
		if (MapLand::Land const * land = Ground::Current_Land()) {
			if (MapLand::Cell const * c = land->Get(S.G_AreaA.X + 1, S.G_AreaA.Y + 1)) S.G_AreaBaseH = c->Height;
		}
		Push(Action::COPY);
	}},
	{5, [] {
		Need(Using_Tool() && Tool_In_Hand() == Tool::GROUND && Ground::Is_Copy_Active(), "Copy on Ground tab starts area copy");
		Look(Map[Mid_Cell(S.G_AreaA, S.G_AreaB)].Cell_Coord());
		Click(Screen_Of(S.G_AreaA));
	}},
	{4, [] {Click(Screen_Of(S.G_AreaB));}},
	{4, [] {
		Need(Ground::Has_Clipboard(), "second corner copies the area");
		Look(Map[S.G_AreaPaste].Cell_Coord());
		Hover_Cell(S.G_AreaPaste);
		Check(Ground::Paste_Height_Offset() == 0, "Paste area starts at height offset 0");
		Click_Bar_Option(BarAction::PASTE_HEIGHT, 1);	// Real click on Raise button.
	}},
	{4, [] {
		Check(Ground::Paste_Height_Offset() == 1, "clicking Raise on bottom bar raises paste height by 1");
		Press(KN_PGDN);
	}},
	{4, [] {
		Check(Ground::Paste_Height_Offset() == 0, "PgDn lowers paste height back to 0 matching bottom bar button");
		Click_Bar_Option(BarAction::PASTE_HEIGHT, 1);
	}},
	{4, [] {
		Check(Ground::Paste_Height_Offset() == 1, "Raise button sets +1 paste height for stamp");
		Still("ground-50-area-before");
		S.G_Before = MapSession::Project().Text().Bytes();
		Click(Screen_Of(S.G_AreaPaste));
	}},
	{5, [] {
		Ground::Set_Test_Pointer(nullptr);
		S.G_After = MapSession::Project().Text().Bytes();
		Need(S.G_After != S.G_Before, "pasted copied area");
		Check(int(MapSession::Map().Waypoints().size()) == S.G_WaypointsBefore
			&& int(MapSession::Map().Cell_Tags().size()) == S.G_CellTagsBefore,
			"area paste does not copy waypoints or cell tags");
		Check(Terrain_Tree_Count() > S.G_TreesBefore, "area paste brings along trees with new keys");
		if (MapLand::Land const * land = Ground::Current_Land()) {
			MapLand::Cell const * pasted = land->Get(S.G_AreaPaste.X, S.G_AreaPaste.Y);
			Check(pasted != nullptr && pasted->Height == S.G_AreaBaseH + 1, "PgUp raises pasted ground height by 1");
		}
		Still("ground-51-area-after");
		Push(Action::UNDO);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_Before, "area paste undo restores map text");
		Press(KN_Y | KN_CTRL_BIT);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_After, "area paste redo restores pasted area");
		Press(KN_ESC);
	}},

	// 6. Hand-place a Titan on the near bank of the new bridge, then Save As under a new name.
	{5, [] {Push(Action::TAB, VEHICLE_TAB);}},
	{5, [] {Push(Action::CARD, Card_Of("MMCH"));}},
	{5, [] {
		// Pick the clearest cell at the north bridge approach free of repair huts.
		Cell best = S.G_BridgeStart;
		bool found = false;
		for (int dy = 0; dy >= -2 && !found; --dy) {
			for (int dx = 0; dx <= 2 && !found; ++dx) {
				Cell const cand(S.G_BridgeStart.X + dx, S.G_BridgeStart.Y + dy);
				if (Open(cand) && !Has_Map_Object_At(cand)) {
					best = cand;
					found = true;
				}
			}
		}
		S.G_BridgeStart = best;
		Look(Map[S.G_BridgeStart].Cell_Coord());
		Click(Screen_Of(S.G_BridgeStart));
	}},
	{5, [] {
		Need(Units.Count() == S.Units + 1, "hand-placed Titan stands on the near bridge bank");
		Press(KN_ESC);
	}},
	// Capture editor bottom bar with units selected and no tool in hand (working order buttons only).
	{5, [] {
		UnitClass * tank = nullptr;
		for (int i = 0; i < Units.Count(); ++i) {
			UnitClass * const u = Units[i];
			if (!u || !u->IsActive || u->IsInLimbo || u->House != PlayerPtr) continue;
			if (stricmp(u->TClass->Name(), "MMCH") != 0) continue;
			Cell const c = u->PositionCoord.As_Cell();
			if (std::abs(c.X - S.G_BridgeStart.X) <= 2 && std::abs(c.Y - S.G_BridgeStart.Y) <= 2) {
				tank = u;
				break;
			}
		}
		Need(tank != nullptr, "found hand-placed Titan for units-selected bottom bar still");
		Unselect_All();
		tank->Select();
	}},
	{5, [] {
		Check(!Using_Tool() && CurrentObject.Count() == 1 && Editor_Bar_Shown() && Editor_Bar_Battle_Count() == 0,
			"units selected while held keep editor bar with working orders and no battle chrome");
		Still("bar-05-units");
		Unselect_All();
		Push(Action::TAB, GROUND_TAB);
	}},
	{5, [] {Push(Action::SIDE, int(GroundKind::ROADS));}},
	{5, [] {Push(Action::CARD, Find_Ground_Card(Ground::CardKind::ROAD, 3));}},
	{5, [] {
		S.G_Before = MapSession::Project().Text().Bytes();
		Ground::Update_Hover(Screen_Of(S.G_BridgeStart), true, true);
		bool warn = false;
		std::string const adv = Ground::Advice(warn);
		DebugString("LivePlay ground: hover over hand-placed unit warn=%d advice='%s'\n", int(warn), adv.c_str());
		Check(warn && adv == "A unit is in the way.", "road preview refuses over hand-placed unit");
		Click(Screen_Of(S.G_BridgeStart));
	}},
	{3, [] {Click(Screen_Of(S.G_BridgeStart));}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.G_Before, "road click refused where hand-placed unit stands");
		Press(KN_ESC);
	}},
	{5, [] {
		Delete_Stale_Test_Map("GroundTest");
		S.DialogCalls = 0;
		S.DialogSeen = false;
		SetTimer(nullptr, 0, 700, Save_Ground_Timer);
		Press(KN_S | KN_CTRL_BIT | KN_SHIFT_BIT);
	}},
	{8, [] {
		Check(S.DialogSeen && SpecialDialog == SDLG_NONE && Editing(), "Save As box opens and closes");
		std::string const file = File_Bytes(MapSession::File_Name());
		Need(MapSession::Is_Own_File() && !file.empty() && !MapSession::Is_Unsaved(), "edited map saved under a new name");
		Check(file == MapSession::Project().Text().Bytes(), "saved file matches edited text");
		Need(MapSession::Is_Ground_Dirty(), "GroundDirty stays set until Play restarts from text");

		// 7. Remember the live-shown ground, then press Play once: restarts from text and runs by itself.
		MapLive::Remember_Ground();
		Push(Action::PLAY);
	}},
	{1, [] {
		if (Is_Restart_Due() || Editing() || Frame <= S.Frame + 1) {
			if (Wait_Or_Timeout(40, "ground: Play restart from edited map")) return;
		}
		S.Idle = 0;
		Need(!Editing() && !MapSession::Is_Ground_Dirty() && !MapSession::Is_Ahead_Of_Battle(),
			"Play restarts from the edited text and goes on running by itself");
		Check(!Editor_Bar_Shown() && Editor_Bar_Battle_Count() > 0,
			"the battle's bottom bar is back once Play runs");
		Still("bar-06-running");
		std::string first_diff;
		bool const same = MapLive::Same_Ground(first_diff);
		if (!same) DebugString("LivePlay ground: Same_Ground diff: %s\n", first_diff.c_str());
		Check(same, "MapLive::Same_Ground confirms shown ground equals loaded ground");

		// Find our hand-placed Titan near G_BridgeStart.
		UnitClass * tank = nullptr;
		int best_d = 999;
		for (int i = 0; i < Units.Count(); ++i) {
			UnitClass * const u = Units[i];
			if (!u || !u->IsActive || u->IsInLimbo || u->House != PlayerPtr) continue;
			if (stricmp(u->TClass->Name(), "MMCH") != 0) continue;
			Cell const c = u->PositionCoord.As_Cell();
			int const d = std::abs(c.X - S.G_BridgeStart.X) + std::abs(c.Y - S.G_BridgeStart.Y);
			if (d < best_d && d <= 4) {
				best_d = d;
				tank = u;
			}
		}
		Need(tank != nullptr, "hand-placed Titan stays after GroundDirty restart");
		S.G_Tank = tank->Fetch_ID();
		Unselect_All();
		tank->Select();
		Look(Map[S.G_BridgeEnd].Cell_Coord());
		Order(Screen_Of(S.G_BridgeEnd));
		S.G_LegStart = Frame;
		S.G_CrossedMid = false;
	}},
	{1, [] {
		FootClass * const tank = Find(S.G_Tank);
		Need(tank != nullptr && !tank->IsInLimbo, "Titan alive while crossing bridge");
		Cell const at = tank->PositionCoord.As_Cell();
		if (at.Y >= 121 && at.Y <= 129) S.G_CrossedMid = true;
		bool const arrived = std::max(std::abs(at.X - S.G_BridgeEnd.X), std::abs(at.Y - S.G_BridgeEnd.Y)) <= 3;
		if (!arrived && Frame - S.G_LegStart < 500) {
			S.Next = 0;
			return;
		}
		if (!arrived) DebugString("LivePlay test: FAIL wait timed out: ground: Titan crossing bridge (ticks=%d)\n", int(Frame - S.G_LegStart));
		DebugString("LivePlay ground: bridge leg tank at (%d,%d) goal (%d,%d) crossedMid=%d ticks=%d\n",
			at.X, at.Y, S.G_BridgeEnd.X, S.G_BridgeEnd.Y, int(S.G_CrossedMid), int(Frame - S.G_LegStart));
		Check(arrived && S.G_CrossedMid, "tank ordered over the new bridge arrives on the far bank");
		Look(Map[Mid_Cell(S.G_BridgeA, S.G_BridgeB)].Cell_Coord());
		Still("ground-60-crossed-bridge");

		Unselect_All();
		tank->Select();
		Look(Map[S.G_RampLow].Cell_Coord());
		Order(Screen_Of(S.G_RampLow));
		S.G_LegStart = Frame;
		S.G_OnRamp = false;
		DebugString("LivePlay ground: foot (%d,%d) h=%d, top (%d,%d) h=%d\n", S.G_RampLow.X, S.G_RampLow.Y,
			int(Map[S.G_RampLow].Height), S.G_RampHigh.X, S.G_RampHigh.Y, int(Map[S.G_RampHigh].Height));
	}},
	{1, [] {
		FootClass * const tank = Find(S.G_Tank);
		Need(tank != nullptr && !tank->IsInLimbo, "Titan alive approaching ramp");
		Cell const at = tank->PositionCoord.As_Cell();
		Trace_Ramp_Leg(at);
		bool const arrived = std::max(std::abs(at.X - S.G_RampLow.X), std::abs(at.Y - S.G_RampLow.Y)) <= 1
			&& Map[at].Height <= Map[S.G_RampLow].Height;
		if (!arrived && Frame - S.G_LegStart < 1500) {
			S.Next = 0;
			return;
		}
		DebugString("LivePlay ground: ramp approach tank at (%d,%d) h=%d goal (%d,%d) newramp=%d ticks=%d\n",
			at.X, at.Y, int(Map[at].Height), S.G_RampLow.X, S.G_RampLow.Y, int(S.G_OnRamp), int(Frame - S.G_LegStart));
		Check(arrived, "tank reaches the foot of the new ramp");
		S.G_OnRamp = false;
		Unselect_All();
		tank->Select();
		Look(Map[S.G_RampHigh].Cell_Coord());
		Order(Screen_Of(S.G_RampHigh));
		S.G_LegStart = Frame;
	}},
	{1, [] {
		FootClass * const tank = Find(S.G_Tank);
		Need(tank != nullptr && !tank->IsInLimbo, "Titan alive climbing ramp");
		Cell const at = tank->PositionCoord.As_Cell();
		bool const arrived = std::max(std::abs(at.X - S.G_RampHigh.X), std::abs(at.Y - S.G_RampHigh.Y)) <= 3
			&& Map[at].Height >= 4;
		Trace_Ramp_Leg(at);
		if (!arrived && Frame - S.G_LegStart < 500) {
			S.Next = 0;
			return;
		}
		if (!arrived) DebugString("LivePlay test: FAIL wait timed out: ground: Titan climbing ramp (ticks=%d)\n", int(Frame - S.G_LegStart));
		DebugString("LivePlay ground: ramp leg tank at (%d,%d) h=%d goal (%d,%d) ticks=%d\n",
			at.X, at.Y, int(Map[at].Height), S.G_RampHigh.X, S.G_RampHigh.Y, int(Frame - S.G_LegStart));
		Check(arrived && S.G_OnRamp, "tank ordered up the new ramp arrives on the upper plateau over that ramp");
		Look(Map[S.G_RampAt].Cell_Coord());
		Still("ground-61-climbed-ramp");
		Press(KN_SPACE);
	}},
	{8, [] {
		Need(Editing() && Frame > S.Frame, "paused after driving over bridge and ramp");
		Check(Editor_Bar_Shown() && Editor_Bar_Battle_Count() == 0,
			"editor bottom bar returns when time is held again");
		Push(Action::TAB, GROUND_TAB);
	}},
	{5, [] {
		Check(!Can(Action::CARD) && Explain(Action::CARD).Body == "Reset first.",
			"after time has run ground tools refuse with Reset first");
		// 8. Reset back to frame 0 and test Map Size (cut Left=-8, shift + cut hand-placed units, undo & redo).
		Push(Action::RESET);
	}},
	{2, [] {
		if (!Editing() || Frame != S.Frame || Is_Restart_Due()) {
			if (Wait_Or_Timeout(60, "ground: Reset back to frame 0 for Map Size")) return;
		}
		S.Idle = 0;
		Need(Editing() && Frame == S.Frame && Can(Action::CARD), "Reset restores frame 0 for map size test");
		Push(Action::TAB, VEHICLE_TAB);
	}},
	{5, [] {Push(Action::CARD, Card_Of("MMCH"));}},
	{5, [] {
		// Find an open cell near the left map border that will fall outside when Left=-8 (109 <= y - x < 115).
		Cell found = CELL_NONE;
		for (int sum = 190; sum <= 310 && found == CELL_NONE; sum += 4) {
			for (int diff = 110; diff <= 114 && found == CELL_NONE; ++diff) {
				if (((sum + diff) & 1) != 0) continue;
				Cell const cand((sum - diff) / 2, (sum + diff) / 2);
				if (!Open(cand) || Has_Map_Object_At(cand)) continue;
				Look(Map[cand].Cell_Coord());
				Point2D const pt = Screen_Of(cand);
				if (Tactical_Screen_Rect().Is_Point_Within(pt) && !Over_Panel(pt) && !Hud_Panel_At(pt)) {
					found = cand;
				}
			}
		}
		Need(found != CELL_NONE, "found open left-edge cell for resize cut test");
		S.G_EdgeUnit = found;
		S.G_ResizeUnits = Units.Count();
		Look(Map[S.G_EdgeUnit].Cell_Coord());
		Click(Screen_Of(S.G_EdgeUnit));
	}},
	{5, [] {
		Need(Units.Count() == S.G_ResizeUnits + 1, "edge Titan placed for map size cut test");
		S.G_ResizeUnits = Units.Count();
		Press(KN_ESC);
	}},
	{5, [] {Push(Action::TAB, GROUND_TAB);}},
	{5, [] {Push(Action::SIDE, int(GroundKind::AREA));}},
	{5, [] {
		S.DialogCalls = 0;
		S.DialogSeen = false;
		SetTimer(nullptr, 0, 700, Map_Size_Timer);
		Push(Action::CARD, Find_Ground_Card(Ground::CardKind::MAP_SIZE, -1));
	}},
	{2, [] {
		if (SpecialDialog != SDLG_NONE || Is_Restart_Due() || !Editing() || Map.PlayRect.Width == 125) {
			if (Wait_Or_Timeout(80, "ground: Map Size resize to 117x125")) return;
		}
		S.Idle = 0;
		Need(S.DialogSeen && Map.PlayRect.Width == 117 && Map.PlayRect.Height == 125,
			"Map Size page cuts 8 columns from left (117x125)");
		Check(Has_Player_Titan_Near(Cell(S.G_BridgeStart.X - 8, S.G_BridgeStart.Y), 1),
			"surviving hand-placed Titan shifts with resized map");
		Check(Units.Count() == S.G_ResizeUnits - 1, "outside hand-placed Titan is cut on resize");
		Push(Action::UNDO);
	}},
	{2, [] {
		if (Is_Restart_Due() || !Editing() || Map.PlayRect.Width != 125) {
			if (Wait_Or_Timeout(80, "ground: Map Size undo back to 125x125")) return;
		}
		S.Idle = 0;
		Check(Map.PlayRect.Width == 125 && Map.PlayRect.Height == 125, "Map Size undo restores 125x125");
		Check(Has_Player_Titan_Near(S.G_BridgeStart, 1), "Map Size undo shifts surviving Titan back");
		Check(Units.Count() == S.G_ResizeUnits && Has_Player_Titan_Near(S.G_EdgeUnit, 1),
			"Map Size undo restores cut hand-placed Titan");
		Press(KN_Y | KN_CTRL_BIT);
	}},
	{2, [] {
		if (Is_Restart_Due() || !Editing() || Map.PlayRect.Width != 117) {
			if (Wait_Or_Timeout(80, "ground: Map Size redo back to 117x125")) return;
		}
		S.Idle = 0;
		Check(Map.PlayRect.Width == 117 && Map.PlayRect.Height == 125 && Units.Count() == S.G_ResizeUnits - 1,
			"Map Size redo cuts and shifts again");
		Push(Action::UNDO);
	}},
	{2, [] {
		if (Is_Restart_Due() || !Editing() || Map.PlayRect.Width != 125) {
			if (Wait_Or_Timeout(80, "ground: Map Size final undo to 125x125")) return;
		}
		S.Idle = 0;
		// One extra undo takes back the post-save edge Titan (now part of MapSession's unified undo history).
		if (MapSession::Is_Unsaved()) Push(Action::UNDO);
	}},
	{5, [] {
		Check(!MapSession::Is_Unsaved(), "final undo returns to saved revision");
		Check(Backend_Wait_Screenshots(5000), "ground stills saved");
		S.Leaving = true;
		Check(Queue_Exit() && PlayerAborts, "the ground check leaves cleanly");
	}},
	{30, [] {Need(false, "the ground check battle ends");}},
};


// Timer for inspecting & closing any modal editor page (Settings / Object Properties) via Escape.
// Waits for the modal to open before capturing its still, with a strict time limit.
void CALLBACK Any_Modal_Timer(HWND, UINT, UINT_PTR id, DWORD)
{
	++S.DialogCalls;
	if (S.DialogPhase == 0) {
		if (SpecialDialog != SDLG_NONE) {
			S.DialogSeen = true;
			S.DialogPhase = 1;
			return;
		}
		if (S.DialogCalls >= 16) {
			KillTimer(nullptr, id);
			S.DialogTimedOut = true;
			DebugString("LivePlay test: FAIL wait timed out: modal '%s' open\n", S.DialogStill ? S.DialogStill : "");
		}
		return;
	}
	if (S.DialogPhase == 1) {
		if (S.DialogStill && S.DialogStill[0]) Still(S.DialogStill);
		S.DialogPhase = 2;
		return;
	}
	if (SpecialDialog == SDLG_NONE) {
		KillTimer(nullptr, id);
		return;
	}
	PostMessage(MainWindow, WM_KEYDOWN, VK_ESCAPE, 1);
	PostMessage(MainWindow, WM_KEYUP, VK_ESCAPE, 0xC0000001);
	if (++S.DialogPhase >= 10) {
		KillTimer(nullptr, id);
		S.DialogTimedOut = true;
		DebugString("LivePlay test: FAIL wait timed out: modal '%s' close\n", S.DialogStill ? S.DialogStill : "");
	}
}


void Expect_Any_Modal(char const * still)
{
	S.DialogStill = still;
	S.DialogCalls = 0;
	S.DialogPhase = 0;
	S.DialogSeen = false;
	S.DialogTimedOut = false;
	SetTimer(nullptr, 0, 250, Any_Modal_Timer);
}


// Types "ObjectsTest" into the Save As dialog and confirms, with open/close timeouts.
void CALLBACK Save_Objects_Timer(HWND, UINT, UINT_PTR id, DWORD)
{
	++S.DialogCalls;
	if (S.DialogPhase == 0) {
		if (SpecialDialog == SDLG_MAP_SAVE) {
			S.DialogSeen = true;
			S.DialogPhase = 1;
			return;
		}
		if (S.DialogCalls >= 16) {
			KillTimer(nullptr, id);
			S.DialogTimedOut = true;
			DebugString("LivePlay test: FAIL wait timed out: objects Save As dialog open\n");
		}
		return;
	}
	if (S.DialogPhase == 1) {
		for (wchar_t const c : std::wstring_view(L"ObjectsTest")) PostMessageW(MainWindow, WM_CHAR, c, 1);
		S.DialogPhase = 2;
		return;
	}
	if (S.DialogPhase == 2) {
		Still("objects-10b-save-as");
		S.DialogPhase = 3;
		return;
	}
	if (S.DialogPhase == 3) {
		PostMessage(MainWindow, WM_KEYDOWN, VK_RETURN, 1);
		PostMessage(MainWindow, WM_KEYUP, VK_RETURN, 0xC0000001);
		S.DialogPhase = 4;
		return;
	}
	if (SpecialDialog == SDLG_NONE) {
		KillTimer(nullptr, id);
		return;
	}
	if (++S.DialogPhase >= 12) {
		KillTimer(nullptr, id);
		S.DialogTimedOut = true;
		DebugString("LivePlay test: FAIL wait timed out: objects Save As dialog close\n");
		PostMessage(MainWindow, WM_KEYDOWN, VK_ESCAPE, 1);
		PostMessage(MainWindow, WM_KEYUP, VK_ESCAPE, 0xC0000001);
	}
}


int Try_Find_Feature_Card(Objects::CardKind kind, int choice_id = -1)
{
	for (int slot = 0; Hud_Palette_Rect({Action::CARD, slot}).Is_Valid(); ++slot) {
		Objects::CardInfo info;
		if (Objects::Card_At(slot, true, info) && info.Kind == kind && (choice_id < 0 || info.ChoiceId == choice_id)) {
			return slot;
		}
	}
	return -1;
}


bool Flat_Clear_Pad(Cell const & origin, int w, int h)
{
	if (!Map.In_Radar(origin) || !Map.In_Local_Radar(origin)) return false;
	int const base_h = Map[origin].Height;
	for (int dy = 0; dy < h; ++dy) {
		for (int dx = 0; dx < w; ++dx) {
			Cell const c(origin.X + dx, origin.Y + dy);
			if (!Map.In_Radar(c) || !Map.In_Local_Radar(c)) return false;
			CellClass const & cc = Map[c];
			if (cc.Height != base_h || cc.Ramp != RAMP_NONE || !cc.Is_Clear_To_Build()) return false;
			if (cc.IsUnderBridge || cc.Is_Overlay_Bridge() || cc.Is_Overlay_Low_Bridge() || cc.Is_Overlay_Rail_Bridge()) return false;
			if (cc.Overlay != OVERLAY_NONE || cc.Cell_Building() || cc.Cell_Occupier() || cc.Cell_Terrain()) return false;
		}
	}
	return true;
}


Cell Find_Pad_Near(Cell const & anchor, int w, int h, int max_ring = 28)
{
	for (int ring = 3; ring <= max_ring; ++ring) {
		for (int dy = -ring; dy <= ring; ++dy) {
			for (int dx = -ring; dx <= ring; ++dx) {
				if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
				Cell const cand(anchor.X + dx, anchor.Y + dy);
				if (Flat_Clear_Pad(cand, w, h)) return cand;
			}
		}
	}
	return CELL_NONE;
}


Cell Find_Clear_Order_Dest(Cell const & anchor, int min_ring, int max_ring)
{
	for (int ring = min_ring; ring <= max_ring; ++ring) {
		for (int dy = -ring; dy <= ring; ++dy) {
			for (int dx = -ring; dx <= ring; ++dx) {
				if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
				Cell const cand(anchor.X + dx, anchor.Y + dy);
				if (Flat_Clear_Pad(cand, 1, 1) && Point_Clear_Of_Hud(Screen_Of(cand))) return cand;
			}
		}
	}
	return CELL_NONE;
}


void Look_At_Objects_Pad()
{
	if (!S.O_PadReady) return;
	Look(Map[Cell(S.O_Spot.X + 4, S.O_Spot.Y + 4)].Cell_Coord());
}


void Type_Search_Chars(char const * text)
{
	for (char const * p = text; p && *p; ++p) {
		PostMessageW(MainWindow, WM_CHAR, static_cast<WPARAM>(static_cast<unsigned char>(*p)), 1);
	}
}


Step const ObjectsScript[] = {
	// Section 1: Verify 6 tabs, SETTINGS top-bar button, Neutral & Special in sides, and find staging pad.
	{3, [] {
		Reset_Known_State();
		if (!(Active() && Editing() && MapSession::Is_Open())) {
			Check(false, "Objects check opens at frame 0 with a map file");
			Skip_To_Section("finish", "map editor session not open");
			return;
		}
		Check(true, "Objects check opens at frame 0 with a map file");
		S.Frame = Frame;
		S.Units = Units.Count();
		S.Soldiers = Infantry.Count();
		S.O_BldgBefore = Buildings.Count();
		S.O_AirBefore = Aircraft.Count();
		S.O_TerrainBefore = int(MapObjects::Read_Terrain(MapSession::Project().Text()).size());
		S.O_SmudgeBefore = int(MapObjects::Read_Smudges(MapSession::Project().Text()).size());
		S.O_StartIdx = (PlayerPtr && PlayerPtr->SpawnWaypoint == 1) ? 2 : 1;
		Check(Bar::Of(Action::SETTINGS).W > 0 && Bar::WIDTH == 1650 && Can(Action::SETTINGS),
			"top bar includes SETTINGS button beside SCRIPTING");
		Check(Hud_Palette_Rect({Action::TAB, STRUCTURES_TAB}).Is_Valid()
			&& Hud_Palette_Rect({Action::TAB, DEFENCES_TAB}).Is_Valid()
			&& Hud_Palette_Rect({Action::TAB, INFANTRY_TAB}).Is_Valid()
			&& Hud_Palette_Rect({Action::TAB, VEHICLE_TAB}).Is_Valid()
			&& Hud_Palette_Rect({Action::TAB, GROUND_TAB}).Is_Valid()
			&& Hud_Palette_Rect({Action::TAB, FEATURES_TAB}).Is_Valid(),
			"sidebar renders all 6 editor tabs");
		for (int seat : Palette_Sides()) {
			if (seat >= 0 && seat < Houses.Count() && Houses[seat] && Houses[seat]->Class) {
				if (stricmp(Houses[seat]->Class->Name(), "Neutral") == 0) S.O_NeutralSeat = seat;
				if (stricmp(Houses[seat]->Class->Name(), "Special") == 0) S.O_SpecialSeat = seat;
			}
		}
		Check(S.O_NeutralSeat >= 0 && S.O_SpecialSeat >= 0, "Neutral and Special stand in the side list");
		Cell anchor = PlayerPtr && Units.Count() > 0 ? Units[0]->PositionCoord.As_Cell() : Cell(64, 64);
		for (int i = 0; i < Units.Count(); ++i) {
			if (Units[i] && Units[i]->House == PlayerPtr && !Units[i]->IsInLimbo) {
				anchor = Units[i]->PositionCoord.As_Cell();
				S.O_OrderUnit = Units[i]->Fetch_ID();
				break;
			}
		}
		Cell const pad = Find_Pad_Near(anchor, 12, 12, 40);
		S.O_PadReady = (pad != CELL_NONE);
		Check(S.O_PadReady, "found open 12x12 staging pad");
		if (!S.O_PadReady) {
			Skip_To_Section("settings", "no 12x12 staging pad");
			return;
		}
		S.O_Spot = Cell(pad.X + 1, pad.Y + 1);
		S.O_Unit2 = Cell(pad.X + 3, pad.Y + 1);
		S.O_Inf = Cell(pad.X + 1, pad.Y + 3);
		S.O_Air = Cell(pad.X + 3, pad.Y + 3);
		S.O_Bldg = Cell(pad.X + 6, pad.Y + 1);
		S.O_Civ = Cell(pad.X + 6, pad.Y + 5);
		S.O_Tree = Cell(pad.X + 1, pad.Y + 6);
		S.O_TibA = Cell(pad.X + 2, pad.Y + 8);
		S.O_TibB = Cell(pad.X + 5, pad.Y + 8);
		S.O_WallA = Cell(pad.X + 1, pad.Y + 10);
		S.O_WallB = Cell(pad.X + 5, pad.Y + 11);
		S.O_Overlay = Cell(pad.X + 8, pad.Y + 9);
		S.O_Smudge = Cell(pad.X + 9, pad.Y + 7);
		S.O_Start = Cell(pad.X + 10, pad.Y + 10);
		Look_At_Objects_Pad();
	}, "setup"},

	// Section 2: Tab 3 vehicles + aircraft row, place two Titans (turning 2nd with R), Move/Remove/Undo, Infantry, Aircraft.
	{5, [] {
		Reset_Known_State();
		Look_At_Objects_Pad();
		S.O_SawAircraft = false;
		S.O_AirAligned = true;
		S.O_VehAfterAir = false;
		S.O_AirStillShot = false;
		S.O_AirLastShot = false;
		Try_Push(Action::TAB, VEHICLE_TAB, "Vehicle tab is visible");
	}, "vehicles"},
	{4, [] {
		for (int slot = 0; Hud_Palette_Rect({Action::CARD, slot}).Is_Valid(); ++slot) {
			TechnoTypeClass const * const t = Palette_Type(slot);
			if (!t) continue;
			if (t->RTTI == RTTI_AIRCRAFTTYPE) {
				if (!S.O_SawAircraft && (slot % SidebarClass::GRID_COLUMNS) != 0) S.O_AirAligned = false;
				S.O_SawAircraft = true;
			} else if (S.O_SawAircraft) {
				S.O_VehAfterAir = true;
			}
		}
		if (S.O_SawAircraft && !S.O_AirStillShot) {
			Still("objects-01-vehicles-aircraft");
			S.O_AirStillShot = true;
		} else if (S.O_SawAircraft && S.O_AirStillShot && !S.O_AirLastShot && Palette_Page() + 1 == Palette_Pages()) {
			Still("objects-01b-aircraft-last");
			S.O_AirLastShot = true;
		}
		if (Palette_Page() + 1 < Palette_Pages()) {
			if (!Try_Push(Action::PAGE, 1, "Tab 3 next page button")) return;
			if (Wait_Or_Timeout(80, "objects: page through Tab 3 for aircraft alignment")) return;
			Skip_To_Section(nullptr, "Tab 3 paging timed out");
			return;
		}
		S.Idle = 0;
		Check(S.O_SawAircraft && S.O_AirAligned && !S.O_VehAfterAir,
			"Tab 3 places aircraft on their own aligned row after vehicles");
		if (!S.O_AirStillShot) Still("objects-01-vehicles-aircraft");
	}},
	{4, [] {
		if (Palette_Page() > 0) {
			if (!Try_Push(Action::PAGE, -1, "Tab 3 previous page button")) return;
			if (Wait_Or_Timeout(80, "objects: rewind Tab 3 to page 0")) return;
			Skip_To_Section(nullptr, "Tab 3 rewind timed out");
			return;
		}
		S.Idle = 0;
	}},
	{5, [] {
		int const mmch = Try_Card_Of("MMCH");
		if (!Section_Need(mmch >= 0, "Titan card on Tab 3")) return;
		Try_Push(Action::CARD, mmch, "Titan card button");
	}},
	{5, [] {
		Check(Tool_In_Hand() == Tool::PLACE && Editor_Bar_Option_Bounds(BarAction::OBJ_FACING).W > 0,
			"placing a unit shows Facing option on bottom bar");
		Ensure_Cell_Clear(S.O_Spot);
		Click(Screen_Of(S.O_Spot));
	}},
	{5, [] {
		if (!Section_Need(Unit_At_Cell(S.O_Spot) != nullptr && !MapObjects::Read_Units(MapSession::Project().Text()).empty(),
			"placed unit writes [Units] entry and spawns live")) return;
		int const before_dir = Objects::Place_Facing();
		Press(KN_R);
		S.G_OptBefore = before_dir;
	}},
	{5, [] {
		Check(Objects::Place_Facing() != S.G_OptBefore, "R rotates placing facing");
		Ensure_Cell_Clear(S.O_Unit2);
		Click(Screen_Of(S.O_Unit2));
	}},
	{5, [] {
		UnitClass * const u2 = Unit_At_Cell(S.O_Unit2);
		if (!Section_Need(u2 != nullptr, "second unit placed with rotated facing")) return;
		Press(KN_ESC);
		Unselect_All();
		if (UnitClass * const u1 = Unit_At_Cell(S.O_Spot)) u1->Select();
		Try_Push(Action::MOVE, 0, "Move button");
	}},
	{5, [] {
		Cell const moved(S.O_Spot.X, S.O_Spot.Y + 1);
		Ensure_Cell_Clear(moved);
		Click(Screen_Of(moved));
	}},
	{5, [] {
		Check(Unit_At_Cell(Cell(S.O_Spot.X, S.O_Spot.Y + 1)) != nullptr, "bound unit moves in map text");
		Try_Push(Action::UNDO, 0, "Undo button after Move");
	}},
	{5, [] {
		Check(Unit_At_Cell(S.O_Spot) != nullptr, "Move undoes cleanly");
		Unselect_All();
		if (UnitClass * const u2 = Unit_At_Cell(S.O_Unit2)) u2->Select();
		Try_Push(Action::REMOVE, 0, "Remove button");
	}},
	{5, [] {
		Check(Unit_At_Cell(S.O_Unit2) == nullptr, "bound unit removes from map text");
		Try_Push(Action::UNDO, 0, "Undo button after Remove");
	}},
	{5, [] {
		Check(Unit_At_Cell(S.O_Unit2) != nullptr, "Remove undoes cleanly");
		Try_Push(Action::TAB, INFANTRY_TAB, "Infantry tab");
	}},
	{5, [] {
		int const e1 = Try_Card_Of("E1");
		Try_Push(Action::CARD, e1 >= 0 ? e1 : 0, "Infantry card");
	}},
	{5, [] {
		Ensure_Cell_Clear(S.O_Inf);
		Click(Screen_Of(S.O_Inf));
	}},
	{5, [] {
		Check(Infantry.Count() == S.Soldiers + 1 && !MapObjects::Read_Infantry(MapSession::Project().Text()).empty(),
			"placed infantry writes [Infantry] and spawns live");
		Try_Push(Action::TAB, VEHICLE_TAB, "Vehicle tab for aircraft");
	}},
	{4, [] {
		int air_slot = -1;
		for (int slot = 0; Hud_Palette_Rect({Action::CARD, slot}).Is_Valid(); ++slot) {
			TechnoTypeClass const * const t = Palette_Type(slot);
			if (t && t->RTTI == RTTI_AIRCRAFTTYPE) {
				air_slot = slot;
				break;
			}
		}
		if (air_slot < 0 && Palette_Page() + 1 < Palette_Pages()) {
			if (!Try_Push(Action::PAGE, 1, "Tab 3 next page for aircraft")) return;
			if (Wait_Or_Timeout(80, "objects: find aircraft card on Tab 3")) return;
			Skip_To_Section(nullptr, "aircraft search timed out");
			return;
		}
		S.Idle = 0;
		if (!Section_Need(air_slot >= 0, "found aircraft card on Tab 3")) return;
		Try_Push(Action::CARD, air_slot, "Aircraft card");
	}},
	{5, [] {
		Ensure_Cell_Clear(S.O_Air);
		Click(Screen_Of(S.O_Air));
	}},
	{5, [] {
		Check(Aircraft.Count() == S.O_AirBefore + 1 && !MapObjects::Read_Aircraft(MapSession::Project().Text()).empty(),
			"placed aircraft writes [Aircraft] and spawns live");
		Press(KN_ESC);
	}},

	// Section 3: Defences tab, Structures tab Power Plant + Power Turbine upgrade + selected building bottom bar.
	{5, [] {
		Reset_Known_State();
		Look_At_Objects_Pad();
		Try_Push(Action::TAB, DEFENCES_TAB, "Defences tab");
	}, "structures"},
	{5, [] {
		TechnoTypeClass const * const t0 = Palette_Type(0);
		Check(Palette_Tab() == DEFENCES_TAB && t0 && t0->RTTI == RTTI_BUILDINGTYPE
			&& SidebarClass::Is_Defense_Building(t0->Fetch_Heap_ID()),
			"Defences tab lists defense buildings");
		Still("objects-02-defences");
		Try_Push(Action::TAB, STRUCTURES_TAB, "Structures tab");
	}},
	{5, [] {
		if (PlayerPtr && Palette_Side() != PlayerPtr->HeapID) {
			Try_Push(Action::SIDE, PlayerPtr->HeapID, "Player side for Structures");
		}
	}},
	{5, [] {
		int slot = Try_Card_Of("GAPOWR");
		if (slot < 0) slot = Try_Card_Of("NAPOWR");
		if (!Section_Need(slot >= 0, "Power Plant card on Structures tab")) return;
		Try_Push(Action::CARD, slot, "Power Plant card");
	}},
	{5, [] {
		Check(Editor_Bar_Option_Bounds(BarAction::BASE_PLAN).W > 0,
			"building tab shows Base plan option on bottom bar");
		Ensure_Cell_Clear(S.O_Bldg);
		Hover_Cell(S.O_Bldg);
	}},
	{3, [] {
		Still("objects-03-building-preview");
		Ground::Set_Test_Pointer(nullptr);
		Click(Screen_Of(S.O_Bldg));
	}},
	{5, [] {
		if (!Section_Need(Buildings.Count() == S.O_BldgBefore + 1, "Power Plant placed live and in [Structures]")) return;
	}},
	{4, [] {
		int const upg = Try_Card_Of("GAPOWRUP");
		if (upg >= 0) {
			S.Idle = 0;
			Try_Push(Action::CARD, upg, "Power Turbine card");
			return;
		}
		if (Palette_Page() + 1 < Palette_Pages()) {
			if (!Try_Push(Action::PAGE, 1, "Structures next page for GAPOWRUP")) return;
			if (Wait_Or_Timeout(80, "objects: find Power Turbine card on Structures tab")) return;
			Skip_To_Section(nullptr, "GAPOWRUP search timed out");
			return;
		}
		S.Idle = 0;
		Section_Need(false, "Power Turbine card on Structures tab");
	}},
	{5, [] {
		if (Tool_In_Hand() == Tool::PLACE) {
			Ensure_Cell_Clear(S.O_Bldg);
			Click(Screen_Of(S.O_Bldg));
		}
	}},
	{5, [] {
		bool has_upg = false;
		for (MapObjects::Structure const & st : MapObjects::Read_Structures(MapSession::Project().Text())) {
			if (st.At.X == S.O_Bldg.X && st.At.Y == S.O_Bldg.Y && st.UpgradeCount > 0) has_upg = true;
		}
		Check(has_upg, "placing Power Turbine onto Power Plant writes upgrade slot");
		Press(KN_ESC);
		Unselect_All();
	}},
	{5, [] {
		BuildingClass * const b = Map[S.O_Bldg].Cell_Building();
		if (!Section_Need(b != nullptr, "placed Power Plant is selectable")) return;
		b->Select();
	}},
	{5, [] {
		Check(Editor_Bar_Option_Bounds(BarAction::OBJ_SIDE).W > 0
			&& Editor_Bar_Option_Bounds(BarAction::OBJ_FACING).W > 0
			&& Editor_Bar_Option_Bounds(BarAction::OBJ_HEALTH).W > 0
			&& Editor_Bar_Option_Bounds(BarAction::OBJ_MORE).W > 0,
			"selected placed building shows properties in the bottom bar");
		Still("objects-03b-building-selected");
		Unselect_All();
	}},

	// Section 4: Base plan mode on Structures tab.
	{5, [] {
		Reset_Known_State();
		Look_At_Objects_Pad();
		Try_Push(Action::TAB, STRUCTURES_TAB, "Structures tab for Base plan");
	}, "baseplan"},
	{5, [] {
		if (PlayerPtr && Palette_Side() != PlayerPtr->HeapID) {
			Try_Push(Action::SIDE, PlayerPtr->HeapID, "Player side for Base plan");
		}
	}},
	{4, [] {
		if (Palette_Page() > 0) {
			if (!Try_Push(Action::PAGE, -1, "Structures previous page for Base plan")) return;
			if (Wait_Or_Timeout(80, "objects: rewind Structures tab for Base plan")) return;
			Skip_To_Section(nullptr, "Structures rewind timed out");
			return;
		}
		S.Idle = 0;
	}},
	{5, [] {
		int slot = Try_Card_Of("GAPOWR");
		if (slot < 0) slot = Try_Card_Of("NAPOWR");
		if (slot < 0) slot = 0;
		Try_Push(Action::CARD, slot, "Building card for Base plan");
	}},
	{5, [] {
		S.O_BaseBefore = int(MapObjects::Read_Base_Nodes(MapSession::Project().Text(), Objects::Map_House_Name(PlayerPtr)).size());
		Try_Click_Bar_Option(BarAction::BASE_PLAN, 0, "Base plan button on bottom bar");
	}},
	{5, [] {
		if (!Section_Need(Objects::Is_Base_Plan_Mode(), "Base plan button toggles Base plan mode on")) return;
		Cell const bp_cell(S.O_Bldg.X, S.O_Bldg.Y + 3);
		Ensure_Cell_Clear(bp_cell);
		Click(Screen_Of(bp_cell));
	}},
	{5, [] {
		int const after = int(MapObjects::Read_Base_Nodes(MapSession::Project().Text(), Objects::Map_House_Name(PlayerPtr)).size());
		Check(after == S.O_BaseBefore + 1, "Base plan click adds BaseNode to house section");
		Still("objects-04-baseplan");
		Try_Click_Bar_Option(BarAction::BASE_PLAN, 0, "Base plan toggle off");
	}},
	{5, [] {
		Check(!Objects::Is_Base_Plan_Mode(), "Base plan toggles back off");
	}},

	// Section 5: Neutral side civilian buildings first + place civilian building.
	{5, [] {
		Reset_Known_State();
		Look_At_Objects_Pad();
		if (!Section_Need(S.O_NeutralSeat >= 0, "Neutral side seat available")) return;
		Try_Push(Action::TAB, STRUCTURES_TAB, "Structures tab for Neutral civilian");
	}, "civilian"},
	{5, [] {
		Try_Push(Action::SIDE, S.O_NeutralSeat, "Neutral side button");
	}},
	{5, [] {
		TechnoTypeClass const * const first = Palette_Type(0);
		Check(first && first->RTTI == RTTI_BUILDINGTYPE && first->Get_Ownable() == 0,
			"Neutral side lists civilian buildings first");
		Still("objects-04b-civilian");
		int pick_slot = -1;
		HouseClass * const nh = (S.O_NeutralSeat >= 0 && S.O_NeutralSeat < Houses.Count()) ? Houses[S.O_NeutralSeat] : nullptr;
		for (int slot = 0; Hud_Palette_Rect({Action::CARD, slot}).Is_Valid(); ++slot) {
			TechnoTypeClass const * const t = Palette_Type(slot);
			if (!t || t->RTTI != RTTI_BUILDINGTYPE || t->Get_Ownable() != 0) continue;
			auto const * const bt = static_cast<BuildingTypeClass const *>(t);
			if (bt->IsInvisibleInGame || bt->Width() > 2 || bt->Height() > 2) continue;
			if (nh && Objects::Check_Techno_Place(t, nh, S.O_Civ, false).Valid) {
				pick_slot = slot;
				break;
			}
		}
		if (!Section_Need(pick_slot >= 0, "found <=2x2 placeable civilian building on Neutral page 0")) return;
		Try_Push(Action::CARD, pick_slot, "Civilian building card");
	}},
	{5, [] {
		Ensure_Cell_Clear(S.O_Civ);
		Click(Screen_Of(S.O_Civ));
	}},
	{5, [] {
		bool found_neutral = false;
		for (MapObjects::Structure const & st : MapObjects::Read_Structures(MapSession::Project().Text())) {
			if (st.At.X == S.O_Civ.X && st.At.Y == S.O_Civ.Y && stricmp(st.House.c_str(), "Neutral") == 0) {
				found_neutral = true;
			}
		}
		Check(found_neutral, "civilian building placed for Neutral writes House=Neutral");
		if (PlayerPtr) Try_Push(Action::SIDE, PlayerPtr->HeapID, "restore Player side");
	}},

	// Section 6a: Features tab (6 kinds in 3 + 3) + Trees.
	{5, [] {
		Reset_Known_State();
		Look_At_Objects_Pad();
		Try_Push(Action::TAB, FEATURES_TAB, "Features tab");
	}, "features-trees"},
	{5, [] {
		Check(Palette_Tab() == FEATURES_TAB && Objects::Kind_Count() == 6
			&& Kind_Row_Count(6) == 2 && Kind_Per_Row(6) == 3,
			"Features tab opens with 6 kinds in 3 + 3");
		Still("objects-05-features-tab");
		Try_Push(Action::SIDE, int(FeatureKind::TREES), "Features Trees kind");
	}},
	{5, [] {
		int const card = Try_Find_Feature_Card(Objects::CardKind::TERRAIN);
		if (!Section_Need(card >= 0, "Tree card on Features -> Trees")) return;
		Try_Push(Action::CARD, card, "Tree card");
	}},
	{5, [] {
		Ensure_Cell_Clear(S.O_Tree);
		Click(Screen_Of(S.O_Tree));
	}},
	{5, [] {
		Check(int(MapObjects::Read_Terrain(MapSession::Project().Text()).size()) == S.O_TerrainBefore + 1,
			"tree placed into [Terrain]");
	}},

	// Section 6b: Features -> Tiberium (brush size + density on bottom bar + drag stroke).
	{5, [] {
		Reset_Known_State();
		Look_At_Objects_Pad();
		Try_Push(Action::TAB, FEATURES_TAB, "Features tab for Tiberium");
	}, "features-tiberium"},
	{5, [] {Try_Push(Action::SIDE, int(FeatureKind::TIBERIUM), "Features Tiberium kind");}},
	{5, [] {
		int const card = Try_Find_Feature_Card(Objects::CardKind::TIBERIUM);
		if (!Section_Need(card >= 0, "Tiberium card on Features -> Tiberium")) return;
		Try_Push(Action::CARD, card, "Tiberium card");
	}},
	{5, [] {
		Check(Editor_Bar_Option_Bounds(BarAction::TIB_BRUSH_SIZE, 3).W > 0
			&& Editor_Bar_Option_Bounds(BarAction::TIB_DENSITY).W > 0,
			"Tiberium tool shows brush sizes and density on bottom bar");
		Try_Click_Bar_Option(BarAction::TIB_BRUSH_SIZE, 3, "Tiberium brush size 3 button");
	}},
	{5, [] {
		Check(Objects::Tib_Brush_Size() == 3, "Tiberium brush size switches to 3");
		Try_Click_Bar_Option(BarAction::TIB_DENSITY, 0, "Tiberium density button");
	}},
	{5, [] {
		Still("objects-06-tiberium-bar");
		Ensure_Cell_Clear(S.O_TibA);
		Hover_Cell(S.O_TibA);
		Mouse(WM_LBUTTONDOWN, S.G_Hover);
	}},
	{5, [] {
		if (!Section_Need(Objects::Is_Dragging(), "LMB press starts Tiberium drag")) return;
		std::string msg;
		Objects::Drag_Move(S.O_TibB, msg);
		Ensure_Cell_Clear(S.O_TibB);
		Hover_Cell(S.O_TibB);
		Mouse(WM_LBUTTONUP, S.G_Hover);
	}},
	{5, [] {
		Ground::Set_Test_Pointer(nullptr);
		MapLand::Land const * const land = Ground::Current_Land();
		MapLand::Cell const * const tc = land ? land->Get(S.O_TibA.X, S.O_TibA.Y) : nullptr;
		Check(!Objects::Is_Dragging() && tc && tc->Overlay != MapLand::OVERLAY_NONE,
			"Tiberium drag paints overlay cells");
	}},

	// Section 6c: Features -> Walls (L-shaped wall line drag).
	{5, [] {
		Reset_Known_State();
		Look_At_Objects_Pad();
		Try_Push(Action::TAB, FEATURES_TAB, "Features tab for Walls");
	}, "features-walls"},
	{5, [] {Try_Push(Action::SIDE, int(FeatureKind::WALLS), "Features Walls kind");}},
	{5, [] {
		int const card = Try_Find_Feature_Card(Objects::CardKind::WALL);
		if (!Section_Need(card >= 0, "Wall card on Features -> Walls")) return;
		Still("objects-06b-walls");
		Try_Push(Action::CARD, card, "Wall card");
	}},
	{5, [] {
		Ensure_Cell_Clear(S.O_WallA);
		Hover_Cell(S.O_WallA);
		Mouse(WM_LBUTTONDOWN, S.G_Hover);
	}},
	{5, [] {
		if (!Section_Need(Objects::Is_Dragging(), "LMB press starts wall line drag")) return;
		std::string msg;
		Objects::Drag_Move(S.O_WallB, msg);
		Ensure_Cell_Clear(S.O_WallB);
		Hover_Cell(S.O_WallB);
		Mouse(WM_LBUTTONUP, S.G_Hover);
	}},
	{5, [] {
		Ground::Set_Test_Pointer(nullptr);
		MapLand::Land const * const land = Ground::Current_Land();
		MapLand::Cell const * const wa = land ? land->Get(S.O_WallA.X, S.O_WallA.Y) : nullptr;
		MapLand::Cell const * const wb = land ? land->Get(S.O_WallB.X, S.O_WallB.Y) : nullptr;
		Check(!Objects::Is_Dragging() && wa && wb && wa->Overlay != MapLand::OVERLAY_NONE && wb->Overlay != MapLand::OVERLAY_NONE,
			"wall drag lays an L-shaped wall line");
	}},

	// Section 6d: Features -> Overlays (single-cell crate / prop).
	{5, [] {
		Reset_Known_State();
		Look_At_Objects_Pad();
		Try_Push(Action::TAB, FEATURES_TAB, "Features tab for Overlays");
	}, "features-overlays"},
	{5, [] {Try_Push(Action::SIDE, int(FeatureKind::OVERLAYS), "Features Overlays kind");}},
	{5, [] {
		int const card = Try_Find_Feature_Card(Objects::CardKind::OVERLAY);
		if (!Section_Need(card >= 0, "Overlay card on Features -> Overlays")) return;
		Still("objects-06c-overlays");
		Try_Push(Action::CARD, card, "Overlay card");
	}},
	{5, [] {
		Ensure_Cell_Clear(S.O_Overlay);
		Click(Screen_Of(S.O_Overlay));
	}},
	{5, [] {
		MapLand::Land const * const land = Ground::Current_Land();
		MapLand::Cell const * const oc = land ? land->Get(S.O_Overlay.X, S.O_Overlay.Y) : nullptr;
		Check(oc && oc->Overlay != MapLand::OVERLAY_NONE, "single-cell overlay placed");
	}},

	// Section 6e: Features -> Smudges.
	{5, [] {
		Reset_Known_State();
		Look_At_Objects_Pad();
		Try_Push(Action::TAB, FEATURES_TAB, "Features tab for Smudges");
	}, "features-smudges"},
	{5, [] {Try_Push(Action::SIDE, int(FeatureKind::SMUDGES), "Features Smudges kind");}},
	{5, [] {
		int const card = Try_Find_Feature_Card(Objects::CardKind::SMUDGE);
		if (!Section_Need(card >= 0, "Smudge card on Features -> Smudges")) return;
		Still("objects-06d-smudges");
		Try_Push(Action::CARD, card, "Smudge card");
	}},
	{5, [] {
		Ensure_Cell_Clear(S.O_Smudge);
		Click(Screen_Of(S.O_Smudge));
	}},
	{5, [] {
		Check(int(MapObjects::Read_Smudges(MapSession::Project().Text()).size()) == S.O_SmudgeBefore + 1,
			"smudge placed into [Smudge]");
	}},

	// Section 6f: Features -> Starts (select unused start plate via bottom bar and place on map).
	{5, [] {
		Reset_Known_State();
		Look_At_Objects_Pad();
		Try_Push(Action::TAB, FEATURES_TAB, "Features tab for Starts");
	}, "features-starts"},
	{5, [] {Try_Push(Action::SIDE, int(FeatureKind::STARTS), "Features Starts kind");}},
	{5, [] {
		int const card = Try_Find_Feature_Card(Objects::CardKind::START, 0);
		if (!Section_Need(card >= 0, "Start 1 card on Features -> Starts")) return;
		Try_Push(Action::CARD, card, "Start 1 card");
	}},
	{5, [] {
		int const plate = S.O_StartIdx + 1;
		Check(Editor_Bar_Option_Bounds(BarAction::START_NUMBER, plate).W > 0,
			"Starts tool shows 1..8 plates on bottom bar");
		Try_Click_Bar_Option(BarAction::START_NUMBER, plate, "Start plate button on bottom bar");
	}},
	{5, [] {
		Check(Objects::Active_Start() == S.O_StartIdx, "clicking start plate selects target start");
		Ensure_Cell_Clear(S.O_Start);
		Click(Screen_Of(S.O_Start));
	}},
	{5, [] {
		Check(MapObjects::Find_Start_At(MapSession::Project().Text(), {S.O_Start.X, S.O_Start.Y}) == S.O_StartIdx,
			"Start waypoint written to [Waypoints]");
		Still("objects-07-starts");
		Press(KN_ESC);
	}},

	// Section 7: Multi-select 2 placed units, bottom-bar batch edit, Undo/Redo across tabs, Object Properties page.
	{5, [] {
		Reset_Known_State();
		Look_At_Objects_Pad();
		UnitClass * const u1 = Unit_At_Cell(S.O_Spot);
		UnitClass * const u2 = Unit_At_Cell(S.O_Unit2);
		if (!Section_Need(u1 != nullptr && u2 != nullptr, "both placed Titans ready for multi-select")) return;
		u1->Select();
		u2->Select();
	}, "multiselect"},
	{5, [] {
		Check(Editor_Bar_Option_Bounds(BarAction::OBJ_SIDE).W > 0
			&& Editor_Bar_Option_Bounds(BarAction::OBJ_FACING).W > 0
			&& Editor_Bar_Option_Bounds(BarAction::OBJ_HEALTH).W > 0
			&& Editor_Bar_Option_Bounds(BarAction::OBJ_RANK).W > 0
			&& Editor_Bar_Option_Bounds(BarAction::OBJ_MORE).W > 0,
			"multi-selected units show Side, Facing, Health, Rank and More... on bottom bar");
		Still("objects-08-multiselect");
		S.O_UndoBefore = MapSession::Project().Text().Bytes();
		Try_Click_Bar_Option(BarAction::OBJ_RANK, 0, "bottom-bar Rank button");
	}},
	{5, [] {
		S.O_UndoAfter = MapSession::Project().Text().Bytes();
		std::vector<MapObjects::ObjectRef> const sel = MapObjects::Live_Selected();
		MapObjects::SelectionSummary const sum = MapObjects::Summarize_Selection(MapSession::Project().Text(), sel);
		Check(sel.size() == 2 && sum.Rank.Present && !sum.Rank.Mixed && sum.Rank.Value == MapObjects::RANK_VETERAN,
			"bottom-bar Rank click promotes both selected units together");
		Try_Push(Action::TAB, STRUCTURES_TAB, "Structures tab for unified Undo");
	}},
	{5, [] {Try_Push(Action::UNDO, 0, "Undo across tabs");}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.O_UndoBefore,
			"unified Undo across tabs reverts batch rank edit in one step");
		Press(KN_Y | KN_CTRL_BIT);
	}},
	{5, [] {
		Check(MapSession::Project().Text().Bytes() == S.O_UndoAfter,
			"unified Redo restores batch rank edit");
		Expect_Any_Modal("objects-09-properties");
		Try_Click_Bar_Option(BarAction::OBJ_MORE, 0, "More... button for Object Properties");
	}},
	{5, [] {
		if (SpecialDialog != SDLG_NONE) {
			if (Wait_Or_Timeout(80, "objects: Object Properties dialog close")) return;
			Skip_To_Section(nullptr, "Object Properties dialog timed out");
			return;
		}
		S.Idle = 0;
		Check(S.DialogSeen && !S.DialogTimedOut, "More... opens Object Properties page");
		std::vector<MapObjects::ObjectRef> const sel_refs = MapObjects::Live_Selected();
		MapObjects::PropertyPatch prop_patch;
		prop_patch.Group = 3;
		prop_patch.Health = 192;
		bool const prop_ok = Objects::Commit_Object_Change("Edit object properties", [&](MapText::Document & doc) {
			MapObjects::Apply_Property_Patch(doc, sel_refs, prop_patch);
		}, &sel_refs);
		MapObjects::SelectionSummary const after_prop = MapObjects::Summarize_Selection(MapSession::Project().Text(), sel_refs);
		Check(prop_ok && after_prop.Group.Present && !after_prop.Group.Mixed && after_prop.Group.Value == 3
			&& after_prop.Health.Present && !after_prop.Health.Mixed && after_prop.Health.Value == 192,
			"PropertyPatch batch-edits selected objects and syncs live");
	}},

	// Section 8: Map Settings page & MapSettings::Write/Read round-trip.
	{5, [] {
		Reset_Known_State();
		Expect_Any_Modal("objects-10-settings");
		Try_Push(Action::SETTINGS, 0, "SETTINGS top-bar button");
	}, "settings"},
	{5, [] {
		if (SpecialDialog != SDLG_NONE) {
			if (Wait_Or_Timeout(80, "objects: Map Settings dialog close")) return;
			Skip_To_Section(nullptr, "Map Settings dialog timed out");
			return;
		}
		S.Idle = 0;
		Check(S.DialogSeen && !S.DialogTimedOut, "SETTINGS button opens Map Settings page");
		MapSettings::Settings const before_cfg = MapSettings::Read(MapSession::Project().Text());
		MapSettings::Settings after_cfg = before_cfg;
		after_cfg.Author = "ObjectsTestAuthor";
		after_cfg.Theater = "SNOW";
		after_cfg.Light.Ambient = 0.9;
		after_cfg.Light.HasIonKeys = true;
		after_cfg.Light.IonAmbient = 0.6;
		after_cfg.Special.IonStorms = !before_cfg.Special.IonStorms;
		after_cfg.Mission.Briefing = "Objects check briefing line.";
		after_cfg.Mission.Intro = "INTRO";
		bool const wrote = MapSession::Change_Text("Edit map settings", [&](MapText::Document & doc) {
			MapSettings::Write(doc, before_cfg, after_cfg);
		});
		MapSettings::Settings const read_back = MapSettings::Read(MapSession::Project().Text());
		Check(wrote && read_back.Author == "ObjectsTestAuthor" && read_back.Theater == before_cfg.Theater
			&& read_back.Light.HasIonKeys && std::abs(read_back.Light.Ambient - 0.9) < 0.01
			&& std::abs(read_back.Light.IonAmbient - 0.6) < 0.01
			&& read_back.Special.IonStorms == after_cfg.Special.IonStorms
			&& read_back.Mission.Briefing == "Objects check briefing line."
			&& read_back.Mission.Intro == "INTRO",
			"MapSettings::Write/Read round-trips Basic, Lighting+storm, SpecialFlags, Briefing, films and keeps Theater read-only");
	}},

	// Section 9: Save As -> Reset -> verify Same_Live & Same_Ground at frame 0.
	{5, [] {
		Reset_Known_State();
		Delete_Stale_Test_Map("ObjectsTest");
		S.DialogCalls = 0;
		S.DialogPhase = 0;
		S.DialogSeen = false;
		S.DialogTimedOut = false;
		SetTimer(nullptr, 0, 300, Save_Objects_Timer);
		Try_Push(Action::SAVE_AS, 0, "Save As button");
	}, "save-reset"},
	{5, [] {
		if (SpecialDialog != SDLG_NONE) {
			if (Wait_Or_Timeout(100, "objects: Save As dialog close")) return;
			Skip_To_Section(nullptr, "Save As dialog timed out");
			return;
		}
		S.Idle = 0;
		Check(S.DialogSeen && !S.DialogTimedOut && !MapSession::Is_Unsaved(), "Save As saves map cleanly");
		MapLive::Remember_Ground();
		Try_Push(Action::RESET, 0, "Reset button");
	}},
	{2, [] {
		if (Is_Restart_Due() || !Editing() || Frame != S.Frame || MapSession::Is_Ground_Dirty() || MapSession::Is_Ahead_Of_Battle()) {
			if (Wait_Or_Timeout(100, "objects: Reset reload to frame 0")) return;
			Skip_To_Section(nullptr, "Reset reload timed out");
			return;
		}
		S.Idle = 0;
		std::string diff;
		bool const same_live = MapObjects::Same_Live(MapSession::Project().Text(), diff);
		if (!same_live) DebugString("LivePlay objects: Same_Live diff: %s\n", diff.c_str());
		Check(same_live, "frame-0 objects match map text after Reset (Same_Live)");
		std::string gdiff;
		bool const same_ground = MapLive::Same_Ground(gdiff);
		if (!same_ground) DebugString("LivePlay objects: Same_Ground diff: %s\n", gdiff.c_str());
		Check(same_ground, "frame-0 ground matches after Reset (Same_Ground)");
		Still("objects-11-after-reset");
	}},

	// Section 9b: Sidebar search (Ctrl+F, hotkey isolation, cross-tab match & place, no-match, Esc x2, tab click ends it).
	{5, [] {
		Reset_Known_State();
		if (Palette_List_View()) Set_Palette_List_View(false);
		Look_At_Objects_Pad();
		Try_Push(Action::TAB, VEHICLE_TAB, "Vehicle tab before search");
	}, "search"},
	{5, [] {
		if (PlayerPtr && Palette_Side() != PlayerPtr->HeapID) {
			Try_Push(Action::SIDE, PlayerPtr->HeapID, "Player side before search");
		}
	}},
	{5, [] {
		Check(Hud_Palette_Rect({Action::SEARCH, 0}).Is_Valid() && Hud_Palette_Rect({Action::VIEW_TOGGLE, 0}).Is_Valid(),
			"search field and list toggle sit in sidebar strip");
		S.O_SearchFacing = Objects::Place_Facing();
		S.O_SearchCamX = TacticalMap ? TacticalMap->TacPixelX : 0;
		S.O_SearchCamY = TacticalMap ? TacticalMap->TacPixelY : 0;
		S.O_SearchMapBefore = MapSession::Project().Text().Bytes();
		Press(KN_F | KN_CTRL_BIT);
	}},
	{4, [] {
		if (!Section_Need(Search_Focused(), "Ctrl+F focuses sidebar search field")) return;
		// Typing hotkey letters, Space, Ctrl+Z, and arrows must stay inside search and trigger nothing else.
		Press(KN_R);
		Type_Search_Chars("r");
		Press(KN_SPACE);
		Press(KN_B);
		Press(KN_LEFT);
	}},
	{12, [] {
		Check(Search_Focused() && Search_Text() == "r" && Search_Caret_Pos() == 0
			&& Objects::Place_Facing() == S.O_SearchFacing
			&& Editing() && !Objects::Is_Base_Plan_Mode()
			&& (!TacticalMap || (TacticalMap->TacPixelX == S.O_SearchCamX && TacticalMap->TacPixelY == S.O_SearchCamY)),
			"hotkey letters, Space and arrows inside search field do nothing else");
		Press(KN_Z | KN_CTRL_BIT);
	}},
	{5, [] {
		Check(Search_Focused() && Search_Text().empty()
			&& MapSession::Project().Text().Bytes() == S.O_SearchMapBefore,
			"Ctrl+Z inside search field undoes search text without triggering map undo");
		// Search a word that lives on another tab (Structures) while Vehicles tab is open.
		Type_Search_Chars("power");
	}},
	{5, [] {
		bool has_structures = false;
		for (SearchHeadingSlot const & h : Search_Page_Headings()) {
			if (h.Tab == STRUCTURES_TAB) has_structures = true;
		}
		Check(Search_Active() && Search_Text() == "power" && Search_Result_Count() > 0 && has_structures
			&& Palette_Tab() == VEHICLE_TAB,
			"cross-tab search finds Structures results while Vehicles tab stays open");
		Still("objects-13-search");
		int pick = -1;
		std::vector<SearchItemSlot> const & items = Search_Page_Items();
		for (int i = 0; i < int(items.size()); ++i) {
			TechnoTypeClass const * const t = Search_Item_Techno(items[size_t(i)].ItemIndex);
			if (t && stricmp(t->Name(), "GAPOWR") == 0) {
				pick = i;
				break;
			}
		}
		if (pick < 0) {
			for (int i = 0; i < int(items.size()); ++i) {
				if (Search_Item_Tab(items[size_t(i)].ItemIndex) == STRUCTURES_TAB) {
					pick = i;
					break;
				}
			}
		}
		if (!Section_Need(pick >= 0, "found Structures match in cross-tab search results")) return;
		S.O_SearchBefore = Buildings.Count();
		Try_Push(Action::CARD, pick, "search result card");
	}},
	{5, [] {
		Check(Tool_In_Hand() == Tool::PLACE && !Search_Focused() && Search_Active(),
			"picking a search result takes the tool, releases focus, and keeps results open");
		Cell const anchor = S.O_PadReady ? S.O_Spot : Cell(64, 64);
		S.O_SearchCell = Find_Pad_Near(anchor, 2, 2, 24);
		if (!Section_Need(S.O_SearchCell != CELL_NONE, "open 2x2 cell for search-placed building")) return;
		Look(Map[S.O_SearchCell].Cell_Coord());
	}},
	{3, [] {
		Ensure_Cell_Clear(S.O_SearchCell);
		Click(Screen_Of(S.O_SearchCell));
	}},
	{5, [] {
		Check(Buildings.Count() == S.O_SearchBefore + 1 && Search_Active(),
			"search result places building cleanly while results remain visible");
		// Second word with no match.
		Press(KN_F | KN_CTRL_BIT);
	}},
	{4, [] {
		Type_Search_Chars("zzznomatch");
	}},
	{4, [] {
		Check(Search_Focused() && Search_Active() && Search_Result_Count() == 0 && Search_Page_Items().empty(),
			"unmatched search word shows empty no-match result page");
		// First Esc empties field; second Esc leaves focus without opening options.
		Press(KN_ESC);
	}},
	{4, [] {
		Check(Search_Focused() && Search_Text().empty() && !Search_Active(),
			"first Esc empties search field and keeps focus");
		Press(KN_ESC);
	}},
	{4, [] {
		Check(!Search_Focused() && SpecialDialog == SDLG_NONE,
			"second Esc leaves search field without opening menu");
		// Clicking a tab ends an active search and opens that tab.
		Press(KN_F | KN_CTRL_BIT);
	}},
	{4, [] {
		Type_Search_Chars("titan");
	}},
	{4, [] {
		Check(Search_Active() && Search_Result_Count() > 0, "search reactivates for tab-click test");
		Try_Push(Action::TAB, STRUCTURES_TAB, "Structures tab click ends search");
	}},
	{5, [] {
		Check(!Search_Active() && Search_Text().empty() && !Search_Focused() && Palette_Tab() == STRUCTURES_TAB,
			"clicking a tab ends the search and opens that tab");
	}},

	// Section 9c: List view (switch on, still of Neutral look-alikes & search list, page, pick, place, Reset remembers, switch back).
	{5, [] {
		Reset_Known_State();
		Look_At_Objects_Pad();
		Try_Push(Action::TAB, STRUCTURES_TAB, "Structures tab for list view");
	}, "list"},
	{5, [] {
		if (S.O_NeutralSeat >= 0) {
			Try_Push(Action::SIDE, S.O_NeutralSeat, "Neutral side for list view look-alikes");
		}
	}},
	{5, [] {
		Check(!Palette_List_View(), "pictures view is the default");
		Try_Push(Action::VIEW_TOGGLE, 0, "list view toggle on");
	}},
	{5, [] {
		Check(Palette_List_View() && Palette_Pages() > 1, "list view switches on for Structures");
		Still("objects-14-list-neutral");
		Press(KN_F | KN_CTRL_BIT);
	}},
	{4, [] {
		Type_Search_Chars("silo");
	}},
	{5, [] {
		Check(Search_Active() && Palette_List_View() && Search_Result_Count() >= 4,
			"search works in list view with look-alike silos");
		Still("objects-14b-search-list");
		Try_Push(Action::SEARCH_CLEAR, 0, "clear mark in search field");
	}},
	{5, [] {
		Check(!Search_Active() && Search_Text().empty(), "clear mark empties search field");
		Try_Push(Action::TAB, VEHICLE_TAB, "Vehicles tab in list view");
	}},
	{5, [] {
		if (PlayerPtr && Palette_Side() != PlayerPtr->HeapID) {
			Try_Push(Action::SIDE, PlayerPtr->HeapID, "Player side in list view");
		}
	}},
	{5, [] {
		Check(Palette_List_View() && Palette_Page() == 0 && Palette_Pages() > 1,
			"list view stays active across tabs and has multiple pages");
		Try_Push(Action::PAGE, 1, "next page in list view");
	}},
	{5, [] {
		Check(Palette_Page() == 1, "paging forward works in list view");
		Try_Push(Action::PAGE, -1, "previous page in list view");
	}},
	{5, [] {
		Check(Palette_Page() == 0, "paging back works in list view");
		int slot = Try_Card_Of("MMCH");
		if (slot < 0) slot = First_Vehicle_Card();
		if (!Section_Need(slot >= 0, "vehicle row on page 0 in list view")) return;
		S.O_ListUnitsBefore = Units.Count();
		Try_Push(Action::CARD, slot, "vehicle row in list view");
	}},
	{5, [] {
		Check(Tool_In_Hand() == Tool::PLACE, "picking a list row takes the unit in hand");
		Cell const anchor = S.O_PadReady ? S.O_Spot : Cell(64, 64);
		S.O_ListCell = Find_Pad_Near(anchor, 1, 1, 20);
		if (!Section_Need(S.O_ListCell != CELL_NONE, "open cell for list-view unit placement")) return;
		Look(Map[S.O_ListCell].Cell_Coord());
	}},
	{3, [] {
		Ensure_Cell_Clear(S.O_ListCell);
		Click(Screen_Of(S.O_ListCell));
	}},
	{5, [] {
		Check(Units.Count() == S.O_ListUnitsBefore + 1, "unit picked from list view places cleanly");
		Press(KN_ESC);
	}},
	{3, [] {
		Try_Push(Action::STEP, 0, "Step before Reset in list view");
	}},
	{3, [] {
		if (!Editing() || Frame == S.Frame) {
			if (Wait_Or_Timeout(40, "objects: step pause before list Reset")) return;
			Skip_To_Section(nullptr, "step pause timed out");
			return;
		}
		S.Idle = 0;
		Try_Push(Action::RESET, 0, "Reset while list view is active");
	}},
	{2, [] {
		if (Is_Restart_Due() || !Editing() || Frame != S.Frame) {
			if (Wait_Or_Timeout(100, "objects: list Reset reload to frame 0")) return;
			Skip_To_Section(nullptr, "list Reset timed out");
			return;
		}
		S.Idle = 0;
		INIClass ini;
		bool const saved_on = Profiles.Load_Live_Play(ini) && ini.Get_Bool("Editor", "SidebarList", false);
		Check(Palette_List_View() && saved_on, "list view is remembered after Reset and persisted in MAPEDIT.INI");
		Try_Push(Action::VIEW_TOGGLE, 0, "list view toggle back to pictures");
	}},
	{5, [] {
		INIClass ini;
		bool const saved_off = Profiles.Load_Live_Play(ini) && !ini.Get_Bool("Editor", "SidebarList", true);
		Check(!Palette_List_View() && saved_off, "list view switches back to pictures and updates MAPEDIT.INI");
	}},

	// Section 10: Held order across live object placement and Play at clean frame 0.
	{5, [] {
		Reset_Known_State();
		if (!Editing()) Press(KN_SPACE);
		if (MapSession::Is_Ground_Dirty() || MapSession::Is_Ahead_Of_Battle() || Frame != S.Frame) {
			Try_Push(Action::RESET, 0, "Reset before held-order section");
		}
	}, "held-order"},
	{2, [] {
		if (Is_Restart_Due() || !Editing() || Frame != S.Frame || MapSession::Is_Ground_Dirty() || MapSession::Is_Ahead_Of_Battle()) {
			if (Wait_Or_Timeout(100, "objects: clean frame 0 before held-order")) return;
			Skip_To_Section(nullptr, "clean frame 0 wait timed out");
			return;
		}
		S.Idle = 0;
		Unselect_All();
		UnitClass * cmd = nullptr;
		for (int i = 0; i < Units.Count(); ++i) {
			if (Units[i] && Units[i]->IsActive && !Units[i]->IsInLimbo && Units[i]->House == PlayerPtr && Units[i]->Can_Player_Move()) {
				cmd = Units[i];
				break;
			}
		}
		if (!Section_Need(cmd != nullptr, "player unit available for held-order test")) return;
		S.O_OrderUnit = cmd->Fetch_ID();
		cmd->Select();
		Look(cmd->PositionCoord);
	}},
	{3, [] {
		UnitClass * const cmd = static_cast<UnitClass *>(Find(S.O_OrderUnit));
		if (!Section_Need(cmd != nullptr, "commanded unit still active")) return;
		Cell const dest = Find_Clear_Order_Dest(cmd->PositionCoord.As_Cell(), 3, 10);
		if (!Section_Need(dest != CELL_NONE, "open order destination cell")) return;
		Order(Screen_Of(dest));
	}},
	{5, [] {
		if (!Section_Need(!OutList.empty(), "order waits in OutList at clean frame 0")) return;
		Try_Push(Action::TAB, VEHICLE_TAB, "Vehicle tab for held-order placement");
	}},
	{5, [] {
		if (PlayerPtr && Palette_Side() != PlayerPtr->HeapID) {
			Try_Push(Action::SIDE, PlayerPtr->HeapID, "Player side for held-order placement");
		}
	}},
	{5, [] {
		int const mmch = Try_Card_Of("MMCH");
		if (!Section_Need(mmch >= 0, "Titan card ready for live placement beside held order")) return;
		Try_Push(Action::CARD, mmch, "Titan card for held-order placement");
	}},
	{5, [] {
		Cell const anchor = S.O_PadReady ? S.O_Spot
			: (Find(S.O_OrderUnit) ? Find(S.O_OrderUnit)->PositionCoord.As_Cell() : Cell(64, 64));
		S.O_Extra = Find_Pad_Near(anchor, 1, 1, 14);
		if (!Section_Need(S.O_Extra != CELL_NONE, "open cell for live tank during held order")) return;
		Look(Map[S.O_Extra].Cell_Coord());
	}},
	{3, [] {
		Ensure_Cell_Clear(S.O_Extra);
		Click(Screen_Of(S.O_Extra));
	}},
	{5, [] {
		Check(!MapSession::Is_Ahead_Of_Battle() && !MapSession::Is_Ground_Dirty() && !OutList.empty(),
			"live object edit at frame 0 keeps OutList intact without needing reload");
		Try_Push(Action::PLAY, 0, "Play button for held order");
	}},
	{12, [] {
		Check(!Editing() && Frame > S.Frame + 5 && OutList.empty(),
			"Play runs held order straight away after live object edit");
		FootClass const * const cmd = Find(S.O_OrderUnit);
		Check(cmd && cmd->NavCom != nullptr, "commanded unit took its held order");
		Press(KN_SPACE);
	}},
	{8, [] {
		Check(Editing(), "paused after held-order verification");
	}},

	// Section 11: Blank Battle & Blank Mission via Build_New_Map + reload blank Battle cleanly.
	{5, [] {
		Reset_Known_State();
		if (!Editing()) Press(KN_SPACE);
	}, "new-map"},
	{2, [] {
		if (!Editing()) {
			if (Wait_Or_Timeout(40, "objects: pause before blank map reload")) return;
			Skip_To_Section(nullptr, "pause before new-map timed out");
			return;
		}
		S.Idle = 0;
		MapSettings::NewMapSpec bspec;
		bspec.Title = "Blank Battle Check";
		bspec.Kind = MapSettings::MapKind::BATTLE;
		bspec.Width = 48;
		bspec.Height = 48;
		bspec.Players = 4;
		std::string bbytes, berr;
		bool const bok = MapSettings::Build_New_Map(bspec, bbytes, berr);
		MapText::Document const bdoc(bbytes);
		MapLand::Land bland;
		Check(bok && bland.Read(bdoc, berr) && MapObjects::Read_Starts(bdoc).size() == 4,
			"Build_New_Map builds valid blank Battle map with 4 starts");

		MapSettings::NewMapSpec mspec;
		mspec.Title = "Blank Mission Check";
		mspec.Kind = MapSettings::MapKind::MISSION;
		mspec.Width = 48;
		mspec.Height = 48;
		std::string mbytes, merr;
		bool const mok = MapSettings::Build_New_Map(mspec, mbytes, merr);
		MapText::Document const mdoc(mbytes);
		MapLand::Land mland;
		MapSettings::Settings const mcfg = MapSettings::Read(mdoc);
		Check(mok && mland.Read(mdoc, merr) && mcfg.IsMissionMap,
			"Build_New_Map builds valid blank Mission map");

		if (!Section_Need(bok, "blank Battle bytes ready to reload")) return;
		Set_Map_Text(bbytes);
	}},
	{2, [] {
		if (Is_Restart_Due() || !Editing() || Map.PlayRect.Width != 48) {
			if (Wait_Or_Timeout(100, "objects: blank Battle 48x48 reload")) return;
			Skip_To_Section(nullptr, "blank Battle reload timed out");
			return;
		}
		S.Idle = 0;
		Check(Map.PlayRect.Width == 48 && Map.PlayRect.Height == 48, "generated blank Battle map reloads cleanly");
		Still("objects-12-new-map");
	}},

	// Section 12: Clean exit.
	{5, [] {
		Reset_Known_State();
		DebugString("LivePlay objects: tab-open max frame=%.2f ms (section=%s step=%d); vehicles=%.2f ms, structures=%.2f ms, civilian=%.2f ms, features=%.2f ms\n",
			S.O_MaxTabMs, S.O_MaxTabSec, S.O_MaxTabStep, S.O_MaxVehMs, S.O_MaxStrMs, S.O_MaxCivMs, S.O_MaxFeatMs);
		Check(Backend_Wait_Screenshots(5000), "objects stills saved");
		S.Leaving = true;
		Check(Queue_Exit() && PlayerAborts, "the objects check leaves cleanly");
	}, "finish"},
	{30, [] {Need(false, "the objects check battle ends");}},
};

}


// Before the scenario is read: the battle to repeat.
void Shot_Begin()
{
	if (int const seed = ConfigINI.Get_Int("Benchmark", "LivePlaySeed", 0)) CustomSeed = seed;
	S.Long = ConfigINI.Get_Bool("Benchmark", "LivePlayLong", false);
	S.Logic = ConfigINI.Get_Bool("Benchmark", "LivePlayLogic", false);
	S.Ground = ConfigINI.Get_Bool("Benchmark", "LivePlayGround", false);
	S.Objects = ConfigINI.Get_Bool("Benchmark", "LivePlayObjects", false);
	char set[64] = "";
	ConfigINI.Get_String("Benchmark", "HoloShotSet", "", set, sizeof(set));
	S.Mission = _stricmp(set, "mission") == 0;
	if (S.Mission) {
		S.BeforeAddon = Get_Required_Addon();
		S.BeforeFirestorm = Addon_Enabled(ADDON_FIRESTORM);
		S.FilesBefore = Snapshot_Player_Files();
		DebugString("LivePlay test: mission snapshot before (%d player files)\n", int(S.FilesBefore.size()));
	}
}


// After a battle: is the test over? The first is followed by a second, a long one by none.
bool Shot_Complete()
{
	Need(S.Leaving, "left as asked");
	S.Leaving = false;
	if (S.Mission) {
		Check(Session.Type == GAME_SKIRMISH && Shell_Live_Play_Page(), "leaving restores the map editor session");
		Check(Get_Required_Addon() == S.BeforeAddon && Addon_Enabled(ADDON_FIRESTORM) == S.BeforeFirestorm,
			"leaving restores add-on state");
		std::vector<PlayerFile> const after = Snapshot_Player_Files();
		Check(Same_Player_Files(S.FilesBefore, after), "player files (saves and profile) did not change");
		return true;
	}
	return ++S.Battle == 2 || S.Long || S.Logic || S.Ground || S.Objects;
}


int Shot_Failures()
{
	return S.Failed;
}


// Called before every tick and every drawn frame of a held battle. Input given here is taken in the one after it.
void Shot_Tick()
{
	static int _battle = -1, _step = 0, _waited = 0, _seen = 0;
	if (_battle != S.Battle) {
		_battle = S.Battle;
		_step = _waited = 0;
	}
	if (S.Objects) {
		double const now = Now_Ms();
		double const dt = (S.O_PrevFrameMs > 0.0) ? (now - S.O_PrevFrameMs) : 0.0;
		S.O_PrevFrameMs = now;
		if (Editing() && SpecialDialog == SDLG_NONE && !Is_Restart_Due() && S.CurSection != nullptr && dt > 0.0) {
			if (S.O_StillSkip > 0) {
				--S.O_StillSkip;
			} else {
				bool const is_veh = (std::strcmp(S.CurSection, "vehicles") == 0);
				bool const is_str = (std::strcmp(S.CurSection, "structures") == 0);
				bool const is_civ = (std::strcmp(S.CurSection, "civilian") == 0);
				bool const is_feat = (std::strncmp(S.CurSection, "features", 8) == 0);
				if (is_veh || is_str || is_civ || is_feat) {
					if (dt > S.O_MaxTabMs) {
						S.O_MaxTabMs = dt;
						S.O_MaxTabSec = S.CurSection;
						S.O_MaxTabStep = _step;
					}
					if (is_veh && dt > S.O_MaxVehMs) S.O_MaxVehMs = dt;
					if (is_str && dt > S.O_MaxStrMs) S.O_MaxStrMs = dt;
					if (is_civ && dt > S.O_MaxCivMs) S.O_MaxCivMs = dt;
					if (is_feat && dt > S.O_MaxFeatMs) S.O_MaxFeatMs = dt;
					if (dt > 50.0) {
						DebugString("LivePlay objects: tab frame %.2f ms (section=%s step=%d tab=%d side=%d page=%d)\n",
							dt, S.CurSection, _step, Palette_Tab(), Palette_Side(), Palette_Page());
					}
				}
			}
		} else {
			S.O_StillSkip = std::max(S.O_StillSkip, 1);
		}
	}
	if (_seen != Frame) {
		_seen = Frame;
		int const tick = _seen - S.From;
		if (S.Round >= 0 && tick > 0 && tick <= S.Span) Compare(tick);
	}
	std::span<Step const> const script = S.Objects ? std::span<Step const>(ObjectsScript)
		: S.Ground ? std::span<Step const>(GroundScript)
		: S.Logic ? std::span<Step const>(Logic) : S.Mission ? std::span<Step const>(Mission)
		: S.Long ? std::span<Step const>(Long) : S.Battle ? std::span<Step const>(Second) : Script;
	if (_step >= int(script.size()) || ++_waited < script[_step].Wait) return;
	if (S.Objects && Hud_Editor_Art_Pending() && S.O_ArtWaits < 8) {
		--_waited;
		++S.O_ArtWaits;
		return;
	}
	S.O_ArtWaits = 0;
	_waited = 0;
	S.Next = 1;
	S.CurScriptPtr = script.data();
	S.CurScriptSize = int(script.size());
	S.CurStep = _step;
	if (script[_step].Section != nullptr) {
		S.CurSection = script[_step].Section;
		DebugString("LivePlay test: section '%s' begin (step=%d frame=%d)\n", S.CurSection, _step, int(Frame));
	}
	script[_step].Run();
	_step += S.Next;
}

}
