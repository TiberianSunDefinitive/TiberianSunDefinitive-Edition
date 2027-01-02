/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "meshpieces.h"
#include "meshpose.h"
#include "barracksdoormath.h"
#include "meshrigs.h"
#include "yardcrane.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

/*
 * Pure manifest parser, stage/night/garrison selection helpers, and articulated
 * node kinematics for real-time 3D buildings (HD\Buildings\buildings.ini).
 * Presentation-only, no engine or bgfx types, unit-tested standalone.
 */
namespace GpuMeshBuilding {

inline constexpr int MAX_NODES = GpuMeshPose::RIG_NODES_MAX;
inline constexpr int HEALTH_STAGES = 4;		// 100, 75, 50, 25
inline constexpr float S2 = 1.4142135623730950488f;
inline constexpr float VZ = 0.86602540378443864676f;
inline constexpr float TAU_F = 6.28318530717958647692f;

inline float Deg_To_Rad(float deg)
{
	return deg * (GpuMeshPose::PI_F / 180.0f);
}

inline float Smoothstep(float e0, float e1, float x)
{
	float const denom = std::max(e1 - e0, 1.0e-6f);
	float const t = std::clamp((x - e0) / denom, 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

inline float Lod_Transition_Share(float zoom, float lo_zoom, float hi_zoom)
{
	return Smoothstep(lo_zoom, hi_zoom, zoom);
}


inline constexpr float LOD_DITHER_EPSILON = 0.001f;

// Both signs disable shader clipping at or below the cutoff, so draw only one LOD there.
inline constexpr bool Lod_Transition_Active(float share)
{
	return share > LOD_DITHER_EPSILON && share < 1.0f;
}


inline bool Mesh_Lod_Dither_Passes(float ign, float dither)
{
	if (std::abs(dither) <= LOD_DITHER_EPSILON) return true;
	return dither > 0.0f ? ign < dither : ign >= -dither;
}


// ART.INI Rate is converted to whole ticks per stage before playback.
inline constexpr float Art_Period(int stages, int rate)
{
	return float(stages * (900 / rate)) / 15.0f;
}

inline float Frac(float x)
{
	float const f = x - std::floor(x);
	return (f < 0.0f) ? f + 1.0f : f;
}

inline GpuMeshPose::Mat34 Rot_Axis(float ax, float ay, float az, float rad)
{
	float const len = std::sqrt(ax * ax + ay * ay + az * az);
	if (len < 1.0e-6f) {
		return GpuMeshPose::Mat34::Identity();
	}
	float const x = ax / len;
	float const y = ay / len;
	float const z = az / len;
	float const c = std::cos(rad);
	float const s = std::sin(rad);
	float const t = 1.0f - c;
	GpuMeshPose::Mat34 r = { {
		t * x * x + c,     t * x * y - s * z, t * x * z + s * y, 0.0f,
		t * x * y + s * z, t * y * y + c,     t * y * z - s * x, 0.0f,
		t * x * z - s * y, t * y * z + s * x, t * z * z + c,     0.0f
	} };
	return r;
}

// Health ratio (0..1) -> manifest stage index: 0=100%, 1=75%, 2=50%, 3=25%.
inline int Health_Stage_Index(float health_ratio)
{
	if (!std::isfinite(health_ratio) || health_ratio <= 0.25f) {
		return 3;
	}
	if (health_ratio <= 0.50f) {
		return 2;
	}
	if (health_ratio <= 0.75f) {
		return 1;
	}
	return 0;
}

inline int Health_Stage(float health_ratio)
{
	static constexpr int STAGES[HEALTH_STAGES] = { 100, 75, 50, 25 };
	return STAGES[Health_Stage_Index(health_ratio)];
}

// Default registration offset from sprite canvas center to foundation origin.
inline void Default_Origin_Offset(int width_cells, int height_cells, float & ox, float & oy)
{
	ox = 12.0f * float(width_cells - height_cells);
	oy = 6.0f * float(width_cells + height_cells - 1);
}

// Tactical pixel offset from the host building's draw point (xy) for GAPOWR's built-in right turbine (GAPOWR_B.TSM).
// GAPOWR_B.TSM is modeled at (25.8801, 7.3539), matching GAPOWR.TSM's east socket flange (25.8801, 7.3539) at ActiveAnimTwo (0, 0).
inline void Gapowr_Turbine_Offset(int active_two_x, int active_two_y, int & out_dx, int & out_dy)
{
	out_dx = active_two_x;
	out_dy = active_two_y;
}

// Tactical pixel offset from the host building's draw point (xy) for an upgrade plug mesh at slot_idx (0..2).
// - GAPOWR_B.TSM is modeled at ActiveAnimTwo (25.8801, 7.3539); GAPOWR.TSM's south and west socket flanges sit on the
//   exact 2x2 cell grid at (25.8801, -26.5872) -> (-24, +12) px and (-8.0610, -26.5872) -> (-48, 0) px (stock ART.INI
//   PowerUp1LocYY=13 is 1 px below the 3D south flange centroid, reconciled to +12).
// - GAPLUG_D/E/F/G.TSM are modeled at BANIM_UPGRADE_ONE (20.2233, -33.3754); GAPLUG.TSM's two socket flanges sit at
//   (20.2233, -33.3754) -> (0, 0) px and (-13.7179, -33.3754) -> (-24, -12) px = PowerUp2Loc - PowerUp1Loc.
inline void Upgrade_Plug_Offset(std::string_view base_id, int slot_idx,
	int slot_x, int slot_y, int slot0_x, int slot0_y, int active_two_x, int active_two_y,
	int & out_dx, int & out_dy)
{
	if (base_id == "GAPOWR") {
		out_dx = slot_x - active_two_x;
		out_dy = slot_y - active_two_y;
		if (slot_idx == 0 && slot_x == -24 && slot_y == 13 && active_two_x == 0 && active_two_y == 0) {
			out_dy = 12;
		}
		return;
	}
	out_dx = slot_x - slot0_x;
	out_dy = slot_y - slot0_y;
}

inline bool Starts_With_Case_Insensitive(std::string_view s, std::string_view prefix)
{
	if (s.size() < prefix.size()) {
		return false;
	}
	for (size_t i = 0; i < prefix.size(); ++i) {
		if (std::toupper(static_cast<unsigned char>(s[i])) != std::toupper(static_cast<unsigned char>(prefix[i]))) {
			return false;
		}
	}
	return true;
}

// Night window glow weight (0 day .. 1 night/storm). Abandoned, unpowered, or dark-option buildings stay dark.
inline float Night_Window_Weight(float night, float storm, bool is_abandoned, bool is_powered, bool night_lights = true)
{
	if (!night_lights || is_abandoned || !is_powered) {
		return 0.0f;
	}
	float const n = std::isfinite(night) ? std::clamp(night, 0.0f, 1.0f) : 0.0f;
	float const st = std::isfinite(storm) ? std::clamp(storm, 0.0f, 1.0f) : 0.0f;
	return std::clamp(std::max(n, st * 0.65f), 0.0f, 1.0f);
}

// Emissive fixture scale: ABAN* buildings have no light of their own, by day either (their snow and walls carry some in the mask, which shade
// and dim maps did not touch, and which went out in one step at dusk); off when night lights are disabled.
inline float Fixture_Scale(std::string_view id, float /*night*/, bool is_powered, bool night_lights = true)
{
	if (!night_lights || !is_powered) {
		return 0.0f;
	}
	if (Starts_With_Case_Insensitive(id, "ABAN")) {
		return 0.0f;
	}
	return 1.0f;
}

// Returns node bitmask to hide garrison position01..N slots beyond filled_slots; mount and cloth stay visible.
inline unsigned Guard_Hidden_Mask(int node_count, char const * const * names, int filled_slots)
{
	unsigned mask = 0u;
	int const limit = std::min(node_count, MAX_NODES);
	for (int i = 0; i < limit; ++i) {
		char const * n = names[i];
		if (n == nullptr) {
			continue;
		}
		if (std::strncmp(n, "position", 8) == 0 && std::isdigit(static_cast<unsigned char>(n[8]))) {
			int const slot = std::atoi(n + 8);
			if (slot > filled_slots) {
				mask |= (1u << i);
			}
		}
	}
	return mask;
}

// Uppercase canonical stem, mapping theater-prefixed GT/NT/CT names to GA/NA/CA except known unique stems.
inline std::string Canonical_Stem(std::string_view raw)
{
	std::string s;
	s.reserve(raw.size());
	for (char ch : raw) {
		unsigned char const c = static_cast<unsigned char>(ch);
		if (std::isalnum(c) || c == '_') {
			s.push_back(static_cast<char>(std::toupper(c)));
		} else {
			break;
		}
	}
	if (s == "CTARAY_I" || s == "CAARAY_I") return "CAARAY";
	static constexpr char const * PRESERVE[] = {
		"CTDAM", "CTVEGA", "CTBHUT", "NTPYRA"
	};
	for (char const * keep : PRESERVE) {
		if (s == keep) {
			return s;
		}
	}
	if (s.size() >= 6 && s[1] == 'T' && (s[0] == 'G' || s[0] == 'N' || s[0] == 'C')) {
		s[1] = 'A';
	}
	return s;
}

// The section of a faction's own model of a building: GACNST__NOD.
inline std::string Faction_Id(std::string_view base_id, std::string_view faction)
{
	return Canonical_Stem(std::string(base_id) + "__" + std::string(faction));
}

// Base structure stem with the faction (__NOD) and variant suffixes (_CN*, _GD*, _V<digits>) stripped.
inline std::string Base_Building_Id(std::string_view raw)
{
	std::string s = Canonical_Stem(raw);
	if (size_t const faction = s.find("__"); faction != std::string::npos && faction > 0) {
		s.resize(faction);
		return s;
	}
	size_t const us = s.rfind('_');
	if (us != std::string::npos && us > 0) {
		std::string_view const suf(s.data() + us + 1, s.size() - us - 1);
		bool strip = (suf.size() >= 2 && ((suf[0] == 'C' && suf[1] == 'N') || (suf[0] == 'G' && suf[1] == 'D')));
		if (!strip && suf.size() >= 2 && suf[0] == 'V') {
			strip = true;
			for (size_t i = 1; i < suf.size(); ++i) {
				if (!std::isdigit(static_cast<unsigned char>(suf[i]))) {
					strip = false;
					break;
				}
			}
		}
		if (strip) {
			s.resize(us);
		}
	}
	return s;
}

/*
 * A light of the 1999 art laid on the model (buildings.ini, Lamp=). Layer is the animation it was painted in, as ART.INI names the
 * undamaged one, and Curve how bright it was in each of its pictures, 0 .. f. A name that begins with @ is no animation:
 *   @cycle2        goes through its Curve by itself, two ticks of the game to a picture
 * For the others Curve is one figure, how bright the lamp is while the building has nothing to do:
 *   @steady        always the same
 *   @blink0, 1     winks in turn with the other one while the building works
 *   @step2of6      the second lamp of a row of six that fills with the work, or with the ammunition of the aircraft on the pad; at a
 *                  heliport @step2of8l is in the row for the pads on the left, @step2of8r in the one for those on the right
 *   @pad0 .. 3     a ring on that pad which closes with the same
 *   @beam          a beacon whose beams go round
 *   @fill          the stored Tiberium
 *   @gauge2of3     the second lamp of a row of three that shows how much of it there is
 */
struct BuildingLamp
{
	// Shared with gpumesh_common.sh Mesh_Lamps.
	enum KindType {
		LENS,		// P: a lens of this radius.
		AREA,		// A: a lit part of the wall about this large.
		PAINT,		// M: what the model's own light map marks within this radius.
		RING,		// R: a ring of this radius on a deck.
		BEAM,		// B: four beams that turn about the Y axis and reach this far.
		GLASS,		// G: a glass dome of this radius over a tank; At is its top, and Reach how far its rim lies below, mesh units.
		STRIP,		// S: a strip round a square whose sides are this far from its middle.
		SHELL,		// D: a dome of this radius, which shines as a whole.
		TRIM,		// H: all that is in the owner's colour within this radius.
		LIGHT,		// N: all that the model marks as its light of the number Radius (GpuMeshFormat::NODE_LIGHT), whatever its colour and place.
		WINDOW		// W: what falls out of lit windows here, as bright as they are; nothing of it is drawn.
	};

	std::string Layer;
	std::string Node;
	float At[3] = {};
	float Colour[3] = { 1.0f, 1.0f, 1.0f };
	bool House = false;			// In the owner's colour instead.
	float Radius = 1.0f;		// Mesh units.
	KindType Kind = LENS;
	float Reach = 0.0f;			// How far it lights the ground, leptons; 0 not at all.
	std::string Curve;
	std::string Hurt;			// The damaged animation's.
	unsigned Lost = 0;			// A bit for each health stage whose body no longer has it.
};

// The layer without the D that marks its damaged version (GACNST_AD, but not the layer GACNST_D).
inline std::string_view Whole_Layer(std::string_view layer)
{
	size_t const bar = layer.rfind('_');
	return (bar != std::string_view::npos && layer.size() > bar + 2 && layer.back() == 'D') ? layer.substr(0, layer.size() - 1) : layer;
}


// Whether an animation is this layer, in whatever theatre's letters: 1, or 2 for its damaged version. layer: Canonical_Stem.
inline int Layer_Match(std::string_view name, std::string_view layer)
{
	bool const hurt = name.size() == layer.size() + 1 && (name.back() | 32) == 'd';
	if (layer.empty() || (!hurt && name.size() != layer.size())) return 0;
	for (size_t i = 0; i < layer.size(); ++i) {
		char const c = static_cast<char>(std::toupper(static_cast<unsigned char>(name[i])));
		if (((i == 1 && c == 'T') ? 'A' : c) != layer[i]) return 0;
	}
	return hurt ? 2 : 1;
}


// The level a curve has between two of its pictures. One that swings runs back from its last picture, any other begins again.
inline float Lamp_Level(std::string_view curve, float stage, bool swings)
{
	int const count = int(curve.size());
	if (count == 0 || !std::isfinite(stage)) return 0.0f;
	auto const level = [&](int i) {
		char const c = curve[size_t(i)];
		return float(c <= '9' ? c - '0' : (c | 32) - 'a' + 10) / 15.0f;
	};
	if (swings) {
		float const at = std::clamp(stage, 0.0f, float(count - 1));
		int const i = std::min(int(at), std::max(count - 2, 0));
		return std::lerp(level(i), level(std::min(i + 1, count - 1)), at - float(i));
	}
	float const at = std::max(stage, 0.0f);
	int const i = int(at);
	return std::lerp(level(i % count), level((i + 1) % count), at - float(i));
}


inline bool Has_Building_Kinematics(std::string_view id)
{
	if (MeshPieces::Piece(id) != MeshPieces::PIECE_NONE) {
		return true;
	}
	return id == "NALASR" || id == "MWAR" || id == "NAMISL" || id == "NASAM" || id == "NASAM_A"
		|| id == "GAREFN" || id == "GAHPAD"
		|| id == "GAGATE_A" || id == "GAGATE_B" || id == "NAGATE_A" || id == "NAGATE_B"
		|| id == "GACTWR_B" || id == "GACTWR_C" || id == "GACTWR_D"
		|| id == "GAWEAP" || id == "NAWEAP" || id == "GAFIRE" || id == "GAPILE"
		|| id == "GADEPT" || id == "GASILO" || id == "GACNST" || id == "GARADR"
		|| id == "GADROP" || id == "NARADR" || id == "GAPLUG"
		|| id == "GAAIRC" || id == "NAAIRC" || id == "GAAIRS" || id == "NAAIRS"
		|| id == "NAHAND" || id == "NATMPL" || id == "GAKODK" || id == "NAPULS"
		|| id == "NAREFN" || id == "GAPLUG_E" || id == "GAPLUG_F" || id == "GAPLUG_G"
		|| id == "GAPOWR" || id == "GAPOWR_B" || id == "NAPOWR" || id == "NAAPWR"
		|| id == "CAARAY" || id == "CAARMR" || id == "CASPIK";
}


struct BuildingManifestEntry
{
	std::string Id;
	std::string BaseId;							// Precomputed Base_Building_Id(Id).
	float OffsetX = 0.0f;
	float OffsetY = 0.0f;
	float Scale = 1.0f;							// Uniform 3D scale about the model origin (clamped 0.25 .. 4.0).
	int Turn = 0;								// The files show the house facing another way: quarters of a round, east towards north.
	std::string Body[HEALTH_STAGES];			// 100, 75, 50, 25
	std::string Winter[HEALTH_STAGES];
	std::string Night[HEALTH_STAGES];
	std::string NightWinter[HEALTH_STAGES];
	int GuardSlots = 0;
	std::string Guard[2][3][2];					// [0=T, 1=A][0=100, 1=75, 2=50][0=GDI, 1=Nod]
	std::string Rubble;
	bool HidesBib = false;
	bool Dug = false;							// Stairs or a ramp lead down into it: what the model has below the ground is seen.
	bool IsByFaction = false;					// There is a section of the same building with a faction's name (Faction_Id).
	bool IsAbandoned = false;
	bool HasKinematics = false;
	std::vector<BuildingLamp> Lamps;			// Those of one layer stand together.
	std::vector<std::string> Covers;			// Layers whose moving part the model has.
	/*
	 * The models a vehicle unfolds into this building in, or packs up in: pieces that come and go, each file with its own track
	 * (meshbuildup.h). Those of Film wear the healthy body's textures, those of FilmParts the vehicle's: GDI's or everybody's, and Nod's.
	 */
	std::vector<std::string> Film;
	std::vector<std::string> FilmParts;
	std::string FilmVehicle[2];
	bool FilmBare = false;						// Its casing is bare metal and gets the owner's paint with the last 1999 picture.

	// The model shows what this 1999 animation showed, so its pictures stay away. layer: Canonical_Stem.
	bool Replaces(std::string_view layer) const
	{
		std::string_view const whole = Whole_Layer(layer);
		return std::ranges::find(Covers, whole) != Covers.end()
			|| std::ranges::find(Lamps, whole, &BuildingLamp::Layer) != Lamps.end();
	}

	std::string const & Pick_Body(int stage_idx, bool winter, bool & out_used_winter) const
	{
		static std::string const EMPTY;
		int const s0 = std::clamp(stage_idx, 0, HEALTH_STAGES - 1);
		if (Id == "GAGATE_A" || Id == "GAGATE_B" || Id == "NAGATE_A" || Id == "NAGATE_B") {
			for (int d = 0; d < HEALTH_STAGES; ++d) {
				for (int s : { s0 - d, s0 + d }) {
					if (s < 0 || s >= HEALTH_STAGES) continue;
					out_used_winter = winter && !Winter[s].empty();
					if (out_used_winter) return Winter[s];
					if (!Body[s].empty()) return Body[s];
				}
			}
			out_used_winter = false;
			return EMPTY;
		}
		if (winter) {
			for (int s = s0; s >= 0; --s) {
				if (!Winter[s].empty()) {
					out_used_winter = true;
					return Winter[s];
				}
			}
			for (int s = s0 + 1; s < HEALTH_STAGES; ++s) {
				if (!Winter[s].empty()) {
					out_used_winter = true;
					return Winter[s];
				}
			}
		}
		for (int s = s0; s >= 0; --s) {
			if (!Body[s].empty()) {
				out_used_winter = false;
				return Body[s];
			}
		}
		for (int s = s0 + 1; s < HEALTH_STAGES; ++s) {
			if (!Body[s].empty()) {
				out_used_winter = false;
				return Body[s];
			}
		}
		out_used_winter = false;
		return EMPTY;
	}

	std::string const & Pick_Night(int stage_idx, bool winter) const
	{
		static std::string const EMPTY;
		int const s0 = std::clamp(stage_idx, 0, HEALTH_STAGES - 1);
		if (winter) {
			for (int s = s0; s >= 0; --s) {
				if (!NightWinter[s].empty()) {
					return NightWinter[s];
				}
			}
		}
		for (int s = s0; s >= 0; --s) {
			if (!Night[s].empty()) {
				return Night[s];
			}
		}
		return EMPTY;
	}

	std::string const & Pick_Guard(int stage_idx, bool winter, bool is_nod) const
	{
		static std::string const EMPTY;
		int const fac = is_nod ? 1 : 0;
		int const s0 = std::clamp(stage_idx, 0, 2);
		if (winter) {
			for (int s = s0; s >= 0; --s) {
				if (!Guard[1][s][fac].empty()) {
					return Guard[1][s][fac];
				}
			}
		}
		for (int s = s0; s >= 0; --s) {
			if (!Guard[0][s][fac].empty()) {
				return Guard[0][s][fac];
			}
		}
		// A house of the snow theater alone, on a map without snow.
		for (int s = s0; s >= 0; --s) {
			if (!Guard[1][s][fac].empty()) {
				return Guard[1][s][fac];
			}
		}
		return EMPTY;
	}
};

namespace Detail {

inline std::string_view Trim(std::string_view sv)
{
	while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) {
		sv.remove_prefix(1);
	}
	while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) {
		sv.remove_suffix(1);
	}
	return sv;
}

inline int Stage_From_Suffix(std::string_view s)
{
	if (s == "100") return 0;
	if (s == "75") return 1;
	if (s == "50") return 2;
	if (s == "25") return 3;
	return -1;
}

inline bool Parse_Bool(std::string_view v)
{
	return !v.empty() && (v[0] == 'y' || v[0] == 'Y' || v[0] == '1' || v[0] == 't' || v[0] == 'T');
}

inline float Parse_Float(std::string_view v)
{
	std::string tmp(v);
	return float(std::atof(tmp.c_str()));
}

// The names between the commas, without the empty ones.
inline std::vector<std::string> Parse_List(std::string_view v)
{
	std::vector<std::string> out;
	for (size_t at = 0; at <= v.size(); ) {
		size_t const comma = std::min(v.find(',', at), v.size());
		std::string_view const name = Trim(v.substr(at, comma - at));
		if (!name.empty()) out.emplace_back(name);
		at = comma + 1;
	}
	return out;
}

// layer, node, x, y, z, RRGGBB or house, radius, kind, reach, curve[, curve of the damaged layer]
inline bool Parse_Lamp(std::string_view v, BuildingLamp & lamp)
{
	std::string_view part[11];
	int count = 0;
	while (count < 11) {
		size_t const comma = v.find(',');
		part[count++] = Trim(v.substr(0, comma));
		if (comma == std::string_view::npos) break;
		v.remove_prefix(comma + 1);
	}
	if (count < 10 || part[7].empty() || part[9].empty()) return false;
	for (std::string_view const curve : { part[9], part[10] }) {
		for (char const c : curve) {
			if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
		}
	}
	lamp.Layer = part[0].starts_with('@') ? std::string(part[0]) : Canonical_Stem(part[0]);
	lamp.Node = std::string(part[1]);
	for (int i = 0; i < 3; ++i) lamp.At[i] = Parse_Float(part[2 + i]);
	lamp.House = part[5] == "house";
	if (!lamp.House) {
		unsigned const rgb = unsigned(std::strtoul(std::string(part[5]).c_str(), nullptr, 16));
		for (int i = 0; i < 3; ++i) lamp.Colour[i] = float((rgb >> (16 - 8 * i)) & 255u) / 255.0f;
	}
	lamp.Radius = std::clamp(Parse_Float(part[6]), 0.1f, 99.0f);
	size_t const kind = std::string_view("PAMRBGSDHNW").find(part[7][0]);
	if (kind == std::string_view::npos) return false;
	lamp.Kind = BuildingLamp::KindType(kind);
	lamp.Reach = std::max(0.0f, Parse_Float(part[8]));
	lamp.Curve = std::string(part[9]);
	lamp.Hurt = std::string(part[10]);
	return true;
}

inline float Interp_9(float frame, float const (&vals)[9])
{
	float const f = std::clamp(frame, 0.0f, 8.0f);
	int const i0 = std::min(int(std::floor(f)), 7);
	float const t = f - float(i0);
	return vals[i0] + (vals[i0 + 1] - vals[i0]) * t;
}

inline void Rot2(float dx, float dz, float rad, float & ox, float & oz)
{
	float const c = std::cos(rad);
	float const s = std::sin(rad);
	ox = dx * c + dz * s;
	oz = -dx * s + dz * c;
}

}	// namespace Detail

inline std::vector<BuildingManifestEntry> Parse_Manifest_Text(std::string_view text)
{
	std::vector<BuildingManifestEntry> out;
	BuildingManifestEntry * cur = nullptr;
	size_t pos = 0;
	while (pos < text.size()) {
		size_t nl = text.find('\n', pos);
		if (nl == std::string_view::npos) {
			nl = text.size();
		}
		std::string_view line = text.substr(pos, nl - pos);
		pos = nl + 1;
		size_t const semi = line.find(';');
		if (semi != std::string_view::npos) {
			line = line.substr(0, semi);
		}
		line = Detail::Trim(line);
		if (line.empty()) {
			continue;
		}
		if (line.front() == '[' && line.back() == ']') {
			std::string_view const id = Detail::Trim(line.substr(1, line.size() - 2));
			if (!id.empty()) {
				out.emplace_back();
				cur = &out.back();
				cur->Id = Canonical_Stem(id);
				cur->BaseId = Base_Building_Id(cur->Id);
				cur->IsAbandoned = Starts_With_Case_Insensitive(cur->Id, "ABAN");
				cur->HasKinematics = Has_Building_Kinematics(cur->BaseId);
			} else {
				cur = nullptr;
			}
			continue;
		}
		if (cur == nullptr) {
			continue;
		}
		size_t const eq = line.find('=');
		if (eq == std::string_view::npos) {
			continue;
		}
		std::string_view const key = Detail::Trim(line.substr(0, eq));
		std::string_view const val = Detail::Trim(line.substr(eq + 1));
		if (key == "OffsetX") {
			cur->OffsetX = Detail::Parse_Float(val);
		} else if (key == "OffsetY") {
			cur->OffsetY = Detail::Parse_Float(val);
		} else if (key == "Scale") {
			float const s = Detail::Parse_Float(val);
			cur->Scale = (std::isfinite(s) && s > 0.0f) ? std::clamp(s, 0.25f, 4.0f) : 1.0f;
		} else if (key == "Turn") {
			cur->Turn = int(Detail::Parse_Float(val)) & 3;
		} else if (key == "GuardSlots") {
			cur->GuardSlots = std::max(0, int(Detail::Parse_Float(val)));
		} else if (key == "Rubble") {
			cur->Rubble = std::string(val);
		} else if (key == "HidesBib") {
			cur->HidesBib = Detail::Parse_Bool(val);
		} else if (key == "Dug") {
			cur->Dug = Detail::Parse_Bool(val);
		} else if (key == "Lamp") {
			BuildingLamp lamp;
			if (Detail::Parse_Lamp(val, lamp)) cur->Lamps.push_back(std::move(lamp));
		} else if (key.starts_with("Lost")) {
			// The numbers, from 1, of the lamps above that broke off with the parts they sat on.
			int const idx = Detail::Stage_From_Suffix(key.substr(4));
			for (std::string const & number : Detail::Parse_List(val)) {
				size_t const lamp = size_t(std::atoi(number.c_str())) - 1;
				if (idx >= 0 && lamp < cur->Lamps.size()) cur->Lamps[lamp].Lost |= 1u << idx;
			}
		} else if (key == "Covers") {
			for (std::string const & layer : Detail::Parse_List(val)) cur->Covers.push_back(Canonical_Stem(layer));
		} else if (key == "Film") {
			cur->Film = Detail::Parse_List(val);
		} else if (key == "FilmParts") {
			cur->FilmParts = Detail::Parse_List(val);
		} else if (key == "FilmVehicle") {
			std::vector<std::string> const names = Detail::Parse_List(val);
			if (!names.empty()) cur->FilmVehicle[0] = names.front();
			if (!names.empty()) cur->FilmVehicle[1] = names.back();
		} else if (key == "FilmBare") {
			cur->FilmBare = Detail::Parse_Bool(val);
		} else if (key.starts_with("Body")) {
			int const idx = Detail::Stage_From_Suffix(key.substr(4));
			if (idx >= 0) cur->Body[idx] = std::string(val);
		} else if (key.starts_with("Winter")) {
			int const idx = Detail::Stage_From_Suffix(key.substr(6));
			if (idx >= 0) cur->Winter[idx] = std::string(val);
		} else if (key.starts_with("NightWinter")) {
			int const idx = Detail::Stage_From_Suffix(key.substr(11));
			if (idx >= 0) cur->NightWinter[idx] = std::string(val);
		} else if (key.starts_with("Night")) {
			int const idx = Detail::Stage_From_Suffix(key.substr(5));
			if (idx >= 0) cur->Night[idx] = std::string(val);
		} else if (key.starts_with("Guard") && key.size() >= 10) {
			int const th = (key[5] == 'T') ? 0 : ((key[5] == 'A') ? 1 : -1);
			std::string_view const rest = key.substr(6);
			int fac = -1;
			std::string_view st;
			if (rest.ends_with("GDI")) {
				fac = 0;
				st = rest.substr(0, rest.size() - 3);
			} else if (rest.ends_with("Nod")) {
				fac = 1;
				st = rest.substr(0, rest.size() - 3);
			}
			int const sidx = Detail::Stage_From_Suffix(st);
			if (th >= 0 && fac >= 0 && sidx >= 0 && sidx < 3) {
				cur->Guard[th][sidx][fac] = std::string(val);
			}
		}
	}
	return out;
}

namespace SiloFillMath {

inline float Fraction(int stored, int capacity)
{
	return std::clamp(float(stored) / float(std::max(1, capacity)), 0.0f, 1.0f);
}

inline float Smooth(float displayed, float target, float seconds, bool reset = false)
{
	if (reset) return target;
	return std::lerp(displayed, target, -std::expm1(-std::max(0.0f, seconds) / 0.45f));
}

struct Blend
{
	int FrameA;
	int FrameB;
	float Mix;
};

inline Blend Frames(float fill, int count)
{
	int const last = std::max(1, count) - 1;
	float const frame = std::clamp(fill, 0.0f, 1.0f) * float(last);
	int const a = int(frame);
	return { a, std::min(a + 1, last), frame - float(a) };
}

} // namespace SiloFillMath

// A swing from 0 to 1 and back over one turn of the phase: an even pace between, over the first and last share of each way eased.
inline float Swing(float phase, float ease)
{
	float const p = Frac(phase);
	float const t = p < 0.5f ? 2.0f * p : 2.0f - 2.0f * p;
	float const pace = 1.0f / (1.0f - ease);
	if (t < ease) return 0.5f * pace * t * t / ease;
	if (t > 1.0f - ease) return 1.0f - 0.5f * pace * (1.0f - t) * (1.0f - t) / ease;
	return pace * (t - 0.5f * ease);
}


inline float Work_Blink(float seconds, float hz)
{
	return Smoothstep(-0.35f, 0.35f, std::sin(TAU_F * hz * seconds));
}

// Mesh +X is forward. Map Y points south, mesh Y north.
inline GpuMeshPose::Mat34 Bomb_Pose(float vx, float vy, float vz)
{
	using namespace GpuMeshPose;
	float const horizontal = std::hypot(vx, vy);
	float const yaw = horizontal > 0 ? std::atan2(-vy, vx) : 0.0f;
	float const pitch = horizontal > 0 || vz != 0 ? std::atan2(vz, horizontal) : -PI_F * 0.5f;
	return Multiply(Mat34::RotZ(yaw), Mat34::RotY(-pitch));
}

inline float Clamp_Weapon_Elevation(float pitch)
{
	return std::clamp(pitch, -0.08f, 1.05f);
}

inline float Weapon_Elevation(float dx, float dy, float dz)
{
	return Clamp_Weapon_Elevation(std::atan2(dz, std::max(1.0f, std::hypot(dx, dy))));
}

inline constexpr float GATE_FLOOR[4] = { 0.0f, 0.0f, 1.0f, 0.02f };

inline bool Valid_Gate_Nodes(int count, int const * parents, char const * const * names)
{
	return count == 2 && parents[0] == -1 && parents[1] == 0
		&& names[0] && std::strcmp(names[0], "hull") == 0
		&& names[1] && std::strcmp(names[1], "blade") == 0;
}

inline bool Valid_Sam_Nodes(int count, int const * parents, char const * const * names)
{
	// Behind them come the launcher's doors and missiles, then the nodes its build-up track has split off, without names.
	for (int i = 3; i < count; ++i) {
		if (names[i] && names[i][0] && parents[i] != 2) return false;
	}
	return count >= 3 && parents[0] == -1 && parents[1] == 0 && parents[2] == 1
		&& names[0] && std::strcmp(names[0], "hull") == 0
		&& names[1] && std::strcmp(names[1], "turret") == 0
		&& names[2] && std::strcmp(names[2], "launcher") == 0;
}

inline bool Wall_Mask(int count, char const * const * names, unsigned links, unsigned & hidden)
{
	if (!names) return false;
	if (count == 16) {
		for (int i = 0; i < count; ++i) {
			char const * name = names[i];
			if (!name || (name[0] != 'm' && name[0] != 'M') || name[1] != '0' + i / 10
				|| name[2] != '0' + i % 10 || name[3] != '\0') return false;
		}
		hidden = (~(1u << (links & 15))) & 0xFFFFu;
		return true;
	}

	// Resolve bits by node name so exporter order cannot swap north and east.
	if (count != 5) return false;
	constexpr std::string_view parts[] = { "hub", "arm_n", "arm_e", "arm_s", "arm_w" };
	unsigned seen = 0;
	hidden = 0;
	for (int i = 0; i < count; ++i) {
		for (int j = 0; j < 5; ++j) {
			if (!names[i] || parts[j] != names[i]) continue;
			seen |= 1u << j;
			if (j && !(links & (1u << (j - 1)))) hidden |= 1u << i;
		}
	}
	return seen == 31u;
}

struct BuildingPoseInput
{
	float TimeSec = 0.0f;
	float SpinTimeSec = -1.0f;		// When >= 0, drives powered mechanisms smoothly regardless of Powered flag.
	float DoorOpen = 0.0f;			// 0 closed .. 1 open (gates and factory doors)
	float RepairPhase = 0.0f;		// 0..1 active repair cycle (GADEPT)
	float LiftOpen = 0.0f;			// GAFIRE dome, 0 sealed .. 1 raised
	float Exit = 0.0f;				// The barracks' door, 0 shut .. 1 open
	float TurretYawRad = 0.0f;		// Turret yaw (rad)
	float BarrelPitchRad = 0.0f;	// Weapon elevation (rad)
	float Recoil = 0.0f;			// 0..1 recoil kick
	float YawRad = 0.0f;			// Root Z rotation (reserved for weap-rotate-proto)
	bool Powered = true;
	bool Active = false;
	bool Producing = false;
	float ProductionProgress = 0.0f;
	float Crane = -1.0f;			// How far the Construction Yard's crane is with a crate (yardcrane.h), below 0 at rest
	float FillLevel = 0.0f;
	float Flame = 1.0f;				// How high the refinery's waste flame stands (NAREFN).
	MeshPieces::Motion Piece;		// The structures of meshpieces.h.
	bool IsNod = false;
	GpuMeshRigs::RigInput Rig;
	float BayLift[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
};

inline constexpr float AIRSTRIP_MODEL_SCALE = 24.0f * S2 / 65.0f;
inline constexpr float GAAIRS_BAY_DROP = 38.9f * AIRSTRIP_MODEL_SCALE;
inline constexpr float NAAIRS_BAY_DROP = 35.26f * AIRSTRIP_MODEL_SCALE;

enum class AirstripStripMode : int
{
	Off = 0,
	Build = 1,
	Reload = 2,
	Ready = 3,
	GuideOut = 4,
	GuideIn = 5
};

// Hides retracted GDI hangars / covered X pads, and stowed Nod elevator shells / open flush covers.
inline unsigned Airstrip_Hidden_Mask(std::string_view id_raw, int node_count, char const * const * names, float const bay_lift[4])
{
	std::string const id = Base_Building_Id(id_raw);
	bool const gdi = (id == "GAAIRS");
	bool const nod = (id == "NAAIRS");
	if ((!gdi && !nod) || names == nullptr) {
		return 0u;
	}
	unsigned mask = 0u;
	int const limit = std::min(node_count, MAX_NODES);
	for (int i = 0; i < limit; ++i) {
		char const * nm = names[i];
		if (nm == nullptr) continue;
		if (std::strncmp(nm, "bay_", 4) == 0 && nm[4] >= '0' && nm[4] <= '3' && nm[5] == '\0') {
			int const idx = nm[4] - '0';
			float const thr = gdi ? 0.01f : 0.04f;
			if (bay_lift[idx] <= thr) mask |= (1u << i);
		} else if (gdi && std::strncmp(nm, "pad_", 4) == 0 && nm[4] >= '0' && nm[4] <= '3' && nm[5] == '\0') {
			int const idx = nm[4] - '0';
			if (bay_lift[idx] >= 0.992f) mask |= (1u << i);
		} else if (nod && std::strncmp(nm, "cap_", 4) == 0 && nm[4] >= '0' && nm[4] <= '3' && nm[5] == '\0') {
			int const idx = nm[4] - '0';
			if (bay_lift[idx] > 0.04f) mask |= (1u << i);
		}
	}
	return mask;
}

// Target lift fraction [0..1]: GDI keeps bay deployed while its jet is airborne; Nod stows flush while airborne.
inline float Airstrip_Bay_Target_Lift(bool is_nod, bool has_owner, bool is_building_here, float build_progress, bool on_ground_or_approaching)
{
	if (is_building_here) {
		float const p = std::clamp(build_progress, 0.0f, 1.0f);
		return is_nod ? ((p >= 0.19f) ? 1.0f : 0.0f) : (0.28f + 0.72f * Smoothstep(0.0f, 0.90f, p));
	}
	if (!has_owner) {
		return 0.0f;
	}
	return is_nod ? (on_ground_or_approaching ? 1.0f : 0.0f) : 1.0f;
}

// Presentation-only lift smoother (GDI: 0.55s build rise / 0.72s retract/deploy; Nod: 2.2s 13m elevator travel).
inline float Airstrip_Step_Lift(float current, float target, float dt_s, bool is_nod, bool is_building_here)
{
	float const cur = std::clamp(current, 0.0f, 1.0f);
	float const tgt = std::clamp(target, 0.0f, 1.0f);
	float const dt = std::isfinite(dt_s) ? std::clamp(dt_s, 0.0f, 0.25f) : 0.0f;
	float const duration = is_nod ? 2.2f : (is_building_here ? 0.55f : 0.72f);
	float const step = dt / duration;
	if (cur < tgt) return std::min(tgt, cur + step);
	return std::max(tgt, cur - step);
}

// Presentation-only per-building animation smoother (no simulation state, CRC, or saves).
struct BuildingAnimState
{
	bool Initialized = false;
	float SpinRate = 0.0f;
	float SpinPhase = 0.0f;
	float DoorOpen = 0.0f;
	float LiftOpen = 0.0f;
	float RepairPhase = 0.0f;
	float RepairWork = 0.0f;
	float TurretYawRad = 0.0f;
	float BarrelPitchRad = 0.0f;
	float Recoil = 0.0f;
	float VfxTime = 0.0f;
	bool PrevRecoilTrigger = false;

