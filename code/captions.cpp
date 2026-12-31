/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "captions.h"

#include "_rect.h"
#include "_surface.h"
#include "accessoptions.h"
#include "compositedirty.h"
#include "dbgprint.h"
#include "dsurface.h"
#include "observerzoom.h"
#include "shelldraw.h"
#include "surface.h"
#include "video.h"
#include "vqa.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>


namespace {

float const SIZE_SHARE[4] = {0.022f, 0.028f, 0.036f, 0.046f};	// Of the screen height.
int const SIZE_FLOOR = 18;
int const DEFAULT_FPS = 15;
size_t const MAX_FILE = 1024 * 1024;
unsigned const BODY_RGB = SHELL_WHITE;

// The speaker labels need to stand out on black and on a bright picture alike.
unsigned const SPEAKER_PALETTE[] = {0xFFC857, 0x7FD6A0, 0xFF8FB1, 0x7FD7E8, 0xC9A7FF, 0xFFA66B};


bool Same_Word(std::string const & a, char const * b)
{
	return(_stricmp(a.c_str(), b) == 0);
}


unsigned Speaker_Rgb(std::string const & name)
{
	if (Same_Word(name, "EVA")) {
		return(0x7FB5FF);
	}
	if (Same_Word(name, "CABAL")) {
		return(0xFF7A70);
	}
	unsigned hash = 2166136261u;
	for (char letter : name) {
		hash = (hash ^ (unsigned)std::toupper((unsigned char)letter)) * 16777619u;
	}
	return(SPEAKER_PALETTE[hash % (sizeof(SPEAKER_PALETTE) / sizeof(SPEAKER_PALETTE[0]))]);
}


ShellCanvasClass & Scratch_Canvas(void)
{
	// Never destroyed: GDI+ is shut down before static destructors run.
	static ShellCanvasClass * canvas = new ShellCanvasClass;
	return(*canvas);
}


std::string Game_Folder(void)
{
	char path[MAX_PATH];
	DWORD length = GetModuleFileNameA(NULL, path, MAX_PATH);
	while (length > 0 && path[length - 1] != '\\' && path[length - 1] != '/') {
		length--;
	}
	return(std::string(path, length));
}


// The movie's name without folder or extension, in capitals.
std::string Movie_Key(char const * name)
{
	std::string text = name != nullptr ? name : "";
	size_t slash = text.find_last_of("\\/");
	if (slash != std::string::npos) {
		text.erase(0, slash + 1);
	}
	size_t dot = text.find_last_of('.');
	if (dot != std::string::npos) {
		text.erase(dot);
	}
	for (char & letter : text) {
		letter = (char)std::toupper((unsigned char)letter);
	}
	return(text);
}


bool Read_File(std::string const & path, std::string & data)
{
	std::ifstream file(path, std::ios::binary);
	if (!file) {
		return(false);
	}
	std::ostringstream text;
	text << file.rdbuf();
	data = text.str();
	return(data.size() <= MAX_FILE);
}


// One wrapped line of a cue as it is drawn.
struct LineType
{
	std::string Label;
	std::string Body;
	float LabelWidth = 0.0f;
	float Width = 0.0f;
	unsigned LabelRgb = BODY_RGB;
};


void Split_Words(std::string const & text, std::vector<std::string> & words)
{
	size_t at = 0;
	while (at < text.size()) {
		while (at < text.size() && text[at] == ' ') at++;
		size_t end = at;
		while (end < text.size() && text[end] != ' ') end++;
		if (end > at) {
			words.push_back(text.substr(at, end - at));
		}
		at = end;
	}
}


void Wrap_Cue(ShellCanvasClass & canvas, CaptionCueType const & cue, float size, float avail, std::vector<LineType> & out)
{
	int const mode = AccessOptions.CaptionSpeakers;
	float const gap = size * 0.3f;

	out.clear();
	for (CaptionLineType const & source : cue.Lines) {
		std::string label;
		float labelw = 0.0f;
		if (mode != ACCESS_SPEAKERS_OFF && source.IsSpeakerStart && !source.Speaker.empty()) {
			label = source.Speaker + ":";
			labelw = canvas.Measure(label.c_str(), SHELL_FONT_BODY_BOLD, size);
		}

		std::vector<std::string> words;
		Split_Words(source.Text, words);
		LineType line;
		line.Label = label;
		line.LabelWidth = labelw;
		line.LabelRgb = mode == ACCESS_SPEAKERS_NAMES_COLOUR ? Speaker_Rgb(source.Speaker) : BODY_RGB;

		std::string body;
		for (std::string const & word : words) {
			std::string trial = body.empty() ? word : body + " " + word;
			float width = canvas.Measure(trial.c_str(), SHELL_FONT_BODY_BOLD, size) + (line.Label.empty() ? 0.0f : line.LabelWidth + gap);
			if (width > avail && !body.empty()) {
				line.Body = body;
				line.Width = canvas.Measure(body.c_str(), SHELL_FONT_BODY_BOLD, size) + (line.Label.empty() ? 0.0f : line.LabelWidth + gap);
				out.push_back(line);
				line = LineType();
				line.LabelRgb = out.back().LabelRgb;
				body = word;
			} else {
				body = trial;
			}
		}
		if (!body.empty() || !line.Label.empty()) {
			line.Body = body;
			line.Width = (body.empty() ? 0.0f : canvas.Measure(body.c_str(), SHELL_FONT_BODY_BOLD, size)) + (line.Label.empty() ? 0.0f : line.LabelWidth + (body.empty() ? 0.0f : gap));
			out.push_back(line);
		}
	}
}


void Grow_Halo(CaptionBlockType & block, int radius)
{
	size_t const width = (size_t)block.Width;
	size_t const height = (size_t)block.Height;
	std::vector<uint8_t> across(block.Cover.size(), 0);
	for (size_t row = 0; row < height; row++) {
		uint8_t const * from = block.Cover.data() + row * width;
		uint8_t * to = across.data() + row * width;
		for (size_t column = 0; column < width; column++) {
			size_t first = column > (size_t)radius ? column - (size_t)radius : 0;
			size_t last = std::min(width - 1, column + (size_t)radius);
			uint8_t best = 0;
			for (size_t at = first; at <= last; at++) {
				best = std::max(best, from[at]);
			}
			to[column] = best;
		}
	}

	block.Halo.assign(block.Cover.size(), 0);
	for (size_t row = 0; row < height; row++) {
		size_t first = row > (size_t)radius ? row - (size_t)radius : 0;
		size_t last = std::min(height - 1, row + (size_t)radius);
		for (size_t column = 0; column < width; column++) {
			uint8_t best = 0;
			for (size_t at = first; at <= last; at++) {
				best = std::max(best, across[at * width + column]);
			}
			block.Halo[row * width + column] = best;
		}
	}
}


struct TrackEntryType
{
	std::unique_ptr<CaptionTrackType> Track;
};

std::map<std::string, TrackEntryType> _Tracks;


CaptionTrackType const * Find_Track(std::string const & key)
{
	std::string const language = AccessOptions.CaptionLanguage;
	std::string const cache_key = language + "/" + key;
	auto found = _Tracks.find(cache_key);
	if (found != _Tracks.end()) {
		return(found->second.Track.get());
	}

	std::string const folder = Game_Folder() + "Captions\\";
	std::string data;
	std::string used;
	if (Read_File(folder + language + "\\" + key + ".vtt", data)) {
		used = language;
	} else if (!Same_Word(language, "en") && Read_File(folder + "en\\" + key + ".vtt", data)) {
		used = "en";
	}

	TrackEntryType entry;
	if (!used.empty()) {
		std::unique_ptr<CaptionTrackType> track(new CaptionTrackType);
		if (track->Parse(data.data(), data.size())) {
			DebugString("Captions: %s\\%s.vtt has %d cues.\n", used.c_str(), key.c_str(), track->Count());
			entry.Track = std::move(track);
		} else {
			DebugString("Captions: %s\\%s.vtt has no usable cue.\n", used.c_str(), key.c_str());
		}
	}
	CaptionTrackType const * result = entry.Track.get();
	_Tracks.emplace(cache_key, std::move(entry));
	return(result);
}


// The caption of a full-screen movie.
struct MovieCaptionType
{
	CaptionFollowType Follow;
	CaptionBlockType Block;
	int BlockCue = -2;
	int BlockWidth = 0;
	int BlockFont = 0;
	int BlockSpeakers = -1;
	CaptionTrackType const * BlockTrack = nullptr;
};

MovieCaptionType _Movie;

struct MovieOverlayCacheType
{
	CaptionTrackType const * Track = nullptr;
	int Cue = -2;
	int X = 0;
	int Y = 0;
	int Width = 0;
	int Height = 0;
	int Plate = -1;
	int Speakers = -1;
	bool Active = false;
};

MovieOverlayCacheType _MovieOverlay;

// The caption of the classic radar pane movie, drawn by Caption_Classic_Draw.
MovieCaptionType _Radar;
bool _RadarActive = false;


bool Block_Is_Current(MovieCaptionType const & state, int width, int font)
{
	return(state.Block.Is_Valid() && state.BlockCue == state.Follow.Cue && state.BlockWidth == width && state.BlockFont == font
		&& state.BlockSpeakers == AccessOptions.CaptionSpeakers && state.BlockTrack == state.Follow.Track);
}


void Build_For(MovieCaptionType & state, int width, int font)
{
	state.Block = CaptionBlockType();
	state.BlockCue = state.Follow.Cue;
	state.BlockWidth = width;
	state.BlockFont = font;
	state.BlockSpeakers = AccessOptions.CaptionSpeakers;
	state.BlockTrack = state.Follow.Track;
	if (state.Follow.Track != nullptr && state.Follow.Cue >= 0) {
		Caption_Block_Build(state.Block, (*state.Follow.Track)[state.Follow.Cue], width, font, 2);
	}
}

}


