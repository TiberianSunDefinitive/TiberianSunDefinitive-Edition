/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "plantfall.h"

#include "_convert.h"
#include "_map.h"
#include "_rect.h"
#include "_surface.h"
#include "_tactica.h"
#include "accessoptions.h"
#include "cell.h"
#include "daylift.h"
#include "draw.h"
#include "edgescenery.h"
#include "globals.h"
#include "gpucfx.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "ion.h"
#include "lightcon.h"
#include "renderinterp.h"
#include "scenario.h"
#include "shaderfx.h"
#include "shapeset.h"
#include "tactical.h"
#include "tc_engine_glue.h"
#include "techno.h"
#include "terrain.h"
#include "terrtype.h"
#include "tibflora.h"
#include "treelift.h"
#include "treemesh.h"

#include "draw.hh"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace {

using GpuMeshPose::INV_SQRT2;
using GpuMeshPose::Mat34;

constexpr size_t MOST = 256;			// Plants dying at a time; past it the oldest goes.
constexpr float FALL_S = 0.95f;			// From the first lean to the ground.
constexpr float FALL_ANGLE = 1.45f;		// A little less than flat: the crown keeps the trunk up.
constexpr float SWELL_S = 0.20f;
constexpr float SINK_S = 0.40f;
constexpr float BREAK_S = 0.38f;
constexpr float BURN_S = 1.20f;
constexpr float FADE_S = 0.70f;			// The end of the time its body has.
constexpr float GRAVITY = 230.0f;		// Pixels a second, every second.
constexpr float TRUNK = 32.0f;			// What stands lower, pixels, is a shrub or a grass and has nothing that could topple.

enum WayType : uint8_t {
	WAY_FALL,			// Topples over its foot, away from the blast.
	WAY_WILT,			// Goes limp and sinks to the ground.
	WAY_BURST,			// Swells, bursts and falls in on itself.
	WAY_BREAK,			// Breaks to pieces where it stands.
	WAY_BURN			// Charred through: it crumbles.
};

struct Manner
{
	WayType Way;
	float Seconds;
	int Shards;			// Splinters of crystal, glass or husk that fly off.
	int Spores;			// Clouds in its own colour.
	bool IsCharged;		// Lets off a discharge.
};

struct Fall
{
	TerrainTypeClass const * Type = nullptr;
	Coord At;
	double Start = 0.0;
	Manner How = {};
	uint32_t Seed = 0;
	int Form = 0;
	int Frame = 0;
	float Round = 0.0f;					// Where it was in its round (GpuMeshInstance::Round).
	float High = 0.0f;					// The size of its picture from the foot up, pixels.
	float Wide = 0.0f;
	float Dir[2] = { 1.0f, 0.0f };		// The way it falls, in the ground axes of the models.
	float Colour[3] = { 0.24f, 0.94f, 0.36f };
};

std::vector<Fall> _Falls;


float Hash(uint32_t seed, uint32_t salt)
{
	return ShaderFX::Hash(seed, salt);
}


