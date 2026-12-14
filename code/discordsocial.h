/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Out-of-process Discord Social SDK bridge client (UTF-8 JSON-lines stdio pipes
// talking to Discord\discord-bridge.exe). Pure JSON, auth, friend-list, and
// TSMM1 matchmaking helpers live in DiscordSocialLogic so unit tests exercise
// them without Win32 pipes or the proprietary Discord Social SDK DLL.

#pragma once

#include "discordjoin.h"
#include "discordpolicy.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace DiscordSocialLogic
{

inline std::string Json_Escape(std::string_view text)
{
	std::string out;
	out.reserve(text.size() + 8);
	for (unsigned char ch : text) {
		switch (ch) {
			case '"': out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\b': out += "\\b"; break;
			case '\f': out += "\\f"; break;
			case '\n': out += "\\n"; break;
			case '\r': out += "\\r"; break;
			case '\t': out += "\\t"; break;
			default:
				if (ch < 0x20) {
					static char const hex[] = "0123456789abcdef";
					out += "\\u00";
					out.push_back(hex[(ch >> 4) & 0x0F]);
					out.push_back(hex[ch & 0x0F]);
				} else {
					out.push_back((char)ch);
				}
				break;
		}
	}
	return(out);
}

inline std::string Json_Quote(std::string_view text)
{
	std::string out;
	out.reserve(text.size() + 4);
	out.push_back('"');
	out += Json_Escape(text);
	out.push_back('"');
	return(out);
}

inline std::string Clean_Ui_Text(std::string_view text, size_t max_len)
{
	std::string out;
	out.reserve(text.size() < max_len ? text.size() : max_len);
	for (unsigned char ch : text) {
		if (ch < 0x20 || ch == 0x7F) continue;
		out.push_back((char)ch);
		if (out.size() >= max_len) break;
	}
	return(out);
}

// Reassembles UTF-8 newline-delimited JSON lines from arbitrary pipe chunks.
class LineReader
{
	public:
		static size_t const MAX_LINE_BYTES = 262144;

		void Feed(char const * data, size_t size)
		{
			if (data == nullptr || size == 0) return;
			if (Overflowing) {
				for (size_t i = 0; i < size; i++) {
					if (data[i] == '\n') {
						Overflowing = false;
						if (i + 1 < size) {
							Feed(data + i + 1, size - (i + 1));
						}
						return;
					}
				}
				return;
			}
			if (Buffer.size() + size > MAX_LINE_BYTES) {
				Buffer.clear();
				OverflowCount++;
				Overflowing = true;
				for (size_t i = 0; i < size; i++) {
					if (data[i] == '\n') {
						Overflowing = false;
						if (i + 1 < size) {
							Feed(data + i + 1, size - (i + 1));
						}
						break;
					}
				}
				return;
			}
			Buffer.append(data, size);
		}

		bool Next(std::string & line)
		{
			for (;;) {
				size_t pos = Buffer.find('\n');
				if (pos == std::string::npos) return(false);
				line.assign(Buffer, 0, pos);
				Buffer.erase(0, pos + 1);
				while (!line.empty() && line.back() == '\r') {
					line.pop_back();
				}
				if (!line.empty()) return(true);
			}
		}

		unsigned Overflow_Count(void) const {return(OverflowCount);}
		void Reset(void) {Buffer.clear(); Overflowing = false;}

	private:
		std::string Buffer;
		bool Overflowing = false;
		unsigned OverflowCount = 0;
};

struct AuthStateType
{
	enum StatusType {
		Disconnected,
		Refreshing,
		Authorizing,
		Connecting,
		Ready,
		Error,
	} Status = Disconnected;

	bool BridgeReady = false;
	bool Connected = false;
	bool Provisional = false;
	std::string UserId;
	std::string Username;
	std::string DisplayName;
	std::string DesktopUserId;
	std::string DesktopUsername;
	std::string DesktopDisplayName;
	std::string Detail;
	std::string LastError;
	int ErrorCode = 0;
	int HttpStatus = 0;

	std::string Display_Or_User(void) const
	{
		if (!DisplayName.empty()) return(DisplayName);
		if (!Username.empty()) return(Username);
		return(UserId);
	}

	std::string Button_Label(void) const
	{
		if (Status == Ready && Connected) {
			std::string who = Clean_Ui_Text(Display_Or_User(), 24);
			return(who.empty() ? std::string("CONNECTED") : std::string("CONNECTED: ") + who);
		}
		if (Status == Refreshing || Status == Authorizing || Status == Connecting) {
			return("CONNECTING...");
		}
		return("CONNECT DISCORD");
	}

	std::string Status_Line(bool bridge_installed) const
	{
		if (!bridge_installed) {
			return("Discord bridge absent; using local desktop RPC");
		}
		if (Status == Ready && Connected) {
			std::string who = Display_Or_User();
			if (Provisional) return("Connected (Guest): " + who);
			return(who.empty() ? std::string("Connected to Discord") : std::string("Connected as ") + who);
		}
		if (Status == Error && !LastError.empty()) {
			return(LastError);
		}
		if (!LastError.empty()) return(LastError);
		if (!Detail.empty()) return(Detail);
		if (!DesktopDisplayName.empty()) {
			return("Desktop Discord detected (" + DesktopDisplayName + "); click to link friends & match");
		}
		return("Not connected; rich presence uses desktop Discord when open");
	}
};

struct FriendInfoType
{
	std::string UserId;
	std::string Username;
	std::string DisplayName;
	std::string Status;
	bool InGame = false;
	std::string PartyId;
	int PartySize = 0;
	int PartyMax = 0;

	bool Online(void) const
	{
		return(Status != "offline" && Status != "invisible" && Status != "unknown" && !Status.empty());
	}

	int Sort_Rank(void) const
	{
		if (InGame) return(0);
		if (Online()) return(1);
		return(2);
	}
};

struct ActivityInviteInfoType
{
	std::string InviteKey;
	std::string UserId;
	std::string Username;
	std::string DisplayName;
	std::string PartyId;
	bool Valid = true;
};

struct MatchMemberType
{
	uint64_t UserId = 0;
	bool Connected = false;
};

enum class MatchStage
{
	Idle,
	Searching,
	HostNeeded,
	HostPublished,
	Matched,
	Error,
};

struct MatchStateType
{
	MatchStage Stage = MatchStage::Idle;
	std::string Bucket;
	std::string HostJoinSecret;
	std::string HostUserId;
	std::string HostName;
	std::string ErrorMessage;
	uint64_t LobbyId = 0;
	int MemberCount = 0;
};

struct RoomLobbyChatType
{
	std::string LobbyId;
	std::string AuthorId;
	std::string Author;
	std::string Content;
	bool FromGame = false;
};

struct BridgeEventType
{
	enum KindType {
		None,
		BridgeReady,
		AuthState,
		AuthError,
		DesktopUser,
		Relationships,
		ActivityJoin,
		ActivityJoinRequest,
		ActivityInvite,
		InviteResult,
		MatchState,
		MatchHostNeeded,
		MatchFound,
		MatchPublished,
		MatchError,
		RoomLobbyState,
		RoomLobbyChat,
		RoomLobbyClosed,
		SdkLog,
	} Kind = None;

	bool BoolFlag = false;
	bool Provisional = false;
	int Code = 0;
	int HttpStatus = 0;
	int Count = 0;
	uint64_t LobbyId = 0;
	std::string Text;
	std::string Secondary;
	std::string Tertiary;
	std::string UserId;
	std::string Username;
	std::string DisplayName;
	std::string Secret;
	std::string InviteKey;
	std::string PartyId;
	std::string Level;
	std::vector<FriendInfoType> Friends;
};

inline bool Json_String(DiscordJoin::JsonValue const & obj, char const * key, std::string & out)
{
	DiscordJoin::JsonValue const * v = obj.Find(key);
	if (v == nullptr || v->Type != DiscordJoin::JsonValue::String) return(false);
	out = v->Text;
	return(true);
}

inline int Json_Int(DiscordJoin::JsonValue const & obj, char const * key, int fallback = 0)
{
	DiscordJoin::JsonValue const * v = obj.Find(key);
	if (v == nullptr) return(fallback);
	if (v->Type == DiscordJoin::JsonValue::Number) return((int)v->Value);
	return(fallback);
}

inline bool Json_Bool(DiscordJoin::JsonValue const & obj, char const * key, bool fallback = false)
{
	DiscordJoin::JsonValue const * v = obj.Find(key);
	if (v == nullptr || v->Type != DiscordJoin::JsonValue::Bool) return(fallback);
	return(v->Flag);
}

inline uint64_t Parse_UInt64_String(std::string_view text)
{
	if (text.empty() || text.size() > 20) return(0);
	uint64_t val = 0;
	for (char ch : text) {
		if (ch < '0' || ch > '9') return(0);
		uint64_t digit = (uint64_t)(ch - '0');
		if (val > (UINT64_MAX - digit) / 10) return(0);
		val = val * 10 + digit;
	}
	return(val);
}

inline int Compare_Case_Insensitive(std::string_view a, std::string_view b)
{
	size_t n = a.size() < b.size() ? a.size() : b.size();
	for (size_t i = 0; i < n; i++) {
		unsigned char ca = (unsigned char)a[i];
		unsigned char cb = (unsigned char)b[i];
		if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca + 32);
		if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb + 32);
		if (ca != cb) return(ca < cb ? -1 : 1);
	}
	if (a.size() == b.size()) return(0);
	return(a.size() < b.size() ? -1 : 1);
}

