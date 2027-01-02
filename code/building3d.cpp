/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "building3d.h"

#include "_map.h"
#include "_rules.h"
#include "_tactica.h"
#include "_theater.h"
#include "aircraft.h"
#include "airctype.h"
#include "anim.h"
#include "animtype.h"
#include "barracksdoor.h"
#include "barracksflaglogic.h"
#include "building.h"
#include "buildingrigs.h"
#include "buildqueue.h"
#include "buildingcover.h"
#include "builtype.h"
#include "cell.h"
#include "collapsefx.h"
#include "cloak.h"
#include "dbgprint.h"
#include "drawcull.h"
#include "factory.h"
#include "fly.h"
#include "frameprof.h"
#include "foundryart.h"
#include "foundrylogic.h"
#include "gamedirs.h"
#include "garrisonlook.h"
#include "globals.h"
#include "goptions.h"
#include "gpulight.h"
#include "gpucfx.h"
#include "gpumesh.h"
bool GpuMesh_Has_Large_Budget(void);
#include "gpupost.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "handstairs.h"
#include "house.h"
#include "side.h"
#include "houstype.h"
#include "htol.h"
#include "index.h"
#include "infantry.h"
#include "ion.h"
#include "lamppost.h"
#include "lightcon.h"
#include "mainthread.h"
#include "map.h"
#include "meshbuilding.h"
#include "meshclip.h"
#include "meshwreck.h"
#include "missionpreload.h"
#include "modelahead.h"
#include "observerzoom.h"
#include "options.h"
#include "piecefx.h"
#include "renderinterp.h"
#include "rules.h"
#include "scenario.h"
#include "scheme.h"
#include "streamsched.h"
#include "structfx.h"
#include "shapeset.h"
#include "signpicture.h"
#include "taction.h"
#include "target.h"
#include "taskforc.h"
#include "teamtype.h"
#include "signsheet.h"
#include "tactical.h"
#include "tc_engine_glue.h"
#include "theatertraits.h"
#include "turretsink.h"
#include "unit.h"
#include "unittype.h"
#include "upgradesellorder.h"
#include "vehicle3d.h"
#include "viewdiag.h"
#include "voxel.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <optional>
#include <set>
#include <tuple>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace Building3D {

bool Factory_Producing_State(BuildingClass const & b, float & out_progress, bool & out_primary)
{
	out_progress = 0.0f;
	out_primary = false;
	if (!b.Class || !b.House || !b.IsActive || b.IsInLimbo || b.IsRubble
		|| b.BState == BSTATE_CONSTRUCTION || b.Mission == MISSION_CONSTRUCTION
		|| b.Mission == MISSION_DECONSTRUCTION || b.Strength <= 0) return false;

	RTTIType const type = b.Class->ToBuild;
	bool const queued = type == RTTI_INFANTRYTYPE || type == RTTI_UNITTYPE;
	if ((!queued && type != RTTI_BUILDINGTYPE && type != RTTI_AIRCRAFTTYPE) || !b.Is_Powered_On()) return false;

	auto read = [&](FactoryClass * factory, bool shared) {
		if (!factory || !factory->Is_Building()) return false;
		bool primary = true;
		if (shared) {
			TechnoClass const * obj = factory->Get_Object();
			BuildingClass const * builder = nullptr;
			if (obj && obj->TClass) {
				builder = ProductionFaction::Active(*obj->TClass, *b.House);
				if (!builder) {
					builder = obj->TClass->Who_Can_Build_Me(type != RTTI_AIRCRAFTTYPE, false, false, b.House);
				}
			}
			primary = builder ? builder == &b : b.IsLeader || *b.House->Factory_Counter(type) <= 1;
			if (!primary) {
				if (type != RTTI_AIRCRAFTTYPE) return false;
				if (!obj || !obj->TClass
					|| (b.Class->Get_Ownable() & obj->TClass->Get_Ownable()) == 0
					|| !obj->TClass->Is_Allowed_At_Factory(b.Class)
					|| b.Class->IsAirstrip != static_cast<AircraftTypeClass const *>(obj->TClass)->IsHTOL) {
					return false;
				}
			}
		}
		out_primary = primary;
		out_progress = std::clamp(float(factory->Completion()) / float(FactoryClass::STEP_COUNT), 0.0f, 1.0f);
		return true;
	};
	if (read(b.Factory, false)) return true;
	if (!b.House || !b.House->Is_Human_Player()) return false;
	if (queued && b.House->Has_Build_Queues()) {
		int const slot = type == RTTI_INFANTRYTYPE ? BuildQueue::SLOT_INFANTRY : BuildQueue::SLOT_UNIT;
		return b.QueueNumber >= 1 && read(b.House->Build_Queue_Factory(slot, b.QueueNumber - 1), false);
	}
	if (type == RTTI_BUILDINGTYPE) {
		return read(b.House->BuildingFactory, true) || read(b.House->DefenseFactory, true);
	}
	return read(b.House->Fetch_Factory(type), true);
}

} // namespace Building3D

namespace {

bool _ManifestLoaded = false;
bool _WinterLatched = false;
bool _WinterKnown = false;
unsigned _WinterPicture = 0u;			// When that was last found out,
decltype(Frame) _WinterFrame = 0;		// and in which tick.
double _WinterTurned = -1000.0;			// When snow settled, or thawed, on RenderInterp::Seen_Seconds.
constexpr int WINTER_SNOW_THRESHOLD = 307;
constexpr double WINTER_SPREAD = 8.0;	// Seconds in which one building after the other follows.
constexpr double WINTER_FADE = 2.0;		// Those it takes to come over one of them.
constexpr double DAMAGE_FADE = 0.25;	// Only when another stage stood in during a read.
std::unordered_map<std::string, GpuMeshBuilding::BuildingManifestEntry> _Entries;

struct TrackedBuilding
{
	static constexpr int SLITS_MAX = 5;

	GpuMeshBuilding::BuildingAnimState Anim;
	std::string Id;
	unsigned IdSeed = 0u;
	bool Powered = true;
	bool Active = false;
	bool Repairing = false;
	bool IsRubble = false;
	bool BuiltInTurbine = false;
	unsigned UpgradeMask = 0u;
	unsigned WeaponPicture = ~0u;
	unsigned WeaponSpritePicture = ~0u;
	bool Producing = false;
	float ProductionProgress = 0.0f;
	float SiloFill = 0.0f;
	float SiloBlueShare = 0.0f;
	float SiloFlash = 0.0f;				// Of the missile silo's launch.
	float PadShare[4] = { -1.0f, -1.0f, -1.0f, -1.0f };		// How much of its aircraft is built, or of the ammunition aboard; below 0 neither.
	float PadLoad[4] = {};				// How much more the next load brings; 0 while it is built.
	int Bay = 0;						// What a refinery's signals tell, BAY_LIGHTS.
	float BayClearing = 0.0f;			// For how many seconds more the harvester that has unloaded is taken to be in the way.
	float Flame = 0.0f;
	MeshPieces::WorkRamp Work;
	MeshPieces::StoreLevel Store;
	MeshPieces::Motion Piece;
	std::vector<GpuMeshLamp> Lamps;		// As they shine in this picture.
	float Lights[GpuMeshFormat::LIGHTS_MAX] = {};	// Those the model marks, likewise.
	std::vector<GpuMeshLamp> Windows;	// What falls out of them, likewise.
	float WindowLight = 0.0f;		// How bright the panes are: 0 by day.
	float Lantern = 0.0f;			// How bright the soldiers' lamp behind the slits of a held house is.
	int SlitCount = 0;
	float Slits[SLITS_MAX][3] = {};	// Just outside each slit that is lit, in leptons.
	bool Visible = false;
	bool Cloaked = false;
	float NightLevel = 0.0f;
	float FixtureScale = 1.0f;
	float BaseX = 0.0f, BaseY = 0.0f, BaseZ = 0.0f;
	float DrawX = 0.0f, DrawY = 0.0f;
	float OffsetX = 0.0f, OffsetY = 0.0f;
	std::string Key;				// The model the nodes below belong to.
	int ZAdjust = 0;
	int NodeCount = 0;
	int LastArmValue = 0;
	std::string NodeNames[GpuMeshPose::RIG_NODES_MAX];
	GpuMeshPose::Mat34 World[GpuMeshPose::RIG_NODES_MAX];
	struct CachedNodes
	{
		int8_t Hull = -1;
		int8_t Radar = -1;
		int8_t Bay[4] = { -1, -1, -1, -1 };
		int8_t Lamp = -1;
		int8_t DoorSlat0 = -1;
		int8_t ArchDoor = -1;
		int8_t Dome = -1;
		int8_t Cannon = -1;
		int8_t MissileR = -1;
		int8_t PitVapor = -1;
		int8_t FlareFlame = -1;
		int8_t Cloth = -1;
	} Nodes;
	unsigned LastDrawSerial = 0u;
	AnimTypeClass const * SignTypes[GpuMeshInstance::SIGNS_MAX] = {};	// The signs that its wall showed last, by the slot of their animation,
	unsigned SignPicture = 0u;		// and when.
	unsigned OverlayPicture = ~0u;
	unsigned BuildUpPicture = ~0u;	// The last one that showed the built-in turbine going up, or a turret on its lift.
	BuildingRigs::State Rigs;
	bool OverlayReady = false;
	double LastTimeSec = -1.0;
	double LastSeenSec = -1.0;		// The same on RenderInterp::Seen_Seconds.
	std::string Body, BodyNight;	// What it showed last, at which stage of damage.
	int BodyStage = -1;
	int OldBodyStage = -1;
	bool WasStandingIn = false;
	std::string OldBody, OldNight;
	double FadeDuration = WINTER_FADE;
	unsigned SpritePicture = ~0u;	// The last one that showed the picture of 1999 in place of its model.
	double FadeSince = 0.0;
	int BayOwnerId[4] = { -1, -1, -1, -1 };
	float BayLift[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	GpuMeshBuilding::AirstripStripMode BayStripMode[4] = {};
	float BayStripFrac[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	int BayStripRounds[4] = { 2, 2, 2, 2 };
	int BayStripLoaded[4] = { 0, 0, 0, 0 };
	float RunwayRollU = -1.0f;
	float HouseRGB[3] = { 1.0f, 0.78f, 0.24f };

	int Find_Node(char const * name) const
	{
		for (int i = 0; i < NodeCount; ++i) {
			if (NodeNames[i] == name) {
				return i;
			}
		}
		return -1;
	}

	void Refresh_Node_Cache(void)
	{
		Nodes = CachedNodes{};
		for (int i = 0; i < NodeCount; ++i) {
			std::string const & n = NodeNames[i];
			int8_t const idx = int8_t(i);
			if (n == "hull") Nodes.Hull = idx;
			else if (n == "radar") Nodes.Radar = idx;
			else if (n == "bay_0") Nodes.Bay[0] = idx;
			else if (n == "bay_1") Nodes.Bay[1] = idx;
			else if (n == "bay_2") Nodes.Bay[2] = idx;
			else if (n == "bay_3") Nodes.Bay[3] = idx;
			else if (n == "lamp") Nodes.Lamp = idx;
			else if (n == "door_slat_0") Nodes.DoorSlat0 = idx;
			else if (n == "arch_door") Nodes.ArchDoor = idx;
			else if (n == "dome") Nodes.Dome = idx;
			else if (n == "cannon") Nodes.Cannon = idx;
			else if (n == "missile_r") Nodes.MissileR = idx;
			else if (n == "pit_vapor") Nodes.PitVapor = idx;
			else if (n == "flare_flame") Nodes.FlareFlame = idx;
			else if (n == "cloth") Nodes.Cloth = idx;
		}
	}
};

std::unordered_map<unsigned, TrackedBuilding> _Tracked;
std::unordered_map<unsigned, float> _SeenHealth;		// Of the buildings on the map when they were last looked at (Preload_Buildings).

// Per-frame building front covers (current picture and previous picture), for fires, flames, and explosions.
struct Cover3DPlace
{
	int BuildingID = -1;
	int CellX = 0;
	int CellY = 0;
	int W = 1;
	int H = 1;
	int BaseZ = 0;
	float DrawX = 0.0f;
	float DrawY = 0.0f;
	int ZAdjust = 0;
	char MeshKey[64] = {};
	GpuMeshPose::Mat34 Nodes[GpuMeshPose::RIG_NODES_MAX];
	int NodeCount = 0;
	unsigned Which = 0u;
	BuildingCover::BandProfile Profile;
};

struct Cover2DPlace
{
	int BuildingID = -1;
	int CellX = 0;
	int CellY = 0;
	int W = 1;
	int H = 1;
	int BaseZ = 0;
	bool HasZShape = false;
	int BodyKey = 0;
	int Zox = 0;
	int Zoy = 0;
	int SX0 = 0;
	int SY0 = 0;
	int SX1 = 0;
	int SY1 = 0;
	ShapeSet const * ZShape = nullptr;
	float MinKey = 0.0f;
};

struct CoverFrame
{
	unsigned Picture = 0u;
	Point2D TactPos;
	std::vector<Cover3DPlace> Meshes;
	std::vector<Cover2DPlace> Sprites;
};

CoverFrame _Covers[2];

CoverFrame & Current_Cover_Frame(void)
{
	unsigned const pic = GpuMesh_Picture();
	if (_Covers[0].Picture != pic) {
		std::swap(_Covers[0], _Covers[1]);
		_Covers[0].Picture = pic;
		_Covers[0].TactPos = (TacticalMap != nullptr) ? TacticalMap->Get_Tactical_Position() : Point2D(0, 0);
		_Covers[0].Meshes.clear();
		_Covers[0].Sprites.clear();
	}
	return _Covers[0];
}

void Note_3D_Cover(BuildingClass const & building, char const * mesh_key, float draw_x, float draw_y, int zadjust,
	GpuMeshPose::Mat34 const * nodes, int node_count, unsigned which)
{
	if (building.IsRubble || building.Class == NULL || mesh_key == nullptr || mesh_key[0] == '\0') {
		return;
	}
	CoverFrame & frame = Current_Cover_Frame();
	frame.Meshes.emplace_back();
	Cover3DPlace & p = frame.Meshes.back();
	p.BuildingID = building.Fetch_ID();
	p.CellX = int(building.PositionCell.X);
	p.CellY = int(building.PositionCell.Y);
	p.W = std::max(1, int(building.Class->Width()));
	p.H = std::max(1, int(building.Class->Height()));
	p.BaseZ = building.PositionCoord.Z;
	p.DrawX = draw_x;
	p.DrawY = draw_y;
	p.ZAdjust = zadjust;
	std::strncpy(p.MeshKey, mesh_key, sizeof(p.MeshKey) - 1);
	p.MeshKey[sizeof(p.MeshKey) - 1] = '\0';
	p.NodeCount = std::clamp(node_count, 0, GpuMeshPose::RIG_NODES_MAX);
	for (int i = 0; i < p.NodeCount; ++i) {
		p.Nodes[i] = nodes[i];
	}
	p.Which = which;
}

bool Cover_Building_Still_Live(int cell_x, int cell_y, int id)
{
	Cell const c(static_cast<short>(cell_x), static_cast<short>(cell_y));
	if (!Map.In_Radar(c)) {
		return false;
	}
	BuildingClass const * b = Map[c].Cell_Building();
	return b != NULL && b->Fetch_ID() == id && !b->IsRubble && b->Strength > 0;
}

int Eval_Cover_Frame(CoverFrame & frame, Coord const & place, int target_id, float at_x, float at_y, int at_z_px,
	Point2D const & cur_tact, float reach_x, bool current_pic, bool & matched)
{
	float const scroll_dx = float(frame.TactPos.X - cur_tact.X);
	float const scroll_dy = float(frame.TactPos.Y - cur_tact.Y);
	int const scroll_dy_i = frame.TactPos.Y - cur_tact.Y;
	int const scroll_dx_i = frame.TactPos.X - cur_tact.X;
	int best = 0;

	for (Cover3DPlace & m : frame.Meshes) {
		bool const hit = (target_id >= 0)
			? (m.BuildingID == target_id)
			: (BuildingCover::In_Footprint(place.X, place.Y, place.Z, m.CellX, m.CellY, m.W, m.H, m.BaseZ)
				&& (current_pic || Cover_Building_Still_Live(m.CellX, m.CellY, m.BuildingID)));
		if (!hit) {
			continue;
		}
		matched = true;
		if (!m.Profile.Valid) {
			GpuMesh_Front_Bands(m.MeshKey, m.Nodes, m.Which, m.Profile);
		}
		float const draw_x = m.DrawX + scroll_dx;
		float const draw_y = m.DrawY + scroll_dy;
		float const front = m.Profile.Query_Front(at_x - draw_x, reach_x);
		best = std::max(best, BuildingCover::Cover_For_3D(draw_y, m.ZAdjust, front, at_y, at_z_px, 2));
	}

	for (Cover2DPlace const & s : frame.Sprites) {
		bool const hit = (target_id >= 0)
			? (s.BuildingID == target_id)
			: (BuildingCover::In_Footprint(place.X, place.Y, place.Z, s.CellX, s.CellY, s.W, s.H, s.BaseZ)
				&& (current_pic || Cover_Building_Still_Live(s.CellX, s.CellY, s.BuildingID)));
		if (!hit) {
			continue;
		}
		matched = true;
		float min_key = s.MinKey - scroll_dy;
		if (s.HasZShape && s.ZShape != nullptr) {
			Rect const zrect = s.ZShape->Get_Rect(0);
			unsigned char const * zdata = static_cast<unsigned char const *>(s.ZShape->Get_Data(0));
			if (zdata != nullptr && zrect.Width > 0 && zrect.Height > 0) {
				int const cur_body_key = s.BodyKey - scroll_dy_i;
				int const cur_zox = s.Zox + scroll_dx_i;
				int const cur_zoy = s.Zoy + scroll_dy_i;
				int const sx0 = s.SX0 + scroll_dx_i;
				int const sy0 = s.SY0 + scroll_dy_i;
				int const sx1 = s.SX1 + scroll_dx_i;
				int const sy1 = s.SY1 + scroll_dy_i;
				int const rx = (reach_x > 0.0f) ? int(std::ceil(reach_x)) : 0;
				int const qx0 = (rx > 0) ? std::max(sx0, int(std::floor(at_x)) - rx) : sx0;
				int const qx1 = (rx > 0) ? std::min(sx1, int(std::ceil(at_x)) + rx + 1) : sx1;
				int const max_zs = BuildingCover::ZShape_Max_Byte(zdata, zrect.Width, zrect.Height, qx0 - cur_zox, sy0 - cur_zoy, qx1 - cur_zox, sy1 - cur_zoy);
				min_key = float(cur_body_key - max_zs);
			}
		}
		best = std::max(best, BuildingCover::Cover_For_Key(min_key, at_y, at_z_px, 2));
	}
	return best;
}

void Prune_Tracked(unsigned cur_pic)
{
	MAIN_THREAD_ASSERT("Building3D::_Tracked");
	static unsigned swept = ~0u;
	if (swept == cur_pic || _Tracked.size() <= 2048u) {
		return;
	}
	swept = cur_pic;
	for (auto it = _Tracked.begin(); it != _Tracked.end(); ) {
		if (it->second.WeaponSpritePicture != cur_pic && cur_pic - it->second.SpritePicture > 2u
			&& cur_pic > it->second.LastDrawSerial
			&& (cur_pic - it->second.LastDrawSerial) > 300u) {
			it = _Tracked.erase(it);
		} else {
			++it;
		}
	}
}

// Lights the ground in the light's own colour, whatever the hour and the weather do to the picture afterwards.
void Add_Own_Light(GpuWorldLight light)
{
	float grade[3];
	GpuPost_World_Grade(grade);
	light.R /= grade[0];
	light.G /= grade[1];
	light.B /= grade[2];
	GpuLight_Add(GPU_LIGHT_WORLD, light);
}


void Add_Node_Point_Light(TrackedBuilding const & tb, int node_idx, float lx, float ly, float lz,
	float reach, float r, float g, float b, float strength, float kz = 0.65f, int flags = GPU_LIGHT_SOFT)
{
	if (node_idx < 0 || node_idx >= tb.NodeCount || strength <= 0.004f) {
		return;
	}
	float sx = 0.0f, sy = 0.0f, zk = 0.0f, gx = 0.0f, gy = 0.0f, mz = 0.0f;
	GpuMeshBuilding::Project_Node_Offset(tb.World[node_idx], lx, ly, lz, tb.DrawX, tb.DrawY, tb.ZAdjust, sx, sy, zk, &gx, &gy, &mz);
	float wx = 0.0f, wy = 0.0f, wz = 0.0f;
	GpuMeshBuilding::Node_To_World_Leptons(tb.BaseX, tb.BaseY, tb.BaseZ, tb.OffsetX, tb.OffsetY, gx, gy, mz, wx, wy, wz);
	GpuWorldLight l;
	l.Kind = GPU_LIGHT_POINT;
	l.Flags = flags;
	l.X = wx;
	l.Y = wy;
	l.Z = wz;
	l.Reach = reach;
	float const s = std::clamp(strength, 0.0f, 1.0f);
	l.R = r * s;
	l.G = g * s;
	l.B = b * s;
	l.KZ = kz;
	Add_Own_Light(l);
}

// A running animation's place among the pictures of its loop, even between the game's ticks. A disabled one stands still.
float Anim_Stage(AnimClass const & anim)
{
	float const rate = float(std::max(anim.Fetch_Rate(), 1));
	bool const held = anim.Is_Disabled() || anim.Fetch_Rate() <= 0;
	float const part = held ? 0.0f : (rate - 1.0f - float(anim.Fetch_Timer()) - float(RenderInterp::Behind())) / rate;
	return float(anim.Fetch_Stage() + anim.Class->Start - anim.Class->LoopStart) + part * float(anim.Fetch_Step());
}


// The animation of this building that is the layer, or its damaged version; null while neither runs or it waits for its next turn.
AnimClass const * Layer_Anim(BuildingClass const & building, std::string const & layer, bool & hurt)
{
	for (AnimClass const * anim : building.Anims) {
		if (anim == nullptr || anim->Class == nullptr) continue;
		int const match = GpuMeshBuilding::Layer_Match(anim->Class->IniName, layer);
		if (match != 0) {
			hurt = match == 2;
			return anim->Delay > 0 ? nullptr : anim;
		}
	}
	return nullptr;
}


// The lamps of the pads: amber for an aircraft being built, teal for ammunition.
constexpr float PAD_BUILD[3] = { 1.0f, 0.447f, 0.035f };
constexpr float PAD_LOAD[3] = { 0.0f, 0.737f, 0.616f };

// The signals at a refinery's bay: green while it is free, red while it is not, amber for the harvester that is coming in or unloads.
enum BayState { BAY_FREE, BAY_SHUT, BAY_DOCKING, BAY_DOCKED };
constexpr float BAY_LIGHTS[4][3] = { { 0.04f, 1.0f, 0.25f }, { 1.0f, 0.03f, 0.01f }, { 1.0f, 0.49f, 0.04f }, { 1.0f, 0.49f, 0.04f } };
constexpr float BAY_CLEARS = 2.5f;				// Seconds.
constexpr int BAY_CALLS = 8 * CELL_LEPTON_W;	// From how far off a harvester has its signal.


// What a row of lamps (BuildingLamp, @step) shows: how much is done, below 0 for nothing, and how much more the next load brings.
struct RowWork
{
	float Share = -1.0f;
	float Load = 0.0f;
};

// side: 0 for the pads on the left of a heliport, 1 for those on the right, -1 for a building with one row.
RowWork Work_Of_Row(TrackedBuilding const & tb, int side)
{
	if (side < 0) {
		if (tb.PadShare[0] >= 0.0f && tb.PadLoad[0] > 0.0f) return { tb.PadShare[0], tb.PadLoad[0] };
		return { tb.Producing ? tb.ProductionProgress : -1.0f, 0.0f };
	}
	float room[2] = {}, aboard[2] = {}, next[2] = {};
	for (int pad = 0; pad < 4; ++pad) {
		if (tb.PadLoad[pad] <= 0.0f) continue;
		float const most = 1.0f / tb.PadLoad[pad];
		room[pad % 2] += most;
		aboard[pad % 2] += tb.PadShare[pad] * most;
		next[pad % 2] += 1.0f;
	}
	if (room[side] > 0.0f) return { aboard[side] / room[side], next[side] / room[side] };

	// An aircraft that is built goes to the row beside its pad, or to the other one while that shows ammunition.
	for (int pad = 0; pad < 4; ++pad) {
		if (tb.PadLoad[pad] <= 0.0f && tb.PadShare[pad] >= 0.0f && (pad % 2 == side || room[1 - side] > 0.0f)) return { tb.PadShare[pad], 0.0f };
	}
	return {};
}


// Sets how a lamp that follows no animation shines.
void Light_Fixture(GpuMeshBuilding::BuildingLamp const & lamp, TrackedBuilding const & tb, float seconds, GpuMeshLamp & live)
{
	using namespace GpuMeshBuilding;
	std::string_view const name(lamp.Layer);
	int const last = name.back() - '0';
	if (name.starts_with("@cycle")) {
		// As fast as the 1999 animations about it, which slow down for the fast game speeds (Normalized=yes).
		double const pictures = RenderInterp::Game_Seconds() * TICKS_PER_SECOND / std::max(Options.Normalize_Delay(last), 1);
		live.Level = Lamp_Level(lamp.Curve, float(std::fmod(pictures, double(lamp.Curve.size()))), false);
		return;
	}
	float const wink = Work_Blink(seconds, 1.0f);
	live.Level = Lamp_Level(lamp.Curve, 0.0f, false);
	if (name.starts_with("@blink")) {
		if (tb.Producing) live.Level = last == 0 ? wink : 1.0f - wink;
	} else if (name.starts_with("@step") && name.size() >= 9) {
		float const place = float(name[5] - '0') - 1.0f;
		float const count = float(name[8] - '0');
		RowWork const work = Work_Of_Row(tb, name.size() == 9 ? -1 : (name[9] == 'r' ? 1 : 0));
		if (work.Load > 0.0f) {
			std::copy(PAD_LOAD, PAD_LOAD + 3, live.Colour);
			bool const aboard = place + 0.5f <= work.Share * count;
			live.Level = aboard ? 1.0f : (place + 0.5f <= (work.Share + work.Load) * count ? 0.35f * wink : 0.0f);
		} else if (work.Share >= 0.0f) {
			live.Level = std::clamp(work.Share * count - place, 0.0f, 1.0f);
		}
	} else if (name.starts_with("@pad")) {
		int const pad = std::clamp(last, 0, 3);
		std::copy_n(tb.PadLoad[pad] > 0.0f ? PAD_LOAD : PAD_BUILD, 3, live.Colour);
		live.Level = tb.PadShare[pad] >= 0.0f ? 1.0f : 0.0f;
		live.Turn = std::max(tb.PadShare[pad], 0.0f);
	} else if (name == "@bay") {
		std::copy_n(BAY_LIGHTS[tb.Bay], 3, live.Colour);
		live.Level = (tb.Bay == BAY_DOCKING && Frac(seconds / 0.6f) >= 0.5f) ? 0.0f : 1.0f;
	} else if (name == "@dock") {
		live.Level = tb.Bay == BAY_DOCKED ? 1.0f : 0.0f;
	} else if (name == "@beam") {
		live.Turn = Frac(seconds / 4.8f);
	} else if (name == "@fill") {
		live.Turn = tb.SiloFill;
	} else if (name.starts_with("@gauge") && name.size() == 10) {
		live.Level *= std::clamp(tb.SiloFill * float(last) - (float(name[6] - '0') - 1.0f), 0.0f, 1.0f);
	}
}


/*
 * The building's lamps at this moment. The 1999 animations they were painted in still run, unseen, and say how bright each is, so they keep
 * time with whatever else goes by them and stop with it.
 */
void Light_Lamps(BuildingClass const & building, GpuMeshBuilding::BuildingManifestEntry const & entry, int node_count,
	char const * const * names, float const (&house_ramp)[16][3], TrackedBuilding & tb)
{
	using GpuMeshBuilding::BuildingLamp;
	tb.Lamps.clear();
	tb.Windows.clear();
	std::fill(std::begin(tb.Lights), std::end(tb.Lights), 1.0f);
	uint32_t driven = 0u;
	float const power = tb.Anim.SpinRate * tb.FixtureScale * TurretSink::Pose(&building).LightScale;
	float const seconds = float(std::fmod(RenderInterp::Seen_Seconds(), 4800.0));
	std::string const * layer = nullptr;
	AnimClass const * anim = nullptr;
	bool hurt = false;
	float stage = 0.0f;
	for (BuildingLamp const & lamp : entry.Lamps) {
		if ((lamp.Lost >> std::max(tb.BodyStage, 0)) & 1u) continue;
		GpuMeshLamp live;
		live.Node = lamp.Kind == BuildingLamp::LIGHT ? 0 : -1;
		for (int i = 0; i < node_count && live.Node < 0; ++i) {
			if (names[i] != nullptr && lamp.Node == names[i]) live.Node = i;
		}
		if (live.Node < 0) continue;
		live.Kind = lamp.Kind;
		std::copy(lamp.At, lamp.At + 3, live.At);
		live.Radius = GpuMeshBuilding::Scale_Lamp_Radius(lamp.Kind, lamp.Radius, entry.Scale);
		std::copy(lamp.Colour, lamp.Colour + 3, live.Colour);
		if (lamp.House) {
			// The owner's own hue at full strength; the ramp's brightest entry can be a dark one.
			float const * const top = house_ramp[15];
			float const most = std::max({ top[0], top[1], top[2], 0.05f });
			for (int c = 0; c < 3; ++c) live.Colour[c] = top[c] / most;
		}
		if (lamp.Kind == BuildingLamp::WINDOW) {
			live.Level = GpuMeshBuilding::Lamp_Level(lamp.Curve, 0.0f, false) * tb.WindowLight;
			live.Reach = lamp.Reach;
			if (live.Level > 0.0f) tb.Windows.push_back(live);
			continue;
		}
		if (lamp.Layer == "@post") {
			// The heads of a light post have the colour that has been chosen for it.
			live.Level = 1.0f;
			if (building.LampColor != 0) LampPost::Preset_RGB(building.LampColor, live.Colour[0], live.Colour[1], live.Colour[2]);
		} else if (lamp.Layer.starts_with('@')) {
			Light_Fixture(lamp, tb, seconds, live);
		} else {
			if (layer == nullptr || *layer != lamp.Layer) {
				layer = &lamp.Layer;
				anim = Layer_Anim(building, lamp.Layer, hurt);
				stage = anim != nullptr ? Anim_Stage(*anim) : 0.0f;
			}
			if (anim != nullptr) {
				live.Level = GpuMeshBuilding::Lamp_Level(hurt && !lamp.Hurt.empty() ? lamp.Hurt : lamp.Curve, stage, anim->Class->IsPingPong);
			}
		}
		if (lamp.Kind == BuildingLamp::LIGHT) {
			// Several animations may carry one light: the brightest counts.
			int const number = std::clamp(int(lamp.Radius), 1, int(GpuMeshFormat::LIGHTS_MAX)) - 1;
			tb.Lights[number] = std::max(((driven >> number) & 1u) ? tb.Lights[number] : 0.0f, live.Level * power);
			driven |= 1u << number;
			continue;
		}
		if (lamp.Kind == BuildingLamp::GLASS) {
			live.Sag = lamp.Reach * entry.Scale;
			live.Colour[0] = tb.SiloBlueShare;
		} else {
			live.Level *= power;
			// What is part of the building's own surface looks unlit when it is out; mere light is just not there.
			bool const surface = lamp.Kind == BuildingLamp::LENS || lamp.Kind == BuildingLamp::PAINT || lamp.Kind == BuildingLamp::SHELL
				|| lamp.Kind == BuildingLamp::TRIM;
			if (live.Level <= 0.0f && !surface) continue;
			live.Reach = lamp.Reach;
		}
		tb.Lamps.push_back(live);
		int const pad = lamp.Layer.starts_with("@pad") ? std::clamp(lamp.Layer.back() - '0', 0, 3) : 0;
		if (lamp.Kind == BuildingLamp::RING && tb.PadLoad[pad] > 0.0f) {
			// The next load winks behind those aboard.
			live.Turn += tb.PadLoad[pad];
			live.Level *= 0.45f * GpuMeshBuilding::Work_Blink(seconds, 1.0f);
			tb.Lamps.push_back(live);
		}
	}
}


// How bright the lights are that an upgrade's model marks (Lamp= of the kind N, driven by the upgrade's own animation).
void Light_Upgrade(BuildingClass const & building, GpuMeshBuilding::BuildingManifestEntry const & plug, TrackedBuilding const & tb,
	float (&lights)[GpuMeshFormat::LIGHTS_MAX])
{
	std::fill(std::begin(lights), std::end(lights), 1.0f);
	for (GpuMeshBuilding::BuildingLamp const & lamp : plug.Lamps) {
		if (lamp.Kind != GpuMeshBuilding::BuildingLamp::LIGHT) continue;
		bool hurt = false;
		AnimClass const * const anim = Layer_Anim(building, lamp.Layer, hurt);
		float const level = anim != nullptr ? GpuMeshBuilding::Lamp_Level(lamp.Curve, Anim_Stage(*anim), anim->Class->IsPingPong) : 0.0f;
		lights[std::clamp(int(lamp.Radius), 1, int(GpuMeshFormat::LIGHTS_MAX)) - 1] = level * tb.Anim.SpinRate * tb.FixtureScale;
	}
}


/*
 * What a lamp does outside its building: a faint halo, and some light on the ground from those near enough to it. The lens and the wall
 * around it shine in the model's shader.
 */
void Draw_Lamps(TrackedBuilding const & tb, bool lights)
{
	using GpuMeshBuilding::BuildingLamp;
	float const strength = 0.08f + 0.20f * tb.NightLevel;
	float grade[3];
	GpuPost_World_Grade(grade);
	for (GpuMeshLamp const & lamp : tb.Lamps) {
		if (lamp.Level <= 0.02f || (lamp.Kind != BuildingLamp::LENS && lamp.Kind != BuildingLamp::PAINT)) continue;
		if (lights) {
			if (lamp.Reach > 0.0f) {
				Add_Node_Point_Light(tb, lamp.Node, lamp.At[0], lamp.At[1], lamp.At[2], lamp.Reach,
					lamp.Colour[0], lamp.Colour[1], lamp.Colour[2], lamp.Level * strength);
			}
			continue;
		}
		float sx, sy, depth;
		GpuMeshBuilding::Project_Node_Offset(tb.World[lamp.Node], lamp.At[0], lamp.At[1], lamp.At[2], tb.DrawX, tb.DrawY, tb.ZAdjust, sx, sy, depth);
		// A planar effect has one depth, so test at its near edge.
		float const wide = 1.2f + 1.5f * lamp.Radius;
		GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, sx, sy, wide, wide, 2.0f, lamp.Colour[0] / grade[0], lamp.Colour[1] / grade[1],
			lamp.Colour[2] / grade[2], lamp.Level * strength, depth - wide);
	}
}


void Draw_Airstrip_Fixtures(TrackedBuilding const & tb, bool lights)
{
	using namespace GpuMeshBuilding;
	if (!tb.Powered) return;
	int const hull = tb.Nodes.Hull;
	if (hull < 0) return;
	float const time = float(std::fmod(RenderInterp::Game_Seconds(), 3600.0));
	auto lamp = [&](int node, float x, float y, float z, float r, float g, float b, float strength, float reach,
		float rx = 4.0f, float ry = 3.0f) {
		if (node < 0 || strength <= 0.005f) return;
		if (lights) {
			if (reach > 0.0f) {
				Add_Node_Point_Light(tb, node, x, y, z, reach, r, g, b, strength * (0.45f + 0.35f * tb.NightLevel));
			}
			return;
		}
		float sx, sy, depth;
		GpuMeshBuilding::Project_Node_Offset(tb.World[node], x, y, z, tb.DrawX, tb.DrawY, tb.ZAdjust, sx, sy, depth);
		GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, sx, sy, rx, ry, 2.0f, r, g, b, strength, depth - ry);
	};
	bool const nod = (tb.Id == "NAAIRS");
	auto strip_rgb = [](AirstripStripMode mode, float & r, float & g, float & b) {
		switch (mode) {
			case AirstripStripMode::Build: r = 1.00f; g = 0.68f; b = 0.13f; break;
			case AirstripStripMode::Reload: r = 0.07f; g = 0.95f; b = 0.83f; break;
			case AirstripStripMode::Ready: r = 0.29f; g = 0.97f; b = 0.52f; break;
			case AirstripStripMode::GuideOut:
			case AirstripStripMode::GuideIn: r = 0.75f; g = 0.92f; b = 1.00f; break;
			default: r = 0.0f; g = 0.0f; b = 0.0f; break;
		}
	};
	auto pane_energy = [&](AirstripStripMode mode, int pane, float frac, int loaded, int rounds) -> float {
		float const pulse = 0.18f + 0.62f * (0.5f - 0.5f * std::cos(TAU_F * time / 0.96f));
		if (mode == AirstripStripMode::Ready) return 1.0f;
		if (mode == AirstripStripMode::Build) {
			float const u = (float(pane) + 0.5f) / 10.0f;
			return std::clamp((frac - u) * 14.0f + 0.65f, 0.0f, 1.0f);
		}
		if (mode == AirstripStripMode::Reload) {
			if (nod) {
				int const rank = std::min(pane, 9 - pane);
				float const thresh = float(rank + 1) / 5.0f;
				if (frac >= thresh) return 1.0f;
				if (frac >= float(rank) / 5.0f) return pulse;
				return 0.08f;
			}
			int const cells = std::clamp(rounds, 1, 2);
			int const half = (pane * cells) / 10;
			if (half < loaded) return 1.0f;
			if (half == loaded) return pulse;
			return 0.08f;
		}
		if (mode == AirstripStripMode::GuideOut || mode == AirstripStripMode::GuideIn) {
			int const step = int(time * 7.0f) % 5;
			int const active = (mode == AirstripStripMode::GuideIn) ? step : (4 - step);
			int const pair = std::min(pane, 9 - pane);
			return (pair == active) ? 1.0f : ((pair == active - 1) ? 0.36f : 0.10f);
		}
		return 0.0f;
	};
	static constexpr float NOD_ARCH_X[11] = {
		-19.89f, -18.53f, -16.48f, -13.61f, -9.20f, 0.0f, 9.20f, 13.61f, 16.48f, 18.53f, 19.89f
	};
	static constexpr float NOD_ARCH_Z[11] = {
		3.69f, 6.49f, 9.00f, 11.28f, 13.50f, 15.03f, 13.50f, 11.28f, 9.00f, 6.49f, 3.69f
	};
	for (int b_idx = 0; b_idx < 4; ++b_idx) {
		AirstripStripMode const mode = tb.BayStripMode[b_idx];
		if (mode == AirstripStripMode::Off || tb.BayLift[b_idx] <= 0.05f) continue;
		int const bay_node = tb.Nodes.Bay[b_idx];
		if (bay_node < 0) continue;
		float sr = 0.0f, sg = 0.0f, sb = 0.0f;
		strip_rgb(mode, sr, sg, sb);
		if (lights) {
			float const ly = nod ? -2.75f : -1.10f;
			float const lz = nod ? 14.5f : 16.10f;
			float const mz = tb.World[bay_node].M[11] + lz;
			if (mz > 0.25f) {
				float const p_base = (mode == AirstripStripMode::Ready) ? 0.12f : 0.20f;
				float const p_str = p_base * (0.45f + 0.45f * tb.NightLevel) * tb.FixtureScale;
				Add_Node_Point_Light(tb, bay_node, 0.0f, ly, lz, 58.0f, sr, sg, sb, p_str);
			}
			continue;
		}
		for (int p = 0; p < 10; ++p) {
			float const e = pane_energy(mode, p, tb.BayStripFrac[b_idx], tb.BayStripLoaded[b_idx], tb.BayStripRounds[b_idx]);
			if (e <= 0.02f) continue;
			float x0, y0, z0, x1, y1, z1;
			if (nod) {
				x0 = NOD_ARCH_X[p]; x1 = NOD_ARCH_X[p + 1];
				y0 = y1 = -2.75f;
				z0 = NOD_ARCH_Z[p]; z1 = NOD_ARCH_Z[p + 1];
			} else {
				x0 = -20.28f + 4.056f * float(p) + 0.18f;
				x1 = -20.28f + 4.056f * float(p + 1) - 0.18f;
				y0 = y1 = -1.10f;
				z0 = z1 = 16.10f;
			}
			float sx0, sy0, zk0, mz0, sx1, sy1, zk1, mz1;
			Project_Node_Offset(tb.World[bay_node], x0, y0, z0, tb.DrawX, tb.DrawY, tb.ZAdjust, sx0, sy0, zk0, nullptr, nullptr, &mz0);
			Project_Node_Offset(tb.World[bay_node], x1, y1, z1, tb.DrawX, tb.DrawY, tb.ZAdjust, sx1, sy1, zk1, nullptr, nullptr, &mz1);
			if (mz0 <= 0.12f || mz1 <= 0.12f) continue;
			float const depth = std::min(zk0, zk1) - 1.5f;
			float const day_scale = (0.72f + 0.35f * tb.NightLevel) * tb.FixtureScale;
			float const line_a = ((mode == AirstripStripMode::Ready) ? 0.44f : 0.62f) * day_scale * e;
			float const halo_a = ((mode == AirstripStripMode::Ready) ? 0.055f : 0.085f) * day_scale * e;
			GpuPost_Fx_Line(GPU_FX_WORLD, GPU_FX_ADD, sx0, sy0, sx1, sy1, 0.95f, sr, sg, sb, line_a, line_a, depth, depth);
			GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, 0.5f * (sx0 + sx1), 0.5f * (sy0 + sy1), 1.85f, 1.15f, 2.0f, sr, sg, sb, halo_a, depth);
		}
	}
	if (nod) {
		constexpr float S = AIRSTRIP_MODEL_SCALE;
		bool const rolling = (tb.RunwayRollU >= 0.0f);
		for (int i = 0; i < 16; ++i) {
			float const u = float(i) / 15.0f;
			float const bx = 97.0f + 510.0f * u;
			float const lx = (bx - 325.0f) * S;
			float const ly = (52.0f - 162.5f) * S;
			float str = 0.10f + 0.08f * Work_Blink(time + u * 1.4f, 0.9f);
			float rr = 1.0f, gg = 0.90f, bb = 0.68f;
			if (rolling) {
				float const d = std::fabs(u - tb.RunwayRollU);
				float const wave = std::max(0.0f, 1.0f - d * 5.2f);
				str = 0.20f + 0.70f * wave;
				gg = 0.90f + 0.06f * wave;
				bb = 0.68f + 0.12f * wave;
			}
			lamp(hull, lx, ly, 0.55f, rr, gg, bb, str * tb.FixtureScale, rolling ? 55.0f : 0.0f, 3.0f, 1.6f);
		}
		float const spire_pulse = 0.35f + 0.65f * Work_Blink(time, 0.7f);
		lamp(hull, (90.8f - 325.0f) * S, (306.75f - 162.5f) * S, 97.3f * S, tb.HouseRGB[0], tb.HouseRGB[1], tb.HouseRGB[2], 0.48f * spire_pulse, 60.0f, 3.0f, 2.2f);
		lamp(hull, (147.2f - 325.0f) * S, (306.75f - 162.5f) * S, 83.6f * S, tb.HouseRGB[0], tb.HouseRGB[1], tb.HouseRGB[2], 0.48f * spire_pulse, 60.0f, 3.0f, 2.2f);
		int const rad = tb.Nodes.Radar;
		if (rad >= 0) {
			lamp(rad, 0.0f, 0.0f, 11.5f * S, tb.HouseRGB[0], tb.HouseRGB[1], tb.HouseRGB[2], 0.46f * Work_Blink(time, 1.4f), 65.0f, 2.6f, 1.9f);
		}
	} else {
		constexpr float S = AIRSTRIP_MODEL_SCALE;
		int const rad = tb.Nodes.Radar;
		if (rad >= 0) {
			lamp(rad, 0.0f, 0.0f, 6.0f, 1.0f, 0.74f, 0.22f, 0.55f * Work_Blink(time, 1.4f), 90.0f, 2.8f, 2.0f);
		}
		for (float bx : { 42.0f, 97.0f, 578.0f, 608.0f }) {
			lamp(hull, (bx - 325.0f) * S, (52.0f - 162.5f) * S, 0.45f, 1.0f, 0.76f, 0.28f, 0.24f * tb.FixtureScale, 0.0f, 2.6f, 1.6f);
		}
	}
}


