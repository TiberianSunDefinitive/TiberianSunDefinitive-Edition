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
#include "_tactica.h"
#include "anim.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "cloak.h"
#include "dbgprint.h"
#include "gamedirs.h"
#include "globals.h"
#include "goptions.h"
#include "gpulight.h"
#include "gpumesh.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "house.h"
#include "houstype.h"
#include "ion.h"
#include "map.h"
#include "meshbuilding.h"
#include "options.h"
#include "renderinterp.h"
#include "scenario.h"
#include "tactical.h"
#include "vehicle3d.h"
#include "viewdiag.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

bool _ManifestLoaded = false;
std::unordered_map<std::string, GpuMeshBuilding::BuildingManifestEntry> _Entries;

struct TrackedBuilding
{
	GpuMeshBuilding::BuildingAnimState Anim;
	std::string Id;
	unsigned IdSeed = 0u;
	bool Powered = true;
	bool Active = false;
	bool Repairing = false;
	bool IsRubble = false;
	bool Visible = false;
	float NightLevel = 0.0f;
	float FixtureScale = 1.0f;
	float BaseX = 0.0f, BaseY = 0.0f, BaseZ = 0.0f;
	float DrawX = 0.0f, DrawY = 0.0f;
	float OffsetX = 0.0f, OffsetY = 0.0f;
	int ZAdjust = 0;
	int NodeCount = 0;
	int LastArmValue = 0;
	std::string NodeNames[GpuMeshPose::RIG_NODES_MAX];
	GpuMeshPose::Mat34 World[GpuMeshPose::RIG_NODES_MAX];
	unsigned LastDrawSerial = 0u;
	double LastTimeSec = -1.0;

	int Find_Node(char const * name) const
	{
		for (int i = 0; i < NodeCount; ++i) {
			if (NodeNames[i] == name) {
				return i;
			}
		}
		return -1;
	}
};

std::unordered_map<unsigned, TrackedBuilding> _Tracked;

void Prune_Tracked(unsigned cur_pic)
{
	if (_Tracked.size() <= 2048u) {
		return;
	}
	for (auto it = _Tracked.begin(); it != _Tracked.end(); ) {
		if (cur_pic > it->second.LastDrawSerial && (cur_pic - it->second.LastDrawSerial) > 300u) {
			it = _Tracked.erase(it);
		} else {
			++it;
		}
	}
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
	GpuLight_Add(GPU_LIGHT_WORLD, l);
}

bool Has_Node_Vfx_Id(std::string const & id)
{
	return id == "GADEPT" || id == "GAWEAP" || id == "NAWEAP" || id == "GAFIRE"
		|| id == "NAPULS" || id == "NAREFN" || id == "NAWAST"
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
	DebugString("[BLDG3D] loaded %u entries from %s\n", unsigned(_Entries.size()), used.c_str());
}

GpuMeshBuilding::BuildingManifestEntry const * Find_Entry_By_Name(char const * name)
{
	if (name == nullptr || name[0] == '\0') {
		return nullptr;
	}
	std::string const key = GpuMeshBuilding::Canonical_Stem(name);
	auto const it = _Entries.find(key);
	return (it != _Entries.end()) ? &it->second : nullptr;
}

bool Is_Nod_House(HouseClass const * house)
{
	if (house == NULL || house->Class == NULL) {
		return false;
	}
	return house->ActLike == HOUSE_BAD || house->Class->House == HOUSE_BAD || house->Class->Side == SIDE_NOD;
}

GpuMeshBuilding::BuildingManifestEntry const * Find_Entry(BuildingClass const & building)
{
	if (building.Class == NULL) {
		return nullptr;
	}
	Ensure_Manifest();
	if (_Entries.empty()) {
		return nullptr;
	}
	GpuMeshBuilding::BuildingManifestEntry const * e = Find_Entry_By_Name(building.Class->Graphic_Name());
	if (e == nullptr) {
		e = Find_Entry_By_Name(building.Class->IniName);
	}
	if (e != nullptr && e->Id == "GADEPT" && Is_Nod_House(building.House)) {
		if (GpuMeshBuilding::BuildingManifestEntry const * nod_e = Find_Entry_By_Name("GADEPT_CN11")) {
			return nod_e;
		}
		if (GpuMeshBuilding::BuildingManifestEntry const * nod_v9 = Find_Entry_By_Name("GADEPT_CN")) {
			return nod_v9;
		}
	}
	return e;
}

