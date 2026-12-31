/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

/*
 * Baked material packs (docs/gpu_material_maps.md section 2): MatMaps\*.MATP beside Game.exe
 * (then the working directory), written by modernization/tools/matbake/matbake.py.
 *
 *   header  "MATP", u32 version (1), u32 entry count, u32 index offset
 *   blocks  one per SHP, compressed with Windows' own codecs (0 stored, 2 LZNT1, 4 XPRESS_HUFF)
 *   index   per entry: char name[32] (upper case, e.g. "GTPOWR.SHP", "TREE01.TEM"), u32 offset,
 *           u32 packed size, u32 raw size, u16 canvas w, u16 canvas h, u16 frames, u8 category,
 *           u8 codec, u32 flags
 *   block   per frame: i16 x, i16 y, u16 w, u16 h (0 x 0: no data), then w x h RGBA8 texels
 *
 * Missing folder, missing or damaged pack, unknown codec, art that does not match: no material
 * data, never an error. Packs are read in name order; a later pack's entry replaces an earlier one.
 * Decoding is lazy (first draw of the SHP) and bounded (GpuMaterialLook::RESIDENT_BUDGET).
 */

#include "gpumaterial.h"

#include <windows.h>

#include "dbgprint.h"
#include "gamedirs.h"
#include "modemaps.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <list>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

size_t const ENTRY_SIZE = 56;	// matbake.py ENTRY_FMT "<32sIIIHHHBBI" (flags at 52, unused).

struct PackEntry {
	int Pack = -1;
	uint32_t Offset = 0, Packed = 0, Raw = 0;
	uint16_t CanvasW = 0, CanvasH = 0, Frames = 0;
	uint8_t Category = 0, Codec = 0;
};

struct DecodedFrame {
	int X = 0, Y = 0, W = 0, H = 0;
	size_t At = 0;
};

struct Decoded {
	std::vector<uint8_t> Bytes;
	std::vector<DecodedFrame> Frames;
	std::list<int>::iterator Lru;
};

struct PackFile {
	FILE * Handle = nullptr;
	PackFile(void) = default;
	PackFile(PackFile const &) = delete;
	PackFile & operator=(PackFile const &) = delete;
	PackFile(PackFile && other) noexcept : Handle(other.Handle) { other.Handle = nullptr; }
	PackFile & operator=(PackFile && other) noexcept
	{
		if (this != &other) {
			if (Handle != nullptr) std::fclose(Handle);
			Handle = other.Handle;
			other.Handle = nullptr;
		}
		return *this;
	}
	~PackFile(void)
	{
		if (Handle != nullptr) std::fclose(Handle);
	}
};

bool _Indexed = false;
std::vector<std::string> _PackPaths;
std::vector<PackFile> _PackFiles;
std::vector<PackEntry> _Entries;
std::unordered_map<std::string, int> _ByName;
// Retrieved art: pointer -> (entry, name hash), -1 for "no entry". The hash catches shape memory
// reused for another file at the same address (docs/gpu_lighting.md 17.3).
struct Seen { int Entry = -1; uint32_t NameHash = 0; };
std::unordered_map<void const *, Seen> _Seen;
std::unordered_map<int, Decoded> _Decoded;
std::list<int> _LruList;
size_t _Resident = 0;
// What the load found, for the log line and the statistics (docs/gpu_material_maps.md section 12).
int _PacksFailed = 0;
int _Matched = 0;
int _Mismatched = 0;
int _MismatchLogged = 0;
std::string _FailNotes;
std::string _FolderTried;

typedef LONG (NTAPI * RtlDecompressBufferExFn)(USHORT, PUCHAR, ULONG, PUCHAR, ULONG, PULONG, PVOID);
typedef LONG (NTAPI * RtlGetCompressionWorkSpaceSizeFn)(USHORT, PULONG, PULONG);

std::string Upper(char const * s)
{
	std::string r(s);
	for (char & c : r) c = char(std::toupper((unsigned char)c));
	size_t const slash = r.find_last_of("\\/");
	if (slash != std::string::npos) r = r.substr(slash + 1);
	return r;
}

