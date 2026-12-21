/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #457 (SpecialPipIndex=) and #469 (global and per-type MaxPips=).

#include "pipstyle.h"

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

std::string Extract_Function_Body(std::string const & source, std::string const & signature)
{
	std::size_t const start = source.find(signature);
	if (start == std::string::npos) {
		return {};
	}
	std::size_t const open = source.find('{', start);
	if (open == std::string::npos) {
		return {};
	}
	int depth = 0;
	for (std::size_t i = open; i < source.size(); ++i) {
		if (source[i] == '{') {
			++depth;
		} else if (source[i] == '}') {
			--depth;
			if (depth == 0) {
				return source.substr(open, i - open + 1);
			}
		}
	}
	return {};
}

void Test_Special_Pip(void)
{
	int const medic = static_cast<int>(PIP_MEDIC);
	int const count = static_cast<int>(PIP_COUNT);

	auto const healer_default = PipStyle::Resolve_Special_Pip(-1, true, -20, count, false);
	Check(healer_default.Draw && healer_default.Frame == medic && !healer_default.UseHdMedic,
		"omitted SpecialPipIndex draws PIP_MEDIC for healer infantry");

	auto const healer_hd = PipStyle::Resolve_Special_Pip(-1, true, -20, count, true);
	Check(healer_hd.Draw && healer_hd.Frame == medic && healer_hd.UseHdMedic,
		"omitted SpecialPipIndex uses HD medic for healer infantry");

	auto const non_healer = PipStyle::Resolve_Special_Pip(-1, true, 10, count, false);
	Check(!non_healer.Draw, "omitted SpecialPipIndex draws nothing for non-healer infantry");

	auto const unit_neg = PipStyle::Resolve_Special_Pip(-1, false, -20, count, false);
	Check(!unit_neg.Draw, "omitted SpecialPipIndex draws nothing for non-infantry with negative damage");

	auto const custom = PipStyle::Resolve_Special_Pip(3, false, 10, count, true);
	Check(custom.Draw && custom.Frame == 3 && !custom.UseHdMedic,
		"explicit custom SpecialPipIndex uses PipShapes frame without HD medic swap");

	auto const custom_medic = PipStyle::Resolve_Special_Pip(medic, false, 10, count, true);
	Check(custom_medic.Draw && custom_medic.Frame == medic && custom_medic.UseHdMedic,
		"explicit PIP_MEDIC enables HD medic when UnitInd is active");

	auto const oob = PipStyle::Resolve_Special_Pip(count, true, -20, count, false);
	Check(!oob.Draw, "out-of-bounds SpecialPipIndex suppresses draw safely");

	auto const missing_shape = PipStyle::Resolve_Special_Pip(0, true, -20, 0, false);
	Check(!missing_shape.Draw, "missing PipShapes suppresses draw safely");
}

