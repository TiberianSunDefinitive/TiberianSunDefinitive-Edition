#include "weatherforecast.h"

#include <cstdio>

static int Check(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		return 1;
	}
	return 0;
}

int main()
{
	int bad = 0;

	// Direct 6-band mapping on standard 24-frame forecast loop
	{
		WeatherWord::Readout r{};
		r.Now = WeatherWord::WORD_CLEAR;
		bad += Check(WeatherForecast::Select_Frame(r, 0, 24) == 0, "clear f0");
		bad += Check(WeatherForecast::Select_Frame(r, 3, 24) == 3, "clear f3");
		bad += Check(WeatherForecast::Select_Frame(r, 5, 24) == 1, "clear wraps within 4 frames");

		r.Now = WeatherWord::WORD_FOG;
		bad += Check(WeatherForecast::Select_Frame(r, 1, 24) == 5, "fog maps to overcast band");

		r.Now = WeatherWord::WORD_HEAVY_RAIN;
		bad += Check(WeatherForecast::Select_Frame(r, 2, 24) == 10, "heavy rain maps to rain band");

		r.Now = WeatherWord::WORD_THUNDERSTORM;
		bad += Check(WeatherForecast::Select_Frame(r, 3, 24) == 15, "thunderstorm maps to storm band");

		r.Now = WeatherWord::WORD_SPORES;
		bad += Check(WeatherForecast::Select_Frame(r, 0, 24) == 16, "spores maps to spores band");

		r.Now = WeatherWord::WORD_ION_STORM;
		bad += Check(WeatherForecast::Select_Frame(r, 2, 24) == 22, "ion storm maps to ion band");
	}

	// Forecast tie-in: imminent Ion Storm overrides clear sky within 120s
	{
		WeatherWord::Readout r{};
		r.Now = WeatherWord::WORD_CLEAR;
		r.Next = WeatherWord::WORD_ION_STORM;
		r.NextSeconds = 90;
		bad += Check(WeatherForecast::Select_Frame(r, 0, 24) == 20, "imminent ion storm switches immediately");
		bad += Check(WeatherForecast::Select_Frame(r, 3, 24) == 23, "imminent ion storm animates all 4 frames");
	}

	// Forecast tie-in: approaching rain within 180s alternates Now (sub 0..1) and Incoming (sub 2..3)
	{
		WeatherWord::Readout r{};
		r.Now = WeatherWord::WORD_CLEAR;
		r.Next = WeatherWord::WORD_HEAVY_RAIN;
		r.NextSeconds = 150;
		bad += Check(WeatherForecast::Select_Frame(r, 0, 24) == 0, "approaching rain sub 0 stays clear");
		bad += Check(WeatherForecast::Select_Frame(r, 1, 24) == 1, "approaching rain sub 1 stays clear");
		bad += Check(WeatherForecast::Select_Frame(r, 2, 24) == 10, "approaching rain sub 2 previews rain");
		bad += Check(WeatherForecast::Select_Frame(r, 3, 24) == 11, "approaching rain sub 3 previews rain");
	}

	// Damaged 8-frame fallback never overflows
	{
		WeatherWord::Readout r{};
		r.Now = WeatherWord::WORD_ION_STORM;
		bad += Check(WeatherForecast::Select_Frame(r, 10, 8) == 2, "8-frame damaged anim wraps safely");
	}

	if (bad == 0) {
		std::printf("WeatherForecastTest: PASS\n");
	}
	return bad ? 1 : 0;
}
