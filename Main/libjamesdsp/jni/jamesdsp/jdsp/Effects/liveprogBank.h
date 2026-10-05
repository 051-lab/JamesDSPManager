#ifndef JDSP_LIVEPROG_BANK_H
#define JDSP_LIVEPROG_BANK_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Caller excludes control from processing and stops processing before destroy.
 * Serialize VM creation, compilation and destruction across all banks until
 * the runtime-owned compiler policy is implemented. No automatic slot chain.
 * Processing requires valid stereo storage of at least frames elements. */
typedef struct LiveProgBank LiveProgBank;
typedef enum { LIVEPROG_PARAMETER_REJECTED=0, LIVEPROG_PARAMETER_APPLIED=1,
               LIVEPROG_PARAMETER_RELOAD_REQUIRED=2 } LiveProgParameterResult;
typedef enum { LIVEPROG_PROCESS_REJECTED=-1, LIVEPROG_PROCESS_BYPASSED=0,
               LIVEPROG_PROCESS_PROCESSED=1 } LiveProgProcessResult;
enum { LIVEPROG_LOAD_INVALID_ARGUMENT=-9 };
typedef struct { int loaded,enabled; size_t variableCount,overrideCount;
                 float effectiveRate; } LiveProgSlotInfo;
LiveProgBank *LiveProgBankCreate(unsigned int slotCount,float effectiveRate);
void LiveProgBankDestroy(LiveProgBank *bank);
unsigned int LiveProgBankSlotCount(const LiveProgBank *bank);
int LiveProgBankLoad(LiveProgBank *bank,unsigned int slot,const char *source,char *errorBuffer,size_t errorBufferSize);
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
