// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "mapland.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace MapLand {

namespace {

constexpr int PACK_BLOCK_SIZE = 8192;				// Default blocksize of LZOPipe/LZOStraw/LCWPipe/LCWStraw.
constexpr int LZO_MAX_BLOCK = PACK_BLOCK_SIZE * 2;	// BlockSize + SafetyMargin (lzostraw.cpp:62, lzopipe.cpp:166).
constexpr int LCW_MAX_COMP = PACK_BLOCK_SIZE + PACK_BLOCK_SIZE / 4 + PACK_BLOCK_SIZE / 128 + 4;	// LCW_Comp_Bound(8192) (lcw.h:52).
constexpr std::size_t UU_LINE_LEN = 70;				// INIClass::Put_UUBlock char buffer[71] (ini.cpp:1066).
constexpr std::size_t ISO_RECORD_SIZE = 11;			// 2+2+4+1+1+1 bytes (map.cpp:2329-2334).

// Matches AdjacentCell in coord.cpp:62-71.
constexpr int ADJ_DX[8] = {0, 1, 1, 1, 0, -1, -1, -1};
constexpr int ADJ_DY[8] = {-1, -1, 0, 1, 1, 1, 0, -1};

constexpr char const * LEGACY_ISO_SECTIONS[4] = {"IsoMapPack", "IsoMapPack2", "IsoMapPack3", "IsoMapPack4"};

constexpr char const * SPAWN_SECTIONS[8] = {
	"Spawn1", "Spawn2", "Spawn3", "Spawn4", "Spawn5", "Spawn6", "Spawn7", "Spawn8"
};


bool Is_Trim_Byte(char ch) noexcept
{
	unsigned char const u = static_cast<unsigned char>(ch);
	return u != 0 && u <= 32;
}


std::string_view Trim(std::string_view s) noexcept
{
	while (!s.empty() && Is_Trim_Byte(s.front())) s.remove_prefix(1);
	while (!s.empty() && Is_Trim_Byte(s.back())) s.remove_suffix(1);
	return s;
}


bool Parse_Int_Strict(std::string_view s, int & out) noexcept
{
	s = Trim(s);
	if (s.empty()) return false;
	if (s.front() == '+') s.remove_prefix(1);
	if (s.empty()) return false;
	int val = 0;
	auto const [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val);
	if (ec != std::errc{} || ptr != s.data() + s.size()) return false;
	out = val;
	return true;
}


int Parse_Atoi(std::string_view s) noexcept
{
	s = Trim(s);
	if (s.empty()) return 0;
	bool neg = false;
	if (s.front() == '-') {
		neg = true;
		s.remove_prefix(1);
	} else if (s.front() == '+') {
		s.remove_prefix(1);
	}
	long long val = 0;
	for (char ch : s) {
		if (ch < '0' || ch > '9') break;
		val = val * 10 + (ch - '0');
		if (val > 2147483648ll) break;
	}
	if (neg) val = -val;
	if (val < std::numeric_limits<int>::min()) return std::numeric_limits<int>::min();
	if (val > std::numeric_limits<int>::max()) return std::numeric_limits<int>::max();
	return static_cast<int>(val);
}


bool Parse_Rect(std::string_view s, Rect & out) noexcept
{
	int v[4] = {};
	std::size_t pos = 0;
	for (int i = 0; i < 4; ++i) {
		std::size_t const comma = s.find(',', pos);
		std::string_view const part = (comma == std::string_view::npos) ? s.substr(pos) : s.substr(pos, comma - pos);
		if (!Parse_Int_Strict(part, v[i])) return false;
		if (i < 3) {
			if (comma == std::string_view::npos) return false;
			pos = comma + 1;
		} else if (comma != std::string_view::npos) {
			return false;
		}
	}
	out = Rect{v[0], v[1], v[2], v[3]};
	return true;
}


std::string Format_Rect(Rect const & r)
{
	char buf[64];
	std::snprintf(buf, sizeof(buf), "%d,%d,%d,%d", r.X, r.Y, r.Width, r.Height);
	return std::string(buf);
}


// Token spans matching MapRules::Next_Field / strtok(buf, ",") (skips consecutive commas).
struct Span {
	std::size_t Start = 0;
	std::size_t End = 0;
};


std::vector<Span> Split_Comma_Spans(std::string_view line)
{
	std::vector<Span> spans;
	std::size_t pos = 0;
	while (pos < line.size()) {
		while (pos < line.size() && line[pos] == ',') ++pos;
		if (pos >= line.size()) break;
		std::size_t const start = pos;
		while (pos < line.size() && line[pos] != ',') ++pos;
		spans.push_back(Span{start, pos});
	}
	return spans;
}


struct SpanPatch {
	std::size_t Start = 0;
	std::size_t End = 0;
	std::string Text;
};


std::string Apply_Span_Patches(std::string_view line, std::vector<SpanPatch> & patches)
{
	std::sort(patches.begin(), patches.end(), [](SpanPatch const & a, SpanPatch const & b) {
		return a.Start < b.Start;
	});
	std::string out;
	out.reserve(line.size() + 16);
	std::size_t cursor = 0;
	for (SpanPatch const & p : patches) {
		out.append(line.substr(cursor, p.Start - cursor));
		out.append(p.Text);
		cursor = p.End;
	}
	out.append(line.substr(cursor));
	return out;
}


bool Valid_Waypoint_Key(std::string_view key, int & number) noexcept
{
	if (key.empty() || (key.size() > 1 && key.front() == '0')) return false;
	for (char ch : key) {
		if (ch < '0' || ch > '9') return false;
	}
	int val = 0;
	auto const [ptr, ec] = std::from_chars(key.data(), key.data() + key.size(), val);
	if (ec != std::errc{} || ptr != key.data() + key.size() || val < 0) return false;
	number = val;
	return true;
}


std::uint16_t Read_U16(std::uint8_t const * p) noexcept
{
	return static_cast<std::uint16_t>(p[0]) | (static_cast<std::uint16_t>(p[1]) << 8);
}


std::int16_t Read_I16(std::uint8_t const * p) noexcept
{
	return static_cast<std::int16_t>(Read_U16(p));
}


std::int32_t Read_I32(std::uint8_t const * p) noexcept
{
	std::uint32_t const u = static_cast<std::uint32_t>(p[0])
		| (static_cast<std::uint32_t>(p[1]) << 8)
		| (static_cast<std::uint32_t>(p[2]) << 16)
		| (static_cast<std::uint32_t>(p[3]) << 24);
	return static_cast<std::int32_t>(u);
}


void Append_U16(std::vector<std::uint8_t> & out, std::uint16_t v)
{
	out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
	out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
}


void Append_I16(std::vector<std::uint8_t> & out, std::int16_t v)
{
	Append_U16(out, static_cast<std::uint16_t>(v));
}


void Append_I32(std::vector<std::uint8_t> & out, std::int32_t v)
{
	std::uint32_t const u = static_cast<std::uint32_t>(v);
	out.push_back(static_cast<std::uint8_t>(u & 0xFFu));
	out.push_back(static_cast<std::uint8_t>((u >> 8) & 0xFFu));
	out.push_back(static_cast<std::uint8_t>((u >> 16) & 0xFFu));
	out.push_back(static_cast<std::uint8_t>((u >> 24) & 0xFFu));
}


// =============================================================================
// Base64 (matching INIClass::Get_UUBlock / Put_UUBlock, ini.cpp:1056-1126)
// =============================================================================

int Base64_Value(unsigned char c) noexcept
{
	if (c >= 'A' && c <= 'Z') return c - 'A';
	if (c >= 'a' && c <= 'z') return c - 'a' + 26;
	if (c >= '0' && c <= '9') return c - '0' + 52;
	if (c == '+') return 62;
	if (c == '/') return 63;
	return -1;
}


bool Decode_UUBlock(
	MapText::Document const & doc,
	std::string_view section,
	std::size_t max_decoded,
	std::vector<std::uint8_t> & out,
	std::string & error)
{
	out.clear();
	std::vector<MapText::Entry> const entries = doc.Entries(section);
	if (entries.empty()) return true;

	std::size_t total_chars = 0;
	for (MapText::Entry const & e : entries) total_chars += e.Value.size();

	// Guard allocation before decoding untrusted data.
	std::size_t const est_bytes = (total_chars / 4) * 3 + 3;
	out.reserve(std::min(est_bytes, max_decoded));

	std::uint32_t accum = 0;
	int bits = 0;
	std::size_t data_chars = 0;
	std::size_t pad_chars = 0;

	for (MapText::Entry const & e : entries) {
		for (char ch : e.Value) {
			unsigned char const u = static_cast<unsigned char>(ch);
			if (u <= 32) continue;
			if (ch == '=') {
				++pad_chars;
				if (pad_chars > 2) {
					error = std::string("[") + std::string(section) + "] has invalid Base64 padding.";
					return false;
				}
				continue;
			}
			if (pad_chars > 0) {
				error = std::string("[") + std::string(section) + "] has data after Base64 padding.";
				return false;
			}
			int const v = Base64_Value(u);
			if (v < 0) {
				error = std::string("[") + std::string(section) + "] has an invalid Base64 character.";
				return false;
			}
			accum = (accum << 6) | static_cast<std::uint32_t>(v);
			bits += 6;
			++data_chars;
			if (bits >= 8) {
				bits -= 8;
				if (out.size() >= max_decoded) {
					error = std::string("[") + std::string(section) + "] exceeds the maximum allowed size.";
					return false;
				}
				out.push_back(static_cast<std::uint8_t>((accum >> bits) & 0xFFu));
			}
		}
	}

	if (data_chars == 0 && pad_chars > 0) {
		error = std::string("[") + std::string(section) + "] has empty Base64 data.";
		return false;
	}
	if ((data_chars % 4) == 1) {
		error = std::string("[") + std::string(section) + "] has truncated Base64 data.";
		return false;
	}
	if (pad_chars > 0 && ((data_chars + pad_chars) % 4) != 0) {
		error = std::string("[") + std::string(section) + "] has mismatched Base64 padding.";
		return false;
	}
	return true;
}


std::vector<std::pair<std::string, std::string>> Encode_UUBlock(std::vector<std::uint8_t> const & data)
{
	static constexpr char TABLE[65] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

	std::string encoded;
	encoded.reserve(((data.size() + 2) / 3) * 4);

	std::size_t i = 0;
	std::size_t const n = data.size();
	while (i + 3 <= n) {
		std::uint32_t const v = (static_cast<std::uint32_t>(data[i]) << 16)
			| (static_cast<std::uint32_t>(data[i + 1]) << 8)
			| static_cast<std::uint32_t>(data[i + 2]);
		encoded.push_back(TABLE[(v >> 18) & 63u]);
		encoded.push_back(TABLE[(v >> 12) & 63u]);
		encoded.push_back(TABLE[(v >> 6) & 63u]);
		encoded.push_back(TABLE[v & 63u]);
		i += 3;
	}
	if (i < n) {
		std::uint32_t v = static_cast<std::uint32_t>(data[i]) << 16;
		bool const has2 = (i + 1 < n);
		if (has2) v |= static_cast<std::uint32_t>(data[i + 1]) << 8;
		encoded.push_back(TABLE[(v >> 18) & 63u]);
		encoded.push_back(TABLE[(v >> 12) & 63u]);
		encoded.push_back(has2 ? TABLE[(v >> 6) & 63u] : '=');
		encoded.push_back('=');
	}

	std::vector<std::pair<std::string, std::string>> lines;
	lines.reserve((encoded.size() + UU_LINE_LEN - 1) / UU_LINE_LEN);
	int key = 1;
	for (std::size_t pos = 0; pos < encoded.size(); pos += UU_LINE_LEN) {
		std::size_t const len = std::min(UU_LINE_LEN, encoded.size() - pos);
		lines.emplace_back(std::to_string(key++), encoded.substr(pos, len));
	}
	return lines;
}


// =============================================================================
// Pure LZO1X codec (checked against lzo1x_decompress_safe / LZOStraw::Get)
// =============================================================================

bool LZO1X_Decompress_Block(
	std::uint8_t const * src,
	std::size_t src_len,
	std::uint8_t * dst,
	std::size_t expected_len) noexcept
{
	if (src == nullptr || dst == nullptr || src_len == 0 || expected_len == 0) return false;

	std::size_t ip = 0;
	std::size_t op = 0;

	auto copy_match = [&](std::size_t dist, std::size_t count) noexcept -> bool {
		if (dist == 0 || dist > op || count > expected_len - op) return false;
		std::size_t pos = op - dist;
		for (std::size_t i = 0; i < count; ++i) dst[op + i] = dst[pos + i];
		op += count;
		return true;
	};

	auto read_ext = [&](std::size_t & t, std::size_t base) noexcept -> bool {
		while (true) {
			if (ip >= src_len) return false;
			std::uint8_t const b = src[ip++];
			if (b != 0) {
				if (base + b > expected_len - t) return false;
				t += base + b;
				return true;
			}
			if (255u > expected_len - t) return false;
			t += 255u;
		}
	};

	enum class State { MAIN, FIRST_LIT, MATCH, MATCH_NEXT };
	State state = State::MAIN;
	std::size_t t = 0;

	if (src[ip] > 17) {
		t = static_cast<std::size_t>(src[ip++]) - 17u;
		if (t < 4u) {
			state = State::MATCH_NEXT;
		} else {
			if (t > src_len - ip || t > expected_len - op) return false;
			std::memcpy(dst + op, src + ip, t);
			ip += t;
			op += t;
			state = State::FIRST_LIT;
		}
	}

	for (;;) {
		if (state == State::MAIN) {
			if (ip >= src_len) return false;
			t = src[ip++];
			if (t >= 16u) {
				state = State::MATCH;
				continue;
			}
			if (t == 0u && !read_ext(t, 15u)) return false;
			std::size_t const lit = t + 3u;
			if (lit > src_len - ip || lit > expected_len - op) return false;
			std::memcpy(dst + op, src + ip, lit);
			ip += lit;
			op += lit;
			state = State::FIRST_LIT;
		}

		if (state == State::FIRST_LIT) {
			if (ip >= src_len) return false;
			t = src[ip++];
			if (t >= 16u) {
				state = State::MATCH;
				continue;
			}
			if (ip >= src_len) return false;
			std::size_t const dist = 1u + 0x0800u + (t >> 2) + (static_cast<std::size_t>(src[ip++]) << 2);
			if (!copy_match(dist, 3u)) return false;
			t = src[ip - 2] & 3u;
			state = (t == 0u) ? State::MAIN : State::MATCH_NEXT;
			continue;
		}

		if (state == State::MATCH_NEXT) {
			if (t > src_len - ip || t > expected_len - op) return false;
			std::memcpy(dst + op, src + ip, t);
			ip += t;
			op += t;
			if (ip >= src_len) return false;
			t = src[ip++];
			state = State::MATCH;
		}

		if (state == State::MATCH) {
			if (t >= 64u) {
				if (ip >= src_len) return false;
				std::size_t const dist = 1u + ((t >> 2) & 7u) + (static_cast<std::size_t>(src[ip++]) << 3);
				std::size_t const len = (t >> 5) + 1u;
				if (!copy_match(dist, len)) return false;
			} else if (t >= 32u) {
				t &= 31u;
				if (t == 0u && !read_ext(t, 31u)) return false;
				if (src_len - ip < 2u) return false;
				std::size_t const dist = 1u + (src[ip] >> 2) + (static_cast<std::size_t>(src[ip + 1]) << 6);
				ip += 2;
				if (!copy_match(dist, t + 2u)) return false;
			} else if (t >= 16u) {
				std::size_t dist = (t & 8u) << 11;
				t &= 7u;
				if (t == 0u && !read_ext(t, 7u)) return false;
				if (src_len - ip < 2u) return false;
				dist += (src[ip] >> 2) + (static_cast<std::size_t>(src[ip + 1]) << 6);
				ip += 2;
				if (dist == 0u) {
					return ip == src_len && op == expected_len;
				}
				dist += 0x4000u;
				if (!copy_match(dist, t + 2u)) return false;
			} else {
				if (ip >= src_len) return false;
				std::size_t const dist = 1u + (t >> 2) + (static_cast<std::size_t>(src[ip++]) << 2);
				if (!copy_match(dist, 2u)) return false;
			}

			t = src[ip - 2] & 3u;
			state = (t == 0u) ? State::MAIN : State::MATCH_NEXT;
		}
	}
}


void LZO1X_Compress_Block(std::uint8_t const * src, std::size_t src_len, std::vector<std::uint8_t> & out)
{
	out.clear();
	if (src_len == 0) return;

	if (src_len <= 3u) {
		out.push_back(static_cast<std::uint8_t>(17u + src_len));
		out.insert(out.end(), src, src + src_len);
		out.push_back(0x11u);
		out.push_back(0x00u);
		out.push_back(0x00u);
		return;
	}

	std::array<std::uint16_t, 4096> dict;
	dict.fill(0xFFFFu);

	auto hash4 = [](std::uint8_t const * p) noexcept -> std::size_t {
		std::uint32_t const v = static_cast<std::uint32_t>(p[0])
			| (static_cast<std::uint32_t>(p[1]) << 8)
			| (static_cast<std::uint32_t>(p[2]) << 16)
			| (static_cast<std::uint32_t>(p[3]) << 24);
		return static_cast<std::size_t>((v * 2654435761u) >> 20);
	};

	bool first_emit = true;
	std::size_t last_lit_slot = std::size_t(-1);

	auto emit_literals = [&](std::size_t start, std::size_t len) {
		if (len == 0) return;
		if (first_emit) {
			if (len <= 238u) {
				out.push_back(static_cast<std::uint8_t>(17u + len));
			} else {
				out.push_back(0u);
				std::size_t rem = len - 18u;
				while (rem > 255u) {
					out.push_back(0u);
					rem -= 255u;
				}
				out.push_back(static_cast<std::uint8_t>(rem));
			}
			out.insert(out.end(), src + start, src + start + len);
			first_emit = false;
			last_lit_slot = std::size_t(-1);
		} else if (len <= 3u) {
			out[last_lit_slot] = static_cast<std::uint8_t>(out[last_lit_slot] | static_cast<std::uint8_t>(len));
			out.insert(out.end(), src + start, src + start + len);
		} else {
			std::size_t const k = len - 3u;
			if (k <= 15u) {
				out.push_back(static_cast<std::uint8_t>(k));
			} else {
				out.push_back(0u);
				std::size_t rem = k - 15u;
				while (rem > 255u) {
					out.push_back(0u);
					rem -= 255u;
				}
				out.push_back(static_cast<std::uint8_t>(rem));
			}
			out.insert(out.end(), src + start, src + start + len);
		}
	};

	std::size_t ii = 0;
	std::size_t ip = 1;
	dict[hash4(src)] = 0;

	while (ip + 4u <= src_len) {
		std::size_t const h = hash4(src + ip);
		std::uint16_t const ref = dict[h];
		dict[h] = static_cast<std::uint16_t>(ip);

		if (ref != 0xFFFFu && ref < ip && ip - ref <= 16384u
			&& std::memcmp(src + ref, src + ip, 4u) == 0) {
			std::size_t len = 4u;
			while (ip + len < src_len && src[ref + len] == src[ip + len]) ++len;

			emit_literals(ii, ip - ii);

			std::size_t const dist = ip - ref;
			std::size_t const d = dist - 1u;
			if (len <= 8u && dist <= 2048u) {
				last_lit_slot = out.size();
				out.push_back(static_cast<std::uint8_t>(((len - 1u) << 5) | ((d & 7u) << 2)));
				out.push_back(static_cast<std::uint8_t>(d >> 3));
			} else {
				std::size_t const k = len - 2u;
				if (k <= 31u) {
					out.push_back(static_cast<std::uint8_t>(0x20u | k));
				} else {
					out.push_back(0x20u);
					std::size_t rem = k - 31u;
					while (rem > 255u) {
						out.push_back(0u);
						rem -= 255u;
					}
					out.push_back(static_cast<std::uint8_t>(rem));
				}
				last_lit_slot = out.size();
				out.push_back(static_cast<std::uint8_t>((d & 63u) << 2));
				out.push_back(static_cast<std::uint8_t>(d >> 6));
			}
			first_emit = false;
			ip += len;
			ii = ip;
		} else {
			++ip;
		}
	}

	emit_literals(ii, src_len - ii);
	out.push_back(0x11u);
	out.push_back(0x00u);
	out.push_back(0x00u);
}


bool LZO_Decode_Stream(
	std::vector<std::uint8_t> const & packed,
	std::size_t max_output,
	std::vector<std::uint8_t> & out,
	std::string_view section,
	std::string & error)
{
	out.clear();
	std::size_t pos = 0;
	while (pos < packed.size()) {
		if (packed.size() - pos < 4u) {
			error = std::string("[") + std::string(section) + "] has a truncated LZO block header.";
			return false;
		}
		std::size_t const comp = Read_U16(packed.data() + pos);
		std::size_t const uncomp = Read_U16(packed.data() + pos + 2);
		pos += 4u;

		if (comp == 0u || uncomp == 0u || comp > static_cast<std::size_t>(LZO_MAX_BLOCK)
			|| uncomp > static_cast<std::size_t>(LZO_MAX_BLOCK)) {
			error = std::string("[") + std::string(section) + "] has an out-of-range LZO block header.";
			return false;
		}
		if (comp > packed.size() - pos) {
			error = std::string("[") + std::string(section) + "] ends in the middle of an LZO block.";
			return false;
		}
		if (uncomp > max_output - out.size()) {
			error = std::string("[") + std::string(section) + "] expands past the maximum terrain size.";
			return false;
		}

		std::size_t const old_size = out.size();
		out.resize(old_size + uncomp);
		if (!LZO1X_Decompress_Block(packed.data() + pos, comp, out.data() + old_size, uncomp)) {
			error = std::string("[") + std::string(section) + "] has damaged LZO compressed data.";
			return false;
		}
		pos += comp;
	}
	return true;
}


std::vector<std::uint8_t> LZO_Encode_Stream(std::vector<std::uint8_t> const & plain)
{
	std::vector<std::uint8_t> out;
	out.reserve(plain.size() / 2 + 64);
	std::vector<std::uint8_t> block;
	block.reserve(static_cast<std::size_t>(LZO_MAX_BLOCK));

	std::size_t pos = 0;
	while (pos < plain.size()) {
		std::size_t const chunk = std::min<std::size_t>(PACK_BLOCK_SIZE, plain.size() - pos);
		LZO1X_Compress_Block(plain.data() + pos, chunk, block);
		Append_U16(out, static_cast<std::uint16_t>(block.size()));
		Append_U16(out, static_cast<std::uint16_t>(chunk));
		out.insert(out.end(), block.begin(), block.end());
		pos += chunk;
	}
	return out;
}


// =============================================================================
// Pure LCW codec (checked against LCW_Uncomp_Checked / LCWStraw::Get)
// =============================================================================

bool LCW_Decompress_Block(
	std::uint8_t const * src,
	std::size_t src_len,
	std::uint8_t * dst,
	std::size_t expected_len) noexcept
{
	if (src == nullptr || dst == nullptr || src_len == 0 || expected_len == 0) return false;

	// Matches LCWStraw::Get (lcwstraw.cpp:166): destination zeroed before decode.
	std::memset(dst, 0, expected_len);

	std::size_t ip = 0;
	std::size_t op = 0;
	bool const relative = (src[0] == 0u);
	if (relative) ++ip;

	for (;;) {
		if (op >= expected_len) return true;
		if (ip >= src_len) return false;

		std::uint8_t const op_code = src[ip++];
		std::size_t const room = expected_len - op;
		std::size_t count = 0;
		std::size_t copy_pos = 0;

		if ((op_code & 0x80u) == 0u) {
			if (ip >= src_len) return false;
			count = static_cast<std::size_t>(op_code >> 4) + 3u;
			std::size_t const off = static_cast<std::size_t>(src[ip++]) | (static_cast<std::size_t>(op_code & 0x0Fu) << 8);
			if (off > op) return false;
			copy_pos = op - off;
		} else if ((op_code & 0x40u) == 0u) {
			if (op_code == 0x80u) return op == expected_len;
			count = op_code & 0x3Fu;
			if (count > room) count = room;
			if (count > src_len - ip) return false;
			std::memcpy(dst + op, src + ip, count);
			ip += count;
			op += count;
			continue;
		} else if (op_code == 0xFEu) {
			if (src_len - ip < 3u) return false;
			count = static_cast<std::size_t>(src[ip]) | (static_cast<std::size_t>(src[ip + 1]) << 8);
			std::uint8_t const fill = src[ip + 2];
			ip += 3;
			if (count > room) count = room;
			std::memset(dst + op, fill, count);
			op += count;
			continue;
		} else {
			std::size_t off = 0;
			if (op_code == 0xFFu) {
				if (src_len - ip < 4u) return false;
				count = static_cast<std::size_t>(src[ip]) | (static_cast<std::size_t>(src[ip + 1]) << 8);
				off = static_cast<std::size_t>(src[ip + 2]) | (static_cast<std::size_t>(src[ip + 3]) << 8);
				ip += 4;
			} else {
				if (src_len - ip < 2u) return false;
				count = static_cast<std::size_t>(op_code & 0x3Fu) + 3u;
				off = static_cast<std::size_t>(src[ip]) | (static_cast<std::size_t>(src[ip + 1]) << 8);
				ip += 2;
			}
			if (relative) {
				if (off > op) return false;
				copy_pos = op - off;
			} else {
				if (off >= expected_len) return false;
				copy_pos = off;
			}
		}

		if (count > room) count = room;
		if (count > expected_len - copy_pos) return false;
		for (std::size_t i = 0; i < count; ++i) dst[op + i] = dst[copy_pos + i];
		op += count;
	}
}


void LCW_Compress_Block(std::uint8_t const * src, std::size_t src_len, std::vector<std::uint8_t> & out)
{
	out.clear();
	if (src_len == 0) return;

	std::array<std::uint16_t, 4096> dict;
	dict.fill(0xFFFFu);

	auto hash3 = [](std::uint8_t const * p) noexcept -> std::size_t {
		std::uint32_t const v = static_cast<std::uint32_t>(p[0])
			| (static_cast<std::uint32_t>(p[1]) << 8)
			| (static_cast<std::uint32_t>(p[2]) << 16);
		return static_cast<std::size_t>((v * 2654435761u) >> 20);
	};

	std::size_t lit_start = 0;
	std::size_t lit_len = 0;

	auto flush_literals = [&]() {
		while (lit_len > 0) {
			std::size_t const chunk = std::min<std::size_t>(63u, lit_len);
			out.push_back(static_cast<std::uint8_t>(0x80u | chunk));
			out.insert(out.end(), src + lit_start, src + lit_start + chunk);
			lit_start += chunk;
			lit_len -= chunk;
		}
	};

	std::size_t pos = 0;
	while (pos < src_len) {
		// Fast RLE check: a run of 4+ identical bytes always beats literals (4 bytes out).
		if (pos + 4u <= src_len && src[pos] == src[pos + 1] && src[pos] == src[pos + 2] && src[pos] == src[pos + 3]) {
			std::uint8_t const val = src[pos];
			std::size_t run = 4u;
			while (pos + run < src_len && src[pos + run] == val) ++run;
			flush_literals();
			out.push_back(0xFEu);
			out.push_back(static_cast<std::uint8_t>(run & 0xFFu));
			out.push_back(static_cast<std::uint8_t>((run >> 8) & 0xFFu));
			out.push_back(val);
			if (pos + 3u <= src_len) dict[hash3(src + pos)] = static_cast<std::uint16_t>(pos);
			pos += run;
			lit_start = pos;
			continue;
		}

		if (pos > 0 && pos + 3u <= src_len) {
			std::size_t const h = hash3(src + pos);
			std::uint16_t const ref = dict[h];
			dict[h] = static_cast<std::uint16_t>(pos);

			if (ref != 0xFFFFu && ref < pos && src[ref] == src[pos] && src[ref + 1] == src[pos + 1] && src[ref + 2] == src[pos + 2]) {
				std::size_t len = 3u;
				while (pos + len < src_len && src[ref + len] == src[pos + len]) ++len;
				std::size_t const back = pos - ref;

				// Never emit a short copy as the very first byte of the block (could start with 0x00 -> relative mode).
				if (!out.empty() && lit_len == 0 && len <= 10u && back <= 0x0FFFu) {
					out.push_back(static_cast<std::uint8_t>(((len - 3u) << 4) | ((back >> 8) & 0x0Fu)));
					out.push_back(static_cast<std::uint8_t>(back & 0xFFu));
					pos += len;
					lit_start = pos;
					continue;
				}
				if (len >= 4u || (len == 3u && back <= 0x0FFFu && (!out.empty() || lit_len > 0))) {
					flush_literals();
					if (len <= 10u && back <= 0x0FFFu) {
						out.push_back(static_cast<std::uint8_t>(((len - 3u) << 4) | ((back >> 8) & 0x0Fu)));
						out.push_back(static_cast<std::uint8_t>(back & 0xFFu));
					} else if (len <= 64u) {
						out.push_back(static_cast<std::uint8_t>(0xC0u | (len - 3u)));
						out.push_back(static_cast<std::uint8_t>(ref & 0xFFu));
						out.push_back(static_cast<std::uint8_t>((ref >> 8) & 0xFFu));
					} else {
						out.push_back(0xFFu);
						out.push_back(static_cast<std::uint8_t>(len & 0xFFu));
						out.push_back(static_cast<std::uint8_t>((len >> 8) & 0xFFu));
						out.push_back(static_cast<std::uint8_t>(ref & 0xFFu));
						out.push_back(static_cast<std::uint8_t>((ref >> 8) & 0xFFu));
					}
					pos += len;
					lit_start = pos;
					continue;
				}
			}
		} else if (pos + 3u <= src_len) {
			dict[hash3(src + pos)] = static_cast<std::uint16_t>(pos);
		}

		if (lit_len == 0) lit_start = pos;
		++lit_len;
		++pos;
	}

	flush_literals();
	out.push_back(0x80u);
}


bool LCW_Decode_Stream(
	std::vector<std::uint8_t> const & packed,
	std::size_t expected_total,
	std::vector<std::uint8_t> & out,
	std::string_view section,
	std::string & error)
{
	out.clear();
	out.reserve(expected_total);
	std::size_t pos = 0;

	while (pos < packed.size()) {
		if (packed.size() - pos < 4u) {
			error = std::string("[") + std::string(section) + "] has a truncated LCW block header.";
			return false;
		}
		std::size_t const comp = Read_U16(packed.data() + pos);
		std::size_t const uncomp = Read_U16(packed.data() + pos + 2);
		pos += 4u;

		if (comp == 0u || comp > static_cast<std::size_t>(LCW_MAX_COMP)
			|| uncomp == 0u || uncomp > static_cast<std::size_t>(PACK_BLOCK_SIZE)) {
			error = std::string("[") + std::string(section) + "] has an out-of-range LCW block header.";
			return false;
		}
		if (comp > packed.size() - pos) {
			error = std::string("[") + std::string(section) + "] ends in the middle of an LCW block.";
			return false;
		}
		if (uncomp > expected_total - out.size()) {
			error = std::string("[") + std::string(section) + "] expands past the expected overlay grid size.";
			return false;
		}

		std::size_t const old_size = out.size();
		out.resize(old_size + uncomp);
		if (!LCW_Decompress_Block(packed.data() + pos, comp, out.data() + old_size, uncomp)) {
			error = std::string("[") + std::string(section) + "] has damaged LCW compressed data.";
			return false;
		}
		pos += comp;
	}

	if (out.size() != expected_total) {
		error = std::string("[") + std::string(section) + "] is truncated.";
		return false;
	}
	return true;
}


std::vector<std::uint8_t> LCW_Encode_Stream(std::vector<std::uint8_t> const & plain)
{
	std::vector<std::uint8_t> out;
	out.reserve(plain.size() / 4 + 64);
	std::vector<std::uint8_t> block;
	block.reserve(static_cast<std::size_t>(LCW_MAX_COMP));

	std::size_t pos = 0;
	while (pos < plain.size()) {
		std::size_t const chunk = std::min<std::size_t>(PACK_BLOCK_SIZE, plain.size() - pos);
		LCW_Compress_Block(plain.data() + pos, chunk, block);
		Append_U16(out, static_cast<std::uint16_t>(block.size()));
		Append_U16(out, static_cast<std::uint16_t>(chunk));
		out.insert(out.end(), block.begin(), block.end());
		pos += chunk;
	}
	return out;
}


// =============================================================================
// Fast single-pass section splicing for MapText::Document
// =============================================================================

struct SectionReplacement {
	std::string Name;
	bool Remove = false;
	std::vector<std::pair<std::string, std::string>> Entries;
};


struct RawLine {
	std::size_t Start = 0;
	std::size_t End = 0;
	bool IsHeader = false;
	bool IsEntry = false;
	bool IsBlank = false;
	std::string SectionName;
};


std::string_view Detect_Eol(std::string const & text) noexcept
{
	if (void const * lf = std::memchr(text.data(), '\n', text.size())) {
		std::size_t const pos = static_cast<std::size_t>(static_cast<char const *>(lf) - text.data());
		if (pos > 0 && text[pos - 1] == '\r') return "\r\n";
		return "\n";
	}
	return "\r\n";
}


// Splices bulk section replacements into doc in O(file bytes) while leaving every untouched byte verbatim.
void Splice_Sections(MapText::Document & doc, std::vector<SectionReplacement> const & reps)
{
	if (reps.empty()) return;

	std::unordered_map<std::string, std::size_t> rep_index;
	rep_index.reserve(reps.size() * 2);
	for (std::size_t i = 0; i < reps.size(); ++i) rep_index[reps[i].Name] = i;

	std::string const & text = doc.Bytes();
	std::string_view const eol = Detect_Eol(text);

	// Scan lines using MapText::Document's exact header/entry/blank rules (maptext.cpp:492-598).
	std::vector<RawLine> lines;
	std::size_t pos = 0;
	while (pos < text.size()) {
		std::size_t end = text.size();
		if (void const * lf = std::memchr(text.data() + pos, '\n', text.size() - pos)) {
			end = static_cast<std::size_t>(static_cast<char const *>(lf) - text.data()) + 1;
		}

		std::size_t stop = end;
		if (stop > pos && text[stop - 1] == '\n') --stop;
		while (stop > pos && text[stop - 1] == '\r') --stop;
		bool const blank = (stop == pos);

		if (void const * nul = std::memchr(text.data() + pos, '\0', stop - pos)) {
			stop = static_cast<std::size_t>(static_cast<char const *>(nul) - text.data());
		}

		RawLine rl;
		rl.Start = pos;
		rl.End = end;
		rl.IsBlank = blank;

		std::size_t first = pos;
		while (first < stop && Is_Trim_Byte(text[first])) ++first;

		if (first < stop && text[first] == '[') {
			if (void const * close = std::memchr(text.data() + first + 1, ']', stop - (first + 1))) {
				std::size_t const close_pos = static_cast<std::size_t>(static_cast<char const *>(close) - text.data());
				rl.IsHeader = true;
				rl.SectionName.reserve(close_pos - (first + 1));
				for (std::size_t k = first + 1; k < close_pos; ++k) {
					if (text[k] != '\r') rl.SectionName.push_back(text[k]);
				}
			}
		}

		if (!rl.IsHeader) {
			std::size_t code_end = stop;
			if (void const * semi = std::memchr(text.data() + pos, ';', stop - pos)) {
				code_end = static_cast<std::size_t>(static_cast<char const *>(semi) - text.data());
			}
			if (void const * eq = std::memchr(text.data() + pos, '=', code_end - pos)) {
				std::size_t const eq_pos = static_cast<std::size_t>(static_cast<char const *>(eq) - text.data());
				std::size_t ks = pos;
				while (ks < eq_pos && Is_Trim_Byte(text[ks])) ++ks;
				std::size_t ke = eq_pos;
				while (ke > ks && Is_Trim_Byte(text[ke - 1])) --ke;
				std::size_t vs = eq_pos + 1;
				while (vs < code_end && Is_Trim_Byte(text[vs])) ++vs;
				std::size_t ve = code_end;
				while (ve > vs && Is_Trim_Byte(text[ve - 1])) --ve;
				if (ks < ke && vs < ve) rl.IsEntry = true;
			}
		}

		lines.push_back(std::move(rl));
		pos = end;
	}

	struct BlockSpan {
		std::size_t HeaderLine = 0;
		std::size_t EndLine = 0;
		std::string Name;
	};
	std::vector<BlockSpan> blocks;
	std::size_t digest_block = std::size_t(-1);
	for (std::size_t i = 0; i < lines.size(); ++i) {
		if (lines[i].IsHeader) {
			if (!blocks.empty()) blocks.back().EndLine = i;
			if (digest_block == std::size_t(-1) && lines[i].SectionName == "Digest") digest_block = blocks.size();
			blocks.push_back(BlockSpan{i, lines.size(), lines[i].SectionName});
		}
	}

	auto emit_entries = [&](std::string & out, SectionReplacement const & r) {
		out.push_back('[');
		out.append(r.Name);
		out.push_back(']');
		out.append(eol);
		for (auto const & [k, v] : r.Entries) {
			out.append(k);
			out.push_back('=');
			out.append(v);
			out.append(eol);
		}
	};

	std::vector<bool> emitted(reps.size(), false);
	std::string out;
	out.reserve(text.size() + 4096);

	// Copy any prefix before first header verbatim.
	std::size_t const first_header_byte = blocks.empty() ? text.size() : lines[blocks.front().HeaderLine].Start;
	out.append(text, 0, first_header_byte);

	auto emit_new_sections = [&]() -> bool {
		bool emitted_any = false;
		for (std::size_t i = 0; i < reps.size(); ++i) {
			if (emitted[i] || reps[i].Remove || reps[i].Entries.empty()) continue;
			if (!out.empty()) {
				if (out.back() != '\n') {
					out.append(eol);
					out.append(eol);
				} else {
					bool trailing_blank = false;
					if (out.size() >= 2 && out[out.size() - 2] == '\n') trailing_blank = true;
					if (out.size() >= 3 && out[out.size() - 2] == '\r' && out[out.size() - 3] == '\n') trailing_blank = true;
					if (!trailing_blank) out.append(eol);
				}
			}
			emit_entries(out, reps[i]);
			emitted[i] = true;
			emitted_any = true;
		}
		return emitted_any;
	};

	for (std::size_t bi = 0; bi < blocks.size(); ++bi) {
		if (bi == digest_block) {
			if (emit_new_sections() && !out.empty() && out.back() == '\n') {
				bool trailing_blank = false;
				if (out.size() >= 2 && out[out.size() - 2] == '\n') trailing_blank = true;
				if (out.size() >= 3 && out[out.size() - 2] == '\r' && out[out.size() - 3] == '\n') trailing_blank = true;
				if (!trailing_blank) out.append(eol);
			}
		}

		BlockSpan const & blk = blocks[bi];
		auto it = rep_index.find(blk.Name);
		if (it == rep_index.end()) {
			std::size_t const start_b = lines[blk.HeaderLine].Start;
			std::size_t const end_b = (blk.EndLine < lines.size()) ? lines[blk.EndLine].Start : text.size();
			out.append(text, start_b, end_b - start_b);
			continue;
		}

		// Preserve any non-blank comment lines after the last entry in this block.
		std::size_t last_entry = blk.HeaderLine;
		for (std::size_t li = blk.EndLine; li > blk.HeaderLine + 1; --li) {
			if (lines[li - 1].IsEntry) {
				last_entry = li - 1;
				break;
			}
		}
		std::size_t tail_start = blk.EndLine;
		for (std::size_t li = last_entry + 1; li < blk.EndLine; ++li) {
			if (!lines[li].IsBlank) {
				tail_start = li;
				break;
			}
		}

		SectionReplacement const & rep = reps[it->second];
		if (!emitted[it->second] && !rep.Remove && !rep.Entries.empty()) {
			// Keep original header line verbatim.
			RawLine const & hdr = lines[blk.HeaderLine];
			out.append(text, hdr.Start, hdr.End - hdr.Start);
			if (hdr.End == hdr.Start || text[hdr.End - 1] != '\n') out.append(eol);
			for (auto const & [k, v] : rep.Entries) {
				out.append(k);
				out.push_back('=');
				out.append(v);
				out.append(eol);
			}
			// Keep one blank separator if another block or trailing comment follows.
			if (tail_start < lines.size() || bi + 1 < blocks.size()) out.append(eol);
			emitted[it->second] = true;
		}

		if (tail_start < blk.EndLine) {
			std::size_t const start_b = lines[tail_start].Start;
			std::size_t const end_b = (blk.EndLine < lines.size()) ? lines[blk.EndLine].Start : text.size();
			out.append(text, start_b, end_b - start_b);
		}
	}

	if (digest_block == std::size_t(-1)) emit_new_sections();

	doc = MapText::Document(std::move(out));
}


// =============================================================================
// 128-bit FNV-1a-style hash helpers for change detection
// =============================================================================

struct Hasher {
	std::uint64_t A = 14695981039346656037ull;
	std::uint64_t B = 1099511628211ull ^ 0x9E3779B97F4A7C15ull;

