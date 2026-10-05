#include "probe_support.h"
#include <string.h>
int probe_fixture_init(JamesDSPLib *dsp, float rate) {
    memset(dsp, 0, sizeof(*dsp));
    if (pthread_mutex_init(&dsp->m_in_processing, NULL)) return 0;
    dsp->isMutexSuccess = 1;
    dsp->fs = dsp->trueSampleRate = rate;
    LiveProgConstructor(dsp);
    if (!dsp->eel.vm) { pthread_mutex_destroy(&dsp->m_in_processing); return 0; }
    return 1;
}
int probe_fixture_prepare(JamesDSPLib *dsp, size_t capacity) {
    if (!capacity || capacity > 2147483647 || dsp->tmpBuffer[0] || dsp->tmpBuffer[1]) return 0;
    dsp->tmpBuffer[0] = calloc(capacity, sizeof(float));
    dsp->tmpBuffer[1] = calloc(capacity, sizeof(float));
    if (!dsp->tmpBuffer[0] || !dsp->tmpBuffer[1]) {
        free(dsp->tmpBuffer[0]); free(dsp->tmpBuffer[1]);
        dsp->tmpBuffer[0] = dsp->tmpBuffer[1] = NULL; return 0;
    }
    dsp->blockSize = dsp->blockSizeMax = (int)capacity;
    return 1;
}
void probe_fixture_destroy(JamesDSPLib *dsp) {
    LiveProgDestructor(dsp);
    free(dsp->tmpBuffer[0]); free(dsp->tmpBuffer[1]);
    pthread_mutex_destroy(&dsp->m_in_processing);
}
typedef struct { const char *name; float *output; int found; } Observation;
static int32_t observe(const char *name, float *value, void *opaque) {
    Observation *o = opaque;
    if (!strcmp(name, o->name)) { *o->output = *value; o->found = 1; return 0; }
    return 1;
}
int probe_observe_variable(JamesDSPLib *dsp, const char *name, float *value) {
    Observation o = {name, value, 0};
    NSEEL_VM_enumallvars(dsp->eel.vm, observe, &o);
    return o.found;
}
