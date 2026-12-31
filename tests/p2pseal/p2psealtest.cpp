/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/


// The two handshakes against published vectors, the seal on datagrams, the check code, invites and
// what is derived from them, and the padding of notes.

#include "p2pinvite.h"
#include "p2pseal.h"

#include <algorithm>
#include <cstdio>
#include <random>
#include <set>

using namespace P2P;

namespace {

int Failures = 0;
std::mt19937_64 Generator(7101);


void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}


void Random_Bytes(std::span<std::uint8_t> bytes)
{
	for (std::uint8_t & byte : bytes) byte = static_cast<std::uint8_t>(Generator());
}


BytesType Junk(std::size_t size)
{
	BytesType bytes(size);
	Random_Bytes(bytes);
	return(bytes);
}


BytesType From_Hex(std::string_view text)
{
	auto const digit = [](char c) {return(c <= '9' ? c - '0' : c - 'a' + 10);};
	BytesType bytes;
	for (std::size_t at = 0; at + 1 < text.size(); at += 2) bytes.push_back(static_cast<std::uint8_t>(digit(text[at]) * 16 + digit(text[at + 1])));
	return(bytes);
}


KeyType Key_From_Hex(std::string_view text)
{
	KeyType key{};
	std::ranges::copy(From_Hex(text), key.begin());
	return(key);
}


//---------------------------------------------------------------------------------------
// Published vectors: tests/vectors/cacophony.txt of the snow library, from the Cacophony library
//---------------------------------------------------------------------------------------

struct VectorType
{
	char const * Name;
	PatternType Pattern;
	char const * Prologue;
	char const * InitiatorStatic;
	char const * InitiatorEphemeral;
	char const * InitiatorRemote;
	char const * ResponderStatic;
	char const * ResponderEphemeral;
	char const * ResponderRemote;
	char const * SharedSecret;
	char const * Hash;
	struct {
		char const * Payload;
		char const * Message;
	} Messages[6];
};

VectorType const VECTORS[] = {
	{
		"Noise_NKpsk0_25519_ChaChaPoly_BLAKE2b", PatternType::NK_PSK0,
		"4a6f686e2047616c74",
		"",
		"893e28b9dc6ca8d611ab664754b8ceb7bac5117349a4439a6b0569da977c464a",
		"31e0303fd6418d2f8c0e78b91f22e8caed0fbe48656dcf4767e4834f701b8f62",
		"4a3acbfdb163dec651dfa3194dece676d437029c62a408b4c5ea9114246e4893",
		"bbdb4cdbd309f1a1f2e1456967fe288cadd6f712d65dc7b7793d5e63da6b375b",
		"",
		"54686973206973206d7920417573747269616e20706572737065637469766521",
		"a32c665fae82ea979751627b098c45e755574719a147af4bd6bb92a790dc6dc64b33f09424aa7d21ae70c46207b5d103c715"
			"0cdc6df02dc2aa470c76647da0e0",
		{
			{"4c756477696720766f6e204d69736573",
			"ca35def5ae56cec33dc2036731ab14896bc4c75dbb07a61f879f8e3afa4c794432c362f61a0162a93280a9e1c53edb8ce748"
			"7fd12a4d1731495a24051a5afca8"},
			{"4d757272617920526f746862617264",
			"95ebc60d2b1fa672c1f46a8aa265ef51bfe38e7ccb39ec5be34069f1448088430e8d0924ed6525d4045188c3b225604c254a"
			"c2d8d33a8a3b0c7f5eb1975ba4"},
			{"462e20412e20486179656b",
			"4781e2a7bef65e0ae3da3508cf44a8b7a92880077b8e73afaef494"},
			{"4361726c204d656e676572",
			"f14b1feb6ff970fc3993f1c2383f33fa48138bfc5aa2ee89e40107"},
			{"4a65616e2d426170746973746520536179",
			"4ab72fba875b34dbc38da46b09fe1ad4d72faeb3514180d39a57b6cf22d646fcfa"},
			{"457567656e2042f6686d20766f6e2042617765726b",
			"1ca4c48531c304d8d1472124d5e082e29332d9527a743ac875b3bea0fb372f1d08168561b1"},
		},
	},
	{
		"Noise_KK_25519_ChaChaPoly_BLAKE2b", PatternType::KK,
		"4a6f686e2047616c74",
		"e61ef9919cde45dd5f82166404bd08e38bceb5dfdfded0a34c8df7ed542214d1",
		"893e28b9dc6ca8d611ab664754b8ceb7bac5117349a4439a6b0569da977c464a",
		"31e0303fd6418d2f8c0e78b91f22e8caed0fbe48656dcf4767e4834f701b8f62",
		"4a3acbfdb163dec651dfa3194dece676d437029c62a408b4c5ea9114246e4893",
		"bbdb4cdbd309f1a1f2e1456967fe288cadd6f712d65dc7b7793d5e63da6b375b",
		"6bc3822a2aa7f4e6981d6538692b3cdf3e6df9eea6ed269eb41d93c22757b75a",
		"",
		"76dbc866183c8ee7363dbf0ebab8d6355010245f9817aa78359818a03a052586d7e8b4bb2ae5622a1a61212df90af04bb2b2"
			"cc189ce0e819ba0c4970c9f71805",
		{
			{"4c756477696720766f6e204d69736573",
			"ca35def5ae56cec33dc2036731ab14896bc4c75dbb07a61f879f8e3afa4c7944f79a1d4b21fc3ea4a0c87213b8b4f0599d75"
			"8682c26a3ae5e09195a3e742bc74"},
			{"4d757272617920526f746862617264",
			"95ebc60d2b1fa672c1f46a8aa265ef51bfe38e7ccb39ec5be34069f144808843e20b1bf85731f75d7e21b5d54baaa66341de"
			"4292c3d42571c1bd7e7f1abe38"},
			{"462e20412e20486179656b",
			"25bfaa58833b07cdd6af7c07f2c51daac681a8ac0a02dd373259bd"},
			{"4361726c204d656e676572",
			"ef586cff556dec8ef0053871ff0d4bf3f2c72e842487ec6d1da69f"},
			{"4a65616e2d426170746973746520536179",
			"3265d50513550a354425d0218ba1e5f25d4994ce8990e6964398dba5982dbcbd85"},
			{"457567656e2042f6686d20766f6e2042617765726b",
			"f11c02d5c3223d7b9281b52e1b134962b91bc3bfbd1646354dab9fc19b66bf6c1e0a6f431e"},
		},
	},
};


