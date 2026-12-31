/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "zstdfile.h"

#include "zstd.h"

namespace ZstdFile {

namespace {

// Trivially destructible flag set by ThreadDCtx::~ThreadDCtx so late calls never touch a destroyed holder.
thread_local bool g_tls_dctx_destroyed = false;

struct ThreadDCtx
{
	ZSTD_DCtx * Ctx = nullptr;
	~ThreadDCtx()
	{
		g_tls_dctx_destroyed = true;
		if (Ctx != nullptr) {
			ZSTD_freeDCtx(Ctx);
			Ctx = nullptr;
		}
	}
	ZSTD_DCtx * Get()
	{
		if (Ctx == nullptr) {
			Ctx = ZSTD_createDCtx();
		}
		return Ctx;
	}
};

struct ScopedDCtx
{
	ZSTD_DCtx * Ctx = nullptr;
	bool Owned = false;
	ScopedDCtx()
	{
		if (!g_tls_dctx_destroyed) {
			thread_local ThreadDCtx holder;
			Ctx = holder.Get();
		}
		if (Ctx == nullptr) {
			Ctx = ZSTD_createDCtx();
			Owned = (Ctx != nullptr);
		}
	}
	~ScopedDCtx()
	{
		if (Owned && Ctx != nullptr) {
			ZSTD_freeDCtx(Ctx);
		}
	}
	ScopedDCtx(ScopedDCtx const &) = delete;
	ScopedDCtx & operator=(ScopedDCtx const &) = delete;
	ScopedDCtx(ScopedDCtx &&) = delete;
	ScopedDCtx & operator=(ScopedDCtx &&) = delete;
};

struct ScopedCCtx
{
	ZSTD_CCtx * Ctx = nullptr;
	ScopedCCtx() : Ctx(ZSTD_createCCtx()) {}
	~ScopedCCtx()
	{
		if (Ctx != nullptr) {
			ZSTD_freeCCtx(Ctx);
		}
	}
	ScopedCCtx(ScopedCCtx const &) = delete;
	ScopedCCtx & operator=(ScopedCCtx const &) = delete;
};

}	// namespace

bool Decompress_Exact(uint8_t const * src, size_t src_size, uint8_t * dst, size_t dst_size)
{
	if (dst_size == 0u) {
		return src_size == 0u;
	}
	if (src == nullptr || src_size == 0u || dst == nullptr) {
		return false;
	}
	ScopedDCtx scoped;
	ZSTD_DCtx * const dctx = scoped.Ctx;
	if (dctx == nullptr) {
		return false;
	}
	ZSTD_DCtx_reset(dctx, ZSTD_reset_session_and_parameters);
	size_t const got = ZSTD_decompressDCtx(dctx, dst, dst_size, src, src_size);
	return !ZSTD_isError(got) && got == dst_size;
}

bool Decompress_With_Prefix(uint8_t const * src, size_t src_size, uint8_t * dst, size_t dst_size,
	uint8_t const * prefix, size_t prefix_size)
{
	if (prefix == nullptr || prefix_size == 0u) {
		return Decompress_Exact(src, src_size, dst, dst_size);
	}
	if (dst_size == 0u) {
		return src_size == 0u;
	}
	if (src == nullptr || src_size == 0u || dst == nullptr) {
		return false;
	}
	ScopedDCtx scoped;
	ZSTD_DCtx * const dctx = scoped.Ctx;
	if (dctx == nullptr) {
		return false;
	}
	ZSTD_DCtx_reset(dctx, ZSTD_reset_session_and_parameters);
	// Allow long-distance window sizes up to 128 MiB so 20+ MiB building prefixes match end-to-end.
	if (ZSTD_isError(ZSTD_DCtx_setParameter(dctx, ZSTD_d_windowLogMax, 27))) {
		return false;
	}
	if (ZSTD_isError(ZSTD_DCtx_refPrefix(dctx, prefix, prefix_size))) {
		return false;
	}
	size_t const got = ZSTD_decompressDCtx(dctx, dst, dst_size, src, src_size);
	ZSTD_DCtx_reset(dctx, ZSTD_reset_session_and_parameters);
	return !ZSTD_isError(got) && got == dst_size;
}

bool Decompress_Frame(uint8_t const * src, size_t src_size, std::vector<uint8_t> & out, size_t max_bytes)
{
	out.clear();
	if (src == nullptr || src_size < 4u) {
		return false;
	}
	unsigned long long const content_size = ZSTD_getFrameContentSize(src, src_size);
	if (content_size == ZSTD_CONTENTSIZE_ERROR
		|| content_size == ZSTD_CONTENTSIZE_UNKNOWN
		|| content_size > max_bytes) {
		return false;
	}
	if (content_size == 0ull) {
		ScopedDCtx scoped;
		if (scoped.Ctx == nullptr) {
			return false;
		}
		ZSTD_DCtx_reset(scoped.Ctx, ZSTD_reset_session_and_parameters);
		uint8_t dummy = 0u;
		size_t const got = ZSTD_decompressDCtx(scoped.Ctx, &dummy, 0u, src, src_size);
		return !ZSTD_isError(got) && got == 0u;
	}
	out.resize(size_t(content_size));
	if (!Decompress_Exact(src, src_size, out.data(), out.size())) {
		out.clear();
		return false;
	}
	return true;
}

bool Decompress_If_Zstd(std::vector<uint8_t> & bytes, size_t max_bytes)
{
	if (!Is_Zstd_Frame(bytes.data(), bytes.size())) {
		return true;
	}
	std::vector<uint8_t> unpacked;
	if (!Decompress_Frame(bytes.data(), bytes.size(), unpacked, max_bytes)) {
		return false;
	}
	bytes.swap(unpacked);
	return true;
}

bool Compress(uint8_t const * src, size_t src_size, std::vector<uint8_t> & out, int level)
{
	out.clear();
	if (src == nullptr && src_size > 0u) {
		return false;
	}
	size_t const bound = ZSTD_compressBound(src_size);
	out.resize(bound);
	size_t const got = ZSTD_compress(out.data(), out.size(), src, src_size, level);
	if (ZSTD_isError(got)) {
		out.clear();
		return false;
	}
	out.resize(got);
	return true;
}

bool Compress_With_Prefix(uint8_t const * src, size_t src_size, uint8_t const * prefix, size_t prefix_size,
	std::vector<uint8_t> & out, int level)
{
	if (prefix == nullptr || prefix_size == 0u) {
		return Compress(src, src_size, out, level);
	}
	out.clear();
	if (src == nullptr && src_size > 0u) {
		return false;
	}
	ScopedCCtx scoped_cctx;
	ZSTD_CCtx * const cctx = scoped_cctx.Ctx;
	if (cctx == nullptr) {
		return false;
	}
	bool ok = !ZSTD_isError(ZSTD_CCtx_setParameter(cctx, ZSTD_c_compressionLevel, level))
		&& !ZSTD_isError(ZSTD_CCtx_setParameter(cctx, ZSTD_c_enableLongDistanceMatching, 1))
		&& !ZSTD_isError(ZSTD_CCtx_setParameter(cctx, ZSTD_c_windowLog, 27))
		&& !ZSTD_isError(ZSTD_CCtx_setPledgedSrcSize(cctx, src_size))
		&& !ZSTD_isError(ZSTD_CCtx_refPrefix(cctx, prefix, prefix_size));
	if (ok) {
		out.resize(ZSTD_compressBound(src_size));
		size_t const got = ZSTD_compress2(cctx, out.data(), out.size(), src, src_size);
		ok = !ZSTD_isError(got);
		if (ok) {
			out.resize(got);
		}
	}
	if (!ok) {
		out.clear();
	}
	return ok;
}

}	// namespace ZstdFile
