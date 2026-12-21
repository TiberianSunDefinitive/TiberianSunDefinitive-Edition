/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #345 (ZAdjust), #342 (Layer), and #343 (Shadow).

#include "animstyle.h"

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

void Test_Resolve_ZAdjust(void)
{
	Check(AnimStyle::Resolve_ZAdjust(0, 0) == 0, "zero caller with zero type yields 0");
	Check(AnimStyle::Resolve_ZAdjust(0, -15) == -15, "zero caller uses negative type ZAdjust");
	Check(AnimStyle::Resolve_ZAdjust(0, 24) == 24, "zero caller uses positive type ZAdjust");
	Check(AnimStyle::Resolve_ZAdjust(-5, 24) == -5, "negative caller overrides type ZAdjust");
	Check(AnimStyle::Resolve_ZAdjust(12, -15) == 12, "positive caller overrides type ZAdjust");
	Check(AnimStyle::Resolve_ZAdjust(7, 0) == 7, "nonzero caller preserved with zero type ZAdjust");
}

void Test_Layer_Parsing_And_Resolution(void)
{
	Check(AnimStyle::Parse_Layer_Name("underground", LAYER_NONE) == LAYER_UNDERGROUND, "parses underground");
	Check(AnimStyle::Parse_Layer_Name("surface", LAYER_NONE) == LAYER_SURFACE, "parses surface");
	Check(AnimStyle::Parse_Layer_Name("ground", LAYER_NONE) == LAYER_GROUND, "parses ground");
	Check(AnimStyle::Parse_Layer_Name("air", LAYER_NONE) == LAYER_AIR, "parses air");
	Check(AnimStyle::Parse_Layer_Name("top", LAYER_NONE) == LAYER_TOP, "parses top");

	Check(AnimStyle::Parse_Layer_Name("  UnDeRgRoUnD \t\r\n", LAYER_AIR) == LAYER_UNDERGROUND,
		"parses mixed-case name with surrounding whitespace");
	Check(AnimStyle::Parse_Layer_Name("\tTOP  ", LAYER_GROUND) == LAYER_TOP,
		"parses uppercase top with tabs and spaces");

	Check(AnimStyle::Parse_Layer_Name(nullptr, LAYER_NONE) == LAYER_NONE, "null name preserves LAYER_NONE");
	Check(AnimStyle::Parse_Layer_Name("", LAYER_SURFACE) == LAYER_SURFACE, "empty name preserves prior layer");
	Check(AnimStyle::Parse_Layer_Name("   \t ", LAYER_TOP) == LAYER_TOP, "whitespace-only name preserves prior layer");
	Check(AnimStyle::Parse_Layer_Name("middle", LAYER_NONE) == LAYER_NONE, "unknown name preserves LAYER_NONE");
	Check(AnimStyle::Parse_Layer_Name("airborne", LAYER_SURFACE) == LAYER_SURFACE, "prefix mismatch preserves prior layer");
	Check(AnimStyle::Parse_Layer_Name("top2", LAYER_GROUND) == LAYER_GROUND, "suffix mismatch preserves prior layer");

	// Unattached animations with omitted override keep Surface/Ground rule.
	Check(AnimStyle::Resolve_Layer(false, false, LAYER_NONE) == LAYER_AIR, "unattached Surface=no without override uses air");
	Check(AnimStyle::Resolve_Layer(false, true, LAYER_NONE) == LAYER_GROUND, "unattached Surface=yes without override uses ground");

	// Unattached animations obey all 5 explicit overrides regardless of Surface.
	LayerType const all_layers[] = {LAYER_UNDERGROUND, LAYER_SURFACE, LAYER_GROUND, LAYER_AIR, LAYER_TOP};
	bool overrides_ok = true;
	bool attached_ok = true;
	for (LayerType layer : all_layers) {
		if (AnimStyle::Resolve_Layer(false, false, layer) != layer
			|| AnimStyle::Resolve_Layer(false, true, layer) != layer) {
			overrides_ok = false;
		}
		if (AnimStyle::Resolve_Layer(true, false, layer) != LAYER_GROUND
			|| AnimStyle::Resolve_Layer(true, true, layer) != LAYER_GROUND) {
			attached_ok = false;
		}
	}
	Check(overrides_ok, "unattached anims honor all five layer overrides regardless of Surface");
	Check(attached_ok, "attached anims stay in ground layer for all five overrides");
	Check(AnimStyle::Resolve_Layer(true, false, LAYER_NONE) == LAYER_GROUND, "attached anim without override stays in ground");

	// Simulated attach -> detach round-trip restores configured override.
	LayerType const before = AnimStyle::Resolve_Layer(false, false, LAYER_TOP);
	LayerType const attached = AnimStyle::Resolve_Layer(true, false, LAYER_TOP);
	LayerType const detached = AnimStyle::Resolve_Layer(false, false, LAYER_TOP);
	Check(before == LAYER_TOP && attached == LAYER_GROUND && detached == LAYER_TOP,
		"attach forces ground and detach restores configured override");

	// Out-of-range enum values fall back safely.
	LayerType const bogus = static_cast<LayerType>(static_cast<int>(LAYER_COUNT) + 3);
	Check(AnimStyle::Resolve_Layer(false, false, bogus) == LAYER_AIR, "out-of-range enum falls back to air when Surface=no");
	Check(AnimStyle::Resolve_Layer(false, true, bogus) == LAYER_GROUND, "out-of-range enum falls back to ground when Surface=yes");

	// Flight level applies only to air and top layers.
	Check(!AnimStyle::Uses_Flight_Level(false, LAYER_UNDERGROUND), "underground skips flight level");
	Check(!AnimStyle::Uses_Flight_Level(false, LAYER_SURFACE), "surface skips flight level");
	Check(!AnimStyle::Uses_Flight_Level(false, LAYER_GROUND), "ground skips flight level");
	Check(AnimStyle::Uses_Flight_Level(false, LAYER_AIR), "air uses flight level");
	Check(AnimStyle::Uses_Flight_Level(false, LAYER_TOP), "top uses flight level");
	Check(AnimStyle::Uses_Flight_Level(false, LAYER_NONE), "omitted Surface=no uses flight level");
	Check(!AnimStyle::Uses_Flight_Level(true, LAYER_UNDERGROUND), "Surface=yes underground skips flight level");
	Check(!AnimStyle::Uses_Flight_Level(true, LAYER_SURFACE), "Surface=yes surface skips flight level");
	Check(!AnimStyle::Uses_Flight_Level(true, LAYER_GROUND), "Surface=yes ground skips flight level");
	Check(AnimStyle::Uses_Flight_Level(true, LAYER_AIR), "Surface=yes overridden to air uses flight level");
	Check(AnimStyle::Uses_Flight_Level(true, LAYER_TOP), "Surface=yes overridden to top uses flight level");
	Check(!AnimStyle::Uses_Flight_Level(true, LAYER_NONE), "omitted Surface=yes skips flight level");
}

