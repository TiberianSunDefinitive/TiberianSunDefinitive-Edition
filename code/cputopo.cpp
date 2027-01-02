/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "cputopo.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <mutex>
#include <thread>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif


namespace CpuTopo {

namespace {

struct Cluster {
	uint8_t EfficiencyClass = 0;
	int32_t L3Id = -1;
	uint64_t L3Bytes = 0;
	int PhysicalCores = 0;
	int LogicalThreads = 0;
	int FirstCoreIndex = 0;
	std::vector<uint32_t> CpuSetIds;
};


int Popcount64(uint64_t value)
{
	int count = 0;
	while (value != 0u) {
		value &= (value - 1u);
		count++;
	}
	return(count);
}


bool Better_Primary(Cluster const & a, Cluster const & b)
{
	if (a.EfficiencyClass != b.EfficiencyClass) {
		return(a.EfficiencyClass > b.EfficiencyClass);
	}
	if (a.L3Bytes != b.L3Bytes) {
		return(a.L3Bytes > b.L3Bytes);
	}
	if (a.PhysicalCores != b.PhysicalCores) {
		return(a.PhysicalCores > b.PhysicalCores);
	}
	return(a.FirstCoreIndex < b.FirstCoreIndex);
}


void Fill_Sizing(Plan & plan)
{
	int const p_phys = std::max(1, plan.PrimaryPhysicalCores);
	int const p_log = std::max(p_phys, plan.PrimaryLogicalThreads);
	int const total_phys = std::max(1, plan.TotalPhysicalCores);
	bool const primary_smt = (p_log > p_phys);

	if (total_phys <= 3) {
		plan.RenderJobsWorkers = 0;
	} else if (plan.HasBackgroundCluster) {
		if (p_phys < 4) {
			// Mobile hybrid guardrail (e.g. 2P+8E): unpinned, capped to min(P_phys, 2).
			plan.RenderJobsWorkers = std::min(p_phys, 2);
		} else if (p_phys >= 12) {
			plan.RenderJobsWorkers = std::clamp(p_phys - 2, 6, 8);
		} else {
			plan.RenderJobsWorkers = std::clamp(p_phys - 2, 1, 6);
		}
	} else {
		if (p_phys <= 3) {
			plan.RenderJobsWorkers = 0;
		} else if (!primary_smt) {
			// Uniform no-SMT CPUs reserve one extra physical core for OS, audio, and DWM.
			if (p_phys >= 12) {
				plan.RenderJobsWorkers = std::clamp(p_phys - 3, 6, 8);
			} else {
				plan.RenderJobsWorkers = std::clamp(p_phys - 3, 1, 6);
			}
		} else {
			if (p_phys >= 12) {
				plan.RenderJobsWorkers = std::clamp(p_phys - 2, 6, 8);
			} else {
				plan.RenderJobsWorkers = std::clamp(p_phys - 2, 1, 6);
			}
		}
	}

	if (plan.HasBackgroundCluster) {
		int const b_phys = std::max(1, plan.BackgroundPhysicalCores);
		plan.FastBgPlay = std::max(1, std::min(b_phys, std::clamp(b_phys / 2, 2, 4)));
		plan.HeavyCpuPlay = std::max(1, std::min(b_phys, std::clamp(b_phys / 4, 1, 2)));
		int const load_cap = std::clamp(total_phys - 2, 4, 8);
		plan.FastBgLoad = load_cap;
		plan.HeavyCpuLoad = load_cap;
	} else if (total_phys <= 3) {
		plan.FastBgPlay = 1;
		plan.HeavyCpuPlay = 1;
		plan.FastBgLoad = 2;
		plan.HeavyCpuLoad = 2;
	} else if (total_phys == 4) {
		plan.FastBgPlay = 1;
		plan.HeavyCpuPlay = 1;
		plan.FastBgLoad = 3;
		plan.HeavyCpuLoad = 3;
	} else if (total_phys <= 6) {
		plan.FastBgPlay = 2;
		plan.HeavyCpuPlay = 1;
		plan.FastBgLoad = 4;
		plan.HeavyCpuLoad = 4;
	} else if (total_phys <= 8) {
		plan.FastBgPlay = 2;
		plan.HeavyCpuPlay = 1;
		plan.FastBgLoad = 6;
		plan.HeavyCpuLoad = 6;
	} else {
		plan.FastBgPlay = 3;
		plan.HeavyCpuPlay = 2;
		int const load_cap = std::clamp(total_phys - 2, 6, 8);
		plan.FastBgLoad = load_cap;
		plan.HeavyCpuLoad = load_cap;
	}

	plan.ReadAheadWorkers = std::clamp(plan.FastBgLoad, 1, 4);
	plan.TcSpriteWorkers = std::clamp(total_phys / 2, 1, 4);
	plan.SignSheetPlayWorkers = std::clamp(plan.HeavyCpuPlay, 1, 2);
	plan.SignSheetLoadWorkers = std::clamp(plan.HeavyCpuLoad, 1, 8);
	plan.PsoAheadWorkers = std::clamp(total_phys / 2, 1, 6);
	plan.AsyncDecodeWorkers = std::clamp(plan.FastBgLoad, 2, 6);
}


struct GlobalState {
	std::mutex Mutex;
	bool HasRaw = false;
	RawTopology Raw;
	PlanOptions Options;
	Plan ActivePlan;
	bool HasPlan = false;
};

GlobalState & State(void)
{
	static GlobalState & state = *new GlobalState;
	return(state);
}


#ifdef _WIN32

struct WinCpuSetEntry {
	uint32_t Id = 0;
	uint8_t EfficiencyClass = 0;
};

struct WinL3Entry {
	int32_t L3Id = -1;
	uint64_t L3Bytes = 0;
};

struct WinPowerThrottlingState {
	ULONG Version;
	ULONG ControlMask;
	ULONG StateMask;
};

constexpr ULONG WIN_THREAD_POWER_THROTTLING_INFO = 3;	// ThreadPowerThrottling
constexpr ULONG WIN_POWER_THROTTLING_VERSION_1 = 1;
constexpr ULONG WIN_POWER_THROTTLING_EXECUTION_SPEED = 0x1;


std::vector<GroupMask> Query_Process_Affinity(void)
{
	std::vector<GroupMask> masks;
	HANDLE const process = GetCurrentProcess();

	typedef BOOL (WINAPI * GetProcessGroupAffinityFn)(HANDLE, PUSHORT, PUSHORT);
	HMODULE const kernel = GetModuleHandleA("kernel32.dll");
	GetProcessGroupAffinityFn const get_groups = kernel != NULL
		? reinterpret_cast<GetProcessGroupAffinityFn>(GetProcAddress(kernel, "GetProcessGroupAffinity"))
		: NULL;

	std::vector<USHORT> groups;
	if (get_groups != NULL) {
		USHORT count = 0;
		get_groups(process, &count, NULL);
		if (count > 0) {
			groups.resize(count);
			if (!get_groups(process, &count, groups.data())) {
				groups.clear();
			} else {
				groups.resize(count);
			}
		}
	}

	DWORD_PTR proc_mask = 0;
	DWORD_PTR sys_mask = 0;
	BOOL const has_single_mask = GetProcessAffinityMask(process, &proc_mask, &sys_mask);

	if (groups.size() == 1 && has_single_mask && proc_mask != 0) {
		masks.push_back(GroupMask{ groups[0], static_cast<uint64_t>(proc_mask) });
		return(masks);
	}
	if (groups.size() > 1) {
		for (USHORT g : groups) {
			masks.push_back(GroupMask{ g, ~uint64_t(0) });
		}
		return(masks);
	}
	if (has_single_mask && proc_mask != 0) {
		uint16_t const group = groups.empty() ? 0 : groups[0];
		masks.push_back(GroupMask{ group, static_cast<uint64_t>(proc_mask) });
	}
	return(masks);
}


bool Apply_Cpu_Sets(std::vector<uint32_t> const & ids)
{
	typedef BOOL (WINAPI * SetThreadCpuSetsFn)(HANDLE, ULONG const *, ULONG);
	HMODULE const kernel = GetModuleHandleA("kernel32.dll");
	SetThreadCpuSetsFn const set_sets = kernel != NULL
		? reinterpret_cast<SetThreadCpuSetsFn>(GetProcAddress(kernel, "SetThreadSelectedCpuSets"))
		: NULL;
	if (set_sets == NULL) {
		return(false);
	}
	static_assert(sizeof(ULONG) == sizeof(uint32_t), "CPU set id width mismatch");
	return(set_sets(GetCurrentThread(),
		ids.empty() ? NULL : reinterpret_cast<ULONG const *>(ids.data()),
		static_cast<ULONG>(ids.size())) != FALSE);
}

#endif	// _WIN32

}	// namespace


RawTopology Filter_By_Affinity(RawTopology const & system, std::vector<GroupMask> const & allowed_masks)
{
	if (allowed_masks.empty()) {
		return(system);
	}

	RawTopology out;
	out.FallbackLogicalThreads = system.FallbackLogicalThreads;
	for (CoreInfo const & core : system.Cores) {
		CoreInfo kept;
		kept.Group = core.Group;
		kept.EfficiencyClass = core.EfficiencyClass;
		kept.L3Id = core.L3Id;
		kept.L3Bytes = core.L3Bytes;
		for (LogicalCpu const & lcpu : core.LogicalCpus) {
			bool allowed = false;
			for (GroupMask const & gm : allowed_masks) {
				if (gm.Group == lcpu.Group) {
					if (lcpu.LogicalIndex < 64 && ((gm.Mask >> lcpu.LogicalIndex) & uint64_t(1)) != 0u) {
						allowed = true;
					}
					break;
				}
			}
			if (allowed) {
				kept.LogicalCpus.push_back(lcpu);
			}
		}
		if (!kept.LogicalCpus.empty()) {
			out.Cores.push_back(std::move(kept));
		}
	}

	int allowed_bits = 0;
	for (GroupMask const & gm : allowed_masks) {
		allowed_bits += Popcount64(gm.Mask);
	}
	if (out.Cores.empty() && allowed_bits > 0) {
		out.FallbackLogicalThreads = allowed_bits;
	}
	return(out);
}


Plan Plan_Topology(RawTopology const & raw, PlanOptions const & options)
{
	Plan plan;

	// Count valid cores (skip any malformed core with zero allowed logical CPUs).
	int valid_cores = 0;
	for (CoreInfo const & core : raw.Cores) {
		if (!core.LogicalCpus.empty()) {
			valid_cores++;
		}
	}

	if (valid_cores == 0) {
		int const logical = std::max(1, raw.FallbackLogicalThreads);
		int const phys = (logical >= 4 && (logical % 2) == 0) ? (logical / 2) : logical;
		plan.TotalPhysicalCores = phys;
		plan.TotalLogicalThreads = logical;
		plan.PrimaryPhysicalCores = phys;
		plan.PrimaryLogicalThreads = logical;
		Fill_Sizing(plan);
		return(plan);
	}

	std::map<std::pair<uint8_t, int32_t>, Cluster> clusters;
	int core_index = 0;
	int total_phys = 0;
	int total_log = 0;

	for (CoreInfo const & core : raw.Cores) {
		if (core.LogicalCpus.empty()) {
			continue;
		}
		uint8_t const eff = options.UseHybridCores ? core.EfficiencyClass : 0;
		int32_t const l3_id = options.UseCacheCores ? core.L3Id : 0;
		uint64_t const l3_bytes = options.UseCacheCores ? core.L3Bytes : 0;

		auto const key = std::make_pair(eff, l3_id);
		auto it = clusters.find(key);
		if (it == clusters.end()) {
			Cluster c;
			c.EfficiencyClass = eff;
			c.L3Id = l3_id;
			c.L3Bytes = l3_bytes;
			c.FirstCoreIndex = core_index;
			it = clusters.emplace(key, std::move(c)).first;
		}
		Cluster & c = it->second;
		c.L3Bytes = std::max(c.L3Bytes, l3_bytes);
		c.PhysicalCores++;
		c.LogicalThreads += static_cast<int>(core.LogicalCpus.size());
		for (LogicalCpu const & lcpu : core.LogicalCpus) {
			if (lcpu.CpuSetId != 0u) {
				c.CpuSetIds.push_back(lcpu.CpuSetId);
			}
		}

		total_phys++;
		total_log += static_cast<int>(core.LogicalCpus.size());
		core_index++;
	}

	plan.TotalPhysicalCores = total_phys;
	plan.TotalLogicalThreads = total_log;

	// Choose the primary cluster (highest EfficiencyClass, then largest L3, then most physical cores, then lowest index).
	auto primary_it = clusters.begin();
	for (auto it = std::next(clusters.begin()); it != clusters.end(); ++it) {
		if (Better_Primary(it->second, primary_it->second)) {
			primary_it = it;
		}
	}

	Cluster const & primary = primary_it->second;
	plan.PrimaryPhysicalCores = primary.PhysicalCores;
	plan.PrimaryLogicalThreads = primary.LogicalThreads;
	plan.PrimaryCpuSets = primary.CpuSetIds;

	// 3-tier hybrids (e.g. P + E + L3-less LP-E): prefer L3-backed background clusters when >= 4 cores exist.
	int bg_l3_phys = 0;
	int bg_nol3_phys = 0;
	for (auto it = clusters.begin(); it != clusters.end(); ++it) {
		if (it == primary_it) {
			continue;
		}
		if (it->second.L3Bytes > 0u) {
			bg_l3_phys += it->second.PhysicalCores;
		} else {
			bg_nol3_phys += it->second.PhysicalCores;
		}
	}
	bool const prefer_l3_bg = (bg_l3_phys >= 4 && bg_nol3_phys > 0);

	bool bg_lower_eff = false;
	for (auto it = clusters.begin(); it != clusters.end(); ++it) {
		if (it == primary_it) {
			continue;
		}
		Cluster const & c = it->second;
		if (prefer_l3_bg && c.L3Bytes == 0u) {
			continue;
		}
		plan.BackgroundPhysicalCores += c.PhysicalCores;
		plan.BackgroundLogicalThreads += c.LogicalThreads;
		plan.BackgroundCpuSets.insert(plan.BackgroundCpuSets.end(), c.CpuSetIds.begin(), c.CpuSetIds.end());
		if (c.EfficiencyClass < primary.EfficiencyClass) {
			bg_lower_eff = true;
		}
	}

	plan.HasBackgroundCluster = (plan.BackgroundPhysicalCores > 0);
	plan.BackgroundIsLowerEfficiency = bg_lower_eff;
	plan.PinPrimaryToCluster = plan.HasBackgroundCluster && (plan.PrimaryPhysicalCores >= 4) && !plan.PrimaryCpuSets.empty();
	plan.PinBackgroundToCluster = plan.HasBackgroundCluster && !plan.BackgroundCpuSets.empty();
	plan.AllowPlayEcoQos = options.UseHybridCores && plan.HasBackgroundCluster && plan.BackgroundIsLowerEfficiency;

	Fill_Sizing(plan);
	return(plan);
}


RawTopology Detect_Raw(void)
{
	RawTopology raw;
	raw.FallbackLogicalThreads = static_cast<int>(std::max<unsigned>(1u, std::thread::hardware_concurrency()));

#ifdef _WIN32
	std::vector<GroupMask> const allowed = Query_Process_Affinity();

	// 1. Collect CPU Set IDs and per-logical-CPU EfficiencyClass.
	std::map<std::pair<uint16_t, uint8_t>, WinCpuSetEntry> cpu_sets;
	{
		typedef BOOL (WINAPI * GetCpuSetsFn)(PSYSTEM_CPU_SET_INFORMATION, ULONG, PULONG, HANDLE, ULONG);
		HMODULE const kernel = GetModuleHandleA("kernel32.dll");
		GetCpuSetsFn const get_sets = kernel != NULL
			? reinterpret_cast<GetCpuSetsFn>(GetProcAddress(kernel, "GetSystemCpuSetInformation"))
			: NULL;
		if (get_sets != NULL) {
			ULONG length = 0;
			get_sets(NULL, 0, &length, GetCurrentProcess(), 0);
			if (length > 0) {
				std::vector<BYTE> buf(length);
				if (get_sets(reinterpret_cast<PSYSTEM_CPU_SET_INFORMATION>(buf.data()), length, &length, GetCurrentProcess(), 0)) {
					for (ULONG at = 0; at + sizeof(ULONG) <= length; ) {
						SYSTEM_CPU_SET_INFORMATION const & entry = *reinterpret_cast<SYSTEM_CPU_SET_INFORMATION const *>(&buf[at]);
						if (entry.Size == 0 || at + entry.Size > length) {
							break;
						}
						if (entry.Type == CpuSetInformation) {
							cpu_sets[{ entry.CpuSet.Group, entry.CpuSet.LogicalProcessorIndex }] =
								WinCpuSetEntry{ entry.CpuSet.Id, entry.CpuSet.EfficiencyClass };
						}
						at += entry.Size;
					}
				}
			}
		}
	}

	// 2. Map each logical processor to its L3 cache id and size.
	std::map<std::pair<uint16_t, uint8_t>, WinL3Entry> l3_map;
	{
		DWORD size = 0;
		GetLogicalProcessorInformationEx(RelationCache, NULL, &size);
		if (size > 0) {
			std::vector<BYTE> buf(size);
			if (GetLogicalProcessorInformationEx(RelationCache, reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data()), &size)) {
				int32_t next_l3_id = 0;
				constexpr int max_bits = static_cast<int>(sizeof(KAFFINITY) * 8);
				for (DWORD at = 0; at + sizeof(DWORD) * 2 <= size; ) {
					SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX const & entry =
						*reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX const *>(&buf[at]);
					if (entry.Size == 0 || at + entry.Size > size) {
						break;
					}
					if (entry.Relationship == RelationCache && entry.Cache.Level == 3) {
						int32_t const l3_id = next_l3_id++;
						uint64_t const l3_bytes = static_cast<uint64_t>(entry.Cache.CacheSize);
						WORD const raw_count = entry.Cache.GroupCount > 0 ? entry.Cache.GroupCount : 1;
						std::size_t const masks_offset =
							offsetof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX, Cache) + offsetof(CACHE_RELATIONSHIP, GroupMasks);
						std::size_t const max_masks = (entry.Size > masks_offset)
							? ((entry.Size - masks_offset) / sizeof(GROUP_AFFINITY))
							: 1u;
						WORD const mask_count = static_cast<WORD>(std::min<std::size_t>(raw_count, std::max<std::size_t>(1u, max_masks)));

						for (WORD m = 0; m < mask_count; ++m) {
							GROUP_AFFINITY const & ga = (entry.Cache.GroupCount > 0)
								? entry.Cache.GroupMasks[m]
								: entry.Cache.GroupMask;
							for (int bit = 0; bit < max_bits; ++bit) {
								if (((ga.Mask >> bit) & static_cast<KAFFINITY>(1)) != 0) {
									l3_map[{ ga.Group, static_cast<uint8_t>(bit) }] = WinL3Entry{ l3_id, l3_bytes };
								}
							}
						}
					}
					at += entry.Size;
				}
			}
		}
	}

	// 3. Enumerate physical cores and join CPU Set + L3 metadata.
	{
		DWORD size = 0;
		GetLogicalProcessorInformationEx(RelationProcessorCore, NULL, &size);
		if (size > 0) {
			std::vector<BYTE> buf(size);
			if (GetLogicalProcessorInformationEx(RelationProcessorCore, reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data()), &size)) {
				constexpr int max_bits = static_cast<int>(sizeof(KAFFINITY) * 8);
				for (DWORD at = 0; at + sizeof(DWORD) * 2 <= size; ) {
					SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX const & entry =
						*reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX const *>(&buf[at]);
					if (entry.Size == 0 || at + entry.Size > size) {
						break;
					}
					if (entry.Relationship == RelationProcessorCore) {
						CoreInfo core;
						core.EfficiencyClass = entry.Processor.EfficiencyClass;
						std::size_t const proc_masks_offset =
							offsetof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX, Processor) + offsetof(PROCESSOR_RELATIONSHIP, GroupMask);
						std::size_t const max_groups = (entry.Size > proc_masks_offset)
							? ((entry.Size - proc_masks_offset) / sizeof(GROUP_AFFINITY))
							: 1u;
						WORD const gcount = static_cast<WORD>(std::min<std::size_t>(entry.Processor.GroupCount, max_groups));
						for (WORD g = 0; g < gcount; ++g) {
							GROUP_AFFINITY const & ga = entry.Processor.GroupMask[g];
							for (int bit = 0; bit < max_bits; ++bit) {
								if (((ga.Mask >> bit) & static_cast<KAFFINITY>(1)) == 0) {
									continue;
								}
								auto const key = std::make_pair(ga.Group, static_cast<uint8_t>(bit));
								LogicalCpu lcpu;
								lcpu.Group = ga.Group;
								lcpu.LogicalIndex = static_cast<uint8_t>(bit);
								auto cs = cpu_sets.find(key);
								if (cs != cpu_sets.end()) {
									lcpu.CpuSetId = cs->second.Id;
									if (core.EfficiencyClass == 0 && cs->second.EfficiencyClass != 0) {
										core.EfficiencyClass = cs->second.EfficiencyClass;
									}
								}
								if (core.LogicalCpus.empty()) {
									core.Group = ga.Group;
								}
								if (core.L3Id < 0) {
									auto l3 = l3_map.find(key);
									if (l3 != l3_map.end()) {
										core.L3Id = l3->second.L3Id;
										core.L3Bytes = l3->second.L3Bytes;
									}
								}
								core.LogicalCpus.push_back(lcpu);
							}
						}
						if (!core.LogicalCpus.empty()) {
							raw.Cores.push_back(std::move(core));
						}
					}
					at += entry.Size;
				}
			}
		}
	}

	raw = Filter_By_Affinity(raw, allowed);
