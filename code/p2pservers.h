/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The public servers that carry the sealed notes while a room forms.

#pragma once

#include "p2pnostr.h"

namespace P2P {

// An invite names a server by its number, so a number keeps its server for good: a server that is
// taken off the list leaves a gap. Servers that may belong to the same operator share an operator
// number. Zero is free in both columns for a server that is not on the list.
inline std::vector<NoteServerType> Note_Server_List(void)
{
	return {
		{1, 1, "wss://bucket.coracle.social"},
		{2, 2, "wss://fanfares.nostr1.com"},
		{3, 3, "wss://no.str.cr"},
		{4, 4, "wss://nostr-01.yakihonne.com"},
		{5, 5, "wss://nostr.azzamo.net"},
		{6, 6, "wss://nostr.hifish.org"},
		{7, 7, "wss://nostr.liberty.fans"},
		{8, 8, "wss://nostr.sathoarder.com"},
		{9, 9, "wss://nostrelay.circum.space"},
		{10, 10, "wss://relay.angor.io"},
		{11, 11, "wss://relay.ditto.pub"},
		{12, 12, "wss://relay.fundstr.me"},
		{13, 13, "wss://relay.nostrhub.fr"},
		{14, 14, "wss://relay.primal.net"},
		{15, 15, "wss://soloco.nl"},
		{16, 16, "wss://yabu.me"},
		{17, 17, "wss://nos.lol"},
		{18, 17, "wss://nostr.mom"},
	};
}

}
