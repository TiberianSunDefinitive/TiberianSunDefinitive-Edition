#include "sideuicolors.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void Check(bool condition, char const * message)
{
	if (!condition) {
		std::fprintf(stderr, "FAIL: %s\n", message);
		++g_failures;
	}
}

std::string Read_File(std::string const & rel_path)
{
	std::string const full = std::string(OPENTS_SOURCE_DIR) + "/" + rel_path;
	std::ifstream file(full, std::ios::binary);
	if (!file) {
		std::fprintf(stderr, "FAIL: could not open %s\n", full.c_str());
		++g_failures;
		return std::string();
	}
	std::ostringstream ss;
	ss << file.rdbuf();
	return ss.str();
}

void Test_Defaults_And_Partial_Overrides(void)
{
	SideUIColors::ColorSet defaults;
	Check(defaults.UIScheme.empty(), "default UI scheme empty (caller keeps native default)");
	Check(defaults.ToolTipScheme == "Green", "default tooltip text scheme is Green");
	Check(defaults.ToolTipBorder == (SideUIColors::Rgb{0, 255, 0}), "default tooltip border is (0,255,0)");
	Check(defaults.ToolTipBackground == (SideUIColors::Rgb{5, 6, 7}), "default tooltip background is (5,6,7)");
	Check(!defaults.HasHoverHighlight, "default hover highlight is unset");
	Check(defaults.HoverHighlight == (SideUIColors::Rgb{255, 255, 255}), "default hover highlight fallback RGB is white");

	SideUIColors::ColorSet base;
	base.UIScheme = "LightGrey";
	base.ToolTipScheme = "Gold";
	base.ToolTipBorder = SideUIColors::Rgb{10, 20, 30};
	base.ToolTipBackground = SideUIColors::Rgb{1, 2, 3};

	SideUIColors::SideOverride gdi;
	gdi.SideName = "GDI";
	gdi.HasUIScheme = true;
	gdi.UIScheme = "Yellow";
	gdi.HasToolTipBorder = true;
	gdi.ToolTipBorder = SideUIColors::Rgb{255, 220, 0};
	gdi.HasHoverHighlight = true;
	gdi.HoverHighlight = SideUIColors::Rgb{255, 200, 40};

	SideUIColors::SideOverride nod;
	nod.SideName = "Nod";
	nod.HasToolTipScheme = true;
	nod.ToolTipScheme = "Red";
	nod.HasToolTipBackground = true;
	nod.ToolTipBackground = SideUIColors::Rgb{20, 0, 0};

	std::vector<SideUIColors::SideOverride> const overrides{gdi, nod};

	// Side A -> Side B -> Side A -> unconfigured Side C -> menu (empty).
	auto const r_gdi = SideUIColors::Resolve(base, overrides, "gdi");
	Check(r_gdi.UIScheme == "Yellow", "GDI overrides UI scheme (case-insensitive)");
	Check(r_gdi.ToolTipScheme == "Gold", "GDI keeps base tooltip scheme");
	Check(r_gdi.ToolTipBorder == (SideUIColors::Rgb{255, 220, 0}), "GDI overrides tooltip border");
	Check(r_gdi.ToolTipBackground == (SideUIColors::Rgb{1, 2, 3}), "GDI keeps base tooltip background");
	Check(r_gdi.HasHoverHighlight && r_gdi.HoverHighlight == (SideUIColors::Rgb{255, 200, 40}), "GDI overrides hover highlight");

	auto const r_nod = SideUIColors::Resolve(base, overrides, "Nod");
	Check(r_nod.UIScheme == "LightGrey", "Nod never retains GDI UI scheme");
	Check(r_nod.ToolTipScheme == "Red", "Nod overrides tooltip scheme");
	Check(r_nod.ToolTipBorder == (SideUIColors::Rgb{10, 20, 30}), "Nod never retains GDI border");
	Check(r_nod.ToolTipBackground == (SideUIColors::Rgb{20, 0, 0}), "Nod overrides tooltip background");
	Check(!r_nod.HasHoverHighlight, "Nod never retains GDI hover highlight when unset");

	auto const r_other = SideUIColors::Resolve(base, overrides, "Mutants");
	Check(r_other.UIScheme == "LightGrey" && r_other.ToolTipScheme == "Gold" &&
		r_other.ToolTipBorder == (SideUIColors::Rgb{10, 20, 30}) &&
		r_other.ToolTipBackground == (SideUIColors::Rgb{1, 2, 3}), "unconfigured side uses base");

	auto const r_menu = SideUIColors::Resolve(base, overrides, "");
	Check(r_menu.UIScheme == "LightGrey" && r_menu.ToolTipScheme == "Gold" && !r_menu.HasHoverHighlight, "menu reset restores base");

	// Empty side scheme string does not erase base.
	SideUIColors::SideOverride blank;
	blank.SideName = "Blank";
	blank.HasUIScheme = true;
	blank.UIScheme = "";
	auto const r_blank = SideUIColors::Resolve(base, {blank}, "Blank");
	Check(r_blank.UIScheme == "LightGrey", "empty override scheme keeps base");
}