inline bool Parse_Friends_Json(DiscordJoin::JsonValue const & root, std::vector<FriendInfoType> & out)
{
	out.clear();
	DiscordJoin::JsonValue const * arr = root.Find("friends");
	if (arr == nullptr || arr->Type != DiscordJoin::JsonValue::Array) return(false);

	out.reserve(arr->Items.size());
	for (DiscordJoin::JsonValue const & item : arr->Items) {
		if (item.Type != DiscordJoin::JsonValue::Object) continue;
		FriendInfoType f;
		Json_String(item, "user_id", f.UserId);
		if (f.UserId.empty() || Parse_UInt64_String(f.UserId) == 0) continue;
		Json_String(item, "username", f.Username);
		Json_String(item, "display_name", f.DisplayName);
		Json_String(item, "status", f.Status);
		Json_String(item, "party_id", f.PartyId);
		f.InGame = Json_Bool(item, "in_game", false);
		f.PartySize = Json_Int(item, "party_size", 0);
		f.PartyMax = Json_Int(item, "party_max", 0);
		f.Username = Clean_Ui_Text(f.Username, 40);
		f.DisplayName = Clean_Ui_Text(f.DisplayName, 40);
		if (f.DisplayName.empty()) f.DisplayName = f.Username.empty() ? f.UserId : f.Username;
		out.push_back(std::move(f));
	}

	// Sort in-game friends first, then online, then offline, then alphabetically.
	for (size_t i = 1; i < out.size(); i++) {
		FriendInfoType key = std::move(out[i]);
		size_t j = i;
		while (j > 0) {
			int const r_prev = out[j - 1].Sort_Rank();
			int const r_key = key.Sort_Rank();
			if (r_prev < r_key) break;
			if (r_prev == r_key && Compare_Case_Insensitive(out[j - 1].DisplayName, key.DisplayName) <= 0) break;
			out[j] = std::move(out[j - 1]);
			j--;
		}
		out[j] = std::move(key);
	}
	return(true);
}

