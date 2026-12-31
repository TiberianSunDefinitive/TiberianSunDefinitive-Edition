/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Keys and encryption of a direct link: the Noise handshake two players run, and the seal on every
// datagram after it. Random bytes are handed in, and what arrives counts for nothing until it is
// authenticated.

#pragma once

#include "p2ptypes.h"

#include <bitset>
#include <optional>
#include <string>
#include <string_view>

namespace P2P {

struct KeyPairType
{
	KeyType Secret{};
	KeyType Public{};

	~KeyPairType(void);
};

KeyPairType Make_Key_Pair(RandomType const & random);

// One key or tag for each label and context, none of which reveals the secret or another one.
// The secret has 16 to 64 bytes and the label no zero byte.
KeyType Derive_Key(ViewType secret, std::string_view label, ViewType context = {});


// Both ends of an encrypted link after its handshake. A default one is shut until Split fills it.
// It cannot be copied, because two copies would use a counter twice.
class SealedLinkClass
{
	public:
		static constexpr std::size_t OVERHEAD = 24;		// The counter and the tag.
		static constexpr std::size_t MAX_PLAIN = 2048;
		static constexpr std::size_t WINDOW = 1024;

		SealedLinkClass(void) = default;
		~SealedLinkClass(void);
		SealedLinkClass(SealedLinkClass const &) = delete;
		SealedLinkClass & operator = (SealedLinkClass const &) = delete;

		bool Is_Open(void) const {return(Ready);}

		// False if the text is too long or the link is not open.
		bool Seal(ViewType plain, BytesType & out);

		// True once for each datagram the other end sealed, in any order within the window.
		// Anything else changes neither the link nor the output.
		bool Open(ViewType datagram, BytesType & out);

	private:
		friend class HandshakeClass;

		KeyType SendKey{};
		KeyType ReceiveKey{};
		std::uint64_t Sent = 0;
		std::uint64_t Next = 0;
		std::bitset<WINDOW> Seen;
		bool Ready = false;
};


enum class PatternType {
	NK_PSK0,		// A guest who knows the host's key and the room's secret; the guest has no key of its own.
	KK,				// Two players who know each other's keys.
};

struct HandshakeSetupType
{
	PatternType Pattern = PatternType::NK_PSK0;
	bool Initiator = false;
	KeyType OwnSecret{};		// Not used by the NK_PSK0 initiator.
	KeyType RemotePublic{};		// Not used by the NK_PSK0 responder.
	KeyType SharedSecret{};		// NK_PSK0 only.
	BytesType Prologue;			// Whatever both ends must agree on, such as the build and rules numbers.

	~HandshakeSetupType(void);
};

// Noise_NKpsk0_25519_ChaChaPoly_BLAKE2b and Noise_KK_25519_ChaChaPoly_BLAKE2b: one message from the
// initiator, one back. The first message can be sent again by whoever saw it, so its receiver has to
// drop repeats, and must not treat its payload as fresh before the link carries a datagram.
class HandshakeClass
{
	public:
		static constexpr std::size_t OVERHEAD = 48;
		static constexpr std::size_t MAX_PAYLOAD = 1024;

		HandshakeClass(HandshakeSetupType const & setup, RandomType const & random);
		HandshakeClass(HandshakeClass const &) = delete;
		HandshakeClass & operator = (HandshakeClass const &) = delete;

		// The next message, or nothing if it is not this end's turn, the payload is too long or a key
		// is unusable.
		std::optional<BytesType> Write(ViewType payload);

		// The payload of the other end's message. A message that does not fit is ignored: the
		// handshake goes on waiting for the right one.
		std::optional<BytesType> Read(ViewType message);

		bool Is_Complete(void) const {return(Step == 2);}

		// Opens the link. Works once, after both messages.
		bool Split(SealedLinkClass & link);

		// The same at both ends once complete. Not a secret: anyone who holds the invite can work it
		// out from the messages.
		std::array<std::uint8_t, 64> const & Hash(void) const {return(State.Hash);}

	private:
		struct StateType
		{
			std::array<std::uint8_t, 64> Chain{};
			std::array<std::uint8_t, 64> Hash{};
			KeyType Key{};
			std::uint64_t Nonce = 0;

			~StateType(void);
			void Mix_Hash(ViewType data);
			void Mix_Key(ViewType input);
			void Mix_Key_And_Hash(ViewType input);
			void Encrypt(ViewType plain, BytesType & out);
			bool Decrypt(ViewType sealed, BytesType & out);
		};

		bool Mix_Shared(StateType & state, KeyType const & secret, KeyType const & remote) const;
		bool Mix_Message(StateType & state, KeyType const & sender_ephemeral, KeyType const & remote_ephemeral) const;
		bool Is_Own_Turn(void) const {return(Step < 2 && (Step == 0) == Setup.Initiator);}

		HandshakeSetupType Setup;
		KeyPairType Ephemeral;
		KeyType RemoteEphemeral{};
		StateType State;
		int Step = 0;
		bool Taken = false;
};


// The six digits two players compare by voice. Someone between them could try other messages until
// two plain hashes give the same digits, so each end adds 32 random bytes, in this order:
//   1. The initiator sends Commit_Check of its bytes.
//   2. The responder sends its bytes.
//   3. The initiator sends its bytes; the responder refuses them unless they match the commitment.
// Neither end may show the digits, or answer a second time, before that is done.
KeyType Commit_Check(KeyType const & initiator_random);
std::string Check_Code(std::array<std::uint8_t, 64> const & hash, KeyType const & initiator_random, KeyType const & responder_random);

}
