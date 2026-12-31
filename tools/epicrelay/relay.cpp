// The helper owns a single login for its lifetime, and a socket with one peer or the other players of a room.

#include "relay.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstring>

namespace {

constexpr std::uint8_t OPEN_CHANNEL = 0;
constexpr std::uint8_t DATA_CHANNEL = 1;
constexpr std::uint8_t BRIDGE_CHANNEL = 2;
constexpr std::uint8_t DETOUR_CHANNEL = 3;		// Bridge datagrams that another player of the room passes on.
constexpr std::size_t MAX_DATA = 1100;
constexpr std::size_t MAX_PEERS = 15;
constexpr std::uint64_t TIMEOUT = 60'000;
constexpr std::uint64_t ASK_TIMEOUT = 300'000;	// The player signs in in a browser.
constexpr std::uint64_t OPEN_EVERY = 1000;
constexpr std::uint64_t OPEN_RARELY = 10'000;	// Once a player in a room has been away for longer than TIMEOUT.
constexpr std::uint64_t LINGER = 1000;
constexpr std::uint64_t LOBBY_LINGER = 30'000;	// Others may still be on their way into the match.
constexpr int BRIDGE_BURST = 64;
constexpr std::string_view HEX = "0123456789abcdef";
static_assert(MAX_DATA <= EOS_P2P_MAX_PACKET_SIZE);


int Digit(char ch)
{
	if (ch >= '0' && ch <= '9') return(ch - '0');
	if (ch >= 'a' && ch <= 'f') return(ch - 'a' + 10);
	if (ch >= 'A' && ch <= 'F') return(ch - 'A' + 10);
	return(-1);
}


bool Read_Number(std::string_view text, int base, auto & number)
{
	auto const end = text.data() + text.size();
	auto const result = std::from_chars(text.data(), end, number, base);
	return(result.ec == std::errc() && result.ptr == end);
}


template <typename Info>
RelayClass & Owner(Info const * info)
{
	return(*static_cast<RelayClass *>(info->ClientData));
}

}


RelayClass::RelayClass(EOS_HConnect connect, EOS_HP2P p2p, WriteType write, LobbyInterface * lobby, EOS_HAuth auth, AskType ask) :
	AccountLoginClass(connect, auth, ask, WithFriends()),
	P2P(p2p),
	Write(write),
	Lobby(lobby)
{
}


RelayClass::~RelayClass(void)
{
	if (OnExpiring) EOS_Connect_RemoveNotifyAuthExpiration(Connect, OnExpiring);
	Close_Room();
}


void RelayClass::Close_Room(void)
{
	if (OnRequest) EOS_P2P_RemoveNotifyPeerConnectionRequest(P2P, OnRequest);
	if (OnEstablished) EOS_P2P_RemoveNotifyPeerConnectionEstablished(P2P, OnEstablished);
	if (OnInterrupted) EOS_P2P_RemoveNotifyPeerConnectionInterrupted(P2P, OnInterrupted);
	if (OnClosed) EOS_P2P_RemoveNotifyPeerConnectionClosed(P2P, OnClosed);
	OnRequest = OnEstablished = OnInterrupted = OnClosed = EOS_INVALID_NOTIFICATIONID;
	for (PeerType const & peer : Peers) Close_Peer(peer);
	Peers.clear();
	Bridge.Close();
	LastWords = 0;
}


void RelayClass::Leave(void)
{
	Close_Room();
	State = Phase::READY;
	Lobby->Leave();
	Emit("LEFT");
}


void RelayClass::Fail(std::string_view message)
{
	if (Running()) {
		State = Phase::FAILED;
		Write(message);
	}
}


void RelayClass::Emit(std::string_view line)
{
	if (Running() && !Handed_Over() && !Write(line)) State = Phase::STOPPED;
}


