/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #416 (production modifier-key batches).

#include "buildqueue.h"
#include "prodbatch.h"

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

void Test_Produce_Count(void)
{
	Check(ProdBatch::Produce_Count(false, false) == 1, "non-building plain click produces 1");
	Check(ProdBatch::Produce_Count(false, true) == 5, "non-building Shift click produces 5");
	Check(ProdBatch::Produce_Count(true, false) == 1, "building plain click produces 1");
	Check(ProdBatch::Produce_Count(true, true) == 1, "building Shift click produces 1");
}

void Test_Clamp_Batch_Count(void)
{
	Check(ProdBatch::Clamp_Batch_Count(0) == 0, "clamp 0 returns 0");
	Check(ProdBatch::Clamp_Batch_Count(-5) == 0, "clamp negative returns 0");
	Check(ProdBatch::Clamp_Batch_Count(5) == 5, "clamp 5 returns 5");
	Check(ProdBatch::Clamp_Batch_Count(128) == 128, "clamp at cap returns 128");
	Check(ProdBatch::Clamp_Batch_Count(500) == 128, "clamp above cap returns 128");
	Check(ProdBatch::Clamp_Batch_Count(10, 0) == 0, "clamp with zero cap returns 0");
}

void Test_Right_Click_Decisions(void)
{
	using A = ProdBatch::RightClickAction;

	// Active factory building, 0 queued.
	auto d = ProdBatch::Resolve_Right_Click(false, true, true, 0, 1, false, false);
	Check(d.Action == A::SUSPEND && d.Count == 1 && !d.All, "active building plain -> SUSPEND");
	d = ProdBatch::Resolve_Right_Click(false, true, true, 0, 1, false, true);
	Check(d.Action == A::SUSPEND && d.Count == 1 && !d.All, "active building Ctrl with 0 queued -> SUSPEND");
	d = ProdBatch::Resolve_Right_Click(false, true, true, 0, 1, true, false);
	Check(d.Action == A::ABANDON_ALL && d.Count == 1 && d.All, "active building Shift -> ABANDON_ALL");
	d = ProdBatch::Resolve_Right_Click(false, true, true, 0, 1, true, true);
	Check(d.Action == A::ABANDON_ALL && d.Count == 1 && d.All, "active building Shift+Ctrl -> Shift wins");

	// Active factory building non-building with queued > 5 and < 5.
	d = ProdBatch::Resolve_Right_Click(false, true, true, 8, 9, false, false);
	Check(d.Action == A::SUSPEND && d.Count == 1 && !d.All, "active unit with queue plain -> SUSPEND");
	d = ProdBatch::Resolve_Right_Click(false, true, true, 8, 9, false, true);
	Check(d.Action == A::ABANDON_BATCH && d.Count == 5 && !d.All, "active unit with 8 queued Ctrl -> batch 5");
	d = ProdBatch::Resolve_Right_Click(false, true, true, 3, 4, false, true);
	Check(d.Action == A::ABANDON_BATCH && d.Count == 3 && !d.All, "active unit with 3 queued Ctrl -> batch 3");
	d = ProdBatch::Resolve_Right_Click(false, true, true, 8, 9, true, true);
	Check(d.Action == A::ABANDON_ALL && d.Count == 9 && d.All, "active unit with queue Shift+Ctrl -> all 9");
	d = ProdBatch::Resolve_Right_Click(false, true, true, 100, 101, true, false);
	Check(d.Action == A::ABANDON_ALL && d.Count == 101 && d.All, "active unit with 100 queued Shift -> all 101");

	// Active factory held/suspended or completed.
	d = ProdBatch::Resolve_Right_Click(false, true, false, 0, 1, false, false);
	Check(d.Action == A::ABANDON_ONE && d.Count == 1 && !d.All, "held single item plain -> abandon 1");
	d = ProdBatch::Resolve_Right_Click(false, true, false, 2, 3, false, true);
	Check(d.Action == A::ABANDON_BATCH && d.Count == 3 && !d.All, "held 3 total Ctrl -> batch 3");
	d = ProdBatch::Resolve_Right_Click(false, true, false, 7, 8, false, true);
	Check(d.Action == A::ABANDON_BATCH && d.Count == 5 && !d.All, "held 8 total Ctrl -> batch 5");
	d = ProdBatch::Resolve_Right_Click(false, true, false, 7, 8, true, false);
	Check(d.Action == A::ABANDON_ALL && d.Count == 8 && d.All, "held 8 total Shift -> all 8");
	d = ProdBatch::Resolve_Right_Click(false, true, false, 7, 8, true, true);
	Check(d.Action == A::ABANDON_ALL && d.Count == 8 && d.All, "held 8 total Shift+Ctrl -> all 8");
	d = ProdBatch::Resolve_Right_Click(false, true, false, 0, 0, false, true);
	Check(d.Action == A::ABANDON_BATCH && d.Count == 1 && !d.All, "held zero total Ctrl clamps floor to 1");
	d = ProdBatch::Resolve_Right_Click(false, true, false, 199, 200, true, false);
	Check(d.Action == A::ABANDON_ALL && d.Count == 128 && d.All, "held 200 total Shift -> capped at 128");

	// Active building type with queued copies.
	d = ProdBatch::Resolve_Right_Click(true, true, true, 7, 8, false, false);
	Check(d.Action == A::ABANDON_ONE && d.Count == 1 && !d.All, "building with queued plain -> abandon 1");
	d = ProdBatch::Resolve_Right_Click(true, true, true, 7, 8, false, true);
	Check(d.Action == A::ABANDON_BATCH && d.Count == 5 && !d.All, "building with 7 queued Ctrl -> batch 5");
	d = ProdBatch::Resolve_Right_Click(true, true, true, 2, 3, false, true);
	Check(d.Action == A::ABANDON_BATCH && d.Count == 2 && !d.All, "building with 2 queued Ctrl -> batch 2");
	d = ProdBatch::Resolve_Right_Click(true, true, true, 7, 8, true, false);
	Check(d.Action == A::ABANDON_ALL && d.Count == 8 && d.All, "building with queued Shift -> all 8");

	// Queued behind another item (!has_factory).
	d = ProdBatch::Resolve_Right_Click(false, false, false, 0, 0, true, true);
	Check(d.Action == A::NONE && d.Count == 0 && !d.All, "no factory and 0 total -> NONE");
	d = ProdBatch::Resolve_Right_Click(false, false, false, 3, 3, false, false);
	Check(d.Action == A::ABANDON_ONE && d.Count == 1 && !d.All, "queued-only plain -> abandon 1");
	d = ProdBatch::Resolve_Right_Click(false, false, false, 3, 3, false, true);
	Check(d.Action == A::ABANDON_BATCH && d.Count == 3 && !d.All, "queued-only 3 Ctrl -> batch 3");
	d = ProdBatch::Resolve_Right_Click(false, false, false, 12, 12, false, true);
	Check(d.Action == A::ABANDON_BATCH && d.Count == 5 && !d.All, "queued-only 12 Ctrl -> batch 5");
	d = ProdBatch::Resolve_Right_Click(false, false, false, 12, 12, true, false);
	Check(d.Action == A::ABANDON_ALL && d.Count == 12 && d.All, "queued-only 12 Shift -> all 12");
	d = ProdBatch::Resolve_Right_Click(false, false, false, 12, 12, true, true);
	Check(d.Action == A::ABANDON_ALL && d.Count == 12 && d.All, "queued-only 12 Shift+Ctrl -> Shift wins");
	d = ProdBatch::Resolve_Right_Click(false, false, false, 0, 2, false, false);
	Check(d.Action == A::NONE && d.Count == 0, "no factory, 0 queued, plain -> NONE");
}

