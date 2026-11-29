/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "missiontrace.h"

#include "dbgprint.h"
#include "globals.h"
#include "_rules.h"
#include "ccini.h"

#include <stdarg.h>
#include <stdio.h>

namespace MissionTrace {

bool Is_On(void)
{
	static int state = -1;
	if (state < 0) {
		state = ConfigINI.Get_Bool("Debug", "MissionTrace", false) ? 1 : 0;
	}
	return(state == 1);
}


void __cdecl Log(char const * format, ...)
{
	if (!Is_On()) {
		return;
	}
	char text[400];
	va_list args;
	va_start(args, format);
	vsnprintf(text, sizeof(text), format, args);
	va_end(args);
	DebugString("[MissionTrace] f=%d %s\n", (int)Frame, text);
}

}
