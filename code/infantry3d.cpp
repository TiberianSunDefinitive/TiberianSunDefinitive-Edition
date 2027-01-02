/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "actionspot.h"
#include "infantry3d.h"
#include "gpucrowds.h"
#include "simcrowd.h"

#include "_map.h"
#include "_rect.h"
#include "_tactica.h"
#include "bullettype.h"
#include "cell.h"
#include "cloak.h"
#include "crowdmath.h"
#include "globals.h"
#include "goptions.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "barracksdoor.h"
#include "building3d.h"
#include "carrierwalk.h"
#include "handstairs.h"
#include "horde.h"
#include "house.h"
#include "foundrylogic.h"
#include "houstype.h"
#include "hullground.h"
#include "idleanim.h"
#include "infantry.h"
#include "infantryanim.h"
#include "infantryanim3d.h"
#include "infantryframes.h"
#include "infatype.h"
#include "lightcon.h"
#include "missionpreload.h"
#include "renderinterp.h"
#include "scheme.h"
#include "shaderfx.h"
#include "soldieract.h"
#include "spawner.h"
#include "spraynozzle.h"
#include "spritefx.h"
#include "taction.h"
#include "tactical.h"
#include "taskforc.h"
#include "tc_engine_glue.h"
#include "teamtype.h"
#include "vehicle3d.h"
#include "voxel.h"
#include "walkfeet.h"
#include "weapon.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace Infantry3D {
namespace {
using namespace GpuMeshPose;
constexpr DoType actions[] = {
	DO_STAND_READY, DO_STAND_GUARD, DO_PRONE, DO_WALK, DO_FIRE_WEAPON, DO_LIE_DOWN, DO_CRAWL, DO_GET_UP,
	DO_FIRE_PRONE, DO_IDLE1, DO_IDLE2, DO_GUN_DEATH, DO_EXPLOSION_DEATH, DO_EXPLOSION2_DEATH, DO_GRENADE_DEATH,
	DO_FIRE_DEATH, DO_HOVER, DO_FLY, DO_TUMBLE, DO_FIREFLY, DO_STRUGGLE
};
static_assert([] {
	if (std::size(actions) != DO_COUNT || DO_COUNT != IA_STRUGGLE + 1) return false;
	for (int i = 0; i < DO_COUNT; ++i) if (actions[i] != i) return false;
	return true;
}());
static_assert(int(IN_HEAD) == int(INS_HEAD));

// The lamp over his brow, ahead of the joint of his head and above it, mesh units.
constexpr float LAMP_AHEAD = 1.9f;
constexpr float LAMP_UP = 2.0f;
constexpr float LEPTONS_PER_UNIT = 256.0f / 33.9411255f;
constexpr unsigned SHOWN_LATELY = 8;	// Pictures.
constexpr int FEET_REACH = 96;			// Leptons, from his place to where a foot may come down.

struct Motion {
	unsigned Last = 0;			// The picture he was last asked for in,
	unsigned Drawn = 0;			// and the last one he was drawn in.
	double LastWall = 0.0;
	double LastPlay = 0.0;		// Of Play_Ms.
	int Shot = -100;
	float Yaw = 0.0f;
	float Aim = 0.0f;
	float Glance = 0.0f;
	float UmbrellaWeight = 0.0f;
	float Move = 0.0f;
	float LastPhase = 0.0f;
	bool Started = false;
	bool Flame = false;
	bool HasPose = false;
	InfantryAnim3D::Pose ShownPose;
	CrowdMath::WalkCycleState Cycles;	// Of the walk, for one who is drawn by the tick or as a passerby.
	SoldierAct::Look Look;
	bool HasSpray = false;
	float Spray[2] = {};		// Of Spray_Offset.
	unsigned Lit = ~0u;			// The picture the lamp was last measured in,
	float Lamp[3] = {};			// where it was then, mesh units from his draw point,
	float LampYaw = 0.0f;		// where he looked,
	float DrawX = 0.0f;			// and his tactical draw point in that picture.
	float DrawY = 0.0f;
	unsigned Packed = ~0u;		// The picture his pack was last drawn in,
	PackShown Pack;				// and how it hung there.
};

std::unordered_map<std::uint32_t, Motion> motions;
std::unordered_map<std::string, Ragdoll::Shape> shapes;		// By the model's name, for the bodies of the dead.

// Fixed flat-slot Motion storage indexed by deterministic SimCrowd/GpuCrowds slot (RenderJobs Stage 2.1 MT unlock).
struct PasserbySlot {
	std::uint32_t OwnerID = 0u;
	Motion State;
};
std::array<PasserbySlot, PASSERBY_SLOTS> passerby_slots{};

void Sweep(void)
{
	static unsigned swept = 0;
	unsigned const picture = GpuMesh_Picture();
	if (picture - swept >= 64) {
		auto const is_gone = [picture](auto const & item) { return picture - item.second.Last > 120; };
		std::erase_if(motions, is_gone);
		swept = picture;
	}
}

Motion & State(InfantryClass const & unit)
{
	Sweep();
	return motions[std::uint32_t(unit.Fetch_ID())];
}

char const * Model(InfantryTypeClass const & type, bool nod)
{
	if (!_stricmp(type.IniName, "E1")) return nod ? "E1NOD" : "E1GDI";
	if (!_stricmp(type.IniName, "ENGINEER")) return nod ? "ENGINEERNOD" : "ENGINEERGDI";
	// Lock-free, allocation-free resolution matching InfantryFrames::Sheet_Of() verbatim (Stage 2.1 MT safe).
	// The original art lends four pictures to other characters; every alias returns a static literal,
	// and all other types return type.Graphic_Name() directly without mutating any static container.
	char const * const pic = type.Graphic_Name();
	if (pic == nullptr) return "";
	auto const starts_ci = [](char const * text, char const * prefix) -> bool {
		if (text == nullptr || prefix == nullptr) return false;
		while (*prefix != '\0') {
			if (*text == '\0') return false;
			if (std::toupper(static_cast<unsigned char>(*text++)) != std::toupper(static_cast<unsigned char>(*prefix++))) {
				return false;
			}
		}
		return true;
	};
	char const * const full = type.Full_Name();
	if (!_stricmp(pic, "SLAV")) {
		if (!_stricmp(type.Name(), "SLAV") && starts_ci(full, "SLAVI")) return pic;
		struct Part { char const * Name; char const * Stem; };
		static constexpr Part PARTS[] = {
			{ "RIOT", "RIOT" },
			{ "COMMANDER", "MICHAEL" },
			{ "CAPTURED COMMANDER", "CMDNOD" },
			{ "HASSAN", "HASSAN" },
			{ "TOXIN", "TOXIN" },
			{ "PRIEST", "PRIEST" },
		};
		for (Part const & part : PARTS) {
			if (starts_ci(full, part.Name)) return part.Stem;
		}
		return "ELITE";
	}
	if (!_stricmp(pic, "MUTANT") && starts_ci(full, "JAKE")) return "JAKE";
	if (!_stricmp(pic, "CIV2") && starts_ci(full, "MORTIMER")) return "MORTIMER";
	if (!_stricmp(pic, "CIV3") && !_stricmp(type.Name(), "CTECH") && !starts_ci(full, "BELIEVER")) {
		return nod ? "TECHNOD" : "TECHGDI";
	}
	return pic;
}

char const * Model(InfantryTypeClass const & type, InfantryClass const & unit, HouseClass const * shown)
{
	return Model(type, ProductionFaction::Nod_Look(shown == unit.House ? unit.ActLike : HOUSE_NONE, shown));
}

bool Crawls_Without_Legs(InfantryTypeClass const & type)
{
	return !_stricmp(type.IniName, "CYBORG") || !_stricmp(type.IniName, "CYC2");
}

bool Lacks_Legs(InfantryClass const & unit, InfantryTypeClass const & type)
{
	return unit.Is_Legless() && (!_stricmp(type.IniName, "CYBORG") || !_stricmp(type.IniName, "CYC2"));
}

DoType Known_Action(DoType doing, bool legless)
{
	if (doing == DO_NOTHING || doing < DO_FIRST || doing >= DO_COUNT) doing = DO_STAND_READY;
	return (legless && (doing == DO_STAND_READY || doing == DO_STAND_GUARD)) ? DO_PRONE : doing;
}

// Milliseconds of play up to this picture, latched once per picture (MT-safe & SimLint-clean for Stage 2.1).
std::mutex play_clock_mutex;
WalkClock play_clock;
unsigned play_clock_last = ~0u;
double play_clock_ms = 0.0;

double Play_Ms(void)
{
	unsigned const cur = GpuMesh_Picture();
	std::lock_guard<std::mutex> lock(play_clock_mutex);
	if (play_clock_last != cur) {
		play_clock_ms += play_clock.Step(Spawner_Render_Clock_Ms(), RenderInterp::Game_Seconds());
		play_clock_last = cur;
	}
	return play_clock_ms;
}

// Smoothly blends only the right-arm chain from act.Figure toward an upright umbrella-shaft grip
// sampled from IA_READY in chest/torso local space, eliminating horizontal forward sticking,
// walk arm-swing stacking, DO_IDLE1/DO_IDLE2 shoulder hyper-extension, and rain-toggle snapping.
void Apply_Umbrella_Grip(InfantryAnim3D::ClipSet const & clips, InfantryAnim3D::Pose & figure, float weight)
{
	float const w = std::clamp(weight, 0.0f, 1.0f);
	if (w <= 0.001f) {
		return;
	}
	bool const skinned = clips.IsSkinned && figure.NodeCount == INS_COUNT;
	bool const rigid = !clips.IsSkinned && figure.NodeCount == IN_COUNT;
	if (!skinned && !rigid) {
		return;
	}

	InfantryAnim3D::Pose umb;
	InfantryAnim3D::Sample_Clip(clips, IA_READY, 0.0f, umb);
	if (umb.NodeCount != figure.NodeCount) {
		return;
	}

	if (skinned) {
		// Elbow bent naturally beside torso; hand raised upright under canopy spindle (~X=+1.9, Y=-2.5, Z=+19.2).
		SoldierAct::Turn_Chain(umb, INS_UARM_R, 0.22f, -0.78f, 0.14f,
			{ INS_UARM_R, INS_FARM_R, INS_HAND_R, INS_FING_R });
		SoldierAct::Turn_Chain(umb, INS_FARM_R, 0.0f, -2.65f, 0.10f,
			{ INS_FARM_R, INS_HAND_R, INS_FING_R });
		SoldierAct::Turn_Chain(umb, INS_HAND_R, 0.0f, 0.22f, 0.0f,
			{ INS_HAND_R, INS_FING_R });
	} else {
		SoldierAct::Turn_Chain(umb, IN_UARM_R, 0.20f, -0.76f, 0.14f,
			{ IN_UARM_R, IN_FARM_R });
		SoldierAct::Turn_Chain(umb, IN_FARM_R, 0.0f, -2.60f, 0.10f,
			{ IN_FARM_R });
	}

	auto const local_of = [](InfantryAnim3D::Pose const & p, int parent, int child) -> InfantryAnim3D::NodePose {
		InfantryAnim3D::NodePose const & par = p.Nodes[parent];
		InfantryAnim3D::NodePose const & ch = p.Nodes[child];
		float const inv_q[4] = { -par.Q[0], -par.Q[1], -par.Q[2], par.Q[3] };
		float const diff[3] = { ch.T[0] - par.T[0], ch.T[1] - par.T[1], ch.T[2] - par.T[2] };
		InfantryAnim3D::NodePose rel;
		SoldierAct::Times(inv_q, ch.Q, rel.Q);
		InfantryAnim3D::Normalize_Quat(rel.Q);
		SoldierAct::Turned_By(inv_q, diff, rel.T);
		return rel;
	};

	static constexpr int CHAIN_SKIN[4] = { INS_UARM_R, INS_FARM_R, INS_HAND_R, INS_FING_R };
	static constexpr int PARENTS_SKIN[4] = { INS_CHEST, INS_UARM_R, INS_FARM_R, INS_HAND_R };
	static constexpr int CHAIN_RIGID[2] = { IN_UARM_R, IN_FARM_R };
	static constexpr int PARENTS_RIGID[2] = { IN_TORSO, IN_UARM_R };

	int const * const chain = skinned ? CHAIN_SKIN : CHAIN_RIGID;
	int const * const parents = skinned ? PARENTS_SKIN : PARENTS_RIGID;
	int const chain_len = skinned ? 4 : 2;

	InfantryAnim3D::NodePose cur_rel[4];
	InfantryAnim3D::NodePose tgt_rel[4];
	for (int i = 0; i < chain_len; ++i) {
		int const p = parents[i];
		int const c = chain[i];
		if ((((figure.HideMask | umb.HideMask) >> p) & 1u) != 0u
			|| (((figure.HideMask | umb.HideMask) >> c) & 1u) != 0u) {
			return;
		}
		cur_rel[i] = local_of(figure, p, c);
		tgt_rel[i] = local_of(umb, p, c);
	}

	for (int i = 0; i < chain_len; ++i) {
		int const p = parents[i];
		int const c = chain[i];
		InfantryAnim3D::NodePose rel;
		InfantryAnim3D::Slerp_Quat(cur_rel[i].Q, tgt_rel[i].Q, w, rel.Q);
		for (int k = 0; k < 3; ++k) {
			rel.T[k] = std::lerp(cur_rel[i].T[k], tgt_rel[i].T[k], w);
		}
		InfantryAnim3D::NodePose const & par = figure.Nodes[p];
		InfantryAnim3D::NodePose & dst = figure.Nodes[c];
		SoldierAct::Times(par.Q, rel.Q, dst.Q);
		InfantryAnim3D::Normalize_Quat(dst.Q);
		float off[3];
		SoldierAct::Turned_By(par.Q, rel.T, off);
		for (int k = 0; k < 3; ++k) {
			dst.T[k] = par.T[k] + off[k];
		}
	}
}

// How high he aims at this target: geometric elevation for direct-fire weapons, clamped forward pitch for lobbers.
double Aims_Up(InfantryClass const & unit, AbstractClass const * target)
{
	if (target == NULL) return 0.0;
	int const slot = unit.What_Weapon_Should_I_Use(const_cast<AbstractClass *>(target));
	WeaponDataStruct const * const wdata = unit.Get_Class_Weapon_Data(slot);
	WeaponTypeClass const * const weapon = (wdata != NULL && wdata->Weapon != NULL) ? wdata->Weapon : unit.PrimaryWeapon;
	bool const arcing = weapon != NULL && weapon->Bullet != NULL && weapon->Bullet->IsArcing;

	Coord const from = unit.Center_Coord();
	Coord const to = target->Center_Coord();
	double const dx = std::hypot(double(to.X - from.X), double(to.Y - from.Y));
	InfantryTypeClass const * const shown = unit.Shown_Class();
	bool const low = unit.IsProne || (shown != NULL && Lacks_Legs(unit, *shown));
	double const shooter_z = double(from.Z) + (low ? 20.0 : 85.0);
	double target_z = double(to.Z) + 20.0;
	if (target->What_Am_I() == RTTI_INFANTRY) {
		auto const * const other = static_cast<InfantryClass const *>(target);
		target_z = double(to.Z) + (other->IsProne ? 20.0 : 85.0);
	} else if (target->In_Air()) {
		target_z = double(to.Z);
	} else if (target->As_ObjectClass() != NULL) {
		target_z = double(to.Z) + 85.0;
	}
	double const sim_pitch = std::remainder(VoxelFacing::Exact_Radian(unit.BarrelPitch.Desired()), 2.0 * SoldierFeet::PI);
	return SoldierAct::Aim_Elevation(dx, target_z - shooter_z, arcing, sim_pitch);
}

// A shot with a flame at the muzzle: no cure, no beam, no fire and nothing that is thrown.
bool Burns(WeaponTypeClass const & weapon)
{
	return weapon.Attack > 0 && !weapon.UseFireParticles && !weapon.IsLaser && !weapon.IsSonic && !weapon.IsElectric
		&& (weapon.Bullet == NULL || !weapon.Bullet->IsArcing);
}

// How he was drawn by the clips of his model in one of the last pictures; null when he was not.
SoldierAct::Look const * Shown_Lately(InfantryClass const & unit, InfantryAnim3D::ClipSet const * & clips)
{
	auto const found = motions.find(std::uint32_t(unit.Fetch_ID()));
	auto const * const type = unit.Shown_Class();
	auto const * const house = unit.Shown_House();
	if (found == motions.end() || !found->second.Look.Has || GpuMesh_Picture() - found->second.Drawn > SHOWN_LATELY || !type || !house) return nullptr;
	clips = GpuMesh_Infantry_Clips(Model(*type, unit, house));
	return (clips != nullptr && clips == found->second.Look.Clips) ? &found->second.Look : nullptr;
}

// Where he is drawn on the map and where he comes to stand, for his feet. Returns how high he is drawn there, leptons.
double Find_Place(InfantryClass const & unit, SoldierFeet::Ask & feet)
{
	Coord const at = unit.Center_Coord();
	Coord drawn = at;
	RenderInterp::Lerp(&unit, drawn);
	float rest_x, rest_y;
	Vehicle3D::Foot_Shift(drawn, 0.0f, Point2D(0, 0), RenderInterp::DrawRestX, RenderInterp::DrawRestY, rest_x, rest_y);
	feet.X = double(drawn.X) / LEPTONS_PER_UNIT - rest_x;
	feet.Y = -double(drawn.Y) / LEPTONS_PER_UNIT - rest_y;
	feet.EndX = feet.X + double(at.X - drawn.X) / LEPTONS_PER_UNIT;
	feet.EndY = feet.Y - double(at.Y - drawn.Y) / LEPTONS_PER_UNIT;
	bool const in_tube = unit.CurrentTube != -1;
	feet.Level = in_tube || unit.IsOnBridge || HullGround::Is_Level(drawn, FEET_REACH);
	return in_tube ? double(drawn.Z) : (double(drawn.Z) + HullGround::Lift(unit, drawn));
}

// The light a sprite of these house colours would have here, the colours themselves and the hour's shadow.
void Set_Colours(GpuMeshInstance & inst, LightConvertClass const & drawer, int brightness)
{
	bool const ion = drawer.UseIonLighting;
	float const level = std::clamp(float(brightness) / 1000.0f, 0.0f, 2.0f);
	inst.Light[0] = level * float(ion ? drawer.IonRedTint : drawer.NormalRedTint) / 1000.0f;
	inst.Light[1] = level * float(ion ? drawer.IonGreenTint : drawer.NormalGreenTint) / 1000.0f;
	inst.Light[2] = level * float(ion ? drawer.IonBlueTint : drawer.NormalBlueTint) / 1000.0f;
	for (int c = 0; c < 3; ++c) {
		for (int i = 0; i < 16; ++i) inst.HouseRamp[i][c] = float(drawer.TcLighting.ramp[i][c]) / 255.0f;
	}
	float stretch, snow_day;
	GpuSprite_Get_Painted_Shadow(inst.ShadowDark, stretch, snow_day);
}

bool Can_Draw(void)
{
	return Options.HdArtwork && Tc32_Is_Shown() && GpuSprite_Skip_Cpu && GpuTerrain_World_View_Active()
		&& GpuMesh_Available() && GpuMesh_Has_Room();
}
}

