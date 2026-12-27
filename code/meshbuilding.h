/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "meshpose.h"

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

inline constexpr int MAX_NODES = 16;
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

// Night window glow weight (0 day .. 1 night/storm). Abandoned and unpowered buildings stay dark.
inline float Night_Window_Weight(float night, float storm, bool is_abandoned, bool is_powered)
{
	if (is_abandoned || !is_powered) {
		return 0.0f;
	}
	float const n = std::isfinite(night) ? std::clamp(night, 0.0f, 1.0f) : 0.0f;
	float const st = std::isfinite(storm) ? std::clamp(storm, 0.0f, 1.0f) : 0.0f;
	return std::clamp(std::max(n, st * 0.65f), 0.0f, 1.0f);
}

// Emissive fixture scale: ABAN* buildings shut off fixtures at night.
inline float Fixture_Scale(std::string_view id, float night, bool is_powered)
{
	if (!is_powered) {
		return 0.0f;
	}
	if (Starts_With_Case_Insensitive(id, "ABAN") && night > 0.25f) {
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
	static constexpr char const * PRESERVE[] = {
		"CTDAM", "CTVEGA", "CTBHUT", "CTHOSP", "CTARMR", "CTARAY", "NTPYRA"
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

// Base structure stem with faction/revision variant suffixes (_CN*, _GD*, _V<digits>) stripped.
inline std::string Base_Building_Id(std::string_view raw)
{
	std::string s = Canonical_Stem(raw);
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

struct BuildingManifestEntry
{
	std::string Id;
	float OffsetX = 0.0f;
	float OffsetY = 0.0f;
	std::string Body[HEALTH_STAGES];			// 100, 75, 50, 25
	std::string Winter[HEALTH_STAGES];
	std::string Night[HEALTH_STAGES];
	std::string NightWinter[HEALTH_STAGES];
	int GuardSlots = 0;
	std::string Guard[2][3][2];					// [0=T, 1=A][0=100, 1=75, 2=50][0=GDI, 1=Nod]
	std::string Rubble;
	bool HidesBib = false;

	std::string const & Pick_Body(int stage_idx, bool winter, bool & out_used_winter) const
	{
		static std::string const EMPTY;
		int const s0 = std::clamp(stage_idx, 0, HEALTH_STAGES - 1);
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
		} else if (key == "GuardSlots") {
			cur->GuardSlots = std::max(0, int(Detail::Parse_Float(val)));
		} else if (key == "Rubble") {
			cur->Rubble = std::string(val);
		} else if (key == "HidesBib") {
			cur->HidesBib = Detail::Parse_Bool(val);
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

struct BuildingPoseInput
{
	float TimeSec = 0.0f;
	float SpinTimeSec = -1.0f;		// When >= 0, drives powered mechanisms smoothly regardless of Powered flag.
	float DoorOpen = 0.0f;			// 0 closed .. 1 open (GAWEAP / NAWEAP)
	float RepairPhase = 0.0f;		// 0..1 active repair cycle (GADEPT)
	float LiftOpen = 0.0f;			// 0 sealed .. 1 hover (GAFIRE)
	float TurretYawRad = 0.0f;		// NAPULS turret yaw
	float BarrelPitchRad = 0.0f;	// NAPULS barrel elevation (rad)
	float Recoil = 0.0f;			// 0..1 recoil kick
	float YawRad = 0.0f;			// Root Z rotation (reserved for weap-rotate-proto)
	bool Powered = true;
	bool Active = false;
	bool IsNod = false;
};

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

	void Step(float dt_s, bool powered, bool repairing, float target_door, float target_lift,
		float target_yaw, float target_pitch, bool recoil_trigger)
	{
		float const dt = std::isfinite(dt_s) ? std::clamp(dt_s, 0.0f, 0.15f) : 0.0f;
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

		VfxTime = std::fmod(VfxTime + dt, 3600.0f);

		// Spin coast-up/down and monotonic phase integration.
		float const spin_tgt = powered ? 1.0f : 0.0f;
		float const spin_step = 1.6f * dt;
		if (SpinRate < spin_tgt) {
			SpinRate = std::min(spin_tgt, SpinRate + spin_step);
		} else {
			SpinRate = std::max(spin_tgt, SpinRate - spin_step);
		}
		SpinPhase = std::fmod(SpinPhase + dt * SpinRate, 3600.0f);

		// Bay door exponential ease, GAFIRE linear lift.
		DoorOpen += (td - DoorOpen) * (1.0f - std::exp(-dt / 0.10f));
		DoorOpen = std::clamp(DoorOpen, 0.0f, 1.0f);

		float const lift_step = 1.25f * dt;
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
				RepairPhase += dt / 2.4f;
			} else {
				RepairPhase += dt / 3.0f;
				while (RepairPhase > 0.65f) {
					RepairPhase -= 0.30f;
				}
			}
			if (RepairPhase >= 0.35f && RepairPhase <= 0.65f) {
				RepairWork = std::min(1.0f, RepairWork + 3.0f * dt);
			} else {
				RepairWork = std::max(0.0f, RepairWork - 4.5f * dt);
			}
		} else {
			if (RepairPhase > 0.0f) {
				if (RepairPhase <= 0.5f) {
					RepairPhase = std::max(0.0f, RepairPhase - dt / 2.2f);
				} else {
					RepairPhase += dt / 2.2f;
					if (RepairPhase >= 1.0f) {
						RepairPhase = 0.0f;
					}
				}
			}
			RepairWork = std::max(0.0f, RepairWork - 4.5f * dt);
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

// Converts projected node offsets back to isotropic world leptons (256 * sqrt(2) / 60 = 6.0339779 leptons/unit).
inline void Node_To_World_Leptons(float base_x, float base_y, float base_z,
	float offset_x, float offset_y, float gpx_rel, float gpy_rel, float mz,
	float & wx, float & wy, float & wz)
{
	float const gpx = offset_x + gpx_rel;
	float const gpy = offset_y + gpy_rel;
	wx = base_x + (0.5f * gpx + gpy) * 8.5333333f;
	wy = base_y + (gpy - 0.5f * gpx) * 8.5333333f;
	wz = base_z + mz * 6.0339779f;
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

inline void Evaluate_Building_Nodes(std::string_view id_raw, int node_count, int const * parents,
	float const (*pivots)[3], char const * const * names, BuildingPoseInput const & in, GpuMeshPose::Mat34 * out_world)
{
	int const count = std::clamp(node_count, 0, MAX_NODES);
	if (count == 0) {
		return;
	}
	std::string const id = Base_Building_Id(id_raw);
	float const t = std::isfinite(in.TimeSec) ? in.TimeSec : 0.0f;
	bool const smooth_spin = (in.SpinTimeSec >= 0.0f) && std::isfinite(in.SpinTimeSec);
	float const st = smooth_spin ? in.SpinTimeSec : t;
	bool const pwr = in.Powered;
	bool const spin_on = smooth_spin || pwr;
	float const open = std::clamp(in.DoorOpen, 0.0f, 1.0f);

	// Precompute GAWEAP door kinematics.
	float const gw_frame = open * 8.0f;
	static constexpr float GW_SHUTTER[9] = { 0, -22, -58, -90, -104, -109, -113, -116, -118 };
	static constexpr float GW_ARCH[9] = { 0, 0, -4, -11.25f, -20.55f, -30, -39.2f, -46.75f, -53.5f };
	static constexpr float GW_SLIDE[9] = { 0, 0.6f, 1.55f, 3.35f, 5.32f, 7.30f, 11.175f, 11.175f, 11.175f };
	float const gw_sh_ry = Deg_To_Rad(Detail::Interp_9(gw_frame, GW_SHUTTER));
	float const gw_arch_ry = Deg_To_Rad(Detail::Interp_9(gw_frame, GW_ARCH));
	float const gw_tri_db = Detail::Interp_9(gw_frame, GW_SLIDE) * S2;

	// Precompute NAWEAP door track.
	float const nw_dx = (2.60f - 15.80f) * S2;
	float const nw_dz = (22.00f - 1.00f) / VZ;
	float const nw_len = std::hypot(nw_dx, nw_dz);
	float const nw_ux = nw_dx / nw_len;
	float const nw_uz = nw_dz / nw_len;
	float const nw_seg = nw_len / 4.0f;

	// Precompute GAFIRE IK.
	float gf_low = 0.0f, gf_b = 0.0f, gf_f = 0.0f, gf_d = 0.0f, gf_cyl = 0.0f, gf_ram = 0.0f;
	if (id == "GAFIRE") {
		Kinematics::Solve_Gafire_IK(in.LiftOpen, gf_low, gf_b, gf_f, gf_d, gf_cyl, gf_ram);
	}

	// Precompute GADEPT v10/v11 hinge kinematics.
	float const gd_p = Frac(in.RepairPhase);
	float const gd_t = std::min(gd_p, 1.0f - gd_p);
	float const gd_work = Kinematics::Gadept_Ease(0.34f, 0.40f, gd_t) * std::sin(TAU_F * (gd_p - 0.35f) / 0.30f);
	float const gd_A = std::atan2(5.1f - 4.45f, -14.6f - (-27.0f)) * (180.0f / GpuMeshPose::PI_F);
	float const gd_B = std::atan2(8.7f - 5.1f, -26.7f - (-14.6f)) * (180.0f / GpuMeshPose::PI_F);
	float const gd_boom = (49.0f - gd_A) * Kinematics::Gadept_Ease(0.14f, 0.255f, gd_t) + 2.0f * gd_work;
	float const gd_head = (3.0f - gd_B) * Kinematics::Gadept_Ease(0.205f, 0.32f, gd_t) - 1.5f * gd_work;
	float const gd_ext = Kinematics::Gadept_Ease(0.276f, 0.364f, gd_t);
	float const gd_dlen = std::hypot(-26.7f - (-14.6f), 8.7f - 5.1f);
	float const gd_dx = (-26.7f - (-14.6f)) / gd_dlen;
	float const gd_dz = (8.7f - 5.1f) / gd_dlen;
	float const gd_root = 48.0f * Kinematics::Gadept_Ease(0.20f, 0.29f, gd_t);
	float const gd_wrist = -198.0f * Kinematics::Gadept_Ease(0.232f, 0.347f, gd_t) + 4.0f * gd_work;
	float const gd_stage_z = 1.16f * Kinematics::Gadept_Ease(0.145f, 0.202f, gd_t);

	// Precompute GACNST slope normal for fans.
	float const gc_tx = (29.8f - 10.7f) * S2;
	float const gc_tz = (8.8f - 22.6f) / VZ;
	float const gc_tl = std::hypot(gc_tx, gc_tz);
	float const gc_nx = -gc_tz / gc_tl;
	float const gc_nz = gc_tx / gc_tl;

	float const gacnst_boom_lift = Deg_To_Rad(5.0f * (0.5f - 0.5f * std::cos(TAU_F * st * (1.0f / 6.0f) * 2.0f)));
	float const gacnst_boom_yaw = Deg_To_Rad(10.0f * std::sin(TAU_F * st * (1.0f / 6.0f)));
	float const gacnst_claw_spin = Deg_To_Rad(22.0f * std::sin(TAU_F * st * (1.0f / 6.0f) * 2.0f));

	for (int i = 0; i < count; ++i) {
		char const * nm = (names != nullptr && names[i] != nullptr) ? names[i] : "";
		std::string_view const n(nm);
		GpuMeshPose::Mat34 rot = GpuMeshPose::Mat34::Identity();
		float dx = 0.0f, dy = 0.0f, dz = 0.0f;

		if (id == "GAWEAP") {
			if (n == "fan_l" && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / 3.0f));
			else if (n == "fan_r" && spin_on) rot = GpuMeshPose::Mat34::RotZ(-TAU_F * Frac(st / 3.0f) + Deg_To_Rad(30.0f));
			else if (n == "arch_door") rot = GpuMeshPose::Mat34::RotY(gw_arch_ry);
			else if (n == "door_shutter") rot = GpuMeshPose::Mat34::RotY(gw_sh_ry);
			else if (n == "door_tri") dy = gw_tri_db;
		} else if (id == "NAWEAP") {
			if (n == "vent_rotor" && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / 3.0f));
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
		} else if (id == "GACNST") {
			if (n.starts_with("fan_") && spin_on) {
				int const k = (n.size() >= 5 && std::isdigit(static_cast<unsigned char>(n[4]))) ? (n[4] - '0') : 0;
				rot = Rot_Axis(gc_nx, 0.0f, gc_nz, TAU_F * Frac(st / 1.5f) + 0.7f * float(k));
			} else if (n == "boom" && spin_on) {
				rot = GpuMeshPose::Multiply(GpuMeshPose::Mat34::RotZ(gacnst_boom_yaw), GpuMeshPose::Mat34::RotY(gacnst_boom_lift));
			} else if (n == "claw" && spin_on) {
				int const p = (parents != nullptr) ? parents[i] : -1;
				if (p >= 0 && p < i) {
					// Transpose parent rotation so hoist cables stay plumb vertically.
					GpuMeshPose::Mat34 const & bp = out_world[p];
					GpuMeshPose::Mat34 const bt = { {
						bp.M[0], bp.M[4], bp.M[8], 0.0f,
						bp.M[1], bp.M[5], bp.M[9], 0.0f,
						bp.M[2], bp.M[6], bp.M[10], 0.0f
					} };
					rot = GpuMeshPose::Multiply(bt, GpuMeshPose::Mat34::RotZ(gacnst_claw_spin));
				}
			}
		} else if (id == "GARADR") {
			if (n == "turntable" && spin_on) rot = GpuMeshPose::Mat34::RotZ(Deg_To_Rad(38.0f * std::sin(TAU_F * st / 6.0f)));
			else if (n == "dish" && spin_on) {
				float const az = Deg_To_Rad(-99.0f);
				rot = Rot_Axis(-std::sin(az), std::cos(az), 0.0f, Deg_To_Rad(6.0f * std::sin(TAU_F * st / 3.0f)));
			}
		} else if (id == "NARADR" || id == "GAPLUG") {
			if (n == "radar_dish" && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / ((id == "GAPLUG") ? 3.0f : 6.0f)));
		} else if (id == "GAAIRC") {
			if (n == "radar" && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / 4.0f));
		} else if (id == "GAKODK") {
			if (n == "radar_array" && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / 5.0f));
		} else if (id == "GAPILE") {
			if (n == "flag") rot = GpuMeshPose::Mat34::RotZ(Deg_To_Rad(10.0f * std::sin(TAU_F * t / 3.0f)));
			else if (n == "radar_l" && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / 3.0f));
			else if (n == "radar_r" && spin_on) rot = GpuMeshPose::Mat34::RotZ(-TAU_F * Frac(st / 3.0f));
		} else if (id == "NAHAND") {
			if ((n == "wrist_core" || n == "beacon_spire") && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / 3.0f));
		} else if (id == "NAPULS") {
			if (n == "turret") rot = GpuMeshPose::Mat34::RotZ(in.TurretYawRad);
			else if (n == "cannon") {
				float const th_l = Deg_To_Rad(225.0f);
				float const pitch = in.BarrelPitchRad + std::clamp(in.Recoil, 0.0f, 1.0f) * Deg_To_Rad(4.5f);
				rot = Rot_Axis(std::cos(th_l), std::sin(th_l), 0.0f, -pitch);
			}
		} else if (id == "NAREFN") {
			float const ang = TAU_F * Frac(st / 6.0f);
			if (n == "unloader_chute" && spin_on) dx = 5.5f * (1.0f - std::cos(ang)) * S2;
			else if (n == "flare_flame" && spin_on) {
				float const yaw = Deg_To_Rad(22.0f * std::sin(3.0f * ang));
				float const tilt = Deg_To_Rad(6.0f * std::sin(5.0f * ang));
				rot = GpuMeshPose::Multiply(GpuMeshPose::Mat34::RotZ(yaw), GpuMeshPose::Mat34::RotX(-tilt));
			}
		} else if (id == "GAPLUG_E") {
			if (n == "seeker_head" && spin_on) {
				float const u = Frac(st / 3.0f);
				float w = 1.0f;
				if (u < 2.0f / 15.0f) w = Smoothstep(0.0f, 2.0f / 15.0f, u);
				else if (u >= 10.5f / 15.0f) w = 1.0f - Smoothstep(10.5f / 15.0f, 1.0f, u);
				rot = GpuMeshPose::Mat34::RotZ(Deg_To_Rad(24.0f * w));
			}
		} else if (id == "GAPLUG_F") {
			if (n == "dish_head" && spin_on) {
				float const w = 0.5f - 0.5f * std::cos(TAU_F * Frac(st / 3.0f));
				rot = GpuMeshPose::Mat34::RotZ(Deg_To_Rad(46.0f * w));
			}
		} else if (id == "GAPOWR") {
			if (n == "turbine_core" && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / 2.5f));
		} else if (id == "GAPOWR_B") {
			if (n == "turbine_ring" && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / 2.0f));
		} else if (id == "NAPOWR") {
			if (n == "reactor_core" && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / 3.0f));
		} else if (id == "NAAPWR") {
			if ((n == "reactor_core" || n == "aux_core_1" || n == "aux_core_2") && spin_on) {
				rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / 2.5f) * ((n == "aux_core_2") ? -1.0f : 1.0f));
			}
		} else if (id == "GASILO") {
			if (n == "cap_rotor" && spin_on) rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / 8.0f));
		} else if (id == "GASPOT") {
			if (n == "searchlight" && spin_on) rot = GpuMeshPose::Mat34::RotZ(Deg_To_Rad(30.0f * std::sin(TAU_F * st / 6.0f)));
		} else if (id == "NATMPL") {
			if (n == "visor_scanner" && spin_on) rot = GpuMeshPose::Mat34::RotZ(Deg_To_Rad(12.0f * std::sin(TAU_F * st / 4.0f)));
		} else if (id == "NTPYRA") {
			if (n == "capstone" && spin_on) {
				rot = GpuMeshPose::Mat34::RotZ(TAU_F * Frac(st / 10.0f));
				dz = 0.6f * std::sin(TAU_F * st / 4.0f);
			} else if (n == "core_spire" && spin_on) {
				rot = GpuMeshPose::Mat34::RotZ(-TAU_F * Frac(st / 6.0f));
			}
		} else if (id == "CASPIK") {
			float const ph = TAU_F * Frac(st / 4.0f);
			if (n == "rotor" && spin_on) rot = GpuMeshPose::Mat34::RotZ(ph);
			else if (n == "plunger_1" && spin_on) dz = 1.2f * std::sin(ph);
			else if (n == "plunger_2" && spin_on) dz = 1.2f * std::sin(ph + TAU_F / 3.0f);
			else if (n == "plunger_3" && spin_on) dz = 1.2f * std::sin(ph + 2.0f * TAU_F / 3.0f);
			else if (n == "plasma" && spin_on) dz = 0.5f * std::sin(ph * 2.0f);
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

}	// namespace GpuMeshBuilding
