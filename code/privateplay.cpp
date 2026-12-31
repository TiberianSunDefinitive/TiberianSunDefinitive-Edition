/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "privateplay.h"

#include "p2pinvite.h"
#include "p2pseal.h"
#include "p2pservers.h"
#include "p2pwebsocket.h"

#include <algorithm>
#include <array>
#include <deque>
#include <utility>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>

#pragma comment(lib, "bcrypt.lib")

namespace P2P {

namespace {

constexpr std::size_t ID_SIZE = 32;
constexpr std::size_t CHECK_SIZE = 4;
constexpr std::size_t SOCKET_SIZE = 16;
constexpr TimeType HEARTBEAT = 1000;
constexpr TimeType MEASURE_BEAT = 250;
constexpr int MEASURE_COUNT = 40;		// Quick questions at first, as each frame of either game can delay one.
constexpr TimeType LAST_REPLY = 12000;
constexpr TimeType RESEND = 3000;
constexpr TimeType ROOM_BEAT = 250;
constexpr TimeType FOREVER = ~TimeType(0) / 2;
constexpr std::uint8_t QUESTION = 1;
constexpr std::uint8_t ANSWER = 2;
constexpr std::uint8_t DATA = 3;
constexpr std::uint8_t ROOM = 4;			// Whether the sender has our key, then its own.

static_assert(PrivateLinkClass::MAX_DATA + 1 + SealedLinkClass::OVERHEAD == 1100);


char const * Relay_Error_Text(RelayError error)
{
	switch (error) {
		case RelayError::UNAVAILABLE: return("The Epic relay helper is unavailable.");
		case RelayError::CONFIG:      return("The Epic developer settings are missing or incomplete.");
		case RelayError::LOGIN:       return("Epic device sign-in failed.");
		case RelayError::SIGN_IN:     return("Epic sign-in was not completed.");
		case RelayError::LINK:        return("This PC already uses another Epic account.");
		case RelayError::POLICY:      return("Epic could not confirm a relay-only connection. Private Play stopped.");
		case RelayError::LOST:        return("The private relay connection was lost.");
		case RelayError::PROTOCOL:    return("The relay helper returned an unexpected message.");
		case RelayError::SDK:         return("The Epic networking library could not start.");
		case RelayError::NONE:        break;
	}
	return("The private link could not be established.");
}


bool Valid_Id(std::string_view id)
{
	return(id.size() == ID_SIZE && id.find_first_not_of("0123456789abcdef") == std::string_view::npos
		&& id.find_first_not_of('0') != std::string_view::npos);
}


bool Valid_Room_Key(std::string_view key)
{
	return(key.size() == PrivateLinkClass::ROOM_KEY_DIGITS && key.find_first_not_of("0123456789abcdef") == std::string_view::npos);
}


std::vector<NoteServerType> Known_Servers(InviteType const & invite)
{
	auto servers = Note_Server_List();
	std::erase_if(servers, [&](NoteServerType const & server) {
		return(!std::binary_search(invite.ServerIds.begin(), invite.ServerIds.end(), server.Id));
	});
	return(servers);
}


std::optional<InviteType> Read_Invite(std::string_view text, LinkSetupType const & setup)
{
	auto invite = Parse_Private_Invite(text);
	if (!invite || invite->Build != setup.Build || invite->Rules != setup.Rules) {
		return(std::nullopt);
	}
	return(invite);
}


std::string Confirmation_Text(ViewType bytes)
{
	std::string text = Hex_Encode(bytes);
	for (char & ch : text) {
		if (ch >= 'a' && ch <= 'f') ch = static_cast<char>(ch - 'a' + 'A');
	}
	return(text);
}

}


struct PrivateLinkClass::ImplType
{
	ImplType(LinkSetupType const & setup, PrivateServicesType services) :
		Setup(setup),
		Services(std::move(services))
	{
	}

