/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The support power cards at the centre left (hudsuperpack.h): packing, collapse, key numbers, grid and slide.

#include "hudsuperpack.h"
#include "hudmotion.h"

#include <cmath>
#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static bool Near(float a, float b, float within = 0.5f)
{
	return(std::fabs(a - b) <= within);
}

// The battlefield's centre at 2160 lines: the screen less the 96 u command bar, halved.
static float const MID = 1032.0f;

static void Test_Panel_Motion()
{
	HudMotion::Shift shift;
	shift.Begin(3, 180);
	Check(shift.Pixels(180, 24, false) == 24 && shift.Pixels(255, 24, false) == 12, "new content travels in from the right");
	shift.Begin(-1, 300);
	Check(shift.Pixels(300, 24, false) == -24 && !shift.Pixels(450, 24, false), "the return travels in from the left");
	shift.Begin(1, 500);
	Check(!shift.Pixels(500, 24, true) && !shift.Pixels(520, 24, false), "reduced motion also clears unfinished shifts");
	bool covered = true;
	for (bool vertical : {false, true}) {
		for (int offset = -32; offset <= 32; ++offset) {
			auto const crop = HudMotion::Cameo_Crop(offset, vertical, 117, 88);
			float const edge = vertical ? crop.Y : crop.X;
			float const centre = vertical ? crop.X : crop.Y;
			covered = covered && crop.W == crop.H && crop.W > 0 && crop.X >= 0 && crop.Y >= 0 &&
				crop.X + crop.W <= 1.0f && crop.Y + crop.H <= 1.0f &&
				Near(centre + crop.W * 0.5f, 0.5f, 1e-6f) &&
				Near(edge, offset < 0 ? 1.0f - crop.W : 0.0f, 1e-6f) &&
				Near((1.0f / crop.W - 1.0f) * (vertical ? 88 : 117), (float)std::abs(offset), 0.0001f);
		}
	}
	Check(covered, "production art fills its card in either direction without sampling neighbouring atlas frames");
	HudMotion::Motion motion;
	Check(motion.Sample(false, 0, false) == 0, "the closed panel starts hidden");
	Check(motion.Sample(true, 1000, false) == 0, "a panel opens at its button");
	float const partial = motion.Sample(true, 1070, false);
	Check(partial > 0 && partial < 0.5f, "opening follows the panel clock");
	Check(Near(motion.Sample(false, 1070, false), partial, 1e-6f), "closing mid-flight retraces the same path");
	Check(motion.Sample(false, 1140, false) == 0, "a reversed panel takes only the elapsed time to close");
	Check(motion.Sample(true, 1140, true) == 1 && motion.Sample(false, 1140, true) == 0, "reduced motion skips both directions");
	HudMotion::Motion wrap;
	wrap.Sample(true, 0xFFFFFFC0u, false);
	Check(wrap.Sample(true, 0xFFFFFFC0u + 200u, false) == 1, "panel motion survives timer wrap");
	Rect const origin(3, 320, 190, 32);
	Rect const target(3, 35, 590, 940);
	Check(HudMotion::Between(origin, target, 0) == origin && HudMotion::Between(origin, target, 1) == target, "drawer starts and ends at exact pixel bounds");
	for (int i = 0; i <= 100; i++) {
		auto const area = HudMotion::Between(origin, target, i / 100.0f);
		auto const sample = HudMotion::Sample_Area(area, target.Width, target.Height);
		if (area.X != origin.X || sample.X < 0 || sample.Y < 0 || sample.X + sample.Width > target.Width
			|| sample.Y + sample.Height > target.Height || std::abs(sample.Width * area.Height - sample.Height * area.Width) > area.Width) {
			Check(false, "drawer stays docked and preserves the sampled aspect ratio");
			break;
		}
	}
}


