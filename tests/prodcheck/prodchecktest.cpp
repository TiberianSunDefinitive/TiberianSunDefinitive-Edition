#include <algorithm>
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
	OPEN_TECH_LEVEL = 10
};

bool Allow_Begin_Production(bool is_human, int tech_level, int house_tech_level, bool debug_cheat, bool social_engineering)
{
	if (is_human && tech_level == -1) {
		return(false);
	}
	if (is_human && tech_level != -1) {
		int effective_level = house_tech_level;
		if (debug_cheat) {
			effective_level = 98;
		}
		if (social_engineering) {
			effective_level = std::max(effective_level, (int)OPEN_TECH_LEVEL);
		}
		if (tech_level > effective_level) {
			return(false);
		}
	}
	return(true);
}


struct ActiveQueueRetry {
	int Frame = 10;
	int HeldSince = 0;
	int PlaceCalls = 0;
	int VoxCalls = 0;
	bool ExitBlocked = true;

	void Simulate_Frame(bool sidebar_saw_completion)
	{
		if (sidebar_saw_completion) {
			VoxCalls++;
		}
		if (HeldSince <= 0 || HeldSince >= Frame + 1) {
			if (HeldSince <= 0 || HeldSince > Frame + 1) {
				HeldSince = Frame + 1;
			}
			Frame++;
			return;
		}
		PlaceCalls++;
		if (!ExitBlocked) {
			HeldSince = 0;
		}
		Frame++;
	}
};


void Test_Tech_Level_And_Held_Retries(void)
{
	// #285: Human production rejects above tech level, permits <= level, honors Social Engineering, never builds level -1, leaves the AI alone.
	Check(!Allow_Begin_Production(true, 6, 3, false, false), "human rejects tech level 6 when house level is 3");
	Check(Allow_Begin_Production(true, 3, 3, false, false), "human accepts tech level 3 when house level is 3");
	Check(Allow_Begin_Production(true, 10, 3, false, true), "Social Engineering unlocks up to OPEN_TECH_LEVEL (10)");
	Check(!Allow_Begin_Production(true, 11, 3, false, true), "Social Engineering still rejects level 11 > 10 when debug cheat off");
	Check(Allow_Begin_Production(true, 11, 3, true, false), "Debug_Cheat raises effective level to 98");
	Check(!Allow_Begin_Production(true, -1, 0, false, false), "human rejects a type with tech level -1");
	Check(!Allow_Begin_Production(true, -1, 10, true, true), "no cheat lifts tech level -1");
	Check(Allow_Begin_Production(false, -1, 0, false, false), "computer houses are not asked");
	Check(Allow_Begin_Production(false, 10, 0, false, false), "computer houses remain unrestricted by human tech check");

	// #195: Active factory completes on Frame 10, speaks once on Frame 11, retries without extra VOX_UNIT_READY.
	ActiveQueueRetry retry;
	retry.Simulate_Frame(false);	// Frame 10: completed inside Logic.AI
	Check(retry.PlaceCalls == 0 && retry.HeldSince == 11, "completion tick waits for SidebarClass::AI");
	retry.Simulate_Frame(true);		// Frame 11: SidebarClass::AI speaks VOX_UNIT_READY, Build_Queue_AI retries blocked
	Check(retry.PlaceCalls == 1 && retry.VoxCalls == 1, "first retry occurs after completion tick with 1 VOX call");
	retry.Simulate_Frame(false);	// Frame 12: still blocked
	retry.Simulate_Frame(false);	// Frame 13: still blocked
	Check(retry.PlaceCalls == 3 && retry.VoxCalls == 1, "blocked retries never repeat VOX_UNIT_READY");
	retry.ExitBlocked = false;
	retry.Simulate_Frame(false);	// Frame 14: exit clears
	Check(retry.PlaceCalls == 4 && retry.VoxCalls == 1 && retry.HeldSince == 0, "clears once exit frees");
}


