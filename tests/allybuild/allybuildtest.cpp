#include "allybuild.h"

#include <cstdio>

namespace {

int g_failures = 0;

void Check(bool ok, char const * expr, int line)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
		++g_failures;
	}
}

#define CHECK(expr) Check((expr), #expr, __LINE__)

void Test_From_Raw(void)
{
	using namespace AllyBuild;
	CHECK(From_Raw(-1) == Eligibility::Unset);
	CHECK(From_Raw(-42) == Eligibility::Unset);
	CHECK(From_Raw(0) == Eligibility::No);
	CHECK(From_Raw(1) == Eligibility::Yes);
	CHECK(From_Raw(2) == Eligibility::Unset);
}

void Test_Truth_Table(void)
{
	using namespace AllyBuild;
	Eligibility const elig_vals[3] = {Eligibility::Unset, Eligibility::No, Eligibility::Yes};
	// Exhaustive 2^7 * 3 = 384 cases.
	for (int mask = 0; mask < (1 << 7); ++mask) {
		bool const same_house = (mask & (1 << 0)) != 0;
		bool const is_base_struct = (mask & (1 << 1)) != 0;
		bool const build_off_ally = (mask & (1 << 2)) != 0;
		bool const mutual_ally = (mask & (1 << 3)) != 0;
		bool const is_conyard = (mask & (1 << 4)) != 0;
		bool const base_normal = (mask & (1 << 5)) != 0;
		bool const occupiable = (mask & (1 << 6)) != 0;
		for (Eligibility const e : elig_vals) {
			bool expected = false;
			if (same_house) {
				expected = is_base_struct;
			} else if (build_off_ally && mutual_ally && !occupiable) {
				if (e == Eligibility::No) {
					expected = false;
				} else if (e == Eligibility::Yes) {
					expected = true;
				} else {
					expected = is_conyard && base_normal;
				}
			}
			CHECK(Can_Build_Off_Structure(same_house, is_base_struct, build_off_ally, mutual_ally, is_conyard, base_normal, occupiable, e) == expected);
		}
	}
}

}

int main(void)
{
	Test_From_Raw();
	Test_Truth_Table();
	if (g_failures > 0) {
		std::fprintf(stderr, "AllyBuildTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("AllyBuildTest PASSED\n");
	return(0);
}