int main()
{
	Test_Panel_Motion();
	using namespace HudSuperPack;

	// Grid: four to a row, the second row above the first, the block centred on the battlefield.
	Check(Rows(0) == 0 && Rows(1) == 1 && Rows(4) == 1 && Rows(5) == 2 && Rows(8) == 2, "rows: four cards to a row, two rows for five to eight");
	Check(Near(MID + Block_Top(1), 970.0f) && Near(MID + Block_Top(1) + Block_Height(1), 1094.0f), "one row stands at 970..1094 u");
	Check(Near(MID + Block_Top(8), 904.0f) && Near(MID + Block_Top(8) + Block_Height(2), 1160.0f), "two rows stand at 904..1160 u");
	Box const first = Slot_Box(0, 5);
	Box const fifth = Slot_Box(4, 5);
	Box const fourth = Slot_Box(3, 8);
	Check(Near(first.X, 88.0f) && Near(MID + first.Y, 1036.0f), "with two rows card 1 keeps the lowest row, from x 88 u");
	Check(Near(fifth.X, 88.0f) && Near(MID + fifth.Y, 904.0f), "card 5 opens the row above");
	Check(Near(fourth.X, 88.0f + 3 * 136.0f) && Near(fourth.W, 128.0f) && Near(fourth.H, 124.0f), "cards 128 x 124 u, 8 u apart");
	Check(Near(MID + Slot_Box(0, 4).Y, 970.0f), "with one row card 1 is centred on the battlefield");
	Box const target = Target_Box();
	Check(Near(target.X, 16.0f) && Near(target.W, 64.0f) && Near(MID + target.Y, 970.0f) && Near(target.H, 124.0f), "the target is 64 x 124 u at x 16, y 970 u");
	Check(Near(CARDS_X, 88.0f) && Near(HIDDEN_X + CARD_W, 80.0f) && HIDDEN_X + CARD_W < CARDS_X, "a hidden card stands wholly left of the cards' clip");

	// Collapsed: the default GDI scene, five powers with the third READY.
	Card cards[MAX] = {};
	Place places[MAX] = {};
	cards[2].Ready = true;
	int hidden = Pack(cards, 5, false, places);
	Check(hidden == 4, "collapsed: four of five hidden");
	Check(places[2].Shown && places[2].Slot == 0 && places[2].Key == 1, "collapsed: the READY card is packed into slot 1 and fired by key 1");
	Check(!places[0].Shown && places[0].Key == 0 && !places[4].Shown, "collapsed: charging cards are hidden and have no key");
	Check(Key_To_Index(places, 5, 1) == 2, "key 1 fires the READY card, not the first in the list");
	Check(Key_To_Index(places, 5, 2) == -1 && Key_To_Index(places, 5, 0) == -1, "keys past the shown cards fire nothing");
	Box const rest_hidden = Rest_Box(places[4], 5);
	Check(Near(rest_hidden.X, HIDDEN_X) && Near(rest_hidden.Y, Slot_Box(4, 5).Y), "a hidden card waits at the edge on its own row");
	Check(Near(Rest_Box(places[2], 5).Y, Slot_Box(0, 5).Y), "a packed READY card keeps the lowest row's place");

	// A hidden card turning READY comes out by itself and takes the next number.
	cards[3].Ready = true;
	hidden = Pack(cards, 5, false, places);
	Check(hidden == 3 && places[3].Shown && places[3].Slot == 1 && places[3].Key == 2, "a card turning READY while hidden comes out with the next key; the count drops");

	// The card being aimed is shown while collapsed.
	cards[0].Aimed = true;
	hidden = Pack(cards, 5, false, places);
	Check(hidden == 2 && places[0].Shown && places[0].Key == 1 && places[2].Key == 2 && places[3].Key == 3, "the aimed card is shown and numbered in list order with the READY ones");

	// An active draining superweapon (e.g. Firestorm Defense) stays uncollapsed while active.
	cards[4].Active = true;
	hidden = Pack(cards, 5, false, places);
	Check(hidden == 1 && places[4].Shown && places[4].Slot == 3 && places[4].Key == 4, "an active superweapon card stays shown while collapsed and drops the hidden count");
	cards[4].Active = false;
	hidden = Pack(cards, 5, false, places);
	Check(hidden == 2 && !places[4].Shown && places[4].Key == 0, "once no longer active, the superweapon collapses again cleanly");

	// Revealed: every card in its own slot, numbered in list order.
	hidden = Pack(cards, 5, true, places);
	Check(hidden == 2, "revealed: the count still reports what the collapsed form hides");
	bool all = true;
	for (int index = 0; index < 5; index++) {
		all = all && places[index].Shown && places[index].Slot == index && places[index].Key == index + 1;
	}
	Check(all, "revealed: every card shown in its own slot, keys in list order");
	Check(Key_To_Index(places, 5, 3) == 2 && Key_To_Index(places, 5, 5) == 4, "revealed: key N fires the Nth card");

	// No card READY: only the target remains.
	Card none[MAX] = {};
	hidden = Pack(none, 8, false, places);
	bool any = false;
	for (int index = 0; index < 8; index++) any = any || places[index].Shown;
	Check(hidden == 8 && !any, "no card READY: every card hidden");

	// A GDI base of 26.12.21 with every power: ten cards, Firestorm the ninth. A limit of eight had left it out.
	int const TEN = 10;
	int const FIRESTORM = 8;
	Check(TEN <= MAX && Rows(TEN) == 3, "ten powers all have a card, in three rows");
	Card many[MAX] = {};
	hidden = Pack(many, TEN, true, places);
	Check(places[FIRESTORM].Shown && places[FIRESTORM].Slot == FIRESTORM && Near(Slot_Box(FIRESTORM, TEN).X, CARDS_X), "revealed: the ninth power opens the third row");
	bool apart = true;
	for (int a = 0; a < MAX; a++) {
		for (int b = a + 1; b < MAX; b++) {
			Box const one = Slot_Box(a, MAX);
			Box const two = Slot_Box(b, MAX);
			apart = apart && (one.X + one.W <= two.X || two.X + two.W <= one.X || one.Y + one.H <= two.Y || two.Y + two.H <= one.Y);
		}
	}
	Check(apart, "no two cards of a full list overlap");
	Check(Block_Height(Rows(MAX)) < 2.0f * MID, "a full list still fits the battlefield's height");
	many[FIRESTORM].Ready = true;
	hidden = Pack(many, TEN, false, places);
	Check(hidden == 9 && places[FIRESTORM].Shown && Key_To_Index(places, TEN, 1) == FIRESTORM, "collapsed: READY, the ninth power comes out and key 1 starts it");
	many[FIRESTORM].Ready = false;
	many[FIRESTORM].Active = true;
	hidden = Pack(many, TEN, false, places);
	Check(hidden == 9 && places[FIRESTORM].Shown && Key_To_Index(places, TEN, 1) == FIRESTORM, "collapsed: running, it stays out and key 1 stops it");

	// The slide: 240 ms, ease-out cubic (the preview's shares at 25 / 50 / 75 %).
	Check(Near(Ease_Out(0.25f), 0.578f, 0.001f) && Near(Ease_Out(0.5f), 0.875f, 0.001f) && Near(Ease_Out(0.75f), 0.984f, 0.001f), "ease-out cubic matches the preview's 0.578 / 0.875 / 0.984");
	Check(Ease_Out(-1.0f) == 0.0f && Ease_Out(2.0f) == 1.0f, "ease-out is clamped");
	Slide slide;
	slide.Aim(HIDDEN_X, 4.0f, 1000, false);
	float x = 0.0f;
	float y = 0.0f;
	slide.At(1000, x, y);
	Check(Near(x, HIDDEN_X) && !slide.Is_Moving(1000), "a new card stands at its place at once");
	slide.Aim(CARDS_X, 4.0f, 2000, false);
	slide.At(2000, x, y);
	Check(Near(x, HIDDEN_X) && slide.Is_Moving(2000), "a reveal starts from the edge");
	slide.At(2000 + SLIDE_MS / 2, x, y);
	Check(Near(x, HIDDEN_X + (CARDS_X - HIDDEN_X) * 0.875f, 0.01f), "half way through the time the card has made 87.5 % of the way");
	slide.At(2000 + SLIDE_MS, x, y);
	Check(Near(x, CARDS_X) && !slide.Is_Moving(2000 + SLIDE_MS), "after 240 ms the card is in place and stops");
	slide.Aim(CARDS_X, 4.0f, 2100, false);
	Check(!slide.Is_Moving(2100 + SLIDE_MS + 1), "aiming at the same place again starts nothing");
	slide.Aim(CARDS_X, 4.0f, 5000, false);
	slide.Aim(HIDDEN_X, 4.0f, 5000, false);
	slide.At(5000 + SLIDE_MS / 2, x, y);
	float mid_x = x;
	slide.Aim(CARDS_X, 4.0f, 5000 + SLIDE_MS / 2, false);
	slide.At(5000 + SLIDE_MS / 2, x, y);
	Check(Near(x, mid_x), "a toggle during a slide turns the card from where it stands");
	slide.Aim(HIDDEN_X, 4.0f, 6000, true);
	slide.At(6000, x, y);
	Check(Near(x, HIDDEN_X) && !slide.Is_Moving(6000), "reduced flashes: the card lands at once");
	Slide wrap;
	wrap.Aim(HIDDEN_X, 0.0f, 0xFFFFFFA0u, false);
	wrap.Aim(CARDS_X, 0.0f, 0xFFFFFFA0u, false);
	wrap.At(0xFFFFFFA0u + SLIDE_MS, x, y);
	Check(Near(x, CARDS_X), "the slide holds across the clock's wrap");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