	bool Begin(bool hosting);
	void Start_Notes(void);
	void On_Note(NoteType const & note);
	void Finish_Note(void);
	bool Pair(void);
	bool Fail(char const * text);
	void Enter(PrivatePhase phase, TimeType duration);
	void Tick(void);
	void Pump_Relay(TimeType now);
	bool Transmit(std::uint8_t type, ViewType data = {});
	void Take_Room(ViewType message);
	bool Tell_Room(void);

	LinkSetupType Setup;
	PrivateServicesType Services;
	PrivatePhase State = PrivatePhase::IDLE;
	char const * Error = "";
	TimeType Deadline = 0;
	bool IsHost = false;
	bool RandomFailed = false;
	RandomType Random = [this](std::span<std::uint8_t> out) {
		if (!out.empty() && BCryptGenRandom(nullptr, out.data(), static_cast<ULONG>(out.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) {
			std::fill(out.begin(), out.end(), std::uint8_t{});
			RandomFailed = true;
		}
	};

	std::unique_ptr<RelayInterface> Relay;
	std::unique_ptr<NoteCarrierClass> Notes;
	InviteType Room;
	std::string Code;
	std::string Confirmation;
	std::string Tag;
	std::string Peer;
	std::string Socket;
	std::optional<HandshakeClass> Shake;
	SealedLinkClass Seal;
	std::optional<BytesType> Incoming;
	BytesType Outgoing;
	TimeType NextPost = 0;
	TimeType NextPing = 0;
	std::uint8_t Question = 0;
	std::array<TimeType, 256> AskedAt{};
	int Asked = 0;
	int RoundTrip = -1;
	std::deque<BytesType> Received;
	std::string OwnRoom;
	std::string PeerRoom;
	bool RoomHeard = false;		// The other side has our key.
	TimeType NextRoom = 0;
};


void PrivateLinkClass::ImplType::Enter(PrivatePhase phase, TimeType duration)
{
	State = phase;
	Deadline = Services.Now() + duration;
}


bool PrivateLinkClass::ImplType::Fail(char const * text)
{
	State = PrivatePhase::FAILED;
	Error = text;
	Notes.reset();
	Relay.reset();
	Shake.reset();
	Code.clear();
	Confirmation.clear();
	Received.clear();
	return(false);
}


bool PrivateLinkClass::ImplType::Begin(bool hosting)
{
	IsHost = hosting;
	Relay = Services.OpenRelay();
	if (!Relay || Relay->Error() != RelayError::NONE) {
		return(Fail(Relay_Error_Text(Relay ? Relay->Error() : RelayError::UNAVAILABLE)));
	}
	Enter(PrivatePhase::LOGIN, 65000);
	return(true);
}


void PrivateLinkClass::ImplType::Start_Notes(void)
{
	if (!Valid_Id(Relay->Local_Id())) {
		Fail(Relay_Error_Text(RelayError::PROTOCOL));
		return;
	}

	HandshakeSetupType setup;
	setup.Initiator = !IsHost;
	if (IsHost) {
		auto const keys = Make_Key_Pair(Random);
		setup.OwnSecret = keys.Secret;
		Room.HostKey = keys.Public;
		Room.Build = Setup.Build;
		Room.Rules = Setup.Rules;
		Random(Room.Secret);
	}
	setup.RemotePublic = Room.HostKey;
	setup.SharedSecret = Room_Shared_Secret(Room.Secret);
	// The private handshake cannot be reused as a request to disclose direct addresses.
	std::string_view const label = "OpenTS Epic relay v1";
	setup.Prologue.assign(label.begin(), label.end());
	for (auto number : {Room.Build, Room.Rules}) {
		for (int shift = 24; shift >= 0; shift -= 8) setup.Prologue.push_back(static_cast<std::uint8_t>(number >> shift));
	}
	Shake.emplace(setup, Random);
	Tag = Room_Tag(Room.Secret);
	Notes = std::make_unique<NoteCarrierClass>(Services.OpenNotes, Random, Room_Kind(Room.Secret),
		[this](NoteType const & note) {On_Note(note);});
	Notes->Listen({Tag});
	if (IsHost) {
		Notes->Choose(Note_Server_List());
		Enter(PrivatePhase::CHOOSING, 60000);
	} else {
		auto const id = Relay->Local_Id();
		BytesType request(id.begin(), id.end());
		std::array<std::uint8_t, CHECK_SIZE> check{};
		Random(check);
		Confirmation = Confirmation_Text(check);
		request.insert(request.end(), check.begin(), check.end());
		auto message = Shake->Write(Pad_Note(request, HandshakeClass::OVERHEAD));
		if (!message) {
			Fail("The private invite key is invalid.");
			return;
		}
		Outgoing = std::move(*message);
		Notes->Use(Known_Servers(Room));
		Enter(PrivatePhase::ASKING, 180000);
	}
}


void PrivateLinkClass::ImplType::On_Note(NoteType const & note)
{
	// The carrier must finish delivering notes before it can be destroyed.
	if (Incoming || (State != PrivatePhase::WAITING && State != PrivatePhase::ASKING)
		|| note.Tag != Tag || note.Bytes.size() != NOTE_SIZE) return;
	Incoming = Shake->Read(note.Bytes);
}


void PrivateLinkClass::ImplType::Finish_Note(void)
{
	auto const plain = Unpad_Note(*Incoming);
	Incoming.reset();
	if (!plain || plain->size() != ID_SIZE + (IsHost ? CHECK_SIZE : SOCKET_SIZE)) {
		Fail("The private link request was malformed.");
		return;
	}
	Peer.assign(plain->begin(), plain->begin() + ID_SIZE);
	if (!Valid_Id(Peer) || Peer == Relay->Local_Id()) {
		Fail("Both players need separate Epic device identities.");
		return;
	}

	auto extra = ViewType(*plain).subspan(ID_SIZE);
	Outgoing.clear();
	if (IsHost) {
		Code.clear();
		Confirmation = Confirmation_Text(extra);
		Enter(PrivatePhase::APPROVAL, 90000);
	} else {
		Socket = Hex_Encode(extra);
		Notes.reset();
		Pair();
	}
}


bool PrivateLinkClass::ImplType::Pair(void)
{
	if (!Shake->Split(Seal) || !Relay->Pair(Peer, Socket)) return(Fail(Relay_Error_Text(Relay->Error())));
	Shake.reset();
	Confirmation.clear();
	Enter(PrivatePhase::LINKING, 65000);
	return(true);
}


bool PrivateLinkClass::ImplType::Transmit(std::uint8_t type, ViewType data)
{
	BytesType plain{type};
	plain.insert(plain.end(), data.begin(), data.end());
	BytesType wire;
	return(Seal.Seal(plain, wire) && Relay->Send(wire));
}


bool PrivateLinkClass::ImplType::Tell_Room(void)
{
	BytesType message{static_cast<std::uint8_t>(!PeerRoom.empty())};
	message.insert(message.end(), OwnRoom.begin(), OwnRoom.end());
	if (Transmit(ROOM, message)) return(true);
	return(Fail(Relay_Error_Text(RelayError::LOST)));
}


void PrivateLinkClass::ImplType::Take_Room(ViewType message)
{
	if (message.empty()) return;
	std::string const key(message.begin() + 1, message.end());
	if (!Valid_Room_Key(key)) return;
	if (PeerRoom.empty()) PeerRoom = key;
	// The lobby's key does not change, so another one is not from the lobby that was agreed on.
	if (key != PeerRoom || OwnRoom.empty()) return;
	if (message[0]) RoomHeard = true;
	else Tell_Room();
}


void PrivateLinkClass::ImplType::Pump_Relay(TimeType now)
{
	if (!Relay->Connected()) {
		if (State == PrivatePhase::CONNECTED || State == PrivatePhase::ROOM) Fail(Relay_Error_Text(RelayError::LOST));
		return;
	}
	if (now >= NextPing && State != PrivatePhase::ROOM) {
		std::uint8_t const number[] = {++Question};
		if (!Transmit(QUESTION, number)) {
			Fail(Relay_Error_Text(RelayError::LOST));
			return;
		}
		AskedAt[Question] = now;
		NextPing = now + (Asked < MEASURE_COUNT ? MEASURE_BEAT : HEARTBEAT);
		if (Asked < MEASURE_COUNT) Asked++;
	}

	BytesType wire;
	BytesType plain;
	for (int n = 0; n < 64 && Relay->Receive(wire); n++) {
		if (wire.size() > 1100 || !Seal.Open(wire, plain) || plain.empty()) continue;
		if (plain[0] == QUESTION && plain.size() == 2) {
			if (!Transmit(ANSWER, ViewType(plain).subspan(1))) {
				Fail(Relay_Error_Text(RelayError::LOST));
				return;
			}
		} else if (plain[0] == ANSWER && plain.size() == 2) {
			TimeType const trip = now - AskedAt[plain[1]];
			if (trip < LAST_REPLY && (RoundTrip < 0 || trip < static_cast<TimeType>(RoundTrip))) RoundTrip = static_cast<int>(trip);
			// A relay notification alone proves neither direction of the encrypted link.
			Notes.reset();
			Outgoing.clear();
			if (State != PrivatePhase::ROOM) Enter(PrivatePhase::CONNECTED, LAST_REPLY);
		} else if (plain[0] == DATA && plain.size() > 1 && State == PrivatePhase::CONNECTED && Received.size() < 64) {
			Received.emplace_back(plain.begin() + 1, plain.end());
		} else if (plain[0] == ROOM && (State == PrivatePhase::CONNECTED || State == PrivatePhase::ROOM)) {
			Take_Room(ViewType(plain).subspan(1));
			if (State == PrivatePhase::FAILED) return;
		}
	}
	if (State != PrivatePhase::CONNECTED || OwnRoom.empty()) return;
	if (RoomHeard && !PeerRoom.empty() && Relay->Bridge_Port()) {
		// The other side may miss the last word, so it goes out a few times; what is asked later is still answered.
		for (int n = 0; n < 3; n++) if (!Tell_Room()) return;
		Received.clear();
		State = PrivatePhase::ROOM;
		Deadline = FOREVER;
	} else if (now >= NextRoom) {
		NextRoom = now + ROOM_BEAT;
		Tell_Room();
	}
}


void PrivateLinkClass::ImplType::Tick(void)
{
	if (State == PrivatePhase::IDLE || State == PrivatePhase::FAILED) return;
	TimeType const now = Services.Now();
	if (now >= Deadline) {
		Fail(State == PrivatePhase::CONNECTED ? Relay_Error_Text(RelayError::LOST) : "Private Play timed out. Make a new invite.");
		return;
	}
	Relay->Tick();
	if (Relay->Error() != RelayError::NONE) {
		Fail(Relay_Error_Text(Relay->Error()));
		return;
	}
	if (State == PrivatePhase::LOGIN && !Relay->Local_Id().empty()) Start_Notes();
	if (Notes && !RandomFailed) {
		Notes->Tick(now);
		if (State == PrivatePhase::CHOOSING && !Notes->Is_Choosing()) {
			for (auto const & server : Notes->Report()) {
				if (server.IsWorking) Room.ServerIds.push_back(server.Id);
			}
			std::sort(Room.ServerIds.begin(), Room.ServerIds.end());
			Code = Format_Invite(Room, InviteKind::EPIC);
			if (Code.empty()) {
				Fail("No invitation server answered.");
				return;
			}
			Enter(PrivatePhase::WAITING, 300000);
		}
		if (Incoming) Finish_Note();
		if (Notes && !Outgoing.empty() && now >= NextPost) {
			Notes->Post(Tag, Outgoing);
			NextPost = now + RESEND;
		}
	}
	if (RandomFailed) {
		Fail("Windows could not supply random bytes.");
		return;
	}
	if (State == PrivatePhase::LINKING || State == PrivatePhase::CONNECTED || State == PrivatePhase::ROOM) Pump_Relay(now);
}


PrivateLinkClass::PrivateLinkClass(LinkSetupType const & setup) :
	PrivateLinkClass(setup, {Open_Epic_Relay, Open_Web_Socket, GetTickCount64})
{
}


PrivateLinkClass::PrivateLinkClass(LinkSetupType const & setup, PrivateServicesType services) :
	Impl(std::make_unique<ImplType>(setup, std::move(services)))
{
}


PrivateLinkClass::~PrivateLinkClass(void) = default;


bool PrivateLinkClass::Valid_Invite(std::string_view text, LinkSetupType const & setup)
{
	return(Read_Invite(text, setup).has_value());
}


bool PrivateLinkClass::Host(void)
{
	return(Impl->State == PrivatePhase::IDLE && Impl->Begin(true));
}


bool PrivateLinkClass::Join(std::string_view invite)
{
	if (Impl->State != PrivatePhase::IDLE) return(false);
	auto room = Read_Invite(invite, Impl->Setup);
	if (!room) return(Impl->Fail("Use a Private Play invite from the same game version and rules."));
	Impl->Room = std::move(*room);
	return(Impl->Begin(false));
}


bool PrivateLinkClass::Accept(void)
{
	auto & link = *Impl;
	if (link.State != PrivatePhase::APPROVAL) return(false);
	if (link.Services.Now() >= link.Deadline) return(link.Fail("This request expired. Make a new invite."));

	std::array<std::uint8_t, SOCKET_SIZE> socket{};
	link.Random(socket);
	if (link.RandomFailed) return(link.Fail("Windows could not supply random bytes."));
	link.Socket = Hex_Encode(socket);
	auto const id = link.Relay->Local_Id();
	BytesType response(id.begin(), id.end());
	response.insert(response.end(), socket.begin(), socket.end());
	auto message = link.Shake->Write(Pad_Note(response, HandshakeClass::OVERHEAD));
	if (!message) return(link.Fail("Could not answer the private request."));
	link.Outgoing = std::move(*message);
	return(link.Pair());
}


void PrivateLinkClass::Tick(void)
{
	Impl->Tick();
}


PrivatePhase PrivateLinkClass::Phase(void) const
{
	return(Impl->State);
}


std::string const & PrivateLinkClass::Invite(void) const
{
	return(Impl->Code);
}


std::string const & PrivateLinkClass::Confirmation(void) const
{
	return(Impl->Confirmation);
}


char const * PrivateLinkClass::Error_Text(void) const
{
	return(Impl->Error);
}


int PrivateLinkClass::Round_Trip(void) const
{
	return(Impl->RoundTrip);
}


bool PrivateLinkClass::Send(ViewType data)
{
	if (Impl->State != PrivatePhase::CONNECTED || data.empty() || data.size() > MAX_DATA) return(false);
	if (!Impl->Relay->Connected() || !Impl->Transmit(DATA, data)) return(Impl->Fail(Relay_Error_Text(RelayError::LOST)));
	return(true);
}


bool PrivateLinkClass::Receive(BytesType & data)
{
	if (Impl->State != PrivatePhase::CONNECTED || Impl->Received.empty()) return(false);
	data = std::move(Impl->Received.front());
	Impl->Received.pop_front();
	return(true);
}


bool PrivateLinkClass::Open_Room(std::string_view key)
{
	if (Impl->State != PrivatePhase::CONNECTED || !Impl->OwnRoom.empty() || !Valid_Room_Key(key) || !Impl->Relay->Open_Bridge()) return(false);
	Impl->OwnRoom = key;
	return(true);
}


std::string const & PrivateLinkClass::Room_Key(void) const
{
	return(Impl->PeerRoom);
}


int PrivateLinkClass::Room_Port(void) const
{
	return(Impl->State == PrivatePhase::ROOM ? Impl->Relay->Bridge_Port() : 0);
}


bool PrivateLinkClass::Hand_Over(unsigned long process)
{
	bool const done = Impl->State == PrivatePhase::ROOM && Impl->Relay->Hand_Over(process);
	Impl->Fail("The match has the connection.");
	return(done);
}

}
