/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Low-power ambient building animation slot gating and lamp darkening contracts.

#include "buildinganimlogic.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int Failures = 0;

void Check(bool ok, char const * desc)
{
	std::printf("%-72s %s\n", desc, ok ? "ok" : "FAILED");
	if (!ok) {
		Failures++;
	}
}


std::string Read_Source(char const * rel_path)
{
	std::filesystem::path p = std::filesystem::path(OPENTS_SOURCE_DIR) / rel_path;
	std::ifstream in(p, std::ios::binary);
	if (!in) {
		return(std::string());
	}
	std::ostringstream ss;
	ss << in.rdbuf();
	return(ss.str());
}


std::string Extract_Block(std::string const & src, char const * anchor, char const * stop)
{
	std::size_t const start = src.find(anchor);
	if (start == std::string::npos) {
		return(std::string());
	}
	if (stop == nullptr) {
		return(src.substr(start));
	}
	std::size_t const end = src.find(stop, start + 1);
	if (end == std::string::npos) {
		return(src.substr(start));
	}
	return(src.substr(start, end - start));
}


struct BuildingSim {
	int Power = 0;
	bool IsPowered = false;
	int Drain = 0;
	bool IsCanTogglePower = true;
	bool IsOn = true;
	int StunDuration = 0;
	int Strength = 100;
	int PurchasePrice = 1000;
	float LightIntensity = 0.0f;
	double PowerFraction = 1.0;
	bool NeutralOrPassiveHouse = false;
	bool HasPoweredOrDrainingUpgrade = false;
	bool IsInsignificant = false;
	bool IsNominal = false;
	int Level = 1;
	bool HasHouse = true;

	bool Is_Powered_On(void) const
	{
		if (!IsOn || StunDuration > 0 || Strength == 0) {
			return(false);
		}
		if (IsPowered && Drain > 0 && IsCanTogglePower && PowerFraction < 1.0) {
			return(false);
		}
		return(true);
	}

	bool Lights_Dark(void) const
	{
		return(BuildingAnimLogic::Lights_Dark(
			IsOn,
			StunDuration,
			Strength,
			IsPowered,
			static_cast<int>(LightIntensity),
			Drain,
			PurchasePrice,
			Power,
			NeutralOrPassiveHouse,
			HasPoweredOrDrainingUpgrade,
			IsInsignificant,
			IsNominal,
			Level,
			HasHouse,
			PowerFraction));
	}

	bool Ambient_Held(int slot, bool hold_rule = true, bool has_upgrade = false, bool upgrade_powered_on = true) const
	{
		return(BuildingAnimLogic::Ambient_Anims_Held(
			hold_rule,
			hold_rule && !Is_Powered_On(),
			has_upgrade,
			upgrade_powered_on,
			Lights_Dark(),
			slot));
	}
};


void Test_Slot_Classification(void)
{
	using BuildingAnimLogic::Is_Ambient_Anim_Slot;

	Check(Is_Ambient_Anim_Slot(BANIM_UPGRADE_ONE), "BANIM_UPGRADE_ONE is ambient");
	Check(Is_Ambient_Anim_Slot(BANIM_UPGRADE_TWO), "BANIM_UPGRADE_TWO is ambient");
	Check(Is_Ambient_Anim_Slot(BANIM_UPGRADE_THREE), "BANIM_UPGRADE_THREE is ambient");
	Check(Is_Ambient_Anim_Slot(BANIM_ACTIVE_ONE), "BANIM_ACTIVE_ONE is ambient");
	Check(Is_Ambient_Anim_Slot(BANIM_ACTIVE_TWO), "BANIM_ACTIVE_TWO is ambient");
	Check(Is_Ambient_Anim_Slot(BANIM_ACTIVE_THREE), "BANIM_ACTIVE_THREE is ambient");
	Check(Is_Ambient_Anim_Slot(BANIM_ACTIVE_FOUR), "BANIM_ACTIVE_FOUR is ambient");

	Check(!Is_Ambient_Anim_Slot(BANIM_PRE_PRODUCTION), "BANIM_PRE_PRODUCTION is not ambient");
	Check(!Is_Ambient_Anim_Slot(BANIM_PRODUCTION), "BANIM_PRODUCTION is not ambient");
	Check(!Is_Ambient_Anim_Slot(BANIM_TURRET), "BANIM_TURRET is not ambient");
	Check(!Is_Ambient_Anim_Slot(BANIM_SPECIAL_ONE), "BANIM_SPECIAL_ONE is not ambient");
	Check(!Is_Ambient_Anim_Slot(BANIM_SPECIAL_TWO), "BANIM_SPECIAL_TWO is not ambient");
	Check(!Is_Ambient_Anim_Slot(BANIM_SPECIAL_THREE), "BANIM_SPECIAL_THREE is not ambient");
	Check(!Is_Ambient_Anim_Slot(-1) && !Is_Ambient_Anim_Slot(BANIM_COUNT), "out-of-range slots are not ambient");
}


