/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "uicontrol.h"

#include "bandboxstyle.h"
#include "ccfile.h"
#include "ccini.h"
#include "pipoffsets.h"
#include "scheme.h"
#include "textlabelstyle.h"


namespace {

char const * const INGAME = "Ingame";
char const * const PIPS = "Pips";
char const * const LOADINGSCREENS = "LoadingScreens";

bool Has_Valid_RGB(CCINIClass const & ini, char const * section, char const * entry, RGBClass const & parsed)
{
	if (!ini.Is_Present(section, entry)) {
		return(false);
	}
	RGBClass const alt(static_cast<unsigned char>(parsed.Get_Red() ^ 1), parsed.Get_Green(), parsed.Get_Blue());
	return(ini.Get_RGBClass(section, entry, alt) == parsed);
}

SideUIColors::Rgb To_Side_Rgb(RGBClass const & color)
{
	return SideUIColors::Rgb{
		static_cast<unsigned char>(color.Get_Red()),
		static_cast<unsigned char>(color.Get_Green()),
		static_cast<unsigned char>(color.Get_Blue())
	};
}

RGBClass To_RGBClass(SideUIColors::Rgb const & color)
{
	return RGBClass(color.R, color.G, color.B);
}

void Read_Loading_Screen_Section(CCINIClass const & ini, std::vector<LoadScreen::Entry> & out)
{
	if (!ini.Section_Present(LOADINGSCREENS)) {
		return;
	}
	out.clear();
	int const count = ini.Entry_Count(LOADINGSCREENS);
	char buffer[512];
	for (int i = 0; i < count; ++i) {
		char const * key = ini.Get_Entry(LOADINGSCREENS, i);
		if (key == nullptr) {
			continue;
		}
		buffer[0] = '\0';
		ini.Get_String(LOADINGSCREENS, key, "", buffer, sizeof(buffer));
		LoadScreen::Entry parsed;
		if (LoadScreen::Parse_Entry(buffer, parsed)) {
			out.push_back(std::move(parsed));
		}
	}
}

bool Read_Side_Color_Overrides(CCINIClass const & ini, char const * section, SideUIColors::SideOverride & ov)
{
	ov = SideUIColors::SideOverride{};
	ov.SideName = section;
	bool any = false;
	char scheme_buf[128];

	if (ini.Is_Present(section, "UIColor")) {
		scheme_buf[0] = '\0';
		ini.Get_String(section, "UIColor", "", scheme_buf, sizeof(scheme_buf));
		std::string trimmed = SideUIColors::Trim_Scheme_Name(scheme_buf);
		if (!trimmed.empty()) {
			ov.HasUIScheme = true;
			ov.UIScheme = std::move(trimmed);
			any = true;
		}
	}
	if (ini.Is_Present(section, "ToolTipColor")) {
		scheme_buf[0] = '\0';
		ini.Get_String(section, "ToolTipColor", "", scheme_buf, sizeof(scheme_buf));
		std::string trimmed = SideUIColors::Trim_Scheme_Name(scheme_buf);
		if (!trimmed.empty()) {
			ov.HasToolTipScheme = true;
			ov.ToolTipScheme = std::move(trimmed);
			any = true;
		}
	}
	RGBClass border = ini.Get_RGBClass(section, "ToolTipBorderColor", To_RGBClass(SideUIColors::DEFAULT_TOOLTIP_BORDER));
	if (Has_Valid_RGB(ini, section, "ToolTipBorderColor", border)) {
		ov.HasToolTipBorder = true;
		ov.ToolTipBorder = To_Side_Rgb(border);
		any = true;
	}
	RGBClass bg = ini.Get_RGBClass(section, "ToolTipBackgroundColor", To_RGBClass(SideUIColors::DEFAULT_TOOLTIP_BACKGROUND));
	if (Has_Valid_RGB(ini, section, "ToolTipBackgroundColor", bg)) {
		ov.HasToolTipBackground = true;
		ov.ToolTipBackground = To_Side_Rgb(bg);
		any = true;
	}
	RGBClass hover = ini.Get_RGBClass(section, "HoverHighlightColor", RGBClass(255, 255, 255));
	if (Has_Valid_RGB(ini, section, "HoverHighlightColor", hover)) {
		ov.HasHoverHighlight = true;
		ov.HoverHighlight = To_Side_Rgb(hover);
		any = true;
	}
	return any;
}

}


