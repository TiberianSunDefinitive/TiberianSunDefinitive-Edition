// Stands in for Epic's library, so the real relay helper carries matches between games on one PC. Epic's side is
// tools/netsoak/epichub.py on 127.0.0.1. Never ships with the game: the helper takes it from its own folder.
//
// OPENTS_SIM_EPIC=<port of the hub>;<32 hex digits, this player>[;<seconds until the sign-in expires>[;<display name>
//                 [;<friends' IDs, comma separated>[;ask]]]]
// "ask" leaves no remembered sign-in, so the account portal has to be used once.

#include <eos_auth.h>
#include <eos_friends.h>
#include <eos_lobby.h>
#include <eos_p2p.h>
#include <eos_presence.h>
#include <eos_sdk.h>
#include <eos_userinfo.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <mswsock.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#pragma comment(lib, "ws2_32.lib")

namespace {

using Result = EOS_EResult;

constexpr ULONGLONG KEEPALIVE = 500;
constexpr ULONGLONG INTERRUPTED_AFTER = 3000;
constexpr ULONGLONG CLOSED_AFTER = 12000;
constexpr ULONGLONG SIGN_IN_TIME = 300;
constexpr ULONGLONG PORTAL_TIME = 1000;
constexpr ULONGLONG FRIENDS_TIME = 300;
constexpr ULONGLONG GRACE = 3000;			// Between the warning and the end of a sign-in; ten minutes at Epic.
constexpr std::size_t HEAD = 98;			// Kind, sender, receiver, socket name and channel.

struct TaskType
{
	ULONGLONG At;
	std::function<void()> Run;
};

struct PacketType
{
	EOS_ProductUserId From;
	std::uint8_t Channel;
	std::vector<std::uint8_t> Bytes;
};

// What the hub and this library say to each other: text, lists and objects, numbers being text.
struct JsonType
{
	std::string Text;
	std::vector<JsonType> List;
	std::map<std::string, JsonType> Map;

	JsonType(void) = default;
	JsonType(std::string text) : Text(std::move(text)) {}
	JsonType(char const * text) : Text(text) {}

	JsonType const & At(std::string const & key) const
	{
		static JsonType const none;
		auto const found = Map.find(key);
		return(found != Map.end() ? found->second : none);
	}
	int Number(void) const {return(std::atoi(Text.c_str()));}
};

// One notification; a caller registers each at most once.
template <typename Callback>
struct ListenerType
{
	void * Context = nullptr;
	Callback Call = nullptr;

	template <typename Info>
	void operator () (Info info) const
	{
		info.ClientData = Context;
		if (Call) Call(&info);
	}
};

struct NotifyType
{
	void * Context = nullptr;		// Of the four connection notifications.
	ListenerType<EOS_Connect_OnAuthExpirationCallback> Expiring;
	ListenerType<EOS_Auth_OnLoginStatusChangedCallback> Status;
	ListenerType<EOS_Lobby_OnLobbyUpdateReceivedCallback> Updated;
	ListenerType<EOS_Lobby_OnLobbyMemberUpdateReceivedCallback> Member;
	ListenerType<EOS_Lobby_OnLobbyMemberStatusReceivedCallback> Presence;
	ListenerType<EOS_Presence_OnPresenceChangedCallback> PresenceChanged;
	EOS_P2P_OnIncomingConnectionRequestCallback Request = nullptr;
	EOS_P2P_OnPeerConnectionEstablishedCallback Established = nullptr;
	EOS_P2P_OnPeerConnectionInterruptedCallback Interrupted = nullptr;
	EOS_P2P_OnRemoteConnectionClosedCallback Closed = nullptr;
};

struct PeerType
{
	bool Accepted = false;
	bool Heard = false;
	bool Open = false;
	bool Broken = false;
	ULONGLONG LastHeard = 0;
	ULONGLONG NextAlive = 0;
};

struct PresenceStateType
{
	EOS_Presence_EStatus Status = EOS_Presence_EStatus::EOS_PS_Offline;
	std::string RichText;
	std::map<std::string, std::string> Records;
};

struct SimulatorType
{
	SOCKET Socket = INVALID_SOCKET;
	sockaddr_in Hub{};
	std::string Own;
	ULONGLONG Life = 0;
	ULONGLONG Expires = 0;
	bool Warned = false;
	std::vector<TaskType> Tasks;
	std::set<std::string> Names;
	NotifyType Notify;
	EOS_ERelayControl Control = EOS_ERelayControl::EOS_RC_AllowRelays;

	std::map<EOS_ProductUserId, PeerType> Peers;
	EOS_P2P_SocketId Name{};		// The one socket name a helper uses.
	ULONGLONG NextHello = 0;
	std::deque<PacketType> Waiting;

