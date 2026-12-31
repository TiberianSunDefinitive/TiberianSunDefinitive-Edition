/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * The light on the road of a high bridge (presentation only; tests/bridgelight). A map brightens the ground by the level. The cell a head or a
 * pier hangs on may lie at the foot of the bridge or already as high as the road, so its own brightness for bridges is up to four levels too much.
 */
namespace BridgeLight {

// ground, bridge: the cell's light at its own height and levels above it. over: how many levels the cell lies above the foot of the bridge.
inline int At_Road(int ground, int bridge, int over, int levels)
{
	return bridge - (bridge - ground) * over / levels;
}

}
