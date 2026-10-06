#ifndef JDSP_AUDIO_ALLOCATION_MONITOR_H
#define JDSP_AUDIO_ALLOCATION_MONITOR_H
#include <stdint.h>
typedef struct { uint64_t mallocCalls,callocCalls,reallocCalls,alignedAllocCalls,posixMemalignCalls,strdupCalls,freeCalls; } AudioAllocationCounts;
void audio_allocation_begin(void);
AudioAllocationCounts audio_allocation_end(void);
int audio_allocation_self_test(void);
#endif
