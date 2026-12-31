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

#include "cliprecorder.h"
#include "clipring.h"
#include "conquer.h"
#include "dbgprint.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "ini.h"
#include "init.h"
#include "options.h"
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
std::vector<ProbeStep> _Captures;
std::vector<ProbeStep> _CleanCaptures;
int _AreaCaptureFrame = 0;
bool _AreaCaptureDone = false;
int _AreaCaptureRect[4] = {0, 0, 0, 0};
int _ClipStartFrame = 0;
int _ClipStopFrame = 0;
bool _ClipStarted = false;
bool _ClipStopped = false;
int _ClipBufferSeconds = 0;
int _ClipSaveBufferFrame = 0;
bool _ClipBufferArmed = false;
bool _ClipBufferSaved = false;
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
	Read_Steps(ini, "ScreenCapture", _Captures);
	Read_Steps(ini, "ScreenCaptureClean", _CleanCaptures);
	_AreaCaptureFrame = ini.Get_Int("Benchmark", "ScreenCaptureAreaFrame", 0);
	_AreaCaptureDone = false;
	_AreaCaptureRect[0] = _AreaCaptureRect[1] = _AreaCaptureRect[2] = _AreaCaptureRect[3] = 0;
	{
		char area_buf[128] = {};
		ini.Get_String("Benchmark", "ScreenCaptureAreaRect", "", area_buf, sizeof(area_buf));
		if (area_buf[0] != '\0') {
			if (std::sscanf(area_buf, "%d:%d:%d:%d", &_AreaCaptureRect[0], &_AreaCaptureRect[1], &_AreaCaptureRect[2], &_AreaCaptureRect[3]) != 4) {
				std::sscanf(area_buf, "%d,%d,%d,%d", &_AreaCaptureRect[0], &_AreaCaptureRect[1], &_AreaCaptureRect[2], &_AreaCaptureRect[3]);
			}
		}
	}
	_ClipStartFrame = 0;
	_ClipStopFrame = 0;
	_ClipStarted = false;
	_ClipStopped = false;
	{
		char clip_buf[64] = {};
		ini.Get_String("Benchmark", "ClipRecord", "", clip_buf, sizeof(clip_buf));
		if (clip_buf[0] != '\0') {
			std::sscanf(clip_buf, "%d:%d", &_ClipStartFrame, &_ClipStopFrame);
		}
	}
	_ClipBufferSeconds = ClipRing::Sanitize_Buffer_Seconds(ini.Get_Int("Benchmark", "ClipBuffer", 0));
	_ClipSaveBufferFrame = ini.Get_Int("Benchmark", "ClipSaveBuffer", 0);
	_ClipBufferArmed = false;
	_ClipBufferSaved = false;
	bool const want_live = (_ClipStartFrame > 0 && _ClipStopFrame > _ClipStartFrame);
	bool const want_buf = (_ClipBufferSeconds > 0 && _ClipSaveBufferFrame > 0);
	ClipCapture_Set_Benchmark_Hook_Allowed(want_live || want_buf);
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
	Run_Steps(_Captures, "ScreenCapture", "screen_capture");
	Run_Steps(_CleanCaptures, "ScreenCaptureClean", "screen_capture_clean");
	if (_AreaCaptureFrame > 0 && !_AreaCaptureDone && (int)Frame >= _AreaCaptureFrame) {
		_AreaCaptureDone = true;
		DebugString("[MENUPROBE] screen_capture_area frame=%d rect=%d,%d,%d,%d\n",
			(int)Frame, _AreaCaptureRect[0], _AreaCaptureRect[1], _AreaCaptureRect[2], _AreaCaptureRect[3]);
		ScreenCapture_Trigger_Area_Rect(_AreaCaptureRect[0], _AreaCaptureRect[1], _AreaCaptureRect[2], _AreaCaptureRect[3]);
	}
	if (_ClipStartFrame > 0 && _ClipStopFrame > _ClipStartFrame) {
		if ((int)Frame >= 10 && !_ClipStopped) {
			ClipCapture_Note_Bench_Frame((int)Frame, _ClipStarted && !_ClipStopped);
		}
		if (!_ClipStarted && (int)Frame >= _ClipStartFrame) {
			_ClipStarted = true;
			DebugString("[MENUPROBE] clip_record_start frame=%d\n", (int)Frame);
			Execute_Command("ClipRecordToggle");
		}
		if (_ClipStarted && !_ClipStopped && (int)Frame >= _ClipStopFrame) {
			_ClipStopped = true;
			DebugString("[MENUPROBE] clip_record_stop frame=%d\n", (int)Frame);
			Execute_Command("ClipRecordToggle");
			ClipCapture_Wait_Idle(5000);
			ClipCapture_Log_Bench_Frame_Times();
		}
	}
	if (_ClipBufferSeconds > 0 && _ClipSaveBufferFrame > 0) {
		if (!_ClipBufferArmed && (int)Frame >= 20) {
			_ClipBufferArmed = true;
			CaptureOptions.ReplayBufferSeconds = _ClipBufferSeconds;
			DebugString("[MENUPROBE] clip_buffer_arm frame=%d seconds=%d\n", (int)Frame, _ClipBufferSeconds);
			ClipCapture_Apply_Options();
		}
		if (_ClipBufferArmed && !_ClipBufferSaved && (int)Frame >= _ClipSaveBufferFrame) {
			_ClipBufferSaved = true;
			DebugString("[MENUPROBE] clip_save_buffer frame=%d\n", (int)Frame);
			Execute_Command("ClipSaveBuffer");
			ClipCapture_Wait_Save_Idle(10000);
			CaptureOptions.ReplayBufferSeconds = 0;
			ClipCapture_Apply_Options();
			ClipCapture_Wait_Idle(5000);
		}
	}
}


char const * Menuprobe_Score_Shot_Dir(void)
{
	if (_ScoreFrame <= 0 || _ShotDir.empty()) {
		return(nullptr);
	}
	return(_ShotDir.c_str());
}
