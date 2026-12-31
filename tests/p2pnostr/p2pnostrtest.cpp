/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Signatures against the official vectors, the reader for server messages, and the note carrier
// against simulated servers that refuse, ban, delay, repeat, reorder, lie about the time, send junk
// and vanish.

#include "p2pnostr.h"
#include "p2pservers.h"
#include "bip340vectors.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <random>
#include <set>

using namespace P2P;

namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-86s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}


BytesType Unhex(std::string_view text)
{
	BytesType bytes;
	for (std::size_t at = 0; at + 1 < text.size(); at += 2) {
		bytes.push_back(static_cast<std::uint8_t>(std::stoi(std::string(text.substr(at, 2)), nullptr, 16)));
	}
	return(bytes);
}


template<typename TYPE>
TYPE Unhex_To(std::string_view text)
{
	TYPE out{};
	BytesType bytes = Unhex(text);
	std::copy_n(bytes.begin(), std::min(bytes.size(), out.size()), out.begin());
	return(out);
}


RandomType Seeded_Random(unsigned seed)
{
	return([engine = std::mt19937(seed)](std::span<std::uint8_t> out) mutable {
		for (std::uint8_t & byte : out) {
			byte = static_cast<std::uint8_t>(engine());
		}
	});
}


//---------------------------------------------------------------------------------------
// The simulated servers
//---------------------------------------------------------------------------------------

int const KIND = 23456;
std::string const TAG(64, 'a');
std::string const OTHER_TAG(64, 'b');
std::int64_t const REAL_TIME = 1766390400;


struct ServerType
{
	bool Refuses = false;
	bool NeverAnswers = false;
	bool SendsNoDate = false;
	bool SendsJunk = false;
	bool Forges = false;
	bool Reorders = false;
	int Copies = 1;
	TimeType Delay = 20;
	TimeType IdleCut = 0;
	std::int64_t DateError = 0;		// Of the Date header only: notes are judged by the real time.
	std::int64_t ClockError = 0;	// Of everything the server does.
	std::string Refusal;			// Its answer to every note.
	std::string Notice;				// Sent after connecting.

	int Connections = 0;
	int Requests = 0;
	std::vector<TimeType> Attempts;
	std::vector<TimeType> Notes;	// When each came in.
	std::set<std::string> Subscriptions;
};


struct WorldType
{
	struct SocketType
	{
		ServerType * Server = nullptr;
		TimeType OpenAt = 0;
		TimeType Heard = 0;
		bool IsClosed = false;
		std::map<std::string, std::vector<std::string>> Subscriptions;
		std::multimap<TimeType, std::string> Coming;
	};

	TimeType Now = 1000;
	std::map<std::string, ServerType> Servers;
	std::vector<std::shared_ptr<SocketType>> Sockets;
	std::mt19937 Engine{99};
	std::size_t MostOpen = 0;

	std::int64_t Time_Of(ServerType const & server) const {return(REAL_TIME + static_cast<std::int64_t>(Now / 1000) + server.ClockError);}

	void Reply(SocketType & socket, std::string text)
	{
		TimeType delay = socket.Server->Delay;
		if (socket.Server->Reorders) delay += Engine() % 2000;
		socket.Coming.emplace(Now + delay, std::move(text));
	}

	void Pass_On(ServerType & server, NoteEventType const & event)
	{
		for (auto & socket : Sockets) {
			if (socket->Server != &server || socket->IsClosed) continue;
			for (auto const & [name, tags] : socket->Subscriptions) {
				if (std::find(tags.begin(), tags.end(), event.Tag) == tags.end()) continue;
				std::string text = Format_Event(event);
				text.insert(9, "\"" + name + "\",");
				if (server.SendsJunk) {
					for (char const * junk : {"", "[", "null", "[\"EVENT\"]", "[\"EVENT\",\"x\",{}]", "[\"OK\",1,2,3]", "{\"a\":1}", "[[[[[[[[[[[[[[["}) {
						Reply(*socket, junk);
					}
					Reply(*socket, std::string(100000, '['));
				}
				for (int copy = 0; copy < server.Copies; copy++) {
					Reply(*socket, text);
				}
			}
		}
	}

