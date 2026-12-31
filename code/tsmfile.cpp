/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "tsmfile.h"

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
	uint8_t ChainDepth = 0;
};

struct PrefixCache
{
	std::mutex Mutex;
	std::list<CacheEntry> Lru;
	std::unordered_map<std::string, std::list<CacheEntry>::iterator> Map;
	size_t TotalBytes = 0u;

	bool Find(std::string const & key, PayloadPtr & out_payload, uint8_t & out_chain_depth)
	{
		std::lock_guard<std::mutex> lock(Mutex);
		auto const it = Map.find(key);
		if (it == Map.end()) {
			return false;
		}
		Lru.splice(Lru.begin(), Lru, it->second);
		out_payload = it->second->Payload;
		out_chain_depth = it->second->ChainDepth;
		return true;
	}

	void Put(std::string const & key, PayloadPtr payload, uint8_t chain_depth)
	{
		if (payload == nullptr || payload->empty() || payload->size() > PREFIX_CACHE_MAX_BYTES) {
			return;
		}
		size_t const bytes = payload->size();
		std::lock_guard<std::mutex> lock(Mutex);
		auto const existing = Map.find(key);
		if (existing != Map.end()) {
			TotalBytes -= existing->second->Payload->size();
			Lru.erase(existing->second);
			Map.erase(existing);
		}
		while (TotalBytes + bytes > PREFIX_CACHE_MAX_BYTES && !Lru.empty()) {
			CacheEntry const & victim = Lru.back();
			TotalBytes -= victim.Payload->size();
			Map.erase(victim.Key);
			Lru.pop_back();
		}
		Lru.push_front(CacheEntry{ key, std::move(payload), chain_depth });
		try {
			Map.emplace(key, Lru.begin());
		} catch (...) {
			Lru.pop_front();
			throw;
		}
		TotalBytes += bytes;
	}

	void Erase(std::string const & key)
	{
		std::lock_guard<std::mutex> lock(Mutex);
		auto const existing = Map.find(key);
		if (existing != Map.end()) {
			TotalBytes -= existing->second->Payload->size();
			Lru.erase(existing->second);
			Map.erase(existing);
		}
	}

	void Clear(void)
	{
		std::lock_guard<std::mutex> lock(Mutex);
		Map.clear();
		Lru.clear();
		TotalBytes = 0u;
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

bool Resolve_Ref_Payload(std::filesystem::path const & path, int depth, std::vector<std::string> & active,
	PayloadPtr & out_payload, uint8_t & out_chain_depth)
{
	if (depth > MAX_REF_DEPTH) {
		return false;
	}
	std::string const key = Normalize_Path_Key(path);
	if (std::find(active.begin(), active.end(), key) != active.end()) {
		return false;
	}
	PayloadPtr cached;
	uint8_t cached_depth = 0u;
	if (Global_Cache().Find(key, cached, cached_depth)) {
		if (depth + int(cached_depth) > MAX_REF_DEPTH) {
			return false;
		}
		out_payload = std::move(cached);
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
		Global_Cache().Put(key, buf, 0u);
		out_payload = std::move(buf);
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
		uint8_t parent_depth = 0u;
		bool got_parent = Resolve_Ref_Payload(ref_path, depth + 1, active, parent_payload, parent_depth);
		if (got_parent && parent_payload != nullptr
			&& ZstdFile::Hash_Fnv1a64(parent_payload->data(), parent_payload->size()) != desc.RefPayloadHash) {
			// Evict stale cached entry and reread from disk once in case the base asset was refreshed.
			Global_Cache().Erase(Normalize_Path_Key(ref_path));
			parent_payload.reset();
			parent_depth = 0u;
			got_parent = Resolve_Ref_Payload(ref_path, depth + 1, active, parent_payload, parent_depth);
		}
		active.pop_back();
		if (!got_parent || parent_payload == nullptr
			|| ZstdFile::Hash_Fnv1a64(parent_payload->data(), parent_payload->size()) != desc.RefPayloadHash) {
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
	if (chain_depth < uint8_t(MAX_REF_DEPTH)) {
		Global_Cache().Put(key, buf, chain_depth);
	}
	out_payload = std::move(buf);
	out_chain_depth = chain_depth;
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
	std::vector<uint8_t> raw;
	if (!Read_Raw_File(fpath, raw)) {
		return false;
	}
	if (raw.size() < GpuMeshFormat::HEADER_BYTES) {
		out.swap(raw);
		return true;
	}
	GpuMeshFormat::Header hdr;
	std::memcpy(&hdr, raw.data(), sizeof(hdr));
	if (hdr.Magic != GpuMeshFormat::MAGIC || hdr.Version != GpuMeshFormat::VERSION_3) {
		out.swap(raw);
		return true;
	}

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
			uint8_t ref_depth = 0u;
			bool got_ref = Resolve_Ref_Payload(ref_path, 1, active, ref_payload, ref_depth);
			if (got_ref && ref_payload != nullptr
				&& ZstdFile::Hash_Fnv1a64(ref_payload->data(), ref_payload->size()) != desc.RefPayloadHash) {
				Global_Cache().Erase(Normalize_Path_Key(ref_path));
				ref_payload.reset();
				ref_depth = 0u;
				got_ref = Resolve_Ref_Payload(ref_path, 1, active, ref_payload, ref_depth);
			}
			if (!got_ref
				|| ref_payload == nullptr
				|| ZstdFile::Hash_Fnv1a64(ref_payload->data(), ref_payload->size()) != desc.RefPayloadHash) {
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
		// Cache base and depth-1 payloads so sibling/child TSM3 loads avoid re-reading disk.
		if (chain_depth < uint8_t(MAX_REF_DEPTH) && desc.UncompPayloadBytes <= PREFIX_CACHE_MAX_BYTES) {
			PayloadPtr existing;
			uint8_t existing_depth = 0u;
			if (!Global_Cache().Find(key, existing, existing_depth)) {
				auto cached = std::make_shared<std::vector<uint8_t>>(payload_dst, payload_dst + desc.UncompPayloadBytes);
				Global_Cache().Put(key, std::move(cached), chain_depth);
			}
		}
	}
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
	size_t const probe_bytes = std::min(file_size, GpuMeshFormat::HEADER_BYTES + GpuMeshFormat::TSM3_DESC_BYTES);
	uint8_t probe[GpuMeshFormat::HEADER_BYTES + GpuMeshFormat::TSM3_DESC_BYTES];
	if (!fp.read(reinterpret_cast<char *>(probe), std::streamsize(probe_bytes))) {
		return false;
	}
	GpuMeshFormat::Header hdr;
	std::memcpy(&hdr, probe, sizeof(hdr));
	if (hdr.Magic != GpuMeshFormat::MAGIC) {
		return false;
	}
	if (hdr.Version == GpuMeshFormat::VERSION_3) {
		GpuMeshFormat::Tsm3Desc desc;
		if (probe_bytes < GpuMeshFormat::HEADER_BYTES + GpuMeshFormat::TSM3_DESC_BYTES
			|| !GpuMeshFormat::Parse_Tsm3_Header(probe, probe_bytes, file_size, lay, desc)) {
			return false;
		}
		std::vector<uint8_t> comp_geom(desc.CompGeomBytes);
		if (!fp.read(reinterpret_cast<char *>(comp_geom.data()), std::streamsize(comp_geom.size()))) {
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

void Clear_Tsm_Prefix_Cache(void)
{
	Global_Cache().Clear();
}

}	// namespace TsmFile