void Begin_Frame(void)
{
	(void)Play_Ms();
}

void Forget(int id)
{
	motions.erase(static_cast<std::uint32_t>(id));
}

void Clear(void)
{
	motions.clear();
	passerby_slots = {};
	shapes.clear();
	std::lock_guard<std::mutex> lock(play_clock_mutex);
	play_clock = WalkClock();
	play_clock_last = ~0u;
	play_clock_ms = 0.0;
}

bool Has_Resident_Model(InfantryClass const & unit)
{
	if (!Options.HdArtwork || !GpuMesh_Available() || !unit.Class || unit.Class->IsDoggie) return false;
	auto const * type = unit.Shown_Class();
	auto const * house = unit.Shown_House();
	if (!type || !house || type->IsDoggie) return false;
	return GpuMesh_Infantry_Resident(Model(*type, unit, house));
}

bool Is_Coming(InfantryClass const & unit)
{
	if (!Can_Draw()
		|| !HiddenOutlineLogic::Allows_Tunnel_3D(unit.CurrentTube != -1, GpuSprite_Hidden_Outline_Open())
		|| unit.Doing == DO_STRUGGLE || !unit.Class || unit.Class->IsDoggie) return false;
	auto const * type = unit.Shown_Class();
	auto const * house = unit.Shown_House();
	return type && house && !type->IsDoggie && GpuMesh_Is_Coming((std::string("INF_") + Model(*type, unit, house)).c_str());
}

