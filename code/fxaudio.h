/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Pure foley cue planners, rate limiters, dawn/dusk ecological blend weights, and
// directional off-screen battle-bed estimation. Presentation only.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace FxAudio {

	struct Cue {
		char const * Profile = nullptr;
		int DelayMs = 0;
		float Gain = 1.0f;
		float Pitch = 1.0f;
		float Concussion = 0.0f;
	};

	struct CueList {
		std::array<Cue, 4> Items{};
		int Count = 0;

		void Add(char const * profile, int delay_ms, float gain, float pitch = 1.0f, float concussion = 0.0f)
		{
			if (profile == nullptr || Count >= 4) return;
			Items[static_cast<std::size_t>(Count++)] = Cue{profile, std::max(0, delay_ms), gain, pitch, concussion};
		}
	};

	// CollapseMath::Mode values: 0=SINK, 1=BLOWOUT, 2=TOPPLE, 3=IMPLODE.
	// CollapseMath::EffectKind values: 0=NONE, 1=ELECTRICAL, 2=TIBERIUM, 3=CAPACITOR.
	// DamageLook::Material: 0=METAL, 1=CONCRETE, 2=STEEL, 3=WOOD.
	// CollapseMath::Kind: 0=SMALL, 1=MEDIUM, 2=LARGE.
	inline CueList Plan_Building_Collapse(int mode, int effect, int material, int size_kind, bool c4_kill)
	{
		CueList out;
		float const size_gain = (size_kind >= 2) ? 1.15f : ((size_kind == 1) ? 0.95f : 0.78f);
		float const size_pitch = (size_kind >= 2) ? 0.86f : ((size_kind == 1) ? 0.96f : 1.08f);

		switch (mode) {
			case 1: // BLOWOUT
				out.Add((material == 0 || material == 2) ? "Collapse_Metal" : "Collapse_Stone", 0, size_gain, size_pitch, (size_kind >= 2) ? 0.75f : 0.45f);
				out.Add("Rubble_Settle", 90, 0.55f * size_gain, 1.0f);
				out.Add("Cookoff_Elec", 260, 0.65f * size_gain, size_pitch);
				break;
			case 2: // TOPPLE
				out.Add("Topple_Creak", 0, 0.85f * size_gain, size_pitch);
				out.Add("Rubble_Settle", 180, 0.50f * size_gain, 1.02f);
				out.Add((material == 0 || material == 2) ? "Collapse_Metal" : "Collapse_Stone", 580, 0.92f * size_gain, size_pitch * 0.92f, 0.35f);
				break;
			case 3: // IMPLODE
				out.Add("Collapse_Metal", 0, 0.92f * size_gain, size_pitch, 0.30f);
				out.Add("Cookoff_Elec", 220, 0.70f * size_gain, size_pitch);
				break;
			default: // SINK
				out.Add((material == 0 || material == 2) ? "Collapse_Metal" : "Collapse_Stone", 0, 0.88f * size_gain, size_pitch, (size_kind >= 2) ? 0.32f : 0.15f);
				if (material == 1 || material == 2) {
					out.Add("Rubble_Settle", 160, 0.42f * size_gain, 1.0f);
				}
				break;
		}
		if (effect == 1 || effect == 3 || c4_kill) {
			out.Add("Cookoff_Elec", 140, 0.60f, 1.08f);
		} else if (effect == 2) {
			out.Add("Cookoff_Tib", 120, 0.52f, 0.88f);
		}
		return out;
	}

	// VehicleDeathMath::DeathEnvironment: 0=SolidLand, 1=ShallowShore, 2=DeepWater, 3=Ice...
	inline CueList Plan_Vehicle_Death(int archetype, int env, int /*warhead*/, bool turret_blowoff)
	{
		CueList out;
		if (turret_blowoff) {
			out.Add("Veh_TurretPop", 60, 0.72f, 1.0f);
		}
		if (env == 2) {
			out.Add("Air_CrashWater", 220, 0.90f, 0.95f);
		} else if (env == 1) {
			out.Add("Air_CrashWater", 180, 0.62f, 1.08f);
		} else if (archetype >= 2) {
			out.Add("Veh_HullBuckle", 140, 0.52f, 0.94f);
		}
		return out;
	}

	inline CueList Plan_Aircraft_Impact(int env)
	{
		CueList out;
		if (env == 2 || env == 1) {
			out.Add("Air_CrashWater", 0, 1.05f, 0.90f, 0.25f);
		} else {
			out.Add("Air_CrashGround", 0, 1.00f, 0.98f, 0.35f);
		}
		return out;
	}

	enum ImpactKind {
		IMP_ARMOR = 0,
		IMP_METAL_HEAVY,
		IMP_METAL_LIGHT,
		IMP_CONCRETE,
		IMP_WOOD,
		IMP_GLASS,
		IMP_WATER,
		IMP_DIRT,
		IMP_EMP,
		IMP_FIRESTORM,
		IMP_BRASS,
		IMP_COUNT
	};

	inline char const * Impact_Profile(ImpactKind kind)
	{
		switch (kind) {
			case IMP_ARMOR:       return "Imp_Metal";
			case IMP_METAL_HEAVY: return "Imp_Metal";
			case IMP_METAL_LIGHT: return "Imp_Metal";
			case IMP_CONCRETE:    return "Imp_Concrete";
			case IMP_WOOD:        return "Imp_Dirt";
			case IMP_GLASS:       return "Imp_Concrete";
			case IMP_WATER:       return "Air_CrashWater";
			case IMP_DIRT:        return "Imp_Dirt";
			case IMP_EMP:         return "Imp_Emp";
			case IMP_FIRESTORM:   return "Imp_Laser";
			case IMP_BRASS:       return "Shell_Brass";
			default:              return nullptr;
		}
	}

	struct ImpactLimiter {
		struct Slot {
			int Kind = -1;
			int X = 0;
			int Y = 0;
			uint32_t AtMs = 0;
		};
		std::array<Slot, 16> Slots{};
		int Next = 0;
		uint32_t LastGlobalMs = 0;
		bool HasGlobal = false;

		void Reset()
		{
			Slots = {};
			Next = 0;
			LastGlobalMs = 0;
			HasGlobal = false;
		}

		bool Allow(ImpactKind kind, int x, int y, uint32_t now_ms, uint32_t global_gap_ms = 55u, uint32_t kind_gap_ms = 100u, int dedup_leptons = 512)
		{
			if (HasGlobal && (now_ms - LastGlobalMs) < global_gap_ms) {
				return false;
			}
			long long const r2 = static_cast<long long>(dedup_leptons) * dedup_leptons;
			for (Slot const & s : Slots) {
				if (s.Kind < 0) continue;
				uint32_t const age = now_ms - s.AtMs;
				if (age > 1500u) continue;
				if (s.Kind == static_cast<int>(kind) && age < kind_gap_ms) {
					return false;
				}
				if (age < 140u) {
					long long const dx = static_cast<long long>(s.X) - x;
					long long const dy = static_cast<long long>(s.Y) - y;
					if (dx * dx + dy * dy <= r2) {
						return false;
					}
				}
			}
			Slots[static_cast<std::size_t>(Next)] = Slot{static_cast<int>(kind), x, y, now_ms};
			Next = (Next + 1) % static_cast<int>(Slots.size());
			LastGlobalMs = now_ms;
			HasGlobal = true;
			return true;
		}
	};

	struct DaylightWeights {
		float DayTrees = 1.0f;
		float NightTrees = 0.0f;
		float DawnBirds = 0.0f;
		float NightHush = 1.0f;
	};

	// Smooth continuous ecological blend (no binary day/night pop).
	inline DaylightWeights Daylight_Weights(float hour, float low_sun, float moon)
	{
		DaylightWeights w;
		float const m = std::clamp(moon, 0.0f, 1.0f);
		float const ls = std::clamp(low_sun, 0.0f, 1.0f);
		w.DayTrees = std::clamp(1.0f - m * 1.15f, 0.0f, 1.0f);
		w.NightTrees = std::clamp(m * 1.15f, 0.0f, 1.0f);
		// Normalize slight overlap so total level stays steady across dusk/dawn.
		float const sum = w.DayTrees + w.NightTrees;
		if (sum > 1.0f) {
			w.DayTrees /= sum;
			w.NightTrees /= sum;
		}
		// Dawn chorus peaks roughly between 05:00 and 08:30 (or whenever low_sun is high in morning).
		float dawn_curve = 0.0f;
		if (hour >= 4.5f && hour <= 9.5f) {
			float const dist = std::fabs(hour - 6.75f) / 2.25f;
			dawn_curve = std::clamp(1.0f - dist * dist, 0.0f, 1.0f);
		}
		w.DawnBirds = std::max(dawn_curve, ls * ((hour < 12.0f) ? 0.65f : 0.15f)) * (1.0f - 0.6f * m);
		w.NightHush = 1.0f - 0.18f * m;
		return w;
	}

	// Accumulates visible off-screen combat in 8 directional sectors around the viewport centre
	// to drive a subtle directional distant-battle bed without leaking fogged/shrouded action.
	struct BattleBedState {
		std::array<float, 8> Sectors{};
		float Intensity = 0.0f;
		float DirX = 0.0f;
		float DirY = 0.0f;

		void Reset()
		{
			Sectors = {};
			Intensity = 0.0f;
			DirX = 0.0f;
			DirY = 0.0f;
		}

		void Add(float rel_x, float rel_y, float weight)
		{
			float const len = std::sqrt(rel_x * rel_x + rel_y * rel_y);
			if (len < 1e-3f || !(weight > 0.0f)) return;
			float const angle = std::atan2(rel_y, rel_x); // -pi..pi
			int const sec = static_cast<int>(std::floor((angle + 3.14159265f) * (8.0f / 6.28318530f))) & 7;
			Sectors[static_cast<std::size_t>(sec)] = std::min(1.5f, Sectors[static_cast<std::size_t>(sec)] + weight);
		}

		void Step(float dt)
		{
			float const decay = std::exp(-std::clamp(dt, 0.0f, 1.0f) / 4.5f);
			float sx = 0.0f;
			float sy = 0.0f;
			float total = 0.0f;
			for (int i = 0; i < 8; i++) {
				Sectors[static_cast<std::size_t>(i)] *= decay;
				float const v = Sectors[static_cast<std::size_t>(i)];
				if (v > 0.002f) {
					float const a = -3.14159265f + (static_cast<float>(i) + 0.5f) * (6.28318530f / 8.0f);
					sx += std::cos(a) * v;
					sy += std::sin(a) * v;
					total += v;
				}
			}
			float const target_i = std::clamp(total * 0.45f, 0.0f, 1.0f);
			Intensity += (target_i - Intensity) * std::clamp(dt * 2.0f, 0.0f, 1.0f);
			float const vec_len = std::sqrt(sx * sx + sy * sy);
			if (vec_len > 0.01f) {
				DirX = sx / vec_len;
				DirY = sy / vec_len;
			}
		}
	};

} // namespace FxAudio
