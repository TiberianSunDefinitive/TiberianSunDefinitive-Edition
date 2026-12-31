/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The decisions of the HD unit indicators (unitindlogic.h).

#include "hudicons.h"
#include "unitindlogic.h"

#define OPENTS_UNITIND_TEST_ONLY 1
#include "unitind.cpp"

#include <cmath>
#include <cstdio>
#include <cstdint>
#include <unordered_map>
#include <vector>

using namespace UnitIndLogic;

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

int main()
{
	Check(Bar_Tone(1.0f, 0.5f, 0.25f) == TONE_GREEN && Bar_Tone(0.51f, 0.5f, 0.25f) == TONE_GREEN, "above the yellow limit is green");
	Check(Bar_Tone(0.5f, 0.5f, 0.25f) == TONE_YELLOW && Bar_Tone(0.26f, 0.5f, 0.25f) == TONE_YELLOW, "up to the yellow limit is yellow");
	Check(Bar_Tone(0.25f, 0.5f, 0.25f) == TONE_RED && Bar_Tone(0.0f, 0.5f, 0.25f) == TONE_RED, "at or below the red limit is red");

	BarState bar;
	Bar_Update(bar, 0.8f, 1000);
	Check(bar.Shown == 0.8f && bar.Ghost == 0.8f && Ghost_Alpha(bar, 1000) == 0.0f, "a first sight shows the ratio with no ghost");

	Bar_Update(bar, 0.5f, 1016);
	Check(bar.Shown == 0.5f && bar.Ghost == 0.8f, "damage cuts the fill at once and keeps the lost part");
	Check(Ghost_Alpha(bar, 1016 + GHOST_HOLD_MS) == 1.0f, "the ghost is full through its hold");
	float const mid = Ghost_Alpha(bar, 1016 + GHOST_HOLD_MS + GHOST_FADE_MS / 2);
	Check(mid > 0.4f && mid < 0.6f, "the ghost fades by half halfway through the fade");
	Check(Ghost_Alpha(bar, 1016 + GHOST_HOLD_MS + GHOST_FADE_MS) == 0.0f, "the ghost is gone after the fade");
	Bar_Update(bar, 0.5f, 1016 + GHOST_HOLD_MS + GHOST_FADE_MS + 20);
	Check(bar.Ghost == bar.Shown, "the state drops the ghost once it has faded");

	unsigned const base = bar.Ms;
	Bar_Update(bar, 0.9f, base + 20);
	Check(bar.Shown > 0.5f && bar.Shown < 0.9f, "healing eases the fill up rather than jumping");
	for (unsigned t = base + 70; t < base + 1600; t += 50) Bar_Update(bar, 0.9f, t);
	Check(bar.Shown == 0.9f, "the fill settles on the ratio");

	BarState again = bar;
	Bar_Update(again, 0.9f, again.Ms);
	Check(again.Shown == bar.Shown, "the same time again changes nothing");

	BarState stale = bar;
	Bar_Update(stale, 0.2f, stale.Ms + 10000);
	Check(stale.Shown == 0.2f && stale.Ghost == 0.2f, "a long gap shows the ratio at once");

	BarState clamp;
	Bar_Update(clamp, 7.0f, 5);
	Check(clamp.Shown == 1.0f, "a ratio above full is clamped");

	Check(Scale_For_Height(720) == 1.0f && Scale_For_Height(1080) == 1.0f, "1080 lines and below draw at 1x");
	Check(Scale_For_Height(2160) == 2.0f, "2160 lines draw at 2x");
	Check(Scale_For_Height(1440) == 1.25f, "scale follows the height in quarter steps");
	Check(Scale_For_Height(8000) == 3.0f, "scale never passes 3x");

	Check(Bar_Style(true, false) == STYLE_BLOCKS, "a structure, deployed vehicles included, gets the block bar");
	Check(Bar_Style(false, true) == STYLE_BLOCKS, "a core defender gets the block bar");
	Check(Bar_Style(false, false) == STYLE_UNIT, "a unit or infantryman gets the horizontal bar");

	Check(Block_Count(12) == 6, "a one-cell footprint gets six blocks");
	Check(Block_Count(36) == 18, "a three-cell edge gets eighteen blocks");
	Check(Block_Count(0) == 1 && Block_Count(-8) == 1, "a degenerate edge keeps one block");
	Check(Block_Count(100000) == BLOCKS_MAX, "the block count is capped");
	Check(Blocks_Filled(6, 1.0f) == 6 && Blocks_Filled(6, 0.5f) == 3, "blocks lit follow the share");
	Check(Blocks_Filled(6, 0.0f) == 1 && Blocks_Filled(6, 0.01f) == 1, "a living object always shows one block");
	Check(Blocks_Filled(6, 0.99f) == 5 && Blocks_Filled(6, 2.0f) == 6, "blocks lit round down and never exceed the count");

	Check(Crowd_For(1) == CROWD_FEW && Crowd_For(5) == CROWD_FEW && Crowd_For(6) == CROWD_SQUAD && Crowd_For(15) == CROWD_SQUAD && Crowd_For(16) == CROWD_ARMY,
		"five units are a few, fifteen a squad");
	Check(Look_Shows_Bar(true, false, false, 1.0f, 0.5f, CROWD_FEW), "a few selected units always show their bars");
	Check(!Look_Shows_Bar(true, false, false, 1.0f, 0.5f, CROWD_SQUAD) && Look_Shows_Bar(true, false, false, 0.9f, 0.5f, CROWD_SQUAD), "a squad shows only the hurt");
	Check(!Look_Shows_Bar(true, false, false, 0.7f, 0.5f, CROWD_ARMY) && Look_Shows_Bar(true, false, false, 0.5f, 0.5f, CROWD_ARMY), "an army shows only the badly hurt");
	Check(Look_Shows_Bar(true, true, false, 1.0f, 0.5f, CROWD_ARMY) && Look_Shows_Bar(true, false, true, 0.9f, 0.5f, CROWD_ARMY), "the pointer and a fresh hit bring the bar back");
	Check(Opacity_Target(false, false, false) == OPACITY_IDLE, "an idle object's bar is translucent");
	Check(Opacity_Target(true, false, false) == 1.0f && Opacity_Target(false, true, false) == 1.0f && Opacity_Target(false, false, true) == 1.0f,
		"selected, hovered or newly hit is opaque");

	BarState op;
	Bar_Update(op, 1.0f, 1000);
	Check(Opacity_Update(op, false, false, 1000) == OPACITY_IDLE, "a first sight takes the target at once");
	float const half = Opacity_Update(op, true, false, 1000 + (unsigned)(OPACITY_EASE_MS / 2));
	Check(half > OPACITY_IDLE && half < 1.0f, "selecting eases the opacity up");
	Check(Opacity_Update(op, true, false, 1000 + (unsigned)OPACITY_EASE_MS + 10) == 1.0f, "the ease finishes within its time");
	float const down = Opacity_Update(op, false, false, 1000 + (unsigned)OPACITY_EASE_MS + 10 + (unsigned)(OPACITY_EASE_MS / 2));
	Check(down < 1.0f && down > OPACITY_IDLE, "deselecting eases the opacity down");
	Check(Opacity_Update(op, false, false, 5000) == OPACITY_IDLE, "a long gap takes the target at once");

	BarState hit;
	Bar_Update(hit, 1.0f, 10000);
	Opacity_Update(hit, false, false, 10000);
	Bar_Update(hit, 0.7f, 10020);
	for (unsigned t = 10040; t < 10040 + 400; t += 20) Opacity_Update(hit, false, false, t);
	Check(hit.Opacity == 1.0f, "an object just hit rises to full opacity unselected");
	for (unsigned t = 10440; t < 10020 + DAMAGE_FULL_MS + 600; t += 20) Opacity_Update(hit, false, false, t);
	Check(hit.Opacity == OPACITY_IDLE, "an object not hit lately falls back to the idle opacity");

	BarState group;
	Bar_Update(group, 1.0f, 20000);
	BarState other = group;
	Opacity_Update(group, false, false, 20000);
	Opacity_Update(other, false, false, 20000);
	for (unsigned t = 20016; t <= 20080; t += 16) {
		Opacity_Update(group, true, false, t);
		Opacity_Update(other, true, false, t);
	}
	Check(group.Opacity == other.Opacity && group.Opacity < 1.0f, "a group selected together fades together");

	int fx = 0, fy = 0;
	Block_First(-20, 30, Block_Count(12), fx, fy);
	Check(Block_Count(12) == 6 && fx == -20 + 27 && fy == 30 - 8, "a one-cell edge starts its six blocks at the stock offset from the edge end");
	Block_First(0, 0, Block_Count(36), fx, fy);
	Check(Block_Count(36) == 18 && fx == 75 && fy == -32, "a four by three factory's eighteen blocks start at the stock offset");
	Block_First(10, 10, 6, fx, fy);
	int lx = fx - BLOCK_STEP_X * 5, ly = fy + BLOCK_STEP_Y * 5;
	Check(lx == 10 + 7 && ly == 10 + 4 - 12 + 10, "the last block of the row lies on the edge's lower end");

	// SELECT.SHP: 75 by 64 canvas drawn centred (37,32); frame 3 is 36 by 40 at 18,4 and frame 2 is 18 by 35 at 29,5, each topped by a 4-row bar box.
	BarRect const tank = Unit_Bar_Rect(100, 200, false, 4);
	Check(tank.Left == 100 + 18 - 37 && tank.Right == tank.Left + 36 && tank.Top == 200 + 4 - 32 && tank.Bottom == tank.Top + 4, "a vehicle's bar is the bar box of select frame 3");
	BarRect const man = Unit_Bar_Rect(100, 200, true, 4);
	Check(man.Left == 100 + 29 - 37 && man.Right == man.Left + 18 && man.Top == 200 + 5 - 32 && man.Bottom == man.Top + 4, "an infantryman's bar is the bar box of select frame 2");
	BarRect const thick = Unit_Bar_Rect(100, 200, false, 7);
	Check(thick.Top == tank.Top && thick.Left == tank.Left && thick.Right == tank.Right && thick.Bottom == tank.Top + 7, "a thicker bar keeps the box's top and ends and grows down");
	Check(Unit_Bar_Rect(0, 0, false, 1).Bottom - Unit_Bar_Rect(0, 0, false, 1).Top == 4, "a bar is never thinner than the box");

	Check(Status_Frame(0) == 0 && Status_Frame(STATUS_FRAME_MS) == 1 && Status_Frame(STATUS_FRAME_MS * 6) == 6, "the status art steps one frame at a time");
	Check(Status_Frame(STATUS_FRAME_MS * STATUS_FRAMES) == 0 && Status_Frame(STATUS_FRAME_MS * STATUS_FRAMES * 40 + 5) == 0, "the status art loops after seven frames");
	Check(Wrench_Hi(0) != Wrench_Hi(4) && Wrench_Hi(2) == Wrench_Hi(6) && Wrench_Lo(3) == Wrench_Lo(5), "the wrench colour pulses and returns");

	Check(Queue_Number_Shows(true, false, 2), "a selected vehicle or infantry factory shows its number");
	Check(!Queue_Number_Shows(false, false, 2), "an unselected factory shows no number");
	Check(!Queue_Number_Shows(true, true, 1), "a selected construction yard or helipad shows no number");
	Check(!Queue_Number_Shows(true, false, 0), "a building without a queue number shows none");

	int start = 0, length = 0;
	char const * power = "Power = 191\rDrain = 100";
	Check(Line_Of(power, 0, start, length) && start == 0 && length == 11, "a readout's first line ends at the carriage return");
	Check(Line_Of(power, 1, start, length) && start == 12 && length == 11, "its second line follows it");
	Check(!Line_Of(power, 2, start, length), "there is no third line");
	char const * dos = "A\r\nB";
	Check(Line_Of(dos, 1, start, length) && start == 3 && length == 1, "a CR LF pair is one break");
	Check(Tidy_Readout("Power = 191") == "Power: 191" && Tidy_Readout("Drain") == "Drain", "the equals sign becomes a colon");

	// Bar_Acquire: 3,500+ simultaneous active units retain damage-ghost state without thrashing.
	{
		std::unordered_map<std::uintptr_t, BarState> bars;
		for (std::uintptr_t id = 1; id <= 3500; id++) {
			BarState & st = Bar_Acquire(bars, id, 1000u);
			Bar_Update(st, 1.0f, 1000u);
		}
		Check(bars.size() == 3500, "3500 simultaneous bars are all retained without clearing");

		// Damage unit #1 and #3500 on frame 2, verify ghost state survives across subsequent frames.
		Bar_Update(Bar_Acquire(bars, (std::uintptr_t)1, 1016u), 0.4f, 1016u);
		Bar_Update(Bar_Acquire(bars, (std::uintptr_t)3500, 1016u), 0.3f, 1016u);
		for (std::uintptr_t id = 2; id < 3500; id++) {
			Bar_Update(Bar_Acquire(bars, id, 1016u), 1.0f, 1016u);
		}
		Check(bars.size() == 3500 && bars[1].Ghost == 1.0f && bars[1].Shown == 0.4f
			&& bars[3500].Ghost == 1.0f && bars[3500].Shown == 0.3f,
			"damage-ghost state is preserved across >2048 active units");
	}

	// Bar_Acquire: stale sweep and bounded eviction when exceeding cap.
	{
		std::unordered_map<std::uintptr_t, BarState> bars;
		size_t const test_cap = 16;
		for (std::uintptr_t id = 1; id <= 8; id++) {
			BarState & st = Bar_Acquire(bars, id, 100u, test_cap);
			Bar_Update(st, 1.0f, 100u);
		}
		for (std::uintptr_t id = 9; id <= 16; id++) {
			BarState & st = Bar_Acquire(bars, id, 4000u, test_cap);
			Bar_Update(st, 0.5f, 4000u);
		}
		// At t = 4000, ids 1..8 have age 3900 > BAR_STALE_MS (3000) and should be swept before inserting id 17.
		BarState & fresh = Bar_Acquire(bars, (std::uintptr_t)17, 4000u, test_cap);
		Bar_Update(fresh, 0.8f, 4000u);
		Check(bars.size() == 9 && bars.find(1) == bars.end() && bars.find(9) != bars.end() && bars.find(17) != bars.end(),
			"stale bars are swept on cap while recent active bars stay");

		// Fill to test_cap with active entries and verify bounded eviction keeps newest entries.
		for (std::uintptr_t id = 18; id <= 24; id++) {
			BarState & st = Bar_Acquire(bars, id, 4100u + (unsigned)id, test_cap);
			Bar_Update(st, 0.9f, 4100u + (unsigned)id);
		}
		Check(bars.size() == test_cap, "active bars reach test cap cleanly");
		BarState & extra = Bar_Acquire(bars, (std::uintptr_t)100, 4200u, test_cap);
		Bar_Update(extra, 1.0f, 4200u);
		Check(bars.size() < test_cap && bars.find(100) != bars.end() && bars.find(24) != bars.end(),
			"exceeding active cap evicts oldest fraction without wiping recent entries");

		// Unsigned 32-bit wraparound: pre-wrap entries (near UINT32_MAX) are older than post-wrap entries (near 100).
		std::unordered_map<std::uintptr_t, BarState> wrap_bars;
		for (std::uintptr_t id = 1; id <= 4; id++) {
			unsigned const ts = 0xFFFFF800u + static_cast<unsigned>(id * 10u);
			BarState & st = Bar_Acquire(wrap_bars, id, ts, 8);
			Bar_Update(st, 0.5f, ts);
		}
		for (std::uintptr_t id = 5; id <= 8; id++) {
			unsigned const ts = 100u + static_cast<unsigned>(id * 10u);
			BarState & st = Bar_Acquire(wrap_bars, id, ts, 8);
			Bar_Update(st, 0.5f, ts);
		}
		BarState & newest = Bar_Acquire(wrap_bars, (std::uintptr_t)99, 250u, 8);
		Bar_Update(newest, 1.0f, 250u);
		Check(wrap_bars.find(99) != wrap_bars.end() && wrap_bars.find(8) != wrap_bars.end() && wrap_bars.find(1) == wrap_bars.end(),
			"active cap eviction across 32-bit timestamp wraparound evicts oldest pre-wrap bars");
	}

	{
		int const stride = 512;
		std::vector<uint32_t> fill(2 * stride, 0), edge(2 * stride, 0);
		fill[2] = fill[3] = fill[4] = 255u;
		edge[stride] = fill[stride + 1] = fill[stride + 2] = 255u;
		std::vector<TextRun> runs;
		Coalesce_Text_Runs(fill.data(), edge.data(), 4, 2, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, runs, stride);
		Check(runs.size() == 3
			&& runs[0].Y == 0 && runs[0].X == 2 && runs[0].Width == 2
			&& runs[1].Y == 1 && runs[1].X == 0 && runs[1].Width == 1 && runs[1].R == 0.0f
			&& runs[2].Y == 1 && runs[2].X == 1 && runs[2].Width == 2 && runs[2].R == 1.0f,
			"glyph fill and outline skip the unused pixels at the end of each canvas row");
	}

	// Coalesce_Text_Runs: pixel-exact equivalence between coalesced runs and per-pixel alpha/color output.
	{
		int const w = 8, h = 2;
		std::vector<uint32_t> fill(w * h, 0);
		std::vector<uint32_t> edge(w * h, 0);
		// Row 0: 4 solid fill pixels (x=1..4), 1 edge pixel (x=5).
		for (int x = 1; x <= 4; x++) fill[x] = 0xFFu;
		edge[5] = 0x80u;
		// Row 1: 2 fill pixels (x=0..1), gap (x=2), 3 fill pixels (x=3..5).
		fill[w + 0] = 0xFFu;
		fill[w + 1] = 0xFFu;
		fill[w + 3] = 0xFFu;
		fill[w + 4] = 0xFFu;
		fill[w + 5] = 0xFFu;

		std::vector<TextRun> runs;
		Coalesce_Text_Runs(fill.data(), edge.data(), w, h, 1.0f, 0.5f, 0.25f, 0.0f, 0.0f, 0.0f, runs);
		// Expect 4 runs total: row 0 [1..5) + [5..6), row 1 [0..2) + [3..6).
		bool exact = runs.size() == 4
			&& runs[0].X == 1 && runs[0].Y == 0 && runs[0].Width == 4
			&& runs[1].X == 5 && runs[1].Y == 0 && runs[1].Width == 1
			&& runs[2].X == 0 && runs[2].Y == 1 && runs[2].Width == 2
			&& runs[3].X == 3 && runs[3].Y == 1 && runs[3].Width == 3
			&& std::fabs(runs[0].R - 1.0f) < 0.001f && std::fabs(runs[0].G - 0.5f) < 0.001f
			&& std::fabs(runs[0].B - 0.25f) < 0.001f && std::fabs(runs[0].A - 1.0f) < 0.001f;
		Check(exact, "text run coalescing merges identical horizontal pixels cleanly");
	}

	// Coalesce_Text_Runs: explicit stride == w and degenerate/null guard cases.
	{
		int const w = 4, h = 2;
		std::vector<uint32_t> fill(w * h, 0), edge(w * h, 0);
		fill[0] = fill[1] = 255u;
		edge[w + 2] = fill[w + 3] = 255u;
		std::vector<TextRun> runs;
		Coalesce_Text_Runs(fill.data(), edge.data(), w, h, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, runs, w);
		Check(runs.size() == 3
			&& runs[0].Y == 0 && runs[0].X == 0 && runs[0].Width == 2 && runs[0].R == 1.0f
			&& runs[1].Y == 1 && runs[1].X == 2 && runs[1].Width == 1 && runs[1].R == 0.0f
			&& runs[2].Y == 1 && runs[2].X == 3 && runs[2].Width == 1 && runs[2].R == 1.0f,
			"explicit stride equal to width coalesces tightly packed rows");

		Coalesce_Text_Runs(fill.data(), edge.data(), 0, h, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, runs, 0);
		Check(runs.empty(), "zero width clears runs and produces none");

		runs.push_back({ 0, 0, 1, 1.0f, 1.0f, 1.0f, 1.0f });
		Coalesce_Text_Runs(fill.data(), edge.data(), w, 0, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, runs, w);
		Check(runs.empty(), "zero height clears runs and produces none");

		runs.push_back({ 0, 0, 1, 1.0f, 1.0f, 1.0f, 1.0f });
		Coalesce_Text_Runs(nullptr, edge.data(), w, h, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, runs, w);
		Check(runs.empty(), "null fill buffer clears runs and produces none");

		runs.push_back({ 0, 0, 1, 1.0f, 1.0f, 1.0f, 1.0f });
		Coalesce_Text_Runs(fill.data(), nullptr, w, h, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, runs, w);
		Check(runs.empty(), "null edge buffer clears runs and produces none");

		runs.push_back({ 0, 0, 1, 1.0f, 1.0f, 1.0f, 1.0f });
		Coalesce_Text_Runs(fill.data(), edge.data(), w, h, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, runs, w - 1);
		Check(runs.empty(), "stride smaller than width clears runs and produces none");
	}

	float star[20] = {};
	Star_Vertices(10.0f, 20.0f, 4.0f, 1.6f, star);
	Check(std::abs(star[0] - 10.0f) < 1e-4f && std::abs(star[1] - 16.0f) < 1e-4f, "the elite star top tip points straight up at outer radius");
	Check(std::abs((star[4] - 10.0f) + (star[16] - 10.0f)) < 1e-4f && std::abs(star[5] - star[17]) < 1e-4f, "the upper shoulders of the star are horizontally symmetric");
	Check(std::hypot(star[2] - 10.0f, star[3] - 20.0f) < 1.61f && std::hypot(star[2] - 10.0f, star[3] - 20.0f) > 1.59f, "odd vertices sit on the inner star radius");

	// The folded distance of the HD Elite star (fs_weather kind 10) equals the distance to the nearest of the ten
	// edges of Star_Vertices, negative inside, at the display scales 1, 2 and 3 and the border radii of scale 2.
	{
		float const radii[4][2] = { { 3.6f, 1.55f }, { 7.2f, 3.1f }, { 10.8f, 4.65f }, { 7.2f + 1.38f, 3.1f + 1.38f } };
		float worst = 0.0f;
		bool sign_ok = true;
		for (auto const & rr : radii) {
			float v[20] = {};
			Star_Vertices(0.0f, 0.0f, rr[0], rr[1], v);
			for (int iy = -64; iy <= 64; iy++) {
				for (int ix = -64; ix <= 64; ix++) {
					float const px = ix * rr[0] * (1.6f / 64.0f) + 0.013f, py = iy * rr[0] * (1.6f / 64.0f) + 0.007f;
					float best = 1e9f;
					bool inside = false;
					for (int e = 0; e < 10; e++) {
						float const ax = v[e * 2], ay = v[e * 2 + 1];
						float const bx = v[((e + 1) % 10) * 2], by = v[((e + 1) % 10) * 2 + 1];
						float const abx = bx - ax, aby = by - ay;
						float const t = std::clamp(((px - ax) * abx + (py - ay) * aby) / (abx * abx + aby * aby), 0.0f, 1.0f);
						best = std::min(best, std::hypot(px - ax - abx * t, py - ay - aby * t));
						if ((ay > py) != (by > py) && px < ax + (py - ay) * abx / aby) {
							inside = !inside;
						}
					}
					float const want = inside ? -best : best;
					float const got = Star_Signed_Distance(px, py, rr[0], rr[1]);
					worst = std::max(worst, std::fabs(got - want));
					if (best > 0.01f && (got < 0.0f) != inside) {
						sign_ok = false;
					}
				}
			}
		}
		Check(worst < 0.002f, "the folded star distance matches the nearest of the ten edges");
		Check(sign_ok, "the folded star distance is negative exactly inside the star");
		Check(std::fabs(Star_Signed_Distance(0.0f, -7.2f, 7.2f, 3.1f)) < 1e-4f, "the top tip lies on the star's outline");
		Check(std::fabs(Star_Signed_Distance(0.0f, 0.0f, 7.2f, 3.1f) + 3.1f) < 1e-3f, "the centre lies inside by the inner radius (the inner corners are nearest)");
	}

	// Recorded zoomed indicators preserve 1:1 display-pixel strokes, stars, badges, brackets, and text runs
	// across both magnified zoom submission (4x / 2.5x) and skipped-zoom 1x fallback submission.
	{
		struct TestVertex
		{
			float X, Y, U, V, Kind, P0, P1, P2, R, G, B, A;
		};
		std::vector<UnitIndRecorded::Primitive> list;
		// 0: 8x1 display-pixel text glyph run anchored at world (100, 200).
		list.push_back(UnitIndRecorded::Make_Anchored_Quad(100.0f, 200.0f,
			-12.0f, -5.0f, -4.0f, -5.0f, -4.0f, -4.0f, -12.0f, -4.0f, 1.0f, 1.0f, 1.0f, 1.0f));
		// 1: Elite rank star anchored at world (100.5, 200.5) with display-pixel radii.
		list.push_back(UnitIndRecorded::Make_Star(100.5f, 200.5f, 3.6f, 1.588f, 0.75f, 0.9f, 0.6f, 0.1f, 1.0f));
		// 2: Medic / veteran badge anchored stroke (6 px span, 0.75 px half-width in display pixels).
		list.push_back(UnitIndRecorded::Make_Anchored_Line(100.5f, 200.5f, -3.0f, 0.0f, 3.0f, 0.0f, 0.75f, 1.0f, 0.2f, 0.2f, 1.0f));
		// 3: Selection bracket world line (8 tactical px span, 0.60 display-px half-width, depth-tested).
		list.push_back(UnitIndRecorded::Make_World_Line(90.5f, 180.5f, 98.5f, 180.5f, 0.60f, false, 1.0f, 1.0f, 1.0f, 1.0f, 12000.0f, 12020.0f));
		// 4: World-scaled wrench stroke (10 tactical px span, 1.20 world-px half-width).
		list.push_back(UnitIndRecorded::Make_World_Line(100.0f, 200.0f, 110.0f, 200.0f, 1.20f, true, 0.8f, 0.8f, 0.9f, 1.0f));
		// 5: Health bar world quad (36x3 tactical px).
		list.push_back(UnitIndRecorded::Make_World_Quad(81.0f, 172.0f, 117.0f, 172.0f, 117.0f, 175.0f, 81.0f, 175.0f, 0.2f, 0.9f, 0.2f, 1.0f));

		std::vector<TestVertex> v_zoom, v_fb;
		UnitIndRecorded::Project_Primitives(list, 40.0f, 20.0f, 4.0f, 4.0f, 7u, v_zoom);
		UnitIndRecorded::Project_Primitives(list, 16.0f, 8.0f, 1.0f, 1.0f, 7u, v_fb);

		Check(v_zoom.size() == 24 && v_fb.size() == 24, "both 4x zoom and 1x fallback emit all 6 indicator primitives");
		// Text run remains 8x1 display pixels in both 4x zoom and 1x fallback.
		Check(std::fabs((v_zoom[1].X - v_zoom[0].X) - 8.0f) < 1e-4f && std::fabs((v_zoom[2].Y - v_zoom[1].Y) - 1.0f) < 1e-4f,
			"4x zoom text run keeps 8x1 display-pixel glyph dimensions");
		Check(std::fabs((v_fb[1].X - v_fb[0].X) - 8.0f) < 1e-4f && std::fabs((v_fb[2].Y - v_fb[1].Y) - 1.0f) < 1e-4f
			&& std::fabs(v_fb[0].X - (16.0f + 100.0f - 12.0f)) < 1e-4f,
			"1x fallback text run keeps exact 8x1 display-pixel glyph dimensions without 4x shrinkage");
		// Elite star radii stay 1:1 display pixels in both 4x zoom and 1x fallback.
		Check(std::fabs(v_zoom[4].P0 - 3.6f) < 1e-4f && std::fabs(v_fb[4].P0 - 3.6f) < 1e-4f
			&& std::fabs(v_fb[4].P1 - 1.588f) < 1e-4f && std::fabs(v_fb[4].P2 - 0.75f) < 1e-4f,
			"elite rank star keeps 1:1 display-pixel outer, inner and outline radii on 1x fallback");
		// Medic / veteran anchored stroke keeps 6 px span (P1 = len + 2 = 8) and 0.75 px half-width.
		Check(std::fabs(v_zoom[8].P0 - 0.75f) < 1e-4f && std::fabs(v_zoom[8].P1 - 8.0f) < 1e-4f
			&& std::fabs(v_fb[8].P0 - 0.75f) < 1e-4f && std::fabs(v_fb[8].P1 - 8.0f) < 1e-4f,
			"anchored badge stroke keeps 1:1 display-pixel length and stroke width in 4x and 1x fallback");
		// Selection bracket scales world span (32 px at 4x, 8 px at 1x) while keeping 0.60 px display stroke and depth test.
		Check(std::fabs(v_zoom[12].P0 - 0.60f) < 1e-4f && std::fabs(v_zoom[12].P1 - 34.0f) < 1e-4f && std::fabs(v_zoom[12].Kind - 5.0f) < 1e-4f
			&& std::fabs(v_fb[12].P0 - 0.60f) < 1e-4f && std::fabs(v_fb[12].P1 - 10.0f) < 1e-4f && std::fabs(v_fb[12].Kind - 5.0f) < 1e-4f,
			"depth-tested bracket keeps 1:1 display stroke width across 4x zoom and 1x fallback");
		// World-scaled wrench stroke scales half-width by zoom (4.80 px at 4x, 1.20 px at 1x).
		Check(std::fabs(v_zoom[16].P0 - 4.80f) < 1e-4f && std::fabs(v_fb[16].P0 - 1.20f) < 1e-4f,
			"world-sprite wrench stroke scales with 4x zoom and returns to 1x on fallback");
		// World health bar quad scales by zoom (144x12 at 4x, 36x3 at 1x).
		Check(std::fabs((v_zoom[21].X - v_zoom[20].X) - 144.0f) < 1e-4f && std::fabs((v_fb[21].X - v_fb[20].X) - 36.0f) < 1e-4f,
			"world health bar quad scales to 4x when zoomed and 1x on fallback");

		// #20/#40 Waypoint anchored diamond + marker + label keep constant display-space proportions across 1x and 4x zoom
		// while world-projected path segments scale 4x.
		std::vector<UnitIndRecorded::Primitive> wp;
		wp.push_back(UnitIndRecorded::Make_Anchored_Line(100.5f, 200.5f, 0.0f, -3.3f, 5.5f, 0.0f, 0.85f, 1.0f, 1.0f, 1.0f, 1.0f));
		wp.push_back(UnitIndRecorded::Make_Anchored_Quad(100.5f, 200.5f, -1.0f, -1.0f, 1.0f, -1.0f, 1.0f, 1.0f, -1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f));
		wp.push_back(UnitIndRecorded::Make_Anchored_Quad(100.0f, 200.0f, -3.5f, -18.0f, 4.5f, -18.0f, 4.5f, -10.0f, -3.5f, -10.0f, 1.0f, 1.0f, 1.0f, 1.0f));
		wp.push_back(UnitIndRecorded::Make_World_Line(100.5f, 200.5f, 140.5f, 200.5f, 0.75f, false, 1.0f, 1.0f, 1.0f, 1.0f));
		std::vector<TestVertex> wp_1x, wp_4x;
		UnitIndRecorded::Project_Primitives(wp, 0.0f, 0.0f, 1.0f, 1.0f, 0xffff, wp_1x);
		UnitIndRecorded::Project_Primitives(wp, 0.0f, 0.0f, 4.0f, 4.0f, 0xffff, wp_4x);
		Check(wp_1x.size() == 16 && wp_4x.size() == 16
			&& std::fabs(wp_1x[0].P1 - wp_4x[0].P1) < 1e-4f
			&& std::fabs((wp_4x[8].Y - (4.0f * 200.0f)) - (-18.0f)) < 1e-4f
			&& std::fabs((wp_4x[12].P1 - 2.0f) - 4.0f * (wp_1x[12].P1 - 2.0f)) < 1e-3f,
			"waypoint diamond and label stay display-space anchored across zoom while path segments scale with world");
	}

	// #30 Grounded 3D selection footprint & floating health/rank bar above 3D mesh top.
	{
		float const flat_lo[3] = { -12.0f, -8.0f, 0.0f };
		float const flat_hi[3] = {  12.0f,  8.0f, 12.0f };
		float const tall_lo[3] = { -14.0f, -12.0f, 0.0f };
		float const tall_hi[3] = {  14.0f,  12.0f, 52.0f };

		float const flat_top = Projected_Top_Offset(flat_lo, flat_hi, 0.0f);
		float const tall_top = Projected_Top_Offset(tall_lo, tall_hi, 0.0f);
		Check(flat_top < 0.0f && tall_top < flat_top - 30.0f,
			"projected 3D mesh top is higher (more negative) for tall walkers/domes than flat hulls");

		// Low-profile tank stays at stock center Y; tall walker floats cleanly above mesh top.
		int const flat_y = Floating_Unit_Center_Y(200, false, flat_top, 5, 4);
		int const tall_y = Floating_Unit_Center_Y(200, false, tall_top, 5, 4);
		Check(flat_y == 200, "flat 3D vehicle keeps stock health bar anchor Y");
		Check(tall_y < 200 && (tall_y - 28 + 5) <= (200 + (int)std::floor(tall_top) - 4),
			"tall 3D walker floats health bar cleanly above projected 3D mesh top");

		// Viewport-top clamping prevents unit floating bar from clipping above TacticalRect top edge.
		int const near_top_unit_y = Floating_Unit_Center_Y(40, false, tall_top, 5, 4, 2);
		Check(near_top_unit_y - 28 == 2,
			"floating unit bar clamps cleanly to viewport top edge near top of screen");
		int const offscreen_unit_y = Floating_Unit_Center_Y(10, false, tall_top, 5, 4, 2);
		Check(offscreen_unit_y == 10,
			"unit already above viewport top is not lifted further or pushed downward");

		// Footprint half-leptons scale cleanly with mesh extent and clamp to tactical bounds.
		int const small_fp = Unit_Footprint_Half_Leptons(flat_lo, flat_hi);
		float const huge_lo[3] = { -30.0f, -30.0f, 0.0f };
		float const huge_hi[3] = {  30.0f,  30.0f, 60.0f };
		int const huge_fp = Unit_Footprint_Half_Leptons(huge_lo, huge_hi);
		Check(small_fp >= 88 && small_fp < huge_fp && huge_fp == 176,
			"3D unit grounded footprint half-leptons scale with mesh span and clamp cleanly");

		// Full slanted building & Core Defender block bar clearance (lowest block + side face + outline).
		BlockBarVerticalBounds const b16 = Block_Bar_Vertical_Bounds(200, 16, 1.0f, false);
		Check(b16.TopY < 200.0f && b16.BottomY > 234.0f,
			"16-block slanted bar vertical bounds include lowest block, side face, and outline");

		Check(Floating_Block_Bar_Lift(150, 6, 180, 1.0f, false, 4, 2) == 0,
			"3D building block bar does not lift when complete slanted strip already clears mesh top");

		int const lift_16 = Floating_Block_Bar_Lift(200, 16, 180, 1.0f, false, 4, 2);
		BlockBarVerticalBounds const lifted_16 = Block_Bar_Vertical_Bounds(200 + lift_16, 16, 1.0f, false);
		Check(lift_16 < -50 && (int)std::ceil(lifted_16.BottomY) <= 180 - 4 && (int)std::floor(lifted_16.TopY) >= 2,
			"16-block slanted bar lifts so its lowest block and side face clear the 3D mesh top by 4 px");

		// Tall spire requiring >96 px lift (previously clipped into mesh by hardcoded -96 cap) clears cleanly.
		int const spire_lift = Floating_Block_Bar_Lift(320, 18, 220, 1.0f, false, 4, 2);
		BlockBarVerticalBounds const lifted_spire = Block_Bar_Vertical_Bounds(320 + spire_lift, 18, 1.0f, false);
		Check(spire_lift < -96 && (int)std::ceil(lifted_spire.BottomY) <= 220 - 4 && (int)std::floor(lifted_spire.TopY) >= 2,
			"tall 3D spire lifts beyond 96 px so complete slanted strip clears mesh top cleanly");

		// Viewport top clamping prevents building block bar from clipping above TacticalRect top edge.
		int const clamped_lift = Floating_Block_Bar_Lift(40, 16, 20, 1.0f, false, 4, 2);
		BlockBarVerticalBounds const clamped_bounds = Block_Bar_Vertical_Bounds(40 + clamped_lift, 16, 1.0f, false);
		Check(clamped_lift < 0 && (int)std::floor(clamped_bounds.TopY) == 2,
			"floating slanted block bar clamps cleanly to viewport top edge without clipping off-screen");

		// A structure's bar rises only for what stands under it. The refinery's: 18 blocks from (-9, -84) down to (-77, -50) about
		// the middle of its four by three cells, its stacks 71 px over that middle at x -42.
		float const front = Block_Bar_Front_Line(-9, -84);
		BlockBarVerticalBounds const refinery = Block_Bar_Vertical_Bounds(-84, 18);
		Check(std::fabs(front - (refinery.BottomY + 0.5f * (-9.0f + 1.9f - 4.0f * 18.0f + 1.8f))) < 1e-3f,
			"the slanted bar's front line runs through its lowest corner");
		Check(Block_Bar_Lift_Over(-9, -84, 18, front + 4.5f, 1.0f, false, 4, -500) == 0
			&& Block_Bar_Lift_Over(-9, -84, 18, front + 40.0f, 1.0f, false, 4, -500) == 0,
			"a model below the bar's front line leaves the bar in its place");
		int const over_stacks = Block_Bar_Lift_Over(-9, -84, 18, -71.0f - 21.0f, 1.0f, false, 4, -500);
		Check(over_stacks <= -11 && over_stacks >= -13, "the refinery's stacks lift the bar by a dozen pixels, not by the height of its box");
		Check(Block_Bar_Lift_Over(100, 40, 16, -300.0f, 1.0f, false, 4, 2) == clamped_lift, "a lifted bar stops at the viewport's top edge");

		// The pips of buildings and the Core Defender lie on the ground along the near edge of the footprint.
		int bpip_y = 0, bctr_y = 0;
		Floating_Pip_And_Insignia_Y(STYLE_BLOCKS, 300, 330, -60, bpip_y, bctr_y, 2);
		Check(bpip_y == 330 && bctr_y == 300,
			"building and Core Defender pips and veterancy insignia keep their place under a lifted block bar");

		int upip_y = 0, uctr_y = 0;
		Floating_Pip_And_Insignia_Y(STYLE_UNIT, 200, 210, -26, upip_y, uctr_y, 2);
		Check(upip_y == 200 - 26 - 18 && uctr_y == 200 - 26,
			"standard 3D unit tucks pips under floating horizontal bar and lifts veterancy insignia");
	}

	// #39 Concave polygon triangulation (e.g. hudicons.h "REPAIR" open-jaw wrench).
	{
		// Concave L-shape (6 vertices) -> 4 triangles.
		float const l_poly[12] = { 0.0f, 0.0f, 4.0f, 0.0f, 4.0f, 1.0f, 1.0f, 1.0f, 1.0f, 4.0f, 0.0f, 4.0f };
		std::vector<int> tris;
		Triangulate_Polygon(l_poly, 6, tris);
		double area = 0.0;
		for (size_t i = 0; i + 2 < tris.size(); i += 3) {
			float const x0 = l_poly[tris[i] * 2], y0 = l_poly[tris[i] * 2 + 1];
			float const x1 = l_poly[tris[i + 1] * 2], y1 = l_poly[tris[i + 1] * 2 + 1];
			float const x2 = l_poly[tris[i + 2] * 2], y2 = l_poly[tris[i + 2] * 2 + 1];
			area += 0.5 * std::fabs((x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0));
		}
		Check(tris.size() == 12 && std::fabs(area - 7.0) < 1e-4,
			"concave polygon triangulation emits exact triangles matching true area without filling notches");

		// Actual 14-vertex HudIcons[0] ("REPAIR") polygon in normal and reversed winding.
		HudIconEntry const & repair_icon = HudIcons[0];
		HudIconElement const & repair_elem = HudIconElements[repair_icon.First];
		float const * const repair_pts = HudIconPoints + repair_elem.Start * 2;
		int const repair_n = (int)repair_elem.Count;
		double repair_poly_area2 = 0.0;
		for (int i = 0; i < repair_n; ++i) {
			int const j = (i + 1) % repair_n;
			repair_poly_area2 += (double)repair_pts[i * 2] * (double)repair_pts[j * 2 + 1]
				- (double)repair_pts[j * 2] * (double)repair_pts[i * 2 + 1];
		}
		double const repair_true_area = 0.5 * std::fabs(repair_poly_area2);

		auto verify_repair_triangulation = [&](float const * pts, int n) -> bool {
			std::vector<int> t;
			Triangulate_Polygon(pts, n, t);
			if (t.size() != (size_t)(n - 2) * 3u) return false;
			double tri_area = 0.0;
			for (size_t i = 0; i + 2 < t.size(); i += 3) {
				int const a = t[i], b = t[i + 1], c = t[i + 2];
				if (a < 0 || a >= n || b < 0 || b >= n || c < 0 || c >= n) return false;
				double const ta = 0.5 * std::fabs(
					(double)(pts[b * 2] - pts[a * 2]) * (double)(pts[c * 2 + 1] - pts[a * 2 + 1]) -
					(double)(pts[c * 2] - pts[a * 2]) * (double)(pts[b * 2 + 1] - pts[a * 2 + 1]));
				if (ta <= 1.0e-4) return false;
				tri_area += ta;
			}
			return std::fabs(tri_area - repair_true_area) < 1.0e-3;
		};

		float repair_rev[28] = {};
		for (int i = 0; i < repair_n && i < 14; ++i) {
			repair_rev[i * 2] = repair_pts[(repair_n - 1 - i) * 2];
			repair_rev[i * 2 + 1] = repair_pts[(repair_n - 1 - i) * 2 + 1];
		}
		Check(repair_n == 14 && verify_repair_triangulation(repair_pts, repair_n),
			"HudIcons[0] REPAIR 14-vertex polygon triangulates into 12 non-degenerate triangles with exact area");
		Check(repair_n == 14 && verify_repair_triangulation(repair_rev, repair_n),
			"reversed-winding HudIcons[0] REPAIR polygon triangulates into 12 non-degenerate triangles with exact area");

		// Degenerate collinear polygon emits zero triangles (including final-triangle degeneracy guard).
		float const col_poly[8] = { 0.0f, 0.0f, 2.0f, 0.0f, 4.0f, 0.0f, 6.0f, 0.0f };
		std::vector<int> deg_tris;
		Triangulate_Polygon(col_poly, 4, deg_tris);
		Check(deg_tris.empty(), "degenerate collinear polygon emits no zero-area triangles");
	}

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
