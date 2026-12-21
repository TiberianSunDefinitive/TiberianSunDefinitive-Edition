#pragma once

#include <algorithm>
#include <vector>

namespace MultiTibStorage {

inline constexpr int BUILTIN_SLOTS = 4;
inline constexpr int MAX_SLOTS = 256;

inline constexpr bool Extra_Count_Valid(int count)
{
	return(count >= 0 && count <= (MAX_SLOTS - BUILTIN_SLOTS));
}

struct SlotStore {
	int Builtin[BUILTIN_SLOTS] = {0, 0, 0, 0};
	std::vector<int> Extra;

	void Reset(void)
	{
		for (int i = 0; i < BUILTIN_SLOTS; ++i) {
			Builtin[i] = 0;
		}
		Extra.clear();
	}

	int Slot_Count(void) const
	{
		return(BUILTIN_SLOTS + static_cast<int>(Extra.size()));
	}

	void Trim_Extra(void)
	{
		while (!Extra.empty() && Extra.back() == 0) {
			Extra.pop_back();
		}
	}

	int Get_Amount(int slot) const
	{
		if (slot < 0 || slot >= Slot_Count()) {
			return(0);
		}
		if (slot < BUILTIN_SLOTS) {
			return(Builtin[slot]);
		}
		return(Extra[static_cast<size_t>(slot - BUILTIN_SLOTS)]);
	}

	int Increase_Amount(int by, int slot)
	{
		if (slot < 0 || slot >= MAX_SLOTS) {
			return(0);
		}
		if (slot < BUILTIN_SLOTS) {
			Builtin[slot] += by;
			return(Builtin[slot]);
		}
		size_t const extra_idx = static_cast<size_t>(slot - BUILTIN_SLOTS);
		if (extra_idx >= Extra.size()) {
			if (by == 0) {
				return(0);
			}
			Extra.resize(extra_idx + 1, 0);
		}
		Extra[extra_idx] += by;
		int const result = Extra[extra_idx];
		Trim_Extra();
		return(result);
	}

	int Decrease_Amount(int by, int slot)
	{
		if (slot < 0 || slot >= MAX_SLOTS || slot >= Slot_Count()) {
			return(0);
		}
		int & cur = (slot < BUILTIN_SLOTS) ? Builtin[slot] : Extra[static_cast<size_t>(slot - BUILTIN_SLOTS)];
		int const amount = (cur < by) ? cur : by;
		cur -= amount;
		if (slot >= BUILTIN_SLOTS) {
			Trim_Extra();
		}
		return(amount);
	}

	int Get_Total_Amount(void) const
	{
		int total = 0;
		for (int i = 0; i < BUILTIN_SLOTS; ++i) {
			total += Builtin[i];
		}
		for (int val : Extra) {
			total += val;
		}
		return(total);
	}

	template<typename ValueFn>
	int Get_Total_Value(int type_count, ValueFn && credit_value_for_slot) const
	{
		int value = 0;
		int const limit = std::min(Slot_Count(), type_count);
		for (int i = 0; i < limit; ++i) {
			int const amt = Get_Amount(i);
			if (amt > 0) {
				value += amt * credit_value_for_slot(i);
			}
		}
		return(value);
	}

	int First_Used_Slot(void) const
	{
		int const count = Slot_Count();
		for (int i = 0; i < count; ++i) {
			if (Get_Amount(i) > 0) {
				return(i);
			}
		}
		return(-1);
	}

	SlotStore Add(SlotStore const & rhs) const
	{
		SlotStore tmp;
		for (int i = 0; i < BUILTIN_SLOTS; ++i) {
			tmp.Builtin[i] = Builtin[i] + rhs.Builtin[i];
		}
		size_t const max_extra = std::max(Extra.size(), rhs.Extra.size());
		if (max_extra > 0) {
			tmp.Extra.resize(max_extra, 0);
			for (size_t i = 0; i < max_extra; ++i) {
				int const a = (i < Extra.size()) ? Extra[i] : 0;
				int const b = (i < rhs.Extra.size()) ? rhs.Extra[i] : 0;
				tmp.Extra[i] = a + b;
			}
			tmp.Trim_Extra();
		}
		return(tmp);
	}

	void Add_In_Place(SlotStore const & rhs)
	{
		for (int i = 0; i < BUILTIN_SLOTS; ++i) {
			Builtin[i] += rhs.Builtin[i];
		}
		if (!rhs.Extra.empty()) {
			if (Extra.size() < rhs.Extra.size()) {
				Extra.resize(rhs.Extra.size(), 0);
			}
			for (size_t i = 0; i < rhs.Extra.size(); ++i) {
				Extra[i] += rhs.Extra[i];
			}
			Trim_Extra();
		}
	}

	SlotStore Sub(SlotStore const & rhs) const
	{
		SlotStore tmp;
		for (int i = 0; i < BUILTIN_SLOTS; ++i) {
			tmp.Builtin[i] = Builtin[i] - rhs.Builtin[i];
		}
		size_t const max_extra = std::max(Extra.size(), rhs.Extra.size());
		if (max_extra > 0) {
			tmp.Extra.resize(max_extra, 0);
			for (size_t i = 0; i < max_extra; ++i) {
				int const a = (i < Extra.size()) ? Extra[i] : 0;
				int const b = (i < rhs.Extra.size()) ? rhs.Extra[i] : 0;
				tmp.Extra[i] = a - b;
			}
			tmp.Trim_Extra();
		}
		return(tmp);
	}

	void Sub_In_Place(SlotStore const & rhs)
	{
		for (int i = 0; i < BUILTIN_SLOTS; ++i) {
			Builtin[i] -= rhs.Builtin[i];
		}
		if (!rhs.Extra.empty()) {
			if (Extra.size() < rhs.Extra.size()) {
				Extra.resize(rhs.Extra.size(), 0);
			}
			for (size_t i = 0; i < rhs.Extra.size(); ++i) {
				Extra[i] -= rhs.Extra[i];
			}
			Trim_Extra();
		}
	}
};

}