void CaptionFollowType::Reset(void)
{
	Name.clear();
	Track = nullptr;
	Cue = -2;
}


std::string Caption_Folder(void)
{
	return(Game_Folder() + "Captions\\");
}


int Caption_Font_Px(int screen_height)
{
	int const size = std::clamp(AccessOptions.CaptionSize, 0, 3);
	return(std::max(SIZE_FLOOR, (int)(screen_height * SIZE_SHARE[size] + 0.5f)));
}


int Caption_Block_Height(int font_px, int lines)
{
	int const pad = (int)std::ceil(font_px * 0.4f);
	return((int)std::ceil(lines * font_px * 1.25f) + pad * 2);
}


int Caption_Cue_Line_Count(CaptionCueType const & cue, int max_width, int font_px)
{
	if (cue.Lines.empty() || max_width < 64 || font_px < 8) {
		return(0);
	}
	ShellCanvasClass & canvas = Scratch_Canvas();
	if (!canvas.Resize(max_width, 64)) {
		return(0);
	}
	canvas.Reset_Transform();

	float const size = (float)font_px;
	std::vector<LineType> lines;
	Wrap_Cue(canvas, cue, size, (float)max_width - std::ceil(size * 0.4f) * 2.0f, lines);
	return((int)lines.size());
}


