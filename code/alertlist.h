/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Which super weapons belong in the rivals' alert list (the HUD watch, its ready notices and the
// enemy charging and launch announcements). Presentation only: nothing in the simulation reads it.

#pragma once

// A support power never shows there; any other type shows unless its rules set ShowInAlertList=no.
inline bool Alert_List_Shows(bool is_support_power, bool show_in_alert_list)
{
	return(!is_support_power && show_in_alert_list);
}

inline bool Alert_List_Shows(bool is_support_power, bool show_in_alert_list, bool show_timer)
{
	return(!is_support_power && show_in_alert_list && show_timer);
}
