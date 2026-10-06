#define _POSIX_C_SOURCE 200809L
#include "audio_allocation_monitor.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
static _Thread_local int enabled;
static _Thread_local AudioAllocationCounts counts;
static void count(uint64_t *n) { if(enabled && *n<UINT64_MAX) ++*n; }
void *__real_malloc(size_t);
void *__real_calloc(size_t,size_t);
void *__real_realloc(void *,size_t);
void *__real_aligned_alloc(size_t,size_t);
int __real_posix_memalign(void **,size_t,size_t);
char *__real_strdup(const char *);
void __real_free(void *);
void *__wrap_malloc(size_t n) { count(&counts.mallocCalls);return __real_malloc(n); }
void *__wrap_calloc(size_t n,size_t s) { count(&counts.callocCalls);return __real_calloc(n,s); }
void *__wrap_realloc(void *p,size_t n) { count(&counts.reallocCalls);return __real_realloc(p,n); }
void *__wrap_aligned_alloc(size_t a,size_t n) { count(&counts.alignedAllocCalls);return __real_aligned_alloc(a,n); }
int __wrap_posix_memalign(void **p,size_t a,size_t n) { count(&counts.posixMemalignCalls);return __real_posix_memalign(p,a,n); }
char *__wrap_strdup(const char *s) { count(&counts.strdupCalls);return __real_strdup(s); }
void __wrap_free(void *p) { count(&counts.freeCalls);__real_free(p); }
void audio_allocation_begin(void) { counts=(AudioAllocationCounts){0};enabled=1; }
AudioAllocationCounts audio_allocation_end(void) { enabled=0;return counts; }
int audio_allocation_self_test(void) {
    /* Volatile calls prevent Release from deleting the positive control. */
    void *(*volatile allocate)(size_t,size_t)=calloc;
    void (*volatile release)(void *)=free;
    audio_allocation_begin();void *p=allocate(1,8);release(p);
    AudioAllocationCounts c=audio_allocation_end();return !p || c.callocCalls!=1 || c.freeCalls!=1;
}
