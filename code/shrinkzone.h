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
#include <cstdlib>
#include <cstring>
#include <vector>

#include "mapbounds.h"

/*
 * The Sole Survivor shrinking zone: the pure logic, free of engine types so that it can be tested
 * alone (tests/shrinkzone). The engine side is shrinkzone.cpp.
 *
 * Everything here is integer arithmetic on leptons (256 to a cell), so every machine computes the
 * same zone on the same frame. A zone is a circle in cell space: a circle in cell space is the
 * natural 2:1 ellipse on the isometric ground, containment is one exact 64-bit compare, and two
 * nested circles stay nested when their centres and radii are interpolated linearly (a circle
 * between them lies inside the first and contains the second).
 *
 * Times are in seconds in the settings and in simulation frames in the state. A match setting
 * second is FramesPerSecond frames, sampled once when the zone starts.
 */

namespace ShrinkZone
{
	constexpr int MAX_PHASES = 12;				// Shrinks, not counting the final collapse.
	constexpr int LEPTONS_PER_CELL = 256;

	struct Circle
	{
		int X = 0;				// Centre, leptons.
		int Y = 0;
		int R = 0;				// Radius, leptons. Zero or less is an empty zone.

		bool operator == (Circle const & other) const { return(X == other.X && Y == other.Y && R == other.R); }
		bool operator != (Circle const & other) const { return(!(*this == other)); }
	};

	/// Integer square root, rounded down.
	inline std::int64_t Isqrt(std::int64_t value)
	{
		if (value <= 0) {
			return(0);
		}
		std::int64_t root = 0;
		std::int64_t bit = std::int64_t(1) << 62;
		while (bit > value) {
			bit >>= 2;
		}
		while (bit != 0) {
			if (value >= root + bit) {
				value -= root + bit;
				root = (root >> 1) + bit;
			} else {
				root >>= 1;
			}
			bit >>= 2;
		}
		return(root);
	}

	/// Is the point (leptons) inside or on the circle? An empty circle holds nothing.
	inline bool Contains(Circle const & circle, int x, int y)
	{
		if (circle.R <= 0) {
			return(false);
		}
		std::int64_t const dx = std::int64_t(x) - circle.X;
		std::int64_t const dy = std::int64_t(y) - circle.Y;
		return(dx * dx + dy * dy <= std::int64_t(circle.R) * circle.R);
	}

	/// Does the outer circle hold the whole of the inner one?
	inline bool Nested(Circle const & inner, Circle const & outer)
	{
		std::int64_t const dx = std::int64_t(inner.X) - outer.X;
		std::int64_t const dy = std::int64_t(inner.Y) - outer.Y;
		return(Isqrt(dx * dx + dy * dy) + inner.R <= std::int64_t(outer.R));
	}

	/// The circle num/den of the way from a to b (num 0 to den). Exact at both ends.
	inline Circle Lerp(Circle const & a, Circle const & b, std::int64_t num, std::int64_t den)
	{
		if (den <= 0 || num >= den) {
			return(b);
		}
		if (num <= 0) {
			return(a);
		}
		Circle c;
		c.X = int(a.X + (std::int64_t(b.X) - a.X) * num / den);
		c.Y = int(a.Y + (std::int64_t(b.Y) - a.Y) * num / den);
		c.R = int(a.R + (std::int64_t(b.R) - a.R) * num / den);
		return(c);
	}

	/*
	 * The first zone: the circle through the corners of the play area, so that every playable cell is
	 * inside it. The play area is a rectangle rotated 45 degrees in cell space (a pixel rectangle on
	 * the isometric screen, MapBounds::Play_Area), which this circle circumscribes.
	 */
	inline Circle Whole_Map(int play_width, int local_x, int local_y, int local_width, int local_height)
	{
		MapBounds::Box const box = MapBounds::Play_Area(play_width, local_x, local_y, local_width, local_height);
		// Screen x = 24 (x - y) and screen y = 12 (x + y) in cells, so x = (2 py + px) / 48 and y = (2 py - px) / 48.
		std::int64_t const px = std::int64_t(box.X) * 2 + box.Width;				// Twice the centre.
		std::int64_t const py = std::int64_t(box.Y) * 2 + box.Height;
		Circle c;
		c.X = int((2 * py + px) * LEPTONS_PER_CELL / 96);
		c.Y = int((2 * py - px) * LEPTONS_PER_CELL / 96);
		// Half extents along the two cell diagonals, in leptons: u = x + y from the height, v = x - y from the width.
		std::int64_t const half_u = std::int64_t(box.Height) * LEPTONS_PER_CELL / 24;
		std::int64_t const half_v = std::int64_t(box.Width) * LEPTONS_PER_CELL / 48;
		// Distance along a diagonal is the extent over the square root of two.
		c.R = int(Isqrt((half_u * half_u + half_v * half_v) / 2)) + LEPTONS_PER_CELL / 2;
		return(c);
	}

