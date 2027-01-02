#include "updater/updater_core.h"

#include "crypto.h"
#include "json_lite.h"
#include "manifest.h"
#include "path_safety.h"
#include "tspd.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using namespace tsde::updater;

namespace {

void PrintUsage() {
    std::cout
        << "tsde-patchpack " << kUpdaterVersion << " - TSDE incremental patch pack & Ed25519 sign CLI\n\n"
        << "Subcommands:\n"
        << "  keygen --out-private <path> --out-public <path> [--key-id <id>]\n"
        << "  pack --to-dir <dir> --out-dir <dir> --release-id <id> --channel <public|public-overlay|full-offline>\n"
        << "       [--engine-version <ver>] [--key-id <id>] [--private-key <path>]\n"
        << "       [--from-dir <dir> | --from-sums <SHA256SUMS.txt>] [--to-sums <SHA256SUMS.txt>]\n"
        << "       [--from-release-id <id>] [--mode full|delta] [--emit-delta-pack]\n"
        << "       [--min-updater-version <ver>] [--summary <text>] [--patch-notes <text> | --patch-notes-file <path>]\n"
        << "       [--pack-prefix <prefix>] [--base-url <url>] [--max-pack-bytes <bytes>] [--zstd-level <1..19>]\n"
        << "       [--include-list <path>] [--deletions-json <path> | --obsolete-files-json <path>]\n"
        << "       [--expected-old-hashes-json <path>] [--anchors-json <path> | --bootstrap-anchors-json <path>]\n"
        << "       [--shadow-checks-json <path>] [--offline-only] [--offline-notice <text>] [--stats-json <path>]\n"
        << "  sign --input <path> --output <sig_path> --purpose <update-feed|patch-manifest> --private-key <path>\n"
        << "  verify --manifest <path> [--sig <path>] [--public-key <path> | --pubkey-hex <key_id:hex|hex>] [--packs-dir <dir>]\n"
        << "  verify-feed --feed <path> [--sig <path>] [--public-key <path> | --pubkey-hex <key_id:hex|hex>]\n";
}

bool IsDefaultExcludedMetaFile(std::string_view rel_path) {
    const std::string k = detail::NormalizeRelPathKey(rel_path);
    return k == "sha256sums.txt" ||
           k == "filecount.txt" ||
           k == "package-info.txt" ||
           k == "package-meta.json";
}

struct PrivateKeyFile {
    std::string key_id;
    std::string seed_hex;
    std::string public_key_hex;
};

Result LoadPrivateKeyFile(const std::filesystem::path& path, PrivateKeyFile& out) {
    std::string raw;
    Result rr = manifest::ReadFileAll(path, raw);
    if (!rr.ok()) return rr;
    json::Value root;
    std::string err;
    if (!json::Parse(raw, root, err) || !root.is_object()) {
        return Result::Error(StatusCode::InvalidArgs, "Invalid private key JSON: " + err);
    }
    out.key_id = root.get_string("key_id");
    out.seed_hex = detail::ToLowerAscii(root.get_string("seed"));
    out.public_key_hex = detail::ToLowerAscii(root.get_string("public_key"));
    if (out.key_id.empty() || !crypto::IsValidSha256Hex(out.seed_hex)) {
        return Result::Error(StatusCode::InvalidArgs, "Private key JSON missing valid key_id or 64-hex seed");
    }
    return Result::Ok();
}

Result LoadPublicKeySpec(
    const std::string& public_key_path,
    const std::string& pubkey_hex,
    VerifyOptions& out_opts) {
    if (!public_key_path.empty()) {
        std::string raw;
        Result rr = manifest::ReadFileAll(detail::Utf8ToWide(public_key_path), raw);
        if (!rr.ok()) return rr;
        json::Value root;
        std::string err;
        if (!json::Parse(raw, root, err) || !root.is_object()) {
            return Result::Error(StatusCode::InvalidArgs, "Invalid public key JSON: " + err);
        }
        std::string kid = root.get_string("key_id");
        std::string hex = detail::ToLowerAscii(root.get_string("public_key"));
        if (kid.empty() || !crypto::IsValidSha256Hex(hex)) {
            return Result::Error(StatusCode::InvalidArgs, "Public key JSON missing valid key_id or public_key");
        }
        out_opts.allow_test_pubkey_hex = kid + ":" + hex;
    } else if (!pubkey_hex.empty()) {
        out_opts.allow_test_pubkey_hex = pubkey_hex;
    }
    return Result::Ok();
}

Result CollectDirectoryFiles(
    const std::filesystem::path& dir,
    std::vector<std::string>& out_rel_paths) {
    out_rel_paths.clear();
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) {
        return Result::Error(StatusCode::IoError, "Directory not found: " + dir.string());
    }
    for (auto it = std::filesystem::recursive_directory_iterator(dir, ec);
         !ec && it != std::filesystem::recursive_directory_iterator();
         it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        std::filesystem::path rel_p = std::filesystem::relative(it->path(), dir, ec);
        if (ec) continue;
        std::string rel = detail::WideToUtf8(rel_p.wstring());
        std::replace(rel.begin(), rel.end(), '\\', '/');
        if (IsDefaultExcludedMetaFile(rel)) continue;
        if (IsProtectedUserDataPath(rel)) continue;
        if (!IsValidRelativePatchPath(rel)) continue;
        out_rel_paths.push_back(std::move(rel));
    }
    std::sort(out_rel_paths.begin(), out_rel_paths.end(), [](const std::string& a, const std::string& b) {
        return detail::NormalizeRelPathKey(a) < detail::NormalizeRelPathKey(b);
    });
    return Result::Ok();
}