bool RelayClass::Check_Policy(void)
{
	if (!Running()) return(false);
	EOS_ERelayControl control{};
	EOS_P2P_GetRelayControlOptions options{EOS_P2P_GETRELAYCONTROL_API_LATEST};
	if (EOS_P2P_GetRelayControl(P2P, &options, &control) != EOS_EResult::EOS_Success
		|| control != EOS_ERelayControl::EOS_RC_ForceRelays) {
		Fail("ERROR POLICY");
		return(false);
	}
	return(true);
}


void RelayClass::Start(std::uint64_t now)
{
	Now = now;
	Deadline = now + TIMEOUT;
	EOS_P2P_SetRelayControlOptions options{EOS_P2P_SETRELAYCONTROL_API_LATEST, EOS_ERelayControl::EOS_RC_ForceRelays};
	if (EOS_P2P_SetRelayControl(P2P, &options) != EOS_EResult::EOS_Success || !Check_Policy()) {
		Fail("ERROR POLICY");
		return;
	}
	EOS_Connect_AddNotifyAuthExpirationOptions expiring{EOS_CONNECT_ADDNOTIFYAUTHEXPIRATION_API_LATEST};
	OnExpiring = EOS_Connect_AddNotifyAuthExpiration(Connect, &expiring, this, Expiring);
	Start_Account();
}


// A sign-in lasts an hour and a match can last longer.
void EOS_CALL RelayClass::Expiring(EOS_Connect_AuthExpirationCallbackInfo const * info)
{
	auto & link = Owner(info);
	if (link.Running()) link.Renew_Login();
}


void RelayClass::Asking(void)
{
	Deadline = Now + ASK_TIMEOUT;
	Emit("SIGNIN");
}


void RelayClass::Signed_In(std::string const & name, bool)
{
	if (State != Phase::LOGIN || !Check_Policy()) return;
	if (!Local) return(Fail("ERROR LOGIN"));
	State = Phase::READY;
	Emit("READY " + name);
	if (Lobby && !Lobby->Begin(Local, Epic, Now)) Fail("ERROR SDK");
}


void RelayClass::Feed(std::string_view bytes)
{
	for (char const ch : bytes) {
		if (!Running()) return;
		if (ch == '\n') {
			Command(Input);
			Input.clear();
		} else if (ch < ' ' || ch > '~' || Input.size() >= 5 + 2 * MAX_DATA) {
			Fail("ERROR PROTOCOL");
		} else {
			Input.push_back(ch);
		}
	}
}


void RelayClass::Command(std::string_view line)
{
	if (line == "STOP") {
		State = Phase::STOPPED;
		return;
	}
	if (Lobby && State != Phase::LOGIN && line == "LEAVE") return(Leave());
	bool const room = line.starts_with("ROOM ");
	if (State == Phase::READY && (room || (!Lobby && line.starts_with("PAIR "))) && line.size() == 70 && line[37] == ' ') {
		Begin(room ? Phase::ROOM : Phase::PAIR, std::string(line.substr(5, 32)), std::string(line.substr(38)));
		return;
	}
	if (line == "BRIDGE" && Paired() && !Bridge.Port()) return(Open_Bridge());
	if (line.starts_with("MATCH ") && Bridge.Port() && !Handed_Over()) return(Hand_Over(line.substr(6)));
	if (line.starts_with("PEER ") && State == Phase::ROOM) return(Add_Peer(line.substr(5)));
	if (line.starts_with("DROP ") && State == Phase::ROOM) return(Drop_Peer(std::string(line.substr(5))));
	if (Lobby && State != Phase::LOGIN && Lobby->Command(line)) return;
	// The connection may just be coming back, and a datagram is lost then as on any other day.
	if (State == Phase::PAIR && !Paired() && Bridge.Port() && line.starts_with("SEND ")) return;
	if (!Paired() || !line.starts_with("SEND ") || line.size() <= 5 || (line.size() - 5) % 2 != 0) {
		Fail("ERROR PROTOCOL");
		return;
	}
	line.remove_prefix(5);
	std::array<std::uint8_t, MAX_DATA> data;
	for (std::size_t i = 0; i < line.size(); i += 2) {
		int const high = Digit(line[i]);
		int const low = Digit(line[i + 1]);
		if (high < 0 || low < 0) {
			Fail("ERROR PROTOCOL");
			return;
		}
		data[i / 2] = static_cast<std::uint8_t>(high * 16 + low);
	}
	Send(Peers.front(), DATA_CHANNEL, std::span(data).first(line.size() / 2));
}


