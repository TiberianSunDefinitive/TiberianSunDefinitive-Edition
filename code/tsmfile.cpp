/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "tsmfile.h"

#include "memstats.h"
#include "zstdfile.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

namespace TsmFile {

namespace {

constexpr int MAX_REF_DEPTH = 2;
constexpr size_t PREFIX_CACHE_MAX_BYTES = 96u * 1024u * 1024u;

using PayloadPtr = std::shared_ptr<std::vector<uint8_t> const>;

struct CacheEntry
{
	std::string Key;
	PayloadPtr Payload;
	uint64_t PayloadHash = 0ull;	// Cached FNV-1a-64 so sibling/child loads never re-hash parent payloads.
	uint8_t ChainDepth = 0u;
};

struct PrefixCache
{
	std::mutex Mutex;
	std::list<CacheEntry> Lru;
	std::unordered_map<std::string, std::list<CacheEntry>::iterator> Map;
	size_t TotalBytes = 0u;

	static void Adjust_Mem_Stats(int64_t delta)
	{
		if (delta != 0) {
			MemStats::Ram[MemStats::MODEL_CACHE].fetch_add(delta, std::memory_order_relaxed);
		}
	}

	bool Find(std::string const & key, PayloadPtr & out_payload, uint64_t & out_hash, uint8_t & out_chain_depth)
	{
		std::lock_guard<std::mutex> lock(Mutex);
		auto const it = Map.find(key);
		if (it == Map.end()) {
			return false;
		}
		Lru.splice(Lru.begin(), Lru, it->second);
		out_payload = it->second->Payload;
		out_hash = it->second->PayloadHash;
		out_chain_depth = it->second->ChainDepth;
		return true;
	}

	void Put(std::string const & key, PayloadPtr payload, uint64_t payload_hash, uint8_t chain_depth)
	{
		if (payload == nullptr || payload->empty() || payload->size() > PREFIX_CACHE_MAX_BYTES) {
			return;
		}
		size_t const bytes = payload->size();
		int64_t delta = 0;
		{
			std::lock_guard<std::mutex> lock(Mutex);
			auto const existing = Map.find(key);
			if (existing != Map.end()) {
				size_t const old_sz = existing->second->Payload->size();
				TotalBytes -= old_sz;
				delta -= int64_t(old_sz);
				Lru.erase(existing->second);
				Map.erase(existing);
			}
			while (TotalBytes + bytes > PREFIX_CACHE_MAX_BYTES && !Lru.empty()) {
				CacheEntry const & victim = Lru.back();
				size_t const vsz = victim.Payload->size();
				TotalBytes -= vsz;
				delta -= int64_t(vsz);
				Map.erase(victim.Key);
				Lru.pop_back();
			}
			Lru.push_front(CacheEntry{ key, std::move(payload), payload_hash, chain_depth });
			try {
				Map.emplace(key, Lru.begin());
			} catch (...) {
				Lru.pop_front();
				Adjust_Mem_Stats(delta);
				throw;
			}
			TotalBytes += bytes;
			delta += int64_t(bytes);
		}
		Adjust_Mem_Stats(delta);
	}

	void Erase(std::string const & key)
	{
		int64_t delta = 0;
		{
			std::lock_guard<std::mutex> lock(Mutex);
			auto const existing = Map.find(key);
			if (existing != Map.end()) {
				size_t const old_sz = existing->second->Payload->size();
				TotalBytes -= old_sz;
				delta -= int64_t(old_sz);
				Lru.erase(existing->second);
				Map.erase(existing);
			}
		}
		Adjust_Mem_Stats(delta);
	}

	void Clear(void)
	{
		int64_t delta = 0;
		{
			std::lock_guard<std::mutex> lock(Mutex);
			delta = -int64_t(TotalBytes);
			Map.clear();
			Lru.clear();
			TotalBytes = 0u;
		}
		Adjust_Mem_Stats(delta);
	}

