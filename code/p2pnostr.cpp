/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "p2pnostr.h"
#include "discordjoin.h"

#include <algorithm>

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <secp256k1_schnorrsig.h>

#pragma comment(lib, "bcrypt.lib")

namespace P2P {

namespace {

TimeType const SECOND = 1000;
TimeType const CONNECT_TIME = 10 * SECOND;
TimeType const TEST_TIME = 10 * SECOND;			// The whole test of one server.
TimeType const ANSWER_TIME = 15 * SECOND;
TimeType const SIGN_OF_LIFE = 30 * SECOND;
TimeType const SETTLE_TIME = 3 * SECOND;
TimeType const FIRST_PAUSE = 1 * SECOND;
TimeType const LONGEST_PAUSE = 60 * SECOND;
TimeType const FIRST_QUIET = 10 * SECOND;
TimeType const LONGEST_QUIET = 120 * SECOND;
TimeType const POST_INTERVAL = 1 * SECOND;

// The usual server passes an unstored note on for five minutes, so nothing older is taken and
// everything taken is remembered for longer than that.
TimeType const OLDEST_NOTE = 300 * SECOND;
TimeType const NEWEST_NOTE = 60 * SECOND;
TimeType const SEEN_TIME = OLDEST_NOTE + NEWEST_NOTE + 60 * SECOND;
std::size_t const MAX_SEEN = 2048;

std::size_t const MAX_SENDERS = 256;
TimeType const SENDER_INTERVAL = 1 * SECOND;
TimeType const SENDER_BURST = 20;
TimeType const SERVER_INTERVAL = SECOND / 20;
TimeType const SERVER_BURST = 64;
int const MESSAGES_A_TICK = 32;
int const MAX_STRIKES = 3;
int const MAX_FORGED = 3;

std::size_t const SALT_SIZE = 8;
std::size_t const TAG_SIZE = 64;

char const HEX_DIGITS[] = "0123456789abcdef";
char const BASE64_DIGITS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";


struct ContextType
{
	secp256k1_context * Handle = secp256k1_context_create(SECP256K1_CONTEXT_NONE);

