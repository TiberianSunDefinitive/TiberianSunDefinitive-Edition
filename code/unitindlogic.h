/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The decisions behind the HD unit indicators (unitind.h): bar colour, the smooth fill and
// damage flash, and the scale. Presentation only; times are render-clock milliseconds.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace UnitIndLogic
{
	enum ToneType {
		TONE_GREEN,
		TONE_YELLOW,
		TONE_RED
	};

	// How long the lost part of a bar stays after damage, and how long it then takes to fade.
	unsigned const GHOST_HOLD_MS = 220;
	unsigned const GHOST_FADE_MS = 480;

	// Time constant of a bar filling up while the object heals.
	float const FILL_MS = 140.0f;

	// Opacity of a bar and its pips while the object is not selected, hovered or newly hit.
	float const OPACITY_IDLE = 0.45f;

	// Time a bar takes to go from idle to full opacity or back.
	float const OPACITY_EASE_MS = 180.0f;

	// How long after taking damage an object's bar stays at full opacity.
	unsigned const DAMAGE_FULL_MS = 1200;

	// Isometric block bar: the screen step from one block to the next, and the longest bar.
	int const BLOCK_STEP_X = 4;
	int const BLOCK_STEP_Y = 2;
	int const BLOCKS_MAX = 64;

	enum StyleType {
		STYLE_UNIT,			// The horizontal bar over a unit or infantryman.
		STYLE_BLOCKS		// The row of isometric blocks along a structure's edge.
	};


	/// <summary>
	/// The classic condition colour: green above the yellow limit, yellow up to it, red at or
	/// below the red limit.
	/// </summary>
	inline ToneType Bar_Tone(float ratio, float yellow, float red)
	{
		if (ratio <= red) return TONE_RED;
		if (ratio <= yellow) return TONE_YELLOW;
		return TONE_GREEN;
	}


	struct BarState
	{
		float Shown = 0.0f;			// The fill drawn, 0 to 1.
		float Ghost = 0.0f;			// Where the bar stood before the last damage, while it shows.
		unsigned GhostMs = 0;		// When the damage happened.
		unsigned Ms = 0;			// The last render-clock time this state was updated at.
		bool Primed = false;
		bool Damaged = false;		// Damage has been seen since the state was primed.
		unsigned DamageMs = 0;		// When the last damage was seen.
		float Opacity = 1.0f;		// The opacity drawn, OPACITY_IDLE to 1.
		unsigned OpacityMs = 0;		// The render-clock time the opacity was last eased at.
		bool OpacityPrimed = false;
	};


	/// <summary>
	/// Brings a bar's state up to date for the true ratio. A first sight, or a long gap, shows the
	/// ratio at once; damage cuts the fill at once and leaves the lost part as a fading ghost;
	/// healing eases the fill up.
	/// </summary>
	inline void Bar_Update(BarState & state, float ratio, unsigned now)
	{
		if (ratio < 0.0f) ratio = 0.0f;
		if (ratio > 1.0f) ratio = 1.0f;
		if (!state.Primed || now - state.Ms > 3000u) {
			state.Shown = ratio;
			state.Ghost = ratio;
			state.Primed = true;
			state.Damaged = false;
			state.OpacityPrimed = false;
			state.Ms = now;
			return;
		}
		if (now == state.Ms) {
			return;
		}
		float const elapsed = (float)(now - state.Ms);
		state.Ms = now;
		if (ratio < state.Shown - 0.001f) {
			if (state.Ghost <= state.Shown) {
				state.Ghost = state.Shown;
			}
			state.GhostMs = now;
			state.Damaged = true;
			state.DamageMs = now;
			state.Shown = ratio;
		} else if (ratio > state.Shown) {
			float const take = 1.0f - std::exp(-elapsed / FILL_MS);
			state.Shown += (ratio - state.Shown) * take;
			if (ratio - state.Shown < 0.002f) state.Shown = ratio;
		}
		if (state.Ghost > state.Shown && now - state.GhostMs >= GHOST_HOLD_MS + GHOST_FADE_MS) {
			state.Ghost = state.Shown;
		}
		if (state.Ghost < state.Shown) {
			state.Ghost = state.Shown;
		}
	}


	/// <summary>
	/// How strongly the ghost of lost health shows: full through the hold, fading to nothing.
	/// </summary>
	inline float Ghost_Alpha(BarState const & state, unsigned now)
	{
		if (state.Ghost <= state.Shown) return 0.0f;
		unsigned const age = now - state.GhostMs;
		if (age <= GHOST_HOLD_MS) return 1.0f;
		unsigned const fade = age - GHOST_HOLD_MS;
		if (fade >= GHOST_FADE_MS) return 0.0f;
		return 1.0f - (float)fade / (float)GHOST_FADE_MS;
	}


	/// <summary>
	/// Pixels per design unit for a display of the given height: 1 up to 1080 lines, 2 at 2160,
	/// in quarter steps and never above 3.
	/// </summary>
	inline float Scale_For_Height(int height)
	{
		float scale = (float)height / 1080.0f;
		if (scale < 1.0f) scale = 1.0f;
		if (scale > 3.0f) scale = 3.0f;
		return std::floor(scale * 4.0f + 0.5f) / 4.0f;
	}


	/// <summary>
	/// The bar style of an object: structures and core defenders carry the block bar along their
	/// footprint edge, which includes every deployed vehicle (a deployed vehicle is a structure);
	/// everything else carries the horizontal bar.
	/// </summary>
	inline StyleType Bar_Style(bool is_building, bool is_core_defender)
	{
		return (is_building || is_core_defender) ? STYLE_BLOCKS : STYLE_UNIT;
	}


	/// <summary>
	/// Number of blocks in the bar for the edge's screen height in pixels (the stock count: six
	/// to a footprint cell, so a one-cell deployed vehicle gets six and a four by three factory
	/// eighteen).
	/// </summary>
	inline int Block_Count(int edge_dy)
	{
		int count = edge_dy / 2;
		if (count < 1) count = 1;
		if (count > BLOCKS_MAX) count = BLOCKS_MAX;
		return count;
	}


	/// <summary>
	/// Blocks lit for a fill ratio: the stock rule, floor of the share and never fewer than one
	/// (a living object always shows a block).
	/// </summary>
	inline int Blocks_Filled(int count, float ratio)
	{
		if (count < 1) return 0;
		int lit = (int)(ratio * (float)count);
		if (lit < 1) lit = 1;
		if (lit > count) lit = count;
		return lit;
	}


	/// <summary>
	/// The opacity an object's bar and pips head for: full while selected, hovered or hit within
	/// DAMAGE_FULL_MS, otherwise OPACITY_IDLE.
	/// </summary>
	inline float Opacity_Target(bool selected, bool hovered, bool recently_damaged)
	{
		return (selected || hovered || recently_damaged) ? 1.0f : OPACITY_IDLE;
	}


	/// <summary>
	/// Eases a bar's opacity toward its target on the render clock. A first sight, or a long gap,
	/// takes the target at once; otherwise the level moves at a fixed rate so a whole group
	/// selected together fades together and never pops.
	/// </summary>
	inline float Opacity_Update(BarState & state, bool selected, bool hovered, unsigned now)
	{
		bool const recent = state.Damaged && now - state.DamageMs < DAMAGE_FULL_MS;
		float const target = Opacity_Target(selected, hovered, recent);
		if (!state.OpacityPrimed || now - state.OpacityMs > 3000u) {
			state.Opacity = target;
			state.OpacityPrimed = true;
			state.OpacityMs = now;
			return state.Opacity;
		}
		if (now != state.OpacityMs) {
			float const step = (float)(now - state.OpacityMs) * (1.0f - OPACITY_IDLE) / OPACITY_EASE_MS;
			state.OpacityMs = now;
			if (state.Opacity < target) {
				state.Opacity = std::min(target, state.Opacity + step);
			} else if (state.Opacity > target) {
				state.Opacity = std::max(target, state.Opacity - step);
			}
		}
		return state.Opacity;
	}

	// The tech-repair wrench shows the stock repair wrench (WRENCH.SHP): 7 frames of fixed art, only
	// the colours change, in one step per frame (the stock timer steps frames by game tick; this is the
	// default speed's 7 ticks, 336 ms a cycle).
	int const STATUS_FRAMES = 7;
	unsigned const STATUS_FRAME_MS = 48;

	/// <summary>
	/// The frame of the repair wrench or power-off sign at a render-clock time: 0 to 6, then back to 0.
	/// </summary>
	inline int Status_Frame(unsigned render_ms)
	{
		return (int)((render_ms / STATUS_FRAME_MS) % (unsigned)STATUS_FRAMES);
	}

	/// <summary>
	/// The lit and shaded steel colour of the wrench in a frame, sampled from the stock frames: bright
	/// silver at 0 and 1, fading to a dark blue-grey at 4 and back.
	/// </summary>
	inline unsigned Wrench_Hi(int frame)
	{
		static unsigned const table[STATUS_FRAMES] = { 0xEBEBEB, 0xE7E7E7, 0xC2CCDA, 0x9DB1BF, 0x819BA9, 0x9DB1BF, 0xC2CCDA };
		return table[(frame % STATUS_FRAMES + STATUS_FRAMES) % STATUS_FRAMES];
	}

	inline unsigned Wrench_Lo(int frame)
	{
		static unsigned const table[STATUS_FRAMES] = { 0x909090, 0x909090, 0x808181, 0x647680, 0x4E6776, 0x647680, 0x808181 };
		return table[(frame % STATUS_FRAMES + STATUS_FRAMES) % STATUS_FRAMES];
	}


	/// <summary>
	/// Where the first block of a structure's bar is centred, from the screen pixels of the footprint edge's
	/// lower left end at roof height (p0) and the block count: the stock offset from that end, so the row
	/// starts at the edge's upper right end and runs down and to the left a block step at a time.
	/// </summary>
	inline void Block_First(int p0x, int p0y, int count, int & x, int & y)
	{
		x = p0x + BLOCK_STEP_X * count + 3;
		y = p0y + 4 - BLOCK_STEP_Y * count;
	}


	/// <summary>
	/// The outer edge of a unit's or infantryman's health bar (outline included; right and bottom exclusive).
	/// </summary>
	struct BarRect
	{
		int Left, Top, Right, Bottom;
	};


	/// <summary>
	/// A unit's bar from its draw point (the centre the select frame is drawn on) and its outer height in
	/// pixels: the bar box along the top of the stock select frame, SELECT.SHP frame 3 for a vehicle (36 by 4
	/// at -19,-28) and frame 2 for an infantryman (18 by 4 at -8,-27), so its ends and top are the brackets'.
	/// A bar taller than the 4-pixel box keeps its top there and grows down over the bracket arms.
	/// </summary>
	inline BarRect Unit_Bar_Rect(int x, int y, bool infantry, int height)
	{
		int const left = infantry ? -8 : -19;
		int const width = infantry ? 18 : 36;
		int const top = infantry ? -27 : -28;
		return BarRect{ x + left, y + top, x + left + width, y + top + std::max(4, height) };
	}


	/// <summary>
	/// Whether a factory's queue number is drawn over it: only while the local player has the building
	/// selected, and never on a structure factory (a construction yard has the house's one structure queue) or
	/// a helipad (one aircraft queue). Presentation only; the numbering itself is unchanged.
	/// </summary>
	inline bool Queue_Number_Shows(bool selected, bool structure_or_aircraft, int number)
	{
		return selected && !structure_or_aircraft && number > 0;
	}


	/// <summary>
	/// Splits a readout at its line breaks (CR, LF or CR LF): the n-th line's first character and length, false
	/// past the last line.
	/// </summary>
	inline bool Line_Of(char const * text, int index, int & start, int & length)
	{
		if (text == nullptr) return false;
		int line = 0;
		int begin = 0;
		for (int at = 0;; at++) {
			char const c = text[at];
			if (c == '\r' || c == '\n' || c == '\0') {
				if (line == index) {
					start = begin;
					length = at - begin;
					return true;
				}
				if (c == '\0') return false;
				if (c == '\r' && text[at + 1] == '\n') at++;
				line++;
				begin = at + 1;
			}
		}
	}


	/// <summary>
	/// A readout line without its equals sign: "Power = 191" becomes "Power: 191".
	/// </summary>
	inline std::string Tidy_Readout(std::string line)
	{
		std::string::size_type at = line.find(" = ");
		if (at != std::string::npos) line.replace(at, 3, ": ");
		return line;
	}


	inline constexpr size_t BARS_CAP = 8192;
	inline constexpr unsigned BAR_STALE_MS = 3000u;

	/// <summary>
	/// Looks up or inserts a bar state in bars, sweeping stale entries (> BAR_STALE_MS old) and
	/// evicting the oldest quarter by Ms only if still at or above cap. Prevents per-frame
	/// full-table clears from thrashing damage-ghost state in 3,000+ unit battles.
	/// </summary>
	template <typename MapType, typename KeyType>
	inline BarState & Bar_Acquire(MapType & bars, KeyType const & owner, unsigned now, size_t cap = BARS_CAP)
	{
		auto found = bars.find(owner);
		if (found != bars.end()) {
			return found->second;
		}
		if (bars.size() >= cap && cap > 0) {
			for (auto it = bars.begin(); it != bars.end(); ) {
				if (now - it->second.Ms > BAR_STALE_MS) {
					it = bars.erase(it);
				} else {
					++it;
				}
			}
			if (bars.size() >= cap) {
				size_t const evict_count = std::max<size_t>(1, bars.size() / 4);
				std::vector<std::pair<unsigned, KeyType>> ages;
				ages.reserve(bars.size());
				for (auto const & kv : bars) {
					ages.emplace_back(now - kv.second.Ms, kv.first);
				}
				std::nth_element(ages.begin(), ages.begin() + evict_count, ages.end(),
					[](std::pair<unsigned, KeyType> const & a, std::pair<unsigned, KeyType> const & b) { return a.first > b.first; });
				for (size_t i = 0; i < evict_count; i++) {
					bars.erase(ages[i].second);
				}
			}
		}
		return bars[owner];
	}


	struct TextRun
	{
		int X, Y, Width;
		float R, G, B, A;
	};


	/// <summary>
	/// Coalesces contiguous horizontal pixel runs of matching RGBA into single quads for GPU overlay text.
	/// </summary>
	inline void Coalesce_Text_Runs(
		uint32_t const * fill_px, uint32_t const * edge_px, int w, int h,
		float ink_r, float ink_g, float ink_b,
		float dark_r, float dark_g, float dark_b,
		std::vector<TextRun> & runs)
	{
		runs.clear();
		for (int y = 0; y < h; y++) {
			TextRun run = { 0, 0, 0, 0.0f, 0.0f, 0.0f, 0.0f };
			size_t const row_off = static_cast<size_t>(y) * static_cast<size_t>(w);
			for (int x = 0; x <= w; x++) {
				float r = 0.0f, g = 0.0f, b = 0.0f, a = 0.0f;
				if (x < w) {
					float const cover = (float)(fill_px[row_off + x] & 255u) / 255.0f;
					float const outer = std::max((float)(edge_px[row_off + x] & 255u) / 255.0f, cover);
					a = cover + (1.0f - cover) * outer;
					if (a >= 0.03f) {
						float const keep = (1.0f - cover) * outer;
						r = (cover * ink_r + keep * dark_r) / a;
						g = (cover * ink_g + keep * dark_g) / a;
						b = (cover * ink_b + keep * dark_b) / a;
					} else {
						a = 0.0f;
					}
				}
				bool const same = a > 0.0f && run.Width > 0 && std::fabs(run.R - r) < 0.02f && std::fabs(run.G - g) < 0.02f
					&& std::fabs(run.B - b) < 0.02f && std::fabs(run.A - a) < 0.04f;
				if (same) {
					run.Width++;
					continue;
				}
				if (run.Width > 0) {
					runs.push_back(run);
					run.Width = 0;
				}
				if (a > 0.0f) {
					run.X = x;
					run.Y = y;
					run.Width = 1;
					run.R = r;
					run.G = g;
					run.B = b;
					run.A = a;
				}
			}
		}
	}


	/// <summary>
	/// Fills 20 floats (10 x/y pairs) for a five-pointed star centred at (cx, cy), starting at
	/// the top tip and stepping clockwise between outer_r and inner_r every 36 degrees.
	/// </summary>
	inline void Star_Vertices(float cx, float cy, float outer_r, float inner_r, float * out_xy)
	{
		float constexpr PI = 3.14159265358979323846f;
		for (int i = 0; i < 10; i++) {
			float const angle = -PI * 0.5f + (float)i * (PI * 0.2f);
			float const radius = (i & 1) == 0 ? outer_r : inner_r;
			out_xy[i * 2] = cx + std::cos(angle) * radius;
			out_xy[i * 2 + 1] = cy + std::sin(angle) * radius;
		}
	}

	/// <summary>
	/// Signed distance in pixels (negative inside) from the offset (px, py) to the star of Star_Vertices centred at
	/// the origin, tip up. The star repeats every 72 degrees and mirrors about each tip's axis, so the angle from the
	/// upward axis folds into 0 .. 36 degrees, where the outline is the one edge from the tip to the inner corner.
	/// The C++ twin of fs_weather.sc wx_star_sd, which draws the HD Elite star (kind 10) with coverage 0.5 - distance.
	/// </summary>
	inline float Star_Signed_Distance(float px, float py, float outer_r, float inner_r)
	{
		float constexpr STEP = 1.25663706144f; // 72 degrees
		float const r = std::sqrt(px * px + py * py);
		float const ang = (r > 0.0001f) ? std::atan2(px, -py) : 0.0f;
		float const f = std::fabs(ang - STEP * std::floor(ang / STEP + 0.5f));
		float const qx = std::sin(f) * r, qy = std::cos(f) * r;
		float const ex = 0.587785252292f * inner_r, ey = 0.809016994375f * inner_r - outer_r;
		float const wx = qx, wy = qy - outer_r;
		float const h = std::clamp((wx * ex + wy * ey) / (ex * ex + ey * ey), 0.0f, 1.0f);
		float const dx = wx - ex * h, dy = wy - ey * h;
		float const d = std::sqrt(dx * dx + dy * dy);
		return (ex * wy - ey * wx < 0.0f) ? -d : d;
	}
}
