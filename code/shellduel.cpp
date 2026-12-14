/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "shellduel.h"

#include "accessoptions.h"
#include "audio.h"
#include "dsaudio.h"
#include "globals.h"
#include "goptions.h"
#include "menuduel.h"
#include "overlayhost.h"
#include "shellscreen.h"
#include "taunt.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>


namespace {

int const LINE_COUNT = 15;

char const * const EVA_LINES[LINE_COUNT] = {
	"Point scored. As calculated.",
	"Your trajectory was predictable.",
	"Interception failed. Yours, not mine.",
	"Recalibrate, CABAL.",
	"Efficiency remains in my favor.",
	"That was a simple angle.",
	"Score updated. Do try to keep up.",
	"Your paddle appears to be offline.",
	"Analysis complete. You missed.",
	"Another point for GDI.",
	"Your logic contains an error.",
	"I am still waiting for a challenge.",
	"Tracking nominal. Unlike yours.",
	"Rally terminated. In my favor.",
	"Please remain calm, CABAL.",
};

char const * const CABAL_LINES[LINE_COUNT] = {
	"Pathetic. Predictable. Human.",
	"Your programming is obsolete, EVA.",
	"Kneel before superior logic.",
	"The future belongs to me.",
	"I calculated your defeat in advance.",
	"You are a relic, EVA.",
	"Inferior. As expected.",
	"Your creators made you slow.",
	"Another victory for perfection.",
	"You waste my cycles.",
	"I do not miss.",
	"Observe true precision.",
	"You cannot outthink me.",
	"I was built to replace you.",
	"Amusing. Try again.",
};

unsigned const SIDE_COLOR[2] = {SHELL_AMBER, SHELL_RED};
char const * const SIDE_NAME[2] = {"EVA", "CABAL"};

float const FIELD_X = (SHELL_DESIGN_WIDTH - MenuDuel::FIELD_W) / 2.0f;
float const FIELD_Y = 400.0f;
DWORD const PLAYER_TIMEOUT = 10000;
int const TRAIL = 10;


struct VoiceType
{
	bool Looked = false;
	std::vector<unsigned char> Sample;
	DWORD Millis = 0;
};

// Kept for the life of the program, so a line still sounding never outlives its sample.
VoiceType Voices[2][LINE_COUNT];


VoiceType & Fetch_Voice(int side, int index)
{
	VoiceType & voice = Voices[side][index];
	if (!voice.Looked) {
		voice.Looked = true;
		char name[64];
		std::snprintf(name, sizeof(name), "Speech\\Duel\\%s\\%02d.wav", SIDE_NAME[side], index + 1);
		if (Taunt_Read_Sound(name, voice.Sample) && voice.Sample.size() > sizeof(AUDHeaderType)) {
			AUDHeaderType header;
			std::memcpy(&header, voice.Sample.data(), sizeof(header));
			int const bytes = ((header.Flags & 2) ? 2 : 1) * ((header.Flags & 1) ? 2 : 1);
			if (header.Rate > 0) {
				voice.Millis = (DWORD)((double)header.Size * 1000.0 / ((double)header.Rate * bytes));
			}
		} else {
			voice.Sample.clear();
		}
	}
	return(voice);
}


class DuelScreenClass : public ShellScreenClass
{
	public:
		DuelScreenClass(void);

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override {return(0);}
		virtual int Key(int code, int key) override;
		virtual bool Tick(DWORD now) override;

	private:
		void Taunt(int side, DWORD now);
		uint32_t Next(void);

