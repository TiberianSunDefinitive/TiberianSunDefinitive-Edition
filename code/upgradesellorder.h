/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// The engine side of selling one upgrade off its host (upgradesell.h has the rules and the pure arithmetic).

class AnimClass;
class BuildingClass;
class BuildingTypeClass;
class HouseClass;
class TechnoClass;


namespace UpgradeSell {

	// EventClass::UPGRADE_SELL, on every machine alike: checks the order and sells the upgrade, or logs the refusal.
	void Execute(HouseClass * house, TechnoClass * subject, int upgrade);

	// Takes the newest upgrade of that type off the host, pays the reduced refund and keeps the host. Returns the
	// refund, or -1 when no such upgrade is installed. Deterministic and integer only.
	int Sell(BuildingClass & host, BuildingTypeClass const & type);

	// Sends the order for one upgrade of the player's own host (the sell click and the bench key). True when sent.
	bool Send_Order(BuildingClass * host, BuildingTypeClass const * type);

	// The player's host whose drawn upgrade lies under the tactical pixel x,y, and that upgrade's slot. Computed from
	// the animations' own position and frame, so it is the same in every visual mode. NULL when none.
	BuildingClass * Under_Point(int x, int y, int & slot);

	// Under_Point at the mouse (the cell pick's mapping), only while the rule is on.
	BuildingClass * Under_Mouse(int & slot);

	// Sell mode click: sends the order when an upgrade is under the mouse. True when the click was used.
	bool Click_Order(void);

	// Render only: the sell-mode mark of a host's animation, 0 for none, else a slow pulse 0..1 for the upgrade a click
	// would sell alone. The draw lifts it by up to MARK_LIFT_PX and dims it by up to MARK_DIM (GPU world view) with it.
	float Hover_Mark(AnimClass const & anim, BuildingClass const & host);
	float const MARK_LIFT_PX = 6.0f;
	float const MARK_DIM = 0.45f;
	// Lifts and dims what shows that animation, picture or model, by its mark. False when it has none.
	bool Mark(AnimClass const & anim, BuildingClass const & host, int & lift_px, float & opacity);

	// Bench only: holds the mouse, in sell mode, on the middle of the picture of the upgrade of that type on the structure
	// at cell x,y from frame on, so the mark comes through the same pick as the real mouse.
	void Bench_Hover(int x, int y, char const * type, int frame);

	// Bench only: a sell-mode click on the middle of that upgrade's picture, as DisplayClass::Mouse_Left_Release does it:
	// the pick's order when it finds an upgrade there, else the stock sale of the host. Returns what was sent.
	char const * Bench_Click(int x, int y, char const * type);

	// Writes one [UPGRADESELL] line: the host, its level and slots, and its owner's credits and drain.
	void Trace(BuildingClass const & host, char const * what);

}
