#ifndef RTC_TEST_PSP_STUB
#define RTC_TEST_PSP_STUB
#include <stdint.h>
typedef uint64_t u64;
typedef uint32_t u32;
typedef struct {
    unsigned short year, month, day, hour, minute, second;
    unsigned int microsecond;
} ScePspDateTime;
u32 sceRtcGetTickResolution(void);
int sceRtcGetCurrentTick(u64 *tick);
int sceRtcGetTick(const ScePspDateTime *date, u64 *tick);
#endif
