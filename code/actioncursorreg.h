#pragma once

#include "action.hh"
#include "engcursor.h"
#include "mouse.hh"
#include "mousecursorreg.h"

#include <string>
#include <string_view>
#include <vector>

// Pure registry mapping action names to normal and shroud cursor IDs (ACTION.INI [ActionTypes]).
namespace ActionCursorReg {

struct ActionDef {
	std::string Name;
	std::string Alias;
	int NormalCursor = static_cast<int>(MOUSE_NORMAL);
	int ShadowCursor = static_cast<int>(MOUSE_NORMAL);
	bool Overridden = false;
	bool DisplayOnly = false;
};

inline bool Parse_Action_Line(
	char const * value,
	MouseCursorReg::Registry const & mice,
	int & normal_id,
	int & shadow_id)
{
	if (value == nullptr || value[0] == '\0') {
		return false;
	}
	std::string_view const view(value);
	std::size_t const comma = view.find(',');
	if (comma == std::string_view::npos || view.find(',', comma + 1) != std::string_view::npos) {
		return false;
	}
	std::string const normal_name = MouseCursorReg::Trim_Ascii(view.substr(0, comma));
	std::string const shadow_name = MouseCursorReg::Trim_Ascii(view.substr(comma + 1));
	if (normal_name.empty() || shadow_name.empty()) {
		return false;
	}
	int const nid = mice.Find_By_Name(normal_name.c_str());
	int const sid = mice.Find_By_Name(shadow_name.c_str());
	if (nid < 0 || sid < 0) {
		return false;
	}
	normal_id = nid;
	shadow_id = sid;
	return true;
}

inline std::vector<ActionDef> Stock_Defaults(void)
{
	auto make = [](char const * name, MouseType normal, MouseType shadow, char const * alias = "", bool display_only = false) {
		return ActionDef{
			name,
			alias,
			static_cast<int>(normal),
			static_cast<int>(shadow),
			false,
			display_only
		};
	};
	return std::vector<ActionDef>{
		make("None",              MOUSE_NORMAL,              MOUSE_NORMAL),
		make("Move",              MOUSE_CAN_MOVE,            MOUSE_CAN_MOVE),
		make("NoMove",            MOUSE_NO_MOVE,             MOUSE_NO_MOVE),
		make("Enter",             MOUSE_ENTER,               MOUSE_NORMAL),
		make("Self",              MOUSE_DEPLOY,              MOUSE_NORMAL),
		make("Attack",            MOUSE_CAN_ATTACK,          MOUSE_CAN_MOVE),
		make("Harvest",           MOUSE_CAN_ATTACK,          MOUSE_NORMAL),
		make("Select",            MOUSE_CAN_SELECT,          MOUSE_NORMAL),
		make("ToggleSelect",      MOUSE_CAN_SELECT,          MOUSE_NORMAL),
		make("Capture",           MOUSE_ENTER,               MOUSE_NORMAL),
		make("Repair",            MOUSE_REPAIR,              MOUSE_NO_REPAIR),
		make("Sell",              MOUSE_SELL_BACK,           MOUSE_NO_SELL_BACK),
		make("SellUnit",          MOUSE_SELL_UNIT,           MOUSE_NO_SELL_BACK),
		make("NoSell",            MOUSE_NO_SELL_BACK,        MOUSE_NO_SELL_BACK),
		make("NoRepair",          MOUSE_NO_REPAIR,           MOUSE_NO_REPAIR),
		make("Sabotage",          MOUSE_DEMOLITIONS,         MOUSE_NORMAL),
		make("Tote",              MOUSE_TOTE,                MOUSE_NO_TOTE),
		make("DontUse2",          MOUSE_NORMAL,              MOUSE_NORMAL),
		make("DontUse3",          MOUSE_NORMAL,              MOUSE_NORMAL),
		make("Nuke",              MOUSE_NUCLEAR_BOMB,        MOUSE_NUCLEAR_BOMB),
		make("DontUse4",          MOUSE_NORMAL,              MOUSE_NORMAL),
		make("DontUse5",          MOUSE_NORMAL,              MOUSE_NORMAL),
		make("DontUse6",          MOUSE_NORMAL,              MOUSE_NORMAL),
		make("DontUse7",          MOUSE_NORMAL,              MOUSE_NORMAL),
		make("DontUse8",          MOUSE_NORMAL,              MOUSE_NORMAL),
		make("GuardArea",         MOUSE_AREA_GUARD,          MOUSE_AREA_GUARD),
		make("Heal",              MOUSE_HEAL,                MOUSE_HEAL),
		make("Damage",            EngCursor::Resolve_Damage_Entry_Cursor(false), EngCursor::Resolve_Damage_Entry_Cursor(true)),
		make("GRepair",           MOUSE_GREPAIR,             MOUSE_NORMAL),
		make("NoDeploy",          MOUSE_NO_DEPLOY,           MOUSE_NO_DEPLOY),
		make("NoEnter",           MOUSE_NO_ENTER,            MOUSE_NO_ENTER),
		make("NoGRepair",         MOUSE_NO_REPAIR,           MOUSE_NO_REPAIR),
		make("TogglePower",       MOUSE_TOGGLE_POWER,        MOUSE_NO_TOGGLE_POWER),
		make("NoTogglePower",     MOUSE_NO_TOGGLE_POWER,     MOUSE_NO_TOGGLE_POWER),
		make("EnterTunnel",       MOUSE_ENTER,               MOUSE_NORMAL),
		make("NoEnterTunnel",     MOUSE_NORMAL,              MOUSE_NO_ENTER),
		make("EMPulse",           MOUSE_EM_PULSE,            MOUSE_EM_PULSE),
		make("IonCannon",         MOUSE_AIR_STRIKE,          MOUSE_AIR_STRIKE),
		make("EMPulseRange",      MOUSE_EM_PULSE_RANGE,      MOUSE_EM_PULSE_RANGE),
		make("ChemBomb",          MOUSE_CHEMBOMB,            MOUSE_CHEMBOMB),
		make("PlaceWaypoint",     MOUSE_PLACE_WAYPOINT,      MOUSE_PLACE_WAYPOINT),
		make("NoPlaceWaypoint",   MOUSE_NO_PLACE_WAYPOINT,   MOUSE_NO_PLACE_WAYPOINT),
		make("EnterWaypointMode", MOUSE_ENTER_WAYPOINT_MODE, MOUSE_ENTER_WAYPOINT_MODE),
		make("FollowWaypoint",    MOUSE_FOLLOW_WAYPOINT,     MOUSE_FOLLOW_WAYPOINT),
		make("SelectWaypoint",    MOUSE_SELECT_WAYPOINT,     MOUSE_SELECT_WAYPOINT),
		make("LoopWaypointPath",  MOUSE_LOOP_WAYPOINT_PATH,  MOUSE_LOOP_WAYPOINT_PATH),
		make("DragWaypoint",      MOUSE_NORMAL,              MOUSE_NORMAL),
		make("AttackWaypoint",    MOUSE_ATTACK_WAYPOINT,     MOUSE_ATTACK_WAYPOINT),
		make("EnterWaypoint",     MOUSE_ENTER_WAYPOINT,      MOUSE_ENTER_WAYPOINT),
		make("PatrolWaypoint",    MOUSE_PATROL_WAYPOINT,     MOUSE_PATROL_WAYPOINT),
		make("DropPod",           MOUSE_AIR_STRIKE,          MOUSE_AIR_STRIKE),
		make("Rally To Point",    MOUSE_CAN_MOVE,            MOUSE_NORMAL, "RallyToPoint"),
		make("Attack Support",    MOUSE_NORMAL,              MOUSE_NORMAL, "AttackSupport"),
		make("SupportDrop",       MOUSE_AIR_STRIKE,          MOUSE_AIR_STRIKE),
		make("AirRaid",           MOUSE_AIR_STRIKE,          MOUSE_AIR_STRIKE),
		make("RadarScan",         MOUSE_AIR_STRIKE,          MOUSE_AIR_STRIKE),
		make("SeedTiberium",      MOUSE_CHEMBOMB,            MOUSE_CHEMBOMB),
		make("SupportNo",         MOUSE_NO_MOVE,             MOUSE_NO_MOVE),
		make("PlaceBeacon",       MOUSE_PLACE_WAYPOINT,      MOUSE_PLACE_WAYPOINT, "", true),
		make("PlaceBeacon1",      MOUSE_PLACE_WAYPOINT,      MOUSE_PLACE_WAYPOINT, "", true),
		make("PlaceBeacon2",      MOUSE_PLACE_WAYPOINT,      MOUSE_PLACE_WAYPOINT, "", true),
		make("PlaceBeacon3",      MOUSE_PLACE_WAYPOINT,      MOUSE_PLACE_WAYPOINT, "", true),
		make("PlaceBeacon4",      MOUSE_PLACE_WAYPOINT,      MOUSE_PLACE_WAYPOINT, "", true),
		make("PlaceBeacon5",      MOUSE_PLACE_WAYPOINT,      MOUSE_PLACE_WAYPOINT, "", true),
		make("PlaceBeacon6",      MOUSE_PLACE_WAYPOINT,      MOUSE_PLACE_WAYPOINT, "", true),
		make("PlaceBeacon7",      MOUSE_PLACE_WAYPOINT,      MOUSE_PLACE_WAYPOINT, "", true),
		make("SelectBeacon",      MOUSE_SELECT_WAYPOINT,     MOUSE_SELECT_WAYPOINT, "", true)
	};
}

class Registry {
	public:
		Registry(void) : Actions(Stock_Defaults()) {}

