/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>

/// Pure render-only headlight optics, color, weather shaft, posture, and fault helpers.
namespace HeadlightLook {

enum class BeamArchetype {
	Civilian,
	LightWheeled,
	NodRecon,
	HeavyArmor,
	Mech,
	Infantry,
	InfantryStealth,
	Cyborg
};

struct HeadlightProfile {
	BeamArchetype Archetype = BeamArchetype::HeavyArmor;
	float R = 1.00f;
	float G = 0.94f;
	float B = 0.78f;
	float SpreadMin = 0.22f;
	float SpreadMax = 0.34f;
	float W0Scale = 1.00f;
	float StrengthScale = 1.00f;
	float ReachScale = 1.00f;
	bool Tight = true;
	bool WarmFilament = true;
	bool OffWhenProne = false;
	bool IsCyborg = false;
	bool IsJumpjet = false;
	float StandingHeight = 136.0f;
	float ProneHeight = 42.0f;
};

struct DamageLightState {
	float FlickerMul = 1.0f;
	float ReachMul = 1.0f;
	int BlownSide = 0;		// -1 left dead, +1 right dead, 0 intact.
};

struct PitchResult {
	float Slope = 0.15f;
	float ReachScale = 1.0f;
};

struct BobResult {
	float DzLeptons = 0.0f;
	float YawRad = 0.0f;
};

inline bool Name_Equals(char const * a, char const * b)
{
	if (a == nullptr || b == nullptr) {
		return false;
	}
	while (*a != '\0' && *b != '\0') {
		if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b))) {
			return false;
		}
		++a;
		++b;
	}
	return *a == '\0' && *b == '\0';
}

template <size_t N>
inline bool Name_In(char const * name, char const * const (&list)[N])
{
	for (char const * item : list) {
		if (Name_Equals(name, item)) {
			return true;
		}
	}
	return false;
}

