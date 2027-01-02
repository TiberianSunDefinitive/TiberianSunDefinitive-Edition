/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

/*
 * The pictures of a sign's loop laid out in one texture, for the model whose wall the sign hangs on (signsheet.h, shaders/gpumesh_sign.sh).
 * Free of engine types so the tests can run it.
 *
 * Every distinct picture of the loop has two cells; equal pictures share one cell. The colour cell holds the art, its colour times its
 * cover, and that cover. The light cell is coarser and wider: its colour is the light that falls beside what shines, dying away over HALO
 * pixels, and its alpha says how much the art under it gives light itself. Both are placed about the box that all pictures of the loop
 * have in common.
 */
namespace SignSheetMath
{
	constexpr int MARGIN = 2;		// Empty pixels round the art in its cell, for the filter.
	constexpr int HALO = 12;		// Pixels round it in the light cell. gpumesh_sign.sh has the same figure.
	constexpr size_t TEXELS_MAX = 6u * 1024u * 1024u;	// A loop with more is kept at half the size.
	constexpr int SIDE_MAX = 8192;
	constexpr int LOOP_MAX_FRAMES = 256;

	struct Picture
	{
		int X = 0, Y = 0, W = 0, H = 0;		// Its rectangle, in texels of the file from the canvas's corner.
		std::vector<uint8_t> Rgba;
		std::vector<uint8_t> Emissive;		// Empty: nothing of it shines.
	};

	inline bool Same_Picture(Picture const & a, Picture const & b)
	{
		bool const a_empty = (a.W <= 0 || a.H <= 0);
		bool const b_empty = (b.W <= 0 || b.H <= 0);
		if (a_empty && b_empty) {
			return(true);
		}
		if (a_empty || b_empty || a.X != b.X || a.Y != b.Y || a.W != b.W || a.H != b.H || a.Rgba != b.Rgba) {
			return(false);
		}
		if (a.Emissive == b.Emissive) {
			return(true);
		}
		auto const all_zero = [](std::vector<uint8_t> const & v) {
			for (uint8_t x : v) {
				if (x != 0u) {
					return(false);
				}
			}
			return(true);
		};
		return((a.Emissive.empty() && all_zero(b.Emissive)) || (b.Emissive.empty() && all_zero(a.Emissive)));
	}

	struct Layout
	{
		int X = 0, Y = 0, W = 0, H = 0;		// The box of the loop in pixels of the world, from the canvas's corner.
		int Count = 0;						// Pictures in the loop,
		int Unique = 0;						// and distinct cells stored in the texture.
		int Scale = 0;						// Texels to a pixel in the colour cells,
		int LightScale = 0;					// and in the light cells.
		int CellW = 0, CellH = 0, Columns = 0;
		int LightW = 0, LightH = 0, LightColumns = 0, LightTop = 0;
		int Width = 0, Height = 0;
		std::vector<int> Cell;				// Picture index -> unique cell index in [0, Unique).

		bool Valid(void) const { return(Count > 0 && Width > 0 && Height > 0); }

		int Cell_Of(int picture) const
		{
			return((picture >= 0 && picture < int(Cell.size())) ? Cell[size_t(picture)] : picture);
		}

		// The texel in the picture's cell where the pixel lies that is HALO to the left of and above the box: also outside of the colour cell.
		void Colour_At(int picture, float & x, float & y) const
		{
			int const cell = Cell_Of(picture);
			x = float((cell % Columns) * CellW + (MARGIN - HALO) * Scale);
			y = float((cell / Columns) * CellH + (MARGIN - HALO) * Scale);
		}
		void Light_At(int picture, float & x, float & y) const
		{
			int const cell = Cell_Of(picture);
			x = float((cell % LightColumns) * LightW);
			y = float(LightTop + (cell / LightColumns) * LightH);
		}
	};

	inline int Whole(int v, int to) { return((v + to - 1) / to * to); }

	inline bool Lay_Out(Layout & out, int scale, int largest_scale)
	{
		int const cells = (out.Unique > 0) ? out.Unique : out.Count;
		out.Scale = std::min(scale, largest_scale);
		out.LightScale = std::min(out.Scale, 2);
		// Whole steps of 8, so that a cell's coarser mips begin with a texel of its own and 4x4 BC7 blocks stay inside cells through mip 1.
		out.CellW = Whole((out.W + 2 * MARGIN) * out.Scale, 8);
		out.CellH = Whole((out.H + 2 * MARGIN) * out.Scale, 8);
		out.LightW = Whole((out.W + 2 * HALO) * out.LightScale, 8);
		out.LightH = Whole((out.H + 2 * HALO) * out.LightScale, 8);
		size_t const area = size_t(out.CellW) * size_t(out.CellH) * size_t(cells);
		int const wish = int(std::sqrt(double(area)));
		out.Columns = std::clamp((wish + out.CellW - 1) / out.CellW, 1, std::min(cells, std::max(1, SIDE_MAX / out.CellW)));
		int const rows = (cells + out.Columns - 1) / out.Columns;
		out.Width = std::max(out.Columns * out.CellW, out.LightW);
		out.LightColumns = std::clamp(out.Width / out.LightW, 1, cells);
		int const light_rows = (cells + out.LightColumns - 1) / out.LightColumns;
		out.LightTop = rows * out.CellH;
		out.Height = out.LightTop + light_rows * out.LightH;
		return(out.Width <= SIDE_MAX && out.Height <= SIDE_MAX && size_t(out.Width) * size_t(out.Height) <= TEXELS_MAX);
	}

	inline size_t Rgba8_Chain_Bytes(int width, int height)
	{
		size_t bytes = 0u;
		for (int w = width, h = height;; w = std::max(1, w / 2), h = std::max(1, h / 2)) {
			bytes += size_t(w) * size_t(h) * 4u;
			if (w == 1 && h == 1) {
				break;
			}
		}
		return(bytes);
	}

	inline size_t Bc7_Chain_Bytes(int width, int height)
	{
		size_t bytes = 0u;
		for (int w = width, h = height;; w = std::max(1, w / 2), h = std::max(1, h / 2)) {
			size_t const bw = size_t((w + 3) / 4);
			size_t const bh = size_t((h + 3) / 4);
			bytes += bw * bh * 16u;
			if (w == 1 && h == 1) {
				break;
			}
		}
		return(bytes);
	}

	// Layout from bounding box and frame count alone, without pixel payloads (used to bound incoming work before launching a thread).
	inline Layout Plan_Bounds(int x0, int y0, int x1, int y1, int count, int file_scale)
	{
		Layout out;
		if (count <= 0 || file_scale < 1 || x1 <= x0 || y1 <= y0) {
			return(Layout());
		}
		auto const down = [file_scale](int v) { return(v >= 0 ? v / file_scale : -((-v + file_scale - 1) / file_scale)); };
		out.X = down(x0);
		out.Y = down(y0);
		out.W = down(x1 + file_scale - 1) - out.X;
		out.H = down(y1 + file_scale - 1) - out.Y;
		out.Count = count;
		out.Unique = count;
		for (int scale = file_scale; scale >= 1; scale /= 2) {
			if (Lay_Out(out, scale, file_scale)) {
				return(out);
			}
		}
		return(Layout());
	}