bool Has_Full_Custom_Lights_Id(std::string_view id)
{
	return id == "GADEPT" || id == "GAWEAP" || id == "NAWEAP" || id == "GAFIRE"
		|| id == "NAPULS" || id == "NAREFN" || id == "NAWAST" || id == "NARADR"
		|| id == "GAPOWR" || id == "NAPOWR" || id == "NAAPWR";
}

float Hash01(unsigned a, unsigned b)
{
	unsigned h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
	h ^= h >> 15;
	h *= 0x2C1B3C6Du;
	h ^= h >> 12;
	h *= 0x297A2D39u;
	h ^= h >> 15;
	return float(h & 0xFFFFFFu) / 16777216.0f;
}

bool Read_Text_File(char const * path, std::string & out)
{
	std::FILE * fp = std::fopen(path, "rb");
	if (fp == nullptr) {
		return false;
	}
	if (std::fseek(fp, 0, SEEK_END) != 0) {
		std::fclose(fp);
		return false;
	}
	long const sz = std::ftell(fp);
	if (sz <= 0 || sz > 4 * 1024 * 1024 || std::fseek(fp, 0, SEEK_SET) != 0) {
		std::fclose(fp);
		return false;
	}
	out.resize(size_t(sz));
	size_t const got = std::fread(out.data(), 1, out.size(), fp);
	std::fclose(fp);
	if (got != out.size()) {
		out.clear();
		return false;
	}
	return true;
}

void Ensure_Manifest(void)
{
	if (_ManifestLoaded) {
		return;
	}
	_ManifestLoaded = true;
	std::string text;
	std::string used;
	char const * const roots[2] = { "HD\\Buildings\\buildings.ini", "Data\\HD\\Buildings\\buildings.ini" };
	for (char const * rel : roots) {
		if (Read_Text_File(rel, text)) {
			used = rel;
			break;
		}
		std::string const data_dir = Data_Directory_Name();
		if (!data_dir.empty()) {
			std::string const full = data_dir + "\\" + rel;
			if (Read_Text_File(full.c_str(), text)) {
				used = full;
				break;
			}
		}
	}
	if (text.empty()) {
		return;
	}
	std::vector<GpuMeshBuilding::BuildingManifestEntry> parsed = GpuMeshBuilding::Parse_Manifest_Text(text);
	for (GpuMeshBuilding::BuildingManifestEntry & entry : parsed) {
		_Entries[entry.Id] = std::move(entry);
	}
	std::set<std::string> by_faction;
	for (auto const & [id, entry] : _Entries) {
		if (id.find("__") != std::string::npos) by_faction.insert(entry.BaseId);
	}
	for (auto & [id, entry] : _Entries) {
		entry.IsByFaction = by_faction.count(entry.BaseId) != 0;
	}
	// The same building under another emblem (GAPILE_CN) has the lamps of the plain one: without them its signals would be gone, as the
	// 1999 animations that carried them stay away from every model of that building.
	for (auto & [id, entry] : _Entries) {
		auto const plain = _Entries.find(entry.BaseId);
		if (plain == _Entries.end() || &plain->second == &entry || plain->second.OffsetX != entry.OffsetX || plain->second.OffsetY != entry.OffsetY) continue;
		if (entry.Scale == 1.0f && plain->second.Scale != 1.0f) {
			entry.Scale = plain->second.Scale;
		}
		if (!entry.Lamps.empty() || !entry.Covers.empty()) continue;
		entry.Lamps = plain->second.Lamps;
		entry.Covers = plain->second.Covers;
	}
	DebugString("[BLDG3D] loaded %u entries from %s\n", unsigned(_Entries.size()), used.c_str());
}

// Canonical_Stem of a type's name, kept as the name is written.
std::string const & Stem_Of(char const * name)
{
	static std::unordered_map<std::string_view, std::string> _stems;
	static std::deque<std::string> _names;
	auto const known = _stems.find(name);
	return known != _stems.end() ? known->second : _stems.emplace(_names.emplace_back(name), GpuMeshBuilding::Canonical_Stem(name)).first->second;
}

GpuMeshBuilding::BuildingManifestEntry const * Find_Entry_By_Name(char const * name)
{
	if (name == nullptr || name[0] == '\0') {
		return nullptr;
	}
	// Kept as the name is written. The entries are read once and stay where they are.
	static std::unordered_map<std::string_view, GpuMeshBuilding::BuildingManifestEntry const *> _known;
	static std::deque<std::string> _names;
	auto const known = _known.find(name);
	if (known != _known.end()) {
		return known->second;
	}
	auto const it = _Entries.find(GpuMeshBuilding::Canonical_Stem(name));
	GpuMeshBuilding::BuildingManifestEntry const * const entry = (it != _Entries.end()) ? &it->second : nullptr;
	if (_ManifestLoaded) {
		_known.emplace(_names.emplace_back(name), entry);
	}
	return entry;
}

bool Is_Nod_House(HouseClass const * house)
{
	if (house == NULL || house->Class == NULL) {
		return false;
	}
	return house->ActLike == HOUSE_BAD || house->Class->House == HOUSE_BAD || house->Class->Side == SIDE_NOD;
}

GpuMeshBuilding::BuildingManifestEntry const * Find_Entry_Of_Type(BuildingTypeClass const & type)
{
	auto const * const e = Find_Entry_By_Name(type.Graphic_Name());
	return e != nullptr ? e : Find_Entry_By_Name(type.IniName);
}

/*
 * The model of a faction. Each has its own of a building that several can own: section [GACNST__NOD] of buildings.ini, with the name of the
 * house or of its side as RULES.INI has it. A new faction needs its section and files there and nothing here. The plain section, without an
 * emblem, is for those who have none.
 */
GpuMeshBuilding::BuildingManifestEntry const * Of_Faction(GpuMeshBuilding::BuildingManifestEntry const * e, HouseClass const * house,
	HousesType act_like = HOUSE_NONE)
{
	if (e == nullptr || !e->IsByFaction || house == nullptr || house->Class == nullptr) {
		return e;
	}
	std::string const & base_id = e->BaseId;
	auto const own = [&base_id](char const * faction) {
		return Find_Entry_By_Name(GpuMeshBuilding::Faction_Id(base_id, faction).c_str());
	};
	HousesType const house_origin = ProductionFaction::House_Origin(house);
	HousesType const origin = act_like != HOUSE_NONE ? act_like : house_origin;
	if (origin == house_origin) {
		if (auto const * const mine = own(house->Class->IniName)) {
			return mine;
		}
	}
	if (origin >= 0 && origin < HouseTypes.Count() && HouseTypes[origin] != nullptr) {
		auto const * ht = HouseTypes[origin];
		if (auto const * mine = own(ht->IniName)) {
			return mine;
		}
		if (ht->Side >= 0 && ht->Side < Sides.Count() && (origin != HOUSE_BAD || ht->Side != SIDE_GDI)) {
			if (auto const * mine = own(Sides[ht->Side]->IniName)) {
				return mine;
			}
		}
	}
	if (origin == house_origin && origin != HOUSE_GOOD && origin != HOUSE_BAD) {
		SideType const side = house->Class->Side;
		if (side >= 0 && side < Sides.Count()) {
			if (auto const * const mine = own(Sides[side]->IniName)) {
				return mine;
			}
		}
	}
	return e;
}

GpuMeshBuilding::BuildingManifestEntry const * Find_Entry(BuildingClass const & building, bool scenario = false)
{
	if (building.Class == NULL) {
		return nullptr;
	}
	Ensure_Manifest();
	if (_Entries.empty()) {
		return nullptr;
	}
	if ((!scenario && FoundryArt::Select(building)) || stricmp(building.Class->IniName, "GAREFN") == 0) {
		return Find_Entry_By_Name("GAREFN");
	}
	GpuMeshBuilding::BuildingManifestEntry const * e = Find_Entry_Of_Type(*building.Class);
	if (Stem_Of(building.Class->IniName) == "CAARAY"
		|| (e == nullptr && stricmp(building.Class->IniName, "CASENSOR") == 0)) {
		if (auto const * array = Find_Entry_By_Name("CAARAY")) return array;
	}
	HouseClass const * house = building.House;
	e = Of_Faction(e, house, ProductionFaction::Object_Origin(building.ActLike, building.IsCaptured, ProductionFaction::House_Origin(house)));
	if (e != nullptr && e->Id == "GAPILE" && Is_Nod_House(building.House)) {
		bool const civilian = house->Class->House == HOUSE_NEUTRAL || house->Class->Side == SIDE_CIVILIAN
			|| stricmp(house->Class->IniName, "Special") == 0 || stricmp(house->Class->IniName, "Neutral") == 0;
		bool const mutant = house->Class->House == HOUSE_MUTANT || house->Class->Side == SIDE_MUTANT;
		if (BarracksFlagLogic::Use_Nod_Flag(civilian, mutant, true)) {
			if (house->Scheme >= 0 && house->Scheme < ColorSchemes.Count() && ColorSchemes[house->Scheme] != NULL) {
				RGBClass const colour = ColorSchemes[house->Scheme]->HSV;
				if (GarrisonLook::Art_White_Ink(colour.Get_Red(), colour.Get_Green(), colour.Get_Blue())) {
					if (auto const * white = Find_Entry_By_Name("GAPILE_CNW")) return white;
				}
			}
			if (auto const * nod = Find_Entry_By_Name("GAPILE_CN")) return nod;
		}
	}
	if (e != nullptr && e->Id == "GADEPT" && ProductionFaction::Nod_Look(building.ActLike, house)) {
		if (GpuMeshBuilding::BuildingManifestEntry const * nod_e = Find_Entry_By_Name("GADEPT_CN11")) {
			return nod_e;
		}
		if (GpuMeshBuilding::BuildingManifestEntry const * nod_v9 = Find_Entry_By_Name("GADEPT_CN")) {
			return nod_v9;
		}
	}
	return e;
}

bool Has_Lift_Body(BuildingClass const & building);


bool Eligible(BuildingClass const & building)
{
	if (!Building3D::Enabled() || building.Class == NULL) {
		return false;
	}
	if (building.Class->IsInvisibleInGame || building.Visual_Character() == VISUAL_HIDDEN) {
		return false;
	}
	if (building.Class->IsLaserFence) return false;
	if (building.Class->IsFirestormWall) {
		// A passive hub cannot replace the energy sheet, including straight runs.
		if ((building.FirestormWallFrame & 32) || stricmp(building.Class->IniName, "GAFSDF") != 0) return false;
	} else if (building.Class->IsGate) {
		auto const * gate = Find_Entry(building);
		if (!gate || (gate->Id != "GAGATE_A" && gate->Id != "GAGATE_B"
			&& gate->Id != "NAGATE_A" && gate->Id != "NAGATE_B")) return false;
	} else if (building.Class->IsWall) {
		return false;
	}
	if (Vehicle3D::Stands_In(building)) {
		return false;
	}
	return !TurretSink::Applies(&building) || Has_Lift_Body(building);
}

// Kept by the file's name, since each building in view asks for it several times in every picture; nothing is ever thrown out.
std::string const & Make_Mesh_Key(std::string const & filename)
{
	static std::unordered_map<std::string, std::string> _keys;
	auto const found = _keys.find(filename);
	if (found != _keys.end()) {
		return found->second;
	}
	std::string key = "B3D_";
	key.reserve(key.size() + filename.size());
	for (char ch : filename) {
		if (ch == '.') {
			break;
		}
		unsigned char const c = static_cast<unsigned char>(ch);
		key.push_back(std::isalnum(c) ? static_cast<char>(std::toupper(c)) : '_');
	}
	return _keys.emplace(filename, std::move(key)).first->second;
}

// Whether a building is to stand in snow. When that has just settled, or thawed, one changes after the other and not all in one picture.
bool In_Winter(BuildingClass const & building)
{
	bool const winter = Building3D::Is_Winter();
	double const own_turn = _WinterTurned + WINTER_SPREAD * Hash01(unsigned(building.Fetch_ID()), 19u);
	return RenderInterp::Seen_Seconds() < own_turn ? !winter : winter;
}


// The build-up pictures run: forwards while the building goes up, backwards while it is sold. A sale begins and holds with the finished body.
bool Builds(BuildingClass const & building)
{
	return building.BState == BSTATE_CONSTRUCTION || building.CurrentMission == MISSION_CONSTRUCTION;
}

// Whether a body that is loaded has a part of this name.
bool Has_Part(std::string const & key, char const * name)
{
	int count = 0, parents[GpuMeshPose::RIG_NODES_MAX] = {};
	float pivots[GpuMeshPose::RIG_NODES_MAX][3] = {};
	char const * names[GpuMeshPose::RIG_NODES_MAX] = {};
	if (!GpuMesh_Node_List(key.c_str(), count, parents, pivots, names)) {
		return false;
	}
	return std::any_of(names, names + count, [name](char const * part) { return part != nullptr && std::strcmp(part, name) == 0; });
}


// Of a vehicle that unfolds into its building: whose textures the pieces wear.
struct FilmCast
{
	std::string Body;
	std::string Winter;						// Empty where no snow lies.
	std::string Vehicle;
};

