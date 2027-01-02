#include "mp4movie.h"
#include "cutscenepath.h"

#include "audioengine.h"
#include "dsaudio.h"
#include "dsurface.h"
#include "gamedirs.h"
#include "vqoption.h"

#include <cstdio>
#include <cstdint>
#include <string>
#include <vector>
#include <windows.h>

static std::string _TestDataDir = "C:\\Westwood\\SUN\\";
static int _TestColorMode = COLORMODE_565;

std::string Data_Directory_Name(void) { return(_TestDataDir); }
namespace CutscenePath {
	std::string Active_External_Dir(void) { return {}; }
	std::vector<std::string> External_Mp4_Candidates(std::string const &, std::string const &) { return {}; }
}
bool Get_Option(int) { return(false); }
int DSurface::Get_Primary_Color_Mode(void) { return(_TestColorMode); }

DSAudio Audio;
DSAudio::DSAudio(void) : AudioInitialized(false), SoundTimerHandle(0), TimerResolution(0), AudioDone(true) {}
DSAudio::~DSAudio(void) {}
bool DSAudio::Lock_Mutex(void) { return(true); }
void DSAudio::Unlock_Mutex(void) {}
static bool _TestAudio = false;
bool Audio_Available(void) { return(_TestAudio); }
int Convert_HMI_To_Direct_Sound_Volume(int) { return(0); }

namespace AudioEngine {
	static int StreamRate = 0;
	static int StreamChannels = 0;
	static int StreamWritten = 0;
	static int StreamDummy = 0;
	bool Is_Available(void) { return _TestAudio; }
	PcmStream * Create_Stream(Bus, PcmFormat, int channels, int rate, int)
	{
		if (!_TestAudio) return nullptr;
		StreamRate = rate;
		StreamChannels = channels;
		StreamWritten = 0;
		return reinterpret_cast<PcmStream *>(&StreamDummy);
	}
	void Destroy_Stream(PcmStream *) {}
	int Stream_Write(PcmStream *, void const *, int bytes) { StreamWritten += bytes; return bytes; }
	int Stream_Available_Write_Bytes(PcmStream const *) { return _TestAudio ? 1 << 24 : 0; }
	int Stream_Buffered_Bytes(PcmStream const *) { return 0; }
	uint64_t Stream_Played_Bytes(PcmStream const *) { return 0; }
	void Stream_Mark_Eof(PcmStream *) {}
	bool Stream_Is_Finished(PcmStream const *) { return true; }
	void Stream_Set_Volume(PcmStream *, float) {}
	bool Stream_Start(PcmStream *) { return _TestAudio; }
	void Stream_Stop(PcmStream *) {}
	void Stream_Reset(PcmStream *) {}
}

namespace {

int _Failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); _Failures++; } } while (0)

struct BufCtx
{
	std::vector<uint16_t> Pixels;
	int Width = 0;
	int Height = 0;
	int Draws = 0;
};

void * Lock_Buf(void * ctx) { return(static_cast<BufCtx *>(ctx)->Pixels.data()); }
bool Unlock_Buf(void *) { return(true); }
void Draw_Buf(void * ctx) { static_cast<BufCtx *>(ctx)->Draws++; }

bool Has_NonZero(std::vector<uint16_t> const & pix)
{
	for (uint16_t v : pix) {
		if (v != 0) return(true);
	}
	return(false);
}

}	// namespace

