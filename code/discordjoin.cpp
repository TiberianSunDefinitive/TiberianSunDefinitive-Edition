/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "discordjoin.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace DiscordJoin {

namespace {

char const HEX[] = "0123456789abcdef";

void Put_Hex(std::string & out, uint8_t const * bytes, size_t count)
{
	for (size_t at = 0; at < count; at++) {
		out.push_back(HEX[bytes[at] >> 4]);
		out.push_back(HEX[bytes[at] & 15]);
	}
}

void Put_Hex32(std::string & out, uint32_t value)
{
	for (int shift = 28; shift >= 0; shift -= 4) {
		out.push_back(HEX[(value >> shift) & 15]);
	}
}

bool Read_Hex(std::string_view text, uint8_t * out, size_t count)
{
	if (text.size() != count * 2) return(false);
	for (size_t at = 0; at < count; at++) {
		int value = 0;
		for (int half = 0; half < 2; half++) {
			char c = text[at * 2 + half];
			int digit = (c >= '0' && c <= '9') ? c - '0' : ((c >= 'a' && c <= 'f') ? c - 'a' + 10 : -1);
			if (digit < 0) return(false);
			value = value * 16 + digit;
		}
		out[at] = (uint8_t)value;
	}
	return(true);
}

uint64_t Hash64(TokenType const & token, uint64_t seed)
{
	uint64_t hash = 1469598103934665603ull ^ seed;
	for (uint8_t byte : token.Bytes) {
		hash ^= byte;
		hash *= 1099511628211ull;
	}
	hash ^= hash >> 29;
	hash *= 0xBF58476D1CE4E5B9ull;
	hash ^= hash >> 32;
	return(hash);
}

bool All_Digits(std::string_view text, size_t most)
{
	if (text.empty() || text.size() > most) return(false);
	for (char c : text) {
		if (c < '0' || c > '9') return(false);
	}
	return(true);
}

// Printable text of at most the given bytes, cut on a character boundary.
std::string Clean_Text(std::string_view text, size_t most)
{
	std::string out;
	for (char c : text) {
		unsigned char u = (unsigned char)c;
		if (u < 32 || u == 127) continue;
		out.push_back(c);
	}
	if (out.size() > most) {
		size_t cut = most;
		while (cut > 0 && ((unsigned char)out[cut] & 0xC0) == 0x80) cut--;
		out.resize(cut);
	}
	return(out);
}

}


//---------------------------------------------------------------------------------------
// Secret
//---------------------------------------------------------------------------------------

bool TokenType::Is_Zero(void) const
{
	for (uint8_t byte : Bytes) {
		if (byte != 0) return(false);
	}
	return(true);
}


bool TokenType::operator == (TokenType const & other) const
{
	return(memcmp(Bytes, other.Bytes, sizeof(Bytes)) == 0);
}


TokenType Make_Token(std::function<uint32_t(void)> const & random)
{
	TokenType token;
	do {
		for (int word = 0; word < 4; word++) {
			uint32_t value = random();
			for (int k = 0; k < 4; k++) token.Bytes[word * 4 + k] = (uint8_t)(value >> (k * 8));
		}
	} while (token.Is_Zero());
	return(token);
}


std::string Format_Secret(SecretType const & secret)
{
	std::string out = "TSJ1";
	out.push_back(secret.Kind);
	out.push_back('-');
	Put_Hex(out, secret.Token.Bytes, 16);
	out.push_back('-');
	Put_Hex32(out, secret.Build);
	out.push_back('-');
	Put_Hex32(out, secret.Rules);
	return(out);
}


