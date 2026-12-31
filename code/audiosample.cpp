/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "always.h"

#include "audiosample.h"

#include "_rules.h"
#include "announceduck.h"
#include "announceduckgame.h"
#include "audio.h"
#include "audiodsp.h"
#include "audioengine.h"
#include "ccfile.h"
#include "dsaudio.h"
#include "globals.h"
#include "goptions.h"
#include "optionchoice.h"
#include "rules.h"
#include "spatialaudio.h"
#include "speechenvelope.h"
#include "taunt.h"
#include "unitchatter.h"
#include "voc.h"

#include "miniaudio.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace {

using namespace AudioSampleLogic;

struct Clip {
	std::vector<float> Samples;		// Interleaved.
	int Channels = 1;
	int Rate = 0;

	size_t Frames(void) const {return(Samples.size() / Channels);}
};

struct Plan {
	Clip Sound;
	AudioEngine::Bus Bus = AudioEngine::BUS_WORLD_DRY;
	float Gain = 0.0f;				// The stream's own level; the bus adds the player's master.
	float Slider = 0.0f;			// The position of the row's slider, for its thickness.
	float Pan = 0.0f;
	float WetSend = 0.0f;
	bool Shake = false;
};

AudioSample _Which = AUDIOSAMPLE_NONE;
AudioEngine::PcmStream * _Stream = nullptr;
AudioEngine::PcmStream * _Wet = nullptr;
std::vector<float> _Shape;
float _Seconds = 0.0f;
float _Slider = 0.0f;
float _Level = 0.0f;
int _Rate = 0;
int _FrameBytes = 0;
unsigned long _Started = 0;
unsigned long _Updated = 0;
bool _Ducking = false;


bool Decode(void const * data, size_t size, Clip & clip)
{
	clip = Clip();
	if (data == nullptr || size <= sizeof(AUDHeaderType)) return(false);
	std::vector<int16_t> pcm;
	int channels = 0;
	int rate = 0;
	bool const is_container = std::memcmp(data, "RIFF", 4) == 0
		|| std::memcmp(data, "OggS", 4) == 0
		|| std::memcmp(data, "fLaC", 4) == 0;
	if (is_container) {
		ma_decoder_config config = ma_decoder_config_init(ma_format_s16, 0, 0);
		ma_decoder decoder;
		if (ma_decoder_init_memory(data, size, &config, &decoder) != MA_SUCCESS) return(false);
		ma_uint32 const dec_ch = decoder.outputChannels;
		ma_uint32 const dec_rate = decoder.outputSampleRate;
		if ((dec_ch == 1 || dec_ch == 2) && dec_rate >= 4000 && dec_rate <= 192000) {
			channels = static_cast<int>(dec_ch);
			rate = static_cast<int>(dec_rate);
			int16_t chunk[4096];
			size_t const most = static_cast<size_t>(rate) * 10u * static_cast<size_t>(channels);
			while (pcm.size() < most) {
				ma_uint64 got = 0;
				ma_decoder_read_pcm_frames(&decoder, chunk, 4096 / static_cast<ma_uint64>(channels), &got);
				if (got == 0) break;
				size_t const add = std::min(static_cast<size_t>(got) * static_cast<size_t>(channels), most - pcm.size());
				pcm.insert(pcm.end(), chunk, chunk + add);
			}
		}
		ma_decoder_uninit(&decoder);
	} else if (!SpeechEnvelope::Decode_Aud_Sample(data, size, pcm, channels, rate)) {
		return(false);
	}
	if (pcm.empty() || channels < 1 || channels > 2 || rate < 4000) return(false);

	// Every sample is handled as one channel.
	clip.Rate = rate;
	clip.Samples.resize(pcm.size() / channels);
	for (size_t i = 0; i < clip.Samples.size(); i++) {
		float sum = 0.0f;
		for (int c = 0; c < channels; c++) sum += pcm[i * channels + c] / 32768.0f;
		clip.Samples[i] = sum / channels;
	}
	return(true);
}


bool Load_File(char const * name, Clip & clip)
{
	CCFileClass file(name);
	if (!file.Is_Available()) return(false);
	int const size = file.Size();
	if (size <= (int)sizeof(AUDHeaderType) || size > 16 * 1024 * 1024) return(false);
	std::vector<unsigned char> data((size_t)size);
	if (file.Read(data.data(), size) != size) return(false);
	return(Decode(data.data(), data.size(), clip));
}


