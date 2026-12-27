#include "ccmapini.h"
#include "inicompose.h"
#include "dbgprint.h"
#include "ini.h"
#include "wwfile.h"
#include "xpipe.h"
#include "xstraw.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

namespace {

int Failures = 0;
std::map<std::string, std::string> VirtualFiles;
int VirtualReads = 0;

void Check(bool ok, char const * msg)
{
	std::printf("%-72s %s\n", msg, ok ? "ok" : "FAILED");
	if (!ok) {
		Failures++;
	}
}

bool Read_Virtual(char const * name, std::string & text)
{
	std::string key = name;
	for (char & ch : key) {
		if (ch == '\\') ch = '/';
		if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
	}
	auto it = VirtualFiles.find(key);
	if (it == VirtualFiles.end()) {
		return(false);
	}
	VirtualReads++;
	text = it->second;
	return(true);
}

void Load_Text(INIClass & ini, char const * text)
{
	BufferStraw straw(text, static_cast<int>(std::strlen(text)));
	ini.Load(straw, false);
}

std::string Save_Host(INIClass const & ini)
{
	std::string buf(1 << 20, '\0');
	BufferPipe pipe(buf.data(), static_cast<int>(buf.size()));
	int const total = ini.Save_Host_Preserving_Directives(pipe);
	buf.resize(total > 0 ? total : 0);
	return(buf);
}

std::string Save_Plain(INIClass const & ini)
{
	std::string buf(1 << 20, '\0');
	BufferPipe pipe(buf.data(), static_cast<int>(buf.size()));
	int const total = ini.Save(pipe);
	buf.resize(total > 0 ? total : 0);
	return(buf);
}

}

