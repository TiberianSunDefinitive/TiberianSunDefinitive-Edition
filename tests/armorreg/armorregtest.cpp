#include "armorreg.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <optional>

namespace {

int g_failures = 0;

void Check(bool ok, char const * expr, int line)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
		++g_failures;
	}
}

bool Near(double a, double b)
{
	return(std::fabs(a - b) < 1e-9);
}

#define CHECK(expr) Check((expr), #expr, __LINE__)

void Test_Parse_Modifier_Token(void)
{
	CHECK(Near(ArmorRegistry::Parse_Modifier_Token(nullptr, 0.75), 0.75));
	CHECK(Near(ArmorRegistry::Parse_Modifier_Token("", 0.75), 0.75));
	CHECK(Near(ArmorRegistry::Parse_Modifier_Token("   \t ", 0.75), 0.75));
	CHECK(Near(ArmorRegistry::Parse_Modifier_Token("%", 0.75), 0.75));
	CHECK(Near(ArmorRegistry::Parse_Modifier_Token("  % ", 0.75), 0.75));
	CHECK(Near(ArmorRegistry::Parse_Modifier_Token("abc", 0.75), 0.75));
	CHECK(Near(ArmorRegistry::Parse_Modifier_Token("12abc", 0.75), 0.75));
	CHECK(Near(ArmorRegistry::Parse_Modifier_Token("nan", 0.75), 0.75));
	CHECK(Near(ArmorRegistry::Parse_Modifier_Token("inf", 0.75), 0.75));
	CHECK(Near(ArmorRegistry::Parse_Modifier_Token("-inf", 0.75), 0.75));
	CHECK(Near(ArmorRegistry::Parse_Modifier_Token("50%", 1.0), 0.5));
	CHECK(Near(ArmorRegistry::Parse_Modifier_Token(" 125.5 % ", 1.0), 1.255));
	CHECK(Near(ArmorRegistry::Parse_Modifier_Token("0%", 1.0), 0.0));
	CHECK(Near(ArmorRegistry::Parse_Modifier_Token("-10%", 1.0), -0.1));
	CHECK(Near(ArmorRegistry::Parse_Modifier_Token("0.75", 1.0), 0.75));
	CHECK(Near(ArmorRegistry::Parse_Modifier_Token("  2.5 ", 1.0), 2.5));
}

void Test_Parse_Bool_Token(void)
{
	CHECK(ArmorRegistry::Parse_Bool_Token(nullptr, true));
	CHECK(!ArmorRegistry::Parse_Bool_Token(nullptr, false));
	CHECK(ArmorRegistry::Parse_Bool_Token("", true));
	CHECK(!ArmorRegistry::Parse_Bool_Token("maybe", false));
	CHECK(ArmorRegistry::Parse_Bool_Token("yes", false));
	CHECK(ArmorRegistry::Parse_Bool_Token(" YES ", false));
	CHECK(ArmorRegistry::Parse_Bool_Token("true", false));
	CHECK(ArmorRegistry::Parse_Bool_Token("True", false));
	CHECK(ArmorRegistry::Parse_Bool_Token("1", false));
	CHECK(ArmorRegistry::Parse_Bool_Token("on", false));
	CHECK(ArmorRegistry::Parse_Bool_Token("ON", false));
	CHECK(!ArmorRegistry::Parse_Bool_Token("no", true));
	CHECK(!ArmorRegistry::Parse_Bool_Token(" No ", true));
	CHECK(!ArmorRegistry::Parse_Bool_Token("false", true));
	CHECK(!ArmorRegistry::Parse_Bool_Token("FALSE", true));
	CHECK(!ArmorRegistry::Parse_Bool_Token("0", true));
	CHECK(!ArmorRegistry::Parse_Bool_Token("off", true));
	CHECK(!ArmorRegistry::Parse_Bool_Token("Off", true));
}

void Test_Registry_And_Fallback_Name(void)
{
	ArmorRegistry::Registry reg;
	CHECK(reg.Count() == ArmorRegistry::BUILTIN_COUNT);
	CHECK(!reg.Has_Custom());
	CHECK(std::strcmp(reg.Name_Of(0), "none") == 0);
	CHECK(std::strcmp(reg.Name_Of(1), "wood") == 0);
	CHECK(std::strcmp(reg.Name_Of(2), "light") == 0);
	CHECK(std::strcmp(reg.Name_Of(3), "heavy") == 0);
	CHECK(std::strcmp(reg.Name_Of(4), "concrete") == 0);
	CHECK(std::strcmp(reg.Name_Of(-1), "none") == 0);
	CHECK(std::strcmp(reg.Name_Of(99), "none") == 0);

	CHECK(reg.Find("HEAVY") == 3);
	CHECK(reg.Find("  Wood ") == 1);
	CHECK(reg.Find(nullptr) == -1);
	CHECK(reg.Find("") == -1);
	CHECK(reg.Find("   ") == -1);
	CHECK(reg.Find("reactive") == -1);

	CHECK(reg.Register("") == -1);
	CHECK(reg.Register("  ") == -1);
	CHECK(reg.Register("LIGHT") == 2);
	CHECK(reg.Count() == ArmorRegistry::BUILTIN_COUNT);

	int const reactive = reg.Register("Reactive");
	int const ceramic = reg.Register("  Ceramic ");
	CHECK(reactive == 5);
	CHECK(ceramic == 6);
	CHECK(reg.Has_Custom());
	CHECK(reg.Count() == 7);
	CHECK(reg.Register("reactive") == 5);
	CHECK(reg.Find("CERAMIC") == 6);
	CHECK(std::strcmp(reg.Name_Of(5), "Reactive") == 0);
	CHECK(std::strcmp(reg.Name_Of(6), "Ceramic") == 0);
	CHECK(std::strcmp(reg.Name_Of(7), "none") == 0);

	reg.Reset();
	CHECK(reg.Count() == ArmorRegistry::BUILTIN_COUNT);
	CHECK(!reg.Has_Custom());
	CHECK(reg.Find("Reactive") == -1);
}