	// Whether a sheet of `next` bytes may start when `held` bytes are on the card and `pending` bytes are already being built.
	inline bool Has_Room(size_t held, size_t pending, size_t next, size_t room_bytes, int64_t gpu_max, int64_t gpu_used)
	{
		if (next > room_bytes || pending > room_bytes - next || held > room_bytes - next - pending) {
			return(false);
		}
		if (gpu_max <= 0 || gpu_used < 0) {
			return(true);
		}
		int64_t const reserve = std::max(int64_t(512) << 20, gpu_max / 8);
		int64_t const incoming = int64_t(pending + next);
		return(gpu_max - gpu_used > reserve + incoming);
	}

	// Tier-scaled SignSheet kept VRAM budget: 128 / 192 / 256 / 384 MiB across 8 / 12 / 16 / 24 GB GPU tiers
	// (caller passes MemStats::Effective_Card_Budget_Signed so [Benchmark] CardMB is respected consistently).
	inline size_t Kept_Bytes(int64_t effective_gpu_max)
	{
		if (effective_gpu_max >= (int64_t(19456) << 20)) {
			return(size_t(384) << 20);
		}
		if (effective_gpu_max >= (int64_t(13824) << 20)) {
			return(size_t(256) << 20);
		}
		if (effective_gpu_max >= (int64_t(9728) << 20)) {
			return(size_t(192) << 20);
		}
		return(size_t(128) << 20);
	}

	// Wall-clock idle eviction window in seconds: 6 / 10 / 20 / 60 s by card tier (replaces frame-rate-dependent IDLE_PICTURES = 120).
	inline double Idle_Evict_Seconds(int64_t effective_gpu_max)
	{
		if (effective_gpu_max >= (int64_t(19456) << 20)) {
			return(60.0);
		}
		if (effective_gpu_max >= (int64_t(13824) << 20)) {
			return(20.0);
		}
		if (effective_gpu_max >= (int64_t(9728) << 20)) {
			return(10.0);
		}
		return(6.0);
	}

	// .BCS persistent SignSheet disk cache constants and mip-tail helpers.
	inline constexpr uint32_t TBCS_MAGIC = 0x53434254u;				// 'TBCS'
	inline constexpr uint32_t TBCS_VERSION = 1u;
	inline constexpr int TAIL_MAX_DIM = 128;						// Standalone <=128px BC7 low-mip tail (~16-22 KB).
	inline constexpr uint64_t BCS_DISK_CAP_BYTES = uint64_t(512) << 20;	// 512 MB LRU disk cap.
	inline constexpr uint32_t BCS_FLAG_COMPRESSED = 1u << 0;
	inline constexpr uint32_t BCS_FLAG_STEADY = 1u << 1;
	inline constexpr uint32_t BCS_FLAG_FULL_ZSTD = 1u << 2;

	inline int Mip_Count(int width, int height)
	{
		if (width <= 0 || height <= 0) {
			return(0);
		}
		int count = 1;
		for (int w = width, h = height; w > 1 || h > 1; w = std::max(1, w / 2), h = std::max(1, h / 2)) {
			++count;
		}
		return(count);
	}

	inline int Tail_Start_Mip(int width, int height, int max_tail_dim = TAIL_MAX_DIM)
	{
		if (width <= 0 || height <= 0) {
			return(0);
		}
		int mip = 0;
		for (int w = width, h = height; std::max(w, h) > max_tail_dim && (w > 1 || h > 1);
			w = std::max(1, w / 2), h = std::max(1, h / 2)) {
			++mip;
		}
		return(mip);
	}

	inline size_t Mip_Bytes(int width, int height, int mip, bool compressed)
	{
		int const mw = std::max(1, width >> mip);
		int const mh = std::max(1, height >> mip);
		if (compressed) {
			return(size_t((mw + 3) / 4) * size_t((mh + 3) / 4) * 16u);
		}
		return(size_t(mw) * size_t(mh) * 4u);
	}

	inline size_t Mip_Offset_Bytes(int width, int height, int target_mip, bool compressed)
	{
		size_t off = 0u;
		for (int m = 0; m < target_mip; ++m) {
			off += Mip_Bytes(width, height, m, compressed);
		}
		return(off);
	}

	inline size_t Tail_Chain_Bytes(int width, int height, int tail_start_mip, bool compressed)
	{
		int const mips = Mip_Count(width, height);
		size_t bytes = 0u;
		for (int m = std::max(0, tail_start_mip); m < mips; ++m) {
			bytes += Mip_Bytes(width, height, m, compressed);
		}
		return(bytes);
	}

	inline uint64_t Bcs_Fnv1a64(void const * data, size_t size, uint64_t seed = 14695981039346656037ull)
	{
		uint8_t const * const p = static_cast<uint8_t const *>(data);
		uint64_t h = seed;
		for (size_t i = 0u; i < size; ++i) {
			h ^= uint64_t(p[i]);
			h *= 1099511628211ull;
		}
		return(h);
	}

	inline std::string Normalize_Tc32_Name(std::string const & path)
	{
		size_t const slash = path.find_last_of("\\/");
		std::string name = (slash == std::string::npos) ? path : path.substr(slash + 1u);
		for (char & c : name) {
			if (c >= 'A' && c <= 'Z') {
				c = char(c - 'A' + 'a');
			}
		}
		return(name);
	}

	struct BcsKey
	{
		std::string Tc32Name;		// Normalized lowercase basename.
		int32_t First = 0;
		int32_t Last = 0;
		uint32_t PayloadCrc = 0u;
		bool UseBc7 = false;
		bool Steady = false;
		uint32_t Version = TBCS_VERSION;
	};

	inline uint64_t Bcs_Key_Hash(BcsKey const & key)
	{
		std::string const norm = Normalize_Tc32_Name(key.Tc32Name);
		uint64_t h = Bcs_Fnv1a64(norm.data(), norm.size());
		uint32_t const fields[6] = {
			uint32_t(key.First),
			uint32_t(key.Last),
			key.PayloadCrc,
			key.UseBc7 ? 1u : 0u,
			key.Steady ? 1u : 0u,
			key.Version
		};
		return(Bcs_Fnv1a64(fields, sizeof(fields), h));
	}

	struct BcsHeader
	{
		uint32_t Magic = TBCS_MAGIC;
		uint32_t Version = TBCS_VERSION;
		uint64_t KeyHash = 0u;
		uint64_t NameHash = 0u;
		uint32_t PayloadCrc = 0u;
		uint32_t Flags = 0u;
		int32_t First = 0;
		int32_t Last = 0;
		int32_t X = 0, Y = 0, W = 0, H = 0;
		int32_t Count = 0, Unique = 0, Scale = 0, LightScale = 0;
		int32_t CellW = 0, CellH = 0, Columns = 0;
		int32_t LightW = 0, LightH = 0, LightColumns = 0, LightTop = 0;
		int32_t Width = 0, Height = 0;
		float ColPsnr = 0.0f;
		float LightPsnr = 0.0f;
		uint16_t TailStartMip = 0u;
		uint16_t MipCount = 0u;
		uint32_t CellTableBytes = 0u;
		uint32_t TailRawBytes = 0u;
		uint32_t FullRawBytes = 0u;
		uint32_t FullCompBytes = 0u;
		uint64_t TailHash = 0u;
		uint64_t FullRawHash = 0u;
	};
	static_assert(sizeof(BcsHeader) == 152u, "BcsHeader size must stay stable");

