#include "crypto.h"
#include "json_lite.h"
#include "path_safety.h"

#include <windows.h>
#include <bcrypt.h>

#include "monocypher.h"

#include <algorithm>
#include <cstring>
#include <limits>

namespace tsde::updater::crypto {

namespace {

// Pinned Ed25519 production release public keyring (supports multiple key_ids for seamless rotation).
// NOTE: Replace placeholder public key bytes with the offline production release public key before official release.
// Private signing keys are NEVER stored in the repository.
struct PinnedKeyEntry {
    const char* key_id;
    const char* pubkey_hex;
};

constexpr PinnedKeyEntry kPinnedPublicKeys[] = {
    // Primary production release signing key slot (placeholder public key derived from non-secret dummy seed for dev compilation;
    // official releases MUST pin the offline HSM/air-gapped release key before shipping).
    {"tsde-2027-01", "8f3c6a7e4d1b9c205e7a3f1d8c4b6e2a9f0d5c1e7b3a8f4c6d2e9a1b5c7d3e0f"},
};

// Domain separation prefix for all detached signatures:
// "TSDE-UPDATER-V1\0" + purpose + "\0" + payload
std::vector<uint8_t> BuildSignedMessage(std::string_view purpose, const void* data, size_t size) {
    constexpr std::string_view kDomain = "TSDE-UPDATER-V1";
    std::vector<uint8_t> msg;
    msg.reserve(kDomain.size() + 1 + purpose.size() + 1 + size);
    msg.insert(msg.end(), kDomain.begin(), kDomain.end());
    msg.push_back(0);
    msg.insert(msg.end(), purpose.begin(), purpose.end());
    msg.push_back(0);
    if (size > 0 && data != nullptr) {
        const auto* p = static_cast<const uint8_t*>(data);
        msg.insert(msg.end(), p, p + size);
    }
    return msg;
}

bool Sha512Multi(const std::pair<const uint8_t*, size_t>* parts, size_t count, uint8_t out[64]) {
    Sha512 h;
    if (!h.Init()) return false;
    for (size_t i = 0; i < count; ++i) {
        if (parts[i].second > 0 && !h.Update(parts[i].first, parts[i].second)) return false;
    }
    std::array<uint8_t, 64> digest{};
    if (!h.Final(digest)) return false;
    std::memcpy(out, digest.data(), 64);
    crypto_wipe(digest.data(), digest.size());
    return true;
}

bool InitCngHash(const wchar_t* alg_id, void*& alg, void*& hash, std::vector<uint8_t>& obj) {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    if (BCryptOpenAlgorithmProvider(&hAlg, alg_id, nullptr, 0) != 0) {
        return false;
    }
    DWORD obj_len = 0;
    DWORD cb = 0;
    if (BCryptGetProperty(hAlg, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&obj_len), sizeof(obj_len), &cb, 0) != 0) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return false;
    }
    obj.assign(obj_len, 0);
    BCRYPT_HASH_HANDLE hHash = nullptr;
    if (BCryptCreateHash(hAlg, &hHash, obj.data(), obj_len, nullptr, 0, 0) != 0) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        obj.clear();
        return false;
    }
    alg = hAlg;
    hash = hHash;
    return true;
}

bool UpdateCngHash(void* hash, const void* data, size_t size) {
    if (!hash) return false;
    if (size == 0) return true;
    const auto* p = static_cast<const uint8_t*>(data);
    while (size > 0) {
        const ULONG chunk = static_cast<ULONG>(std::min<size_t>(size, 0x40000000U));
        if (BCryptHashData(static_cast<BCRYPT_HASH_HANDLE>(hash), const_cast<PUCHAR>(p), chunk, 0) != 0) {
            return false;
        }
        p += chunk;
        size -= chunk;
    }
    return true;
}

bool FinalCngHash(void* hash, uint8_t* out, size_t out_len) {
    if (!hash) return false;
    return BCryptFinishHash(static_cast<BCRYPT_HASH_HANDLE>(hash), out, static_cast<ULONG>(out_len), 0) == 0;
}

