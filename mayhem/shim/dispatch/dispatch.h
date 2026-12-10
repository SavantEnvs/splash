// Linux stand-in for <dispatch/dispatch.h>: only the memory-pressure constants MemoryGovernor reads.
#pragma once
#define DISPATCH_MEMORYPRESSURE_NORMAL 0x01
#define DISPATCH_MEMORYPRESSURE_WARN 0x02
#define DISPATCH_MEMORYPRESSURE_CRITICAL 0x04