	inline bool Bcs_Header_Matches_Key(BcsHeader const & hdr, BcsKey const & key)
	{
		if (hdr.Magic != TBCS_MAGIC || hdr.Version != key.Version) {
			return(false);
		}
		std::string const norm = Normalize_Tc32_Name(key.Tc32Name);
		uint64_t const name_hash = Bcs_Fnv1a64(norm.data(), norm.size());
		bool const hdr_bc7 = (hdr.Flags & BCS_FLAG_COMPRESSED) != 0u;
		bool const hdr_steady = (hdr.Flags & BCS_FLAG_STEADY) != 0u;
		return(hdr.KeyHash == Bcs_Key_Hash(key)
			&& hdr.NameHash == name_hash
			&& hdr.PayloadCrc == key.PayloadCrc
			&& hdr.First == key.First
			&& hdr.Last == key.Last
			&& hdr_steady == key.Steady
			&& (!hdr_bc7 || key.UseBc7));
	}

	inline bool Bcs_Layout_From_Header(BcsHeader const & hdr, uint8_t const * cell_bytes, size_t cell_size, Layout & out)
	{
		if (hdr.Count <= 0 || hdr.Count > LOOP_MAX_FRAMES || hdr.Unique <= 0 || hdr.Unique > hdr.Count
			|| hdr.Width <= 0 || hdr.Width > SIDE_MAX || hdr.Height <= 0 || hdr.Height > SIDE_MAX
			|| hdr.Scale <= 0 || hdr.LightScale <= 0 || hdr.Columns <= 0 || hdr.LightColumns <= 0) {
			return(false);
		}
		if (cell_size != size_t(hdr.Count) * sizeof(int32_t) || cell_bytes == nullptr) {
			return(false);
		}
		out = Layout{};
		out.X = hdr.X; out.Y = hdr.Y; out.W = hdr.W; out.H = hdr.H;
		out.Count = hdr.Count; out.Unique = hdr.Unique;
		out.Scale = hdr.Scale; out.LightScale = hdr.LightScale;
		out.CellW = hdr.CellW; out.CellH = hdr.CellH; out.Columns = hdr.Columns;
		out.LightW = hdr.LightW; out.LightH = hdr.LightH; out.LightColumns = hdr.LightColumns;
		out.LightTop = hdr.LightTop;
		out.Width = hdr.Width; out.Height = hdr.Height;
		out.Cell.resize(size_t(hdr.Count));
		for (int i = 0; i < hdr.Count; ++i) {
			int32_t c = 0;
			std::memcpy(&c, cell_bytes + size_t(i) * sizeof(int32_t), sizeof(int32_t));
			if (c < 0 || c >= hdr.Unique) {
				return(false);
			}
			out.Cell[size_t(i)] = int(c);
		}
		return(out.Valid());
	}

	// Builds a .BCS record: [BcsHeader][CellTable][Standalone <=128px raw mip tail][Compressed full mip chain].
	// `compress_fn(src, src_size, out_comp)` compresses the full mip chain (e.g. ZstdFile::Compress).
	template<class CompressFn>
	inline bool Bcs_Build_Record(BcsKey const & key, Layout const & lay, std::vector<uint8_t> const & full_texels,
		bool compressed, double col_psnr, double light_psnr, CompressFn && compress_fn, std::vector<uint8_t> & out_record)
	{
		out_record.clear();
		if (!lay.Valid() || lay.Count <= 0 || lay.Count > LOOP_MAX_FRAMES) {
			return(false);
		}
		size_t const expected_full = compressed ? Bc7_Chain_Bytes(lay.Width, lay.Height) : Rgba8_Chain_Bytes(lay.Width, lay.Height);
		if (full_texels.size() != expected_full || expected_full == 0u || expected_full > (size_t(256) << 20)) {
			return(false);
		}
		int const mip_count = Mip_Count(lay.Width, lay.Height);
		int const tail_mip = Tail_Start_Mip(lay.Width, lay.Height, TAIL_MAX_DIM);
		size_t const tail_off = Mip_Offset_Bytes(lay.Width, lay.Height, tail_mip, compressed);
		size_t const tail_bytes = expected_full - tail_off;
		if (tail_off > expected_full || tail_bytes == 0u) {
			return(false);
		}

		std::vector<uint8_t> comp_full;
		bool const use_zstd = compress_fn(full_texels.data(), full_texels.size(), comp_full) && !comp_full.empty();
		if (!use_zstd) {
			comp_full = full_texels;
		}

		std::string const norm = Normalize_Tc32_Name(key.Tc32Name);
		BcsHeader hdr{};
		hdr.Magic = TBCS_MAGIC;
		hdr.Version = key.Version;
		hdr.KeyHash = Bcs_Key_Hash(key);
		hdr.NameHash = Bcs_Fnv1a64(norm.data(), norm.size());
		hdr.PayloadCrc = key.PayloadCrc;
		hdr.Flags = (compressed ? BCS_FLAG_COMPRESSED : 0u)
			| (key.Steady ? BCS_FLAG_STEADY : 0u)
			| (use_zstd ? BCS_FLAG_FULL_ZSTD : 0u);
		hdr.First = key.First;
		hdr.Last = key.Last;
		hdr.X = lay.X; hdr.Y = lay.Y; hdr.W = lay.W; hdr.H = lay.H;
		hdr.Count = lay.Count; hdr.Unique = (lay.Unique > 0) ? lay.Unique : lay.Count;
		hdr.Scale = lay.Scale; hdr.LightScale = lay.LightScale;
		hdr.CellW = lay.CellW; hdr.CellH = lay.CellH; hdr.Columns = lay.Columns;
		hdr.LightW = lay.LightW; hdr.LightH = lay.LightH; hdr.LightColumns = lay.LightColumns;
		hdr.LightTop = lay.LightTop;
		hdr.Width = lay.Width; hdr.Height = lay.Height;
		hdr.ColPsnr = float(col_psnr);
		hdr.LightPsnr = float(light_psnr);
		hdr.TailStartMip = uint16_t(tail_mip);
		hdr.MipCount = uint16_t(mip_count);
		hdr.CellTableBytes = uint32_t(size_t(lay.Count) * sizeof(int32_t));
		hdr.TailRawBytes = uint32_t(tail_bytes);
		hdr.FullRawBytes = uint32_t(expected_full);
		hdr.FullCompBytes = uint32_t(comp_full.size());
		hdr.TailHash = Bcs_Fnv1a64(full_texels.data() + tail_off, tail_bytes);
		hdr.FullRawHash = Bcs_Fnv1a64(full_texels.data(), expected_full);

		out_record.resize(sizeof(BcsHeader) + size_t(hdr.CellTableBytes) + size_t(hdr.TailRawBytes) + size_t(hdr.FullCompBytes));
		size_t pos = 0u;
		std::memcpy(out_record.data() + pos, &hdr, sizeof(BcsHeader));
		pos += sizeof(BcsHeader);
		for (int i = 0; i < lay.Count; ++i) {
			int32_t const cell = int32_t(lay.Cell_Of(i));
			std::memcpy(out_record.data() + pos, &cell, sizeof(int32_t));
			pos += sizeof(int32_t);
		}
		std::memcpy(out_record.data() + pos, full_texels.data() + tail_off, tail_bytes);
		pos += tail_bytes;
		std::memcpy(out_record.data() + pos, comp_full.data(), comp_full.size());
		return(true);
	}

	struct BcsDecodedPrefix
	{
		BcsHeader Header;
		Layout Lay;
		std::vector<uint8_t> TailTexels;
		bool Compressed = false;
	};

