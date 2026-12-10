// Linux stand-ins for the few Darwin clock/stat names splash's portable C++ uses.
// Force-included (-include) by mayhem/build.sh only; upstream sources are untouched.
#pragma once
#ifdef __cplusplus
#include <cstdint>
#include <ctime>
#else
#include <stdint.h>
#include <time.h>
#endif
#include <sys/stat.h>
#ifndef CLOCK_UPTIME_RAW
#define CLOCK_UPTIME_RAW CLOCK_MONOTONIC
#endif
static inline uint64_t clock_gettime_nsec_np(clockid_t id) {
  struct timespec ts;
  if (clock_gettime(id, &ts) != 0)
    return 0;
  return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}
#define st_mtimespec st_mtim
// Darwin's F_NOCACHE (bypass the unified buffer cache) has no Linux fcntl. WeightSource calls
// fcntl(fd, F_NOCACHE, 1) and fails the open on error; F_SETFD with 1 re-sets FD_CLOEXEC, which
// the fd already has (O_CLOEXEC), and returns 0 -- reads then go through the page cache.
#include <fcntl.h>
#ifndef F_NOCACHE
#define F_NOCACHE F_SETFD
#endif
