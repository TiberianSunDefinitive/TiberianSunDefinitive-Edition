/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The thread that runs the renderer's side of the hand-off (bgfx::renderFrame). The game thread stays
// bgfx's API thread; bgfx::frame() is the only synchronisation between them. This module knows
// nothing about bgfx: the backend supplies the step that renders one frame, so the same loop can
// later run on the window thread with the game on a second thread (the macOS arrangement in
// docs/_triage/plan-cpu-threading.md section 7) by changing only who calls Run_Loop.

#pragma once

#include <functional>


namespace RenderThread {

enum StepResult {
	STEP_RENDERED,	// A frame was rendered.
	STEP_WAITED,	// The step waited for a frame and gave up; call again at once.
	STEP_IDLE,		// There is no renderer context (before init or after shutdown); wait a moment.
};

struct Config {
	std::function<StepResult(void)> Step;
	std::function<void(void)> On_Start;		// Runs first on the new thread (naming, stack guarantee).
};

// Starts the thread and returns once it has made its first step, which bgfx needs to have happened before
// bgfx::init. False if a thread is already running or there is no step.
bool Start(Config const & config);

// Ends the loop and joins. Only call it once the renderer has shut down, so no step is blocked.
void Stop(void);

bool Is_Running(void);
bool On_Render_Thread(void);

// Time spent in steps that rendered, and how many did, since the last take (then reset). The step includes
// the wait for the next frame to be handed over, so this is the thread's cycle, not its busy time.
void Take_Stats(double * rendered_ms, unsigned * rendered);

}	// namespace RenderThread