bool Parse_Secret(std::string_view text, SecretType & secret)
{
	if (text.size() != SECRET_LENGTH) return(false);
	if (text.substr(0, 4) != "TSJ1") return(false);
	char kind = text[4];
	if (kind != KIND_CNCNET && kind != KIND_LAN) return(false);
	if (text[5] != '-' || text[38] != '-' || text[47] != '-') return(false);
	SecretType parsed;
	parsed.Kind = kind;
	if (!Read_Hex(text.substr(6, 32), parsed.Token.Bytes, 16)) return(false);
	uint8_t build[4];
	uint8_t rules[4];
	if (!Read_Hex(text.substr(39, 8), build, 4) || !Read_Hex(text.substr(48, 8), rules, 4)) return(false);
	if (parsed.Token.Is_Zero()) return(false);
	parsed.Build = ((uint32_t)build[0] << 24) | ((uint32_t)build[1] << 16) | ((uint32_t)build[2] << 8) | build[3];
	parsed.Rules = ((uint32_t)rules[0] << 24) | ((uint32_t)rules[1] << 16) | ((uint32_t)rules[2] << 8) | rules[3];
	secret = parsed;
	return(true);
}


std::string Party_Id(TokenType const & token)
{
	std::string out = "tsp-";
	uint64_t a = Hash64(token, 0x5041525459ull);
	uint64_t b = Hash64(token, 0x4944ull);
	uint8_t bytes[8];
	for (int k = 0; k < 8; k++) bytes[k] = (uint8_t)(a >> (k * 8));
	Put_Hex(out, bytes, 8);
	for (int k = 0; k < 4; k++) bytes[k] = (uint8_t)(b >> (k * 8));
	Put_Hex(out, bytes, 4);
	return(out);
}


std::string Channel_Digits(TokenType const & token)
{
	return(std::to_string(1000000 + Hash64(token, 0x43484Eull) % 9000000ull));
}


//---------------------------------------------------------------------------------------
// Token table
//---------------------------------------------------------------------------------------

bool TokenTable::Open(char kind, std::function<uint32_t(void)> const & random, std::function<bool(std::string const &)> const & in_use, EntryType & entry)
{
	if (Entries.size() >= MAX_ENTRIES) return(false);
	for (int tries = 0; tries < 64; tries++) {
		EntryType fresh;
		fresh.Kind = kind;
		fresh.Token = Make_Token(random);
		fresh.Digits = Channel_Digits(fresh.Token);
		bool taken = in_use && in_use(fresh.Digits);
		for (EntryType const & have : Entries) {
			if (have.Digits == fresh.Digits || have.Token == fresh.Token) taken = true;
		}
		if (taken) continue;
		Entries.push_back(fresh);
		entry = fresh;
		return(true);
	}
	return(false);
}


void TokenTable::Bind_Channel(TokenType const & token, std::string const & channel)
{
	for (EntryType & entry : Entries) {
		if (entry.Token == token) entry.Channel = channel;
	}
}


TokenTable::EntryType const * TokenTable::Find(TokenType const & token) const
{
	for (EntryType const & entry : Entries) {
		if (entry.Token == token) return(&entry);
	}
	return(nullptr);
}


TokenTable::EntryType const * TokenTable::Find_Channel(std::string const & channel) const
{
	for (EntryType const & entry : Entries) {
		if (!entry.Channel.empty() && entry.Channel == channel) return(&entry);
	}
	return(nullptr);
}


void TokenTable::Close(TokenType const & token)
{
	Entries.erase(std::remove_if(Entries.begin(), Entries.end(), [&](EntryType const & entry) {return(entry.Token == token);}), Entries.end());
}


//---------------------------------------------------------------------------------------
// Join machine
//---------------------------------------------------------------------------------------

namespace {
uint64_t const EVENT_SPACING_MS = 2000;
uint64_t const OFFER_LIFE_MS = 120000;
uint64_t const OPENING_LIFE_MS = 90000;
uint64_t const SEARCH_LIFE_MS = 45000;	// A host repeats its advert every 30 seconds.
uint64_t const ASK_LIFE_MS = 120000;
}


void JoinMachine::Set_Local(uint32_t build, uint32_t rules)
{
	LocalBuild = build;
	LocalRules = rules;
}


