/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "flare.h"

#include <objidl.h>

#include "_keyboar.h"
#include "_map.h"
#include "_rules.h"
#include "_tactica.h"
#include "accessoptions.h"
#include "aircraft.h"
#include "fly.h"
#include "airctype.h"
#include "anim.h"
#include "animtype.h"
#include "beacon.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "command.h"
#include "conquer.h"
#include "data.h"
#include "dbgprint.h"
#include "devoptions.h"
#include "dropmode.h"
#include "event.h"
#include "gamemode.h"
#include "globals.h"
#include "goptions.h"
#include "gpucfx.h"
#include "gpulight.h"
#include "gputerrain.h"
#include "house.h"
#include "houstype.h"
#include "ion.h"
#include "language/language.h"
#include "map.h"
#include "msglist.h"
#include "options.h"
#include "ordermode.h"
#include "radar.h"
#include "revent.h"
#include "renderinterp.h"
#include "rules.h"
#include "session.h"
#include "shellscreen.h"
#include "spatialaudio.h"
#include "startdelivery.h"
#include "suprtype.h"
#include "tactical.h"
#include "voc.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <string>
#include <unordered_map>

namespace {

using FlareLogic::FlareKind;
using FlareLogic::FlareRgb;
using FlareLogic::FlareTint;

unsigned const FLARE_SAVE_VERSION = 1;
int const FLARE_MAX_HOUSES = 64;
int const FLARE_SIGHT_REFRESH = 15;
int const FLARE_SOS_PING_INTERVAL = 75;

struct ActiveFlare {
	uint32_t Id = 0;
	int House = -1;
	FlareKind Kind = FlareKind::NONE;
	Cell Where = CELL_NONE;
	int StartFrame = 0;
	int DurationFrames = 0;
	uint8_t Flags = 0;
};

std::vector<ActiveFlare> _Flares;
uint32_t _NextId = 1;
int _LastDropFrame[FLARE_MAX_HOUSES][4] = {};

// Local UI placement state (never saved or synced).
FlareKind _PlacingKind = FlareKind::NONE;

bool Local_Player_May_Drop(void)
{
	if (PlayerPtr == NULL || !ScenarioActive || !GameActive || Debug_Map) {
		return false;
	}
	if (PlayerPtr->IsObserver || PlayerPtr->IsDefeated || Session.Play) {
		return false;
	}
	return Rulesets::Is_Definitive();
}

bool House_Has_Illum_Tech(HouseClass const * house)
{
	if (house == NULL) {
		return false;
	}
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const * b = Buildings[i];
		if (b == NULL || !b->IsActive || b->IsInLimbo || b->House != house || b->Class == NULL) {
			continue;
		}
		if (b->Class->IsRadar || b->Class->ToBuild == RTTI_INFANTRYTYPE) {
			return true;
		}
	}
	return false;
}

bool Cooldown_Ready(int house_id, FlareKind kind)
{
	if (house_id < 0 || house_id >= FLARE_MAX_HOUSES) {
		return false;
	}
	int const ki = static_cast<int>(kind);
	if (ki < 1 || ki > 3) {
		return false;
	}
	int const last = _LastDropFrame[house_id][ki];
	int const cd = FlareLogic::Cooldown_Frames(kind);
	return (last <= 0) || (Frame - last >= cd);
}

void Play_Flare_Sound(FlareKind kind, Coord const & at)
{
	if (kind == FlareKind::LANDING) {
		VocType voc = VocClass::From_Name("DSAPING1");
		if (voc == VOC_NONE) {
			voc = Rule->GenericBeep;
		}
		Sound_Effect(voc, at);
		return;
	}
	VocType voc = VocClass::From_Name(kind == FlareKind::ILLUMINATION ? "FLAREPOP" : "SPARK1");
	if (voc == VOC_NONE) {
		voc = Rule->GenericClick;
	}
	Sound_Effect(voc, at);
}

void Reveal_For_Flare(ActiveFlare const & f)
{
	if (f.House < 0 || f.House >= Houses.Count() || Houses[f.House] == NULL) {
		return;
	}
	int const radius = FlareLogic::Sight_Radius_Cells(f.Kind);
	if (radius <= 0 || !Map.In_Local_Radar(f.Where)) {
		return;
	}
	Coord c = f.Where.As_Coord();
	c.Z = Map.Get_Height_GL(c);
	HouseClass * owner = Houses[f.House];
	Map.Sight_From(c, radius, owner, false);
	for (int hi = 0; hi < Houses.Count(); hi++) {
		HouseClass * h = Houses[hi];
		if (h != NULL && h != owner && owner->Is_Ally(h)) {
			Map.Sight_From(c, radius, h, false);
		}
	}
}

void Post_Flare_Notice(HouseClass const * house, char const * text)
{
	if (house == NULL || text == NULL) {
		return;
	}
	TextPrintType const style = TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW);
	Session.Messages.Add_Message(NULL, 0, text, house->Scheme, style, int(Rule->MessageDelay * TICKS_PER_MINUTE));
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
}

class DropIllumFlareCommandClass : public CommandClass {
	public:
		virtual char const * Get_Unique_Name(void) const override { return "DropIllumFlare"; }
		virtual char const * Get_Display_Name(void) const override { return "Drop illumination flare"; }
		virtual char const * Get_Category(void) const override { return Fetch_String(TXT_INTERFACE); }
		virtual char const * Get_Description(void) const override {
			return "Click the battlefield to launch a magnesium parachute illumination flare that lights dark terrain, counters night accuracy penalties, and reveals nearby fog for 25 seconds (requires Barracks or Radar).";
		}
		virtual void Execute(void) const override {
			Flare::Toggle_Placement(FlareKind::ILLUMINATION);
		}
};

class DropEmergencyFlareCommandClass : public CommandClass {
	public:
		virtual char const * Get_Unique_Name(void) const override { return "DropEmergencyFlare"; }
		virtual char const * Get_Display_Name(void) const override { return "Drop emergency flare"; }
		virtual char const * Get_Category(void) const override { return Fetch_String(TXT_INTERFACE); }
		virtual char const * Get_Description(void) const override {
			return "Click explored ground to toss a burning emergency flare that marks a distress rally point, pings allied radar, and lights nearby terrain for 30 seconds.";
		}
		virtual void Execute(void) const override {
			Flare::Toggle_Placement(FlareKind::EMERGENCY);
		}
};

// Render-side projection helpers matching shaderfx.cpp.
// Decided from its two names, once for each pair of them.
static bool Is_Crash_Asset(BuildingTypeClass const & type)
{
	static std::unordered_map<std::string, bool> _known;
	static std::string _name;
	char const * const ini = type.IniName;
	char const * const graphic = type.Graphic_Name();
	_name.assign(ini).append(1, '|').append(graphic);
	auto const known = _known.find(_name);
	return(known != _known.end() ? known->second : _known.emplace(_name, FlareLogic::Is_Ambient_Emergency_Crash_Asset(ini, graphic)).first->second);
}