void Test_Vector(VectorType const & vector)
{
	auto const fixed = [](char const * text) {
		return([text](std::span<std::uint8_t> bytes) {std::ranges::copy(From_Hex(text), bytes.begin());});
	};
	HandshakeSetupType const first = {vector.Pattern, true, Key_From_Hex(vector.InitiatorStatic), Key_From_Hex(vector.InitiatorRemote), Key_From_Hex(vector.SharedSecret), From_Hex(vector.Prologue)};
	HandshakeSetupType const second = {vector.Pattern, false, Key_From_Hex(vector.ResponderStatic), Key_From_Hex(vector.ResponderRemote), Key_From_Hex(vector.SharedSecret), From_Hex(vector.Prologue)};
	HandshakeClass initiator(first, fixed(vector.InitiatorEphemeral));
	HandshakeClass responder(second, fixed(vector.ResponderEphemeral));

	bool good = true;
	for (int step = 0; step < 2; step++) {
		HandshakeClass & writer = step == 0 ? initiator : responder;
		HandshakeClass & reader = step == 0 ? responder : initiator;
		std::optional<BytesType> const message = writer.Write(From_Hex(vector.Messages[step].Payload));
		good = good && message && *message == From_Hex(vector.Messages[step].Message);
		std::optional<BytesType> const payload = reader.Read(From_Hex(vector.Messages[step].Message));
		good = good && payload && *payload == From_Hex(vector.Messages[step].Payload);
	}
	std::printf("%s\n", vector.Name);
	Check(good, "both handshake messages match the published bytes");
	BytesType const hash = From_Hex(vector.Hash);
	Check(std::ranges::equal(initiator.Hash(), hash) && std::ranges::equal(responder.Hash(), hash), "the handshake hash matches at both ends");

	SealedLinkClass links[2];
	good = initiator.Split(links[0]) && responder.Split(links[1]);
	for (int step = 2; step < 6; step++) {
		BytesType const payload = From_Hex(vector.Messages[step].Payload);
		BytesType sealed, opened;
		good = good && links[step % 2].Seal(payload, sealed) && std::ranges::equal(ViewType(sealed).subspan(8), From_Hex(vector.Messages[step].Message));
		good = good && links[1 - step % 2].Open(sealed, opened) && opened == payload;
	}
	Check(good, "the sealed datagrams match, apart from the counter in front");
}


