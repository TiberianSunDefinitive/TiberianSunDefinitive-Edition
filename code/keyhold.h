/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// The game holds the keyboard while it is in front ([Options] HoldKeyboard). A low-level keyboard
// hook on a thread of its own keeps Windows' and other programs' shortcuts from acting over the game
// (keyholdrule.h decides each key), and the window procedure drops the keyboard menu (F10, Alt,
// Alt+Space). Nothing is written to any system setting: the hook ends with its thread, and a crash, a
// stall or the loss of the front passes every new key.

class CommandClass;
class INIClass;

#define WM_KEYHOLD_KEY (WM_APP + 0x4B)

// The main thread's pump calls this once per pass: the heartbeat the hook checks, and the install or
// removal of the hook as the game gains or loses the front.
void KeyHold_Pump(void);

// The window procedure's keyboard menu (SC_KEYMENU) is dropped while this is true.
bool KeyHold_Holds_Menu(void);

// A key the hook took for the game, posted as WM_KEYHOLD_KEY.
void KeyHold_Deliver(unsigned key);

// Called first thing on a crash: every key passes from then on and the hook thread ends.
void KeyHold_Emergency_Off(void);

// Bench only: [Benchmark] KeyTable=yes logs every function key binding; KeyHoldProbe=<frame> runs a
// fixed list of key events through the hook's own code and logs what became of each, and the keys it
// delivers then reach their commands (Quick Load and Esc excepted), which log as they run.
void KeyHold_Configure(INIClass const & ini);
void KeyHold_Tick(void);
bool KeyHold_Probe_Lets_Through(unsigned key);
void KeyHold_Note_Command(unsigned key, CommandClass const * command);