// A sample named in SPATIAL.INI, found where the spatial audio finds it.
bool Load_Named(std::string const & sample, Clip & clip)
{
	std::string name = sample;
	if (name.find('.') == std::string::npos) name += ".WAV";
	std::string const folder = "Ambient\\" + name;
	return(Load_File(CCFileClass(folder.c_str()).Is_Available() ? folder.c_str() : name.c_str(), clip));
}


// A sound of the game's own list as the battlefield plays it: SPATIAL.INI may swap its sample
// or trim its level.
bool Load_World(char const * name, Clip & clip, float & level)
{
	VocClass const * voc = VocClass_From_Name(name);
	if (voc == nullptr) return(false);
	std::string swapped;
	level = 1.0f;
	Spatial.World_Sound(name, swapped, level);
	level *= voc->Rating();
	if (!swapped.empty() && Load_Named(swapped, clip)) return(true);

	void const * const data = voc->Sample_Data();
	if (data == nullptr) return(false);
	AUDHeaderType header;
	std::memcpy(&header, data, sizeof(header));
	if (header.Size <= 0 || header.Size > 16 * 1024 * 1024) return(false);
	return(Decode(data, sizeof(header) + (size_t)header.Size, clip));
}


// Mixes a part into the clip at this many seconds, resampled to the clip's rate.
void Add(Clip & clip, Clip const & part, float at, float gain)
{
	if (part.Samples.empty()) return;
	if (clip.Rate == 0) clip.Rate = part.Rate;
	size_t const first = (size_t)(at * clip.Rate);
	double const step = (double)part.Rate / clip.Rate;
	size_t const count = (size_t)(part.Samples.size() / step);
	if (clip.Samples.size() < first + count) clip.Samples.resize(first + count, 0.0f);
	for (size_t i = 0; i < count; i++) {
		clip.Samples[first + i] += part.Samples[std::min((size_t)(i * step), part.Samples.size() - 1)] * gain;
	}
}


// Cuts the clip to length and fades its two ends.
void Shape_Clip(Clip & clip, float seconds)
{
	size_t const most = (size_t)(seconds * clip.Rate) * clip.Channels;
	bool const cut = clip.Samples.size() > most;
	if (cut) clip.Samples.resize(most);
	size_t const frames = clip.Frames();
	size_t const in = std::min(frames, (size_t)(clip.Rate / 100));
	size_t const out = std::min(frames, (size_t)(clip.Rate * (cut ? 0.25f : 0.02f)));
	for (size_t f = 0; f < frames; f++) {
		float gain = 1.0f;
		if (f < in) gain = (float)f / in;
		if (frames - f <= out) gain = std::min(gain, (float)(frames - f) / out);
		for (int c = 0; c < clip.Channels; c++) clip.Samples[f * clip.Channels + c] *= gain;
	}
}


// The voice bus follows the effects volume on the curve the unit replies use.
float Voice_Level(void)
{
	return(std::pow(std::clamp(Options.SoundVolume, 0.0f, 1.0f), 5.0f / 3.0f));
}


bool Announcer_Line(bool nod, Clip & clip)
{
	if (Load_File(nod ? "Speech\\CABAL\\VOX_POWER_RESTORED.wav" : "Speech\\EVA\\VOX_POWER_RESTORED.wav", clip)) return(true);
	std::string path;
	return(Taunt_Voice_File(nod, path) && Load_File(path.c_str(), clip));
}


bool World_Plan(char const * name, float trim, Plan & plan)
{
	float level = 0.0f;
	if (!(trim > 0.0f) || !Load_World(name, plan.Sound, level)) return(false);
	plan.Gain = level * trim;
	return(true);
}


bool Profile_Plan(char const * profile, float trim, Plan & plan, int repeats = 1)
{
	std::string sample;
	float volume = 0.0f;
	Clip part;
	if (!(trim > 0.0f) || !Spatial.Profile_Sample(profile, sample, volume) || !Load_Named(sample, part)) return(false);
	for (int i = 0; i < repeats; i++) Add(plan.Sound, part, i * 0.35f, 1.0f);
	plan.Gain = volume * trim;
	return(true);
}


bool Chatter_Plan(UnitChatter::PreviewType type, bool nod, Plan & plan)
{
	std::string path;
	float gain = 0.0f;
	bool radio = false;
	if (!UnitChatter::Preview_Line(type, nod, path, gain, radio) || !Load_File(path.c_str(), plan.Sound)) return(false);
	plan.Bus = radio ? AudioEngine::BUS_RADIO_VOICE : AudioEngine::BUS_VOICE;
	plan.Gain = gain;
	return(true);
}