void Note_Failure(std::string const & pack, char const * why)
{
	++_PacksFailed;
	if (_FailNotes.size() < 400) {
		_FailNotes += (_FailNotes.empty() ? "" : "; ") + pack + " " + why;
	}
}

void Index_Dir(std::string const & dir)
{
	if (!_FolderTried.empty()) _FolderTried += " then ";
	_FolderTried += dir;
	WIN32_FIND_DATAA fd;
	HANDLE h = FindFirstFileA((dir + "*.MATP").c_str(), &fd);
	if (h == INVALID_HANDLE_VALUE) return;
	std::vector<std::string> names;
	do {
		if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) names.push_back(fd.cFileName);
	} while (FindNextFileA(h, &fd));
	FindClose(h);
	std::sort(names.begin(), names.end());
	for (std::string const & n : names) {
		std::string const path = dir + n;
		FILE * f = std::fopen(path.c_str(), "rb");
		if (f == nullptr) {
			Note_Failure(n, "cannot be opened");
			continue;
		}
		char magic[4] = {};
		uint32_t hdr[3] = {};
		bool ok = std::fread(magic, 1, 4, f) == 4 && std::fread(hdr, 4, 3, f) == 3 && std::memcmp(magic, "MATP", 4) == 0 && hdr[0] == 1 && hdr[1] < 65536;
		std::vector<uint8_t> index;
		if (ok) {
			index.resize(size_t(hdr[1]) * ENTRY_SIZE);
			ok = std::fseek(f, long(hdr[2]), SEEK_SET) == 0 && (index.empty() || std::fread(index.data(), 1, index.size(), f) == index.size());
		}
		std::fclose(f);
		if (!ok) {
			Note_Failure(n, "has a bad header or index");
			continue;
		}
		int const pack = int(_PackPaths.size());
		_PackPaths.push_back(path);
		_PackFiles.emplace_back();
		for (uint32_t k = 0; k < hdr[1]; ++k) {
			uint8_t const * p = index.data() + size_t(k) * ENTRY_SIZE;
			char name[33] = {};
			std::memcpy(name, p, 32);
			PackEntry e;
			e.Pack = pack;
			std::memcpy(&e.Offset, p + 32, 4);
			std::memcpy(&e.Packed, p + 36, 4);
			std::memcpy(&e.Raw, p + 40, 4);
			std::memcpy(&e.CanvasW, p + 44, 2);
			std::memcpy(&e.CanvasH, p + 46, 2);
			std::memcpy(&e.Frames, p + 48, 2);
			e.Category = p[50];
			e.Codec = p[51];
			std::string const key = Upper(name);
			auto it = _ByName.find(key);
			if (it != _ByName.end()) {
				_Entries[size_t(it->second)] = e;
			} else {
				_ByName[key] = int(_Entries.size());
				_Entries.push_back(e);
			}
		}
	}
}

int Count_Category(int category)
{
	int n = 0;
	for (PackEntry const & e : _Entries) {
		if (int(e.Category) == category) ++n;
	}
	return n;
}

// One line per load: what was found, per art class, and why nothing loaded when nothing did.
void Log_Load(void)
{
	if (_Entries.empty()) {
		DebugString("[GPUMATERIAL] no baked material packs loaded (looked in %s; packs found=%d failed=%d%s%s): sprite maps are off\n",
			_FolderTried.c_str(), int(_PackPaths.size()), _PacksFailed, _FailNotes.empty() ? "" : ": ", _FailNotes.c_str());
		return;
	}
	size_t packed = 0, raw = 0;
	for (PackEntry const & e : _Entries) {
		packed += e.Packed;
		raw += e.Raw;
	}
	DebugString("[GPUMATERIAL] packs loaded=%d failed=%d entries=%d (structure=%d infantry=%d object=%d unit=%d smudge=%d) packed_kb=%u raw_mb=%u decode_budget_mb=%u folder=%s%s%s\n",
		int(_PackPaths.size()), _PacksFailed, int(_Entries.size()),
		Count_Category(GpuMaterialLook::MAT_STRUCTURE), Count_Category(GpuMaterialLook::MAT_INFANTRY), Count_Category(GpuMaterialLook::MAT_OBJECT),
		Count_Category(GpuMaterialLook::MAT_UNIT), Count_Category(GpuMaterialLook::MAT_SMUDGE),
		unsigned(packed / 1024u), unsigned(raw / (1024u * 1024u)), unsigned(GpuMaterialLook::RESIDENT_BUDGET / (1024u * 1024u)),
		_FolderTried.c_str(), _FailNotes.empty() ? "" : "; failed: ", _FailNotes.c_str());
}

