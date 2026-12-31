/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "lankeys.h"

#include <windows.h>
#include <bcrypt.h>

#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>

#pragma comment(lib, "bcrypt.lib")

namespace LanKeys {

namespace {

ULONG constexpr FIELD_SIZE = 32;		// One coordinate, one half of a signature, or the private number.

using DigestType = std::array<unsigned char, 32>;


std::string Put_Hex(unsigned char const * bytes, std::size_t count)
{
	static char const _digits[] = "0123456789abcdef";
	std::string out;
	out.reserve(count * 2);
	for (std::size_t at = 0; at < count; at++) {
		out.push_back(_digits[bytes[at] >> 4]);
		out.push_back(_digits[bytes[at] & 15]);
	}
	return(out);
}


bool Read_Hex(std::string_view text, unsigned char * out, std::size_t count)
{
	if (text.size() != count * 2) return(false);
	for (std::size_t at = 0; at < count; at++) {
		int value = 0;
		for (std::size_t half = 0; half < 2; half++) {
			char const ch = text[at * 2 + half];
			int const digit = ch >= '0' && ch <= '9' ? ch - '0' : (ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : -1);
			if (digit < 0) return(false);
			value = value * 16 + digit;
		}
		out[at] = static_cast<unsigned char>(value);
	}
	return(true);
}


bool Hash(std::string_view text, DigestType & digest)
{
	return(BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char *>(text.data())), static_cast<ULONG>(text.size()), digest.data(), static_cast<ULONG>(digest.size())) == 0);
}


// Nothing but zeros when Windows could not work it out.
DigestType Keyed_Hash(SecretType const & secret, std::string_view text)
{
	DigestType digest;
	if (BCryptHash(BCRYPT_HMAC_SHA256_ALG_HANDLE, const_cast<PUCHAR>(secret.data()), static_cast<ULONG>(secret.size()), reinterpret_cast<PUCHAR>(const_cast<char *>(text.data())), static_cast<ULONG>(text.size()), digest.data(), static_cast<ULONG>(digest.size())) != 0) return(DigestType());
	return(digest);
}


std::string Proof_Digits(DigestType const & digest)
{
	return(digest != DigestType() ? Put_Hex(digest.data(), 16) : std::string());
}


// Windows refuses a key that is not a point of the curve.
BCRYPT_KEY_HANDLE Import_Public(std::string_view key, bool sharing)
{
	unsigned char blob[sizeof(BCRYPT_ECCKEY_BLOB) + 2 * FIELD_SIZE];
	BCRYPT_ECCKEY_BLOB header = {};
	header.dwMagic = sharing ? BCRYPT_ECDH_PUBLIC_P256_MAGIC : BCRYPT_ECDSA_PUBLIC_P256_MAGIC;
	header.cbKey = FIELD_SIZE;
	std::memcpy(blob, &header, sizeof(header));
	if (!Read_Hex(key, blob + sizeof(header), 2 * FIELD_SIZE)) return(nullptr);
	BCRYPT_KEY_HANDLE handle = nullptr;
	if (BCryptImportKeyPair(sharing ? BCRYPT_ECDH_P256_ALG_HANDLE : BCRYPT_ECDSA_P256_ALG_HANDLE, nullptr, BCRYPT_ECCPUBLIC_BLOB, &handle, blob, sizeof(blob), 0) != 0) return(nullptr);
	return(handle);
}


// The part a signature covers: the magic with its space, then all that follows the signature.
std::string Signed_Text(std::string_view datagram)
{
	std::string text(datagram.substr(0, MAGIC.size() + 1));
	text.append(datagram.substr(MAGIC.size() + 1 + SIGNATURE_DIGITS + 1));
	return(text);
}

}


KeyPairClass::~KeyPairClass(void)
{
	if (SignKey != nullptr) BCryptDestroyKey(SignKey);
	if (ShareKey != nullptr) BCryptDestroyKey(ShareKey);
}


bool KeyPairClass::Create(void)
{
	if (SignKey != nullptr) return(true);

	// One private number serves both: it is written out once and read back as a sharing key.
	unsigned char blob[sizeof(BCRYPT_ECCKEY_BLOB) + 3 * FIELD_SIZE] = {};
	ULONG size = 0;
	BCRYPT_KEY_HANDLE sign = nullptr;
	BCRYPT_KEY_HANDLE share = nullptr;
	bool good = BCryptGenerateKeyPair(BCRYPT_ECDSA_P256_ALG_HANDLE, &sign, 256, 0) == 0
		&& BCryptFinalizeKeyPair(sign, 0) == 0
		&& BCryptExportKey(sign, nullptr, BCRYPT_ECCPRIVATE_BLOB, blob, sizeof(blob), &size, 0) == 0
		&& size == sizeof(blob);
	if (good) {
		PublicKey = Put_Hex(blob + sizeof(BCRYPT_ECCKEY_BLOB), 2 * FIELD_SIZE);
		PublicID = Key_ID(PublicKey);
		ULONG const magic = BCRYPT_ECDH_PRIVATE_P256_MAGIC;
		std::memcpy(blob, &magic, sizeof(magic));
		good = !PublicID.empty() && BCryptImportKeyPair(BCRYPT_ECDH_P256_ALG_HANDLE, nullptr, BCRYPT_ECCPRIVATE_BLOB, &share, blob, sizeof(blob), 0) == 0;
	}
	SecureZeroMemory(blob, sizeof(blob));

	// The proofs and a match's keys need the keyed hash too; without it nothing but zeros comes back.
	good = good && Keyed_Hash(SecretType(), PublicID) != DigestType();
	if (!good) {
		if (sign != nullptr) BCryptDestroyKey(sign);
		if (share != nullptr) BCryptDestroyKey(share);
		return(false);
	}
	SignKey = sign;
	ShareKey = share;
	return(true);
}


