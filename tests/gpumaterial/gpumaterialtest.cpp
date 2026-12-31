#include "gpumaterial.h"
#include "gamedirs.h"

#include <windows.h>

#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		++Failures;
	}
}

struct PackEntrySpec {
	std::string Name;
	uint16_t CanvasW = 0;
	uint16_t CanvasH = 0;
	uint16_t Frames = 0;
	uint8_t Category = 0;
	int16_t F0X = 0, F0Y = 0;
	uint16_t F0W = 0, F0H = 0;
	uint8_t F0Fill[4] = { 0, 0, 0, 0 };
};

void Write_U16(std::vector<uint8_t> & buf, uint16_t v)
{
	uint8_t b[2];
	std::memcpy(b, &v, 2);
	buf.insert(buf.end(), b, b + 2);
}

void Write_I16(std::vector<uint8_t> & buf, int16_t v)
{
	uint8_t b[2];
	std::memcpy(b, &v, 2);
	buf.insert(buf.end(), b, b + 2);
}

void Write_U32(std::vector<uint8_t> & buf, uint32_t v)
{
	uint8_t b[4];
	std::memcpy(b, &v, 4);
	buf.insert(buf.end(), b, b + 4);
}

void Patch_U32(std::vector<uint8_t> & buf, size_t at, uint32_t v)
{
	std::memcpy(buf.data() + at, &v, 4);
}

bool Write_Bytes(std::string const & path, void const * data, size_t size)
{
	FILE * f = std::fopen(path.c_str(), "wb");
	if (f == nullptr) {
		return false;
	}
	size_t const written = size ? std::fwrite(data, 1, size, f) : 0;
	std::fclose(f);
	return written == size;
}

bool Write_Valid_Pack(std::string const & path, std::vector<PackEntrySpec> const & specs)
{
	std::vector<uint8_t> buf;
	buf.push_back('M');
	buf.push_back('A');
	buf.push_back('T');
	buf.push_back('P');
	Write_U32(buf, 1u);
	Write_U32(buf, uint32_t(specs.size()));
	Write_U32(buf, 0u);

	struct Loc { uint32_t off, sz; };
	std::vector<Loc> locs;
	for (PackEntrySpec const & s : specs) {
		uint32_t const off = uint32_t(buf.size());
		for (uint16_t f = 0; f < s.Frames; ++f) {
			if (f == 0 && s.F0W > 0 && s.F0H > 0) {
				Write_I16(buf, s.F0X);
				Write_I16(buf, s.F0Y);
				Write_U16(buf, s.F0W);
				Write_U16(buf, s.F0H);
				for (uint32_t px = 0; px < uint32_t(s.F0W) * uint32_t(s.F0H); ++px) {
					buf.insert(buf.end(), s.F0Fill, s.F0Fill + 4);
				}
			} else {
				Write_I16(buf, 0);
				Write_I16(buf, 0);
				Write_U16(buf, 0);
				Write_U16(buf, 0);
			}
		}
		uint32_t const sz = uint32_t(buf.size()) - off;
		locs.push_back(Loc{ off, sz });
	}

	uint32_t const index_at = uint32_t(buf.size());
	Patch_U32(buf, 12, index_at);

	for (size_t i = 0; i < specs.size(); ++i) {
		PackEntrySpec const & s = specs[i];
		uint8_t name[32] = {};
		size_t const copy_len = s.Name.size() < 31 ? s.Name.size() : 31;
		std::memcpy(name, s.Name.data(), copy_len);
		buf.insert(buf.end(), name, name + 32);
		Write_U32(buf, locs[i].off);
		Write_U32(buf, locs[i].sz);
		Write_U32(buf, locs[i].sz);	// Codec 0 (stored): packed == raw.
		Write_U16(buf, s.CanvasW);
		Write_U16(buf, s.CanvasH);
		Write_U16(buf, s.Frames);
		buf.push_back(s.Category);
		buf.push_back(0);	// Codec 0.
		Write_U32(buf, 0u);
	}

	return Write_Bytes(path, buf.data(), buf.size());
}

void Remove_Tree(std::string const & path)
{
	WIN32_FIND_DATAA fd;
	HANDLE h = FindFirstFileA((path + "\\*").c_str(), &fd);
	if (h != INVALID_HANDLE_VALUE) {
		do {
			if (std::strcmp(fd.cFileName, ".") == 0 || std::strcmp(fd.cFileName, "..") == 0) continue;
			std::string const child = path + "\\" + fd.cFileName;
			if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
				Remove_Tree(child);
			} else {
				DeleteFileA(child.c_str());
			}
		} while (FindNextFileA(h, &fd));
		FindClose(h);
	}
	RemoveDirectoryA(path.c_str());
}

