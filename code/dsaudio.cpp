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

#include <atomic>
#include <mutex>
#include <thread>

#include "dsaudio.h"

#include "audiotick.h"
#include "ccfile.h"
#include "data.h"
#include "dbgprint.h"
#include "globals.h" // for GameInFocus
#include "ion.h"
#include "ionradio.h"
#include "goptions.h"
#include "language/language.h"
#include "soscomp.h"
#include "sosseek.h"
#include "speechenvelopejob.h"
#include "winfix.h"

#include <algorithm>
#include <new>
#include <string.h>
#include <math.h> // for log10f


/*
**	If this is defined, then the streaming audio buffer will be filled
**	to maximum whenever filling is to occur. If undefined, it will fill
**	the streaming buffer in smaller chunks.
*/
#define SIMPLE_FILLING

/*
**	This is the number of times per sec that the maintenance callback gets called.
**	100 Hz (10 ms) matches TIMER_TARGET_RESOLUTION for silk-smooth volume fades and buffer servicing.
*/
#define MAINTENANCE_RATE                        100	//100 times per sec (10 ms tick)

/*
**	Size of the temporary buffer in XMS/EMS that direct file
**	streaming of sounds will allocate.
*/
//#define STREAM_BUFFER_SIZE              (128L*1024L)
#define STREAM_BUFFER_SIZE              (128L*1024L)

/*
**	Define the number of "StreamBufferSize" blocks that are read in
**	at a minimum when the streaming sample load callback routine
**	is called.  We will IGNORE loads that are less that this in order
**	to avoid constant seeking on the CD.
*/
#define STREAM_CUSHION_BLOCKS   4


/*
**	This is the maximum size that a sonarc block can be.  All sonarc blocks
**	must be either a multiple of this value or a binary root of this value.
*/
#define LARGEST_SONARC_BLOCK            2048


DSAudio Audio;

#define LOCK_GLOBAL_MUTEX() \
	if (!Lock_Global_Mutex()) { \
		DebugString("Warning: Probable deadlock occurred on GlobalAudioMutex. %s, line %d\n", __FILE__, __LINE__); \
	} \

#define UNLOCK_GLOBAL_MUTEX() Unlock_Global_Mutex()


#define LOCK_SECONDARY_MUTEX(_handle) \
	if (WaitForSingleObject(SecondaryBufferMutexes[_handle], MUTEX_TIMEOUT) == WAIT_TIMEOUT) { \
		DebugString("Warning: Probable deadlock occurred on secondary buffer mutex %d. %s, line %d\n", _handle, __FILE__, __LINE__); \
	} \

#define UNLOCK_SECONDARY_MUTEX(_handle) ReleaseMutex(SecondaryBufferMutexes[_handle]);


#define LOCK_STREAMING_SECONDARY_MUTEX(_handle) \
	if (WaitForSingleObject(SecondaryBufferMutexes[_handle], MUTEX_TIMEOUT) == WAIT_TIMEOUT) { \
		DebugString("Warning: Probable deadlock occurred on streaming secondary buffer mutex %d. %s, line %d\n", _handle, __FILE__, __LINE__); \
	} \

#define UNLOCK_STREAMING_SECONDARY_MUTEX(_handle) ReleaseMutex(SecondaryBufferMutexes[_handle]);


#define _LOCK_SECONDARY_MUTEX(_handle) \
	if (WaitForSingleObject(Audio.SecondaryBufferMutexes[_handle], DSAudio::MUTEX_TIMEOUT) == WAIT_TIMEOUT) { \
		DebugString("Warning: Probable deadlock occurred on secondary buffer mutex %d. %s, line %d\n", _handle, __FILE__, __LINE__); \
	} \

#define _UNLOCK_SECONDARY_MUTEX(_handle) ReleaseMutex(Audio.SecondaryBufferMutexes[_handle]);


#define LOCK_ALL_MUTEX() \
	if (WaitForMultipleObjects(MUTEX_COUNT, AllAudioMutexes, true, DSAudio::MUTEX_TIMEOUT) == WAIT_TIMEOUT) { \
		DebugString("Warning: Probable deadlock occurred on multiple audio mutexes. %s, line %d\n", __FILE__, __LINE__); \
	} \


/***********************************************************************************************
 * Convert_HMI_To_Direct_Sound_Volume -- Converts a linear volume value into an expotential    *
 *                                        value                                                *
 *                                                                                             *
 * This function converts a linear C&C volume in the range 0-255 (255 loudest) to a direct     *
 *  sound volume in the range 0 to -10000 (with 0 being the loadest)                           *
 *                                                                                             *
 * INPUT:    volume in range 0-255                                                             *
 *                                                                                             *
 * OUTPUT:   volume in range -10000 to 0                                                       *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * Note: The 27.685 value comes from 255 divided by the log of 10001                           *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    9/18/96 11:36AM ST : Created                                                             *
 *=============================================================================================*/
int Convert_HMI_To_Direct_Sound_Volume(int volume)
{
	if (volume <= 0) return(DSBVOLUME_MIN);
	if (volume >= 255) return(DSBVOLUME_MAX);

	float vol = (float)volume;
	float retval = float(log10f(vol / 255.0f) * ((-DSBVOLUME_MIN) / 300.0f)) * 100.0f;

	if (retval < DSBVOLUME_MIN) {
		retval = DSBVOLUME_MIN;
	}
	if (retval > DSBVOLUME_MAX) {
		retval = DSBVOLUME_MAX;
	}
	return((int)retval);
}


/// <summary>
/// Converts a 15-bit internal sample volume (0..32640) and 8-bit master volume (0..255)
/// directly to DirectSound attenuation (-10000..0 hundredths of a dB) without 8-bit quantization.
/// </summary>
static int Convert_Internal_To_Direct_Sound_Volume(int internal_vol, float master_vol)
{
	if (internal_vol <= 0 || master_vol <= 0) return(DSBVOLUME_MIN);

	float norm = ((float)internal_vol / 32640.0f) * (master_vol / 255.0f);
	if (norm <= 0.00003f) return(DSBVOLUME_MIN);
	if (norm >= 1.0f) return(DSBVOLUME_MAX);

	float retval = log10f(norm) * (((float)(-DSBVOLUME_MIN)) / 3.0f);
	if (retval < (float)DSBVOLUME_MIN) {
		retval = (float)DSBVOLUME_MIN;
	}
	if (retval > (float)DSBVOLUME_MAX) {
		retval = (float)DSBVOLUME_MAX;
	}
	return((int)retval);
}


/// <summary>
/// Brings the last couple of milliseconds of a decoded sample down to silence.
/// Many of the short effects end on a non-zero value (the credit down tick ends at 7% of full
/// scale), and the step to the zeros that follow is heard as a click.
/// </summary>
/// <param name="pcm">The start of the decoded sample data.</param>
/// <param name="bytes">How many bytes of sample data were decoded.</param>
/// <param name="is_16bit">True for signed 16 bit data, false for unsigned 8 bit data.</param>
/// <param name="channels">The number of interleaved channels.</param>
/// <param name="rate">The sample rate in frames per second.</param>
static void Fade_Sample_Tail(void * pcm, int bytes, bool is_16bit, int channels, int rate)
{
	int const frame_bytes = (is_16bit ? 2 : 1) * channels;
	int const frames = bytes / frame_bytes;
	int ramp = std::min(rate * 5 / 2000, frames / 4);
	if (ramp < 2) return;

	char * tail = (char *)pcm + (frames - ramp) * frame_bytes;
	for (int i = 0; i < ramp; i++) {
		int const gain = ramp - i;
		for (int c = 0; c < channels; c++) {
			if (is_16bit) {
				short * s = (short *)tail + i * channels + c;
				*s = (short)((*s * gain) / (ramp + 1));
			} else {
				unsigned char * s = (unsigned char *)tail + i * channels + c;
				*s = (unsigned char)(128 + ((*s - 128) * gain) / (ramp + 1));
			}
		}
	}
}


// Ion storm radio interference (ionradio.h): unit voice responses, EVA and the music. Every other sound stays clean.
static IonRadioState _RadioState[MAX_SFX];
static bool _RadioVoice[MAX_SFX];
static bool _Announcement[MAX_SFX];
static thread_local bool _RadioNext = false;


static void Radio_Process_Block(int track, bool speech, bool music, void * pcm, int bytes, bool is_16bit, int channels, int rate)
{
	if (!is_16bit || pcm == NULL || bytes <= 0 || rate <= 0 || track < 0 || track >= MAX_SFX) {
		return;
	}
	IonRadioBusType bus = ION_RADIO_VOICE;
	if (music) {
		bus = ION_RADIO_MUSIC;
	} else if (speech) {
		bus = ION_RADIO_EVA;
	} else if (!_RadioVoice[track]) {
		return;
	}
	float intensity = 0.0f;
	float crackle = 0.0f;
	Ion_Radio_Game_Level(intensity, crackle);
	channels = std::clamp(channels, 1, 2);
	short * samples = static_cast<short *>(pcm);
	int const frames = bytes / (2 * channels);
	if (!(crackle > 0.0f)) {
		Ion_Radio_Process(_RadioState[track], bus, samples, frames, channels, rate, intensity, crackle);
		return;
	}
	// A block can hold a whole line, so the crackle dies away along it instead of holding its first level.
	int const slice = std::max(rate / 50, 1);
	for (int at = 0; at < frames; at += slice) {
		float const now = Ion_Radio_Crackle_After(crackle, intensity, static_cast<int>(static_cast<long long>(at) * 1000 / rate));
		Ion_Radio_Process(_RadioState[track], bus, samples + at * channels, std::min(slice, frames - at), channels, rate, intensity, now);
	}
}


/// <summary>
/// Marks the next sample this thread starts as a radio voice (a unit's spoken response), which an
/// ion storm breaks up. The mark is used or cleared by the next start.
/// </summary>
void DSAudio::Mark_Next_Radio(bool radio)
{
	_RadioNext = radio;
}


/***************************************************************************
 * ADD_LONG_TO_POINTER -- Adds an offset to a ptr casted void              *
 *                                                                         *
 * INPUT:      void * ptr - the pointer to add to                          *
 *               long size  - the size to add to it                        *
 *                                                                         *
 * OUTPUT:     void * ptr - the new location it will point to              *
 *                                                                         *
 * HISTORY:                                                                *
 *   06/23/1995 PWG : Created.                                             *
 *=========================================================================*/

static void *Audio_Add_Long_To_Pointer(void const *ptr, int size)
{
	return((void *) ( (char const *) ptr + size));
}


/// <summary>
/// Constructor for the sound driver.
/// This routine allocates the file streaming buffer and creates the mutexes that guard
/// the sample trackers. The sound hardware itself is not touched until Init is called.
/// </summary>
DSAudio::DSAudio(void)
{
	Audio_Focus_Loss_Function = NULL;

	StreamLowImpact = false;

	MagicNumber = 0xDEAF;

	StreamBufferSize = (SECONDARY_BUFFER_SIZE / 4) + 128;
	FileStreamBuffer = new char[StreamBufferSize * STREAM_BUFFER_COUNT];

	IsStreamBufferClaimed = false;

	SoundVolume = 255;

	SoundObject = NULL;
	PrimaryBufferPtr = NULL;
	SoundTimerHandle = NULL;

	TimerResolution = 0;

	PrimaryBufferDesc = new DSBUFFERDESC;
	memset(PrimaryBufferDesc, 0, sizeof(*PrimaryBufferDesc));

	PrimaryBuffFormat = new WAVEFORMATEX;
	memset(PrimaryBuffFormat, 0, sizeof(*PrimaryBuffFormat));

	TimerMutex = CreateMutex(0, 0, 0);
	GlobalAudioMutex = CreateMutex(0, 0, 0);

	memset(SampleTracker, 0, sizeof(SampleTracker));

	for (int index = 0; index < MAX_SFX; index++) {
		SecondaryBufferMutexes[index] = CreateMutex(NULL, 0, NULL);
	}

	AudioDone = false;
}


/// <summary>
/// Destructor for the sound driver.
/// This routine shuts the audio system down if it is still running, then gives back the
/// working buffers, the DirectSound objects and every mutex the driver created.
/// </summary>
DSAudio::~DSAudio(void)
{
	if (!AudioDone) {
		End();
	}

	LOCK_ALL_MUTEX();

	if (FileStreamBuffer != NULL) {
		delete [] (char *)FileStreamBuffer;
		FileStreamBuffer = NULL;
	}

	if (SoundObject != NULL) {
		delete SoundObject;
		SoundObject = NULL;
	}

	if (PrimaryBufferPtr != NULL) {
		delete PrimaryBufferPtr;
		PrimaryBufferPtr = NULL;
	}

	if (PrimaryBuffFormat != NULL) {
		delete PrimaryBuffFormat;
		PrimaryBuffFormat = NULL;
	}

	if (PrimaryBufferDesc != NULL) {
		delete PrimaryBufferDesc;
		PrimaryBufferDesc = NULL;
	}

	for (int index = 0; index < MAX_SFX; index++) {
		ReleaseMutex(SecondaryBufferMutexes[index]);
		CloseHandle(SecondaryBufferMutexes[index]);
	}

	Unlock_Global_Mutex();
	CloseHandle(GlobalAudioMutex);
	CloseHandle(TimerMutex);
}


/***********************************************************************************************
 * Audio_Init -- Initialise the sound system                                                   *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    window - window to send callback messages to                                      *
 *           maximum bits_per_sample - 8 or 16                                                 *
 *           stereo - will stereo samples be played                                            *
 *           rate - maximum sample rate required                                               *
 *           reverse_channels                                                                  *
 *                                                                                             *
 * OUTPUT:   TRUE if correctly initialised                                                     *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   Unknown....                                                                               *
 *   08-24-95 10:01am ST : Modified for Windows 95 Direct Sound                                *
 *=============================================================================================*/

