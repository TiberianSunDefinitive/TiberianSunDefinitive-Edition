#include "weaponcursor.h"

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

std::string Slice_Function(std::string const & text, char const * start_marker, char const * end_marker)
{
	std::size_t const start = text.find(start_marker);
	if (start == std::string::npos) {
		std::fprintf(stderr, "FAIL: missing start marker: %s\n", start_marker);
		++g_failures;
		return std::string();
	}
	std::size_t const end = text.find(end_marker, start + std::strlen(start_marker));
	if (end == std::string::npos) {
		return text.substr(start);
	}
	return text.substr(start, end - start);
}

void Test_Resolution_Matrix(void)
{
	MouseCursorReg::Registry mice;
	Check(mice.Apply_Entry("ArtilleryAim", "120,4,2,-1,0,0,center,middle"), "add ArtilleryAim");
	Check(mice.Apply_Entry("ArtilleryLock", "130,4,2,-1,0,0,center,middle"), "add ArtilleryLock");
	int const c_aim = mice.Find_By_Name("ArtilleryAim");
	int const c_lock = mice.Find_By_Name("ArtilleryLock");

	ActionCursorReg::Registry actions;
	Check(actions.Apply_Entry("CustomArtOut", "ArtilleryAim, CanMove", mice), "add CustomArtOut action");
	Check(actions.Apply_Entry("CustomArtIn", "ArtilleryLock, CanMove", mice), "add CustomArtIn action");

	// Defaults.
	Check(WeaponCursor::Resolve_Attack_Cursor(true, true, false, "", "", actions) == static_cast<int>(MOUSE_STAY_ATTACK),
		"single in-range default -> StayAttack");
	Check(WeaponCursor::Resolve_Attack_Cursor(true, false, false, "", "", actions) == static_cast<int>(MOUSE_CAN_ATTACK),
		"single out-of-range default -> CanAttack");
	Check(WeaponCursor::Resolve_Attack_Cursor(false, true, false, "CustomArtOut", "CustomArtIn", actions) == c_aim,
		"mixed selection even if lead in-range uses CursorAttack (never StayAttack)");
	Check(WeaponCursor::Resolve_Attack_Cursor(true, true, true, "CustomArtOut", "CustomArtIn", actions) == static_cast<int>(MOUSE_CAN_MOVE),
		"empty shroud keeps ACTION_ATTACK shadow cursor");

	// Custom configured pair.
	Check(WeaponCursor::Resolve_Attack_Cursor(true, true, false, " CustomArtOut ", " CustomArtIn ", actions) == c_lock,
		"single in-range uses trimmed CursorStayAttack");
	Check(WeaponCursor::Resolve_Attack_Cursor(true, false, false, " CustomArtOut ", " CustomArtIn ", actions) == c_aim,
		"single out-of-range uses trimmed CursorAttack");

	// Partial configuration.
	Check(WeaponCursor::Resolve_Attack_Cursor(true, true, false, "CustomArtOut", "", actions) == static_cast<int>(MOUSE_STAY_ATTACK),
		"CursorAttack only keeps StayAttack in range");
	Check(WeaponCursor::Resolve_Attack_Cursor(true, false, false, "", "CustomArtIn", actions) == static_cast<int>(MOUSE_CAN_ATTACK),
		"CursorStayAttack only keeps CanAttack out of range");

	// Vinifera special rule: CursorStayAttack=Attack uses StayAttack.
	Check(WeaponCursor::Resolve_Attack_Cursor(true, true, false, "CustomArtOut", "attack", actions) == static_cast<int>(MOUSE_STAY_ATTACK),
		"CursorStayAttack=Attack resolves to StayAttack");

	// Invalid names fall back cleanly.
	Check(WeaponCursor::Resolve_Attack_Cursor(true, true, false, "NoSuchAction", "NoSuchStay", actions) == static_cast<int>(MOUSE_STAY_ATTACK),
		"invalid CursorStayAttack falls back to StayAttack");
	Check(WeaponCursor::Resolve_Attack_Cursor(true, false, false, "NoSuchAction", "NoSuchStay", actions) == static_cast<int>(MOUSE_CAN_ATTACK),
		"invalid CursorAttack falls back to ACTION_ATTACK normal cursor");

	// ACTION.INI override on Attack flows through default CursorAttack fallback.
	Check(actions.Apply_Entry("Attack", "Demolitions, Heal", mice), "override Attack action");
	Check(WeaponCursor::Resolve_Attack_Cursor(true, false, false, "", "", actions) == static_cast<int>(MOUSE_DEMOLITIONS),
		"default out-of-range follows ACTION.INI Attack normal cursor");
	Check(WeaponCursor::Resolve_Attack_Cursor(true, true, true, "CustomArtOut", "CustomArtIn", actions) == static_cast<int>(MOUSE_HEAL),
		"empty shroud follows ACTION.INI Attack shadow cursor");
}