std::string Exe_Dir(void)
{
	char exe[MAX_PATH] = {};
	DWORD const n = GetModuleFileNameA(NULL, exe, MAX_PATH);
	if (n == 0 || n >= MAX_PATH) return "";
	std::string p(exe);
	size_t const slash = p.find_last_of("\\/");
	return (slash == std::string::npos) ? "" : p.substr(0, slash);
}

void Test_Validation(std::string const & root)
{
	std::string const cwd_empty = root + "\\val_empty";
	std::string const data_dir = root + "\\val_data";
	std::string const mats = data_dir + "\\MatMaps";
	Check(CreateDirectoryA(cwd_empty.c_str(), NULL) != 0, "create val_empty dir");
	Check(CreateDirectoryA(data_dir.c_str(), NULL) != 0, "create val_data dir");
	Check(CreateDirectoryA(mats.c_str(), NULL) != 0, "create val_data MatMaps dir");
	Check(SetCurrentDirectoryA(cwd_empty.c_str()) != 0, "chdir val_empty");

	// 1. Bad magic.
	std::vector<uint8_t> bad_magic(16, 0);
	std::memcpy(bad_magic.data(), "NOPE", 4);
	Check(Write_Bytes(mats + "\\BAD1.MATP", bad_magic.data(), bad_magic.size()), "write BAD1.MATP");

	// 2. Bad version (2 != 1).
	std::vector<uint8_t> bad_ver = { 'M','A','T','P', 2,0,0,0, 1,0,0,0, 16,0,0,0 };
	bad_ver.resize(16 + 56, 0);
	Check(Write_Bytes(mats + "\\BAD2.MATP", bad_ver.data(), bad_ver.size()), "write BAD2.MATP");

	// 3. Truncated / bad index offset.
	std::vector<uint8_t> bad_idx = { 'M','A','T','P', 1,0,0,0, 1,0,0,0, 0xFF,0x0F,0,0 };
	Check(Write_Bytes(mats + "\\BAD3.MATP", bad_idx.data(), bad_idx.size()), "write BAD3.MATP");

	// 4. Empty valid pack (0 entries).
	Check(Write_Valid_Pack(mats + "\\EMPTY.MATP", {}), "write EMPTY.MATP");

	Set_Data_Directory(data_dir.c_str());
	GpuMaterial_Reset();
	Check(!GpuMaterial_Available(), "bad/empty packs leave material maps unavailable");
	int packs = 0, entries = 0;
	GpuMaterial_Stats(&packs, &entries, nullptr, nullptr);
	Check(packs == 1 && entries == 0, "only valid empty pack counted");
}

