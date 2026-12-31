/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "epicroom.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// The games that players with an Epic account host, and the one this player is in. Epic keeps the list and who is in a
// game; everything said in a game goes between the players over its relay.
class EpicLobbyClass
{
	public:
		enum class PhaseType {STARTING, BROWSER, READY, FAILED};	// BROWSER: Epic's page is open for the player to sign in.

		struct GameType
		{
			std::string Id;
			std::string Host;			// The host's Epic product user ID.
			int Members = 0;
			bool Friend = false;		// A friend of this player's Epic account is in it.
			std::string Text;			// What the host's game says about it, in the words of the lobby's GAME line.
			std::string Region;			// Broad region of the host's account (NA, EU, SA, APAC, ME, AF), or empty.
			bool operator==(GameType const &) const = default;
		};

		struct MemberType
		{
			std::string Id;
			std::string Key;
			std::string Name;			// Of the Epic account, UTF-8; empty until it is known.
		};

		static constexpr std::size_t TEXT_MAX = 1000;		// As much as Epic takes in one value.

		explicit EpicLobbyClass(std::shared_ptr<P2P::LobbyRelayInterface> relay) : Relay(std::move(relay)) {}

		void Tick(std::uint64_t now);
		PhaseType Phase(void) const;
		P2P::RelayError Error(void) const {return(Relay->Error());}
		std::string const & Own_Name(void) const {return(OwnName);}		// Of the Epic account, UTF-8.
		std::string const & Own_Region(void) const {return(OwnRegion);}	// Broad region tag, or empty.

		// The list as Epic gave it last. It is asked for again every few seconds while no game is open.
		std::vector<GameType> const & Games(void) const {return(List);}
		bool Is_Listed(void) const {return(Listed);}		// False until Epic has answered once.
		bool Is_Behind(void) const {return(Behind);}		// Epic did not answer the last time.
		int Revision(void) const {return(Changes);}			// Counts the changes to the list.
		void Refresh(void) {NextSearch = 0;}

		// One game at a time. The room is good for as long as this lobby is; Leave ends it. Nothing for a game that is not on the list.
		std::unique_ptr<EpicRoomClass> Host(int seats);
		std::unique_ptr<EpicRoomClass> Join(std::string const & id);
		void Leave(void);
		// Why Epic let the player not in or put him out, for the screen. Empty while all is well.
		std::string const & Closed(void) const {return(WhyClosed);}

		// For the room.
		std::vector<MemberType> const & Members(void) const {return(InGame);}
		void Announce(int seats, std::string const & text);
		void Put_Out(std::string const & id);

	private:
		std::unique_ptr<EpicRoomClass> Open(std::string const & host);
		void Hear(std::string_view line);
		void Close(std::string_view why);

		std::shared_ptr<P2P::LobbyRelayInterface> Relay;
		bool Browser = false;
		std::string OwnName;
		std::string OwnRegion;
		std::vector<GameType> List;
		std::vector<GameType> Coming;		// The list while its lines arrive.
		bool Listed = false;
		bool Behind = false;
		bool Searching = false;
		std::uint64_t NextSearch = 0;
		int Changes = 0;

		bool Playing = false;				// In a game or on the way into it.
		std::string HostId;					// Empty when the game is this player's own.
		std::string Key;					// What this player's room signs with.
		std::string Told;					// The game as Epic was told last.
		std::vector<MemberType> InGame;
		std::string WhyClosed;
};


// A room on that list. The players in it are those Epic says are in the game.
class LobbyRoomClass final : public GroupRoomClass
{
	public:
		LobbyRoomClass(EpicLobbyClass & lobby, std::shared_ptr<P2P::RelayInterface> relay, std::string const & host);

		void Tick(void) override;
		bool Is_Open(void) const override {return(GroupRoomClass::Is_Open() && Lobby.Closed().empty());}
		std::string Why(void) const override {return(Lobby.Closed());}
		void Announce(int seats, std::string const & text) override {Lobby.Announce(seats, text);}
		void Put_Out(PlayerType const & player) override {Lobby.Put_Out(player.Id);}
		std::string Account(PlayerType const & player) const override;

	private:
		EpicLobbyClass & Lobby;
};
