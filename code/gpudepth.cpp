/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "gpudepth.h"

#ifndef GPUDEPTH_CPU_ONLY
#include "gamedirs.h"
#include <bgfx/bgfx.h>
#include <filesystem>
#include <fstream>
#include <list>
#include <unordered_map>
#endif

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace GpuDepth {
namespace {

constexpr uint32_t MAX_BLOCK = 64u * 1024u * 1024u;

template<typename T>
T Read(uint8_t const * p)
{
	T value;
	std::memcpy(&value, p, sizeof(value));
	return value;
}


bool Valid_Entry(Entry const & e)
{
	return e.CanvasW && e.CanvasH && e.Frames && e.Raw >= 16u * e.Frames && e.Raw <= MAX_BLOCK
		&& e.Packed && e.Packed <= MAX_BLOCK
		&& ((e.Codec == 0 && e.Raw == e.Packed) || e.Codec == 2 || e.Codec == 4);
}


bool Unpack(uint8_t codec, std::span<uint8_t const> src, std::vector<uint8_t> & dst)
{
	if (codec == 0) {
		std::memcpy(dst.data(), src.data(), dst.size());
		return true;
	}
	using Expand = LONG (NTAPI *)(USHORT, PUCHAR, ULONG, PUCHAR, ULONG, PULONG, PVOID);
	using Workspace = LONG (NTAPI *)(USHORT, PULONG, PULONG);
	static auto const nt = GetModuleHandleA("ntdll.dll");
	if (!nt) return false;
	static auto const expand = reinterpret_cast<Expand>(reinterpret_cast<void *>(GetProcAddress(nt, "RtlDecompressBufferEx")));
	static auto const workspace = reinterpret_cast<Workspace>(reinterpret_cast<void *>(GetProcAddress(nt, "RtlGetCompressionWorkSpaceSize")));
	ULONG compression = 0, scratch = 0, written = 0;
	if (!expand || !workspace || workspace(codec, &compression, &scratch) != 0) return false;
	std::vector<uint8_t> work(std::max(1ul, scratch));
	return expand(codec, dst.data(), ULONG(dst.size()), const_cast<PUCHAR>(src.data()), ULONG(src.size()),
		&written, work.data()) == 0 && written == dst.size();
}

} // namespace


bool Parse_Header(std::span<uint8_t const> bytes, uint64_t file_size, Header & out)
{
	out = {};
	if (bytes.size() < HEADER_BYTES || std::memcmp(bytes.data(), "DEPM", 4) || Read<uint32_t>(&bytes[4]) != 1) return false;
	Header h{Read<uint32_t>(&bytes[8]), Read<uint32_t>(&bytes[12])};
	if (h.Count > 65535 || h.IndexOffset < HEADER_BYTES || uint64_t(h.IndexOffset) + h.Count * ENTRY_BYTES != file_size) return false;
	out = h;
	return true;
}


bool Parse_Index(Header const & header, std::span<uint8_t const> index, std::vector<Entry> & out)
{
	out.clear();
	if (header.Count > 65535 || index.size() != header.Count * ENTRY_BYTES) return false;
	std::vector<Entry> entries;
	uint32_t end = HEADER_BYTES;
	for (size_t i = 0; i < index.size(); i += ENTRY_BYTES) {
		auto const * p = &index[i];
		auto const * name = reinterpret_cast<char const *>(p);
		Entry e;
		e.Name.assign(name, std::find(name, name + 32, '\0'));
		e.Offset = Read<uint32_t>(p + 32);
		e.Packed = Read<uint32_t>(p + 36);
		e.Raw = Read<uint32_t>(p + 40);
		e.CanvasW = Read<uint16_t>(p + 44);
		e.CanvasH = Read<uint16_t>(p + 46);
		e.Frames = Read<uint16_t>(p + 48);
		e.Category = p[50];
		e.Codec = p[51];
		e.Flags = Read<uint32_t>(p + 52);
		if (e.Name.empty() || !Valid_Entry(e) || e.Offset < end || e.Offset > header.IndexOffset
			|| e.Packed > header.IndexOffset - e.Offset) return false;
		end = e.Offset + e.Packed;
		entries.push_back(std::move(e));
	}
	out = std::move(entries);
	return true;
}


bool Decode_Block(Entry const & entry, std::span<uint8_t const> packed, Block & out)
{
	out = {};
	if (!Valid_Entry(entry) || packed.size() != entry.Packed) return false;
	Block block;
	block.RGBA.resize(entry.Raw);
	if (!Unpack(entry.Codec, packed, block.RGBA)) return false;
	size_t at = 0;
	for (unsigned i = 0; i < entry.Frames; ++i) {
		if (entry.Raw - at < 16) return false;
		auto const * p = &block.RGBA[at];
		at += 16;
		int const x = Read<int16_t>(p), y = Read<int16_t>(p + 2);
		uint16_t const w = Read<uint16_t>(p + 4), h = Read<uint16_t>(p + 6);
		float const near_z = Read<float>(p + 8), far_z = Read<float>(p + 12);
		if (x < 0 || y < 0 || x + w > entry.CanvasW || y + h > entry.CanvasH || (w == 0) != (h == 0)
			|| !std::isfinite(near_z) || !std::isfinite(far_z) || near_z > far_z
			|| uint32_t(w) * h > (entry.Raw - at) / 4) return false;
		block.Frames.push_back({uint16_t(x), uint16_t(y), w, h, near_z, far_z, uint32_t(at)});
		at += size_t(w) * h * 4;
	}
	if (at != entry.Raw) return false;
	out = std::move(block);
	return true;
}


bool Decode_Frame(Block const & block, int index, Frame & frame, std::vector<uint8_t> & rows)
{
	frame = {};
	rows.clear();
	if (index < 0 || size_t(index) >= block.Frames.size()) return false;
	auto const & f = block.Frames[index];
	size_t const count = size_t(f.W) * f.H;
	if (!count || f.Offset > block.RGBA.size() || count > (block.RGBA.size() - f.Offset) / 4) return false;
	frame = f;
	rows.resize(count);
	for (size_t i = 0; i < count; ++i) rows[i] = block.RGBA[f.Offset + i * 4];
	return true;
}


bool Shelf::Place(unsigned w, unsigned h, uint16_t & x, uint16_t & y)
{
	if (!w || !h || w > ATLAS_SIZE || h > ATLAS_SIZE) return false;
	unsigned const bucket = (h - 1) / STEP;
	auto & row = Rows[bucket];
	if (row.X + w > ATLAS_SIZE) {
		unsigned const height = (bucket + 1) * STEP;
		if (Bottom + height > ATLAS_SIZE) return false;
		row = {0, Bottom};
		Bottom += height;
	}
	x = uint16_t(row.X);
	y = uint16_t(row.Y);
	row.X += w;
	return true;
}

} // namespace GpuDepth

