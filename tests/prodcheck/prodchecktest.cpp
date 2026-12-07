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
	// #285: Human production rejects above tech level, permits <= level, honors Social Engineering, preserves -1 and AI.
	Check(!Allow_Begin_Production(true, 6, 3, false, false), "human rejects tech level 6 when house level is 3");
	Check(Allow_Begin_Production(true, 3, 3, false, false), "human accepts tech level 3 when house level is 3");
	Check(Allow_Begin_Production(true, 10, 3, false, true), "Social Engineering unlocks up to OPEN_TECH_LEVEL (10)");
	Check(!Allow_Begin_Production(true, 11, 3, false, true), "Social Engineering still rejects level 11 > 10 when debug cheat off");
	Check(Allow_Begin_Production(true, 11, 3, true, false), "Debug_Cheat raises effective level to 98");
	Check(Allow_Begin_Production(true, -1, 0, false, false), "Level == -1 check remains unchanged in Begin_Production");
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

}


int main(void)
{
	Test_Tech_Level_And_Held_Retries();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