	void Mix_Byte(std::uint8_t b) noexcept
	{
		A ^= b;
		A *= 1099511628211ull;
		B ^= static_cast<std::uint64_t>(b) + 0x9E3779B97F4A7C15ull + (B << 6) + (B >> 2);
		B *= 6364136223846793005ull;
	}

	void Mix_I32(std::int32_t v) noexcept
	{
		std::uint32_t const u = static_cast<std::uint32_t>(v);
		Mix_Byte(static_cast<std::uint8_t>(u & 0xFFu));
		Mix_Byte(static_cast<std::uint8_t>((u >> 8) & 0xFFu));
		Mix_Byte(static_cast<std::uint8_t>((u >> 16) & 0xFFu));
		Mix_Byte(static_cast<std::uint8_t>((u >> 24) & 0xFFu));
	}
};


bool Tube_Fits_Dims(Tube const & tube, int width, int height) noexcept
{
	if (tube.Steps.size() > static_cast<std::size_t>(MAX_TUBE_STEPS)) return false;
	if (tube.Steps.empty() && tube.Enter != tube.Exit) return false;
	if (!In_Map(width, height, tube.Enter.X, tube.Enter.Y)) return false;
	if (!In_Map(width, height, tube.Exit.X, tube.Exit.Y)) return false;

	Place cur = tube.Enter;
	for (int d : tube.Steps) {
		if (d < 0 || d > 7) return false;
		cur = Adjacent(cur, d);
		if (!In_Map(width, height, cur.X, cur.Y)) return false;
	}
	return true;
}


std::string Format_Tube(Tube const & t)
{
	std::string out;
	out.reserve(320);
	char head[64];
	std::snprintf(head, sizeof(head), "%d,%d,%d,%d,%d", t.Enter.X, t.Enter.Y, t.EnterDir, t.Exit.X, t.Exit.Y);
	out.append(head);

	// Matches TubeClass::Write_INI (tube.cpp:167-169): 100 direction slots padded with -1.
	std::size_t const steps = std::min<std::size_t>(t.Steps.size(), MAX_TUBE_STEPS);
	for (std::size_t i = 0; i < 100u; ++i) {
		if (i < steps) {
			out.push_back(',');
			out.append(std::to_string(t.Steps[i]));
		} else {
			out.append(",-1");
		}
	}
	return out;
}

}