void Ensure_Indexed(void)
{
	if (_Indexed || ModeMaps::Is_Worker()) return;
	_Indexed = true;
	char exe[MAX_PATH] = {};
	DWORD const n = GetModuleFileNameA(NULL, exe, MAX_PATH);
	std::string base;
	if (n > 0 && n < MAX_PATH) {
		std::string p(exe);
		size_t const slash = p.find_last_of("\\/");
		if (slash != std::string::npos) base = p.substr(0, slash + 1);
	}
	Index_Dir(base + "MatMaps\\");
	if (_Entries.empty()) {
		Index_Dir("MatMaps\\");
	}
	if (_Entries.empty()) {
		std::string data_dir = Data_Directory_Name();
		if (!data_dir.empty()) {
			char const last = data_dir.back();
			if (last != '\\' && last != '/' && last != ':') {
				data_dir += '\\';
			}
			Index_Dir(data_dir + "MatMaps\\");
		}
	}
	Log_Load();
}

bool Decompress(uint8_t codec, std::vector<uint8_t> const & src, std::vector<uint8_t> & dst)
{
	if (codec == 0) {
		if (src.size() != dst.size()) return false;
		std::memcpy(dst.data(), src.data(), src.size());
		return true;
	}
	if (codec != 2 && codec != 4) return false;
	static RtlDecompressBufferExFn decompress = nullptr;
	static RtlGetCompressionWorkSpaceSizeFn wss = nullptr;
	static bool looked = false;
	if (!looked) {
		looked = true;
		HMODULE nt = GetModuleHandleA("ntdll.dll");
		if (nt != NULL) {
			decompress = reinterpret_cast<RtlDecompressBufferExFn>(reinterpret_cast<void *>(GetProcAddress(nt, "RtlDecompressBufferEx")));
			wss = reinterpret_cast<RtlGetCompressionWorkSpaceSizeFn>(reinterpret_cast<void *>(GetProcAddress(nt, "RtlGetCompressionWorkSpaceSize")));
		}
	}
	if (decompress == nullptr || wss == nullptr) return false;
	ULONG cw = 0, fw = 0;
	static ULONG work_size[5] = {};
	static std::vector<uint8_t> work;
	if (work_size[codec] == 0) {
		if (wss(USHORT(codec), &cw, &fw) != 0) return false;
		work_size[codec] = std::max<ULONG>(fw, 1);
	}
	if (work.size() < work_size[codec]) {
		work.resize(work_size[codec]);
	}
	ULONG final_size = 0;
	LONG const st = decompress(USHORT(codec), dst.data(), ULONG(dst.size()), const_cast<PUCHAR>(src.data()), ULONG(src.size()), &final_size, work.data());
	return st == 0 && final_size == dst.size();
}

void Evict_To(size_t budget, int keep)
{
	while (_Resident > budget && !_LruList.empty()) {
		int const victim = _LruList.back();
		if (victim == keep) break;
		_LruList.pop_back();
		auto it = _Decoded.find(victim);
		if (it != _Decoded.end()) {
			_Resident -= it->second.Bytes.size();
			_Decoded.erase(it);
		}
	}
}

