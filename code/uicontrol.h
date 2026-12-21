/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/


#pragma once

#include "loadscreen.h"
#include "point.h"
#include "rgb.h"
#include "rtti.hh"
#include "sideuicolors.h"
#include "stimer.h"

#include <string>
#include <vector>

class CCINIClass;
class ColorScheme;


/*
 * How one kind of order line is drawn: dashed or solid, single or doubled, and whether a
 * shadow is laid below it.
 */
struct UILineStyleType
{
	bool IsDashed = false;
	bool IsThick = false;
	bool IsDropShadow = false;
	RGBClass Color;
	RGBClass DropShadowColor;
};


struct UIBandBoxStyleType
{
	bool IsDropShadow = false;
	bool IsThick = false;
	bool HasColor = false;
	RGBClass Color;
	RGBClass DropShadowColor;
	int TintTransparency = 0;
	RGBClass TintColorDark;
	RGBClass TintColorLight;
};


/*
 * The presentation settings UI.INI carries. Every value has a default, so the file is
 * optional and may name only what it changes.
 */
class UIControlsClass
{
	public:
		bool Read_INI(CCINIClass const & ini);
		bool Read_INI_File(char const * filename, bool reset);

		UILineStyleType Movement_Line_Style(void) const;
		UILineStyleType Target_Line_Style(void) const;
		UILineStyleType Target_Laser_Style(void) const;
		UILineStyleType Navigation_Queue_Line_Style(void) const;
		UIBandBoxStyleType Band_Box_Style(void) const;
		Point2D Group_Number_Offset(RTTIType rtti, bool has_pips) const;
		Point2D Special_Pip_Offset(RTTIType rtti) const;
		Point2D Veterancy_Pip_Offset(RTTIType rtti) const;

		void Apply_Side_Colors(char const * side_name);
		void Clear_Side_Overrides(void);
		void Release_Color_Scheme_References(void) const;
		ColorScheme * Resolve_UI_Scheme(ColorScheme * fallback) const;
		ColorScheme * Resolve_ToolTip_Scheme(void) const;
		RGBClass ToolTip_Border_Color(void) const;
		RGBClass ToolTip_Background_Color(void) const;
		bool Has_Hover_Highlight_Color(void) const;
		RGBClass Hover_Highlight_Color(void) const;

		bool IsAlwaysShowActionLines = false;

		bool IsMovementLineDashed = false;
		bool IsMovementLineDropShadow = false;
		bool IsMovementLineThick = false;
		RGBClass MovementLineColor = RGBClass(0, 170, 0);
		RGBClass MovementLineDropShadowColor = RGBClass(0, 0, 0);

		bool IsTargetLineDashed = false;
		bool IsTargetLineDropShadow = false;
		bool IsTargetLineThick = false;
		RGBClass TargetLineColor = RGBClass(173, 0, 0);
		RGBClass TargetLineDropShadowColor = RGBClass(0, 0, 0);

		bool IsTargetLaserDashed = true;
		bool IsTargetLaserDropShadow = false;
		bool IsTargetLaserThick = false;
		RGBClass TargetLaserColor = RGBClass(173, 0, 0);
		RGBClass TargetLaserDropShadowColor = RGBClass(0, 0, 0);
		int TargetLaserTime = TICKS_PER_SECOND;

		bool IsShowNavComQueueLines = true;
		bool IsNavComQueueLineDashed = false;
		bool IsNavComQueueLineDropShadow = false;
		bool IsNavComQueueLineThick = false;
		RGBClass NavComQueueLineColor = RGBClass(74, 77, 255);
		RGBClass NavComQueueLineDropShadowColor = RGBClass(0, 0, 0);

		bool IsBandBoxDropShadow = false;
		bool IsBandBoxThick = false;
		bool HasBandBoxColor = false;
		RGBClass BandBoxColor = RGBClass(255, 255, 255);
		RGBClass BandBoxDropShadowColor = RGBClass(0, 0, 0);
		int BandBoxTintTransparency = 0;
		RGBClass BandBoxTintColorDark = RGBClass(0, 0, 0);
		RGBClass BandBoxTintColorLight = RGBClass(255, 255, 255);

		bool IsTextLabelOutline = true;
		int TextLabelBackgroundTransparency = 0;

		Point2D UnitGroupNumberOffset = Point2D(-4, -4);
		Point2D UnitWithPipGroupNumberOffset = Point2D(-4, -8);
		Point2D UnitSpecialPipOffset = Point2D(0, -8);
		Point2D UnitVeterancyPipOffset = Point2D(10, 6);

		Point2D InfantryGroupNumberOffset = Point2D(-4, -4);
		Point2D InfantryWithPipGroupNumberOffset = Point2D(-4, -8);
		Point2D InfantrySpecialPipOffset = Point2D(0, -8);
		Point2D InfantryVeterancyPipOffset = Point2D(5, 2);

		Point2D BuildingGroupNumberOffset = Point2D(-4, -4);
		Point2D BuildingWithPipGroupNumberOffset = Point2D(-4, -8);
		Point2D BuildingSpecialPipOffset = Point2D(0, -8);
		Point2D BuildingVeterancyPipOffset = Point2D(10, 6);

		Point2D AircraftGroupNumberOffset = Point2D(-4, -4);
		Point2D AircraftWithPipGroupNumberOffset = Point2D(-4, -8);
		Point2D AircraftSpecialPipOffset = Point2D(0, -8);
		Point2D AircraftVeterancyPipOffset = Point2D(10, 6);

		std::vector<LoadScreen::Entry> LoadingScreens;

		SideUIColors::ColorSet BaseColors;
		SideUIColors::ColorSet ActiveColors;
		std::vector<SideUIColors::SideOverride> SideColorOverrides;
		std::string ActiveSideName;

	private:
		mutable bool CachedSchemesValid = false;
		mutable ColorScheme * CachedUIScheme = nullptr;
		mutable ColorScheme * CachedToolTipScheme = nullptr;
};
