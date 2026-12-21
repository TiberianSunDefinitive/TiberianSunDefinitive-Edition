#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Pure geometry, clamping, and presentation-only PRNG helpers for IsElectricBolt= weapons.
namespace EBoltStyle {

constexpr int LINE_COUNT = 3;
constexpr int DEFAULT_SEGMENT_COUNT = 8;
constexpr int MIN_SEGMENT_COUNT = 1;
constexpr int MAX_SEGMENT_COUNT = 64;
constexpr int DEFAULT_LIFETIME = 17;
constexpr int MIN_LIFETIME = 0;
constexpr int MAX_LIFETIME = 60;
constexpr int DEFAULT_ITERATIONS = 1;
constexpr int MIN_ITERATIONS = 1;
constexpr int MAX_ITERATIONS = 8;
constexpr float DEFAULT_DEVIATION = 1.0f;
constexpr float MIN_DEVIATION = 0.0f;
constexpr float MAX_DEVIATION = 10.0f;

struct Rgb {
	unsigned char R = 0;
	unsigned char G = 0;
	unsigned char B = 0;

	bool operator==(Rgb const &) const = default;
};

constexpr Rgb DEFAULT_COLOR1{255, 255, 255};
constexpr Rgb DEFAULT_COLOR2{82, 81, 255};
constexpr Rgb DEFAULT_COLOR3{82, 81, 255};

struct Point3 {
	int X = 0;
	int Y = 0;
	int Z = 0;

	bool operator==(Point3 const &) const = default;
};

struct BoltParams {
	int SegmentCount = DEFAULT_SEGMENT_COUNT;
	int Lifetime = DEFAULT_LIFETIME;
	int Iterations = DEFAULT_ITERATIONS;
	float Deviation = DEFAULT_DEVIATION;
	Rgb Colors[LINE_COUNT] = {DEFAULT_COLOR1, DEFAULT_COLOR2, DEFAULT_COLOR3};
};

struct Polyline {
	Rgb Color;
	int LineIndex = 0;
	int Iteration = 0;
	std::vector<Point3> Points;
};

inline int Clamp_Segment_Count(int value)
{
	return std::clamp(value, MIN_SEGMENT_COUNT, MAX_SEGMENT_COUNT);
}

inline int Clamp_Lifetime(int value)
{
	return std::clamp(value, MIN_LIFETIME, MAX_LIFETIME);
}

inline int Clamp_Iterations(int value)
{
	return std::clamp(value, MIN_ITERATIONS, MAX_ITERATIONS);
}

inline float Clamp_Deviation(float value)
{
	if (!std::isfinite(value)) {
		return 0.0f;
	}
	return std::clamp(value, MIN_DEVIATION, MAX_DEVIATION);
}

inline bool Should_Spawn(bool is_electric_bolt, int lifetime)
{
	return is_electric_bolt && Clamp_Lifetime(lifetime) > 0;
}

inline bool Is_Expired(int age, int lifetime)
{
	return age >= Clamp_Lifetime(lifetime);
}

inline float Fade_Intensity(int age, int lifetime)
{
	int const clamped = Clamp_Lifetime(lifetime);
	if (clamped <= 0 || age >= clamped) {
		return 0.0f;
	}
	if (age <= 0) {
		return 1.0f;
	}
	return std::clamp(static_cast<float>(clamped - age) / static_cast<float>(clamped), 0.0f, 1.0f);
}

inline std::uint32_t Next_Uint32(std::uint32_t & state)
{
	if (state == 0u) {
		state = 0x9E3779B9u;
	}
	std::uint32_t x = state;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	state = x;
	return x;
}

inline float Next_Signed_Unit(std::uint32_t & state)
{
	double const unit = static_cast<double>(Next_Uint32(state) & 0xFFFFFFu) / static_cast<double>(0xFFFFFFu);
	return static_cast<float>(unit * 2.0 - 1.0);
}

inline void Subdivide(std::vector<Point3> & pts, std::size_t lo, std::size_t hi, float amp, std::uint32_t & rng)
{
	if (hi - lo <= 1) {
		return;
	}
	std::size_t const mid = lo + (hi - lo) / 2;
	double const t = static_cast<double>(mid - lo) / static_cast<double>(hi - lo);
	double mx = static_cast<double>(pts[lo].X) + (static_cast<double>(pts[hi].X) - static_cast<double>(pts[lo].X)) * t;
	double my = static_cast<double>(pts[lo].Y) + (static_cast<double>(pts[hi].Y) - static_cast<double>(pts[lo].Y)) * t;
	double mz = static_cast<double>(pts[lo].Z) + (static_cast<double>(pts[hi].Z) - static_cast<double>(pts[lo].Z)) * t;
	if (amp > 0.0f) {
		mx += static_cast<double>(Next_Signed_Unit(rng) * amp);
		my += static_cast<double>(Next_Signed_Unit(rng) * amp);
		mz += static_cast<double>(Next_Signed_Unit(rng) * amp * 0.6f);
	}
	pts[mid] = Point3{
		static_cast<int>(std::llround(mx)),
		static_cast<int>(std::llround(my)),
		static_cast<int>(std::llround(mz))
	};
	float const next_amp = amp * 0.55f;
	Subdivide(pts, lo, mid, next_amp, rng);
	Subdivide(pts, mid, hi, next_amp, rng);
}

inline std::vector<Polyline> Generate_Lines(Point3 start, Point3 end, BoltParams const & params, std::uint32_t seed)
{
	int const segments = Clamp_Segment_Count(params.SegmentCount);
	int const iterations = Clamp_Iterations(params.Iterations);
	float const deviation = Clamp_Deviation(params.Deviation);

	double const dx = static_cast<double>(end.X) - static_cast<double>(start.X);
	double const dy = static_cast<double>(end.Y) - static_cast<double>(start.Y);
	double const dz = static_cast<double>(end.Z) - static_cast<double>(start.Z);
	double const len = std::sqrt(dx * dx + dy * dy + dz * dz);
	float const base_amp = (deviation <= 0.0f || len <= 0.0)
		? 0.0f
		: std::clamp(static_cast<float>(len * 0.14), 16.0f, 320.0f) * deviation;

	std::uint32_t rng = (seed != 0u) ? seed : 0x9E3779B9u;
	std::vector<Polyline> out;
	out.reserve(static_cast<std::size_t>(iterations * LINE_COUNT));

	for (int iter = 0; iter < iterations; ++iter) {
		for (int line = 0; line < LINE_COUNT; ++line) {
			Polyline poly;
			poly.Color = params.Colors[line];
			poly.LineIndex = line;
			poly.Iteration = iter;
			poly.Points.resize(static_cast<std::size_t>(segments + 1));
			poly.Points.front() = start;
			poly.Points.back() = end;

			float const line_amp = (line == 0) ? (base_amp * 0.65f) : base_amp;
			Subdivide(poly.Points, 0, static_cast<std::size_t>(segments), line_amp, rng);
			out.push_back(std::move(poly));
		}
	}

	return out;
}

}