	void Take(SocketType & socket, std::string const & text)
	{
		ServerType & server = *socket.Server;
		socket.Heard = Now;
		if (server.NeverAnswers) return;
		if (text.starts_with("[\"REQ\",\"")) {
			std::string name = text.substr(8, text.find('"', 8) - 8);
			std::string list = text.substr(text.find("\"#x\":[") + 6);
			list.resize(list.find(']'));
			std::vector<std::string> tags;
			for (std::size_t at = 1; at < list.size(); at += 67) {
				tags.push_back(list.substr(at, 64));
			}
			socket.Subscriptions[name] = tags;
			server.Requests++;
			Reply(socket, "[\"EOSE\",\"" + name + "\"]");
		} else if (text.starts_with("[\"CLOSE\",\"")) {
			socket.Subscriptions.erase(text.substr(10, text.size() - 12));
		} else if (text.starts_with("[\"EVENT\",{")) {
			std::string reply = text;
			std::optional<ServerMessageType> message = Parse_Server_Message(reply.insert(9, "\"s\","));
			if (!message || !Check_Event(message->Event)) {
				Reply(socket, "[\"OK\",\"\",false,\"invalid: bad event\"]");
				return;
			}
			NoteEventType event = message->Event;
			server.Notes.push_back(Now);
			std::string refusal = server.Refusal;
			std::int64_t age = Time_Of(server) - event.CreatedAt;
			if (age > 60 || age < -600) refusal = "invalid: created_at out of range";
			Reply(socket, "[\"OK\",\"" + Hex_Encode(event.Id) + "\"," + (refusal.empty() ? "true,\"\"]" : "false,\"" + refusal + "\"]"));
			if (!refusal.empty()) return;
			if (server.Forges) event.Signature[5] ^= 1;
			Pass_On(server, event);
		}
	}

	WebSocketMakerType Maker(void);
};


class FakeSocketClass final : public WebSocketInterface
{
	public:
		FakeSocketClass(WorldType & world, std::shared_ptr<WorldType::SocketType> socket) : World(world), Socket(std::move(socket)) {}
		~FakeSocketClass(void) override {Socket->IsClosed = true;}

		StateType State(void) override
		{
			ServerType const & server = *Socket->Server;
			if (server.Refuses && World.Now >= Socket->OpenAt) Socket->IsClosed = true;
			if (server.IdleCut != 0 && World.Now > Socket->Heard + server.IdleCut) Socket->IsClosed = true;
			if (Socket->IsClosed) return(StateType::CLOSED);
			return(World.Now >= Socket->OpenAt ? StateType::OPEN : StateType::CONNECTING);
		}

		std::int64_t Server_Seconds(void) const override
		{
			return(Socket->Server->SendsNoDate ? 0 : World.Time_Of(*Socket->Server) + Socket->Server->DateError);
		}

		bool Send(std::string text) override
		{
			if (State() != StateType::OPEN) return(false);
			World.Take(*Socket, text);
			return(true);
		}

		bool Receive(std::string & text) override
		{
			if (Socket->Coming.empty() || Socket->Coming.begin()->first > World.Now) return(false);
			text = Socket->Coming.begin()->second;
			Socket->Coming.erase(Socket->Coming.begin());
			return(true);
		}

	private:
		WorldType & World;
		std::shared_ptr<WorldType::SocketType> Socket;
};


WebSocketMakerType WorldType::Maker(void)
{
	return([this](std::string const & url) -> std::unique_ptr<WebSocketInterface> {
		ServerType & server = Servers.at(url);
		server.Connections++;
		server.Attempts.push_back(Now);
		auto socket = std::make_shared<SocketType>();
		socket->Server = &server;
		socket->OpenAt = Now + server.Delay;
		socket->Heard = Now;
		if (!server.Notice.empty()) Reply(*socket, server.Notice);
		std::erase_if(Sockets, [](auto const & old) {return(old->IsClosed);});
		Sockets.push_back(socket);
		MostOpen = std::max(MostOpen, Sockets.size());
		return(std::make_unique<FakeSocketClass>(*this, socket));
	});
}


struct PlayerType
{
	std::vector<NoteType> Got;
	NoteCarrierClass Carrier;

