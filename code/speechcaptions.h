/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Announcer captions (docs: modernization/docs/accessibility.md). The text of every EVA and
// CABAL line and of the scripted mission lines comes from Captions\<language>\speech.csv, keyed
// by the speech file's stem and the voice set. A line that is spoken (or would be, with speech
// muted or no audio device) is kept for a few seconds so the HUD can draw it as a strip.
//
// Everything here is presentation. It reads which line was chosen and writes only its own list
// and the HUD's message log; nothing reads it back, so it cannot change the simulation.

#pragma once

#include "captionvtt.h"

/// <summary>
/// Shows the caption of a speech line, when announcer captions are on and the text file has the
/// line. A line posted again within five seconds is ignored.
/// </summary>
/// <param name="stem">The speech file's name without extension, for example "00-I074".</param>
/// <param name="cabal">Is the CABAL voice set mounted (the Nod side) rather than EVA?</param>
void Speech_Caption_Post(char const * stem, bool cabal);
void Speech_Caption_Post_Text(char const * stem, char const * text, bool cabal);

/// <summary>
/// Drops expired lines and returns the cue the HUD should show.
/// </summary>
/// <param name="serial">Set to a number that changes whenever the cue does.</param>
/// <returns>The cue, one line per caption, or null when none is showing.</returns>
CaptionCueType const * Speech_Caption_Current(unsigned & serial);

/// <summary>
/// Forgets every line on show and the repeat guard, for a scenario that ends or starts.
/// </summary>
void Speech_Caption_Clear(void);
