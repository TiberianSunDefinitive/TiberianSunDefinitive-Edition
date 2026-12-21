#include "sidebartabcmd.h"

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

void Test_Sidebar_Tab_Cmd(void)
{
	using namespace SidebarTabCmd;

	CHECK(Tab_Index_For(Category::Structure) == 0);
	CHECK(Tab_Index_For(Category::Infantry) == 2);
	CHECK(Tab_Index_For(Category::Unit) == 3);
	CHECK(Tab_Index_For(Category::Special) == 0);

	CHECK(!Fires_Superweapon(Category::Structure));
	CHECK(!Fires_Superweapon(Category::Infantry));
	CHECK(!Fires_Superweapon(Category::Unit));
	CHECK(!Fires_Superweapon(Category::Special));

	// Exhaustive 2^4 truth table.
	for (int mask = 0; mask < (1 << 4); ++mask) {
		bool const completed = (mask & 1) != 0;
		bool const pending = (mask & 2) != 0;
		bool const builder = (mask & 4) != 0;
		bool const locked = (mask & 8) != 0;
		bool const expected = completed && !pending && builder && !locked;
		CHECK(Should_Start_Structure_Placement(completed, pending, builder, locked) == expected);
	}
}

}

int main(void)
{
	Test_Sidebar_Tab_Cmd();
	if (g_failures > 0) {
		std::fprintf(stderr, "SidebarTabCmdTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("SidebarTabCmdTest PASSED\n");
	return(0);
}