bool Eligible(BuildingClass const & building)
{
	if (!Building3D::Enabled() || building.Class == NULL) {
		return false;
	}
	if (building.Class->IsInvisibleInGame || building.Visual_Character() == VISUAL_HIDDEN) {
		return false;
	}
	if (building.Class->IsWall || building.Class->IsLaserFence || building.Class->IsFirestormWall || building.Class->IsGate) {
		return false;
	}
	if (building.BState == BSTATE_CONSTRUCTION || building.CurrentMission == MISSION_CONSTRUCTION || building.CurrentMission == MISSION_DECONSTRUCTION) {
		return false;
	}
	if (Vehicle3D::Stands_In(building)) {
		return false;
	}
	return true;
}

bool Is_Winter(void)
{
	return Scen != NULL && Scen->Theater == THEATER_SNOW;
}

std::string Make_Mesh_Key(std::string const & filename)
{
	std::string key = "B3D_";
	key.reserve(key.size() + filename.size());
	for (char ch : filename) {
		if (ch == '.') {
			break;
		}
		unsigned char const c = static_cast<unsigned char>(ch);
		key.push_back(std::isalnum(c) ? static_cast<char>(std::toupper(c)) : '_');
	}
	return key;
}

bool Fill_And_Add_Mesh(std::string const & filename, std::string const & night_file, GpuMeshBuilding::BuildingManifestEntry const & entry,
	BuildingClass const & building, Point2D const & xy, Rect const & clip, int brightness, float night_w, float fixture_scale,
	bool cast_shadow, GpuMeshBuilding::BuildingPoseInput const & pose_in, int guard_filled_slots, bool is_guard, TrackedBuilding * snap_out = nullptr)
{
	if (filename.empty()) {
		return false;
	}
	std::string const key = Make_Mesh_Key(filename);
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
		GpuMeshBuilding::Evaluate_Building_Nodes(entry.Id, node_count, parents, pivots, names, pose_in, world);
	}

	GpuMeshInstance inst;
	std::strncpy(inst.Name, key.c_str(), sizeof(inst.Name) - 1);
	std::strncpy(inst.Path, filename.c_str(), sizeof(inst.Path) - 1);
	if (!night_file.empty()) {
		std::strncpy(inst.NightPath, night_file.c_str(), sizeof(inst.NightPath) - 1);
	}
	inst.IsBuilding = true;
	inst.NightWindow = night_w;
	inst.FixtureScale = fixture_scale;
	inst.DrawX = float(xy.X) + entry.OffsetX;
	inst.DrawY = float(xy.Y) + entry.OffsetY;
	inst.ClipX0 = clip.X;
	inst.ClipY0 = clip.Y;
	inst.ClipX1 = clip.X + clip.Width;
	inst.ClipY1 = clip.Y + clip.Height;
	inst.ZAdjust = -1 - TacticalMap->Z_Lepton_To_Pixel(building.Height);
	inst.SteppedDepthKey = float(0x8000 - int(std::lround(inst.DrawY)) + inst.ZAdjust);
	inst.CastShadow = cast_shadow;
	inst.Parts = world;
	if (is_guard && guard_filled_slots >= 0) {
		inst.PartsLeftOut = GpuMeshBuilding::Guard_Hidden_Mask(node_count, names, guard_filled_slots);
	}

	Vehicle3D::Set_Light(building, brightness, inst);
	StealthEngineClass::Model_Look(building, inst);
	bool const added = GpuMesh_Add_Instance(inst);
	if (added && snap_out != nullptr) {
		int const nc = std::clamp(node_count, 0, GpuMeshPose::RIG_NODES_MAX);
		snap_out->NodeCount = nc;
		snap_out->DrawX = inst.DrawX;
		snap_out->DrawY = inst.DrawY;
		snap_out->OffsetX = entry.OffsetX;
		snap_out->OffsetY = entry.OffsetY;
		snap_out->ZAdjust = inst.ZAdjust;
		for (int i = 0; i < nc; ++i) {
			snap_out->NodeNames[i] = (names[i] != nullptr) ? names[i] : "";
			snap_out->World[i] = world[i];
		}
	}
	return added;
}