bool Make_Plan(Row const & row, bool on, bool nod, Plan & plan)
{
	if (row.Bus != ROUTE_ANNOUNCER && !(Options.SoundVolume > 0.0f)) return(false);
	if (row.Bus == ROUTE_AMBIENT && !(Options.AmbientVolume > 0.0f)) return(false);

	switch (row.Source) {
		case SOUND_ANNOUNCER_LINE:
		case SOUND_NEW_LINE: {
			float const volume = std::clamp(Options.VoiceVolume, 0.0f, 1.0f);
			plan.Bus = AudioEngine::BUS_ANNOUNCER;
			plan.Gain = std::pow(volume, 5.0f / 3.0f);
			plan.Slider = volume;
			if (row.Which == AUDIOSAMPLE_DUCK) {
				plan.Slider = OptionChoice::Duck_Level(Options.IsAnnouncerDuck, Options.AnnouncerDuckAmount);
			}
			if (row.Source == SOUND_NEW_LINE) {
				return(Load_File(nod ? "Speech\\CABAL\\VOX_CRATE_VETERAN.wav" : "Speech\\EVA\\VOX_CRATE_VETERAN.wav", plan.Sound));
			}
			return(Announcer_Line(nod, plan.Sound));
		}

		case SOUND_REACTION_LINE:
			plan.Slider = Options.ChatterVolume;
			return(Chatter_Plan(UnitChatter::PREVIEW_REACTION, nod, plan));

		case SOUND_IDLE_LINE:
			return(Chatter_Plan(UnitChatter::PREVIEW_IDLE, nod, plan));

		case SOUND_ORDER_LINE:
			if (!Chatter_Plan(UnitChatter::PREVIEW_ORDER, nod, plan)) return(false);
			if (row.Which == AUDIOSAMPLE_RADIO_FILTER) {
				plan.Bus = on ? AudioEngine::BUS_COMMS_VOICE : AudioEngine::BUS_RADIO_VOICE;
			}
			if (row.Which == AUDIOSAMPLE_SPATIAL_VOICES && on) plan.Pan = 0.3f;
			return(true);

		case SOUND_BUILDING: {
			std::string path;
			plan.Bus = AudioEngine::BUS_VOICE;
			return(UnitChatter::Preview_Building(path, plan.Gain) && Load_File(path.c_str(), plan.Sound));
		}

		case SOUND_SHOT:
			if (row.Which == AUDIOSAMPLE_WEAPONS) plan.Slider = Options.EffectsWeapons;
			if (!World_Plan("120MMF", Options.EffectsWeapons, plan)) return(false);
			if (row.Which == AUDIOSAMPLE_REVERB && on) plan.WetSend = Spatial.World_Reverb_Send();
			if (row.Which == AUDIOSAMPLE_CROSSFEED) {
				// A shot far to the left, as a sound at the edge of the view is heard.
				Clip wide;
				wide.Rate = plan.Sound.Rate;
				wide.Channels = 2;
				wide.Samples.reserve(plan.Sound.Samples.size() * 2);
				for (float sample : plan.Sound.Samples) {
					wide.Samples.push_back(sample);
					wide.Samples.push_back(sample * 0.1f);
				}
				AudioDsp::HeadphoneCrossfeedState crossfeed;
				crossfeed.Process(wide.Samples.data(), (int)wide.Frames(), 2, wide.Rate, on, -0.8f);
				plan.Sound = std::move(wide);
			}
			return(true);

		case SOUND_BLAST:
			plan.Slider = row.Which == AUDIOSAMPLE_EFFECTS ? Options.SoundVolume : Options.EffectsExplosions;
			plan.Shake = row.Which == AUDIOSAMPLE_CONCUSSION && on;
			if (World_Plan("EXPNEW09", Options.EffectsExplosions, plan)) return(true);
			// The overall level is still heard when explosions are turned off.
			return(row.Which == AUDIOSAMPLE_EFFECTS
				&& (World_Plan("120MMF", Options.EffectsWeapons, plan) || World_Plan("PLACE2", Options.EffectsOther, plan)));

		case SOUND_PLACEMENT:
			plan.Slider = Options.EffectsOther;
			return(World_Plan("PLACE2", Options.EffectsOther, plan));

		case SOUND_SHOT_AND_BLAST: {
			Clip shot;
			Clip blast;
			float shot_level = 0.0f;
			float blast_level = 0.0f;
			bool const has_shot = Options.EffectsWeapons > 0.0f && Load_World("120MMF", shot, shot_level);
			bool const has_blast = Options.EffectsExplosions > 0.0f && Load_World("EXPNEW09", blast, blast_level);
			if (has_shot) Add(plan.Sound, shot, 0.0f, shot_level * Options.EffectsWeapons);
			if (has_blast) Add(plan.Sound, blast, 0.4f, blast_level * Options.EffectsExplosions);
			plan.Gain = 1.0f;
			return(has_shot || has_blast);
		}

		case SOUND_CREDIT_TICKS: {
			// The counter's own tick, several times over, at the level credits.cpp gives it.
			if (Rule == nullptr || Rule->CreditTicks.Count() <= 0) return(false);
			char const * const name = Voc_Name((VocType)Rule->CreditTicks[0]);
			VocClass const * voc = name != nullptr ? VocClass_From_Name(name) : nullptr;
			if (voc == nullptr || voc->Sample_Data() == nullptr) return(false);
			float const volume = std::min(Options.SoundVolume * voc->Rating() * 0.5f * Options.EffectsIncome, 1.0f);
			if (!(volume > 0.005f)) return(false);
			AUDHeaderType header;
			std::memcpy(&header, voc->Sample_Data(), sizeof(header));
			Clip tick;
			if (header.Size <= 0 || header.Size > 1024 * 1024 || !Decode(voc->Sample_Data(), sizeof(header) + (size_t)header.Size, tick)) return(false);
			for (int i = 0; i < 6; i++) Add(plan.Sound, tick, i * 0.1f, 1.0f);
			plan.Gain = std::pow(volume, 5.0f / 3.0f);
			plan.Slider = Options.EffectsIncome;
			return(true);
		}

		case SOUND_COLLAPSE:
			return(Profile_Plan("Collapse_Metal", Options.EffectsExplosions, plan));

		case SOUND_WIND:
			plan.Slider = Options.AmbientVolume;
			return(Profile_Plan("Wind_Bed", 1.0f, plan));

		case SOUND_ENGINE:
			plan.Slider = Options.AmbientVehicles;
			return(Profile_Plan("Eng_tank_medium_idle", plan.Slider, plan));

		case SOUND_STEPS:
			plan.Slider = Options.AmbientInfantry;
			return(Profile_Plan("Step_Concrete", plan.Slider, plan, 4));

		case SOUND_ROTOR:
			plan.Slider = Options.AmbientAircraft;
			return(Profile_Plan("Eng_orca_loop", plan.Slider, plan));

		case SOUND_THUNDER:
			plan.Slider = Options.AmbientWeather;
			return(Profile_Plan("Thunder_Roll", plan.Slider, plan));

		case SOUND_POWER_PLANT:
			plan.Slider = Options.AmbientBase;
			return(Profile_Plan("Base_Power", plan.Slider, plan));

		case SOUND_RIVER:
			plan.Slider = Options.AmbientEnvironment;
			return(Profile_Plan("Env_River", plan.Slider, plan));
	}
	return(false);
}


