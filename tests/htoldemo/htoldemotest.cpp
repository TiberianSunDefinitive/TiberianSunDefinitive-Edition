#include "devoptions.h"

#include <cstdio>
#include <type_traits>

int main(void)
{
	static_assert(std::is_trivially_copyable_v<DevOptionsType>);

	DevOptionsType defaults;
	if (defaults.Enabled || defaults.HtolDemo) {
		std::printf("FAIL: HtolDemo must default to false\n");
		return(1);
	}

	// Truth table for Dev_Htol_Rule_Active(is_definitive, is_skirmish, dev_enabled, dev_htol_demo, bench_htol_test)
	struct Case {
		bool Definitive;
		bool Skirmish;
		bool DevEnabled;
		bool HtolDemo;
		bool BenchHtol;
		bool Expected;
		char const * Name;
	};
	Case const cases[] = {
		{true,  true,  false, false, false, false, "skirmish definitive all off"},
		{true,  true,  false, true,  false, false, "HtolDemo ignored when Developer=no"},
		{true,  true,  true,  false, false, false, "Developer=yes alone does not enable HTOL"},
		{true,  true,  true,  true,  false, true,  "Developer=yes + HtolDemo enables skirmish HTOL"},
		{true,  true,  false, false, true,  true,  "Benchmark HtolTest works without Developer=yes"},
		{true,  false, true,  true,  false, false, "Multiplayer/Campaign never load HtolDemo"},
		{true,  false, false, false, true,  false, "Multiplayer/Campaign never load BenchHtol"},
		{false, true,  true,  true,  false, false, "Classic ruleset never loads HtolDemo"},
		{false, true,  false, false, true,  false, "Classic ruleset never loads BenchHtol"},
	};

	for (Case const & c : cases) {
		bool const got = Dev_Htol_Rule_Active(c.Definitive, c.Skirmish, c.DevEnabled, c.HtolDemo, c.BenchHtol);
		if (got != c.Expected) {
			std::printf("FAIL: %s (got=%d expected=%d)\n", c.Name, got ? 1 : 0, c.Expected ? 1 : 0);
			return(1);
		}
	}

	return(0);
}