void Test_Source_Contracts(void)
{
	std::string const weapon_h = Read_File("code/weapon.h");
	std::string const weapon_cpp = Read_File("code/weapon.cpp");
	std::string const rules_cpp = Read_File("code/rules.cpp");
	std::string const display_cpp = Read_File("code/display.cpp");

	std::string const serialize = Slice_Function(weapon_cpp, "void WeaponTypeClass::Serialize(", "void WeaponTypeClass::Compute_CRC(");
	std::string const crc = Slice_Function(weapon_cpp, "void WeaponTypeClass::Compute_CRC(", "WeaponTypeClass * WeaponTypeClass::Find_Or_Make(");
	std::string const read_ini = Slice_Function(weapon_cpp, "bool WeaponTypeClass::Read_INI(", "void WeaponTypeClass::Read_Single_Burst_Report(");
	std::string const read_local = Slice_Function(weapon_cpp, "void WeaponTypeClass::Read_Local_Attack_Cursors(", "void WeaponTypeClass::Init_Max_Speed(");

	Check(weapon_h.find("CursorAttackName") != std::string::npos && weapon_h.find("CursorStayAttackName") != std::string::npos,
		"weapon.h declares attack cursor names");
	Check(read_ini.find("\"CursorAttack\"") != std::string::npos && read_ini.find("\"CursorStayAttack\"") != std::string::npos,
		"WeaponTypeClass::Read_INI reads CursorAttack and CursorStayAttack");
	Check(read_local.find("\"CursorAttack\"") != std::string::npos && read_local.find("\"CursorStayAttack\"") != std::string::npos,
		"Read_Local_Attack_Cursors reads CursorAttack and CursorStayAttack");
	Check(serialize.find("CursorAttack") == std::string::npos && serialize.find("CursorStayAttack") == std::string::npos,
		"attack cursors excluded from WeaponTypeClass::Serialize");
	Check(crc.find("CursorAttack") == std::string::npos && crc.find("CursorStayAttack") == std::string::npos,
		"attack cursors excluded from WeaponTypeClass::Compute_CRC");
	Check(rules_cpp.find("CursorAttackName.clear()") != std::string::npos &&
		rules_cpp.find("CursorStayAttackName.clear()") != std::string::npos &&
		rules_cpp.find("Read_Local_Attack_Cursors(ini)") != std::string::npos,
		"Restore_Local_Presentation resets and reloads attack cursors");

	std::string const mouse_up = Slice_Function(display_cpp, "void DisplayClass::Mouse_Left_Up(", "void Bandbox_Selection_Callback(");
	Check(mouse_up.find("What_Weapon_Should_I_Use(target)") != std::string::npos, "Mouse_Left_Up picks weapon against target");
	Check(mouse_up.find("In_Range(target, weapon_idx)") != std::string::npos, "Mouse_Left_Up checks range with chosen weapon");
	Check(mouse_up.find("WeaponCursor::Resolve_Attack_Cursor(") != std::string::npos, "Mouse_Left_Up calls WeaponCursor::Resolve_Attack_Cursor");
	Check(display_cpp.find("Active_Click(object, cell, action);") != std::string::npos, "Mouse_Left_Release keeps per-object Active_Click");
}

}

int main(void)
{
	Test_Resolution_Matrix();
	Test_Source_Contracts();
	if (g_failures > 0) {
		std::fprintf(stderr, "WeaponCursorTest FAILED (%d failures)\n", g_failures);
		return EXIT_FAILURE;
	}
	std::printf("WeaponCursorTest PASSED\n");
	return EXIT_SUCCESS;
}