float Smooth(float t)
{
	t = std::clamp(t, 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}


// What the player may see at a point (as damagefx.cpp).
bool Visible(Coord const & c)
{
	Cell const cell = c.As_Cell();
	if (TacticalMap == nullptr || !Map.In_Radar(cell)) {
		return false;
	}
	if (Debug_Map || Debug_Unshroud) {
		return true;
	}
	if (MainWindow && !EdgeScenery::Is_Uncovered(cell)) {
		return false;
	}
	return Scen == nullptr || !Scen->Special.IsFogOfWar || !Map.Is_Fogged_Apparent(c);
}


// How far below the foot the middle of the picture is drawn, as TerrainClass::Draw_It has it.
int Below_Foot(TerrainTypeClass const & type)
{
	return type.Draw_Fudge() - ((type.IsTiberiumSpawn && !type.Is_Living()) ? 16 : 0);
}


// How a plant dies follows from what it is made of. The ten xeno-plants are told apart by their names, all others by their rules and size.
Manner Manner_Of(TerrainClass const & plant, float high)
{
	struct Named
	{
		char const * Name;
		Manner How;
	};
	static constexpr Named _named[] = {
		{ "XF10", { WAY_BREAK, 1.5f, 14, 3, true } },		// Storm-Bulb: its glass bulb shatters and lets the charge go.
		{ "XF1", { WAY_WILT, 2.4f, 0, 3, false } },			// Sail-Crest: the sail slackens.
		{ "XF2", { WAY_BURST, 1.9f, 9, 3, false } },		// Quill Basin: the quills fly, the bowl runs out.
		{ "XF3", { WAY_BURST, 2.2f, 0, 8, false } },		// Brood-Sac
		{ "XF4", { WAY_BREAK, 1.7f, 10, 4, false } },		// Husk-Beacon: the husk breaks open and its cores go out.
		{ "XF5", { WAY_BREAK, 1.5f, 16, 1, false } },		// Lattice Shrub
		{ "XF6", { WAY_FALL, 2.9f, 0, 6, false } },			// Fan-Cups
		{ "XF8", { WAY_BURST, 1.9f, 0, 9, false } },		// Blue Bulbs
		{ "XF9", { WAY_WILT, 2.4f, 0, 8, false } },			// Gold-Collar: a cloud of its pollen.
		{ "BDXEN01", { WAY_BREAK, 1.7f, 10, 4, false } },	// The husk beacon and the sail crest of the Badlands.
		{ "BDXEN02", { WAY_WILT, 2.4f, 0, 3, false } },
	};

	TerrainTypeClass const & type = *plant.Class;
	if (plant.Is_On_Fire()) {
		return { WAY_BURN, 2.6f, 0, 0, false };
	}
	for (Named const & named : _named) {
		if (std::strncmp(type.IniName, named.Name, std::strlen(named.Name)) == 0) {
			return named.How;
		}
	}
	if (type.IsTiberiumSpawn) {
		return { WAY_BURST, 1.8f, 8, 8, false };
	}
	if (TiberiumFlora::Stage(&type) >= 2) {
		return { WAY_BREAK, 1.5f, 14, 1, false };
	}
	bool const is_wood = type.Armor == ARMOR_WOOD || type.IsFlammable;
	if (Is_Ground_Cover(&plant) || !is_wood || high < TRUNK) {
		return { WAY_WILT, 1.3f, 0, 0, false };
	}
	return { WAY_FALL, 3.2f, 0, 0, false };
}


// Where the standing body is t seconds after it was struck: about its foot, in the axes of the models.
Mat34 Body(Fall const & fall, float t)
{
	float wide = 1.0f;
	float tall = 1.0f;
	float tip = 0.0f;
	switch (fall.How.Way) {
		case WAY_FALL:
			if (t < FALL_S) {
				tip = FALL_ANGLE * std::pow(t / FALL_S, 2.4f);
			} else {
				tip = FALL_ANGLE - 0.09f * std::exp(-4.0f * (t - FALL_S)) * std::abs(std::sin(9.0f * (t - FALL_S)));
			}
			break;

		case WAY_WILT: {
			float const s = Smooth(t / (0.55f * fall.How.Seconds));
			wide = 1.0f + 0.14f * s;
			tall = 1.0f - 0.86f * s;
			tip = 0.30f * s;
			break;
		}

		case WAY_BURST: {
			float const swell = std::sin(0.5f * GpuMeshPose::PI_F * std::clamp(t / SWELL_S, 0.0f, 1.0f));
			float const s = Smooth((t - SWELL_S) / SINK_S);
			wide = 1.0f + 0.16f * swell;
			tall = 1.0f + 0.07f * swell - 0.87f * s;
			tip = 0.25f * s;
			break;
		}

		case WAY_BREAK: {
			float const s = std::pow(std::clamp(t / BREAK_S, 0.0f, 1.0f), 2.0f);
			wide = 1.0f - 0.22f * s;
			tall = 1.0f - 0.80f * s;
			break;
		}

		case WAY_BURN: {
			float const s = Smooth(t / BURN_S);
			wide = 1.0f - 0.10f * s;
			tall = 1.0f - 0.88f * s;
			tip = 0.12f * s;
			break;
		}
	}

	float const c = std::cos(tip);
	float const s = std::sin(tip);
	float const kx = -fall.Dir[1];		// The level axis it turns about.
	float const ky = fall.Dir[0];
	Mat34 m = Mat34::Identity();
	m.M[0] = (c + kx * kx * (1.0f - c)) * wide;
	m.M[1] = kx * ky * (1.0f - c) * wide;
	m.M[2] = ky * s * tall;
	m.M[4] = kx * ky * (1.0f - c) * wide;
	m.M[5] = (c + ky * ky * (1.0f - c)) * wide;
	m.M[6] = -kx * s * tall;
	m.M[8] = -ky * s * wide;
	m.M[9] = kx * s * wide;
	m.M[10] = c * tall;
	return m;
}


// How much of the body has dissolved.
float Gone(Fall const & fall, float t)
{
	return std::clamp((t - (fall.How.Seconds - FADE_S)) / FADE_S, 0.0f, 1.0f);
}


// Where a point of the ground axes of the models falls on the screen, pixels right and down.
void To_Screen(float x, float y, float z, float & right, float & down)
{
	right = INV_SQRT2 * (x + y);
	down = 0.5f * INV_SQRT2 * (x - y) - GpuMeshPose::SIN_60 * z;
}


bool Draw_Model(Fall const & fall, Point2D const & foot, int zadjust, int tint, LightConvertClass const * light, float t)
{
	TreeMesh::Model model;
	if (!GpuTerrain_World_View_Active() || !GpuMesh_Has_Room() || GpuMesh_Remaining_Room() <= TreeMesh::ROOM_FOR_OTHERS
		|| !TreeMesh::Find(*fall.Type, fall.Form, model)) {
		return false;
	}
	GpuMeshInstance plant;
	plant.DrawX = float(foot.X);
	plant.DrawY = float(foot.Y);
	plant.ClipX1 = TacticalRect.Width;
	plant.ClipY1 = TacticalRect.Height;
	plant.ZAdjust = zadjust - 1;
	plant.SteppedDepthKey = float(0x8000 - foot.Y + plant.ZAdjust);
	plant.CastShadow = false;
	// Lit, moved and covered as TerrainClass::Draw_It had it a moment before.
	float level = std::clamp(float(tint) / 1000.0f, 0.0f, 2.0f);
	if (fall.Type->IsTheater) {
		float day[4];
		TheaterDayLift.Row(1.0f - float(IonStormClass::Render_Night_Level()) / 1024.0f, day);
		level *= day[0];
	}
	for (float & channel : plant.Light) {
		channel = level;
	}
	if (light != nullptr) {
		bool const ion = light->UseIonLighting;
		plant.Light[0] *= float(ion ? light->IonRedTint : light->NormalRedTint) / 1000.0f;
		plant.Light[1] *= float(ion ? light->IonGreenTint : light->NormalGreenTint) / 1000.0f;
		plant.Light[2] *= float(ion ? light->IonBlueTint : light->NormalBlueTint) / 1000.0f;
	}
	Cell const cell = fall.At.As_Cell();
	plant.FixtureScale = TreeMesh::Glow(*fall.Type, cell.X, cell.Y) * (1.0f - Smooth(t / 0.6f));
	plant.TreeStress = (fall.How.Way == WAY_BURN) ? 1.0f : 0.5f + 0.5f * Smooth(t / FALL_S);		// The shots have cost it half its leaves.
	plant.Round = fall.Round;
	if (fall.How.Way == WAY_BURN) {
		plant.Burnt = 1.2f;
		plant.BurntSeed = Hash(fall.Seed, 77u);
	}
	plant.Gone = Gone(fall, t);
	Mat34 root = Body(fall, t);
	// It turns about the place it stands at. A tree stands a little in front of the point it is drawn at; its model has that place as its joint.
	int nodes;
	int parents[GpuMeshPose::RIG_NODES_MAX];
	float joints[GpuMeshPose::RIG_NODES_MAX][3];
	char const * names[GpuMeshPose::RIG_NODES_MAX];
	if ((GpuMesh_Node_List(model.Key, nodes, parents, joints, names) || GpuMesh_Node_List((std::string(model.Key) + "_LO").c_str(), nodes, parents, joints, names)) && nodes > 0) {
		float x, y, z;
		root.Rotate_Vec(joints[0][0], joints[0][1], 0.0f, x, y, z);
		root.M[3] = joints[0][0] - x;
		root.M[7] = joints[0][1] - y;
		root.M[11] = -z;
	}
	plant.Parts = &root;
	WeatheringState const weather = Gpu_Weathering_For_Overlay(false);
	WeatheringScope const film(weather, weather.active);
	return TreeMesh::Draw(*fall.Type, model, cell.X, cell.Y, plant);
}


void Draw_Picture(Fall const & fall, ShapeSet const & shape, ConvertClass & drawer, Point2D const & foot, int above, int zadjust, int tint, float t)
{
	Rect const image = shape.Get_Rect(fall.Frame);
	if (image.Width <= 0 || image.Height <= 0) {
		return;
	}
	float const gone = Gone(fall, t);
	ShapeFlags_Type const fade = (gone > 0.75f) ? SHAPE_TRANSLUCENT75 : (gone > 0.45f) ? SHAPE_TRANSLUCENT50 : (gone > 0.15f) ? SHAPE_TRANSLUCENT25 : SHAPE_NORMAL;
	ShapeFlags_Type const flags = ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZGRAD | fade);
	Point2D const at = foot + Point2D(0, above);
	float const foot_x = float(shape.Get_Width() / 2 - image.X);
	float const foot_y = float(shape.Get_Height() / 2 - image.Y - above);
	if (fall.How.Way == WAY_BURN) {
		// The char of a tree the fire has gone all over (ShaderFX::Tree_Burn_Look), its embers dying.
		float const burnt[8] = { 1.0f + 0.9f * (1.0f - Smooth(t / 2.0f)), 7.0f + 0.999f * Hash(fall.Seed, 77u), float(foot.X), float(foot.Y), 4000.0f, 0.0f, 100.0f, 0.0f };
		GpuSprite_Set_Damage(burnt);
	}

	// The picture is a board through the foot that faces the viewer. What is below the foot stays: the earth the plant stood in.
	Mat34 const body = Body(fall, t);
	float right[2], up[2];
	float x, y, z;
	body.Rotate_Vec(INV_SQRT2, INV_SQRT2, 0.0f, x, y, z);
	To_Screen(x, y, z, right[0], right[1]);
	body.Rotate_Vec(0.0f, 0.0f, 1.0f / GpuMeshPose::SIN_60, x, y, z);
	To_Screen(x, y, z, up[0], up[1]);
	float const w = float(image.Width);
	float const h = float(image.Height);
	float const split = std::clamp(foot_y, 0.0f, h);
	for (bool const is_body : { false, true }) {
		float const top = is_body ? 0.0f : split;
		float const bottom = is_body ? split : h;
		if (bottom - top < 1.0f) {
			continue;
		}
		float const local[8] = { 0.0f, top, w, top, w, bottom, 0.0f, bottom };
		float screen[8];
		std::copy(local, local + 8, screen);
		for (int k = 0; k < 4 && is_body; k++) {
			float const across = local[2 * k] - foot_x;
			float const high = foot_y - local[2 * k + 1];
			screen[2 * k] = foot_x + across * right[0] + high * up[0];
			screen[2 * k + 1] = foot_y + across * right[1] + high * up[1];
		}
		GpuSprite_Set_Warp(screen, local);
		Draw_Shape(*LogicalSurface, drawer, &shape, fall.Frame, at, TacticalRect, flags, nullptr, zadjust - (is_body ? 14 : 12), ZGRAD_90DEG, tint);
	}
	GpuSprite_Clear_Warp();
	if (fall.How.Way == WAY_BURN) {
		GpuSprite_Set_Damage(nullptr);
	}
}


