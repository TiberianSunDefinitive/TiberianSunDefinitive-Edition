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

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <type_traits>
#include <vector>

struct ID3D12Device;
struct ID3D12PipelineState;
struct ID3D12RootSignature;
struct D3D12_GRAPHICS_PIPELINE_STATE_DESC;


// What the patched Direct3D 12 renderer of bgfx (thirdparty/CMakeLists.txt) asks the engine. Set before bgfx::init, called on the
// render thread; a pipeline handed over carries a reference for bgfx. A compute pipeline has no desc and is known by its shader's hash.
struct BgfxHooks
{
	static constexpr uint32_t PRE_FREE_CAP = 128u;
	static constexpr uint32_t MAX_TEXTURES = 4096u;		// Matches bgfx BGFX_CONFIG_MAX_TEXTURES.
	static constexpr uint16_t INVALID_TEX_IDX = 0xFFFFu;
	static constexpr float DEFAULT_LOD_RAMP_SEC = 0.20f;

	struct PreFreeEntry
	{
		uint32_t Frame = 0u;
		uint16_t TexIdx = 0u;
	};

	struct TiledMipUpload
	{
		uint8_t Mip = 0u;
		uint16_t Width = 0u;
		uint16_t Height = 0u;
		uint32_t RowPitch = 0u;			// 0 = tightly packed for the texture format.
		void const * Data = nullptr;	// Copied synchronously into internal queue on call.
		uint32_t SizeBytes = 0u;
	};

	struct TiledPendingCreate
	{
		uint64_t Gen = 0u;
		uint8_t TailMip = 0u;			// First mip of the always-resident tail (<=256px).
		float InitialMinLod = 0.0f;
		bool Active = false;
	};

	enum class TiledOpKind : uint8_t
	{
		UploadMip = 0,
		DemoteMips = 1
	};

	struct TiledOp
	{
		TiledOpKind Kind = TiledOpKind::UploadMip;
		uint32_t Frame = 0u;
		uint64_t Gen = 0u;
		uint16_t TexIdx = INVALID_TEX_IDX;
		uint8_t Mip = 0u;				// UploadMip: mip index; DemoteMips: new min resident mip (0xFF = tail).
		uint16_t Width = 0u;
		uint16_t Height = 0u;
		uint32_t RowPitch = 0u;
		std::vector<uint8_t> Data;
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
	std::atomic<bool> Flip_Before_Post = true;			// Calls bgfx flip() before renderSemPost() when BGFX_RESET_FLIP_AFTER_RENDER is set.
	std::atomic<bool> Batch_Kicks = false;				// Consolidates per-view D3D12 kicks to Kick_After_View_Mask plus frame end.
	std::atomic<uint64_t> Kick_After_View_Mask = 0;		// Bitmask of views [0..63] after which D3D12 submit() emits a mid-frame kick.
	std::atomic<uint32_t> Display_Change_Gen = 0;		// Bumped on display/monitor/focus events so Hdr_Update refreshes without polling.

	// D3D12 Tiled/Reserved Streaming & Async Copy switches, capabilities, and telemetry.
	std::atomic<bool> D3D12_Tiled_Streaming = true;		// [Debug] D3D12TiledStreaming (default yes).
	std::atomic<bool> D3D12_Async_Copy = true;			// [Debug] D3D12AsyncCopy (default yes).
	std::atomic<bool> Tiled_Streaming_Supported = false;// Set by D3D12 renderer when TiledResourcesTier >= 1.
	std::atomic<bool> Async_Copy_Supported = false;		// Set by D3D12 renderer when COPY command queue initialized.
	std::atomic<uint64_t> Stat_D3D12_Tex_Creates = 0;	// Cumulative TextureD3D12::create count.
	std::atomic<uint32_t> Stat_Live_Tex_Handles = 0;	// Currently live TextureD3D12 handle count.
	std::atomic<uint64_t> Stat_Tiled_Pool_Mapped_Bytes = 0;
	std::atomic<uint64_t> Stat_Tiled_Pool_Reserved_Bytes = 0;
	std::atomic<uint64_t> Stat_Small_Pool_Used_Bytes = 0;
	std::atomic<uint64_t> Stat_Small_Pool_Capacity_Bytes = 0;
	std::atomic<uint64_t> Stat_Tiled_Mip_Uploads = 0;
	std::atomic<uint64_t> Stat_Tiled_Mip_Demotions = 0;
	std::atomic<uint32_t> Tiled_Pending_Count = 0;		// Fast-path check for TextureD3D12::create().
	std::atomic<float> Tex_Min_Lod[MAX_TEXTURES] = {};	// Desired ResourceMinLODClamp per texture slot.
	std::atomic<uint32_t> Tex_Tiled_Mapped_Bytes[MAX_TEXTURES] = {};
	std::atomic<uint8_t> Tex_Tiled_Min_Resident_Mip[MAX_TEXTURES] = {};