/// <summary>
/// Reads every value the file names and keeps the current value of any it leaves out.
/// </summary>
bool UIControlsClass::Read_INI(CCINIClass const & ini)
{
	IsAlwaysShowActionLines = ini.Get_Bool(INGAME, "AlwaysShowActionLines", IsAlwaysShowActionLines);

	IsMovementLineDashed = ini.Get_Bool(INGAME, "MovementLineDashed", IsMovementLineDashed);
	IsMovementLineDropShadow = ini.Get_Bool(INGAME, "MovementLineDropShadow", IsMovementLineDropShadow);
	IsMovementLineThick = ini.Get_Bool(INGAME, "MovementLineThick", IsMovementLineThick);
	MovementLineColor = ini.Get_RGBClass(INGAME, "MovementLineColor", MovementLineColor);
	MovementLineDropShadowColor = ini.Get_RGBClass(INGAME, "MovementLineDropShadowColor", MovementLineDropShadowColor);

	IsTargetLineDashed = ini.Get_Bool(INGAME, "TargetLineDashed", IsTargetLineDashed);
	IsTargetLineDropShadow = ini.Get_Bool(INGAME, "TargetLineDropShadow", IsTargetLineDropShadow);
	IsTargetLineThick = ini.Get_Bool(INGAME, "TargetLineThick", IsTargetLineThick);
	TargetLineColor = ini.Get_RGBClass(INGAME, "TargetLineColor", TargetLineColor);
	TargetLineDropShadowColor = ini.Get_RGBClass(INGAME, "TargetLineDropShadowColor", TargetLineDropShadowColor);

	IsTargetLaserDashed = ini.Get_Bool(INGAME, "TargetLaserDashed", IsTargetLaserDashed);
	IsTargetLaserDropShadow = ini.Get_Bool(INGAME, "TargetLaserDropShadow", IsTargetLaserDropShadow);
	IsTargetLaserThick = ini.Get_Bool(INGAME, "TargetLaserThick", IsTargetLaserThick);
	TargetLaserColor = ini.Get_RGBClass(INGAME, "TargetLaserColor", TargetLaserColor);
	TargetLaserDropShadowColor = ini.Get_RGBClass(INGAME, "TargetLaserDropShadowColor", TargetLaserDropShadowColor);
	TargetLaserTime = ini.Get_Int(INGAME, "TargetLaserTime", TargetLaserTime);

	IsShowNavComQueueLines = ini.Get_Bool(INGAME, "ShowNavComQueueLines", IsShowNavComQueueLines);
	IsNavComQueueLineDashed = ini.Get_Bool(INGAME, "NavComQueueLineDashed", IsNavComQueueLineDashed);
	IsNavComQueueLineDropShadow = ini.Get_Bool(INGAME, "NavComQueueLineDropShadow", IsNavComQueueLineDropShadow);
	IsNavComQueueLineThick = ini.Get_Bool(INGAME, "NavComQueueLineThick", IsNavComQueueLineThick);
	NavComQueueLineColor = ini.Get_RGBClass(INGAME, "NavComQueueLineColor", NavComQueueLineColor);
	NavComQueueLineDropShadowColor = ini.Get_RGBClass(INGAME, "NavComQueueLineDropShadowColor", NavComQueueLineDropShadowColor);

	IsBandBoxDropShadow = ini.Get_Bool(INGAME, "BandBoxDropShadow", IsBandBoxDropShadow);
	IsBandBoxThick = ini.Get_Bool(INGAME, "BandBoxThick", IsBandBoxThick);
	BandBoxColor = ini.Get_RGBClass(INGAME, "BandBoxColor", BandBoxColor);
	if (Has_Valid_RGB(ini, INGAME, "BandBoxColor", BandBoxColor)) {
		HasBandBoxColor = true;
	}
	BandBoxDropShadowColor = ini.Get_RGBClass(INGAME, "BandBoxDropShadowColor", BandBoxDropShadowColor);
	BandBoxTintTransparency = BandBoxStyle::Clamp_Transparency(ini.Get_Int(INGAME, "BandBoxTintTransparency", BandBoxTintTransparency));

	char tint_buf[128];
	tint_buf[0] = '\0';
	ini.Get_String(INGAME, "BandBoxTintColors", "", tint_buf, sizeof(tint_buf));
	if (tint_buf[0] != '\0') {
		BandBoxStyle::Rgb dark;
		BandBoxStyle::Rgb light;
		if (BandBoxStyle::Parse_Tint_Colors(tint_buf, dark, light)) {
			BandBoxTintColorDark = RGBClass(dark.R, dark.G, dark.B);
			BandBoxTintColorLight = RGBClass(light.R, light.G, light.B);
		}
	}

	IsTextLabelOutline = ini.Get_Bool(INGAME, "TextLabelOutline", IsTextLabelOutline);
	TextLabelBackgroundTransparency = TextLabelStyle::Clamp_Transparency(ini.Get_Int(INGAME, "TextLabelBackgroundTransparency", TextLabelBackgroundTransparency));

	UnitGroupNumberOffset = ini.Get_Point(PIPS, "UnitGroupNumberOffset", UnitGroupNumberOffset);
	UnitWithPipGroupNumberOffset = ini.Get_Point(PIPS, "UnitWithPipGroupNumberOffset", UnitWithPipGroupNumberOffset);
	UnitSpecialPipOffset = ini.Get_Point(PIPS, "UnitSpecialPipOffset", UnitSpecialPipOffset);
	UnitVeterancyPipOffset = ini.Get_Point(PIPS, "UnitVeterancyPipOffset", UnitVeterancyPipOffset);

	InfantryGroupNumberOffset = ini.Get_Point(PIPS, "InfantryGroupNumberOffset", InfantryGroupNumberOffset);
	InfantryWithPipGroupNumberOffset = ini.Get_Point(PIPS, "InfantryWithPipGroupNumberOffset", InfantryWithPipGroupNumberOffset);
	InfantrySpecialPipOffset = ini.Get_Point(PIPS, "InfantrySpecialPipOffset", InfantrySpecialPipOffset);
	InfantryVeterancyPipOffset = ini.Get_Point(PIPS, "InfantryVeterancyPipOffset", InfantryVeterancyPipOffset);

	BuildingGroupNumberOffset = ini.Get_Point(PIPS, "BuildingGroupNumberOffset", BuildingGroupNumberOffset);
	BuildingWithPipGroupNumberOffset = ini.Get_Point(PIPS, "BuildingWithPipGroupNumberOffset", BuildingWithPipGroupNumberOffset);
	BuildingSpecialPipOffset = ini.Get_Point(PIPS, "BuildingSpecialPipOffset", BuildingSpecialPipOffset);
	BuildingVeterancyPipOffset = ini.Get_Point(PIPS, "BuildingVeterancyPipOffset", BuildingVeterancyPipOffset);

	AircraftGroupNumberOffset = ini.Get_Point(PIPS, "AircraftGroupNumberOffset", AircraftGroupNumberOffset);
	AircraftWithPipGroupNumberOffset = ini.Get_Point(PIPS, "AircraftWithPipGroupNumberOffset", AircraftWithPipGroupNumberOffset);
	AircraftSpecialPipOffset = ini.Get_Point(PIPS, "AircraftSpecialPipOffset", AircraftSpecialPipOffset);
	AircraftVeterancyPipOffset = ini.Get_Point(PIPS, "AircraftVeterancyPipOffset", AircraftVeterancyPipOffset);

	char scheme_buf[128];
	if (ini.Is_Present(INGAME, "UIColor")) {
		scheme_buf[0] = '\0';
		ini.Get_String(INGAME, "UIColor", "", scheme_buf, sizeof(scheme_buf));
		std::string trimmed = SideUIColors::Trim_Scheme_Name(scheme_buf);
		if (!trimmed.empty()) {
			BaseColors.UIScheme = std::move(trimmed);
		}
	}
	if (ini.Is_Present(INGAME, "ToolTipColor")) {
		scheme_buf[0] = '\0';
		ini.Get_String(INGAME, "ToolTipColor", "", scheme_buf, sizeof(scheme_buf));
		std::string trimmed = SideUIColors::Trim_Scheme_Name(scheme_buf);
		if (!trimmed.empty()) {
			BaseColors.ToolTipScheme = std::move(trimmed);
		}
	}
	RGBClass tooltip_border = ini.Get_RGBClass(INGAME, "ToolTipBorderColor", To_RGBClass(BaseColors.ToolTipBorder));
	if (Has_Valid_RGB(ini, INGAME, "ToolTipBorderColor", tooltip_border)) {
		BaseColors.ToolTipBorder = To_Side_Rgb(tooltip_border);
	}
	RGBClass tooltip_bg = ini.Get_RGBClass(INGAME, "ToolTipBackgroundColor", To_RGBClass(BaseColors.ToolTipBackground));
	if (Has_Valid_RGB(ini, INGAME, "ToolTipBackgroundColor", tooltip_bg)) {
		BaseColors.ToolTipBackground = To_Side_Rgb(tooltip_bg);
	}
	RGBClass hover_highlight = ini.Get_RGBClass(INGAME, "HoverHighlightColor", To_RGBClass(BaseColors.HoverHighlight));
	if (Has_Valid_RGB(ini, INGAME, "HoverHighlightColor", hover_highlight)) {
		BaseColors.HasHoverHighlight = true;
		BaseColors.HoverHighlight = To_Side_Rgb(hover_highlight);
	}

	Read_Loading_Screen_Section(ini, LoadingScreens);

	for (auto const & section_ptr : ini.SectionList) {
		if (!section_ptr) {
			continue;
		}
		char const * section_name = section_ptr->Section.c_str();
		if (SideUIColors::Is_Reserved_UI_Section(section_name)) {
			continue;
		}
		SideUIColors::SideOverride ov;
		if (!Read_Side_Color_Overrides(ini, section_name, ov)) {
			continue;
		}
		bool replaced = false;
		for (SideUIColors::SideOverride & existing : SideColorOverrides) {
			if (SideUIColors::Ascii_Equal_Ignore_Case(existing.SideName, ov.SideName)) {
				existing = std::move(ov);
				replaced = true;
				break;
			}
		}
		if (!replaced) {
			SideColorOverrides.push_back(std::move(ov));
		}
	}

	ActiveColors = SideUIColors::Resolve(BaseColors, SideColorOverrides, ActiveSideName.c_str());
	Release_Color_Scheme_References();

	return(true);
}


