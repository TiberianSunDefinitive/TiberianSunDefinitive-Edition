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
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

/*
 * Draw-time frame smoothing (docs/_triage/plan-sprite-frames.md, stage 0). Everything here is pure
 * presentation logic: it reads a simulation animation's stage, timer and rate and never writes them,
 * so saves, checksums and replays are untouched. The callers are anim.cpp (cross-fade of soft effects),
 * infantry.cpp (walk frame from distance travelled) and tactical.cpp / shaderfx.cpp (attached effects
 * following their host).
 */
namespace FrameSmooth
{
	// The 8-bit share the GPU fade-out pass carries, so the two passes of a cross-fade add up exactly.
	inline float Quantize_Share(float share)
	{
		float const clamped = std::clamp(share, 0.0f, 1.0f);
		return(float(int(clamped * 255.0f + 0.5f)) / 255.0f);
	}

	/*
	 * How far an animation has run from its current stage toward the next, 0..1. The simulation's timer
	 * counts a stage's ticks from rate - 1 down to 0 and alpha is the render position inside the tick. A
	 * disabled animation takes no render phase and stands where its timer stopped.
	 */
	inline float Blend_Share(int rate, int timer, float alpha, bool disabled, float strength = 1.0f)
	{
		if (rate <= 0) {
			return(0.0f);
		}
		float const r = float(rate);
		float const t = float(std::clamp(timer, 0, rate));
		float const run = disabled ? r - t : r - 1.0f - t + std::clamp(alpha, 0.0f, 1.0f);
		return(Quantize_Share(std::clamp(run / r, 0.0f, 1.0f) * std::clamp(strength, 0.0f, 1.0f)));
	}

	/*
	 * The stage the animation moves to after this one, or -1 when it ends. loop_start and loop_end are
	 * relative to the animation's first frame (LoopStart - Start, LoopEnd - Start); loops_on says the
	 * animation runs another loop after this one.
	 */
	inline int Next_Stage(int stage, int step, int stages, int loop_start, int loop_end, bool ping_pong, bool loops_on)
	{
		int next = stage + step;
		if (ping_pong) {
			if (next < 0 || next >= stages) {
				next = stage - step;
			}
			return((next < 0 || next >= stages) ? -1 : next);
		}
		if (next >= loop_end) {
			return(loops_on ? loop_start : -1);
		}
		return((next < 0) ? -1 : next);
	}