	/// Expands a circle's radius just enough to contain (x, y) in leptons; leaves it untouched if already inside.
	inline void Include_Point(Circle & circle, int x, int y)
	{
		if (Contains(circle, x, y)) {
			return;
		}
		std::int64_t const dx = std::int64_t(x) - circle.X;
		std::int64_t const dy = std::int64_t(y) - circle.Y;
		std::int64_t const d2 = dx * dx + dy * dy;
		std::int64_t r = Isqrt(d2);
		if (r * r < d2) {
			r++;
		}
		if (r > circle.R) {
			circle.R = int(r);
		}
	}

	// ---- Settings ----------------------------------------------------------------------------------------

	struct Config
	{
		bool Enabled = false;				// ShrinkingZone=
		bool Preset = true;					// Scale the times to the map and the players.
		int Phases = 7;						// Shrinks before the final collapse.
		int Wait[MAX_PHASES + 1] = { 120, 60, 55, 50, 45, 40, 35, 30, 30, 30, 30, 30, 30 };			// Seconds a stage waits; [0] is the first wait.
		int Shrink[MAX_PHASES + 1] = { 45, 45, 40, 40, 35, 35, 30, 25, 30, 30, 30, 30, 30 };		// Seconds the boundary takes to move; the last stage is the collapse.
		int Size[MAX_PHASES + 1] = { 78, 72, 68, 64, 62, 60, 55, 0, 0, 0, 0, 0, 0 };				// The next zone's radius, percent of the previous; the collapse is nothing.
		int Kill[MAX_PHASES + 1] = { 40, 35, 30, 25, 20, 15, 12, 10, 10, 10, 10, 10, 10 };			// Seconds outside before an object is destroyed.
		int Damage[MAX_PHASES + 1] = { 1, 2, 3, 4, 6, 8, 12, 16, 25, 25, 25, 25, 25 };				// Percent of its full health an object outside loses each second.
		int Recovery = 3;					// Seconds inside before the outside time is cleared.
		int MinRadius = 5;					// Cells: no zone before the collapse is smaller.
		int MinLand = 12;					// Cells of the starting ground a new zone must hold.
		char Warhead[32] = "Super";			// Warhead of the damage.
	};

	/// Fixes the values into their limits, so a bad file cannot make an endless or empty match.
	inline void Clamp(Config & c)
	{
		c.Phases = std::clamp(c.Phases, 1, MAX_PHASES);
		for (int i = 0; i <= MAX_PHASES; i++) {
			c.Wait[i] = std::clamp(c.Wait[i], 1, 600);
			c.Shrink[i] = std::clamp(c.Shrink[i], 1, 600);
			c.Size[i] = std::clamp(c.Size[i], 20, 95);
			c.Kill[i] = std::clamp(c.Kill[i], 1, 300);
			c.Damage[i] = std::clamp(c.Damage[i], 0, 100);
		}
		c.Size[c.Phases] = 0;
		c.Recovery = std::clamp(c.Recovery, 0, 30);
		c.MinRadius = std::clamp(c.MinRadius, 1, 40);
		c.MinLand = std::clamp(c.MinLand, 0, 400);
	}

	/// Reads a comma or space separated list of whole numbers into out[0..max); a list shorter than the
	/// stages leaves the rest as they were, and a last given value is repeated by Fill_Rest. Returns the count.
	inline int Parse_List(char const * text, int * out, int max)
	{
		int count = 0;
		char const * p = text;
		while (p != nullptr && *p != '\0' && count < max) {
			while (*p == ',' || *p == ' ' || *p == '\t') p++;
			if (*p == '\0') break;
			char * end = nullptr;
			long const value = std::strtol(p, &end, 10);
			if (end == p) break;
			out[count++] = int(value);
			p = end;
		}
		return(count);
	}

