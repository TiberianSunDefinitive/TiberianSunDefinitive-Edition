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

int main()
{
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
