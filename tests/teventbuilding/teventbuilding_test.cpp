#include "teventbuilding.h"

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
	using TEventBuilding::Building_Exists;

	// In production / waiting for placement: ABQuantity == 0
	Expect(!Building_Exists(3, 10, true, false, 0), "in production or awaiting placement returns false");
	// Placed or captured: ABQuantity > 0
	Expect(Building_Exists(3, 10, true, false, 1), "placed building returns true");
	Expect(Building_Exists(3, 10, true, false, 4), "multiple placed buildings return true");
	// Destroyed or sold: ABQuantity drops back to 0
	Expect(!Building_Exists(3, 10, true, false, 0), "destroyed/sold building returns false");
	// Negative active count refused
	Expect(!Building_Exists(3, 10, true, false, -1), "negative count refused");
	// Insignificant=yes remains excluded even when ABQuantity > 0
	Expect(!Building_Exists(3, 10, true, true, 2), "insignificant building excluded");
	// Invalid index / missing type
	Expect(!Building_Exists(-1, 10, true, false, 1), "negative structure index rejected");
	Expect(!Building_Exists(10, 10, true, false, 1), "out-of-bounds structure index rejected");
	Expect(!Building_Exists(0, 0, true, false, 1), "empty type table rejected");
	Expect(!Building_Exists(2, 10, false, false, 1), "null type entry rejected");
	// Valid boundary indices
	Expect(Building_Exists(0, 10, true, false, 1), "index 0 accepted");
	Expect(Building_Exists(9, 10, true, false, 1), "last index accepted");

	using TEventBuilding::Building_Does_Not_Exist;
	Expect(Building_Does_Not_Exist(3, 10, true, 0), "absent building returns true");
	Expect(!Building_Does_Not_Exist(3, 10, true, 1), "standing building returns false");
	Expect(!Building_Does_Not_Exist(3, 10, true, 4), "multiple standing buildings return false");
	Expect(!Building_Does_Not_Exist(3, 10, true, -1), "negative count rejected");
	Expect(!Building_Does_Not_Exist(-1, 10, true, 0), "negative index rejected");
	Expect(!Building_Does_Not_Exist(10, 10, true, 0), "out-of-bounds index rejected");
	Expect(!Building_Does_Not_Exist(0, 0, true, 0), "empty type table rejected");
	Expect(!Building_Does_Not_Exist(2, 10, false, 0), "null type entry rejected");
	Expect(Building_Does_Not_Exist(0, 10, true, 0), "index 0 absent accepted");
	Expect(Building_Does_Not_Exist(9, 10, true, 0), "last index absent accepted");

	return failures == 0 ? 0 : 1;
}