	// Decodes ONLY the prefix [BcsHeader][CellTable][Standalone <=128px tail] without touching or decompressing the full chain.
	inline bool Bcs_Decode_Prefix(uint8_t const * data, size_t size, BcsKey const & key, BcsDecodedPrefix & out)
	{
		if (data == nullptr || size < sizeof(BcsHeader)) {
			return(false);
		}
		BcsHeader hdr{};
		std::memcpy(&hdr, data, sizeof(BcsHeader));
		if (!Bcs_Header_Matches_Key(hdr, key)) {
			return(false);
		}
		size_t const prefix_bytes = sizeof(BcsHeader) + size_t(hdr.CellTableBytes) + size_t(hdr.TailRawBytes);
		if (prefix_bytes > size || hdr.TailRawBytes == 0u) {
			return(false);
		}
		Layout lay;
		if (!Bcs_Layout_From_Header(hdr, data + sizeof(BcsHeader), size_t(hdr.CellTableBytes), lay)) {
			return(false);
		}
		bool const compressed = (hdr.Flags & BCS_FLAG_COMPRESSED) != 0u;
		size_t const expected_tail = Tail_Chain_Bytes(lay.Width, lay.Height, int(hdr.TailStartMip), compressed);
		if (size_t(hdr.TailRawBytes) != expected_tail) {
			return(false);
		}
		uint8_t const * const tail_ptr = data + sizeof(BcsHeader) + size_t(hdr.CellTableBytes);
		if (Bcs_Fnv1a64(tail_ptr, size_t(hdr.TailRawBytes)) != hdr.TailHash) {
			return(false);
		}
		out.Header = hdr;
		out.Lay = std::move(lay);
		out.Compressed = compressed;
		out.TailTexels.assign(tail_ptr, tail_ptr + size_t(hdr.TailRawBytes));
		return(true);
	}

	// Decodes and integrity-checks a full .BCS record (header, layout, 128px tail hash, and decompressed full mip chain).
	template<class DecompressFn>
	inline bool Bcs_Decode_Full(uint8_t const * data, size_t size, BcsKey const & key, DecompressFn && decompress_fn,
		Layout & out_lay, std::vector<uint8_t> & out_full_texels, bool & out_compressed, double & out_col_psnr, double & out_light_psnr)
	{
		BcsDecodedPrefix prefix;
		if (!Bcs_Decode_Prefix(data, size, key, prefix)) {
			return(false);
		}
		BcsHeader const & hdr = prefix.Header;
		size_t const body_off = sizeof(BcsHeader) + size_t(hdr.CellTableBytes) + size_t(hdr.TailRawBytes);
		if (body_off + size_t(hdr.FullCompBytes) != size) {
			return(false);
		}
		size_t const expected_full = prefix.Compressed
			? Bc7_Chain_Bytes(prefix.Lay.Width, prefix.Lay.Height)
			: Rgba8_Chain_Bytes(prefix.Lay.Width, prefix.Lay.Height);
		if (size_t(hdr.FullRawBytes) != expected_full || expected_full == 0u) {
			return(false);
		}
		std::vector<uint8_t> full(expected_full);
		if ((hdr.Flags & BCS_FLAG_FULL_ZSTD) != 0u) {
			if (!decompress_fn(data + body_off, size_t(hdr.FullCompBytes), full.data(), expected_full)) {
				return(false);
			}
		} else {
			if (size_t(hdr.FullCompBytes) != expected_full) {
				return(false);
			}
			std::memcpy(full.data(), data + body_off, expected_full);
		}
		if (Bcs_Fnv1a64(full.data(), expected_full) != hdr.FullRawHash) {
			return(false);
		}
		size_t const tail_off = Mip_Offset_Bytes(prefix.Lay.Width, prefix.Lay.Height, int(hdr.TailStartMip), prefix.Compressed);
		if (tail_off + prefix.TailTexels.size() != expected_full
			|| std::memcmp(full.data() + tail_off, prefix.TailTexels.data(), prefix.TailTexels.size()) != 0) {
			return(false);
		}
		out_lay = std::move(prefix.Lay);
		out_full_texels = std::move(full);
		out_compressed = prefix.Compressed;
		out_col_psnr = double(hdr.ColPsnr);
		out_light_psnr = double(hdr.LightPsnr);
		return(true);
	}

	// Engine-free LRU disk cache planner (enforces the 512 MB cap deterministically for both engine and unit tests).
	struct BcsLruEntry
	{
		uint64_t Id = 0u;
		uint64_t Bytes = 0u;
		uint64_t LastAccess = 0u;
		bool Pinned = false;
	};

	class BcsLruPlanner
	{
	public:
		explicit BcsLruPlanner(uint64_t max_bytes = BCS_DISK_CAP_BYTES) : MaxBytes(max_bytes) {}

		void Set_Max_Bytes(uint64_t max_bytes) { MaxBytes = max_bytes; }
		uint64_t Max_Bytes(void) const { return MaxBytes; }
		uint64_t Total_Bytes(void) const { return TotalBytes; }
		size_t Count(void) const { return Entries.size(); }

		void Clear(void)
		{
			Entries.clear();
			TotalBytes = 0u;
			Seq = 0u;
		}

		bool Touch(uint64_t id)
		{
			for (BcsLruEntry & e : Entries) {
				if (e.Id == id) {
					e.LastAccess = ++Seq;
					return(true);
				}
			}
			return(false);
		}

		void Set_Pinned(uint64_t id, bool pinned)
		{
			for (BcsLruEntry & e : Entries) {
				if (e.Id == id) {
					e.Pinned = pinned;
					return;
				}
			}
		}

		void Remove(uint64_t id)
		{
			for (size_t i = 0u; i < Entries.size(); ++i) {
				if (Entries[i].Id == id) {
					TotalBytes -= std::min(TotalBytes, Entries[i].Bytes);
					Entries[i] = Entries.back();
					Entries.pop_back();
					return;
				}
			}
		}

		// Inserts or updates `id` with `bytes`, returning IDs of evicted oldest unpinned entries to fit under MaxBytes.
		std::vector<uint64_t> Put(uint64_t id, uint64_t bytes)
		{
			std::vector<uint64_t> victims;
			for (BcsLruEntry & e : Entries) {
				if (e.Id == id) {
					TotalBytes -= std::min(TotalBytes, e.Bytes);
					e.Bytes = bytes;
					e.LastAccess = ++Seq;
					TotalBytes += bytes;
					Collect_Victims(id, victims);
					return(victims);
				}
			}
			Entries.push_back(BcsLruEntry{ id, bytes, ++Seq, false });
			TotalBytes += bytes;
			Collect_Victims(id, victims);
			return(victims);
		}

	private:
		void Collect_Victims(uint64_t keep_id, std::vector<uint64_t> & victims)
		{
			while (TotalBytes > MaxBytes) {
				size_t best = Entries.size();
				for (size_t i = 0u; i < Entries.size(); ++i) {
					if (Entries[i].Id == keep_id || Entries[i].Pinned) {
						continue;
					}
					if (best == Entries.size() || Entries[i].LastAccess < Entries[best].LastAccess) {
						best = i;
					}
				}
				if (best == Entries.size()) {
					break;
				}
				victims.push_back(Entries[best].Id);
				TotalBytes -= std::min(TotalBytes, Entries[best].Bytes);
				Entries[best] = Entries.back();
				Entries.pop_back();
			}
		}

		uint64_t MaxBytes = BCS_DISK_CAP_BYTES;
		uint64_t TotalBytes = 0u;
		uint64_t Seq = 0u;
		std::vector<BcsLruEntry> Entries;
	};

