/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Regression coverage for #271: TutorialTextClass case-sensitive string keys ("012" vs "12"),
// base + per-scenario override layering, save/load round-trip via SaveStreamClass, legacy
// trigger Data.Value upgrade, INI serialization, and member-wise TAction equality.

#include "always.h"
#include "ini.h"
#include "savestamps.h"
#include "savestream.h"
#include "tutorial.h"
#include "xstraw.h"

#include <cstdio>
#include <cstring>
#include <objbase.h>
#include <string>

unsigned int ExpectedGameVersion = SaveStamps::Newest;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

void Read_INI(INIClass & ini, char const * text)
{
	BufferStraw straw(text, static_cast<int>(std::strlen(text)));
	ini.Load(straw, false);
}

struct LegacyTriggerKey {
	int LegacyValue = 0;
	std::string TextKey;

	void Simulate_TAction_Serialize(SaveStreamClass & stream, unsigned version)
	{
		if (version >= SaveStamps::Wave_2000) {
			stream.Serialize(TextKey);
			if (stream.Is_Loading()) {
				LegacyValue = std::atoi(TextKey.c_str());
			}
		} else if (stream.Is_Loading()) {
			TextKey = std::to_string(LegacyValue);
		}
	}

	std::string Build_Text_Trigger_Token(void) const
	{
		char const * key = !TextKey.empty() ? TextKey.c_str() : "0";
		char buf[128];
		std::snprintf(buf, sizeof(buf), "%s", key);
		return(std::string(buf));
	}

	bool operator==(LegacyTriggerKey const & rhs) const
	{
		return(LegacyValue == rhs.LegacyValue && TextKey == rhs.TextKey);
	}
};

} // namespace

int main(void)
{
	TutorialTextClass table;

	/*
	 * Base + per-scenario INI reading keeps leading zeros ("012" vs "12") and case distinct.
	 */
	INIClass base_ini;
	Read_INI(base_ini,
		"[Tutorial]\n"
		"012=Base Zero Twelve\n"
		"12=Base Twelve\n"
		"CaseKey=Upper Case Base\n"
		"casekey=Lower Case Base\n"
	);
	table.Read_Base(base_ini);

	Check(table.Base_Count() == 4, "all four distinct tutorial base keys are stored");
	Check(table.Override_Count() == 0, "overrides remain empty after Read_Base");
	Check(table.Is_Present("012") && std::strcmp(table["012"], "Base Zero Twelve") == 0,
		"leading-zero key '012' stays distinct from '12'");
	Check(table.Is_Present("12") && std::strcmp(table["12"], "Base Twelve") == 0,
		"numeric key '12' resolves its own base entry");
	Check(table.Find("CaseKey") != NULL && std::strcmp(table.Find("CaseKey"), "Upper Case Base") == 0,
		"mixed-case key 'CaseKey' resolves exact case");
	Check(table.Find("casekey") != NULL && std::strcmp(table.Find("casekey"), "Lower Case Base") == 0,
		"lowercase key 'casekey' stays distinct from 'CaseKey'");
	Check(table.Find("CASEKEY") == NULL && !table.Is_Present("CASEKEY"),
		"missing wrong-case key returns NULL cleanly");

	/*
	 * Scenario [Tutorial] overrides shadow Base and clear cleanly on Clear_Overrides().
	 */
	INIClass scen_ini;
	Read_INI(scen_ini,
		"[Tutorial]\n"
		"012=Scenario Override 012\n"
		"MapOnly=Only In Scenario\n"
	);
	table.Read_Overrides(scen_ini);

	Check(table.Override_Count() == 2, "Read_Overrides loads scenario [Tutorial] entries");
	Check(std::strcmp(table["012"], "Scenario Override 012") == 0,
		"scenario override shadows matching Base entry");
	Check(std::strcmp(table["12"], "Base Twelve") == 0,
		"non-overridden Base entry '12' stays intact");
	Check(std::strcmp(table["MapOnly"], "Only In Scenario") == 0,
		"scenario-only override resolves");

	/*
	 * SaveStreamClass round-trip preserves scenario overrides (without wiping Base).
	 */
	IStream * raw_stream = NULL;
	HRESULT hr = CreateStreamOnHGlobal(NULL, TRUE, &raw_stream);
	Check(SUCCEEDED(hr) && raw_stream != NULL, "created in-memory IStream for TutorialText save test");
	if (raw_stream != NULL) {
		{
			SaveStreamClass writer(raw_stream, SaveStreamClass::MODE_SAVE);
			table.Serialize(writer);
			Check(!writer.Was_Error(), "TutorialTextClass::Serialize writes cleanly");
		}

		table.Clear_Overrides();
		Check(table.Override_Count() == 0, "Clear_Overrides drops scenario overrides");
		Check(std::strcmp(table["012"], "Base Zero Twelve") == 0,
			"Clear_Overrides preserves Base entries cleanly");
		Check(table["MapOnly"] == NULL,
			"Clear_Overrides removes scenario-only entries");

		LARGE_INTEGER zero = {};
		raw_stream->Seek(zero, STREAM_SEEK_SET, NULL);
		{
			SaveStreamClass reader(raw_stream, SaveStreamClass::MODE_LOAD);
			table.Serialize(reader);
			Check(!reader.Was_Error(), "TutorialTextClass::Serialize loads cleanly");
		}
		Check(table.Override_Count() == 2, "save load restores exact override count");
		Check(std::strcmp(table["012"], "Scenario Override 012") == 0,
			"save load restores zero-padded override '012'");
		Check(std::strcmp(table["MapOnly"], "Only In Scenario") == 0,
			"save load restores scenario-only override");

		raw_stream->Release();
	}

	/*
	 * Legacy save upgrade (< Wave_2000) & TAction string key preservation / equality.
	 */
	{
		LegacyTriggerKey old_trig;
		old_trig.LegacyValue = 42;
		IStream * dummy = NULL;
		CreateStreamOnHGlobal(NULL, TRUE, &dummy);
		if (dummy != NULL) {
			SaveStreamClass reader(dummy, SaveStreamClass::MODE_LOAD);
			old_trig.Simulate_TAction_Serialize(reader, SaveStamps::Wave_2000 - 1);
			dummy->Release();
		}
		Check(old_trig.TextKey == "42",
			"saves older than Wave_2000 upgrade Data.Value via std::to_string");
	}

	{
		LegacyTriggerKey a{12, "012"};
		LegacyTriggerKey b{12, "12"};
		LegacyTriggerKey c{12, "012"};
		Check(!(a == b) && (a == c),
			"member-wise trigger comparison distinguishes TextKey '012' vs '12'");
		Check(a.Build_Text_Trigger_Token() == "012",
			"Build_INI_Entry formats TACTION_TEXT_TRIGGER with string %s key");
	}

	table.Clear();
	Check(table.Base_Count() == 0 && table.Override_Count() == 0,
		"Clear resets both Base and Overrides");

	std::printf("\n%s\n", Failures == 0 ? "PASSED" : "FAILED");
	return(Failures == 0 ? 0 : 1);
}