	ContextType(void) = default;
	~ContextType(void) {secp256k1_context_destroy(Handle);}
	ContextType(ContextType const &) = delete;
	ContextType & operator = (ContextType const &) = delete;
};


bool Is_Hex(std::string_view text)
{
	return(text.find_first_not_of(HEX_DIGITS) == std::string_view::npos);
}


bool Is_Tag(std::string_view text)
{
	return(text.size() == TAG_SIZE && Is_Hex(text));
}


template<std::size_t SIZE>
bool Hex_Decode(std::string_view text, std::array<std::uint8_t, SIZE> & out)
{
	if (text.size() != 2 * SIZE || !Is_Hex(text)) return(false);
	auto digit = [](char c) {return(c <= '9' ? c - '0' : c - 'a' + 10);};
	for (std::size_t index = 0; index < SIZE; index++) {
		out[index] = static_cast<std::uint8_t>(digit(text[2 * index]) * 16 + digit(text[2 * index + 1]));
	}
	return(true);
}


ViewType Bytes_Of(std::string_view text)
{
	return(ViewType(reinterpret_cast<std::uint8_t const *>(text.data()), text.size()));
}


// Every character of an event of our form stands for itself in JSON, so nothing needs escaping.
std::string Tags_Text(NoteEventType const & event)
{
	return("[[\"x\",\"" + event.Tag + "\"]]");
}


RefusalType Classify(std::string_view text)
{
	static constexpr std::pair<std::string_view, RefusalType> WORDS[] = {
		{"rate-limited", RefusalType::RATE_LIMITED},
		{"blocked", RefusalType::BLOCKED},
		{"restricted", RefusalType::RESTRICTED},
		{"auth-required", RefusalType::AUTH_REQUIRED},
		{"pow", RefusalType::POW},
		{"banned", RefusalType::BANNED},
	};
	std::string_view word = text.substr(0, text.find_first_of(": "));
	for (auto const & [name, why] : WORDS) {
		if (word == name) return(why);
	}
	return(RefusalType::OTHER);
}


bool Read_Event(DiscordJoin::JsonValue const & json, NoteEventType & event)
{
	using DiscordJoin::JsonValue;

	// Seven members and all seven names found: none is missing, strange or there twice.
	if (json.Type != JsonValue::Object || json.Members.size() != 7) return(false);
	JsonValue const * id = json.Find("id");
	JsonValue const * sender = json.Find("pubkey");
	JsonValue const * created = json.Find("created_at");
	JsonValue const * kind = json.Find("kind");
	JsonValue const * tags = json.Find("tags");
	JsonValue const * content = json.Find("content");
	JsonValue const * signature = json.Find("sig");
	for (JsonValue const * member : {id, sender, content, signature}) {
		if (member == nullptr || member->Type != JsonValue::String) return(false);
	}
	if (created == nullptr || created->Type != JsonValue::Number || !(created->Value >= 0 && created->Value < 1e12)) return(false);
	if (kind == nullptr || kind->Type != JsonValue::Number || !(kind->Value >= 0 && kind->Value < 65536)) return(false);
	if (tags == nullptr || tags->Items.size() != 1 || tags->Items[0].Items.size() != 2) return(false);
	JsonValue const & name = tags->Items[0].Items[0];
	JsonValue const & tag = tags->Items[0].Items[1];
	if (name.Type != JsonValue::String || name.Text != "x" || tag.Type != JsonValue::String || !Is_Tag(tag.Text)) return(false);
	if (!Base64_Decode_Text(content->Text)) return(false);
	if (!Hex_Decode(id->Text, event.Id) || !Hex_Decode(sender->Text, event.Sender) || !Hex_Decode(signature->Text, event.Signature)) return(false);
	event.CreatedAt = static_cast<std::int64_t>(created->Value);
	event.Kind = static_cast<int>(kind->Value);
	event.Tag = tag.Text;
	event.Content = content->Text;
	return(true);
}

}


std::optional<KeyType> Sha256(ViewType data)
{
	KeyType hash;
	if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, const_cast<PUCHAR>(data.data()), static_cast<ULONG>(data.size()), hash.data(), static_cast<ULONG>(hash.size())) != 0) {
		return(std::nullopt);
	}
	return(hash);
}


std::optional<KeyType> Signing_Public_Key(KeyType const & secret)
{
	ContextType context;
	secp256k1_keypair pair;
	secp256k1_xonly_pubkey key;
	KeyType out;
	if (!secp256k1_keypair_create(context.Handle, &pair, secret.data())) return(std::nullopt);
	if (!secp256k1_keypair_xonly_pub(context.Handle, &key, nullptr, &pair)) return(std::nullopt);
	secp256k1_xonly_pubkey_serialize(context.Handle, out.data(), &key);
	return(out);
}


std::optional<SignatureType> Sign_Hash(KeyType const & secret, KeyType const & hash, KeyType const & fresh_random)
{
	ContextType context;
	secp256k1_keypair pair;
	SignatureType signature;
	if (!secp256k1_keypair_create(context.Handle, &pair, secret.data())) return(std::nullopt);
	if (!secp256k1_schnorrsig_sign32(context.Handle, signature.data(), hash.data(), &pair, fresh_random.data())) return(std::nullopt);
	return(signature);
}


bool Verify_Signature(KeyType const & signer, ViewType message, SignatureType const & signature)
{
	secp256k1_xonly_pubkey key;
	return(secp256k1_xonly_pubkey_parse(secp256k1_context_static, &key, signer.data())
		&& secp256k1_schnorrsig_verify(secp256k1_context_static, signature.data(), message.data(), message.size(), &key));
}


std::string Hex_Encode(ViewType data)
{
	std::string text;
	text.reserve(2 * data.size());
	for (std::uint8_t byte : data) {
		text += HEX_DIGITS[byte >> 4];
		text += HEX_DIGITS[byte & 15];
	}
	return(text);
}


