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

	// Crane repair vehicle identification, contact-first approach, and broadside/rear working arcs
	{
		Expect(Is_Crane_Repairer(true, false, true, true), "non-turreted spark-welding repair unit identified");
		Expect(!Is_Crane_Repairer(true, true, true, true), "turreted repair IFV is not a hull-crane repairer");
		Expect(!Is_Crane_Repairer(false, false, true, true), "infantry medic is not a hull-crane repairer");
		Expect(!Is_Crane_Repairer(true, false, false, true), "combat unit is not a hull-crane repairer");

		Expect(Should_Close_For_Contact(true, false, 512), "crane repairer closes from 2 cells");
		Expect(Should_Close_For_Contact(true, false, 362), "crane repairer closes from diagonal to cardinal");
		Expect(!Should_Close_For_Contact(true, false, 256), "crane repairer stops closing at cardinal contact");
		Expect(!Should_Close_For_Contact(true, true, 512), "hold-ground crane repairer stays put");

		Expect(!Should_Abort_Path_At_Range(true, 512, true), "crane repairer keeps rolling into clear contact cell");
		Expect(Should_Abort_Path_At_Range(true, 512, false), "crane repairer aborts when contact cell is occupied");
		Expect(Should_Abort_Path_At_Range(true, 256, true), "crane repairer stops upon reaching cardinal contact");
		Expect(Should_Abort_Path_At_Range(false, 512, true), "normal unit still stops immediately at weapon range");

		auto const card = Order_Ring_Offsets(15, 10, 10, 10, false);
		Expect(card[0].DX == 1 && card[0].DY == 0, "nearest cardinal cell ordered first");
		auto const diag = Order_Ring_Offsets(15, 15, 10, 10, true);
		Expect(diag[0].DX == 1 && diag[0].DY == 1, "nearest diagonal cell ordered first");

		std::int16_t want = 0;
		Expect(Crane_Hull_Desired_Facing(0, 0, 256, want) && want == -16384, "nose-on cardinal pivots 90 deg broadside");
		Expect(Crane_Hull_Desired_Facing(0, 4000, 256, want) && want == static_cast<std::int16_t>(4000 - 16384), "slight right cardinal pivots to nearer broadside");
		Expect(Crane_Hull_Desired_Facing(0, -4000, 256, want) && want == static_cast<std::int16_t>(-4000 + 16384), "slight left cardinal pivots to nearer broadside");
		Expect(!Crane_Hull_Desired_Facing(0, 16384, 256, want), "already broadside cardinal keeps heading");
		Expect(!Crane_Hull_Desired_Facing(0, static_cast<std::int16_t>(-32768), 256, want), "rear cardinal keeps heading");

		Expect(Crane_Hull_Desired_Facing(0, 16384, 362, want), "broadside diagonal swings rear crane toward patient");
		int const diag_rel = std::abs(static_cast<int>(static_cast<std::int16_t>(16384 - want)));
		Expect(diag_rel >= 29000, "diagonal desired heading puts rear crane toward patient");
		Expect(!Crane_Hull_Desired_Facing(0, static_cast<std::int16_t>(-32768), 362, want), "rear diagonal keeps heading");
		Expect(!Crane_Hull_Desired_Facing(0, 0, 512, want), "2-cell fallback does not spin hull");
	}

	return failures == 0 ? 0 : 1;
}