bool DSAudio::Init( HWND window , int bits_per_sample, bool stereo , int rate )
{
	int	index;
	int	sample=1;
	short old_bits_per_sample;
	short old_block_align;
	int	old_bytes_per_sec;

	DWORD old_channels;
	HRESULT res;
	DSBUFFERDESC BufferDesc;
	WAVEFORMATEX DsBuffFormat;

	if ( !SoundObject ){

		LOCK_GLOBAL_MUTEX();

		/*
		**	Create the direct sound object
		*/
		res = DirectSoundCreate (NULL,&SoundObject,NULL);
		if ( res != DS_OK ) {
			DebugString("Failed to create direct sound object. Error code %d\n", res);
			Print_Sound_Error(Fetch_String(TXT_DSOUND_CANT_CREATE), window);
			UNLOCK_GLOBAL_MUTEX();
			return(FALSE);
		}

		/*
		**	Give ourselves exclusive access to it
		*/
		res = SoundObject->SetCooperativeLevel( window, DSSCL_PRIORITY );
		if ( res != DS_OK ) {
			DebugString("Failed to set cooperative level. Error code %d\n", res);
			Print_Sound_Error(Fetch_String(TXT_DSOUND_NO_COOP), window);
			SoundObject->Release();
			SoundObject = NULL;
			UNLOCK_GLOBAL_MUTEX();
			return(FALSE);
		}

		/*
		**	Set up the primary buffer structure
		*/
		memset (&BufferDesc , 0 , sizeof(DSBUFFERDESC));
		BufferDesc.dwSize=sizeof(DSBUFFERDESC);
		BufferDesc.dwFlags=DSBCAPS_PRIMARYBUFFER | DSBCAPS_CTRLVOLUME;

		/*
		**	Set up the primary buffer format.
		**	Promote the DirectSound hardware/software mixer primary buffer to at least
		**	44,100 Hz, 16-bit Stereo even if legacy startup code requested 22,050 Hz Mono,
		**	so stereo spatial panning, pitch-varied SFX, and 44.1/48 kHz WAV tracks mix at
		**	full fidelity without 22 kHz Nyquist muffling or mono downmixing.
		*/
		int primary_rate = std::max(rate, 44100);
		int primary_bits = std::max(bits_per_sample, 16);
		unsigned short primary_channels = 2;

		memset (&DsBuffFormat , 0 , sizeof(WAVEFORMATEX));
		DsBuffFormat.wFormatTag		= WAVE_FORMAT_PCM;
		DsBuffFormat.nChannels		= primary_channels;
		DsBuffFormat.nSamplesPerSec	= primary_rate;
		DsBuffFormat.wBitsPerSample	= (short) primary_bits;
		DsBuffFormat.nBlockAlign	= (unsigned short)( (DsBuffFormat.wBitsPerSample/8) * DsBuffFormat.nChannels);
		DsBuffFormat.nAvgBytesPerSec= DsBuffFormat.nSamplesPerSec * DsBuffFormat.nBlockAlign;
		DsBuffFormat.cbSize = 0;


		/*
		**	Make a copy of the primary buffer description so we can reset its format later
		*/
		memcpy (PrimaryBufferDesc , &BufferDesc , sizeof(DSBUFFERDESC));
		memcpy (PrimaryBuffFormat , &DsBuffFormat , sizeof(WAVEFORMATEX));

		/*
		**	Create the primary buffer object
		*/
		res = SoundObject->CreateSoundBuffer (PrimaryBufferDesc ,
														&PrimaryBufferPtr ,
														NULL );
		if ( res!=DS_OK ){
			DebugString("Failed to create the primary sound buffer. Error code %d\n", res);
			Print_Sound_Error(Fetch_String(TXT_DSOUND_NO_PRIMARY), window);
			SoundObject->Release();
			SoundObject = NULL;
			UNLOCK_GLOBAL_MUTEX();
			return(FALSE);
		}

		old_channels = (unsigned short)(1 + stereo);
		old_bits_per_sample = (short)bits_per_sample;
		old_block_align = (short)((old_bits_per_sample / 8) * old_channels);
		old_bytes_per_sec = rate * old_block_align;

		/*
		**	Set the format of the primary sound buffer
		**
		*/
		if (!Set_Primary_Buffer_Format()){

			DebugString("Failed to set 44.1kHz stereo primary buffer format, trying caller rate\n");

			DsBuffFormat.nSamplesPerSec = rate;
			DsBuffFormat.nBlockAlign = (unsigned short)((DsBuffFormat.wBitsPerSample / 8) * DsBuffFormat.nChannels);
			DsBuffFormat.nAvgBytesPerSec = DsBuffFormat.nSamplesPerSec * DsBuffFormat.nBlockAlign;
			memcpy(PrimaryBufferDesc, &BufferDesc, sizeof(DSBUFFERDESC));
			memcpy(PrimaryBuffFormat, &DsBuffFormat, sizeof(WAVEFORMATEX));

			if (!Set_Primary_Buffer_Format()) {

				DebugString("Failed to set primary buffer format\n");

				/*
				**	If we failed to create a 16 bit primary buffer - try for an 8bit one
				*/
				if (DsBuffFormat.wBitsPerSample == 16 || DsBuffFormat.nChannels == 2) {
					DebugString("Trying an 8 bit primary buffer format\n");

					/*
					**	Set up the 8-bit ones
					*/
					DsBuffFormat.wBitsPerSample	= 8;
					DsBuffFormat.nBlockAlign	= (unsigned short)( (DsBuffFormat.wBitsPerSample/8) * DsBuffFormat.nChannels);
					DsBuffFormat.nAvgBytesPerSec= DsBuffFormat.nSamplesPerSec * DsBuffFormat.nBlockAlign;

					/*
					**	Make a copy of the primary buffer description so we can reset its format later
					*/
					memcpy (PrimaryBufferDesc , &BufferDesc , sizeof(DSBUFFERDESC));
					memcpy (PrimaryBuffFormat , &DsBuffFormat , sizeof(WAVEFORMATEX));

					if (!Set_Primary_Buffer_Format()){

						DebugString("Failed to set primary buffer format\n");

						if (DsBuffFormat.nChannels == 2) {

							DebugString("Trying a mono primary buffer format\n");

							DsBuffFormat.nBlockAlign = (DsBuffFormat.wBitsPerSample / 8);
							DsBuffFormat.nAvgBytesPerSec = DsBuffFormat.nSamplesPerSec * DsBuffFormat.nBlockAlign;
							DsBuffFormat.nChannels = 1;

							*PrimaryBufferDesc = BufferDesc;
							*PrimaryBuffFormat = DsBuffFormat;
						}

						if (!Set_Primary_Buffer_Format()) {
							DebugString("Failed to set any primary buffer format. Disabling audio.\n");
							PrimaryBufferPtr->Release();
							PrimaryBufferPtr = NULL;
							SoundObject->Release();
							SoundObject = NULL;
							Print_Sound_Error(Fetch_String(TXT_DSOUND_INCOMPAT), window);
							UNLOCK_GLOBAL_MUTEX();
							return(false);
						}
					}
				}
			}
		}

		DsBuffFormat.nSamplesPerSec = rate;
		DsBuffFormat.nChannels = (WORD)old_channels;
		DsBuffFormat.wBitsPerSample = old_bits_per_sample;
		DsBuffFormat.nBlockAlign = old_block_align;
		DsBuffFormat.nAvgBytesPerSec = old_bytes_per_sec;

		/*
		**	Start the primary sound buffer playing
		**
		*/
		res = PrimaryBufferPtr->Play(0,0,DSBPLAY_LOOPING);
		if ( res != DS_OK ) {
			DebugString("Failed to start primary sound buffer. Error code %d\n", res);
			Print_Sound_Error(Fetch_String(TXT_DSOUND_ACCESS), window);
			PrimaryBufferPtr->Release();
			PrimaryBufferPtr = NULL;
			SoundObject->Release();
			SoundObject = NULL;
			UNLOCK_GLOBAL_MUTEX();
			return(FALSE);
		}

		/*
		**	Initialise the global critical section object for sound thread syncronisation
		*/
		//InitializeCriticalSection(&GlobalAudioCriticalSection);

		TIMECAPS tc;
		if (timeGetDevCaps(&tc, sizeof(tc)) != TIMERR_NOERROR) {
			DebugString("Error - Failed to obtain timer resolution caps\n");
			TimerResolution = TIMER_WORST_RESOLUTION;
		} else {
			TimerResolution = std::min(std::max(tc.wPeriodMin, (unsigned int)TIMER_TARGET_RESOLUTION), tc.wPeriodMax);
		}

		DebugString("Audio timer resolution is %d milliseconds\n", TimerResolution);

		timeBeginPeriod(TimerResolution);

		/*
		**	Initialise the Windows timer system to provide us with a callback
		**
		*/
		SoundTimerHandle = timeSetEvent ( 1000/MAINTENANCE_RATE , 1 , Sound_Timer_Callback , 0 , TIME_PERIODIC | TIME_KILL_SYNCHRONOUS);
		AudioDone = FALSE;
		//_beginthread(&Sound_Thread, NULL, 16*1024, NULL);

		/*
		**	Define the format for the secondary sound buffers
		*/
		BufferDesc.dwFlags = DSBCAPS_CTRLVOLUME | DSBCAPS_CTRLPAN | DSBCAPS_CTRLFREQUENCY;
		BufferDesc.dwBufferBytes=SECONDARY_BUFFER_SIZE;
		BufferDesc.lpwfxFormat = (LPWAVEFORMATEX) &DsBuffFormat;



		/*
		**	Allocate a decompression buffer equal to the size of a SONARC frame
		**	block.
		*/
		/*
		**	Allocate once secondary direct sound buffer for each simultaneous sound effect
		**
		*/
		for (index = 0; index < MAX_SFX; index++) {
			SampleTrackerType *st = &SampleTracker[index];
			if (SoundObject->CreateSoundBuffer (&BufferDesc , &st->PlayBuffer , NULL) != DS_OK) {
				BufferDesc.dwFlags = DSBCAPS_CTRLVOLUME;
				SoundObject->CreateSoundBuffer (&BufferDesc , &st->PlayBuffer , NULL);
				BufferDesc.dwFlags = DSBCAPS_CTRLVOLUME | DSBCAPS_CTRLPAN | DSBCAPS_CTRLFREQUENCY;
			}
			st->PlaybackRate	= rate;
			st->Stereo			= (stereo) ? AUD_FLAG_STEREO : 0;
			st->BitSize 		= (bits_per_sample == 16) ? AUD_FLAG_16BIT : 0;
			st->FileHandle 	= NULL;
			st->QueueBuffer 	= NULL;
			st->FileBuffer	 = NULL;
			st->WavBytesRemaining = -1;
		}

		UNLOCK_GLOBAL_MUTEX();
	}

	return(TRUE);
}


/***********************************************************************************************
 * Sound_End -- Uninitializes the sound driver.                                                *
 *                                                                                             *
 *    This routine will uninitialize the sound driver (if any was                              *
 *    installed).  This routine must be called at program termination                          *
 *    time.                                                                                    *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/23/1991 JLB : Created.                                                                 *
 *   11/02/1995 ST  : Modified for Direct Sound                                                *
 *=============================================================================================*/
void DSAudio::End(void)
{

	int	index;

	if (WaitForSingleObject(TimerMutex, MUTEX_TIMEOUT) == WAIT_TIMEOUT) {
		DebugString("Warning: Probable deadlock occurred on TimerMutex. %s, line %d\n", __FILE__, __LINE__);
	}

	/*
	**	Remove the Windows timer event we installed for the sound callback
	*/
	if (SoundTimerHandle){
		timeKillEvent(SoundTimerHandle);
		SoundTimerHandle = 0;
		timeEndPeriod(TimerResolution);
	}

	if (SoundObject && PrimaryBufferPtr){
		if (WaitForMultipleObjects(MAX_SFX, SecondaryBufferMutexes, true, MUTEX_TIMEOUT) == WAIT_TIMEOUT) {
			DebugString("Warning: Probable deadlock occurred on secondary sound buffer mutexes. %s, line %d\n", __FILE__, __LINE__);
		}

		/*
		**	Stop all sounds and release the Direct Sound secondary sound buffers
		*/
		for (index=0 ; index < MAX_SFX; index++){
			if ( SampleTracker[index].PlayBuffer ){
				Stop_Sample (index);
				SampleTracker[index].PlayBuffer->Stop();
				SampleTracker[index].PlayBuffer->Release();
				SampleTracker[index].PlayBuffer = NULL;
			}
			if (SampleTracker[index].FileBuffer != NULL && SampleTracker[index].FileBuffer != FileStreamBuffer) {
				delete [] (char *)SampleTracker[index].FileBuffer;
			}
			SampleTracker[index].FileBuffer = NULL;

			ReleaseMutex(SecondaryBufferMutexes[index]);
		}
	}

	LOCK_GLOBAL_MUTEX();

	/*if (FileStreamBuffer){
		Free (FileStreamBuffer);
		FileStreamBuffer = NULL;
	}*/

	/*
	**	Stop and release the direct sound primary buffer
	*/
	if (PrimaryBufferPtr){
		PrimaryBufferPtr->Stop();
		PrimaryBufferPtr->Release();
		PrimaryBufferPtr = NULL;
	}

	/*
	**	Release the Direct Sound Object
	*/
	if (SoundObject){
		SoundObject->Release();
		SoundObject = NULL;
	}

	if (FileStreamBuffer != NULL) {
		delete [] (char *)FileStreamBuffer;
		FileStreamBuffer = NULL;
	}

	IsStreamBufferClaimed = false;
	AudioDone = true;

	/*
	**	Since the timer has stopped, we are finished with our global critical section.
	*/
	//DeleteCriticalSection(&GlobalAudioCriticalSection);

	UNLOCK_GLOBAL_MUTEX();

	ReleaseMutex(TimerMutex);
}


/***********************************************************************************************
 * Stop_Sample -- Stops any currently playing sampled sound.                                   *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/02/1992 JLB : Created.                                                                 *
 *   11/2/95 4:09PM ST : Modified for Direct Sound                                             *
 *=============================================================================================*/
void DSAudio::Stop_Sample(int handle)
{
	if (SoundObject != NULL && !AudioDone && (unsigned)handle < MAX_SFX) {

		//EnterCriticalSection (&GlobalAudioCriticalSection);
		LOCK_SECONDARY_MUTEX(handle);

		SampleTrackerType *st = &SampleTracker[handle];

		if (st->Active || st->Loading) {

			st->Active = FALSE;


			/*
			**	Stop the sample if it is playing.
			*/
			if (!st->Loading) {
				st->PlayBuffer->Stop();
			}

			/*
			**	If this is a streaming sample, then close the source file.
			*/
			if (st->FileHandle != NULL) {
				st->FileHandle->Close();
				delete st->FileHandle;
				st->FileHandle = NULL;
			}

			if (st->FileBuffer != NULL) {
				if (st->FileBuffer != FileStreamBuffer) {
					delete [] (char *)st->FileBuffer;
				} else {
					IsStreamBufferClaimed = false;
				}
				st->FileBuffer = NULL;
			}
			st->Loading = false;
			st->SosSeeded = false;
			st->Reducer = 0;
			st->Increaser = 0;
			st->TargetVolume = 0;
			st->WavBytesRemaining = -1;
			st->Priority = 0;
			st->FilePending = 0;
			st->FilePendingSize = 0;
			st->QueueBuffer = NULL;
			st->Callback = NULL;
		}
		//LeaveCriticalSection (&GlobalAudioCriticalSection);
		UNLOCK_SECONDARY_MUTEX(handle);
	}
}


void DSAudio::Stop_Effects(void)
{
	if (SoundObject == NULL || AudioDone) return;

	for (int id = 0; id < MAX_SFX; id++) {
		SampleTrackerType * st = &SampleTracker[id];
		bool stop = false;

		LOCK_SECONDARY_MUTEX(id);
		if ((st->Active || st->Loading) && st->IsScore != TRUE) {
			stop = true;
		}
		UNLOCK_SECONDARY_MUTEX(id);

		if (stop) {
			Stop_Sample(id);
		}
	}
}


