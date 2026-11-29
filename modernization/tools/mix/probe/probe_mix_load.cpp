// Proves, with the engine's own file classes (ccfile.cpp, cdfile.cpp, mixfile.cpp), that a name with backslashes is found
// in a mounted project archive and that the bytes read through CCFileClass equal the source file.
//   probe.exe <data dir> <source root> <name-list file>      (a name per line, e.g. Speech\EVA\X.wav; the source is <source root>\<name>)
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include "always.h"
#include "ccfile.h"
#include "mixfile.h"
#include "_mixfile.h"
#include "_pk.h"
#include "cdfile.h"
#include "gamedirs.h"
#include "pk.h"
#include "ramfile.h"
#include "ini.h"
extern char const Keys[];

static std::vector<unsigned char> slurp(const std::string &p) {
	std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); std::string d = s.str();
	return std::vector<unsigned char>(d.begin(), d.end());
}
int main(int argc, char **argv) {
	if (argc < 4) return 2;
	SetCurrentDirectoryA(argv[1]);
	{ RAMFileClass kf((void *)Keys, (int)strlen((char *)Keys)); INIClass kini; kini.Load(kf); FastKey = kini.Get_PKey(true); }   // Init_Keys, for the encrypted stock archives
	// The archives are mounted the way init.cpp mounts them: SUNFIRST.MIX (cached) ahead of PATCH.MIX, then PCACHE (cached),
	// EXPAND99..97 from the data folder, then the stock archives that hold names the project files override.
	const char *names[] = {"SUNFIRST.MIX", "PATCH.MIX", "PCACHE.MIX", "EXPAND99.MIX", "EXPAND98.MIX", "EXPAND97.MIX", "EXPAND01.MIX", "MAPS02.MIX", "WDT.MIX"};
	for (const char *n : names) {
		if (CDFileClass(n).Is_Available()) {
			MFCD *m = new MFCD(n, &FastKey);
			if (!strcmp(n, "SUNFIRST.MIX") || !strcmp(n, "PCACHE.MIX")) m->Cache();
			std::printf("mounted %s\n", n);
		}
		else std::printf("NOT AVAILABLE %s\n", n);
	}
	std::ifstream list(argv[3]); std::string name, srcpath; int ok = 0, bad = 0, missing = 0;
	while (std::getline(list, name)) {
		if (name.empty()) continue; { size_t t = name.find('	'); srcpath = name.substr(t + 1); name = name.substr(0, t); }
		if (!name.empty() && name.back() == '\r') name.pop_back();
		CCFileClass f(name.c_str());
		if (!f.Is_Available()) { missing++; if (missing < 10) std::printf("MISSING %s\n", name.c_str()); continue; }
		int size = f.Size();
		std::vector<unsigned char> got((size_t)size);
		if (!f.Open(FileClass::READ) || f.Read(got.data(), size) != size) { bad++; std::printf("READ FAILED %s\n", name.c_str()); continue; }
		f.Close();
		std::string src = srcpath;
		std::vector<unsigned char> want = slurp(src);
		if (want == got) ok++; else { bad++; if (bad < 10) std::printf("DIFFERENT %s (%d vs %zu)\n", name.c_str(), size, want.size()); }
	}
	std::printf("names found and equal to the source: %d, different or unreadable: %d, missing: %d\n", ok, bad, missing);
	return (bad || missing) ? 1 : 0;
}
// Stand-ins for engine hooks the archive classes call (no effect on lookup or reads).
#include "rndstraw.h"
RandomStraw CryptRandom;
void Call_Back(void) {}
void Tc32_On_Shp_Retrieved(char const *, void const *) {}
#include "random.h"
void Sync_Record_Random_Impl(Random2Class const &, int, int, int, bool, void const *) {}