std::string Base64_Encode_Text(ViewType data)
{
	std::string text;
	text.reserve((data.size() + 2) / 3 * 4);
	for (std::size_t at = 0; at < data.size(); at += 3) {
		std::size_t left = data.size() - at;
		unsigned group = data[at] << 16 | (left > 1 ? data[at + 1] << 8 : 0) | (left > 2 ? data[at + 2] : 0);
		text += BASE64_DIGITS[group >> 18];
		text += BASE64_DIGITS[group >> 12 & 63];
		text += left > 1 ? BASE64_DIGITS[group >> 6 & 63] : '=';
		text += left > 2 ? BASE64_DIGITS[group & 63] : '=';
	}
	return(text);
}


std::optional<BytesType> Base64_Decode_Text(std::string_view text)
{
	BytesType data;
	unsigned bits = 0;
	int count = 0;
	for (char c : text.substr(0, text.find('='))) {
		std::size_t digit = std::string_view(BASE64_DIGITS).find(c);
		if (digit == std::string_view::npos) return(std::nullopt);
		bits = bits << 6 | static_cast<unsigned>(digit);
		count += 6;
		if (count >= 8) {
			count -= 8;
			data.push_back(static_cast<std::uint8_t>(bits >> count));
		}
	}
	if (Base64_Encode_Text(data) != text) return(std::nullopt);
	return(data);
}


std::optional<KeyType> Event_Id(NoteEventType const & event)
{
	return(Sha256(Bytes_Of("[0,\"" + Hex_Encode(event.Sender) + "\"," + std::to_string(event.CreatedAt) + "," + std::to_string(event.Kind)
		+ "," + Tags_Text(event) + ",\"" + event.Content + "\"]")));
}


bool Check_Event(NoteEventType const & event)
{
	return(Event_Id(event) == event.Id && Verify_Signature(event.Sender, event.Id, event.Signature));
}


std::string Format_Event(NoteEventType const & event)
{
	return("[\"EVENT\",{\"id\":\"" + Hex_Encode(event.Id) + "\",\"pubkey\":\"" + Hex_Encode(event.Sender) + "\",\"created_at\":" + std::to_string(event.CreatedAt)
		+ ",\"kind\":" + std::to_string(event.Kind) + ",\"tags\":" + Tags_Text(event) + ",\"content\":\"" + event.Content + "\",\"sig\":\"" + Hex_Encode(event.Signature) + "\"}]");
}


std::string Format_Request(std::string const & subscription, int kind, std::vector<std::string> const & tags)
{
	std::string list;
	for (std::string const & tag : tags) {
		list += (list.empty() ? "\"" : ",\"") + tag + "\"";
	}
	return("[\"REQ\",\"" + subscription + "\",{\"kinds\":[" + std::to_string(kind) + "],\"#x\":[" + list + "],\"limit\":64}]");
}


std::string Format_Close(std::string const & subscription)
{
	return("[\"CLOSE\",\"" + subscription + "\"]");
}


std::optional<ServerMessageType> Parse_Server_Message(std::string_view text)
{
	using DiscordJoin::JsonValue;

	JsonValue json;
	if (!DiscordJoin::Parse_Json_Ex(text, json, MAX_SERVER_MESSAGE, 32, 2048)) return(std::nullopt);
	if (json.Type != JsonValue::Array || json.Items.size() < 2 || json.Items[0].Type != JsonValue::String || json.Items[1].Type != JsonValue::String) return(std::nullopt);

	std::string const & word = json.Items[0].Text;
	std::string const & first = json.Items[1].Text;
	std::size_t count = json.Items.size();
	auto text_at = [&json, count](std::size_t index) {return(index < count ? std::string_view(json.Items[index].Text) : std::string_view());};

	ServerMessageType message;
	if (word == "EVENT" && count == 3) {
		message.Kind = ServerMessageType::EVENT;
		message.Subscription = first;
		if (!Read_Event(json.Items[2], message.Event)) return(std::nullopt);
	} else if (word == "OK" && count >= 3 && json.Items[2].Type == JsonValue::Bool) {
		message.Kind = ServerMessageType::OK;
		message.IsAccepted = json.Items[2].Flag;
		if (!message.IsAccepted) message.Why = Classify(text_at(3));
	} else if (word == "EOSE") {
		message.Kind = ServerMessageType::EOSE;
		message.Subscription = first;
	} else if (word == "CLOSED") {
		message.Kind = ServerMessageType::CLOSED;
		message.Subscription = first;
		message.Why = Classify(text_at(2));
	} else if (word == "NOTICE") {
		message.Kind = ServerMessageType::NOTICE;
		message.Why = Classify(first);
	} else if (word == "AUTH") {
		message.Kind = ServerMessageType::AUTH;
	} else {
		return(std::nullopt);
	}
	return(message);
}


