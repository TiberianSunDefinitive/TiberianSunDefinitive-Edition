/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "hudicon.h"
#include "shelldraw.h"


void Hud_Icon_Draw(ShellCanvasClass & canvas, int icon, float cx, float cy, float scale, unsigned rgb)
{
	if (icon < 0 || icon >= HudIcon::COUNT) {
		icon = HudIcon::FALLBACK;
	}
	for (HudIcon::PartType const & part : HudIcon::Table[icon].Parts) {
		if (part.Path == nullptr) {
			break;
		}
		for (HudIcon::RunType & run : HudIcon::Flatten(part.Path)) {
			int const count = (int)run.XY.size() / 2;
			for (int point = 0; point < count; point++) {
				run.XY[(size_t)point * 2] = cx + run.XY[(size_t)point * 2] * scale;
				run.XY[(size_t)point * 2 + 1] = cy + run.XY[(size_t)point * 2 + 1] * scale;
			}
			if (part.Fill) {
				canvas.Polygon_Any(run.XY.data(), count, rgb);
			}
			canvas.Polyline(run.XY.data(), count, part.Width * scale, rgb, 255, run.Closed, true);
		}
	}
}
