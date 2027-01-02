/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "perfmon.h"

#include "conquer.h"
#include "dbgprint.h"
#include "goptions.h"
#include "options.h"
#include "queue.h"
#include "renderjobs.h"
#include "video.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <ctime>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#include <shellapi.h>
#include <tlhelp32.h>

namespace PerfMon {

namespace {

using SteadyClock = std::chrono::steady_clock;

typedef HRESULT (WINAPI * SetThreadDescriptionFn)(HANDLE, PCWSTR);
typedef HRESULT (WINAPI * GetThreadDescriptionFn)(HANDLE, PWSTR *);

struct ThreadEntry
{
	HANDLE Handle = nullptr;
	std::string Name;
	PerfMonMath::ThreadGroup Group = PerfMonMath::ThreadGroup::DriverOther;
	uint64_t LastCpu100ns = 0;
	float CpuPct = 0.0f;
	float PeakCpuPct = 0.0f;
	bool Explicit = false;
	bool Seen = false;
};

struct CachedSimState
{
	int SimFrame = 0;
	double TargetTickMs = 0.0;
	float CpuBodyMs = 0.0f;
	float SimTotalMs = 0.0f;
	float SimAiMs = 0.0f;
	float AiHousesMs = 0.0f;
	float AiTeamsMs = 0.0f;
	float SimQueueMs = 0.0f;
	float RenderPrepMs = 0.0f;
	float TerrainPrepMs = 0.0f;
	float SpriteRecMs = 0.0f;
	float LightListsMs = 0.0f;
	float ShroudMs = 0.0f;
	float WeatherMs = 0.0f;
	float CombatFxMs = 0.0f;
	float HudMs = 0.0f;
	float RadarMs = 0.0f;
	float PresentMs = 0.0f;
	float HdUploadKb = 0.0f;
	float SheetUploadKb = 0.0f;
	int EntitiesTotal = 0;
	int InfantryCount = 0;
	int UnitCount = 0;
	int BuildingCount = 0;
	int AircraftCount = 0;
	int BulletCount = 0;
	int AnimCount = 0;
	int ParticleCount = 0;
	float SimTps = 0.0f;
	float TargetSimTps = 0.0f;
	std::string ScenarioName;
};

struct LogRequest
{
	std::string CsvPath;
	std::string JsonPath;
	std::string FileName;
	std::string Scenario;
	std::string Renderer;
	int ViewportW = 0;
	int ViewportH = 0;
	int LogicalCores = 1;
	uint64_t StartMs = 0;
	int SpikeThresholdMs = 50;
};

struct LogState
{
	std::mutex Mutex;
	std::condition_variable Wake;
	std::thread Worker;
	bool Running = false;
	bool StopRequested = false;
	bool HasSession = false;
	bool CloseSession = false;
	bool NotifyOnClose = false;
	LogRequest PendingOpen;
	std::vector<PerfMonMath::PresentSample> PendingSamples;
	uint64_t LastWakeMs = 0;
};

struct RuntimeState
{
	std::mutex Mutex;
	bool ActiveFlag = false;
	std::atomic<bool> LoggingAtomic{ false };
	std::atomic<bool> WantsGpuAtomic{ false };
	std::atomic<bool> WantsLiveProfAtomic{ false };
	std::atomic<uint32_t> MainTid{ 0 };
	std::atomic<uint32_t> RenderTid{ 0 };

	unsigned LogicalCores = 1;
	uint64_t FrameSeq = 0;
	bool HaveLastPresent = false;
	SteadyClock::time_point LastPresent;

	int SimTicksThisSec = 0;
	SteadyClock::time_point SimTpsWindowStart;
	bool HaveSimWindow = false;
	CachedSimState Sim;

	SteadyClock::time_point LastOsSample;
	SteadyClock::time_point LastThreadEnum;
	bool HaveOsSample = false;
	bool HaveThreadEnum = false;
	uint64_t LastProcCpu100ns = 0;
	uint64_t LastSysBusy100ns = 0;
	uint64_t LastSysTotal100ns = 0;
	float ProcCpuSysPct = 0.0f;
	float ProcCpuCoresPct = 0.0f;
	float SysCpuPct = 0.0f;
	float RamWsMb = 0.0f;
	float RamPrivMb = 0.0f;
	std::array<float, PerfMonMath::THREAD_GROUP_COUNT> GroupCpuPct = {};
	std::unordered_map<uint32_t, ThreadEntry> Threads;
	std::vector<ThreadSnapshotRow> TopThreads;

	int RenderJobsTotal = 0;
	int RenderJobsActive = 0;
	float RenderJobsPerFrame = 0.0f;
	float RenderJobsBusyMs = 0.0f;

	SteadyClock::time_point LastNetSample;
	bool HaveNetSample = false;
	bool NetActive = false;
	NetLatencySnapshot NetSnap;
	QueueNetPerfStats QueueStats = {};
	float NetPrevWorstRttMs = -1.0f;
	float NetJitterMs = 0.0f;
	float NetAvgRttMs = -1.0f;
	float NetWorstRttMs = -1.0f;
	float NetPeakRttMs = -1.0f;
	int NetMaxLossPct = 0;
	int NetTotalResends = 0;
	int NetInputDelayMs = -1;
	uint64_t PrevNetStallTotalMs = 0;
	PerfMonMath::RingBuffer<float, PerfMonMath::NET_HISTORY> NetRttHistory;
	PerfMonMath::RingBuffer<float, PerfMonMath::NET_HISTORY> NetDelayHistory;

	std::string RendererName;
	int ViewportW = 0;
	int ViewportH = 0;
	bool VSync = false;
	bool HdrActive = false;
	bool RenderThreadOn = false;
	int TargetRenderFps = 0;
	float MonitorOverheadMs = 0.0f;
	uint32_t LifetimeStutters = 0;
	bool InAutoLogMatch = false;

	PerfMonMath::PresentSample Latest;
	PerfMonMath::FrameStats Stats;
	PerfMonMath::RingBuffer<PerfMonMath::PresentSample, PerfMonMath::DISPLAY_HISTORY> History;
	PerfMonMath::RingBuffer<float, PerfMonMath::PERCENTILE_WINDOW> PercentileWindow;
	std::vector<float> ScratchIntervals;
	SteadyClock::time_point LastStatsCompute;
	bool HaveStatsCompute = false;

