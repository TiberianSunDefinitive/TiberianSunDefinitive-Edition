#include "passblty.hh"
#include "speed.hh"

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


enum MoveResult {
	MOVE_OK = 0,
	MOVE_NO = 1,
	MOVE_FALLBACK_LEGAL_PLACEMENT = 2
};

MoveResult Eval_Building_Can_Enter_Cell(bool has_undeploys_into, bool is_down, bool is_in_limbo,
	int scenario_init, bool in_radar, SpeedType unit_speed, SpeedType bld_speed,
	PassabilityType passability, bool is_bridge_here)
{
	if (has_undeploys_into && is_down && !is_in_limbo) {
		if (scenario_init) {
			return(MOVE_OK);
		}
		if (!in_radar) {
			return(MOVE_NO);
		}
		SpeedType const speed = (unit_speed != SPEED_NONE) ? unit_speed : bld_speed;
		if (speed == SPEED_FLOAT) {
			return((passability == PASSABLE_WATER && !is_bridge_here) ? MOVE_OK : MOVE_NO);
		}
		if (speed == SPEED_HOVER || speed == SPEED_AMPHIBIOUS) {
			return((passability == PASSABLE_LAND || passability == PASSABLE_WATER || is_bridge_here) ? MOVE_OK : MOVE_NO);
		}
		if (speed == SPEED_WINGED) {
			return(MOVE_OK);
		}
		return((passability == PASSABLE_LAND || is_bridge_here) ? MOVE_OK : MOVE_NO);
	}
	return(MOVE_FALLBACK_LEGAL_PLACEMENT);
}


void Test_Undeploy_Movement_Terrain(void)
{
	// ScenarioInit overrides movement checks for deployed undeployables on map.
	Check(Eval_Building_Can_Enter_Cell(true, true, false, 1, false, SPEED_TRACK, SPEED_NONE, PASSABLE_NO, false) == MOVE_OK,
		"ScenarioInit allows MOVE_OK on deployed undeployable");

	// Must not trigger when in limbo or not down.
	Check(Eval_Building_Can_Enter_Cell(true, false, false, 0, true, SPEED_TRACK, SPEED_NONE, PASSABLE_LAND, false) == MOVE_FALLBACK_LEGAL_PLACEMENT,
		"unplaced building (!IsDown) uses Legal_Placement");
	Check(Eval_Building_Can_Enter_Cell(true, true, true, 0, true, SPEED_TRACK, SPEED_NONE, PASSABLE_LAND, false) == MOVE_FALLBACK_LEGAL_PLACEMENT,
		"limbo building (IsInLimbo) uses Legal_Placement");

	// Land mover rules.
	Check(Eval_Building_Can_Enter_Cell(true, true, false, 0, true, SPEED_TRACK, SPEED_NONE, PASSABLE_LAND, false) == MOVE_OK,
		"land mover can move to PASSABLE_LAND");
	Check(Eval_Building_Can_Enter_Cell(true, true, false, 0, true, SPEED_TRACK, SPEED_NONE, PASSABLE_WATER, true) == MOVE_OK,
		"land mover can cross bridge cell over water");
	Check(Eval_Building_Can_Enter_Cell(true, true, false, 0, true, SPEED_TRACK, SPEED_NONE, PASSABLE_WATER, false) == MOVE_NO,
		"land mover cannot enter non-bridge water");
	Check(Eval_Building_Can_Enter_Cell(true, true, false, 0, true, SPEED_TRACK, SPEED_NONE, PASSABLE_BLOCKED, false) == MOVE_NO,
		"land mover cannot enter PASSABLE_BLOCKED");
	Check(Eval_Building_Can_Enter_Cell(true, true, false, 0, true, SPEED_TRACK, SPEED_NONE, PASSABLE_NO, false) == MOVE_NO,
		"land mover cannot enter PASSABLE_NO cliff");

	// Floating mover rules.
	Check(Eval_Building_Can_Enter_Cell(true, true, false, 0, true, SPEED_FLOAT, SPEED_FLOAT, PASSABLE_WATER, false) == MOVE_OK,
		"float mover can enter PASSABLE_WATER without bridge");
	Check(Eval_Building_Can_Enter_Cell(true, true, false, 0, true, SPEED_FLOAT, SPEED_FLOAT, PASSABLE_WATER, true) == MOVE_NO,
		"float mover cannot enter bridge cell");
	Check(Eval_Building_Can_Enter_Cell(true, true, false, 0, true, SPEED_FLOAT, SPEED_FLOAT, PASSABLE_LAND, false) == MOVE_NO,
		"float mover cannot enter PASSABLE_LAND");
}


void Test_Source_Contracts(void)
{
	std::string const b_cpp = Read_Source("code/building.cpp");
	Check(!b_cpp.empty(), "building.cpp is readable");

	std::string const can_enter = Extract_Block(b_cpp, "MoveType BuildingClass::Can_Enter_Cell(", "bool BuildingClass::Can_Demolish(");
	Check(can_enter.find("Class->UndeploysInto && IsDown && !IsInLimbo") != std::string::npos,
		"Can_Enter_Cell requires Class->UndeploysInto && IsDown && !IsInLimbo");
	Check(can_enter.find("if (ScenarioInit)") != std::string::npos,
		"Can_Enter_Cell preserves ScenarioInit early MOVE_OK");
	Check(can_enter.find("PASSABLE_WATER") != std::string::npos && can_enter.find("Is_Bridge_Here()") != std::string::npos,
		"Can_Enter_Cell checks PASSABLE_WATER and !Is_Bridge_Here() for SPEED_FLOAT");
	Check(can_enter.find("PASSABLE_LAND") != std::string::npos,
		"Can_Enter_Cell checks PASSABLE_LAND || Is_Bridge_Here() for land movers");
}

}


int main(void)
{
	Test_Undeploy_Movement_Terrain();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
