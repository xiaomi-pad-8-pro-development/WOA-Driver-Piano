#pragma once
#include <IOKit/IOTypes.h>
#include <kern/sched_prim.h>
typedef void *thread_t;
#ifdef __cplusplus
extern "C" {
#endif
thread_t current_thread(void);
void thread_deallocate(thread_t t);
IOReturn kernel_thread_start(void (*f)(void *, int), void *arg, thread_t *t);
#ifdef __cplusplus
}
#endif
