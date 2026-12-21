#include "actioncursorreg.h"

#include <cstdio>

namespace {

int failures = 0;

void Expect(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++failures;
	}
}

}

int main()
{
	MouseCursorReg::Registry mice;
	ActionCursorReg::Registry reg;

	// Omitted key returns default (or ACTION_NONE if default out of bounds)
	Expect(ActionCursorReg::Resolve_Action_Name(reg, false, "", static_cast<int>(ACTION_ATTACK)) == static_cast<int>(ACTION_ATTACK), "omitted returns valid default");
	Expect(ActionCursorReg::Resolve_Action_Name(reg, false, "", -1) == static_cast<int>(ACTION_NONE), "omitted clamps negative default");
	Expect(ActionCursorReg::Resolve_Action_Name(reg, false, "", 9999) == static_cast<int>(ACTION_NONE), "omitted clamps overflow default");

	// Empty, whitespace, None, and unknown values return ACTION_NONE
	Expect(ActionCursorReg::Resolve_Action_Name(reg, true, "", static_cast<int>(ACTION_ATTACK)) == static_cast<int>(ACTION_NONE), "empty returns ACTION_NONE");
	Expect(ActionCursorReg::Resolve_Action_Name(reg, true, "   \t", static_cast<int>(ACTION_ATTACK)) == static_cast<int>(ACTION_NONE), "whitespace returns ACTION_NONE");
	Expect(ActionCursorReg::Resolve_Action_Name(reg, true, "NONE", static_cast<int>(ACTION_ATTACK)) == static_cast<int>(ACTION_NONE), "NONE returns ACTION_NONE");
	Expect(ActionCursorReg::Resolve_Action_Name(reg, true, "NoSuchAction", static_cast<int>(ACTION_ATTACK)) == static_cast<int>(ACTION_NONE), "unknown returns ACTION_NONE");

	// Mixed-case stock names and aliases
	Expect(ActionCursorReg::Resolve_Action_Name(reg, true, "aTtAcK", static_cast<int>(ACTION_NONE)) == static_cast<int>(ACTION_ATTACK), "mixed-case Attack");
	Expect(ActionCursorReg::Resolve_Action_Name(reg, true, "  empulse ", static_cast<int>(ACTION_NONE)) == static_cast<int>(ACTION_EMPULSE), "trimmed lowercase empulse");
	int const rally_spaced = ActionCursorReg::Resolve_Action_Name(reg, true, "Rally To Point", static_cast<int>(ACTION_NONE));
	int const rally_alias = ActionCursorReg::Resolve_Action_Name(reg, true, "rallytopoint", static_cast<int>(ACTION_NONE));
	Expect(rally_spaced == rally_alias && rally_spaced > 0, "alias resolves identically to spaced name");

	// Custom registered action resolves case-insensitively and clears on reset
	Expect(reg.Apply_Entry("CustomBeam", "CanAttack, CanMove", mice), "custom action registered");
	int const custom_id = ActionCursorReg::Resolve_Action_Name(reg, true, "custombeam", static_cast<int>(ACTION_NONE));
	Expect(custom_id >= static_cast<int>(ACTION_COUNT) && reg.Is_Valid_Id(custom_id), "custom action resolved within registry bounds");
	Expect(ActionCursorReg::Resolve_Action_Name(reg, false, "", custom_id) == custom_id, "omitted keeps valid custom default");

	reg.Reset_To_Defaults();
	Expect(ActionCursorReg::Resolve_Action_Name(reg, true, "CustomBeam", static_cast<int>(ACTION_NONE)) == static_cast<int>(ACTION_NONE), "reset removes custom action");

	return failures == 0 ? 0 : 1;
}