	PlayerType(WorldType & world, unsigned seed) :
		Carrier(world.Maker(), Seeded_Random(seed), KIND, [this](NoteType const & note) {Got.push_back(note);}) {}
};


void Run(WorldType & world, std::vector<PlayerType *> const & players, TimeType duration)
{
	for (TimeType end = world.Now + duration; world.Now < end; world.Now += 10) {
		for (PlayerType * player : players) {
			player->Carrier.Tick(world.Now);
		}
	}
}


std::vector<NoteServerType> Add_Servers(WorldType & world, int count)
{
	std::vector<NoteServerType> list;
	for (int index = 1; index <= count; index++) {
		std::string url = "s" + std::to_string(index);
		world.Servers[url];
		list.push_back({static_cast<std::uint8_t>(index), static_cast<std::uint8_t>(index), url});
	}
	return(list);
}


std::map<int, NoteServerReportType> Report_Of(PlayerType const & player)
{
	std::map<int, NoteServerReportType> report;
	for (NoteServerReportType const & entry : player.Carrier.Report()) {
		report[entry.Id] = entry;
	}
	return(report);
}


BytesType Note(int number)
{
	BytesType note(1023, 7);
	note[0] = static_cast<std::uint8_t>(number);
	note[1] = static_cast<std::uint8_t>(number >> 8);
	return(note);
}


//---------------------------------------------------------------------------------------
// The tests
//---------------------------------------------------------------------------------------

void Test_Signatures(void)
{
	bool is_right = true;
	int signings = 0;
	for (VectorType const & vector : VECTORS) {
		KeyType signer = Unhex_To<KeyType>(vector.Signer);
		BytesType message = Unhex(vector.Message);
		SignatureType signature = Unhex_To<SignatureType>(vector.Signature);
		if (Verify_Signature(signer, message, signature) != vector.IsValid) is_right = false;
		if (vector.Secret[0] == '\0') continue;
		KeyType secret = Unhex_To<KeyType>(vector.Secret);
		if (Signing_Public_Key(secret) != signer) is_right = false;
		if (message.size() != 32) continue;
		signings++;
		if (Sign_Hash(secret, Unhex_To<KeyType>(vector.Message), Unhex_To<KeyType>(vector.Random)) != signature) is_right = false;
	}
	Check(is_right && std::size(VECTORS) == 19 && signings == 4, "BIP-340: all 19 official vectors");
	Check(!Signing_Public_Key(KeyType{}) && !Sign_Hash(KeyType{}, KeyType{}, KeyType{}), "a zero secret is refused");
}


NoteEventType Sample_Event(void)
{
	NoteEventType event;
	event.Sender = Unhex_To<KeyType>("f9308a019258c31049344f85f89d5229b531c845836f99b08601f113bce036f9");
	event.CreatedAt = REAL_TIME;
	event.Kind = KIND;
	for (int index = 0; index < 32; index++) {
		event.Tag += "ab";
	}
	event.Content = "aGVsbG8+/w==";
	event.Id = Event_Id(event).value();
	KeyType secret{};
	secret[31] = 3;
	event.Signature = Sign_Hash(secret, event.Id, KeyType{}).value();
	return(event);
}