	/// A digest of every value, for the match hash: machines whose files read differently must not play together.
	inline unsigned Digest(Config const & c)
	{
		unsigned hash = 2166136261u;
		auto mix = [&](unsigned value) { hash ^= value; hash *= 16777619u; hash ^= hash >> 15; };
		mix(c.Enabled ? 1u : 0u);
		mix(c.Preset ? 1u : 0u);
		mix(unsigned(c.Phases));
		for (int i = 0; i <= MAX_PHASES; i++) {
			mix(unsigned(c.Wait[i]));
			mix(unsigned(c.Shrink[i]));
			mix(unsigned(c.Size[i]));
			mix(unsigned(c.Kill[i]));
			mix(unsigned(c.Damage[i]));
		}
		mix(unsigned(c.Recovery));
		mix(unsigned(c.MinRadius));
		mix(unsigned(c.MinLand));
		for (char const * w = c.Warhead; *w != '\0'; w++) mix(unsigned(static_cast<unsigned char>(*w)));
		return(hash);
	}

	// ---- The preset --------------------------------------------------------------------------------------

	/*
	 * The preset scales every wait and shrink time by one factor (percent) from the size of the map and the
	 * number of players: the square root of the radius of the first circle against a 100 cell map, and
	 * 4 percent per player either side of four. Kill and damage settings are not scaled: a unit outside is
	 * as fragile on every map.
	 */
	inline int Isqrt_Int(int value) { return(int(Isqrt(value))); }

	inline int Time_Scale_Percent(int radius_cells, int players)
	{
		int const size_part = Isqrt_Int(std::max(radius_cells, 1) * 100);			// 100 at a radius of 100 cells.
		int const player_part = std::clamp(100 + (players - 4) * 4, 88, 120);
		return(std::clamp(size_part * player_part / 100, 50, 200));
	}

	inline int Scaled_Frames(int seconds, int scale_percent, int frames_per_second)
	{
		std::int64_t const frames = std::int64_t(seconds) * scale_percent * frames_per_second / 100;
		return(int(std::max<std::int64_t>(frames, 1)));
	}

	/// The planned length from the start to the end of the collapse, in seconds, at a scale (percent).
	inline int Planned_Seconds(Config const & c, int scale_percent)
	{
		std::int64_t total = 0;
		for (int i = 0; i <= c.Phases; i++) {
			total += std::int64_t(c.Wait[i]) * scale_percent / 100;
			total += std::int64_t(c.Shrink[i]) * scale_percent / 100;
		}
		return(int(total));
	}

	// ---- The zone clock ----------------------------------------------------------------------------------

	enum StageType : int {
		STAGE_WAIT,				// The zone holds; the next one is shown.
		STAGE_SHRINK,			// The boundary moves to the next zone.
		STAGE_DONE				// The collapse is over: nothing is safe.
	};

	enum EventBits : unsigned {
		EVENT_ANNOUNCED = 1,		// A next zone was just chosen.
		EVENT_SHRINK_BEGAN = 2,
		EVENT_SHRINK_ENDED = 4,
		EVENT_DONE = 8
	};

	struct State
	{
		bool Started = false;
		int FramesPerSecond = 30;
		int ScalePercent = 100;
		int Stage = STAGE_WAIT;
		int Phase = 0;				// The stage number being waited for or shrunk to: 0 to Config::Phases, the last being the collapse.
		int StageStart = 0;			// Frame the stage began.
		Circle Whole;				// The starting zone.
		Circle Cur;					// The boundary now.
		Circle From;				// The boundary when the shrink began.
		Circle Next;				// The zone the boundary is moving to.
	};

	inline int Wait_Frames(Config const & c, State const & s, int phase)
	{
		return(Scaled_Frames(c.Wait[std::clamp(phase, 0, c.Phases)], s.ScalePercent, s.FramesPerSecond));
	}

	inline int Shrink_Frames(Config const & c, State const & s, int phase)
	{
		return(Scaled_Frames(c.Shrink[std::clamp(phase, 0, c.Phases)], s.ScalePercent, s.FramesPerSecond));
	}

