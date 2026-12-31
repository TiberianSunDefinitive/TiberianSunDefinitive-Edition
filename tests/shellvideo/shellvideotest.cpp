#include "shellvideo.h"
#include "savethumb.h"

#include <windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfobjects.h>
#include <mfreadwrite.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <thread>
#include <vector>

static int _Failures = 0;

#define CHECK(condition) do { if (!(condition)) { std::printf("FAIL line %d: %s\n", __LINE__, #condition); _Failures++; } } while (0)


static void Test_Configure_Reader_Attributes(void)
{
	CHECK(!Shell_Video_Configure_Reader_Attributes(nullptr));

	HRESULT const com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	bool const com_owned = SUCCEEDED(com);
	HRESULT const mf = MFStartup(MF_VERSION, MFSTARTUP_LITE);
	CHECK(SUCCEEDED(mf));

	IMFAttributes * attributes = nullptr;
	CHECK(SUCCEEDED(MFCreateAttributes(&attributes, 2)));
	if (attributes != nullptr) {
		CHECK(Shell_Video_Configure_Reader_Attributes(attributes));

		UINT32 video_processing = 0;
		CHECK(SUCCEEDED(attributes->GetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, &video_processing)));
		CHECK(video_processing == TRUE);

		UINT32 hardware_transforms = TRUE;
		CHECK(SUCCEEDED(attributes->GetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, &hardware_transforms)));
		CHECK(hardware_transforms == FALSE);

		IUnknown * d3d_manager = nullptr;
		HRESULT const d3d_hr = attributes->GetUnknown(MF_SOURCE_READER_D3D_MANAGER, IID_PPV_ARGS(&d3d_manager));
		CHECK(d3d_hr == MF_E_ATTRIBUTENOTFOUND && d3d_manager == nullptr);
		if (d3d_manager != nullptr) {
			d3d_manager->Release();
		}

		attributes->Release();
	}

	if (SUCCEEDED(mf)) {
		MFShutdown();
	}
	if (com_owned) {
		CoUninitialize();
	}
}