inline bool Parse_Bridge_Event(std::string_view line, BridgeEventType & out)
{
	out = BridgeEventType();
	DiscordJoin::JsonValue root;
	if (!DiscordJoin::Parse_Json_Ex(line, root, LineReader::MAX_LINE_BYTES, 8192, 4096)) return(false);
	if (root.Type != DiscordJoin::JsonValue::Object) return(false);

	std::string type;
	if (!Json_String(root, "type", type)) return(false);

	if (type == "bridge_ready") {
		out.Kind = BridgeEventType::BridgeReady;
		Json_String(root, "sdk_version", out.Text);
		return(true);
	}
	if (type == "auth_state") {
		out.Kind = BridgeEventType::AuthState;
		Json_String(root, "state", out.Text);
		Json_String(root, "detail", out.Secondary);
		Json_String(root, "user_id", out.UserId);
		Json_String(root, "username", out.Username);
		Json_String(root, "display_name", out.DisplayName);
		out.BoolFlag = Json_Bool(root, "connected", false);
		out.Provisional = Json_Bool(root, "provisional", false);
		return(true);
	}
	if (type == "auth_error") {
		out.Kind = BridgeEventType::AuthError;
		Json_String(root, "stage", out.Secondary);
		Json_String(root, "message", out.Text);
		out.Code = Json_Int(root, "code", 0);
		out.HttpStatus = Json_Int(root, "http_status", 0);
		return(true);
	}
	if (type == "desktop_user") {
		out.Kind = BridgeEventType::DesktopUser;
		Json_String(root, "user_id", out.UserId);
		Json_String(root, "username", out.Username);
		Json_String(root, "display_name", out.DisplayName);
		return(true);
	}
	if (type == "relationships") {
		out.Kind = BridgeEventType::Relationships;
		Parse_Friends_Json(root, out.Friends);
		return(true);
	}
	if (type == "activity_join") {
		out.Kind = BridgeEventType::ActivityJoin;
		Json_String(root, "secret", out.Secret);
		return(!out.Secret.empty());
	}
	if (type == "activity_join_request") {
		out.Kind = BridgeEventType::ActivityJoinRequest;
		Json_String(root, "invite_key", out.InviteKey);
		Json_String(root, "user_id", out.UserId);
		Json_String(root, "username", out.Username);
		Json_String(root, "display_name", out.DisplayName);
		Json_String(root, "party_id", out.PartyId);
		out.BoolFlag = Json_Bool(root, "valid", true);
		return(Parse_UInt64_String(out.UserId) != 0);
	}
	if (type == "activity_invite") {
		out.Kind = BridgeEventType::ActivityInvite;
		Json_String(root, "invite_key", out.InviteKey);
		Json_String(root, "user_id", out.UserId);
		Json_String(root, "username", out.Username);
		Json_String(root, "display_name", out.DisplayName);
		Json_String(root, "party_id", out.PartyId);
		out.BoolFlag = Json_Bool(root, "valid", true);
		return(Parse_UInt64_String(out.UserId) != 0);
	}
	if (type == "invite_result") {
		out.Kind = BridgeEventType::InviteResult;
		Json_String(root, "user_id", out.UserId);
		Json_String(root, "error", out.Text);
		out.BoolFlag = Json_Bool(root, "ok", false);
		return(true);
	}
	if (type == "match_state") {
		out.Kind = BridgeEventType::MatchState;
		Json_String(root, "state", out.Text);
		Json_String(root, "secret", out.Secret);
		return(true);
	}
	if (type == "match_host_needed") {
		out.Kind = BridgeEventType::MatchHostNeeded;
		std::string lobby_str;
		Json_String(root, "lobby_id", lobby_str);
		out.LobbyId = Parse_UInt64_String(lobby_str);
		Json_String(root, "bucket", out.Secret);
		out.Count = Json_Int(root, "members", 1);
		return(true);
	}
	if (type == "match_found") {
		out.Kind = BridgeEventType::MatchFound;
		std::string lobby_str;
		Json_String(root, "lobby_id", lobby_str);
		out.LobbyId = Parse_UInt64_String(lobby_str);
		Json_String(root, "bucket", out.Secondary);
		Json_String(root, "secret", out.Secret);
		Json_String(root, "host_user_id", out.UserId);
		Json_String(root, "host_name", out.DisplayName);
		return(!out.Secret.empty());
	}
	if (type == "match_published") {
		out.Kind = BridgeEventType::MatchPublished;
		std::string lobby_str;
		Json_String(root, "lobby_id", lobby_str);
		out.LobbyId = Parse_UInt64_String(lobby_str);
		Json_String(root, "bucket", out.Secret);
		return(true);
	}
	if (type == "match_error") {
		out.Kind = BridgeEventType::MatchError;
		Json_String(root, "message", out.Text);
		return(true);
	}
	if (type == "room_lobby_state") {
		out.Kind = BridgeEventType::RoomLobbyState;
		std::string lobby_str;
		Json_String(root, "lobby_id", lobby_str);
		out.LobbyId = Parse_UInt64_String(lobby_str);
		Json_String(root, "secret", out.Secret);
		out.Count = Json_Int(root, "member_count", 0);
		return(true);
	}
	if (type == "room_lobby_chat") {
		out.Kind = BridgeEventType::RoomLobbyChat;
		Json_String(root, "lobby_id", out.Secondary);
		Json_String(root, "author_id", out.UserId);
		Json_String(root, "author", out.DisplayName);
		Json_String(root, "content", out.Text);
		out.BoolFlag = Json_Bool(root, "from_game", false);
		return(!out.Text.empty());
	}
	if (type == "room_lobby_closed") {
		out.Kind = BridgeEventType::RoomLobbyClosed;
		std::string lobby_str;
		Json_String(root, "lobby_id", lobby_str);
		out.LobbyId = Parse_UInt64_String(lobby_str);
		return(true);
	}
	if (type == "sdk_log") {
		out.Kind = BridgeEventType::SdkLog;
		Json_String(root, "level", out.Level);
		Json_String(root, "message", out.Text);
		return(true);
	}
	return(false);
}

