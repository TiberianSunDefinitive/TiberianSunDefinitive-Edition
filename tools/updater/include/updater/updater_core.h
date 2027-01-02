#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace tsde::updater {

inline constexpr const char* kUpdaterVersion = "1.0.0";
inline constexpr const char* kDefaultFeedUrl =
    "https://github.com/tsde-releases/TiberianSun-Definitive/releases/latest/download/update.json";
inline constexpr uint64_t kDefaultMaxPackBytes = 1932735283ULL; // 1.8 GiB (< 2.0 GiB GitHub asset limit)

inline constexpr uint32_t kEntryFlagStored = 0x0001U;      // Uncompressed raw payload in .tspd
inline constexpr uint32_t kEntryFlagExecutable = 0x0002U;  // Executable or DLL
inline constexpr uint32_t kEntryFlagLicence = 0x0004U;     // Root licence/notice mirrored to Licences/ in Inno
inline constexpr uint32_t kEntryFlagSelfUpdater = 0x0008U; // TSDE-Updater.exe self-update

// Exit codes shared 1:1 between StatusCode and TSDE-Updater.exe process exit codes.
enum class StatusCode : int {
    Ok = 0,
    IoError = 1,
    InvalidArgs = 2,
    NetworkError = 3,
    CryptoFailed = 4,
    PolicyRejected = 5,
    SafetyConflict = 6,
    ProcessRunning = 7,
    InsufficientSpace = 8,
    ElevationRequired = 9,
    Cancelled = 10,
    RolledBack = 11,
    RollbackIncomplete = 12,
    UpdateAvailable = 20,
};

struct Result {
    StatusCode code = StatusCode::Ok;
    std::string message;
    std::vector<std::string> details;

    [[nodiscard]] bool ok() const noexcept {
        return code == StatusCode::Ok || code == StatusCode::UpdateAvailable;
    }

    static Result Ok(std::string msg = {}) { return {StatusCode::Ok, std::move(msg), {}}; }
    static Result Error(StatusCode c, std::string msg, std::vector<std::string> det = {}) {
        return {c, std::move(msg), std::move(det)};
    }
};

enum class Stage {
    Idle,
    CheckingFeed,
    FetchingManifest,
    ScanningLocal,
    Planning,
    Downloading,
    Verifying,
    CheckingSafety,
    BackingUp,
    Committing,
    Finalizing,
    RollingBack,
    Completed,
    Failed,
    Cancelled,
};

[[nodiscard]] const char* StageToString(Stage stage) noexcept;

struct ProgressInfo {
    Stage stage = Stage::Idle;
    uint64_t bytes_done = 0;
    uint64_t bytes_total = 0;
    uint32_t files_done = 0;
    uint32_t files_total = 0;
    std::string current_file;
    std::string detail;
};

using ProgressCallback = std::function<void(const ProgressInfo&)>;
using CancelToken = std::atomic<bool>;

struct VerifyOptions {
    // Explicit test-only Ed25519 public key override. Empty in normal/release use.
    // Formats accepted:
    //   "<key_id>:<64-hex>" -> authorizes that pubkey strictly for <key_id>
    //   "<64-hex>"          -> authorizes that pubkey for allow_test_key_id (if non-empty)
    //                          or any non-empty key_id where doc.key_id == sig.key_id
    std::string allow_test_pubkey_hex;
    std::string allow_test_key_id;
    bool allow_insecure_http = false; // Loopback HTTP (127.0.0.1/localhost) is always allowed.
    uint32_t connect_timeout_ms = 5000;
    uint32_t receive_timeout_ms = 15000;
    uint32_t max_retries = 3;
};

struct UpdateFeed {
    int schema = 1;
    std::string release_id;
    std::string engine_version;
    std::string min_updater_version;
    std::string channel;
    std::string published_at;
    std::string key_id;
    std::string summary;
    std::string patch_notes;
    std::string manifest_url;
    std::string manifest_sig_url;
    std::string manifest_sha256;
    bool offline_only = false;
    std::string offline_notice;

