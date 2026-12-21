/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace RevealShroud {

constexpr bool Reveal_All_Should_Unfog(int action_param)
{
	return(action_param != 1);
}

constexpr bool Should_Start_Unshrouded_Keep_Fog(bool shroud_enabled, bool fog_enabled)
{
	return(!shroud_enabled && fog_enabled);
}

}
