#include "updater/updater_core.h"

#include "crypto.h"
#include "http_client.h"
#include "install_env.h"
#include "manifest.h"
#include "path_safety.h"
#include "tspd.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>

namespace tsde::updater {

namespace {

constexpr uint64_t kCoalesceGapBytes = 256ULL * 1024;       // 256 KiB gap threshold for coalesced HTTP Range
constexpr uint64_t kCoalesceMaxWindowBytes = 16ULL * 1024 * 1024; // 16 MiB max buffered coalesced HTTP Range
constexpr uint64_t kDiskSafetyMarginBytes = 64ULL * 1024 * 1024;  // 64 MiB free-space safety buffer

std::filesystem::path UpdateMetaDir(const std::filesystem::path& target_dir) {
    return target_dir / L".opents-update";
}

std::filesystem::path StagingDir(const std::filesystem::path& target_dir) {
    return UpdateMetaDir(target_dir) / L"staging";
}

std::filesystem::path BackupDir(const std::filesystem::path& target_dir) {
    return UpdateMetaDir(target_dir) / L"backup";
}

std::filesystem::path JournalPath(const std::filesystem::path& target_dir) {
    return UpdateMetaDir(target_dir) / L"journal.json";
}

std::filesystem::path StatePath(const std::filesystem::path& target_dir) {
    return UpdateMetaDir(target_dir) / L"state.json";
}

void EmitProgress(const ProgressCallback& cb, const ProgressInfo& info) {
    if (cb) cb(info);
}

// Reads PACKAGE-INFO.txt for fallback channel & version detection when state.json doesn't exist yet.
void ProbePackageInfoTxt(
    const std::filesystem::path& target_dir,
    std::string& out_version,
    std::string& out_channel) {
    std::string raw;
    if (!manifest::ReadFileAll(target_dir / L"PACKAGE-INFO.txt", raw).ok()) return;
    size_t eol = raw.find('\n');
    std::string first = (eol == std::string::npos) ? raw : raw.substr(0, eol);
    while (!first.empty() && (first.back() == '\r' || first.back() == ' ')) first.pop_back();

    // Example: "Tiberian Sun Definitive Edition 26.12.21 (full package)"
    if (first.find("(full package)") != std::string::npos) {
        out_channel = "full";
    } else if (first.find("(public package)") != std::string::npos) {
        out_channel = "public";
    }
    constexpr std::string_view kPrefix = "Tiberian Sun Definitive Edition ";
    if (first.rfind(kPrefix, 0) == 0) {
        size_t start = kPrefix.size();
        size_t end = first.find(' ', start);
        if (end != std::string::npos && end > start) {
            out_version = first.substr(start, end - start);
        }
    }
}

bool CheckBootstrapAnchorSet(
    const std::filesystem::path& target_dir,
    const BootstrapAnchorSet& anchor_set) {
    if (anchor_set.anchors.empty()) return false;
    for (const auto& anc : anchor_set.anchors) {
        std::filesystem::path full;
        if (!detail::ResolveSafeTargetPath(target_dir, anc.path, full).ok()) return false;
        std::error_code ec;
        if (!std::filesystem::exists(full, ec) || !std::filesystem::is_regular_file(full, ec)) {
            return false;
        }
        std::string actual;
        if (!ComputeFileSha256(full, actual).ok()) return false;
        if (!crypto::ConstantTimeEqualsHex(actual, anc.sha256)) return false;
    }
    return true;
}

std::string ResolvePackUrl(const PatchManifest& manifest, int32_t pack_index, bool& out_found) {
    out_found = false;
    for (const auto& p : manifest.packs) {
        if (p.pack_index == pack_index) {
            out_found = true;
            return net::ResolveRelativeRef(manifest.base_url_or_dir, p.url);
        }
    }
    for (const auto& dp : manifest.delta_packs) {
        if (dp.pack_index == pack_index) {
            out_found = true;
            return net::ResolveRelativeRef(manifest.base_url_or_dir, dp.url);
        }
    }
    return {};
}

// Streaming pipe adapter for large (>16 MiB) or multi-chunk entries: connects FetchByteRange producer
// directly to tspd::DecompressAndVerifyToFile consumer using a bounded 1 MiB queue.
Result StreamSingleEntryToFile(
    const PatchManifest& manifest,
    const PlanAction& act,
    const std::filesystem::path& staged_file,
    const VerifyOptions& opts,
    const std::function<void(uint64_t delta)>& on_bytes,
    const CancelToken* cancel) {
    std::vector<ManifestChunk> segs;
    if (!act.chunks.empty()) {
        segs = act.chunks;
    } else if (act.compressed_size > 0) {
        segs.push_back({act.pack_index, act.offset, act.compressed_size});
    }

    if (segs.empty()) {
        return tspd::DecompressAndVerifyToFile(
            staged_file,
            0,
            act.raw_size,
            act.target_sha256,
            act.flags,
            [](uint8_t*, size_t, size_t& got) { got = 0; return Result::Ok(); },
            on_bytes,
            cancel);
    }

    // Verify all pack URLs resolve before starting.
    std::vector<std::string> urls;
    urls.reserve(segs.size());
    for (const auto& s : segs) {
        bool found = false;
        std::string u = ResolvePackUrl(manifest, s.pack_index, found);
        if (!found) {
            return Result::Error(StatusCode::PolicyRejected,
                                 "Manifest entry references unknown pack_index " + std::to_string(s.pack_index));
        }
        urls.push_back(std::move(u));
    }

    struct PipeState {
        std::mutex mtx;
        std::condition_variable cv_not_empty;
        std::condition_variable cv_not_full;
        std::deque<std::vector<uint8_t>> chunks;
        size_t queued_bytes = 0;
        bool producer_done = false;
        bool consumer_aborted = false;
        Result producer_result = Result::Ok();
    };
    constexpr size_t kMaxPipeBytes = 2 * 1024 * 1024;
    PipeState pipe;

    std::thread producer([&]() {
        for (size_t i = 0; i < segs.size(); ++i) {
            Result r = net::FetchByteRange(
                urls[i],
                segs[i].offset,
                segs[i].size,
                opts,
                [&](const uint8_t* data, size_t len) -> Result {
                    std::unique_lock<std::mutex> lk(pipe.mtx);
                    pipe.cv_not_full.wait(lk, [&]() {
                        return pipe.consumer_aborted ||
                               (cancel && cancel->load()) ||
                               pipe.queued_bytes < kMaxPipeBytes;
                    });
                    if (pipe.consumer_aborted) {
                        return Result::Error(StatusCode::Cancelled, "Consumer stopped");
                    }
                    if (cancel && cancel->load()) {
                        return Result::Error(StatusCode::Cancelled, "Cancelled");
                    }
                    pipe.chunks.emplace_back(data, data + len);
                    pipe.queued_bytes += len;
                    lk.unlock();
                    pipe.cv_not_empty.notify_one();
                    return Result::Ok();
                },
                cancel);
            if (!r.ok()) {
                std::lock_guard<std::mutex> lk(pipe.mtx);
                pipe.producer_result = r;
                pipe.producer_done = true;
                pipe.cv_not_empty.notify_all();
                return;
            }
        }
        std::lock_guard<std::mutex> lk(pipe.mtx);
        pipe.producer_done = true;
        pipe.cv_not_empty.notify_all();
    });

    size_t cur_chunk_pos = 0;
    auto reader = [&](uint8_t* dst, size_t max_bytes, size_t& out_read) -> Result {
        out_read = 0;
        std::unique_lock<std::mutex> lk(pipe.mtx);
        pipe.cv_not_empty.wait(lk, [&]() {
            return !pipe.chunks.empty() || pipe.producer_done;
        });
        if (pipe.chunks.empty()) {
            if (!pipe.producer_result.ok()) return pipe.producer_result;
            return Result::Ok(); // EOF
        }
        auto& front = pipe.chunks.front();
        const size_t avail = front.size() - cur_chunk_pos;
        const size_t take = std::min(max_bytes, avail);
        std::memcpy(dst, front.data() + cur_chunk_pos, take);
        cur_chunk_pos += take;
        out_read = take;
        if (cur_chunk_pos >= front.size()) {
            pipe.queued_bytes -= front.size();
            pipe.chunks.pop_front();
            cur_chunk_pos = 0;
            lk.unlock();
            pipe.cv_not_full.notify_one();
        }
        return Result::Ok();
    };

    Result dec_res = tspd::DecompressAndVerifyToFile(
        staged_file,
        act.compressed_size,
        act.raw_size,
        act.target_sha256,
        act.flags,
        reader,
        on_bytes,
        cancel);

    {
        std::lock_guard<std::mutex> lk(pipe.mtx);
        pipe.consumer_aborted = true;
    }
    pipe.cv_not_full.notify_all();
    producer.join();

    if (!dec_res.ok()) return dec_res;
    if (!pipe.producer_result.ok()) return pipe.producer_result;
    return Result::Ok();
}

// Rolls back every applied operation in a CommitJournal in reverse order.
Result RollbackJournal(
    const std::filesystem::path& target_dir,
    const manifest::CommitJournal& journal,
    const std::string& reg_root_override) {
    std::vector<std::string> errors;

    // 1. Restore Inno DisplayVersion if it was updated.
    if (journal.has_inno_update && journal.inno_updated && !journal.inno_reg_subkey.empty()) {
        Result rr = env::SetInnoDisplayVersion(
            journal.inno_reg_hive,
            journal.inno_reg_subkey,
            journal.inno_old_display_version,
            reg_root_override);
        if (!rr.ok()) {
            errors.push_back("Failed to restore Inno DisplayVersion: " + rr.message);
        }
    }

    // 2. Restore install-files.txt if backed up.
    if (!journal.install_files_backup_rel.empty()) {
        const std::filesystem::path bak = UpdateMetaDir(target_dir) / detail::Utf8ToWide(journal.install_files_backup_rel);
        std::error_code ec;
        if (std::filesystem::exists(bak, ec)) {
            Result mr = env::MoveFileWithRetry(bak, target_dir / L"install-files.txt", true);
            if (!mr.ok()) errors.push_back("Failed to restore install-files.txt: " + mr.message);
        }
    }

    // 3. Restore state.json if backed up (or remove newly created state.json if it didn't exist before).
    if (!journal.state_backup_rel.empty()) {
        const std::filesystem::path bak = UpdateMetaDir(target_dir) / detail::Utf8ToWide(journal.state_backup_rel);
        std::error_code ec;
        if (std::filesystem::exists(bak, ec)) {
            Result mr = env::MoveFileWithRetry(bak, StatePath(target_dir), true);
            if (!mr.ok()) errors.push_back("Failed to restore state.json: " + mr.message);
        }
    } else if (journal.from_release_id.empty()) {
        // State file may have been created freshly during finalization; remove only if no backup existed.
        std::error_code ec;
        if (journal.phase == "finalizing" && std::filesystem::exists(StatePath(target_dir), ec)) {
            env::DeleteFileWithRetry(StatePath(target_dir));
        }
    }

    // 4. Undo file operations in reverse order.
    for (auto it = journal.ops.rbegin(); it != journal.ops.rend(); ++it) {
        const auto& op = *it;
        if (!op.applied) continue;

        std::filesystem::path target_full;
        if (!detail::ResolveSafeTargetPath(target_dir, op.target_rel, target_full).ok()) {
            errors.push_back("Unsafe rollback path: " + op.target_rel);
            continue;
        }

        if (op.existed_before && !op.backup_rel.empty()) {
            const std::filesystem::path bak_full = UpdateMetaDir(target_dir) / detail::Utf8ToWide(op.backup_rel);
            std::error_code ec;
            if (std::filesystem::exists(bak_full, ec)) {
                Result mr = env::MoveFileWithRetry(bak_full, target_full, true);
                if (!mr.ok()) {
                    errors.push_back("Failed to restore backup for " + op.target_rel + ": " + mr.message);
                }
            } else if (!std::filesystem::exists(target_full, ec)) {
                errors.push_back("Backup missing for " + op.target_rel);
            }
        } else if (!op.existed_before) {
            // Newly added file: remove it.
            Result dr = env::DeleteFileWithRetry(target_full);
            if (!dr.ok()) {
                errors.push_back("Failed to remove newly added file " + op.target_rel + ": " + dr.message);
            }
        }
    }

    if (errors.empty()) {
        std::error_code ec;
        std::filesystem::remove(JournalPath(target_dir), ec);
        std::filesystem::remove_all(BackupDir(target_dir), ec);
        return Result::Ok("Rolled back cleanly");
    }

    return Result::Error(
        StatusCode::RollbackIncomplete,
        "Rollback encountered " + std::to_string(errors.size()) + " error(s)",
        std::move(errors));
}

bool MatchesFault(const CommitOptions& opts, std::string_view point) {
    if (!opts.fault_inject.empty()) {
        return opts.fault_inject == point;
    }
    wchar_t buf[128]{};
    DWORD n = GetEnvironmentVariableW(L"TSDE_UPDATER_FAULT_INJECT", buf, static_cast<DWORD>(std::size(buf)));
    if (n > 0 && n < std::size(buf)) {
        return detail::WideToUtf8(std::wstring_view(buf, n)) == point;
    }
    return false;
}

} // namespace

Result DetectInstallState(
    const std::filesystem::path& target_dir,
    const PatchManifest* optional_manifest,
    InstallState& out_state,
    const std::string& reg_root_override) {
    Result dir_ok = detail::ValidateTargetDirNotReparse(target_dir);
    if (!dir_ok.ok()) return dir_ok;

    out_state = InstallState{};

    // 1. Check existing .opents-update/state.json.
    std::error_code ec;
    const std::filesystem::path sp = StatePath(target_dir);
    if (std::filesystem::exists(sp, ec)) {
        Result lr = manifest::LoadInstallStateFile(sp, out_state);
        if (!lr.ok()) return lr;
    }

    // 2. Detect Inno Setup registration, install-files.txt, and Licences/ dir.
    env::InnoRegMatch inno = env::DetectInnoRegistration(target_dir, reg_root_override);
    if (inno.found) {
        out_state.has_inno_registration = true;
        out_state.inno_reg_hive = inno.hive;
        out_state.inno_reg_subkey = inno.resolved_subkey;
        out_state.inno_display_version = inno.display_version;
    }
    out_state.has_install_files_txt = std::filesystem::exists(target_dir / L"install-files.txt", ec);
    out_state.has_licences_dir = std::filesystem::is_directory(target_dir / L"Licences", ec);

    if (out_state.has_inno_registration) {
        out_state.install_type = "inno";
    } else if (out_state.has_install_files_txt) {
        out_state.install_type = "install_ps1";
    } else if (out_state.install_type.empty()) {
        out_state.install_type = "portable";
    }

    // 3. Bootstrap when state.json does not exist yet!
    if (!out_state.has_state_file) {
        out_state.bootstrapped = true;

        // 3a. Load baseline managed_hashes from SHA256SUMS.txt if present.
        const std::filesystem::path sums_path = target_dir / L"SHA256SUMS.txt";
        if (std::filesystem::exists(sums_path, ec)) {
            manifest::ParseSha256SumsFile(sums_path, out_state.managed_hashes);
        }

        // 3b. FIRST check manifest bootstrap_anchors[] by actual file SHA-256 (critical for 26.12.21a vs 26.12.21b
        //     which both print "26.12.21" in PACKAGE-INFO.txt!).
        if (optional_manifest != nullptr) {
            for (const auto& anchor_set : optional_manifest->bootstrap_anchors) {
                if (CheckBootstrapAnchorSet(target_dir, anchor_set)) {
                    out_state.release_id = anchor_set.release_id;
                    if (!anchor_set.channel.empty()) {
                        out_state.install_channel = anchor_set.channel;
                    }
                    break;
                }
            }
        }

        // 3c. Fallback: Inno DisplayVersion & PACKAGE-INFO.txt.
        std::string pkg_ver;
        std::string pkg_chan;
        ProbePackageInfoTxt(target_dir, pkg_ver, pkg_chan);
        if (out_state.release_id.empty()) {
            if (!out_state.inno_display_version.empty()) {
                out_state.release_id = out_state.inno_display_version;
            } else if (!pkg_ver.empty()) {
                out_state.release_id = pkg_ver;
            }
        }
        if (out_state.install_channel.empty() && !pkg_chan.empty()) {
            out_state.install_channel = pkg_chan;
        }
    }

    // 4. Channel fallback heuristic if still unknown.
    if (out_state.install_channel.empty()) {
        bool has_full_markers =
            std::filesystem::exists(target_dir / L"Discord" / L"discord-bridge.exe", ec) ||
            std::filesystem::exists(target_dir / L"Epic" / L"epicprofile.exe", ec) ||
            std::filesystem::exists(target_dir / L"Piper" / L"piper.exe", ec);
        out_state.install_channel = has_full_markers ? "full" : "public";
    }

    return Result::Ok();
}

Result BuildUpdatePlan(
    const std::filesystem::path& target_dir,
    const PatchManifest& manifest,
    bool verify_repair_mode,
    bool force_overwrite_modified,
    const InstallState& state,
    UpdatePlan& out_plan,
    const ProgressCallback& progress,
    const CancelToken* cancel) {
    out_plan = UpdatePlan{};
    out_plan.is_repair = verify_repair_mode;
    out_plan.from_release_id = state.release_id;
    out_plan.to_release_id = manifest.release_id;
    out_plan.channel = manifest.channel;

    Result dir_ok = detail::ValidateTargetDirNotReparse(target_dir);
    if (!dir_ok.ok()) return dir_ok;

    // 1. Policy checks: min_updater_version, downgrade, from_release_id, channel compatibility.
    if (CompareReleaseId(kUpdaterVersion, manifest.min_updater_version) < 0) {
        return Result::Error(
            StatusCode::PolicyRejected,
            "Updater version " + std::string(kUpdaterVersion) + " is older than required " + manifest.min_updater_version);
    }

    if (!state.release_id.empty()) {
        int cmp = CompareReleaseId(manifest.release_id, state.release_id);
        if (cmp < 0) {
            return Result::Error(
                StatusCode::PolicyRejected,
                "Downgrade rejected: installed release " + state.release_id +
                    " is newer than manifest release " + manifest.release_id);
        }
    }

    if (manifest.manifest_kind == "delta_only") {
        if (verify_repair_mode) {
            return Result::Error(
                StatusCode::PolicyRejected,
                "Verify & Repair requires a full_inventory manifest (got delta_only)");
        }
        bool base_matches = (!state.release_id.empty() && state.release_id == manifest.from_release_id);
        if (!base_matches && !state.has_state_file) {
            // Only fall back to bootstrap_anchors when no authoritative .opents-update/state.json exists.
            for (const auto& bs : manifest.bootstrap_anchors) {
                if (bs.release_id == manifest.from_release_id && CheckBootstrapAnchorSet(target_dir, bs)) {
                    base_matches = true;
                    out_plan.from_release_id = bs.release_id;
                    break;
                }
            }
        }
        if (!base_matches) {
            return Result::Error(
                StatusCode::PolicyRejected,
                "Delta patch requires base release '" + manifest.from_release_id +
                    "', but installed release is '" + (state.release_id.empty() ? "unknown" : state.release_id) + "'");
        }
    }

    if (manifest.channel == "full-offline" && state.install_channel == "public") {
        return Result::Error(
            StatusCode::PolicyRejected,
            "Refused applying a full-offline patch onto a public install");
    }

    // 2. Safety: validate all target & deletion paths for traversal and NTFS reparse points BEFORE hashing/planning.
    for (const auto& f : manifest.files) {
        std::filesystem::path full;
        Result sr = detail::ResolveSafeTargetPath(target_dir, f.path, full);
        if (!sr.ok()) return sr;
        if (IsProtectedUserDataPath(f.path)) {
            return Result::Error(StatusCode::SafetyConflict, "Manifest targets protected user-data path: " + f.path);
        }
    }
    for (const auto& d : manifest.deletions) {
        std::filesystem::path full;
        Result sr = detail::ResolveSafeTargetPath(target_dir, d.path, full);
        if (!sr.ok()) return sr;
        if (IsProtectedUserDataPath(d.path)) {
            return Result::Error(StatusCode::SafetyConflict, "Deletion targets protected user-data path: " + d.path);
        }
    }

    // 3. Shadowing override check (stray loose files shadowing updated project archives or unknown .hdp/.hdg/.matp/.depm shards).
    Result shadow_res = detail::CheckShadowingConflicts(target_dir, manifest, state, out_plan.shadow_conflicts);
    if (!shadow_res.ok() && !verify_repair_mode && !force_overwrite_modified) {
        return shadow_res;
    }

    // 4. Optional delta_pack shortcut lookup on full_inventory manifests.
    std::unordered_map<std::string, const ManifestEntry*> delta_map;
    if (!verify_repair_mode && manifest.manifest_kind == "full_inventory" && !out_plan.from_release_id.empty()) {
        for (const auto& dp : manifest.delta_packs) {
            if (dp.from_release_id == out_plan.from_release_id) {
                for (const auto& de : dp.entries) {
                    delta_map[detail::NormalizeRelPathKey(de.path)] = &de;
                }
                break;
            }
        }
    }

    // 5. Scan local files on disk with strict SHA-256 (bounded worker pool for fast large-install scanning).
    const uint32_t total_scan = static_cast<uint32_t>(manifest.files.size() + manifest.deletions.size());
    EmitProgress(progress, {Stage::ScanningLocal, 0, 0, 0, total_scan, "", "Scanning installed files..."});

    struct FileCheckResult {
        bool exists = false;
        std::string sha256;
        Result io_err = Result::Ok();
    };
    std::vector<FileCheckResult> file_results(manifest.files.size());
    std::atomic<size_t> next_idx{0};
    std::atomic<uint32_t> done_count{0};
    std::mutex prog_mtx;

    const unsigned hw = std::thread::hardware_concurrency();
    const unsigned num_threads = manifest.files.size() < 32
                                     ? 1U
                                     : std::clamp<unsigned>(hw == 0 ? 4U : hw / 2U, 2U, 4U);

    auto worker_fn = [&]() {
        while (true) {
            if (cancel && cancel->load()) return;
            size_t idx = next_idx.fetch_add(1);
            if (idx >= manifest.files.size()) return;

            const auto& f = manifest.files[idx];
            std::filesystem::path full;
            Result sr = detail::ResolveSafeTargetPath(target_dir, f.path, full);
            if (!sr.ok()) {
                file_results[idx].io_err = sr;
                return;
            }
            std::error_code ec;
            if (std::filesystem::exists(full, ec)) {
                if (!std::filesystem::is_regular_file(full, ec)) {
                    file_results[idx].io_err =
                        Result::Error(StatusCode::SafetyConflict, "Expected file but found directory/special entry: " + f.path);
                    return;
                }
                file_results[idx].exists = true;
                Result hr = ComputeFileSha256(full, file_results[idx].sha256);
                if (!hr.ok()) {
                    file_results[idx].io_err = hr;
                    return;
                }
            }

            uint32_t d = done_count.fetch_add(1) + 1;
            if (progress && (d == total_scan || (d % 32) == 0)) {
                std::lock_guard<std::mutex> lk(prog_mtx);
                EmitProgress(progress, {Stage::ScanningLocal, 0, 0, d, total_scan, f.path, "Scanning installed files..."});
            }
        }
    };

    if (num_threads <= 1) {
        worker_fn();
    } else {
        std::vector<std::thread> pool;
        pool.reserve(num_threads);
        for (unsigned t = 0; t < num_threads; ++t) pool.emplace_back(worker_fn);
        for (auto& th : pool) th.join();
    }

    if (cancel && cancel->load()) {
        return Result::Error(StatusCode::Cancelled, "Cancelled during local scan");
    }

    // 6. Plan file updates & detect user-modified tracked files.
    uint64_t backup_bytes = 0;
    out_plan.actions.reserve(manifest.files.size() + manifest.deletions.size());

    for (size_t i = 0; i < manifest.files.size(); ++i) {
        if (!file_results[i].io_err.ok()) {
            return file_results[i].io_err;
        }
        const auto& f = manifest.files[i];
        const auto& fr = file_results[i];
        const std::string key = detail::NormalizeRelPathKey(f.path);

        if (fr.exists && crypto::ConstantTimeEqualsHex(fr.sha256, f.sha256)) {
            out_plan.files_unchanged++;
            PlanAction act;
            act.kind = PlanAction::Kind::SkipUnchanged;
            act.path = f.path;
            act.raw_size = f.raw_size;
            act.target_sha256 = f.sha256;
            act.current_sha256 = fr.sha256;
            out_plan.actions.push_back(std::move(act));
            continue;
        }

        // File is missing or differs from target manifest!
        if (!fr.exists) {
            out_plan.files_missing++;
        } else {
            out_plan.files_corrupted++;

            // In normal Update mode (not Verify & Repair, not --force), check whether user modified this tracked file.
            if (!verify_repair_mode && !force_overwrite_modified) {
                bool known_baseline_exists = false;
                bool matches_baseline = false;

                if (!f.expected_old_sha256.empty()) {
                    known_baseline_exists = true;
                    for (const auto& exp : f.expected_old_sha256) {
                        if (crypto::ConstantTimeEqualsHex(fr.sha256, exp)) {
                            matches_baseline = true;
                            break;
                        }
                    }
                }
                if (!matches_baseline) {
                    auto it = state.managed_hashes.find(key);
                    if (it != state.managed_hashes.end()) {
                        known_baseline_exists = true;
                        if (crypto::ConstantTimeEqualsHex(fr.sha256, it->second)) {
                            matches_baseline = true;
                        }
                    }
                }
                if (known_baseline_exists && !matches_baseline) {
                    out_plan.modified_conflicts.push_back(
                        f.path + " (locally modified; expected baseline hash does not match)");
                }
            }
        }

        // Choose delta_pack entry if available and matching SHA-256.
        const ManifestEntry* src = &f;
        bool used_delta = false;
        if (auto dit = delta_map.find(key); dit != delta_map.end() &&
            crypto::ConstantTimeEqualsHex(dit->second->sha256, f.sha256)) {
            src = dit->second;
            used_delta = true;
            out_plan.used_delta_pack = true;
        }

        PlanAction act;
        act.kind = fr.exists ? PlanAction::Kind::DownloadAndReplace : PlanAction::Kind::DownloadAndAdd;
        act.path = f.path;
        act.raw_size = src->raw_size;
        act.download_bytes = src->compressed_size;
        act.pack_index = src->pack_index;
        act.offset = src->offset;
        act.compressed_size = src->compressed_size;
        act.flags = src->flags;
        act.target_sha256 = src->sha256;
        act.current_sha256 = fr.sha256;
        act.from_delta_pack = used_delta;
        act.chunks = src->chunks;

        out_plan.files_to_download++;
        if (fr.exists) {
            out_plan.files_to_replace++;
            std::error_code sz_ec;
            std::filesystem::path full;
            if (detail::ResolveSafeTargetPath(target_dir, f.path, full).ok()) {
                uint64_t cur_sz = std::filesystem::file_size(full, sz_ec);
                if (!sz_ec) backup_bytes += cur_sz;
            }
        } else {
            out_plan.files_to_add++;
        }
        out_plan.total_download_bytes += act.download_bytes;
        out_plan.total_raw_bytes += act.raw_size;
        if ((act.flags & kEntryFlagSelfUpdater) != 0) {
            out_plan.requires_self_update = true;
        }
        out_plan.actions.push_back(std::move(act));
    }

    // 7. Plan obsolete-file deletions (strictly hash-checked: NEVER delete user-modified files!).
    for (const auto& d : manifest.deletions) {
        if (cancel && cancel->load()) {
            return Result::Error(StatusCode::Cancelled, "Cancelled during deletion scan");
        }
        std::filesystem::path full;
        Result sr = detail::ResolveSafeTargetPath(target_dir, d.path, full);
        if (!sr.ok()) return sr;

        std::error_code ec;
        if (!std::filesystem::exists(full, ec)) continue;
        if (!std::filesystem::is_regular_file(full, ec)) continue;

        std::string cur_sha;
        Result hr = ComputeFileSha256(full, cur_sha);
        if (!hr.ok()) return hr;

        bool safe_to_delete = false;
        for (const auto& exp : d.expected_sha256) {
            if (crypto::ConstantTimeEqualsHex(cur_sha, exp)) {
                safe_to_delete = true;
                break;
            }
        }
        if (!safe_to_delete) {
            // Also allow if exact hash matches state.json's recorded managed hash AND manifest listed it as obsolete?
            // No: require manifest's expected_sha256 match so user modifications are strictly preserved!
            PlanAction act;
            act.kind = PlanAction::Kind::PreserveModifiedObsolete;
            act.path = d.path;
            act.current_sha256 = cur_sha;
            out_plan.files_preserved_obsolete++;
            out_plan.actions.push_back(std::move(act));
            continue;
        }

        PlanAction act;
        act.kind = PlanAction::Kind::DeleteObsolete;
        act.path = d.path;
        act.current_sha256 = cur_sha;
        uint64_t cur_sz = std::filesystem::file_size(full, ec);
        if (!ec) backup_bytes += cur_sz;
        out_plan.files_to_delete++;
        out_plan.actions.push_back(std::move(act));
    }

    if (!out_plan.modified_conflicts.empty()) {
        return Result::Error(
            StatusCode::SafetyConflict,
            "Locally modified tracked file(s) would be overwritten; aborting before any changes",
            out_plan.modified_conflicts);
    }

    out_plan.required_disk_bytes = out_plan.total_raw_bytes + backup_bytes + kDiskSafetyMarginBytes;
    out_plan.up_to_date = (out_plan.files_to_download == 0 && out_plan.files_to_delete == 0);

    EmitProgress(progress, {Stage::Planning, 0, out_plan.total_download_bytes, total_scan, total_scan, "", "Plan complete"});
    return Result::Ok();
}

Result StageUpdatePlan(
    const std::filesystem::path& target_dir,
    const PatchManifest& manifest,
    const UpdatePlan& plan,
    const VerifyOptions& opts,
    const ProgressCallback& progress,
    const CancelToken* cancel) {
    Result dir_ok = detail::ValidateTargetDirNotReparse(target_dir);
    if (!dir_ok.ok()) return dir_ok;

    // Preflight free-space check.
    Result space_ok = env::CheckFreeDiskSpace(target_dir, plan.required_disk_bytes);
    if (!space_ok.ok()) return space_ok;

    // Prepare clean staging folder strictly inside <TargetDir>/.opents-update/staging (same NTFS volume!).
    const std::filesystem::path stage_root = StagingDir(target_dir);
    const std::filesystem::path stage_files = stage_root / L"files";
    std::error_code ec;
    std::filesystem::remove_all(stage_root, ec);
    std::filesystem::create_directories(stage_files, ec);
    if (ec) {
        return Result::Error(StatusCode::IoError, "Failed to create staging directory: " + stage_files.string());
    }

    // Collect download actions and partition into:
    //  - empty files (raw_size == 0)
    //  - large / multi-chunk files (streamed individually)
    //  - pack-grouped small/medium files (coalesced HTTP Range batches)
    std::vector<const PlanAction*> empty_acts;
    std::vector<const PlanAction*> stream_acts;
    std::unordered_map<int32_t, std::vector<const PlanAction*>> by_pack;

    for (const auto& act : plan.actions) {
        if (act.kind != PlanAction::Kind::DownloadAndReplace && act.kind != PlanAction::Kind::DownloadAndAdd) {
            continue;
        }
        if (act.raw_size == 0 || act.compressed_size == 0) {
            empty_acts.push_back(&act);
        } else if (!act.chunks.empty() || act.compressed_size > kCoalesceMaxWindowBytes) {
            stream_acts.push_back(&act);
        } else {
            by_pack[act.pack_index].push_back(&act);
        }
    }

    uint64_t bytes_done = 0;
    uint32_t files_done = 0;
    const uint64_t bytes_total = plan.total_download_bytes;
    const uint32_t files_total = plan.files_to_download;

    EmitProgress(progress, {Stage::Downloading, 0, bytes_total, 0, files_total, "", "Downloading update..."});

    // 1. Stage empty files.
    for (const auto* act : empty_acts) {
        if (cancel && cancel->load()) return Result::Error(StatusCode::Cancelled, "Cancelled");
        std::filesystem::path out_p = stage_files / detail::Utf8ToWide(act->path);
        Result dr = tspd::DecompressAndVerifyToFile(
            out_p, 0, 0, act->target_sha256, act->flags,
            [](uint8_t*, size_t, size_t& got) { got = 0; return Result::Ok(); },
            nullptr, cancel);
        if (!dr.ok()) return dr;
        ++files_done;
        EmitProgress(progress, {Stage::Downloading, bytes_done, bytes_total, files_done, files_total, act->path, "Staged empty file"});
    }

    // 2. Coalesced HTTP Range (or local pack) fetches per pack_index!
    std::vector<int32_t> pack_ids;
    pack_ids.reserve(by_pack.size());
    for (const auto& kv : by_pack) pack_ids.push_back(kv.first);
    std::sort(pack_ids.begin(), pack_ids.end());

    for (int32_t pack_idx : pack_ids) {
        bool found = false;
        const std::string pack_url = ResolvePackUrl(manifest, pack_idx, found);
        if (!found) {
            return Result::Error(StatusCode::PolicyRejected,
                                 "Manifest entry references unknown pack_index " + std::to_string(pack_idx));
        }

        // For local packs, validate header magic + pack_index once before slicing.
        if (!net::IsHttpUrl(pack_url)) {
            tspd::PackHeader hdr{};
            Result hr = tspd::ReadPackHeader(net::UrlOrPathToLocalPath(pack_url), hdr);
            if (!hr.ok()) return hr;
            if (hdr.pack_index != static_cast<uint32_t>(pack_idx)) {
                return Result::Error(StatusCode::CryptoFailed,
                                     "Local .tspd pack_index mismatch for pack " + std::to_string(pack_idx));
            }
        }

        auto& acts = by_pack[pack_idx];
        std::sort(acts.begin(), acts.end(), [](const PlanAction* a, const PlanAction* b) {
            return a->offset < b->offset;
        });

        // Build coalesced windows: adjacent entries with gap <= kCoalesceGapBytes and total window <= kCoalesceMaxWindowBytes.
        size_t i = 0;
        while (i < acts.size()) {
            if (cancel && cancel->load()) return Result::Error(StatusCode::Cancelled, "Cancelled");

            const uint64_t win_start = acts[i]->offset;
            uint64_t win_end = acts[i]->offset + acts[i]->compressed_size;
            size_t j = i + 1;
            while (j < acts.size()) {
                const uint64_t next_start = acts[j]->offset;
                const uint64_t next_end = next_start + acts[j]->compressed_size;
                if (next_start < win_end) {
                    // Overlapping or identical offset (e.g. duplicate content deduplicated in pack)
                    if (next_end - win_start <= kCoalesceMaxWindowBytes) {
                        win_end = std::max(win_end, next_end);
                        ++j;
                        continue;
                    }
                    break;
                }
                const uint64_t gap = next_start - win_end;
                if (gap <= kCoalesceGapBytes && (next_end - win_start) <= kCoalesceMaxWindowBytes) {
                    win_end = next_end;
                    ++j;
                } else {
                    break;
                }
            }

            const uint64_t win_len = win_end - win_start;
            std::vector<uint8_t> win_buf;
            win_buf.reserve(static_cast<size_t>(win_len));

            Result fr = net::FetchByteRange(
                pack_url,
                win_start,
                win_len,
                opts,
                [&](const uint8_t* data, size_t len) -> Result {
                    win_buf.insert(win_buf.end(), data, data + len);
                    return Result::Ok();
                },
                cancel);
            if (!fr.ok()) return fr;
            if (win_buf.size() != win_len) {
                return Result::Error(StatusCode::NetworkError, "Coalesced range fetch returned unexpected byte count");
            }

            // Decompress and strictly verify each entry inside this coalesced window.
            for (size_t k = i; k < j; ++k) {
                if (cancel && cancel->load()) return Result::Error(StatusCode::Cancelled, "Cancelled");
                const PlanAction* act = acts[k];
                const size_t rel_off = static_cast<size_t>(act->offset - win_start);
                size_t cursor = 0;

                const std::filesystem::path out_p = stage_files / detail::Utf8ToWide(act->path);
                Result dr = tspd::DecompressAndVerifyToFile(
                    out_p,
                    act->compressed_size,
                    act->raw_size,
                    act->target_sha256,
                    act->flags,
                    [&](uint8_t* dst, size_t max_bytes, size_t& got) -> Result {
                        const size_t rem = static_cast<size_t>(act->compressed_size) - cursor;
                        const size_t take = std::min(max_bytes, rem);
                        if (take > 0) {
                            std::memcpy(dst, win_buf.data() + rel_off + cursor, take);
                            cursor += take;
                        }
                        got = take;
                        return Result::Ok();
                    },
                    nullptr,
                    cancel);
                if (!dr.ok()) {
                    return Result::Error(dr.code, "Verification failed for '" + act->path + "': " + dr.message);
                }

                bytes_done += act->compressed_size;
                ++files_done;
                EmitProgress(progress, {Stage::Downloading, bytes_done, bytes_total, files_done, files_total, act->path,
                                        "Downloaded & verified " + act->path});
            }

            i = j;
        }
    }

    // 3. Large / multi-chunk files streamed directly without buffering entire payload in RAM.
    for (const auto* act : stream_acts) {
        if (cancel && cancel->load()) return Result::Error(StatusCode::Cancelled, "Cancelled");
        const std::filesystem::path out_p = stage_files / detail::Utf8ToWide(act->path);
        uint64_t entry_done = 0;
        Result sr = StreamSingleEntryToFile(
            manifest,
            *act,
            out_p,
            opts,
            [&](uint64_t delta) {
                entry_done += delta;
                bytes_done += delta;
                if (progress && (entry_done % (512 * 1024) < delta || entry_done == act->compressed_size)) {
                    EmitProgress(progress, {Stage::Downloading, bytes_done, bytes_total, files_done, files_total,
                                            act->path, "Downloading " + act->path});
                }
            },
            cancel);
        if (!sr.ok()) {
            return Result::Error(sr.code, "Verification failed for '" + act->path + "': " + sr.message);
        }
        ++files_done;
        EmitProgress(progress, {Stage::Downloading, bytes_done, bytes_total, files_done, files_total, act->path,
                                "Downloaded & verified " + act->path});
    }

    // 4. Write verified manifest, signature, and staged_meta.json into staging dir.
    EmitProgress(progress, {Stage::Verifying, bytes_done, bytes_total, files_done, files_total, "", "Finalizing staging metadata..."});

    const std::string manifest_raw = !manifest.raw_json.empty() ? manifest.raw_json : manifest::SerializePatchManifest(manifest);
    Result mw = manifest::WriteFileAtomic(stage_root / L"patch.manifest.json", manifest_raw);
    if (!mw.ok()) return mw;
    if (!manifest.raw_sig_json.empty()) {
        Result sw = manifest::WriteFileAtomic(stage_root / L"patch.manifest.json.sig", manifest.raw_sig_json);
        if (!sw.ok()) return sw;
    }

    manifest::StagedMeta meta;
    meta.release_id = manifest.release_id;
    meta.from_release_id = plan.from_release_id;
    meta.channel = manifest.channel;
    meta.is_repair = plan.is_repair;
    meta.force_overwrite_modified = false;
    meta.staged_at = detail::CurrentUtcIso8601();
    meta.actions = plan.actions;
    return manifest::SaveStagedMeta(stage_root / L"staged_meta.json", meta);
}

Result RecoverIncompleteJournal(
    const std::filesystem::path& target_dir,
    const std::string& reg_root_override) {
    const std::filesystem::path jp = JournalPath(target_dir);
    std::error_code ec;
    if (!std::filesystem::exists(jp, ec)) {
        return Result::Ok();
    }

    manifest::CommitJournal journal;
    Result lr = manifest::LoadCommitJournal(jp, journal);
    if (!lr.ok()) {
        return Result::Error(StatusCode::RollbackIncomplete, "Failed to read incomplete journal: " + lr.message);
    }

    return RollbackJournal(target_dir, journal, reg_root_override);
}

Result CommitStagedUpdate(
    const std::filesystem::path& target_dir,
    const CommitOptions& commit_opts,
    const VerifyOptions& verify_opts,
    const ProgressCallback& progress,
    const CancelToken* cancel) {
    Result dir_ok = detail::ValidateTargetDirNotReparse(target_dir);
    if (!dir_ok.ok()) return dir_ok;

    // 1. Auto-recover any leftover journal from a previous hard crash first.
    Result rec = RecoverIncompleteJournal(target_dir, commit_opts.reg_root_override);
    if (!rec.ok()) return rec;

    const std::filesystem::path stage_root = StagingDir(target_dir);
    const std::filesystem::path stage_files = stage_root / L"files";

    // 2. Load and cryptographically RE-VERIFY staged patch.manifest.json + .sig!
    EmitProgress(progress, {Stage::CheckingSafety, 0, 0, 0, 0, "", "Verifying staged signature and files..."});

    PatchManifest manifest;
    Result mr = LoadAndVerifyManifest(
        detail::WideToUtf8((stage_root / L"patch.manifest.json").wstring()),
        verify_opts,
        manifest,
        cancel);
    if (!mr.ok()) return mr;

    manifest::StagedMeta meta;
    Result smr = manifest::LoadStagedMeta(stage_root / L"staged_meta.json", meta);
    if (!smr.ok()) return smr;

    if (meta.release_id != manifest.release_id || meta.channel != manifest.channel) {
        return Result::Error(StatusCode::CryptoFailed, "Staged metadata does not match signed manifest");
    }

    // 3. Detect current install state, check elevation, running processes, shadowing, and disk space.
    InstallState state;
    Result sr = DetectInstallState(target_dir, &manifest, state, commit_opts.reg_root_override);
    if (!sr.ok()) return sr;

    if (commit_opts.check_elevation && RequiresElevationForTarget(target_dir, state, commit_opts.reg_root_override)) {
        return Result::Error(StatusCode::ElevationRequired,
                             "Administrator privileges are required to update this install location");
    }

    std::vector<std::string> running;
    Result proc_ok = CheckRunningProcessesInDirectory(target_dir, commit_opts.ignore_pid, running);
    if (!proc_ok.ok()) return proc_ok;

    std::vector<std::string> shadow_conflicts;
    Result sh_ok = detail::CheckShadowingConflicts(target_dir, manifest, state, shadow_conflicts);
    if (!sh_ok.ok() && !meta.is_repair && !commit_opts.verify_repair_mode && !commit_opts.force_overwrite_modified) {
        return sh_ok;
    }

    // Index signed manifest files & deletions for strict cross-checking of staged_meta actions.
    std::unordered_map<std::string, const ManifestEntry*> manifest_file_map;
    for (const auto& f : manifest.files) {
        manifest_file_map[detail::NormalizeRelPathKey(f.path)] = &f;
    }
    std::unordered_map<std::string, const DeletionEntry*> manifest_del_map;
    for (const auto& d : manifest.deletions) {
        manifest_del_map[detail::NormalizeRelPathKey(d.path)] = &d;
    }

    // 4. Re-verify EVERY staged file SHA-256 against the signed manifest AND check reparse points / disk space.
    const bool mirror_licences = state.has_licences_dir || state.has_inno_registration;
    manifest::CommitJournal journal;
    journal.phase = "preparing";
    journal.from_release_id = state.release_id;
    journal.to_release_id = manifest.release_id;
    journal.channel = manifest.channel;
    journal.started_at = detail::CurrentUtcIso8601();

    uint64_t need_bytes = kDiskSafetyMarginBytes;
    uint32_t backup_seq = 0;

    std::vector<std::string> added_for_install_list;
    std::vector<std::string> deleted_for_install_list;

    for (const auto& act : meta.actions) {
        if (cancel && cancel->load()) return Result::Error(StatusCode::Cancelled, "Cancelled before commit");

        std::filesystem::path target_full;
        Result tr = detail::ResolveSafeTargetPath(target_dir, act.path, target_full);
        if (!tr.ok()) return tr;
        if (IsProtectedUserDataPath(act.path)) {
            return Result::Error(StatusCode::SafetyConflict, "Staged action targets protected user data: " + act.path);
        }

        const std::string key = detail::NormalizeRelPathKey(act.path);
        std::error_code ec;
        const bool existed = std::filesystem::exists(target_full, ec);

        if (act.kind == PlanAction::Kind::DownloadAndReplace || act.kind == PlanAction::Kind::DownloadAndAdd) {
            auto mit = manifest_file_map.find(key);
            if (mit == manifest_file_map.end()) {
                return Result::Error(StatusCode::CryptoFailed, "Staged action not present in signed manifest: " + act.path);
            }
            const ManifestEntry* me = mit->second;
            const std::filesystem::path staged_full = stage_files / detail::Utf8ToWide(act.path);
            if (!std::filesystem::exists(staged_full, ec)) {
                return Result::Error(StatusCode::IoError, "Missing staged payload file: " + act.path);
            }
            std::string staged_sha;
            Result hr = ComputeFileSha256(staged_full, staged_sha);
            if (!hr.ok()) return hr;
            if (!crypto::ConstantTimeEqualsHex(staged_sha, me->sha256)) {
                return Result::Error(StatusCode::CryptoFailed,
                                     "Staged file SHA-256 tampered for: " + act.path);
            }
            need_bytes += me->raw_size;

            manifest::JournalOp jop;
            jop.op = existed ? "replace" : "add";
            jop.target_rel = act.path;
            jop.staged_rel = "staging/files/" + act.path;
            jop.existed_before = existed;
            if (existed) {
                jop.backup_rel = "backup/f_" + std::to_string(backup_seq++) + ".bak";
                uint64_t cur_sz = std::filesystem::file_size(target_full, ec);
                if (!ec) need_bytes += cur_sz;
            } else {
                added_for_install_list.push_back(act.path);
            }
            journal.ops.push_back(std::move(jop));

            // Inno licence mirroring: if a root licence/notice changed and Licences/ exists (or Inno install), mirror it!
            std::string mirror_rel;
            if (mirror_licences && detail::GetLicenceMirrorRelPath(act.path, mirror_rel)) {
                std::filesystem::path mirror_full;
                Result mtr = detail::ResolveSafeTargetPath(target_dir, mirror_rel, mirror_full);
                if (!mtr.ok()) return mtr;
                bool mirror_existed = std::filesystem::exists(mirror_full, ec);

                manifest::JournalOp mop;
                mop.op = "mirror_licence";
                mop.target_rel = mirror_rel;
                mop.staged_rel = "staging/files/" + act.path; // copied from newly committed target (or staged)
                mop.existed_before = mirror_existed;
                if (mirror_existed) {
                    mop.backup_rel = "backup/f_" + std::to_string(backup_seq++) + ".bak";
                }
                journal.ops.push_back(std::move(mop));
            }
        } else if (act.kind == PlanAction::Kind::DeleteObsolete) {
            auto dit = manifest_del_map.find(key);
            if (dit == manifest_del_map.end()) {
                return Result::Error(StatusCode::CryptoFailed, "Staged deletion not present in signed manifest: " + act.path);
            }
            if (!existed) continue;
            // Re-verify on-disk hash right before deleting!
            std::string cur_sha;
            Result hr = ComputeFileSha256(target_full, cur_sha);
            if (!hr.ok()) return hr;
            bool match = false;
            for (const auto& exp : dit->second->expected_sha256) {
                if (crypto::ConstantTimeEqualsHex(cur_sha, exp)) { match = true; break; }
            }
            if (!match) continue; // User modified file since planning; preserve safely!

            manifest::JournalOp jop;
            jop.op = "delete";
            jop.target_rel = act.path;
            jop.existed_before = true;
            jop.backup_rel = "backup/f_" + std::to_string(backup_seq++) + ".bak";
            journal.ops.push_back(std::move(jop));
            deleted_for_install_list.push_back(act.path);
        }
    }

    Result space_ok = env::CheckFreeDiskSpace(target_dir, need_bytes);
    if (!space_ok.ok()) return space_ok;

    // 5. Prepare backup dir & back up state.json / install-files.txt before entering committing phase.
    std::error_code bec;
    std::filesystem::remove_all(BackupDir(target_dir), bec);
    std::filesystem::create_directories(BackupDir(target_dir), bec);

    if (std::filesystem::exists(StatePath(target_dir), bec)) {
        journal.state_backup_rel = "backup/state.json.bak";
        Result cr = env::CopyFileWithRetry(StatePath(target_dir), UpdateMetaDir(target_dir) / L"backup" / L"state.json.bak");
        if (!cr.ok()) return cr;
    }
    if (state.has_install_files_txt && std::filesystem::exists(target_dir / L"install-files.txt", bec)) {
        journal.install_files_backup_rel = "backup/install-files.txt.bak";
        Result cr = env::CopyFileWithRetry(
            target_dir / L"install-files.txt",
            UpdateMetaDir(target_dir) / L"backup" / L"install-files.txt.bak");
        if (!cr.ok()) return cr;
    }
    if (state.has_inno_registration) {
        journal.has_inno_update = true;
        journal.inno_reg_hive = state.inno_reg_hive;
        journal.inno_reg_subkey = state.inno_reg_subkey;
        journal.inno_old_display_version = state.inno_display_version;
        journal.inno_new_display_version = manifest.release_id;
    }

    // Write journal before first mutation!
    journal.phase = "committing";
    Result jw = manifest::SaveCommitJournal(JournalPath(target_dir), journal);
    if (!jw.ok()) return jw;

    auto fail_and_rollback = [&](const std::string& reason) -> Result {
        EmitProgress(progress, {Stage::RollingBack, 0, 0, 0, 0, "", "Update failed; rolling back changes..."});
        manifest::SaveCommitJournal(JournalPath(target_dir), journal);
        Result rb = RollbackJournal(target_dir, journal, commit_opts.reg_root_override);
        if (rb.ok()) {
            return Result::Error(StatusCode::RolledBack, reason + " (rolled back cleanly to previous version)");
        }
        return Result::Error(StatusCode::RollbackIncomplete, reason + "; rollback error: " + rb.message, rb.details);
    };

    // 6. Execute atomic file swaps.
    const uint32_t total_ops = static_cast<uint32_t>(journal.ops.size());
    EmitProgress(progress, {Stage::Committing, 0, 0, 0, total_ops, "", "Applying update..."});

    uint32_t swaps_completed = 0;
    for (size_t idx = 0; idx < journal.ops.size(); ++idx) {
        auto& op = journal.ops[idx];
        std::filesystem::path target_full;
        Result tr = detail::ResolveSafeTargetPath(target_dir, op.target_rel, target_full);
        if (!tr.ok()) return fail_and_rollback(tr.message);

        // Move existing target into same-volume backup folder (atomic rename!).
        if (op.existed_before && !op.backup_rel.empty()) {
            const std::filesystem::path bak_full = UpdateMetaDir(target_dir) / detail::Utf8ToWide(op.backup_rel);
            Result mr = env::MoveFileWithRetry(target_full, bak_full, true);
            if (!mr.ok()) {
                return fail_and_rollback("Failed to back up " + op.target_rel + ": " + mr.message);
            }
        }

        if (op.op == "replace" || op.op == "add") {
            const std::filesystem::path staged_full = UpdateMetaDir(target_dir) / detail::Utf8ToWide(op.staged_rel);
            // If a mirror_licence op will also read this staged file later, copy instead of move, or read from target_full!
            // Actually, check if mirror_licence follows; safest: CopyFile if licence flag, else atomic MoveFileExW!
            std::string dummy_mirror;
            bool need_keep_staged = mirror_licences && detail::GetLicenceMirrorRelPath(op.target_rel, dummy_mirror);
            Result sr2 = need_keep_staged
                             ? env::CopyFileWithRetry(staged_full, target_full)
                             : env::MoveFileWithRetry(staged_full, target_full, true);
            if (!sr2.ok()) {
                // Restore this op's backup immediately since target_full wasn't replaced yet.
                op.applied = true;
                return fail_and_rollback("Failed to install " + op.target_rel + ": " + sr2.message);
            }
        } else if (op.op == "mirror_licence") {
            const std::filesystem::path staged_full = UpdateMetaDir(target_dir) / detail::Utf8ToWide(op.staged_rel);
            Result cr = env::CopyFileWithRetry(staged_full, target_full);
            if (!cr.ok()) {
                op.applied = true;
                return fail_and_rollback("Failed to mirror licence " + op.target_rel + ": " + cr.message);
            }
        } else if (op.op == "delete") {
            // Already atomically moved into backup_rel above!
        }

        op.applied = true;
        ++swaps_completed;

        // Persist journal progress after first swap (and every 32 swaps) so crash recovery always sees applied ops.
        if (swaps_completed == 1 || (swaps_completed % 32) == 0 || swaps_completed == total_ops) {
            manifest::SaveCommitJournal(JournalPath(target_dir), journal);
        }

        EmitProgress(progress, {Stage::Committing, 0, 0, swaps_completed, total_ops, op.target_rel,
                                "Applied " + op.target_rel});

        if (swaps_completed == 1) {
            if (MatchesFault(commit_opts, "crash_after_first_swap")) {
                manifest::SaveCommitJournal(JournalPath(target_dir), journal);
                TerminateProcess(GetCurrentProcess(), 99);
            }
            if (MatchesFault(commit_opts, "commit_after_first_swap")) {
                return fail_and_rollback("Injected fault: commit_after_first_swap");
            }
        }
    }

    // 7. Finalizing phase: install-files.txt, Inno DisplayVersion, and .opents-update/state.json.
    journal.phase = "finalizing";
    manifest::SaveCommitJournal(JournalPath(target_dir), journal);
    EmitProgress(progress, {Stage::Finalizing, 0, 0, total_ops, total_ops, "", "Updating install metadata..."});

    if (state.has_install_files_txt) {
        Result ir = env::UpdateInstallFilesList(target_dir, added_for_install_list, deleted_for_install_list);
        if (!ir.ok()) return fail_and_rollback("Failed to update install-files.txt: " + ir.message);
    }

    if (MatchesFault(commit_opts, "commit_before_registry")) {
        return fail_and_rollback("Injected fault: commit_before_registry");
    }

    if (journal.has_inno_update) {
        Result rr = env::SetInnoDisplayVersion(
            journal.inno_reg_hive,
            journal.inno_reg_subkey,
            journal.inno_new_display_version,
            commit_opts.reg_root_override);
        if (!rr.ok()) return fail_and_rollback("Failed to update Inno DisplayVersion: " + rr.message);
        journal.inno_updated = true;
        manifest::SaveCommitJournal(JournalPath(target_dir), journal);
    }

    if (MatchesFault(commit_opts, "commit_after_registry")) {
        return fail_and_rollback("Injected fault: commit_after_registry");
    }

    // Update InstallState receipt.
    InstallState new_state = state;
    new_state.release_id = manifest.release_id;
    new_state.engine_version = manifest.engine_version;
    if (manifest.channel == "full-offline" || manifest.channel == "full") {
        new_state.install_channel = "full";
    } else if (new_state.install_channel.empty()) {
        new_state.install_channel = "public";
    }

    AppliedPatchRecord rec_entry;
    rec_entry.from_release_id = state.release_id;
    rec_entry.to_release_id = manifest.release_id;
    rec_entry.channel = manifest.channel;
    rec_entry.applied_at = detail::CurrentUtcIso8601();
    new_state.applied_patches.push_back(std::move(rec_entry));

    // Update added_files (preserving unique list, removing any deleted files).
    {
        std::unordered_set<std::string> del_set;
        for (const auto& d : deleted_for_install_list) del_set.insert(detail::NormalizeRelPathKey(d));
        std::vector<std::string> kept;
        std::unordered_set<std::string> seen;
        for (const auto& af : new_state.added_files) {
            std::string k = detail::NormalizeRelPathKey(af);
            if (del_set.find(k) == del_set.end() && seen.insert(k).second) kept.push_back(af);
        }
        for (const auto& af : added_for_install_list) {
            std::string k = detail::NormalizeRelPathKey(af);
            if (seen.insert(k).second) kept.push_back(af);
        }
        new_state.added_files = std::move(kept);
    }

    // Update managed_hashes: for full_inventory replace with manifest hashes (preserving nothing deleted);
    // for delta_only merge updated/added and erase deleted!
    if (manifest.manifest_kind == "full_inventory") {
        for (const auto& f : manifest.files) {
            new_state.managed_hashes[detail::NormalizeRelPathKey(f.path)] = detail::ToLowerAscii(f.sha256);
        }
    } else {
        for (const auto& f : manifest.files) {
            new_state.managed_hashes[detail::NormalizeRelPathKey(f.path)] = detail::ToLowerAscii(f.sha256);
        }
    }
    for (const auto& d : deleted_for_install_list) {
        new_state.managed_hashes.erase(detail::NormalizeRelPathKey(d));
    }

    Result sw = manifest::SaveInstallStateFile(StatePath(target_dir), new_state);
    if (!sw.ok()) return fail_and_rollback("Failed to write .opents-update/state.json: " + sw.message);

    // 8. Commit succeeded! Remove journal, backup, and staging cleanly.
    std::error_code cl_ec;
    std::filesystem::remove(JournalPath(target_dir), cl_ec);
    std::filesystem::remove_all(BackupDir(target_dir), cl_ec);
    std::filesystem::remove_all(stage_root, cl_ec);

    EmitProgress(progress, {Stage::Completed, 0, 0, total_ops, total_ops, "",
                            "Updated to " + manifest.release_id});
    return Result::Ok("Updated to " + manifest.release_id);
}

Result LaunchUpdaterForStagedApply(
    const std::filesystem::path& target_dir,
    uint32_t wait_pid,
    const std::filesystem::path& relaunch_exe,
    const std::vector<std::string>& relaunch_args,
    const VerifyOptions& verify_opts,
    bool silent,
    const std::string& reg_root_override) {
    // Locate TSDE-Updater.exe in target_dir first, falling back to alongside current executable.
    std::error_code ec;
    std::filesystem::path updater_exe = target_dir / L"TSDE-Updater.exe";
    if (!std::filesystem::exists(updater_exe, ec)) {
        wchar_t self_buf[32768]{};
        DWORD len = GetModuleFileNameW(nullptr, self_buf, static_cast<DWORD>(std::size(self_buf)));
        if (len > 0) {
            std::filesystem::path sibling = std::filesystem::path(self_buf).parent_path() / L"TSDE-Updater.exe";
            if (std::filesystem::exists(sibling, ec)) {
                updater_exe = sibling;
            }
        }
    }
    if (!std::filesystem::exists(updater_exe, ec)) {
        return Result::Error(StatusCode::IoError, "TSDE-Updater.exe not found in " + target_dir.string());
    }

    // Check if TSDE-Updater.exe itself is being updated (self-update): copy to .opents-update/TSDE-Updater.runner.exe.
    std::filesystem::path launch_exe = updater_exe;
    manifest::StagedMeta meta;
    if (manifest::LoadStagedMeta(StagingDir(target_dir) / L"staged_meta.json", meta).ok()) {
        bool updating_self = false;
        for (const auto& act : meta.actions) {
            if ((act.flags & kEntryFlagSelfUpdater) != 0 ||
                detail::NormalizeRelPathKey(act.path) == "tsde-updater.exe") {
                updating_self = true;
                break;
            }
        }
        if (updating_self) {
            std::filesystem::path runner = UpdateMetaDir(target_dir) / L"TSDE-Updater.runner.exe";
            if (env::CopyFileWithRetry(updater_exe, runner).ok()) {
                launch_exe = runner;
            }
        }
    }

    std::vector<std::wstring> args;
    args.push_back(launch_exe.wstring());
    args.push_back(L"--apply");
    args.push_back(L"--staged");
    args.push_back(L"--target");
    args.push_back(target_dir.wstring());
    if (wait_pid != 0) {
        args.push_back(L"--wait-pid");
        args.push_back(std::to_wstring(wait_pid));
    }
    if (!relaunch_exe.empty()) {
        args.push_back(L"--relaunch");
        args.push_back(relaunch_exe.wstring());
    }
    for (const auto& ra : relaunch_args) {
        args.push_back(L"--relaunch-arg");
        args.push_back(detail::Utf8ToWide(ra));
    }
    if (!verify_opts.allow_test_pubkey_hex.empty()) {
        args.push_back(L"--allow-test-pubkey");
        args.push_back(detail::Utf8ToWide(verify_opts.allow_test_pubkey_hex));
    }
    if (!verify_opts.allow_test_key_id.empty()) {
        args.push_back(L"--allow-test-key-id");
        args.push_back(detail::Utf8ToWide(verify_opts.allow_test_key_id));
    }
    if (verify_opts.allow_insecure_http) {
        args.push_back(L"--allow-insecure-http");
    }
    if (!reg_root_override.empty()) {
        args.push_back(L"--reg-root");
        args.push_back(detail::Utf8ToWide(reg_root_override));
    }
    if (silent) {
        args.push_back(L"--silent");
    } else {
        args.push_back(L"--yes");
    }

    std::wstring cmdline;
    for (size_t i = 0; i < args.size(); ++i) {
        if (i > 0) cmdline.push_back(L' ');
        cmdline += env::QuoteWindowsArg(args[i]);
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::wstring mutable_cmd = cmdline;
    BOOL ok = CreateProcessW(
        launch_exe.c_str(),
        mutable_cmd.data(),
        nullptr,
        nullptr,
        FALSE,
        CREATE_NO_WINDOW,
        nullptr,
        target_dir.c_str(),
        &si,
        &pi);
    if (!ok) {
        DWORD err = GetLastError();
        return Result::Error(StatusCode::IoError,
                             "Failed to launch TSDE-Updater.exe (err=" + std::to_string(err) + ")");
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return Result::Ok("Launched TSDE-Updater.exe");
}

Result DownloadUrlBytes(
    const std::string& url_or_path,
    const VerifyOptions& opts,
    std::string& out_bytes,
    const CancelToken* cancel,
    uint64_t max_bytes) {
    return net::FetchBytes(url_or_path, opts, out_bytes, cancel, max_bytes);
}

std::string ParentOfUrlOrPath(std::string_view url_or_path) {
    return net::DirOfUrlOrPath(url_or_path);
}

std::string ResolveUrlReference(
    std::string_view base_url_or_dir,
    std::string_view ref) {
    return net::ResolveRelativeRef(base_url_or_dir, ref);
}

Result ParsePatchManifestJson(
    std::string_view json_text,
    PatchManifest& out_manifest) {
    return manifest::ParsePatchManifest(json_text, out_manifest);
}

Result ExtractPackEntryToFile(
    const PatchManifest& manifest,
    const ManifestEntry& entry,
    const std::filesystem::path& out_file_path,
    const VerifyOptions& opts,
    const std::function<void(uint64_t compressed_delta)>& on_progress,
    const CancelToken* cancel) {
    PlanAction act;
    act.kind = PlanAction::Kind::DownloadAndAdd;
    act.path = entry.path;
    act.raw_size = entry.raw_size;
    act.pack_index = entry.pack_index;
    act.offset = entry.offset;
    act.compressed_size = entry.compressed_size;
    act.flags = entry.flags;
    act.target_sha256 = entry.sha256;
    act.chunks = entry.chunks;
    return StreamSingleEntryToFile(manifest, act, out_file_path, opts, on_progress, cancel);
}

} // namespace tsde::updater
