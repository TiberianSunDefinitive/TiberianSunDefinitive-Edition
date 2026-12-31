/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "taunt.h"
#include "audiolog.h"
#include "tauntline.h"

#include "_command.h"
#include "_rules.h"
#include "audio.h"
#include "ccfile.h"
#include "ccini.h"
#include "chat.h"
#include "command.h"
#include "data.h"
#include "dbgprint.h"
#include "dsaudio.h"
#include "event.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "index.h"
#include "language/language.h"
#include "msglist.h"
#include "goptions.h"
#include "session.h"
#include "soundint.h"
#include "vector.h"

#include "miniaudio.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <random>
#include <vector>


namespace {

int const TAUNT_SIDES = 2;						// GDI and Nod.
int const TAUNT_TEXT_MAX = TauntLine::WORDS_MAX;	// The most characters of a taunt that are shown.
int const TAUNT_MAX_PER_SIDE = 255;				// An event carries the taunt number in its low byte.
int const TAUNT_SOUND_MAX_BYTES = 8 * 1024 * 1024;
char const * const TAUNT_TABLE_FILE = "Taunts\\TAUNTS.INI";

char const * const _SideTags[TAUNT_SIDES] = { "GDI", "NOD" };
char const * const _VoiceNames[TAUNT_SIDES] = { "EVA", "CABAL" };

/*
 * One voice taunt as TAUNTS.INI describes it.
 */
struct TauntEntryType {
	std::string Category;						// gloat, mock, threat, demand ...
	std::string File;							// Under the Taunts folder, such as E01.wav.
	std::string Text;							// The transcript of the recording.
	std::string Tag;							// The taunt wheel's short label, rows split by '|'; empty for none.
	bool SoundLooked;							// Has the file been looked for?
	std::vector<unsigned char> Sample;			// Empty when there is no usable file.
};

std::vector<TauntEntryType> _Table[TAUNT_SIDES];
bool _TableLoaded = false;
unsigned _TableCheck = 0;						// 16 bit fingerprint of the table, never zero.
CommandClass const * _Commands[TAUNT_COUNT];
unsigned _LastSentTime = 0;
bool _HasSent = false;
std::vector<int> _LastFrame;					// By house: the frame its last taunt was carried out.
std::mt19937 _VoiceRandom(GetTickCount());		// Menu voices only. Never the game's random number.
int _LastVoice[TAUNT_SIDES] = { -1, -1 };


/// <summary>
/// Which set of taunts a house uses: Nod's (CABAL) for a Nod house, GDI's (EVA) for every other.
/// </summary>
int Side_Of(HouseClass const * house)
{
	if (house->Class != NULL && house->Class->Side == SIDE_NOD) {
		return(1);
	}
	if (house->ActLike == HOUSE_BAD) {
		return(1);
	}
	return(0);
}


/// <summary>
/// Are taunts part of the game being played? They are in skirmish and network games only.
/// </summary>
bool Taunts_Allowed(void)
{
	return(Session.Type != GAME_NORMAL && ScenarioActive && GameActive && PlayerPtr != NULL && !Debug_Map);
}


/// <summary>
/// Reads a taunt's recording into memory.
/// RIFF WAVE (PCM or compressed such as IMA-ADPCM), OGG Vorbis, and FLAC recordings are decoded
/// behind an uncompressed AUD header; any other file is taken to be a game AUD and kept as it is.
/// </summary>
/// <returns>bool; Was a usable recording read?</returns>
bool Read_Sound_File(char const * name, std::vector<unsigned char> & sample)
{
	CCFileClass file(name);
	if (!file.Is_Available()) {
		return(false);
	}
	int const size = file.Size();
	if (size <= (int)sizeof(AUDHeaderType) || size > TAUNT_SOUND_MAX_BYTES) {
		return(false);
	}
	std::vector<unsigned char> data((size_t)size);
	if (!file.Open()) {
		return(false);
	}
	int const got = file.Read(data.data(), size);
	file.Close();
	if (got != size) {
		return(false);
	}

	bool const is_riff_wav = (size >= 12 && std::memcmp(data.data(), "RIFF", 4) == 0 && std::memcmp(data.data() + 8, "WAVE", 4) == 0);
	bool const is_ogg_or_flac = (size >= 4 && (std::memcmp(data.data(), "OggS", 4) == 0 || std::memcmp(data.data(), "fLaC", 4) == 0));

	if (!is_riff_wav && !is_ogg_or_flac) {
		AUDHeaderType header;
		std::memcpy(&header, data.data(), sizeof(header));
		if (header.Size <= 0 || header.Size > size - (int)sizeof(header)) {
			return(false);
		}
		sample.swap(data);
		return(true);
	}

	if (is_riff_wav) {
		unsigned format = 0;
		unsigned channels = 0;
		unsigned rate = 0;
		unsigned bits = 0;
		bool have_format = false;
		size_t at = 12;
		while (at + 8 <= (size_t)size) {
			unsigned chunk = 0;
			std::memcpy(&chunk, data.data() + at + 4, 4);
			unsigned char const * const body = data.data() + at + 8;
			size_t const room = (size_t)size - (at + 8);
			if (std::memcmp(data.data() + at, "fmt ", 4) == 0 && chunk >= 16 && room >= 16) {
				format = body[0] | (body[1] << 8);
				channels = body[2] | (body[3] << 8);
				std::memcpy(&rate, body + 4, 4);
				bits = body[14] | (body[15] << 8);
				have_format = true;
			} else if (std::memcmp(data.data() + at, "data", 4) == 0) {
				if (have_format && format == 1 && (channels == 1 || channels == 2) && (bits == 8 || bits == 16) && rate >= 4000 && rate <= 65535) {
					size_t length = std::min((size_t)chunk, room);
					length -= length % (static_cast<size_t>(channels) * static_cast<size_t>(bits / 8u));
					if (length > 0) {
						AUDHeaderType header;
						std::memset(&header, 0, sizeof(header));
						header.Rate = (unsigned short)rate;
						header.Size = (int)length;
						header.UncompSize = (int)length;
						header.Flags = (unsigned char)(((channels == 2) ? AUD_FLAG_STEREO : 0) | ((bits == 16) ? AUD_FLAG_16BIT : 0));
						header.Compression = SCOMP_NONE;
						sample.resize(sizeof(header) + length);
						std::memcpy(sample.data(), &header, sizeof(header));
						std::memcpy(sample.data() + sizeof(header), body, length);
						return(true);
					}
				}
				break;
			}
			if (chunk > room) {
				break;
			}
			at += 8 + (((size_t)chunk + 1) & ~(size_t)1);
		}
	}

	ma_decoder_config cfg = ma_decoder_config_init(ma_format_s16, 0, 0);
	ma_decoder dec;
	if (ma_decoder_init_memory(data.data(), data.size(), &cfg, &dec) != MA_SUCCESS) {
		DebugString("Taunt: %s is not an audio file this game can play\n", name);
		return(false);
	}
	if (dec.outputChannels > 2 || dec.outputSampleRate > 65535) {
		ma_uint32 const want_ch = (dec.outputChannels > 2) ? 2u : dec.outputChannels;
		ma_uint32 const want_rate = (dec.outputSampleRate > 65535) ? 48000u : dec.outputSampleRate;
		ma_decoder_uninit(&dec);
		cfg = ma_decoder_config_init(ma_format_s16, want_ch, want_rate);
		if (ma_decoder_init_memory(data.data(), data.size(), &cfg, &dec) != MA_SUCCESS) {
			DebugString("Taunt: %s is not an audio file this game can play\n", name);
			return(false);
		}
	}
	unsigned const channels = dec.outputChannels;
	unsigned const rate = dec.outputSampleRate;
	std::vector<int16_t> pcm;
	if ((channels == 1 || channels == 2) && rate >= 4000 && rate <= 65535) {
		size_t const max_samples = (static_cast<size_t>(TAUNT_SOUND_MAX_BYTES) - sizeof(AUDHeaderType)) / sizeof(int16_t);
		int16_t chunk[4096];
		while (pcm.size() < max_samples) {
			ma_uint64 read_frames = 0;
			ma_decoder_read_pcm_frames(&dec, chunk, 4096 / static_cast<ma_uint64>(channels), &read_frames);
			if (read_frames == 0) break;
			size_t const samples = std::min(static_cast<size_t>(read_frames) * static_cast<size_t>(channels), max_samples - pcm.size());
			pcm.insert(pcm.end(), chunk, chunk + samples);
		}
	}
	ma_decoder_uninit(&dec);
	if (pcm.empty() || (channels != 1 && channels != 2) || rate < 4000 || rate > 65535) {
		DebugString("Taunt: %s is not an audio file this game can play\n", name);
		return(false);
	}
	size_t const length = pcm.size() * sizeof(int16_t);
	AUDHeaderType header;
	std::memset(&header, 0, sizeof(header));
	header.Rate = static_cast<unsigned short>(rate);
	header.Size = static_cast<int>(length);
	header.UncompSize = static_cast<int>(length);
	header.Flags = static_cast<unsigned char>(((channels == 2) ? AUD_FLAG_STEREO : 0) | AUD_FLAG_16BIT);
	header.Compression = SCOMP_NONE;
	sample.resize(sizeof(header) + length);
	std::memcpy(sample.data(), &header, sizeof(header));
	std::memcpy(sample.data() + sizeof(header), pcm.data(), length);
	return(true);
}




/// <summary>
/// Reads Taunts\TAUNTS.INI once. Sections [GDI] and [NOD] list "n=category,file,text" lines in
/// order; the text may hold commas, and may be followed by "|tag" (tauntline.h). Entries are
/// numbered by their order, so every machine must carry the same file. The table fingerprint
/// covers side, order, category, file name and text, not the tag.
/// </summary>
void Load_Table(void)
{
	if (_TableLoaded) {
		return;
	}
	_TableLoaded = true;

	CCFileClass file(TAUNT_TABLE_FILE);
	if (!file.Is_Available()) {
		DebugString("Taunt: %s not found, taunts are off\n", TAUNT_TABLE_FILE);
		return;
	}
	int const size = file.Size();
	if (size <= 0 || size > 256 * 1024 || !file.Open()) {
		return;
	}
	std::string data((size_t)size, '\0');
	int const got = file.Read(&data[0], size);
	file.Close();
	if (got != size) {
		return;
	}

	unsigned hash = 2166136261u;
	int side = -1;
	size_t at = 0;
	while (at < data.size()) {
		size_t end = data.find('\n', at);
		if (end == std::string::npos) {
			end = data.size();
		}
		std::string line = data.substr(at, end - at);
		at = end + 1;
		while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
			line.pop_back();
		}
		if (line.empty() || line[0] == ';') {
			continue;
		}
		if (line[0] == '[') {
			side = -1;
			for (int which = 0; which < TAUNT_SIDES; which++) {
				if (_stricmp(line.c_str(), (std::string("[") + _SideTags[which] + "]").c_str()) == 0) {
					side = which;
				}
			}
			continue;
		}
		size_t const eq = line.find('=');
		if (side < 0 || eq == std::string::npos || (int)_Table[side].size() >= TAUNT_MAX_PER_SIDE) {
			continue;
		}
		TauntEntryType entry;
		if (!TauntLine::Split_Entry(line.substr(eq + 1), entry.Category, entry.File, entry.Text, entry.Tag)) {
			continue;				// Count= and anything else that is not an entry.
		}
		entry.SoundLooked = false;
		if (entry.Text.empty()) {
			continue;
		}
		_Table[side].push_back(entry);

		std::string const key = TauntLine::Fingerprint_Key(_SideTags[side], entry.Category, entry.File, entry.Text);
		for (size_t i = 0; i < key.size(); i++) {
			hash = (hash ^ (unsigned char)key[i]) * 16777619u;
		}
	}
	_TableCheck = ((hash >> 16) ^ hash) & 0xFFFFu;
	if (_TableCheck == 0) {
		_TableCheck = 1;
	}
	DebugString("Taunt: %d GDI and %d Nod voice taunts, check %04X\n", (int)_Table[0].size(), (int)_Table[1].size(), _TableCheck);
}