void Preload_Scenario(void)
{
	if (!Options.HdArtwork || !GpuMesh_Available()) return;
	for (int i = 0; i < Infantry.Count(); ++i) {
		InfantryClass const * unit = Infantry[i];
		if (!unit || !unit->IsActive || !unit->Class) continue;
		auto const * type = unit->Shown_Class();
		auto const * house = unit->Shown_House();
		if (type && house) GpuMesh_Has_Infantry(Model(*type, *unit, house));
	}
	for (char const * name : { "E1GDI", "E1NOD", "E2", "E3", "ENGINEER", "NENG", "MEDIC", "JUMPJET",
			"WEEDGUY", "CYBORG", "CYC2", "GHOST", "ENGINEERGDI", "ENGINEERNOD" }) {
		GpuMesh_Has_Infantry(name);
	}
	std::unordered_set<MissionPreload::TypeSideKey, MissionPreload::TypeSideHash> action_teams;
	for (int i = 0; i < Actions.Count(); ++i) {
		if (Actions[i] != nullptr && Actions[i]->Team != nullptr) {
			MissionPreload::Mark_Seen(action_teams, Actions[i]->Team);
		}
	}
	std::unordered_set<MissionPreload::TypeSideKey, MissionPreload::TypeSideHash> seen;
	for (int i = 0; i < TeamTypes.Count(); ++i) {
		TeamTypeClass const * const tt = TeamTypes[i];
		if (tt == nullptr || tt->TaskForce == nullptr) continue;
		if (!MissionPreload::Should_Preload_Team(tt->Scope == SCOPE_LOCAL, action_teams.count({ reinterpret_cast<std::uint64_t>(tt), false }) != 0)) continue;
		bool const house_known = tt->House != nullptr && tt->House->Class != nullptr;
		bool const house_is_nod = house_known && (tt->House->Class->Side == SIDE_NOD || tt->House->Class->House == HOUSE_BAD || tt->House->ActLike == HOUSE_BAD);
		TaskForceClass const & tf = *tt->TaskForce;
		for (int m = 0; m < tf.ClassCount && m < MAX_TEAM_CLASSCOUNT; ++m) {
			TechnoTypeClass const * const tech = tf.Members[m].Class;
			if (tech == nullptr || tech->RTTI != RTTI_INFANTRYTYPE) continue;
			auto const * const itype = static_cast<InfantryTypeClass const *>(tech);
			if (itype->IsDoggie) continue;
			for (bool const want_nod : { false, true }) {
				if (!MissionPreload::Should_Preload_Infantry_Side(house_known ? 1 : 0, house_is_nod, want_nod)) continue;
				if (!MissionPreload::Mark_Seen(seen, itype, want_nod)) continue;
				GpuMesh_Has_Infantry(Model(*itype, want_nod));
			}
		}
	}
	SimCrowd::Preload_Models();
	GpuCrowds::Preload_Models();
}

bool Has_Model(InfantryTypeClass const & type)
{
	if (!Options.HdArtwork || !GpuMesh_Available() || type.IsDoggie || type.DoControls == nullptr) return false;
	char const * const name = Model(type, false);
	return GpuMesh_Has_Infantry(name) && GpuMesh_Infantry_Clips(name) != nullptr;
}