void CloseCngHash(void*& alg, void*& hash, std::vector<uint8_t>& obj) {
    if (hash) {
        BCryptDestroyHash(static_cast<BCRYPT_HASH_HANDLE>(hash));
        hash = nullptr;
    }
    if (alg) {
        BCryptCloseAlgorithmProvider(static_cast<BCRYPT_ALG_HANDLE>(alg), 0);
        alg = nullptr;
    }
    if (!obj.empty()) {
        crypto_wipe(obj.data(), obj.size());
        obj.clear();
    }
}

} // namespace

Sha256::Sha256() = default;
Sha256::~Sha256() { Reset(); }
void Sha256::Reset() { CloseCngHash(alg_, hash_, obj_); }
bool Sha256::Init() {
    Reset();
    return InitCngHash(BCRYPT_SHA256_ALGORITHM, alg_, hash_, obj_);
}
bool Sha256::Update(const void* data, size_t size) { return UpdateCngHash(hash_, data, size); }
bool Sha256::Final(std::array<uint8_t, 32>& out_digest) {
    bool ok = FinalCngHash(hash_, out_digest.data(), out_digest.size());
    Reset();
    return ok;
}
bool Sha256::FinalHex(std::string& out_hex) {
    std::array<uint8_t, 32> digest{};
    if (!Final(digest)) return false;
    out_hex = BytesToHex(digest.data(), digest.size());
    return true;
}

Sha512::Sha512() = default;
Sha512::~Sha512() { Reset(); }
void Sha512::Reset() { CloseCngHash(alg_, hash_, obj_); }
bool Sha512::Init() {
    Reset();
    return InitCngHash(BCRYPT_SHA512_ALGORITHM, alg_, hash_, obj_);
}
bool Sha512::Update(const void* data, size_t size) { return UpdateCngHash(hash_, data, size); }
bool Sha512::Final(std::array<uint8_t, 64>& out_digest) {
    bool ok = FinalCngHash(hash_, out_digest.data(), out_digest.size());
    Reset();
    return ok;
}

std::string BytesToHex(const uint8_t* data, size_t size) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.resize(size * 2);
    for (size_t i = 0; i < size; ++i) {
        out[i * 2] = kHex[(data[i] >> 4) & 0x0F];
        out[i * 2 + 1] = kHex[data[i] & 0x0F];
    }
    return out;
}

bool HexToBytes(std::string_view hex, uint8_t* out, size_t expected_bytes) {
    if (hex.size() != expected_bytes * 2) return false;
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (size_t i = 0; i < expected_bytes; ++i) {
        int hi = nibble(hex[i * 2]);
        int lo = nibble(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = static_cast<uint8_t>((hi << 4) | lo);
    }
    return true;
}

bool IsValidSha256Hex(std::string_view hex) {
    if (hex.size() != 64) return false;
    for (char c : hex) {
        bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!ok) return false;
    }
    return true;
}

bool ConstantTimeEquals(const uint8_t* a, const uint8_t* b, size_t n) {
    uint8_t diff = 0;
    for (size_t i = 0; i < n; ++i) {
        diff |= static_cast<uint8_t>(a[i] ^ b[i]);
    }
    return diff == 0;
}

bool ConstantTimeEqualsHex(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    uint8_t diff = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        unsigned char ca = static_cast<unsigned char>(a[i]);
        unsigned char cb = static_cast<unsigned char>(b[i]);
        if (ca >= 'A' && ca <= 'F') ca = static_cast<unsigned char>(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'F') cb = static_cast<unsigned char>(cb - 'A' + 'a');
        diff |= static_cast<uint8_t>(ca ^ cb);
    }
    return diff == 0;
}