inline void Apply_Auth_Event(AuthStateType & auth, BridgeEventType const & ev)
{
	if (ev.Kind == BridgeEventType::BridgeReady) {
		auth.BridgeReady = true;
		return;
	}
	if (ev.Kind == BridgeEventType::DesktopUser) {
		auth.DesktopUserId = ev.UserId;
		auth.DesktopUsername = Clean_Ui_Text(ev.Username, 40);
		auth.DesktopDisplayName = Clean_Ui_Text(ev.DisplayName, 40);
		if (auth.DesktopDisplayName.empty()) auth.DesktopDisplayName = auth.DesktopUsername;
		return;
	}
	if (ev.Kind == BridgeEventType::AuthError) {
		auth.ErrorCode = ev.Code;
		auth.HttpStatus = ev.HttpStatus;
		auth.LastError = Clean_Ui_Text(ev.Text, 180);
		if (!auth.Connected) {
			auth.Status = AuthStateType::Error;
		}
		return;
	}
	if (ev.Kind != BridgeEventType::AuthState) return;

	auth.Connected = ev.BoolFlag;
	auth.Provisional = ev.Provisional;
	auth.UserId = ev.UserId;
	auth.Username = Clean_Ui_Text(ev.Username, 40);
	auth.DisplayName = Clean_Ui_Text(ev.DisplayName, 40);
	auth.Detail = Clean_Ui_Text(ev.Secondary, 180);

	if (ev.Text == "ready") {
		auth.Status = AuthStateType::Ready;
		auth.LastError.clear();
		auth.ErrorCode = 0;
		auth.HttpStatus = 0;
	} else if (ev.Text == "refreshing") {
		auth.Status = AuthStateType::Refreshing;
		auth.LastError.clear();
	} else if (ev.Text == "authorizing") {
		auth.Status = AuthStateType::Authorizing;
		auth.LastError.clear();
	} else if (ev.Text == "connecting") {
		auth.Status = AuthStateType::Connecting;
	} else if (ev.Text == "error") {
		auth.Status = AuthStateType::Error;
		if (auth.LastError.empty() && !auth.Detail.empty()) {
			auth.LastError = auth.Detail;
		}
	} else {
		auth.Status = AuthStateType::Disconnected;
		auth.Connected = false;
		if (auth.Detail == "Disconnected") {
			auth.LastError.clear();
		}
	}
}

