#include "mapgenhouses.h"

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

void ExpectEq(std::vector<int> const & got, std::vector<int> const & expected, char const * msg)
{
	if (got != expected) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++failures;
	}
}

}

int main()
{
	using namespace MapGenHouses;

	int dummy = 1;
	int * const p = &dummy;

	// Zero declared types
	ExpectEq(Declared_Indices_To_Create<int *>(0, nullptr, 0), {}, "zero types null ptr");
	Expect(Default_Player_Index<int *>(nullptr, 0, 0) == -1, "zero types player index -1");

	// One declared type
	int * one[] = { p };
	ExpectEq(Declared_Indices_To_Create(0, one, 1), { 0 }, "one type");
	Expect(Default_Player_Index(one, 1, 0) == 0, "one type player 0");
	Expect(Default_Player_Index(one, 1, 3) == 0, "one type fallback to 0");

	// Two declared types
	int * two[] = { p, p };
	ExpectEq(Declared_Indices_To_Create(0, two, 2), { 0, 1 }, "two types");
	Expect(Default_Player_Index(two, 2, 0) == 0, "two types preferred 0");

	// Three declared types
	int * three[] = { p, p, p };
	ExpectEq(Declared_Indices_To_Create(0, three, 3), { 0, 1, 2 }, "three types");

	// Stock four declared types preserve order
	int * four[] = { p, p, p, p };
	ExpectEq(Declared_Indices_To_Create(0, four, 4), { 0, 1, 2, 3 }, "stock four types exact order");
	Expect(Default_Player_Index(four, 4, 0) == 0, "stock player index 0");

	// More than four declared types
	int * six[] = { p, p, p, p, p, p };
	ExpectEq(Declared_Indices_To_Create(0, six, 6), { 0, 1, 2, 3, 4, 5 }, "six types all created in order");

	// Sparse null slots skipped cleanly
	int * sparse[] = { nullptr, p, nullptr, p, p };
	ExpectEq(Declared_Indices_To_Create(0, sparse, 5), { 1, 3, 4 }, "sparse skips nulls");
	Expect(Default_Player_Index(sparse, 5, 0) == 1, "sparse preferred null falls back to 1");
	Expect(Default_Player_Index(sparse, 5, 3) == 3, "sparse valid preferred 3 kept");

	// All nulls
	int * all_null[] = { nullptr, nullptr };
	ExpectEq(Declared_Indices_To_Create(0, all_null, 2), {}, "all null creates none");
	Expect(Default_Player_Index(all_null, 2, 0) == -1, "all null player index -1");

	// Existing houses suppress creation (no duplicates on refresh)
	ExpectEq(Declared_Indices_To_Create(1, four, 4), {}, "existing 1 suppresses creation");
	ExpectEq(Declared_Indices_To_Create(4, six, 6), {}, "existing 4 suppresses creation");

	// Negative count safe
	ExpectEq(Declared_Indices_To_Create(0, four, -2), {}, "negative count empty");
	Expect(Default_Player_Index(four, -2, 0) == -1, "negative count player -1");

	return(failures == 0 ? 0 : 1);
}
