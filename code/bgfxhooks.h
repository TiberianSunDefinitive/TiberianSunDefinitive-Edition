/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "memstats.h"

#include <atomic>
#include <cstdint>

struct ID3D12Device;
struct ID3D12PipelineState;
struct ID3D12RootSignature;
struct D3D12_GRAPHICS_PIPELINE_STATE_DESC;


// What the patched Direct3D 12 renderer of bgfx (thirdparty/CMakeLists.txt) asks the engine. Set before bgfx::init, called on the
// render thread; a pipeline handed over carries a reference for bgfx. A compute pipeline has no desc and is known by its shader's hash.
struct BgfxHooks
{
	static constexpr uint32_t PRE_FREE_CAP = 128u;
	struct PreFreeEntry
	{
		uint32_t Frame = 0u;
		uint16_t TexIdx = 0u;
	};

	void (* Shader_Made)(ID3D12Device * device, ID3D12RootSignature * graphics, ID3D12RootSignature * compute, uint32_t hash, void const * code, uint32_t size) = nullptr;
	ID3D12PipelineState * (* Take_Pipeline)(uint32_t id, D3D12_GRAPHICS_PIPELINE_STATE_DESC const * desc, uint32_t vertex, uint32_t pixel) = nullptr;
	void (* Target_Made)(uint32_t width, uint32_t height, uint32_t format, bool was_kept) = nullptr;	// Measuring only.
	void (* Log_Line)(char const * line) = nullptr;
	std::atomic<int64_t> Kept_Bytes = 0;				// Free bytes in the target heaps (or pooled targets on Tier 1).
	std::atomic<int64_t> Target_Normal_Partial_Free = 0;	// Free bytes inside partly used normal heaps (for dense-scene room check).
	std::atomic<bool> Target_Heaps = false;				// True when D3D12 placed-resource target heaps are active (Heap Tier 2).
	std::atomic<int64_t> Target_Reserve = 0;			// Normal target heap bytes requested synchronously at match load.
	std::atomic<int64_t> Target_Reserve_Async = 0;		// Normal target heap bytes requested ahead on a worker thread.
	std::atomic<int64_t> Target_Large_Reserve_Async = 0;	// Large (512 MB) tile heap bytes requested ahead on a worker thread.
	std::atomic<int64_t> Target_Peak_Bytes = 0;			// High-water mark of live target bytes in use.
	std::atomic<bool> Zoom_Active = false;				// True while camera zoom is on or gliding (holds idle empty heaps).
	std::atomic<uint32_t> Submit_Frame_Num = 0;			// bgfx frame number currently being recorded on the API thread.
	std::atomic<uint32_t> Pre_Free_Head = 0;			// Render-thread consumer index for Pre_Free_Ring.
	std::atomic<uint32_t> Pre_Free_Tail = 0;			// API-thread producer index for Pre_Free_Ring.
	PreFreeEntry Pre_Free_Ring[PRE_FREE_CAP] = {};

	void Raise_Async_Reserve(int64_t bytes)
	{
		int64_t cur = Target_Reserve_Async.load(std::memory_order_relaxed);
		while (cur < bytes && !Target_Reserve_Async.compare_exchange_weak(cur, bytes, std::memory_order_relaxed)) {
		}
	}

	void Raise_Async_Large_Reserve(int64_t bytes)
	{
		int64_t cur = Target_Large_Reserve_Async.load(std::memory_order_relaxed);
		while (cur < bytes && !Target_Large_Reserve_Async.compare_exchange_weak(cur, bytes, std::memory_order_relaxed)) {
		}
	}

	// Marks a target texture that is being destroyed in this frame and is guaranteed unused by this frame's views,
	// so the D3D12 renderer can return its placed-heap range before creating replacements in m_cmdPre.
	void Pre_Free_Texture(uint16_t tex_idx)
	{
		if (!Target_Heaps.load(std::memory_order_relaxed)) {
			return;
		}
		uint32_t const frame = Submit_Frame_Num.load(std::memory_order_relaxed);
		if (frame == 0u) {
			return;
		}
		uint32_t const tail = Pre_Free_Tail.load(std::memory_order_relaxed);
		uint32_t const head = Pre_Free_Head.load(std::memory_order_acquire);
		if (tail - head >= PRE_FREE_CAP) {
			return;	// Full: safe fallback releases range in m_cmdPost as usual.
		}
		Pre_Free_Ring[tail & (PRE_FREE_CAP - 1u)] = { frame, tex_idx };
		Pre_Free_Tail.store(tail + 1u, std::memory_order_release);
	}
};

inline BgfxHooks g_bgfxHooks;
