/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "autosave.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>


void AutosaveClass::Set_Slot_Count(int count)
{
	SlotCount = std::clamp(count, 0, MAX_SLOT_COUNT);
	CampaignSlot = Held_Slot(CampaignSlot);
	SkirmishSlot = Held_Slot(SkirmishSlot);
}


void AutosaveClass::Set_Interval(int frames)
{
	IntervalFrames = frames > 0 ? frames : 0;
}


void AutosaveClass::Seed_Slots(int campaign, int skirmish)
{
	CampaignSlot = Held_Slot(campaign);
	SkirmishSlot = Held_Slot(skirmish);
}


void AutosaveClass::Schedule(int frame)
{
	NextFrame = IntervalFrames > 0 ? frame + IntervalFrames : -1;
	RealElapsedMs = 0;
	HasLastReal = false;
	IsArmed = false;
}


void AutosaveClass::Tick_Real(unsigned long long now_ms)
{
	if (HasLastReal && now_ms > LastRealMs) {
		RealElapsedMs += std::min(now_ms - LastRealMs, MAX_STEP_MS);
	}
	LastRealMs = now_ms;
	HasLastReal = true;
}


bool AutosaveClass::Is_Real_Due(void) const
{
	return(!IsArmed && SlotCount > 0 && IntervalFrames > 0 && (long long)RealElapsedMs >= Interval_Ms());
}


bool AutosaveClass::Is_Due(int frame) const
{
	return(!IsArmed && NextFrame >= 0 && frame >= NextFrame);
}


void AutosaveClass::Arm(void)
{
	IsArmed = true;
}


bool AutosaveClass::Take_Armed(void)
{
	bool armed = IsArmed;
	IsArmed = false;
	return(armed);
}


int AutosaveClass::Advance(KindType kind)
{
	int & slot = kind == KindType::Campaign ? CampaignSlot : SkirmishSlot;
	if (SlotCount <= 0) {
		slot = 0;
		return(0);
	}
	int written = slot % SlotCount;

	slot = (written + 1) % SlotCount;

	return(written);
}


/// <summary>
/// The file a slot is written under, counted from one as the client counts it.
/// </summary>
std::string AutosaveClass::File_Name(KindType kind, int slot)
{
	char const * prefix = kind == KindType::Campaign ? "AUTOSAVE" : "AUTOSAVE_SKIRMISH";

	return(prefix + std::to_string(slot + 1) + ".SAV");
}


int AutosaveClass::Held_Slot(int slot) const
{
	if (SlotCount <= 0 || slot < 0) {
		return(0);
	}
	return(slot % SlotCount);
}


std::string Quick_Save_File_Name(AutosaveClass::KindType kind)
{
	return(kind == AutosaveClass::KindType::Campaign ? "QUICKSAVE.SAV" : "QUICKSAVE_SKIRMISH.SAV");
}


void QuickSaveTieClass::Begin_Match(void)
{
	Match++;
}


void QuickSaveTieClass::Saved(AutosaveClass::KindType kind)
{
	SavedIn[kind == AutosaveClass::KindType::Campaign ? 0 : 1] = Match;
}


bool QuickSaveTieClass::Can_Load(AutosaveClass::KindType kind) const
{
	unsigned const saved = SavedIn[kind == AutosaveClass::KindType::Campaign ? 0 : 1];
	return(Match != 0 && saved == Match);
}


bool Save_List_Shows(SaveListKind list, bool campaign_save)
{
	switch (list) {
		case SaveListKind::Campaign:
			return(campaign_save);
		case SaveListKind::Skirmish:
			return(!campaign_save);
		default:
			return(true);
	}
}


SaveListKind Save_List_Opening(SaveListKind asked, bool in_game, bool campaign_game, bool have_newest, bool newest_is_campaign)
{
	if (asked != SaveListKind::All) {
		return(asked);
	}
	if (in_game) {
		return(campaign_game ? SaveListKind::Campaign : SaveListKind::Skirmish);
	}
	if (have_newest && !newest_is_campaign) {
		return(SaveListKind::Skirmish);
	}
	return(SaveListKind::Campaign);
}


std::string Multiplayer_Save_File_Name(int slot)
{
	char name[24];
	std::snprintf(name, sizeof(name), "SVGM_%03d.NET", slot);
	return(name);
}


int Multiplayer_Save_Slot(char const * file_name)
{
	if (file_name == NULL || std::strlen(file_name) != 12 || _strnicmp(file_name, "SVGM_", 5) != 0
		|| _stricmp(file_name + 8, ".NET") != 0) {
		return(-1);
	}

	int slot = 0;
	for (int index = 5; index < 8; index++) {
		if (!std::isdigit(static_cast<unsigned char>(file_name[index]))) {
			return(-1);
		}
		slot = slot * 10 + (file_name[index] - '0');
	}
	return(slot);
}