	std::mutex Tiled_Op_Lock;
	uint64_t Tiled_Gen_Counter = 0u;
	uint64_t Tiled_Slot_Gen[MAX_TEXTURES] = {};
	TiledPendingCreate Tiled_Pending[MAX_TEXTURES] = {};
	std::vector<TiledOp> Tiled_Op_Queue;

	void Note_Display_Change(void)
	{
		Display_Change_Gen.fetch_add(1u, std::memory_order_release);
	}

	bool Tiled_Streaming_Available(void) const
	{
		return Tiled_Streaming_Supported.load(std::memory_order_relaxed)
			&& D3D12_Tiled_Streaming.load(std::memory_order_relaxed);
	}

	bool Tiled_Streaming_Enabled(void) const
	{
		return D3D12_Tiled_Streaming.load(std::memory_order_relaxed);
	}

	void Set_Tiled_Streaming_Enabled(bool enabled)
	{
		D3D12_Tiled_Streaming.store(enabled, std::memory_order_relaxed);
	}

	bool Async_Copy_Available(void) const
	{
		return Async_Copy_Supported.load(std::memory_order_relaxed)
			&& D3D12_Async_Copy.load(std::memory_order_relaxed);
	}

	bool Async_Copy_Enabled(void) const
	{
		return D3D12_Async_Copy.load(std::memory_order_relaxed);
	}

	void Set_Async_Copy_Enabled(bool enabled)
	{
		D3D12_Async_Copy.store(enabled, std::memory_order_relaxed);
	}

	// Telemetry getters.
	uint64_t D3D12_Texture_Creates(void) const
	{
		return Stat_D3D12_Tex_Creates.load(std::memory_order_relaxed);
	}

	uint32_t Live_Texture_Handles(void) const
	{
		return Stat_Live_Tex_Handles.load(std::memory_order_relaxed);
	}

	uint64_t Tiled_Pool_Mapped_Bytes(void) const
	{
		return Stat_Tiled_Pool_Mapped_Bytes.load(std::memory_order_relaxed);
	}

	uint64_t Tiled_Pool_Reserved_Bytes(void) const
	{
		return Stat_Tiled_Pool_Reserved_Bytes.load(std::memory_order_relaxed);
	}

	uint64_t Small_Pool_Used_Bytes(void) const
	{
		return Stat_Small_Pool_Used_Bytes.load(std::memory_order_relaxed);
	}

	uint64_t Small_Pool_Capacity_Bytes(void) const
	{
		return Stat_Small_Pool_Capacity_Bytes.load(std::memory_order_relaxed);
	}

	uint64_t Tiled_Mip_Uploads(void) const
	{
		return Stat_Tiled_Mip_Uploads.load(std::memory_order_relaxed);
	}

	uint64_t Tiled_Mip_Demotions(void) const
	{
		return Stat_Tiled_Mip_Demotions.load(std::memory_order_relaxed);
	}

	// Registers a freshly created bgfx::createTexture2D(..., nullptr) handle on the API thread
	// (before bgfx::frame()) to be backed by a D3D12 Reserved/Tiled resource with an always-resident
	// mip tail [tail_mip .. numMips - 1]. Returns false when tiled streaming is unavailable.
	bool Register_Tiled_Texture(uint16_t tex_idx, uint8_t tail_mip, float initial_min_lod = -1.0f)
	{
		if (!Tiled_Streaming_Available() || tex_idx >= MAX_TEXTURES) {
			return false;
		}
		float const clamp_lod = (initial_min_lod >= 0.0f) ? initial_min_lod : float(tail_mip);
		Tex_Min_Lod[tex_idx].store(clamp_lod, std::memory_order_release);
		Tex_Tiled_Min_Resident_Mip[tex_idx].store(tail_mip, std::memory_order_release);
		Tex_Tiled_Mapped_Bytes[tex_idx].store(0u, std::memory_order_relaxed);
		{
			std::lock_guard<std::mutex> lock(Tiled_Op_Lock);
			uint64_t const gen = ++Tiled_Gen_Counter;
			Tiled_Slot_Gen[tex_idx] = gen;
			if (!Tiled_Pending[tex_idx].Active) {
				Tiled_Pending_Count.fetch_add(1u, std::memory_order_release);
			}
			Tiled_Pending[tex_idx] = { gen, tail_mip, clamp_lod, true };
		}
		return true;
	}

