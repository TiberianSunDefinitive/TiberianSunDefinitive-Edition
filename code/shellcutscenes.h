/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 cutscene archive: every movie the campaigns' missions play, listed by campaign and
// mission, open once its mission is complete and played with the game's own movie player.

#pragma once

// Shows the archive, opened on the campaign given (or the first when -1). Returns 0 when the
// player went back and -1 when the shell cannot draw.
int Shell_Cutscenes_Screen(int campaign);

// Counts the archive's open entries and all of them, over the campaigns installed, for the active
// profile. Returns false, counting nothing, until the archive has read the mission files this
// session, so that a caller never pays for that.
bool Shell_Cutscenes_Count(int & open, int & total);

// Clears cached availability facts so newly linked external cutscenes are detected immediately.
void Shell_Cutscenes_Invalidate_Cache(void);

// Test only (-SHELLSHOT=): pictures of the archive for the active profile under the rules in force,
// and [Debug] CutscenePlay=NAME,NAME plays those entries through the archive's own path.
void Shell_Cutscenes_Shoot(char const * folder);
// Test only (HoloShot, HoloShotSet=p2b; queue/w2/holopages-2520.md, part 2): the archive on the holotable on the
// campaign of the scheme (stills p2_cutscenes_<scheme>_open, _next_row; the first time in a session also _reading),
// then the page coming back after the hand-over a played cutscene makes (p2_cutscenes_after_movie_<scheme>_open).
void Shell_Cutscenes_Holo_Shoot(char const * folder, char const * scheme, bool nod);
