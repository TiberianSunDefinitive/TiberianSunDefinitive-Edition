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

#include "always.h"

#include "ahandle.h"

#include "audiodsp.h"
#include "audioengine.h"
#include "dsaudio.h"
#include "dbgprint.h"
#include "gametime.h"
#include "vqaplayp.h"

#include <algorithm>
#include <cassert>

Ahandle _handles[Ahandle::MAX_HANDLES];

AHANDLE_CALLBACK_1 _AHandleCallbackFunc1;
AHANDLE_CALLBACK_2 _AHandleCallbackFunc2;

static float Vqa_Linear_Gain(unsigned int volume)
{
	int const ds = Convert_HMI_To_Direct_Sound_Volume(std::clamp(static_cast<int>(volume & 255u), 0, 255));
	if (ds <= -10000) {
		return 0.0f;
	}
	return std::clamp(AudioDsp::Db_To_Gain(static_cast<float>(ds) / 100.0f), 0.0f, 1.0f);
}

/// private, call handler instead

long __cdecl Open_Audio_Handler(VQAHandleP *vqap, AhandleInitParams *params, long);
long __cdecl Close_Audio_Handler(VQAHandleP *vqap);
long __cdecl Start_Audio_Handler(VQAHandleP *vqap);
long __cdecl Stop_Audio_Handler(VQAHandleP *vqap);
long __cdecl Play_Audio_Handler(VQAHandleP *vqap);
long __cdecl Pause_Audio_Handler(VQAHandleP *vqap);
long __cdecl Resume_Audio_Handler(VQAHandleP *vqap);
long __cdecl Load_Audio_Handler(VQAHandleP *vqap, void *buffer, long nbytes);
void CALLBACK AudioCallback(UINT uTimerID, UINT, DWORD_PTR dwUser, DWORD_PTR, DWORD_PTR);
_STATIC unsigned long Get_Playback_Position(VQAHandle *vqa, Ahandle *handle, VQAConfig *config);
_STATIC BOOL Push_Vqa_Audio_Block(VQAHandleP *vqap);

unsigned long __cdecl Timer_Callback_Audio_Handler(VQAHandle *vqa)
{
	VQAHandleP    *vqap = (VQAHandleP *)vqa;
	VQAConfig     *config = &vqap->Config;
	Ahandle       *handle = &_handles[vqap->AudioHandleIndex];
	unsigned long d;
	unsigned long t;

	if (handle->Flags & AHANDLEF_IS_PAUSED) {
		return(handle->TickCount);
	}

	t = Simple_Timer_Callback_Audio_Handler(NULL) - handle->PauseAdjust;
	d = Get_Playback_Position(vqa, handle, config);

	if (d > 0 && d <= handle->LastPlaybackPosition) {
		if (t > handle->LastTimerTick) {
			d = (t - handle->LastTimerTick);
			handle->LastTimerTick = t;
			handle->TickCount += d;
		}
	} else {
		handle->LastPlaybackPosition = d;
		handle->LastTimerTick = t;
		handle->TickCount = (VQA_TIMETICKS * (d / (vqap->Channels * (vqap->BitsPerSample >> 3))) / vqap->SampleRate);

		if (handle->TickCount >= config->LatencyAdjustment) {
			handle->TickCount -= config->LatencyAdjustment;
		} else {
			handle->TickCount = 0;
		}
	}
	return(handle->TickCount);
}


unsigned long Get_Playback_Position(VQAHandle *vqa, Ahandle *audio, VQAConfig *config)
{
	VQAHandleP *vqap = (VQAHandleP *)vqa;

	assert(vqap != 0);
	assert(audio != 0);
	assert(config != 0);

	EnterCriticalSection(&audio->CriticalSection);
	uint64_t totalbytes = audio->Stream ? AudioEngine::Stream_Played_Bytes(audio->Stream) : 0;
	long r = vqap->RepeatedBuffers;
	LeaveCriticalSection(&audio->CriticalSection);

	uint64_t repeat_bytes = static_cast<uint64_t>(config->HMIBufSize) * static_cast<uint64_t>(std::max(0L, r));
	uint64_t dma_diff = (totalbytes > repeat_bytes) ? (totalbytes - repeat_bytes) : 0;
	return static_cast<unsigned long>(dma_diff);
}