	constexpr unsigned NO_ROOM_HOLD = 600u;	// Pictures to hold off after Has_Room fails, preventing flipping on tight cards.
	inline bool Loop_Range_Valid(int first, int last)
	{
		return(first >= 0 && last > first && last - first <= LOOP_MAX_FRAMES);
	}

	inline bool Room_Hold_Active(bool had_no_room, unsigned picture, unsigned last_no_room, unsigned hold = NO_ROOM_HOLD)
	{
		return(had_no_room && (picture - last_no_room) < hold);
	}

	// Worker count: a quarter of processor threads, up to 8 while loading a match and 2 to 4 during play.
	inline size_t Worker_Count(unsigned hw_threads, bool loading)
	{
		unsigned const quarter = hw_threads / 4u;
		return(size_t(std::clamp(quarter, 2u, loading ? 8u : 4u)));
	}

	// Priority of a queued sign sheet request: signs in view go before look-ahead signs, which go before stale ones.
	enum class Priority : uint8_t
	{
		InView = 0,
		Ahead = 1,
		Stale = 2
	};

	struct RequestRank
	{
		Priority Tier = Priority::Stale;
		unsigned Asked = 0u;
		float Away = 0.0f;
		size_t Estimate = 0u;
		uint64_t Seq = 0u;
	};

	// True when request `a` should run before `b`.
	// In-view: newest ask wins (within a 2-picture window, largest sheet first to minimize makespan across workers).
	// Ahead / stale: nearest to view first, then smaller sheets first.
	inline bool Higher_Priority(RequestRank const & a, RequestRank const & b)
	{
		if (a.Tier != b.Tier) {
			return(uint8_t(a.Tier) < uint8_t(b.Tier));
		}
		if (a.Tier == Priority::InView) {
			unsigned const a_bucket = a.Asked / 2u;
			unsigned const b_bucket = b.Asked / 2u;
			if (a_bucket != b_bucket) {
				return(a_bucket > b_bucket);
			}
			if (a.Estimate != b.Estimate) {
				return(a.Estimate > b.Estimate);
			}
			return(a.Seq < b.Seq);
		}
		if (a.Away != b.Away) {
			return(a.Away < b.Away);
		}
		if (a.Estimate != b.Estimate) {
			return(a.Estimate < b.Estimate);
		}
		return(a.Seq < b.Seq);
	}

	// Out-of-view preload and look-ahead stop at Kept_Bytes so they never trigger eviction thrashing.
	inline bool Ahead_Fits_Kept(size_t held, size_t pending, size_t next, size_t kept_bytes)
	{
		return(next <= kept_bytes && pending <= kept_bytes - next && held <= kept_bytes - next - pending);
	}

	// Finished sheets from a previous theatre are freed before the new match plans its pages.
	inline bool Should_Release_On_Theater_Change(size_t bytes, bool in_flight, unsigned asked, unsigned match_start)
	{
		return(bytes > 0u && !in_flight && asked < match_start);
	}

	// Fixed room on the sprite page for 2x stand-in frames of waiting signs (~24 MiB at 6 bytes/texel).
	constexpr size_t STAND_IN_PAGE_TEXELS = size_t(4) << 20;

	inline bool Stand_In_Page_Fits(size_t used_texels, size_t need_texels, size_t limit_texels = STAND_IN_PAGE_TEXELS)
	{
		return(need_texels <= limit_texels && used_texels <= limit_texels - need_texels);
	}

	// Maps a TC32 emissive byte with the same smoothstep(0.06, 0.14, e) curve as gpumesh_sign.sh so a waiting
	// sign stand-in drawn through GpuSprite_Set_Glow matches the sheet's self-lit brightness without a shader change.
	inline uint8_t Stand_In_Emissive(uint8_t raw)
	{
		float const e = float(raw) / 255.0f;
		float const t = std::clamp((e - 0.06f) / (0.14f - 0.06f), 0.0f, 1.0f);
		float const s = t * t * (3.0f - 2.0f * t);
		return(uint8_t(std::clamp(s, 0.0f, 1.0f) * 255.0f + 0.5f));
	}

	// Night grade compensation for a waiting sign stand-in drawn through fs_gpusprite.sc GpuSprite_Set_Glow.
	// Matches gpumesh_common.sh Mesh_Own_Light (pre-dividing by GpuPost_World_Grade, renormalized to <= 1) so
	// pink, teal, yellow and white signs keep their sheet colours after GpuPost_Submit_Grade without a shader change.
	struct StandInLook
	{
		bool Active = false;
		float Grade[3] = { 1.0f, 1.0f, 1.0f };
		float Level = 0.0f;		// Night glow weight in [0, 1] (GpuSprite_Set_Glow code / 63).
		float Factor = 0.0f;	// Glow brightness factor in [0, 2] (1.28 * Level).
	};

	// Packs a StandInLook into a cache key (0 inactive; bit 0 active; quantized grade/level/factor when colour compensation is active).
	inline uint32_t Stand_In_Key(StandInLook const & look)
	{
		if (!look.Active) {
			return(0u);
		}
		uint32_t key = 1u;
		bool const tinted = std::abs(look.Grade[0] - 1.0f) >= 1.0e-3f
			|| std::abs(look.Grade[1] - 1.0f) >= 1.0e-3f
			|| std::abs(look.Grade[2] - 1.0f) >= 1.0e-3f;
		if (look.Level > 0.5f && look.Factor > 0.0f && tinted) {
			auto const q_grade = [](float g) {
				return(uint32_t(std::clamp(int(std::floor((std::clamp(g, 0.4f, 1.9f) - 0.4f) / 1.5f * 63.0f + 0.5f)), 0, 63)));
			};
			uint32_t const lv = uint32_t(std::clamp(int(std::floor(std::clamp(look.Level, 0.0f, 1.0f) * 63.0f + 0.5f)), 0, 63));
			uint32_t const fac = uint32_t(std::clamp(int(std::floor(std::clamp(look.Factor, 0.0f, 2.0f) * 31.5f + 0.5f)), 0, 63));
			key |= (q_grade(look.Grade[0]) << 1)
				| (q_grade(look.Grade[1]) << 7)
				| (q_grade(look.Grade[2]) << 13)
				| (lv << 19)
				| (fac << 25);
		}
		return(key);
	}

	// Pre-compensates one waiting stand-in pixel (r, g, b) with thresholded emissive `s_em` (from Stand_In_Emissive)
	// so fs_gpusprite.sc's `min(base * (s_em * Factor), 1)` followed by GpuPost_Submit_Grade (`* Grade`) matches Mesh_Own_Light.
	inline void Stand_In_Colour(uint8_t & r, uint8_t & g, uint8_t & b, uint8_t s_em, StandInLook const & look)
	{
		if (!look.Active || s_em == 0u || look.Level <= 0.5f || look.Factor <= 0.0f) {
			return;
		}
		float const g0 = std::clamp(look.Grade[0], 0.4f, 1.9f);
		float const g1 = std::clamp(look.Grade[1], 0.4f, 1.9f);
		float const g2 = std::clamp(look.Grade[2], 0.4f, 1.9f);
		if (std::abs(g0 - 1.0f) < 1.0e-3f && std::abs(g1 - 1.0f) < 1.0e-3f && std::abs(g2 - 1.0f) < 1.0e-3f) {
			return;
		}
		float const se = float(s_em) / 255.0f;
		float const given = se * std::clamp(look.Level, 0.0f, 1.0f);
		float const t = std::clamp((given - 0.5f) / 0.5f, 0.0f, 1.0f);
		float const share = t * t * (3.0f - 2.0f * t);
		if (share <= 0.0f) {
			return;
		}
		float const em = se * look.Factor;
		if (em <= 1.0e-4f) {
			return;
		}
		float const lr = std::min((float(r) / 255.0f) * em, 1.0f);
		float const lg = std::min((float(g) / 255.0f) * em, 1.0f);
		float const lb = std::min((float(b) / 255.0f) * em, 1.0f);
		float const kr = lr / g0;
		float const kg = lg / g1;
		float const kb = lb / g2;
		float const inv_norm = 1.0f / std::max({ kr, kg, kb, 1.0f });
		float const wr = lr + (kr * inv_norm - lr) * share;
		float const wg = lg + (kg * inv_norm - lg) * share;
		float const wb = lb + (kb * inv_norm - lb) * share;
		float const inv_em = 1.0f / em;
		r = uint8_t(std::clamp(wr * inv_em, 0.0f, 1.0f) * 255.0f + 0.5f);
		g = uint8_t(std::clamp(wg * inv_em, 0.0f, 1.0f) * 255.0f + 0.5f);
		b = uint8_t(std::clamp(wb * inv_em, 0.0f, 1.0f) * 255.0f + 0.5f);
	}

