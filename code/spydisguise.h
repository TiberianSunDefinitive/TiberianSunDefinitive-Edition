/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#ifndef SPYDISGUISE_PURE_ONLY
#include "globals.h"
#include "observerview.h"
#endif

// Disguise visibility rules for spy infantry: the viewing house and its allies (and an observer
// not watching a specific house) see the real image, name, and radar colour.
namespace SpyDisguise
{
	inline bool Show_Disguise(
		bool is_disguised,
		bool spectating,
		bool owned_by_player,
		bool has_viewer,
		bool has_owner,
		bool viewer_allied)
	{
		if (!is_disguised) {
			return(false);
		}
		if (!spectating && owned_by_player) {
			return(false);
		}
		if (!has_viewer || !has_owner) {
			return(false);
		}
		return(!viewer_allied);
	}
}

#ifndef SPYDISGUISE_PURE_ONLY
inline HouseClass * Disguise_Viewer_House(void)
{
	if (Observer_View_Spectating()) {
		return(Observer_View_House());
	}
	return(PlayerPtr);
}
#endif
