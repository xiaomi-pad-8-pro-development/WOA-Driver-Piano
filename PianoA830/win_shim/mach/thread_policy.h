#pragma once
#include <IOKit/IOTypes.h>
typedef int integer_t;
typedef struct { integer_t importance; } thread_precedence_policy_data_t;
typedef int *thread_policy_t;
#define THREAD_PRECEDENCE_POLICY 2
#define THREAD_PRECEDENCE_POLICY_COUNT 1
static inline kern_return_t thread_policy_set(void *t, unsigned f, thread_policy_t p, unsigned c) {
    (void)t; (void)f; (void)p; (void)c; return 0;
}