void Test_Shadow_Frame_Math(void)
{
	// Usable frame counts.
	Check(AnimStyle::Usable_Frame_Count(0, false) == 0 && AnimStyle::Usable_Frame_Count(0, true) == 0,
		"zero total frames yields 0 usable");
	Check(AnimStyle::Usable_Frame_Count(-4, false) == 0 && AnimStyle::Usable_Frame_Count(-4, true) == 0,
		"negative total frames yields 0 usable");
	Check(AnimStyle::Usable_Frame_Count(1, false) == 1 && AnimStyle::Usable_Frame_Count(1, true) == 1,
		"single frame SHP stays usable=1 even with Shadow=yes");
	Check(AnimStyle::Usable_Frame_Count(10, false) == 10, "even SHP without shadow keeps all 10 frames");
	Check(AnimStyle::Usable_Frame_Count(10, true) == 5, "even SHP with shadow halves to 5 usable frames");
	Check(AnimStyle::Usable_Frame_Count(11, false) == 11, "odd SHP without shadow keeps all 11 frames");
	Check(AnimStyle::Usable_Frame_Count(11, true) == 5, "odd SHP with shadow floors to 5 usable frames");

	// Stage clamping for shadow.
	Check(AnimStyle::Clamp_Stages_For_Shadow(8, 10, false) == 8, "shadow off leaves stages unchanged");
	Check(AnimStyle::Clamp_Stages_For_Shadow(3, 10, true) == 3, "stages within first half stay unchanged");
	Check(AnimStyle::Clamp_Stages_For_Shadow(5, 10, true) == 5, "stages equal to half stay unchanged");
	Check(AnimStyle::Clamp_Stages_For_Shadow(9, 10, true) == 5, "stages beyond half clamp to half");
	Check(AnimStyle::Clamp_Stages_For_Shadow(0, 10, true) == 5, "zero stages defaults to half under shadow");
	Check(AnimStyle::Clamp_Stages_For_Shadow(4, 1, true) == 4, "single frame SHP does not clamp stages");

	// Shadow frame pairing and exclusion rules.
	Check(AnimStyle::Shadow_Frame_Index(0, 10, true, false, false) == 5, "frame 0 maps to shadow frame 5 of 10");
	Check(AnimStyle::Shadow_Frame_Index(4, 10, true, false, false) == 9, "frame 4 maps to shadow frame 9 of 10");
	Check(AnimStyle::Shadow_Frame_Index(5, 10, true, false, false) == -1, "second-half index rejected");
	Check(AnimStyle::Shadow_Frame_Index(0, 11, true, false, false) == 5, "odd count frame 0 maps to 5 of 11");
	Check(AnimStyle::Shadow_Frame_Index(4, 11, true, false, false) == 9, "odd count frame 4 maps to 9 of 11 (never OOB)");
	Check(AnimStyle::Shadow_Frame_Index(5, 11, true, false, false) == -1, "odd count midpoint frame has no shadow");
	Check(AnimStyle::Shadow_Frame_Index(-1, 10, true, false, false) == -1, "negative body frame rejected");
	Check(AnimStyle::Shadow_Frame_Index(0, 0, true, false, false) == -1, "zero total frames yields no shadow");
	Check(AnimStyle::Shadow_Frame_Index(0, 1, true, false, false) == -1, "single frame SHP yields no shadow");
	Check(AnimStyle::Shadow_Frame_Index(0, 10, false, false, false) == -1, "shadow off yields no shadow");
	Check(AnimStyle::Shadow_Frame_Index(0, 10, true, true, false) == -1, "tiled anim yields no shadow");
	Check(AnimStyle::Shadow_Frame_Index(0, 10, true, false, true) == -1, "flaming guy anim yields no shadow");
}