AudioEngine::PcmStream * Start_Stream(AudioEngine::Bus bus, std::vector<int16_t> const & pcm, int channels, int rate, float gain, float pan)
{
	int const bytes = (int)(pcm.size() * sizeof(int16_t));
	AudioEngine::PcmStream * stream = AudioEngine::Create_Stream(bus, AudioEngine::PCM_S16, channels, rate, bytes);
	if (stream == nullptr) return(nullptr);
	AudioEngine::Stream_Write(stream, pcm.data(), bytes);
	AudioEngine::Stream_Mark_Eof(stream);
	AudioEngine::Stream_Set_Volume(stream, gain);
	AudioEngine::Stream_Set_Pan(stream, pan);
	if (!AudioEngine::Stream_Start(stream)) {
		AudioEngine::Destroy_Stream(stream);
		return(nullptr);
	}
	return(stream);
}


void Release_Streams(void)
{
	if (_Stream != nullptr) AudioEngine::Destroy_Stream(_Stream);
	if (_Wet != nullptr) AudioEngine::Destroy_Stream(_Wet);
	_Stream = nullptr;
	_Wet = nullptr;
	if (_Ducking) Announce_Duck_Briefing(false);
	_Ducking = false;
}

}


bool Audio_Sample_Play(AudioSample which, bool on, bool nod)
{
	Audio_Sample_Stop();
	if (Debug_Quiet || !Audio_Available() || !Spatial.Available() || !Plays(which, on)) return(false);

	Row const & row = *Find(which);
	Plan plan;
	if (!Make_Plan(row, on, nod, plan) || !(plan.Gain > 0.0f) || plan.Sound.Samples.empty() || plan.Sound.Rate <= 0) return(false);
	if (row.Slider && !(plan.Slider > 0.0f)) return(false);

	bool const loop = row.Source == SOUND_WIND || row.Source == SOUND_ENGINE || row.Source == SOUND_ROTOR
		|| row.Source == SOUND_POWER_PLANT || row.Source == SOUND_RIVER;
	Shape_Clip(plan.Sound, loop ? LOOP_SECONDS : MAX_SECONDS);

	// The levels SpatialAudio::Update gives these buses, put in force before the first block is mixed.
	if (row.Bus == ROUTE_VOICE) {
		Spatial.Set_Voice_Level(Voice_Level());
		AudioEngine::Set_Bus_Volume(plan.Bus, Voice_Level());
	}
	if (row.Bus == ROUTE_AMBIENT) {
		float const master = std::pow(std::clamp(Options.AmbientVolume, 0.0f, 1.0f), 1.5f);
		Spatial.Set_Master(master);
		AudioEngine::Set_Bus_Volume(AudioEngine::BUS_AMBIENT, std::clamp(Options.SoundVolume, 0.0f, 1.0f) * master * AudioEngine::Get_Ambience_Scale());
	}

	std::vector<int16_t> pcm(plan.Sound.Samples.size());
	for (size_t i = 0; i < pcm.size(); i++) pcm[i] = (int16_t)(std::clamp(plan.Sound.Samples[i], -1.0f, 1.0f) * 32767.0f);

	_Stream = Start_Stream(plan.Bus, pcm, plan.Sound.Channels, plan.Sound.Rate, plan.Gain, plan.Pan);
	if (_Stream == nullptr) return(false);
	if (plan.WetSend > 0.0f) {
		_Wet = Start_Stream(AudioEngine::BUS_WORLD_WET, pcm, plan.Sound.Channels, plan.Sound.Rate, plan.Gain * plan.WetSend, plan.Pan);
	}
	if (plan.Shake) AudioEngine::Trigger_Concussion(0.8f);

	_Which = which;
	_Shape = Loudness(plan.Sound.Samples.data(), plan.Sound.Frames(), plan.Sound.Channels, plan.Sound.Rate);
	_Seconds = (float)plan.Sound.Frames() / plan.Sound.Rate;
	_Slider = std::clamp(plan.Slider, 0.0f, 1.0f);
	_Level = 0.0f;
	_Rate = plan.Sound.Rate;
	_FrameBytes = plan.Sound.Channels * (int)sizeof(int16_t);
	_Started = _Updated = GetTickCount();
	if (which == AUDIOSAMPLE_DUCK) {
		_Ducking = true;
		Announce_Duck_Briefing(true);
	}
	return(true);
}