//---------------------------------------------------------------------------------------
// Handshake
//---------------------------------------------------------------------------------------

struct PairType
{
	HandshakeSetupType First;
	HandshakeSetupType Second;
};


PairType Make_Pair(PatternType pattern)
{
	KeyPairType const one = Make_Key_Pair(Random_Bytes);
	KeyPairType const two = Make_Key_Pair(Random_Bytes);
	KeyType shared;
	Random_Bytes(shared);
	BytesType const prologue = {1, 2, 3};
	if (pattern == PatternType::KK) return{{pattern, true, one.Secret, two.Public, {}, prologue}, {pattern, false, two.Secret, one.Public, {}, prologue}};
	return{{pattern, true, {}, two.Public, shared, prologue}, {pattern, false, two.Secret, {}, shared, prologue}};
}


bool First_Message_Opens(PairType const & pair)
{
	HandshakeClass initiator(pair.First, Random_Bytes);
	HandshakeClass responder(pair.Second, Random_Bytes);
	std::optional<BytesType> const message = initiator.Write({});
	return(message && responder.Read(*message));
}


void Test_Handshake(PatternType pattern)
{
	std::printf("%s\n", pattern == PatternType::KK ? "Guest to guest" : "Guest to host");
	PairType const pair = Make_Pair(pattern);
	HandshakeClass initiator(pair.First, Random_Bytes);
	HandshakeClass responder(pair.Second, Random_Bytes);
	SealedLinkClass one, two;

	Check(!responder.Write({}) && !initiator.Read(Junk(48)), "neither end acts out of turn");
	Check(!initiator.Write(Junk(HandshakeClass::MAX_PAYLOAD + 1)), "a payload over the limit is refused");
	Check(!initiator.Split(one) && !one.Is_Open(), "no link before the handshake is complete");

	BytesType const request = Junk(HandshakeClass::MAX_PAYLOAD);
	BytesType const first = initiator.Write(request).value_or(BytesType());
	Check(first.size() == request.size() + HandshakeClass::OVERHEAD, "the first message has the stated size");

	bool refused = true;
	for (std::size_t at = 0; at < first.size(); at++) {
		BytesType changed = first;
		changed[at] ^= 1 << (at % 8);
		if (responder.Read(changed)) refused = false;
	}
	for (std::size_t size = 0; size < first.size(); size += size < 60 ? 1 : 97) {
		if (responder.Read(ViewType(first).first(size)) || responder.Read(Junk(size))) refused = false;
	}
	if (responder.Read(Junk(5000)) || responder.Read(BytesType(first.size()))) refused = false;
	Check(refused, "changed, shortened and random messages are refused");
	std::optional<BytesType> const got = responder.Read(first);
	Check(got && *got == request, "the right message is still taken after them");
	Check(!responder.Read(first), "and only once");

	BytesType const second = responder.Write({}).value_or(BytesType());
	refused = true;
	for (std::size_t at = 0; at < second.size(); at++) {
		BytesType changed = second;
		changed[at] ^= 0x10;
		if (initiator.Read(changed)) refused = false;
	}
	Check(refused && !initiator.Read(first) && initiator.Read(second), "the answer is taken only as it was sent");
	Check(initiator.Hash() == responder.Hash(), "both ends have the same hash");
	Check(initiator.Split(one) && responder.Split(two), "both ends open a link");
	SealedLinkClass other;
	Check(!initiator.Split(other) && !other.Is_Open(), "a handshake opens one link only");
	BytesType sealed, opened;
	Check(one.Seal(request, sealed) && two.Open(sealed, opened) && opened == request && two.Seal(first, sealed) && one.Open(sealed, opened) && opened == first, "datagrams pass both ways");

	Check(First_Message_Opens(pair), "a fresh pair of ends agrees");
	PairType wrong = pair;
	wrong.Second.Prologue.push_back(0);
	Check(!First_Message_Opens(wrong), "different prologues do not agree");
	wrong = pair;
	wrong.First.RemotePublic = Make_Key_Pair(Random_Bytes).Public;
	Check(!First_Message_Opens(wrong), "a guest with the wrong key for the other end is refused");
	wrong = pair;
	(pattern == PatternType::KK ? wrong.First.OwnSecret : wrong.First.SharedSecret)[5] ^= 0x10;
	Check(!First_Message_Opens(wrong), "a guest without the right secret is refused");
	wrong = pair;
	wrong.First.RemotePublic = {};
	HandshakeClass zero(wrong.First, Random_Bytes);
	Check(!zero.Write({}), "a key that gives every secret the same result is refused");
}


