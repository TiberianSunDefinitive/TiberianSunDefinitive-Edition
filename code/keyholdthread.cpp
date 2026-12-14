/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "keyholdthread.h"


namespace {

struct StartType {
	void (*Loop)(void * context);
	void * Context;
	HANDLE Ready;
};


DWORD WINAPI Queue_Thread(LPVOID parameter)
{
	StartType const start = *(StartType const *)parameter;
	MSG msg;
	PeekMessage(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
	SetEvent(start.Ready);
	start.Loop(start.Context);
	return(0);
}

}


HANDLE KeyHold_Start_Queue_Thread(void (*loop)(void * context), void * context, DWORD * id, int priority)
{
	if (loop == nullptr || id == nullptr) {
		return(nullptr);
	}
	*id = 0;
	StartType start = {loop, context, CreateEvent(nullptr, TRUE, FALSE, nullptr)};
	if (start.Ready == nullptr) {
		return(nullptr);
	}
	DWORD thread_id = 0;
	HANDLE thread = CreateThread(nullptr, 0, Queue_Thread, &start, CREATE_SUSPENDED, &thread_id);
	if (thread == nullptr) {
		CloseHandle(start.Ready);
		return(nullptr);
	}
	SetThreadPriority(thread, priority);
	ResumeThread(thread);
	// The thread copies the start block before it sets the event, so the block may leave scope after.
	HANDLE const waits[2] = {start.Ready, thread};
	DWORD const woke = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
	CloseHandle(start.Ready);
	if (woke != WAIT_OBJECT_0) {
		CloseHandle(thread);
		return(nullptr);
	}
	*id = thread_id;
	return(thread);
}
