/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "urbandirectormath.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

/// <summary>
/// Deterministic 3-tier spatial geofencing & containment engine bounded to Map.MapRect:
///   - Tier 1: 1x1 StaticCellBits (1 B/cell) + incremental TibDirtyRing[64]
///   - Tier 2: 2x2 GeoTile (4 B/tile: 16-bit FenceLayerBits, EgressDepth 0..15, WardID+EgressDir8)
///   - Tier 3: 8x8 GeoSector (4 B/sector: AnyLayerBits hint + DirtyGen, cap 24 dirty sectors/tick)
///
/// Features anti-cheese per-house Union-Find military base clustering (W >= 6, link <= 7,
/// zero AABB bleed via chamfered footprints + 1-tile closing, <= 35% global suppression floor,
/// 450/180 tick decay + 60-tick debounce), strict monotonic one-way MovePermit egress valve,
/// Crossing-Clearance Supremacy, and [UrbanGeofences] INI parse/format/serialize/CRC.
///
/// Strictly SimLint-clean: pure integer, zero floats, zero per-tick heap allocations,
/// zero engine includes.
/// </summary>
namespace UrbanGeofence {

	constexpr int MAX_BASE_CLUSTERS = 24;
	constexpr int MAX_BASE_MEMBERS = 256;
	constexpr int MAX_TURRET_BUBBLES = 32;
	constexpr int MAX_DYNAMIC_FENCES = 64;
	constexpr int MAX_AUTHORED_FENCES = 32;
	constexpr int MAX_CROSSING_LOCKS = 64;
	constexpr int MAX_HOUSES = UrbanDirectorMath::MAX_HOUSES;
	constexpr int TIB_DIRTY_RING_CAP = UrbanDirectorMath::TIB_DIRTY_RING_CAP;

	constexpr int BASE_QUALIFY_WEIGHT = 6;
	constexpr int BASE_CLUSTER_LINK_DIST = 7;
	constexpr int BASE_CORE_RADIUS_MAX = 2;
	constexpr int BASE_BUFFER_RADIUS_MAX = 2;			// Core(2) + Buf(2) <= 4 < Sight(5..8) (Rule S2).
	constexpr int TURRET_MICRO_AVOID_RADIUS = 2;		// Lone active turret emits tiny soft avoid only.
	constexpr int BASE_DECAY_DESTROY_TICKS = 450;		// 30 s decay after base destruction.
	constexpr int BASE_DECAY_PACKUP_TICKS = 180;		// 12 s decay after clean MCV pack-up.
	constexpr int BASE_DEBOUNCE_TICKS = 60;				// 4 s deploy/undeploy debounce.
	constexpr int MAX_DECAYING_CLUSTERS_PER_HOUSE = 2;	// Anti-grief cap on concurrent decaying ghosts per house.
	constexpr int MAX_DIRTY_SECTORS_PER_TICK = 24;
	constexpr int MAX_SUPPRESSION_PERCENT = 35;			// Global urban suppression floor.
	constexpr int COST_IMPASSABLE = 0x3FFFFFFF;
	constexpr uint8_t EGRESS_DIR_NONE = 0x0Fu;

	// 16-bit FenceLayerBits stored per 2x2 GeoTile and summarized per 8x8 GeoSector.
	enum FenceLayerBits : uint16_t {
		GF_NONE               = 0x0000u,
		GF_BASE_CORE          = 1u << 0,
		GF_BASE_BUFFER        = 1u << 1,
		GF_NO_SPAWN           = 1u << 2,
		GF_SOFT_CIV_AVOID     = 1u << 3,
		GF_HARD_CIV_EXCLUDE   = 1u << 4,
		GF_EMERGENCY_STAGING  = 1u << 5,
		GF_POLICE_CORDON      = 1u << 6,
		GF_TIBERIUM_CONTAM    = 1u << 7,
		GF_RAIL_ROW           = 1u << 8,
		GF_CROSSING_LOCK      = 1u << 9,
		GF_VIADUCT_RAMP_EXCL  = 1u << 10,
		GF_WATERFRONT_CLIFF   = 1u << 11,
		GF_URBAN_KEEP_IN      = 1u << 12,
		GF_MAP_NO_SPAWN       = 1u << 13,
		GF_MAP_EXCLUDE        = 1u << 14,
		GF_MAP_KEEP_IN        = 1u << 15
	};

	constexpr uint16_t GF_BASE_MASK = GF_BASE_CORE | GF_BASE_BUFFER;
	constexpr uint16_t GF_HARD_EXCL_CIV_MASK =
		GF_BASE_CORE | GF_HARD_CIV_EXCLUDE | GF_MAP_EXCLUDE | GF_VIADUCT_RAMP_EXCL | GF_WATERFRONT_CLIFF;

	// 1x1 StaticCellBits (1 byte per MapRect cell).
	enum StaticCellBits : uint8_t {
		SGF_NONE              = 0x00u,
		SGF_RAIL_ROW          = 1u << 0,
		SGF_RAIL_XING_PORTAL  = 1u << 1,
		SGF_VIADUCT_RAMP_EXCL = 1u << 2,
		SGF_WATERFRONT_CLIFF  = 1u << 3,
		SGF_URBAN_KEEP_IN     = 1u << 4,
		SGF_TIB_CONTAM        = 1u << 5,
		SGF_HAS_AUTHORED      = 1u << 6,
		SGF_ARTERIAL_ROAD     = 1u << 7
	};

	// Agent filtering mask.
	enum AgentMaskBits : uint8_t {
		AGENT_NONE        = 0x00u,
		AGENT_PED_CALM    = 1u << 0,
		AGENT_PED_FLEE    = 1u << 1,
		AGENT_CAR_AMBIENT = 1u << 2,
		AGENT_RESPONDER   = 1u << 3,
		AGENT_RIOT        = 1u << 4,
		AGENT_TRAIN       = 1u << 5,
		AGENT_GPU_CROWD   = 1u << 6,
		AGENT_ALL_PED     = AGENT_PED_CALM | AGENT_PED_FLEE | AGENT_GPU_CROWD,
		AGENT_ALL_CIV     = AGENT_PED_CALM | AGENT_PED_FLEE | AGENT_CAR_AMBIENT | AGENT_GPU_CROWD,
		AGENT_ALL         = 0x7Fu
	};

	enum BaseMemberFlags : uint8_t {
		BMF_NONE          = 0x00u,
		BMF_CONYARD       = 1u << 0,
		BMF_ACTIVE_TURRET = 1u << 1
	};

	enum BaseClusterFlags : uint8_t {
		BCF_NONE         = 0x00u,
		BCF_ACTIVE       = 1u << 0,
		BCF_DECAYING     = 1u << 1,
		BCF_CLEAN_PACKUP = 1u << 2,
		BCF_SUPPRESSED   = 1u << 3,
		BCF_HAS_CONYARD  = 1u << 4
	};

	enum AuthoredShape : uint8_t {
		ASHAPE_RECT     = 0u,
		ASHAPE_CIRCLE   = 1u,
		ASHAPE_WAYPOINT = 2u
	};

	enum AuthoredKind : uint8_t {
		AKIND_NO_SPAWN       = 0u,
		AKIND_SOFT_AVOID     = 1u,
		AKIND_EXCLUDE        = 2u,
		AKIND_CORDON         = 3u,
		AKIND_KEEP_IN        = 4u,
		AKIND_EMERGENCY_ONLY = 5u,
		AKIND_RAIL_HOLD      = 6u
	};

	enum class MovePermit : uint8_t {
		Allow = 0,
		SoftAvoid = 1,
		EgressOnly = 2,
		Deny = 3
	};

	struct GeoTile {
		uint16_t LayerBits = GF_NONE;
		uint8_t EgressDepth = 0u;			// 0 = outside hard exclusion, 1..15 = steps to exit.
		uint8_t WardAndDir = EGRESS_DIR_NONE;

		uint8_t Ward_ID(void) const { return static_cast<uint8_t>((WardAndDir >> 4) & 0x0Fu); }
		uint8_t Egress_Dir8(void) const { return static_cast<uint8_t>(WardAndDir & 0x0Fu); }
		void Set_Ward_ID(uint8_t ward)
		{
			WardAndDir = static_cast<uint8_t>(((ward & 0x0Fu) << 4) | (WardAndDir & 0x0Fu));
		}
		void Set_Egress_Dir8(uint8_t dir8)
		{
			WardAndDir = static_cast<uint8_t>((WardAndDir & 0xF0u) | (dir8 & 0x0Fu));
		}
	};
	static_assert(sizeof(GeoTile) == 4, "GeoTile must stay 4 bytes");

	struct GeoSector {
		uint16_t AnyLayerBits = GF_NONE;
		uint16_t DirtyGen = 0u;				// Bit 15 = dirty flag, bits 0..14 = raster generation.

		bool Is_Dirty(void) const { return (DirtyGen & 0x8000u) != 0u; }
		void Mark_Dirty(void) { DirtyGen |= 0x8000u; }
		void Clear_Dirty(uint16_t gen) { DirtyGen = static_cast<uint16_t>(gen & 0x7FFFu); }
	};
	static_assert(sizeof(GeoSector) == 4, "GeoSector must stay 4 bytes");

	struct BuildingQualTraits {
		bool IsNeutralOrPassive = false;
		bool IsWall = false;
		bool IsLaserFence = false;
		bool IsFirestormWall = false;
		bool IsSilo = false;
		bool IsPavingPlugOrRubble = false;
		bool IsConsideredVehicle = false;
		bool IsConstructionYard = false;
		bool IsWeaponsFactory = false;
		bool IsAirstrip = false;
		bool IsTemple = false;
		bool IsNukeSilo = false;
		bool HasSuperWeapon = false;
		bool IsRadar = false;
		bool IsRefinery = false;
		bool IsWeeder = false;
		bool IsFactory = false;
		bool IsHelipad = false;
		bool IsCanUnitRepair = false;
		bool IsCloakGenerator = false;
		int PowerOutput = 0;
		bool IsArmedDefense = false;
		bool IsSAM = false;
		bool IsEMPulseCannon = false;
	};

	/// <summary>
	/// Anti-cheese military base qualification weighting (Section 7.2):
	///   Tier 3 (W=8, R=2): ConYard, WarFactory, Airstrip, Temple, NukeSilo, SuperWeapon, Radar
	///   Tier 2 (W=5, R=2): Refinery, Weeder, Factory (ToBuild!=NONE), Helipad, Repair, CloakGen
	///   Tier 1 (W=2, R=1): Power > 0, armed BaseDefense, SAM, EMP (cannot form base core alone!)
	///   Tier 0 (W=0, R=0): Neutral, Walls, LaserFence, Firestorm, Silos, Paving/Plugs/Rubble, Vehicles
	/// </summary>
	inline void Classify_Building_Weight(
		BuildingQualTraits const & t,
		uint8_t & out_weight,
		uint8_t & out_radius,
		uint8_t & out_flags)
	{
		out_weight = 0u;
		out_radius = 0u;
		out_flags = BMF_NONE;

		if (t.IsNeutralOrPassive || t.IsWall || t.IsLaserFence || t.IsFirestormWall
			|| t.IsSilo || t.IsPavingPlugOrRubble || t.IsConsideredVehicle) {
			return;
		}
		if (t.IsConstructionYard || t.IsWeaponsFactory || t.IsAirstrip || t.IsTemple
			|| t.IsNukeSilo || t.HasSuperWeapon || t.IsRadar) {
			out_weight = 8u;
			out_radius = 2u;
			if (t.IsConstructionYard) {
				out_flags |= BMF_CONYARD;
			}
			return;
		}
		if (t.IsRefinery || t.IsWeeder || t.IsFactory || t.IsHelipad
			|| t.IsCanUnitRepair || t.IsCloakGenerator) {
			out_weight = 5u;
			out_radius = 2u;
			return;
		}
		if (t.PowerOutput > 0 || t.IsArmedDefense || t.IsSAM || t.IsEMPulseCannon) {
			out_weight = 2u;
			out_radius = 1u;
			if (t.IsArmedDefense || t.IsSAM || t.IsEMPulseCannon) {
				out_flags |= BMF_ACTIVE_TURRET;
			}
		}
	}

	struct BaseMemberFootprint {
		int16_t MinX = 0;
		int16_t MinY = 0;
		int16_t MaxX = 0;
		int16_t MaxY = 0;
		int8_t HouseIndex = -1;
		uint8_t Weight = 0u;
		uint8_t CoreRadius = 0u;
		uint8_t Flags = BMF_NONE;
	};

	struct BaseCluster {
		int16_t MinX = 0;
		int16_t MinY = 0;
		int16_t MaxX = 0;
		int16_t MaxY = 0;
		int8_t HouseIndex = -1;
		uint8_t Flags = BCF_NONE;
		uint16_t TotalWeight = 0u;
		uint16_t MemberStart = 0u;
		uint16_t MemberCount = 0u;
		uint16_t DecayTicks = 0u;
		uint16_t Pad = 0u;
	};

	struct TurretBubble {
		int16_t CenterX = 0;
		int16_t CenterY = 0;
		int8_t HouseIndex = -1;
		uint8_t Radius = TURRET_MICRO_AVOID_RADIUS;
		uint8_t Active = 0u;
		uint8_t Pad = 0u;
	};

	struct HouseDebounceState {
		uint16_t DebounceTicks = 0u;
		uint8_t Dirty = 0u;
		uint8_t HadQualifiedBase = 0u;
		uint8_t LastChangeWasPackup = 0u;
		uint8_t Pad = 0u;
	};

	struct DynamicFence {
		uint16_t Id = 0u;
		uint16_t LayerBits = GF_NONE;
		int16_t CenterX = 0;
		int16_t CenterY = 0;
		int16_t HalfW = 0;
		int16_t HalfH = 0;
		uint16_t RemainingTicks = 0u;		// 0xFFFF = persistent until removed.
		uint8_t Shape = 0u;					// 0 = chamfered circle, 1 = rect.
		uint8_t AgentMask = AGENT_ALL_CIV;
		uint8_t Active = 0u;
		uint8_t Pad = 0u;
	};

	struct AuthoredFence {
		uint8_t Active = 0u;
		uint8_t Shape = ASHAPE_RECT;
		uint8_t Kind = AKIND_NO_SPAWN;
		uint8_t AgentMask = AGENT_ALL_CIV;
		int16_t X0 = 0;
		int16_t Y0 = 0;
		int16_t X1 = 0;						// Rect max X, or Radius for Circle/Waypoint.
		int16_t Y1 = 0;						// Rect max Y.
		int16_t WaypointID = -1;
		char Label[24] = {};				// Excluded from SIMCRC.
	};

	struct CrossingLockRect {
		int16_t MinX = 0;
		int16_t MinY = 0;
		int16_t MaxX = 0;
		int16_t MaxY = 0;
		uint8_t Active = 0u;
		uint8_t Pad = 0u;
	};

	struct GeoQueryResult {
		uint16_t LayerBits = GF_NONE;
		uint8_t StaticBits = SGF_NONE;
		uint8_t EgressDepth = 0u;
		uint8_t EgressDir8 = EGRESS_DIR_NONE;
		uint8_t WardID = 0u;
	};

	inline uint16_t Authored_Kind_To_Layer_Bits(uint8_t kind)
	{
		switch (kind) {
			case AKIND_NO_SPAWN:       return GF_MAP_NO_SPAWN | GF_NO_SPAWN;
			case AKIND_SOFT_AVOID:     return GF_SOFT_CIV_AVOID;
			case AKIND_EXCLUDE:        return GF_MAP_EXCLUDE | GF_HARD_CIV_EXCLUDE;
			case AKIND_CORDON:         return GF_POLICE_CORDON;
			case AKIND_KEEP_IN:        return GF_MAP_KEEP_IN;
			case AKIND_EMERGENCY_ONLY: return GF_EMERGENCY_STAGING | GF_SOFT_CIV_AVOID;
			case AKIND_RAIL_HOLD:      return GF_CROSSING_LOCK;
			default:                   return GF_NONE;
		}
	}