bool Caption_Block_Build(CaptionBlockType & block, CaptionCueType const & cue, int max_width, int font_px, int max_lines)
{
	block = CaptionBlockType();
	if (cue.Lines.empty() || max_width < 64 || font_px < 8 || max_lines < 1) {
		return(false);
	}

	ShellCanvasClass & canvas = Scratch_Canvas();
	if (!canvas.Resize(max_width, 64)) {
		return(false);
	}
	canvas.Reset_Transform();

	float size = (float)font_px;
	std::vector<LineType> lines;
	for (;;) {
		float pad = std::ceil(size * 0.4f);
		Wrap_Cue(canvas, cue, size, (float)max_width - pad * 2.0f, lines);
		if ((int)lines.size() <= max_lines || size <= font_px * 0.7f) {
			break;
		}
		size *= 0.92f;
	}
	if (lines.empty()) {
		return(false);
	}
	if ((int)lines.size() > max_lines) {
		lines.resize((size_t)max_lines);
		lines.back().Body += "...";
		lines.back().Width = canvas.Measure(lines.back().Body.c_str(), SHELL_FONT_BODY_BOLD, size)
			+ (lines.back().Label.empty() ? 0.0f : lines.back().LabelWidth + size * 0.3f);
	}

	float widest = 0.0f;
	for (LineType const & line : lines) {
		widest = std::max(widest, line.Width);
	}
	int const pad = (int)std::ceil(size * 0.4f);
	float const lineh = size * 1.25f;
	int const width = std::min(max_width, (int)std::ceil(widest) + pad * 2);
	int const height = (int)std::ceil((float)lines.size() * lineh) + pad * 2;
	if (!canvas.Resize(width, height)) {
		return(false);
	}
	canvas.Reset_Transform();
	canvas.Clear(0x000000);

	CaptionAlignType const align = cue.Align;
	float const inner = (float)(width - pad * 2);
	float const gap = size * 0.3f;
	block.Bands.clear();
	block.RowBand.assign((size_t)height, -1);
	for (size_t index = 0; index < lines.size(); index++) {
		LineType const & line = lines[index];
		float x = (float)pad;
		if (align == CAPTION_ALIGN_CENTER) {
			x += (inner - line.Width) / 2.0f;
		} else if (align == CAPTION_ALIGN_END) {
			x += inner - line.Width;
		}
		float const top = (float)pad + (float)index * lineh + (lineh - size * 1.2f) / 2.0f;

		CaptionBlockType::BandType band;
		band.Top = (int)std::floor((float)pad + (float)index * lineh);
		band.Bottom = std::min(height, (int)std::ceil((float)pad + (float)(index + 1) * lineh));
		band.LabelRgb = line.LabelRgb;
		if (!line.Label.empty()) {
			canvas.Text(x, top, line.Label.c_str(), SHELL_FONT_BODY_BOLD, size, 0xFFFFFF);
			band.LabelLeft = (int)std::floor(x) - 1;
			band.LabelRight = (int)std::ceil(x + line.LabelWidth) + 2;
			x += line.LabelWidth + gap;
		}
		if (!line.Body.empty()) {
			canvas.Text(x, top, line.Body.c_str(), SHELL_FONT_BODY_BOLD, size, 0xFFFFFF);
		}
		for (int row = band.Top; row < band.Bottom; row++) {
			block.RowBand[(size_t)row] = (int8_t)block.Bands.size();
		}
		block.Bands.push_back(band);
	}
	canvas.Sync();

	block.Width = width;
	block.Height = height;
	block.Cover.resize((size_t)width * height);
	uint32_t const * pixels = canvas.Get_Pixels();
	for (size_t at = 0; at < block.Cover.size(); at++) {
		block.Cover[at] = (uint8_t)((pixels[at] >> 8) & 0xFF);
	}
	Grow_Halo(block, std::max(1, (int)(size / 20.0f)));
	return(true);
}