void UIControlsClass::Apply_Side_Colors(char const * side_name)
{
	ActiveSideName = (side_name != nullptr) ? side_name : "";
	ActiveColors = SideUIColors::Resolve(BaseColors, SideColorOverrides, ActiveSideName.c_str());
	Release_Color_Scheme_References();
}


void UIControlsClass::Clear_Side_Overrides(void)
{
	ActiveSideName.clear();
	ActiveColors = BaseColors;
	Release_Color_Scheme_References();
}


void UIControlsClass::Release_Color_Scheme_References(void) const
{
	CachedUIScheme = nullptr;
	CachedToolTipScheme = nullptr;
	CachedSchemesValid = false;
}


ColorScheme * UIControlsClass::Resolve_UI_Scheme(ColorScheme * fallback) const
{
	if (ColorSchemes.Count() <= 0) {
		Release_Color_Scheme_References();
		return nullptr;
	}
	if (!CachedSchemesValid) {
		auto lookup = [](char const * name) -> void * {
			return Fetch_Scheme_By_Name(name);
		};
		CachedUIScheme = static_cast<ColorScheme *>(SideUIColors::Resolve_Scheme_With_Fallback(
			ActiveColors.UIScheme.c_str(),
			BaseColors.UIScheme.c_str(),
			nullptr,
			lookup));
		CachedToolTipScheme = static_cast<ColorScheme *>(SideUIColors::Resolve_Scheme_With_Fallback(
			ActiveColors.ToolTipScheme.c_str(),
			BaseColors.ToolTipScheme.c_str(),
			SideUIColors::DEFAULT_TOOLTIP_SCHEME,
			lookup));
		CachedSchemesValid = true;
	}
	return (CachedUIScheme != nullptr) ? CachedUIScheme : fallback;
}