/// <summary>
/// Fetches a taunt's recording, reading its file the first time it is asked for.
/// </summary>
/// <returns>Returns with the sample to play, or NULL when no recording is installed.</returns>
void const * Fetch_Sound(int side, int index)
{
	TauntEntryType & entry = _Table[side][(size_t)index];
	if (!entry.SoundLooked) {
		entry.SoundLooked = true;
		std::string const name = "Taunts\\" + entry.File;
		if (!Read_Sound_File(name.c_str(), entry.Sample)) {
			entry.Sample.clear();
			DebugString("Taunt: no recording %s, words only\n", name.c_str());
		}
	}
	return(entry.Sample.empty() ? NULL : entry.Sample.data());
}


bool Play_Voice(int side, int index, float level, bool announcer)
{
	void const * const sample = Fetch_Sound(side, index);
	if (sample == nullptr || !Audio_Available() || !(level > 0.0f)) return(false);
	int const volume = int(255.0f * std::min(level, 1.0f) + 0.5f);
	if (volume == 0) return(false);
	if (!announcer) return(Audio.Play_Sample(sample, 0xFF, volume) != -1);

	// The mixer chooses the bus when playback starts, so mark the preview before it can inherit the effects gain.
	int const handle = Audio.Get_Free_Sample_Handle(0xFF);
	if (handle == -1) return(false);
	Audio.Mark_Announcement(handle);
	return(Audio.Play_Sample_Handle(sample, 0xFF, volume, handle) != -1);
}