void Test_Low_Power_Behavior(void)
{
	// GARADR / GAWEAP / GAHPAD / GACTWR style non-IsPowered consumer during brownout.
	BuildingSim consumer;
	consumer.Power = -50;
	consumer.IsPowered = false;
	consumer.Drain = 0;
	consumer.PowerFraction = 1.0;

	Check(!consumer.Ambient_Held(BANIM_ACTIVE_ONE), "consumer ambient anim runs at full power");
	Check(!consumer.Ambient_Held(BANIM_PRODUCTION), "consumer production anim runs at full power");

	consumer.PowerFraction = 0.5;
	Check(consumer.Is_Powered_On(), "Is_Powered_On stays true on non-IsPowered consumer during brownout");
	Check(consumer.Ambient_Held(BANIM_ACTIVE_ONE), "GARADR/GAWEAP/GAHPAD/GACTWR active anim freezes on brownout");
	Check(consumer.Ambient_Held(BANIM_ACTIVE_TWO), "secondary active anim freezes on brownout");
	Check(consumer.Ambient_Held(BANIM_ACTIVE_THREE), "third active anim freezes on brownout");
	Check(consumer.Ambient_Held(BANIM_ACTIVE_FOUR), "fourth active anim freezes on brownout");
	Check(consumer.Ambient_Held(BANIM_UPGRADE_ONE), "upgrade slot freezes on brownout");
	Check(!consumer.Ambient_Held(BANIM_PRE_PRODUCTION), "BANIM_PRE_PRODUCTION does not freeze on brownout");
	Check(!consumer.Ambient_Held(BANIM_PRODUCTION), "BANIM_PRODUCTION does not freeze on brownout");
	Check(!consumer.Ambient_Held(BANIM_TURRET), "BANIM_TURRET does not freeze on brownout");
	Check(!consumer.Ambient_Held(BANIM_SPECIAL_ONE), "BANIM_SPECIAL_ONE does not freeze on brownout");
	Check(!consumer.Ambient_Held(BANIM_SPECIAL_TWO), "BANIM_SPECIAL_TWO does not freeze on brownout");
	Check(!consumer.Ambient_Held(BANIM_SPECIAL_THREE), "BANIM_SPECIAL_THREE does not freeze on brownout");

	// GAPOWR power generator stays running on brownout unless turned off or EMP-stunned.
	BuildingSim generator;
	generator.Power = 100;
	generator.IsPowered = false;
	generator.PowerFraction = 0.5;
	Check(!generator.Ambient_Held(BANIM_ACTIVE_ONE), "GAPOWR active turbine keeps running during brownout");
	Check(!generator.Ambient_Held(BANIM_UPGRADE_ONE), "GAPOWR power turbine upgrade keeps running during brownout");

	generator.IsOn = false;
	Check(generator.Ambient_Held(BANIM_ACTIVE_ONE), "GAPOWR active turbine stops when switched off");
	generator.IsOn = true;
	generator.StunDuration = 10;
	Check(generator.Ambient_Held(BANIM_ACTIVE_ONE), "GAPOWR active turbine stops when EMP-stunned");

	// Classic ruleset disables the animation hold entirely.
	Check(!consumer.Ambient_Held(BANIM_ACTIVE_ONE, false), "hold rule off returns false for ambient slots");

	// Neutral/civilian/multiplay-passive house buildings stay lit even when power is absent.
	BuildingSim neutral_town;
	neutral_town.Power = 0;
	neutral_town.IsPowered = false;
	neutral_town.Drain = 0;
	neutral_town.PowerFraction = 0.0;
	neutral_town.NeutralOrPassiveHouse = true;
	Check(!neutral_town.Lights_Dark(), "neutral/civilian house building stays lit at night when power is absent");
	neutral_town.IsOn = false;
	Check(neutral_town.Lights_Dark(), "neutral/civilian building still goes dark if explicitly switched off");

	// Passive non-powered non-draining civilian/tech structures stay lit during player brownout.
	BuildingSim church;
	church.Power = 0;
	church.IsPowered = false;
	church.Drain = 0;
	church.PowerFraction = 0.25;
	church.IsNominal = true;
	church.Level = -1;
	Check(!church.Lights_Dark(), "passive non-powered civilian/tech structure stays lit during brownout");
	church.HasPoweredOrDrainingUpgrade = true;
	Check(church.Lights_Dark(), "structure with powered/draining upgrade goes dark during brownout");
}


