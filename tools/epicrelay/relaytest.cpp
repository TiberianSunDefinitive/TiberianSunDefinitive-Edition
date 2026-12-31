// Offline tests of the helper's actual state machine and wire format.
#include "relay.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

using Result = EOS_EResult;
using Control = EOS_ERelayControl;
using Network = EOS_ENetworkConnectionType;

char const LOCAL_ID[] = "0123456789abcdef0123456789abcdef";
char const REMOTE_ID[] = "98abcdef7654321098abcdef76543210";
char const NAME[] = "1111111111111111111111111111111a";
char const THIRD_ID[] = "33333333333333333333333333333333";
std::string const PAIR = std::string("PAIR ") + REMOTE_ID + " " + NAME + "\n";
EOS_ProductUserId const LOCAL = reinterpret_cast<EOS_ProductUserId>(1);
EOS_ProductUserId const REMOTE = reinterpret_cast<EOS_ProductUserId>(2);
EOS_ProductUserId const THIRD = reinterpret_cast<EOS_ProductUserId>(3);
EOS_HAuth const AUTH = reinterpret_cast<EOS_HAuth>(4);
EOS_EpicAccountId const EPIC = reinterpret_cast<EOS_EpicAccountId>(5);
int Failures = 0;

struct RoomPacketType
{
	EOS_ProductUserId Peer;
	std::uint8_t Channel;
	std::vector<std::uint8_t> Bytes;
	bool operator==(RoomPacketType const &) const = default;
};

struct DoubleType
{
	bool Room = false;
	std::vector<RoomPacketType> RoomSent;
	std::vector<RoomPacketType> RoomArriving;
	std::vector<EOS_ProductUserId> RoomOpened;
	std::vector<EOS_ProductUserId> RoomClosed;
	std::vector<std::string> Output;
	Control Policy = Control::EOS_RC_AllowRelays;
	bool IgnorePolicy = false;
	bool NewLogin = false;
	bool Waiting = false;
	bool LoggedOut = false;
	bool Received = false;
	int Dropped = 0;
	int Accepts = 0;
	int OpenCount = 0;
	int Sends = 0;
	int Logins = 0;
	int Refusals = 0;
	std::vector<EOS_ELoginCredentialType> Accounts;
	Result Remembered = Result::EOS_Success;
	Result Token = Result::EOS_Success;
	Result Link = Result::EOS_Success;
	bool KnownAccount = true;
	int AccountLogins = 0;
	int Links = 0;
	int Removed = 0;
	std::vector<std::vector<std::uint8_t>> Bridged;
	std::vector<std::uint8_t> Arriving;
	EOS_Connect_OnAuthExpirationCallback Expiring = nullptr;
	EOS_P2P_SocketId Socket{};
	void * Session = nullptr;
	EOS_P2P_OnPeerConnectionEstablishedCallback Connected = nullptr;
	EOS_P2P_OnIncomingConnectionRequestCallback Request = nullptr;
	EOS_P2P_OnPeerConnectionInterruptedCallback Interrupt = nullptr;
	EOS_P2P_OnRemoteConnectionClosedCallback Closed = nullptr;
};

DoubleType Mock;


void Check(bool value, char const * test)
{
	if (!value) {
		std::printf("Failed %s\n", test);
		++Failures;
	}
}


bool Write(std::string_view line)
{
	Mock.Output.emplace_back(line);
	return(true);
}


void Pair(RelayClass & link)
{
	link.Start(100);
	Check(Mock.Output == std::vector<std::string>{"READY " + std::string(LOCAL_ID)}, "login");
	link.Feed(PAIR.substr(0, 33));
	Check(!Mock.Accepts, "partial command");
	link.Feed(PAIR.substr(33));
	link.Tick(110);
	link.Tick(1110);
	Check(Mock.OpenCount == 2 && Mock.Accepts == 1 && Mock.Output.size() == 1, "only OPEN during setup");
}


void Connect(Network path, EOS_ProductUserId peer = REMOTE)
{
	EOS_P2P_OnPeerConnectionEstablishedInfo info{Mock.Session, LOCAL, peer, &Mock.Socket, {}, path};
	Mock.Connected(&info);
}

}


// The test target defines the used SDK symbols locally and has no SDK library dependency.
EOS_Bool EOS_CALL EOS_EResult_IsOperationComplete(Result)
{
	return(EOS_TRUE);
}


char const * EOS_CALL EOS_EResult_ToString(Result)
{
	return("EOS_Test");
}


void EOS_CALL EOS_Auth_Login(EOS_HAuth, EOS_Auth_LoginOptions const * options, void * context, EOS_Auth_OnLoginCallback done)
{
	bool const browser = options->Credentials->Type == EOS_ELoginCredentialType::EOS_LCT_AccountPortal;
	Mock.Accounts.push_back(options->Credentials->Type);
	Check(options->ScopeFlags == (EOS_EAuthScopeFlags::EOS_AS_BasicProfile | EOS_EAuthScopeFlags::EOS_AS_FriendsList
		| EOS_EAuthScopeFlags::EOS_AS_Presence | EOS_EAuthScopeFlags::EOS_AS_Country), "all four account scopes requested");
	if (Mock.Waiting) return;
	EOS_Auth_LoginCallbackInfo info{};
	info.ResultCode = browser ? Result::EOS_Success : Mock.Remembered;
	info.ClientData = context;
	info.LocalUserId = EPIC;
	done(&info);
}


void EOS_CALL EOS_Auth_DeletePersistentAuth(EOS_HAuth, EOS_Auth_DeletePersistentAuthOptions const *, void *, EOS_Auth_OnDeletePersistentAuthCallback)
{
	Check(false, "sign-in kept");
}


Result EOS_CALL EOS_Auth_CopyIdToken(EOS_HAuth, EOS_Auth_CopyIdTokenOptions const * options, EOS_Auth_IdToken ** token)
{
	Check(options->AccountId == EPIC, "the account's own token");
	if (Mock.Token == Result::EOS_Success) *token = new EOS_Auth_IdToken{EOS_AUTH_IDTOKEN_API_LATEST, EPIC, "jwt"};
	return(Mock.Token);
}


