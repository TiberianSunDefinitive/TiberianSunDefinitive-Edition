/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class CCINIClass;

/// Reads the [Soak] section of SPAWN.INI: InjectEvery= frames between orders and InjectSeed= for the
/// generator. Off unless the file asks.
void Soak_Inject_Configure(CCINIClass const & ini, int house);

/// Gives the local player one order through the event queue when one is due, so a soak run carries
/// real command traffic. Does nothing unless configured.
void Soak_Inject_Events(void);
