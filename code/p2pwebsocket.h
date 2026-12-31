/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// A WebSocket connection through WinHTTP, for the note servers.

#pragma once

#include "p2pnostr.h"

namespace P2P {

struct SocketUrlType
{
	std::string Host;
	std::uint16_t Port = 0;
	std::string Path;
	bool IsSecure = false;
};

// "wss://host", with a port and a path if wanted, in lower case letters, digits and a few signs.
// Unencrypted "ws://" is taken for this PC only, as 127.x.x.x.
std::optional<SocketUrlType> Parse_Socket_Url(std::string_view url);

// Starts to connect. Null if the address is not valid or Windows refuses at once. Use the result
// from one thread.
std::unique_ptr<WebSocketInterface> Open_Web_Socket(std::string const & url);

}