// False until every piece of it is loaded. What is missing is on its way then.
bool Film_Ready(bool nod, GpuMeshBuilding::BuildingManifestEntry const & entry, FilmCast * out = nullptr)
{
	if (entry.Film.empty()) {
		return false;
	}
	auto const have = [](std::string const & file, std::string const & night = std::string()) {
		return GpuMesh_Has_Building(Make_Mesh_Key(file).c_str(), file.c_str(), night.empty() ? nullptr : night.c_str());
	};
	bool ready = have(entry.Body[0], entry.Pick_Night(0, false));
	bool const winter = Building3D::Is_Winter() && !entry.Winter[0].empty();
	if (winter) {
		ready &= have(entry.Winter[0], entry.Pick_Night(0, true));
	}
	std::string const & vehicle = entry.FilmVehicle[nod ? 1 : 0];
	if (!entry.FilmParts.empty()) {
		ready &= GpuMesh_Has_Model(vehicle.c_str());
	}
	for (std::vector<std::string> const * files : { &entry.Film, &entry.FilmParts }) {
		for (std::string const & file : *files) {
			ready &= have(file) && GpuMesh_Build_Up(Make_Mesh_Key(file).c_str()) != nullptr;
		}
	}
	if (ready && out != nullptr) {
		out->Body = Make_Mesh_Key(entry.Body[0]);
		out->Winter = winter ? Make_Mesh_Key(entry.Winter[0]) : "";
		out->Vehicle = vehicle;
	}
	return ready;
}


/*
 * Whether a body can go up in place of those pictures, and which. It needs a track of its parts (meshbuildup.h); a gate has none and
 * rises as it closes, a turret on its lift comes up with that. The pictures know no damage, but a building that is sold comes down as it
 * stood if that body has a track too.
 */
bool Build_Up_Body(BuildingClass const & building, GpuMeshBuilding::BuildingManifestEntry const & entry,
	std::string * out_body = nullptr, std::string * out_night = nullptr)
{
	if (out_body == nullptr && Film_Ready(ProductionFaction::Nod_Look(building.ActLike, building.House), entry)) {
		return true;
	}
	bool const winter = In_Winter(building);
	int const stood = building.CurrentMission == MISSION_DECONSTRUCTION ? GpuMeshBuilding::Health_Stage_Index(float(building.HealthRatio)) : 0;
	for (int const stage : { stood, 0 }) {
		bool used_winter = false;
		std::string const & body = entry.Pick_Body(stage, winter, used_winter);
		if (body.empty()) {
			continue;
		}
		std::string const & night = entry.Pick_Night(stage, used_winter);
		std::string const & key = Make_Mesh_Key(body);
		if (!GpuMesh_Has_Building(key.c_str(), body.c_str(), night.empty() ? nullptr : night.c_str())) {
			continue;
		}
		if (building.Class->IsGate || (TurretSink::Applies(&building) ? Has_Part(key, "lift") : GpuMesh_Build_Up(key.c_str()) != nullptr)) {
			if (out_body != nullptr) *out_body = body;
			if (out_night != nullptr) *out_night = night;
			return true;
		}
	}
	return false;
}

// How much of the building stands at the moment this frame shows, 0 .. 1. It is finished when the last picture comes up.
float Build_Up_Share(BuildingClass const & building)
{
	BuildingTypeClass::AnimControlType const & pictures = building.Class->Anims[BSTATE_CONSTRUCTION];
	float done = 1.0f;
	if (GpuMeshPose::Build_Up_Waits(building.MissionQueue == MISSION_CONSTRUCTION, building.CurrentMission == MISSION_CONSTRUCTION, building.Status)) {
		done = 0.0f;
	} else if (!building.IsReadyToCommence) {
		int const rate = building.Fetch_Rate();
		done = GpuMeshPose::Build_Up_Share(building.Fetch_Stage(), building.Fetch_Timer(), rate, pictures.Start, pictures.Count);
		done = std::max(0.0f, done - float(RenderInterp::Behind()) / float(std::max(1, rate * (pictures.Count - 1))));
	}
	return building.CurrentMission == MISSION_DECONSTRUCTION ? 1.0f - done : done;
}

bool Garrison_Visible(BuildingClass const & building)
{
	if (building.IsRubble || building.Class == NULL || !building.Class->CanBeOccupied || building.BState == BSTATE_CONSTRUCTION) {
		return false;
	}
	if (building.Cargo.How_Many() <= 0 && !Viewdiag_Garrison_Show()) {
		return false;
	}
	Coord const bc = building.Center_Coord();
	if (Map.Is_Shrouded_Apparent(bc)) {
		return false;
	}
	if (Scen != NULL && Scen->Special.IsFogOfWar && building.IsFogged) {
		return false;
	}
	return true;
}

bool Guard_Mesh_Ready(BuildingClass const & building, GpuMeshBuilding::BuildingManifestEntry const & entry,
	int stage_idx, bool winter, std::string * out_file = nullptr)
{
	if (entry.GuardSlots <= 0) {
		return false;
	}
	HouseClass const * const ghouse = (Viewdiag_Garrison_Show() && !Viewdiag_Garrison_Owner() && PlayerPtr != NULL) ? PlayerPtr : building.House;
	std::string const & guard_file = entry.Pick_Guard(stage_idx, winter, Is_Nod_House(ghouse));
	if (guard_file.empty()) {
		return false;
	}
	std::string const & guard_key = Make_Mesh_Key(guard_file);
	if (!GpuMesh_Has_Building(guard_key.c_str(), guard_file.c_str(), nullptr)) {
		return false;
	}
	int node_count = 0;
	int parents[GpuMeshPose::RIG_NODES_MAX] = {};
	float pivots[GpuMeshPose::RIG_NODES_MAX][3] = {};
	char const * names[GpuMeshPose::RIG_NODES_MAX] = {};
	if (!GpuMesh_Node_List(guard_key.c_str(), node_count, parents, pivots, names) || node_count <= 0) {
		return false;
	}
	int const capped = std::min(node_count, GpuMeshBuilding::MAX_NODES);
	unsigned const all_mask = (capped > 0) ? ((1u << capped) - 1u) : 0u;
	if (all_mask != 0u && (GpuMeshBuilding::Guard_Hidden_Mask(node_count, names, 1) & all_mask) == all_mask) {
		return false;
	}
	if (out_file != nullptr) {
		*out_file = guard_file;
	}
	return true;
}

bool Valid_Defense_Nodes(BuildingClass const & building, int count, int const * parents,
	char const * const * names, unsigned & hidden)
{
	if (building.Class->IsFirestormWall) {
		return GpuMeshBuilding::Wall_Mask(count, names, building.FirestormWallFrame & 15, hidden);
	}
	return !building.Class->IsGate || GpuMeshBuilding::Valid_Gate_Nodes(count, parents, names);
}


// One model of a building as it stood in its last picture.
struct WreckShape
{
	GpuMeshInstance Inst;
	int NodeCount = 0;
	GpuMeshPose::Mat34 Nodes[GpuMeshPose::RIG_NODES_MAX];
	std::vector<GpuMeshLamp> Lamps;
	std::vector<float> Lights;
	float X = 0.0f, Y = 0.0f;			// From the building's draw point, tactical pixels.
	int Rides = -1;						// The piece of the body it falls with,
	float Size = 0.0f;					// and how far it reaches, mesh units.

	void Keep(GpuMeshInstance const & inst, int node_count, float x, float y)
	{
		Inst = inst;
		NodeCount = node_count;
		std::copy(inst.Parts, inst.Parts + node_count, Nodes);
		Lamps.assign(inst.Lamps, inst.Lamps + inst.LampCount);
		if (inst.Lights != nullptr) Lights.assign(inst.Lights, inst.Lights + GpuMeshFormat::LIGHTS_MAX);
		Inst.Parts = nullptr;
		Inst.Lamps = nullptr;
		Inst.LampCount = 0;
		Inst.Lights = nullptr;
		Inst.LodDither = 0.0f;
		Inst.Gone = 0.0f;
		Inst.Card = false;
		Inst.Share = 1.0f;
		X = x;
		Y = y;
	}
};

// While this is set, what would be added to the frame is kept here.
struct WreckCapture
{
	std::vector<WreckShape> Shapes;
	int Stage = -1;						// Of the damage it was last drawn with; -1: not lately.
};

WreckCapture * _Capture = nullptr;

// The tech flags on poles of their own, as they were last drawn, by building.
struct PoleShape
{
	WreckShape Shape;
	unsigned Picture = 0u;
};

std::unordered_map<unsigned, PoleShape> _Poles;


/*
 * Can higher ground in front of the building stand between its foundation and the eye? A step towards the viewer goes twelve pixels down on
 * the screen, and a level of height stands as many up.
 */
bool Has_Hill_Before(BuildingClass const & building)
{
	Cell const corner = building.PositionCell;
	int const base = Map[corner].Height;
	for (int y = 0; y < building.Class->Height(); ++y) {
		for (int x = 0; x < building.Class->Width(); ++x) {
			for (int steps = 1; steps <= 14; ++steps) {
				for (int across = (steps & 1) ? -1 : 0; across <= 1; across += 2) {
					Cell const front(corner.X + x + (steps + across) / 2, corner.Y + y + (steps - across) / 2);
					if (Map.In_Radar(front) && Map[front].Height > base + std::max(steps - 2, 0)) return true;
				}
			}
		}
	}
	return false;
}


// How one piece of an unfolding vehicle looks: what it wears, how far the snow has come over it (GpuMeshInstance::LodDither) and the paint on.
struct FilmLook
{
	char const * Wears = nullptr;
	float Dither = 0.0f;
	float Paint = 1.0f;
	float Metal = 1.0f;						// How light the bare metal is.
};

constexpr int SIGN_SLOTS[GpuMeshInstance::SIGNS_MAX] = { BANIM_ACTIVE_ONE, BANIM_ACTIVE_TWO, BANIM_ACTIVE_THREE, BANIM_ACTIVE_FOUR };