void Test_Source_Contracts(void)
{
	std::string const anim = Read_File("code/anim.cpp");
	std::string const ctor = Slice_Function(anim, "AnimClass::AnimClass(AnimTypeClass const * type", "AnimClass::AnimClass(void)");
	std::string const load_ctor = Slice_Function(anim, "AnimClass::AnimClass(void)", "AnimClass::~AnimClass");
	std::string const chain = Slice_Function(anim, "if (Class->ChainTo != NULL)", "Delete_Me();");
	std::string const in_layer = Slice_Function(anim, "LayerType AnimClass::In_Which_Layer", "void AnimClass::Start");
	std::string const draw = Slice_Function(anim, "void AnimClass::Draw_It", "bool AnimClass::Mark");
	std::string const tiled = Slice_Function(draw, "if (Class->IsTiled)", "} else if (Class->IsFlat)");
	std::string const flat = Slice_Function(draw, "} else if (Class->IsFlat)", "} else {");
	std::string const normal = Slice_Function(draw, "bool const dish_fade =", "SpriteFx_Clear(fall_fx);");

	Check(ctor.find("ZAdjust(AnimStyle::Resolve_ZAdjust(zadjust, (type != NULL) ? type->ZAdjust : 0)),") != std::string::npos
		&& ctor.find("AnimStyle::Uses_Flight_Level(Class->IsGroundLayer, Class->Layer)") != std::string::npos,
		"AnimClass creation ctor resolves ZAdjust and flight level via AnimStyle");
	Check(load_ctor.find("ZAdjust(0),") != std::string::npos
		&& load_ctor.find("Resolve_ZAdjust") == std::string::npos,
		"AnimClass load ctor keeps ZAdjust(0) without re-applying type default");
	Check(!chain.empty() && chain.find("ZAdjust") == std::string::npos,
		"AnimClass ChainTo leaves ZAdjust intact");
	Check(in_layer.find("AnimStyle::Resolve_Layer(") != std::string::npos,
		"AnimClass::In_Which_Layer delegates to AnimStyle::Resolve_Layer");

	// All 3 Stages == -1 lazy-init sites must apply Usable_Frame_Count.
	std::size_t pos = 0;
	int stages_sites = 0;
	bool stages_ok = true;
	while ((pos = anim.find("if (Class->Stages == -1)", pos)) != std::string::npos) {
		std::string const block = anim.substr(pos, 260);
		if (block.find("AnimStyle::Usable_Frame_Count(") == std::string::npos) {
			stages_ok = false;
		}
		stages_sites++;
		pos += 24;
	}
	Check(stages_sites == 3 && stages_ok, "all three Stages == -1 sites apply Usable_Frame_Count");

	Check(!tiled.empty() && tiled.find("Shadow_Frame_Index") == std::string::npos,
		"tiled AnimClass drawing path skips paired shadow");
	Check(!flat.empty()
		&& flat.find("Shadow_Frame_Index") != std::string::npos
		&& flat.find("SHAPE_DARKEN") != std::string::npos
		&& flat.find("ZGRAD_90DEG") != std::string::npos,
		"flat AnimClass drawing path draws paired shadow darkened with ZGRAD_90DEG");
	Check(!normal.empty()
		&& normal.find("Shadow_Frame_Index") != std::string::npos
		&& normal.find("SHAPE_DARKEN") != std::string::npos
		&& normal.find("ZGRAD_90DEG") != std::string::npos,
		"normal AnimClass drawing path draws paired shadow darkened with ZGRAD_90DEG");

	std::string const animtype = Read_File("code/animtype.cpp");
	std::string const read_ini = Slice_Function(animtype, "bool AnimTypeClass::Read_INI", "void AnimTypeClass::Read_Local_Presentation");
	std::string const crc = Slice_Function(animtype, "void AnimTypeClass::Compute_CRC", "AnimTypeClass * AnimTypeClass::Find_Or_Make");
	std::string const ser = Slice_Function(animtype, "void AnimTypeClass::Serialize", "HRESULT STDMETHODCALLTYPE AnimTypeClass::GetClassID");
	std::size_t const shadow_read = read_ini.find("IsShadow = ini.Get_Bool(Name(), \"Shadow\", IsShadow);");
	std::size_t const load_image = read_ini.find("Load_Image(THEATER_NONE);");
	Check(animtype.find("ZAdjust = ini.Get_Int(Name(), \"ZAdjust\", ZAdjust);") != std::string::npos
		&& shadow_read != std::string::npos && load_image != std::string::npos && shadow_read < load_image
		&& read_ini.find("AnimStyle::Parse_Layer_Name(layer_name, Layer)") != std::string::npos
		&& read_ini.find("if (Biggest >= usable)") != std::string::npos
		&& animtype.find("void AnimTypeClass::Read_Local_Presentation") != std::string::npos
		&& crc.find("(ZAdjust)") == std::string::npos && crc.find("(Layer)") == std::string::npos && crc.find("(IsShadow)") == std::string::npos
		&& ser.find("(ZAdjust)") == std::string::npos && ser.find("(Layer)") == std::string::npos && ser.find("(IsShadow)") == std::string::npos,
		"animtype.cpp reads ZAdjust/Layer/Shadow before Load_Image with no CRC/Serialize changes");

	std::string const empulse = Read_File("code/empulse.cpp");
	std::string const ug_loop = Slice_Function(empulse, "Layer[LAYER_UNDERGROUND].Count()", "FootClass * foot");
	Check(!ug_loop.empty() && ug_loop.find("!obj->Is_Foot()") != std::string::npos,
		"empulse.cpp guards LAYER_UNDERGROUND entries with Is_Foot()");

	std::string const rules = Read_File("code/rules.cpp");
	Check(rules.find("AnimTypes[i]->Read_Local_Presentation(ArtINI);") != std::string::npos
		&& rules.find("AnimTypes[i]->Layer = LAYER_NONE;") != std::string::npos
		&& rules.find("AnimTypes[i]->IsShadow = false;") != std::string::npos,
		"rules.cpp resets and restores AnimType ZAdjust, Layer, and IsShadow");
}

}

int main(void)
{
	Test_Resolve_ZAdjust();
	Test_Layer_Parsing_And_Resolution();
	Test_Shadow_Frame_Math();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
