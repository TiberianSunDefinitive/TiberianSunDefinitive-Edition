#pragma once

#include <algorithm>

namespace BlastHeight {

inline int Direct_Building_Distance(
	int blast_z,
	int building_base_z,
	int building_height_leptons,
	int level_lepton_h)
{
	int const min_span = (level_lepton_h > 0) ? (2 * level_lepton_h) : 0;
	int const span_z = std::max(min_span, building_height_leptons);
	int const top_z = building_base_z + span_z;

	int dz = 0;
	if (blast_z < building_base_z) {
		dz = building_base_z - blast_z;
	} else if (blast_z > top_z) {
		dz = blast_z - top_z;
	}
	return (dz < level_lepton_h) ? 0 : dz;
}

}
