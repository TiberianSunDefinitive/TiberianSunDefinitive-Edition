#include "bgfxdevicelost.h"
#include "gpurectclamp.h"
#include "presentpolicy.h"

#include <cstdio>
#include <cstring>
#include <string>

static int _Failures = 0;

#define CHECK(condition) do { if (!(condition)) { std::printf("FAIL line %d: %s\n", __LINE__, #condition); _Failures++; } } while (0)


static void Test_Device_Lost_Diagnostics(void)
{
	CHECK(Classify_Bgfx_Fatal(true, false) == BgfxFatalDisposition::Ignore);
	CHECK(Classify_Bgfx_Fatal(true, true) == BgfxFatalDisposition::Ignore);
	CHECK(Classify_Bgfx_Fatal(false, true) == BgfxFatalDisposition::RecordDeviceLost);
	CHECK(Classify_Bgfx_Fatal(false, false) == BgfxFatalDisposition::AbortImmediately);

	CHECK(std::strcmp(Describe_Dxgi_Device_Reason(0x887A0005u), "DXGI_ERROR_DEVICE_REMOVED") == 0);
	CHECK(std::strcmp(Describe_Dxgi_Device_Reason(0x887A0006u), "DXGI_ERROR_DEVICE_HUNG") == 0);
	CHECK(std::strcmp(Describe_Dxgi_Device_Reason(0x887A0007u), "DXGI_ERROR_DEVICE_RESET") == 0);
	CHECK(std::strcmp(Describe_Dxgi_Device_Reason(0x887A0001u), "DXGI_ERROR_INVALID_CALL") == 0);
	CHECK(std::strcmp(Describe_Dxgi_Device_Reason(0x887A0020u), "DXGI_ERROR_DRIVER_INTERNAL_ERROR") == 0);
	CHECK(std::strcmp(Describe_Dxgi_Device_Reason(0x8007000Eu), "E_OUTOFMEMORY") == 0);
	CHECK(std::strcmp(Describe_Dxgi_Device_Reason(0x12345678u), "Unknown HRESULT") == 0);

	std::string const with_reason = Format_Bgfx_Device_Lost_Message(
		"Device is lost. FAILED 0x887a0005 DXGI_ERROR_DEVICE_REMOVED (Unknown HRESULT?)",
		true, 0x887A0005u);
	CHECK(with_reason.find("0x887A0005") != std::string::npos);
	CHECK(with_reason.find("DXGI_ERROR_DEVICE_REMOVED") != std::string::npos);

	std::string const no_reason = Format_Bgfx_Device_Lost_Message("Device is lost.", false, 0u);
	CHECK(no_reason == "Device is lost.");
}


static void Test_Device_Lost_Recovery_Policy(void)
{
	BgfxDeviceLostPolicy policy;
	CHECK(policy.Begin_Recovery_Attempt(1000));
	CHECK(policy.TotalRecoveries == 1);
	CHECK(policy.RapidStreak == 1);

	// Immediate second loss within RapidWindowMs stops recovery so unrecoverable faults report Fatal.
	CHECK(!policy.Begin_Recovery_Attempt(5000));
	CHECK(policy.TotalRecoveries == 1);

	// After the cooldown expires, a subsequent transient loss can recover again up to the session limit.
	CHECK(policy.Begin_Recovery_Attempt(15000));
	CHECK(policy.TotalRecoveries == 2);
	CHECK(policy.RapidStreak == 1);
	CHECK(policy.Begin_Recovery_Attempt(26000));
	CHECK(policy.Begin_Recovery_Attempt(37000));
	CHECK(policy.TotalRecoveries == 4);
	CHECK(!policy.Begin_Recovery_Attempt(50000));

	policy.Reset();
	CHECK(policy.TotalRecoveries == 0);
	CHECK(policy.Begin_Recovery_Attempt(100));
}


