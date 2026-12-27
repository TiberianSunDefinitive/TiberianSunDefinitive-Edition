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

/// What a copy nobody sits at chooses on the out-of-sync screen.
enum class SoakAnswerType : unsigned char {
	None,
	Continue,
	Load,
	Quit,
};

/// Reads the [Soak] section of SPAWN.INI: InjectEvery= frames between orders and InjectSeed= for the
/// generator, and what the copy does where a player would press a button: LeaveFrame=, LoadFrame=, DesyncFrame=,
/// DesyncStays=, DesyncAnswer= and VoteAgainst= (docs/NETWORK_SOAK.md). Off unless the file asks.
void Soak_Inject_Configure(CCINIClass const & ini, int house);

/// Gives the local player one order through the event queue when one is due, so a soak run carries
/// real command traffic. Leaves the network match, or asks everybody to load its first save, at the frame the file names.
/// Does nothing unless configured.
void Soak_Inject_Events(void);

/// The choice for an out-of-sync screen that has stood this long. Asks for a load only once.
SoakAnswerType Soak_Desync_Answer(long long standing_ms);

/// Whether the copy spoils every checksum from DesyncFrame= on, as a real difference would, and not only one.
bool Soak_Desync_Stays(void);

/// The house this copy votes against when the reconnect screen opens, or -1.
int Soak_Vote_Against(void);