/***********************************************************************************************
 * Sample_Status -- Queries the current playing sample status (if any).                        *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/02/1992 JLB : Created.                                                                 *
 *=============================================================================================*/
bool DSAudio::Sample_Status(int handle)
{
	DWORD	status;
	HRESULT hr;

	if (SoundObject == NULL || AudioDone) return(FALSE);

	/*
	**	If its an invalid handle or we do not have a sound driver then
	**	the sample in question is not playing.
	*/
	if ((unsigned)handle >= MAX_SFX) return(FALSE);

	/*
	**	If the sample is loading, then for all intents and purposes the
	**	sample is playing.
	*/
	if (SampleTracker[handle].Loading) return(TRUE);

	/*
	**	If the sample is not active, then it is not playing
	*/
	if (!SampleTracker[handle].Active) return(FALSE);

	LOCK_SECONDARY_MUTEX(handle);

	/*
	**	If we made it this far, then the Sample is still playing if sos says
	**	that it is.
	*/
	hr = SampleTracker[handle].PlayBuffer->GetStatus( &status );
	UNLOCK_SECONDARY_MUTEX(handle);

	if (hr == DS_OK){
		return( (DSBSTATUS_PLAYING & status) || (DSBSTATUS_LOOPING & status) );
	}else{
		DebugString("Warning: GetStatus failed on secondary buffer %d. %s, line %d\n", handle, __FILE__, __LINE__);
		return(TRUE);
	}
	return(FALSE);
}


/***********************************************************************************************
 * Is_Sample_Playing -- returns the play state of a sample                                     *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    ptr to sample data                                                                *
 *                                                                                             *
 * OUTPUT:   TRUE if sample is currently playing                                               *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    11/2/95 4:11PM ST : Commented                                                            *
 *=============================================================================================*/

bool DSAudio::Is_Sample_Playing(void const * sample)
{
	int index;

//	if (AudioDone) return (FALSE);

	//EnterCriticalSection(&GlobalAudioCriticalSection);

	if (!sample) {
		//LeaveCriticalSection(&GlobalAudioCriticalSection);
		return(FALSE);
	}
	for (index = 0; index < MAX_SFX; index++) {
		if (SampleTracker[index].Original == sample && Sample_Status(index)) {
			//LeaveCriticalSection(&GlobalAudioCriticalSection);
			return(TRUE);
		}
	}
	//LeaveCriticalSection(&GlobalAudioCriticalSection);
	return(FALSE);
}


/***********************************************************************************************
 * Stop_Sample_Playing -- stops a playing sample                                               *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    ptr to sample data                                                                *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    11/2/95 4:13PM ST : Commented                                                            *
 *=============================================================================================*/

void DSAudio::Stop_Sample_Playing(void const * sample)
{
	int index;

	if (sample) {
		for (index = 0; index < MAX_SFX; index++) {
			if (SampleTracker[index].Original == sample && Sample_Status(index)) {
				Stop_Sample(index);
			}
		}
	}
}


/***********************************************************************************************
 * Get_Free_Sample_Handle -- finds a free slot in which to play a new sample                   *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    priority of sample we want to play                                                *
 *                                                                                             *
 * OUTPUT:   Handle or -1 if none free                                                         *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    11/2/95 4:14PM ST : Added function header                                                *
 *=============================================================================================*/

int DSAudio::Get_Free_Sample_Handle(int priority)
{
	int	id;

	/*
	**	Find a free SFX holding buffer slot.
	*/
	for (id = MAX_SFX - 1; id >= 0; id--) {
		SampleTrackerType *st = &SampleTracker[id];

		LOCK_SECONDARY_MUTEX(id);

		if (!st->Active && !st->Loading) {
			UNLOCK_SECONDARY_MUTEX(id);
			break;
		}
		UNLOCK_SECONDARY_MUTEX(id);
	}

	if (id < 0) {
		for (id = 0; id < MAX_SFX; id++) {
			SampleTrackerType *st = &SampleTracker[id];

			LOCK_SECONDARY_MUTEX(id);

			if (st->IsScore != TRUE && st->Priority < priority) {
				UNLOCK_SECONDARY_MUTEX(id);
				break;
			}
			UNLOCK_SECONDARY_MUTEX(id);
		}

		if (id == MAX_SFX) {
			return(-1);		// Cannot play!
		}
		Stop_Sample(id);		// This sample gets clobbered.
	}

	if (id == -1) {
		return(-1);
	}

	LOCK_SECONDARY_MUTEX(id);

	SampleTrackerType *st = &SampleTracker[id];

	if (st->FileHandle != NULL) {
		st->FileHandle->Close();
		delete st->FileHandle;
		st->FileHandle = NULL;
	}

	st->IsScore = FALSE;
	_Announcement[id] = false;

	UNLOCK_SECONDARY_MUTEX(id);

	return(id);
}


/// <summary>
/// Plays a sample at the volume specified.
/// This routine finds a free sample tracker to play the sample on and then starts it. It is
/// the ordinary way the game plays a sound effect; use Play_Sample_Handle when the tracker
/// to play on has already been chosen.
/// </summary>
/// <param name="priority">The priority of the sample. A higher priority sample may steal the
/// channel of a lower priority one that is already playing.</param>
/// <param name="volume">The volume to play at, in the range 0 to 255.</param>
/// <returns>Returns with the handle the sample is playing on, or -1 if it could not be
/// played.</returns>
int DSAudio::Play_Sample(void const *sample, int priority, int volume, int pan, int freq_scale_permille)
{
	return(Play_Sample_Handle(sample, priority, volume, Get_Free_Sample_Handle(priority), pan, freq_scale_permille));
}


/***********************************************************************************************
 * Play_Sample_Vol -- Plays a digitized sample.                                                *
 *                                                                                             *
 *    Use this routine to play a previously loaded digitized sample.                           *
 *                                                                                             *
 * INPUT:   sample   -- Sample pointer as returned from Load_Sample.                           *
 *                                                                                             *
 *          volume   -- The volume to play (0..255 with 255=loudest).                          *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   04/17/1992 JLB : Created.                                                                 *
 *   05/24/1992 JLB : Volume support -- Soundblaster Pro                                       *
 *   04/22/1994 JLB : Multiple sample playback rates.                                          *
 *   11/02/1995 ST  : Windows Direct Sound support                                             *
 *=============================================================================================*/
int DSAudio::Play_Sample_Handle(void const *sample, int priority, int volume, int id, int pan, int freq_scale_permille)
{
	AUDHeaderType                   RawHeader;
	SampleTrackerType               *st=NULL;       // Working pointer to sample tracker structure.

	LPVOID				play_buffer_ptr;		//pointer to locked direct sound buffer
	LPVOID				dummy_buffer_ptr;		//dummy pointer to second area of locked direct sound buffer
	DWORD					lock_length1;
	DWORD					lock_length2;
	DWORD					play_status;
	HRESULT				return_code;
	int					retries=0;


	DSBUFFERDESC BufferDesc;

	if (id == -1) {
		//LeaveCriticalSection (&GlobalAudioCriticalSection);
		return(-1);
	}

	if (SoundObject == NULL || AudioDone) return(-1);

	if (!sample) {
		//LeaveCriticalSection (&GlobalAudioCriticalSection);
		return(-1);
	}

	LOCK_SECONDARY_MUTEX(id);

	bool reuse_buffer = false;
	st = &SampleTracker[id];
	bool preserve_stream_fade = (st->IsScore == TRUE) && (st->Increaser > 0 || st->Reducer > 0);

	// Never replay the cached PCM: callers such as the EVA staging buffer reuse one pointer for different samples.

	/*
	**	Fetch the control bytes from the start of the sample data.
	*/
	memcpy((void *)&RawHeader, (void *)sample, sizeof(RawHeader));

	/*
	**	Fudge the sample rate to 22k
	*/
	if (RawHeader.Rate <24000 && RawHeader.Rate >20000) RawHeader.Rate = 22050;

	/*
	**	Prepare the sample tracker structure for processing of this
	**	sample.  Fill the structure with data that can be determined
	**	before the sample is started.
	*/
	st->Compression 			= (SCompressType) ((unsigned char)RawHeader.Compression);
	st->Original            = sample;
	_RadioVoice[id] = _RadioNext;
	_RadioNext = false;
	_RadioState[id].Reset(Ion_Radio_Seed(static_cast<uint32_t>(id)));
//	st->OriginalSize        = RawHeader.Size + sizeof(RawHeader);
	st->Priority            = (short)priority;
//	st->DontTouch           = TRUE;
	st->Odd						= 0;
	if (!preserve_stream_fade) {
		st->Reducer          = 0;
		st->Increaser        = 0;
		st->TargetVolume     = 0;
	}
//	st->Restart             = FALSE;
	st->QueueBuffer 			= NULL;
	st->QueueSize           = NULL;
	st->Remainder           = RawHeader.Size;
	st->Source              = Audio_Add_Long_To_Pointer((void *)sample, sizeof(RawHeader));
	st->Service             = FALSE;

	/*
	**	If the code in question using HMI based compression then we need
	**	to set up for uncompressing it.
	*/
	if (st->Compression == SCOMP_SOS) {
		st->sosinfo.ChannelCount = (RawHeader.Flags & AUD_FLAG_STEREO) ? 2  : 1;
		st->sosinfo.BitSize      = (RawHeader.Flags & AUD_FLAG_16BIT)  ? 16 : 8;
		st->sosinfo.CompSize     = RawHeader.Size;
		st->sosinfo.UnCompSize   = RawHeader.Size * ( st->sosinfo.BitSize / 4 );
		if (st->sosinfo.BitSize == 16 && st->sosinfo.ChannelCount == 1) {
			sosCODECInitStream(&st->sosinfo);
		} else {
			General_sosCODECInitStream(&st->sosinfo);
		}
		if (st->SosSeeded) {
			st->sosinfo.Channels[0] = st->SosSeed[0];
			st->sosinfo.Channels[1] = st->SosSeed[1];
		}
	}
	st->SosSeeded = false;

	/*
	**	If the sample rate , bits per sample or stereo capabilities of the buffer do not
	**	match the sample then reallocate the direct sound buffer with the required capabilities
	*/
	if (!reuse_buffer) {

	if (st->PlayBuffer == NULL || ( RawHeader.Rate != st->PlaybackRate ) ||
		((RawHeader.Flags &  AUD_FLAG_16BIT) != (st->BitSize & AUD_FLAG_16BIT)) ||
		((RawHeader.Flags & AUD_FLAG_STEREO) != (st->Stereo & AUD_FLAG_STEREO))) {
		DebugString("DSAudio [%d]: Changing sample format\n", id);

		st->Active=0;
		st->Service=0;
		st->MoreSource=0;

		/*
		**	Stop the sound buffer playing
		*/
	if (st->PlayBuffer) {
		do {
			return_code = st->PlayBuffer->GetStatus ( &play_status );
			if (return_code == DSERR_BUFFERLOST) {
				if (!Attempt_Audio_Restore(st->PlayBuffer)) {
					UNLOCK_SECONDARY_MUTEX(id);
					return(-1);
				}
			}
		} while (return_code == DSERR_BUFFERLOST);

		if (play_status & (DSBSTATUS_PLAYING | DSBSTATUS_LOOPING) ) {
			return_code = st->PlayBuffer->Stop();
			if (return_code==DSERR_BUFFERLOST){
				if (!Attempt_Audio_Restore(st->PlayBuffer)) {
					UNLOCK_SECONDARY_MUTEX(id);
					return(-1);
				}
			}
		}

		st->PlayBuffer->Release();
		st->PlayBuffer=NULL;
	}

		WAVEFORMATEX format;
		memset(&format, 0, sizeof(format));
		format.wFormatTag = WAVE_FORMAT_PCM;
		format.nSamplesPerSec = RawHeader.Rate;
		format.nChannels = (RawHeader.Flags & AUD_FLAG_STEREO) ? 2 : 1;
		format.wBitsPerSample = (RawHeader.Flags & AUD_FLAG_16BIT) ? 16 : 8;
		format.nBlockAlign = (unsigned short)((format.wBitsPerSample / 8) * format.nChannels);
		format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;

		memset(&BufferDesc, 0, sizeof(BufferDesc));
		BufferDesc.dwSize = sizeof(BufferDesc);
		BufferDesc.dwFlags = DSBCAPS_CTRLVOLUME | DSBCAPS_CTRLPAN | DSBCAPS_CTRLFREQUENCY;
		BufferDesc.dwBufferBytes = SECONDARY_BUFFER_SIZE;
		BufferDesc.lpwfxFormat = &format;

		/*
		**	Create the new sound buffer
		*/
		do {
			return_code= SoundObject->CreateSoundBuffer (&BufferDesc , &st->PlayBuffer , NULL);
			if (return_code != DS_OK && return_code != DSERR_BUFFERLOST && BufferDesc.dwFlags != DSBCAPS_CTRLVOLUME) {
				BufferDesc.dwFlags = DSBCAPS_CTRLVOLUME;
				return_code = SoundObject->CreateSoundBuffer(&BufferDesc, &st->PlayBuffer, NULL);
			}
			if (return_code==DSERR_BUFFERLOST){
				if (!Attempt_Audio_Restore(st->PlayBuffer)) {
					UNLOCK_SECONDARY_MUTEX(id);
					return(-1);
				}
			}
		} while (return_code == DSERR_BUFFERLOST);

		/*
		**	Just return if the create failed unexpectedly
		**
		**	If we failed then flag the buffer as having an impossible format so it wont match
		**	any sample. This will ensure that we try and create the buffer again next time its used.
		*/
		if (return_code!=DS_OK && return_code!=DSERR_BUFFERLOST){
			DebugString("DSAudio: Bad sample format!\n");
			st->PlaybackRate = 0;
			st->Stereo = 0;
			st->BitSize = 0;
			if (st->FileHandle != NULL) {
				st->FileHandle->Close();
				delete st->FileHandle;
				st->FileHandle = NULL;
			}
			if (st->FileBuffer != NULL) {
				if (st->FileBuffer != FileStreamBuffer) {
					delete [] (char *)st->FileBuffer;
				} else {
					IsStreamBufferClaimed = false;
				}
				st->FileBuffer = NULL;
			}

			st->Loading = false;
			st->Reducer = 0;
			st->Increaser = 0;
			st->TargetVolume = 0;
			st->WavBytesRemaining = -1;
			st->Priority = 0;
			st->FilePending = 0;
			st->FilePendingSize = 0;
			st->QueueBuffer = NULL;
			st->Callback = NULL;
			UNLOCK_SECONDARY_MUTEX(id);
			return(-1);
		}

		/*
		**	Remember the format of the new buffer
		*/
		st->PlaybackRate 	= RawHeader.Rate;
		st->Stereo			= RawHeader.Flags & AUD_FLAG_STEREO;
		st->BitSize 		= RawHeader.Flags & AUD_FLAG_16BIT;
	}

	/*
	**	Fill in 3/4 of the play buffer.
	*/

	}

	//
	// Stop the sound buffer playing before we lock it
	//
	do {
		return_code = st->PlayBuffer->GetStatus ( &play_status );
		if (return_code==DSERR_BUFFERLOST){
			if (!Attempt_Audio_Restore(st->PlayBuffer)){
				UNLOCK_SECONDARY_MUTEX(id);
				return(-1);
			}
		}
	} while (return_code==DSERR_BUFFERLOST);

	if (play_status & (DSBSTATUS_PLAYING | DSBSTATUS_LOOPING) ){
		st->Active=0;
		st->Service=0;
		st->MoreSource=0;
		st->PlayBuffer->Stop();
	}

	Prefetch_Audio_Buffer((char *)st->Source, st->Remainder);

	if (reuse_buffer) {
		st->Remainder = false;
		st->MoreSource = false;
		st->OneShot = true;
		st->Service = true;
	} else {
	//
	// Lock the direct sound buffer so we can write to it
	//
	do {
		return_code = st->PlayBuffer->Lock (	0 ,
										SECONDARY_BUFFER_SIZE,
										&play_buffer_ptr,
										&lock_length1,
										&dummy_buffer_ptr,
										&lock_length2,
										0 );
		if (return_code==DSERR_BUFFERLOST){
			if (!Attempt_Audio_Restore(st->PlayBuffer)){
				UNLOCK_SECONDARY_MUTEX(id);
				return(-1);
			}
		}
	} while (return_code==DSERR_BUFFERLOST);

	if (return_code != DS_OK) {
		//LeaveCriticalSection (&GlobalAudioCriticalSection);
		UNLOCK_SECONDARY_MUTEX(id);
		return(-1);
	}

	bool const is_16bit = (RawHeader.Flags & AUD_FLAG_16BIT) != 0;
	int const channels = (RawHeader.Flags & AUD_FLAG_STEREO) ? 2 : 1;
	bool const whole_sample = RawHeader.UncompSize < SECONDARY_BUFFER_SIZE * 3 / 4;
	int size = SECONDARY_BUFFER_SIZE * 1 / 4;
	if (whole_sample) {
		size = RawHeader.UncompSize;
	}

	// Streams keep their quarter-buffer write positions, so only a sample held whole in memory gets the lead-in.
	int lead = 0;
	if (whole_sample && st->FileHandle == NULL && st->Callback == NULL && !preserve_stream_fade) {
		lead = AudioTick::Lead_In_Bytes(RawHeader.Rate, (is_16bit ? 2 : 1) * channels);
		memset(play_buffer_ptr, AudioTick::Silence_Byte(is_16bit), lead);
	}
	char * const sample_start = (char *)play_buffer_ptr + lead;

	//
	// Decompress the sample into the direct sound buffer
	//
	int const decoded = Sample_Copy ( 	st,
								&st->Source,
								&st->Remainder,
								&st->QueueBuffer,
								&st->QueueSize,
								sample_start,
								size,
								st->Compression);
	st->DestPtr = (void *)(intptr_t)(lead + decoded);
	Radio_Process_Block(int(st - SampleTracker), st->Original != NULL && st->Original == SpeechBuffer[0], st->IsScore != 0, sample_start,
		decoded, is_16bit, channels, RawHeader.Rate);

	bool is_streaming = (st->FileHandle != NULL || st->Callback != NULL);
	bool file_eof = false;
	if (st->FileHandle != NULL) {
		if (st->WavBytesRemaining >= 0) {
			file_eof = (st->WavBytesRemaining == 0 && st->FilePending == 0);
		} else {
			file_eof = (!st->FileHandle->Is_Open() || (st->FileHandle->Seek(0, SEEK_CUR) >= st->FileHandle->Size() && st->FilePending == 0));
		}
	}

	if ( (int)st->Remainder > 0 || (is_streaming && !file_eof) ){

		// Must be more data to copy so we dont need to zero the buffer
		st->MoreSource=TRUE;
		st->Service=TRUE;
		st->OneShot=FALSE;
	} else {

		// Whole sample is in the buffer so flag that we dont need to
		// copy more. Clear out the end of the buffer so that it
		// goes quiet if we play past the end
		st->MoreSource=FALSE;
		st->OneShot=TRUE;
		st->Service=TRUE;				//We still need to service it so that we can stop it when
											// it plays past the end of the sample data
		Fade_Sample_Tail(sample_start, decoded, is_16bit, channels, RawHeader.Rate);
		memset(sample_start + decoded, AudioTick::Silence_Byte(is_16bit), AudioTick::Tail_Fill_Bytes(SECONDARY_BUFFER_SIZE, lead, decoded));
	}

	st->PlayBuffer->Unlock(	play_buffer_ptr,
							lock_length1,
							dummy_buffer_ptr,
							lock_length2);
	}

	/*
	**
	**	Set the volume, stereo pan, and playback pitch of the sample.
	**
	*/
	volume = std::clamp(volume, 0, 255);
	if (!preserve_stream_fade) {
		st->StartVolume = volume;
		st->Volume = volume << 7;
	}
	st->PlayBuffer->SetVolume(Convert_Internal_To_Direct_Sound_Volume(st->Volume, Master_Of(*st)));

	int ds_pan = std::clamp(pan, (int)DSBPAN_LEFT, (int)DSBPAN_RIGHT);
	st->PlayBuffer->SetPan(ds_pan);

	if (st->PlaybackRate > 0) {
		DWORD target_freq = (DWORD)st->PlaybackRate;
		if (!st->IsScore && freq_scale_permille != 1000 && freq_scale_permille > 0) {
			__int64 scaled = ((__int64)st->PlaybackRate * freq_scale_permille) / 1000;
			target_freq = (DWORD)std::clamp((int)scaled, (int)DSBFREQUENCY_MIN, (int)DSBFREQUENCY_MAX);
		}
		st->PlayBuffer->SetFrequency(target_freq);
	}

	/*
	**	Make sure the primary sound buffer is playing
	*/
	if (!Start_Primary_Sound_Buffer(FALSE)){
		//LeaveCriticalSection (&GlobalAudioCriticalSection);
		UNLOCK_SECONDARY_MUTEX(id);
		return(-1);
	}


	/*
	**	Set the buffers play pointer to the beginning of the buffer
	*/
	do {
		return_code = st->PlayBuffer->SetCurrentPosition (0);
		if (return_code==DSERR_BUFFERLOST){
			if (!Attempt_Audio_Restore(st->PlayBuffer)){
				UNLOCK_SECONDARY_MUTEX(id);
				return(-1);
			}
		}
	} while (return_code==DSERR_BUFFERLOST);


	/*
	**	Start the sample playing now.
	*/
	do
	{
		return_code = st->PlayBuffer->Play (0,0,DSBPLAY_LOOPING);

		switch (return_code){

			case DS_OK :
				st->Active=TRUE;
				st->Handle=(int)id;
				UNLOCK_SECONDARY_MUTEX(id);
				return(st->Handle);

			case DSERR_BUFFERLOST :
				if (!Attempt_Audio_Restore(st->PlayBuffer)){
					UNLOCK_SECONDARY_MUTEX(id);
					return(-1);
				}
				break;

			default:
				st->Active=false;
				//LeaveCriticalSection (&GlobalAudioCriticalSection);
				UNLOCK_SECONDARY_MUTEX(id);
				return(-1);
		}

	} while (return_code==DSERR_BUFFERLOST);

	//LeaveCriticalSection (&GlobalAudioCriticalSection);
	UNLOCK_SECONDARY_MUTEX(id);
	return(st->Handle);
}