// =============================================================================
// Public geometry helpers
// =============================================================================

bool Size_Fits(int width, int height) noexcept
{
	return width >= 1 && height >= 1 && width <= MAX_SIZE_SUM - height;
}


bool In_Map(int width, int height, int x, int y) noexcept
{
	if (width < 1 || height < 1) return false;
	return (x + y > width) && (x - y < width) && (y - x < width) && (x + y <= width + 2 * height);
}


int Overlay_File_Side(int width, int height) noexcept
{
	return (width + height <= OVERLAY_SIDE_SMALL) ? OVERLAY_SIDE_SMALL : OVERLAY_SIDE_LARGE;
}


Place Adjacent(Place cell, int dir) noexcept
{
	int const d = dir & 7;
	return Place{cell.X + ADJ_DX[d], cell.Y + ADJ_DY[d]};
}


// =============================================================================
// Change
// =============================================================================

Change Change::Inverted() const
{
	Change out;
	out.Edits.reserve(Edits.size());
	for (std::size_t i = Edits.size(); i > 0; --i) {
		CellEdit const & e = Edits[i - 1];
		out.Edits.push_back(CellEdit{e.X, e.Y, e.After, e.Before});
	}
	return out;
}


void Change::Invert()
{
	std::reverse(Edits.begin(), Edits.end());
	for (CellEdit & e : Edits) std::swap(e.Before, e.After);
}