void Test_Precedence_And_Header_Checks(std::string const & root)
{
	std::string const cwd = root + "\\prec_cwd";
	std::string const mats = cwd + "\\MatMaps";
	Check(CreateDirectoryA(cwd.c_str(), NULL) != 0, "create prec_cwd");
	Check(CreateDirectoryA(mats.c_str(), NULL) != 0, "create prec_cwd MatMaps");
	Check(SetCurrentDirectoryA(cwd.c_str()) != 0, "chdir prec_cwd");
	Set_Data_Directory("");

	PackEntrySpec a;
	a.Name = "TEST.SHP";
	a.CanvasW = 32;
	a.CanvasH = 24;
	a.Frames = 2;
	a.Category = GpuMaterialLook::MAT_STRUCTURE;
	a.F0X = 1;
	a.F0Y = 2;
	a.F0W = 2;
	a.F0H = 2;
	a.F0Fill[0] = 0x11; a.F0Fill[1] = 0x22; a.F0Fill[2] = 0x33; a.F0Fill[3] = 0x44;
	Check(Write_Valid_Pack(mats + "\\A_FIRST.MATP", { a }), "write A_FIRST.MATP");

	PackEntrySpec b = a;
	b.Category = GpuMaterialLook::MAT_OBJECT;
	b.F0Fill[0] = 0xAA; b.F0Fill[1] = 0xBB; b.F0Fill[2] = 0xCC; b.F0Fill[3] = 0xDD;

	PackEntrySpec only_b;
	only_b.Name = "SECOND.SHP";
	only_b.CanvasW = 16;
	only_b.CanvasH = 16;
	only_b.Frames = 1;
	only_b.Category = GpuMaterialLook::MAT_INFANTRY;
	only_b.F0W = 1;
	only_b.F0H = 1;
	only_b.F0Fill[0] = 0x77; only_b.F0Fill[1] = 0x88; only_b.F0Fill[2] = 0x99; only_b.F0Fill[3] = 0x60;
	Check(Write_Valid_Pack(mats + "\\B_SECOND.MATP", { b, only_b }), "write B_SECOND.MATP");

	GpuMaterial_Reset();
	Check(GpuMaterial_Available(), "valid packs load");
	Check(GpuMaterial_Entries_Of(GpuMaterialLook::MAT_OBJECT) == 1, "later pack overrides earlier entry category");
	Check(GpuMaterial_Entries_Of(GpuMaterialLook::MAT_STRUCTURE) == 0, "overridden earlier entry replaced");
	Check(GpuMaterial_Entries_Of(GpuMaterialLook::MAT_INFANTRY) == 1, "second entry indexed");

	short hdr[4] = { 0, 32, 24, 2 };
	GpuMaterial_On_Shp_Retrieved("subdir\\test.shp", hdr);
	int decoded_before = -1;
	uint64_t key0 = 0, key1 = 0, key_bad = 1;
	Check(GpuMaterial_Has_Frame(hdr, 0, &key0) && key0 != 0, "Has_Frame matches before decode with non-zero key");
	Check(GpuMaterial_Has_Frame(hdr, 1, &key1) && key1 != 0 && key1 != key0, "Has_Frame is conservative for cold undecoded empty frame");
	Check(!GpuMaterial_Has_Frame(hdr, -1, &key_bad) && key_bad == 0 && !GpuMaterial_Has_Frame(hdr, 2), "Has_Frame rejects out-of-range frames");
	GpuMaterial_Stats(nullptr, nullptr, &decoded_before, nullptr);
	Check(decoded_before == 0, "Has_Frame does not decode pack entries");
	GpuMaterialFrame out;
	Check(GpuMaterial_Find_Frame(hdr, 0, out), "matching SHP frame 0 found");
	Check(out.X == 1 && out.Y == 2 && out.W == 2 && out.H == 2, "frame geometry preserved");
	Check(out.Category == GpuMaterialLook::MAT_OBJECT, "overridden category active");
	Check(out.Texels != nullptr && out.Texels[0] == 0xAA && out.Texels[3] == 0xDD, "overridden texels decoded");
	uint64_t key1_after = 1;
	Check(GpuMaterial_Has_Frame(hdr, 0) && !GpuMaterial_Has_Frame(hdr, 1, &key1_after) && key1_after == 0, "Has_Frame rejects empty frame once decoded");
	Check(!GpuMaterial_Find_Frame(hdr, 1, out), "empty frame rejected");
	Check(!GpuMaterial_Find_Frame(hdr, -1, out), "negative frame rejected");
	Check(!GpuMaterial_Find_Frame(hdr, 2, out), "out-of-range frame rejected");

	// Maps that belong to no art file are found by their name.
	Check(GpuMaterial_Find_Named("second.shp", 16, 16, 1, 0, out) && out.Category == GpuMaterialLook::MAT_INFANTRY && out.Texels[0] == 0x77,
		"entry found by name");
	Check(!GpuMaterial_Find_Named("SECOND.SHP", 16, 17, 1, 0, out) && !GpuMaterial_Find_Named("SECOND.SHP", 16, 16, 2, 0, out)
		&& !GpuMaterial_Find_Named("SECOND.SHP", 16, 16, 1, 1, out) && !GpuMaterial_Find_Named("THIRD.SHP", 16, 16, 1, 0, out),
		"named entry of another size, frame or name refused");

	// Strict header checks: canvas or frame count mismatch rejects match.
	short bad_w[4] = { 0, 31, 24, 2 };
	short bad_h[4] = { 0, 32, 25, 2 };
	short bad_f[4] = { 0, 32, 24, 3 };
	GpuMaterial_On_Shp_Retrieved("test.shp", bad_w);
	GpuMaterial_On_Shp_Retrieved("test.shp", bad_h);
	GpuMaterial_On_Shp_Retrieved("test.shp", bad_f);
	Check(!GpuMaterial_Find_Frame(bad_w, 0, out), "canvas width mismatch rejected");
	Check(!GpuMaterial_Find_Frame(bad_h, 0, out), "canvas height mismatch rejected");
	Check(!GpuMaterial_Find_Frame(bad_f, 0, out), "frame count mismatch rejected");
	int matched = 0, mismatched = 0;
	GpuMaterial_Stats(nullptr, nullptr, nullptr, nullptr, &matched, &mismatched);
	Check(matched == 1 && mismatched == 3, "matched and mismatched counts recorded");

	// Reusing the same memory address for an unmapped file must clear the prior mapping.
	GpuMaterial_On_Shp_Retrieved("unmapped.shp", hdr);
	Check(!GpuMaterial_Has_Frame(hdr, 0), "Has_Frame clears after address reuse");
	Check(!GpuMaterial_Find_Frame(hdr, 0, out), "address reuse invalidates stale match");
}