void Test_Messages(void)
{
	NoteEventType event = Sample_Event();
	Check(Hex_Encode(event.Id) == "1be5d8850d49f87e30727057963bff1d6001e83ee626738deed97cd47ace2d21", "the event id matches one made by another program");
	Check(Check_Event(event), "a signed event passes");
	NoteEventType changed = event;
	changed.Content = "aGVsbG8+/g==";
	Check(!Check_Event(changed), "changed content fails");
	changed.Id = Event_Id(changed).value();
	Check(!Check_Event(changed), "changed content with a new id fails");

	std::string text = Format_Event(event);
	text.insert(9, "\"sub\",");
	std::optional<ServerMessageType> message = Parse_Server_Message(text);
	Check(message && message->Kind == ServerMessageType::EVENT && message->Subscription == "sub" && Check_Event(message->Event), "an event survives the trip");

	bool is_strict = true;
	std::pair<char const *, char const *> const BREAKS[] = {
		{"\"kind\":23456", "\"kind\":23456,\"kind\":23456"},
		{"\"kind\":23456", "\"kind\":\"23456\""},
		{"\"kind\":23456", "\"kind\":-1"},
		{"\"kind\":23456", "\"kind\":70000"},
		{"\"created_at\":1766390400", "\"created_at\":1e300"},
		{"\"created_at\":1766390400", "\"created_at\":-5"},
		{"\"created_at\":", "\"created\":"},
		{"[[\"x\",\"ab", "[[\"x\",\"AB"},
		{"[[\"x\",\"ab", "[[\"x\",\""},
		{"[[\"x\",", "[[\"y\","},
		{"[[\"x\",", "[[],[\"x\","},
		{"aGVsbG8+/w==", "aGVsbG8+/x=="},
		{"aGVsbG8+/w==", "aGVsbG8+/w"},
		{"aGVsbG8+/w==", "aGVs\\nbG8+/w=="},
		{"\"pubkey\":\"f9", "\"pubkey\":\""},
		{"}]", "}"},
		{"}]", "},1]"},
		{"}]", "}]]"},
	};
	for (auto const & [from, to] : BREAKS) {
		std::string broken = text;
		std::size_t at = broken.find(from);
		if (at == std::string::npos) is_strict = false; else broken.replace(at, std::string_view(from).size(), to);
		if (Parse_Server_Message(broken)) {
			std::printf("taken: %s\n", to);
			is_strict = false;
		}
	}
	Check(is_strict, "malformed events are refused");
	Check(!Parse_Server_Message("[\"NOTICE\",\"" + std::string(MAX_SERVER_MESSAGE, 'n') + "\"]"), "an oversized message is refused");

	auto why = [](char const * line) {
		std::optional<ServerMessageType> read = Parse_Server_Message(line);
		return(read ? read->Why : RefusalType::FORGED);
	};
	Check(why("[\"OK\",\"00\",true,\"\"]") == RefusalType::NONE && why("[\"OK\",\"00\",false,\"rate-limited: slow down\"]") == RefusalType::RATE_LIMITED
		&& why("[\"OK\",\"00\",false,\"blocked: no\"]") == RefusalType::BLOCKED && why("[\"CLOSED\",\"s\",\"auth-required: sign in\"]") == RefusalType::AUTH_REQUIRED
		&& why("[\"CLOSED\",\"s\",\"restricted: members\"]") == RefusalType::RESTRICTED && why("[\"OK\",\"00\",false,\"pow: 20 bits\"]") == RefusalType::POW
		&& why("[\"NOTICE\",\"banned: too many\"]") == RefusalType::BANNED && why("[\"NOTICE\",\"powerful server\"]") == RefusalType::OTHER
		&& why("[\"OK\",\"00\",false]") == RefusalType::OTHER, "refusals are told apart");
	Check(Parse_Server_Message("[\"AUTH\",\"x\"]") && Parse_Server_Message("[\"EOSE\",\"s\"]") && !Parse_Server_Message("[\"COUNT\",\"s\",{}]"), "other messages");

	std::mt19937 engine(5);
	int taken = 0;
	for (int round = 0; round < 20000; round++) {
		std::string broken = text;
		for (unsigned count = engine() % 4 + 1; count > 0; count--) {
			std::size_t at = engine() % broken.size();
			switch (engine() % 3) {
				case 0: broken[at] = static_cast<char>(engine()); break;
				case 1: broken.erase(at, engine() % 20); break;
				default: broken.insert(at, 1, "\"[]{},:\\0"[engine() % 9]); break;
			}
			if (broken.empty()) broken = "[";
		}
		std::optional<ServerMessageType> read = Parse_Server_Message(broken);
		if (read && Format_Event(read->Event) != Format_Event(event) && Check_Event(read->Event)) taken++;
	}
	Check(taken == 0, "20000 damaged events: no changed one passes");

	Check(Format_Request("s", 20005, {"aa", "bb"}) == "[\"REQ\",\"s\",{\"kinds\":[20005],\"#x\":[\"aa\",\"bb\"],\"limit\":64}]" && Format_Close("s") == "[\"CLOSE\",\"s\"]", "request and close");

	bool is_same = true;
	for (std::size_t size = 0; size < 50; size++) {
		BytesType data(size);
		for (std::uint8_t & byte : data) byte = static_cast<std::uint8_t>(engine());
		if (Base64_Decode_Text(Base64_Encode_Text(data)) != data) is_same = false;
	}
	Check(is_same && Base64_Encode_Text(Unhex("68656c6c6f")) == "aGVsbG8=" && !Base64_Decode_Text("aGVsbG9=") && !Base64_Decode_Text("aGVs bG8=") && !Base64_Decode_Text("=") && !Base64_Decode_Text("aGVsbG8"), "base64 has one spelling");
}


