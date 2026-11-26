#pragma once

#include <chrono>

// ---------------------------------------------------------------------------
// Timer
//
// The lecture calls timer.dt() once per frame to get the time since the last
// frame, which is what drives the pulsing triangle (slide 100).
// ---------------------------------------------------------------------------
class Timer
{
public:
	Timer()
	{
		reset();
	}

	void reset()
	{
		last = std::chrono::steady_clock::now();
	}

	// Seconds since the last call. Only call this once per frame!
	float dt()
	{
		const auto now = std::chrono::steady_clock::now();
		const float seconds = std::chrono::duration<float>(now - last).count();
		last = now;
		return seconds;
	}

private:
	std::chrono::steady_clock::time_point last;
};
