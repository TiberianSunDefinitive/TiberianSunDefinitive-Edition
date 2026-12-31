/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "p2pseal.h"

#include "monocypher.h"

#include <algorithm>
#include <cstdio>
#include <limits>

namespace P2P {

namespace {

std::size_t const TAG_SIZE = 16;
std::size_t const COUNTER_SIZE = 8;

using HashType = std::array<std::uint8_t, 64>;
using NonceType = std::array<std::uint8_t, COUNTER_SIZE>;


template<class T> void Wipe(T & secret)
{
	crypto_wipe(secret.data(), secret.size());
}


ViewType Text_View(std::string_view text)
{
	return(ViewType(reinterpret_cast<std::uint8_t const *>(text.data()), text.size()));
}


NonceType Store_Counter(std::uint64_t value)
{
	NonceType bytes;
	for (std::uint8_t & byte : bytes) {
		byte = static_cast<std::uint8_t>(value);
		value >>= 8;
	}
	return(bytes);
}


std::uint64_t Load_Counter(ViewType bytes)
{
	std::uint64_t value = 0;
	for (std::size_t at = COUNTER_SIZE; at-- > 0;) value = (value << 8) | bytes[at];
	return(value);
}


// Noise's ChaChaPoly: the text, then the tag. The nonce is the counter, low byte first.
void Encrypt_Text(KeyType const & key, std::uint64_t counter, ViewType associated, ViewType plain, std::uint8_t * out)
{
	crypto_aead_ctx context;
	crypto_aead_init_djb(&context, key.data(), Store_Counter(counter).data());
	crypto_aead_write(&context, out, out + plain.size(), associated.data(), associated.size(), plain.data(), plain.size());
	crypto_wipe(&context, sizeof(context));
}


// Writes nothing unless the tag is right. The sealed text has at least the size of a tag.
bool Decrypt_Text(KeyType const & key, std::uint64_t counter, ViewType associated, ViewType sealed, std::uint8_t * out)
{
	std::size_t const size = sealed.size() - TAG_SIZE;
	crypto_aead_ctx context;
	crypto_aead_init_djb(&context, key.data(), Store_Counter(counter).data());
	bool const good = crypto_aead_read(&context, out, sealed.data() + size, associated.data(), associated.size(), sealed.data(), size) == 0;
	crypto_wipe(&context, sizeof(context));
	return(good);
}


HashType Keyed_Hash(HashType const & key, ViewType first, ViewType second = {})
{
	std::size_t const BLOCK = 128;
	std::array<std::uint8_t, BLOCK> pad;
	HashType hash;
	crypto_blake2b_ctx context;

	pad.fill(0x36);
	for (std::size_t at = 0; at < key.size(); at++) pad[at] ^= key[at];
	crypto_blake2b_init(&context, hash.size());
	crypto_blake2b_update(&context, pad.data(), pad.size());
	crypto_blake2b_update(&context, first.data(), first.size());
	crypto_blake2b_update(&context, second.data(), second.size());
	crypto_blake2b_final(&context, hash.data());

	for (std::uint8_t & byte : pad) byte ^= 0x36 ^ 0x5C;
	crypto_blake2b_init(&context, hash.size());
	crypto_blake2b_update(&context, pad.data(), pad.size());
	crypto_blake2b_update(&context, hash.data(), hash.size());
	crypto_blake2b_final(&context, hash.data());

	Wipe(pad);
	return(hash);
}


template<std::size_t COUNT> std::array<HashType, COUNT> Expand(HashType const & chain, ViewType input)
{
	std::array<HashType, COUNT> out;
	HashType secret = Keyed_Hash(chain, input);
	for (std::size_t at = 0; at < COUNT; at++) {
		std::uint8_t const number = static_cast<std::uint8_t>(at + 1);
		out[at] = Keyed_Hash(secret, at == 0 ? ViewType() : ViewType(out[at - 1]), ViewType(&number, 1));
	}
	Wipe(secret);
	return(out);
}

}


KeyPairType Make_Key_Pair(RandomType const & random)
{
	KeyPairType pair;
	random(pair.Secret);
	crypto_x25519_public_key(pair.Public.data(), pair.Secret.data());
	return(pair);
}


KeyType Derive_Key(ViewType secret, std::string_view label, ViewType context)
{
	KeyType key;
	std::uint8_t const end = 0;
	crypto_blake2b_ctx hash;
	crypto_blake2b_keyed_init(&hash, key.size(), secret.data(), secret.size());
	crypto_blake2b_update(&hash, Text_View(label).data(), label.size());
	crypto_blake2b_update(&hash, &end, 1);
	crypto_blake2b_update(&hash, context.data(), context.size());
	crypto_blake2b_final(&hash, key.data());
	return(key);
}


//---------------------------------------------------------------------------------------
// The link
//---------------------------------------------------------------------------------------

SealedLinkClass::~SealedLinkClass(void)
{
	Wipe(SendKey);
	Wipe(ReceiveKey);
}


bool SealedLinkClass::Seal(ViewType plain, BytesType & out)
{
	if (!Ready || plain.size() > MAX_PLAIN || Sent == std::numeric_limits<std::uint64_t>::max()) return(false);

	BytesType datagram(plain.size() + OVERHEAD);
	std::ranges::copy(Store_Counter(Sent), datagram.begin());
	Encrypt_Text(SendKey, Sent, {}, plain, datagram.data() + COUNTER_SIZE);
	Sent++;
	out = std::move(datagram);
	return(true);
}


bool SealedLinkClass::Open(ViewType datagram, BytesType & out)
{
	if (!Ready || datagram.size() < OVERHEAD || datagram.size() > MAX_PLAIN + OVERHEAD) return(false);

	std::uint64_t const counter = Load_Counter(datagram);
	if (counter == std::numeric_limits<std::uint64_t>::max()) return(false);
	if (counter < Next && (Next - counter > WINDOW || Seen[counter % WINDOW])) return(false);

	BytesType plain(datagram.size() - OVERHEAD);
	if (!Decrypt_Text(ReceiveKey, counter, {}, datagram.subspan(COUNTER_SIZE), plain.data())) return(false);

	if (counter >= Next) {
		if (counter - Next >= WINDOW) {
			Seen.reset();
		} else {
			for (std::uint64_t skipped = Next; skipped < counter; skipped++) Seen.reset(skipped % WINDOW);
		}
		Next = counter + 1;
	}
	Seen.set(counter % WINDOW);
	out = std::move(plain);
	return(true);
}


//---------------------------------------------------------------------------------------
// The handshake
//---------------------------------------------------------------------------------------

KeyPairType::~KeyPairType(void)
{
	Wipe(Secret);
}


HandshakeClass::StateType::~StateType(void)
{
	Wipe(Chain);
	Wipe(Key);
}


void HandshakeClass::StateType::Mix_Hash(ViewType data)
{
	crypto_blake2b_ctx context;
	crypto_blake2b_init(&context, Hash.size());
	crypto_blake2b_update(&context, Hash.data(), Hash.size());
	crypto_blake2b_update(&context, data.data(), data.size());
	crypto_blake2b_final(&context, Hash.data());
}


void HandshakeClass::StateType::Mix_Key(ViewType input)
{
	std::array<HashType, 2> parts = Expand<2>(Chain, input);
	Chain = parts[0];
	std::copy_n(parts[1].begin(), Key.size(), Key.begin());
	Nonce = 0;
	for (HashType & part : parts) Wipe(part);
}


void HandshakeClass::StateType::Mix_Key_And_Hash(ViewType input)
{
	std::array<HashType, 3> parts = Expand<3>(Chain, input);
	Chain = parts[0];
	Mix_Hash(parts[1]);
	std::copy_n(parts[2].begin(), Key.size(), Key.begin());
	Nonce = 0;
	for (HashType & part : parts) Wipe(part);
}


void HandshakeClass::StateType::Encrypt(ViewType plain, BytesType & out)
{
	std::size_t const start = out.size();
	out.resize(start + plain.size() + TAG_SIZE);
	Encrypt_Text(Key, Nonce++, Hash, plain, out.data() + start);
	Mix_Hash(ViewType(out).subspan(start));
}


bool HandshakeClass::StateType::Decrypt(ViewType sealed, BytesType & out)
{
	out.resize(sealed.size() - TAG_SIZE);
	if (!Decrypt_Text(Key, Nonce++, Hash, sealed, out.data())) return(false);
	Mix_Hash(sealed);
	return(true);
}


HandshakeClass::HandshakeClass(HandshakeSetupType const & setup, RandomType const & random) :
	Setup(setup),
	Ephemeral(Make_Key_Pair(random))
{
	bool const known = Setup.Pattern == PatternType::KK;
	std::string_view const name = known ? "Noise_KK_25519_ChaChaPoly_BLAKE2b" : "Noise_NKpsk0_25519_ChaChaPoly_BLAKE2b";
	std::ranges::copy(name, State.Hash.begin());
	State.Chain = State.Hash;
	State.Mix_Hash(Setup.Prologue);

	KeyType own_public;
	crypto_x25519_public_key(own_public.data(), Setup.OwnSecret.data());
	if (known) State.Mix_Hash(Setup.Initiator ? own_public : Setup.RemotePublic);
	State.Mix_Hash(Setup.Initiator ? Setup.RemotePublic : own_public);
}


HandshakeSetupType::~HandshakeSetupType(void)
{
	Wipe(OwnSecret);
	Wipe(SharedSecret);
}


// False if the other end's key is one that gives the same result with every secret.
bool HandshakeClass::Mix_Shared(StateType & state, KeyType const & secret, KeyType const & remote) const
{
	KeyType shared;
	KeyType const zero{};
	crypto_x25519(shared.data(), secret.data(), remote.data());
	bool const good = crypto_verify32(shared.data(), zero.data()) != 0;
	if (good) state.Mix_Key(shared);
	Wipe(shared);
	return(good);
}


// The keys of the message now due, up to its payload.
bool HandshakeClass::Mix_Message(StateType & state, KeyType const & sender_ephemeral, KeyType const & remote_ephemeral) const
{
	bool const known = Setup.Pattern == PatternType::KK;
	if (!known && Step == 0) state.Mix_Key_And_Hash(Setup.SharedSecret);
	state.Mix_Hash(sender_ephemeral);
	if (!known) state.Mix_Key(sender_ephemeral);

	if (Step == 0) {
		if (!(Setup.Initiator ? Mix_Shared(state, Ephemeral.Secret, Setup.RemotePublic) : Mix_Shared(state, Setup.OwnSecret, remote_ephemeral))) return(false);
		return(!known || Mix_Shared(state, Setup.OwnSecret, Setup.RemotePublic));
	}
	if (!Mix_Shared(state, Ephemeral.Secret, remote_ephemeral)) return(false);
	return(!known || (Setup.Initiator ? Mix_Shared(state, Setup.OwnSecret, remote_ephemeral) : Mix_Shared(state, Ephemeral.Secret, Setup.RemotePublic)));
}


std::optional<BytesType> HandshakeClass::Write(ViewType payload)
{
	if (!Is_Own_Turn() || payload.size() > MAX_PAYLOAD) return(std::nullopt);

	StateType state = State;
	if (!Mix_Message(state, Ephemeral.Public, RemoteEphemeral)) return(std::nullopt);
	BytesType message(Ephemeral.Public.begin(), Ephemeral.Public.end());
	state.Encrypt(payload, message);
	State = state;
	Step++;
	return(message);
}


std::optional<BytesType> HandshakeClass::Read(ViewType message)
{
	if (Is_Own_Turn() || Is_Complete() || message.size() < OVERHEAD || message.size() > MAX_PAYLOAD + OVERHEAD) return(std::nullopt);

	StateType state = State;
	KeyType remote;
	BytesType payload;
	std::copy_n(message.begin(), remote.size(), remote.begin());
	if (!Mix_Message(state, remote, remote) || !state.Decrypt(message.subspan(remote.size()), payload)) return(std::nullopt);
	RemoteEphemeral = remote;
	State = state;
	Step++;
	return(payload);
}


bool HandshakeClass::Split(SealedLinkClass & link)
{
	if (!Is_Complete() || Taken || link.Ready) return(false);

	std::array<HashType, 2> parts = Expand<2>(State.Chain, {});
	std::copy_n(parts[Setup.Initiator ? 0 : 1].begin(), link.SendKey.size(), link.SendKey.begin());
	std::copy_n(parts[Setup.Initiator ? 1 : 0].begin(), link.ReceiveKey.size(), link.ReceiveKey.begin());
	for (HashType & part : parts) Wipe(part);
	link.Ready = true;
	Taken = true;
	Wipe(Setup.OwnSecret);
	Wipe(Setup.SharedSecret);
	Wipe(Ephemeral.Secret);
	Wipe(State.Chain);
	Wipe(State.Key);
	return(true);
}


//---------------------------------------------------------------------------------------
// The check code
//---------------------------------------------------------------------------------------

KeyType Commit_Check(KeyType const & initiator_random)
{
	return(Derive_Key(initiator_random, "OpenTS check commitment"));
}


std::string Check_Code(std::array<std::uint8_t, 64> const & hash, KeyType const & initiator_random, KeyType const & responder_random)
{
	BytesType context(responder_random.begin(), responder_random.end());
	context.insert(context.end(), hash.begin(), hash.end());
	std::uint64_t const number = Load_Counter(Derive_Key(initiator_random, "OpenTS check code", context)) % 1000000;
	char text[8];
	std::snprintf(text, sizeof(text), "%06u", static_cast<unsigned>(number));
	return(text);
}

}