Result LoadIncludeList(const std::filesystem::path& path, std::vector<std::string>& out_rel_paths) {
    out_rel_paths.clear();
    std::string raw;
    Result rr = manifest::ReadFileAll(path, raw);
    if (!rr.ok()) return rr;
    size_t pos = 0;
    if (raw.size() >= 3 &&
        static_cast<unsigned char>(raw[0]) == 0xEF &&
        static_cast<unsigned char>(raw[1]) == 0xBB &&
        static_cast<unsigned char>(raw[2]) == 0xBF) {
        pos = 3;
    }
    std::unordered_set<std::string> seen;
    while (pos < raw.size()) {
        size_t eol = raw.find('\n', pos);
        std::string line = (eol == std::string::npos) ? raw.substr(pos) : raw.substr(pos, eol - pos);
        pos = (eol == std::string::npos) ? raw.size() : eol + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
        size_t start = 0;
        while (start < line.size() && (line[start] == ' ' || line[start] == '\t')) ++start;
        line.erase(0, start);
        if (line.empty() || line.front() == '#') continue;
        std::replace(line.begin(), line.end(), '\\', '/');
        std::string err;
        if (!IsValidRelativePatchPath(line, &err)) {
            return Result::Error(StatusCode::SafetyConflict, "Invalid path in --include-list '" + line + "': " + err);
        }
        if (IsProtectedUserDataPath(line)) {
            return Result::Error(StatusCode::SafetyConflict, "Protected user-data path in --include-list: " + line);
        }
        if (seen.insert(detail::NormalizeRelPathKey(line)).second) {
            out_rel_paths.push_back(std::move(line));
        }
    }
    std::sort(out_rel_paths.begin(), out_rel_paths.end(), [](const std::string& a, const std::string& b) {
        return detail::NormalizeRelPathKey(a) < detail::NormalizeRelPathKey(b);
    });
    return Result::Ok();
}

int CmdKeygen(const std::vector<std::string>& args) {
    std::string out_priv;
    std::string out_pub;
    std::string key_id = "tsde-2027-01";

    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--out-private" && i + 1 < args.size()) out_priv = args[++i];
        else if (args[i] == "--out-public" && i + 1 < args.size()) out_pub = args[++i];
        else if (args[i] == "--key-id" && i + 1 < args.size()) key_id = args[++i];
        else {
            std::cerr << "Unknown or incomplete option: " << args[i] << "\n";
            return static_cast<int>(StatusCode::InvalidArgs);
        }
    }
    if (out_priv.empty() || out_pub.empty()) {
        std::cerr << "keygen requires --out-private and --out-public\n";
        return static_cast<int>(StatusCode::InvalidArgs);
    }

    KeyPair kp;
    Result r = GenerateEd25519KeyPair(key_id, kp);
    if (!r.ok()) {
        std::cerr << "keygen error: " << r.message << "\n";
        return static_cast<int>(r.code);
    }

    json::Value priv = json::Value::MakeObject();
    priv.set("schema", 1);
    priv.set("alg", "ed25519");
    priv.set("key_id", kp.key_id);
    priv.set("seed", kp.seed_hex);
    priv.set("public_key", kp.public_key_hex);
    priv.set("created_at", detail::CurrentUtcIso8601());

    json::Value pub = json::Value::MakeObject();
    pub.set("schema", 1);
    pub.set("alg", "ed25519");
    pub.set("key_id", kp.key_id);
    pub.set("public_key", kp.public_key_hex);
    pub.set("created_at", detail::CurrentUtcIso8601());

    Result wp = manifest::WriteFileAtomic(detail::Utf8ToWide(out_priv), json::Dump(priv, 2) + "\n");
    if (!wp.ok()) {
        std::cerr << "Failed to write private key: " << wp.message << "\n";
        return static_cast<int>(wp.code);
    }
    Result wpub = manifest::WriteFileAtomic(detail::Utf8ToWide(out_pub), json::Dump(pub, 2) + "\n");
    if (!wpub.ok()) {
        std::cerr << "Failed to write public key: " << wpub.message << "\n";
        return static_cast<int>(wpub.code);
    }

    std::cout << "Generated Ed25519 keypair\n"
              << "  key_id     : " << kp.key_id << "\n"
              << "  public_key : " << kp.public_key_hex << "\n"
              << "  private    : " << out_priv << " (KEEP OFFLINE; NEVER COMMIT)\n"
              << "  public     : " << out_pub << "\n";
    return 0;
}

int CmdSign(const std::vector<std::string>& args) {
    std::string input_path;
    std::string output_path;
    std::string purpose;
    std::string priv_path;

    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--input" && i + 1 < args.size()) input_path = args[++i];
        else if (args[i] == "--output" && i + 1 < args.size()) output_path = args[++i];
        else if (args[i] == "--purpose" && i + 1 < args.size()) purpose = args[++i];
        else if (args[i] == "--private-key" && i + 1 < args.size()) priv_path = args[++i];
        else {
            std::cerr << "Unknown or incomplete option: " << args[i] << "\n";
            return static_cast<int>(StatusCode::InvalidArgs);
        }
    }
    if (input_path.empty() || purpose.empty() || priv_path.empty()) {
        std::cerr << "sign requires --input, --purpose <update-feed|patch-manifest>, and --private-key\n";
        return static_cast<int>(StatusCode::InvalidArgs);
    }
    if (output_path.empty()) output_path = input_path + ".sig";

    PrivateKeyFile pk;
    Result lr = LoadPrivateKeyFile(detail::Utf8ToWide(priv_path), pk);
    if (!lr.ok()) {
        std::cerr << lr.message << "\n";
        return static_cast<int>(lr.code);
    }
    std::string payload;
    Result rr = manifest::ReadFileAll(detail::Utf8ToWide(input_path), payload);
    if (!rr.ok()) {
        std::cerr << rr.message << "\n";
        return static_cast<int>(rr.code);
    }
    std::string sig_json;
    Result sr = SignBytesDetached(purpose, pk.key_id, pk.seed_hex, payload.data(), payload.size(), sig_json);
    if (!sr.ok()) {
        std::cerr << sr.message << "\n";
        return static_cast<int>(sr.code);
    }
    Result wr = manifest::WriteFileAtomic(detail::Utf8ToWide(output_path), sig_json);
    if (!wr.ok()) {
        std::cerr << wr.message << "\n";
        return static_cast<int>(wr.code);
    }
    std::cout << "Signed " << input_path << " -> " << output_path << " (key_id=" << pk.key_id << ")\n";
    return 0;
}