	template<typename HandleT, typename = decltype(std::declval<HandleT>().idx)>
	bool Register_Tiled_Texture(HandleT handle, uint8_t tail_mip, float initial_min_lod = -1.0f)
	{
		return Register_Tiled_Texture(static_cast<uint16_t>(handle.idx), tail_mip, initial_min_lod);
	}

	// Alias for Register_Tiled_Texture for callers using the Create_Tiled_Texture verb.
	bool Create_Tiled_Texture(uint16_t tex_idx, uint8_t tail_mip, float initial_min_lod = -1.0f)
	{
		return Register_Tiled_Texture(tex_idx, tail_mip, initial_min_lod);
	}

	template<typename HandleT, typename = decltype(std::declval<HandleT>().idx)>
	bool Create_Tiled_Texture(HandleT handle, uint8_t tail_mip, float initial_min_lod = -1.0f)
	{
		return Register_Tiled_Texture(static_cast<uint16_t>(handle.idx), tail_mip, initial_min_lod);
	}

	// Maps (if unmapped) and uploads a single mip of a tiled texture via the D3D12 streaming queue
	// (Async Copy Queue when enabled, or DIRECT queue fallback). Copies data synchronously.
	bool Upload_Tiled_Mip(uint16_t tex_idx, uint8_t mip, void const * data, uint32_t size_bytes,
		uint16_t width = 0u, uint16_t height = 0u, uint32_t row_pitch = 0u)
	{
		if (!Tiled_Streaming_Available() || tex_idx >= MAX_TEXTURES || data == nullptr || size_bytes == 0u) {
			return false;
		}
		uint32_t const frame = Submit_Frame_Num.load(std::memory_order_relaxed);
		TiledOp op;
		op.Kind = TiledOpKind::UploadMip;
		op.Frame = frame;
		op.TexIdx = tex_idx;
		op.Mip = mip;
		op.Width = width;
		op.Height = height;
		op.RowPitch = row_pitch;
		op.Data.resize(size_bytes);
		std::memcpy(op.Data.data(), data, size_bytes);
		{
			std::lock_guard<std::mutex> lock(Tiled_Op_Lock);
			uint64_t const gen = Tiled_Slot_Gen[tex_idx];
			if (gen == 0u) {
				return false;
			}
			op.Gen = gen;
			Tiled_Op_Queue.push_back(std::move(op));
		}
		return true;
	}

	template<typename HandleT, typename = decltype(std::declval<HandleT>().idx)>
	bool Upload_Tiled_Mip(HandleT handle, uint8_t mip, void const * data, uint32_t size_bytes,
		uint16_t width = 0u, uint16_t height = 0u, uint32_t row_pitch = 0u)
	{
		return Upload_Tiled_Mip(static_cast<uint16_t>(handle.idx), mip, data, size_bytes, width, height, row_pitch);
	}

	// Atomically maps and uploads a batch of mips for one tiled texture in submission order.
	bool Map_And_Upload_Tiled_Mips(uint16_t tex_idx, TiledMipUpload const * mips, uint32_t count)
	{
		if (!Tiled_Streaming_Available() || tex_idx >= MAX_TEXTURES || mips == nullptr || count == 0u) {
			return false;
		}
		uint32_t const frame = Submit_Frame_Num.load(std::memory_order_relaxed);
		std::vector<TiledOp> batch;
		batch.reserve(count);
		for (uint32_t i = 0u; i < count; ++i) {
			if (mips[i].Data == nullptr || mips[i].SizeBytes == 0u) {
				continue;
			}
			TiledOp op;
			op.Kind = TiledOpKind::UploadMip;
			op.Frame = frame;
			op.TexIdx = tex_idx;
			op.Mip = mips[i].Mip;
			op.Width = mips[i].Width;
			op.Height = mips[i].Height;
			op.RowPitch = mips[i].RowPitch;
			op.Data.resize(mips[i].SizeBytes);
			std::memcpy(op.Data.data(), mips[i].Data, mips[i].SizeBytes);
			batch.push_back(std::move(op));
		}
		if (batch.empty()) {
			return false;
		}
		{
			std::lock_guard<std::mutex> lock(Tiled_Op_Lock);
			uint64_t const gen = Tiled_Slot_Gen[tex_idx];
			if (gen == 0u) {
				return false;
			}
			for (TiledOp & op : batch) {
				op.Gen = gen;
				Tiled_Op_Queue.push_back(std::move(op));
			}
		}
		return true;
	}