bool NoteCarrierClass::BudgetType::Take(TimeType now, TimeType interval, TimeType burst)
{
	TimeType next = std::max(Next, now);
	if (next - now > (burst - 1) * interval) return(false);
	Next = next + interval;
	return(true);
}


NoteCarrierClass::NoteCarrierClass(WebSocketMakerType maker, RandomType random, int kind, DeliverType deliver) :
	Maker(std::move(maker)),
	Random(std::move(random)),
	Kind(kind),
	Deliver(std::move(deliver))
{
	// Practically every 32 bytes are a valid key; without one no event is ever made.
	Random(Secret);
	PublicKey = Signing_Public_Key(Secret).value_or(KeyType{});
}


std::string NoteCarrierClass::Random_Hex(std::size_t size) const
{
	BytesType bytes(size);
	Random(bytes);
	return(Hex_Encode(bytes));
}


NoteCarrierClass::LinkType NoteCarrierClass::Make_Link(NoteServerType server, bool is_testing)
{
	LinkType link;
	link.Server = std::move(server);
	link.IsTesting = is_testing;
	link.Pause = FIRST_PAUSE;
	link.QuietPause = FIRST_QUIET;
	link.Name = Random_Hex(8);
	link.TestTag = Random_Hex(TAG_SIZE / 2);
	return(link);
}


void NoteCarrierClass::Choose(std::vector<NoteServerType> list)
{
	for (std::size_t left = list.size(); left > 1; left--) {
		std::array<std::uint8_t, 4> bytes;
		Random(bytes);
		std::size_t pick = (bytes[0] | bytes[1] << 8 | bytes[2] << 16) % left;
		std::swap(list[pick], list[left - 1]);
	}
	Links.clear();
	Failed.clear();
	Candidates = std::move(list);
	UsedAt.reset();
	IsChoosing = true;
}


void NoteCarrierClass::Use(std::vector<NoteServerType> list)
{
	Links.clear();
	Failed.clear();
	Candidates.clear();
	UsedAt.reset();
	IsChoosing = false;
	for (NoteServerType & server : list) {
		if (Links.size() < MAX_SERVERS) Links.push_back(Make_Link(std::move(server), false));
	}
}


NoteCarrierClass::~NoteCarrierClass(void)
{
	SecureZeroMemory(Secret.data(), Secret.size());
}


void NoteCarrierClass::Listen(std::vector<std::string> tags)
{
	std::erase_if(tags, [](std::string const & tag) {return(!Is_Tag(tag));});
	if (tags.size() > MAX_TAGS) tags.resize(MAX_TAGS);
	if (tags == Tags) return;
	Tags = std::move(tags);
	for (LinkType & link : Links) {
		std::erase_if(link.Budgets, [this](auto const & budget) {return(std::find(Tags.begin(), Tags.end(), budget.first) == Tags.end());});
		link.NextAsk = 0;
	}
}


// The salt keeps a note that is posted again apart from the copies of the first one.
std::string NoteCarrierClass::Wrap(ViewType note) const
{
	BytesType bytes(SALT_SIZE);
	Random(bytes);
	bytes.insert(bytes.end(), note.begin(), note.end());
	return(Base64_Encode_Text(bytes));
}


bool NoteCarrierClass::Post(std::string const & tag, ViewType note)
{
	if (!Is_Tag(tag) || note.empty() || note.size() > MAX_NOTE || Queue.size() >= MAX_QUEUE) return(false);
	Queue.push_back({tag, Wrap(note)});
	return(true);
}


