/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "observerbattle.h"

#include <cstdio>
#include <string_view>


namespace
{
	using namespace ObserverBattle;
	constexpr int TICKS = 15;
	int Failures = 0;

	void Check(bool ok, char const * message)
	{
		if (!ok) {
			std::fprintf(stderr, "FAIL: %s\n", message);
			++Failures;
		}
	}


	void Test_Grouping()
	{
		Battle fight;
		Hit attack{0, 1, 15, 20, 40, Target::UNIT, false, 800, "Titan"};
		Check(!fight.Includes(-1) && !fight.Can_Merge(attack, TICKS), "empty report has no players");
		fight.Add(attack);
		Check(fight.Includes(0) && fight.Includes(1) && !fight.Includes(2), "either player's filter finds a fight");
		Check(fight.Right.Count == 0 && fight.Right.Credits == 0, "damage alone is not a loss");
		Check(std::string_view(fight.Label()) == "SKIRMISH", "single contact starts a skirmish");

		Hit reply{1, 0, 90, 26, 40, Target::UNIT, true, 600, "Attack Cycle"};
		Check(fight.Can_Merge(reply, TICKS), "return fire at six cells and five seconds joins the fight");
		fight.Add(reply);
		Check(fight.First == 0 && fight.Second == 1, "return fire preserves the sides");
		Check(fight.Left.Credits == 600 && fight.Left.Count == 1 && fight.Left.Name == "Attack Cycle", "attacker loss");
		attack.Tick = 165;
		attack.X = 32;
		attack.Destroyed = true;
		Check(fight.Can_Merge(attack, TICKS), "a moving fight uses latest cell and frame");
		fight.Add(attack);
		Check(fight.Right.Credits == 800 && fight.Right.Count == 1, "defender loss");
		Check(std::string_view(fight.Label()) == "BATTLE", "multiple losses distinguish a battle");

		Hit other = attack;
		other.Y += 6;
		++other.X;
		Check(!fight.Can_Merge(other, TICKS), "separate a nearby fight beyond the circular radius");
		other = attack;
		other.Attacker = 2;
		Check(!fight.Can_Merge(other, TICKS), "same target and new attacker are a distinct pair");
		other.Attacker = other.Victim;
		Check(!fight.Can_Merge(other, TICKS), "self damage is not combat");
		other = attack;
		other.Tick += 76;
		Check(!fight.Can_Merge(other, TICKS), "gap longer than five seconds ends a fight");
		Check(!fight.Can_Merge(reply, TICKS), "old frame cannot join after a rewind");
	}


	void Test_Raid_And_Base_Loss()
	{
		Battle fight;
		fight.Add({3, 4, 0, 20, 30, Target::HARVESTER, false, 1400, nullptr});
		Check(std::string_view(fight.Label()) == "HARVESTER RAID" && !fight.Right.Harvesters, "raid without a kill");
		fight.Add({3, 4, 1, 20, 30, Target::HARVESTER, true, 1400, "Harvester"});
		fight.Add({3, 4, 1, 20, 30, Target::HARVESTER, true, 1400, "Harvester"});
		Check(fight.Right.Harvesters == 2 && fight.Right.Credits == 2800, "same-frame kills count separately");
		char name[] = "War Factory";
		fight.Add({3, 4, 4, 20, 30, Target::KEY_STRUCTURE, true, 2000, name});
		name[0] = 'X';
		fight.Add({3, 4, 4, 20, 30, Target::STRUCTURE, true, 300, "Power Plant"});
		fight.Add({3, 4, 5, 20, 30, Target::UNIT, true, -1, nullptr});
		Check(std::string_view(fight.Label()) == "BASE ASSAULT", "assault takes precedence over the raid");
		Check(fight.Right.Name == "War Factory", "retain a copy of the key structure name");
		Check(fight.Right.Structures == 2 && fight.Right.Count == 5 && fight.Right.Credits == 5100, "mixed losses");
		fight.Add({3, 4, 6, 20, 30, Target::UNIT, true, INT_MAX, "Modded unit"});
		Check(fight.Right.Credits == INT_MAX, "replacement cost saturates without wrapping");
	}


	void Test_Camera_Priority()
	{
		Battle minor, raid, costly;
		Check(!minor.Priority(0, TICKS), "empty item has no camera priority");
		minor.Add({1, 2, 0, 0, 0, Target::UNIT, false, 0, nullptr});
		raid.Add({2, 3, 0, 0, 0, Target::HARVESTER, true, 1400, "Harvester"});
		costly.Add({4, 5, 0, 0, 0, Target::KEY_STRUCTURE, true, 6000, "Yard"});
		Check(raid.Priority(0, TICKS) > minor.Priority(0, TICKS), "raid outranks a stray shot");
		Check(costly.Priority(0, TICKS) > raid.Priority(0, TICKS), "major loss attracts attention");
		minor.Add({1, 2, 6 * TICKS, 0, 0, Target::UNIT, false, 0, nullptr});
		Check(minor.Priority(6 * TICKS, TICKS) > costly.Priority(6 * TICKS, TICKS), "active over concluded");
		Check(!minor.Priority(1, TICKS), "no future reports");
		Check(raid.Priority(30 * TICKS - 1, TICKS) > 0 && !raid.Priority(30 * TICKS, TICKS), "expire after 30 seconds");
	}
}


int main()
{
	Test_Grouping();
	Test_Raid_And_Base_Loss();
	Test_Camera_Priority();
	return(Failures == 0 ? 0 : 1);
}