void Test_Base_Armor_Cycles_And_Builtin_Fallback(void)
{
	ArmorRegistry::Registry reg;
	int const a = reg.Register("A");
	int const b = reg.Register("B");
	int const c = reg.Register("C");
	int const orphan = reg.Register("Orphan");

	CHECK(!reg.Set_Base_Armor(-1, 0));
	CHECK(!reg.Set_Base_Armor(a, -2));
	CHECK(!reg.Set_Base_Armor(a, 99));
	CHECK(!reg.Set_Base_Armor(99, 0));
	CHECK(!reg.Set_Base_Armor(a, a));

	CHECK(reg.Set_Base_Armor(a, 3)); // heavy
	CHECK(reg.Set_Base_Armor(b, a));
	CHECK(reg.Set_Base_Armor(c, b));
	CHECK(!reg.Set_Base_Armor(a, c)); // 3-cycle rejected
	CHECK(!reg.Set_Base_Armor(a, b)); // 2-cycle rejected
	CHECK(reg.Entries[static_cast<size_t>(a)].BaseArmor == 3);

	CHECK(reg.Resolve_Fallback_Builtin(0) == 0);
	CHECK(reg.Resolve_Fallback_Builtin(4) == 4);
	CHECK(reg.Resolve_Fallback_Builtin(a) == 3);
	CHECK(reg.Resolve_Fallback_Builtin(b) == 3);
	CHECK(reg.Resolve_Fallback_Builtin(c) == 3);
	CHECK(reg.Resolve_Fallback_Builtin(orphan) == 0);
	CHECK(reg.Resolve_Fallback_Builtin(-5) == 0);
	CHECK(reg.Resolve_Fallback_Builtin(50) == 0);

	CHECK(reg.Set_Base_Armor(c, -1));
	CHECK(reg.Resolve_Fallback_Builtin(c) == 0);

	// Guard against corrupted cycle in Entries directly.
	reg.Entries[static_cast<size_t>(a)].BaseArmor = b;
	reg.Entries[static_cast<size_t>(b)].BaseArmor = a;
	CHECK(reg.Resolve_Fallback_Builtin(a) == 0);
}