	bool Logging = false;
	bool CurrentLogIsAuto = false;
	uint64_t LogStartMs = 0;
	std::string LogFileName;
};

RuntimeState & State(void)
{
	static RuntimeState s;
	return(s);
}

LogState & Logger(void)
{
	static LogState l;
	return(l);
}


uint64_t Now_Ms(void) noexcept
{
	return(static_cast<uint64_t>(
		std::chrono::duration_cast<std::chrono::milliseconds>(SteadyClock::now().time_since_epoch()).count()));
}


uint64_t Filetime_To_U64(FILETIME const & ft) noexcept
{
	ULARGE_INTEGER u = {};
	u.LowPart = ft.dwLowDateTime;
	u.HighPart = ft.dwHighDateTime;
	return(u.QuadPart);
}


std::string Wide_To_Utf8(wchar_t const * text)
{
	if (text == nullptr || text[0] == L'\0') {
		return(std::string());
	}
	int const needed = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
	if (needed <= 1) {
		return(std::string());
	}
	std::string out(static_cast<std::size_t>(needed - 1), '\0');
	WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), needed, nullptr, nullptr);
	return(out);
}


std::string Read_Thread_Description(HANDLE handle)
{
	static GetThreadDescriptionFn const fn = []() {
		HMODULE const kernel = GetModuleHandleA("kernel32.dll");
		return(kernel != nullptr ? reinterpret_cast<GetThreadDescriptionFn>(GetProcAddress(kernel, "GetThreadDescription")) : nullptr);
	}();
	if (fn == nullptr || handle == nullptr) {
		return(std::string());
	}
	PWSTR desc = nullptr;
	std::string result;
	if (SUCCEEDED(fn(handle, &desc)) && desc != nullptr) {
		result = Wide_To_Utf8(desc);
		LocalFree(desc);
	}
	return(result);
}


std::string Exe_Dir(void)
{
	char exe[MAX_PATH] = {};
	GetModuleFileNameA(nullptr, exe, MAX_PATH);
	std::string dir(exe);
	std::size_t const cut = dir.find_last_of("\\/");
	return(cut == std::string::npos ? std::string() : dir.substr(0, cut + 1));
}


void Ensure_Logs_Dir(std::string const & logs_dir)
{
	std::string debug_dir = Exe_Dir() + "Debug";
	CreateDirectoryA(debug_dir.c_str(), nullptr);
	CreateDirectoryA(logs_dir.c_str(), nullptr);
}


std::string Make_Timestamp_Name(void)
{
	SYSTEMTIME st = {};
	GetLocalTime(&st);
	char buf[64];
	std::snprintf(buf, sizeof(buf), "perf_%04u%02u%02u_%02u%02u%02u",
		st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
	return(std::string(buf));
}


void Update_Flags_Locked(RuntimeState & s)
{
	int const mode = PerfMonMath::Clamp_Mode(PerfMonOptions.Mode);
	bool const logging = s.Logging;
	s.ActiveFlag = (mode > 0) || logging;
	s.LoggingAtomic.store(logging, std::memory_order_release);
	bool const rich = (mode >= static_cast<int>(PerfMonMath::Mode::Graphs)) || logging;
	s.WantsGpuAtomic.store(rich, std::memory_order_release);
	s.WantsLiveProfAtomic.store(rich, std::memory_order_release);
}


void Enumerate_Threads_Locked(RuntimeState & s)
{
	DWORD const my_pid = GetCurrentProcessId();
	DWORD const main_tid = s.MainTid.load(std::memory_order_relaxed);
	DWORD const render_tid = s.RenderTid.load(std::memory_order_relaxed);

	for (auto & [tid, entry] : s.Threads) {
		entry.Seen = false;
	}

	HANDLE const snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
	if (snap != INVALID_HANDLE_VALUE) {
		THREADENTRY32 te = {};
		te.dwSize = sizeof(te);
		if (Thread32First(snap, &te)) {
			do {
				if (te.dwSize >= FIELD_OFFSET(THREADENTRY32, th32OwnerProcessID) + sizeof(DWORD)
					&& te.th32OwnerProcessID == my_pid) {
					uint32_t const tid = static_cast<uint32_t>(te.th32ThreadID);
					auto it = s.Threads.find(tid);
					if (it == s.Threads.end()) {
						HANDLE const h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, te.th32ThreadID);
						if (h == nullptr) {
							continue;
						}
						ThreadEntry entry;
						entry.Handle = h;
						FILETIME c = {}, e = {}, k = {}, u = {};
						if (GetThreadTimes(h, &c, &e, &k, &u)) {
							entry.LastCpu100ns = Filetime_To_U64(k) + Filetime_To_U64(u);
						}
						entry.Name = Read_Thread_Description(h);
						bool const is_main = (tid == main_tid);
						bool const is_render = (tid == render_tid);
						if (entry.Name.empty()) {
							if (is_main) {
								entry.Name = "OpenTS Game";
							} else if (is_render) {
								entry.Name = "OpenTS Render";
							} else {
								char idbuf[32];
								std::snprintf(idbuf, sizeof(idbuf), "Thread %u", tid);
								entry.Name = idbuf;
							}
						}
						entry.Group = PerfMonMath::Classify_Thread_Name(entry.Name, is_main, is_render);
						entry.Seen = true;
						s.Threads.emplace(tid, std::move(entry));
					} else {
						it->second.Seen = true;
						if (!it->second.Explicit) {
							std::string desc = Read_Thread_Description(it->second.Handle);
							if (!desc.empty()) {
								it->second.Name = std::move(desc);
							}
							bool const is_main = (tid == main_tid);
							bool const is_render = (tid == render_tid);
							it->second.Group = PerfMonMath::Classify_Thread_Name(it->second.Name, is_main, is_render);
						}
					}
				}
				te.dwSize = sizeof(te);
			} while (Thread32Next(snap, &te));
		}
		CloseHandle(snap);
	}

	for (auto it = s.Threads.begin(); it != s.Threads.end();) {
		if (!it->second.Seen) {
			if (it->second.Handle != nullptr) {
				CloseHandle(it->second.Handle);
			}
			it = s.Threads.erase(it);
		} else {
			++it;
		}
	}
}