void JoinMachine::Fail(std::string const & text)
{
	Current = JoinStage::Failed;
	Text = text;
}


bool JoinMachine::On_Join_Event(std::string_view secret, uint64_t now)
{
	if (HadEvent && now - LastEvent < EVENT_SPACING_MS) {
		DroppedCount++;
		return(false);
	}
	HadEvent = true;
	LastEvent = now;
	if (Current == JoinStage::Opening || Current == JoinStage::Searching || Current == JoinStage::Ask || Current == JoinStage::Joining) {
		DroppedCount++;
		return(false);
	}
	SecretType parsed;
	if (!Parse_Secret(secret, parsed)) {
		DroppedCount++;
		return(false);
	}
	Secret = parsed;
	Since = now;
	if (parsed.Build != LocalBuild) {
		Current = JoinStage::Refused;
		Text = "This invitation is for a different version of the game. Update to the same version as your friend, then try again.";
	} else if (parsed.Rules != LocalRules) {
		Current = JoinStage::Refused;
		Text = "This invitation is for a game with different rules files than yours. Both players need the same files.";
	} else {
		Current = JoinStage::Offer;
		Text = parsed.Kind == KIND_LAN ? "A friend invited you to a game on your local network." : "A friend invited you to a game on CnCNet.";
	}
	return(true);
}


void JoinMachine::Accept_Offer(uint64_t now)
{
	if (Current != JoinStage::Offer) return;
	Current = JoinStage::Opening;
	Since = now;
}


void JoinMachine::Lobby_Ready(char kind, bool online, bool in_room, uint64_t now)
{
	if (Current != JoinStage::Opening) return;
	if (kind != Secret.Kind) {
		Fail(Secret.Kind == KIND_LAN ? "That invitation is for a local network game. Open the local network lobby." : "That invitation is for a CnCNet game. Open the CnCNet lobby.");
		return;
	}
	if (in_room) {
		Fail("You are already in a room. Leave it first, then use the invitation again.");
		return;
	}
	if (online) {
		Current = JoinStage::Searching;
		Since = now;
	}
}


void JoinMachine::Room_Found(bool joinable, std::string const & why, uint64_t now)
{
	if (Current != JoinStage::Searching) return;
	if (joinable) {
		Current = JoinStage::Ask;
		Since = now;
	} else {
		Fail("The room cannot be joined: " + why);
	}
}


void JoinMachine::Confirm(void)
{
	if (Current == JoinStage::Ask) Current = JoinStage::Joining;
}


void JoinMachine::Joined(void)
{
	if (Current == JoinStage::Joining) {
		Current = JoinStage::None;
		Text.clear();
		Secret = SecretType();
	}
}


void JoinMachine::Cancel(void)
{
	Current = JoinStage::None;
	Text.clear();
	Secret = SecretType();
}


void JoinMachine::Tick(uint64_t now)
{
	uint64_t age = now - Since;
	switch (Current) {
		case JoinStage::Offer:
		case JoinStage::Refused:
			if (age > OFFER_LIFE_MS) Cancel();
			break;
		case JoinStage::Opening:
			if (age > OPENING_LIFE_MS) Fail("The lobby did not open in time.");
			break;
		case JoinStage::Searching:
			if (age > SEARCH_LIFE_MS) Fail("The room was not found. It may have closed, started, or moved.");
			break;
		case JoinStage::Ask:
			if (age > ASK_LIFE_MS) Cancel();
			break;
		default:
			break;
	}
}


//---------------------------------------------------------------------------------------
// Join requests
//---------------------------------------------------------------------------------------

