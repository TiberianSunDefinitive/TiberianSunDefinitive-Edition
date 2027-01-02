#include "updater/updater_core.h"

#include "crypto.h"
#include "http_client.h"
#include "install_env.h"
#include "json_lite.h"
#include "manifest.h"
#include "path_safety.h"
#include "tspd.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "ws2_32.lib")

using namespace tsde::updater;

namespace {

int g_failures = 0;

#define CHECK(cond)                                                                               \
    do {                                                                                          \
        if (!(cond)) {                                                                            \
            std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << ": " #cond "\n";            \
            ++g_failures;                                                                         \
        }                                                                                         \
    } while (0)

#define CHECK_OK(res)                                                                             \
    do {                                                                                          \
        auto _r = (res);                                                                          \
        if (!_r.ok()) {                                                                           \
            std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << ": " #res " -> code="        \
                      << static_cast<int>(_r.code) << " msg='" << _r.message << "'\n";            \
            ++g_failures;                                                                         \
        }                                                                                         \
    } while (0)

std::filesystem::path MakeTempRoot(const std::wstring& tag) {
    std::filesystem::path base = std::filesystem::temp_directory_path() /
                                 (L"tsde_updater_test_" + tag + L"_" + std::to_wstring(GetCurrentProcessId()));
    std::error_code ec;
    std::filesystem::remove_all(base, ec);
    std::filesystem::create_directories(base, ec);
    return base;
}

void WriteTextFile(const std::filesystem::path& p, const std::string& content) {
    std::error_code ec;
    std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
}

std::string ReadTextFile(const std::filesystem::path& p) {
    std::string out;
    manifest::ReadFileAll(p, out);
    return out;
}

// Helper: packs a directory into .tspd + signed patch.manifest.json + signed update.json.
PatchManifest BuildSignedRelease(
    const std::filesystem::path& src_dir,
    const std::filesystem::path& out_dir,
    const std::string& release_id,
    const std::string& channel,
    const KeyPair& kp,
    const std::string& manifest_kind = "full_inventory",
    const std::string& from_release_id = "",
    const std::vector<DeletionEntry>& deletions = {},
    const std::vector<BootstrapAnchorSet>& anchors = {},
    uint64_t max_pack_bytes = kDefaultMaxPackBytes,
    const std::unordered_map<std::string, std::vector<std::string>>& expected_old_hashes = {},
    const std::string& min_updater_ver = kUpdaterVersion) {
    std::error_code ec;
    std::filesystem::remove_all(out_dir, ec);
    std::filesystem::create_directories(out_dir, ec);

    std::vector<std::string> rels;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(src_dir)) {
        if (!entry.is_regular_file()) continue;
        std::string rel = detail::WideToUtf8(std::filesystem::relative(entry.path(), src_dir).wstring());
        std::replace(rel.begin(), rel.end(), '\\', '/');
        if (IsProtectedUserDataPath(rel)) continue;
        rels.push_back(rel);
    }
    std::sort(rels.begin(), rels.end());

    PatchManifest m;
    m.schema = 1;
    m.release_id = release_id;
    m.engine_version = release_id;
    m.min_updater_version = min_updater_ver;
    m.channel = channel;
    m.manifest_kind = manifest_kind;
    m.from_release_id = from_release_id;
    m.published_at = "2027-01-02T00:00:00Z";
    m.key_id = kp.key_id;
    m.updater_version = kUpdaterVersion;
    m.deletions = deletions;
    m.bootstrap_anchors = anchors;

    tspd::PackBuilder pb(out_dir, "pack-" + release_id, "", max_pack_bytes, 3, 0);
    for (const auto& rel : rels) {
        ManifestEntry me;
        CHECK_OK(pb.AddFile(src_dir / detail::Utf8ToWide(rel), rel, detail::ClassifyEntryFlags(rel), me));
        auto it = expected_old_hashes.find(detail::NormalizeRelPathKey(rel));
        if (it != expected_old_hashes.end()) {
            me.expected_old_sha256 = it->second;
        }
        m.files.push_back(std::move(me));
    }
    CHECK_OK(pb.Finish(m.packs));

    m.raw_json = manifest::SerializePatchManifest(m);
    CHECK_OK(SignBytesDetached("patch-manifest", kp.key_id, kp.seed_hex,
                               m.raw_json.data(), m.raw_json.size(), m.raw_sig_json));
    CHECK_OK(manifest::WriteFileAtomic(out_dir / L"patch.manifest.json", m.raw_json));
    CHECK_OK(manifest::WriteFileAtomic(out_dir / L"patch.manifest.json.sig", m.raw_sig_json));

    UpdateFeed feed;
    feed.schema = 1;
    feed.release_id = release_id;
    feed.engine_version = release_id;
    feed.min_updater_version = min_updater_ver;
    feed.channel = channel;
    feed.published_at = "2027-01-02T00:00:00Z";
    feed.key_id = kp.key_id;
    feed.summary = "Release " + release_id;
    feed.patch_notes = "Notes for " + release_id;
    feed.manifest_url = "patch.manifest.json";
    feed.manifest_sig_url = "patch.manifest.json.sig";
    feed.manifest_sha256 = ComputeBytesSha256(m.raw_json.data(), m.raw_json.size());

    std::string fjson = manifest::SerializeUpdateFeed(feed);
    std::string fsig;
    CHECK_OK(SignBytesDetached("update-feed", kp.key_id, kp.seed_hex, fjson.data(), fjson.size(), fsig));
    CHECK_OK(manifest::WriteFileAtomic(out_dir / L"update.json", fjson));
    CHECK_OK(manifest::WriteFileAtomic(out_dir / L"update.json.sig", fsig));