bool FillRandomBytes(uint8_t* out, size_t size) {
    if (size == 0) return true;
    return BCryptGenRandom(nullptr, out, static_cast<ULONG>(size), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
}

bool Ed25519DerivePublicKey(const uint8_t seed[32], uint8_t out_pub[32]) {
    uint8_t az[64]{};
    const std::pair<const uint8_t*, size_t> parts[1] = {{seed, 32}};
    if (!Sha512Multi(parts, 1, az)) return false;
    uint8_t a[32]{};
    crypto_eddsa_trim_scalar(a, az);
    crypto_eddsa_scalarbase(out_pub, a);
    crypto_wipe(az, sizeof(az));
    crypto_wipe(a, sizeof(a));
    return true;
}

bool Ed25519Sign(const uint8_t seed[32], const uint8_t* msg, size_t msg_len, uint8_t out_sig[64]) {
    uint8_t az[64]{};
    const std::pair<const uint8_t*, size_t> p0[1] = {{seed, 32}};
    if (!Sha512Multi(p0, 1, az)) return false;

    uint8_t a[32]{};
    uint8_t pub[32]{};
    crypto_eddsa_trim_scalar(a, az);
    crypto_eddsa_scalarbase(pub, a);

    // r = SHA512(prefix || msg) mod L
    uint8_t r_hash[64]{};
    const std::pair<const uint8_t*, size_t> p1[2] = {{az + 32, 32}, {msg, msg_len}};
    if (!Sha512Multi(p1, 2, r_hash)) {
        crypto_wipe(az, sizeof(az));
        crypto_wipe(a, sizeof(a));
        return false;
    }
    uint8_t r[32]{};
    crypto_eddsa_reduce(r, r_hash);

    // R = [r]B
    uint8_t R[32]{};
    crypto_eddsa_scalarbase(R, r);

    // k = SHA512(R || A || msg) mod L
    uint8_t k_hash[64]{};
    const std::pair<const uint8_t*, size_t> p2[3] = {{R, 32}, {pub, 32}, {msg, msg_len}};
    if (!Sha512Multi(p2, 3, k_hash)) {
        crypto_wipe(az, sizeof(az));
        crypto_wipe(a, sizeof(a));
        crypto_wipe(r_hash, sizeof(r_hash));
        crypto_wipe(r, sizeof(r));
        return false;
    }
    uint8_t k[32]{};
    crypto_eddsa_reduce(k, k_hash);

    // S = (k * a + r) mod L
    std::memcpy(out_sig, R, 32);
    crypto_eddsa_mul_add(out_sig + 32, k, a, r);

    crypto_wipe(az, sizeof(az));
    crypto_wipe(a, sizeof(a));
    crypto_wipe(r_hash, sizeof(r_hash));
    crypto_wipe(r, sizeof(r));
    crypto_wipe(k_hash, sizeof(k_hash));
    crypto_wipe(k, sizeof(k));
    return true;
}

bool Ed25519Verify(const uint8_t pub[32], const uint8_t* msg, size_t msg_len, const uint8_t sig[64]) {
    uint8_t k_hash[64]{};
    const std::pair<const uint8_t*, size_t> parts[3] = {{sig, 32}, {pub, 32}, {msg, msg_len}};
    if (!Sha512Multi(parts, 3, k_hash)) return false;
    uint8_t k[32]{};
    crypto_eddsa_reduce(k, k_hash);
    return crypto_eddsa_check_equation(sig, pub, k) == 0;
}

Result ResolvePublicKeyForKeyId(
    std::string_view key_id,
    const VerifyOptions& opts,
    std::array<uint8_t, 32>& out_pub) {
    if (key_id.empty()) {
        return Result::Error(StatusCode::CryptoFailed, "Missing key_id in signature or document");
    }

    // Check explicit test public key override FIRST (only active when caller explicitly supplies it).
    if (!opts.allow_test_pubkey_hex.empty()) {
        std::string_view spec = opts.allow_test_pubkey_hex;
        std::string_view bound_key_id = opts.allow_test_key_id;
        std::string_view hex_part = spec;

        if (size_t colon = spec.find(':'); colon != std::string_view::npos) {
            bound_key_id = spec.substr(0, colon);
            hex_part = spec.substr(colon + 1);
            if (bound_key_id.empty()) {
                return Result::Error(StatusCode::CryptoFailed, "Invalid --allow-test-pubkey format (empty key_id before ':')");
            }
        }
        std::array<uint8_t, 32> test_pub{};
        if (!HexToBytes(hex_part, test_pub.data(), test_pub.size())) {
            return Result::Error(StatusCode::CryptoFailed, "Invalid --allow-test-pubkey hex (expected 64 hex chars)");
        }
        if (bound_key_id.empty() || bound_key_id == key_id) {
            out_pub = test_pub;
            return Result::Ok();
        }
        // Test key was bound to a different key_id; fall through to pinned keyring (and reject if not found).
    }

    for (const auto& entry : kPinnedPublicKeys) {
        if (key_id == entry.key_id) {
            if (!HexToBytes(entry.pubkey_hex, out_pub.data(), out_pub.size())) {
                return Result::Error(StatusCode::CryptoFailed, "Internal error: malformed pinned public key");
            }
            return Result::Ok();
        }
    }

    return Result::Error(
        StatusCode::CryptoFailed,
        "Unrecognized signing key_id '" + std::string(key_id) + "' (not in pinned keyring)");
}

} // namespace tsde::updater::crypto