int main(void)
{
	// Missing clip returns empty / unavailable so legacy VQA fallback runs.
	CHECK(!Mp4Movie_Available("DEFINITELY_MISSING_MOVIE.VQA"));
	CHECK(Mp4Movie_Find_Path("DEFINITELY_MISSING_MOVIE.VQA").empty());

	// Test installed _GEN rerenders if present on this machine.
	struct ExpectedClip { char const * Name; int MinFrames; };
	ExpectedClip const clips[] = {
		{"GDI01_SB.VQA", 180},
		{"GDI02_SB.VQA", 125},
		{"gdi03_sb.vqa", 200},
		{"NOD01_SB", 95},
		{"NOD02_SB.VQA", 150},
	};

	for (ExpectedClip const & clip : clips) {
		std::wstring const path = Mp4Movie_Find_Path(clip.Name);
		if (path.empty()) {
			std::printf("SKIP %s (not installed under %s)\n", clip.Name, _TestDataDir.c_str());
			continue;
		}
		CHECK(Mp4Movie_Available(clip.Name));

		Mp4MoviePlayer player;
		CHECK(player.Open(path, 255, false));
		CHECK(player.Width() == 1280);
		CHECK(player.Height() == 720);
		CHECK(player.Frame_Rate() == 24);
		CHECK(player.Total_Frames() >= clip.MinFrames);

		// The shell uses the same clock and decoder with an unconverted GPU frame.
		Mp4MoviePlayer shell;
		CHECK(shell.Open_Nv12(path, 255, false));
		Mp4MoviePlayer::Nv12Frame picture;
		bool ended = false;
		CHECK(shell.Walk_Nv12(picture, ended));
		CHECK(!ended && picture.Width == 1280 && picture.Height == 720);
		CHECK(picture.Planes.size() == 1280 * 720 * 3 / 2);
		CHECK(picture.Seconds == 0.0);
		shell.Pause();
		CHECK(!shell.Walk_Nv12(picture, ended));
		shell.Resume();
		CHECK(shell.Reset());
		CHECK(shell.Walk_Nv12(picture, ended));
		CHECK(shell.Current_Frame() == 1 && picture.Seconds == 0.0);
		shell.Close();

		// Decode frame into full 1280x720 RGB565 surface buffer.
		BufCtx full;
		full.Width = 1280;
		full.Height = 720;
		full.Pixels.assign((size_t)full.Width * (size_t)full.Height, 0);
		player.Set_Draw_Target(full.Width, full.Height, 0, 0, COLORMODE_565);

		bool finished = false;
		bool got_first = player.Walk(Lock_Buf, Unlock_Buf, Draw_Buf, &full, finished);
		CHECK(got_first);
		CHECK(!finished);
		CHECK(player.Current_Frame() == 1);
		CHECK(full.Draws == 1);
		// Step up to 1.5s if frame 0 is a black fade-in.
		for (int t = 0; t < 40 && !Has_NonZero(full.Pixels) && !finished; t++) {
			Sleep(42);
			player.Walk(Lock_Buf, Unlock_Buf, Draw_Buf, &full, finished);
		}
		CHECK(Has_NonZero(full.Pixels));

		// Pause / Resume / Reset / downscaled target (140x110 radar-sized target, RGB555).
		player.Pause();
		CHECK(player.Is_Paused());
		CHECK(!player.Walk(Lock_Buf, Unlock_Buf, Draw_Buf, &full, finished));
		player.Resume();
		CHECK(!player.Is_Paused());
		CHECK(player.Reset());
		CHECK(player.Current_Frame() == 0);

		BufCtx small_buf;
		small_buf.Width = 140;
		small_buf.Height = 110;
		small_buf.Pixels.assign((size_t)small_buf.Width * (size_t)small_buf.Height, 0);
		player.Set_Draw_Target(small_buf.Width, small_buf.Height, 0, 0, COLORMODE_555);
		bool small_fin = false;
		CHECK(player.Walk(Lock_Buf, Unlock_Buf, Draw_Buf, &small_buf, small_fin));
		CHECK(player.Current_Frame() == 1);
		for (int t = 0; t < 40 && !Has_NonZero(small_buf.Pixels) && !small_fin; t++) {
			Sleep(42);
			player.Walk(Lock_Buf, Unlock_Buf, Draw_Buf, &small_buf, small_fin);
		}
		CHECK(Has_NonZero(small_buf.Pixels));

		player.Close();
	}

	// The sound plays at the rate the file holds. The decoder first answers 44100 Hz for the Westwood
	// logo's 22050 Hz track and corrects itself with the first samples.
	struct ExpectedSound { char const * Name; int Rate; };
	ExpectedSound const sounds[] = {
		{"WWLOGO.VQA", 22050},
		{"GDI01_SB.VQA", 48000},
		{"Startup-GDI", 48000},
	};
	_TestAudio = true;
	for (ExpectedSound const & sound : sounds) {
		std::wstring const path = Mp4Movie_Find_Path(sound.Name);
		if (path.empty()) {
			std::printf("SKIP sound of %s (not installed)\n", sound.Name);
			continue;
		}
		Mp4MoviePlayer player;
		CHECK(player.Open(path, 255, true));
		BufCtx full;
		full.Pixels.assign((size_t)player.Width() * (size_t)player.Height(), 0);
		player.Set_Draw_Target(player.Width(), player.Height(), 0, 0, COLORMODE_565);
		bool finished = false;
		CHECK(player.Walk(Lock_Buf, Unlock_Buf, Draw_Buf, &full, finished));
		std::printf("%s: sound at %d Hz, %d channels, %d bytes handed over\n", sound.Name,
			AudioEngine::StreamRate, AudioEngine::StreamChannels, AudioEngine::StreamWritten);
		CHECK(AudioEngine::StreamRate == sound.Rate);
		CHECK(AudioEngine::StreamChannels == 2);
		CHECK(AudioEngine::StreamWritten >= sound.Rate * 4 / 2);
		CHECK(player.Reset());
		CHECK(AudioEngine::StreamRate == sound.Rate);
	}
	_TestAudio = false;

	std::printf("Mp4MovieTest finished with %d failure(s)\n", _Failures);
	return(_Failures == 0 ? 0 : 1);
}