void Test_DataDir_Fallback(std::string const & root)
{
	std::string const cwd = root + "\\fb_cwd";
	std::string const data_dir = root + "\\fb_data";
	std::string const data_mats = data_dir + "\\MatMaps";
	Check(CreateDirectoryA(cwd.c_str(), NULL) != 0, "create fb_cwd");
	Check(CreateDirectoryA(data_dir.c_str(), NULL) != 0, "create fb_data");
	Check(CreateDirectoryA(data_mats.c_str(), NULL) != 0, "create fb_data MatMaps");

	PackEntrySpec data_entry;
	data_entry.Name = "FALLBACK.SHP";
	data_entry.CanvasW = 12;
	data_entry.CanvasH = 12;
	data_entry.Frames = 1;
	data_entry.Category = GpuMaterialLook::MAT_UNIT;
	data_entry.F0W = 1;
	data_entry.F0H = 1;
	data_entry.F0Fill[0] = 0x55;
	Check(Write_Valid_Pack(data_mats + "\\DATA.MATP", { data_entry }), "write DATA.MATP");

	Check(SetCurrentDirectoryA(cwd.c_str()) != 0, "chdir fb_cwd");
	Set_Data_Directory(data_dir.c_str());	// Without trailing slash; Set_Data_Directory appends it.
	GpuMaterial_Reset();
	Check(GpuMaterial_Available(), "-DATADIR MatMaps fallback loads packs");
	short hdr[4] = { 0, 12, 12, 1 };
	GpuMaterial_On_Shp_Retrieved("FALLBACK.SHP", hdr);
	GpuMaterialFrame out;
	Check(GpuMaterial_Find_Frame(hdr, 0, out), "-DATADIR pack matches SHP");
	Check(out.Category == GpuMaterialLook::MAT_UNIT && out.Texels != nullptr && out.Texels[0] == 0x55, "-DATADIR entry data active");

	// CWD MatMaps takes precedence over -DATADIR\MatMaps when CWD has valid entries.
	std::string const cwd_mats = cwd + "\\MatMaps";
	Check(CreateDirectoryA(cwd_mats.c_str(), NULL) != 0, "create fb_cwd MatMaps");
	PackEntrySpec cwd_entry = data_entry;
	cwd_entry.Category = GpuMaterialLook::MAT_SMUDGE;
	cwd_entry.F0Fill[0] = 0x99;
	Check(Write_Valid_Pack(cwd_mats + "\\CWD.MATP", { cwd_entry }), "write CWD.MATP");

	GpuMaterial_Reset();
	Check(GpuMaterial_Available(), "CWD MatMaps loads when present");
	GpuMaterial_On_Shp_Retrieved("FALLBACK.SHP", hdr);
	Check(GpuMaterial_Find_Frame(hdr, 0, out), "CWD pack matches SHP");
	Check(out.Category == GpuMaterialLook::MAT_SMUDGE && out.Texels != nullptr && out.Texels[0] == 0x99, "CWD precedence beats -DATADIR fallback");
}


void Test_Lamp_Reach(void)
{
	using namespace GpuMaterialLook;
	Check(Lamp_Side_Reach(500.0f) == 850.0f, "a street lamp lights a wall further out than the ground");
	Check(Lamp_Side_Reach(800.0f) == LAMP_SIDE_MOST, "but not without end");
	Check(Lamp_Side_Reach(1440.0f) == 1440.0f, "and never less far than its pool");
}

