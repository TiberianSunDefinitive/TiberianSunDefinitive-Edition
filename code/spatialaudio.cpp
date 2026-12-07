/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "always.h"
#include "audio.h"

#include "spatialaudio.h"

#include "_rect.h"
#include "_tactica.h"
#include "_weapon.h"
#include "ccfile.h"
#include "ccini.h"
#include "audiolog.h"
#include "spawner.h"
#include "unitchatter.h"
#include "theme.h"
#include "dbgprint.h"
#include "globals.h"
#include "goptions.h"
#include "ionradio.h"
#include "observerzoom.h"
#include "tactical.h"
#include "vector.h"
#include "weapon.h"
#include "worldshots.h"

#include "miniaudio.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <list>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

SpatialAudio Spatial;


namespace {

// The ion storm stage on the radio voice bus (ionradio.h): processes the mixed bus in place.
struct IonRadioNode {
	ma_node_base Base;
	IonRadioState State;
	ma_uint32 Rate = 44100;
	ma_uint32 Channels = 2;
};


static void Ion_Radio_Node_Process(ma_node * node, float const ** frames_in, ma_uint32 * frame_count_in, float ** frames_out, ma_uint32 * frame_count_out)
{
	(void)frame_count_in;
	IonRadioNode * radio = reinterpret_cast<IonRadioNode *>(node);
	ma_uint32 const frames = *frame_count_out;
	if (frames_out[0] != frames_in[0]) {
		std::memcpy(frames_out[0], frames_in[0], sizeof(float) * frames * radio->Channels);
	}
	float intensity = 0.0f;
	float crackle = 0.0f;
	Ion_Radio_Game_Level(intensity, crackle);
	Ion_Radio_Process(radio->State, ION_RADIO_VOICE, frames_out[0], (int)frames, (int)radio->Channels, (int)radio->Rate, intensity, crackle);
}


static ma_node_vtable IonRadioNodeVtable = { Ion_Radio_Node_Process, NULL, 1, 1, 0 };


// A decoded voice line: mono 16-bit at its own rate. Emitters playing it hold a reference.
struct VoiceSample {
	std::vector<short> Pcm;
	unsigned Rate = 22050;
	unsigned long long LastUse = 0;
};

struct Profile {
	std::string Name;
	std::string Sample;
	std::vector<std::string> Samples;	// One is picked at random each time the sound starts.
	bool Loop = true;
	float Volume = 1.0f;			// Overall level of this sound.
	float VolumeMin = 0.4f;			// Level at intensity 0, as a fraction of Volume.
	float PitchMin = 1.0f;			// Pitch at intensity 0.
	float PitchMax = 1.0f;			// Pitch at intensity 1.
	float PitchJitter = 0.02f;		// Random per-emitter pitch offset, +/- this fraction.
	float Range = 1850.0f;			// Screen pixels beyond the view edge at which it is silent.
	float Falloff = 520.0f;			// Distance scale of the inverse falloff, in pixels.
	float Doppler = 0.02f;			// Pitch shift for an emitter moving toward or away from view centre.
	int Priority = 50;				// Higher wins when voices run short.
	int FadeIn = 150;				// Milliseconds.
	int FadeOut = 250;				// Milliseconds.
	int Slice = 0;					// One-shots only: play just this many milliseconds, cut from a random
									// point of the sample (a step's worth of a continuous surface sound).

	/*
	**	Tone, applied as the sound plays (the sample itself is never altered).
	*/
	float Cutoff = 0.0f;			// Low-pass in Hz; 0 leaves the sound open.
	float DistanceCut = 1500.0f;	// Low-pass it closes down to at the edge of its range.
	float HighPass = 0.0f;			// High-pass in Hz; 0 for none.
	float Bass = 0.0f;				// Low shelf in dB (weight for the heavy units); 0 for none.
	float Spread = 0.0f;			// 0 = a point that pans with its place; 1 = spread evenly left and right.
	int EchoMs = 0;					// One-shots: a single quiet repeat this long after; 0 for none.
	float EchoLevel = 0.3f;			// Level of the repeat against the sound.
	bool NoMuffle = false;			// Not dulled by the weather (the weather's own sounds).
	bool Flat = false;				// Not placed anywhere: no distance, no pan (a weather bed).
	int Bus = 0;					// 0 = the ambient layer, 1 = the game's own sound effects, 2 = voices.
	int Limit = 0;					// Most of this sound playing at once (0 = no limit).
};

struct Emitter {
	bool Used = false;
	bool Real = false;				// Has a live ma_sound.
	bool Stopping = false;
	bool OneShot = false;
	unsigned Gen = 0;
	int Prof = -1;
	int Pick = 0;					// Which of the profile's samples this emitter plays.
	Coord Pos;
	float Intensity = 1.0f;
	SpatialAudio::SourceFn Src = NULL;
	void * User = NULL;
	float Jitter = 1.0f;			// Fixed random pitch multiplier.
	float MixGain = 1.0f;			// Caller's level multiplier (Set_Mix).
	float MixPitch = 1.0f;			// Caller's pitch multiplier (Set_Mix).
	float Audibility = 0.0f;
	float Gain = 0.0f;
	float LastDist = -1.0f;			// Distance from view centre last update, in half-widths.
	float DopplerPitch = 1.0f;
	float PanX = 0.0f;
	float PanY = 0.0f;
	long long StopAt = 0;			// Engine milliseconds at which a fading emitter is released.
	long long Started = 0;			// Engine milliseconds at which it was started.
	int StartDelay = 0;				// Milliseconds its sound waits once made real (a report's start jitter).
	int LengthMs = 0;				// A one-shot's sample length once made real (0 = not known).
	long long SliceEnd = 0;			// Engine milliseconds at which a sliced one-shot is faded out (0 = plays through).
	bool Sustained = false;			// A [WorldLoop] fire loop, kept alive by the gun's shots.
	int HoldFrame = 0;				// Sustained: game frame after which it fades out unless refired.
	long long LastFire = 0;			// Sustained: engine milliseconds of the last shot that refreshed it.
	int ShotFrame = -1;				// Sustained: game frame whose volley last played the entry's shot sample.
	float MixCut = 1.0f;			// Multiplier on the low-pass (an echo is duller than its sound).
	float CutTarget = 18000.0f;		// Low-pass wanted this update.
	float CutNow = 18000.0f;		// Low-pass the filter is set to.
	bool HasLpf = false;
	bool HasHpf = false;
	bool HasShelf = false;
	ma_sound Snd;
	ma_lpf_node Lpf;				// Sound -> [high-pass] -> [low shelf] -> low-pass -> group.
	ma_hpf_node Hpf;
	ma_loshelf_node Shelf;
	std::shared_ptr<VoiceSample> Voice;	// A voice line plays from this instead of a profile sample.
	ma_audio_buffer_ref VoiceRef;
	bool HasRef = false;
	bool Radio = false;				// A voice heard over the radio: it plays on the radio bus.
};

/*
**	A repeat waiting to be played for a one-shot that asked for an echo.
*/
struct Echo {
	long long At;
	int Prof;
	Coord Pos;
	int Source;						// Handle of the sound it repeats, to pick up the caller's level.
	float Gain;
	float Pitch;
};

unsigned _seed = 0x2545F491u;
float Rand01(void)
{
	_seed ^= _seed << 13;
	_seed ^= _seed >> 17;
	_seed ^= _seed << 5;
	return((_seed & 0xFFFFFF) / float(0x1000000));
}

std::string Upper(std::string s)
{
	for (char & c : s) c = (char)toupper((unsigned char)c);
	return(s);
}

float Lerp(float a, float b, float t) { return(a + (b - a) * t); }

long long const SUSTAIN_PAUSE_MS = 1500;	// A [WorldLoop] loop with no shot for this long fades out (game paused).

bool OrbitSource(void *, Coord & coord, float & intensity);

}


struct SpatialAudio::Impl {
	ma_engine Engine;
	ma_sound_group Group;
	bool EngineOk = false;
	bool GroupOk = false;
	bool Suspended = false;

	std::vector<Profile> Profiles;
	std::unordered_map<std::string, int> ProfileIndex;
	std::unordered_map<std::string, bool> Samples;		// Name -> registered with the resource manager.
	std::list<std::vector<unsigned char>> SampleData;	// Registered data must outlive the engine.

	Emitter Emitters[SpatialAudio::MAX_EMITTERS];
	unsigned NextGen = 1;
	std::chrono::steady_clock::time_point LastUpdate;
	std::string TestProfile;
	int TestHandle = SpatialAudio::INVALID_EMITTER;

	long long Now(void) { return((long long)ma_engine_get_time_in_milliseconds(&Engine)); }

	float Muffle = 0.0f;			// 0..1: how far the weather is dulling everything.
	float Master = 1.0f;			// Overall level of everything played here, under the effects volume.
	float DuckAmbient = 1.0f;		// Announcer duck (Set_Duck) on the ambient, effects and voice buses.
	float DuckWorld = 1.0f;
	float DuckVoice = 1.0f;
	float StackScale[3] = { 1.0f, 1.0f, 1.0f };	// What each bus is currently scaled by to stay within its budget.

	/*
	**	Voice lines (unit chatter) play on a bus of their own whose level the caller sets. Their
	**	decoded samples are cached up to VOICE_CACHE_BYTES and released when not playing.
	*/
	ma_sound_group VoiceGroup;
	bool VoiceOk = false;
	float VoiceLevel = 1.0f;
	std::unordered_map<std::string, std::shared_ptr<VoiceSample>> Voices;
	std::unordered_set<std::string> VoiceFailed;
	size_t VoiceBytes = 0;
	unsigned long long VoiceTick = 0;
	std::shared_ptr<VoiceSample> Load_Voice(std::string const & key);
	int Voice_Profile(bool placed);
	int Ui_Effect_Profile(void);
	int Start_Wav(SpatialAudio & owner, char const * file, int prof, Coord const * at, float gain, bool radio);

	// Radio voices take the voice bus's level through a group of their own, then the ion storm stage.
	ma_sound_group RadioGroup;
	IonRadioNode RadioNode;
	bool RadioOk = false;
	void Build_Radio_Bus(void);

