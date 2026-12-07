/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pacing rule for optional present skipping; kept standalone so tests can exercise
// screenshot flush behavior without initializing D3D12 or DirectDraw.

#pragma once


constexpr bool Present_Should_Skip(unsigned int elapsed_ms, unsigned int interval_ms, bool every_frame, bool screenshot_pending)
{
	if (screenshot_pending || every_frame) {
		return(false);
	}
	return(elapsed_ms < interval_ms);
}