		void Reset_To_Defaults(void)
		{
			Actions = Stock_Defaults();
		}

		bool Apply_Entry(char const * name, char const * value, MouseCursorReg::Registry const & mice)
		{
			std::string const trimmed = (name != nullptr) ? MouseCursorReg::Trim_Ascii(name) : std::string();
			if (trimmed.empty()) {
				return false;
			}
			int normal_id = -1;
			int shadow_id = -1;
			if (!Parse_Action_Line(value, mice, normal_id, shadow_id)) {
				return false;
			}
			int const existing = Find_By_Name(trimmed.c_str());
			if (existing >= 0) {
				ActionDef & def = Actions[static_cast<std::size_t>(existing)];
				def.NormalCursor = normal_id;
				def.ShadowCursor = shadow_id;
				def.Overridden = true;
				return true;
			}
			Actions.push_back(ActionDef{trimmed, "", normal_id, shadow_id, true, true});
			return true;
		}

		int Find_By_Name(char const * name) const
		{
			if (name == nullptr || name[0] == '\0') {
				return -1;
			}
			for (std::size_t i = 0; i < Actions.size(); ++i) {
				if (MouseCursorReg::Ascii_Equal_Ignore_Case(Actions[i].Name, name) ||
					(!Actions[i].Alias.empty() && MouseCursorReg::Ascii_Equal_Ignore_Case(Actions[i].Alias, name))) {
					return static_cast<int>(i);
				}
			}
			return -1;
		}

