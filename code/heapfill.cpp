/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#ifndef STEVES_NEW_CATCHER

#include <windows.h>

#include <cstdlib>
#include <cstring>
#include <new>

/*
 * Fills every block the game allocates with a chosen byte before it is handed out, when the
 * environment names one: OPENTS_HEAP_FILL=CD, or any two hex digits. A field a constructor forgets
 * to set then holds the same garbage on every run of one machine, and different garbage on a second
 * machine started with another byte, so a soak run can flush out state that depends on it. Without
 * the variable allocation is the plain C runtime's.
 */

namespace {

int Fill_Setting(void)
{
	static int const setting = []() -> int {
		char text[16];
		DWORD const length = GetEnvironmentVariableA("OPENTS_HEAP_FILL", text, sizeof(text));
		if (length == 0 || length >= sizeof(text)) {
			return(-1);
		}
		char * end = NULL;
		long const value = std::strtol(text, &end, 16);
		return(end != text && value >= 0 && value <= 255 ? static_cast<int>(value) : -1);
	}();
	return(setting);
}


void * Allocate(std::size_t size)
{
	void * block = std::malloc(size != 0 ? size : 1);
	if (block != NULL) {
		int const fill = Fill_Setting();
		if (fill >= 0) {
			std::memset(block, fill, size);
		}
	}
	return(block);
}

}


void * operator new(std::size_t size)
{
	void * block = Allocate(size);
	if (block == NULL) {
		throw std::bad_alloc();
	}
	return(block);
}

void * operator new[](std::size_t size)
{
	void * block = Allocate(size);
	if (block == NULL) {
		throw std::bad_alloc();
	}
	return(block);
}

void * operator new(std::size_t size, std::nothrow_t const &) noexcept
{
	return(Allocate(size));
}

void * operator new[](std::size_t size, std::nothrow_t const &) noexcept
{
	return(Allocate(size));
}

void operator delete(void * block) noexcept
{
	std::free(block);
}

void operator delete[](void * block) noexcept
{
	std::free(block);
}

void operator delete(void * block, std::size_t) noexcept
{
	std::free(block);
}

void operator delete[](void * block, std::size_t) noexcept
{
	std::free(block);
}

void operator delete(void * block, std::nothrow_t const &) noexcept
{
	std::free(block);
}

void operator delete[](void * block, std::nothrow_t const &) noexcept
{
	std::free(block);
}

#endif
