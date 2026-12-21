#pragma once

namespace SpeechMounts {

struct Plan {
	bool MountNumbered = false;
	int NumberedId = 0;
	bool MountGeneric = false;
};

inline bool Is_Valid_Side(int side_index, int side_count)
{
	return side_index >= 0 && side_index < side_count;
}

inline Plan Build_Mount_Plan(
	int side_index,
	bool is_nod_side,
	bool has_own_numbered,
	bool has_generic_speech,
	bool has_fallback_numbered)
{
	if (has_own_numbered) {
		return { true, side_index + 1, has_generic_speech };
	}
	if (has_generic_speech) {
		return { false, 0, true };
	}
	if (has_fallback_numbered) {
		return { true, is_nod_side ? 2 : 1, false };
	}
	return {};
}

}