int main()
{
	Debug_Init();

	std::string logical;
	std::string identity;
	Check(IniCompose::Normalize_Relative_Path("sub\\unit.INI", logical, identity) == IniCompose::PathStatus::Valid && logical == "sub/unit.INI" && identity == "sub/unit.ini", "relative subdir normalizes slashes and case identity");
	Check(IniCompose::Normalize_Relative_Path("", logical, identity) == IniCompose::PathStatus::Empty, "empty path rejected");
	Check(IniCompose::Normalize_Relative_Path("/abs.ini", logical, identity) == IniCompose::PathStatus::AbsoluteOrDrive, "leading slash rejected");
	Check(IniCompose::Normalize_Relative_Path("C:\\abs.ini", logical, identity) == IniCompose::PathStatus::AbsoluteOrDrive, "drive path rejected");
	Check(IniCompose::Normalize_Relative_Path("\\\\server\\share\\a.ini", logical, identity) == IniCompose::PathStatus::UncPath, "UNC path rejected");
	Check(IniCompose::Normalize_Relative_Path("../escape.ini", logical, identity) == IniCompose::PathStatus::Traversal, "parent traversal rejected");
	Check(IniCompose::Normalize_Relative_Path("sub/../escape.ini", logical, identity) == IniCompose::PathStatus::Traversal, "nested traversal rejected");
	Check(IniCompose::Normalize_Relative_Path("./a.ini", logical, identity) == IniCompose::PathStatus::Traversal, "dot segment rejected");
	Check(IniCompose::Normalize_Relative_Path("a//b.ini", logical, identity) == IniCompose::PathStatus::InvalidChars, "double slash rejected");
	Check(IniCompose::Normalize_Relative_Path("a/", logical, identity) == IniCompose::PathStatus::InvalidChars, "trailing slash rejected");
	Check(IniCompose::Normalize_Relative_Path("a\nb.ini", logical, identity) == IniCompose::PathStatus::InvalidChars, "control char rejected");

	IniCompose::Budget budget;
	budget.MaxDepth = 2;
	budget.Push("root.ini");
	Check(budget.Check_Enter(1, "root.ini") == IniCompose::BudgetStatus::CycleDetected, "cycle detected on active stack");
	Check(budget.Check_Enter(2, "deep.ini") == IniCompose::BudgetStatus::DepthExceeded, "depth limit enforced");
	budget.Pop();
	budget.MaxLoads = 2;
	Check(budget.Consume_Source(10) == IniCompose::BudgetStatus::Ok, "first consume succeeds");
	Check(budget.Consume_Source(10) == IniCompose::BudgetStatus::Ok, "second consume succeeds");
	Check(budget.Consume_Source(10) == IniCompose::BudgetStatus::LoadLimitExceeded, "load limit enforced one past max");
	IniCompose::Budget bytes_budget;
	bytes_budget.MaxBytes = 100;
	Check(bytes_budget.Consume_Source(100) == IniCompose::BudgetStatus::Ok, "exact byte limit succeeds");
	Check(bytes_budget.Consume_Source(1) == IniCompose::BudgetStatus::ByteLimitExceeded, "one byte past limit rejected");

	INIClass::Set_Include_Reader(Read_Virtual);

	// Layered composition with subdirectory children.
	VirtualFiles.clear();
	VirtualReads = 0;
	VirtualFiles["mods/base.ini"] = "[Sec]\r\nBaseOnly=1\r\nOverride=base\r\nForced=base\r\n";
	VirtualFiles["mods/over.ini"] = "[Sec]\r\nForced=overlay\r\n";
	{
		INIClass ini;
		Load_Text(ini, "[$Inherit]\r\n0=mods/base.ini\r\n[$Include]\r\n0=mods\\over.ini\r\n[Sec]\r\nOverride=host\r\nForced=host\r\n");
		Check(ini.Get_Int("Sec", "BaseOnly", 0) == 1, "inherit supplies base key from subdir");
		Check(ini.Get_String("Sec", "Override") == "host", "host overrides inherit");
		Check(ini.Get_String("Sec", "Forced") == "overlay", "include overlay overrides host");
		Check(ini.Has_File_Directives(), "host records directive metadata");

		// Unchanged inherited value is not materialized into host.
		ini.Put_Int("Sec", "BaseOnly", 1);
		// Edited host/overlay values persist; overlay-forced key marks warning.
		ini.Put_String("Sec", "Override", "host2");
		ini.Put_String("Sec", "Forced", "host_try");
		std::string const saved = Save_Host(ini);
		Check(saved.find("[$Inherit]") != std::string::npos && saved.find("[$Include]") != std::string::npos, "host save preserves directive sections");
		Check(saved.find("BaseOnly=") == std::string::npos, "unchanged inherited key is not materialized");
		Check(saved.find("Override=host2") != std::string::npos, "edited key written to host");
		Check(saved.find("Forced=host_try") != std::string::npos, "overlay-forced edit still recorded on host");
	}

	// Directive-free file save matches Save() byte-for-byte.
	{
		INIClass plain;
		Load_Text(plain, "[A]\r\nX=1\r\n");
		Check(Save_Host(plain) == Save_Plain(plain), "directive-free host save is byte-identical");
	}

	// Case-alias cycle stops cleanly.
	VirtualFiles.clear();
	VirtualReads = 0;
	VirtualFiles["sub/a.ini"] = "[$Include]\r\n0=SUB\\A.INI\r\n[Cycle]\r\nOk=yes\r\n";
	{
		INIClass cyc;
		Load_Text(cyc, "[$Include]\r\n0=Sub/a.ini\r\n");
		Check(cyc.Get_String("Cycle", "Ok") == "yes" && VirtualReads == 1, "case-alias cycle stops after single read");
	}

	// Acyclic diamond reads shared child twice and counts both against budget.
	VirtualFiles.clear();
	VirtualReads = 0;
	VirtualFiles["b.ini"] = "[$Include]\r\n0=d.ini\r\n";
	VirtualFiles["c.ini"] = "[$Include]\r\n0=d.ini\r\n";
	VirtualFiles["d.ini"] = "[Diamond]\r\nHit=yes\r\n";
	{
		INIClass dm;
		Load_Text(dm, "[$Include]\r\n0=b.ini\r\n1=c.ini\r\n");
		Check(dm.Get_String("Diamond", "Hit") == "yes" && VirtualReads == 4, "acyclic diamond reads shared child twice");
	}

	// Exact depth 32 vs 33.
	VirtualFiles.clear();
	VirtualReads = 0;
	for (int i = 0; i < 34; ++i) {
		std::string name = "d" + std::to_string(i) + ".ini";
		std::string next = "d" + std::to_string(i + 1) + ".ini";
		VirtualFiles[name] = (i < 33) ? ("[$Include]\r\n0=" + next + "\r\n[Depth]\r\nAt" + std::to_string(i) + "=1\r\n") : "[Depth]\r\nAt33=1\r\n";
	}
	{
		INIClass deep;
		Load_Text(deep, "[$Include]\r\n0=d0.ini\r\n");
		Check(deep.Is_Present("Depth", "At31") && !deep.Is_Present("Depth", "At32"), "depth limit stops exactly at 32 child levels");
	}

	// Exact load limit 256 vs 257.
	VirtualFiles.clear();
	VirtualReads = 0;
	std::string root = "[$Include]\r\n";
	for (int i = 0; i < 260; ++i) {
		std::string name = "f" + std::to_string(i) + ".ini";
		VirtualFiles[name] = "[Loads]\r\nK" + std::to_string(i) + "=1\r\n";
		root += std::to_string(i) + "=" + name + "\r\n";
	}
	{
		INIClass many;
		Load_Text(many, root.c_str());
		Check(VirtualReads == IniCompose::MAX_LOADS && many.Is_Present("Loads", "K255") && !many.Is_Present("Loads", "K256"), "load limit stops at exactly 256 child loads");
	}

	// Load_Map_INI_Header preserves FileClass::File_Name() provenance so top-level self-include stops at depth 0.
	{
		class TestMemFile final : public FileClass {
			public:
				TestMemFile(char const * name, std::string data) : Name(name), Data(std::move(data)) {}
				char const * File_Name(void) const override { return Name.c_str(); }
				char const * Set_Name(char const * filename) override { Name = filename != nullptr ? filename : ""; return Name.c_str(); }
				int Create(void) override { return 0; }
				int Delete(void) override { return 0; }
				bool Is_Available(int) override { return true; }
				bool Is_Open(void) const override { return Opened; }
				int Open(char const * filename, int rights) override { Set_Name(filename); return Open(rights); }
				int Open(int) override { Opened = true; Pos = 0; return 1; }
				int Read(void * buffer, int len) override {
					if (!Opened || len <= 0 || Pos >= Data.size()) return 0;
					std::size_t const n = std::min<std::size_t>(static_cast<std::size_t>(len), Data.size() - Pos);
					std::memcpy(buffer, Data.data() + Pos, n);
					Pos += n;
					return static_cast<int>(n);
				}
				int Seek(int pos, int dir) override {
					long long next = pos;
					if (dir == SEEK_CUR) next += static_cast<long long>(Pos);
					else if (dir == SEEK_END) next += static_cast<long long>(Data.size());
					Pos = static_cast<std::size_t>(std::clamp<long long>(next, 0, static_cast<long long>(Data.size())));
					return static_cast<int>(Pos);
				}
				int Size(void) override { return static_cast<int>(Data.size()); }
				int Write(void const *, int) override { return 0; }
				void Close(void) override { Opened = false; }
				void Error(int, int, char const *) override {}
			private:
				std::string Name;
				std::string Data;
				std::size_t Pos = 0;
				bool Opened = false;
		};

		VirtualFiles.clear();
		VirtualReads = 0;
		VirtualFiles["self.mpr"] = "[FromInclude]\r\nShouldNotLoad=1\r\n";
		TestMemFile map_file("SELF.MPR",
			"[$Include]\r\n"
			"0=self.mpr\r\n"
			"[Basic]\r\n"
			"Name=Self Map\r\n"
			"[IsoMapPack5]\r\n"
			"1=BULKDATA\r\n"
			"[Digest]\r\n"
			"1=ABC123\r\n");
		INIClass hdr;
		bool const ok = Load_Map_INI_Header(map_file, hdr, false);
		Check(ok && VirtualReads == 0 && !hdr.Is_Present("FromInclude")
			&& hdr.Get_String("Basic", "Name") == "Self Map"
			&& !hdr.Is_Present("IsoMapPack5")
			&& hdr.Get_String("Digest", "1") == "ABC123",
			"Load_Map_INI_Header preserves top-level filename provenance and blocks self-include at depth 0");
	}

	INIClass::Set_Include_Reader(nullptr);
	std::printf("\n%s (%d failures)\n", Failures == 0 ? "PASSED" : "FAILED", Failures);
	return(Failures == 0 ? 0 : 1);
}