static inline float Flare_Hash(unsigned id, unsigned salt)
{
	unsigned h = id * 747796405u + salt * 2891336453u + 17u;
	h = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
	h = (h >> 22u) ^ h;
	return static_cast<float>(h & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

static inline bool Flare_Visible(Coord const & at)
{
	if (!Map.In_Local_Radar(at.As_Cell())) {
		return false;
	}
	return !Map.Is_Shrouded_Apparent(at) && !Map.Is_Fogged_Apparent(at);
}

// Campaign flares and flares of nobody's house keep their stock colors.
static FlareTint Owner_Tint(HouseClass const * house)
{
	FlareTint tint;
	if (Session.Type == GAME_NORMAL || house == NULL || house->Class == NULL || house->Class->IsMultiplayPassive) {
		return tint;
	}
	RGBClass const & c = house->RemapColorRGB;
	tint.IsHouse = true;
	tint.Color = FlareLogic::House_Flare_Color(c.Get_Red(), c.Get_Green(), c.Get_Blue());
	return tint;
}

static FlareTint Owner_Tint(int house_id)
{
	return Owner_Tint((house_id >= 0 && house_id < Houses.Count()) ? Houses[house_id] : NULL);
}

template <class T>
static inline void Set_Color(T & shape, FlareRgb const & c)
{
	shape.R = c.R;
	shape.G = c.G;
	shape.B = c.B;
}

// The puff shader's own under-glow is always orange, so a house-colored puff carries its glow in its body color.
static inline void Glow_In_House_Color(GpuCfxShape & puff, FlareTint const & tint)
{
	if (!tint.IsHouse) {
		return;
	}
	float const glow = 0.5f * puff.P[3];
	puff.R = std::min(1.0f, puff.R + glow * tint.Color.R);
	puff.G = std::min(1.0f, puff.G + glow * tint.Color.G);
	puff.B = std::min(1.0f, puff.B + glow * tint.Color.B);
	puff.P[3] = 0.0f;
}

static constexpr int MAX_TRANSPORT_LZS = 8;

static bool Transport_LZ(AircraftClass const * a, Coord & lz)
{
	if (PlayerPtr == NULL || !a || !a->IsActive || a->IsInLimbo || !a->Class || !a->House || !a->NavCom) return false;
	if (a->House != PlayerPtr && !PlayerPtr->IsObserver && !PlayerPtr->Is_Ally(a->House)) return false;
	auto const mission = a->Get_Mission();
	bool const delivery = mission == MISSION_MOVE && StartDelivery::Is_Held(a);
	if (!delivery && !a->Class->IsCarryall && !a->Class->IsDropship) return false;
	auto * fly = dynamic_cast<FlyLocomotionClass *>(a->Locomotion.GetInterfacePtr());
	bool const carrying = mission == MISSION_MOVE && a->Class->IsCarryall && fly && fly->Is_Moving_Now()
		&& (a->Has_Toted_Vehicle() || a->NavCom->RTTI == RTTI_UNIT);
	if (!delivery && !carrying && mission != MISSION_UNLOAD && !(fly && fly->Is_Landing_Now())) return false;
	Coord const at = a->Center_Coord();
	if (a->Visual_Character() == VISUAL_HIDDEN || !Flare_Visible(at)) return false;
	lz = a->NavCom->Center_Coord();
	if (!Map.In_Local_Radar(lz.As_Cell()) || std::max(std::abs(at.X - lz.X), std::abs(at.Y - lz.Y)) > 8 * CELL_LEPTON) return false;
	lz.Z = Map.Get_Height_GL(lz);
	return Flare_Visible(lz);
}

static inline bool Flare_Project(Coord const & c, float & x, float & y)
{
	Point2D p(0, 0);
	if (TacticalMap == nullptr || !TacticalMap->Coord_To_Pixel(c, p)) {
		return false;
	}
	x = static_cast<float>(p.X);
	y = static_cast<float>(p.Y);
	return true;
}

static inline float Flare_Depth(Coord const & c, float bias = 2.0f)
{
	return -static_cast<float>(Tactical::Z_Lepton_To_Pixel(c.Z)) - bias;
}

static inline float Flare_Ground_Depth(Coord const & at, float margin = 2.0f)
{
	Cell const cell = at.As_Cell();
	Coord g = at;
	g.Z = Map.Get_Height_GL(at);
	float x = 0.0f, y = 0.0f;
	if (!Flare_Project(g, x, y)) {
		return Flare_Depth(g, margin);
	}
	int stored = 0;
	if (GpuTerrain_Ground_Depth(cell.X, cell.Y, static_cast<int>(x), static_cast<int>(y), &stored)) {
		return static_cast<float>(stored) - (32768.0f - std::floor(y)) - margin;
	}
	return Flare_Depth(g, margin);
}

static inline void Submit_World_Point_Light(
	Coord const & at,
	float z_lift,
	float reach,
	float r,
	float g,
	float b,
	float strength,
	int extra_flags = 0,
	float kz = 0.45f)
{
	if (strength <= 0.01f || reach <= 32.0f || TacticalMap == nullptr) {
		return;
	}
	float sx = 0.0f, sy = 0.0f;
	if (!Flare_Project(at, sx, sy)) {
		return;
	}
	float const margin = reach * (33.94f / static_cast<float>(CELL_LEPTON)) + 256.0f;
	if (sx < -margin || sy < -margin
		|| sx > static_cast<float>(TacticalRect.Width) + margin
		|| sy > static_cast<float>(TacticalRect.Height) + margin) {
		return;
	}
	GpuWorldLight l;
	l.Kind = GPU_LIGHT_POINT;
	l.Flags = GPU_LIGHT_SHADOW | extra_flags;
	l.X = static_cast<float>(at.X);
	l.Y = static_cast<float>(at.Y);
	l.Z = static_cast<float>(at.Z) + z_lift;
	l.Reach = reach;
	l.KZ = kz;
	l.R = std::clamp(r * strength, 0.0f, 1.0f);
	l.G = std::clamp(g * strength, 0.0f, 1.0f);
	l.B = std::clamp(b * strength, 0.0f, 1.0f);
	l.ShadowZ = l.Z;
	l.Clear = 72.0f;
	l.ScreenX = sx;
	l.ScreenY = sy;
	l.ScreenR = reach * 0.16f;
	GpuLight_Add(GPU_LIGHT_WORLD, l);
}

static inline void Submit_Optical_Flare(
	Coord const & at,
	float r,
	float g,
	float b,
	float strength,
	float rad_px,
	bool streak)
{
	if (strength <= 0.02f || TacticalMap == nullptr) {
		return;
	}
	float sx = 0.0f, sy = 0.0f;
	if (!Flare_Project(at, sx, sy)) {
		return;
	}
	if (sx < -48.0f || sy < -48.0f
		|| sx > static_cast<float>(TacticalRect.Width) + 48.0f
		|| sy > static_cast<float>(TacticalRect.Height) + 48.0f) {
		return;
	}
	float const s = std::clamp(strength, 0.0f, 1.0f);
	float const depth_row = static_cast<float>(at.X + at.Y) * (12.0f / 256.0f) - static_cast<float>(TacticalMap->TacPixelY) + 48.0f;

	// Outer colored halo.
	GpuWorldLight halo;
	halo.Kind = GPU_LIGHT_FLARE;
	halo.Flags = GPU_LIGHT_UNIT_FLARE;
	halo.X = sx;
	halo.Y = sy;
	halo.Z = depth_row;
	halo.Reach = rad_px * 2.4f;
	halo.R = r * s * 0.48f;
	halo.G = g * s * 0.48f;
	halo.B = b * s * 0.48f;
	GpuLight_Add(GPU_LIGHT_WORLD, halo);

	// Hot core (+ optional horizontal anamorphic streak).
	GpuWorldLight core = halo;
	core.Flags = GPU_LIGHT_UNIT_FLARE | (streak ? GPU_LIGHT_STREAK : 0);
	core.Reach = rad_px;
	core.R = (0.55f + 0.45f * r) * s;
	core.G = (0.55f + 0.45f * g) * s;
	core.B = (0.55f + 0.45f * b) * s;
	GpuLight_Add(GPU_LIGHT_WORLD, core);
}

static inline void Compute_Aircraft_Downwash(Coord const & at, float & out_dx, float & out_dy, float & out_strength)
{
	out_dx = 0.0f;
	out_dy = 0.0f;
	out_strength = 0.0f;
	for (int i = 0; i < Aircraft.Count(); i++) {
		AircraftClass const * a = Aircraft[i];
		if (a == nullptr || !a->IsActive || a->IsInLimbo || a->HeightAGL <= 0 || a->HeightAGL > 420) {
			continue;
		}
		Coord const ap = a->Center_Coord();
		float const dx = static_cast<float>(at.X - ap.X);
		float const dy = static_cast<float>(at.Y - ap.Y);
		float const dist = std::sqrt(dx * dx + dy * dy);
		if (dist < 420.0f) {
			float const alt_k = 1.0f - std::clamp(static_cast<float>(a->HeightAGL) / 420.0f, 0.0f, 1.0f);
			float const dist_k = 1.0f - dist / 420.0f;
			float const s = alt_k * dist_k;
			if (s > out_strength) {
				out_strength = s;
				if (dist > 8.0f) {
					out_dx = dx / dist;
					out_dy = dy / dist;
				} else {
					out_dx = 0.707f;
					out_dy = 0.707f;
				}
			}
		}
	}
}

void Draw_Emergency_Road_Flare_FX(Coord const & at, unsigned seed, float now, float env, FlareTint const & tint, bool reduced)
{
	if (!GpuCfx_Can_Record(16) || env <= 0.02f) {
		return;
	}
	float px = 0.0f, py = 0.0f;
	if (!Flare_Project(at, px, py)) {
		return;
	}
	float const flick = FlareLogic::Emergency_Flicker(seed, static_cast<double>(now), reduced);
	float const z = Flare_Depth(at, 8.0f);
	float const gz = Flare_Ground_Depth(at, 2.0f);

	// Charred ground heat ring under the burning road canister.
	GpuCfxShape wash;
	wash.List = GPU_CFX_GROUND;
	wash.Blend = GPU_CFX_SCREEN;
	wash.Kind = GPU_CFX_GLOW;
	wash.Time = now;
	Set_Color(wash, tint.Or(1.0f, 0.14f, 0.08f));
	wash.A = 0.34f * env * flick;
	wash.P[1] = 1.8f;
	GpuCfx_Box(wash, px + 0.5f, py + 0.5f, 18.0f, 9.5f, gz);

	// Burning magnesium flame core at canister tip.
	GpuCfxShape core;
	core.List = GPU_CFX_LIGHT;
	core.Blend = GPU_CFX_SCREEN;
	core.Kind = GPU_CFX_GLOW;
	core.Seed = Flare_Hash(seed, 3u);
	core.Time = now;
	Set_Color(core, tint.Or(1.0f, 0.72f, 0.62f, 0.62f));
	core.A = 0.92f * env * flick;
	core.P[1] = 2.6f;
	core.Upright = true;
	GpuCfx_Box(core, px + 0.5f, py - 1.5f, 5.5f, 5.0f, z);

	// Inner chemical halo.
	GpuCfxShape halo = core;
	Set_Color(halo, tint.Or(1.0f, 0.16f, 0.10f));
	halo.A = 0.62f * env * flick;
	halo.P[1] = 1.6f;
	GpuCfx_Box(halo, px + 0.5f, py - 1.5f, 14.0f, 11.5f, z);

	// Dense backlit wind-drifted smoke plume (5 lobes).
	for (int k = 0; k < 5; k++) {
		float const h1 = Flare_Hash(seed, 20u + static_cast<unsigned>(k));
		float const h2 = Flare_Hash(seed, 40u + static_cast<unsigned>(k));
		float const u = std::fmod(now * 0.42f + static_cast<float>(k) * 0.20f + h1 * 0.15f, 1.0f);
		float const rise = (10.0f + 32.0f * u) * (0.85f + 0.3f * h2);
		float const drift_x = (14.0f + 10.0f * h1) * u;
		float const drift_y = -rise + (h2 - 0.5f) * 5.0f * u;
		GpuCfxShape p;
		p.List = GPU_CFX_WORLD;
		p.Blend = GPU_CFX_ALPHA;
		p.Kind = GPU_CFX_PUFF;
		p.Seed = h1;
		p.Age = u;
		p.Time = now;
		p.R = 0.68f - 0.24f * u;
		p.G = 0.24f - 0.06f * u;
		p.B = 0.22f - 0.05f * u;
		if (tint.IsHouse) {
			float const dye = 0.48f * (1.0f - 0.45f * u);
			p.R = 0.20f - 0.04f * u + dye * tint.Color.R;
			p.G = 0.20f - 0.04f * u + dye * tint.Color.G;
			p.B = 0.20f - 0.04f * u + dye * tint.Color.B;
		}
		p.A = 0.52f * env * std::sin(std::clamp(u, 0.0f, 1.0f) * 3.14159265f);
		p.P[0] = (6.5f + 11.0f * u) * (0.85f + 0.3f * h2);
		p.P[2] = 0.72f;
		p.P[3] = (1.0f - u) * (1.0f - u) * 0.92f * flick;	// Under-glow near canister.
		Glow_In_House_Color(p, tint);
		GpuCfx_Box(p, px + drift_x + 0.5f, py + drift_y + 0.5f, p.P[0], p.P[0] * 0.85f, z - 2.0f);
	}

	// Sputtering molten slag spark streaks (4 short ballistic arcs).
	int const sparks = reduced ? 2 : 4;
	for (int s = 0; s < sparks; s++) {
		float const rate = 2.6f + 0.9f * Flare_Hash(seed, 70u + static_cast<unsigned>(s));
		float const cycle = now * rate + Flare_Hash(seed, 90u + static_cast<unsigned>(s));
		unsigned const step = static_cast<unsigned>(cycle);
		float const su = cycle - std::floor(cycle);
		float const ang = -1.57f + (Flare_Hash(seed ^ step, 100u + static_cast<unsigned>(s)) - 0.5f) * 2.1f;
		float const spd = 12.0f + 16.0f * Flare_Hash(seed ^ step, 120u + static_cast<unsigned>(s));
		float const x0 = px + std::cos(ang) * spd * su;
		float const y0 = py - 2.0f + std::sin(ang) * spd * su + 12.0f * su * su;
		float const x1 = x0 + std::cos(ang) * 4.0f;
		float const y1 = y0 + std::sin(ang) * 4.0f + 2.5f * su;
		GpuCfxShape tr;
		tr.List = GPU_CFX_LIGHT;
		tr.Blend = GPU_CFX_SCREEN;
		tr.Kind = GPU_CFX_TRACER;
		tr.Time = now;
		Set_Color(tr, tint.Or(1.0f, 0.52f, 0.24f, 0.25f));
		tr.A = 0.88f * env * (1.0f - su);
		tr.P[1] = 1.0f;
		GpuCfx_Line(tr, x0, y0, x1, y1, 1.5f, 0.5f, z + 1.0f, z + 1.0f);
	}
}

void Draw_Landing_Flare_FX(Coord const & at, unsigned seed, float now, float env, bool contested, FlareTint const & tint, bool reduced)
{
	if (!GpuCfx_Can_Record(14) || env <= 0.02f) {
		return;
	}
	float px = 0.0f, py = 0.0f;
	if (!Flare_Project(at, px, py)) {
		return;
	}
	FlareTint const dye = contested ? FlareTint() : tint;
	FlareRgb const color = contested ? FlareRgb{1.00f, 0.74f, 0.18f} : dye.Or(0.28f, 1.00f, 0.44f);
	float const cr = color.R;
	float const cg = color.G;
	float const cb = color.B;
	float const strobe = FlareLogic::Landing_Strobe_Envelope(static_cast<double>(now), reduced);
	float const z = Flare_Depth(at, 8.0f);
	float const gz = Flare_Ground_Depth(at, 2.0f);

	float dwx = 0.0f, dwy = 0.0f, dws = 0.0f;
	Compute_Aircraft_Downwash(at, dwx, dwy, dws);
	// Convert world-plane downwash direction to dimetric screen offset.
	float const s_dwx = (dwx - dwy) * 0.707f;
	float const s_dwy = (dwx + dwy) * 0.353f;

	// Subtle tactical LZ pulse ring on the ground.
	GpuCfxShape ring;
	ring.List = GPU_CFX_LIGHT;
	ring.Blend = GPU_CFX_SCREEN;
	ring.Kind = GPU_CFX_RING;
	ring.Time = now;
	ring.R = cr;
	ring.G = cg;
	ring.B = cb;
	ring.A = 0.34f * env * (0.45f + 0.55f * strobe);
	ring.P[2] = 0.68f;
	ring.P[3] = 0.10f;
	GpuCfx_Box(ring, px + 0.5f, py + 0.5f, 22.0f, 11.0f, gz);

	// Tall, cohesive wind-sheared volumetric tactical signal smoke plume (8 overlapping lobes).
	for (int k = 0; k < 8; k++) {
		float const h1 = Flare_Hash(seed, 11u + static_cast<unsigned>(k));
		float const h2 = Flare_Hash(seed, 31u + static_cast<unsigned>(k));
		float const u = std::fmod(now * 0.30f + static_cast<float>(k) * 0.125f + h1 * 0.06f, 1.0f);
		float const rise = (5.0f + 42.0f * u) * (1.0f - 0.50f * dws) * (0.90f + 0.20f * h2);
		float const curl = std::sin(u * 5.2f + h1 * 6.2831853f) * (2.5f + 4.0f * u);
		float const wind_x = (13.0f + 9.0f * h1) * u + curl + s_dwx * 38.0f * dws * u;
		float const wind_y = -rise + s_dwy * 24.0f * dws * u;
		GpuCfxShape p;
		p.List = GPU_CFX_WORLD;
		p.Blend = GPU_CFX_ALPHA;
		p.Kind = GPU_CFX_PUFF;
		p.Seed = h1;
		p.Age = u;
		p.Time = now;
		p.R = 0.22f + 0.48f * cr * (1.0f - 0.35f * u);
		p.G = 0.22f + 0.52f * cg * (1.0f - 0.30f * u);
		p.B = 0.22f + 0.44f * cb * (1.0f - 0.35f * u);
		p.A = 0.44f * env * std::sin(std::clamp(u, 0.0f, 1.0f) * 3.14159265f);
		p.P[0] = (9.0f + 14.5f * u) * (0.88f + 0.24f * h2) * (1.0f + 0.35f * dws);
		p.P[2] = 0.68f;
		float const base_lit = std::max(0.0f, 1.0f - u * 2.4f);
		p.P[3] = base_lit * base_lit * 0.85f;	// Luminous base flare under-glow near canister only.
		Glow_In_House_Color(p, dye);
		GpuCfx_Box(p, px + wind_x + 0.5f, py + wind_y + 0.5f, p.P[0], p.P[0] * 0.86f, z - 2.0f);
	}

	// Ground canister pyrotechnic flame + LZ strobe pip.
	GpuCfxShape flare;
	flare.List = GPU_CFX_LIGHT;
	flare.Blend = GPU_CFX_SCREEN;
	flare.Kind = GPU_CFX_GLOW;
	flare.Time = now;
	flare.R = 0.55f + 0.45f * cr;
	flare.G = 0.55f + 0.45f * cg;
	flare.B = 0.55f + 0.45f * cb;
	flare.A = (0.58f + 0.36f * strobe) * env;
	flare.P[1] = 2.2f;
	flare.Upright = true;
	GpuCfx_Box(flare, px + 0.5f, py - 1.0f, 9.5f, 8.0f, z + 2.0f);
}

void Draw_Illumination_Flare_FX(Coord const & air_pos, Coord const & ground_pos, unsigned seed, float now, float env, FlareTint const & tint, bool reduced)
{
	if (!GpuCfx_Can_Record(16) || env <= 0.02f) {
		return;
	}
	float ax = 0.0f, ay = 0.0f;
	if (!Flare_Project(air_pos, ax, ay)) {
		return;
	}
	float const sway = std::sin(now * 2.1f + Flare_Hash(seed, 5u) * 6.2831853f) * 3.8f;
	ax += sway;
	float const z = Flare_Depth(air_pos, 14.0f);
	float const flick = reduced ? (0.88f + 0.08f * std::sin(now * 4.0f)) : (0.86f + 0.14f * std::sin(now * 19.0f + Flare_Hash(seed, 7u) * 6.28f));

	// Small olive parachute canopy suspended above the burning magnesium star.
	float const chute_x = ax - sway * 0.45f;
	float const chute_y = ay - 22.0f;
	GpuCfxShape shroud_l;
	shroud_l.List = GPU_CFX_WORLD;
	shroud_l.Blend = GPU_CFX_ALPHA;
	shroud_l.Kind = GPU_CFX_TRACER;
	shroud_l.Time = now;
	shroud_l.R = 0.72f;
	shroud_l.G = 0.70f;
	shroud_l.B = 0.60f;
	shroud_l.A = 0.48f * env;
	shroud_l.P[1] = 0.8f;
	GpuCfx_Line(shroud_l, chute_x - 6.5f, chute_y + 2.0f, ax, ay - 2.0f, 0.9f, 0.0f, z - 2.0f, z - 1.0f);
	GpuCfx_Line(shroud_l, chute_x + 6.5f, chute_y + 2.0f, ax, ay - 2.0f, 0.9f, 0.0f, z - 2.0f, z - 1.0f);

	GpuCfxShape canopy;
	canopy.List = GPU_CFX_WORLD;
	canopy.Blend = GPU_CFX_ALPHA;
	canopy.Kind = GPU_CFX_PUFF;
	canopy.Seed = Flare_Hash(seed, 13u);
	canopy.Age = 0.25f;
	canopy.Time = now;
	canopy.R = 0.44f;
	canopy.G = 0.47f;
	canopy.B = 0.35f;
	canopy.A = 0.82f * env;
	canopy.P[0] = 9.0f;
	canopy.P[2] = 0.25f;
	canopy.P[3] = 0.55f * env;	// Under-lighting from the magnesium star below.
	Glow_In_House_Color(canopy, tint);
	GpuCfx_Box(canopy, chute_x + 0.5f, chute_y + 0.5f, 9.5f, 5.5f, z - 1.0f);

	// Trailing wispy smoke ribbon drifting from the descending flare.
	for (int k = 0; k < 4; k++) {
		float const h1 = Flare_Hash(seed, 40u + static_cast<unsigned>(k));
		float const u = std::fmod(now * 0.48f + static_cast<float>(k) * 0.25f + h1 * 0.1f, 1.0f);
		GpuCfxShape s;
		s.List = GPU_CFX_WORLD;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_PUFF;
		s.Seed = h1;
		s.Age = u;
		s.Time = now;
		Set_Color(s, tint.Or(0.84f, 0.82f, 0.76f, 0.30f));
		s.A = 0.24f * env * (1.0f - u);
		s.P[0] = 4.5f + 8.5f * u;
		s.P[2] = 0.55f;
		s.P[3] = (1.0f - u) * 0.45f;
		Glow_In_House_Color(s, tint);
		GpuCfx_Box(s, ax + 14.0f * u + 0.5f, ay - 16.0f * u + 0.5f, s.P[0], s.P[0] * 0.8f, z - 3.0f);
	}

	// Intense magnesium star core (4600K, white-hot at any tint) + wide atmospheric halo.
	GpuCfxShape halo;
	halo.List = GPU_CFX_LIGHT;
	halo.Blend = GPU_CFX_SCREEN;
	halo.Kind = GPU_CFX_GLOW;
	halo.Time = now;
	Set_Color(halo, tint.Or(1.00f, 0.94f, 0.78f));
	halo.A = 0.52f * env * flick;
	halo.P[1] = 1.5f;
	halo.Upright = true;
	GpuCfx_Box(halo, ax + 0.5f, ay + 0.5f, 24.0f, 22.0f, z + 1.0f);

	GpuCfxShape core = halo;
	core.R = 1.00f;
	core.G = 0.98f;
	core.B = 0.92f;
	core.A = 0.96f * env * flick;
	core.P[1] = 3.0f;
	GpuCfx_Box(core, ax + 0.5f, ay + 0.5f, 7.5f, 7.5f, z + 2.0f);

	// Occasional falling hot magnesium ember.
	float const em_u = std::fmod(now * 1.4f + Flare_Hash(seed, 88u), 1.0f);
	GpuCfxShape mote;
	mote.List = GPU_CFX_LIGHT;
	mote.Blend = GPU_CFX_SCREEN;
	mote.Kind = GPU_CFX_MOTE;
	mote.Time = now;
	Set_Color(mote, tint.Or(1.00f, 0.94f, 0.72f));
	mote.A = 0.80f * env * (1.0f - em_u);
	GpuCfx_Box(mote, ax + std::sin(em_u * 6.0f) * 3.0f, ay + 4.0f + 28.0f * em_u * em_u, 2.5f, 2.5f, z + 1.0f);

	(void)ground_pos;
}

} // namespace

namespace Flare {

void Clear(void)
{
	_Flares.clear();
	_NextId = 1;
	std::memset(_LastDropFrame, 0, sizeof(_LastDropFrame));
	_PlacingKind = FlareKind::NONE;
}

unsigned CRC(void)
{
	unsigned h = static_cast<unsigned>(_Flares.size()) * 131u + _NextId;
	for (ActiveFlare const & f : _Flares) {
		h = h * 33u + f.Id;
		h = h * 33u + static_cast<unsigned>(f.House + 1);
		h = h * 33u + static_cast<unsigned>(f.Kind);
		h = h * 33u + static_cast<unsigned>((f.Where.X << 16) ^ f.Where.Y);
		h = h * 33u + static_cast<unsigned>(f.StartFrame);
		h = h * 33u + static_cast<unsigned>(f.DurationFrames);
		h = h * 33u + static_cast<unsigned>(f.Flags);
	}
	return h;
}

bool Spawn(int house_id, FlareKind kind, Cell const & where, int duration_override, uint8_t flags)
{
	if (!FlareLogic::Is_Valid_Kind(static_cast<uint8_t>(kind)) || !Map.In_Local_Radar(where)) {
		return false;
	}
	int const dur = (duration_override > 0) ? duration_override : FlareLogic::Burn_Duration_Frames(kind);
	if (dur <= 0) {
		return false;
	}

	// Enforce per-house cap by expiring the oldest flare of the same house + kind.
	if (house_id >= 0) {
		int count = 0;
		int oldest_idx = -1;
		for (int i = 0; i < static_cast<int>(_Flares.size()); i++) {
			if (_Flares[static_cast<size_t>(i)].House == house_id && _Flares[static_cast<size_t>(i)].Kind == kind) {
				if (oldest_idx < 0) {
					oldest_idx = i;
				}
				count++;
			}
		}
		if (count >= FlareLogic::MAX_PER_HOUSE && oldest_idx >= 0) {
			_Flares.erase(_Flares.begin() + oldest_idx);
		}
	}
	if (static_cast<int>(_Flares.size()) >= FlareLogic::MAX_FLARES_TOTAL) {
		_Flares.erase(_Flares.begin());
	}

	ActiveFlare f;
	f.Id = _NextId++;
	f.House = house_id;
	f.Kind = kind;
	f.Where = where;
	f.StartFrame = Frame;
	f.DurationFrames = dur;
	f.Flags = flags;
	_Flares.push_back(f);

	Reveal_For_Flare(f);

	Coord at = where.As_Coord();
	at.Z = Map.Get_Height_GL(at);
	if (Flare_Visible(at) || (PlayerPtr != NULL && house_id == PlayerPtr->HeapID)) {
		Play_Flare_Sound(kind, at);
	}
	if (kind == FlareKind::EMERGENCY && PlayerPtr != NULL && house_id >= 0 && house_id < Houses.Count() && Houses[house_id] != NULL) {
		HouseClass const * owner = Houses[house_id];
		if (owner == PlayerPtr || owner->Is_Ally(PlayerPtr) || PlayerPtr->IsObserver) {
			Submit_Radar_Event(RADAREVENT_NONCOMBAT, where);
		}
	}
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
	DebugString("[FLARE] spawned kind=%d house=%d cell=%d,%d dur=%d frame=%d\n",
		static_cast<int>(kind), house_id, static_cast<int>(where.X), static_cast<int>(where.Y), dur, static_cast<int>(Frame));
	return true;
}

void AI(void)
{
	if (_Flares.empty()) {
		return;
	}
	for (size_t i = 0; i < _Flares.size();) {
		ActiveFlare const & f = _Flares[i];
		int const age = static_cast<int>(Frame) - f.StartFrame;
		bool expired = (age >= f.DurationFrames);

		// Extinguish descending illumination flare on water splashdown.
		if (!expired && f.Kind == FlareKind::ILLUMINATION && Map.In_Local_Radar(f.Where)) {
			int const h = FlareLogic::Illum_Height_Leptons(age, f.DurationFrames);
			if (h <= FlareLogic::ILLUM_END_Z + 8 && Map[f.Where].Land_Type() == LAND_WATER) {
				expired = true;
			}
		}

		if (expired) {
			_Flares.erase(_Flares.begin() + static_cast<std::ptrdiff_t>(i));
			continue;
		}

		if (age > 0 && (age % FLARE_SIGHT_REFRESH) == 0) {
			Reveal_For_Flare(f);
		}
		if (f.Kind == FlareKind::EMERGENCY && age > 0 && (age % FLARE_SOS_PING_INTERVAL) == 0
			&& PlayerPtr != NULL && f.House >= 0 && f.House < Houses.Count() && Houses[f.House] != NULL) {
			HouseClass const * owner = Houses[f.House];
			if (owner == PlayerPtr || owner->Is_Ally(PlayerPtr) || PlayerPtr->IsObserver) {
				Submit_Radar_Event(RADAREVENT_NONCOMBAT, f.Where);
			}
		}
		++i;
	}
}

int Light_Boost_At(Cell const & cell)
{
	if (_Flares.empty() || !Map.Is_Valid(cell)) {
		return 0;
	}
	Coord const target = cell.As_Coord();
	int best = 0;
	for (ActiveFlare const & f : _Flares) {
		int const age = static_cast<int>(Frame) - f.StartFrame;
		Coord const fc = f.Where.As_Coord();
		int const dx = std::abs(target.X - fc.X);
		int const dy = std::abs(target.Y - fc.Y);
		// Fast deterministic octagon approximation of Euclidean distance (matches engine integer style).
		int const hi = std::max(dx, dy);
		int const lo = std::min(dx, dy);
		int const dist = hi + ((lo * 414) >> 10);
		int const boost = FlareLogic::Light_Boost_At(f.Kind, age, f.DurationFrames, dist);
		if (boost > best) {
			best = boost;
			if (best >= 1024) {
				return 1024;
			}
		}
	}
	return best;
}

bool Nearest_Emergency(HouseClass const * house, Coord const & from, int max_range_leptons, Coord & out_coord)
{
	if (house == NULL || _Flares.empty() || max_range_leptons <= 0) {
		return false;
	}
	int best_dist = max_range_leptons + 1;
	bool found = false;
	for (ActiveFlare const & f : _Flares) {
		if (f.Kind != FlareKind::EMERGENCY || f.House < 0 || f.House >= Houses.Count() || Houses[f.House] == NULL) {
			continue;
		}
		HouseClass const * owner = Houses[f.House];
		if (owner != house && !owner->Is_Ally(house)) {
			continue;
		}
		Coord c = f.Where.As_Coord();
		c.Z = Map.Get_Height_GL(c);
		int const dx = std::abs(from.X - c.X);
		int const dy = std::abs(from.Y - c.Y);
		int const dist = std::max(dx, dy) + ((std::min(dx, dy) * 414) >> 10);
		if (dist < best_dist) {
			best_dist = dist;
			out_coord = c;
			found = true;
		}
	}
	return found;
}

bool Save(IStream * stream)
{
	if (stream == NULL) {
		return false;
	}
	ULONG wrote = 0;
	unsigned const version = FLARE_SAVE_VERSION;
	unsigned const count = static_cast<unsigned>(_Flares.size());
	if (FAILED(stream->Write(&version, sizeof(version), &wrote)) || wrote != sizeof(version)) return false;
	if (FAILED(stream->Write(&_NextId, sizeof(_NextId), &wrote)) || wrote != sizeof(_NextId)) return false;
	if (FAILED(stream->Write(&count, sizeof(count), &wrote)) || wrote != sizeof(count)) return false;
	for (ActiveFlare const & f : _Flares) {
		uint8_t const kind = static_cast<uint8_t>(f.Kind);
		short const cx = f.Where.X;
		short const cy = f.Where.Y;
		if (FAILED(stream->Write(&f.Id, sizeof(f.Id), &wrote)) || wrote != sizeof(f.Id)) return false;
		if (FAILED(stream->Write(&f.House, sizeof(f.House), &wrote)) || wrote != sizeof(f.House)) return false;
		if (FAILED(stream->Write(&kind, sizeof(kind), &wrote)) || wrote != sizeof(kind)) return false;
		if (FAILED(stream->Write(&f.Flags, sizeof(f.Flags), &wrote)) || wrote != sizeof(f.Flags)) return false;
		if (FAILED(stream->Write(&cx, sizeof(cx), &wrote)) || wrote != sizeof(cx)) return false;
		if (FAILED(stream->Write(&cy, sizeof(cy), &wrote)) || wrote != sizeof(cy)) return false;
		if (FAILED(stream->Write(&f.StartFrame, sizeof(f.StartFrame), &wrote)) || wrote != sizeof(f.StartFrame)) return false;
		if (FAILED(stream->Write(&f.DurationFrames, sizeof(f.DurationFrames), &wrote)) || wrote != sizeof(f.DurationFrames)) return false;
	}
	if (FAILED(stream->Write(_LastDropFrame, sizeof(_LastDropFrame), &wrote)) || wrote != sizeof(_LastDropFrame)) return false;
	return true;
}

bool Load(IStream * stream)
{
	Clear();
	if (stream == NULL) {
		return false;
	}
	ULONG got = 0;
	unsigned version = 0;
	unsigned count = 0;
	if (FAILED(stream->Read(&version, sizeof(version), &got)) || got != sizeof(version) || version != FLARE_SAVE_VERSION) {
		return false;
	}
	if (FAILED(stream->Read(&_NextId, sizeof(_NextId), &got)) || got != sizeof(_NextId)) return false;
	if (FAILED(stream->Read(&count, sizeof(count), &got)) || got != sizeof(count) || count > static_cast<unsigned>(FlareLogic::MAX_FLARES_TOTAL)) {
		return false;
	}
	_Flares.reserve(count);
	for (unsigned i = 0; i < count; i++) {
		ActiveFlare f;
		uint8_t kind = 0;
		short cx = 0, cy = 0;
		if (FAILED(stream->Read(&f.Id, sizeof(f.Id), &got)) || got != sizeof(f.Id)) return false;
		if (FAILED(stream->Read(&f.House, sizeof(f.House), &got)) || got != sizeof(f.House)) return false;
		if (FAILED(stream->Read(&kind, sizeof(kind), &got)) || got != sizeof(kind)) return false;
		if (FAILED(stream->Read(&f.Flags, sizeof(f.Flags), &got)) || got != sizeof(f.Flags)) return false;
		if (FAILED(stream->Read(&cx, sizeof(cx), &got)) || got != sizeof(cx)) return false;
		if (FAILED(stream->Read(&cy, sizeof(cy), &got)) || got != sizeof(cy)) return false;
		if (FAILED(stream->Read(&f.StartFrame, sizeof(f.StartFrame), &got)) || got != sizeof(f.StartFrame)) return false;
		if (FAILED(stream->Read(&f.DurationFrames, sizeof(f.DurationFrames), &got)) || got != sizeof(f.DurationFrames)) return false;
		if (!FlareLogic::Is_Valid_Kind(kind)) {
			continue;
		}
		f.Kind = static_cast<FlareKind>(kind);
		f.Where = Cell(cx, cy);
		_Flares.push_back(f);
	}
	if (FAILED(stream->Read(_LastDropFrame, sizeof(_LastDropFrame), &got)) || got != sizeof(_LastDropFrame)) {
		std::memset(_LastDropFrame, 0, sizeof(_LastDropFrame));
	}
	return true;
}

void Execute_Event(EventClass const & event)
{
	if (!Rulesets::Is_Definitive()) {
		return;
	}
	int const house_id = event.ID;
	if (house_id < 0 || house_id >= Houses.Count() || Houses[house_id] == NULL || house_id >= FLARE_MAX_HOUSES) {
		return;
	}
	HouseClass const * house = Houses[house_id];
	if (house->IsDefeated) {
		return;
	}
	uint8_t const raw_kind = event.Data.Beacon.Slot;
	if (!FlareLogic::Is_Valid_Kind(raw_kind)) {
		return;
	}
	FlareKind const kind = static_cast<FlareKind>(raw_kind);
	Cell const where(event.Data.Beacon.Where.X, event.Data.Beacon.Where.Y);
	if (!Map.In_Local_Radar(where)) {
		return;
	}
	if (kind == FlareKind::ILLUMINATION && !House_Has_Illum_Tech(house)) {
		return;
	}
	if (!Cooldown_Ready(house_id, kind)) {
		return;
	}
	_LastDropFrame[house_id][static_cast<int>(kind)] = Frame;
	Spawn(house_id, kind, where, 0, event.Data.Beacon.Offset);
}

bool Queue_Local_Drop(FlareKind kind, Cell const & where)
{
	if (!Local_Player_May_Drop() || !FlareLogic::Is_Valid_Kind(static_cast<uint8_t>(kind))) {
		return false;
	}
	if (!Map.In_Local_Radar(where)) {
		Sound_Effect(Rule->ScoldSound);
		return false;
	}
	if (kind == FlareKind::ILLUMINATION && !House_Has_Illum_Tech(PlayerPtr)) {
		Sound_Effect(Rule->ScoldSound);
		Post_Flare_Notice(PlayerPtr, "Illumination flare requires a Barracks or Radar.");
		return false;
	}
	if (!Cooldown_Ready(PlayerPtr->HeapID, kind)) {
		Sound_Effect(Rule->ScoldSound);
		int const left_frames = FlareLogic::Cooldown_Frames(kind) - (Frame - _LastDropFrame[PlayerPtr->HeapID][static_cast<int>(kind)]);
		int const left_sec = std::max(1, (left_frames + TICKS_PER_SECOND - 1) / TICKS_PER_SECOND);
		char msg[96];
		std::snprintf(msg, sizeof(msg), "Flare recharging (%ds).", left_sec);
		Post_Flare_Notice(PlayerPtr, msg);
		return false;
	}
	EventClass ev;
	std::memset(&ev, 0, sizeof(ev));
	ev.Type = static_cast<unsigned char>(EventClass::FLARE_DROP);
	ev.ID = PlayerPtr->HeapID;
	ev.Frame = Frame;
	ev.IsExecuted = false;
	ev.Data.Beacon.Slot = static_cast<unsigned char>(kind);
	ev.Data.Beacon.Offset = 0;
	ev.Data.Beacon.Where = where;
	OutList.push_back(ev);
	return true;
}

CommandClass const * Create_Illum_Command(void)
{
	return new DropIllumFlareCommandClass();
}

CommandClass const * Create_Emergency_Command(void)
{
	return new DropEmergencyFlareCommandClass();
}

void Toggle_Placement(FlareKind kind)
{
	if (_PlacingKind == kind) {
		_PlacingKind = FlareKind::NONE;
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		return;
	}
	if (!Local_Player_May_Drop() || Session.Messages.Is_Edit() || Map.PendingObject != NULL) {
		return;
	}
	if (kind == FlareKind::ILLUMINATION && !House_Has_Illum_Tech(PlayerPtr)) {
		Sound_Effect(Rule->ScoldSound);
		Post_Flare_Notice(PlayerPtr, "Illumination flare requires a Barracks or Radar.");
		return;
	}
	Map.Repair_Mode_Control(0);
	Map.Sell_Mode_Control(0);
	Map.Power_Mode_Control(0);
	Map.Waypoint_Mode_Control(0);
	Map.IsTargettingMode = SUPER_NONE;
	_PlacingKind = kind;
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
}

bool Is_Placing(void)
{
	return _PlacingKind != FlareKind::NONE && Local_Player_May_Drop();
}

FlareKind Placing_Kind(void)
{
	return Is_Placing() ? _PlacingKind : FlareKind::NONE;
}

bool Left_Click(Cell const & cell)
{
	if (_PlacingKind == FlareKind::NONE) {
		return false;
	}
	FlareKind const kind = _PlacingKind;
	_PlacingKind = FlareKind::NONE;
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
	if (!Local_Player_May_Drop()) {
		return true;
	}
	if (kind == FlareKind::EMERGENCY && (!Map.In_Local_Radar(cell) || !Map[cell].IsMapped)) {
		Sound_Effect(Rule->ScoldSound);
		return true;
	}
	Queue_Local_Drop(kind, cell);
	return true;
}

bool Cancel_Placement(void)
{
	if (_PlacingKind == FlareKind::NONE) {
		return false;
	}
	_PlacingKind = FlareKind::NONE;
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
	return true;
}

bool Keyboard(KeyNumType & input)
{
	if (_PlacingKind == FlareKind::NONE || input == KN_NONE || (static_cast<int>(input) & KN_RLSE_BIT)) {
		return false;
	}
	int const plain = static_cast<int>(input) & ~(WWKEY_SHIFT_BIT | WWKEY_ALT_BIT | WWKEY_CTRL_BIT | WWKEY_VK_BIT);
	if (plain != KN_ESC) {
		return false;
	}
	return Cancel_Placement();
}

void Add_Lights(void)
{
	if (TacticalMap == nullptr || !GpuLight_Is_Available() || !GpuCfx_Recording()) {
		return;
	}
	float const dev_lights = Dev_Look(DEVLOOK_LIGHTS);
	if (dev_lights <= 0.0f) {
		return;
	}
	double const game_sec = RenderInterp::Game_Seconds();
	float const night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	float const day_scale = 0.28f + 0.72f * night;
	bool const reduced = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
	float const flash_mul = reduced ? 0.60f : 1.0f;

	// 1. Active deterministic tactical flares (Illumination, Emergency, Landing).
	for (ActiveFlare const & f : _Flares) {
		if (!Map.In_Local_Radar(f.Where)) {
			continue;
		}
		Coord g = f.Where.As_Coord();
		g.Z = Map.Get_Height_GL(g);
		if (!Flare_Visible(g)) {
			continue;
		}
		int const age = std::max(0, static_cast<int>(Frame) - f.StartFrame);
		int const tail = std::max(1, (f.DurationFrames * 15) / 100);
		int const left = std::max(0, f.DurationFrames - age);
		float const env = (left < tail) ? (static_cast<float>(left) / static_cast<float>(tail)) : 1.0f;
		FlareTint const tint = Owner_Tint(f.House);

		if (f.Kind == FlareKind::ILLUMINATION) {
			float const h = static_cast<float>(FlareLogic::Illum_Height_Leptons(age, f.DurationFrames));
			Coord air = g;
			air.Z += static_cast<int>(h);
			float const str = (0.48f + 0.52f * night) * env * dev_lights;
			FlareRgb const pool = tint.Or(1.00f, 0.96f, 0.84f, 0.50f);	// Half white: it is there to see the ground by.
			FlareRgb const star = tint.Or(1.00f, 0.96f, 0.84f);
			Submit_World_Point_Light(g, h, 1600.0f, pool.R, pool.G, pool.B, str * 0.92f, 0, 0.22f);
			Submit_Optical_Flare(air, star.R, star.G, star.B, 0.92f * env * flash_mul, 8.0f, !reduced);
		} else if (f.Kind == FlareKind::EMERGENCY) {
			float const flick = FlareLogic::Emergency_Flicker(f.Id, game_sec, reduced);
			float const str = (0.42f + 0.58f * night) * env * flick * dev_lights;
			FlareRgb const pool = tint.Or(1.00f, 0.14f, 0.10f);
			FlareRgb const flame = tint.Or(1.00f, 0.18f, 0.12f);
			Submit_World_Point_Light(g, 28.0f, 640.0f, pool.R, pool.G, pool.B, str * 0.85f, 0, 0.55f);
			Coord tip = g;
			tip.Z += 18;
			Submit_Optical_Flare(tip, flame.R, flame.G, flame.B, 0.85f * env * flick * flash_mul, 5.5f, !reduced);
		} else if (f.Kind == FlareKind::LANDING) {
			bool const contested = (f.Flags & FlareLogic::FLARE_FLAG_CONTESTED) != 0;
			FlareRgb const c = contested ? FlareRgb{1.00f, 0.74f, 0.18f} : tint.Or(0.26f, 1.00f, 0.44f);
			float const strobe = FlareLogic::Landing_Strobe_Envelope(game_sec, reduced);
			float const str = (0.36f + 0.64f * night) * env * (0.72f + 0.28f * strobe) * dev_lights;
			Submit_World_Point_Light(g, 36.0f, 740.0f, c.R, c.G, c.B, str * 0.72f, GPU_LIGHT_SOFT, 0.50f);
			Coord tip = g;
			tip.Z += 24;
			Submit_Optical_Flare(tip, c.R, c.G, c.B, (0.48f + 0.44f * strobe) * env * flash_mul, 5.0f, false);
		}
	}

	// 2. Active map animations: reworked BEACON.TC32 xenon strobe + upgraded SMOKLAND emerald ground pool.
	for (int i = 0; i < Anims.Count(); i++) {
		AnimClass const * anim = Anims[i];
		if (anim == nullptr || !anim->IsActive || anim->Is_Invisible() || anim->IsInLimbo || anim->Class == nullptr) {
			continue;
		}
		Coord at = anim->Center_Coord();
		if (!Flare_Visible(at)) {
			continue;
		}
		bool const is_beacon = (Rule != nullptr && anim->Class == Rule->FlareAnim)
			|| FlareLogic::Equals_No_Case(anim->Class->IniName, "BEACON");
		if (is_beacon) {
			float const strobe = FlareLogic::Beacon_Strobe_Envelope(game_sec + static_cast<double>(anim->ID & 7) * 0.11, reduced);
			float const pool_str = (0.18f + 0.82f * night) * strobe * dev_lights;
			Submit_World_Point_Light(at, 84.0f, 520.0f, 0.74f, 0.92f, 1.00f, pool_str * 0.52f, 0, 0.48f);
			Coord dome = at;
			dome.Z += 116;
			Submit_Optical_Flare(dome, 0.74f, 0.92f, 1.00f, (0.28f + 0.64f * strobe) * flash_mul, 3.8f, !reduced && strobe > 0.65f);
		} else if (FlareLogic::Equals_No_Case(anim->Class->IniName, "SMOKLAND")) {
			float const strobe = FlareLogic::Landing_Strobe_Envelope(game_sec + static_cast<double>(anim->ID & 7) * 0.13, reduced);
			float const pool_str = day_scale * (0.74f + 0.26f * strobe) * dev_lights;
			Submit_World_Point_Light(at, 36.0f, 680.0f, 0.26f, 1.00f, 0.44f, pool_str * 0.70f, GPU_LIGHT_SOFT, 0.50f);
			Coord tip = at;
			tip.Z += 22;
			Submit_Optical_Flare(tip, 0.35f, 1.00f, 0.52f, (0.45f + 0.45f * strobe) * flash_mul, 4.8f, false);
		}
	}

	// Only the visible transport itself can authorize an automatic landing light.
	int air_lzs = 0;
	for (int i = 0; i < Aircraft.Count() && air_lzs < MAX_TRANSPORT_LZS; ++i) {
		Coord g;
		if (!Transport_LZ(Aircraft[i], g)) continue;
		++air_lzs;
		float const strobe = FlareLogic::Landing_Strobe_Envelope(game_sec, reduced);
		FlareTint const tint = Owner_Tint(Aircraft[i]->House);
		FlareRgb const pool = tint.Or(0.26f, 1.00f, 0.44f);
		FlareRgb const pip = tint.Or(0.30f, 1.00f, 0.48f);
		Submit_World_Point_Light(g, 36.0f, 700.0f, pool.R, pool.G, pool.B, day_scale * (0.70f + 0.30f * strobe) * 0.65f * dev_lights, GPU_LIGHT_SOFT, 0.50f);
		Coord tip = g;
		tip.Z += 20;
		Submit_Optical_Flare(tip, pip.R, pip.G, pip.B, (0.45f + 0.40f * strobe) * flash_mul, 4.5f, false);
	}
	int const dz_count = GameModes::Drop_Zone_Count();
	for (int z = 0; z < dz_count; z++) {
		Cell const dz = GameModes::Drop_Zone(z);
		if (!Map.In_Local_Radar(dz)) continue;
		Coord g = dz.As_Coord();
		g.Z = Map.Get_Height_GL(g);
		if (!Flare_Visible(g)) continue;
		bool const contested = GameModes::Drop_Zone_Contested(z);
		int const holder = GameModes::Drop_Zone_Holder(z);
		FlareRgb const c = contested ? FlareRgb{1.00f, 0.74f, 0.18f}
			: (holder >= 0 ? Owner_Tint(holder).Or(0.26f, 1.00f, 0.44f) : FlareRgb{0.76f, 0.94f, 1.00f});
		float const strobe = FlareLogic::Landing_Strobe_Envelope(game_sec + static_cast<double>(z) * 0.23, reduced);
		Submit_World_Point_Light(g, 40.0f, 760.0f, c.R, c.G, c.B, day_scale * (0.68f + 0.32f * strobe) * 0.58f * dev_lights, GPU_LIGHT_SOFT, 0.48f);
	}

	// 4. Ambient emergency flares on crash/wreck sites + red-health/blackout structure emergency strobes.
	if (Options.EmergencyFlares) {
		int crash_flares = 0;
		for (int bi = 0; bi < Buildings.Count(); bi++) {
			BuildingClass const * b = Buildings[bi];
			if (b == nullptr || !b->IsActive || b->IsInLimbo || !b->IsDown || b->Class == nullptr || b->Class->IsInvisibleInGame) {
				continue;
			}
			if (b->Visual_Character() == VISUAL_HIDDEN) {
				continue;
			}
			Coord const c = b->Center_Coord();
			if (!Flare_Visible(c)) {
				continue;
			}
			if (crash_flares < 12 && Is_Crash_Asset(*b->Class)) {
				// Ground-level road flare offset cleanly off the south-front apron of the wreck.
				Coord at = c + Coord(CELL_LEPTON / 2, CELL_LEPTON, 0);
				at.Z = Map.Get_Height_GL(at);
				if (Flare_Visible(at)) {
					float const flick = FlareLogic::Emergency_Flicker(static_cast<uint32_t>(b->Fetch_ID()), game_sec, reduced);
					Submit_World_Point_Light(at, 24.0f, 540.0f, 1.00f, 0.14f, 0.10f, (0.38f + 0.62f * night) * flick * 0.74f * dev_lights, 0, 0.55f);
					Coord tip = at;
					tip.Z += 16;
					Submit_Optical_Flare(tip, 1.00f, 0.18f, 0.12f, 0.76f * flick * flash_mul, 4.8f, !reduced);
					crash_flares++;
				}
			} else if (FlareLogic::Is_Emergency_Strobe_Structure(b->Class->IniName)) {
				bool const red_hp = (b->Get_Health_Ratio() <= Rule->ConditionRed);
				bool const blackout = b->Lights_Dark() && b->House != nullptr && b->House->Power_Fraction() < 1.0;
				if (red_hp || blackout) {
					float const pulse = FlareLogic::Beacon_Strobe_Envelope(game_sec * 0.8 + static_cast<double>(b->Fetch_ID() & 7) * 0.17, reduced);
					Coord roof = c;
					roof.Z += 140 * std::clamp(b->Class->ZHeight, 1, 5);
					Submit_Optical_Flare(roof, 1.00f, 0.12f, 0.08f, (0.22f + 0.68f * pulse) * (0.40f + 0.60f * night) * flash_mul, 4.2f, false);
					if (night > 0.15f) {
						Submit_World_Point_Light(c, 96.0f, 380.0f, 1.00f, 0.12f, 0.08f, night * pulse * 0.42f * dev_lights, 0, 0.55f);
					}
				}
			}
		}
	}
	// 5. Additive GPU crown strobe flares for team map beacons standing on explored ground.
	Beacon_Add_Lights();
}

void Draw_FX(void)
{
	if (TacticalMap == nullptr || !GpuCfx_Recording()) {
		return;
	}
	float const dev_lights = Dev_Look(DEVLOOK_LIGHTS);
	if (dev_lights <= 0.0f) {
		return;
	}
	float const now = static_cast<float>(RenderInterp::Game_Seconds());
	bool const reduced = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);

	// 1. Active deterministic tactical flares.
	for (ActiveFlare const & f : _Flares) {
		if (!Map.In_Local_Radar(f.Where)) {
			continue;
		}
		Coord g = f.Where.As_Coord();
		g.Z = Map.Get_Height_GL(g);
		if (!Flare_Visible(g)) {
			continue;
		}
		int const age = std::max(0, static_cast<int>(Frame) - f.StartFrame);
		int const tail = std::max(1, (f.DurationFrames * 15) / 100);
		int const left = std::max(0, f.DurationFrames - age);
		float const env = (left < tail) ? (static_cast<float>(left) / static_cast<float>(tail)) : 1.0f;
		FlareTint const tint = Owner_Tint(f.House);

		if (f.Kind == FlareKind::ILLUMINATION) {
			Coord air = g;
			air.Z += FlareLogic::Illum_Height_Leptons(age, f.DurationFrames);
			Draw_Illumination_Flare_FX(air, g, f.Id, now, env, tint, reduced);
		} else if (f.Kind == FlareKind::EMERGENCY) {
			Draw_Emergency_Road_Flare_FX(g, f.Id, now, env, tint, reduced);
		} else if (f.Kind == FlareKind::LANDING) {
			bool const contested = (f.Flags & FlareLogic::FLARE_FLAG_CONTESTED) != 0;
			Draw_Landing_Flare_FX(g, f.Id, now, env, contested, tint, reduced);
		}
	}

	// 2. Reworked BEACON.TC32 subtle tactical ground ring + Auto-LZ landing flares.
	for (int i = 0; i < Anims.Count(); i++) {
		AnimClass const * anim = Anims[i];
		if (anim == nullptr || !anim->IsActive || anim->Is_Invisible() || anim->IsInLimbo || anim->Class == nullptr) {
			continue;
		}
		bool const is_beacon = (Rule != nullptr && anim->Class == Rule->FlareAnim)
			|| FlareLogic::Equals_No_Case(anim->Class->IniName, "BEACON");
		if (!is_beacon) {
			continue;
		}
		Coord at = anim->Center_Coord();
		if (!Flare_Visible(at) || !GpuCfx_Can_Record(2)) {
			continue;
		}
		float px = 0.0f, py = 0.0f;
		if (!Flare_Project(at, px, py)) {
			continue;
		}
		float const strobe = FlareLogic::Beacon_Strobe_Envelope(static_cast<double>(now) + static_cast<double>(anim->ID & 7) * 0.11, reduced);
		GpuCfxShape ring;
		ring.List = GPU_CFX_LIGHT;
		ring.Blend = GPU_CFX_SCREEN;
		ring.Kind = GPU_CFX_RING;
		ring.Time = now;
		ring.R = 0.72f;
		ring.G = 0.92f;
		ring.B = 1.00f;
		ring.A = 0.24f * (0.35f + 0.65f * strobe);
		ring.P[2] = 0.72f;
		ring.P[3] = 0.08f;
		GpuCfx_Box(ring, px + 0.5f, py + 2.0f, 18.0f, 9.0f, Flare_Ground_Depth(at, 2.0f));
	}

	// The world light pass uses the same aircraft and visibility checks.
	int air_lzs = 0;
	for (int i = 0; i < Aircraft.Count() && air_lzs < MAX_TRANSPORT_LZS; i++) {
		AircraftClass const * a = Aircraft[i];
		Coord lz;
		if (!Transport_LZ(a, lz)) continue;
		Draw_Landing_Flare_FX(lz, 5500u + static_cast<unsigned>(a->Fetch_ID()), now, 0.90f, false, Owner_Tint(a->House), reduced);
		air_lzs++;
	}

	// 3. Ambient crash-site ground-level crimson emergency road flares.
	if (Options.EmergencyFlares) {
		int crash_flares = 0;
		for (int bi = 0; bi < Buildings.Count() && crash_flares < 12; bi++) {
			BuildingClass const * b = Buildings[bi];
			if (b == nullptr || !b->IsActive || b->IsInLimbo || !b->IsDown || b->Class == nullptr || b->Class->IsInvisibleInGame) {
				continue;
			}
			if (b->Visual_Character() == VISUAL_HIDDEN) continue;
			if (!Is_Crash_Asset(*b->Class)) {
				continue;
			}
			Coord at = b->Center_Coord() + Coord(CELL_LEPTON / 2, CELL_LEPTON, 0);
			at.Z = Map.Get_Height_GL(at);
			if (!Flare_Visible(at)) continue;
			Draw_Emergency_Road_Flare_FX(at, 7700u + static_cast<unsigned>(b->Fetch_ID()), now, 0.88f, FlareTint(), reduced);
			crash_flares++;
		}
	}
}

} // namespace Flare
