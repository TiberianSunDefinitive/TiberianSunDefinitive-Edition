/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The keys of the local network lobby. A lobby makes a fresh key pair each time it opens and signs
// every line it sends, so a line is known by the key that signed it. Two lobbies that know each
// other's public key share a secret; a room's password proof and the keys of a match come from it.
// Keys live in memory only.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace LanKeys {

// A datagram is the magic, the signature, the public key and the running number, each followed by
// one space but the last, then a line break and one line of text. The signature covers the magic
// and everything after its own field.
std::string_view constexpr MAGIC = "TSDEFLAN2";
std::string_view constexpr MAGIC_FAMILY = "TSDEFLAN";

std::size_t constexpr SIGNATURE_DIGITS = 128;	// r and s of an ECDSA P-256 signature, lower case hex.
std::size_t constexpr KEY_DIGITS = 128;			// X and Y of a P-256 point, lower case hex.
std::size_t constexpr ID_DIGITS = 32;			// The first half of the key's SHA-256.
std::size_t constexpr SECRET_SIZE = 32;

using SecretType = std::array<unsigned char, SECRET_SIZE>;

struct LineType
{
	std::string Key;
	std::uint32_t Number = 0;
	std::string_view Text;		// Into the datagram it was read from.
};

class KeyPairClass
{
	public:
		KeyPairClass(void) = default;
		~KeyPairClass(void);
		KeyPairClass(KeyPairClass const &) = delete;
		KeyPairClass & operator = (KeyPairClass const &) = delete;

		// Makes the pair. False when Windows offers no such keys; the lobby then stays closed.
		bool Create(void);

		void Swap(KeyPairClass & other) noexcept;

		std::string const & Key(void) const {return(PublicKey);}
		std::string const & ID(void) const {return(PublicID);}

		// One line as the datagram that carries it, or nothing when it cannot be signed.
		std::string Sign(std::uint32_t number, std::string_view text) const;

		// The secret this pair shares with the owner of another public key. Both sides get the same.
		bool Share(std::string_view key, SecretType & secret) const;

	private:
		void * SignKey = nullptr;
		void * ShareKey = nullptr;
		std::string PublicKey;
		std::string PublicID;
};

// Takes a datagram apart. True only for exactly the form above; the signature is not looked at.
bool Read_Datagram(std::string_view datagram, LineType & line);

// Did the key the datagram names sign it?
bool Is_Signed(std::string_view datagram, LineType const & line);

std::string Key_ID(std::string_view key);

// 32 digits that stand for a whole text.
std::string Text_Digest(std::string_view text);

// What a guest shows a room's host in place of the password: 32 digits only the two can work out.
std::string Password_Proof(SecretType const & secret, std::string_view channel, std::string_view password);

// What a room shows so that a guest with its invitation's token finds the room that made it.
std::string Invitation_Proof(unsigned char const (&token)[16], std::string_view id);

// The key that covers one match's datagrams from one player to another. Two machines get the same
// only when the same text started the match on both.
SecretType Match_Key(SecretType const & secret, std::string_view start, std::string_view from, std::string_view to);

}
