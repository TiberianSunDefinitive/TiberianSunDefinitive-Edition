/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Which Tiberium lifeforms a human player's units treat as enemies (lifeformthreat.h).

#include "lifeformthreat.h"

#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-84s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

namespace
{
	// One-way alliance bit sets as a campaign map gives them (gdi3b: [GDI] Allies=GDI,Neutral; [Neutral] Allies=Neutral).
	enum { GDI = 0, NOD = 1, NEUTRAL = 2 };
	constexpr unsigned ALLIES[3] = {(1u << GDI) | (1u << NEUTRAL), (1u << NOD), (1u << NEUTRAL)};

	constexpr bool Allies(int house, int other)
	{
		return(house == other || (ALLIES[house] & (1u << other)) != 0);
	}

	struct Lifeform
	{
		char const * Name;
		bool Armed;
	};

	// rules.ini and firestrm.ini: only the baby visceroid has no weapon.
	constexpr Lifeform VISC_SML = {"VISC_SML", false};
	constexpr Lifeform VISC_LRG = {"VISC_LRG", true};
	constexpr Lifeform JFISH = {"JFISH", true};
	constexpr Lifeform DOGGIE = {"DOGGIE", true};

	// The scan of a human player's unit at a Neutral lifeform: does it pass the ally and passive-house checks?
	constexpr bool Scanned(int viewer, int owner, Lifeform const & form, bool passive_owner, bool campaign)
	{
		bool const hostile = LifeformThreat::Is_Hostile(true, form.Armed, Allies(owner, viewer));
		return(!LifeformThreat::Counts_As_Ally(Allies(viewer, owner), hostile) && !LifeformThreat::Passive_Owner_Skipped(passive_owner, campaign, hostile));
	}

	// The rule before the fix: the viewer's own ally list and the passive flag decide alone.
	constexpr bool Scanned_Before(int viewer, int owner, bool passive_owner, bool campaign)
	{
		return(!Allies(viewer, owner) && !(passive_owner && !campaign));
	}
}

int main()
{
	Check(LifeformThreat::Is_Hostile(true, true, false), "an armed lifeform whose owner does not ally the viewer is hostile");
	Check(!LifeformThreat::Is_Hostile(true, false, false), "an unarmed lifeform (baby visceroid) is not hostile");
	Check(!LifeformThreat::Is_Hostile(true, true, true), "a lifeform whose owner allies the viewer is not hostile");
	Check(!LifeformThreat::Is_Hostile(false, true, false), "anything that is not a lifeform is left to the alliance rules");

	Check(!LifeformThreat::Counts_As_Ally(true, true), "a hostile lifeform is no friend although the viewer lists its owner");
	Check(LifeformThreat::Counts_As_Ally(true, false), "anything else the viewer lists stays a friend");
	Check(!LifeformThreat::Counts_As_Ally(false, false), "an owner the viewer does not list stays an enemy");

	Check(!LifeformThreat::Passive_Owner_Skipped(true, false, true), "skirmish: a passive house's hostile lifeform is scanned");
	Check(LifeformThreat::Passive_Owner_Skipped(true, false, false), "skirmish: a passive house's other things are still skipped");
	Check(!LifeformThreat::Passive_Owner_Skipped(true, true, false), "campaign: the passive flag skips nothing, as before");
	Check(!LifeformThreat::Passive_Owner_Skipped(false, false, false), "an active house is never skipped by the passive rule");

	// Campaign: GDI lists Neutral as an ally, Neutral does not list GDI, so Neutral's lifeforms hunt GDI.
	Check(!Scanned_Before(GDI, NEUTRAL, false, true), "before: GDI's scan skipped Neutral's adult visceroid (the defect)");
	Check(Scanned(GDI, NEUTRAL, VISC_LRG, false, true), "campaign: GDI's units take Neutral's adult visceroid");
	Check(Scanned(GDI, NEUTRAL, JFISH, false, true), "campaign: GDI's units take Neutral's Tiberium floater");
	Check(Scanned(GDI, NEUTRAL, DOGGIE, false, true), "campaign: GDI's units take Neutral's Tiberian fiend");
	Check(!Scanned(GDI, NEUTRAL, VISC_SML, false, true), "campaign: GDI's units leave Neutral's baby visceroid alone");
	Check(Scanned(NOD, NEUTRAL, VISC_LRG, false, true), "campaign: Nod, never allied with Neutral, takes it as before");
	Check(!Scanned(NEUTRAL, NEUTRAL, VISC_LRG, false, true), "a house never takes its own lifeform");

	// Skirmish: Neutral is a passive house the player does not list.
	Check(!Scanned_Before(GDI, NEUTRAL, true, false), "before: a skirmish player's scan skipped Neutral's lifeforms (the defect)");
	Check(Scanned(GDI, NEUTRAL, VISC_LRG, true, false), "skirmish: the player's units take Neutral's adult visceroid");
	Check(!Scanned(GDI, NEUTRAL, VISC_SML, true, false), "skirmish: the player's units leave Neutral's baby visceroid alone");

	// civ-3011: unforced clicks treat passive civilian people, vehicles and structures as neutral outside the campaign.
	Check(LifeformThreat::Counts_As_Neutral(false, true, false, false), "skirmish: a passive civilian object or structure counts as neutral on unforced hover");
	Check(!LifeformThreat::Counts_As_Neutral(false, true, false, true), "skirmish: a passive house's hostile lifeform stays an enemy on unforced hover");
	Check(!LifeformThreat::Counts_As_Neutral(false, true, true, false), "campaign: a non-allied civilian house stays attackable without force-fire");
	Check(LifeformThreat::Counts_As_Neutral(true, false, true, false), "an ally counts as neutral unless it is a hostile lifeform");
	Check(!LifeformThreat::Counts_As_Neutral(false, false, false, false), "an active enemy house never counts as neutral");

	std::printf("\n%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