	/*
	**	The game's own sound effects ([World] in SPATIAL.INI) play on a bus of their own: they
	**	answer to the effects volume only, never to the ambient level, and have their own budget.
	*/
	ma_sound_group WorldGroup;
	bool WorldOk = false;
	bool WorldOn = true;			// Divert the game's positional effects through here?
	float WorldLevel = 1.0f;
	float WorldNearCut = 7000.0f;	// Low-pass (Hz) of an effect at the middle of the view; a gunshot is never point-blank.
	float WorldSpread = 0.2f;		// How far an effect is spread over both ears rather than placed as a point.
	float WorldReverb = 0.2f;		// Level of the outdoor tail returned to the mix (0 = none).
	float WorldBudget = 3.0f;
	// Shared early-reflection tail on the effects bus: splitter -> high-pass -> two delays -> low-pass.
	ma_splitter_node WetSplit;
	ma_hpf_node WetHpf;
	ma_delay_node WetDelayA;
	ma_delay_node WetDelayB;
	ma_lpf_node WetLpf;
	bool WetOk = false;
	float WorldRange = 1850.0f;		// Pixels past the view edge at which an effect is out of earshot.
	int WorldSame = 6;				// Most of one effect playing at once.
	std::unordered_map<std::string, std::pair<float, int>> WorldSounds;	// Name -> level, limit.
	std::unordered_map<std::string, std::pair<float, std::vector<std::string>>> WorldSwap;	// Name -> level, samples played in its place.
	struct SustainedFire {
		float Level = 1.0f;
		std::string Sample;
		int Frames = 12;			// Most game frames between shots that still count as one burst of fire.
		std::string Shot;			// Optional one-shot played over the loop on each volley, so the rounds stay heard.
		float ShotLevel = 1.0f;
	};
	std::unordered_map<std::string, SustainedFire> WorldLoop;	// Name -> loop played while the weapon keeps firing.
	struct RecentShot {
		int Prof;
		Coord Pos;
		int Frame;
		bool Capped;				// Refused a loop by the cap: silent while it keeps firing.
	};
	std::vector<RecentShot> RecentShots;	// Last lone shot of each [WorldLoop] gun, to tell when it keeps firing.
	bool Play_Sustained(SpatialAudio & owner, std::string const & bare, SustainedFire const & fire, Coord const & coord, float volume, int priority);
	void Play_Sustained_Shot(SpatialAudio & owner, std::string const & bare, SustainedFire const & fire, Coord const & coord, float volume, int priority);
	bool Make_Room(SpatialAudio & owner, int prof, bool shared_samples);
	void Vary_Report(int index);
	std::list<std::vector<short>> AudData;		// Decoded effects; must outlive the engine.
	bool Load_Aud(std::string const & key, void const * data);

	/*
	**	The listener ([Listener] in SPATIAL.INI). Distances are in half-widths of the view.
	*/
	float ListenerY = 0.25f;		// How far below the middle of the view the listener sits (0 = middle, 1 = bottom edge).
	float Height = 0.35f;			// How far above the ground: the least distance anything can be.
	float RollOff = 0.6f;			// Distance at which a sound is down to half level.
	float NearCut = 12000.0f;		// Low-pass (Hz) of a sound right under the listener.
	float FarCut = 2000.0f;			// Low-pass of a sound at FarDist or beyond.
	float FarDist = 1.8f;
	float PanWidth = 0.85f;			// How far to one side a sound at the edge of the view is panned (0..1).
	float Budget = 1.2f;			// Ceiling on the summed level of everything playing.
	float ZoomCloser = 0.5f;		// Listener distances are divided by the camera zoom to this power (0: the zoom changes nothing).
	std::vector<Echo> Echoes;
	bool StartingEcho = false;		// The sound being started is itself a repeat.

	bool Load_Sample(std::string const & sample);
	void Release(Emitter & e);
	void Free_Emitter(int index);
	bool Make_Real(Emitter & e);
	void Make_Virtual(Emitter & e);
	int Find(int handle) const;
	void Build_World_Tail(void);
};


int SpatialAudio::Impl::Find(int handle) const
{
	if (handle < 0) return(-1);
	int index = handle & 0xFF;
	if (index >= SpatialAudio::MAX_EMITTERS) return(-1);
	Emitter const & e = Emitters[index];
	return((e.Used && e.Gen == (unsigned)(handle >> 8)) ? index : -1);
}


/// <summary>
/// The file a sample is read from. The ambient layer's samples live in the Ambient folder beside
/// the game; anything not found there is looked for in the mixfiles and the game folder.
/// </summary>
static std::string Sample_File(std::string const & key)
{
	std::string file_name = key;
	if (file_name.find('.') == std::string::npos) file_name += ".WAV";
	std::string const in_folder = "Ambient\\" + file_name;
	return(CCFileClass(in_folder.c_str()).Is_Available() ? in_folder : file_name);
}


/// <summary>
/// Finds the named sample in the mixfiles or the game folder, and hands its bytes to the
/// audio engine's resource manager, which decodes PCM and ADPCM WAV data on load.
/// </summary>
bool SpatialAudio::Impl::Load_Sample(std::string const & sample)
{
	std::string key = Upper(sample);
	auto found = Samples.find(key);
	if (found != Samples.end()) return(found->second);

	bool ok = false;
	std::string const file_name = Sample_File(key);
	CCFileClass file(file_name.c_str());
	if (file.Is_Available()) {
		int size = file.Size();
		if (size > 0) {
			std::vector<unsigned char> data((size_t)size);
			if (file.Read(data.data(), size) == size) {
				SampleData.push_back(std::move(data));
				std::vector<unsigned char> const & stored = SampleData.back();
				ok = ma_resource_manager_register_encoded_data(ma_engine_get_resource_manager(&Engine), key.c_str(), stored.data(), stored.size()) == MA_SUCCESS;
			}
		}
		file.Close();
	}
	if (!ok) DebugString("SPATIAL: sample %s not available\n", file_name.c_str());
	if (Spawner_Audio_Log()) DebugString("AUDIOREQ played %s %s\n", file_name.c_str(), ok ? "found" : "missing");
	Samples[key] = ok;
	return(ok);
}


/// <summary>
/// Lets go of an emitter's live sound and the filters it plays through.
/// </summary>
void SpatialAudio::Impl::Release(Emitter & e)
{
	ma_sound_uninit(&e.Snd);
	if (e.HasHpf) {
		ma_hpf_node_uninit(&e.Hpf, NULL);
		e.HasHpf = false;
	}
	if (e.HasShelf) {
		ma_loshelf_node_uninit(&e.Shelf, NULL);
		e.HasShelf = false;
	}
	if (e.HasLpf) {
		ma_lpf_node_uninit(&e.Lpf, NULL);
		e.HasLpf = false;
	}
	if (e.HasRef) {
		ma_audio_buffer_ref_uninit(&e.VoiceRef);
		e.HasRef = false;
	}
	e.Real = false;
}


/// <summary>
/// Returns the decoded voice line for a file under the game folder, reading and decoding it
/// on first use. Any WAV miniaudio reads (PCM or IMA ADPCM, any rate) is mixed down to mono.
/// Lines not playing are released, least recently used first, to stay within VOICE_CACHE_BYTES.
/// A file that is missing or bad is remembered and gives NULL from then on.
/// </summary>
std::shared_ptr<VoiceSample> SpatialAudio::Impl::Load_Voice(std::string const & key)
{
	unsigned long long const now = ++VoiceTick;
	auto found = Voices.find(key);
	if (found != Voices.end()) {
		found->second->LastUse = now;
		return(found->second);
	}
	if (VoiceFailed.find(key) != VoiceFailed.end()) return(nullptr);

	std::shared_ptr<VoiceSample> sample;
	std::string const resolved = CCFileClass(key.c_str()).Is_Available() ? key : Sample_File(key);
	CCFileClass file(resolved.c_str());
	if (file.Is_Available()) {
		int const size = file.Size();
		if (size > 44 && size <= 16 * 1024 * 1024) {
			std::vector<unsigned char> data((size_t)size);
			if (file.Read(data.data(), size) == size) {
				ma_decoder_config config = ma_decoder_config_init(ma_format_s16, 1, 0);
				ma_decoder decoder;
				if (ma_decoder_init_memory(data.data(), data.size(), &config, &decoder) == MA_SUCCESS) {
					auto made = std::make_shared<VoiceSample>();
					made->Rate = decoder.outputSampleRate;
					ma_uint64 const most = (ma_uint64)made->Rate * 30;
					short chunk[4096];
					for (;;) {
						ma_uint64 got = 0;
						ma_decoder_read_pcm_frames(&decoder, chunk, 4096, &got);
						if (got == 0) break;
						made->Pcm.insert(made->Pcm.end(), chunk, chunk + got);
						if (made->Pcm.size() >= most) break;
					}
					ma_decoder_uninit(&decoder);
					if (made->Rate >= 4000 && made->Pcm.size() > 64) sample = made;
				}
			}
		}
		file.Close();
	}
	if (Spawner_Audio_Log()) DebugString("AUDIOREQ played %s %s\n", key.c_str(), sample != nullptr ? "found" : "missing");
	if (sample == nullptr) {
		DebugString("SPATIAL: voice %s not available\n", key.c_str());
		if (VoiceFailed.size() < 4096) VoiceFailed.insert(key);
		return(nullptr);
	}

	sample->LastUse = now;
	VoiceBytes += sample->Pcm.size() * sizeof(short);
	Voices[key] = sample;
	while (VoiceBytes > SpatialAudio::VOICE_CACHE_BYTES) {
		auto oldest = Voices.end();
		for (auto it = Voices.begin(); it != Voices.end(); ++it) {
			if (it->second.use_count() > 1) continue;
			if (oldest == Voices.end() || it->second->LastUse < oldest->second->LastUse) oldest = it;
		}
		if (oldest == Voices.end()) break;
		VoiceBytes -= oldest->second->Pcm.size() * sizeof(short);
		Voices.erase(oldest);
	}
	return(sample);
}


/// <summary>
/// The internal profile voice lines play from: flat like the stock responses, or placed like
/// the world sounds. Neither has pitch jitter or Doppler, so a voice always sounds as recorded.
/// </summary>
int SpatialAudio::Impl::Voice_Profile(bool placed)
{
	std::string const key = placed ? "V_PLACED" : "V_FLAT";
	auto found = ProfileIndex.find(key);
	if (found != ProfileIndex.end()) return(found->second);

	Profile p;
	p.Name = key;
	p.Loop = false;
	p.Bus = 2;
	p.VolumeMin = 1.0f;
	p.PitchJitter = 0.0f;
	p.Doppler = 0.0f;
	p.Priority = 90;
	p.FadeIn = 0;
	p.FadeOut = 150;
	p.Range = WorldRange;
	p.Flat = !placed;
	p.NoMuffle = !placed;
	p.Spread = placed ? WorldSpread : 0.0f;
	int const index = (int)Profiles.size();
	ProfileIndex[key] = index;
	Profiles.push_back(p);
	return(index);
}


int SpatialAudio::Impl::Ui_Effect_Profile(void)
{
	std::string const key = "UI_EFFECT";
	auto found = ProfileIndex.find(key);
	if (found != ProfileIndex.end()) return(found->second);

	Profile p;
	p.Name = key;
	p.Loop = false;
	p.Bus = 1;
	p.VolumeMin = 1.0f;
	p.PitchJitter = 0.0f;
	p.Doppler = 0.0f;
	p.Priority = 95;
	p.FadeIn = 0;
	p.FadeOut = 100;
	p.Range = WorldRange;
	p.Flat = true;
	p.NoMuffle = true;
	p.Spread = 0.0f;
	int const index = (int)Profiles.size();
	ProfileIndex[key] = index;
	Profiles.push_back(p);
	return(index);
}


