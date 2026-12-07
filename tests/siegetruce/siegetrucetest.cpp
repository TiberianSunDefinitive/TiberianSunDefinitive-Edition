/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Siege / opening truce HUD status math and HUD wiring contracts.

#include "trucestatuslogic.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int Failures = 0;

void Check(bool ok, char const * desc)
{
	std::printf("%-72s %s\n", desc, ok ? "ok" : "FAILED");
	if (!ok) {
		Failures++;
	}
}


std::string Read_Source(char const * rel_path)
{
	std::filesystem::path p = std::filesystem::path(OPENTS_SOURCE_DIR) / rel_path;
	std::ifstream in(p, std::ios::binary);
	if (!in) {
		return(std::string());
	}
	std::ostringstream ss;
	ss << in.rdbuf();
	return(ss.str());
}


void Test_Truce_Status_Math(void)
{
	using TruceStatusLogic::Evaluate;

	int seconds_left = -1;
	int total_seconds = -1;
	bool active = true;
	int over_seconds = -1;

	Check(!Evaluate(5, true, 1000LL, seconds_left, total_seconds, active, over_seconds),
		"campaign (GAME_NORMAL) returns false");
	Check(seconds_left == 0 && total_seconds == 0 && !active && over_seconds == 0,
		"inactive call resets status fields");

	Check(!Evaluate(0, false, 1000LL, seconds_left, total_seconds, active, over_seconds),
		"zero TruceMinutes returns false");

	// Active 5-minute truce: 300,000 ms total.
	Check(Evaluate(5, false, 0LL, seconds_left, total_seconds, active, over_seconds)
		&& active && seconds_left == 300 && total_seconds == 300 && over_seconds == 0,
		"at match start 5m truce reports 300s active");

	Check(Evaluate(5, false, 1LL, seconds_left, total_seconds, active, over_seconds)
		&& active && seconds_left == 300 && total_seconds == 300 && over_seconds == 0,
		"1 ms elapsed rounds up SecondsLeft to 300s");

	Check(Evaluate(5, false, 240000LL, seconds_left, total_seconds, active, over_seconds)
		&& active && seconds_left == 60 && total_seconds == 300 && over_seconds == 0,
		"at 60s remaining reports 60s active");

	Check(Evaluate(5, false, 299001LL, seconds_left, total_seconds, active, over_seconds)
		&& active && seconds_left == 1 && total_seconds == 300 && over_seconds == 0,
		"with 999 ms remaining rounds up SecondsLeft to 1s");

	// Expiry boundary and post-truce OverSeconds.
	Check(Evaluate(5, false, 300000LL, seconds_left, total_seconds, active, over_seconds)
		&& !active && seconds_left == 0 && total_seconds == 300 && over_seconds == 0,
		"at exact truce end reports Active=false, SecondsLeft=0, OverSeconds=0");

	Check(Evaluate(5, false, 302999LL, seconds_left, total_seconds, active, over_seconds)
		&& !active && seconds_left == 0 && over_seconds == 2,
		"2999 ms past truce end reports OverSeconds=2");

	Check(Evaluate(5, false, 307999LL, seconds_left, total_seconds, active, over_seconds)
		&& !active && seconds_left == 0 && over_seconds == 7,
		"7999 ms past truce end reports OverSeconds=7");

	Check(Evaluate(5, false, 308000LL, seconds_left, total_seconds, active, over_seconds)
		&& !active && seconds_left == 0 && over_seconds == 8,
		"8000 ms past truce end reports OverSeconds=8");
}


void Test_Source_Contracts(void)
{
	std::string const gm_h = Read_Source("code/gamemode.h");
	std::string const gm_cpp = Read_Source("code/gamemode.cpp");
	std::string const hud_cpp = Read_Source("code/hud.cpp");

	Check(gm_h.find("struct TruceStatusType") != std::string::npos
		&& gm_h.find("bool Truce_Status(TruceStatusType & status);") != std::string::npos,
		"gamemode.h declares TruceStatusType and Truce_Status");
	Check(gm_cpp.find("bool GameModes::Truce_Status(TruceStatusType & status)") != std::string::npos,
		"gamemode.cpp implements GameModes::Truce_Status");

	Check(hud_cpp.find("_TruceKey") != std::string::npos && hud_cpp.find("_TruceImage") != std::string::npos,
		"hud.cpp adds _TruceKey and _TruceImage");
	Check(hud_cpp.find("bool Update_Truce(void)") != std::string::npos
		&& hud_cpp.find("\"SIEGE\"") != std::string::npos
		&& hud_cpp.find("\"TRUCE\"") != std::string::npos
		&& hud_cpp.find("\"CEASEFIRE\"") != std::string::npos
		&& hud_cpp.find("\"WEAPONS FREE\"") != std::string::npos,
		"hud.cpp implements Update_Truce strip labels and banners");

	std::size_t const drop_call = hud_cpp.find("if (Update_Drop())");
	std::size_t const truce_call = hud_cpp.find("if (!GameModes::Is_Hill_Active() && Update_Truce())");
	Check(drop_call != std::string::npos && truce_call != std::string::npos && truce_call > drop_call,
		"Update_Hill invokes Update_Truce after Update_Drop when hill is inactive");
}

}	// namespace


int main(void)
{
	Test_Truce_Status_Math();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
