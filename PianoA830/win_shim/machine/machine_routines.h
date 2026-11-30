#pragma once
#include <stdbool.h>
static inline bool ml_set_interrupts_enabled(bool e) { (void)e; return true; }
static inline bool ml_at_interrupt_context(void) { return false; }