void Test_Source_Contracts(void)
{
	std::string const b_h = Read_Source("code/building.h");
	std::string const b_cpp = Read_Source("code/building.cpp");
	std::string const t_cpp = Read_Source("code/tactical.cpp");
	std::string const a_cpp = Read_Source("code/anim.cpp");
	std::string const g_h = Read_Source("code/gpusprite.h");
	std::string const g_cpp = Read_Source("code/gpusprite.cpp");
	std::string const fs = Read_Source("code/shaders/fs_gpusprite.sc");

	Check(b_h.find("static bool Is_Ambient_Anim_Slot(int slot);") != std::string::npos, "building.h declares Is_Ambient_Anim_Slot");
	Check(b_h.find("bool Ambient_Anims_Held(int slot) const;") != std::string::npos, "building.h declares Ambient_Anims_Held");

	std::string const create_anim = Extract_Block(b_cpp, "void BuildingClass::Create_Anim(", "void BuildingClass::Detach_Anim(");
	std::size_t const end_if_existing = create_anim.find("delete oldanim;");
	std::size_t const disable_call = create_anim.find("Ambient_Anims_Held(anim)");
	Check(end_if_existing != std::string::npos && disable_call != std::string::npos && disable_call > end_if_existing,
		"Create_Anim checks Ambient_Anims_Held outside existing-anim replacement");

	std::string const power_on = Extract_Block(b_cpp, "void BuildingClass::Power_On(", "void BuildingClass::Power_Off(");
	Check(power_on.find("Ambient_Anims_Held(i)") != std::string::npos, "Power_On guards anims with Ambient_Anims_Held");

	std::string const adj = Extract_Block(b_cpp, "void Adjust_House_Power(", "void BuildingClass::Enable_Cloak_Generator(");
	Check(adj.find("Ambient_Anims_Held(banim)") != std::string::npos && adj.find("Lights_Dark()") != std::string::npos,
		"Adjust_House_Power checks Ambient_Anims_Held and Lights_Dark");

	Check(t_cpp.find("b->Ambient_Anims_Held(ai)") != std::string::npos, "tactical.cpp skips lights for Ambient_Anims_Held");
	Check(t_cpp.find("GpuSprite_Set_Dark_Lamps(true)") != std::string::npos && t_cpp.find("GpuSprite_Set_Dark_Lamps(false)") != std::string::npos,
		"tactical.cpp toggles GpuSprite_Set_Dark_Lamps in Gpu_Glow_Begin/End");
	Check(a_cpp.find("Structure_Frame_Is_Lamp_Sprite") != std::string::npos && a_cpp.find("Is_Ambient_Anim_Slot(slot)") != std::string::npos,
		"anim.cpp limits low-power overlay hiding to ambient lamp sprites");
	Check(a_cpp.find("GpuSprite_Set_Dark_Lamps(true)") != std::string::npos && a_cpp.find("GpuSprite_Set_Dark_Lamps(false)") != std::string::npos,
		"anim.cpp toggles GpuSprite_Set_Dark_Lamps in GlowScope");
	Check(g_h.find("GpuSprite_Set_Dark_Lamps") != std::string::npos, "gpusprite.h declares GpuSprite_Set_Dark_Lamps");
	Check(g_cpp.find("DarkLamps") != std::string::npos && g_cpp.find("-1.0f") != std::string::npos,
		"gpusprite.cpp packs dark-lamps marker into texel 6.z");
	Check(fs.find("239.5") != std::string::npos && fs.find("254.5") != std::string::npos && fs.find("tc_aux.g") != std::string::npos,
		"fs_gpusprite.sc dampens 240..254 palette and TC32 emissive lamps");
	Check(fs.find("fxk < 0.5 || (fxk > 10.5 && fxk < 12.5)") != std::string::npos && fs.find("dark_lamps < 0.5") != std::string::npos,
		"fs_gpusprite.sc applies dark_lamps to GPU_FX_FRAME_BLEND/FADE and night rim");
	Check(g_cpp.find("GPU_FX_FRAME_BLEND") != std::string::npos && g_cpp.find("GPU_FX_FRAME_FADE") != std::string::npos,
		"gpusprite.cpp propagates DarkLamps onto frame-blended/faded building anims");
	Check(a_cpp.find("Building_Owner") != std::string::npos && b_cpp.find("BuildingOwner = this") != std::string::npos,
		"anim.cpp and building.cpp maintain transient BuildingOwner across anim lifecycle");

	std::string const missile = Extract_Block(b_cpp, "int BuildingClass::Do_MISSION_MISSILE(", "bool BuildingClass::Revealed(");
	Check(missile.find("BuildingAnimLogic::Has_Silo_Launch_Anim") != std::string::npos
		&& missile.find("Begin_Anim(BANIM_SPECIAL_ONE") != std::string::npos
		&& missile.find("End_Anim(BANIM_ACTIVE_ONE)") != std::string::npos,
		"Do_MISSION_MISSILE starts BANIM_SPECIAL_ONE and displaces BANIM_ACTIVE_ONE");

	std::string const detach = Extract_Block(b_cpp, "void BuildingClass::Detach_Anim(", "void BuildingClass::End_Anim(");
	Check(detach.find("BuildingAnimLogic::Silo_Next_Anim_On_Detach") != std::string::npos
		&& detach.find("BuildingAnimLogic::SiloAnimAction::RestoreActiveOne") != std::string::npos
		&& detach.find("Begin_Anim(BANIM_ACTIVE_ONE") != std::string::npos,
		"Detach_Anim restores BANIM_ACTIVE_ONE when silo BANIM_SPECIAL_ONE finishes");
	Check(detach.find("BuildingAnimLogic::Firestorm_Hood_Starts_Active_Two") != std::string::npos
		&& detach.find("Begin_Anim(BANIM_ACTIVE_TWO") != std::string::npos,
		"Detach_Anim starts BANIM_ACTIVE_TWO when Firestorm hood BANIM_SPECIAL_ONE finishes opening");

	std::string const dmg = Extract_Block(b_cpp, "void BuildingClass::Set_Anim_Damage_State(", "void BuildingClass::Set_Anim_Drawer(");
	Check(dmg.find("BANIM_SPECIAL_ONE") != std::string::npos
		&& dmg.find("Has_Firestorm_Hood_Anim_For") != std::string::npos,
		"Set_Anim_Damage_State preserves Firestorm hood BANIM_SPECIAL_ONE across damage transitions");
}