#ifndef GPUDEPTH_CPU_ONLY
namespace {

namespace fs = std::filesystem;
constexpr size_t RESIDENT_BUDGET = 16u * 1024u * 1024u;

struct Asset {
	fs::path Path;
	GpuDepth::Entry Entry;
	GpuDepth::Block Data;
	std::list<Asset *>::iterator Lru;
	std::unordered_map<int, GpuDepthFrameInfo> Uploaded;
	bool Failed = false;
};

bgfx::TextureHandle Atlas = BGFX_INVALID_HANDLE;
GpuDepth::Shelf Packing;
std::unordered_map<std::string, Asset> Assets;
std::list<Asset *> Recent;
size_t Resident = 0;


std::string Upper(std::string name)
{
	for (char & c : name) {
		if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
	}
	return name;
}


void Index_Pack(fs::path const & path)
{
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	auto const size = file.tellg();
	uint8_t bytes[GpuDepth::HEADER_BYTES];
	GpuDepth::Header header;
	if (size < 0 || !file.seekg(0).read(reinterpret_cast<char *>(bytes), sizeof(bytes))
		|| !GpuDepth::Parse_Header(bytes, uint64_t(size), header) || !header.Count) return;
	std::vector<uint8_t> index(header.Count * GpuDepth::ENTRY_BYTES);
	std::vector<GpuDepth::Entry> entries;
	if (!file.seekg(header.IndexOffset).read(reinterpret_cast<char *>(index.data()), index.size())
		|| !GpuDepth::Parse_Index(header, index, entries)) return;
	for (auto & entry : entries) {
		auto & asset = Assets[Upper(entry.Name)];
		asset.Path = path;
		asset.Entry = std::move(entry);
	}
}


void Index_Root(fs::path const & root)
{
	for (auto folder : {"Data/DepthMaps", "DepthMaps", "Data/HD/DepthMaps", "HD/DepthMaps"}) {
		std::error_code ec;
		std::vector<fs::path> packs;
		for (fs::directory_iterator it(root / folder, ec), end; !ec && it != end; it.increment(ec)) {
			if (it->is_regular_file(ec) && Upper(it->path().extension().string()) == ".DEPM") packs.push_back(it->path());
		}
		std::sort(packs.begin(), packs.end());
		for (auto const & path : packs) Index_Pack(path);
	}
}


bool Load(Asset & asset)
{
	if (asset.Failed) return false;
	if (!asset.Data.Frames.empty()) {
		Recent.splice(Recent.begin(), Recent, asset.Lru);
		return true;
	}
	auto const & e = asset.Entry;
	std::ifstream file(asset.Path, std::ios::binary);
	std::vector<uint8_t> packed(e.Packed);
	if (!file.seekg(e.Offset).read(reinterpret_cast<char *>(packed.data()), packed.size())
		|| !GpuDepth::Decode_Block(e, packed, asset.Data)) {
		asset.Failed = true;
		return false;
	}
	Resident += e.Raw;
	Recent.push_front(&asset);
	asset.Lru = Recent.begin();
	while (Resident > RESIDENT_BUDGET && Recent.size() > 1) {
		auto * victim = Recent.back();
		Resident -= victim->Entry.Raw;
		victim->Data = {};
		Recent.pop_back();
	}
	return true;
}

} // namespace