// The other player of a pair, or the host of a room, which may be this one.
void RelayClass::Begin(Phase phase, std::string other, std::string name)
{
	if (!Normalize_Id(other) || !Normalize_Id(name)) {
		Fail("ERROR PROTOCOL");
		return;
	}
	EOS_ProductUserId const id = EOS_ProductUserId_FromString(other.c_str());
	if (!id || (phase == Phase::PAIR && id == Local)) {
		Fail("ERROR PROTOCOL");
		return;
	}
	Socket.ApiVersion = EOS_P2P_SOCKETID_API_LATEST;
	std::memcpy(Socket.SocketName, name.c_str(), name.size() + 1);
	EOS_P2P_AddNotifyPeerConnectionRequestOptions request{EOS_P2P_ADDNOTIFYPEERCONNECTIONREQUEST_API_LATEST, Local, &Socket};
	EOS_P2P_AddNotifyPeerConnectionEstablishedOptions connected{EOS_P2P_ADDNOTIFYPEERCONNECTIONESTABLISHED_API_LATEST, Local, &Socket};
	EOS_P2P_AddNotifyPeerConnectionInterruptedOptions interrupted{EOS_P2P_ADDNOTIFYPEERCONNECTIONINTERRUPTED_API_LATEST, Local, &Socket};
	EOS_P2P_AddNotifyPeerConnectionClosedOptions closed{EOS_P2P_ADDNOTIFYPEERCONNECTIONCLOSED_API_LATEST, Local, &Socket};
	OnRequest = EOS_P2P_AddNotifyPeerConnectionRequest(P2P, &request, this, Request);
	OnEstablished = EOS_P2P_AddNotifyPeerConnectionEstablished(P2P, &connected, this, Established);
	OnInterrupted = EOS_P2P_AddNotifyPeerConnectionInterrupted(P2P, &interrupted, this, Interrupted);
	OnClosed = EOS_P2P_AddNotifyPeerConnectionClosed(P2P, &closed, this, Closed);
	if (!OnRequest || !OnEstablished || !OnInterrupted || !OnClosed) {
		Fail("ERROR SDK");
		return;
	}
	State = phase;
	if (phase == Phase::ROOM) {
		Host = id;
		Open_Bridge();
		return;
	}
	Peers.push_back({.Id = id, .Name = other, .Deadline = Now + TIMEOUT});
	Accept(Peers.front());
}


void RelayClass::Add_Peer(std::string_view words)
{
	PeerType peer;
	peer.Name = words.substr(0, 32);
	bool const valid = words.size() == 50 && words[32] == ' ' && words[41] == ' ' && Normalize_Id(peer.Name)
		&& Read_Number(words.substr(33, 8), 16, peer.Lobby) && Read_Number(words.substr(42), 16, peer.Match);
	auto const taken = [this](std::uint32_t id) {return(!id || id == BridgeClass::EVERYONE || Named(id));};
	if (valid) peer.Id = EOS_ProductUserId_FromString(peer.Name.c_str());
	if (!peer.Id || peer.Id == Local || Find(peer.Id) || Peers.size() >= MAX_PEERS || peer.Lobby == peer.Match
		|| taken(peer.Lobby) || taken(peer.Match)) return(Fail("ERROR PROTOCOL"));
	peer.Deadline = Now + TIMEOUT;
	Peers.push_back(peer);
}


