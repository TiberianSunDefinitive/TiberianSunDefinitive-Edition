#pragma once

#include "actioncursorreg.h"
#include "mouse.hh"
#include "mousecursorreg.h"

#include <string>

// Pure weapon attack cursor resolution for CursorAttack= and CursorStayAttack=.
namespace WeaponCursor {

inline std::string Trim_Action_Name(char const * raw)
{
	if (raw == nullptr) {
		return std::string();
	}
	return MouseCursorReg::Trim_Ascii(raw);
}

inline int Resolve_Attack_Cursor(
	bool single_attacker,
	bool in_range,
	bool over_empty_shroud,
	char const * cursor_attack_name,
	char const * cursor_stay_attack_name,
	ActionCursorReg::Registry const & actions)
{
	if (over_empty_shroud) {
		return actions.Cursor_For(static_cast<int>(ACTION_ATTACK), true);
	}

	if (single_attacker && in_range) {
		std::string const stay_name = Trim_Action_Name(cursor_stay_attack_name);
		if (!stay_name.empty()) {
			if (MouseCursorReg::Ascii_Equal_Ignore_Case(stay_name, "Attack")) {
				return static_cast<int>(MOUSE_STAY_ATTACK);
			}
			int const aid = actions.Find_By_Name(stay_name.c_str());
			if (aid >= 0) {
				return actions.Cursor_For(aid, false);
			}
		}
		return static_cast<int>(MOUSE_STAY_ATTACK);
	}

	std::string const attack_name = Trim_Action_Name(cursor_attack_name);
	if (!attack_name.empty()) {
		int const aid = actions.Find_By_Name(attack_name.c_str());
		if (aid >= 0) {
			return actions.Cursor_For(aid, false);
		}
	}
	return actions.Cursor_For(static_cast<int>(ACTION_ATTACK), false);
}

}
