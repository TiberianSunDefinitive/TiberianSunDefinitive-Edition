/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "fpsview.h"

class CommandClass;


/*
 * First-person perspective camera controller (presentation only: never writes simulation
 * state, RNG, or save streams, and never calls ClipCursor or SetCursorPos).
 */
namespace FpsCamera
{
	// True while the FPS perspective view is active.
	bool Active(void);

	// Current frame's camera pose, basis, FOV, hidden attached object, and minimal status text.
	FpsViewState const & State(void);

	FpsCameraMode Mode(void);

	// Toggles FPS view on (UnitPov if a valid object is selected/inspected, else FreeRoam) or off.
	void Toggle(void);
	void Enter_Free_Roam(void);
	bool Enter_Unit_Pov(void);
	void Exit(void);

	// Resets FPS view when a match starts, ends, or loads.
	void Reset(void);

	// Updates camera pose once per rendered frame (called in GScreenClass::Render after RenderInterp::Begin_Frame).
	void Update(void);

	// Modal keyboard handler while FPS is active (takes KeyNumType as int). Returns true if consumed.
	bool Handle_Key(int key);

	// Mouse drag-look / wheel handler while FPS is active (returns true if consumed; never calls ClipCursor).
	bool Handle_Mouse_Message(unsigned message, int x, int y, int wheel_delta);
	void Handle_Capture_Lost(void);
	void On_Focus_Loss(void);

	// Bench-only pose helpers for automated isolated PNG captures (viewdiag.cpp).
	bool Bench_Set_Free_Pose(double lx, double ly, double height_agl_leptons, float yaw_deg, float pitch_deg, float fov_deg = -1.0f);
	bool Bench_Set_Unit_Pov(float yaw_offset_deg, float pitch_offset_deg, float fov_deg = -1.0f);
	void Bench_Exit(void);

	// Factory for the registered rebindable "ToggleFpsView" command (init.cpp).
	CommandClass const * Create_Toggle_Command(void);
}
