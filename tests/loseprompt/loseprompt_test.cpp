#include "loseprompt.h"

#include <cstdio>
#include <vector>

namespace {

int failures = 0;

void Expect(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++failures;
	}
}

LosePrompt::Outcome RunScript(
	bool is_replay,
	std::vector<int> const & msgbox_results,
	std::vector<bool> const & has_saves_seq,
	std::vector<bool> const & load_results,
	int & ask_calls,
	int & no_save_notices,
	int & load_calls)
{
	std::size_t ai = 0, hi = 0, li = 0;
	ask_calls = 0;
	no_save_notices = 0;
	load_calls = 0;
	return(LosePrompt::Run_Retry_Or_Load(
		is_replay,
		[&]() {
			++ask_calls;
			return(LosePrompt::Choice_From_MsgBox_Result(msgbox_results[ai++]));
		},
		[&]() {
			return(has_saves_seq[hi++]);
		},
		[&]() {
			++no_save_notices;
		},
		[&]() {
			++load_calls;
			return(load_results[li++]);
		}));
}

}

int main()
{
	using namespace LosePrompt;

	int asks = 0, notices = 0, loads = 0;

	// Choice mapping
	Expect(Choice_From_MsgBox_Result(0) == Choice::Retry, "0 maps to Retry");
	Expect(Choice_From_MsgBox_Result(1) == Choice::Exit, "1 maps to Exit");
	Expect(Choice_From_MsgBox_Result(2) == Choice::Load, "2 maps to Load");
	Expect(Choice_From_MsgBox_Result(-1) == Choice::Cancel, "-1 maps to Cancel");
	Expect(Choice_From_MsgBox_Result(99) == Choice::Cancel, "unknown maps to Cancel");

	// Replay skips prompt and load
	Expect(RunScript(true, {}, {}, {}, asks, notices, loads) == Outcome::Exit && asks == 0 && notices == 0 && loads == 0,
		"replay skips prompt and load");

	// Direct Yes -> Replay
	Expect(RunScript(false, { 0 }, {}, {}, asks, notices, loads) == Outcome::Replay && asks == 1 && loads == 0,
		"Yes restarts");

	// Direct No -> Exit
	Expect(RunScript(false, { 1 }, {}, {}, asks, notices, loads) == Outcome::Exit && asks == 1 && loads == 0,
		"No exits");

	// Closed dialog (-1) -> Exit
	Expect(RunScript(false, { -1 }, {}, {}, asks, notices, loads) == Outcome::Exit && asks == 1 && loads == 0,
		"Cancel exits");

	// Load with no saves shows localized notice, returns to prompt, then Yes
	Expect(RunScript(false, { 2, 0 }, { false }, {}, asks, notices, loads) == Outcome::Replay
		&& asks == 2 && notices == 1 && loads == 0, "no saves notifies then returns to Retry");

	// Multiple consecutive no-save Load clicks then No
	Expect(RunScript(false, { 2, 2, 1 }, { false, false }, {}, asks, notices, loads) == Outcome::Exit
		&& asks == 3 && notices == 2 && loads == 0, "repeated no-save clicks return cleanly");

	// Load cancelled once, then retried and loaded once
	Expect(RunScript(false, { 2, 2 }, { true, true }, { false, true }, asks, notices, loads) == Outcome::Loaded
		&& asks == 2 && notices == 0 && loads == 2, "cancel returns then successful load replaces once");

	// Load cancelled then Yes
	Expect(RunScript(false, { 2, 0 }, { true }, { false }, asks, notices, loads) == Outcome::Replay
		&& asks == 2 && notices == 0 && loads == 1, "cancel load then Yes restarts");

	// Load cancelled then No
	Expect(RunScript(false, { 2, 1 }, { true }, { false }, asks, notices, loads) == Outcome::Exit
		&& asks == 2 && notices == 0 && loads == 1, "cancel load then No exits");

	return(failures == 0 ? 0 : 1);
}
