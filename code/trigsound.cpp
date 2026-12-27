/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "trigsound.h"
#include "savestamps.h"

#include "_map.h"
#include "_rand.h"
#include "_rect.h"
#include "_tactica.h"
#include "building.h"
#include "cell.h"
#include "dsaudio.h"
#include "goptions.h"
#include "map.h"
#include "globals.h"
#include "object.h"
#include "observerzoom.h"
#include "savestream.h"
#include "spatialaudio.h"
#include "tactical.h"
#include "tag.h"
#include "terrain.h"
#include "voc.h"

#include <algorithm>
#include <cmath>

extern DynamicVectorClass<VocClass *> Vocs;


namespace {

TrigSound::Registry<ObjectClass *> State;


void Stop_Handle(int handle)
{
	if (handle >= 0 && Audio_Available()) {
		Audio.Stop_Sample(handle);
	}
}


int Start_Attached_Sample(VocType sound, Coord const & coord)
{
	float const trim = Options.EffectsOther;
	if (sound == VOC_NONE || (unsigned)sound >= (unsigned)Vocs.Count() || trim <= 0.0f) {
		return(-1);
	}

	if (TacticalMap == NULL) {
		return(Vocs[sound]->Play(1.0f, 0, 0, 1000));
	}

	if (Spatial.Available()) {
		float place_gain = 1.0f;
		float place_pan = 0.0f;
		if (!Spatial.Place(coord, place_gain, place_pan) || place_gain <= 0.015f) {
			return(-1);
		}
		return(Vocs[sound]->Play(place_gain * trim, 0, (int)(place_pan * 2100.0f), NonCriticalRandomNumber(975, 1025)));
	}

	Point2D point;
	TacticalMap->Coord_To_Pixel(coord, point);

	Rect const shown = Camera_Zoom_Shown_Rect();
	point -= Point2D(shown.X - TacticalRect.X, shown.Y - TacticalRect.Y);
	float const view_w = (shown.Width > 0) ? (float)shown.Width : 640.0f;
	float const view_h = (shown.Height > 0) ? (float)shown.Height : 400.0f;

	float dx = 0.0f;
	if ((float)point.X < 0.0f) {
		dx = -(float)point.X;
	} else if ((float)point.X > view_w) {
		dx = (float)point.X - view_w;
	}

	float dy = 0.0f;
	if ((float)point.Y < 0.0f) {
		dy = -(float)point.Y;
	} else if ((float)point.Y > view_h) {
		dy = (float)point.Y - view_h;
	}

	float const max_range = 1850.0f;
	float const dist_outside = std::sqrt(dx * dx + dy * dy);
	if (dist_outside >= max_range) {
		return(-1);
	}

	float const half_w = view_w * 0.5f;
	float const half_h = view_h * 0.5f;
	float const norm_x = (half_w > 1.0f) ? (((float)point.X - half_w) / half_w) : 0.0f;
	float const norm_y = (half_h > 1.0f) ? (((float)point.Y - half_h) / half_h) : 0.0f;

	float vol = 1.0f;
	if (dist_outside <= 0.0f) {
		float const edge_r2 = std::min(1.0f, 0.5f * (norm_x * norm_x + norm_y * norm_y));
		vol = 1.0f - 0.03f * edge_r2;
	} else {
		float const t = dist_outside / max_range;
		float const inv_atten = 1.0f / (1.0f + dist_outside / 520.0f);
		float const window = 1.0f - (t * t);
		vol = 0.97f * inv_atten * window;
	}

	if (vol <= 0.015f) {
		return(-1);
	}

	int const pan = (int)(std::tanh(norm_x * 0.55f) * 2100.0f);
	int const freq_permille = NonCriticalRandomNumber(975, 1025);
	return(Vocs[sound]->Play(vol * trim, 0, pan, freq_permille));
}


void Prune_Finished(void)
{
	bool const can_audio = Audio_Available();
	State.Prune([can_audio](TrigSound::Registry<ObjectClass *>::Entry const & entry) {
		return(entry.Handle >= 0 && can_audio && !Audio.Sample_Status(entry.Handle));
	});
}

}


void TrigSound::Play_At(VocType sound, Cell const & cell, Coord const & coord)
{
	if (sound == VOC_NONE || (unsigned)sound >= (unsigned)Vocs.Count()) {
		return;
	}

	Prune_Finished();

	ObjectClass * attach = NULL;
	if (Map.In_Radar(cell)) {
		CellClass const & cellref = Map[cell];
		attach = Select_Target(cellref.Cell_Building(), cellref.Cell_Terrain());
	}

	int const handle = Start_Attached_Sample(sound, coord);
	if (attach != NULL || handle >= 0) {
		State.Record(attach, coord, sound, handle, Stop_Handle);
	}
}


void TrigSound::Detach(AbstractClass const * target, bool all)
{
	if (!all || target == NULL) {
		return;
	}

	State.Detach_Matching(
		all,
		[target](ObjectClass * entry_target) {
			return(entry_target != NULL && static_cast<AbstractClass const *>(entry_target) == target);
		},
		Stop_Handle
	);
}


void TrigSound::Clear(void)
{
	State.Clear_All(Stop_Handle);
}