	inline int Kill_Frames(Config const & c, State const & s)
	{
		return(Scaled_Frames(c.Kill[std::clamp(s.Phase, 0, c.Phases)], 100, s.FramesPerSecond));
	}

	inline int Recovery_Frames(Config const & c, State const & s)
	{
		return(c.Recovery * s.FramesPerSecond);
	}

	/// The radius of the zone after the one in cur, leptons. The collapse is nothing.
	inline int Target_Radius(Config const & c, Circle const & cur, int phase)
	{
		if (phase >= c.Phases) {
			return(0);
		}
		std::int64_t const wanted = std::int64_t(cur.R) * c.Size[std::clamp(phase, 0, c.Phases)] / 100;
		std::int64_t const floor_r = std::int64_t(c.MinRadius) * LEPTONS_PER_CELL;
		return(int(std::min<std::int64_t>(cur.R, std::max(wanted, floor_r))));
	}

	/*
	 * Chooses the centre of the next zone: a point in the disc of centres that keep the new circle inside
	 * the current one, drawn from roll(lo, hi) (the synchronised generator). A point nearer than a quarter
	 * of the disc to its middle is pushed out to that quarter, so the final zone does not always end at the
	 * middle of the map. valid(circle) rejects a circle (no passable ground); up to `tries` circles are
	 * tried. False when none was accepted: out holds the last one drawn.
	 */
	template<class Roll, class Valid>
	bool Pick_Next(Circle const & cur, int radius, Roll && roll, Valid && valid, Circle & out, int tries = 12)
	{
		std::int64_t const reach = std::int64_t(cur.R) - radius;
		out.X = cur.X;
		out.Y = cur.Y;
		out.R = radius;
		if (reach <= 0) {
			return(valid(out));
		}
		for (int attempt = 0; attempt < tries; attempt++) {
			std::int64_t ox = 0;
			std::int64_t oy = 0;
			for (int draw = 0; draw < 6; draw++) {
				ox = roll(-int(reach), int(reach));
				oy = roll(-int(reach), int(reach));
				if (ox * ox + oy * oy <= reach * reach) {
					break;
				}
				ox = 0;
				oy = 0;
			}
			std::int64_t const length = Isqrt(ox * ox + oy * oy);
			std::int64_t const least = reach / 4;
			if (length < least) {
				if (length == 0) {
					ox = least;
				} else {
					ox = ox * least / length;
					oy = oy * least / length;
				}
			}
			out.X = int(cur.X + ox);
			out.Y = int(cur.Y + oy);
			out.R = radius;
			if (valid(out)) {
				return(true);
			}
		}
		return(false);
	}

	/// Begins the clock at the frame with the whole map as the zone. pick(cur, phase) returns the next zone.
	template<class Pick>
	unsigned Start(Config const & c, State & s, int frame, Circle const & whole, int frames_per_second, int scale_percent, Pick && pick)
	{
		s = State();
		s.Started = true;
		s.FramesPerSecond = std::clamp(frames_per_second, 5, 240);
		s.ScalePercent = std::clamp(scale_percent, 10, 400);
		s.Whole = s.Cur = s.From = whole;
		s.Stage = STAGE_WAIT;
		s.Phase = 0;
		s.StageStart = frame;
		s.Next = pick(s.Cur, 0);
		(void)c;
		return(EVENT_ANNOUNCED);
	}

	/// Advances the clock to the frame (called once a frame, in order). Returns the events that happened.
	template<class Pick>
	unsigned Step(Config const & c, State & s, int frame, Pick && pick)
	{
		unsigned events = 0;
		if (!s.Started || s.Stage == STAGE_DONE) {
			return(events);
		}
		if (s.Stage == STAGE_WAIT) {
			if (frame - s.StageStart < Wait_Frames(c, s, s.Phase)) {
				return(events);
			}
			s.Stage = STAGE_SHRINK;
			s.StageStart = frame;
			s.From = s.Cur;
			events |= EVENT_SHRINK_BEGAN;
		}
		int const length = Shrink_Frames(c, s, s.Phase);
		int const elapsed = frame - s.StageStart;
		if (elapsed < length) {
			s.Cur = Lerp(s.From, s.Next, elapsed, length);
			return(events);
		}
		s.Cur = s.Next;
		events |= EVENT_SHRINK_ENDED;
		s.Phase++;
		s.StageStart = frame;
		if (s.Phase > c.Phases) {
			s.Phase = c.Phases;
			s.Stage = STAGE_DONE;
			events |= EVENT_DONE;
			return(events);
		}
		s.Stage = STAGE_WAIT;
		s.Next = pick(s.Cur, s.Phase);
		events |= EVENT_ANNOUNCED;
		return(events);
	}

