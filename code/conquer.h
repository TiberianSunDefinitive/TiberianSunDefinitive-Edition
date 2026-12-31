/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

#pragma once

#include "crate.hh"
#include "imagefile.h"
#include "land.hh"
#include "rtti.hh"
#include "source.hh"
#include "speed.hh"
#include "theater.hh"
#include "vq.hh"

#include <algorithm>
#include <utility>

class TechnoTypeClass;
class WarheadTypeClass;
class Cell;

#define TXT_NONE	0

/// Render-only destruction screen shake bounds, state, and non-desyncing stepping logic.
namespace DestructionShake {

inline constexpr int DEFAULT_MIN_X = -8;
inline constexpr int DEFAULT_MAX_X = 8;
inline constexpr int DEFAULT_MIN_Y = -8;
inline constexpr int DEFAULT_MAX_Y = 8;
inline constexpr int MAX_ABS_OFFSET = 128;
inline constexpr unsigned STEP_INTERVAL_MS = 45u;
inline constexpr int STEPS_PER_SHAKE = 2;
inline constexpr int MAX_STEPS = 24;

inline void Normalize_Bounds(int & min_val, int & max_val)
{
	min_val = std::clamp(min_val, -MAX_ABS_OFFSET, MAX_ABS_OFFSET);
	max_val = std::clamp(max_val, -MAX_ABS_OFFSET, MAX_ABS_OFFSET);
	if (min_val > max_val) {
		std::swap(min_val, max_val);
	}
}

struct State {
	int RemainingSteps = 0;
	int MinX = DEFAULT_MIN_X;
	int MaxX = DEFAULT_MAX_X;
	int MinY = DEFAULT_MIN_Y;
	int MaxY = DEFAULT_MAX_Y;
	int OffsetX = 0;
	int OffsetY = 0;
	unsigned LastStepMs = 0u;
	bool HasTiming = false;

	void Clear(void)
	{
		RemainingSteps = 0;
		MinX = DEFAULT_MIN_X;
		MaxX = DEFAULT_MAX_X;
		MinY = DEFAULT_MIN_Y;
		MaxY = DEFAULT_MAX_Y;
		OffsetX = 0;
		OffsetY = 0;
		LastStepMs = 0u;
		HasTiming = false;
	}
};

template<typename PickFn>
inline void Trigger(State & state, int shakes, bool can_shake, int min_x, int max_x, int min_y, int max_y, bool allowed, unsigned now_ms, PickFn && pick)
{
	if (!allowed) {
		state.Clear();
		return;
	}
	if (!can_shake || shakes <= 0) {
		return;
	}
	Normalize_Bounds(min_x, max_x);
	Normalize_Bounds(min_y, max_y);
	int const steps = std::min(shakes * STEPS_PER_SHAKE, MAX_STEPS);
	if (state.RemainingSteps <= 0) {
		state.MinX = min_x;
		state.MaxX = max_x;
		state.MinY = min_y;
		state.MaxY = max_y;
		state.RemainingSteps = steps;
	} else {
		state.MinX = std::min(state.MinX, min_x);
		state.MaxX = std::max(state.MaxX, max_x);
		state.MinY = std::min(state.MinY, min_y);
		state.MaxY = std::max(state.MaxY, max_y);
		state.RemainingSteps = std::max(state.RemainingSteps, steps);
	}
	state.OffsetX = pick(state.MinX, state.MaxX);
	state.OffsetY = pick(state.MinY, state.MaxY);
	state.LastStepMs = now_ms;
	state.HasTiming = true;
}

template<typename PickFn>
inline void Step_If_Due(State & state, bool allowed, unsigned now_ms, PickFn && pick)
{
	if (!allowed) {
		state.Clear();
		return;
	}
	if (state.RemainingSteps <= 0) {
		state.OffsetX = 0;
		state.OffsetY = 0;
		return;
	}
	if (state.HasTiming && (now_ms - state.LastStepMs) < STEP_INTERVAL_MS) {
		return;
	}
	state.LastStepMs = now_ms;
	state.HasTiming = true;
	state.RemainingSteps--;
	if (state.RemainingSteps <= 0) {
		state.Clear();
		return;
	}
	state.OffsetX = pick(state.MinX, state.MaxX);
	state.OffsetY = pick(state.MinY, state.MaxY);
}

inline void Read_Offset(State const & state, bool allowed, int & dx, int & dy)
{
	if (!allowed || state.RemainingSteps <= 0) {
		dx = 0;
		dy = 0;
		return;
	}
	dx = state.OffsetX;
	dy = state.OffsetY;
}

}	// namespace DestructionShake

void List_Copy(Cell const * source, int len, Cell * dest);
int Get_CD_Index (int cd_drive, int timeout);
int Owner_From_Name(char const * text);
CrateType Crate_From_Name(char const * name);
LandType Land_From_Name(char const * name);
SourceType Source_From_Name(char const * name);
TheaterType Theater_From_Name(char const * name);
VQType VQ_From_Name(char const * name);
char const * Name_From_Land(LandType land);
SpeedType Speed_From_Name(char const * name);
char const * Name_From_Speed(SpeedType Speed);

void Call_Back(void);
bool MapGen_Call_Back(void);
void IPX_Call_Back(void);
void Shake_The_Screen(int shakes);
void Shake_The_Screen(int shakes, TechnoTypeClass const * type);
void Shake_For_Warhead(WarheadTypeClass const * warhead);
void Step_Destruction_Shake(void);
void Destruction_Shake_Offset(int & dx, int & dy);
void Clear_Destruction_Shake(void);

void Unselect_All(void);
TechnoTypeClass const * Fetch_Techno_Type(RTTIType type, int id);
unsigned int Disk_Space_Available(void);

void Emergency_Exit(void);

inline constexpr int SCREENSHOT_MESSAGE_ID = 0x5343524E;

bool ScreenCapture_Path_Taken(char const * full_path);
bool ScreenCapture_Ensure_Directory(char const * full_path);
bool ScreenCapture_Request_Png(char const * full_path, char const * short_name);
void ScreenCapture_Trigger(void);
void ScreenCapture_Trigger_Clean(void);
void ScreenCapture_Start_Area_Select(void);
void ScreenCapture_Cancel_Area_Select(void);
bool ScreenCapture_Is_Area_Selecting(void);
bool ScreenCapture_Trigger_Area_Rect(int x, int y, int width, int height);
bool ScreenCapture_Handle_Window_Message(void * hwnd, unsigned int message, uintptr_t wparam, intptr_t lparam);
bool ScreenCapture_Try_Hotkey(int key);
unsigned short ScreenCapture_Bound_Key(void);
bool ScreenCapture_Suppress_Toast(void);
bool ScreenCapture_Wants_Render(void);
void ScreenCapture_Flush_Clean_Requests(void);
void ScreenCapture_Show_Message(bool ok, char const * short_name);
void ScreenCapture_Service(void);
std::string ScreenCapture_Folder_Path(void);
bool ScreenCapture_Open_Folder(void);

void Main_Game(int argc, char * argv[]);

void Special_Dialog(void);

#ifdef _DEBUG
extern void Go_Editor(bool flag);
#endif