// The neon signs and lit boards of a building as part of its wall. One whose texture is not made yet stays the animation it is (Shows_Sign).
void Hang_Signs(BuildingClass const & building, GpuMeshBuilding::BuildingManifestEntry const & entry, GpuMeshInstance & inst, TrackedBuilding & tb)
{
	std::fill_n(tb.SignTypes, GpuMeshInstance::SIGNS_MAX, nullptr);
	tb.SignPicture = GpuMesh_Picture();
	float const night = std::clamp(float(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	float const storm = std::clamp(IonStormClass::Render_Storm_Darkness(), 0.0f, 1.0f);
	// A sign under an EMP shines, for its own unrest puts it out and on again.
	float const level = GpuMeshBuilding::Night_Window_Weight(night, storm, false, true, Options.BuildingNightLights)
		* (building.StunDuration > 0 ? 1.0f : std::clamp(Gpu_Building_Glow_Level(&building), 0.0f, 1.0f));
	for (int i = 0; i < GpuMeshInstance::SIGNS_MAX; ++i) {
		AnimClass const * const anim = building.Anims[SIGN_SLOTS[i]];
		if (anim == NULL || anim->Class == NULL || anim->IsInLimbo || anim->Is_Invisible() || !SignPicture::Is_Panel(*anim->Class)) {
			continue;
		}
		SignInterference::Playback play;
		HdPictures::Shown const shown = SignPicture::Shown_Now(*anim, &building, play);
		bool const steady_neon = anim->Class->IsNeonFlicker && !anim->Class->IsScreenNoise;
		GpuMeshSign & sign = inst.Signs[inst.SignCount];
		sign = GpuMeshSign{};
		if (!SignSheet::Find(shown.Shape, shown.First, shown.Last, shown.Frame, play.NextFrame, play.Mix, sign, steady_neon)) {
			continue;
		}
		// Its picture stands about its own place, and the model's draw point is the building's with the model's offset.
		Point2D const at = TacticalMap->Coord_To_Pixel_Absolute(anim->Render_Coord()) - TacticalMap->Coord_To_Pixel_Absolute(building.Render_Coord());
		sign.Box[0] += float(at.X) - entry.OffsetX;
		sign.Box[1] += float(at.Y + anim->Class->YDrawOffset) - entry.OffsetY;
		sign.Level = level;
		if (!SignPicture::Unrest(*anim, &building, sign.Mode, sign.Packed, sign.Seed)) {
			sign.Mode = -1.0f;
		}
		tb.SignTypes[i] = anim->Class;
		++inst.SignCount;
	}
	inst.SignClock = float(std::fmod(RenderInterp::Game_Seconds(), 60000.0));
	inst.SignNight = night;
}

bool Fill_And_Add_Mesh(std::string const & filename, std::string const & night_file, GpuMeshBuilding::BuildingManifestEntry const & entry,
	BuildingClass const & building, Point2D const & xy, Rect const & clip, int brightness, float night_w, float fixture_scale,
	bool cast_shadow, GpuMeshBuilding::BuildingPoseInput const & pose_in, int guard_filled_slots, bool is_guard, TrackedBuilding * snap_out = nullptr, int lift_px = 0, float opacity = 1.0f,
	float build_up = -1.0f, FilmLook const * film = nullptr, int flag_scheme = -1, TrackedBuilding * held = nullptr, float const * lights = nullptr)
{
	if (filename.empty()) {
		return false;
	}
	std::string const & key = Make_Mesh_Key(filename);
	if (!GpuMesh_Has_Building(key.c_str(), filename.c_str(), night_file.empty() ? nullptr : night_file.c_str())) {
		return false;
	}

	int node_count = 0;
	int parents[GpuMeshPose::RIG_NODES_MAX] = {};
	float pivots[GpuMeshPose::RIG_NODES_MAX][3] = {};
	char const * names[GpuMeshPose::RIG_NODES_MAX] = {};
	if (!GpuMesh_Node_List(key.c_str(), node_count, parents, pivots, names)) {
		return false;
	}

	GpuMeshPose::Mat34 world[GpuMeshPose::RIG_NODES_MAX];
	if (is_guard) {
		for (int i = 0; i < node_count; ++i) {
			GpuMeshPose::Mat34 local = GpuMeshPose::Mat34::Translation(pivots[i][0], pivots[i][1], pivots[i][2]);
			int const p = parents[i];
			world[i] = (p >= 0 && p < i) ? GpuMeshPose::Multiply(world[p], local) : local;
		}
	} else {
		GpuMeshBuilding::Evaluate_Building_Nodes_Base(entry.BaseId, entry.HasKinematics, node_count, parents, pivots, names, pose_in, world);
	}

	GpuMeshInstance inst;
	std::strncpy(inst.Name, key.c_str(), sizeof(inst.Name) - 1);
	std::strncpy(inst.Path, filename.c_str(), sizeof(inst.Path) - 1);
	if (!night_file.empty()) {
		std::strncpy(inst.NightPath, night_file.c_str(), sizeof(inst.NightPath) - 1);
	}
	inst.IsBuilding = true;
	bool const is_airstrip_105 = (entry.Id == "GAAIRS" || entry.Id == "NAAIRS");
	inst.Adjoins = film != nullptr && film->Wears != nullptr;
	float lowest[3], highest[3];
	if (building.Class->IsGate && !is_guard && GpuMesh_Bounds(key.c_str(), lowest, highest)) {
		// The wall goes on at both ends of its long side, which reach a little into the next cell.
		int const along = (highest[0] - lowest[0] > highest[1] - lowest[1]) ? 0 : 1;
		inst.Ends[along] = lowest[along] + 0.7f;
		inst.Ends[along + 2] = highest[along] - 0.7f;
	} else if (building.Class->IsFirestormWall && !is_guard) {
		// A line of wall goes on at the cell's edge, as that of the other walls does (CellClass, GAWALL).
		// The middle of its cell lies 6 px under the draw point's row, a quarter of a cell to the east and to the south.
		for (int i = 0; i < 4; ++i) inst.Ends[i] = ((i < 2 ? -0.5f : 0.5f) + ((i & 1) ? -0.25f : 0.25f)) * 33.9411255f;
	}
	bool const on_lift = entry.Id == "NALASR" && !is_guard && Has_Part(key, "lift");
	bool const yard_crate = filename == YardCrane::CRATE_FILE;
	if ((building.Class->IsGate || MeshPieces::Piece(entry.Id) == MeshPieces::PIECE_BLUE_SILO) && !is_guard) {
		std::copy_n(GpuMeshBuilding::GATE_FLOOR, 4, inst.Floor);
	} else if (on_lift) {
		std::copy_n(GpuMeshRigs::LIFT_FLOOR, 4, inst.Floor);
	} else if (is_airstrip_105 && !is_guard) {
		inst.Floor[0] = 0.0f;
		inst.Floor[1] = 0.0f;
		inst.Floor[2] = 1.0f;
		inst.Floor[3] = 0.10f;
	} else if (yard_crate) {
		std::copy_n(YardCrane::PAD_FLOOR, 4, inst.Floor);
	}
	if (build_up >= 0.0f) {
		GpuMeshBuildUp::Track const * const track = GpuMesh_Build_Up(key.c_str());
		if (track == nullptr) {
			return false;
		}
		inst.PartsLeftOut = GpuMeshBuildUp::Pose_Nodes(*track, build_up, world, inst.Floor);
		inst.Unfinished = true;
		inst.OpenShade = std::clamp((1.0f - build_up) * 1.6f, 0.0f, 1.0f);
	}
	if (film != nullptr) {
		inst.Wears = film->Wears;
		inst.LodDither = film->Dither;
	}
	if (entry.Turn != 0) {
		auto const turn = GpuMeshPose::Mat34::Quarters_Z(entry.Turn);
		for (int i = 0; i < node_count; ++i) world[i] = GpuMeshPose::Multiply(turn, world[i]);
	}
	if (entry.Scale != 1.0f) {
		GpuMeshBuilding::Scale_World_Nodes(world, node_count, entry.Scale);
		if (inst.Floor[0] != 0.0f || inst.Floor[1] != 0.0f || inst.Floor[2] != 0.0f) {
			inst.Floor[3] *= entry.Scale;
		}
		for (int i = 0; i < 4; ++i) {
			if (std::fabs(inst.Ends[i]) < 1.0e5f) {
				inst.Ends[i] *= entry.Scale;
			}
		}
	}
	// Building rigs have no tracks. The sign selects the pinned edge in vs_gpumesh.
	for (int i = 0; i < node_count; ++i) {
		if (names[i] == nullptr) continue;
		// The wind sock of the pad swings on its mast (meshrigs.h).
		bool const banner = std::strcmp(names[i], "cloth") == 0 && entry.Id != "GAHPAD";
		if (banner || std::strcmp(names[i], "flag") == 0) {
			if (banner && !is_guard && flag_scheme < 0) flag_scheme = Tech_Flag_Scheme(building);
			inst.PartBelts[0] = banner ? -float(i + 1) : float(i + 1);
			// Whole wave cycles are dropped on the unwrapped clock, so the phase never jumps. As in the pictures of 1999: CAARMR_A waves once
			// in its 10, GAPILE_C in its 6 and more slowly on a damaged building. The banner on a held house keeps the pace of GAPILE_C.
			bool const barracks = entry.BaseId == "GAPILE";
			double const waves = entry.Id == "CAARMR" ? 0.75 : (barracks || is_guard ? (float(building.HealthRatio) <= 0.5f ? 0.43 : 0.625) : 0.85);
			inst.PartBelts[1] = GpuMeshBuilding::TAU_F * float(std::fmod(RenderInterp::Seen_Seconds() * waves, 1.0)) + float(building.Fetch_ID() & 31);
			break;
		}
	}
	inst.NightWindow = night_w;
	inst.FixtureScale = on_lift ? fixture_scale * TurretSink::Pose(&building).LightScale : fixture_scale;
	inst.DrawX = float(xy.X) + entry.OffsetX;
	inst.DrawY = float(xy.Y) + entry.OffsetY;
	Set_Mesh_Clip(inst, clip);
	inst.ZAdjust = -1 - TacticalMap->Z_Lepton_To_Pixel(building.Height);
	if (building.Class->IsBridgeRepairHut || entry.Id == "CABHUT" || entry.Id == "CTBHUT") inst.ZAdjust += Building3D::HUT_ZADJUST;
	if (is_airstrip_105) inst.ZAdjust -= 4;
	if (lift_px != 0) {
		for (int i = 0; i < node_count; ++i) world[i].M[11] += float(lift_px) / GpuMeshBuilding::VZ;
	}
	bool const ghost = GpuSprite_Ghost_Open() || GpuMesh_Ghost_Active();
	inst.SteppedDepthKey = float(0x8000 - int(std::lround(inst.DrawY)) + inst.ZAdjust);
	inst.Ghost = ghost;
	inst.CastShadow = !ghost && cast_shadow && !is_airstrip_105;
	inst.Opening = entry.Dug && !is_guard && !building.IsRubble && !Has_Hill_Before(building);
	inst.Parts = world;
	if (!building.IsRubble && !is_guard) {
		if (!Valid_Defense_Nodes(building, node_count, parents, names, inst.PartsLeftOut)) return false;
		if (is_airstrip_105) {
			inst.PartsLeftOut |= GpuMeshBuilding::Airstrip_Hidden_Mask(entry.Id, node_count, names, pose_in.BayLift);
		}
		if (entry.Id == "NASAM_A" || (entry.Id == "NASAM" && node_count > 1)) {
			if (!GpuMeshBuilding::Valid_Sam_Nodes(node_count, parents, names)) return false;
		} else if (entry.Id == "GACTWR_B" || entry.Id == "GACTWR_C" || entry.Id == "GACTWR_D") {
			auto node = [&](char const * name) {
				for (int i = 0; i < node_count; ++i) if (names[i] && std::strcmp(names[i], name) == 0) return i;
				return -1;
			};
			int const hull = node("hull"), turret = node("turret");
			int const gun = node("launcher") >= 0 ? node("launcher") : node("barrel");
			if (hull < 0 || turret < 0 || gun < 0 || parents[gun] != turret || parents[turret] != hull) return false;
		}
	}
	if (is_guard && guard_filled_slots >= 0) {
		inst.PartsLeftOut = GpuMeshBuilding::Guard_Hidden_Mask(node_count, names, guard_filled_slots);
	}

	if (yard_crate && !YardCrane::At(pose_in.Crane).SteelShown) {
		for (int i = 0; i < node_count; ++i) {
			if (names[i] != nullptr && std::strcmp(names[i], "steel") == 0) inst.PartsLeftOut |= 1u << i;
		}
	}

	Vehicle3D::Set_Light(building, brightness, inst);
	auto const wear = [&](int index) {
		if (index < 0 || index >= ColorSchemes.Count() || ColorSchemes[index] == NULL) return;
		int r = 0, g = 0, b = 0;
		Map[building.PositionCell].Display_Tint(r, g, b);
		if (LightConvertClass const * const house = ColorSchemes[index]->Converter_For_Tint(r, g, b)) {
			for (int i = 0; i < 16; i++) {
				for (int c = 0; c < 3; c++) {
					inst.HouseRamp[i][c] = float(house->TcLighting.ramp[i][c]) / 255.0f;
				}
			}
		}
	};
	wear(flag_scheme);
	if (film != nullptr && film->Paint < 1.0f) {
		for (int i = 0; i < 16; ++i) {
			float const metal = std::min(1.0f, float(i) / 15.0f * film->Metal);
			for (float & c : inst.HouseRamp[i]) {
				c = std::lerp(metal, c, film->Paint);
			}
		}
	}
	if (snap_out != nullptr) {
		Light_Lamps(building, entry, node_count, names, inst.HouseRamp, *snap_out);
		inst.Lamps = snap_out->Lamps.data();
		inst.LampCount = int(snap_out->Lamps.size());
		inst.Lights = snap_out->Lights;
	} else {
		inst.Lights = lights;
		auto const yard = yard_crate ? _Tracked.find(unsigned(building.Fetch_ID())) : _Tracked.end();
		if (yard != _Tracked.end()) {
			// The crate stands in the light of the bay's lamps, which all hang on the hull: node 0 of either model.
			inst.Lamps = yard->second.Lamps.data();
			inst.LampCount = int(yard->second.Lamps.size());
		}
	}
	if (is_guard && building.Class->IsTerrainPalette) {
		// The terrain drawer carries no house ramp. The garrison overlay wears the holder's colour.
		HouseClass const * const ghouse = (Viewdiag_Garrison_Show() && !Viewdiag_Garrison_Owner() && PlayerPtr != NULL) ? PlayerPtr : building.House;
		if (ghouse != NULL) wear(ghouse->Scheme);
	}
	float lantern[GpuMeshFormat::LIGHTS_MAX] = {};
	if (held != nullptr) {
		std::fill_n(lantern, GpuMeshFormat::LIGHTS_MAX, held->Lantern);
		inst.Lights = lantern;
	}
	bool const hangs = !ghost && snap_out != nullptr && !is_guard && _Capture == nullptr && build_up < 0.0f;
	if (hangs) {
		Hang_Signs(building, entry, inst, *snap_out);
	}
	StealthEngineClass::Model_Look(building, inst);
	if (opacity < 1.0f) {
		inst.Card = true;
		inst.Share *= std::clamp(opacity, 0.0f, 1.0f);
	}
	if (_Capture != nullptr) {
		if (is_guard || inst.Wears != nullptr) return false;
		_Capture->Shapes.emplace_back().Keep(inst, node_count, inst.DrawX, inst.DrawY);
		return true;
	}
	bool const added = GpuMesh_Add_Instance(inst);
	if (hangs && !added) {
		std::fill_n(snap_out->SignTypes, GpuMeshInstance::SIGNS_MAX, nullptr);	// Their animations are drawn again.
	}
	if (!ghost && added && entry.Id == "TECHFLAG") {
		auto const it = _Tracked.find(unsigned(building.Fetch_ID()));
		if (it != _Tracked.end() && it->second.NodeCount > 0) {
			PoleShape & pole = _Poles[it->first];
			pole.Shape.Keep(inst, node_count, inst.DrawX - it->second.DrawX + it->second.OffsetX, inst.DrawY - it->second.DrawY + it->second.OffsetY);
			pole.Picture = GpuMesh_Picture();
		}
	}
	if (added) {
		unsigned const all_parts = (node_count >= 32) ? 0xFFFFFFFFu : ((1u << std::max(node_count, 0)) - 1u);
		Note_3D_Cover(building, key.c_str(), inst.DrawX, inst.DrawY, inst.ZAdjust, world, node_count, all_parts & ~inst.PartsLeftOut);
	}
	if (added && snap_out != nullptr) {
		int const nc = std::clamp(node_count, 0, GpuMeshPose::RIG_NODES_MAX);
		bool const mesh_changed = (snap_out->Key != key || snap_out->NodeCount != nc);
		if (mesh_changed) {
			snap_out->Key = key;
			snap_out->NodeCount = nc;
			for (int i = 0; i < nc; ++i) {
				snap_out->NodeNames[i] = (names[i] != nullptr) ? names[i] : "";
			}
			snap_out->Refresh_Node_Cache();
		}
		snap_out->DrawX = inst.DrawX;
		snap_out->DrawY = inst.DrawY;
		snap_out->OffsetX = entry.OffsetX;
		snap_out->OffsetY = entry.OffsetY;
		snap_out->ZAdjust = inst.ZAdjust;
		for (int i = 0; i < nc; ++i) {
			snap_out->World[i] = world[i];
		}
	}
	if (added && held != nullptr && held->Lantern > 0.0f) {
		for (int i = 0; i < node_count && held->SlitCount < TrackedBuilding::SLITS_MAX; ++i) {
			// A place without a slit stands at the origin of the model.
			bool const slit = names[i] != nullptr && std::strncmp(names[i], "position", 8) == 0 && ((inst.PartsLeftOut >> i) & 1u) == 0u
				&& (pivots[i][0] != 0.0f || pivots[i][1] != 0.0f || pivots[i][2] != 0.0f);
			if (!slit) continue;
			float sx = 0.0f, sy = 0.0f, zk = 0.0f, gx = 0.0f, gy = 0.0f, mz = 0.0f;
			GpuMeshBuilding::Project_Node_Offset(world[i], 0.0f, 0.0f, 0.0f, inst.DrawX, inst.DrawY, inst.ZAdjust, sx, sy, zk, &gx, &gy, &mz);
			float (&at)[3] = held->Slits[held->SlitCount++];
			GpuMeshBuilding::Node_To_World_Leptons(held->BaseX, held->BaseY, held->BaseZ, entry.OffsetX, entry.OffsetY, gx, gy, mz, at[0], at[1], at[2]);
		}
	}
	return added;
}


/*
 * A vehicle that unfolds into its building, or packs up again. The pieces end as the finished body, whose textures they wear, so nothing
 * changes with the last of them. In 1999 the snow lay on the building in the last four pictures only, and the paint of a bare casing was
 * on in the last one; here both come over the time between two pictures. The vehicle's own paint went with the first three.
 */
bool Draw_Film(BuildingClass const & building, GpuMeshBuilding::BuildingManifestEntry const & entry, FilmCast const & cast, Point2D const & xy, Rect const & clip, int brightness)
{
	float const share = Build_Up_Share(building);
	float const pictures = float(std::max(1, building.Class->Anims[BSTATE_CONSTRUCTION].Count - 1));	// Of 1999.
	float const left = (1.0f - share) * pictures;
	float const snow = cast.Winter.empty() ? 0.0f : std::clamp(4.0f - left, 0.0f, 1.0f);
	size_t const needed = entry.Film.size() * ((snow > 0.0f && snow < 1.0f) ? 2u : 1u) + entry.FilmParts.size();
	if (needed > size_t(GpuMesh_Remaining_Room())) return false;
	bool const cast_shadow = building.Cloak == UNCLOAKED && building.TranslucencyLevel < 8;
	GpuMeshBuilding::BuildingPoseInput const pose;

	bool drawn = false;
	auto const draw = [&](std::vector<std::string> const & files, std::string const & wears, float dither, bool shadow) {
		FilmLook look;
		look.Wears = wears.c_str();
		look.Dither = dither;
		look.Paint = entry.FilmBare ? std::clamp(std::max(1.0f - left, 1.0f - share * pictures / 3.0f), 0.0f, 1.0f) : 1.0f;
		look.Metal = 1.10f - 0.30f * std::clamp((share - 0.45f) / 0.45f, 0.0f, 1.0f);
		for (std::string const & file : files) {
			GpuMeshBuildUp::Track const * const track = GpuMesh_Build_Up(Make_Mesh_Key(file).c_str());
			if (track != nullptr && GpuMeshBuildUp::Shows_Anything(*track, share)) {
				drawn |= Fill_And_Add_Mesh(file, "", entry, building, xy, clip, brightness, 0.0f, 0.0f, shadow, pose, -1, false, nullptr, 0, 1.0f, share, &look);
			}
		}
	};
	if (snow < 1.0f) draw(entry.Film, cast.Body, -snow, cast_shadow);
	if (snow > 0.0f) draw(entry.Film, cast.Winter, snow < 1.0f ? snow : 0.0f, cast_shadow && snow >= 1.0f);
	draw(entry.FilmParts, cast.Vehicle, 0.0f, cast_shadow);
	return drawn;
}


/*
 * The finished body with each part where the build-up has it. Its lamps, windows, guards and upgrades come with the finished building,
 * whose mechanisms begin as new: their state is not touched here.
 */
bool Draw_Build_Up(BuildingClass const & building, GpuMeshBuilding::BuildingManifestEntry const & entry, Point2D const & xy, Rect const & clip, int brightness)
{
	FilmCast cast;
	if (Film_Ready(ProductionFaction::Nod_Look(building.ActLike, building.House), entry, &cast)) {
		return Draw_Film(building, entry, cast, xy, clip, brightness);
	}
	std::string body, night;
	if (!Build_Up_Body(building, entry, &body, &night)) {
		return false;
	}
	float const share = Build_Up_Share(building);
	if (building.Class->IsSiloDamage && building.CurrentMission != MISSION_DECONSTRUCTION) {
		Building3D::Silo_Empty(building);		// It fills once it stands.
	}

	// Its mechanisms stand as the finished building will have them first, or had them last.
	GpuMeshBuilding::BuildingPoseInput pose;
	pose.SpinTimeSec = 0.0f;
	pose.TurretYawRad = float(DirType(building.Class->StartFace).As_Radian32());
	pose.BarrelPitchRad = float(building.BarrelPitch.Current().As_Radian32());
	if (building.CurrentMission == MISSION_DECONSTRUCTION) {
		auto const it = _Tracked.find(unsigned(building.Fetch_ID()));
		if (it != _Tracked.end() && it->second.Anim.Initialized) {
			GpuMeshBuilding::BuildingAnimState const & last = it->second.Anim;
			pose.SpinTimeSec = last.SpinPhase;
			pose.DoorOpen = last.DoorOpen;
			pose.RepairPhase = last.RepairPhase;
			pose.LiftOpen = last.LiftOpen;
			pose.TurretYawRad = last.TurretYawRad;
			pose.BarrelPitchRad = last.BarrelPitchRad;
			pose.FillLevel = it->second.SiloFill;
		}
	}
	bool const on_lift = TurretSink::Applies(&building);
	if (building.Class->IsGate) {
		pose.DoorOpen = 1.0f - share;
	} else if (on_lift) {
		TurretSink::Rig(&building, pose.Rig);
	}

	bool const cast_shadow = building.Cloak == UNCLOAKED && building.TranslucencyLevel < 8;
	if (!Fill_And_Add_Mesh(body, night, entry, building, xy, clip, brightness, 0.0f, 0.0f, cast_shadow, pose, -1, false, nullptr, 0, 1.0f,
		building.Class->IsGate || on_lift ? -1.0f : share)) {
		return false;
	}
	if (on_lift) {
		MAIN_THREAD_ASSERT("Building3D::_Tracked");
		_Tracked[unsigned(building.Fetch_ID())].BuildUpPicture = GpuMesh_Picture();
	}
	if (entry.Id == "GAPOWR") {
		// The turbine it is built with is a model of its own. Without a track it appears with the finished building.
		if (auto const * turbine = Find_Entry_By_Name("GAPOWR_B")) {
			Point2D const at = building.Class->AnimData[BANIM_ACTIVE_TWO].Location;
			int dx = 0, dy = 0;
			GpuMeshBuilding::Gapowr_Turbine_Offset(at.X, at.Y, dx, dy);
			bool used_winter = false;
			MAIN_THREAD_ASSERT("Building3D::_Tracked");
			TrackedBuilding & tb = _Tracked[unsigned(building.Fetch_ID())];
			tb.BuiltInTurbine = Fill_And_Add_Mesh(turbine->Pick_Body(0, In_Winter(building), used_winter), "", *turbine, building,
				xy + Point2D(dx, dy), clip, brightness, 0.0f, 0.0f, false, pose, -1, false, nullptr, 0, 1.0f, share);
			tb.BuildUpPicture = GpuMesh_Picture();
		}
	}
	return true;
}

// The pad (BuildingLamp, @pad) a dock slot lies on: 1 is on the right and 2 in front.
int Pad_Of_Slot(BuildingClass const & building, int slot)
{
	if (!building.Is_Multi_Dock()) return 0;

	// World Y increases toward the front row, opposite the mesh Y axis.
	int left = 0, right = 0, back = 0, front = 0;
	auto const & offsets = building.Class->DockingOffsets;
	for (int i = 1; i < building.Dock_Capacity(); ++i) {
		if (offsets[i].X < offsets[left].X) left = i;
		if (offsets[i].X > offsets[right].X) right = i;
		if (offsets[i].Y < offsets[back].Y) back = i;
		if (offsets[i].Y > offsets[front].Y) front = i;
	}
	if (left == right || back == front) return slot % 4;
	return (2 * offsets[slot].X > offsets[left].X + offsets[right].X ? 1 : 0)
		+ (2 * offsets[slot].Y > offsets[back].Y + offsets[front].Y ? 2 : 0);
}


// What the lamps of the pads tell: the aircraft that is built for one, or the ammunition of the one that stands there and takes on more.
void Read_Pads(BuildingClass const & building, TrackedBuilding & tb)
{
	std::fill_n(tb.PadShare, 4, -1.0f);
	std::fill_n(tb.PadLoad, 4, 0.0f);
	if (tb.Producing) {
		tb.PadShare[Pad_Of_Slot(building, std::max(building.Find_Free_Dock_Slot(), 0))] = tb.ProductionProgress;
	}
	for (int slot = 0; slot < building.Dock_Capacity(); ++slot) {
		RadioClass const * const client = building.Is_Multi_Dock() ? building.DockSlots[slot] : building.Contact_With_Whom();
		if (client == nullptr || client->RTTI != RTTI_AIRCRAFT) continue;
		AircraftClass const & craft = static_cast<AircraftClass const &>(*client);
		if (craft.HeightAGL != 0 || craft.Ammo >= craft.Class->MaxAmmo
			|| ::Distance(Point2D(building.Docking_Coord_For(client)), Point2D(craft.Center_Coord())) >= 0x96) continue;
		int const pad = Pad_Of_Slot(building, slot);
		tb.PadShare[pad] = float(std::max(craft.Ammo, 0)) / float(craft.Class->MaxAmmo);
		tb.PadLoad[pad] = 1.0f / float(craft.Class->MaxAmmo);
	}
}


// What the signals at a refinery's bay tell. seconds: since the last picture.
void Read_Bay(BuildingClass const & building, TrackedBuilding & tb, float seconds)
{
	TechnoClass const * const client = building.Contact_With_Whom();
	UnitClass const * const truck = (client != nullptr && client->RTTI == RTTI_UNIT) ? static_cast<UnitClass const *>(client) : nullptr;
	if (truck != nullptr && truck->IsDumping) {
		tb.Bay = BAY_DOCKED;
		tb.BayClearing = BAY_CLEARS;
		return;
	}
	tb.BayClearing = std::max(0.0f, tb.BayClearing - seconds);
	if (tb.BayClearing > 0.0f || !building.IsOn || building.StunDuration > 0) {
		tb.Bay = BAY_SHUT;
	} else {
		tb.Bay = (truck != nullptr && truck->Class->IsToHarvest && ::Distance(Point2D(building.Center_Coord()), Point2D(truck->Center_Coord())) < BAY_CALLS)
			? BAY_DOCKING : BAY_FREE;
	}
}


/*
 * How far a gate has sunk, 0 .. 1, between the ticks as well. As in the original it stops one picture short of its last one, so its crown
 * stays to be seen in the slot of an open gate.
 */
float Gate_Open(BuildingClass const & building)
{
	DoorClass const & door = building.Door;
	float const stages = float(std::max(building.Class->GateStages, 1));
	float const most = (stages - 1.0f) / stages;
	if (door.Is_Door_Open()) return most;
	if (!door.Is_Door_Opening() && !door.Is_Door_Closing()) return 0.0f;
	float const ticks = std::max(float(building.Class->DeployTime * TICKS_PER_MINUTE), 1.0f);
	float const done = std::clamp(float(door.Percent_Complete()) - float(RenderInterp::Behind()) / ticks, 0.0f, 1.0f);
	return std::min(door.Is_Door_Closing() ? 1.0f - done : done, most);
}


void Update_Airstrip_State(BuildingClass const & building, TrackedBuilding & tb, float dt_s, bool first_frame)
{
	bool const is_nod = (tb.Id == "NAAIRS");
	int const cap = std::min(building.Dock_Capacity(), 4);
	for (int s = 0; s < 4; ++s) {
		if (tb.BayOwnerId[s] < 0) continue;
		bool alive = false;
		for (int i = 0; i < Aircraft.Count(); ++i) {
			AircraftClass const * air = Aircraft[i];
			if (air == NULL || !air->IsActive || air->IsInLimbo || air->Strength <= 0 || air->Fetch_ID() != tb.BayOwnerId[s]) continue;
			if (air->House != building.House || !air->Class || !air->Class->IsHTOL) break;
			TechnoClass const * contact = air->Contact_With_Whom();
			if (contact != NULL && contact->RTTI == RTTI_BUILDING && contact != &building &&
				static_cast<BuildingClass const *>(contact)->Class->IsAirstrip) {
				break;
			}
			alive = true;
			break;
		}
		if (!alive) tb.BayOwnerId[s] = -1;
	}
	for (int s = 0; s < cap; ++s) {
		auto const * air = dynamic_cast<AircraftClass const *>(building.DockSlots[s]);
		if (!air || !air->IsActive || air->IsInLimbo || air->Strength <= 0 || !air->Class || !air->Class->IsHTOL) continue;
		int const id = air->Fetch_ID();
		for (int k = 0; k < 4; ++k) {
			if (k != s && tb.BayOwnerId[k] == id) tb.BayOwnerId[k] = -1;
		}
		tb.BayOwnerId[s] = id;
	}
	if (first_frame) {
		for (int i = 0; i < Aircraft.Count(); ++i) {
			AircraftClass const * air = Aircraft[i];
			if (!air || !air->IsActive || air->IsInLimbo || air->Strength <= 0 || air->House != building.House || !air->Class || !air->Class->IsHTOL) continue;
			if (air->Class->Dock.Count() > 0 && !air->Class->Dock.Is_In_List(building.Class)) continue;
			int const id = air->Fetch_ID();
			bool already = false;
			for (int s = 0; s < 4; ++s) {
				if (tb.BayOwnerId[s] == id) already = true;
			}
			if (already) continue;
			for (int s = 0; s < cap; ++s) {
				if (tb.BayOwnerId[s] < 0) {
					tb.BayOwnerId[s] = id;
					break;
				}
			}
		}
	}
	int build_bay = -1;
	float build_frac = 0.0f;
	if (!IonStormClass::Is_Ion_Storm_Active() && building.House != NULL && building.Is_Powered_On()) {
		bool const shared = building.House->Is_Human_Player();
		FactoryClass * factory = shared ? building.House->Fetch_Factory(RTTI_AIRCRAFTTYPE) : building.Factory;
		if (factory != NULL && (factory->Is_Building() || factory->Completion() > 0)) {
			TechnoClass * product = factory->Get_Object();
			if (product != NULL && product->RTTI == RTTI_AIRCRAFT && product->TClass != NULL &&
				static_cast<AircraftClass *>(product)->Class->IsHTOL &&
				(product->TClass->Dock.Count() == 0 || product->TClass->Dock.Is_In_List(building.Class))) {
				bool mine = !shared;
				if (shared) {
					BuildingClass * exit = product->Who_Can_Build_Me(false, true);
					if (!exit) exit = product->Who_Can_Build_Me(true, true);
					mine = (exit == &building);
				}
				if (mine) {
					build_frac = std::clamp(float(factory->Completion()) / float(FactoryClass::STEP_COUNT), 0.0f, 1.0f);
					for (int s = 0; s < cap; ++s) {
						if (tb.BayOwnerId[s] < 0 && building.DockSlots[s] == NULL) {
							build_bay = s;
							break;
						}
					}
				}
			}
		}
	}
	tb.RunwayRollU = -1.0f;
	Coord const rwy_anchor = building.Docking_Coord();
	DirType const rwy_facing(building.Class->RunwayFacing);
	for (int s = 0; s < 4; ++s) {
		tb.BayStripMode[s] = GpuMeshBuilding::AirstripStripMode::Off;
		tb.BayStripFrac[s] = 0.0f;
		tb.BayStripLoaded[s] = 0;
		tb.BayStripRounds[s] = 2;
		bool const is_build = (s == build_bay);
		AircraftClass const * owner = nullptr;
		if (tb.BayOwnerId[s] >= 0) {
			for (int i = 0; i < Aircraft.Count(); ++i) {
				AircraftClass const * air = Aircraft[i];
				if (air && air->IsActive && !air->IsInLimbo && air->Strength > 0 && air->Fetch_ID() == tb.BayOwnerId[s]) {
					owner = air;
					break;
				}
			}
		}
		bool on_ground_or_approach = false;
		if (owner != nullptr) {
			auto const * fly = dynamic_cast<FlyLocomotionClass const *>(owner->Locomotion.GetInterfacePtr());
			HTOLPhaseType const phase = (fly != nullptr) ? fly->HTOL_Phase() : HTOL_NONE;
			bool const returning_here = (owner->Mission == MISSION_ENTER && owner->NavCom == &building);
			bool const parked_here = (owner->HeightAGL == 0 && ::Distance(Point2D(owner->Center_Coord()), Point2D(building.Docking_Coord_For_Slot(s))) < CELL_LEPTON / 3);
			bool const taxi_here = (fly != nullptr && fly->HTOL_Is_Taxiing());
			on_ground_or_approach = parked_here || taxi_here || (returning_here && phase >= HTOL_DOWNWIND) || (owner->HeightAGL == 0 && owner->Contact_With_Whom() == &building);
			if (is_nod && fly != nullptr && fly->HTOL_Is_Rolling_On_Runway() && owner->HeightAGL == 0) {
				double along = 0.0, lat = 0.0;
				HTOL::Runway_Projection(owner->Center_Coord(), rwy_anchor, rwy_facing, along, lat);
				if (std::abs(lat) < 160.0 && along >= -128.0 && along <= (double)HTOL::Takeoff_Roll_For(building.Class->RunwayThresholdOffset) + 128.0) {
					tb.RunwayRollU = std::clamp(float(along / std::max(1, building.Class->RunwayThresholdOffset)), 0.0f, 1.0f);
				}
			}
			if (fly != nullptr && fly->HTOL_Is_Taxiing()) {
				tb.BayStripMode[s] = (phase == HTOL_TAKEOFF_ROLL) ? GpuMeshBuilding::AirstripStripMode::GuideOut : GpuMeshBuilding::AirstripStripMode::GuideIn;
			} else if (parked_here && owner->Class != nullptr) {
				int const rounds = std::max(1, owner->Class->MaxAmmo);
				tb.BayStripRounds[s] = rounds;
				tb.BayStripLoaded[s] = std::max(0, owner->Ammo);
				if (owner->Ammo >= rounds) {
					tb.BayStripMode[s] = GpuMeshBuilding::AirstripStripMode::Ready;
					tb.BayStripFrac[s] = 1.0f;
				} else {
					int const timer = building.DockReloadTimers[s];
					int const per_round = std::max(1, int(owner->Class->Reload_Rate() * TICKS_PER_MINUTE));
					float const next = (timer > 0) ? std::clamp(1.0f - float(timer) / float(per_round), 0.0f, 1.0f) : 0.0f;
					tb.BayStripMode[s] = GpuMeshBuilding::AirstripStripMode::Reload;
					tb.BayStripFrac[s] = std::clamp((float(std::max(0, owner->Ammo)) + next) / float(rounds), 0.0f, 1.0f);
				}
			}
		} else if (is_build) {
			tb.BayStripMode[s] = GpuMeshBuilding::AirstripStripMode::Build;
			tb.BayStripFrac[s] = build_frac;
		}
		float const target = GpuMeshBuilding::Airstrip_Bay_Target_Lift(is_nod, owner != nullptr, is_build, build_frac, on_ground_or_approach);
		if (first_frame) {
			tb.BayLift[s] = target;
		} else {
			tb.BayLift[s] = GpuMeshBuilding::Airstrip_Step_Lift(tb.BayLift[s], target, dt_s, is_nod, is_build);
		}
	}
}


struct BarracksLeaver
{
	int Soldier = -1;
	int Barracks = -1;
	double Since = 0.0;		// Game seconds.
};

constexpr float BARRACKS_MESH_PER_LEPTON = GpuMeshBuilding::GdiBarracksExit::CELL_MESH / float(CELL_LEPTON_W);
constexpr double BARRACKS_WALKS_S = 3.2;
constexpr double BARRACKS_LATE_S = 0.6;
constexpr double BARRACKS_APPEARS_S = 0.24;

std::vector<BarracksLeaver> _BarracksLeavers;

BuildingClass const * Find_Barracks(int id)
{
	for (int i = 0; i < Buildings.Count(); ++i) {
		BuildingClass const * const building = Buildings[i];
		if (building != nullptr && building->Fetch_ID() == id) {
			return (building->IsActive && !building->IsInLimbo && building->Class != nullptr) ? building : nullptr;
		}
	}
	return nullptr;
}

void Barracks_In_Model(BuildingClass const & barracks, GpuMeshBuilding::BuildingManifestEntry const & entry, Coord const & at, float & x, float & y)
{
	float ox_c = 0.0f, oy_c = 0.0f;
	GpuMeshBuilding::GdiBarracksExit::Origin_In_Cells(entry.OffsetX, entry.OffsetY, ox_c, oy_c);
	Cell const corner = barracks.PositionCell;
	float const origin_x = (float(corner.X) + ox_c) * float(CELL_LEPTON_W);
	float const origin_y = (float(corner.Y) + oy_c) * float(CELL_LEPTON_W);
	x = (float(at.X) - origin_x) * BARRACKS_MESH_PER_LEPTON;
	y = (origin_y - float(at.Y)) * BARRACKS_MESH_PER_LEPTON;
}

bool Barracks_Still_Leaves(BarracksLeaver const & leaver, InfantryClass const * soldier)
{
	double const past = RenderInterp::Game_Seconds() - leaver.Since;
	return soldier != nullptr && past >= 0.0 && past < BARRACKS_WALKS_S + BARRACKS_LATE_S
		&& !soldier->IsInLimbo && soldier->Strength > 0 && soldier->HeightAGL <= 0;
}

bool Barracks_Exit_Passes(BuildingClass const & barracks, GpuMeshBuilding::BuildingManifestEntry const & entry)
{
	if (_BarracksLeavers.empty()) return false;
	double const now = RenderInterp::Game_Seconds();
	std::erase_if(_BarracksLeavers, [now](BarracksLeaver const & e) { return now < e.Since || now - e.Since >= BARRACKS_WALKS_S + BARRACKS_LATE_S; });
	float appears_x = 0.0f, appears_y = 0.0f;
	GpuMeshBuilding::GdiBarracksExit::Appears_In_Model(entry.OffsetX, entry.OffsetY, appears_x, appears_y);
	float const through = GpuMeshBuilding::GdiBarracksExit::Through(entry.Scale);
	for (BarracksLeaver const & leaver : _BarracksLeavers) {
		if (leaver.Barracks != barracks.Fetch_ID()) continue;
		AbstractClass const * const raw = TargetTracker[leaver.Soldier];
		if (raw == nullptr || raw->Fetch_RTTI() != RTTI_INFANTRY || raw->Fetch_ID() != leaver.Soldier) continue;
		auto const * const soldier = static_cast<InfantryClass const *>(raw);
		if (!Barracks_Still_Leaves(leaver, soldier)) continue;
		Coord at = soldier->Center_Coord();
		RenderInterp::Lerp(soldier, at);
		float x = 0.0f, y = 0.0f;
		Barracks_In_Model(barracks, entry, at, x, y);
		if (GpuMeshBuilding::GdiBarracksExit::Walked(y, appears_y) < through && now - leaver.Since < BARRACKS_WALKS_S) return true;
	}
	return false;
}


GpuMeshBuilding::BuildingPoseInput Build_Pose_Input(BuildingClass const & building, GpuMeshBuilding::BuildingManifestEntry const & entry,
	TrackedBuilding & tb, unsigned pic)
{
	bool const powered = building.Is_Powered_On();
	bool const is_nod = ProductionFaction::Nod_Look(building.ActLike, building.House);
	bool const active = (building.BState == BSTATE_ACTIVE);
	std::string const & base_id = entry.BaseId;
	bool const depot_repair = (base_id == "GADEPT") && (
		(building.CurrentMission == MISSION_REPAIR && building.In_Radio_Contact())
		|| building.Anims[BANIM_PRODUCTION] != NULL
		|| building.Anims[BANIM_SPECIAL_ONE] != NULL
		|| building.Anims[BANIM_SPECIAL_TWO] != NULL
		|| active);
	bool const repairing = depot_repair;

	// Door progress target for weapons factories and bays.
	float target_door = 0.0f;
	if (building.Door.Is_Door_Open()) {
		target_door = 1.0f;
	} else if (building.Door.Is_Door_Opening()) {
		target_door = std::clamp(float(building.Door.Percent_Complete()), 0.0f, 1.0f);
	} else if (building.Door.Is_Door_Closing()) {
		target_door = std::clamp(1.0f - float(building.Door.Percent_Complete()), 0.0f, 1.0f);
	}

	bool const firestorm_on = (building.House != NULL && building.House->FirestormDefenseActivated)
		|| building.Anims[BANIM_SPECIAL_ONE] != NULL
		|| active;
	bool const assembly = base_id == "NASAM" || base_id == "GACTWR";
	bool const armed = assembly || base_id == "NAPULS";
	int const cur_arm = int(building.Arm.Value());
	bool const fired = tb.Anim.Initialized && cur_arm > tb.LastArmValue;
	bool const recoil_trig = (armed || base_id == "NALASR") && (building.IsInRecoilState || fired);
	float const target_lift = powered && base_id == "GAFIRE" && firestorm_on ? 1.0f : 0.0f;
	float const target_yaw = armed ? float(VoxelFacing::Exact_Radian(building.PrimaryFacing.Current())) : 0.0f;
	float target_pitch = armed ? std::remainder(float(VoxelFacing::Exact_Radian(building.BarrelPitch.Current())), GpuMeshBuilding::TAU_F) : 0.0f;
	if (assembly && !building.Class->IsBarrelAnimAVoxel) {
		target_pitch = 0.0f;
		if (building.TarCom) {
			Coord const from = building.Center_Coord(), to = building.TarCom->Center_Coord();
			target_pitch = GpuMeshBuilding::Weapon_Elevation(float(to.X - from.X), float(to.Y - from.Y), float(to.Z - from.Z));
		}
	}

	bool const was_init = tb.Anim.Initialized;
	bool const is_new_picture = !was_init || tb.LastDrawSerial != pic;
	MeshPieces::PieceType const piece = MeshPieces::Piece(base_id);
	double const now_sec = RenderInterp::Game_Seconds();
	double const seen_sec = RenderInterp::Seen_Seconds();
	float dt_s = 0.0f, seen_s = 0.0f;
	if (was_init && is_new_picture) {
		dt_s = float(std::max(0.0, now_sec - tb.LastTimeSec));
		seen_s = float(std::max(0.0, seen_sec - tb.LastSeenSec));
	}
	if (is_new_picture) {
		tb.LastTimeSec = now_sec;
		tb.LastSeenSec = seen_sec;
	}
	if (is_new_picture) {
		// A pad that is not the one the aircraft will come to shows nothing.
		bool primary = false;
		bool const aircraft = building.Class->ToBuild == RTTI_AIRCRAFTTYPE;
		tb.Producing = Building3D::Factory_Producing_State(building, tb.ProductionProgress, primary) && (primary || !aircraft);
		if (building.Class->IsHelipad) Read_Pads(building, tb);
		if (building.Class->IsDockUnload) Read_Bay(building, tb, dt_s);
		if (base_id == "GAAIRS" || base_id == "NAAIRS") Update_Airstrip_State(building, tb, dt_s, !was_init);
		if (building.Class->IsSiloDamage || piece == MeshPieces::PIECE_GREEN_SILO) {
			Building3D::Silo_Levels(building, tb.SiloFill, tb.SiloBlueShare);
		}
		tb.Anim.Step(dt_s, powered, repairing, target_door, target_lift, target_yaw, target_pitch, recoil_trig, seen_s);
		if (base_id == "GAPILE") {
			tb.Rigs.Barracks.Step(dt_s, seen_s, Barracks_Exit_Passes(building, entry) || BarracksDoor::Passes(building));
		} else {
			BuildingRigs::Advance(building, base_id, dt_s, seen_s, fired, tb.Rigs);
		}
		tb.LastArmValue = cur_arm;
	}

	GpuMeshBuilding::BuildingPoseInput in;
	in.TimeSec = float(std::fmod(now_sec, 3600.0));
	std::copy_n(tb.BayLift, 4, in.BayLift);
	if (!was_init && (base_id == "GAAIRC" || base_id == "NAAIRC" || base_id == "GAAIRS" || base_id == "NAAIRS")) {
		// Pick up the sprite's phase even when the mesh arrives halfway through a turn.
		AnimClass const * const radar = building.Anims[BANIM_ACTIVE_ONE];
		if (radar != nullptr && radar->Class != nullptr && radar->Class->LoopEnd > radar->Class->LoopStart) {
			tb.Anim.SpinPhase = GpuMeshBuilding::Art_Period(19, 280)
				* GpuMeshBuilding::Frac(Anim_Stage(*radar) / float(radar->Class->LoopEnd - radar->Class->LoopStart));
		}
	}
	if (base_id == "NAREFN") {
		// NAREFN_B burns off gas in one gust, then rests for a while.
		bool hurt = false;
		AnimClass const * const gust = Layer_Anim(building, "NAREFN_B", hurt);
		tb.Flame = gust != nullptr ? tb.Anim.SpinRate * GpuMeshBuilding::Lamp_Level("049aabcceeccfedd9630", Anim_Stage(*gust), true) : 0.0f;
		in.Flame = tb.Flame;
	}
	in.SpinTimeSec = tb.Anim.SpinPhase;
	in.Powered = powered;
	in.IsNod = is_nod;
	in.Active = active;
	in.FillLevel = tb.SiloFill;
	in.Producing = tb.Producing;
	in.ProductionProgress = tb.ProductionProgress;
	AnimClass const * production = building.Anims[BANIM_PRODUCTION];
	if (production == nullptr) production = building.Anims[BANIM_PRE_PRODUCTION];
	if (!in.Producing && production != nullptr && production->Class != nullptr) {
		in.Producing = true;
		float const rate = float(production->Fetch_Rate());
		float const step = (rate > 0.0f && !production->Is_Disabled())
			? std::clamp((rate - 1.0f - float(production->Fetch_Timer()) - float(RenderInterp::Behind())) / rate, 0.0f, 1.0f) : 0.0f;
		in.ProductionProgress = (float(production->Fetch_Stage()) + step) / float(std::max(1, production->Class->Stages - 1));
	}
	// The yard's crane works for every building that is placed, as its picture GACNST_D does, whatever is being built meanwhile.
	AnimClass const * const crate = base_id == "GACNST" ? building.Anims[BANIM_PRODUCTION] : nullptr;
	if (crate != nullptr && crate->Class != nullptr && tb.Visible) {
		in.Crane = std::clamp(Anim_Stage(*crate) / float(std::max(1, crate->Class->Stages)), 0.0f, 1.0f);
	}
	if (!in.Producing && building.Mission == MISSION_UNLOAD && building.Class->ToBuild == RTTI_UNITTYPE) {
		in.Producing = true;
		in.ProductionProgress = 1.0f;
	}
	in.DoorOpen = tb.Anim.Door_For_Pose(building.Class->IsGate, building.IsRubble, building.Class->IsGate ? Gate_Open(building) : target_door);
	in.RepairPhase = tb.Anim.RepairPhase;
	in.LiftOpen = tb.Anim.LiftOpen;
	in.TurretYawRad = tb.Anim.TurretYawRad;
	in.BarrelPitchRad = tb.Anim.BarrelPitchRad;
	in.Recoil = tb.Anim.Recoil;
	if (base_id == "MWAR" && !building.IsRubble) in.DoorOpen = BuildingRigs::Bay_Open(building);
	BuildingRigs::Read(building, base_id, tb.Rigs, in.Rig);
	in.Rig.GunKick = tb.Anim.Recoil;
	if (!building.IsRubble) in.Exit = tb.Rigs.Barracks.Exit();
	tb.SiloFlash = GpuMeshRigs::Silo_Flash(in.Rig.SiloPicture);
	if (piece != MeshPieces::PIECE_NONE) {
		if (is_new_picture) {
			bool const repairs = building.Anims[BANIM_PRODUCTION] != nullptr || building.Anims[BANIM_SPECIAL_ONE] != nullptr
				|| building.Anims[BANIM_SPECIAL_TWO] != nullptr;
			tb.Work.Step(seen_s, powered && (piece == MeshPieces::PIECE_FACTORY ? in.Producing : (piece == MeshPieces::PIECE_SHOP && repairs)));
			HouseClass const * const house = building.House;
			bool const unclaimed = house == nullptr || house->Class == nullptr || house->Class->House == HOUSE_NEUTRAL || house->Class->Side == SIDE_CIVILIAN;
			tb.Store.Step(dt_s, (piece == MeshPieces::PIECE_GREEN_SILO && unclaimed) ? std::max(tb.SiloFill, MeshPieces::UNCLAIMED_FILL) : tb.SiloFill);
		}
		tb.Piece.Fill = tb.Store.Shown;
		tb.Piece.Door = in.DoorOpen;
		tb.Piece.Spin = in.SpinTimeSec;
		tb.Piece.Work = tb.Work.Level;
		tb.Piece.WorkTime = tb.Work.Seconds;
		tb.Piece.Table = tb.Work.Turns;
		tb.Piece.Broken = GpuMeshBuilding::Health_Stage_Index(float(building.HealthRatio)) >= 2;
		in.Piece = tb.Piece;
	}
	return in;
}

GpuMeshBuilding::BuildingManifestEntry const * Find_Upgrade_Entry(BuildingTypeClass const * upg)
{
	if (upg == NULL) {
		return nullptr;
	}
	if (GpuMeshBuilding::BuildingManifestEntry const * e = Find_Entry_By_Name(upg->Graphic_Name())) {
		return e;
	}
	if (GpuMeshBuilding::BuildingManifestEntry const * e = Find_Entry_By_Name(upg->IniName)) {
		return e;
	}
	if (stricmp(upg->IniName, "GAPOWRUP") == 0) {
		return Find_Entry_By_Name("GAPOWR_B");
	}
	if (upg->IsThreatRatingNode) {
		return Find_Entry_By_Name("GAPLUG_D");
	}
	return nullptr;
}

char const * Weapon_Assembly(BuildingClass const & building, std::string const & id)
{
	if (id == "NASAM") return "NASAM_A";
	if (id != "GACTWR") return nullptr;
	// PowersUpToLevel advances several levels but installs just one upgrade.
	int const slot = building.UpgradeLevel - 1;
	int index = building.TurretIndex;
	if (slot >= 0 && slot < BUILDING_UPGRADE_MAX && building.Upgrades[slot]) {
		auto const * up = building.Upgrades[slot];
		if (stricmp(up->IniName, "GAVULC") == 0) index = 0;
		else if (stricmp(up->IniName, "GAROCK") == 0) index = 1;
		else if (stricmp(up->IniName, "GACSAM") == 0) index = 2;
		else if (index < 0) index = slot;
	}
	static constexpr char const * weapons[] = { "GACTWR_B", "GACTWR_C", "GACTWR_D" };
	return index >= 0 && index < 3 ? weapons[index] : nullptr;
}

bool Is_Modeled_Anim_Building(std::string_view base_id)
{
	static constexpr char const * IDS[] = {
		"GAWEAP", "NAWEAP", "GADEPT", "GAFIRE", "GACNST", "GARADR", "NARADR",
		"GAPLUG", "GAAIRC", "NAAIRC", "GAAIRS", "NAAIRS", "GAKODK", "GAPILE", "NAHAND", "NAPULS", "NAREFN",
		"GAPLUG_E", "GAPLUG_F", "GAPLUG_G", "GAPOWR", "GAPOWR_B", "NAPOWR", "NAAPWR",
		"GATECH", "CAARAY", "GAREFN", "GASILO", "GASPOT", "NATMPL", "NTPYRA", "CASPIK"
	};
	for (char const * k : IDS) {
		if (base_id == k) {
			return true;
		}
	}
	return false;
}

bool Is_Excluded_Anim_Name(char const * name)
{
	if (name == nullptr) {
		return false;
	}
	std::string const up = GpuMeshBuilding::Canonical_Stem(name);
	static constexpr char const * KEEP[] = {
		"NAOBEL_A", "NAREFN_B"
	};
	for (char const * k : KEEP) {
		if (up == k) {
			return true;
		}
	}
	if (up.starts_with("GAFIRE_")) return false;
	if (up.find("FIRE") != std::string::npos || up.find("SMOKE") != std::string::npos || up.find("FLAME") != std::string::npos) {
		return true;
	}
	return false;
}

struct BodyFiles
{
	std::string const * Body;		// Never null, empty when the building has no model.
	std::string const * Night;
	int Stage;
	bool IsStandIn;
	bool IsReady;
};

/*
 * The model of a stage of damage. While that loads, the nearest stage that is there already stands in for it: a building one step behind
 * for a moment is seen less than one that turns into its sprite and back.
 */
BodyFiles Find_Body(GpuMeshBuilding::BuildingManifestEntry const & entry, int stage_idx, bool winter, bool with_night = true)
{
	static std::string const NONE;
	auto const pick = [&](int stage, bool snowed) {
		bool used_winter = false;
		std::string const & body = entry.Pick_Body(stage, snowed, used_winter);
		std::string const & night = with_night ? entry.Pick_Night(stage, used_winter) : NONE;
		// A sparse manifest can substitute another stage before streaming even starts.
		for (int i = 0; i < GpuMeshBuilding::HEALTH_STAGES; ++i) {
			if (&body == &entry.Body[i] || &body == &entry.Winter[i]) {
				stage = i;
				break;
			}
		}
		return BodyFiles{ &body, &night, stage, false, false };
	};
	BodyFiles wanted = pick(stage_idx, winter);
	wanted.IsReady = GpuMesh_Has_Building(Make_Mesh_Key(*wanted.Body).c_str(), wanted.Body->c_str(), wanted.Night->c_str());
	if (wanted.IsReady || GpuMesh_Settled_Key(Make_Mesh_Key(*wanted.Body).c_str())) {
		return wanted;
	}
	for (bool const snowed : { winter, !winter }) {
		for (int distance = 0; distance < GpuMeshBuilding::HEALTH_STAGES; ++distance) {
			for (int const stage : { stage_idx - distance, stage_idx + distance }) {
				if (stage < 0 || stage >= GpuMeshBuilding::HEALTH_STAGES) {
					continue;
				}
				BodyFiles held = pick(stage, snowed);
				std::string const & key = Make_Mesh_Key(*held.Body);
				// Only a settled one is asked for, so none is loaded to stand in.
				held.IsReady = GpuMesh_Settled_Key(key.c_str()) && GpuMesh_Has_Building(key.c_str(), held.Body->c_str(), held.Night->c_str());
				if (held.IsReady) {
					held.IsStandIn = (held.Stage != wanted.Stage);
					return held;
				}
			}
		}
	}
	return wanted;
}

bool Has_Lift_Body(BuildingClass const & building)
{
	GpuMeshBuilding::BuildingManifestEntry const * const entry = Find_Entry(building);
	if (entry == nullptr || building.IsRubble) return false;
	if (Builds(building)) return Build_Up_Body(building, *entry);
	BodyFiles const body = Find_Body(*entry, GpuMeshBuilding::Health_Stage_Index(float(building.HealthRatio)), In_Winter(building));
	return body.IsReady && Has_Part(Make_Mesh_Key(*body.Body), "lift");
}


// Whether its model stands there and has this part in the body it shows.
bool Has_Standing_Part(BuildingClass const & building, GpuMeshBuilding::BuildingManifestEntry const & entry, char const * part)
{
	if (!Building3D::Stands_In(building) || Builds(building)) return false;
	BodyFiles const body = Find_Body(entry, GpuMeshBuilding::Health_Stage_Index(float(building.HealthRatio)), In_Winter(building));
	return body.IsReady && Has_Part(Make_Mesh_Key(*body.Body), part);
}


// Are the soldiers in a garrisoned building still being loaded? Its body shows without them meanwhile.
bool Guard_Mesh_Coming(BuildingClass const & building, GpuMeshBuilding::BuildingManifestEntry const & entry, int stage_idx, bool winter)
{
	if (entry.GuardSlots <= 0) {
		return false;
	}
	HouseClass const * const ghouse = (Viewdiag_Garrison_Show() && !Viewdiag_Garrison_Owner() && PlayerPtr != NULL) ? PlayerPtr : building.House;
	std::string const & guard_file = entry.Pick_Guard(stage_idx, winter, Is_Nod_House(ghouse));
	return !guard_file.empty() && !GpuMesh_Settled_Key(Make_Mesh_Key(guard_file).c_str());
}

}	// namespace

bool Building3D::Is_Winter(void)
{
	if (Scen == nullptr) {
		_WinterLatched = false;
		return false;
	}
	if (Scen->Theater == THEATER_SNOW) return true;
	// Each building in view asks several times: the weather is looked at once in every picture and tick.
	unsigned const picture = GpuMesh_Picture();
	if (_WinterKnown && _WinterPicture == picture && _WinterFrame == Frame) {
		return _WinterLatched;
	}
	_WinterPicture = picture;
	_WinterFrame = Frame;
	bool const before = _WinterLatched;
	float wet = 0.0f, rain = 0.0f, snow = 0.0f, dust = 0.0f;
	IonStormClass::Render_Surface_State(wet, rain, snow, dust);
	int const sim_snow = IonStormClass::Sim_Snow_Cover();
	if (!_WinterLatched) {
		if (snow >= 0.30f || sim_snow >= WINTER_SNOW_THRESHOLD) {
			_WinterLatched = true;
		}
	} else if (snow <= 0.18f && sim_snow <= 184) {
		_WinterLatched = false;
	}
	if (_WinterKnown && _WinterLatched != before) {
		_WinterTurned = RenderInterp::Seen_Seconds();
	}
	_WinterKnown = true;
	return _WinterLatched;
}


char const * Building3D::Bridge_Ending(char const * picture)
{
	static TheaterType _theater = THEATER_NONE;
	static std::unordered_map<std::string, bool> _own;		// Looks for a file, so an answer is kept.
	if (Scen == nullptr) {
		return "";
	}
	if (_theater != Scen->Theater) {
		_theater = Scen->Theater;
		_own.clear();
	}
	char const * const key = (picture != nullptr) ? picture : "";
	char const * theater_end = nullptr;
	switch (_theater) {
		case THEATER_PACIFICNW: theater_end = "_PNW"; break;
		case THEATER_TOKYO: theater_end = "_TKY"; break;
		case THEATER_BADLANDS: theater_end = "_BAD"; break;
		default: break;
	}
	auto const has_bridge_tsm = [](char const * stem, char const * end) -> bool {
		static char const * const roots[2] = { "HD\\Bridges\\", "Data\\HD\\Bridges\\" };
		std::string const data_dir = Data_Directory_Name();
		std::string const name = std::string(stem) + end + ".TSM";
		auto const file_ok = [](std::string const & path) -> bool {
			std::FILE * fp = std::fopen(path.c_str(), "rb");
			if (fp == nullptr) {
				return false;
			}
			bool const ok = (std::fseek(fp, 0, SEEK_END) == 0 && std::ftell(fp) >= 32);
			std::fclose(fp);
			return ok;
		};
		for (char const * root : roots) {
			std::string const rel = std::string(root) + name;
			if (file_ok(rel)) {
				return true;
			}
			if (!data_dir.empty() && file_ok(data_dir + "\\" + rel)) {
				return true;
			}
		}
		return false;
	};
	auto const probe_models = [&](char const * pic, char const * end) -> bool {
		if (std::strcmp(pic, "NHRD01") == 0) {
			return has_bridge_tsm("TRUSS_HEAD", end) && has_bridge_tsm("NROAD_DECK", end);
		}
		if (std::strcmp(pic, "BRIDGE") == 0) {
			return has_bridge_tsm("ROAD_DECK", end);
		}
		if (std::strcmp(pic, "LOBRDG01") == 0) {
			return has_bridge_tsm("LOW_DECK", end);
		}
		if (std::strcmp(pic, "TUNNEL01") == 0) {
			return has_bridge_tsm("TUN_S", end);
		}
		if (std::strcmp(pic, "SUSPBR01") == 0) {
			return has_bridge_tsm("SUSP_DECK", end);
		}
		return true;
	};
	auto const found = _own.find(key);
	bool own = false;
	if (found != _own.end()) {
		own = found->second;
	} else {
		// Probe HD/Bridges/*_<THEATER>.TSM directly instead of legacy theater sprite suffixes (.PNW/.TKY/.BAD).
		own = theater_end != nullptr
			&& Theater_Traits(_theater).Base != THEATER_NONE
			&& probe_models(key, theater_end);
		_own[key] = own;
	}
	if (own && theater_end != nullptr) {
		return theater_end;
	}
	if (ScenarioInit > 0) {
		bool const winter = Scen->Theater == THEATER_SNOW || IonStormClass::Sim_Snow_Cover() >= WINTER_SNOW_THRESHOLD;
		return winter ? "_W" : "";
	}
	return Is_Winter() ? "_W" : "";
}


float Building3D::Bridge_Lamps(void)
{
	return std::clamp(float(IonStormClass::Night_Lamp_Level()) / 1024.0f, 0.0f, 1.0f);
}


bool Building3D::Single_Node_Model(char const * key)
{
	int count = 0, parents[GpuMeshPose::RIG_NODES_MAX] = {};
	float pivots[GpuMeshPose::RIG_NODES_MAX][3] = {};
	char const * names[GpuMeshPose::RIG_NODES_MAX] = {};
	return GpuMesh_Node_List(key, count, parents, pivots, names) && count == 1;
}


bool Building3D::Enabled(void)
{
	if (!GpuTerrain_World_View_Active() || !GpuTerrain_True_Colour_Frame()) {
		return false;
	}
	return GpuMesh_Available();
}

bool Building3D::Has_Custom_Lights(BuildingClass const & building)
{
	if (!Stands_In(building)) return false;
	auto const * entry = Find_Entry(building);
	return entry != nullptr && Has_Full_Custom_Lights_Id(entry->BaseId);
}

static bool Work_Out_Stands_In(BuildingClass const & building);

// Asked up to eight times for each building in every picture, and nothing it hangs on changes while one is drawn. One with moving
// nodes needs room in the picture as well, which is asked for each time.
bool Building3D::Stands_In(BuildingClass const & building)
{
	struct Answer
	{
		BuildingClass const * Building = nullptr;
		unsigned Picture = 0u;
		bool IsIn = false;
	};
	static std::array<Answer, 2048> _answers;
	if (!GpuCfx_Recording() || building.Class == NULL || building.Class->IsGate || building.Class->IsFirestormWall) {
		return Work_Out_Stands_In(building);
	}
	Answer & answer = _answers[(reinterpret_cast<uintptr_t>(&building) * 0x9E3779B97F4A7C15ull) >> 53];
	unsigned const picture = GpuMesh_Picture();
	if (answer.Building != &building || answer.Picture != picture) {
		answer = { &building, picture, Work_Out_Stands_In(building) };
	}
	return answer.IsIn;
}

static bool Work_Out_Stands_In(BuildingClass const & building)
{
	if (!Eligible(building)) {
		return false;
	}
	GpuMeshBuilding::BuildingManifestEntry const * entry = Find_Entry(building);
	if (entry == nullptr) {
		return false;
	}
	if (building.IsRubble) {
		return !entry->Rubble.empty()
			&& GpuMesh_Has_Building(Make_Mesh_Key(entry->Rubble).c_str(), entry->Rubble.c_str(), nullptr);
	}
	if (Builds(building)) {
		return Build_Up_Body(building, *entry);
	}
	int const stage_idx = GpuMeshBuilding::Health_Stage_Index(float(building.HealthRatio));
	bool const winter = In_Winter(building);
	// The sandbags, plates and banner of a held house are a model too. Without that file the house is drawn from its garrison picture, if the
	// theater has one.
	if (Garrison_Visible(building) && building.Get_Image_Data() != nullptr
		&& !Guard_Mesh_Ready(building, *entry, stage_idx, winter) && !Guard_Mesh_Coming(building, *entry, stage_idx, winter)) {
		return false;
	}
	BodyFiles const body = Find_Body(*entry, stage_idx, winter);
	std::string const & key = Make_Mesh_Key(*body.Body);
	auto ready = [&]() {
		if (!body.IsReady) return false;
		if (!building.Class->IsGate && !building.Class->IsFirestormWall) return true;
		int count = 0, parents[GpuMeshPose::RIG_NODES_MAX] = {};
		float pivots[GpuMeshPose::RIG_NODES_MAX][3] = {};
		char const * names[GpuMeshPose::RIG_NODES_MAX] = {};
		unsigned hidden = 0;
		return GpuMesh_Node_List(key.c_str(), count, parents, pivots, names)
			&& Valid_Defense_Nodes(building, count, parents, names, hidden) && GpuMesh_Has_Room();
	};
	if (entry->Id != "NARADR" && entry->Id != "GAAIRC" && entry->Id != "NAAIRC"
		&& entry->Id != "GAAIRS" && entry->Id != "NAAIRS"
		&& entry->Id != "GATECH" && entry->Id != "GAFIRE" && entry->Id != "CAARAY") return ready();

	// The body and both sprite blend frames must see the same async load result.
	MAIN_THREAD_ASSERT("Building3D::_Tracked");
	TrackedBuilding & tb = _Tracked[unsigned(building.Fetch_ID())];
	unsigned const pic = GpuMesh_Picture();
	if (tb.OverlayPicture != pic) {
		tb.OverlayPicture = pic;
		// The same checks as Fill_And_Add_Mesh, so the overlay sprite is never hidden for a body that cannot be drawn.
		int node_count = 0;
		int parents[GpuMeshPose::RIG_NODES_MAX] = {};
		float pivots[GpuMeshPose::RIG_NODES_MAX][3] = {};
		char const * names[GpuMeshPose::RIG_NODES_MAX] = {};
		tb.OverlayReady = ready() && GpuMesh_Node_List(key.c_str(), node_count, parents, pivots, names) && GpuMesh_Has_Room();
	}
	return tb.OverlayReady;
}

float Building3D::Built_Share(BuildingClass const & building)
{
	return Build_Up_Share(building);
}

bool Building3D::Origin_Offset(BuildingClass const & building, float & out_ox, float & out_oy)
{
	GpuMeshBuilding::BuildingManifestEntry const * entry = Find_Entry(building);
	if (entry != nullptr) {
		out_ox = entry->OffsetX;
		out_oy = entry->OffsetY;
		return true;
	}
	return false;
}

bool Building3D::Draw_Fogged(BuildingTypeClass const & type, HouseClass const * house, Coord const & position, int /*frame*/, Point2D const & xy, Rect const & clip)
{
	if (!Enabled() || GpuSprite_Ghost_Open() || !GpuMesh_Has_Room()) {
		return false;
	}
	if (type.IsInvisibleInGame || type.IsLaserFence || type.IsWall) {
		return false;
	}
	Ensure_Manifest();
	if (_Entries.empty()) {
		return false;
	}
	GpuMeshBuilding::BuildingManifestEntry const * entry = Find_Entry_Of_Type(type);
	if (entry == nullptr) {
		return false;
	}
	entry = Of_Faction(entry, house);
	if (entry == nullptr) {
		return false;
	}
	bool const winter = (Scen != NULL && Scen->Theater == THEATER_SNOW) || Is_Winter();
	BodyFiles const body = Find_Body(*entry, 0, winter);
	if (!body.IsReady || body.Body == nullptr || body.Body->empty()) {
		return false;
	}
	std::string const & key = Make_Mesh_Key(*body.Body);
	char const * const night_ptr = (body.Night != nullptr && !body.Night->empty()) ? body.Night->c_str() : nullptr;
	if (!GpuMesh_Has_Building(key.c_str(), body.Body->c_str(), night_ptr)) {
		return false;
	}
	int node_count = 0;
	int parents[GpuMeshPose::RIG_NODES_MAX] = {};
	float pivots[GpuMeshPose::RIG_NODES_MAX][3] = {};
	char const * names[GpuMeshPose::RIG_NODES_MAX] = {};
	if (!GpuMesh_Node_List(key.c_str(), node_count, parents, pivots, names) || node_count <= 0) {
		return false;
	}

	GpuMeshPose::Mat34 world[GpuMeshPose::RIG_NODES_MAX];
	GpuMeshBuilding::BuildingPoseInput const pose_in;
	GpuMeshBuilding::Evaluate_Building_Nodes_Base(entry->BaseId, entry->HasKinematics, node_count, parents, pivots, names, pose_in, world);

	GpuMeshInstance inst;
	std::strncpy(inst.Name, key.c_str(), sizeof(inst.Name) - 1);
	std::strncpy(inst.Path, body.Body->c_str(), sizeof(inst.Path) - 1);
	if (night_ptr != nullptr) {
		std::strncpy(inst.NightPath, night_ptr, sizeof(inst.NightPath) - 1);
	}
	inst.IsBuilding = true;
	bool const is_airstrip_105 = (entry->Id == "GAAIRS" || entry->Id == "NAAIRS");
	if (entry->Turn != 0) {
		auto const turn = GpuMeshPose::Mat34::Quarters_Z(entry->Turn);
		for (int i = 0; i < node_count; ++i) world[i] = GpuMeshPose::Multiply(turn, world[i]);
	}
	if (entry->Scale != 1.0f) {
		GpuMeshBuilding::Scale_World_Nodes(world, node_count, entry->Scale);
	}
	inst.Parts = world;
	inst.DrawX = float(xy.X) + entry->OffsetX;
	inst.DrawY = float(xy.Y) + entry->OffsetY;
	Set_Mesh_Clip(inst, clip);
	inst.ZAdjust = -1 - TacticalMap->Z_Lepton_To_Pixel(position.Z);
	if (type.IsBridgeRepairHut || entry->Id == "CABHUT" || entry->Id == "CTBHUT") {
		inst.ZAdjust += Building3D::HUT_ZADJUST;
	}
	if (is_airstrip_105) {
		inst.ZAdjust -= 4;
	}
	inst.SteppedDepthKey = float(0x8000 - int(std::lround(inst.DrawY)) + inst.ZAdjust);
	inst.CastShadow = !is_airstrip_105;

	CellClass const & cell = Map[position];
	int const brightness = cell.Display_Object_Brightness() + type.ExtraLight;
	float const light = std::clamp(float(brightness) / 1000.0f, 0.0f, 2.0f);
	for (float & ch : inst.Light) {
		ch = light;
	}
	LightConvertClass * base_drawer = NULL;
	int base_b = 0, base_tb = 0, base_ab = 0, base_r = 0, base_g = 0, base_bl = 0;
	cell.Pick_Gpu_Base_Drawer(base_drawer, base_b, base_tb, base_ab, base_r, base_g, base_bl);
	if (base_drawer != NULL) {
		bool const ion = base_drawer->UseIonLighting;
		inst.Light[0] *= float(ion ? base_drawer->IonRedTint : base_drawer->NormalRedTint) / 1000.0f;
		inst.Light[1] *= float(ion ? base_drawer->IonGreenTint : base_drawer->NormalGreenTint) / 1000.0f;
		inst.Light[2] *= float(ion ? base_drawer->IonBlueTint : base_drawer->NormalBlueTint) / 1000.0f;
	}
	if (house != NULL && house->Scheme >= 0 && house->Scheme < ColorSchemes.Count() && ColorSchemes[house->Scheme] != NULL) {
		int r = 0, g = 0, b = 0;
		cell.Display_Tint(r, g, b);
		if (LightConvertClass const * const conv = ColorSchemes[house->Scheme]->Converter_For_Tint(r, g, b)) {
			for (int i = 0; i < 16; ++i) {
				for (int c = 0; c < 3; ++c) {
					inst.HouseRamp[i][c] = float(conv->TcLighting.ramp[i][c]) / 255.0f;
				}
			}
		}
	}
	float const night = std::clamp(float(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	float const storm = std::clamp(IonStormClass::Render_Storm_Darkness(), 0.0f, 1.0f);
	inst.NightWindow = GpuMeshBuilding::Night_Window_Weight(night, storm, entry->IsAbandoned, true, Options.BuildingNightLights);
	inst.FixtureScale = entry->IsAbandoned ? 0.0f : 1.0f;
	return GpuMesh_Add_Instance(inst);
}

bool Building3D::Bar_Line(BuildingClass const & building, float left, float right, float & line)
{
	auto const it = _Tracked.find(unsigned(building.Fetch_ID()));
	if (it == _Tracked.end() || it->second.NodeCount == 0) {
		return false;
	}
	TrackedBuilding const & tb = it->second;
	line = GpuMesh_Bar_Line(tb.Key.c_str(), tb.World, left - tb.OffsetX, right - tb.OffsetX);
	if (line > 1.0e8f) {
		return false;
	}
	line += tb.OffsetY + 0.5f * tb.OffsetX;
	return true;
}

bool Building3D::Takes_Over(BuildingClass const & building)
{
	if (!GpuMesh_Has_Room()) {
		return false;
	}
	return Stands_In(building);
}

bool Building3D::Draw(BuildingClass const & building, Point2D const & xy, Rect const & clip)
{
	FrameProf::Scope prof_pose(FrameProf::S_Pose_Building);
	bool const ghost = GpuSprite_Ghost_Open() || GpuMesh_Ghost_Active();
	if (_Capture == nullptr && !Takes_Over(building)) {
		if (!Eligible(building)) {
			return false;
		}
		GpuMeshBuilding::BuildingManifestEntry const * const missing = Find_Entry(building);
		if (!ghost && missing != nullptr && building.IsRubble && !missing->Rubble.empty() && GpuMesh_Has_Room()
			&& !GpuMesh_Settled_Key(Make_Mesh_Key(missing->Rubble).c_str()) && CollapseFX::Is_Falling(building)) {
			return true;		// Its model is still being read: the falling pieces lie there, and no picture comes between.
		}
		if (!ghost && missing != nullptr) {
			MAIN_THREAD_ASSERT("Building3D::_Tracked");
			_Tracked[unsigned(building.Fetch_ID())].SpritePicture = GpuMesh_Picture();
		}
		return false;
	}
	GpuMeshBuilding::BuildingManifestEntry const * entry = Find_Entry(building);
	if (entry == nullptr) {
		return false;
	}

	Cell const cell = building.PositionCell;
	int const brightness = Map[cell].Display_Object_Brightness() + building.Class->ExtraLight;
	if (ghost) {
		bool const winter = In_Winter(building);
		int const stage_idx = GpuMeshBuilding::Health_Stage_Index(float(building.HealthRatio));
		BodyFiles const body = Find_Body(*entry, stage_idx, winter);
		if (body.Body == nullptr || body.Body->empty()) {
			return false;
		}
		GpuMeshBuilding::BuildingPoseInput const pose_in;
		return Fill_And_Add_Mesh(*body.Body, "", *entry, building, xy, clip, brightness, 0.0f, 0.0f, false, pose_in, -1, false, nullptr);
	}
	if (Builds(building)) {
		return Draw_Build_Up(building, *entry, xy, clip, brightness);
	}
	bool const winter = In_Winter(building);
	float const night = std::clamp(float(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	float const storm = std::clamp(IonStormClass::Render_Storm_Darkness(), 0.0f, 1.0f);
	bool const abandoned = entry->IsAbandoned;
	bool const powered = building.Is_Powered_On();
	bool const occupied = Garrison_Visible(building);
	bool const night_lights = Options.BuildingNightLights;
	// Soldiers who hold a house leave its lights as they were.
	float const night_w = GpuMeshBuilding::Night_Window_Weight(night, storm, abandoned, powered, night_lights);
	float const fixture_scale = GpuMeshBuilding::Fixture_Scale(entry->Id, night, powered, night_lights);
	unsigned const pic = GpuMesh_Picture();
	Prune_Tracked(pic);
	unsigned const bid = unsigned(building.Fetch_ID());
	MAIN_THREAD_ASSERT("Building3D::_Tracked");
	TrackedBuilding & tb = _Tracked[bid];
	if (tb.Id != entry->BaseId) {
		tb.Id = entry->BaseId;
	}
	tb.IdSeed = bid;
	tb.Powered = powered;
	tb.Active = (building.BState == BSTATE_ACTIVE);
	tb.Repairing = (tb.Id == "GADEPT") && (
		(building.CurrentMission == MISSION_REPAIR && building.In_Radio_Contact())
		|| building.Anims[BANIM_PRODUCTION] != NULL
		|| building.Anims[BANIM_SPECIAL_ONE] != NULL
		|| building.Anims[BANIM_SPECIAL_TWO] != NULL
		|| tb.Active);
	tb.IsRubble = building.IsRubble;
	tb.NightLevel = night;
	tb.WindowLight = night_w;
	// They bring a lamp of their own, also into a house whose windows are dark.
	tb.Lantern = occupied ? 0.8f * GpuMeshBuilding::Night_Window_Weight(night, storm, false, true, night_lights) : 0.0f;
	tb.SlitCount = 0;
	tb.BuiltInTurbine = false;
	tb.UpgradeMask = 0u;
	tb.FixtureScale = fixture_scale;
	// The model's own places count from the corner it is drawn at.
	Coord const corner = building.Render_Coord();
	tb.BaseX = float(corner.X);
	tb.BaseY = float(corner.Y);
	tb.BaseZ = float(corner.Z);
	tb.Visible = !Map.Is_Shrouded_Apparent(building.Center_Coord()) && (Scen == NULL || !Scen->Special.IsFogOfWar || !building.IsFogged);
	tb.Cloaked = (building.Cloak != UNCLOAKED);
	{
		bool const nod_id = (tb.Id == "NAAIRS");
		tb.HouseRGB[0] = nod_id ? 0.96f : 1.0f;
		tb.HouseRGB[1] = nod_id ? 0.22f : 0.78f;
		tb.HouseRGB[2] = nod_id ? 0.16f : 0.24f;
		if (building.House != NULL && building.House->Scheme >= 0 && building.House->Scheme < ColorSchemes.Count() && ColorSchemes[building.House->Scheme] != NULL) {
			if (LightConvertClass const * const conv = ColorSchemes[building.House->Scheme]->Converter) {
				tb.HouseRGB[0] = float(conv->TcLighting.ramp[12][0]) / 255.0f;
				tb.HouseRGB[1] = float(conv->TcLighting.ramp[12][1]) / 255.0f;
				tb.HouseRGB[2] = float(conv->TcLighting.ramp[12][2]) / 255.0f;
			}
		}
	}

	GpuMeshBuilding::BuildingPoseInput pose_in = Build_Pose_Input(building, *entry, tb, pic);

	if (building.IsRubble) {
		bool const ok = Fill_And_Add_Mesh(entry->Rubble, "", *entry, building, xy, clip, brightness, 0.0f, 0.0f, false, pose_in, -1, false, nullptr);
		if (ok) {
			tb.LastDrawSerial = pic;
			tb.NodeCount = 0;
		}
		return ok;
	}

	int const stage_idx = (_Capture != nullptr && _Capture->Stage >= 0) ? _Capture->Stage : GpuMeshBuilding::Health_Stage_Index(float(building.HealthRatio));
	BodyFiles const body = Find_Body(*entry, stage_idx, winter);
	bool const cast_shadow = (building.Cloak == UNCLOAKED && building.TranslucencyLevel < 8);
	if (tb.Body != *body.Body) {
		bool const snow = tb.BodyStage == body.Stage;
		bool const fades = !tb.Body.empty() && pic - tb.LastDrawSerial <= 1u && (snow || tb.WasStandingIn);
		if (!snow && fades) {
			DebugString("[B3D] damage fade %s -> %s (stage %d -> %d, standin=%d, dur=%.2fs)\n",
				tb.Body.c_str(), body.Body->c_str(), tb.BodyStage, body.Stage, body.IsStandIn ? 1 : 0, DAMAGE_FADE);
		}
		tb.FadeDuration = snow ? WINTER_FADE : DAMAGE_FADE;
		tb.OldBody = fades ? tb.Body : std::string();
		tb.OldNight = tb.BodyNight;
		tb.OldBodyStage = tb.BodyStage;
		tb.FadeSince = RenderInterp::Seen_Seconds();
		tb.Body = *body.Body;
		tb.BodyNight = *body.Night;
	}
	tb.WasStandingIn = body.IsStandIn;
	FilmLook coming;
	if (!tb.OldBody.empty() && _Capture == nullptr && GpuMesh_Remaining_Room() >= (occupied ? 3 : 2)) {
		FilmLook going;
		going.Dither = -float(std::clamp((RenderInterp::Seen_Seconds() - tb.FadeSince) / tb.FadeDuration, 0.02, 1.0));
		int const old_stage = (tb.OldBodyStage >= 0) ? tb.OldBodyStage : body.Stage;
		tb.BodyStage = old_stage;
		if (going.Dither > -1.0f && Fill_And_Add_Mesh(tb.OldBody, tb.OldNight, *entry, building, xy, clip, brightness, night_w, fixture_scale, false, pose_in,
			-1, false, &tb, 0, 1.0f, -1.0f, &going)) {
			coming.Dither = -going.Dither;
		} else {
			tb.OldBody.clear();
		}
	}
	tb.BodyStage = body.Stage;
	// Always pass the night file so the night map loads on initial mesh load even during daytime.
	if (!Fill_And_Add_Mesh(*body.Body, *body.Night, *entry, building, xy, clip, brightness, night_w, fixture_scale, cast_shadow, pose_in, -1, false, &tb,
		0, 1.0f, -1.0f, &coming)) {
		tb.OverlayReady = false;
		return false;
	}
	tb.LastDrawSerial = pic;
	if (tb.Id == "GACNST" && _Capture == nullptr) {
		// The crate its crane fetches. It is read in along with the yard, or the first one would come late.
		bool const ready = GpuMesh_Has_Building(Make_Mesh_Key(YardCrane::CRATE_FILE).c_str(), YardCrane::CRATE_FILE, nullptr);
		if (ready && pose_in.Crane >= 0.0f && YardCrane::At(pose_in.Crane).CrateShown && GpuMesh_Has_Room()) {
			Fill_And_Add_Mesh(YardCrane::CRATE_FILE, "", *entry, building, xy, clip, brightness, night_w, fixture_scale, cast_shadow, pose_in, -1, false);
		}
	}
	if (tb.Id == "NASAM" && tb.NodeCount >= 3) {
		tb.WeaponPicture = pic;
	}

	// What the soldiers have put up around a held house stands over its unchanged body.
	if (occupied && tb.Visible) {
		std::string guard_file;
		if (Guard_Mesh_Ready(building, *entry, stage_idx, winter, &guard_file)) {
			int filled = entry->GuardSlots;
			if (!Viewdiag_Garrison_Show()) {
				int const occ = building.Cargo.How_Many();
				int const cap = std::max(building.Max_Occupants(), 1);
				filled = std::clamp(int(std::ceil(float(occ) * float(entry->GuardSlots) / float(cap))), 1, entry->GuardSlots);
			}
			Fill_And_Add_Mesh(guard_file, "", *entry, building, xy, clip, brightness, 0.0f, 1.0f, cast_shadow, pose_in, filled, true,
				nullptr, 0, 1.0f, -1.0f, nullptr, -1, &tb);
		}
	}

	if (tb.Id == "GACTWR" || tb.Id == "NASAM") {
		auto const * weapon = Find_Entry_By_Name(Weapon_Assembly(building, tb.Id));
		if (weapon && tb.WeaponSpritePicture != pic && (_Capture != nullptr || (tb.Visible && tb.WeaponPicture != pic))) {
			BodyFiles const files = Find_Body(*weapon, stage_idx, winter);
			int lift = 0;
			float opacity = 1.0f;
			if (auto const * anim = building.Anims[BANIM_TURRET]) {
				StructFX::Upgrade_Pose(*anim, building, lift, opacity);
				UpgradeSell::Mark(*anim, building, lift, opacity);
			}
			if (opacity > 0.0f && Fill_And_Add_Mesh(*files.Body, *files.Night, *weapon, building, xy, clip, brightness,
				night_w, fixture_scale, cast_shadow, pose_in, -1, false, nullptr, lift, opacity)) tb.WeaponPicture = pic;
		}
		return true;
	}

	// GAPOWR_B is modeled at ActiveAnimTwo (25.8801, 7.3539); GAPLUG_D/E/F/G are modeled at BANIM_UPGRADE_ONE (20.2233, -33.3754).
	auto add_plug = [&](GpuMeshBuilding::BuildingManifestEntry const * plug, Point2D const & at, AnimClass const * anim = nullptr) {
		if (plug == nullptr) return false;
		std::string const & file = *Find_Body(*plug, stage_idx, winter, false).Body;
		int lift = 0;
		float opacity = 1.0f;
		if (anim) {
			StructFX::Upgrade_Pose(*anim, building, lift, opacity);
			UpgradeSell::Mark(*anim, building, lift, opacity);
		}
		float lights[GpuMeshFormat::LIGHTS_MAX];
		Light_Upgrade(building, *plug, tb, lights);
		return opacity > 0.0f && Fill_And_Add_Mesh(file, "", *plug, building, at, clip, brightness, night_w, fixture_scale, false, pose_in, -1, false, nullptr, lift, opacity,
			-1.0f, nullptr, -1, nullptr, lights);
	};
	Point2D const act2_loc = building.Class->AnimData[BANIM_ACTIVE_TWO].Location;
	Point2D const upg0_loc = building.Class->AnimData[BANIM_UPGRADE_ONE].Location;
	if (tb.Id == "GAPOWR") {
		int tdx = 0, tdy = 0;
		GpuMeshBuilding::Gapowr_Turbine_Offset(act2_loc.X, act2_loc.Y, tdx, tdy);
		tb.BuiltInTurbine = add_plug(Find_Entry_By_Name("GAPOWR_B"), xy + Point2D(tdx, tdy));
	}
	for (int i = 0; i < building.UpgradeLevel && i < BUILDING_UPGRADE_MAX; ++i) {
		Point2D const slot_loc = building.Class->AnimData[BANIM_UPGRADE_ONE + i].Location;
		int pdx = 0, pdy = 0;
		GpuMeshBuilding::Upgrade_Plug_Offset(tb.Id, i, slot_loc.X, slot_loc.Y, upg0_loc.X, upg0_loc.Y, act2_loc.X, act2_loc.Y, pdx, pdy);
		if (add_plug(Find_Upgrade_Entry(building.Upgrades[i]), xy + Point2D(pdx, pdy), building.Anims[BANIM_UPGRADE_ONE + i])) {
			tb.UpgradeMask |= 1u << i;
		}
	}

	return true;
}

bool Building3D::Is_Radar_Dish(AnimClass const & anim)
{
	if (anim.Class == nullptr) return false;
	auto dish = [](char const * name) {
		return name != nullptr && (stricmp(name, "NARADR_A") == 0 || stricmp(name, "NARADR_AD") == 0);
	};
	return dish(anim.Class->IniName) || dish(anim.Class->Graphic_Name());
}


void Building3D::Note_Turret_Sprite(AnimClass const & anim)
{
	auto const * owner = anim.Building_Owner();
	if (!owner || owner->Anims[BANIM_TURRET] != &anim || !Eligible(*owner)) return;
	auto const * entry = Find_Entry(*owner);
	if (!entry) return;
	std::string const & id = entry->BaseId;
	if (id == "GACTWR" || id == "NASAM") {
		MAIN_THREAD_ASSERT("Building3D::_Tracked");
		_Tracked[unsigned(owner->Fetch_ID())].WeaponSpritePicture = GpuMesh_Picture();
	}
}


bool Building3D::Shows_Sign(AnimClass const & anim, BuildingClass const & owner)
{
	auto const it = _Tracked.find(unsigned(owner.Fetch_ID()));
	// An animation can be drawn ahead of its building, so the previous picture's wall still counts.
	if (anim.Class == NULL || it == _Tracked.end() || GpuMesh_Picture() - it->second.SignPicture > 1u) {
		return false;
	}
	for (int i = 0; i < GpuMeshInstance::SIGNS_MAX; ++i) {
		if (owner.Anims[SIGN_SLOTS[i]] == &anim) {
			return it->second.SignTypes[i] == anim.Class && Stands_In(owner);
		}
	}
	return false;
}


bool Building3D::Hides_Building_Anim(AnimClass const & anim, BuildingClass const & owner)
{
	if (owner.IsRubble || !Eligible(owner)) return false;
	GpuMeshBuilding::BuildingManifestEntry const * entry = Find_Entry(owner);
	if (!entry) return false;
	if (Shows_Sign(anim, owner)) return true;
	if (anim.Class != NULL && entry->Replaces(Stem_Of(anim.Class->IniName))) return Stands_In(owner);
	std::string const & base_id = entry->BaseId;
	if (char const * part = anim.Class != NULL ? GpuMeshRigs::Part_Of_Layer(base_id, Stem_Of(anim.Class->IniName)) : nullptr) {
		return Has_Standing_Part(owner, *entry, part);
	}
	if (base_id == "GACTWR" || base_id == "NASAM") {
		if (owner.Anims[BANIM_TURRET] != &anim) return false;
		auto const it = _Tracked.find(unsigned(owner.Fetch_ID()));
		return it != _Tracked.end() && it->second.WeaponPicture == GpuMesh_Picture();
	}
	if (!Is_Modeled_Anim_Building(base_id) || !Stands_In(owner)) {
		return false;
	}
	if (anim.Class != NULL && (Is_Excluded_Anim_Name(anim.Class->IniName) || Is_Excluded_Anim_Name(anim.Class->Graphic_Name()))) {
		return false;
	}
	auto const tracked = _Tracked.find(unsigned(owner.Fetch_ID()));
	// Anims can sort ahead of their building, so the previous picture's draw still counts.
	bool const drew = tracked != _Tracked.end() && ((tracked->second.Anim.Initialized
		&& GpuMesh_Picture() - tracked->second.LastDrawSerial <= 1u) || GpuMesh_Picture() - tracked->second.BuildUpPicture <= 1u);
	for (int i = 0; i < BUILDING_UPGRADE_MAX; ++i) {
		if (owner.Anims[BANIM_UPGRADE_ONE + i] == &anim) {
			return drew && (tracked->second.UpgradeMask & (1u << i)) != 0u;
		}
	}
	if (entry->Id == "GAPOWR" && owner.Anims[BANIM_ACTIVE_TWO] == &anim) {
		return drew && tracked->second.BuiltInTurbine;
	}
	if ((base_id == "GACNST" || entry->Id == "NAREFN" || entry->Id == "GAREFN")
		&& (owner.Anims[BANIM_PRODUCTION] == &anim || owner.Anims[BANIM_PRE_PRODUCTION] == &anim)) {
		return true;
	}
	if (entry->Id == "NARADR" && Is_Radar_Dish(anim)) {
		return drew || GpuMesh_Has_Room();
	}
	if (entry->Id == "GAAIRC" || entry->Id == "NAAIRC") {
		return owner.Anims[BANIM_ACTIVE_ONE] == &anim || owner.Anims[BANIM_ACTIVE_TWO] == &anim;
	}
	if (entry->Id == "GAAIRS" || entry->Id == "NAAIRS") {
		return owner.Anims[BANIM_ACTIVE_ONE] == &anim || owner.Anims[BANIM_ACTIVE_TWO] == &anim;
	}
	static int const ACTIVE_SLOTS[] = { BANIM_ACTIVE_ONE, BANIM_ACTIVE_TWO, BANIM_ACTIVE_THREE, BANIM_ACTIVE_FOUR };
	for (int const slot : ACTIVE_SLOTS) {
		if (owner.Anims[slot] == &anim) {
			return true;
		}
	}
	if (base_id == "GAFIRE" && (owner.Anims[BANIM_SPECIAL_ONE] == &anim || owner.Anims[BANIM_SPECIAL_TWO] == &anim
		|| owner.Anims[BANIM_SPECIAL_THREE] == &anim || owner.Anims[BANIM_PRODUCTION] == &anim)) {
		return true;
	}
	if (base_id == "GADEPT") {
		static int const DEPOT_SLOTS[] = { BANIM_PRODUCTION, BANIM_SPECIAL_ONE, BANIM_SPECIAL_TWO, BANIM_SPECIAL_THREE };
		for (int const slot : DEPOT_SLOTS) {
			if (owner.Anims[slot] == &anim) {
				return true;
			}
		}
	}
	return false;
}

bool Building3D::Hides_Bib(BuildingClass const & building)
{
	if (!Stands_In(building) || building.IsRubble) {
		return false;
	}
	GpuMeshBuilding::BuildingManifestEntry const * entry = Find_Entry(building);
	return entry != nullptr && entry->HidesBib;
}

bool Building3D::Hides_Door(BuildingClass const & building)
{
	if (!Stands_In(building) || building.IsRubble) {
		return false;
	}
	GpuMeshBuilding::BuildingManifestEntry const * entry = Find_Entry(building);
	if (entry == nullptr) {
		return false;
	}
	std::string fallback_id;
	std::string const & base_id = !entry->BaseId.empty() ? entry->BaseId : (fallback_id = GpuMeshBuilding::Base_Building_Id(entry->Id));
	if (base_id == "MWAR") return Has_Standing_Part(building, *entry, "door");
	return base_id == "GAWEAP" || base_id == "NAWEAP" || base_id == "GAOLLW";
}

bool Building3D::Hides_Voxel_Turret(BuildingClass const & building)
{
	if (!Stands_In(building) || building.IsRubble) {
		return false;
	}
	GpuMeshBuilding::BuildingManifestEntry const * entry = Find_Entry(building);
	if (!entry) return false;
	std::string const & base_id = entry->BaseId;
	if (base_id == "GACTWR" || base_id == "NASAM") {
		auto const it = _Tracked.find(unsigned(building.Fetch_ID()));
		return it != _Tracked.end() && it->second.WeaponPicture == GpuMesh_Picture();
	}
	if (base_id == "NALASR") {
		// Its gun belongs to the body: the pictures' is left out where that was drawn.
		auto const it = _Tracked.find(unsigned(building.Fetch_ID()));
		return it != _Tracked.end() && (it->second.LastDrawSerial == GpuMesh_Picture() || it->second.BuildUpPicture == GpuMesh_Picture());
	}
	return base_id == "NAPULS";
}

bool Building3D::Has_Stairs(BuildingClass const & building)
{
	GpuMeshBuilding::BuildingManifestEntry const * const entry = Find_Entry(building);
	if (entry == nullptr || entry->Id != "NAHAND" || building.IsRubble || !Stands_In(building) || Builds(building)) {
		return false;
	}
	BodyFiles const body = Find_Body(*entry, GpuMeshBuilding::Health_Stage_Index(float(building.HealthRatio)), In_Winter(building));
	float low[3], high[3];
	return body.IsReady && GpuMesh_Bounds(Make_Mesh_Key(*body.Body).c_str(), low, high) && low[2] < -5.0f;
}

bool Building3D::Has_Part(BuildingClass const & building, char const * name)
{
	if (building.IsRubble || !Stands_In(building)) return false;
	auto const it = _Tracked.find(unsigned(building.Fetch_ID()));
	return it != _Tracked.end() && it->second.Find_Node(name) >= 0 && GpuMesh_Picture() - it->second.LastDrawSerial <= 1u;
}

void Building3D::Note_Barracks_Exit(BuildingClass const & barracks, TechnoClass const & soldier)
{
	if (soldier.RTTI != RTTI_INFANTRY || barracks.Class == nullptr || !barracks.Class->IsGDIBarracks) return;
	GpuMeshBuilding::BuildingManifestEntry const * const entry = Find_Entry(barracks);
	if (entry == nullptr || (!Building3D::Has_Part(barracks, "door_l") && !Has_Standing_Part(barracks, *entry, "door_l"))) return;
	float x = 0.0f, y = 0.0f, appears_x = 0.0f, appears_y = 0.0f;
	Barracks_In_Model(barracks, *entry, soldier.Center_Coord(), x, y);
	GpuMeshBuilding::GdiBarracksExit::Appears_In_Model(entry->OffsetX, entry->OffsetY, appears_x, appears_y);
	if (std::fabs(x - appears_x) > 4.0f || std::fabs(y - appears_y) > 4.0f) return;
	double const now = RenderInterp::Game_Seconds();
	std::erase_if(_BarracksLeavers, [&soldier, now](BarracksLeaver const & l) {
		return l.Soldier == soldier.Fetch_ID() || now < l.Since || now - l.Since >= BARRACKS_WALKS_S + BARRACKS_LATE_S;
	});
	_BarracksLeavers.push_back({ soldier.Fetch_ID(), barracks.Fetch_ID(), now });
}

bool Building3D::Barracks_Exit_Leaves(InfantryClass const & soldier, HandStairs::Shift & shift, float & appears)
{
	shift = HandStairs::Shift{};
	appears = 0.0f;
	auto const it = std::find_if(_BarracksLeavers.begin(), _BarracksLeavers.end(), [&soldier](BarracksLeaver const & l) { return l.Soldier == soldier.Fetch_ID(); });
	if (it == _BarracksLeavers.end()) return false;

	BuildingClass const * const barracks = Find_Barracks(it->Barracks);
	if (!Barracks_Still_Leaves(*it, &soldier) || barracks == nullptr) {
		_BarracksLeavers.erase(it);
		return false;
	}
	GpuMeshBuilding::BuildingManifestEntry const * const entry = Find_Entry(*barracks);
	if (entry == nullptr || (!Building3D::Has_Part(*barracks, "door_l") && !Has_Standing_Part(*barracks, *entry, "door_l"))) return false;

	double const past = RenderInterp::Game_Seconds() - it->Since;
	Coord at = soldier.Center_Coord();
	RenderInterp::Lerp(&soldier, at);
	float x = 0.0f, y = 0.0f, appears_x = 0.0f, appears_y = 0.0f;
	Barracks_In_Model(*barracks, *entry, at, x, y);
	GpuMeshBuilding::GdiBarracksExit::Appears_In_Model(entry->OffsetX, entry->OffsetY, appears_x, appears_y);
	auto const place = GpuMeshBuilding::GdiBarracksExit::Comes_Out(x, y, appears_y, entry->Scale, float((past - BARRACKS_WALKS_S) / BARRACKS_LATE_S));
	shift.X = GpuMeshPose::INV_SQRT2 * (place.X + place.Y);
	shift.Y = 0.5f * GpuMeshPose::INV_SQRT2 * (place.X - place.Y) - GpuMeshRigs::UPRIGHT * place.Up;
	shift.ZAdjust = -int(std::lround(place.Up / GpuMeshRigs::UPRIGHT));
	shift.Turn = place.Turn;
	if (past < BARRACKS_APPEARS_S) appears = std::max(float(past / BARRACKS_APPEARS_S), 0.02f);
	return true;
}

bool Building3D::Draw_Tech_Flag(BuildingClass const & building, Point2D const & foot, Rect const & clip, int scheme, bool on_body)
{
	if (!Eligible(building) || building.IsRubble) {
		return false;
	}
	if (Stands_In(building)) {
		auto const it = _Tracked.find(unsigned(building.Fetch_ID()));
		if (it != _Tracked.end() && it->second.Nodes.Cloth >= 0 && GpuMesh_Picture() - it->second.LastDrawSerial <= 1u) {
			return true;
		}
	} else if (on_body) {
		return false;
	}
	GpuMeshBuilding::BuildingManifestEntry const * const flag = Find_Entry_By_Name("TECHFLAG");
	if (flag == nullptr || GpuSprite_Ghost_Open() || !GpuMesh_Has_Room()) {
		return false;
	}
	bool used_winter = false;
	std::string const & body = flag->Pick_Body(GpuMeshBuilding::Health_Stage_Index(float(building.HealthRatio)), Is_Winter(), used_winter);
	int const brightness = Map[building.PositionCell].Display_Object_Brightness();
	bool const cast_shadow = building.Cloak == UNCLOAKED && building.TranslucencyLevel < 8;
	return Fill_And_Add_Mesh(body, "", *flag, building, foot, clip, brightness, 0.0f, 0.0f, cast_shadow, GpuMeshBuilding::BuildingPoseInput(),
		-1, false, nullptr, 0, 1.0f, -1.0f, nullptr, scheme);
}

bool Building3D::Aircraft_Elevator_Drop(AircraftClass const & air, float & out_drop_mesh)
{
	out_drop_mesh = 0.0f;
	if (!Enabled() || air.HeightAGL != 0 || air.Class == NULL || !air.Class->IsHTOL) {
		return false;
	}
	TechnoClass const * contact = air.Contact_With_Whom();
	if (contact == NULL || contact->RTTI != RTTI_BUILDING) {
		return false;
	}
	BuildingClass const * strip = static_cast<BuildingClass const *>(contact);
	if (!strip->Class || !strip->Class->IsAirstrip || !strip->Is_Multi_Dock()) {
		return false;
	}
	auto const it = _Tracked.find(unsigned(strip->Fetch_ID()));
	if (it == _Tracked.end() || it->second.Id != "NAAIRS") {
		return false;
	}
	int const slot = strip->Find_Dock_Slot(&air);
	if (slot < 0 || slot >= 4) {
		return false;
	}
	float const lift = GpuMeshBuilding::Smoothstep(0.0f, 1.0f, std::clamp(it->second.BayLift[slot], 0.0f, 1.0f));
	if (lift >= 0.999f) {
		return false;
	}
	out_drop_mesh = GpuMeshBuilding::NAAIRS_BAY_DROP * (1.0f - lift);
	return true;
}

bool Building3D::Pad_Under(AircraftClass const & air, Coord const & at, float & out_x, float & out_y, float & out_deck, float & out_share)
{
	// The height as it is drawn, between two ticks as well.
	float const height = std::max(float(air.HeightAGL + at.Z - air.Center_Coord().Z), 0.0f);
	if (!Enabled() || air.Class == NULL || air.Class->IsHTOL || !Map.In_Radar(at.As_Cell()) || GpuMeshBuilding::Landing_Pad_Share(height, 0.0f) <= 0.0f) {
		return false;
	}
	BuildingClass const * const pad = Map[at.As_Cell()].Cell_Building();
	if (pad == NULL || pad->Class == NULL || !pad->Class->IsHelipad || pad->IsRubble || !Stands_In(*pad)) {
		return false;
	}
	auto const * const entry = Find_Entry(*pad);
	if (entry == nullptr) {
		return false;
	}
	// The nearest landing place, for one that takes off has let go of its own.
	int slot = 0;
	double nearest = 1.0e18;
	Coord dock;
	for (int i = 0; i < pad->Dock_Capacity(); ++i) {
		Coord const place = pad->Docking_Coord_For_Slot(i);
		double const away = std::hypot(double(place.X - at.X), double(place.Y - at.Y));
		if (away < nearest) {
			nearest = away;
			slot = i;
			dock = place;
		}
	}
	out_share = GpuMeshBuilding::Landing_Pad_Share(height, float(nearest));
	auto const * const place = GpuMeshBuilding::Find_Landing_Pad(entry->BaseId, Pad_Of_Slot(*pad, slot));
	if (place == nullptr || out_share <= 0.0f) {
		return false;
	}
	Coord const corner = pad->Render_Coord();
	GpuMeshBuilding::Landing_Pad_Shift(*place, entry->OffsetX, entry->OffsetY, float(dock.X - corner.X), float(dock.Y - corner.Y), out_x, out_y);
	out_deck = place->Deck;
	return true;
}

namespace {

void Request(GpuMeshBuilding::BuildingManifestEntry const * entry, int stage, bool winter, bool rubble = false)
{
	if (!entry) return;
	if (rubble) {
		if (!entry->Rubble.empty()) GpuMesh_Has_Building(Make_Mesh_Key(entry->Rubble).c_str(), entry->Rubble.c_str());
		return;
	}
	bool used_winter = false;
	auto const & body = entry->Pick_Body(stage, winter, used_winter);
	auto const & night = entry->Pick_Night(stage, used_winter);
	if (!body.empty()) GpuMesh_Has_Building(Make_Mesh_Key(body).c_str(), body.c_str(), night.c_str());
}


// What a house has under way goes up as soon as it is placed.
void Request_Under_Way(FactoryClass const * factory, bool winter)
{
	TechnoClass const * const made = factory != nullptr ? factory->Get_Object() : nullptr;
	if (made != nullptr && made->RTTI == RTTI_BUILDING) {
		Request(Find_Entry(*static_cast<BuildingClass const *>(made)), 0, winter);
	}
}


// What may be drawn next wherever the view is.
void Preload_Standing(bool scenario, bool winter)
{
	Ensure_Manifest();
	auto const request = [winter](GpuMeshBuilding::BuildingManifestEntry const * entry, int stage) { Request(entry, stage, winter); };
	for (char const * id : { "GAREFN", "GASILO", "CASILOG", "NAREFN", "TECHFLAG" }) request(Find_Entry_By_Name(id), 0);
	if (scenario) {
		_SeenHealth.clear();
		for (char const * id : { "GAPOWR", "GAPOWR_B", "GAPILE", "GAWEAP", "GACTWR",
				"GAGATE_A", "GAGATE_B", "NAPOWR", "NAHAND", "NAWEAP", "NASAM", "NAGATE_A", "NAGATE_B" }) {
			request(Find_Entry_By_Name(id), 0);
		}
		for (int i = 0; i < Houses.Count(); ++i) {
			if (Houses[i] != nullptr && Houses[i]->Class != nullptr && !Houses[i]->Class->IsMultiplayPassive) {
				request(Of_Faction(Find_Entry_By_Name("GACNST"), Houses[i]), 0);
			}
		}
	}
	// Walls are overlays (cell.cpp) and have no entry of their own.
	for (char const * wall : { "GAWALL_D0", "NAWALL_D0", "GASAND_D0" }) {
		std::string const file = std::string(wall) + (winter ? "_W.TSM" : ".TSM");
		GpuMesh_Has_Building(Make_Mesh_Key(file).c_str(), file.c_str(), nullptr);
	}
	// Damaged walls go first into the bounded speculative share.
	if (scenario ? GpuMesh_Has_Large_Budget() : GpuMeshAsking::Has_Spare()) {
		GpuMeshAsking const spare(scenario ? GpuMeshAsking::PRELOAD_SPARE : GpuMeshAsking::SPARE);
		for (char const * wall : { "GAWALL_D1", "NAWALL_D1" }) {
			std::string const file = std::string(wall) + (winter ? "_W.TSM" : ".TSM");
			GpuMesh_Has_Building(Make_Mesh_Key(file).c_str(), file.c_str(), nullptr);
		}
	}
	for (int i = 0; !scenario && i < Houses.Count(); ++i) {
		if (HouseClass const * const house = Houses[i]) {
			Request_Under_Way(house->BuildingFactory, winter);
			Request_Under_Way(house->DefenseFactory, winter);
		}
	}
	// What a vehicle can unfold into is loaded before the order comes.
	std::set<std::tuple<UnitTypeClass const *, HouseClass const *, HousesType>> seen;
	for (int i = 0; i < Units.Count(); ++i) {
		UnitClass const * const unit = Units[i];
		if (unit == nullptr || !unit->IsActive || unit->Class == nullptr || unit->Class->DeploysInto == nullptr
			|| !seen.insert({ unit->Class, unit->House, unit->ActLike }).second) {
			continue;
		}
		if (auto const * const entry = Of_Faction(Find_Entry_Of_Type(*unit->Class->DeploysInto), unit->House, unit->ActLike)) {
			Film_Ready(ProductionFaction::Nod_Look(unit->ActLike, unit->House), *entry);
		}
	}
	if (scenario) {
		std::unordered_set<MissionPreload::TypeSideKey, MissionPreload::TypeSideHash> action_teams;
		for (int i = 0; i < Actions.Count(); ++i) {
			if (Actions[i] != nullptr && Actions[i]->Team != nullptr) {
				MissionPreload::Mark_Seen(action_teams, Actions[i]->Team);
			}
		}
		std::unordered_set<MissionPreload::TypeSideKey, MissionPreload::TypeSideHash> dep_seen;
		for (int i = 0; i < TeamTypes.Count(); ++i) {
			TeamTypeClass const * const tt = TeamTypes[i];
			if (tt == nullptr || tt->TaskForce == nullptr) continue;
			if (!MissionPreload::Should_Preload_Team(tt->Scope == SCOPE_LOCAL, action_teams.count({ reinterpret_cast<std::uint64_t>(tt), false }) != 0)) continue;
			TaskForceClass const & tf = *tt->TaskForce;
			for (int m = 0; m < tf.ClassCount && m < MAX_TEAM_CLASSCOUNT; ++m) {
				TechnoTypeClass const * const tech = tf.Members[m].Class;
				if (tech == nullptr || tech->RTTI != RTTI_UNITTYPE) continue;
				auto const * const utype = static_cast<UnitTypeClass const *>(tech);
				if (utype->DeploysInto == nullptr) continue;
				bool const is_nod = tt->House != nullptr && Is_Nod_House(tt->House);
				if (!MissionPreload::Mark_Seen(dep_seen, utype->DeploysInto, is_nod)) continue;
				if (auto const * const entry = Of_Faction(Find_Entry_Of_Type(*utype->DeploysInto), tt->House)) {
					Request(entry, 0, winter);
					if (tt->House != nullptr) {
						Film_Ready(is_nod, *entry);
					}
				}
			}
		}
	}
}


// The buildings of the map from one number up to another.
// scenario_pass: 0 = runtime single/slice, 1 = scenario near/starting-view only, 2 = scenario far off-screen only, 3 = all scenario buildings.
void Preload_Buildings(int from, int to, bool scenario, bool winter, bool stream_ahead_damage = false, bool far_damaged_check = false, int scenario_pass = 3)
{
	auto const request = [winter](GpuMeshBuilding::BuildingManifestEntry const * entry, int stage, bool rubble = false) {
		Request(entry, stage, winter, rubble);
	};
	auto const want_body_wreck = [winter](GpuMeshBuilding::BuildingManifestEntry const * entry, int stage) {
		if (!entry) return;
		bool used_winter = false;
		auto const & body = entry->Pick_Body(stage, winter, used_winter);
		if (!body.empty()) {
			GpuMesh_Want_Wreck(Make_Mesh_Key(body).c_str(), false);
		}
	};
	bool const large_budget = scenario && GpuMesh_Has_Large_Budget();
	bool const have_view = TacticalMap != NULL && TacticalRect.Width > 0 && TacticalRect.Height > 0;
	StreamSched::ViewRect unzoomed_view{};
	if (have_view) {
		Rect const & scr = Tactical_Screen_Rect();
		unzoomed_view = StreamSched::Compute_Unzoomed_1x_Rect(
			int(TacticalMap->TacPixelX), int(TacticalMap->TacPixelY),
			TacticalRect.Width, TacticalRect.Height,
			scr.Width > 0 ? scr.Width : TacticalRect.Width,
			scr.Height > 0 ? scr.Height : TacticalRect.Height);
	}
	std::vector<ModelAhead::Spot> order;
	if (scenario && to > from) {
		order.reserve(size_t(to - from));
		for (int i = from; i < to; ++i) {
			BuildingClass const * b = Buildings[i];
			if (!b || !b->IsActive || !b->Class) continue;
			float away = 0.0f;
			if (have_view) {
				Point2D const abs_pt = TacticalMap->Coord_To_Pixel_Absolute(b->PositionCoord);
				away = StreamSched::Screens_Away(abs_pt.X, abs_pt.Y, unzoomed_view);
			}
			bool const is_far = have_view && (away > ModelAhead::REACH);
			if (scenario_pass == 1 && is_far) continue;
			if (scenario_pass == 2 && !is_far) continue;
			order.push_back({ i, b->Fetch_ID(), away, float(b->HealthRatio) < 1.0f });
		}
		std::sort(order.begin(), order.end(), [](ModelAhead::Spot const & a, ModelAhead::Spot const & b) {
			int const ta = ModelAhead::Spot_Tier(a);
			int const tb = ModelAhead::Spot_Tier(b);
			if (ta != tb) return ta < tb;
			return a.Away != b.Away ? a.Away < b.Away : a.Index < b.Index;
		});
	}
	std::unordered_set<MissionPreload::TypeSideKey, MissionPreload::TypeSideHash> rubble_queued;
	size_t const count = scenario ? order.size() : size_t(std::max(0, to - from));
	for (size_t step = 0; step < count; ++step) {
		int const i = scenario ? order[step].Index : (from + int(step));
		BuildingClass const * b = Buildings[i];
		if (!b || !b->IsActive || !b->Class || (!scenario && (b->IsInLimbo || !Eligible(*b)))) {
			continue;
		}
		float const health = float(b->HealthRatio);
		auto [seen_it, first_seen] = _SeenHealth.emplace(unsigned(b->Fetch_ID()), health);
		bool const is_hit = !scenario && !first_seen && health < seen_it->second;
		seen_it->second = health;

		if (far_damaged_check && !is_hit && !GpuMeshAsking::Has_Spare()) {
			continue;
		}
		// A far building that just took damage enters combat: pull its current/next stage and wreck under AHEAD.
		bool const far_combat = far_damaged_check && is_hit;
		std::optional<GpuMeshAsking> combat_ask;
		if (far_combat) {
			combat_ask.emplace(GpuMeshAsking::AHEAD);
		}

		if (!scenario && b->Class->ToBuild == RTTI_BUILDINGTYPE) Request_Under_Way(b->Factory, winter);
		int const stage_idx = GpuMeshBuilding::Health_Stage_Index(health);
		// FoundryArt::Select loads sprite sheets, so queue both refinery looks during setup.
		if (scenario && b->Class->IsRefinery && !stricmp(b->Class->IniName, "PROC")) {
			request(Find_Entry_By_Name("GAREFN"), stage_idx, b->IsRubble);
		}
		auto const * entry = Find_Entry(*b, scenario);
		request(entry, stage_idx, b->IsRubble);
		if (!entry || b->IsRubble) continue;
		if (scenario && large_budget && (health < 1.0f || b->Class->LeaveRubble)) {
			GpuMeshAsking const spare(GpuMeshAsking::PRELOAD_SPARE);
			if (health < 1.0f && stage_idx + 1 < GpuMeshBuilding::HEALTH_STAGES) {
				request(entry, stage_idx + 1, false);
			}
			if (!entry->Rubble.empty() && MissionPreload::Mark_Seen(rubble_queued, entry)) {
				request(entry, stage_idx, true);
			}
		} else if (!scenario && stream_ahead_damage) {
			bool const has_spare = GpuMeshAsking::Has_Spare();
			if (MissionPreload::Should_Stream_Next_Stage(true, has_spare, stage_idx, GpuMeshBuilding::HEALTH_STAGES)) {
				GpuMeshAsking const spare(GpuMeshAsking::SPARE);
				request(entry, stage_idx + 1, false);
			}
			if (MissionPreload::Should_Stream_Rubble(true, has_spare, !entry->Rubble.empty(), b->Class->LeaveRubble, stage_idx, GpuMeshBuilding::HEALTH_STAGES)) {
				GpuMeshAsking const spare(GpuMeshAsking::SPARE);
				request(entry, stage_idx, true);
			}
		}
		if (b->Class->UndeploysInto != nullptr) Film_Ready(ProductionFaction::Nod_Look(b->ActLike, b->House), *entry);
		// One that is being shot at: what the next hits will turn it into and its wreck are loaded before they fall.
		int const next_idx = is_hit ? std::min(stage_idx + 1, GpuMeshBuilding::HEALTH_STAGES - 1) : stage_idx;
		if (is_hit) {
			request(entry, next_idx, next_idx == stage_idx);
			want_body_wreck(entry, stage_idx);
		} else if (!scenario && stream_ahead_damage && health < 1.0f && GpuMeshAsking::Has_Spare()) {
			want_body_wreck(entry, stage_idx);
		}
		if (b->Class->CanBeOccupied && entry->GuardSlots > 0 && b->BState != BSTATE_CONSTRUCTION) {
			bool const held = (b->Cargo.How_Many() > 0) || Viewdiag_Garrison_Show();
			if (held) {
				HouseClass const * const ghouse = (Viewdiag_Garrison_Show() && !Viewdiag_Garrison_Owner() && PlayerPtr != NULL) ? PlayerPtr : b->House;
				for (int const stage : { stage_idx, next_idx }) {
					std::string const & guard_file = entry->Pick_Guard(stage, winter, Is_Nod_House(ghouse));
					if (!guard_file.empty()) {
						GpuMesh_Has_Building(Make_Mesh_Key(guard_file).c_str(), guard_file.c_str(), nullptr);
					}
				}
			}
		}
		if (entry->Id == "GAPOWR") {
			if (auto const * turbine = Find_Entry_By_Name("GAPOWR_B")) {
				bool uw = false;
				std::string const & file = turbine->Pick_Body(stage_idx, winter, uw);
				if (!file.empty()) GpuMesh_Has_Building(Make_Mesh_Key(file).c_str(), file.c_str(), nullptr);
			}
		}
		std::string const base_id = GpuMeshBuilding::Base_Building_Id(entry->Id);
		if (base_id == "GACTWR" || base_id == "NASAM") {
			request(Find_Entry_By_Name(Weapon_Assembly(*b, base_id)), stage_idx);
			continue;
		}
		for (int u = 0; u < b->UpgradeLevel && u < BUILDING_UPGRADE_MAX; ++u) {
			GpuMeshBuilding::BuildingManifestEntry const * upg = Find_Upgrade_Entry(b->Upgrades[u]);
			if (upg == nullptr) {
				continue;
			}
			bool uw = false;
			std::string const & ufile = upg->Pick_Body(stage_idx, winter, uw);
			if (!ufile.empty()) {
				GpuMesh_Has_Building(Make_Mesh_Key(ufile).c_str(), ufile.c_str(), nullptr);
			}
		}
	}
}


using WallClock = std::chrono::steady_clock;

/*
 * The buildings of the map, nearest first (modelahead.h): those within two screens of the view are kept loaded, then far standing bodies
 * and finally speculative damage stages/rubble of undamaged near buildings as long as there is room to spare.
 */
void Look_Ahead(bool winter)
{
	static ModelAhead::Round round;
	static bool hurry = false;
	static uint64_t last_epoch = 0u;
	if (TacticalMap == NULL || TacticalRect.Width <= 0 || TacticalRect.Height <= 0) {
		return;
	}
	double const now = std::chrono::duration<double>(WallClock::now().time_since_epoch()).count();
	StreamSched::Scheduler & sched = StreamSched::Global();
	StreamSched::CameraSnapshot cam = sched.Camera();
	if (!cam.Unzoomed1xView.Valid()) {
		Rect const & scr = Tactical_Screen_Rect();
		cam.Unzoomed1xView = StreamSched::Compute_Unzoomed_1x_Rect(
			int(TacticalMap->TacPixelX), int(TacticalMap->TacPixelY),
			TacticalRect.Width, TacticalRect.Height,
			scr.Width > 0 ? scr.Width : TacticalRect.Width,
			scr.Height > 0 ? scr.Height : TacticalRect.Height);
	}
	StreamSched::ViewRect const env1x = cam.Unzoomed1xView;
	bool const winter_prewarm = !winter && sched.Winter_Prewarm();
	bool const epoch_jumped = (cam.Epoch != last_epoch);
	if (epoch_jumped) {
		last_epoch = cam.Epoch;
	}

	GpuMeshAsking const ahead(GpuMeshAsking::AHEAD);

	// Consume predictive building type intents (Manual_Place P1 immediate on change; P3 throttled to 10 Hz).
	{
		static double s_last_intent_sec = -1.0;
		static int32_t s_last_p1_building = -1;
		int32_t p1_building = -1;
		std::vector<StreamSched::TypeIntent> const & intents = sched.Type_Intents();
		for (StreamSched::TypeIntent const & ti : intents) {
			if (ti.Domain == StreamSched::IntentDomain::Building && ti.Priority <= StreamSched::Band::P1_Imminent) {
				p1_building = ti.TypeIndex;
				break;
			}
		}
		bool const intents_due = epoch_jumped
			|| (p1_building >= 0 && p1_building != s_last_p1_building)
			|| s_last_intent_sec < 0.0
			|| now < s_last_intent_sec
			|| (now - s_last_intent_sec) >= 0.10;
		s_last_p1_building = p1_building;
		if (intents_due && !intents.empty()) {
			s_last_intent_sec = now;
			for (StreamSched::TypeIntent const & ti : intents) {
				if (ti.Domain != StreamSched::IntentDomain::Building) {
					continue;
				}
				GpuMeshBuilding::BuildingManifestEntry const * entry = nullptr;
				if (ti.TypeIndex >= 0 && ti.TypeIndex < BuildingTypes.Count() && BuildingTypes[ti.TypeIndex] != NULL) {
					entry = Of_Faction(Find_Entry_Of_Type(*BuildingTypes[ti.TypeIndex]), PlayerPtr);
				}
				if (entry == nullptr && !ti.Name.empty()) {
					entry = Find_Entry_By_Name(ti.Name.c_str());
				}
				if (entry != nullptr) {
					Request(entry, 0, winter, false);
					if (winter_prewarm) {
						Request(entry, 0, true, false);
					}
				}
			}
		}
	}

	hurry = GpuMeshAsking::Take_Left_Out() || hurry;
	if (epoch_jumped || round.Is_Due(now, env1x.X, env1x.Y, env1x.Width, env1x.Height, hurry)) {
		hurry = false;
		round.Begin(now, env1x.X, env1x.Y, env1x.Width, env1x.Height);
		Preload_Standing(false, winter);
		std::vector<StreamSched::FocusIntent> const & foci = sched.Focus_Intents();
		for (int i = 0; i < Buildings.Count(); ++i) {
			BuildingClass const * const b = Buildings[i];
			if (b != nullptr && b->IsActive && !b->IsInLimbo) {
				Point2D const abs_pt = TacticalMap->Coord_To_Pixel_Absolute(b->PositionCoord);
				float away = StreamSched::Velocity_Biased_Screens_Away(abs_pt.X, abs_pt.Y, cam);
				// Pull buildings around active predictive focus intents (bookmarks, Spacebar, Home, debounced minimap hover) into the near ring.
				for (StreamSched::FocusIntent const & f : foci) {
					StreamSched::ViewRect const focus_rect{
						f.WorldX - env1x.Width / 2, f.WorldY - env1x.Height / 2, env1x.Width, env1x.Height
					};
					float const f_away = StreamSched::Screens_Away(abs_pt.X, abs_pt.Y, focus_rect);
					float const bonus = (f.Priority <= StreamSched::Band::P1_Imminent) ? 0.15f : 0.45f;
					away = std::min(away, f_away + bonus);
				}
				bool const damaged = float(b->HealthRatio) < 1.0f;
				round.Add(i, b->Fetch_ID(), away, damaged, false);
				if (!damaged && away <= ModelAhead::REACH) {
					round.Add(i, b->Fetch_ID(), away, false, true);
				}
			}
		}
		round.Arrange();
	}
	round.Go_On([winter, winter_prewarm](ModelAhead::Spot const & spot) {
		if (spot.DamageAhead) {
			if (!GpuMeshAsking::Has_Spare()) {
				return false;
			}
			BuildingClass const * const b = spot.Index < Buildings.Count() ? Buildings[spot.Index] : nullptr;
			if (b != nullptr && b->Fetch_ID() == spot.Id && b->IsActive && !b->IsInLimbo && b->Class != nullptr && Eligible(*b) && !b->IsRubble) {
				if (auto const * entry = Find_Entry(*b, false)) {
					int const stage_idx = GpuMeshBuilding::Health_Stage_Index(float(b->HealthRatio));
					if (MissionPreload::Should_Stream_Next_Stage(true, GpuMeshAsking::Has_Spare(), stage_idx, GpuMeshBuilding::HEALTH_STAGES)) {
						GpuMeshAsking const spare(GpuMeshAsking::SPARE);
						Request(entry, stage_idx + 1, winter, false);
					}
					if (MissionPreload::Should_Stream_Rubble(true, GpuMeshAsking::Has_Spare(), !entry->Rubble.empty(), b->Class->LeaveRubble, stage_idx, GpuMeshBuilding::HEALTH_STAGES)) {
						GpuMeshAsking const spare(GpuMeshAsking::SPARE);
						Request(entry, stage_idx, winter, true);
					}
				}
			}
			return true;
		}
		bool const is_far = spot.Away > ModelAhead::REACH;
		if (is_far && !spot.Damaged && !GpuMeshAsking::Has_Spare()) {
			return false;
		}
		BuildingClass const * const b = spot.Index < Buildings.Count() ? Buildings[spot.Index] : nullptr;
		if (b != nullptr && b->Fetch_ID() == spot.Id) {
			GpuMeshAsking const asking(is_far ? GpuMeshAsking::SPARE : GpuMeshAsking::AHEAD);
			Preload_Buildings(spot.Index, spot.Index + 1, false, winter, !is_far && spot.Damaged, is_far && spot.Damaged);
			// Dual-residency winter pre-warm (snow >= 0.18 or sim_snow >= 200): warm _W near variants before the visual flip.
			if (winter_prewarm && !is_far && b->IsActive && !b->IsInLimbo && b->Class != nullptr && Eligible(*b) && !b->IsRubble) {
				if (auto const * entry = Find_Entry(*b, false)) {
					int const stage_idx = GpuMeshBuilding::Health_Stage_Index(float(b->HealthRatio));
					Request(entry, stage_idx, true, false);
				}
			}
		}
		return true;
	});
}

}	// namespace


namespace Building3D {
	void Preload_Scenario_Near(void);
	void Preload_Scenario_Far(void);
}


void Building3D::Preload_Scenario_Near(void)
{
	if (!GpuMesh_Available()) return;
	static int _LastPreloadTheater = -1;
	int const theater = (Scen != nullptr) ? int(Scen->Theater) : -1;
	bool const theater_changed = (_LastPreloadTheater >= 0 && theater >= 0 && theater != _LastPreloadTheater);
	if (theater >= 0) {
		_LastPreloadTheater = theater;
	}
	GpuMesh_Begin_Match_Preload(theater_changed);
	GpuMesh_Clear_Speculative();
	// Loading must not advance the renderer's weather history or winter latch.
	bool const winter = Scen && (Scen->Theater == THEATER_SNOW || IonStormClass::Sim_Snow_Cover() >= WINTER_SNOW_THRESHOLD);
	Preload_Standing(true, winter);
	Preload_Buildings(0, Buildings.Count(), true, winter, false, false, 1);
}


void Building3D::Preload_Scenario_Far(void)
{
	if (!GpuMesh_Available()) return;
	bool const winter = Scen && (Scen->Theater == THEATER_SNOW || IonStormClass::Sim_Snow_Cover() >= WINTER_SNOW_THRESHOLD);
	Preload_Buildings(0, Buildings.Count(), true, winter, false, false, 2);
	FoundryArt::Preload();
}


void Building3D::Preload_Scenario(void)
{
	Preload_Scenario_Near();
	Preload_Scenario_Far();
}


void Building3D::Preload(void)
{
	if (Enabled()) Look_Ahead(Is_Winter());
}


namespace {

PieceFX::View Piece_View(TrackedBuilding const & tb)
{
	PieceFX::View view;
	view.Piece = MeshPieces::Piece(tb.Id);
	view.In = tb.Piece;
	view.World = tb.World;
	view.Names = tb.NodeNames;
	view.Count = tb.NodeCount;
	view.DrawX = tb.DrawX;
	view.DrawY = tb.DrawY;
	view.ZAdjust = tb.ZAdjust;
	view.Time = tb.Anim.VfxTime;
	view.Seed = tb.IdSeed;
	view.Night = tb.NightLevel;
	return view;
}

}	// namespace


void Building3D::Add_Lights(void)
{
	if (!Enabled()) {
		return;
	}
	unsigned const pic = GpuMesh_Picture();
	bool const have_view = (TacticalMap != nullptr && TacticalRect.Width > 0 && TacticalRect.Height > 0);
	Point2D const tac_origin = have_view ? Point2D(int(TacticalMap->TacPixelX), int(TacticalMap->TacPixelY)) : Point2D(0, 0);
	std::unordered_map<unsigned, BuildingClass const *> live_buildings;
	bool live_built = false;

	for (auto const & kv : _Tracked) {
		TrackedBuilding const & tb = kv.second;
		if (!tb.Visible || tb.Cloaked || tb.IsRubble || tb.NodeCount <= 0) {
			continue;
		}
		if (tb.LastDrawSerial != pic) {
			// Keep off-edge buildings lighting visible ground instead of popping lights off at the viewport border.
			if (!have_view || pic <= tb.LastDrawSerial || (pic - tb.LastDrawSerial) > 300u) {
				continue;
			}
			Coord const base(int(tb.BaseX), int(tb.BaseY), int(tb.BaseZ));
			Point2D const p = TacticalMap->Coord_To_Pixel_Absolute(base) - tac_origin;
			if (!DrawCull::Overlaps_View(DrawCull::Building_Light_Box(p.X, p.Y), TacticalRect.Width, TacticalRect.Height)) {
				continue;
			}
			if (!live_built) {
				live_built = true;
				live_buildings.reserve(size_t(std::max(Buildings.Count(), 0)));
				for (int i = 0; i < Buildings.Count(); ++i) {
					BuildingClass const * b = Buildings[i];
					if (b != nullptr && b->IsActive && !b->IsInLimbo && b->IsDown && !b->IsRubble && b->Strength > 0) {
						live_buildings[unsigned(b->Fetch_ID())] = b;
					}
				}
			}
			auto const bit = live_buildings.find(kv.first);
			if (bit == live_buildings.end()) {
				continue;
			}
			BuildingClass const * b = bit->second;
			if (MainWindow && !Debug_Map) {
				if ((Scen != NULL && Scen->Special.IsFogOfWar && b->IsFogged)
					|| b->Visual_Character() == VISUAL_HIDDEN
					|| Map.Is_Shrouded_Apparent(b->Center_Coord())) {
					continue;
				}
			}
		}
		// What falls out of the slits reaches the bags in front of them and no further.
		for (int i = 0; i < tb.SlitCount; ++i) {
			GpuWorldLight light{};
			light.Kind = GPU_LIGHT_POINT;
			light.Flags = GPU_LIGHT_SOFT;
			light.X = tb.Slits[i][0];
			light.Y = tb.Slits[i][1];
			light.Z = tb.Slits[i][2];
			light.Reach = 125.0f;
			light.R = 0.42f * tb.Lantern;
			light.G = 0.27f * tb.Lantern;
			light.B = 0.13f * tb.Lantern;
			light.KZ = 0.65f;
			Add_Own_Light(light);
		}
		for (GpuMeshLamp const & window : tb.Windows) {
			Add_Node_Point_Light(tb, window.Node, window.At[0], window.At[1], window.At[2], window.Reach,
				window.Colour[0], window.Colour[1], window.Colour[2], 0.22f * window.Level);
		}
		Draw_Lamps(tb, true);
		float const t = tb.Anim.VfxTime;
		float const night_mul = 0.55f + 0.45f * tb.NightLevel;
		float const seed = float(tb.IdSeed & 255u) * 0.37f;

		if (tb.Id == "GADEPT") {
			if (tb.Powered && tb.Anim.RepairWork > 0.05f) {
				float const flick = 0.68f + 0.32f * std::sin(t * 29.0f + seed) * std::sin(t * 17.0f + seed * 1.7f);
				Add_Node_Point_Light(tb, tb.Nodes.Lamp, 0.0f, 0.0f, 0.0f, 260.0f, 0.62f, 0.85f, 1.0f, 0.52f * tb.Anim.RepairWork * flick * night_mul);
			}
		} else if (tb.Id == "GAWEAP" || tb.Id == "NAWEAP") {
			// What the hall lets out through its open door.
			bool const nod = tb.Id == "NAWEAP";
			if (tb.Powered && tb.Anim.DoorOpen > 0.02f) {
				Add_Node_Point_Light(tb, nod ? tb.Nodes.DoorSlat0 : tb.Nodes.ArchDoor, 0.0f, 0.0f, 0.0f, 250.0f,
					1.0f, nod ? 0.34f : 0.68f, nod ? 0.16f : 0.28f, 0.40f * tb.Anim.DoorOpen * night_mul);
			}
		} else if (tb.Id == "GAFIRE") {
			if (tb.Powered) {
				Add_Node_Point_Light(tb, tb.Nodes.Dome, 0.0f, 0.0f, 0.0f, 280.0f, 0.28f, 0.80f, 1.0f, 0.25f * tb.Anim.LiftOpen * night_mul);
			}
		} else if (tb.Id == "NAPULS") {
			if (tb.Powered) {
				float const r = tb.Anim.Recoil;
				Add_Node_Point_Light(tb, tb.Nodes.Cannon, 0.0f, 0.0f, 0.0f, 260.0f + 160.0f * r, 0.46f, 0.56f, 1.0f, 0.70f * r * night_mul);
			}
		} else if (tb.Id == "NAMISL") {
			Add_Node_Point_Light(tb, tb.Nodes.MissileR, -5.6f, -9.9f, 10.0f, 260.0f, 1.0f, 0.86f, 0.46f, 0.9f * tb.SiloFlash);
		} else if (MeshPieces::Piece(tb.Id) != MeshPieces::PIECE_NONE) {
			PieceFX::Light lit[PieceFX::LIGHTS_MAX];
			int const count = tb.Powered ? PieceFX::Lights(Piece_View(tb), lit) : 0;
			for (int i = 0; i < count; ++i) {
				PieceFX::Light const & light = lit[i];
				Add_Node_Point_Light(tb, light.Node, light.At[0], light.At[1], light.At[2], light.Reach, light.Colour[0], light.Colour[1], light.Colour[2], light.Strength);
			}
		} else if (tb.Id == "NAWAST") {
			Add_Node_Point_Light(tb, tb.Nodes.PitVapor, 0.0f, 0.0f, 0.0f, 260.0f, 0.32f, 0.96f, 0.28f, 0.22f * night_mul);
		} else if (tb.Id == "GAAIRS" || tb.Id == "NAAIRS") {
			Draw_Airstrip_Fixtures(tb, true);
		}
	}
}

void Building3D::Draw_Effects(void)
{
	if (!Enabled() || !GpuPost_Fx_Recording()) {
		return;
	}
	bool const heat_ok = GpuPost_Fx_Scene_Recording();
	unsigned const pic = GpuMesh_Picture();
	for (auto const & kv : _Tracked) {
		TrackedBuilding const & tb = kv.second;
		if (!tb.Visible || tb.Cloaked || tb.IsRubble || tb.LastDrawSerial != pic || tb.NodeCount <= 0) {
			continue;
		}
		float const t = tb.Anim.VfxTime;
		Draw_Lamps(tb, false);
		float const seed = float(tb.IdSeed & 255u) * 0.43f;
		float sx = 0.0f, sy = 0.0f, zk = 0.0f;

		if (tb.Id == "GADEPT") {
			int const idx = tb.Nodes.Lamp;
			if (tb.Powered && tb.Anim.RepairWork > 0.05f && idx >= 0) {
				GpuMeshBuilding::Project_Node_Offset(tb.World[idx], 0.0f, 0.0f, 0.0f, tb.DrawX, tb.DrawY, tb.ZAdjust, sx, sy, zk);
				float const w = tb.Anim.RepairWork;
				float const z = zk - 6.0f;
				float const flick = 0.70f + 0.30f * std::sin(t * 33.0f + seed);
				GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, sx, sy, 12.0f, 10.0f, 2.2f, 0.58f, 0.86f, 1.0f, 0.55f * w * flick, z);
				unsigned const step = unsigned(t * 18.0f);
				float const mx = sx + (Hash01(tb.IdSeed, step * 7u + 1u) - 0.5f) * 6.0f;
				float const my = sy + 6.0f;
				float const ex = sx + (Hash01(tb.IdSeed, step * 7u + 2u) - 0.5f) * 8.0f;
				float const ey = sy + 12.0f;
				GpuPost_Fx_Line(GPU_FX_WORLD, GPU_FX_ADD, sx, sy, mx, my, 0.8f, 0.76f, 0.94f, 1.0f, 0.75f * w, 0.65f * w, z, z);
				GpuPost_Fx_Line(GPU_FX_WORLD, GPU_FX_ADD, mx, my, ex, ey, 0.7f, 0.90f, 0.96f, 1.0f, 0.65f * w, 0.45f * w, z, z);
				for (int s = 0; s < 4; ++s) {
					float const ph = GpuMeshBuilding::Frac(t * 2.7f + float(s) * 0.25f + Hash01(tb.IdSeed, unsigned(s)));
					float const ang = 0.4f + 2.34f * Hash01(tb.IdSeed + unsigned(s) * 13u, step / 3u);
					float const dist = 3.0f + 13.0f * ph;
					float const x0 = sx + std::cos(ang) * dist;
					float const y0 = sy + std::sin(ang) * dist * 0.6f + ph * ph * 5.0f;
					float const x1 = x0 + std::cos(ang) * 3.0f;
					float const y1 = y0 + std::sin(ang) * 2.0f + 1.5f;
					GpuPost_Fx_Line(GPU_FX_WORLD, GPU_FX_ADD, x0, y0, x1, y1, 0.6f, 1.0f, 0.84f, 0.45f, 0.80f * (1.0f - ph) * w, 0.0f, z, z);
				}
			}
		} else if (tb.Id == "GAWEAP") {
			if (tb.Powered) {
				int const di = tb.Nodes.ArchDoor;
				if (di >= 0 && tb.Anim.DoorOpen > 0.05f) {
					GpuMeshBuilding::Project_Node_Offset(tb.World[di], 0.0f, 0.0f, 0.0f, tb.DrawX, tb.DrawY, tb.ZAdjust, sx, sy, zk);
					GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, sx, sy + 2.0f, 15.0f, 9.0f, 2.0f, 1.0f, 0.70f, 0.30f, 0.22f * tb.Anim.DoorOpen, zk - 6.0f);
				}
			}
		} else if (tb.Id == "NAWEAP") {
			if (tb.Powered) {
				int const di = tb.Nodes.DoorSlat0;
				if (di >= 0 && tb.Anim.DoorOpen > 0.05f) {
					GpuMeshBuilding::Project_Node_Offset(tb.World[di], 0.0f, 0.0f, 0.0f, tb.DrawX, tb.DrawY, tb.ZAdjust, sx, sy, zk);
					GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, sx, sy + 2.0f, 14.0f, 8.0f, 2.0f, 1.0f, 0.32f, 0.14f, 0.24f * tb.Anim.DoorOpen, zk - 6.0f);
				}
			}
		} else if (tb.Id == "NAPULS") {
			int const ci = tb.Nodes.Cannon;
			if (tb.Powered && ci >= 0) {
				GpuMeshBuilding::Project_Node_Offset(tb.World[ci], 0.0f, 0.0f, 0.0f, tb.DrawX, tb.DrawY, tb.ZAdjust, sx, sy, zk);
				float const r = tb.Anim.Recoil;
				float const z = zk - 6.0f;
				if (r > 0.05f) {
					GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, sx, sy, 9.0f + 6.0f * r, 8.0f + 5.0f * r, 2.0f, 0.46f, 0.58f, 1.0f, 0.60f * r, z);
					float const rad = 10.0f + (1.0f - r) * 32.0f;
					GpuPost_Fx_Ring(GPU_FX_WORLD, GPU_FX_ADD, sx, sy, rad, rad * 0.55f, 0.80f, 0.18f, true, 0.58f, 0.70f, 1.0f, 0.52f * r, z);
				}
			}
		} else if (tb.Id == "NAREFN") {
			int const fi = tb.Nodes.FlareFlame;
			if (heat_ok && fi >= 0 && tb.Flame > 0.05f) {
				// The flame itself and its light are structfx.cpp's.
				GpuMeshBuilding::Project_Node_Offset(tb.World[fi], 0.0f, 0.0f, 0.0f, tb.DrawX, tb.DrawY, tb.ZAdjust, sx, sy, zk);
				GpuPost_Fx_Scene_Heat(sx, sy - 11.0f, 12.0f, 18.0f, 1.15f * tb.Flame, 3.8f, t, seed, zk - 6.0f);
			}
		} else if (MeshPieces::Piece(tb.Id) != MeshPieces::PIECE_NONE) {
			if (tb.Powered) PieceFX::Draw(Piece_View(tb));
		} else if (tb.Id == "NAWAST") {
			int const pi = tb.Nodes.PitVapor;
			if (pi >= 0) {
				GpuMeshBuilding::Project_Node_Offset(tb.World[pi], 0.0f, 0.0f, 0.0f, tb.DrawX, tb.DrawY, tb.ZAdjust, sx, sy, zk);
				float const z = zk - 6.0f;
				for (int p = 0; p < 3; ++p) {
					float const ph = GpuMeshBuilding::Frac(t * 0.28f + float(p) * 0.333f + seed * 0.07f);
					float const drift_x = std::sin(t * 1.1f + float(p) * 2.1f + seed) * 4.5f;
					float const px = sx + drift_x + (float(p) - 1.0f) * 3.0f;
					float const py = sy - ph * 16.0f;
					float const rad = 6.0f + ph * 8.0f;
					float const env = std::sin(ph * GpuMeshPose::PI_F);
					GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, px, py, rad, rad * 0.62f, 1.8f, 0.28f, 0.94f, 0.26f, 0.14f * env, z);
				}
			}
		} else if (tb.Id == "GAAIRS" || tb.Id == "NAAIRS") {
			Draw_Airstrip_Fixtures(tb, false);
		}
	}
}

