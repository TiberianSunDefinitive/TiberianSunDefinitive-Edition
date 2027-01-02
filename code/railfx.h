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
#include <cmath>
#include <cstdint>
#include <unordered_map>

/*
 * Pure presentation-only helpers for monorail train acoustics, crossing warning
 * lamp pulses, curve/slope contact sparks, vent exhaust wisps, and audio event
 * rate-limiting. Zero engine globals, zero simulation state, zero SimRand draws.
 */
namespace RailFX {

	static constexpr int CROSSING_APPROACH_CELLS = 12;
	static constexpr float SPARK_MIN_SPEED = 0.35f;
	static constexpr float EXHAUST_MIN_SPEED = 0.08f;

	static constexpr uint64_t HORN_UNIT_COOLDOWN_MS = 10000ULL;
	static constexpr uint64_t HORN_GLOBAL_COOLDOWN_MS = 2500ULL;
	static constexpr uint64_t CROSSING_BELL_CELL_COOLDOWN_MS = 4500ULL;
	static constexpr uint64_t CROSSING_BELL_GLOBAL_COOLDOWN_MS = 1200ULL;
	static constexpr uint64_t BRAKE_UNIT_COOLDOWN_MS = 5000ULL;
	static constexpr uint64_t BRAKE_GLOBAL_COOLDOWN_MS = 1500ULL;
	static constexpr uint64_t STATION_CHIME_CELL_COOLDOWN_MS = 6000ULL;
	static constexpr uint64_t STATION_CHIME_GLOBAL_COOLDOWN_MS = 1800ULL;

	struct AcousticMix {
		float Gain = 1.0f;
		float Pitch = 1.0f;
	};

	enum class RailEventKind : uint8_t {
		Horn = 0,
		CrossingBell = 1,
		Brake = 2,
		StationChime = 3
	};
	static constexpr int RAIL_EVENT_KIND_COUNT = 4;

	/// Deterministic 32-bit visual hash mapped to [0, 1).
	inline float Visual_Hash(uint32_t a, uint32_t b)
	{
		uint32_t h = (a * 0x9E3779B1u) ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
		h ^= h >> 16;
		h *= 0x85EBCA6Bu;
		h ^= h >> 13;
		h *= 0xC2B2AE35u;
		h ^= h >> 16;
		return static_cast<float>(h & 0xFFFFFFu) / 16777216.0f;
	}

	/// Packs cell coordinates into a stable non-pointer key for rate-limiting.
	inline uint64_t Pack_Cell_Key(int cx, int cy)
	{
		return (static_cast<uint64_t>(static_cast<uint32_t>(cx) & 0xFFFFu) << 16)
			| static_cast<uint64_t>(static_cast<uint32_t>(cy) & 0xFFFFu);
	}

	/// Speed-to-gain and speed-to-pitch curve for LOCOMOTIVE traction hum (speed01 in [0, 1]).
	inline AcousticMix Loco_Acoustic_Curve(float speed01)
	{
		float const s = std::clamp(speed01, 0.0f, 1.0f);
		float const curve = std::sqrt(s);
		AcousticMix mix;
		mix.Gain = 0.42f + 0.58f * curve;
		mix.Pitch = 0.88f + 0.36f * s;
		return mix;
	}

	/// Speed-to-gain and speed-to-pitch curve for rolling TRAINCAR / CARGOCAR bogie rumble.
	inline AcousticMix Car_Acoustic_Curve(float speed01)
	{
		float const s = std::clamp(speed01, 0.0f, 1.0f);
		AcousticMix mix;
		if (s <= 0.02f) {
			mix.Gain = 0.0f;
			mix.Pitch = 0.85f;
			return mix;
		}
		float const norm = std::clamp((s - 0.02f) / 0.98f, 0.0f, 1.0f);
		mix.Gain = 0.18f + 0.82f * std::pow(norm, 0.75f);
		mix.Pitch = 0.85f + 0.33f * norm;
		return mix;
	}

	/// Metallic steel-bridge and truss resonance boost when riding a rail bridge deck.
	inline AcousticMix Bridge_Resonance(bool on_rail_bridge, float speed01)
	{
		if (!on_rail_bridge) {
			return AcousticMix{ 1.0f, 1.0f };
		}
		float const s = std::clamp(speed01, 0.0f, 1.0f);
		float const motion = 0.25f + 0.75f * s;
		return AcousticMix{
			1.0f + 0.32f * motion,
			1.0f + 0.06f * motion
		};
	}

	/// Tunnel muffle factor in [0, 1]: 0 in open air, 0.35 near a tunnel mouth, 0.72 inside a tube.
	inline float Tunnel_Muffle_Factor(bool in_tunnel, bool near_tunnel_mouth)
	{
		if (in_tunnel) {
			return 0.72f;
		}
		if (near_tunnel_mouth) {
			return 0.35f;
		}
		return 0.0f;
	}

