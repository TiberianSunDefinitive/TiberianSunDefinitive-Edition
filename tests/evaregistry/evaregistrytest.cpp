#include "evaregistry.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>

namespace {

int g_failures = 0;

void Check(bool ok, char const * expr, int line)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
		++g_failures;
	}
}

bool Near(double a, double b)
{
	return(std::fabs(a - b) < 1e-6);
}

#define CHECK(expr) Check((expr), #expr, __LINE__)

void Test_Parsers_And_Subtitle_Truth_Table(void)
{
	using namespace EvaRegistry;

	CHECK(Parse_Control(nullptr, ControlMode::Queue) == ControlMode::Queue);
	CHECK(Parse_Control("", ControlMode::Interrupt) == ControlMode::Interrupt);
	CHECK(Parse_Control("bogus", ControlMode::Standard) == ControlMode::Standard);
	CHECK(Parse_Control(" standard ", ControlMode::Queue) == ControlMode::Standard);
	CHECK(Parse_Control("QUEUE", ControlMode::Standard) == ControlMode::Queue);
	CHECK(Parse_Control("Interrupt", ControlMode::Standard) == ControlMode::Interrupt);
	CHECK(Parse_Control("queued_interrupt", ControlMode::Standard) == ControlMode::QueuedInterrupt);

	CHECK(Parse_Priority(nullptr, PriorityLevel::Important) == PriorityLevel::Important);
	CHECK(Parse_Priority("", PriorityLevel::Critical) == PriorityLevel::Critical);
	CHECK(Parse_Priority("invalid", PriorityLevel::Low) == PriorityLevel::Low);
	CHECK(Parse_Priority(" low ", PriorityLevel::Normal) == PriorityLevel::Low);
	CHECK(Parse_Priority("NORMAL", PriorityLevel::Low) == PriorityLevel::Normal);
	CHECK(Parse_Priority("Important", PriorityLevel::Low) == PriorityLevel::Important);
	CHECK(Parse_Priority("critical", PriorityLevel::Low) == PriorityLevel::Critical);

	CHECK(Parse_Category(nullptr, SubtitleCategory::System) == SubtitleCategory::System);
	CHECK(Parse_Category("unknown", SubtitleCategory::Scenario) == SubtitleCategory::Scenario);
	CHECK(Parse_Category(" SYSTEM ", SubtitleCategory::Scenario) == SubtitleCategory::System);
	CHECK(Parse_Category("scenario", SubtitleCategory::System) == SubtitleCategory::Scenario);

	CHECK(Parse_Subtitle_Mode(nullptr) == SubtitleMode::None);
	CHECK(Parse_Subtitle_Mode("") == SubtitleMode::None);
	CHECK(Parse_Subtitle_Mode("invalid") == SubtitleMode::None);
	CHECK(Parse_Subtitle_Mode("none") == SubtitleMode::None);
	CHECK(Parse_Subtitle_Mode(" ALL ") == SubtitleMode::All);
	CHECK(Parse_Subtitle_Mode("Scenario") == SubtitleMode::Scenario);
	CHECK(Parse_Subtitle_Mode("system") == SubtitleMode::System);

	CHECK(std::strcmp(Format_Subtitle_Mode(SubtitleMode::None), "None") == 0);
	CHECK(std::strcmp(Format_Subtitle_Mode(SubtitleMode::All), "All") == 0);
	CHECK(std::strcmp(Format_Subtitle_Mode(SubtitleMode::Scenario), "Scenario") == 0);
	CHECK(std::strcmp(Format_Subtitle_Mode(SubtitleMode::System), "System") == 0);

	// Exhaustive 4 x 2 x 2 truth table for Should_Show_Subtitle (#426).
	SubtitleMode const modes[4] = {SubtitleMode::None, SubtitleMode::All, SubtitleMode::Scenario, SubtitleMode::System};
	SubtitleCategory const cats[2] = {SubtitleCategory::Scenario, SubtitleCategory::System};
	for (SubtitleMode mode : modes) {
		for (SubtitleCategory cat : cats) {
			CHECK(!Should_Show_Subtitle(mode, cat, false));
			bool const expected =
				(mode == SubtitleMode::All) ||
				(mode == SubtitleMode::Scenario && cat == SubtitleCategory::Scenario) ||
				(mode == SubtitleMode::System && cat == SubtitleCategory::System);
			CHECK(Should_Show_Subtitle(mode, cat, true) == expected);
		}
	}
}

