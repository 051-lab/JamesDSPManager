#include "probe_support.h"
#include "Effects/liveprogRuntime.h"
#include "Effects/eel2/numericSys/FilterDesign/polyphaseASRC.h"
#include <math.h>
#include <string.h>
static float variable(LiveProgRuntime *r,const char *name){float value;PROBE_REQUIRE(LiveProgRuntimeGetVariable(r,0,name,&value)==LIVEPROG_RUNTIME_OK);return value;}
static void run(float initial,float target,unsigned failure,unsigned *attempts){
 JamesDSPLib *d=calloc(1,sizeof(*d));PROBE_REQUIRE(d);JamesDSPInit(d,64,initial);PROBE_REQUIRE(d->tmpBuffer[0]);JLimiterSetEnabled(d,0);
 LiveProgRuntimeFormat format={d->fs,d->workChannelCapacity,2};LiveProgRuntime *r=LiveProgRuntimeCreate(1,&format);PROBE_REQUIRE(r);
 PROBE_REQUIRE(JamesDSPAttachLiveprogRuntime(d,r)==LIVEPROG_RUNTIME_OK);
 LiveProgCandidate *c=NULL;LiveProgDiagnostic diagnostic;
 PROBE_REQUIRE(LiveProgRuntimePrepareWithDiagnostic(r,0,"@init\nhistory=7;\n@slider\ngain=.5;\n@sample\nhistory+=1;spl0*=gain;spl1*=gain;",&c,&diagnostic)==LIVEPROG_RUNTIME_OK);
 PROBE_REQUIRE(LiveProgRuntimePublish(r,&c)==LIVEPROG_RUNTIME_OK && LiveProgRuntimeSetEnabled(r,0,1)==LIVEPROG_RUNTIME_OK);
 float *old=d->tmpBuffer[0];float oldRate=d->fs;size_t oldCapacity=d->workChannelCapacity;
 SRCResampler oldFilter=d->asrc[0].polyphaseDecimator;
 PSRCFailAllocationAfterForTests(failure);JamesDSPSetSampleRate(d,target,0);*attempts=PSRCAllocationAttemptsForTests();PSRCFailAllocationAfterForTests(0);
 LiveProgRuntimeInfo info;PROBE_REQUIRE(LiveProgRuntimeGetInfo(r,&info)==LIVEPROG_RUNTIME_OK);
 if(failure){
  PROBE_REQUIRE(*attempts>=failure && d->trueSampleRate==initial && d->fs==oldRate && d->tmpBuffer[0]==old && d->workChannelCapacity==oldCapacity);
  PROBE_REQUIRE(info.format.effectiveRate==oldRate && info.format.frameCapacity==oldCapacity && variable(r,"history")==7);
  PROBE_REQUIRE(d->asrc[0].polyphaseDecimator.history==oldFilter.history && d->asrc[0].polyphaseDecimator.pfb==oldFilter.pfb);
 }else PROBE_REQUIRE(d->trueSampleRate==target && info.format.effectiveRate==d->fs && info.format.frameCapacity==d->workChannelCapacity);
 float data[130];for(unsigned n=0;n<20;n++){data[0]=123;data[129]=456;for(unsigned i=1;i<129;i++)data[i]=.2f;d->processFloatMultiplexd(d,data+1,data+1,64);}
 PROBE_REQUIRE(data[0]==123 && data[129]==456);for(unsigned i=1;i<129;i++)PROBE_REQUIRE(isfinite(data[i]) && fabsf(data[i]-.1f)<1e-3f);
 PROBE_REQUIRE(JamesDSPDetachLiveprogRuntime(d)==LIVEPROG_RUNTIME_OK);PROBE_REQUIRE(LiveProgRuntimeBeginClose(r)==LIVEPROG_RUNTIME_OK && LiveProgRuntimeDestroy(&r)==LIVEPROG_RUNTIME_OK);
 JamesDSPFree(d);free(d);
}
static void startup(float rate,unsigned failure,unsigned *attempts){
 JamesDSPLib *d=calloc(1,sizeof(*d));PROBE_REQUIRE(d);
 PSRCFailAllocationAfterForTests(failure);JamesDSPInit(d,64,rate);*attempts=PSRCAllocationAttemptsForTests();PSRCFailAllocationAfterForTests(0);
 if(failure)PROBE_REQUIRE(*attempts>=failure && !d->tmpBuffer[0]);
 else PROBE_REQUIRE(d->tmpBuffer[0] && d->enableASRC);
 JamesDSPFree(d);free(d);
}
int main(int argc,char **argv){
 if(argc>1 && !strcmp(argv[1],"--intentional-failure"))PROBE_REQUIRE(0);
 SRCResampler invalid,zero={0};memset(&invalid,0x55,sizeof(invalid));
 PROBE_REQUIRE(!psrc_generate_checked(&invalid,20000000,1,2,.99,1) && !memcmp(&invalid,&zero,sizeof(invalid)));
 PROBE_REQUIRE(!psrc_generate_checked(&invalid,0,1,32,.99,1) && !memcmp(&invalid,&zero,sizeof(invalid)));
 JamesDSPGlobalMemoryAllocation();
 const float routes[][2]={{48000,22050},{48000,96000},{22050,96000}};
 for(unsigned route=0;route<3;route++){
  unsigned total=0;run(routes[route][0],routes[route][1],0,&total);PROBE_REQUIRE(total>0 && total<64);
  for(unsigned failure=1;failure<=total;failure++){unsigned attempts;run(routes[route][0],routes[route][1],failure,&attempts);}
 }
 for(unsigned route=0;route<2;route++){
  float rate=route?96000:22050;unsigned total;startup(rate,0,&total);PROBE_REQUIRE(total>0 && total<64);
  for(unsigned failure=1;failure<=total;failure++){unsigned attempts;startup(rate,failure,&attempts);}
 }
 JamesDSPGlobalMemoryDeallocation();return 0;
}