void KeyPairClass::Swap(KeyPairClass & other) noexcept
{
	std::swap(SignKey, other.SignKey);
	std::swap(ShareKey, other.ShareKey);
	PublicKey.swap(other.PublicKey);
	PublicID.swap(other.PublicID);
}


std::string KeyPairClass::Sign(std::uint32_t number, std::string_view text) const
{
	if (SignKey == nullptr) return(std::string());
	std::string tail = PublicKey + " " + std::to_string(number) + "\n";
	tail.append(text);
	std::string const head = std::string(MAGIC) + " ";

	DigestType digest;
	unsigned char signature[2 * FIELD_SIZE];
	ULONG size = 0;
	if (!Hash(head + tail, digest)
		|| BCryptSignHash(SignKey, nullptr, digest.data(), static_cast<ULONG>(digest.size()), signature, sizeof(signature), &size, 0) != 0
		|| size != sizeof(signature)) {
		return(std::string());
	}
	return(head + Put_Hex(signature, sizeof(signature)) + " " + tail);
}


bool KeyPairClass::Share(std::string_view key, SecretType & secret) const
{
	secret = {};
	if (ShareKey == nullptr) return(false);
	BCRYPT_KEY_HANDLE const other = Import_Public(key, true);
	if (other == nullptr) return(false);
	BCRYPT_SECRET_HANDLE agreed = nullptr;
	bool good = BCryptSecretAgreement(ShareKey, other, &agreed, 0) == 0;
	if (good) {
		BCryptBuffer hash = {sizeof(BCRYPT_SHA256_ALGORITHM), KDF_HASH_ALGORITHM, const_cast<wchar_t *>(BCRYPT_SHA256_ALGORITHM)};
		BCryptBufferDesc parameters = {BCRYPTBUFFER_VERSION, 1, &hash};
		ULONG size = 0;
		good = BCryptDeriveKey(agreed, BCRYPT_KDF_HASH, &parameters, secret.data(), static_cast<ULONG>(secret.size()), &size, 0) == 0 && size == secret.size();
		BCryptDestroySecret(agreed);
	}
	BCryptDestroyKey(other);
	return(good);
}


bool Read_Datagram(std::string_view datagram, LineType & line)
{
	std::size_t const signature = MAGIC.size() + 1;
	std::size_t const key = signature + SIGNATURE_DIGITS + 1;
	std::size_t const number = key + KEY_DIGITS + 1;
	if (datagram.size() <= number || datagram.substr(0, MAGIC.size()) != MAGIC
		|| datagram[signature - 1] != ' ' || datagram[key - 1] != ' ' || datagram[number - 1] != ' ') {
		return(false);
	}

	unsigned char bytes[2 * FIELD_SIZE];
	if (!Read_Hex(datagram.substr(signature, SIGNATURE_DIGITS), bytes, sizeof(bytes))
		|| !Read_Hex(datagram.substr(key, KEY_DIGITS), bytes, sizeof(bytes))) {
		return(false);
	}

	std::size_t const end = datagram.find('\n', number);
	if (end == std::string_view::npos || end == number || end - number > 10) return(false);
	std::uint64_t value = 0;
	for (char const ch : datagram.substr(number, end - number)) {
		if (ch < '0' || ch > '9') return(false);
		value = value * 10 + static_cast<std::uint64_t>(ch - '0');
	}
	if (value == 0 || value > UINT32_MAX) return(false);

	line.Key = std::string(datagram.substr(key, KEY_DIGITS));
	line.Number = static_cast<std::uint32_t>(value);
	line.Text = datagram.substr(end + 1);
	return(true);
}


bool Is_Signed(std::string_view datagram, LineType const & line)
{
	unsigned char signature[2 * FIELD_SIZE];
	DigestType digest;
	if (!Read_Hex(datagram.substr(MAGIC.size() + 1, SIGNATURE_DIGITS), signature, sizeof(signature))
		|| !Hash(Signed_Text(datagram), digest)) {
		return(false);
	}
	BCRYPT_KEY_HANDLE const key = Import_Public(line.Key, false);
	if (key == nullptr) return(false);
	bool const good = BCryptVerifySignature(key, nullptr, digest.data(), static_cast<ULONG>(digest.size()), signature, sizeof(signature), 0) == 0;
	BCryptDestroyKey(key);
	return(good);
}


std::string Key_ID(std::string_view key)
{
	unsigned char bytes[2 * FIELD_SIZE];
	DigestType digest;
	if (!Read_Hex(key, bytes, sizeof(bytes)) || !Hash(std::string_view(reinterpret_cast<char const *>(bytes), sizeof(bytes)), digest)) {
		return(std::string());
	}
	return(Put_Hex(digest.data(), ID_DIGITS / 2));
}


std::string Text_Digest(std::string_view text)
{
	DigestType digest;
	return(Hash(text, digest) ? Put_Hex(digest.data(), 16) : std::string());
}


std::string Password_Proof(SecretType const & secret, std::string_view channel, std::string_view password)
{
	std::string text = "TSDEF room password\n";
	text.append(channel).append("\n").append(password);
	return(Proof_Digits(Keyed_Hash(secret, text)));
}


std::string Invitation_Proof(unsigned char const (&token)[16], std::string_view id)
{
	SecretType secret = {};
	std::memcpy(secret.data(), token, sizeof(token));
	return(Proof_Digits(Keyed_Hash(secret, "TSDEF invitation\n" + std::string(id))));
}


SecretType Match_Key(SecretType const & secret, std::string_view start, std::string_view from, std::string_view to)
{
	std::string text = "TSDEF match\n";
	text.append(start).append("\n").append(from).append("\n").append(to);
	return(Keyed_Hash(secret, text));
}

}