bool Draw_Passerby(Passerby const & who)
{
	if (who.Type == nullptr || who.Colours == nullptr || !Can_Draw() || !Has_Model(*who.Type)) return false;
	char const * const name = Model(*who.Type, false);
	InfantryAnim3D::ClipSet const & clips = *GpuMesh_Infantry_Clips(name);
	GpuMeshInstance inst;
	if (std::snprintf(inst.Name, sizeof(inst.Name), "INF_%s", name) >= int(sizeof(inst.Name))) return false;

	// He is placed to the part of a pixel: from the corner of his cell, which lies on whole ones.
	double const cell_x = std::floor(who.X);
	double const cell_y = std::floor(who.Y);
	Point2D corner;
	TacticalMap->Coord_To_Pixel(Coord(int(cell_x) * CELL_LEPTON_W, int(cell_y) * CELL_LEPTON_H, who.Z), corner);
	double const in_x = who.X - cell_x;
	double const in_y = who.Y - cell_y;
	inst.DrawX = float(corner.X + (in_x - in_y) * (ISO_TILE_PIXEL_W / 2));
	inst.DrawY = float(corner.Y + (in_x + in_y) * (ISO_TILE_PIXEL_H / 2));
	inst.ClipX1 = TacticalRect.Width;
	inst.ClipY1 = TacticalRect.Height;
	inst.ZAdjust = -Tactical::Z_Lepton_To_Pixel(who.Z) - 2;
	inst.SteppedDepthKey = float(0x8000 + inst.ZAdjust) - inst.DrawY;
	Set_Colours(inst, *who.Colours, who.Brightness);
	inst.LodDither = who.Shown < 1.0f ? std::max(who.Shown, 0.002f) : 0.0f;
	inst.CastShadow = true;
	Coord const at(int(who.X * CELL_LEPTON_W), int(who.Y * CELL_LEPTON_H), who.GroundZ);
	Vehicle3D::Stand_On(at, false, inst);
	bool const stands = who.Z - who.GroundZ <= 2;
	if (stands) {
		Vehicle3D::Ground_Normal(at, false, false, inst.Ground);
		if (inst.Ground[2] < 0.9999f) {
			inst.GroundShadow = true;
			inst.ShadowX = inst.DrawX;
			inst.ShadowY = inst.DrawY;
			inst.ShadowZAdjust = inst.ZAdjust;
		}
	} else {
		inst.ShadowDrop = float(who.Z - who.GroundZ) * float(LEVEL_PIXEL_H_1) / float(LEVEL_LEPTON_H);
	}

	int const slot_idx = (who.SlotIndex >= 0 && who.SlotIndex < PASSERBY_SLOTS)
		? who.SlotIndex
		: (384 + static_cast<int>(who.ID & 127u));
	PasserbySlot & entry = passerby_slots[static_cast<size_t>(slot_idx)];
	Motion & state = entry.State;
	unsigned const picture = GpuMesh_Picture();
	bool const anew = !state.Started || entry.OwnerID != who.ID || picture - state.Drawn > SHOWN_LATELY;
	if (anew) {
		state = Motion();
		state.Started = true;
		entry.OwnerID = who.ID;
	}
	state.Last = state.Drawn = picture;

	double const yaw = std::atan2(-who.FacingY, who.FacingX);
	int const count = std::max(1, int(who.Type->DoControls[who.Doing].Count));
	bool const goes = SoldierAct::Goes(who.Doing);
	double const cycles = CrowdMath::Walk_Cycles(state.Cycles, who.Cycles, goes, anew, !who.UnwrappedCycles);
	double const play = Play_Ms();
	SoldierAct::Seen seen;
	seen.Dt = anew ? 0.0 : (play - state.LastPlay) / 1000.0;
	state.LastPlay = play;
	seen.Doing = seen.Next = who.Doing;
	seen.Stage = who.Done >= 0.0 ? std::min(who.Done, 0.9999) * count : (who.Cycles - std::floor(who.Cycles)) * count;
	seen.Count = count;
	seen.Place = InfantryFrames::Own_Place(int(who.ID & 0x7FFFFFFFu));
	seen.Gait = InfantryAnim3D::Gait_For(name, who.ID, who.Type->IsCivilian, who.Type->IsCyborg);
	seen.Walked = seen.Crawled = cycles;
	seen.Moves = goes;
	seen.Prone = who.Doing == DO_CRAWL || who.Doing == DO_PRONE;
	seen.TimedIdle = who.Done >= 0.0 && (who.Doing == DO_IDLE1 || who.Doing == DO_IDLE2);
	seen.OnFoot = stands && (who.Done < 0.0 || seen.TimedIdle);
	float const dir_glance = who.HasGlance ? std::clamp(who.GlanceRad, -0.65f, 0.65f) : 0.0f;
	if (who.HasGlance && stands && !SoldierAct::Whole(who.Doing)) {
		seen.Glance = static_cast<double>(dir_glance);
	} else if (who.Doing == DO_STAND_READY && stands) {
		seen.Glance = CrowdMath::Glance(who.ID, RenderInterp::Seen_Seconds());
	}
	seen.Facing = seen.ToTarget = yaw;
	seen.Falls = who.Type->DoControls[DO_LIE_DOWN].Count * RenderInterp::Tick_Ms() / 1000.0;

	SoldierAct::Shown act;
	SoldierAct::Show(state.Look, clips, seen, act);

	// Procedural bone layering: damped READY-based upright umbrella shaft grip (~0.30 s ease, zero
	// walk/idle stacking or shoulder hyper-extension) + 0.35 s startled upper-chest recoil (+10 deg).
	bool const allow_procedural = stands && !SoldierAct::Whole(who.Doing);
	float const umb_target = (allow_procedural && who.HoldingUmbrella) ? 1.0f : 0.0f;
	if (anew || SoldierAct::Whole(who.Doing)) {
		state.UmbrellaWeight = umb_target;
	} else {
		float const uw = float(SoldierAct::Eased(10.0, std::max(seen.Dt, 0.0)));
		state.UmbrellaWeight = std::lerp(state.UmbrellaWeight, umb_target, uw);
		if (state.UmbrellaWeight < 0.002f && umb_target == 0.0f) state.UmbrellaWeight = 0.0f;
		if (state.UmbrellaWeight > 0.998f && umb_target == 1.0f) state.UmbrellaWeight = 1.0f;
	}
	if (allow_procedural) {
		if (state.UmbrellaWeight > 0.001f) {
			Apply_Umbrella_Grip(clips, act.Figure, state.UmbrellaWeight);
		}
		if (who.StartleRecoil > 0.001f) {
			float const recoil_rad = -(10.0f * PI_F / 180.0f) * std::clamp(who.StartleRecoil, 0.0f, 1.0f);
			if (clips.IsSkinned && act.Figure.NodeCount == INS_COUNT) {
				SoldierAct::Turn_Chain(act.Figure, INS_CHEST, 0.0f, recoil_rad, 0.0f,
					{ INS_CHEST, INS_HEAD, INS_UARM_R, INS_FARM_R, INS_HAND_R, INS_FING_R,
					  INS_UARM_L, INS_FARM_L, INS_HAND_L, INS_FING_L, INS_WEAPON, INS_WEAPON_L });
			} else if (!clips.IsSkinned && act.Figure.NodeCount == IN_COUNT) {
				SoldierAct::Turn_Chain(act.Figure, IN_TORSO, 0.0f, recoil_rad, 0.0f,
					{ IN_TORSO, IN_HEAD, IN_UARM_R, IN_FARM_R, IN_UARM_L, IN_FARM_L, IN_WEAPON });
			}
		}
	}

	float const target_glance = (allow_procedural && who.HasGlance)
		? dir_glance
		: float(state.Look.Glance);
	if (anew || SoldierAct::Whole(who.Doing)) {
		state.Glance = target_glance;
	} else {
		float const rate = (allow_procedural && who.HasGlance) ? 18.0f : 12.0f;
		float const gw = float(SoldierAct::Eased(rate, std::max(seen.Dt, 0.0)));
		state.Glance = std::lerp(state.Glance, target_glance, gw);
		if (std::fabs(state.Glance) < 0.001f && std::fabs(target_glance) < 0.001f) {
			state.Glance = 0.0f;
		}
	}
	float const glance_applied = std::clamp(state.Glance, -0.65f, 0.65f);

	Mat34 parts[SKIN_NODES_MAX];
	uint32_t hide = 0u;
	float const breath = seen.Gait.Breath_Phase(RenderInterp::Wall_Seconds());
	if (std::fabs(glance_applied) > 0.002f) act.Flags |= InfantryAnim3D::CLIP_BREATHE;
	if (clips.IsSkinned) {
		InfantryAnim3D::Build_Skinned_Matrices(act.Figure, clips.BindPos, act.Flags, float(state.Look.Hips), 0.0f, 0.0f,
			float(state.Look.Elevation), 0.0f, breath, glance_applied, false, parts, hide, float(act.Twist));
	} else {
		InfantryAnim3D::Build_World_Matrices(act.Figure, act.Flags, float(state.Look.Hips), 0.0f, 0.0f,
			float(state.Look.Elevation), 0.0f, breath, glance_applied, false, parts, hide, float(act.Twist));
	}
	double const units = double(CELL_LEPTON_W) / LEPTONS_PER_UNIT;		// To a cell.
	act.Feet.X = who.X * units;
	act.Feet.Y = -who.Y * units;
	act.Feet.EndX = act.Feet.X + who.GoesX * units;
	act.Feet.EndY = act.Feet.Y - who.GoesY * units;
	act.Feet.Level = HullGround::Is_Level(at, FEET_REACH);
	double const height = who.GroundZ;
	SoldierFeet::Place(state.Look.Feet, clips, act.Feet, [height](double x, double y) {
		return Vehicle3D::Foot_Height(false, x, y, height) - height / LEPTONS_PER_UNIT;
	}, parts);
	inst.Parts = parts;
	inst.PartsLeftOut = hide;
	return GpuMesh_Add_Instance(inst);
}

