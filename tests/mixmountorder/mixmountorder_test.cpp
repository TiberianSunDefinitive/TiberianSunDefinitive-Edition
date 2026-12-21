#include "mixmountorder.h"

#include <cstdio>
#include <string>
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

}

int main()
{
	using namespace MixMountOrder;

	// Missing archives yield empty list
	{
		auto specs = Expand_Archive_Order([](char const *, bool) { return false; });
		Expect(specs.empty(), "missing archives produce empty list");
	}

	// Exact descending number and family order: EXPAND (loose), ECACHE (cached), ELOCAL (uncached)
	{
		auto specs = Expand_Archive_Order([](char const * name, bool loose_only) {
			std::string s(name);
			if (s == "EXPAND01.MIX" || s == "EXPAND99.MIX") return loose_only;
			if (s == "ECACHE02.MIX" || s == "ECACHE50.MIX") return !loose_only;
			if (s == "ELOCAL00.MIX" || s == "ELOCAL05.MIX") return !loose_only;
			return false;
		});
		Expect(specs.size() == 6, "six matching archives returned");
		if (specs.size() == 6) {
			Expect(specs[0].Name == "EXPAND99.MIX" && specs[0].LooseOnly && !specs[0].Cache, "EXPAND99 first, loose, uncached");
			Expect(specs[1].Name == "EXPAND01.MIX" && specs[1].LooseOnly && !specs[1].Cache, "EXPAND01 second");
			Expect(specs[2].Name == "ECACHE50.MIX" && !specs[2].LooseOnly && specs[2].Cache, "ECACHE50 third, cached");
			Expect(specs[3].Name == "ECACHE02.MIX" && !specs[3].LooseOnly && specs[3].Cache, "ECACHE02 fourth, cached");
			Expect(specs[4].Name == "ELOCAL05.MIX" && !specs[4].LooseOnly && !specs[4].Cache, "ELOCAL05 fifth, uncached");
			Expect(specs[5].Name == "ELOCAL00.MIX" && !specs[5].LooseOnly && !specs[5].Cache, "ELOCAL00 sixth, uncached");
		}
	}

	// Optional secondary archive order
	{
		auto sec = Optional_Secondary_Archives();
		Expect(sec.size() == 2 && sec[0] == "GENERIC.MIX" && sec[1] == "ISOGEN.MIX", "GENERIC then ISOGEN order");
	}

	// Case-insensitive duplicate rejection
	{
		std::vector<std::string> mounted = { "EXPAND01.MIX", "Generic.mix" };
		Expect(Already_Mounted(mounted, "expand01.mix"), "duplicate EXPAND01 detected case-insensitively");
		Expect(Already_Mounted(mounted, "GENERIC.MIX"), "duplicate GENERIC detected case-insensitively");
		Expect(!Already_Mounted(mounted, "ISOGEN.MIX"), "unmounted ISOGEN accepted");
		Expect(!Already_Mounted(mounted, nullptr), "null safely rejected");
		Expect(!Already_Mounted(mounted, ""), "empty safely rejected");
	}

	// Two-phase Expand_Family_Order: mounting EXPAND01 first makes nested ECACHE01 visible.
	{
		bool expand01_mounted = false;
		auto avail = [&](char const * name, bool loose_only) {
			std::string s(name);
			if (s == "EXPAND01.MIX") return loose_only;
			if (s == "ECACHE01.MIX") return !loose_only && expand01_mounted;
			return false;
		};
		auto base_specs = Expand_Family_Order("EXPAND%02d.MIX", true, false, avail);
		Expect(base_specs.size() == 1 && base_specs[0].Name == "EXPAND01.MIX", "phase 1 finds loose EXPAND01");
		expand01_mounted = !base_specs.empty();
		auto nested_specs = Expand_Family_Order("ECACHE%02d.MIX", false, true, avail);
		Expect(nested_specs.size() == 1 && nested_specs[0].Name == "ECACHE01.MIX" && nested_specs[0].Cache, "phase 2 finds nested ECACHE01 after EXPAND01 mounts");
	}

	return failures == 0 ? 0 : 1;
}
