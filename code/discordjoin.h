/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// CnCNet rooms and Epic Private Play have separate, versioned invitation formats.
// Nothing here touches Windows, the network or the shell.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace DiscordJoin {

//---------------------------------------------------------------------------------------
// The join secret
//---------------------------------------------------------------------------------------

char const KIND_CNCNET = 'C';
char const KIND_LAN = 'L';

// "TSJ1", the kind, a 128 bit room token, the build id and the rules digest: "TSJ1C-" then 32,
// 8 and 8 lower case hex digits, each part after a dash. Discord takes 2 to 128 characters.
size_t const SECRET_LENGTH = 56;

struct TokenType
{
	uint8_t Bytes[16] = {};

	bool Is_Zero(void) const;
	bool operator == (TokenType const & other) const;
};

struct SecretType
{
	char Kind = KIND_CNCNET;
	TokenType Token;
	uint32_t Build = 0;
	uint32_t Rules = 0;
};

// A fresh token from the supplied source of random numbers, never all zero.
TokenType Make_Token(std::function<uint32_t(void)> const & random);

std::string Format_Secret(SecretType const & secret);

// True only for a text of exactly the format above: no other length, case, kind or digit.
bool Parse_Secret(std::string_view text, SecretType & secret);

// What a room shows Discord as its party. Both are one way from the token: they hold no part
// that could be turned back into it.
std::string Party_Id(TokenType const & token);

// The seven digits a room's channel name ends in. The room is found in its own lobby by this
// number, so the secret names no host and no channel.
std::string Channel_Digits(TokenType const & token);


//---------------------------------------------------------------------------------------
// The host's room tokens
//---------------------------------------------------------------------------------------

// Held on the host's machine only. A token means nothing to anyone else until it is matched to a
// room in the lobby the room lives in.
class TokenTable
{
	public:
		struct EntryType
		{
			TokenType Token;
			char Kind = KIND_CNCNET;
			std::string Digits;
			std::string Channel;
		};

		static size_t const MAX_ENTRIES = 4;

		// Makes a token whose channel digits are not in use. False when the table is full.
		bool Open(char kind, std::function<uint32_t(void)> const & random, std::function<bool(std::string const &)> const & in_use, EntryType & entry);
		void Bind_Channel(TokenType const & token, std::string const & channel);
		EntryType const * Find(TokenType const & token) const;
		EntryType const * Find_Channel(std::string const & channel) const;
		void Close(TokenType const & token);
		void Clear(void) {Entries.clear();}
		size_t Count(void) const {return(Entries.size());}

	private:
		std::vector<EntryType> Entries;
};


//---------------------------------------------------------------------------------------
// The player joining a room
//---------------------------------------------------------------------------------------

enum class JoinStage {None, Invitation, Resolving, Offer, Refused, Opening};

class JoinMachine
{
	public:
		void Set_Local(uint32_t build, uint32_t rules);

		// The Social SDK sends an invitation first and returns the ticket after the player accepts.
		bool On_Invitation(std::string_view key, std::string_view user, std::string_view party, uint64_t now);
		bool Request_Secret(uint64_t now);
		std::string const & Invite_Key(void) const {return(Key);}
		std::string const & User_Id(void) const {return(User);}

		bool Is_CnCNet(void) const {return(Party.starts_with("tsc-"));}
		std::string const & Party_Id(void) const {return(Party);}
		bool On_Join_Event(std::string_view secret, uint64_t now, std::string_view party = {});
		bool Accept_Offer(uint64_t now);
		std::string Take_Private_Invite(uint64_t now);
		std::string Take_CnCNet_Invite(uint64_t now);
		void Cancel(void);
		void Tick(uint64_t now);

		JoinStage Stage(void) const {return(Current);}
		std::string const & Message(void) const {return(Text);}
		unsigned Dropped(void) const {return(DroppedCount);}

	private:
		JoinStage Current = JoinStage::None;
		std::string Key;
		std::string User;
		std::string Party;
		std::string Ticket;
		std::string Text;
		uint32_t LocalBuild = 0;
		uint32_t LocalRules = 0;
		uint64_t LastEvent = 0;
		bool HadEvent = false;
		uint64_t Since = 0;
		unsigned DroppedCount = 0;
};


//---------------------------------------------------------------------------------------
// The host's join requests
//---------------------------------------------------------------------------------------

class RequestBook
{
	public:
		struct RequestType
		{
			std::string UserId;
			std::string Name;
			std::string InviteKey;
			uint64_t At = 0;
		};

		static size_t const MAX_PENDING = 4;