/***********************************************************************************************
 * Attempt_Audio_Restore -- tries to restore the direct sound buffers                          *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    ptr to direct sound buffer                                                        *
 *                                                                                             *
 * OUTPUT:   TRUE if buffer was successfully restored                                          *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    3/20/96 9:47AM ST : Created                                                              *
 *=============================================================================================*/

bool DSAudio::Attempt_Audio_Restore (LPDIRECTSOUNDBUFFER sound_buffer)
{

	int 	return_code;
	DWORD	play_status;
	int	restore_attempts=0;

	//if (AudioDone){
	//	return (FALSE);
	//}

	if (sound_buffer == NULL) {
		return(false);
	}

	/*
	**	Call the audio focus loss function if it has been set up
	*/
	if (Audio_Focus_Loss_Function){
		Audio_Focus_Loss_Function();
	}

	/*
	**	Try to restore the sound buffer
	*/
	do{
		Restore_Sound_Buffers();
		return_code = sound_buffer->GetStatus ( &play_status );

	} while (restore_attempts++<2 && return_code == DSERR_BUFFERLOST);

	return(return_code != DSERR_BUFFERLOST);
}


/// <summary>
/// Takes ownership of the global audio mutex.
/// This is the mutex that guards the driver's shared state against the sound threads. The
/// wait gives up after a while rather than blocking the game forever.
/// </summary>
/// <returns>bool; Was the global audio mutex acquired?</returns>
/// <remarks>Every successful call must be paired with a call to Unlock_Global_Mutex.</remarks>
bool DSAudio::Lock_Global_Mutex(void)
{
	return(WaitForSingleObject(GlobalAudioMutex, MUTEX_TIMEOUT) != WAIT_TIMEOUT ? true : false);
}


/// <summary>
/// Releases the global audio mutex.
/// </summary>
void DSAudio::Unlock_Global_Mutex(void)
{
	ReleaseMutex(GlobalAudioMutex);
}


/// <summary>
/// Takes ownership of every audio mutex.
/// Use this routine to shut the sound timer and the maintenance callback out while the audio
/// system is being reconfigured or torn down. If any one of the mutexes cannot be had, the
/// ones already taken are given back, so the caller never ends up holding a partial set.
/// </summary>
/// <returns>bool; Were all of the audio mutexes acquired?</returns>
/// <remarks>Every successful call must be paired with a call to Unlock_Mutex.</remarks>
bool DSAudio::Lock_Mutex(void)
{
	DebugString("Taking ownership of all audio mutexes\n");

	if (WaitForSingleObject(TimerMutex, MUTEX_TIMEOUT) == WAIT_TIMEOUT) {
		return(false);
	}

	int index = 0;
	while (true) {
		if (WaitForSingleObject(SecondaryBufferMutexes[index], MUTEX_TIMEOUT) == WAIT_TIMEOUT) {
			while (index >= 0) {
				UNLOCK_SECONDARY_MUTEX(index);
				index--;
			}

			ReleaseMutex(TimerMutex);

			return(false);
		}
		index++;

		if (index >= MAX_SFX) {
			break;
		}
	}

	if (!Lock_Global_Mutex()) {
		for (index = 0; index < MAX_SFX; index++) {
			UNLOCK_SECONDARY_MUTEX(index);
		}

		ReleaseMutex(TimerMutex);
		return(false);
	}

	return(true);
}


/// <summary>
/// Releases ownership of every audio mutex.
/// Use this routine to let the sound timer and the maintenance callback run again after a
/// region of code protected by Lock_Mutex.
/// </summary>
void DSAudio::Unlock_Mutex(void)
{
	Unlock_Global_Mutex();

	for (int index = 0; index < MAX_SFX; index++) {
		UNLOCK_SECONDARY_MUTEX(index);
	}

	ReleaseMutex(TimerMutex);

	DebugString("Released ownership of all audio mutexes\n");
}


/***********************************************************************************************
 * Sound_Timer_Callback -- windows timer callback for sound maintenance                        *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    11/2/95 4:01PM ST : Created                                                              *
 *=============================================================================================*/

void CALLBACK DSAudio::Sound_Timer_Callback ( UINT, UINT, DWORD_PTR, DWORD_PTR, DWORD_PTR )
{
	HANDLE mutex = Audio.TimerMutex;
	if (WaitForSingleObject(mutex, 0) == 0) {
		Audio.maintenance_callback();
		mutex = Audio.TimerMutex;
		ReleaseMutex(mutex);
	}
}


/// <summary>
/// Writes into a locked direct sound area, which comes in two pieces when it wraps past the
/// end of the buffer. Nothing is written beyond either piece.
/// </summary>
/// <param name="data">The bytes to write, or NULL to write silence.</param>
static void Locked_Write(void * first, DWORD firstlength, void * second, DWORD secondlength, DWORD offset, void const * data, DWORD length)
{
	char const * from = (char const *)data;
	if (offset < firstlength && length > 0) {
		DWORD count = (std::min)(length, firstlength - offset);
		if (from != NULL) {
			memcpy((char *)first + offset, from, count);
			from += count;
		} else {
			memset((char *)first + offset, 0, count);
		}
		length -= count;
		offset += count;
	}
	if (length > 0 && second != NULL && offset >= firstlength) {
		DWORD start = offset - firstlength;
		if (start < secondlength) {
			DWORD count = (std::min)(length, secondlength - start);
			if (from != NULL) {
				memcpy((char *)second + start, from, count);
			} else {
				memset((char *)second + start, 0, count);
			}
		}
	}
}


/***********************************************************************************************
 * maintenance_callback -- routine to service the direct play secondary buffers                *
 *                         and other stuff..?                                                  *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *     ....Unknown                                                                             *
 *    10/17/95 10:15PM ST : tidied up a tad for direct sound                                   *
 *=============================================================================================*/
