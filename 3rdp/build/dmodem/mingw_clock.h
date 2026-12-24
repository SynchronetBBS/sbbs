/* MinGW's win32 thread model may have no POSIX clocks. */
#pragma once
#include <time.h>
#ifndef CLOCK_MONOTONIC
#define DMODEM_NEEDS_CLOCK_GETTIME
#define CLOCK_REALTIME 0
#define CLOCK_MONOTONIC 1

#ifdef __cplusplus
extern "C"
#endif
int clock_gettime(int clock, struct timespec* ts);
#endif
