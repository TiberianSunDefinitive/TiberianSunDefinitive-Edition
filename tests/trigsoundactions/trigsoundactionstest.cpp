/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "trigsound.h"

#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

struct FakeObject
{
	int Id = 0;
};

}

int main()
{
	// Sound index validation against loaded Vocs count.
	Check(!TrigSound::Is_Valid_Sound_Index(-1, 10), "negative sound index is invalid");
	Check(TrigSound::Is_Valid_Sound_Index(0, 10), "index 0 is valid when voc_count > 0");
	Check(TrigSound::Is_Valid_Sound_Index(9, 10), "last valid sound index is accepted");
	Check(!TrigSound::Is_Valid_Sound_Index(10, 10), "index equal to voc_count is invalid");
	Check(!TrigSound::Is_Valid_Sound_Index(0, 0), "empty Vocs table rejects index 0");
	Check(!TrigSound::Is_Valid_Sound_Index(0, -3), "negative voc_count rejects index 0");

	FakeObject a{1};
	FakeObject b{2};
	Coord c1(100, 200, 0);
	Coord c2(300, 400, 0);

	std::vector<int> stopped;
	auto stop_fn = [&](int handle) {
		stopped.push_back(handle);
	};

	TrigSound::Registry<FakeObject *> reg;
	reg.Record(&a, c1, static_cast<VocType>(1), 10);
	reg.Record(&a, c1, static_cast<VocType>(2), 11);
	reg.Record(&b, c2, static_cast<VocType>(3), 12);
	reg.Record(nullptr, c1, static_cast<VocType>(4), 13);
	Check(reg.Count() == 4, "recorded four entries");

	// Stop_Matching removes every matching entry and stops its handle.
	int const removed_c1 = reg.Stop_Matching(
		[&](TrigSound::EntryData<FakeObject *> const & entry) {
			return(entry.Location == c1 && entry.Target == &a);
		},
		stop_fn);
	Check(removed_c1 == 2, "Stop_Matching removed both entries on target a at c1");
	Check(reg.Count() == 2, "two non-matching entries remain");
	Check(stopped.size() == 2 && stopped[0] == 11 && stopped[1] == 10, "Stop_Matching stopped matching handles");

	// Stop_Matching returning 0 leaves registry untouched.
	int const removed_none = reg.Stop_Matching(
		[](TrigSound::EntryData<FakeObject *> const & entry) {
			return(entry.Handle == 999);
		},
		stop_fn);
	Check(removed_none == 0 && reg.Count() == 2 && stopped.size() == 2, "non-matching Stop_Matching is a no-op");

	// Replace_Target stops prior sounds on the same target and records the new handle.
	stopped.clear();
	reg.Record(&b, c2, static_cast<VocType>(5), 14);
	Check(reg.Count() == 3, "second sound recorded on target b");
	reg.Replace_Target(&b, c2, static_cast<VocType>(6), 15, stop_fn);
	Check(stopped.size() == 2 && stopped[0] == 14 && stopped[1] == 12, "Replace_Target stopped both prior entries on target b");
	Check(reg.Count() == 2, "registry holds fixed entry plus replacement on target b");
	Check(reg.Items().back().Target == &b && reg.Items().back().Handle == 15 && reg.Items().back().Sound == static_cast<VocType>(6), "replacement entry is recorded with new sound and handle");

	// Clear_All stops remaining handles.
	stopped.clear();
	reg.Clear_All(stop_fn);
	Check(reg.Count() == 0 && stopped.size() == 2, "Clear_All stops and clears remaining entries");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
