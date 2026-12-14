#pragma once

#include <algorithm>

// Pure rules behind the computer-player economy and team fixes (AIFix predicates in aifix.h).
// No engine dependencies, so tests/aieconomy compiles them alone.
namespace AIEconomy
{
	enum {
		TIBERIUM_RECHECK_PERIOD = 1800,
		TIBERIUM_RECHECK_STAGGER = 37,
		EXTRA_REFINERY_SPREAD = 3,
		PLACEMENT_FALLBACK_RADIUS = 12
	};

	// True on the one frame per period when a house forgets that its harvesters found no Tiberium.
	inline bool Tiberium_Short_Recheck_Due(long frame, int house_id)
	{
		if (frame < 0 || house_id < 0) {
			return(false);
		}
		return(((frame + (long)house_id * TIBERIUM_RECHECK_STAGGER) % TIBERIUM_RECHECK_PERIOD) == 0);
	}

	// Last plan slot an extra refinery may follow: at most the fourth slot after the first refinery.
	inline int Extra_Refinery_Last_Slot(int first_refinery, int plan_count)
	{
		return(std::max(first_refinery, std::min(first_refinery + EXTRA_REFINERY_SPREAD, plan_count - 1)));
	}

	// Cells on the square ring at a radius, in a fixed order starting at the top left corner.
	inline int Ring_Cell_Count(int radius)
	{
		return(radius <= 0 ? 1 : 8 * radius);
	}

	inline void Ring_Cell(int radius, int index, int & dx, int & dy)
	{
		if (radius <= 0) {
			dx = dy = 0;
			return;
		}
		int const side = 2 * radius;
		int const leg = index / side;
		int const step = index % side;
		switch (leg) {
			case 0: dx = -radius + step; dy = -radius; break;
			case 1: dx = radius; dy = -radius + step; break;
			case 2: dx = radius - step; dy = radius; break;
			default: dx = -radius; dy = radius - step; break;
		}
	}

	// A computer team still forming is sent off part-filled once it is old and a missing member can never arrive.
	inline bool Launch_Unfilled_Team(int age, int delay, bool has_members, bool can_fill)
	{
		return(has_members && !can_fill && age > delay);
	}

	// The recruit group of a team type: SkirmishGroup, where given, replaces Group outside the campaign.
	inline int Team_Group(int group, bool has_skirmish_group, int skirmish_group, bool campaign)
	{
		return((has_skirmish_group && !campaign) ? skirmish_group : group);
	}

	// Whether a computer short of money may sell off or send everything hunting: not without refineries
	// (Megawealth) and not in Orbital Drop, where a computer builds nothing.
	inline bool Raise_Money_Applies(bool refinery_barred, bool drop_mode)
	{
		return(!refinery_barred && !drop_mode);
	}
}