void Change::Merge(Change const & next)
{
	if (next.Edits.empty()) return;

	auto key_of = [](int x, int y) noexcept -> std::uint64_t {
		return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(y)) << 32)
			| static_cast<std::uint32_t>(x);
	};

	std::unordered_map<std::uint64_t, std::size_t> pos;
	pos.reserve((Edits.size() + next.Edits.size()) * 2);

	std::vector<CellEdit> merged;
	merged.reserve(Edits.size() + next.Edits.size());

	auto fold = [&](CellEdit const & e) {
		if (e.Before == e.After) return;
		std::uint64_t const k = key_of(e.X, e.Y);
		auto it = pos.find(k);
		if (it == pos.end()) {
			pos.emplace(k, merged.size());
			merged.push_back(e);
		} else {
			merged[it->second].After = e.After;
		}
	};

	for (CellEdit const & e : Edits) fold(e);
	for (CellEdit const & e : next.Edits) fold(e);

	merged.erase(std::remove_if(merged.begin(), merged.end(), [](CellEdit const & e) {
		return e.Before == e.After;
	}), merged.end());

	Edits = std::move(merged);
}


Change Change::Merged(Change const & first, Change const & next)
{
	Change out = first;
	out.Merge(next);
	return out;
}


// =============================================================================
// Land: hashing and baseline
// =============================================================================

Land::Digest Land::Hash_Iso() const noexcept
{
	Hasher h;
	int const w = MapSize.Width;
	int const ht = MapSize.Height;
	for (int y = 1; y < GridExtent; ++y) {
		std::size_t const row = static_cast<std::size_t>(y) * static_cast<std::size_t>(GridExtent);
		for (int x = 1; x < GridExtent; ++x) {
			if (!In_Map(w, ht, x, y)) continue;
			Cell const & c = Cells[row + static_cast<std::size_t>(x)];
			h.Mix_Byte(c.Present ? 1u : 0u);
			h.Mix_I32(c.Tile);
			h.Mix_Byte(c.SubTile);
			h.Mix_Byte(static_cast<std::uint8_t>(c.Height));
			h.Mix_Byte(c.Ice);
		}
	}
	return Digest{h.A, h.B};
}


Land::Digest Land::Hash_Overlay() const noexcept
{
	Hasher h;
	int const w = MapSize.Width;
	int const ht = MapSize.Height;
	for (int y = 1; y < GridExtent; ++y) {
		std::size_t const row = static_cast<std::size_t>(y) * static_cast<std::size_t>(GridExtent);
		for (int x = 1; x < GridExtent; ++x) {
			if (!In_Map(w, ht, x, y)) continue;
			h.Mix_I32(Cells[row + static_cast<std::size_t>(x)].Overlay);
		}
	}
	return Digest{h.A, h.B};
}


Land::Digest Land::Hash_Overlay_Data() const noexcept
{
	Hasher h;
	int const w = MapSize.Width;
	int const ht = MapSize.Height;
	for (int y = 1; y < GridExtent; ++y) {
		std::size_t const row = static_cast<std::size_t>(y) * static_cast<std::size_t>(GridExtent);
		for (int x = 1; x < GridExtent; ++x) {
			if (!In_Map(w, ht, x, y)) continue;
			h.Mix_Byte(Cells[row + static_cast<std::size_t>(x)].OverlayData);
		}
	}
	return Digest{h.A, h.B};
}


Land::Digest Land::Hash_Tubes() const noexcept
{
	Hasher h;
	h.Mix_I32(static_cast<std::int32_t>(TubeList.size()));
	for (Tube const & t : TubeList) {
		h.Mix_I32(t.Enter.X);
		h.Mix_I32(t.Enter.Y);
		h.Mix_I32(t.EnterDir);
		h.Mix_I32(t.Exit.X);
		h.Mix_I32(t.Exit.Y);
		h.Mix_I32(static_cast<std::int32_t>(t.Steps.size()));
		for (int d : t.Steps) h.Mix_I32(d);
	}
	return Digest{h.A, h.B};
}


void Land::Capture_Baseline(bool had_iso, bool had_ov, bool had_ovd, bool had_tubes)
{
	Loaded.Valid = true;
	Loaded.Size = MapSize;
	Loaded.LocalSize = LocalSize;
	Loaded.HasLocalSize = HasLocalSize;
	Loaded.Theater = TheaterName;
	Loaded.HasTheater = HasTheater;
	Loaded.HadIso = had_iso;
	Loaded.HadOverlay = had_ov;
	Loaded.HadOverlayData = had_ovd;
	Loaded.HadTubes = had_tubes;
	Loaded.Iso = Hash_Iso();
	Loaded.Overlay = Hash_Overlay();
	Loaded.OverlayData = Hash_Overlay_Data();
	Loaded.Tubes = Hash_Tubes();
}


// =============================================================================
// Land: Create & Read
// =============================================================================

bool Land::Create(int width, int height, std::string_view theater, std::int32_t fill_tile, std::int8_t fill_height)
{
	if (!Size_Fits(width, height)) return false;
	MapSize = Rect{0, 0, width, height};
	LocalSize = MapSize;
	HasLocalSize = true;
	TheaterName = theater.empty() ? std::string("TEMPERATE") : std::string(theater);
	HasTheater = true;
	NewIniFormat = 4;
	GridExtent = width + height;
	Cells.assign(static_cast<std::size_t>(GridExtent) * static_cast<std::size_t>(GridExtent), Cell{});
	for (int y = 1; y < GridExtent; ++y) {
		std::size_t const row = static_cast<std::size_t>(y) * static_cast<std::size_t>(GridExtent);
		for (int x = 1; x < GridExtent; ++x) {
			if (!In_Map(width, height, x, y)) continue;
			Cell & c = Cells[row + static_cast<std::size_t>(x)];
			c.Tile = fill_tile;
			c.Height = fill_height;
			c.Present = true;
		}
	}
	TubeList.clear();
	ReadDiag = ReadInfo{};
	Loaded = Baseline{};
	return true;
}


