#pragma once

#include "updater/updater_core.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace tsde::updater::manifest {

struct JournalOp {
    std::string op; // "replace", "add", "delete", "mirror_licence"
    std::string target_rel;
    std::string staged_rel;
    std::string backup_rel;
    bool existed_before = false;
    bool applied = false;
};

struct CommitJournal {
    int schema = 1;
    std::string phase; // "preparing", "committing", "finalizing"
    std::string from_release_id;
    std::string to_release_id;
    std::string channel;
    std::string started_at;
    std::string state_backup_rel;
    std::string install_files_backup_rel;
    bool has_inno_update = false;
    std::string inno_reg_hive;
    std::string inno_reg_subkey;
    std::string inno_old_display_version;
    std::string inno_new_display_version;
    bool inno_updated = false;
    std::vector<JournalOp> ops;
};

struct StagedMeta {
    int schema = 1;
    std::string release_id;
    std::string from_release_id;
    std::string channel;
    bool is_repair = false;
    bool force_overwrite_modified = false;
    std::string staged_at;
    std::vector<PlanAction> actions;
};

// Parse & serialize UpdateFeed (`update.json`).
Result ParseUpdateFeed(std::string_view json_text, UpdateFeed& out_feed);
std::string SerializeUpdateFeed(const UpdateFeed& feed);

// Parse & serialize PatchManifest (`patch.manifest.json`).
Result ParsePatchManifest(std::string_view json_text, PatchManifest& out_manifest);
std::string SerializePatchManifest(const PatchManifest& manifest);

// Parse & serialize InstallState (`.opents-update/state.json`).
Result LoadInstallStateFile(const std::filesystem::path& state_path, InstallState& out_state);
Result SaveInstallStateFile(const std::filesystem::path& state_path, const InstallState& state);

// Parse & serialize CommitJournal (`.opents-update/journal.json`).
Result LoadCommitJournal(const std::filesystem::path& journal_path, CommitJournal& out_journal);
Result SaveCommitJournal(const std::filesystem::path& journal_path, const CommitJournal& journal);

// Parse & serialize StagedMeta (`.opents-update/staging/staged_meta.json`).
Result LoadStagedMeta(const std::filesystem::path& meta_path, StagedMeta& out_meta);
Result SaveStagedMeta(const std::filesystem::path& meta_path, const StagedMeta& meta);

// Atomic write helper (write .tmp + FlushFileBuffers + MoveFileExW(MOVEFILE_REPLACE_EXISTING)).
Result WriteFileAtomic(const std::filesystem::path& dst_path, std::string_view content);
Result ReadFileAll(const std::filesystem::path& src_path, std::string& out_content);

// Parse SHA256SUMS.txt (`<64hex> *<relpath>` or `<64hex>  <relpath>`) into map (normalized lower relpath -> lower hex).
Result ParseSha256SumsFile(
    const std::filesystem::path& sums_path,
    std::unordered_map<std::string, std::string>& out_lower_map,
    std::vector<std::pair<std::string, std::string>>* out_ordered_raw = nullptr);

} // namespace tsde::updater::manifest