	template<typename HandleT, typename = decltype(std::declval<HandleT>().idx)>
	bool Map_And_Upload_Tiled_Mips(HandleT handle, TiledMipUpload const * mips, uint32_t count)
	{
		return Map_And_Upload_Tiled_Mips(static_cast<uint16_t>(handle.idx), mips, count);
	}

	// Reclaims higher mips [0 .. min(new_min_resident_mip, tail_mip) - 1] back to the 64 KB tile pool
	// while keeping the resident mip tail and bgfx::TextureHandle intact. Default 0xFF demotes to tail.
	bool Demote_Tiled_Mips(uint16_t tex_idx, uint8_t new_min_resident_mip = 0xFFu)
	{
		if (!Tiled_Streaming_Available() || tex_idx >= MAX_TEXTURES) {
			return false;
		}
		uint32_t const frame = Submit_Frame_Num.load(std::memory_order_relaxed);
		{
			std::lock_guard<std::mutex> lock(Tiled_Op_Lock);
			uint64_t const gen = Tiled_Slot_Gen[tex_idx];
			if (gen == 0u) {
				return false;
			}
			TiledOp op;
			op.Kind = TiledOpKind::DemoteMips;
			op.Frame = frame;
			op.Gen = gen;
			op.TexIdx = tex_idx;
			op.Mip = new_min_resident_mip;
			Tiled_Op_Queue.push_back(std::move(op));
		}
		return true;
	}

	template<typename HandleT, typename = decltype(std::declval<HandleT>().idx)>
	bool Demote_Tiled_Mips(HandleT handle, uint8_t new_min_resident_mip = 0xFFu)
	{
		return Demote_Tiled_Mips(static_cast<uint16_t>(handle.idx), new_min_resident_mip);
	}

	// Updates D3D12_SHADER_RESOURCE_VIEW_DESC::Texture2D.ResourceMinLODClamp with zero extra handles.
	// Safe to call on any valid texture handle; no-op on non-D3D12 backends.
	void Set_Texture_Min_Lod_Clamp(uint16_t tex_idx, float min_lod)
	{
		if (tex_idx >= MAX_TEXTURES) {
			return;
		}
		float const clamped = (min_lod > 0.0f && std::isfinite(min_lod)) ? min_lod : 0.0f;
		Tex_Min_Lod[tex_idx].store(clamped, std::memory_order_release);
	}

	template<typename HandleT, typename = decltype(std::declval<HandleT>().idx)>
	void Set_Texture_Min_Lod_Clamp(HandleT handle, float min_lod)
	{
		Set_Texture_Min_Lod_Clamp(static_cast<uint16_t>(handle.idx), min_lod);
	}

	float Get_Texture_Min_Lod_Clamp(uint16_t tex_idx) const
	{
		return (tex_idx < MAX_TEXTURES) ? Tex_Min_Lod[tex_idx].load(std::memory_order_acquire) : 0.0f;
	}

	template<typename HandleT, typename = decltype(std::declval<HandleT>().idx)>
	float Get_Texture_Min_Lod_Clamp(HandleT handle) const
	{
		return Get_Texture_Min_Lod_Clamp(static_cast<uint16_t>(handle.idx));
	}

	uint32_t Tiled_Texture_Mapped_Bytes(uint16_t tex_idx) const
	{
		return (tex_idx < MAX_TEXTURES) ? Tex_Tiled_Mapped_Bytes[tex_idx].load(std::memory_order_relaxed) : 0u;
	}

	template<typename HandleT, typename = decltype(std::declval<HandleT>().idx)>
	uint32_t Tiled_Texture_Mapped_Bytes(HandleT handle) const
	{
		return Tiled_Texture_Mapped_Bytes(static_cast<uint16_t>(handle.idx));
	}

