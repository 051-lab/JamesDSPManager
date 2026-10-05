#include "Effects/liveprogRuntime.h"
int main(void) { LiveProgRuntimeFormat format={48000.0f,77,2};LiveProgRuntimeInfo info={4,{48000.0f,77,2},1};return format.channels!=info.format.channels; }
