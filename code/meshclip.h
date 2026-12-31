/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "_rect.h"
#include "gpumesh.h"
#include "rect.h"


/// A drawing function's clip counts from the screen's corner, a model's from the battlefield's.
inline void Set_Mesh_Clip(GpuMeshInstance & inst, Rect const & clip)
{
	inst.ClipX0 = clip.X - TacticalRect.X;
	inst.ClipY0 = clip.Y - TacticalRect.Y;
	inst.ClipX1 = inst.ClipX0 + clip.Width;
	inst.ClipY1 = inst.ClipY0 + clip.Height;
}
