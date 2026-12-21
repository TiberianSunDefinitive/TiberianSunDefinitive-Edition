#include "sidebarside.h"

#include <cstdio>
#include <cstring>

namespace {

int Failures = 0;

void Check(bool ok, char const * msg)
{
	std::printf("%-72s %s\n", msg, ok ? "ok" : "FAILED");
	if (!ok) {
		Failures++;
	}
}

int Fake_Lookup(char const * name)
{
	if (_stricmp(name, "GDI") == 0) return(0);
	if (_stricmp(name, "Nod") == 0) return(1);
	if (_stricmp(name, "Cabal") == 0) return(2);
	return(-1);
}

}

int main()
{
	Check(SidebarSideLogic::Parse_Token("GDI", 3, Fake_Lookup) == 0, "named GDI resolves to 0");
	Check(SidebarSideLogic::Parse_Token("  nod  ", 3, Fake_Lookup) == 1, "trimmed lowercase nod resolves to 1");
	Check(SidebarSideLogic::Parse_Token("CaBaL", 3, Fake_Lookup) == 2, "custom side resolves case-insensitively");
	Check(SidebarSideLogic::Parse_Token("0", 3, Fake_Lookup) == 0, "numeric index 0 resolves");
	Check(SidebarSideLogic::Parse_Token("+2", 3, Fake_Lookup) == 2, "positive-signed index resolves");
	Check(SidebarSideLogic::Parse_Token("3", 3, Fake_Lookup) == -1, "out-of-range index returns -1");
	Check(SidebarSideLogic::Parse_Token("-1", 3, Fake_Lookup) == -1, "negative index returns -1");
	Check(SidebarSideLogic::Parse_Token("none", 3, Fake_Lookup) == -1, "none returns -1");
	Check(SidebarSideLogic::Parse_Token("<none>", 3, Fake_Lookup) == -1, "<none> returns -1");
	Check(SidebarSideLogic::Parse_Token("", 3, Fake_Lookup) == -1, "empty returns -1");
	Check(SidebarSideLogic::Parse_Token(nullptr, 3, Fake_Lookup) == -1, "null returns -1");
	Check(SidebarSideLogic::Parse_Token("UnknownSide", 3, Fake_Lookup) == -1, "unknown side never invents an index");
	Check(SidebarSideLogic::Parse_Token("1abc", 3, Fake_Lookup) == -1, "garbage suffix rejected");
	Check(SidebarSideLogic::Parse_Token("999999999999999", 3, Fake_Lookup) == -1, "overflowing integer rejected");
	Check(SidebarSideLogic::Parse_Token("GDI", 0, Fake_Lookup) == -1, "zero side count returns -1");

	Check(SidebarSideLogic::Resolve_Effective_Side(1, 0, 3) == 1, "valid override wins over country side");
	Check(SidebarSideLogic::Resolve_Effective_Side(-1, 1, 3) == 1, "unset override falls back to country side");
	Check(SidebarSideLogic::Resolve_Effective_Side(5, 1, 3) == 1, "out-of-range override falls back to country side");
	Check(SidebarSideLogic::Resolve_Effective_Side(-1, -1, 3) == 0, "invalid country side falls back to 0");

	Check(SidebarSideLogic::Fallback_On_Stage_Failure(2, 0, 3) == 0, "override stage failure falls back to country side");
	Check(SidebarSideLogic::Fallback_On_Stage_Failure(0, 0, 3) == -1, "country side stage failure stops fallback");
	Check(SidebarSideLogic::Fallback_On_Stage_Failure(1, 5, 3) == -1, "invalid country side stops fallback");

	std::printf("\n%s (%d failures)\n", Failures == 0 ? "PASSED" : "FAILED", Failures);
	return(Failures == 0 ? 0 : 1);
}
