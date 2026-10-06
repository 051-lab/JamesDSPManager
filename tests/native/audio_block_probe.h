#ifndef JDSP_AUDIO_BLOCK_PROBE_H
#define JDSP_AUDIO_BLOCK_PROBE_H
#include <stddef.h>
#include <stdio.h>
/* Observation only: source and inputs, never expected outcomes. */
int audio_block_probe_run(const char *source,size_t capacity,size_t frames,float left,float right,FILE *output);
#endif