GpuMeshBuilding::BuildingPoseInput Build_Pose_Input(BuildingClass const & building, GpuMeshBuilding::BuildingManifestEntry const & entry,
	TrackedBuilding & tb, unsigned pic)
{
	bool const powered = building.Is_Powered_On();
	bool const is_nod = Is_Nod_House(building.House);
	bool const active = (building.BState == BSTATE_ACTIVE);
	std::string const base_id = GpuMeshBuilding::Base_Building_Id(entry.Id);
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
	float const target_lift = (entry.Id == "GAFIRE" && powered && firestorm_on) ? 1.0f : 0.0f;
	float const target_yaw = (entry.Id == "NAPULS") ? float(building.PrimaryFacing.Current().As_Radian32()) : 0.0f;
	float const target_pitch = (entry.Id == "NAPULS") ? float(building.BarrelPitch.Current().As_Radian32()) : 0.0f;
	int const cur_arm = int(building.Arm.Value());
	bool const recoil_trig = (entry.Id == "NAPULS") && (building.IsInRecoilState || (tb.Anim.Initialized && cur_arm > tb.LastArmValue));

	double const now_sec = RenderInterp::Game_Seconds();
	float dt_s = 0.0f;
	if (!tb.Anim.Initialized) {
		tb.LastTimeSec = now_sec;
	} else if (tb.LastDrawSerial != pic) {
		dt_s = float(std::max(0.0, now_sec - tb.LastTimeSec));
		tb.LastTimeSec = now_sec;
	}
	if (!tb.Anim.Initialized || tb.LastDrawSerial != pic) {
		tb.Anim.Step(dt_s, powered, repairing, target_door, target_lift, target_yaw, target_pitch, recoil_trig);
		tb.LastArmValue = cur_arm;
	}

	GpuMeshBuilding::BuildingPoseInput in;
	in.TimeSec = float(std::fmod(now_sec, 3600.0));
	in.SpinTimeSec = tb.Anim.SpinPhase;
	in.Powered = powered;
	in.IsNod = is_nod;
	in.Active = active;
	in.DoorOpen = tb.Anim.DoorOpen;
	in.RepairPhase = tb.Anim.RepairPhase;
	in.LiftOpen = tb.Anim.LiftOpen;
	in.TurretYawRad = tb.Anim.TurretYawRad;
	in.BarrelPitchRad = tb.Anim.BarrelPitchRad;
	in.Recoil = tb.Anim.Recoil;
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
	if (upg->IsThreatRatingNode) {
		return Find_Entry_By_Name("GAPLUG_D");
	}
	return nullptr;
}

bool Is_Modeled_Anim_Building(std::string const & id)
{
	std::string const base_id = GpuMeshBuilding::Base_Building_Id(id);
	static constexpr char const * IDS[] = {
		"GAWEAP", "NAWEAP", "GADEPT", "GAFIRE", "GACNST", "GARADR", "NARADR",
		"GAPLUG", "GAAIRC", "GAKODK", "GAPILE", "NAHAND", "NAPULS", "NAREFN",
		"GAPLUG_E", "GAPLUG_F", "GAPOWR", "GAPOWR_B", "NAPOWR", "NAAPWR",
		"GASILO", "GASPOT", "NATMPL", "NTPYRA", "CASPIK"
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
		"GACTWR_B", "GACTWR_C", "GACTWR_D", "NAOBEL_A", "NAREFN_B", "GAPLUG_G"
	};
	for (char const * k : KEEP) {
		if (up == k) {
			return true;
		}
	}
	if (up.find("FIRE") != std::string::npos || up.find("SMOKE") != std::string::npos || up.find("FLAME") != std::string::npos) {
		return true;
	}
	return false;
}

}	// namespace

bool Building3D::Enabled(void)
{
	if (!Options.Building3D || !Options.HdArtwork) {
		return false;
	}
	if (!GpuTerrain_World_View_Active() || !GpuTerrain_True_Colour_Frame()) {
		return false;
	}
	return GpuMesh_Available();
}

bool Building3D::Stands_In(BuildingClass const & building)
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
	int const stage_idx = GpuMeshBuilding::Health_Stage_Index(float(building.HealthRatio));
	bool used_winter = false;
	std::string const & body_file = entry->Pick_Body(stage_idx, Is_Winter(), used_winter);
	if (body_file.empty()) {
		return false;
	}
	std::string const & night_file = entry->Pick_Night(stage_idx, used_winter);
	return GpuMesh_Has_Building(Make_Mesh_Key(body_file).c_str(), body_file.c_str(), night_file.empty() ? nullptr : night_file.c_str());
}

bool Building3D::Takes_Over(BuildingClass const & building)
{
	if (GpuSprite_Ghost_Open() || !GpuMesh_Has_Room()) {
		return false;
	}
	return Stands_In(building);
}