	/// Attenuates gain according to a tunnel muffle factor in [0, 1].
	inline float Apply_Tunnel_Muffle(float base_gain, float muffle_factor)
	{
		float const m = std::clamp(muffle_factor, 0.0f, 1.0f);
		return std::max(0.0f, base_gain) * (1.0f - 0.80f * m);
	}

	/// Slight resonant pitch darkening inside tunnels from muffle factor in [0, 1].
	inline float Tunnel_Muffle_Pitch(float muffle_factor)
	{
		float const m = std::clamp(muffle_factor, 0.0f, 1.0f);
		return 1.0f - 0.07f * m;
	}

	/// Combines base speed curve, steel-bridge resonance, and tunnel muffle into final mix multipliers.
	inline AcousticMix Combine_Train_Mix(bool is_locomotive, float speed01, bool on_rail_bridge, bool in_tunnel, bool near_tunnel_mouth)
	{
		AcousticMix const base = is_locomotive ? Loco_Acoustic_Curve(speed01) : Car_Acoustic_Curve(speed01);
		AcousticMix const bridge = Bridge_Resonance(on_rail_bridge, speed01);
		float const muffle = Tunnel_Muffle_Factor(in_tunnel, near_tunnel_mouth);
		AcousticMix out;
		out.Gain = Apply_Tunnel_Muffle(base.Gain * bridge.Gain, muffle);
		out.Pitch = std::clamp(base.Pitch * bridge.Pitch * Tunnel_Muffle_Pitch(muffle), 0.60f, 1.50f);
		return out;
	}

	/// Alternating twin-lamp grade-crossing flash pulse (0..1) driven strictly by wall/render seconds.
	inline void Crossing_Pulse(double wall_seconds, bool active, float & lamp_a, float & lamp_b)
	{
		if (!active) {
			lamp_a = 0.0f;
			lamp_b = 0.0f;
			return;
		}
		// 1.15 Hz full twin-lamp cycle (~69 flashes/min), crisp incandescent rise and brief decay.
		double constexpr cycle_hz = 1.15;
		double phase = std::fmod(wall_seconds * cycle_hz, 1.0);
		if (phase < 0.0) {
			phase += 1.0;
		}
		auto envelope = [](double half_phase) -> float {
			if (half_phase < 0.0 || half_phase >= 0.5) {
				return 0.0f;
			}
			float const u = static_cast<float>(half_phase * 2.0);	// 0..1 across active half-cycle.
			if (u < 0.14f) {
				float const r = u / 0.14f;
				return r * r * (3.0f - 2.0f * r);
			}
			if (u < 0.72f) {
				return 1.0f;
			}
			float const d = (u - 0.72f) / 0.28f;
			float const s = 1.0f - std::clamp(d, 0.0f, 1.0f);
			return s * s;
		};
		lamp_a = envelope(phase);
		lamp_b = envelope(phase >= 0.5 ? (phase - 0.5) : -1.0);
	}

	/// Alternating twin-lamp 1.15 Hz flash pulse phase-locked to UrbanDirector's WarnStartFrame.
	inline void Crossing_Pulse_From_Warn_Frame(
		double game_seconds,
		uint32_t warn_start_frame,
		int ticks_per_sec,
		bool active,
		float & lamp_a,
		float & lamp_b)
	{
		if (!active) {
			lamp_a = 0.0f;
			lamp_b = 0.0f;
			return;
		}
		double const start_s = (ticks_per_sec > 0)
			? (static_cast<double>(warn_start_frame) / static_cast<double>(ticks_per_sec))
			: 0.0;
		double const elapsed_s = std::max(0.0, game_seconds - start_s);
		Crossing_Pulse(elapsed_s, true, lamp_a, lamp_b);
	}

	/// True when a moving locomotive at (loco_cx, loco_cy) heading along (dir_x, dir_y) is
	/// approaching (or occupying) the crossing at (cross_cx, cross_cy) within max_cells cells.
	inline bool Is_Approaching_Crossing(int loco_cx, int loco_cy, float dir_x, float dir_y, float speed01, int cross_cx, int cross_cy, int max_cells = CROSSING_APPROACH_CELLS)
	{
		if (speed01 <= 0.02f || max_cells <= 0) {
			return false;
		}
		int const dx = cross_cx - loco_cx;
		int const dy = cross_cy - loco_cy;
		int const dist_sq = dx * dx + dy * dy;
		if (dist_sq == 0) {
			return true;
		}
		if (dist_sq > max_cells * max_cells) {
			return false;
		}
		float const dir_len = std::sqrt(dir_x * dir_x + dir_y * dir_y);
		if (dir_len < 1.0e-4f) {
			return false;
		}
		float const dist = std::sqrt(static_cast<float>(dist_sq));
		float const cos_angle = (static_cast<float>(dx) * dir_x + static_cast<float>(dy) * dir_y) / (dist * dir_len);
		return cos_angle >= 0.45f;
	}

