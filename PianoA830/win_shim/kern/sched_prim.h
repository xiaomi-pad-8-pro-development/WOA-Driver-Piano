#pragma once
#include <stdint.h>
enum {
    THREAD_WAITING = -1,
    THREAD_AWAKENED = 0,
    THREAD_TIMED_OUT = 1,
    THREAD_INTERRUPTED = 2,
    THREAD_RESTART = 3,
    THREAD_ABORTSAFE = 2,
};
typedef int wait_result_t;
typedef const void *event_t;
typedef int (*thread_continue_t)(void *, wait_result_t);
#define THREAD_CONTINUE_NULL ((thread_continue_t)0)
#ifdef __cplusplus
extern "C" {
#endif
wait_result_t assert_wait_deadline(event_t event, int interruptible, uint64_t deadline);
wait_result_t assert_wait_timeout(event_t event, int interruptible, uint32_t interval, uint32_t scale_factor);
wait_result_t thread_block(thread_continue_t cont);
int clear_wait(void *thread, wait_result_t result);
void thread_wakeup(event_t event);
#ifdef __cplusplus
}
#endif
