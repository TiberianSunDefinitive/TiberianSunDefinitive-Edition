/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Sealed notes over public Nostr servers: signed events, a bounded reader for what the servers
// answer, and the carrier that keeps up to five servers in use at once. No socket, clock or random
// source of its own. A server and everyone who writes to it are strangers: a delivered note only
// proves which throwaway key signed it.

#pragma once

#include "p2ptypes.h"

#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace P2P {

using SignatureType = std::array<std::uint8_t, 64>;

//---------------------------------------------------------------------------------------
// Signatures and text
//---------------------------------------------------------------------------------------

std::optional<KeyType> Sha256(ViewType data);

// BIP-340. The first two fail for a secret that is no valid key.
std::optional<KeyType> Signing_Public_Key(KeyType const & secret);
std::optional<SignatureType> Sign_Hash(KeyType const & secret, KeyType const & hash, KeyType const & fresh_random);
bool Verify_Signature(KeyType const & signer, ViewType message, SignatureType const & signature);

std::string Hex_Encode(ViewType data);
std::string Base64_Encode_Text(ViewType data);
std::optional<BytesType> Base64_Decode_Text(std::string_view text);		// Only the one canonical spelling.


//---------------------------------------------------------------------------------------
// Messages
//---------------------------------------------------------------------------------------

// The only form of event sent or taken: one tag "x" with 64 lower case hex digits, base64 content.
struct NoteEventType
{
	KeyType Id{};
	KeyType Sender{};
	std::int64_t CreatedAt = 0;		// Seconds since 1970, UTC.
	int Kind = 0;
	std::string Tag;
	std::string Content;
	SignatureType Signature{};
};

std::optional<KeyType> Event_Id(NoteEventType const & event);
bool Check_Event(NoteEventType const & event);		// The id and the signature are right.

std::string Format_Event(NoteEventType const & event);
std::string Format_Request(std::string const & subscription, int kind, std::vector<std::string> const & tags);
std::string Format_Close(std::string const & subscription);

enum class RefusalType {
	NONE,
	RATE_LIMITED,
	BLOCKED,
	RESTRICTED,
	AUTH_REQUIRED,
	POW,
	BANNED,
	OTHER,
	UNREACHABLE,
	NO_ANSWER,
	FORGED,			// It passed on events whose id or signature is wrong.
};

struct ServerMessageType
{
	enum KindType {EVENT, OK, EOSE, CLOSED, NOTICE, AUTH} Kind = NOTICE;
	std::string Subscription;			// EVENT, EOSE and CLOSED.
	bool IsAccepted = false;			// OK.
	RefusalType Why = RefusalType::NONE;	// OK, CLOSED and NOTICE.
	NoteEventType Event;				// EVENT; not yet checked.
};

std::size_t const MAX_SERVER_MESSAGE = 4096;

// Nothing for anything malformed, unknown, over a limit, or an event of another form.
std::optional<ServerMessageType> Parse_Server_Message(std::string_view text);


//---------------------------------------------------------------------------------------
// The carrier
//---------------------------------------------------------------------------------------

// One connection. No call blocks, and destroying it closes the connection.
class WebSocketInterface
{
	public:
		enum class StateType {CONNECTING, OPEN, CLOSED};

		virtual ~WebSocketInterface(void) = default;
		virtual StateType State(void) = 0;
		virtual std::int64_t Server_Seconds(void) const = 0;	// The Date header of the opening reply, or 0.
		virtual bool Send(std::string text) = 0;
		virtual bool Receive(std::string & text) = 0;			// One whole message, or false for none yet.
};

using WebSocketMakerType = std::function<std::unique_ptr<WebSocketInterface>(std::string const & url)>;

struct NoteServerType
{
	std::uint8_t Id = 0;
	std::uint8_t Operator = 0;
	std::string Url;
};

struct NoteType
{
	KeyType Sender{};
	std::string Tag;
	BytesType Bytes;
};

struct NoteServerReportType
{
	std::uint8_t Id = 0;
	bool IsWorking = false;
	RefusalType Why = RefusalType::NONE;
	TimeType RoundTrip = 0;		// Of the test note.
};

class NoteCarrierClass
{
	public:
		static constexpr std::size_t MAX_SERVERS = 5;
		static constexpr std::size_t MAX_NOTE = 1100;
		static constexpr std::size_t MAX_TAGS = 32;
		static constexpr std::size_t MAX_QUEUE = 16;