bool Shows_Own_Flame(InfantryClass const & unit, WeaponTypeClass const & weapon)
{
	InfantryAnim3D::ClipSet const * clips = nullptr;
	if (!Shown_Lately(unit, clips) || !clips->HasTip || unit.Cloak != UNCLOAKED || !Burns(weapon)) return false;
	// A flash that is bigger than a rifle's stays the shader's, and that of a weapon the shader has none for its own animation.
	auto const flash = ShaderFX::Muzzle_Flash(unit, weapon);
	return flash == ShaderFX::MuzzleFlash::RIFLE || (flash == ShaderFX::MuzzleFlash::NONE && weapon.Anim.Count() == 0);
}

void Note_Fire(InfantryClass const & unit, WeaponTypeClass const * weapon)
{
	if (!Options.HdArtwork || !Tc32_Is_Shown() || !GpuMesh_Available()) return;
	InfantryAnim3D::ClipSet const * clips = nullptr;
	bool const flame = weapon != NULL && (Shown_Lately(unit, clips) ? Shows_Own_Flame(unit, *weapon) : Burns(*weapon));
	auto & state = State(unit);
	state.Shot = Frame;
	state.Flame = flame;
	state.Last = GpuMesh_Picture();
}

bool Muzzle(InfantryClass const & unit, AbstractClass const * target, Coord & muzzle)
{
	InfantryAnim3D::ClipSet const * clips = nullptr;
	auto const * const look = Shown_Lately(unit, clips);
	if (!look || target == NULL) return false;
	SoldierFeet::Vec end;
	bool const aloft = unit.Doing == DO_HOVER || unit.Doing == DO_FIREFLY;
	float lean = 0.0f, tilt = 0.0f, bob = 0.0f;
	RenderInterp::Flight_Pose(&unit, lean, tilt, bob);
	if (!SoldierAct::Barrel_End(*look, *clips, unit.IsProne || Lacks_Legs(unit, *unit.Shown_Class()), aloft,
		VoxelFacing::Exact_Radian(unit.Direction(target)), Aims_Up(unit, target), end, lean, tilt)) return false;
	Coord const at = unit.Center_Coord();
	muzzle = Coord(at.X + int(std::lround(end.X * LEPTONS_PER_UNIT)), at.Y - int(std::lround(end.Y * LEPTONS_PER_UNIT)),
		at.Z + int(std::lround(HullGround::Lift(unit, at) + end.Z * LEPTONS_PER_UNIT)));
	return true;
}

bool Spray_Offset(InfantryClass const & unit, float (&px)[2])
{
	if (!Can_Draw()) return false;
	auto const found = motions.find(std::uint32_t(unit.Fetch_ID()));
	if (found == motions.end() || !found->second.HasSpray) return false;
	std::copy(found->second.Spray, found->second.Spray + 2, px);
	return true;
}

bool Head_Lamp(InfantryClass const & unit, Coord const & at, Coord & lamp, double & aim, float (*out_px)[2], bool * out_has_px)
{
	if (out_has_px != nullptr) *out_has_px = false;
	auto const found = motions.find(std::uint32_t(unit.Fetch_ID()));
	unsigned const picture = GpuMesh_Picture();
	if (found == motions.end() || picture - found->second.Lit > 1u) return false;
	Motion const & state = found->second;
	lamp = Coord(at.X + int(std::lround(state.Lamp[0] * LEPTONS_PER_UNIT)), at.Y - int(std::lround(state.Lamp[1] * LEPTONS_PER_UNIT)),
		at.Z + int(std::lround(state.Lamp[2] * LEPTONS_PER_UNIT)));
	aim = state.LampYaw;
	if (out_px != nullptr && state.Lit == picture) {
		Project_Lamp_Px(state.DrawX, state.DrawY, state.Lamp, *out_px);
		if (out_has_px != nullptr) *out_has_px = true;
	}
	return true;
}

bool Pack_Shown(InfantryClass const & unit, PackShown & pack)
{
	auto const found = motions.find(std::uint32_t(unit.Fetch_ID()));
	if (found == motions.end() || found->second.Packed != GpuMesh_Picture()) return false;
	pack = found->second.Pack;
	return true;
}