	/// True when an overlay ID is one of the curved monorail track pieces (OVERLAY_TRAIN_05..12).
	inline bool Is_Curve_Rail_Overlay(int overlay_id, int train05_id, int train12_id)
	{
		return overlay_id >= train05_id && overlay_id <= train12_id;
	}

	/// Deterministic presentation-only trigger for guide-rail contact spark puffs on curves and slopes.
	inline bool Spark_Should_Emit(uint32_t unit_id, uint32_t time_bucket, float speed01, bool on_curve, bool on_slope)
	{
		if ((!on_curve && !on_slope) || speed01 < SPARK_MIN_SPEED) {
			return false;
		}
		float const rate = std::clamp(0.18f + 0.34f * (speed01 - SPARK_MIN_SPEED) / (1.0f - SPARK_MIN_SPEED) + (on_slope ? 0.08f : 0.0f), 0.0f, 0.65f);
		return Visual_Hash(unit_id ^ (time_bucket * 0x9E3779B9u), 0x51A9u) < rate;
	}

	/// Deterministic presentation-only trigger for subtle locomotive vent exhaust wisps.
	inline bool Exhaust_Should_Emit(uint32_t unit_id, uint32_t time_bucket, float speed01)
	{
		if (speed01 < EXHAUST_MIN_SPEED) {
			return false;
		}
		float const rate = std::clamp(0.30f + 0.40f * speed01, 0.0f, 0.75f);
		return Visual_Hash(unit_id ^ (time_bucket * 0x85EBCA6Bu), 0x2E71u) < rate;
	}

	/// Presentation-only per-key and global rate-limiter for train horn, crossing bell, and brake cues.
	class EventLimiter {
	public:
		void Reset(void)
		{
			for (int i = 0; i < RAIL_EVENT_KIND_COUNT; ++i) {
				LastGlobal[i] = 0ULL;
				HasGlobal[i] = false;
				LastByKey[i].clear();
			}
		}

		bool Allow(RailEventKind kind, uint64_t key, uint64_t now_ms)
		{
			int const idx = static_cast<int>(kind);
			if (idx < 0 || idx >= RAIL_EVENT_KIND_COUNT) {
				return false;
			}
			uint64_t const key_cd = Key_Cooldown_Ms(kind);
			uint64_t const global_cd = Global_Cooldown_Ms(kind);

			if (HasGlobal[idx] && now_ms >= LastGlobal[idx] && (now_ms - LastGlobal[idx]) < global_cd) {
				return false;
			}
			auto it = LastByKey[idx].find(key);
			if (it != LastByKey[idx].end() && now_ms >= it->second && (now_ms - it->second) < key_cd) {
				return false;
			}
			if (LastByKey[idx].size() >= 256) {
				Prune(now_ms);
			}
			LastGlobal[idx] = now_ms;
			HasGlobal[idx] = true;
			LastByKey[idx][key] = now_ms;
			return true;
		}

		void Prune(uint64_t now_ms)
		{
			for (int i = 0; i < RAIL_EVENT_KIND_COUNT; ++i) {
				uint64_t const expire = Key_Cooldown_Ms(static_cast<RailEventKind>(i)) * 2ULL;
				for (auto it = LastByKey[i].begin(); it != LastByKey[i].end(); ) {
					if (now_ms < it->second || (now_ms - it->second) > expire) {
						it = LastByKey[i].erase(it);
					} else {
						++it;
					}
				}
			}
		}

		static constexpr uint64_t Key_Cooldown_Ms(RailEventKind kind)
		{
			switch (kind) {
				case RailEventKind::Horn:			return HORN_UNIT_COOLDOWN_MS;
				case RailEventKind::CrossingBell:	return CROSSING_BELL_CELL_COOLDOWN_MS;
				case RailEventKind::Brake:			return BRAKE_UNIT_COOLDOWN_MS;
				case RailEventKind::StationChime:	return STATION_CHIME_CELL_COOLDOWN_MS;
			}
			return HORN_UNIT_COOLDOWN_MS;
		}

		static constexpr uint64_t Global_Cooldown_Ms(RailEventKind kind)
		{
			switch (kind) {
				case RailEventKind::Horn:			return HORN_GLOBAL_COOLDOWN_MS;
				case RailEventKind::CrossingBell:	return CROSSING_BELL_GLOBAL_COOLDOWN_MS;
				case RailEventKind::Brake:			return BRAKE_GLOBAL_COOLDOWN_MS;
				case RailEventKind::StationChime:	return STATION_CHIME_GLOBAL_COOLDOWN_MS;
			}
			return HORN_GLOBAL_COOLDOWN_MS;
		}

	private:
		uint64_t LastGlobal[RAIL_EVENT_KIND_COUNT] = { 0ULL, 0ULL, 0ULL, 0ULL };
		bool HasGlobal[RAIL_EVENT_KIND_COUNT] = { false, false, false, false };
		std::unordered_map<uint64_t, uint64_t> LastByKey[RAIL_EVENT_KIND_COUNT];
	};

}