bool RequestBook::Add(std::string_view user_id, std::string_view name, uint64_t now)
{
	Expire(now);
	if (!All_Digits(user_id, 20)) { DroppedCount++; return(false); }
	std::string id(user_id);
	for (RequestType const & have : Pending) {
		if (have.UserId == id) { DroppedCount++; return(false); }
	}
	for (auto const & entry : LastByUser) {
		if (entry.first == id && now - entry.second < 10000) { DroppedCount++; return(false); }
	}
	Recent.erase(std::remove_if(Recent.begin(), Recent.end(), [now](uint64_t at) {return(now - at >= 30000);}), Recent.end());
	if (Recent.size() >= 8 || Pending.size() >= MAX_PENDING) { DroppedCount++; return(false); }
	Recent.push_back(now);
	bool noted = false;
	for (auto & entry : LastByUser) {
		if (entry.first == id) { entry.second = now; noted = true; }
	}
	if (!noted) {
		if (LastByUser.size() >= 16) LastByUser.erase(LastByUser.begin());
		LastByUser.push_back({id, now});
	}
	RequestType request;
	request.UserId = id;
	request.Name = Clean_Text(name, 32);
	if (request.Name.empty()) request.Name = "A friend";
	request.At = now;
	Pending.push_back(request);
	return(true);
}


void RequestBook::Expire(uint64_t now)
{
	Pending.erase(std::remove_if(Pending.begin(), Pending.end(), [now](RequestType const & r) {return(now - r.At > 60000);}), Pending.end());
}


bool RequestBook::Front(RequestType & request) const
{
	if (Pending.empty()) return(false);
	request = Pending.front();
	return(true);
}


void RequestBook::Remove_Front(void)
{
	if (!Pending.empty()) Pending.erase(Pending.begin());
}


//---------------------------------------------------------------------------------------
// JSON and frames
//---------------------------------------------------------------------------------------

JsonValue const * JsonValue::Find(char const * key) const
{
	if (Type != Object) return(nullptr);
	for (auto const & member : Members) {
		if (member.first == key) return(&member.second);
	}
	return(nullptr);
}


namespace {

struct JsonParser
{
	std::string_view Text;
	size_t At = 0;
	int Nodes = 0;
	int MaxNodes = 128;
	size_t MaxString = 1024;

	static int const MAX_DEPTH = 6;

	void Skip(void)
	{
		while (At < Text.size() && (Text[At] == ' ' || Text[At] == '\t' || Text[At] == '\r' || Text[At] == '\n')) At++;
	}

	bool Lit(char const * word)
	{
		size_t n = strlen(word);
		if (Text.substr(At, n) != word) return(false);
		At += n;
		return(true);
	}

	static void Put_Utf8(std::string & out, unsigned code)
	{
		if (code < 0x80) out.push_back((char)code);
		else if (code < 0x800) {
			out.push_back((char)(0xC0 | (code >> 6)));
			out.push_back((char)(0x80 | (code & 0x3F)));
		} else {
			out.push_back((char)(0xE0 | (code >> 12)));
			out.push_back((char)(0x80 | ((code >> 6) & 0x3F)));
			out.push_back((char)(0x80 | (code & 0x3F)));
		}
	}

	bool String(std::string & out)
	{
		if (At >= Text.size() || Text[At] != '"') return(false);
		At++;
		out.clear();
		while (At < Text.size()) {
			char c = Text[At++];
			if (c == '"') return(true);
			if (out.size() > MaxString) return(false);
			if ((unsigned char)c < 32) return(false);
			if (c != '\\') { out.push_back(c); continue; }
			if (At >= Text.size()) return(false);
			char e = Text[At++];
			switch (e) {
				case '"': case '\\': case '/': out.push_back(e); break;
				case 'n': out.push_back('\n'); break;
				case 't': out.push_back('\t'); break;
				case 'r': out.push_back('\r'); break;
				case 'b': out.push_back('\b'); break;
				case 'f': out.push_back('\f'); break;
				case 'u': {
					if (At + 4 > Text.size()) return(false);
					unsigned code = 0;
					for (int k = 0; k < 4; k++) {
						char h = Text[At++];
						int d = (h >= '0' && h <= '9') ? h - '0' : ((h >= 'a' && h <= 'f') ? h - 'a' + 10 : ((h >= 'A' && h <= 'F') ? h - 'A' + 10 : -1));
						if (d < 0) return(false);
						code = code * 16 + (unsigned)d;
					}
					if (code >= 0xD800 && code <= 0xDFFF) code = '?';
					Put_Utf8(out, code);
					break;
				}
				default: return(false);
			}
		}
		return(false);
	}