bool Land::Read(MapText::Document const & doc, std::string & error)
{
	error.clear();

	auto const size_raw = doc.Get("Map", "Size");
	if (!size_raw) {
		error = "[Map] Size is missing.";
		return false;
	}
	Rect parsed_size;
	if (!Parse_Rect(*size_raw, parsed_size)) {
		error = "[Map] Size is invalid.";
		return false;
	}
	if (!Size_Fits(parsed_size.Width, parsed_size.Height)) {
		error = "[Map] Size is outside the engine limit (width >= 1, height >= 1, width + height <= 999).";
		return false;
	}
	// DisplayClass::Set_Map_Dimensions normalizes PlayRect.X/Y to 0 (map.cpp:837-838).
	Rect const map_size{0, 0, parsed_size.Width, parsed_size.Height};

	Rect local_size = map_size;
	bool has_local = false;
	if (auto const local_raw = doc.Get("Map", "LocalSize")) {
		if (!Parse_Rect(*local_raw, local_size)) {
			error = "[Map] LocalSize is invalid.";
			return false;
		}
		has_local = true;
	}

	std::string theater = "TEMPERATE";
	bool has_theater = false;
	if (auto const th_raw = doc.Get("Map", "Theater")) {
		theater = *th_raw;
		has_theater = true;
	}

	int new_ini_fmt = 4;
	if (auto const fmt_raw = doc.Get("Basic", "NewINIFormat")) {
		new_ini_fmt = Parse_Atoi(*fmt_raw);
	}

	int default_level = 0;
	if (auto const lvl_raw = doc.Get("Map", "Level")) {
		default_level = std::clamp(Parse_Atoi(*lvl_raw), -128, 127);
	}

	int const w = map_size.Width;
	int const h = map_size.Height;
	int const extent = w + h;
	int const side = Overlay_File_Side(w, h);
	std::size_t const side_cells = static_cast<std::size_t>(side) * static_cast<std::size_t>(side);

	std::vector<Cell> cells(static_cast<std::size_t>(extent) * static_cast<std::size_t>(extent));
	if (default_level != 0) {
		for (int y = 1; y < extent; ++y) {
			std::size_t const row = static_cast<std::size_t>(y) * static_cast<std::size_t>(extent);
			for (int x = 1; x < extent; ++x) {
				if (In_Map(w, h, x, y)) cells[row + static_cast<std::size_t>(x)].Height = static_cast<std::int8_t>(default_level);
			}
		}
	}

	ReadInfo diag;

	// 1. [IsoMapPack5]
	bool const has_iso5 = doc.Has("IsoMapPack5") && !doc.Entries("IsoMapPack5").empty();
	if (!has_iso5) {
		for (char const * legacy : LEGACY_ISO_SECTIONS) {
			if (doc.Has(legacy) && !doc.Entries(legacy).empty()) {
				error = std::string("Legacy terrain pack [") + legacy + "] is not supported; expected [IsoMapPack5].";
				return false;
			}
		}
	} else {
		std::size_t const max_plain = side_cells * ISO_RECORD_SIZE + 4u;
		std::size_t const max_packed = ((max_plain + PACK_BLOCK_SIZE - 1u) / PACK_BLOCK_SIZE)
			* (static_cast<std::size_t>(LZO_MAX_BLOCK) + 4u);

		std::vector<std::uint8_t> packed;
		if (!Decode_UUBlock(doc, "IsoMapPack5", max_packed, packed, error)) return false;
		if (packed.empty()) {
			error = "[IsoMapPack5] is empty.";
			return false;
		}

		std::vector<std::uint8_t> plain;
		if (!LZO_Decode_Stream(packed, max_plain, plain, "IsoMapPack5", error)) return false;
		if (plain.empty()) {
			error = "[IsoMapPack5] decoded to zero bytes.";
			return false;
		}

		bool terminated = false;
		std::size_t pos = 0;
		while (pos + 4u <= plain.size()) {
			int const cx = Read_I16(plain.data() + pos);
			int const cy = Read_I16(plain.data() + pos + 2);
			pos += 4u;
			if (cx == 0 && cy == 0) {
				terminated = true;
				break;
			}
			if (plain.size() - pos < 7u) {
				error = "[IsoMapPack5] ends in the middle of a cell record.";
				return false;
			}
			std::int32_t const tile = Read_I32(plain.data() + pos);
			std::uint8_t const sub = plain[pos + 4];
			std::int8_t const height = static_cast<std::int8_t>(plain[pos + 5]);
			std::uint8_t const ice = plain[pos + 6];
			pos += 7u;

			if (In_Map(w, h, cx, cy)) {
				Cell & c = cells[static_cast<std::size_t>(cy) * static_cast<std::size_t>(extent) + static_cast<std::size_t>(cx)];
				if (c.Present) ++diag.DuplicateIsoCells;
				c.Tile = tile;
				c.SubTile = sub;
				c.Height = height;
				c.Ice = ice;
				c.Present = true;
			} else {
				diag.OutsideIso.push_back(OutsideCell{cx, cy, tile, sub, height, ice});
			}
		}

		if (!terminated && pos != plain.size()) {
			error = "[IsoMapPack5] is truncated before its end marker.";
			return false;
		}
		diag.IsoTerminated = terminated;
	}

	// Count in-map cells left out of [IsoMapPack5].
	for (int y = 1; y < extent; ++y) {
		std::size_t const row = static_cast<std::size_t>(y) * static_cast<std::size_t>(extent);
		for (int x = 1; x < extent; ++x) {
			if (In_Map(w, h, x, y) && !cells[row + static_cast<std::size_t>(x)].Present) {
				++diag.MissingCells;
			}
		}
	}

	// 2. [OverlayPack] and [OverlayDataPack]
	bool const has_ov = doc.Has("OverlayPack") && !doc.Entries("OverlayPack").empty();
	bool const has_ovd = doc.Has("OverlayDataPack") && !doc.Entries("OverlayDataPack").empty();
	bool const extended_ov = (new_ini_fmt >= 5);
	std::size_t const ov_bpc = extended_ov ? 2u : 1u;

	std::vector<std::uint8_t> ov_plain;
	std::vector<std::uint8_t> ovd_plain;

	if (has_ov) {
		std::size_t const expected = side_cells * ov_bpc;
		std::size_t const max_packed = expected + expected / 16u + 4096u;
		std::vector<std::uint8_t> packed;
		if (!Decode_UUBlock(doc, "OverlayPack", max_packed, packed, error)) return false;
		if (!LCW_Decode_Stream(packed, expected, ov_plain, "OverlayPack", error)) return false;
	}

	if (has_ovd) {
		std::size_t const expected = side_cells;
		std::size_t const max_packed = expected + expected / 16u + 4096u;
		std::vector<std::uint8_t> packed;
		if (!Decode_UUBlock(doc, "OverlayDataPack", max_packed, packed, error)) return false;
		if (!LCW_Decode_Stream(packed, expected, ovd_plain, "OverlayDataPack", error)) return false;
	}

	if (has_ov || has_ovd) {
		for (int y = 0; y < side; ++y) {
			std::size_t const srow = static_cast<std::size_t>(y) * static_cast<std::size_t>(side);
			for (int x = 0; x < side; ++x) {
				std::size_t const idx = srow + static_cast<std::size_t>(x);
				std::int32_t ov = OVERLAY_NONE;
				if (has_ov) {
					if (extended_ov) {
						std::uint16_t const raw = Read_U16(ov_plain.data() + idx * 2u);
						ov = (raw == 0xFFFFu) ? OVERLAY_NONE : static_cast<std::int32_t>(raw);
					} else {
						std::uint8_t const raw = ov_plain[idx];
						ov = (raw == 0xFFu) ? OVERLAY_NONE : static_cast<std::int32_t>(raw);
					}
				}
				std::uint8_t const ovd = has_ovd ? ovd_plain[idx] : 0u;

				if (In_Map(w, h, x, y)) {
					Cell & c = cells[static_cast<std::size_t>(y) * static_cast<std::size_t>(extent) + static_cast<std::size_t>(x)];
					c.Overlay = ov;
					c.OverlayData = ovd;
				} else if (ov != OVERLAY_NONE || ovd != 0u) {
					diag.OutsideOverlays.push_back(OutsideOverlay{x, y, ov, ovd});
				}
			}
		}
	}

	// 3. [Tubes] (tube.cpp:182-241)
	bool const has_tubes = doc.Has("Tubes") && !doc.Entries("Tubes").empty();
	std::vector<Tube> tubes;
	if (has_tubes) {
		for (MapText::Entry const & e : doc.Entries("Tubes")) {
			std::vector<Span> const spans = Split_Comma_Spans(e.Value);
			if (spans.size() < 6u) {
				++diag.SkippedTubes;
				continue;
			}
			Tube t;
			t.Enter.X = Parse_Atoi(std::string_view(e.Value).substr(spans[0].Start, spans[0].End - spans[0].Start));
			t.Enter.Y = Parse_Atoi(std::string_view(e.Value).substr(spans[1].Start, spans[1].End - spans[1].Start));
			t.EnterDir = Parse_Atoi(std::string_view(e.Value).substr(spans[2].Start, spans[2].End - spans[2].Start));
			t.Exit.X = Parse_Atoi(std::string_view(e.Value).substr(spans[3].Start, spans[3].End - spans[3].Start));
			t.Exit.Y = Parse_Atoi(std::string_view(e.Value).substr(spans[4].Start, spans[4].End - spans[4].Start));

			for (std::size_t si = 5u; si < spans.size() && t.Steps.size() < static_cast<std::size_t>(MAX_TUBE_STEPS); ++si) {
				int const d = Parse_Atoi(std::string_view(e.Value).substr(spans[si].Start, spans[si].End - spans[si].Start));
				if (d == -1) break;
				t.Steps.push_back(d);
			}

			if (Tube_Fits_Dims(t, w, h)) {
				tubes.push_back(std::move(t));
			} else {
				diag.OutsideTubes.push_back(std::move(t));
			}
		}
	}

	MapSize = map_size;
	LocalSize = local_size;
	HasLocalSize = has_local;
	TheaterName = std::move(theater);
	HasTheater = has_theater;
	NewIniFormat = new_ini_fmt;
	GridExtent = extent;
	Cells = std::move(cells);
	TubeList = std::move(tubes);
	ReadDiag = std::move(diag);
	Capture_Baseline(has_iso5, has_ov, has_ovd, has_tubes);
	return true;
}


// =============================================================================
// Land: Write
// =============================================================================