static void Test_Present_Pacing_And_Snapshot_Flush(void)
{
	// Pending end-of-match snapshots bypass pacing interval so Do_Lose/Do_Win never leaks pending captures.
	CHECK(!Present_Should_Skip(0, 16, false, true));
	CHECK(!Present_Should_Skip(5, 33, false, true));
	CHECK(Present_Should_Skip(5, 16, false, false));
	CHECK(!Present_Should_Skip(16, 16, false, false));
	CHECK(!Present_Should_Skip(0, 16, true, false));
}


static void Test_Shake_Blit_And_Scissor_Clamping(void)
{
	ClampedBlitRect rect{};

	// Negative shake at origin (0, 0) must clamp away negative src coords instead of casting to uint16_t(65534).
	CHECK(Compute_Shake_Blit_Rect(0, 0, 1760, 1080, 1760, 1080, -2, -3, 1920, 1080, rect));
	CHECK(rect.DstX0 == 2);
	CHECK(rect.DstY0 == 3);
	CHECK(rect.SrcX0 == 0);
	CHECK(rect.SrcY0 == 0);
	CHECK(rect.Width == 1758);
	CHECK(rect.Height == 1077);

	// Positive shake near right/bottom edge must stay strictly inside source scene bounds.
	CHECK(Compute_Shake_Blit_Rect(0, 0, 1760, 1080, 1760, 1080, 165, 4, 1920, 1080, rect));
	CHECK(rect.DstX0 == 0);
	CHECK(rect.DstY0 == 0);
	CHECK(rect.SrcX0 == 165);
	CHECK(rect.SrcY0 == 4);
	CHECK(rect.Width == 1755);
	CHECK(rect.Height == 1076);
	CHECK(rect.SrcX0 + rect.Width <= 1920);
	CHECK(rect.SrcY0 + rect.Height <= 1080);

	// Partial HDR resolve box with negative horizontal shake.
	CHECK(Compute_Shake_Blit_Rect(2, 10, 400, 300, 1760, 1080, -4, -4, 1920, 1080, rect));
	CHECK(rect.DstX0 == 4);
	CHECK(rect.DstY0 == 10);
	CHECK(rect.SrcX0 == 0);
	CHECK(rect.SrcY0 == 6);
	CHECK(rect.Width == 396);
	CHECK(rect.Height == 290);

	// Off-screen or invalid sizes must fail cleanly without casting negative widths.
	CHECK(!Compute_Shake_Blit_Rect(0, 0, 4, 4, 1760, 1080, -10, 0, 1920, 1080, rect));
	CHECK(!Compute_Shake_Blit_Rect(0, 0, 100, 100, 1760, 1080, 1920, 0, 1920, 1080, rect));
	CHECK(!Compute_Shake_Blit_Rect(0, 0, 100, 100, 1760, 1080, 0, 0, 0, 1080, rect));
	CHECK(!Compute_Shake_Blit_Rect(10, 10, 10, 20, 1760, 1080, 0, 0, 1920, 1080, rect));

	int sx0 = 0, sy0 = 0, sx1 = 0, sy1 = 0;
	CHECK(Clamp_Scissor_Rect(-5, -2, 200, 100, -1, 0, 150, 90, sx0, sy0, sx1, sy1));
	CHECK(sx0 == 0 && sy0 == 0 && sx1 == 150 && sy1 == 90);
	CHECK(!Clamp_Scissor_Rect(100, 10, 120, 30, 0, 0, 80, 80, sx0, sy0, sx1, sy1));

	int sx = 0, sy = 0, sw = 0, sh = 0;
	CHECK(Clamp_NonNegative_Scissor(-3, 5, 17, 25, sx, sy, sw, sh));
	CHECK(sx == 0 && sy == 5 && sw == 17 && sh == 20);
	CHECK(!Clamp_NonNegative_Scissor(10, 20, 5, 30, sx, sy, sw, sh));
}


int main(void)
{
	Test_Device_Lost_Diagnostics();
	Test_Device_Lost_Recovery_Policy();
	Test_Present_Pacing_And_Snapshot_Flush();
	Test_Shake_Blit_And_Scissor_Clamping();
	if (_Failures != 0) {
		std::printf("%d failure(s)\n", _Failures);
		return(1);
	}
	std::printf("OK\n");
	return(0);
}