void Sample_Os_And_Threads_Locked(RuntimeState & s, SteadyClock::time_point now)
{
	if (!s.HaveOsSample) {
		SYSTEM_INFO si = {};
		GetSystemInfo(&si);
		s.LogicalCores = std::max(1u, static_cast<unsigned>(si.dwNumberOfProcessors));
		s.HaveOsSample = true;
		s.LastOsSample = now;
		s.LastThreadEnum = now;
		s.HaveThreadEnum = true;
		FILETIME pc = {}, pe = {}, pk = {}, pu = {};
		if (GetProcessTimes(GetCurrentProcess(), &pc, &pe, &pk, &pu)) {
			s.LastProcCpu100ns = Filetime_To_U64(pk) + Filetime_To_U64(pu);
		}
		FILETIME si_idle = {}, si_k = {}, si_u = {};
		if (GetSystemTimes(&si_idle, &si_k, &si_u)) {
			uint64_t const total = Filetime_To_U64(si_k) + Filetime_To_U64(si_u);
			uint64_t const idle = Filetime_To_U64(si_idle);
			s.LastSysTotal100ns = total;
			s.LastSysBusy100ns = total >= idle ? total - idle : 0;
		}
		Enumerate_Threads_Locked(s);
		return;
	}

	double const elapsed_ms = std::chrono::duration<double, std::milli>(now - s.LastOsSample).count();
	if (elapsed_ms < 250.0) {
		return;
	}
	uint64_t const delta_wall_100ns = static_cast<uint64_t>(std::max(1.0, elapsed_ms * 10000.0));
	s.LastOsSample = now;

	double const enum_ms = std::chrono::duration<double, std::milli>(now - s.LastThreadEnum).count();
	if (!s.HaveThreadEnum || enum_ms >= 1000.0) {
		Enumerate_Threads_Locked(s);
		s.LastThreadEnum = now;
		s.HaveThreadEnum = true;
	}

	FILETIME pc = {}, pe = {}, pk = {}, pu = {};
	if (GetProcessTimes(GetCurrentProcess(), &pc, &pe, &pk, &pu)) {
		uint64_t const cur = Filetime_To_U64(pk) + Filetime_To_U64(pu);
		uint64_t const delta = cur >= s.LastProcCpu100ns ? cur - s.LastProcCpu100ns : 0;
		s.LastProcCpu100ns = cur;
		s.ProcCpuSysPct = PerfMonMath::Compute_Thread_Cpu_Pct(delta, delta_wall_100ns, s.LogicalCores, true);
		s.ProcCpuCoresPct = PerfMonMath::Compute_Thread_Cpu_Pct(delta, delta_wall_100ns, s.LogicalCores, false);
	}

	FILETIME si_idle = {}, si_k = {}, si_u = {};
	if (GetSystemTimes(&si_idle, &si_k, &si_u)) {
		uint64_t const total = Filetime_To_U64(si_k) + Filetime_To_U64(si_u);
		uint64_t const idle = Filetime_To_U64(si_idle);
		uint64_t const busy = total >= idle ? total - idle : 0;
		uint64_t const dt = total >= s.LastSysTotal100ns ? total - s.LastSysTotal100ns : 0;
		uint64_t const db = busy >= s.LastSysBusy100ns ? busy - s.LastSysBusy100ns : 0;
		s.LastSysTotal100ns = total;
		s.LastSysBusy100ns = busy;
		if (dt > 0) {
			s.SysCpuPct = static_cast<float>(std::clamp(100.0 * static_cast<double>(db) / static_cast<double>(dt), 0.0, 100.0));
		}
	}

	PROCESS_MEMORY_COUNTERS_EX pmc = {};
	pmc.cb = sizeof(pmc);
	if (K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&pmc), sizeof(pmc))) {
		s.RamWsMb = static_cast<float>(static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0));
		s.RamPrivMb = static_cast<float>(static_cast<double>(pmc.PrivateUsage) / (1024.0 * 1024.0));
	}

	std::array<float, PerfMonMath::THREAD_GROUP_COUNT> groups = {};
	std::vector<ThreadSnapshotRow> rows;
	rows.reserve(s.Threads.size());
	for (auto & [tid, entry] : s.Threads) {
		FILETIME c = {}, e = {}, k = {}, u = {};
		if (entry.Handle != nullptr && GetThreadTimes(entry.Handle, &c, &e, &k, &u)) {
			uint64_t const cur = Filetime_To_U64(k) + Filetime_To_U64(u);
			uint64_t const delta = cur >= entry.LastCpu100ns ? cur - entry.LastCpu100ns : 0;
			entry.LastCpu100ns = cur;
			entry.CpuPct = PerfMonMath::Compute_Thread_Cpu_Pct(delta, delta_wall_100ns, s.LogicalCores, false);
			entry.PeakCpuPct = std::max(entry.PeakCpuPct, entry.CpuPct);
		}
		int const g = static_cast<int>(entry.Group);
		if (g >= 0 && g < PerfMonMath::THREAD_GROUP_COUNT && g != static_cast<int>(PerfMonMath::ThreadGroup::DriverOther)) {
			groups[g] += entry.CpuPct;
		}
		rows.push_back({ tid, entry.Name, entry.Group, entry.CpuPct, entry.PeakCpuPct });
	}
	groups[static_cast<int>(PerfMonMath::ThreadGroup::DriverOther)] =
		PerfMonMath::Compute_Driver_Other_Pct(s.ProcCpuCoresPct, groups);
	s.GroupCpuPct = groups;

	std::sort(rows.begin(), rows.end(), [](ThreadSnapshotRow const & a, ThreadSnapshotRow const & b) {
		if (a.CpuPct != b.CpuPct) {
			return(a.CpuPct > b.CpuPct);
		}
		return(a.PeakCpuPct > b.PeakCpuPct);
	});
	if (rows.size() > 16) {
		rows.resize(16);
	}
	s.TopThreads = std::move(rows);
}


