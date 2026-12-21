#pragma once

namespace RepairPause {

inline constexpr bool Should_Hold_Unpaid(
	bool rule_gate_allows,
	bool rule_pause_repairs,
	bool is_repairing,
	bool is_human,
	int available_money,
	int repair_cost)
{
	return(rule_gate_allows && rule_pause_repairs && is_repairing && is_human && available_money < repair_cost);
}

inline constexpr bool Should_Clear_Repair(bool captured, bool selling, bool completed, bool explicit_cancel)
{
	return(captured || selling || completed || explicit_cancel);
}

}