    // Resolved against the source URL/directory of update.json
    std::string resolved_manifest_url;
    std::string resolved_manifest_sig_url;
    std::string raw_json;
    std::string raw_sig_json;
};

struct PackRef {
    int32_t pack_index = 0;
    std::string filename;
    std::string url;
    uint64_t size = 0;
    std::string sha256;
};

struct ManifestChunk {
    int32_t pack_index = 0;
    uint64_t offset = 0;
    uint64_t size = 0;
};

struct ManifestEntry {
    std::string path;
    std::string sha256;
    uint64_t raw_size = 0;
    int32_t pack_index = -1;
    uint64_t offset = 0;
    uint64_t compressed_size = 0;
    uint32_t flags = 0;
    std::vector<std::string> expected_old_sha256;
    std::vector<ManifestChunk> chunks;
};

struct DeltaPackRef {
    std::string from_release_id;
    int32_t pack_index = 0;
    std::string filename;
    std::string url;
    uint64_t size = 0;
    std::string sha256;
    std::vector<ManifestEntry> entries;
};

struct DeletionEntry {
    std::string path;
    std::vector<std::string> expected_sha256;
    std::string reason;
};

struct BootstrapAnchor {
    std::string path;
    std::string sha256;
};

struct BootstrapAnchorSet {
    std::string release_id;
    std::string channel;
    std::vector<BootstrapAnchor> anchors;
};

struct ShadowCheck {
    std::string updated_archive;
    std::vector<std::string> loose_paths;
};

struct PatchManifest {
    int schema = 1;
    std::string release_id;
    std::string engine_version;
    std::string min_updater_version;
    std::string channel;
    std::string manifest_kind; // "full_inventory" or "delta_only"
    std::string from_release_id;
    std::string published_at;
    std::string key_id;
    std::string updater_version;

    std::vector<PackRef> packs;
    std::vector<DeltaPackRef> delta_packs;
    std::vector<ManifestEntry> files;
    std::vector<DeletionEntry> deletions;
    std::vector<BootstrapAnchorSet> bootstrap_anchors;
    std::vector<ShadowCheck> shadow_checks;

    std::string raw_json;
    std::string raw_sig_json;
    std::string base_url_or_dir;
};

struct AppliedPatchRecord {
    std::string from_release_id;
    std::string to_release_id;
    std::string channel;
    std::string applied_at;
};

struct InstallState {
    std::string release_id;
    std::string engine_version;
    std::string install_channel; // "full", "public", or ""
    std::string install_type;    // "portable", "inno", "install_ps1"
    bool has_state_file = false;
    bool bootstrapped = false;
    bool has_inno_registration = false;
    bool has_install_files_txt = false;
    bool has_licences_dir = false;
    std::string inno_reg_hive; // "HKCU" or "HKLM"
    std::string inno_reg_subkey;
    std::string inno_display_version;
    std::vector<AppliedPatchRecord> applied_patches;
    std::vector<std::string> added_files;
    std::unordered_map<std::string, std::string> managed_hashes; // lowercased rel path -> sha256
};

struct PlanAction {
    enum class Kind {
        SkipUnchanged,
        DownloadAndReplace,
        DownloadAndAdd,
        DeleteObsolete,
        PreserveModifiedObsolete,
    };

    Kind kind = Kind::SkipUnchanged;
    std::string path;
    uint64_t raw_size = 0;
    uint64_t download_bytes = 0;
    int32_t pack_index = -1;
    uint64_t offset = 0;
    uint64_t compressed_size = 0;
    uint32_t flags = 0;
    std::string target_sha256;
    std::string current_sha256;
    bool from_delta_pack = false;
    std::vector<ManifestChunk> chunks;
};

struct UpdatePlan {
    bool is_repair = false;
    bool up_to_date = false;
    bool requires_self_update = false;
    bool used_delta_pack = false;
    std::string from_release_id;
    std::string to_release_id;
    std::string channel;

