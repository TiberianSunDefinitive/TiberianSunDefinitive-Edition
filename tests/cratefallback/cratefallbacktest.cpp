#include "cratefallback.h"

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

}

int main(void)
{
	CHECK(!CrateFallback::Should_Fall_Back_To_Money(false, false));
	CHECK(!CrateFallback::Should_Fall_Back_To_Money(false, true));
	CHECK(CrateFallback::Should_Fall_Back_To_Money(true, false));
	CHECK(!CrateFallback::Should_Fall_Back_To_Money(true, true));

	if (g_failures > 0) {
		std::fprintf(stderr, "CrateFallbackTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("CrateFallbackTest PASSED\n");
	return(0);
}
