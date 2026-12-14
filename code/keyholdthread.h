/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <windows.h>

// Starts a thread that runs loop(context) and returns only once the thread has a message queue, so
// a message posted to *id straight after the call is never lost. Returns nullptr when the thread
// could not be started.
HANDLE KeyHold_Start_Queue_Thread(void (*loop)(void * context), void * context, DWORD * id, int priority);