void Test_Global_And_Techno_Max_Pips(void)
{
	PipStyle::GlobalMaxPips g = PipStyle::DEFAULT_GLOBAL_MAX_PIPS;
	Check(g == PipStyle::GlobalMaxPips{5, 5, 5, 10, 8},
		"default global MaxPips is {5, 5, 5, 10, 8}");

	int const full[5] = {7, 6, 9, 12, 4};
	PipStyle::Apply_Global_Max_Pips(g, full, 5);
	Check(g == PipStyle::GlobalMaxPips{7, 6, 9, 12, 4},
		"full 5-entry global MaxPips replaces all scales");

	int const short_with_neg[3] = {10, -1, 100};
	PipStyle::Apply_Global_Max_Pips(g, short_with_neg, 3);
	Check(g == PipStyle::GlobalMaxPips{10, 6, 64, 12, 4},
		"short list keeps tail, negative preserves slot, >64 clamps to 64");

	Check(!PipStyle::Parse_Type_Max_Pips(-1).has_value(), "type MaxPips=-1 means unset");
	Check(PipStyle::Parse_Type_Max_Pips(99) == std::optional<int>(64), "type MaxPips clamps to 64");

	Check(PipStyle::Resolve_Techno_Max_Pips(PIPSCALE_AMMO, std::nullopt, g, 12, 0, 0) == 10,
		"ammo uses global limit when per-type MaxPips is unset");
	Check(PipStyle::Resolve_Techno_Max_Pips(PIPSCALE_AMMO, std::optional<int>(4), g, 12, 0, 0) == 4,
		"per-type MaxPips overrides global ammo limit");
	Check(PipStyle::Resolve_Techno_Max_Pips(PIPSCALE_AMMO, std::optional<int>(4), g, 12, 0, 3) == 12,
		"PipWrap > 0 keeps MaxAmmo for wrapped ammo pips");
	Check(PipStyle::Resolve_Techno_Max_Pips(PIPSCALE_AMMO, std::nullopt, g, 2, 0, 0) == 2,
		"ammo pips never exceed MaxAmmo");
	Check(PipStyle::Resolve_Techno_Max_Pips(PIPSCALE_TIBERIUM, std::nullopt, g, 0, 0, 0) == 6,
		"tiberium uses global[1]");
	Check(PipStyle::Resolve_Techno_Max_Pips(PIPSCALE_PASSENGERS, std::nullopt, g, 0, 10, 0) == 10,
		"passengers capped by MaxPassengers");
	Check(PipStyle::Resolve_Techno_Max_Pips(PIPSCALE_POWER, std::nullopt, g, 0, 0, 0) == 12,
		"power uses global[3]");
	Check(PipStyle::Resolve_Techno_Max_Pips(PIPSCALE_CHARGE, std::nullopt, g, 0, 0, 0) == 4,
		"charge uses global[4]");
	Check(PipStyle::Resolve_Techno_Max_Pips(PIPSCALE_NONE, std::optional<int>(8), g, 8, 8, 0) == 0,
		"PIPSCALE_NONE returns 0");
}

void Test_Building_Max_Pips(void)
{
	// Omitted building Tiberium/Power ignore global defaults (5/10) and keep width-capped capacity/weeder/power.
	Check(PipStyle::Resolve_Building_Max_Pips(PIPSCALE_TIBERIUM, std::nullopt, 18, false, 12, 15, 5) == 15,
		"building Tiberium keeps width-capped Capacity when unset");
	Check(PipStyle::Resolve_Building_Max_Pips(PIPSCALE_TIBERIUM, std::nullopt, 10, true, 14, 2, 5) == 10,
		"building weeder keeps width-capped WeedCapacity when unset");
	Check(PipStyle::Resolve_Building_Max_Pips(PIPSCALE_POWER, std::nullopt, 12, false, 0, 0, 10) == 12,
		"building Power keeps full width cap when unset");
	Check(PipStyle::Resolve_Building_Max_Pips(PIPSCALE_TIBERIUM, std::optional<int>(20), 12, false, 0, 8, 5) == 12,
		"building Tiberium per-type MaxPips clamps to width cap");
	Check(PipStyle::Resolve_Building_Max_Pips(PIPSCALE_POWER, std::optional<int>(6), 12, false, 0, 0, 10) == 6,
		"building Power per-type MaxPips overrides within width cap");
	Check(PipStyle::Resolve_Building_Max_Pips(PIPSCALE_PASSENGERS, std::nullopt, 12, false, 0, 0, 7) == 7,
		"building non-Tiberium/Power delegates to base");
}

void Test_Source_Contracts(void)
{
	std::string const techtype_cpp = Read_File("code/techtype.cpp");
	Check(!techtype_cpp.empty(), "techtype.cpp is readable");
	std::string const ser_body = Extract_Function_Body(techtype_cpp, "void TechnoTypeClass::Serialize(");
	std::string const crc_body = Extract_Function_Body(techtype_cpp, "void TechnoTypeClass::Compute_CRC(");
	Check(!ser_body.empty() && ser_body.find("SpecialPipIndex") == std::string::npos
		&& ser_body.find("MaxPips") == std::string::npos,
		"TechnoTypeClass::Serialize excludes local SpecialPipIndex and MaxPips");
	Check(!crc_body.empty() && crc_body.find("SpecialPipIndex") == std::string::npos
		&& crc_body.find("MaxPips") == std::string::npos,
		"TechnoTypeClass::Compute_CRC excludes local SpecialPipIndex and MaxPips");
}

}

int main(void)
{
	Test_Special_Pip();
	Test_Global_And_Techno_Max_Pips();
	Test_Building_Max_Pips();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
