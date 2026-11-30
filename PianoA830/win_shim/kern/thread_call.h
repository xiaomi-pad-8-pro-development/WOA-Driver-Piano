#pragma once
#include <IOKit/IOTypes.h>
struct thread_call;
typedef struct thread_call *thread_call_t;
typedef void *thread_call_param_t;
enum {
    THREAD_CALL_PRIORITY_KERNEL_HIGH = 1,
    THREAD_CALL_OPTIONS_ONCE = 1,
};
#ifdef __cplusplus
extern "C" {
#endif
thread_call_t thread_call_allocate_with_options(void (*func)(void *, void *), void *param0, unsigned pri, unsigned opts);
bool thread_call_enter(thread_call_t call);
bool thread_call_enter_delayed(thread_call_t call, uint64_t deadline);
bool thread_call_cancel(thread_call_t call);
bool thread_call_free(thread_call_t call);
bool thread_call_cancel_wait(thread_call_t call);
#ifdef __cplusplus
}
#endif