void Log_Writer_Main(void)
{
	Name_Current_Thread(L"OpenTS PerfLog");
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);

	FILE * csv = nullptr;
	PerfMonMath::SessionSummary summary;
	std::string active_json_path;
	std::string active_file_name;
	std::vector<PerfMonMath::PresentSample> batch;
	batch.reserve(256);

	auto close_session = [&](void) {
		if (csv != nullptr) {
			std::fflush(csv);
			std::fclose(csv);
			csv = nullptr;
		}
		if (!active_json_path.empty()) {
			std::string const json = PerfMonMath::Format_Summary_Json(summary);
			FILE * jf = std::fopen(active_json_path.c_str(), "wb");
			if (jf != nullptr) {
				std::fwrite(json.data(), 1, json.size(), jf);
				std::fclose(jf);
			}
			DebugString("PerfMon: saved %s (%llu frames)\n", active_file_name.c_str(),
				static_cast<unsigned long long>(summary.Frames));
			active_json_path.clear();
			active_file_name.clear();
		}
	};

	LogState & log = Logger();
	for (;;) {
		bool do_open = false;
		bool do_close = false;
		bool stop = false;
		LogRequest req;
		{
			std::unique_lock<std::mutex> lock(log.Mutex);
			log.Wake.wait_for(lock, std::chrono::milliseconds(250), [&] {
				return(log.StopRequested || log.HasSession || log.CloseSession || !log.PendingSamples.empty());
			});
			if (log.CloseSession) {
				do_close = true;
				log.CloseSession = false;
			}
			if (log.HasSession) {
				do_open = true;
				req = log.PendingOpen;
				log.HasSession = false;
			}
			if (!log.PendingSamples.empty()) {
				batch.swap(log.PendingSamples);
			}
			stop = log.StopRequested;
		}

		if (do_open) {
			close_session();
			Ensure_Logs_Dir(Logs_Folder_Path());
			csv = std::fopen(req.CsvPath.c_str(), "wb");
			if (csv != nullptr) {
				char const * hdr = PerfMonMath::Csv_Header();
				std::fwrite(hdr, 1, std::strlen(hdr), csv);
				std::fputc('\n', csv);
				active_json_path = req.JsonPath;
				active_file_name = req.FileName;
				summary.Reset(req.Scenario, req.Renderer, req.ViewportW, req.ViewportH,
					req.LogicalCores, req.StartMs, req.SpikeThresholdMs);
				DebugString("PerfMon: logging started -> %s\n", req.CsvPath.c_str());
			} else {
				DebugString("PerfMon: failed to open %s\n", req.CsvPath.c_str());
			}
		}

		if (!batch.empty()) {
			if (csv != nullptr) {
				for (PerfMonMath::PresentSample const & sample : batch) {
					std::string const row = PerfMonMath::Format_Csv_Row(sample);
					std::fwrite(row.data(), 1, row.size(), csv);
					std::fputc('\n', csv);
					summary.Add(sample);
				}
				std::fflush(csv);
			}
			batch.clear();
		}

		if (do_close || stop) {
			close_session();
		}

		if (stop) {
			return;
		}
	}
}


void Ensure_Log_Thread_Started(void)
{
	LogState & log = Logger();
	std::lock_guard<std::mutex> lock(log.Mutex);
	if (!log.Running) {
		log.StopRequested = false;
		log.Running = true;
		log.Worker = std::thread(Log_Writer_Main);
	}
}


void Start_Logging_Locked(RuntimeState & s, bool is_auto, char const * scenario_override)
{
	if (s.Logging) {
		return;
	}
	std::string const dir = Logs_Folder_Path();
	std::string const stem = Make_Timestamp_Name();
	LogRequest req;
	req.FileName = stem + ".csv";
	req.CsvPath = dir + req.FileName;
	req.JsonPath = dir + stem + "_summary.json";
	req.Scenario = (scenario_override != nullptr && scenario_override[0] != '\0') ? scenario_override : s.Sim.ScenarioName;
	req.Renderer = s.RendererName;
	req.ViewportW = s.ViewportW;
	req.ViewportH = s.ViewportH;
	req.LogicalCores = static_cast<int>(std::max(1u, s.LogicalCores));
	req.StartMs = Now_Ms();
	req.SpikeThresholdMs = PerfMonMath::Clamp_Spike_Threshold(PerfMonOptions.SpikeThresholdMs);

	s.Logging = true;
	s.CurrentLogIsAuto = is_auto;
	s.LogStartMs = req.StartMs;
	s.LogFileName = req.FileName;
	Update_Flags_Locked(s);

	Ensure_Log_Thread_Started();
	LogState & log = Logger();
	{
		std::lock_guard<std::mutex> lock(log.Mutex);
		log.PendingOpen = std::move(req);
		log.HasSession = true;
		log.CloseSession = false;
	}
	log.Wake.notify_one();
}


void Stop_Logging_Locked(RuntimeState & s, bool notify)
{
	if (!s.Logging) {
		return;
	}
	s.Logging = false;
	s.CurrentLogIsAuto = false;
	Update_Flags_Locked(s);

	LogState & log = Logger();
	{
		std::lock_guard<std::mutex> lock(log.Mutex);
		log.CloseSession = true;
		log.NotifyOnClose = notify;
	}
	log.Wake.notify_one();
}

}	// namespace


void Name_Current_Thread(wchar_t const * name)
{
	if (name == nullptr) {
		return;
	}
	static SetThreadDescriptionFn const fn = []() {
		HMODULE const kernel = GetModuleHandleA("kernel32.dll");
		return(kernel != nullptr ? reinterpret_cast<SetThreadDescriptionFn>(GetProcAddress(kernel, "SetThreadDescription")) : nullptr);
	}();
	if (fn != nullptr) {
		fn(GetCurrentThread(), name);
	}
}


void Register_Main_Thread(void)
{
	uint32_t const tid = static_cast<uint32_t>(GetCurrentThreadId());
	Name_Current_Thread(L"OpenTS Game");
	RuntimeState & s = State();
	uint32_t expected = 0;
	if (s.MainTid.compare_exchange_strong(expected, tid, std::memory_order_relaxed)) {
		Register_Thread(tid, "OpenTS Game", PerfMonMath::ThreadGroup::GameMain);
	}
}


void Register_Render_Thread(void)
{
	DWORD const tid = GetCurrentThreadId();
	Name_Current_Thread(L"OpenTS Render");
	RuntimeState & s = State();
	s.RenderTid.store(tid, std::memory_order_relaxed);
	Register_Thread(static_cast<uint32_t>(tid), "OpenTS Render", PerfMonMath::ThreadGroup::Render);
}