/*
 * One of the eight taunt commands. The hotkey table knows them as "Taunt1" to "Taunt8".
 */
class TauntCommandClass : public CommandClass
{
	public:
		TauntCommandClass(int index) : Index(index) {
			std::snprintf(UniqueName, sizeof(UniqueName), "Taunt%d", index + 1);
			std::snprintf(DisplayName, sizeof(DisplayName), "Taunt %d", index + 1);
		}

		virtual char const * Get_Unique_Name(void) const {
			return(UniqueName);
		}
		virtual char const * Get_Display_Name(void) const {
			return(DisplayName);
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String(TXT_CHAT));
		}
		virtual char const * Get_Description(void) const {
			return("Sends one of your side's first eight voice taunts (EVA for GDI, CABAL for Nod) to every player in a skirmish or network game. The lines are listed in Taunts\\TAUNTS.INI.");
		}

		virtual void Execute(void) const {
			Taunt_Send(Index);
		}

	private:
		int Index;
		char UniqueName[12];
		char DisplayName[12];
};


}	// namespace


/// <summary>Records every recording the taunt table names (audiolog.h).</summary>
void Taunt_Log_Requests(void)
{
	Load_Table();
	for (int side = 0; side < TAUNT_SIDES; side++) {
		for (TauntEntryType const & entry : _Table[side]) Audio_Log_Request("taunt", ("Taunts\\" + entry.File).c_str());
	}
}


