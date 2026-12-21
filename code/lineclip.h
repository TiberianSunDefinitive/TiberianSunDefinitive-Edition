#pragma once

#include <cmath>

namespace LineClip {

inline constexpr int CODE_INSIDE = 0;
inline constexpr int CODE_LEFT = 1;
inline constexpr int CODE_RIGHT = 2;
inline constexpr int CODE_BOTTOM = 4;
inline constexpr int CODE_TOP = 8;
inline constexpr int MAX_CLIP_ITERATIONS = 16;

inline int Compute_Outcode(double x, double y, int rx, int ry, int rw, int rh)
{
	int code = CODE_INSIDE;
	double const right = static_cast<double>(rx) + static_cast<double>(rw);
	double const bottom = static_cast<double>(ry) + static_cast<double>(rh);
	if (x >= right) {
		code |= CODE_RIGHT;
	} else if (x < static_cast<double>(rx)) {
		code |= CODE_LEFT;
	}
	if (y >= bottom) {
		code |= CODE_BOTTOM;
	} else if (y < static_cast<double>(ry)) {
		code |= CODE_TOP;
	}
	return code;
}

inline bool Clip_Line_To_Rect(int & p1x, int & p1y, int & p2x, int & p2y, int rx, int ry, int rw, int rh)
{
	if (rw <= 0 || rh <= 0) {
		return false;
	}

	double x0 = static_cast<double>(p1x);
	double y0 = static_cast<double>(p1y);
	double x1 = static_cast<double>(p2x);
	double y1 = static_cast<double>(p2y);
	double const dx = x1 - x0;
	double const dy = y1 - y0;
	double const slope_y = (dy != 0.0) ? (dx / dy) : 0.0;
	double const slope_x = (dx != 0.0) ? (dy / dx) : 0.0;

	double const min_x = static_cast<double>(rx);
	double const min_y = static_cast<double>(ry);
	double const max_x = static_cast<double>(rx + rw - 1);
	double const max_y = static_cast<double>(ry + rh - 1);

	for (int iter = 0; iter < MAX_CLIP_ITERATIONS; ++iter) {
		if (!std::isfinite(x0) || !std::isfinite(y0) || !std::isfinite(x1) || !std::isfinite(y1)) {
			return false;
		}
		int const outcode0 = Compute_Outcode(x0, y0, rx, ry, rw, rh);
		int const outcode1 = Compute_Outcode(x1, y1, rx, ry, rw, rh);
		if ((outcode0 | outcode1) == CODE_INSIDE) {
			p1x = static_cast<int>(x0);
			p1y = static_cast<int>(y0);
			p2x = static_cast<int>(x1);
			p2y = static_cast<int>(y1);
			return true;
		}
		if ((outcode0 & outcode1) != 0) {
			return false;
		}

		int const outcode_out = (outcode0 != CODE_INSIDE) ? outcode0 : outcode1;
		double x = 0.0;
		double y = 0.0;
		if (outcode_out & CODE_TOP) {
			if (dy == 0.0) {
				return false;
			}
			x = (min_y - y0) * slope_y + x0;
			y = min_y;
		} else if (outcode_out & CODE_BOTTOM) {
			if (dy == 0.0) {
				return false;
			}
			x = (max_y - y0) * slope_y + x0;
			y = max_y;
		} else if (outcode_out & CODE_RIGHT) {
			if (dx == 0.0) {
				return false;
			}
			y = (max_x - x0) * slope_x + y0;
			x = max_x;
		} else if (outcode_out & CODE_LEFT) {
			if (dx == 0.0) {
				return false;
			}
			y = (min_x - x0) * slope_x + y0;
			x = min_x;
		} else {
			return false;
		}

		if (outcode_out == outcode0) {
			x0 = x;
			y0 = y;
		} else {
			x1 = x;
			y1 = y;
		}
	}
	return false;
}

}
