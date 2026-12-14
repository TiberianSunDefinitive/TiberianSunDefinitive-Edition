/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Decisions of two Definitive rules, free of engine types so tests can run them.
// PrerequisitesRevoke: a human house that no longer holds what an item needs loses the item from
// its build lists and factories. PowerPlantToggle: the owner may switch a structure that supplies
// power offline and on again.
namespace TechPower
{
	// A prerequisite group (POWER, RADAR, TECH...) is held while the house has an active structure
	// of any of the group's types. types has Count() and operator[]; count(type) is the house's
	// active count of that type.
	template<class List, class Count>
	bool Group_Held(List const & types, Count count)
	{
		for (int index = 0; index < types.Count(); index++) {
			if (count(types[index]) > 0) {
				return(true);
			}
		}
		return(false);
	}


	// An item the house was offered is taken away: only for a human house (computer houses keep the
	// stock rule that they build without prerequisites) and only when the rule is on.
	constexpr bool Revokes(bool rule_on, bool human, bool prerequisites_met)
	{
		return(rule_on && human && !prerequisites_met);
	}


	struct PowerToggleFacts
	{
		bool CanToggle;			// TogglePower= of the type.
		bool Draining;			// Drain > 0.
		bool Powered;			// Powered= of the type.
		bool PoweredUpgrade;	// An upgrade that is powered or drains.
		bool Supplies;			// The type or an upgrade has Power > 0.
	};


	// The owner's power toggle (cursor, command bar, POWEROFF event) may switch the structure.
	// With the plant rule off this is the 26.12.12 test, which refuses a structure that only supplies.
	constexpr bool May_Toggle(PowerToggleFacts const & facts, bool plant_rule)
	{
		if (!facts.CanToggle) return(false);
		if (facts.Draining || facts.Powered || facts.PoweredUpgrade) return(true);
		return(plant_rule && facts.Supplies);
	}


	// The command bar's power button: the 26.12.12 test (TogglePower= alone) for a structure that
	// supplies no power, May_Toggle for one that does.
	constexpr bool Offers_Button(PowerToggleFacts const & facts, bool plant_rule)
	{
		if (!facts.CanToggle) return(false);
		return(!facts.Supplies || May_Toggle(facts, plant_rule));
	}


	// A structure the owner switched off may be switched on: a stunned one only when it is a power
	// supplier the plant rule lets its owner toggle, so a plant switched off is never stuck off.
	constexpr bool May_Turn_On(bool is_on, bool stunned, bool owner_plant_toggle)
	{
		if (is_on) return(false);
		return(!stunned || owner_plant_toggle);
	}


	// A supplier taken over by a computer house comes back on: the computer never keeps its own
	// plants off, and a player could otherwise hand it a dead plant on purpose.
	constexpr bool Capture_Switches_On(bool plant_rule, bool new_owner_human, bool is_on, bool supplies)
	{
		return(plant_rule && !new_owner_human && !is_on && supplies);
	}
}