bool Draw(InfantryClass const & unit, Point2D point, Rect const & clip, int brightness, int height_agl, int glide_height)
{
	bool const in_tube = unit.CurrentTube != -1;
	bool const ghost = GpuSprite_Ghost_Open() || GpuMesh_Ghost_Active();
	if (!Can_Draw()
		|| !HiddenOutlineLogic::Allows_Tunnel_3D(in_tube, GpuSprite_Hidden_Outline_Open())
		|| unit.Doing == DO_STRUGGLE || unit.Class->IsDoggie) return false;
	auto const type = unit.Shown_Class();
	auto const house = unit.Shown_House();
	if (!type || !house || type->IsDoggie || house->Scheme < 0 || house->Scheme >= ColorSchemes.Count()) return false;
	auto const scheme = ColorSchemes[house->Scheme];
	LightConvertClass const * drawer = dynamic_cast<LightConvertClass const *>(unit.Object_Converter());
	if (!drawer && scheme) drawer = scheme->Converter;
	if (!drawer) return false;
	char const * name = Model(*type, unit, house);
	if (!GpuMesh_Has_Infantry(name)) return false;

	GpuMeshInstance inst;
	if (std::snprintf(inst.Name, sizeof(inst.Name), "INF_%s", name) >= int(sizeof(inst.Name))) return false;
	Rect const viewport(clip.X - TacticalRect.X, clip.Y - TacticalRect.Y, clip.Width, clip.Height);
	point += Point2D(viewport.X, viewport.Y);
	inst.DrawX = float(point.X) + RenderInterp::DrawRestX;
	inst.DrawY = float(point.Y) + RenderInterp::DrawRestY;
	inst.ClipX0 = viewport.X;
	inst.ClipY0 = viewport.Y;
	inst.ClipX1 = viewport.X + viewport.Width;
	inst.ClipY1 = viewport.Y + viewport.Height;
	inst.ZAdjust = unit.Get_Z_Adjust() + (in_tube ? GPU_OUTLINE_ONLY_TUNNEL : 0);
	HandStairs::Shift stairs;
	float appears = 0.0f;
	CarrierWalk::Step ramp;
	bool const walks = !in_tube && CarrierWalk::Walks(unit, ramp);
	if (walks) {
		stairs = ramp.Shift;
		appears = (ramp.Shows < 1.0f) ? std::max(ramp.Shows, 0.002f) : 0.0f;
		if (ramp.Aboard) inst.ZAdjust = ramp.ZAdjust;
	}
	bool const barracks_exit = !in_tube && !walks && Building3D::Barracks_Exit_Leaves(unit, stairs, appears);
	int stepped_y = point.Y;
	if (barracks_exit) {
		// infantry.cpp passes the unshifted draw point for Building3D::Barracks_Exit_Leaves, so apply full shift here.
		inst.DrawX += stairs.X;
		inst.DrawY += stairs.Y;
		inst.ZAdjust += stairs.ZAdjust;
		inst.LodDither = appears;
		stepped_y += int(std::lround(stairs.Y));
	} else if (!in_tube && (walks || HandStairs::Climbs(unit, stairs) || BarracksDoor::Leaves(unit, stairs, appears))) {
		// The point has come in whole pixels.
		inst.DrawX += stairs.X - std::round(stairs.X);
		inst.DrawY += stairs.Y - std::round(stairs.Y);
		inst.ZAdjust += stairs.ZAdjust;
		inst.LodDither = appears;
		if (ramp.Over > 0.0f) inst.ClipY0 = std::max(inst.ClipY0, int(std::lround(inst.DrawY - ramp.Over)));
	}
	inst.SteppedDepthKey = float(0x8000 + inst.ZAdjust - stepped_y);
	inst.Flies = !in_tube && unit.Class->IsJumpJet && height_agl > 0;
	if (!in_tube && height_agl > 0) {
		// Down to the ground under the place he is drawn at, or to the bridge there.
		Coord const at = RenderInterp::Drawn_Place(unit);
		int const deck = unit.HeightAGL - height_agl;
		inst.ShadowDrop = float(std::max(0, at.Z - Map.Get_Height_GL(at) - deck)) * float(LEVEL_PIXEL_H_1) / float(LEVEL_LEPTON_H);
	}
	Set_Colours(inst, *drawer, unit.Apparent_Brightness(brightness));
	StealthEngineClass::Model_Look(unit, inst);
	if (in_tube) {
		inst.RevealOnly = true;
		inst.RevealAlways = true;
		inst.Card = false;
		inst.CardDug = false;
	}
	inst.Ghost = ghost;
	inst.CastShadow = !in_tube && !ghost && !inst.Card;
	if (inst.CastShadow) {
		Coord inf_at = unit.Render_Coord();
		RenderInterp::Lerp(&unit, inf_at);
		if (walks && ramp.Aboard) {
			inst.GroundLevel = -float(ramp.ZAdjust);
		} else {
			Vehicle3D::Stand_On(inf_at, unit.IsOnBridge, inst);
		}
		if (inst.GroundLevel > GpuMeshInstance::BY_DEPTH) {
			inst.GroundLevel -= SIN_60 * SIN_60 * float(stairs.ZAdjust);		// He stands on a stair or a ramp, whose depth is counted in 4/3 of a pixel.
		}
		if (height_agl == 0 && glide_height == 0 && !unit.IsOnBridge) {
			Vehicle3D::Ground_Normal(inf_at, false, false, inst.Ground);
			if (inst.Ground[2] < 0.9999f) {
				inst.GroundShadow = true;
				inst.ShadowX = inst.DrawX;
				inst.ShadowY = inst.DrawY;
				inst.ShadowZAdjust = inst.ZAdjust;
			}
		}
	}

	// Synchronize action and stage with RenderInterp so leg stride stays locked to interpolated ground position.
	InfantryFrames::Moment moment;
	float share = 0.0f;
	bool const synced = RenderInterp::Soldier_Pose(unit, moment, share);
	bool const legless = Lacks_Legs(unit, *type);
	DoType doing = Known_Action(synced ? moment.Doing : unit.Doing, legless);

	if (walks) doing = ramp.Moves ? ((legless || unit.IsProne) ? DO_CRAWL : DO_WALK) : DO_STAND_READY;

	int const count = unit.Class->DoControls[doing].Count;
	float const alpha = RenderInterp::Alpha();
	float const stage = walks ? ramp.Clip * float(count) : synced
		? float(moment.Stage) + InfantryFrames::Stage_Share(moment.Rate, moment.Timer, share)
		: float(unit.Fetch_Stage()) + InfantryFrames::Stage_Share(unit.Fetch_Rate(), unit.Fetch_Timer(), alpha);

	float target_yaw = float(VoxelFacing::Exact_Radian(unit.PrimaryFacing.Current()));
	if (unit.Is_JumpJet() && InfantryAnim::Jumpjet_Faces_Target(unit.TarCom != NULL,
		unit.Locomotion != NULL && unit.Locomotion->Is_Really_Moving_Now(), unit.IsFiring)) {
		target_yaw = float(VoxelFacing::Exact_Radian(unit.Direction(unit.TarCom)));
	}
	if (walks) target_yaw = stairs.Turn;
	else target_yaw += stairs.Turn;
	// Both turn the upper body on top of the clip, so they ease in and out with it.
	float const target_aim = (doing == DO_FIRE_WEAPON || doing == DO_FIRE_PRONE || doing == DO_FIREFLY)
		? float(Aims_Up(unit, unit.TarCom))
		: 0.0f;
	float const target_glance = (doing == DO_STAND_READY || doing == DO_STAND_GUARD)
		? IdleAnim::Infantry_Draw_Glance_Turn(unit) * (PI_F / 4.0f)
		: 0.0f;

	Motion ghost_state;
	if (ghost) {
		auto const found = motions.find(std::uint32_t(unit.Fetch_ID()));
		if (found != motions.end()) {
			ghost_state = found->second;
		}
	}
	Motion & state = ghost ? ghost_state : State(unit);
	unsigned const picture = GpuMesh_Picture();
	unsigned const elapsed = picture - state.Drawn;
	bool const anew = !state.Started || elapsed > SHOWN_LATELY;
	double const now = RenderInterp::Wall_Seconds();
	float const dt = (state.Started && elapsed > 0 && now > state.LastWall)
		? float(std::min(now - state.LastWall, 0.25))
		: 0.0f;
	float const moving = (doing == DO_WALK || doing == DO_CRAWL) ? 1.0f : 0.0f;
	if (anew) {
		state.Yaw = target_yaw;
		state.Aim = target_aim;
		state.Glance = target_glance;
		state.Move = moving;
		state.Look = SoldierAct::Look();
		state.Started = true;
	} else if (dt > 0.0f) {
		float const yaw_rate = (doing == DO_WALK || doing == DO_CRAWL || doing == DO_FLY) ? 20.0f : 14.0f;
		float const yaw_w = 1.0f - std::exp(-yaw_rate * dt);
		state.Yaw += yaw_w * std::remainder(target_yaw - state.Yaw, 2.0f * PI_F);
		float const move_w = 1.0f - std::exp(-14.0f * dt);
		state.Move = std::lerp(state.Move, moving, move_w);
		float const aim_w = 1.0f - std::exp(-24.0f * dt);
		state.Aim = std::lerp(state.Aim, target_aim, aim_w);
		state.Glance = std::lerp(state.Glance, target_glance, aim_w);
	}
	if (elapsed > 0 || state.LastWall == 0.0) {
		state.LastWall = now;
	}
	state.Last = picture;
	state.Drawn = picture;

	float recoil = 0.0f;
	float const age = float(Frame - state.Shot) + alpha;
	if (age >= 0.0f && age < 4.0f) {
		recoil = 1.0f - age / 4.0f;
		if (!in_tube && !inst.Card && state.Flame) inst.FlameAge = age / 2.0f;
	}
	inst.FlameSeed = float((unit.Fetch_ID() ^ state.Shot) & 255) / 256.0f;

	auto const gait = InfantryAnim3D::Gait_For(name, uint32_t(unit.Fetch_ID()), type->IsCivilian, type->IsCyborg);
	Mat34 clip_parts[SKIN_NODES_MAX];
	InfantryAnim3D::ClipSet const * const clips = GpuMesh_Infantry_Clips(name);
	if (clips != nullptr) {
		double const tick = RenderInterp::Tick_Ms() / 1000.0;
		double const play = Play_Ms();
		SoldierAct::Seen seen;
		seen.Dt = anew ? 0.0 : (play - state.LastPlay) / 1000.0;
		state.LastPlay = play;
		seen.Doing = seen.Next = doing;
		seen.Stage = stage;
		seen.Count = count;
		seen.Place = InfantryFrames::Own_Place(unit.Fetch_ID());
		seen.Gait = gait;
		RenderInterp::SoldierStride stride;
		if (RenderInterp::Soldier_Stride(unit, stride)) {
			seen.Next = Known_Action(stride.Next, legless);
			seen.Walked = stride.Walked;
			seen.Crawled = stride.Crawled;
			seen.Moves = stride.Moves;
		} else {
			double const at = double(stage) / std::max(count, 1);
			bool const goes = SoldierAct::Goes(doing);
			double const cycles = CrowdMath::Walk_Cycles(state.Cycles, at, goes, anew, true);
			seen.Walked = seen.Crawled = cycles;
		}
		seen.Prone = unit.IsProne;
		seen.Legless = legless;
		seen.Aloft = inst.Flies;
		float exit_x, exit_y;
		seen.OnFoot = height_agl <= 0 && unit.IonBlastYDrawOffset == 0 && !Vehicle3D::Transport_Exit_Visual_Offset(unit, exit_x, exit_y);
		// One who has just shot his target dead still points at where it was.
		bool const shot = state.Shot != state.Look.Shot && Frame - state.Shot <= 1;
		seen.Target = shot || (unit.TarCom != NULL && unit.Is_Weapon_Equipped());
		seen.ToTarget = (unit.TarCom != NULL) ? VoxelFacing::Exact_Radian(unit.Direction(unit.TarCom)) : double(target_yaw);
		if (unit.IsFiring) {
			int const launch = unit.IsProne ? unit.Class->ProneLaunch : unit.Class->FireLaunch;
			seen.ShotIn = (double(launch - unit.Fetch_Stage()) * std::max(unit.Fetch_Rate(), 1) - alpha) * tick;
		}
		seen.Facing = target_yaw;
		seen.Elevation = (unit.TarCom != NULL) ? Aims_Up(unit, unit.TarCom) : (shot ? state.Look.Elevation : 0.0);
		seen.Glance = target_glance;
		seen.Shot = state.Shot;
		seen.ShotAge = std::max(double(Frame - state.Shot - 1) + alpha, 0.0) * tick;
		seen.Falls = unit.Class->DoControls[DO_LIE_DOWN].Count * tick;

		SoldierAct::Shown act;
		SoldierAct::Show(state.Look, *clips, seen, act);
		InfantryAnim3D::Pose const & shown_pose = act.Figure;
		uint16_t clip_flags = act.Flags;
		state.Yaw = float(state.Look.Hips);
		state.Aim = float(state.Look.Elevation);
		state.Glance = float(state.Look.Glance);
		state.ShownPose = shown_pose;
		state.HasPose = true;
		recoil = float(act.Recoil);
		inst.FlameAge = (!in_tube && !inst.Card && state.Flame) ? float(act.Flame) : -1.0f;
		float const twist = float(act.Twist);

		float const breathe_phase = gait.Breath_Phase(now);
		// What is left of a turn goes on into the next action, whose own clip may not ask for one.
		if (std::fabs(state.Aim) > 0.002f) clip_flags |= InfantryAnim3D::CLIP_AIM_OVERLAY;
		if (std::fabs(state.Glance) > 0.002f) clip_flags |= InfantryAnim3D::CLIP_BREATHE;
		uint32_t hide_mask = 0u;
		float lean = 0.0f, tilt = 0.0f, bob = 0.0f;
		RenderInterp::Flight_Pose(&unit, lean, tilt, bob);
		if (clips->IsSkinned) {
			InfantryAnim3D::Build_Skinned_Matrices(
				shown_pose, clips->BindPos, clip_flags, state.Yaw, lean, tilt, state.Aim, recoil, breathe_phase, state.Glance,
				legless, clip_parts, hide_mask, twist);
		} else {
			InfantryAnim3D::Build_World_Matrices(
				shown_pose, clip_flags, state.Yaw, lean, tilt, state.Aim, recoil, breathe_phase, state.Glance,
				legless, clip_parts, hide_mask, twist);
		}
		double const stands = (act.Feet.How != SoldierFeet::Way::OFF) ? Find_Place(unit, act.Feet) : 0.0;
		bool const on_bridge = unit.IsOnBridge;
		SoldierFeet::Place(state.Look.Feet, *clips, act.Feet, [on_bridge, stands, in_tube](double x, double y) {
			return in_tube ? 0.0 : (Vehicle3D::Foot_Height(on_bridge, x, y, stands) - stands / LEPTONS_PER_UNIT);
		}, clip_parts);
		inst.Parts = clip_parts;
		inst.PartsLeftOut = hide_mask;
	} else {
		state.HasPose = false;
		auto & pose = inst.Infantry;
		pose.Yaw = state.Yaw;
		pose.MoveWeight = state.Move;
		pose.DoType = doing;
		pose.IdleVariant = int(unit.Fetch_ID() & 1);
		bool const once = doing == DO_LIE_DOWN || doing == DO_GET_UP || (doing >= DO_GUN_DEATH && doing <= DO_FIRE_DEATH) || doing == DO_TUMBLE;
		bool const goes = SoldierAct::Goes(doing);
		double const cycles = CrowdMath::Walk_Cycles(state.Cycles, double(stage) / std::max(1, count), goes, anew, true);
		if (goes && count > 1) {
			pose.Phase = float(SoldierFeet::Part(InfantryFrames::Own_Place(unit.Fetch_ID()) + cycles * gait.Cadence));
			state.LastPhase = pose.Phase;
		} else if (once) {
			pose.Phase = std::clamp(stage / float(std::max(1, count - 1)), 0.0f, 1.0f);
		} else if (count > 1) {
			pose.Phase = std::fmod(stage / float(count), 1.0f);
			if (pose.Phase < 0.0f) pose.Phase += 1.0f;
			state.LastPhase = pose.Phase;
		} else if (state.Move > 0.01f) {
			pose.Phase = state.LastPhase;
		} else {
			pose.Phase = float(SoldierFeet::Part(gait.Breath_Phase(now) / (2.0 * SoldierFeet::PI)));
		}
		pose.ProneWeight = unit.IsProne ? 1.0f : 0.0f;
		pose.Legless = legless;
		if (pose.Legless) inst.PartsLeftOut = (1u << IN_SHIN_L) | (1u << IN_SHIN_R);
		pose.AimPitchRad = state.Aim;
		pose.FireRecoil = recoil;
	}

	bool const horde = !in_tube && !ghost && Horde::Is_Horde(house) && SpriteFx_Tag_Horde(unit);
	GpuMeshShown shown;
	bool const drawn = GpuMesh_Add_Instance(inst, &shown);
	if (in_tube || ghost) {
		SpriteFx_Clear(horde);
		return drawn;
	}
	if (drawn) Action_Spot_Note(unit, inst);
	SpriteFx_Clear(horde);
	int const weapon = (clips != nullptr && clips->IsSkinned) ? int(INS_WEAPON) : int(IN_WEAPON);
	if (drawn && clips != nullptr && clips->HasTip && shown.NodeCount > weapon && (inst.PartsLeftOut & (1u << weapon)) == 0u
		&& (SoldierAct::Fires(doing) || Frame - state.Shot <= SprayNozzle::HELD_TICKS)) {
		Coord const at = unit.Render_Coord();
		Coord const thrown = unit.Fire_Coord(0) - at;
		float nozzle[3];
		shown.Nodes[weapon].Transform_Point(clips->Tip[0], clips->Tip[1], clips->Tip[2], nozzle[0], nozzle[1], nozzle[2]);
		nozzle[2] += float(HullGround::Lift(unit, at)) / LEPTONS_PER_UNIT;
		SprayNozzle::Offset(nozzle, { thrown.X, thrown.Y, thrown.Z }, state.Spray);
		state.HasSpray = true;
	}
	Mat34 const & head = shown.Nodes[IN_HEAD];
	if (drawn && shown.NodeCount > IN_HEAD && (inst.PartsLeftOut & (1u << IN_HEAD)) == 0u) {
		// The matrices of a skinned model take it at rest, those of a jointed one from the joint.
		float const * const rest = (clips != nullptr && clips->IsSkinned) ? clips->BindPos[INS_HEAD] : nullptr;
		head.Transform_Point((rest ? rest[0] : 0.0f) + LAMP_AHEAD, rest ? rest[1] : 0.0f, (rest ? rest[2] : 0.0f) + LAMP_UP, state.Lamp[0], state.Lamp[1], state.Lamp[2]);
		// Looking straight up or down, as in a somersault, he looks nowhere on the map.
		bool const level = std::hypot(head.M[0], head.M[4]) > 0.35f;
		state.LampYaw = level ? std::atan2(head.M[4], head.M[0]) : state.Yaw;
		state.DrawX = inst.DrawX;
		state.DrawY = inst.DrawY;
		state.Lit = picture;
	}
	if (drawn && inst.Flies && clips != nullptr && clips->Pack.Valid && shown.NodeCount > INS_WEAPON_L && (inst.PartsLeftOut & (1u << INS_WEAPON_L)) == 0u) {
		state.Pack = PackShown{ clips->Pack, shown.Nodes[INS_WEAPON_L], inst.DrawX, inst.DrawY, float(inst.ZAdjust) };
		state.Packed = picture;
	}
	return drawn;
}

