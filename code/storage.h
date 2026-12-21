/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "multitibstorage.h"
#include "savestamps.h"

#include <vector>


class StorageClass
{
	public:
		StorageClass(void);
		~StorageClass(void) {};

		int Get_Total_Value(void) const;
		int Get_Total_Amount(void) const;
		int Get_Amount(int slot) const;
		int Increase_Amount(int amount, int slot);
		int Decrease_Amount(int amount, int slot);
		int First_Used_Slot(void) const;

		StorageClass operator+(StorageClass &that) const;
		StorageClass operator+=(StorageClass &that);
		StorageClass operator-(StorageClass &that) const;
		StorageClass operator-=(StorageClass &that);

		// Carries the stored amounts to or from a save game.
		template<typename S>
		void Serialize(S & stream)
		{
			stream.Serialize(Store.Builtin);
			if (stream.Version() >= SaveStamps::Storage_And_Harvester_Refinery) {
				int extra_count = static_cast<int>(Store.Extra.size());
				stream.Serialize(extra_count);
				if (stream.Is_Loading()) {
					if (!MultiTibStorage::Extra_Count_Valid(extra_count)) {
						stream.Fail();
						return;
					}
					Store.Extra.assign(static_cast<size_t>(extra_count), 0);
				}
				for (int i = 0; i < extra_count; ++i) {
					stream.Serialize(Store.Extra[static_cast<size_t>(i)]);
				}
			} else if (stream.Is_Loading()) {
				Store.Extra.clear();
			}
		}

	private:
		MultiTibStorage::SlotStore Store;
};
