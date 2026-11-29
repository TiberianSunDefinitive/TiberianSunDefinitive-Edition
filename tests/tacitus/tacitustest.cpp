/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The Tacitus Fragments fragment count, tech level ladder, raid time and decoding team.

#include "tacitusmath.h"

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


bool Same(TacitusMath::LadderType const & ladder, int const * levels, int count)
{
	if (ladder.Count != count) return(false);
	for (int step = 0; step < count; step++) {
		if (ladder.Level[step] != levels[step]) return(false);
	}
	return(true);
}

}	// namespace


int main(void)
{
	using namespace TacitusMath;

	// Fragment count.
	Check(Fragment_Count(2) == 5 && Fragment_Count(4) == 5, "two to four players get five fragments");
	Check(Fragment_Count(5) == 7 && Fragment_Count(8) == 7, "five to eight players get seven fragments");

	// Ladders.
	int const five[] = {1, 3, 5, 7, 9, 10};
	int const seven[] = {1, 3, 4, 5, 7, 8, 9, 10};
	Check(Same(Default_Ladder(5), five, 6), "default ladder for five is 1,3,5,7,9,10");
	Check(Same(Default_Ladder(7), seven, 8), "default ladder for seven is 1,3,4,5,7,8,9,10");
	int const custom[] = {1, 2, 4, 6, 8, 10};
	Check(Same(Parse_Ladder("1, 2,4,6 ,8,10", 5), custom, 6), "a well-formed ladder is read");
	Check(Same(Parse_Ladder("", 5), five, 6), "an empty ladder falls back to the default");
	Check(Same(Parse_Ladder("1,3,5,7,9", 5), five, 6), "a ladder one step short falls back");
	Check(Same(Parse_Ladder("1,3,5,4,9,10", 5), five, 6), "a falling ladder falls back");
	Check(Same(Parse_Ladder("1,3,5,7,9,11", 5), five, 6), "a level above 10 falls back");
	Check(Same(Parse_Ladder("1,3,x,7,9,10", 5), five, 6), "a ladder with junk falls back");
	Check(Same(Parse_Ladder("1,3,4,5,7,8,9,10", 5), five, 6), "a seven-fragment ladder is refused for five");

	// Levels.
	LadderType const ladder = Default_Ladder(5);
	Check(Level_For(ladder, 0) == 1, "nothing stored is tech level 1");
	Check(Level_For(ladder, 2) == 5, "two stored is tech level 5");
	Check(Level_For(ladder, 5) == 10, "all five stored is tech level 10");
	Check(Level_For(ladder, 9) == 10 && Level_For(ladder, -1) == 1, "counts outside the ladder are held to its ends");
	Check(Level_For(LadderType{}, 3) == 1, "an empty ladder gives level 1");

	// Raids.
	Check(Raid_Frames(6, 15, 2, 2) == 90, "a raid by the leader's equal takes 6 s");
	Check(Raid_Frames(6, 15, 1, 3) == 45, "a raid by a team behind the leader takes half");
	Check(Raid_Frames(0, 15, 0, 0) == 1, "a raid takes at least one frame");

	// Decoding.
	int const none[] = {2, 3};
	int const all[] = {0, 5, 0};
	Check(Decoding_Team(none, 2, 5) == -1, "nobody holding everything decodes nothing");
	Check(Decoding_Team(all, 3, 5) == 1, "the team holding every fragment decodes");
	Check(Decoding_Team(all, 3, 0) == -1, "a match with no fragments has no decoder");

	// Carrier speed.
	Check(Carrier_Speed(100, 75) == 75, "a carrier moves at 75%");
	Check(Carrier_Speed(100, 0) == 10 && Carrier_Speed(100, 150) == 100, "the percentage is held to 10-100");

	std::printf("%s\n", Failures == 0 ? "All checks passed." : "Some checks FAILED.");
	return(Failures == 0 ? 0 : 1);
}
