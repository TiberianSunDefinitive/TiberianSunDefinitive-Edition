/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace WaterTunnel {

constexpr bool Is_Water_Tunnel_Overlay(bool is_land_tunnel, bool overlay_is_water_tunnel)
{
	return(is_land_tunnel && overlay_is_water_tunnel);
}

constexpr bool Is_Water_Tunnel_Tile(bool is_land_tunnel, bool tile_is_water_tunnel)
{
	return(is_land_tunnel && tile_is_water_tunnel);
}

}