Decoded * Decode(int entry)
{
	auto found = _Decoded.find(entry);
	if (found != _Decoded.end()) {
		_LruList.erase(found->second.Lru);
		_LruList.push_front(entry);
		found->second.Lru = _LruList.begin();
		return &found->second;
	}
	PackEntry const & e = _Entries[size_t(entry)];
	if (e.Raw == 0 || e.Raw > 64u * 1024u * 1024u || e.Pack < 0 || size_t(e.Pack) >= _PackFiles.size()) return nullptr;
	PackFile & pf = _PackFiles[size_t(e.Pack)];
	if (pf.Handle == nullptr) {
		pf.Handle = std::fopen(_PackPaths[size_t(e.Pack)].c_str(), "rb");
		if (pf.Handle == nullptr) return nullptr;
	}
	std::vector<uint8_t> packed(e.Packed);
	bool ok = _fseeki64(pf.Handle, static_cast<__int64>(e.Offset), SEEK_SET) == 0 && std::fread(packed.data(), 1, packed.size(), pf.Handle) == packed.size();
	if (!ok) {
		std::clearerr(pf.Handle);
	}
	Decoded d;
	d.Bytes.resize(e.Raw);
	if (!ok || !Decompress(e.Codec, packed, d.Bytes)) {
		_Entries[size_t(entry)].Raw = 0;		// Damaged: never tried again.
		return nullptr;
	}
	size_t p = 0;
	for (int i = 0; i < int(e.Frames); ++i) {
		if (p + 8 > d.Bytes.size()) { ok = false; break; }
		int16_t xy[2];
		uint16_t wh[2];
		std::memcpy(xy, &d.Bytes[p], 4);
		std::memcpy(wh, &d.Bytes[p + 4], 4);
		p += 8;
		DecodedFrame fr;
		fr.X = xy[0];
		fr.Y = xy[1];
		fr.W = wh[0];
		fr.H = wh[1];
		fr.At = p;
		size_t const bytes = size_t(fr.W) * size_t(fr.H) * 4u;
		if (p + bytes > d.Bytes.size()) { ok = false; break; }
		p += bytes;
		d.Frames.push_back(fr);
	}
	if (!ok) {
		_Entries[size_t(entry)].Raw = 0;
		return nullptr;
	}
	_Resident += d.Bytes.size();
	_LruList.push_front(entry);
	d.Lru = _LruList.begin();
	Decoded & stored = _Decoded[entry] = std::move(d);
	stored.Lru = _LruList.begin();
	Evict_To(GpuMaterialLook::RESIDENT_BUDGET, entry);
	return &_Decoded[entry];
}

bool Frame_Of(int entry, int frame, GpuMaterialFrame & out)
{
	Decoded * d = Decode(entry);
	if (d == nullptr || frame < 0 || frame >= int(d->Frames.size())) return false;
	DecodedFrame const & fr = d->Frames[size_t(frame)];
	if (fr.W <= 0 || fr.H <= 0) return false;
	out.X = fr.X;
	out.Y = fr.Y;
	out.W = fr.W;
	out.H = fr.H;
	out.Category = _Entries[size_t(entry)].Category;
	out.Texels = d->Bytes.data() + fr.At;
	return true;
}

}	// namespace


void GpuMaterial_On_Shp_Retrieved(char const * filename, void const * shp_memory)
{
	if (filename == nullptr || shp_memory == nullptr) return;
	Ensure_Indexed();
	if (_Entries.empty()) return;
	// Hot path (every retrieve): the upper-case base name's hash without building a string.
	char const * base = filename;
	for (char const * c = filename; *c != '\0'; ++c) {
		if (*c == '\\' || *c == '/') base = c + 1;
	}
	uint32_t hash = 2166136261u;
	for (char const * c = base; *c != '\0'; ++c) {
		hash = (hash ^ uint8_t(std::toupper((unsigned char)*c))) * 16777619u;
	}
	auto it = _Seen.find(shp_memory);
	if (it != _Seen.end() && it->second.NameHash == hash) return;	// Decided for this file here.
	std::string const key = Upper(filename);
	Seen s;
	s.NameHash = hash;
	auto e = _ByName.find(key);
	if (e != _ByName.end()) {
		short const * hdr = static_cast<short const *>(shp_memory);	// ShapeSet: Flags, Width, Height, Count.
		PackEntry const & pe = _Entries[size_t(e->second)];
		if (hdr[1] == short(pe.CanvasW) && hdr[2] == short(pe.CanvasH) && hdr[3] == short(pe.Frames)) {
			s.Entry = e->second;
			++_Matched;
		} else {
			++_Mismatched;
			if (_MismatchLogged < 8) {
				++_MismatchLogged;
				DebugString("[GPUMATERIAL] %s: pack entry is %dx%d with %d frames, the art is %dx%d with %d: no maps for it\n",
					key.c_str(), int(pe.CanvasW), int(pe.CanvasH), int(pe.Frames), int(hdr[1]), int(hdr[2]), int(hdr[3]));
			}
		}
	}
	_Seen[shp_memory] = s;
}