    m.base_url_or_dir = detail::WideToUtf8(out_dir.wstring());
    return m;
}

// 1. Official RFC 8032 Section 7.1 Ed25519 Test Vectors (Tests 1, 2, 3)!
void TestRfc8032Ed25519Vectors() {
    struct Vec {
        const char* seed_hex;
        const char* pub_hex;
        const char* msg_hex;
        const char* sig_hex;
    };
    static constexpr Vec kVectors[] = {
        // TEST 1 (empty message)
        {
            "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60",
            "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a",
            "",
            "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
            "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b",
        },
        // TEST 2 (1-byte message 0x72)
        {
            "4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb",
            "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c",
            "72",
            "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da"
            "085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00",
        },
        // TEST 3 (2-byte message 0xaf82)
        {
            "c5aa8df43f9f837bedb7442f31dcb7b166d38535076f094b85ce3a2e0b4458f7",
            "fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025",
            "af82",
            "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac"
            "18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a",
        },
    };

    for (const auto& v : kVectors) {
        uint8_t seed[32]{}, expected_pub[32]{}, actual_pub[32]{}, expected_sig[64]{}, actual_sig[64]{};
        CHECK(crypto::HexToBytes(v.seed_hex, seed, 32));
        CHECK(crypto::HexToBytes(v.pub_hex, expected_pub, 32));
        CHECK(crypto::HexToBytes(v.sig_hex, expected_sig, 64));

        std::vector<uint8_t> msg(std::strlen(v.msg_hex) / 2);
        if (!msg.empty()) CHECK(crypto::HexToBytes(v.msg_hex, msg.data(), msg.size()));

        CHECK(crypto::Ed25519DerivePublicKey(seed, actual_pub));
        CHECK(crypto::ConstantTimeEquals(actual_pub, expected_pub, 32));

        CHECK(crypto::Ed25519Sign(seed, msg.data(), msg.size(), actual_sig));
        CHECK(crypto::ConstantTimeEquals(actual_sig, expected_sig, 64));
        CHECK(crypto::Ed25519Verify(expected_pub, msg.data(), msg.size(), actual_sig));

        // Flip 1 bit in signature -> must reject!
        actual_sig[0] ^= 0x01;
        CHECK(!crypto::Ed25519Verify(expected_pub, msg.data(), msg.size(), actual_sig));
    }
}

// 2. Detached signature tamper / key_id / domain-separation / unknown-key tests.
void TestCryptoPolicyAndTamper() {
    KeyPair kp;
    CHECK_OK(GenerateEd25519KeyPair("test-key-1", kp));

    const std::string payload = "{\"hello\":\"world\"}";
    std::string sig;
    CHECK_OK(SignBytesDetached("patch-manifest", kp.key_id, kp.seed_hex, payload.data(), payload.size(), sig));

    // Without --allow-test-pubkey -> MUST reject unrecognized key!
    VerifyOptions default_opts;
    CHECK(VerifyBytesDetached("patch-manifest", kp.key_id, payload.data(), payload.size(), sig, default_opts).code ==
          StatusCode::CryptoFailed);

    // With bound key_id:pubkey -> MUST succeed!
    VerifyOptions test_opts;
    test_opts.allow_test_pubkey_hex = kp.key_id + ":" + kp.public_key_hex;
    CHECK_OK(VerifyBytesDetached("patch-manifest", kp.key_id, payload.data(), payload.size(), sig, test_opts));

    // Wrong purpose (domain separation replay attack) -> MUST reject!
    CHECK(VerifyBytesDetached("update-feed", kp.key_id, payload.data(), payload.size(), sig, test_opts).code ==
          StatusCode::CryptoFailed);

    // Wrong expected key_id -> MUST reject!
    CHECK(VerifyBytesDetached("patch-manifest", "wrong-key-id", payload.data(), payload.size(), sig, test_opts).code ==
          StatusCode::CryptoFailed);

    // Bound to a different key_id -> MUST reject!
    VerifyOptions wrong_bind;
    wrong_bind.allow_test_pubkey_hex = "other-key:" + kp.public_key_hex;
    CHECK(VerifyBytesDetached("patch-manifest", kp.key_id, payload.data(), payload.size(), sig, wrong_bind).code ==
          StatusCode::CryptoFailed);

    // Modified 1 byte of payload -> MUST reject!
    std::string tampered = payload;
    tampered[2] = 'X';
    CHECK(VerifyBytesDetached("patch-manifest", kp.key_id, tampered.data(), tampered.size(), sig, test_opts).code ==
          StatusCode::CryptoFailed);
}

// 3. Version & release ID comparison tests.
void TestVersionComparison() {
    CHECK(CompareReleaseId("26.12.21", "26.12.21a") < 0);
    CHECK(CompareReleaseId("26.12.21a", "26.12.21b") < 0);
    CHECK(CompareReleaseId("26.12.21b", "26.12.22") < 0);
    CHECK(CompareReleaseId("26.12.21a", "26.12.21a") == 0);
    CHECK(CompareReleaseId("1.0.0-beta1", "1.0.0") < 0);
    CHECK(CompareReleaseId("1.0.0", "1.0.1") < 0);
    CHECK(CompareReleaseId("1.0.0", "2.0.0") < 0);
}

