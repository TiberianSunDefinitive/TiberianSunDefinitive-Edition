/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Band-box selection filtering (groupselect.h).

#include "groupselect.h"

#include <cstdio>
#include <vector>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

namespace {

struct FakeObject {
	int Id;
	bool Filtered;
	bool AlreadySelected = false;
	bool Selectable = true;
	bool Alive = true;
	bool Selected = false;
	int KillTargetId = -1;
	int UnselectTargetId = -1;
};

struct RunResult {
	std::vector<int> NewlySelected;
	std::vector<int> TrySelectCalls;
	std::vector<int> TriggeredWithVoice;
	int Acknowledged = -1;
	int AckCount = 0;
	bool FinalVoice = false;
	bool VoiceDuringAck = false;
};

RunResult Run_Scenario(std::vector<FakeObject> & objs, bool skip_filtered)
{
	RunResult res;
	bool voice = true;
	auto find = [&](int id) -> FakeObject * {
		for (FakeObject & o : objs) {
			if (o.Id == id) {
				return(&o);
			}
		}
		return(nullptr);
	};

	GroupSelect::Run_Band_Selection(
		objs,
		skip_filtered,
		[](FakeObject const & o) { return(o.Filtered); },
		[&](FakeObject & o) {
			res.TrySelectCalls.push_back(o.Id);
			if (!o.Alive || !o.Selectable || o.AlreadySelected || o.Selected) {
				return(false);
			}
			o.Selected = true;
			res.NewlySelected.push_back(o.Id);
			res.TriggeredWithVoice.push_back(voice ? 1 : 0);
			if (o.KillTargetId >= 0) {
				if (FakeObject * target = find(o.KillTargetId)) {
					target->Alive = false;
				}
			}
			if (o.UnselectTargetId >= 0) {
				if (FakeObject * target = find(o.UnselectTargetId)) {
					target->Selected = false;
				}
			}
			return(true);
		},
		[](FakeObject const & o) { return(o.Alive && o.Selected); },
		[&](FakeObject const & o) {
			res.Acknowledged = o.Id;
			res.AckCount++;
			res.VoiceDuringAck = voice;
		},
		[&](bool allow) { voice = allow; });
	res.FinalVoice = voice;
	return(res);
}

void Test_Predicates()
{
	Check(!GroupSelect::Is_Filtered(false, false, false, false), "unflagged non-harvester is not filtered");
	Check(GroupSelect::Is_Filtered(true, true, false, false), "type flag filters when FilterBandBoxSelection is on");
	Check(!GroupSelect::Is_Filtered(false, true, false, false), "type flag is ignored when FilterBandBoxSelection is off");
	Check(GroupSelect::Is_Filtered(false, false, true, true), "harvester is filtered when BoxSelectSkipsHarvesters is on");
	Check(!GroupSelect::Is_Filtered(true, false, false, true), "harvester is not filtered when BoxSelectSkipsHarvesters is off");
	Check(GroupSelect::Is_Filtered(true, true, true, true), "both flags together still filter");

	// Fresh bands (no existing selection).
	Check(GroupSelect::Skips_Filtered(false, false, false, true), "fresh mixed band skips filtered types");
	Check(!GroupSelect::Skips_Filtered(false, false, false, false), "fresh filtered-only band keeps filtered types");
	Check(!GroupSelect::Skips_Filtered(true, false, false, true), "Alt skips filter on fresh mixed band");
	Check(!GroupSelect::Skips_Filtered(true, false, false, false), "Alt keeps filtered types on fresh filtered-only band");

	// Shift additive bands.
	Check(GroupSelect::Skips_Filtered(false, true, false, true), "additive mixed band without filtered selected skips filtered");
	Check(GroupSelect::Skips_Filtered(false, true, false, false), "additive filtered-only band without filtered selected skips filtered");
	Check(!GroupSelect::Skips_Filtered(false, true, true, true), "additive mixed band with filtered selected keeps filtered");
	Check(!GroupSelect::Skips_Filtered(false, true, true, false), "additive filtered-only band with filtered selected keeps filtered");
	Check(!GroupSelect::Skips_Filtered(true, true, false, true), "Alt skips filter on additive mixed band");
	Check(!GroupSelect::Skips_Filtered(true, true, false, false), "Alt skips filter on additive filtered-only band");

	using GroupSelect::Kind;
	auto const kind = [](Kind k) { return(k); };
	std::vector<Kind> const unfiltered_first = {Kind::UNFILTERED, Kind::FILTERED, Kind::FILTERED};
	std::vector<Kind> const filtered_first = {Kind::FILTERED, Kind::NOT_SELECTABLE, Kind::UNFILTERED};
	std::vector<Kind> const filtered_only = {Kind::FILTERED, Kind::NOT_SELECTABLE, Kind::FILTERED};
	Check(GroupSelect::Sweep_Has_Unfiltered(unfiltered_first, kind), "an unfiltered unit before filtered entries counts");
	Check(GroupSelect::Sweep_Has_Unfiltered(filtered_first, kind), "an unfiltered unit after filtered entries counts");
	Check(!GroupSelect::Sweep_Has_Unfiltered(filtered_only, kind), "filtered and unselectable entries alone have no unfiltered");
	Check(!GroupSelect::Sweep_Has_Unfiltered(std::vector<Kind>{}, kind), "an empty box holds no unfiltered entry");
}

void Test_Run_Band_Selection()
{
	// Fresh mixed band: skips filtered without calling try_select, speaks first unfiltered.
	{
		std::vector<FakeObject> objs = {{1, true}, {2, false}, {3, false}, {4, true}};
		bool const skip = GroupSelect::Skips_Filtered(false, false, false, true);
		RunResult const r = Run_Scenario(objs, skip);
		Check(r.TrySelectCalls == (std::vector<int>{2, 3}), "mixed fresh band does not attempt filtered entries");
		Check(r.NewlySelected == (std::vector<int>{2, 3}), "mixed fresh band selects only unfiltered entries");
		Check(r.Acknowledged == 2 && r.AckCount == 1 && r.VoiceDuringAck && r.FinalVoice, "mixed fresh band acknowledges first unfiltered entry");
		Check(r.TriggeredWithVoice == (std::vector<int>{0, 0}), "selection triggers run while voice is muted");
	}

	// Fresh filtered-only band: selects and acknowledges first filtered entry.
	{
		std::vector<FakeObject> objs = {{10, true}, {11, true}};
		bool const skip = GroupSelect::Skips_Filtered(false, false, false, false);
		RunResult const r = Run_Scenario(objs, skip);
		Check(r.NewlySelected == (std::vector<int>{10, 11}), "filtered-only fresh band selects filtered entries");
		Check(r.Acknowledged == 10 && r.AckCount == 1 && r.FinalVoice, "filtered-only fresh band acknowledges first entry");
	}

	// Shift band skips already-selected objects when picking who speaks.
	{
		std::vector<FakeObject> objs = {{1, false, true}, {2, false, false}, {3, false, false}};
		RunResult const r = Run_Scenario(objs, true);
		Check(r.NewlySelected == (std::vector<int>{2, 3}), "shift band selects only unselected entries");
		Check(r.Acknowledged == 2 && r.AckCount == 1 && r.FinalVoice, "shift band acknowledges first newly selected entry");
	}

	// Shift band where every matching entry is already selected stays silent.
	{
		std::vector<FakeObject> objs = {{1, false, true}, {2, false, true}};
		RunResult const r = Run_Scenario(objs, true);
		Check(r.NewlySelected.empty() && r.AckCount == 0 && r.FinalVoice, "shift band with no new selections is silent");
	}

	// Shift band adding filtered-only to an unfiltered selection selects nothing and stays silent.
	{
		std::vector<FakeObject> objs = {{1, true}, {2, true}};
		bool const skip = GroupSelect::Skips_Filtered(false, true, false, false);
		RunResult const r = Run_Scenario(objs, skip);
		Check(r.TrySelectCalls.empty() && r.NewlySelected.empty() && r.AckCount == 0 && r.FinalVoice, "additive filtered-only without filtered selected is empty and silent");
	}

	// Shift band adding to a selection that already contains a filtered object keeps filtered entries.
	{
		std::vector<FakeObject> objs = {{1, true, true}, {2, true, false}, {3, false, false}};
		bool const skip = GroupSelect::Skips_Filtered(false, true, true, true);
		RunResult const r = Run_Scenario(objs, skip);
		Check(r.NewlySelected == (std::vector<int>{2, 3}), "additive band with filtered selected adds new filtered entries");
		Check(r.Acknowledged == 2 && r.AckCount == 1 && r.FinalVoice, "additive band acknowledges first newly selected filtered entry");
	}

	// Alt bypass includes filtered and unfiltered entries in sweep order.
	{
		std::vector<FakeObject> objs = {{1, true}, {2, false}};
		bool const skip = GroupSelect::Skips_Filtered(true, false, false, true);
		RunResult const r = Run_Scenario(objs, skip);
		Check(r.NewlySelected == (std::vector<int>{1, 2}), "Alt bypass selects filtered and unfiltered entries");
		Check(r.Acknowledged == 1 && r.AckCount == 1 && r.FinalVoice, "Alt bypass acknowledges first entry in sweep order");
	}

	// First newly selected candidate removed by its own trigger -> second speaks.
	{
		std::vector<FakeObject> objs = {{1, false, false, true, true, false, 1}, {2, false}};
		RunResult const r = Run_Scenario(objs, true);
		Check(r.Acknowledged == 2 && r.AckCount == 1 && r.FinalVoice, "if first candidate is removed by its trigger, next speaks");
	}

	// First newly selected candidate unselected by a later candidate's trigger -> next surviving speaks.
	{
		std::vector<FakeObject> objs = {{1, false}, {2, false, false, true, true, false, -1, 1}, {3, false}};
		RunResult const r = Run_Scenario(objs, true);
		Check(r.Acknowledged == 2 && r.AckCount == 1 && r.FinalVoice, "if first candidate is unselected by later trigger, next speaks");
	}

	// Trigger destroys a later candidate before its turn -> later candidate is not selected.
	{
		std::vector<FakeObject> objs = {{1, false, false, true, true, false, 2}, {2, false}, {3, false}};
		RunResult const r = Run_Scenario(objs, true);
		Check(r.NewlySelected == (std::vector<int>{1, 3}), "candidate destroyed by earlier trigger is not selected");
		Check(r.Acknowledged == 1 && r.AckCount == 1 && r.FinalVoice, "first surviving candidate speaks after killing later one");
	}

	// All newly selected candidates removed by triggers -> silent, voice restored.
	{
		std::vector<FakeObject> objs = {{1, false, false, true, true, false, 1}, {2, false, false, true, true, false, 2}};
		RunResult const r = Run_Scenario(objs, true);
		Check(r.AckCount == 0 && r.FinalVoice, "band with all new selections removed is silent and restores voice");
	}

	// Empty or fully rejected band -> silent, voice restored.
	{
		std::vector<FakeObject> empty;
		RunResult const r1 = Run_Scenario(empty, true);
		Check(r1.AckCount == 0 && r1.FinalVoice, "empty band is silent and restores voice");

		std::vector<FakeObject> rejected = {{1, false, false, false}, {2, false, false, false}};
		RunResult const r2 = Run_Scenario(rejected, true);
		Check(r2.NewlySelected.empty() && r2.AckCount == 0 && r2.FinalVoice, "fully rejected band is silent and restores voice");
	}
}

}

int main()
{
	Test_Predicates();
	Test_Run_Band_Selection();
	return(Failures == 0 ? 0 : 1);
}
