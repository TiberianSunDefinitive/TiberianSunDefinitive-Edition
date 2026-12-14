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
 * The exceptions to the structure light detector (structlightrules.h, docs/structure_lights.md). Everything else is
 * found from the art: lamp-block and white pixels, and house colour pixels that flash over an animation's loop.
 * Every entry names a case the detector cannot decide from pixels. Measured with tools/lightscan/structure_light_survey.py.
 */

/*
 * Overlay animations lit in house colour ramp steps that never reach the flash test's bright end (the ramp is all
 * dark steps): the animation type name and the darkest ramp index (16 brightest .. 31 darkest) that counts as light.
 */
static StructureGlowOverlay const StructureGlowOverlays[] = {
	{ "NTPYRA_A", 31 },		// Nod Pyramid: chevrons pulsing on dark ramp steps only (25..31).
	{ "NTPYRA_AD", 31 },
};

/*
 * Overlay animations whose house colour pixels change frame to frame but are paint, shading or machinery, not a light:
 * the flash test is not applied to them (white and lamp block pixels still count).
 */
static char const * const StructureNoFlashOverlays[] = {
	"GADEPT_C1",		// Service Depot machinery in house colour.
	"GADEPT_C2",
	"GADEPT_D",			// Service Depot repair pad: the red rim of the oval.
	"GADEPT_DD",
	"GATECH_A",			// GDI Tech Center dome: shimmering red glass paint.
	"GATECH_AD",
	"GAPILE_CD",		// Damaged Barracks: red burn noise.
	"GACNST_D",			// Construction Yard production crane, painted house colour.
};

/*
 * Overlay animations whose bright pixels are glints on a turning or shaded surface, not lights (the Nod Radar dish: its
 * highlight wanders from 1 to 44 lit pixels as the dish turns). They throw no lamp flares or lights.
 */
static char const * const StructureGlintAnims[] = {
	"NARADR_A",
	"NARADR_AD",
};

/*
 * Flags and banners: cloth whose white or bright pixels the detector reads as lamps (the Civilian Armory's white flag
 * took a flare and a lamp light on the cloth, owner picture 10, wave 2100). They are not light fixtures: no lamp
 * flares or lights. Every structure overlay was checked with tools/lightscan (flag_sheet.py of light-2104): the GDI
 * Barracks flag GAPILE_C has no lamp pixels, so this is the only one. Matched on the start of the animation type name.
 */
static char const * const StructureFlagAnims[] = {
	"CAARMR_A",
};

/*
 * Animations whose lamps keep their flares and halos but throw no light on the ground or the building body: the
 * refinery's blinking top lights (NAREFN_C, and its damaged variant) lit the bay pad in front of the ramp as a spotlight.
 * Matched on the start of the animation type name.
 */
static char const * const StructureNoGroundLightAnims[] = {
	"NAREFN_C",
	"GASPOT_A",		// Light tower: the three marker lamps under its head stand 430 leptons up; their light was thrown from the foot instead, a yellow patch on the ground cut by the tower's own body.
	"GAWEAP_A",		// GDI War Factory: the white and red chase lights run along the roof ridge at the back of the footprint; their light was thrown from the footprint's front edge, a pale patch on one end of the pad cut by the body.
	"GAWEAP_B",
	"NAWEAP_A",		// Nod War Factory: roof production blink lights stay on the roof only, without lighting ground or tunnels.
	"NTWEAP_A",
};

/*
 * Animations whose lamps light the ground with one steady light (the lamps still blink), at this share of what all of
 * them lit at once threw. Matched on the start of the animation type name. The Hand of Nod's antenna (NAHAND_B, two
 * lamps in one column): both pools fell on one spot at the antenna's foot, so the ground took the light twice and it
 * switched on and off under the lower lamp, which then flickered more than the top one.
 */
static StructureGroundLightShare const StructureGroundLightShares[] = {
	{ "NAHAND_B", 0.5f },
};

/*
 * Tower and door lights whose lamp block step reads as a different colour from the art's own lamp pixel: the colour
 * their flares and lights take instead (the owner's colour plays no part). Matched on the start of the animation type
 * name, so the damaged variant (_AD) takes the same colour.
 */
static StructureLampTint const StructureLampTints[] = {
	{ "GAPOWR_A", 1.0f, 0.93f, 0.66f },		// GDI Power Plant tower: pale yellow.
	{ "NAPOWR_A", 1.0f, 1.0f, 1.0f },
	{ "NAAPWR_A", 1.0f, 1.0f, 1.0f },
	{ "GAWEAP_A", 1.0f, 1.0f, 1.0f },
};

/*
 * Crash and wreck objects: their glowing parts stay emissive but they throw no lamp flares, lens glows, streaks or
 * lamp lights. Matched by building type name (IniName) or art name (Graphic_Name), case blind, whole name; the words
 * in StructureCrashWords also match anywhere in either name.
 */
static char const * const StructureCrashAssets[] = {
	"CACRSH01", "CACRSH02", "CACRSH03", "CACRSH04", "CACRSH05",		// Crash sites.
	"UFO",			// Crashed Scrin ship.
	"C_KODIAK",		// Crashed Kodiak (Firestorm).
	"GAKODK",		// The downed GDI Kodiak.
};
static char const * const StructureCrashWords[] = { "CRASH", "CRSH", "WRECK", "HULK", "DEBRIS" };

/*
 * Structures that keep their lamp lights, flares and glow but get no horizontal lens streak: the gates (GDI and Nod,
 * both facings: GAGATE_A/B, NAGATE_A/B) and the civilian solar panels (CA0018 to CA0021, all named "Solar Panel").
 * Matched like the crash assets, by building type name or art name, case blind, whole name.
 */
static char const * const StructureNoStreaks[] = {
	"GAGATE_A", "GAGATE_B", "NAGATE_A", "NAGATE_B",		// Gates.
	"CA0018", "CA0019", "CA0020", "CA0021",		// Solar panels.
};
