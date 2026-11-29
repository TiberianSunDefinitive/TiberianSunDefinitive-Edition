/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "chat.hh"

class HouseClass;

/*
 * Chat text-to-speech (docs: modernization/docs/accessibility.md, Chat speech). Lines are spoken
 * on a worker thread of their own, by a bundled Piper voice when the game folder has one and by
 * a Windows voice in the language of CaptionLanguage otherwise (the Engine row can force either).
 * Everything here is called from the game thread, reads only AccessOptions and the chat text, and
 * writes nothing the simulation reads.
 */

// A chat line another player sent, already accepted for this house.
void Chat_Speech_Incoming(HouseClass const * sender, ChatScopeType scope, char const * text);

// A line this player sent, or typed in a game with nobody else to hear it.
void Chat_Speech_Own(char const * text);

// Speaks a sample line with the current settings, whether or not chat is read aloud.
void Chat_Speech_Test(void);

// Drops what is queued and stops the line being spoken.
void Chat_Speech_Stop(void);

// Called often from the game's maintenance pass; speech waits while it is not called.
void Chat_Speech_Service(void);

void Chat_Speech_Shutdown(void);

/*
 * The voices the Voice row offers: -1 while they are still being looked for, then the count.
 * Index 0 and up names one voice; the setting stores that name (not the label), and an empty
 * setting is "Automatic". Chat_Speech_Voice_Index finds a stored name, or returns -1.
 */
int Chat_Speech_Voice_Count(void);
char const * Chat_Speech_Voice_Name(int index);
int Chat_Speech_Voice_Index(char const * name);

// What the Voice row shows for a voice: its engine, name and language, "Piper: LJ Speech (English, US)".
char const * Chat_Speech_Voice_Label(int index);

// Whether the Voice row lists this voice: it matches the Engine row and, unless all languages are
// asked for, the language of CaptionLanguage. A voice stored in SUN.INI that is not listed is still used.
bool Chat_Speech_Voice_Listed(int index);

bool Chat_Speech_Piper_Present(void);

// The voice the current settings speak with, as its label; empty when none fits (or the list is not
// ready). Sets can_pitch when that voice can change pitch (the Windows voices; Piper cannot).
char const * Chat_Speech_Resolved(bool * can_pitch);

// The English name of the language CaptionLanguage selects, "English".
char const * Chat_Speech_Language_Name(void);
