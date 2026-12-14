/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "tunnelroofgpu.h"
#include "_map.h"
#include "anim.h"
#include "animtype.h"
#include "cell.h"
#include "dbgprint.h"
#include "globals.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "lightcon.h"
#include "point.h"
#include "shapeset.h"
#include "tunnelroof.h"

#include <algorithm>
#include <cmath>

float Gpu_Sun_Ground_Deficit(float cx, float cy, float z_leptons);	// tactical.cpp

namespace
{
	int _Debug = 0;
	int _Logged[64][2];
	int _LoggedCount = 0;

	bool First_Sight(int x, int y)
	{
		for (int i = 0; i < _LoggedCount; ++i) {
			if (_Logged[i][0] == x && _Logged[i][1] == y) {
				return false;
			}
		}
		if (_LoggedCount < 64) {
			_Logged[_LoggedCount][0] = x;
			_Logged[_LoggedCount][1] = y;
			++_LoggedCount;
			return true;
		}
		return false;
	}

	// The ground class most of the plateau's cells (at `level`) within the footprint box and a cell round it have (-1: none has one).
	int Plateau_Class(float x0, float y0, float x1, float y1, int level)
	{
		int counts[GROUND_CLASS_COUNT] = {};
		for (int y = int(std::floor(y0)) - 1; y <= int(std::floor(y1)) + 1; ++y) {
			for (int x = int(std::floor(x0)) - 1; x <= int(std::floor(x1)) + 1; ++x) {
				Cell const cell(x, y);
				if (!Map.Is_Valid(cell) || int(Map[cell].Height) != level) {
					continue;
				}
				int const k = GpuTerrain_Ground_Class_At(x, y);
				if (k > GROUND_NONE && k < GROUND_CLASS_COUNT) {
					++counts[k];
				}
			}
		}
		int best = -1;
		int most = 0;
		for (int k = 1; k < GROUND_CLASS_COUNT; ++k) {
			if (counts[k] > most) {
				most = counts[k];
				best = k;
			}
		}
		return best;
	}
}


void TunnelRoofGpu_Set_Debug(int bits)
{
	_Debug = std::clamp(bits, 0, 15);
	_LoggedCount = 0;
}


int TunnelRoofGpu_Debug(void)
{
	return TunnelRoofGpu_Shader_Mode(_Debug);
}


bool TunnelRoofGpu_Per_Pixel(void)
{
	return (_Debug & 1) == 0 && GpuSprite_Active && GpuTerrain_Roof_Fields_On();
}


int TunnelRoofGpu_Shader_Mode(int bits)
{
	if ((bits & 2) != 0) {
		return 1;
	}
	if ((bits & 4) != 0) {
		return 2;
	}
	if ((bits & 8) != 0) {
		return 3;
	}
	return 0;
}


void TunnelRoofGpuScope::Begin(AnimClass const & anim, Point2D const & point, ShapeSet const * shapes, int frame, ConvertClass * & convert)
{
	if (Applied || shapes == nullptr || anim.Class == nullptr || !TunnelRoofGpu_Per_Pixel()) {
		return;
	}
	int const kind = TunnelRoof::Kind_Of(anim.Class->Name());
	float lines[TunnelRoof::BAND_LINE_FLOATS];
	if (kind == 0 || frame != 0 || !TunnelRoof::Band_Lines(TunnelRoof::Roof_Number(anim.Class->Name()), lines)) {
		return;
	}
	LightConvertClass * const base = GpuTerrain_Roof_Base_Drawer();
	if (base == nullptr) {
		return;
	}
	Coord const at = anim.Render_Coord();
	Cell const anchor = at.As_Cell();
	if (!Map.Is_Valid(anchor)) {
		return;
	}
	int const anchor_level = int(Map[anchor].Height);
	int const level = TunnelRoof::Plateau_Level(kind, anchor_level);

	/*
	 * The sun grid: the shadow of the ground at the plateau's height over the box the frame covers on the plateau.
	 * The shape is drawn centred on the draw point; its frame lies at the frame rectangle within it.
	 */
	Rect const r = shapes->Get_Rect(frame);
	float const left = float(point.X - shapes->Get_Width() / 2 + r.X);
	float const top = float(point.Y + anim.Class->YDrawOffset - shapes->Get_Height() / 2 + r.Y);
	float const from = float(at.Z) / float(LEVEL_LEPTON_H);
	float const ax = float(at.X) / 256.0f;
	float const ay = float(at.Y) / 256.0f;
	float x0 = 1.0e9f, y0 = 1.0e9f, x1 = -1.0e9f, y1 = -1.0e9f;
	for (int corner = 0; corner < 4; ++corner) {
		float const sx = left + ((corner & 1) ? float(r.Width) : 0.0f) - float(point.X);
		float const sy = top + ((corner & 2) ? float(r.Height) : 0.0f) - float(point.Y);
		float mx = 0.0f, my = 0.0f;
		TunnelRoof::Screen_To_Map(sx, sy, from, float(level), mx, my);
		x0 = std::min(x0, ax + mx);
		x1 = std::max(x1, ax + mx);
		y0 = std::min(y0, ay + my);
		y1 = std::max(y1, ay + my);
	}
	float const span_x = std::max(x1 - x0, 0.25f);
	float const span_y = std::max(y1 - y0, 0.25f);
	float deficits[TunnelRoof::GRID * TunnelRoof::GRID];
	float most = 0.0f;
	float const z = float(level * LEVEL_LEPTON_H);
	for (int j = 0; j < TunnelRoof::GRID; ++j) {
		for (int i = 0; i < TunnelRoof::GRID; ++i) {
			float const cx = x0 + span_x * float(i) / float(TunnelRoof::GRID - 1);
			float const cy = y0 + span_y * float(j) / float(TunnelRoof::GRID - 1);
			float const d = Gpu_Sun_Ground_Deficit(cx, cy, z);
			deficits[j * TunnelRoof::GRID + i] = d;
			most = std::max(most, d);
		}
	}
	int const ground_class = Plateau_Class(x0, y0, x1, y1, level);
	int const slot = GpuSprite_Add_Roof(deficits, lines, x0, y0, float(TunnelRoof::GRID - 1) / span_x, float(TunnelRoof::GRID - 1) / span_y);
	if (slot < 0) {
		return;
	}
	if (First_Sight(int(anchor.X), int(anchor.Y))) {
		DebugString("[TunRoof] %s at %d,%d level %d plateau %d class %d slot %d box %.2f,%.2f..%.2f,%.2f sun %.3f\n",
			anim.Class->Name(), int(anchor.X), int(anchor.Y), anchor_level, level, ground_class, slot, x0, y0, x1, y1, most);
	}
	convert = base;
	GpuSprite_Set_Roof(TunnelRoof::Pack_Code(slot, level, ground_class));
	Applied = true;
}


TunnelRoofGpuScope::~TunnelRoofGpuScope()
{
	if (Applied) {
		GpuSprite_Set_Roof(0.0f);
	}
}