#endif	// _WIN32

	return(raw);
}


void Set_Options(PlanOptions const & options)
{
	GlobalState & state = State();
	std::lock_guard<std::mutex> lock(state.Mutex);
	if (!state.HasRaw) {
		state.Raw = Detect_Raw();
		state.HasRaw = true;
	}
	state.Options = options;
	state.ActivePlan = Plan_Topology(state.Raw, state.Options);
	state.HasPlan = true;
}


Plan Current(void)
{
	GlobalState & state = State();
	std::lock_guard<std::mutex> lock(state.Mutex);
	if (!state.HasRaw) {
		state.Raw = Detect_Raw();
		state.HasRaw = true;
	}
	if (!state.HasPlan) {
		state.ActivePlan = Plan_Topology(state.Raw, state.Options);
		state.HasPlan = true;
	}
	return(state.ActivePlan);
}


bool Apply_Primary_Cpu_Sets(void)
{
#ifdef _WIN32
	Plan const plan = Current();
	if (!plan.PinPrimaryToCluster || plan.PrimaryCpuSets.empty()) {
		return(false);
	}
	return(Apply_Cpu_Sets(plan.PrimaryCpuSets));
#else
	return(false);
#endif
}


bool Apply_Background_Cpu_Sets(void)
{
#ifdef _WIN32
	Plan const plan = Current();
	if (!plan.PinBackgroundToCluster || plan.BackgroundCpuSets.empty()) {
		return(false);
	}
	return(Apply_Cpu_Sets(plan.BackgroundCpuSets));
#else
	return(false);
#endif
}


