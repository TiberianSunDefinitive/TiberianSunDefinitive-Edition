#include "techpower.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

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
	std::size_t const end = src.find(stop, start + 1);
	return(src.substr(start, end == std::string::npos ? std::string::npos : end - start));
}


struct List
{
	std::vector<int> Types;
	int Count(void) const { return(int(Types.size())); }
	int operator[](int index) const { return(Types[index]); }
};


// A house's active structure counts, as ABQuantity holds them.
struct Counts
{
	std::map<int, int> Active;
	int operator()(int type) const
	{
		auto const found = Active.find(type);
		return(found == Active.end() ? 0 : found->second);
	}
};


enum { GARADR = 1, NARADR = 2, GATECH = 3, NATECH = 4 };


void Test_Group_Held(void)
{
	List const radar = {{GARADR, NARADR}};
	Counts house;
	Check(!TechPower::Group_Held(radar, house), "no radar: RADAR group not held");
	house.Active[GARADR] = 2;
	Check(TechPower::Group_Held(radar, house), "two radars: RADAR group held");
	house.Active[GARADR] = 1;
	Check(TechPower::Group_Held(radar, house), "one of two radars lost: RADAR group still held");
	house.Active[GARADR] = 0;
	Check(!TechPower::Group_Held(radar, house), "last radar lost: RADAR group not held");
	house.Active[NARADR] = 1;
	Check(TechPower::Group_Held(radar, house), "a captured Nod radar holds the RADAR group");
	Check(!TechPower::Group_Held(List{}, house), "an empty group is never held");
}


void Test_Revokes(void)
{
	Check(TechPower::Revokes(true, true, false), "rule on, human, prerequisite lost: revoked");
	Check(!TechPower::Revokes(true, true, true), "rule on, human, prerequisite held: kept");
	Check(!TechPower::Revokes(true, false, false), "computer house keeps the stock rule");
	Check(!TechPower::Revokes(false, true, false), "rule off: kept as in 26.12.12");
}


void Test_Power_Toggle(void)
{
	// TogglePower, Drain > 0, Powered, powered/draining upgrade, supplies power.
	TechPower::PowerToggleFacts const plant = {true, false, false, false, true};
	TechPower::PowerToggleFacts const stock_plant = {false, false, false, false, true};
	TechPower::PowerToggleFacts const consumer = {true, true, false, false, false};
	TechPower::PowerToggleFacts const powered = {true, false, true, false, false};
	TechPower::PowerToggleFacts const idle = {true, false, false, false, false};
	TechPower::PowerToggleFacts const locked = {false, true, true, false, false};

	Check(TechPower::May_Toggle(plant, true), "rule on: a TogglePower=yes plant may be switched");
	Check(!TechPower::May_Toggle(plant, false), "rule off: a plant is refused as in 26.12.12");
	Check(!TechPower::May_Toggle(stock_plant, true), "TogglePower=no is respected for a plant");
	Check(TechPower::May_Toggle(consumer, false) && TechPower::May_Toggle(consumer, true), "a consumer may be switched either way");
	Check(TechPower::May_Toggle(powered, false) && TechPower::May_Toggle(powered, true), "a Powered=yes structure may be switched either way");
	Check(!TechPower::May_Toggle(idle, false) && !TechPower::May_Toggle(idle, true), "a structure that neither drains nor supplies is refused");
	Check(!TechPower::May_Toggle(locked, true), "TogglePower=no is respected for a consumer");

	Check(TechPower::Offers_Button(plant, true), "rule on: command bar offers the plant button");
	Check(!TechPower::Offers_Button(plant, false), "rule off: no command-bar button on a plant");
	Check(TechPower::Offers_Button(idle, false) && TechPower::Offers_Button(idle, true), "non-supplier keeps the 26.12.12 command-bar test");
	Check(!TechPower::Offers_Button(stock_plant, true), "no button on a TogglePower=no plant");

	Check(TechPower::May_Turn_On(false, false, false), "an offline structure turns on");
	Check(!TechPower::May_Turn_On(true, false, true), "an online structure does not turn on again");
	Check(!TechPower::May_Turn_On(false, true, false), "a stunned structure stays off as in 26.12.12");
	Check(TechPower::May_Turn_On(false, true, true), "a stunned plant switched by its owner turns on");

	Check(TechPower::Capture_Switches_On(true, false, false, true), "a computer that captures an offline plant switches it on");
	Check(!TechPower::Capture_Switches_On(true, true, false, true), "a human capturer keeps the plant as it was");
	Check(!TechPower::Capture_Switches_On(true, false, false, false), "an offline consumer stays off as in 26.12.12");
	Check(!TechPower::Capture_Switches_On(false, false, false, true), "rule off: capture keeps the plant off");
	Check(!TechPower::Capture_Switches_On(true, false, true, true), "an online plant is left alone");
}