bool Audio_Sample_Update(void)
{
	if (_Which == AUDIOSAMPLE_NONE) return(false);
	if (!Audio_Available()) {
		Audio_Sample_Stop();
		return(true);
	}

	unsigned long const now = GetTickCount();
	float const elapsed = (now - _Updated) / 1000.0f;
	_Updated = now;

	float target = 0.0f;
	if (_Stream != nullptr) {
		if (AudioEngine::Stream_Is_Finished(_Stream) || (now - _Started) / 1000.0f > _Seconds + 1.0f) {
			Release_Streams();
		} else {
			float const played = (float)(AudioEngine::Stream_Played_Bytes(_Stream) / _FrameBytes) / _Rate;
			target = Loudness_At(_Shape, played) * _Slider;
			if (_Ducking) Announce_Duck_Briefing(true);
		}
	}
	_Level = Follow(_Level, target, elapsed);
	if (_Stream == nullptr && _Level <= 0.0f) _Which = AUDIOSAMPLE_NONE;
	return(true);
}


void Audio_Sample_Stop(void)
{
	Release_Streams();
	_Which = AUDIOSAMPLE_NONE;
	_Level = 0.0f;
}


float Audio_Sample_Level(AudioSample which)
{
	return((which != AUDIOSAMPLE_NONE && which == _Which) ? _Level : 0.0f);
}
