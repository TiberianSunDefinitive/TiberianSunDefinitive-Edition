#include "savedirconfig.h"

#include <cstdio>

namespace {

int failures = 0;

void Expect(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++failures;
	}
}

}

int main()
{
	using namespace SaveDirConfig;

	// Defaults when omitted/empty/whitespace
	Expect(Sanitize_Relative_Folder(nullptr).empty(), "null yields empty");
	Expect(Sanitize_Relative_Folder("").empty(), "empty yields empty");
	Expect(Sanitize_Relative_Folder("  \t  ").empty(), "whitespace yields empty");
	Expect(Effective_Folder_Name("") == "Saved Games", "empty falls back to Saved Games");

	// Valid single and nested relative subfolders
	Expect(Sanitize_Relative_Folder("MyMod Saves") == "MyMod Saves", "simple relative folder accepted");
	Expect(Sanitize_Relative_Folder("Saves/MyMod//Run1/") == "Saves\\MyMod\\Run1", "nested forward/redundant slashes normalized");
	Expect(Sanitize_Relative_Folder("  Mod\\Sub  ") == "Mod\\Sub", "trimmed nested path accepted");

	// Rejected absolute paths, traversal, dot segments, illegal chars, trailing dots/spaces
	Expect(Sanitize_Relative_Folder("C:\\Saves").empty(), "drive path rejected");
	Expect(Sanitize_Relative_Folder("\\Saves").empty(), "rooted backslash rejected");
	Expect(Sanitize_Relative_Folder("/Saves").empty(), "rooted slash rejected");
	Expect(Sanitize_Relative_Folder("\\\\server\\share").empty(), "UNC path rejected");
	Expect(Sanitize_Relative_Folder("..\\Saves").empty(), "leading parent traversal rejected");
	Expect(Sanitize_Relative_Folder("Saves\\..\\Other").empty(), "embedded parent traversal rejected");
	Expect(Sanitize_Relative_Folder(".").empty(), "dot rejected");
	Expect(Sanitize_Relative_Folder("Saves\\.\\Sub").empty(), "embedded dot rejected");
	Expect(Sanitize_Relative_Folder("Saves*1").empty(), "wildcard rejected");
	Expect(Sanitize_Relative_Folder("Saves?1").empty(), "question mark rejected");
	Expect(Sanitize_Relative_Folder("Saves:1").empty(), "colon rejected");
	Expect(Sanitize_Relative_Folder("Saves|1").empty(), "pipe rejected");
	Expect(Sanitize_Relative_Folder("Saves.").empty(), "trailing dot rejected");
	Expect(Sanitize_Relative_Folder("Saves \\Sub").empty(), "segment trailing space rejected");
	Expect(Sanitize_Relative_Folder("Bad\nName").empty(), "control char rejected");

	// Windows reserved device names rejected (including with extension)
	Expect(Sanitize_Relative_Folder("CON").empty(), "CON rejected");
	Expect(Sanitize_Relative_Folder("nul").empty(), "nul rejected");
	Expect(Sanitize_Relative_Folder("COM1").empty(), "COM1 rejected");
	Expect(Sanitize_Relative_Folder("LPT9").empty(), "LPT9 rejected");
	Expect(Sanitize_Relative_Folder("Sub\\AUX.txt").empty(), "nested AUX.txt rejected");

	// Build_Save_Directory precedence
	Expect(Build_Save_Directory("U:\\", "U:\\Profiles\\P1\\Saves", true, "ModSaves") == "U:\\ModSaves", "configured folder overrides profile");
	Expect(Build_Save_Directory("U:\\", "U:\\Profiles\\P1\\Saves", true, "") == "U:\\Profiles\\P1\\Saves", "active profile preserved when unconfigured");
	Expect(Build_Save_Directory("U:\\", "", false, "") == "U:\\Saved Games", "legacy default preserved without profile");
	Expect(Build_Save_Directory("", "Profiles\\P1\\Saves", true, "ModSaves") == "ModSaves", "empty user dir works");

	return failures == 0 ? 0 : 1;
}