    uint32_t files_to_download = 0;
    uint32_t files_to_add = 0;
    uint32_t files_to_replace = 0;
    uint32_t files_to_delete = 0;
    uint32_t files_unchanged = 0;
    uint32_t files_corrupted = 0;
    uint32_t files_missing = 0;
    uint32_t files_preserved_obsolete = 0;
    uint64_t total_download_bytes = 0;
    uint64_t total_raw_bytes = 0;
    uint64_t required_disk_bytes = 0;

    std::vector<PlanAction> actions;
    std::vector<std::string> modified_conflicts;
    std::vector<std::string> shadow_conflicts;
};

struct CommitOptions {
    bool verify_repair_mode = false;
    bool force_overwrite_modified = false;
    bool check_elevation = true;
    uint32_t ignore_pid = 0; // Optional extra PID (e.g. parent launcher) to ignore in process guard
    std::string reg_root_override; // Redirects Inno HKCU/HKLM lookup/update under HKCU\<override>
    std::string fault_inject;      // "", "commit_after_first_swap", "crash_after_first_swap", "commit_before_registry", "commit_after_registry"
};

struct KeyPair {
    std::string key_id;
    std::string seed_hex;       // 64 lowercase hex (32 bytes)
    std::string public_key_hex; // 64 lowercase hex (32 bytes)
};

// Version & release ID comparison: returns <0 if a<b, 0 if a==b, >0 if a>b.
// Handles date-based versions with letter suffix and optional prerelease:
// e.g. 26.12.21 < 26.12.21a < 26.12.21b < 26.12.22, 1.0.0-beta1 < 1.0.0.
[[nodiscard]] int CompareReleaseId(std::string_view a, std::string_view b) noexcept;

// Utility helpers exposed for callers & tests.
[[nodiscard]] Result ComputeFileSha256(const std::filesystem::path& file_path, std::string& out_hex);
[[nodiscard]] std::string ComputeBytesSha256(const void* data, size_t size);
[[nodiscard]] bool IsValidRelativePatchPath(std::string_view path, std::string* out_reason = nullptr);
[[nodiscard]] bool IsProtectedUserDataPath(std::string_view rel_path);

// Ed25519 key generation & detached signing helpers (RFC 8032 PureEd25519).
[[nodiscard]] Result GenerateEd25519KeyPair(const std::string& key_id, KeyPair& out_pair);
[[nodiscard]] Result SignBytesDetached(
    std::string_view purpose,
    std::string_view key_id,
    std::string_view seed_hex,
    const void* data,
    size_t size,
    std::string& out_sig_json);
[[nodiscard]] Result VerifyBytesDetached(
    std::string_view expected_purpose,
    std::string_view expected_key_id,
    const void* data,
    size_t size,
    std::string_view sig_json,
    const VerifyOptions& opts);

// Feed & manifest fetch/load + cryptographic verification.
[[nodiscard]] Result FetchAndVerifyFeed(
    const std::string& feed_url_or_path,
    const VerifyOptions& opts,
    UpdateFeed& out_feed,
    const CancelToken* cancel = nullptr);

[[nodiscard]] Result FetchAndVerifyManifest(
    const UpdateFeed& feed,
    const VerifyOptions& opts,
    PatchManifest& out_manifest,
    const CancelToken* cancel = nullptr);

[[nodiscard]] Result LoadAndVerifyManifest(
    const std::string& manifest_url_or_path,
    const VerifyOptions& opts,
    PatchManifest& out_manifest,
    const CancelToken* cancel = nullptr);

// Local install state detection (state.json -> bootstrap_anchors -> PACKAGE-INFO / SHA256SUMS + Inno/install.ps1).
[[nodiscard]] Result DetectInstallState(
    const std::filesystem::path& target_dir,
    const PatchManifest* optional_manifest,
    InstallState& out_state,
    const std::string& reg_root_override = {});

