/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "mainloop.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

std::string Read_Text(char const * rel_path)
{
	std::string full = std::string(SOURCE_ROOT) + "/" + rel_path;
	std::ifstream file(full, std::ios::binary);
	std::ostringstream ss;
	ss << file.rdbuf();
	return(ss.str());
}

}	// namespace

int main(void)
{
	// Focused game accepts input and renders regardless of type.
	Check(NetFocus_Accept_Input(true), "focused session accepts input");
	Check(NetFocus_Should_Render(true, false, true, false), "focused solo game renders");
	Check(NetFocus_Should_Render(true, true, true, false), "focused network game renders");

	// Unfocused sessions never accept input.
	Check(!NetFocus_Accept_Input(false), "unfocused session rejects input");

	// Solo/skirmish never renders unfocused.
	Check(!NetFocus_Should_Render(false, false, true, false), "unfocused solo/skirmish game stays paused/unrendered");

	// Unfocused network game renders only when visible and not minimized.
	Check(NetFocus_Should_Render(false, true, true, false), "unfocused visible non-minimized network game renders");
	Check(!NetFocus_Should_Render(false, true, true, true), "unfocused minimized network game skips rendering");
	Check(!NetFocus_Should_Render(false, true, false, false), "unfocused hidden network game skips rendering");

	std::string const mainloop = Read_Text("code/mainloop.cpp");
	std::string const winstub = Read_Text("code/winstub.cpp");
	Check(mainloop.find("NetFocus_Should_Render") != std::string::npos
		&& mainloop.find("NetFocus_Accept_Input") != std::string::npos,
		"mainloop.cpp routes Main_Loop and Sync_Delay through focus render policy");
	Check(mainloop.find("IsWindowVisible(MainWindow)") != std::string::npos
		&& mainloop.find("IsIconic(MainWindow)") != std::string::npos
		&& mainloop.find("NetFocus_Should_Render(GameInFocus, is_network_session, visible, minimized)") != std::string::npos,
		"mainloop.cpp gates unfocused network rendering on visible non-minimized window");
	Check(winstub.find("if (GameInFocus && !Spawner_Frame_Checksum() && !Overlay_Is_Active())") != std::string::npos,
		"winstub.cpp gates WM_MOUSEWHEEL on GameInFocus");
	Check(mainloop.find("Scen->ElapsedTimer.Stop();") != std::string::npos
		&& mainloop.find("Scen->ElapsedTimer.Start();") != std::string::npos,
		"mainloop.cpp pauses and resumes ElapsedTimer around solo focus loss");

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	return(0);
}