	// Whole rows (or whole 4x4 block rows for BC7) of one mip of a sheet, and where they lie in its bytes (mips tight behind one another).
	struct Slice
	{
		int Mip = 0, Y = 0, Width = 0, Rows = 0;
		size_t At = 0u, Bytes = 0u;
	};

	// Walks a sheet in slices of at most `most` bytes, but one row (or one 4x4 block row for BC7) at least. Rows is 0 behind the last one.
	// For BC7, Width, Y, and Rows are multiples of 4 (minimum 4x4 on sub-block tail mips) as required by D3D11/D3D12 block-compressed updates.
	inline Slice Next_Slice(int width, int height, Slice const & last, size_t most, bool compressed = false)
	{
		Slice next;
		next.Mip = last.Mip;
		next.Y = last.Y + last.Rows;
		next.At = last.At + last.Bytes;
		if (!compressed) {
			if (next.Y >= std::max(1, height >> next.Mip)) {
				if ((width >> next.Mip) <= 1 && (height >> next.Mip) <= 1) {
					return(next);
				}
				++next.Mip;
				next.Y = 0;
			}
			next.Width = std::max(1, width >> next.Mip);
			size_t const row = size_t(next.Width) * 4u;
			next.Rows = std::min(std::max(1, height >> next.Mip) - next.Y, std::max(1, int(most / row)));
			next.Bytes = row * size_t(next.Rows);
			return(next);
		}
		int mh = std::max(1, height >> next.Mip);
		int bh = (mh + 3) / 4;
		if (next.Y >= bh * 4) {
			if ((width >> next.Mip) <= 1 && (height >> next.Mip) <= 1) {
				return(next);
			}
			++next.Mip;
			next.Y = 0;
			mh = std::max(1, height >> next.Mip);
			bh = (mh + 3) / 4;
		}
		int const mw = std::max(1, width >> next.Mip);
		int const bw = (mw + 3) / 4;
		next.Width = bw * 4;
		size_t const block_row = size_t(bw) * 16u;
		int const block_rows = std::min(bh - next.Y / 4, std::max(1, int(most / block_row)));
		next.Rows = block_rows * 4;
		next.Bytes = block_row * size_t(block_rows);
		return(next);
	}

	// True when a .TC32 file path belongs to a Tokyo NeonFlicker overlay (TK*_AN, TK*_AD, or modular neon TKAN_*),
	// excluding broadcast/billboard screens (_BN/_BD/_WN/_WD and TKAN_JUMB/AKIB/WTHR/W3NN/GDIP) and station/port anims.
	inline bool Is_Tokyo_Neon_File(std::string const & path)
	{
		size_t const slash = path.find_last_of("\\/");
		std::string name = (slash == std::string::npos) ? path : path.substr(slash + 1u);
		for (char & c : name) {
			if (c >= 'a' && c <= 'z') {
				c = char(c - 'a' + 'A');
			}
		}
		static constexpr char kSuffix[] = ".TKY.TC32";
		size_t const suf_len = sizeof(kSuffix) - 1u;
		if (name.size() <= suf_len || name.compare(name.size() - suf_len, suf_len, kSuffix) != 0) {
			return(false);
		}
		std::string const stem = name.substr(0u, name.size() - suf_len);
		if (stem.size() >= 5u && stem.compare(0u, 2u, "TK") == 0) {
			if (stem.compare(stem.size() - 3u, 3u, "_AN") == 0 || stem.compare(stem.size() - 3u, 3u, "_AD") == 0) {
				return(true);
			}
		}
		if (stem.size() <= 5u || stem.compare(0u, 5u, "TKAN_") != 0) {
			return(false);
		}
		static char const * const kModularNeon[] = {
			"TKAN_BARB", "TKAN_CHEV", "TKAN_CRWN", "TKAN_GDIB", "TKAN_GDIH", "TKAN_GOLD", "TKAN_GRID",
			"TKAN_HOSP", "TKAN_ICAR", "TKAN_ICCF", "TKAN_ICCK", "TKAN_ICRM", "TKAN_KOBN", "TKAN_LANTR",
			"TKAN_MARQ", "TKAN_NV1A", "TKAN_NV1B", "TKAN_NV1C", "TKAN_NV1D", "TKAN_NV1E", "TKAN_NV1F",
			"TKAN_NV1G", "TKAN_NV1H", "TKAN_NV1I", "TKAN_NV1J", "TKAN_NV2A", "TKAN_NV2B", "TKAN_NV2C",
			"TKAN_NV2D", "TKAN_NV2E", "TKAN_PACH", "TKAN_PRKP", "TKAN_SCRB", "TKAN_STNB", "TKAN_STRB",
			"TKAN_TICK"
		};
		for (char const * base : kModularNeon) {
			size_t const blen = std::char_traits<char>::length(base);
			if (stem.size() == blen && stem.compare(0u, blen, base) == 0) {
				return(true);
			}
			if (stem.size() == blen + 1u && stem[blen] == 'D' && stem.compare(0u, blen, base) == 0) {
				return(true);
			}
		}
		return(false);
	}