void Test_Choice(void)
{
	WorldType world;
	std::vector<NoteServerType> list = Add_Servers(world, 18);
	world.Servers["s1"].Refuses = true;
	world.Servers["s2"].NeverAnswers = true;
	world.Servers["s3"].Refusal = "blocked: this kind is not carried";
	world.Servers["s4"].Refusal = "rate-limited: ten a minute";
	world.Servers["s5"].DateError = -3600;
	world.Servers["s6"].Forges = true;
	world.Servers["s7"].Notice = "[\"NOTICE\",\"banned: go away\"]";
	world.Servers["s8"].SendsJunk = true;
	world.Servers["s9"].ClockError = 5000;
	world.Servers["s10"].Reorders = true;
	world.Servers["s11"].Notice = "[\"AUTH\",\"challenge\"]";
	world.Servers["s12"].Delay = 20000;
	world.Servers["s13"].Refusal = "restricted: members only";
	world.Servers["s14"].Refusal = "auth-required: sign in";
	world.Servers["s15"].Refusal = "pow: 28 bits needed";
	list[16].Operator = list[15].Operator;		// 16 and 17 both work.
	list[17].Operator = list[15].Operator;

	PlayerType host(world, 1);
	host.Carrier.Listen({TAG});
	host.Carrier.Choose(list);
	Check(host.Carrier.Post(TAG, Note(1)), "a note can wait for the choice");
	Run(world, {&host}, 60000);
	auto report = Report_Of(host);
	int working = 0;
	int shared = 0;
	for (auto const & [id, entry] : report) {
		if (entry.IsWorking) working++;
		if (entry.IsWorking && id >= 16) shared++;
	}
	Check(!host.Carrier.Is_Choosing() && working == 5 && shared == 1 && report[8].IsWorking && report[9].IsWorking && report[10].IsWorking && report[11].IsWorking, "the five that work are found, one per operator");
	Check(world.MostOpen <= 5, "never more than five servers at once");
	Check(report[8].RoundTrip >= 20 && report[8].RoundTrip < 200, "the round trip is measured");
	Check(world.Servers["s8"].Notes.size() == 2, "the waiting note is sent once, after the test note");
	Check(std::abs(host.Carrier.Server_Time(world.Now) - world.Time_Of(world.Servers["s8"])) <= 1, "one server with a wrong clock does not move the time");

	std::map<int, RefusalType> const EXPECTED = {
		{1, RefusalType::UNREACHABLE}, {2, RefusalType::NO_ANSWER}, {3, RefusalType::BLOCKED}, {4, RefusalType::RATE_LIMITED}, {5, RefusalType::NO_ANSWER}, {6, RefusalType::NO_ANSWER},
		{7, RefusalType::BANNED}, {12, RefusalType::UNREACHABLE}, {13, RefusalType::RESTRICTED}, {14, RefusalType::AUTH_REQUIRED}, {15, RefusalType::POW},
	};
	std::map<int, RefusalType> failed;
	for (unsigned seed = 2; seed < 12; seed++) {
		PlayerType other(world, seed);
		other.Carrier.Choose(list);
		Run(world, {&other}, 60000);
		for (auto const & [id, entry] : Report_Of(other)) {
			if (!entry.IsWorking) failed[id] = entry.Why;
		}
	}
	Check(failed == EXPECTED, "the others are reported with the reason");

	WorldType good;
	std::vector<NoteServerType> many = Add_Servers(good, 18);
	std::set<int> chosen;
	for (unsigned seed = 0; seed < 12; seed++) {
		PlayerType player(good, seed);
		player.Carrier.Choose(many);
		Run(good, {&player}, 1000);
		for (auto const & [id, entry] : Report_Of(player)) {
			if (entry.IsWorking) chosen.insert(id);
		}
	}
	Check(chosen.size() > 12, "different hosts choose different servers");

	WorldType dead;
	std::vector<NoteServerType> none = Add_Servers(dead, 7);
	for (auto & [url, server] : dead.Servers) server.Refuses = true;
	PlayerType alone(dead, 3);
	alone.Carrier.Choose(none);
	Run(dead, {&alone}, 5000);
	Check(!alone.Carrier.Is_Choosing() && alone.Carrier.Report().size() == 7 && dead.Servers["s1"].Connections == 1, "with every server blocked the choice ends");
}


