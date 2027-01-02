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

// Presentation-only interference and playback calculator for city screens (ScreenNoise=yes) and
// neon signage (NeonFlicker=yes): calm-night micro-life, fast render-only Tokyo neon/LED loop
// playback, and Ion Storm / Ion Cannon / EMP sputter.
// Pure function of read-only state; never touches simulation state or RNG.
namespace SignInterference
{
	constexpr int MODE_SCREEN_NOISE = 0;
	constexpr int MODE_NEON_FLICKER = 1;

	constexpr int ION_LEVEL_START = 160;
	constexpr int ION_LEVEL_FULL = 1024;
	constexpr float ION_BLAST_RADIUS_CELLS = 18.0f;
	constexpr float EMP_EDGE_CELLS = 3.0f;

	struct Inputs
	{
		bool IonStormActive = false;
		int IonLevel = 0;                  // IonStormClass::Weather_Ion_Level(), 0..1024
		float IonBlastDistCells = 9999.0f; // Distance to nearest active IonBlastClass in cells
		int BuildingStunFrames = 0;        // owner->StunDuration (>0 under EMP stun)
		float EmpDistCells = 9999.0f;      // Distance to nearest active EMPulseClass center in cells
		float EmpSpreadCells = 0.0f;       // Spread radius of that EMPulseClass in cells
		float NightLevel = 0.0f;           // 0..1 night darkness for calm-weather IdleLive micro-life
		bool Powered = true;               // True when structure signage has active power
	};

	struct State
	{
		float Strength = 0.0f;             // 0..1 total interference strength
		bool IsEmp = false;                // true if EMP stun or active EMP pulse dominates
		float IdleLive = 0.0f;             // 0..1 calm-night baseline micro-life (AC hum + rare tube micro-wink)
	};

	constexpr State Evaluate(Inputs const & in)
	{
		float ion_s = 0.0f;
		if (in.IonStormActive) {
			ion_s = 0.88f;
		} else if (in.IonLevel > ION_LEVEL_START) {
			float const t = static_cast<float>(in.IonLevel - ION_LEVEL_START)
				/ static_cast<float>(ION_LEVEL_FULL - ION_LEVEL_START);
			ion_s = 0.22f + 0.64f * std::clamp(t, 0.0f, 1.0f);
		}

		if (in.IonBlastDistCells < ION_BLAST_RADIUS_CELLS) {
			float const near_b = 1.0f - std::clamp(in.IonBlastDistCells / ION_BLAST_RADIUS_CELLS, 0.0f, 1.0f);
			ion_s = std::max(ion_s, 0.35f + 0.65f * near_b);
		}

		float emp_s = 0.0f;
		if (in.BuildingStunFrames > 0) {
			emp_s = 1.0f;
		} else if (in.EmpSpreadCells > 0.0f) {
			float const outer = in.EmpSpreadCells + EMP_EDGE_CELLS;
			if (in.EmpDistCells <= in.EmpSpreadCells) {
				emp_s = 0.96f;
			} else if (in.EmpDistCells < outer) {
				float const edge = 1.0f - (in.EmpDistCells - in.EmpSpreadCells) / EMP_EDGE_CELLS;
				emp_s = 0.35f + 0.60f * std::clamp(edge, 0.0f, 1.0f);
			}
		}

		State out;
		out.Strength = std::clamp(std::max(ion_s, emp_s), 0.0f, 1.0f);
		out.IsEmp = emp_s > 0.0f && emp_s >= ion_s;
		if (in.Powered && in.BuildingStunFrames <= 0 && in.NightLevel > 0.05f) {
			out.IdleLive = std::clamp((in.NightLevel - 0.05f) / 0.40f, 0.0f, 1.0f);
		}
		return out;
	}

	constexpr bool Should_Tag(State const & st)
	{
		return st.Strength > 0.01f || st.IdleLive > 0.01f;
	}

	// Packs strength (0..1), EMP flag (+2), and ReduceFlashes flag (+4) into p1 of GPU_FX_SIGN_FX.
	constexpr float Pack_Param(State const & st, bool reduce_flashes)
	{
		return std::clamp(st.Strength, 0.0f, 1.0f)
			+ (st.IsEmp ? 2.0f : 0.0f)
			+ (reduce_flashes ? 4.0f : 0.0f);
	}

	// Deterministic 0..1 seed matching spritefx.cpp Hash01(cell.X * 17 + (id_salt & 255), cell.Y * 31 + ((id_salt >> 8) & 255)).
	constexpr float Seed01(int cell_x, int cell_y, int id_salt)
	{
		uint32_t const a = static_cast<uint32_t>(cell_x * 17 + (id_salt & 255));
		uint32_t const b = static_cast<uint32_t>(cell_y * 31 + ((id_salt >> 8) & 255));
		uint32_t h = a * 73856093u ^ b * 19349663u ^ 0x9E3779B9u;
		h ^= h >> 15;
		h *= 0x85EBCA6Bu;
		h ^= h >> 13;
		h *= 0xC2B2AE35u;
		h ^= h >> 16;
		return static_cast<float>(h & 0xFFFFFFu) / static_cast<float>(0x1000000);
	}