void Test_Source_Contracts(void)
{
	std::string const h_cpp = Read_Source("code/house.cpp");
	std::string const b_cpp = Read_Source("code/building.cpp");
	std::string const t_cpp = Read_Source("code/team.cpp");
	std::string const m_cpp = Read_Source("code/mapgen.cpp");

	Check(!h_cpp.empty() && !b_cpp.empty() && !t_cpp.empty() && !m_cpp.empty(), "engine sources are readable");

	// #285
	std::string const begin_prod = Extract_Block(h_cpp, "ProdFailType HouseClass::Begin_Production(", "ProdFailType HouseClass::Suspend_Production(");
	Check(begin_prod.find("Is_Human_Player() && tech->Level != -1") != std::string::npos,
		"Begin_Production checks Is_Human_Player() && tech->Level != -1");
	Check(begin_prod.find("CHEAT_SOCIAL_ENGINEERING") != std::string::npos && begin_prod.find("OPEN_TECH_LEVEL") != std::string::npos,
		"Begin_Production honors CHEAT_SOCIAL_ENGINEERING and OPEN_TECH_LEVEL");

	// #195
	std::string const place_obj = Extract_Block(h_cpp, "bool HouseClass::Place_Object(", "void HouseClass::Just_Built(");
	Check(place_obj.find("!Rulesets::Is_Definitive()") == std::string::npos,
		"Place_Object holds finished non-buildings unconditionally across rulesets");

	std::string const bq_ai = Extract_Block(h_cpp, "void HouseClass::Build_Queue_AI(", "int HouseClass::Factory_Count(");
	Check(bq_ai.find("UnitFactory") != std::string::npos && bq_ai.find("InfantryFactory") != std::string::npos && bq_ai.find("AircraftFactory") != std::string::npos,
		"Build_Queue_AI retries completed UnitFactory, InfantryFactory, AircraftFactory");

	std::string const fac_ai = Extract_Block(b_cpp, "void BuildingClass::Factory_AI(", "void BuildingClass::Charging_AI(");
	Check(fac_ai.find("product != NULL && product->RTTI != RTTI_BUILDING") != std::string::npos,
		"BuildingClass::Factory_AI delays retry instead of abandoning non-building product on Exit_Object == 0");

	// #194
	std::string const unlimbo = Extract_Block(b_cpp, "bool BuildingClass::Unlimbo(", "void BuildingClass::Do_Destruction(");
	Check(unlimbo.find("Class->IsConstructionYard && !House->Is_Human_Player() && House->Base.PlacementCenter == Cell(0, 0)") != std::string::npos,
		"BuildingClass::Unlimbo initializes AI Base.PlacementCenter when Construction Yard arrives");

	// #202
	std::string const limbo = Extract_Block(b_cpp, "bool BuildingClass::Limbo(", "DirType BuildingClass::Turret_Facing(");
	Check(limbo.find("if (LightSource != NULL)") != std::string::npos && limbo.find("delete LightSource;") != std::string::npos,
		"BuildingClass::Limbo cleans up LightSource");

	std::string const restore = Extract_Block(b_cpp, "void BuildingClass::Restore_Light_Source(", "void BuildingClass::Update_Light_Source_Tint(");
	Check(restore.find("!IsActive || IsInLimbo || Class == NULL || Class->LightIntensity == 0") != std::string::npos,
		"Restore_Light_Source guards inactive/limbo/zero-intensity buildings");
	Check(restore.find("other->LightSource == light") != std::string::npos
		&& restore.find("light->Position != center") != std::string::npos
		&& restore.find("light->Visibility != Class->LightVisibility") != std::string::npos
		&& restore.find("light->Intensity != Class->LightIntensity") != std::string::npos,
		"Restore_Light_Source enforces 1-to-1 unclaimed matching by position, visibility, intensity");
	Check(restore.find("HasOpened") != std::string::npos && restore.find("GAME_NORMAL") != std::string::npos,
		"Restore_Light_Source only creates new LightSource when HasOpened or non-player GAME_NORMAL");

	// #192
	std::size_t const pick_pos = t_cpp.rfind("BuildingClass *Pick_Building_With_Property(");
	std::string const pick = (pick_pos != std::string::npos) ? t_cpp.substr(pick_pos) : std::string();
	Check(!pick.empty() && pick.find("Is_Definitive") == std::string::npos,
		"Pick_Building_With_Property excludes unavailable buildings unconditionally");

	// #177: all 6 remaining Neutral house lookups in mapgen.cpp must have NULL guards.
	Check(m_cpp.find("if (hptr == NULL) {\n\t\t\t\t\treturn(false);") != std::string::npos
		|| m_cpp.find("if (hptr == NULL) {\r\n\t\t\t\t\treturn(false);") != std::string::npos,
		"mapgen.cpp guards hptr == NULL in Place_Bridge_Hut");
	Check(m_cpp.find("wildlife_count = 0;") != std::string::npos,
		"mapgen.cpp zeroes wildlife_count when neutral == NULL in Tiberium patch");
	std::size_t neutral_returns = 0;
	std::size_t search_from = 0;
	char const * const marker = "HouseClass * neutral = House_From_HousesType(HouseTypeClass::From_Name(\"Neutral\"));";
	while ((search_from = m_cpp.find(marker, search_from)) != std::string::npos) {
		std::string const window = m_cpp.substr(search_from, 140);
		if (window.find("if (neutral == NULL)") != std::string::npos) {
			neutral_returns++;
		}
		search_from += 10;
	}
	Check(neutral_returns >= 5, "all remaining mapgen.cpp Neutral lookups guard neutral == NULL");
}


