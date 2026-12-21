#include "mousecursorreg.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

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

void Test_Stock_Defaults(void)
{
	MouseCursorReg::Registry reg;
	Check(reg.Count() == static_cast<int>(MOUSE_COUNT), "stock cursor count equals MOUSE_COUNT");
	Check(reg.Find_By_Name("Normal") == static_cast<int>(MOUSE_NORMAL), "Normal index");
	Check(reg.Find_By_Name("canmove") == static_cast<int>(MOUSE_CAN_MOVE), "CanMove case-insensitive");
	Check(reg.Find_By_Name("NoMove") == static_cast<int>(MOUSE_NO_MOVE), "NoMove index");
	Check(reg.Find_By_Name("StayAttack") == static_cast<int>(MOUSE_STAY_ATTACK), "StayAttack index");
	Check(reg.Find_By_Name("CanAttack") == static_cast<int>(MOUSE_CAN_ATTACK), "CanAttack index");
	Check(reg.Find_By_Name("Enter") == static_cast<int>(MOUSE_ENTER), "Enter index");
	Check(reg.Find_By_Name("Heal") == static_cast<int>(MOUSE_HEAL), "Heal index");
	Check(reg.Find_By_Name("PatrolWaypoint") == static_cast<int>(MOUSE_PATROL_WAYPOINT), "PatrolWaypoint index");
	for (auto const & def : reg.Cursors) {
		Check(!def.Customized, "stock cursors start uncustomized");
	}
}

void Test_Parsing_And_Validation(void)
{
	MouseCursorReg::CursorDef def;
	def.Name = "Custom";
	Check(MouseCursorReg::Parse_Cursor_Line("10, 6, 3, 20, 4, 2, center, middle", def), "valid named hotspots");
	Check(def.StartFrame == 10 && def.FrameCount == 6 && def.FrameRate == 3, "normal range parsed");
	Check(def.SmallFrame == 20 && def.SmallFrameCount == 4 && def.SmallFrameRate == 2, "small range parsed independently");
	Check(def.HotspotX.Mode == MouseCursorReg::HotspotMode::Center && def.HotspotY.Mode == MouseCursorReg::HotspotMode::Center, "named center/middle");

	Check(MouseCursorReg::Parse_Cursor_Line("5,1,0,-1,0,0,-12,48", def), "valid numeric hotspots with no small variant");
	Check(!MouseCursorReg::Has_Small_Variant(def), "SmallFrame=-1 SmallFrameCount=0 disables small variant");
	Check(def.HotspotX.Mode == MouseCursorReg::HotspotMode::Pixel && def.HotspotX.PixelOffset == -12, "negative numeric X hotspot");
	Check(def.HotspotY.Mode == MouseCursorReg::HotspotMode::Pixel && def.HotspotY.PixelOffset == 48, "positive numeric Y hotspot");

	Check(MouseCursorReg::Parse_Cursor_Line("5,4,2,10,0,5,left,bottom", def), "SmallFrameCount=0 allowed");
	Check(!MouseCursorReg::Has_Small_Variant(def), "SmallFrameCount=0 means no small variant even when SmallFrame>=0");

	MouseCursorReg::CursorDef keep = def;
	char const * bad[] = {
		"",
		nullptr,
		"1,2,3,4,5,6,7",
		"1,2,3,4,5,6,7,8,9",
		"-1,1,0,-1,0,0,left,top",
		"0,0,0,-1,0,0,left,top",
		"0,1,-1,-1,0,0,left,top",
		"0,1,0,-2,0,0,left,top",
		"0,1,0,5,-1,0,left,top",
		"0,1,0,5,1,-3,left,top",
		"0,1,0,-1,0,0,bogus,top",
		"0,1,0,-1,0,0,left,bogus",
		"abc,1,0,-1,0,0,left,top"
	};
	for (char const * line : bad) {
		Check(!MouseCursorReg::Parse_Cursor_Line(line, keep), line != nullptr ? line : "(null)");
	}
	Check(keep.StartFrame == def.StartFrame && keep.SmallFrame == def.SmallFrame, "failed parses preserve existing CursorDef");
}

