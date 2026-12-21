#include "healersupport.h"

#include <cstdio>
#include <vector>

namespace {

int failures = 0;

void Expect(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++failures;
	}
}

HealerSupport::Candidate Make_Combatant(int id, int x, int y)
{
	HealerSupport::Candidate c;
	c.ObjectId = id;
	c.X = x;
	c.Y = y;
	c.IsSelf = false;
	c.IsActive = true;
	c.IsDown = true;
	c.InLimbo = false;
	c.SameHouse = true;
	c.IsBuilding = false;
	c.IsWeaponEquipped = true;
	c.CombatDamage = 25;
	return c;
}

}

int main()
{
	using namespace HealerSupport;

	// Empty selection falls back to self (-1)
	std::vector<Candidate> empty;
	Expect(Select_Guard_Target_Index(0, 0, empty) == -1, "empty list returns -1");

	// Nearest owned combatant wins
	{
		std::vector<Candidate> list = {
			Make_Combatant(1, 500, 0),
			Make_Combatant(2, 100, 0),
			Make_Combatant(3, 250, 0),
		};
		Expect(Select_Guard_Target_Index(0, 0, list) == 1, "nearest owned combatant selected");
	}

	// Exact distance tie breaks deterministically by lowest ObjectId regardless of order
	{
		std::vector<Candidate> a = {
			Make_Combatant(50, 100, 0),
			Make_Combatant(12, -100, 0),
			Make_Combatant(30, 0, 100),
		};
		std::vector<Candidate> b = {
			Make_Combatant(30, 0, 100),
			Make_Combatant(50, 100, 0),
			Make_Combatant(12, -100, 0),
		};
		Expect(a[Select_Guard_Target_Index(0, 0, a)].ObjectId == 12, "tie broken by lowest ObjectId (order A)");
		Expect(b[Select_Guard_Target_Index(0, 0, b)].ObjectId == 12, "tie broken by lowest ObjectId (order B)");
	}

	// Ineligible candidates skipped: self, inactive, not down, limbo, allied non-owned, building, unarmed, healer, zero-damage
	{
		std::vector<Candidate> list;
		Candidate self = Make_Combatant(1, 0, 0);
		self.IsSelf = true;
		list.push_back(self);

		Candidate inactive = Make_Combatant(2, 10, 0);
		inactive.IsActive = false;
		list.push_back(inactive);

		Candidate not_down = Make_Combatant(3, 10, 0);
		not_down.IsDown = false;
		list.push_back(not_down);

		Candidate limbo = Make_Combatant(4, 10, 0);
		limbo.InLimbo = true;
		list.push_back(limbo);

		Candidate ally = Make_Combatant(5, 10, 0);
		ally.SameHouse = false;
		list.push_back(ally);

		Candidate bldg = Make_Combatant(6, 10, 0);
		bldg.IsBuilding = true;
		list.push_back(bldg);

		Candidate unarmed = Make_Combatant(7, 10, 0);
		unarmed.IsWeaponEquipped = false;
		list.push_back(unarmed);

		Candidate healer = Make_Combatant(8, 10, 0);
		healer.CombatDamage = -20;
		list.push_back(healer);

		Candidate zero_dmg = Make_Combatant(9, 10, 0);
		zero_dmg.CombatDamage = 0;
		list.push_back(zero_dmg);

		Expect(Select_Guard_Target_Index(0, 0, list) == -1, "all ineligible candidates fall back to self");

		list.push_back(Make_Combatant(10, 1000, 0));
		Expect(Select_Guard_Target_Index(0, 0, list) == 9, "only eligible far combatant selected");
	}

	// Large coordinates use 64-bit squared distance without overflow
	{
		std::vector<Candidate> list = {
			Make_Combatant(1, 100000, 100000),
			Make_Combatant(2, 50000, 50000),
		};
		Expect(Select_Guard_Target_Index(0, 0, list) == 1, "large coordinates avoid overflow");
	}

	return failures == 0 ? 0 : 1;
}