void Test_Corrupt_Entry_Does_Not_Poison_Pack(std::string const & root)
{
	std::string const cwd = root + "\\corrupt_cwd";
	std::string const mats = cwd + "\\MatMaps";
	Check(CreateDirectoryA(cwd.c_str(), NULL) != 0, "create corrupt_cwd");
	Check(CreateDirectoryA(mats.c_str(), NULL) != 0, "create corrupt_cwd MatMaps");
	Check(SetCurrentDirectoryA(cwd.c_str()) != 0, "chdir corrupt_cwd");
	Set_Data_Directory("");

	PackEntrySpec bad;
	bad.Name = "BADOFF.SHP";
	bad.CanvasW = 8;
	bad.CanvasH = 8;
	bad.Frames = 1;
	bad.Category = GpuMaterialLook::MAT_OBJECT;
	bad.F0W = 1;
	bad.F0H = 1;
	bad.F0Fill[0] = 0x10;

	PackEntrySpec good;
	good.Name = "GOOD.SHP";
	good.CanvasW = 8;
	good.CanvasH = 8;
	good.Frames = 1;
	good.Category = GpuMaterialLook::MAT_STRUCTURE;
	good.F0W = 1;
	good.F0H = 1;
	good.F0Fill[0] = 0xAB;
	good.F0Fill[3] = 0xCD;

	std::string const pack_path = mats + "\\MIXED.MATP";
	Check(Write_Valid_Pack(pack_path, { bad, good }), "write MIXED.MATP");

	// Patch entry 0's offset past EOF so fread fails before decoding entry 1 via the same persistent FILE*.
	FILE * fp = std::fopen(pack_path.c_str(), "rb+");
	Check(fp != nullptr, "open MIXED.MATP for offset patch");
	if (fp != nullptr) {
		std::fseek(fp, 0, SEEK_END);
		long const sz = std::ftell(fp);
		std::vector<uint8_t> bytes(static_cast<size_t>(sz));
		std::fseek(fp, 0, SEEK_SET);
		size_t const rd = std::fread(bytes.data(), 1, bytes.size(), fp);
		if (rd == bytes.size() && bytes.size() >= 16u + 2u * 56u) {
			Patch_U32(bytes, bytes.size() - 2u * 56u + 32u, 0x7FFF0000u);
			std::fseek(fp, 0, SEEK_SET);
			std::fwrite(bytes.data(), 1, bytes.size(), fp);
		}
		std::fclose(fp);
	}

	GpuMaterial_Reset();
	Check(GpuMaterial_Available(), "MIXED.MATP loads");
	GpuMaterialFrame out;
	Check(!GpuMaterial_Find_Named("BADOFF.SHP", 8, 8, 1, 0, out), "corrupt entry offset fails cleanly");
	Check(GpuMaterial_Find_Named("GOOD.SHP", 8, 8, 1, 0, out) && out.Texels != nullptr && out.Texels[0] == 0xAB && out.Texels[3] == 0xCD,
		"healthy entry in same pack decodes after corrupt entry");
}

}	// namespace

int main(void)
{
	char orig_cwd[MAX_PATH] = {};
	GetCurrentDirectoryA(MAX_PATH, orig_cwd);

	std::string const exe_mats = Exe_Dir() + "\\MatMaps";
	DWORD const exe_attr = GetFileAttributesA(exe_mats.c_str());
	Check(exe_attr == INVALID_FILE_ATTRIBUTES, "test exe dir has no MatMaps masking fallback");

	char tmp[MAX_PATH] = {};
	DWORD const len = GetTempPathA(MAX_PATH, tmp);
	Check(len > 0 && len < MAX_PATH, "temp directory available");
	std::string const root = std::string(tmp) + "opents_gpumat_test_" + std::to_string(GetCurrentProcessId());
	Remove_Tree(root);
	Check(CreateDirectoryA(root.c_str(), NULL) != 0, "create test temp root");

	Test_Lamp_Reach();
	Test_Validation(root);
	Test_Precedence_And_Header_Checks(root);
	Test_DataDir_Fallback(root);
	Test_Corrupt_Entry_Does_Not_Poison_Pack(root);

	Set_Data_Directory("");
	GpuMaterial_Reset();
	SetCurrentDirectoryA(orig_cwd);
	Remove_Tree(root);
	std::printf("GpuMaterialTest: %d failure(s)\n", Failures);
	return Failures ? 1 : 0;
}
