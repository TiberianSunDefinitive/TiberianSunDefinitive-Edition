/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <string>

/*
 * Bookkeeping for the rotating automatic saves. Frames are handed in, so it holds no engine
 * state and can be judged without the game running.
 */
class AutosaveClass
{
	public:

		// One ring per kind of game. The client reads a slot back as a single digit.
		static constexpr int SLOT_COUNT = 5;
		static constexpr int MAX_SLOT_COUNT = 9;

		enum class KindType {
			Campaign,
			Skirmish,
			Wdt,
		};

		// A slot count of zero turns the single-player ring off while leaving frame-based saves active.
		void Set_Slot_Count(int count);
		int Slot_Count(void) const {return(SlotCount);}

		// An interval of zero or less turns automatic saves off.
		void Set_Interval(int frames);
		int Interval(void) const {return(IntervalFrames);}

		// Slots are counted from zero; one the ring does not hold starts the ring over.
		void Seed_Slots(int campaign, int skirmish, int wdt = 0);
		int Campaign_Slot(void) const {return(CampaignSlot);}
		int Skirmish_Slot(void) const {return(SkirmishSlot);}
		int Wdt_Slot(void) const {return(WdtSlot);}

		// Single-player saves count real time. The interval is the one in frames read at the nominal
		// game speed of FRAMES_PER_MINUTE, converted to milliseconds, so it does not follow the game speed.
		static constexpr int FRAMES_PER_MINUTE = 900;
		static constexpr unsigned long long MAX_STEP_MS = 2000;
		long long Interval_Ms(void) const {return((long long)IntervalFrames * 60000 / FRAMES_PER_MINUTE);}

		// Called once per simulated frame with a monotonic millisecond clock. A step longer than
		// MAX_STEP_MS, such as a pause or a menu, counts as that long and no more.
		void Tick_Real(unsigned long long now_ms);
		bool Is_Real_Due(void) const;

		// Any completed save schedules from the frame it was written on, and drops an armed request.
		void Schedule(int frame);
		bool Is_Due(int frame) const;
		void Arm(void);
		bool Take_Armed(void);

		// Answers the slot to write and moves the ring on, so a save records the slot after it.
		int Advance(KindType kind);

		static std::string File_Name(KindType kind, int slot);

	private:

		int Held_Slot(int slot) const;

		int SlotCount = SLOT_COUNT;
		int IntervalFrames = 0;
		int NextFrame = -1;
		unsigned long long RealElapsedMs = 0;
		unsigned long long LastRealMs = 0;
		bool HasLastReal = false;
		bool IsArmed = false;
		int CampaignSlot = 0;
		int SkirmishSlot = 0;
		int WdtSlot = 0;
};

// The file a quick save of one kind of game is written under and read back from.
std::string Quick_Save_File_Name(AutosaveClass::KindType kind);

/*
 * Ties each kind's quick save to the match it was written in, so a quick load never brings back
 * a quick save left by another match or an earlier launch. A match begins when a scenario starts
 * (a new mission, a restart, a skirmish) or a save other than the quick save is loaded; loading
 * the quick save keeps the match it belongs to.
 */
class QuickSaveTieClass
{
	public:
		void Begin_Match(void);
		void Saved(AutosaveClass::KindType kind);
		bool Can_Load(AutosaveClass::KindType kind) const;

	private:
		unsigned Match = 0;
		unsigned SavedIn[3] = {0, 0, 0};
};

// The lists the save and load menus split single-player saves into: campaign, skirmish, and
// World Domination Tour. All lists every kind, for lists that are not split.
enum class SaveListKind {
	All,
	Campaign,
	Skirmish,
	Wdt,
};

bool Save_List_Shows(SaveListKind list, bool campaign_save, bool wdt_save = false);

/*
 * The list a save or load menu opens on. A menu that asked for one gets it; in a game the list is
 * the kind being played; at the main menu it is the kind of the newest save, or the campaign's
 * when there is none.
 */
SaveListKind Save_List_Opening(SaveListKind asked, bool in_game, bool campaign_game, bool have_newest, bool newest_is_campaign,
	bool wdt_game = false, bool newest_is_wdt = false);

// Multiplayer saves are numbered from zero in the pattern the client lists, a thousand at most.
constexpr int MULTIPLAYER_SAVE_SLOTS = 1000;
std::string Multiplayer_Save_File_Name(int slot);

// The slot a numbered multiplayer save's file name carries, or -1 for any other name.
int Multiplayer_Save_Slot(char const * file_name);

// Saves the players ask for in a network match keep this many frames between them.
constexpr int PLAYER_SAVE_SPACING_FRAMES = 300;
constexpr bool Player_Save_Is_Spaced(int frame, int last)
{
	return(last < 0 || frame < last || frame - last >= PLAYER_SAVE_SPACING_FRAMES);
}