	/// Frames until the shrink begins (a wait) or ends (a shrink); 0 when done.
	inline int Frames_Left(Config const & c, State const & s, int frame)
	{
		if (!s.Started || s.Stage == STAGE_DONE) {
			return(0);
		}
		int const length = s.Stage == STAGE_WAIT ? Wait_Frames(c, s, s.Phase) : Shrink_Frames(c, s, s.Phase);
		return(std::max(length - (frame - s.StageStart), 0));
	}

	// ---- Outside the zone --------------------------------------------------------------------------------

	struct Exposure
	{
		int Out = 0;				// Frames outside, counted continuously.
		int Rec = 0;				// Frames inside since it came back.
	};

	/// One frame: outside counts up; inside, after the recovery time, clears the count.
	inline void Exposure_Step(Exposure & e, bool outside, int recovery_frames)
	{
		if (outside) {
			e.Out++;
			e.Rec = 0;
			return;
		}
		if (e.Out > 0) {
			e.Rec++;
			if (e.Rec >= recovery_frames) {
				e.Out = 0;
				e.Rec = 0;
			}
		}
	}

	/*
	 * The damage taken on a frame: once a second outside, the stage's percent of the object's full health,
	 * rising to twice that by the time it would be destroyed. Zero on every other frame.
	 */
	inline int Damage_Amount(int max_strength, int percent, int out_frames, int kill_frames, int frames_per_second)
	{
		if (out_frames <= 0 || percent <= 0 || frames_per_second <= 0 || out_frames % frames_per_second != 0) {
			return(0);
		}
		std::int64_t const boost = 100 + std::int64_t(100) * std::min(out_frames, std::max(kill_frames, 1)) / std::max(kill_frames, 1);
		std::int64_t const amount = std::int64_t(max_strength) * percent * boost / 10000;
		return(int(std::max<std::int64_t>(amount, 1)));
	}

	inline bool Is_Doomed(Exposure const & e, int kill_frames)
	{
		return(e.Out >= kill_frames);
	}

	/// Whole seconds left before it is destroyed (rounded up); 0 for an object that is not outside.
	inline int Seconds_Left(Exposure const & e, int kill_frames, int frames_per_second)
	{
		if (e.Out <= 0 || frames_per_second <= 0) {
			return(0);
		}
		int const left = std::max(kill_frames - e.Out, 0);
		return((left + frames_per_second - 1) / frames_per_second);
	}

	/// Shortest time left among exposures that have started, or -1 for none outside.
	inline int Shortest_Seconds(std::vector<int> const & seconds)
	{
		int best = -1;
		for (int value : seconds) {
			if (value > 0 && (best < 0 || value < best)) best = value;
		}
		return(best);
	}

	// ---- The tie rule ------------------------------------------------------------------------------------

	struct Team
	{
		int Id = 0;
		int LastInside = 0;			// The frame the team last had an object inside the zone.
		int LowestHouse = 0;		// The lowest house index on the team.
		bool Survives = false;		// Something of it is not being destroyed this frame.
	};

	/*
	 * When the objects being destroyed this frame are the last of every team still standing, one team must
	 * win: the team that had an object inside the zone most recently; if that is the same frame, the team of
	 * the lowest house index. Returns the index into teams, or -1 when some team survives anyway (no tie).
	 */
	inline int Tie_Winner(std::vector<Team> const & teams)
	{
		if (teams.empty()) {
			return(-1);
		}
		for (Team const & team : teams) {
			if (team.Survives) {
				return(-1);
			}
		}
		int best = 0;
		for (int i = 1; i < int(teams.size()); i++) {
			Team const & a = teams[i];
			Team const & b = teams[best];
			if (a.LastInside > b.LastInside || (a.LastInside == b.LastInside && a.LowestHouse < b.LowestHouse)) {
				best = i;
			}
		}
		return(best);
	}

