#include "Effects/liveprogRuntime.h"
#include "Effects/liveprogDiagnostic.h"
int main(void) { LiveProgRuntimeFormat format={48000.0f,77,2};LiveProgRuntimeInfo info={4,{48000.0f,77,2},1};LiveProgAudioBlock block={0};LiveProgProcessingStats stats={0};LiveProgDiagnostic diagnostic={0};return diagnostic.sourceLine || format.channels!=info.format.channels || block.frames || stats.overflowBlockCount; }
