#include "manifest.h"
#include "crypto.h"
#include "http_client.h"
#include "json_lite.h"
#include "path_safety.h"

#include <windows.h>

#include <algorithm>
#include <unordered_set>

namespace tsde::updater::manifest {

namespace {

bool IsValidChannel(std::string_view ch) {
    return ch == "public" || ch == "public-overlay" || ch == "full-offline" || ch == "full";
}

Result ParseManifestEntry(const json::Value& obj, ManifestEntry& out) {
    if (!obj.is_object()) {
        return Result::Error(StatusCode::PolicyRejected, "Manifest file entry is not a JSON object");
    }
    out = ManifestEntry{};
    out.path = obj.get_string("path");
    std::string path_err;
    if (!IsValidRelativePatchPath(out.path, &path_err)) {
        return Result::Error(StatusCode::SafetyConflict,
                             "Manifest entry has unsafe path '" + out.path + "': " + path_err);
    }
    if (IsProtectedUserDataPath(out.path)) {
        return Result::Error(StatusCode::SafetyConflict,
                             "Manifest entry targets protected user-data path: " + out.path);
    }
    out.sha256 = detail::ToLowerAscii(obj.get_string("sha256"));
    if (!crypto::IsValidSha256Hex(out.sha256)) {
        return Result::Error(StatusCode::PolicyRejected, "Invalid sha256 on manifest entry: " + out.path);
    }
    out.raw_size = obj.get_uint64("raw_size", 0);
    out.pack_index = static_cast<int32_t>(obj.get_int64("pack_index", -1));
    out.offset = obj.get_uint64("offset", 0);
    out.compressed_size = obj.get_uint64("compressed_size", 0);
    out.flags = static_cast<uint32_t>(obj.get_uint64("flags", 0));

    if (const auto* old_v = obj.find("expected_old_sha256")) {
        if (old_v->is_string() && !old_v->as_string().empty()) {
            std::string h = detail::ToLowerAscii(old_v->as_string());
            if (!crypto::IsValidSha256Hex(h)) {
                return Result::Error(StatusCode::PolicyRejected, "Invalid expected_old_sha256 on: " + out.path);
            }
            out.expected_old_sha256.push_back(std::move(h));
        } else if (old_v->is_array()) {
            for (const auto& item : old_v->as_array()) {
                if (!item.is_string()) continue;
                std::string h = detail::ToLowerAscii(item.as_string());
                if (!crypto::IsValidSha256Hex(h)) {
                    return Result::Error(StatusCode::PolicyRejected, "Invalid expected_old_sha256 array item on: " + out.path);
                }
                out.expected_old_sha256.push_back(std::move(h));
            }
        }
    }

    if (const auto* chunks_v = obj.find("chunks"); chunks_v && chunks_v->is_array()) {
        for (const auto& cv : chunks_v->as_array()) {
            if (!cv.is_object()) {
                return Result::Error(StatusCode::PolicyRejected, "Malformed chunk object on: " + out.path);
            }
            ManifestChunk ch;
            ch.pack_index = static_cast<int32_t>(cv.get_int64("pack_index", -1));
            ch.offset = cv.get_uint64("offset", 0);
            ch.size = cv.get_uint64("size", 0);
            if (ch.pack_index < 0 || ch.size == 0) {
                return Result::Error(StatusCode::PolicyRejected, "Invalid chunk bounds on: " + out.path);
            }
            out.chunks.push_back(ch);
        }
    }

    if (out.raw_size > 0 && out.chunks.empty()) {
        if (out.pack_index < 0 || out.compressed_size == 0) {
            return Result::Error(StatusCode::PolicyRejected, "Non-empty file entry missing pack reference: " + out.path);
        }
    }
    return Result::Ok();
}

json::Value SerializeManifestEntry(const ManifestEntry& e) {
    json::Value obj = json::Value::MakeObject();
    obj.set("path", e.path);
    obj.set("sha256", detail::ToLowerAscii(e.sha256));
    obj.set("raw_size", e.raw_size);
    obj.set("pack_index", static_cast<int64_t>(e.pack_index));
    obj.set("offset", e.offset);
    obj.set("compressed_size", e.compressed_size);
    obj.set("flags", static_cast<uint64_t>(e.flags));
    if (!e.expected_old_sha256.empty()) {
        json::Value arr = json::Value::MakeArray();
        for (const auto& h : e.expected_old_sha256) arr.push_back(detail::ToLowerAscii(h));
        obj.set("expected_old_sha256", std::move(arr));
    }
    if (!e.chunks.empty()) {
        json::Value arr = json::Value::MakeArray();
        for (const auto& ch : e.chunks) {
            json::Value c = json::Value::MakeObject();
            c.set("pack_index", static_cast<int64_t>(ch.pack_index));
            c.set("offset", ch.offset);
            c.set("size", ch.size);
            arr.push_back(std::move(c));
        }
        obj.set("chunks", std::move(arr));
    }
    return obj;
}

const char* ActionKindToStr(PlanAction::Kind k) {
    switch (k) {
        case PlanAction::Kind::SkipUnchanged: return "skip";
        case PlanAction::Kind::DownloadAndReplace: return "replace";
        case PlanAction::Kind::DownloadAndAdd: return "add";
        case PlanAction::Kind::DeleteObsolete: return "delete";
        case PlanAction::Kind::PreserveModifiedObsolete: return "preserve_obsolete";
    }
    return "skip";
}

bool StrToActionKind(std::string_view s, PlanAction::Kind& out) {
    if (s == "skip") { out = PlanAction::Kind::SkipUnchanged; return true; }
    if (s == "replace") { out = PlanAction::Kind::DownloadAndReplace; return true; }
    if (s == "add") { out = PlanAction::Kind::DownloadAndAdd; return true; }
    if (s == "delete") { out = PlanAction::Kind::DeleteObsolete; return true; }
    if (s == "preserve_obsolete") { out = PlanAction::Kind::PreserveModifiedObsolete; return true; }
    return false;
}

} // namespace

Result WriteFileAtomic(const std::filesystem::path& dst_path, std::string_view content) {
    std::error_code ec;
    if (dst_path.has_parent_path()) {
        std::filesystem::create_directories(dst_path.parent_path(), ec);
        if (ec) {
            return Result::Error(StatusCode::IoError, "Failed to create parent directory for: " + dst_path.string());
        }
    }
    std::filesystem::path tmp = dst_path;
    tmp += L".tmp";

    HANDLE h = CreateFileW(
        tmp.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return Result::Error(StatusCode::IoError, "Failed to create temp file: " + tmp.string());
    }
    const char* p = content.data();
    size_t rem = content.size();
    while (rem > 0) {
        DWORD chunk = static_cast<DWORD>(std::min<size_t>(rem, 64 * 1024 * 1024));
        DWORD written = 0;
        if (!WriteFile(h, p, chunk, &written, nullptr) || written == 0) {
            CloseHandle(h);
            DeleteFileW(tmp.c_str());
            return Result::Error(StatusCode::IoError, "WriteFile failed on: " + tmp.string());
        }
        p += written;
        rem -= written;
    }
    FlushFileBuffers(h);
    CloseHandle(h);

    for (int attempt = 0; attempt < 8; ++attempt) {
        if (MoveFileExW(tmp.c_str(), dst_path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            return Result::Ok();
        }
        DWORD err = GetLastError();
        if (err != ERROR_SHARING_VIOLATION && err != ERROR_ACCESS_DENIED) {
            DeleteFileW(tmp.c_str());
            return Result::Error(StatusCode::IoError,
                                 "Atomic rename failed for " + dst_path.string() + " (err=" + std::to_string(err) + ")");
        }
        Sleep(50U * (attempt + 1));
    }
    DeleteFileW(tmp.c_str());
    return Result::Error(StatusCode::IoError, "Atomic rename timed out due to sharing violation: " + dst_path.string());
}

Result ReadFileAll(const std::filesystem::path& src_path, std::string& out_content) {
    HANDLE h = CreateFileW(
        src_path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_SEQUENTIAL_SCAN,
        nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return Result::Error(StatusCode::IoError, "Failed to open file: " + src_path.string());
    }
    LARGE_INTEGER fsz{};
    if (!GetFileSizeEx(h, &fsz) || fsz.QuadPart < 0 || fsz.QuadPart > 128LL * 1024 * 1024) {
        CloseHandle(h);
        return Result::Error(StatusCode::IoError, "Invalid or oversized file: " + src_path.string());
    }
    out_content.resize(static_cast<size_t>(fsz.QuadPart));
    size_t pos = 0;
    while (pos < out_content.size()) {
        DWORD chunk = static_cast<DWORD>(std::min<size_t>(out_content.size() - pos, 32 * 1024 * 1024));
        DWORD got = 0;
        if (!ReadFile(h, out_content.data() + pos, chunk, &got, nullptr) || got == 0) {
            CloseHandle(h);
            return Result::Error(StatusCode::IoError, "ReadFile failed: " + src_path.string());
        }
        pos += got;
    }
    CloseHandle(h);
    return Result::Ok();
}

Result ParseUpdateFeed(std::string_view json_text, UpdateFeed& out_feed) {
    json::Value root;
    std::string err;
    if (!json::Parse(json_text, root, err) || !root.is_object()) {
        return Result::Error(StatusCode::PolicyRejected, "Invalid update.json: " + err);
    }

    out_feed = UpdateFeed{};
    out_feed.schema = static_cast<int>(root.get_int64("schema", 0));
    if (out_feed.schema != 1) {
        return Result::Error(StatusCode::PolicyRejected, "Unsupported update.json schema version");
    }
    out_feed.release_id = root.get_string("release_id");
    out_feed.engine_version = root.get_string("engine_version");
    out_feed.min_updater_version = root.get_string("min_updater_version", "1.0.0");
    out_feed.channel = root.get_string("channel");
    out_feed.published_at = root.get_string("published_at");
    out_feed.key_id = root.get_string("key_id");
    out_feed.summary = root.get_string("summary");
    out_feed.patch_notes = root.get_string("patch_notes");
    out_feed.manifest_url = root.get_string("manifest_url");
    out_feed.manifest_sig_url = root.get_string("manifest_sig_url");
    out_feed.manifest_sha256 = detail::ToLowerAscii(root.get_string("manifest_sha256"));
    out_feed.offline_only = root.get_bool("offline_only", false);
    out_feed.offline_notice = root.get_string("offline_notice");

    if (out_feed.release_id.empty()) {
        return Result::Error(StatusCode::PolicyRejected, "update.json missing release_id");
    }
    if (!IsValidChannel(out_feed.channel)) {
        return Result::Error(StatusCode::PolicyRejected, "update.json has invalid channel: " + out_feed.channel);
    }
    if (out_feed.key_id.empty()) {
        return Result::Error(StatusCode::CryptoFailed, "update.json missing key_id");
    }
    if (!out_feed.offline_only) {
        if (out_feed.manifest_url.empty()) {
            return Result::Error(StatusCode::PolicyRejected, "update.json missing manifest_url");
        }
        if (!crypto::IsValidSha256Hex(out_feed.manifest_sha256)) {
            return Result::Error(StatusCode::CryptoFailed, "update.json missing or invalid manifest_sha256");
        }
    }
    if (CompareReleaseId(kUpdaterVersion, out_feed.min_updater_version) < 0) {
        return Result::Error(
            StatusCode::PolicyRejected,
            "Updater version " + std::string(kUpdaterVersion) + " is older than required min_updater_version " +
                out_feed.min_updater_version);
    }
    return Result::Ok();
}

std::string SerializeUpdateFeed(const UpdateFeed& feed) {
    json::Value obj = json::Value::MakeObject();
    obj.set("schema", 1);
    obj.set("release_id", feed.release_id);
    obj.set("engine_version", feed.engine_version);
    obj.set("min_updater_version", feed.min_updater_version.empty() ? std::string(kUpdaterVersion) : feed.min_updater_version);
    obj.set("channel", feed.channel);
    obj.set("published_at", feed.published_at);
    obj.set("key_id", feed.key_id);
    obj.set("summary", feed.summary);
    obj.set("patch_notes", feed.patch_notes);
    obj.set("manifest_url", feed.manifest_url);
    obj.set("manifest_sig_url", feed.manifest_sig_url.empty() ? (feed.manifest_url + ".sig") : feed.manifest_sig_url);
    obj.set("manifest_sha256", detail::ToLowerAscii(feed.manifest_sha256));
    obj.set("offline_only", feed.offline_only);
    obj.set("offline_notice", feed.offline_notice);
    return json::Dump(obj, 2) + "\n";
}

Result ParsePatchManifest(std::string_view json_text, PatchManifest& out_manifest) {
    json::Value root;
    std::string err;
    if (!json::Parse(json_text, root, err) || !root.is_object()) {
        return Result::Error(StatusCode::PolicyRejected, "Invalid patch.manifest.json: " + err);
    }

    out_manifest = PatchManifest{};
    out_manifest.schema = static_cast<int>(root.get_int64("schema", 0));
    if (out_manifest.schema != 1) {
        return Result::Error(StatusCode::PolicyRejected, "Unsupported patch.manifest.json schema version");
    }
    out_manifest.release_id = root.get_string("release_id");
    out_manifest.engine_version = root.get_string("engine_version");
    out_manifest.min_updater_version = root.get_string("min_updater_version", "1.0.0");
    out_manifest.channel = root.get_string("channel");
    out_manifest.manifest_kind = root.get_string("manifest_kind", "full_inventory");
    out_manifest.from_release_id = root.get_string("from_release_id");
    out_manifest.published_at = root.get_string("published_at");
    out_manifest.key_id = root.get_string("key_id");
    out_manifest.updater_version = root.get_string("updater_version", kUpdaterVersion);

    if (out_manifest.release_id.empty()) {
        return Result::Error(StatusCode::PolicyRejected, "patch.manifest.json missing release_id");
    }
    if (!IsValidChannel(out_manifest.channel)) {
        return Result::Error(StatusCode::PolicyRejected, "patch.manifest.json has invalid channel: " + out_manifest.channel);
    }
    if (out_manifest.manifest_kind != "full_inventory" && out_manifest.manifest_kind != "delta_only") {
        return Result::Error(StatusCode::PolicyRejected, "Invalid manifest_kind: " + out_manifest.manifest_kind);
    }
    if (out_manifest.manifest_kind == "delta_only" && out_manifest.from_release_id.empty()) {
        return Result::Error(StatusCode::PolicyRejected, "delta_only manifest must declare from_release_id");
    }
    if (out_manifest.key_id.empty()) {
        return Result::Error(StatusCode::CryptoFailed, "patch.manifest.json missing key_id");
    }
    if (CompareReleaseId(kUpdaterVersion, out_manifest.min_updater_version) < 0) {
        return Result::Error(
            StatusCode::PolicyRejected,
            "Updater version " + std::string(kUpdaterVersion) + " is older than required min_updater_version " +
                out_manifest.min_updater_version);
    }

    // Parse packs[]
    if (const auto* packs_v = root.find("packs"); packs_v && packs_v->is_array()) {
        for (const auto& pv : packs_v->as_array()) {
            if (!pv.is_object()) return Result::Error(StatusCode::PolicyRejected, "Malformed pack entry");
            PackRef pr;
            pr.pack_index = static_cast<int32_t>(pv.get_int64("pack_index", -1));
            pr.filename = pv.get_string("filename");
            pr.url = pv.get_string("url");
            pr.size = pv.get_uint64("size", 0);
            pr.sha256 = detail::ToLowerAscii(pv.get_string("sha256"));
            if (pr.pack_index < 0 || pr.filename.empty() || pr.url.empty() || !crypto::IsValidSha256Hex(pr.sha256)) {
                return Result::Error(StatusCode::PolicyRejected, "Invalid pack metadata in manifest");
            }
            out_manifest.packs.push_back(std::move(pr));
        }
    }

    // Parse delta_packs[]
    if (const auto* dp_v = root.find("delta_packs"); dp_v && dp_v->is_array()) {
        for (const auto& dv : dp_v->as_array()) {
            if (!dv.is_object()) return Result::Error(StatusCode::PolicyRejected, "Malformed delta_pack entry");
            DeltaPackRef dp;
            dp.from_release_id = dv.get_string("from_release_id");
            dp.pack_index = static_cast<int32_t>(dv.get_int64("pack_index", -1));
            dp.filename = dv.get_string("filename");
            dp.url = dv.get_string("url");
            dp.size = dv.get_uint64("size", 0);
            dp.sha256 = detail::ToLowerAscii(dv.get_string("sha256"));
            if (dp.from_release_id.empty() || dp.pack_index < 0 || dp.url.empty() || !crypto::IsValidSha256Hex(dp.sha256)) {
                return Result::Error(StatusCode::PolicyRejected, "Invalid delta_pack metadata in manifest");
            }
            if (const auto* ev = dv.find("entries"); ev && ev->is_array()) {
                for (const auto& e : ev->as_array()) {
                    ManifestEntry me;
                    Result r = ParseManifestEntry(e, me);
                    if (!r.ok()) return r;
                    dp.entries.push_back(std::move(me));
                }
            }
            out_manifest.delta_packs.push_back(std::move(dp));
        }
    }

    // Parse files[]
    const auto* files_v = root.find("files");
    if (!files_v || !files_v->is_array()) {
        return Result::Error(StatusCode::PolicyRejected, "patch.manifest.json missing files[] array");
    }
    std::unordered_set<std::string> seen_paths;
    out_manifest.files.reserve(files_v->as_array().size());
    for (const auto& fv : files_v->as_array()) {
        ManifestEntry me;
        Result r = ParseManifestEntry(fv, me);
        if (!r.ok()) return r;
        std::string key = detail::NormalizeRelPathKey(me.path);
        if (!seen_paths.insert(key).second) {
            return Result::Error(StatusCode::SafetyConflict, "Duplicate file path in manifest: " + me.path);
        }
        out_manifest.files.push_back(std::move(me));
    }

    // Parse deletions[]
    if (const auto* del_v = root.find("deletions"); del_v && del_v->is_array()) {
        for (const auto& dv : del_v->as_array()) {
            if (!dv.is_object()) return Result::Error(StatusCode::PolicyRejected, "Malformed deletion entry");
            DeletionEntry de;
            de.path = dv.get_string("path");
            std::string perr;
            if (!IsValidRelativePatchPath(de.path, &perr)) {
                return Result::Error(StatusCode::SafetyConflict,
                                     "Deletion entry has unsafe path '" + de.path + "': " + perr);
            }
            if (IsProtectedUserDataPath(de.path)) {
                return Result::Error(StatusCode::SafetyConflict,
                                     "Deletion entry targets protected user-data path: " + de.path);
            }
            de.reason = dv.get_string("reason");
            if (const auto* hv = dv.find("expected_sha256")) {
                if (hv->is_string() && !hv->as_string().empty()) {
                    std::string h = detail::ToLowerAscii(hv->as_string());
                    if (!crypto::IsValidSha256Hex(h)) {
                        return Result::Error(StatusCode::PolicyRejected, "Invalid deletion expected_sha256 on: " + de.path);
                    }
                    de.expected_sha256.push_back(std::move(h));
                } else if (hv->is_array()) {
                    for (const auto& item : hv->as_array()) {
                        if (!item.is_string()) continue;
                        std::string h = detail::ToLowerAscii(item.as_string());
                        if (!crypto::IsValidSha256Hex(h)) {
                            return Result::Error(StatusCode::PolicyRejected, "Invalid deletion expected_sha256 on: " + de.path);
                        }
                        de.expected_sha256.push_back(std::move(h));
                    }
                }
            }
            if (de.expected_sha256.empty()) {
                return Result::Error(StatusCode::SafetyConflict,
                                     "Deletion entry missing expected_sha256 (blind deletion refused): " + de.path);
            }
            out_manifest.deletions.push_back(std::move(de));
        }
    }

    // Parse bootstrap_anchors[]
    if (const auto* ba_v = root.find("bootstrap_anchors"); ba_v && ba_v->is_array()) {
        for (const auto& bv : ba_v->as_array()) {
            if (!bv.is_object()) continue;
            BootstrapAnchorSet bs;
            bs.release_id = bv.get_string("release_id");
            bs.channel = bv.get_string("channel");
            if (const auto* av = bv.find("anchors"); av && av->is_array()) {
                for (const auto& a : av->as_array()) {
                    if (!a.is_object()) continue;
                    BootstrapAnchor anc;
                    anc.path = a.get_string("path");
                    anc.sha256 = detail::ToLowerAscii(a.get_string("sha256"));
                    if (IsValidRelativePatchPath(anc.path) && crypto::IsValidSha256Hex(anc.sha256)) {
                        bs.anchors.push_back(std::move(anc));
                    }
                }
            }
            if (!bs.release_id.empty() && !bs.anchors.empty()) {
                out_manifest.bootstrap_anchors.push_back(std::move(bs));
            }
        }
    }

    // Parse shadow_checks[]
    if (const auto* sc_v = root.find("shadow_checks"); sc_v && sc_v->is_array()) {
        for (const auto& sv : sc_v->as_array()) {
            if (!sv.is_object()) continue;
            ShadowCheck sc;
            sc.updated_archive = sv.get_string("updated_archive");
            if (const auto* lv = sv.find("loose_paths"); lv && lv->is_array()) {
                for (const auto& l : lv->as_array()) {
                    if (l.is_string() && IsValidRelativePatchPath(l.as_string())) {
                        sc.loose_paths.push_back(l.as_string());
                    }
                }
            }
            if (!sc.updated_archive.empty() && !sc.loose_paths.empty()) {
                out_manifest.shadow_checks.push_back(std::move(sc));
            }
        }
    }

    return Result::Ok();
}

std::string SerializePatchManifest(const PatchManifest& m) {
    json::Value obj = json::Value::MakeObject();
    obj.set("schema", 1);
    obj.set("release_id", m.release_id);
    obj.set("engine_version", m.engine_version);
    obj.set("min_updater_version", m.min_updater_version.empty() ? std::string(kUpdaterVersion) : m.min_updater_version);
    obj.set("channel", m.channel);
    obj.set("manifest_kind", m.manifest_kind.empty() ? std::string("full_inventory") : m.manifest_kind);
    obj.set("from_release_id", m.from_release_id);
    obj.set("published_at", m.published_at);
    obj.set("key_id", m.key_id);
    obj.set("updater_version", m.updater_version.empty() ? std::string(kUpdaterVersion) : m.updater_version);

    json::Value packs_arr = json::Value::MakeArray();
    for (const auto& p : m.packs) {
        json::Value po = json::Value::MakeObject();
        po.set("pack_index", static_cast<int64_t>(p.pack_index));
        po.set("filename", p.filename);
        po.set("url", p.url);
        po.set("size", p.size);
        po.set("sha256", detail::ToLowerAscii(p.sha256));
        packs_arr.push_back(std::move(po));
    }
    obj.set("packs", std::move(packs_arr));

    if (!m.delta_packs.empty()) {
        json::Value dp_arr = json::Value::MakeArray();
        for (const auto& dp : m.delta_packs) {
            json::Value dpo = json::Value::MakeObject();
            dpo.set("from_release_id", dp.from_release_id);
            dpo.set("pack_index", static_cast<int64_t>(dp.pack_index));
            dpo.set("filename", dp.filename);
            dpo.set("url", dp.url);
            dpo.set("size", dp.size);
            dpo.set("sha256", detail::ToLowerAscii(dp.sha256));
            json::Value earr = json::Value::MakeArray();
            for (const auto& e : dp.entries) earr.push_back(SerializeManifestEntry(e));
            dpo.set("entries", std::move(earr));
            dp_arr.push_back(std::move(dpo));
        }
        obj.set("delta_packs", std::move(dp_arr));
    }

    json::Value files_arr = json::Value::MakeArray();
    for (const auto& f : m.files) {
        files_arr.push_back(SerializeManifestEntry(f));
    }
    obj.set("files", std::move(files_arr));

    json::Value del_arr = json::Value::MakeArray();
    for (const auto& d : m.deletions) {
        json::Value dobj = json::Value::MakeObject();
        dobj.set("path", d.path);
        json::Value harr = json::Value::MakeArray();
        for (const auto& h : d.expected_sha256) harr.push_back(detail::ToLowerAscii(h));
        dobj.set("expected_sha256", std::move(harr));
        dobj.set("reason", d.reason);
        del_arr.push_back(std::move(dobj));
    }
    obj.set("deletions", std::move(del_arr));

    if (!m.bootstrap_anchors.empty()) {
        json::Value ba_arr = json::Value::MakeArray();
        for (const auto& bs : m.bootstrap_anchors) {
            json::Value bobj = json::Value::MakeObject();
            bobj.set("release_id", bs.release_id);
            bobj.set("channel", bs.channel);
            json::Value aarr = json::Value::MakeArray();
            for (const auto& a : bs.anchors) {
                json::Value aobj = json::Value::MakeObject();
                aobj.set("path", a.path);
                aobj.set("sha256", detail::ToLowerAscii(a.sha256));
                aarr.push_back(std::move(aobj));
            }
            bobj.set("anchors", std::move(aarr));
            ba_arr.push_back(std::move(bobj));
        }
        obj.set("bootstrap_anchors", std::move(ba_arr));
    }

    if (!m.shadow_checks.empty()) {
        json::Value sc_arr = json::Value::MakeArray();
        for (const auto& sc : m.shadow_checks) {
            json::Value sobj = json::Value::MakeObject();
            sobj.set("updated_archive", sc.updated_archive);
            json::Value larr = json::Value::MakeArray();
            for (const auto& lp : sc.loose_paths) larr.push_back(lp);
            sobj.set("loose_paths", std::move(larr));
            sc_arr.push_back(std::move(sobj));
        }
        obj.set("shadow_checks", std::move(sc_arr));
    }

    return json::Dump(obj, 2) + "\n";
}

Result LoadInstallStateFile(const std::filesystem::path& state_path, InstallState& out_state) {
    std::string raw;
    Result rr = ReadFileAll(state_path, raw);
    if (!rr.ok()) return rr;

    json::Value root;
    std::string err;
    if (!json::Parse(raw, root, err) || !root.is_object()) {
        return Result::Error(StatusCode::IoError, "Corrupt .opents-update/state.json: " + err);
    }

    out_state.has_state_file = true;
    out_state.release_id = root.get_string("release_id");
    out_state.engine_version = root.get_string("engine_version");
    out_state.install_channel = root.get_string("install_channel");
    out_state.install_type = root.get_string("install_type", "portable");

    out_state.applied_patches.clear();
    if (const auto* ap = root.find("applied_patches"); ap && ap->is_array()) {
        for (const auto& item : ap->as_array()) {
            if (!item.is_object()) continue;
            AppliedPatchRecord rec;
            rec.from_release_id = item.get_string("from_release_id");
            rec.to_release_id = item.get_string("to_release_id");
            rec.channel = item.get_string("channel");
            rec.applied_at = item.get_string("applied_at");
            out_state.applied_patches.push_back(std::move(rec));
        }
    }

    out_state.added_files.clear();
    if (const auto* af = root.find("added_files"); af && af->is_array()) {
        for (const auto& item : af->as_array()) {
            if (item.is_string()) out_state.added_files.push_back(item.as_string());
        }
    }

    out_state.managed_hashes.clear();
    if (const auto* mh = root.find("managed_hashes"); mh && mh->is_object()) {
        for (const auto& kv : mh->as_object()) {
            if (kv.second.is_string()) {
                out_state.managed_hashes[detail::NormalizeRelPathKey(kv.first)] = detail::ToLowerAscii(kv.second.as_string());
            }
        }
    }

    return Result::Ok();
}

Result SaveInstallStateFile(const std::filesystem::path& state_path, const InstallState& state) {
    json::Value root = json::Value::MakeObject();
    root.set("schema", 1);
    root.set("release_id", state.release_id);
    root.set("engine_version", state.engine_version);
    root.set("install_channel", state.install_channel);
    root.set("install_type", state.install_type);
    root.set("updated_at", detail::CurrentUtcIso8601());

    json::Value ap = json::Value::MakeArray();
    for (const auto& rec : state.applied_patches) {
        json::Value r = json::Value::MakeObject();
        r.set("from_release_id", rec.from_release_id);
        r.set("to_release_id", rec.to_release_id);
        r.set("channel", rec.channel);
        r.set("applied_at", rec.applied_at);
        ap.push_back(std::move(r));
    }
    root.set("applied_patches", std::move(ap));

    json::Value af = json::Value::MakeArray();
    for (const auto& f : state.added_files) af.push_back(f);
    root.set("added_files", std::move(af));

    // Sort managed_hashes keys for deterministic state.json output.
    std::vector<std::pair<std::string, std::string>> sorted_hashes(
        state.managed_hashes.begin(), state.managed_hashes.end());
    std::sort(sorted_hashes.begin(), sorted_hashes.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    json::Value mh = json::Value::MakeObject();
    for (const auto& kv : sorted_hashes) {
        mh.set(kv.first, kv.second);
    }
    root.set("managed_hashes", std::move(mh));

    return WriteFileAtomic(state_path, json::Dump(root, 2) + "\n");
}

Result LoadCommitJournal(const std::filesystem::path& journal_path, CommitJournal& out_journal) {
    std::string raw;
    Result rr = ReadFileAll(journal_path, raw);
    if (!rr.ok()) return rr;

    json::Value root;
    std::string err;
    if (!json::Parse(raw, root, err) || !root.is_object()) {
        return Result::Error(StatusCode::IoError, "Corrupt .opents-update/journal.json: " + err);
    }

    out_journal = CommitJournal{};
    out_journal.schema = static_cast<int>(root.get_int64("schema", 1));
    out_journal.phase = root.get_string("phase");
    out_journal.from_release_id = root.get_string("from_release_id");
    out_journal.to_release_id = root.get_string("to_release_id");
    out_journal.channel = root.get_string("channel");
    out_journal.started_at = root.get_string("started_at");
    out_journal.state_backup_rel = root.get_string("state_backup_rel");
    out_journal.install_files_backup_rel = root.get_string("install_files_backup_rel");
    out_journal.has_inno_update = root.get_bool("has_inno_update", false);
    out_journal.inno_reg_hive = root.get_string("inno_reg_hive");
    out_journal.inno_reg_subkey = root.get_string("inno_reg_subkey");
    out_journal.inno_old_display_version = root.get_string("inno_old_display_version");
    out_journal.inno_new_display_version = root.get_string("inno_new_display_version");
    out_journal.inno_updated = root.get_bool("inno_updated", false);

    if (const auto* ops_v = root.find("ops"); ops_v && ops_v->is_array()) {
        for (const auto& ov : ops_v->as_array()) {
            if (!ov.is_object()) continue;
            JournalOp op;
            op.op = ov.get_string("op");
            op.target_rel = ov.get_string("target_rel");
            op.staged_rel = ov.get_string("staged_rel");
            op.backup_rel = ov.get_string("backup_rel");
            op.existed_before = ov.get_bool("existed_before", false);
            op.applied = ov.get_bool("applied", false);
            out_journal.ops.push_back(std::move(op));
        }
    }
    return Result::Ok();
}

Result SaveCommitJournal(const std::filesystem::path& journal_path, const CommitJournal& j) {
    json::Value root = json::Value::MakeObject();
    root.set("schema", 1);
    root.set("phase", j.phase);
    root.set("from_release_id", j.from_release_id);
    root.set("to_release_id", j.to_release_id);
    root.set("channel", j.channel);
    root.set("started_at", j.started_at);
    root.set("state_backup_rel", j.state_backup_rel);
    root.set("install_files_backup_rel", j.install_files_backup_rel);
    root.set("has_inno_update", j.has_inno_update);
    root.set("inno_reg_hive", j.inno_reg_hive);
    root.set("inno_reg_subkey", j.inno_reg_subkey);
    root.set("inno_old_display_version", j.inno_old_display_version);
    root.set("inno_new_display_version", j.inno_new_display_version);
    root.set("inno_updated", j.inno_updated);

    json::Value ops = json::Value::MakeArray();
    for (const auto& op : j.ops) {
        json::Value o = json::Value::MakeObject();
        o.set("op", op.op);
        o.set("target_rel", op.target_rel);
        o.set("staged_rel", op.staged_rel);
        o.set("backup_rel", op.backup_rel);
        o.set("existed_before", op.existed_before);
        o.set("applied", op.applied);
        ops.push_back(std::move(o));
    }
    root.set("ops", std::move(ops));
    return WriteFileAtomic(journal_path, json::Dump(root, 2) + "\n");
}

Result LoadStagedMeta(const std::filesystem::path& meta_path, StagedMeta& out_meta) {
    std::string raw;
    Result rr = ReadFileAll(meta_path, raw);
    if (!rr.ok()) return rr;

    json::Value root;
    std::string err;
    if (!json::Parse(raw, root, err) || !root.is_object()) {
        return Result::Error(StatusCode::IoError, "Invalid staged_meta.json: " + err);
    }

    out_meta = StagedMeta{};
    out_meta.schema = static_cast<int>(root.get_int64("schema", 1));
    out_meta.release_id = root.get_string("release_id");
    out_meta.from_release_id = root.get_string("from_release_id");
    out_meta.channel = root.get_string("channel");
    out_meta.is_repair = root.get_bool("is_repair", false);
    out_meta.force_overwrite_modified = root.get_bool("force_overwrite_modified", false);
    out_meta.staged_at = root.get_string("staged_at");

    if (const auto* av = root.find("actions"); av && av->is_array()) {
        for (const auto& item : av->as_array()) {
            if (!item.is_object()) continue;
            PlanAction act;
            if (!StrToActionKind(item.get_string("kind"), act.kind)) continue;
            act.path = item.get_string("path");
            act.raw_size = item.get_uint64("raw_size", 0);
            act.flags = static_cast<uint32_t>(item.get_uint64("flags", 0));
            act.target_sha256 = detail::ToLowerAscii(item.get_string("target_sha256"));
            out_meta.actions.push_back(std::move(act));
        }
    }
    return Result::Ok();
}

Result SaveStagedMeta(const std::filesystem::path& meta_path, const StagedMeta& m) {
    json::Value root = json::Value::MakeObject();
    root.set("schema", 1);
    root.set("release_id", m.release_id);
    root.set("from_release_id", m.from_release_id);
    root.set("channel", m.channel);
    root.set("is_repair", m.is_repair);
    root.set("force_overwrite_modified", m.force_overwrite_modified);
    root.set("staged_at", m.staged_at);

    json::Value acts = json::Value::MakeArray();
    for (const auto& a : m.actions) {
        if (a.kind == PlanAction::Kind::SkipUnchanged || a.kind == PlanAction::Kind::PreserveModifiedObsolete) {
            continue;
        }
        json::Value o = json::Value::MakeObject();
        o.set("kind", ActionKindToStr(a.kind));
        o.set("path", a.path);
        o.set("raw_size", a.raw_size);
        o.set("flags", static_cast<uint64_t>(a.flags));
        o.set("target_sha256", a.target_sha256);
        acts.push_back(std::move(o));
    }
    root.set("actions", std::move(acts));
    return WriteFileAtomic(meta_path, json::Dump(root, 2) + "\n");
}

Result ParseSha256SumsFile(
    const std::filesystem::path& sums_path,
    std::unordered_map<std::string, std::string>& out_lower_map,
    std::vector<std::pair<std::string, std::string>>* out_ordered_raw) {
    std::string raw;
    Result rr = ReadFileAll(sums_path, raw);
    if (!rr.ok()) return rr;

    size_t pos = 0;
    // Strip UTF-8 BOM if present in SHA256SUMS.txt
    if (raw.size() >= 3 &&
        static_cast<unsigned char>(raw[0]) == 0xEF &&
        static_cast<unsigned char>(raw[1]) == 0xBB &&
        static_cast<unsigned char>(raw[2]) == 0xBF) {
        pos = 3;
    }

    while (pos < raw.size()) {
        size_t eol = raw.find('\n', pos);
        std::string_view line = (eol == std::string::npos) ? std::string_view(raw).substr(pos)
                                                           : std::string_view(raw).substr(pos, eol - pos);
        pos = (eol == std::string::npos) ? raw.size() : eol + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
            line.remove_suffix(1);
        }
        if (line.size() < 66) continue;
        std::string_view hash_part = line.substr(0, 64);
        if (!crypto::IsValidSha256Hex(hash_part)) continue;
        size_t pstart = 64;
        while (pstart < line.size() && (line[pstart] == ' ' || line[pstart] == '\t' || line[pstart] == '*')) {
            ++pstart;
        }
        if (pstart >= line.size()) continue;
        std::string rel(line.substr(pstart));
        std::replace(rel.begin(), rel.end(), '\\', '/');
        if (!IsValidRelativePatchPath(rel)) continue;
        std::string low_hash = detail::ToLowerAscii(hash_part);
        out_lower_map[detail::NormalizeRelPathKey(rel)] = low_hash;
        if (out_ordered_raw) {
            out_ordered_raw->emplace_back(std::move(rel), std::move(low_hash));
        }
    }
    return Result::Ok();
}

} // namespace tsde::updater::manifest

namespace tsde::updater {

Result FetchAndVerifyFeed(
    const std::string& feed_url_or_path,
    const VerifyOptions& opts,
    UpdateFeed& out_feed,
    const CancelToken* cancel) {
    std::string feed_raw;
    Result fr = net::FetchBytes(feed_url_or_path, opts, feed_raw, cancel, 4ULL * 1024 * 1024);
    if (!fr.ok()) return fr;

    std::string sig_url = feed_url_or_path + ".sig";
    std::string sig_raw;
    Result sr = net::FetchBytes(sig_url, opts, sig_raw, cancel, 64ULL * 1024);
    if (!sr.ok()) {
        return Result::Error(StatusCode::CryptoFailed,
                             "Missing or unreadable feed signature (" + sig_url + "): " + sr.message);
    }

    // Parse key_id from feed ONLY to enforce key_id equality with signature;
    // signature verification runs over exact raw bytes BEFORE trusting any field.
    UpdateFeed parsed{};
    Result pr = manifest::ParseUpdateFeed(feed_raw, parsed);
    if (!pr.ok()) {
        // Still check if signature itself is invalid so tampered feed reports CryptoFailed cleanly.
        Result vr_probe = VerifyBytesDetached("update-feed", "", feed_raw.data(), feed_raw.size(), sig_raw, opts);
        if (!vr_probe.ok()) return vr_probe;
        return pr;
    }

    Result vr = VerifyBytesDetached("update-feed", parsed.key_id, feed_raw.data(), feed_raw.size(), sig_raw, opts);
    if (!vr.ok()) return vr;

    const std::string base = net::DirOfUrlOrPath(feed_url_or_path);
    if (!parsed.manifest_url.empty()) {
        parsed.resolved_manifest_url = net::ResolveRelativeRef(base, parsed.manifest_url);
        const std::string sig_ref = parsed.manifest_sig_url.empty()
                                        ? (parsed.manifest_url + ".sig")
                                        : parsed.manifest_sig_url;
        parsed.resolved_manifest_sig_url = net::ResolveRelativeRef(base, sig_ref);
    }
    parsed.raw_json = std::move(feed_raw);
    parsed.raw_sig_json = std::move(sig_raw);
    out_feed = std::move(parsed);
    return Result::Ok();
}

Result LoadAndVerifyManifest(
    const std::string& manifest_url_or_path,
    const VerifyOptions& opts,
    PatchManifest& out_manifest,
    const CancelToken* cancel) {
    std::string raw_json;
    Result fr = net::FetchBytes(manifest_url_or_path, opts, raw_json, cancel, 64ULL * 1024 * 1024);
    if (!fr.ok()) return fr;

    std::string sig_url = manifest_url_or_path + ".sig";
    std::string raw_sig;
    Result sr = net::FetchBytes(sig_url, opts, raw_sig, cancel, 64ULL * 1024);
    if (!sr.ok()) {
        return Result::Error(StatusCode::CryptoFailed,
                             "Missing or unreadable manifest signature (" + sig_url + "): " + sr.message);
    }

    // Verify signature over exact raw bytes FIRST!
    // Extract key_id from JSON only after verifying syntax so tampered bytes always return CryptoFailed.
    std::string doc_key_id;
    {
        json::Value probe;
        std::string perr;
        if (json::Parse(raw_json, probe, perr) && probe.is_object()) {
            doc_key_id = probe.get_string("key_id");
        }
    }
    Result vr = VerifyBytesDetached("patch-manifest", doc_key_id, raw_json.data(), raw_json.size(), raw_sig, opts);
    if (!vr.ok()) return vr;

    PatchManifest parsed{};
    Result pr = manifest::ParsePatchManifest(raw_json, parsed);
    if (!pr.ok()) return pr;

    parsed.raw_json = std::move(raw_json);
    parsed.raw_sig_json = std::move(raw_sig);
    parsed.base_url_or_dir = net::DirOfUrlOrPath(manifest_url_or_path);
    out_manifest = std::move(parsed);
    return Result::Ok();
}

Result FetchAndVerifyManifest(
    const UpdateFeed& feed,
    const VerifyOptions& opts,
    PatchManifest& out_manifest,
    const CancelToken* cancel) {
    if (feed.offline_only) {
        return Result::Error(StatusCode::PolicyRejected,
                             feed.offline_notice.empty()
                                 ? "This release is available as an offline package only."
                                 : feed.offline_notice);
    }
    const std::string manifest_url = !feed.resolved_manifest_url.empty() ? feed.resolved_manifest_url : feed.manifest_url;
    const std::string sig_url = !feed.resolved_manifest_sig_url.empty()
                                    ? feed.resolved_manifest_sig_url
                                    : (manifest_url + ".sig");

    std::string raw_json;
    Result fr = net::FetchBytes(manifest_url, opts, raw_json, cancel, 64ULL * 1024 * 1024);
    if (!fr.ok()) return fr;

    // Verify SHA-256 against signed update.json BEFORE parsing!
    const std::string actual_sha = ComputeBytesSha256(raw_json.data(), raw_json.size());
    if (!crypto::ConstantTimeEqualsHex(actual_sha, feed.manifest_sha256)) {
        return Result::Error(StatusCode::CryptoFailed,
                             "Manifest SHA-256 does not match signed update.json manifest_sha256");
    }

    std::string raw_sig;
    Result sr = net::FetchBytes(sig_url, opts, raw_sig, cancel, 64ULL * 1024);
    if (!sr.ok()) {
        return Result::Error(StatusCode::CryptoFailed,
                             "Missing or unreadable manifest signature (" + sig_url + "): " + sr.message);
    }

    std::string doc_key_id;
    {
        json::Value probe;
        std::string perr;
        if (json::Parse(raw_json, probe, perr) && probe.is_object()) {
            doc_key_id = probe.get_string("key_id");
        }
    }
    Result vr = VerifyBytesDetached("patch-manifest", doc_key_id, raw_json.data(), raw_json.size(), raw_sig, opts);
    if (!vr.ok()) return vr;

    PatchManifest parsed{};
    Result pr = manifest::ParsePatchManifest(raw_json, parsed);
    if (!pr.ok()) return pr;

    if (parsed.release_id != feed.release_id) {
        return Result::Error(StatusCode::CryptoFailed,
                             "release_id mismatch between update.json ('" + feed.release_id +
                                 "') and patch.manifest.json ('" + parsed.release_id + "')");
    }
    if (parsed.channel != feed.channel) {
        return Result::Error(StatusCode::CryptoFailed,
                             "channel mismatch between update.json ('" + feed.channel +
                                 "') and patch.manifest.json ('" + parsed.channel + "')");
    }

    parsed.raw_json = std::move(raw_json);
    parsed.raw_sig_json = std::move(raw_sig);
    parsed.base_url_or_dir = net::DirOfUrlOrPath(manifest_url);
    out_manifest = std::move(parsed);
    return Result::Ok();
}

} // namespace tsde::updater
