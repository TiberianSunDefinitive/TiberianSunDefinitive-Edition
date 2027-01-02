#include "updater/updater_core.h"

#include "install_env.h"
#include "json_lite.h"
#include "manifest.h"
#include "path_safety.h"

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>

#include <atomic>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

using namespace tsde::updater;

namespace {

struct CliConfig {
    std::filesystem::path target_dir;
    std::string feed_url;
    std::string manifest_url;
    bool apply_staged = false;
    bool verify_repair = false;
    bool check_only = false;
    bool recover_only = false;
    uint32_t wait_pid = 0;
    uint32_t wait_timeout_ms = 30000;
    std::filesystem::path relaunch_exe;
    std::string relaunch_args_raw;
    std::vector<std::string> relaunch_args_list;
    bool silent = false;
    bool yes = false;
    bool progress_json = false;
    bool elevated = false;
    bool force_overwrite_modified = false;
    VerifyOptions verify_opts;
    std::string reg_root_override;
    std::string fault_inject;
};

void PrintUsage() {
    std::cout
        << "TSDE-Updater " << kUpdaterVersion << " - Tiberian Sun Definitive Edition Updater\n\n"
        << "Usage:\n"
        << "  TSDE-Updater.exe [options]\n\n"
        << "Options:\n"
        << "  --target <dir>                 Install directory (default: directory of TSDE-Updater.exe)\n"
        << "  --feed <url|path>              Update feed (update.json)\n"
        << "  --manifest <url|path>          Signed patch.manifest.json directly (online or local offline bundle)\n"
        << "  --apply --staged               Apply an already-staged update in <target>/.opents-update/staging/\n"
        << "  --verify-repair                Full SHA-256 scan and incremental repair of corrupted/missing files\n"
        << "  --check-only                   Check for updates and print JSON summary (exit 20 if available, 0 if up to date)\n"
        << "  --recover-only                 Recover any incomplete .opents-update/journal.json and exit\n"
        << "  --wait-pid <pid>               Wait for parent process (e.g. Game.exe) to exit before committing\n"
        << "  --wait-timeout-ms <ms>         Max wait for --wait-pid (default: 30000)\n"
        << "  --relaunch <exe>               Relaunch executable after successful update\n"
        << "  --relaunch-arg <arg>           Repeatable relaunch argument (quoted safely)\n"
        << "  --relaunch-args <cmdline>      Raw extra arguments appended on relaunch\n"
        << "  --silent | --headless          No GUI windows; log to stdout/stderr\n"
        << "  --yes | --non-interactive      Skip GUI confirmation prompt\n"
        << "  --progress-json                Emit NDJSON progress lines on stdout\n"
        << "  --allow-test-pubkey <spec>     Explicit opt-in test Ed25519 pubkey (<key_id:64hex> or <64hex>)\n"
        << "  --allow-test-key-id <id>       Optional key_id binding for --allow-test-pubkey\n"
        << "  --allow-insecure-http          Allow non-loopback plain HTTP (loopback is always allowed)\n"
        << "  --force-overwrite-modified     Overwrite locally modified tracked files without aborting\n"
        << "  --reg-root <HKCU_subkey>       Isolated HKCU test root for Inno Setup registry testing\n"
        << "  --fault-inject <point>         Test fault injection hook\n"
        << "  --version                      Print updater version\n";
}

std::filesystem::path GetSelfDir() {
    wchar_t buf[32768]{};
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    if (n == 0) return std::filesystem::current_path();
    return std::filesystem::path(buf).parent_path();
}

std::filesystem::path GetSelfExe() {
    wchar_t buf[32768]{};
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    return n > 0 ? std::filesystem::path(buf) : std::filesystem::path();
}

std::string FormatSizeHuman(uint64_t bytes) {
    char buf[64];
    if (bytes >= 1024ULL * 1024 * 1024) {
        std::snprintf(buf, sizeof(buf), "%.2f GB", static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0));
    } else if (bytes >= 1024ULL * 1024) {
        std::snprintf(buf, sizeof(buf), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    } else if (bytes >= 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%.1f KB", static_cast<double>(bytes) / 1024.0);
    } else {
        std::snprintf(buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(bytes));
    }
    return std::string(buf);
}

void EmitJsonProgress(const ProgressInfo& info) {
    json::Value obj = json::Value::MakeObject();
    obj.set("stage", StageToString(info.stage));
    obj.set("bytes_done", info.bytes_done);
    obj.set("bytes_total", info.bytes_total);
    obj.set("files_done", static_cast<uint64_t>(info.files_done));
    obj.set("files_total", static_cast<uint64_t>(info.files_total));
    obj.set("current_file", info.current_file);
    obj.set("message", info.detail);
    std::cout << json::Dump(obj, 0) << "\n";
    std::cout.flush();
}

void RelaunchTargetExe(const CliConfig& cfg) {
    if (cfg.relaunch_exe.empty()) return;
    std::wstring cmd = env::QuoteWindowsArg(cfg.relaunch_exe.wstring());
    for (const auto& a : cfg.relaunch_args_list) {
        cmd.push_back(L' ');
        cmd += env::QuoteWindowsArg(detail::Utf8ToWide(a));
    }
    if (!cfg.relaunch_args_raw.empty()) {
        cmd.push_back(L' ');
        cmd += detail::Utf8ToWide(cfg.relaunch_args_raw);
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::wstring mutable_cmd = cmd;
    std::filesystem::path work_dir = cfg.target_dir.empty() ? cfg.relaunch_exe.parent_path() : cfg.target_dir;
    if (CreateProcessW(cfg.relaunch_exe.c_str(), mutable_cmd.data(), nullptr, nullptr, FALSE,
                       0, nullptr, work_dir.c_str(), &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

bool TryElevateAndRelaunch(int argc, wchar_t** argv, int& out_exit_code) {
    std::wstring params;
    for (int i = 1; i < argc; ++i) {
        if (!params.empty()) params.push_back(L' ');
        params += env::QuoteWindowsArg(argv[i]);
    }
    if (!params.empty()) params.push_back(L' ');
    params += L"--elevated";

    std::filesystem::path self = GetSelfExe();
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = self.c_str();
    sei.lpParameters = params.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&sei)) {
        out_exit_code = static_cast<int>(StatusCode::ElevationRequired);
        return false;
    }
    if (sei.hProcess) {
        WaitForSingleObject(sei.hProcess, INFINITE);
        DWORD code = 0;
        GetExitCodeProcess(sei.hProcess, &code);
        CloseHandle(sei.hProcess);
        out_exit_code = static_cast<int>(code);
    } else {
        out_exit_code = 0;
    }
    return true;
}

Result ExecuteWorkflow(
    const CliConfig& cfg,
    const ProgressCallback& progress,
    const CancelToken* cancel,
    const std::function<bool(const PatchManifest&, const UpdatePlan&)>& confirm_cb) {
    // 0. Wait for parent Game.exe if --wait-pid was supplied.
    if (cfg.wait_pid != 0) {
        if (progress) {
            progress({Stage::CheckingSafety, 0, 0, 0, 0, "", "Waiting for game process to exit..."});
        }
        Result wr = env::WaitForPidToExit(cfg.wait_pid, cfg.wait_timeout_ms);
        if (!wr.ok()) return wr;
    }

    // 1. Recover-only mode.
    if (cfg.recover_only) {
        return RecoverIncompleteJournal(cfg.target_dir, cfg.reg_root_override);
    }

    // 2. Apply already-staged update mode (Game.exe handoff).
    if (cfg.apply_staged) {
        CommitOptions copts;
        copts.verify_repair_mode = cfg.verify_repair;
        copts.force_overwrite_modified = cfg.force_overwrite_modified;
        copts.check_elevation = true;
        copts.reg_root_override = cfg.reg_root_override;
        copts.fault_inject = cfg.fault_inject;
        return CommitStagedUpdate(cfg.target_dir, copts, cfg.verify_opts, progress, cancel);
    }

    // 3. Auto-recover any leftover crash journal before checking/applying.
    Result rec = RecoverIncompleteJournal(cfg.target_dir, cfg.reg_root_override);
    if (!rec.ok()) return rec;

    // 4. Fetch/load & verify feed or manifest.
    PatchManifest manifest;
    UpdateFeed feed;
    bool has_feed = false;
    if (!cfg.manifest_url.empty()) {
        if (progress) progress({Stage::FetchingManifest, 0, 0, 0, 0, "", "Loading and verifying manifest..."});
        Result mr = LoadAndVerifyManifest(cfg.manifest_url, cfg.verify_opts, manifest, cancel);
        if (!mr.ok()) return mr;
    } else {
        const std::string feed_src = cfg.feed_url.empty() ? std::string(kDefaultFeedUrl) : cfg.feed_url;
        if (progress) progress({Stage::CheckingFeed, 0, 0, 0, 0, "", "Checking for updates..."});
        Result fr = FetchAndVerifyFeed(feed_src, cfg.verify_opts, feed, cancel);
        if (!fr.ok()) return fr;
        has_feed = true;
        if (feed.offline_only) {
            return Result::Error(StatusCode::PolicyRejected,
                                 feed.offline_notice.empty()
                                     ? "Update " + feed.release_id + " is available as an offline package only."
                                     : feed.offline_notice);
        }
        if (progress) progress({Stage::FetchingManifest, 0, 0, 0, 0, "", "Fetching signed manifest..."});
        Result mr = FetchAndVerifyManifest(feed, cfg.verify_opts, manifest, cancel);
        if (!mr.ok()) return mr;
    }

    // 5. Detect local state & compute incremental diff plan.
    InstallState state;
    Result sr = DetectInstallState(cfg.target_dir, &manifest, state, cfg.reg_root_override);
    if (!sr.ok()) return sr;

    UpdatePlan plan;
    Result pr = BuildUpdatePlan(
        cfg.target_dir,
        manifest,
        cfg.verify_repair,
        cfg.force_overwrite_modified,
        state,
        plan,
        progress,
        cancel);
    if (!pr.ok()) return pr;

    // 6. --check-only mode prints structured JSON summary and exits cleanly without mutating.
    if (cfg.check_only) {
        json::Value out = json::Value::MakeObject();
        out.set("up_to_date", plan.up_to_date);
        out.set("current_release_id", state.release_id);
        out.set("target_release_id", manifest.release_id);
        out.set("engine_version", manifest.engine_version);
        out.set("channel", manifest.channel);
        out.set("install_type", state.install_type);
        out.set("files_to_download", static_cast<uint64_t>(plan.files_to_download));
        out.set("files_to_delete", static_cast<uint64_t>(plan.files_to_delete));
        out.set("files_unchanged", static_cast<uint64_t>(plan.files_unchanged));
        out.set("download_bytes", plan.total_download_bytes);
        out.set("raw_bytes", plan.total_raw_bytes);
        if (has_feed) {
            out.set("summary", feed.summary);
        }
        std::cout << json::Dump(out, 2) << "\n";
        return plan.up_to_date
                   ? Result::Ok("Installation is up to date")
                   : Result{StatusCode::UpdateAvailable, "Update available: " + manifest.release_id, {}};
    }

    if (plan.up_to_date) {
        if (progress) {
            progress({Stage::Completed, 0, 0, 0, 0, "",
                      cfg.verify_repair ? "All files verified OK." : "Already up to date."});
        }
        return Result::Ok(cfg.verify_repair ? "All files verified OK." : "Already up to date.");
    }

    // 7. Interactive confirmation (when GUI interactive).
    if (confirm_cb && !confirm_cb(manifest, plan)) {
        return Result::Error(StatusCode::Cancelled, "Cancelled by user");
    }

    // 8. Stage (download & SHA-256 verify ONLY needed files).
    Result stg = StageUpdatePlan(cfg.target_dir, manifest, plan, cfg.verify_opts, progress, cancel);
    if (!stg.ok()) return stg;

    // 9. Atomic commit with safety/process/rollback guards.
    CommitOptions copts;
    copts.verify_repair_mode = cfg.verify_repair;
    copts.force_overwrite_modified = cfg.force_overwrite_modified;
    copts.check_elevation = true;
    copts.reg_root_override = cfg.reg_root_override;
    copts.fault_inject = cfg.fault_inject;
    return CommitStagedUpdate(cfg.target_dir, copts, cfg.verify_opts, progress, cancel);
}

// -------------------- Native Win32 Progress & Confirmation UI --------------------

constexpr UINT WM_APP_PROGRESS = WM_APP + 1;
constexpr UINT WM_APP_DONE = WM_APP + 2;
constexpr int IDC_CANCEL_BTN = 1001;

struct UiContext {
    HWND hwnd = nullptr;
    HWND title_lbl = nullptr;
    HWND status_lbl = nullptr;
    HWND detail_lbl = nullptr;
    HWND progress_bar = nullptr;
    HWND cancel_btn = nullptr;
    HFONT font_bold = nullptr;
    HFONT font_normal = nullptr;
    CancelToken cancel{false};
    std::mutex mtx;
    ProgressInfo latest_progress;
    Result final_result = Result::Ok();
    bool finished = false;
};

LRESULT CALLBACK UpdaterWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* ctx = reinterpret_cast<UiContext*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            ctx = static_cast<UiContext*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(ctx));
            ctx->hwnd = hwnd;

            ctx->font_bold = CreateFontW(-16, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                         DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            ctx->font_normal = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                           DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

            ctx->title_lbl = CreateWindowW(L"STATIC", L"Tiberian Sun Definitive Edition Updater",
                                           WS_CHILD | WS_VISIBLE | SS_LEFT, 20, 16, 440, 24, hwnd, nullptr, nullptr, nullptr);
            SendMessageW(ctx->title_lbl, WM_SETFONT, reinterpret_cast<WPARAM>(ctx->font_bold), TRUE);

            ctx->status_lbl = CreateWindowW(L"STATIC", L"Preparing update...",
                                            WS_CHILD | WS_VISIBLE | SS_LEFT | SS_ENDELLIPSIS, 20, 48, 440, 20, hwnd, nullptr, nullptr, nullptr);
            SendMessageW(ctx->status_lbl, WM_SETFONT, reinterpret_cast<WPARAM>(ctx->font_normal), TRUE);

            ctx->progress_bar = CreateWindowExW(0, PROGRESS_CLASSW, nullptr,
                                                WS_CHILD | WS_VISIBLE | PBS_SMOOTH, 20, 76, 440, 22, hwnd, nullptr, nullptr, nullptr);
            SendMessageW(ctx->progress_bar, PBM_SETRANGE32, 0, 1000);

            ctx->detail_lbl = CreateWindowW(L"STATIC", L"",
                                            WS_CHILD | WS_VISIBLE | SS_LEFT | SS_ENDELLIPSIS, 20, 106, 330, 20, hwnd, nullptr, nullptr, nullptr);
            SendMessageW(ctx->detail_lbl, WM_SETFONT, reinterpret_cast<WPARAM>(ctx->font_normal), TRUE);

            ctx->cancel_btn = CreateWindowW(L"BUTTON", L"Cancel",
                                            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 370, 104, 90, 28,
                                            hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CANCEL_BTN)), nullptr, nullptr);
            SendMessageW(ctx->cancel_btn, WM_SETFONT, reinterpret_cast<WPARAM>(ctx->font_normal), TRUE);
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wParam) == IDC_CANCEL_BTN && ctx) {
                ctx->cancel.store(true);
                EnableWindow(ctx->cancel_btn, FALSE);
                SetWindowTextW(ctx->status_lbl, L"Cancelling...");
            }
            return 0;
        case WM_APP_PROGRESS:
            if (ctx) {
                ProgressInfo info;
                {
                    std::lock_guard<std::mutex> lk(ctx->mtx);
                    info = ctx->latest_progress;
                }
                std::wstring st = detail::Utf8ToWide(info.detail.empty() ? StageToString(info.stage) : info.detail);
                SetWindowTextW(ctx->status_lbl, st.c_str());

                int permille = 0;
                std::string det;
                if (info.bytes_total > 0) {
                    permille = static_cast<int>(std::min<uint64_t>(1000, (info.bytes_done * 1000ULL) / info.bytes_total));
                    det = FormatSizeHuman(info.bytes_done) + " / " + FormatSizeHuman(info.bytes_total);
                    if (info.files_total > 0) {
                        det += " (" + std::to_string(info.files_done) + "/" + std::to_string(info.files_total) + " files)";
                    }
                } else if (info.files_total > 0) {
                    permille = static_cast<int>(std::min<uint64_t>(1000, (static_cast<uint64_t>(info.files_done) * 1000ULL) / info.files_total));
                    det = std::to_string(info.files_done) + " / " + std::to_string(info.files_total) + " files";
                }
                SendMessageW(ctx->progress_bar, PBM_SETPOS, permille, 0);
                std::wstring wdet = detail::Utf8ToWide(det);
                SetWindowTextW(ctx->detail_lbl, wdet.c_str());
            }
            return 0;
        case WM_APP_DONE:
            if (ctx) {
                ctx->finished = true;
                DestroyWindow(hwnd);
            }
            return 0;
        case WM_CLOSE:
            if (ctx && !ctx->finished) {
                ctx->cancel.store(true);
                EnableWindow(ctx->cancel_btn, FALSE);
                return 0;
            }
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            if (ctx) {
                if (ctx->font_bold) DeleteObject(ctx->font_bold);
                if (ctx->font_normal) DeleteObject(ctx->font_normal);
            }
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

