#include "airtrack.h"
#include "carryallrules.h"
#include "simopt2.h"

#include <cstdio>

namespace {

int failures = 0;

void Expect(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++failures;
	}
}

}

int main()
{
	using AirTrack::Is_Flying_Locomotor;
	using AirTrack::Within_Explosion_Radius;

	// Flying type / locomotor membership for units and infantry
	Expect(!Is_Flying_Locomotor(false, false, false, false), "ground type excluded");
	Expect(Is_Flying_Locomotor(true, false, false, false), "flagged type (jumpjet/jellyfish) included");
	Expect(Is_Flying_Locomotor(false, true, false, false), "jumpjet locomotor included without flag");
	Expect(Is_Flying_Locomotor(false, false, true, false), "flyer locomotor included without flag");
	Expect(Is_Flying_Locomotor(false, false, false, true), "levitate locomotor included without flag");

	// Explosion radius checks
	constexpr int CELL_W = 256;
	Expect(!Within_Explosion_Radius(0, 0, 0, 0), "zero radius excludes");
	Expect(Within_Explosion_Radius(0, 0, 0, CELL_W), "exact center included");
	Expect(Within_Explosion_Radius(CELL_W - 1, 0, 0, CELL_W), "just inside X axis included");
	Expect(!Within_Explosion_Radius(CELL_W, 0, 0, CELL_W), "exact radius boundary excluded");
	Expect(!Within_Explosion_Radius(-CELL_W, 0, 0, CELL_W), "negative boundary excluded");
	Expect(!Within_Explosion_Radius(180, 180, 100, CELL_W), "corner outside sphere excluded");
	Expect(Within_Explosion_Radius(100, 100, 100, CELL_W), "interior diagonal included");

	// Unique membership, removal ordering, and invalidation/rebuild across load
	SimOpt2::OrderedSubList<int> list;
	list.Clear_Valid();
	list.Append_Unique_If_Valid(10);
	list.Append_Unique_If_Valid(20);
	list.Append_Unique_If_Valid(10); // duplicate rejected
	list.Append_Unique_If_Valid(30);
	Expect(list.Data().size() == 3, "unique append rejects duplicates");
	Expect(list.Data()[0] == 10 && list.Data()[1] == 20 && list.Data()[2] == 30, "relative order preserved");

	list.Remove_First_If_Valid(20);
	Expect(list.Data().size() == 2 && list.Data()[0] == 10 && list.Data()[1] == 30, "removal preserves order");

	list.Invalidate();
	Expect(!list.Is_Valid() && list.Data().empty(), "invalidate clears list after load");
	list.Append_Unique_If_Valid(99);
	Expect(list.Data().empty(), "invalid list ignores appends until rebuilt");

	list.Clear_Valid();
	list.Append_Unique_If_Valid(42);
	Expect(list.Data().size() == 1 && list.Data()[0] == 42, "rebuild restores tracking cleanly");

	// Low/grounded carryall with cargo vs empty carryall
	Expect(CarryallRules::Is_Low_Loaded_Carryall(true, 0, true), "grounded loaded carryall flagged");
	Expect(!CarryallRules::Is_Low_Loaded_Carryall(true, 0, false), "grounded empty carryall not flagged");
	Expect(!CarryallRules::Is_Low_Loaded_Carryall(false, 0, true), "undown carryall not flagged");

	return failures == 0 ? 0 : 1;
}