	uint8_t Tiled_Texture_Min_Resident_Mip(uint16_t tex_idx) const
	{
		return (tex_idx < MAX_TEXTURES) ? Tex_Tiled_Min_Resident_Mip[tex_idx].load(std::memory_order_acquire) : 0u;
	}

	template<typename HandleT, typename = decltype(std::declval<HandleT>().idx)>
	uint8_t Tiled_Texture_Min_Resident_Mip(HandleT handle) const
	{
		return Tiled_Texture_Min_Resident_Mip(static_cast<uint16_t>(handle.idx));
	}

	// Monotonic hardware ResourceMinLODClamp ramp math: upgrades descend smoothly toward target_lod
	// (~0.20 s across a full mip span); demotions snap up immediately so unmapped mips are never sampled.
	static inline float Advance_Min_Lod_Clamp(float current_lod, float target_lod, float dt_sec,
		float ramp_sec = DEFAULT_LOD_RAMP_SEC, float span_mips = 3.0f)
	{
		float const safe_target = (target_lod > 0.0f && std::isfinite(target_lod)) ? target_lod : 0.0f;
		float const safe_cur = (current_lod > 0.0f && std::isfinite(current_lod)) ? current_lod : 0.0f;
		if (safe_target >= safe_cur) {
			return safe_target;
		}
		if (dt_sec <= 0.0f || !std::isfinite(dt_sec)) {
			return safe_cur;
		}
		if (ramp_sec <= 1e-4f) {
			return safe_target;
		}
		float const rate = std::max(1.0f, span_mips) / ramp_sec;
		float const next = safe_cur - rate * dt_sec;
		return (next < safe_target) ? safe_target : next;
	}

	static inline float Eval_Min_Lod_Ramp(float start_lod, float target_lod, float elapsed_sec,
		float ramp_sec = DEFAULT_LOD_RAMP_SEC)
	{
		float const safe_start = (start_lod > 0.0f && std::isfinite(start_lod)) ? start_lod : 0.0f;
		float const safe_target = (target_lod > 0.0f && std::isfinite(target_lod)) ? target_lod : 0.0f;
		if (safe_target >= safe_start || ramp_sec <= 1e-4f) {
			return safe_target;
		}
		float const t = std::clamp(elapsed_sec / ramp_sec, 0.0f, 1.0f);
		return safe_start + (safe_target - safe_start) * t;
	}

	void Reset_Tiled_State(void)
	{
		Tiled_Streaming_Supported.store(false, std::memory_order_relaxed);
		Async_Copy_Supported.store(false, std::memory_order_relaxed);
		Stat_D3D12_Tex_Creates.store(0u, std::memory_order_relaxed);
		Stat_Live_Tex_Handles.store(0u, std::memory_order_relaxed);
		Stat_Tiled_Pool_Mapped_Bytes.store(0u, std::memory_order_relaxed);
		Stat_Tiled_Pool_Reserved_Bytes.store(0u, std::memory_order_relaxed);
		Stat_Small_Pool_Used_Bytes.store(0u, std::memory_order_relaxed);
		Stat_Small_Pool_Capacity_Bytes.store(0u, std::memory_order_relaxed);
		Stat_Tiled_Mip_Uploads.store(0u, std::memory_order_relaxed);
		Stat_Tiled_Mip_Demotions.store(0u, std::memory_order_relaxed);
		Tiled_Pending_Count.store(0u, std::memory_order_relaxed);
		for (uint32_t i = 0u; i < MAX_TEXTURES; ++i) {
			Tex_Min_Lod[i].store(0.0f, std::memory_order_relaxed);
			Tex_Tiled_Mapped_Bytes[i].store(0u, std::memory_order_relaxed);
			Tex_Tiled_Min_Resident_Mip[i].store(0u, std::memory_order_relaxed);
		}
		std::lock_guard<std::mutex> lock(Tiled_Op_Lock);
		Tiled_Gen_Counter = 0u;
		std::memset(Tiled_Slot_Gen, 0, sizeof(Tiled_Slot_Gen));
		for (uint32_t i = 0u; i < MAX_TEXTURES; ++i) {
			Tiled_Pending[i] = {};
		}
		Tiled_Op_Queue.clear();
		Tiled_Op_Queue.shrink_to_fit();
	}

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
