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
#include "resourcepips.h"
#include "talk.hh"

#include <cstdint>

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

// What Ring, Arrow and Outline ([Options] UnitIndicatorStyle) know of one unit, soldier or aircraft. The secondary bar shows
// a load (Parts) or a count of slots.
struct UnitIndMark
{
	void const * Owner = nullptr;
	Point2D Ground;					// The ground under its centre, in tactical window pixels.
	Point2D Bar;					// The point its bar box hangs from, lifted over a tall model.
	float TipY = 0.0f;				// Where the arrow's tip stands.
	float RingX = 20.0f;			// Half the ring's width; its height is half of that.
	float GroundDepth = 0.0f;		// The world depth of Ground.
	bool Infantry = false;
	bool Aircraft = false;
	bool Flying = false;
	bool Selected = false;
	bool Hovered = false;
	bool ShowBar = false;
	bool Limpet = false;
	bool Unseen = false;			// Its body is not drawn (underground, in a tunnel), so no line can go round it.
	float Health = 1.0f;
	float Yellow = 0.5f;
	float Red = 0.25f;
	int MaxStrength = 400;
	int Rank = 0;					// UnitIndRankType, 0 none.
	int Group = -1;					// The digit of its control group, -1 none.
	float Stun = 0.0f;				// What is left of a stun and of the Iron Curtain, 0 to 1.
	float Shield = 0.0f;

	static int const SLOTS = 8;		// Most cells the secondary bar is cut into.
	static int const PARTS = ResourcePips::MAX_STORAGE_SLOTS;	// Kinds of Tiberium a hold can carry.
	bool IsLoad = false;			// The secondary bar is a load: Parts are shares of the whole.
	bool IsAmmo = false;
	bool IsCrew = false;
	int SlotCount = 0;
	int SlotMax = 0;
	float Parts[PARTS] = {};
	uint8_t Pips[PARTS] = {};		// UnitIndPipType of each part or slot.
};

/// The look in use (UnitIndLogic::LookType); Classic while the HD indicators are not drawn.
int UnitInd_Look(void);

/// Is this unit one of a few selected, or under the pointer? Then it shows its load, stance and trade.
bool UnitInd_Close_Up(bool selected, bool hovered);

/// Outline: the colour of the line round a selected mobile unit. False when it gets none.
bool UnitInd_Outline_Colour(float health, float red, bool stunned, bool shielded, bool limpet, unsigned & rgb);

/// Ring, Arrow and Outline collect a frame's marks and draw them together, so that they make room for each other.
void UnitInd_Add_Mark(UnitIndMark const & mark);
void UnitInd_Flush_Marks(void);

// Begin before recording each world overlay. Enable only for frames with a post-zoom pass.
// Submit after the zoomed world and before screen UI, using frame-space source and destination.
void UnitInd_Begin_Zoomed(bool enabled);
bool UnitInd_Is_Zoomed(void);
void UnitInd_Submit_Zoomed(uint16_t view, float src_x, float src_y, float zx, float zy,
	int world_x, int world_y, int world_w, int world_h, int dst_x, int dst_y, int dst_w, int dst_h,
	uint16_t depth_idx = 0xffff);

void UnitInd_Select_Box(Point2D const & center, bool infantry, bool powerup, bool limpet);
void UnitInd_Power_Off_Icon(Point2D const & center);
void UnitInd_Repair_Wrench_Icon(Point2D const & center, bool held = false);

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
void UnitInd_Talk_Bubble(Point2D const & tip, TalkType type);
void UnitInd_Wrench(Point2D const & center, unsigned render_ms, bool tech);
float UnitInd_World_Pixel(void);
/// Bench only: the wrench in its seven colour steps, on dark plates from a screen point.
void UnitInd_Status_Sheet(Point2D const & origin);

/// Draws outlined text in the HUD font anchored at tactical pixel `at`, shifted by display-pixel
/// offset (offset_x, offset_y) after zoom projection. Align 0 is left, 1 centred on the point
/// (the middle of the line). Returns false if the text could not be made, when the caller draws the stock text.
bool UnitInd_Text(Point2D const & at, char const * text, unsigned rgb, float size, int align,
	float offset_x = 0.0f, float offset_y = 0.0f);

/// Draws the ends of one edge of a selection box (both ends of it if double). The points are tactical window pixels.
/// When z0, z1 > 0 (world-pass depth units), ticks test against _RtWorldDepth so rear edges hide behind structures.
void UnitInd_Bracket(Point2D const & a, Point2D const & b, bool dbl, unsigned rgb, float alpha, float z0 = 0.0f, float z1 = 0.0f);

/// Draws grounded isometric corner brackets ONLY around the 4 ground footprint corners (north, east, south, west)
/// in tactical window pixels. With per-corner depths (> 0) every edge is tested against _RtWorldDepth, so whatever stands on
/// the ground there covers it.
void UnitInd_Ground_Brackets(Point2D const (&corners)[4], unsigned rgb, float alpha, float const * depths = nullptr);

/// Post-zoom crisp anti-aliased world-space vector line (tactical pixels, half_width in display pixels).
void UnitInd_Line(float x0, float y0, float x1, float y1, float half_width, float r, float g, float b, float a);

/// Plain filled rectangle with hard edges (tactical pixels), drawn after the zoom as the lines are.
void UnitInd_Rect(float x0, float y0, float x1, float y1, float r, float g, float b, float a);

/// Post-zoom crisp anti-aliased display-space vector line anchored to world tactical pixel (ax, ay);
/// endpoint offsets (dx0, dy0)..(dx1, dy1) and half_width stay in display pixels across zoom levels.
void UnitInd_Anchored_Line(float ax, float ay, float dx0, float dy0, float dx1, float dy1,
	float half_width, float r, float g, float b, float a);

/// Post-zoom crisp world-anchored square marker (tactical pixel center cx, cy; half_size in display pixels).
void UnitInd_Marker(float cx, float cy, float half_size, float r, float g, float b, float a);
