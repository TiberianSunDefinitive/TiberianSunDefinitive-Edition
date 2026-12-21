#include "campaignloadside.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace {

int failures = 0;

void Expect(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++failures;
	}
}

int Lookup_House(char const * name)
{
	if (name == nullptr) return -1;
	if (_stricmp(name, "GDI") == 0) return 0;
	if (_stricmp(name, "Nod") == 0) return 1;
	if (_stricmp(name, "Special") == 0) return 2;
	return -1;
}

std::string Lookup_House_Name(int idx)
{
	if (idx == 0) return "GDI";
	if (idx == 1) return "Nod";
	if (idx == 2) return "Special";
	return {};
}

int Lookup_Side(char const * name)
{
	if (name == nullptr) return -1;
	if (_stricmp(name, "GDI") == 0) return 0;
	if (_stricmp(name, "Nod") == 0) return 1;
	if (_stricmp(name, "Mutant") == 0) return 3;
	return -1;
}

}

int main()
{
	using CampaignLoadSide::Resolve;

	// Explicit campaign Side= overrides both CDNumber and map player
	{
		auto r = Resolve("Nod", "GDI", 0, "GDI1A.MAP", Lookup_House, Lookup_House_Name, Lookup_Side);
		Expect(r.HouseIndex == 1 && r.HouseName == "Nod", "explicit Side=Nod overrides CDNumber and map player");
	}
	{
		auto r = Resolve("  gdi \t", "Nod", 1, "NOD1A.MAP", Lookup_House, Lookup_House_Name, Lookup_Side);
		Expect(r.HouseIndex == 0 && r.HouseName == "GDI", "trimmed explicit Side=gdi resolves canonical GDI");
	}

	// Custom side resolved via side registry
	{
		auto r = Resolve("Mutant", "", 0, "GDI1A.MAP", Lookup_House, Lookup_House_Name, Lookup_Side);
		Expect(r.HouseIndex == 3 && r.HouseName == "Mutant", "custom side matched via side lookup");
	}

	// Unknown custom side name preserved safely with index 0 fallback
	{
		auto r = Resolve("Scrin", "", 1, "NOD1A.MAP", Lookup_House, Lookup_House_Name, Lookup_Side);
		Expect(r.HouseIndex == 0 && r.HouseName == "Scrin", "unknown custom side falls back to index 0 with name");
	}

	// Numeric explicit Side=
	{
		auto r = Resolve("1", "", 0, "GDI1A.MAP", Lookup_House, Lookup_House_Name, Lookup_Side);
		Expect(r.HouseIndex == 1 && r.HouseName == "Nod", "numeric Side=1 resolves Nod");
	}

	// Omitted Side= preserves map_player precedence over CDNumber
	{
		auto r = Resolve("", "Nod", 0, "GDI1A.MAP", Lookup_House, Lookup_House_Name, Lookup_Side);
		Expect(r.HouseIndex == 1 && r.HouseName == "Nod", "omitted Side= preserves map_player precedence");
	}

	// Omitted Side= and empty map_player preserves CDNumber=0/1/>1/negative behavior
	{
		auto r0 = Resolve("", "", 0, "SCEN.MAP", Lookup_House, Lookup_House_Name, Lookup_Side);
		auto r1 = Resolve("", "", 1, "SCEN.MAP", Lookup_House, Lookup_House_Name, Lookup_Side);
		auto r2g = Resolve("", "", 2, "FS_GDI1.MAP", Lookup_House, Lookup_House_Name, Lookup_Side);
		auto r2n = Resolve("", "", 2, "FS_NOD1.MAP", Lookup_House, Lookup_House_Name, Lookup_Side);
		auto rn = Resolve("", "", -1, "SCEN.MAP", Lookup_House, Lookup_House_Name, Lookup_Side);
		Expect(r0.HouseIndex == 0 && r0.HouseName == "GDI", "CDNumber 0 -> GDI");
		Expect(r1.HouseIndex == 1 && r1.HouseName == "Nod", "CDNumber 1 -> Nod");
		Expect(r2g.HouseIndex == 0 && r2g.HouseName == "GDI", "CDNumber 2 with GDI in name -> GDI");
		Expect(r2n.HouseIndex == 1 && r2n.HouseName == "Nod", "CDNumber 2 without GDI in name -> Nod");
		Expect(rn.HouseIndex == 0 && rn.HouseName == "GDI", "negative CDNumber -> safe GDI fallback");
	}

	return failures == 0 ? 0 : 1;
}
