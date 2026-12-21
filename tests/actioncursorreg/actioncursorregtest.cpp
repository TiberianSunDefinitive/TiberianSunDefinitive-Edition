#include "actioncursorreg.h"

#include <cstdio>
#include <cstdlib>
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

void Test_Stock_Defaults_And_Aliases(void)
{
	ActionCursorReg::Registry actions;
	Check(actions.Is_Stock_Action(0) && actions.Is_Stock_Action(static_cast<int>(ACTION_COUNT) - 1), "stock range check");
	Check(!actions.Is_Stock_Action(static_cast<int>(ACTION_COUNT)), "ACTION_COUNT is past stock range");

	Check(actions.Cursor_For(static_cast<int>(ACTION_ATTACK), false) == static_cast<int>(MOUSE_CAN_ATTACK), "Attack normal default");
	Check(actions.Cursor_For(static_cast<int>(ACTION_ATTACK), true) == static_cast<int>(MOUSE_CAN_MOVE), "Attack shroud default");
	Check(actions.Cursor_For(static_cast<int>(ACTION_DAMAGE), false) == static_cast<int>(MOUSE_DEMOLITIONS), "Damage visible default");
	Check(actions.Cursor_For(static_cast<int>(ACTION_DAMAGE), true) == static_cast<int>(MOUSE_NORMAL), "Damage shroud default");
	Check(actions.Cursor_For(static_cast<int>(ACTION_NOMOVE), false) == static_cast<int>(MOUSE_NO_MOVE), "NoMove normal default");
	Check(actions.Cursor_For(static_cast<int>(ACTION_NOMOVE), true) == static_cast<int>(MOUSE_NO_MOVE), "NoMove shroud default");
	Check(actions.Cursor_For(static_cast<int>(ACTION_SELL), false) == static_cast<int>(MOUSE_SELL_BACK), "Sell normal default");
	Check(actions.Cursor_For(static_cast<int>(ACTION_SELL), true) == static_cast<int>(MOUSE_NO_SELL_BACK), "Sell shroud default");
	Check(actions.Cursor_For(static_cast<int>(ACTION_REPAIR), false) == static_cast<int>(MOUSE_REPAIR), "Repair normal default");
	Check(actions.Cursor_For(static_cast<int>(ACTION_REPAIR), true) == static_cast<int>(MOUSE_NO_REPAIR), "Repair shroud default");

	Check(actions.Find_By_Name("RallyToPoint") == static_cast<int>(ACTION_RALLY_TO_POINT), "RallyToPoint alias resolves");
	Check(actions.Find_By_Name("Rally To Point") == static_cast<int>(ACTION_RALLY_TO_POINT), "Rally To Point canonical resolves");
	Check(actions.Find_By_Name("AttackSupport") == static_cast<int>(ACTION_ATTACK_SUPPORT), "AttackSupport alias resolves");
	Check(actions.Find_By_Name("Attack Support") == static_cast<int>(ACTION_ATTACK_SUPPORT), "Attack Support canonical resolves");
	Check(actions.Find_By_Name("PlaceBeacon") >= static_cast<int>(ACTION_COUNT), "PlaceBeacon display-only action present");
	Check(actions.Find_By_Name("PlaceBeacon7") >= static_cast<int>(ACTION_COUNT), "PlaceBeacon7 present");
	Check(actions.Find_By_Name("SelectBeacon") >= static_cast<int>(ACTION_COUNT), "SelectBeacon present");
}