inline float Smoothstep(float e0, float e1, float x)
{
	float const t = std::clamp((x - e0) / std::max(e1 - e0, 1.0e-5f), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

inline HeadlightProfile Classify_Unit(char const * name, bool infantry, bool mech, bool hover, bool tracked, bool has_pair, bool is_nod_side)
{
	(void)has_pair;
	HeadlightProfile p;
	char const * n = (name != nullptr) ? name : "";

	if (infantry) {
		static char const * const cyborgs[] = { "CYBORG", "CYC2" };
		static char const * const stealth_or_mutant[] = { "CHAMSPY", "GHOST", "MGRUNT", "MHIJACK", "MMEDIC", "MUTANT", "MUTANT3", "MWMN", "UMAGON" };
		if (Name_In(n, cyborgs)) {
			p.Archetype = BeamArchetype::Cyborg;
			p.R = 1.00f; p.G = 0.22f; p.B = 0.16f;
			p.SpreadMin = 0.22f; p.SpreadMax = 0.28f;
			p.W0Scale = 0.88f;
			p.StrengthScale = 1.48f;
			p.ReachScale = 1.15f;
			p.Tight = true;
			p.WarmFilament = false;
			p.IsCyborg = true;
			p.StandingHeight = 168.0f;
			p.ProneHeight = 52.0f;
			return p;
		}
		if (Name_In(n, stealth_or_mutant)) {
			p.Archetype = BeamArchetype::InfantryStealth;
			p.R = 0.88f; p.G = 0.84f; p.B = 0.70f;
			p.SpreadMin = 0.22f; p.SpreadMax = 0.30f;
			p.W0Scale = 0.78f;
			p.StrengthScale = 0.45f;
			p.ReachScale = 0.72f;
			p.Tight = true;
			p.WarmFilament = true;
			p.OffWhenProne = true;
			p.StandingHeight = 128.0f;
			p.ProneHeight = 38.0f;
			return p;
		}
		p.Archetype = BeamArchetype::Infantry;
		p.R = 0.90f; p.G = 0.95f; p.B = 1.00f;
		p.SpreadMin = 0.25f; p.SpreadMax = 0.34f;
		p.W0Scale = 0.90f;
		p.StrengthScale = 1.18f;
		p.ReachScale = 0.90f;
		p.Tight = true;
		p.WarmFilament = false;
		p.IsJumpjet = Name_Equals(n, "JUMPJET");
		p.StandingHeight = 136.0f;
		p.ProneHeight = 42.0f;
		return p;
	}

	static char const * const mechs[] = { "MMCH", "SMECH", "HMEC", "JUGG", "REAPER", "DEFENDER" };
	static char const * const nod_mechs[] = { "REAPER", "DEFENDER" };
	if (mech || Name_In(n, mechs)) {
		p.Archetype = BeamArchetype::Mech;
		if (Name_In(n, nod_mechs) || (is_nod_side && !Name_Equals(n, "MMCH") && !Name_Equals(n, "SMECH") && !Name_Equals(n, "HMEC") && !Name_Equals(n, "JUGG"))) {
			p.R = 1.00f; p.G = 0.58f; p.B = 0.32f;
		} else {
			p.R = 0.98f; p.G = 0.96f; p.B = 0.86f;
		}
		p.SpreadMin = 0.24f; p.SpreadMax = 0.34f;
		p.W0Scale = 1.00f;
		p.StrengthScale = 1.12f;
		p.ReachScale = 1.05f;
		p.Tight = true;
		p.WarmFilament = true;
		return p;
	}

	static char const * const civilian_td[] = {
		"CAR", "BUS", "WINI", "PICK", "TRUCKA", "TRUCKB", "TDJEEP", "TDM113",
		"TKKBOX", "TKKTR", "TKCVAN", "TKCROS"
	};
	if (Name_In(n, civilian_td)) {
		p.Archetype = BeamArchetype::Civilian;
		p.R = 1.00f; p.G = 0.84f; p.B = 0.54f;
		p.SpreadMin = 0.34f; p.SpreadMax = 0.52f;
		p.W0Scale = 1.05f;
		p.StrengthScale = 0.96f;
		p.ReachScale = 1.00f;
		p.Tight = false;
		p.WarmFilament = true;
		return p;
	}

	// 2030 Tokyo Blue-Zone EVs, emergency vehicles, and hover transit: crisp modern white LED optics.
	static char const * const tokyo_led[] = {
		"TKSEDN", "TKHATC", "TKMPV", "TKCPEX",
		"TKKOBV", "TKSHOB", "TKAMBU", "TKKEI", "TKTAXI", "TKDELV", "TKSHTL"
	};
	if (Name_In(n, tokyo_led)) {
		p.Archetype = BeamArchetype::Civilian;
		p.R = 0.94f; p.G = 0.96f; p.B = 1.00f;
		p.SpreadMin = 0.32f; p.SpreadMax = 0.48f;
		p.W0Scale = 1.02f;
		p.StrengthScale = 1.04f;
		p.ReachScale = 1.02f;
		p.Tight = false;
		p.WarmFilament = false;
		return p;
	}

	// 2030 Tokyo municipal utility/sonic work rigs and modern LED rail cabs: tight cool-white LED beam.
	static char const * const tokyo_utility[] = { "TKCLNR", "TKMAIV", "JPEMU1", "JPEXP1" };
	if (Name_In(n, tokyo_utility)) {
		p.Archetype = BeamArchetype::HeavyArmor;
		p.R = 0.95f; p.G = 0.97f; p.B = 1.00f;
		p.SpreadMin = 0.24f; p.SpreadMax = 0.36f;
		p.W0Scale = 0.98f;
		p.StrengthScale = 1.08f;
		p.ReachScale = 1.06f;
		p.Tight = true;
		p.WarmFilament = false;
		return p;
	}

	static char const * const nod_quartz[] = { "STNK", "BIKE", "BGGY", "LPST", "NLPST", "SAPC", "TTNK" };
	static char const * const nod_amber[] = { "ART2", "FLMTNK", "TDFTNK", "SUBTANK" };
	if (Name_In(n, nod_quartz)) {
		p.Archetype = BeamArchetype::NodRecon;
		p.R = 0.95f; p.G = 0.96f; p.B = 1.00f;
		p.SpreadMin = 0.26f; p.SpreadMax = 0.38f;
		p.W0Scale = 1.00f;
		p.StrengthScale = 1.10f;
		p.ReachScale = 1.06f;
		p.Tight = true;
		p.WarmFilament = true;
		return p;
	}
	if (Name_In(n, nod_amber)) {
		p.Archetype = BeamArchetype::NodRecon;
		p.R = 1.00f; p.G = 0.88f; p.B = 0.62f;
		p.SpreadMin = 0.22f; p.SpreadMax = 0.36f;
		p.W0Scale = 0.96f;
		p.StrengthScale = 1.02f;
		p.ReachScale = 1.00f;
		p.Tight = true;
		p.WarmFilament = true;
		return p;
	}

	static char const * const light_wheeled[] = { "APC", "HVR", "JEEP", "REPAIR" };
	if (hover || Name_In(n, light_wheeled)) {
		p.Archetype = BeamArchetype::LightWheeled;
		p.R = 1.00f; p.G = 0.93f; p.B = 0.74f;
		p.SpreadMin = 0.32f; p.SpreadMax = 0.48f;
		p.W0Scale = 1.02f;
		p.StrengthScale = 1.00f;
		p.ReachScale = 1.00f;
		p.Tight = false;
		p.WarmFilament = true;
		return p;
	}

	static char const * const heavy_armor[] = {
		"4TNK", "SONIC", "HARV", "HORV", "MCV", "NMCV", "ICBM", "SGEN",
		"MOBWARG", "MOBWARN", "MOBILEMP", "CMOBILEMP", "WEED", "LOCOMOTIVE",
		"JPLOC1", "JPFRTL",
		"TKSHNK", "TKCOMM", "TKMAINT",
		"TD1TNK", "TD2TNK", "TD4TNK", "TDARTY", "TDMLRS"
	};
	if (tracked || Name_In(n, heavy_armor)) {
		p.Archetype = BeamArchetype::HeavyArmor;
		p.R = 1.00f;
		p.G = is_nod_side ? 0.90f : 0.94f;
		p.B = is_nod_side ? 0.70f : 0.78f;
		p.SpreadMin = 0.22f; p.SpreadMax = 0.34f;
		p.W0Scale = 0.96f;
		p.StrengthScale = 1.04f;
		p.ReachScale = 1.04f;
		p.Tight = true;
		p.WarmFilament = true;
		return p;
	}

	p.Archetype = BeamArchetype::LightWheeled;
	p.R = 1.00f; p.G = 0.93f; p.B = 0.74f;
	p.SpreadMin = 0.32f; p.SpreadMax = 0.48f;
	p.Tight = false;
	p.WarmFilament = true;
	return p;
}

inline float Staggered_Level(float lamp_dark, float threshold, float span, uint32_t unit_hash)
{
	float const jitter = (static_cast<float>(unit_hash & 255u) / 255.0f - 0.5f) * 0.12f;
	return std::clamp((lamp_dark + jitter - threshold) / std::max(span, 1.0e-4f), 0.0f, 1.0f);
}

inline void Filament_Color(float r, float g, float b, float level, bool warm_filament, float & out_r, float & out_g, float & out_b)
{
	if (!warm_filament || level >= 1.0f) {
		out_r = r;
		out_g = g;
		out_b = b;
		return;
	}
	float const t = std::clamp(level, 0.0f, 1.0f);
	out_r = r;
	out_g = g * (0.76f + 0.24f * t);
	out_b = b * (0.42f + 0.58f * t);
}

inline float Emp_Factor(bool stunned, float since_stun_s, float since_recover_s, uint32_t unit_hash, bool calm)
{
	if (stunned) {
		float const t = std::max(0.0f, since_stun_s);
		if (calm) {
			return 1.0f - std::clamp(t / 0.25f, 0.0f, 1.0f);
		}
		if (t >= 0.35f) {
			return 0.0f;
		}
		float const env = 1.0f - t / 0.35f;
		float const phase = static_cast<float>(unit_hash & 255u) * 0.08f;
		float const sputter = 0.5f + 0.5f * std::sin(t * 95.0f + phase);
		return std::clamp(env * env * (0.25f + 0.75f * sputter), 0.0f, 1.0f);
	}
	float const rec = std::clamp(since_recover_s / 0.50f, 0.0f, 1.0f);
	return rec * rec;
}

inline DamageLightState Damage_State(double health_ratio, double yellow_thresh, double red_thresh, bool is_pair, uint32_t unit_id, double game_s, float rock_impulse, bool calm)
{
	DamageLightState st;
	if (health_ratio > yellow_thresh) {
		return st;
	}
	float const phase = static_cast<float>(unit_id * 2654435761u & 1023u) * 0.0061359f;
	float const t = static_cast<float>(game_s);
	float const n1 = 0.5f + 0.5f * std::sin(t * 5.3f + phase * 3.1f);
	float const n2 = 0.5f + 0.5f * std::sin(t * 17.9f + phase * 7.7f);
	float const n3 = 0.5f + 0.5f * std::sin(t * 31.1f + phase * 13.3f);
	float const rock_dip = std::min(0.28f, std::fabs(rock_impulse) * 1.4f);

	if (health_ratio <= red_thresh) {
		if (is_pair) {
			st.BlownSide = ((unit_id & 1u) != 0u) ? 1 : -1;
			st.ReachMul = 0.72f;
		} else {
			st.BlownSide = 0;
			st.ReachMul = 0.80f;
		}
		if (calm) {
			st.FlickerMul = std::clamp(0.68f + 0.17f * n1 - 0.5f * rock_dip, 0.50f, 1.0f);
		} else {
			float const sputter = (n2 > 0.82f && n3 > 0.65f) ? 0.45f : (0.68f + 0.24f * (0.6f * n1 + 0.4f * n2));
			st.FlickerMul = std::clamp(sputter - rock_dip, 0.30f, 1.0f);
		}
		return st;
	}

	if (calm) {
		st.FlickerMul = std::clamp(0.90f + 0.10f * n1 - 0.4f * rock_dip, 0.70f, 1.0f);
	} else {
		float const waver = 0.82f + 0.18f * (0.65f * n1 + 0.35f * n2);
		st.FlickerMul = std::clamp(waver - rock_dip, 0.55f, 1.0f);
	}
	return st;
}

inline PitchResult Slope_And_Rock_Pitch(float base_slope, float z_ahead, float z_behind, float z_here, float angle_fwd_rad)
{
	float ground_pitch = 0.0f;
	if (std::fabs(z_ahead - z_here) < 160.0f && std::fabs(z_behind - z_here) < 160.0f) {
		ground_pitch = std::clamp((z_ahead - z_behind) / 128.0f, -0.45f, 0.45f);
	}
	float const rock_pitch = std::clamp(angle_fwd_rad * 0.85f, -0.28f, 0.28f);
	PitchResult out;
	out.Slope = std::clamp(base_slope - ground_pitch + rock_pitch, 0.02f, 0.85f);
	out.ReachScale = std::clamp(1.0f + (ground_pitch - rock_pitch) * 0.65f, 0.65f, 1.35f);
	return out;
}

inline BobResult Walk_Bob(bool is_moving, bool is_walker, bool is_infantry, bool is_prone, uint32_t unit_hash, double game_s)
{
	BobResult b;
	if (!is_moving || is_prone || (!is_walker && !is_infantry)) {
		return b;
	}
	float const phase = static_cast<float>(unit_hash & 1023u) * 0.0061359f;
	float const t = static_cast<float>(game_s);
	float const freq = is_infantry ? 7.2f : 4.6f;
	float const yaw_amp = is_infantry ? 0.032f : 0.018f;
	b.DzLeptons = 7.0f * std::sin(t * freq * 2.0f + phase * 2.0f);
	b.YawRad = yaw_amp * std::sin(t * freq + phase);
	return b;
}

inline float Idle_Sweep_Rad(bool active_idle_infantry, uint32_t unit_hash, double game_s)
{
	if (!active_idle_infantry) {
		return 0.0f;
	}
	float const phase = static_cast<float>(unit_hash & 1023u) * 0.0061359f;
	float const t = static_cast<float>(game_s);
	float const s = std::sin(t * 0.58f + phase);
	float const env = 0.68f + 0.32f * std::sin(t * 0.19f + phase * 2.3f);
	return s * (0.65f + 0.35f * s * s) * 0.38f * env;
}

inline float Facing_Flare_Gain(float dir_x, float dir_y, bool rear)
{
	float const toward = (dir_x + dir_y) * 0.70710678f * (rear ? -1.0f : 1.0f);
	return Smoothstep(-0.18f, 0.55f, toward);
}

inline float Storm_Shaft_Alpha(float precip_01, float dust_01, float blizzard_01, float ion_01, float toward_cam, float beam_strength)
{
	float const atmo = std::clamp(std::max({ precip_01, dust_01, blizzard_01, ion_01 * 0.70f }), 0.0f, 1.0f);
	if (atmo < 0.06f) {
		return 0.0f;
	}
	float const mie = 0.55f + 0.45f * std::clamp(toward_cam * 0.5f + 0.5f, 0.0f, 1.0f);
	return Smoothstep(0.06f, 0.85f, atmo) * 0.28f * std::max(0.0f, beam_strength) * mie;
}

inline float Pool_Lobe(float dist_p, float lw, bool tight)
{
	float const lat = std::clamp(dist_p / std::max(lw, 1.0f), 0.0f, 1.0f);
	float spill = 1.0f - lat * lat;
	spill = spill * spill;
	float const core_lat = std::clamp(lat / (tight ? 0.62f : 0.72f), 0.0f, 1.0f);
	float core = 1.0f - core_lat * core_lat;
	core = core * core;
	return tight ? (0.45f * spill + 0.55f * core) : (0.58f * spill + 0.42f * core);
}

inline float Dual_Lobe_Weight(float perp_s, float w0, float half_sep, float spread, float along, bool tight)
{
	float const fwd = std::max(along, 0.0f);
	if (half_sep > 2.0f) {
		float const lw = std::max(w0 * 0.62f, 16.0f) + spread * fwd;
		float const wl = Pool_Lobe(std::fabs(perp_s - half_sep), lw, tight);
		float const wr = Pool_Lobe(std::fabs(perp_s + half_sep), lw, tight);
		return std::min(1.0f, (wl + wr) * 0.70f);
	}
	float const half_w = w0 + spread * fwd;
	return Pool_Lobe(std::fabs(perp_s), half_w, tight);
}

}	// namespace HeadlightLook