void Test_Order_Contracts(void)
{
	std::string const h_cpp = Read_Source("code/house.cpp");
	std::string const e_cpp = Read_Source("code/event.cpp");
	std::string const d_cpp = Read_Source("code/display.cpp");
	std::string const s_cpp = Read_Source("code/super.cpp");
	std::string const g_cpp = Read_Source("code/gamemode.cpp");
	std::string const i_cpp = Read_Source("code/init.cpp");
	Check(!h_cpp.empty() && !e_cpp.empty() && !d_cpp.empty() && !s_cpp.empty() && !g_cpp.empty() && !i_cpp.empty(), "order sources are readable");

	auto const asks_first = [](std::string const & block, char const * question, char const * act) {
		std::size_t const asked = block.find(question);
		std::size_t const acted = block.find(act);
		return(asked != std::string::npos && acted != std::string::npos && asked < acted);
	};

	std::string const begin_prod = Extract_Block(h_cpp, "ProdFailType HouseClass::Begin_Production(", "ProdFailType HouseClass::Suspend_Production(");
	Check(asks_first(begin_prod, "tech->IsUnbuildable", "Who_Can_Build_Me(") && asks_first(begin_prod, "tech->Level == -1", "Who_Can_Build_Me("),
		"Begin_Production asks for the types a house can never build first");

	std::string const place_obj = Extract_Block(h_cpp, "bool HouseClass::Place_Object(", "void HouseClass::Just_Built(");
	Check(asks_first(place_obj, "BuildPlan::Is_Near_Base(", "Defer_Place(") && asks_first(place_obj, "BuildPlan::Is_Near_Base(", "Level_Pad(")
		&& asks_first(place_obj, "BuildPlan::Is_Near_Base(", "tech->Unlimbo("), "Place_Object asks for the reach before anything is paid or moved");
	std::string const cursor = Extract_Block(d_cpp, "bool DisplayClass::Passes_Proximity_Check(", "bool DisplayClass::Passes_Shroud_Check(");
	Check(cursor.find("BuildPlan::Is_Near_Base(") != std::string::npos, "the placement cursor asks the same function");

	std::string const discharged = Extract_Block(s_cpp, "bool SuperClass::Discharged(", "bool SuperClass::AI(");
	Check(asks_first(discharged, "!IsPresent || IsSuspended", "ChargeDrainState == FIRESTORM_ON"), "the firestorm asks for its generator first");

	std::string const observer = Extract_Block(e_cpp, "if (house->IsObserver) {", "EventRejectReason::ObserverGameplay");
	Check(observer.find("case EXIT:") != std::string::npos && observer.find("LATENCYFUDGE") == std::string::npos, "an observer has no say in the latency");
	std::string const ally = Extract_Block(e_cpp, "EventRejectReason::InvalidAllyHouse, Type", "case DESTRUCT:");
	Check(asks_first(ally, "Can_Change_Alliance(", "Make_Enemy("), "an alliance order asks whether alliances may change");
	std::string const removal = Extract_Block(e_cpp, "EventRejectReason::InvalidRemovedHouse, Type", "case LATENCYFUDGE:");
	Check(asks_first(removal, "Removal_Is_Allowed(", "Disable_Multiplayer_Saving("), "a removal order asks whether the player has left");
	std::string const mission = Extract_Block(e_cpp, "case MEGAMISSION:", "case IDLE:");
	Check(asks_first(mission, "Destination.Is_Off_Map()", "Assign_Mission("), "a unit order asks for a cell of the map");
	std::string const archive = Extract_Block(e_cpp, "case ARCHIVE:", "case ALLY:");
	Check(asks_first(archive, "Is_Off_Map()", "ArchiveTarget ="), "a rally order asks for a cell of the map");
	std::string const power = Extract_Block(e_cpp, "case SPECIAL_PLACE:", "case EXIT:");
	Check(asks_first(power, "Map.Is_Valid(aim)", "Place_Special_Blast("), "a support power order asks for a cell of the map");
	Check(e_cpp.find("SaveManager.Request_Player_Save()") != std::string::npos, "a player's save order is spaced");

	std::string const identity = Extract_Block(g_cpp, "unsigned int Rulesets::Match_Hash(", "unsigned int Rulesets::Lobby_Hash(");
	Check(identity.find("\"AlliesAllowed=yes\"") != std::string::npos && identity.find("\"BuildOffAlly=yes\"") != std::string::npos
		&& identity.find("\"AITakeover=no\"") != std::string::npos, "the options that decide about orders are part of the match identity");
	std::string const fresh = Extract_Block(i_cpp, "About to load a %d player game", "Start_Scenario() changes the palette");
	Check(fresh.find("Session.Options.BuildOffAlly = false;") != std::string::npos && fresh.find("Session.Options.AITakeover = true;") != std::string::npos,
		"a match set up in the menu starts with the same values of the options its lobby does not send");
}

}


int main(void)
{
	Test_Tech_Level_And_Held_Retries();
	Test_Source_Contracts();
	Test_Order_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
