/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <sal.h>

// Writes sprung triggers, their actions and every speech request to the debug log, so a report of a
// mission that stays silent can carry what the engine did. It is off unless SUN.INI has
// [Debug] MissionTrace=yes, and it only reads simulation state.
namespace MissionTrace {

bool Is_On(void);

void __cdecl Log(_Printf_format_string_ char const * format, ...);

}