void Test_Repeat_For(void)
{
	using BQ = BuildQueue::CommandType;
	Check(BuildQueue::Repeat_For(BQ::COMMAND_PRODUCE, 5, false, 0, false, false) == 5, "mirror produce forwards batch count");
	Check(BuildQueue::Repeat_For(BQ::COMMAND_SUSPEND, 1, false, 1, true, false) == 1, "mirror suspend emits 1 when building");
	Check(BuildQueue::Repeat_For(BQ::COMMAND_SUSPEND, 1, false, 1, false, false) == 0, "mirror suspend emits 0 when idle");
	Check(BuildQueue::Repeat_For(BQ::COMMAND_ABANDON, 5, false, 0, false, false) == 0, "mirror abandon emits 0 when empty");
	Check(BuildQueue::Repeat_For(BQ::COMMAND_ABANDON, 1, false, 3, false, false) == 1, "mirror abandon copies=1 emits 1");
	Check(BuildQueue::Repeat_For(BQ::COMMAND_ABANDON, 5, false, 3, false, false) == 3, "mirror abandon copies=5 caps at total=3");
	Check(BuildQueue::Repeat_For(BQ::COMMAND_ABANDON, 5, false, 8, false, false) == 5, "mirror abandon copies=5 emits 5 of 8");
	Check(BuildQueue::Repeat_For(BQ::COMMAND_ABANDON, 5, true, 8, false, false) == 8, "mirror abandon all=true emits total=8");
}

void Test_Source_Contracts(void)
{
	std::string const sidebar = Read_File("code/sidebar.cpp");
	std::string const produce = Slice_Function(sidebar, "static void Issue_Produce_Orders", "static void Issue_Abandon_Orders");
	std::string const abandon = Slice_Function(sidebar, "static void Issue_Abandon_Orders", "int SidebarClass::StripClass::SelectClass::Action");
	std::string const right = Slice_Function(sidebar, "bool const shifted = (Keyboard != NULL && Keyboard->Down(KN_LSHIFT));", "if (flags & LEFTPRESS)");
	Check(produce.find("ProdBatch::Produce_Count") != std::string::npos,
		"sidebar Issue_Produce_Orders uses ProdBatch::Produce_Count");
	Check(abandon.find("ProdBatch::Clamp_Batch_Count") != std::string::npos,
		"sidebar Issue_Abandon_Orders clamps outgoing batch size");
	Check(right.find("Keyboard->Down(KN_LSHIFT)") != std::string::npos
		&& right.find("Keyboard->Down(KN_LCTRL)") != std::string::npos
		&& right.find("ProdBatch::Resolve_Right_Click") != std::string::npos
		&& sidebar.find("Abandon_Copies") == std::string::npos,
		"sidebar Item_Action resolves Shift and Ctrl via ProdBatch without Abandon_Copies");

	std::string const bq = Read_File("code/buildqueue.h");
	Check(bq.find("std::min(total, std::max(1, copies))") != std::string::npos,
		"buildqueue.h Repeat_For respects bounded abandon batch count");
}

}

int main(void)
{
	Test_Produce_Count();
	Test_Clamp_Batch_Count();
	Test_Right_Click_Decisions();
	Test_Repeat_For();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
