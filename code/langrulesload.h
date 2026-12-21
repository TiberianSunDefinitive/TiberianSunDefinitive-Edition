#pragma once

namespace LangRulesLoad {

inline constexpr bool USE_DIGEST_CHECK = false;

enum class Outcome {
	Missing,
	Loaded,
	Malformed,
};

inline Outcome Evaluate_Load(bool file_available, int ini_load_result)
{
	if (!file_available) {
		return Outcome::Missing;
	}
	if (ini_load_result == 1) {
		return Outcome::Loaded;
	}
	return Outcome::Malformed;
}

inline bool Should_Apply(Outcome outcome)
{
	return outcome == Outcome::Loaded;
}

}
