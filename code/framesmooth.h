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
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

/*
 * Draw-time frame smoothing (docs/_triage/plan-sprite-frames.md, stage 0). Everything here is pure
 * presentation logic: it reads a simulation animation's stage, timer and rate and never writes them,
 * so saves, checksums and replays are untouched. The callers are anim.cpp (cross-fade of soft effects),
 * infantry.cpp and unit.cpp (walk frame from distance travelled) and tactical.cpp / shaderfx.cpp (attached
 * effects following their host).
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
	 * The stage the animation stood on before this one, or -1 when that cannot be known from the stage alone:
	 * before the first stage, and across a loop's wrap (the first pass may have come from outside the loop).
	 */
	inline int Prev_Stage(int stage, int step, int stages, int loop_start, int loop_end, bool ping_pong)
	{
		if (step == 0 || stage < 0 || stage >= stages) {
			return(-1);
		}
		int prev = stage - step;
		if (ping_pong) {
			if (prev < 0 || prev >= stages) {
				prev = stage + step;
			}
		} else if (step > 0 && stage == loop_start && loop_end > loop_start) {
			return(-1);
		}
		return((prev < 0 || prev >= stages) ? -1 : prev);
	}

	/*
	 * Where the drawn picture lies inside an animation's stages when it is drawn behind ticks behind the latest
	 * tick (RenderInterp::Behind). The stage, timer and rate are those of the latest tick. Back is how many
	 * stages before the current one the picture falls in (0 at slow game speeds, where it never lags a whole
	 * tick); the share is how far that stage has run toward the one after it, 0..1. Behind 1 - alpha gives
	 * Blend_Share's value. A disabled animation takes no render phase.
	 */
	struct FadePhase
	{
		int Back = 0;
		float Share = 0.0f;
	};

	inline FadePhase Fade_Phase(int rate, int timer, double behind, bool disabled, float strength = 1.0f)
	{
		FadePhase phase;
		if (rate <= 0) {
			return(phase);
		}
		double const r = double(rate);
		double const t = double(std::clamp(timer, 0, rate));
		double run = disabled ? r - t : r - t - std::max(behind, 0.0);
		if (run < 0.0) {
			phase.Back = int(std::ceil(-run / r - 1.0e-9));
			run += double(phase.Back) * r;
		}
		phase.Share = Quantize_Share(float(std::clamp(run / r, 0.0, 1.0)) * std::clamp(strength, 0.0f, 1.0f));
		return(phase);
	}

	/*
	 * Animations whose in-between frame is a soft cloud or glow and fades cleanly into the next one, and the
	 * first stage from which that holds. Whole soft anims (smoke, steam, gas, flames, twinkles and lamps) start
	 * at 0. An explosion fades only in its tail, after the hard flash has broken up into smoke or dust; dust
	 * plumes, rings and water spray fade from where their shape stops being a sharp edge. Soldiers, vehicles,
	 * buildings, debris and the flash of an explosion are never listed: two of their frames laid over each other
	 * show both. Chosen by looking at every frame (shots-fixes-1300/smooth-1304, candidate sheets).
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

	struct SoftAnim
	{
		char const * Name;
		int From;	// First stage (relative to the animation's first frame) that fades into the next.
	};

	inline int Soft_Anim_From(char const * name)
	{
		static SoftAnim const soft[] = {
			// Smoke, steam, gas, flames, twinkles and lamps: the whole animation.
			{"SMOKEY", 0}, {"SMOKEY2", 0}, {"SGRYSMK1", 0}, {"SMOKLAND", 0}, {"STEAMPUF", 0},
			{"XGRYMED1", 0}, {"XGRYMED2", 0}, {"XGRYSML1", 0}, {"XGRYSML2", 0},
			{"GAFIRE_A", 0}, {"GAFIRE_B", 0}, {"GAFIRE_C", 0},
			{"TWINKLE1", 0}, {"TWINKLE2", 0}, {"TWINKLE3", 0},
			{"TWLT026", 0}, {"TWLT036", 0}, {"TWLT050", 0}, {"TWLT070", 0}, {"TWLT100", 0},
			// Explosion tails: the fireball has broken into drifting smoke and embers.
			{"EXPLOSML", 5}, {"EXPLOMED", 7}, {"EXPLOLRG", 10},
			{"S_BANG16", 4}, {"S_BANG24", 4}, {"S_BANG34", 4}, {"S_BANG48", 4},
			{"S_BRNL20", 5}, {"S_BRNL30", 5}, {"S_BRNL40", 5}, {"S_BRNL58", 5},
			{"S_CLSN16", 13}, {"S_CLSN22", 13}, {"S_CLSN30", 13}, {"S_CLSN42", 13}, {"S_CLSN58", 13},
			{"S_TUMU22", 1}, {"S_TUMU30", 1}, {"S_TUMU42", 1}, {"S_TUMU60", 1},
			// Dust plumes and rings, and the falling spray of water explosions.
			{"DIRTEXPL", 3}, {"DIG", 0}, {"PODRING", 0},
			{"CLDRNGSM", 0}, {"CLDRNGMD", 0}, {"CLDRNGL1", 0}, {"CLDRNGL2", 0},
			{"H2O_EXP1", 7}, {"H2O_EXP2", 7}, {"H2O_EXP3", 7},
		};
		for (SoftAnim const & entry : soft) {
			if (Same_Name(name, entry.Name)) {
				return(entry.From);
			}
		}
		return(-1);
	}

	inline bool Is_Soft_Anim(char const * name)
	{
		return(Soft_Anim_From(name) == 0);
	}

	// Does the stage (relative to the first frame) of this animation fade into the next one?
	inline bool Is_Soft_Stage(char const * name, int stage)
	{
		int const from = Soft_Anim_From(name);
		return(from >= 0 && stage >= from);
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
	 * Walk phase of a sprite walker (Titan, Wolverine and the like) from distance travelled. The simulation's walk
	 * counter steps once every WalkRate ticks while the unit moves or turns, whatever its speed, so the feet skate
	 * on slow ground and while the unit speeds up. This measures the ground covered per counter step over whole
	 * cycles, each tick's distance divided by the unit's own speed boost (Stride_Boost), keeps the longest (the
	 * type's nominal step), and moves the drawn phase by the distance the unit is drawn to move divided by that
	 * step. A boosted walker therefore measures the same step as a plain one and moves its legs faster, not with
	 * longer strides. Until a step is known, and while the unit turns, the phase follows the counter. The counter
	 * is only read.
	 */
	struct StrideTrack
	{
		double Phase = 0.0;			// Drawn position in the cycle, in counter steps; may be negative.
		double StepLength = 0.0;	// Leptons per counter step at full speed, 0 until measured.
		double WindowDistance = 0.0;
		int WindowSteps = -1;		// Counter steps in the open measuring window, -1 while it waits for a step.
		int LastCounter = 0;
		bool Moving = false;
	};

	static constexpr double MIN_STEP_LENGTH = 1.0;	// Leptons: a shorter measured step is a stall, not a stride.

	/*
	 * How much faster than its type's nominal pace a unit moves: the house's ground speed bias, the speed crate's
	 * bias, the veteran speed factor (1 without the ability) and the throttle above 1 (the Drive locomotor puts the
	 * downhill bonus there). These all lengthen the ground covered per counter step without lengthening the stride.
	 * A throttle below 1 (rough ground, damage, speeding up) is not divided out: those slower samples never become
	 * the longest, and dividing by a small, still-changing throttle would overstate the step. Never below a tiny
	 * positive value.
	 */
	inline double Stride_Boost(double house_bias, double crate_bias, double veteran, double throttle)
	{
		double const positive = 1.0e-3;
		double const boost = std::max(house_bias, positive) * std::max(crate_bias, positive) * std::max(veteran, positive) * std::max(throttle, 1.0);
		return(std::isfinite(boost) ? std::max(boost, positive) : 1.0);
	}

	// The walker starts to move showing frame; the measuring window waits for the counter's next step.
	inline void Stride_Start(StrideTrack & track, int counter, int frame)
	{
		track.Phase = double(frame);
		track.LastCounter = counter;
		track.WindowDistance = 0.0;
		track.WindowSteps = -1;
		track.Moving = true;
	}

	/*
	 * One drawn frame of a moving walker. sim_step is how far the simulation position moved since the last call,
	 * drawn_step how far the drawn (interpolated) position moved; cycle is the walk frame count; boost is the unit's
	 * Stride_Boost over that move (the caller passes the larger of its value now and at the last call, so a sample
	 * is never overstated when the boost changes in between). Reversing and turning do not measure: the reverse
	 * counter runs at its own beat.
	 */
	inline void Stride_Advance(StrideTrack & track, int counter, double sim_step, double drawn_step, bool reverse, bool turning, int cycle, double boost = 1.0)
	{
		int const steps = counter - track.LastCounter;
		track.LastCounter = counter;
		if (reverse || turning || steps < 0) {
			track.WindowSteps = -1;
		} else if (track.WindowSteps < 0) {
			if (steps > 0) {
				track.WindowSteps = 0;
				track.WindowDistance = 0.0;
			}
		} else {
			track.WindowDistance += std::max(sim_step, 0.0) / std::max(boost, 1.0e-3);
			track.WindowSteps += steps;
			if (track.WindowSteps >= std::max(cycle, 1)) {
				double const measured = track.WindowDistance / double(track.WindowSteps);
				if (measured >= MIN_STEP_LENGTH) {
					track.StepLength = std::max(track.StepLength, measured);
				}
				track.WindowSteps = 0;
				track.WindowDistance = 0.0;
			}
		}
		if (track.StepLength <= 0.0 || turning) {
			track.Phase += double(steps);
		} else {
			double const advance = std::max(drawn_step, 0.0) / track.StepLength;
			track.Phase += reverse ? -advance : advance;
		}
	}

	// The walk frame to draw, 0..cycle-1.
	inline int Stride_Frame(StrideTrack const & track, int cycle)
	{
		if (cycle <= 1) {
			return(0);
		}
		double const wrapped = track.Phase - std::floor(track.Phase / double(cycle)) * double(cycle);
		return(std::clamp(int(wrapped), 0, cycle - 1));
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

	/*
	 * Presentation clock (owner: "Does not matter what speed I play, I want the same results"). Picks, once per
	 * drawn frame, the moment of the simulation the picture shows, in ticks: Pos runs between Latest - 1 and
	 * Latest while frames come faster than ticks (the slow speeds, as before) and up to PRESENT_MAX_BEHIND ticks
	 * back while ticks come faster than frames (Fastest at 3840x2160: a frame takes longer than the 7.1 ms tick,
	 * so one frame shows one tick and the next two). There it moves at the measured tick rate and is steered
	 * gently toward a lag that covers the uneven arrival of ticks, so every frame advances the picture by the
	 * same share of a tick. It never runs backwards and never passes the latest tick. Pure render logic; the
	 * simulation never reads it. Times are milliseconds.
	 */
	static constexpr int PRESENT_HISTORY = 8;					// Ticks of positions RenderInterp keeps per object.
	static constexpr double PRESENT_MAX_BEHIND = 5.0;		// PRESENT_HISTORY minus the three a spline needs.

	struct PresentClock
	{
		double Pos = 0.0;			// The tick the picture shows; fractional.
		double Period = 0.0;		// Measured milliseconds between ticks.
		double Advance = 0.0;		// Ticks that arrive per drawn frame, averaged.
		double LatestStart = 0.0;	// When the latest tick started.
		double LastFrame = 0.0;
		long long Latest = 0;		// The latest tick captured.
		long long FrameLatest = 0;	// Latest at the previous drawn frame.
		bool Valid = false;
		bool Framed = false;
	};

	// A tick has run. index counts ticks; snap means the run did not follow on (a load, a restart).
	inline void Present_Capture(PresentClock & clock, long long index, double tick_start, double tick_ms, bool snap)
	{
		if (tick_ms <= 0.0) {
			clock.Valid = false;
			return;
		}
		if (snap || !clock.Valid || index != clock.Latest + 1) {
			clock = PresentClock();
			clock.Valid = true;
			clock.Latest = index;
			clock.FrameLatest = index;
			clock.Pos = double(index);
			clock.Period = tick_ms;
			clock.LatestStart = tick_start;
			return;
		}
		double const interval = tick_start - clock.LatestStart;
		if (interval >= 0.0 && interval < 250.0) {
			// Ticks that run back to back after a slow frame average out with the slow one.
			clock.Period += (std::clamp(interval, 0.0, 4.0 * tick_ms) - clock.Period) * 0.05;
		}
		// Not below a twentieth of the nominal tick: a benchmark runs ticks back to back, far faster than nominal.
		clock.Period = std::clamp(clock.Period, std::max(0.5, 0.05 * tick_ms), 4.0 * tick_ms);
		clock.Latest = index;
		clock.LatestStart = tick_start;
	}

	// A frame is about to be drawn at now. Returns how many ticks the picture lies behind the latest tick.
	inline double Present_Frame(PresentClock & clock, double now)
	{
		if (!clock.Valid) {
			return(0.0);
		}
		double const latest = double(clock.Latest);
		double const period = std::max(clock.Period, 0.1);
		double const dt = clock.Framed ? std::clamp(now - clock.LastFrame, 0.0, 100.0) : 0.0;
		if (clock.Framed && dt > 0.0) {
			double const arrived = double(clock.Latest - clock.FrameLatest);
			clock.Advance += (std::clamp(arrived, 0.0, 8.0) - clock.Advance) * 0.2;
		}
		clock.Framed = true;
		clock.LastFrame = now;
		clock.FrameLatest = clock.Latest;

		// Where the old rule put the picture: the tick before the latest plus the time since the latest started.
		double const since = now - clock.LatestStart;
		bool const idle = since > 3.0 * period + 50.0;	// Paused or held: settle on the latest tick.
		double const reach = idle ? latest : latest - 1.0 + std::clamp(since / period, 0.0, 1.0);
		// Frames slower than ticks: hold back by about the ticks one frame brings, so the next frame's ticks are in.
		double const extra = idle ? 0.0 : std::clamp(clock.Advance - 0.5, 0.0, PRESENT_MAX_BEHIND - 1.0);
		double const target = reach - extra;

		double next = clock.Pos + dt / period;
		next += (target - next) * std::clamp(dt / 60.0, 0.0, 1.0);
		next = std::clamp(next, clock.Pos, latest);
		if (latest - next > PRESENT_MAX_BEHIND) {
			next = std::max(target, latest - PRESENT_MAX_BEHIND);
		}
		clock.Pos = next;
		return(latest - next);
	}
}
