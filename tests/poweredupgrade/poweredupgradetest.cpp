#include "banim.hh"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int Failures = 0;

void Check(bool ok, char const * desc)
{
	if (!ok) {
		std::printf("FAIL: %s\n", desc);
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


enum {
	MAX_UPGRADES = 3
};

struct TypeSpec {
	bool IsPowered = false;
	int Drain = 0;
	bool IsCanTogglePower = true;
	bool HasWeapon[2] = {false, false};
	bool AnimPowered[BANIM_COUNT] = {};
};

struct HostModel {
	TypeSpec const * Class = nullptr;
	TypeSpec const * Upgrades[MAX_UPGRADES] = {nullptr, nullptr, nullptr};
	int UpgradeLevel = 0;
	bool IsOn = true;
	int StunDuration = 0;
	int Strength = 100;
	double PowerFraction = 1.0;

	TypeSpec const * Weapon_Source_Type(int which) const
	{
		if (UpgradeLevel != 0) {
			for (int i = 0; i < UpgradeLevel && i < MAX_UPGRADES; i++) {
				if (Upgrades[i] != nullptr && which >= 0 && which < 2 && Upgrades[i]->HasWeapon[which]) {
					return(Upgrades[i]);
				}
			}
		}
		return(Class);
	}

	bool Is_Powered_On(void) const
	{
		if (!IsOn || StunDuration > 0 || Strength == 0) {
			return(false);
		}
		if (Class->IsPowered && Class->Drain > 0 && Class->IsCanTogglePower && PowerFraction < 1.0) {
			return(false);
		}
		return(true);
	}

	bool Is_Upgrade_Powered_On(TypeSpec const * upgrade) const
	{
		if (!IsOn || StunDuration > 0 || Strength == 0) {
			return(false);
		}
		if (upgrade != nullptr && upgrade->IsPowered && upgrade->Drain > 0 && upgrade->IsCanTogglePower && PowerFraction < 1.0) {
			return(false);
		}
		return(true);
	}

	bool Is_Upgrade_Powered_On(void) const
	{
		if (!IsOn || StunDuration > 0 || Strength == 0) {
			return(false);
		}
		for (int i = 0; i < UpgradeLevel && i < MAX_UPGRADES; i++) {
			if (!Is_Upgrade_Powered_On(Upgrades[i])) {
				return(false);
			}
		}
		return(true);
	}

	bool Is_Weapon_Powered_On(int which = 0) const
	{
		if (!Is_Powered_On()) {
			return(false);
		}
		TypeSpec const * source = Weapon_Source_Type(which);
		if (source != nullptr && source != Class && !Is_Upgrade_Powered_On(source)) {
			return(false);
		}
		return(true);
	}

	bool Has_Powered_Or_Draining_Upgrade(void) const
	{
		for (int i = 0; i < UpgradeLevel && i < MAX_UPGRADES; i++) {
			TypeSpec const * u = Upgrades[i];
			if (u != nullptr && (u->Drain > 0 || u->IsPowered)) {
				return(true);
			}
		}
		return(false);
	}

	bool Can_Toggle_Power(void) const
	{
		return(Class->IsCanTogglePower && (Class->Drain > 0 || Class->IsPowered || Has_Powered_Or_Draining_Upgrade()));
	}

	bool Anim_Powered_Off_At_Low_Power(int banim) const
	{
		TypeSpec const * upgrade = (banim < MAX_UPGRADES) ? Upgrades[banim] : nullptr;
		bool const host_off = Class->IsPowered && Class->Drain > 0 && Class->IsCanTogglePower;
		bool const upgrade_off = upgrade != nullptr && upgrade->IsPowered && upgrade->Drain > 0 && upgrade->IsCanTogglePower;
		return((host_off || upgrade_off) && Class->AnimPowered[banim]);
	}
};


void Test_Powered_Upgrades_Logic(void)
{
	TypeSpec host_unpowered;
	host_unpowered.IsPowered = false;
	host_unpowered.Drain = 0;
	host_unpowered.AnimPowered[BANIM_UPGRADE_ONE] = true;
	host_unpowered.AnimPowered[BANIM_ACTIVE_ONE] = true;

	TypeSpec sam_upgrade;
	sam_upgrade.IsPowered = true;
	sam_upgrade.Drain = 20;
	sam_upgrade.HasWeapon[0] = true;

	TypeSpec vulcan_upgrade;
	vulcan_upgrade.IsPowered = false;
	vulcan_upgrade.Drain = 0;
	vulcan_upgrade.HasWeapon[0] = true;

	// CROB/CAAOB/lamp posts have IsPowered=true with Drain=0 and must stay on at low power.
	TypeSpec zero_drain_obelisk;
	zero_drain_obelisk.IsPowered = true;
	zero_drain_obelisk.Drain = 0;
	zero_drain_obelisk.HasWeapon[0] = true;

	HostModel bld;
	bld.Class = &host_unpowered;
	bld.Upgrades[0] = &sam_upgrade;
	bld.UpgradeLevel = 1;
	bld.PowerFraction = 1.0;

	Check(bld.Weapon_Source_Type(0) == &sam_upgrade, "Weapon_Source_Type(0) prefers upgrade primary weapon");
	Check(bld.Weapon_Source_Type(1) == &host_unpowered, "Weapon_Source_Type(1) falls back to host when upgrade lacks secondary");
	Check(bld.Is_Weapon_Powered_On(0), "powered draining upgrade operates at full power");
	Check(bld.Can_Toggle_Power(), "host carrying draining upgrade can be toggled off");

	bld.PowerFraction = 0.5;
	Check(bld.Is_Powered_On(), "unpowered host Is_Powered_On stays true at low power");
	Check(!bld.Is_Upgrade_Powered_On(), "Is_Upgrade_Powered_On turns false on low power for draining powered upgrade");
	Check(!bld.Is_Weapon_Powered_On(0), "Is_Weapon_Powered_On blocks upgrade weapon at low power");
	Check(bld.Is_Weapon_Powered_On(1), "host/non-upgrade weapon slot respects host power state");
	Check(bld.Anim_Powered_Off_At_Low_Power(BANIM_UPGRADE_ONE), "powered upgrade anim shuts off at low power");
	Check(!bld.Anim_Powered_Off_At_Low_Power(BANIM_ACTIVE_ONE), "unpowered host active anim keeps running at low power");

	bld.Upgrades[0] = &vulcan_upgrade;
	Check(bld.Is_Weapon_Powered_On(0), "non-powered upgrade fires at low power");
	Check(!bld.Can_Toggle_Power(), "non-powered non-draining upgrade does not enable toggle power on unpowered host");

	bld.Upgrades[0] = &zero_drain_obelisk;
	Check(bld.Is_Upgrade_Powered_On(), "zero-drain IsPowered upgrade stays on at low power");
	Check(bld.Is_Weapon_Powered_On(0), "CROB/CAAOB/lamp upgrade with Drain==0 keeps firing at low power");
	Check(!bld.Anim_Powered_Off_At_Low_Power(BANIM_UPGRADE_ONE), "Drain==0 Powered anim does not shut off at low power");
	Check(bld.Can_Toggle_Power(), "IsPowered zero-drain upgrade still exposes toggle action like host IsPowered");

	bld.IsOn = false;
	Check(!bld.Is_Upgrade_Powered_On(), "switched off host shuts down upgrades");
	Check(!bld.Is_Weapon_Powered_On(0), "switched off host shuts down upgrade weapons");

	bld.IsOn = true;
	bld.StunDuration = 10;
	Check(!bld.Is_Upgrade_Powered_On(), "EMP-stunned host shuts down upgrades");
}


void Test_Source_Contracts(void)
{
	std::string const b_h = Read_Source("code/building.h");
	std::string const b_cpp = Read_Source("code/building.cpp");
	std::string const h_cpp = Read_Source("code/house.cpp");
	std::string const s_cpp = Read_Source("code/scroll.cpp");
	std::string const r_cpp = Read_Source("code/rangering.cpp");
	std::string const t_cpp = Read_Source("code/tactical.cpp");

	Check(!b_h.empty() && !b_cpp.empty(), "engine sources are readable");
	Check(b_h.find("Weapon_Source_Type") != std::string::npos, "building.h declares Weapon_Source_Type");
	Check(b_h.find("Is_Upgrade_Powered_On") != std::string::npos, "building.h declares Is_Upgrade_Powered_On");
	Check(b_h.find("Is_Weapon_Powered_On") != std::string::npos, "building.h declares Is_Weapon_Powered_On");
	Check(b_h.find("Has_Powered_Or_Draining_Upgrade") != std::string::npos, "building.h declares Has_Powered_Or_Draining_Upgrade");

	std::string const can_fire = Extract_Block(b_cpp, "FireErrorType BuildingClass::Can_Fire(", "bool BuildingClass::Toggle_Primary(");
	Check(can_fire.find("Is_Weapon_Powered_On(which)") != std::string::npos, "Can_Fire gates on Is_Weapon_Powered_On(which)");
	Check(can_fire.find("Weapon_Source_Type(which)") != std::string::npos, "Can_Fire low-power busy check inspects Weapon_Source_Type(which)");

	std::string const sweep = Extract_Block(b_cpp, "static void Building_Idle_Turret_Sweep(", "int BuildingClass::Do_MISSION_GUARD(");
	Check(sweep.find("Is_Weapon_Powered_On(0)") != std::string::npos, "Building_Idle_Turret_Sweep uses Is_Weapon_Powered_On(0)");

	std::string const attack = Extract_Block(b_cpp, "int BuildingClass::Do_MISSION_ATTACK(", "int BuildingClass::Do_MISSION_HARVEST(");
	Check(attack.find("Weapon_Source_Type(0)") != std::string::npos, "Do_MISSION_ATTACK checks Weapon_Source_Type(0) on SAM_READY");

	std::string const turn_off = Extract_Block(b_cpp, "void BuildingClass::Turn_Off(", "void BuildingClass::Power_On(");
	Check(turn_off.find("Has_Powered_Or_Draining_Upgrade()") != std::string::npos, "Turn_Off checks Has_Powered_Or_Draining_Upgrade()");

	std::string const amb_held = Extract_Block(b_cpp, "bool BuildingClass::Ambient_Anims_Held(", "bool BuildingClass::Lights_Dark(");
	Check(amb_held.find("Is_Upgrade_Powered_On(Upgrades[slot])") != std::string::npos, "Ambient_Anims_Held guards upgrade anims with Is_Upgrade_Powered_On");

	std::string const power_on = Extract_Block(b_cpp, "void BuildingClass::Power_On(", "void BuildingClass::Power_Off(");
	Check(power_on.find("Ambient_Anims_Held(i)") != std::string::npos, "Power_On guards upgrade anims with Ambient_Anims_Held");

	std::string const adj = Extract_Block(b_cpp, "void Adjust_House_Power(", "void BuildingClass::Enable_Cloak_Generator(");
	Check(adj.find("Ambient_Anims_Held") != std::string::npos && adj.find("upgrade->Drain > 0") != std::string::npos,
		"Adjust_House_Power handles upgrade powered anims via Ambient_Anims_Held and Drain > 0");

	std::string const upg_fn = Extract_Block(b_cpp, "bool BuildingClass::Is_Upgrade_Powered_On(BuildingTypeClass const * upgrade)", "bool BuildingClass::Is_Upgrade_Powered_On(void)");
	Check(upg_fn.find("upgrade->IsPowered && upgrade->Drain > 0") != std::string::npos,
		"Is_Upgrade_Powered_On strictly preserves IsPowered && Drain > 0");

	std::string const unpow_def = Extract_Block(h_cpp, "static bool Has_Unpowered_Defense(", "void HouseClass::AI(");
	Check(unpow_def.find("Is_Weapon_Powered_On(") != std::string::npos, "Has_Unpowered_Defense wires Is_Weapon_Powered_On");

	// The power-mode cursor reaches the upgrade test through BuildingClass::Owner_May_Toggle_Power (techpower.h).
	std::string const may_toggle = Extract_Block(b_cpp, "bool BuildingClass::Owner_May_Toggle_Power(", "bool BuildingClass::Offers_Power_Button(");
	Check(s_cpp.find("Owner_May_Toggle_Power()") != std::string::npos && may_toggle.find("Has_Powered_Or_Draining_Upgrade()") != std::string::npos, "ScrollClass::What_Action wires Has_Powered_Or_Draining_Upgrade");
	Check(r_cpp.find("Is_Weapon_Powered_On(0)") != std::string::npos, "rangering Qualify_Em wires Is_Weapon_Powered_On(0)");
	Check(t_cpp.find("Is_Upgrade_Powered_On()") != std::string::npos, "tactical spotlight check wires Is_Upgrade_Powered_On()");
}

}


int main(void)
{
	Test_Powered_Upgrades_Logic();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
