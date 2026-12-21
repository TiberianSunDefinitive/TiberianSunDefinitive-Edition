#include "harvscatter.h"
#include "multitibstorage.h"
#include "resourcepips.h"

#include <cstdio>

namespace {

int g_failures = 0;

void Check(bool ok, char const * expr, int line)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
		++g_failures;
	}
}

#define CHECK(expr) Check((expr), #expr, __LINE__)

void Test_Builtins_And_Negative_Values(void)
{
	MultiTibStorage::SlotStore s;
	CHECK(s.Slot_Count() == MultiTibStorage::BUILTIN_SLOTS);
	CHECK(s.Get_Total_Amount() == 0);
	CHECK(s.First_Used_Slot() == -1);
	CHECK(s.Get_Amount(-1) == 0);
	CHECK(s.Get_Amount(4) == 0);
	CHECK(s.Get_Amount(999) == 0);

	CHECK(s.Increase_Amount(10, 0) == 10);
	CHECK(s.Increase_Amount(5, 1) == 5);
	CHECK(s.Increase_Amount(-3, 2) == -3);
	CHECK(s.Increase_Amount(2, 3) == 2);
	CHECK(s.Slot_Count() == MultiTibStorage::BUILTIN_SLOTS);
	CHECK(s.Extra.empty());
	CHECK(s.Get_Total_Amount() == 14);
	CHECK(s.First_Used_Slot() == 0);

	int const values[6] = {25, 50, 75, 100, 200, 300};
	auto val_fn = [&values](int i) { return(values[i]); };
	// Negative slot 2 contributes 0 to Get_Total_Value.
	CHECK(s.Get_Total_Value(4, val_fn) == 10 * 25 + 5 * 50 + 2 * 100);
	CHECK(s.Get_Total_Value(2, val_fn) == 10 * 25 + 5 * 50);

	CHECK(s.Decrease_Amount(4, 0) == 4);
	CHECK(s.Get_Amount(0) == 6);
	CHECK(s.Decrease_Amount(99, 1) == 5);
	CHECK(s.Get_Amount(1) == 0);
	CHECK(s.Decrease_Amount(1, 1) == 0);
	CHECK(s.Decrease_Amount(1, -1) == 0);
	CHECK(s.Decrease_Amount(1, 255) == 0);
}

void Test_Extended_Slots_5_8_16(void)
{
	MultiTibStorage::SlotStore s;
	CHECK(s.Increase_Amount(0, 12) == 0);
	CHECK(s.Extra.empty());

	CHECK(s.Increase_Amount(4, 4) == 4);   // 5th type
	CHECK(s.Increase_Amount(7, 7) == 7);   // 8th type
	CHECK(s.Increase_Amount(3, 15) == 3);  // 16th type
	CHECK(s.Slot_Count() == 16);
	CHECK(s.Get_Amount(4) == 4);
	CHECK(s.Get_Amount(5) == 0);
	CHECK(s.Get_Amount(7) == 7);
	CHECK(s.Get_Amount(15) == 3);
	CHECK(s.Get_Total_Amount() == 14);
	CHECK(s.First_Used_Slot() == 4);

	auto val_fn = [](int i) { return((i + 1) * 10); };
	CHECK(s.Get_Total_Value(16, val_fn) == 4 * 50 + 7 * 80 + 3 * 160);
	CHECK(s.Get_Total_Value(8, val_fn) == 4 * 50 + 7 * 80);

	// Out-of-bounds rejection.
	CHECK(s.Increase_Amount(10, -1) == 0);
	CHECK(s.Increase_Amount(10, MultiTibStorage::MAX_SLOTS) == 0);
	CHECK(s.Decrease_Amount(10, MultiTibStorage::MAX_SLOTS) == 0);

	// Decreasing highest slot trims trailing zeros.
	CHECK(s.Decrease_Amount(10, 15) == 3);
	CHECK(s.Slot_Count() == 8);
	CHECK(s.Decrease_Amount(7, 7) == 7);
	CHECK(s.Slot_Count() == 5);
	CHECK(s.Decrease_Amount(4, 4) == 4);
	CHECK(s.Extra.empty());
	CHECK(s.First_Used_Slot() == -1);

	s.Increase_Amount(2, 0);
	s.Increase_Amount(5, 9);
	s.Reset();
	CHECK(s.Get_Total_Amount() == 0);
	CHECK(s.Extra.empty());
}