bool GpuDepth_Init()
{
	if (bgfx::isValid(Atlas)) return true;
	Atlas = bgfx::createTexture2D(GpuDepth::ATLAS_SIZE, GpuDepth::ATLAS_SIZE, false, 1, bgfx::TextureFormat::R8,
		BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT);
	if (!bgfx::isValid(Atlas)) return false;
	GpuDepth_Reset();
	return true;
}


void GpuDepth_Shutdown()
{
	Recent.clear();
	Assets.clear();
	Resident = 0;
	Packing = {};
	if (bgfx::isValid(Atlas)) bgfx::destroy(Atlas);
	Atlas = BGFX_INVALID_HANDLE;
}


void GpuDepth_Reset()
{
	Recent.clear();
	Assets.clear();
	Resident = 0;
	Packing = {};
	if (!bgfx::isValid(Atlas)) return;
	// Later packs override earlier entries. Explicit -DATADIR has highest priority.
	wchar_t exe[MAX_PATH];
	DWORD const n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
	if (n && n < MAX_PATH) Index_Root(fs::path(exe).parent_path());
	Index_Root(".");
	auto const dir = Data_Directory_Name();
	if (!dir.empty()) Index_Root(dir);
}


bool GpuDepth_Resolve_Frame(char const * asset_name, int frame_index, GpuDepthFrameInfo & out_info)
{
	out_info = {};
	if (!bgfx::isValid(Atlas) || !asset_name || frame_index < 0) return false;
	std::string key = Upper(asset_name);
	if (auto slash = key.find_last_of("\\/"); slash != std::string::npos) key.erase(0, slash + 1);
	if (key.find('.') == std::string::npos) key += ".SHP";
	auto const found = Assets.find(key);
	if (found == Assets.end() || frame_index >= found->second.Entry.Frames) return false;
	auto & asset = found->second;
	if (auto it = asset.Uploaded.find(frame_index); it != asset.Uploaded.end()) {
		out_info = it->second;
		return out_info.W != 0;
	}
	if (!Load(asset)) return false;
	GpuDepth::Frame frame;
	std::vector<uint8_t> rows;
	uint16_t x, y;
	// Never recycle a live rectangle while a previously submitted draw can still reference it.
	if (!GpuDepth::Decode_Frame(asset.Data, frame_index, frame, rows) || !Packing.Place(frame.W, frame.H, x, y)) {
		asset.Uploaded.emplace(frame_index, GpuDepthFrameInfo{});
		return false;
	}
	bgfx::updateTexture2D(Atlas, 0, 0, x, y, frame.W, frame.H, bgfx::copy(rows.data(), uint32_t(rows.size())));
	out_info = {x, y, asset.Entry.CanvasW, asset.Entry.CanvasH, frame.X, frame.Y, frame.W, frame.H, frame.NearZ, frame.FarZ};
	asset.Uploaded.emplace(frame_index, out_info);
	return true;
}


bgfx::TextureHandle GpuDepth_Atlas_Texture()
{
	return Atlas;
}
#endif