intptr_t __cdecl Stream_Audio_Handler(VQAHandle *vqa, long action, void *buffer, long nbytes)
{
	VQAHandleP *vqap = (VQAHandleP *)vqa;
	VQAConfig *config;

	long error = VQAERR_NONE;

	switch (action) {

		case VQAAUDIO_INIT:
			config = &vqap->Config;
			config->TimerCallback = Simple_Timer_Callback_Audio_Handler;
			config->RefreshRate = VQA_TIMETICKS;
			break;

		case VQAAUDIO_OPEN:
			error = Open_Audio_Handler((VQAHandleP *)vqa, (AhandleInitParams *)buffer, nbytes);
			break;

		case VQAAUDIO_CLOSE:
			error = Close_Audio_Handler((VQAHandleP *)vqa);
			break;

		case VQAAUDIO_START:
			error = Start_Audio_Handler((VQAHandleP *)vqa);
			break;

		case VQAAUDIO_LOAD:
			error = Load_Audio_Handler((VQAHandleP *)vqa, buffer, nbytes);
			break;

		case VQAAUDIO_PAUSE:
			error = Pause_Audio_Handler((VQAHandleP *)vqa);
			break;

		case VQAAUDIO_PLAY:
			error = Play_Audio_Handler((VQAHandleP *)vqa);
			break;

		case VQAAUDIO_STOP:
			error = Stop_Audio_Handler((VQAHandleP *)vqa);
			break;
	}

	return(error);
}


long __cdecl Open_Audio_Handler(VQAHandleP *vqap, AhandleInitParams *params, long b)
{
	DebugString("Opening VQ audio handler (AudioEngine)\n");

	if (!Audio_Available()) {
		return(VQAERR_AUDIO);
	}

	int index = 0;
	while (index < Ahandle::MAX_HANDLES) {
		if (!_handles[index].Used) {
			break;
		}
		index++;
	}

	if (index != 1 && b == sizeof(AhandleInitParams)) {
		VQAConfig *config = &vqap->Config;
		vqap->AudioHandleIndex = index;

		Ahandle *handle = &_handles[index];
		memset(handle, 0, sizeof(*handle));
		handle->Used = TRUE;
		handle->Volume = config->Volume;
		config->LatencyAdjustment = 0;

		InitializeCriticalSection(&handle->CriticalSection);

		if (config->AudioRate != -1) {
			handle->SampleRate = config->AudioRate;
		} else {
			if (config->FrameRate != vqap->FrameRate) {
				handle->SampleRate = params->SampleRate * (unsigned)config->FrameRate / vqap->FrameRate;
			} else {
				handle->SampleRate = params->SampleRate;
			}
		}

		handle->Channels = params->Channels;
		handle->BitsPerSample = params->BitsPerSample;
		handle->InitFlags = params->Flags;
		_AHandleCallbackFunc1 = (AHANDLE_CALLBACK_1)params->Callback1;
		_AHandleCallbackFunc2 = (AHANDLE_CALLBACK_2)params->Callback2;

		if (timeBeginPeriod(1000 / VQA_TIMETICKS) != TIMERR_NOCANDO) {
			handle->TimerHandle = timeSetEvent(1000 / VQA_TIMETICKS, 1, AudioCallback, (DWORD_PTR)vqap, TIME_PERIODIC);
			if (handle->TimerHandle != 0) {
				return(VQAERR_NONE);
			}
			return(VQAERR_AUDIO);
		}
	}
	return(VQAERR_AUDIO);
}


long __cdecl Close_Audio_Handler(VQAHandleP *vqap)
{
	Ahandle *handle = &_handles[vqap->AudioHandleIndex];

	if (handle->Used == 1) {
		if (handle->Stream != NULL) {
			Stop_Audio_Handler(vqap);
		}

		timeKillEvent(handle->TimerHandle);
		handle->TimerHandle = 0;
		timeEndPeriod(1000 / VQA_TIMETICKS);
		handle->Used = false;
		DeleteCriticalSection(&handle->CriticalSection);
	}

	return(VQAERR_NONE);
}