void DSAudio::maintenance_callback(void)
{

	int					index;              //index used in for loop
	SampleTrackerType	*st;                //ptr to SampleTracker structure
	DWORD					play_cursor;    //Position that direct sound is reading from
	DWORD					write_cursor;   //Position in buffer that we can write to
	int			 		bytes_copied;       //Number of bytes copied into the buffer
	BOOL					write_more;     //Flag to set if we need to write more into the buffer
	LPVOID				play_buffer_ptr;    //Beginning of locked area of buffer
	LPVOID				dummy_buffer_ptr;   //Length of locked area in buffer
	DWORD					lock_length1;   //Beginning of second locked area in buffer
	DWORD					lock_length2;   //Length of second locked area in buffer
	HRESULT				return_code;

	//EnterCriticalSection(&GlobalAudioCriticalSection);

	for (index = 0; index < MAX_SFX; index++) {

		if (WaitForSingleObject(SecondaryBufferMutexes[index], 0)) continue;

		st = &SampleTracker[index];

		if (st->Active) {

			/*
			**	General service routine to handle moving small blocks from the
			**	source into the direct sound buffers.  If the source is
			**	compressed, then this will also uncompress it as the copy
			**	is performed.
			*/
			if (st->Service /* && !st->DontTouch*/ ) {

				//EnterCriticalSection (&st->AudioCriticalSection);

				//st->DontTouch = TRUE;

				/*
				**	Get the current position of the direct sound play cursor within the buffer
				*/
				return_code = st->PlayBuffer->GetCurrentPosition ( &play_cursor , &write_cursor );

				/*
				**	Check for unusual situations like a focus loss
				*/
				if (return_code != DS_OK){
					//LeaveCriticalSection(&GlobalAudioCriticalSection);
					//LeaveCriticalSection (&st->AudioCriticalSection);
					UNLOCK_SECONDARY_MUTEX(index);
					return; //Our app has lost focus or something else nasty has happened
				}           //so dont update the sound buffers


				if (st->MoreSource){

					/*
					**	If the direct sound read pointer is less than a quarter
					**	of a buffer away from the end of the data then copy some
					**	more.
				 	*/
					write_more = FALSE;

					if ( play_cursor < (unsigned)(uintptr_t)st->DestPtr ){
						if ( (unsigned)(uintptr_t)st->DestPtr - (unsigned)play_cursor <= SECONDARY_BUFFER_SIZE/4 ){
							write_more=TRUE;
						}
					} else {
						/* The only time that play_cursor can be greater than DestPtr is
						**	if we wrote right to the end of the buffer last time and DestPtr
						**	looped back to the beginning of the buffer.
						**	That being the case, all we have to do is see if play_cursor is
						**	within the last 25% of the buffer
						*/
						if ( ( (unsigned)play_cursor > SECONDARY_BUFFER_SIZE*3/4) &&st->DestPtr==0 ){
							write_more=TRUE;
						}
					}

					if (write_more){

						/*
						**	Lock a 1/2 of the direct sound buffer so we can write to it
						*/
						if ( DS_OK== st->PlayBuffer->Lock (	(DWORD)(uintptr_t)st->DestPtr ,
															(DWORD)SECONDARY_BUFFER_SIZE/2,
															&play_buffer_ptr,
															&lock_length1,
															&dummy_buffer_ptr,
															&lock_length2,
															0 )){

							/*
							**	The quarter is built in a staging block and then copied into the locked area,
							**	which wraps into a second piece at the end of the buffer. Writing the quarter
							**	straight into the first piece ran off the end of the buffer whenever the write
							**	position was not on a quarter, corrupting the heap behind it.
							*/
							static char _stage[SECONDARY_BUFFER_SIZE / 4];
							int const quarter = SECONDARY_BUFFER_SIZE / 4;

							bytes_copied = Sample_Copy(	st,
														&st->Source,
														&st->Remainder,
														&st->QueueBuffer,
														&st->QueueSize,
														_stage,
														quarter,
														st->Compression);

							bool ended = false;
							if ( bytes_copied != quarter ){
								/*
								**	We must have reached the end of the sample (unless file stream is still open)
								*/
								if (st->FileHandle == NULL) {
									st->MoreSource=FALSE;
									ended = true;
									Fade_Sample_Tail(_stage, bytes_copied, (st->BitSize & AUD_FLAG_16BIT) != 0, (st->Stereo & AUD_FLAG_STEREO) ? 2 : 1, st->PlaybackRate);
								}
								memset (_stage + bytes_copied, 0, quarter - bytes_copied);
							}
							Radio_Process_Block(int(st - SampleTracker), st->Original != NULL && st->Original == SpeechBuffer[0], st->IsScore != 0, _stage,
								bytes_copied, (st->BitSize & AUD_FLAG_16BIT) != 0, (st->Stereo & AUD_FLAG_STEREO) ? 2 : 1, st->PlaybackRate);

							Locked_Write(play_buffer_ptr, lock_length1, dummy_buffer_ptr, lock_length2, 0, _stage, quarter);

							/*
							**	Clear out an extra area in the buffer ahead of the play cursor
							**	to give us a quiet period of grace in which to stop the buffer playing
							*/
							if (ended) {
								Locked_Write(play_buffer_ptr, lock_length1, dummy_buffer_ptr, lock_length2, quarter, NULL, quarter);
							}

							/*
							**	Update our pointer into the direct sound buffer. A stream that is still being
							**	read but fell behind plays the gap as silence, so the write position stays on
							**	a quarter; only a sample that has truly ended stops at its last byte.
							*/
							st->DestPtr = Audio_Add_Long_To_Pointer (st->DestPtr, ended ? bytes_copied : quarter);

							if ( (unsigned)(uintptr_t)st->DestPtr >= (unsigned)SECONDARY_BUFFER_SIZE ){
								st->DestPtr = Audio_Add_Long_To_Pointer (st->DestPtr,(int)-SECONDARY_BUFFER_SIZE);
							}


							/*
							**	Unlock the direct sound buffer
							*/
							st->PlayBuffer->Unlock(	play_buffer_ptr,
													lock_length1,
													dummy_buffer_ptr,
													lock_length2);
						}

					}				//write_more

				} else {			//!more_source

					/*
					**	no more source to write - check if the buffer play
					**	has overrun the end of the sample and stop it if it has
					*/
					if ( ( (play_cursor >= (unsigned)(uintptr_t)st->DestPtr) && ( ((unsigned)play_cursor - (unsigned)(uintptr_t)st->DestPtr) <SECONDARY_BUFFER_SIZE/4) ) ||
						(!st->OneShot &&( (play_cursor < (unsigned)(uintptr_t)st->DestPtr) && ( ((unsigned)(uintptr_t)st->DestPtr - (unsigned)play_cursor) >(SECONDARY_BUFFER_SIZE*3/4) ) ))	 ){
							// In maintenance_callback, do not stop or destroy active streaming channels whose file is still open and playing
							if (st->FileHandle != NULL) {
								st->MoreSource = TRUE;
								st->OneShot = FALSE;
								st->Service = TRUE;
							} else {
								st->Service = FALSE;
								Stop_Sample( index );
							}
					}
				}					//more_source

				//LeaveCriticalSection (&st->AudioCriticalSection);
			}
			/*
			**	For file streamed samples, fill the queue pointer if needed.
			**	This allows for delays in calling the Sound_Callback function.
			*/
			if (st->Active && !st->QueueBuffer && st->FilePending > 0) {
				st->QueueBuffer = Audio_Add_Long_To_Pointer(st->FileBuffer, (int)(st->Odd%STREAM_BUFFER_COUNT)*(int)StreamBufferSize);
				st->FilePending--;
				st->Odd++;
				if (!st->FilePending) {
					st->QueueSize = st->FilePendingSize;
				} else {
					st->QueueSize = StreamBufferSize;
				}
			}


			/*
			**	If there are any samples that require fading out or fading in,
			**	update their volume smoothly at full 15-bit precision on the 10ms timer.
			*/
			if (st->Active && st->Reducer > 0 && st->Volume > 0) {
				if (st->Reducer >= st->Volume) {
					st->Volume = 0;
				} else {
					st->Volume -= st->Reducer;
				}
				st->PlayBuffer->SetVolume(Convert_Internal_To_Direct_Sound_Volume(st->Volume, Master_Of(*st)));
			} else if (st->Active && st->Increaser > 0) {
				if (st->Volume + st->Increaser >= st->TargetVolume) {
					st->Volume = st->TargetVolume;
					st->Increaser = 0;
				} else {
					st->Volume += st->Increaser;
				}
				st->PlayBuffer->SetVolume(Convert_Internal_To_Direct_Sound_Volume(st->Volume, Master_Of(*st)));
			}
		}
		UNLOCK_SECONDARY_MUTEX(index);
	}

	//LeaveCriticalSection(&GlobalAudioCriticalSection);
}


/***************************************************************************
 * STREAM_SAMPLE_VOLUME -- generic streaming sample playback init          *
 *                                                                         *
 * INPUT:                                                                  *
 *                                                                         *
 * OUTPUT:                                                                 *
 *                                                                         *
 * WARNINGS:                                                               *
 *                                                                         *
 * HISTORY:                                                                *
 *   07/17/1995 PWG : Created.                                             *
 *=========================================================================*/
int DSAudio::Stream_Sample_Vol(void *buffer, int size, bool (*callback)(short id, short int *odd, void **buffer, int *size), int volume, int handle)
{
	int								playid=-1;      // Sample play ID.
/*
 * SampleTrackerType               *st;                    // Working pointer to sample control structure.
 */
	int							oldsize;                // Copy of original sound size.
	AUDHeaderType                   *header;

	if (buffer && size > 0 && SoundObject != NULL && !AudioDone) {

		/*
	 	**	Start the first section of the sound playing.
	 	*/
	 	header = (AUDHeaderType *)buffer;
	 	oldsize = header->Size;
		int olduncomp = header->UncompSize;
	 	header->Size = size-sizeof(*header);
		if (oldsize > header->Size && header->UncompSize < SECONDARY_BUFFER_SIZE) {
			header->UncompSize = SECONDARY_BUFFER_SIZE;
		}
	 	playid = Play_Sample_Handle(buffer, 0xFF, volume, handle);
	 	header->Size = oldsize;
		header->UncompSize = olduncomp;

	 	/*
	 	**	If the sample actually started playing, then flag this
	 	**	sample as a streaming type and signal for a callback
	 	**	to occur.
	 	*/
	 	if (playid != -1) {
			LOCK_STREAMING_SECONDARY_MUTEX(playid);

	 		SampleTracker[playid].Callback = callback;
	 		SampleTracker[playid].Odd = 0;
			if (SampleTracker[playid].FileHandle != NULL || SampleTracker[playid].Callback != NULL) {
				SampleTracker[playid].MoreSource = TRUE;
				SampleTracker[playid].OneShot = FALSE;
				SampleTracker[playid].Service = TRUE;
			}

			UNLOCK_STREAMING_SECONDARY_MUTEX(playid);
		}
		return(playid);
	}
	return(playid);
}


/***************************************************************************
 * FILE_STREAM_PRELOAD -- Handles initial proload of streaming samples     *
 *                                                                         *
 * This function is called before a sample which streams from disk is      *
 * started.  It can be called to either fill the buffer in small chunks    *
 * from the call back routine or to fill the entire buffer at once.  This  *
 * is wholely dependant on whether the Loading bit is set within the       *
 * sample tracker.                                                         *
 *                                                                         *
 * INPUT:LockedData.SampleTracker * to the header which tracks this samples*
 *                                                              processing.*
 *                                                                         *
 * OUTPUT:                                                                 *
 *                                                                         *
 * WARNINGS:                                                               *
 *                                                                         *
 * HISTORY:                                                                *
 *   06/05/1995 PWG : Created.                                             *
 *=========================================================================*/

void DSAudio::File_Stream_Preload(int handle)
{
	LOCK_STREAMING_SECONDARY_MUTEX(handle);

	SampleTrackerType	*st		= &SampleTracker[handle];
//	int					fh			= st->FileHandle;
	int					maxnum	= (STREAM_BUFFER_COUNT >> 1) + STREAM_CUSHION_BLOCKS;
	void					*buffer	= st->FileBuffer;
	int					num;

	/*
	**	Figure just how much we need to load.  If we are doing the load in progress
	**	then we will only load two blocks.
	*/
	if (st->Loading) {
		num = st->FilePending + 2;
	   num = std::min(num, maxnum);
	} else {
		num = maxnum;
	}

	//EnterCriticalSection(&GlobalAudioCriticalSection);

	/*
	**	Loop through the blocks and load up the number we need.
	*/
	int index = st->FilePending;
	if (st->FileHandle != NULL) {
		for (index = st->FilePending; index < num; index++) {
			if (st->WavBytesRemaining == 0) {
				break;
			}
			int req = (st->WavBytesRemaining > 0) ? std::min<int>(StreamBufferSize, st->WavBytesRemaining) : StreamBufferSize;
			int s = st->FileHandle->Read(Audio_Add_Long_To_Pointer(buffer, (int)index * (int)StreamBufferSize), req);
			if (s > 0) {
				if (st->WavBytesRemaining > 0) {
					st->WavBytesRemaining -= s;
				}
		 		st->FilePendingSize = s;
	  			st->FilePending++;
			}
			if (s < StreamBufferSize || st->WavBytesRemaining == 0) break;
		}
	}

//	Sound_Timer_Callback(0,0,0,0,0);	//Shouldnt block as we are calling it from the same thread



	/*
	**	If the last block was incomplete (ie. it didn't completely fill the buffer) or
	**	we have now filled up as much of the Streaming Buffer as we need to, then now is
	**	the time to kick off the sample.
	*/
	if (st->FilePendingSize < StreamBufferSize || st->WavBytesRemaining == 0 || index == maxnum) {

		/*
		**	Actually start the sample playing, and don't worry about the file callback
		**	it won't be called for a while.
		*/
		int size						= (st->FilePending == 1) ? st->FilePendingSize : StreamBufferSize;
		Stream_Sample_Vol(buffer, size, File_Callback, (int)st->Volume >> 7, handle);

		/*
		**	The Sample is finished loading (if it was loading in small pieces) so record that
		**	so that it will now use the active logic in the file call back.
		*/
		st->Loading					= FALSE;

		/*
		**	Decrement the file pending because the first block is already playing thanks
		**	to the play sample call above.
		*/
		st->FilePending--;

		/*
		**	If File pending is now a zero, then we only preloaded one block and there
		**	is nothing more to play.  So clear the sample tracing structure of the
		**	information it no longer needs, provided EOF has actually been reached.
		*/
		bool reached_eof = false;
		if (st->FileHandle != NULL) {
			if (st->WavBytesRemaining >= 0) {
				reached_eof = (st->WavBytesRemaining == 0);
			} else {
				reached_eof = (!st->FileHandle->Is_Open() || st->FileHandle->Seek(0, SEEK_CUR) >= st->FileHandle->Size());
			}
		}

		if (!st->FilePending && reached_eof) {
			st->Odd					= 0;
			st->QueueBuffer		= 0;
			st->QueueSize			= 0;
			st->FilePendingSize	= 0;
			st->Callback			= NULL;
			if (st->FileHandle != NULL) {
				st->FileHandle->Close();
				delete st->FileHandle;
				st->FileHandle = NULL;
			}
		} else {
			/*
			**	The QueueBuffer counts as an already played block so remove it from the total.
			**	Note: We didn't remove it before because there might not have been one.
			*/
			if (st->FilePending > 0) {
				st->FilePending--;
			}

			/*
			**	When we start loading we need to start past the first two blocks.  Why this
			**	is called Odd, I haven't got the slightest.
			*/
			st->Odd = 2;

			/*
			**	If the file pending size is less than the stream buffer, then the last block
			**	we loaded was the last block period.  So close the file and reset the handle.
			*/
			if (((st->FilePendingSize != StreamBufferSize && st->WavBytesRemaining < 0) || st->WavBytesRemaining == 0) && st->FileHandle) {
				st->FileHandle->Close();
				delete st->FileHandle;
				st->FileHandle = NULL;
			}

			/*
			**	The Queue buffer needs to point at the next block to be processed.  The size
			**	of the queue is dependant on how many more blocks there are.
			*/
			st->QueueBuffer = Audio_Add_Long_To_Pointer(buffer, StreamBufferSize);
			if (!st->FilePending) {
				st->QueueSize = st->FilePendingSize;
			} else {
				st->QueueSize = StreamBufferSize;
			}
		}

		if (st->FileHandle != NULL || st->Callback != NULL) {
			st->MoreSource = TRUE;
			st->OneShot = FALSE;
			st->Service = TRUE;
		}
	}
	//LeaveCriticalSection(&GlobalAudioCriticalSection);
	UNLOCK_STREAMING_SECONDARY_MUTEX(handle);

}


