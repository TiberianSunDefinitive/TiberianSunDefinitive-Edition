#pragma once

#include <cmath>

namespace ClickSlip {

inline int Threshold_Px(unsigned dpi)
{
	unsigned const effective = dpi == 0 ? 96u : dpi;
	return(static_cast<int>(std::lround(12.0 * (static_cast<double>(effective) / 96.0))));
}

inline int Dist_Sq(int x0, int y0, int x1, int y1)
{
	long long const dx = static_cast<long long>(x1) - static_cast<long long>(x0);
	long long const dy = static_cast<long long>(y1) - static_cast<long long>(y0);
	long long const d2 = dx * dx + dy * dy;
	return(d2 > 2147483647LL ? 2147483647 : static_cast<int>(d2));
}

inline bool Should_Cancel_Band(int max_dist_sq, unsigned dpi, bool band_holds_unit)
{
	if (band_holds_unit) {
		return(false);
	}
	long long const limit = Threshold_Px(dpi);
	return(static_cast<long long>(max_dist_sq) < limit * limit);
}

}