long __cdecl Start_Audio_Handler(VQAHandleP *vqap)
{
	VQAConfig *config = &vqap->Config;
	Ahandle *audio = &_handles[vqap->AudioHandleIndex];

	if (audio->Flags & AHANDLEF_IS_PAUSED) {
		return(Play_Audio_Handler(vqap));
	}

	EnterCriticalSection(&audio->CriticalSection);

	if (audio->Stream != NULL) {
		AudioEngine::Destroy_Stream(audio->Stream);
		audio->Stream = NULL;
	}

	audio->SecondaryBufferSize = std::max<unsigned long>(config->HMIBufSize * 2, 16384u);
	AudioEngine::PcmFormat const fmt = (audio->BitsPerSample == 8) ? AudioEngine::PCM_U8 : AudioEngine::PCM_S16;
	audio->Stream = AudioEngine::Create_Stream(
		AudioEngine::BUS_MOVIE,
		fmt,
		std::clamp<int>(audio->Channels, 1, 2),
		std::max<int>(audio->SampleRate, 8000),
		static_cast<int>(audio->SecondaryBufferSize));

	if (audio->Stream == NULL) {
		LeaveCriticalSection(&audio->CriticalSection);
		return(VQAERR_AUDIO);
	}

	_AHandleCallbackFunc1((VQAHandle *)vqap);
	_AHandleCallbackFunc1((VQAHandle *)vqap);
	audio->AudioBufWriteIndex = 0;
	audio->EndLastAudioChunk = 0;
	audio->ChunksMovedToAudioBuffer = 0;

	AudioEngine::Stream_Set_Volume(audio->Stream, Vqa_Linear_Gain(audio->Volume));
	bool const ok = AudioEngine::Stream_Start(audio->Stream);
	LeaveCriticalSection(&audio->CriticalSection);
	return(ok ? VQAERR_NONE : VQAERR_AUDIO);
}


long __cdecl Load_Audio_Handler(VQAHandleP *vqap, void *buffer, long nbytes)
{
	Ahandle *handle = &_handles[vqap->AudioHandleIndex];

	if (buffer != NULL && nbytes != 0) {
		EnterCriticalSection(&handle->CriticalSection);
		if (handle->AudioBufInUse[handle->AudioBufReadIndex] == TRUE) {
			LeaveCriticalSection(&handle->CriticalSection);
			return(VQAERR_AUDIO);
		}
		int readindex = handle->AudioBufReadIndex;
		handle->AudioBuf[readindex] = buffer;
		handle->AudioBufSize[readindex] = nbytes;
		handle->AudioBufInUse[readindex] = TRUE;
		Push_Vqa_Audio_Block(vqap);
		int index = readindex + 1;
		if (index >= Ahandle::MAX_BUFFERS) {
			index = 0;
		}
		handle->AudioBufReadIndex = index;
		LeaveCriticalSection(&handle->CriticalSection);
		return(VQAERR_NONE);
	}
	return(VQAERR_AUDIO);
}


long __cdecl Pause_Audio_Handler(VQAHandleP *vqap)
{
	Ahandle *handle = &_handles[vqap->AudioHandleIndex];

	EnterCriticalSection(&handle->CriticalSection);
	if (handle->Used == true && handle->Stream != NULL) {
		AudioEngine::Stream_Stop(handle->Stream);
	}
	handle->Flags |= AHANDLEF_IS_PAUSED;
	LeaveCriticalSection(&handle->CriticalSection);

	return(VQAERR_NONE);
}


long __cdecl Play_Audio_Handler(VQAHandleP *vqap)
{
	Ahandle *handle = &_handles[vqap->AudioHandleIndex];

	if (!handle->Used || handle->Stream == NULL) {
		return(VQAERR_AUDIO);
	}

	EnterCriticalSection(&handle->CriticalSection);
	long rc = VQAERR_AUDIO;
	if (AudioEngine::Stream_Start(handle->Stream)) {
		handle->PauseAdjust = Simple_Timer_Callback_Audio_Handler(NULL) - handle->LastTimerTick;
		handle->Flags &= ~AHANDLEF_IS_PAUSED;
		rc = VQAERR_NONE;
	}
	LeaveCriticalSection(&handle->CriticalSection);

	return(rc);
}


long __cdecl Stop_Audio_Handler(VQAHandleP *vqap)
{
	Ahandle *handle = &_handles[vqap->AudioHandleIndex];

	if (handle->Stream != NULL) {
		EnterCriticalSection(&handle->CriticalSection);
		AudioEngine::Destroy_Stream(handle->Stream);
		handle->Stream = NULL;
		handle->AudioBufReadIndex = 0;
		handle->AudioBufWriteIndex = 0;
		for (int i = 0; i < Ahandle::MAX_BUFFERS; i++) {
			handle->AudioBufInUse[i] = false;
		}
		LeaveCriticalSection(&handle->CriticalSection);
	}
	return(VQAERR_NONE);
}