struct Building3D::WreckModel
{
	std::vector<WreckShape> Shapes;		// The body, then what stood on it as a model of its own.
	std::vector<std::array<float, 3>> Anchors;	// Each upgrade's attachment point in body space.
	std::vector<uint8_t> HasAnchor;
	mutable std::vector<int> Rides;		// Piece index each upgrade falls with (-1 = none).
	mutable GpuMeshWreck::Fall Fall;
	CollapseMath::Mode Mode = CollapseMath::COLLAPSE_SINK;
	GpuMeshWreck::Times Times;
	uint32_t RawSeed = 0u;
	mutable bool FallReady = false;
	mutable bool Waited = false;		// Stood whole for one or more frames while the wreck was cut on demand.
	mutable bool Failed = false;
	mutable WallClock::time_point WaitStart{};
	mutable unsigned LastWaitPicture = 0u;
	mutable unsigned WaitPictures = 0u;
	mutable float StartDelay = 0.0f;	// Game seconds waited before the wreck arrived so the collapse runs from its beginning.
	bool HasSpriteFallback = true;		// False when the theatre carries no 2D body sprite to fall back to.
	float Seed = 0.0f;
	float Front = 0.0f;			// How much nearer than its draw point its nearest part stood, depth keys.
};

namespace {

constexpr double WRECK_WAIT_MAX_WALL_S = 1.0;
constexpr unsigned WRECK_WAIT_MIN_PICTURES = 6u;

bool Has_Sprite_Fallback(BuildingClass const & building)
{
	BuildingTypeClass const * const type = building.Class;
	if (type == nullptr) return false;
	bool const unloading = building.Get_Mission() == MISSION_UNLOAD;
	ShapeSet const * shape = static_cast<ShapeSet const *>(building.Get_Image_Data());
	if (unloading && type->DeployingAnim != nullptr) {
		shape = type->DeployingAnim;
	}
	int shapenum = building.Shape_Number();
	if (!unloading && shape != nullptr) {
		TurretSink::Body(&building, shape, shapenum);
	}
	if (shape == nullptr || shape->Get_Count() <= 0) return false;
	int const frame = std::min(shapenum, shape->Get_Count() / 2);
	if (frame < 0 || frame >= shape->Get_Count()) return false;
	Rect const rect = shape->Get_Rect(frame);
	return shape->Get_Data(frame) != nullptr && rect.Width > 0 && rect.Height > 0 && rect.Width <= 2048 && rect.Height <= 2048;
}

bool Prepare_Wreck_Fall(Building3D::WreckModel const & wreck, GpuMeshWreck::Pieces const & pieces)
{
	WreckShape const & body = wreck.Shapes.front();
	unsigned hidden = 0u;
	for (int i = 0; i < pieces.Count; ++i) {
		int const node = pieces.List[i].Node;
		if (node >= body.NodeCount) {
			return false;
		}
		hidden |= ((body.Inst.PartsLeftOut >> node) & 1u) << i;
	}
	wreck.Fall.Make(pieces, body.Nodes, hidden, wreck.Mode, wreck.Times, wreck.RawSeed);
	if (wreck.Fall.Size() == 0) {
		return false;
	}
	wreck.Rides.assign(wreck.Shapes.size(), -1);
	for (size_t s = 1; s < wreck.Shapes.size(); ++s) {
		if (s < wreck.HasAnchor.size() && wreck.HasAnchor[s] != 0u) {
			auto const & a = wreck.Anchors[s];
			wreck.Rides[s] = wreck.Fall.Nearest(a[0], a[1], a[2]);
		}
	}
	wreck.FallReady = true;
	return true;
}

}	// namespace