void TrigSound::Serialize(SaveStreamClass & stream)
{
	using Entry = Registry<ObjectClass *>::Entry;

	if (stream.Is_Saving()) {
		Prune_Finished();
	}

	std::vector<Entry> & items = State.Items();
	int count = static_cast<int>(items.size());
	stream.Serialize(count);

	if (stream.Is_Loading()) {
		Clear();
		if (count < 0 || count > 10000) {
			stream.Fail();
			return;
		}
		items.resize(static_cast<size_t>(count));
		for (int index = 0; index < count; index++) {
			stream.Serialize(items[index].Target);
			stream.Serialize(items[index].Location);
			stream.Serialize(items[index].Sound);
			if (stream.Version() >= SaveStamps::IronCurtain_Side_Ambient_And_RunId) {
				uint8_t source = static_cast<uint8_t>(items[index].Source);
				stream.Serialize(source);
				items[index].Source = (source == static_cast<uint8_t>(AmbientSoundLogic::SourceKind::ObjectType))
					? AmbientSoundLogic::SourceKind::ObjectType
					: AmbientSoundLogic::SourceKind::Trigger;
			} else {
				items[index].Source = AmbientSoundLogic::SourceKind::Trigger;
			}
			items[index].Handle = -1;
		}
	} else {
		for (int index = 0; index < count; index++) {
			stream.Serialize(items[index].Target);
			stream.Serialize(items[index].Location);
			stream.Serialize(items[index].Sound);
			if (stream.Version() >= SaveStamps::IronCurtain_Side_Ambient_And_RunId) {
				uint8_t source = static_cast<uint8_t>(items[index].Source);
				stream.Serialize(source);
			}
		}
	}
}


int TrigSound::Active_Count(void)
{
	return(State.Count());
}

bool TrigSound::Stop_At(Cell const & cell, Coord const & coord)
{
	Prune_Finished();

	ObjectClass * attach = NULL;
	if (Map.In_Radar(cell)) {
		CellClass const & cellref = Map[cell];
		attach = Select_Target(cellref.Cell_Building(), cellref.Cell_Terrain());
	}

	Cell const target_cell = (cell != CELL_NONE) ? cell : coord.As_Cell();
	int const removed = State.Stop_Matching(
		[attach, target_cell](Registry<ObjectClass *>::Entry const & entry) {
			if (attach != NULL && entry.Target == attach) {
				return(true);
			}
			return(target_cell != CELL_NONE && entry.Location.As_Cell() == target_cell);
		},
		Stop_Handle);
	return(removed > 0);
}

bool TrigSound::Attach_To_Trigger(TriggerClass * trig, VocType sound)
{
	if (trig == NULL) {
		return(false);
	}
	if (sound == VOC_NONE) {
		return(Detach_From_Trigger(trig));
	}
	if (!Is_Valid_Sound_Index((int)sound, Vocs.Count())) {
		return(false);
	}

	Prune_Finished();
	bool attached_any = false;
	for (int index = 0; index < Objects.Count(); index++) {
		ObjectClass * obj = Objects[index];
		if (obj != NULL && obj->IsActive && obj->IsDown && !obj->IsInLimbo && obj->Tag != NULL && obj->Tag->Is_Trigger_Attached(trig)) {
			Coord const where = obj->Center_Coord();
			int const handle = Start_Attached_Sample(sound, where);
			State.Replace_Target(obj, where, sound, handle, Stop_Handle);
			attached_any = true;
		}
	}
	return(attached_any);
}

bool TrigSound::Detach_From_Trigger(TriggerClass * trig)
{
	if (trig == NULL) {
		return(false);
	}

	int const removed = State.Stop_Matching(
		[trig](Registry<ObjectClass *>::Entry const & entry) {
			ObjectClass * obj = entry.Target;
			return(obj != NULL && obj->IsActive && obj->Tag != NULL && obj->Tag->Is_Trigger_Attached(trig));
		},
		Stop_Handle);
	return(removed > 0);
}


bool TrigSound::Has_Object_Sound(ObjectClass const * target)
{
	if (target == NULL) {
		return(false);
	}
	Prune_Finished();
	return(State.Has_Target(const_cast<ObjectClass *>(target)));
}


bool TrigSound::Attach_Object_Ambient(ObjectClass * target, VocType sound, Coord const & coord)
{
	if (target == NULL || !Is_Valid_Sound_Index((int)sound, Vocs.Count())) {
		return(false);
	}
	Prune_Finished();
	if (!AmbientSoundLogic::Should_Attach_Type_Sound(State.Has_Target(target), true)) {
		return(false);
	}
	int const handle = Start_Attached_Sample(sound, coord);
	return(State.Attach_Type_Ambient(target, coord, sound, handle));
}


void TrigSound::Update_Object_Position(ObjectClass * target, Coord const & coord)
{
	if (target == NULL) {
		return;
	}
	Prune_Finished();
	State.Update_Target_Location(target, coord);
}


void TrigSound::Resume_After_Load(void)
{
	std::vector<Registry<ObjectClass *>::Entry> & items = State.Items();
	// A sound without an owner is not started again. The owners are known only after the pointers are resolved.
	std::erase_if(items, [](Registry<ObjectClass *>::Entry const & entry) {
		return(entry.Target == nullptr);
	});
	for (auto & entry : items) {
		if (entry.Handle >= 0) {
			continue;
		}
		if (!Is_Valid_Sound_Index((int)entry.Sound, Vocs.Count())) {
			continue;
		}
		if (entry.Target != NULL) {
			if (!entry.Target->IsActive || entry.Target->IsInLimbo) {
				continue;
			}
			entry.Location = entry.Target->Center_Coord();
		}
		entry.Handle = Start_Attached_Sample(entry.Sound, entry.Location);
	}
}