void Register_Thread(uint32_t tid, char const * name, PerfMonMath::ThreadGroup group)
{
	if (tid == 0) {
		return;
	}
	RuntimeState & s = State();
	std::lock_guard<std::mutex> lock(s.Mutex);
	auto it = s.Threads.find(tid);
	if (it == s.Threads.end()) {
		HANDLE const h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, tid);
		if (h == nullptr) {
			return;
		}
		ThreadEntry entry;
		entry.Handle = h;
		FILETIME c = {}, e = {}, k = {}, u = {};
		if (GetThreadTimes(h, &c, &e, &k, &u)) {
			entry.LastCpu100ns = Filetime_To_U64(k) + Filetime_To_U64(u);
		}
		entry.Name = (name != nullptr) ? name : "";
		entry.Group = group;
		entry.Explicit = true;
		entry.Seen = true;
		s.Threads.emplace(tid, std::move(entry));
	} else {
		if (name != nullptr && name[0] != '\0') {
			it->second.Name = name;
		}
		it->second.Group = group;
		it->second.Explicit = true;
		it->second.Seen = true;
	}
}


bool Is_Active(void)
{
	return(PerfMonMath::Clamp_Mode(PerfMonOptions.Mode) > 0 || State().LoggingAtomic.load(std::memory_order_acquire));
}


bool Is_Logging(void)
{
	return(State().LoggingAtomic.load(std::memory_order_acquire));
}


bool Wants_Gpu_Profiler(void)
{
	return(State().WantsGpuAtomic.load(std::memory_order_acquire));
}


bool Wants_Live_Stage_Prof(void)
{
	return(State().WantsLiveProfAtomic.load(std::memory_order_acquire));
}


std::string Logs_Folder_Path(void)
{
	return(Exe_Dir() + "Debug\\PerfLogs\\");
}