std::shared_ptr<Building3D::WreckModel const> Building3D::Take_Wreck(BuildingClass const & building, int mode, GpuMeshWreck::Times const & times, uint32_t seed)
{
	unsigned const id = unsigned(building.Fetch_ID());
	unsigned const pic = GpuMesh_Picture();
	PoleShape pole;
	bool flies = false;
	if (auto const it = _Poles.find(id); it != _Poles.end()) {
		pole = std::move(it->second);
		flies = pic - pole.Picture <= 2u;
		_Poles.erase(it);
	}
	if (building.IsRubble || !Eligible(building) || Find_Entry(building) == nullptr) {
		return nullptr;
	}
	WreckCapture capture;
	if (auto const it = _Tracked.find(id); it != _Tracked.end()) {
		if (pic - it->second.SpritePicture <= 2u) {
			return nullptr;
		}
		if (pic - it->second.LastDrawSerial <= 2u) {
			capture.Stage = it->second.BodyStage;
		}
	}
	if (capture.Stage < 0 && !Stands_In(building)) {
		return nullptr;
	}
	_Capture = &capture;
	bool const stood = Draw(building, Point2D(0, 0), Rect(0, 0, 0, 0));
	_Capture = nullptr;
	if (!stood || capture.Shapes.empty()) {
		return nullptr;
	}
	if (flies) {
		capture.Shapes.push_back(std::move(pole.Shape));
	}

	auto const wreck = std::make_shared<WreckModel>();
	wreck->Shapes = std::move(capture.Shapes);
	WreckShape const & body = wreck->Shapes.front();
	if (!GpuMesh_Can_Wreck(body.Inst.Name)) {
		return nullptr;
	}
	GpuMesh_Want_Wreck(body.Inst.Name, true);
	wreck->Mode = CollapseMath::Mode(mode);
	wreck->Times = times;
	wreck->RawSeed = seed;
	wreck->Seed = CollapseMath::Hash01(seed, 71u);
	wreck->HasSpriteFallback = Has_Sprite_Fallback(building);
	BuildingCover::BandProfile profile;
	GpuMesh_Front_Bands(body.Inst.Name, body.Nodes, ~body.Inst.PartsLeftOut, profile);
	wreck->Front = profile.OverallFront;
	wreck->Anchors.resize(wreck->Shapes.size());
	wreck->HasAnchor.assign(wreck->Shapes.size(), 0u);
	wreck->Rides.assign(wreck->Shapes.size(), -1);
	for (size_t s = 1; s < wreck->Shapes.size(); ++s) {
		// It falls with the piece of the body it stands on or beside. Its place is on the ground plane, as its picture's was.
		WreckShape & shape = wreck->Shapes[s];
		float const right = shape.X - body.X, down = shape.Y - body.Y;
		GpuMeshPose::Mat34 const place = GpuMeshPose::Mat34::Translation(GpuMeshPose::INV_SQRT2 * (right + 2.0f * down), GpuMeshPose::INV_SQRT2 * (right - 2.0f * down), 0.0f);
		for (int n = 0; n < shape.NodeCount; ++n) {
			shape.Nodes[n] = GpuMeshPose::Multiply(place, shape.Nodes[n]);
		}
		float lo[3], hi[3], x = 0.0f, y = 0.0f, z = 0.0f;
		if (!GpuMesh_Bounds(shape.Inst.Name, lo, hi)) continue;
		place.Transform_Point(0.5f * (lo[0] + hi[0]), 0.5f * (lo[1] + hi[1]), lo[2], x, y, z);
		wreck->Anchors[s] = { x, y, z };
		wreck->HasAnchor[s] = 1u;
		shape.Size = std::sqrt((hi[0] - lo[0]) * (hi[0] - lo[0]) + (hi[1] - lo[1]) * (hi[1] - lo[1]) + (hi[2] - lo[2]) * (hi[2] - lo[2]));
	}
	if (GpuMeshWreck::Pieces const * const pieces = GpuMesh_Wreck(body.Inst.Name)) {
		if (!Prepare_Wreck_Fall(*wreck, *pieces)) {
			return nullptr;
		}
	}
	return wreck;
}


