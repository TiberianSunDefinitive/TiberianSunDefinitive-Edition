/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Sellability and buildup-less deconstruction rules (selllogic.h, building.cpp).

#include "selllogic.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


static std::string Read_Source(char const * rel_path)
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


static std::string Extract_Block(std::string const & src, char const * anchor, char const * stop)
{
	std::size_t const start = src.find(anchor);
	if (start == std::string::npos) {
		return(std::string());
	}
	std::size_t const end = (stop != nullptr) ? src.find(stop, start + 1) : std::string::npos;
	return((end == std::string::npos) ? src.substr(start) : src.substr(start, end - start));
}


static void Test_Flags_And_Deconstruction(void)
{
	using namespace SellLogic;

	BuildingFlags galite;
	galite.Level = 1;
	Check(Can_Sell_Without_Buildup(galite), "GALITE (TechLevel=1, buildup-less post) is sellable without buildup");
	Check(Can_Demolish(false, galite, false, false), "Can_Demolish allows GALITE when idle");
	Check(!Can_Demolish(false, galite, false, true), "Can_Demolish rejects GALITE while busy or already deconstructing");

	BuildingFlags custom_post = galite;
	custom_post.Level = 2;
	Check(Can_Sell_Without_Buildup(custom_post), "buildable TechLevel=2 buildup-less structure is sellable");
	Check(Uses_Instant_Deconstruction(false, false), "buildup-less non-Firestorm structure skips BSTATE_CONSTRUCTION");

	BuildingFlags ingalite;
	ingalite.Level = -1;
	ingalite.IsInsignificant = true;
	ingalite.IsInvisibleInGame = true;
	ingalite.IsSelectable = false;
	Check(!Can_Sell_Without_Buildup(ingalite), "INGALITE is not sellable");

	BuildingFlags unbuildable = galite;
	unbuildable.Level = -1;
	Check(!Can_Sell_Without_Buildup(unbuildable), "TechLevel=-1 buildup-less structure stays unsellable");

	BuildingFlags unsellable = galite;
	unsellable.IsUnsellable = true;
	Check(!Can_Sell_Without_Buildup(unsellable) && !Can_Demolish(true, unsellable, false, false),
		"Unsellable=yes rejects both buildup and buildup-less sales");

	BuildingFlags tech = galite;
	tech.IsTechBuilding = true;
	Check(!Can_Sell_Without_Buildup(tech) && !Can_Demolish(true, tech, false, false),
		"TechBuilding rejects sale");

	BuildingFlags yard_keep = galite;
	yard_keep.KeepsYard = true;
	Check(!Can_Sell_Without_Buildup(yard_keep) && !Can_Demolish(true, yard_keep, false, false),
		"Horde::Keeps_Yard blocks sale");

	BuildingFlags wall = galite;
	wall.IsWall = true;
	Check(!Can_Sell_Without_Buildup(wall), "walls stay excluded from buildup-less structure sale");

	BuildingFlags gate = galite;
	gate.IsGate = true;
	Check(!Can_Sell_Without_Buildup(gate), "gates stay excluded without buildup art");
	Check(Can_Demolish(true, gate, false, false), "gates with buildup remain sellable");

	BuildingFlags insig = galite;
	insig.IsInsignificant = true;
	Check(!Can_Sell_Without_Buildup(insig), "Insignificant structures (CTDAM/UFO/GAPAVE) stay unsellable");

	BuildingFlags fence = galite;
	fence.IsLaserFence = true;
	Check(!Can_Sell_Without_Buildup(fence), "laser fence spans stay unsellable individually");

	BuildingFlags plug = galite;
	plug.IsPlugUpgrade = true;
	Check(!Can_Sell_Without_Buildup(plug), "upgrade addons stay unsellable without a host structure");

	BuildingFlags firestorm = galite;
	firestorm.IsFirestormWall = true;
	Check(!Can_Sell_Without_Buildup(firestorm), "Firestorm wall keeps dedicated instant wall rule");
	Check(Can_Demolish(false, firestorm, false, false), "Firestorm wall is sellable when defense is off");
	Check(!Can_Demolish(false, firestorm, true, false), "Firestorm wall cannot be sold while defense is active");
	Check(!Uses_Instant_Deconstruction(false, true), "Firestorm wall keeps original deconstruction mode path");
	Check(!Uses_Instant_Deconstruction(true, false), "buildup structures keep backward buildup animation");
}


static void Test_Source_Contracts(void)
{
	std::string const hud = Read_Source("code/hud.cpp");
	Check(hud.find("!building->Considered_Vehicle() && building->Can_Demolish()) sell = true") != std::string::npos
		&& hud.find("!building->Considered_Vehicle() && building->Can_Demolish()) OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::SELL") != std::string::npos,
		"neither the Sell button nor its key sells a deployed vehicle");

	std::string const b_cpp = Read_Source("code/building.cpp");
	Check(!b_cpp.empty(), "code/building.cpp is readable");

	std::string const can_demolish = Extract_Block(b_cpp, "bool BuildingClass::Can_Demolish(", "bool BuildingClass::Clear_Weapons_Factory_Bib(");
	Check(can_demolish.find("SellLogic::Can_Demolish(") != std::string::npos,
		"BuildingClass::Can_Demolish delegates to SellLogic::Can_Demolish");

	std::string const sell_back = Extract_Block(b_cpp, "void BuildingClass::Sell_Back(", "ActionType BuildingClass::What_Action(");
	Check(sell_back.find("SellLogic::Can_Sell_Without_Buildup(") != std::string::npos,
		"BuildingClass::Sell_Back accepts buildup-less sellable structures cleanly");

	std::string const decon = Extract_Block(b_cpp, "int BuildingClass::Do_MISSION_DECONSTRUCTION(", "int BuildingClass::Do_MISSION_ATTACK(");
	Check(decon.find("SellLogic::Uses_Instant_Deconstruction(") != std::string::npos,
		"Do_MISSION_DECONSTRUCTION checks Uses_Instant_Deconstruction before BSTATE_CONSTRUCTION");
	Check(decon.find("Rule->SellSound") != std::string::npos
		&& decon.find("VOX_STRUCTURE_SOLD") != std::string::npos
		&& decon.find("House->Refund_Money(Refund_Amount())") != std::string::npos
		&& decon.find("Limbo()") != std::string::npos
		&& decon.find("Delete_Me()") != std::string::npos,
		"Do_MISSION_DECONSTRUCTION plays SellSound, speaks sold, refunds money, limbos and deletes");
}


int main(void)
{
	Test_Flags_And_Deconstruction();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
