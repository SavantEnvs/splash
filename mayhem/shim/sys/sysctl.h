// Linux stand-in for <sys/sysctl.h>: sysctlbyname always fails (no Darwin sysctl names).
#pragma once
#include <stddef.h>
static inline int sysctlbyname(const char *, void *, size_t *, void *, size_t) { return -1; }