// -----------------------------------------------------------------------------
// Deterministic Matchmaking Bucket (`TSMM1-<build>-<rules>`) and Host Election
// -----------------------------------------------------------------------------

inline std::string Format_Hex8(uint32_t value)
{
	static char const digits[] = "0123456789abcdef";
	std::string out(8, '0');
	for (int shift = 28, idx = 0; shift >= 0; shift -= 4, idx++) {
		out[idx] = digits[(value >> shift) & 0x0F];
	}
	return(out);
}

inline std::string Format_Match_Bucket(uint32_t build, uint32_t rules)
{
	return("TSMM1-" + Format_Hex8(build) + "-" + Format_Hex8(rules));
}

inline bool Parse_Hex8(std::string_view text, uint32_t & out)
{
	if (text.size() != 8) return(false);
	uint32_t val = 0;
	for (char ch : text) {
		uint32_t nibble = 0;
		if (ch >= '0' && ch <= '9') nibble = (uint32_t)(ch - '0');
		else if (ch >= 'a' && ch <= 'f') nibble = (uint32_t)(ch - 'a' + 10);
		else return(false);
		val = (val << 4) | nibble;
	}
	out = val;
	return(true);
}

inline bool Parse_Match_Bucket(std::string_view text, uint32_t & build, uint32_t & rules)
{
	if (text.size() != 23) return(false);
	if (text.compare(0, 6, "TSMM1-") != 0) return(false);
	if (text[14] != '-') return(false);
	uint32_t b = 0;
	uint32_t r = 0;
	if (!Parse_Hex8(text.substr(6, 8), b)) return(false);
	if (!Parse_Hex8(text.substr(15, 8), r)) return(false);
	if (b == 0 || r == 0) return(false);
	build = b;
	rules = r;
	return(true);
}