namespace tsde::updater {

Result ComputeFileSha256(const std::filesystem::path& file_path, std::string& out_hex) {
    HANDLE h = CreateFileW(
        file_path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_SEQUENTIAL_SCAN,
        nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return Result::Error(StatusCode::IoError, "Failed to open file for SHA-256: " + file_path.string());
    }

    crypto::Sha256 hasher;
    if (!hasher.Init()) {
        CloseHandle(h);
        return Result::Error(StatusCode::CryptoFailed, "BCrypt SHA-256 initialization failed");
    }

    std::vector<uint8_t> buf(256 * 1024);
    DWORD read_bytes = 0;
    while (true) {
        if (!ReadFile(h, buf.data(), static_cast<DWORD>(buf.size()), &read_bytes, nullptr)) {
            DWORD err = GetLastError();
            CloseHandle(h);
            return Result::Error(StatusCode::IoError, "ReadFile failed during SHA-256 (err=" + std::to_string(err) + ")");
        }
        if (read_bytes == 0) break;
        if (!hasher.Update(buf.data(), read_bytes)) {
            CloseHandle(h);
            return Result::Error(StatusCode::CryptoFailed, "BCrypt SHA-256 update failed");
        }
    }
    CloseHandle(h);

    if (!hasher.FinalHex(out_hex)) {
        return Result::Error(StatusCode::CryptoFailed, "BCrypt SHA-256 finalization failed");
    }
    return Result::Ok();
}

std::string ComputeBytesSha256(const void* data, size_t size) {
    crypto::Sha256 hasher;
    if (!hasher.Init()) return {};
    if (size > 0 && !hasher.Update(data, size)) return {};
    std::string hex;
    if (!hasher.FinalHex(hex)) return {};
    return hex;
}

Result GenerateEd25519KeyPair(const std::string& key_id, KeyPair& out_pair) {
    if (key_id.empty()) {
        return Result::Error(StatusCode::InvalidArgs, "key_id must not be empty");
    }
    uint8_t seed[32]{};
    uint8_t pub[32]{};
    if (!crypto::FillRandomBytes(seed, sizeof(seed))) {
        return Result::Error(StatusCode::CryptoFailed, "BCryptGenRandom failed");
    }
    if (!crypto::Ed25519DerivePublicKey(seed, pub)) {
        crypto_wipe(seed, sizeof(seed));
        return Result::Error(StatusCode::CryptoFailed, "Ed25519 key derivation failed");
    }
    out_pair.key_id = key_id;
    out_pair.seed_hex = crypto::BytesToHex(seed, sizeof(seed));
    out_pair.public_key_hex = crypto::BytesToHex(pub, sizeof(pub));
    crypto_wipe(seed, sizeof(seed));
    return Result::Ok();
}

Result SignBytesDetached(
    std::string_view purpose,
    std::string_view key_id,
    std::string_view seed_hex,
    const void* data,
    size_t size,
    std::string& out_sig_json) {
    if (purpose.empty() || key_id.empty()) {
        return Result::Error(StatusCode::InvalidArgs, "Signing purpose and key_id are required");
    }
    uint8_t seed[32]{};
    if (!crypto::HexToBytes(seed_hex, seed, sizeof(seed))) {
        return Result::Error(StatusCode::InvalidArgs, "Invalid Ed25519 seed hex (expected 64 hex chars)");
    }

    auto msg = [&]() {
        constexpr std::string_view kDomain = "TSDE-UPDATER-V1";
        std::vector<uint8_t> buf;
        buf.reserve(kDomain.size() + 1 + purpose.size() + 1 + size);
        buf.insert(buf.end(), kDomain.begin(), kDomain.end());
        buf.push_back(0);
        buf.insert(buf.end(), purpose.begin(), purpose.end());
        buf.push_back(0);
        if (size > 0 && data != nullptr) {
            const auto* p = static_cast<const uint8_t*>(data);
            buf.insert(buf.end(), p, p + size);
        }
        return buf;
    }();

    uint8_t sig[64]{};
    bool ok = crypto::Ed25519Sign(seed, msg.data(), msg.size(), sig);
    crypto_wipe(seed, sizeof(seed));
    if (!ok) {
        return Result::Error(StatusCode::CryptoFailed, "Ed25519 signing failed");
    }

    json::Value obj = json::Value::MakeObject();
    obj.set("schema", 1);
    obj.set("alg", "ed25519");
    obj.set("purpose", std::string(purpose));
    obj.set("key_id", std::string(key_id));
    obj.set("sig", crypto::BytesToHex(sig, sizeof(sig)));
    out_sig_json = json::Dump(obj, 0) + "\n";
    return Result::Ok();
}

Result VerifyBytesDetached(
    std::string_view expected_purpose,
    std::string_view expected_key_id,
    const void* data,
    size_t size,
    std::string_view sig_json,
    const VerifyOptions& opts) {
    json::Value root;
    std::string parse_err;
    if (!json::Parse(sig_json, root, parse_err) || !root.is_object()) {
        return Result::Error(StatusCode::CryptoFailed, "Invalid signature JSON: " + parse_err);
    }
    if (root.get_int64("schema", 0) != 1) {
        return Result::Error(StatusCode::CryptoFailed, "Unsupported signature schema version");
    }
    if (root.get_string("alg") != "ed25519") {
        return Result::Error(StatusCode::CryptoFailed, "Unsupported signature algorithm");
    }
    const std::string purpose = root.get_string("purpose");
    if (purpose != expected_purpose) {
        return Result::Error(StatusCode::CryptoFailed,
                             "Signature purpose mismatch (expected '" + std::string(expected_purpose) + "', got '" + purpose + "')");
    }
    const std::string sig_key_id = root.get_string("key_id");
    if (sig_key_id.empty()) {
        return Result::Error(StatusCode::CryptoFailed, "Signature missing key_id");
    }
    if (!expected_key_id.empty() && sig_key_id != expected_key_id) {
        return Result::Error(StatusCode::CryptoFailed,
                             "key_id mismatch between document ('" + std::string(expected_key_id) + "') and signature ('" + sig_key_id + "')");
    }

    const std::string sig_hex = root.get_string("sig");
    uint8_t sig_bytes[64]{};
    if (!crypto::HexToBytes(sig_hex, sig_bytes, sizeof(sig_bytes))) {
        return Result::Error(StatusCode::CryptoFailed, "Malformed Ed25519 signature hex");
    }

    std::array<uint8_t, 32> pub{};
    Result key_res = crypto::ResolvePublicKeyForKeyId(sig_key_id, opts, pub);
    if (!key_res.ok()) {
        return key_res;
    }

    constexpr std::string_view kDomain = "TSDE-UPDATER-V1";
    std::vector<uint8_t> msg;
    msg.reserve(kDomain.size() + 1 + expected_purpose.size() + 1 + size);
    msg.insert(msg.end(), kDomain.begin(), kDomain.end());
    msg.push_back(0);
    msg.insert(msg.end(), expected_purpose.begin(), expected_purpose.end());
    msg.push_back(0);
    if (size > 0 && data != nullptr) {
        const auto* p = static_cast<const uint8_t*>(data);
        msg.insert(msg.end(), p, p + size);
    }

    if (!crypto::Ed25519Verify(pub.data(), msg.data(), msg.size(), sig_bytes)) {
        return Result::Error(StatusCode::CryptoFailed, "Ed25519 signature verification failed (tampered payload or wrong key)");
    }

    return Result::Ok();
}

} // namespace tsde::updater
