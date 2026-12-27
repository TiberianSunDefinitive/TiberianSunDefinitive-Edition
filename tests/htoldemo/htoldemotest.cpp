#include "devoptions.h"

#include <cstdio>
#include <type_traits>

int main(void)
{
	static_assert(std::is_trivially_copyable_v<DevOptionsType>);

	DevOptionsType defaults;
	if (defaults.Enabled || defaults.HtolDemo) {
		std::printf("FAIL: Enabled and HtolDemo must default to false\n");
		return(1);
	}
	if (!defaults.FlightDynamics || !defaults.VehicleDynamics) {
		std::printf("FAIL: FlightDynamics and VehicleDynamics must default to true\n");
		return(1);
	}

	// Truth table for Dev_Htol_Rule_Active(is_definitive, is_skirmish, dev_enabled, dev_htol_demo, bench_htol_test)
	struct HtolCase {
		bool Definitive;
		bool Skirmish;
		bool DevEnabled;
		bool HtolDemo;
		bool BenchHtol;
		bool Expected;
		char const * Name;
	};
	HtolCase const htol_cases[] = {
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

	for (HtolCase const & c : htol_cases) {
		bool const got = Dev_Htol_Rule_Active(c.Definitive, c.Skirmish, c.DevEnabled, c.HtolDemo, c.BenchHtol);
		if (got != c.Expected) {
			std::printf("FAIL: %s (got=%d expected=%d)\n", c.Name, got ? 1 : 0, c.Expected ? 1 : 0);
			return(1);
		}
	}

	// Truth table for default-on Flight and Vehicle Dynamics simulation predicates.
	struct DynCase {
		bool Definitive;
		bool Skirmish;
		bool Multiplayer;
		bool DevEnabled;
		bool DevToggle;
		bool BenchTest;
		bool Expected;
		char const * Name;
	};
	DynCase const dyn_cases[] = {
		{true,  true,  false, false, true,  false, true,  "Definitive skirmish default on without Developer mode"},
		{true,  true,  false, false, false, false, true,  "Definitive skirmish ignores disabled toggle when Developer=no"},
		{true,  true,  false, true,  true,  false, true,  "Definitive skirmish Developer=yes + toggle on"},
		{true,  true,  false, true,  false, false, false, "Definitive skirmish Developer=yes + toggle off disables"},
		{true,  true,  false, true,  false, true,  true,  "Benchmark forces dynamics on even if dev toggle off"},
		{true,  false, true,  false, true,  false, true,  "Definitive multiplayer always on by default"},
		{true,  false, true,  true,  false, false, true,  "Definitive multiplayer ignores local Developer toggle off for sync"},
		{true,  false, false, true,  true,  false, false, "Campaign stays off even with Developer=yes + toggle on"},
		{true,  false, false, false, true,  true,  false, "Campaign stays off even with bench flag"},
		{false, true,  false, false, true,  false, false, "Classic skirmish stays off"},
		{false, false, true,  false, true,  false, false, "Classic multiplayer stays off"},
		{false, true,  false, true,  true,  true,  false, "Classic stays off even with bench flag"},
	};

	for (DynCase const & c : dyn_cases) {
		bool const fgot = Dev_Flight_Dynamics_Sim_Active(c.Definitive, c.Skirmish, c.Multiplayer, c.DevEnabled, c.DevToggle, c.BenchTest);
		if (fgot != c.Expected) {
			std::printf("FAIL: FlightDynamics %s (got=%d expected=%d)\n", c.Name, fgot ? 1 : 0, c.Expected ? 1 : 0);
			return(1);
		}
		bool const vgot = Dev_Vehicle_Dynamics_Sim_Active(c.Definitive, c.Skirmish, c.Multiplayer, c.DevEnabled, c.DevToggle, c.BenchTest);
		if (vgot != c.Expected) {
			std::printf("FAIL: VehicleDynamics %s (got=%d expected=%d)\n", c.Name, vgot ? 1 : 0, c.Expected ? 1 : 0);
			return(1);
		}
	}

	return(0);
}