static void Test_Lifecycle_Play_Stop(void)
{
	ShellVideoClass video;
	std::vector<uint32_t> pixels;
	video.Stop();
	CHECK(!video.Failed());
	CHECK(!video.Started());
	CHECK(!video.Fetch(pixels));

	video.Play(L"C:\\nonexistent\\missing_shell_video_clip.mp4", 0.0, 0.5, 5.0, 320, 180);
	for (int i = 0; i < 200 && !video.Failed(); i++) {
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	CHECK(video.Failed());
	CHECK(!video.Started());

	video.Stop();
	CHECK(!video.Failed());
	CHECK(!video.Started());
	CHECK(!video.Fetch(pixels));

	for (int iter = 0; iter < 3; iter++) {
		video.Play(L"C:\\nonexistent\\missing_shell_video_clip.mp4", 0.1, 0.4, 2.0, 160, 90);
		video.Stop();
		CHECK(!video.Failed());
		CHECK(!video.Started());
	}
}


static void Test_Save_Still(void)
{
	CHECK(Shell_Still_Frame(1, 42, 0) == 0);
	CHECK(Shell_Still_Frame(1000, 0, 0) == 100);
	CHECK(Shell_Still_Frame(1000, 799, 0) == 899);
	for (uint32_t seed : {0u, 42u, 799u, 0xFFFFFFFFu}) {
		int const initial = Shell_Still_Frame(300, seed, 0);
		int const retry = Shell_Still_Frame(300, seed, 1);
		int const last = Shell_Still_Frame(300, seed, 2);
		CHECK(initial >= 30 && initial < 270 && initial == Shell_Still_Frame(300, seed, 0));
		CHECK(initial != retry && retry != last && initial != last);
	}
	CHECK(Shell_Still_Pixel(0xF800, true) == 0xFFFF0000u);
	CHECK(Shell_Still_Pixel(0x03E0, false) == 0xFF00FF00u);
	CHECK(Shell_Still_Pixel(0x001F, true) == 0xFF0000FFu);
	for (bool rgb555 : {true, false}) {
		std::vector<uint16_t> frame(64u * 36u, 0);
		CHECK(Shell_Frame_Is_Dull_16(frame.data(), 64, 64, 36, rgb555));
		for (size_t i = 0; i < frame.size() / 2; ++i) frame[i] = rgb555 ? 0x7FFF : 0xFFFF;
		CHECK(!Shell_Frame_Is_Dull_16(frame.data(), 64, 64, 36, rgb555));
	}
}


static void Test_Save_Loop(void)
{
	CHECK(ShellMovieLoopType::Frame_Limit(0, 480) == 0);
	CHECK(ShellMovieLoopType::Frame_Limit(640, -1) == 0);
	CHECK(ShellMovieLoopType::Frame_Limit(1281, 960) == 0);
	CHECK(ShellMovieLoopType::Frame_Limit(640, 400) == 24);
	CHECK(ShellMovieLoopType::Frame_Limit(1280, 960) == 5);

	struct Reader final : ShellMovieLoopType::Reader
	{
		bool Advance(ShellMovieLoopType & loop) override
		{
			loop.Frames.push_back({(uint32_t)loop.Frames.size()});
			return(loop.Frames.size() < 3);
		}
	};

	SaveMediaType media;
	CHECK(media.Frame_Index(4.0) == 0);
	media.Fps = 15;
	media.Frames.push_back({0});
	media.Decoder = std::make_unique<Reader>();
	CHECK(media.Frame_Index(4.0) == 0);
	media.Advance();
	CHECK(media.Frame_Index(0.2) == 1);
	CHECK(media.Decoder != nullptr);
	media.Advance();
	CHECK(media.Decoder == nullptr);
	CHECK(media.Frame_Index(-1.0) == 0);
	CHECK(media.Frame_Index(0.05) == 0);
	CHECK(media.Frame_Index(0.1) == 1);
	CHECK(media.Frame_Index(0.15) == 2);
	CHECK(media.Frame_Index(0.2) == 0);
	media.Advance();
	CHECK(media.Frames.size() == 3);

	media.Decoder = std::make_unique<Reader>();
	media.Map.push_back(0xFF123456u);
	media = {};
	CHECK(media.Decoder == nullptr);
	CHECK(media.Frames.empty() && media.Map.empty());
	CHECK(media.Fps == 0);
}


static void Test_Frame_Dull_Check(void)
{
	CHECK(Shell_Frame_Is_Dull(nullptr, 64, 36));
	CHECK(Shell_Frame_Is_Dull(reinterpret_cast<uint32_t const *>(1), 0, 36));

	std::vector<uint32_t> black(64u * 36u, 0xFF000000u);
	CHECK(Shell_Frame_Is_Dull(black.data(), 64, 36));

	std::vector<uint32_t> flat(64u * 36u, 0xFF808080u);
	CHECK(Shell_Frame_Is_Dull(flat.data(), 64, 36));

	std::vector<uint32_t> detail(64u * 36u, 0u);
	for (int y = 0; y < 36; y++) {
		for (int x = 0; x < 64; x++) {
			detail[(size_t)y * 64u + x] = (x < 32) ? 0xFFE0E0E0u : 0xFF202020u;
		}
	}
	CHECK(!Shell_Frame_Is_Dull(detail.data(), 64, 36));
}


// The NV12 path of the holotable windows (decision 18): the luma dull test, cutting the planes to the picture,
// and the conversion the layer shader does.
static void Test_Nv12(void)
{
	// Limited-range black (16) is dull; a split frame is not.
	std::vector<uint8_t> luma(64u * 36u, 16);
	CHECK(Shell_Frame_Is_Dull_Luma(luma.data(), 64, 64, 36, false));
	for (int y = 0; y < 36; y++) {
		for (int x = 0; x < 64; x++) luma[(size_t)y * 64u + x] = x < 32 ? 220 : 40;
	}
	CHECK(!Shell_Frame_Is_Dull_Luma(luma.data(), 64, 64, 36, false));
	CHECK(Shell_Frame_Is_Dull_Luma(nullptr, 64, 64, 36, false));

	// A 1080p decode: planes 1088 rows tall, pitch 1920 + 64; the picture is the top 1080 rows.
	int const pitch = 1984;
	int const rows = 1088;
	std::vector<uint8_t> buffer((size_t)pitch * rows * 3 / 2, 0);
	for (int y = 0; y < rows; y++) {
		for (int x = 0; x < 1920; x++) buffer[(size_t)y * pitch + x] = (uint8_t)(y & 0xFF);
	}
	for (int y = 0; y < rows / 2; y++) {
		for (int x = 0; x < 1920; x += 2) {
			buffer[(size_t)pitch * rows + (size_t)y * pitch + x] = (uint8_t)(100 + (y & 7));
			buffer[(size_t)pitch * rows + (size_t)y * pitch + x + 1] = (uint8_t)(150 + (x & 7));
		}
	}
	std::vector<uint8_t> out;
	CHECK(Shell_Nv12_Extract(buffer.data(), buffer.size(), pitch, rows, 0, 0, 1920, 1080, out));
	CHECK(out.size() == (size_t)1920 * 1080 * 3 / 2);
	if (out.size() == (size_t)1920 * 1080 * 3 / 2) {
		CHECK(out[(size_t)1079 * 1920 + 5] == (uint8_t)(1079 & 0xFF));
		size_t const uv = (size_t)1920 * 1080;
		CHECK(out[uv + (size_t)539 * 1920 + 6] == (uint8_t)(100 + (539 & 7)));
		CHECK(out[uv + (size_t)539 * 1920 + 7] == (uint8_t)(150 + 6));
	}
	// An odd area is made even; one that does not fit, or a buffer too short, is refused.
	CHECK(Shell_Nv12_Extract(buffer.data(), buffer.size(), pitch, rows, 3, 3, 101, 51, out) && out.size() == (size_t)100 * 50 * 3 / 2);
	CHECK(!Shell_Nv12_Extract(buffer.data(), buffer.size(), pitch, rows, 0, 0, 1920, 1090, out));
	CHECK(!Shell_Nv12_Extract(buffer.data(), (size_t)pitch * rows, pitch, rows, 0, 0, 1920, 1080, out));

	// BT.709 limited: black, white, and 75% red (ITU-R BT.709 colour bars: Y 51, Cb 109, Cr 212 for 191,0,0
	// at 8 bits, within one level).
	int r, g, b;
	Shell_Yuv_To_Rgb(16, 128, 128, true, false, r, g, b);
	CHECK(r == 0 && g == 0 && b == 0);
	Shell_Yuv_To_Rgb(235, 128, 128, true, false, r, g, b);
	CHECK(r == 255 && g == 255 && b == 255);
	Shell_Yuv_To_Rgb(51, 109, 212, true, false, r, g, b);
	CHECK(r >= 189 && r <= 193 && g <= 2 && b <= 2);
	// BT.601 limited: 75% red is Y 65, Cb 100, Cr 212.
	Shell_Yuv_To_Rgb(65, 100, 212, false, false, r, g, b);
	CHECK(r >= 189 && r <= 193 && g <= 2 && b <= 2);
	// Full range: 128 grey stays grey.
	Shell_Yuv_To_Rgb(128, 128, 128, true, true, r, g, b);
	CHECK(r == 128 && g == 128 && b == 128);
}


int main(void)
{
	Test_Configure_Reader_Attributes();
	Test_Lifecycle_Play_Stop();
	Test_Frame_Dull_Check();
	Test_Save_Still();
	Test_Save_Loop();
	Test_Nv12();
	if (_Failures != 0) {
		std::printf("%d failure(s)\n", _Failures);
		return(1);
	}
	std::printf("OK\n");
	return(0);
}
