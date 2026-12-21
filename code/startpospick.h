#pragma once

#include <algorithm>
#include <limits>
#include <optional>
#include <vector>

// Pure bounded farthest-distance random start picker for opt-in RankedRandomStartPositions (#269).
namespace StartPosPick {

inline constexpr int DEFAULT_CANDIDATES_PER_START = 20;
inline constexpr int DEFAULT_MAX_FAILED_ATTEMPTS = 20;

struct Point {
	int X = 0;
	int Y = 0;

	bool operator==(Point const &) const = default;
};

struct AxisRange {
	int Min = 0;
	int Max = 0;

	bool operator==(AxisRange const &) const = default;
};

inline AxisRange Safe_Axis_Range(int origin, int extent, int margin)
{
	if (extent > 2 * margin) {
		return(AxisRange{origin + margin, origin + extent - margin});
	}
	return(AxisRange{origin, origin + std::max(0, extent - 1)});
}

template<class DistFn>
inline int Min_Distance_To_Existing(Point const & candidate, std::vector<Point> const & existing, DistFn && dist_fn)
{
	if (existing.empty()) {
		return(std::numeric_limits<int>::max());
	}
	int min_dist = std::numeric_limits<int>::max();
	for (Point const & pt : existing) {
		int const d = dist_fn(candidate, pt);
		if (d < min_dist) {
			min_dist = d;
		}
	}
	return(min_dist);
}

template<class SampleCandidateFn, class DistFn>
inline int Select_Extra_Starts(
	std::vector<Point> & waypts,
	int & usable,
	int wanted,
	std::vector<Point> const & taken,
	SampleCandidateFn && sample_fn,
	DistFn && dist_fn,
	int candidates_per_start = DEFAULT_CANDIDATES_PER_START,
	int max_failed_attempts = DEFAULT_MAX_FAILED_ATTEMPTS)
{
	if (usable >= wanted || candidates_per_start <= 0 || max_failed_attempts <= 0) {
		return(0);
	}

	int added = 0;
	int consecutive_failures = 0;
	while (usable < wanted && consecutive_failures < max_failed_attempts) {
		bool has_best = false;
		Point best{};
		int best_gap = -1;

		for (int pick = 0; pick < candidates_per_start && consecutive_failures < max_failed_attempts; ++pick) {
			std::optional<Point> const candidate = sample_fn();
			if (!candidate.has_value()) {
				++consecutive_failures;
				continue;
			}
			consecutive_failures = 0;

			int gap = Min_Distance_To_Existing(*candidate, taken, dist_fn);
			if (!waypts.empty()) {
				int const waypt_gap = Min_Distance_To_Existing(*candidate, waypts, dist_fn);
				if (waypt_gap < gap) {
					gap = waypt_gap;
				}
			}
			// Strict '>' preserves deterministic first-candidate tie-breaking.
			if (!has_best || gap > best_gap) {
				has_best = true;
				best = *candidate;
				best_gap = gap;
			}
		}

		if (has_best) {
			waypts.push_back(best);
			++usable;
			++added;
		}
	}
	return(added);
}

}