GpuCfxShape Shape(int list, int blend, int kind, float seed, float age, float now, float r, float g, float b, float a)
{
	GpuCfxShape s;
	s.List = list;
	s.Blend = blend;
	s.Kind = kind;
	s.Seed = seed;
	s.Age = std::clamp(age, 0.0f, 1.0f);
	s.Time = now;
	s.R = r;
	s.G = g;
	s.B = b;
	s.A = std::clamp(a, 0.0f, 1.0f);
	s.Upright = true;
	return s;
}


void Puff(float x, float y, float radius, float seed, float age, float now, float r, float g, float b, float a, float depth)
{
	GpuCfxShape s = Shape(GPU_CFX_WORLD, GPU_CFX_ALPHA, GPU_CFX_PUFF, seed, age, now, r, g, b, a);
	s.P[0] = radius;
	s.P[2] = 0.75f;
	GpuCfx_Box(s, x + 0.5f, y + 0.5f, radius, radius * 0.8f, depth);
}


// What flies off it: dust where it lands, clouds in its own colour, splinters, embers, a discharge.
void Draw_Bits(Fall const & fall, Point2D const & foot, int zadjust, float t)
{
	Manner const & how = fall.How;
	float const high = fall.High;
	float const wide = fall.Wide;
	if (!GpuCfx_Recording() || !GpuCfx_Can_Record(how.Shards + 2 * how.Spores + 24)) {
		return;
	}
	float const now = float(std::fmod(RenderInterp::Game_Seconds(), 10000.0));
	float const fx = float(foot.X);
	float const fy = float(foot.Y);
	float const depth = float(zadjust) - 14.0f;
	float const size = std::clamp(high / 60.0f, 0.5f, 1.5f);
	float const day = 1.0f - 0.6f * std::clamp(float(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	float east = 1.0f;
	float north = 0.0f;
	IonStormClass::Render_Wind(east, north);
	float ground[3] = { 0.46f * day, 0.43f * day, 0.38f * day };
	if (Scen != nullptr && Scen->Theater == THEATER_SNOW) {
		ground[0] = 0.74f * day;
		ground[1] = 0.75f * day;
		ground[2] = 0.78f * day;
	}

	// Dust along a trunk that comes down, or round a body that falls in on itself.
	bool const is_fall = how.Way == WAY_FALL;
	float const landed = is_fall ? FALL_S : (how.Way == WAY_BURN) ? 0.45f : 0.25f;
	float const dust = (t - landed) / 1.1f;
	if (dust > 0.0f && dust < 1.0f) {
		float right, down;
		To_Screen(fall.Dir[0], fall.Dir[1], 0.0f, right, down);
		int const puffs = is_fall ? 6 : 3;
		for (int i = 0; i < puffs; i++) {
			float const along = is_fall ? high * (0.2f + 0.8f * float(i) / float(puffs - 1)) : 0.0f;
			float const x = fx + right * along + (Hash(fall.Seed, 100u + i) - 0.5f) * (is_fall ? 8.0f : wide * 0.7f) + east * 9.0f * dust;
			float const y = fy + down * along - 2.0f - 5.0f * dust;
			float const ash = (how.Way == WAY_BURN) ? 0.45f : 1.0f;
			Puff(x, y, (4.0f + 10.0f * std::sqrt(dust)) * size, Hash(fall.Seed, 120u + i), dust, now, ground[0] * ash, ground[1] * ash, ground[2] * ash,
				0.42f * (1.0f - dust) * std::min(1.0f, dust / 0.08f), depth - 6.0f);
		}
	}

	float const (&own)[3] = fall.Colour;
	float const burst = (how.Way == WAY_BURST) ? SWELL_S : is_fall ? FALL_S : 0.05f;
	float const since = t - burst;
	for (int i = 0; i < how.Spores; i++) {
		float const age = since / (1.1f + 0.7f * Hash(fall.Seed, 200u + i));
		if (age <= 0.0f || age >= 1.0f) {
			continue;
		}
		float const turn = 6.2831853f * (float(i) + Hash(fall.Seed, 220u + i)) / float(how.Spores);
		float const out = wide * (0.15f + 0.55f * std::sqrt(age));
		float const rise = high * (0.35f + 0.35f * Hash(fall.Seed, 240u + i)) + 16.0f * age;
		float const x = fx + std::cos(turn) * out + east * 14.0f * age;
		float const y = fy + std::sin(turn) * out * 0.5f - rise;
		float const seed = Hash(fall.Seed, 260u + i);
		Puff(x, y, (3.5f + 8.0f * std::sqrt(age)) * size, seed, age, now, own[0] * day, own[1] * day, own[2] * day, 0.38f * (1.0f - age), depth - rise);
		GpuCfxShape mote = Shape(GPU_CFX_LIGHT, GPU_CFX_SCREEN, GPU_CFX_MOTE, seed, age, now, own[0], own[1], own[2], 0.55f * (1.0f - age));
		mote.P[0] = 0.35f;
		mote.P[1] = 1.0f;
		GpuCfx_Box(mote, x - 2.0f, y + 3.0f - 8.0f * age, 2.6f, 2.6f, depth - rise);
	}

	for (int i = 0; i < how.Shards; i++) {
		float const turn = 6.2831853f * (float(i) + Hash(fall.Seed, 300u + i)) / float(how.Shards);
		float const speed = 26.0f + 44.0f * Hash(fall.Seed, 320u + i);
		float const from = high * (0.25f + 0.60f * Hash(fall.Seed, 340u + i));
		float const throw_up = 30.0f + 60.0f * Hash(fall.Seed, 360u + i);
		float const lands = (throw_up + std::sqrt(throw_up * throw_up + 2.0f * GRAVITY * from)) / GRAVITY;
		float const life = lands + 0.7f;
		if (since <= 0.0f || since >= life) {
			continue;
		}
		float const flight = std::min(since, lands);
		float const lift = std::max(0.0f, from + throw_up * flight - 0.5f * GRAVITY * flight * flight);
		float const x = fx + std::cos(turn) * speed * flight;
		float const y = fy + std::sin(turn) * speed * 0.5f * flight;
		float const spin = 6.2831853f * Hash(fall.Seed, 380u + i) + 9.0f * flight * (Hash(fall.Seed, 390u + i) - 0.5f);
		float const length = (4.0f + 5.0f * Hash(fall.Seed, 400u + i)) * size;
		GpuCfxShape shard = Shape(GPU_CFX_WORLD, GPU_CFX_ALPHA, GPU_CFX_SHARD, Hash(fall.Seed, 420u + i), 0.0f, now, own[0], own[1], own[2],
			0.95f * std::clamp((life - since) / 0.5f, 0.0f, 1.0f));
		shard.P[0] = length;
		shard.P[1] = std::max(0.9f, length * 0.17f);
		float const z = depth - lift;
		GpuCfx_Oriented(shard, x, y - lift, std::cos(spin), std::sin(spin), -1.5f, length + 1.5f, length * 0.35f + 1.0f, z, z);
	}

	if (how.Way == WAY_BURN) {
		for (int i = 0; i < 10; i++) {
			float const age = (t - 0.1f * float(i)) / 1.3f;
			if (age <= 0.0f || age >= 1.0f) {
				continue;
			}
			float const rise = high * 0.5f * Hash(fall.Seed, 500u + i) + 26.0f * age;
			float const x = fx + (Hash(fall.Seed, 520u + i) - 0.5f) * wide * 0.8f + east * 16.0f * age * age;
			GpuCfxShape ember = Shape(GPU_CFX_LIGHT, GPU_CFX_SCREEN, GPU_CFX_MOTE, Hash(fall.Seed, 540u + i), age, now, 1.0f, 0.46f, 0.14f, 0.7f * (1.0f - age));
			ember.P[0] = 0.35f;
			ember.P[1] = 1.0f;
			ember.P[2] = 1.0f;
			GpuCfx_Box(ember, x, fy - rise, 2.8f, 2.8f, depth - rise);
		}
	}

	if (how.IsCharged && t < 0.42f) {
		float const left = 1.0f - t / 0.42f;
		float const calm = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED) ? 0.4f : 1.0f;
		float const top = fy - high * 0.8f;
		float const bias = depth - high * 0.8f;
		GpuCfxShape glow = Shape(GPU_CFX_LIGHT, GPU_CFX_SCREEN, GPU_CFX_GLOW, 0.0f, 0.0f, now, 0.55f, 0.95f, 1.0f, 0.8f * left * left * calm);
		glow.P[1] = 1.2f;
		GpuCfx_Box(glow, fx, top, high * 0.7f, high * 0.7f, bias);
		int const flicker = int(t / 0.07f) * (calm < 1.0f ? 0 : 1);
		for (int i = 0; i < 5; i++) {
			float const turn = 6.2831853f * (float(i) + Hash(fall.Seed + flicker, 600u + i)) / 5.0f;
			float const reach = high * (0.45f + 0.40f * Hash(fall.Seed + flicker, 620u + i));
			GpuCfxShape arc = Shape(GPU_CFX_LIGHT, GPU_CFX_SCREEN, GPU_CFX_LIGHTNING, Hash(fall.Seed + flicker, 640u + i), 0.0f, now, 0.62f, 0.90f, 1.0f, 0.9f * left * calm);
			arc.P[1] = 0.7f;
			arc.P[2] = 3.0f;
			arc.P[3] = 5.0f;
			GpuCfx_Line(arc, fx, top, fx + std::cos(turn) * reach, top + std::sin(turn) * reach * 0.8f, 16.0f, 11.0f, bias, bias);
		}
	}
}

} // namespace


