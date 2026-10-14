#include "probe_support.h"
#include "Effects/liveprogRuntime.h"
#include <math.h>
#include <string.h>
#include "audio_allocation_monitor.h"
static const char *source="@init\ngain=.5;history=0;\n@slider\ncoefficient=gain;\n@block\nactive_gain=coefficient;\n@sample\nhistory+=1;spl0*=active_gain;spl1*=active_gain;";
static LiveProgRuntime *runtime(void){LiveProgRuntimeFormat format={48000,64,2};LiveProgRuntime *r=LiveProgRuntimeCreate(1,&format);PROBE_REQUIRE(r);return r;}
static void load(LiveProgRuntime *r,const char *text,int expected){LiveProgCandidate *c=NULL;int code;char error[256];LiveProgRuntimeResult result=LiveProgRuntimePrepare(r,0,text,&c,&code,error,sizeof(error));PROBE_REQUIRE((result==LIVEPROG_RUNTIME_OK)==expected);if(expected){PROBE_REQUIRE(LiveProgRuntimePublish(r,&c)==LIVEPROG_RUNTIME_OK);PROBE_REQUIRE(!c);size_t reclaimed;PROBE_REQUIRE(LiveProgRuntimeReclaim(r,&reclaimed)==LIVEPROG_RUNTIME_OK);PROBE_REQUIRE(LiveProgRuntimeSetEnabled(r,0,1)==LIVEPROG_RUNTIME_OK);}else PROBE_REQUIRE(!c);}
static JamesDSPLib *engine(void){JamesDSPLib *d=calloc(1,sizeof(*d));PROBE_REQUIRE(d);JamesDSPInit(d,64,48000);PROBE_REQUIRE(d->isMutexSuccess && d->tmpBuffer[0]);JLimiterSetEnabled(d,0);return d;}
static void output(JamesDSPLib *d,float gain){float input[128],out[130];for(unsigned i=0;i<128;i++)input[i]=(i%2)?-.4f:.2f;out[0]=123;out[129]=456;d->processFloatMultiplexd(d,input,out+1,64);PROBE_REQUIRE(out[0]==123 && out[129]==456);for(unsigned i=0;i<128;i++)PROBE_REQUIRE(fabsf(out[i+1]-input[i]*gain)<1e-5f);}
static void close_runtime(LiveProgRuntime **r){PROBE_REQUIRE(LiveProgRuntimeBeginClose(*r)==LIVEPROG_RUNTIME_OK);PROBE_REQUIRE(LiveProgRuntimeDestroy(r)==LIVEPROG_RUNTIME_OK);}
static void test_shared_gain_bypass_invalid_and_borrowed_ownership(void){JamesDSPLib *d=engine();LiveProgRuntime *r=runtime();load(r,source,1);PROBE_REQUIRE(JamesDSPAttachLiveprogRuntime(d,r)==LIVEPROG_RUNTIME_OK);PROBE_REQUIRE(!d->liveprogEnabled);output(d,.5f);char legacyError[256];PROBE_REQUIRE(LiveProgStringParser(d,(char*)source,legacyError,sizeof(legacyError))<0);output(d,.5f);load(r,"@sample\nspl0=;",0);output(d,.5f);PROBE_REQUIRE(LiveProgRuntimeSetEnabled(r,0,0)==LIVEPROG_RUNTIME_OK);output(d,1);PROBE_REQUIRE(LiveProgRuntimeSetEnabled(r,0,1)==LIVEPROG_RUNTIME_OK);output(d,.5f);PROBE_REQUIRE(JamesDSPDetachLiveprogRuntime(d)==LIVEPROG_RUNTIME_OK);output(d,1);JamesDSPFree(d);free(d);LiveProgRuntimeInfo info;PROBE_REQUIRE(LiveProgRuntimeGetInfo(r,&info)==LIVEPROG_RUNTIME_OK);close_runtime(&r);}
static void test_legacy_and_rejected_attachment(void){JamesDSPLib *d=engine();char error[256];PROBE_REQUIRE(LiveProgStringParser(d,(char*)source,error,sizeof(error))>0);LiveProgEnable(d);output(d,.5f);LiveProgRuntime *r=runtime();PROBE_REQUIRE(JamesDSPAttachLiveprogRuntime(d,r)==LIVEPROG_RUNTIME_REJECTED);output(d,.5f);JamesDSPFree(d);free(d);close_runtime(&r);}
static void test_free_does_not_destroy_borrowed_runtime(void){JamesDSPLib *d=engine();LiveProgRuntime *r=runtime();load(r,source,1);PROBE_REQUIRE(JamesDSPAttachLiveprogRuntime(d,r)==LIVEPROG_RUNTIME_OK);output(d,.5f);JamesDSPFree(d);free(d);LiveProgRuntimeInfo info;PROBE_REQUIRE(LiveProgRuntimeGetInfo(r,&info)==LIVEPROG_RUNTIME_OK);close_runtime(&r);}
static void test_busy_bypass_and_overflow_without_callback_allocation(void){
 JamesDSPLib *d=engine();LiveProgRuntime *r=runtime();load(r,source,1);PROBE_REQUIRE(JamesDSPAttachLiveprogRuntime(d,r)==LIVEPROG_RUNTIME_OK);
 LiveProgProcessingLease *held=LiveProgProcessingLeaseCreate();PROBE_REQUIRE(held);PROBE_REQUIRE(LiveProgRuntimeTryAcquire(r,held)==LIVEPROG_RUNTIME_OK);
 audio_allocation_begin();output(d,1);AudioAllocationCounts counts=audio_allocation_end();PROBE_REQUIRE(!counts.mallocCalls && !counts.callocCalls && !counts.reallocCalls && !counts.freeCalls);
 PROBE_REQUIRE(LiveProgProcessingLeaseRelease(held)==LIVEPROG_RUNTIME_OK);PROBE_REQUIRE(LiveProgProcessingLeaseDestroy(&held)==LIVEPROG_RUNTIME_OK);
 float input[258],out[260];for(unsigned i=0;i<258;i++)input[i]=.25f;out[0]=123;out[259]=456;
 audio_allocation_begin();d->processFloatMultiplexd(d,input,out+1,129);counts=audio_allocation_end();
 PROBE_REQUIRE(!counts.mallocCalls && !counts.callocCalls && !counts.reallocCalls && !counts.freeCalls);
 PROBE_REQUIRE(d->blockSizeMax==64 && d->workChannelCapacity==64);
 PROBE_REQUIRE(out[0]==123 && out[259]==456);for(unsigned i=1;i<259;i++)PROBE_REQUIRE(out[i]==0);
 JamesDSPFree(d);free(d);close_runtime(&r);
}
static float variable(LiveProgRuntime *r,const char *name){float value;PROBE_REQUIRE(LiveProgRuntimeGetVariable(r,0,name,&value)==LIVEPROG_RUNTIME_OK);return value;}
static void test_capacity_and_direct_rate_transactions(void){
 JamesDSPLib *d=engine();LiveProgRuntime *r=runtime();load(r,source,1);PROBE_REQUIRE(JamesDSPAttachLiveprogRuntime(d,r)==LIVEPROG_RUNTIME_OK);output(d,.5f);PROBE_REQUIRE(variable(r,"history")==64);
 LiveProgParameterResult outcome;PROBE_REQUIRE(LiveProgRuntimeSetParameter(r,0,"gain",.75f,&outcome)==LIVEPROG_RUNTIME_OK && outcome==LIVEPROG_PARAMETER_APPLIED);
 JamesDSPReallocateBlock(d,128);LiveProgRuntimeInfo info;PROBE_REQUIRE(LiveProgRuntimeGetInfo(r,&info)==LIVEPROG_RUNTIME_OK);PROBE_REQUIRE(d->blockSizeMax==128 && info.format.frameCapacity==d->workChannelCapacity && d->workChannelCapacity>=128);PROBE_REQUIRE(variable(r,"history")==64);output(d,.75f);
 JamesDSPSetDirectSampleRate(d,1);JamesDSPSetSampleRate(d,96000,0);PROBE_REQUIRE(d->trueSampleRate==96000 && d->fs==96000 && !d->enableASRC);PROBE_REQUIRE(LiveProgRuntimeGetInfo(r,&info)==LIVEPROG_RUNTIME_OK && info.format.effectiveRate==96000 && info.format.frameCapacity==d->workChannelCapacity);PROBE_REQUIRE(variable(r,"history")==0 && variable(r,"gain")==.75f);output(d,.75f);
 JamesDSPSetSampleRate(d,384000,0);PROBE_REQUIRE(d->trueSampleRate==384000 && d->fs==384000 && !d->enableASRC);PROBE_REQUIRE(LiveProgRuntimeGetInfo(r,&info)==LIVEPROG_RUNTIME_OK && info.format.effectiveRate==384000);output(d,.75f);
 JamesDSPFree(d);free(d);close_runtime(&r);
}
static void *attempt_control_while_callback_held(void *opaque){JamesDSPLib *d=opaque;JamesDSPSetDirectSampleRate(d,1);JamesDSPSetSampleRate(d,96000,0);PROBE_REQUIRE(JamesDSPDetachLiveprogRuntime(d)==LIVEPROG_RUNTIME_BUSY);return NULL;}
static void test_held_callback_and_publication(void){
 JamesDSPLib *d=engine();LiveProgRuntime *r=runtime();load(r,source,1);PROBE_REQUIRE(JamesDSPAttachLiveprogRuntime(d,r)==LIVEPROG_RUNTIME_OK);
 LiveProgCandidate *candidate=NULL;int code;char error[256];PROBE_REQUIRE(LiveProgRuntimePrepare(r,0,"@sample\nspl0*=.25;spl1*=.25;",&candidate,&code,error,sizeof(error))==LIVEPROG_RUNTIME_OK);
 PROBE_REQUIRE(LiveProgEngineEnter(d));pthread_t thread;PROBE_REQUIRE(!pthread_create(&thread,NULL,attempt_control_while_callback_held,d));PROBE_REQUIRE(!pthread_join(thread,NULL));
 PROBE_REQUIRE(d->trueSampleRate==48000 && d->fs==48000 && !d->directSampleRate);PROBE_REQUIRE(LiveProgRuntimePublish(r,&candidate)==LIVEPROG_RUNTIME_BUSY && candidate);output(d,.5f);LiveProgEngineLeave(d);
 PROBE_REQUIRE(LiveProgRuntimePublish(r,&candidate)==LIVEPROG_RUNTIME_OK && !candidate);output(d,.25f);size_t reclaimed;PROBE_REQUIRE(LiveProgRuntimeReclaim(r,&reclaimed)==LIVEPROG_RUNTIME_OK && reclaimed==1);
 JamesDSPFree(d);free(d);close_runtime(&r);
}
static void test_asrc_internal_capacity_and_steady_output(void){
 JamesDSPLib *d=engine();LiveProgRuntime *r=runtime();load(r,source,1);PROBE_REQUIRE(JamesDSPAttachLiveprogRuntime(d,r)==LIVEPROG_RUNTIME_OK);
 JamesDSPSetSampleRate(d,22050,0);LiveProgRuntimeInfo info;PROBE_REQUIRE(d->enableASRC && d->fs==44100 && d->trueSampleRate==22050);PROBE_REQUIRE(LiveProgRuntimeGetInfo(r,&info)==LIVEPROG_RUNTIME_OK && info.format.effectiveRate==44100 && info.format.frameCapacity==d->workChannelCapacity && d->workChannelCapacity>64);
 float input[128],out[130];for(unsigned i=0;i<128;i++)input[i]=(i%2)?-.4f:.2f;out[0]=123;out[129]=456;
 for(unsigned i=0;i<16;i++)d->processFloatMultiplexd(d,input,out+1,64);
 audio_allocation_begin();d->processFloatMultiplexd(d,input,out+1,64);AudioAllocationCounts counts=audio_allocation_end();PROBE_REQUIRE(!counts.mallocCalls && !counts.callocCalls && !counts.reallocCalls && !counts.freeCalls);
 PROBE_REQUIRE(out[0]==123 && out[129]==456);for(unsigned i=0;i<128;i++)PROBE_REQUIRE(isfinite(out[i+1]) && fabsf(out[i+1]-input[i]*.5f)<1e-4f);
 JamesDSPFree(d);free(d);close_runtime(&r);
}
#ifdef JDSP_TEST_HOOKS
static void test_failed_buffer_and_runtime_configuration_preserves_active_format(void){
 JamesDSPLib *d=engine();LiveProgRuntime *r=runtime();load(r,source,1);PROBE_REQUIRE(JamesDSPAttachLiveprogRuntime(d,r)==LIVEPROG_RUNTIME_OK);output(d,.5f);float *old=d->tmpBuffer[0];
 JamesDSPFailNextEngineBufferForTests();JamesDSPReallocateBlock(d,128);PROBE_REQUIRE(d->tmpBuffer[0]==old && d->blockSizeMax==64 && variable(r,"history")==64);
 JamesDSPSetDirectSampleRate(d,1);JamesDSPFailNextEngineBufferForTests();JamesDSPSetSampleRate(d,96000,0);PROBE_REQUIRE(d->tmpBuffer[0]==old && d->trueSampleRate==48000 && d->fs==48000 && !d->directSampleRate);
 PROBE_REQUIRE(LiveProgRuntimeSetRevisionForTests(r,UINT64_MAX)==LIVEPROG_RUNTIME_OK);JamesDSPReallocateBlock(d,128);JamesDSPSetSampleRate(d,96000,0);PROBE_REQUIRE(d->tmpBuffer[0]==old && d->blockSizeMax==64 && d->trueSampleRate==48000 && !d->directSampleRate);LiveProgRuntimeInfo info;PROBE_REQUIRE(LiveProgRuntimeGetInfo(r,&info)==LIVEPROG_RUNTIME_OK && info.format.frameCapacity==64 && info.format.effectiveRate==48000);output(d,.5f);
 JamesDSPFree(d);free(d);close_runtime(&r);
}
#endif
static void test_runtime_overflow_and_nonfinite_statistics(void){
 JamesDSPLib *d=engine();LiveProgRuntime *r=runtime();load(r,source,1);PROBE_REQUIRE(JamesDSPAttachLiveprogRuntime(d,r)==LIVEPROG_RUNTIME_OK);
 LiveProgRuntimeFormat smaller={48000,32,2};PROBE_REQUIRE(LiveProgRuntimeConfigure(r,&smaller,0)==LIVEPROG_RUNTIME_OK);output(d,0);LiveProgProcessingStats stats;PROBE_REQUIRE(LiveProgRuntimeGetProcessingStats(r,&stats)==LIVEPROG_RUNTIME_OK && stats.overflowBlockCount==1);PROBE_REQUIRE(variable(r,"history")==0);
 smaller.frameCapacity=64;PROBE_REQUIRE(LiveProgRuntimeConfigure(r,&smaller,0)==LIVEPROG_RUNTIME_OK);float input[128],out[128];for(unsigned i=0;i<128;i++)input[i]=.2f;input[0]=NAN;d->processFloatMultiplexd(d,input,out,64);PROBE_REQUIRE(out[0]==0);for(unsigned i=0;i<128;i++)PROBE_REQUIRE(isfinite(out[i]));PROBE_REQUIRE(LiveProgRuntimeGetProcessingStats(r,&stats)==LIVEPROG_RUNTIME_OK && stats.nonfiniteSampleCount==0);load(r,"@sample\nspl0=0/0;spl1=1/0;",1);output(d,0);PROBE_REQUIRE(LiveProgRuntimeGetProcessingStats(r,&stats)==LIVEPROG_RUNTIME_OK && stats.nonfiniteSampleCount==128);
 JamesDSPFree(d);free(d);close_runtime(&r);
}
int main(int argc,char **argv){if(argc>1 && !strcmp(argv[1],"--intentional-failure"))PROBE_REQUIRE(0);JamesDSPGlobalMemoryAllocation();test_shared_gain_bypass_invalid_and_borrowed_ownership();test_legacy_and_rejected_attachment();test_free_does_not_destroy_borrowed_runtime();test_busy_bypass_and_overflow_without_callback_allocation();test_capacity_and_direct_rate_transactions();test_held_callback_and_publication();test_asrc_internal_capacity_and_steady_output();test_runtime_overflow_and_nonfinite_statistics();
#ifdef JDSP_TEST_HOOKS
 test_failed_buffer_and_runtime_configuration_preserves_active_format();
#endif
 JamesDSPGlobalMemoryDeallocation();return 0;}