void Test_Animation_Bounds_And_Hotspots(void)
{
	MouseCursorReg::CursorDef def;
	def.Name = "Dual";
	Check(MouseCursorReg::Parse_Cursor_Line("10,6,5,30,3,2,right,top", def), "parse Dual");

	Check(MouseCursorReg::Active_Frame_Rate(def, false) == 5, "normal rate 5");
	Check(MouseCursorReg::Active_Frame_Rate(def, true) == 2, "small rate 2");
	Check(MouseCursorReg::Active_Frame_Count(def, false, 100) == 6, "normal count 6");
	Check(MouseCursorReg::Active_Frame_Count(def, true, 100) == 3, "small count 3");
	Check(MouseCursorReg::Resolve_Frame(def, true, 0, 100) == 30, "small frame 0");
	Check(MouseCursorReg::Resolve_Frame(def, true, 2, 100) == 32, "small frame 2");
	Check(MouseCursorReg::Resolve_Frame(def, true, 3, 100) == 30, "small frame wraps at SmallFrameCount");

	// Missing image returns -1 / 0.
	Check(MouseCursorReg::Resolve_Frame(def, false, 0, 0) == -1, "empty shape returns -1");
	Check(MouseCursorReg::Active_Frame_Count(def, false, 0) == 0, "empty shape count is 0");

	// Out-of-bounds normal start clamps to 0.
	Check(MouseCursorReg::Resolve_Frame(def, false, 2, 5) == 0, "StartFrame >= count clamps to 0");
	// Partially overflowing normal range caps inside image.
	Check(MouseCursorReg::Active_Frame_Count(def, false, 13) == 3, "partially overflowing normal range capped");
	Check(MouseCursorReg::Resolve_Frame(def, false, 5, 13) == 12, "wrapped frame stays strictly < shape_frame_count");
	// Out-of-bounds SmallFrame falls back to valid normal range.
	Check(MouseCursorReg::Resolve_Frame(def, true, 1, 20) == 11, "out-of-bounds SmallFrame falls back to normal");

	// SmallFrameCount=0 falls back to normal rate and frames.
	MouseCursorReg::CursorDef no_small;
	Check(MouseCursorReg::Parse_Cursor_Line("10,4,7,20,0,1,center,bottom", no_small), "parse no_small");
	Check(MouseCursorReg::Active_Frame_Rate(no_small, true) == 7, "SmallFrameCount=0 uses normal rate");
	Check(MouseCursorReg::Resolve_Frame(no_small, true, 2, 100) == 12, "SmallFrameCount=0 uses normal frame");

	// Hotspots.
	Check(MouseCursorReg::Resolve_Hotspot(def, 32, 40) == (MouseCursorReg::Point{32, 0}), "right/top hotspot");
	Check(MouseCursorReg::Resolve_Hotspot(no_small, 32, 40) == (MouseCursorReg::Point{16, 40}), "center/bottom hotspot");
	Check(MouseCursorReg::Resolve_Hotspot(def, 0, 40) == (MouseCursorReg::Point{0, 0}), "zero width hotspot safe");
	MouseCursorReg::CursorDef px;
	Check(MouseCursorReg::Parse_Cursor_Line("0,1,0,-1,0,0,-999,999", px), "parse clamped numeric hotspot");
	Check(MouseCursorReg::Resolve_Hotspot(px, 32, 24) == (MouseCursorReg::Point{-32, 24}), "numeric hotspot clamps to [-dim, +dim]");
}

void Test_Registry_And_Contracts(void)
{
	MouseCursorReg::Registry reg;
	Check(reg.Apply_Entry("canmove", "40,4,2,50,2,1,center,middle"), "override stock CanMove");
	Check(reg.Get(static_cast<int>(MOUSE_CAN_MOVE)).Customized, "overridden stock marked Customized");
	Check(reg.Get(static_cast<int>(MOUSE_CAN_MOVE)).StartFrame == 40, "overridden start frame updated");
	Check(!reg.Apply_Entry("canmove", "bad"), "malformed override rejected");
	Check(reg.Get(static_cast<int>(MOUSE_CAN_MOVE)).StartFrame == 40, "rejected override keeps valid cursor");

	Check(reg.Apply_Entry("OrbitalStrike", "100,8,3,-1,0,0,center,middle"), "add custom cursor");
	int const custom_id = reg.Find_By_Name("orbitalstrike");
	Check(custom_id >= static_cast<int>(MOUSE_COUNT), "custom cursor ID >= MOUSE_COUNT");
	Check(reg.Get(9999).Name == "Normal", "out-of-range cursor ID falls back to Normal");

	reg.Reset_To_Defaults();
	Check(reg.Count() == static_cast<int>(MOUSE_COUNT), "reset drops custom cursors");
	Check(reg.Find_By_Name("OrbitalStrike") == -1, "reset removes custom name");
	Check(!reg.Get(static_cast<int>(MOUSE_CAN_MOVE)).Customized, "reset clears Customized flag");

	std::string const mouse_h = Read_File("code/mouse.h");
	std::string const mouse_cpp = Read_File("code/mouse.cpp");
	std::string const wincursor_cpp = Read_File("code/wincursor.cpp");
	std::string const init_cpp = Read_File("code/init.cpp");

	Check(mouse_h.find("CursorRegistry") != std::string::npos, "MouseClass exposes CursorRegistry");
	Check(mouse_cpp.find("if (MouseShapes != NULL)") != std::string::npos, "mouse.cpp guards missing MouseShapes");
	Check(mouse_cpp.find("if (def.Customized)") != std::string::npos, "Describe_Frame skips customized cursors");
	Check(mouse_cpp.find("Active_Frame_Rate(def, IsSmall)") != std::string::npos, "AI uses active small/normal frame rate");
	Check(mouse_cpp.find("Active_Frame_Count(def, IsSmall") != std::string::npos, "AI uses active small/normal frame count");
	Check(mouse_cpp.find("void MouseClass::Serialize(") != std::string::npos &&
		mouse_cpp.find("stream.Serialize(CurrentCursorId") == std::string::npos, "MouseClass::Serialize unchanged");
	Check(wincursor_cpp.find("frame < 0 || frame >= shape->Get_Count()") != std::string::npos, "wincursor bounds-checks shape frame");
	Check(init_cpp.find("MouseClass::Read_Mouse_INI_File(\"MOUSE.INI\", true);") != std::string::npos, "init.cpp loads MOUSE.INI");
}

}

int main(void)
{
	Test_Stock_Defaults();
	Test_Parsing_And_Validation();
	Test_Animation_Bounds_And_Hotspots();
	Test_Registry_And_Contracts();
	if (g_failures > 0) {
		std::fprintf(stderr, "MouseCursorRegTest FAILED (%d failures)\n", g_failures);
		return EXIT_FAILURE;
	}
	std::printf("MouseCursorRegTest PASSED\n");
	return EXIT_SUCCESS;
}
