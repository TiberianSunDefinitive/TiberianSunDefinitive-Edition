#include "sidebarhover.h"

#include <cstdio>
#include <cstdlib>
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

std::string Read_File(char const * rel_path)
{
	std::string const full = std::string(OPENTS_SOURCE_DIR) + "/" + rel_path;
	std::ifstream file(full, std::ios::binary);
	if (!file) {
		std::fprintf(stderr, "FAIL: could not open %s\n", full.c_str());
		++g_failures;
		return(std::string());
	}
	std::ostringstream ss;
	ss << file.rdbuf();
	return(ss.str());
}

void Test_Outline_Eligibility(void)
{
	Check(SidebarHover::Should_Draw_Card_Outline({true, true, false, false, false}), "usable hovered card draws outline");
	Check(!SidebarHover::Should_Draw_Card_Outline({false, true, false, false, false}), "unhovered card hides outline");
	Check(!SidebarHover::Should_Draw_Card_Outline({true, false, false, false, false}), "empty card hides outline");
	Check(!SidebarHover::Should_Draw_Card_Outline({true, true, true, false, false}), "darkened card hides outline");
	Check(!SidebarHover::Should_Draw_Card_Outline({true, true, false, true, false}), "input lock hides card outline");

	Check(SidebarHover::Should_Draw_Tab_Outline({true, true, false, false, false}), "inactive usable hovered tab draws outline");
	Check(!SidebarHover::Should_Draw_Tab_Outline({true, true, false, false, true}), "active tab suppresses hover outline");
	Check(!SidebarHover::Should_Draw_Tab_Outline({false, true, false, false, false}), "unhovered tab hides outline");
	Check(!SidebarHover::Should_Draw_Tab_Outline({true, true, true, false, false}), "darkened tab hides outline");
	Check(!SidebarHover::Should_Draw_Tab_Outline({true, true, false, true, false}), "input lock hides tab outline");
}

void Test_Side_Color_Switch(void)
{
	SideUIColors::ColorSet base;
	Check(SidebarHover::Resolve_Outline_Rgb24(base, 0xECEEF0u) == 0xECEEF0u, "unset hover color falls back to native white");

	SideUIColors::SideOverride gdi;
	gdi.SideName = "GDI";
	gdi.HasHoverHighlight = true;
	gdi.HoverHighlight = SideUIColors::Rgb{0xFF, 0xD0, 0x20};

	SideUIColors::SideOverride nod;
	nod.SideName = "Nod";
	nod.HasHoverHighlight = true;
	nod.HoverHighlight = SideUIColors::Rgb{0xFF, 0x33, 0x11};

	std::vector<SideUIColors::SideOverride> const overrides{gdi, nod};

	auto const cg = SideUIColors::Resolve(base, overrides, "GDI");
	auto const cn = SideUIColors::Resolve(base, overrides, "Nod");
	auto const cm = SideUIColors::Resolve(base, overrides, "Mutants");
	Check(SidebarHover::Resolve_Outline_Rgb24(cg, 0xECEEF0u) == 0xFFD020u, "GDI hover outline uses GDI color");
	Check(SidebarHover::Resolve_Outline_Rgb24(cn, 0xECEEF0u) == 0xFF3311u, "Nod switch replaces GDI hover color");
	Check(SidebarHover::Resolve_Outline_Rgb24(cm, 0xECEEF0u) == 0xECEEF0u, "unconfigured side clears prior side hover color");
}

void Test_Source_Contracts(void)
{
	std::string const uicontrol_cpp = Read_File("code/uicontrol.cpp");
	std::string const hud_cpp = Read_File("code/hud.cpp");

	Check(uicontrol_cpp.find("\"HoverHighlightColor\"") != std::string::npos, "uicontrol.cpp reads HoverHighlightColor");
	Check(hud_cpp.find("Hud_Hover_Outline_Color()") != std::string::npos, "hud.cpp applies active side hover color");
	Check(hud_cpp.find("SidebarHover::Should_Draw_Tab_Outline") != std::string::npos, "hud.cpp gates tab outline state");
	Check(hud_cpp.find("SidebarHover::Should_Draw_Card_Outline") != std::string::npos, "hud.cpp gates card outline state");
}

}

int main(void)
{
	Test_Outline_Eligibility();
	Test_Side_Color_Switch();
	Test_Source_Contracts();
	if (g_failures > 0) {
		std::fprintf(stderr, "SidebarHoverTest FAILED (%d failures)\n", g_failures);
		return(EXIT_FAILURE);
	}
	std::printf("SidebarHoverTest PASSED\n");
	return(EXIT_SUCCESS);
}
