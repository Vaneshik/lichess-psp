#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <pspkernel.h>
#include <psprtc.h>
#include <stdint.h>
#include <sys/time.h>
#include <time.h>

/* The firmware libc clock can lose the calendar date on real PSP hardware.
 * Obtain UTC directly from RTC and convert its tick epoch to the Unix epoch.
 * The linker routes time() calls (including mbedTLS) here with --wrap=time.
 * No system clock, certificate flags or validity bounds are changed. */
static int rtc_unix(struct timeval *out) {
    const ScePspDateTime epoch = {.year = 1970, .month = 1, .day = 1};
    u64 current = 0, base = 0;
    u32 resolution = sceRtcGetTickResolution();
    if (!resolution || sceRtcGetCurrentTick(&current) != 0 || sceRtcGetTick(&epoch, &base) != 0) {
        errno = EIO;
        return -1;
    }
    int64_t delta = (int64_t)current - (int64_t)base;
    int64_t seconds = delta / resolution, fraction = delta % resolution;
    if (fraction < 0) {
        --seconds;
        fraction += resolution;
    }
    out->tv_sec = (time_t)seconds;
    out->tv_usec = (suseconds_t)(fraction * 1000000 / resolution);
    return 0;
}
time_t __wrap_time(time_t *out) {
    struct timeval value;
    time_t result = rtc_unix(&value) == 0 ? value.tv_sec : (time_t)-1;
    if (out)
        *out = result;
    return result;
}
int __wrap_gettimeofday(struct timeval *out, void *timezone) {
    (void)timezone;
    if (!out) {
        errno = EINVAL;
        return -1;
    }
    return rtc_unix(out);
}
int __wrap_clock_gettime(clockid_t id, struct timespec *out) {
    if (!out) {
        errno = EINVAL;
        return -1;
    }
    if (id == CLOCK_MONOTONIC) {
        /* Never derive deadlines from calendar time or sceKernelLibcGettimeofday. */
        u64 us = sceKernelGetSystemTimeWide();
        out->tv_sec = (time_t)(us / 1000000);
        out->tv_nsec = (long)((us % 1000000) * 1000);
        return 0;
    }
    if (id == CLOCK_REALTIME) {
        struct timeval value;
        if (rtc_unix(&value) < 0)
            return -1;
        out->tv_sec = value.tv_sec;
        out->tv_nsec = value.tv_usec * 1000;
        return 0;
    }
    errno = EINVAL;
    return -1;
}