void Test_Source_Contracts(void)
{
	std::string const house = Read_Source("code/house.cpp");
	std::string const building = Read_Source("code/building.cpp");
	std::string const sidebar = Read_Source("code/sidebar.cpp");
	std::string const scroll = Read_Source("code/scroll.cpp");
	std::string const event = Read_Source("code/event.cpp");
	std::string const hud = Read_Source("code/hud.cpp");
	Check(!house.empty() && !building.empty() && !sidebar.empty() && !scroll.empty() && !event.empty() && !hud.empty(), "sources readable");

	std::string const can_build = Extract_Block(house, "int HouseClass::Can_Build(", "bool HouseClass::Prerequisites_Met(");
	Check(can_build.find("if (!Is_Human_Player()) {") != std::string::npos, "Can_Build keeps the computer branch");
	Check(can_build.find("if (!Prerequisites_Met(") != std::string::npos, "Can_Build tests Prerequisites_Met for human houses");
	std::size_t const computer = can_build.find("if (!Is_Human_Player()) {");
	std::size_t const human = can_build.find("if (!Prerequisites_Met(");
	Check(computer != std::string::npos && human != std::string::npos && computer < human, "computer houses return before the prerequisite test");

	std::string const keeps = Extract_Block(house, "bool HouseClass::Keeps_Prerequisites(", "void HouseClass::Revoke_Lost_Prerequisites(");
	Check(keeps.find("Rule->PrerequisitesRevoke") != std::string::npos && keeps.find("!Is_Human_Player()") != std::string::npos, "Keeps_Prerequisites is gated by the rule and human houses");

	std::string const begin = Extract_Block(house, "ProdFailType HouseClass::Begin_Production(", "ProdFailType HouseClass::Suspend_Production(");
	Check(begin.find("!Keeps_Prerequisites(tech)") != std::string::npos, "Begin_Production refuses a revoked item (orders and queue advance)");

	std::string const update = Extract_Block(house, "void HouseClass::Update_Factories(", "void HouseClass::Update_Spied_Radar(");
	std::size_t count = 0;
	for (std::size_t at = update.find("Keeps_Prerequisites("); at != std::string::npos; at = update.find("Keeps_Prerequisites(", at + 1)) count++;
	Check(count == 4, "Update_Factories drops revoked queued and running items of both factories");

	std::string const ai = Extract_Block(house, "void HouseClass::AI(void)", "void HouseClass::AI_Build_Wall(");
	std::size_t const sweep = ai.find("Revoke_Lost_Prerequisites();");
	std::size_t const recalc = ai.find("Map.Recalc();");
	Check(sweep != std::string::npos && recalc != std::string::npos && sweep < recalc, "the sweep runs for every house before the sidebar recalc");

	std::string const strip = Extract_Block(sidebar, "bool SidebarClass::StripClass::Recalc(", "SidebarClass::StripClass::SelectClass::SelectClass");
	Check(strip.find("Keeps_Prerequisites(tech)") != std::string::npos, "the sidebar drops a revoked cameo");

	std::string const what = Extract_Block(scroll, "if (Map.IsPowerMode) {", "WaypointClass * waypoint");
	Check(what.find("Owner_May_Toggle_Power()") != std::string::npos, "the power-mode cursor uses the shared predicate");

	std::string const power_events = Extract_Block(event, "case POWERON:", "case ARCHIVE:");
	Check(power_events.find("Turn_On(true)") != std::string::npos && power_events.find("Turn_Off(true)") != std::string::npos, "the POWERON/POWEROFF orders take the owner path");

	std::string const turn_off = Extract_Block(building, "void BuildingClass::Turn_Off(", "void BuildingClass::Power_On(");
	Check(turn_off.find("by_owner && Owner_May_Toggle_Power()") != std::string::npos, "Turn_Off lets only the owner's order switch a plant");
	Check(turn_off.find("Class->Drain > 0 || Class->IsPowered || Has_Powered_Or_Draining_Upgrade()") != std::string::npos, "Turn_Off keeps the mission and scenario guard");

	std::size_t hud_count = 0;
	for (std::size_t at = hud.find("Offers_Power_Button()"); at != std::string::npos; at = hud.find("Offers_Power_Button()", at + 1)) hud_count++;
	Check(hud_count == 2, "the command bar offers and runs its power button by one test");
}

}


int main(void)
{
	Test_Group_Held();
	Test_Revokes();
	Test_Power_Toggle();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