		bool Is_Stock_Action(int id) const
		{
			return id >= 0 && id < static_cast<int>(ACTION_COUNT);
		}

		bool Is_Valid_Id(int id) const
		{
			return id >= 0 && static_cast<std::size_t>(id) < Actions.size();
		}

		bool Is_Overridden(int id) const
		{
			return Is_Valid_Id(id) && Actions[static_cast<std::size_t>(id)].Overridden;
		}

		int Cursor_For(int id, bool shadow) const
		{
			if (!Is_Valid_Id(id)) {
				return static_cast<int>(MOUSE_NORMAL);
			}
			ActionDef const & def = Actions[static_cast<std::size_t>(id)];
			return shadow ? def.ShadowCursor : def.NormalCursor;
		}

		ActionDef const & Get(int id) const
		{
			if (Is_Valid_Id(id)) {
				return Actions[static_cast<std::size_t>(id)];
			}
			return Actions[0];
		}

		std::vector<ActionDef> Actions;
};

inline int Resolve_Action_Name(
	Registry const & reg,
	bool key_present,
	char const * raw_value,
	int default_action)
{
	if (!key_present) {
		return reg.Is_Valid_Id(default_action) ? default_action : static_cast<int>(ACTION_NONE);
	}
	std::string const trimmed = (raw_value != nullptr) ? MouseCursorReg::Trim_Ascii(raw_value) : std::string();
	if (trimmed.empty()) {
		return static_cast<int>(ACTION_NONE);
	}
	int const found = reg.Find_By_Name(trimmed.c_str());
	return (found >= 0 && reg.Is_Valid_Id(found)) ? found : static_cast<int>(ACTION_NONE);
}

}
