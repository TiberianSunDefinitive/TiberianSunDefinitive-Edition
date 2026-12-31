/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cstring>

/*
 * The rules of the light a structure's own pictures give (structlights.cpp), kept free of engine types so the tests can run them. Render-only.
 */

/*
 * The light one frame of a lit panel or sign throws: its texels' colours, each by how much light it gives and more by a clear colour than
 * by white, and the middle of it. DX/DY as the caller counts them.
 */
struct PanelLight
{
	float Red = 0.0f;
	float Green = 0.0f;
	float Blue = 0.0f;
	float Sum = 0.0f;		// How much light the frame gives.
	float X = 0.0f;
	float Y = 0.0f;

	void Add(int dx, int dy, int r, int g, int b, int emissive, int alpha)
	{
		if (emissive < 32 || alpha < 96) {
			return;
		}
		float const top = float(std::max({ r, g, b, 1 }));
		float const clear = (top - float(std::min({ r, g, b }))) / top;
		float const give = float(emissive) / 255.0f * top / 255.0f;
		float const share = give * (0.35f + 0.65f * clear);
		Red += share * float(r) / top;
		Green += share * float(g) / top;
		Blue += share * float(b) / top;
		Sum += give;
		X += give * float(dx);
		Y += give * float(dy);
	}

	void Add(PanelLight const & o, float share = 1.0f)
	{
		Red += o.Red * share;
		Green += o.Green * share;
		Blue += o.Blue * share;
		Sum += o.Sum * share;
		X += o.X * share;
		Y += o.Y * share;
	}

	// The colour with its brightest channel at 1. False when nothing shines.
	bool Colour(float (&rgb)[3]) const
	{
		float const top = std::max({ Red, Green, Blue });
		if (top <= 0.0f || Sum <= 0.0f) {
			return(false);
		}
		rgb[0] = Red / top;
		rgb[1] = Green / top;
		rgb[2] = Blue / top;
		return(true);
	}

	void Place(float & dx, float & dy) const
	{
		dx = (Sum > 0.0f) ? X / Sum : 0.0f;
		dy = (Sum > 0.0f) ? Y / Sum : 0.0f;
	}
};

/*
 * The colour a panel throws at this moment: that of the picture it shows, cross-faded with the next one as the picture itself is, reached
 * within PANEL_COLOUR_SECONDS, so a sign that steps does not make the wall flash. held (the last picture's) is kept when nothing shines.
 */
constexpr float PANEL_COLOUR_SECONDS = 0.07f;

inline void Panel_Colour_Step(PanelLight const & now, PanelLight const * next, float mix, float approach, float (&held)[3])
{
	PanelLight sum;
	sum.Add(now, next != nullptr ? 1.0f - mix : 1.0f);
	if (next != nullptr) {
		sum.Add(*next, mix);
	}
	float to[3];
	if (sum.Colour(to)) {
		for (int i = 0; i < 3; i++) {
			held[i] += (to[i] - held[i]) * std::clamp(approach, 0.0f, 1.0f);
		}
	}
}

/*
 * The exceptions (structlight_overrides.h). Structure_Is_Crash_Asset: a crash or wreck object, which throws no lamp flares or lights.
 * Structure_Has_No_Streak: a gate or solar panel, which keeps its lamps but throws no lens streak.
 */
struct StructureGroundLightShare
{
	char const * Anim;
	float Share;
};

struct StructureLampTint
{
	char const * Anim;
	float Red;
	float Green;
	float Blue;
};

#include "structlight_overrides.h"

// The listed lamp colour of an animation (StructureLampTints), or nullptr when the art's colour stands.
inline StructureLampTint const * Structure_Lamp_Tint(char const * anim_name)
{
	if (anim_name == nullptr) {
		return(nullptr);
	}
	for (StructureLampTint const & t : StructureLampTints) {
		if (_strnicmp(anim_name, t.Anim, std::strlen(t.Anim)) == 0) {
			return(&t);
		}
	}
	return(nullptr);
}

