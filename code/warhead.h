/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

/* $Header: /CounterStrike/WARHEAD.H 1     3/03/97 10:26a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : WARHEAD.H                                                    *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : 05/17/96                                                     *
 *                                                                                             *
 *                  Last Update : May 17, 1996 [JLB]                                           *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "abstype.h"
#include "armorreg.h"
#include "typelist.h"
#include <optional>

#include "armor.hh"

class AnimTypeClass;
class ParticleSystemTypeClass;

/**********************************************************************
**	Each of the warhead types has specific characteristics. This structure
**	holds these characteristics.
*/
class WarheadTypeClass : public AbstractTypeClass
{
		typedef AbstractTypeClass BASECLASS;

	public:
		WarheadTypeClass(char const * ininame = NULL);
		virtual ~WarheadTypeClass(void) override;

		virtual HRESULT STDMETHODCALLTYPE GetClassID(CLSID * retval) override;

		virtual void Serialize(SaveStreamClass & stream) override;

		virtual void Detach(AbstractClass const * target, bool all = true) override;

		virtual RTTIType Fetch_RTTI(void) const override;

		virtual void Compute_CRC(CRCEngine &) const override;

		bool Read_INI(CCINIClass const & ini);

		/// Takes TiberiumFriendlyHeal from the rules given, keeping the current value if they do not set it.
		void Read_Tiberium_Friendly_Heal(CCINIClass const & ini);

		// Takes SeedTiberium from the rules given, keeping the current value if they do not set it.
		void Read_Seed_Tiberium(CCINIClass const & ini);

		// Takes GarrisonDamage from the rules given, keeping the current value if they do not set it.
		void Read_Garrison_Damage(CCINIClass const & ini);

		// Takes VisceroidChance from the rules given, keeping the current value if they do not set it.
		void Read_Visceroid_Chance(CCINIClass const & ini);

		// Takes TiberiumHealOnly from the rules given, keeping the current value if they do not set it.
		void Read_Tiberium_Heal_Only(CCINIClass const & ini);

		static WarheadTypeClass *Find_Or_Make(const char *name);
		static WarheadTypeClass *From_Name(char const * name);

		/*
		 * This is the chance, per point of damage inflicted, that the blast will crater the
		 * ground beneath it. The damage must first exceed the DeformThreshhold before the
		 * roll is made at all.
		 */
		double Deform;

		/*
		**	The warhead damage is reduced depending on the the type of armor the
		**	defender has. This table is what gives weapons their "character".
		*/
		double Modifier[ARMOR_COUNT];
		ArmorRegistry::WarheadArmorData ArmorData;
		std::optional<bool> ExplicitOrganic;

		double Armor_Modifier(ArmorType armor) const { return(ArmorRegistry::Modifier_For(ArmorData, Modifier, static_cast<int>(armor))); }
		bool Can_Force_Fire_Armor(ArmorType armor) const { return(ArmorRegistry::Allows_Force_Fire(ArmorData, static_cast<int>(armor))); }
		bool Can_Retaliate_Armor(ArmorType armor) const { return(ArmorRegistry::Allows_Retaliate(ArmorData, static_cast<int>(armor))); }
		bool Can_Passive_Acquire_Armor(ArmorType armor) const { return(ArmorRegistry::Allows_Passive_Acquire(ArmorData, static_cast<int>(armor))); }

		/*
		 * This is the fraction of the damage that reaches an infantryman who is lying prone,
		 * where one means full damage. A prone infantryman still always takes at least one
		 * point of damage, however small the fraction.
		 */
		double ProneDamage;

		/*
		 * Damage at or below this amount will never crater the ground, however lucky the
		 * Deform roll would have been.
		 */
		int DeformThreshhold;

		/*
		**	Which explosion set to use for warhead impact.
		*/
		TypeList<AnimTypeClass const *> ExplosionSet;

		/*
		**	This specifies the infantry death animation to use if the infantry dies as
		**	a result of a warhead of this type.
		*/
		int InfantryDeath;

