#include "mingw_clock.h"
#ifdef DMODEM_NEEDS_CLOCK_GETTIME
#include <chrono>

extern "C" int clock_gettime(int clock, struct timespec* ts)
{
	using namespace std::chrono;
	const auto elapsed = clock == CLOCK_MONOTONIC
	    ? duration_cast<nanoseconds>(steady_clock::now().time_since_epoch())
	    : duration_cast<nanoseconds>(system_clock::now().time_since_epoch());
	const auto secs = duration_cast<seconds>(elapsed);
	ts->tv_sec = static_cast<time_t>(secs.count());
	ts->tv_nsec = static_cast<long>((elapsed - secs).count());
	return 0;
}
#endif
