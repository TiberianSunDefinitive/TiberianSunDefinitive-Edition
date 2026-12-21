#include "buildorder.h"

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

void Test_Explicit_Key_Order(void)
{
	using namespace BuildOrder;

	// Legacy 5-arg aggregate initializers still compile with explicit sort unset.
	Key const plain_low{GROUP_POWER, 1, 300, 1, 0};
	Key const plain_high{GROUP_TECH, 5, 1000, 1, 1};
	CHECK(Less(plain_low, plain_high));
	CHECK(!Less(plain_high, plain_low));

	// Explicit CameoSortOrder always sorts before implicit items, even across groups.
	Key const exp_neg{GROUP_TECH, 10, 5000, 1, 9, true, -5};
	Key const exp_zero{GROUP_POWER, 1, 100, 1, 8, true, 0};
	Key const exp_pos{GROUP_POWER, 1, 100, 1, 7, true, 10};
	CHECK(Less(exp_neg, exp_zero));
	CHECK(Less(exp_zero, exp_pos));
	CHECK(Less(exp_pos, plain_low));
	CHECK(!Less(plain_low, exp_pos));

	// Equal explicit values fall back to group/tech/cost/kind/index.
	Key const exp_tie_a{GROUP_POWER, 1, 100, 1, 2, true, 5};
	Key const exp_tie_b{GROUP_POWER, 1, 200, 1, 1, true, 5};
	CHECK(Less(exp_tie_a, exp_tie_b));
}

void Test_Super_Key_Order(void)
{
	using namespace BuildOrder;

	SuperKey const s_slow{false, 0, 9000, 0};
	SuperKey const s_fast{false, 0, 3000, 1};
	SuperKey const s_exp_a{true, -1, 9999, 5};
	SuperKey const s_exp_b{true, 2, 1000, 4};

	// Without recharge sorting, implicit items keep rules index order.
	CHECK(Super_Less(s_slow, s_fast, false));
	CHECK(!Super_Less(s_fast, s_slow, false));

	// With recharge sorting, shorter recharge precedes longer recharge.
	CHECK(Super_Less(s_fast, s_slow, true));
	CHECK(!Super_Less(s_slow, s_fast, true));

	// Explicit CameoSortOrder beats both recharge sorting and rules index.
	CHECK(Super_Less(s_exp_a, s_exp_b, false));
	CHECK(Super_Less(s_exp_a, s_exp_b, true));
	CHECK(Super_Less(s_exp_b, s_fast, true));
	CHECK(Super_Less(s_exp_b, s_slow, false));
	CHECK(!Super_Less(s_fast, s_exp_b, true));

	// Equal recharge falls back to index.
	SuperKey const s_eq_a{false, 0, 4500, 1};
	SuperKey const s_eq_b{false, 0, 4500, 2};
	CHECK(Super_Less(s_eq_a, s_eq_b, true));
	CHECK(!Super_Less(s_eq_b, s_eq_a, true));
}

}

int main(void)
{
	Test_Explicit_Key_Order();
	Test_Super_Key_Order();
	if (g_failures > 0) {
		std::fprintf(stderr, "CameoSortTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("CameoSortTest PASSED\n");
	return(0);
}
