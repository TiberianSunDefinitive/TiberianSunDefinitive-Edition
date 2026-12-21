/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #458 (PipIndex, PipDrawOrder and WeedPipIndex).

#include "resourcepips.h"
#include "tibmix.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

std::string Read_File(char const * relative_path)
{
	std::string const full = std::string(OPENTS_SOURCE_DIR) + "/" + relative_path;
	std::ifstream file(full, std::ios::binary);
	if (!file) {
		return {};
	}
	return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

std::string Slice_Function(std::string const & src, char const * start_marker, char const * end_marker)
{
	std::size_t const start = src.find(start_marker);
	if (start == std::string::npos) {
		return {};
	}
	std::size_t const end = src.find(end_marker, start);
	if (end == std::string::npos) {
		return src.substr(start);
	}
	return src.substr(start, end - start);
}

void Test_Defaults(void)
{
	Check(ResourcePips::Default_Pip_Index(0) == PIP_GREEN
		&& ResourcePips::Default_Pip_Draw_Order(0) == 1,
		"slot 0 defaults to PIP_GREEN with draw order 1");
	for (int slot = 1; slot < 4; slot++) {
		Check(ResourcePips::Default_Pip_Index(slot) == PIP_BLUE
			&& ResourcePips::Default_Pip_Draw_Order(slot) == 0,
			"non-zero slot defaults to PIP_BLUE with draw order 0");
	}
	Check(ResourcePips::DEFAULT_WEED_PIP_INDEX == PIP_GREEN,
		"default WeedPipIndex is PIP_GREEN");
}

void Test_Split_Parity(void)
{
	bool parity_ok = true;
	for (int pips = 0; pips <= 10; pips++) {
		for (int green = 0; green <= 20; green += 2) {
			for (int other = 0; other <= 20; other += 2) {
				int expected_blue = 0;
				int expected_green = 0;
				TibMix::Split_Pips(pips, green, other, expected_blue, expected_green);

				ResourcePips::TypeSlot slots[2] = {
					{green, ResourcePips::Default_Pip_Index(0), ResourcePips::Default_Pip_Draw_Order(0)},
					{other, ResourcePips::Default_Pip_Index(1), ResourcePips::Default_Pip_Draw_Order(1)}
				};
				ResourcePips::DrawPlan const plan = ResourcePips::Allocate_Pips(slots, 2, pips);
				if (pips == 0 || (green == 0 && other == 0)) {
					if (plan.SlotCount != 0) {
						parity_ok = false;
					}
					continue;
				}
				if (plan.SlotCount != 2
					|| plan.PipIndex[0] != PIP_BLUE || plan.PipCount[0] != expected_blue
					|| plan.PipIndex[1] != PIP_GREEN || plan.PipCount[1] != expected_green) {
					parity_ok = false;
				}
			}
		}
	}
	Check(parity_ok, "2-slot allocation matches TibMix::Split_Pips including 50/50 ties");
}

void Test_Multi_Slot_And_Bounds(void)
{
	ResourcePips::TypeSlot slots[4] = {
		{10, PIP_GREEN, 3},
		{10, PIP_BLUE, 1},
		{10, PIP_RED, 1},
		{10, PIP_YELLOW, 2}
	};
	ResourcePips::DrawPlan const tie = ResourcePips::Allocate_Pips(slots, 4, 2);
	Check(tie.SlotCount == 4
		&& tie.PipIndex[0] == PIP_BLUE && tie.PipCount[0] == 1
		&& tie.PipIndex[1] == PIP_RED && tie.PipCount[1] == 1
		&& tie.PipIndex[2] == PIP_YELLOW && tie.PipCount[2] == 0
		&& tie.PipIndex[3] == PIP_GREEN && tie.PipCount[3] == 0,
		"4-slot tie-break sorts by (DrawOrder, slot index)");

	ResourcePips::TypeSlot neg_slots[2] = {{-5, PIP_RED, 0}, {0, PIP_BLUE, 1}};
	Check(ResourcePips::Allocate_Pips(neg_slots, 2, 5).SlotCount == 0,
		"non-positive total amount produces empty draw plan");
	Check(ResourcePips::Compute_Total_Pips(10, 0, 5) == 0,
		"zero capacity produces 0 pips");
	Check(ResourcePips::Compute_Total_Pips(0, 100, 5) == 0,
		"empty storage produces 0 pips");
	Check(ResourcePips::Compute_Total_Pips(150, 100, 5) == 5,
		"over-capacity clamps total pips to max_pips");
	Check(ResourcePips::Compute_Total_Pips(50, 100, 5) == 3,
		"half-full odd max_pips rounds up at 0.5");
}

void Test_Resolve_Pip_Frame(void)
{
	auto const hd_empty = ResourcePips::Resolve_Pip_Frame(PIP_EMPTY, 10, true);
	Check(hd_empty.UseHd && hd_empty.Frame == PIP_EMPTY, "HD empty pip stays HD PIP_EMPTY");
	auto const cl_empty = ResourcePips::Resolve_Pip_Frame(PIP_EMPTY, 10, false);
	Check(!cl_empty.UseHd && cl_empty.Frame == PIP_EMPTY, "classic empty pip stays PIP_EMPTY");
	auto const no_shape = ResourcePips::Resolve_Pip_Frame(PIP_EMPTY, 0, false);
	Check(!no_shape.UseHd && no_shape.Frame == -1, "classic draw with 0 frames skips drawing");

	auto const hd_stock = ResourcePips::Resolve_Pip_Frame(PIP_BLUE, 10, true);
	Check(hd_stock.UseHd && hd_stock.Frame == PIP_BLUE, "HD stock pip uses HD indicator");
	auto const hd_custom = ResourcePips::Resolve_Pip_Frame(7, 10, true);
	Check(!hd_custom.UseHd && hd_custom.Frame == 7, "in-bounds custom pip >= 6 uses SHP even when HD active");
	auto const hd_oob = ResourcePips::Resolve_Pip_Frame(20, 10, true);
	Check(hd_oob.UseHd && hd_oob.Frame == PIP_GREEN, "out-of-bounds custom pip falls back to HD PIP_GREEN");
	auto const cl_oob = ResourcePips::Resolve_Pip_Frame(20, 10, false);
	Check(!cl_oob.UseHd && cl_oob.Frame == PIP_GREEN, "classic out-of-bounds pip falls back to PIP_GREEN");
	auto const neg = ResourcePips::Resolve_Pip_Frame(-5, 10, false);
	Check(!neg.UseHd && neg.Frame == PIP_GREEN, "negative pip below PIP_EMPTY falls back to PIP_GREEN");
}

void Test_Source_Contracts(void)
{
	std::string const techno = Read_File("code/techno.cpp");
	Check(techno.find("Draw_Resource_Pip_Row(") != std::string::npos
		&& techno.find("ResourcePips::Resolve_Pip_Frame") != std::string::npos
		&& techno.find("ResourcePips::Allocate_Pips") != std::string::npos,
		"techno.cpp routes building and unit storage pips through ResourcePips");

	std::string const tib = Read_File("code/tiberium.cpp");
	std::string const crc = Slice_Function(tib, "void TiberiumClass::Compute_CRC", "HRESULT STDMETHODCALLTYPE TiberiumClass::GetClassID");
	std::string const ser = Slice_Function(tib, "void TiberiumClass::Serialize", "void TiberiumClass::Detach");
	Check(tib.find("\"PipIndex\"") != std::string::npos
		&& tib.find("\"PipDrawOrder\"") != std::string::npos
		&& tib.find("TiberiumClass::Read_Local_Pips") != std::string::npos
		&& crc.find("PipIndex") == std::string::npos && crc.find("PipDrawOrder") == std::string::npos
		&& ser.find("PipIndex") == std::string::npos && ser.find("PipDrawOrder") == std::string::npos,
		"tiberium.cpp reads PipIndex/PipDrawOrder without CRC or Serialize changes");

	std::string const rules = Read_File("code/rules.cpp");
	Check(rules.find("\"WeedPipIndex\"") != std::string::npos
		&& rules.find("Tiberiums[i]->Read_Local_Pips(ini);") != std::string::npos,
		"rules.cpp reads WeedPipIndex and restores Tiberium pip settings");
}

}

int main(void)
{
	Test_Defaults();
	Test_Split_Parity();
	Test_Multi_Slot_And_Bounds();
	Test_Resolve_Pip_Frame();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