// 4. Path traversal, protected user data, and real NTFS junction rejection.
void TestPathSafetyAndJunction() {
    CHECK(IsValidRelativePatchPath("Game.exe"));
    CHECK(IsValidRelativePatchPath("HD/Terrain/TEM/terrain.hdp"));
    CHECK(!IsValidRelativePatchPath(""));
    CHECK(!IsValidRelativePatchPath("../escape.dll"));
    CHECK(!IsValidRelativePatchPath("a/../../escape.dll"));
    CHECK(!IsValidRelativePatchPath("/absolute.exe"));
    CHECK(!IsValidRelativePatchPath("C:/Windows/win.ini"));
    CHECK(!IsValidRelativePatchPath("\\\\server\\share\\file"));
    CHECK(!IsValidRelativePatchPath("Game.exe:ads"));
    CHECK(!IsValidRelativePatchPath("dir\\backslash.dat"));
    CHECK(!IsValidRelativePatchPath("NUL.txt"));
    CHECK(!IsValidRelativePatchPath("CON"));

    CHECK(IsProtectedUserDataPath("SUN.INI"));
    CHECK(IsProtectedUserDataPath("sun.ini"));
    CHECK(IsProtectedUserDataPath("OPENTS.INI"));
    CHECK(IsProtectedUserDataPath("Profiles/Player1/save.dat"));
    CHECK(IsProtectedUserDataPath("Saved Games/mission1.sav"));
    CHECK(IsProtectedUserDataPath("Maps/Custom/my.map"));
    CHECK(IsProtectedUserDataPath("Maps/Favorites/fav.map"));
    CHECK(IsProtectedUserDataPath("HALLFAME.DAT"));
    CHECK(IsProtectedUserDataPath("LASTGAME.SAV"));
    CHECK(IsProtectedUserDataPath("RandMap.mpr"));
    CHECK(IsProtectedUserDataPath("WDTHist.ini"));
    CHECK(IsProtectedUserDataPath("discord_auth.ini"));
    CHECK(IsProtectedUserDataPath("Discord/Profiles/a.json"));
    CHECK(IsProtectedUserDataPath("install-files.txt"));
    CHECK(!IsProtectedUserDataPath("Game.exe"));
    CHECK(!IsProtectedUserDataPath("rules.ini"));

    // Create real NTFS junction inside temp dir and prove ResolveSafeTargetPath rejects it!
    const auto root = MakeTempRoot(L"junction");
    const auto target_dir = root / L"install";
    const auto outside_dir = root / L"outside";
    std::filesystem::create_directories(target_dir);
    std::filesystem::create_directories(outside_dir);
    const auto junc = target_dir / L"linked_sub";
    std::wstring cmd = L"cmd /c mklink /J \"" + junc.wstring() + L"\" \"" + outside_dir.wstring() + L"\" >NUL 2>&1";
    int rc = _wsystem(cmd.c_str());
    if (rc == 0) {
        std::filesystem::path resolved;
        Result jr = detail::ResolveSafeTargetPath(target_dir, "linked_sub/evil.dat", resolved);
        CHECK(jr.code == StatusCode::SafetyConflict);
        // Clean up junction safely via RemoveDirectoryW (never recursive into outside_dir!)
        RemoveDirectoryW(junc.c_str());
    }
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
}

// 5. .tspd packing, multi-pack split, bit-flip & swapped-chunk tamper detection.
void TestTspdSplitAndTamper() {
    const auto root = MakeTempRoot(L"tspd");
    const auto src = root / L"src";
    const auto packs_dir = root / L"packs";

    std::string big_comp(40000, 'A'); // highly compressible
    std::string incompressible(4000, '\0');
    uint32_t rng = 0x12345678U;
    for (auto& c : incompressible) {
        rng = rng * 1664525U + 1013904223U;
        c = static_cast<char>((rng >> 24) & 0xFF);
    }
    WriteTextFile(src / L"a_comp.bin", big_comp);
    WriteTextFile(src / L"b_rand.bin", incompressible);
    WriteTextFile(src / L"c_empty.bin", "");

    // Force split across multiple packs with small max_pack_bytes = 2500.
    tspd::PackBuilder pb(packs_dir, "split", "", 2500, 6, 0);
    ManifestEntry ea, eb, ec_e;
    CHECK_OK(pb.AddFile(src / L"a_comp.bin", "a_comp.bin", 0, ea));
    CHECK_OK(pb.AddFile(src / L"b_rand.bin", "b_rand.bin", 0, eb));
    CHECK_OK(pb.AddFile(src / L"c_empty.bin", "c_empty.bin", 0, ec_e));
    std::vector<PackRef> packs;
    CHECK_OK(pb.Finish(packs));

    CHECK(packs.size() >= 2);
    CHECK((ea.flags & kEntryFlagStored) == 0);
    CHECK((eb.flags & kEntryFlagStored) != 0);
    CHECK(ec_e.raw_size == 0 && ec_e.pack_index == -1);

    for (const auto& p : packs) {
        CHECK_OK(tspd::VerifyPackFile(packs_dir / detail::Utf8ToWide(p.filename), p.pack_index, p.sha256));
    }

    // Tamper 1 bit inside pack 0's payload -> DecompressAndVerifyToFile MUST reject with CryptoFailed!
    std::filesystem::path p0_path = packs_dir / detail::Utf8ToWide(packs[0].filename);
    std::string p0_bytes = ReadTextFile(p0_path);
    CHECK(p0_bytes.size() > ea.offset + 5);
    p0_bytes[static_cast<size_t>(ea.offset + 5)] ^= 0x80;
    WriteTextFile(p0_path, p0_bytes);

    size_t pos = 0;
    Result bad = tspd::DecompressAndVerifyToFile(
        root / L"out_bad.bin",
        ea.compressed_size,
        ea.raw_size,
        ea.sha256,
        ea.flags,
        [&](uint8_t* dst, size_t max_b, size_t& got) -> Result {
            size_t rem = static_cast<size_t>(ea.compressed_size) - pos;
            size_t take = std::min(max_b, rem);
            std::memcpy(dst, p0_bytes.data() + ea.offset + pos, take);
            pos += take;
            got = take;
            return Result::Ok();
        });
    CHECK(bad.code == StatusCode::CryptoFailed);
    CHECK(!std::filesystem::exists(root / L"out_bad.bin"));

    std::error_code ec;
    std::filesystem::remove_all(root, ec);
}

