#include "Effects/liveprogRuntime.h"
int main(void) { LiveProgRuntimeFormat format={48000.0f,77,2};LiveProgRuntimeInfo info={4,{48000.0f,77,2},1};LiveProgAudioBlock block={0};LiveProgProcessingStats stats={0};return format.channels!=info.format.channels || block.frames || stats.overflowBlockCount; }