	/*
	 * Animations whose in-between frame is a soft cloud or glow and fades cleanly into the next one
	 * (smoke, steam, gas, flames, twinkles and lamps). Soldiers, vehicles, buildings and hard-edged
	 * effects are never listed: two of their frames laid over each other show both.
	 */
	inline char Fold_Case(char c)
	{
		return((c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c);
	}

	inline bool Same_Name(char const * a, char const * b)
	{
		if (a == nullptr || b == nullptr) {
			return(false);
		}
		while (*a != '\0' && *b != '\0') {
			if (Fold_Case(*a++) != Fold_Case(*b++)) {
				return(false);
			}
		}
		return(*a == *b);
	}

	inline bool Is_Soft_Anim(char const * name)
	{
		static char const * const soft[] = {
			"SMOKEY", "SMOKEY2", "SGRYSMK1", "SMOKLAND", "STEAMPUF",
			"XGRYMED1", "XGRYMED2", "XGRYSML1", "XGRYSML2",
			"GAFIRE_A", "GAFIRE_B", "GAFIRE_C",
			"TWINKLE1", "TWINKLE2", "TWINKLE3",
			"TWLT026", "TWLT036", "TWLT050", "TWLT070", "TWLT100",
		};
		for (char const * entry : soft) {
			if (Same_Name(name, entry)) {
				return(true);
			}
		}
		return(false);
	}

	/*
	 * Walk phase from distance travelled. The simulation steps a walk sequence on a timer; this follows the
	 * soldier's own movement instead, so the feet keep pace on a slope or in a slowed stride. The simulation's
	 * stage is only read: each time it wraps to its first frame the distance of the finished cycle becomes the
	 * stride estimate, and the drawn frame advances by distance from that wrap. Until one full cycle has been
	 * seen the time-based fraction is used.
	 */
	struct WalkTrack
	{
		double Travelled = 0.0;		// Distance accumulated over the track's life.
		double CycleStart = 0.0;	// Travelled at the last wrap of the simulation's stage.
		double Stride = 0.0;		// Distance per full cycle, 0 until measured.
		int LastStage = -1;
		bool Synced = false;	// A wrap has been seen, so CycleStart marks a true cycle start.
	};

	static constexpr double MIN_STRIDE = 8.0;	// Leptons: a cycle shorter than this is a stall, not a stride.

	inline void Walk_Advance(WalkTrack & track, double step, int stage)
	{
		track.Travelled += std::max(step, 0.0);
		if (track.LastStage < 0) {
			track.CycleStart = track.Travelled;
		} else if (stage != track.LastStage && stage < track.LastStage) {
			double const measured = track.Travelled - track.CycleStart;
			if (track.Synced && measured >= MIN_STRIDE) {
				track.Stride = (track.Stride > 0.0) ? 0.5 * (track.Stride + measured) : measured;
			}
			track.CycleStart = track.Travelled;
			track.Synced = true;
		}
		track.LastStage = stage;
	}

	// 0..just under 1: how far through the walk cycle the soldier is.
	inline float Walk_Fraction(WalkTrack const & track, float time_fraction)
	{
		if (track.Stride <= 0.0) {
			return(std::clamp(time_fraction, 0.0f, 0.9999f));
		}
		double const f = (track.Travelled - track.CycleStart) / track.Stride;
		return(float(std::clamp(f, 0.0, 0.9999)));
	}

	// The frame of a cycle of count frames at a cycle fraction.
	inline int Walk_Frame(float fraction, int count)
	{
		if (count <= 1) {
			return(0);
		}
		return(std::clamp(int(std::clamp(fraction, 0.0f, 0.9999f) * float(count)), 0, count - 1));
	}

	/*
	 * Sidecar frame pack (nothing ships one yet). One small file lists, per sprite sheet, how many in-between
	 * frames follow each simulation frame and where in the sheet they sit; a loader appends them to the sheet
	 * after its simulation frames, so the sheet stays the authority for size, offsets and selection.
	 *
	 *   header   char Magic[4] = "OTSF"; u16 Version = 1; u16 Count;                  (8 bytes, little endian)
	 *   entry    char Name[16] (animation or sheet name, zero padded, case-insensitive);
	 *            u16 SimFrames;   frames the simulation steps through (the stock sheet's own count)
	 *            u16 SubFrames;   in-betweens after each simulation frame (1 gives a half step)
	 *            u16 FirstExtra;  sheet index of the first in-between
	 *            u16 Reserved;    zero                                                 (24 bytes)
	 *
	 * The in-betweens of stage s are FirstExtra + s * SubFrames .. + SubFrames - 1. A draw-time lookup takes the
	 * animation, the stage and the fraction of the way to the next stage and answers the sheet index of the
	 * in-between that fraction falls in, or -1 for the stock frame.
	 */
	struct PackEntry
	{
		char Name[17] = {};
		int SimFrames = 0;
		int SubFrames = 0;
		int FirstExtra = 0;
	};

	class FramePack
	{
	public:
		static constexpr size_t HEADER_BYTES = 8;
		static constexpr size_t ENTRY_BYTES = 24;

		bool Parse(void const * data, size_t size)
		{
			Entries.clear();
			if (data == nullptr || size < HEADER_BYTES) {
				return(false);
			}
			uint8_t const * p = static_cast<uint8_t const *>(data);
			if (std::memcmp(p, "OTSF", 4) != 0 || Get16(p + 4) != 1) {
				return(false);
			}
			size_t const count = Get16(p + 6);
			if (size != HEADER_BYTES + count * ENTRY_BYTES) {
				return(false);
			}
			std::vector<PackEntry> parsed;
			for (size_t i = 0; i < count; ++i) {
				uint8_t const * e = p + HEADER_BYTES + i * ENTRY_BYTES;
				PackEntry entry;
				std::memcpy(entry.Name, e, 16);
				entry.Name[16] = '\0';
				entry.SimFrames = Get16(e + 16);
				entry.SubFrames = Get16(e + 18);
				entry.FirstExtra = Get16(e + 20);
				if (entry.Name[0] == '\0' || entry.SimFrames <= 0 || entry.SubFrames <= 0 || Get16(e + 22) != 0) {
					return(false);
				}
				parsed.push_back(entry);
			}
			Entries = parsed;
			return(true);
		}

		// Reads the file named; an absent or malformed file leaves the pack empty (nothing is drawn differently).
		bool Load_File(char const * path)
		{
			Entries.clear();
			std::FILE * file = (path != nullptr) ? std::fopen(path, "rb") : nullptr;
			if (file == nullptr) {
				return(false);
			}
			std::vector<uint8_t> bytes;
			uint8_t buffer[4096];
			size_t got;
			while ((got = std::fread(buffer, 1, sizeof(buffer), file)) > 0 && bytes.size() < (1u << 20)) {
				bytes.insert(bytes.end(), buffer, buffer + got);
			}
			std::fclose(file);
			return(Parse(bytes.data(), bytes.size()));
		}

		bool Empty(void) const { return(Entries.empty()); }

		int Lookup(char const * name, int stage, float fraction) const
		{
			for (PackEntry const & e : Entries) {
				if (!Same_Name(name, e.Name)) {
					continue;
				}
				if (stage < 0 || stage >= e.SimFrames) {
					return(-1);
				}
				int const slot = std::clamp(int(std::clamp(fraction, 0.0f, 0.9999f) * float(e.SubFrames + 1)), 0, e.SubFrames);
				return((slot == 0) ? -1 : e.FirstExtra + stage * e.SubFrames + (slot - 1));
			}
			return(-1);
		}

	private:
		static int Get16(uint8_t const * p) { return(int(p[0]) | (int(p[1]) << 8)); }

		std::vector<PackEntry> Entries;
	};

	inline FramePack & Active_Pack(void)
	{
		static FramePack pack;
		return(pack);
	}

	// The draw-time hook: the sheet index of an in-between for this animation and phase, or -1 (always, until a pack is loaded).
	inline int Extra_Frame(char const * name, int stage, float fraction)
	{
		FramePack const & pack = Active_Pack();
		return(pack.Empty() ? -1 : pack.Lookup(name, stage, fraction));
	}
}