// 6. Full incremental update, skip-version (v1->v3), Verify & Repair, obsolete preservation, user data preservation,
//    conflicts, shadowing, Inno reg-root + Licences mirroring, install-files.txt, fault rollback & crash journal recovery!
void TestEndToEndPatchingAndSafety() {
    const auto root = MakeTempRoot(L"e2e");
    KeyPair kp;
    CHECK_OK(GenerateEd25519KeyPair("tsde-test-01", kp));
    VerifyOptions vopts;
    vopts.allow_test_pubkey_hex = kp.key_id + ":" + kp.public_key_hex;

    // Create v1, v2, v3 release trees.
    const auto v1_src = root / L"v1_src";
    const auto v2_src = root / L"v2_src";
    const auto v3_src = root / L"v3_src";

    WriteTextFile(v1_src / L"Game.exe", "GAME-BINARY-V1");
    WriteTextFile(v1_src / L"rules.ini", "[General]\nVersion=1\n");
    WriteTextFile(v1_src / L"SUNFIRST.MIX", "MIX-V1");
    WriteTextFile(v1_src / L"LICENSE.md", "GPLv3 V1");
    WriteTextFile(v1_src / L"OpenTS_THIRD_PARTY_LICENSES" / L"zstd.txt", "ZSTD-LIC-V1");
    WriteTextFile(v1_src / L"unchanged.dat", "SAME-FOREVER-DATA-1234567890");
    WriteTextFile(v1_src / L"obsolete_clean.dat", "OBSOLETE-UNMODIFIED");
    WriteTextFile(v1_src / L"obsolete_edited.dat", "OBSOLETE-ORIG");

    // v2 changes Game.exe, rules.ini, adds new_v2.dat
    WriteTextFile(v2_src / L"Game.exe", "GAME-BINARY-V2");
    WriteTextFile(v2_src / L"rules.ini", "[General]\nVersion=2\n");
    WriteTextFile(v2_src / L"SUNFIRST.MIX", "MIX-V1");
    WriteTextFile(v2_src / L"LICENSE.md", "GPLv3 V1");
    WriteTextFile(v2_src / L"OpenTS_THIRD_PARTY_LICENSES" / L"zstd.txt", "ZSTD-LIC-V1");
    WriteTextFile(v2_src / L"unchanged.dat", "SAME-FOREVER-DATA-1234567890");
    WriteTextFile(v2_src / L"new_v2.dat", "ADDED-IN-V2");

    // v3 changes Game.exe, rules.ini, SUNFIRST.MIX, LICENSE.md, zstd.txt, adds new_v3.dat, deletes obsolete_*
    WriteTextFile(v3_src / L"Game.exe", "GAME-BINARY-V3");
    WriteTextFile(v3_src / L"rules.ini", "[General]\nVersion=3\n");
    WriteTextFile(v3_src / L"SUNFIRST.MIX", "MIX-V3");
    WriteTextFile(v3_src / L"LICENSE.md", "GPLv3 V3 UPDATED");
    WriteTextFile(v3_src / L"OpenTS_THIRD_PARTY_LICENSES" / L"zstd.txt", "ZSTD-LIC-V3 UPDATED");
    WriteTextFile(v3_src / L"unchanged.dat", "SAME-FOREVER-DATA-1234567890");
    WriteTextFile(v3_src / L"new_v2.dat", "ADDED-IN-V2");
    WriteTextFile(v3_src / L"new_v3.dat", "ADDED-IN-V3");

    std::string obs_clean_sha, obs_edited_sha, v1_game_sha, v1_rules_sha;
    CHECK_OK(ComputeFileSha256(v1_src / L"obsolete_clean.dat", obs_clean_sha));
    CHECK_OK(ComputeFileSha256(v1_src / L"obsolete_edited.dat", obs_edited_sha));
    CHECK_OK(ComputeFileSha256(v1_src / L"Game.exe", v1_game_sha));
    CHECK_OK(ComputeFileSha256(v1_src / L"rules.ini", v1_rules_sha));

    std::vector<DeletionEntry> v3_dels = {
        {"obsolete_clean.dat", {obs_clean_sha}, "removed"},
        {"obsolete_edited.dat", {obs_edited_sha}, "removed"},
    };
    std::vector<BootstrapAnchorSet> v1_anchors = {
        {"26.12.21a", "public", {{"Game.exe", v1_game_sha}}},
    };

    const auto v3_pkg = root / L"pkg_v3";
    BuildSignedRelease(v3_src, v3_pkg, "26.12.23", "public", kp, "full_inventory", "", v3_dels, v1_anchors);

    // Prepare v1 install with user data, Inno Licences/, isolated HKCU test registry key, and install-files.txt!
    const auto inst = root / L"install_v1";
    std::filesystem::copy(v1_src, inst, std::filesystem::copy_options::recursive);
    WriteTextFile(inst / L"SUN.INI", "[Video]\nScreenWidth=1920\n");
    WriteTextFile(inst / L"OPENTS.INI", "[Updater]\nAutoCheck=1\n");
    WriteTextFile(inst / L"Profiles" / L"Commander" / L"cfg.ini", "user-profile");
    WriteTextFile(inst / L"Saved Games" / L"mission.sav", "save-bytes");
    WriteTextFile(inst / L"Maps" / L"Custom" / L"arena.map", "custom-map");
    WriteTextFile(inst / L"TIBSUN.MIX", "PLAYER-COPIED-STOCK-MIX");
    WriteTextFile(inst / L"obsolete_edited.dat", "USER-MODIFIED-OBSOLETE-KEEP-ME");
    WriteTextFile(inst / L"Licences" / L"LICENSE.md", "GPLv3 V1");
    WriteTextFile(inst / L"Licences" / L"thirdparty" / L"zstd.txt", "ZSTD-LIC-V1");
    WriteTextFile(inst / L"install-files.txt",
                  "Game.exe\r\nrules.ini\r\nSUNFIRST.MIX\r\nLICENSE.md\r\nunchanged.dat\r\nobsolete_clean.dat\r\nobsolete_edited.dat\r\n");
    // Seed SHA256SUMS.txt matching v1 so modified-file conflict detection has baseline hashes on bootstrap!
    WriteTextFile(inst / L"SHA256SUMS.txt", v1_rules_sha + " *rules.ini\n" + v1_game_sha + " *Game.exe\n");

    // Create isolated HKCU Inno test registry entry (NEVER touches real host Uninstall keys!).
    const std::string reg_root = "Software\\TSDE_Updater_UnitTest_" + std::to_string(GetCurrentProcessId());
    const std::wstring reg_key_path =
        detail::Utf8ToWide(reg_root) + L"\\HKLM\\" + env::kInnoAppIdSubkey;
    {
        HKEY hk = nullptr;
        CHECK(RegCreateKeyExW(HKEY_CURRENT_USER, reg_key_path.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &hk, nullptr) == ERROR_SUCCESS);
        std::wstring loc = inst.wstring();
        std::wstring ver = L"26.12.21a";
        RegSetValueExW(hk, L"InstallLocation", 0, REG_SZ, reinterpret_cast<const BYTE*>(loc.c_str()),
                       static_cast<DWORD>((loc.size() + 1) * sizeof(wchar_t)));
        RegSetValueExW(hk, L"DisplayVersion", 0, REG_SZ, reinterpret_cast<const BYTE*>(ver.c_str()),
                       static_cast<DWORD>((ver.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(hk);
    }

    // Load & verify feed + manifest.
    UpdateFeed feed;
    CHECK_OK(FetchAndVerifyFeed(detail::WideToUtf8((v3_pkg / L"update.json").wstring()), vopts, feed));
    PatchManifest m3;
    CHECK_OK(FetchAndVerifyManifest(feed, vopts, m3));

    InstallState st;
    CHECK_OK(DetectInstallState(inst, &m3, st, reg_root));
    CHECK(st.release_id == "26.12.21a");
    CHECK(st.has_inno_registration && st.inno_reg_hive == "HKLM");
    CHECK(st.has_install_files_txt);
    CHECK(st.has_licences_dir);

    // Conflict test 1: stray shadowing art.ini -> MUST abort cleanly with SafetyConflict!
    WriteTextFile(inst / L"art.ini", "STRAY-SHADOW");
    UpdatePlan bad_plan;
    CHECK(BuildUpdatePlan(inst, m3, false, false, st, bad_plan).code == StatusCode::SafetyConflict);
    std::filesystem::remove(inst / L"art.ini");

    // Conflict test 2: unknown .hdp shard in TEM -> MUST abort cleanly with SafetyConflict,
    // while full-only HD/Terrain/BAD/*.hdp MUST NOT false-positive on public/public-overlay manifests (#30)!
    WriteTextFile(inst / L"HD" / L"Terrain" / L"BAD" / L"terrain.hdp", "FULL-ONLY-BADLANDS-SHARD");
    {
        UpdatePlan ok_badlands_plan;
        CHECK_OK(BuildUpdatePlan(inst, m3, false, false, st, ok_badlands_plan));
    }
    WriteTextFile(inst / L"HD" / L"Terrain" / L"TEM" / L"stray.hdp", "STRAY-SHARD");
    CHECK(BuildUpdatePlan(inst, m3, false, false, st, bad_plan).code == StatusCode::SafetyConflict);
    std::filesystem::remove_all(inst / L"HD");

    // Conflict test 3: user edited tracked rules.ini -> MUST abort cleanly with SafetyConflict!
    WriteTextFile(inst / L"rules.ini", "[General]\nUserHack=1\n");
    CHECK(BuildUpdatePlan(inst, m3, false, false, st, bad_plan).code == StatusCode::SafetyConflict);
    WriteTextFile(inst / L"rules.ini", "[General]\nVersion=1\n");

    // Plan skip-version v1 -> v3!
    UpdatePlan plan;
    CHECK_OK(BuildUpdatePlan(inst, m3, false, false, st, plan));
    CHECK(!plan.up_to_date);
    CHECK(plan.files_unchanged == 1);      // unchanged.dat skipped!
    CHECK(plan.files_to_download == 7);    // 5 modified + 2 added
    CHECK(plan.files_to_delete == 1);      // obsolete_clean.dat
    CHECK(plan.files_preserved_obsolete == 1); // obsolete_edited.dat preserved!

    // Stage once, test fault-injected automatic rollback (commit_after_registry -> restores files AND DisplayVersion!).
    CHECK_OK(StageUpdatePlan(inst, m3, plan, vopts));
    CommitOptions fault_opts;
    fault_opts.reg_root_override = reg_root;
    fault_opts.fault_inject = "commit_after_registry";
    Result fr = CommitStagedUpdate(inst, fault_opts, vopts);
    CHECK(fr.code == StatusCode::RolledBack);
    CHECK(ReadTextFile(inst / L"Game.exe") == "GAME-BINARY-V1");
    CHECK(ReadTextFile(inst / L"Licences" / L"LICENSE.md") == "GPLv3 V1");
    CHECK(!std::filesystem::exists(inst / L"new_v3.dat"));
    CHECK(std::filesystem::exists(inst / L"obsolete_clean.dat"));
    {
        std::string cur_disp;
        CHECK_OK(env::GetInnoDisplayVersion("HKLM", st.inno_reg_subkey, reg_root, cur_disp));
        CHECK(cur_disp == "26.12.21a");
    }

    // Re-stage & perform clean commit to v3!
    CHECK_OK(StageUpdatePlan(inst, m3, plan, vopts));
    CommitOptions clean_opts;
    clean_opts.reg_root_override = reg_root;
    CHECK_OK(CommitStagedUpdate(inst, clean_opts, vopts));

    // Verify upgraded files, Licences mirror, Inno DisplayVersion, install-files.txt, state.json, and preserved user data!
    CHECK(ReadTextFile(inst / L"Game.exe") == "GAME-BINARY-V3");
    CHECK(ReadTextFile(inst / L"rules.ini") == "[General]\nVersion=3\n");
    CHECK(ReadTextFile(inst / L"new_v2.dat") == "ADDED-IN-V2");
    CHECK(ReadTextFile(inst / L"new_v3.dat") == "ADDED-IN-V3");
    CHECK(ReadTextFile(inst / L"unchanged.dat") == "SAME-FOREVER-DATA-1234567890");
    CHECK(!std::filesystem::exists(inst / L"obsolete_clean.dat"));
    CHECK(ReadTextFile(inst / L"obsolete_edited.dat") == "USER-MODIFIED-OBSOLETE-KEEP-ME");
    CHECK(ReadTextFile(inst / L"Licences" / L"LICENSE.md") == "GPLv3 V3 UPDATED");
    CHECK(ReadTextFile(inst / L"Licences" / L"thirdparty" / L"zstd.txt") == "ZSTD-LIC-V3 UPDATED");
    CHECK(ReadTextFile(inst / L"SUN.INI") == "[Video]\nScreenWidth=1920\n");
    CHECK(ReadTextFile(inst / L"OPENTS.INI") == "[Updater]\nAutoCheck=1\n");
    CHECK(ReadTextFile(inst / L"Profiles" / L"Commander" / L"cfg.ini") == "user-profile");
    CHECK(ReadTextFile(inst / L"Saved Games" / L"mission.sav") == "save-bytes");
    CHECK(ReadTextFile(inst / L"Maps" / L"Custom" / L"arena.map") == "custom-map");
    CHECK(ReadTextFile(inst / L"TIBSUN.MIX") == "PLAYER-COPIED-STOCK-MIX");
    {
        std::string cur_disp;
        CHECK_OK(env::GetInnoDisplayVersion("HKLM", st.inno_reg_subkey, reg_root, cur_disp));
        CHECK(cur_disp == "26.12.23");
    }
    {
        std::string ifl = ReadTextFile(inst / L"install-files.txt");
        CHECK(ifl.find("new_v3.dat") != std::string::npos);
        CHECK(ifl.find("obsolete_clean.dat") == std::string::npos);
        CHECK(ifl.find("SUN.INI") == std::string::npos);
    }

    // Downgrade rejection test: trying to apply a v2 (26.12.22) manifest onto 26.12.23 MUST fail PolicyRejected!
    const auto v2_pkg = root / L"pkg_v2";
    BuildSignedRelease(v2_src, v2_pkg, "26.12.22", "public", kp);
    PatchManifest m2;
    CHECK_OK(LoadAndVerifyManifest(detail::WideToUtf8((v2_pkg / L"patch.manifest.json").wstring()), vopts, m2));
    InstallState st_v3;
    CHECK_OK(DetectInstallState(inst, &m2, st_v3, reg_root));
    CHECK(st_v3.release_id == "26.12.23");
    UpdatePlan dg_plan;
    CHECK(BuildUpdatePlan(inst, m2, false, false, st_v3, dg_plan).code == StatusCode::PolicyRejected);

    // min_updater_version rejection test!
    const auto v4_pkg = root / L"pkg_v4_future";
    BuildSignedRelease(v3_src, v4_pkg, "26.12.24", "public", kp, "full_inventory", "", {}, {}, kDefaultMaxPackBytes, {}, "99.0.0");
    PatchManifest m4;
    CHECK(LoadAndVerifyManifest(detail::WideToUtf8((v4_pkg / L"patch.manifest.json").wstring()), vopts, m4).code ==
          StatusCode::PolicyRejected);

    // Verify & Repair test: corrupt 1 file and delete 1 file -> repairs ONLY those 2 files!
    WriteTextFile(inst / L"rules.ini", "CORRUPTED-BYTES");
    std::filesystem::remove(inst / L"new_v2.dat");
    UpdatePlan rep_plan;
    CHECK_OK(BuildUpdatePlan(inst, m3, true, false, st_v3, rep_plan));
    CHECK(rep_plan.files_to_download == 2);
    CHECK(rep_plan.files_corrupted == 1);
    CHECK(rep_plan.files_missing == 1);
    CHECK_OK(StageUpdatePlan(inst, m3, rep_plan, vopts));
    CHECK_OK(CommitStagedUpdate(inst, clean_opts, vopts));
    CHECK(ReadTextFile(inst / L"rules.ini") == "[General]\nVersion=3\n");
    CHECK(ReadTextFile(inst / L"new_v2.dat") == "ADDED-IN-V2");

    // Crash journal recovery test: synthesize a mid-commit journal as if killed after 1st swap, call RecoverIncompleteJournal!
    WriteTextFile(inst / L".opents-update" / L"backup" / L"f_0.bak", "GAME-BINARY-V3");
    WriteTextFile(inst / L"Game.exe", "HALF-WRITTEN-CRASH");
    WriteTextFile(inst / L"orphan_new.dat", "ORPHAN-ADDED");
    manifest::CommitJournal crashed;
    crashed.phase = "committing";
    crashed.from_release_id = "26.12.23";
    crashed.to_release_id = "26.12.24";
    crashed.ops.push_back({"replace", "Game.exe", "", "backup/f_0.bak", true, true});
    crashed.ops.push_back({"add", "orphan_new.dat", "", "", false, true});
    CHECK_OK(manifest::SaveCommitJournal(inst / L".opents-update" / L"journal.json", crashed));
    CHECK_OK(RecoverIncompleteJournal(inst, reg_root));
    CHECK(ReadTextFile(inst / L"Game.exe") == "GAME-BINARY-V3");
    CHECK(!std::filesystem::exists(inst / L"orphan_new.dat"));
    CHECK(!std::filesystem::exists(inst / L".opents-update" / L"journal.json"));

    // Regression test (#29): authoritative state.json release_id MUST NOT be overridden by bootstrap_anchors
    // on a delta_only manifest with a mismatched from_release_id, even if anchor file hash matches on disk!
    {
        std::string v3_game_sha;
        CHECK_OK(ComputeFileSha256(inst / L"Game.exe", v3_game_sha));
        const auto delta_src = root / L"delta_bad_base_src";
        WriteTextFile(delta_src / L"rules.ini", "[General]\nVersion=99\n");
        const auto delta_pkg = root / L"delta_bad_base_pkg";
        std::vector<BootstrapAnchorSet> bogus_anchors = {
            {"26.12.24a", "public", {{"Game.exe", v3_game_sha}}},
        };
        BuildSignedRelease(delta_src, delta_pkg, "26.12.24b", "public", kp, "delta_only", "26.12.24a", {}, bogus_anchors);
        PatchManifest m_delta;
        CHECK_OK(LoadAndVerifyManifest(detail::WideToUtf8((delta_pkg / L"patch.manifest.json").wstring()), vopts, m_delta));
        InstallState st_auth;
        CHECK_OK(DetectInstallState(inst, &m_delta, st_auth, reg_root));
        CHECK(st_auth.has_state_file);
        CHECK(st_auth.release_id == "26.12.23");
        UpdatePlan bad_delta_plan;
        CHECK(BuildUpdatePlan(inst, m_delta, false, false, st_auth, bad_delta_plan).code == StatusCode::PolicyRejected);
        // Zero mutations on target dir!
        CHECK(ReadTextFile(inst / L"rules.ini") == "[General]\nVersion=3\n");
    }

    // Clean up isolated HKCU test registry tree!
    RegDeleteTreeW(HKEY_CURRENT_USER, detail::Utf8ToWide(reg_root).c_str());
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
}

// 7. Loopback HTTP Range + 302 Redirect test proving coalesced partial Range downloads work over WinHTTP!
void TestLoopbackHttpRangeAndRedirect() {
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return;

    const auto root = MakeTempRoot(L"http");
    KeyPair kp;
    CHECK_OK(GenerateEd25519KeyPair("http-test-key", kp));
    VerifyOptions vopts;
    vopts.allow_test_pubkey_hex = kp.key_id + ":" + kp.public_key_hex;

    const auto src = root / L"src";
    // Create 1 large unchanged file (512 KiB) and 2 small changed files so HTTP Range downloads << full pack!
    std::string big_unchanged(512 * 1024, '\0');
    uint32_t rng = 0xCAFEBABEU;
    for (auto& c : big_unchanged) {
        rng = rng * 1664525U + 1013904223U;
        c = static_cast<char>((rng >> 24) & 0xFF);
    }
    WriteTextFile(src / L"01_small_a.txt", "SMALL-CHANGED-A-V2");
    WriteTextFile(src / L"02_small_b.txt", "SMALL-CHANGED-B-V2");
    WriteTextFile(src / L"03_big_unchanged.bin", big_unchanged);

    const auto pkg = root / L"pkg";
    BuildSignedRelease(src, pkg, "26.12.25", "public", kp);

    // Local install already has 03_big_unchanged.bin!
    const auto inst = root / L"inst";
    WriteTextFile(inst / L"03_big_unchanged.bin", big_unchanged);

    // Start minimal local HTTP/1.1 server supporting 302 redirect on /cdn/* and 206 Partial Content!
    SOCKET srv = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    CHECK(srv != INVALID_SOCKET);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    CHECK(bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
    int addrlen = sizeof(addr);
    CHECK(getsockname(srv, reinterpret_cast<sockaddr*>(&addr), &addrlen) == 0);
    const uint16_t port = ntohs(addr.sin_port);
    CHECK(listen(srv, 16) == 0);

    std::atomic<bool> stop{false};
    std::atomic<uint64_t> pack_bytes_served{0};
    std::atomic<int> range_requests{0};

    std::thread server_thread([&]() {
        while (!stop.load()) {
            fd_set fds;
            FD_ZERO(&fds);
            FD_SET(srv, &fds);
            timeval tv{0, 50000};
            if (select(0, &fds, nullptr, nullptr, &tv) <= 0) continue;
            SOCKET cli = accept(srv, nullptr, nullptr);
            if (cli == INVALID_SOCKET) continue;

            std::string req;
            char buf[4096];
            while (req.find("\r\n\r\n") == std::string::npos) {
                int n = recv(cli, buf, sizeof(buf), 0);
                if (n <= 0) break;
                req.append(buf, buf + n);
            }
            size_t sp1 = req.find(' ');
            size_t sp2 = (sp1 != std::string::npos) ? req.find(' ', sp1 + 1) : std::string::npos;
            std::string path = (sp1 != std::string::npos && sp2 != std::string::npos) ? req.substr(sp1 + 1, sp2 - sp1 - 1) : "/";

            // Test 302 redirect: /release/<file> -> /cdn/<file>
            if (path.rfind("/release/", 0) == 0) {
                std::string loc = "/cdn/" + path.substr(9);
                std::string resp = "HTTP/1.1 302 Found\r\nLocation: " + loc + "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
                send(cli, resp.data(), static_cast<int>(resp.size()), 0);
                closesocket(cli);
                continue;
            }

            std::string fname = path;
            if (fname.rfind("/cdn/", 0) == 0) fname = fname.substr(5);
            else if (!fname.empty() && fname.front() == '/') fname = fname.substr(1);

            std::filesystem::path fpath = pkg / detail::Utf8ToWide(fname);
            std::string data;
            if (!manifest::ReadFileAll(fpath, data).ok()) {
                std::string resp = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
                send(cli, resp.data(), static_cast<int>(resp.size()), 0);
                closesocket(cli);
                continue;
            }

            // Parse optional Range: bytes=start-end header.
            bool has_range = false;
            uint64_t rstart = 0, rend = 0;
            size_t rpos = req.find("Range: bytes=");
            if (rpos == std::string::npos) rpos = req.find("range: bytes=");
            if (rpos != std::string::npos) {
                size_t eol = req.find("\r\n", rpos);
                std::string rv = req.substr(rpos + 13, eol - (rpos + 13));
                size_t dash = rv.find('-');
                if (dash != std::string::npos) {
                    rstart = std::stoull(rv.substr(0, dash));
                    rend = std::stoull(rv.substr(dash + 1));
                    if (rend >= data.size()) rend = data.size() - 1;
                    has_range = (rstart <= rend);
                }
            }

            if (has_range) {
                ++range_requests;
                uint64_t len = rend - rstart + 1;
                if (fname.ends_with(".tspd")) pack_bytes_served += len;
                std::string hdr =
                    "HTTP/1.1 206 Partial Content\r\n"
                    "Content-Range: bytes " + std::to_string(rstart) + "-" + std::to_string(rend) + "/" + std::to_string(data.size()) + "\r\n"
                    "Content-Length: " + std::to_string(len) + "\r\n"
                    "Connection: close\r\n\r\n";
                send(cli, hdr.data(), static_cast<int>(hdr.size()), 0);
                send(cli, data.data() + rstart, static_cast<int>(len), 0);
            } else {
                if (fname.ends_with(".tspd")) pack_bytes_served += data.size();
                std::string hdr =
                    "HTTP/1.1 200 OK\r\n"
                    "Content-Length: " + std::to_string(data.size()) + "\r\n"
                    "Connection: close\r\n\r\n";
                send(cli, hdr.data(), static_cast<int>(hdr.size()), 0);
                send(cli, data.data(), static_cast<int>(data.size()), 0);
            }
            closesocket(cli);
        }
    });

    const std::string feed_url = "http://127.0.0.1:" + std::to_string(port) + "/release/update.json";
    UpdateFeed feed;
    CHECK_OK(FetchAndVerifyFeed(feed_url, vopts, feed));
    PatchManifest m;
    CHECK_OK(FetchAndVerifyManifest(feed, vopts, m));

    InstallState st;
    CHECK_OK(DetectInstallState(inst, &m, st));
    UpdatePlan plan;
    CHECK_OK(BuildUpdatePlan(inst, m, false, false, st, plan));
    CHECK(plan.files_to_download == 2);
    CHECK(plan.files_unchanged == 1);

    CHECK_OK(StageUpdatePlan(inst, m, plan, vopts));
    CommitOptions copts;
    CHECK_OK(CommitStagedUpdate(inst, copts, vopts));

    stop.store(true);
    closesocket(srv);
    server_thread.join();
    WSACleanup();

    CHECK(ReadTextFile(inst / L"01_small_a.txt") == "SMALL-CHANGED-A-V2");
    CHECK(ReadTextFile(inst / L"02_small_b.txt") == "SMALL-CHANGED-B-V2");
    // Coalesced Range request fetched ONLY the 2 tiny files (~100 bytes), NOT the 512 KiB unchanged file!
    CHECK(range_requests.load() == 1);
    CHECK(pack_bytes_served.load() < 4096);

    std::error_code ec;
    std::filesystem::remove_all(root, ec);
}

} // namespace

int main() {
    TestRfc8032Ed25519Vectors();
    TestCryptoPolicyAndTamper();
    TestVersionComparison();
    TestPathSafetyAndJunction();
    TestTspdSplitAndTamper();
    TestEndToEndPatchingAndSafety();
    TestLoopbackHttpRangeAndRedirect();

    if (g_failures == 0) {
        std::cout << "ALL UpdaterCoreTest checks PASSED!\n";
        return 0;
    }
    std::cerr << g_failures << " UpdaterCoreTest check(s) FAILED!\n";
    return 1;
}