/***********************************************************************************************
 * File_Stream_Sample_Vol -- Streams a sample directly from a file.                            *
 *                                                                                             *
 *    This will take the file specified and play it directly from disk.                        *
 *    It performs this by allocating a temporary buffer in XMS/EMS and                         *
 *    then keeping this buffer filled by the Sound_Callback() routine.                         *
 *                                                                                             *
 * INPUT:   filename -- The name of the file to play.                                          *
 *                                                                                             *
 * OUTPUT:  Returns the handle to the sound -- just like Play_Sample().                        *
 *                                                                                             *
 * WARNINGS:   The temporary buffer is allocated when this routine is                          *
 *             called and then freed when the sound is finished.  Keep                         *
 *             this in mind.                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *=============================================================================================*/

/// <summary>
/// Parses a standard RIFF WAVE PCM file header if present, positioning the file stream
/// at the beginning of the raw PCM payload and populating an equivalent AUDHeaderType.
/// If the file is not a RIFF WAVE stream, rewinds to offset 0 and returns false.
/// </summary>
static bool Parse_WAV_Stream_Header(CCFileClass *fh, AUDHeaderType &out_header, int &out_data_bytes)
{
	unsigned char riff_hdr[12];
	if (fh->Read(riff_hdr, 12) != 12) {
		fh->Seek(0, SEEK_SET);
		return(false);
	}
	if (memcmp(riff_hdr, "RIFF", 4) != 0 || memcmp(riff_hdr + 8, "WAVE", 4) != 0) {
		fh->Seek(0, SEEK_SET);
		return(false);
	}

	bool got_fmt = false;
	unsigned short fmt_tag = 0;
	unsigned short fmt_channels = 1;
	unsigned int fmt_rate = 22050;
	unsigned short fmt_bits = 16;

	unsigned char chunk_hdr[8];
	while (fh->Read(chunk_hdr, 8) == 8) {
		unsigned int chunk_size = *(unsigned int *)(chunk_hdr + 4);
		if (memcmp(chunk_hdr, "fmt ", 4) == 0) {
			if (chunk_size < 16) {
				fh->Seek(0, SEEK_SET);
				return(false);
			}
			unsigned char fmt_buf[16];
			if (fh->Read(fmt_buf, 16) != 16) {
				fh->Seek(0, SEEK_SET);
				return(false);
			}
			fmt_tag = *(unsigned short *)(fmt_buf + 0);
			fmt_channels = *(unsigned short *)(fmt_buf + 2);
			fmt_rate = *(unsigned int *)(fmt_buf + 4);
			fmt_bits = *(unsigned short *)(fmt_buf + 14);
			unsigned int extra = chunk_size - 16;
			// WAVE_FORMAT_EXTENSIBLE: the real format tag is the first word of the sub-format GUID
			// (cbSize 2, valid bits 2, channel mask 4, then the GUID).
			if (fmt_tag == 0xFFFE && chunk_size >= 40) {
				unsigned char ext_buf[24];
				if (fh->Read(ext_buf, 24) == 24) {
					fmt_tag = *(unsigned short *)(ext_buf + 8);
					extra -= 24;
				}
			}
			if (chunk_size & 1u) extra++;
			if (extra > 0) {
				fh->Seek((int)extra, SEEK_CUR);
			}
			got_fmt = true;
		} else if (memcmp(chunk_hdr, "data", 4) == 0) {
			if (!got_fmt || fmt_tag != WAVE_FORMAT_PCM || (fmt_channels != 1 && fmt_channels != 2) || (fmt_bits != 8 && fmt_bits != 16)) {
				DebugString("DSAudio: unsupported WAV (tag %u, %u ch, %u bit, %u Hz)\n", (unsigned)fmt_tag, (unsigned)fmt_channels, (unsigned)fmt_bits, fmt_rate);
				fh->Seek(0, SEEK_SET);
				return(false);
			}
			// A streamed or truncated file may declare a bogus data size; never trust it past EOF.
			int pos = fh->Seek(0, SEEK_CUR);
			int remaining = fh->Size() - pos;
			if (remaining < 0) remaining = 0;
			if (chunk_size == 0 || chunk_size > (unsigned int)remaining) {
				chunk_size = (unsigned int)remaining;
			}
			unsigned int block_align = (unsigned int)fmt_channels * (fmt_bits / 8u);
			chunk_size -= chunk_size % block_align;
			if (chunk_size == 0) {
				fh->Seek(0, SEEK_SET);
				return(false);
			}
			memset(&out_header, 0, sizeof(out_header));
			out_header.Rate = (unsigned short)std::clamp((int)fmt_rate, 8000, 65535);
			out_header.Size = (int)chunk_size;
			out_header.UncompSize = (int)chunk_size;
			out_header.Flags = ((fmt_channels == 2) ? AUD_FLAG_STEREO : 0) | ((fmt_bits == 16) ? AUD_FLAG_16BIT : 0);
			out_header.Compression = SCOMP_NONE;
			out_data_bytes = (int)chunk_size;
			return(true);
		} else {
			unsigned int skip = (chunk_size + 1u) & ~1u;
			fh->Seek((int)skip, SEEK_CUR);
		}
	}

	fh->Seek(0, SEEK_SET);
	return(false);
}


int DSAudio::File_Stream_Sample_Vol(char const *filename, int volume, bool real_time_start, float seek_fraction)
{
	SampleTrackerType       *st;
	CCFileClass *fh;
	int     handle = -1;

	if (SoundObject != NULL && !AudioDone && filename && CCFileClass(filename).Is_Available()) {


		/*
		**	Reserve a handle so that we can fill in the sample tracker
		**	with the needed information.  If we dont get valid handle then
		**	we might as well give up.
		*/
		handle = Get_Free_Sample_Handle(0xFF);
		if (handle == -1) {
			return(-1);
		}

		/*
		**	Lets see if we can sucessfully open up the file.  If we can't,
		**	then there is no point in going any farther.
		*/
		fh = new CCFileClass(filename);
		if (!fh->Is_Available() || !fh->Open()) {
			DebugString("DSAudio[%d]: ***ERROR*** Unable to open file %s\n", handle, filename);
			delete fh;
			return(-1);
		}

		void *buffer;

		/*
		**	Check the header first: a .WAV that we cannot play must be rejected here, never
		**	streamed as if it were a raw AUD file (that would play noise).
		*/
		AUDHeaderType wav_header;
		int wav_data_bytes = -1;
		bool is_wav = Parse_WAV_Stream_Header(fh, wav_header, wav_data_bytes);
		{
			char const * ext = strrchr(filename, '.');
			if (!is_wav && ext != NULL && stricmp(ext, ".WAV") == 0) {
				DebugString("DSAudio[%d]: ***ERROR*** %s is not a playable PCM WAV\n", handle, filename);
				fh->Close();
				delete fh;
				return(-1);
			}
		}

		if (IsStreamBufferClaimed) {
			buffer = new (std::nothrow) char[StreamBufferSize * STREAM_BUFFER_COUNT];
		} else {
			buffer = FileStreamBuffer;
			IsStreamBufferClaimed = 1;
		}

		if (buffer == NULL) {
			fh->Close();
			delete fh;
			DebugString("DSAudio[%d]: ***ERROR*** Unable to obtain streaming buffer\n", handle);
			return(-1);
		}

		LOCK_STREAMING_SECONDARY_MUTEX(handle);

		/*
		**	Now lets get a pointer to the proper sample handler and start
		**	our manipulations.
		*/
		volume = std::clamp(volume, 0, 255);
		st							= &SampleTracker[handle];
		st->IsScore				= TRUE;
		st->FilePending		= 0;
		st->FilePendingSize	= 0;
		st->Loading				= real_time_start;
		st->StartVolume			= volume;
		st->Volume				= volume << 7;
		st->Reducer				= 0;
		st->Increaser			= 0;
		st->TargetVolume		= 0;
		st->WavBytesRemaining	= -1;
		st->SosSeeded			= false;
		st->FileHandle			= fh;
		st->FileBuffer			= buffer;

		if (is_wav) {
			if (seek_fraction > 0.0f && wav_data_bytes > 0) {
				float clamped = std::clamp(seek_fraction, 0.0f, 0.995f);
				int block_align = ((wav_header.Flags & AUD_FLAG_STEREO) ? 2 : 1) * ((wav_header.Flags & AUD_FLAG_16BIT) ? 2 : 1);
				int skip = (int)(((double)wav_data_bytes * (double)clamped) / block_align) * block_align;
				if (skip > 0 && skip < wav_data_bytes) {
					fh->Seek(skip, SEEK_CUR);
					wav_data_bytes -= skip;
					wav_header.Size = wav_data_bytes;
					wav_header.UncompSize = wav_data_bytes;
				}
			}
			memcpy(buffer, &wav_header, sizeof(AUDHeaderType));
			int first_payload_max = StreamBufferSize - (int)sizeof(AUDHeaderType);
			int to_read = std::min(first_payload_max, wav_data_bytes);
			int got = (to_read > 0) ? fh->Read((char *)buffer + sizeof(AUDHeaderType), to_read) : 0;
			if (got < 0) got = 0;
			st->FilePending = 1;
			st->FilePendingSize = (int)sizeof(AUDHeaderType) + got;
			st->WavBytesRemaining = wav_data_bytes - got;
		} else if (seek_fraction > 0.0f) {
			AUDHeaderType aud_header;
			if (fh->Read(&aud_header, sizeof(AUDHeaderType)) == sizeof(AUDHeaderType)) {
				float clamped = std::clamp(seek_fraction, 0.0f, 0.995f);
				if (aud_header.Compression == SCOMP_NONE && aud_header.Size > 0) {
					int block_align = ((aud_header.Flags & AUD_FLAG_STEREO) ? 2 : 1) * ((aud_header.Flags & AUD_FLAG_16BIT) ? 2 : 1);
					int skip = (int)(((double)aud_header.Size * (double)clamped) / block_align) * block_align;
					if (skip > 0 && skip < aud_header.Size) {
						fh->Seek(skip, SEEK_CUR);
						aud_header.Size -= skip;
						aud_header.UncompSize -= skip;
					}
				} else if (aud_header.Compression == SCOMP_SOS && aud_header.UncompSize > 0) {
					struct FileReader {
						FileClass * File;
						int Read(void * buffer, int bytes) { return(File->Read(buffer, bytes)); }
						void Skip(int bytes) { File->Seek(bytes, SEEK_CUR); }
					} reader{fh};

					/*
					**	The score was packed as one continuous ADPCM stream, so the frames skipped here are
					**	decoded to reach the state the first played frame needs.
					*/
					SosCompressInfo walk{};
					SosSeek::Start(walk, (aud_header.Flags & AUD_FLAG_STEREO) != 0, (aud_header.Flags & AUD_FLAG_16BIT) != 0);
					int target_uncomp = (int)((double)aud_header.UncompSize * (double)clamped);
					SosSeek::Result skipped = SosSeek::Walk(reader, walk, target_uncomp, MagicNumber);
					if (skipped.SkippedPacked > 0 && skipped.SkippedPacked < aud_header.Size) {
						aud_header.Size -= skipped.SkippedPacked;
						aud_header.UncompSize -= skipped.SkippedUnpacked;
						st->SosSeed[0] = walk.Channels[0];
						st->SosSeed[1] = walk.Channels[1];
						st->SosSeeded = true;
					}
				}
				memcpy(buffer, &aud_header, sizeof(AUDHeaderType));
				int first_payload_max = StreamBufferSize - (int)sizeof(AUDHeaderType);
				int got = (first_payload_max > 0) ? fh->Read((char *)buffer + sizeof(AUDHeaderType), first_payload_max) : 0;
				if (got < 0) got = 0;
				st->FilePending = 1;
				st->FilePendingSize = (int)sizeof(AUDHeaderType) + got;
			} else {
				fh->Seek(0, SEEK_SET);
			}
		}

		UNLOCK_STREAMING_SECONDARY_MUTEX(handle);

		/*
		**	Now that we have setup our initial data properly, let load up
		**	the beginning of the sample we intend to stream.
		*/
		File_Stream_Preload(handle);

		LOCK_STREAMING_SECONDARY_MUTEX(handle);
		if (st->FileHandle != NULL || st->Callback != NULL) {
			st->MoreSource = TRUE;
			st->OneShot = FALSE;
			st->Service = TRUE;
		}
		UNLOCK_STREAMING_SECONDARY_MUTEX(handle);
	}

	return(handle);
}


/// <summary>
/// Starts streaming an audio file (.WAV or .AUD) from silence and smoothly fades its
/// volume up to target_volume over fade_ticks (measured in 60 Hz TIMER_SECOND ticks).
/// </summary>
int DSAudio::File_Stream_Sample_Fade_In(char const *filename, int target_volume, int fade_ticks, bool real_time_start, float seek_fraction)
{
	target_volume = std::clamp(target_volume, 0, 255);
	if (fade_ticks <= 0 || target_volume == 0) {
		return(File_Stream_Sample_Vol(filename, target_volume, real_time_start, seek_fraction));
	}

	int handle = File_Stream_Sample_Vol(filename, 0, real_time_start, seek_fraction);
	if (handle != -1) {
		Fade_In_Sample(handle, target_volume, fade_ticks);
	}
	return(handle);
}


/***********************************************************************************************
 * Sound_Callback -- Audio driver callback function.                                           *
 *                                                                                             *
 *    Maintains the audio buffers.  This routine must be called at least                       *
 *    11 times per second or else audio glitches will occur.                                   *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   If this routine is not called often enough then audio                           *
 *             glitches will occur.                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/06/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void DSAudio::Sound_Callback(void)
{
	int					index;
	SampleTrackerType	*st;

	if (SoundObject != NULL && !AudioDone) {

		/*
		**	Call the timer callback now as we may block it in this function
		*/
		//Sound_Timer_Callback(0,0,0,0,0);

		for (index = 0; index < MAX_SFX; index++) {
			st = &SampleTracker[index];

			LOCK_SECONDARY_MUTEX(index);

			if (st->Loading) {
				File_Stream_Preload(index);
			} else {
				/*
				**	General service routine to handle moving small blocks from the
				**	source into the low RAM staging buffers.
				*/

				if (st->Active) {

					/*
					**	Special check to see if the sample is a fading one AND
					**	it has faded to silence, then stop it here.
					*/
					if (st->Reducer > 0 && !st->Volume) {
						//EnterCriticalSection(&GlobalAudioCriticalSection);
						Stop_Sample(index);
						//LeaveCriticalSection(&GlobalAudioCriticalSection);
					} else {

						/*
						**	Fill the queuebuffer if it is currently empty
						**	and there is a callback function defined to fill it.
						**
						**	PWG/CDY & CO: We should be down by at least two blocks
						**	before we bother with this
						*/

						if ((st->Callback && !st->QueueBuffer) ||
							(st->FileHandle && st->FilePending < STREAM_BUFFER_COUNT-3)
							) {

							if (!st->Callback((short)index, (short int *)&st->Odd, &st->QueueBuffer, &st->QueueSize)) {
									st->Callback = NULL;
							}
			 			}
		  			}
				}
			}

			UNLOCK_SECONDARY_MUTEX(index);
			/*
			**	Advance to the next sample control structure.
			*/
			st++;
		}

	}
}