int CmdVerify(const std::vector<std::string>& args) {
    std::string manifest_path;
    std::string sig_path;
    std::string pub_path;
    std::string pub_hex;
    std::string packs_dir;

    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--manifest" && i + 1 < args.size()) manifest_path = args[++i];
        else if (args[i] == "--sig" && i + 1 < args.size()) sig_path = args[++i];
        else if (args[i] == "--public-key" && i + 1 < args.size()) pub_path = args[++i];
        else if (args[i] == "--pubkey-hex" && i + 1 < args.size()) pub_hex = args[++i];
        else if (args[i] == "--packs-dir" && i + 1 < args.size()) packs_dir = args[++i];
        else {
            std::cerr << "Unknown or incomplete option: " << args[i] << "\n";
            return static_cast<int>(StatusCode::InvalidArgs);
        }
    }
    if (manifest_path.empty()) {
        std::cerr << "verify requires --manifest <path>\n";
        return static_cast<int>(StatusCode::InvalidArgs);
    }

    VerifyOptions vopts;
    Result kr = LoadPublicKeySpec(pub_path, pub_hex, vopts);
    if (!kr.ok()) {
        std::cerr << kr.message << "\n";
        return static_cast<int>(kr.code);
    }

    std::string raw_json;
    Result rr = manifest::ReadFileAll(detail::Utf8ToWide(manifest_path), raw_json);
    if (!rr.ok()) {
        std::cerr << rr.message << "\n";
        return static_cast<int>(rr.code);
    }
    if (sig_path.empty()) sig_path = manifest_path + ".sig";
    std::string raw_sig;
    Result sr = manifest::ReadFileAll(detail::Utf8ToWide(sig_path), raw_sig);
    if (!sr.ok()) {
        std::cerr << "Missing signature file " << sig_path << ": " << sr.message << "\n";
        return static_cast<int>(StatusCode::CryptoFailed);
    }

    PatchManifest m;
    Result pr = manifest::ParsePatchManifest(raw_json, m);
    if (!pr.ok()) {
        std::cerr << "Manifest parse error: " << pr.message << "\n";
        return static_cast<int>(pr.code);
    }
    Result vr = VerifyBytesDetached("patch-manifest", m.key_id, raw_json.data(), raw_json.size(), raw_sig, vopts);
    if (!vr.ok()) {
        std::cerr << "Signature verification FAILED: " << vr.message << "\n";
        return static_cast<int>(vr.code);
    }

    if (!packs_dir.empty()) {
        const std::filesystem::path pdir = detail::Utf8ToWide(packs_dir);
        for (const auto& p : m.packs) {
            Result pvr = tspd::VerifyPackFile(pdir / detail::Utf8ToWide(p.filename), p.pack_index, p.sha256);
            if (!pvr.ok()) {
                std::cerr << "Pack verification FAILED (" << p.filename << "): " << pvr.message << "\n";
                return static_cast<int>(pvr.code);
            }
        }
        for (const auto& dp : m.delta_packs) {
            Result pvr = tspd::VerifyPackFile(pdir / detail::Utf8ToWide(dp.filename), dp.pack_index, dp.sha256);
            if (!pvr.ok()) {
                std::cerr << "Delta pack verification FAILED (" << dp.filename << "): " << pvr.message << "\n";
                return static_cast<int>(pvr.code);
            }
        }
    }

    std::cout << "OK: verified manifest " << m.release_id << " (" << m.channel << ", " << m.manifest_kind
              << ", " << m.files.size() << " files, " << m.deletions.size() << " deletions, "
              << m.packs.size() << " pack(s))\n";
    return 0;
}

