#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace RunIdentity {

inline constexpr size_t HEX_LENGTH = 32;

struct Id {
	uint64_t High = 0;
	uint64_t Low = 0;

	constexpr bool Is_Valid(void) const
	{
		return(High != 0 || Low != 0);
	}

	constexpr bool operator==(Id const &) const = default;
};

inline std::string Format(Id const & id)
{
	if (!id.Is_Valid()) {
		return(std::string());
	}
	char buf[HEX_LENGTH + 1];
	std::snprintf(buf, sizeof(buf), "%016llX%016llX",
		static_cast<unsigned long long>(id.High),
		static_cast<unsigned long long>(id.Low));
	return(std::string(buf, HEX_LENGTH));
}

inline int Hex_Nibble(char ch)
{
	if (ch >= '0' && ch <= '9') {
		return(ch - '0');
	}
	if (ch >= 'A' && ch <= 'F') {
		return(10 + (ch - 'A'));
	}
	if (ch >= 'a' && ch <= 'f') {
		return(10 + (ch - 'a'));
	}
	return(-1);
}

inline bool Parse(char const * raw, Id & out)
{
	out = Id{};
	if (raw == nullptr || std::strlen(raw) != HEX_LENGTH) {
		return(false);
	}
	uint64_t high = 0;
	uint64_t low = 0;
	for (size_t i = 0; i < 16; ++i) {
		int const hi = Hex_Nibble(raw[i]);
		int const lo = Hex_Nibble(raw[i + 16]);
		if (hi < 0 || lo < 0) {
			return(false);
		}
		high = (high << 4) | static_cast<uint64_t>(hi);
		low = (low << 4) | static_cast<uint64_t>(lo);
	}
	Id const parsed{high, low};
	if (!parsed.Is_Valid()) {
		return(false);
	}
	out = parsed;
	return(true);
}

enum class ParseState : uint8_t {
	Missing,
	Valid,
	Malformed,
};

inline ParseState Classify(bool present, char const * raw, Id & out)
{
	out = Id{};
	if (!present || raw == nullptr || raw[0] == '\0') {
		return(ParseState::Missing);
	}
	if (Parse(raw, out)) {
		return(ParseState::Valid);
	}
	return(ParseState::Malformed);
}

enum class LoadContext : uint8_t {
	MainMenu,
	InGame,
	Multiplayer,
};

enum class Decision : uint8_t {
	AllowRestoreSaveId,
	AllowStartFreshId,
	RejectMismatch,
	RejectMissingInGame,
	RejectMalformed,
};

inline Decision Evaluate_Load(
	LoadContext ctx,
	Id const & active_run,
	ParseState save_state,
	Id const & save_id)
{
	if (save_state == ParseState::Malformed) {
		return(Decision::RejectMalformed);
	}
	if (ctx == LoadContext::Multiplayer || ctx == LoadContext::MainMenu) {
		return(save_state == ParseState::Valid ? Decision::AllowRestoreSaveId : Decision::AllowStartFreshId);
	}
	if (save_state == ParseState::Missing) {
		return(Decision::RejectMissingInGame);
	}
	if (!active_run.Is_Valid() || !(save_id == active_run)) {
		return(Decision::RejectMismatch);
	}
	return(Decision::AllowRestoreSaveId);
}

inline constexpr bool Is_Allowed(Decision decision)
{
	return(decision == Decision::AllowRestoreSaveId || decision == Decision::AllowStartFreshId);
}

inline Id Next_Run_Id(Id const & current, Decision decision, Id const & save_id, Id const & fresh_generated)
{
	if (decision == Decision::AllowRestoreSaveId) {
		return(save_id);
	}
	if (decision == Decision::AllowStartFreshId) {
		return(fresh_generated);
	}
	return(current);
}

inline uint64_t SplitMix64(uint64_t & state)
{
	uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
	z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
	z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
	return(z ^ (z >> 31));
}

inline Id Generate_Id(uint64_t entropy_a, uint64_t entropy_b)
{
	uint64_t state_a = entropy_a ^ 0xA0761D6478BD642FULL;
	uint64_t state_b = entropy_b ^ 0xE7037ED1A0B428DBULL;
	uint64_t high = SplitMix64(state_a) ^ SplitMix64(state_b);
	uint64_t low = SplitMix64(state_b) ^ SplitMix64(state_a);
	if (high == 0 && low == 0) {
		low = 1;
	}
	return(Id{high, low});
}

}
