#pragma once

#include <cstddef>
#include <cstdint>

namespace OverlayPack {

inline constexpr int FORMAT_LEGACY = 4;
inline constexpr int FORMAT_EXTENDED = 5;
inline constexpr uint8_t EMPTY_BYTE = 0xFFu;
inline constexpr uint16_t EMPTY_WORD = 0xFFFFu;
inline constexpr int MAX_LEGACY_INDEX = 254;
inline constexpr int MAX_EXTENDED_INDEX = 65534;

// A pack lists a square of cells, row by row. The side of that square belongs to the file and follows from the map's
// width plus height, whatever the width of the engine's cell array.
inline constexpr int FILE_SIDE_SMALL = 512;
inline constexpr int FILE_SIDE_LARGE = 1024;

inline constexpr int File_Side(int width, int height)
{
	return(width + height <= FILE_SIDE_SMALL ? FILE_SIDE_SMALL : FILE_SIDE_LARGE);
}

inline constexpr bool Is_Extended_Format(int new_ini_format)
{
	return(new_ini_format >= FORMAT_EXTENDED);
}

inline constexpr int Bytes_Per_Cell(int new_ini_format)
{
	return(Is_Extended_Format(new_ini_format) ? 2 : 1);
}

inline constexpr int Choose_Write_Format(int current_format, int max_overlay_id)
{
	return((current_format >= FORMAT_EXTENDED || max_overlay_id > MAX_LEGACY_INDEX) ? FORMAT_EXTENDED : FORMAT_LEGACY);
}

inline constexpr size_t Required_Scratch_Bytes(size_t cell_count, int new_ini_format)
{
	size_t const bpc = static_cast<size_t>(Bytes_Per_Cell(new_ini_format));
	size_t const raw = cell_count * bpc;
	return(raw + (raw / 16u) + 4096u);
}

inline uint8_t Encode_Cell_8(int overlay_id)
{
	if (overlay_id < 0 || overlay_id > MAX_LEGACY_INDEX) {
		return(EMPTY_BYTE);
	}
	return(static_cast<uint8_t>(overlay_id));
}

inline int Decode_Cell_8(uint8_t raw, int overlay_type_count, bool & out_invalid)
{
	out_invalid = false;
	if (raw == EMPTY_BYTE) {
		return(-1);
	}
	if (overlay_type_count <= 0 || static_cast<int>(raw) >= overlay_type_count) {
		out_invalid = true;
		return(-1);
	}
	return(static_cast<int>(raw));
}

inline void Encode_Cell_16(int overlay_id, uint8_t out_le[2])
{
	uint16_t const word = (overlay_id < 0 || overlay_id > MAX_EXTENDED_INDEX)
		? EMPTY_WORD
		: static_cast<uint16_t>(overlay_id);
	out_le[0] = static_cast<uint8_t>(word & 0xFFu);
	out_le[1] = static_cast<uint8_t>((word >> 8) & 0xFFu);
}

inline int Decode_Cell_16(uint8_t const in_le[2], int overlay_type_count, bool & out_invalid)
{
	out_invalid = false;
	uint16_t const word = static_cast<uint16_t>(in_le[0]) | (static_cast<uint16_t>(in_le[1]) << 8);
	if (word == EMPTY_WORD) {
		return(-1);
	}
	if (overlay_type_count <= 0 || static_cast<int>(word) >= overlay_type_count) {
		out_invalid = true;
		return(-1);
	}
	return(static_cast<int>(word));
}

struct DecodeResult {
	bool Truncated = false;
	int InvalidCount = 0;
	int PlacedCount = 0;
};

inline size_t Encode_Grid(int const * cells, size_t cell_count, int new_ini_format, uint8_t * out_bytes, size_t out_capacity)
{
	if (cells == nullptr || out_bytes == nullptr) {
		return(0);
	}
	size_t const bpc = static_cast<size_t>(Bytes_Per_Cell(new_ini_format));
	size_t const needed = cell_count * bpc;
	if (out_capacity < needed) {
		return(0);
	}
	if (bpc == 2) {
		for (size_t i = 0; i < cell_count; ++i) {
			Encode_Cell_16(cells[i], out_bytes + i * 2);
		}
	} else {
		for (size_t i = 0; i < cell_count; ++i) {
			out_bytes[i] = Encode_Cell_8(cells[i]);
		}
	}
	return(needed);
}

inline DecodeResult Decode_Grid(
	uint8_t const * in_bytes,
	size_t in_size,
	size_t cell_count,
	int new_ini_format,
	int overlay_type_count,
	int * out_cells)
{
	DecodeResult result{};
	if (out_cells == nullptr) {
		result.Truncated = true;
		return(result);
	}
	for (size_t i = 0; i < cell_count; ++i) {
		out_cells[i] = -1;
	}
	if (in_bytes == nullptr) {
		result.Truncated = (cell_count > 0);
		return(result);
	}
	size_t const bpc = static_cast<size_t>(Bytes_Per_Cell(new_ini_format));
	for (size_t i = 0; i < cell_count; ++i) {
		size_t const offset = i * bpc;
		if (offset + bpc > in_size) {
			result.Truncated = true;
			return(result);
		}
		bool invalid = false;
		int const decoded = (bpc == 2)
			? Decode_Cell_16(in_bytes + offset, overlay_type_count, invalid)
			: Decode_Cell_8(in_bytes[offset], overlay_type_count, invalid);
		if (invalid) {
			result.InvalidCount++;
			continue;
		}
		out_cells[i] = decoded;
		if (decoded >= 0) {
			result.PlacedCount++;
		}
	}
	return(result);
}

}