int SpatialAudio::Impl::Start_Wav(SpatialAudio & owner, char const * file, int prof, Coord const * at, float gain, bool radio)
{
	if (file == NULL || file[0] == '\0') return(SpatialAudio::INVALID_EMITTER);
	std::shared_ptr<VoiceSample> sample = Load_Voice(Upper(file));
	if (sample == nullptr) return(SpatialAudio::INVALID_EMITTER);

	int const handle = owner.Start(Profiles[prof].Name.c_str(), at != NULL ? *at : Coord());
	int const index = Find(handle);
	if (index < 0) return(SpatialAudio::INVALID_EMITTER);
	Emitter & e = Emitters[index];
	e.OneShot = true;
	e.Voice = sample;
	e.Radio = radio;
	e.MixGain = std::clamp(gain, 0.0f, 4.0f);
	return(handle);
}


int SpatialAudio::Play_Voice(char const * file, Coord const * at, float gain, bool radio)
{
	if (!Ready || !P->VoiceOk) return(INVALID_EMITTER);
	return(P->Start_Wav(*this, file, P->Voice_Profile(at != NULL), at, gain, radio));
}


int SpatialAudio::Play_Ui_Wav(char const * file, float gain)
{
	if (!Ready || !P->WorldOk) return(INVALID_EMITTER);
	return(P->Start_Wav(*this, file, P->Ui_Effect_Profile(), NULL, gain, false));
}


void SpatialAudio::Set_Voice_Level(float level)
{
	if (Ready) P->VoiceLevel = std::clamp(level, 0.0f, 1.0f);
}