bool Taunt_Read_Sound(char const * name, std::vector<unsigned char> & sample)
{
	return(Read_Sound_File(name, sample));
}


/// <summary>
/// Makes the command for one taunt.
/// </summary>
/// <param name="index">Which taunt, from 0.</param>
CommandClass const * Taunt_Create_Command(int index)
{
	if (index < 0 || index >= TAUNT_COUNT) {
		return(NULL);
	}
	_Commands[index] = new TauntCommandClass(index);
	return(_Commands[index]);
}


/// <summary>
/// How many voice taunts a side has.
/// </summary>
/// <param name="nod">true for Nod (CABAL), false for GDI (EVA).</param>
int Taunt_Count(bool nod)
{
	Load_Table();
	return((int)_Table[nod ? 1 : 0].size());
}


/// <summary>
/// Sends a taunt from the local player.
/// The request is dropped in the campaign, for an observer, during a playback, while a
/// message is being typed, for a number the player's side does not have and when the player's
/// last taunt is less than TAUNT_INTERVAL_MS old. Otherwise it is queued as an event, which
/// brings it to every machine, this one included. The event holds the taunt number and the
/// table fingerprint so that a machine with a different table can tell.
/// </summary>
/// <param name="index">Which taunt, from 0.</param>
void Taunt_Send(int index)
{
	if (index < 0 || !Taunts_Allowed()) {
		return;
	}
	if (PlayerPtr->IsObserver || Session.Play || Session.Messages.Is_Edit()) {
		return;
	}
	Load_Table();
	if (index >= (int)_Table[Side_Of(PlayerPtr)].size()) {
		return;
	}
	unsigned const now = GetTickCount();
	if (_HasSent && now - _LastSentTime < TAUNT_INTERVAL_MS) {
		return;
	}
	_HasSent = true;
	_LastSentTime = now;
	DebugString("[TAUNT] queued %d\n", index);
	OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::TAUNT, (int)((_TableCheck << 16) | (unsigned)index)));
}