int CmdVerifyFeed(const std::vector<std::string>& args) {
    std::string feed_path;
    std::string sig_path;
    std::string pub_path;
    std::string pub_hex;

    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--feed" && i + 1 < args.size()) feed_path = args[++i];
        else if (args[i] == "--sig" && i + 1 < args.size()) sig_path = args[++i];
        else if (args[i] == "--public-key" && i + 1 < args.size()) pub_path = args[++i];
        else if (args[i] == "--pubkey-hex" && i + 1 < args.size()) pub_hex = args[++i];
        else {
            std::cerr << "Unknown or incomplete option: " << args[i] << "\n";
            return static_cast<int>(StatusCode::InvalidArgs);
        }
    }
    if (feed_path.empty()) {
        std::cerr << "verify-feed requires --feed <path>\n";
        return static_cast<int>(StatusCode::InvalidArgs);
    }

    VerifyOptions vopts;
    Result kr = LoadPublicKeySpec(pub_path, pub_hex, vopts);
    if (!kr.ok()) {
        std::cerr << kr.message << "\n";
        return static_cast<int>(kr.code);
    }

    std::string raw_json;
    Result rr = manifest::ReadFileAll(detail::Utf8ToWide(feed_path), raw_json);
    if (!rr.ok()) {
        std::cerr << rr.message << "\n";
        return static_cast<int>(rr.code);
    }
    if (sig_path.empty()) sig_path = feed_path + ".sig";
    std::string raw_sig;
    Result sr = manifest::ReadFileAll(detail::Utf8ToWide(sig_path), raw_sig);
    if (!sr.ok()) {
        std::cerr << "Missing signature file " << sig_path << ": " << sr.message << "\n";
        return static_cast<int>(StatusCode::CryptoFailed);
    }

    UpdateFeed f;
    Result pr = manifest::ParseUpdateFeed(raw_json, f);
    if (!pr.ok()) {
        std::cerr << "Feed parse error: " << pr.message << "\n";
        return static_cast<int>(pr.code);
    }
    Result vr = VerifyBytesDetached("update-feed", f.key_id, raw_json.data(), raw_json.size(), raw_sig, vopts);
    if (!vr.ok()) {
        std::cerr << "Feed signature verification FAILED: " << vr.message << "\n";
        return static_cast<int>(vr.code);
    }
    std::cout << "OK: verified feed " << f.release_id << " (" << f.channel << ", key_id=" << f.key_id << ")\n";
    return 0;
}

