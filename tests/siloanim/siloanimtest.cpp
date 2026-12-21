#include "buildinganimlogic.h"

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

void Test_Has_Anim_Spec_And_Displace(void)
{
	using namespace BuildingAnimLogic;

	CHECK(!Has_Anim_Spec(nullptr, nullptr));
	CHECK(!Has_Anim_Spec("", ""));
	CHECK(Has_Anim_Spec("OPENANIM", ""));
	CHECK(Has_Anim_Spec("", "OPENANIMD"));
	CHECK(Has_Anim_Spec("OPENANIM", "OPENANIMD"));

	// 2-arg overload.
	CHECK(!Silo_Launch_Displaces_Active_One(false, true));
	CHECK(!Silo_Launch_Displaces_Active_One(true, false));
	CHECK(Silo_Launch_Displaces_Active_One(true, true));

	// 4-arg overload exhaustive truth table.
	for (int mask = 0; mask < (1 << 4); ++mask) {
		bool const is_nuke = (mask & 1) != 0;
		bool const s1 = (mask & 2) != 0;
		bool const s2 = (mask & 4) != 0;
		bool const s3 = (mask & 8) != 0;
		CHECK(Silo_Launch_Displaces_Active_One(is_nuke, s1, s2, s3) == (is_nuke && (s1 || s2 || s3)));
	}
}

void Test_Silo_Next_Anim_On_Detach(void)
{
	using namespace BuildingAnimLogic;

	int const slots[4] = {BANIM_SPECIAL_ONE, BANIM_SPECIAL_TWO, BANIM_SPECIAL_THREE, BANIM_ACTIVE_ONE};
	for (int const slot : slots) {
		for (int mask = 0; mask < (1 << 6); ++mask) {
			bool const is_nuke = (mask & (1 << 0)) != 0;
			bool const busy = (mask & (1 << 1)) != 0;
			int const strength = (mask & (1 << 2)) != 0 ? 100 : 0;
			bool const active_one = (mask & (1 << 3)) != 0;
			bool const has_s2 = (mask & (1 << 4)) != 0;
			bool const has_s3 = (mask & (1 << 5)) != 0;

			SiloAnimAction expected = SiloAnimAction::None;
			if (is_nuke && !busy && strength > 0) {
				if (slot == BANIM_SPECIAL_ONE) {
					if (has_s2) expected = SiloAnimAction::StartSpecialTwo;
					else if (has_s3) expected = SiloAnimAction::StartSpecialThree;
					else if (!active_one) expected = SiloAnimAction::RestoreActiveOne;
				} else if (slot == BANIM_SPECIAL_TWO) {
					if (has_s3) expected = SiloAnimAction::StartSpecialThree;
					else if (!active_one) expected = SiloAnimAction::RestoreActiveOne;
				} else if (slot == BANIM_SPECIAL_THREE) {
					if (!active_one) expected = SiloAnimAction::RestoreActiveOne;
				}
			}

			CHECK(Silo_Next_Anim_On_Detach(slot, is_nuke, busy, strength, active_one, has_s2, has_s3) == expected);
		}
	}
}

}

int main(void)
{
	Test_Has_Anim_Spec_And_Displace();
	Test_Silo_Next_Anim_On_Detach();
	if (g_failures > 0) {
		std::fprintf(stderr, "SiloAnimTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("SiloAnimTest PASSED\n");
	return(0);
}
