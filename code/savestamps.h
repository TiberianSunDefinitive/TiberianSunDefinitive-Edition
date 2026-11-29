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
 * The save format stamps. A stamp is a counter of its own: it grows by one whenever the saved layout
 * changes and never follows the release number, which is date based (YY.MM.patch). Every stamp ever
 * issued keeps its value and meaning, so an existing save keeps loading.
 *
 * The 0.1.0 and 0.2.0 stamps are the packed release numbers of those releases. Stamps 0x000201 to
 * the newest are consecutive. When a layout change takes the next stamp, add it to the end of this
 * list and to saveload.cpp, where the constant names it.
 */

namespace SaveStamps {

/// OpenTS 0.1.0 packed stamp. Read by skipping members added after it.
inline constexpr unsigned int First_Release = 0x000100;

/// OpenTS 0.2.0 saves, written before the ruleset and mode were recorded.
inline constexpr unsigned int Second_Release = 0x000200;

/// The lowest stamp that records the ruleset and mode, and the start of the consecutive run.
inline constexpr unsigned int Run_First = 0x000201;

/// Zone and subzone ids are 32 bits wide: the cell zone records and the movement zone layers are
/// saved with 32-bit ids. An older save holds 16-bit ids, which are widened as they are read.
inline constexpr unsigned int Wide_Zones = 0x000236;

/// ImmuneToEMP= is unset, yes or no. An older save holds a plain flag, which is read as yes or unset.
inline constexpr unsigned int Immunity_Tristate = 0x000237;

/// A factory building owns its build queue number for its whole life (BuildingClass::QueueNumber),
/// and a house holds up to 24 queues per kind. An older save holds four queues per kind and no
/// numbers: the numbers are bound again by the old positional rule.
inline constexpr unsigned int Build_Queue_Numbers = 0x000238;

/// A unit carries its stance (FootClass::Stance). An older save loads with every unit on guard.
inline constexpr unsigned int Unit_Stances = 0x000239;

/// A vehicle carries the rearm timer of its tertiary weapon (TechnoClass::TertiaryArm). An older save
/// loads with the timer at zero, so a tertiary weapon is ready at once.
inline constexpr unsigned int Tertiary_Weapon = 0x00023A;

/// Sole Survivor's shrinking zone: the zone state (ZoneMode) and the lobby row (GameOptionsType::ShrinkingZone).
/// An older save loads with the zone off.
inline constexpr unsigned int Shrinking_Zone = 0x00023B;

/// The match option "Friendly fire" (GameOptionsType::FriendlyFire). An older save loads with it on.
inline constexpr unsigned int Friendly_Fire = 0x00023C;

/// The newest stamp this build writes.
inline constexpr unsigned int Newest = Friendly_Fire;

/// Reports whether a save carrying this stamp is one this build lists and tries to load.
inline constexpr bool Is_Known(unsigned int stamp)
{
	return(stamp == First_Release || stamp == Second_Release || (stamp >= Run_First && stamp <= Newest));
}

}
