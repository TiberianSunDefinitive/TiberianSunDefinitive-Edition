/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "storage.h"

#include "tiberium.h"
#include "vector.h"


StorageClass::StorageClass(void)
{
	Store.Reset();
}


int StorageClass::Get_Total_Value(void) const
{
	return(Store.Get_Total_Value(Tiberiums.Count(), [](int i) {
		return(Tiberiums[i] != NULL ? Tiberiums[i]->CreditValue : 0);
	}));
}


int StorageClass::Get_Total_Amount(void) const
{
	return(Store.Get_Total_Amount());
}


int StorageClass::Get_Amount(int slot) const
{
	return(Store.Get_Amount(slot));
}


int StorageClass::Increase_Amount(int by, int slot)
{
	return(Store.Increase_Amount(by, slot));
}


int StorageClass::Decrease_Amount(int by, int slot)
{
	return(Store.Decrease_Amount(by, slot));
}


StorageClass StorageClass::operator+(StorageClass &that) const
{
	StorageClass tmp;
	tmp.Store = Store.Add(that.Store);
	return(tmp);
}


StorageClass StorageClass::operator+=(StorageClass &that)
{
	Store.Add_In_Place(that.Store);
	return(*this);
}


StorageClass StorageClass::operator-(StorageClass &that) const
{
	StorageClass tmp;
	tmp.Store = Store.Sub(that.Store);
	return(tmp);
}


StorageClass StorageClass::operator-=(StorageClass &that)
{
	Store.Sub_In_Place(that.Store);
	return(*this);
}


int StorageClass::First_Used_Slot(void) const
{
	return(Store.First_Used_Slot());
}