	float Door_For_Pose(bool gate, bool rubble, float target) const
	{
		if (rubble) return 0.0f;
		return gate ? target : DoorOpen;
	}

	// seen_s: how much of dt_s there is for what runs by itself (RenderInterp::Seen_Seconds); below 0 all of it.
	void Step(float dt_s, bool powered, bool repairing, float target_door, float target_lift,
		float target_yaw, float target_pitch, bool recoil_trigger, float seen_s = -1.0f)
	{
		float const dt = std::isfinite(dt_s) ? std::clamp(dt_s, 0.0f, 0.15f) : 0.0f;
		float const seen = seen_s >= 0.0f ? std::min(seen_s, dt) : dt;
		float const td = std::isfinite(target_door) ? std::clamp(target_door, 0.0f, 1.0f) : 0.0f;
		float const tl = std::isfinite(target_lift) ? std::clamp(target_lift, 0.0f, 1.0f) : 0.0f;
		float const ty = std::isfinite(target_yaw) ? std::remainder(target_yaw, TAU_F) : 0.0f;
		float const tp = std::isfinite(target_pitch) ? target_pitch : 0.0f;

		if (!Initialized) {
			Initialized = true;
			SpinRate = powered ? 1.0f : 0.0f;
			SpinPhase = 0.0f;
			DoorOpen = td;
			LiftOpen = tl;
			RepairPhase = repairing ? 0.45f : 0.0f;
			RepairWork = repairing ? 1.0f : 0.0f;
			TurretYawRad = ty;
			BarrelPitchRad = tp;
			Recoil = recoil_trigger ? 1.0f : 0.0f;
			PrevRecoilTrigger = recoil_trigger;
			return;
		}
		if (dt <= 0.0f) {
			return;
		}

		VfxTime = std::fmod(VfxTime + seen, 3600.0f);

		// Spin coast-up/down and monotonic phase integration.
		float const spin_tgt = powered ? 1.0f : 0.0f;
		float const spin_step = 1.6f * seen;
		if (SpinRate < spin_tgt) {
			SpinRate = std::min(spin_tgt, SpinRate + spin_step);
		} else {
			SpinRate = std::max(spin_tgt, SpinRate - spin_step);
		}
		SpinPhase = std::fmod(SpinPhase + seen * SpinRate, 3600.0f);

		// Bay door exponential ease, linear lift.
		DoorOpen += (td - DoorOpen) * (1.0f - std::exp(-dt / 0.10f));
		DoorOpen = std::clamp(DoorOpen, 0.0f, 1.0f);

		float const lift_step = seen / Art_Period(19, 300);
		if (LiftOpen < tl) {
			LiftOpen = std::min(tl, LiftOpen + lift_step);
		} else {
			LiftOpen = std::max(tl, LiftOpen - lift_step);
		}

		// GADEPT deploy [0,0.35], loop [0.35,0.65], fold back symmetrically on stop.
		if (repairing) {
			if (RepairPhase > 0.65f) {
				RepairPhase = 1.0f - RepairPhase;
			}
			if (RepairPhase < 0.35f) {
				RepairPhase += seen * 0.35f / Art_Period(5, 400);
			} else {
				RepairPhase += seen * 0.30f / Art_Period(5, 400);
				while (RepairPhase > 0.65f) {
					RepairPhase -= 0.30f;
				}
			}
			if (RepairPhase >= 0.35f && RepairPhase <= 0.65f) {
				RepairWork = std::min(1.0f, RepairWork + 3.0f * seen);
			} else {
				RepairWork = std::max(0.0f, RepairWork - 4.5f * seen);
			}
		} else {
			if (RepairPhase > 0.0f) {
				if (RepairPhase <= 0.5f) {
					RepairPhase = std::max(0.0f, RepairPhase - seen * 0.35f / Art_Period(6, 400));
				} else {
					RepairPhase += seen * 0.35f / Art_Period(6, 400);
					if (RepairPhase >= 1.0f) {
						RepairPhase = 0.0f;
					}
				}
			}
			RepairWork = std::max(0.0f, RepairWork - 4.5f * seen);
		}

		// Shortest-angle turret slew and barrel pitch ease.
		float const dyaw = std::remainder(ty - TurretYawRad, TAU_F);
		TurretYawRad = std::remainder(TurretYawRad + dyaw * (1.0f - std::exp(-dt / 0.08f)), TAU_F);
		BarrelPitchRad += (tp - BarrelPitchRad) * (1.0f - std::exp(-dt / 0.08f));

		// Rising-edge recoil kick + exponential decay.
		if (recoil_trigger && !PrevRecoilTrigger) {
			Recoil = 1.0f;
		} else {
			Recoil *= std::exp(-dt / 0.22f);
			if (Recoil < 1.0e-4f) {
				Recoil = 0.0f;
			}
		}
		PrevRecoilTrigger = recoil_trigger;
	}
};

// Projects a local offset (lx, ly, lz) through an evaluated node matrix to tactical screen px and world depth key.
inline void Project_Node_Offset(GpuMeshPose::Mat34 const & m, float lx, float ly, float lz,
	float draw_x, float draw_y, int z_adjust, float & out_sx, float & out_sy, float & out_z_key,
	float * out_gpx_rel = nullptr, float * out_gpy_rel = nullptr, float * out_mz = nullptr)
{
	float const mx = m.M[0] * lx + m.M[1] * ly + m.M[2] * lz + m.M[3];
	float const my = m.M[4] * lx + m.M[5] * ly + m.M[6] * lz + m.M[7];
	float const mz = m.M[8] * lx + m.M[9] * ly + m.M[10] * lz + m.M[11];
	float const gpx_rel = 0.70710678f * (mx + my);
	float const gpy_rel = 0.5f * 0.70710678f * (mx - my);
	out_sx = draw_x + gpx_rel;
	out_sy = draw_y + gpy_rel - 0.86602540f * mz;
	out_z_key = float(0x8000 + z_adjust) - out_sy - 1.15470054f * mz;
	if (out_gpx_rel != nullptr) *out_gpx_rel = gpx_rel;
	if (out_gpy_rel != nullptr) *out_gpy_rel = gpy_rel;
	if (out_mz != nullptr) *out_mz = mz;
}

// Converts projected node offsets back to world leptons. A cell is 48 px wide and 33.941 mesh units long: 256 / 24 and 256 / 33.941.
inline void Node_To_World_Leptons(float base_x, float base_y, float base_z,
	float offset_x, float offset_y, float gpx_rel, float gpy_rel, float mz,
	float & wx, float & wy, float & wz)
{
	float const gpx = offset_x + gpx_rel;
	float const gpy = offset_y + gpy_rel;
	wx = base_x + (0.5f * gpx + gpy) * 10.6666667f;
	wy = base_y + (gpy - 0.5f * gpx) * 10.6666667f;
	wz = base_z + mz * 7.5424723f;
}

/*
 * Where an aircraft stands on the model of a helipad. The rules say where it comes down, which was measured on the pictures of 1999 and
 * leaves out the height of the deck; the models have their pads a few pixels away. Only what is drawn goes by this.
 */
struct LandingPad
{
	char const * Id;
	float X, Y, Deck;							// The middle of the pad and the height of its deck, mesh units from the model's origin.
};

inline constexpr LandingPad LANDING_PADS[] = {
	{ "GAHPAD", 13.65f, -7.85f, 6.75f },
	{ "NAHPAD", 6.29f, -7.0f, 3.8f },
	{ "CAHPAD", 0.0f, 0.0f, 1.45f },
	// As Pad_Of_Slot counts them: 1 is on the right and 2 in front.
	{ "GAAIRC", -37.745f, 13.752f, 4.72f },
	{ "GAAIRC", 37.745f, 13.752f, 4.72f },
	{ "GAAIRC", -37.745f, -41.257f, 4.72f },
	{ "GAAIRC", 37.745f, -41.257f, 4.72f },
	{ "NAAIRC", -37.745f, 13.752f, 3.9f },
	{ "NAAIRC", 37.745f, 13.752f, 3.9f },
	{ "NAAIRC", -37.745f, -41.257f, 3.9f },
	{ "NAAIRC", 37.745f, -41.257f, 3.9f },
};

inline LandingPad const * Find_Landing_Pad(std::string_view base_id, int pad)
{
	for (LandingPad const & place : LANDING_PADS) {
		if (base_id == place.Id && pad-- == 0) return &place;
	}
	return nullptr;
}

// How far an aircraft is drawn at the pad's middle instead of its own place: wholly as it stands there, and less the higher it is or the
// farther from its landing place, both in leptons.
inline float Landing_Pad_Share(float height, float away)
{
	return (1.0f - Smoothstep(0.0f, 312.0f, height)) * (1.0f - Smoothstep(64.0f, 150.0f, away));
}

// The way from a landing place to the middle of the pad, mesh units. dock_x, dock_y: the landing place in leptons from Render_Coord.
inline void Landing_Pad_Shift(LandingPad const & pad, float offset_x, float offset_y, float dock_x, float dock_y, float & out_x, float & out_y)
{
	float wx = 0.0f, wy = 0.0f, wz = 0.0f;
	Node_To_World_Leptons(0.0f, 0.0f, 0.0f, offset_x, offset_y, 0.70710678f * (pad.X + pad.Y), 0.35355339f * (pad.X - pad.Y), 0.0f, wx, wy, wz);
	out_x = (wx - dock_x) / 7.5424723f;
	out_y = (dock_y - wy) / 7.5424723f;
}

namespace Kinematics {

inline float Gadept_Ease(float start, float end, float x)
{
	return Smoothstep(start, end, x);
}

inline void Solve_Gafire_IK(float lift, float & th_low, float & th_b_rel, float & th_f_rel, float & th_d_rel, float & th_cyl, float & th_ram_rel)
{
	constexpr float B_MID = -6.5f;
	constexpr float LP_X = -14.8f * S2, LP_Z = 9.6f / VZ;
	constexpr float BP_X = -13.0f * S2, BP_Z = 23.6f / VZ;
	constexpr float EP_X = 0.6f * S2, EP_Z = 31.8f / VZ;
	constexpr float DP_X = 9.8f * S2, DP_Z = 31.8f / VZ;
	constexpr float RB_X = -7.0f * S2, RB_Z = 11.4f / VZ;
	constexpr float RT_X = -4.0f * S2, RT_Z = 26.8f / VZ;
	constexpr float H_DOME_DROP = 14.4f;
	constexpr float LOWER_PULLBACK_DEG = 18.0f;
	(void)B_MID;

	float const l1 = std::hypot(EP_X - BP_X, EP_Z - BP_Z);
	float const l2 = std::hypot(DP_X - EP_X, DP_Z - EP_Z);
	float const a1_0 = std::atan2(EP_Z - BP_Z, EP_X - BP_X);
	float const a2_0 = std::atan2(DP_Z - EP_Z, DP_X - EP_X);
	float const ar_0 = std::atan2(RT_Z - RB_Z, RT_X - RB_X);

	float const lv = std::clamp(lift, 0.0f, 1.0f);
	th_low = Deg_To_Rad(LOWER_PULLBACK_DEG * (1.0f - lv));
	float px_r = 0.0f, pz_r = 0.0f;
	Detail::Rot2(BP_X - LP_X, BP_Z - LP_Z, th_low, px_r, pz_r);
	float const px = LP_X + px_r;
	float const pz = LP_Z + pz_r;

	float const dh = -H_DOME_DROP * (1.0f - lv);
	float const dx_t = DP_X;
	float const dz_t = DP_Z + dh / VZ;
	float const dx = dx_t - px;
	float const dz = dz_t - pz;
	float const dist = std::max(std::hypot(dx, dz), 1.0e-5f);
	float const base = std::atan2(dz, dx);
	float const cos_b = std::clamp((l1 * l1 + dist * dist - l2 * l2) / (2.0f * l1 * dist), -1.0f, 1.0f);
	float const a1 = base + std::acos(cos_b);
	float const ex = px + l1 * std::cos(a1);
	float const ez = pz + l1 * std::sin(a1);
	float const a2 = std::atan2(dz_t - ez, dx_t - ex);

	float const phi_b = a1_0 - a1;
	float const phi_f = a2_0 - a2;
	th_b_rel = phi_b - th_low;
	th_f_rel = phi_f - phi_b;
	th_d_rel = -phi_f;

	float rtx_r = 0.0f, rtz_r = 0.0f;
	Detail::Rot2(RT_X - BP_X, RT_Z - BP_Z, phi_b, rtx_r, rtz_r);
	float const ar = std::atan2((pz + rtz_r) - RB_Z, (px + rtx_r) - RB_X);
	th_cyl = ar_0 - ar;
	th_ram_rel = th_cyl - phi_b;
}

}	// namespace Kinematics

inline void Evaluate_Building_Nodes_Base(std::string_view id, bool has_kinematics, int node_count, int const * parents,
	float const (*pivots)[3], char const * const * names, BuildingPoseInput const & in, GpuMeshPose::Mat34 * out_world)
{
	int const count = std::clamp(node_count, 0, MAX_NODES);
	if (count == 0) {
		return;
	}
	if (!has_kinematics) {
		if (count == 1) {
			float const px = (pivots != nullptr) ? pivots[0][0] : 0.0f;
			float const py = (pivots != nullptr) ? pivots[0][1] : 0.0f;
			float const pz = (pivots != nullptr) ? pivots[0][2] : 0.0f;
			GpuMeshPose::Mat34 const local = GpuMeshPose::Mat34::Translation(px, py, pz);
			out_world[0] = (in.YawRad != 0.0f) ? GpuMeshPose::Multiply(GpuMeshPose::Mat34::RotZ(in.YawRad), local) : local;
			return;
		}
		for (int i = 0; i < count; ++i) {
			int const p = (parents != nullptr) ? parents[i] : -1;
			float const px = (pivots != nullptr) ? pivots[i][0] : 0.0f;
			float const py = (pivots != nullptr) ? pivots[i][1] : 0.0f;
			float const pz = (pivots != nullptr) ? pivots[i][2] : 0.0f;
			GpuMeshPose::Mat34 const local = GpuMeshPose::Mat34::Translation(px, py, pz);
			out_world[i] = (p >= 0 && p < i) ? GpuMeshPose::Multiply(out_world[p], local) : local;
		}
		if (in.YawRad != 0.0f) {
			GpuMeshPose::Mat34 const root = GpuMeshPose::Mat34::RotZ(in.YawRad);
			for (int i = 0; i < count; ++i) {
				out_world[i] = GpuMeshPose::Multiply(root, out_world[i]);
			}
		}
		return;
	}
	float const t = std::isfinite(in.TimeSec) ? in.TimeSec : 0.0f;
	bool const smooth_spin = (in.SpinTimeSec >= 0.0f) && std::isfinite(in.SpinTimeSec);
	// The tracked clock already integrated the speed changes without phase jumps.
	float const st = smooth_spin ? in.SpinTimeSec : t;
	bool const pwr = in.Powered;
	bool const spin_on = smooth_spin || pwr;
	float const open = std::clamp(in.DoorOpen, 0.0f, 1.0f);
	if (MeshPieces::Pose(id, count, parents, pivots, names, in.Piece, out_world)) return;

	// Precompute per-building kinematics only for the matching structure.
	float gw_sh_ry = 0.0f, gw_arch_ry = 0.0f, gw_tri_db = 0.0f;
	if (id == "GAWEAP") {
		float const gw_frame = open * 8.0f;
		static constexpr float GW_SHUTTER[9] = { 0, -22, -58, -90, -104, -109, -113, -116, -118 };
		static constexpr float GW_ARCH[9] = { 0, 0, -4, -11.25f, -20.55f, -30, -39.2f, -46.75f, -53.5f };
		static constexpr float GW_SLIDE[9] = { 0, 0.6f, 1.55f, 3.35f, 5.32f, 7.30f, 11.175f, 11.175f, 11.175f };
		gw_sh_ry = Deg_To_Rad(Detail::Interp_9(gw_frame, GW_SHUTTER));
		gw_arch_ry = Deg_To_Rad(Detail::Interp_9(gw_frame, GW_ARCH));
		gw_tri_db = Detail::Interp_9(gw_frame, GW_SLIDE) * S2;
	}

	float nw_ux = 0.0f, nw_uz = 0.0f, nw_seg = 0.0f;
	if (id == "NAWEAP") {
		float const nw_dx = (2.60f - 15.80f) * S2;
		float const nw_dz = (22.00f - 1.00f) / VZ;
		float const nw_len = std::hypot(nw_dx, nw_dz);
		nw_ux = nw_dx / nw_len;
		nw_uz = nw_dz / nw_len;
		nw_seg = nw_len / 4.0f;
	}

	float gf_low = 0.0f, gf_b = 0.0f, gf_f = 0.0f, gf_d = 0.0f, gf_cyl = 0.0f, gf_ram = 0.0f;
	if (id == "GAFIRE") {
		Kinematics::Solve_Gafire_IK(in.LiftOpen, gf_low, gf_b, gf_f, gf_d, gf_cyl, gf_ram);
	}

	float gd_t = 0.0f, gd_work = 0.0f, gd_boom = 0.0f, gd_head = 0.0f, gd_ext = 0.0f;
	float gd_dx = 0.0f, gd_dz = 0.0f, gd_root = 0.0f, gd_wrist = 0.0f, gd_stage_z = 0.0f;
	if (id == "GADEPT") {
		float const gd_p = Frac(in.RepairPhase);
		gd_t = std::min(gd_p, 1.0f - gd_p);
		gd_work = Kinematics::Gadept_Ease(0.34f, 0.40f, gd_t) * std::sin(TAU_F * (gd_p - 0.35f) / 0.30f);
		float const gd_A = std::atan2(5.1f - 4.45f, -14.6f - (-27.0f)) * (180.0f / GpuMeshPose::PI_F);
		float const gd_B = std::atan2(8.7f - 5.1f, -26.7f - (-14.6f)) * (180.0f / GpuMeshPose::PI_F);
		gd_boom = (49.0f - gd_A) * Kinematics::Gadept_Ease(0.14f, 0.255f, gd_t) + 2.0f * gd_work;
		gd_head = (3.0f - gd_B) * Kinematics::Gadept_Ease(0.205f, 0.32f, gd_t) - 1.5f * gd_work;
		gd_ext = Kinematics::Gadept_Ease(0.276f, 0.364f, gd_t);
		float const gd_dlen = std::hypot(-26.7f - (-14.6f), 8.7f - 5.1f);
		gd_dx = (-26.7f - (-14.6f)) / gd_dlen;
		gd_dz = (8.7f - 5.1f) / gd_dlen;
		gd_root = 48.0f * Kinematics::Gadept_Ease(0.20f, 0.29f, gd_t);
		gd_wrist = -198.0f * Kinematics::Gadept_Ease(0.232f, 0.347f, gd_t) + 4.0f * gd_work;
		gd_stage_z = 1.16f * Kinematics::Gadept_Ease(0.145f, 0.202f, gd_t);
	}

	float gc_nx = 0.0f, gc_nz = 0.0f;
	if (id == "GACNST") {
		float const gc_tx = (29.8f - 10.7f) * S2;
		float const gc_tz = (8.8f - 22.6f) / VZ;
		float const gc_tl = std::hypot(gc_tx, gc_tz);
		gc_nx = -gc_tz / gc_tl;
		gc_nz = gc_tx / gc_tl;
	}

	float const work = (id == "NAREFN" && in.Producing && pwr) ? std::sin(GpuMeshPose::PI_F * std::clamp(in.ProductionProgress, 0.0f, 1.0f)) : 0.0f;

	YardCrane::Pose const crane = (id == "GACNST" && in.Crane >= 0.0f) ? YardCrane::At(in.Crane) : YardCrane::Pose{};

	for (int i = 0; i < count; ++i) {
		char const * nm = (names != nullptr && names[i] != nullptr) ? names[i] : "";
		std::string_view const n(nm);
		GpuMeshPose::Mat34 rot = GpuMeshPose::Mat34::Identity();
		float dx = 0.0f, dy = 0.0f, dz = 0.0f;

		float move[3] = {};
		if (GpuMeshRigs::Pose_Part(id, n, in.Rig, open, st, spin_on, rot, move)) {
			dx = move[0];
			dy = move[1];
			dz = move[2];
		} else if (id == "GAGATE_A" || id == "GAGATE_B" || id == "NAGATE_A" || id == "NAGATE_B") {
			if (n == "blade") dz = (id[0] == 'G' ? -18.0f : -23.5f) / VZ * open;
		} else if (id == "GACTWR_B" || id == "GACTWR_C" || id == "GACTWR_D" || id == "NASAM" || id == "NASAM_A") {
			if (n == "turret") rot = GpuMeshPose::Mat34::RotZ(in.TurretYawRad);
			if (n == "barrel" || n == "launcher") {
				rot = GpuMeshPose::Mat34::RotY(-Clamp_Weapon_Elevation(in.BarrelPitchRad));
				if (id == "GACTWR_B" && n == "barrel") {
					float const back = -1.2f * std::clamp(in.Recoil, 0.0f, 1.0f);
					dx = back * rot.M[0];
					dz = back * rot.M[8];
				}
			}
		} else if (id == "GAWEAP") {
			if (n == "fan_l" && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / Art_Period(16, 400)));
			else if (n == "fan_r" && spin_on) rot = GpuMeshPose::Mat34::RotZ(-TAU_F * Frac(st / Art_Period(16, 400)) + Deg_To_Rad(30.0f));
			else if (n == "arch_door") rot = GpuMeshPose::Mat34::RotY(gw_arch_ry);
			else if (n == "door_shutter") rot = GpuMeshPose::Mat34::RotY(gw_sh_ry);
			else if (n == "door_tri") dy = gw_tri_db;
		} else if (id == "NAWEAP") {
			if (n == "vent_rotor" && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / Art_Period(16, 400)));
			else if (n.starts_with("door_slat_") && n.size() == 11 && std::isdigit(static_cast<unsigned char>(n[10]))) {
				int const idx = n[10] - '0';
				float const max_t = std::max(0.0f, float(3 - idx) * nw_seg * 0.96f);
				float const u0 = (idx == 0) ? 0.0f : (float(idx) / 4.0f) * 0.55f;
				float const dist = max_t * Smoothstep(u0, 1.0f, open);
				dx = nw_ux * dist;
				dz = nw_uz * dist;
			}
		} else if (id == "GAFIRE") {
			if (n == "lower_arm") rot = GpuMeshPose::Mat34::RotY(gf_low);
			else if (n == "boom") rot = GpuMeshPose::Mat34::RotY(gf_b);
			else if (n == "forearm") rot = GpuMeshPose::Mat34::RotY(gf_f);
			else if (n == "dome") rot = GpuMeshPose::Mat34::RotY(gf_d);
			else if (n == "cyl_lower") rot = GpuMeshPose::Mat34::RotY(gf_cyl);
			else if (n == "ram_upper") rot = GpuMeshPose::Mat34::RotY(gf_ram);
		} else if (id == "GAPILE") {
			if (n == "door_l") dx = -BarracksDoorMath::TRAVEL * std::clamp(in.Exit, 0.0f, 1.0f);
			else if (n == "door_r") dx = BarracksDoorMath::TRAVEL * std::clamp(in.Exit, 0.0f, 1.0f);
		} else if (id == "GADEPT") {
			if (n == "cover") rot = GpuMeshPose::Mat34::RotY(-Deg_To_Rad(84.0f * Kinematics::Gadept_Ease(0.008f, 0.135f, gd_t)));
			else if (n == "sleeve") dz = 1.92f * Kinematics::Gadept_Ease(0.133f, 0.210f, gd_t);
			else if (n == "lift") { rot = GpuMeshPose::Mat34::RotZ(Deg_To_Rad(6.0f * gd_work)); dz = 1.92f * Kinematics::Gadept_Ease(0.133f, 0.210f, gd_t); }
			else if (n == "boom") rot = GpuMeshPose::Mat34::RotY(-Deg_To_Rad(gd_boom));
			else if (n == "head") rot = GpuMeshPose::Mat34::RotY(-Deg_To_Rad(gd_head - gd_boom));
			else if (n == "ram") { dx = gd_dx * 9.1f * gd_ext; dz = gd_dz * 9.1f * gd_ext; }
			else if (n == "jib") { dx = gd_dx * 9.8f * gd_ext; dz = gd_dz * 9.8f * gd_ext; }
			else if (n == "hook") rot = GpuMeshPose::Mat34::RotY(-Deg_To_Rad(-gd_head + 90.0f * Kinematics::Gadept_Ease(0.295f, 0.355f, gd_t)));
			else if (n == "hatch") rot = GpuMeshPose::Mat34::RotY(-Deg_To_Rad(-95.0f * Kinematics::Gadept_Ease(0.075f, 0.143f, gd_t)));
			else if (n == "piston1" || n == "piston2" || n == "column") dz = gd_stage_z;
			else if (n == "turret") rot = GpuMeshPose::Mat34::RotZ(Deg_To_Rad(90.0f * Kinematics::Gadept_Ease(0.286f, 0.35f, gd_t) + 8.0f * gd_work));
			else if (n == "wrist") rot = GpuMeshPose::Mat34::RotX(Deg_To_Rad(gd_root));
			else if (n == "lamp") rot = GpuMeshPose::Mat34::RotX(Deg_To_Rad(gd_wrist - gd_root));
		} else if (id == "GASILO") {
			if (n == "cap_rotor") rot = GpuMeshPose::Mat34::RotZ(Deg_To_Rad(32.0f * std::clamp(in.FillLevel, 0.0f, 1.0f)));
		} else if (id == "GACNST") {
			if (n.starts_with("fan_") && spin_on) {
				int const k = (n.size() >= 5 && std::isdigit(static_cast<unsigned char>(n[4]))) ? (n[4] - '0') : 0;
				rot = Rot_Axis(gc_nx, 0.0f, gc_nz, TAU_F * Frac(st / Art_Period(9, 350)) + 0.7f * float(k));
			} else if (in.Crane >= 0.0f) {
				if (YardCrane::Pose_Part(crane, n, rot, move)) {
					dx = move[0];
					dy = move[1];
					dz = move[2];
				}
			}
		} else if (id == "GARADR") {
			// GARADR_A turns the dish through 33 degrees and back at one pace and never tips it.
			if (n == "turntable") {
				rot = GpuMeshPose::Mat34::RotZ(Deg_To_Rad(23.0f + 33.0f * (spin_on ? Swing(st / Art_Period(28, 220), 0.16f) : 0.0f)));
			} else if (n == "dish") {
				float const az = Deg_To_Rad(-99.0f);
				rot = Rot_Axis(-std::sin(az), std::cos(az), 0.0f, Deg_To_Rad(10.0f));
			}
		} else if (id == "GADROP") {
			// GTDROP_A: the dish on the hangar looks to the left of the bay, to the right and back.
			if (n == "dish") rot = GpuMeshPose::Mat34::RotZ(Deg_To_Rad(-42.0f + 72.0f * (spin_on ? Swing(st / Art_Period(19, 400), 0.16f) : 0.0f)));
		} else if (id == "NARADR" || id == "GAPLUG") {
			if (n == "radar_dish" && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / ((id == "GAPLUG") ? Art_Period(20, 220) : Art_Period(24, 220))));
		} else if (id == "GAAIRC" || id == "NAAIRC") {
			// Both radar meshes store their vertices relative to the mast bearing.
			if (n == "radar" && spin_on) {
				rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / Art_Period(19, 280)));
			}
		} else if (id == "GAAIRS" || id == "NAAIRS") {
			bool const is_nod_strip = (id == "NAAIRS");
			if (n == "radar" && spin_on) {
				rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / Art_Period(19, 280)));
			} else if (n.starts_with("bay_") && n.size() == 5 && n[4] >= '0' && n[4] <= '3') {
				float const raw_lift = std::clamp(in.BayLift[n[4] - '0'], 0.0f, 1.0f);
				float const lift = is_nod_strip ? Smoothstep(0.0f, 1.0f, raw_lift) : raw_lift;
				dz = -(is_nod_strip ? NAAIRS_BAY_DROP : GAAIRS_BAY_DROP) * (1.0f - lift);
			}
		} else if (id == "NAHAND") {
			if (n == "wrist_core" && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / Art_Period(9, 350)));
		} else if (id == "NATMPL") {
			// NATMPL_A: the eye goes from one side of its slit to the other and just out of sight.
			if (n == "visor_scanner" && spin_on) {
				rot = GpuMeshPose::Mat34::RotZ(Deg_To_Rad(-17.0f - 70.0f * std::cos(TAU_F * Frac(st / Art_Period(16, 350)))));
			}
		} else if (id == "GAKODK") {
			if (n == "radar_array" && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / Art_Period(22, 350)));
		} else if (id == "NAPULS") {
			if (n == "turret") rot = GpuMeshPose::Mat34::RotZ(in.TurretYawRad);
			else if (n == "cannon") {
				float const th_l = Deg_To_Rad(225.0f);
				float const pitch = in.BarrelPitchRad + std::clamp(in.Recoil, 0.0f, 1.0f) * Deg_To_Rad(4.5f);
				rot = Rot_Axis(std::cos(th_l), std::sin(th_l), 0.0f, -pitch);
			}
		} else if (id == "GAREFN") {
			if ((n == "fan_0" || n == "fan_1") && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / 1.5f));
			else if ((n == "fan_2" || n == "fan_3") && spin_on) rot = GpuMeshPose::Mat34::RotZ(-TAU_F * Frac(st / 1.5f));
		} else if (id == "NAREFN") {
			float const ang = TAU_F * Frac(st / Art_Period(20, 350));
			if (n == "fan" && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / 1.5f));
			else if (n == "unloader_chute" && in.Producing) dx = 5.5f * work * S2;
			else if (n == "flare_flame" && spin_on) {
				float const yaw = Deg_To_Rad(22.0f * std::sin(3.0f * ang));
				float const tilt = Deg_To_Rad(6.0f * std::sin(5.0f * ang));
				rot = GpuMeshPose::Multiply(GpuMeshPose::Mat34::RotZ(yaw), GpuMeshPose::Mat34::RotX(-tilt));
				float const high = std::clamp(in.Flame, 0.0f, 1.0f);
				float const wide = std::sqrt(high);
				for (int r = 0; r < 3; ++r) {
					rot.M[r * 4 + 0] *= wide;
					rot.M[r * 4 + 1] *= wide;
					rot.M[r * 4 + 2] *= high;
				}
			}
		} else if (id == "GAPLUG_E") {
			if (n == "seeker_head" && spin_on) {
				float const u = Frac(st / Art_Period(14, 220));
				float w = 1.0f;
				if (u < 2.0f / 15.0f) w = Smoothstep(0.0f, 2.0f / 15.0f, u);
				else if (u >= 10.5f / 15.0f) w = 1.0f - Smoothstep(10.5f / 15.0f, 1.0f, u);
				rot = GpuMeshPose::Mat34::RotZ(Deg_To_Rad(24.0f * w));
			}
		} else if (id == "GAPLUG_F") {
			if (n == "dish_head" && spin_on) {
				float const w = 0.5f - 0.5f * std::cos(TAU_F * Frac(st / Art_Period(28, 220)));
				rot = GpuMeshPose::Mat34::RotZ(Deg_To_Rad(46.0f * w));
			}
		} else if (id == "GAPLUG_G") {
			// The 15 pictures of a turn; the model stands as in the first.
			if (n == "dish_head" && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / Art_Period(15, 220)));
		} else if (id == "GAPOWR") {
			if (n == "turbine_core" && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / Art_Period(12, 220)));
		} else if (id == "GAPOWR_B") {
			if (n == "turbine_ring" && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / Art_Period(12, 220)));
		} else if (id == "NAPOWR" || id == "NAAPWR") {
			// The pictures of 1999 show no fan in a tower, so the speeds are those of the models. The blades drive air up when they turn clockwise.
			if ((n == "reactor_core" || n == "aux_core_1" || n == "aux_core_2") && spin_on) {
				rot = GpuMeshPose::Mat34::RotZ(-TAU_F * Frac(st / (id == "NAPOWR" ? 3.0f : 2.5f)));
			}
		} else if (id == "CAARAY" && spin_on) {
			// CAARAY_A and _B turn all the way round, _C 25 degrees to either side.
			float const turn = TAU_F * Frac(st / Art_Period(16, 350));
			if (n == "dish_a") rot = GpuMeshPose::Mat34::RotZ(turn);
			else if (n == "dish_b") rot = GpuMeshPose::Mat34::RotZ(turn + Deg_To_Rad(150.0f));
			else if (n == "top" || n == "dish_top") rot = GpuMeshPose::Mat34::RotZ(Deg_To_Rad(25.0f * (1.0f - std::cos(turn))));
		} else if (id == "CAARMR") {
			// The cloth is modelled along +x; CAARMR_A flies it to the left of its pole.
			if (n == "flag") rot = GpuMeshPose::Mat34::RotZ(Deg_To_Rad(-135.0f));
		} else if (id == "CASPIK" && spin_on) {
			float const ph = TAU_F * Frac(st / 9.0f);
			if (n == "rotor") {
				rot = GpuMeshPose::Mat34::RotZ(-ph);
			} else if (n == "plunger_1" || n == "plunger_2" || n == "plunger_3") {
				float const offset = float(n.back() - '1') * (TAU_F / 3.0f);
				dz = 0.79524226f - 1.68066663f * std::cos(ph - offset);
			} else if (n == "plasma") {
				float const pulse = std::cos(2.0f * ph);
				rot.M[0] = rot.M[5] = 0.99f + 0.05f * pulse;
				rot.M[10] = 1.095f + 0.315f * pulse;
			}
		}

		int const p = (parents != nullptr) ? parents[i] : -1;
		float const px = (pivots != nullptr) ? pivots[i][0] : 0.0f;
		float const py = (pivots != nullptr) ? pivots[i][1] : 0.0f;
		float const pz = (pivots != nullptr) ? pivots[i][2] : 0.0f;
		GpuMeshPose::Mat34 local = rot;
		local.M[3] = px + dx;
		local.M[7] = py + dy;
		local.M[11] = pz + dz;
		if (p >= 0 && p < i) {
			out_world[i] = GpuMeshPose::Multiply(out_world[p], local);
		} else {
			out_world[i] = local;
		}
	}

	if (in.YawRad != 0.0f) {
		GpuMeshPose::Mat34 const root = GpuMeshPose::Mat34::RotZ(in.YawRad);
		for (int i = 0; i < count; ++i) {
			out_world[i] = GpuMeshPose::Multiply(root, out_world[i]);
		}
	}
}