BodyLook Look_Of(InfantryClass const & unit)
{
	BodyLook look;
	auto const type = unit.Shown_Class();
	auto const house = unit.Shown_House();
	if (!type || !house || type->IsDoggie || unit.Class->IsDoggie || std::snprintf(look.Name, sizeof(look.Name), "%s", Model(*type, unit, house)) >= int(sizeof(look.Name))) {
		look.Name[0] = '\0';
		return look;
	}
	look.Scheme = house->Scheme;
	look.ID = unit.Fetch_ID();
	look.Horde = Horde::Is_Horde(house);
	if (LightConvertClass const * const drawer = dynamic_cast<LightConvertClass const *>(unit.Object_Converter())) {
		look.HasRamp = true;
		for (int c = 0; c < 3; ++c) {
			for (int i = 0; i < 16; ++i) look.HouseRamp[i][c] = float(drawer->TcLighting.ramp[i][c]) / 255.0f;
		}
	}
	look.Legless = unit.Class->IsCyborg && unit.IsProne && Crawls_Without_Legs(*type);	// Is_Legless is false of the dead.
	look.Yaw = float(unit.PrimaryFacing.Current().As_Radian32());
	auto const found = motions.find(std::uint32_t(unit.Fetch_ID()));
	if (found != motions.end() && found->second.Started && GpuMesh_Picture() - found->second.Last <= 8) {
		look.Yaw = found->second.Yaw;
		look.HasPose = found->second.HasPose;
		look.Pose = found->second.ShownPose;
	}
	return look;
}

