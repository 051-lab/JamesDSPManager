#ifndef JDSP_PROBE_SUPPORT_H
#define JDSP_PROBE_SUPPORT_H
#include "jdsp_header.h"
#include <stdio.h>
#include <stdlib.h>
#define PROBE_REQUIRE(condition) do { if (!(condition)) { fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); exit(EXIT_FAILURE); } } while (0)
int probe_fixture_init(JamesDSPLib *dsp, float rate);
int probe_fixture_prepare(JamesDSPLib *dsp, size_t capacity);
void probe_fixture_destroy(JamesDSPLib *dsp);
int probe_observe_variable(JamesDSPLib *dsp, const char *name, float *value);
LiveProgSlotInfo probe_slot_info(JamesDSPLib *dsp);
#endif
