#ifndef JDSP_LIVEPROG_ENGINE_BRIDGE_H
#define JDSP_LIVEPROG_ENGINE_BRIDGE_H
#include "liveprogRuntime.h"
#ifdef __cplusplus
extern "C" {
#endif
struct dspsys;
typedef struct LiveProgEngineBridge LiveProgEngineBridge;
/* Control caller excludes processing during attachment/detachment and stops
 * future callers before final destruction. Runtime is borrowed, not consumed.
 * Attachment requires an unloaded legacy slot and matching native format.
 * All host effect operations take control admission. Engine format changes use
 * the engine setters; legacy EEL controls are rejected/ignored while attached. */
LiveProgRuntimeResult JamesDSPAttachLiveprogRuntime(struct dspsys *,LiveProgRuntime *);
LiveProgRuntimeResult JamesDSPDetachLiveprogRuntime(struct dspsys *);
/* Processing admission is one nonblocking attempt; nested engine wrappers on
 * the same thread reuse its lease. Leave never reclaims a program or joins. */
int LiveProgEngineEnter(struct dspsys *);
void LiveProgEngineLeave(struct dspsys *);
void LiveProgEngineProcess(struct dspsys *,size_t);
/* Internal engine control operations serialize externally; BUSY is retried off
 * processing. Nested control wrappers on one thread reuse their admission. */
LiveProgRuntimeResult LiveProgEngineControlEnter(struct dspsys *);
void LiveProgEngineControlLeave(struct dspsys *);
LiveProgRuntimeResult LiveProgEngineConfigure(struct dspsys *,float,size_t,int);
void LiveProgEngineSetDirectPolicy(struct dspsys *,int);
int LiveProgEngineGetDirectPolicy(struct dspsys *);
#ifdef __cplusplus
}
#endif
#endif