enum class HostElectionResult
{
	Wait,
	BecomeHost,
	FollowMetadataHost,
};

inline HostElectionResult Elect_Match_Host(
	uint64_t my_user_id,
	std::vector<MatchMemberType> const & members,
	std::string_view host_join_secret,
	std::string_view host_user_id,
	uint64_t elapsed_ms,
	uint64_t host_wait_ms)
{
	if (!host_join_secret.empty()) {
		uint64_t host_num = Parse_UInt64_String(host_user_id);
		if (host_num == 0 || host_num != my_user_id) {
			return(HostElectionResult::FollowMetadataHost);
		}
	}
	if (my_user_id == 0) return(HostElectionResult::Wait);

	uint64_t lowest = 0;
	size_t count = 0;
	for (MatchMemberType const & m : members) {
		if (m.Connected && m.UserId != 0) {
			count++;
			if (lowest == 0 || m.UserId < lowest) lowest = m.UserId;
		}
	}
	if (count == 0) {
		for (MatchMemberType const & m : members) {
			if (m.UserId != 0) {
				count++;
				if (lowest == 0 || m.UserId < lowest) lowest = m.UserId;
			}
		}
	}
	if (lowest == 0) {
		lowest = my_user_id;
		count = 1;
	}
	if (lowest == my_user_id && (count >= 2 || elapsed_ms >= host_wait_ms)) {
		return(HostElectionResult::BecomeHost);
	}
	return(HostElectionResult::Wait);
}

class MatchmakerMachine
{
	public:
		static uint64_t const SEARCH_TIMEOUT_MS = 90000;

		void Start(std::string const & bucket, uint64_t now_ms)
		{
			Current = MatchStateType();
			Current.Stage = MatchStage::Searching;
			Current.Bucket = bucket;
			StartedAt = now_ms;
		}

		void Stop(void)
		{
			Current = MatchStateType();
			StartedAt = 0;
		}

		void On_Host_Needed(uint64_t lobby_id, int members)
		{
			if (Current.Stage != MatchStage::Searching) return;
			Current.Stage = MatchStage::HostNeeded;
			Current.LobbyId = lobby_id;
			Current.MemberCount = members;
		}

		void On_Host_Published(std::string const & join_secret)
		{
			if (Current.Stage != MatchStage::HostNeeded && Current.Stage != MatchStage::Searching) return;
			Current.Stage = MatchStage::HostPublished;
			Current.HostJoinSecret = join_secret;
		}

		void On_Match_Found(std::string const & join_secret, std::string const & host_user_id, std::string const & host_name)
		{
			if (Current.Stage == MatchStage::Idle) return;
			Current.Stage = MatchStage::Matched;
			Current.HostJoinSecret = join_secret;
			Current.HostUserId = host_user_id;
			Current.HostName = Clean_Ui_Text(host_name, 32);
		}

		void On_Error(std::string const & message)
		{
			Current.Stage = MatchStage::Error;
			Current.ErrorMessage = Clean_Ui_Text(message, 160);
		}

		bool Tick(uint64_t now_ms)
		{
			if (Current.Stage == MatchStage::Searching && StartedAt > 0 && now_ms - StartedAt >= SEARCH_TIMEOUT_MS) {
				On_Error("Matchmaking timed out; try hosting a room or retrying");
				return(true);
			}
			return(false);
		}

		MatchStateType const & State(void) const {return(Current);}

	private:
		MatchStateType Current;
		uint64_t StartedAt = 0;
};

// -----------------------------------------------------------------------------
// Policy and Background Isolation Guards
// -----------------------------------------------------------------------------

inline bool Should_Start_Bridge(bool bridge_installed, bool background, DiscordPolicy::PlanType const & plan)
{
	return(bridge_installed && !background && plan.Status);
}

inline bool Can_Matchmake(bool bridge_installed, bool background, DiscordPolicy::PlanType const & plan, AuthStateType const & auth)
{
	return(Should_Start_Bridge(bridge_installed, background, plan) && auth.Status == AuthStateType::Ready && auth.Connected);
}