ColorScheme * UIControlsClass::Resolve_ToolTip_Scheme(void) const
{
	if (ColorSchemes.Count() <= 0) {
		Release_Color_Scheme_References();
		return nullptr;
	}
	ColorScheme * const fallback = ColorSchemes[0];
	(void)Resolve_UI_Scheme(fallback);
	return (CachedToolTipScheme != nullptr) ? CachedToolTipScheme : fallback;
}


RGBClass UIControlsClass::ToolTip_Border_Color(void) const
{
	return To_RGBClass(ActiveColors.ToolTipBorder);
}


RGBClass UIControlsClass::ToolTip_Background_Color(void) const
{
	return To_RGBClass(ActiveColors.ToolTipBackground);
}


bool UIControlsClass::Has_Hover_Highlight_Color(void) const
{
	return ActiveColors.HasHoverHighlight;
}


RGBClass UIControlsClass::Hover_Highlight_Color(void) const
{
	return To_RGBClass(ActiveColors.HoverHighlight);
}


/// <summary>
/// Reads the named file through the game's file layer. A missing or unreadable file leaves
/// the current values alone, which after a reset are the defaults.
/// </summary>
/// <param name="reset">Return every value to its default before reading.</param>
/// <returns>bool; Was the file read?</returns>
bool UIControlsClass::Read_INI_File(char const * filename, bool reset)
{
	if (reset) {
		*this = UIControlsClass();
	}

	CCFileClass file(filename);
	if (!file.Is_Available()) {
		return(false);
	}

	CCINIClass ini;
	if (!ini.Load(file, false)) {
		return(false);
	}
	return(Read_INI(ini));
}


