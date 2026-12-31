// Optional Epic relay developer helper. No engine objects cross the pipe.

#pragma once

#include "account.h"
#include "bridge.h"

#include <eos_p2p.h>

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The games at Epic, which share the relay's pipe and its sign-in.
class LobbyInterface
{
	public:
		virtual ~LobbyInterface(void) = default;
		virtual bool Begin(EOS_ProductUserId local, EOS_EpicAccountId epic, std::uint64_t now) = 0;
		virtual void Tick(std::uint64_t now) = 0;
		// False for a line that is malformed or out of place.
		virtual bool Command(std::string_view line) = 0;
		virtual void Leave(void) = 0;
		// Says nothing more, and leaves the game at that time.
		virtual void End(std::uint64_t at) = 0;
};


class RelayClass final : public AccountLoginClass
{
	public:
		using WriteType = bool (*)(std::string_view);

		// With a lobby the player signs in with an Epic account, and otherwise as this device.
		RelayClass(EOS_HConnect connect, EOS_HP2P p2p, WriteType write, LobbyInterface * lobby = nullptr, EOS_HAuth auth = nullptr,
			AskType ask = AskType::NEVER);
		~RelayClass(void);
		RelayClass(RelayClass const &) = delete;
		RelayClass & operator=(RelayClass const &) = delete;

		void Start(std::uint64_t now);
		void Tick(std::uint64_t now);
		void Feed(std::string_view bytes);
		bool Running(void) const override {return(State != Phase::STOPPED && State != Phase::FAILED);}
		bool Failed(void) const {return(State == Phase::FAILED);}
		// A match in another process uses the bridge, so the helper goes on without the pipes.
		bool Handed_Over(void) const {return(Bridge.Following());}

	private:
		// A pair ends with its one connection. A room goes on while its players come, go and lose their connections.
		enum class Phase {LOGIN, READY, PAIR, ROOM, STOPPED, FAILED};

		struct PeerType
		{
			EOS_ProductUserId Id = nullptr;
			std::string Name;
			std::uint32_t Lobby = 0;	// What the datagrams name the player by; both 0 in a pair, where all go to the one peer.
			std::uint32_t Match = 0;
			bool Up = false;
			std::uint64_t Deadline = 0;
			std::uint64_t NextOpen = 0;
		};

		void Fail(std::string_view message);
		void Emit(std::string_view line);
		void Asking(void) override;
		void Signed_In(std::string const & name, bool account) override;
		void Forgotten(void) override {}
		void Refused(std::string const & error) override {Fail(error);}
		bool Check_Policy(void);
		void Command(std::string_view line);
		void Begin(Phase phase, std::string other, std::string name);
		void Close_Room(void);
		void Leave(void);
		void Add_Peer(std::string_view words);
		void Drop_Peer(std::string name);
		void Open_Bridge(void);
		void Hand_Over(std::string_view process);
		void Lost(PeerType & peer);
		bool Accept(PeerType const & peer);
		void Open_Peers(void);
		void Close_Peer(PeerType const & peer);
		void Send(PeerType const & peer, std::uint8_t channel, std::span<std::uint8_t const> bytes);
		void Send_Datagram(std::span<std::uint8_t> bytes);
		void Take_Datagram(PeerType const & from, std::span<std::uint8_t const> bytes, bool detour);
		void Receive(void);
		bool Paired(void) const {return(State == Phase::PAIR && Peers.front().Up);}
		PeerType * Find(EOS_ProductUserId id);
		PeerType * Find(EOS_ProductUserId id, EOS_P2P_SocketId const * socket);
		PeerType * Named(std::uint32_t id);
		PeerType const * Detour(void);

		static void EOS_CALL Expiring(EOS_Connect_AuthExpirationCallbackInfo const * info);
		static void EOS_CALL Request(EOS_P2P_OnIncomingConnectionRequestInfo const * info);
		static void EOS_CALL Established(EOS_P2P_OnPeerConnectionEstablishedInfo const * info);
		static void EOS_CALL Interrupted(EOS_P2P_OnPeerConnectionInterruptedInfo const * info);
		static void EOS_CALL Closed(EOS_P2P_OnRemoteConnectionClosedInfo const * info);

		EOS_HP2P P2P;
		WriteType Write;
		LobbyInterface * const Lobby;
		Phase State = Phase::LOGIN;
		std::vector<PeerType> Peers;
		EOS_ProductUserId Host = nullptr;	// Of a room.
		EOS_P2P_SocketId Socket{};
		EOS_NotificationId OnExpiring = EOS_INVALID_NOTIFICATIONID;
		EOS_NotificationId OnRequest = EOS_INVALID_NOTIFICATIONID;
		EOS_NotificationId OnEstablished = EOS_INVALID_NOTIFICATIONID;
		EOS_NotificationId OnInterrupted = EOS_INVALID_NOTIFICATIONID;
		EOS_NotificationId OnClosed = EOS_INVALID_NOTIFICATIONID;
		std::uint64_t Now = 0;
		std::uint64_t Deadline = 0;
		std::uint64_t LastWords = 0;
		std::string Input;
		BridgeClass Bridge;
};