		// Takes a request from the pipe if it is well formed and within the rate limits: one per
		// user at a time and ten seconds apart, eight in thirty seconds from everyone, four waiting.
		bool Add(std::string_view user_id, std::string_view name, uint64_t now, std::string_view invite_key = {});
		void Expire(uint64_t now);
		bool Front(RequestType & request) const;
		void Remove_Front(void);
		void Clear(void) {Pending.clear();}
		size_t Count(void) const {return(Pending.size());}
		unsigned Dropped(void) const {return(DroppedCount);}

	private:
		std::vector<RequestType> Pending;
		std::vector<uint64_t> Recent;
		std::vector<std::pair<std::string, uint64_t>> LastByUser;
		unsigned DroppedCount = 0;
};


//---------------------------------------------------------------------------------------
// The Discord pipe protocol
//---------------------------------------------------------------------------------------

// A small parsed document, with limits on depth, size and count.
struct JsonValue
{
	enum TypeType {Null, Bool, Number, String, Array, Object} Type = Null;
	std::string Text;
	double Value = 0.0;
	bool Flag = false;
	std::vector<std::pair<std::string, JsonValue>> Members;
	std::vector<JsonValue> Items;

	JsonValue const * Find(char const * key) const;
};

size_t const MAX_FRAME_PAYLOAD = 16384;

bool Parse_Json(std::string_view text, JsonValue & out);
bool Parse_Json_Ex(std::string_view text, JsonValue & out, size_t max_bytes, int max_nodes, size_t max_string = 2048);
std::string Json_Escape(std::string_view text);

// Collects the bytes read from the pipe into frames: eight bytes of operation and length, then the
// text. A length over the limit or an unknown operation breaks the reader for good.
class FrameReader
{
	public:
		void Feed(char const * data, size_t size);
		bool Next(uint32_t & op, std::string & payload);
		bool Broken(void) const {return(Bad);}

	private:
		std::string Buffer;
		bool Bad = false;
};

std::string Frame_Encode(uint32_t op, std::string_view json);

enum {
	OP_HANDSHAKE = 0,
	OP_FRAME = 1,
	OP_CLOSE = 2,
	OP_PING = 3,
	OP_PONG = 4,
};

struct EventType
{
	enum KindType {None, Ready, Join, JoinRequest, Invitation, Withdrawn, Error} Kind = None;
	std::string InviteKey;
	std::string PartyId;
	std::string Secret;
	std::string UserId;
	std::string UserName;
	int ErrorCode = 0;
	std::string ErrorMessage;
};

// Reads one frame's text. Anything not understood, or over a limit, is None.
EventType Parse_Event(std::string_view payload);

struct PartyType
{
	bool Active = false;
	std::string Id;
	int Size = 0;
	int Max = 0;
	std::string Secret;
};

PartyType Private_Party(std::string_view ticket, uint32_t build, uint32_t rules);
bool Valid_Private_Party(PartyType const & party);
bool Valid_Social_Party(PartyType const & party);

std::string Party_Json(PartyType const & party);

// The activity itself, or "null" to take it down.
std::string Activity_Json(bool show, std::string_view details, std::string_view state, long long started, PartyType const & party);

std::string Handshake_Json(std::string_view app_id);
std::string Subscribe_Json(char const * event, int nonce);
std::string Set_Activity_Json(unsigned pid, std::string_view activity, int nonce);
std::string Reply_Json(bool accept, std::string_view user_id, int nonce);

// Where the bytes go: the Windows pipe in the game, a scripted one in the tests.
class Transport
{
	public:
		virtual ~Transport(void) {}
		virtual bool Open(void) = 0;
		virtual bool Write(void const * data, size_t size) = 0;
		virtual int Read(void * data, size_t capacity) = 0;		// Bytes read, 0 for none yet, below 0 once closed.
		virtual void Close(void) = 0;
		virtual bool Is_Open(void) const = 0;
};

// One connection to Discord over a transport: the handshake, the subscriptions to join events
// once Discord says it is ready, answers to pings, and the events that arrive.
class Link
{
	public:
		explicit Link(Transport & transport) : Pipe(transport) {}

		bool Connect(std::string_view app_id, bool invites);
		void Poll(std::vector<EventType> & events);
		bool Set_Activity(unsigned pid, std::string_view activity);
		bool Reply(bool accept, std::string_view user_id);
		void Close(void);

		bool Is_Open(void) const {return(Pipe.Is_Open());}
		bool Is_Ready(void) const {return(ReadyFlag);}
		bool Wants_Invites(void) const {return(Invites);}
		// Discord has not said ready: it is treated as ready after this many polls.
		void Assume_Ready(void);

	private:
		bool Send(uint32_t op, std::string const & json);
		void Subscribe(void);

		Transport & Pipe;
		FrameReader Reader;
		bool ReadyFlag = false;
		bool Invites = false;
		int Nonce = 0;
};

}