bool Clear_Cpu_Sets(void)
{
#ifdef _WIN32
	return(Apply_Cpu_Sets(std::vector<uint32_t>()));
#else
	return(false);
#endif
}


bool Set_Thread_Eco_Qos(bool enabled)
{
#ifdef _WIN32
	typedef BOOL (WINAPI * SetThreadInformationFn)(HANDLE, UINT, LPVOID, DWORD);
	HMODULE const kernel = GetModuleHandleA("kernel32.dll");
	SetThreadInformationFn const set_info = kernel != NULL
		? reinterpret_cast<SetThreadInformationFn>(GetProcAddress(kernel, "SetThreadInformation"))
		: NULL;
	if (set_info == NULL) {
		return(false);
	}
	WinPowerThrottlingState throttling = {};
	throttling.Version = WIN_POWER_THROTTLING_VERSION_1;
	throttling.ControlMask = WIN_POWER_THROTTLING_EXECUTION_SPEED;
	throttling.StateMask = enabled ? WIN_POWER_THROTTLING_EXECUTION_SPEED : 0u;
	return(set_info(GetCurrentThread(), WIN_THREAD_POWER_THROTTLING_INFO, &throttling, sizeof(throttling)) != FALSE);
#else
	(void)enabled;
	return(false);
#endif
}


void Set_Thread_Name(wchar_t const * name)
{
#ifdef _WIN32
	if (name == nullptr || name[0] == L'\0') {
		return;
	}
	typedef HRESULT (WINAPI * SetThreadDescriptionFn)(HANDLE, PCWSTR);
	HMODULE const kernel = GetModuleHandleA("kernel32.dll");
	SetThreadDescriptionFn const set_name = kernel != NULL
		? reinterpret_cast<SetThreadDescriptionFn>(GetProcAddress(kernel, "SetThreadDescription"))
		: NULL;
	if (set_name != NULL) {
		set_name(GetCurrentThread(), name);
	}
#else
	(void)name;
#endif
}


void Set_Thread_Stack_Guarantee(uint32_t bytes)
{
#ifdef _WIN32
	ULONG guarantee = static_cast<ULONG>(bytes);
	SetThreadStackGuarantee(&guarantee);
#else
	(void)bytes;
#endif
}

}	// namespace CpuTopo