void Test_Exchange(void)
{
	WorldType world;
	std::vector<NoteServerType> list = Add_Servers(world, 6);
	world.Servers["s1"].Copies = 3;
	world.Servers["s2"].Reorders = true;
	world.Servers["s3"].Delay = 3000;
	world.Servers["s3"].SendsJunk = true;
	world.Servers["s4"].ClockError = -86400;
	world.Servers["s5"].SendsNoDate = true;
	PlayerType host(world, 1);
	PlayerType guest(world, 2);
	host.Carrier.Listen({TAG});
	guest.Carrier.Listen({OTHER_TAG, TAG});
	host.Carrier.Use(list);
	guest.Carrier.Use(list);
	for (int number = 0; number < 10; number++) {
		guest.Carrier.Post(TAG, Note(number));
	}
	Run(world, {&host, &guest}, 20000);
	std::set<int> numbers;
	bool is_right = true;
	for (NoteType const & note : host.Got) {
		numbers.insert(note.Bytes[0]);
		if (note.Sender != guest.Carrier.Sender_Key() || note.Tag != TAG || note.Bytes != Note(note.Bytes[0])) is_right = false;
	}
	Check(host.Got.size() == 10 && numbers.size() == 10 && is_right, "ten notes through five odd servers arrive once each, unchanged");
	Check(guest.Got.empty(), "nobody gets their own notes");
	Check(world.Servers["s6"].Connections == 0, "a sixth server is not used");

	bool is_slow = true;
	for (int index = 1; index <= 5; index++) {
		std::vector<TimeType> const & times = world.Servers["s" + std::to_string(index)].Notes;
		if (times.size() != 10) is_slow = false;
		for (std::size_t at = 1; at < times.size(); at++) {
			if (times[at] - times[at - 1] < 1000) is_slow = false;
		}
	}
	Check(is_slow, "every server got each note, at most one a second");

	host.Got.clear();
	guest.Carrier.Post(TAG, Note(3));
	Run(world, {&host, &guest}, 5000);
	Check(host.Got.size() == 1, "the same bytes posted again are a new note");

	host.Got.clear();
	guest.Got.clear();
	host.Carrier.Listen({std::string(64, 'c')});
	Run(world, {&host, &guest}, 5000);
	guest.Carrier.Post(TAG, Note(4));
	guest.Carrier.Post(std::string(64, 'c'), Note(5));
	host.Carrier.Post(OTHER_TAG, Note(6));
	Run(world, {&host, &guest}, 8000);
	Check(host.Got.size() == 1 && host.Got[0].Bytes == Note(5) && guest.Got.size() == 1 && guest.Got[0].Bytes == Note(6), "after a move only the new tag is heard");

	Check(!host.Carrier.Post("short", Note(1)) && !host.Carrier.Post(TAG, {}) && !host.Carrier.Post(TAG, BytesType(NoteCarrierClass::MAX_NOTE + 1)), "a bad tag or size is refused");
	std::size_t accepted = 0;
	while (accepted < 100 && host.Carrier.Post(TAG, Note(1))) accepted++;
	Check(accepted == NoteCarrierClass::MAX_QUEUE, "the queue is limited");

	NoteEventType event = Sample_Event();
	event.Content = Base64_Encode_Text(BytesType(NoteCarrierClass::MAX_NOTE + 8));
	std::size_t wrapped = Format_Event(event).size() + 20;
	event.Content = Base64_Encode_Text(BytesType(1023 + 8));
	std::printf("event with a note of 1023 bytes: %zu characters, with the longest one: %zu\n", Format_Event(event).size(), wrapped);
	Check(wrapped < 2048, "the longest note stays under 2 KB");
}