void Test_Firestorm_Hood_Anim(void)
{
	using BuildingAnimLogic::Has_Firestorm_Hood_Anim;
	using BuildingAnimLogic::Firestorm_Hood_Displaces_Active_Two;
	using BuildingAnimLogic::Firestorm_Hood_Starts_Active_Two;

	Check(Has_Firestorm_Hood_Anim(true, "GAFIRE_A"), "Firestorm generator with SpecialAnim runs hood anim");
	Check(!Has_Firestorm_Hood_Anim(true, ""), "Firestorm generator without SpecialAnim skips hood anim");
	Check(!Has_Firestorm_Hood_Anim(false, "GAFIRE_A"), "non-Firestorm building ignores hood anim predicate");

	Check(Firestorm_Hood_Displaces_Active_Two(true, false, false), "inactive Firestorm suppresses BANIM_ACTIVE_TWO");
	Check(Firestorm_Hood_Displaces_Active_Two(true, true, true), "opening hood suppresses BANIM_ACTIVE_TWO until finished");
	Check(!Firestorm_Hood_Displaces_Active_Two(true, true, false), "active Firestorm with hood open allows BANIM_ACTIVE_TWO");
	Check(!Firestorm_Hood_Displaces_Active_Two(false, false, false), "non-hood building does not suppress BANIM_ACTIVE_TWO");

	Check(Firestorm_Hood_Starts_Active_Two(BANIM_SPECIAL_ONE, true, true, false, 800, false),
		"finished opening hood while Firestorm active starts BANIM_ACTIVE_TWO");
	Check(!Firestorm_Hood_Starts_Active_Two(BANIM_SPECIAL_ONE, true, false, false, 800, false),
		"finished hood while Firestorm inactive does not start BANIM_ACTIVE_TWO");
	Check(!Firestorm_Hood_Starts_Active_Two(BANIM_ACTIVE_ONE, true, true, false, 800, false),
		"non-special slot detach does not start Firestorm BANIM_ACTIVE_TWO");
	Check(!Firestorm_Hood_Starts_Active_Two(BANIM_SPECIAL_ONE, true, true, true, 800, false),
		"constructing or selling Firestorm generator does not start BANIM_ACTIVE_TWO");
	Check(!Firestorm_Hood_Starts_Active_Two(BANIM_SPECIAL_ONE, true, true, false, 0, false),
		"destroyed Firestorm generator does not start BANIM_ACTIVE_TWO");
	Check(!Firestorm_Hood_Starts_Active_Two(BANIM_SPECIAL_ONE, true, true, false, 800, true),
		"Firestorm generator with BANIM_ACTIVE_TWO already running does not recreate it");
}