	bool Value(JsonValue & out, int depth)
	{
		if (depth > MAX_DEPTH || ++Nodes > MaxNodes) return(false);
		Skip();
		if (At >= Text.size()) return(false);
		char c = Text[At];
		if (c == '"') {
			out.Type = JsonValue::String;
			return(String(out.Text));
		}
		if (c == '{') {
			out.Type = JsonValue::Object;
			At++;
			Skip();
			if (At < Text.size() && Text[At] == '}') { At++; return(true); }
			for (;;) {
				Skip();
				std::string key;
				if (!String(key)) return(false);
				Skip();
				if (At >= Text.size() || Text[At++] != ':') return(false);
				JsonValue member;
				if (!Value(member, depth + 1)) return(false);
				out.Members.push_back({key, std::move(member)});
				Skip();
				if (At >= Text.size()) return(false);
				char d = Text[At++];
				if (d == '}') return(true);
				if (d != ',') return(false);
			}
		}
		if (c == '[') {
			out.Type = JsonValue::Array;
			At++;
			Skip();
			if (At < Text.size() && Text[At] == ']') { At++; return(true); }
			for (;;) {
				JsonValue item;
				if (!Value(item, depth + 1)) return(false);
				out.Items.push_back(std::move(item));
				Skip();
				if (At >= Text.size()) return(false);
				char d = Text[At++];
				if (d == ']') return(true);
				if (d != ',') return(false);
			}
		}
		if (Lit("true")) { out.Type = JsonValue::Bool; out.Flag = true; return(true); }
		if (Lit("false")) { out.Type = JsonValue::Bool; return(true); }
		if (Lit("null")) { out.Type = JsonValue::Null; return(true); }
		size_t start = At;
		while (At < Text.size() && (strchr("+-.eE", Text[At]) != nullptr || (Text[At] >= '0' && Text[At] <= '9'))) At++;
		if (At == start || At - start > 32) return(false);
		out.Type = JsonValue::Number;
		out.Value = atof(std::string(Text.substr(start, At - start)).c_str());
		return(true);
	}
};

}


bool Parse_Json(std::string_view text, JsonValue & out)
{
	return(Parse_Json_Ex(text, out, MAX_FRAME_PAYLOAD, 128, 1024));
}


bool Parse_Json_Ex(std::string_view text, JsonValue & out, size_t max_bytes, int max_nodes, size_t max_string)
{
	if (text.size() > max_bytes) return(false);
	JsonParser parser;
	parser.Text = text;
	parser.MaxNodes = max_nodes;
	parser.MaxString = max_string;
	JsonValue value;
	if (!parser.Value(value, 0)) return(false);
	parser.Skip();
	if (parser.At != text.size()) return(false);
	out = std::move(value);
	return(true);
}


std::string Json_Escape(std::string_view text)
{
	std::string out;
	for (char ch : text) {
		switch (ch) {
			case '"': out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\n': out += "\\n"; break;
			default:
				if ((unsigned char)ch < 32) continue;
				out.push_back(ch);
		}
	}
	return(out);
}


void FrameReader::Feed(char const * data, size_t size)
{
	if (Bad) return;
	if (Buffer.size() + size > 2 * (MAX_FRAME_PAYLOAD + 8)) {
		Bad = true;
		return;
	}
	Buffer.append(data, size);
}