void NoteCarrierClass::Tick(TimeType now)
{
	if (!UsedAt) UsedAt = now;
	if (IsChoosing) Fill_Links();
	for (LinkType & link : Links) {
		Tick_Link(link, now);
	}
	Send_Next(now);
}


void NoteCarrierClass::Fill_Links(void)
{
	std::erase_if(Links, [this](LinkType const & link) {
		if (link.IsDropped) Failed.push_back({link.Server.Id, false, link.Why, 0});
		return(link.IsDropped);
	});
	while (Links.size() < MAX_SERVERS) {
		auto candidate = std::find_if(Candidates.begin(), Candidates.end(), [this](NoteServerType const & server) {
			return(server.Operator == 0 || std::none_of(Links.begin(), Links.end(), [&server](LinkType const & link) {return(link.Server.Operator == server.Operator);}));
		});
		if (candidate == Candidates.end()) break;
		Links.push_back(Make_Link(std::move(*candidate), true));
		Candidates.erase(candidate);
	}
	IsChoosing = std::any_of(Links.begin(), Links.end(), [](LinkType const & link) {return(link.IsTesting);});
}


void NoteCarrierClass::Tick_Link(LinkType & link, TimeType now)
{
	if (link.IsDropped) return;
	if (link.IsTesting) {
		if (!link.Started) link.Started = now;
		if (now - *link.Started > TEST_TIME) return(Drop(link, link.IsOpen ? RefusalType::NO_ANSWER : RefusalType::UNREACHABLE));
	}
	if (!link.Socket) {
		if (now < link.RetryAt) return;
		link.Since = now;
		link.Socket = Maker(link.Server.Url);
		if (!link.Socket) return(Lose(link, now));
	}

	WebSocketInterface::StateType state = link.Socket->State();
	if (state == WebSocketInterface::StateType::CLOSED) return(Lose(link, now));
	if (!link.IsOpen) {
		if (state == WebSocketInterface::StateType::CONNECTING) {
			if (now - link.Since > CONNECT_TIME) Lose(link, now);
			return;
		}
		link.IsOpen = true;
		link.Since = now;
		link.NextAsk = now;
		link.Clock.reset();
		std::int64_t seconds = link.Socket->Server_Seconds();
		if (seconds > 0 && seconds < 1'000'000'000'000) link.Clock = seconds * 1000 - static_cast<std::int64_t>(now);
	}

	std::string text;
	for (int count = 0; count < MESSAGES_A_TICK && link.Socket && link.Socket->Receive(text); count++) {
		link.AnswerBy = 0;
		if (std::optional<ServerMessageType> message = Parse_Server_Message(text)) Handle(link, *message, now);
	}
	if (!link.Socket) return;
	if (link.AnswerBy != 0 && now > link.AnswerBy) return(Lose(link, now));
	if (now >= link.NextAsk && now >= link.QuietUntil) Ask(link, now);
	if (link.IsTesting) Send_Test(link, now);
}


// Asking again is also the sign of life: the server has to answer it.
void NoteCarrierClass::Ask(LinkType & link, TimeType now)
{
	bool is_room = !link.IsTesting && !Tags.empty();
	std::string subscription = link.Name + (is_room ? "r" : "t");
	link.Socket->Send(Format_Request(subscription, Kind, is_room ? Tags : std::vector<std::string>{link.TestTag}));
	if (!link.Subscription.empty() && link.Subscription != subscription) link.Socket->Send(Format_Close(link.Subscription));
	link.Subscription = subscription;
	link.NextAsk = now + SIGN_OF_LIFE;
	if (link.AnswerBy == 0) link.AnswerBy = now + ANSWER_TIME;
}


