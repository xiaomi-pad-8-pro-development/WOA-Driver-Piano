#pragma once
static inline void proc_name(int pid, char *buf, int size) { (void)pid; if (buf && size > 0) buf[0] = 0; }
static inline int proc_selfpid(void) { return 0; }