/// <summary>
/// May the local player send a taunt now? Skirmish and network games only, and not an observer
/// or a playback, and only when the taunt table is installed.
/// </summary>
bool Taunt_Available(void)
{
	return(Taunts_Allowed() && !PlayerPtr->IsObserver && !Session.Play && Taunt_Count(Side_Of(PlayerPtr) != 0) > 0);
}


/// <summary>
/// Fetches the words of a taunt for the local player's side, as the other players will see it.
/// </summary>
void Taunt_Text(int index, char * buffer, int size)
{
	if (size <= 0) {
		return;
	}
	buffer[0] = '\0';
	if (index < 0 || PlayerPtr == NULL) {
		return;
	}
	Load_Table();
	std::vector<TauntEntryType> const & list = _Table[Side_Of(PlayerPtr)];
	if (index >= (int)list.size()) {
		return;
	}
	std::snprintf(buffer, (size_t)size, "%s", list[(size_t)index].Text.c_str());
}


/// <summary>
/// Fetches the category of a taunt for the local player's side: gloat, mock, threat or demand.
/// </summary>
void Taunt_Category(int index, char * buffer, int size)
{
	if (size <= 0) {
		return;
	}
	buffer[0] = '\0';
	if (index < 0 || PlayerPtr == NULL) {
		return;
	}
	Load_Table();
	std::vector<TauntEntryType> const & list = _Table[Side_Of(PlayerPtr)];
	if (index < (int)list.size()) {
		std::snprintf(buffer, (size_t)size, "%s", list[(size_t)index].Category.c_str());
	}
}


/// <summary>
/// Fetches the short label of a taunt for the local player's side, rows split by '|'; empty for none.
/// </summary>
void Taunt_Tag(int index, char * buffer, int size)
{
	if (size <= 0) {
		return;
	}
	buffer[0] = '\0';
	if (index < 0 || PlayerPtr == NULL) {
		return;
	}
	Load_Table();
	std::vector<TauntEntryType> const & list = _Table[Side_Of(PlayerPtr)];
	if (index < (int)list.size()) {
		std::snprintf(buffer, (size_t)size, "%s", list[(size_t)index].Tag.c_str());
	}
}


bool Taunt_Local_Is_Nod(void)
{
	return(PlayerPtr != NULL && Side_Of(PlayerPtr) == 1);
}


static bool Play_Random_Voice(bool nod, float level, bool announcer)
{
	int const side = nod ? 1 : 0;
	int const count = Taunt_Count(nod);
	if (count <= 0 || !Audio_Available() || level <= 0.0f) {
		return(false);
	}
	int pick = (int)(_VoiceRandom() % (unsigned)count);
	if (count > 1 && pick == _LastVoice[side]) {
		pick = (pick + 1) % count;
	}
	_LastVoice[side] = pick;
	return(Play_Voice(side, pick, level, announcer));
}


bool Taunt_Voice_File(bool nod, std::string & path)
{
	int const count = Taunt_Count(nod);
	if (count <= 0) return(false);
	path = "Taunts\\" + _Table[nod ? 1 : 0][_VoiceRandom() % (unsigned)count].File;
	return(true);
}


bool Taunt_Play_Random_Voice(bool nod)
{
	return(Play_Random_Voice(nod, Options.SoundVolume, false));
}


bool Taunt_Play_Random_Voice(bool nod, float volume)
{
	return(Play_Random_Voice(nod, volume, true));
}


/// <summary>
/// How many milliseconds before the player may send another taunt; zero if one may go now.
/// </summary>
unsigned Taunt_Cooldown_Ms(void)
{
	if (!_HasSent) {
		return(0);
	}
	unsigned const elapsed = GetTickCount() - _LastSentTime;
	return(elapsed >= TAUNT_INTERVAL_MS ? 0 : TAUNT_INTERVAL_MS - elapsed);
}


/// <summary>
/// Are other players' taunts muted?
/// </summary>
bool Taunt_Is_Muted(void)
{
	return(!ConfigINI.Get_Bool("Options", "Taunts", true));
}