void NoteCarrierClass::Send_Test(LinkType & link, TimeType now)
{
	if (!link.TestId) {
		std::array<std::uint8_t, 1023> note;
		Random(note);
		std::optional<NoteEventType> event = Make_Event(link, link.TestTag, Wrap(note), now);
		if (!event || !link.Socket->Send(Format_Event(*event))) return;
		link.TestId = event->Id;
		link.TestSent = now;
		NextPost = now + POST_INTERVAL;
	} else if (link.RoundTrip != 0 && link.HasEose) {
		link.IsTesting = false;
		link.NextAsk = now;
	}
}


std::optional<NoteEventType> NoteCarrierClass::Make_Event(LinkType const & link, std::string const & tag, std::string const & content, TimeType now) const
{
	NoteEventType event;
	event.Sender = PublicKey;
	event.CreatedAt = Link_Time(link, now);
	event.Kind = Kind;
	event.Tag = tag;
	event.Content = content;
	std::optional<KeyType> id = Event_Id(event);
	if (event.CreatedAt == 0 || !id) return(std::nullopt);
	event.Id = *id;
	KeyType fresh;
	Random(fresh);
	std::optional<SignatureType> signature = Sign_Hash(Secret, event.Id, fresh);
	if (!signature) return(std::nullopt);
	event.Signature = *signature;
	return(event);
}


// Each server gets the time by its own clock, so one that is wrong harms no other.
std::int64_t NoteCarrierClass::Link_Time(LinkType const & link, TimeType now) const
{
	return(link.Clock ? (*link.Clock + static_cast<std::int64_t>(now)) / 1000 : Server_Time(now));
}


std::int64_t NoteCarrierClass::Server_Time(TimeType now) const
{
	std::vector<std::int64_t> clocks;
	for (LinkType const & link : Links) {
		if (link.Clock) clocks.push_back(*link.Clock);
	}
	if (clocks.empty()) return(0);
	std::sort(clocks.begin(), clocks.end());
	return((clocks[clocks.size() / 2] + static_cast<std::int64_t>(now)) / 1000);
}


void NoteCarrierClass::Send_Next(TimeType now)
{
	if (Queue.empty() || IsChoosing || now < NextPost) return;
	if (now - *UsedAt < SETTLE_TIME && std::any_of(Links.begin(), Links.end(), [](LinkType const & link) {
		return(!link.IsOpen && !link.IsDropped && link.RetryAt == 0);
	})) return;

	bool is_sent = false;
	for (LinkType & link : Links) {
		if (!link.Socket || !link.IsOpen || now < link.QuietUntil) continue;
		std::optional<NoteEventType> event = Make_Event(link, Queue.front().Tag, Queue.front().Content, now);
		if (event && link.Socket->Send(Format_Event(*event))) is_sent = true;
	}
	if (is_sent) {
		Queue.pop_front();
		NextPost = now + POST_INTERVAL;
	}
}


void NoteCarrierClass::Handle(LinkType & link, ServerMessageType const & message, TimeType now)
{
	bool is_current = message.Subscription == link.Subscription;
	switch (message.Kind) {
		case ServerMessageType::EVENT:
			if (is_current) Take_Event(link, message.Event, now);
			break;

		case ServerMessageType::OK:
			if (message.IsAccepted) {
				link.Strikes = 0;
			} else {
				Refuse(link, message.Why, now);
			}
			break;

		case ServerMessageType::EOSE:
			if (!is_current) break;
			link.HasEose = true;
			link.Why = RefusalType::NONE;
			break;

		case ServerMessageType::CLOSED:
			if (!is_current) break;
			link.HasEose = false;
			link.NextAsk = now + FIRST_QUIET;
			Refuse(link, message.Why, now);
			break;

		case ServerMessageType::NOTICE:
			if (message.Why != RefusalType::OTHER) Refuse(link, message.Why, now);
			break;

		// Many servers offer a sign-in to everybody; one that insists says auth-required.
		case ServerMessageType::AUTH:
			break;
	}
}


