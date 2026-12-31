/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// The support power cards at the centre of the battlefield's left edge: which cards are shown, where each one
// stands, the number of the Superweapon key that fires it, and the slide between the collapsed and the revealed
// form. Presentation only; nothing here reaches the simulation. Sizes are design units of a 2160-line screen, x
// from the battlefield's left edge, y from its vertical centre.
namespace HudSuperPack
{
	inline constexpr int MAX = 32;					// More than one house can hold: a card left out could not be fired at all.
	inline constexpr int PER_ROW = 4;
	inline constexpr int KEYS = 4;					// Superweapon1 to Superweapon4.

	inline constexpr float CARD_W = 128.0f;
	inline constexpr float CARD_H = 124.0f;
	inline constexpr float GAP = 8.0f;
	inline constexpr float TARGET_X = 16.0f;		// The reveal button and the count of hidden cards, one target.
	inline constexpr float TARGET_W = 64.0f;
	inline constexpr float TARGET_H = CARD_H;
	inline constexpr float COUNT_H = 58.0f;			// The lower part of the target that carries the count.
	inline constexpr float CARDS_X = TARGET_X + TARGET_W + GAP;		// 88: the first card's left edge, and the cards' clip.
	inline constexpr float HIDDEN_X = CARDS_X - CARD_W - GAP;		// -48: a hidden card stands wholly left of the clip.
	inline constexpr unsigned SLIDE_MS = 240;

	struct Card
	{
		bool Ready = false;
		bool Aimed = false;
		bool Active = false;
	};

	struct Place
	{
		bool Shown = false;		// Drawn in full and takes clicks in the form the toggle is in.
		int Slot = 0;			// Grid place: 0 to 3 the lowest row from the left, 4 to 7 the row above, and so on up.
		int Key = 0;			// Number of the key that fires it, from 1; 0 for a hidden card.
	};

	struct Box
	{
		float X = 0.0f;
		float Y = 0.0f;
		float W = 0.0f;
		float H = 0.0f;
	};

	inline int Rows(int count)
	{
		return((count <= 0) ? 0 : (count + PER_ROW - 1) / PER_ROW);
	}

	inline float Block_Height(int rows)
	{
		return((rows <= 0) ? 0.0f : rows * CARD_H + (rows - 1) * GAP);
	}

	/// The block's top for a number of cards. The block has the revealed form's rows, so a toggle moves no card that stays.
	inline float Block_Top(int count)
	{
		return(-Block_Height(Rows(count)) * 0.5f);
	}

	/// A card's place in the grid of a block of count cards: rows stack upward from the lowest.
	inline Box Slot_Box(int slot, int count)
	{
		int const rows = Rows(count);
		int const column = slot % PER_ROW;
		int const row = slot / PER_ROW;
		Box box;
		box.X = CARDS_X + column * (CARD_W + GAP);
		box.Y = Block_Top(count) + (rows - 1 - row) * (CARD_H + GAP);
		box.W = CARD_W;
		box.H = CARD_H;
		return(box);
	}

	inline Box Target_Box(void)
	{
		Box box;
		box.X = TARGET_X;
		box.Y = -TARGET_H * 0.5f;
		box.W = TARGET_W;
		box.H = TARGET_H;
		return(box);
	}

	/// Places every card of the list. Revealed: every card in its own slot, numbered in list order. Collapsed: the
	/// READY cards, the card being aimed, and active draining cards (e.g. Firestorm Defense) are packed from the
	/// first slot in list order and numbered so; the others are hidden. Returns how many cards the collapsed form
	/// hides, whichever form is asked for.
	inline int Pack(Card const * cards, int count, bool revealed, Place * places)
	{
		int shown = 0;
		int hidden = 0;
		for (int index = 0; index < count; index++) {
			bool const out = cards[index].Ready || cards[index].Aimed || cards[index].Active;
			Place & place = places[index];
			if (revealed) {
				place.Shown = true;
				place.Slot = index;
				place.Key = index + 1;
			} else if (out) {
				place.Shown = true;
				place.Slot = shown;
				place.Key = shown + 1;
			} else {
				place.Shown = false;
				place.Slot = index;
				place.Key = 0;
			}
			if (out) {
				shown++;
			} else {
				hidden++;
			}
		}
		return(hidden);
	}

	/// Where a placed card stands at rest: its slot, or at the hidden edge on its own slot's row.
	inline Box Rest_Box(Place const & place, int count)
	{
		Box box = Slot_Box(place.Slot, count);
		if (!place.Shown) {
			box.X = HIDDEN_X;
		}
		return(box);
	}

	/// The list index of the card a Superweapon key number fires, or -1.
	inline int Key_To_Index(Place const * places, int count, int number)
	{
		if (number < 1) return(-1);
		for (int index = 0; index < count; index++) {
			if (places[index].Shown && places[index].Key == number) {
				return(index);
			}
		}
		return(-1);
	}

	inline float Ease_Out(float share)
	{
		share = (share < 0.0f) ? 0.0f : ((share > 1.0f) ? 1.0f : share);
		float const rest = 1.0f - share;
		return(1.0f - rest * rest * rest);
	}

	/// One card's motion: from where it stood when its place last changed to its new place, eased over SLIDE_MS.
	/// Times are milliseconds on one wrapping clock.
	struct Slide
	{
		bool IsSet = false;
		float FromX = 0.0f;
		float FromY = 0.0f;
		float ToX = 0.0f;
		float ToY = 0.0f;
		unsigned StartMs = 0;

		void At(unsigned now, float & x, float & y) const
		{
			float const share = Ease_Out((float)(now - StartMs) / (float)SLIDE_MS);
			x = FromX + (ToX - FromX) * share;
			y = FromY + (ToY - FromY) * share;
		}

		bool Is_Moving(unsigned now) const
		{
			return(IsSet && (now - StartMs) < SLIDE_MS && (FromX != ToX || FromY != ToY));
		}

		/// Points the card at a place. A new card, or any card with instant set, stands there at once.
		void Aim(float x, float y, unsigned now, bool instant)
		{
			if (!IsSet || instant) {
				IsSet = true;
				FromX = ToX = x;
				FromY = ToY = y;
				StartMs = now;
				return;
			}
			if (x == ToX && y == ToY) {
				return;
			}
			float cx;
			float cy;
			At(now, cx, cy);
			FromX = cx;
			FromY = cy;
			ToX = x;
			ToY = y;
			StartMs = now;
		}
	};
}
