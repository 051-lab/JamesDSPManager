#include "Effects/liveprogBank.h"
#include "Effects/eel2/numericSys/FilterDesign/polyphaseFilterbank.h"
#include "audio_allocation_monitor.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#c);exit(1); } } while (0)
/* An aligned native reference catches lost header updates and incorrect RAM
 * tail pointers, in addition to UBSan catching the original misaligned access. */
static void exercise(unsigned N, int offset, int stereo) {
 size_t bytes=getMemSizeWarpedPFB(N,3);
 WarpedPFB *a=calloc(1,bytes), *b=calloc(1,bytes); CHECK(a&&b);
 initWarpedPFB(a,48000,N,3);assignPtrWarpedPFB(b,N,3);
 changeWarpingFactorWarpedPFB(a,48000,.75f);
 unsigned length;float *phase=getPhaseCorrFilterWarpedPFB(a,.5f,&length);
 char source[2048],error[256];
 snprintf(source,sizeof(source),
 "@init\nbase=%d;used=InitPolyphaseFilterbank(srate,%u,3,base%s);"
 "PolyphaseFilterbankChangeWarpingFactor(base,srate,.75);"
 "len=PolyphaseFilterbankGetPhaseCorrector(base,.5,10000);"
 "PolyphaseFilterbankGetDecimationFactor(base,12000);sk0=12000[0];sklast=12000[%u-1];phase0=10000[0];phaselast=10000[len-1];\n@sample\n%s\n",
 offset,N,stereo?",second":"",N,
 stereo?"PolyphaseFilterbankAnalysisStereo(base,second,13000,14000,15000,spl0,spl1);PolyphaseFilterbankSynthesisStereo(base,second,13000,14000,spl0,spl1);":
 "PolyphaseFilterbankAnalysisMono(base,13000,15000,spl0);spl0=PolyphaseFilterbankSynthesisMono(base,13000);spl1=0;");
 LiveProgBank *bank=LiveProgBankCreate(1,48000);CHECK(bank);
 CHECK(LiveProgBankLoad(bank,0,source,error,sizeof(error))==1);CHECK(LiveProgBankSetEnabled(bank,0,1));
 float value;CHECK(LiveProgBankGetVariable(bank,0,"used",&value));CHECK(value==(float)bytes);
 CHECK(LiveProgBankGetVariable(bank,0,"len",&value));CHECK(value==(float)length);
 CHECK(LiveProgBankGetVariable(bank,0,"sk0",&value));CHECK(value==a->Sk[0]);
 CHECK(LiveProgBankGetVariable(bank,0,"sklast",&value));CHECK(value==a->Sk[N-1]);
 CHECK(LiveProgBankGetVariable(bank,0,"phase0",&value));CHECK(fabsf(value-phase[0])<1e-6f);
 CHECK(LiveProgBankGetVariable(bank,0,"phaselast",&value));CHECK(fabsf(value-phase[length-1])<1e-6f);
 free(phase);
 for(int block=0;block<8;block++) {
  float left[32],right[32],expectedL[32],expectedR[32];
  for(int i=0;i<32;i++) {
   left[i]=(block==0&&i==0)?1.f:0.f;right[i]=(block==0&&i==3)?-.5f:0.f;
   float bandsL[96],bandsR[96],counter[96];
   if(stereo) {
    analysisWarpedPFBStereo(a,b,&left[i],&right[i]);
    getSubbandDatWarpedPFBStereo(a,b,bandsL,bandsR,counter);
    writeSubbandDatWarpedPFBStereo(a,b,bandsL,bandsR);
    synthesisWarpedPFBStereo(a,b,&expectedL[i],&expectedR[i]);
   } else {
    analysisWarpedPFB(a,left[i]);getSubbandDatWarpedPFB(a,bandsL,counter);
    writeSubbandDatWarpedPFB(a,bandsL);expectedL[i]=synthesisWarpedPFB(a);expectedR[i]=0;
   }
  }
  audio_allocation_begin();int result=LiveProgBankProcessSlot(bank,0,left,right,32);
  AudioAllocationCounts calls=audio_allocation_end();CHECK(result==LIVEPROG_PROCESS_PROCESSED);
  CHECK(!calls.mallocCalls&&!calls.callocCalls&&!calls.reallocCalls&&!calls.alignedAllocCalls&&!calls.posixMemalignCalls&&!calls.strdupCalls&&!calls.freeCalls);
  for(int i=0;i<32;i++){CHECK(isfinite(left[i])&&isfinite(right[i]));CHECK(fabsf(left[i]-expectedL[i])<1e-6f);CHECK(fabsf(right[i]-expectedR[i])<1e-6f);}
 }
 LiveProgBankDestroy(bank);free(a);free(b);
}
int main(void) {
 CHECK(audio_allocation_self_test()==0);
 for(unsigned N=2;N<=5;N+=3)for(int offset=0;offset<=1;offset++)for(int stereo=0;stereo<=1;stereo++)exercise(N,offset,stereo);
 puts("PFB mono/stereo alignment, native reference, state continuity and allocation passed");return 0;
}