/// <summary>
/// Decodes one of the game's own sound effects (a Westwood .AUD held in memory, 16-bit mono
/// IMA ADPCM, which is what every Tiberian Sun effect is) and hands the result to the audio
/// engine under the given name. Anything else (8-bit, stereo, the older compression) is left
/// to the old sound path. The decoded sound is kept for the rest of the session.
/// </summary>
bool SpatialAudio::Impl::Load_Aud(std::string const & key, void const * data)
{
	auto found = Samples.find(key);
	if (found != Samples.end()) return(found->second);

	bool ok = false;
	if (data != NULL) {
		AUDHeaderType header;
		memcpy(&header, data, sizeof(header));
		bool const sixteen = (header.Flags & 2) != 0;
		bool const stereo = (header.Flags & 1) != 0;
		if (header.Compression == 99 && sixteen && !stereo && header.Rate >= 4000 && header.Size > 8 && header.UncompSize > 2 && header.UncompSize < 64 * 1024 * 1024) {
			static int const _step[89] = {
				7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
				118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876,
				963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
				5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385,
				24623, 27086, 29794, 32767
			};
			static int const _adjust[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

			size_t const want = (size_t)header.UncompSize / 2;
			std::vector<short> pcm;
			pcm.reserve(want);
			unsigned char const * at = (unsigned char const *)data + sizeof(header);
			unsigned char const * const end = at + header.Size;
			int sample = 0;
			int index = 0;
			bool sound = true;

			/*
			**	The data is a run of chunks: compressed size, decoded size, a marker, then the
			**	nibbles (low one first). The decoder's state carries over from chunk to chunk.
			*/
			while (at + 8 <= end && pcm.size() < want) {
				unsigned const csize = at[0] | (at[1] << 8);
				unsigned const marker = at[4] | (at[5] << 8) | (at[6] << 16) | ((unsigned)at[7] << 24);
				at += 8;
				if (marker != 0x0000DEAF || at + csize > end) {
					sound = false;
					break;
				}
				for (unsigned i = 0; i < csize && pcm.size() < want; i++) {
					for (int half = 0; half < 2 && pcm.size() < want; half++) {
						int const code = (half == 0) ? (at[i] & 0x0F) : (at[i] >> 4);
						int const step = _step[index];
						int diff = step >> 3;
						if (code & 1) diff += step >> 2;
						if (code & 2) diff += step >> 1;
						if (code & 4) diff += step;
						sample = (code & 8) ? sample - diff : sample + diff;
						sample = std::clamp(sample, -32768, 32767);
						index = std::clamp(index + _adjust[code & 7], 0, 88);
						pcm.push_back((short)sample);
					}
				}
				at += csize;
			}

			if (sound && pcm.size() > 16) {
				AudData.push_back(std::move(pcm));
				std::vector<short> const & stored = AudData.back();
				ok = ma_resource_manager_register_decoded_data(ma_engine_get_resource_manager(&Engine), key.c_str(), stored.data(), (ma_uint64)stored.size(), ma_format_s16, 1, header.Rate) == MA_SUCCESS;
			}
		}
	}
	if (!ok) DebugString("SPATIAL: %s stays on the old sound path\n", key.c_str());
	Samples[key] = ok;
	return(ok);
}


/// <summary>
/// Plays one of the game's own positional sound effects through this engine, so that it is
/// heard from where it is in the game window (level, tone and left/right) like everything
/// else here, rather than at full level anywhere on screen.
/// </summary>
/// <param name="name">The sound's name in the sound list.</param>
/// <param name="aud">The sound's .AUD data in memory.</param>
/// <param name="volume">The sound's own volume rating (1 = full).</param>
/// <param name="priority">The sound's priority rating from the sound list.</param>
/// <returns>True if the sound was dealt with here (played, or found to be out of earshot or
/// one too many of the same); false if the caller should play it the old way.</returns>
bool SpatialAudio::Play_World(char const * name, void const * aud, Coord const & coord, float volume, int priority, char const * context, bool ambient)
{
	if (!Ready || !P->WorldOk || !P->WorldOn || name == NULL || aud == NULL) return(false);

	/*
	**	A sound shared by several weapons can be swapped for one of them alone: the entry
	**	"SOUND@WEAPON" in [WorldSwap] is used when there is one.
	*/
	std::string bare = Upper(name);
	std::string narrowed;
	if (context != NULL && context[0] != '\0') narrowed = bare + "@" + Upper(context);

	/*
	**	A rapid-fire weapon listed in [WorldLoop] keeps one loop going at the gun for as long as
	**	it keeps firing, instead of a fresh report for every shot.
	*/
	{
		auto loop = (ambient || narrowed.empty()) ? P->WorldLoop.end() : P->WorldLoop.find(narrowed);
		if (!ambient && loop == P->WorldLoop.end()) loop = P->WorldLoop.find(bare);

		// A gun too slow to loop keeps its reports even when its neighbours fire between its shots.
		if (loop != P->WorldLoop.end()) {
			WeaponType const gun = narrowed.empty() ? WEAPON_NONE : WeaponTypeClass::From_Name(context);
			bool const slow = (gun != WEAPON_NONE && Weapons[gun]->ROF > loop->second.Frames);
			if (!slow && P->Play_Sustained(*this, loop->first, loop->second, coord, volume, priority)) return(true);
		}
	}

	if (!narrowed.empty() && P->WorldSwap.find(narrowed) != P->WorldSwap.end()) bare = narrowed;
	std::string const key = (ambient ? "A_" : "W_") + bare;

	int prof;
	auto found = P->ProfileIndex.find(key);
	if (found != P->ProfileIndex.end()) {
		prof = found->second;
	} else {
		Profile p;
		p.Name = key;

		/*
		**	A sound may be played from other samples ([WorldSwap]) in place of the game's own;
		**	if none of those can be loaded, the game's own is used after all.
		*/
		auto swap = P->WorldSwap.find(bare);
		if (swap != P->WorldSwap.end()) {
			for (std::string const & sample : swap->second.second) {
				if (P->Load_Sample(sample)) p.Samples.push_back(Upper(sample));
			}
			if (!p.Samples.empty()) p.Volume = swap->second.first;
		}
		if (p.Samples.empty()) {
			if (!P->Load_Aud(key, aud)) return(false);
			p.Samples.push_back(key);
		}
		p.Sample = p.Samples[0];
		p.Loop = false;
		p.Bus = ambient ? 0 : 1;
		p.VolumeMin = 1.0f;
		p.PitchJitter = 0.025f;
		p.Range = P->WorldRange;
		p.Doppler = 0.0f;
		p.Spread = P->WorldSpread;
		p.Priority = std::clamp(40 + priority, 40, 99);
		p.FadeIn = 0;
		p.FadeOut = 60;
		p.Limit = P->WorldSame;
		auto tuned = P->WorldSounds.find(bare);
		if (tuned != P->WorldSounds.end()) {
			p.Volume *= tuned->second.first;
			if (tuned->second.second > 0) p.Limit = tuned->second.second;
		}
		prof = (int)P->Profiles.size();
		P->ProfileIndex[key] = prof;
		P->Profiles.push_back(p);
	}

	/*
	**	A crowd all doing the same thing at once (a field of units cloaking, a line of guns)
	**	is heard as a few of that sound, not as dozens piled on top of each other.
	*/
	if (!P->Make_Room(*this, prof, true)) return(true);

	int const handle = Start(key.c_str(), coord);
	int const index = P->Find(handle);
	if (index >= 0) {
		P->Emitters[index].OneShot = true;
		P->Emitters[index].MixGain = std::clamp(volume, 0.0f, 4.0f);
		P->Vary_Report(index);
	}
	return(true);
}


/// <summary>
/// Makes room for one more copy of a one-shot profile under its Limit (WorldShots::Make_Room): the
/// cap counts copies still in their report, and when it is reached the oldest, quietest copy is
/// faded out (the profile's FadeOut) for the new one.
/// </summary>
/// <param name="shared_samples">Profiles swapped to the same samples (the three reports of one
/// weapon) count as one sound.</param>
/// <returns>False if the new copy should not play: every copy is too new to cut.</returns>
bool SpatialAudio::Impl::Make_Room(SpatialAudio & owner, int prof, bool shared_samples)
{
	int const limit = Profiles[prof].Limit;
	if (limit <= 0) return(true);

	long long const now = Now();
	WorldShots::Copy copies[SpatialAudio::MAX_EMITTERS];
	int handles[SpatialAudio::MAX_EMITTERS];
	int count = 0;
	for (int i = 0; i < SpatialAudio::MAX_EMITTERS; i++) {
		Emitter const & e = Emitters[i];
		if (!e.Used || e.Stopping) continue;
		int const other = e.Prof;
		bool same = (other == prof);
		if (!same && shared_samples && other >= 0 && other < (int)Profiles.size()) {
			Profile const & o = Profiles[other];
			same = (o.Limit == limit && !o.Loop && o.Samples == Profiles[prof].Samples);
		}
		if (!same) continue;
		copies[count].AgeMs = now - e.Started - e.StartDelay;
		copies[count].Level = (e.Audibility > 0.0f) ? e.Audibility : Profiles[other].Volume * e.MixGain;
		handles[count] = (int)((e.Gen << 8) | (unsigned)i);
		count++;
	}

	WorldShots::Choice const choice = WorldShots::Make_Room(copies, count, limit);
	if (choice.What == WorldShots::Verdict::Drop) return(false);
	if (choice.What == WorldShots::Verdict::Steal) owner.Stop(handles[choice.Victim]);
	return(true);
}


/// <summary>
/// Gives one report its own small level change and start delay from this file's random numbers
/// (never the simulation's), so copies of one sample fired together do not stack in step.
/// </summary>
void SpatialAudio::Impl::Vary_Report(int index)
{
	Emitter & e = Emitters[index];
	e.MixGain = std::clamp(e.MixGain * WorldShots::Level_Variation(Rand01()), 0.0f, 4.0f);
	e.StartDelay = WorldShots::Start_Delay_Ms(Rand01());
}


/// <summary>
/// Plays one shot of a [WorldLoop] weapon: refreshes the loop already running at that gun, or
/// starts one when this shot follows the gun's previous one within the entry's game frames.
/// Gaps are counted in game frames, so a gun reads as continuous or not the same way at every
/// game speed. The loop fades out once the gun has been silent for that many frames, or for
/// SUSTAIN_PAUSE_MS of real time (the game is paused).
/// </summary>
/// <returns>False if the shot should play as an ordinary report: the gun's first shot after a
/// pause, or the loop sample cannot be loaded.</returns>
bool SpatialAudio::Impl::Play_Sustained(SpatialAudio & owner, std::string const & bare, SustainedFire const & fire, Coord const & coord, float volume, int priority)
{
	if (!Load_Sample(fire.Sample)) return(false);

	std::string const key = "L_" + bare;
	int prof;
	auto found = ProfileIndex.find(key);
	if (found != ProfileIndex.end()) {
		prof = found->second;
	} else {
		Profile p;
		p.Name = key;
		p.Sample = Upper(fire.Sample);
		p.Samples.push_back(p.Sample);
		p.Loop = true;
		p.Volume = fire.Level;
		p.Bus = 1;
		p.VolumeMin = 1.0f;
		p.PitchJitter = 0.03f;
		p.Range = WorldRange;
		p.Doppler = 0.0f;
		p.Spread = WorldSpread;
		p.Priority = std::clamp(40 + priority, 40, 99);
		p.FadeIn = 30;
		p.FadeOut = 160;
		p.Limit = WorldSame;
		prof = (int)Profiles.size();
		ProfileIndex[key] = prof;
		Profiles.push_back(p);
	}

	// Both barrels of a tower, and a gun that turns, stay one loop.
	static int const MERGE_LEPTONS = 256;
	long long const now = Now();
	int same = 0;
	for (int i = 0; i < SpatialAudio::MAX_EMITTERS; i++) {
		Emitter & e = Emitters[i];
		if (!e.Used || e.Stopping || e.Prof != prof) continue;
		if (e.Real || e.LastDist < 0.0f) same++;	// A loop out of earshot does not use up the cap.
		if (std::abs(e.Pos.X - coord.X) > MERGE_LEPTONS || std::abs(e.Pos.Y - coord.Y) > MERGE_LEPTONS) continue;
		e.HoldFrame = Frame + fire.Frames;
		e.LastFire = now;
		e.MixGain = std::clamp(volume, 0.0f, 4.0f);
		e.Pos = coord;	// A gun that fires on the move keeps its loop.
		if (e.ShotFrame != Frame) {
			e.ShotFrame = Frame;
			Play_Sustained_Shot(owner, bare, fire, coord, volume, priority);
		}
		return(true);
	}

	/*
	**	No loop here yet. A shot with no earlier one from this gun within the hold frames plays as
	**	an ordinary report (so a gun that fires slowly sounds as before); the next shot that
	**	follows soon enough starts the loop. Shots of one volley (both barrels) do not count.
	*/
	for (size_t k = 0; k < RecentShots.size(); ) {
		int const age = Frame - RecentShots[k].Frame;
		if (age < 0 || age > fire.Frames * 4) {
			RecentShots.erase(RecentShots.begin() + k);
		} else {
			k++;
		}
	}
	int recent = -1;
	for (size_t k = 0; k < RecentShots.size(); k++) {
		RecentShot const & r = RecentShots[k];
		if (r.Prof == prof && std::abs(r.Pos.X - coord.X) <= MERGE_LEPTONS && std::abs(r.Pos.Y - coord.Y) <= MERGE_LEPTONS) {
			recent = (int)k;
			break;
		}
	}
	int const gap = (recent >= 0) ? Frame - RecentShots[recent].Frame : -1;
	if (gap < 0 || gap > fire.Frames) {
		if (recent >= 0) {
			RecentShots[recent].Frame = Frame;
			RecentShots[recent].Pos = coord;
			RecentShots[recent].Capped = false;
		} else if (RecentShots.size() < 64) {
			RecentShots.push_back(RecentShot{ prof, coord, Frame, false });
		}
		return(false);
	}
	if (gap == 0) return(RecentShots[recent].Capped);
	if (Profiles[prof].Limit > 0 && same >= Profiles[prof].Limit) {
		// Kept as the gun's last shot, or its next volley would count as a first shot and play a report.
		RecentShots[recent].Frame = Frame;
		RecentShots[recent].Capped = true;
		return(true);
	}
	RecentShots.erase(RecentShots.begin() + recent);

	int const index = Find(owner.Start(key.c_str(), coord));
	if (index >= 0) {
		Emitters[index].MixGain = std::clamp(volume, 0.0f, 4.0f);
		Emitters[index].Sustained = true;
		Emitters[index].HoldFrame = Frame + fire.Frames;
		Emitters[index].LastFire = now;
		Emitters[index].ShotFrame = Frame;
		Play_Sustained_Shot(owner, bare, fire, coord, volume, priority);
	}
	return(true);
}


/// <summary>
/// Plays the [WorldLoop] entry's shot sample once at the gun, for an entry that names one.
/// The world cap applies, so a line of towers firing together is heard as a few rounds.
/// </summary>
void SpatialAudio::Impl::Play_Sustained_Shot(SpatialAudio & owner, std::string const & bare, SustainedFire const & fire, Coord const & coord, float volume, int priority)
{
	if (fire.Shot.empty() || !Load_Sample(fire.Shot)) return;

	std::string const key = "S_" + bare;
	int prof;
	auto found = ProfileIndex.find(key);
	if (found != ProfileIndex.end()) {
		prof = found->second;
	} else {
		Profile p;
		p.Name = key;
		p.Sample = Upper(fire.Shot);
		p.Samples.push_back(p.Sample);
		p.Loop = false;
		p.Volume = fire.ShotLevel;
		p.Bus = 1;
		p.VolumeMin = 1.0f;
		p.PitchJitter = 0.04f;
		p.Range = WorldRange;
		p.Doppler = 0.0f;
		p.Spread = WorldSpread;
		p.Priority = std::clamp(40 + priority, 40, 99);
		p.FadeIn = 0;
		p.FadeOut = 60;
		p.Limit = WorldSame;
		prof = (int)Profiles.size();
		ProfileIndex[key] = prof;
		Profiles.push_back(p);
	}

	if (!Make_Room(owner, prof, false)) return;

	int const index = Find(owner.Start(key.c_str(), coord));
	if (index >= 0) {
		Emitters[index].OneShot = true;
		Emitters[index].MixGain = std::clamp(volume, 0.0f, 4.0f);
		Vary_Report(index);
	}
}


/// <summary>
/// The part of the drawn view on screen under the camera zoom (observerzoom.h): its offset from
/// the view's top left and its size, view pixels.
/// </summary>
static void Shown_View(float & x, float & y, float & w, float & h)
{
	Camera_Zoom_Shown(x, y, w, h);
	x -= (float)TacticalRect.X;
	y -= (float)TacticalRect.Y;
}


/// <summary>
/// What listener distances are divided by at the shown camera zoom.
/// </summary>
static float Zoom_Closer(float power)
{
	// With the option off an observer's whole steps sound as they did before the camera zoom.
	return(power > 0.0f && Options.CameraZoom ? std::pow(Camera_Zoom(), power) : 1.0f);
}


/// <summary>
/// Works out how a sound at a place is heard from the listener: its level (0..1) and its
/// left/right pan (-1..1). The old sound path uses this for the few effects that cannot be
/// played here, so that they are placed the same way.
/// </summary>
/// <returns>False if the place is out of earshot.</returns>
bool SpatialAudio::Place(Coord const & coord, float & gain, float & pan) const
{
	gain = 1.0f;
	pan = 0.0f;
	if (!Ready || TacticalMap == NULL || TacticalRect.Width <= 0 || TacticalRect.Height <= 0) return(true);

	Point2D pixel;
	TacticalMap->Coord_To_Pixel(coord, pixel);
	float sx, sy, w, h;
	Shown_View(sx, sy, w, h);
	float const px = (float)pixel.X - sx;
	float const py = (float)pixel.Y - sy;
	float const dx = (px < 0.0f) ? -px : ((px > w) ? px - w : 0.0f);
	float const dy = (py < 0.0f) ? -py : ((py > h) ? py - h : 0.0f);
	float const outside = std::sqrt(dx * dx + dy * dy);
	if (outside >= P->WorldRange) return(false);

	float const half = w * 0.5f;
	float const ux = (px - half) / half;
	float const uy = (py - h * 0.5f * (1.0f + P->ListenerY)) / half;
	float const away = std::sqrt(ux * ux + uy * uy + P->Height * P->Height) / Zoom_Closer(P->ZoomCloser) / P->RollOff;
	float const t = outside / P->WorldRange;
	gain = (1.0f - t * t) / (1.0f + away * away) * P->WorldLevel;
	pan = std::clamp(ux * P->PanWidth, -1.0f, 1.0f);
	return(true);
}


void SpatialAudio::Impl::Free_Emitter(int index)
{
	Emitter & e = Emitters[index];
	if (e.Real) Release(e);
	e.Voice.reset();
	e.Used = false;
}


bool SpatialAudio::Impl::Make_Real(Emitter & e)
{
	Profile const & p = Profiles[e.Prof];
	ma_sound_group * bus = (p.Bus == 1 && WorldOk) ? &WorldGroup : &Group;
	if (e.Voice != nullptr) {
		if (p.Bus == 1) {
			if (!WorldOk) return(false);
		} else {
			if (!VoiceOk) return(false);
			bus = (e.Radio && RadioOk) ? &RadioGroup : &VoiceGroup;
		}
		if (ma_audio_buffer_ref_init(ma_format_s16, 1, e.Voice->Pcm.data(), (ma_uint64)e.Voice->Pcm.size(), &e.VoiceRef) != MA_SUCCESS) {
			return(false);
		}
		e.VoiceRef.sampleRate = e.Voice->Rate;
		e.HasRef = true;
		if (ma_sound_init_from_data_source(&Engine, &e.VoiceRef, 0, bus, &e.Snd) != MA_SUCCESS) {
			ma_audio_buffer_ref_uninit(&e.VoiceRef);
			e.HasRef = false;
			return(false);
		}
	} else {
		std::string const & sample = (e.Pick >= 0 && e.Pick < (int)p.Samples.size()) ? p.Samples[e.Pick] : p.Sample;
		if (!Load_Sample(sample)) return(false);
		std::string key = Upper(sample);
		if (ma_sound_init_from_file(&Engine, key.c_str(), MA_SOUND_FLAG_DECODE, bus, NULL, &e.Snd) != MA_SUCCESS) {
			return(false);
		}
	}
	/*
	**	Placement is worked out by the update (level, tone and left/right pan from where the
	**	sound sits in the game window), so the engine's own 3D spatializer is not used.
	*/
	ma_sound_set_spatialization_enabled(&e.Snd, MA_FALSE);
	ma_sound_set_looping(&e.Snd, (p.Loop && !e.OneShot) ? MA_TRUE : MA_FALSE);
	ma_sound_set_volume(&e.Snd, 0.0f);
	/*
	**	A loop starts at a random point, so that several emitters of the same sample never
	**	play in step with each other (which sounds hollow and phasey).
	*/
	if (p.Loop && !e.OneShot) {
		ma_uint64 frames = 0;
		if (ma_sound_get_length_in_pcm_frames(&e.Snd, &frames) == MA_SUCCESS && frames > 64) {
			ma_sound_seek_to_pcm_frame(&e.Snd, (ma_uint64)(Rand01() * (float)(frames - 1)));
		}
	}
	/*
	**	A sliced one-shot plays a short piece from somewhere in the sample and is then faded.
	*/
	e.SliceEnd = 0;
	if (e.OneShot && p.Slice > 0) {
		ma_uint64 frames = 0;
		if (ma_sound_get_length_in_pcm_frames(&e.Snd, &frames) == MA_SUCCESS && frames > 64) {
			ma_sound_seek_to_pcm_frame(&e.Snd, (ma_uint64)(Rand01() * (float)frames * 0.8f));
		}
		e.SliceEnd = Now() + p.Slice;
	}
	/*
	**	The sound plays through its own small chain of filters on the way to the group:
	**	an optional high-pass and low shelf from the profile, then a low-pass that the update
	**	closes down with distance and weather. If a filter cannot be made the sound simply
	**	plays without it.
	*/
	{
		ma_node_graph * graph = ma_engine_get_node_graph(&Engine);
		ma_uint32 const channels = ma_engine_get_channels(&Engine);
		ma_uint32 const rate = ma_engine_get_sample_rate(&Engine);
		ma_node * next = (ma_node *)bus;
		e.HasLpf = false;
		e.HasHpf = false;
		e.HasShelf = false;

		ma_lpf_node_config lpf = ma_lpf_node_config_init(channels, rate, 18000.0, 2);
		if (ma_lpf_node_init(graph, &lpf, NULL, &e.Lpf) == MA_SUCCESS) {
			e.HasLpf = true;
			e.CutNow = 18000.0f;
			ma_node_attach_output_bus(&e.Lpf, 0, next, 0);
			next = (ma_node *)&e.Lpf;
		}
		if (p.Bass != 0.0f) {
			ma_loshelf_node_config shelf = ma_loshelf_node_config_init(channels, rate, p.Bass, 0.707, 160.0);
			if (ma_loshelf_node_init(graph, &shelf, NULL, &e.Shelf) == MA_SUCCESS) {
				e.HasShelf = true;
				ma_node_attach_output_bus(&e.Shelf, 0, next, 0);
				next = (ma_node *)&e.Shelf;
			}
		}
		if (p.HighPass > 0.0f) {
			ma_hpf_node_config hpf = ma_hpf_node_config_init(channels, rate, p.HighPass, 2);
			if (ma_hpf_node_init(graph, &hpf, NULL, &e.Hpf) == MA_SUCCESS) {
				e.HasHpf = true;
				ma_node_attach_output_bus(&e.Hpf, 0, next, 0);
				next = (ma_node *)&e.Hpf;
			}
		}
		if (next != (ma_node *)bus) ma_node_attach_output_bus(&e.Snd, 0, next, 0);
	}

	if (p.FadeIn > 0) ma_sound_set_fade_in_milliseconds(&e.Snd, 0.0f, 1.0f, (ma_uint64)p.FadeIn);
	if (e.StartDelay > 0) ma_sound_set_start_time_in_milliseconds(&e.Snd, ma_engine_get_time_in_milliseconds(&Engine) + (ma_uint64)e.StartDelay);
	float seconds = 0.0f;
	if (e.OneShot && ma_sound_get_length_in_seconds(&e.Snd, &seconds) == MA_SUCCESS) e.LengthMs = (int)(seconds * 1000.0f);
	if (ma_sound_start(&e.Snd) != MA_SUCCESS) {
		Release(e);
		return(false);
	}
	e.Real = true;
	return(true);
}


void SpatialAudio::Impl::Make_Virtual(Emitter & e)
{
	if (e.Real) Release(e);
}


/// <summary>
/// Routes the effects bus to the output both directly and through the shared outdoor tail.
/// If any node cannot be made the bus stays connected straight to the output.
/// </summary>
void SpatialAudio::Impl::Build_World_Tail(void)
{
	ma_node_graph * graph = ma_engine_get_node_graph(&Engine);
	ma_uint32 const channels = ma_engine_get_channels(&Engine);
	ma_uint32 const rate = ma_engine_get_sample_rate(&Engine);

	ma_splitter_node_config split = ma_splitter_node_config_init(channels);
	if (ma_splitter_node_init(graph, &split, NULL, &WetSplit) != MA_SUCCESS) return;

	ma_hpf_node_config hpf = ma_hpf_node_config_init(channels, rate, 180.0, 2);
	ma_delay_node_config delayA = ma_delay_node_config_init(channels, rate, rate * 41 / 1000, 0.35f);
	// miniaudio's dry scales the input fed into the delay line, so it must stay 1; delayStart drops the undelayed copy.
	delayA.delay.wet = 0.7f;
	delayA.delay.delayStart = MA_TRUE;
	ma_delay_node_config delayB = ma_delay_node_config_init(channels, rate, rate * 97 / 1000, 0.3f);
	delayB.delay.wet = 0.6f;
	delayB.delay.dry = 1.0f;
	ma_lpf_node_config lpf = ma_lpf_node_config_init(channels, rate, 3200.0, 2);

	bool ok = ma_hpf_node_init(graph, &hpf, NULL, &WetHpf) == MA_SUCCESS;
	if (!ok) {
		ma_splitter_node_uninit(&WetSplit, NULL);
		return;
	}
	if (ma_delay_node_init(graph, &delayA, NULL, &WetDelayA) != MA_SUCCESS) {
		ma_hpf_node_uninit(&WetHpf, NULL);
		ma_splitter_node_uninit(&WetSplit, NULL);
		return;
	}
	if (ma_delay_node_init(graph, &delayB, NULL, &WetDelayB) != MA_SUCCESS) {
		ma_delay_node_uninit(&WetDelayA, NULL);
		ma_hpf_node_uninit(&WetHpf, NULL);
		ma_splitter_node_uninit(&WetSplit, NULL);
		return;
	}
	if (ma_lpf_node_init(graph, &lpf, NULL, &WetLpf) != MA_SUCCESS) {
		ma_delay_node_uninit(&WetDelayB, NULL);
		ma_delay_node_uninit(&WetDelayA, NULL);
		ma_hpf_node_uninit(&WetHpf, NULL);
		ma_splitter_node_uninit(&WetSplit, NULL);
		return;
	}

	ma_node * const end = ma_node_graph_get_endpoint(graph);
	ma_node_attach_output_bus(&WorldGroup, 0, &WetSplit, 0);
	ma_node_attach_output_bus(&WetSplit, 0, end, 0);
	ma_node_attach_output_bus(&WetSplit, 1, &WetHpf, 0);
	ma_node_attach_output_bus(&WetHpf, 0, &WetDelayA, 0);
	ma_node_attach_output_bus(&WetDelayA, 0, &WetDelayB, 0);
	ma_node_attach_output_bus(&WetDelayB, 0, &WetLpf, 0);
	ma_node_attach_output_bus(&WetLpf, 0, end, 0);
	ma_node_set_output_bus_volume(&WetLpf, 0, WorldReverb);
	WetOk = true;
}


/// <summary>
/// Routes a second voice group through the ion storm stage to the output. If either cannot be made,
/// radio voices play on the plain voice bus.
/// </summary>
void SpatialAudio::Impl::Build_Radio_Bus(void)
{
	ma_node_graph * graph = ma_engine_get_node_graph(&Engine);
	RadioNode.Channels = ma_engine_get_channels(&Engine);
	RadioNode.Rate = ma_engine_get_sample_rate(&Engine);
	RadioNode.State.Reset(Ion_Radio_Seed(0x5A17u));
	RadioNode.State.LineLeft = 1;

	ma_uint32 const channels = RadioNode.Channels;
	ma_node_config config = ma_node_config_init();
	config.vtable = &IonRadioNodeVtable;
	config.pInputChannels = &channels;
	config.pOutputChannels = &channels;
	if (ma_node_init(graph, &config, NULL, &RadioNode.Base) != MA_SUCCESS) return;
	if (ma_sound_group_init(&Engine, 0, NULL, &RadioGroup) != MA_SUCCESS) {
		ma_node_uninit(&RadioNode.Base, NULL);
		return;
	}
	ma_node_attach_output_bus(&RadioNode.Base, 0, ma_node_graph_get_endpoint(graph), 0);
	ma_node_attach_output_bus(&RadioGroup, 0, &RadioNode.Base, 0);
	RadioOk = true;
}


bool SpatialAudio::Init(bool no_device)
{
	if (Ready) return(true);

	P = new Impl;
	ma_engine_config config = ma_engine_config_init();
	config.channels = 2;
	config.listenerCount = 1;
	config.gainSmoothTimeInMilliseconds = 25;
	if (no_device) {
		config.noDevice = MA_TRUE;
		config.sampleRate = 48000;
	}
	if (ma_engine_init(&config, &P->Engine) != MA_SUCCESS) {
		DebugString("SPATIAL: audio engine failed to start\n");
		delete P;
		P = NULL;
		return(false);
	}
	P->EngineOk = true;
	if (ma_sound_group_init(&P->Engine, 0, NULL, &P->Group) == MA_SUCCESS) P->GroupOk = true;
	if (ma_sound_group_init(&P->Engine, 0, NULL, &P->WorldGroup) == MA_SUCCESS) P->WorldOk = true;
	if (P->WorldOk) P->Build_World_Tail();
	if (ma_sound_group_init(&P->Engine, 0, NULL, &P->VoiceGroup) == MA_SUCCESS) P->VoiceOk = true;
	if (P->VoiceOk) P->Build_Radio_Bus();

	ma_engine_listener_set_position(&P->Engine, 0, 0.0f, 0.0f, 0.0f);
	ma_engine_listener_set_direction(&P->Engine, 0, 0.0f, 0.0f, -1.0f);
	ma_engine_listener_set_world_up(&P->Engine, 0, 0.0f, 1.0f, 0.0f);

	P->LastUpdate = std::chrono::steady_clock::now();
	Ready = true;
	Load_Profiles();
	DebugString("SPATIAL: audio engine started, %d profiles\n", (int)P->Profiles.size());
	return(true);
}


void SpatialAudio::Shutdown(void)
{
	if (!Ready || P == NULL) return;
	Ready = false;
	for (int i = 0; i < MAX_EMITTERS; i++) {
		if (P->Emitters[i].Used) P->Free_Emitter(i);
	}
	if (P->WorldOk) ma_sound_group_uninit(&P->WorldGroup);
	if (P->RadioOk) {
		ma_sound_group_uninit(&P->RadioGroup);
		ma_node_uninit(&P->RadioNode.Base, NULL);
		P->RadioOk = false;
	}
	if (P->VoiceOk) ma_sound_group_uninit(&P->VoiceGroup);
	if (P->WetOk) {
		ma_lpf_node_uninit(&P->WetLpf, NULL);
		ma_delay_node_uninit(&P->WetDelayB, NULL);
		ma_delay_node_uninit(&P->WetDelayA, NULL);
		ma_hpf_node_uninit(&P->WetHpf, NULL);
		ma_splitter_node_uninit(&P->WetSplit, NULL);
		P->WetOk = false;
	}
	if (P->GroupOk) ma_sound_group_uninit(&P->Group);
	if (P->EngineOk) ma_engine_uninit(&P->Engine);
	delete P;
	P = NULL;
	RealVoices = 0;
	LiveEmitters = 0;
}


/// <summary>
/// Reads the sound profiles from SPATIAL.INI. The [Profiles] section lists the profile
/// names, and each name has a section of its own with the settings. An absent file just
/// leaves the profile list empty.
/// </summary>
int SpatialAudio::Load_Profiles(void)
{
	if (!Ready) return(0);
	Stop_All();
	P->Profiles.clear();
	P->ProfileIndex.clear();
	P->TestProfile.clear();

	CCFileClass file("SPATIAL.INI");
	if (!file.Is_Available()) return(0);
	CCINIClass ini;
	if (!ini.Load(file, false)) return(0);

	char buffer[64];
	if (ini.Get_String("Settings", "TestProfile", "", buffer, sizeof(buffer)) > 0) P->TestProfile = buffer;

	char const * const L = "Listener";
	P->ListenerY = std::clamp((float)ini.Get_Float(L, "Below", P->ListenerY), -1.0f, 1.0f);
	P->Height = std::clamp((float)ini.Get_Float(L, "Height", P->Height), 0.05f, 4.0f);
	P->RollOff = std::clamp((float)ini.Get_Float(L, "RollOff", P->RollOff), 0.05f, 10.0f);
	P->NearCut = std::clamp((float)ini.Get_Float(L, "NearCut", P->NearCut), 500.0f, 18000.0f);
	P->FarCut = std::clamp((float)ini.Get_Float(L, "FarCut", P->FarCut), 200.0f, 18000.0f);
	P->FarDist = std::clamp((float)ini.Get_Float(L, "FarDist", P->FarDist), 0.2f, 20.0f);
	P->PanWidth = std::clamp((float)ini.Get_Float(L, "PanWidth", P->PanWidth), 0.0f, 1.0f);
	P->Budget = std::clamp((float)ini.Get_Float(L, "Budget", P->Budget), 0.05f, 20.0f);
	P->ZoomCloser = std::clamp((float)ini.Get_Float(L, "ZoomCloser", P->ZoomCloser), 0.0f, 1.0f);

	/*
	**	[World]: the game's own sound effects. [WorldSounds]: "NAME=Level,Limit" for the ones
	**	that need taming (the cloak and the gates were far too loud at full level).
	*/
	char const * const W = "World";
	P->WorldOn = ini.Get_Bool(W, "Divert", P->WorldOn);
	P->WorldLevel = std::clamp((float)ini.Get_Float(W, "Level", P->WorldLevel), 0.0f, 4.0f);
	P->WorldNearCut = std::clamp((float)ini.Get_Float(W, "NearCut", P->WorldNearCut), 500.0f, 18000.0f);
	P->WorldSpread = std::clamp((float)ini.Get_Float(W, "Spread", P->WorldSpread), 0.0f, 1.0f);
	P->WorldReverb = std::clamp((float)ini.Get_Float(W, "Reverb", P->WorldReverb), 0.0f, 1.0f);
	if (P->WetOk) ma_node_set_output_bus_volume(&P->WetLpf, 0, P->WorldReverb);
	P->WorldBudget = std::clamp((float)ini.Get_Float(W, "Budget", P->WorldBudget), 0.05f, 50.0f);
	P->WorldRange = std::clamp((float)ini.Get_Float(W, "Range", P->WorldRange), 100.0f, 20000.0f);
	P->WorldSame = std::clamp(ini.Get_Int(W, "SameSound", P->WorldSame), 0, 64);
	P->WorldSounds.clear();
	int const tuned = ini.Entry_Count("WorldSounds");
	for (int i = 0; i < tuned; i++) {
		char const * entry = ini.Get_Entry("WorldSounds", i);
		char value[64];
		if (entry == NULL || ini.Get_String("WorldSounds", entry, "", value, sizeof(value)) <= 0) continue;
		float level = (float)atof(value);
		int limit = 0;
		char const * comma = strchr(value, ',');
		if (comma != NULL) limit = atoi(comma + 1);
		P->WorldSounds[Upper(entry)] = std::make_pair(std::clamp(level, 0.0f, 4.0f), std::max(limit, 0));
	}

	/*
	**	[WorldSwap]: "NAME=Level,sample,sample..." plays other samples in place of a game sound.
	*/
	P->WorldSwap.clear();
	int const swaps = ini.Entry_Count("WorldSwap");
	for (int i = 0; i < swaps; i++) {
		char const * entry = ini.Get_Entry("WorldSwap", i);
		char value[512];
		if (entry == NULL || ini.Get_String("WorldSwap", entry, "", value, sizeof(value)) <= 0) continue;
		std::vector<std::string> names;
		float level = 1.0f;
		int field = 0;
		for (char * token = strtok(value, ","); token != NULL; token = strtok(NULL, ","), field++) {
			std::string one(token);
			size_t const a = one.find_first_not_of(" \t");
			size_t const b = one.find_last_not_of(" \t");
			if (a == std::string::npos) continue;
			one = one.substr(a, b - a + 1);
			if (field == 0) {
				level = std::clamp((float)atof(one.c_str()), 0.0f, 4.0f);
			} else {
				names.push_back(one);
			}
		}
		if (!names.empty()) P->WorldSwap[Upper(entry)] = std::make_pair(level, names);
	}

	/*
	**	[WorldLoop]: "NAME=Level,loop sample,Frames" plays a loop for as long as a weapon keeps
	**	firing, shots at most Frames game frames apart (NAME@WEAPON for one weapon alone).
	*/
	P->WorldLoop.clear();
	int const loops = ini.Entry_Count("WorldLoop");
	for (int i = 0; i < loops; i++) {
		char const * entry = ini.Get_Entry("WorldLoop", i);
		char value[256];
		if (entry == NULL || ini.Get_String("WorldLoop", entry, "", value, sizeof(value)) <= 0) continue;
		Impl::SustainedFire fire;
		int field = 0;
		for (char * token = strtok(value, ","); token != NULL; token = strtok(NULL, ","), field++) {
			std::string one(token);
			size_t const a = one.find_first_not_of(" \t");
			size_t const b = one.find_last_not_of(" \t");
			if (a == std::string::npos) continue;
			one = one.substr(a, b - a + 1);
			if (field == 0) {
				fire.Level = std::clamp((float)atof(one.c_str()), 0.0f, 4.0f);
			} else if (field == 1) {
				fire.Sample = one;
			} else if (field == 2) {
				fire.Frames = std::clamp(atoi(one.c_str()), 1, 60);
			} else if (field == 3) {
				fire.Shot = one;
			} else if (field == 4) {
				fire.ShotLevel = std::clamp((float)atof(one.c_str()), 0.0f, 4.0f);
			}
		}
		if (!fire.Sample.empty()) P->WorldLoop[Upper(entry)] = fire;
	}

	char const * const LIST = "Profiles";
	int count = ini.Entry_Count(LIST);
	for (int i = 0; i < count && (int)P->Profiles.size() < MAX_PROFILES; i++) {
		if (ini.Get_String(LIST, ini.Get_Entry(LIST, i), "", buffer, sizeof(buffer)) <= 0) continue;
		Profile p;
		p.Name = buffer;
		char const * s = buffer;
		/*
		**	Sample may be a comma separated list; each start of the sound then plays one of
		**	them at random (footsteps, so that no two steps in a row need sound alike).
		*/
		char sample[512];
		ini.Get_String(s, "Sample", s, sample, sizeof(sample));
		{
			std::string list = sample;
			size_t at = 0;
			for (;;) {
				size_t comma = list.find(',', at);
				std::string one = list.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
				size_t a = one.find_first_not_of(" \t");
				size_t b = one.find_last_not_of(" \t");
				if (a != std::string::npos) p.Samples.push_back(one.substr(a, b - a + 1));
				if (comma == std::string::npos) break;
				at = comma + 1;
			}
		}
		p.Sample = p.Samples.empty() ? std::string(s) : p.Samples[0];
		p.Loop = ini.Get_Bool(s, "Loop", p.Loop);
		p.Volume = ini.Get_Float(s, "Volume", p.Volume);
		p.VolumeMin = ini.Get_Float(s, "VolumeMin", p.VolumeMin);
		p.PitchMin = ini.Get_Float(s, "PitchMin", p.PitchMin);
		p.PitchMax = ini.Get_Float(s, "PitchMax", p.PitchMax);
		p.PitchJitter = ini.Get_Float(s, "PitchJitter", p.PitchJitter);
		p.Range = ini.Get_Float(s, "Range", p.Range);
		p.Falloff = std::max(1.0f, (float)ini.Get_Float(s, "Falloff", p.Falloff));
		p.Doppler = ini.Get_Float(s, "Doppler", p.Doppler);
		p.Priority = ini.Get_Int(s, "Priority", p.Priority);
		p.FadeIn = ini.Get_Int(s, "FadeIn", p.FadeIn);
		p.FadeOut = ini.Get_Int(s, "FadeOut", p.FadeOut);
		p.Slice = ini.Get_Int(s, "Slice", p.Slice);
		p.Cutoff = (float)ini.Get_Float(s, "Cutoff", p.Cutoff);
		p.DistanceCut = std::max(200.0f, (float)ini.Get_Float(s, "DistanceCut", p.DistanceCut));
		p.HighPass = (float)ini.Get_Float(s, "HighPass", p.HighPass);
		p.Bass = std::clamp((float)ini.Get_Float(s, "Bass", p.Bass), -12.0f, 12.0f);
		p.Spread = std::clamp((float)ini.Get_Float(s, "Spread", p.Spread), 0.0f, 1.0f);
		p.EchoMs = ini.Get_Int(s, "EchoMs", p.EchoMs);
		p.EchoLevel = std::clamp((float)ini.Get_Float(s, "EchoLevel", p.EchoLevel), 0.0f, 1.0f);
		p.NoMuffle = ini.Get_Bool(s, "NoMuffle", p.NoMuffle);
		p.Flat = ini.Get_Bool(s, "Flat", p.Flat);
		if (ini.Get_Bool(s, "Effect", false)) p.Bus = 1;	// Heard at the Effects volume, with the game's own sounds.
		P->ProfileIndex[Upper(p.Name)] = (int)P->Profiles.size();
		P->Profiles.push_back(p);
	}
	return((int)P->Profiles.size());
}


int SpatialAudio::Start(char const * profile, Coord const & coord, SourceFn source, void * user)
{
	if (!Ready || profile == NULL) return(INVALID_EMITTER);
	auto found = P->ProfileIndex.find(Upper(profile));
	if (found == P->ProfileIndex.end()) return(INVALID_EMITTER);

	for (int i = 0; i < MAX_EMITTERS; i++) {
		Emitter & e = P->Emitters[i];
		if (e.Used) continue;
		Profile const & p = P->Profiles[found->second];
		e.Used = true;
		e.Real = false;
		e.Stopping = false;
		e.OneShot = !p.Loop;
		e.Gen = (P->NextGen++) & 0x7FFFFF;
		e.Prof = found->second;
		e.Pick = p.Samples.empty() ? 0 : std::min((int)(Rand01() * (float)p.Samples.size()), (int)p.Samples.size() - 1);
		e.Pos = coord;
		e.Intensity = 1.0f;
		e.Src = source;
		e.User = user;
		e.Jitter = 1.0f + (Rand01() * 2.0f - 1.0f) * p.PitchJitter;
		e.MixGain = 1.0f;
		e.MixPitch = 1.0f;
		e.Audibility = 0.0f;
		e.Gain = 0.0f;
		e.LastDist = -1.0f;
		e.DopplerPitch = 1.0f;
		e.StopAt = 0;
		e.Started = P->Now();
		e.StartDelay = 0;
		e.LengthMs = 0;
		e.SliceEnd = 0;
		e.Sustained = false;
		e.HoldFrame = 0;
		e.LastFire = 0;
		e.MixCut = 1.0f;
		e.CutTarget = 18000.0f;
		e.Voice.reset();
		LiveEmitters++;
		int const handle = (int)((e.Gen << 8) | (unsigned)i);
		/*
		**	A one-shot that asks for an echo gets a single quieter, duller repeat a moment later.
		*/
		if (!p.Loop && p.EchoMs > 0 && !P->StartingEcho && P->Echoes.size() < 32) {
			Echo echo;
			echo.At = P->Now() + p.EchoMs;
			echo.Prof = found->second;
			echo.Pos = coord;
			echo.Source = handle;
			echo.Gain = 1.0f;
			echo.Pitch = 1.0f;
			P->Echoes.push_back(echo);
		}
		return(handle);
	}
	return(INVALID_EMITTER);
}


int SpatialAudio::Play_Once(char const * profile, Coord const & coord, float intensity)
{
	int handle = Start(profile, coord);
	if (handle != INVALID_EMITTER) {
		P->Emitters[handle & 0xFF].Intensity = intensity;
		P->Emitters[handle & 0xFF].OneShot = true;
	}
	return(handle);
}


void SpatialAudio::Move(int handle, Coord const & coord, float intensity)
{
	if (!Ready) return;
	int i = P->Find(handle);
	if (i >= 0) {
		P->Emitters[i].Pos = coord;
		P->Emitters[i].Intensity = std::clamp(intensity, 0.0f, 1.0f);
	}
}


void SpatialAudio::Set_Mix(int handle, float gain, float pitch)
{
	if (!Ready) return;
	int i = P->Find(handle);
	if (i >= 0) {
		P->Emitters[i].MixGain = std::clamp(gain, 0.0f, 4.0f);
		P->Emitters[i].MixPitch = std::clamp(pitch, 0.25f, 4.0f);
		for (Echo & echo : P->Echoes) {
			if (echo.Source == handle) {
				echo.Gain = P->Emitters[i].MixGain;
				echo.Pitch = P->Emitters[i].MixPitch;
			}
		}
	}
}


/// <summary>
/// Sets how far the weather is dulling the world's sounds: 0 for clear air, 1 for the thick
/// of a storm. Profiles marked NoMuffle (the weather's own sounds) are left alone.
/// </summary>
void SpatialAudio::Set_Muffle(float amount)
{
	if (Ready) P->Muffle = std::clamp(amount, 0.0f, 1.0f);
}


void SpatialAudio::Set_Duck(float ambient, float effects, float voice)
{
	if (!Ready) return;
	P->DuckAmbient = std::clamp(ambient, 0.0f, 1.0f);
	P->DuckWorld = std::clamp(effects, 0.0f, 1.0f);
	P->DuckVoice = std::clamp(voice, 0.0f, 1.0f);
}


/// <summary>
/// Sets the overall level of everything played through the spatial audio, under the game's
/// effects volume. Because it is applied after the stack has been held to its budget, it sets
/// how loud the whole layer can ever get, however much is going on.
/// </summary>
void SpatialAudio::Set_Master(float level)
{
	if (Ready) P->Master = std::clamp(level, 0.0f, 1.0f);
}


bool SpatialAudio::Has_Profile(char const * profile) const
{
	return(Ready && profile != NULL && profile[0] != '\0' && P->ProfileIndex.find(Upper(profile)) != P->ProfileIndex.end());
}


void SpatialAudio::Stop(int handle)
{
	if (!Ready) return;
	int i = P->Find(handle);
	if (i < 0) return;
	Emitter & e = P->Emitters[i];
	if (e.Stopping) return;
	e.Stopping = true;
	Profile const & p = P->Profiles[e.Prof];
	if (e.Real && p.FadeOut > 0) {
		ma_sound_set_fade_in_milliseconds(&e.Snd, -1.0f, 0.0f, (ma_uint64)p.FadeOut);
		e.StopAt = P->Now() + p.FadeOut;
	} else {
		P->Free_Emitter(i);
		LiveEmitters--;
	}
}


void SpatialAudio::Stop_All(void)
{
	if (!Ready) return;
	for (int i = 0; i < MAX_EMITTERS; i++) {
		if (P->Emitters[i].Used) P->Free_Emitter(i);
	}
	P->TestHandle = INVALID_EMITTER;
	P->Echoes.clear();
	P->RecentShots.clear();
	P->Muffle = 0.0f;
	P->Master = 1.0f;
	RealVoices = 0;
	LiveEmitters = 0;
}


bool SpatialAudio::Is_Active(int handle) const
{
	return(Ready && P->Find(handle) >= 0);
}


void SpatialAudio::Suspend(void)
{
	if (Ready && !P->Suspended) {
		ma_engine_stop(&P->Engine);
		P->Suspended = true;
	}
}



namespace {

/// A test source that carries an emitter around the tactical view on a ten second circuit,
/// out past the view edges, with its intensity swinging up and down. Used by the TestProfile
/// setting to hear panning, distance falloff, Doppler and the pitch curve without needing
/// any unit or building to own a sound.
bool OrbitSource(void *, Coord & coord, float & intensity)
{
	if (TacticalMap == NULL || TacticalRect.Width <= 0 || TacticalRect.Height <= 0) return(false);
	double t = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
	double a = t * 6.283185307 / 10.0;
	double w = TacticalRect.Width;
	double h = TacticalRect.Height;
	Point2D pixel((int)(w * 0.5 + std::cos(a) * w * 0.75), (int)(h * 0.5 + std::sin(a) * h * 0.75));
	coord = TacticalMap->Pixel_To_Coord(pixel);
	intensity = 0.5f + 0.5f * (float)std::sin(a * 3.0);
	return(true);
}

}


/// <summary>
/// Brings every emitter up to date: polls source callbacks, works out how loud each one is
/// from where it sits relative to the tactical view, keeps the loudest MAX_REAL_VOICES
/// playing and virtualizes the rest, and pushes volume, pitch and pan to the mixer.
/// The loudness curve matches the stock world sound falloff: full level on screen, then an
/// inverse falloff with a smooth cut-off at the profile's range.
/// </summary>
void SpatialAudio::Update(void)
{
	if (!Ready) return;

	std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
	float dt = std::chrono::duration<float>(now - P->LastUpdate).count();
	if (dt < 0.025f) return;
	P->LastUpdate = now;
	dt = std::min(dt, 0.25f);

	if (P->Suspended) {
		ma_engine_start(&P->Engine);
		P->Suspended = false;
	}
	if (P->GroupOk) ma_sound_group_set_volume(&P->Group, std::clamp(Options.SoundVolume, 0.0f, 1.0f) * P->Master * P->DuckAmbient);
	if (P->WorldOk) ma_sound_group_set_volume(&P->WorldGroup, std::clamp(Options.SoundVolume, 0.0f, 1.0f) * P->WorldLevel * P->DuckWorld);
	if (P->VoiceOk) ma_sound_group_set_volume(&P->VoiceGroup, P->VoiceLevel * P->DuckVoice);
	if (P->RadioOk) ma_sound_group_set_volume(&P->RadioGroup, P->VoiceLevel * P->DuckVoice);

	bool view = (TacticalMap != NULL && TacticalRect.Width > 0 && TacticalRect.Height > 0);
	float sx = 0.0f;
	float sy = 0.0f;
	float w = 640.0f;
	float h = 400.0f;
	if (view) {
		Shown_View(sx, sy, w, h);
	}
	float const closer = Zoom_Closer(P->ZoomCloser);

	if (!P->TestProfile.empty() && view && !Is_Active(P->TestHandle)) {
		P->TestHandle = Start(P->TestProfile.c_str(), Coord(), OrbitSource, NULL);
	}

	std::vector<int> order;
	order.reserve(MAX_EMITTERS);
	long long ms = P->Now();

	/*
	**	Play the repeats that have come due.
	*/
	for (size_t k = 0; k < P->Echoes.size(); ) {
		if (ms < P->Echoes[k].At) {
			k++;
			continue;
		}
		Echo const echo = P->Echoes[k];
		P->Echoes.erase(P->Echoes.begin() + k);
		if (echo.Prof < 0 || echo.Prof >= (int)P->Profiles.size()) continue;
		P->StartingEcho = true;
		int const handle = Start(P->Profiles[echo.Prof].Name.c_str(), echo.Pos);
		P->StartingEcho = false;
		int const index = P->Find(handle);
		if (index >= 0) {
			Emitter & repeat = P->Emitters[index];
			repeat.OneShot = true;
			repeat.MixGain = echo.Gain * P->Profiles[echo.Prof].EchoLevel;
			repeat.MixPitch = echo.Pitch * 0.97f;
			repeat.MixCut = 0.4f;
		}
	}

	for (int i = 0; i < MAX_EMITTERS; i++) {
		Emitter & e = P->Emitters[i];
		if (!e.Used) continue;
		Profile const & p = P->Profiles[e.Prof];

		if (e.Stopping) {
			if (!e.Real || ms >= e.StopAt) P->Free_Emitter(i);
			continue;
		}
		if (e.OneShot && e.Real && ma_sound_at_end(&e.Snd)) {
			P->Free_Emitter(i);
			continue;
		}
		if (e.OneShot && e.Real && e.SliceEnd != 0 && ms >= e.SliceEnd) {
			Stop((int)((e.Gen << 8) | (unsigned)i));
			continue;
		}
		if (e.Sustained && (Frame > e.HoldFrame || ms - e.LastFire > SUSTAIN_PAUSE_MS)) {
			Stop((int)((e.Gen << 8) | (unsigned)i));
			continue;
		}
		if (e.Src != NULL) {
			Coord c = e.Pos;
			float intensity = e.Intensity;
			if (!e.Src(e.User, c, intensity)) {
				Stop((int)((e.Gen << 8) | (unsigned)i));
				continue;
			}
			e.Pos = c;
			e.Intensity = std::clamp(intensity, 0.0f, 1.0f);
		}
		if (!view) {
			e.Audibility = 0.0f;
			if (e.OneShot) P->Free_Emitter(i); else P->Make_Virtual(e);
			continue;
		}

		Point2D pixel;
		TacticalMap->Coord_To_Pixel(e.Pos, pixel);
		float px = (float)pixel.X - sx;
		float py = (float)pixel.Y - sy;

		float dx = (px < 0.0f) ? -px : ((px > w) ? px - w : 0.0f);
		float dy = (py < 0.0f) ? -py : ((py > h) ? py - h : 0.0f);
		float outside = std::sqrt(dx * dx + dy * dy);

		float nx = (px - w * 0.5f) / (w * 0.5f);
		float ny = (py - h * 0.5f) / (h * 0.5f);

		/*
		**	The listener is the player looking at the game window: at its middle (a little
		**	below, as the camera looks in from the south) and some way above the ground. So
		**	nothing is ever right beside the ear: a sound at the middle of the view is already
		**	at the camera's height away, and it falls off with its distance from there, across
		**	the view and on past its edges, down to nothing at the end of the profile's range.
		**	Distances are in half-widths of the part of the view on screen, and a camera zoom
		**	brings the listener down with it (ZoomCloser). A flat profile (a weather bed) is not
		**	placed anywhere and is heard evenly.
		*/
		float const half = w * 0.5f;
		float const ux = (px - half) / half;
		float const uy = (py - h * 0.5f * (1.0f + P->ListenerY)) / half;
		float const reach = std::sqrt(ux * ux + uy * uy + P->Height * P->Height) / closer;
		float gain = 0.0f;
		if (p.Flat) {
			gain = 1.0f;
		} else if (outside < p.Range) {
			float const t = outside / p.Range;
			float const away = reach / P->RollOff;
			gain = (1.0f - t * t) / (1.0f + away * away);
		}

		/*
		**	A moving emitter shifts pitch a little as it comes toward or goes away from the
		**	middle of the view. The shift is smoothed, since the distance only changes in steps.
		*/
		float dist = std::sqrt(nx * nx + ny * ny);
		if (e.LastDist >= 0.0f && p.Doppler != 0.0f) {
			float rate = (dist - e.LastDist) / dt;
			float target = 1.0f - std::clamp(rate * p.Doppler, -0.05f, 0.05f);
			e.DopplerPitch = Lerp(e.DopplerPitch, target, 0.3f);
		}
		e.LastDist = dist;

		e.PanX = p.Flat ? 0.0f : std::clamp(ux * P->PanWidth, -1.0f, 1.0f);
		e.PanY = std::clamp(ny, -3.0f, 3.0f);
		e.Gain = gain;
		e.Audibility = gain * Lerp(p.VolumeMin, 1.0f, e.Intensity) * p.Volume * e.MixGain;

		/*
		**	Tone: a sound closes down as it gets farther past the edge of the view, and
		**	everything but the weather itself is dulled while a storm is blowing.
		*/
		float const nearCut = (p.Bus == 1) ? std::min(P->NearCut, P->WorldNearCut) : P->NearCut;
		float cut = p.Flat ? 18000.0f : Lerp(nearCut, P->FarCut, std::min(reach / P->FarDist, 1.0f));
		if (p.Cutoff > 0.0f) cut = std::min(cut, p.Cutoff);
		if (!p.NoMuffle) cut *= Lerp(1.0f, 0.15f, P->Muffle);
		e.CutTarget = std::clamp(cut * e.MixCut, 200.0f, 18000.0f);

		if (e.Audibility >= 0.004f) {
			order.push_back(i);
		} else if (e.OneShot) {
			P->Free_Emitter(i);
		} else {
			P->Make_Virtual(e);
		}
	}

	/*
	**	Rank the audible emitters. Ones already playing get a bonus so that two emitters
	**	of similar loudness do not swap places every update.
	*/
	auto key = [this, ms](int index) {
		Emitter const & e = P->Emitters[index];
		float k = e.Audibility * (0.5f + P->Profiles[e.Prof].Priority / 100.0f);
		if (P->Profiles[e.Prof].Bus != 0) k *= 4.0f;		// The game's own effects and voices come before ambience.
		if (P->Profiles[e.Prof].Bus == 1 && e.OneShot) k *= WorldShots::Age_Weight(ms - e.Started - e.StartDelay, e.LengthMs);
		return(e.Real ? k * 1.15f : k);
	};
	std::sort(order.begin(), order.end(), [&key](int a, int b) { return(key(a) > key(b)); });

	/*
	**	However many sounds are stacked up, together they are held to a ceiling: when their
	**	levels add up to more than the budget, all of them are brought down in proportion.
	**	A crowded screen is then busier, not louder.
	*/
	auto bus_of = [this](Emitter const & e) { return(std::clamp(P->Profiles[e.Prof].Bus, 0, 2)); };
	float total[3] = { 0.0f, 0.0f, 0.0f };
	float world_squares = 0.0f;
	for (size_t rank = 0; rank < order.size() && rank < (size_t)MAX_REAL_VOICES; rank++) {
		Emitter const & e = P->Emitters[order[rank]];
		total[bus_of(e)] += e.Audibility;
		if (bus_of(e) == 1) {
			// A report past its first moments is mostly decayed tail and is weighed as such.
			float const weight = e.OneShot ? WorldShots::Age_Weight(ms - e.Started - e.StartDelay, e.LengthMs) : 1.0f;
			WorldShots::Accumulate(world_squares, e.Audibility, weight);
		}
	}
	// Voices are few and already held to one at a time by their caller, so their budget is loose.
	float const budget[3] = { P->Budget, P->WorldBudget, 4.0f };
	for (int bus = 0; bus < 3; bus++) {
		if (bus == 1) {
			// Effects add in power, so a bigger fight is held level at the ceiling instead of turned down past it.
			float const want = WorldShots::Wanted_Scale(std::sqrt(world_squares), WorldShots::Loudness_Ceiling(budget[bus]));
			P->StackScale[bus] = WorldShots::Step_Scale(P->StackScale[bus], want);
			continue;
		}
		float const want = (total[bus] > budget[bus] && total[bus] > 0.0f) ? budget[bus] / total[bus] : 1.0f;
		P->StackScale[bus] += (want - P->StackScale[bus]) * 0.25f;
	}

	for (size_t rank = 0; rank < order.size(); rank++) {
		Emitter & e = P->Emitters[order[rank]];
		if (rank >= (size_t)MAX_REAL_VOICES) {
			if (e.OneShot) P->Free_Emitter(order[rank]); else P->Make_Virtual(e);
			continue;
		}
		if (!e.Real && !P->Make_Real(e)) {
			if (e.OneShot) P->Free_Emitter(order[rank]);
			continue;
		}
		Profile const & p = P->Profiles[e.Prof];
		float pitch = Lerp(p.PitchMin, p.PitchMax, e.Intensity) * e.Jitter * e.DopplerPitch * e.MixPitch;
		ma_sound_set_volume(&e.Snd, std::min(e.Audibility * P->StackScale[bus_of(e)], 2.0f));
		ma_sound_set_pitch(&e.Snd, std::clamp(pitch, 0.25f, 4.0f));
		ma_sound_set_pan(&e.Snd, std::clamp(e.PanX * (1.0f - p.Spread), -1.0f, 1.0f));
		if (e.HasLpf && std::fabs(e.CutTarget - e.CutNow) > e.CutNow * 0.06f) {
			ma_lpf_config cfg = ma_lpf_config_init(ma_format_f32, ma_engine_get_channels(&P->Engine), ma_engine_get_sample_rate(&P->Engine), e.CutTarget, 2);
			if (ma_lpf_node_reinit(&cfg, &e.Lpf) == MA_SUCCESS) e.CutNow = e.CutTarget;
		}
	}

	int real = 0;
	int live = 0;
	for (int i = 0; i < MAX_EMITTERS; i++) {
		if (P->Emitters[i].Used) {
			live++;
			if (P->Emitters[i].Real) real++;
		}
	}
	RealVoices = real;
	LiveEmitters = live;
}


/// <summary>
/// Writes one line of the request record: is the file there, asked the way the game opens it?
/// </summary>
void Audio_Log_Request(char const * family, char const * name)
{
	CCFileClass file(name);
	bool const found = file.Is_Available() && file.Size() > 0;
	DebugString("AUDIOREQ %s %s %s\n", family, name, found ? "found" : "missing");
}


/// <summary>
/// Records every sample the profiles, the swapped game sounds and the firing loops name.
/// </summary>
void SpatialAudio::Log_Requests(void)
{
	if (!Ready) return;
	DebugString("AUDIOREQ count spatial-profiles %d\n", (int)P->Profiles.size());
	for (Profile const & p : P->Profiles) {
		if (!p.Sample.empty()) Audio_Log_Request("spatial", Sample_File(Upper(p.Sample)).c_str());
		for (std::string const & sample : p.Samples) Audio_Log_Request("spatial", Sample_File(Upper(sample)).c_str());
	}
	for (auto const & swap : P->WorldSwap) {
		for (std::string const & sample : swap.second.second) Audio_Log_Request("worldswap", Sample_File(Upper(sample)).c_str());
	}
	for (auto const & loop : P->WorldLoop) {
		if (!loop.second.Sample.empty()) Audio_Log_Request("worldloop", Sample_File(Upper(loop.second.Sample)).c_str());
		if (!loop.second.Shot.empty()) Audio_Log_Request("worldloop", Sample_File(Upper(loop.second.Shot)).c_str());
	}
}


/// <summary>
/// Records, once in a test run that asked for it, every sound file each sound system would ask for.
/// </summary>
void Audio_Log_All(void)
{
	static bool done = false;
	if (done || !Spawner_Audio_Log()) return;
	done = true;
	Spatial.Log_Requests();
	UnitChatter::Log_Requests();
	Taunt_Log_Requests();
	Speech_Log_Requests();
	Theme.Log_Requests();
	DebugString("AUDIOREQ done\n");
}
