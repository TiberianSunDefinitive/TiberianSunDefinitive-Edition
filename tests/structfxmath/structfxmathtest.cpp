/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The arithmetic of the standing structure effects: an upgrade settling, the vents of the cooling towers, the depth and
// wind of their plumes, the refinery's flame and its steam while a harvester unloads.

#include "structfxmath.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>


namespace {

using namespace StructFxMath;

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Test_Drop(void)
{
	DropPose const start = Drop_Pose(0.0f, 1.0f);
	Check(start.Active && start.LiftPx == DROP_LIFT_PX && start.Opacity == 0.0f, "an upgrade appears above its place, unseen");
	DropPose const end = Drop_Pose(DROP_S, 1.0f);
	Check(!end.Active, "it rests in place once the drop is over");
	Check(!Drop_Pose(0.2f, 0.0f).Active, "strength 0 leaves the upgrade where it is");
	Check(Drop_Pose(0.0f, 2.0f).LiftPx == 2.0f * DROP_LIFT_PX && Drop_Pose(0.0f, 5.0f).LiftPx == 2.0f * DROP_LIFT_PX, "strength raises the start, to twice at most");
	bool down = true;
	bool in = true;
	float lift = 1.0e9f;
	float opacity = -1.0f;
	for (int i = 0; i < 100; i++) {
		DropPose const p = Drop_Pose(DROP_S * static_cast<float>(i) / 100.0f, 1.0f);
		down = down && p.Active && p.LiftPx <= lift;
		in = in && p.Opacity >= opacity && p.Opacity <= 1.0f;
		lift = p.LiftPx;
		opacity = p.Opacity;
	}
	Check(down, "it only ever comes down");
	Check(in, "it only ever fades in");
	Check(lift < 0.01f, "it is in place at the end of the drop");
	Check(Drop_Pose(DROP_S * (DROP_FADE_SHARE + 0.05f), 1.0f).Opacity == 1.0f, "it is fully seen before it lands");
}


// Frames of a burst at 15 a second in which the piece is plainly above its place: half seen or more, 10 pixels up or more.
int Frames_Clearly_Above(int look)
{
	int n = 0;
	for (int f = 0; f < 60; f++) {
		DropPose const p = Drop_Pose_Look(static_cast<float>(f) / 15.0f, 1.0f, look);
		if (p.Active && p.Opacity >= 0.5f && p.LiftPx >= 10.0f) {
			n++;
		}
	}
	return(n);
}


void Test_Drop_Looks(void)
{
	Check(Drop_Look_Index(-1) == DROP_LOOK_DEFAULT && Drop_Look_Index(DROP_LOOK_COUNT) == DROP_LOOK_DEFAULT && Drop_Look_Index(2) == 2,
		"an unknown look is the default");
	Check(DROP_LOOK_DEFAULT == 4, "the default is the quick high drop");
	Check(DROP_LOOKS[4].Seconds == DROP_READY_S && DROP_LOOKS[4].LiftPx == DROP_LOOKS[1].LiftPx,
		"it starts as high as 26.12.14's drop over stock Component Tower readiness ticks");
	Check(Drop_Pose_Look(0.5f, 1.0f, 0).LiftPx == Drop_Pose(0.5f, 1.0f).LiftPx, "look 0 is the first drop");
	Check(!DROP_LOOKS[0].SeenClock && DROP_LOOKS[1].SeenClock && DROP_LOOKS[2].SeenClock && DROP_LOOKS[3].SeenClock && !DROP_LOOKS[4].SeenClock,
		"looks 1 to 3 follow the seen clock while looks 0 and 4 follow game ticks");
	Check(DROP_LOOKS[1].LiftPx > DROP_LOOKS[0].LiftPx && DROP_LOOKS[2].LiftPx > DROP_LOOKS[1].LiftPx
		&& DROP_LOOKS[1].Seconds > DROP_LOOKS[0].Seconds && DROP_LOOKS[2].Seconds > DROP_LOOKS[1].Seconds,
		"looks 1 and 2 start higher and last longer");
	for (int look = 1; look < DROP_LOOK_COUNT; look++) {
		DropLook const & l = DROP_LOOKS[look];
		DropPose const start = Drop_Pose_Look(0.0f, 1.0f, look);
		Check(start.Active && start.LiftPx == l.LiftPx && start.Opacity == 0.0f, "it appears at its full height, unseen");
		Check(!Drop_Pose_Look(l.Seconds, 1.0f, look).Active, "it rests in place once the drop is over");
		Check(!Drop_Pose_Look(-0.1f, 1.0f, look).Active, "nothing is posed before the install");
		Check(!Drop_Pose_Look(0.2f, 0.0f, look).Active, "strength 0 leaves the upgrade where it is");
		Check(Drop_Pose_Look(0.0f, 5.0f, look).LiftPx == 2.0f * l.LiftPx, "strength raises the start, to twice at most");
		bool down = true;
		bool in = true;
		float lift = 1.0e9f;
		float opacity = -1.0f;
		for (int i = 0; i < 200; i++) {
			DropPose const p = Drop_Pose_Look(l.Seconds * static_cast<float>(i) / 200.0f, 1.0f, look);
			down = down && p.Active && p.LiftPx <= lift;
			in = in && p.Opacity >= opacity && p.Opacity <= 1.0f;
			lift = p.LiftPx;
			opacity = p.Opacity;
		}
		Check(down, "it only ever comes down");
		Check(in, "it only ever fades in");
		Check(lift < 0.05f, "it is in place at the end of the drop");
		Check(Drop_Pose_Look(l.Seconds * (l.FadeShare + 0.01f), 1.0f, look).Opacity == 1.0f, "it is fully seen before it lands");
	}
	Check(Drop_Pose_Look(DROP_LOOKS[1].Seconds * 0.25f, 1.0f, 1).LiftPx == DROP_LOOKS[1].LiftPx, "look 1 waits at the top before it comes down");
	Check(Drop_Pose_Look(DROP_LOOKS[3].Seconds * 0.3f, 1.0f, 3).Opacity < 1.0f && Drop_Pose_Look(DROP_LOOKS[3].Seconds * 0.3f, 1.0f, 3).LiftPx < DROP_LOOKS[3].LiftPx,
		"look 3 is still fading in as it comes down");
	int const seen0 = Frames_Clearly_Above(0);
	int const seen1 = Frames_Clearly_Above(1);
	int const seen2 = Frames_Clearly_Above(2);
	int const seen4 = Frames_Clearly_Above(4);
	std::printf("frames plainly above the place at 15 a second: look 0 %d, look 1 %d, look 2 %d, look 3 %d, look 4 %d\n", seen0, seen1, seen2, Frames_Clearly_Above(3), seen4);
	Check(seen0 <= 3 && seen1 >= 15 && seen2 > seen1, "the higher looks are plainly seen for longer");
	Check(seen4 >= 4 && seen4 < seen1, "the default is clearly seen coming down and lands faster than look 1");
}


void Test_Drop_Depth(void)
{
	Check(Drop_Depth_Px(0) == 0, "a seated piece keeps its depth");
	Check(Drop_Depth_Px(-4) == 0, "no lift, no change");
	Check(Drop_Depth_Px(1) == -2 && Drop_Depth_Px(3) == -4 && Drop_Depth_Px(96) == -128,
		"a lifted piece keeps its seat's key and comes a third of its lift nearer, rounded up");
	/*
	 * An upright face whose foot is dy rows behind (above) the seat's foot has, at a screen row h pixels above its own foot,
	 * the key foot_key(seat) + dy - h / 3 (ground keys rise one a row up, ZGRAD_90DEG takes a third a row off). The piece's
	 * pixel j rows above its own foot, drawn L higher, overlaps that face where h = j + L + dy. Its key is
	 * foot_key(seat) - j / 3 plus what the lift adds beyond keeping the seat's key.
	 */
	bool behind_stays_behind = true;
	bool front_stays_front = true;
	bool clipped_before = false;
	for (int lift = 1; lift <= 192; lift++) {
		int const extra = Drop_Depth_Px(lift) + lift;		// Beyond keeping the seat's key.
		for (int j = 0; j <= 60; j += 6) {
			for (int dy = 1; dy <= 120; dy++) {
				int const h_back = j + lift + dy;
				float const back_face = static_cast<float>(dy) - static_cast<float>(h_back) / 3.0f;
				float const piece = -static_cast<float>(j) / 3.0f + static_cast<float>(extra);
				behind_stays_behind = behind_stays_behind && piece < back_face;
				clipped_before = clipped_before || (-static_cast<float>(j) / 3.0f >= back_face);
				int const h_front = j + lift - dy;
				if (h_front >= 0 && dy >= 2) {	// One row in front of the seat it may tie (the rounding favours the piece).
					float const front_face = -static_cast<float>(dy) - static_cast<float>(h_front) / 3.0f;
					front_stays_front = front_stays_front && front_face < piece;
				}
			}
		}
	}
	Check(clipped_before, "keeping only the seat's key let a tall part behind the seat hide the piece");
	Check(behind_stays_behind, "an upright part behind the seat never covers the piece on its way down");
	Check(front_stays_front, "an upright part in front of the seat still covers it");
}


void Test_Drop_Clock(void)
{
	Check(Drop_Clock(4.0, 1.0, true) == 1.0f, "at a fast game speed the drop follows the clock on the wall");
	Check(Drop_Clock(0.5, 1.0, true) == 0.5f, "at a slow game speed it keeps pace with the game");
	Check(Drop_Clock(4.0, 1.0, false) == 4.0f, "the first look follows game seconds only");
	Check(Drop_Clock(2.0, 2.0, true) == 2.0f, "equal clocks (a checksum run) give that time");
}


void Test_Vents(void)
{
	Check(Vents_For("NAPOWR") != nullptr && Vents_For("NAPOWR")->Kind == VENT_STEAM, "the Nod power plant steams");
	Check(Vents_For("NTPOWR") == Vents_For("NAPOWR"), "any theater's art of it does");
	Check(Vents_For("napowr") == Vents_For("NAPOWR"), "case does not matter");
	Check(Vents_For("NAAPWR") != nullptr && Vents_For("NAAPWR")->Count == 3, "the advanced power plant has three towers");
	Check(Vents_For("GAPOWR") != nullptr && Vents_For("GAPOWR")->Kind == VENT_STEAM, "the GDI power plant steams");
	Check(Vents_For("NAREFN") != nullptr && Vents_For("NAREFN")->Kind == VENT_FLARE, "the refinery has a flare stack");
	Check(Vents_For("GAPOWRUP") == nullptr, "an upgrade's art is not its structure's");
	Check(Vents_For("GAWEAP") == nullptr && Vents_For("NAPOW") == nullptr && Vents_For(nullptr) == nullptr, "other art has no vents");
	Check(Factory_Vents_For("NAWEAP") != nullptr && Factory_Vents_For("NTWEAP") == Factory_Vents_For("NAWEAP")
		&& Factory_Vents_For("NAWEAP")->Count == 2 && Factory_Vents_For("NAWEAP")->Kind == VENT_FACTORY, "the Nod war factory's two stacks steam, in any theater");
	Check(Factory_Vents_For("GAWEAP") != nullptr && Factory_Vents_For("GTWEAP") == Factory_Vents_For("GAWEAP")
		&& Factory_Vents_For("GAWEAP")->Count == 2 && Factory_Vents_For("GAWEAP")->Kind == VENT_FACTORY && Factory_Vents_For("GAWEAP") != Factory_Vents_For("NAWEAP"),
		"the GDI war factory's two roof fans steam, in any theater");
	Check(Factory_Vents_For("NAPOWR") == nullptr && Vents_For("NAWEAP") == nullptr, "a power plant is no factory, a factory no tower");
	Check(Factory_Vents_For("GAWEAP")->Vents[0].Dx > Factory_Vents_For("GAWEAP")->Vents[1].Dx
		&& Factory_Vents_For("GAWEAP")->Vents[0].Dy < Factory_Vents_For("GAWEAP")->Vents[1].Dy, "the right fan lies behind the left one");
	Check(Factory_Vents_For("NAWEAP")->Vents[0].Dy < Factory_Vents_For("NAWEAP")->Vents[1].Dy, "the tall stack's mouth is above the short one's");
	Check(Factory_Vents_For("GACNST") != nullptr && Factory_Vents_For("GTCNST") == Factory_Vents_For("GACNST")
		&& Factory_Vents_For("GACNST")->Count == 1 && Factory_Vents_For("GACNST")->Kind == VENT_YARD && Vents_For("GACNST") == nullptr,
		"the Construction Yard's one stack vents, in any theater");
	Check(FACTORY_PUFF_HALF > Factory_Vents_For("NAWEAP")->Vents[0].HalfPx && FACTORY_PUFF_HALF > Factory_Vents_For("GACNST")->Vents[0].HalfPx,
		"factory and yard puffs grow larger than their narrow mouths");
	Check(Vents_For("XAPOWR") == nullptr, "the first letter counts");

	// The flare's light: projected the way Tactical::Coord_To_Pixel_Absolute does (48 x 24 pixel cells of 256 leptons),
	// its offset lands on the stack's column and on the stack's screen row, above it.
	Vent const stack = Vents_For("NAREFN")->Vents[0];
	LeptonOffset const o = Vent_Leptons(stack);
	float const px = static_cast<float>(o.X - o.Y) * 24.0f / 256.0f;
	float const py = static_cast<float>(o.X + o.Y) * 12.0f / 256.0f;
	Check(std::fabs(px - stack.Dx) < 0.5f, "the flare's light stands over the stack, not over the centre");
	Check(py == 0.0f && o.Z > 0, "and is lifted, not moved along the ground towards the viewer");
	LeptonOffset const none = Vent_Leptons(Vent{ 0.0f, 0.0f, 1.0f, 0.0f });
	Check(none.X == 0 && none.Y == 0 && none.Z == 0, "a vent at the centre adds nothing");

	Check(Dump_Vents_For("NAREFN") != nullptr && Dump_Vents_For("NTREFN") == Dump_Vents_For("NAREFN"), "the refinery steams while unloading, in any theater");
	Check(Dump_Vents_For("NAPOWR") == nullptr, "a power plant has no unloading steam");
	Vent const dump = Dump_Vents_For("NAREFN")->Vents[0];
	Check(std::fabs(dump.Dx - stack.Dx) > 10.0f, "the unloading steam does not come from the flame stack");
}


void Test_Plume_Depth(void)
{
	// The face through a mouth: at the mouth's centre it has the body's own key there (KeyPx below 0x8000 - row - height).
	Vent const v = Vents_For("NAPOWR")->Vents[0];
	float const yc = 500.0f;
	float const h = 15.0f;
	float const my = yc + v.Dy;
	float const key = 32768.0f - my + Face_Offset(v, yc, h, my, 0.0f);
	Check(std::fabs(key - (32768.0f - yc - h + v.KeyPx)) < 1.0e-3f, "the face has the body's key at the mouth");
	// A third of a key nearer per row up, as the body's z-shape and an upright sprite run.
	float const up = 32768.0f - (my - 9.0f) + Face_Offset(v, yc, h, my - 9.0f, 0.0f);
	Check(std::fabs((key - up) - 3.0f) < 1.0e-3f, "the face runs a third of a key nearer per row up");
	// 26.12.13 drew the puffs at -h - 30 on an upright box through their centre: behind the tower top by far.
	float const old_key = 32768.0f - my + (-h - 30.0f);
	Check(old_key - key > 80.0f, "the old plume depth lies behind the tower's top (the fault)");

	float const rim = 100.0f;
	DepthPair const above = Plume_Rel(80.0f, 99.0f, rim);
	Check(above.Top < 0.0f && above.Bottom < 0.0f, "a puff above the near rim stands in front of the stack");
	DepthPair const below = Plume_Rel(101.0f, 110.0f, rim);
	Check(below.Top > 0.0f && below.Bottom > 0.0f, "a puff below the near rim is behind the stack's face");
	DepthPair const across = Plume_Rel(90.0f, 106.0f, rim);
	float const at_rim = across.Top + (across.Bottom - across.Top) * (rim - 90.0f) / 16.0f;
	Check(across.Top < 0.0f && across.Bottom > 0.0f && std::fabs(at_rim) < 1.0e-3f, "a puff across the rim passes behind the face exactly at the rim");
	Check(across.Top >= -PLUME_CUT_MAX && across.Bottom <= PLUME_CUT_MAX, "and never stands far in front of or behind it");
	Check(across.Bottom - across.Top >= 16.0f * 2.0f, "the cut is sharp (keys change fast across the rim)");
}


void Test_Steam(void)
{
	float const cycle = STEAM_CYCLE_S;
	Check(std::fabs(cycle - 2.0f * STEAM_CYCLE_2612_S) < 1.0e-4f, "the steam runs at half of 26.12.13's pace");
	bool rises = true;
	bool grows = true;
	bool shown = true;
	for (int i = 0; i < STEAM_PUFFS; i++) {
		for (int s = 0; s < 50; s++) {
			float const now = 100.0f + cycle * static_cast<float>(s) / 50.0f;
			for (int w = 0; w <= 2; w++) {
				Puff const p = Steam_Puff(i, 8.0f, now, 0.3f, cycle, 0.5f * static_cast<float>(w));
				shown = shown && p.Age >= 0.0f && p.Age < 1.0f && p.Alpha >= 0.0f && p.Alpha <= STEAM_A;
				rises = rises && p.RisePx >= 0.0f && p.RisePx <= STEAM_RISE * 8.0f + STEAM_RISE_PX;
				grows = grows && p.RadiusPx >= 8.0f * 0.8f - 1.0e-4f && p.RadiusPx <= 8.0f * STEAM_GROW + 1.0e-4f && p.Stretch >= 1.0f;
			}
		}
	}
	Check(shown, "a puff's age and opacity stay in range");
	Check(rises, "a puff rises no higher than its column");
	Check(grows, "a puff widens from the mouth to its end size");
	Puff const young = Steam_Puff(0, 8.0f, 0.1f * cycle, 0.0f, cycle, 0.0f);
	Puff const old = Steam_Puff(0, 8.0f, 0.8f * cycle, 0.0f, cycle, 0.0f);
	Check(old.RisePx > young.RisePx && old.RadiusPx > young.RadiusPx && old.DriftPx > young.DriftPx, "an older puff is higher, wider and further downwind");
	Check(Steam_Puff(0, 8.0f, 0.0f, 0.0f, cycle, 0.0f).Alpha == 0.0f, "a puff leaves the mouth unseen");
	// The same moment of a puff's life takes twice as long to reach at the new pace.
	Puff const slow = Steam_Puff(0, 8.0f, 0.5f * cycle, 0.0f, cycle, 0.0f);
	Puff const fast = Steam_Puff(0, 8.0f, 0.5f * STEAM_CYCLE_2612_S, 0.0f, STEAM_CYCLE_2612_S, 0.0f);
	Check(std::fabs(slow.RisePx - fast.RisePx) < 1.0e-3f && std::fabs(slow.Age - 0.5f) < 1.0e-4f, "the rise is the same, only slower");

	// Wind: calm air leaves the plume nearly upright; a storm bends it over, stretches and thins it.
	Puff const calm = Steam_Puff(0, 11.0f, 0.9f * cycle, 0.0f, cycle, 0.0f);
	Puff const storm = Steam_Puff(0, 11.0f, 0.9f * cycle, 0.0f, cycle, 1.0f);
	Puff const breeze = Steam_Puff(0, 11.0f, 0.9f * cycle, 0.0f, cycle, 0.4f);
	Check(calm.DriftPx < 0.1f * calm.RisePx, "in calm air the plume stands nearly upright");
	Check(storm.DriftPx > storm.RisePx, "in a storm it leans further than it rises");
	Check(calm.DriftPx < breeze.DriftPx && breeze.DriftPx < storm.DriftPx, "the lean grows with the wind");
	Check(storm.RisePx < calm.RisePx && storm.Stretch > calm.Stretch && storm.Alpha < calm.Alpha, "the wind flattens, stretches and thins it");
	Check(calm.Stretch == 1.0f, "calm air does not stretch a puff");
	float wl = 0.0f;
	for (int i = 0; i < 15; i++) {
		wl = Wind_Follow(wl, 1.0f, 1.0f / 15.0f);
	}
	Check(wl > 0.3f && wl < 0.6f, "a sudden storm swings the plume over within a second or two, not at once");
	Check(Wind_Follow(0.4f, 0.4f, 1.0f) == 0.4f && Wind_Follow(0.2f, 1.0f, 0.0f) == 0.2f, "a steady wind or no time changes nothing");

	// The refinery's steam while a harvester unloads.
	float level = 0.0f;
	level = Dump_Level(level, true, 0.1f);
	Check(level > 0.0f && level < 1.0f, "the unloading steam comes up as the dump starts");
	level = Dump_Level(level, true, DUMP_RISE_S);
	Check(level == 1.0f, "and is full within a second");
	level = Dump_Level(level, false, 1.0f);
	Check(level > 0.0f && level < 1.0f, "it fades after the dump ends ...");
	level = Dump_Level(level, false, DUMP_FADE_S);
	Check(level == 0.0f && DUMP_FADE_S <= 4.0f, "... and is gone within a few seconds");
	Check(Dump_Level(0.5f, false, -1.0f) == 0.5f, "time running backwards changes nothing");
	Check(DUMP_A < 1.0f && Dump_Vents_For("NAREFN")->Vents[0].HalfPx < Vents_For("GAPOWR")->Vents[0].HalfPx, "it is thinner and smaller than a cooling tower's");

	// The refinery's flame follows the art's frames.
	Check(Flame_Strength(0.0f, 10.0f) == 0.0f && Flame_Strength(3.0f, 0.0f) == 0.0f, "an empty frame is no flame");
	Check(std::fabs(Flame_Strength(FLAME_FULL_HALF, FLAME_FULL_HEIGHT) - 1.0f) < 1.0e-4f, "the fullest frame burns at 1");
	Check(Flame_Strength(2.5f, 7.0f) < 0.5f && Flame_Strength(40.0f, 90.0f) <= 1.2f, "a small frame burns weakly, a big one at most 1.2");
	float f = 0.0f;
	for (int i = 0; i < 10; i++) {
		f = Flame_Follow(f, 10.0f, 1.0f / 30.0f);
	}
	Check(f > 9.0f && f <= 10.0f, "the flame reaches the art's frame within a third of a second");
	Check(Flame_Follow(4.0f, 10.0f, 0.0f) == 4.0f, "no time, no change");

	// The flame's look follows the art frame for frame: a billow as wide as the art's over a stem on the stack.
	FlameLook look;
	Check(!Flame_Look(-1, 0.0f, look) && !Flame_Look(FLAME_FRAMES, 0.0f, look), "a frame outside the art has no look");
	bool shaped = true;
	for (int i = 0; i < FLAME_FRAMES; i++) {
		FlameFrame const & f = FLAME_FRAME_TABLE[i];
		shaped = shaped && Flame_Look(i, f.BY - f.BRy, look);
		// The billow's fire (FLAME_BALL_SHARE of its quad) is as wide as the art's billow; the stem stands on the frame's bottom.
		shaped = shaped && std::fabs(look.BRx * FLAME_BALL_SHARE - f.BRx) < 1.0e-4f && look.BRy * FLAME_BALL_SHARE >= f.BRy - 1.0e-4f;
		shaped = shaped && look.Base == f.Base && look.BY < look.Base && look.SHalf > 0.0f && look.SHeight > 0.0f;
		shaped = shaped && f.BX > 60.0f && f.BX < 90.0f && f.Base <= 49.0f;
	}
	Check(shaped, "every art frame has a billow and a stem where the art's flame is");
	FlameLook first, full, late;
	Flame_Look(0, 42.0f, first);
	Flame_Look(6, 29.0f, full);
	Flame_Look(13, 22.0f, late);
	Check(first.BRx < full.BRx && std::fabs(full.BRx * FLAME_BALL_SHARE - FLAME_FULL_HALF) < 1.0e-4f, "the billow grows to the fullest frame's width");
	Check(late.BY < full.BY && late.SHeight > full.SHeight, "later frames climb off the stack");
	Check(first.Phase == 0.0f && late.Phase > full.Phase, "the billow cools through the burn");
	Check(FLAME_STEM_HEAT < 0.9f && FLAME_TINT_G < 1.0f && FLAME_TINT_B < FLAME_TINT_G, "the flame is orange, not white-yellow");
}

void Test_Connect_Sparks(void)
{
	DropLook const & def = DROP_LOOKS[DROP_LOOK_DEFAULT];
	Check(std::fabs(def.Seconds - DROP_READY_S) < 1.0e-4f && !def.SeenClock && def.FadeShare <= 0.16f && def.DescentStart <= 0.06f,
		"default upgrade drop matches AA_Delay game ticks and fades in quickly");
	float const custom_dur = 20.0f / 15.0f;
	Check(Drop_Pose_Look(DROP_READY_S, 1.0f, DROP_LOOK_DEFAULT, custom_dur).Active
		&& !Drop_Pose_Look(custom_dur, 1.0f, DROP_LOOK_DEFAULT, custom_dur).Active,
		"Drop_Pose_Look scales to a modded AA_Delay duration");
	Check(Connect_Flash(-0.01f) == 0.0f && Connect_Flash(CONNECT_FLASH_S) == 0.0f && Connect_Flash(CONNECT_FLASH_S + 0.1f) == 0.0f,
		"connection flash is zero outside its window");
	float const peak = Connect_Flash(0.015f);
	float const mid = Connect_Flash(0.055f);
	float const late = Connect_Flash(0.095f);
	Check(peak > 0.5f && peak > mid && mid > late && late > 0.0f,
		"connection flash peaks sharply after contact and decays monotonically");

	bool pre_off = true, post_off = true;
	for (int i = 0; i < CONNECT_SPARK_COUNT; i++) {
		pre_off = pre_off && !Connect_Spark(12345u, i, -0.01f, 8.0f).Live;
		post_off = post_off && !Connect_Spark(12345u, i, CONNECT_SPARK_S, 8.0f).Live;
	}
	Check(pre_off && post_off, "connection sparks are inactive before contact and after their window");

	int live = 0, left = 0, right = 0;
	bool local_ok = true;
	bool det_ok = true;
	for (float dt = 0.0f; dt < CONNECT_SPARK_S; dt += 0.02f) {
		for (int i = 0; i < CONNECT_SPARK_COUNT; i++) {
			ConnectSpark const a = Connect_Spark(4242u, i, dt, 8.0f);
			ConnectSpark const b = Connect_Spark(4242u, i, dt, 8.0f);
			det_ok = det_ok && a.Live == b.Live && a.HeadX == b.HeadX && a.HeadY == b.HeadY;
			if (!a.Live) {
				continue;
			}
			live++;
			if (a.HeadX < 0.0f) left++;
			if (a.HeadX > 0.0f) right++;
			local_ok = local_ok && std::hypot(a.HeadX, a.HeadY) <= 25.0f && std::hypot(a.TailX, a.TailY) <= 25.0f;
		}
	}
	bool gravity_ok = false;
	for (int i = 0; i < CONNECT_SPARK_COUNT && !gravity_ok; i++) {
		ConnectSpark const s0 = Connect_Spark(4242u, i, 0.06f, 8.0f);
		ConnectSpark const s1 = Connect_Spark(4242u, i, 0.11f, 8.0f);
		ConnectSpark const s2 = Connect_Spark(4242u, i, 0.16f, 8.0f);
		if (s0.Live && s1.Live && s2.Live) {
			float const accel = (s2.HeadY - s1.HeadY) - (s1.HeadY - s0.HeadY);
			gravity_ok = accel > 0.0f;
		}
	}
	Check(live > 0 && left > 0 && right > 0 && local_ok && det_ok && gravity_ok,
		"connection sparks spread symmetrically, stay localized, fall under gravity, and are deterministic");
}


}


int main(void)
{
	Test_Drop();
	Test_Drop_Looks();
	Test_Drop_Depth();
	Test_Drop_Clock();
	Test_Vents();
	Test_Plume_Depth();
	Test_Steam();
	Test_Connect_Sparks();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