/***************************************************************************
 * FILE_CALLBACK -- called to fill queue buffer for streaming sample       *
 *                                                                         *
 * This callback is called whenever the queue buffer playback has begun    *
 * and another buffer is needed for queuing up.  Returns TRUE if there     *
 * is more data to read from the file.                                     *
 *                                                                         *
 * INPUT:   WORD id         - the sample id number                         *
 *            WORD *odd      - which sample buffer to put info in          *
 *            VOID **buffer   - the buffer pointer to load data into       *
 *            LONG *size      - the amount to load                         *
 *                                                                         *
 * OUTPUT:  BOOL true if more data to load, FALSE if done loading          *
 *                                                                         *
 * HISTORY:                                                                *
 *   07/17/1995 PWG : Created.                                             *
 *=========================================================================*/
bool DSAudio::File_Callback(short id, short *odd, void **buffer, int *size)
{
	SampleTrackerType       *st;            // Pointer to sample playback control struct.
	void                    *ptr;           // Pointer to working portion of file buffer.

	if (id != -1) {

		_LOCK_SECONDARY_MUTEX(id);

		st = &Audio.SampleTracker[id];
	 	ptr = st->FileBuffer;
	 	if (st->Active == true && ptr) {

	 	  	/*
	 	  	**	Move the next pending block into the primary
	 	  	**	position.  Do this only if the queue pointer is
	 	  	**	null.
	 	  	*/

			if (!*buffer && st->FilePending > 0) {
	 	  		*buffer = Audio_Add_Long_To_Pointer(ptr, (int)(*odd % STREAM_BUFFER_COUNT)*(int)Audio.StreamBufferSize);
	 	  		st->FilePending--;
	 	  		*odd = (int)(*odd + 1);
	 	  		if (!st->FilePending) {
	 	  			*size = st->FilePendingSize;
	 	  		} else {
	 	  			*size = Audio.StreamBufferSize;
	 	  		}
	 	  	}

	 	  	/*
	 	  	**	If the file handle is still valid, then read in the next
	 	  	**	block and add it to the next pending slot available.
	 	  	*/
	 	  	if (st->FilePending <
	 	  		(true/*Audio.StreamLowImpact*/ ? (STREAM_BUFFER_COUNT>>1) : ((STREAM_BUFFER_COUNT-3))) && st->FileHandle != NULL) {


	 	  		int num_empty_buffers;

#ifdef SIMPLE_FILLING
				num_empty_buffers = (STREAM_BUFFER_COUNT-2) - st->FilePending;
#else

				//
				// num_empty_buffers will be from 1 to STREAM_BUFFER_COUNT
				//
				if (StreamLowImpact) {
					num_empty_buffers = std::min((STREAM_BUFFER_COUNT >> 1)+STREAM_CUSHION_BLOCKS, (STREAM_BUFFER_COUNT - 2) - st->FilePending);
				}
				else {
					num_empty_buffers = (STREAM_BUFFER_COUNT - 2) - st->FilePending;
				}
#endif

				while (num_empty_buffers && (st->FileHandle != NULL)) {
					int     tofill;
					int    psize;

					tofill = (*odd + st->FilePending) % STREAM_BUFFER_COUNT;

					ptr = Audio_Add_Long_To_Pointer(st->FileBuffer, (int)tofill * (int)Audio.StreamBufferSize);
					int req = (st->WavBytesRemaining >= 0) ? std::min<int>(Audio.StreamBufferSize, st->WavBytesRemaining) : Audio.StreamBufferSize;
					psize = (req > 0) ? st->FileHandle->Read(ptr, req) : 0;
					if (psize < 0) psize = 0;
					if (st->WavBytesRemaining >= 0 && psize > 0) {
						st->WavBytesRemaining -= psize;
					}

				 	/*
				 	**	If less than the requested amount of data was read, this
				 	**	indicates that the source file is exhausted.  Flag the source
				 	**	file as closed so that no further reading is attempted.
				 	*/
				 	if (psize != Audio.StreamBufferSize || st->WavBytesRemaining == 0) {
				 		st->FileHandle->Close();
				 		delete st->FileHandle;
						st->FileHandle = NULL;
				 	}

					/*
				 	**	If any real data went into the pending buffer, then flag
				 	**	that this buffer is valid.
					*/
				 	if (psize) {
				 	  	st->FilePendingSize = psize;
				 	  	st->FilePending++;
				 	}
				 	num_empty_buffers--;
				}

				/*
				**	After filling all pending buffers, check to see if the queue buffer
				**	is empty.  If so, then assign the first available pending buffer to the
				**	queue.
				*/
				if (!st->QueueBuffer && st->FilePending > 0) {
					st->QueueBuffer = Audio_Add_Long_To_Pointer(st->FileBuffer, (int)(st->Odd%STREAM_BUFFER_COUNT)*(int)Audio.StreamBufferSize);
					st->FilePending--;
					st->Odd++;
					if (!st->FilePending) {
						st->QueueSize = st->FilePendingSize;
					} else {
						st->QueueSize = Audio.StreamBufferSize;
					}
				}
			}

			/*
			**	If there are no more buffers that the callback routine
			**	can slot into the primary position, then signal that
			**	no furthur callbacks are needed.
			*/
			if (st->FilePending > 0) {
				//LeaveCriticalSection(&GlobalAudioCriticalSection);
				_UNLOCK_SECONDARY_MUTEX(id);
				return(TRUE);
			}
		}
		//LeaveCriticalSection(&GlobalAudioCriticalSection);
		_UNLOCK_SECONDARY_MUTEX(id);

	}
  return(FALSE);
}


/***********************************************************************************************
 * Print_Sound_Error -- show error messages from failed sound initialisation                   *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    error text                                                                        *
 *           handle to window                                                                  *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    2/7/96 10:17AM ST : Created                                                              *
 *=============================================================================================*/

void DSAudio::Print_Sound_Error(char const *sound_error, HWND window)
{
	char buf[512];
	sprintf(buf, "%s\n\n%s", sound_error, Fetch_String(TXT_DSOUND_PROCEED));
	MessageBox(window, buf, Fetch_String(TXT_SHORT_TITLE), MB_ICONEXCLAMATION|MB_OK);
}


/***********************************************************************************************
 * Set_Primary_Buffer_Format -- set the format of the primary sound buffer                     *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   TRUE if successfully set                                                          *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    12/22/95 4:06PM ST : Created                                                             *
 *=============================================================================================*/

bool DSAudio::Set_Primary_Buffer_Format(void)
{
	if (SoundObject && PrimaryBufferPtr){
		return(PrimaryBufferPtr->SetFormat ( PrimaryBuffFormat ) == DS_OK);
	}
	return(FALSE);
}


/***********************************************************************************************
 * Restore_Sound_Buffers -- restore the sound buffers                                          *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    11/3/95 3:53PM ST : Created                                                              *
 *=============================================================================================*/

void DSAudio::Restore_Sound_Buffers ( void )
{
	DWORD const result = WaitForMultipleObjects(MUTEX_COUNT, AllAudioMutexes, true, MUTEX_TIMEOUT);
	bool const owned = result != WAIT_TIMEOUT && result != WAIT_FAILED;
	if (!owned) {
		DebugString("Warning: Probable deadlock occurred on multiple audio mutexes. %s, line %d\n", __FILE__, __LINE__);
	}

	if (PrimaryBufferPtr != NULL){
		PrimaryBufferPtr->Restore();
	}

	for ( int index = 0; index < MAX_SFX; index++) {
		if (SampleTracker[index].PlayBuffer != NULL){
			SampleTracker[index].PlayBuffer->Restore();
		}
	}

	// The caller already holds its own slot, so releasing after a failed wait would hand
	// that slot to the timer thread mid-update.
	if (owned) {
		for (int index = 0; index < MUTEX_COUNT; index++) {
			ReleaseMutex(AllAudioMutexes[index]);
		}
	}
}


/// <summary>
/// Sets the master sound volume.
/// This routine sets the volume that every sample is mixed against and brings the samples
/// already playing into line with it. The options screen calls this routine when the player
/// drags the sound volume slider.
/// </summary>
/// <param name="volume">The master volume to use, in the range 0 to 255.</param>
void DSAudio::Set_Volume_All(int volume)
{
	SoundVolume = std::clamp(volume, 0, 255);
	Duck.Set(static_cast<int>(SoundVolume));

	for (int index = 0; index < MAX_SFX; index++) {
		if (Sample_Status(index)) {
			LOCK_SECONDARY_MUTEX(index);
			SampleTrackerType &st = SampleTracker[index];
			if (!st.Loading && st.PlayBuffer != NULL) {
				st.PlayBuffer->SetVolume(Convert_Internal_To_Direct_Sound_Volume(st.Volume, Master_Of(st)));
			}
			UNLOCK_SECONDARY_MUTEX(index);
		}
	}
}


/// <summary>
/// Adjusts the master sound volume by a percentage.
/// This routine scales the master volume and brings every sample currently playing into line
/// with the new setting. It is used to duck the sound effects while a movie or a briefing is
/// speaking.
/// </summary>
/// <param name="percent">The percentage of the current master volume to scale to.</param>
/// <returns>Returns with the master volume that was in effect before the adjustment.</returns>
int DSAudio::Adjust_Volume_All(int percent)
{
	int volume = SoundVolume;
	SoundVolume = Duck.Duck(volume, percent);

	for (int index = 0; index < MAX_SFX; index++) {
		if (Sample_Status(index)) {
			LOCK_SECONDARY_MUTEX(index);
			SampleTrackerType &st = SampleTracker[index];
			if (!st.Loading && st.PlayBuffer != NULL) {
				st.PlayBuffer->SetVolume(Convert_Internal_To_Direct_Sound_Volume(st.Volume, Master_Of(st)));
			}
			UNLOCK_SECONDARY_MUTEX(index);
		}
	}
	return(volume);
}


/// <summary>
/// Sets the volume of the sample playing on the handle specified.
/// The volume given is remembered as the sample's own volume, so it survives any later
/// change to the master sound volume.
/// </summary>
/// <param name="volume">The volume to play at, in the range 0 to 255.</param>
void DSAudio::Set_Handle_Volume(int handle, int volume)
{
	if (Sample_Status(handle)) {

		LOCK_SECONDARY_MUTEX(handle);

		volume = std::clamp(volume, 0, 255);
		SampleTrackerType &st = SampleTracker[handle];
		st.StartVolume = volume;

		if (st.Increaser > 0) {
			st.TargetVolume = volume << 7;
			if (st.Volume > st.TargetVolume) {
				st.Volume = st.TargetVolume;
				st.Increaser = 0;
			}
		} else {
			st.Volume = volume << 7;
		}

		if (!st.Loading && st.PlayBuffer != NULL) {
			st.PlayBuffer->SetVolume(Convert_Internal_To_Direct_Sound_Volume(st.Volume, Master_Of(st)));
		}

		UNLOCK_SECONDARY_MUTEX(handle);
	}
}


/// <summary>
/// Sets the volume of a sample that is playing.
/// This routine is a convenience for callers that hold the sample data rather than the
/// handle it was started on. A sample that is not playing is quietly ignored.
/// </summary>
/// <param name="volume">The volume to play at, in the range 0 to 255.</param>
void DSAudio::Set_Sample_Volume(void const *sample, int volume)
{
	int handle = Get_Playing_Sample_Handle(sample);
	if (handle != -1) {
		Set_Handle_Volume(handle, volume);
	}
}


/// <summary>
/// Adjusts the volume of a playing sample.
/// This routine scales the volume the sample is currently playing at rather than setting it
/// outright, so successive adjustments compound. Restore_Sample_Handle_Volume undoes them.
/// </summary>
/// <param name="percent">The percentage of the current volume to scale to.</param>
void DSAudio::Adjust_Sample_Handle_Volume(int handle, int percent)
{
	if (Sample_Status(handle)) {
		LOCK_SECONDARY_MUTEX(handle);
		SampleTrackerType &st = SampleTracker[handle];
		st.Volume = std::clamp((percent * st.Volume) / 100, 0, 255 << 7);
		if (!st.Loading && st.PlayBuffer != NULL) {
			st.PlayBuffer->SetVolume(Convert_Internal_To_Direct_Sound_Volume(st.Volume, Master_Of(st)));
		}
		UNLOCK_SECONDARY_MUTEX(handle);
	}
}


/// <summary>
/// Restores a playing sample to its original volume.
/// Use this routine to undo the effect of an earlier volume adjustment. The volume the
/// sample was started with is put back into effect.
/// </summary>
void DSAudio::Restore_Sample_Handle_Volume(int handle)
{
	if (Sample_Status(handle)) {
		LOCK_SECONDARY_MUTEX(handle);
		SampleTrackerType &st = SampleTracker[handle];
		int vol = std::clamp(st.StartVolume, 0, 255);
		st.Volume = vol << 7;
		if (!st.Loading && st.PlayBuffer != NULL) {
			st.PlayBuffer->SetVolume(Convert_Internal_To_Direct_Sound_Volume(st.Volume, Master_Of(st)));
		}
		UNLOCK_SECONDARY_MUTEX(handle);
	}
}


/***********************************************************************************************
 * Fade_Sample -- Start a sample fading                                                        *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Sample handle                                                                     *
 *           fade rate                                                                         *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    11/2/95 4:21PM ST : Added function header                                                *
 *=============================================================================================*/

void DSAudio::Fade_Sample(int handle, int ticks)
{
	if ((unsigned)handle >= MAX_SFX) return;

	_LOCK_SECONDARY_MUTEX(handle);

	if (Sample_Status(handle) == true || SampleTracker[handle].IsScore || SampleTracker[handle].FileHandle != NULL) {
		SampleTrackerType *st = &SampleTracker[handle];
		st->Increaser = 0;
		st->TargetVolume = 0;
		if (ticks <= 0 || (st->Loading && st->Volume <= 0)) {
			Stop_Sample(handle);
		} else {
			int maint_ticks = std::max(1, (ticks * MAINTENANCE_RATE) / 60);
			st->Reducer = (int)((st->Volume / maint_ticks) + 1);
		}
	}
	UNLOCK_SECONDARY_MUTEX(handle);
}