WriteReport Land::Write(MapText::Document & doc, WriteOptions const & opts) const
{
	WriteReport rep;
	if (!Size_Fits(MapSize.Width, MapSize.Height)) return rep;

	int const w = MapSize.Width;
	int const h = MapSize.Height;

	// [Map] keys: only write keys that changed or are missing in doc.
	bool const write_size = opts.ForceHeader || !Loaded.Valid || Loaded.Size != MapSize || !doc.Get("Map", "Size").has_value();
	bool const write_local = opts.ForceHeader || !Loaded.Valid
		|| (HasLocalSize && (!Loaded.HasLocalSize || Loaded.LocalSize != LocalSize || !doc.Get("Map", "LocalSize").has_value()));
	bool const write_theater = opts.ForceHeader || !Loaded.Valid
		|| (HasTheater && (!Loaded.HasTheater || Loaded.Theater != TheaterName || !doc.Get("Map", "Theater").has_value()));

	if (write_size) {
		doc.Set("Map", "Size", Format_Rect(MapSize));
		rep.HeaderWritten = true;
	}
	if (write_local) {
		doc.Set("Map", "LocalSize", Format_Rect(LocalSize));
		rep.HeaderWritten = true;
	}
	if (write_theater) {
		doc.Set("Map", "Theater", TheaterName);
		rep.HeaderWritten = true;
	}

	bool const doc_has_iso = doc.Has("IsoMapPack5") && !doc.Entries("IsoMapPack5").empty();
	bool const doc_has_ov = doc.Has("OverlayPack") && !doc.Entries("OverlayPack").empty();
	bool const doc_has_ovd = doc.Has("OverlayDataPack") && !doc.Entries("OverlayDataPack").empty();
	bool const doc_has_tubes = doc.Has("Tubes") && !doc.Entries("Tubes").empty();

	bool const iso_changed = opts.ForceIso || !Loaded.Valid || Loaded.Size != MapSize
		|| Loaded.Iso != Hash_Iso() || !doc_has_iso;

	Digest const cur_ov = Hash_Overlay();
	bool const ov_changed = opts.ForceOverlay || !Loaded.Valid || Loaded.Size != MapSize
		|| Loaded.Overlay != cur_ov || (Loaded.HadOverlay && !doc_has_ov);

	Digest const cur_ovd = Hash_Overlay_Data();
	bool const ovd_changed = opts.ForceOverlayData || !Loaded.Valid || Loaded.Size != MapSize
		|| Loaded.OverlayData != cur_ovd || (Loaded.HadOverlayData && !doc_has_ovd);

	Digest const cur_tubes = Hash_Tubes();
	bool const tubes_changed = opts.ForceTubes || !Loaded.Valid || Loaded.Tubes != cur_tubes
		|| (!TubeList.empty() && !doc_has_tubes);

	std::vector<SectionReplacement> splices;

	if (iso_changed) {
		std::vector<std::uint8_t> plain;
		plain.reserve(static_cast<std::size_t>(Cell_Count()) * ISO_RECORD_SIZE + 4u);
		for (int y = 1; y < GridExtent; ++y) {
			std::size_t const row = static_cast<std::size_t>(y) * static_cast<std::size_t>(GridExtent);
			for (int x = 1; x < GridExtent; ++x) {
				if (!In_Map(w, h, x, y)) continue;
				Cell const & c = Cells[row + static_cast<std::size_t>(x)];
				if (!c.Present && c.Tile == TILE_NONE && c.SubTile == 0 && c.Height == 0 && c.Ice == 0) continue;
				Append_I16(plain, static_cast<std::int16_t>(x));
				Append_I16(plain, static_cast<std::int16_t>(y));
				Append_I32(plain, c.Tile);
				plain.push_back(c.SubTile);
				plain.push_back(static_cast<std::uint8_t>(c.Height));
				plain.push_back(c.Ice);
			}
		}
		// CELL_NONE terminator (0,0) required by MapClass::Read_Binary_5 (map.cpp:2596-2622).
		Append_I16(plain, 0);
		Append_I16(plain, 0);

		std::vector<std::uint8_t> const packed = LZO_Encode_Stream(plain);
		splices.push_back(SectionReplacement{"IsoMapPack5", false, Encode_UUBlock(packed)});
		for (char const * legacy : LEGACY_ISO_SECTIONS) {
			if (doc.Has(legacy)) splices.push_back(SectionReplacement{legacy, true, {}});
		}
		rep.IsoWritten = true;
	}

	int const side = Overlay_File_Side(w, h);
	std::size_t const side_cells = static_cast<std::size_t>(side) * static_cast<std::size_t>(side);

	if (ov_changed) {
		int max_ov = -1;
		bool any_ov = false;
		for (int y = 1; y < GridExtent; ++y) {
			std::size_t const row = static_cast<std::size_t>(y) * static_cast<std::size_t>(GridExtent);
			for (int x = 1; x < GridExtent; ++x) {
				if (!In_Map(w, h, x, y)) continue;
				int const ov = Cells[row + static_cast<std::size_t>(x)].Overlay;
				if (ov >= 0) {
					any_ov = true;
					if (ov > max_ov) max_ov = ov;
				}
			}
		}

		if (any_ov || Loaded.HadOverlay || opts.ForceOverlay || doc_has_ov) {
			int const write_fmt = (NewIniFormat >= 5 || max_ov > OVERLAY_MAX_LEGACY) ? 5 : 4;
			bool const extended = (write_fmt >= 5);
			std::vector<std::uint8_t> plain(side_cells * (extended ? 2u : 1u), 0xFFu);

			for (int y = 1; y < GridExtent; ++y) {
				std::size_t const row = static_cast<std::size_t>(y) * static_cast<std::size_t>(GridExtent);
				std::size_t const srow = static_cast<std::size_t>(y) * static_cast<std::size_t>(side);
				for (int x = 1; x < GridExtent; ++x) {
					if (!In_Map(w, h, x, y)) continue;
					int const ov = Cells[row + static_cast<std::size_t>(x)].Overlay;
					std::size_t const idx = srow + static_cast<std::size_t>(x);
					if (extended) {
						std::uint16_t const word = (ov < 0 || ov > OVERLAY_MAX_EXTENDED) ? 0xFFFFu : static_cast<std::uint16_t>(ov);
						plain[idx * 2u] = static_cast<std::uint8_t>(word & 0xFFu);
						plain[idx * 2u + 1u] = static_cast<std::uint8_t>((word >> 8) & 0xFFu);
					} else {
						plain[idx] = (ov < 0 || ov > OVERLAY_MAX_LEGACY) ? 0xFFu : static_cast<std::uint8_t>(ov);
					}
				}
			}

			if (extended && NewIniFormat < 5) {
				doc.Set("Basic", "NewINIFormat", "5");
			}
			std::vector<std::uint8_t> const packed = LCW_Encode_Stream(plain);
			splices.push_back(SectionReplacement{"OverlayPack", false, Encode_UUBlock(packed)});
			rep.OverlayWritten = true;
		}
	}

	if (ovd_changed) {
		bool any_ovd = false;
		for (int y = 1; y < GridExtent && !any_ovd; ++y) {
			std::size_t const row = static_cast<std::size_t>(y) * static_cast<std::size_t>(GridExtent);
			for (int x = 1; x < GridExtent; ++x) {
				if (In_Map(w, h, x, y) && Cells[row + static_cast<std::size_t>(x)].OverlayData != 0u) {
					any_ovd = true;
					break;
				}
			}
		}

		if (any_ovd || Loaded.HadOverlayData || opts.ForceOverlayData || doc_has_ovd) {
			std::vector<std::uint8_t> plain(side_cells, 0u);
			for (int y = 1; y < GridExtent; ++y) {
				std::size_t const row = static_cast<std::size_t>(y) * static_cast<std::size_t>(GridExtent);
				std::size_t const srow = static_cast<std::size_t>(y) * static_cast<std::size_t>(side);
				for (int x = 1; x < GridExtent; ++x) {
					if (!In_Map(w, h, x, y)) continue;
					plain[srow + static_cast<std::size_t>(x)] = Cells[row + static_cast<std::size_t>(x)].OverlayData;
				}
			}
			std::vector<std::uint8_t> const packed = LCW_Encode_Stream(plain);
			splices.push_back(SectionReplacement{"OverlayDataPack", false, Encode_UUBlock(packed)});
			rep.OverlayDataWritten = true;
		}
	}

	if (tubes_changed) {
		if (TubeList.empty()) {
			if (doc.Has("Tubes")) {
				splices.push_back(SectionReplacement{"Tubes", true, {}});
				rep.TubesWritten = true;
			}
		} else {
			std::vector<std::pair<std::string, std::string>> entries;
			entries.reserve(TubeList.size());
			for (std::size_t i = 0; i < TubeList.size(); ++i) {
				entries.emplace_back(std::to_string(i), Format_Tube(TubeList[i]));
			}
			splices.push_back(SectionReplacement{"Tubes", false, std::move(entries)});
			rep.TubesWritten = true;
		}
	}

	Splice_Sections(doc, splices);
	return rep;
}


// =============================================================================
// Land: cell access, Change apply/diff, Region copy/paste
// =============================================================================

Cell const * Land::Get(int x, int y) const noexcept
{
	if (!In_Bounds(x, y)) return nullptr;
	return &Cells[static_cast<std::size_t>(y) * static_cast<std::size_t>(GridExtent) + static_cast<std::size_t>(x)];
}


Cell * Land::Get(int x, int y) noexcept
{
	if (!In_Bounds(x, y)) return nullptr;
	return &Cells[static_cast<std::size_t>(y) * static_cast<std::size_t>(GridExtent) + static_cast<std::size_t>(x)];
}


bool Land::Set(int x, int y, Cell const & value, Change * out_change)
{
	Cell * slot = Get(x, y);
	if (slot == nullptr) return false;
	if (*slot == value) return true;
	if (out_change != nullptr) {
		out_change->Edits.push_back(CellEdit{x, y, *slot, value});
	}
	*slot = value;
	return true;
}


bool Land::Tube_Fits(Tube const & tube) const noexcept
{
	return Tube_Fits_Dims(tube, MapSize.Width, MapSize.Height);
}


bool Land::Apply(Change const & change)
{
	for (CellEdit const & e : change.Edits) {
		if (!In_Bounds(e.X, e.Y)) return false;
	}
	for (CellEdit const & e : change.Edits) {
		Cells[static_cast<std::size_t>(e.Y) * static_cast<std::size_t>(GridExtent) + static_cast<std::size_t>(e.X)] = e.After;
	}
	return true;
}


Change Land::Diff(Land const & before, Land const & after)
{
	Change out;
	if (before.MapSize != after.MapSize || before.GridExtent != after.GridExtent) return out;
	int const w = before.MapSize.Width;
	int const h = before.MapSize.Height;
	int const ext = before.GridExtent;
	for (int y = 1; y < ext; ++y) {
		std::size_t const row = static_cast<std::size_t>(y) * static_cast<std::size_t>(ext);
		for (int x = 1; x < ext; ++x) {
			if (!In_Map(w, h, x, y)) continue;
			Cell const & a = before.Cells[row + static_cast<std::size_t>(x)];
			Cell const & b = after.Cells[row + static_cast<std::size_t>(x)];
			if (a != b) out.Edits.push_back(CellEdit{x, y, a, b});
		}
	}
	return out;
}


Region Land::Copy_Region(Place anchor, std::vector<Place> const & cells) const
{
	Region out;
	out.Cells.reserve(cells.size());
	std::unordered_set<std::uint64_t> seen;
	seen.reserve(cells.size() * 2);

	for (Place const & p : cells) {
		Cell const * c = Get(p.X, p.Y);
		if (c == nullptr) continue;
		std::uint64_t const k = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(p.Y)) << 32)
			| static_cast<std::uint32_t>(p.X);
		if (!seen.insert(k).second) continue;
		out.Cells.push_back(RegionCell{p.X - anchor.X, p.Y - anchor.Y, *c});
	}
	return out;
}


Region Land::Copy_Rect(int min_x, int min_y, int max_x, int max_y, Place anchor) const
{
	Region out;
	if (min_x > max_x || min_y > max_y) return out;
	int const x0 = std::max(min_x, 1);
	int const y0 = std::max(min_y, 1);
	int const x1 = std::min(max_x, GridExtent - 1);
	int const y1 = std::min(max_y, GridExtent - 1);
	for (int y = y0; y <= y1; ++y) {
		for (int x = x0; x <= x1; ++x) {
			if (Cell const * c = Get(x, y)) {
				out.Cells.push_back(RegionCell{x - anchor.X, y - anchor.Y, *c});
			}
		}
	}
	return out;
}


PasteReport Land::Paste_Region(Region const & region, Place anchor, int height_offset, PasteOptions const & opts)
{
	PasteReport rep;
	int const lo_h = std::max(opts.MinHeight, -128);
	int const hi_h = std::min(opts.MaxHeight, 127);

	std::unordered_map<std::uint64_t, std::size_t> edit_pos;
	edit_pos.reserve(region.Cells.size() * 2);
	rep.Applied.Edits.reserve(region.Cells.size());

	for (RegionCell const & rc : region.Cells) {
		int const tx = anchor.X + rc.DX;
		int const ty = anchor.Y + rc.DY;
		Cell * dst = Get(tx, ty);
		if (dst == nullptr) {
			++rep.Cut;
			rep.CutCells.push_back(Place{tx, ty});
			continue;
		}

		Cell next = *dst;
		next.Tile = rc.Value.Tile;
		next.SubTile = rc.Value.SubTile;
		next.Present = rc.Value.Present;
		int const raw_h = static_cast<int>(rc.Value.Height) + height_offset;
		int const clamped_h = std::clamp(raw_h, lo_h, hi_h);
		if (clamped_h != raw_h) ++rep.HeightClamped;
		next.Height = static_cast<std::int8_t>(clamped_h);

		if (opts.IncludeIce) next.Ice = rc.Value.Ice;
		if (opts.IncludeOverlay) {
			next.Overlay = rc.Value.Overlay;
			next.OverlayData = rc.Value.OverlayData;
		}

		if (next != *dst) {
			std::uint64_t const key = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(ty)) << 32)
				| static_cast<std::uint32_t>(tx);
			auto it = edit_pos.find(key);
			if (it == edit_pos.end()) {
				edit_pos.emplace(key, rep.Applied.Edits.size());
				rep.Applied.Edits.push_back(CellEdit{tx, ty, *dst, next});
			} else {
				rep.Applied.Edits[it->second].After = next;
			}
			*dst = next;
		}
		++rep.Placed;
	}

	rep.Applied.Edits.erase(std::remove_if(rep.Applied.Edits.begin(), rep.Applied.Edits.end(), [](CellEdit const & e) {
		return e.Before == e.After;
	}), rep.Applied.Edits.end());
	return rep;
}


std::vector<Place> Land::Missing_Cells() const
{
	std::vector<Place> out;
	int const w = MapSize.Width;
	int const h = MapSize.Height;
	for (int y = 1; y < GridExtent; ++y) {
		std::size_t const row = static_cast<std::size_t>(y) * static_cast<std::size_t>(GridExtent);
		for (int x = 1; x < GridExtent; ++x) {
			if (In_Map(w, h, x, y) && !Cells[row + static_cast<std::size_t>(x)].Present) {
				out.push_back(Place{x, y});
			}
		}
	}
	return out;
}


int Land::Cell_Count() const noexcept
{
	if (MapSize.Width < 1 || MapSize.Height < 1) return 0;
	return MapSize.Height * (2 * MapSize.Width - 1);
}


bool Land::Same_Ground(Land const & other) const noexcept
{
	if (MapSize != other.MapSize || LocalSize != other.LocalSize
		|| TheaterName != other.TheaterName || GridExtent != other.GridExtent
		|| TubeList != other.TubeList) {
		return false;
	}
	int const w = MapSize.Width;
	int const h = MapSize.Height;
	for (int y = 1; y < GridExtent; ++y) {
		std::size_t const row = static_cast<std::size_t>(y) * static_cast<std::size_t>(GridExtent);
		for (int x = 1; x < GridExtent; ++x) {
			if (!In_Map(w, h, x, y)) continue;
			if (Cells[row + static_cast<std::size_t>(x)] != other.Cells[row + static_cast<std::size_t>(x)]) {
				return false;
			}
		}
	}
	return true;
}


// =============================================================================
// Land: Resize (shifts ground + every coordinate-bearing section in doc)
// =============================================================================

