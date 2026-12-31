/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The "new" or "classic" value of a computer seat and the two queries built on it.

#include "aiseat.h"

#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


AISeat::Facts Skirmish_New(void)
{
	AISeat::Facts facts{};
	facts.Definitive = true;
	facts.Seat = AISeat::NEW;
	return(facts);
}

}


int main(void)
{
	using namespace AISeat;

	Check(Initial(true, false, FORCE_NONE) == NEW, "a skirmish computer on the Definitive rules is new");
	Check(Initial(false, false, FORCE_NONE) == CLASSIC, "every computer is classic when the Definitive rules are off");
	Check(Initial(true, true, FORCE_NONE) == CLASSIC, "a campaign house is classic");
	Check(Initial(true, true, NEW) == CLASSIC, "a harness force does not make a campaign house new");
	Check(Initial(true, false, CLASSIC) == CLASSIC, "a harness force makes a skirmish seat classic");
	Check(Initial(true, false, NEW) == NEW, "a harness force new keeps a skirmish seat new");
	Check(Initial(false, false, NEW) == CLASSIC, "a harness force does not make a seat new when the Definitive rules are off");

	Check(Old_Save_Seat(true, false, true) == NEW, "a skirmish computer of an older save loads new");
	Check(Old_Save_Seat(true, false, false) == CLASSIC, "a player, observer, passive house or the horde of an older save loads classic");
	Check(Old_Save_Seat(true, true, true) == CLASSIC, "a campaign computer of an older save loads classic");
	Check(Old_Save_Seat(false, false, true) == CLASSIC, "an older save loads classic when the Definitive rules are off");

	Check(Restores_Memory(NEW), "a new house gets its memory back on a load");
	Check(!Restores_Memory(CLASSIC), "a classic house starts a load with no memory, as 26.12.13 did");

	Check(Restores_Record(CLASSIC, false, true, false, true), "a campaign computer gets back what it has seen");
	Check(!Restores_Record(CLASSIC, false, true, false, false), "and nothing else");
	Check(!Restores_Record(CLASSIC, true, true, true, false) && !Restores_Record(CLASSIC, true, true, false, true), "a campaign player's house gets none");
	Check(Restores_Record(NEW, false, false, false, false) && Restores_Record(NEW, false, false, false, true), "a new skirmish computer gets every record back");
	Check(!Restores_Record(CLASSIC, false, false, false, true), "a classic skirmish computer gets none");
	Check(Restores_Record(CLASSIC, true, false, true, false) && !Restores_Record(CLASSIC, true, false, false, true), "a skirmish player gets only a player's own record");

	Facts facts = Skirmish_New();
	Check(Search_Runs(facts, true) && Defence_Runs(facts, true), "a new skirmish computer runs both");
	Check(!Search_Runs(facts, false) && Defence_Runs(facts, true), "AINewSearch=no turns only the search off");
	Check(Search_Runs(facts, true) && !Defence_Runs(facts, false), "AINewDefence=no turns only the defence off");

	facts = Skirmish_New();
	facts.Seat = CLASSIC;
	Check(!Search_Runs(facts, true) && !Defence_Runs(facts, true), "a classic seat runs neither");

	facts = Skirmish_New();
	facts.Definitive = false;
	Check(!Search_Runs(facts, true) && !Defence_Runs(facts, true), "nothing runs off the Definitive rules");

	facts = Skirmish_New();
	facts.Human = true;
	Check(!Search_Runs(facts, true) && !Defence_Runs(facts, true), "a human house runs neither");

	facts = Skirmish_New();
	facts.Campaign = true;
	Check(!Search_Runs(facts, true) && !Defence_Runs(facts, true), "a campaign house runs neither");

	facts = Skirmish_New();
	facts.Horde = true;
	Check(!Search_Runs(facts, true) && !Defence_Runs(facts, true), "the horde runs neither");

	facts = Skirmish_New();
	facts.SoleSurvivor = true;
	Check(!Search_Runs(facts, true) && Defence_Runs(facts, true), "Sole Survivor: no search, defence runs");
	facts = Skirmish_New();
	facts.DiscArena = true;
	Check(!Search_Runs(facts, true) && Defence_Runs(facts, true), "Disc Arena: no search, defence runs");
	facts = Skirmish_New();
	facts.OrbitalDrop = true;
	Check(!Search_Runs(facts, true) && Defence_Runs(facts, true), "Orbital Drop: no search, defence runs");
	facts = Skirmish_New();
	facts.HordeMode = true;
	Check(!Search_Runs(facts, true) && Defence_Runs(facts, true), "Horde Defence: a computer ally does not search, its defence runs");
	Check(!Attack_Runs(facts, true), "Horde Defence: no stage 3 attacks");
	facts = Skirmish_New();
	Check(Attack_Runs(facts, true) && !Attack_Runs(facts, false), "stage 3 runs for a new skirmish computer, and its key turns it off");
	facts.Seat = CLASSIC;
	Check(!Attack_Runs(facts, true), "a classic seat never gets stage 3");
	facts = Skirmish_New();
	facts.Campaign = true;
	Check(!Attack_Runs(facts, true), "the campaign never gets stage 3");
	facts = Skirmish_New();
	facts.SoleSurvivor = true;
	Check(!Attack_Runs(facts, true), "Sole Survivor: no stage 3");

	// The storage rule in Horde Defence: every computer house that defends there, whatever its seat.
	facts = Skirmish_New();
	Check(!Horde_Defender(facts), "a skirmish computer is no Horde defender");
	facts.HordeMode = true;
	Check(Horde_Defender(facts), "Horde Defence: a new computer defends");
	facts.Seat = CLASSIC;
	Check(Horde_Defender(facts), "Horde Defence: a classic computer defends too");
	facts.Horde = true;
	Check(!Horde_Defender(facts), "the horde's own house is no defender");
	facts = Skirmish_New();
	facts.HordeMode = true;
	facts.Human = true;
	Check(!Horde_Defender(facts), "a player is no computer defender");
	facts.Human = false;
	facts.Campaign = true;
	Check(!Horde_Defender(facts), "a campaign house is no Horde defender");
	facts.Campaign = false;
	facts.Definitive = false;
	Check(!Horde_Defender(facts), "no Horde defender's rule off the Definitive rules");

	Check(Parse_Force("new") == NEW && Parse_Force("NEW") == NEW && Parse_Force("Classic") == CLASSIC,
		"the harness force reads new and classic in any case");
	Check(Parse_Force("") == FORCE_NONE && Parse_Force("newer") == FORCE_NONE && Parse_Force(nullptr) == FORCE_NONE,
		"anything else is no force");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