		/*
		**	This value control how damage from this warhead type will reduce
		**	over distance. The larger the number, the less the damage is reduced
		**	the further the distance from the source of the damage.
		*/
		int SpreadFactor;

		/*
		 * This is how long, expressed in game frames, an infantryman caught by a "webby"
		 * warhead stays paralyzed and struggling.
		 */
		int WebDuration;

		/*
		 * The web duration is randomly adjusted by up to this many frames in either
		 * direction, so that a group of webbed infantry does not break free all at once.
		 */
		int WebDurationVariation;

		/*
		 * This is the radius, expressed in cells, of the area that a "webby" warhead covers
		 * with web when it detonates.
		 */
		int WebRadius;

		/*
		 * This is the percentage of its speed that a limpet drone robs from the object it
		 * attaches to (0 - 100), slowing its body and turret rotation by the same amount.
		 * A value of zero means this warhead carries no limpet at all.
		 */
		unsigned int LimpetFactor;

		/*
		 * Pointer to the particle system this warhead releases where it detonates. A "webby"
		 * warhead spawns one in every cell it webs. If NULL, then no particles are released.
		 */
		ParticleSystemTypeClass *Particle;

		/*
		**	If this warhead type can destroy walls, then this flag will be true.
		*/
		bool IsWallDestroyer;

		/*
		 * If this warhead entangles infantry in a web rather than damaging them, then this
		 * flag will be true. Everything caught within the WebRadius is paralyzed and left
		 * struggling for the duration, and takes no damage at all.
		 */
		bool IsWebby;

		/*
		**	If this warhead can destroy wooden walls, then this flag will be true.
		*/
		bool IsWoodDestroyer;

		/*
		**	Does this warhead damage tiberium?
		*/
		bool IsTiberiumDestroyer;

		/*
		**	Only effective against infantry?
		*/
		bool IsOrganic;

		/*
		 * If this warhead sets what it hits alight, then this flag will be true. A terrain
		 * object struck by it catches fire, and a building shows pieces of flame as it
		 * drops through a damage level.
		 */
		bool IsSparky;

		/*
		 * If this warhead burns rather than blasts, then this flag will be true. Fire melts
		 * the ice it lands on, but it cannot bring down a destroyable cliff, so the attack
		 * cursor will not offer one as a target.
		 */
		bool IsFire;

		/*
		 * If this warhead throws up a splash when it strikes water, then this flag will be
		 * true. Such a blast picks its animation from the splash list in the rules rather
		 * than from its own explosion set.
		 */
		bool IsConventional;

		/*
		 * If this warhead rocks the vehicles caught in the blast, then this flag will be
		 * true. Everything within three cells is tipped by the explosion, with the force
		 * scaled by the damage -- a weak enough blast rocks nothing at all.
		 */
		bool IsRocker;

		/*
		 * If this warhead lights up the terrain around the blast, then this flag will be
		 * true. The explosion drops a spotlight whose size grows with the damage.
		 */
		bool IsBright;

		/*
		 * If this warhead detonates as an electromagnetic pulse rather than as a blast, then
		 * this flag will be true. Its impact animation is also picked at random rather than
		 * chosen according to the strength of the damage.
		 */
		bool IsEMEffect;

		/*
		 * If this warhead is what the veins and the veinhole monster attack with, then this
		 * flag will be true. Such damage arrives with no source object, so a unit hurt by it
		 * retaliates against the veinhole that owns the veins it is standing in.
		 */
		bool IsVeinhole;

		/*
		 * The share of the damage this warhead would deal that it instead restores to an object
		 * Tiberium heals or cannot hurt (TechnoClass::Is_Tiberium_Friendly), whoever owns it.
		 * Zero, the default, leaves such objects taking the damage as normal.
		 */
		double TiberiumFriendlyHeal;