namespace {

bool Shift_Cell_Fits(int new_w, int new_h, int nx, int ny, int stride) noexcept
{
	if (!In_Map(new_w, new_h, nx, ny)) return false;
	if (stride == 128 && (nx < 0 || ny < 0 || nx >= 128 || ny >= 128)) return false;
	return true;
}


// Shifts object sections [Units], [Infantry], [Aircraft], [Structures].
// For [Units], also remaps positional Follows indices (unit.cpp:10248-10264).
void Shift_Object_Section(
	MapText::Document const & doc,
	char const * section,
	int new_w,
	int new_h,
	int dx,
	int dy,
	bool two_field_cell,
	bool remap_follows,
	std::vector<SectionReplacement> & splices,
	std::vector<DroppedItem> & dropped)
{
	if (!doc.Has(section)) return;
	std::vector<MapText::Entry> const entries = doc.Entries(section);
	if (entries.empty()) return;

	int const stride = two_field_cell ? 1000 : 128;
	std::size_t const min_slots = two_field_cell ? 5u : 4u;
	std::size_t const follows_slot = two_field_cell ? 11u : 10u;

	struct Row {
		std::string Key;
		std::string Value;
		bool Kept = true;
		int OldIndex = 0;
	};
	std::vector<Row> rows;
	rows.reserve(entries.size());
	std::vector<int> old_to_new(entries.size(), -1);

	bool changed = false;
	int kept_count = 0;

	for (std::size_t i = 0; i < entries.size(); ++i) {
		MapText::Entry const & e = entries[i];
		std::vector<Span> const spans = Split_Comma_Spans(e.Value);
		if (spans.size() < min_slots) {
			old_to_new[i] = kept_count++;
			rows.push_back(Row{e.Key, e.Value, true, static_cast<int>(i)});
			continue;
		}

		int x = 0, y = 0;
		if (two_field_cell) {
			x = Parse_Atoi(std::string_view(e.Value).substr(spans[3].Start, spans[3].End - spans[3].Start));
			y = Parse_Atoi(std::string_view(e.Value).substr(spans[4].Start, spans[4].End - spans[4].Start));
		} else {
			int const c = Parse_Atoi(std::string_view(e.Value).substr(spans[3].Start, spans[3].End - spans[3].Start));
			x = c % 128;
			y = c / 128;
		}

		int const nx = x + dx;
		int const ny = y + dy;
		if (!Shift_Cell_Fits(new_w, new_h, nx, ny, stride)) {
			dropped.push_back(DroppedItem{section, e.Key, Place{x, y}, Place{nx, ny}});
			changed = true;
			continue;
		}

		std::string patched = e.Value;
		if (dx != 0 || dy != 0) {
			std::vector<SpanPatch> patches;
			if (two_field_cell) {
				patches.push_back(SpanPatch{spans[3].Start, spans[3].End, std::to_string(nx)});
				patches.push_back(SpanPatch{spans[4].Start, spans[4].End, std::to_string(ny)});
			} else {
				patches.push_back(SpanPatch{spans[3].Start, spans[3].End, std::to_string(ny * 128 + nx)});
			}
			patched = Apply_Span_Patches(e.Value, patches);
			changed = true;
		}

		old_to_new[i] = kept_count++;
		rows.push_back(Row{e.Key, std::move(patched), true, static_cast<int>(i)});
	}

	// Remap [Units] positional Follows field when any unit was dropped.
	if (remap_follows && static_cast<std::size_t>(kept_count) < entries.size()) {
		for (Row & r : rows) {
			std::vector<Span> const spans = Split_Comma_Spans(r.Value);
			if (spans.size() <= follows_slot) continue;
			int const f = Parse_Atoi(std::string_view(r.Value).substr(spans[follows_slot].Start, spans[follows_slot].End - spans[follows_slot].Start));
			if (f < 0) continue;
			int const mapped = (static_cast<std::size_t>(f) < old_to_new.size()) ? old_to_new[static_cast<std::size_t>(f)] : -1;
			if (mapped != f) {
				std::vector<SpanPatch> patches;
				patches.push_back(SpanPatch{spans[follows_slot].Start, spans[follows_slot].End, std::to_string(mapped)});
				r.Value = Apply_Span_Patches(r.Value, patches);
				changed = true;
			}
		}
	}

	if (!changed) return;

	if (rows.empty()) {
		splices.push_back(SectionReplacement{section, true, {}});
	} else {
		std::vector<std::pair<std::string, std::string>> out;
		out.reserve(rows.size());
		for (Row & r : rows) out.emplace_back(std::move(r.Key), std::move(r.Value));
		splices.push_back(SectionReplacement{section, false, std::move(out)});
	}
}


// Shifts cell-keyed sections [CellTags] and [Terrain].
void Shift_Cell_Keyed_Section(
	MapText::Document const & doc,
	char const * section,
	int new_w,
	int new_h,
	int dx,
	int dy,
	int stride,
	std::vector<SectionReplacement> & splices,
	std::vector<DroppedItem> & dropped)
{
	if (!doc.Has(section)) return;
	std::vector<MapText::Entry> const entries = doc.Entries(section);
	if (entries.empty()) return;

	std::vector<std::pair<std::string, std::string>> out;
	out.reserve(entries.size());
	bool changed = false;

	for (MapText::Entry const & e : entries) {
		int const val = Parse_Atoi(e.Key);
		int const x = val % stride;
		int const y = val / stride;
		int const nx = x + dx;
		int const ny = y + dy;
		if (!Shift_Cell_Fits(new_w, new_h, nx, ny, stride)) {
			dropped.push_back(DroppedItem{section, e.Key, Place{x, y}, Place{nx, ny}});
			changed = true;
			continue;
		}
		if (dx != 0 || dy != 0) {
			out.emplace_back(std::to_string(ny * stride + nx), e.Value);
			changed = true;
		} else {
			out.emplace_back(e.Key, e.Value);
		}
	}

	if (!changed) return;
	if (out.empty()) splices.push_back(SectionReplacement{section, true, {}});
	else splices.push_back(SectionReplacement{section, false, std::move(out)});
}


// Shifts [Waypoints] (always Y*1000+X regardless of NewINIFormat, scenario.cpp:6390-6406).
void Shift_Waypoints_Section(
	MapText::Document const & doc,
	int new_w,
	int new_h,
	int dx,
	int dy,
	std::vector<SectionReplacement> & splices,
	std::vector<DroppedItem> & dropped)
{
	if (!doc.Has("Waypoints")) return;
	std::vector<MapText::Entry> const entries = doc.Entries("Waypoints");
	if (entries.empty()) return;

	std::vector<std::pair<std::string, std::string>> out;
	out.reserve(entries.size());
	bool changed = false;

	for (MapText::Entry const & e : entries) {
		int num = -1;
		if (!Valid_Waypoint_Key(e.Key, num)) {
			out.emplace_back(e.Key, e.Value);
			continue;
		}
		int const val = Parse_Atoi(e.Value);
		if (val == 0) {
			out.emplace_back(e.Key, e.Value);
			continue;
		}
		int const x = val % 1000;
		int const y = val / 1000;
		int const nx = x + dx;
		int const ny = y + dy;
		if (!In_Map(new_w, new_h, nx, ny)) {
			dropped.push_back(DroppedItem{"Waypoints", e.Key, Place{x, y}, Place{nx, ny}});
			changed = true;
			continue;
		}
		if (dx != 0 || dy != 0) {
			out.emplace_back(e.Key, std::to_string(ny * 1000 + nx));
			changed = true;
		} else {
			out.emplace_back(e.Key, e.Value);
		}
	}

	if (!changed) return;
	if (out.empty()) splices.push_back(SectionReplacement{"Waypoints", true, {}});
	else splices.push_back(SectionReplacement{"Waypoints", false, std::move(out)});
}


// Shifts [Smudge] (always <Type>,<X>,<Y>[,<Data>], smudge.cpp:211-225).
void Shift_Smudge_Section(
	MapText::Document const & doc,
	int new_w,
	int new_h,
	int dx,
	int dy,
	std::vector<SectionReplacement> & splices,
	std::vector<DroppedItem> & dropped)
{
	if (!doc.Has("Smudge")) return;
	std::vector<MapText::Entry> const entries = doc.Entries("Smudge");
	if (entries.empty()) return;

	std::vector<std::pair<std::string, std::string>> out;
	out.reserve(entries.size());
	bool changed = false;

	for (MapText::Entry const & e : entries) {
		std::vector<Span> const spans = Split_Comma_Spans(e.Value);
		if (spans.size() < 3u) {
			out.emplace_back(e.Key, e.Value);
			continue;
		}
		int const x = Parse_Atoi(std::string_view(e.Value).substr(spans[1].Start, spans[1].End - spans[1].Start));
		int const y = Parse_Atoi(std::string_view(e.Value).substr(spans[2].Start, spans[2].End - spans[2].Start));
		int const nx = x + dx;
		int const ny = y + dy;
		if (!In_Map(new_w, new_h, nx, ny)) {
			dropped.push_back(DroppedItem{"Smudge", e.Key, Place{x, y}, Place{nx, ny}});
			changed = true;
			continue;
		}
		if (dx != 0 || dy != 0) {
			std::vector<SpanPatch> patches;
			patches.push_back(SpanPatch{spans[1].Start, spans[1].End, std::to_string(nx)});
			patches.push_back(SpanPatch{spans[2].Start, spans[2].End, std::to_string(ny)});
			out.emplace_back(e.Key, Apply_Span_Patches(e.Value, patches));
			changed = true;
		} else {
			out.emplace_back(e.Key, e.Value);
		}
	}

	if (!changed) return;
	if (out.empty()) splices.push_back(SectionReplacement{"Smudge", true, {}});
	else splices.push_back(SectionReplacement{"Smudge", false, std::move(out)});
}


// Shifts house and spawn-house base nodes (base.cpp:448-496), compacting indices so BaseClass::Read_INI does not stop early.
void Shift_Base_Nodes(
	MapText::Document & doc,
	int new_w,
	int new_h,
	int dx,
	int dy,
	std::vector<DroppedItem> & dropped)
{
	std::unordered_set<std::string> seen;
	std::vector<std::string> houses;

	auto add_house = [&](std::string const & name) {
		if (!name.empty() && doc.Has(name) && seen.insert(name).second) houses.push_back(name);
	};

	for (MapText::Entry const & e : doc.Entries("Houses")) add_house(e.Value);
	for (char const * sp : SPAWN_SECTIONS) add_house(sp);
	for (std::string const & sec : doc.Sections()) {
		if (doc.Get(sec, "NodeCount").has_value()) add_house(sec);
	}

	for (std::string const & house : houses) {
		auto const nc_raw = doc.Get(house, "NodeCount");
		if (!nc_raw) continue;
		int const count = Parse_Atoi(*nc_raw);
		if (count <= 0) continue;

		std::vector<std::string> kept;
		kept.reserve(static_cast<std::size_t>(count));
		int read_limit = 0;
		bool changed = false;

		for (int i = 0; i < count; ++i) {
			char key[16];
			std::snprintf(key, sizeof(key), "%03d", i);
			auto const nv = doc.Get(house, key);
			if (!nv) break;		// Matches base.cpp:473.
			read_limit = i + 1;

			std::vector<Span> const spans = Split_Comma_Spans(*nv);
			if (spans.size() < 3u) {
				kept.push_back(*nv);
				continue;
			}
			int const x = Parse_Atoi(std::string_view(*nv).substr(spans[1].Start, spans[1].End - spans[1].Start));
			int const y = Parse_Atoi(std::string_view(*nv).substr(spans[2].Start, spans[2].End - spans[2].Start));
			int const nx = x + dx;
			int const ny = y + dy;
			if (!In_Map(new_w, new_h, nx, ny)) {
				dropped.push_back(DroppedItem{house, key, Place{x, y}, Place{nx, ny}});
				changed = true;
				continue;
			}
			if (dx != 0 || dy != 0) {
				std::vector<SpanPatch> patches;
				patches.push_back(SpanPatch{spans[1].Start, spans[1].End, std::to_string(nx)});
				patches.push_back(SpanPatch{spans[2].Start, spans[2].End, std::to_string(ny)});
				kept.push_back(Apply_Span_Patches(*nv, patches));
				changed = true;
			} else {
				kept.push_back(*nv);
			}
		}

		if (!changed) continue;

		for (std::size_t i = 0; i < kept.size(); ++i) {
			char key[16];
			std::snprintf(key, sizeof(key), "%03d", static_cast<int>(i));
			doc.Set(house, key, kept[i]);
		}
		for (int i = static_cast<int>(kept.size()); i < read_limit; ++i) {
			char key[16];
			std::snprintf(key, sizeof(key), "%03d", i);
			doc.Remove(house, key);
		}
		if (static_cast<int>(kept.size()) != count) {
			doc.Set(house, "NodeCount", std::to_string(kept.size()));
		}
	}
}


// Shifts [Actions] action 40 (TACTION_RESIZE_PLAYER_VIEW, taction.cpp:601-604, 2075) TriggerRect in LocalSize space.
void Shift_Resize_View_Actions(
	MapText::Document & doc,
	int new_w,
	int new_h,
	int d_left,
	int d_top,
	std::vector<DroppedItem> & dropped)
{
	if (!doc.Has("Actions")) return;
	for (MapText::Entry const & e : doc.Entries("Actions")) {
		std::vector<Span> const spans = Split_Comma_Spans(e.Value);
		if (spans.size() < 8u) continue;
		int const wanted = Parse_Atoi(std::string_view(e.Value).substr(spans[0].Start, spans[0].End - spans[0].Start));
		int const avail = static_cast<int>((spans.size() - 1u + 7u) / 8u);
		int const count = std::clamp(wanted, 0, avail);

		std::vector<SpanPatch> patches;
		for (int i = 0; i < count; ++i) {
			std::size_t const b = 1u + static_cast<std::size_t>(i) * 8u;
			if (b + 6u >= spans.size()) break;
			int const aid = Parse_Atoi(std::string_view(e.Value).substr(spans[b].Start, spans[b].End - spans[b].Start));
			if (aid != 40) continue;

			int const rx = Parse_Atoi(std::string_view(e.Value).substr(spans[b + 3].Start, spans[b + 3].End - spans[b + 3].Start));
			int const ry = Parse_Atoi(std::string_view(e.Value).substr(spans[b + 4].Start, spans[b + 4].End - spans[b + 4].Start));
			int const rw = Parse_Atoi(std::string_view(e.Value).substr(spans[b + 5].Start, spans[b + 5].End - spans[b + 5].Start));
			int const rh = Parse_Atoi(std::string_view(e.Value).substr(spans[b + 6].Start, spans[b + 6].End - spans[b + 6].Start));

			int const nx0 = rx + d_left;
			int const ny0 = ry + d_top;
			int const cx0 = std::clamp(nx0, 0, new_w);
			int const cy0 = std::clamp(ny0, 0, new_h);
			int const cx1 = std::clamp(nx0 + rw, 0, new_w);
			int const cy1 = std::clamp(ny0 + rh, 0, new_h);
			int cw = cx1 - cx0;
			int ch = cy1 - cy0;
			int fx = cx0;
			int fy = cy0;
			if (cw <= 0 || ch <= 0) {
				dropped.push_back(DroppedItem{"Actions", e.Key, Place{rx, ry}, Place{nx0, ny0}});
				fx = fy = cw = ch = 0;
			}
			if (fx != rx || fy != ry || cw != rw || ch != rh) {
				patches.push_back(SpanPatch{spans[b + 3].Start, spans[b + 3].End, std::to_string(fx)});
				patches.push_back(SpanPatch{spans[b + 4].Start, spans[b + 4].End, std::to_string(fy)});
				patches.push_back(SpanPatch{spans[b + 5].Start, spans[b + 5].End, std::to_string(cw)});
				patches.push_back(SpanPatch{spans[b + 6].Start, spans[b + 6].End, std::to_string(ch)});
			}
		}

		if (!patches.empty()) {
			doc.Set("Actions", e.Key, Apply_Span_Patches(e.Value, patches));
		}
	}
}


// Shifts script step 4 (TMISSION_MOVECELL, tmission.cpp:180-181, team.cpp:2678-2685).
void Shift_Script_Move_Cells(
	MapText::Document & doc,
	int new_w,
	int new_h,
	int dx,
	int dy,
	int stride,
	std::vector<DroppedItem> & dropped)
{
	std::unordered_set<std::string> seen;
	std::vector<std::string> scripts;
	auto add_script = [&](std::string const & id) {
		if (!id.empty() && doc.Has(id) && seen.insert(id).second) scripts.push_back(id);
	};

	for (MapText::Entry const & e : doc.Entries("ScriptTypes")) add_script(e.Value);
	for (MapText::Entry const & e : doc.Entries("TeamTypes")) {
		if (auto const sc = doc.Get(e.Value, "Script")) add_script(*sc);
	}

	for (std::string const & sid : scripts) {
		for (int step = 0; step < 50; ++step) {
			std::string const key = std::to_string(step);
			auto const line = doc.Get(sid, key);
			if (!line) continue;
			std::vector<Span> const spans = Split_Comma_Spans(*line);
			if (spans.size() < 2u) continue;
			int const action = Parse_Atoi(std::string_view(*line).substr(spans[0].Start, spans[0].End - spans[0].Start));
			if (action != 4) continue;

			int const val = Parse_Atoi(std::string_view(*line).substr(spans[1].Start, spans[1].End - spans[1].Start));
			int const x = val % stride;
			int const y = val / stride;
			int const nx = x + dx;
			int const ny = y + dy;
			int new_val = 0;
			if (Shift_Cell_Fits(new_w, new_h, nx, ny, stride)) {
				new_val = ny * stride + nx;
			} else {
				dropped.push_back(DroppedItem{sid, key, Place{x, y}, Place{nx, ny}});
				new_val = 0;	// TMission_MOVECELL ignores cells outside In_Radar (team.cpp:2684).
			}
			if (new_val != val) {
				std::vector<SpanPatch> patches;
				patches.push_back(SpanPatch{spans[1].Start, spans[1].End, std::to_string(new_val)});
				doc.Set(sid, key, Apply_Span_Patches(*line, patches));
			}
		}
	}
}

}


