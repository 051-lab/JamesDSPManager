#include "probe_support.h"
#include <math.h>
#include <stdint.h>
#include <string.h>
extern void JamesDSPProcess(JamesDSPLib *dsp, size_t frames);
int main(void) {
    JamesDSPGlobalMemoryAllocation();
    const float rates[]={44100,48000,96000};
    for (int repeat=0;repeat<2;repeat++) for (int r=0;r<3;r++) {
        JamesDSPLib *dsp=calloc(1,sizeof(*dsp));
        PROBE_REQUIRE(dsp);
        for (int ch=0;ch<2;ch++)
            PROBE_REQUIRE((uintptr_t)&dsp->sterEnh.subband[ch] % _Alignof(WarpedPFB) == 0);
        JamesDSPInit(dsp,77,rates[r]);
        PROBE_REQUIRE(dsp->isMutexSuccess && dsp->tmpBuffer[0] && dsp->tmpBuffer[1]);
        StereoEnhancementSetParam(dsp,0.6f);
        StereoEnhancementEnable(dsp);
        for (int impulse=0;impulse<2;impulse++) {
            memset(dsp->tmpBuffer[0],0,77*sizeof(float));
            memset(dsp->tmpBuffer[1],0,77*sizeof(float));
            if (impulse) { dsp->tmpBuffer[0][0]=0.2f; dsp->tmpBuffer[1][0]=-0.1f; }
            JamesDSPProcess(dsp,77);
            for (int i=0;i<77;i++) {
                PROBE_REQUIRE(isfinite(dsp->tmpBuffer[0][i]));
                PROBE_REQUIRE(isfinite(dsp->tmpBuffer[1][i]));
            }
        }
        JamesDSPFree(dsp); free(dsp);
    }
    JamesDSPGlobalMemoryDeallocation();
    return 0;
}