bool Building3D::Draw_Wreck(WreckModel const & wreck, Coord const & at, float seconds, float & near_key)
{
	if (!Enabled() || wreck.Failed) {
		return false;
	}
	Point2D point(0, 0);
	TacticalMap->Coord_To_Pixel(at, point);
	WreckShape const & body = wreck.Shapes.front();
	near_key = float(0x8000 + body.Inst.ZAdjust) - (float(point.Y) + body.Y) - wreck.Front;
	GpuMesh_Want_Wreck(body.Inst.Name, true);
	auto const add = [&](GpuMeshInstance & inst, GpuMeshPose::Mat34 const * nodes) {
		if (!GpuMesh_Has_Building(inst.Name, inst.Path, inst.NightPath[0] != 0 ? inst.NightPath : nullptr)) return false;
		inst.Parts = nodes;
		inst.DrawX = float(point.X) + body.X;
		inst.DrawY = float(point.Y) + body.Y;
		Set_Mesh_Clip(inst, TacticalRect);
		inst.SteppedDepthKey = float(0x8000 - int(std::lround(inst.DrawY)) + inst.ZAdjust);
		return GpuMesh_Add_Instance(inst);
	};

	unsigned const pic = GpuMesh_Picture();
	GpuMeshPose::Mat34 nodes[GpuMeshPose::RIG_NODES_MAX];
	if (!wreck.FallReady) {
		GpuMeshWreck::Pieces const * const pieces = GpuMesh_Wreck(body.Inst.Name);
		if (pieces != nullptr) {
			if (!Prepare_Wreck_Fall(wreck, *pieces)) {
				wreck.Failed = true;
				double const waited_s = wreck.Waited ? std::chrono::duration<double>(WallClock::now() - wreck.WaitStart).count() : 0.0;
				DebugString("[B3D] wreck gave up %s (prepare_fall, wall=%.3fs, pics=%u, game_t=%.2fs, sprite=%d)\n",
					body.Inst.Name, waited_s, wreck.WaitPictures, seconds, wreck.HasSpriteFallback ? 1 : 0);
				return false;
			}
			wreck.StartDelay = wreck.Waited ? std::max(seconds, 0.0f) : 0.0f;
		} else {
			WallClock::time_point const now = WallClock::now();
			if (!wreck.Waited) {
				wreck.Waited = true;
				wreck.WaitStart = now;
				wreck.LastWaitPicture = pic;
				wreck.WaitPictures = 1u;
			} else if (pic != wreck.LastWaitPicture) {
				wreck.LastWaitPicture = pic;
				++wreck.WaitPictures;
			}
			double const waited_s = std::chrono::duration<double>(now - wreck.WaitStart).count();
			bool const can_wreck = GpuMesh_Can_Wreck(body.Inst.Name);
			bool const timed_out = wreck.HasSpriteFallback && waited_s >= WRECK_WAIT_MAX_WALL_S && wreck.WaitPictures >= WRECK_WAIT_MIN_PICTURES;
			if (!can_wreck || timed_out) {
				wreck.Failed = true;
				DebugString("[B3D] wreck gave up %s (%s, wall=%.3fs, pics=%u, game_t=%.2fs, sprite=%d)\n",
					body.Inst.Name, !can_wreck ? "cut_failed" : "timeout", waited_s, wreck.WaitPictures, seconds, wreck.HasSpriteFallback ? 1 : 0);
				return false;
			}
			// Healthy building killed at once: keep standing body until the on-demand wreck arrives, then run collapse from t=0.
			for (WreckShape const & shape : wreck.Shapes) {
				GpuMeshInstance inst = shape.Inst;
				inst.Lamps = shape.Lamps.data();
				inst.LampCount = int(shape.Lamps.size());
				inst.Lights = shape.Lights.empty() ? nullptr : shape.Lights.data();
				if (!add(inst, shape.Nodes) && &shape == &body) return false;
			}
			return true;
		}
	}

	float const local_t = std::max(0.0f, seconds - wreck.StartDelay);
	float const breaks = wreck.Fall.Breaks_At();
	if (local_t < breaks) {
		// It still stands, shaken, and its lights fail.
		float shake[2];
		wreck.Fall.Shake(local_t, shake);
		float const level = (1.0f - local_t / breaks) * (0.6f + 0.4f * std::sin(83.0f * local_t + 1.3f));
		std::vector<GpuMeshLamp> lamps;
		std::vector<float> lights;
		for (WreckShape const & shape : wreck.Shapes) {
			GpuMeshInstance inst = shape.Inst;
			for (int n = 0; n < shape.NodeCount; ++n) {
				nodes[n] = shape.Nodes[n];
				nodes[n].M[3] += shake[0];
				nodes[n].M[7] += shake[1];
			}
			lamps = shape.Lamps;
			for (GpuMeshLamp & lamp : lamps) lamp.Level *= level;
			lights = shape.Lights;
			for (float & light : lights) light *= level;
			inst.Lamps = lamps.data();
			inst.LampCount = int(lamps.size());
			inst.Lights = lights.empty() ? nullptr : lights.data();
			inst.NightWindow *= level;
			inst.FixtureScale *= level;
			if (!add(inst, nodes) && &shape == &body) return false;
		}
		return true;
	}

	GpuMeshPose::Mat34 moves[GpuMeshWreck::PIECES_MAX];
	if (!wreck.Fall.Pose(local_t, moves)) {
		return true;
	}
	GpuMeshWreck::Pieces const * const pieces = GpuMesh_Wreck(body.Inst.Name);
	auto const burn = [&](GpuMeshInstance & inst) {
		inst.Burnt = 0.10f + 0.80f * std::clamp(local_t - breaks, 0.0f, 1.0f);
		inst.BurntSeed = wreck.Seed;
		inst.NightWindow = 0.0f;
		inst.FixtureScale = 0.0f;
		inst.PartBelts[0] = inst.PartBelts[1] = 0.0f;
		inst.Unfinished = true;		// One sees into it.
		inst.Floor[0] = inst.Floor[1] = 0.0f;
		inst.Floor[2] = 1.0f;
		inst.Floor[3] = 0.05f;
	};
	if (pieces != nullptr && pieces->Count == wreck.Fall.Size()) {
		GpuMeshInstance inst = body.Inst;
		for (int i = 0; i < wreck.Fall.Size(); ++i) {
			nodes[i] = GpuMeshPose::Multiply(moves[i], wreck.Fall.Stood(i));
		}
		burn(inst);
		inst.Broken = true;
		inst.PartsLeftOut = wreck.Fall.Left_Out();
		if (!add(inst, nodes)) return false;
	} else {
		return false;
	}
	GpuMeshWreck::Times const & when = wreck.Fall.When();
	float const sinks = std::clamp((local_t - when.Sink) / (when.Gone - when.Sink), 0.0f, 1.0f);
	for (size_t s = 1; s < wreck.Shapes.size(); ++s) {
		WreckShape const & shape = wreck.Shapes[s];
		int const ride = (s < wreck.Rides.size()) ? wreck.Rides[s] : -1;
		if (ride < 0) {
			continue;
		}
		GpuMeshInstance inst = shape.Inst;
		for (int n = 0; n < shape.NodeCount; ++n) {
			nodes[n] = GpuMeshPose::Multiply(moves[ride], shape.Nodes[n]);
			nodes[n].M[11] -= shape.Size * sinks * sinks;
		}
		burn(inst);
		add(inst, nodes);
	}
	return true;
}

