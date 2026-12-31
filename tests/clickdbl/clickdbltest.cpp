#include "clickdbl.h"

#include <cstdio>

namespace {

int g_failures = 0;

void Check(bool ok, char const * msg)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++g_failures;
	}
}

}

int main(void)
{
	using namespace ClickDbl;

	State state;
	Check(state.Resolve_Double_Click(true, false) == Action::Drop, "initial left double click drops");
	Check(state.Resolve_Double_Click(false, false) == Action::Drop, "initial right double click drops");

	state.Record_Left_Press(true);
	Check(state.Resolve_Double_Click(true, false) == Action::Translate_Left_Down, "ordinary left press allows double click");
	Check(state.Resolve_Double_Click(true, true) == Action::Drop, "click mode drops left double click");
	Check(state.Resolve_Double_Click(false, false) == Action::Drop, "left press does not allow right double click");

	state.Record_Left_Press(false);
	Check(state.Resolve_Double_Click(true, false) == Action::Drop, "consumed left press drops double click");

	state.Record_Right_Press(true);
	Check(state.Resolve_Double_Click(false, false) == Action::Translate_Right_Down, "ordinary right press allows double click");
	Check(state.Resolve_Double_Click(false, true) == Action::Drop, "click mode drops right double click");

	state.Clear();
	Check(state.Resolve_Double_Click(false, false) == Action::Drop, "clear resets double click state");

	state.Record_Left_Press(true);
	state.Capture_Lost(false, false, false);
	Check(state.Resolve_Double_Click(true, false) == Action::Translate_Left_Down, "the capture given back after a click leaves its second click");
	state.Capture_Lost(false, true, false);
	Check(state.Resolve_Double_Click(true, false) == Action::Drop, "a window that takes the capture ends the click");
	state.Record_Left_Press(true);
	state.Capture_Lost(false, false, true);
	Check(state.Resolve_Double_Click(true, false) == Action::Drop, "losing the capture with the button down ends the click");
	state.Record_Left_Press(true);
	state.Capture_Lost(true, false, false);
	Check(state.Resolve_Double_Click(true, false) == Action::Drop, "a cancelled mode ends the click");

	if (g_failures > 0) {
		std::fprintf(stderr, "ClickDblTest FAILED (%d)\n", g_failures);
		return(1);
	}
	std::printf("ClickDblTest PASSED\n");
	return(0);
}
