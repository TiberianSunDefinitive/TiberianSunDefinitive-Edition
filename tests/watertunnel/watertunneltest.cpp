/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "watertunnel.h"

#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main()
{
	Check(!WaterTunnel::Is_Water_Tunnel_Overlay(false, false), "non-tunnel without overlay flag is false");
	Check(!WaterTunnel::Is_Water_Tunnel_Overlay(false, true), "non-tunnel with overlay flag is false");
	Check(!WaterTunnel::Is_Water_Tunnel_Overlay(true, false), "tunnel without overlay flag is false");
	Check(WaterTunnel::Is_Water_Tunnel_Overlay(true, true), "tunnel with overlay flag is true");

	Check(!WaterTunnel::Is_Water_Tunnel_Tile(false, false), "non-tunnel without tile flag is false");
	Check(!WaterTunnel::Is_Water_Tunnel_Tile(false, true), "non-tunnel with tile flag is false");
	Check(!WaterTunnel::Is_Water_Tunnel_Tile(true, false), "tunnel without tile flag is false");
	Check(WaterTunnel::Is_Water_Tunnel_Tile(true, true), "tunnel with tile flag is true");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