inline bool Structure_Anim_Is_Glint(char const * anim_name)
{
	if (anim_name == nullptr) {
		return(false);
	}
	for (char const * n : StructureGlintAnims) {
		if (_stricmp(n, anim_name) == 0) {
			return(true);
		}
	}
	return(false);
}

/*
 * A lit board on the wall of a Tokyo station (StructureBoardAnims, '#' any digit): a panel like the signs whose type says NeonFlicker or
 * ScreenNoise, but without their flicker. The name may end in the D of the damaged picture.
 */
inline bool Structure_Anim_Is_Board(char const * anim_name)
{
	if (anim_name == nullptr) {
		return(false);
	}
	for (char const * n : StructureBoardAnims) {
		char const * at = anim_name;
		for (; *n != '\0' && (*n == '#' ? (*at >= '0' && *at <= '9') : ((*at | 32) == (*n | 32))); n++, at++) {
		}
		if (*n == '\0' && (*at == '\0' || ((*at | 32) == 'd' && at[1] == '\0'))) {
			return(true);
		}
	}
	return(false);
}

// A flag or banner (StructureFlagAnims): cloth, not a light fixture, so it throws no lamp flares or lights.
inline bool Structure_Anim_Is_Flag(char const * anim_name)
{
	if (anim_name == nullptr) {
		return(false);
	}
	for (char const * n : StructureFlagAnims) {
		if (_strnicmp(anim_name, n, std::strlen(n)) == 0) {
			return(true);
		}
	}
	return(false);
}

// An animation whose lamps throw no ground or body light (StructureNoGroundLightAnims): the refinery's top lights keep their flares only.
inline bool Structure_Anim_Has_No_Ground_Light(char const * anim_name)
{
	if (anim_name == nullptr) {
		return(false);
	}
	for (char const * n : StructureNoGroundLightAnims) {
		if (_strnicmp(anim_name, n, std::strlen(n)) == 0) {
			return(true);
		}
	}
	return(false);
}

// The share of their ground light an animation's lamps keep as one steady light (StructureGroundLightShares), 1 for every other.
inline float Structure_Anim_Ground_Light_Share(char const * anim_name)
{
	if (anim_name == nullptr) {
		return(1.0f);
	}
	for (StructureGroundLightShare const & s : StructureGroundLightShares) {
		if (_strnicmp(anim_name, s.Anim, std::strlen(s.Anim)) == 0) {
			return(s.Share);
		}
	}
	return(1.0f);
}

inline bool Structure_Name_Has_Word(char const * name, char const * word)
{
	size_t const len = std::strlen(word);
	for (char const * at = name; *at != '\0'; at++) {
		if (_strnicmp(at, word, len) == 0) {
			return(true);
		}
	}
	return(false);
}

// A structure that keeps its lamps but throws no lens streak (StructureNoStreaks): the gates and the solar panels.
inline bool Structure_Has_No_Streak(char const * ini_name, char const * art_name)
{
	char const * const names[2] = { ini_name, art_name };
	for (char const * name : names) {
		if (name == nullptr || name[0] == '\0') {
			continue;
		}
		for (char const * n : StructureNoStreaks) {
			if (_stricmp(n, name) == 0) {
				return(true);
			}
		}
	}
	return(false);
}

inline bool Structure_Is_Crash_Asset(char const * ini_name, char const * art_name)
{
	char const * const names[2] = { ini_name, art_name };
	for (char const * name : names) {
		if (name == nullptr || name[0] == '\0') {
			continue;
		}
		for (char const * c : StructureCrashAssets) {
			if (_stricmp(c, name) == 0) {
				return(true);
			}
		}
		for (char const * w : StructureCrashWords) {
			if (Structure_Name_Has_Word(name, w)) {
				return(true);
			}
		}
	}
	return(false);
}