	std::string Epic;			// This player's account.
	std::string DisplayName;
	std::string Country = "US";
	std::vector<std::string> Friends;
	bool Remembered = true;
	bool SignedIn = false;
	bool FriendsRead = false;
	std::set<std::string> Accounts;				// Queried by external ID.
	std::set<std::string> Players;				// Queried by product user ID.
	std::map<std::string, std::string> Users;		// Queried display names, by account.
	std::map<std::string, std::string> UserCountries;
	std::map<std::string, PresenceStateType> Presences;
	std::map<std::string, JsonType> Lobbies;		// Those this player is in.
	std::map<int, std::function<void(JsonType const &)>> Asked;
	int Requests = 0;
};

SimulatorType Sim;


// Both kinds of ID are handles to the text they stand for.
template <typename Handle>
std::string const & Text(Handle id)
{
	return(*reinterpret_cast<std::string const *>(id));
}


template <typename Handle = EOS_ProductUserId>
Handle Intern(std::string const & name)
{
	return(reinterpret_cast<Handle>(const_cast<std::string *>(&*Sim.Names.insert(name).first)));
}


bool Is_Id(std::string const & text)
{
	return(text.size() == 32 && text.find_first_not_of("0123456789abcdefABCDEF") == text.npos);
}


// A player's account is its ID with the first digit replaced, and his ID the account with a 0 there.
std::string Swapped(std::string text, char first)
{
	if (!text.empty()) text[0] = first;
	return(text);
}


Result Copy_Text(std::string const & value, char * text, int32_t * size)
{
	int32_t const needed = static_cast<int32_t>(value.size()) + 1;
	if (!text || !size) return(Result::EOS_InvalidParameters);
	if (*size < needed) return(Result::EOS_LimitExceeded);
	std::memcpy(text, value.c_str(), value.size() + 1);
	*size = needed;
	return(Result::EOS_Success);
}


void Write_Text(std::string & out, std::string const & text)
{
	out += '"';
	for (char const ch : text) {
		if (ch == '"' || ch == '\\') out += '\\';
		if (static_cast<unsigned char>(ch) >= ' ') out += ch;
	}
	out += '"';
}


void Write_Json(std::string & out, JsonType const & value)
{
	if (!value.Map.empty()) {
		char separator = '{';
		for (auto const & [key, item] : value.Map) {
			out += separator;
			Write_Text(out, key);
			out += ':';
			Write_Json(out, item);
			separator = ',';
		}
		out += '}';
	} else if (!value.List.empty()) {
		char separator = '[';
		for (JsonType const & item : value.List) {
			out += separator;
			Write_Json(out, item);
			separator = ',';
		}
		out += ']';
	} else {
		Write_Text(out, value.Text);
	}
}


// Reads what the hub writes, which is well formed; anything cut short just ends.
JsonType Read_Json(char const * & at, char const * end)
{
	JsonType value;
	auto const skip = [&](void) {while (at < end && (*at == ',' || *at == ':' || *at == ' ')) ++at;};
	skip();
	if (at >= end) return(value);
	if (*at == '{' || *at == '[') {
		bool const object = *at++ == '{';
		for (skip(); at < end && *at != '}' && *at != ']'; skip()) {
			if (object) {
				std::string const key = Read_Json(at, end).Text;
				value.Map[key] = Read_Json(at, end);
			} else {
				value.List.push_back(Read_Json(at, end));
			}
		}
		if (at < end) ++at;
	} else if (*at == '"') {
		for (++at; at < end && *at != '"'; ++at) {
			if (*at == '\\' && at + 1 < end) ++at;
			value.Text += *at;
		}
		if (at < end) ++at;
	} else {
		while (at < end && *at != ',' && *at != '}' && *at != ']') value.Text += *at++;
	}
	return(value);
}


void Later(ULONGLONG wait, std::function<void()> run)
{
	Sim.Tasks.push_back({GetTickCount64() + wait, std::move(run)});
}


void Post(char kind, EOS_ProductUserId peer, std::uint8_t channel = 0, void const * data = nullptr, std::size_t size = 0)
{
	std::vector<char> bytes(HEAD, '\0');
	bytes[0] = kind;
	std::memcpy(&bytes[1], Sim.Own.data(), 32);
	if (peer) std::memcpy(&bytes[33], Text(peer).data(), 32);
	std::memcpy(&bytes[65], Sim.Name.SocketName, 32);
	bytes[97] = static_cast<char>(channel);
	auto const payload = static_cast<char const *>(data);
	bytes.insert(bytes.end(), payload, payload + size);
	sendto(Sim.Socket, bytes.data(), static_cast<int>(bytes.size()), 0, reinterpret_cast<sockaddr const *>(&Sim.Hub), sizeof(Sim.Hub));
}


// Sends a lobby request to the hub; the answer comes back through the tick.
void Ask(JsonType request, std::function<void(JsonType const &)> done)
{
	int const number = ++Sim.Requests;
	request.Map["id"] = std::to_string(number);
	std::string text;
	Write_Json(text, request);
	Sim.Asked[number] = std::move(done);
	Post('L', nullptr, 0, text.data(), text.size());
}


Result Outcome(JsonType const & answer)
{
	return(static_cast<Result>(answer.At("result").Number()));
}


PresenceStateType Parse_Presence(JsonType const & value)
{
	PresenceStateType state;
	state.Status = static_cast<EOS_Presence_EStatus>(value.At("status").Number());
	state.RichText = value.At("rich").Text;
	for (auto const & [k, v] : value.At("records").Map) state.Records[k] = v.Text;
	return(state);
}


// An answer to a request of ours, or news of a lobby this player is in.
void Hear(JsonType const & words)
{
	std::string const event = words.At("event").Text;
	if (event.empty()) {
		auto const asked = Sim.Asked.find(words.At("id").Number());
		if (asked == Sim.Asked.end()) return;
		auto const done = std::move(asked->second);
		Sim.Asked.erase(asked);
		done(words);
		return;
	}
	if (event == "presence") {
		std::string const epic = words.At("epic").Text;
		if (epic.empty()) return;
		Sim.Presences[epic] = Parse_Presence(words.At("presence"));
		EOS_Presence_PresenceChangedCallbackInfo info{};
		info.LocalUserId = Intern<EOS_EpicAccountId>(Sim.Epic);
		info.PresenceUserId = Intern<EOS_EpicAccountId>(epic);
		Sim.Notify.PresenceChanged(info);
		return;
	}
	std::string const lobby = words.At("lobby").At("id").Text;
	std::string const user = words.At("user").Text;
	auto const status = static_cast<EOS_ELobbyMemberStatus>(words.At("status").Number());
	auto const known = Sim.Lobbies.find(lobby);
	if (known != Sim.Lobbies.end()) {
		if (event == "status" && user == Sim.Own && status != EOS_ELobbyMemberStatus::EOS_LMS_JOINED) Sim.Lobbies.erase(known);
		else known->second = words.At("lobby");
	}
	if (event == "update") {
		Sim.Notify.Updated(EOS_Lobby_LobbyUpdateReceivedCallbackInfo{nullptr, lobby.c_str()});
	} else if (event == "member") {
		Sim.Notify.Member(EOS_Lobby_LobbyMemberUpdateReceivedCallbackInfo{nullptr, lobby.c_str(), Intern(user)});
	} else {
		Sim.Notify.Presence(EOS_Lobby_LobbyMemberStatusReceivedCallbackInfo{nullptr, lobby.c_str(), Intern(user), status});
	}
}


void Set_Signed_In(bool signed_in)
{
	if (Sim.SignedIn == signed_in) return;
	Sim.SignedIn = signed_in;
	auto const was = signed_in ? EOS_ELoginStatus::EOS_LS_NotLoggedIn : EOS_ELoginStatus::EOS_LS_LoggedIn;
	auto const now = signed_in ? EOS_ELoginStatus::EOS_LS_LoggedIn : EOS_ELoginStatus::EOS_LS_NotLoggedIn;
	Sim.Notify.Status(EOS_Auth_LoginStatusChangedCallbackInfo{nullptr, Intern<EOS_EpicAccountId>(Sim.Epic), was, now});
}


void Establish(EOS_ProductUserId id, PeerType & peer, EOS_EConnectionEstablishedType type)
{
	peer.Open = true;
	peer.Broken = false;
	EOS_P2P_OnPeerConnectionEstablishedInfo const info{Sim.Notify.Context, Intern(Sim.Own), id, &Sim.Name, type,
		EOS_ENetworkConnectionType::EOS_NCT_RelayedConnection};
	if (Sim.Notify.Established) Sim.Notify.Established(&info);
}


void Close(EOS_ProductUserId id, PeerType & peer, EOS_EConnectionClosedReason reason)
{
	peer = {};
	std::erase_if(Sim.Waiting, [id](PacketType const & packet) {return(packet.From == id);});
	EOS_P2P_OnRemoteConnectionClosedInfo const info{Sim.Notify.Context, Intern(Sim.Own), id, &Sim.Name, reason};
	if (Sim.Notify.Closed) Sim.Notify.Closed(&info);
}


void Take(char const * bytes, std::size_t size)
{
	if (size >= HEAD && bytes[0] == 'L') {
		char const * at = bytes + HEAD;
		Hear(Read_Json(at, bytes + size));
		return;
	}
	if (size < HEAD || !Sim.Name.SocketName[0] || std::memcmp(bytes + 65, Sim.Name.SocketName, 32) != 0) return;
	EOS_ProductUserId const id = Intern(std::string(bytes + 1, 32));
	PeerType & peer = Sim.Peers[id];
	peer.LastHeard = GetTickCount64();
	switch (bytes[0]) {
		case 'A':
			peer.Heard = true;
			if (!peer.Accepted) {
				EOS_P2P_OnIncomingConnectionRequestInfo const info{Sim.Notify.Context, Intern(Sim.Own), id, &Sim.Name};
				if (Sim.Notify.Request) Sim.Notify.Request(&info);
			}
			break;
		case 'C':
			if (peer.Open || peer.Broken) Close(id, peer, EOS_EConnectionClosedReason::EOS_CCR_ClosedByPeer);
			break;
		case 'D':
			if (peer.Open) Sim.Waiting.push_back({id, static_cast<std::uint8_t>(bytes[97]), {bytes + HEAD, bytes + size}});
			break;
	}
}


void Tick(void)
{
	static std::array<char, 65536> bytes;		// A list of lobbies comes in one datagram.
	for (int count = 0; count < 256; ++count) {
		int const size = recv(Sim.Socket, bytes.data(), static_cast<int>(bytes.size()), 0);
		if (size <= 0) break;
		Take(bytes.data(), static_cast<std::size_t>(size));
	}

	ULONGLONG const now = GetTickCount64();
	for (std::size_t index = 0; index < Sim.Tasks.size();) {
		if (now < Sim.Tasks[index].At) {
			++index;
			continue;
		}
		auto const run = std::move(Sim.Tasks[index].Run);
		Sim.Tasks.erase(Sim.Tasks.begin() + static_cast<std::ptrdiff_t>(index));
		run();
	}
	if (Sim.Expires && !Sim.Warned && now + GRACE >= Sim.Expires) {
		Sim.Warned = true;
		Sim.Notify.Expiring(EOS_Connect_AuthExpirationCallbackInfo{nullptr, Intern(Sim.Own)});
	}
	if (now >= Sim.NextHello) {
		Sim.NextHello = now + KEEPALIVE;
		Post('H', nullptr);
	}
	for (auto & [id, peer] : Sim.Peers) {
		if (peer.Accepted && now >= peer.NextAlive) {
			peer.NextAlive = now + KEEPALIVE;
			Post('A', id);
		}
		if (peer.Accepted && peer.Heard && !peer.Open && !peer.Broken) {
			Establish(id, peer, EOS_EConnectionEstablishedType::EOS_CET_NewConnection);
		} else if (peer.Open && now - peer.LastHeard > INTERRUPTED_AFTER) {
			peer.Open = false;
			peer.Broken = true;
			EOS_P2P_OnPeerConnectionInterruptedInfo const info{Sim.Notify.Context, Intern(Sim.Own), id, &Sim.Name};
			if (Sim.Notify.Interrupted) Sim.Notify.Interrupted(&info);
		} else if (peer.Broken && now - peer.LastHeard < 2 * KEEPALIVE) {
			Establish(id, peer, EOS_EConnectionEstablishedType::EOS_CET_Reconnection);
		} else if (peer.Broken && now - peer.LastHeard > CLOSED_AFTER) {
			Close(id, peer, EOS_EConnectionClosedReason::EOS_CCR_ConnectionClosed);
		}
	}
}


template <typename Handle>
Handle Token(void)
{
	return(reinterpret_cast<Handle>(&Sim));
}


// The objects handed to the caller, each with the storage its pointers lead into.
struct IdTokenType : EOS_Auth_IdToken
{
	std::string Token;
};

struct UserType : EOS_UserInfo
{
	std::string Name;
	std::string CountryText;
};

struct PresenceInfoType : EOS_Presence_Info
{
	std::string Rich;
	std::vector<std::pair<std::string, std::string>> Pairs;
	std::vector<EOS_Presence_DataRecord> Data;
};

struct PresenceModType
{
	PresenceStateType State;
};

struct InfoType : EOS_LobbyDetails_Info
{
	std::string Lobby;
	std::string Bucket;
};

struct AttributeType : EOS_Lobby_Attribute
{
	EOS_Lobby_AttributeData Content;
	std::string Key;
	std::string Value;
};

struct SearchType
{
	JsonType Request;
	std::vector<JsonType> Found;
};

using SearchHandle = std::shared_ptr<SearchType>;	// A search released while it runs still has to take its answer.


JsonType const & Details(EOS_HLobbyDetails handle)
{
	return(*reinterpret_cast<JsonType const *>(handle));
}


JsonType & Modification(EOS_HLobbyModification handle)
{
	return(*reinterpret_cast<JsonType *>(handle));
}


SearchHandle const & Search(EOS_HLobbySearch handle)
{
	return(*reinterpret_cast<SearchHandle const *>(handle));
}


JsonType const * Member(EOS_HLobbyDetails handle, EOS_ProductUserId id)
{
	for (JsonType const & member : Details(handle).At("members").List) {
		if (id && member.At("id").Text == Text(id)) return(&member);
	}
	return(nullptr);
}


Result Copy_Attribute(std::string const & key, std::string const & value, EOS_Lobby_Attribute ** out)
{
	auto const attribute = new AttributeType{};
	attribute->Key = key;
	attribute->Value = value;
	attribute->Content.ApiVersion = EOS_LOBBY_ATTRIBUTEDATA_API_LATEST;
	attribute->Content.Key = attribute->Key.c_str();
	attribute->Content.Value.AsUtf8 = attribute->Value.c_str();
	attribute->Content.ValueType = EOS_ELobbyAttributeType::EOS_AT_STRING;
	attribute->ApiVersion = EOS_LOBBY_ATTRIBUTE_API_LATEST;
	attribute->Data = &attribute->Content;
	attribute->Visibility = EOS_ELobbyAttributeVisibility::EOS_LAT_PUBLIC;
	*out = attribute;
	return(Result::EOS_Success);
}


Result Attribute_At(JsonType const & attributes, std::uint32_t index, EOS_Lobby_Attribute ** out)
{
	for (auto const & [key, value] : attributes.Map) {
		if (index-- == 0) return(Copy_Attribute(key, value.Text, out));
	}
	return(Result::EOS_NotFound);
}


Result Attribute_Named(JsonType const & attributes, char const * key, EOS_Lobby_Attribute ** out)
{
	auto const found = key ? attributes.Map.find(key) : attributes.Map.end();
	return(found != attributes.Map.end() ? Copy_Attribute(found->first, found->second.Text, out) : Result::EOS_NotFound);
}


Result Add_Attribute(JsonType & into, EOS_Lobby_AttributeData const * attribute)
{
	// The game's lobbies hold text only.
	if (!attribute || !attribute->Key || attribute->ValueType != EOS_ELobbyAttributeType::EOS_AT_STRING
		|| !attribute->Value.AsUtf8) return(Result::EOS_InvalidParameters);
	into.Map[attribute->Key] = attribute->Value.AsUtf8;
	return(Result::EOS_Success);
}


// A request about one lobby whose answer is only a result.
template <typename Info, typename Callback>
void Ask_Lobby(JsonType request, std::string lobby, void * context, Callback done)
{
	request.Map["lobby"] = lobby;
	bool const gone = request.At("op").Text == "leave" || request.At("op").Text == "destroy";
	Ask(std::move(request), [=](JsonType const & answer) {
		Result const result = Outcome(answer);
		if (result == Result::EOS_Success && gone) Sim.Lobbies.erase(lobby);
		Info const info{result, context, lobby.c_str()};
		done(&info);
	});
}


// Creating and joining hand back the lobby this player is now in.
template <typename Info, typename Callback>
void Ask_Entry(JsonType request, void * context, Callback done)
{
	Ask(std::move(request), [=](JsonType const & answer) {
		Result const result = Outcome(answer);
		std::string const lobby = answer.At("lobby").At("id").Text;
		if (result == Result::EOS_Success) Sim.Lobbies[lobby] = answer.At("lobby");
		Info const info{result, context, lobby.c_str()};
		done(&info);
	});
}

}