void Test_Sanitizers_And_Audio_Math(void)
{
	using namespace EvaRegistry;

	double const nan_val = std::numeric_limits<double>::quiet_NaN();
	double const inf_val = std::numeric_limits<double>::infinity();
	float const fnan = std::numeric_limits<float>::quiet_NaN();
	float const finf = std::numeric_limits<float>::infinity();

	CHECK(Near(Sanitize_Delay(-1.0, 0.25f), 0.25));
	CHECK(Near(Sanitize_Delay(nan_val, 0.25f), 0.25));
	CHECK(Near(Sanitize_Delay(inf_val, 0.25f), 0.25));
	CHECK(Near(Sanitize_Delay(0.0, 0.25f), 0.0));
	CHECK(Near(Sanitize_Delay(99.0, 0.25f), 30.0));
	CHECK(Near(Sanitize_Delay(1.5, 0.25f), 1.5));

	CHECK(Near(Sanitize_Volume(-0.1, 1.0f), 1.0));
	CHECK(Near(Sanitize_Volume(nan_val, 1.0f), 1.0));
	CHECK(Near(Sanitize_Volume(inf_val, 1.0f), 1.0));
	CHECK(Near(Sanitize_Volume(0.0, 1.0f), 0.0));
	CHECK(Near(Sanitize_Volume(9.0, 1.0f), 4.0));
	CHECK(Near(Sanitize_Volume(1.75, 1.0f), 1.75));

	CHECK(Near(Sanitize_FShift(0.0, 1.0f), 1.0));
	CHECK(Near(Sanitize_FShift(-2.0, 1.0f), 1.0));
	CHECK(Near(Sanitize_FShift(nan_val, 1.0f), 1.0));
	CHECK(Near(Sanitize_FShift(inf_val, 1.0f), 1.0));
	CHECK(Near(Sanitize_FShift(0.1, 1.0f), 0.25));
	CHECK(Near(Sanitize_FShift(8.0, 1.0f), 4.0));
	CHECK(Near(Sanitize_FShift(1.25, 1.0f), 1.25));

	CHECK(Pitch_Permille(0.0f) == 1000);
	CHECK(Pitch_Permille(-1.0f) == 1000);
	CHECK(Pitch_Permille(fnan) == 1000);
	CHECK(Pitch_Permille(finf) == 1000);
	CHECK(Pitch_Permille(0.5f) == 500);
	CHECK(Pitch_Permille(1.0f) == 1000);
	CHECK(Pitch_Permille(0.1f) == 250);
	CHECK(Pitch_Permille(9.0f) == 4000);

	CHECK(Effective_Volume(0, 1.0f) == 0);
	CHECK(Effective_Volume(-10, 1.0f) == 0);
	CHECK(Effective_Volume(100, 0.0f) == 0);
	CHECK(Effective_Volume(100, -1.0f) == 0);
	CHECK(Effective_Volume(100, fnan) == 0);
	CHECK(Effective_Volume(100, finf) == 0);
	CHECK(Effective_Volume(100, 1.5f) == 150);
	CHECK(Effective_Volume(200, 2.0f) == 255);

	CHECK(Delay_Ticks(0.0f, 15) == 0);
	CHECK(Delay_Ticks(-1.0f, 15) == 0);
	CHECK(Delay_Ticks(fnan, 15) == 0);
	CHECK(Delay_Ticks(finf, 15) == 0);
	CHECK(Delay_Ticks(1.0f, 0) == 0);
	CHECK(Delay_Ticks(0.2f, 15) == 3);
	CHECK(Delay_Ticks(0.5f, 60) == 30);
}

