/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace PlacementGate {

inline bool Point_In_Rect(int x, int y, int rx, int ry, int rw, int rh)
{
	return(rw > 0 && rh > 0 && x >= rx && x < rx + rw && y >= ry && y < ry + rh);
}

inline bool Should_Reject_Screen_Release(bool has_pending, int x, int y, int rx, int ry, int rw, int rh)
{
	return(has_pending && !Point_In_Rect(x, y, rx, ry, rw, rh));
}

inline bool Can_Emit_Place_Event(bool proximity_at_release, bool upgrade_at_release, bool shroud_at_release)
{
	return((proximity_at_release || upgrade_at_release) && shroud_at_release);
}

}