int CmdPack(const std::vector<std::string>& args) {
    std::string to_dir;
    std::string out_dir;
    std::string release_id;
    std::string engine_version;
    std::string channel;
    std::string key_id;
    std::string priv_key_path;
    std::string from_dir;
    std::string from_sums_path;
    std::string to_sums_path;
    std::string from_release_id;
    std::string mode = "full";
    bool emit_delta_pack = false;
    std::string min_updater_ver = kUpdaterVersion;
    std::string summary;
    std::string patch_notes;
    std::string patch_notes_file;
    std::string pack_prefix;
    std::string base_url;
    uint64_t max_pack_bytes = kDefaultMaxPackBytes;
    int zstd_level = 6;
    std::string include_list_path;
    std::string deletions_json_path;
    std::string expected_old_hashes_json_path;
    std::string anchors_json_path;
    std::string shadow_checks_json_path;
    bool offline_only = false;
    std::string offline_notice;
    std::string stats_json_path;

    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        auto next_val = [&](std::string& dst) -> bool {
            if (i + 1 >= args.size()) return false;
            dst = args[++i];
            return true;
        };
        if (a == "--to-dir") { if (!next_val(to_dir)) return 2; }
        else if (a == "--out-dir") { if (!next_val(out_dir)) return 2; }
        else if (a == "--release-id") { if (!next_val(release_id)) return 2; }
        else if (a == "--engine-version") { if (!next_val(engine_version)) return 2; }
        else if (a == "--channel") { if (!next_val(channel)) return 2; }
        else if (a == "--key-id") { if (!next_val(key_id)) return 2; }
        else if (a == "--private-key") { if (!next_val(priv_key_path)) return 2; }
        else if (a == "--from-dir") { if (!next_val(from_dir)) return 2; }
        else if (a == "--from-sums") { if (!next_val(from_sums_path)) return 2; }
        else if (a == "--to-sums") { if (!next_val(to_sums_path)) return 2; }
        else if (a == "--from-release-id") { if (!next_val(from_release_id)) return 2; }
        else if (a == "--mode") { if (!next_val(mode)) return 2; }
        else if (a == "--emit-delta-pack") { emit_delta_pack = true; }
        else if (a == "--min-updater-version") { if (!next_val(min_updater_ver)) return 2; }
        else if (a == "--summary") { if (!next_val(summary)) return 2; }
        else if (a == "--patch-notes") { if (!next_val(patch_notes)) return 2; }
        else if (a == "--patch-notes-file") { if (!next_val(patch_notes_file)) return 2; }
        else if (a == "--pack-prefix") { if (!next_val(pack_prefix)) return 2; }
        else if (a == "--base-url") { if (!next_val(base_url)) return 2; }
        else if (a == "--max-pack-bytes") {
            std::string s;
            if (!next_val(s)) return 2;
            max_pack_bytes = std::stoull(s);
        } else if (a == "--zstd-level") {
            std::string s;
            if (!next_val(s)) return 2;
            zstd_level = std::stoi(s);
        } else if (a == "--include-list") { if (!next_val(include_list_path)) return 2; }
        else if (a == "--deletions-json" || a == "--obsolete-files-json") { if (!next_val(deletions_json_path)) return 2; }
        else if (a == "--expected-old-hashes-json") { if (!next_val(expected_old_hashes_json_path)) return 2; }
        else if (a == "--anchors-json" || a == "--bootstrap-anchors-json") { if (!next_val(anchors_json_path)) return 2; }
        else if (a == "--shadow-checks-json") { if (!next_val(shadow_checks_json_path)) return 2; }
        else if (a == "--offline-only") { offline_only = true; }
        else if (a == "--offline-notice") { if (!next_val(offline_notice)) return 2; }
        else if (a == "--stats-json") { if (!next_val(stats_json_path)) return 2; }
        else {
            std::cerr << "Unknown pack option: " << a << "\n";
            return static_cast<int>(StatusCode::InvalidArgs);
        }
    }

    if (to_dir.empty() || out_dir.empty() || release_id.empty() || channel.empty()) {
        std::cerr << "pack requires --to-dir, --out-dir, --release-id, and --channel\n";
        return static_cast<int>(StatusCode::InvalidArgs);
    }
    if (mode != "full" && mode != "delta") {
        std::cerr << "--mode must be 'full' or 'delta'\n";
        return static_cast<int>(StatusCode::InvalidArgs);
    }
    if (mode == "delta" && from_release_id.empty()) {
        std::cerr << "--mode delta requires --from-release-id\n";
        return static_cast<int>(StatusCode::InvalidArgs);
    }
    if (engine_version.empty()) engine_version = release_id;
    if (pack_prefix.empty()) pack_prefix = "tsde-" + release_id + "-" + channel;

    PrivateKeyFile priv_key;
    bool has_priv_key = false;
    if (!priv_key_path.empty()) {
        Result kr = LoadPrivateKeyFile(detail::Utf8ToWide(priv_key_path), priv_key);
        if (!kr.ok()) {
            std::cerr << "Private key error: " << kr.message << "\n";
            return static_cast<int>(kr.code);
        }
        has_priv_key = true;
        if (key_id.empty()) key_id = priv_key.key_id;
        else if (key_id != priv_key.key_id) {
            std::cerr << "WARNING: overriding --key-id with private key's key_id '" << priv_key.key_id << "'\n";
            key_id = priv_key.key_id;
        }
    }
    if (key_id.empty()) key_id = "tsde-2027-01";

    if (!patch_notes_file.empty()) {
        Result nr = manifest::ReadFileAll(detail::Utf8ToWide(patch_notes_file), patch_notes);
        if (!nr.ok()) {
            std::cerr << "Failed to read --patch-notes-file: " << nr.message << "\n";
            return static_cast<int>(nr.code);
        }
    }

    const std::filesystem::path to_root = detail::Utf8ToWide(to_dir);
    const std::filesystem::path out_root = detail::Utf8ToWide(out_dir);

    // 1. Gather target files (explicit --include-list OR scan --to-dir).
    std::vector<std::string> all_to_files;
    if (!include_list_path.empty()) {
        Result lr = LoadIncludeList(detail::Utf8ToWide(include_list_path), all_to_files);
        if (!lr.ok()) {
            std::cerr << lr.message << "\n";
            return static_cast<int>(lr.code);
        }
    } else {
        Result cr = CollectDirectoryFiles(to_root, all_to_files);
        if (!cr.ok()) {
            std::cerr << cr.message << "\n";
            return static_cast<int>(cr.code);
        }
    }

    // 2. Load optional --from-sums / --from-dir baseline inventory (lower_rel -> sha256, plus original case rel paths).
    std::unordered_map<std::string, std::string> from_hashes;
    std::vector<std::pair<std::string, std::string>> from_ordered;
    if (!from_sums_path.empty()) {
        Result sr = manifest::ParseSha256SumsFile(detail::Utf8ToWide(from_sums_path), from_hashes, &from_ordered);
        if (!sr.ok()) {
            std::cerr << "Failed to read --from-sums: " << sr.message << "\n";
            return static_cast<int>(sr.code);
        }
    } else if (!from_dir.empty()) {
        std::filesystem::path from_root = detail::Utf8ToWide(from_dir);
        std::vector<std::string> ffiles;
        Result cr = CollectDirectoryFiles(from_root, ffiles);
        if (!cr.ok()) {
            std::cerr << "Failed to scan --from-dir: " << cr.message << "\n";
            return static_cast<int>(cr.code);
        }
        for (const auto& rel : ffiles) {
            std::string h;
            Result hr = ComputeFileSha256(from_root / detail::Utf8ToWide(rel), h);
            if (!hr.ok()) {
                std::cerr << hr.message << "\n";
                return static_cast<int>(hr.code);
            }
            from_hashes[detail::NormalizeRelPathKey(rel)] = h;
            from_ordered.emplace_back(rel, std::move(h));
        }
    }

    // Load optional --to-sums for fast skipping of unchanged files in --mode delta (packed files are STILL live-hashed!).
    std::unordered_map<std::string, std::string> to_sums_hint;
    if (!to_sums_path.empty()) {
        Result sr = manifest::ParseSha256SumsFile(detail::Utf8ToWide(to_sums_path), to_sums_hint);
        if (!sr.ok()) {
            std::cerr << "Failed to read --to-sums: " << sr.message << "\n";
            return static_cast<int>(sr.code);
        }
    }

    // Load optional --expected-old-hashes-json
    std::unordered_map<std::string, std::vector<std::string>> extra_old_hashes;
    if (!expected_old_hashes_json_path.empty()) {
        std::string raw;
        Result rr = manifest::ReadFileAll(detail::Utf8ToWide(expected_old_hashes_json_path), raw);
        if (!rr.ok()) { std::cerr << rr.message << "\n"; return static_cast<int>(rr.code); }
        json::Value root;
        std::string perr;
        if (!json::Parse(raw, root, perr) || !root.is_object()) {
            std::cerr << "Invalid --expected-old-hashes-json: " << perr << "\n";
            return static_cast<int>(StatusCode::InvalidArgs);
        }
        for (const auto& kv : root.as_object()) {
            std::string k = detail::NormalizeRelPathKey(kv.first);
            if (kv.second.is_string()) {
                extra_old_hashes[k].push_back(detail::ToLowerAscii(kv.second.as_string()));
            } else if (kv.second.is_array()) {
                for (const auto& v : kv.second.as_array()) {
                    if (v.is_string()) extra_old_hashes[k].push_back(detail::ToLowerAscii(v.as_string()));
                }
            }
        }
    }

    // 3. Determine files to pack.
    std::vector<std::string> files_to_pack;
    std::unordered_set<std::string> to_key_set;
    for (const auto& rel : all_to_files) {
        to_key_set.insert(detail::NormalizeRelPathKey(rel));
    }

    if (mode == "delta" && !from_hashes.empty() && include_list_path.empty()) {
        for (const auto& rel : all_to_files) {
            const std::string key = detail::NormalizeRelPathKey(rel);
            auto fit = from_hashes.find(key);
            if (fit == from_hashes.end()) {
                files_to_pack.push_back(rel); // Added
                continue;
            }
            // Check against --to-sums hint first if provided, else compute live SHA-256.
            auto tit = to_sums_hint.find(key);
            if (tit != to_sums_hint.end()) {
                if (!crypto::ConstantTimeEqualsHex(fit->second, tit->second)) {
                    files_to_pack.push_back(rel); // Modified
                }
            } else {
                std::string cur_sha;
                Result hr = ComputeFileSha256(to_root / detail::Utf8ToWide(rel), cur_sha);
                if (!hr.ok()) {
                    std::cerr << hr.message << "\n";
                    return static_cast<int>(hr.code);
                }
                if (!crypto::ConstantTimeEqualsHex(fit->second, cur_sha)) {
                    files_to_pack.push_back(rel); // Modified
                }
            }
        }
    } else {
        files_to_pack = all_to_files;
    }

    // 4. Pack files into chunked .tspd packs (<= max_pack_bytes).
    PatchManifest m;
    m.schema = 1;
    m.release_id = release_id;
    m.engine_version = engine_version;
    m.min_updater_version = min_updater_ver;
    m.channel = channel;
    m.manifest_kind = (mode == "delta") ? "delta_only" : "full_inventory";
    m.from_release_id = from_release_id;
    m.published_at = detail::CurrentUtcIso8601();
    m.key_id = key_id;
    m.updater_version = kUpdaterVersion;

    uint64_t total_raw_bytes = 0;
    uint64_t total_compressed_bytes = 0;
    uint32_t added_count = 0;
    uint32_t modified_count = 0;

    tspd::PackBuilder builder(out_root, pack_prefix, base_url, max_pack_bytes, zstd_level, 0);
    std::vector<std::string> changed_rel_for_delta_pack;

    for (const auto& rel : files_to_pack) {
        const std::filesystem::path src = to_root / detail::Utf8ToWide(rel);
        const uint32_t base_flags = detail::ClassifyEntryFlags(rel);
        ManifestEntry entry;
        Result ar = builder.AddFile(src, rel, base_flags, entry);
        if (!ar.ok()) {
            std::cerr << "Pack error on '" << rel << "': " << ar.message << "\n";
            return static_cast<int>(ar.code);
        }

        const std::string key = detail::NormalizeRelPathKey(rel);
        if (auto fit = from_hashes.find(key); fit != from_hashes.end()) {
            if (!crypto::ConstantTimeEqualsHex(fit->second, entry.sha256)) {
                entry.expected_old_sha256.push_back(fit->second);
                changed_rel_for_delta_pack.push_back(rel);
                ++modified_count;
            }
        } else {
            changed_rel_for_delta_pack.push_back(rel);
            ++added_count;
        }
        if (auto eit = extra_old_hashes.find(key); eit != extra_old_hashes.end()) {
            for (const auto& h : eit->second) {
                if (std::find(entry.expected_old_sha256.begin(), entry.expected_old_sha256.end(), h) ==
                    entry.expected_old_sha256.end()) {
                    entry.expected_old_sha256.push_back(h);
                }
            }
        }

        total_raw_bytes += entry.raw_size;
        total_compressed_bytes += entry.compressed_size;
        m.files.push_back(std::move(entry));
    }

    Result fr = builder.Finish(m.packs);
    if (!fr.ok()) {
        std::cerr << "Pack finalization failed: " << fr.message << "\n";
        return static_cast<int>(fr.code);
    }

    // 5. Optional delta_packs[] shortcut on full_inventory manifests.
    if (emit_delta_pack && mode == "full" && !from_release_id.empty() && !changed_rel_for_delta_pack.empty()) {
        const std::string delta_prefix = "tsde-" + from_release_id + "-to-" + release_id + "-" + channel + "-delta";
        tspd::PackBuilder dbuilder(out_root, delta_prefix, base_url, max_pack_bytes, zstd_level, 1000);
        std::vector<ManifestEntry> dentries;
        for (const auto& rel : changed_rel_for_delta_pack) {
            ManifestEntry de;
            Result dar = dbuilder.AddFile(to_root / detail::Utf8ToWide(rel), rel, detail::ClassifyEntryFlags(rel), de);
            if (!dar.ok()) {
                std::cerr << "Delta pack error on '" << rel << "': " << dar.message << "\n";
                return static_cast<int>(dar.code);
            }
            dentries.push_back(std::move(de));
        }
        std::vector<PackRef> dpacks;
        Result dfr = dbuilder.Finish(dpacks);
        if (!dfr.ok()) {
            std::cerr << "Delta pack finish failed: " << dfr.message << "\n";
            return static_cast<int>(dfr.code);
        }
        for (const auto& dp : dpacks) {
            DeltaPackRef dref;
            dref.from_release_id = from_release_id;
            dref.pack_index = dp.pack_index;
            dref.filename = dp.filename;
            dref.url = dp.url;
            dref.size = dp.size;
            dref.sha256 = dp.sha256;
            for (const auto& e : dentries) {
                if (e.pack_index == dp.pack_index) dref.entries.push_back(e);
            }
            m.delta_packs.push_back(std::move(dref));
        }
    }

    // 6. Deletions: explicit --deletions-json OR auto-derived from from_ordered \ all_to_files.
    if (!deletions_json_path.empty()) {
        std::string raw;
        Result rr = manifest::ReadFileAll(detail::Utf8ToWide(deletions_json_path), raw);
        if (!rr.ok()) { std::cerr << rr.message << "\n"; return static_cast<int>(rr.code); }
        json::Value arr;
        std::string perr;
        if (!json::Parse(raw, arr, perr) || !arr.is_array()) {
            std::cerr << "Invalid --deletions-json (expected array): " << perr << "\n";
            return static_cast<int>(StatusCode::InvalidArgs);
        }
        for (const auto& item : arr.as_array()) {
            if (!item.is_object()) continue;
            DeletionEntry de;
            de.path = item.get_string("path");
            de.reason = item.get_string("reason", "removed in " + release_id);
            if (const auto* hv = item.find("expected_sha256")) {
                if (hv->is_string()) de.expected_sha256.push_back(detail::ToLowerAscii(hv->as_string()));
                else if (hv->is_array()) {
                    for (const auto& h : hv->as_array()) {
                        if (h.is_string()) de.expected_sha256.push_back(detail::ToLowerAscii(h.as_string()));
                    }
                }
            }
            if (!de.path.empty() && !de.expected_sha256.empty() && !IsProtectedUserDataPath(de.path)) {
                m.deletions.push_back(std::move(de));
            }
        }
    } else if (!from_ordered.empty() && include_list_path.empty()) {
        for (const auto& kv : from_ordered) {
            if (IsDefaultExcludedMetaFile(kv.first) || IsProtectedUserDataPath(kv.first)) continue;
            if (to_key_set.find(detail::NormalizeRelPathKey(kv.first)) == to_key_set.end()) {
                DeletionEntry de;
                de.path = kv.first;
                de.expected_sha256.push_back(kv.second);
                de.reason = "removed in " + release_id;
                m.deletions.push_back(std::move(de));
            }
        }
    }

    // 7. Bootstrap anchors: explicit --anchors-json OR auto-derived from from_hashes!
    if (!anchors_json_path.empty()) {
        std::string raw;
        Result rr = manifest::ReadFileAll(detail::Utf8ToWide(anchors_json_path), raw);
        if (!rr.ok()) { std::cerr << rr.message << "\n"; return static_cast<int>(rr.code); }
        json::Value arr;
        std::string perr;
        if (!json::Parse(raw, arr, perr) || !arr.is_array()) {
            std::cerr << "Invalid --anchors-json (expected array): " << perr << "\n";
            return static_cast<int>(StatusCode::InvalidArgs);
        }
        for (const auto& bv : arr.as_array()) {
            if (!bv.is_object()) continue;
            BootstrapAnchorSet bs;
            bs.release_id = bv.get_string("release_id");
            bs.channel = bv.get_string("channel");
            if (const auto* av = bv.find("anchors"); av && av->is_array()) {
                for (const auto& a : av->as_array()) {
                    if (!a.is_object()) continue;
                    bs.anchors.push_back({a.get_string("path"), detail::ToLowerAscii(a.get_string("sha256"))});
                }
            }
            if (!bs.release_id.empty() && !bs.anchors.empty()) m.bootstrap_anchors.push_back(std::move(bs));
        }
    } else if (!from_release_id.empty() && !from_hashes.empty()) {
        static const char* kAnchorCandidates[] = {
            "Game.exe", "Language.dll", "SUNFIRST.MIX", "PCACHE.MIX", "EXPAND99.MIX"
        };
        BootstrapAnchorSet bs;
        bs.release_id = from_release_id;
        bs.channel = (channel == "full-offline") ? "full" : "public";
        for (const char* cand : kAnchorCandidates) {
            auto it = from_hashes.find(detail::NormalizeRelPathKey(cand));
            if (it != from_hashes.end()) {
                bs.anchors.push_back({cand, it->second});
            }
        }
        if (bs.anchors.empty() && !from_ordered.empty()) {
            // Fallback for synthetic test fixtures that don't have Game.exe: anchor on up to 3 files from from_ordered.
            for (size_t k = 0; k < std::min<size_t>(3, from_ordered.size()); ++k) {
                bs.anchors.push_back({from_ordered[k].first, from_ordered[k].second});
            }
        }
        if (!bs.anchors.empty()) m.bootstrap_anchors.push_back(std::move(bs));
    }

    // 8. Optional shadow_checks[] JSON.
    if (!shadow_checks_json_path.empty()) {
        std::string raw;
        Result rr = manifest::ReadFileAll(detail::Utf8ToWide(shadow_checks_json_path), raw);
        if (!rr.ok()) { std::cerr << rr.message << "\n"; return static_cast<int>(rr.code); }
        json::Value arr;
        std::string perr;
        if (!json::Parse(raw, arr, perr) || !arr.is_array()) {
            std::cerr << "Invalid --shadow-checks-json: " << perr << "\n";
            return static_cast<int>(StatusCode::InvalidArgs);
        }
        for (const auto& sv : arr.as_array()) {
            if (!sv.is_object()) continue;
            ShadowCheck sc;
            sc.updated_archive = sv.get_string("updated_archive");
            if (const auto* lv = sv.find("loose_paths"); lv && lv->is_array()) {
                for (const auto& l : lv->as_array()) {
                    if (l.is_string()) sc.loose_paths.push_back(l.as_string());
                }
            }
            if (!sc.updated_archive.empty() && !sc.loose_paths.empty()) m.shadow_checks.push_back(std::move(sc));
        }
    }

    // 9. Serialize & write patch.manifest.json (+ .sig if private key given).
    const std::string manifest_json = manifest::SerializePatchManifest(m);
    const std::string manifest_sha = ComputeBytesSha256(manifest_json.data(), manifest_json.size());
    const std::filesystem::path manifest_path = out_root / L"patch.manifest.json";
    Result mw = manifest::WriteFileAtomic(manifest_path, manifest_json);
    if (!mw.ok()) {
        std::cerr << "Failed to write patch.manifest.json: " << mw.message << "\n";
        return static_cast<int>(mw.code);
    }

    if (has_priv_key) {
        std::string msig;
        Result sr = SignBytesDetached("patch-manifest", priv_key.key_id, priv_key.seed_hex,
                                      manifest_json.data(), manifest_json.size(), msig);
        if (!sr.ok()) { std::cerr << sr.message << "\n"; return static_cast<int>(sr.code); }
        Result sw = manifest::WriteFileAtomic(out_root / L"patch.manifest.json.sig", msig);
        if (!sw.ok()) { std::cerr << sw.message << "\n"; return static_cast<int>(sw.code); }
    }

    // 10. Serialize & write update.json (+ .sig if private key given).
    UpdateFeed feed;
    feed.schema = 1;
    feed.release_id = release_id;
    feed.engine_version = engine_version;
    feed.min_updater_version = min_updater_ver;
    feed.channel = channel;
    feed.published_at = m.published_at;
    feed.key_id = key_id;
    feed.summary = summary.empty() ? ("Update " + release_id) : summary;
    feed.patch_notes = patch_notes;
    feed.manifest_url = base_url.empty()
                            ? "patch.manifest.json"
                            : (base_url.back() == '/' ? (base_url + "patch.manifest.json") : (base_url + "/patch.manifest.json"));
    feed.manifest_sig_url = feed.manifest_url + ".sig";
    feed.manifest_sha256 = manifest_sha;
    feed.offline_only = offline_only;
    feed.offline_notice = offline_notice;

    const std::string feed_json = manifest::SerializeUpdateFeed(feed);
    Result fw = manifest::WriteFileAtomic(out_root / L"update.json", feed_json);
    if (!fw.ok()) {
        std::cerr << "Failed to write update.json: " << fw.message << "\n";
        return static_cast<int>(fw.code);
    }
    if (has_priv_key) {
        std::string fsig;
        Result sr = SignBytesDetached("update-feed", priv_key.key_id, priv_key.seed_hex,
                                      feed_json.data(), feed_json.size(), fsig);
        if (!sr.ok()) { std::cerr << sr.message << "\n"; return static_cast<int>(sr.code); }
        Result sw = manifest::WriteFileAtomic(out_root / L"update.json.sig", fsig);
        if (!sw.ok()) { std::cerr << sw.message << "\n"; return static_cast<int>(sw.code); }
    }

    uint64_t total_pack_bytes = 0;
    for (const auto& p : m.packs) total_pack_bytes += p.size;

    if (!stats_json_path.empty()) {
        json::Value st = json::Value::MakeObject();
        st.set("release_id", release_id);
        st.set("from_release_id", from_release_id);
        st.set("channel", channel);
        st.set("manifest_kind", m.manifest_kind);
        st.set("files_packed", static_cast<uint64_t>(m.files.size()));
        st.set("files_added", static_cast<uint64_t>(added_count));
        st.set("files_modified", static_cast<uint64_t>(modified_count));
        st.set("files_deleted", static_cast<uint64_t>(m.deletions.size()));
        st.set("raw_bytes", total_raw_bytes);
        st.set("compressed_bytes", total_compressed_bytes);
        st.set("pack_count", static_cast<uint64_t>(m.packs.size()));
        st.set("pack_total_bytes", total_pack_bytes);
        st.set("manifest_sha256", manifest_sha);
        st.set("signed", has_priv_key);
        manifest::WriteFileAtomic(detail::Utf8ToWide(stats_json_path), json::Dump(st, 2) + "\n");
    }

    std::cout << "Packed " << release_id << " (" << channel << ", " << m.manifest_kind << ")\n"
              << "  Files      : " << m.files.size() << " packed, " << m.deletions.size() << " deletions\n"
              << "  Raw bytes  : " << total_raw_bytes << "\n"
              << "  Compressed : " << total_compressed_bytes << "\n"
              << "  Packs      : " << m.packs.size() << " (" << total_pack_bytes << " bytes total)\n"
              << "  Signed     : " << (has_priv_key ? ("yes (key_id=" + priv_key.key_id + ")") : "no") << "\n";
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    if (argc < 2) {
        PrintUsage();
        return static_cast<int>(StatusCode::InvalidArgs);
    }

    const std::string sub = argv[1];
    std::vector<std::string> rest;
    for (int i = 2; i < argc; ++i) rest.emplace_back(argv[i]);

    if (sub == "--help" || sub == "-h" || sub == "help") {
        PrintUsage();
        return 0;
    }
    if (sub == "--version") {
        std::cout << "tsde-patchpack " << kUpdaterVersion << "\n";
        return 0;
    }
    if (sub == "keygen") return CmdKeygen(rest);
    if (sub == "pack") return CmdPack(rest);
    if (sub == "sign") return CmdSign(rest);
    if (sub == "verify") return CmdVerify(rest);
    if (sub == "verify-feed") return CmdVerifyFeed(rest);

    std::cerr << "Unknown subcommand: " << sub << "\n";
    PrintUsage();
    return static_cast<int>(StatusCode::InvalidArgs);
}