void Test_Overrides_Custom_And_Cleanup(void)
{
	MouseCursorReg::Registry mice;
	Check(mice.Apply_Entry("LaserAim", "200,4,2,-1,0,0,center,middle"), "register custom cursor");
	int const custom_mouse = mice.Find_By_Name("LaserAim");

	ActionCursorReg::Registry actions;
	Check(actions.Apply_Entry("Move", "LaserAim, NoMove", mice), "override Move action with custom cursor");
	Check(actions.Is_Overridden(static_cast<int>(ACTION_MOVE)), "Move marked overridden");
	Check(actions.Cursor_For(static_cast<int>(ACTION_MOVE), false) == custom_mouse, "Move visible uses custom cursor");
	Check(actions.Cursor_For(static_cast<int>(ACTION_MOVE), true) == static_cast<int>(MOUSE_NO_MOVE), "Move shroud uses configured cursor");

	Check(actions.Apply_Entry("CustomSnipe", "Demolitions, Normal", mice), "add display-only custom action");
	int const custom_aid = actions.Find_By_Name("customsnipe");
	Check(custom_aid >= static_cast<int>(ACTION_COUNT) && !actions.Is_Stock_Action(custom_aid), "custom action is not a stock action");
	Check(actions.Get(custom_aid).DisplayOnly, "custom action marked DisplayOnly");
	Check(actions.Cursor_For(custom_aid, false) == static_cast<int>(MOUSE_DEMOLITIONS), "custom action visible cursor");
	Check(actions.Cursor_For(custom_aid, true) == static_cast<int>(MOUSE_NORMAL), "custom action shroud cursor");

	Check(!actions.Apply_Entry("Move", "UnknownCursor,Normal", mice), "unknown normal cursor rejected");
	Check(!actions.Apply_Entry("Move", "Normal,UnknownCursor", mice), "unknown shadow cursor rejected");
	Check(!actions.Apply_Entry("Move", "OnlyOneCursor", mice), "single cursor rejected");
	Check(!actions.Apply_Entry("Move", "Normal,Normal,Normal", mice), "three cursors rejected");
	Check(!actions.Apply_Entry("", "Normal,Normal", mice), "empty action name rejected");
	Check(actions.Cursor_For(static_cast<int>(ACTION_MOVE), false) == custom_mouse, "rejected entry keeps prior valid mapping");
	Check(actions.Cursor_For(-5, false) == static_cast<int>(MOUSE_NORMAL), "negative action ID falls back to MOUSE_NORMAL");
	Check(actions.Cursor_For(9999, true) == static_cast<int>(MOUSE_NORMAL), "huge action ID falls back to MOUSE_NORMAL");

	actions.Reset_To_Defaults();
	Check(actions.Find_By_Name("CustomSnipe") == -1, "reset removes custom actions");
	Check(!actions.Is_Overridden(static_cast<int>(ACTION_MOVE)), "reset clears Overridden flag");
	Check(actions.Cursor_For(static_cast<int>(ACTION_MOVE), false) == static_cast<int>(MOUSE_CAN_MOVE), "reset restores stock Move cursor");
}

void Test_Source_Contracts(void)
{
	std::string const display = Read_File("code/display.cpp");
	std::string const init = Read_File("code/init.cpp");

	std::size_t const mouse_load = init.find("MouseClass::Read_Mouse_INI_File(\"MOUSE.INI\", true);");
	std::size_t const action_load = init.find("MouseClass::Read_Action_INI_File(\"ACTION.INI\", true);");
	Check(mouse_load != std::string::npos && action_load != std::string::npos && action_load > mouse_load,
		"ACTION.INI loads after MOUSE.INI");

	Check(display.find("IsMoveToShroud") != std::string::npos &&
		display.find("MouseClass::ActionRegistry.Cursor_For(static_cast<int>(ACTION_MOVE), true)") != std::string::npos,
		"IsMoveToShroud exception preserved with ACTION.INI Move shadow cursor");

	std::size_t const rel = display.find("void DisplayClass::Mouse_Left_Release(");
	Check(rel != std::string::npos, "Mouse_Left_Release exists");
	std::string const release_body = display.substr(rel, 6000);
	Check(release_body.find("ActionRegistry") == std::string::npos,
		"Mouse_Left_Release does not alter click orders via ActionRegistry");
}

}

int main(void)
{
	Test_Stock_Defaults_And_Aliases();
	Test_Overrides_Custom_And_Cleanup();
	Test_Source_Contracts();
	if (g_failures > 0) {
		std::fprintf(stderr, "ActionCursorRegTest FAILED (%d failures)\n", g_failures);
		return EXIT_FAILURE;
	}
	std::printf("ActionCursorRegTest PASSED\n");
	return EXIT_SUCCESS;
}
