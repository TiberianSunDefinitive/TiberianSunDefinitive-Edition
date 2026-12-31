/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "epicpipe.h"
#include "lankeys.h"
#include "privateplay.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// A game room whose players reach each other over an Epic relay. The lobby plays in it as in a room of the local
// network, and the match takes over the relay.
class EpicRoomClass
{
	public:
		struct PlayerType
		{
			std::string Id;				// His Epic product user ID, in a room for more than two.
			std::string Key;			// What his lobby signs with,
			std::string KeyID;			// and the ID of that.
			std::uint32_t Lobby = 0;	// What the relay knows his lobby by, and then his match.
			std::uint32_t Match = 0;
		};

		virtual ~EpicRoomClass(void) = default;
		virtual void Tick(void) = 0;
		virtual bool Is_Open(void) const = 0;		// False once the room is over.
		virtual int Port(void) const = 0;			// The relay helper's on this PC, once it is there.
		virtual bool Hand_Over(unsigned long process) = 0;

		// What only a room on the list of games at Epic does: the host says how it is listed and puts players out.
		virtual void Announce(int, std::string const &) {}
		virtual void Put_Out(PlayerType const &) {}
		virtual std::string Why(void) const {return(std::string());}	// Why it is over, where Epic has said so.
		// The name of the player's Epic account, once it is known.
		virtual std::string Account(PlayerType const &) const {return(std::string());}

		std::vector<PlayerType> const & Others(void) const {return(Players);}
		std::uint32_t Own_Lobby(void) const {return(Own.Lobby);}
		std::uint32_t Receiver(void) const {return(Everyone);}
		int Revision(void) const {return(Changes);}		// Counts the changes to who is in it.

		// The one with this key ID or with this lobby number, this player too.
		PlayerType const * By_Key(std::string const & id) const;
		PlayerType const * By_Lobby(std::uint32_t lobby) const;

		bool Host = false;
		bool Friends = false;			// For two, by a friend code.
		int Seats = 8;
		std::string Handle;				// What this player goes by in it; empty for the name of his profile.
		std::string Name;				// What the host has called it, and its password, which a guest has typed in.
		std::string Password;
		std::string HostKeyID;			// Only his room is the one to join.
		LanKeys::KeyPairClass Keys;		// What this lobby signs with.
		std::string Ended;				// Why the room closed, for the menu.

	protected:
		PlayerType Own;
		std::vector<PlayerType> Players;
		std::uint32_t Everyone = 0;		// What the relay takes a line for all the others by.
		int Changes = 0;
};


// The room the Private Play page opens for two. The friend's game was given the key over the encrypted link.
class FriendRoomClass final : public EpicRoomClass
{
	public:
		explicit FriendRoomClass(bool host);

		// Asks for the room on a link whose test has passed. The room takes the link once its phase is ROOM.
		bool Open(P2P::PrivateLinkClass & link) {return(Keys.Create() && link.Open_Room(Keys.Key()));}
		void Take(std::unique_ptr<P2P::PrivateLinkClass> link);

		void Tick(void) override {Link->Tick();}
		bool Is_Open(void) const override {return(Link->Phase() == P2P::PrivatePhase::ROOM);}
		int Port(void) const override {return(Link->Room_Port());}
		bool Hand_Over(unsigned long process) override {return(Link->Hand_Over(process));}

	private:
		std::unique_ptr<P2P::PrivateLinkClass> Link;
};


// A room for up to sixteen players of a group kept elsewhere, which says at any time who belongs to it.
class GroupRoomClass : public EpicRoomClass
{
	public:
		struct MemberType
		{
			std::string Id;
			std::string Key;
			bool operator==(MemberType const &) const = default;
		};
		using MembersType = std::vector<MemberType>;		// This player may be among them.

		static constexpr std::size_t PLAYERS_MAX = 16;

		// The host is named by his ID; without one the room is this player's own.
		GroupRoomClass(std::shared_ptr<P2P::RelayInterface> relay, std::function<MembersType(void)> members, std::string const & host);

		std::string Local_Id(void) const {return(std::string(Relay->Local_Id()));}	// Empty until Epic has signed this PC in.
		int Reached(void) const;		// How many of the others without anybody's help.

		void Tick(void) override;
		bool Is_Open(void) const override {return(!Over && Relay->Error() == P2P::RelayError::NONE);}
		int Port(void) const override {return(Relay->Bridge_Port());}
		bool Hand_Over(unsigned long process) override {return(Relay->Hand_Over(process));}

	private:
		void Number(PlayerType & player) const;
		void Enter(void);
		void Follow(void);

		std::shared_ptr<P2P::RelayInterface> Relay;
		std::function<MembersType(void)> Members;
		MembersType Known;
		std::string HostId;
		bool Entered = false;
		bool Over = false;
};

// The room the lobby opens next or is in.
inline std::unique_ptr<EpicRoomClass> EpicRoom;