bool Has_Body(BodyLook const & look)
{
	return look.Name[0] != '\0' && Options.HdArtwork && Tc32_Is_Shown() && GpuSprite_Skip_Cpu && GpuMesh_Available()
		&& look.Scheme >= 0 && look.Scheme < ColorSchemes.Count() && GpuMesh_Has_Infantry(look.Name) && GpuMesh_Infantry_Clips(look.Name) != nullptr;
}

namespace {
Ragdoll::Shape const & Shape_Of(char const * name, InfantryAnim3D::ClipSet const & clips)
{
	auto const found = shapes.find(name);
	if (found != shapes.end()) return found->second;
	Ragdoll::Shape & shape = shapes[name];
	shape.IsSkinned = clips.IsSkinned;
	shape.NodeCount = int(clips.NodeCount);
	char mesh[40];
	std::snprintf(mesh, sizeof(mesh), "INF_%s", name);
	GpuMesh_Outline(mesh, [&shape](int node, float const (&point)[3]) {
		if (node >= 0 && node < shape.NodeCount) shape.Points[node].push_back(Ragdoll::Vec{ point[0], point[1], point[2] });
	});

	// What is in neither hand while he stands ready hangs on him.
	InfantryAnim3D::Pose ready;
	InfantryAnim3D::Sample_Clip(clips, DO_STAND_READY, 0.0f, ready);
	auto const place = [&ready](int node) { return Ragdoll::Vec{ ready.Nodes[node].T[0], ready.Nodes[node].T[1], ready.Nodes[node].T[2] }; };
	auto const look_at = [&](int weapon, int right, int left, float reach) {
		if (((ready.HideMask >> weapon) & 1u) == 0u
			&& std::min(Ragdoll::Length(place(weapon) - place(right)), Ragdoll::Length(place(weapon) - place(left))) > reach) {
			shape.Worn |= 1u << weapon;
		}
	};
	if (clips.IsSkinned) {
		look_at(INS_WEAPON, INS_HAND_R, INS_HAND_L, 5.0f);
		look_at(INS_WEAPON_L, INS_HAND_R, INS_HAND_L, 5.0f);
	} else {
		look_at(IN_WEAPON, IN_FARM_R, IN_FARM_L, 9.0f);		// From his elbows.
	}
	return shape;
}
}

bool Let_Go(BodyLook const & look, Ragdoll::Vec const & speed, Ragdoll::Vec const & spin, Ragdoll::Doll & doll)
{
	if (!Has_Body(look)) return false;
	InfantryAnim3D::ClipSet const & clips = *GpuMesh_Infantry_Clips(look.Name);
	InfantryAnim3D::Pose seen = look.Pose;
	if (!look.HasPose || seen.NodeCount != clips.NodeCount) {
		InfantryAnim3D::Sample_Clip(clips, (look.Death >= 0) ? look.Death : int(DO_STAND_READY), (look.Death >= 0) ? 1.0f : 0.0f, seen);
	}
	uint32_t hide = 0u;
	if (look.Legless) {
		hide = clips.IsSkinned
			? ((1u << INS_THIGH_R) | (1u << INS_SHIN_R) | (1u << INS_FOOT_R) | (1u << INS_THIGH_L) | (1u << INS_SHIN_L) | (1u << INS_FOOT_L))
			: ((1u << IN_THIGH_R) | (1u << IN_SHIN_R) | (1u << IN_THIGH_L) | (1u << IN_SHIN_L));
	}
	doll.Start(Shape_Of(look.Name, clips), seen, hide, look.Yaw, Ragdoll::Vec{}, speed, spin, unsigned(look.ID));
	return doll.Is_Set();
}

bool Draw_Body(BodyLook const & look, BodyPlace const & place, InfantryAnim3D::Pose const & pose)
{
	if (!Can_Draw() || !Has_Body(look)) return false;
	auto const scheme = ColorSchemes[look.Scheme];
	InfantryAnim3D::ClipSet const * const clips = GpuMesh_Infantry_Clips(look.Name);
	if (!scheme || !scheme->Converter || pose.NodeCount != clips->NodeCount) return false;

	GpuMeshInstance inst;
	std::snprintf(inst.Name, sizeof(inst.Name), "INF_%s", look.Name);
	Mat34 parts[SKIN_NODES_MAX];
	uint32_t hide = 0u;
	if (clips->IsSkinned) {
		InfantryAnim3D::Build_Skinned_Matrices(pose, clips->BindPos, 0u, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, look.Legless, parts, hide);
	} else {
		InfantryAnim3D::Build_World_Matrices(pose, 0u, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, look.Legless, parts, hide);
	}
	inst.Parts = parts;
	inst.PartsLeftOut = hide;

	inst.DrawX = place.DrawX;
	inst.DrawY = place.DrawY;
	inst.ClipX1 = TacticalRect.Width;
	inst.ClipY1 = TacticalRect.Height;
	inst.ZAdjust = -Tactical::Z_Lepton_To_Pixel(place.At.Z) - 2 + RenderInterp::DrawZAdjust;
	inst.SteppedDepthKey = float(0x8000 + inst.ZAdjust) - place.DrawY;
	LightConvertClass const * drawer = scheme->Converter;
	Cell const cell = place.At.As_Cell();
	if (Map.Is_Valid(cell)) {
		int r = 1000, g = 1000, b = 1000;
		Map[cell].Display_Tint(r, g, b);
		if (LightConvertClass const * const tinted = scheme->Converter_For_Tint(r, g, b)) {
			drawer = tinted;
		}
	}
	Set_Colours(inst, *drawer, place.Brightness);
	if (look.HasRamp) {
		for (int c = 0; c < 3; ++c) {
			for (int i = 0; i < 16; ++i) inst.HouseRamp[i][c] = look.HouseRamp[i][c];
		}
	}
	inst.Gone = place.Gone;
	inst.ShadowDark *= 1.0f - place.Gone;

	// The shadow stays on the ground; what is under water casts none, and the surface hides it.
	inst.CastShadow = !place.InWater || place.OverWater > 0.0f;
	inst.GroundShadow = true;
	inst.ShadowX = place.DrawX;
	inst.ShadowY = place.DrawY + SIN_60 * std::max(place.Over, 0.0f);
	inst.ShadowZAdjust = -Tactical::Z_Lepton_To_Pixel(place.GroundZ) + RenderInterp::DrawZAdjust;
	inst.ShadowLift = std::max(place.Over, 0.0f);
	std::copy(place.Up, place.Up + 3, inst.Ground);
	if (place.InWater) {
		float const level[3] = { 0.0f, 0.0f, 1.0f };
		Floor_Plane(level, place.OverWater, 0.0f, inst.Floor);
	}

	bool const horde = look.Horde && SpriteFx_Active();
	if (horde) {
		float tint = GpuHordeLook::TINT, glow = GpuHordeLook::GLOW;
		Horde::Look(tint, glow);
		SpriteFx_Ensure_Frame();
		GpuSprite_Set_Fx(GPU_FX_TIBERIUM, float(look.ID % 61) * 0.103f, tint, glow);
	}
	bool const drawn = GpuMesh_Add_Instance(inst);
	SpriteFx_Clear(horde);
	return drawn;
}
}
