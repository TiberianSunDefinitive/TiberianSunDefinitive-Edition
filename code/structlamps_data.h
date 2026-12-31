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
 * Lamps placed by hand on structure art whose pixels carry no lit palette entries, so the art scan of
 * structlights.cpp finds none (docs/structure_lights.md). DX and DY are screen pixels from the shape's centre, as
 * StructureLamp. The lamp is thrown on body frames Frame0 .. Frame1 only. Every entry is a first guess from the art
 * to be tuned in game. The Obelisk of Light and the Nod Pyramid had lamps here until their blinking overlays (NAOBEL_A, NTPYRA_A) were
 * read as lights (the flash test of structlightrules.h); they are not placed twice.
 */
struct StructurePlacedLamp
{
	char const * Image;
	short DX;
	short DY;
	float Red;
	float Green;
	float Blue;
	float Weight;
	short Frame0;
	short Frame1;
	float House;		// 0..1: the share of its colour that is the owner's.
};

static StructurePlacedLamp const StructurePlacedLamps[] = {
	{ "NATUNL", 0, 8, 1.0f, 0.33f, 0.10f, 0.85f, 0, 1, 0.0f },
	{ "NATUNL", -49, 22, 1.0f, 0.12f, 0.06f, 0.5f, 0, 1, 0.0f },
	{ "NATUNL", -2, 45, 1.0f, 0.12f, 0.06f, 0.5f, 0, 1, 0.0f },
	{ "NAPULS", -8, 16, 1.0f, 0.15f, 0.10f, 0.8f, 0, 1 },		// EMP Cannon: red crater dome.
	{ "NASAM", -5, 16, 1.0f, 0.15f, 0.10f, 0.6f, 0, 1 },		// SAM Site: red rim of the hatch.
	{ "NAGATE_A", 20, 19, 1.0f, 0.15f, 0.10f, 0.6f, 0, 0 },	// Nod gate, closed: red emblem.
	{ "NAGATE_A", -8, 12, 1.0f, 0.22f, 0.12f, 0.5f, 0, 14 },	// Nod gate: left post warning lamp.
	{ "NAGATE_A", 52, 36, 1.0f, 0.22f, 0.12f, 0.5f, 0, 14 },	// Nod gate: right post warning lamp.
	{ "NAGATE_B", -20, 17, 1.0f, 0.15f, 0.10f, 0.6f, 0, 0 },	// Nod gate, closed: red emblem.
	{ "NAGATE_B", -52, 36, 1.0f, 0.22f, 0.12f, 0.5f, 0, 14 },	// Nod gate: left post warning lamp.
	{ "NAGATE_B", 8, 12, 1.0f, 0.22f, 0.12f, 0.5f, 0, 14 },		// Nod gate: right post warning lamp.
	{ "NALASR", -6, 3, 1.0f, 0.15f, 0.10f, 0.7f, 0, 1 },		// Nod Laser Turret: red optic emitter.
	{ "NALASR", -2, 11, 1.0f, 0.18f, 0.12f, 0.45f, 0, 1 },		// Nod Laser Turret: base status lamp.
	{ "NARADR", -15, 21, 1.0f, 0.96f, 0.84f, 0.55f, 0, 1 },
	{ "NARADR", -7, 25, 1.0f, 0.96f, 0.84f, 0.55f, 0, 1 },
	{ "GARADR", 2, -16, 1.0f, 0.74f, 0.30f, 0.5f, 0, 1 },		// GDI Radar: dish mast beacon.
	{ "GARADR", -14, 16, 1.0f, 0.68f, 0.25f, 0.55f, 0, 1 },		// GDI Radar: left console bay.
	{ "GARADR", 14, 18, 1.0f, 0.68f, 0.25f, 0.55f, 0, 1 },		// GDI Radar: right console bay.
	{ "GAAIRS", 60, -18, 1.0f, 0.78f, 0.42f, 0.75f, 0, 1 },		// GDI 10x5 Airfield: control tower cab.
	{ "GAAIRS", -42, 48, 1.0f, 0.72f, 0.32f, 0.55f, 0, 1 },		// GDI 10x5 Airfield: west apron marker.
	{ "GAAIRS", 0, 72, 1.0f, 0.75f, 0.35f, 0.55f, 0, 1 },		// GDI 10x5 Airfield: runway center marker.
	{ "GAAIRS", 72, 48, 1.0f, 0.72f, 0.32f, 0.55f, 0, 1 },		// GDI 10x5 Airfield: east apron marker.
	{ "NAAIRS", -56, -24, 1.0f, 0.24f, 0.14f, 0.75f, 0, 1 },	// Nod 10x5 Airstrip: command spire.
	{ "NAAIRS", 88, 22, 1.0f, 0.20f, 0.12f, 0.58f, 0, 1 },		// Nod 10x5 Airstrip: east capacitor bank.
	{ "NAAIRS", -10, 68, 1.0f, 0.18f, 0.10f, 0.55f, 0, 1 },		// Nod 10x5 Airstrip: induction rail center.
	{ "NAAIRS", 52, 68, 1.0f, 0.18f, 0.10f, 0.55f, 0, 1 },		// Nod 10x5 Airstrip: induction rail east.
	{ "GAAIRC", 22, -9, 1.0f, 0.78f, 0.42f, 0.78f, 0, 1 },		// GDI Heliport: control tower cab windows.
	{ "GAAIRC", 34, 16, 1.0f, 0.78f, 0.42f, 0.46f, 0, 1 },		// GDI Heliport: observation dome visor.
	{ "GAAIRC", -17, 25, 0.76f, 0.90f, 1.0f, 0.62f, 0, 1 },		// GDI Heliport: NW pad tactical strobe pool.
	{ "GAAIRC", 36, 52, 0.76f, 0.90f, 1.0f, 0.62f, 0, 1 },		// GDI Heliport: NE pad tactical strobe pool.
	{ "GAAIRC", -56, 45, 0.76f, 0.90f, 1.0f, 0.62f, 0, 1 },		// GDI Heliport: SW pad tactical strobe pool.
	{ "GAAIRC", -3, 71, 0.76f, 0.90f, 1.0f, 0.62f, 0, 1 },		// GDI Heliport: SE pad tactical strobe pool.
	{ "NAAIRC", 26, 2, 1.0f, 0.86f, 0.78f, 0.36f, 0, 1, 0.65f },		// Nod Heliport: stealth ATC visor & brow floodlights.
	{ "NAAIRC", -4, 48, 1.0f, 0.90f, 0.72f, 0.42f, 0, 1, 0.0f },		// Nod Heliport: central corridor chase strobe pool.
	{ "NAAIRC", -17, 25, 1.0f, 0.94f, 0.90f, 0.72f, 0, 1, 0.90f },		// Nod Heliport: NW house-colored launch-well ring glow.
	{ "NAAIRC", 36, 52, 1.0f, 0.94f, 0.90f, 0.72f, 0, 1, 0.90f },		// Nod Heliport: NE house-colored launch-well ring glow.
	{ "NAAIRC", -56, 45, 1.0f, 0.94f, 0.90f, 0.72f, 0, 1, 0.90f },		// Nod Heliport: SW house-colored launch-well ring glow.
	{ "NAAIRC", -3, 71, 1.0f, 0.94f, 0.90f, 0.72f, 0, 1, 0.90f },		// Nod Heliport: SE house-colored launch-well ring glow.
	{ "GADROP", -14, -4, 1.0f, 0.80f, 0.45f, 0.7f, 0, 1 },		// Dropship Bay: gantry tower light.
	{ "GADROP", -32, 26, 1.0f, 0.84f, 0.50f, 0.6f, 0, 1 },		// Dropship Bay: left pad beacon.
	{ "GADROP", 34, 24, 1.0f, 0.84f, 0.50f, 0.6f, 0, 1 },		// Dropship Bay: right pad beacon.
	// Nod War Factory: the three red oval vents on the roof. Their flash (NAWEAP_A, a production animation) is not an animation of
	// the game, so what the art shows is the steady red of the vents: a steady glow, in the owner's colour.
	// They glow on the roof only (no light on the ground, tactical.cpp), at the strength of the other structure lamps.
	{ "NAWEAP", -6, 21, 1.0f, 0.85f, 0.80f, 0.6f, 0, 1, 0.7f },
	{ "NAWEAP", 7, 16, 1.0f, 0.85f, 0.80f, 0.6f, 0, 1, 0.7f },
	{ "NAWEAP", 20, 10, 1.0f, 0.85f, 0.80f, 0.6f, 0, 1, 0.7f },
	{ "NTWEAP", -6, 21, 1.0f, 0.85f, 0.80f, 0.6f, 0, 1, 0.7f },
	{ "NTWEAP", 7, 16, 1.0f, 0.85f, 0.80f, 0.6f, 0, 1, 0.7f },
	{ "NTWEAP", 20, 10, 1.0f, 0.85f, 0.80f, 0.6f, 0, 1, 0.7f },
};