void PlantFall::Destroyed(TerrainClass const & plant, TechnoClass const * source)
{
	Coord const at = plant.Render_Coord();
	ShapeSet const * const shape = (plant.Class != nullptr) ? static_cast<ShapeSet const *>(plant.Class->Get_Image_Data()) : nullptr;
	if (!GpuSprite_Skip_Cpu || shape == nullptr || plant.Class->IsRailPillar || !Visible(at)) {
		return;
	}
	Cell const cell = at.As_Cell();
	Fall fall;
	fall.Type = plant.Class;
	fall.At = at;
	fall.Start = RenderInterp::Game_Seconds();
	fall.Seed = uint32_t(cell.X) * 73856093u ^ uint32_t(cell.Y) * 19349663u ^ uint32_t(plant.Class->Fetch_Heap_ID()) * 83492791u;
	fall.Form = plant.Shown_Form();
	int const frames = std::max(shape->Get_Count() / 2, 1);
	if (plant.Class->Is_Living()) {
		LivingRound::Moment const moment = plant.Class->Living_Moment(cell);
		fall.Frame = moment.Frame;
		fall.Round = (float(moment.Frame) + moment.Share) / float(frames);
	} else if (plant.Class->IsAnimated) {
		fall.Frame = plant.Fetch_Stage();
		fall.Round = 0.5f * float(fall.Frame) / float(std::max(frames - 1, 1));
	}
	if (fall.Frame < 0 || fall.Frame >= frames) {
		return;
	}
	Rect const image = shape->Get_Rect(fall.Frame);
	fall.High = std::max(8.0f, float(shape->Get_Height() / 2 - image.Y - Below_Foot(*plant.Class)));
	fall.Wide = std::max(8.0f, float(image.Width));
	fall.How = Manner_Of(plant, fall.High);

	float x = Hash(fall.Seed, 1u) - 0.5f;
	float y = Hash(fall.Seed, 2u) - 0.5f;
	if (source != nullptr) {
		Coord const from = source->Center_Coord();
		x += 0.02f * float(at.X - from.X);
		y += 0.02f * float(at.Y - from.Y);
	}
	float const length = std::max(std::sqrt(x * x + y * y), 0.001f);
	fall.Dir[0] = x / length;
	fall.Dir[1] = -y / length;

	int const tints[3] = { plant.Class->LightRedTint, plant.Class->LightGreenTint, plant.Class->LightBlueTint };
	int const most = std::max({ tints[0], tints[1], tints[2] });
	if (most > std::min({ tints[0], tints[1], tints[2] })) {
		for (int c = 0; c < 3; c++) {
			fall.Colour[c] = std::max(0.08f, float(tints[c]) / float(most));
		}
	}

	if (_Falls.size() >= MOST) {
		_Falls.erase(_Falls.begin());
	}
	_Falls.push_back(fall);
}