void Test_Warhead_Inheritance_And_Permissions(void)
{
	ArmorRegistry::Registry reg;
	int const composite = reg.Register("Composite");
	int const ablative = reg.Register("Ablative");
	int const shield = reg.Register("Shield");
	int const defaults_only = reg.Register("DefaultsOnly");

	CHECK(reg.Set_Base_Armor(composite, 3)); // heavy
	CHECK(reg.Set_Base_Armor(ablative, composite));
	CHECK(reg.Set_Base_Armor(shield, ablative));

	reg.Entries[static_cast<size_t>(defaults_only)].DefaultModifier = 0.42;
	reg.Entries[static_cast<size_t>(defaults_only)].DefaultForceFire = false;
	reg.Entries[static_cast<size_t>(defaults_only)].DefaultRetaliate = false;
	reg.Entries[static_cast<size_t>(defaults_only)].DefaultPassiveAcquire = true;

	reg.Entries[static_cast<size_t>(composite)].DefaultModifier = 0.6;
	reg.Entries[static_cast<size_t>(ablative)].DefaultModifier = 0.8;

	double const builtins[ArmorRegistry::BUILTIN_COUNT] = {1.0, 0.75, 0.5, 0.25, 0.1};
	ArmorRegistry::WarheadArmorData wh;
	wh.Reset_Builtins(builtins);
	CHECK(!wh.Has_NonDefault_Permissions());
	wh.Ensure_Size(reg.Count());
	CHECK(static_cast<int>(wh.Entries.size()) == reg.Count());

	// Heavy has explicit modifier and ForceFire=false; Composite overrides Retaliate=false;
	// Ablative overrides Modifier=0.0 (explicit zero must not inherit parent).
	wh.Entries[3].HasModifier = true;
	wh.Entries[3].Modifier = 0.25;
	wh.Entries[3].HasForceFire = true;
	wh.Entries[3].ForceFire = false;

	wh.Entries[static_cast<size_t>(composite)].HasRetaliate = true;
	wh.Entries[static_cast<size_t>(composite)].Retaliate = false;

	wh.Entries[static_cast<size_t>(ablative)].HasModifier = true;
	wh.Entries[static_cast<size_t>(ablative)].Modifier = 0.0;

	ArmorRegistry::Resolve_Inheritance(reg, wh);

	CHECK(wh.Has_NonDefault_Permissions());
	CHECK(Near(ArmorRegistry::Modifier_For(wh, builtins, 3), 0.25));
	CHECK(Near(ArmorRegistry::Modifier_For(wh, builtins, composite), 0.25));
	CHECK(Near(ArmorRegistry::Modifier_For(wh, builtins, ablative), 0.0));
	CHECK(Near(ArmorRegistry::Modifier_For(wh, builtins, shield), 0.0));
	CHECK(Near(ArmorRegistry::Modifier_For(wh, builtins, defaults_only), 0.42));
	CHECK(Near(ArmorRegistry::Modifier_For(wh, builtins, -1), 1.0));
	CHECK(Near(ArmorRegistry::Modifier_For(wh, builtins, 99), 1.0));

	CHECK(!ArmorRegistry::Allows_Force_Fire(wh, 3));
	CHECK(!ArmorRegistry::Allows_Force_Fire(wh, composite));
	CHECK(!ArmorRegistry::Allows_Force_Fire(wh, ablative));
	CHECK(!ArmorRegistry::Allows_Force_Fire(wh, shield));
	CHECK(!ArmorRegistry::Allows_Force_Fire(wh, defaults_only));
	CHECK(ArmorRegistry::Allows_Force_Fire(wh, 0));
	CHECK(ArmorRegistry::Allows_Force_Fire(wh, -1));
	CHECK(ArmorRegistry::Allows_Force_Fire(wh, 99));

	CHECK(ArmorRegistry::Allows_Retaliate(wh, 3));
	CHECK(!ArmorRegistry::Allows_Retaliate(wh, composite));
	CHECK(!ArmorRegistry::Allows_Retaliate(wh, ablative));
	CHECK(!ArmorRegistry::Allows_Retaliate(wh, shield));
	CHECK(!ArmorRegistry::Allows_Retaliate(wh, defaults_only));
	CHECK(ArmorRegistry::Allows_Retaliate(wh, 99));

	CHECK(ArmorRegistry::Allows_Passive_Acquire(wh, shield));
	CHECK(ArmorRegistry::Allows_Passive_Acquire(wh, defaults_only));
	CHECK(ArmorRegistry::Allows_Passive_Acquire(wh, -1));

	// Reset_Builtins clears custom entries and re-establishes built-ins.
	wh.Reset_Builtins(builtins);
	CHECK(static_cast<int>(wh.Entries.size()) == ArmorRegistry::BUILTIN_COUNT);
	CHECK(!wh.Has_NonDefault_Permissions());
	CHECK(Near(wh.Entries[1].Modifier, 0.75));
}

void Test_Effective_Organic_And_Jellyfish_Math(void)
{
	CHECK(ArmorRegistry::Effective_Organic(std::nullopt, 0.0));
	CHECK(!ArmorRegistry::Effective_Organic(std::nullopt, 0.01));
	CHECK(!ArmorRegistry::Effective_Organic(std::nullopt, 1.0));
	CHECK(ArmorRegistry::Effective_Organic(true, 1.0));
	CHECK(!ArmorRegistry::Effective_Organic(false, 0.0));

	// Verify custom armor modifier works cleanly with integer damage scaling (#305).
	ArmorRegistry::Registry reg;
	int const custom = reg.Register("JellyArmor");
	double const builtins[ArmorRegistry::BUILTIN_COUNT] = {1.0, 1.0, 1.0, 1.0, 1.0};
	ArmorRegistry::WarheadArmorData wh;
	wh.Reset_Builtins(builtins);
	wh.Ensure_Size(reg.Count());
	wh.Entries[static_cast<size_t>(custom)].HasModifier = true;
	wh.Entries[static_cast<size_t>(custom)].Modifier = 0.5;
	ArmorRegistry::Resolve_Inheritance(reg, wh);

	CHECK(static_cast<int>(15 * ArmorRegistry::Modifier_For(wh, builtins, custom)) == 7);
	wh.Entries[static_cast<size_t>(custom)].Modifier = 0.0;
	CHECK(static_cast<int>(15 * ArmorRegistry::Modifier_For(wh, builtins, custom)) == 0);
	wh.Entries[static_cast<size_t>(custom)].Modifier = 1.25;
	CHECK(static_cast<int>(12 * ArmorRegistry::Modifier_For(wh, builtins, custom)) == 15);
}

}

int main(void)
{
	Test_Parse_Modifier_Token();
	Test_Parse_Bool_Token();
	Test_Registry_And_Fallback_Name();
	Test_Base_Armor_Cycles_And_Builtin_Fallback();
	Test_Warhead_Inheritance_And_Permissions();
	Test_Effective_Organic_And_Jellyfish_Math();

	if (g_failures > 0) {
		std::fprintf(stderr, "ArmorRegTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("ArmorRegTest PASSED\n");
	return(0);
}