	// Collapses a multi-frame neon scanning/chasing loop into one evenly lit steady picture.
	// Uses the k-th brightest sample per pixel (k = max(1, N/6) for N >= 3) so spatial chase troughs
	// fill cleanly to uniform neon while single-frame sheen/spark spikes and damaged dead bands stay restrained.
	inline Picture Collapse_Steady(std::vector<Picture> const & loop)
	{
		if (loop.empty()) {
			return(Picture());
		}
		if (loop.size() == 1u) {
			return(loop[0]);
		}
		int x0 = 1 << 20, y0 = 1 << 20, x1 = -(1 << 20), y1 = -(1 << 20);
		bool has_emissive = false;
		for (Picture const & p : loop) {
			if (p.W > 0 && p.H > 0 && p.Rgba.size() >= size_t(p.W) * size_t(p.H) * 4u) {
				x0 = std::min(x0, p.X);
				y0 = std::min(y0, p.Y);
				x1 = std::max(x1, p.X + p.W);
				y1 = std::max(y1, p.Y + p.H);
				if (p.Emissive.size() >= size_t(p.W) * size_t(p.H)) {
					has_emissive = true;
				}
			}
		}
		if (x1 <= x0 || y1 <= y0) {
			return(Picture());
		}
		Picture out;
		out.X = x0;
		out.Y = y0;
		out.W = x1 - x0;
		out.H = y1 - y0;
		size_t const total = size_t(out.W) * size_t(out.H);
		out.Rgba.assign(total * 4u, 0u);
		if (has_emissive) {
			out.Emissive.assign(total, 0u);
		}
		struct Sample
		{
			uint32_t Score = 0u;
			uint8_t R = 0u, G = 0u, B = 0u, A = 0u, E = 0u;
		};
		size_t const n = loop.size();
		size_t const pick_rank = (n >= 3u) ? std::min(n - 1u, std::max<size_t>(1u, n / 6u)) : 0u;
		std::vector<Sample> samples(n);
		for (int gy = y0; gy < y1; ++gy) {
			for (int gx = x0; gx < x1; ++gx) {
				size_t lit = 0u;
				for (size_t f = 0u; f < n; ++f) {
					Picture const & p = loop[f];
					Sample s{};
					if (p.W > 0 && p.H > 0 && gx >= p.X && gx < p.X + p.W && gy >= p.Y && gy < p.Y + p.H
						&& p.Rgba.size() >= size_t(p.W) * size_t(p.H) * 4u) {
						size_t const at = size_t(gy - p.Y) * size_t(p.W) + size_t(gx - p.X);
						uint8_t const * const c = &p.Rgba[at * 4u];
						if (c[3] > 0u) {
							uint8_t const e = (p.Emissive.size() > at) ? p.Emissive[at] : 0u;
							uint32_t const luma = (77u * uint32_t(c[0]) + 150u * uint32_t(c[1]) + 29u * uint32_t(c[2])) >> 8;
							s.Score = uint32_t(e) * 512u + luma * uint32_t(c[3]) + 1u;
							s.R = c[0];
							s.G = c[1];
							s.B = c[2];
							s.A = c[3];
							s.E = e;
							++lit;
						}
					}
					samples[f] = s;
				}
				if (lit == 0u) {
					continue;
				}
				std::nth_element(samples.begin(), samples.begin() + std::ptrdiff_t(pick_rank), samples.end(),
					[](Sample const & a, Sample const & b) { return(a.Score > b.Score); });
				Sample const & chosen = samples[pick_rank];
				if (chosen.A > 0u) {
					size_t const dst = size_t(gy - y0) * size_t(out.W) + size_t(gx - x0);
					out.Rgba[dst * 4u + 0u] = chosen.R;
					out.Rgba[dst * 4u + 1u] = chosen.G;
					out.Rgba[dst * 4u + 2u] = chosen.B;
					out.Rgba[dst * 4u + 3u] = chosen.A;
					if (has_emissive) {
						out.Emissive[dst] = chosen.E;
					}
				}
			}
		}
		return(out);
	}

	// Single-cell layout for a steady collapsed neon picture, mapping all `frame_count` frames of the original loop to cell 0.
	inline Layout Plan_Steady(Picture const & steady, int frame_count, int file_scale)
	{
		if (steady.W <= 0 || steady.H <= 0 || frame_count <= 0 || file_scale < 1) {
			return(Layout());
		}
		Layout out = Plan_Bounds(steady.X, steady.Y, steady.X + steady.W, steady.Y + steady.H, 1, file_scale);
		if (!out.Valid()) {
			return(Layout());
		}
		out.Count = frame_count;
		out.Unique = 1;
		out.Cell.assign(size_t(frame_count), 0);
		return(out);
	}

	// The layout of a loop, at the art's own scale if there is room for it. Equal pictures share one cell.
	// Not Valid when nothing is drawn in it or it is too large.
	inline Layout Plan(std::vector<Picture> const & loop, int file_scale)
	{
		Layout out;
		int x0 = 1 << 20, y0 = 1 << 20, x1 = -(1 << 20), y1 = -(1 << 20);
		for (Picture const & p : loop) {
			if (p.W > 0 && p.H > 0) {
				x0 = std::min(x0, p.X);
				y0 = std::min(y0, p.Y);
				x1 = std::max(x1, p.X + p.W);
				y1 = std::max(y1, p.Y + p.H);
			}
		}
		if (loop.empty() || file_scale < 1 || x1 <= x0 || y1 <= y0) {
			return(Layout());
		}
		auto const down = [file_scale](int v) { return(v >= 0 ? v / file_scale : -((-v + file_scale - 1) / file_scale)); };
		out.X = down(x0);
		out.Y = down(y0);
		out.W = down(x1 + file_scale - 1) - out.X;
		out.H = down(y1 + file_scale - 1) - out.Y;
		out.Count = int(loop.size());
		out.Cell.assign(loop.size(), -1);
		std::vector<size_t> unique_src;
		unique_src.reserve(loop.size());
		for (size_t i = 0; i < loop.size(); ++i) {
			int matched = -1;
			for (size_t u = 0; u < unique_src.size(); ++u) {
				if (Same_Picture(loop[i], loop[unique_src[u]])) {
					matched = int(u);
					break;
				}
			}
			if (matched < 0) {
				matched = int(unique_src.size());
				unique_src.push_back(i);
			}
			out.Cell[i] = matched;
		}
		out.Unique = int(unique_src.size());
		for (int scale = file_scale; scale >= 1; scale /= 2) {
			if (Lay_Out(out, scale, file_scale)) {
				return(out);
			}
		}
		return(Layout());
	}

	// Blurs four planes with a box of 2 r + 1 texels, along rows and then columns.
	inline void Box_Blur(std::vector<float> & v, int w, int h, int planes, int r)
	{
		if (r < 1) {
			return;
		}
		std::vector<float> line(size_t(std::max(w, h)));
		float const part = 1.0f / float(2 * r + 1);
		auto const run = [&](size_t at, size_t step, int n) {
			float sum = 0.0f;
			for (int i = 0; i < n; i++) {
				line[size_t(i)] = v[at + size_t(i) * step];
			}
			for (int i = 0; i <= std::min(r, n - 1); i++) {
				sum += line[size_t(i)];
			}
			for (int i = 0; i < n; i++) {
				v[at + size_t(i) * step] = sum * part;
				if (i + r + 1 < n) {
					sum += line[size_t(i + r + 1)];
				}
				if (i - r >= 0) {
					sum -= line[size_t(i - r)];
				}
			}
		};
		for (int p = 0; p < planes; p++) {
			for (int y = 0; y < h; y++) {
				run(size_t(y) * size_t(w) * size_t(planes) + size_t(p), size_t(planes), w);
			}
			for (int x = 0; x < w; x++) {
				run(size_t(x) * size_t(planes) + size_t(p), size_t(w) * size_t(planes), h);
			}
		}
	}

	// One texel of a picture at the size `block` texels of the file make one: colour times cover, cover, and light times cover.
	struct Mean
	{
		float R = 0.0f, G = 0.0f, B = 0.0f, A = 0.0f, E = 0.0f;
	};

	inline Mean Mean_At(Picture const & p, int x, int y, int block)
	{
		Mean m;
		for (int j = std::max(y, p.Y); j < std::min(y + block, p.Y + p.H); j++) {
			for (int i = std::max(x, p.X); i < std::min(x + block, p.X + p.W); i++) {
				size_t const at = size_t(j - p.Y) * size_t(p.W) + size_t(i - p.X);
				uint8_t const * const c = &p.Rgba[at * 4u];
				float const a = float(c[3]) / 255.0f;
				m.R += float(c[0]) * a;
				m.G += float(c[1]) * a;
				m.B += float(c[2]) * a;
				m.A += a;
				m.E += (p.Emissive.empty() ? 0.0f : float(p.Emissive[at]) / 255.0f) * a;
			}
		}
		float const k = 1.0f / float(block * block);
		return(Mean{ m.R * k / 255.0f, m.G * k / 255.0f, m.B * k / 255.0f, m.A * k, m.E * k });
	}

