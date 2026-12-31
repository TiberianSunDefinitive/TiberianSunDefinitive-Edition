/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

namespace MusicTrace {

	constexpr int VISIBLE = 160;
	constexpr int BASELINE = 20;
	constexpr int POINTS = VISIBLE + BASELINE;
	constexpr int FRAMES_PER_POINT = 480;
	using Wave = std::array<float, POINTS>;

	// Retain the preceding 200 ms so a hit keeps its shape as it moves to the left edge.
	inline std::array<float, VISIBLE> Contour(Wave const & trace)
	{
		std::array<float, VISIBLE> out;
		for (int i = 0; i < VISIBLE; i++) {
			float reference = 0.0f;
			for (int j = 0; j < BASELINE; j++) reference += trace[i + j];
			reference /= BASELINE;
			float level = 0.0f;
			for (int j = -4; j <= 4; j++) level += trace[std::min(i + BASELINE + j, POINTS - 1)] * (5 - std::abs(j));
			level /= 25.0f;
			out[i] = std::tanh(2.4f * (level - 0.92f * reference) / (0.022f + reference));
		}
		return out;
	}

	// Ten milliseconds of stereo energy per point keeps brief hits even between UI frames.
	class Monitor {
		public:
			void Capture(float const * stereo, int frames)
			{
				unsigned const epoch = Epoch.load(std::memory_order_acquire);
				if (!epoch) return;
				if (epoch != Current) {
					Current = epoch;
					Energy = 0.0f;
					Frames = 0;
				}
				unsigned write = Written.load(std::memory_order_relaxed);
				unsigned const read = Consumed.load(std::memory_order_acquire);
				if (write - read == CAPACITY) return;
				for (int i = 0; i < frames; i++) {
					float const l = stereo[2 * i], r = stereo[2 * i + 1];
					Energy += l * l + r * r;
					if (++Frames == FRAMES_PER_POINT) {
						Queue[write % CAPACITY] = {epoch, std::sqrt(Energy / (2 * FRAMES_PER_POINT))};
						Frames = 0;
						Energy = 0.0f;
						if (++write - read == CAPACITY) break;
					}
				}
				Written.store(write, std::memory_order_release);
			}

			bool Poll(Wave & trace, bool restart)
			{
				unsigned const epoch = Epoch.load(std::memory_order_relaxed);
				unsigned const write = Written.load(std::memory_order_acquire);
				if (restart || !epoch) {
					trace = {};
					Consumed.store(write, std::memory_order_release);
					Epoch.store(epoch + 1, std::memory_order_release);
					return(false);
				}

				unsigned read = Consumed.load(std::memory_order_relaxed);
				if (write - read > POINTS) read = write - POINTS;
				// A callback already in flight when playback jumped can still finish its last bin.
				while (read != write && Queue[read % CAPACITY].Epoch != epoch) read++;
				unsigned const count = write - read;
				if (count) {
					std::move(trace.begin() + count, trace.end(), trace.begin());
					for (unsigned i = POINTS - count; i < POINTS; i++) trace[i] = Queue[read++ % CAPACITY].Level;
				}
				Consumed.store(write, std::memory_order_release);
				return(count != 0);
			}

		private:
			struct Sample {
				unsigned Epoch;
				float Level;
			};
			static constexpr unsigned CAPACITY = 256;
			std::array<Sample, CAPACITY> Queue{};
			std::atomic<unsigned> Epoch{0}, Written{0}, Consumed{0};
			unsigned Current = 0;
			float Energy = 0.0f;
			int Frames = 0;
	};
}