//---------------------------------------------------------------------------------------
// Link
//---------------------------------------------------------------------------------------

struct LinkPairType
{
	SealedLinkClass One;
	SealedLinkClass Two;

	LinkPairType(void)
	{
		PairType const pair = Make_Pair(PatternType::KK);
		HandshakeClass initiator(pair.First, Random_Bytes);
		HandshakeClass responder(pair.Second, Random_Bytes);
		responder.Read(*initiator.Write({}));
		initiator.Read(*responder.Write({}));
		initiator.Split(One);
		responder.Split(Two);
	}
};


void Test_Link(void)
{
	std::printf("Link\n");
	LinkPairType pair;
	BytesType sealed, opened = {9};
	SealedLinkClass shut;
	Check(!shut.Seal({}, sealed) && !shut.Open(Junk(40), opened), "a link without keys does nothing");
	Check(!pair.One.Seal(Junk(SealedLinkClass::MAX_PLAIN + 1), sealed) && sealed.empty(), "a text over the limit is refused");

	bool good = true;
	for (std::size_t size : {std::size_t(0), std::size_t(1), std::size_t(517), SealedLinkClass::MAX_PLAIN}) {
		BytesType const plain = Junk(size);
		good = good && pair.One.Seal(plain, sealed) && sealed.size() == size + SealedLinkClass::OVERHEAD && pair.Two.Open(sealed, opened) && opened == plain;
	}
	Check(good && SealedLinkClass::OVERHEAD <= 26, "texts of every size pass, 24 bytes longer");

	pair.One.Seal(Junk(60), sealed);
	opened = {9};
	bool refused = true;
	for (std::size_t bit = 0; bit < sealed.size() * 8; bit++) {
		BytesType changed = sealed;
		changed[bit / 8] ^= 1 << (bit % 8);
		if (pair.Two.Open(changed, opened)) refused = false;
	}
	for (std::size_t size = 0; size < sealed.size(); size++) {
		if (pair.Two.Open(ViewType(sealed).first(size), opened) || pair.Two.Open(Junk(size), opened)) refused = false;
	}
	if (pair.Two.Open(BytesType(60, 0xFF), opened) || pair.Two.Open(Junk(9000), opened)) refused = false;
	if (pair.One.Open(sealed, opened)) refused = false;
	Check(refused && opened == BytesType{9}, "no changed bit, cut, junk or own datagram opens, and the output stays");
	Check(pair.Two.Open(sealed, opened), "the right datagram still opens after all of those");
	Check(!pair.Two.Open(sealed, opened), "and only once");

	// Loss, repeats and a new order, against a plain list of what was opened.
	std::vector<BytesType> sent;
	for (int count = 0; count < 12200; count++) {
		pair.One.Seal({}, sealed);
		sent.push_back(sealed);
	}
	std::set<std::uint64_t> seen;
	std::uint64_t next = 0;
	unsigned opens = 0;
	good = true;
	for (int count = 0; count < 60000; count++) {
		std::uint64_t const oldest = std::uint64_t(count) / 6;
		std::uint64_t const at = oldest + Generator() % (count % 50 == 0 ? 2100 : 1100);
		bool const expected = !seen.contains(at) && at + SealedLinkClass::WINDOW >= next;
		if (pair.Two.Open(sent[at], opened) != expected) good = false;
		if (expected) {
			seen.insert(at);
			next = std::max(next, at + 1);
			opens++;
		}
	}
	Check(good && opens > 5000 && opens < 50000, "60000 lost, repeated and reordered datagrams count as a plain list says");

	LinkPairType edge;
	sent.clear();
	for (int count = 0; count < 4000; count++) {
		edge.One.Seal({}, sealed);
		sent.push_back(sealed);
	}
	good = edge.Two.Open(sent[1024], opened) && !edge.Two.Open(sent[0], opened) && edge.Two.Open(sent[1], opened) && !edge.Two.Open(sent[1], opened);
	good = good && edge.Two.Open(sent[3999], opened) && !edge.Two.Open(sent[2975], opened) && edge.Two.Open(sent[2976], opened) && !edge.Two.Open(sent[1024], opened);
	Check(good, "the window reaches exactly 1024 datagrams back, also after a jump");
}