bool GpuMaterial_Find_Frame(void const * shp_memory, int frame, GpuMaterialFrame & out)
{
	if (shp_memory == nullptr || _Seen.empty()) return false;
	auto it = _Seen.find(shp_memory);
	if (it == _Seen.end() || it->second.Entry < 0) return false;
	int const entry = it->second.Entry;
	short const * hdr = static_cast<short const *>(shp_memory);
	PackEntry const & pe = _Entries[size_t(entry)];
	if (hdr[1] != short(pe.CanvasW) || hdr[2] != short(pe.CanvasH) || hdr[3] != short(pe.Frames) || frame < 0 || frame >= int(pe.Frames)) {
		return false;		// Memory reused for other art since: no material.
	}
	return Frame_Of(entry, frame, out);
}


bool GpuMaterial_Has_Frame(void const * shp_memory, int frame, uint64_t * key_out)
{
	if (key_out != nullptr) *key_out = 0;
	if (shp_memory == nullptr || _Seen.empty()) return false;
	auto it = _Seen.find(shp_memory);
	if (it == _Seen.end() || it->second.Entry < 0) return false;
	int const entry = it->second.Entry;
	PackEntry const & pe = _Entries[size_t(entry)];
	if (pe.Raw == 0 || pe.Category == GpuMaterialLook::MAT_NONE) return false;
	short const * hdr = static_cast<short const *>(shp_memory);
	if (hdr[1] != short(pe.CanvasW) || hdr[2] != short(pe.CanvasH) || hdr[3] != short(pe.Frames)
		|| frame < 0 || frame >= int(pe.Frames)) {
		return false;
	}
	auto dec = _Decoded.find(entry);
	if (dec != _Decoded.end()) {
		if (frame >= int(dec->second.Frames.size())) return false;
		DecodedFrame const & fr = dec->second.Frames[size_t(frame)];
		if (fr.W <= 0 || fr.H <= 0) return false;
	}
	if (key_out != nullptr) {
		*key_out = (uint64_t(uint32_t(entry) + 1u) << 32) | uint64_t(uint32_t(frame));
	}
	return true;
}


bool GpuMaterial_Find_Named(char const * name, int canvas_w, int canvas_h, int frames, int frame, GpuMaterialFrame & out)
{
	if (name == nullptr) return false;
	Ensure_Indexed();
	auto const it = _ByName.find(Upper(name));
	if (it == _ByName.end()) return false;
	PackEntry const & pe = _Entries[size_t(it->second)];
	if (int(pe.CanvasW) != canvas_w || int(pe.CanvasH) != canvas_h || int(pe.Frames) != frames) return false;
	return Frame_Of(it->second, frame, out);
}


bool GpuMaterial_Available(void)
{
	Ensure_Indexed();
	return !_Entries.empty();
}


void GpuMaterial_Stats(int * packs, int * entries, int * decoded, size_t * resident, int * matched, int * mismatched)
{
	if (matched != nullptr) *matched = _Matched;
	if (mismatched != nullptr) *mismatched = _Mismatched;
	if (packs != nullptr) *packs = int(_PackPaths.size());
	if (entries != nullptr) *entries = int(_Entries.size());
	if (decoded != nullptr) *decoded = int(_Decoded.size());
	if (resident != nullptr) *resident = _Resident;
}


int GpuMaterial_Entries_Of(int category)
{
	return Count_Category(category);
}


void GpuMaterial_Reset(void)
{
	_Indexed = false;
	_PackPaths.clear();
	_PackFiles.clear();
	_Entries.clear();
	_ByName.clear();
	_Seen.clear();
	_Decoded.clear();
	_LruList.clear();
	_Resident = 0;
	_PacksFailed = 0;
	_Matched = 0;
	_Mismatched = 0;
	_MismatchLogged = 0;
	_FailNotes.clear();
	_FolderTried.clear();
}