void Test_Registry_Long_Names_Legacy_And_Side_Sounds(void)
{
	using namespace EvaRegistry;

	Registry reg;
	CHECK(!reg.IsCustom);
	CHECK(reg.Entries.empty());

	// Legacy pass-through when not custom.
	static char const * const Legacy[3] = {"EVA_Alpha", "EVA_Beta", "EVA_Gamma"};
	CHECK(reg.Translate_Legacy_Id(0, Legacy, 3) == 0);
	CHECK(reg.Translate_Legacy_Id(2, Legacy, 3) == 2);
	CHECK(reg.Translate_Legacy_Id(-1, Legacy, 3) == -1);
	CHECK(reg.Translate_Legacy_Id(3, Legacy, 3) == -1);

	reg.IsCustom = true;

	Announcement empty_entry;
	empty_entry.Name = "   ";
	CHECK(reg.Add_Entry(empty_entry) == -1);

	// Reordered list relative to legacy table + >32-char name (#409).
	Announcement gamma;
	gamma.Name = "EVA_Gamma";
	gamma.Sound = "gamma_snd";
	gamma.SideSounds.push_back(std::make_pair("Nod", "gamma_nod"));
	gamma.SideSounds.push_back(std::make_pair("GDI", ""));
	int const id_gamma = reg.Add_Entry(gamma);
	CHECK(id_gamma == 0);

	Announcement duplicate;
	duplicate.Name = " eva_gamma ";
	CHECK(reg.Add_Entry(duplicate) == -1);

	std::string const long_name = "VOX_CUSTOM_ANNOUNCEMENT_EXCEEDING_THIRTY_TWO_CHARACTERS_LONG_01";
	CHECK(long_name.size() > 32);
	Announcement long_entry;
	long_entry.Name = long_name;
	int const id_long = reg.Add_Entry(long_entry);
	CHECK(id_long == 1);
	CHECK(reg.Find_By_Name(long_name.c_str()) == id_long);
	CHECK(reg.Find_By_Name("  vox_custom_announcement_exceeding_thirty_two_characters_long_01  ") == id_long);
	CHECK(reg.Validate_Required_Name(long_name.c_str()));
	CHECK(!reg.Validate_Required_Name("none"));
	CHECK(!reg.Validate_Required_Name("<none>"));
	CHECK(!reg.Validate_Required_Name(""));
	CHECK(!reg.Validate_Required_Name(nullptr));
	CHECK(reg.Find_By_Name("none") == -1);
	CHECK(reg.Find_By_Name("<none>") == -1);
	CHECK(reg.Find_By_Name("missing") == -1);

	// Reordered legacy lookup resolves by name; absent legacy entry maps to -1.
	CHECK(reg.Translate_Legacy_Id(2, Legacy, 3) == id_gamma);
	CHECK(reg.Translate_Legacy_Id(0, Legacy, 3) == -1);
	CHECK(reg.Translate_Legacy_Id(0, nullptr, 3) == -1);

	// Side-specific sound override with empty-side and default fallbacks.
	CHECK(reg.Resolve_Sound_Stem(id_gamma, "nod") == "gamma_nod");
	CHECK(reg.Resolve_Sound_Stem(id_gamma, "GDI") == "gamma_snd");
	CHECK(reg.Resolve_Sound_Stem(id_gamma, nullptr) == "gamma_snd");
	CHECK(reg.Resolve_Sound_Stem(id_long, "GDI") == long_name);
	CHECK(reg.Resolve_Sound_Stem(-1, "GDI").empty());
	CHECK(reg.Resolve_Sound_Stem(99, "GDI").empty());

	reg.Reset();
	CHECK(!reg.IsCustom);
	CHECK(reg.Entries.empty());
}