void Test_Upkeep(void)
{
	WorldType world;
	std::vector<NoteServerType> list = Add_Servers(world, 5);
	world.Servers["s1"].IdleCut = 60000;
	world.Servers["s2"].Refuses = true;
	PlayerType host(world, 1);
	PlayerType guest(world, 2);
	host.Carrier.Listen({TAG});
	host.Carrier.Use(list);
	Run(world, {&host}, 20 * 60000);
	Check(world.Servers["s1"].Connections == 1 && world.Servers["s1"].Requests == 40, "a sign of life every 30 s keeps an idle line open for 20 minutes");

	std::vector<TimeType> const & attempts = world.Servers["s2"].Attempts;
	bool is_growing = attempts.size() > 8 && attempts.size() < 30;
	for (std::size_t at = 2; at < attempts.size(); at++) {
		if (attempts[at] - attempts[at - 1] + 20 < attempts[at - 1] - attempts[at - 2] || attempts[at] - attempts[at - 1] > 61000) is_growing = false;
	}
	Check(is_growing, "pauses between attempts grow up to a minute");

	world.Servers["s2"].Refuses = false;
	world.Servers["s3"].NeverAnswers = true;
	Run(world, {&host}, 62000);
	Check(Report_Of(host)[2].IsWorking && world.Servers["s3"].Connections > 1 && !Report_Of(host)[3].IsWorking, "a server that comes back is used, a silent one is left");

	world.Servers["s4"].Refusal = "banned: too many violations";
	world.Servers["s5"].Refusal = "rate-limited: allow only ten a minute";
	world.Servers["s5"].Notes.clear();
	guest.Carrier.Use(list);
	for (int number = 0; number < 16; number++) {
		guest.Carrier.Post(TAG, Note(number));
	}
	Run(world, {&host, &guest}, 40000);
	Check(host.Got.size() == 16, "the other servers carry the notes");
	Check(Report_Of(guest)[4].Why == RefusalType::BANNED && world.Servers["s4"].Notes.size() == 1 && world.Servers["s4"].Connections == 2, "a server that bans is not used again");
	Check(world.Servers["s5"].Notes.size() == 2, "a server that limits is left alone, then tried again");

	for (auto & [url, server] : world.Servers) server.Refuses = true;
	guest.Carrier.Post(TAG, Note(77));
	Run(world, {&host, &guest}, 5000);
	for (auto & [url, server] : world.Servers) server.Refuses = false;
	host.Got.clear();
	Run(world, {&host, &guest}, 70000);
	Check(host.Got.size() == 1, "a note waits while every server is gone");
}