void EOS_CALL EOS_Auth_IdToken_Release(EOS_Auth_IdToken * token)
{
	delete token;
}


void EOS_CALL EOS_Connect_LinkAccount(EOS_HConnect, EOS_Connect_LinkAccountOptions const *, void * context, EOS_Connect_OnLinkAccountCallback done)
{
	++Mock.Links;
	EOS_Connect_LinkAccountCallbackInfo info{Mock.Link, context, LOCAL};
	done(&info);
}


void EOS_CALL EOS_Connect_CreateDeviceId(EOS_HConnect, EOS_Connect_CreateDeviceIdOptions const *, void * context, EOS_Connect_OnCreateDeviceIdCallback done)
{
	if (Mock.Waiting) return;
	EOS_Connect_CreateDeviceIdCallbackInfo info{Mock.NewLogin ? Result::EOS_Success : Result::EOS_DuplicateNotAllowed, context};
	done(&info);
}


void EOS_CALL EOS_Connect_Login(EOS_HConnect, EOS_Connect_LoginOptions const * login, void * context, EOS_Connect_OnLoginCallback done)
{
	bool const account = login->Credentials->Type == EOS_EExternalCredentialType::EOS_ECT_EPIC_ID_TOKEN;
	Check(account ? !Mock.Accounts.empty() && std::strcmp(login->Credentials->Token, "jwt") == 0
		: login->Credentials->Type == EOS_EExternalCredentialType::EOS_ECT_DEVICEID_ACCESS_TOKEN && !login->Credentials->Token, "device only");
	++(account ? Mock.AccountLogins : Mock.Logins);
	EOS_Connect_LoginCallbackInfo info{Result::EOS_Success, context, LOCAL, nullptr};
	if (account ? !Mock.KnownAccount : Mock.NewLogin) {
		info.ResultCode = Result::EOS_InvalidUser;
		info.LocalUserId = nullptr;
		info.ContinuanceToken = reinterpret_cast<EOS_ContinuanceToken>(1);
	}
	done(&info);
}


EOS_NotificationId EOS_CALL EOS_Connect_AddNotifyAuthExpiration(EOS_HConnect, EOS_Connect_AddNotifyAuthExpirationOptions const *,
	void * context, EOS_Connect_OnAuthExpirationCallback callback)
{
	Mock.Session = context;
	Mock.Expiring = callback;
	return(5);
}


void EOS_CALL EOS_Connect_RemoveNotifyAuthExpiration(EOS_HConnect, EOS_NotificationId) {}


void EOS_CALL EOS_Connect_CreateUser(EOS_HConnect, EOS_Connect_CreateUserOptions const * options, void * context, EOS_Connect_OnCreateUserCallback done)
{
	Check(Mock.NewLogin && options->ContinuanceToken, "new account only with valid token");
	EOS_Connect_CreateUserCallbackInfo info{Result::EOS_Success, context, LOCAL};
	done(&info);
}


EOS_ELoginStatus EOS_CALL EOS_Connect_GetLoginStatus(EOS_HConnect, EOS_ProductUserId)
{
	return(Mock.LoggedOut ? EOS_ELoginStatus::EOS_LS_NotLoggedIn : EOS_ELoginStatus::EOS_LS_LoggedIn);
}


Result EOS_CALL EOS_ProductUserId_ToString(EOS_ProductUserId id, char * text, int32_t * size)
{
	if (id != LOCAL || *size < 33) return(Result::EOS_InvalidUser);
	std::memcpy(text, LOCAL_ID, 33);
	*size = 33;
	return(Result::EOS_Success);
}


EOS_ProductUserId EOS_CALL EOS_ProductUserId_FromString(char const * text)
{
	if (text[0] == 'f') return(reinterpret_cast<EOS_ProductUserId>(100 + std::strtoull(text + 24, nullptr, 16)));
	return(std::strcmp(text, REMOTE_ID) == 0 ? REMOTE : std::strcmp(text, THIRD_ID) == 0 ? THIRD : LOCAL);
}


Result EOS_CALL EOS_P2P_SetRelayControl(EOS_HP2P, EOS_P2P_SetRelayControlOptions const * options)
{
	if (!Mock.IgnorePolicy) Mock.Policy = options->RelayControl;
	return(Result::EOS_Success);
}


Result EOS_CALL EOS_P2P_GetRelayControl(EOS_HP2P, EOS_P2P_GetRelayControlOptions const *, Control * out)
{
	*out = Mock.Policy;
	return(Result::EOS_Success);
}


EOS_NotificationId EOS_CALL EOS_P2P_AddNotifyPeerConnectionRequest(EOS_HP2P, EOS_P2P_AddNotifyPeerConnectionRequestOptions const * options,
	void * context, EOS_P2P_OnIncomingConnectionRequestCallback callback)
{
	Mock.Socket = *options->SocketId;
	Mock.Session = context;
	Mock.Request = callback;
	return(1);
}


EOS_NotificationId EOS_CALL EOS_P2P_AddNotifyPeerConnectionEstablished(EOS_HP2P, EOS_P2P_AddNotifyPeerConnectionEstablishedOptions const *,
	void *, EOS_P2P_OnPeerConnectionEstablishedCallback callback)
{
	Mock.Connected = callback;
	return(2);
}


EOS_NotificationId EOS_CALL EOS_P2P_AddNotifyPeerConnectionInterrupted(EOS_HP2P, EOS_P2P_AddNotifyPeerConnectionInterruptedOptions const *,
	void *, EOS_P2P_OnPeerConnectionInterruptedCallback callback)
{
	Mock.Interrupt = callback;
	return(3);
}


EOS_NotificationId EOS_CALL EOS_P2P_AddNotifyPeerConnectionClosed(EOS_HP2P, EOS_P2P_AddNotifyPeerConnectionClosedOptions const *,
	void *, EOS_P2P_OnRemoteConnectionClosedCallback callback)
{
	Mock.Closed = callback;
	return(4);
}


