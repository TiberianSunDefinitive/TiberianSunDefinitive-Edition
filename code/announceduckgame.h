/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#pragma once

#include <cstddef>

/// <summary>
/// Applies the announcer duck (announceduck.h) to the music, the effects, the ambient layer and
/// the unit voices while an EVA or CABAL line, or a mission briefing voice on the map screen, can
/// be heard (speechenvelope.h). Presentation only: nothing here reads or changes the simulation.
/// </summary>

/// Called from the game's maintenance callback; rate limits itself.
void Announce_Duck_Update(void);

/// An EVA or CABAL line was started from this AUD sample on this sample handle (-1 when it did not play).
void Announce_Duck_Line(void const * sample, int handle);

/// Called by a screen that plays a briefing voice, every frame, with whether it is sounding and
/// whether another voice is waiting to follow it.
void Announce_Duck_Briefing(bool playing, bool more = false);

/// A briefing voice was started on this handle from a file image in memory (WAV or AUD; a size of
/// 0 means an AUD sample as long as its header says), or from the named file.
void Announce_Duck_Briefing_Voice(int handle, void const * image, size_t size);
void Announce_Duck_Briefing_File(int handle, char const * filename);

/// The EVA or CABAL line playing now has been heard to its end and only its silent tail is left.
/// False when no line plays, when the line was not registered or its envelope is unknown.
bool Announce_Duck_Line_Voice_Over(void);

/// The master volume, in percent, while a transmission or a radar movie plays: "Duck for announcer"
/// and how far it ducks govern it (AnnounceDuck::Movie_Dip_Percent).
int Announce_Duck_Movie_Percent(void);

/// Puts every level back at once. The match teardown and the screens that end a briefing call this.
void Announce_Duck_Reset(void);

/// How far the duck is down, 0 (none) to 1 (full). For test probes.
float Announce_Duck_Amount(void);