	size_t Bytes(void)
	{
		std::lock_guard<std::mutex> lock(Mutex);
		return TotalBytes;
	}
};

PrefixCache & Global_Cache(void)
{
	// Never destroyed before atexit(Prog_End): GpuMesh_Shutdown calls Clear_Tsm_Prefix_Cache at exit.
	static PrefixCache & cache = *new PrefixCache();
	return cache;
}

std::string Normalize_Path_Key(std::filesystem::path const & p)
{
	std::error_code ec;
	std::filesystem::path norm = std::filesystem::absolute(p, ec);
	if (ec) {
		norm = p;
	}
	norm = norm.lexically_normal();
	// Use UTF-8 u8string so non-ANSI Unicode install paths on Windows never throw std::system_error.
	auto const u8 = norm.generic_u8string();
	std::string s(reinterpret_cast<char const *>(u8.data()), u8.size());
	for (char & c : s) {
		unsigned char const uc = static_cast<unsigned char>(c);
		if (uc >= 'A' && uc <= 'Z') {
			c = char(uc + ('a' - 'A'));
		}
	}
	return s;
}

std::string Tier_Cache_Key(std::string const & norm_path, uint32_t tier_index)
{
	std::string k = norm_path;
	k += "#t";
	k.push_back(char('0' + tier_index));
	return k;
}

bool Read_Raw_File(std::filesystem::path const & path, std::vector<uint8_t> & out)
{
	out.clear();
	std::ifstream fp(path, std::ios::binary | std::ios::ate);
	if (!fp) {
		return false;
	}
	std::streamoff const sz = fp.tellg();
	if (sz <= 0 || uint64_t(sz) > uint64_t(GpuMeshFormat::FILE_BYTES_MAX)) {
		return false;
	}
	if (!fp.seekg(0, std::ios::beg)) {
		return false;
	}
	out.resize(size_t(sz));
	if (!fp.read(reinterpret_cast<char *>(out.data()), sz)) {
		out.clear();
		return false;
	}
	return true;
}

bool Read_Range_From_Stream(std::ifstream & fp, uint64_t offset, size_t bytes, std::vector<uint8_t> & out)
{
	out.clear();
	if (bytes == 0u) {
		return true;
	}
	if (!fp.seekg(std::streamoff(offset), std::ios::beg)) {
		return false;
	}
	out.resize(bytes);
	if (!fp.read(reinterpret_cast<char *>(out.data()), std::streamsize(bytes))) {
		out.clear();
		return false;
	}
	return true;
}

bool Resolve_Tsm4_Tier_Payload(std::filesystem::path const & path, uint32_t tier_index, int depth,
	std::vector<std::string> & active, PayloadPtr & out_payload, uint64_t & out_hash, uint8_t & out_chain_depth);

bool Resolve_Ref_Payload(std::filesystem::path const & path, int depth, std::vector<std::string> & active,
	PayloadPtr & out_payload, uint64_t & out_hash, uint8_t & out_chain_depth)
{
	if (depth > MAX_REF_DEPTH) {
		return false;
	}
	std::string const key = Normalize_Path_Key(path);
	if (std::find(active.begin(), active.end(), key) != active.end()) {
		return false;
	}
	PayloadPtr cached;
	uint64_t cached_hash = 0ull;
	uint8_t cached_depth = 0u;
	if (Global_Cache().Find(key, cached, cached_hash, cached_depth)) {
		if (depth + int(cached_depth) > MAX_REF_DEPTH) {
			return false;
		}
		out_payload = std::move(cached);
		out_hash = cached_hash;
		out_chain_depth = cached_depth;
		return true;
	}

	std::vector<uint8_t> raw;
	if (!Read_Raw_File(path, raw) || raw.size() < GpuMeshFormat::HEADER_BYTES) {
		return false;
	}
	GpuMeshFormat::Header hdr;
	std::memcpy(&hdr, raw.data(), sizeof(hdr));
	if (hdr.Magic != GpuMeshFormat::MAGIC) {
		return false;
	}
	if (hdr.Version == GpuMeshFormat::VERSION_1 || hdr.Version == GpuMeshFormat::VERSION_2) {
		GpuMeshFormat::Layout lay;
		if (!GpuMeshFormat::Parse_Header_Layout(raw.data(), GpuMeshFormat::HEADER_BYTES, raw.size(), lay)) {
			return false;
		}
		size_t const geom_end = GpuMeshFormat::Geometry_Prefix_Bytes(lay);
		if (geom_end >= lay.TotalBytes) {
			return false;
		}
		auto buf = std::make_shared<std::vector<uint8_t>>(raw.begin() + std::ptrdiff_t(geom_end), raw.end());
		uint64_t const h = ZstdFile::Hash_Fnv1a64(buf->data(), buf->size());
		Global_Cache().Put(key, buf, h, 0u);
		out_payload = std::move(buf);
		out_hash = h;
		out_chain_depth = 0u;
		return true;
	}
	if (hdr.Version == GpuMeshFormat::VERSION_4) {
		std::vector<uint8_t> tsm2;
		GpuMeshFormat::Layout lay;
		if (!Read_Tsm_File(path.string().c_str(), tsm2)
			|| !GpuMeshFormat::Parse_Header_Layout(tsm2.data(), GpuMeshFormat::HEADER_BYTES, tsm2.size(), lay)) {
			return false;
		}
		size_t const geom_end = GpuMeshFormat::Geometry_Prefix_Bytes(lay);
		if (geom_end >= lay.TotalBytes) {
			return false;
		}
		auto buf = std::make_shared<std::vector<uint8_t>>(tsm2.begin() + std::ptrdiff_t(geom_end), tsm2.end());
		uint64_t const h = ZstdFile::Hash_Fnv1a64(buf->data(), buf->size());
		Global_Cache().Put(key, buf, h, 0u);
		out_payload = std::move(buf);
		out_hash = h;
		out_chain_depth = 0u;
		return true;
	}
	if (hdr.Version != GpuMeshFormat::VERSION_3) {
		return false;
	}

	GpuMeshFormat::Layout lay;
	GpuMeshFormat::Tsm3Desc desc;
	if (!GpuMeshFormat::Parse_Tsm3_Header(raw.data(), raw.size(), raw.size(), lay, desc) || desc.UncompPayloadBytes == 0u) {
		return false;
	}
	size_t const payload_off = GpuMeshFormat::HEADER_BYTES + GpuMeshFormat::TSM3_DESC_BYTES + size_t(desc.CompGeomBytes);
	auto buf = std::make_shared<std::vector<uint8_t>>(desc.UncompPayloadBytes);
	uint8_t chain_depth = 0u;
	if (desc.RefName[0] != '\0') {
		if (depth >= MAX_REF_DEPTH) {
			return false;
		}
		std::filesystem::path const ref_path = path.has_parent_path()
			? (path.parent_path() / std::string_view(desc.RefName))
			: std::filesystem::path(std::string_view(desc.RefName));
		active.push_back(key);
		PayloadPtr parent_payload;
		uint64_t parent_hash = 0ull;
		uint8_t parent_depth = 0u;
		bool got_parent = Resolve_Ref_Payload(ref_path, depth + 1, active, parent_payload, parent_hash, parent_depth);
		if (got_parent && parent_payload != nullptr && parent_hash != desc.RefPayloadHash) {
			// Evict stale cached entry and reread from disk once in case the base asset was refreshed.
			Global_Cache().Erase(Normalize_Path_Key(ref_path));
			parent_payload.reset();
			parent_hash = 0ull;
			parent_depth = 0u;
			got_parent = Resolve_Ref_Payload(ref_path, depth + 1, active, parent_payload, parent_hash, parent_depth);
		}
		active.pop_back();
		if (!got_parent || parent_payload == nullptr || parent_hash != desc.RefPayloadHash) {
			return false;
		}
		if (!ZstdFile::Decompress_With_Prefix(raw.data() + payload_off, desc.CompPayloadBytes,
			buf->data(), buf->size(), parent_payload->data(), parent_payload->size())) {
			return false;
		}
		chain_depth = uint8_t(parent_depth + 1u);
	} else {
		if (!ZstdFile::Decompress_Exact(raw.data() + payload_off, desc.CompPayloadBytes, buf->data(), buf->size())) {
			return false;
		}
		chain_depth = 0u;
	}
	if (depth + int(chain_depth) > MAX_REF_DEPTH) {
		return false;
	}
	uint64_t const h = ZstdFile::Hash_Fnv1a64(buf->data(), buf->size());
	if (chain_depth < uint8_t(MAX_REF_DEPTH)) {
		Global_Cache().Put(key, buf, h, chain_depth);
	}
	out_payload = std::move(buf);
	out_hash = h;
	out_chain_depth = chain_depth;
	return true;
}

bool Decompress_Tsm4_Tier_From_Open(std::ifstream & fp, std::filesystem::path const & fpath,
	GpuMeshFormat::Tsm4TierDesc const & td, uint32_t tier_index, int depth, std::vector<std::string> & active,
	std::vector<uint8_t> & out_bytes, uint8_t & out_chain_depth)
{
	out_bytes.clear();
	out_chain_depth = 0u;
	if (td.UncompBytes == 0u) {
		return true;
	}
	std::vector<uint8_t> comp;
	if (!Read_Range_From_Stream(fp, td.FileOffset, td.CompBytes, comp)) {
		return false;
	}
	out_bytes.resize(td.UncompBytes);
	if (td.RefName[0] != '\0') {
		if (depth >= MAX_REF_DEPTH) {
			out_bytes.clear();
			return false;
		}
		std::filesystem::path const ref_path = fpath.has_parent_path()
			? (fpath.parent_path() / std::string_view(td.RefName))
			: std::filesystem::path(std::string_view(td.RefName));
		std::string const self_key = Tier_Cache_Key(Normalize_Path_Key(fpath), tier_index);
		active.push_back(self_key);
		PayloadPtr parent_payload;
		uint64_t parent_hash = 0ull;
		uint8_t parent_depth = 0u;
		bool got_parent = Resolve_Tsm4_Tier_Payload(ref_path, tier_index, depth + 1, active, parent_payload, parent_hash, parent_depth);
		if (got_parent && parent_payload != nullptr && parent_hash != td.RefTierHash) {
			Global_Cache().Erase(Tier_Cache_Key(Normalize_Path_Key(ref_path), tier_index));
			parent_payload.reset();
			parent_hash = 0ull;
			parent_depth = 0u;
			got_parent = Resolve_Tsm4_Tier_Payload(ref_path, tier_index, depth + 1, active, parent_payload, parent_hash, parent_depth);
		}
		active.pop_back();
		if (!got_parent || parent_payload == nullptr || parent_hash != td.RefTierHash) {
			out_bytes.clear();
			return false;
		}
		if (!ZstdFile::Decompress_With_Prefix(comp.data(), comp.size(),
			out_bytes.data(), out_bytes.size(), parent_payload->data(), parent_payload->size())) {
			out_bytes.clear();
			return false;
		}
		out_chain_depth = uint8_t(parent_depth + 1u);
	} else {
		if (!ZstdFile::Decompress_Exact(comp.data(), comp.size(), out_bytes.data(), out_bytes.size())) {
			out_bytes.clear();
			return false;
		}
		out_chain_depth = 0u;
	}
	if (depth + int(out_chain_depth) > MAX_REF_DEPTH) {
		out_bytes.clear();
		return false;
	}
	return true;
}

bool Resolve_Tsm4_Tier_Payload(std::filesystem::path const & path, uint32_t tier_index, int depth,
	std::vector<std::string> & active, PayloadPtr & out_payload, uint64_t & out_hash, uint8_t & out_chain_depth)
{
	if (depth > MAX_REF_DEPTH || tier_index >= GpuMeshFormat::TSM4_TIER_COUNT) {
		return false;
	}
	std::string const key = Tier_Cache_Key(Normalize_Path_Key(path), tier_index);
	if (std::find(active.begin(), active.end(), key) != active.end()) {
		return false;
	}
	PayloadPtr cached;
	uint64_t cached_hash = 0ull;
	uint8_t cached_depth = 0u;
	if (Global_Cache().Find(key, cached, cached_hash, cached_depth)) {
		if (depth + int(cached_depth) > MAX_REF_DEPTH) {
			return false;
		}
		out_payload = std::move(cached);
		out_hash = cached_hash;
		out_chain_depth = cached_depth;
		return true;
	}

	std::ifstream fp(path, std::ios::binary | std::ios::ate);
	if (!fp) {
		return false;
	}
	std::streamoff const sz = fp.tellg();
	if (sz < std::streamoff(GpuMeshFormat::HEADER_BYTES + GpuMeshFormat::TSM4_DESC_BYTES)
		|| uint64_t(sz) > uint64_t(GpuMeshFormat::FILE_BYTES_MAX)) {
		return false;
	}
	if (!fp.seekg(0, std::ios::beg)) {
		return false;
	}
	uint8_t hdr_buf[GpuMeshFormat::HEADER_BYTES + GpuMeshFormat::TSM4_DESC_BYTES];
	if (!fp.read(reinterpret_cast<char *>(hdr_buf), sizeof(hdr_buf))) {
		return false;
	}
	GpuMeshFormat::Layout lay;
	GpuMeshFormat::Tsm4Desc desc;
	GpuMeshFormat::Tsm4TierLayout tier_lay;
	if (!GpuMeshFormat::Parse_Tsm4_Header(hdr_buf, sizeof(hdr_buf), size_t(sz), lay, desc, tier_lay)) {
		return false;
	}
	GpuMeshFormat::Tsm4TierDesc const & td = desc.Tiers[tier_index];
	if (td.UncompBytes == 0u) {
		return false;
	}
	auto buf = std::make_shared<std::vector<uint8_t>>();
	uint8_t chain_depth = 0u;
	if (!Decompress_Tsm4_Tier_From_Open(fp, path, td, tier_index, depth, active, *buf, chain_depth)) {
		return false;
	}
	uint64_t const h = ZstdFile::Hash_Fnv1a64(buf->data(), buf->size());
	if (chain_depth < uint8_t(MAX_REF_DEPTH)) {
		Global_Cache().Put(key, buf, h, chain_depth);
	}
	out_payload = std::move(buf);
	out_hash = h;
	out_chain_depth = chain_depth;
	return true;
}

bool Parse_Tsm4_Prefix_From_Open(std::ifstream & fp, uint8_t const * hdr_buf, size_t file_size, Tsm4PrefixData & out)
{
	out = Tsm4PrefixData();
	if (!GpuMeshFormat::Parse_Tsm4_Header(hdr_buf, GpuMeshFormat::HEADER_BYTES + GpuMeshFormat::TSM4_DESC_BYTES,
		file_size, out.FullLayout, out.Desc, out.TierLayout)) {
		return false;
	}
	size_t const prefix_comp = size_t(out.Desc.CompMetaBytes) + size_t(out.Desc.CompGeomBytes) + size_t(out.Desc.CompTailBytes);
	std::vector<uint8_t> comp_prefix(prefix_comp);
	if (prefix_comp > 0u) {
		if (!fp.seekg(std::streamoff(GpuMeshFormat::HEADER_BYTES + GpuMeshFormat::TSM4_DESC_BYTES), std::ios::beg)
			|| !fp.read(reinterpret_cast<char *>(comp_prefix.data()), std::streamsize(prefix_comp))) {
			return false;
		}
	}
	size_t cursor = 0u;
	if ((out.Desc.Flags4 & GpuMeshFormat::TSM4_FLAG_HAS_META) != 0u) {
		std::vector<uint8_t> meta_raw(out.Desc.UncompMetaBytes);
		if (!ZstdFile::Decompress_Exact(comp_prefix.data() + cursor, out.Desc.CompMetaBytes, meta_raw.data(), meta_raw.size())
			|| !GpuMeshFormat::Parse_Tsm4_Meta(meta_raw.data(), meta_raw.size(),
				out.FullLayout.Hdr.IndexCount / 3u, out.FullLayout.Hdr.NodeCount, out.Meta)) {
			return false;
		}
		out.HasMeta = true;
		cursor += size_t(out.Desc.CompMetaBytes);
	}
	out.GeomPrefix.resize(GpuMeshFormat::HEADER_BYTES + size_t(out.Desc.UncompGeomBytes));
	std::memcpy(out.GeomPrefix.data(), &out.FullLayout.Hdr, GpuMeshFormat::HEADER_BYTES);
	if (!ZstdFile::Decompress_Exact(comp_prefix.data() + cursor, out.Desc.CompGeomBytes,
		out.GeomPrefix.data() + GpuMeshFormat::HEADER_BYTES, out.Desc.UncompGeomBytes)
		|| !GpuMeshFormat::Validate_Geometry_Prefix(out.GeomPrefix.data(), out.GeomPrefix.size(), out.FullLayout)) {
		return false;
	}
	cursor += size_t(out.Desc.CompGeomBytes);
	if (out.Desc.UncompTailBytes > 0u) {
		out.TailPayload.resize(out.Desc.UncompTailBytes);
		if (!ZstdFile::Decompress_Exact(comp_prefix.data() + cursor, out.Desc.CompTailBytes,
			out.TailPayload.data(), out.TailPayload.size())) {
			return false;
		}
	}
	// Validate Track and Skin sidecars stored inside the fast-load tail payload.
	if (out.TierLayout.TrackBytes > 0u) {
		for (uint32_t i = 0; i < out.FullLayout.Hdr.VertexCount; ++i) {
			float way[3];
			std::memcpy(way, out.TailPayload.data() + out.TierLayout.TrackOffsetInTail + size_t(i) * GpuMeshFormat::WAY_BYTES, sizeof(way));
			for (float const w : way) {
				if (!std::isfinite(w) || std::fabs(w) > 2.0f * GpuMeshFormat::TRACK_PITCH_MAX) {
					return false;
				}
			}
		}
	}
	if (out.TierLayout.SkinBytes > 0u) {
		for (uint32_t i = 0; i < out.FullLayout.Hdr.VertexCount; ++i) {
			GpuMeshFormat::SkinWeights sw;
			std::memcpy(&sw, out.TailPayload.data() + out.TierLayout.SkinOffsetInTail + size_t(i) * GpuMeshFormat::SKIN_BYTES, sizeof(sw));
			uint32_t wsum = 0u;
			for (int k = 0; k < 4; ++k) {
				if (uint32_t(sw.Bones[k]) >= out.FullLayout.Hdr.NodeCount) {
					return false;
				}
				wsum += uint32_t(sw.Weights[k]);
			}
			if (wsum == 0u) {
				return false;
			}
		}
	}
	return true;
}

bool Decode_Tsm3_From_Raw(std::filesystem::path const & fpath, std::vector<uint8_t> const & raw,
	GpuMeshFormat::Header const & hdr, std::vector<uint8_t> & out)
{
	GpuMeshFormat::Layout lay;
	GpuMeshFormat::Tsm3Desc desc;
	if (!GpuMeshFormat::Parse_Tsm3_Header(raw.data(), raw.size(), raw.size(), lay, desc)) {
		return false;
	}

	out.resize(lay.TotalBytes);
	GpuMeshFormat::Header const uncomp_hdr = GpuMeshFormat::Build_Uncompressed_Tsm_Header(hdr);
	std::memcpy(out.data(), &uncomp_hdr, sizeof(uncomp_hdr));

	size_t const geom_off = GpuMeshFormat::HEADER_BYTES + GpuMeshFormat::TSM3_DESC_BYTES;
	if (!ZstdFile::Decompress_Exact(raw.data() + geom_off, desc.CompGeomBytes,
		out.data() + GpuMeshFormat::HEADER_BYTES, desc.UncompGeomBytes)) {
		out.clear();
		return false;
	}

	if (desc.UncompPayloadBytes > 0u) {
		size_t const payload_off = geom_off + size_t(desc.CompGeomBytes);
		uint8_t * const payload_dst = out.data() + GpuMeshFormat::HEADER_BYTES + size_t(desc.UncompGeomBytes);
		std::string const key = Normalize_Path_Key(fpath);
		uint8_t chain_depth = 0u;
		if (desc.RefName[0] != '\0') {
			std::filesystem::path const ref_path = fpath.has_parent_path()
				? (fpath.parent_path() / std::string_view(desc.RefName))
				: std::filesystem::path(std::string_view(desc.RefName));
			std::vector<std::string> active;
			active.push_back(key);
			PayloadPtr ref_payload;
			uint64_t ref_hash = 0ull;
			uint8_t ref_depth = 0u;
			bool got_ref = Resolve_Ref_Payload(ref_path, 1, active, ref_payload, ref_hash, ref_depth);
			if (got_ref && ref_payload != nullptr && ref_hash != desc.RefPayloadHash) {
				Global_Cache().Erase(Normalize_Path_Key(ref_path));
				ref_payload.reset();
				ref_hash = 0ull;
				ref_depth = 0u;
				got_ref = Resolve_Ref_Payload(ref_path, 1, active, ref_payload, ref_hash, ref_depth);
			}
			if (!got_ref || ref_payload == nullptr || ref_hash != desc.RefPayloadHash) {
				out.clear();
				return false;
			}
			if (!ZstdFile::Decompress_With_Prefix(raw.data() + payload_off, desc.CompPayloadBytes,
				payload_dst, desc.UncompPayloadBytes, ref_payload->data(), ref_payload->size())) {
				out.clear();
				return false;
			}
			chain_depth = uint8_t(ref_depth + 1u);
		} else {
			if (!ZstdFile::Decompress_Exact(raw.data() + payload_off, desc.CompPayloadBytes,
				payload_dst, desc.UncompPayloadBytes)) {
				out.clear();
				return false;
			}
			chain_depth = 0u;
		}
		// Cache base and depth-1 payloads with precomputed PayloadHash so sibling/child TSM3 loads avoid disk I/O and re-hashing.
		if (chain_depth < uint8_t(MAX_REF_DEPTH) && desc.UncompPayloadBytes <= PREFIX_CACHE_MAX_BYTES) {
			PayloadPtr existing;
			uint64_t existing_hash = 0ull;
			uint8_t existing_depth = 0u;
			if (!Global_Cache().Find(key, existing, existing_hash, existing_depth)) {
				auto cached = std::make_shared<std::vector<uint8_t>>(payload_dst, payload_dst + desc.UncompPayloadBytes);
				uint64_t const h = ZstdFile::Hash_Fnv1a64(cached->data(), cached->size());
				Global_Cache().Put(key, std::move(cached), h, chain_depth);
			}
		}
	}
	return true;
}

}	// namespace

bool Read_Tsm_File(char const * path, std::vector<uint8_t> & out)
{
	out.clear();
	if (path == nullptr || path[0] == '\0') {
		return false;
	}
	std::filesystem::path const fpath(path);
	std::ifstream fp(fpath, std::ios::binary | std::ios::ate);
	if (!fp) {
		return false;
	}
	std::streamoff const sz = fp.tellg();
	if (sz <= 0 || uint64_t(sz) > uint64_t(GpuMeshFormat::FILE_BYTES_MAX)) {
		return false;
	}
	if (!fp.seekg(0, std::ios::beg)) {
		return false;
	}
	size_t const file_size = size_t(sz);
	if (file_size < GpuMeshFormat::HEADER_BYTES) {
		out.resize(file_size);
		if (!fp.read(reinterpret_cast<char *>(out.data()), sz)) {
			out.clear();
			return false;
		}
		return true;
	}
	constexpr size_t PROBE_MAX = GpuMeshFormat::HEADER_BYTES + GpuMeshFormat::TSM4_DESC_BYTES;
	uint8_t probe[PROBE_MAX];
	size_t const probe_bytes = std::min(file_size, PROBE_MAX);
	if (!fp.read(reinterpret_cast<char *>(probe), std::streamsize(probe_bytes))) {
		return false;
	}
	GpuMeshFormat::Header hdr;
	std::memcpy(&hdr, probe, sizeof(hdr));
	if (hdr.Magic == GpuMeshFormat::MAGIC && hdr.Version == GpuMeshFormat::VERSION_4) {
		if (probe_bytes < PROBE_MAX) {
			return false;
		}
		Tsm4PrefixData prefix;
		if (!Parse_Tsm4_Prefix_From_Open(fp, probe, file_size, prefix)) {
			return false;
		}
		std::vector<uint8_t> tiers[GpuMeshFormat::TSM4_TIER_COUNT];
		std::string const norm_path = Normalize_Path_Key(fpath);
		for (uint32_t t = 0u; t < GpuMeshFormat::TSM4_TIER_COUNT; ++t) {
			GpuMeshFormat::Tsm4TierDesc const & td = prefix.Desc.Tiers[t];
			if (td.UncompBytes == 0u) continue;
			std::vector<std::string> active;
			uint8_t chain_depth = 0u;
			if (!Decompress_Tsm4_Tier_From_Open(fp, fpath, td, t, 0, active, tiers[t], chain_depth)) {
				return false;
			}
			if (chain_depth < uint8_t(MAX_REF_DEPTH) && tiers[t].size() <= PREFIX_CACHE_MAX_BYTES) {
				std::string const tkey = Tier_Cache_Key(norm_path, t);
				PayloadPtr existing;
				uint64_t existing_hash = 0ull;
				uint8_t existing_depth = 0u;
				if (!Global_Cache().Find(tkey, existing, existing_hash, existing_depth)) {
					auto cached = std::make_shared<std::vector<uint8_t>>(tiers[t]);
					uint64_t const h = ZstdFile::Hash_Fnv1a64(cached->data(), cached->size());
					Global_Cache().Put(tkey, std::move(cached), h, chain_depth);
				}
			}
		}
		if (!GpuMeshFormat::Reassemble_Tsm4_To_Tsm2(prefix.FullLayout, prefix.TierLayout,
			prefix.GeomPrefix.data(), prefix.GeomPrefix.size(),
			prefix.TailPayload.data(), prefix.TailPayload.size(), tiers, out)) {
			out.clear();
			return false;
		}
		return true;
	}

	std::vector<uint8_t> raw(file_size);
	std::memcpy(raw.data(), probe, probe_bytes);
	if (file_size > probe_bytes
		&& !fp.read(reinterpret_cast<char *>(raw.data() + probe_bytes), std::streamsize(file_size - probe_bytes))) {
		return false;
	}
	if (hdr.Magic != GpuMeshFormat::MAGIC || hdr.Version != GpuMeshFormat::VERSION_3) {
		out.swap(raw);
		return true;
	}
	return Decode_Tsm3_From_Raw(fpath, raw, hdr, out);
}

bool Read_Tsm_Fast_Or_Full(char const * path, Tsm4PrefixData & out_tsm4, std::vector<uint8_t> & out_legacy, bool & out_is_tsm4)
{
	out_tsm4 = Tsm4PrefixData();
	out_legacy.clear();
	out_is_tsm4 = false;
	if (path == nullptr || path[0] == '\0') {
		return false;
	}
	std::filesystem::path const fpath(path);
	std::ifstream fp(fpath, std::ios::binary | std::ios::ate);
	if (!fp) {
		return false;
	}
	std::streamoff const sz = fp.tellg();
	if (sz <= 0 || uint64_t(sz) > uint64_t(GpuMeshFormat::FILE_BYTES_MAX)) {
		return false;
	}
	if (!fp.seekg(0, std::ios::beg)) {
		return false;
	}
	size_t const file_size = size_t(sz);
	constexpr size_t PROBE_MAX = GpuMeshFormat::HEADER_BYTES + GpuMeshFormat::TSM4_DESC_BYTES;
	uint8_t probe[PROBE_MAX];
	size_t const probe_bytes = std::min(file_size, PROBE_MAX);
	if (!fp.read(reinterpret_cast<char *>(probe), std::streamsize(probe_bytes))) {
		return false;
	}
	if (probe_bytes >= GpuMeshFormat::HEADER_BYTES) {
		GpuMeshFormat::Header hdr;
		std::memcpy(&hdr, probe, sizeof(hdr));
		if (hdr.Magic == GpuMeshFormat::MAGIC && hdr.Version == GpuMeshFormat::VERSION_4) {
			if (probe_bytes < PROBE_MAX || !Parse_Tsm4_Prefix_From_Open(fp, probe, file_size, out_tsm4)) {
				out_tsm4 = Tsm4PrefixData();
				return false;
			}
			out_is_tsm4 = true;
			return true;
		}
		std::vector<uint8_t> raw(file_size);
		std::memcpy(raw.data(), probe, probe_bytes);
		if (file_size > probe_bytes
			&& !fp.read(reinterpret_cast<char *>(raw.data() + probe_bytes), std::streamsize(file_size - probe_bytes))) {
			return false;
		}
		if (hdr.Magic != GpuMeshFormat::MAGIC || hdr.Version != GpuMeshFormat::VERSION_3) {
			out_legacy.swap(raw);
			return true;
		}
		return Decode_Tsm3_From_Raw(fpath, raw, hdr, out_legacy);
	}
	out_legacy.assign(probe, probe + probe_bytes);
	return true;
}

bool Read_Tsm_Geometry_Prefix(char const * path, std::vector<uint8_t> & out, GpuMeshFormat::Layout & lay)
{
	out.clear();
	lay = GpuMeshFormat::Layout();
	if (path == nullptr || path[0] == '\0') {
		return false;
	}
	std::ifstream fp(std::filesystem::path(path), std::ios::binary | std::ios::ate);
	if (!fp) {
		return false;
	}
	std::streamoff const sz = fp.tellg();
	if (sz < std::streamoff(GpuMeshFormat::HEADER_BYTES) || uint64_t(sz) > uint64_t(GpuMeshFormat::FILE_BYTES_MAX)) {
		return false;
	}
	if (!fp.seekg(0, std::ios::beg)) {
		return false;
	}
	size_t const file_size = size_t(sz);
	constexpr size_t PROBE_MAX = GpuMeshFormat::HEADER_BYTES + GpuMeshFormat::TSM4_DESC_BYTES;
	size_t const probe_bytes = std::min(file_size, PROBE_MAX);
	uint8_t probe[PROBE_MAX];
	if (!fp.read(reinterpret_cast<char *>(probe), std::streamsize(probe_bytes))) {
		return false;
	}
	GpuMeshFormat::Header hdr;
	std::memcpy(&hdr, probe, sizeof(hdr));
	if (hdr.Magic != GpuMeshFormat::MAGIC) {
		return false;
	}
	if (hdr.Version == GpuMeshFormat::VERSION_4) {
		GpuMeshFormat::Tsm4Desc desc;
		GpuMeshFormat::Tsm4TierLayout tier_lay;
		if (probe_bytes < PROBE_MAX || !GpuMeshFormat::Parse_Tsm4_Header(probe, probe_bytes, file_size, lay, desc, tier_lay)) {
			return false;
		}
		uint64_t const geom_off = uint64_t(GpuMeshFormat::HEADER_BYTES + GpuMeshFormat::TSM4_DESC_BYTES) + uint64_t(desc.CompMetaBytes);
		std::vector<uint8_t> comp_geom;
		if (!Read_Range_From_Stream(fp, geom_off, desc.CompGeomBytes, comp_geom)) {
			return false;
		}
		out.resize(GpuMeshFormat::HEADER_BYTES + size_t(desc.UncompGeomBytes));
		std::memcpy(out.data(), &lay.Hdr, GpuMeshFormat::HEADER_BYTES);
		if (!ZstdFile::Decompress_Exact(comp_geom.data(), comp_geom.size(),
			out.data() + GpuMeshFormat::HEADER_BYTES, desc.UncompGeomBytes)
			|| !GpuMeshFormat::Validate_Geometry_Prefix(out.data(), out.size(), lay)) {
			out.clear();
			return false;
		}
		return true;
	}
	if (hdr.Version == GpuMeshFormat::VERSION_3) {
		GpuMeshFormat::Tsm3Desc desc;
		if (probe_bytes < GpuMeshFormat::HEADER_BYTES + GpuMeshFormat::TSM3_DESC_BYTES
			|| !GpuMeshFormat::Parse_Tsm3_Header(probe, GpuMeshFormat::HEADER_BYTES + GpuMeshFormat::TSM3_DESC_BYTES, file_size, lay, desc)) {
			return false;
		}
		std::vector<uint8_t> comp_geom;
		if (!Read_Range_From_Stream(fp, GpuMeshFormat::HEADER_BYTES + GpuMeshFormat::TSM3_DESC_BYTES, desc.CompGeomBytes, comp_geom)) {
			return false;
		}
		out.resize(GpuMeshFormat::HEADER_BYTES + size_t(desc.UncompGeomBytes));
		GpuMeshFormat::Header const uncomp_hdr = GpuMeshFormat::Build_Uncompressed_Tsm_Header(hdr);
		std::memcpy(out.data(), &uncomp_hdr, sizeof(uncomp_hdr));
		if (!ZstdFile::Decompress_Exact(comp_geom.data(), comp_geom.size(),
			out.data() + GpuMeshFormat::HEADER_BYTES, desc.UncompGeomBytes)
			|| !GpuMeshFormat::Validate_Geometry_Prefix(out.data(), out.size(), lay)) {
			out.clear();
			return false;
		}
		return true;
	}
	if (!GpuMeshFormat::Parse_Header_Layout(probe, GpuMeshFormat::HEADER_BYTES, file_size, lay)) {
		return false;
	}
	size_t const prefix_bytes = GpuMeshFormat::Geometry_Prefix_Bytes(lay);
	if (prefix_bytes < GpuMeshFormat::HEADER_BYTES || prefix_bytes > file_size) {
		return false;
	}
	out.resize(prefix_bytes);
	size_t const already = std::min(probe_bytes, prefix_bytes);
	std::memcpy(out.data(), probe, already);
	size_t const rest = prefix_bytes - already;
	if (rest > 0u && !fp.read(reinterpret_cast<char *>(out.data() + already), std::streamsize(rest))) {
		out.clear();
		return false;
	}
	if (!GpuMeshFormat::Validate_Geometry_Prefix(out.data(), out.size(), lay)) {
		out.clear();
		return false;
	}
	return true;
}

bool Read_Tsm4_Tier(char const * path, uint32_t tier_index, std::vector<uint8_t> & out_tier_bytes,
	GpuMeshFormat::Tsm4TierLayout * out_tier_lay)
{
	out_tier_bytes.clear();
	if (path == nullptr || path[0] == '\0' || tier_index >= GpuMeshFormat::TSM4_TIER_COUNT) {
		return false;
	}
	std::filesystem::path const fpath(path);
	std::ifstream fp(fpath, std::ios::binary | std::ios::ate);
	if (!fp) {
		return false;
	}
	std::streamoff const sz = fp.tellg();
	if (sz < std::streamoff(GpuMeshFormat::HEADER_BYTES + GpuMeshFormat::TSM4_DESC_BYTES)
		|| uint64_t(sz) > uint64_t(GpuMeshFormat::FILE_BYTES_MAX)) {
		return false;
	}
	if (!fp.seekg(0, std::ios::beg)) {
		return false;
	}
	uint8_t hdr_buf[GpuMeshFormat::HEADER_BYTES + GpuMeshFormat::TSM4_DESC_BYTES];
	if (!fp.read(reinterpret_cast<char *>(hdr_buf), sizeof(hdr_buf))) {
		return false;
	}
	GpuMeshFormat::Layout lay;
	GpuMeshFormat::Tsm4Desc desc;
	GpuMeshFormat::Tsm4TierLayout tier_lay;
	if (!GpuMeshFormat::Parse_Tsm4_Header(hdr_buf, sizeof(hdr_buf), size_t(sz), lay, desc, tier_lay)) {
		return false;
	}
	if (out_tier_lay != nullptr) {
		*out_tier_lay = tier_lay;
	}
	GpuMeshFormat::Tsm4TierDesc const & td = desc.Tiers[tier_index];
	if (td.UncompBytes == 0u) {
		return true;
	}
	std::string const norm_path = Normalize_Path_Key(fpath);
	std::string const tkey = Tier_Cache_Key(norm_path, tier_index);
	PayloadPtr cached;
	uint64_t cached_hash = 0ull;
	uint8_t cached_depth = 0u;
	if (Global_Cache().Find(tkey, cached, cached_hash, cached_depth) && cached != nullptr && cached->size() == td.UncompBytes) {
		out_tier_bytes = *cached;
		return true;
	}
	std::vector<std::string> active;
	uint8_t chain_depth = 0u;
	if (!Decompress_Tsm4_Tier_From_Open(fp, fpath, td, tier_index, 0, active, out_tier_bytes, chain_depth)) {
		return false;
	}
	if (chain_depth < uint8_t(MAX_REF_DEPTH) && out_tier_bytes.size() <= PREFIX_CACHE_MAX_BYTES) {
		auto buf = std::make_shared<std::vector<uint8_t>>(out_tier_bytes);
		uint64_t const h = ZstdFile::Hash_Fnv1a64(buf->data(), buf->size());
		Global_Cache().Put(tkey, std::move(buf), h, chain_depth);
	}
	return true;
}

bool Read_Tsm4_Wreck(char const * path, GpuMeshFormat::Tsm4WreckBlob & out_wreck)
{
	out_wreck = GpuMeshFormat::Tsm4WreckBlob();
	if (path == nullptr || path[0] == '\0') {
		return false;
	}
	std::ifstream fp(std::filesystem::path(path), std::ios::binary | std::ios::ate);
	if (!fp) {
		return false;
	}
	std::streamoff const sz = fp.tellg();
	if (sz < std::streamoff(GpuMeshFormat::HEADER_BYTES + GpuMeshFormat::TSM4_DESC_BYTES)
		|| uint64_t(sz) > uint64_t(GpuMeshFormat::FILE_BYTES_MAX)) {
		return false;
	}
	if (!fp.seekg(0, std::ios::beg)) {
		return false;
	}
	uint8_t hdr_buf[GpuMeshFormat::HEADER_BYTES + GpuMeshFormat::TSM4_DESC_BYTES];
	if (!fp.read(reinterpret_cast<char *>(hdr_buf), sizeof(hdr_buf))) {
		return false;
	}
	GpuMeshFormat::Layout lay;
	GpuMeshFormat::Tsm4Desc desc;
	GpuMeshFormat::Tsm4TierLayout tier_lay;
	if (!GpuMeshFormat::Parse_Tsm4_Header(hdr_buf, sizeof(hdr_buf), size_t(sz), lay, desc, tier_lay)
		|| (desc.Flags4 & GpuMeshFormat::TSM4_FLAG_HAS_WRECK) == 0u || desc.CompWreckBytes == 0u) {
		return false;
	}
	std::vector<uint8_t> comp;
	if (!Read_Range_From_Stream(fp, desc.WreckFileOffset, desc.CompWreckBytes, comp)) {
		return false;
	}
	std::vector<uint8_t> raw(desc.UncompWreckBytes);
	if (!ZstdFile::Decompress_Exact(comp.data(), comp.size(), raw.data(), raw.size())) {
		return false;
	}
	return GpuMeshFormat::Parse_Tsm4_Wreck(raw.data(), raw.size(), out_wreck);
}

void Clear_Tsm_Prefix_Cache(void)
{
	Global_Cache().Clear();
}

size_t Prefix_Cache_Bytes(void)
{
	return Global_Cache().Bytes();
}

}	// namespace TsmFile
