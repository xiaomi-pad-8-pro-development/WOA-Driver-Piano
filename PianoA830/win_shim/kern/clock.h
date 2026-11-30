#pragma once
#include <stdint.h>
#define NSEC_PER_USEC 1000ULL
#define NSEC_PER_MSEC 1000000ULL
#define NSEC_PER_SEC 1000000000ULL
#ifdef __cplusplus
extern "C" {
#endif
uint64_t mach_absolute_time(void);
void clock_get_uptime(uint64_t *result);
void absolutetime_to_nanoseconds(uint64_t abstime, uint64_t *result);
void nanoseconds_to_absolutetime(uint64_t nanoseconds, uint64_t *result);
void delay_for_interval(uint32_t interval, uint32_t scale);
#ifdef __cplusplus
}
#endif
