#include "shellvideo.h"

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


int main(void)
{
	Test_Configure_Reader_Attributes();
	Test_Lifecycle_Play_Stop();
	Test_Frame_Dull_Check();
	if (_Failures != 0) {
		std::printf("%d failure(s)\n", _Failures);
		return(1);
	}
	std::printf("OK\n");
	return(0);
}
