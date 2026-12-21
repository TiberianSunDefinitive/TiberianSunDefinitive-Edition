/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * Selling one upgrade off its host (Definitive rules: [General] UpgradeSell=, UpgradeSellRefund=, and UpgradeSellable= on
 * the host type). In sell mode a click on an Upgrade Center plug or a Component Tower weapon sends
 * EventClass::UPGRADE_SELL naming that upgrade's type; every machine then takes that one upgrade off, pays the reduced
 * refund and keeps the host. A click anywhere else on the host is the stock sale of everything.
 *
 * This header is the pure, integer-only part (no engine types), tested by tests/upgradesell: the refund, the checks an
 * order must pass, which slot goes, how the remaining plugs close up, and the pick of the drawn upgrade under the
 * mouse. upgradesell.cpp holds the engine side.
 */

#include <algorithm>


namespace UpgradeSell {

	int const SLOTS = 3;				// BUILDING_UPGRADE_MAX: the stack BuildingClass::Upgrades[] holds.

	/// <summary>
	/// The money one upgrade sold alone pays back: percent of its cost, rounded down, and never more than its Soylent=
	/// refund when the type sets one (soylent 0 or more; a negative Soylent= is the default, no cap, as
	/// DamageKeys::Refund_Or_Default reads it). Integer only, so every machine pays the same.
	/// </summary>
	inline int Refund(int cost, int percent, int soylent)
	{
		if (cost <= 0) return(0);
		percent = std::clamp(percent, 0, 100);
		long long refund = (long long)cost * percent / 100;
		if (soylent >= 0 && refund > soylent) refund = soylent;
		return((int)refund);
	}


	// Why an order is refused (the first check that fails); OK when it may run.
	enum Verdict {
		OK,
		RULE_OFF,			// [General] UpgradeSell= is off (the original game).
		HOST_GONE,			// Not active, in limbo or without strength.
		NOT_SENDERS,		// The host is not the sender's.
		NOT_HUMAN,			// The sender is not a human player (computer players never send it).
		NOT_SELLABLE,		// The host type lacks UpgradeSellable=yes.
		BUSY,				// Building up, being sold or with a sale queued.
		NOT_INSTALLED,		// No upgrade of that type is on the host.
	};

	struct Order {
		bool RuleOn;
		bool HostLive;
		bool SendersHost;
		bool Human;
		bool Sellable;
		bool Busy;
		int Slot;			// Find_Slot's answer: -1 when the type is not installed.
	};

	inline Verdict Check(Order const & order)
	{
		if (!order.RuleOn) return(RULE_OFF);
		if (!order.HostLive) return(HOST_GONE);
		if (!order.SendersHost) return(NOT_SENDERS);
		if (!order.Human) return(NOT_HUMAN);
		if (!order.Sellable) return(NOT_SELLABLE);
		if (order.Busy) return(BUSY);
		if (order.Slot < 0) return(NOT_INSTALLED);
		return(OK);
	}

	inline char const * Verdict_Name(Verdict verdict)
	{
		switch (verdict) {
			case OK: return("ok");
			case RULE_OFF: return("rule off");
			case HOST_GONE: return("host gone");
			case NOT_SENDERS: return("not the sender's");
			case NOT_HUMAN: return("not a human player");
			case NOT_SELLABLE: return("host not sellable");
			case BUSY: return("host busy");
			case NOT_INSTALLED: return("not installed");
		}
		return("?");
	}


	/// <summary>
	/// The slot an order takes off: the newest slot below level holding that type (types[] holds the type's heap index
	/// per slot, -1 for an empty one). A Component Tower holds its weapon in its top slot, so it is found there.
	/// </summary>
	inline int Find_Slot(int const types[SLOTS], int level, int type)
	{
		if (type < 0) return(-1);
		for (int slot = std::min(level, SLOTS) - 1; slot >= 0; slot--) {
			if (types[slot] == type) return(slot);
		}
		return(-1);
	}


	/// <summary>
	/// The stack after taking one slot off: the slots above it move down one, so the install order stays and the stack
	/// stays contiguous (Can_Upgrade, Remove_Upgrade, sales and saves rely on that). The slots from Restart_From up to the
	/// new level hold a plug that moved and have their animation started again in their new place.
	/// </summary>
	struct Stack {
		int Types[SLOTS];
		int Level;
		int Restart_From;		// First slot whose plug moved; equal to Level when none moved.
	};

	inline Stack Remove_At(int const types[SLOTS], int level, int slot)
	{
		Stack after = {};
		level = std::clamp(level, 0, SLOTS);
		for (int i = 0; i < SLOTS; i++) after.Types[i] = (i < level) ? types[i] : -1;
		after.Level = level;
		after.Restart_From = level;
		if (slot < 0 || slot >= level) return(after);
		for (int i = slot; i < level - 1; i++) after.Types[i] = after.Types[i + 1];
		after.Types[level - 1] = -1;
		after.Level = level - 1;
		after.Restart_From = slot;
		return(after);
	}


	/// <summary>
	/// One drawn upgrade for the pick: its picture's rectangle in tactical pixels and its draw order (a larger Sort is
	/// drawn later, in front).
	/// </summary>
	struct Box {
		int X, Y, W, H;
		int Sort;
		bool Valid;
	};

	inline bool Inside(Box const & box, int x, int y)
	{
		return(box.Valid && box.W > 0 && box.H > 0 && x >= box.X && y >= box.Y && x < box.X + box.W && y < box.Y + box.H);
	}

	/// <summary>
	/// The upgrade under the point: of the boxes holding it, the one drawn in front (largest Sort; on a tie the later
	/// entry, the newer upgrade). Returns its index or -1.
	/// </summary>
	inline int Pick(Box const boxes[], int count, int x, int y)
	{
		int best = -1;
		for (int i = 0; i < count; i++) {
			if (!Inside(boxes[i], x, y)) continue;
			if (best < 0 || boxes[i].Sort >= boxes[best].Sort) best = i;
		}
		return(best);
	}


	/// <summary>
	/// The hover mark's brightness factor (render only): a slow pulse between 1 and 1 + depth, 1 at t = 0.
	/// </summary>
	inline float Pulse(float seconds, float period, float depth)
	{
		if (period <= 0.0f || depth <= 0.0f) return(1.0f);
		float phase = seconds / period;
		phase -= (float)(long long)phase;
		if (phase < 0.0f) phase += 1.0f;
		float const tri = phase < 0.5f ? phase * 2.0f : (1.0f - phase) * 2.0f;
		float const smooth = tri * tri * (3.0f - 2.0f * tri);
		return(1.0f + depth * smooth);
	}

	/// Clears bench-only hover state.
	void Clear(void);

}