void Test_Hostile(void)
{
	WorldType world;
	std::vector<NoteServerType> list = Add_Servers(world, 2);
	PlayerType host(world, 1);
	host.Carrier.Listen({TAG});
	host.Carrier.Use(list);
	Run(world, {&host}, 1000);

	auto random = Seeded_Random(8);
	auto make = [&random](KeyType const & secret, std::int64_t created, int number, std::string const & tag = TAG) {
		NoteEventType event;
		event.Sender = Signing_Public_Key(secret).value();
		event.CreatedAt = created;
		event.Kind = KIND;
		event.Tag = tag;
		BytesType content(8);		// The salt.
		BytesType note = Note(number);
		content.insert(content.end(), note.begin(), note.end());
		event.Content = Base64_Encode_Text(content);
		event.Id = Event_Id(event).value();
		KeyType fresh;
		random(fresh);
		event.Signature = Sign_Hash(secret, event.Id, fresh).value();
		return(event);
	};
	auto secret_of = [&random](void) {
		KeyType secret;
		random(secret);
		return(secret);
	};

	ServerType & first = world.Servers["s1"];
	ServerType & second = world.Servers["s2"];
	KeyType loud = secret_of();
	for (int number = 0; number < 60; number++) {
		world.Pass_On(first, make(loud, world.Time_Of(first), number));
	}
	Run(world, {&host}, 500);
	std::size_t from_one = host.Got.size();
	Check(from_one >= 20 && from_one <= 21, "one sender is limited");
	world.Pass_On(second, make(secret_of(), world.Time_Of(second), 1));
	Run(world, {&host}, 500);
	Check(host.Got.size() == from_one + 1, "another sender is still heard");

	Run(world, {&host}, 5000);
	host.Got.clear();
	for (int number = 0; number < 400; number++) {
		world.Pass_On(first, make(secret_of(), world.Time_Of(first), number));
	}
	world.Pass_On(second, make(secret_of(), world.Time_Of(second), 999));
	Run(world, {&host}, 1000);
	bool is_heard = std::any_of(host.Got.begin(), host.Got.end(), [](NoteType const & note) {return(note.Bytes == Note(999));});
	Check(host.Got.size() >= 60 && host.Got.size() <= 90 && is_heard, "a flood through one server is limited and leaves the other alone");

	host.Carrier.Listen({TAG, OTHER_TAG});
	Run(world, {&host}, 5000);
	host.Got.clear();
	KeyType friendly = secret_of();
	for (int second_of = 0; second_of < 10; second_of++) {
		for (int number = 0; number < 100; number++) {
			world.Pass_On(first, make(secret_of(), world.Time_Of(first), 1000 + 100 * second_of + number));
		}
		world.Pass_On(first, make(friendly, world.Time_Of(first), second_of, OTHER_TAG));
		Run(world, {&host}, 1000);
	}
	Check(std::count_if(host.Got.begin(), host.Got.end(), [](NoteType const & note) {return(note.Tag == OTHER_TAG);}) == 10, "a flood on one tag starves no other tag of the same server");

	Run(world, {&host}, 5000);
	host.Got.clear();
	NoteEventType old = make(secret_of(), world.Time_Of(first) - 400, 1);
	NoteEventType early = make(secret_of(), world.Time_Of(first) + 100, 2);
	NoteEventType recent = make(secret_of(), world.Time_Of(first) - 200, 3);
	for (NoteEventType const & event : {old, early, recent}) world.Pass_On(first, event);
	Run(world, {&host}, 500);
	Check(host.Got.size() == 1 && host.Got[0].Bytes == Note(3), "notes from the past and the future are refused");
	for (int minute = 0; minute < 8; minute++) {
		world.Pass_On(first, recent);
		world.Pass_On(second, recent);
		Run(world, {&host}, 60000);
	}
	Check(host.Got.size() == 1, "a note repeated for eight minutes counts once");

	host.Got.clear();
	NoteEventType real = make(secret_of(), world.Time_Of(first), 4);
	NoteEventType forged = real;
	forged.Signature[0] ^= 1;
	world.Pass_On(first, forged);
	Run(world, {&host}, 100);
	Check(host.Got.empty(), "a forged note is refused");
	world.Pass_On(second, real);
	Run(world, {&host}, 100);
	Check(host.Got.size() == 1, "and does not shut out the real one");
	world.Pass_On(first, make(secret_of(), world.Time_Of(first), 5));
	for (int count = 0; count < 2; count++) {
		forged = make(secret_of(), world.Time_Of(first), 6 + count);
		forged.Signature[0] ^= 1;
		world.Pass_On(first, forged);
	}
	Run(world, {&host}, 100);
	Check(host.Got.size() == 2 && Report_Of(host)[1].Why == RefusalType::FORGED && Report_Of(host)[2].IsWorking, "a server that keeps forging is dropped");
}


void Test_List(void)
{
	std::set<int> ids;
	std::set<std::string> urls;
	for (NoteServerType const & server : Note_Server_List()) {
		if (server.Id != 0 && server.Operator != 0 && server.Url.starts_with("wss://")) ids.insert(server.Id);
		urls.insert(server.Url);
	}
	Check(ids.size() == 18 && urls.size() == 18, "the list has 18 servers, each with its own number");
}

}


int main(void)
{
	Test_Signatures();
	Test_Messages();
	Test_Choice();
	Test_Exchange();
	Test_Upkeep();
	Test_Hostile();
	Test_List();
	std::printf("%s\n", Failures == 0 ? "All passed." : "FAILED");
	return(Failures == 0 ? 0 : 1);
}
