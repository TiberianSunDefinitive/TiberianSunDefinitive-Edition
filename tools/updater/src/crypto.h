#pragma once

#include "updater/updater_core.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace tsde::updater::crypto {

// Streaming SHA-256 using Windows CNG (BCrypt).
class Sha256 {
public:
    Sha256();
    ~Sha256();
    Sha256(const Sha256&) = delete;
    Sha256& operator=(const Sha256&) = delete;

    bool Init();
    bool Update(const void* data, size_t size);
    bool Final(std::array<uint8_t, 32>& out_digest);
    bool FinalHex(std::string& out_hex);

private:
    void Reset();
    void* alg_ = nullptr;
    void* hash_ = nullptr;
    std::vector<uint8_t> obj_;
};

// Streaming SHA-512 using Windows CNG (BCrypt) for RFC 8032 PureEd25519.
class Sha512 {
public:
    Sha512();
    ~Sha512();
    Sha512(const Sha512&) = delete;
    Sha512& operator=(const Sha512&) = delete;

    bool Init();
    bool Update(const void* data, size_t size);
    bool Final(std::array<uint8_t, 64>& out_digest);

private:
    void Reset();
    void* alg_ = nullptr;
    void* hash_ = nullptr;
    std::vector<uint8_t> obj_;
};

std::string BytesToHex(const uint8_t* data, size_t size);
bool HexToBytes(std::string_view hex, uint8_t* out, size_t expected_bytes);
bool IsValidSha256Hex(std::string_view hex);
bool ConstantTimeEquals(const uint8_t* a, const uint8_t* b, size_t n);
bool ConstantTimeEqualsHex(std::string_view a, std::string_view b);
bool FillRandomBytes(uint8_t* out, size_t size);

// RFC 8032 PureEd25519 (Curve25519 via vendored monocypher + CNG SHA-512).
bool Ed25519DerivePublicKey(const uint8_t seed[32], uint8_t out_pub[32]);
bool Ed25519Sign(const uint8_t seed[32], const uint8_t* msg, size_t msg_len, uint8_t out_sig[64]);
bool Ed25519Verify(const uint8_t pub[32], const uint8_t* msg, size_t msg_len, const uint8_t sig[64]);

// Keyring resolution: checks compiled-in pinned keys and (ONLY when explicitly configured) test key override.
Result ResolvePublicKeyForKeyId(
    std::string_view key_id,
    const VerifyOptions& opts,
    std::array<uint8_t, 32>& out_pub);

} // namespace tsde::updater::crypto