		using DeliverType = std::function<void(NoteType const &)>;

		// Makes a throwaway signing key. The deliver function may call Post and Listen only.
		NoteCarrierClass(WebSocketMakerType maker, RandomType random, int kind, DeliverType deliver);
		~NoteCarrierClass(void);
		NoteCarrierClass(NoteCarrierClass const &) = delete;
		NoteCarrierClass & operator = (NoteCarrierClass const &) = delete;

		// Tries the list in random order, a note to itself through each server, until five servers of
		// different operators have passed. Notes posted meanwhile wait.
		void Choose(std::vector<NoteServerType> list);

		// Uses the first five of the list without a test, as the invite names them.
		void Use(std::vector<NoteServerType> list);

		void Listen(std::vector<std::string> tags);

		// One a second is sent, to every server that works at that moment. It is not repeated. False if
		// the note or tag has the wrong size or the queue is full.
		bool Post(std::string const & tag, ViewType note);

		void Tick(TimeType now);

		bool Is_Choosing(void) const {return(IsChoosing);}
		KeyType const & Sender_Key(void) const {return(PublicKey);}
		std::vector<NoteServerReportType> Report(void) const;	// The servers in use, then those that failed the test.

		// Seconds since 1970 by the clocks of the servers, 0 while none is known.
		std::int64_t Server_Time(TimeType now) const;

	private:
		// Allows a burst, then one per interval.
		struct BudgetType
		{
			TimeType Next = 0;

			bool Take(TimeType now, TimeType interval, TimeType burst);
		};

		struct LinkType
		{
			NoteServerType Server;
			std::unique_ptr<WebSocketInterface> Socket;
			bool IsOpen = false;
			bool IsTesting = false;
			bool IsDropped = false;
			bool HasEose = false;
			RefusalType Why = RefusalType::NONE;
			std::optional<TimeType> Started;		// When the test began.
			TimeType Since = 0;						// Start of the connection attempt, then of the connection.
			TimeType RetryAt = 0;
			TimeType Pause = 0;
			TimeType NextAsk = 0;
			TimeType AnswerBy = 0;
			TimeType QuietUntil = 0;
			TimeType QuietPause = 0;
			std::optional<std::int64_t> Clock;		// Server milliseconds minus ours.
			std::string Name;						// Of its subscriptions, with a letter behind it.
			std::string Subscription;				// The one that is open.
			std::string TestTag;
			std::optional<KeyType> TestId;
			TimeType TestSent = 0;
			TimeType RoundTrip = 0;
			int Strikes = 0;
			int Forged = 0;
			std::map<std::string, BudgetType> Budgets;	// One per tag, so that a flood on one tag starves no other.
		};

		struct QueuedType
		{
			std::string Tag;
			std::string Content;
		};

		struct SenderType
		{
			KeyType Key{};
			TimeType Last = 0;
			BudgetType Budget;
		};

		LinkType Make_Link(NoteServerType server, bool is_testing);
		void Fill_Links(void);
		void Tick_Link(LinkType & link, TimeType now);
		void Ask(LinkType & link, TimeType now);
		void Send_Test(LinkType & link, TimeType now);
		void Send_Next(TimeType now);
		void Handle(LinkType & link, ServerMessageType const & message, TimeType now);
		void Take_Event(LinkType & link, NoteEventType const & event, TimeType now);
		void Refuse(LinkType & link, RefusalType why, TimeType now);
		void Lose(LinkType & link, TimeType now);
		void Drop(LinkType & link, RefusalType why);
		std::optional<NoteEventType> Make_Event(LinkType const & link, std::string const & tag, std::string const & content, TimeType now) const;
		std::int64_t Link_Time(LinkType const & link, TimeType now) const;
		std::string Wrap(ViewType note) const;
		std::string Random_Hex(std::size_t size) const;

		WebSocketMakerType Maker;
		RandomType Random;
		int Kind;
		DeliverType Deliver;
		KeyType Secret{};
		KeyType PublicKey{};
		std::vector<LinkType> Links;
		std::vector<NoteServerType> Candidates;
		std::vector<NoteServerReportType> Failed;
		std::vector<std::string> Tags;
		std::deque<QueuedType> Queue;
		std::deque<std::pair<KeyType, TimeType>> Seen;
		std::vector<SenderType> Senders;
		std::optional<TimeType> UsedAt;
		TimeType NextPost = 0;
		bool IsChoosing = false;
};

}