/// <summary>
/// Whether a CONNECT request should start a new sign-in: not while signed in, and not while the
/// bridge is still restoring the saved session, which a new sign-in would throw away.
/// </summary>
inline bool Auth_Connect_Needed(AuthStateType const & auth)
{
	if (auth.Connected && auth.Status == AuthStateType::Ready) return(false);
	if (auth.BridgeReady && (auth.Status == AuthStateType::Refreshing || auth.Status == AuthStateType::Connecting ||
		auth.Status == AuthStateType::Authorizing)) {
		return(false);
	}
	return(true);
}

inline char const * Auth_Status_Name(AuthStateType::StatusType status)
{
	switch (status) {
		case AuthStateType::Disconnected: return("disconnected");
		case AuthStateType::Refreshing: return("refreshing");
		case AuthStateType::Authorizing: return("authorizing");
		case AuthStateType::Connecting: return("connecting");
		case AuthStateType::Ready: return("ready");
		case AuthStateType::Error: return("error");
	}
	return("unknown");
}

// -----------------------------------------------------------------------------
// Command Builders (UTF-8 JSON lines for discord-bridge.exe stdin)
// -----------------------------------------------------------------------------

inline std::string Cmd_Presence(
	std::string_view details,
	std::string_view state,
	long long started,
	std::string_view party_id,
	int party_size,
	int party_max,
	std::string_view join_secret)
{
	std::string out = "{\"cmd\":\"presence\"";
	out += ",\"details\":" + Json_Quote(details);
	out += ",\"state\":" + Json_Quote(state);
	if (started > 0) {
		out += ",\"start_ts\":" + std::to_string(started);
	}
	if (!party_id.empty() && party_max > 0) {
		out += ",\"party_id\":" + Json_Quote(party_id);
		out += ",\"party_size\":" + std::to_string(party_size < 1 ? 1 : party_size);
		out += ",\"party_max\":" + std::to_string(party_max);
	}
	if (!join_secret.empty()) {
		out += ",\"join_secret\":" + Json_Quote(join_secret);
	}
	out += ",\"large_image\":\"tiberian_sun\"";
	out += ",\"large_text\":\"Command & Conquer: Tiberian Sun\"";
	out += "}\n";
	return(out);
}

inline std::string Cmd_Clear_Presence(void) {return("{\"cmd\":\"clear_presence\"}\n");}
inline std::string Cmd_Auth_Connect(void) {return("{\"cmd\":\"auth_connect\"}\n");}
inline std::string Cmd_Auth_Disconnect(void) {return("{\"cmd\":\"auth_disconnect\"}\n");}
inline std::string Cmd_Refresh_Relationships(void) {return("{\"cmd\":\"refresh_relationships\"}\n");}
inline std::string Cmd_Matchmake_Stop(void) {return("{\"cmd\":\"matchmake_stop\"}\n");}
inline std::string Cmd_Room_Lobby_Leave(void) {return("{\"cmd\":\"room_lobby_leave\"}\n");}
inline std::string Cmd_Shutdown(void) {return("{\"cmd\":\"shutdown\"}\n");}

inline std::string Cmd_Reply_Join(std::string_view user_id, bool allow)
{
	return("{\"cmd\":\"reply_join\",\"user_id\":" + Json_Quote(user_id) + ",\"allow\":" + (allow ? "true" : "false") + "}\n");
}

inline std::string Cmd_Send_Invite(std::string_view user_id, std::string_view content)
{
	return("{\"cmd\":\"send_invite\",\"user_id\":" + Json_Quote(user_id) + ",\"content\":" + Json_Quote(content) + "}\n");
}

inline std::string Cmd_Accept_Invite(std::string_view invite_key, std::string_view user_id)
{
	return("{\"cmd\":\"accept_invite\",\"invite_key\":" + Json_Quote(invite_key) + ",\"user_id\":" + Json_Quote(user_id) + "}\n");
}

inline std::string Cmd_Matchmake_Start(std::string_view bucket, unsigned host_wait_ms, std::string_view player_name)
{
	return(
		"{\"cmd\":\"matchmake_start\",\"secret\":" + Json_Quote(bucket) +
		",\"host_wait_ms\":" + std::to_string(host_wait_ms) +
		",\"member_meta\":{\"name\":" + Json_Quote(player_name) + "}}\n");
}