void RelayClass::Drop_Peer(std::string name)
{
	auto const gone = Normalize_Id(name) ? std::find_if(Peers.begin(), Peers.end(), [&](PeerType const & peer) {return(peer.Name == name);}) : Peers.end();
	if (gone == Peers.end()) return(Fail("ERROR PROTOCOL"));
	Close_Peer(*gone);
	Peers.erase(gone);
}


void RelayClass::Close_Peer(PeerType const & peer)
{
	EOS_P2P_CloseConnectionOptions options{EOS_P2P_CLOSECONNECTION_API_LATEST, Local, peer.Id, &Socket};
	EOS_P2P_CloseConnection(P2P, &options);
}


void RelayClass::Open_Bridge(void)
{
	if (!Bridge.Open()) return(Fail("ERROR SDK"));
	Emit("BRIDGE " + std::to_string(Bridge.Port()));
}


void RelayClass::Hand_Over(std::string_view process)
{
	unsigned long id = 0;
	if (!Read_Number(process, 10, id) || !id) return(Fail("ERROR PROTOCOL"));
	if (!Bridge.Follow(id)) return(Fail("ERROR LOST"));
	Write("MATCH");
	if (Lobby) Lobby->End(Now + LOBBY_LINGER);
}


// A test ends with its connection, but a room or a match waits for it to come back.
void RelayClass::Lost(PeerType & peer)
{
	if (!Bridge.Port()) return(Fail("ERROR LOST"));
	if (!peer.Up) return;
	peer.Up = false;
	peer.Deadline = Now + TIMEOUT;
	peer.NextOpen = 0;
	if (State == Phase::ROOM) Emit("DOWN " + peer.Name);
}


RelayClass::PeerType * RelayClass::Find(EOS_ProductUserId id)
{
	auto const found = std::find_if(Peers.begin(), Peers.end(), [id](PeerType const & peer) {return(peer.Id == id);});
	return(found != Peers.end() ? &*found : nullptr);
}


RelayClass::PeerType * RelayClass::Find(EOS_ProductUserId id, EOS_P2P_SocketId const * socket)
{
	bool const ours = Running() && socket && std::strncmp(Socket.SocketName, socket->SocketName, sizeof(Socket.SocketName)) == 0;
	return(ours ? Find(id) : nullptr);
}


RelayClass::PeerType * RelayClass::Named(std::uint32_t id)
{
	auto const found = std::find_if(Peers.begin(), Peers.end(), [id](PeerType const & peer) {return(peer.Lobby == id || peer.Match == id);});
	return(found != Peers.end() ? &*found : nullptr);
}


// Who passes on what cannot be sent to a player: the host, whom everybody has reached before, or else anybody.
RelayClass::PeerType const * RelayClass::Detour(void)
{
	if (State != Phase::ROOM) return(nullptr);
	PeerType const * const host = Find(Host);
	if (host && host->Up) return(host);
	auto const other = std::find_if(Peers.begin(), Peers.end(), [](PeerType const & peer) {return(peer.Up);});
	return(other != Peers.end() ? &*other : nullptr);
}


bool RelayClass::Accept(PeerType const & peer)
{
	if (!Check_Policy()) return(false);
	EOS_P2P_AcceptConnectionOptions options{EOS_P2P_ACCEPTCONNECTION_API_LATEST, Local, peer.Id, &Socket};
	if (EOS_P2P_AcceptConnection(P2P, &options) == EOS_EResult::EOS_Success) return(true);
	if (!Bridge.Port()) Fail("ERROR LOST");
	return(false);
}


void EOS_CALL RelayClass::Request(EOS_P2P_OnIncomingConnectionRequestInfo const * info)
{
	auto & link = Owner(info);
	auto const peer = link.Find(info->RemoteUserId, info->SocketId);
	if (info->LocalUserId == link.Local && peer) link.Accept(*peer);
}