	// ---- Display projection helpers (pure math, tested alongside simulation logic) -----------------------

	/// Samples a point on the circle boundary without clamping negative leptons to zero, so circles
	/// extending past x=0 or y=0 project accurately off-map rather than collapsing across the playfield.
	inline void Ring_Sample(Circle const & circle, float cos_a, float sin_a, int & x, int & y)
	{
		x = circle.X + (int)std::lround(cos_a * (float)circle.R);
		y = circle.Y + (int)std::lround(sin_a * (float)circle.R);
	}

	/// Tests a cell's center against the circle using the exact same lepton containment rule as
	/// ZoneMode::Exposure_Pass, guaranteeing 1:1 agreement between damage and danger overlay.
	inline bool Cell_Outside(Circle const & circle, int cell_x, int cell_y)
	{
		int const lx = cell_x * LEPTONS_PER_CELL + LEPTONS_PER_CELL / 2;
		int const ly = cell_y * LEPTONS_PER_CELL + LEPTONS_PER_CELL / 2;
		return(!Contains(circle, lx, ly));
	}

	/// Integer Bresenham line between two radar pixels, clipped strictly to [min_x, max_x) x [min_y, max_y).
	template<typename Fn>
	inline void Radar_Segment(int x0, int y0, int x1, int y1, int min_x, int min_y, int max_x, int max_y, Fn && plot)
	{
		int dx = std::abs(x1 - x0);
		int dy = -std::abs(y1 - y0);
		int const sx = x0 < x1 ? 1 : -1;
		int const sy = y0 < y1 ? 1 : -1;
		int err = dx + dy;
		int x = x0;
		int y = y0;
		for (;;) {
			if (x >= min_x && x < max_x && y >= min_y && y < max_y) {
				plot(x, y);
			}
			if (x == x1 && y == y1) {
				break;
			}
			int const e2 = err * 2;
			if (e2 >= dy) {
				err += dy;
				x += sx;
			}
			if (e2 <= dx) {
				err += dx;
				y += sy;
			}
		}
	}