void Building3D::Note_2D_Cover(BuildingClass const & building, int body_key, int zox, int zoy,
	Rect const & frame_rect, Point2D const & draw_point, int shape_w, int shape_h, ShapeSet const * zshape)
{
	if (!GpuSprite_Skip_Cpu || building.IsRubble || building.Class == NULL) {
		return;
	}
	CoverFrame & frame = Current_Cover_Frame();
	frame.Sprites.emplace_back();
	Cover2DPlace & p = frame.Sprites.back();
	p.BuildingID = building.Fetch_ID();
	p.CellX = int(building.PositionCell.X);
	p.CellY = int(building.PositionCell.Y);
	p.W = std::max(1, int(building.Class->Width()));
	p.H = std::max(1, int(building.Class->Height()));
	p.BaseZ = building.PositionCoord.Z;
	p.HasZShape = (zshape != nullptr);
	p.BodyKey = body_key;
	p.Zox = zox;
	p.Zoy = zoy;
	p.SX0 = draw_point.X - shape_w / 2 + frame_rect.X;
	p.SY0 = draw_point.Y - shape_h / 2 + frame_rect.Y;
	p.SX1 = p.SX0 + frame_rect.Width;
	p.SY1 = p.SY0 + frame_rect.Height;
	p.ZShape = zshape;
	p.MinKey = float(body_key) - float(std::max(0, frame_rect.Height - 1)) / 3.0f;
}

void Building3D::Note_2D_Box_Cover(BuildingClass const & building, float min_key)
{
	if (!GpuSprite_Skip_Cpu || building.IsRubble || building.Class == NULL) {
		return;
	}
	CoverFrame & frame = Current_Cover_Frame();
	frame.Sprites.emplace_back();
	Cover2DPlace & p = frame.Sprites.back();
	p.BuildingID = building.Fetch_ID();
	p.CellX = int(building.PositionCell.X);
	p.CellY = int(building.PositionCell.Y);
	p.W = std::max(1, int(building.Class->Width()));
	p.H = std::max(1, int(building.Class->Height()));
	p.BaseZ = building.PositionCoord.Z;
	p.HasZShape = false;
	p.MinKey = min_key;
}

void Building3D::Note_Collapse_Cover(int cell_x, int cell_y, int w, int h, int base_z, float min_key)
{
	if (!GpuSprite_Skip_Cpu) {
		return;
	}
	CoverFrame & frame = Current_Cover_Frame();
	frame.Sprites.emplace_back();
	Cover2DPlace & p = frame.Sprites.back();
	p.BuildingID = -1;
	p.CellX = cell_x;
	p.CellY = cell_y;
	p.W = std::max(1, w);
	p.H = std::max(1, h);
	p.BaseZ = base_z;
	p.HasZShape = false;
	p.MinKey = min_key;
}

int Building3D::Cover(Coord const & place, ObjectClass const * host, float reach_x)
{
	if (!GpuSprite_Skip_Cpu || TacticalMap == nullptr) {
		return 0;
	}
	auto is_coverable = [](BuildingClass const * b) -> bool {
		return b != NULL && !b->IsRubble && !b->IsInLimbo && b->Strength > 0 && b->Class != NULL
			&& !b->Class->IsWall && !b->Class->IsLaserFence && !b->Class->IsFirestormWall && !b->Class->IsGate;
	};

	int target_id = -1;
	if (host != nullptr && host->RTTI == RTTI_BUILDING) {
		BuildingClass const * hb = static_cast<BuildingClass const *>(host);
		if (is_coverable(hb)) {
			target_id = hb->Fetch_ID();
		}
	}
	if (target_id < 0) {
		Cell const cell = place.As_Cell();
		if (Map.In_Radar(cell)) {
			BuildingClass const * cb = Map[cell].Cell_Building();
			if (is_coverable(cb)) {
				target_id = cb->Fetch_ID();
			}
		}
	}

	Point2D at_pt(0, 0);
	TacticalMap->Coord_To_Pixel(place, at_pt);
	float const at_x = float(at_pt.X);
	float const at_y = float(at_pt.Y);
	int const at_z_px = Tactical::Z_Lepton_To_Pixel(place.Z);
	Point2D const cur_tact = TacticalMap->Get_Tactical_Position();
	unsigned const pic = GpuMesh_Picture();

	int best = 0;
	bool matched = false;
	if (_Covers[0].Picture == pic && (!_Covers[0].Meshes.empty() || !_Covers[0].Sprites.empty())) {
		best = Eval_Cover_Frame(_Covers[0], place, target_id, at_x, at_y, at_z_px, cur_tact, reach_x, true, matched);
	}
	if (!matched && pic - _Covers[1].Picture <= 1u && (!_Covers[1].Meshes.empty() || !_Covers[1].Sprites.empty())) {
		best = Eval_Cover_Frame(_Covers[1], place, target_id, at_x, at_y, at_z_px, cur_tact, reach_x, false, matched);
	}
	return best;
}

void Building3D::Clear(void)
{
	MAIN_THREAD_ASSERT("Building3D::_Tracked");
	// Keep manifest loaded across matches; clear transient per-building animation snapshots and cover cache.
	_Tracked.clear();
	_Poles.clear();
	_BarracksLeavers.clear();
	_WinterLatched = false;
	_WinterKnown = false;
	_WinterTurned = -1000.0;
	for (CoverFrame & c : _Covers) {
		c.Picture = 0u;
		c.Meshes.clear();
		c.Sprites.clear();
	}
}