void Test_Arithmetic_Mismatched_Sizes_And_Validation(void)
{
	MultiTibStorage::SlotStore a;
	MultiTibStorage::SlotStore b;
	a.Increase_Amount(5, 0);
	a.Increase_Amount(3, 4);
	b.Increase_Amount(2, 0);
	b.Increase_Amount(4, 7);
	b.Increase_Amount(1, 2);

	MultiTibStorage::SlotStore sum = a.Add(b);
	CHECK(sum.Get_Amount(0) == 7);
	CHECK(sum.Get_Amount(2) == 1);
	CHECK(sum.Get_Amount(4) == 3);
	CHECK(sum.Get_Amount(7) == 4);
	CHECK(sum.Get_Total_Amount() == 15);

	MultiTibStorage::SlotStore diff = sum.Sub(b);
	CHECK(diff.Get_Amount(0) == 5);
	CHECK(diff.Get_Amount(2) == 0);
	CHECK(diff.Get_Amount(4) == 3);
	CHECK(diff.Get_Amount(7) == 0);
	CHECK(diff.Slot_Count() == 5);

	a.Add_In_Place(b);
	CHECK(a.Get_Amount(7) == 4);
	a.Sub_In_Place(b);
	CHECK(a.Get_Amount(0) == 5);
	CHECK(a.Get_Amount(4) == 3);
	CHECK(a.Slot_Count() == 5);

	CHECK(MultiTibStorage::Extra_Count_Valid(0));
	CHECK(MultiTibStorage::Extra_Count_Valid(MultiTibStorage::MAX_SLOTS - MultiTibStorage::BUILTIN_SLOTS));
	CHECK(!MultiTibStorage::Extra_Count_Valid(-1));
	CHECK(!MultiTibStorage::Extra_Count_Valid(MultiTibStorage::MAX_SLOTS - MultiTibStorage::BUILTIN_SLOTS + 1));
}

void Test_ResourcePips_And_HarvScatter_Extended(void)
{
	ResourcePips::TypeSlot slots[6]{};
	for (int i = 0; i < 6; ++i) {
		slots[i].Amount = 10;
		slots[i].PipIndex = i + 1;
		slots[i].DrawOrder = i;
	}
	ResourcePips::DrawPlan const plan = ResourcePips::Allocate_Pips(slots, 6, 6);
	CHECK(plan.SlotCount == 6);
	for (int i = 0; i < 6; ++i) {
		CHECK(plan.PipIndex[static_cast<size_t>(i)] == i + 1);
		CHECK(plan.PipCount[static_cast<size_t>(i)] == 1);
	}

	int carried[6] = {0, 0, 0, 0, 10, 10};
	HarvScatter::Plan const splan = HarvScatter::Build_Plan(carried, 6, 20);
	CHECK(splan.Count == HarvScatter::MAX_CELLS);
	int c4 = 0;
	int c5 = 0;
	for (int i = 0; i < splan.Count; ++i) {
		if (splan.Cells[static_cast<size_t>(i)] == 4) ++c4;
		if (splan.Cells[static_cast<size_t>(i)] == 5) ++c5;
	}
	CHECK(c4 + c5 == HarvScatter::MAX_CELLS);
	CHECK(c4 >= 4 && c5 >= 4);
}

}

int main(void)
{
	Test_Builtins_And_Negative_Values();
	Test_Extended_Slots_5_8_16();
	Test_Arithmetic_Mismatched_Sizes_And_Validation();
	Test_ResourcePips_And_HarvScatter_Extended();

	if (g_failures > 0) {
		std::fprintf(stderr, "MultiTibStorageTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("MultiTibStorageTest PASSED\n");
	return(0);
}
