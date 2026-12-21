/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #412 (CampaignClass::IntroMovie and dual menu intros).

#include "campaignintro.h"

#include <cstdio>
#include <cstring>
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

void Test_Normalize(void)
{
	Check(CampaignIntro::Normalize_Movie_Name(nullptr).empty(), "null movie name normalizes empty");
	Check(CampaignIntro::Normalize_Movie_Name("   ").empty(), "whitespace movie name normalizes empty");
	Check(CampaignIntro::Normalize_Movie_Name("NoNe").empty(), "none movie name normalizes empty");
	Check(CampaignIntro::Normalize_Movie_Name("../evil").empty(), "path traversal rejected");
	Check(CampaignIntro::Normalize_Movie_Name("dir\\clip").empty(), "backslash path rejected");
	Check(CampaignIntro::Normalize_Movie_Name("C:clip").empty(), "drive colon rejected");
	Check(CampaignIntro::Normalize_Movie_Name("  CUSTOM1  ") == "CUSTOM1.VQA", "trimmed bare name gets .VQA");
	Check(CampaignIntro::Normalize_Movie_Name("CUSTOM1.vqa") == "CUSTOM1.vqa", "existing .vqa extension preserved");
}

void Test_Selection(void)
{
	for (int cd : {0, 1, 2, 99}) {
		char const * picked = CampaignIntro::Select_Campaign_Intro("CUSTOM.VQA", true, cd, "INTR0.VQA");
		Check(picked != nullptr && std::strcmp(picked, "CUSTOM.VQA") == 0,
			"available custom IntroMovie plays for any CD number");
	}
	Check(std::strcmp(CampaignIntro::Select_Campaign_Intro("MISSING.VQA", false, 0, "INTR0.VQA"), "INTR0.VQA") == 0,
		"unavailable custom movie falls back for CD 0");
	Check(std::strcmp(CampaignIntro::Select_Campaign_Intro("", false, 1, "INTR1.VQA"), "INTR1.VQA") == 0,
		"omitted custom movie falls back for CD 1");
	Check(CampaignIntro::Select_Campaign_Intro("", false, 2, "INTR0.VQA") == nullptr,
		"CD >= 2 has no fallback when custom movie omitted");
	Check(CampaignIntro::Select_Campaign_Intro("", false, -1, "INTR0.VQA") == nullptr,
		"negative CD has no fallback when custom movie omitted");
}

void Test_Menu_Intros(void)
{
	char const * out[2] = {};
	Check(CampaignIntro::Collect_Menu_Intros("INTR0.VQA", true, "INTR1.VQA", true, out) == 2
		&& std::strcmp(out[0], "INTR0.VQA") == 0 && std::strcmp(out[1], "INTR1.VQA") == 0,
		"both distinct available side intros are queued");
	Check(CampaignIntro::Collect_Menu_Intros("INTRO.VQA", true, "intro.vqa", true, out) == 1,
		"duplicate fallback INTRO.VQA is queued only once");
	Check(CampaignIntro::Collect_Menu_Intros("INTR0.VQA", false, "INTR1.VQA", true, out) == 1
		&& std::strcmp(out[0], "INTR1.VQA") == 0,
		"single available side intro is queued");
	Check(CampaignIntro::Collect_Menu_Intros("INTR0.VQA", false, "INTR1.VQA", false, out) == 0,
		"missing intros produce empty queue");
}

void Test_Source_Contracts(void)
{
	std::string const camp = Read_File("code/campaign.cpp");
	std::string const crc = Slice_Function(camp, "void CampaignClass::Compute_CRC", "void CampaignClass::Serialize");
	std::string const ser = Slice_Function(camp, "void CampaignClass::Serialize", "RTTIType CampaignClass::Fetch_RTTI");
	Check(camp.find("\"IntroMovie\"") != std::string::npos
		&& crc.find("IntroMovie") == std::string::npos
		&& ser.find("IntroMovie") == std::string::npos,
		"campaign.cpp reads IntroMovie without CRC or Serialize changes");

	std::string const intro = Read_File("code/intro.cpp");
	Check(intro.find("Campaign_Intro_Movie") != std::string::npos
		&& intro.find("Play_Campaign_Intro") != std::string::npos
		&& intro.find("Play_Menu_Intros") != std::string::npos,
		"intro.cpp defines campaign and menu intro helpers");

	std::string const scen = Read_File("code/scenario.cpp");
	Check(scen.find("Play_Campaign_Intro(Campaigns[Scen->Campaign])") != std::string::npos
		&& scen.find("Campaign_Intro_Movie(Campaigns[Scen->Campaign])") != std::string::npos,
		"scenario.cpp uses campaign intro helpers without CDNumber < 2 gate");

	std::string const shell = Read_File("code/shellmissions.cpp");
	Check(shell.find("Campaign_Intro_Movie(Campaigns[campaign])") != std::string::npos,
		"shellmissions.cpp uses Campaign_Intro_Movie without CDNumber < 2 gate");

	std::string const init = Read_File("code/init.cpp");
	std::size_t const menu_pos = init.find("Play_Menu_Intros();");
	std::size_t const sizzle_pos = init.find("Play_Movie(\"SIZZLE1.VQA\");");
	Check(menu_pos != std::string::npos && sizzle_pos != std::string::npos && menu_pos < sizzle_pos,
		"init.cpp calls Play_Menu_Intros before SIZZLE1.VQA");
}

}

int main(void)
{
	Test_Normalize();
	Test_Selection();
	Test_Menu_Intros();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