void Test_Helpers_And_Fallbacks(void)
{
	Check(SideUIColors::Trim_Scheme_Name("  LightGold \t") == "LightGold", "trim scheme name");
	Check(SideUIColors::Trim_Scheme_Name("   ").empty(), "whitespace-only scheme name trims empty");
	Check(SideUIColors::Trim_Scheme_Name(nullptr).empty(), "null scheme name trims empty");

	Check(SideUIColors::Is_Reserved_UI_Section("Ingame"), "Ingame reserved");
	Check(SideUIColors::Is_Reserved_UI_Section("pips"), "Pips reserved case-insensitive");
	Check(SideUIColors::Is_Reserved_UI_Section("LOADINGSCREENS"), "LoadingScreens reserved");
	Check(!SideUIColors::Is_Reserved_UI_Section("GDI"), "GDI is side section");
	Check(!SideUIColors::Is_Reserved_UI_Section("Nod"), "Nod is side section");

	Check(SideUIColors::Safe_Tooltip_Background_Pixel(0) == SideUIColors::NONZERO_BACKGROUND_FALLBACK_PIXEL,
		"pure black tooltip background becomes nonzero fallback");
	Check(SideUIColors::Safe_Tooltip_Background_Pixel(0x1234) == 0x1234, "nonzero background pixel preserved");

	int s_active = 1;
	int s_base = 2;
	int s_def = 3;
	auto lookup_all = [&](char const * name) -> void * {
		if (std::strcmp(name, "Active") == 0) return &s_active;
		if (std::strcmp(name, "Base") == 0) return &s_base;
		if (std::strcmp(name, "Green") == 0) return &s_def;
		return nullptr;
	};
	Check(SideUIColors::Resolve_Scheme_With_Fallback("Active", "Base", "Green", lookup_all) == &s_active, "prefers active scheme");
	Check(SideUIColors::Resolve_Scheme_With_Fallback("Missing", "Base", "Green", lookup_all) == &s_base, "falls back to base scheme");
	Check(SideUIColors::Resolve_Scheme_With_Fallback("Missing", "AlsoMissing", "Green", lookup_all) == &s_def, "falls back to default scheme");
	Check(SideUIColors::Resolve_Scheme_With_Fallback("Missing", "AlsoMissing", "None", lookup_all) == nullptr, "returns null when none found");
}

