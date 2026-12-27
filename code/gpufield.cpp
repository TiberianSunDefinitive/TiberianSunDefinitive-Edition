/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "gpufield.h"

#include "_map.h"
#include "dbgprint.h"
#include "globals.h"
#include "gpugrass.h"
#include "gpulight.h"
#include "gputerrain.h"
#include "waterdisp.h"

#include <bgfx/bgfx.h>


static bgfx::UniformHandle _FieldParams = BGFX_INVALID_HANDLE;	// u_field.


void GpuField_Follow_Map(void)
{
	int const side = GpuField::Side_For(Map.PlayRect.Width, Map.PlayRect.Height);
	if (side == GpuField::Side) {
		return;
	}
	GpuField::Side = side;
	GpuTerrain_Drop_Fields();
	GpuLight_Drop_Occluders();
	GpuGrass_Drop_Field();
	WaterDisp::Shutdown();
	DebugString("[GPUFIELD] fields of %d cells a side for a map of %d x %d\n", side, Map.PlayRect.Width, Map.PlayRect.Height);
}


void GpuField_Bind(void)
{
	if (!bgfx::isValid(_FieldParams)) {
		_FieldParams = bgfx::createUniform("u_field", bgfx::UniformType::Vec4);
	}
	float const side = float(GpuField::Side);
	float const params[4] = { side, 1.0f / side, side - 0.5f, 0.5f / side };
	bgfx::setUniform(_FieldParams, params);
}


void GpuField_Shutdown(void)
{
	if (bgfx::isValid(_FieldParams)) {
		bgfx::destroy(_FieldParams);
		_FieldParams = BGFX_INVALID_HANDLE;
	}
}