bool FrameReader::Next(uint32_t & op, std::string & payload)
{
	if (Bad || Buffer.size() < 8) return(false);
	uint32_t header[2];
	memcpy(header, Buffer.data(), 8);
	if (header[0] > OP_PONG || header[1] > MAX_FRAME_PAYLOAD) {
		Bad = true;
		return(false);
	}
	if (Buffer.size() < 8 + (size_t)header[1]) return(false);
	op = header[0];
	payload.assign(Buffer, 8, header[1]);
	Buffer.erase(0, 8 + (size_t)header[1]);
	return(true);
}


std::string Frame_Encode(uint32_t op, std::string_view json)
{
	std::string frame(8, '\0');
	uint32_t header[2] = {op, (uint32_t)json.size()};
	memcpy(&frame[0], header, 8);
	frame.append(json);
	return(frame);
}


EventType Parse_Event(std::string_view payload)
{
	EventType event;
	JsonValue root;
	if (!Parse_Json(payload, root) || root.Type != JsonValue::Object) return(event);
	JsonValue const * evt = root.Find("evt");
	if (evt == nullptr || evt->Type != JsonValue::String) return(event);
	JsonValue const * data = root.Find("data");
	if (evt->Text == "READY") {
		event.Kind = EventType::Ready;
	} else if (evt->Text == "ERROR") {
		event.Kind = EventType::Error;
		if (data != nullptr && data->Type == JsonValue::Object) {
			JsonValue const * code = data->Find("code");
			if (code != nullptr && code->Type == JsonValue::Number) {
				event.ErrorCode = (int)code->Value;
			}
			JsonValue const * msg = data->Find("message");
			if (msg != nullptr && msg->Type == JsonValue::String) {
				event.ErrorMessage = Clean_Text(msg->Text, 128);
			}
		}
	} else if (evt->Text == "ACTIVITY_JOIN") {
		JsonValue const * secret = data != nullptr ? data->Find("secret") : nullptr;
		if (secret != nullptr && secret->Type == JsonValue::String && secret->Text.size() >= 2 && secret->Text.size() <= 128) {
			event.Kind = EventType::Join;
			event.Secret = secret->Text;
		}
	} else if (evt->Text == "ACTIVITY_JOIN_REQUEST") {
		JsonValue const * user = data != nullptr ? data->Find("user") : nullptr;
		JsonValue const * id = user != nullptr ? user->Find("id") : nullptr;
		JsonValue const * name = user != nullptr ? user->Find("username") : nullptr;
		if (id != nullptr && id->Type == JsonValue::String && All_Digits(id->Text, 20)) {
			event.Kind = EventType::JoinRequest;
			event.UserId = id->Text;
			if (name != nullptr && name->Type == JsonValue::String) event.UserName = Clean_Text(name->Text, 32);
		}
	}
	return(event);
}


std::string Party_Json(PartyType const & party)
{
	if (!party.Active || party.Id.size() < 2 || party.Id.size() > 128) return(std::string());
	for (char c : party.Id) {
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-')) return(std::string());
	}
	if (party.Size < 1 || party.Max < party.Size || party.Max > 16) return(std::string());
	SecretType check;
	if (!party.Secret.empty() && !Parse_Secret(party.Secret, check)) return(std::string());
	std::string out = ",\"party\":{\"id\":\"" + party.Id + "\",\"size\":[" + std::to_string(party.Size) + "," + std::to_string(party.Max) + "]}";
	if (!party.Secret.empty() && party.Size < party.Max) out += ",\"secrets\":{\"join\":\"" + party.Secret + "\"}";
	return(out);
}


std::string Activity_Json(bool show, std::string_view details, std::string_view state, long long started, PartyType const & party)
{
	if (!show) return("null");
	std::string out = "{\"details\":\"" + Json_Escape(details) + "\"";
	if (!state.empty()) out += ",\"state\":\"" + Json_Escape(state) + "\"";
	if (started > 0) out += ",\"timestamps\":{\"start\":" + std::to_string(started) + "}";
	out += Party_Json(party);
	out += "}";
	return(out);
}


