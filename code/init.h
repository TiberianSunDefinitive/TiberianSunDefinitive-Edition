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

#include "stimer.h"

#include "side.hh"
#include "theater.hh"
#include "theme.hh"

template<class T> class TRect;
typedef TRect<int> Rect;
class Surface;
class ObjectClass;

bool Parse_Command_Line(int argc, char * argv[]);

int Init_Game(int argc, char * argv[]);
bool Select_Game(bool fade);

int Main_Menu(unsigned int timeout);

bool Allocate_Surfaces(const Rect & hidden_rect, const Rect & composite_rect, const Rect & tile_rect, const Rect & sidebar_rect, bool hidden_first = false);

bool Init_Hotkeys(void);
void Execute_Command(char const * name);
void Reset_Selection_Filters(void);

#define ATTRACT_MODE_TIMEOUT	TIMER_MINUTE

void Title_Screen_Restore(bool force=false);

void Init_Campaigns(void);

void Prepare_Side_Roster(void);

void Delete_All_Objects(void);

void Init_Theater(TheaterType theater);
bool Prep_For_Side(SideType side);
bool Prep_Speech_For_Side(SideType side);

void Anim_Init(void);

void Load_Title_Page(const char * name, bool visible);

ThemeType Fetch_Main_Menu_Theme(void);
ThemeType Fetch_Map_Select_Theme(void);

void Draw_Version_Text(Surface * surface);

ObjectClass * Best_Selected_Object(void);
int New_Main_Menu(void);
void Preselect_Campaign(int campaign);

/*
 * A campaign mission played from the campaign page that has no place on the campaign map. It is
 * a one-off: it starts at the mission named, on the difficulty asked for, and when it ends the
 * game returns to the campaign page without moving the campaign on.
 */
void Preselect_Mission_Replay(int campaign, char const * scenario_name, int number, int difficulty);

/*
 * The campaign picked up at one of its missions, whether the player has won it before, passed
 * it by or only reached it. Unlike a one-off this is the campaign itself, so winning leads on
 * from the map selection stage given, and the campaign's progress is kept as usual.
 */
void Preselect_Mission_Continue(int campaign, char const * scenario_name, int number, int difficulty, int stage);

/*
 * The movies that lead into the mission preselected, named with ".VQA": the ones the campaign
 * plays between the mission before it and its own. They are played ahead of the mission, so
 * its briefing shows and replays them as it does when the campaign reaches it in turn. Called
 * after the mission is preselected; either may be NULL.
 */
void Preselect_Mission_Lead_In(char const * first, char const * second);
bool Mission_Replay_Active(void);
void Mission_Replay_Restore(bool active);
bool Mission_Replay_Returned(int & campaign);
void Mission_Replay_Bench_Apply(void);
