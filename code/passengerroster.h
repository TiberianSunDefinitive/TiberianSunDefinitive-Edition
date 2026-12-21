/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure-logic passenger roster classification, FIFO boarding order, HUD layout,
// and single / Shift-same-type selective disembark selection.

#pragma once

#include <algorithm>

namespace PassengerRoster
{

constexpr int MAX_CARDS = 12;

enum HostKind : unsigned char
{
	HOST_NONE = 0,
	HOST_TRANSPORT,
	HOST_GARRISON,
	HOST_COMMANDEERED,
};

struct HostFacts
{
	bool Active = false;
	bool InLimbo = false;
	int Strength = 0;
	bool PlayerControlled = false;
	bool Loaner = false;
	bool IsBuilding = false;
	bool IsUnit = false;
	bool IsAircraft = false;
	bool CanBeOccupied = false;
	int MaxPassengers = 0;
	bool Commandeered = false;
	bool UnderConstruction = false;
	bool Selling = false;
	bool Tethered = false;
	bool NotUnderground = true;
	bool OnGround = true;
	bool InAir = false;
	bool TotedVehicle = false;
	int HeightAGL = 0;
	bool OnBuilding = false;
	bool GarrisonShooting = false;
	int CargoCount = 0;
};

struct StripLayout
{
	float X = 0.0f;
	float Y = 0.0f;
	float W = 0.0f;
	float H = 0.0f;
	float HeaderH = 32.0f;
	float CardW = 92.0f;
	float CardH = 74.0f;
	float Gap = 6.0f;
	float Pad = 10.0f;
	int Shown = 0;

	float Card_X(int slot) const
	{
		return(Pad + static_cast<float>(slot) * (CardW + Gap));
	}

	float Card_Y(void) const
	{
		return(HeaderH + 4.0f);
	}
};


inline HostKind Classify_Host(HostFacts const & facts)
{
	if (!facts.Active || facts.InLimbo || facts.Strength <= 0 || !facts.PlayerControlled || facts.Loaner || facts.CargoCount <= 0) {
		return(HOST_NONE);
	}
	if (facts.IsBuilding) {
		return(facts.CanBeOccupied ? HOST_GARRISON : HOST_NONE);
	}
	if (facts.IsUnit) {
		if (facts.MaxPassengers > 0) {
			return(HOST_TRANSPORT);
		}
		if (facts.Commandeered) {
			return(HOST_COMMANDEERED);
		}
		return(HOST_NONE);
	}
	if (facts.IsAircraft) {
		return(facts.MaxPassengers > 0 ? HOST_TRANSPORT : HOST_NONE);
	}
	return(HOST_NONE);
}


inline bool Host_Can_Eject_Now(HostFacts const & facts)
{
	HostKind const kind = Classify_Host(facts);
	if (kind == HOST_NONE || facts.Tethered) {
		return(false);
	}
	if (facts.IsBuilding) {
		return(!facts.UnderConstruction && !facts.Selling && !facts.GarrisonShooting);
	}
	if (facts.IsUnit) {
		return(facts.NotUnderground && !facts.InAir);
	}
	if (facts.IsAircraft) {
		return(facts.OnGround && !facts.InAir && (facts.TotedVehicle || facts.HeightAGL <= 0) && !facts.OnBuilding);
	}
	return(false);
}


// CargoClass prepends each boarding unit (LIFO). Reversing the LIFO indices presents passengers
// in stable boarding order (first aboard on the left) so ejecting a later passenger leaves
// earlier cards in place.
inline int Boarding_Order(int lifo_count, int * out_lifo_indices, int max_out = MAX_CARDS)
{
	if (lifo_count <= 0 || out_lifo_indices == nullptr || max_out <= 0) {
		return(0);
	}
	int const shown = std::min(lifo_count, max_out);
	for (int i = 0; i < shown; i++) {
		out_lifo_indices[i] = (lifo_count - 1) - i;
	}
	return(shown);
}


inline StripLayout Compute_Layout(
	int card_count,
	float anchor_x,
	float bar_top_y,
	float tactical_left,
	float tactical_top,
	float tactical_right,
	float cmd_left)
{
	StripLayout out;
	int shown = std::clamp(card_count, 0, MAX_CARDS);
	if (shown <= 0) {
		return(out);
	}

	float const left_limit = tactical_left + 16.0f;
	float const right_bound = (cmd_left > left_limit + 120.0f)
		? std::min(tactical_right - 16.0f, cmd_left - 12.0f)
		: (tactical_right - 16.0f);
	float const max_w = right_bound - left_limit;
	if (max_w < 120.0f) {
		return(out);
	}

	while (shown > 0) {
		float const ideal_cards_w = out.Pad * 2.0f + shown * 68.0f + (shown - 1) * out.Gap;
		if (ideal_cards_w <= max_w) {
			out.CardW = 68.0f;
			break;
		}
		float const shrunk = (max_w - out.Pad * 2.0f - (shown - 1) * out.Gap) / static_cast<float>(shown);
		if (shrunk >= 48.0f) {
			out.CardW = shrunk;
			break;
		}
		shown--;
	}
	if (shown <= 0) {
		return(out);
	}

	float const cards_w = out.Pad * 2.0f + shown * out.CardW + (shown - 1) * out.Gap;
	out.W = std::min(max_w, std::max(188.0f, cards_w));
	out.H = out.HeaderH + 4.0f + out.CardH + out.Pad;
	out.X = std::clamp(anchor_x, left_limit, std::max(left_limit, right_bound - out.W));
	out.Y = bar_top_y - out.H - 10.0f;
	if (out.Y < tactical_top) {
		return(StripLayout{});
	}
	out.Shown = shown;
	return(out);
}


inline int Pick_Eject_Slots(
	int const * type_keys,
	bool const * can_eject,
	int count,
	int clicked_slot,
	bool same_type_all,
	int * out_slots)
{
	if (type_keys == nullptr || can_eject == nullptr || out_slots == nullptr || count <= 0) {
		return(0);
	}
	if (clicked_slot < 0 || clicked_slot >= count || !can_eject[clicked_slot]) {
		return(0);
	}
	if (!same_type_all) {
		out_slots[0] = clicked_slot;
		return(1);
	}

	int const wanted = type_keys[clicked_slot];
	int out_count = 0;
	for (int i = 0; i < count; i++) {
		if (can_eject[i] && type_keys[i] == wanted) {
			out_slots[out_count++] = i;
		}
	}
	return(out_count);
}

}