void EOS_CALL RelayClass::Established(EOS_P2P_OnPeerConnectionEstablishedInfo const * info)
{
	auto & link = Owner(info);
	if (!link.Running()) return;
	if (info->NetworkType != EOS_ENetworkConnectionType::EOS_NCT_RelayedConnection || !link.Check_Policy()) {
		link.Fail("ERROR POLICY");
		return;
	}
	auto const peer = link.Find(info->RemoteUserId, info->SocketId);
	if (info->LocalUserId != link.Local || !peer || peer->Up) return;
	peer->Up = true;
	if (link.State == Phase::ROOM) link.Emit("UP " + peer->Name);
	else if (!link.Bridge.Port()) link.Emit("RELAY");
}


void EOS_CALL RelayClass::Interrupted(EOS_P2P_OnPeerConnectionInterruptedInfo const * info)
{
	auto & link = Owner(info);
	auto const peer = link.Find(info->RemoteUserId, info->SocketId);
	if (info->LocalUserId == link.Local && peer) link.Lost(*peer);
}


void EOS_CALL RelayClass::Closed(EOS_P2P_OnRemoteConnectionClosedInfo const * info)
{
	auto & link = Owner(info);
	auto const peer = link.Find(info->RemoteUserId, info->SocketId);
	if (info->LocalUserId != link.Local || !peer) return;
	bool const left = info->Reason == EOS_EConnectionClosedReason::EOS_CCR_ClosedByPeer;
	if (left && link.State == Phase::PAIR) return(link.Fail("ERROR LOST"));
	link.Lost(*peer);
	// The game says who is in its room, but nobody comes back into a match.
	if (left && link.Handed_Over()) link.Peers.erase(link.Peers.begin() + (peer - link.Peers.data()));
}


void RelayClass::Send(PeerType const & peer, std::uint8_t channel, std::span<std::uint8_t const> bytes)
{
	if (!Check_Policy()) return;
	EOS_P2P_SendPacketOptions options{};
	options.ApiVersion = EOS_P2P_SENDPACKET_API_LATEST;
	options.LocalUserId = Local;
	options.RemoteUserId = peer.Id;
	options.SocketId = &Socket;
	options.Channel = channel;
	options.DataLengthBytes = static_cast<std::uint32_t>(bytes.size());
	options.Data = bytes.data();
	options.bAllowDelayedDelivery = channel == OPEN_CHANNEL ? EOS_TRUE : EOS_FALSE;
	options.Reliability = EOS_EPacketReliability::EOS_PR_UnreliableUnordered;
	options.bDisableAutoAcceptConnection = EOS_TRUE;
	// With a bridge open, one that Epic does not take counts as lost on the way.
	if (EOS_P2P_SendPacket(P2P, &options) != EOS_EResult::EOS_Success && !Bridge.Port()) Fail("ERROR LOST");
}


// One of the game's datagrams on its way out. While the connection to a player is away it goes by way of another one
// in the room, or is dropped without any. Kept, they would all arrive late at once.
void RelayClass::Send_Datagram(std::span<std::uint8_t> bytes)
{
	std::uint32_t const receiver = BridgeClass::Receiver(bytes);
	PeerType const * const detour = Detour();
	for (PeerType const & peer : Peers) {
		if (State == Phase::ROOM) {
			if (receiver == BridgeClass::EVERYONE) BridgeClass::Set_Receiver(bytes, peer.Lobby);
			else if (receiver != peer.Lobby && receiver != peer.Match) continue;
		}
		if (peer.Up) Send(peer, BRIDGE_CHANNEL, bytes);
		else if (detour) Send(*detour, DETOUR_CHANNEL, bytes);
	}
}


