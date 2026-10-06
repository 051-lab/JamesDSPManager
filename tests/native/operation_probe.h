#ifndef JDSP_OPERATION_PROBE_H
#define JDSP_OPERATION_PROBE_H
#include <stdio.h>
/* Observation-only test adapter. Expectations never enter this protocol. */
int operation_probe_run(FILE *request,const char *sourceDirectory,FILE *output);
#endif
