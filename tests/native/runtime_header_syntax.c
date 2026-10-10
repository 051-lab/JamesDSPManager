#include "Effects/liveprogRuntime.h"
#include "Effects/liveprogDiagnostic.h"
typedef LiveProgRuntimeResult (*CopySignature)(LiveProgRuntime *,unsigned int,LiveProgVariableSnapshot *,size_t,size_t *);
_Static_assert(_Generic(&LiveProgRuntimeCopyVariables,CopySignature:1,default:0),"snapshot signature");
_Static_assert(sizeof(((LiveProgVariableSnapshot *)0)->name)==129,"owned bounded name");
int main(void) { LiveProgRuntimeFormat format={48000.0f,77,2};LiveProgRuntimeInfo info={4,{48000.0f,77,2},1};LiveProgAudioBlock block={0};LiveProgProcessingStats stats={0};LiveProgDiagnostic diagnostic={0};return diagnostic.sourceLine || format.channels!=info.format.channels || block.frames || stats.overflowBlockCount; }