	inline bool Parse_Int_Token(char const * s, int len, int & out_val)
	{
		if (s == nullptr || len <= 0) {
			return false;
		}
		int i = 0;
		while (i < len && (s[i] == ' ' || s[i] == '\t')) ++i;
		int end = len;
		while (end > i && (s[end - 1] == ' ' || s[end - 1] == '\t')) --end;
		if (i >= end) {
			return false;
		}
		bool neg = false;
		if (s[i] == '-') {
			neg = true;
			++i;
		} else if (s[i] == '+') {
			++i;
		}
		if (i >= end || s[i] < '0' || s[i] > '9') {
			return false;
		}
		int v = 0;
		for (; i < end; ++i) {
			if (s[i] < '0' || s[i] > '9') {
				return false;
			}
			v = v * 10 + (s[i] - '0');
			if (v > 30000) v = 30000;
		}
		out_val = neg ? -v : v;
		return true;
	}

	inline uint8_t Parse_Agent_Mask(char const * s, int len)
	{
		if (s == nullptr || len <= 0) {
			return AGENT_ALL_CIV;
		}
		int num = 0;
		if (Parse_Int_Token(s, len, num)) {
			return static_cast<uint8_t>(num & AGENT_ALL);
		}
		uint8_t mask = AGENT_NONE;
		int pos = 0;
		while (pos < len) {
			while (pos < len && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '|')) ++pos;
			int start = pos;
			while (pos < len && s[pos] != '|') ++pos;
			int end = pos;
			while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t')) --end;
			int const tlen = end - start;
			if (tlen <= 0) continue;
			if (UrbanDirectorMath::Str_Eq_NoCase_Len(s + start, tlen, "All")) mask |= AGENT_ALL;
			else if (UrbanDirectorMath::Str_Eq_NoCase_Len(s + start, tlen, "Civ")) mask |= AGENT_ALL_CIV;
			else if (UrbanDirectorMath::Str_Eq_NoCase_Len(s + start, tlen, "Ped")) mask |= AGENT_ALL_PED;
			else if (UrbanDirectorMath::Str_Eq_NoCase_Len(s + start, tlen, "PedCalm")) mask |= AGENT_PED_CALM;
			else if (UrbanDirectorMath::Str_Eq_NoCase_Len(s + start, tlen, "PedFlee")) mask |= AGENT_PED_FLEE;
			else if (UrbanDirectorMath::Str_Eq_NoCase_Len(s + start, tlen, "Car")) mask |= AGENT_CAR_AMBIENT;
			else if (UrbanDirectorMath::Str_Eq_NoCase_Len(s + start, tlen, "Responder")) mask |= AGENT_RESPONDER;
			else if (UrbanDirectorMath::Str_Eq_NoCase_Len(s + start, tlen, "Riot")) mask |= AGENT_RIOT;
			else if (UrbanDirectorMath::Str_Eq_NoCase_Len(s + start, tlen, "Train")) mask |= AGENT_TRAIN;
			else if (UrbanDirectorMath::Str_Eq_NoCase_Len(s + start, tlen, "GpuCrowd")) mask |= AGENT_GPU_CROWD;
		}
		return mask == AGENT_NONE ? AGENT_ALL_CIV : mask;
	}

	/// <summary>
	/// Parses one [UrbanGeofences] INI entry value:
	///   Rect,<Kind>,<Agents>,x0,y0,x1,y1[,Label]
	///   Circle,<Kind>,<Agents>,cx,cy,radius[,Label]
	///   Waypoint,<Kind>,<Agents>,wp_id,radius[,Label]
	/// </summary>
	inline bool Parse_Authored_Fence(char const * value, AuthoredFence & out)
	{
		out = AuthoredFence{};
		if (value == nullptr || *value == '\0') {
			return false;
		}

		// Split up to 8 comma-separated tokens.
		char const * tok_ptr[8] = {};
		int tok_len[8] = {};
		int ntok = 0;
		char const * p = value;
		while (*p != '\0' && ntok < 8) {
			while (*p == ' ' || *p == '\t') ++p;
			char const * start = p;
			while (*p != '\0' && *p != ',') ++p;
			char const * end = p;
			while (end > start && (end[-1] == ' ' || end[-1] == '\t')) --end;
			tok_ptr[ntok] = start;
			tok_len[ntok] = static_cast<int>(end - start);
			++ntok;
			if (*p == ',') ++p;
		}
		if (ntok < 5) {
			return false;
		}

		if (UrbanDirectorMath::Str_Eq_NoCase_Len(tok_ptr[0], tok_len[0], "Rect")) {
			out.Shape = ASHAPE_RECT;
		} else if (UrbanDirectorMath::Str_Eq_NoCase_Len(tok_ptr[0], tok_len[0], "Circle")) {
			out.Shape = ASHAPE_CIRCLE;
		} else if (UrbanDirectorMath::Str_Eq_NoCase_Len(tok_ptr[0], tok_len[0], "Waypoint")) {
			out.Shape = ASHAPE_WAYPOINT;
		} else {
			return false;
		}

		if (UrbanDirectorMath::Str_Eq_NoCase_Len(tok_ptr[1], tok_len[1], "NoSpawn")) out.Kind = AKIND_NO_SPAWN;
		else if (UrbanDirectorMath::Str_Eq_NoCase_Len(tok_ptr[1], tok_len[1], "SoftAvoid")) out.Kind = AKIND_SOFT_AVOID;
		else if (UrbanDirectorMath::Str_Eq_NoCase_Len(tok_ptr[1], tok_len[1], "Exclude")) out.Kind = AKIND_EXCLUDE;
		else if (UrbanDirectorMath::Str_Eq_NoCase_Len(tok_ptr[1], tok_len[1], "Cordon")) out.Kind = AKIND_CORDON;
		else if (UrbanDirectorMath::Str_Eq_NoCase_Len(tok_ptr[1], tok_len[1], "KeepIn")) out.Kind = AKIND_KEEP_IN;
		else if (UrbanDirectorMath::Str_Eq_NoCase_Len(tok_ptr[1], tok_len[1], "EmergencyOnly")) out.Kind = AKIND_EMERGENCY_ONLY;
		else if (UrbanDirectorMath::Str_Eq_NoCase_Len(tok_ptr[1], tok_len[1], "RailHold")) out.Kind = AKIND_RAIL_HOLD;
		else return false;

		out.AgentMask = Parse_Agent_Mask(tok_ptr[2], tok_len[2]);

		int label_tok = -1;
		if (out.Shape == ASHAPE_RECT) {
			if (ntok < 7) return false;
			int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
			if (!Parse_Int_Token(tok_ptr[3], tok_len[3], x0)
				|| !Parse_Int_Token(tok_ptr[4], tok_len[4], y0)
				|| !Parse_Int_Token(tok_ptr[5], tok_len[5], x1)
				|| !Parse_Int_Token(tok_ptr[6], tok_len[6], y1)) {
				return false;
			}
			out.X0 = static_cast<int16_t>(std::min(x0, x1));
			out.Y0 = static_cast<int16_t>(std::min(y0, y1));
			out.X1 = static_cast<int16_t>(std::max(x0, x1));
			out.Y1 = static_cast<int16_t>(std::max(y0, y1));
			if (ntok >= 8) label_tok = 7;
		} else if (out.Shape == ASHAPE_CIRCLE) {
			if (ntok < 6) return false;
			int cx = 0, cy = 0, rad = 0;
			if (!Parse_Int_Token(tok_ptr[3], tok_len[3], cx)
				|| !Parse_Int_Token(tok_ptr[4], tok_len[4], cy)
				|| !Parse_Int_Token(tok_ptr[5], tok_len[5], rad)) {
				return false;
			}
			out.X0 = static_cast<int16_t>(cx);
			out.Y0 = static_cast<int16_t>(cy);
			out.X1 = static_cast<int16_t>(std::clamp(rad, 1, 64));
			out.Y1 = out.X1;
			if (ntok >= 7) label_tok = 6;
		} else {
			int wp = -1, rad = 0;
			if (!Parse_Int_Token(tok_ptr[3], tok_len[3], wp)
				|| !Parse_Int_Token(tok_ptr[4], tok_len[4], rad)
				|| wp < 0) {
				return false;
			}
			out.WaypointID = static_cast<int16_t>(wp);
			out.X1 = static_cast<int16_t>(std::clamp(rad, 1, 64));
			out.Y1 = out.X1;
			if (ntok >= 6) label_tok = 5;
		}

		if (label_tok >= 0 && tok_len[label_tok] > 0) {
			int const copy_n = std::min(tok_len[label_tok], static_cast<int>(sizeof(out.Label)) - 1);
			std::memcpy(out.Label, tok_ptr[label_tok], static_cast<size_t>(copy_n));
			out.Label[copy_n] = '\0';
		}
		out.Active = 1u;
		return true;
	}

	inline bool Format_Authored_Fence(AuthoredFence const & f, char * buf, int buf_size)
	{
		if (!f.Active || buf == nullptr || buf_size <= 0) {
			return false;
		}
		char const * shape = (f.Shape == ASHAPE_RECT) ? "Rect" : (f.Shape == ASHAPE_CIRCLE ? "Circle" : "Waypoint");
		char const * kind = "NoSpawn";
		switch (f.Kind) {
			case AKIND_NO_SPAWN:       kind = "NoSpawn"; break;
			case AKIND_SOFT_AVOID:     kind = "SoftAvoid"; break;
			case AKIND_EXCLUDE:        kind = "Exclude"; break;
			case AKIND_CORDON:         kind = "Cordon"; break;
			case AKIND_KEEP_IN:        kind = "KeepIn"; break;
			case AKIND_EMERGENCY_ONLY: kind = "EmergencyOnly"; break;
			case AKIND_RAIL_HOLD:      kind = "RailHold"; break;
			default: break;
		}
		char const * agents = (f.AgentMask == AGENT_ALL) ? "All" : (f.AgentMask == AGENT_ALL_CIV ? "Civ" : nullptr);
		char agent_buf[16];
		if (agents == nullptr) {
			std::snprintf(agent_buf, sizeof(agent_buf), "%u", static_cast<unsigned>(f.AgentMask));
			agents = agent_buf;
		}
		int written = 0;
		if (f.Shape == ASHAPE_RECT) {
			if (f.Label[0] != '\0') {
				written = std::snprintf(buf, static_cast<size_t>(buf_size), "%s,%s,%s,%d,%d,%d,%d,%s",
					shape, kind, agents, f.X0, f.Y0, f.X1, f.Y1, f.Label);
			} else {
				written = std::snprintf(buf, static_cast<size_t>(buf_size), "%s,%s,%s,%d,%d,%d,%d",
					shape, kind, agents, f.X0, f.Y0, f.X1, f.Y1);
			}
		} else if (f.Shape == ASHAPE_CIRCLE) {
			if (f.Label[0] != '\0') {
				written = std::snprintf(buf, static_cast<size_t>(buf_size), "%s,%s,%s,%d,%d,%d,%s",
					shape, kind, agents, f.X0, f.Y0, f.X1, f.Label);
			} else {
				written = std::snprintf(buf, static_cast<size_t>(buf_size), "%s,%s,%s,%d,%d,%d",
					shape, kind, agents, f.X0, f.Y0, f.X1);
			}
		} else {
			if (f.Label[0] != '\0') {
				written = std::snprintf(buf, static_cast<size_t>(buf_size), "%s,%s,%s,%d,%d,%s",
					shape, kind, agents, f.WaypointID, f.X1, f.Label);
			} else {
				written = std::snprintf(buf, static_cast<size_t>(buf_size), "%s,%s,%s,%d,%d",
					shape, kind, agents, f.WaypointID, f.X1);
			}
		}
		return written > 0 && written < buf_size;
	}

	inline int Box_Chebyshev_Dist(int ax0, int ay0, int ax1, int ay1, int bx0, int by0, int bx1, int by1)
	{
		int dx = 0;
		if (ax1 < bx0) dx = bx0 - ax1;
		else if (bx1 < ax0) dx = ax0 - bx1;
		int dy = 0;
		if (ay1 < by0) dy = by0 - ay1;
		else if (by1 < ay0) dy = ay0 - by1;
		return dx > dy ? dx : dy;
	}

	inline bool Tile_In_Chamfer_Box(int tile_cx, int tile_cy, int min_x, int min_y, int max_x, int max_y, int radius)
	{
		// Exact doubled-coordinate test from 2x2 tile center (2*tile_cx+2, 2*tile_cy+2) to
		// footprint [2*min_x..2*max_x+2, 2*min_y..2*max_y+2] so R_core <= 2 and R_core+R_buf <= 4
		// holds strictly for every building parity (Rule S2).
		int const tcx2 = tile_cx * 2 + 2;
		int const tcy2 = tile_cy * 2 + 2;
		int const bx0 = min_x * 2;
		int const by0 = min_y * 2;
		int const bx1 = max_x * 2 + 2;
		int const by1 = max_y * 2 + 2;
		int dx = 0;
		if (tcx2 < bx0) dx = bx0 - tcx2;
		else if (tcx2 > bx1) dx = tcx2 - bx1;
		int dy = 0;
		if (tcy2 < by0) dy = by0 - tcy2;
		else if (tcy2 > by1) dy = tcy2 - by1;
		int const max_d = std::max(0, radius * 2 - 1);
		int const cheb = dx > dy ? dx : dy;
		if (cheb > max_d) {
			return false;
		}
		if (radius >= 2 && (dx + dy) > (max_d * 2 - 1)) {
			return false;
		}
		return true;
	}

	inline bool Point_In_Chamfer_Box(int x, int y, int min_x, int min_y, int max_x, int max_y, int radius)
	{
		int dx = 0;
		if (x < min_x) dx = min_x - x;
		else if (x > max_x) dx = x - max_x;
		int dy = 0;
		if (y < min_y) dy = min_y - y;
		else if (y > max_y) dy = y - max_y;
		int const cheb = dx > dy ? dx : dy;
		if (cheb > radius) {
			return false;
		}
		// Octagonal chamfer trims sharp 2x2 corners for organic perimeters.
		if (radius >= 2 && (dx + dy) > (radius * 2 - 1)) {
			return false;
		}
		return true;
	}

	inline bool Point_In_Chamfer_Circle(int x, int y, int cx, int cy, int radius)
	{
		int const dx = x >= cx ? (x - cx) : (cx - x);
		int const dy = y >= cy ? (y - cy) : (cy - y);
		int64_t const d2 = static_cast<int64_t>(dx) * dx + static_cast<int64_t>(dy) * dy;
		int64_t const r2 = static_cast<int64_t>(radius) * radius;
		return d2 <= r2;
	}

	class Engine {
	public:
		void Reset(void)
		{
			_OriginX = 0;
			_OriginY = 0;
			_Width = 0;
			_Height = 0;
			_TileW = 0;
			_TileH = 0;
			_SectorW = 0;
			_SectorH = 0;
			_StaticCells.clear();
			_Tiles.clear();
			_TileBaseLayerBits.clear();
			_Sectors.clear();
			_SectorFenceMeta.clear();
			_BfsQueue.clear();
			_BfsDist.clear();

			_BaseClusterCount = 0u;
			_BaseMemberCount = 0u;
			_TurretBubbleCount = 0u;
			_AuthoredCount = 0u;
			_CrossingLockCount = 0u;
			_NextDynId = 1u;
			_RasterGen = 1u;
			_HasKeepInAuthored = false;
			_KeepInAgentMask = AGENT_NONE;
			_SyncMode = UrbanDirectorMath::BaseFenceSyncMode::Tight;
			_UrbanTileTotal = 0;
			_SuppressedUrbanTiles = 0;
			_LastRasterizedSectors = 0;
			_TibDirtyOverflows = 0u;
			_TibDirtyCount = 0u;
			_TibFullRescanNeeded = false;

			_BaseClusters = {};
			_BaseMembers = {};
			_TurretBubbles = {};
			_HouseDebounce = {};
			_DynFences = {};
			_AuthoredFences = {};
			_CrossingLocks = {};
		}

		/// <summary>
		/// Sizes all derived grids strictly to Map.MapRect (Init / Post_Load only — never per tick).
		/// </summary>
		void Resize(int origin_x, int origin_y, int width, int height)
		{
			_OriginX = origin_x;
			_OriginY = origin_y;
			_Width = std::max(0, width);
			_Height = std::max(0, height);
			_TileW = (_Width + 1) / 2;
			_TileH = (_Height + 1) / 2;
			_SectorW = (_Width + 7) / 8;
			_SectorH = (_Height + 7) / 8;

			size_t const cell_n = static_cast<size_t>(_Width) * static_cast<size_t>(_Height);
			size_t const tile_n = static_cast<size_t>(_TileW) * static_cast<size_t>(_TileH);
			size_t const sec_n = static_cast<size_t>(_SectorW) * static_cast<size_t>(_SectorH);

			_StaticCells.assign(cell_n, SGF_NONE);
			_Tiles.assign(tile_n, GeoTile{});
			_TileBaseLayerBits.assign(tile_n, GF_NONE);
			_Sectors.assign(sec_n, GeoSector{});
			_SectorFenceMeta.assign(sec_n, 0u);
			_BfsQueue.resize(tile_n);
			_BfsDist.assign(tile_n, 0xFFu);

			_UrbanTileTotal = 0;
			_SuppressedUrbanTiles = 0;
			_LastRasterizedSectors = 0;
			_TibDirtyOverflows = 0u;
			_TibDirtyCount = 0u;
			_TibFullRescanNeeded = false;
			Mark_All_Dirty();
		}

		int Origin_X(void) const { return _OriginX; }
		int Origin_Y(void) const { return _OriginY; }
		int Width(void) const { return _Width; }
		int Height(void) const { return _Height; }
		int Tile_W(void) const { return _TileW; }
		int Tile_H(void) const { return _TileH; }
		int Sector_W(void) const { return _SectorW; }
		int Sector_H(void) const { return _SectorH; }
		bool Is_Sized(void) const { return _Width > 0 && _Height > 0; }

		void Set_Sync_Mode(UrbanDirectorMath::BaseFenceSyncMode mode)
		{
			if (_SyncMode != mode) {
				_SyncMode = mode;
				Enforce_Global_Suppression_Floor();
				Mark_All_Dirty();
			}
		}
		UrbanDirectorMath::BaseFenceSyncMode Sync_Mode(void) const { return _SyncMode; }

		bool In_Bounds(int cx, int cy) const
		{
			int const lx = cx - _OriginX;
			int const ly = cy - _OriginY;
			return lx >= 0 && ly >= 0 && lx < _Width && ly < _Height;
		}

		void Set_Static_Cell(int cx, int cy, uint8_t bits)
		{
			if (!In_Bounds(cx, cy)) return;
			int const lx = cx - _OriginX;
			int const ly = cy - _OriginY;
			_StaticCells[static_cast<size_t>(ly) * static_cast<size_t>(_Width) + static_cast<size_t>(lx)] = bits;
		}

		void Or_Static_Cell(int cx, int cy, uint8_t bits)
		{
			if (!In_Bounds(cx, cy)) return;
			int const lx = cx - _OriginX;
			int const ly = cy - _OriginY;
			_StaticCells[static_cast<size_t>(ly) * static_cast<size_t>(_Width) + static_cast<size_t>(lx)] |= bits;
		}

		void Clear_Static_Cell_Bit(int cx, int cy, uint8_t bit)
		{
			if (!In_Bounds(cx, cy)) return;
			int const lx = cx - _OriginX;
			int const ly = cy - _OriginY;
			_StaticCells[static_cast<size_t>(ly) * static_cast<size_t>(_Width) + static_cast<size_t>(lx)] &= static_cast<uint8_t>(~bit);
		}

		uint8_t Static_Cell_At(int cx, int cy) const
		{
			if (!In_Bounds(cx, cy)) return SGF_NONE;
			int const lx = cx - _OriginX;
			int const ly = cy - _OriginY;
			return _StaticCells[static_cast<size_t>(ly) * static_cast<size_t>(_Width) + static_cast<size_t>(lx)];
		}

		void Set_Tile_Ward(int tx, int ty, uint8_t ward_id)
		{
			if (tx < 0 || ty < 0 || tx >= _TileW || ty >= _TileH) return;
			_Tiles[static_cast<size_t>(ty) * static_cast<size_t>(_TileW) + static_cast<size_t>(tx)].Set_Ward_ID(ward_id);
		}

		void Recount_Urban_Tiles(void)
		{
			int count = 0;
			for (int ty = 0; ty < _TileH; ++ty) {
				int const ly0 = ty * 2;
				int const ly1 = std::min(_Height - 1, ly0 + 1);
				for (int tx = 0; tx < _TileW; ++tx) {
					int const lx0 = tx * 2;
					int const lx1 = std::min(_Width - 1, lx0 + 1);
					bool urban = false;
					for (int ly = ly0; ly <= ly1 && !urban; ++ly) {
						for (int lx = lx0; lx <= lx1; ++lx) {
							if ((_StaticCells[static_cast<size_t>(ly) * static_cast<size_t>(_Width) + static_cast<size_t>(lx)] & SGF_URBAN_KEEP_IN) != 0u) {
								urban = true;
								break;
							}
						}
					}
					if (urban) ++count;
				}
			}
			_UrbanTileTotal = count;
		}

		void Mark_Sector_Dirty(int sx, int sy)
		{
			if (sx < 0 || sy < 0 || sx >= _SectorW || sy >= _SectorH) return;
			_Sectors[static_cast<size_t>(sy) * static_cast<size_t>(_SectorW) + static_cast<size_t>(sx)].Mark_Dirty();
		}

		void Mark_Cell_Rect_Dirty(int min_x, int min_y, int max_x, int max_y)
		{
			if (_SectorW <= 0 || _SectorH <= 0) return;
			int const sx0 = std::clamp((min_x - _OriginX) / 8, 0, _SectorW - 1);
			int const sy0 = std::clamp((min_y - _OriginY) / 8, 0, _SectorH - 1);
			int const sx1 = std::clamp((max_x - _OriginX) / 8, 0, _SectorW - 1);
			int const sy1 = std::clamp((max_y - _OriginY) / 8, 0, _SectorH - 1);
			for (int sy = sy0; sy <= sy1; ++sy) {
				for (int sx = sx0; sx <= sx1; ++sx) {
					_Sectors[static_cast<size_t>(sy) * static_cast<size_t>(_SectorW) + static_cast<size_t>(sx)].Mark_Dirty();
				}
			}
		}

		void Mark_All_Dirty(void)
		{
			for (GeoSector & sec : _Sectors) {
				sec.Mark_Dirty();
			}
		}

		void Queue_Tiberium_Dirty(int cx, int cy)
		{
			if (!In_Bounds(cx, cy)) return;
			if (static_cast<int>(_TibDirtyCount) >= TIB_DIRTY_RING_CAP) {
				if (!_TibFullRescanNeeded) {
					++_TibDirtyOverflows;
				}
				_TibFullRescanNeeded = true;
				return;
			}
			_TibDirtyRing[_TibDirtyCount++] = { static_cast<int16_t>(cx), static_cast<int16_t>(cy) };
		}

		bool Needs_Full_Tiberium_Rescan(void) const { return _TibFullRescanNeeded; }
		uint8_t Pending_Tiberium_Dirty_Count(void) const { return _TibDirtyCount; }
		uint32_t Tib_Dirty_Overflows(void) const { return _TibDirtyOverflows; }
		int Last_Rasterized_Sectors(void) const { return _LastRasterizedSectors; }
		int Dirty_Sector_Count(void) const
		{
			int cnt = 0;
			for (GeoSector const & sec : _Sectors) {
				if (sec.Is_Dirty()) ++cnt;
			}
			return cnt;
		}
		int Active_Dynamic_Fence_Count(void) const
		{
			int cnt = 0;
			for (DynamicFence const & df : _DynFences) {
				if (df.Active) ++cnt;
			}
			return cnt;
		}
		void Cluster_Counts(int & out_active, int & out_decaying, int & out_suppressed) const
		{
			out_active = 0;
			out_decaying = 0;
			out_suppressed = 0;
			for (uint16_t i = 0u; i < _BaseClusterCount; ++i) {
				uint8_t const f = _BaseClusters[i].Flags;
				if ((f & BCF_ACTIVE) != 0u) ++out_active;
				if ((f & BCF_DECAYING) != 0u) ++out_decaying;
				if ((f & BCF_SUPPRESSED) != 0u) ++out_suppressed;
			}
		}

		template<typename IsTibFn>
		void Drain_Tiberium_Dirty(IsTibFn && has_tiberium_at, int excl_radius = 3)
		{
			if (!Is_Sized()) {
				_TibDirtyCount = 0u;
				_TibFullRescanNeeded = false;
				return;
			}
			if (_TibFullRescanNeeded) {
				_TibFullRescanNeeded = false;
				_TibDirtyCount = 0u;
				for (uint8_t & c : _StaticCells) {
					c &= static_cast<uint8_t>(~SGF_TIB_CONTAM);
				}
				for (int ly = 0; ly < _Height; ++ly) {
					for (int lx = 0; lx < _Width; ++lx) {
						if (!has_tiberium_at(_OriginX + lx, _OriginY + ly)) continue;
						int const ny0 = std::max(0, ly - excl_radius);
						int const ny1 = std::min(_Height - 1, ly + excl_radius);
						int const nx0 = std::max(0, lx - excl_radius);
						int const nx1 = std::min(_Width - 1, lx + excl_radius);
						for (int ny = ny0; ny <= ny1; ++ny) {
							for (int nx = nx0; nx <= nx1; ++nx) {
								_StaticCells[static_cast<size_t>(ny) * static_cast<size_t>(_Width) + static_cast<size_t>(nx)] |= SGF_TIB_CONTAM;
							}
						}
					}
				}
				Mark_All_Dirty();
				return;
			}
			if (_TibDirtyCount == 0u) {
				return;
			}
			int const check_r = excl_radius;
			for (uint8_t i = 0u; i < _TibDirtyCount; ++i) {
				int const cx = _TibDirtyRing[i].X;
				int const cy = _TibDirtyRing[i].Y;
				int const ux0 = std::max(_OriginX, cx - check_r);
				int const uy0 = std::max(_OriginY, cy - check_r);
				int const ux1 = std::min(_OriginX + _Width - 1, cx + check_r);
				int const uy1 = std::min(_OriginY + _Height - 1, cy + check_r);
				for (int uy = uy0; uy <= uy1; ++uy) {
					for (int ux = ux0; ux <= ux1; ++ux) {
						bool near_tib = false;
						int const sy0 = std::max(_OriginY, uy - check_r);
						int const sy1 = std::min(_OriginY + _Height - 1, uy + check_r);
						int const sx0 = std::max(_OriginX, ux - check_r);
						int const sx1 = std::min(_OriginX + _Width - 1, ux + check_r);
						for (int sy = sy0; sy <= sy1 && !near_tib; ++sy) {
							for (int sx = sx0; sx <= sx1; ++sx) {
								if (has_tiberium_at(sx, sy)) {
									near_tib = true;
									break;
								}
							}
						}
						if (near_tib) {
							Or_Static_Cell(ux, uy, SGF_TIB_CONTAM);
						} else {
							Clear_Static_Cell_Bit(ux, uy, SGF_TIB_CONTAM);
						}
					}
				}
				Mark_Cell_Rect_Dirty(ux0 - 2, uy0 - 2, ux1 + 2, uy1 + 2);
			}
			_TibDirtyCount = 0u;
		}

		void Mark_House_Dirty(int house_idx, bool clean_packup = false)
		{
			if (house_idx < 0 || house_idx >= MAX_HOUSES) return;
			_HouseDebounce[house_idx].Dirty = 1u;
			if (clean_packup) {
				_HouseDebounce[house_idx].LastChangeWasPackup = 1u;
			}
		}

		bool Is_House_Dirty(int house_idx) const
		{
			if (house_idx < 0 || house_idx >= MAX_HOUSES) return false;
			return _HouseDebounce[house_idx].Dirty != 0u && _HouseDebounce[house_idx].DebounceTicks == 0u;
		}

		uint16_t House_Debounce_Ticks(int house_idx) const
		{
			if (house_idx < 0 || house_idx >= MAX_HOUSES) return 0u;
			return _HouseDebounce[house_idx].DebounceTicks;
		}

		uint16_t Base_Member_Count(void) const { return _BaseMemberCount; }
		BaseMemberFootprint const & Get_Base_Member(int idx) const { return _BaseMembers[idx]; }

		/// <summary>
		/// Rebuilds Union-Find military base clusters for one house (zero heap allocations).
		/// Enforces W >= 6, link dist <= 7, lone turret micro-avoid, 450/180 decay & 60-tick debounce.
		/// </summary>
		void Rebuild_House_Bases(
			int house_idx,
			BaseMemberFootprint const * candidates,
			int candidate_count,
			bool clean_packup_hint = false)
		{
			if (house_idx < 0 || house_idx >= MAX_HOUSES) {
				return;
			}
			bool const clean_packup = clean_packup_hint || (_HouseDebounce[house_idx].LastChangeWasPackup != 0u);
			_HouseDebounce[house_idx].Dirty = 0u;
			_HouseDebounce[house_idx].LastChangeWasPackup = 0u;

			// Snapshot existing clusters + members for this house on fixed stack buffers.
			BaseCluster old_clusters[MAX_BASE_CLUSTERS];
			BaseMemberFootprint old_members[MAX_BASE_MEMBERS];
			int old_c_count = 0;
			int old_m_count = 0;

			// Compact out old clusters and members belonging to house_idx, marking their regions dirty.
			BaseCluster kept_clusters[MAX_BASE_CLUSTERS];
			BaseMemberFootprint kept_members[MAX_BASE_MEMBERS];
			int kept_c_count = 0;
			int kept_m_count = 0;

			for (uint16_t ci = 0u; ci < _BaseClusterCount; ++ci) {
				BaseCluster const & c = _BaseClusters[ci];
				if ((c.Flags & (BCF_ACTIVE | BCF_DECAYING)) == 0u) continue;
				if (c.HouseIndex == house_idx) {
					Mark_Cell_Rect_Dirty(c.MinX - 4, c.MinY - 4, c.MaxX + 4, c.MaxY + 4);
					if (old_c_count < MAX_BASE_CLUSTERS) {
						BaseCluster oc = c;
						oc.MemberStart = static_cast<uint16_t>(old_m_count);
						int copied = 0;
						for (uint16_t mi = 0u; mi < c.MemberCount && old_m_count < MAX_BASE_MEMBERS; ++mi) {
							old_members[old_m_count++] = _BaseMembers[c.MemberStart + mi];
							++copied;
						}
						oc.MemberCount = static_cast<uint16_t>(copied);
						old_clusters[old_c_count++] = oc;
					}
				} else if (kept_c_count < MAX_BASE_CLUSTERS) {
					BaseCluster kc = c;
					kc.MemberStart = static_cast<uint16_t>(kept_m_count);
					int copied = 0;
					for (uint16_t mi = 0u; mi < c.MemberCount && kept_m_count < MAX_BASE_MEMBERS; ++mi) {
						kept_members[kept_m_count++] = _BaseMembers[c.MemberStart + mi];
						++copied;
					}
					kc.MemberCount = static_cast<uint16_t>(copied);
					kept_clusters[kept_c_count++] = kc;
				}
			}

			// Remove old turret bubbles for this house and mark dirty.
			int tb_write = 0;
			for (uint16_t ti = 0u; ti < _TurretBubbleCount; ++ti) {
				TurretBubble const & tb = _TurretBubbles[ti];
				if (!tb.Active) continue;
				if (tb.HouseIndex == house_idx) {
					Mark_Cell_Rect_Dirty(tb.CenterX - tb.Radius - 2, tb.CenterY - tb.Radius - 2,
						tb.CenterX + tb.Radius + 2, tb.CenterY + tb.Radius + 2);
				} else {
					_TurretBubbles[tb_write++] = tb;
				}
			}
			for (int ti = tb_write; ti < MAX_TURRET_BUBBLES; ++ti) {
				_TurretBubbles[ti] = TurretBubble{};
			}
			_TurretBubbleCount = static_cast<uint16_t>(tb_write);

			// Filter qualifying candidates (Weight > 0) for Union-Find.
			constexpr int MAX_LOCAL_CANDS = 96;
			BaseMemberFootprint local[MAX_LOCAL_CANDS];
			int n = 0;
			if (candidates != nullptr && candidate_count > 0) {
				for (int i = 0; i < candidate_count && n < MAX_LOCAL_CANDS; ++i) {
					if (candidates[i].Weight > 0u) {
						local[n] = candidates[i];
						local[n].HouseIndex = static_cast<int8_t>(house_idx);
						++n;
					}
				}
			}

			// Union-Find over local[0..n-1] with Chebyshev box link distance <= 7.
			int parent[MAX_LOCAL_CANDS];
			for (int i = 0; i < n; ++i) parent[i] = i;
			auto find_root = [&](int x) {
				while (parent[x] != x) {
					parent[x] = parent[parent[x]];
					x = parent[x];
				}
				return x;
			};
			for (int i = 0; i < n; ++i) {
				for (int j = i + 1; j < n; ++j) {
					int const d = Box_Chebyshev_Dist(
						local[i].MinX, local[i].MinY, local[i].MaxX, local[i].MaxY,
						local[j].MinX, local[j].MinY, local[j].MaxX, local[j].MaxY);
					if (d <= BASE_CLUSTER_LINK_DIST) {
						int const ra = find_root(i);
						int const rb = find_root(j);
						if (ra != rb) {
							if (ra < rb) parent[rb] = ra;
							else parent[ra] = rb;
						}
					}
				}
			}

			// Group components.
			bool visited_root[MAX_LOCAL_CANDS] = {};
			BaseCluster new_house_clusters[MAX_BASE_CLUSTERS];
			int new_hc_count = 0;

			for (int i = 0; i < n; ++i) {
				int const root = find_root(i);
				if (visited_root[root]) continue;
				visited_root[root] = true;

				int total_w = 0;
				int min_x = 32767, min_y = 32767, max_x = -32768, max_y = -32768;
				bool has_cy = false;
				int comp_cnt = 0;
				for (int j = 0; j < n; ++j) {
					if (find_root(j) != root) continue;
					total_w += static_cast<int>(local[j].Weight);
					min_x = std::min<int>(min_x, local[j].MinX);
					min_y = std::min<int>(min_y, local[j].MinY);
					max_x = std::max<int>(max_x, local[j].MaxX);
					max_y = std::max<int>(max_y, local[j].MaxY);
					if ((local[j].Flags & BMF_CONYARD) != 0u) has_cy = true;
					++comp_cnt;
				}

				if (total_w < BASE_QUALIFY_WEIGHT) {
					// Anti-cheese: lone active armed turrets emit only a tiny soft-avoid bubble (never GF_BASE_CORE).
					for (int j = 0; j < n; ++j) {
						if (find_root(j) != root) continue;
						if ((local[j].Flags & BMF_ACTIVE_TURRET) != 0u && _TurretBubbleCount < MAX_TURRET_BUBBLES) {
							TurretBubble & tb = _TurretBubbles[_TurretBubbleCount++];
							tb.CenterX = static_cast<int16_t>((local[j].MinX + local[j].MaxX) / 2);
							tb.CenterY = static_cast<int16_t>((local[j].MinY + local[j].MaxY) / 2);
							tb.HouseIndex = static_cast<int8_t>(house_idx);
							tb.Radius = TURRET_MICRO_AVOID_RADIUS;
							tb.Active = 1u;
							Mark_Cell_Rect_Dirty(tb.CenterX - tb.Radius - 2, tb.CenterY - tb.Radius - 2,
								tb.CenterX + tb.Radius + 2, tb.CenterY + tb.Radius + 2);
						}
					}
					continue;
				}

				if (kept_c_count >= MAX_BASE_CLUSTERS) continue;

				BaseCluster nc{};
				nc.MinX = static_cast<int16_t>(min_x);
				nc.MinY = static_cast<int16_t>(min_y);
				nc.MaxX = static_cast<int16_t>(max_x);
				nc.MaxY = static_cast<int16_t>(max_y);
				nc.HouseIndex = static_cast<int8_t>(house_idx);
				nc.Flags = static_cast<uint8_t>(BCF_ACTIVE | (has_cy ? BCF_HAS_CONYARD : 0u));
				nc.TotalWeight = static_cast<uint16_t>(std::min(total_w, 65535));
				nc.MemberStart = static_cast<uint16_t>(kept_m_count);
				int added = 0;
				for (int j = 0; j < n && kept_m_count < MAX_BASE_MEMBERS; ++j) {
					if (find_root(j) != root) continue;
					kept_members[kept_m_count++] = local[j];
					++added;
				}
				nc.MemberCount = static_cast<uint16_t>(added);
				nc.DecayTicks = 0u;
				kept_clusters[kept_c_count++] = nc;
				if (new_hc_count < MAX_BASE_CLUSTERS) {
					new_house_clusters[new_hc_count++] = nc;
				}
				Mark_Cell_Rect_Dirty(nc.MinX - 4, nc.MinY - 4, nc.MaxX + 4, nc.MaxY + 4);
			}

			// Retain vanished clusters as BCF_DECAYING with 450/180 tick decay hysteresis.
			// Anti-grief: cap concurrent BCF_DECAYING clusters per house (<= 2, and <= 1 clean-packup
			// ghost while DebounceTicks > 0) so rapid MCV bounce cannot flood cluster slots or starve active bases.
			BaseCluster house_decay[MAX_BASE_CLUSTERS];
			int house_decay_cnt = 0;
			for (int oi = 0; oi < old_c_count; ++oi) {
				BaseCluster const & oc = old_clusters[oi];
				bool matched = false;
				for (int ni = 0; ni < new_hc_count; ++ni) {
					int const d = Box_Chebyshev_Dist(
						oc.MinX, oc.MinY, oc.MaxX, oc.MaxY,
						new_house_clusters[ni].MinX, new_house_clusters[ni].MinY,
						new_house_clusters[ni].MaxX, new_house_clusters[ni].MaxY);
					if (d <= BASE_CLUSTER_LINK_DIST) {
						matched = true;
						break;
					}
				}
				if (matched) continue;

				BaseCluster dc = oc;
				if ((oc.Flags & BCF_DECAYING) != 0u) {
					if (dc.DecayTicks == 0u) continue;
				} else {
					dc.Flags = static_cast<uint8_t>(BCF_DECAYING | (clean_packup ? BCF_CLEAN_PACKUP : 0u));
					dc.DecayTicks = static_cast<uint16_t>(clean_packup ? BASE_DECAY_PACKUP_TICKS : BASE_DECAY_DESTROY_TICKS);
				}
				if (house_decay_cnt < MAX_BASE_CLUSTERS) {
					house_decay[house_decay_cnt++] = dc;
				}
			}

			if (_HouseDebounce[house_idx].DebounceTicks > 0u) {
				int packup_keep = -1;
				uint16_t best_ticks = 0u;
				for (int i = 0; i < house_decay_cnt; ++i) {
					if ((house_decay[i].Flags & BCF_CLEAN_PACKUP) != 0u && house_decay[i].DecayTicks >= best_ticks) {
						best_ticks = house_decay[i].DecayTicks;
						packup_keep = i;
					}
				}
				if (packup_keep >= 0) {
					int w = 0;
					for (int i = 0; i < house_decay_cnt; ++i) {
						if ((house_decay[i].Flags & BCF_CLEAN_PACKUP) != 0u && i != packup_keep) {
							continue;
						}
						house_decay[w++] = house_decay[i];
					}
					house_decay_cnt = w;
				}
			}

			if (house_decay_cnt > MAX_DECAYING_CLUSTERS_PER_HOUSE) {
				std::sort(house_decay, house_decay + house_decay_cnt, [](BaseCluster const & a, BaseCluster const & b) {
					if (a.DecayTicks != b.DecayTicks) return a.DecayTicks > b.DecayTicks;
					if (a.TotalWeight != b.TotalWeight) return a.TotalWeight > b.TotalWeight;
					if (a.MinX != b.MinX) return a.MinX < b.MinX;
					return a.MinY < b.MinY;
				});
				house_decay_cnt = MAX_DECAYING_CLUSTERS_PER_HOUSE;
			}

			for (int di = 0; di < house_decay_cnt && kept_c_count < MAX_BASE_CLUSTERS; ++di) {
				BaseCluster dc = house_decay[di];
				uint16_t const src_start = dc.MemberStart;
				uint16_t const src_cnt = dc.MemberCount;
				dc.MemberStart = static_cast<uint16_t>(kept_m_count);
				int copied = 0;
				for (uint16_t mi = 0u; mi < src_cnt && kept_m_count < MAX_BASE_MEMBERS; ++mi) {
					kept_members[kept_m_count++] = old_members[src_start + mi];
					++copied;
				}
				dc.MemberCount = static_cast<uint16_t>(copied);
				kept_clusters[kept_c_count++] = dc;
				Mark_Cell_Rect_Dirty(dc.MinX - 4, dc.MinY - 4, dc.MaxX + 4, dc.MaxY + 4);
			}

			// Commit compacted clusters & members.
			for (int i = 0; i < kept_c_count; ++i) _BaseClusters[i] = kept_clusters[i];
			for (int i = kept_c_count; i < MAX_BASE_CLUSTERS; ++i) _BaseClusters[i] = BaseCluster{};
			_BaseClusterCount = static_cast<uint16_t>(kept_c_count);

			for (int i = 0; i < kept_m_count; ++i) _BaseMembers[i] = kept_members[i];
			for (int i = kept_m_count; i < MAX_BASE_MEMBERS; ++i) _BaseMembers[i] = BaseMemberFootprint{};
			_BaseMemberCount = static_cast<uint16_t>(kept_m_count);

			bool const has_qualified = (new_hc_count > 0);
			if (has_qualified != (_HouseDebounce[house_idx].HadQualifiedBase != 0u) || clean_packup) {
				_HouseDebounce[house_idx].DebounceTicks = static_cast<uint16_t>(BASE_DEBOUNCE_TICKS);
				_HouseDebounce[house_idx].HadQualifiedBase = has_qualified ? 1u : 0u;
			}
			Enforce_Global_Suppression_Floor();
		}

		bool Add_Authored_Fence(AuthoredFence const & fence)
		{
			if (!fence.Active || _AuthoredCount >= MAX_AUTHORED_FENCES) {
				return false;
			}
			_AuthoredFences[_AuthoredCount++] = fence;
			if (fence.Kind == AKIND_KEEP_IN) {
				_HasKeepInAuthored = true;
				_KeepInAgentMask |= fence.AgentMask;
			}
			Mark_Authored_Fence_Dirty(fence);
			return true;
		}

		void Clear_Authored_Fences(void)
		{
			_AuthoredFences = {};
			_AuthoredCount = 0u;
			_HasKeepInAuthored = false;
			_KeepInAgentMask = AGENT_NONE;
			Mark_All_Dirty();
		}

		uint8_t Authored_Fence_Count(void) const { return _AuthoredCount; }
		AuthoredFence const & Get_Authored_Fence(int index) const { return _AuthoredFences[index]; }
		AuthoredFence & Mutable_Authored_Fence(int index) { return _AuthoredFences[index]; }

		uint16_t Add_Dynamic_Fence(
			uint16_t layer_bits,
			int center_x,
			int center_y,
			int half_w,
			int half_h,
			uint16_t duration_ticks,
			uint8_t agent_mask = AGENT_ALL_CIV,
			bool is_rect = false)
		{
			int slot = -1;
			for (int i = 0; i < MAX_DYNAMIC_FENCES; ++i) {
				if (!_DynFences[i].Active) {
					slot = i;
					break;
				}
			}
			if (slot < 0) {
				// Evict shortest remaining non-persistent dynamic fence.
				uint16_t best_rem = 0xFFFFu;
				for (int i = 0; i < MAX_DYNAMIC_FENCES; ++i) {
					if (_DynFences[i].RemainingTicks < best_rem) {
						best_rem = _DynFences[i].RemainingTicks;
						slot = i;
					}
				}
				if (slot < 0) return 0u;
				Mark_Dyn_Fence_Dirty(_DynFences[slot]);
			}

			uint16_t id = _NextDynId++;
			if (_NextDynId == 0u) _NextDynId = 1u;

			DynamicFence & df = _DynFences[slot];
			df.Id = id;
			df.LayerBits = layer_bits;
			df.CenterX = static_cast<int16_t>(center_x);
			df.CenterY = static_cast<int16_t>(center_y);
			df.HalfW = static_cast<int16_t>(std::clamp(half_w, 0, 64));
			df.HalfH = static_cast<int16_t>(std::clamp(half_h, 0, 64));
			df.RemainingTicks = duration_ticks;
			df.Shape = is_rect ? 1u : 0u;
			df.AgentMask = agent_mask;
			df.Active = 1u;
			Mark_Dyn_Fence_Dirty(df);
			return id;
		}

		bool Remove_Dynamic_Fence(uint16_t fence_id)
		{
			if (fence_id == 0u) return false;
			for (int i = 0; i < MAX_DYNAMIC_FENCES; ++i) {
				if (_DynFences[i].Active && _DynFences[i].Id == fence_id) {
					Mark_Dyn_Fence_Dirty(_DynFences[i]);
					_DynFences[i] = DynamicFence{};
					return true;
				}
			}
			return false;
		}

		void Clear_Crossing_Locks(void)
		{
			for (uint8_t i = 0u; i < _CrossingLockCount && i < MAX_CROSSING_LOCKS; ++i) {
				if (_CrossingLocks[i].Active) {
					Mark_Cell_Rect_Dirty(_CrossingLocks[i].MinX - 2, _CrossingLocks[i].MinY - 2,
						_CrossingLocks[i].MaxX + 2, _CrossingLocks[i].MaxY + 2);
				}
			}
			_CrossingLocks = {};
			_CrossingLockCount = 0u;
		}

		void Set_Crossing_Lock(int slot_idx, int min_x, int min_y, int max_x, int max_y, bool locked)
		{
			if (slot_idx < 0 || slot_idx >= MAX_CROSSING_LOCKS) return;
			CrossingLockRect & r = _CrossingLocks[slot_idx];
			bool const was = (r.Active != 0u);
			if (was == locked && (!locked || (r.MinX == min_x && r.MinY == min_y && r.MaxX == max_x && r.MaxY == max_y))) {
				return;
			}
			if (was) {
				Mark_Cell_Rect_Dirty(r.MinX - 2, r.MinY - 2, r.MaxX + 2, r.MaxY + 2);
			}
			r.MinX = static_cast<int16_t>(min_x);
			r.MinY = static_cast<int16_t>(min_y);
			r.MaxX = static_cast<int16_t>(max_x);
			r.MaxY = static_cast<int16_t>(max_y);
			r.Active = locked ? 1u : 0u;
			if (locked) {
				Mark_Cell_Rect_Dirty(r.MinX - 2, r.MinY - 2, r.MaxX + 2, r.MaxY + 2);
				if (slot_idx + 1 > static_cast<int>(_CrossingLockCount)) {
					_CrossingLockCount = static_cast<uint8_t>(slot_idx + 1);
				}
			}
		}

		/// <summary>
		/// Rasterizes up to max_dirty_sectors dirty 8x8 sectors + updates EgressDepth/EgressDir8
		/// WITHOUT advancing any simulation timers (safe for Init(), Post_Load(), and Finalize_Crossings()).
		/// Zero per-tick heap allocations.
		/// </summary>
		int Rasterize_Dirty_Sectors(int max_dirty_sectors = MAX_DIRTY_SECTORS_PER_TICK)
		{
			if (!Is_Sized() || max_dirty_sectors <= 0) {
				return 0;
			}

			int processed = 0;
			int d_min_sx = _SectorW, d_min_sy = _SectorH, d_max_sx = -1, d_max_sy = -1;
			++_RasterGen;
			if ((_RasterGen & 0x7FFFu) == 0u) _RasterGen = 1u;

			for (int sy = 0; sy < _SectorH && processed < max_dirty_sectors; ++sy) {
				for (int sx = 0; sx < _SectorW && processed < max_dirty_sectors; ++sx) {
					GeoSector & sec = _Sectors[static_cast<size_t>(sy) * static_cast<size_t>(_SectorW) + static_cast<size_t>(sx)];
					if (!sec.Is_Dirty()) continue;
					Rasterize_Sector(sx, sy);
					sec.Clear_Dirty(_RasterGen);
					d_min_sx = std::min(d_min_sx, sx);
					d_min_sy = std::min(d_min_sy, sy);
					d_max_sx = std::max(d_max_sx, sx);
					d_max_sy = std::max(d_max_sy, sy);
					++processed;
				}
			}

			if (processed > 0) {
				Recompute_Egress_Window(d_min_sx, d_min_sy, d_max_sx, d_max_sy);
			}
			_LastRasterizedSectors = processed;
			return processed;
		}

		/// <summary>
		/// Rebuilds all derived 2x2/8x8 tiles and egress fields deterministically without ticking timers.
		/// </summary>
		void Rebuild_Derived_Grids(void)
		{
			Enforce_Global_Suppression_Floor();
			Mark_All_Dirty();
			Rasterize_Dirty_Sectors(0x7FFF);
		}

		/// <summary>
		/// Advances timers, enforces suppression cap, and rasterizes up to max_dirty_sectors
		/// dirty 8x8 sectors + updates EgressDepth/EgressDir8. Zero per-tick heap allocations.
		/// </summary>
		int Tick_Update(int max_dirty_sectors = MAX_DIRTY_SECTORS_PER_TICK)
		{
			for (HouseDebounceState & hd : _HouseDebounce) {
				if (hd.DebounceTicks > 0u) {
					--hd.DebounceTicks;
				}
			}

			bool clusters_changed = false;
			for (uint16_t ci = 0u; ci < _BaseClusterCount; ++ci) {
				BaseCluster & c = _BaseClusters[ci];
				if ((c.Flags & BCF_DECAYING) != 0u) {
					if (c.DecayTicks > 1u) {
						--c.DecayTicks;
					} else {
						Mark_Cell_Rect_Dirty(c.MinX - 4, c.MinY - 4, c.MaxX + 4, c.MaxY + 4);
						c.Flags = BCF_NONE;
						c.DecayTicks = 0u;
						clusters_changed = true;
					}
				}
			}
			if (clusters_changed) {
				Compact_Inactive_Clusters();
				Enforce_Global_Suppression_Floor();
			}

			for (DynamicFence & df : _DynFences) {
				if (!df.Active || df.RemainingTicks == 0xFFFFu) continue;
				if (df.RemainingTicks > 1u) {
					--df.RemainingTicks;
				} else {
					Mark_Dyn_Fence_Dirty(df);
					df = DynamicFence{};
				}
			}

			return Rasterize_Dirty_Sectors(max_dirty_sectors);
		}

		GeoQueryResult Query_Cell(int cx, int cy) const
		{
			GeoQueryResult res{};
			if (!In_Bounds(cx, cy)) {
				return res;
			}
			int const lx = cx - _OriginX;
			int const ly = cy - _OriginY;
			res.StaticBits = _StaticCells[static_cast<size_t>(ly) * static_cast<size_t>(_Width) + static_cast<size_t>(lx)];
			int const tx = lx / 2;
			int const ty = ly / 2;
			GeoTile const & t = _Tiles[static_cast<size_t>(ty) * static_cast<size_t>(_TileW) + static_cast<size_t>(tx)];
			res.LayerBits = t.LayerBits;
			res.EgressDepth = t.EgressDepth;
			res.EgressDir8 = t.Egress_Dir8();
			res.WardID = t.Ward_ID();
			return res;
		}

		uint16_t Sector_Any_Bits(int sx, int sy) const
		{
			if (sx < 0 || sy < 0 || sx >= _SectorW || sy >= _SectorH) return GF_NONE;
			return _Sectors[static_cast<size_t>(sy) * static_cast<size_t>(_SectorW) + static_cast<size_t>(sx)].AnyLayerBits;
		}

		uint16_t Base_Cluster_Count(void) const { return _BaseClusterCount; }
		BaseCluster const & Get_Base_Cluster(int idx) const { return _BaseClusters[idx]; }
		int Urban_Tile_Total(void) const { return _UrbanTileTotal; }
		int Suppressed_Urban_Tiles(void) const { return _SuppressedUrbanTiles; }

		/// <summary>
		/// Strict one-way MovePermit egress valve with multi-track Crossing-Clearance Supremacy,
		/// per-agent DynamicFence/AuthoredFence AgentMask enforcement, and depth-15 plateau tie-break.
		/// </summary>
		MovePermit Evaluate_Move(int from_cx, int from_cy, int to_cx, int to_cy, uint8_t agent_mask) const
		{
			if (!In_Bounds(to_cx, to_cy)) {
				return MovePermit::Deny;
			}
			GeoQueryResult from_q = Query_Cell(from_cx, from_cy);
			GeoQueryResult to_q = Query_Cell(to_cx, to_cy);

			// Apply per-agent DynamicFence & AuthoredFence AgentMask filtering (O(1) fast path when sector has none).
			from_q.LayerBits = In_Bounds(from_cx, from_cy) ? Layer_Bits_For_Agent(from_cx, from_cy, from_q, agent_mask) : GF_NONE;
			to_q.LayerBits = Layer_Bits_For_Agent(to_cx, to_cy, to_q, agent_mask);

			// Trains ignore civilian geofences except authored RailHold matching AGENT_TRAIN.
			if ((agent_mask & AGENT_TRAIN) != 0u) {
				if (Has_Authored_Rail_Hold_At(to_cx, to_cy, agent_mask)) {
					return MovePermit::Deny;
				}
				return MovePermit::Allow;
			}

			// 1x1 cell-accurate rail/crossing occupancy (immune to 2x2 GeoTile even/odd parity).
			bool const from_on_rail = In_Bounds(from_cx, from_cy) && Is_Cell_On_Rail_Crossing(from_cx, from_cy);
			bool const to_on_rail = Is_Cell_On_Rail_Crossing(to_cx, to_cy);

			// Multi-track Crossing-Clearance Supremacy:
			//   1) Stepping completely off rail onto a non-rail cell ALWAYS wins (Allow).
			//   2) Stepping from track i -> track i+1 across a 2- or 3-track crossing toward an open
			//      non-rail exit within 1..2 more steps ahead is PERMITTED (EgressOnly, cost 0).
			if (from_on_rail) {
				if (!to_on_rail) {
					return MovePermit::Allow;
				}
				if (Is_Multi_Track_Crossing_Clear_Step(from_cx, from_cy, to_cx, to_cy, to_q.StaticBits)) {
					return MovePermit::EgressOnly;
				}
				if (Cell_In_Active_Crossing_Lock(from_cx, from_cy) || Cell_In_Active_Crossing_Lock(to_cx, to_cy)) {
					// On a locked crossing, never allow stepping sideways/along the tracks away from an exit.
					return MovePermit::Deny;
				}
			} else if (to_on_rail && (Cell_In_Active_Crossing_Lock(to_cx, to_cy) || (to_q.LayerBits & GF_CROSSING_LOCK) != 0u)) {
				// Never allow stepping from off-rail onto an active locked crossing track (even inside same 2x2 tile).
				return MovePermit::Deny;
			}

			bool const to_hard = Is_Hard_Excluded_For(to_q, agent_mask);
			bool const from_hard = In_Bounds(from_cx, from_cy) && Is_Hard_Excluded_For(from_q, agent_mask);

			if (!to_hard) {
				if (Is_Soft_Avoid_For(to_q, agent_mask)) {
					return MovePermit::SoftAvoid;
				}
				return MovePermit::Allow;
			}

			// Target is hard-excluded: never allow entry from outside!
			if (!from_hard) {
				return MovePermit::Deny;
			}

			// Both from and to are hard-excluded: strict monotonic egress only!
			int const from_tx = (from_cx - _OriginX) / 2;
			int const from_ty = (from_cy - _OriginY) / 2;
			int const to_tx = (to_cx - _OriginX) / 2;
			int const to_ty = (to_cy - _OriginY) / 2;

			if (from_tx == to_tx && from_ty == to_ty) {
				if (from_q.EgressDir8 < 8u) {
					int const dx = to_cx - from_cx;
					int const dy = to_cy - from_cy;
					int const dot = dx * UrbanDirectorMath::DIR8_DX[from_q.EgressDir8]
						+ dy * UrbanDirectorMath::DIR8_DY[from_q.EgressDir8];
					if (dot > 0) {
						return MovePermit::EgressOnly;
					}
				}
				return MovePermit::Deny;
			}

			if (to_q.EgressDepth < from_q.EgressDepth) {
				return MovePermit::EgressOnly;
			}
			// Depth-15 clamp plateau tie-break: when both tiles saturate at EgressDepth == 15
			// (inside >30-tile hard-excluded zones), permit strict progress along EgressDir8.
			if (from_q.EgressDepth == 15u && to_q.EgressDepth == 15u && from_q.EgressDir8 < 8u) {
				int const dx = to_cx - from_cx;
				int const dy = to_cy - from_cy;
				int const dot = dx * UrbanDirectorMath::DIR8_DX[from_q.EgressDir8]
					+ dy * UrbanDirectorMath::DIR8_DY[from_q.EgressDir8];
				if (dot > 0) {
					return MovePermit::EgressOnly;
				}
			}
			return MovePermit::Deny;
		}

		/// <summary>
		/// Additional integer road step cost for Road_Leg Dial-bucket Dijkstra.
		/// Guarantees Crossing-Clearance Supremacy (cost 0 to exit tracks regardless of cordons/heat).
		/// </summary>
		int Road_Step_Cost(int from_cx, int from_cy, int to_cx, int to_cy, uint8_t agent_mask, uint16_t combat_heat) const
		{
			if ((agent_mask & AGENT_TRAIN) == 0u
				&& In_Bounds(from_cx, from_cy) && In_Bounds(to_cx, to_cy)
				&& Is_Cell_On_Rail_Crossing(from_cx, from_cy) && !Is_Cell_On_Rail_Crossing(to_cx, to_cy)) {
				return 0;
			}

			MovePermit const permit = Evaluate_Move(from_cx, from_cy, to_cx, to_cy, agent_mask);
			if (permit == MovePermit::Deny) {
				return COST_IMPASSABLE;
			}
			if (permit == MovePermit::EgressOnly) {
				return 0;
			}

			GeoQueryResult const to_q = Query_Cell(to_cx, to_cy);
			uint16_t const to_layers = Layer_Bits_For_Agent(to_cx, to_cy, to_q, agent_mask);
			int cost = 0;
			bool const is_resp = (agent_mask & (AGENT_RESPONDER | AGENT_RIOT)) != 0u;
			bool const is_arterial = (to_q.StaticBits & SGF_ARTERIAL_ROAD) != 0u;

			if ((to_layers & GF_BASE_BUFFER) != 0u) {
				// Rule S2: soft-weighted arterial roads prevent abrupt shroud-edge U-turn tells.
				cost += is_arterial ? 6 : 8;
			}
			if ((to_layers & GF_SOFT_CIV_AVOID) != 0u && !is_resp) {
				cost += 6;
			}
			if ((to_layers & GF_POLICE_CORDON) != 0u && !is_resp) {
				cost += 16;
			}
			if ((to_layers & GF_EMERGENCY_STAGING) != 0u && !is_resp) {
				cost += 10;
			}
			if ((to_layers & GF_TIBERIUM_CONTAM) != 0u && !is_resp) {
				cost += 24;
			}
			if (combat_heat >= 220u && !is_resp) {
				cost += 18;
			}
			return cost;
		}

		/// <summary>
		/// Additional integer pedestrian node cost for SimCrowd UrbanWalkGraph.
		/// Guarantees Crossing-Clearance Supremacy.
		/// </summary>
		int Ped_Node_Cost(int from_cx, int from_cy, int to_cx, int to_cy, uint8_t agent_mask, uint16_t combat_heat) const
		{
			if ((agent_mask & AGENT_TRAIN) == 0u
				&& In_Bounds(from_cx, from_cy) && In_Bounds(to_cx, to_cy)
				&& Is_Cell_On_Rail_Crossing(from_cx, from_cy) && !Is_Cell_On_Rail_Crossing(to_cx, to_cy)) {
				return 0;
			}

			MovePermit const permit = Evaluate_Move(from_cx, from_cy, to_cx, to_cy, agent_mask);
			if (permit == MovePermit::Deny) {
				return COST_IMPASSABLE;
			}
			if (permit == MovePermit::EgressOnly) {
				return 0;
			}

			GeoQueryResult const to_q = Query_Cell(to_cx, to_cy);
			uint16_t const to_layers = Layer_Bits_For_Agent(to_cx, to_cy, to_q, agent_mask);
			int cost = 0;
			bool const is_resp = (agent_mask & (AGENT_RESPONDER | AGENT_RIOT)) != 0u;
			if ((to_layers & GF_BASE_BUFFER) != 0u) {
				cost += 12;
			}
			if ((to_layers & GF_SOFT_CIV_AVOID) != 0u && !is_resp) {
				cost += 10;
			}
			if ((to_layers & GF_POLICE_CORDON) != 0u && !is_resp) {
				cost += 24;
			}
			if ((to_layers & GF_TIBERIUM_CONTAM) != 0u && !is_resp) {
				cost += 40;
			}
			if (combat_heat > 0u && !is_resp) {
				cost += static_cast<int>(combat_heat) / 20;
			}
			return cost;
		}

		/// <summary>
		/// Deterministic SIMCRC hash of serialized simulation primitives ONLY.
		/// Explicitly excludes AuthoredFence::Label[24] and derived raster caches.
		/// </summary>
		uint32_t Compute_CRC(void) const
		{
			uint32_t h = 0x55474631u; // "UGF1"
			h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(_SyncMode));
			h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(_NextDynId));
			h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(_BaseClusterCount));
			h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(_BaseMemberCount));
			h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(_TurretBubbleCount));
			h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(_AuthoredCount));

			for (uint16_t i = 0u; i < _BaseClusterCount; ++i) {
				BaseCluster const & c = _BaseClusters[i];
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(static_cast<uint16_t>(c.MinX)) | (static_cast<uint32_t>(static_cast<uint16_t>(c.MinY)) << 16));
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(static_cast<uint16_t>(c.MaxX)) | (static_cast<uint32_t>(static_cast<uint16_t>(c.MaxY)) << 16));
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(static_cast<uint8_t>(c.HouseIndex)) | (static_cast<uint32_t>(c.Flags) << 8) | (static_cast<uint32_t>(c.TotalWeight) << 16));
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(c.MemberStart) | (static_cast<uint32_t>(c.MemberCount) << 16));
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(c.DecayTicks));
			}
			for (uint16_t i = 0u; i < _BaseMemberCount; ++i) {
				BaseMemberFootprint const & m = _BaseMembers[i];
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(static_cast<uint16_t>(m.MinX)) | (static_cast<uint32_t>(static_cast<uint16_t>(m.MinY)) << 16));
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(static_cast<uint16_t>(m.MaxX)) | (static_cast<uint32_t>(static_cast<uint16_t>(m.MaxY)) << 16));
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(static_cast<uint8_t>(m.HouseIndex))
					| (static_cast<uint32_t>(m.Weight) << 8)
					| (static_cast<uint32_t>(m.CoreRadius) << 16)
					| (static_cast<uint32_t>(m.Flags) << 24));
			}
			for (uint16_t i = 0u; i < _TurretBubbleCount; ++i) {
				TurretBubble const & tb = _TurretBubbles[i];
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(static_cast<uint16_t>(tb.CenterX)) | (static_cast<uint32_t>(static_cast<uint16_t>(tb.CenterY)) << 16));
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(static_cast<uint8_t>(tb.HouseIndex)) | (static_cast<uint32_t>(tb.Radius) << 8) | (static_cast<uint32_t>(tb.Active) << 16));
			}
			for (DynamicFence const & df : _DynFences) {
				if (!df.Active) continue;
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(df.Id) | (static_cast<uint32_t>(df.LayerBits) << 16));
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(static_cast<uint16_t>(df.CenterX)) | (static_cast<uint32_t>(static_cast<uint16_t>(df.CenterY)) << 16));
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(static_cast<uint16_t>(df.HalfW)) | (static_cast<uint32_t>(static_cast<uint16_t>(df.HalfH)) << 16));
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(df.RemainingTicks) | (static_cast<uint32_t>(df.Shape) << 16) | (static_cast<uint32_t>(df.AgentMask) << 24));
			}
			for (uint8_t i = 0u; i < _AuthoredCount; ++i) {
				AuthoredFence const & af = _AuthoredFences[i];
				// NOTE: af.Label[24] is deliberately excluded from SIMCRC!
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(af.Active)
					| (static_cast<uint32_t>(af.Shape) << 8)
					| (static_cast<uint32_t>(af.Kind) << 16)
					| (static_cast<uint32_t>(af.AgentMask) << 24));
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(static_cast<uint16_t>(af.X0)) | (static_cast<uint32_t>(static_cast<uint16_t>(af.Y0)) << 16));
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(static_cast<uint16_t>(af.X1)) | (static_cast<uint32_t>(static_cast<uint16_t>(af.Y1)) << 16));
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(static_cast<uint16_t>(af.WaypointID)));
			}
			for (int i = 0; i < MAX_HOUSES; ++i) {
				HouseDebounceState const & hd = _HouseDebounce[i];
				if (hd.DebounceTicks != 0u || hd.HadQualifiedBase != 0u || hd.Dirty != 0u || hd.LastChangeWasPackup != 0u) {
					h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(i)
						| (static_cast<uint32_t>(hd.DebounceTicks) << 8)
						| (static_cast<uint32_t>(hd.HadQualifiedBase) << 24)
						| (static_cast<uint32_t>(hd.Dirty) << 25)
						| (static_cast<uint32_t>(hd.LastChangeWasPackup) << 26));
				}
			}
			for (uint8_t i = 0u; i < _CrossingLockCount && i < MAX_CROSSING_LOCKS; ++i) {
				CrossingLockRect const & xr = _CrossingLocks[i];
				if (!xr.Active) continue;
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(i) | (1u << 16));
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(static_cast<uint16_t>(xr.MinX)) | (static_cast<uint32_t>(static_cast<uint16_t>(xr.MinY)) << 16));
				h = UrbanDirectorMath::Mix_U32(h, static_cast<uint32_t>(static_cast<uint16_t>(xr.MaxX)) | (static_cast<uint32_t>(static_cast<uint16_t>(xr.MaxY)) << 16));
			}
			return h;
		}

		/// <summary>
		/// Serializes source-of-truth primitives only (~2.5 KB). Derived 1x1/2x2/8x8 grids
		/// are rebuilt deterministically in Post_Load() and never written to disk.
		/// </summary>
		template<typename Stream>
		void Serialize_State(Stream & stream)
		{
			stream.Serialize(_SyncMode);
			stream.Serialize(_NextDynId);
			stream.Serialize(_BaseClusterCount);
			stream.Serialize(_BaseMemberCount);
			stream.Serialize(_TurretBubbleCount);
			stream.Serialize(_AuthoredCount);

			if (stream.Is_Loading()) {
				_BaseClusterCount = std::min<uint16_t>(_BaseClusterCount, static_cast<uint16_t>(MAX_BASE_CLUSTERS));
				_BaseMemberCount = std::min<uint16_t>(_BaseMemberCount, static_cast<uint16_t>(MAX_BASE_MEMBERS));
				_TurretBubbleCount = std::min<uint16_t>(_TurretBubbleCount, static_cast<uint16_t>(MAX_TURRET_BUBBLES));
				_AuthoredCount = std::min<uint8_t>(_AuthoredCount, static_cast<uint8_t>(MAX_AUTHORED_FENCES));
				_BaseClusters = {};
				_BaseMembers = {};
				_TurretBubbles = {};
				_DynFences = {};
				_AuthoredFences = {};
				_CrossingLocks = {};
				_CrossingLockCount = 0u;
				_HasKeepInAuthored = false;
				_KeepInAgentMask = AGENT_NONE;
			}

			for (uint16_t i = 0u; i < _BaseClusterCount; ++i) {
				BaseCluster & c = _BaseClusters[i];
				stream.Serialize(c.MinX);
				stream.Serialize(c.MinY);
				stream.Serialize(c.MaxX);
				stream.Serialize(c.MaxY);
				stream.Serialize(c.HouseIndex);
				stream.Serialize(c.Flags);
				stream.Serialize(c.TotalWeight);
				stream.Serialize(c.MemberStart);
				stream.Serialize(c.MemberCount);
				stream.Serialize(c.DecayTicks);
				if (stream.Is_Loading()) {
					if (c.MemberStart > _BaseMemberCount) {
						c.MemberStart = 0u;
						c.MemberCount = 0u;
					} else if (c.MemberStart + c.MemberCount > _BaseMemberCount) {
						c.MemberCount = static_cast<uint16_t>(_BaseMemberCount - c.MemberStart);
					}
				}
			}

			for (uint16_t i = 0u; i < _BaseMemberCount; ++i) {
				BaseMemberFootprint & m = _BaseMembers[i];
				stream.Serialize(m.MinX);
				stream.Serialize(m.MinY);
				stream.Serialize(m.MaxX);
				stream.Serialize(m.MaxY);
				stream.Serialize(m.HouseIndex);
				stream.Serialize(m.Weight);
				stream.Serialize(m.CoreRadius);
				stream.Serialize(m.Flags);
			}

			for (uint16_t i = 0u; i < _TurretBubbleCount; ++i) {
				TurretBubble & tb = _TurretBubbles[i];
				stream.Serialize(tb.CenterX);
				stream.Serialize(tb.CenterY);
				stream.Serialize(tb.HouseIndex);
				stream.Serialize(tb.Radius);
				stream.Serialize(tb.Active);
			}

			uint8_t dyn_count = 0u;
			if (!stream.Is_Loading()) {
				for (DynamicFence const & df : _DynFences) {
					if (df.Active) ++dyn_count;
				}
			}
			stream.Serialize(dyn_count);
			if (stream.Is_Loading()) {
				dyn_count = std::min<uint8_t>(dyn_count, static_cast<uint8_t>(MAX_DYNAMIC_FENCES));
				for (uint8_t i = 0u; i < dyn_count; ++i) {
					DynamicFence & df = _DynFences[i];
					stream.Serialize(df.Id);
					stream.Serialize(df.LayerBits);
					stream.Serialize(df.CenterX);
					stream.Serialize(df.CenterY);
					stream.Serialize(df.HalfW);
					stream.Serialize(df.HalfH);
					stream.Serialize(df.RemainingTicks);
					stream.Serialize(df.Shape);
					stream.Serialize(df.AgentMask);
					df.Active = 1u;
				}
			} else {
				for (DynamicFence & df : _DynFences) {
					if (!df.Active) continue;
					stream.Serialize(df.Id);
					stream.Serialize(df.LayerBits);
					stream.Serialize(df.CenterX);
					stream.Serialize(df.CenterY);
					stream.Serialize(df.HalfW);
					stream.Serialize(df.HalfH);
					stream.Serialize(df.RemainingTicks);
					stream.Serialize(df.Shape);
					stream.Serialize(df.AgentMask);
				}
			}

			for (uint8_t i = 0u; i < _AuthoredCount; ++i) {
				AuthoredFence & af = _AuthoredFences[i];
				stream.Serialize(af.Active);
				stream.Serialize(af.Shape);
				stream.Serialize(af.Kind);
				stream.Serialize(af.AgentMask);
				stream.Serialize(af.X0);
				stream.Serialize(af.Y0);
				stream.Serialize(af.X1);
				stream.Serialize(af.Y1);
				stream.Serialize(af.WaypointID);
				stream.Serialize(af.Label);
				if (stream.Is_Loading()) {
					af.Label[sizeof(af.Label) - 1] = '\0';
					if (af.Active && af.Kind == AKIND_KEEP_IN) {
						_HasKeepInAuthored = true;
						_KeepInAgentMask |= af.AgentMask;
					}
				}
			}

			for (HouseDebounceState & hd : _HouseDebounce) {
				stream.Serialize(hd.DebounceTicks);
				stream.Serialize(hd.Dirty);
				stream.Serialize(hd.HadQualifiedBase);
				stream.Serialize(hd.LastChangeWasPackup);
			}

			// Persist active GF_CROSSING_LOCK rects (re-synced by cell key in UrbanDirector::Post_Load).
			uint8_t lock_count = 0u;
			if (!stream.Is_Loading()) {
				for (uint8_t i = 0u; i < _CrossingLockCount && i < MAX_CROSSING_LOCKS; ++i) {
					if (_CrossingLocks[i].Active) ++lock_count;
				}
			}
			stream.Serialize(lock_count);
			if (stream.Is_Loading()) {
				lock_count = std::min<uint8_t>(lock_count, static_cast<uint8_t>(MAX_CROSSING_LOCKS));
				for (uint8_t k = 0u; k < lock_count; ++k) {
					uint8_t slot = 0u;
					CrossingLockRect xr{};
					stream.Serialize(slot);
					stream.Serialize(xr.MinX);
					stream.Serialize(xr.MinY);
					stream.Serialize(xr.MaxX);
					stream.Serialize(xr.MaxY);
					xr.Active = 1u;
					if (slot < MAX_CROSSING_LOCKS) {
						_CrossingLocks[slot] = xr;
						if (slot + 1u > _CrossingLockCount) {
							_CrossingLockCount = static_cast<uint8_t>(slot + 1u);
						}
					}
				}
			} else {
				for (uint8_t i = 0u; i < _CrossingLockCount && i < MAX_CROSSING_LOCKS; ++i) {
					if (!_CrossingLocks[i].Active) continue;
					uint8_t slot = i;
					stream.Serialize(slot);
					stream.Serialize(_CrossingLocks[i].MinX);
					stream.Serialize(_CrossingLocks[i].MinY);
					stream.Serialize(_CrossingLocks[i].MaxX);
					stream.Serialize(_CrossingLocks[i].MaxY);
				}
			}
		}

	private:
		struct CellCoord16 {
			int16_t X = 0;
			int16_t Y = 0;
		};

		static bool Cell_Hits_Authored_Fence(int cx, int cy, AuthoredFence const & af)
		{
			if (af.Shape == ASHAPE_RECT) {
				return cx >= af.X0 && cx <= af.X1 && cy >= af.Y0 && cy <= af.Y1;
			}
			return Point_In_Chamfer_Circle(cx, cy, af.X0, af.Y0, af.X1);
		}

		static bool Tile_Hits_Authored_Fence(int tile_cx, int tile_cy, AuthoredFence const & af)
		{
			if (af.Shape == ASHAPE_RECT) {
				return tile_cx + 1 >= af.X0 && tile_cx <= af.X1 && tile_cy + 1 >= af.Y0 && tile_cy <= af.Y1;
			}
			return Point_In_Chamfer_Circle(tile_cx, tile_cy, af.X0, af.Y0, af.X1)
				|| Point_In_Chamfer_Circle(tile_cx + 1, tile_cy, af.X0, af.Y0, af.X1)
				|| Point_In_Chamfer_Circle(tile_cx, tile_cy + 1, af.X0, af.Y0, af.X1)
				|| Point_In_Chamfer_Circle(tile_cx + 1, tile_cy + 1, af.X0, af.Y0, af.X1);
		}

		static bool Tile_Hits_Dynamic_Fence(int tile_cx, int tile_cy, DynamicFence const & df)
		{
			if (df.Shape != 0u) {
				return tile_cx + 1 >= df.CenterX - df.HalfW && tile_cx <= df.CenterX + df.HalfW
					&& tile_cy + 1 >= df.CenterY - df.HalfH && tile_cy <= df.CenterY + df.HalfH;
			}
			int const r = std::max<int>(df.HalfW, df.HalfH);
			return Point_In_Chamfer_Circle(tile_cx, tile_cy, df.CenterX, df.CenterY, r)
				|| Point_In_Chamfer_Circle(tile_cx + 1, tile_cy, df.CenterX, df.CenterY, r)
				|| Point_In_Chamfer_Circle(tile_cx, tile_cy + 1, df.CenterX, df.CenterY, r)
				|| Point_In_Chamfer_Circle(tile_cx + 1, tile_cy + 1, df.CenterX, df.CenterY, r);
		}

		bool Cell_In_Active_Crossing_Lock(int cx, int cy) const
		{
			for (uint8_t xi = 0u; xi < _CrossingLockCount && xi < MAX_CROSSING_LOCKS; ++xi) {
				CrossingLockRect const & xr = _CrossingLocks[xi];
				if (xr.Active && cx >= xr.MinX && cx <= xr.MaxX && cy >= xr.MinY && cy <= xr.MaxY) {
					return true;
				}
			}
			return false;
		}

		bool Is_Cell_On_Rail_Crossing(int cx, int cy) const
		{
			return ((Static_Cell_At(cx, cy) & (SGF_RAIL_ROW | SGF_RAIL_XING_PORTAL)) != 0u)
				|| Cell_In_Active_Crossing_Lock(cx, cy);
		}

		bool Is_Multi_Track_Crossing_Clear_Step(int from_cx, int from_cy, int to_cx, int to_cy, uint8_t to_sbits) const
		{
			if ((to_sbits & SGF_RAIL_XING_PORTAL) == 0u && !Cell_In_Active_Crossing_Lock(to_cx, to_cy)) {
				return false;
			}
			int const dx = to_cx - from_cx;
			int const dy = to_cy - from_cy;
			if ((dx == 0 && dy == 0) || dx < -1 || dx > 1 || dy < -1 || dy > 1) {
				return false;
			}
			// Stepping track i -> track i+1 across a 2- or 3-track grade crossing is permitted
			// whenever continuing along (dx, dy) reaches an open non-rail exit within 1..2 steps.
			for (int k = 1; k <= 2; ++k) {
				int const ex = to_cx + dx * k;
				int const ey = to_cy + dy * k;
				if (!In_Bounds(ex, ey)) {
					return false;
				}
				uint8_t const es = Static_Cell_At(ex, ey);
				if ((es & (SGF_WATERFRONT_CLIFF | SGF_VIADUCT_RAMP_EXCL)) != 0u) {
					return false;
				}
				if (!Is_Cell_On_Rail_Crossing(ex, ey)) {
					return true;
				}
			}
			return false;
		}

		bool Has_Authored_Rail_Hold_At(int cx, int cy, uint8_t agent_mask) const
		{
			if (!In_Bounds(cx, cy) || _AuthoredCount == 0u) {
				return false;
			}
			int const sx = (cx - _OriginX) / 8;
			int const sy = (cy - _OriginY) / 8;
			if (sx < 0 || sy < 0 || sx >= _SectorW || sy >= _SectorH) {
				return false;
			}
			if ((_SectorFenceMeta[static_cast<size_t>(sy) * static_cast<size_t>(_SectorW) + static_cast<size_t>(sx)] & 2u) == 0u) {
				return false;
			}
			for (uint8_t ai = 0u; ai < _AuthoredCount; ++ai) {
				AuthoredFence const & af = _AuthoredFences[ai];
				if (!af.Active || af.Kind != AKIND_RAIL_HOLD || (af.AgentMask & agent_mask) == 0u) {
					continue;
				}
				if (Cell_Hits_Authored_Fence(cx, cy, af)) {
					return true;
				}
			}
			return false;
		}

		uint16_t Layer_Bits_For_Agent(int cx, int cy, GeoQueryResult const & q, uint8_t agent_mask) const
		{
			if (!In_Bounds(cx, cy)) {
				return GF_NONE;
			}
			int const lx = cx - _OriginX;
			int const ly = cy - _OriginY;
			int const sx = lx / 8;
			int const sy = ly / 8;
			size_t const sidx = static_cast<size_t>(sy) * static_cast<size_t>(_SectorW) + static_cast<size_t>(sx);
			if (_SectorFenceMeta[sidx] == 0u) {
				return q.LayerBits;
			}

			int const tx = lx / 2;
			int const ty = ly / 2;
			size_t const tidx = static_cast<size_t>(ty) * static_cast<size_t>(_TileW) + static_cast<size_t>(tx);
			int const tile_cx = _OriginX + tx * 2;
			int const tile_cy = _OriginY + ty * 2;
			uint16_t layer = _TileBaseLayerBits[tidx];

			if ((_SectorFenceMeta[sidx] & 1u) != 0u) {
				for (DynamicFence const & df : _DynFences) {
					if (!df.Active || (df.AgentMask & agent_mask) == 0u) continue;
					if (Tile_Hits_Dynamic_Fence(tile_cx, tile_cy, df)) {
						layer |= df.LayerBits;
					}
				}
			}
			if ((_SectorFenceMeta[sidx] & 2u) != 0u) {
				for (uint8_t ai = 0u; ai < _AuthoredCount; ++ai) {
					AuthoredFence const & af = _AuthoredFences[ai];
					if (!af.Active || (af.AgentMask & agent_mask) == 0u) continue;
					if (Tile_Hits_Authored_Fence(tile_cx, tile_cy, af)) {
						layer |= Authored_Kind_To_Layer_Bits(af.Kind);
					}
				}
			}
			return layer;
		}

		bool Is_Hard_Excluded_For(GeoQueryResult const & q, uint8_t agent_mask) const
		{
			bool const is_resp = (agent_mask & (AGENT_RESPONDER | AGENT_RIOT)) != 0u;
			if ((q.LayerBits & (GF_BASE_CORE | GF_MAP_EXCLUDE | GF_VIADUCT_RAMP_EXCL | GF_WATERFRONT_CLIFF)) != 0u) {
				return true;
			}
			if ((q.LayerBits & GF_HARD_CIV_EXCLUDE) != 0u && !is_resp) {
				return true;
			}
			if ((q.LayerBits & GF_CROSSING_LOCK) != 0u) {
				return true;
			}
			if ((q.LayerBits & GF_TIBERIUM_CONTAM) != 0u && (agent_mask & AGENT_ALL_PED) != 0u) {
				return true;
			}
			if (_HasKeepInAuthored && (agent_mask & _KeepInAgentMask) != 0u && (q.LayerBits & GF_MAP_KEEP_IN) == 0u) {
				return true;
			}
			return false;
		}

		bool Is_Soft_Avoid_For(GeoQueryResult const & q, uint8_t agent_mask) const
		{
			bool const is_resp = (agent_mask & (AGENT_RESPONDER | AGENT_RIOT)) != 0u;
			if ((q.LayerBits & GF_BASE_BUFFER) != 0u) {
				return true;
			}
			if (!is_resp && (q.LayerBits & (GF_SOFT_CIV_AVOID | GF_POLICE_CORDON | GF_EMERGENCY_STAGING | GF_TIBERIUM_CONTAM)) != 0u) {
				return true;
			}
			return false;
		}

		bool Is_Tile_Hard_Excluded(GeoTile const & t) const
		{
			if ((t.LayerBits & (GF_BASE_CORE | GF_HARD_CIV_EXCLUDE | GF_MAP_EXCLUDE | GF_VIADUCT_RAMP_EXCL | GF_WATERFRONT_CLIFF | GF_CROSSING_LOCK | GF_TIBERIUM_CONTAM)) != 0u) {
				return true;
			}
			if (_HasKeepInAuthored && (t.LayerBits & GF_MAP_KEEP_IN) == 0u) {
				return true;
			}
			return false;
		}

		void Mark_Dyn_Fence_Dirty(DynamicFence const & df)
		{
			Mark_Cell_Rect_Dirty(df.CenterX - df.HalfW - 2, df.CenterY - df.HalfH - 2,
				df.CenterX + df.HalfW + 2, df.CenterY + df.HalfH + 2);
		}

		void Mark_Authored_Fence_Dirty(AuthoredFence const & af)
		{
			if (af.Kind == AKIND_KEEP_IN) {
				Mark_All_Dirty();
				return;
			}
			if (af.Shape == ASHAPE_RECT) {
				Mark_Cell_Rect_Dirty(af.X0 - 2, af.Y0 - 2, af.X1 + 2, af.Y1 + 2);
			} else {
				Mark_Cell_Rect_Dirty(af.X0 - af.X1 - 2, af.Y0 - af.X1 - 2, af.X0 + af.X1 + 2, af.Y0 + af.X1 + 2);
			}
		}

		void Compact_Inactive_Clusters(void)
		{
			BaseCluster kept_c[MAX_BASE_CLUSTERS];
			BaseMemberFootprint kept_m[MAX_BASE_MEMBERS];
			int kc = 0;
			int km = 0;
			for (uint16_t ci = 0u; ci < _BaseClusterCount; ++ci) {
				BaseCluster const & c = _BaseClusters[ci];
				if ((c.Flags & (BCF_ACTIVE | BCF_DECAYING)) == 0u) continue;
				if (kc >= MAX_BASE_CLUSTERS) break;
				BaseCluster copy = c;
				copy.MemberStart = static_cast<uint16_t>(km);
				int copied = 0;
				for (uint16_t mi = 0u; mi < c.MemberCount && km < MAX_BASE_MEMBERS; ++mi) {
					kept_m[km++] = _BaseMembers[c.MemberStart + mi];
					++copied;
				}
				copy.MemberCount = static_cast<uint16_t>(copied);
				kept_c[kc++] = copy;
			}
			for (int i = 0; i < kc; ++i) _BaseClusters[i] = kept_c[i];
			for (int i = kc; i < MAX_BASE_CLUSTERS; ++i) _BaseClusters[i] = BaseCluster{};
			_BaseClusterCount = static_cast<uint16_t>(kc);
			for (int i = 0; i < km; ++i) _BaseMembers[i] = kept_m[i];
			for (int i = km; i < MAX_BASE_MEMBERS; ++i) _BaseMembers[i] = BaseMemberFootprint{};
			_BaseMemberCount = static_cast<uint16_t>(km);
		}

		int Estimate_Cluster_Urban_Tiles(BaseCluster const & c) const
		{
			if (!Is_Sized()) return 0;
			int const max_r = (_SyncMode == UrbanDirectorMath::BaseFenceSyncMode::StrictFog)
				? 1
				: BASE_CORE_RADIUS_MAX;
			int const tx0 = std::clamp((c.MinX - max_r - _OriginX) / 2, 0, _TileW - 1);
			int const ty0 = std::clamp((c.MinY - max_r - _OriginY) / 2, 0, _TileH - 1);
			int const tx1 = std::clamp((c.MaxX + max_r - _OriginX) / 2, 0, _TileW - 1);
			int const ty1 = std::clamp((c.MaxY + max_r - _OriginY) / 2, 0, _TileH - 1);
			int tiles = 0;
			for (int ty = ty0; ty <= ty1; ++ty) {
				int const cy = _OriginY + ty * 2;
				for (int tx = tx0; tx <= tx1; ++tx) {
					int const cx = _OriginX + tx * 2;
					if ((Static_Cell_At(cx, cy) & SGF_URBAN_KEEP_IN) == 0u
						&& (Static_Cell_At(cx + 1, cy) & SGF_URBAN_KEEP_IN) == 0u
						&& (Static_Cell_At(cx, cy + 1) & SGF_URBAN_KEEP_IN) == 0u
						&& (Static_Cell_At(cx + 1, cy + 1) & SGF_URBAN_KEEP_IN) == 0u) {
						continue;
					}
					for (uint16_t mi = 0u; mi < c.MemberCount; ++mi) {
						BaseMemberFootprint const & m = _BaseMembers[c.MemberStart + mi];
						int const r = std::min<int>(m.CoreRadius, max_r);
						if (Tile_In_Chamfer_Box(cx, cy, m.MinX, m.MinY, m.MaxX, m.MaxY, r)) {
							++tiles;
							break;
						}
					}
				}
			}
			return tiles;
		}

		void Enforce_Global_Suppression_Floor(void)
		{
			if (_UrbanTileTotal <= 0 || _BaseClusterCount == 0u) {
				_SuppressedUrbanTiles = 0;
				return;
			}
			int const max_allowed = (_UrbanTileTotal * MAX_SUPPRESSION_PERCENT) / 100;
			int order[MAX_BASE_CLUSTERS];
			int costs[MAX_BASE_CLUSTERS];
			int n = static_cast<int>(_BaseClusterCount);
			for (int i = 0; i < n; ++i) {
				order[i] = i;
				costs[i] = Estimate_Cluster_Urban_Tiles(_BaseClusters[i]);
			}
			// Prioritize BCF_ACTIVE strictly ahead of BCF_DECAYING, then ConYard and heavier clusters.
			std::sort(order, order + n, [&](int a, int b) {
				BaseCluster const & ca = _BaseClusters[a];
				BaseCluster const & cb = _BaseClusters[b];
				bool const a_act = (ca.Flags & BCF_ACTIVE) != 0u;
				bool const b_act = (cb.Flags & BCF_ACTIVE) != 0u;
				if (a_act != b_act) return a_act > b_act;
				bool const acy = (ca.Flags & BCF_HAS_CONYARD) != 0u;
				bool const bcy = (cb.Flags & BCF_HAS_CONYARD) != 0u;
				if (acy != bcy) return acy > bcy;
				if (ca.TotalWeight != cb.TotalWeight) return ca.TotalWeight > cb.TotalWeight;
				if (ca.HouseIndex != cb.HouseIndex) return ca.HouseIndex < cb.HouseIndex;
				return a < b;
			});

			int used = 0;
			for (int k = 0; k < n; ++k) {
				int const idx = order[k];
				BaseCluster & c = _BaseClusters[idx];
				bool const was_sup = (c.Flags & BCF_SUPPRESSED) != 0u;
				bool now_sup = false;
				if (costs[idx] > 0 && used + costs[idx] > max_allowed) {
					now_sup = true;
				} else {
					used += costs[idx];
				}
				if (now_sup != was_sup) {
					if (now_sup) c.Flags |= BCF_SUPPRESSED;
					else c.Flags &= static_cast<uint8_t>(~BCF_SUPPRESSED);
					Mark_Cell_Rect_Dirty(c.MinX - 4, c.MinY - 4, c.MaxX + 4, c.MaxY + 4);
				}
			}
			_SuppressedUrbanTiles = used;
		}

		void Rasterize_Sector(int sx, int sy)
		{
			// Each 8x8 sector covers 4x4 GeoTiles [tx0..tx1, ty0..ty1].
			// Use a local 8x8 tile scratch pad (with 2-tile halo on each side) for organic
			// chamfered footprint rasterization + 1-tile morphological closing + R_buf dilation.
			int const tx0 = sx * 4;
			int const ty0 = sy * 4;
			int const tx1 = std::min(_TileW - 1, tx0 + 3);
			int const ty1 = std::min(_TileH - 1, ty0 + 3);

			constexpr int HALO = 2;
			constexpr int PATCH_W = 4 + HALO * 2; // 8x8 tiles
			uint8_t core_raw[PATCH_W * PATCH_W] = {};
			uint8_t core_closed[PATCH_W * PATCH_W] = {};
			uint8_t buf_mask[PATCH_W * PATCH_W] = {};

			int const p_tx0 = tx0 - HALO;
			int const p_ty0 = ty0 - HALO;
			int const patch_cell_x0 = _OriginX + p_tx0 * 2;
			int const patch_cell_y0 = _OriginY + p_ty0 * 2;
			int const patch_cell_x1 = patch_cell_x0 + PATCH_W * 2 - 1;
			int const patch_cell_y1 = patch_cell_y0 + PATCH_W * 2 - 1;

			// 1. Stamp chamfered member footprints for every overlapping non-suppressed BaseCluster.
			for (uint16_t ci = 0u; ci < _BaseClusterCount; ++ci) {
				BaseCluster const & c = _BaseClusters[ci];
				if ((c.Flags & (BCF_ACTIVE | BCF_DECAYING)) == 0u || (c.Flags & BCF_SUPPRESSED) != 0u) {
					continue;
				}
				if (c.MaxX + BASE_CORE_RADIUS_MAX + BASE_BUFFER_RADIUS_MAX < patch_cell_x0
					|| c.MinX - BASE_CORE_RADIUS_MAX - BASE_BUFFER_RADIUS_MAX > patch_cell_x1
					|| c.MaxY + BASE_CORE_RADIUS_MAX + BASE_BUFFER_RADIUS_MAX < patch_cell_y0
					|| c.MinY - BASE_CORE_RADIUS_MAX - BASE_BUFFER_RADIUS_MAX > patch_cell_y1) {
					continue;
				}
				for (uint16_t mi = 0u; mi < c.MemberCount; ++mi) {
					BaseMemberFootprint const & m = _BaseMembers[c.MemberStart + mi];
					int const r = (_SyncMode == UrbanDirectorMath::BaseFenceSyncMode::StrictFog)
						? std::min<int>(m.CoreRadius, 1)
						: std::min<int>(m.CoreRadius, BASE_CORE_RADIUS_MAX);
					for (int py = 0; py < PATCH_W; ++py) {
						int const tile_cy = _OriginY + (p_ty0 + py) * 2;
						for (int px = 0; px < PATCH_W; ++px) {
							int const tile_cx = _OriginX + (p_tx0 + px) * 2;
							if (Tile_In_Chamfer_Box(tile_cx, tile_cy, m.MinX, m.MinY, m.MaxX, m.MaxY, r)) {
								core_raw[py * PATCH_W + px] = 1u;
							}
						}
					}
				}
			}

			// 2. 1-tile morphological closing: bridges 1-tile interior gaps between close buildings
			//    without ever filling the open concave bay of an L-shaped base (ZERO AABB bleed!).
			std::memcpy(core_closed, core_raw, sizeof(core_raw));
			for (int py = 1; py < PATCH_W - 1; ++py) {
				for (int px = 1; px < PATCH_W - 1; ++px) {
					if (core_raw[py * PATCH_W + px] != 0u) continue;
					uint8_t const n = core_raw[(py - 1) * PATCH_W + px];
					uint8_t const s = core_raw[(py + 1) * PATCH_W + px];
					uint8_t const w = core_raw[py * PATCH_W + (px - 1)];
					uint8_t const e = core_raw[py * PATCH_W + (px + 1)];
					if ((n && s) || (w && e) || ((n + s + w + e) >= 3)) {
						core_closed[py * PATCH_W + px] = 1u;
					}
				}
			}

			// 3. Buffer dilation (1 tile = 2 cells around core_closed, total core(2)+buf(2) <= 4 < Sight;
			//    suppressed in StrictFog tournament mode).
			if (_SyncMode == UrbanDirectorMath::BaseFenceSyncMode::Tight) {
				for (int py = 1; py < PATCH_W - 1; ++py) {
					for (int px = 1; px < PATCH_W - 1; ++px) {
						if (core_closed[py * PATCH_W + px] != 0u) continue;
						bool adj = false;
						for (int dy = -1; dy <= 1 && !adj; ++dy) {
							for (int dx = -1; dx <= 1; ++dx) {
								if (core_closed[(py + dy) * PATCH_W + (px + dx)] != 0u) {
									adj = true;
									break;
								}
							}
						}
						if (adj) {
							buf_mask[py * PATCH_W + px] = 1u;
						}
					}
				}
			}

			// 4. Write combined 16-bit LayerBits for every GeoTile inside this 8x8 sector,
			//    stamp SGF_HAS_AUTHORED on authored-fence cells, and record per-sector masked-fence metadata.
			uint16_t sec_any = GF_NONE;
			uint8_t sec_meta = 0u;
			for (int ty = ty0; ty <= ty1; ++ty) {
				int const py = ty - p_ty0;
				int const ly0 = ty * 2;
				int const ly1 = std::min(_Height - 1, ly0 + 1);
				for (int tx = tx0; tx <= tx1; ++tx) {
					int const px = tx - p_tx0;
					int const lx0 = tx * 2;
					int const lx1 = std::min(_Width - 1, lx0 + 1);

					uint8_t sbits = SGF_NONE;
					for (int ly = ly0; ly <= ly1; ++ly) {
						for (int lx = lx0; lx <= lx1; ++lx) {
							uint8_t & scell = _StaticCells[static_cast<size_t>(ly) * static_cast<size_t>(_Width) + static_cast<size_t>(lx)];
							scell &= static_cast<uint8_t>(~SGF_HAS_AUTHORED);
							sbits |= scell;
						}
					}

					uint16_t base_layer = GF_NONE;
					if ((sbits & SGF_RAIL_ROW) != 0u) base_layer |= GF_RAIL_ROW;
					if ((sbits & SGF_VIADUCT_RAMP_EXCL) != 0u) base_layer |= GF_VIADUCT_RAMP_EXCL;
					if ((sbits & SGF_WATERFRONT_CLIFF) != 0u) base_layer |= GF_WATERFRONT_CLIFF;
					if ((sbits & SGF_URBAN_KEEP_IN) != 0u) base_layer |= GF_URBAN_KEEP_IN;
					if ((sbits & SGF_TIB_CONTAM) != 0u) base_layer |= GF_TIBERIUM_CONTAM;

					if (core_closed[py * PATCH_W + px] != 0u) {
						base_layer |= GF_BASE_CORE | GF_NO_SPAWN;
					} else if (buf_mask[py * PATCH_W + px] != 0u) {
						base_layer |= GF_BASE_BUFFER | GF_NO_SPAWN;
					}

					int const cx = _OriginX + lx0;
					int const cy = _OriginY + ly0;

					// Lone active armed turrets: tiny R=2 soft-avoid bubble (never GF_BASE_CORE).
					for (uint16_t ti = 0u; ti < _TurretBubbleCount; ++ti) {
						TurretBubble const & tb = _TurretBubbles[ti];
						if (!tb.Active) continue;
						if (Point_In_Chamfer_Circle(cx, cy, tb.CenterX, tb.CenterY, tb.Radius)) {
							base_layer |= GF_SOFT_CIV_AVOID;
							break;
						}
					}

					// Active rail grade-crossing locks (apply to all non-train agents via base_layer).
					for (uint8_t xi = 0u; xi < _CrossingLockCount; ++xi) {
						CrossingLockRect const & xr = _CrossingLocks[xi];
						if (!xr.Active) continue;
						if (cx + 1 >= xr.MinX && cx <= xr.MaxX && cy + 1 >= xr.MinY && cy <= xr.MaxY) {
							base_layer |= GF_CROSSING_LOCK;
							break;
						}
					}

					size_t const tidx = static_cast<size_t>(ty) * static_cast<size_t>(_TileW) + static_cast<size_t>(tx);
					_TileBaseLayerBits[tidx] = base_layer;
					uint16_t layer = base_layer;

					// Dynamic fences (police cordons, emergency staging, etc.; AgentMask enforced in Evaluate_Move).
					for (DynamicFence const & df : _DynFences) {
						if (!df.Active || df.AgentMask == AGENT_NONE) continue;
						if (Tile_Hits_Dynamic_Fence(cx, cy, df)) {
							layer |= df.LayerBits;
							sec_meta |= 1u;
						}
					}

					// Authored [UrbanGeofences] map-INI fences (stamp SGF_HAS_AUTHORED & enforce AgentMask).
					for (uint8_t ai = 0u; ai < _AuthoredCount; ++ai) {
						AuthoredFence const & af = _AuthoredFences[ai];
						if (!af.Active || af.AgentMask == AGENT_NONE) continue;
						if (!Tile_Hits_Authored_Fence(cx, cy, af)) continue;

						layer |= Authored_Kind_To_Layer_Bits(af.Kind);
						sec_meta |= 2u;

						// Stamp SGF_HAS_AUTHORED per 1x1 cell covered by this authored fence.
						// On SGF_RAIL_ROW cells, only AKIND_RAIL_HOLD with AGENT_TRAIN stamps SGF_HAS_AUTHORED
						// so non-RailHold fences (KeepIn/NoSpawn) over crossings never falsely trip RailTraffic::Has_Authored_Rail_Hold().
						bool const rail_hold_train = (af.Kind == AKIND_RAIL_HOLD) && ((af.AgentMask & AGENT_TRAIN) != 0u);
						for (int ly = ly0; ly <= ly1; ++ly) {
							int const cell_y = _OriginY + ly;
							for (int lx = lx0; lx <= lx1; ++lx) {
								int const cell_x = _OriginX + lx;
								if (!Cell_Hits_Authored_Fence(cell_x, cell_y, af)) continue;
								uint8_t & scell = _StaticCells[static_cast<size_t>(ly) * static_cast<size_t>(_Width) + static_cast<size_t>(lx)];
								if (rail_hold_train || ((scell & SGF_RAIL_ROW) == 0u && af.Kind != AKIND_RAIL_HOLD)) {
									scell |= SGF_HAS_AUTHORED;
								}
							}
						}
					}

					GeoTile & tile = _Tiles[tidx];
					tile.LayerBits = layer;
					sec_any |= layer;
				}
			}

			size_t const sidx = static_cast<size_t>(sy) * static_cast<size_t>(_SectorW) + static_cast<size_t>(sx);
			_Sectors[sidx].AnyLayerBits = sec_any;
			_SectorFenceMeta[sidx] = sec_meta;
		}

		void Recompute_Egress_Window(int min_sx, int min_sy, int max_sx, int max_sy)
		{
			if (_TileW <= 0 || _TileH <= 0) return;
			constexpr int TILE_HALO = 16;
			int const wx0 = std::max(0, min_sx * 4 - TILE_HALO);
			int const wy0 = std::max(0, min_sy * 4 - TILE_HALO);
			int const wx1 = std::min(_TileW - 1, max_sx * 4 + 3 + TILE_HALO);
			int const wy1 = std::min(_TileH - 1, max_sy * 4 + 3 + TILE_HALO);

			int q_head = 0;
			int q_tail = 0;
			int const q_cap = static_cast<int>(_BfsQueue.size());

			for (int ty = wy0; ty <= wy1; ++ty) {
				for (int tx = wx0; tx <= wx1; ++tx) {
					size_t const idx = static_cast<size_t>(ty) * static_cast<size_t>(_TileW) + static_cast<size_t>(tx);
					GeoTile & tile = _Tiles[idx];
					if (!Is_Tile_Hard_Excluded(tile)) {
						_BfsDist[idx] = 0u;
						tile.EgressDepth = 0u;
						tile.Set_Egress_Dir8(EGRESS_DIR_NONE);
						if (q_tail < q_cap) {
							_BfsQueue[q_tail++] = static_cast<int32_t>(idx);
						}
					} else {
						bool const on_window_border = (tx == wx0 && wx0 > 0) || (tx == wx1 && wx1 < _TileW - 1)
							|| (ty == wy0 && wy0 > 0) || (ty == wy1 && wy1 < _TileH - 1);
						if (on_window_border && tile.EgressDepth < 15u) {
							_BfsDist[idx] = tile.EgressDepth;
							if (q_tail < q_cap) {
								_BfsQueue[q_tail++] = static_cast<int32_t>(idx);
							}
						} else {
							_BfsDist[idx] = 0xFFu;
						}
					}
				}
			}

			// Multi-source 4-neighbor (cardinal) BFS over pre-allocated _BfsQueue (zero heap allocs).
			// 4-neighbor Manhattan distance guarantees every hard-excluded tile has a strictly decreasing
			// cardinal neighbor (prevents 4-neighbor road car corner dead-ends), while untruncated distances
			// up to 254 ensure valid EgressDir8 even on depth-15 clamp plateaus inside huge excluded zones.
			static constexpr int CARDINAL_DIRS[4] = { 0, 2, 4, 6 };
			while (q_head < q_tail) {
				int32_t const cur = _BfsQueue[q_head++];
				int const cx = cur % _TileW;
				int const cy = cur / _TileW;
				uint8_t const cd = _BfsDist[static_cast<size_t>(cur)];
				if (cd >= 254u) continue;
				uint8_t const nd = static_cast<uint8_t>(cd + 1u);

				for (int k = 0; k < 4; ++k) {
					int const d = CARDINAL_DIRS[k];
					int const nx = cx + UrbanDirectorMath::DIR8_DX[d];
					int const ny = cy + UrbanDirectorMath::DIR8_DY[d];
					if (nx < wx0 || nx > wx1 || ny < wy0 || ny > wy1) continue;
					size_t const nidx = static_cast<size_t>(ny) * static_cast<size_t>(_TileW) + static_cast<size_t>(nx);
					if (_BfsDist[nidx] > nd) {
						_BfsDist[nidx] = nd;
						if (q_tail < q_cap) {
							_BfsQueue[q_tail++] = static_cast<int32_t>(nidx);
						}
					}
				}
			}

			// Commit clamped EgressDepth (0..15) and strictly-decreasing O(1) EgressDir8.
			// Scan cardinals first so diagonals only win when strictly closer (raw_d - 2).
			static constexpr int DIR_SCAN_ORDER[8] = { 0, 2, 4, 6, 1, 3, 5, 7 };
			for (int ty = wy0; ty <= wy1; ++ty) {
				for (int tx = wx0; tx <= wx1; ++tx) {
					size_t const idx = static_cast<size_t>(ty) * static_cast<size_t>(_TileW) + static_cast<size_t>(tx);
					GeoTile & tile = _Tiles[idx];
					if (!Is_Tile_Hard_Excluded(tile)) {
						tile.EgressDepth = 0u;
						tile.Set_Egress_Dir8(EGRESS_DIR_NONE);
						continue;
					}
					uint8_t const raw_d = _BfsDist[idx];
					tile.EgressDepth = (raw_d == 0xFFu) ? 15u : std::min<uint8_t>(raw_d, 15u);

					uint8_t best_d = raw_d;
					uint8_t best_dir = EGRESS_DIR_NONE;
					for (int k = 0; k < 8; ++k) {
						int const d = DIR_SCAN_ORDER[k];
						int const nx = tx + UrbanDirectorMath::DIR8_DX[d];
						int const ny = ty + UrbanDirectorMath::DIR8_DY[d];
						if (nx < 0 || nx >= _TileW || ny < 0 || ny >= _TileH) continue;
						size_t const nidx = static_cast<size_t>(ny) * static_cast<size_t>(_TileW) + static_cast<size_t>(nx);
						uint8_t const nd = (nx >= wx0 && nx <= wx1 && ny >= wy0 && ny <= wy1)
							? _BfsDist[nidx]
							: _Tiles[nidx].EgressDepth;
						if (nd < best_d) {
							best_d = nd;
							best_dir = static_cast<uint8_t>(d);
						}
					}
					tile.Set_Egress_Dir8(best_dir);
				}
			}
		}

		// MapRect bounds.
		int _OriginX = 0;
		int _OriginY = 0;
		int _Width = 0;
		int _Height = 0;
		int _TileW = 0;
		int _TileH = 0;
		int _SectorW = 0;
		int _SectorH = 0;

		// Derived grids (allocated once in Resize(), never per tick, never serialized).
		std::vector<uint8_t> _StaticCells;
		std::vector<GeoTile> _Tiles;
		std::vector<uint16_t> _TileBaseLayerBits;
		std::vector<GeoSector> _Sectors;
		std::vector<uint8_t> _SectorFenceMeta;
		std::vector<int32_t> _BfsQueue;
		std::vector<uint8_t> _BfsDist;

		// Serialized primitives (fixed-capacity POD, zero heap churn).
		UrbanDirectorMath::BaseFenceSyncMode _SyncMode = UrbanDirectorMath::BaseFenceSyncMode::Tight;
		uint16_t _NextDynId = 1u;
		uint16_t _BaseClusterCount = 0u;
		uint16_t _BaseMemberCount = 0u;
		uint16_t _TurretBubbleCount = 0u;
		uint8_t _AuthoredCount = 0u;
		uint8_t _CrossingLockCount = 0u;
		uint16_t _RasterGen = 1u;
		bool _HasKeepInAuthored = false;
		uint8_t _KeepInAgentMask = AGENT_NONE;
		int _UrbanTileTotal = 0;
		int _SuppressedUrbanTiles = 0;

		// Presentation/diagnostic counters (never serialized, excluded from SIMCRC).
		int _LastRasterizedSectors = 0;
		uint32_t _TibDirtyOverflows = 0u;

		std::array<BaseCluster, MAX_BASE_CLUSTERS> _BaseClusters{};
		std::array<BaseMemberFootprint, MAX_BASE_MEMBERS> _BaseMembers{};
		std::array<TurretBubble, MAX_TURRET_BUBBLES> _TurretBubbles{};
		std::array<HouseDebounceState, MAX_HOUSES> _HouseDebounce{};
		std::array<DynamicFence, MAX_DYNAMIC_FENCES> _DynFences{};
		std::array<AuthoredFence, MAX_AUTHORED_FENCES> _AuthoredFences{};
		std::array<CrossingLockRect, MAX_CROSSING_LOCKS> _CrossingLocks{};

		// Incremental Tiberium dirty ring (fixed capacity, zero heap churn).
		std::array<CellCoord16, TIB_DIRTY_RING_CAP> _TibDirtyRing{};
		uint8_t _TibDirtyCount = 0u;
		bool _TibFullRescanNeeded = false;
	};

} // namespace UrbanGeofence