void Test_Silo_Launch_Anim(void)
{
	using BuildingAnimLogic::Has_Silo_Launch_Anim;
	using BuildingAnimLogic::Silo_Launch_Displaces_Active_One;
	using BuildingAnimLogic::Silo_Launch_Restores_Active_One;

	Check(Has_Silo_Launch_Anim(true, "NAMISL_A", "NAMISL_AD"), "NukeSilo with SpecialAnim and SpecialAnimDamaged runs launch anim");
	Check(Has_Silo_Launch_Anim(true, "NAMISL_A", ""), "NukeSilo with healthy SpecialAnim only runs launch anim");
	Check(Has_Silo_Launch_Anim(true, "", "NAMISL_AD"), "NukeSilo with damaged SpecialAnim only runs launch anim");
	Check(!Has_Silo_Launch_Anim(true, "", ""), "NukeSilo without SpecialAnim names skips launch anim");
	Check(!Has_Silo_Launch_Anim(false, "NAMISL_A", "NAMISL_AD"), "non-NukeSilo ignores silo launch anim predicate");

	Check(Silo_Launch_Displaces_Active_One(true, true), "running silo BANIM_SPECIAL_ONE displaces BANIM_ACTIVE_ONE");
	Check(!Silo_Launch_Displaces_Active_One(true, false), "failed or absent BANIM_SPECIAL_ONE keeps BANIM_ACTIVE_ONE");
	Check(!Silo_Launch_Displaces_Active_One(false, true), "non-silo BANIM_SPECIAL_ONE does not trigger silo displacement");

	Check(Silo_Launch_Restores_Active_One(BANIM_SPECIAL_ONE, true, false, 500, false),
		"finished BANIM_SPECIAL_ONE on live standing silo restores BANIM_ACTIVE_ONE");
	Check(!Silo_Launch_Restores_Active_One(BANIM_ACTIVE_ONE, true, false, 500, false),
		"detaching non-special slot does not trigger silo active restore");
	Check(!Silo_Launch_Restores_Active_One(BANIM_SPECIAL_ONE, false, false, 500, false),
		"non-silo detaching BANIM_SPECIAL_ONE does not trigger silo active restore");
	Check(!Silo_Launch_Restores_Active_One(BANIM_SPECIAL_ONE, true, true, 500, false),
		"selling or constructing silo does not restore BANIM_ACTIVE_ONE on detach");
	Check(!Silo_Launch_Restores_Active_One(BANIM_SPECIAL_ONE, true, false, 0, false),
		"destroyed silo does not restore BANIM_ACTIVE_ONE on detach");
	Check(!Silo_Launch_Restores_Active_One(BANIM_SPECIAL_ONE, true, false, 500, true),
		"silo with BANIM_ACTIVE_ONE already running does not recreate it");
}

}	// namespace


int main(void)
{
	Test_Slot_Classification();
	Test_Low_Power_Behavior();
	Test_Silo_Launch_Anim();
	Test_Firestorm_Hood_Anim();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
