/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace LosePrompt {

enum class Choice {
	Retry = 0,
	Exit = 1,
	Load = 2,
	Cancel = -1
};

enum class Outcome {
	Replay,
	Exit,
	Loaded
};

inline Choice Choice_From_MsgBox_Result(int result)
{
	switch (result) {
		case 0: return(Choice::Retry);
		case 1: return(Choice::Exit);
		case 2: return(Choice::Load);
		default: return(Choice::Cancel);
	}
}

template <typename AskFn, typename HasSavesFn, typename NotifyNoSavesFn, typename RunLoadFn>
inline Outcome Run_Retry_Or_Load(
	bool is_replay,
	AskFn && ask,
	HasSavesFn && has_saves,
	NotifyNoSavesFn && notify_no_saves,
	RunLoadFn && run_load)
{
	if (is_replay) {
		return(Outcome::Exit);
	}
	for (;;) {
		Choice const choice = ask();
		if (choice == Choice::Retry) {
			return(Outcome::Replay);
		}
		if (choice == Choice::Load) {
			if (!has_saves()) {
				notify_no_saves();
				continue;
			}
			if (run_load()) {
				return(Outcome::Loaded);
			}
			continue;
		}
		return(Outcome::Exit);
	}
}

}