bool Building3D::Draw(BuildingClass const & building, Point2D const & xy, Rect const & clip)
{
	if (!Takes_Over(building)) {
		return false;
	}
	GpuMeshBuilding::BuildingManifestEntry const * entry = Find_Entry(building);
	if (entry == nullptr) {
		return false;
	}

	Cell const cell = building.PositionCell;
	int const brightness = Map[cell].Display_Object_Brightness() + building.Class->ExtraLight;
	bool const winter = Is_Winter();
	float const night = std::clamp(float(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	float const storm = std::clamp(IonStormClass::Render_Storm_Darkness(), 0.0f, 1.0f);
	bool const abandoned = GpuMeshBuilding::Starts_With_Case_Insensitive(entry->Id, "ABAN");
	bool const powered = building.Is_Powered_On();
	float const night_w = GpuMeshBuilding::Night_Window_Weight(night, storm, abandoned, powered);
	float const fixture_scale = GpuMeshBuilding::Fixture_Scale(entry->Id, night, powered);
	unsigned const pic = GpuMesh_Picture();
	Prune_Tracked(pic);
	unsigned const bid = unsigned(building.Fetch_ID());
	TrackedBuilding & tb = _Tracked[bid];
	tb.Id = GpuMeshBuilding::Base_Building_Id(entry->Id);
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
	tb.FixtureScale = fixture_scale;
	Coord const bc = building.Center_Coord();
	tb.BaseX = float(bc.X);
	tb.BaseY = float(bc.Y);
	tb.BaseZ = float(bc.Z);
	tb.Visible = !Map.Is_Shrouded_Apparent(bc) && (Scen == NULL || !Scen->Special.IsFogOfWar || !building.IsFogged);

	GpuMeshBuilding::BuildingPoseInput const pose_in = Build_Pose_Input(building, *entry, tb, pic);

	if (building.IsRubble) {
		bool const ok = Fill_And_Add_Mesh(entry->Rubble, "", *entry, building, xy, clip, brightness, 0.0f, 0.0f, false, pose_in, -1, false, nullptr);
		if (ok) {
			tb.LastDrawSerial = pic;
			tb.NodeCount = 0;
		}
		return ok;
	}

	int const stage_idx = GpuMeshBuilding::Health_Stage_Index(float(building.HealthRatio));
	bool used_winter = false;
	std::string const & body_file = entry->Pick_Body(stage_idx, winter, used_winter);
	if (body_file.empty()) {
		return false;
	}
	std::string const & night_file = entry->Pick_Night(stage_idx, used_winter);
	// Always pass night_file so the night map loads on initial mesh load even during daytime.
	if (!Fill_And_Add_Mesh(body_file, night_file, *entry, building, xy, clip, brightness, night_w, fixture_scale, true, pose_in, -1, false, &tb)) {
		return false;
	}
	tb.LastDrawSerial = pic;

	// Optional 3D garrison soldier overlay on occupied buildings.
	if (building.Class->CanBeOccupied && entry->GuardSlots > 0 && building.BState != BSTATE_CONSTRUCTION) {
		bool const held = (building.Cargo.How_Many() > 0) || Viewdiag_Garrison_Show();
		if (held && !Map.Is_Shrouded_Apparent(building.Center_Coord()) && (!Scen->Special.IsFogOfWar || !building.IsFogged)) {
			HouseClass const * const ghouse = (Viewdiag_Garrison_Show() && !Viewdiag_Garrison_Owner() && PlayerPtr != NULL) ? PlayerPtr : building.House;
			std::string const & guard_file = entry->Pick_Guard(stage_idx, winter, Is_Nod_House(ghouse));
			if (!guard_file.empty()) {
				int filled = entry->GuardSlots;
				if (!Viewdiag_Garrison_Show()) {
					int const occ = building.Cargo.How_Many();
					int const cap = std::max(building.Max_Occupants(), 1);
					filled = std::clamp(int(std::ceil(float(occ) * float(entry->GuardSlots) / float(cap))), 1, entry->GuardSlots);
				}
				Fill_And_Add_Mesh(guard_file, "", *entry, building, xy, clip, brightness, 0.0f, 1.0f, false, pose_in, filled, true);
			}
		}
	}

	// Optional 3D upgrade plugs (GAPLUG_D/E/F, GAPOWR_B).
	for (int i = 0; i < building.UpgradeLevel && i < BUILDING_UPGRADE_MAX; ++i) {
		GpuMeshBuilding::BuildingManifestEntry const * upg = Find_Upgrade_Entry(building.Upgrades[i]);
		if (upg == nullptr) {
			continue;
		}
		bool uw = false;
		std::string const & ufile = upg->Pick_Body(stage_idx, winter, uw);
		if (!ufile.empty()) {
			GpuMeshBuilding::BuildingPoseInput upg_pose = pose_in;
			Fill_And_Add_Mesh(ufile, "", *upg, building, xy, clip, brightness, night_w, fixture_scale, false, upg_pose, -1, false);
		}
	}

	return true;
}

bool Building3D::Hides_Building_Anim(AnimClass const & anim, BuildingClass const & owner)
{
	if (!Stands_In(owner) || owner.IsRubble) {
		return false;
	}
	GpuMeshBuilding::BuildingManifestEntry const * entry = Find_Entry(owner);
	if (entry == nullptr || !Is_Modeled_Anim_Building(entry->Id)) {
		return false;
	}
	if (anim.Class != NULL && (Is_Excluded_Anim_Name(anim.Class->IniName) || Is_Excluded_Anim_Name(anim.Class->Graphic_Name()))) {
		return false;
	}
	static int const ACTIVE_SLOTS[] = { BANIM_ACTIVE_ONE, BANIM_ACTIVE_TWO, BANIM_ACTIVE_THREE, BANIM_ACTIVE_FOUR };
	for (int const slot : ACTIVE_SLOTS) {
		if (owner.Anims[slot] == &anim) {
			return true;
		}
	}
	std::string const base_id = GpuMeshBuilding::Base_Building_Id(entry->Id);
	if (base_id == "GAFIRE" && owner.Anims[BANIM_SPECIAL_ONE] == &anim) {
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
	return entry != nullptr && (entry->Id == "GAWEAP" || entry->Id == "NAWEAP");
}

bool Building3D::Hides_Voxel_Turret(BuildingClass const & building)
{
	if (!Stands_In(building) || building.IsRubble) {
		return false;
	}
	GpuMeshBuilding::BuildingManifestEntry const * entry = Find_Entry(building);
	return entry != nullptr && entry->Id == "NAPULS";
}

void Building3D::Preload(void)
{
	if (!Enabled()) {
		return;
	}
	Ensure_Manifest();
	bool const winter = Is_Winter();
	for (int i = 0; i < Buildings.Count(); ++i) {
		BuildingClass const * b = Buildings[i];
		if (b == NULL || !b->IsActive || b->IsInLimbo || !Eligible(*b)) {
			continue;
		}
		GpuMeshBuilding::BuildingManifestEntry const * entry = Find_Entry(*b);
		if (entry == nullptr) {
			continue;
		}
		if (b->IsRubble) {
			if (!entry->Rubble.empty()) {
				GpuMesh_Has_Building(Make_Mesh_Key(entry->Rubble).c_str(), entry->Rubble.c_str(), nullptr);
			}
			continue;
		}
		int const stage_idx = GpuMeshBuilding::Health_Stage_Index(float(b->HealthRatio));
		bool used_winter = false;
		std::string const & body = entry->Pick_Body(stage_idx, winter, used_winter);
		if (!body.empty()) {
			std::string const & night_file = entry->Pick_Night(stage_idx, used_winter);
			GpuMesh_Has_Building(Make_Mesh_Key(body).c_str(), body.c_str(), night_file.empty() ? nullptr : night_file.c_str());
		}
		if (b->Class->CanBeOccupied && entry->GuardSlots > 0 && b->BState != BSTATE_CONSTRUCTION) {
			bool const held = (b->Cargo.How_Many() > 0) || Viewdiag_Garrison_Show();
			if (held) {
				HouseClass const * const ghouse = (Viewdiag_Garrison_Show() && !Viewdiag_Garrison_Owner() && PlayerPtr != NULL) ? PlayerPtr : b->House;
				std::string const & guard_file = entry->Pick_Guard(stage_idx, winter, Is_Nod_House(ghouse));
				if (!guard_file.empty()) {
					GpuMesh_Has_Building(Make_Mesh_Key(guard_file).c_str(), guard_file.c_str(), nullptr);
				}
			}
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

void Building3D::Add_Lights(void)
{
	if (!Enabled()) {
		return;
	}
	unsigned const pic = GpuMesh_Picture();
	for (auto const & kv : _Tracked) {
		TrackedBuilding const & tb = kv.second;
		if (!tb.Visible || tb.IsRubble || tb.LastDrawSerial != pic || tb.NodeCount <= 0 || !Has_Node_Vfx_Id(tb.Id)) {
			continue;
		}
		float const t = tb.Anim.VfxTime;
		float const night_mul = 0.55f + 0.45f * tb.NightLevel;
		float const seed = float(tb.IdSeed & 255u) * 0.37f;

		if (tb.Id == "GADEPT") {
			if (tb.Powered && tb.Anim.RepairWork > 0.05f) {
				float const flick = 0.68f + 0.32f * std::sin(t * 29.0f + seed) * std::sin(t * 17.0f + seed * 1.7f);
				Add_Node_Point_Light(tb, tb.Find_Node("lamp"), 0.0f, 0.0f, 0.0f, 260.0f, 0.62f, 0.85f, 1.0f, 0.52f * tb.Anim.RepairWork * flick * night_mul);
			}
		} else if (tb.Id == "GAWEAP") {
			if (tb.Powered) {
				float const s = (0.14f + 0.34f * tb.Anim.DoorOpen) * night_mul;
				Add_Node_Point_Light(tb, tb.Find_Node("arch_door"), 0.0f, 0.0f, 0.0f, 250.0f, 1.0f, 0.68f, 0.28f, s);
			}
		} else if (tb.Id == "NAWEAP") {
			if (tb.Powered) {
				float const s = (0.14f + 0.34f * tb.Anim.DoorOpen) * night_mul;
				Add_Node_Point_Light(tb, tb.Find_Node("door_slat_0"), 0.0f, 0.0f, 0.0f, 250.0f, 1.0f, 0.34f, 0.16f, s);
			}
		} else if (tb.Id == "GAFIRE") {
			if (tb.Powered) {
				float const pulse = 0.82f + 0.18f * std::sin(t * 3.8f + seed);
				Add_Node_Point_Light(tb, tb.Find_Node("dome"), 0.0f, 0.0f, 0.0f, 280.0f, 0.28f, 0.80f, 1.0f, (0.14f + 0.36f * tb.Anim.LiftOpen) * pulse * night_mul);
			}
		} else if (tb.Id == "NAPULS") {
			if (tb.Powered) {
				float const r = tb.Anim.Recoil;
				Add_Node_Point_Light(tb, tb.Find_Node("cannon"), 0.0f, 0.0f, 0.0f, 260.0f + 160.0f * r, 0.46f, 0.56f, 1.0f, (0.14f + 0.56f * r) * night_mul);
			}
		} else if (tb.Id == "NAREFN") {
			if (tb.Powered) {
				float const flick = 0.78f + 0.22f * std::sin(t * 11.3f + seed) * std::cos(t * 7.1f + seed);
				Add_Node_Point_Light(tb, tb.Find_Node("flare_flame"), 0.0f, 0.0f, 0.0f, 340.0f, 1.0f, 0.54f, 0.16f, 0.32f * flick * night_mul);
			}
		} else if (tb.Id == "NAWAST") {
			float const pulse = 0.80f + 0.20f * std::sin(t * 2.4f + seed);
			Add_Node_Point_Light(tb, tb.Find_Node("pit_vapor"), 0.0f, 0.0f, 0.0f, 260.0f, 0.32f, 0.96f, 0.28f, 0.26f * pulse * night_mul);
		} else if (tb.Id == "GAPOWR") {
			if (tb.Powered) {
				float const pulse = 0.78f + 0.22f * std::sin(t * 3.0f + seed);
				Add_Node_Point_Light(tb, tb.Find_Node("turbine_core"), 0.0f, 0.0f, 0.0f, 220.0f, 0.40f, 0.86f, 1.0f, 0.18f * pulse * night_mul);
			}
		} else if (tb.Id == "NAPOWR" || tb.Id == "NAAPWR") {
			if (tb.Powered) {
				float const pulse = 0.78f + 0.22f * std::sin(t * 3.0f + seed);
				Add_Node_Point_Light(tb, tb.Find_Node("reactor_core"), 0.0f, 0.0f, 0.0f, 230.0f, 0.30f, 0.92f, 0.56f, 0.18f * pulse * night_mul);
			}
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
		if (!tb.Visible || tb.IsRubble || tb.LastDrawSerial != pic || tb.NodeCount <= 0 || !Has_Node_Vfx_Id(tb.Id)) {
			continue;
		}
		float const t = tb.Anim.VfxTime;
		float const seed = float(tb.IdSeed & 255u) * 0.43f;
		float sx = 0.0f, sy = 0.0f, zk = 0.0f;

		if (tb.Id == "GADEPT") {
			int const idx = tb.Find_Node("lamp");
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
				int const di = tb.Find_Node("arch_door");
				if (di >= 0 && tb.Anim.DoorOpen > 0.05f) {
					GpuMeshBuilding::Project_Node_Offset(tb.World[di], 0.0f, 0.0f, 0.0f, tb.DrawX, tb.DrawY, tb.ZAdjust, sx, sy, zk);
					GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, sx, sy + 2.0f, 15.0f, 9.0f, 2.0f, 1.0f, 0.70f, 0.30f, 0.22f * tb.Anim.DoorOpen, zk - 6.0f);
				}
				float const strobe = std::pow(0.5f + 0.5f * std::sin(t * 4.2f + seed), 4.0f);
				for (char const * fn : { "fan_l", "fan_r" }) {
					int const fi = tb.Find_Node(fn);
					if (fi >= 0) {
						GpuMeshBuilding::Project_Node_Offset(tb.World[fi], 0.0f, 0.0f, 0.0f, tb.DrawX, tb.DrawY, tb.ZAdjust, sx, sy, zk);
						GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, sx, sy - 2.0f, 4.5f, 4.5f, 2.2f, 1.0f, 0.72f, 0.22f, 0.28f * strobe * tb.FixtureScale, zk - 6.0f);
					}
				}
			}
		} else if (tb.Id == "NAWEAP") {
			if (tb.Powered) {
				int const di = tb.Find_Node("door_slat_0");
				if (di >= 0 && tb.Anim.DoorOpen > 0.05f) {
					GpuMeshBuilding::Project_Node_Offset(tb.World[di], 0.0f, 0.0f, 0.0f, tb.DrawX, tb.DrawY, tb.ZAdjust, sx, sy, zk);
					GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, sx, sy + 2.0f, 14.0f, 8.0f, 2.0f, 1.0f, 0.32f, 0.14f, 0.24f * tb.Anim.DoorOpen, zk - 6.0f);
				}
				int const vi = tb.Find_Node("vent_rotor");
				if (vi >= 0) {
					float const strobe = std::pow(0.5f + 0.5f * std::sin(t * 4.8f + seed), 4.0f);
					GpuMeshBuilding::Project_Node_Offset(tb.World[vi], 0.0f, 0.0f, 0.0f, tb.DrawX, tb.DrawY, tb.ZAdjust, sx, sy, zk);
					GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, sx, sy - 2.0f, 4.5f, 4.5f, 2.2f, 1.0f, 0.20f, 0.12f, 0.30f * strobe * tb.FixtureScale, zk - 6.0f);
				}
			}
		} else if (tb.Id == "GAFIRE") {
			int const di = tb.Find_Node("dome");
			if (tb.Powered && tb.Anim.LiftOpen > 0.35f && di >= 0) {
				GpuMeshBuilding::Project_Node_Offset(tb.World[di], 0.0f, 0.0f, 0.0f, tb.DrawX, tb.DrawY, tb.ZAdjust, sx, sy, zk);
				float const k = (tb.Anim.LiftOpen - 0.35f) / 0.65f;
				float const z = zk - 6.0f;
				float const pulse = 0.78f + 0.22f * std::sin(t * 6.0f + seed);
				GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, sx, sy, 14.0f, 10.0f, 2.0f, 0.28f, 0.84f, 1.0f, 0.26f * k * pulse, z);
				float const rp = GpuMeshBuilding::Frac(t * 0.85f + seed * 0.1f);
				GpuPost_Fx_Ring(GPU_FX_WORLD, GPU_FX_ADD, sx, sy, 10.0f + 16.0f * rp, (10.0f + 16.0f * rp) * 0.52f, 0.78f, 0.18f, true, 0.42f, 0.90f, 1.0f, 0.28f * k * (1.0f - rp), z);
				unsigned const step = unsigned(t * 14.0f);
				for (int a = 0; a < 2; ++a) {
					float const ang0 = Hash01(tb.IdSeed, step * 5u + unsigned(a) * 2u) * GpuMeshBuilding::TAU_F;
					float const ang1 = ang0 + 0.9f + 0.6f * Hash01(tb.IdSeed, step * 5u + unsigned(a) * 2u + 1u);
					GpuPost_Fx_Line(GPU_FX_WORLD, GPU_FX_ADD,
						sx + std::cos(ang0) * 7.0f, sy + std::sin(ang0) * 4.0f,
						sx + std::cos(ang1) * 11.0f, sy + std::sin(ang1) * 6.0f,
						0.65f, 0.68f, 0.96f, 1.0f, 0.48f * k, 0.24f * k, z, z);
				}
			}
		} else if (tb.Id == "NAPULS") {
			int const ci = tb.Find_Node("cannon");
			if (tb.Powered && ci >= 0) {
				GpuMeshBuilding::Project_Node_Offset(tb.World[ci], 0.0f, 0.0f, 0.0f, tb.DrawX, tb.DrawY, tb.ZAdjust, sx, sy, zk);
				float const r = tb.Anim.Recoil;
				float const z = zk - 6.0f;
				float const charge = 0.12f + 0.06f * std::sin(t * 5.0f + seed) + 0.44f * r;
				GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, sx, sy, 9.0f + 6.0f * r, 8.0f + 5.0f * r, 2.0f, 0.46f, 0.58f, 1.0f, charge, z);
				if (r > 0.05f) {
					float const rad = 10.0f + (1.0f - r) * 32.0f;
					GpuPost_Fx_Ring(GPU_FX_WORLD, GPU_FX_ADD, sx, sy, rad, rad * 0.55f, 0.80f, 0.18f, true, 0.58f, 0.70f, 1.0f, 0.52f * r, z);
				}
			}
		} else if (tb.Id == "NAREFN") {
			int const fi = tb.Find_Node("flare_flame");
			if (tb.Powered && fi >= 0) {
				GpuMeshBuilding::Project_Node_Offset(tb.World[fi], 0.0f, 0.0f, 0.0f, tb.DrawX, tb.DrawY, tb.ZAdjust, sx, sy, zk);
				float const z = zk - 6.0f;
				float const flick = 0.80f + 0.20f * std::sin(t * 13.7f + seed);
				GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, sx, sy - 3.0f, 7.5f, 11.5f, 1.9f, 1.0f, 0.58f, 0.18f, 0.34f * flick, z);
				GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, sx, sy - 2.0f, 3.8f, 5.5f, 2.2f, 1.0f, 0.90f, 0.52f, 0.42f * flick, z);
				if (heat_ok) {
					GpuPost_Fx_Scene_Heat(sx, sy - 11.0f, 12.0f, 18.0f, 1.15f, 3.8f, t, seed, z);
				}
			}
		} else if (tb.Id == "NAWAST") {
			int const pi = tb.Find_Node("pit_vapor");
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
			for (char const * ln : { "lamp_left", "lamp_right" }) {
				int const li = tb.Find_Node(ln);
				if (li >= 0 && tb.FixtureScale > 0.05f) {
					GpuMeshBuilding::Project_Node_Offset(tb.World[li], 0.0f, 0.0f, 0.0f, tb.DrawX, tb.DrawY, tb.ZAdjust, sx, sy, zk);
					GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, sx, sy, 5.5f, 4.5f, 2.2f, 1.0f, 0.72f, 0.22f, 0.22f * tb.FixtureScale, zk - 6.0f);
				}
			}
		} else if (tb.Id == "GAPOWR") {
			int const ci = tb.Find_Node("turbine_core");
			if (tb.Powered && ci >= 0) {
				GpuMeshBuilding::Project_Node_Offset(tb.World[ci], 0.0f, 0.0f, 0.0f, tb.DrawX, tb.DrawY, tb.ZAdjust, sx, sy, zk);
				float const pulse = 0.5f + 0.5f * std::sin(t * 3.2f + seed);
				GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, sx, sy, 9.5f, 7.5f, 2.0f, 0.36f, 0.84f, 1.0f, 0.10f + 0.07f * pulse, zk - 6.0f);
			}
		} else if (tb.Id == "NAPOWR" || tb.Id == "NAAPWR") {
			static constexpr char const * CORES[] = { "reactor_core", "aux_core_1", "aux_core_2" };
			if (tb.Powered) {
				float const pulse = 0.5f + 0.5f * std::sin(t * 3.2f + seed);
				for (char const * cn : CORES) {
					int const ci = tb.Find_Node(cn);
					if (ci >= 0) {
						GpuMeshBuilding::Project_Node_Offset(tb.World[ci], 0.0f, 0.0f, 0.0f, tb.DrawX, tb.DrawY, tb.ZAdjust, sx, sy, zk);
						float const sz = (cn[0] == 'r') ? 9.5f : 6.0f;
						GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, sx, sy, sz, sz * 0.78f, 2.0f, 0.28f, 0.94f, 0.56f, 0.09f + 0.07f * pulse, zk - 6.0f);
					}
				}
			}
		}
	}
}

void Building3D::Clear(void)
{
	// Keep manifest loaded across matches; clear transient per-building animation snapshots.
	_Tracked.clear();
}