void EOS_CALL EOS_P2P_RemoveNotifyPeerConnectionRequest(EOS_HP2P, EOS_NotificationId) {++Mock.Removed;}
void EOS_CALL EOS_P2P_RemoveNotifyPeerConnectionEstablished(EOS_HP2P, EOS_NotificationId) {++Mock.Removed;}
void EOS_CALL EOS_P2P_RemoveNotifyPeerConnectionInterrupted(EOS_HP2P, EOS_NotificationId) {++Mock.Removed;}
void EOS_CALL EOS_P2P_RemoveNotifyPeerConnectionClosed(EOS_HP2P, EOS_NotificationId) {++Mock.Removed;}


Result EOS_CALL EOS_P2P_AcceptConnection(EOS_HP2P, EOS_P2P_AcceptConnectionOptions const * options)
{
	Check(Mock.Policy == Control::EOS_RC_ForceRelays && (options->RemoteUserId == REMOTE || Mock.Room)
		&& std::strcmp(options->SocketId->SocketName, NAME) == 0, "private peer only");
	++Mock.Accepts;
	return(Mock.Refusals ? Result::EOS_InvalidRequest : Result::EOS_Success);
}


Result EOS_CALL EOS_P2P_CloseConnection(EOS_HP2P, EOS_P2P_CloseConnectionOptions const * options)
{
	Mock.RoomClosed.push_back(options->RemoteUserId);
	return(Result::EOS_Success);
}


Result EOS_CALL EOS_P2P_SendPacket(EOS_HP2P, EOS_P2P_SendPacketOptions const * packet)
{
	Check(packet->bDisableAutoAcceptConnection && (packet->RemoteUserId == REMOTE || Mock.Room) && packet->LocalUserId == LOCAL
		&& Mock.Policy == Control::EOS_RC_ForceRelays, "no auto acceptance");
	if (Mock.Room) {
		auto const bytes = static_cast<std::uint8_t const *>(packet->Data);
		if (packet->Channel == 0) Mock.RoomOpened.push_back(packet->RemoteUserId);
		else Mock.RoomSent.push_back({packet->RemoteUserId, packet->Channel, {bytes, bytes + packet->DataLengthBytes}});
		return(Mock.Refusals ? Result::EOS_LimitExceeded : Result::EOS_Success);
	}
	if (packet->Channel == 0) {
		Check(packet->DataLengthBytes == 4 && std::memcmp(packet->Data, "OPEN", 4) == 0, "internal OPEN");
		++Mock.OpenCount;
	} else if (packet->Channel == 2) {
		Check(!packet->bAllowDelayedDelivery, "a late datagram is of no use");
		auto const bytes = static_cast<std::uint8_t const *>(packet->Data);
		Mock.Bridged.emplace_back(bytes, bytes + packet->DataLengthBytes);
	} else {
		Check(packet->Channel == 1 && packet->DataLengthBytes == 2 && std::memcmp(packet->Data, "\xab\x00", 2) == 0, "outgoing payload");
		++Mock.Sends;
	}
	return(Mock.Refusals ? Result::EOS_LimitExceeded : Result::EOS_Success);
}


Result EOS_CALL EOS_P2P_ReceivePacket(EOS_HP2P, EOS_P2P_ReceivePacketOptions const *, EOS_ProductUserId * peer, EOS_P2P_SocketId * socket,
	uint8_t * channel, void * bytes, uint32_t * size)
{
	if (!Mock.RoomArriving.empty()) {
		RoomPacketType const packet = Mock.RoomArriving.front();
		Mock.RoomArriving.erase(Mock.RoomArriving.begin());
		*peer = packet.Peer;
		*socket = Mock.Socket;
		*channel = packet.Channel;
		*size = static_cast<uint32_t>(packet.Bytes.size());
		std::memcpy(bytes, packet.Bytes.data(), packet.Bytes.size());
		return(Result::EOS_Success);
	}
	if (!Mock.Arriving.empty()) {
		*peer = REMOTE;
		*socket = Mock.Socket;
		*channel = 2;
		*size = static_cast<uint32_t>(Mock.Arriving.size());
		std::memcpy(bytes, Mock.Arriving.data(), Mock.Arriving.size());
		Mock.Arriving.clear();
		return(Result::EOS_Success);
	}
	if (Mock.Received) return(Result::EOS_NotFound);
	*peer = REMOTE;
	*socket = Mock.Socket;
	*channel = 1;
	*size = 2;
	std::memcpy(bytes, "\xcd\x00", 2);
	switch (Mock.Dropped++) {
		case 0: *channel = 0; break;
		case 1: *peer = LOCAL; break;
		case 2: socket->SocketName[0] = '0'; break;
		case 3: *size = 1101; break;
		default: Mock.Received = true; break;
	}
	return(Result::EOS_Success);
}


namespace {

using Bytes = std::vector<std::uint8_t>;

Bytes Datagram(std::uint32_t from, std::uint32_t to, std::string_view text = {})
{
	Bytes bytes(8 + text.size());
	std::memcpy(bytes.data(), &from, 4);
	std::memcpy(bytes.data() + 4, &to, 4);
	std::copy(text.begin(), text.end(), bytes.begin() + 8);
	return(bytes);
}


// The game's side of the bridge.
class GameClass
{
	public:
		GameClass(void) : Socket(socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP))
		{
			DWORD const wait = 500;
			setsockopt(Socket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<char const *>(&wait), sizeof(wait));
		}
		~GameClass(void) {closesocket(Socket);}
		void Send(int port, Bytes const & bytes)
		{
			sockaddr_in to{};
			to.sin_family = AF_INET;
			to.sin_port = htons(static_cast<u_short>(port));
			to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
			sendto(Socket, reinterpret_cast<char const *>(bytes.data()), static_cast<int>(bytes.size()), 0, reinterpret_cast<sockaddr const *>(&to), sizeof(to));
			Sleep(20);
		}
		Bytes Receive(void)
		{
			Bytes bytes(2000);
			int const size = recv(Socket, reinterpret_cast<char *>(bytes.data()), static_cast<int>(bytes.size()), 0);
			bytes.resize(size > 0 ? size : 0);
			return(bytes);
		}

	private:
		SOCKET Socket;
};


int Bridge(RelayClass & link)
{
	Pair(link);
	Connect(Network::EOS_NCT_RelayedConnection);
	link.Feed("BRIDGE\n");
	Check(Mock.Output.size() == 3 && Mock.Output.back().starts_with("BRIDGE "), "bridge opens");
	return(Mock.Output.size() == 3 ? std::atoi(Mock.Output.back().c_str() + 7) : 0);
}


