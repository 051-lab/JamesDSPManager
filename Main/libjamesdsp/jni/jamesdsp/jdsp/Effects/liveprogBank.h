#ifndef JDSP_LIVEPROG_BANK_H
#define JDSP_LIVEPROG_BANK_H
#include <stddef.h>
#include "liveprogDiagnostic.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Caller serializes ALL access to each bank, including getters, and permits at
 * most one processing call per bank. Stop processing before destroy; callers
 * also complete script-created workers before releasing their VM lifetime.
 * The runtime serializes actual EEL compile/free calls across banks. It does
 * not guard VM execution or make arbitrary interpreter builtins concurrent.
 * Dynamic script compilation can allocate and wait during processing.
 * NSEEL_getstats' legacy pointer requires quiescent compiler access.
 * No automatic slot chain or concurrent publication guarantee.
 * Processing requires valid stereo storage of at least frames elements. */
typedef struct LiveProgBank LiveProgBank;
typedef enum { LIVEPROG_PARAMETER_REJECTED=0, LIVEPROG_PARAMETER_APPLIED=1,
               LIVEPROG_PARAMETER_RELOAD_REQUIRED=2 } LiveProgParameterResult;
typedef enum { LIVEPROG_PROCESS_REJECTED=-1, LIVEPROG_PROCESS_BYPASSED=0,
               LIVEPROG_PROCESS_PROCESSED=1 } LiveProgProcessResult;
enum { LIVEPROG_LOAD_INVALID_ARGUMENT=-9, LIVEPROG_LOAD_UNSUPPORTED_SECTION=-8 };
typedef struct { int loaded,enabled; size_t variableCount,overrideCount;
                 float effectiveRate; } LiveProgSlotInfo;
LiveProgBank *LiveProgBankCreate(unsigned int slotCount,float effectiveRate);
void LiveProgBankDestroy(LiveProgBank *bank);
unsigned int LiveProgBankSlotCount(const LiveProgBank *bank);
int LiveProgBankLoad(LiveProgBank *bank,unsigned int slot,const char *source,char *errorBuffer,size_t errorBufferSize);
int LiveProgBankLoadWithDiagnostic(LiveProgBank *bank,unsigned int slot,const char *source,LiveProgDiagnostic *diagnostic);
int LiveProgBankSetEnabled(LiveProgBank *bank,unsigned int slot,int enabled);
LiveProgParameterResult LiveProgBankSetParameter(LiveProgBank *bank,unsigned int slot,const char *name,float value);
int LiveProgBankRefreshRate(LiveProgBank *bank,float effectiveRate,int force);
LiveProgProcessResult LiveProgBankProcessSlot(LiveProgBank *bank,unsigned int slot,float *left,float *right,size_t frames);
int LiveProgBankGetSlotInfo(const LiveProgBank *bank,unsigned int slot,LiveProgSlotInfo *info);
int LiveProgBankGetVariable(const LiveProgBank *bank,unsigned int slot,const char *name,float *value);
#ifdef JDSP_TEST_HOOKS
void LiveProgBankFailInitializationAfterForTests(unsigned int completedSlots);
void LiveProgFailNextOverrideAllocationForTests(void);
#endif
#ifdef __cplusplus
}
#endif
#endif