inline std::string Cmd_Matchmake_Publish(
	std::string_view bucket,
	std::string_view host_join_secret,
	std::string_view host_name,
	std::string_view map_name)
{
	return(
		"{\"cmd\":\"matchmake_publish\",\"secret\":" + Json_Quote(bucket) +
		",\"host_join_secret\":" + Json_Quote(host_join_secret) +
		",\"host_name\":" + Json_Quote(host_name) +
		",\"map\":" + Json_Quote(map_name) + "}\n");
}

inline std::string Cmd_Room_Lobby_Sync(
	std::string_view secret,
	bool is_host,
	std::string_view room_name,
	std::string_view map_name,
	std::string_view mode_name,
	int players,
	int max_players,
	std::string_view player_name)
{
	return(
		"{\"cmd\":\"room_lobby_sync\",\"secret\":" + Json_Quote(secret) +
		",\"is_host\":" + (is_host ? "true" : "false") +
		",\"lobby_meta\":{\"room\":" + Json_Quote(room_name) +
		",\"map\":" + Json_Quote(map_name) +
		",\"mode\":" + Json_Quote(mode_name) +
		",\"players\":" + Json_Quote(std::to_string(players) + "/" + std::to_string(max_players)) + "}" +
		",\"member_meta\":{\"name\":" + Json_Quote(player_name) +
		",\"role\":" + Json_Quote(is_host ? "host" : "guest") + "}}\n");
}

inline std::string Cmd_Room_Lobby_Chat(std::string_view content)
{
	return("{\"cmd\":\"room_lobby_chat\",\"content\":" + Json_Quote(content) + "}\n");
}

} // namespace DiscordSocialLogic


namespace DiscordSocial
{

// True when Discord\discord-bridge.exe and discord_partner_sdk.dll are present on disk.
bool Bridge_Installed(void);

// Pumps stdio pipes and updates auth, friend list, invites, matchmaking, and room lobby state.
// Strictly a no-op when Spawner_Background() is true.
void Pump(void);
void Shutdown(void);

// Rich Presence routed through discord-bridge.exe when Bridge_Installed() is true.
void Set_Presence(char const * details, char const * state, long long started, DiscordJoin::PartyType const & party, bool invites_enabled);
void Clear_Presence(void);

// Join and join-request events piped into DiscordJoin::JoinMachine / RequestBook.
bool Poll_Join_Events(std::vector<DiscordJoin::EventType> & out_events);
void Reply_Join(std::string const & user_id, bool accept);

// OAuth2 account authentication (Options -> Interface -> DISCORD).
void Auth_Connect(void);
void Auth_Provisional(int external_auth_type = 0, std::string const & external_auth_token = std::string());
void Auth_Disconnect(void);
DiscordSocialLogic::AuthStateType const & Auth_State(void);
std::string const & Last_Notice(void);
bool Consume_Auth_Dirty(void);

// Friends list & invites (CnCNet rooms).
std::vector<DiscordSocialLogic::FriendInfoType> const & Friends(void);
void Refresh_Relationships(void);
void Send_Invite(std::string const & user_id, std::string const & content);
bool Consume_Friends_Dirty(void);

// Incoming Social SDK activity invites (when a friend sends a direct room invite).
bool Poll_Incoming_Invite(DiscordSocialLogic::ActivityInviteInfoType & out_invite);
void Accept_Incoming_Invite(std::string const & invite_key, std::string const & user_id);

// Deterministic matchmaking via TSMM1-<build>-<rules> Social SDK lobby.
void Matchmake_Start(std::string const & bucket, std::string const & player_name, unsigned host_wait_ms = 4500);
void Matchmake_Publish(std::string const & bucket, std::string const & host_join_secret, std::string const & host_name, std::string const & map_name);
void Matchmake_Stop(void);
DiscordSocialLogic::MatchStateType const & Match_State(void);
bool Consume_Match_Dirty(void);

// Synchronize active CnCNet room with a Discord Social SDK lobby.
void Room_Lobby_Sync(
	std::string const & secret,
	bool is_host,
	std::string const & room_name,
	std::string const & map_name,
	std::string const & mode_name,
	int players,
	int max_players,
	std::string const & player_name);
void Room_Lobby_Leave(void);
void Room_Lobby_Send_Chat(std::string const & content);
bool Poll_Room_Lobby_Chat(DiscordSocialLogic::RoomLobbyChatType & out_chat);
int Room_Lobby_Member_Count(void);

} // namespace DiscordSocial