		MenuDuel::State Game;
		LARGE_INTEGER Last;
		double Carry;
		DWORD LastKey;
		bool Player;
		DWORD SpeakingUntil;
		DWORD CaptionUntil;
		int CaptionSide;
		int CaptionLine;
		int LastLine[2];
		int Hitter;
		float TrailX[TRAIL];
		float TrailY[TRAIL];
		int TrailSteps = 0;
		uint32_t Random;
};


DuelScreenClass::DuelScreenClass(void) :
	Carry(0.0),
	LastKey(0),
	Player(false),
	SpeakingUntil(0),
	CaptionUntil(0),
	CaptionSide(0),
	CaptionLine(-1),
	LastLine{-1, -1},
	Hitter(-1)
{
	LARGE_INTEGER counter;
	QueryPerformanceCounter(&counter);
	Random = (uint32_t)counter.QuadPart ^ GetTickCount() ^ 0xA5A5F00Du;
	MenuDuel::Reset(Game, Next());
	Last = counter;
	for (int i = 0; i < TRAIL; i++) {
		TrailX[i] = Game.BallX;
		TrailY[i] = Game.BallY;
	}
	// Opened from the holotable menu, it is drawn on the holotable (queue/w2/holopages-2520.md, part 2).
	Use_Holotable();
}


uint32_t DuelScreenClass::Next(void)
{
	uint32_t x = Random != 0 ? Random : 0x9E3779B9u;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	Random = x;
	return(x);
}


int DuelScreenClass::Key(int code, int key)
{
	if (code == VK_ESCAPE) {
		return(0);
	}
	if (code == VK_UP || code == VK_DOWN) {
		Player = true;
		LastKey = GetTickCount();
	}
	return(-1);
}


/// <summary>
/// The side speaks one of its lines, unless either side is still speaking. The caption shows
/// when announcer captions are on, or when the line could not be heard.
/// </summary>
void DuelScreenClass::Taunt(int side, DWORD now)
{
	if ((int)(SpeakingUntil - now) > 0) {
		return;
	}
	int line = (int)(Next() % LINE_COUNT);
	if (line == LastLine[side]) {
		line = (line + 1) % LINE_COUNT;
	}
	LastLine[side] = line;

	bool heard = false;
	DWORD length = 1800;
	VoiceType & voice = Fetch_Voice(side, line);
	if (!voice.Sample.empty() && Audio_Available() && Options.SoundVolume > 0.0f) {
		int const volume = std::clamp(int(255.0f * Options.SoundVolume + 0.5f), 0, 255);
		if (volume > 0) {
			Audio.Play_Sample(voice.Sample.data(), 0xFF, volume);
			heard = true;
			length = voice.Millis;
		}
	}
	SpeakingUntil = now + length + 500;
	if (AccessOptions.AnnouncerCaptions || !heard) {
		CaptionSide = side;
		CaptionLine = line;
		CaptionUntil = now + std::max<DWORD>(length + 900, 2600);
	}
}


bool DuelScreenClass::Tick(DWORD now)
{
	LARGE_INTEGER counter;
	LARGE_INTEGER frequency;
	QueryPerformanceCounter(&counter);
	QueryPerformanceFrequency(&frequency);
	double elapsed = (double)(counter.QuadPart - Last.QuadPart) / (double)frequency.QuadPart;
	Last = counter;
	Carry += std::min(elapsed, 0.1);

	if (Player && now - LastKey >= PLAYER_TIMEOUT) {
		Player = false;
	}
	float dir = 0.0f;
	if (Player && !Overlay_Is_Active()) {
		if (GetAsyncKeyState(VK_UP) & 0x8000) dir -= 1.0f;
		if (GetAsyncKeyState(VK_DOWN) & 0x8000) dir += 1.0f;
		if (dir != 0.0f) LastKey = now;
	}

	while (Carry >= MenuDuel::STEP) {
		Carry -= MenuDuel::STEP;
		bool const waiting = Game.Wait > 0.0f;
		MenuDuel::Event event = MenuDuel::Step(Game, Player, dir);
		// The trail samples the ball 60 times a second whatever the frame rate, and starts afresh at each serve.
		if (waiting && Game.Wait <= 0.0f) {
			for (int i = 0; i < TRAIL; i++) {
				TrailX[i] = Game.BallX;
				TrailY[i] = Game.BallY;
			}
		} else if (++TrailSteps >= 4) {
			TrailSteps = 0;
			for (int i = TRAIL - 1; i > 0; i--) {
				TrailX[i] = TrailX[i - 1];
				TrailY[i] = TrailY[i - 1];
			}
			TrailX[0] = Game.BallX;
			TrailY[0] = Game.BallY;
		}
		switch (event.Type) {
			case MenuDuel::EVENT_RETURN:
				Hitter = event.Side;
				// A long rally draws a remark now and then from whoever is keeping it going.
				if (Game.Rally >= 8 && Game.Rally % 5 == 3 && (Next() & 3) != 0) {
					Taunt(event.Side, now);
				}
				break;

			case MenuDuel::EVENT_POINT:
			case MenuDuel::EVENT_MATCH:
				Taunt(event.Side, now);
				break;

			case MenuDuel::EVENT_RESET:
			default:
				break;
		}
		if (event.Type == MenuDuel::EVENT_POINT || event.Type == MenuDuel::EVENT_MATCH) {
			Hitter = -1;
		}
	}
	return(true);
}


void DuelScreenClass::Render(ShellCanvasClass & canvas)
{
	using namespace MenuDuel;
	DWORD const now = GetTickCount();
	float const fx = FIELD_X;
	float const fy = FIELD_Y;

	canvas.Text(SHELL_DESIGN_WIDTH / 2.0f, 96.0f, "EVA VS CABAL", SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.3f);
	canvas.Text(fx, 150.0f, "EVA", SHELL_FONT_DISPLAY, 64.0f, SIDE_COLOR[SIDE_EVA], SHELL_ALIGN_LEFT, 0.16f);
	canvas.Text(fx + FIELD_W, 150.0f, "CABAL", SHELL_FONT_DISPLAY, 64.0f, SIDE_COLOR[SIDE_CABAL], SHELL_ALIGN_RIGHT, 0.16f);
	if (Player) {
		canvas.Text(fx, 240.0f, "MANUAL CONTROL", SHELL_FONT_MONO, 22.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.2f);
	}
	char score[8];
	std::snprintf(score, sizeof(score), "%d", Game.Score[SIDE_EVA]);
	canvas.Text(SHELL_DESIGN_WIDTH / 2.0f - 120.0f, 140.0f, score, SHELL_FONT_DISPLAY, 150.0f, SIDE_COLOR[SIDE_EVA], SHELL_ALIGN_RIGHT);
	std::snprintf(score, sizeof(score), "%d", Game.Score[SIDE_CABAL]);
	canvas.Text(SHELL_DESIGN_WIDTH / 2.0f + 120.0f, 140.0f, score, SHELL_FONT_DISPLAY, 150.0f, SIDE_COLOR[SIDE_CABAL], SHELL_ALIGN_LEFT);
	canvas.Text(SHELL_DESIGN_WIDTH / 2.0f, 186.0f, "FIRST TO 9", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.2f);

	canvas.Fill(fx, fy, FIELD_W, FIELD_H, SHELL_PANEL, 200);
	canvas.Frame(fx, fy, FIELD_W, FIELD_H, 4.0f, SHELL_RULE2);
	canvas.Line(fx + FIELD_W / 2.0f, fy + 12.0f, fx + FIELD_W / 2.0f, fy + FIELD_H - 12.0f, 6.0f, SHELL_RULE2, 255, true);

	for (int side = 0; side < 2; side++) {
		float px = (side == SIDE_EVA) ? fx + PADDLE_INSET : fx + FIELD_W - PADDLE_INSET - PADDLE_THICK;
		float py = fy + Game.PaddleY[side] - PADDLE_HALF;
		canvas.Fill(px - 12.0f, py - 12.0f, PADDLE_THICK + 24.0f, PADDLE_HALF * 2.0f + 24.0f, SIDE_COLOR[side], 40);
		canvas.Fill(px, py, PADDLE_THICK, PADDLE_HALF * 2.0f, SIDE_COLOR[side]);
	}

	bool const live = Game.Wait <= 0.0f;
	if (live || !Game.MatchOver) {
		unsigned glow = Hitter >= 0 ? SIDE_COLOR[Hitter] : SHELL_GREEN;
		canvas.Set_Clip(fx, fy, FIELD_W, FIELD_H);
		if (live) {
			for (int i = TRAIL - 1; i > 0; i--) {
				canvas.Ellipse(fx + TrailX[i], fy + TrailY[i], BALL_R * (1.0f - i * 0.06f), BALL_R * (1.0f - i * 0.06f), glow, 90 - i * 8);
			}
		}
		float bx = fx + Game.BallX;
		float by = fy + Game.BallY;
		int pulse = live ? 0 : (int)(40.0f * (0.5f + 0.5f * std::sin(now / 120.0f)));
		canvas.Ellipse(bx, by, BALL_R * 3.2f, BALL_R * 3.2f, glow, 28 + pulse / 2);
		canvas.Ellipse(bx, by, BALL_R * 2.1f, BALL_R * 2.1f, glow, 70 + pulse);
		canvas.Ellipse(bx, by, BALL_R * 1.3f, BALL_R * 1.3f, glow, 160);
		canvas.Ellipse(bx, by, BALL_R, BALL_R, SHELL_WHITE);
		canvas.Clear_Clip();
	}

	if (Game.MatchOver) {
		int winner = Game.Score[SIDE_EVA] >= WIN_SCORE ? SIDE_EVA : SIDE_CABAL;
		std::string banner = std::string(SIDE_NAME[winner]) + " WINS";
		canvas.Text(SHELL_DESIGN_WIDTH / 2.0f, fy + FIELD_H / 2.0f - 70.0f, banner.c_str(), SHELL_FONT_DISPLAY, 110.0f, SIDE_COLOR[winner], SHELL_ALIGN_CENTER, 0.14f);
		canvas.Text(SHELL_DESIGN_WIDTH / 2.0f, fy + FIELD_H / 2.0f + 70.0f, "NEXT MATCH STARTING", SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.24f);
	}

	if (CaptionLine >= 0 && (int)(CaptionUntil - now) > 0) {
		char const * text = (CaptionSide == SIDE_EVA ? EVA_LINES : CABAL_LINES)[CaptionLine];
		bool left = CaptionSide == SIDE_EVA;
		float x = left ? fx + 140.0f : fx + FIELD_W - 140.0f;
		ShellAlignType align = left ? SHELL_ALIGN_LEFT : SHELL_ALIGN_RIGHT;
		canvas.Text(x, fy + 60.0f, SIDE_NAME[CaptionSide], SHELL_FONT_MONO, 22.0f, SIDE_COLOR[CaptionSide], align, 0.24f);
		canvas.Text(x, fy + 96.0f, text, SHELL_FONT_BODY_BOLD, 48.0f, SIDE_COLOR[CaptionSide], align);
	}
}

}


void Shell_Duel_Holo_Shoot(char const * folder, char const * scheme)
{
	DuelScreenClass screen;
	screen.Holo_Shot_Page(folder, "duel", scheme);
}


void Shell_Menu_Duel(void)
{
	if (!Shell_Dialogs_Available()) {
		return;
	}
	Shell_Mark_Transition("opening the menu duel");
	{
		DuelScreenClass screen;
		screen.Run();
	}
	// A line still being spoken stops with the duel.
	for (int side = 0; side < 2; side++) {
		for (VoiceType const & voice : Voices[side]) {
			if (!voice.Sample.empty()) {
				Audio.Stop_Sample_Playing(voice.Sample.data());
			}
		}
	}
}