	inline uint8_t Byte(float v) { return(uint8_t(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f)); }

	// How much of the light falls close beside what shines, and how much farther out.
	constexpr float HALO_NEAR = 0.60f;
	constexpr float HALO_FAR = 1.10f;

	// The texture, RGBA8 with all its mips behind one another.
	inline std::vector<uint8_t> Paint(Layout const & lay, std::vector<Picture> const & loop, int file_scale)
	{
		std::vector<uint8_t> out(Rgba8_Chain_Bytes(lay.Width, lay.Height), 0);
		int const cells = (lay.Unique > 0) ? lay.Unique : lay.Count;
		std::vector<uint8_t> painted(size_t(cells), 0u);
		int const block = std::max(1, file_scale / lay.Scale);
		int const light_block = std::max(1, file_scale / lay.LightScale);
		int const lw = lay.LightW, lh = lay.LightH;
		std::vector<float> near_by, far_off, gives;
		for (int f = 0; f < lay.Count; f++) {
			int const cell = lay.Cell_Of(f);
			if (cell < 0 || cell >= cells || painted[size_t(cell)] != 0u || f >= int(loop.size())) {
				continue;
			}
			painted[size_t(cell)] = 1u;
			Picture const & p = loop[size_t(f)];
			if (p.W <= 0 || p.H <= 0) {
				continue;
			}
			int const cx = (cell % lay.Columns) * lay.CellW, cy = (cell / lay.Columns) * lay.CellH;
			int const c_ox = (lay.X - MARGIN) * file_scale, c_oy = (lay.Y - MARGIN) * file_scale;
			int const c_w = (lay.W + 2 * MARGIN) * lay.Scale, c_h = (lay.H + 2 * MARGIN) * lay.Scale;
			int const cy0 = (p.Y > c_oy) ? std::min(c_h, (p.Y - c_oy) / block) : 0;
			int const cy1 = (p.Y + p.H > c_oy) ? std::min(c_h, (p.Y + p.H - c_oy + block - 1) / block) : 0;
			int const cx0 = (p.X > c_ox) ? std::min(c_w, (p.X - c_ox) / block) : 0;
			int const cx1 = (p.X + p.W > c_ox) ? std::min(c_w, (p.X + p.W - c_ox + block - 1) / block) : 0;
			for (int y = cy0; y < cy1; y++) {
				for (int x = cx0; x < cx1; x++) {
					Mean const m = Mean_At(p, c_ox + x * block, c_oy + y * block, block);
					if (m.A > 0.0f) {
						uint8_t * const t = &out[(size_t(cy + y) * size_t(lay.Width) + size_t(cx + x)) * 4u];
						t[0] = Byte(m.R);
						t[1] = Byte(m.G);
						t[2] = Byte(m.B);
						t[3] = Byte(m.A);
					}
				}
			}

			near_by.assign(size_t(lw) * size_t(lh) * 3u, 0.0f);
			gives.assign(size_t(lw) * size_t(lh), -1.0f);
			int const l_ox = (lay.X - HALO) * file_scale, l_oy = (lay.Y - HALO) * file_scale;
			int const l_w = (lay.W + 2 * HALO) * lay.LightScale, l_h = (lay.H + 2 * HALO) * lay.LightScale;
			int const ly0 = (p.Y > l_oy) ? std::min(l_h, (p.Y - l_oy) / light_block) : 0;
			int const ly1 = (p.Y + p.H > l_oy) ? std::min(l_h, (p.Y + p.H - l_oy + light_block - 1) / light_block) : 0;
			int const lx0 = (p.X > l_ox) ? std::min(l_w, (p.X - l_ox) / light_block) : 0;
			int const lx1 = (p.X + p.W > l_ox) ? std::min(l_w, (p.X + p.W - l_ox + light_block - 1) / light_block) : 0;
			for (int y = ly0; y < ly1; y++) {
				for (int x = lx0; x < lx1; x++) {
					Mean const m = Mean_At(p, l_ox + x * light_block, l_oy + y * light_block, light_block);
					if (m.A > 0.02f) {
						size_t const at = size_t(y) * size_t(lw) + size_t(x);
						gives[at] = m.E / m.A;
						for (int c = 0; c < 3; c++) {
							near_by[at * 3u + size_t(c)] = ((c == 0) ? m.R : (c == 1) ? m.G : m.B) * gives[at];
						}
					}
				}
			}
			far_off = near_by;
			for (int k = 0; k < 3; k++) {
				Box_Blur(near_by, lw, lh, 3, lay.LightScale);			// About 1.7 pixels,
				Box_Blur(far_off, lw, lh, 3, 2 * lay.LightScale + 1);	// and 5.
			}
			float top_x = 0.0f, top_y = 0.0f;
			lay.Light_At(f, top_x, top_y);
			for (int y = 0; y < lh; y++) {
				for (int x = 0; x < lw; x++) {
					size_t const at = size_t(y) * size_t(lw) + size_t(x);
					// Beside the art its neighbours tell, so that the filter does not take from the light of its rim.
					float g = gives[at];
					for (int k = 0; k < 9 && gives[at] < 0.0f; k++) {
						int const i = x + k % 3 - 1, j = y + k / 3 - 1;
						if (i >= 0 && j >= 0 && i < lw && j < lh) {
							g = std::max(g, gives[size_t(j) * size_t(lw) + size_t(i)]);
						}
					}
					// It has died away at the rim of the cell.
					float const rim = std::clamp(float(std::min({ x, y, (lay.W + 2 * HALO) * lay.LightScale - 1 - x, (lay.H + 2 * HALO) * lay.LightScale - 1 - y })) / float(4 * lay.LightScale), 0.0f, 1.0f);
					uint8_t * const t = &out[(size_t(int(top_y) + y) * size_t(lay.Width) + size_t(int(top_x) + x)) * 4u];
					for (size_t c = 0; c < 3u; c++) {
						t[c] = Byte((near_by[at * 3u + c] * HALO_NEAR + far_off[at * 3u + c] * HALO_FAR) * rim);
					}
					t[3] = Byte(std::max(g, 0.0f));
				}
			}
		}

		uint8_t const * from = out.data();
		for (int w = lay.Width, h = lay.Height; w > 1 || h > 1;) {
			int const nw = std::max(1, w / 2), nh = std::max(1, h / 2);
			uint8_t * const to = const_cast<uint8_t *>(from) + size_t(w) * size_t(h) * 4u;
			for (int y = 0; y < nh; y++) {
				for (int x = 0; x < nw; x++) {
					int const x1 = std::min(2 * x + 1, w - 1), y1 = std::min(2 * y + 1, h - 1);
					for (int c = 0; c < 4; c++) {
						auto const at = [&](int i, int j) { return(int(from[(size_t(j) * size_t(w) + size_t(i)) * 4u + size_t(c)])); };
						to[(size_t(y) * size_t(nw) + size_t(x)) * 4u + size_t(c)] = uint8_t((at(2 * x, 2 * y) + at(x1, 2 * y) + at(2 * x, y1) + at(x1, y1) + 2) / 4);
					}
				}
			}
			from = to;
			w = nw;
			h = nh;
		}
		return(out);
	}
}