inline void Evaluate_Building_Nodes(std::string_view id_raw, int node_count, int const * parents,
	float const (*pivots)[3], char const * const * names, BuildingPoseInput const & in, GpuMeshPose::Mat34 * out_world)
{
	if (node_count <= 0) {
		return;
	}
	std::string const id = Base_Building_Id(id_raw);
	Evaluate_Building_Nodes_Base(id, Has_Building_Kinematics(id), node_count, parents, pivots, names, in, out_world);
}

inline void Scale_World_Nodes(GpuMeshPose::Mat34 * world, int count, float scale)
{
	if (world == nullptr || count <= 0 || !std::isfinite(scale) || !(scale > 0.0f) || scale == 1.0f) {
		return;
	}
	for (int i = 0; i < count; ++i) {
		for (float & entry : world[i].M) {
			entry *= scale;
		}
	}
}

// Scales geometric lamp radii in lockstep with a scaled building model, leaving 1-based LIGHT indices untouched.
inline float Scale_Lamp_Radius(BuildingLamp::KindType kind, float radius, float scale)
{
	if (kind == BuildingLamp::LIGHT) {
		return radius;
	}
	float const s = (std::isfinite(scale) && scale > 0.0f) ? std::clamp(scale, 0.25f, 4.0f) : 1.0f;
	return std::clamp(radius * s, 0.1f, 99.0f);
}