UILineStyleType UIControlsClass::Movement_Line_Style(void) const
{
	return(UILineStyleType{IsMovementLineDashed, IsMovementLineThick, IsMovementLineDropShadow, MovementLineColor, MovementLineDropShadowColor});
}


UILineStyleType UIControlsClass::Target_Line_Style(void) const
{
	return(UILineStyleType{IsTargetLineDashed, IsTargetLineThick, IsTargetLineDropShadow, TargetLineColor, TargetLineDropShadowColor});
}


UILineStyleType UIControlsClass::Target_Laser_Style(void) const
{
	return(UILineStyleType{IsTargetLaserDashed, IsTargetLaserThick, IsTargetLaserDropShadow, TargetLaserColor, TargetLaserDropShadowColor});
}


UILineStyleType UIControlsClass::Navigation_Queue_Line_Style(void) const
{
	return(UILineStyleType{IsNavComQueueLineDashed, IsNavComQueueLineThick, IsNavComQueueLineDropShadow, NavComQueueLineColor, NavComQueueLineDropShadowColor});
}


UIBandBoxStyleType UIControlsClass::Band_Box_Style(void) const
{
	return(UIBandBoxStyleType{
		IsBandBoxDropShadow,
		IsBandBoxThick,
		HasBandBoxColor,
		BandBoxColor,
		BandBoxDropShadowColor,
		BandBoxTintTransparency,
		BandBoxTintColorDark,
		BandBoxTintColorLight
	});
}


Point2D UIControlsClass::Group_Number_Offset(RTTIType rtti, bool has_pips) const
{
	PipOffsets::Values const values{
		UnitGroupNumberOffset,
		UnitWithPipGroupNumberOffset,
		UnitSpecialPipOffset,
		UnitVeterancyPipOffset,
		InfantryGroupNumberOffset,
		InfantryWithPipGroupNumberOffset,
		InfantrySpecialPipOffset,
		InfantryVeterancyPipOffset,
		BuildingGroupNumberOffset,
		BuildingWithPipGroupNumberOffset,
		BuildingSpecialPipOffset,
		BuildingVeterancyPipOffset,
		AircraftGroupNumberOffset,
		AircraftWithPipGroupNumberOffset,
		AircraftSpecialPipOffset,
		AircraftVeterancyPipOffset
	};
	return(PipOffsets::Group_Number(values, rtti, has_pips));
}


Point2D UIControlsClass::Special_Pip_Offset(RTTIType rtti) const
{
	PipOffsets::Values const values{
		UnitGroupNumberOffset,
		UnitWithPipGroupNumberOffset,
		UnitSpecialPipOffset,
		UnitVeterancyPipOffset,
		InfantryGroupNumberOffset,
		InfantryWithPipGroupNumberOffset,
		InfantrySpecialPipOffset,
		InfantryVeterancyPipOffset,
		BuildingGroupNumberOffset,
		BuildingWithPipGroupNumberOffset,
		BuildingSpecialPipOffset,
		BuildingVeterancyPipOffset,
		AircraftGroupNumberOffset,
		AircraftWithPipGroupNumberOffset,
		AircraftSpecialPipOffset,
		AircraftVeterancyPipOffset
	};
	return(PipOffsets::Special_Pip(values, rtti));
}


Point2D UIControlsClass::Veterancy_Pip_Offset(RTTIType rtti) const
{
	PipOffsets::Values const values{
		UnitGroupNumberOffset,
		UnitWithPipGroupNumberOffset,
		UnitSpecialPipOffset,
		UnitVeterancyPipOffset,
		InfantryGroupNumberOffset,
		InfantryWithPipGroupNumberOffset,
		InfantrySpecialPipOffset,
		InfantryVeterancyPipOffset,
		BuildingGroupNumberOffset,
		BuildingWithPipGroupNumberOffset,
		BuildingSpecialPipOffset,
		BuildingVeterancyPipOffset,
		AircraftGroupNumberOffset,
		AircraftWithPipGroupNumberOffset,
		AircraftSpecialPipOffset,
		AircraftVeterancyPipOffset
	};
	return(PipOffsets::Veterancy_Pip(values, rtti));
}
