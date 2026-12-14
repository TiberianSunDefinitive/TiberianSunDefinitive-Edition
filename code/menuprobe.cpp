/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "menuprobe.h"

#include "dbgprint.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "ini.h"
#include "init.h"
#include "scenario.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>


namespace {

struct ProbeStep
{
	int Frame;
	bool Done;
};

int _ScoreFrame = 0;
bool _ScoreDone = false;
std::string _ShotDir;
std::vector<ProbeStep> _Saves;
std::vector<ProbeStep> _Loads;
int _LastFrame = -1;


void Read_Steps(INIClass const & ini, char const * key, std::vector<ProbeStep> & steps)
{
	steps.clear();
	char text[256] = {};
	ini.Get_String("Benchmark", key, "", text, sizeof(text));
	for (char const * at = text; *at != '\0';) {
		char * end = nullptr;
		long const frame = std::strtol(at, &end, 10);
		if (end == at) {
			break;
		}
		if (frame > 0) {
			steps.push_back({(int)frame, false});
		}
		at = (*end == ',') ? end + 1 : end;
	}
}


void Run_Steps(std::vector<ProbeStep> & steps, char const * command, char const * what)
{
	for (ProbeStep & step : steps) {
		if (!step.Done && Frame >= step.Frame) {
			step.Done = true;
			DebugString("[MENUPROBE] %s frame=%d scen=%s\n", what, (int)Frame, Scen != nullptr ? Scen->ScenarioName : "");
			Execute_Command(command);
		}
	}
}

}


void Menuprobe_Configure(INIClass const & ini)
{
	_ScoreFrame = ini.Get_Int("Benchmark", "ScoreShot", 0);
	_ScoreDone = false;
	char dir[260] = {};
	ini.Get_String("Benchmark", "ShotDir", "", dir, sizeof(dir));
	_ShotDir = dir;
	Read_Steps(ini, "QuickSave", _Saves);
	Read_Steps(ini, "QuickLoad", _Loads);
	_LastFrame = -1;
}


void Menuprobe_Tick(void)
{
	if (_LastFrame >= 0 && (int)Frame < _LastFrame) {
		DebugString("[MENUPROBE] frame_jump from=%d to=%d scen=%s\n", _LastFrame, (int)Frame, Scen != nullptr ? Scen->ScenarioName : "");
	}
	_LastFrame = (int)Frame;

	if (_ScoreFrame > 0 && !_ScoreDone && (int)Frame >= _ScoreFrame && PlayerPtr != nullptr) {
		_ScoreDone = true;
		DebugString("[MENUPROBE] score_shot_win frame=%d house=%s\n", (int)Frame, PlayerPtr->Class->IniName);
		PlayerPtr->Flag_To_Win();
	}
	Run_Steps(_Saves, "QuickSave", "quick_save");
	Run_Steps(_Loads, "QuickLoad", "quick_load");
}


char const * Menuprobe_Score_Shot_Dir(void)
{
	if (_ScoreFrame <= 0 || _ShotDir.empty()) {
		return(nullptr);
	}
	return(_ShotDir.c_str());
}
