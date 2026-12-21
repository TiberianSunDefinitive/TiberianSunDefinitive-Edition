/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace SuperTimer {

inline constexpr bool Can_Toggle(bool is_campaign) noexcept
{
	return !is_campaign;
}

inline constexpr bool Toggle_State(bool current_shown, bool is_campaign) noexcept
{
	return is_campaign ? current_shown : !current_shown;
}

inline constexpr bool Should_Show_Panel(bool global_option, bool local_toggle, bool is_campaign) noexcept
{
	return global_option && (is_campaign || local_toggle);
}

inline constexpr bool Should_Show_Weapon(
	bool is_present,
	bool is_support_power,
	bool show_in_alert_list,
	bool show_timer,
	bool house_is_passive_mp) noexcept
{
	return is_present && !is_support_power && show_in_alert_list && show_timer && !house_is_passive_mp;
}

}