/*
 * Presentation-only Hand-of-Nod-style rising emergence for the GDI Barracks (GAPILE) sliding doorway.
 * A trained soldier starts recessed below the threshold inside the parted sliding doors (behind the canopy
 * and cheek walls in true 3D depth), rises smoothly onto the concrete ramp top, walks down the ramp on top
 * of its surface, and blends back onto his simulation trajectory before stopping in exit cell (x+1, y+2).
 * Adapts automatically to manifest OffsetX/OffsetY and Scale.
 */
namespace GdiBarracksExit {

inline constexpr float CELL_MESH = 33.9411255f;
inline constexpr float DOOR_X = 8.61f;			// Unscaled doorway & ramp centerline.
inline constexpr float START_Y = -28.50f;		// Just inside the parted sliding doors (at -28.12).
inline constexpr float RAMP_TOP = -35.10f;		// Top of the exposed concrete ramp between the cheek walls.
inline constexpr float RAMP_FOOT = -44.55f;		// Foot of the concrete ramp on the apron.
inline constexpr float SLAB = 0.84f;			// Ramp-top slab elevation above ground.
inline constexpr float DOWN_START = 8.50f;		// Sunk depth inside the doorway at walked == 0 (scaled with model).
inline constexpr float THROUGH_BASE = 13.50f;	// Door stays open while clearing the cheek walls (scaled with model).
inline constexpr float BLEND_START = 11.0f;		// Mesh units walked before steering back to simulation path.
inline constexpr float BACK = 24.5f;			// Fully back on simulation path before exit cell center (25.46).

// Converts manifest tactical pixel offsets (from Render_Coord) into cell coordinates of the model origin.
inline void Origin_In_Cells(float offset_x, float offset_y, float & out_cx, float & out_cy)
{
	out_cx = (0.5f * offset_x + offset_y) / 24.0f;
	out_cy = (offset_y - 0.5f * offset_x) / 24.0f;
}

// Where a GDI barracks exit spawn at cell (x+1.25, y+1.75) lands in this model's coordinate space.
inline void Appears_In_Model(float offset_x, float offset_y, float & out_x, float & out_y)
{
	float cx = 0.0f, cy = 0.0f;
	Origin_In_Cells(offset_x, offset_y, cx, cy);
	out_x = (1.25f - cx) * CELL_MESH;
	out_y = -(1.75f - cy) * CELL_MESH;
}

inline float Walked(float y, float appears_y)
{
	return std::max(appears_y - y, 0.0f);
}

inline float Through(float scale)
{
	float const s = (std::isfinite(scale) && scale > 0.0f) ? std::clamp(scale, 0.25f, 4.0f) : 1.0f;
	return THROUGH_BASE * s;
}

// px, py: soldier's real simulation position in this model's space; late: 0..1 fallback if blocked/stopped.
inline BarracksDoorMath::Place Comes_Out(float px, float py, float appears_y, float scale, float late)
{
	float const s = (std::isfinite(scale) && scale > 0.0f) ? std::clamp(scale, 0.25f, 4.0f) : 1.0f;
	float const door_x = DOOR_X * s;
	float const start_y = START_Y * s;
	float const ramp_top = RAMP_TOP * s;
	float const ramp_foot = RAMP_FOOT * s;
	float const slab = SLAB * s;
	float const down_start = DOWN_START * s;
	float const rise_dist = std::max(start_y - ramp_top, 1.0f);
	float const blend_start = std::max(BLEND_START, rise_dist + 1.5f);
	float const back = std::max(BACK, blend_start + 8.0f);
	float const clamped_late = std::isfinite(late) ? std::clamp(late, 0.0f, 1.0f) : 1.0f;

	auto const at = [&](float x, float y) {
		float const walked = Walked(y, appears_y);
		float const own = std::max(GpuMeshRigs::Ease((walked - blend_start) / (back - blend_start)), GpuMeshRigs::Ease(clamped_late));
		float const ramp_y = start_y - walked;
		BarracksDoorMath::Place place;
		place.X = (door_x - x) * (1.0f - own);
		place.Y = (ramp_y - y) * (1.0f - own);
		float const climb = GpuMeshRigs::Ease(walked / rise_dist);
		float const ramp_t = std::clamp((ramp_y - ramp_foot) / std::max(ramp_top - ramp_foot, 1.0e-3f), 0.0f, 1.0f);
		float const z_on_path = (walked < rise_dist) ? std::lerp(-down_start, slab, climb) : (slab * ramp_t);
		place.Up = z_on_path * (1.0f - own);
		return place;
	};

	BarracksDoorMath::Place place = at(px, py);
	if (Walked(py, appears_y) >= back || clamped_late >= 1.0f) {
		return place;
	}
	BarracksDoorMath::Place const next = at(px + 0.167f, py - 0.5f);
	float const own_way = std::atan2(-0.5f, 0.167f);
	place.Turn = std::remainder(std::atan2(next.Y - 0.5f - place.Y, next.X + 0.167f - place.X) - own_way, GpuMeshRigs::TURN);
	return place;
}

}	// namespace GdiBarracksExit

}	// namespace GpuMeshBuilding
