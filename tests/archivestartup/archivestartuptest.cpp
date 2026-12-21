#include "archivestartup.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int g_failures = 0;

void Check(bool condition, char const * message)
{
	if (!condition) {
		std::fprintf(stderr, "FAIL: %s\n", message);
		++g_failures;
	}
}

std::string Read_File(char const * rel_path)
{
	std::string const full = std::string(OPENTS_SOURCE_DIR) + "/" + rel_path;
	std::ifstream file(full, std::ios::binary);
	if (!file) {
		std::fprintf(stderr, "FAIL: could not open %s\n", full.c_str());
		++g_failures;
		return(std::string());
	}
	std::ostringstream ss;
	ss << file.rdbuf();
	return(ss.str());
}

void Test_Policy_Matrix(void)
{
	ArchiveStartup::ArchiveRole const roles[] = {
		ArchiveStartup::ArchiveRole::BootstrapCache,
		ArchiveStartup::ArchiveRole::LocalData,
		ArchiveStartup::ArchiveRole::GameRoot,
		ArchiveStartup::ArchiveRole::ConquerCore,
		ArchiveStartup::ArchiveRole::SoundsBase,
		ArchiveStartup::ArchiveRole::SoundsExpansion,
		ArchiveStartup::ArchiveRole::ScoresBase,
		ArchiveStartup::ArchiveRole::MoviesBase,
		ArchiveStartup::ArchiveRole::OptionalFamily
	};

	for (auto role : roles) {
		Check(ArchiveStartup::Evaluate(role, ArchiveStartup::ArchivePresence::PresentCorrupt, true, true) == ArchiveStartup::Decision::FailCorruptArchive,
			"corrupt archive always fails even with replacements");
		Check(ArchiveStartup::Evaluate(role, ArchiveStartup::ArchivePresence::PresentCorrupt, false, false) == ArchiveStartup::Decision::FailCorruptArchive,
			"corrupt archive always fails even when audio is inactive");
		Check(ArchiveStartup::Evaluate(role, ArchiveStartup::ArchivePresence::PresentValid, false, true) == ArchiveStartup::Decision::Allow,
			"valid present archive always allowed");
	}

	// Missing sentinel-gated core archives.
	Check(ArchiveStartup::Evaluate(ArchiveStartup::ArchiveRole::BootstrapCache, ArchiveStartup::ArchivePresence::Missing, false) == ArchiveStartup::Decision::FailMissingRequiredResource, "missing CACHE.MIX without palettes fails");
	Check(ArchiveStartup::Evaluate(ArchiveStartup::ArchiveRole::BootstrapCache, ArchiveStartup::ArchivePresence::Missing, true) == ArchiveStartup::Decision::Allow, "missing CACHE.MIX with loose palettes allowed");
	Check(ArchiveStartup::Evaluate(ArchiveStartup::ArchiveRole::ConquerCore, ArchiveStartup::ArchivePresence::Missing, false) == ArchiveStartup::Decision::FailMissingRequiredResource, "missing CONQUER.MIX without sentinels fails");
	Check(ArchiveStartup::Evaluate(ArchiveStartup::ArchiveRole::ConquerCore, ArchiveStartup::ArchivePresence::Missing, true) == ArchiveStartup::Decision::Allow, "missing CONQUER.MIX with loose sentinels allowed");

	// Sound archives respect audio_active.
	Check(ArchiveStartup::Evaluate(ArchiveStartup::ArchiveRole::SoundsBase, ArchiveStartup::ArchivePresence::Missing, false, true) == ArchiveStartup::Decision::FailMissingRequiredResource, "missing SOUNDS.MIX fails when audio active without sentinel");
	Check(ArchiveStartup::Evaluate(ArchiveStartup::ArchiveRole::SoundsBase, ArchiveStartup::ArchivePresence::Missing, true, true) == ArchiveStartup::Decision::Allow, "missing SOUNDS.MIX allowed with SOUND.INI sentinel");
	Check(ArchiveStartup::Evaluate(ArchiveStartup::ArchiveRole::SoundsBase, ArchiveStartup::ArchivePresence::Missing, false, false) == ArchiveStartup::Decision::Allow, "missing SOUNDS.MIX allowed when audio inactive");
	Check(ArchiveStartup::Evaluate(ArchiveStartup::ArchiveRole::SoundsExpansion, ArchiveStartup::ArchivePresence::Missing, false, true) == ArchiveStartup::Decision::FailMissingRequiredResource, "missing SOUNDS01.MIX fails when audio active without sentinel");
	Check(ArchiveStartup::Evaluate(ArchiveStartup::ArchiveRole::SoundsExpansion, ArchiveStartup::ArchivePresence::Missing, false, false) == ArchiveStartup::Decision::Allow, "missing SOUNDS01.MIX allowed when audio inactive");

	// Optional families, scores, and movies allow missing without sentinels.
	Check(ArchiveStartup::Evaluate(ArchiveStartup::ArchiveRole::ScoresBase, ArchiveStartup::ArchivePresence::Missing, false, true) == ArchiveStartup::Decision::Allow, "missing SCORES.MIX allowed");
	Check(ArchiveStartup::Evaluate(ArchiveStartup::ArchiveRole::MoviesBase, ArchiveStartup::ArchivePresence::Missing, false, true) == ArchiveStartup::Decision::Allow, "missing MOVIES*.MIX allowed");
	Check(ArchiveStartup::Evaluate(ArchiveStartup::ArchiveRole::OptionalFamily, ArchiveStartup::ArchivePresence::Missing, false, true) == ArchiveStartup::Decision::Allow, "missing optional family allowed");
}

void Test_Source_Contracts(void)
{
	std::string const init_cpp = Read_File("code/init.cpp");
	Check(init_cpp.find("ArchiveStartup::ArchiveRole::BootstrapCache") != std::string::npos, "init.cpp evaluates CACHE.MIX policy");
	Check(init_cpp.find("ArchiveStartup::ArchiveRole::ConquerCore") != std::string::npos, "init.cpp evaluates CONQUER.MIX policy");
	Check(init_cpp.find("ArchiveStartup::ArchiveRole::SoundsBase") != std::string::npos, "init.cpp evaluates SOUNDS.MIX policy");
	Check(init_cpp.find("ArchiveStartup::ArchiveRole::SoundsExpansion") != std::string::npos, "init.cpp evaluates SOUNDS01.MIX policy");
	Check(init_cpp.find("ArchiveStartup::ArchiveRole::ScoresBase") != std::string::npos, "init.cpp evaluates SCORES.MIX policy");
	Check(init_cpp.find("ArchiveStartup::ArchiveRole::MoviesBase") != std::string::npos, "init.cpp evaluates MOVIES*.MIX policy");
	Check(init_cpp.find("corrupt or uncacheable archive CACHE.MIX") != std::string::npos, "init.cpp reports corrupt CACHE.MIX clearly");
	Check(init_cpp.find("corrupt or uncacheable archive CONQUER.MIX") != std::string::npos, "init.cpp reports corrupt CONQUER.MIX clearly");
}

}

int main(void)
{
	Test_Policy_Matrix();
	Test_Source_Contracts();
	if (g_failures > 0) {
		std::fprintf(stderr, "ArchiveStartupTest FAILED (%d failures)\n", g_failures);
		return(EXIT_FAILURE);
	}
	std::printf("ArchiveStartupTest PASSED\n");
	return(EXIT_SUCCESS);
}