void NoteCarrierClass::Take_Event(LinkType & link, NoteEventType const & event, TimeType now)
{
	if (link.TestId && event.Id == *link.TestId && Check_Event(event)) {
		if (link.RoundTrip == 0) link.RoundTrip = std::max<TimeType>(now - link.TestSent, 1);
		return;
	}
	if (event.Sender == PublicKey || event.Kind != Kind || std::find(Tags.begin(), Tags.end(), event.Tag) == Tags.end()) return;

	// Only checked events are remembered, so a forged one cannot shut out the real one.
	std::optional<KeyType> mark = Sha256(Bytes_Of(Hex_Encode(event.Sender) + event.Content));
	while (!Seen.empty() && now - Seen.front().second > SEEN_TIME) {
		Seen.pop_front();
	}
	if (!mark || std::any_of(Seen.begin(), Seen.end(), [&mark](auto const & seen) {return(seen.first == *mark);})) return;
	if (!link.Budgets[event.Tag].Take(now, SERVER_INTERVAL, SERVER_BURST)) return;
	if (!Check_Event(event)) {
		if (++link.Forged >= MAX_FORGED) Drop(link, RefusalType::FORGED);
		return;
	}
	std::int64_t age = (Link_Time(link, now) - event.CreatedAt) * 1000;
	if (age > static_cast<std::int64_t>(OLDEST_NOTE) || age < -static_cast<std::int64_t>(NEWEST_NOTE)) return;
	if (Seen.size() >= MAX_SEEN) Seen.pop_front();
	Seen.push_back({*mark, now});

	auto sender = std::find_if(Senders.begin(), Senders.end(), [&event](SenderType const & known) {return(known.Key == event.Sender);});
	if (sender == Senders.end()) {
		if (Senders.size() >= MAX_SENDERS) {
			Senders.erase(std::min_element(Senders.begin(), Senders.end(), [](SenderType const & a, SenderType const & b) {return(a.Last < b.Last);}));
		}
		sender = Senders.insert(Senders.end(), SenderType{event.Sender});
	}
	sender->Last = now;
	if (!sender->Budget.Take(now, SENDER_INTERVAL, SENDER_BURST)) return;

	std::optional<BytesType> bytes = Base64_Decode_Text(event.Content);
	if (!bytes || bytes->size() <= SALT_SIZE || bytes->size() > SALT_SIZE + MAX_NOTE) return;
	bytes->erase(bytes->begin(), bytes->begin() + SALT_SIZE);
	Deliver({event.Sender, event.Tag, std::move(*bytes)});
}


void NoteCarrierClass::Refuse(LinkType & link, RefusalType why, TimeType now)
{
	if (why == RefusalType::OTHER && ++link.Strikes < MAX_STRIKES) return;
	if (why != RefusalType::RATE_LIMITED || link.IsTesting) return(Drop(link, why));
	if (now < link.QuietUntil) return;
	link.QuietUntil = now + link.QuietPause;
	link.QuietPause = std::min(2 * link.QuietPause, LONGEST_QUIET);
}


void NoteCarrierClass::Lose(LinkType & link, TimeType now)
{
	if (link.IsTesting) return(Drop(link, RefusalType::UNREACHABLE));
	if (link.IsOpen && now - link.Since > LONGEST_PAUSE) link.Pause = FIRST_PAUSE;
	link.Socket.reset();
	link.Why = link.IsOpen ? RefusalType::NO_ANSWER : RefusalType::UNREACHABLE;
	link.IsOpen = false;
	link.HasEose = false;
	link.AnswerBy = 0;
	link.Subscription.clear();
	link.RetryAt = now + link.Pause;
	link.Pause = std::min(2 * link.Pause, LONGEST_PAUSE);
}


void NoteCarrierClass::Drop(LinkType & link, RefusalType why)
{
	link.Socket.reset();
	link.IsOpen = false;
	link.IsDropped = true;
	link.Clock.reset();
	link.Why = why;
}


std::vector<NoteServerReportType> NoteCarrierClass::Report(void) const
{
	std::vector<NoteServerReportType> report;
	for (LinkType const & link : Links) {
		report.push_back({link.Server.Id, link.IsOpen && link.HasEose && !link.IsTesting, link.Why, link.RoundTrip});
	}
	report.insert(report.end(), Failed.begin(), Failed.end());
	return(report);
}

}