Result RunWithNativeUi(const CliConfig& cfg) {
    // Hide console window if launched standalone interactively (not redirected).
    if (HWND cw = GetConsoleWindow()) {
        DWORD pids[2]{};
        if (GetConsoleProcessList(pids, 2) == 1) {
            ShowWindow(cw, SW_HIDE);
        }
    }

    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_PROGRESS_CLASS};
    InitCommonControlsEx(&icc);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = UpdaterWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = L"TSDEUpdaterProgressClass";
    RegisterClassExW(&wc);

    UiContext ctx;
    const int win_w = 500;
    const int win_h = 185;
    const int x = (GetSystemMetrics(SM_CXSCREEN) - win_w) / 2;
    const int y = (GetSystemMetrics(SM_CYSCREEN) - win_h) / 2;

    HWND hwnd = CreateWindowExW(
        WS_EX_APPWINDOW,
        wc.lpszClassName,
        L"Tiberian Sun Definitive Edition Updater",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        x, y, win_w, win_h,
        nullptr, nullptr, wc.hInstance, &ctx);
    if (!hwnd) {
        return ExecuteWorkflow(cfg, nullptr, nullptr, nullptr);
    }
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    std::thread worker([&]() {
        auto prog_cb = [&](const ProgressInfo& info) {
            {
                std::lock_guard<std::mutex> lk(ctx.mtx);
                ctx.latest_progress = info;
            }
            PostMessageW(hwnd, WM_APP_PROGRESS, 0, 0);
        };
        auto confirm_cb = [&](const PatchManifest& m, const UpdatePlan& plan) -> bool {
            if (cfg.yes) return true;
            std::string body =
                (cfg.verify_repair ? "Repair files for release " : "Update available: ") + m.release_id + "\n\n" +
                "Download size: " + FormatSizeHuman(plan.total_download_bytes) + "\n" +
                "Files to update: " + std::to_string(plan.files_to_download) +
                (plan.files_to_delete > 0 ? (", files to remove: " + std::to_string(plan.files_to_delete)) : "") +
                "\n\nProceed with installation?";
            std::wstring wbody = detail::Utf8ToWide(body);
            int resp = MessageBoxW(hwnd, wbody.c_str(), L"Tiberian Sun Definitive Edition Updater",
                                   MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND);
            return resp == IDYES;
        };

        ctx.final_result = ExecuteWorkflow(cfg, prog_cb, &ctx.cancel, confirm_cb);
        PostMessageW(hwnd, WM_APP_DONE, 0, 0);
    });

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    worker.join();

    if (!ctx.final_result.ok() &&
        ctx.final_result.code != StatusCode::Cancelled &&
        ctx.final_result.code != StatusCode::ElevationRequired) {
        std::string err = ctx.final_result.message;
        for (size_t i = 0; i < std::min<size_t>(8, ctx.final_result.details.size()); ++i) {
            err += "\n  - " + ctx.final_result.details[i];
        }
        std::wstring werr = detail::Utf8ToWide(err);
        MessageBoxW(nullptr, werr.c_str(), L"TSDE Updater Error", MB_OK | MB_ICONERROR);
    }
    return ctx.final_result;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);

    CliConfig cfg;
    cfg.target_dir = GetSelfDir();

    bool apply_flag = false;
    bool staged_flag = false;

    for (int i = 1; i < argc; ++i) {
        std::string a = detail::WideToUtf8(argv[i]);
        auto next_utf8 = [&](std::string& dst) -> bool {
            if (i + 1 >= argc) return false;
            dst = detail::WideToUtf8(argv[++i]);
            return true;
        };
        auto next_wide = [&](std::filesystem::path& dst) -> bool {
            if (i + 1 >= argc) return false;
            dst = std::filesystem::path(argv[++i]);
            return true;
        };

        if (a == "--help" || a == "-h") {
            PrintUsage();
            return 0;
        } else if (a == "--version") {
            std::cout << "TSDE-Updater " << kUpdaterVersion << "\n";
            return 0;
        } else if (a == "--target") {
            if (!next_wide(cfg.target_dir)) return static_cast<int>(StatusCode::InvalidArgs);
        } else if (a == "--feed") {
            if (!next_utf8(cfg.feed_url)) return static_cast<int>(StatusCode::InvalidArgs);
        } else if (a == "--manifest") {
            if (!next_utf8(cfg.manifest_url)) return static_cast<int>(StatusCode::InvalidArgs);
        } else if (a == "--apply") {
            apply_flag = true;
        } else if (a == "--staged") {
            staged_flag = true;
        } else if (a == "--verify-repair") {
            cfg.verify_repair = true;
        } else if (a == "--check-only") {
            cfg.check_only = true;
            cfg.silent = true;
        } else if (a == "--recover-only") {
            cfg.recover_only = true;
            cfg.silent = true;
        } else if (a == "--wait-pid") {
            std::string s;
            if (!next_utf8(s)) return static_cast<int>(StatusCode::InvalidArgs);
            cfg.wait_pid = static_cast<uint32_t>(std::stoul(s));
        } else if (a == "--wait-timeout-ms") {
            std::string s;
            if (!next_utf8(s)) return static_cast<int>(StatusCode::InvalidArgs);
            cfg.wait_timeout_ms = static_cast<uint32_t>(std::stoul(s));
        } else if (a == "--relaunch") {
            if (!next_wide(cfg.relaunch_exe)) return static_cast<int>(StatusCode::InvalidArgs);
        } else if (a == "--relaunch-arg") {
            std::string s;
            if (!next_utf8(s)) return static_cast<int>(StatusCode::InvalidArgs);
            cfg.relaunch_args_list.push_back(std::move(s));
        } else if (a == "--relaunch-args") {
            if (!next_utf8(cfg.relaunch_args_raw)) return static_cast<int>(StatusCode::InvalidArgs);
        } else if (a == "--silent" || a == "--headless") {
            cfg.silent = true;
            cfg.yes = true;
        } else if (a == "--yes" || a == "--non-interactive") {
            cfg.yes = true;
        } else if (a == "--progress-json") {
            cfg.progress_json = true;
            cfg.silent = true;
            cfg.yes = true;
        } else if (a == "--elevated") {
            cfg.elevated = true;
        } else if (a == "--allow-test-pubkey") {
            if (!next_utf8(cfg.verify_opts.allow_test_pubkey_hex)) return static_cast<int>(StatusCode::InvalidArgs);
        } else if (a == "--allow-test-key-id") {
            if (!next_utf8(cfg.verify_opts.allow_test_key_id)) return static_cast<int>(StatusCode::InvalidArgs);
        } else if (a == "--allow-insecure-http") {
            cfg.verify_opts.allow_insecure_http = true;
        } else if (a == "--force-overwrite-modified") {
            cfg.force_overwrite_modified = true;
        } else if (a == "--reg-root") {
            if (!next_utf8(cfg.reg_root_override)) return static_cast<int>(StatusCode::InvalidArgs);
        } else if (a == "--fault-inject") {
            if (!next_utf8(cfg.fault_inject)) return static_cast<int>(StatusCode::InvalidArgs);
        } else {
            std::cerr << "Unknown option: " << a << "\n";
            PrintUsage();
            return static_cast<int>(StatusCode::InvalidArgs);
        }
    }

    cfg.apply_staged = apply_flag && staged_flag;

    // Auto-check UAC elevation ONLY when interactive (not --silent, not --check-only, not --elevated).
    if (!cfg.silent && !cfg.check_only && !cfg.elevated) {
        InstallState probe_state;
        if (DetectInstallState(cfg.target_dir, nullptr, probe_state, cfg.reg_root_override).ok() &&
            RequiresElevationForTarget(cfg.target_dir, probe_state, cfg.reg_root_override) &&
            !IsCurrentProcessElevated()) {
            int elev_code = 0;
            TryElevateAndRelaunch(argc, argv, elev_code);
            return elev_code;
        }
    }

    Result res = Result::Ok();
    if (cfg.silent) {
        auto prog_cb = [&](const ProgressInfo& info) {
            if (cfg.progress_json) {
                EmitJsonProgress(info);
            } else if (!cfg.check_only) {
                std::cout << "[" << StageToString(info.stage) << "] " << info.detail << "\n";
            }
        };
        res = ExecuteWorkflow(cfg, prog_cb, nullptr, nullptr);
        if (!res.ok()) {
            std::cerr << "ERROR (" << static_cast<int>(res.code) << "): " << res.message << "\n";
            for (const auto& d : res.details) {
                std::cerr << "  - " << d << "\n";
            }
        } else if (!cfg.check_only && !res.message.empty()) {
            std::cout << "OK: " << res.message << "\n";
        }
    } else {
        res = RunWithNativeUi(cfg);
        if (res.code == StatusCode::ElevationRequired && !cfg.elevated && !IsCurrentProcessElevated()) {
            int elev_code = 0;
            TryElevateAndRelaunch(argc, argv, elev_code);
            return elev_code;
        }
    }

    if (res.code == StatusCode::Ok && !cfg.check_only && !cfg.recover_only) {
        RelaunchTargetExe(cfg);
    }

    return static_cast<int>(res.code);
}
