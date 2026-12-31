/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "shelldraw.h"

#include <string>

// The active profile's cloud backup as Options and the saves page show it.
class ShellCloudStatusClass
{
	public:
		void Refresh(void);
		// Refreshes when a backup has moved on. Did the text change?
		bool Update(void);

		bool Available = false;		// Is the Epic helper installed?
		bool Linked = false;
		bool On = false;
		std::string Line;
		unsigned Ink = 0;

	private:
		std::string Shown;
};

// The backup's progress or last result on one line, y being its top; nothing when there is none to tell.
void Shell_Draw_Backup_Note(ShellCanvasClass & canvas, float x, float y, ShellAlignType align);
// Differs whenever that line would.
std::string Shell_Backup_Note_Key(void);

// Lets the player bring back saves this PC lacks. Were any files written?
bool Shell_Restore_Saves(void);

// Holds a quit until a due or running backup is done. May the game close?
bool Shell_Finish_Backup(void);