/// <summary>
/// Mutes or unmutes other players' taunts, in memory and in SUN.INI beside the program.
/// </summary>
void Taunt_Set_Muted(bool muted)
{
	ConfigINI.Put_Bool("Options", "Taunts", !muted);
	char path[MAX_PATH * 2];
	DWORD length = GetModuleFileNameA(NULL, path, MAX_PATH);
	if (length == 0 || length >= MAX_PATH) {
		return;
	}
	while (length > 0 && path[length - 1] != '\\' && path[length - 1] != '/') {
		length--;
	}
	path[length] = '\0';
	strcat(path, "SUN.INI");
	WritePrivateProfileStringA("Options", "Taunts", muted ? "no" : "yes", path);
}


/// <summary>
/// Offers a key to the taunt commands ahead of the message system.
/// </summary>
/// <param name="input">The key as the keyboard reported it.</param>
/// <returns>bool; Was the key bound to a taunt in a match that allows taunts?</returns>
bool Taunt_Keyboard(KeyNumType input)
{
	if (input == KN_NONE || (int(input) & KN_RLSE_BIT) || !Taunts_Allowed() || Session.Messages.Is_Edit()) {
		return(false);
	}
	if (!HotkeyCommands.Is_Present(int(input))) {
		return(false);
	}
	CommandClass const * command = HotkeyCommands[int(input)];
	for (int index = 0; index < TAUNT_COUNT; index++) {
		if (command != NULL && command == _Commands[index]) {
			Taunt_Send(index);
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Carries out a taunt event on this machine.
/// The sender's side picks the voice, EVA for GDI and CABAL for Nod. The transcript goes to
/// the message list in the sender's colour as "[EVA] words" and the recording is played at the
/// sound effects volume. Nothing happens in the campaign, for a number the side does not have,
/// or when the house's last taunt was carried out fewer than TAUNT_MIN_FRAMES ago. With taunts
/// muted in SUN.INI, other players' taunts are dropped. If this machine's table differs from
/// the sender's (the fingerprint in the event), only a plain "[EVA] voice taunt" line shows and
/// nothing is played, since the number may mean another line here. A missing recording gives
/// the words alone.
/// </summary>
/// <param name="house">The house that sent the taunt.</param>
/// <param name="value">The event's value: fingerprint in the high half, taunt number in the low.</param>
void Taunt_Clear(void)
{
	_LastFrame.clear();
	_HasSent = false;
	_LastSentTime = 0;
}


void Taunt_Execute_Event(HouseClass const * house, int value)
{
	unsigned const check = ((unsigned)value >> 16) & 0xFFFFu;
	int const index = value & 0xFFFF;
	if (house == NULL || index < 0 || Session.Type == GAME_NORMAL) {
		return;
	}

	int const id = house->HeapID;
	if (id < 0) {
		return;
	}
	if ((int)_LastFrame.size() <= id) {
		_LastFrame.resize((size_t)id + 1, -TAUNT_MIN_FRAMES);
	}
	// Reset receive throttles when Frame moves backwards at the start of a new match.
	if (Frame < _LastFrame[(size_t)id]) {
		Taunt_Clear();
		_LastFrame.resize((size_t)id + 1, -TAUNT_MIN_FRAMES);
	} else if (Frame - _LastFrame[(size_t)id] < TAUNT_MIN_FRAMES) {
		return;
	}
	_LastFrame[(size_t)id] = Frame;

	if (house != PlayerPtr && !ConfigINI.Get_Bool("Options", "Taunts", true)) {
		return;
	}

	Load_Table();
	int const side = Side_Of(house);
	char line[TAUNT_TEXT_MAX + 32];
	if (check != _TableCheck || index >= (int)_Table[side].size()) {
		std::snprintf(line, sizeof(line), "[%s] voice taunt", _VoiceNames[side]);
		Chat_Show(house, ChatScopeType::Everyone, NULL, line);
		return;
	}

	DebugString("[TAUNT] executed %d side %d house %d\n", index, side, id);
	std::snprintf(line, sizeof(line), "[%s] %s", _VoiceNames[side], _Table[side][(size_t)index].Text.c_str());
	Chat_Show(house, ChatScopeType::Everyone, NULL, line);
	Play_Voice(side, index, Options.SoundVolume, false);
}