void Close(EOS_EConnectionClosedReason reason, EOS_ProductUserId peer = REMOTE)
{
	EOS_P2P_OnRemoteConnectionClosedInfo info{Mock.Session, LOCAL, peer, &Mock.Socket, reason};
	Mock.Closed(&info);
}


void Test_Bridge(void)
{
	WSADATA data;
	Check(WSAStartup(MAKEWORD(2, 2), &data) == 0, "network");
	{
		Mock = {};
		RelayClass link(nullptr, nullptr, Write);
		Mock.Received = true;
		int const port = Bridge(link);
		GameClass lobby;
		GameClass match;
		Mock.Arriving = Datagram(2, 1, "early");
		link.Tick(1200);
		lobby.Send(port, Datagram(1, 0));
		link.Tick(1210);
		Check(Mock.Bridged.empty(), "a registration stays here");
		lobby.Send(port, Datagram(1, 2, "hello"));
		lobby.Send(port, Bytes(5));
		lobby.Send(port, Datagram(0, 2, "nobody"));
		lobby.Send(port, Bytes(1101, 1));
		link.Tick(1220);
		Check(Mock.Bridged == std::vector<Bytes>{Datagram(1, 2, "hello")}, "only whole datagrams go out");
		Mock.Arriving = Datagram(2, 1, "back");
		link.Tick(1230);
		Check(lobby.Receive() == Datagram(2, 1, "back"), "an answer comes to who registered");
		match.Send(port, Datagram(3, 0));
		link.Tick(1240);
		Mock.Arriving = Datagram(4, 3, "match");
		link.Tick(1250);
		Check(match.Receive() == Datagram(4, 3, "match"), "a second ID has its own port");
		for (std::uint32_t id = 10; id < 20; ++id) match.Send(port, Datagram(id, 0));
		link.Tick(1260);
		Mock.Arriving = Datagram(2, 1, "still");
		link.Tick(1270);
		Check(lobby.Receive() == Datagram(2, 1, "still"), "a flood of IDs displaces nobody");

		// The connection goes and comes back twice, once by itself and once after Epic has closed it.
		for (int round = 0; round < 2; ++round) {
			Mock.Accepts = 0;
			Mock.Bridged.clear();
			EOS_P2P_OnPeerConnectionInterruptedInfo info{Mock.Session, LOCAL, REMOTE, &Mock.Socket};
			Mock.Interrupt(&info);
			if (round) Close(EOS_EConnectionClosedReason::EOS_CCR_ConnectionClosed);
			Mock.Refusals = 1;
			link.Feed("SEND ab00\n");
			lobby.Send(port, Datagram(1, 2, "lost"));
			link.Tick(2000 + round * 10000);
			Check(link.Running() && Mock.Accepts == 1 && Mock.Bridged.empty(), "an interruption is waited out");
			Mock.Refusals = 0;
			Connect(Network::EOS_NCT_RelayedConnection);
			lobby.Send(port, Datagram(1, 2, "again"));
			link.Tick(3000 + round * 10000);
			Check(link.Running() && Mock.Bridged == std::vector<Bytes>{Datagram(1, 2, "again")} && Mock.Output.size() == 3, "the bridge goes on");
		}
		Check(Mock.Logins == 1, "one sign-in");
		EOS_Connect_AuthExpirationCallbackInfo info{Mock.Session, LOCAL};
		Mock.Expiring(&info);
		Check(link.Running() && Mock.Logins == 2 && Mock.Output.size() == 3, "the sign-in is renewed quietly");

		STARTUPINFOA startup{};
		startup.cb = sizeof(startup);
		PROCESS_INFORMATION process{};
		char command[] = "cmd.exe /c exit";
		Check(CreateProcessA(nullptr, command, nullptr, nullptr, FALSE, CREATE_SUSPENDED | CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process), "match process");
		Check(!link.Handed_Over(), "the pipes still count");
		link.Feed("MATCH " + std::to_string(process.dwProcessId) + "\n");
		link.Tick(14000);
		Check(link.Handed_Over() && link.Running() && Mock.Output.size() == 4 && Mock.Output.back() == "MATCH", "the match has the bridge");
		Mock.Received = false;
		link.Tick(14010);
		Check(Mock.Received && Mock.Output.size() == 4, "nothing is written once the pipes are left");
		ResumeThread(process.hThread);
		WaitForSingleObject(process.hProcess, 5000);
		Mock.Bridged.clear();
		match.Send(port, Datagram(3, 4, "goodbye"));
		link.Tick(14020);
		Check(link.Running() && Mock.Bridged == std::vector<Bytes>{Datagram(3, 4, "goodbye")}, "the match's last words go out");
		link.Tick(15020);
		Check(!link.Running() && !link.Failed(), "the helper closes with the match");
		CloseHandle(process.hThread);
		CloseHandle(process.hProcess);
	}
	{
		Mock = {};
		RelayClass link(nullptr, nullptr, Write);
		Bridge(link);
		Close(EOS_EConnectionClosedReason::EOS_CCR_ClosedByPeer);
		Check(link.Failed() && Mock.Output.back() == "ERROR LOST", "the other player closed it");
	}
	{
		Mock = {};
		RelayClass link(nullptr, nullptr, Write);
		Bridge(link);
		Close(EOS_EConnectionClosedReason::EOS_CCR_ConnectionClosed);
		link.Tick(1300);
		link.Tick(1110 + 60000);
		Check(link.Failed() && Mock.Output.back() == "ERROR LOST", "a connection that stays away ends it");
	}
	{
		Mock = {};
		RelayClass link(nullptr, nullptr, Write);
		Bridge(link);
		Connect(Network::EOS_NCT_DirectConnection);
		Check(link.Failed() && Mock.Output.back() == "ERROR POLICY", "never a direct route");
	}
	for (std::string_view line : {"BRIDGE\n", "MATCH\n", "MATCH 0\n", "MATCH 12x\n", "MATCH -1\n"}) {
		Mock = {};
		RelayClass link(nullptr, nullptr, Write);
		Bridge(link);
		link.Feed(line);
		Check(link.Failed() && Mock.Output.back() == "ERROR PROTOCOL", "malformed bridge commands");
	}
	for (std::string_view line : {"BRIDGE\n", "MATCH 1\n"}) {
		Mock = {};
		RelayClass link(nullptr, nullptr, Write);
		Pair(link);
		link.Feed(line);
		Check(link.Failed() && Mock.Output.back() == "ERROR PROTOCOL", "no bridge before the relay");
	}
	WSACleanup();
}

}