void Test_Priority_Queue_All_Lanes_And_Eviction(void)
{
	using namespace EvaRegistry;

	PriorityQueue pq;
	CHECK(pq.Empty());
	CHECK(pq.Pop_Next() == -1);

	// Duplicate and invalid suppression.
	CHECK(pq.Submit(-1, ControlMode::Queue, PriorityLevel::Critical, false, -1) == PriorityQueue::SubmitResult::DroppedDuplicate);
	CHECK(pq.Submit(5, ControlMode::Queue, PriorityLevel::Critical, false, 5) == PriorityQueue::SubmitResult::DroppedDuplicate);

	// Standard slot replacement and suppression.
	CHECK(pq.Submit(10, ControlMode::Standard, PriorityLevel::Normal, false, -1) == PriorityQueue::SubmitResult::Queued);
	CHECK(pq.Contains(10));
	CHECK(pq.Submit(10, ControlMode::Queue, PriorityLevel::Critical, false, -1) == PriorityQueue::SubmitResult::DroppedDuplicate);
	CHECK(pq.Submit(11, ControlMode::Standard, PriorityLevel::Normal, false, -1) == PriorityQueue::SubmitResult::DroppedLowerPriority);
	CHECK(pq.Submit(12, ControlMode::Standard, PriorityLevel::Important, false, -1) == PriorityQueue::SubmitResult::Queued);
	CHECK(!pq.Contains(10));
	CHECK(pq.Contains(12));

	// Critical item in NormalQueue blocks incoming Standard.
	CHECK(pq.Submit(20, ControlMode::Queue, PriorityLevel::Critical, false, -1) == PriorityQueue::SubmitResult::Queued);
	CHECK(pq.Submit(13, ControlMode::Standard, PriorityLevel::Critical, false, -1) == PriorityQueue::SubmitResult::DroppedLowerPriority);

	// QueuedInterrupt clears StandardSlot and takes precedence on pop.
	CHECK(pq.Submit(30, ControlMode::QueuedInterrupt, PriorityLevel::Low, false, -1) == PriorityQueue::SubmitResult::Queued);
	CHECK(!pq.Contains(12));
	CHECK(pq.Submit(31, ControlMode::Standard, PriorityLevel::Critical, false, -1) == PriorityQueue::SubmitResult::DroppedLowerPriority);

	// urgent_now upgrades non-Interrupt to QueuedInterrupt without returning InterruptNow.
	CHECK(pq.Submit(32, ControlMode::Queue, PriorityLevel::Important, true, -1) == PriorityQueue::SubmitResult::Queued);
	CHECK(pq.Submit(33, ControlMode::Standard, PriorityLevel::Normal, true, -1) == PriorityQueue::SubmitResult::Queued);

	// Pop ordering: InterruptQueue (priority DESC, FIFO tie) then NormalQueue.
	CHECK(pq.Pop_Next() == 32); // Important
	CHECK(pq.Pop_Next() == 33); // Normal
	CHECK(pq.Pop_Next() == 30); // Low
	CHECK(pq.Pop_Next() == 20); // NormalQueue Critical
	CHECK(pq.Empty());

	// Standard pops before NormalQueue when InterruptQueue is empty.
	CHECK(pq.Submit(40, ControlMode::Queue, PriorityLevel::Important, false, -1) == PriorityQueue::SubmitResult::Queued);
	CHECK(pq.Submit(41, ControlMode::Standard, PriorityLevel::Low, false, -1) == PriorityQueue::SubmitResult::Queued);
	CHECK(pq.Pop_Next() == 41);
	CHECK(pq.Pop_Next() == 40);
	CHECK(pq.Empty());

	// Capacity-16 eviction in NormalQueue.
	for (int i = 0; i < PriorityQueue::MAX_QUEUE; ++i) {
		PriorityLevel const prio = (i == 3) ? PriorityLevel::Low : PriorityLevel::Normal;
		CHECK(pq.Submit(100 + i, ControlMode::Queue, prio, false, -1) == PriorityQueue::SubmitResult::Queued);
	}
	CHECK(static_cast<int>(pq.NormalQueue.size()) == PriorityQueue::MAX_QUEUE);
	CHECK(pq.Submit(200, ControlMode::Queue, PriorityLevel::Low, false, -1) == PriorityQueue::SubmitResult::DroppedLowerPriority);
	CHECK(pq.Submit(201, ControlMode::Queue, PriorityLevel::Normal, false, -1) == PriorityQueue::SubmitResult::Queued);
	CHECK(!pq.Contains(103)); // Lowest-priority entry evicted.
	CHECK(pq.Contains(201));
	CHECK(static_cast<int>(pq.NormalQueue.size()) == PriorityQueue::MAX_QUEUE);

	// Interrupt clears everything and returns InterruptNow even with urgent_now.
	CHECK(pq.Submit(300, ControlMode::Standard, PriorityLevel::Normal, false, -1) == PriorityQueue::SubmitResult::Queued);
	CHECK(pq.Submit(999, ControlMode::Interrupt, PriorityLevel::Critical, true, -1) == PriorityQueue::SubmitResult::InterruptNow);
	CHECK(!pq.Contains(300));
	CHECK(!pq.Contains(201));
	CHECK(pq.Pop_Next() == 999);
	CHECK(pq.Empty());
}

void Test_Resolve_Named_Action_Arg(void)
{
	using namespace EvaRegistry;

	int calls = 0;
	auto lookup = [&calls](char const * s) -> int {
		++calls;
		if (std::strcmp(s, "VOX_WIN") == 0) return(42);
		return(-1);
	};

	CHECK(Resolve_Named_Action_Arg(nullptr, lookup, -99) == -99);
	CHECK(Resolve_Named_Action_Arg("", lookup, -99) == -99);
	CHECK(Resolve_Named_Action_Arg("   ", lookup, -99) == -99);
	CHECK(Resolve_Named_Action_Arg("none", lookup, -99) == -99);
	CHECK(Resolve_Named_Action_Arg(" NONE ", lookup, -99) == -99);
	CHECK(Resolve_Named_Action_Arg("<none>", lookup, -99) == -99);
	CHECK(calls == 0);

	CHECK(Resolve_Named_Action_Arg("  VOX_WIN  ", lookup, -99) == 42);
	CHECK(calls == 1);
	CHECK(Resolve_Named_Action_Arg("VOX_MISSING", lookup, -99) == -1);
	CHECK(calls == 2);
}

}

int main(void)
{
	Test_Parsers_And_Subtitle_Truth_Table();
	Test_Sanitizers_And_Audio_Math();
	Test_Registry_Long_Names_Legacy_And_Side_Sounds();
	Test_Priority_Queue_All_Lanes_And_Eviction();
	Test_Resolve_Named_Action_Arg();

	if (g_failures > 0) {
		std::fprintf(stderr, "EvaRegistryTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("EvaRegistryTest PASSED\n");
	return(0);
}