void Test_Source_Contracts(void)
{
	std::string const uicontrol_h = Read_File("code/uicontrol.h");
	std::string const uicontrol_cpp = Read_File("code/uicontrol.cpp");
	std::string const cctooltip_cpp = Read_File("code/cctooltip.cpp");
	std::string const credits_cpp = Read_File("code/credits.cpp");
	std::string const tab_cpp = Read_File("code/tab.cpp");
	std::string const radar_cpp = Read_File("code/radar.cpp");
	std::string const init_cpp = Read_File("code/init.cpp");
	std::string const rules_cpp = Read_File("code/rules.cpp");
	std::string const startup_cpp = Read_File("code/startup.cpp");
	std::string const scenario_cpp = Read_File("code/scenario.cpp");
	std::string const saveload_cpp = Read_File("code/saveload.cpp");
	std::string const side_cpp = Read_File("code/side.cpp");

	Check(uicontrol_h.find("Release_Color_Scheme_References") != std::string::npos, "UIControlsClass exposes cache release");
	Check(uicontrol_cpp.find("Read_Side_Color_Overrides") != std::string::npos, "UIControlsClass reads side override sections");

	Check(cctooltip_cpp.find("UIControls.ToolTip_Background_Color()") != std::string::npos, "tooltip uses configured background");
	Check(cctooltip_cpp.find("UIControls.ToolTip_Border_Color()") != std::string::npos, "tooltip uses configured border");
	Check(cctooltip_cpp.find("UIControls.Resolve_ToolTip_Scheme()") != std::string::npos, "tooltip uses configured scheme");
	Check(cctooltip_cpp.find("Safe_Tooltip_Background_Pixel") != std::string::npos, "tooltip keeps nonzero background guard");

	Check(credits_cpp.find("UIControls.Resolve_UI_Scheme(") != std::string::npos, "credits uses UI scheme");
	Check(tab_cpp.find("UIControls.Resolve_UI_Scheme(") != std::string::npos, "tabs use UI scheme");
	Check(radar_cpp.find("UIControls.Resolve_UI_Scheme(") != std::string::npos, "radar headers use UI scheme");

	std::size_t const r_rel = rules_cpp.find("UIControls.Release_Color_Scheme_References();");
	std::size_t const r_del = rules_cpp.find("delete ColorSchemes[0];");
	Check(r_rel != std::string::npos && r_del != std::string::npos && r_rel < r_del,
		"rules.cpp releases cached scheme refs before deleting ColorSchemes");

	std::size_t const st_rel = startup_cpp.find("UIControls.Release_Color_Scheme_References();");
	std::size_t const st_del = startup_cpp.find("delete ColorSchemes[0];");
	Check(st_rel != std::string::npos && st_del != std::string::npos && st_rel < st_del,
		"startup.cpp releases cached scheme refs before deleting ColorSchemes");

	Check(init_cpp.find("UIControls.Clear_Side_Overrides();") != std::string::npos, "Select_Game resets side overrides for menus");
	Check(init_cpp.find("UIControls.Apply_Side_Colors(active_side);") != std::string::npos, "Prep_For_Side applies side colors after staging");
	Check(scenario_cpp.find("UIControls.Clear_Side_Overrides();") != std::string::npos, "Clear_Scenario clears side overrides");
	Check(scenario_cpp.find("UIControls.Apply_Side_Colors(side_name);") != std::string::npos, "Read_Scenario_INI applies final side colors");
	Check(saveload_cpp.find("UIControls.Apply_Side_Colors(side_name);") != std::string::npos, "Load_Game applies side colors");

	Check(side_cpp.find("UIColor") == std::string::npos && side_cpp.find("ToolTip") == std::string::npos,
		"SideClass serialization and CRC remain unchanged");
}

}

int main(void)
{
	Test_Defaults_And_Partial_Overrides();
	Test_Helpers_And_Fallbacks();
	Test_Source_Contracts();
	if (g_failures > 0) {
		std::fprintf(stderr, "SideUIColorsTest FAILED (%d failures)\n", g_failures);
		return EXIT_FAILURE;
	}
	std::printf("SideUIColorsTest PASSED\n");
	return EXIT_SUCCESS;
}