void PlantFall::Draw(void)
{
	if (_Falls.empty() || !GpuSprite_Skip_Cpu || TacticalMap == nullptr || LogicalSurface == nullptr) {
		return;
	}
	double const now = RenderInterp::Game_Seconds();
	std::erase_if(_Falls, [now](Fall const & fall) { return now < fall.Start || now - fall.Start >= fall.How.Seconds; });

	for (Fall const & fall : _Falls) {
		TerrainTypeClass const & type = *fall.Type;
		ShapeSet const * const shape = static_cast<ShapeSet const *>(type.Get_Image_Data());
		Point2D foot;
		if (shape == nullptr || !Visible(fall.At) || !TacticalMap->Coord_To_Pixel(fall.At, foot)) {
			continue;
		}
		float const t = float(now - fall.Start);
		CellClass & cell = Map[fall.At.As_Cell()];
		if (cell.Drawer == nullptr) {
			cell.Init_Drawer();
		}
		int const lift = TreeLift_Pixels(cell);
		foot.Y -= lift;
		int const zadjust = -Tactical::Z_Lepton_To_Pixel(fall.At.Z) + TreeLift::Depth(lift);

		// As TerrainClass::Draw_It picks them.
		LightConvertClass * base = nullptr;
		int brightness, tint, alt, red, green, blue;
		cell.Pick_Gpu_Base_Drawer(base, brightness, tint, alt, red, green, blue);
		ConvertClass * drawer = type.Ground_Drawer((base != nullptr) ? base : cell.Drawer);
		int const above = Below_Foot(type);
		if (type.IsTiberiumSpawn && !type.Is_Living()) {
			drawer = TiberiumDrawer;
			tint = brightness;
		} else {
			ConvertClass * const own = (type.Is_Living() && !type.IsTheater) ? type.Living_Drawer(cell) : (TiberiumFlora::Stage(&type) > 0) ? TiberiumFlora::Drawer(cell) : nullptr;
			if (own != nullptr) {
				drawer = own;
			}
		}
		if (drawer == nullptr) {
			continue;
		}

		TheaterArtScope const theater_art(true);
		Tc32FormScope const form(fall.Form);
		if (t < 0.6f * FALL_S) {
			GpuSprite_Set_Shadow_Pull(-0.25f * Smooth(t / (0.6f * FALL_S)));
			Draw_Shape(*LogicalSurface, *cell.Drawer, shape, fall.Frame + shape->Get_Count() / 2, foot + Point2D(0, above), TacticalRect,
				ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZGRAD | SHAPE_DARKEN), nullptr, zadjust - 3);
			GpuSprite_Set_Shadow_Pull(0.0f);
		}
		if (!Draw_Model(fall, foot, zadjust, tint, base, t)) {
			Draw_Picture(fall, *shape, *drawer, foot, above, zadjust, tint, t);
		}
		Draw_Bits(fall, foot, zadjust, t);
	}
}


void PlantFall::Clear(void)
{
	_Falls.clear();
	TerrainClass::Clear_Trodden();
}