std::string Handshake_Json(std::string_view app_id)
{
	return("{\"v\":1,\"client_id\":\"" + Json_Escape(app_id) + "\"}");
}


std::string Subscribe_Json(char const * event, int nonce)
{
	return(std::string("{\"cmd\":\"SUBSCRIBE\",\"evt\":\"") + event + "\",\"args\":{},\"nonce\":\"" + std::to_string(nonce) + "\"}");
}


std::string Set_Activity_Json(unsigned pid, std::string_view activity, int nonce)
{
	return("{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" + std::to_string(pid) + ",\"activity\":" + std::string(activity) + "},\"nonce\":\"" + std::to_string(nonce) + "\"}");
}


std::string Reply_Json(bool accept, std::string_view user_id, int nonce)
{
	return(std::string("{\"cmd\":\"") + (accept ? "SEND_ACTIVITY_JOIN_INVITE" : "CLOSE_ACTIVITY_JOIN_REQUEST") + "\",\"args\":{\"user_id\":\"" + Json_Escape(user_id) + "\"},\"nonce\":\"" + std::to_string(nonce) + "\"}");
}


//---------------------------------------------------------------------------------------
// Link
//---------------------------------------------------------------------------------------

bool Link::Send(uint32_t op, std::string const & json)
{
	std::string frame = Frame_Encode(op, json);
	if (!Pipe.Write(frame.data(), frame.size())) {
		Close();
		return(false);
	}
	return(true);
}


bool Link::Connect(std::string_view app_id, bool invites)
{
	Reader = FrameReader();
	ReadyFlag = false;
	Invites = invites;
	if (!Pipe.Open()) return(false);
	return(Send(OP_HANDSHAKE, Handshake_Json(app_id)));
}


void Link::Subscribe(void)
{
	if (!Invites) return;
	Send(OP_FRAME, Subscribe_Json("ACTIVITY_JOIN", ++Nonce));
	Send(OP_FRAME, Subscribe_Json("ACTIVITY_JOIN_REQUEST", ++Nonce));
}


void Link::Assume_Ready(void)
{
	if (!ReadyFlag && Pipe.Is_Open()) {
		ReadyFlag = true;
		Subscribe();
	}
}


void Link::Poll(std::vector<EventType> & events)
{
	if (!Pipe.Is_Open()) return;
	char buffer[1024];
	for (int reads = 0; reads < 8; reads++) {
		int got = Pipe.Read(buffer, sizeof(buffer));
		if (got < 0) { Close(); return; }
		if (got == 0) break;
		Reader.Feed(buffer, (size_t)got);
		if (Reader.Broken()) { Close(); return; }
	}
	uint32_t op = 0;
	std::string payload;
	for (int frames = 0; frames < 16 && Reader.Next(op, payload); frames++) {
		if (op == OP_CLOSE) { Close(); return; }
		if (op == OP_PING) {
			Send(OP_PONG, payload);
			continue;
		}
		if (op != OP_FRAME) continue;
		EventType event = Parse_Event(payload);
		if (event.Kind == EventType::None) continue;
		if (event.Kind == EventType::Ready && !ReadyFlag) {
			ReadyFlag = true;
			Subscribe();
		}
		if (events.size() < 32) events.push_back(std::move(event));
	}
	if (Reader.Broken()) Close();
}


bool Link::Set_Activity(unsigned pid, std::string_view activity)
{
	if (!Pipe.Is_Open()) return(false);
	return(Send(OP_FRAME, Set_Activity_Json(pid, activity, ++Nonce)));
}


bool Link::Reply(bool accept, std::string_view user_id)
{
	if (!Pipe.Is_Open() || !All_Digits(user_id, 20)) return(false);
	return(Send(OP_FRAME, Reply_Json(accept, user_id, ++Nonce)));
}


void Link::Close(void)
{
	Pipe.Close();
	ReadyFlag = false;
}

}