	/// Emits non-overlapping screen-space rectangles covering the exterior of a closed polygon
	/// (poly_x[0..count), poly_y[0..count)) clipped to [bx0, bx1] x [by0, by1], using the non-zero
	/// winding rule on horizontal bands of height `step` pixels (>= 1). Consecutive full-width bands
	/// are merged into a single rectangle; count < 3 emits one rectangle for the whole box.
	template<typename Emit>
	inline void Exterior_Spans(
		float const * poly_x,
		float const * poly_y,
		int count,
		float bx0,
		float by0,
		float bx1,
		float by1,
		int step,
		Emit && emit)
	{
		if (bx1 <= bx0 || by1 <= by0) {
			return;
		}
		if (poly_x == nullptr || poly_y == nullptr || count < 3) {
			emit(bx0, by0, bx1, by1);
			return;
		}
		step = std::max(step, 1);
		int const first = (int)std::floor(by0 / (float)step);
		int const last = (int)std::ceil(by1 / (float)step);
		int const num_rows = last - first;
		if (num_rows <= 0) {
			return;
		}

		struct Crossing
		{
			float X;
			int Dir;
		};

		// Two-pass bucketed active-edge rasterisation: O(count + total_crossings) with one flat buffer.
		std::vector<int> row_counts((size_t)num_rows, 0);
		int total = 0;
		for (int k = 0; k < count; k++) {
			int const j = (k + 1 == count) ? 0 : (k + 1);
			float const ay = poly_y[k];
			float const by = poly_y[j];
			if (ay == by) {
				continue;
			}
			float const y_lo = std::min(ay, by);
			float const y_hi = std::max(ay, by);
			// Band r has sample = (first + r + 0.5) * step; half-open test y_lo <= sample < y_hi.
			int const r0 = std::max(0, (int)std::floor(y_lo / (float)step - 0.5f) - first);
			int const r1 = std::min(num_rows - 1, (int)std::ceil(y_hi / (float)step - 0.5f) - first);
			for (int r = r0; r <= r1; r++) {
				float const sample = ((float)(first + r) + 0.5f) * (float)step;
				if (sample >= y_lo && sample < y_hi) {
					row_counts[(size_t)r]++;
					total++;
				}
			}
		}

		if (total == 0) {
			emit(bx0, by0, bx1, by1);
			return;
		}

		std::vector<int> row_offsets((size_t)num_rows + 1u, 0);
		for (int r = 0; r < num_rows; r++) {
			row_offsets[(size_t)r + 1u] = row_offsets[(size_t)r] + row_counts[(size_t)r];
		}
		std::vector<int> write_pos = row_offsets;
		std::vector<Crossing> crossings((size_t)total);

		for (int k = 0; k < count; k++) {
			int const j = (k + 1 == count) ? 0 : (k + 1);
			float const ax = poly_x[k];
			float const ay = poly_y[k];
			float const bx = poly_x[j];
			float const by = poly_y[j];
			if (ay == by) {
				continue;
			}
			int const dir = (by > ay) ? 1 : -1;
			float const y_lo = (dir > 0) ? ay : by;
			float const y_hi = (dir > 0) ? by : ay;
			float const inv_dy = (bx - ax) / (by - ay);
			int const r0 = std::max(0, (int)std::floor(y_lo / (float)step - 0.5f) - first);
			int const r1 = std::min(num_rows - 1, (int)std::ceil(y_hi / (float)step - 0.5f) - first);
			for (int r = r0; r <= r1; r++) {
				float const sample = ((float)(first + r) + 0.5f) * (float)step;
				if (sample >= y_lo && sample < y_hi) {
					float const x = ax + (sample - ay) * inv_dy;
					crossings[(size_t)write_pos[(size_t)r]++] = Crossing{ x, dir };
				}
			}
		}

		bool full_open = false;
		float full_y0 = 0.0f;
		float full_y1 = 0.0f;
		auto flush_full = [&]() {
			if (full_open) {
				emit(bx0, full_y0, bx1, full_y1);
				full_open = false;
			}
		};

		for (int r = 0; r < num_rows; r++) {
			float const y0 = std::max((float)((first + r) * step), by0);
			float const y1 = std::min((float)((first + r + 1) * step), by1);
			if (y1 <= y0) {
				continue;
			}
			int const begin = row_offsets[(size_t)r];
			int const end = row_offsets[(size_t)r + 1u];
			if (begin == end) {
				if (!full_open) {
					full_open = true;
					full_y0 = y0;
				}
				full_y1 = y1;
				continue;
			}

			// Insertion sort the few crossings on this scanline by X.
			for (int i = begin + 1; i < end; i++) {
				Crossing const key = crossings[(size_t)i];
				int p = i - 1;
				while (p >= begin && crossings[(size_t)p].X > key.X) {
					crossings[(size_t)p + 1u] = crossings[(size_t)p];
					p--;
				}
				crossings[(size_t)p + 1u] = key;
			}

			// Collect exterior spans inside [bx0, bx1] via non-zero winding.
			int winding = 0;
			float cursor = bx0;
			bool single_full = false;
			int span_count = 0;
			float span_x0[16];
			float span_x1[16];
			auto add_span = [&](float sx0, float sx1) {
				if (sx1 <= sx0) {
					return;
				}
				if (span_count < 16) {
					span_x0[span_count] = sx0;
					span_x1[span_count] = sx1;
					span_count++;
				} else {
					flush_full();
					emit(sx0, y0, sx1, y1);
				}
			};
			for (int i = begin; i < end; i++) {
				float const cx = crossings[(size_t)i].X;
				if (winding == 0 && cx > cursor) {
					add_span(cursor, std::min(cx, bx1));
				}
				winding += crossings[(size_t)i].Dir;
				if (cx > cursor) {
					cursor = cx;
				}
				if (cursor >= bx1) {
					break;
				}
			}
			if (winding == 0 && cursor < bx1) {
				add_span(cursor, bx1);
			}
			if (span_count == 1 && span_x0[0] <= bx0 && span_x1[0] >= bx1) {
				single_full = true;
			}
			if (single_full) {
				if (!full_open) {
					full_open = true;
					full_y0 = y0;
				}
				full_y1 = y1;
			} else {
				flush_full();
				for (int s = 0; s < span_count; s++) {
					emit(span_x0[s], y0, span_x1[s], y1);
				}
			}
		}
		flush_full();
	}
}
