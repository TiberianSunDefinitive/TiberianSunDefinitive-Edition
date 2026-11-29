/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * The identity every machine in a match must share. It is built from three things:
 *   - the packed release number in the low 24 bits (year, month, patch: one byte each),
 *   - the low seven bits of the newest save format stamp in bits 24 to 30, so two builds of one
 *     release whose saved layout, and with it the simulation, differs do not meet,
 *   - the top bit, set on 64-bit builds, so a 32-bit and a 64-bit build never meet.
 * The release number takes at most 24 bits, so a larger number can never reach the other fields.
 */

namespace BuildId {

/// Composes the identity from the packed release number, the newest save stamp and the pointer width.
inline constexpr unsigned int Compose(unsigned int packed_version, unsigned int newest_save_stamp, bool wide_pointers)
{
	unsigned int id = (packed_version & 0x00FFFFFFu) | ((newest_save_stamp & 0x7Fu) << 24);
	if (wide_pointers) {
		id |= 0x80000000u;
	}
	return(id);
}

}