void Caption_Block_Blit(Surface & surface, CaptionBlockType const & block, int x, int y, int plate_percent)
{
	if (!block.Is_Valid() || surface.Bytes_Per_Pixel() != 2) {
		return;
	}
	Rect const clip = Intersect(Rect(x, y, block.Width, block.Height), surface.Get_Rect());
	if (!clip.Is_Valid()) {
		return;
	}

	if (plate_percent < 0) {
		plate_percent = AccessOptions.CaptionBackground;
	}
	plate_percent = std::clamp(plate_percent, 0, 100);
	unsigned const plate = (unsigned)plate_percent * 255 / 100;
	bool const use_halo = plate_percent < 50;
	bool const is565 = Shell_Surface_Is_565();

	CompositeDirty_Push_Known_Lock();
	uint8_t * base = (uint8_t *)surface.Lock();
	if (base == nullptr) {
		CompositeDirty_Pop_Known_Lock();
		return;
	}
	int const stride = surface.Stride();

	for (int row = clip.Y; row < clip.Y + clip.Height; row++) {
		int const blockrow = row - y;
		int const band_index = block.RowBand[(size_t)blockrow];
		CaptionBlockType::BandType const * band = band_index >= 0 ? &block.Bands[(size_t)band_index] : nullptr;
		uint16_t * target = (uint16_t *)(base + (size_t)row * stride) + clip.X;
		size_t const first = (size_t)blockrow * block.Width + (size_t)(clip.X - x);
		for (int column = 0; column < clip.Width; column++, target++) {
			unsigned const cover = block.Cover[first + (size_t)column];
			unsigned const halo = use_halo ? block.Halo[first + (size_t)column] * 190u / 255u : 0u;
			if (plate == 0 && cover == 0 && halo == 0) {
				continue;
			}

			unsigned pixel = *target;
			unsigned r;
			unsigned g;
			unsigned b;
			if (is565) {
				r = (pixel >> 11) & 0x1F;
				g = (pixel >> 5) & 0x3F;
				b = pixel & 0x1F;
				r = (r << 3) | (r >> 2);
				g = (g << 2) | (g >> 4);
				b = (b << 3) | (b >> 2);
			} else {
				r = (pixel >> 10) & 0x1F;
				g = (pixel >> 5) & 0x1F;
				b = pixel & 0x1F;
				r = (r << 3) | (r >> 2);
				g = (g << 3) | (g >> 2);
				b = (b << 3) | (b >> 2);
			}

			unsigned dark = std::max(plate, halo);
			if (dark > 0) {
				r = r * (255 - dark) / 255;
				g = g * (255 - dark) / 255;
				b = b * (255 - dark) / 255;
			}

			if (cover > 0) {
				unsigned rgb = BODY_RGB;
				if (band != nullptr && band->LabelRight > band->LabelLeft) {
					int const at = clip.X - x + column;
					if (at >= band->LabelLeft && at < band->LabelRight) {
						rgb = band->LabelRgb;
					}
				}
				r = (r * (255 - cover) + ((rgb >> 16) & 0xFF) * cover) / 255;
				g = (g * (255 - cover) + ((rgb >> 8) & 0xFF) * cover) / 255;
				b = (b * (255 - cover) + (rgb & 0xFF) * cover) / 255;
			}

			if (is565) {
				*target = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
			} else {
				*target = (uint16_t)(((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3));
			}
		}
	}
	surface.Unlock();
	CompositeDirty_Pop_Known_Lock();
	CompositeDirty_Mark_Surface(&surface, clip);
}


CaptionTrackType const * Caption_Track_For_Movie(char const * movie_name)
{
	std::string const key = Movie_Key(movie_name);
	if (key.empty()) {
		return(nullptr);
	}
	return(Find_Track(key));
}


int Caption_Movie_Ms(VQAClass const & vqa)
{
	int fps = vqa.Get_Frame_Rate();
	if (fps <= 0) {
		fps = DEFAULT_FPS;
	}
	return((int)((int64_t)vqa.Get_Current_Frame() * 1000 / fps));
}


bool Caption_Follow(CaptionFollowType & follow, VQAClass const & vqa)
{
	if (!AccessOptions.CutsceneCaptions) {
		bool const changed = follow.Cue != -2;
		follow.Reset();
		return(changed);
	}

	if (follow.Track == nullptr || _stricmp(follow.Name.c_str(), vqa.Get_Filename()) != 0) {
		follow.Name = vqa.Get_Filename();
		follow.Track = Caption_Track_For_Movie(follow.Name.c_str());
		follow.Cue = -2;
	}

	int cue = follow.Track != nullptr ? follow.Track->Find(Caption_Movie_Ms(vqa)) : -1;
	if (cue == follow.Cue) {
		return(false);
	}
	follow.Cue = cue;
	return(true);
}


void Caption_Movie_Draw(Surface & surface, Rect const & area, VQAClass const & vqa)
{
	if (!AccessOptions.CutsceneCaptions || !area.Is_Valid()) {
		if (_Movie.Follow.Cue != -2) {
			_Movie.Follow.Reset();
			_Movie.Block = CaptionBlockType();
		}
		return;
	}

	Caption_Follow(_Movie.Follow, vqa);
	if (_Movie.Follow.Track == nullptr || _Movie.Follow.Cue < 0) {
		return;
	}

	int const width = std::max(64, area.Width * 88 / 100);
	int const font = Caption_Font_Px(surface.Get_Height());
	if (!Block_Is_Current(_Movie, width, font)) {
		Build_For(_Movie, width, font);
	}
	if (!_Movie.Block.Is_Valid()) {
		return;
	}

	CaptionCueType const & cue = (*_Movie.Follow.Track)[_Movie.Follow.Cue];
	int const margin = area.Height * 6 / 100;
	int x = area.X + (area.Width - _Movie.Block.Width) / 2;
	if (cue.Align == CAPTION_ALIGN_START) {
		x = area.X + area.Width * 6 / 100;
	} else if (cue.Align == CAPTION_ALIGN_END) {
		x = area.X + area.Width - area.Width * 6 / 100 - _Movie.Block.Width;
	}
	int y = area.Y + area.Height - margin - _Movie.Block.Height;
	if (cue.LinePercent >= 0) {
		y = std::min(area.Y + area.Height * cue.LinePercent / 100, y);
	}
	Caption_Block_Blit(surface, _Movie.Block, x, std::max(area.Y, y));
}


void Caption_Movie_Reset_Overlay(void)
{
	_MovieOverlay = MovieOverlayCacheType();
}


bool Caption_Movie_Overlay(Rect const & area, VQAClass const & vqa, int screen_height, Rect & out_rect, std::vector<uint8_t> & out_rgba, bool & out_changed)
{
	out_changed = false;
	if (!AccessOptions.CutsceneCaptions || !area.Is_Valid() || screen_height <= 0) {
		if (_Movie.Follow.Cue != -2) {
			_Movie.Follow.Reset();
			_Movie.Block = CaptionBlockType();
		}
		bool const was_active = _MovieOverlay.Active;
		_MovieOverlay = MovieOverlayCacheType();
		out_changed = was_active;
		return(false);
	}

	Caption_Follow(_Movie.Follow, vqa);
	if (_Movie.Follow.Track == nullptr || _Movie.Follow.Cue < 0) {
		bool const was_active = _MovieOverlay.Active;
		_MovieOverlay = MovieOverlayCacheType();
		out_changed = was_active;
		return(false);
	}

	int const width = std::max(64, area.Width * 88 / 100);
	int const font = Caption_Font_Px(screen_height);
	if (!Block_Is_Current(_Movie, width, font)) {
		Build_For(_Movie, width, font);
	}
	if (!_Movie.Block.Is_Valid()) {
		bool const was_active = _MovieOverlay.Active;
		_MovieOverlay = MovieOverlayCacheType();
		out_changed = was_active;
		return(false);
	}

	CaptionCueType const & cue = (*_Movie.Follow.Track)[_Movie.Follow.Cue];
	int const margin = area.Height * 6 / 100;
	int x = area.X + (area.Width - _Movie.Block.Width) / 2;
	if (cue.Align == CAPTION_ALIGN_START) {
		x = area.X + area.Width * 6 / 100;
	} else if (cue.Align == CAPTION_ALIGN_END) {
		x = area.X + area.Width - area.Width * 6 / 100 - _Movie.Block.Width;
	}
	int y = area.Y + area.Height - margin - _Movie.Block.Height;
	if (cue.LinePercent >= 0) {
		y = std::min(area.Y + area.Height * cue.LinePercent / 100, y);
	}
	y = std::max(area.Y, y);

	int const plate_percent = std::clamp(AccessOptions.CaptionBackground, 0, 100);
	out_rect = Rect(x, y, _Movie.Block.Width, _Movie.Block.Height);

	if (_MovieOverlay.Active
		&& _MovieOverlay.Track == _Movie.Follow.Track
		&& _MovieOverlay.Cue == _Movie.Follow.Cue
		&& _MovieOverlay.X == x
		&& _MovieOverlay.Y == y
		&& _MovieOverlay.Width == _Movie.Block.Width
		&& _MovieOverlay.Height == _Movie.Block.Height
		&& _MovieOverlay.Plate == plate_percent
		&& _MovieOverlay.Speakers == AccessOptions.CaptionSpeakers) {
		return(true);
	}

	unsigned const plate = (unsigned)plate_percent * 255u / 100u;
	bool const use_halo = plate_percent < 50;
	int const bw = _Movie.Block.Width;
	int const bh = _Movie.Block.Height;
	out_rgba.resize((size_t)bw * (size_t)bh * 4u);

	for (int row = 0; row < bh; row++) {
		int const band_index = _Movie.Block.RowBand[(size_t)row];
		CaptionBlockType::BandType const * band = band_index >= 0 ? &_Movie.Block.Bands[(size_t)band_index] : nullptr;
		size_t const row_off = (size_t)row * (size_t)bw;
		uint8_t * dst = out_rgba.data() + row_off * 4u;
		for (int col = 0; col < bw; col++, dst += 4) {
			unsigned const cover = _Movie.Block.Cover[row_off + (size_t)col];
			unsigned const halo = use_halo ? _Movie.Block.Halo[row_off + (size_t)col] * 190u / 255u : 0u;
			unsigned const dark = std::max(plate, halo);
			unsigned const trans = ((255u - dark) * (255u - cover) + 127u) / 255u;
			unsigned const out_a = 255u - trans;
			if (cover > 0) {
				unsigned rgb = BODY_RGB;
				if (band != nullptr && band->LabelRight > band->LabelLeft && col >= band->LabelLeft && col < band->LabelRight) {
					rgb = band->LabelRgb;
				}
				dst[0] = (uint8_t)((((rgb >> 16) & 0xFFu) * cover + 127u) / 255u);
				dst[1] = (uint8_t)((((rgb >> 8) & 0xFFu) * cover + 127u) / 255u);
				dst[2] = (uint8_t)(((rgb & 0xFFu) * cover + 127u) / 255u);
			} else {
				dst[0] = 0;
				dst[1] = 0;
				dst[2] = 0;
			}
			dst[3] = (uint8_t)out_a;
		}
	}

	_MovieOverlay.Track = _Movie.Follow.Track;
	_MovieOverlay.Cue = _Movie.Follow.Cue;
	_MovieOverlay.X = x;
	_MovieOverlay.Y = y;
	_MovieOverlay.Width = bw;
	_MovieOverlay.Height = bh;
	_MovieOverlay.Plate = plate_percent;
	_MovieOverlay.Speakers = AccessOptions.CaptionSpeakers;
	_MovieOverlay.Active = true;
	out_changed = true;
	return(true);
}


void Caption_Radar_Update(VQAClass const & vqa)
{
	_RadarActive = AccessOptions.CutsceneCaptions;
	if (_RadarActive) {
		Caption_Follow(_Radar.Follow, vqa);
	}
}


void Caption_Radar_End(void)
{
	_RadarActive = false;
	_Radar.Follow.Reset();
	_Radar.Block = CaptionBlockType();
	_Radar.BlockCue = -2;
}


void Caption_Classic_Draw(void)
{
	if (!_RadarActive || CompositeSurface == nullptr || _Radar.Follow.Track == nullptr || _Radar.Follow.Cue < 0) {
		return;
	}
	Rect const view = Intersect(Tactical_Screen_Rect(), CompositeSurface->Get_Rect());
	if (!view.Is_Valid()) {
		return;
	}

	int const width = std::max(64, view.Width * 80 / 100);
	int const font = Caption_Font_Px(CompositeSurface->Get_Height());
	if (!Block_Is_Current(_Radar, width, font)) {
		Build_For(_Radar, width, font);
	}
	if (!_Radar.Block.Is_Valid()) {
		return;
	}

	int const x = view.X + (view.Width - _Radar.Block.Width) / 2;
	int const y = view.Y + view.Height - view.Height * 7 / 100 - _Radar.Block.Height;
	Video_Ui_Scope_Rect(x - 2, y - 2, _Radar.Block.Width + 4, _Radar.Block.Height + 4);

	// The battlefield may be a key colour under the GPU world view, so the plate never lets it show.
	Caption_Block_Blit(*CompositeSurface, _Radar.Block, x, y, 100);
}
