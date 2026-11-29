/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The XWIS socket client: one worker thread owns the connection, runs the sign-in machine and
// keeps the lobby model current. The game thread reads copies and queues lines. It never writes
// a nickname or password to a log; the password is wiped once its line has been sent. No game
// headers, so it is unit tested against a loopback listener.

#pragma once

#include "xwislobby.h"
#include "xwisproto.h"

#include <memory>
#include <string>


namespace Xwis {

struct ClientSharedType;

class ClientType
{
	public:
		ClientType(void);
		~ClientType(void);

		// Opens the connection and signs in. The password is wiped from the caller's string.
		// Returns false, with the error set, when the host, port or nickname is not usable.
		bool Start(std::string const & host, int port, std::string const & nick, std::string & password);

		// Signs out, if signed in, and closes. Safe to call twice.
		void Stop(void);

		StateType State(void) const;
		ErrorType Error(void) const;
		std::string Server_Text(void) const;
		std::string Nick(void) const;

		LobbyModelType Lobby(void) const;

		// The start message, once; owner says whether the local player hosts the game.
		bool Take_Game_Start(GameStartType & start, bool & owner);

		// Lines for the lobby. Nothing is sent before the sign-in has finished.
		void Refresh_List(void);
		void Join(std::string const & channel, std::string const & key);
		void Leave(void);
		void Say(std::string const & text, bool action);

		// A game channel: JOIN with the key, then the user limit.
		void Create_Game(std::string const & channel, int max_players, std::string const & key);

		// The two placeholder wire forms (see Wire_Steps); the screen sends them only when allowed.
		void Send_Game_Options(std::string const & options);
		void Start_Game(void);

	private:
		void Queue(std::string const & line);
		std::shared_ptr<ClientSharedType> Shared;
};

unsigned Tick_Count(void);

}