//---------------------------------------------------------------------------------------
// Check code
//---------------------------------------------------------------------------------------

// Whether any of the keys that went in is still found in the object.
void Test_Wiping(void)
{
	std::printf("Wiping\n");
	alignas(HandshakeClass) static std::uint8_t memory[2][sizeof(HandshakeClass)];
	auto holds = [](int index, std::uint8_t fill) {
		BytesType const secret(16, fill);
		return(std::search(std::begin(memory[index]), std::end(memory[index]), secret.begin(), secret.end()) != std::end(memory[index]));
	};
	auto filled = [](std::uint8_t fill) {return([fill](std::span<std::uint8_t> out) {std::fill(out.begin(), out.end(), fill);});};

	KeyPairType const host = Make_Key_Pair(filled(0x51));
	HandshakeSetupType guest_setup, host_setup;
	guest_setup.Initiator = true;
	guest_setup.RemotePublic = host.Public;
	guest_setup.SharedSecret.fill(0x52);
	host_setup.OwnSecret = host.Secret;
	host_setup.SharedSecret.fill(0x52);
	HandshakeClass * one = new (memory[0]) HandshakeClass(guest_setup, filled(0x53));
	HandshakeClass * two = new (memory[1]) HandshakeClass(host_setup, filled(0x54));
	bool const before = holds(0, 0x52) && holds(0, 0x53) && holds(1, 0x51) && holds(1, 0x52) && holds(1, 0x54);

	SealedLinkClass link_one, link_two;
	bool const done = two->Read(*one->Write({})) && one->Read(*two->Write({})) && one->Split(link_one) && two->Split(link_two);
	bool const after = holds(0, 0x52) || holds(0, 0x53) || holds(1, 0x51) || holds(1, 0x52) || holds(1, 0x54);
	Check(before && done && !after, "a handshake keeps no key once its link is open");
	one->~HandshakeClass();
	two->~HandshakeClass();
}


void Test_Check_Code(void)
{
	std::printf("Check code\n");
	std::array<std::uint8_t, 64> hash;
	KeyType one, two;
	Random_Bytes(hash);
	Random_Bytes(one);
	Random_Bytes(two);
	std::string const code = Check_Code(hash, one, two);
	Check(code.size() == 6 && std::ranges::all_of(code, [](char c) {return(c >= '0' && c <= '9');}), "the code has six digits");

	std::set<std::string> codes = {code};
	for (std::uint8_t * byte : {&hash[0], &hash[63], &one[0], &one[31], &two[0], &two[31]}) {
		*byte ^= 1;
		codes.insert(Check_Code(hash, one, two));
		*byte ^= 1;
	}
	Check(codes.size() == 7 && Check_Code(hash, one, two) == code, "it depends on the hash and on both ends' bytes");

	KeyType const commitment = Commit_Check(one);
	Check(commitment != one && commitment == Commit_Check(one) && commitment != Commit_Check(two), "the commitment holds for one value only");

	int low = 0;
	for (int count = 0; count < 20000; count++) {
		Random_Bytes(two);
		if (Check_Code(hash, one, two) < "100000") low++;
	}
	Check(low > 1800 && low < 2200, "codes that begin with zero are as common as others");
}


//---------------------------------------------------------------------------------------
// Invite
//---------------------------------------------------------------------------------------

InviteType Sample_Invite(void)
{
	InviteType invite;
	for (std::size_t at = 0; at < invite.HostKey.size(); at++) invite.HostKey[at] = static_cast<std::uint8_t>(at + 1);
	for (std::size_t at = 0; at < invite.Secret.size(); at++) invite.Secret[at] = static_cast<std::uint8_t>(0xF0 - at);
	invite.Build = 0x80000123u;
	invite.Rules = 0xCAFEF00Du;
	invite.ServerIds = {1, 7, 18};
	invite.CustomServer = "relay.example:8443/a";
	return(invite);
}