		/*
		 * A projectile hit counts DamageScale times its damage through prone, veterancy, house
		 * armour, armour and distance, then deals the result divided by DamageSplit; the remainder
		 * is one more point with remainder in DamageSplit odds (a synced random roll). So small fast
		 * shots average exactly one big shot, minimum damage included. Both one: whole points, as
		 * the original game. Only Explosion_Damage scales, so direct Take_Damage callers must not
		 * use a split warhead. A split above one also makes TechnoClass::Rearm_Delay and the anger
		 * in TechnoClass::Take_Damage keep their fractions by chance.
		 */
		int DamageScale;
		int DamageSplit;

		/*
		 * A detonation plants this Tiberium (SeedTiberium=) on every cell within SeedRadius of
		 * the blast that can take it, at growth stage SeedStage. TIBERIUM_NONE plants nothing.
		 */
		int SeedTiberium;
		int SeedRadius;
		int SeedStage;

		/*
		 * The share of a hit's damage on a garrisoned building that each occupant also takes,
		 * through its own armour (GarrisonDamage=, BuildingClass::Hurt_Garrison). Zero, the
		 * default, leaves occupants untouched as the original game does.
		 */
		double GarrisonDamage;

		/*
		 * The percent chance that this warhead killing an infantryman leaves a baby visceroid on its
		 * cell (VisceroidChance=). Zero, the default, never does. Read from the rules on every load,
		 * not saved.
		 */
		int VisceroidChance;

		// -1 = auto from warhead flags, 0 = disabled, 1..300 = explicit impulse scale percent.
		int Knockback;

		/*
		 * If true (TiberiumHealOnly=yes), negative-damage healing through this warhead only applies
		 * to targets that Tiberium heals (TechnoClass::Is_Tiberium_Healable). Non-Tiberium-healable
		 * infantry cannot be targeted or healed by it. Read from the rules on every load, not saved.
		 */
		bool IsTiberiumHealOnly;

		/*
		 * The least damage a close hit deals (MinDamage=). Negative, the default, uses
		 * [CombatDamage] MinDamage=.
		 */
		int MinDamage;

		/*
		 * Damage through armour and distance is scaled by the entry for the kind of object hit
		 * (InfantryModifier=, VehicleModifier=, AircraftModifier=, BuildingModifier=,
		 * TerrainModifier=). One, the default, leaves damage alone; see damagekeys.h.
		 */
		double InfantryModifier;
		double VehicleModifier;
		double AircraftModifier;
		double BuildingModifier;
		double TerrainModifier;

		/*
		 * Whether a blast hurts objects of the side that fired it and its allies
		 * (AffectsAllies=). A blast with no firing object always does.
		 */
		bool AffectsAllies;

		/*
		 * Whether a wall this warhead can already damage is destroyed outright however little
		 * damage the hit carried (WallAbsoluteDestroyer=).
		 */
		bool IsWallAbsoluteDestroyer;

		double CellSpread;
		double PercentAtMax;
		bool IsSnapToCellCenter;
		bool IsVolumetric;
		double ScorchChance;
		double ScorchPercentAtMax;
		double CraterChance;
		double CraterPercentAtMax;
		double CellAnimChance;
		double CellAnimPercentAtMax;
		TypeList<AnimTypeClass const *> CellAnim;

		// Presentation-only flash and screen-shake overrides (not saved or CRC'd).
		double CombatLightSize;
		int ShakeXlo;
		int ShakeXhi;
		int ShakeYlo;
		int ShakeYhi;

		void Read_Local_Presentation(CCINIClass const & ini);

		/// <summary>
		/// Turns damage counted DamageScale times through the armour chain into the points dealt.
		/// Consumes a synced random number when the division leaves a remainder.
		/// </summary>
		int Split_Damage(int damage) const;

		/// <summary>
		/// The modifier this warhead applies to damage dealt to the given kind of object; one
		/// for any kind the five keys do not name.
		/// </summary>
		double Kind_Modifier(RTTIType rtti) const;

};