bool Open_Logs_Folder(void)
{
	std::string const path = Logs_Folder_Path();
	Ensure_Logs_Dir(path);
	HINSTANCE const res = ShellExecuteA(nullptr, "open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	return(reinterpret_cast<intptr_t>(res) > 32);
}


void Apply_Options(void)
{
	PerfMonOptions.Mode = PerfMonMath::Clamp_Mode(PerfMonOptions.Mode);
	PerfMonOptions.Corner = PerfMonMath::Clamp_Corner(PerfMonOptions.Corner);
	PerfMonOptions.Opacity = PerfMonMath::Clamp_Opacity(PerfMonOptions.Opacity);
	PerfMonOptions.Scale = PerfMonMath::Clamp_Scale(PerfMonOptions.Scale);
	PerfMonOptions.SpikeThresholdMs = PerfMonMath::Clamp_Spike_Threshold(PerfMonOptions.SpikeThresholdMs);

	{
		RuntimeState & s = State();
		std::lock_guard<std::mutex> lock(s.Mutex);
		Update_Flags_Locked(s);
	}
	FrameProf::Set_Live(Wants_Live_Stage_Prof());
	Video_Refresh_Gpu_Profiler();
}


void Cycle_Mode(void)
{
	PerfMonOptions.Mode = (PerfMonMath::Clamp_Mode(PerfMonOptions.Mode) + 1) % static_cast<int>(PerfMonMath::Mode::Count);
	Apply_Options();
}


bool Toggle_Logging(void)
{
	bool started = false;
	std::string saved_name;
	{
		RuntimeState & s = State();
		std::lock_guard<std::mutex> lock(s.Mutex);
		if (s.Logging) {
			saved_name = s.LogFileName;
			Stop_Logging_Locked(s, false);
			started = false;
		} else {
			Start_Logging_Locked(s, false, nullptr);
			started = true;
		}
	}
	FrameProf::Set_Live(Wants_Live_Stage_Prof());
	Video_Refresh_Gpu_Profiler();
	if (started) {
		PerfMon_Show_Toast("Perf logging started");
	} else if (!saved_name.empty()) {
		std::string const toast = "Perf log saved: " + saved_name;
		PerfMon_Show_Toast(toast.c_str());
	}
	return(started);
}


void On_Match_Start(char const * scenario_name)
{
	{
		RuntimeState & s = State();
		std::lock_guard<std::mutex> lock(s.Mutex);
		s.InAutoLogMatch = true;
		s.History.Clear();
		s.PercentileWindow.Clear();
		s.HaveLastPresent = false;
		s.LifetimeStutters = 0;
		if (scenario_name != nullptr) {
			s.Sim.ScenarioName = scenario_name;
		}
		if (PerfMonOptions.AutoLog && !s.Logging) {
			Start_Logging_Locked(s, true, scenario_name);
		}
	}
	FrameProf::Set_Live(Wants_Live_Stage_Prof());
	Video_Refresh_Gpu_Profiler();
}


void On_Match_End(void)
{
	std::string saved_name;
	{
		RuntimeState & s = State();
		std::lock_guard<std::mutex> lock(s.Mutex);
		s.InAutoLogMatch = false;
		if (s.Logging && s.CurrentLogIsAuto) {
			saved_name = s.LogFileName;
			Stop_Logging_Locked(s, false);
		}
	}
	FrameProf::Set_Live(Wants_Live_Stage_Prof());
	Video_Refresh_Gpu_Profiler();
	if (!saved_name.empty()) {
		std::string const toast = "Perf log saved: " + saved_name;
		PerfMon_Show_Toast(toast.c_str());
	}
}


void On_Sim_Tick(SimTickInput const & input)
{
	if (!Is_Active()) {
		return;
	}
	SteadyClock::time_point const now = SteadyClock::now();
	RuntimeState & s = State();
	std::lock_guard<std::mutex> lock(s.Mutex);

	if (!s.HaveSimWindow) {
		s.HaveSimWindow = true;
		s.SimTpsWindowStart = now;
		s.SimTicksThisSec = 0;
	}
	++s.SimTicksThisSec;
	double const dt = std::chrono::duration<double>(now - s.SimTpsWindowStart).count();
	if (dt >= 0.5) {
		s.Sim.SimTps = static_cast<float>(static_cast<double>(s.SimTicksThisSec) / dt);
		s.SimTicksThisSec = 0;
		s.SimTpsWindowStart = now;
	}

	s.Sim.SimFrame = input.SimFrame;
	s.Sim.TargetTickMs = input.TargetTickMs;
	s.Sim.TargetSimTps = (input.TargetTickMs > 0.0) ? static_cast<float>(1000.0 / input.TargetTickMs) : 0.0f;
	s.Sim.InfantryCount = input.InfantryCount;
	s.Sim.UnitCount = input.UnitCount;
	s.Sim.BuildingCount = input.BuildingCount;
	s.Sim.AircraftCount = input.AircraftCount;
	s.Sim.BulletCount = input.BulletCount;
	s.Sim.AnimCount = input.AnimCount;
	s.Sim.ParticleCount = input.ParticleCount;
	s.Sim.EntitiesTotal = input.EntitiesTotal;
	if (input.ScenarioName != nullptr && input.ScenarioName[0] != '\0') {
		s.Sim.ScenarioName = input.ScenarioName;
	}

	if (input.StageCur != nullptr) {
		auto const & c = *input.StageCur;
		s.Sim.CpuBodyMs = static_cast<float>(c[FrameProf::S_Body]);
		s.Sim.SimTotalMs = static_cast<float>(c[FrameProf::S_Sim_Total]);
		s.Sim.SimAiMs = static_cast<float>(c[FrameProf::S_Sim_Ai]);
		s.Sim.AiHousesMs = static_cast<float>(c[FrameProf::S_Ai_Houses]);
		s.Sim.AiTeamsMs = static_cast<float>(c[FrameProf::S_Ai_Teams]);
		s.Sim.SimQueueMs = static_cast<float>(c[FrameProf::S_Sim_Queue]);
		s.Sim.RenderPrepMs = static_cast<float>(c[FrameProf::S_Bg_Scans] + c[FrameProf::S_Terrain_Prep] + c[FrameProf::S_Sprite_Rec]);
		s.Sim.TerrainPrepMs = static_cast<float>(c[FrameProf::S_Terrain_Prep]);
		s.Sim.SpriteRecMs = static_cast<float>(c[FrameProf::S_Sprite_Rec]);
		s.Sim.LightListsMs = static_cast<float>(c[FrameProf::S_Light_Lists]);
		s.Sim.ShroudMs = static_cast<float>(c[FrameProf::S_Shroud]);
		s.Sim.WeatherMs = static_cast<float>(c[FrameProf::S_Weather]);
		s.Sim.CombatFxMs = static_cast<float>(c[FrameProf::S_Combat_Fx]);
		s.Sim.HudMs = static_cast<float>(c[FrameProf::S_Hud]);
		s.Sim.RadarMs = static_cast<float>(c[FrameProf::S_Radar]);
		s.Sim.PresentMs = static_cast<float>(c[FrameProf::S_Present]);
		s.Sim.HdUploadKb = static_cast<float>(c[FrameProf::S_V_Hd_Kb]);
		s.Sim.SheetUploadKb = static_cast<float>(c[FrameProf::S_V_Sheet_Kb]);
	}
}


void On_Present_Frame(PresentInput const & input)
{
	if (!Is_Active()) {
		State().HaveLastPresent = false;
		return;
	}

	SteadyClock::time_point const now = SteadyClock::now();
	uint64_t const now_ms = Now_Ms();
	RenderJobs::Stats job_stats;
	RenderJobs::Take_Stats(job_stats);

	bool enqueue_log = false;
	PerfMonMath::PresentSample sample;
	{
		RuntimeState & s = State();
		std::lock_guard<std::mutex> lock(s.Mutex);

		float interval_ms = 0.0f;
		if (s.HaveLastPresent) {
			interval_ms = static_cast<float>(std::chrono::duration<double, std::milli>(now - s.LastPresent).count());
		}
		s.LastPresent = now;
		s.HaveLastPresent = true;
		++s.FrameSeq;

		s.RendererName = (input.RendererName != nullptr) ? input.RendererName : "";
		s.ViewportW = input.ViewportW;
		s.ViewportH = input.ViewportH;
		s.VSync = input.VSync;
		s.HdrActive = input.HdrActive;
		s.RenderThreadOn = input.RenderThreadOn;
		int const effective_target_fps = (input.TargetRenderFps >= 0) ? input.TargetRenderFps : Options.RenderFPS;
		s.TargetRenderFps = effective_target_fps;

		s.RenderJobsTotal = job_stats.TotalWorkers;
		s.RenderJobsActive = job_stats.ActiveWorkers;
		s.RenderJobsPerFrame = static_cast<float>(job_stats.Jobs);
		s.RenderJobsBusyMs = static_cast<float>(job_stats.BusyMs);

		Sample_Os_And_Threads_Locked(s, now);

		if (!s.HaveNetSample || std::chrono::duration<double, std::milli>(now - s.LastNetSample).count() >= 250.0) {
			s.LastNetSample = now;
			s.HaveNetSample = true;
			Net_Latency_Snapshot(s.NetSnap);
			Queue_Get_Net_Perf_Stats(s.QueueStats);
			s.NetActive = s.NetSnap.Active;

			std::vector<PerfMonMath::NetPeerInput> peers;
			peers.reserve(s.NetSnap.Peers.size());
			for (NetLatencyPeerSnapshot const & p : s.NetSnap.Peers) {
				PerfMonMath::NetPeerInput pi;
				pi.HasSample = p.HasSample;
				pi.AvgMs = static_cast<float>(p.AvgMs);
				pi.LiveMs = static_cast<float>(p.LiveMs);
				pi.PeakMs = static_cast<float>(p.PeakMs);
				pi.LossPct = p.LossPct;
				pi.RecentResends = p.RecentResends;
				peers.push_back(pi);
			}
			PerfMonMath::NetAggSnapshot const agg = PerfMonMath::Aggregate_Net_Snapshot(
				peers, s.NetPrevWorstRttMs, s.NetJitterMs, s.NetSnap.MaxAhead, s.NetSnap.DesiredFrameRate);
			s.NetPrevWorstRttMs = agg.WorstRttMs;
			s.NetAvgRttMs = agg.AvgRttMs;
			s.NetWorstRttMs = agg.WorstRttMs;
			s.NetPeakRttMs = agg.PeakRttMs;
			s.NetJitterMs = agg.JitterMs;
			s.NetMaxLossPct = agg.MaxLossPct;
			s.NetTotalResends = agg.TotalResends;
			s.NetInputDelayMs = agg.InputDelayMs;

			if (s.NetActive) {
				s.NetRttHistory.Push(agg.WorstRttMs >= 0.0f ? agg.WorstRttMs : 0.0f);
				s.NetDelayHistory.Push(agg.InputDelayMs >= 0 ? static_cast<float>(agg.InputDelayMs) : 0.0f);
			}
		}

		float const stall_delta_ms = s.QueueStats.TotalStallMs >= s.PrevNetStallTotalMs
			? static_cast<float>(s.QueueStats.TotalStallMs - s.PrevNetStallTotalMs)
			: 0.0f;
		s.PrevNetStallTotalMs = s.QueueStats.TotalStallMs;

		sample.TimestampMs = now_ms;
		sample.FrameSeq = s.FrameSeq;
		sample.SimFrame = s.Sim.SimFrame;
		sample.IntervalMs = interval_ms;
		sample.CpuBodyMs = s.Sim.CpuBodyMs;
		sample.SimTotalMs = s.Sim.SimTotalMs;
		sample.SimAiMs = s.Sim.SimAiMs;
		sample.AiHousesMs = s.Sim.AiHousesMs;
		sample.AiTeamsMs = s.Sim.AiTeamsMs;
		sample.SimQueueMs = s.Sim.SimQueueMs;
		sample.RenderPrepMs = s.Sim.RenderPrepMs;
		sample.TerrainPrepMs = s.Sim.TerrainPrepMs;
		sample.SpriteRecMs = s.Sim.SpriteRecMs;
		sample.LightListsMs = s.Sim.LightListsMs;
		sample.ShroudMs = s.Sim.ShroudMs;
		sample.WeatherMs = s.Sim.WeatherMs;
		sample.CombatFxMs = s.Sim.CombatFxMs;
		sample.HudMs = s.Sim.HudMs;
		sample.RadarMs = s.Sim.RadarMs;
		sample.PresentMs = s.Sim.PresentMs;
		sample.ApiWaitMs = static_cast<float>(input.ApiWaitMs);
		sample.RtBusyMs = static_cast<float>(input.RtBusyMs);
		sample.RtCycleMs = static_cast<float>(input.RtCycleMs);
		sample.GpuMs = static_cast<float>(input.GpuMs);
		sample.GvWorldMs = static_cast<float>(input.GvWorldMs);
		sample.GvObjectsMs = static_cast<float>(input.GvObjectsMs);
		sample.GvLightMs = static_cast<float>(input.GvLightMs);
		sample.GvMaterialMs = static_cast<float>(input.GvMaterialMs);
		sample.GvWavesMs = static_cast<float>(input.GvWavesMs);
		sample.GvShowMs = static_cast<float>(input.GvShowMs);
		sample.GvHazeMs = static_cast<float>(input.GvHazeMs);
		sample.GvPostMs = static_cast<float>(input.GvPostMs);
		sample.GvHdrMs = static_cast<float>(input.GvHdrMs);
		sample.GvOverlaysMs = static_cast<float>(input.GvOverlaysMs);
		sample.GvOtherMs = static_cast<float>(input.GvOtherMs);
		sample.WaitRenderMs = static_cast<float>(input.WaitRenderMs);
		sample.WaitSubmitMs = static_cast<float>(input.WaitSubmitMs);
		sample.PsoMs = static_cast<float>(input.PsoMs);
		sample.PsosMade = input.PsosMade;
		sample.PsosNew = input.PsosNew;
		sample.DrawCalls = input.DrawCalls;
		sample.ComputeCalls = input.ComputeCalls;
		sample.BlitCalls = input.BlitCalls;
		sample.Triangles = input.Triangles;
		sample.TransientVbKb = input.TransientVbKb;
		sample.TransientIbKb = input.TransientIbKb;
		sample.HdUploadKb = s.Sim.HdUploadKb;
		sample.SheetUploadKb = s.Sim.SheetUploadKb;
		sample.MaxGpuLatency = input.MaxGpuLatency;

		int64_t const vram_used = input.GpuMemoryUsedBytes >= 0 ? input.GpuMemoryUsedBytes : MemStats::Card_Used.load(std::memory_order_relaxed);
		int64_t const vram_budget = input.GpuMemoryMaxBytes >= 0 ? input.GpuMemoryMaxBytes : MemStats::Card_Budget.load(std::memory_order_relaxed);
		sample.VramUsedMb = static_cast<float>(static_cast<double>(vram_used) / (1024.0 * 1024.0));
		sample.VramBudgetMb = static_cast<float>(static_cast<double>(vram_budget) / (1024.0 * 1024.0));
		sample.RamWsMb = s.RamWsMb;
		sample.RamPrivMb = s.RamPrivMb;
		sample.ProcCpuPct = s.ProcCpuSysPct;
		sample.SysCpuPct = s.SysCpuPct;
		sample.GroupCpuPct = s.GroupCpuPct;
		sample.RenderJobsActive = s.RenderJobsActive;
		sample.RenderJobsPerFrame = s.RenderJobsPerFrame;
		sample.SimTps = s.Sim.SimTps;
		sample.NetRttMs = s.NetActive ? s.NetWorstRttMs : -1.0f;
		sample.NetRttPeakMs = s.NetActive ? s.NetPeakRttMs : -1.0f;
		sample.NetJitterMs = s.NetActive ? s.NetJitterMs : 0.0f;
		sample.NetLossPct = s.NetActive ? s.NetMaxLossPct : 0;
		sample.NetResends = s.NetActive ? s.NetTotalResends : 0;
		sample.NetMaxAhead = s.NetActive ? s.NetSnap.MaxAhead : 0;
		sample.NetInputDelayMs = s.NetActive ? s.NetInputDelayMs : -1;
		sample.NetStallMs = stall_delta_ms;
		sample.NetStallsTotal = s.QueueStats.StallCount;
		sample.Zoom = input.Zoom;
		sample.EntitiesTotal = s.Sim.EntitiesTotal;
		sample.MonitorOverheadMs = s.MonitorOverheadMs;

		float const target_frame_ms = (effective_target_fps > 0)
			? (1000.0f / static_cast<float>(effective_target_fps))
			: (input.VSync ? 16.667f : 0.0f);
		float const cpu_main_work_ms = std::max(0.0f, sample.CpuBodyMs - sample.ApiWaitMs);
		sample.BottleneckState = PerfMonMath::Classify_Bottleneck(
			sample.IntervalMs,
			cpu_main_work_ms,
			sample.RtBusyMs,
			sample.GpuMs,
			sample.NetStallMs,
			stall_delta_ms > 0.0f,
			input.VSync || effective_target_fps > 0,
			target_frame_ms);

		s.Latest = sample;
		if (interval_ms > 0.0f) {
			s.History.Push(sample);
			s.PercentileWindow.Push(interval_ms);
			float const spike_th = PerfMonMath::Effective_Spike_Threshold(
				s.Stats.P50Ms > 0.0f ? s.Stats.P50Ms : interval_ms,
				PerfMonOptions.SpikeThresholdMs);
			if (spike_th > 0.0f && interval_ms > spike_th) {
				++s.LifetimeStutters;
			}
		}

		if (!s.HaveStatsCompute || std::chrono::duration<double, std::milli>(now - s.LastStatsCompute).count() >= 100.0) {
			s.LastStatsCompute = now;
			s.HaveStatsCompute = true;
			s.ScratchIntervals.clear();
			s.ScratchIntervals.reserve(s.PercentileWindow.Size());
			for (std::size_t i = 0; i < s.PercentileWindow.Size(); ++i) {
				s.ScratchIntervals.push_back(s.PercentileWindow.At_Chronological(i));
			}
			s.Stats = PerfMonMath::Compute_Frame_Stats(s.ScratchIntervals, PerfMonOptions.SpikeThresholdMs);
		}

		enqueue_log = s.Logging;
	}

	if (enqueue_log) {
		LogState & log = Logger();
		bool notify = false;
		{
			std::lock_guard<std::mutex> lock(log.Mutex);
			log.PendingSamples.push_back(sample);
			if (log.PendingSamples.size() >= 32 || (now_ms >= log.LastWakeMs && now_ms - log.LastWakeMs >= 250)) {
				log.LastWakeMs = now_ms;
				notify = true;
			}
		}
		if (notify) {
			log.Wake.notify_one();
		}
	}
}


void Set_Overlay_Overhead_Ms(float ms)
{
	RuntimeState & s = State();
	std::lock_guard<std::mutex> lock(s.Mutex);
	s.MonitorOverheadMs = ms;
}


void Get_Display_Snapshot(DisplaySnapshot & out)
{
	RuntimeState & s = State();
	std::lock_guard<std::mutex> lock(s.Mutex);
	out.Active = s.ActiveFlag;
	out.Logging = s.Logging;
	uint64_t const now_ms = Now_Ms();
	out.LogElapsedMs = (s.Logging && now_ms >= s.LogStartMs) ? (now_ms - s.LogStartMs) : 0;
	out.LogFilename = s.LogFileName;
	out.RendererName = s.RendererName;
	out.ViewportW = s.ViewportW;
	out.ViewportH = s.ViewportH;
	out.VSync = s.VSync;
	out.HdrActive = s.HdrActive;
	out.RenderThreadOn = s.RenderThreadOn;
	out.TargetRenderFps = s.TargetRenderFps;
	out.LogicalCores = s.LogicalCores;
	out.RenderJobsTotal = s.RenderJobsTotal;
	out.RenderJobsActive = s.RenderJobsActive;
	out.RenderJobsPerFrame = s.RenderJobsPerFrame;
	out.RenderJobsBusyMs = s.RenderJobsBusyMs;
	out.SimTps = s.Sim.SimTps;
	out.TargetSimTps = s.Sim.TargetSimTps;
	out.MonitorOverheadMs = s.MonitorOverheadMs;
	out.LifetimeStutters = s.LifetimeStutters;
	out.NetActive = s.NetActive;
	out.Net = s.NetSnap;
	out.NetStallsTotal = s.QueueStats.StallCount;
	out.NetStallTotalMs = s.QueueStats.TotalStallMs;
	out.NetLastStallMs = s.QueueStats.LastStallMs;
	out.NetPacketDrops = s.QueueStats.TotalPacketDrops;
	out.InfantryCount = s.Sim.InfantryCount;
	out.UnitCount = s.Sim.UnitCount;
	out.BuildingCount = s.Sim.BuildingCount;
	out.AircraftCount = s.Sim.AircraftCount;
	out.BulletCount = s.Sim.BulletCount;
	out.AnimCount = s.Sim.AnimCount;
	out.ParticleCount = s.Sim.ParticleCount;
	out.EntitiesTotal = s.Sim.EntitiesTotal;
	out.ProcCpuSysPct = s.ProcCpuSysPct;
	out.ProcCpuCoresPct = s.ProcCpuCoresPct;
	out.SysCpuPct = s.SysCpuPct;
	out.GroupCpuPct = s.GroupCpuPct;
	out.TopThreads = s.TopThreads;
	for (int k = 0; k < MemStats::KINDS; ++k) {
		out.MemCardBytes[k] = MemStats::Card[k].load(std::memory_order_relaxed);
		out.MemRamBytes[k] = MemStats::Ram[k].load(std::memory_order_relaxed);
	}
	out.Latest = s.Latest;
	out.Stats = s.Stats;
	out.History = s.History;
	out.NetRttHistory = s.NetRttHistory;
	out.NetDelayHistory = s.NetDelayHistory;
}


void Shutdown(void)
{
	{
		RuntimeState & s = State();
		std::lock_guard<std::mutex> lock(s.Mutex);
		if (s.Logging) {
			Stop_Logging_Locked(s, false);
		}
		for (auto & [tid, entry] : s.Threads) {
			if (entry.Handle != nullptr) {
				CloseHandle(entry.Handle);
			}
		}
		s.Threads.clear();
		s.HaveOsSample = false;
		s.HaveThreadEnum = false;
	}

	std::thread to_join;
	{
		LogState & log = Logger();
		std::lock_guard<std::mutex> lock(log.Mutex);
		if (log.Running) {
			log.StopRequested = true;
			log.Running = false;
			to_join = std::move(log.Worker);
		}
	}
	if (to_join.joinable()) {
		Logger().Wake.notify_all();
		to_join.join();
	}
}

}	// namespace PerfMon