/// <summary>
/// Smoothly ramps a playing or loading sample up to target_volume over ticks (60 Hz units).
/// </summary>
void DSAudio::Fade_In_Sample(int handle, int target_volume, int ticks)
{
	if ((unsigned)handle >= MAX_SFX) return;

	_LOCK_SECONDARY_MUTEX(handle);

	if (Sample_Status(handle) == true || SampleTracker[handle].IsScore || SampleTracker[handle].FileHandle != NULL) {
		SampleTrackerType *st = &SampleTracker[handle];
		target_volume = std::clamp(target_volume, 0, 255);
		st->StartVolume = target_volume;
		st->Reducer = 0;
		int target_internal = target_volume << 7;

		if (ticks <= 0 || st->Volume >= target_internal) {
			st->Volume = target_internal;
			st->TargetVolume = target_internal;
			st->Increaser = 0;
			if (!st->Loading && st->PlayBuffer != NULL) {
				st->PlayBuffer->SetVolume(Convert_Internal_To_Direct_Sound_Volume(st->Volume, Master_Of(*st)));
			}
		} else {
			int maint_ticks = std::max(1, (ticks * MAINTENANCE_RATE) / 60);
			st->TargetVolume = target_internal;
			st->Increaser = std::max(1, (target_internal - st->Volume) / maint_ticks);
		}
	}

	UNLOCK_SECONDARY_MUTEX(handle);
}


/// <summary>
/// Queries whether a sample handle is currently executing a fade-out ramp.
/// </summary>
bool DSAudio::Is_Handle_Fading_Out(int handle)
{
	if ((unsigned)handle >= MAX_SFX) return(false);
	return(Sample_Status(handle) && SampleTracker[handle].Reducer > 0);
}


/// <summary>
/// Reports a sample that is fading in: the volume (0-255) it has reached and the ticks (1/60 s)
/// of the fade still to run. False when it is not fading in.
/// </summary>
bool DSAudio::Fade_In_Remaining(int handle, int & level, int & ticks)
{
	if ((unsigned)handle >= MAX_SFX || !Sample_Status(handle)) return(false);
	LOCK_SECONDARY_MUTEX(handle);
	SampleTrackerType const & st = SampleTracker[handle];
	bool const fading = st.Increaser > 0 && st.TargetVolume > st.Volume;
	if (fading) {
		int const steps = (st.TargetVolume - st.Volume + st.Increaser - 1) / st.Increaser;
		level = st.Volume >> 7;
		ticks = std::max(1, (steps * 60) / MAINTENANCE_RATE);
	}
	UNLOCK_SECONDARY_MUTEX(handle);
	return(fading);
}


/// <summary>
/// Fetches the handle that a sample is playing on.
/// This routine is used by the volume routines to find the sample tracker that a piece of
/// raw sample data is being played through.
/// </summary>
/// <param name="sample">Pointer to the sample data to search for.</param>
/// <returns>Returns with the handle the sample is playing on, or -1 if it is not playing.</returns>
int DSAudio::Get_Playing_Sample_Handle(void const *sample)
{
	if (sample == NULL) {
		return(-1);
	}

	for (int index = 0; index < MAX_SFX; index++) {
		if (SampleTracker[index].Original == sample && Sample_Status(index) ) {
			return(index);
		}
	}

	return(-1);
}


/***********************************************************************************************
 * Start_Primary_Sound_Buffer -- start the primary sound buffer playing                        *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    2/1/96 12:28PM ST : Created                                                              *
 *=============================================================================================*/
bool DSAudio::Start_Primary_Sound_Buffer (bool forced)
{
	DWORD status;

	/*
	**	While Discord's overlay holds the focus the sound is kept on (Audio_Kept_Unfocused) and Call_Back
	**	still runs the music and speech; their new samples must be able to start the buffer as well.
	*/
	if (SoundObject != NULL && !AudioDone && PrimaryBufferPtr && (GameInFocus || Audio_Kept_Unfocused())){

		LOCK_GLOBAL_MUTEX();

		if (forced){
			PrimaryBufferPtr->Play(0,0,DSBPLAY_LOOPING);
			UNLOCK_GLOBAL_MUTEX();
			return(TRUE);
		} else {

			if (PrimaryBufferPtr->GetStatus (&status) == DS_OK){
				if (! ((status & DSBSTATUS_PLAYING) || (status & DSBSTATUS_LOOPING))){
					PrimaryBufferPtr->Play(0,0,DSBPLAY_LOOPING);
					UNLOCK_GLOBAL_MUTEX();
					return(TRUE);
				}else{
					UNLOCK_GLOBAL_MUTEX();
					return(TRUE);
				}
			}
			UNLOCK_GLOBAL_MUTEX();
		}
	}
	return(FALSE);
}


/***********************************************************************************************
 * Stop_Primary_Sound_Buffer -- stops the primary sound buffer from playing.                   *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: This stops all sound playback                                                     *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    2/1/96 12:28PM ST : Created                                                              *
 *=============================================================================================*/

void DSAudio::Stop_Primary_Sound_Buffer (void)
{
	LOCK_GLOBAL_MUTEX();

	if (PrimaryBufferPtr){
		PrimaryBufferPtr->Stop();
		PrimaryBufferPtr->Stop();			// Oh I
		PrimaryBufferPtr->Stop();			// Hate Direct Sound
		PrimaryBufferPtr->Stop();			// So much.....
	}

	for ( int index = 0; index < MAX_SFX; index++) {
		Stop_Sample(index);
	}

	UNLOCK_GLOBAL_MUTEX();
}


/***************************************************************************
 * SIMPLE_COPY -- Copyies 1 or 2 source chuncks to a dest                  *
 *                                                                         *
 * INPUT:                                                                  *
 *                                                                         *
 * OUTPUT:                                                                 *
 *                                                                         *
 * WARNINGS:                                                               *
 *                                                                         *
 * HISTORY:                                                                *
 *   06/23/1995 PWG : Created.                                             *
 *=========================================================================*/
int DSAudio::Simple_Copy(void ** source, int * ssize, void ** alternate, int * altsize, void **dest, int size)
{


	int	out = 0;		// Number of bytes copied to the destination.

	/*
	**	It could happen that entering this routine, the source buffer
	**	has been exhausted, but the alternate buffer is still valid.
	**	Move the alternate into the primary position before proceeding.
	*/
	if (!(*ssize)) {
		*source = *alternate;
		*ssize = *altsize;
		*alternate = NULL;
		*altsize = 0;
	}

	if (*source && *ssize > 0) {
		int	s;				// Scratch length var.

		/*
		**	Copy as much as possible from the primary source, but no
		**	more than the primary source has to offer.
		*/
		s = size;
		if (*ssize < s) s = *ssize;
		memmove(*dest, *source, s);//Mem_Copy(*source, *dest, s);
		*source = Audio_Add_Long_To_Pointer(*source, s);
		*ssize -= s;
		*dest = Audio_Add_Long_To_Pointer(*dest, s);
		size -= s;
		out += s;

		/*
		**	If the primary source was insufficient to fill the request, then
		**	move the alternate into the primary position and try again.
		*/
		if (size > 0) {
			*source = *alternate;
			*ssize = *altsize;
			*alternate = 0;
			*altsize = 0;
			out += Simple_Copy(source, ssize, alternate, altsize, dest, size);
		}
	}

	return(out);
}


/***********************************************************************************************
 * Sample_Copy -- Copies sound data from source format to raw format.                          *
 *                                                                                             *
 *    This routine is used to copy the sound data (possibly compressed) to the destination     *
 *    buffer in raw format.                                                                    *
 *                                                                                             *
 * INPUT:   source   -- Pointer to the source data (possibly compressed).                      *
 *                                                                                             *
 *          dest     -- Pointer to the destination buffer.                                     *
 *                                                                                             *
 *          size     -- The size of the destination buffer.                                    *
 *                                                                                             *
 * OUTPUT:  Returns with the number of bytes placed into the output buffer.  This is usually   *
 *          the number of bytes requested except in the case when the source is exhausted.     *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/03/1994 JLB : Created.                                                                 *
 *   09/04/1994 JLB : Revamped entirely.                                                       *
 *=============================================================================================*/
int DSAudio::Sample_Copy(SampleTrackerType *st, void ** source, int * ssize, void ** alternate, int * altsize, void * dest, int size, SCompressType scomp)
{

	int	s;
	int	datasize = 0;		// Output bytes.
	char	staging[LARGEST_SONARC_BLOCK + 50];

	if (scomp == SCOMP_NONE || scomp != SCOMP_SOS) {
		datasize = Simple_Copy(source, ssize, alternate, altsize, &dest, size);
	} else

	switch (scomp) {

//		default:

//		case SCOMP_NONE:
//			datasize = Simple_Copy(source, ssize, alternate, altsize, &dest, size);
//			break;

//		case SCOMP_WESTWOOD:
		case SCOMP_SOS:
			while (size > 0) {

				/*
				**	The block spans two buffers.  It must be copied down to
				**	a staging area before it can be decompressed.
				*/
				{
					int magic;
					unsigned short fsize;
					unsigned short dsize;
					void *fptr;
					void *dptr;
					void *mptr;

					fptr = &fsize;
					dptr = &dsize;
					mptr = &magic;

					s = Simple_Copy(source, ssize, alternate, altsize, &fptr, sizeof(fsize));
					if (s < sizeof(fsize)) {
						return(datasize);
					}
					s = Simple_Copy(source, ssize, alternate, altsize, &dptr, sizeof(dsize));
					if (s < sizeof(dsize) || size < dsize) {
						return(datasize);
					}

					s = Simple_Copy(source, ssize, alternate, altsize, &mptr, sizeof(magic));
					if (s < sizeof(magic) || magic != MagicNumber) {
						return(datasize);
					}

					/*
					**	If the frame and uncompressed data size are identical, then this
					**	indicates that the frame is not compressed.  Just copy it directly
					**	to the destination buffer in this case.
					*/
					if (fsize == dsize) {
						s = Simple_Copy(source, ssize, alternate, altsize, &dest, fsize);
						if (s < dsize) {
							return(datasize);
						}
					} else {

						/*
						**	The frame was compressed, so copy it to the staging buffer, and then
						**	uncompress it into the final destination buffer.
						*/
						// The decoder reads a quarter of dsize for 16 bit and half of it for 8 bit.
						if (fsize > sizeof(staging) || dsize > sizeof(staging) * (st->sosinfo.BitSize / 4)) {
							return(datasize);
						}
						fptr = staging;
						s = Simple_Copy(source, ssize, alternate, altsize, &fptr, fsize);
						if (s < fsize) {
							return(datasize);
						}
						// A frame whose size is not a multiple of four decodes one sample past its data.
						memset(staging + fsize, 0, std::min<size_t>(8, sizeof(staging) - fsize));
						st->sosinfo.Source = staging;
						st->sosinfo.Dest   = (char *)dest;
						if (st->sosinfo.BitSize==16 && st->sosinfo.ChannelCount==1){
							sosCODECDecompressData(&st->sosinfo, dsize);
						} else {
							General_sosCODECDecompressData(&st->sosinfo, dsize);
						}
						dest = Audio_Add_Long_To_Pointer(dest, dsize);
					}
					datasize += dsize;
					size -= dsize;
				}
			}

			break;
	}
	return(datasize);
}


/*
**	The streams are fed by whichever of the two gets there first, never both at once.
*/
static std::mutex _ServiceLock;
static std::atomic<DWORD> _LastService{0};
static std::atomic<bool> _KeeperStarted{false};
static std::atomic<bool> _KeepUnfocused{false};


void Audio_Keep_Unfocused(bool keep)
{
	_KeepUnfocused = keep;
}


bool Audio_Kept_Unfocused(void)
{
	return(_KeepUnfocused);
}


static void Audio_Keeper(void)
{
	for (;;) {
		Sleep(25);
		// The announcer duck's speech envelopes are built here, off the game thread.
		Speech_Envelope_Jobs_Service();
		if (!Audio_Available() || !(GameInFocus || _KeepUnfocused)) continue;
		if (GetTickCount() - _LastService < 60) continue;
		std::lock_guard<std::mutex> lock(_ServiceLock);
		Audio.Sound_Callback();
		_LastService = GetTickCount();
	}
}


void Audio_Service_Streams(void)
{
	if (!_KeeperStarted.exchange(true)) {
		std::thread(Audio_Keeper).detach();
	}
	if (!Audio_Available()) return;
	std::lock_guard<std::mutex> lock(_ServiceLock);
	Audio.Sound_Callback();
	_LastService = GetTickCount();
}


/// <summary>
/// Puts the master sound volume back to what it was before the outermost duck. A movie or
/// briefing that is cut short when a match ends never restores its own duck, so the match
/// teardown calls this.
/// </summary>
void DSAudio::Release_Volume_Duck(void)
{
	Set_Volume_All(Duck.Release(static_cast<int>(SoundVolume)));
	Set_Announcer_Duck(1.0f, 1.0f, 1.0f);
}


/// <summary>
/// The master volume a sample is mixed against: the master sound volume less the announcer duck
/// for the kind of sound it is. Announcements themselves are not ducked.
/// </summary>
float DSAudio::Master_Of(SampleTrackerType const & st) const
{
	int const id = int(&st - SampleTracker);
	float duck = DuckEffects.load();
	if ((st.Original != NULL && st.Original == SpeechBuffer[0]) || (id >= 0 && id < MAX_SFX && _Announcement[id])) {
		duck = 1.0f;
	} else if (st.IsScore != 0) {
		duck = DuckMusic.load();
	} else if (id >= 0 && id < MAX_SFX && _RadioVoice[id]) {
		duck = DuckVoice.load();
	}
	return((float)SoundVolume * duck);
}


void DSAudio::Set_Announcer_Duck(float music, float effects, float voice)
{
	music = std::clamp(music, 0.0f, 1.0f);
	effects = std::clamp(effects, 0.0f, 1.0f);
	voice = std::clamp(voice, 0.0f, 1.0f);
	if (std::fabs(music - DuckMusic.load()) < 0.004f && std::fabs(effects - DuckEffects.load()) < 0.004f && std::fabs(voice - DuckVoice.load()) < 0.004f
			&& !(music == 1.0f && DuckMusic.load() != 1.0f) && !(effects == 1.0f && DuckEffects.load() != 1.0f) && !(voice == 1.0f && DuckVoice.load() != 1.0f)) {
		return;
	}
	DuckMusic = music;
	DuckEffects = effects;
	DuckVoice = voice;

	for (int index = 0; index < MAX_SFX; index++) {
		if (Sample_Status(index)) {
			LOCK_SECONDARY_MUTEX(index);
			SampleTrackerType &st = SampleTracker[index];
			if (!st.Loading && st.PlayBuffer != NULL) {
				st.PlayBuffer->SetVolume(Convert_Internal_To_Direct_Sound_Volume(st.Volume, Master_Of(st)));
			}
			UNLOCK_SECONDARY_MUTEX(index);
		}
	}
}


/// <summary>
/// Marks the sample playing on a handle as an announcement, which the announcer duck leaves alone.
/// The mark ends with the sample.
/// </summary>
void DSAudio::Mark_Announcement(int handle)
{
	if ((unsigned)handle < (unsigned)MAX_SFX) _Announcement[handle] = true;
}