namespace {

// IDs in a room: this player's lobby and match, then the others'.
constexpr std::uint32_t OWN_LOBBY = 0x10;
constexpr std::uint32_t OWN_MATCH = 0x11;
constexpr std::uint32_t REMOTE_LOBBY = 0x20;
constexpr std::uint32_t REMOTE_MATCH = 0x21;
constexpr std::uint32_t THIRD_LOBBY = 0x30;
constexpr std::uint32_t THIRD_MATCH = 0x31;
constexpr std::uint32_t EVERYONE = 0xffffffff;


int Room(RelayClass & link, char const * host)
{
	Mock.Room = true;
	Mock.Received = true;
	link.Start(100);
	link.Feed(std::string("ROOM ") + host + " " + NAME + "\n");
	Check(Mock.Output.size() == 2 && Mock.Output.back().starts_with("BRIDGE "), "a room opens at once");
	link.Feed(std::string("PEER ") + REMOTE_ID + " 00000020 00000021\nPEER " + THIRD_ID + " 00000030 00000031\n");
	link.Tick(110);
	link.Tick(500);
	Check(link.Running() && Mock.Accepts == 2 && Mock.RoomOpened == std::vector<EOS_ProductUserId>{REMOTE, THIRD}, "both others are called");
	Connect(Network::EOS_NCT_RelayedConnection);
	Check(Mock.Output.back() == std::string("UP ") + REMOTE_ID, "one player is there");
	return(Mock.Output.size() > 1 ? std::atoi(Mock.Output[1].c_str() + 7) : 0);
}


void Test_Room(void)
{
	auto const relayed = Network::EOS_NCT_RelayedConnection;
	WSADATA data;
	Check(WSAStartup(MAKEWORD(2, 2), &data) == 0, "network");
	{
		// A guest: the remote player is the host.
		Mock = {};
		RelayClass link(nullptr, nullptr, Write);
		int const port = Room(link, REMOTE_ID);
		GameClass game;
		game.Send(port, Datagram(OWN_LOBBY, EVERYONE, "line"));
		link.Tick(600);
		Check(Mock.RoomSent == std::vector<RoomPacketType>{{REMOTE, 2, Datagram(OWN_LOBBY, REMOTE_LOBBY, "line")},
			{REMOTE, 3, Datagram(OWN_LOBBY, THIRD_LOBBY, "line")}}, "the host takes what the third cannot be sent");
		Mock.RoomArriving = {{THIRD, 2, Datagram(THIRD_LOBBY, OWN_LOBBY, "early")}, {REMOTE, 2, Datagram(THIRD_LOBBY, OWN_LOBBY, "false")},
			{REMOTE, 3, Datagram(0x99, OWN_LOBBY, "unknown")}, {REMOTE, 2, Datagram(REMOTE_LOBBY, OWN_LOBBY, "host")},
			{REMOTE, 3, Datagram(THIRD_LOBBY, OWN_LOBBY, "detour")}, {REMOTE, 1, Bytes{1, 2}}};
		link.Tick(610);
		Check(game.Receive() == Datagram(REMOTE_LOBBY, OWN_LOBBY, "host") && game.Receive() == Datagram(THIRD_LOBBY, OWN_LOBBY, "detour"),
			"each speaks for himself and the host passes on");
		Check(link.Running() && Mock.Output.size() == 3, "a room has no pipe data");

		Mock.RoomSent.clear();
		Connect(relayed, THIRD);
		Connect(relayed, THIRD);
		Check(Mock.Output.size() == 4 && Mock.Output.back() == std::string("UP ") + THIRD_ID, "the other is there once");
		game.Send(port, Datagram(OWN_MATCH, THIRD_MATCH, "order"));
		game.Send(port, Datagram(OWN_MATCH, 0x99, "nobody"));
		link.Tick(700);
		Check(Mock.RoomSent == std::vector<RoomPacketType>{{THIRD, 2, Datagram(OWN_MATCH, THIRD_MATCH, "order")}}, "a match datagram goes to its player");
		Mock.RoomArriving = {{THIRD, 2, Datagram(REMOTE_LOBBY, OWN_LOBBY, "false")}, {THIRD, 3, Datagram(REMOTE_LOBBY, OWN_LOBBY, "passed on")}};
		link.Tick(710);
		Check(game.Receive() == Datagram(REMOTE_LOBBY, OWN_LOBBY, "passed on"), "anybody passes on");

		// Without the host the third takes his place.
		Mock.RoomSent.clear();
		EOS_P2P_OnPeerConnectionInterruptedInfo away{Mock.Session, LOCAL, REMOTE, &Mock.Socket};
		Mock.Interrupt(&away);
		game.Send(port, Datagram(OWN_MATCH, REMOTE_MATCH, "order"));
		link.Tick(720);
		Check(Mock.RoomSent == std::vector<RoomPacketType>{{THIRD, 3, Datagram(OWN_MATCH, REMOTE_MATCH, "order")}}, "another player in the host's place");
		Connect(relayed);
		Mock.Output.resize(4);

		// One player's connection goes away, and the other's is not touched.
		Mock.RoomSent.clear();
		Mock.Accepts = 0;
		EOS_P2P_OnPeerConnectionInterruptedInfo info{Mock.Session, LOCAL, THIRD, &Mock.Socket};
		Mock.Interrupt(&info);
		Close(EOS_EConnectionClosedReason::EOS_CCR_ConnectionClosed, THIRD);
		Check(Mock.Output.size() == 5 && Mock.Output.back() == std::string("DOWN ") + THIRD_ID, "the loss is told once");
		game.Send(port, Datagram(OWN_MATCH, EVERYONE, "x"));
		link.Tick(800);
		Check(Mock.Accepts == 1 && Mock.RoomSent.size() == 2 && Mock.RoomSent[1].Peer == REMOTE && Mock.RoomSent[1].Channel == 3, "called again, and by the host meanwhile");
		Mock.RoomOpened.clear();
		for (std::uint64_t now = 800; now < 130'000; now += 200) link.Tick(now);
		Check(link.Running() && Mock.RoomOpened.size() > 60 && Mock.RoomOpened.size() < 70, "a room waits for a player, and less eagerly later");
		Close(EOS_EConnectionClosedReason::EOS_CCR_ClosedByPeer, THIRD);
		Check(link.Running(), "one player's end is not the room's");

		link.Feed(std::string("DROP ") + THIRD_ID + "\n");
		Mock.RoomSent.clear();
		game.Send(port, Datagram(OWN_LOBBY, EVERYONE, "two"));
		link.Tick(131'000);
		Check(link.Running() && Mock.RoomClosed == std::vector<EOS_ProductUserId>{THIRD} && Mock.RoomSent.size() == 1, "a player who left");
		Connect(relayed, THIRD);
		Check(link.Running() && Mock.Output.size() == 5, "nothing more is heard of him");
		link.Feed(std::string("PEER ") + THIRD_ID + " 00000032 00000033\n");
		Connect(relayed, THIRD);
		Check(Mock.Output.size() == 6, "he may come back");

		link.Feed("MATCH " + std::to_string(GetCurrentProcessId()) + "\n");
		Close(EOS_EConnectionClosedReason::EOS_CCR_ClosedByPeer, THIRD);
		Mock.RoomSent.clear();
		game.Send(port, Datagram(OWN_MATCH, 0x33, "gone"));
		game.Send(port, Datagram(OWN_MATCH, REMOTE_MATCH, "stays"));
		link.Tick(132'000);
		Check(link.Running() && Mock.Output.back() == "MATCH" && Mock.RoomSent == std::vector<RoomPacketType>{{REMOTE, 2, Datagram(OWN_MATCH, REMOTE_MATCH, "stays")}},
			"a player who left the match");
	}
	{
		// The host passes on what two others cannot send each other, and no more than that.
		Mock = {};
		RelayClass link(nullptr, nullptr, Write);
		int const port = Room(link, LOCAL_ID);
		GameClass game;
		game.Send(port, Datagram(OWN_LOBBY, EVERYONE, "line"));
		link.Tick(600);
		Check(Mock.RoomSent == std::vector<RoomPacketType>{{REMOTE, 2, Datagram(OWN_LOBBY, REMOTE_LOBBY, "line")},
			{REMOTE, 3, Datagram(OWN_LOBBY, THIRD_LOBBY, "line")}}, "a guest passes on for the host");
		Mock.RoomSent.clear();
		Mock.RoomArriving = {{REMOTE, 3, Datagram(REMOTE_MATCH, THIRD_MATCH, "early")}};
		link.Tick(610);
		Check(Mock.RoomSent.empty(), "nobody there to pass it on to");
		Connect(relayed, THIRD);
		Mock.RoomArriving = {{REMOTE, 3, Datagram(REMOTE_MATCH, THIRD_MATCH, "order")}, {REMOTE, 3, Datagram(THIRD_MATCH, REMOTE_MATCH, "forged")},
			{REMOTE, 3, Datagram(REMOTE_MATCH, OWN_MATCH, "direct")}, {REMOTE, 3, Datagram(REMOTE_MATCH, REMOTE_MATCH, "back")}, {REMOTE, 3, Bytes{1}},
			{REMOTE, 2, Datagram(REMOTE_MATCH, THIRD_MATCH, "not a detour")}};
		link.Tick(620);
		Check(Mock.RoomSent == std::vector<RoomPacketType>{{THIRD, 3, Datagram(REMOTE_MATCH, THIRD_MATCH, "order")}}, "the host passes on");
		Connect(Network::EOS_NCT_DirectConnection, THIRD);
		Check(link.Failed() && Mock.Output.back() == "ERROR POLICY", "never a direct route in a room");
	}
	{
		Mock = {};
		RelayClass link(nullptr, nullptr, Write);
		Room(link, LOCAL_ID);
		for (int number = 0; number < 14; ++number) {
			char line[80];
			std::snprintf(line, sizeof(line), "PEER f%031x %08x %08x\n", number, 0x100 + 2 * number, 0x101 + 2 * number);
			Check(link.Running(), "fifteen others");
			link.Feed(line);
		}
		Check(link.Failed(), "no more than sixteen players");
	}
	std::string const other = "PEER f0000000000000000000000000000001 ";
	for (std::string const & line : {std::string("PEER ") + REMOTE_ID + " 00000040 00000041", std::string("PEER ") + LOCAL_ID + " 00000040 00000041",
		other + "00000030 00000041", other + "00000040 00000040", other + "00000000 00000041", other + "00000040 ffffffff", other + "0000004x 00000041",
		other + "00000040", std::string("DROP ") + LOCAL_ID, std::string("DROP x"), std::string("SEND ab00"), std::string("BRIDGE"),
		std::string("PAIR ") + REMOTE_ID + " " + NAME, std::string("LEAVE")}) {
		Mock = {};
		RelayClass link(nullptr, nullptr, Write);
		Room(link, LOCAL_ID);
		link.Feed(line + "\n");
		Check(link.Failed() && Mock.Output.back() == "ERROR PROTOCOL", line.c_str());
	}
	WSACleanup();
}


// Stands in for the games at Epic, which have a test of their own.
class LobbyDoubleClass final : public LobbyInterface
{
	public:
		bool Begin(EOS_ProductUserId local, EOS_EpicAccountId epic, std::uint64_t) override {return(Works && local == LOCAL && epic == EPIC);}
		void Tick(std::uint64_t) override {++Ticks;}
		bool Command(std::string_view line) override
		{
			Lines.emplace_back(line);
			return(line == "SEARCH");
		}
		void Leave(void) override {++Leaves;}
		void End(std::uint64_t at) override {EndAt = at;}

		bool Works = true;
		int Ticks = 0;
		int Leaves = 0;
		std::uint64_t EndAt = 0;
		std::vector<std::string> Lines;
};


void Test_Lobby(void)
{
	using Lines = std::vector<std::string>;
	auto const PORTAL = EOS_ELoginCredentialType::EOS_LCT_AccountPortal;
	std::string const ready = std::string("READY ") + LOCAL_ID;
	WSADATA data;
	Check(WSAStartup(MAKEWORD(2, 2), &data) == 0, "network");
	{
		Mock = {};
		Mock.Remembered = Result::EOS_NotFound;
		LobbyDoubleClass lobby;
		RelayClass link(nullptr, nullptr, Write, &lobby, AUTH);
		link.Start(100);
		Check(link.Failed() && Mock.Output == Lines{"ERROR SIGNIN EOS_Test"} && Mock.Accounts.size() == 1 && !Mock.Logins, "a silent sign-in never asks");
	}
	{
		Mock = {};
		LobbyDoubleClass lobby;
		RelayClass link(nullptr, nullptr, Write, &lobby, AUTH, AskType::ALWAYS);
		link.Start(100);
		Check(Mock.Output == Lines{"SIGNIN", ready} && Mock.Accounts == std::vector{PORTAL}, "the browser when asked");
	}
	{
		Mock = {};
		Mock.Waiting = true;
		LobbyDoubleClass lobby;
		RelayClass link(nullptr, nullptr, Write, &lobby, AUTH, AskType::ALWAYS);
		link.Start(100);
		link.Tick(300'000);
		Check(link.Running() && !lobby.Ticks, "the player has time in the browser");
		link.Tick(300'100);
		Check(link.Failed() && Mock.Output == Lines{"SIGNIN", "ERROR LOGIN"}, "but not forever");
	}
	for (Result const result : {Result::EOS_Success, Result::EOS_InvalidUser}) {
		Mock = {};
		Mock.KnownAccount = false;
		Mock.Link = result;
		LobbyDoubleClass lobby;
		RelayClass link(nullptr, nullptr, Write, &lobby, AUTH, AskType::ALWAYS);
		link.Start(100);
		Check(Mock.Output == Lines{"SIGNIN", result == Result::EOS_Success ? ready : "ERROR LINK EOS_Test"} && Mock.Links == 1 && Mock.Logins == 1,
			"a new account joins this device's player");
	}
	{
		Mock = {};
		LobbyDoubleClass lobby;
		lobby.Works = false;
		RelayClass link(nullptr, nullptr, Write, &lobby, AUTH);
		link.Start(100);
		Check(link.Failed() && Mock.Output == Lines{ready, "ERROR SDK"}, "no games without Epic's notices");
	}
	{
		Mock = {};
		Mock.Waiting = true;
		LobbyDoubleClass lobby;
		RelayClass link(nullptr, nullptr, Write, &lobby, AUTH);
		link.Start(100);
		link.Feed("LEAVE\n");
		Check(link.Failed() && Mock.Output == Lines{"ERROR PROTOCOL"} && !lobby.Leaves, "nothing before the sign-in");
	}
	for (std::string const & line : {PAIR, std::string("BRIDGE\n"), std::string("SEND ab00\n")}) {
		Mock = {};
		LobbyDoubleClass lobby;
		RelayClass link(nullptr, nullptr, Write, &lobby, AUTH);
		link.Start(100);
		link.Feed("SEARCH\n");
		Check(link.Running() && lobby.Lines == Lines{"SEARCH"} && Mock.Output == Lines{ready}, "lines about games are passed on");
		link.Feed(line);
		Check(link.Failed() && Mock.Output.back() == "ERROR PROTOCOL", "no pair with a lobby");
	}
	{
		Mock = {};
		LobbyDoubleClass lobby;
		RelayClass link(nullptr, nullptr, Write, &lobby, AUTH);
		int const port = Room(link, LOCAL_ID);
		link.Feed("LEAVE\n");
		Check(link.Running() && Mock.Output.back() == "LEFT" && Mock.Output.size() == 4 && lobby.Leaves == 1, "the room is left");
		Check(Mock.RoomClosed == std::vector<EOS_ProductUserId>{REMOTE, THIRD} && Mock.Removed == 4, "nothing of it stays at Epic");
		SOCKET const other = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
		sockaddr_in address{};
		address.sin_family = AF_INET;
		address.sin_port = htons(static_cast<u_short>(port));
		address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		Check(bind(other, reinterpret_cast<sockaddr const *>(&address), sizeof(address)) == 0, "its port is free");
		closesocket(other);
		Connect(Network::EOS_NCT_RelayedConnection);
		link.Tick(600);
		link.Feed("LEAVE\n");
		Check(link.Running() && Mock.Output.size() == 5 && Mock.Output.back() == "LEFT", "leaving with nothing open");

		Mock.RoomOpened.clear();
		link.Feed(std::string("ROOM ") + REMOTE_ID + " " + NAME + "\nPEER " + REMOTE_ID + " 00000020 00000021\n");
		link.Tick(700);
		Connect(Network::EOS_NCT_RelayedConnection);
		Check(Mock.Output.size() == 7 && Mock.Output[5].starts_with("BRIDGE ") && Mock.Output.back() == std::string("UP ") + REMOTE_ID
			&& Mock.RoomOpened == std::vector<EOS_ProductUserId>{REMOTE}, "another room");
		GameClass game;
		game.Send(std::atoi(Mock.Output[5].c_str() + 7), Datagram(OWN_LOBBY, REMOTE_LOBBY, "line"));
		link.Tick(710);
		Check(Mock.RoomSent == std::vector<RoomPacketType>{{REMOTE, 2, Datagram(OWN_LOBBY, REMOTE_LOBBY, "line")}}, "its bridge works");

		link.Feed("MATCH " + std::to_string(GetCurrentProcessId()) + "\n");
		Check(Mock.Output.back() == "MATCH" && lobby.EndAt == 30'710, "the game at Epic outlasts the start of the match");
		int const lines = static_cast<int>(Mock.Output.size());
		EOS_Connect_AuthExpirationCallbackInfo info{Mock.Session, LOCAL};
		Mock.Expiring(&info);
		Mock.Token = Result::EOS_NotFound;
		link.Tick(1000);
		Check(link.Running() && Mock.AccountLogins == 1 && !Mock.Logins, "no token for the renewal");
		Mock.Token = Result::EOS_Success;
		Mock.KnownAccount = false;
		link.Tick(30'999);
		Check(Mock.AccountLogins == 1, "not again at once");
		link.Tick(31'000);
		Check(link.Running() && Mock.AccountLogins == 2, "the renewal is refused");
		Mock.KnownAccount = true;
		link.Tick(61'000);
		link.Tick(200'000);
		Check(link.Running() && Mock.AccountLogins == 3 && Mock.Accounts.size() == 1 && static_cast<int>(Mock.Output.size()) == lines, "renewed once and quietly");
		Mock.LoggedOut = true;
		link.Tick(200'001);
		Check(link.Failed(), "the end of the sign-in ends the match");
	}
	WSACleanup();
}

}


int main(void)
{
	Test_Bridge();
	Test_Room();
	Test_Lobby();
	Mock = {};
	{
		Mock.IgnorePolicy = true;
		RelayClass link(nullptr, nullptr, Write);
		link.Start(0);
		Check(link.Failed() && Mock.Output == std::vector<std::string>{"ERROR POLICY"}, "policy readback before login");
	}
	{
		Mock = {};
		Mock.Waiting = true;
		RelayClass link(nullptr, nullptr, Write);
		link.Start(100);
		link.Tick(60100);
		Check(link.Failed() && Mock.Output == std::vector<std::string>{"ERROR LOGIN"}, "device login timeout");
	}
	{
		Mock = {};
		Mock.NewLogin = true;
		RelayClass link(nullptr, nullptr, Write);
		Pair(link);
		EOS_P2P_OnIncomingConnectionRequestInfo request{Mock.Session, LOCAL, LOCAL, &Mock.Socket};
		Mock.Request(&request);
		request.RemoteUserId = REMOTE;
		EOS_P2P_SocketId other{};
		request.SocketId = &other;
		Mock.Request(&request);
		Check(Mock.Accepts == 1, "unexpected requests ignored");
		Check(!Mock.Received, "no payload in either direction before relay");
		Connect(Network::EOS_NCT_RelayedConnection);
		Connect(Network::EOS_NCT_RelayedConnection);
		Check(Mock.Output.size() == 2 && Mock.Output.back() == "RELAY", "one ready route");
		link.Feed("SEND Ab00\n");
		link.Tick(1120);
		Check(Mock.Sends == 1 && Mock.Output.size() == 3 && Mock.Output.back() == "DATA cd00", "only valid payloads both ways");
		Connect(Network::EOS_NCT_DirectConnection);
		link.Feed("SEND ab00\n");
		Check(link.Failed() && Mock.Output.back() == "ERROR POLICY" && Mock.Sends == 1, "no transition to direct");
	}
	{
		Mock = {};
		RelayClass link(nullptr, nullptr, Write);
		Pair(link);
		Connect(Network::EOS_NCT_DirectConnection);
		Check(link.Failed() && Mock.Output.back() == "ERROR POLICY" && !Mock.Received, "no initial direct route");
	}
	{
		Mock = {};
		RelayClass link(nullptr, nullptr, Write);
		Pair(link);
		Connect(Network::EOS_NCT_RelayedConnection);
		Mock.Policy = Control::EOS_RC_AllowRelays;
		link.Feed("SEND ab00\n");
		Check(link.Failed() && !Mock.Sends && Mock.Output.back() == "ERROR POLICY", "send guard");
	}
	{
		Mock = {};
		RelayClass link(nullptr, nullptr, Write);
		Pair(link);
		EOS_P2P_OnPeerConnectionInterruptedInfo info{Mock.Session, LOCAL, REMOTE, &Mock.Socket};
		Mock.Interrupt(&info);
		Connect(Network::EOS_NCT_RelayedConnection);
		Check(link.Failed() && Mock.Output.back() == "ERROR LOST", "interruption terminal");
	}
	{
		Mock = {};
		RelayClass link(nullptr, nullptr, Write);
		Pair(link);
		Connect(Network::EOS_NCT_RelayedConnection);
		EOS_P2P_OnRemoteConnectionClosedInfo info{Mock.Session, LOCAL, REMOTE, &Mock.Socket, {}};
		Mock.Closed(&info);
		link.Feed("SEND ab00\n");
		Check(link.Failed() && !Mock.Sends && Mock.Output.back() == "ERROR LOST", "closed connection terminal");
	}
	{
		Mock = {};
		RelayClass link(nullptr, nullptr, Write);
		Pair(link);
		Connect(Network::EOS_NCT_RelayedConnection);
		Mock.LoggedOut = true;
		link.Tick(1200);
		Check(link.Failed() && !Mock.Received && Mock.Output.back() == "ERROR LOGIN", "no data after logout");
	}
	for (auto const & input : {std::string("SEND ab00\n"), PAIR, std::string(2206, 'x')}) {
		Mock = {};
		RelayClass link(nullptr, nullptr, Write);
		Pair(link);
		link.Feed(input);
		Check(link.Failed() && !Mock.Sends && Mock.Output.back() == "ERROR PROTOCOL", "invalid commands");
	}
	{
		Mock = {};
		RelayClass link(nullptr, nullptr, Write);
		Pair(link);
		link.Tick(60101);
		Check(link.Failed() && Mock.Output.back() == "ERROR LOST", "connection timeout");
	}
	for (std::string_view line : {"SEND \n", "SEND 1\n", "SEND xx\n", "SEND 00\r\n"}) {
		Mock = {};
		RelayClass link(nullptr, nullptr, Write);
		Pair(link);
		Connect(Network::EOS_NCT_RelayedConnection);
		link.Feed(line);
		Check(link.Failed() && !Mock.Sends && Mock.Output.back() == "ERROR PROTOCOL", "malformed payload");
	}
	{
		Mock = {};
		RelayClass link(nullptr, nullptr, Write);
		Pair(link);
		Connect(Network::EOS_NCT_RelayedConnection);
		link.Feed("STOP\nSEND ab00\n");
		Check(!link.Running() && !link.Failed() && !Mock.Sends, "clean stop");
	}
	return(Failures == 0 ? 0 : 1);
}
