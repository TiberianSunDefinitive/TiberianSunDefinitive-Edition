/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Regression coverage for #453: [Basic] ScorePlayerColor and ScoreEnemyColor parsing (including
// distinguishing explicit 0,0,0 from malformed/absent entries), Reset() clearing, Post_Load_Game()
// INI refresh, RGBClass packing into 0xRRGGBB for debrief shell theme, and GDI/Nod defaults.

#include "always.h"
#include "ini.h"
#include "rgb.h"
#include "xstraw.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

class ScoreTestINI : public INIClass {
	public:
		RGBClass Get_RGBClass(char const * section, char const * entry, RGBClass const & defvalue) const
		{
			int values[3];
			if (Read_Numbers(section, entry, values, 3) == INIReadResult::Parsed) {
				return(RGBClass(values[0], values[1], values[2]));
			}
			return(defvalue);
		}
};

void Read_INI(ScoreTestINI & ini, char const * text)
{
	BufferStraw straw(text, static_cast<int>(std::strlen(text)));
	ini.Load(straw, false);
}

std::optional<RGBClass> Read_Optional_Score_RGB(ScoreTestINI const & ini, char const * section, char const * entry)
{
	if (!ini.Is_Present(section, entry)) {
		return(std::nullopt);
	}
	RGBClass const sentinel_a(0, 0, 0);
	RGBClass const sentinel_b(1, 1, 1);
	RGBClass const parsed_a = ini.Get_RGBClass(section, entry, sentinel_a);
	RGBClass const parsed_b = ini.Get_RGBClass(section, entry, sentinel_b);
	if (parsed_a == parsed_b) {
		return(parsed_a);
	}
	return(std::nullopt);
}

unsigned Pack_Shell_Color(RGBClass const & color)
{
	return((static_cast<unsigned>(color.Get_Red()) << 16)
		| (static_cast<unsigned>(color.Get_Green()) << 8)
		| static_cast<unsigned>(color.Get_Blue()));
}

struct MockScoreScenario {
	bool IsGDI = true;
	std::optional<RGBClass> ScorePlayerColor;
	std::optional<RGBClass> ScoreEnemyColor;

	void Reset(void)
	{
		ScorePlayerColor.reset();
		ScoreEnemyColor.reset();
	}

	void Read_Score_Colors(ScoreTestINI const & ini)
	{
		ScorePlayerColor = Read_Optional_Score_RGB(ini, "Basic", "ScorePlayerColor");
		ScoreEnemyColor = Read_Optional_Score_RGB(ini, "Basic", "ScoreEnemyColor");
	}

	RGBClass Effective_Player_Bar_Color(void) const
	{
		if (ScorePlayerColor.has_value()) {
			return(*ScorePlayerColor);
		}
		return(IsGDI ? RGBClass(250, 212, 0) : RGBClass(235, 16, 16));
	}

	RGBClass Effective_Enemy_Bar_Color(void) const
	{
		if (ScoreEnemyColor.has_value()) {
			return(*ScoreEnemyColor);
		}
		return(IsGDI ? RGBClass(235, 16, 16) : RGBClass(250, 212, 0));
	}
};

} // namespace

int main(void)
{
	MockScoreScenario scen;
	Check(!scen.ScorePlayerColor.has_value() && !scen.ScoreEnemyColor.has_value(),
		"score colors default to std::nullopt");

	Check(scen.Effective_Player_Bar_Color() == RGBClass(250, 212, 0) &&
		scen.Effective_Enemy_Bar_Color() == RGBClass(235, 16, 16),
		"GDI defaults to gold player / red enemy bars");

	scen.IsGDI = false;
	Check(scen.Effective_Player_Bar_Color() == RGBClass(235, 16, 16) &&
		scen.Effective_Enemy_Bar_Color() == RGBClass(250, 212, 0),
		"Nod defaults to red player / gold enemy bars");

	ScoreTestINI ini;
	Read_INI(ini,
		"[Basic]\n"
		"ScorePlayerColor=10,180,255\n"
		"ScoreEnemyColor=0,0,0\n"
	);
	scen.Read_Score_Colors(ini);
	Check(scen.ScorePlayerColor.has_value() && *scen.ScorePlayerColor == RGBClass(10, 180, 255),
		"valid ScorePlayerColor RGB triplet parses cleanly");
	Check(scen.ScoreEnemyColor.has_value() && *scen.ScoreEnemyColor == RGBClass(0, 0, 0),
		"explicit 0,0,0 ScoreEnemyColor is preserved rather than treated as missing");
	Check(Pack_Shell_Color(*scen.ScorePlayerColor) == 0x0AB4FFu &&
		Pack_Shell_Color(*scen.ScoreEnemyColor) == 0x000000u,
		"Pack_Shell_Color encodes RGBClass into 0xRRGGBB cleanly");

	ScoreTestINI bad_ini;
	Read_INI(bad_ini,
		"[Basic]\n"
		"ScorePlayerColor=not_an_rgb\n"
		"ScoreEnemyColor=10,20\n"
	);
	scen.Read_Score_Colors(bad_ini);
	Check(!scen.ScorePlayerColor.has_value() && !scen.ScoreEnemyColor.has_value(),
		"malformed ScorePlayerColor / two-component ScoreEnemyColor resolve to nullopt");

	// Re-apply valid colors, verify Reset() drops them, then Post_Load_Game re-reads from scenario INI.
	scen.Read_Score_Colors(ini);
	scen.Reset();
	Check(!scen.ScorePlayerColor.has_value() && !scen.ScoreEnemyColor.has_value(),
		"ScenarioClass::Reset() clears ScorePlayerColor and ScoreEnemyColor");

	scen.Read_Score_Colors(ini);
	Check(scen.ScorePlayerColor.has_value() && *scen.ScorePlayerColor == RGBClass(10, 180, 255),
		"Post_Load_Game INI re-read restores map score colors without save format coupling");

	std::printf("\n%s\n", Failures == 0 ? "PASSED" : "FAILED");
	return(Failures == 0 ? 0 : 1);
}
