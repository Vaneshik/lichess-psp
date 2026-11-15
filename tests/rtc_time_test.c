#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <psprtc.h>
#include <stdio.h>
#include <sys/time.h>
#include <time.h>

static const u64 epoch_tick = UINT64_C(62135596800000000);
static u64 current_tick;
static u64 monotonic_us;
u64 sceKernelGetSystemTimeWide(void) {
    return monotonic_us;
}
static int current_error, epoch_error;
static u32 resolution = 1000000;
u32 sceRtcGetTickResolution(void) {
    return resolution;
}
int sceRtcGetCurrentTick(u64 *tick) {
    *tick = current_tick;
    return current_error;
}
int sceRtcGetTick(const ScePspDateTime *date, u64 *tick) {
    assert(date->year == 1970 && date->month == 1 && date->day == 1);
    assert(!date->hour && !date->minute && !date->second);
    *tick = epoch_tick;
    return epoch_error;
}
extern time_t __real_time(time_t *out);
int main(void) {
    time_t result = 0;
    assert(__real_time(NULL) == 18281);
    /* Independent known Unix timestamp: 2026-11-15 05:04:41 UTC. */
    current_tick = epoch_tick + UINT64_C(1794719081) * 1000000 + 999999;
    assert(time(&result) == (time_t)1794719081 && result == (time_t)1794719081);
    current_tick = epoch_tick;
    assert(time(NULL) == 0);
    current_tick = epoch_tick - 1;
    assert(time(NULL) == -1);
    current_tick = epoch_tick + UINT64_C(2200000000) * 1000000;
    assert(time(NULL) == (time_t)2200000000LL);
    current_error = -1;
    assert(time(&result) == -1 && result == -1);
    current_error = 0;
    epoch_error = -1;
    assert(time(NULL) == -1);
    epoch_error = 0;
    resolution = 0;
    assert(time(NULL) == -1);
    resolution = 1000000;
    current_tick = epoch_tick + UINT64_C(1794719081) * 1000000 + 123456;
    struct timeval tv;
    struct timespec ts;
    assert(gettimeofday(&tv, NULL) == 0 && tv.tv_sec == 1794719081 && tv.tv_usec == 123456);
    assert(clock_gettime(CLOCK_REALTIME, &ts) == 0 && ts.tv_sec == 1794719081 &&
           ts.tv_nsec == 123456000);
    monotonic_us = 999999;
    assert(clock_gettime(CLOCK_MONOTONIC, &ts) == 0 && ts.tv_sec == 0 && ts.tv_nsec == 999999000);
    /* A broken/jumping RTC must not stop the 61-second deadline counter. */
    current_error = -1;
    monotonic_us += 61000000;
    assert(clock_gettime(CLOCK_MONOTONIC, &ts) == 0 && ts.tv_sec == 61 && ts.tv_nsec == 999999000);
    assert(gettimeofday(&tv, NULL) == -1);
    assert(clock_gettime((clockid_t)999, &ts) == -1);
    puts("RTC regression passed: broken libc clock, calendar epoch, precision, post-2038 and RTC "
         "failures.");
    return 0;
}