// In a room each player speaks for himself. On a detour a datagram is passed on once, and only for the one who sent it.
void RelayClass::Take_Datagram(PeerType const & from, std::span<std::uint8_t const> bytes, bool detour)
{
	if (bytes.size() <= BridgeClass::HEADER) return;
	if (State == Phase::ROOM) {
		PeerType const * const sender = Named(BridgeClass::Sender(bytes));
		if (!sender || (sender != &from && !detour)) return;
		PeerType const * const receiver = Named(BridgeClass::Receiver(bytes));
		if (receiver) {
			if (detour && sender == &from && receiver != sender && receiver->Up) Send(*receiver, DETOUR_CHANNEL, bytes);
			return;
		}
	}
	Bridge.Deliver(bytes);
}


void RelayClass::Receive(void)
{
	std::array<std::uint8_t, EOS_P2P_MAX_PACKET_SIZE> packet;
	EOS_P2P_ReceivePacketOptions options{EOS_P2P_RECEIVEPACKET_API_LATEST, Local, static_cast<std::uint32_t>(packet.size()), nullptr};
	for (int count = 0; count < 64 && Running(); ++count) {
		EOS_ProductUserId peer = nullptr;
		EOS_P2P_SocketId socket{};
		std::uint8_t channel = 0;
		std::uint32_t size = 0;
		EOS_EResult const result = EOS_P2P_ReceivePacket(P2P, &options, &peer, &socket, &channel, packet.data(), &size);
		if (result == EOS_EResult::EOS_NotFound) return;
		if (result != EOS_EResult::EOS_Success) {
			Fail("ERROR SDK");
			return;
		}
		PeerType const * const from = Find(peer, &socket);
		if (!from || !from->Up || size == 0 || size > MAX_DATA) continue;
		if (channel == BRIDGE_CHANNEL || channel == DETOUR_CHANNEL) {
			Take_Datagram(*from, std::span(packet).first(size), channel == DETOUR_CHANNEL);
		}
		if (channel != DATA_CHANNEL || State != Phase::PAIR || Handed_Over()) continue;
		std::string out = "DATA ";
		out.reserve(5 + size * 2);
		for (std::uint8_t const byte : std::span(packet).first(size)) {
			out.push_back(HEX[byte >> 4]);
			out.push_back(HEX[byte & 15]);
		}
		Emit(out);
	}
}


void RelayClass::Open_Peers(void)
{
	for (PeerType & peer : Peers) {
		if (peer.Up || !Running()) continue;
		bool const late = Now >= peer.Deadline;
		if (late && State == Phase::PAIR) return(Fail("ERROR LOST"));
		if (Now < peer.NextOpen) continue;
		// Epic asks for a new acceptance once it has given a connection up.
		if (Bridge.Port()) Accept(peer);
		constexpr std::uint8_t open[] = {'O', 'P', 'E', 'N'};
		Send(peer, OPEN_CHANNEL, open);
		peer.NextOpen = Now + (late ? OPEN_RARELY : OPEN_EVERY);
	}
}


void RelayClass::Tick(std::uint64_t now)
{
	Now = now;
	// What the match said last still has to reach the other player.
	if (!LastWords && Bridge.Match_Over()) LastWords = now + LINGER;
	if (LastWords && now >= LastWords) State = Phase::STOPPED;
	if (!Check_Policy()) return;
	if (Local && EOS_Connect_GetLoginStatus(Connect, Local) != EOS_ELoginStatus::EOS_LS_LoggedIn) {
		Fail("ERROR LOGIN");
	} else if (State == Phase::LOGIN && now >= Deadline) {
		Fail("ERROR LOGIN");
	} else {
		Keep_Login(now);
		if (Lobby && State != Phase::LOGIN) Lobby->Tick(now);
		Open_Peers();
		if (std::any_of(Peers.begin(), Peers.end(), [](PeerType const & peer) {return(peer.Up);})) Receive();
	}

	std::array<std::uint8_t, MAX_DATA> datagram;
	for (int count = 0; count < BRIDGE_BURST && Running(); ++count) {
		std::size_t const size = Bridge.Take(datagram);
		if (!size) break;
		Send_Datagram(std::span(datagram).first(size));
	}
}
