#include "probe_support.h"
#include <string.h>
int probe_fixture_init(JamesDSPLib *dsp, float rate) {
    memset(dsp, 0, sizeof(*dsp));
    if (pthread_mutex_init(&dsp->m_in_processing, NULL)) return 0;
    dsp->isMutexSuccess = 1;
    dsp->fs = dsp->trueSampleRate = rate;
    LiveProgConstructor(dsp);
    if (!dsp->liveprogBank) { pthread_mutex_destroy(&dsp->m_in_processing); return 0; }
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
int probe_observe_variable(JamesDSPLib *dsp, const char *name, float *value) {
    return LiveProgBankGetVariable(dsp->liveprogBank,0,name,value);
}
LiveProgSlotInfo probe_slot_info(JamesDSPLib *dsp) {
    LiveProgSlotInfo info;
    PROBE_REQUIRE(LiveProgBankGetSlotInfo(dsp->liveprogBank,0,&info));
    return info;
}