void Test_Invite(void)
{
	std::printf("Invite\n");
	InviteType const invite = Sample_Invite();
	std::string const text = Format_Invite(invite);
	Check(text == "TSJ1P-AQIDBAUGBwgJCgsMDQ4PEBESExQVFhcYGRobHB0eHyDw7-7t7Ovq6ejn5uXk4-LhIwEAgA3w_soDAQcScmVsYXkuZXhhbXBsZTo4NDQzL2E", "the text is the one other builds expect");
	Check(Parse_Invite(text) == invite, "it round trips");

	InviteType full = invite;
	full.ServerIds = {1, 2, 3, 254, 255};
	full.CustomServer.assign(InviteType::MAX_CUSTOM, 'x');
	Check(Format_Invite(full).size() == MAX_INVITE && Parse_Invite(Format_Invite(full)) == full, "the largest invite has 128 characters");
	InviteType small = invite;
	small.ServerIds = {1, 2, 3, 4, 5};
	small.CustomServer.clear();
	Check(Format_Invite(small).size() == 89 && Parse_Invite(Format_Invite(small)) == small, "one with five servers of the list has 89");
	small.ServerIds.clear();
	Check(Parse_Invite(Format_Invite(small)) == small, "one without servers round trips");

	bool refused = true;
	for (std::vector<std::uint8_t> const & servers : {std::vector<std::uint8_t>{1, 2, 3, 4, 5, 6}, {2, 1}, {3, 3}, {0, 1}}) {
		InviteType bad = invite;
		bad.ServerIds = servers;
		if (!Format_Invite(bad).empty()) refused = false;
	}
	for (std::string const & server : {std::string(30, 'x'), std::string("Relay.example"), std::string("wss://a"), std::string("a b"), std::string("a:0"), std::string("a:065"), std::string("a:65536"), std::string("a:"),
			std::string("a:99999999"), std::string("a@b"), std::string("a/?q"), std::string(".a"), std::string("-a"), std::string("/a"), std::string(":80"), std::string("a\0b", 3), std::string("a/\n"), std::string("\xC3\xA9")}) {
		InviteType bad = invite;
		bad.CustomServer = server;
		if (!Format_Invite(bad).empty()) refused = false;
	}
	Check(refused, "server lists and names outside the limits are refused");
	bool taken = true;
	for (char const * server : {"a", "a:1", "a:65535", "1.2.3.4:443/x_y/z-1", "a/"}) {
		InviteType good = invite;
		good.CustomServer = server;
		if (Parse_Invite(Format_Invite(good)) != good) taken = false;
	}
	Check(taken, "names, ports and paths within them are taken");

	// Whatever is taken after one change is another invite in its own only spelling.
	bool strict = true;
	unsigned others = 0;
	for (InviteType const & source : {invite, full, small}) {
		std::string const original = Format_Invite(source);
		for (std::size_t at = 0; at < original.size(); at++) {
			for (int c = 0; c < 256; c++) {
				std::string changed = original;
				changed[at] = static_cast<char>(c);
				std::optional<InviteType> const got = Parse_Invite(changed);
				if (!got || changed == original) continue;
				others++;
				if (*got == source || Format_Invite(*got) != changed) strict = false;
			}
		}
		for (std::string const & extra : {std::string("A"), std::string("="), std::string(" "), std::string("\n"), std::string(1, '\0')}) {
			if (Parse_Invite(original + extra) == source || Parse_Invite(extra + original)) strict = false;
		}
		for (std::size_t size = 0; size < original.size(); size++) {
			std::optional<InviteType> const got = Parse_Invite(original.substr(0, size));
			if (got && (*got == source || Format_Invite(*got) != original.substr(0, size))) strict = false;
		}
	}
	Check(strict && others > 1000, "no other text gives the same invite");
	Check(!Parse_Invite({}) && !Parse_Invite("TSJ1P-") && !Parse_Invite(std::string(100000, 'A')) && !Parse_Invite("TSJ1C-" + text.substr(6)), "empty, long and other kinds of text are refused");

	bool steady = true;
	for (int count = 0; count < 200000; count++) {
		std::string noise = "TSJ1P-";
		for (std::size_t size = Generator() % 130; size > 0; size--) noise.push_back(text[6 + Generator() % (text.size() - 6)]);
		std::optional<InviteType> const got = Parse_Invite(noise);
		if (got && Format_Invite(*got) != noise) steady = false;
	}
	Check(steady, "200000 random texts are refused or have their only spelling");
}


