/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#pragma once

/// <summary>
/// Applies the announcer duck (announceduck.h) to the music, the effects, the ambient layer and
/// the unit voices while an EVA or CABAL line is sounding or queued, or a mission briefing
/// voice plays on the map screen. Presentation only: nothing here reads or changes the simulation.
/// </summary>

/// Called from the game's maintenance callback; rate limits itself.
void Announce_Duck_Update(void);

/// Called by a screen that plays a briefing voice, every frame, with whether it is sounding.
void Announce_Duck_Briefing(bool playing);

/// Puts every level back at once. The match teardown and the screens that end a briefing call this.
void Announce_Duck_Reset(void);
