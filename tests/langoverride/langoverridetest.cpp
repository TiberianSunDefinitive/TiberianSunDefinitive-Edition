#include "langoverride.h"

#include <cstdio>
#include <cstring>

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

bool Str_Eq(char const * actual, char const * expected)
{
	return(actual != nullptr && std::strcmp(actual, expected) == 0);
}

void Test_Parse_And_Lookup(void)
{
	LangOverride::StringTable tbl;
	CHECK(tbl.Empty());
	CHECK(tbl.Lookup_Id(1) == nullptr);
	CHECK(tbl.Lookup_Ini("MISSION", "GDI1A") == nullptr);
	CHECK(tbl.Lookup_Ini(nullptr, "K") == nullptr);
	CHECK(tbl.Lookup_Ini("S", "") == nullptr);

	// UTF-8 BOM + CRLF + comments + UTF-8 Czech accents + @@ newline decode.
	char const * sample =
		"\xEF\xBB\xBF"
		"; comment line\r\n"
		"# another comment\r\n"
		"\r\n"
		"[GLOBAL]\r\n"
		"123=Prvn\xC3\xAD \xC5\x99\xC3\xA1" "dek@@Druh\xC3\xBD \xC5\x99\xC3\xA1" "dek\r\n"
		"0=IgnoredZero\r\n"
		"-5=IgnoredNeg\r\n"
		"12abc=NotNumericId\r\n"
		"TXT_READY=P\xC5\x99ipraveno\r\n"
		"\r\n"
		"[Strings]\r\n"
		"456=Loaded from Strings\n"
		"\r\n"
		"[MISSION.GDI1A]\r\n"
		"1=Objective One@@Line Two\r\n"
		"[BATTLE]\r\n"
		"GDI1.Description=Evolutionary Response\r\n";

	tbl.Parse_Ini_Text(sample);
	CHECK(!tbl.Empty());
	CHECK(tbl.Id_Count() == 2);
	CHECK(Str_Eq(tbl.Lookup_Id(123), "Prvn\xC3\xAD \xC5\x99\xC3\xA1" "dek\nDruh\xC3\xBD \xC5\x99\xC3\xA1" "dek"));
	CHECK(Str_Eq(tbl.Lookup_Id(456), "Loaded from Strings"));
	CHECK(tbl.Lookup_Id(0) == nullptr);
	CHECK(tbl.Lookup_Id(-5) == nullptr);
	CHECK(tbl.Lookup_Id(12) == nullptr);
	CHECK(tbl.Lookup_Id(999) == nullptr);

	// Case-insensitive section and key lookup.
	CHECK(Str_Eq(tbl.Lookup_Ini("global", "txt_ready"), "P\xC5\x99ipraveno"));
	CHECK(Str_Eq(tbl.Lookup_Ini("mission.gdi1a", "1"), "Objective One\nLine Two"));
	CHECK(Str_Eq(tbl.Lookup_Ini("battle", "gdi1.description"), "Evolutionary Response"));
	CHECK(Str_Eq(tbl.Lookup_Ini("GLOBAL", "12ABC"), "NotNumericId"));
	CHECK(tbl.Lookup_Ini("BATTLE", "MISSING") == nullptr);

	tbl.Clear();
	CHECK(tbl.Empty() && tbl.Id_Count() == 0 && tbl.Ini_Count() == 0);
	CHECK(tbl.Lookup_Id(123) == nullptr);
}

}

int main(void)
{
	Test_Parse_And_Lookup();
	if (g_failures > 0) {
		std::fprintf(stderr, "LangOverrideTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("LangOverrideTest PASSED\n");
	return(0);
}