void Test_Meeting_Places(void)
{
	std::printf("Meeting places\n");
	RoomSecretType secret = Sample_Invite().Secret;
	KeyType shared;
	Random_Bytes(shared);
	Check(Room_Tag(secret) == "5646905d6f1e9062928f47269a13895e12c11c0afe8951010920254a66626e29" && Room_Kind(secret) == 25527, "room tag and kind are the ones other builds expect");
	KeyType pair{};
	pair[0] = 1;
	Check(Pair_Tag(pair, 20809) == "7cc230a3be80d6d4a1561c6d9fa08f8e9ee273c43698a7a0c9adc103e684aa8c", "so is a pair's tag");

	std::set<std::string> tags;
	for (std::uint32_t day = 20000; day < 21000; day++) tags.insert(Pair_Tag(shared, day));
	for (std::size_t bit = 0; bit < 128; bit++) {
		secret[bit / 8] ^= 1 << (bit % 8);
		tags.insert(Room_Tag(secret));
		secret[bit / 8] ^= 1 << (bit % 8);
	}
	Check(tags.size() == 1128 && std::ranges::all_of(tags, [](std::string const & tag) {return(tag.size() == 64 && tag.find_first_not_of("0123456789abcdef") == std::string::npos);}), "every day and every secret has a tag of its own");
	Check(Room_Shared_Secret(secret) != Derive_Key(secret, "OpenTS room tag"), "the tag is not the room's part in the handshake");

	std::set<int> kinds;
	for (int count = 0; count < 200000; count++) {
		Random_Bytes(secret);
		kinds.insert(Room_Kind(secret));
	}
	bool allowed = true;
	for (int kind : kinds) {
		if (kind < 20000 || kind > 29999 || kind == 20001 || (kind >= 22000 && kind <= 22999)) allowed = false;
	}
	Check(allowed && kinds.size() == 8999, "all 8999 allowed kinds come up and no other");
}


void Test_Notes(void)
{
	std::printf("Notes\n");
	bool good = true;
	for (std::size_t overhead : {SealedLinkClass::OVERHEAD, HandshakeClass::OVERHEAD}) {
		std::size_t const room = NOTE_SIZE - overhead - NOTE_LENGTH_SIZE;
		for (std::size_t size : {std::size_t(0), std::size_t(1), std::size_t(255), std::size_t(256), room}) {
			BytesType const plain = Junk(size);
			BytesType const padded = Pad_Note(plain, overhead);
			if (padded.size() + overhead != NOTE_SIZE || Unpad_Note(padded) != plain) good = false;
		}
		if (!Pad_Note(Junk(room + 1), overhead).empty()) good = false;
	}
	Check(good, "texts of every size give notes of one size");
	Check(Pad_Note({}, NOTE_SIZE).empty() && Pad_Note({}, SIZE_MAX).empty(), "an overhead that leaves no room is refused");

	PairType const setup = Make_Pair(PatternType::NK_PSK0);
	HandshakeClass guest(setup.First, Random_Bytes);
	LinkPairType link;
	BytesType sealed;
	std::optional<BytesType> const request = guest.Write(Pad_Note(Junk(40), HandshakeClass::OVERHEAD));
	Check(request && request->size() == NOTE_SIZE && link.One.Seal(Pad_Note(Junk(3), SealedLinkClass::OVERHEAD), sealed) && sealed.size() == NOTE_SIZE, "a handshake and a sealed text look alike in size");

	BytesType bad = Pad_Note(Junk(10), 24);
	bad.back() = 1;
	BytesType longer = Pad_Note({}, 24);
	longer[0] = longer[1] = 0xFF;
	Check(!Unpad_Note(bad) && !Unpad_Note(longer) && !Unpad_Note({}) && !Unpad_Note(BytesType(1)) && !Unpad_Note(BytesType(NOTE_SIZE + 1)), "false lengths, loose bytes and wrong sizes are refused");
}

}


int main(void)
{
	for (VectorType const & vector : VECTORS) Test_Vector(vector);
	Test_Handshake(PatternType::NK_PSK0);
	Test_Handshake(PatternType::KK);
	Test_Link();
	Test_Wiping();
	Test_Check_Code();
	Test_Invite();
	Test_Meeting_Places();
	Test_Notes();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
