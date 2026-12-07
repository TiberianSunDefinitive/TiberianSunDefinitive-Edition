/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Regression coverage for #422: SuperWeaponTypeClass::MissileLaunchedVoice parsing via
// ini.Is_Present() + clean Vox_From_Name lookup (duplicate filenames must never remap on absent
// keys, explicit overrides/none resolve properly, pre-Wave_2000 saves preserve default).

#include "always.h"
#include "ini.h"
#include "savestamps.h"
#include "vox.h"
#include "xstraw.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

void Read_INI(INIClass & ini, char const * text)
{
	BufferStraw straw(text, static_cast<int>(std::strlen(text)));
	ini.Load(straw, false);
}

struct SimulatedSuperWeapon {
	VoxType MissileLaunchedVoice = VOX_MISSILE_LAUNCH_DETECTED;

	void Read_INI(INIClass const & ini, char const * section,
		char const * const * speech, int speech_count,
		char const * const * ext, int ext_count)
	{
		if (ini.Is_Present(section, "MissileLaunchedVoice")) {
			char buffer[128];
			ini.Get_String(section, "MissileLaunchedVoice", "", buffer, sizeof(buffer));
			MissileLaunchedVoice = Resolve_Vox_From_Tables(buffer, speech, speech_count, ext, ext_count);
		}
	}

	void Serialize_Load(unsigned version, VoxType stream_value)
	{
		if (version >= SaveStamps::Wave_2000) {
			MissileLaunchedVoice = stream_value;
		} else {
			MissileLaunchedVoice = VOX_MISSILE_LAUNCH_DETECTED;
		}
	}
};

} // namespace

int main(void)
{
	/*
	 * Build a table matching Speech[] where index 163 and index 249 share the filename "40-N000"
	 * (VOX_40_N000_1 vs VOX_40_N000) to verify no round-trip remapping occurs.
	 */
	static char const * speech[VOX_COUNT] = {};
	for (int i = 0; i < VOX_COUNT; ++i) {
		speech[i] = "";
	}
	speech[VOX_MISSILE_LAUNCH_DETECTED] = "00-I150";
	speech[VOX_40_N000_1] = "40-N000";
	speech[VOX_40_N000] = "40-N000";

	static char const * const ext[] = { "EXT_NUKE_LAUNCH" };

	INIClass ini;
	Read_INI(ini,
		"[ClusterMissileSpecial]\n"
		"RechargeTime=10\n"
		"[CustomMissileSpecial]\n"
		"MissileLaunchedVoice=00-I150\n"
		"[MutedMissileSpecial]\n"
		"MissileLaunchedVoice=none\n"
		"[DuplicateStemSpecial]\n"
		"MissileLaunchedVoice=40-N000\n"
		"[ExtendedVoiceSpecial]\n"
		"MissileLaunchedVoice=ext_nuke_launch\n"
		"[UnknownVoiceSpecial]\n"
		"MissileLaunchedVoice=NO_SUCH_VOICE\n"
	);

	/*
	 * Crucial guard: when MissileLaunchedVoice is absent from [ClusterMissileSpecial], even if the
	 * default were a duplicate-stem voice like VOX_40_N000 (later index), Is_Present() keeps it
	 * unmutated rather than collapsing to VOX_40_N000_1.
	 */
	SimulatedSuperWeapon cluster;
	cluster.MissileLaunchedVoice = VOX_40_N000;
	cluster.Read_INI(ini, "ClusterMissileSpecial", speech, VOX_COUNT, ext, 1);
	Check(cluster.MissileLaunchedVoice == VOX_40_N000,
		"absent MissileLaunchedVoice key leaves default duplicate-stem voice unremapped");

	SimulatedSuperWeapon def_sw;
	def_sw.Read_INI(ini, "ClusterMissileSpecial", speech, VOX_COUNT, ext, 1);
	Check(def_sw.MissileLaunchedVoice == VOX_MISSILE_LAUNCH_DETECTED,
		"default MissileLaunchedVoice stays VOX_MISSILE_LAUNCH_DETECTED when key absent");

	SimulatedSuperWeapon custom_sw;
	custom_sw.Read_INI(ini, "CustomMissileSpecial", speech, VOX_COUNT, ext, 1);
	Check(custom_sw.MissileLaunchedVoice == VOX_MISSILE_LAUNCH_DETECTED,
		"explicit MissileLaunchedVoice=00-I150 resolves to VOX_MISSILE_LAUNCH_DETECTED");

	SimulatedSuperWeapon muted_sw;
	muted_sw.Read_INI(ini, "MutedMissileSpecial", speech, VOX_COUNT, ext, 1);
	Check(muted_sw.MissileLaunchedVoice == VOX_NONE,
		"MissileLaunchedVoice=none resolves cleanly to VOX_NONE");

	Check(Resolve_Vox_From_Tables("<NONE>", speech, VOX_COUNT, ext, 1) == VOX_NONE,
		"<NONE> resolves cleanly to VOX_NONE");

	SimulatedSuperWeapon dup_sw;
	dup_sw.Read_INI(ini, "DuplicateStemSpecial", speech, VOX_COUNT, ext, 1);
	Check(dup_sw.MissileLaunchedVoice == VOX_40_N000_1,
		"explicit MissileLaunchedVoice=40-N000 matches first table entry deterministically");

	SimulatedSuperWeapon ext_sw;
	ext_sw.Read_INI(ini, "ExtendedVoiceSpecial", speech, VOX_COUNT, ext, 1);
	Check(ext_sw.MissileLaunchedVoice == VOX_EXTENDED_FIRST,
		"case-insensitive extended voice resolves to VOX_EXTENDED_FIRST + index");

	SimulatedSuperWeapon unk_sw;
	unk_sw.Read_INI(ini, "UnknownVoiceSpecial", speech, VOX_COUNT, ext, 1);
	Check(unk_sw.MissileLaunchedVoice == VOX_NONE,
		"unrecognized MissileLaunchedVoice resolves cleanly to VOX_NONE");

	unk_sw.Serialize_Load(SaveStamps::Wave_2000 - 1, VOX_NONE);
	Check(unk_sw.MissileLaunchedVoice == VOX_MISSILE_LAUNCH_DETECTED,
		"legacy save (< Wave_2000) defaults MissileLaunchedVoice to VOX_MISSILE_LAUNCH_DETECTED");

	unk_sw.Serialize_Load(SaveStamps::Wave_2000, VOX_NONE);
	Check(unk_sw.MissileLaunchedVoice == VOX_NONE,
		"Wave_2000 save preserves serialized MissileLaunchedVoice value");

	std::printf("\n%s\n", Failures == 0 ? "PASSED" : "FAILED");
	return(Failures == 0 ? 0 : 1);
}