EOS_DECLARE_FUNC(Result) EOS_Initialize(EOS_InitializeOptions const *)
{
	std::array<wchar_t, 1024> wide{};
	std::array<char, 3072> text{};
	GetEnvironmentVariableW(L"OPENTS_SIM_EPIC", wide.data(), static_cast<DWORD>(wide.size()));
	WideCharToMultiByte(CP_UTF8, 0, wide.data(), -1, text.data(), static_cast<int>(text.size()), nullptr, nullptr);
	auto const split = [](std::string const & line, char separator) {
		std::vector<std::string> parts;
		std::size_t from = 0;
		for (std::size_t to = line.find(separator); to != line.npos; to = line.find(separator, from)) {
			parts.push_back(line.substr(from, to - from));
			from = to + 1;
		}
		parts.push_back(line.substr(from));
		return(parts);
	};
	std::vector<std::string> setup = split(text.data(), ';');
	if (setup.size() < 2 || setup[1].size() != 32) return(Result::EOS_NotConfigured);
	setup.resize(7);
	Sim.Own = setup[1];
	Sim.Epic = Swapped(Sim.Own, 'e');
	Sim.Life = 1000ull * std::strtoul(setup[2].c_str(), nullptr, 10);
	Sim.DisplayName = !setup[3].empty() ? setup[3] : "Player " + std::to_string(std::strtoul(Sim.Own.c_str() + 30, nullptr, 16));
	for (std::string const & id : split(setup[4], ',')) {
		if (Is_Id(id)) Sim.Friends.push_back(Swapped(id, 'e'));
	}
	Sim.Remembered = setup[5] != "ask";
	Sim.Country = setup[6] == "-" ? "" : setup[6].empty() ? "US" : setup[6];

	// Isolated test runs check that every process is on their own desktop, and one without windows is on none until then.
	IsGUIThread(TRUE);

	WSADATA data;
	if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return(Result::EOS_UnexpectedError);
	Sim.Hub.sin_family = AF_INET;
	Sim.Hub.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	Sim.Hub.sin_port = htons(static_cast<u_short>(std::atoi(setup[0].c_str())));
	Sim.Socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	u_long nonblocking = 1;
	BOOL reset = FALSE;
	DWORD unused = 0;
	int const queue = 1 << 22;
	if (Sim.Socket == INVALID_SOCKET || ioctlsocket(Sim.Socket, FIONBIO, &nonblocking) != 0
		|| WSAIoctl(Sim.Socket, SIO_UDP_CONNRESET, &reset, sizeof(reset), nullptr, 0, &unused, nullptr, nullptr) != 0) return(Result::EOS_UnexpectedError);
	setsockopt(Sim.Socket, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<char const *>(&queue), sizeof(queue));
	setsockopt(Sim.Socket, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<char const *>(&queue), sizeof(queue));
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(Result) EOS_Shutdown(void)
{
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(EOS_HPlatform) EOS_Platform_Create(EOS_Platform_Options const *)
{
	return(Token<EOS_HPlatform>());
}


EOS_DECLARE_FUNC(void) EOS_Platform_Release(EOS_HPlatform) {}


EOS_DECLARE_FUNC(void) EOS_Platform_Tick(EOS_HPlatform)
{
	Tick();
}


EOS_DECLARE_FUNC(EOS_HConnect) EOS_Platform_GetConnectInterface(EOS_HPlatform)
{
	return(Token<EOS_HConnect>());
}


EOS_DECLARE_FUNC(EOS_HP2P) EOS_Platform_GetP2PInterface(EOS_HPlatform)
{
	return(Token<EOS_HP2P>());
}


EOS_DECLARE_FUNC(EOS_HAuth) EOS_Platform_GetAuthInterface(EOS_HPlatform)
{
	return(Token<EOS_HAuth>());
}


EOS_DECLARE_FUNC(EOS_HLobby) EOS_Platform_GetLobbyInterface(EOS_HPlatform)
{
	return(Token<EOS_HLobby>());
}


EOS_DECLARE_FUNC(EOS_HFriends) EOS_Platform_GetFriendsInterface(EOS_HPlatform)
{
	return(Token<EOS_HFriends>());
}


EOS_DECLARE_FUNC(EOS_HUserInfo) EOS_Platform_GetUserInfoInterface(EOS_HPlatform)
{
	return(Token<EOS_HUserInfo>());
}


EOS_DECLARE_FUNC(EOS_HPresence) EOS_Platform_GetPresenceInterface(EOS_HPlatform)
{
	return(Token<EOS_HPresence>());
}


EOS_DECLARE_FUNC(Result) EOS_Platform_SetApplicationStatus(EOS_HPlatform, EOS_EApplicationStatus const)
{
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(Result) EOS_Platform_SetNetworkStatus(EOS_HPlatform, EOS_ENetworkStatus const)
{
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(EOS_Bool) EOS_EResult_IsOperationComplete(Result)
{
	return(EOS_TRUE);
}


EOS_DECLARE_FUNC(char const *) EOS_EResult_ToString(Result result)
{
	switch (static_cast<int>(result)) {
#define EOS_RESULT_VALUE(Name, Value) case Value: return(#Name);
#define EOS_RESULT_VALUE_LAST(Name, Value) case Value: return(#Name);
#include <eos_result.h>
#undef EOS_RESULT_VALUE_LAST
#undef EOS_RESULT_VALUE
	}
	return("EOS_UnexpectedError");
}


EOS_DECLARE_FUNC(EOS_Bool) EOS_ProductUserId_IsValid(EOS_ProductUserId id)
{
	return(id && Is_Id(Text(id)) ? EOS_TRUE : EOS_FALSE);
}


EOS_DECLARE_FUNC(EOS_EpicAccountId) EOS_EpicAccountId_FromString(char const * text)
{
	return(Intern<EOS_EpicAccountId>(text ? text : ""));
}


EOS_DECLARE_FUNC(Result) EOS_EpicAccountId_ToString(EOS_EpicAccountId id, char * text, int32_t * size)
{
	return(id ? Copy_Text(Text(id), text, size) : Result::EOS_InvalidParameters);
}


EOS_DECLARE_FUNC(EOS_Bool) EOS_EpicAccountId_IsValid(EOS_EpicAccountId id)
{
	return(id && Is_Id(Text(id)) ? EOS_TRUE : EOS_FALSE);
}


EOS_DECLARE_FUNC(EOS_ProductUserId) EOS_ProductUserId_FromString(char const * text)
{
	return(Intern(text));
}


EOS_DECLARE_FUNC(Result) EOS_ProductUserId_ToString(EOS_ProductUserId id, char * text, int32_t * size)
{
	if (!id || *size < 33) return(Result::EOS_InvalidParameters);
	std::memcpy(text, Text(id).c_str(), 33);
	*size = 33;
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(void) EOS_Auth_Login(EOS_HAuth, EOS_Auth_LoginOptions const * options, void * context, EOS_Auth_OnLoginCallback const done)
{
	bool const portal = options->Credentials->Type == EOS_ELoginCredentialType::EOS_LCT_AccountPortal;
	Later(portal ? PORTAL_TIME : SIGN_IN_TIME, [=]() {
		auto const answered = [=](Result result) {
			EOS_Auth_LoginCallbackInfo info{};
			info.ResultCode = result;
			info.ClientData = context;
			if (result == Result::EOS_Success) {
				info.LocalUserId = Intern<EOS_EpicAccountId>(Sim.Epic);
				Sim.Remembered = true;
				Set_Signed_In(true);
			}
			done(&info);
		};
		if (!portal && !Sim.Remembered) return(answered(Result::EOS_InvalidAuth));
		// The hub learns the name and country, so the other players can ask for it.
		JsonType request;
		request.Map["op"] = "account";
		request.Map["epic"] = Sim.Epic;
		request.Map["name"] = Sim.DisplayName;
		request.Map["country"] = Sim.Country;
		Ask(std::move(request), [=](JsonType const & answer) {answered(Outcome(answer));});
	});
}


EOS_DECLARE_FUNC(Result) EOS_Auth_CopyIdToken(EOS_HAuth, EOS_Auth_CopyIdTokenOptions const *, EOS_Auth_IdToken ** out)
{
	if (!Sim.SignedIn) return(Result::EOS_NotFound);
	auto const token = new IdTokenType{};
	token->Token = "simulated." + Sim.Epic;
	token->ApiVersion = EOS_AUTH_IDTOKEN_API_LATEST;
	token->AccountId = Intern<EOS_EpicAccountId>(Sim.Epic);
	token->JsonWebToken = token->Token.c_str();
	*out = token;
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(void) EOS_Auth_IdToken_Release(EOS_Auth_IdToken * token)
{
	delete static_cast<IdTokenType *>(token);
}


EOS_DECLARE_FUNC(EOS_ELoginStatus) EOS_Auth_GetLoginStatus(EOS_HAuth, EOS_EpicAccountId)
{
	return(Sim.SignedIn ? EOS_ELoginStatus::EOS_LS_LoggedIn : EOS_ELoginStatus::EOS_LS_NotLoggedIn);
}


EOS_DECLARE_FUNC(void) EOS_Auth_DeletePersistentAuth(EOS_HAuth, EOS_Auth_DeletePersistentAuthOptions const *, void * context,
	EOS_Auth_OnDeletePersistentAuthCallback const done)
{
	Later(0, [=]() {
		Sim.Remembered = false;
		EOS_Auth_DeletePersistentAuthCallbackInfo const info{Result::EOS_Success, context};
		done(&info);
	});
}


EOS_DECLARE_FUNC(void) EOS_Auth_Logout(EOS_HAuth, EOS_Auth_LogoutOptions const *, void * context, EOS_Auth_OnLogoutCallback const done)
{
	Later(0, [=]() {
		Set_Signed_In(false);
		EOS_Auth_LogoutCallbackInfo const info{Result::EOS_Success, context, Intern<EOS_EpicAccountId>(Sim.Epic)};
		done(&info);
	});
}


EOS_DECLARE_FUNC(EOS_NotificationId) EOS_Auth_AddNotifyLoginStatusChanged(EOS_HAuth, EOS_Auth_AddNotifyLoginStatusChangedOptions const *,
	void * context, EOS_Auth_OnLoginStatusChangedCallback const callback)
{
	Sim.Notify.Status = {context, callback};
	return(6);
}


EOS_DECLARE_FUNC(void) EOS_Auth_RemoveNotifyLoginStatusChanged(EOS_HAuth, EOS_NotificationId)
{
	Sim.Notify.Status = {};
}


EOS_DECLARE_FUNC(void) EOS_Connect_LinkAccount(EOS_HConnect, EOS_Connect_LinkAccountOptions const *, void * context,
	EOS_Connect_OnLinkAccountCallback const done)
{
	Later(0, [=]() {
		EOS_Connect_LinkAccountCallbackInfo const info{Result::EOS_Success, context, Intern(Sim.Own)};
		done(&info);
	});
}


EOS_DECLARE_FUNC(void) EOS_Connect_QueryExternalAccountMappings(EOS_HConnect, EOS_Connect_QueryExternalAccountMappingsOptions const * options,
	void * context, EOS_Connect_OnQueryExternalAccountMappingsCallback const done)
{
	std::vector<std::string> const ids(options->ExternalAccountIds, options->ExternalAccountIds + options->ExternalAccountIdCount);
	Later(0, [=]() {
		Sim.Accounts.insert(ids.begin(), ids.end());
		EOS_Connect_QueryExternalAccountMappingsCallbackInfo const info{Result::EOS_Success, context, Intern(Sim.Own)};
		done(&info);
	});
}


EOS_DECLARE_FUNC(EOS_ProductUserId) EOS_Connect_GetExternalAccountMapping(EOS_HConnect, EOS_Connect_GetExternalAccountMappingsOptions const * options)
{
	if (options->AccountIdType != EOS_EExternalAccountType::EOS_EAT_EPIC || !Sim.Accounts.count(options->TargetExternalUserId)) return(nullptr);
	return(Intern(Swapped(options->TargetExternalUserId, '0')));
}


EOS_DECLARE_FUNC(void) EOS_Connect_QueryProductUserIdMappings(EOS_HConnect, EOS_Connect_QueryProductUserIdMappingsOptions const * options,
	void * context, EOS_Connect_OnQueryProductUserIdMappingsCallback const done)
{
	std::vector<std::string> ids;
	for (std::uint32_t i = 0; i < options->ProductUserIdCount; ++i) ids.push_back(Text(options->ProductUserIds[i]));
	Later(0, [=]() {
		Sim.Players.insert(ids.begin(), ids.end());
		EOS_Connect_QueryProductUserIdMappingsCallbackInfo const info{Result::EOS_Success, context, Intern(Sim.Own)};
		done(&info);
	});
}


EOS_DECLARE_FUNC(Result) EOS_Connect_GetProductUserIdMapping(EOS_HConnect, EOS_Connect_GetProductUserIdMappingOptions const * options,
	char * text, int32_t * size)
{
	if (!options->TargetProductUserId || options->AccountIdType != EOS_EExternalAccountType::EOS_EAT_EPIC
		|| !Sim.Players.count(Text(options->TargetProductUserId))) return(Result::EOS_NotFound);
	return(Copy_Text(Swapped(Text(options->TargetProductUserId), 'e'), text, size));
}


EOS_DECLARE_FUNC(void) EOS_Friends_QueryFriends(EOS_HFriends, EOS_Friends_QueryFriendsOptions const * options, void * context,
	EOS_Friends_OnQueryFriendsCallback const done)
{
	EOS_EpicAccountId const local = options->LocalUserId;
	Later(FRIENDS_TIME, [=]() {
		Sim.FriendsRead = true;
		EOS_Friends_QueryFriendsCallbackInfo const info{Result::EOS_Success, context, local};
		done(&info);
	});
}


EOS_DECLARE_FUNC(int32_t) EOS_Friends_GetFriendsCount(EOS_HFriends, EOS_Friends_GetFriendsCountOptions const *)
{
	return(Sim.FriendsRead ? static_cast<int32_t>(Sim.Friends.size()) : 0);
}


EOS_DECLARE_FUNC(EOS_EpicAccountId) EOS_Friends_GetFriendAtIndex(EOS_HFriends, EOS_Friends_GetFriendAtIndexOptions const * options)
{
	if (!Sim.FriendsRead || options->Index < 0 || static_cast<std::size_t>(options->Index) >= Sim.Friends.size()) return(nullptr);
	return(Intern<EOS_EpicAccountId>(Sim.Friends[static_cast<std::size_t>(options->Index)]));
}


EOS_DECLARE_FUNC(EOS_EFriendsStatus) EOS_Friends_GetStatus(EOS_HFriends, EOS_Friends_GetStatusOptions const * options)
{
	bool const known = Sim.FriendsRead && options->TargetUserId
		&& std::find(Sim.Friends.begin(), Sim.Friends.end(), Text(options->TargetUserId)) != Sim.Friends.end();
	return(known ? EOS_EFriendsStatus::EOS_FS_Friends : EOS_EFriendsStatus::EOS_FS_NotFriends);
}


// A simulated friends list never changes.
EOS_DECLARE_FUNC(EOS_NotificationId) EOS_Friends_AddNotifyFriendsUpdate(EOS_HFriends, EOS_Friends_AddNotifyFriendsUpdateOptions const *,
	void *, EOS_Friends_OnFriendsUpdateCallback const)
{
	return(7);
}


EOS_DECLARE_FUNC(void) EOS_Friends_RemoveNotifyFriendsUpdate(EOS_HFriends, EOS_NotificationId) {}


EOS_DECLARE_FUNC(void) EOS_UserInfo_QueryUserInfo(EOS_HUserInfo, EOS_UserInfo_QueryUserInfoOptions const * options, void * context,
	EOS_UserInfo_OnQueryUserInfoCallback const done)
{
	EOS_EpicAccountId const local = options->LocalUserId;
	EOS_EpicAccountId const target = options->TargetUserId;
	JsonType request;
	request.Map["op"] = "user";
	request.Map["epic"] = Text(target);
	Ask(std::move(request), [=](JsonType const & answer) {
		if (Outcome(answer) == Result::EOS_Success) {
			Sim.Users[Text(target)] = answer.At("name").Text;
			Sim.UserCountries[Text(target)] = answer.At("country").Text;
		}
		EOS_UserInfo_QueryUserInfoCallbackInfo const info{Outcome(answer), context, local, target};
		done(&info);
	});
}


EOS_DECLARE_FUNC(Result) EOS_UserInfo_CopyUserInfo(EOS_HUserInfo, EOS_UserInfo_CopyUserInfoOptions const * options, EOS_UserInfo ** out)
{
	auto const found = options->TargetUserId ? Sim.Users.find(Text(options->TargetUserId)) : Sim.Users.end();
	if (found == Sim.Users.end()) return(Result::EOS_NotFound);
	auto const user = new UserType{};
	user->Name = found->second;
	if (auto const country = Sim.UserCountries.find(found->first); country != Sim.UserCountries.end()) user->CountryText = country->second;
	user->ApiVersion = EOS_USERINFO_COPYUSERINFO_API_LATEST;
	user->UserId = options->TargetUserId;
	user->Country = user->CountryText.empty() ? nullptr : user->CountryText.c_str();
	user->DisplayName = user->DisplayNameSanitized = user->Name.c_str();
	*out = user;
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(void) EOS_UserInfo_Release(EOS_UserInfo * user)
{
	delete static_cast<UserType *>(user);
}


EOS_DECLARE_FUNC(void) EOS_Presence_QueryPresence(EOS_HPresence, EOS_Presence_QueryPresenceOptions const * options, void * context,
	EOS_Presence_OnQueryPresenceCompleteCallback const done)
{
	EOS_EpicAccountId const local = options->LocalUserId;
	EOS_EpicAccountId const target = options->TargetUserId;
	JsonType request;
	request.Map["op"] = "presence_get";
	request.Map["epic"] = Text(target);
	Ask(std::move(request), [=](JsonType const & answer) {
		Result const result = Outcome(answer);
		if (result == Result::EOS_Success) Sim.Presences[Text(target)] = Parse_Presence(answer.At("presence"));
		EOS_Presence_QueryPresenceCallbackInfo info{};
		info.ResultCode = result;
		info.ClientData = context;
		info.LocalUserId = local;
		info.TargetUserId = target;
		done(&info);
	});
}


EOS_DECLARE_FUNC(EOS_Bool) EOS_Presence_HasPresence(EOS_HPresence, EOS_Presence_HasPresenceOptions const * options)
{
	return(options->TargetUserId && Sim.Presences.count(Text(options->TargetUserId)) ? EOS_TRUE : EOS_FALSE);
}


EOS_DECLARE_FUNC(Result) EOS_Presence_CopyPresence(EOS_HPresence, EOS_Presence_CopyPresenceOptions const * options, EOS_Presence_Info ** out)
{
	auto const found = options->TargetUserId ? Sim.Presences.find(Text(options->TargetUserId)) : Sim.Presences.end();
	if (found == Sim.Presences.end()) return(Result::EOS_NotFound);
	auto const info = new PresenceInfoType{};
	info->ApiVersion = EOS_PRESENCE_INFO_API_LATEST;
	info->Status = found->second.Status;
	info->UserId = options->TargetUserId;
	info->Rich = found->second.RichText;
	info->RichText = info->Rich.empty() ? nullptr : info->Rich.c_str();
	for (auto const & [k, v] : found->second.Records) info->Pairs.emplace_back(k, v);
	for (auto const & [k, v] : info->Pairs) info->Data.push_back({EOS_PRESENCE_DATARECORD_API_LATEST, k.c_str(), v.c_str()});
	info->RecordsCount = static_cast<std::int32_t>(info->Data.size());
	info->Records = info->Data.empty() ? nullptr : info->Data.data();
	*out = info;
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(void) EOS_Presence_Info_Release(EOS_Presence_Info * info)
{
	delete static_cast<PresenceInfoType *>(info);
}


EOS_DECLARE_FUNC(Result) EOS_Presence_CreatePresenceModification(EOS_HPresence, EOS_Presence_CreatePresenceModificationOptions const *,
	EOS_HPresenceModification * out)
{
	auto const mod = new PresenceModType{};
	if (auto const found = Sim.Presences.find(Sim.Epic); found != Sim.Presences.end()) mod->State = found->second;
	*out = reinterpret_cast<EOS_HPresenceModification>(mod);
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(Result) EOS_PresenceModification_SetStatus(EOS_HPresenceModification handle, EOS_PresenceModification_SetStatusOptions const * options)
{
	reinterpret_cast<PresenceModType *>(handle)->State.Status = options->Status;
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(Result) EOS_PresenceModification_SetRawRichText(EOS_HPresenceModification handle, EOS_PresenceModification_SetRawRichTextOptions const * options)
{
	reinterpret_cast<PresenceModType *>(handle)->State.RichText = options->RichText ? options->RichText : "";
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(Result) EOS_PresenceModification_SetData(EOS_HPresenceModification handle, EOS_PresenceModification_SetDataOptions const * options)
{
	auto & records = reinterpret_cast<PresenceModType *>(handle)->State.Records;
	for (std::int32_t i = 0; i < options->RecordsCount; ++i) {
		if (options->Records[i].Key && options->Records[i].Value) records[options->Records[i].Key] = options->Records[i].Value;
	}
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(Result) EOS_PresenceModification_DeleteData(EOS_HPresenceModification handle, EOS_PresenceModification_DeleteDataOptions const * options)
{
	auto & records = reinterpret_cast<PresenceModType *>(handle)->State.Records;
	for (std::int32_t i = 0; i < options->RecordsCount; ++i) {
		if (options->Records[i].Key) records.erase(options->Records[i].Key);
	}
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(void) EOS_PresenceModification_Release(EOS_HPresenceModification handle)
{
	delete reinterpret_cast<PresenceModType *>(handle);
}


EOS_DECLARE_FUNC(void) EOS_Presence_SetPresence(EOS_HPresence, EOS_Presence_SetPresenceOptions const * options, void * context,
	EOS_Presence_SetPresenceCompleteCallback const done)
{
	PresenceStateType const next = reinterpret_cast<PresenceModType const *>(options->PresenceModificationHandle)->State;
	Sim.Presences[Sim.Epic] = next;
	JsonType request;
	request.Map["op"] = "presence_set";
	request.Map["epic"] = Sim.Epic;
	request.Map["status"] = std::to_string(static_cast<int>(next.Status));
	request.Map["rich"] = next.RichText;
	for (auto const & [k, v] : next.Records) request.Map["records"].Map[k] = v;
	EOS_EpicAccountId const local = options->LocalUserId;
	Ask(std::move(request), [=](JsonType const & answer) {
		EOS_Presence_SetPresenceCallbackInfo info{};
		info.ResultCode = Outcome(answer);
		info.ClientData = context;
		info.LocalUserId = local;
		done(&info);
	});
}


EOS_DECLARE_FUNC(EOS_NotificationId) EOS_Presence_AddNotifyOnPresenceChanged(EOS_HPresence, EOS_Presence_AddNotifyOnPresenceChangedOptions const *,
	void * context, EOS_Presence_OnPresenceChangedCallback const callback)
{
	Sim.Notify.PresenceChanged = {context, callback};
	return(11);
}


EOS_DECLARE_FUNC(void) EOS_Presence_RemoveNotifyOnPresenceChanged(EOS_HPresence, EOS_NotificationId)
{
	Sim.Notify.PresenceChanged = {};
}


EOS_DECLARE_FUNC(void) EOS_Lobby_CreateLobby(EOS_HLobby, EOS_Lobby_CreateLobbyOptions const * options, void * context,
	EOS_Lobby_OnCreateLobbyCallback const done)
{
	JsonType request;
	request.Map["op"] = "create";
	request.Map["bucket"] = options->BucketId ? options->BucketId : "";
	request.Map["max"] = std::to_string(options->MaxLobbyMembers);
	request.Map["permission"] = std::to_string(static_cast<int>(options->PermissionLevel));
	request.Map["invites"] = std::to_string(options->bAllowInvites);
	request.Map["rejoin"] = std::to_string(options->bRejoinAfterKickRequiresInvite);
	Ask_Entry<EOS_Lobby_CreateLobbyCallbackInfo>(std::move(request), context, done);
}


EOS_DECLARE_FUNC(void) EOS_Lobby_JoinLobby(EOS_HLobby, EOS_Lobby_JoinLobbyOptions const * options, void * context,
	EOS_Lobby_OnJoinLobbyCallback const done)
{
	JsonType request;
	request.Map["op"] = "join";
	request.Map["lobby"] = Details(options->LobbyDetailsHandle).At("id");
	Ask_Entry<EOS_Lobby_JoinLobbyCallbackInfo>(std::move(request), context, done);
}


EOS_DECLARE_FUNC(void) EOS_Lobby_DestroyLobby(EOS_HLobby, EOS_Lobby_DestroyLobbyOptions const * options, void * context,
	EOS_Lobby_OnDestroyLobbyCallback const done)
{
	JsonType request;
	request.Map["op"] = "destroy";
	Ask_Lobby<EOS_Lobby_DestroyLobbyCallbackInfo>(std::move(request), options->LobbyId, context, done);
}


EOS_DECLARE_FUNC(void) EOS_Lobby_LeaveLobby(EOS_HLobby, EOS_Lobby_LeaveLobbyOptions const * options, void * context,
	EOS_Lobby_OnLeaveLobbyCallback const done)
{
	JsonType request;
	request.Map["op"] = "leave";
	Ask_Lobby<EOS_Lobby_LeaveLobbyCallbackInfo>(std::move(request), options->LobbyId, context, done);
}


EOS_DECLARE_FUNC(void) EOS_Lobby_KickMember(EOS_HLobby, EOS_Lobby_KickMemberOptions const * options, void * context,
	EOS_Lobby_OnKickMemberCallback const done)
{
	JsonType request;
	request.Map["op"] = "kick";
	request.Map["target"] = options->TargetUserId ? Text(options->TargetUserId) : "";
	Ask_Lobby<EOS_Lobby_KickMemberCallbackInfo>(std::move(request), options->LobbyId, context, done);
}


EOS_DECLARE_FUNC(Result) EOS_Lobby_UpdateLobbyModification(EOS_HLobby, EOS_Lobby_UpdateLobbyModificationOptions const * options,
	EOS_HLobbyModification * out)
{
	if (!Sim.Lobbies.count(options->LobbyId)) return(Result::EOS_NotFound);
	auto const request = new JsonType;
	request->Map["op"] = "update";
	request->Map["lobby"] = options->LobbyId;
	*out = reinterpret_cast<EOS_HLobbyModification>(request);
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(void) EOS_Lobby_UpdateLobby(EOS_HLobby, EOS_Lobby_UpdateLobbyOptions const * options, void * context,
	EOS_Lobby_OnUpdateLobbyCallback const done)
{
	JsonType const & request = Modification(options->LobbyModificationHandle);
	Ask_Lobby<EOS_Lobby_UpdateLobbyCallbackInfo>(request, request.At("lobby").Text, context, done);
}


EOS_DECLARE_FUNC(Result) EOS_LobbyModification_SetBucketId(EOS_HLobbyModification handle, EOS_LobbyModification_SetBucketIdOptions const * options)
{
	Modification(handle).Map["bucket"] = options->BucketId;
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(Result) EOS_LobbyModification_SetPermissionLevel(EOS_HLobbyModification handle,
	EOS_LobbyModification_SetPermissionLevelOptions const * options)
{
	Modification(handle).Map["permission"] = std::to_string(static_cast<int>(options->PermissionLevel));
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(Result) EOS_LobbyModification_SetMaxMembers(EOS_HLobbyModification handle, EOS_LobbyModification_SetMaxMembersOptions const * options)
{
	Modification(handle).Map["max"] = std::to_string(options->MaxMembers);
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(Result) EOS_LobbyModification_SetInvitesAllowed(EOS_HLobbyModification handle,
	EOS_LobbyModification_SetInvitesAllowedOptions const * options)
{
	Modification(handle).Map["invites"] = std::to_string(options->bInvitesAllowed);
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(Result) EOS_LobbyModification_AddAttribute(EOS_HLobbyModification handle, EOS_LobbyModification_AddAttributeOptions const * options)
{
	return(Add_Attribute(Modification(handle).Map["set"], options->Attribute));
}


EOS_DECLARE_FUNC(Result) EOS_LobbyModification_RemoveAttribute(EOS_HLobbyModification handle,
	EOS_LobbyModification_RemoveAttributeOptions const * options)
{
	Modification(handle).Map["remove"].List.push_back(options->Key);
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(Result) EOS_LobbyModification_AddMemberAttribute(EOS_HLobbyModification handle,
	EOS_LobbyModification_AddMemberAttributeOptions const * options)
{
	return(Add_Attribute(Modification(handle).Map["memberSet"], options->Attribute));
}


EOS_DECLARE_FUNC(Result) EOS_LobbyModification_RemoveMemberAttribute(EOS_HLobbyModification handle,
	EOS_LobbyModification_RemoveMemberAttributeOptions const * options)
{
	Modification(handle).Map["memberRemove"].List.push_back(options->Key);
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(void) EOS_LobbyModification_Release(EOS_HLobbyModification handle)
{
	delete &Modification(handle);
}


EOS_DECLARE_FUNC(Result) EOS_Lobby_CopyLobbyDetailsHandle(EOS_HLobby, EOS_Lobby_CopyLobbyDetailsHandleOptions const * options,
	EOS_HLobbyDetails * out)
{
	auto const found = Sim.Lobbies.find(options->LobbyId);
	if (found == Sim.Lobbies.end()) return(Result::EOS_NotFound);
	*out = reinterpret_cast<EOS_HLobbyDetails>(new JsonType(found->second));
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(void) EOS_LobbyDetails_Release(EOS_HLobbyDetails handle)
{
	delete &Details(handle);
}


EOS_DECLARE_FUNC(EOS_ProductUserId) EOS_LobbyDetails_GetLobbyOwner(EOS_HLobbyDetails handle, EOS_LobbyDetails_GetLobbyOwnerOptions const *)
{
	return(Intern(Details(handle).At("owner").Text));
}


EOS_DECLARE_FUNC(Result) EOS_LobbyDetails_CopyInfo(EOS_HLobbyDetails handle, EOS_LobbyDetails_CopyInfoOptions const *,
	EOS_LobbyDetails_Info ** out)
{
	JsonType const & lobby = Details(handle);
	auto const info = new InfoType{};
	info->Lobby = lobby.At("id").Text;
	info->Bucket = lobby.At("bucket").Text;
	info->ApiVersion = EOS_LOBBYDETAILS_INFO_API_LATEST;
	info->LobbyId = info->Lobby.c_str();
	info->LobbyOwnerUserId = Intern(lobby.At("owner").Text);
	info->PermissionLevel = static_cast<EOS_ELobbyPermissionLevel>(lobby.At("permission").Number());
	info->MaxMembers = static_cast<uint32_t>(lobby.At("max").Number());
	info->AvailableSlots = info->MaxMembers - static_cast<uint32_t>(lobby.At("members").List.size());
	info->bAllowInvites = lobby.At("invites").Number();
	info->BucketId = info->Bucket.c_str();
	info->bRejoinAfterKickRequiresInvite = lobby.At("rejoin").Number();
	*out = info;
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(void) EOS_LobbyDetails_Info_Release(EOS_LobbyDetails_Info * info)
{
	delete static_cast<InfoType *>(info);
}


EOS_DECLARE_FUNC(uint32_t) EOS_LobbyDetails_GetAttributeCount(EOS_HLobbyDetails handle, EOS_LobbyDetails_GetAttributeCountOptions const *)
{
	return(static_cast<uint32_t>(Details(handle).At("attributes").Map.size()));
}


EOS_DECLARE_FUNC(Result) EOS_LobbyDetails_CopyAttributeByIndex(EOS_HLobbyDetails handle,
	EOS_LobbyDetails_CopyAttributeByIndexOptions const * options, EOS_Lobby_Attribute ** out)
{
	return(Attribute_At(Details(handle).At("attributes"), options->AttrIndex, out));
}


EOS_DECLARE_FUNC(Result) EOS_LobbyDetails_CopyAttributeByKey(EOS_HLobbyDetails handle,
	EOS_LobbyDetails_CopyAttributeByKeyOptions const * options, EOS_Lobby_Attribute ** out)
{
	return(Attribute_Named(Details(handle).At("attributes"), options->AttrKey, out));
}


EOS_DECLARE_FUNC(uint32_t) EOS_LobbyDetails_GetMemberCount(EOS_HLobbyDetails handle, EOS_LobbyDetails_GetMemberCountOptions const *)
{
	return(static_cast<uint32_t>(Details(handle).At("members").List.size()));
}


EOS_DECLARE_FUNC(EOS_ProductUserId) EOS_LobbyDetails_GetMemberByIndex(EOS_HLobbyDetails handle,
	EOS_LobbyDetails_GetMemberByIndexOptions const * options)
{
	auto const & members = Details(handle).At("members").List;
	return(options->MemberIndex < members.size() ? Intern(members[options->MemberIndex].At("id").Text) : nullptr);
}


EOS_DECLARE_FUNC(uint32_t) EOS_LobbyDetails_GetMemberAttributeCount(EOS_HLobbyDetails handle,
	EOS_LobbyDetails_GetMemberAttributeCountOptions const * options)
{
	JsonType const * const member = Member(handle, options->TargetUserId);
	return(member ? static_cast<uint32_t>(member->At("attributes").Map.size()) : 0);
}


EOS_DECLARE_FUNC(Result) EOS_LobbyDetails_CopyMemberAttributeByIndex(EOS_HLobbyDetails handle,
	EOS_LobbyDetails_CopyMemberAttributeByIndexOptions const * options, EOS_Lobby_Attribute ** out)
{
	JsonType const * const member = Member(handle, options->TargetUserId);
	return(member ? Attribute_At(member->At("attributes"), options->AttrIndex, out) : Result::EOS_NotFound);
}


EOS_DECLARE_FUNC(Result) EOS_LobbyDetails_CopyMemberAttributeByKey(EOS_HLobbyDetails handle,
	EOS_LobbyDetails_CopyMemberAttributeByKeyOptions const * options, EOS_Lobby_Attribute ** out)
{
	JsonType const * const member = Member(handle, options->TargetUserId);
	return(member ? Attribute_Named(member->At("attributes"), options->AttrKey, out) : Result::EOS_NotFound);
}


EOS_DECLARE_FUNC(void) EOS_Lobby_Attribute_Release(EOS_Lobby_Attribute * attribute)
{
	delete static_cast<AttributeType *>(attribute);
}


EOS_DECLARE_FUNC(Result) EOS_Lobby_CreateLobbySearch(EOS_HLobby, EOS_Lobby_CreateLobbySearchOptions const * options, EOS_HLobbySearch * out)
{
	auto const search = new SearchHandle(std::make_shared<SearchType>());
	(*search)->Request.Map["op"] = "search";
	(*search)->Request.Map["max"] = std::to_string(options->MaxResults);
	*out = reinterpret_cast<EOS_HLobbySearch>(search);
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(Result) EOS_LobbySearch_SetParameter(EOS_HLobbySearch handle, EOS_LobbySearch_SetParameterOptions const * options)
{
	if (options->ComparisonOp != EOS_EComparisonOp::EOS_CO_EQUAL) return(Result::EOS_InvalidParameters);
	return(Add_Attribute(Search(handle)->Request.Map["where"], options->Parameter));
}


EOS_DECLARE_FUNC(Result) EOS_LobbySearch_SetLobbyId(EOS_HLobbySearch handle, EOS_LobbySearch_SetLobbyIdOptions const * options)
{
	Search(handle)->Request.Map["lobby"] = options->LobbyId;
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(Result) EOS_LobbySearch_SetTargetUserId(EOS_HLobbySearch handle, EOS_LobbySearch_SetTargetUserIdOptions const * options)
{
	Search(handle)->Request.Map["target"] = Text(options->TargetUserId);
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(Result) EOS_LobbySearch_SetMaxResults(EOS_HLobbySearch handle, EOS_LobbySearch_SetMaxResultsOptions const * options)
{
	Search(handle)->Request.Map["max"] = std::to_string(options->MaxResults);
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(void) EOS_LobbySearch_Find(EOS_HLobbySearch handle, EOS_LobbySearch_FindOptions const *, void * context,
	EOS_LobbySearch_OnFindCallback const done)
{
	SearchHandle const search = Search(handle);
	Ask(search->Request, [=](JsonType const & answer) {
		search->Found = answer.At("lobbies").List;
		EOS_LobbySearch_FindCallbackInfo const info{Outcome(answer), context};
		done(&info);
	});
}


EOS_DECLARE_FUNC(uint32_t) EOS_LobbySearch_GetSearchResultCount(EOS_HLobbySearch handle, EOS_LobbySearch_GetSearchResultCountOptions const *)
{
	return(static_cast<uint32_t>(Search(handle)->Found.size()));
}


EOS_DECLARE_FUNC(Result) EOS_LobbySearch_CopySearchResultByIndex(EOS_HLobbySearch handle,
	EOS_LobbySearch_CopySearchResultByIndexOptions const * options, EOS_HLobbyDetails * out)
{
	auto const & found = Search(handle)->Found;
	if (options->LobbyIndex >= found.size()) return(Result::EOS_NotFound);
	*out = reinterpret_cast<EOS_HLobbyDetails>(new JsonType(found[options->LobbyIndex]));
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(void) EOS_LobbySearch_Release(EOS_HLobbySearch handle)
{
	delete &Search(handle);
}


EOS_DECLARE_FUNC(EOS_NotificationId) EOS_Lobby_AddNotifyLobbyUpdateReceived(EOS_HLobby, EOS_Lobby_AddNotifyLobbyUpdateReceivedOptions const *,
	void * context, EOS_Lobby_OnLobbyUpdateReceivedCallback const callback)
{
	Sim.Notify.Updated = {context, callback};
	return(8);
}


EOS_DECLARE_FUNC(EOS_NotificationId) EOS_Lobby_AddNotifyLobbyMemberUpdateReceived(EOS_HLobby,
	EOS_Lobby_AddNotifyLobbyMemberUpdateReceivedOptions const *, void * context, EOS_Lobby_OnLobbyMemberUpdateReceivedCallback const callback)
{
	Sim.Notify.Member = {context, callback};
	return(9);
}


EOS_DECLARE_FUNC(EOS_NotificationId) EOS_Lobby_AddNotifyLobbyMemberStatusReceived(EOS_HLobby,
	EOS_Lobby_AddNotifyLobbyMemberStatusReceivedOptions const *, void * context, EOS_Lobby_OnLobbyMemberStatusReceivedCallback const callback)
{
	Sim.Notify.Presence = {context, callback};
	return(10);
}


EOS_DECLARE_FUNC(void) EOS_Lobby_RemoveNotifyLobbyUpdateReceived(EOS_HLobby, EOS_NotificationId)
{
	Sim.Notify.Updated = {};
}


EOS_DECLARE_FUNC(void) EOS_Lobby_RemoveNotifyLobbyMemberUpdateReceived(EOS_HLobby, EOS_NotificationId)
{
	Sim.Notify.Member = {};
}


EOS_DECLARE_FUNC(void) EOS_Lobby_RemoveNotifyLobbyMemberStatusReceived(EOS_HLobby, EOS_NotificationId)
{
	Sim.Notify.Presence = {};
}


EOS_DECLARE_FUNC(void) EOS_Connect_CreateDeviceId(EOS_HConnect, EOS_Connect_CreateDeviceIdOptions const *, void * context, EOS_Connect_OnCreateDeviceIdCallback const done)
{
	Later(0, [=]() {
		EOS_Connect_CreateDeviceIdCallbackInfo const info{Result::EOS_DuplicateNotAllowed, context};
		done(&info);
	});
}


EOS_DECLARE_FUNC(void) EOS_Connect_Login(EOS_HConnect, EOS_Connect_LoginOptions const *, void * context, EOS_Connect_OnLoginCallback const done)
{
	Later(SIGN_IN_TIME, [=]() {
		Sim.Expires = Sim.Life ? GetTickCount64() + Sim.Life : 0;
		Sim.Warned = false;
		EOS_Connect_LoginCallbackInfo const info{Result::EOS_Success, context, Intern(Sim.Own), nullptr};
		done(&info);
	});
}


EOS_DECLARE_FUNC(void) EOS_Connect_CreateUser(EOS_HConnect, EOS_Connect_CreateUserOptions const *, void *, EOS_Connect_OnCreateUserCallback const) {}


EOS_DECLARE_FUNC(EOS_ELoginStatus) EOS_Connect_GetLoginStatus(EOS_HConnect, EOS_ProductUserId)
{
	bool const expired = Sim.Expires && GetTickCount64() >= Sim.Expires;
	return(expired ? EOS_ELoginStatus::EOS_LS_NotLoggedIn : EOS_ELoginStatus::EOS_LS_LoggedIn);
}


EOS_DECLARE_FUNC(EOS_NotificationId) EOS_Connect_AddNotifyAuthExpiration(EOS_HConnect, EOS_Connect_AddNotifyAuthExpirationOptions const *,
	void * context, EOS_Connect_OnAuthExpirationCallback const callback)
{
	Sim.Notify.Expiring = {context, callback};
	return(1);
}


EOS_DECLARE_FUNC(void) EOS_Connect_RemoveNotifyAuthExpiration(EOS_HConnect, EOS_NotificationId)
{
	Sim.Notify.Expiring = {};
}


EOS_DECLARE_FUNC(Result) EOS_P2P_SetRelayControl(EOS_HP2P, EOS_P2P_SetRelayControlOptions const * options)
{
	Sim.Control = options->RelayControl;
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(Result) EOS_P2P_GetRelayControl(EOS_HP2P, EOS_P2P_GetRelayControlOptions const *, EOS_ERelayControl * control)
{
	*control = Sim.Control;
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(EOS_NotificationId) EOS_P2P_AddNotifyPeerConnectionRequest(EOS_HP2P, EOS_P2P_AddNotifyPeerConnectionRequestOptions const * options,
	void * context, EOS_P2P_OnIncomingConnectionRequestCallback callback)
{
	Sim.Name = *options->SocketId;
	Sim.Notify.Context = context;
	Sim.Notify.Request = callback;
	return(2);
}


EOS_DECLARE_FUNC(EOS_NotificationId) EOS_P2P_AddNotifyPeerConnectionEstablished(EOS_HP2P, EOS_P2P_AddNotifyPeerConnectionEstablishedOptions const *,
	void *, EOS_P2P_OnPeerConnectionEstablishedCallback callback)
{
	Sim.Notify.Established = callback;
	return(3);
}


EOS_DECLARE_FUNC(EOS_NotificationId) EOS_P2P_AddNotifyPeerConnectionInterrupted(EOS_HP2P, EOS_P2P_AddNotifyPeerConnectionInterruptedOptions const *,
	void *, EOS_P2P_OnPeerConnectionInterruptedCallback callback)
{
	Sim.Notify.Interrupted = callback;
	return(4);
}


EOS_DECLARE_FUNC(EOS_NotificationId) EOS_P2P_AddNotifyPeerConnectionClosed(EOS_HP2P, EOS_P2P_AddNotifyPeerConnectionClosedOptions const *,
	void *, EOS_P2P_OnRemoteConnectionClosedCallback callback)
{
	Sim.Notify.Closed = callback;
	return(5);
}


EOS_DECLARE_FUNC(void) EOS_P2P_RemoveNotifyPeerConnectionRequest(EOS_HP2P, EOS_NotificationId)
{
	Sim.Notify.Request = nullptr;
}


EOS_DECLARE_FUNC(void) EOS_P2P_RemoveNotifyPeerConnectionEstablished(EOS_HP2P, EOS_NotificationId)
{
	Sim.Notify.Established = nullptr;
}


EOS_DECLARE_FUNC(void) EOS_P2P_RemoveNotifyPeerConnectionInterrupted(EOS_HP2P, EOS_NotificationId)
{
	Sim.Notify.Interrupted = nullptr;
}


EOS_DECLARE_FUNC(void) EOS_P2P_RemoveNotifyPeerConnectionClosed(EOS_HP2P, EOS_NotificationId)
{
	Sim.Notify.Closed = nullptr;
}


EOS_DECLARE_FUNC(Result) EOS_P2P_AcceptConnection(EOS_HP2P, EOS_P2P_AcceptConnectionOptions const * options)
{
	Sim.Peers[options->RemoteUserId].Accepted = true;
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(Result) EOS_P2P_CloseConnection(EOS_HP2P, EOS_P2P_CloseConnectionOptions const * options)
{
	// The real library sees to it that the other side hears of it.
	for (int count = 0; count < 5; ++count) Post('C', options->RemoteUserId);
	Sim.Peers.erase(options->RemoteUserId);
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(Result) EOS_P2P_SendPacket(EOS_HP2P, EOS_P2P_SendPacketOptions const * options)
{
	if (options->DataLengthBytes == 0 || options->DataLengthBytes > EOS_P2P_MAX_PACKET_SIZE) return(Result::EOS_InvalidParameters);
	auto const peer = Sim.Peers.find(options->RemoteUserId);
	if (peer == Sim.Peers.end() || !peer->second.Accepted) return(Result::EOS_NoConnection);
	// Without a connection the real library keeps some packets for later; the helper needs none of those.
	if (peer->second.Open) Post('D', options->RemoteUserId, options->Channel, options->Data, options->DataLengthBytes);
	return(Result::EOS_Success);
}


EOS_DECLARE_FUNC(Result) EOS_P2P_ReceivePacket(EOS_HP2P, EOS_P2P_ReceivePacketOptions const * options, EOS_ProductUserId * peer,
	EOS_P2P_SocketId * socket, uint8_t * channel, void * bytes, uint32_t * size)
{
	if (Sim.Waiting.empty()) return(Result::EOS_NotFound);
	PacketType const packet = std::move(Sim.Waiting.front());
	Sim.Waiting.pop_front();
	if (packet.Bytes.size() > options->MaxDataSizeBytes) return(Result::EOS_InvalidParameters);
	*peer = packet.From;
	*socket = Sim.Name;
	*channel = packet.Channel;
	*size = static_cast<uint32_t>(packet.Bytes.size());
	std::memcpy(bytes, packet.Bytes.data(), packet.Bytes.size());
	return(Result::EOS_Success);
}