ResizeReport Land::Resize(MapText::Document & doc, ResizeSpec const & spec)
{
	ResizeReport rep;
	rep.OldWidth = MapSize.Width;
	rep.OldHeight = MapSize.Height;

	if (!Size_Fits(MapSize.Width, MapSize.Height)) {
		rep.Error = "No valid map is loaded.";
		return rep;
	}

	int const new_w = MapSize.Width + spec.Left + spec.Right;
	int const new_h = MapSize.Height + spec.Top + spec.Bottom;
	if (!Size_Fits(new_w, new_h)) {
		rep.Error = "Resized map dimensions are outside the engine limit (width >= 1, height >= 1, width + height <= 999).";
		return rep;
	}

	rep.NewWidth = new_w;
	rep.NewHeight = new_h;
	rep.ShiftX = spec.Left + spec.Top;
	rep.ShiftY = spec.Right + spec.Top;

	if (spec.Left == 0 && spec.Right == 0 && spec.Top == 0 && spec.Bottom == 0) {
		rep.Ok = true;
		return rep;
	}

	int const old_w = MapSize.Width;
	int const old_h = MapSize.Height;
	int const old_ext = GridExtent;
	int const new_ext = new_w + new_h;
	int const dx = rep.ShiftX;
	int const dy = rep.ShiftY;

	// 1. Move ground cells, overlays and overlay data.
	std::vector<Cell> new_cells(static_cast<std::size_t>(new_ext) * static_cast<std::size_t>(new_ext));
	for (int y = 1; y < new_ext; ++y) {
		std::size_t const row = static_cast<std::size_t>(y) * static_cast<std::size_t>(new_ext);
		for (int x = 1; x < new_ext; ++x) {
			if (!In_Map(new_w, new_h, x, y)) continue;
			Cell & c = new_cells[row + static_cast<std::size_t>(x)];
			c.Tile = spec.FillTile;
			c.Height = spec.FillHeight;
			c.Present = true;
		}
	}

	for (int y = 1; y < old_ext; ++y) {
		std::size_t const row = static_cast<std::size_t>(y) * static_cast<std::size_t>(old_ext);
		for (int x = 1; x < old_ext; ++x) {
			if (!In_Map(old_w, old_h, x, y)) continue;
			Cell const & old_c = Cells[row + static_cast<std::size_t>(x)];
			int const nx = x + dx;
			int const ny = y + dy;
			if (In_Map(new_w, new_h, nx, ny)) {
				new_cells[static_cast<std::size_t>(ny) * static_cast<std::size_t>(new_ext) + static_cast<std::size_t>(nx)] = old_c;
			} else {
				if (old_c.Present) ++rep.CutCells;
				if (old_c.Overlay != OVERLAY_NONE) ++rep.CutOverlays;
			}
		}
	}

	// 2. Shift tubes (drop any whose entrance, exit, or underground step leaves the new map).
	std::vector<Tube> new_tubes;
	new_tubes.reserve(TubeList.size());
	for (std::size_t i = 0; i < TubeList.size(); ++i) {
		Tube t = TubeList[i];
		Place const old_enter = t.Enter;
		t.Enter.X += dx;
		t.Enter.Y += dy;
		t.Exit.X += dx;
		t.Exit.Y += dy;
		if (Tube_Fits_Dims(t, new_w, new_h)) {
			new_tubes.push_back(std::move(t));
		} else {
			rep.Dropped.push_back(DroppedItem{"Tubes", std::to_string(i), old_enter, t.Enter});
		}
	}

	// 3. Shift LocalSize and clamp to the new map bounds.
	Rect new_local = LocalSize;
	{
		int const x0 = LocalSize.X + spec.Left;
		int const y0 = LocalSize.Y + spec.Top;
		int const x1 = x0 + LocalSize.Width;
		int const y1 = y0 + LocalSize.Height;
		int const cx0 = std::clamp(x0, 0, new_w);
		int const cy0 = std::clamp(y0, 0, new_h);
		int const cx1 = std::clamp(x1, 0, new_w);
		int const cy1 = std::clamp(y1, 0, new_h);
		if (cx0 != x0 || cy0 != y0 || cx1 != x1 || cy1 != y1) rep.LocalSizeClipped = true;
		new_local = Rect{cx0, cy0, cx1 - cx0, cy1 - cy0};
		if (!new_local.Valid()) {
			rep.LocalSizeClipped = true;
			new_local = Rect{0, 0, new_w, new_h};
		}
	}

	// 4. Commit resized state to *this.
	bool const had_ov = Loaded.HadOverlay || (doc.Has("OverlayPack") && !doc.Entries("OverlayPack").empty());
	bool const had_ovd = Loaded.HadOverlayData || (doc.Has("OverlayDataPack") && !doc.Entries("OverlayDataPack").empty());

	MapSize = Rect{0, 0, new_w, new_h};
	LocalSize = new_local;
	GridExtent = new_ext;
	Cells = std::move(new_cells);
	TubeList = std::move(new_tubes);
	ReadDiag = ReadInfo{};
	for (int y = 1; y < GridExtent; ++y) {
		std::size_t const row = static_cast<std::size_t>(y) * static_cast<std::size_t>(GridExtent);
		for (int x = 1; x < GridExtent; ++x) {
			if (In_Map(new_w, new_h, x, y) && !Cells[row + static_cast<std::size_t>(x)].Present) {
				++ReadDiag.MissingCells;
			}
		}
	}

	// 5. Shift every coordinate-bearing section in doc.
	bool const two_field = (NewIniFormat >= 4);
	int const stride = two_field ? 1000 : 128;

	std::vector<SectionReplacement> splices;
	Shift_Waypoints_Section(doc, new_w, new_h, dx, dy, splices, rep.Dropped);
	Shift_Cell_Keyed_Section(doc, "CellTags", new_w, new_h, dx, dy, stride, splices, rep.Dropped);
	Shift_Cell_Keyed_Section(doc, "Terrain", new_w, new_h, dx, dy, stride, splices, rep.Dropped);
	Shift_Smudge_Section(doc, new_w, new_h, dx, dy, splices, rep.Dropped);
	Shift_Object_Section(doc, "Units", new_w, new_h, dx, dy, two_field, true, splices, rep.Dropped);
	Shift_Object_Section(doc, "Infantry", new_w, new_h, dx, dy, two_field, false, splices, rep.Dropped);
	Shift_Object_Section(doc, "Aircraft", new_w, new_h, dx, dy, two_field, false, splices, rep.Dropped);
	Shift_Object_Section(doc, "Structures", new_w, new_h, dx, dy, two_field, false, splices, rep.Dropped);

	if (spec.ClearPreview && (doc.Has("Preview") || doc.Has("PreviewPack"))) {
		if (doc.Has("Preview")) splices.push_back(SectionReplacement{"Preview", true, {}});
		if (doc.Has("PreviewPack")) splices.push_back(SectionReplacement{"PreviewPack", true, {}});
		rep.PreviewCleared = true;
	}

	Splice_Sections(doc, splices);

	Shift_Base_Nodes(doc, new_w, new_h, dx, dy, rep.Dropped);
	Shift_Resize_View_Actions(doc, new_w, new_h, spec.Left, spec.Top, rep.Dropped);
	Shift_Script_Move_Cells(doc, new_w, new_h, dx, dy, stride, rep.Dropped);

	// 6. Rewrite resized ground packs and [Map] header.
	WriteOptions wopts;
	wopts.ForceIso = true;
	wopts.ForceOverlay = had_ov;
	wopts.ForceOverlayData = had_ovd;
	Write(doc, wopts);

	bool const now_ov = doc.Has("OverlayPack") && !doc.Entries("OverlayPack").empty();
	bool const now_ovd = doc.Has("OverlayDataPack") && !doc.Entries("OverlayDataPack").empty();
	bool const now_tubes = doc.Has("Tubes") && !doc.Entries("Tubes").empty();
	Capture_Baseline(true, now_ov, now_ovd, now_tubes);

	rep.Ok = true;
	return rep;
}

}
