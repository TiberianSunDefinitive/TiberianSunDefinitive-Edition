/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "atmosphere.h"
#include "theater.hh"

/*
 * What sets the theatres apart beside the names of their files (_theater.cpp).
 *
 * Code that only asks whether it is winter compares with THEATER_SNOW. A choice every theatre has to make reads this
 * table instead, so that a theatre added later is one more row and not a hunt for places that know two of them.
 */
struct TheaterTraitsType {
	TheaterType Base;			// The theatre whose files stand in for those this one lacks, THEATER_NONE for none.
	bool IsSnow;				// Winter ground. Trees leave infantry the room their snow entry gives.
	char BuildingLetter;		// The second letter of building art, as in GTPOWR and GAPOWR.
	char UnitPalette[13];
	char ArtPalette[13];		// What art without a file of this theatre's own was painted for: the ground colours of
								// the theatre it builds on.
	char MarbleSuffix[4];		// The file extension of the wire frame tiles.
	float RadarLight;			// How bright the ground's colours are on the radar, and
	float RadarHeightLight;		// how much brighter they get up to the highest ground.
	double RandomMapLight;		// The ambient light of a random map, as a share of what the time of day gives.
	bool IsVeinholes;			// Do random maps grow veinholes when the control file does not say?
	bool IsTileDigest;			// Does the theatre digest cover the ground each tile file stands for (tiledigest.h)?
	bool IsNightLamps;			// Do lamps and glowing plants of the terrain shine by night only (terrainlight.h)?
	bool IsClearGrass;			// Does the theatre's clear tile paint green turf (ground grass shading and blades)?
	Atmosphere::Env Environment;	// The weather and light of a map that names no environment.
	float WaterShallow[3];		// The tint of the water by the banks and
	float WaterDeep[3];			// of open water, both over the lit art, and
	float WaterBed[3];			// the colour of the bed that shows through the shallows.
	float TibGrowthScale;		// Multiplier on ground Tiberium growth (Blue Zone uses a tight desiccated scar).
	bool IsBlueZone;			// Active GDI Blue Zone: proximity-gated tile stages, quarantine blackout, no feral wildlife/veinholes; Riparius/Vinifera spawners regenerate fields.
};

inline constexpr TheaterTraitsType TheaterTraits[THEATER_COUNT] = {
	// Temperate: bluish open water over wet sand.
	{THEATER_NONE,		false,	'T',	"UNITTEM.PAL",	"ISOTEM.PAL",	"MMT",	1.0f,	1.6f,	1.0,	true,	false,	false,	false,	Atmosphere::ENV_TEMPERATE,
		{1.06f, 1.14f, 1.04f},	{0.78f, 0.88f, 1.06f},	{0.40f, 0.36f, 0.25f},	1.0f,	false},
	// Snow: cold grey-blue water over dark gravel.
	{THEATER_NONE,		true,	'A',	"UNITSNO.PAL",	"ISOSNO.PAL",	"MMS",	0.8f,	1.1f,	0.75,	false,	false,	false,	false,	Atmosphere::ENV_TUNDRA,
		{1.02f, 1.08f, 1.08f},	{0.80f, 0.87f, 0.98f},	{0.26f, 0.26f, 0.25f},	1.0f,	false},
	// Pacific Northwest: jade shallows and slate green open water over dark gravel.
	{THEATER_TEMPERATE,	false,	'T',	"UNITPNW.PAL",	"ISOTEM.PAL",	"MMT",	1.0f,	1.6f,	1.0,	true,	true,	true,	false,	Atmosphere::ENV_PACIFICNW,
		{0.90f, 1.16f, 1.02f},	{0.72f, 0.88f, 0.88f},	{0.26f, 0.26f, 0.25f},	1.0f,	false},
	// Tokyo (Autumn Blue Zone): clean harbor/canal cyan-slate water, green turf ClearTile, tight desiccated mineral scar directly under crystals, no veinholes.
	{THEATER_TEMPERATE,	false,	'T',	"UNITTKY.PAL",	"ISOTEM.PAL",	"MMT",	1.0f,	1.6f,	1.0,	false,	true,	true,	true,	Atmosphere::ENV_TOKYO,
		{0.86f, 1.02f, 1.06f},	{0.62f, 0.78f, 0.96f},	{0.28f, 0.30f, 0.32f},	0.42f,	true},
	{THEATER_TEMPERATE,	false,	'T',	"UNITBAD.PAL",	"ISOTEM.PAL",	"MMT",	1.0f,	1.6f,	1.0,	true,	true,	true,	false,	Atmosphere::ENV_BADLANDS,
		{1.12f, 1.03f, 0.86f},	{0.74f, 0.95f, 0.94f},	{0.44f, 0.27f, 0.16f},	1.0f,	false},
};

static_assert(TheaterTraits[THEATER_COUNT - 1].BuildingLetter != '\0', "every theatre needs its row");


/// The traits of a theatre; those of Temperate while no theatre is loaded.
constexpr TheaterTraitsType const & Theater_Traits(TheaterType theater)
{
	return(TheaterTraits[(theater >= THEATER_FIRST && theater < THEATER_COUNT) ? theater : THEATER_TEMPERATE]);
}