// Incremental diff / Verify & Repair planner (strict SHA-256 on disk + policy/conflict/shadowing checks).
[[nodiscard]] Result BuildUpdatePlan(
    const std::filesystem::path& target_dir,
    const PatchManifest& manifest,
    bool verify_repair_mode,
    bool force_overwrite_modified,
    const InstallState& state,
    UpdatePlan& out_plan,
    const ProgressCallback& progress = nullptr,
    const CancelToken* cancel = nullptr);

// Downloads ONLY needed file byte ranges (coalesced HTTP Range or local .tspd),
// decompresses & SHA-256 verifies every file into <target_dir>/.opents-update/staging/.
[[nodiscard]] Result StageUpdatePlan(
    const std::filesystem::path& target_dir,
    const PatchManifest& manifest,
    const UpdatePlan& plan,
    const VerifyOptions& opts,
    const ProgressCallback& progress = nullptr,
    const CancelToken* cancel = nullptr);

// Atomically commits a verified staged update under <target_dir>/.opents-update/staging/.
// Re-verifies Ed25519 signature, staged SHA-256s, safety, running processes, free space,
// mirrors Inno Licences, updates DisplayVersion / install-files.txt / state.json, and rolls back on failure.
[[nodiscard]] Result CommitStagedUpdate(
    const std::filesystem::path& target_dir,
    const CommitOptions& commit_opts,
    const VerifyOptions& verify_opts,
    const ProgressCallback& progress = nullptr,
    const CancelToken* cancel = nullptr);

// Checks for an incomplete .opents-update/journal.json left by a prior crash and rolls it back cleanly.
[[nodiscard]] Result RecoverIncompleteJournal(
    const std::filesystem::path& target_dir,
    const std::string& reg_root_override = {});

// Spawns TSDE-Updater.exe --apply --staged for clean handoff from Game.exe.
// Automatically uses a runner copy inside .opents-update/ if TSDE-Updater.exe itself is being updated.
[[nodiscard]] Result LaunchUpdaterForStagedApply(
    const std::filesystem::path& target_dir,
    uint32_t wait_pid,
    const std::filesystem::path& relaunch_exe,
    const std::vector<std::string>& relaunch_args,
    const VerifyOptions& verify_opts,
    bool silent = false,
    const std::string& reg_root_override = {});

// Checks whether any process is currently running from an executable inside target_dir.
[[nodiscard]] Result CheckRunningProcessesInDirectory(
    const std::filesystem::path& target_dir,
    uint32_t ignore_pid,
    std::vector<std::string>& out_running);

// Checks whether writing to target_dir (and HKLM Inno key if matched) requires UAC elevation.
[[nodiscard]] bool RequiresElevationForTarget(
    const std::filesystem::path& target_dir,
    const InstallState& state,
    const std::string& reg_root_override = {});

[[nodiscard]] bool IsCurrentProcessElevated();

// Thin reusable pack/download helpers for optional external asset packs (e.g. cutscene packs).
[[nodiscard]] Result DownloadUrlBytes(
    const std::string& url_or_path,
    const VerifyOptions& opts,
    std::string& out_bytes,
    const CancelToken* cancel = nullptr,
    uint64_t max_bytes = 64ULL * 1024 * 1024);

[[nodiscard]] std::string ParentOfUrlOrPath(std::string_view url_or_path);

[[nodiscard]] std::string ResolveUrlReference(
    std::string_view base_url_or_dir,
    std::string_view ref);

[[nodiscard]] Result ParsePatchManifestJson(
    std::string_view json_text,
    PatchManifest& out_manifest);

[[nodiscard]] Result ExtractPackEntryToFile(
    const PatchManifest& manifest,
    const ManifestEntry& entry,
    const std::filesystem::path& out_file_path,
    const VerifyOptions& opts,
    const std::function<void(uint64_t compressed_delta)>& on_progress = nullptr,
    const CancelToken* cancel = nullptr);

} // namespace tsde::updater
