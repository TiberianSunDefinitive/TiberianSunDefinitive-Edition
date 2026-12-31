/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <string>

class PsoDiskCache;


// Direct3D 12 pipelines made on side threads before the first picture that needs them. What a pipeline is made of is known from
// earlier sessions (a file beside the disk cache) and from the list in psoseed.h; each is made once both its shaders exist.
// Presentation only: the simulation never asks.
namespace PsoAhead
{
	// Before bgfx::init: from here the renderer's shaders are kept and its pipelines are taken from here.
	void Attach(void);
	// After bgfx::init: starts the side threads.
	void Start(PsoDiskCache & cache, std::string const & folder);
	// Before bgfx::shutdown: writes the list, ends the threads and lets go of the pipelines.
	void Stop(void);

	// Waits until no known pipeline is left to make, milliseconds at most.
	void Finish(int most_ms);
}