void CALLBACK AudioCallback(UINT uTimerID, UINT, DWORD_PTR dwUser, DWORD_PTR, DWORD_PTR)
{
	VQAHandle *vqa = (VQAHandle *)dwUser;
	VQAHandleP *vqap = (VQAHandleP *)dwUser;
	Ahandle *audio = &_handles[vqap->AudioHandleIndex];

	if (InterlockedIncrement(&audio->SuspendAudioCallback) != TRUE || (audio->Flags & AHANDLEF_IS_PAUSED)) {
		InterlockedDecrement(&audio->SuspendAudioCallback);
		return;
	}

	EnterCriticalSection(&audio->CriticalSection);

	if (!audio->Stream || audio->TimerHandle != uTimerID) {
		LeaveCriticalSection(&audio->CriticalSection);
		InterlockedDecrement(&audio->SuspendAudioCallback);
		return;
	}

	if (!AudioEngine::Stream_Is_Playing(audio->Stream)) {
		LeaveCriticalSection(&audio->CriticalSection);
		InterlockedDecrement(&audio->SuspendAudioCallback);
		return;
	}

	int const buffered = AudioEngine::Stream_Buffered_Bytes(audio->Stream);
	if (buffered <= static_cast<int>(audio->SecondaryBufferSize / 2)) {
		_AHandleCallbackFunc2((VQAHandle *)vqa, audio->AudioBuf[audio->AudioBufWriteIndex]);
		audio->ChunksMovedToAudioBuffer++;
		int index = audio->AudioBufWriteIndex + 1;
		if (index >= Ahandle::MAX_BUFFERS) {
			index = 0;
		}
		audio->AudioBufInUse[audio->AudioBufWriteIndex] = FALSE;
		_AHandleCallbackFunc1((VQAHandle *)vqa);
		if (audio->AudioBufInUse[index]) {
			audio->AudioBufWriteIndex = index;
		}
	}

	LeaveCriticalSection(&audio->CriticalSection);
	InterlockedDecrement(&audio->SuspendAudioCallback);
}


BOOL Push_Vqa_Audio_Block(VQAHandleP *vqap)
{
	Ahandle *audio = &_handles[vqap->AudioHandleIndex];
	if (audio->Stream == NULL) {
		return(FALSE);
	}
	int const index = audio->AudioBufReadIndex;
	int const nbytes = static_cast<int>(audio->AudioBufSize[index]);
	if (audio->AudioBuf[index] == NULL || nbytes <= 0) {
		return(FALSE);
	}
	AudioEngine::Stream_Write(audio->Stream, audio->AudioBuf[index], nbytes);
	audio->LastChunkPosition = audio->EndLastAudioChunk;
	audio->EndLastAudioChunk = (audio->EndLastAudioChunk + audio->AudioBufSize[index]) % audio->SecondaryBufferSize;
	return(TRUE);
}


unsigned long __cdecl Simple_Timer_Callback_Audio_Handler(VQAHandle *vqa)
{
	return(Get_Game_Time_50());
}


void Pause_All_Audio_Handler(void)
{
	for (int i = 0; i < Ahandle::MAX_HANDLES; i++) {
		Ahandle *handle = &_handles[i];
		if (handle->Used == true && handle->Stream != NULL) {
			EnterCriticalSection(&handle->CriticalSection);
			AudioEngine::Stream_Stop(handle->Stream);
			handle->Flags |= AHANDLEF_IS_PAUSED;
			LeaveCriticalSection(&handle->CriticalSection);
		}
	}
}


void Resume_All_Audio_Handler(void)
{
	for (int i = 0; i < Ahandle::MAX_HANDLES; i++) {
		Ahandle *handle = &_handles[i];
		if (handle->Used == true && handle->Stream != NULL) {
			EnterCriticalSection(&handle->CriticalSection);
			AudioEngine::Stream_Start(handle->Stream);
			handle->Flags &= ~AHANDLEF_IS_PAUSED;
			LeaveCriticalSection(&handle->CriticalSection);
		}
	}
}


long __cdecl Lock_Audio_Handler(void)
{
	return(1);
}


long __cdecl Unlock_Audio_Handler(void)
{
	return(1);
}