	// Deterministic integer mix of owner/type ID and world coordinates (render-only; no pointers or RNG).
	constexpr uint32_t Instance_Hash(int owner_id, int class_id, int coord_x, int coord_y, int coord_z)
	{
		uint32_t const a = static_cast<uint32_t>(owner_id) * 2654435761u ^ static_cast<uint32_t>(class_id) * 2246822519u;
		uint32_t const b = static_cast<uint32_t>(coord_x) * 73856093u ^ static_cast<uint32_t>(coord_y) * 19349663u ^ static_cast<uint32_t>(coord_z) * 83492791u;
		uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
		h ^= h >> 16;
		h *= 0x85EBCA6Bu;
		h ^= h >> 13;
		h *= 0xC2B2AE35u;
		h ^= h >> 16;
		return h;
	}

	struct LoopBounds
	{
		int First = 0;
		int Last = 0;
	};

	// Unclamped absolute [First, Last) frame bounds matching AnimClass::AI (anim.cpp:1801, 1818):
	// LoopStart and LoopEnd are already absolute frame indices when LoopEnd > LoopStart; otherwise
	// non-looped Stages is relative to Start.
	constexpr LoopBounds Raw_Loop_Bounds(int start, int stages, int loop_start, int loop_end)
	{
		if (loop_end > loop_start) {
			return LoopBounds{ loop_start, loop_end };
		}
		return LoopBounds{ start, (stages > 0) ? (start + stages) : 0 };
	}

	// Clamps raw or HD-replacement [raw_first, raw_last) bounds safely into [0, frame_count].
	constexpr LoopBounds Clamp_Loop_Bounds(int raw_first, int raw_last, int frame_count)
	{
		int const total = std::max(0, frame_count);
		int const first = std::clamp(raw_first, 0, total);
		int const end = (raw_last > raw_first) ? raw_last : ((raw_last == 0 && raw_first < total) ? total : first);
		int const last = std::clamp(end, first, total);
		return LoopBounds{ first, last };
	}

	// Resolves absolute [First, Last) playback bounds with optional HD replacement override and clamping.
	constexpr LoopBounds Resolve_Loop_Bounds(int start, int stages, int loop_start, int loop_end, int frame_count,
		bool hd_override = false, int hd_first = 0, int hd_last = 0)
	{
		LoopBounds const raw = (hd_override && hd_last > hd_first)
			? LoopBounds{ hd_first, hd_last }
			: Raw_Loop_Bounds(start, stages, loop_start, loop_end);
		return Clamp_Loop_Bounds(raw.First, raw.Last, frame_count);
	}

	struct Playback
	{
		bool Active = false;
		int Frame = 0;
		int NextFrame = -1;
		float Mix = 0.0f;
	};

	// Presentation-only billboard cadence: holds each ad/slide comfortably (~5-11 s across 4-6 frame spots)
	// with a brief dissolve at the end of each frame hold instead of racing at 15-20 FPS.
	constexpr double SCREEN_FPS_MIN = 0.55;
	constexpr double SCREEN_FPS_RANGE = 0.20;
	constexpr double SCREEN_REDUCED_FPS_SCALE = 0.50;
	constexpr double SCREEN_HOLD_SHARE = 0.82;

	// Render-only Tokyo neon & billboard playback:
	// - IsNeonFlicker (without IsScreenNoise): held steadily on first_frame (no scanning/chasing LED animation),
	//   regardless of reduce_flashes so high INI Rate=640 never restarts scanning.
	// - IsScreenNoise: calm advertising cadence (0.55..0.75 FPS, halved and stepped under reduce_flashes so
	//   INI Rate=448 never races); holds each frame crisply and blends briefly across the final 18% of the hold.
	inline Playback Evaluate_Playback(bool is_neon, bool is_screen, bool powered, int first_frame, int last_frame,
		double game_seconds, uint32_t instance_hash, bool reduce_flashes = false)
	{
		Playback out{};
		int const frames = last_frame - first_frame;
		if (!powered || (!is_neon && !is_screen) || frames < 3 || first_frame < 0) {
			return out;
		}
		if (is_neon && !is_screen) {
			out.Active = true;
			out.Frame = first_frame;
			return out;
		}
		double const phase = static_cast<double>(instance_hash & 1023u) / 1024.0;
		double const hash_rate = static_cast<double>((instance_hash >> 10) & 1023u) / 1023.0;
		double const sec = std::max(0.0, game_seconds);
		double const base_fps = SCREEN_FPS_MIN + SCREEN_FPS_RANGE * hash_rate;
		double const fps = reduce_flashes ? (base_fps * SCREEN_REDUCED_FPS_SCALE) : base_fps;
		double const span = static_cast<double>(frames);
		double wrapped = std::fmod(sec * fps + phase * span, span);
		if (wrapped < 0.0) {
			wrapped += span;
		}
		int const rel_stage = std::clamp(static_cast<int>(std::floor(wrapped)), 0, frames - 1);
		out.Active = true;
		out.Frame = first_frame + rel_stage;
		if (!reduce_flashes) {
			double const frac = wrapped - std::floor(wrapped);
			if (frac > SCREEN_HOLD_SHARE) {
				out.NextFrame = first_frame + ((rel_stage + 1) % frames);
				out.Mix = std::clamp(static_cast<float>((frac - SCREEN_HOLD_SHARE) / (1.0 - SCREEN_HOLD_SHARE)), 0.0f, 1.0f);
			}
		}
		return out;
	}
}
