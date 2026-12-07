/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// HD unit indicators: the health bars, pips, rank and medic marks, status icons, labels and
// selection brackets drawn over units and structures, drawn at the display's own resolution
// through the GPU overlay layer in the look of the vector pointers (vcursor.cpp): a near black
// outline, light-to-dark fills and saturated colours. Positions are tactical window pixels, as
// the object draw hooks receive them. Line weight, icon size and text size follow the display
// height; lengths and anchors stay where the stock art puts them. Presentation only.

#pragma once

#include "point.h"

enum UnitIndPipType {
	UNITIND_PIP_EMPTY,
	UNITIND_PIP_GREEN,
	UNITIND_PIP_YELLOW,
	UNITIND_PIP_WHITE,
	UNITIND_PIP_RED,
	UNITIND_PIP_BLUE,
	UNITIND_PIP_AMMO
};

enum UnitIndRankType {
	UNITIND_RANK_VETERAN = 1,
	UNITIND_RANK_ELITE,
	UNITIND_RANK_DUMBASS
};

/// Are the HD indicators drawn? True with the option on and the GPU overlay layer in use; otherwise callers draw the stock art.
bool UnitInd_Active(void);

/// Pixels per design unit for the current display.
float UnitInd_Scale(void);

/// Sets the object whose indicators draw next: the bar and pips take its opacity (OPACITY_IDLE unless selected, hovered or newly hit, eased on the render clock). Pair with UnitInd_End_Object; calls outside a pair draw at full opacity.
void UnitInd_Begin_Object(void const * owner, bool selected, bool hovered);
void UnitInd_End_Object(void);

/// A unit's or infantryman's bar filled to its health, on the bar box of the stock select frame drawn at center (UnitIndLogic::Unit_Bar_Rect). Thickness is the fill height in design units. The owner keys the smoothing and damage flash.
void UnitInd_Health_Bar(void const * owner, Point2D const & center, bool infantry, float ratio, float yellow, float red, float thickness);

/// The structure bar: a row of count isometric blocks (lit top, shaded sides), the first centred on first and each next one block step down and to the left (-4, +2), filled to the object's health. Used for structures, deployed vehicles and core defenders.
void UnitInd_Block_Bar(void const * owner, Point2D const & first, int count, float ratio, float yellow, float red);

void UnitInd_Pip(Point2D const & center, int kind);
void UnitInd_Rank(Point2D const & center, int rank);
void UnitInd_Medic(Point2D const & center, float alpha);
void UnitInd_Wrench(Point2D const & center, unsigned render_ms, bool tech);
float UnitInd_World_Pixel(void);
/// Bench only: the wrench in its seven colour steps, on dark plates from a screen point.
void UnitInd_Status_Sheet(Point2D const & origin);

/// Draws outlined text in the HUD font. Align 0 is left, 1 centred on the point (the middle of the line). Returns false if the text could not be made, when the caller draws the stock text.
bool UnitInd_Text(Point2D const & at, char const * text, unsigned rgb, float size, int align);

/// Draws the ends of one edge of a selection box (both ends of it if double). The points are tactical window pixels.
/// When z0, z1 > 0 (world-pass depth units), ticks test against _RtWorldDepth so rear edges hide behind structures.
void UnitInd_Bracket(Point2D const & a, Point2D const & b, bool dbl, unsigned rgb, float alpha, float z0 = 0.0f, float z1 = 0.0f);
