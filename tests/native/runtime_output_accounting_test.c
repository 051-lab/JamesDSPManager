#include "Effects/liveprogRuntime.h"
#include "Effects/eel2/ns-eel.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define REQUIRE(x) do{if(!(x)){fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x);exit(1);}}while(0)
static const char *invalid="@sample\nspl0=0/0;spl1=1/0;";
static const char *half="@sample\nspl0*=.5;spl1*=.5;";
static LiveProgRuntime *create(void){LiveProgRuntimeFormat f={48000,77,2};LiveProgRuntime *r=LiveProgRuntimeCreate(4,&f);REQUIRE(r);return r;}
static void load(LiveProgRuntime *r,unsigned slot,const char *source){LiveProgCandidate *c=NULL;int code;char error[256];REQUIRE(LiveProgRuntimePrepare(r,slot,source,&c,&code,error,sizeof(error))==1);REQUIRE(LiveProgRuntimePublish(r,&c)==1);REQUIRE(LiveProgRuntimeSetEnabled(r,slot,1)==1);}
static LiveProgProcessingStats stats(LiveProgRuntime *r){LiveProgProcessingStats s;REQUIRE(LiveProgRuntimeGetProcessingStats(r,&s)==1);return s;}
static void process(LiveProgRuntime *r,int legacy,unsigned expectedMask,int expectedResult,float wantL,float wantR){
 LiveProgProcessingLease *lease=LiveProgProcessingLeaseCreate();REQUIRE(lease);float l[7],rr[7];for(unsigned i=0;i<7;i++){l[i]=.2f;rr[i]=-.4f;}
 LiveProgAudioBlock b={l,rr,7,7};unsigned mask=999;REQUIRE(LiveProgRuntimeTryAcquire(r,lease)==1);
 if(legacy)REQUIRE(LiveProgProcessingLeaseProcessSlot(lease,0,l,rr,7)==1);else REQUIRE(LiveProgProcessingLeaseProcessBlock(lease,&b,&mask)==expectedResult && mask==expectedMask);
 REQUIRE(LiveProgProcessingLeaseRelease(lease)==1);REQUIRE(LiveProgProcessingLeaseDestroy(&lease)==1);
 for(unsigned i=0;i<7;i++){REQUIRE(isfinite(l[i]) && isfinite(rr[i]));REQUIRE(fabsf(l[i]-wantL)<1e-5f && fabsf(rr[i]-wantR)<1e-5f);}
}
static void destroy(LiveProgRuntime **r){REQUIRE(LiveProgRuntimeBeginClose(*r)==1);REQUIRE(LiveProgRuntimeDestroy(r)==1);}
static void test_raw_scalar_counts(void){
 LiveProgRuntime *r=create();load(r,0,invalid);process(r,0,1,1,0,0);REQUIRE(stats(r).nonfiniteSampleCount==14 && stats(r).overflowBlockCount==0);process(r,0,1,1,0,0);REQUIRE(stats(r).nonfiniteSampleCount==28);
 load(r,0,"@sample\nspl0=1/0;spl1=.25;");process(r,0,1,1,0,.25f);REQUIRE(stats(r).nonfiniteSampleCount==35);load(r,0,half);process(r,0,1,1,.1f,-.2f);REQUIRE(stats(r).nonfiniteSampleCount==35);load(r,0,invalid);process(r,1,0,1,0,0);REQUIRE(stats(r).nonfiniteSampleCount==49);destroy(&r);
 LiveProgBank *bank=LiveProgBankCreate(1,48000);REQUIRE(bank);char error[256];REQUIRE(LiveProgBankLoad(bank,0,invalid,error,sizeof(error))==1);REQUIRE(LiveProgBankSetEnabled(bank,0,1));float l=.2f,rr=-.4f;REQUIRE(LiveProgBankProcessSlot(bank,0,&l,&rr,1)==1 && l==0 && rr==0);LiveProgBankDestroy(bank);
}
static void test_sparse_counts_and_bypass(void){
 LiveProgRuntime *r=create();load(r,0,invalid);load(r,3,half);process(r,0,9,1,0,0);REQUIRE(stats(r).nonfiniteSampleCount==14);REQUIRE(LiveProgRuntimeSetEnabled(r,0,0)==1);process(r,0,8,1,.1f,-.2f);REQUIRE(stats(r).nonfiniteSampleCount==14);load(r,3,invalid);REQUIRE(LiveProgRuntimeSetEnabled(r,0,1)==1);process(r,0,9,1,0,0);REQUIRE(stats(r).nonfiniteSampleCount==42);
 LiveProgRuntimeFormat f={48000,2,2};REQUIRE(LiveProgRuntimeConfigure(r,&f,0)==1);process(r,0,0,2,0,0);REQUIRE(stats(r).nonfiniteSampleCount==42 && stats(r).overflowBlockCount==1);destroy(&r);
}
static void test_stats_lifetime_and_saturation(void){
 LiveProgRuntime *r=create();load(r,0,invalid);process(r,0,1,1,0,0);LiveProgRuntimeInfo before,after;REQUIRE(LiveProgRuntimeGetInfo(r,&before)==1);REQUIRE(stats(r).nonfiniteSampleCount==14);REQUIRE(LiveProgRuntimeGetInfo(r,&after)==1 && after.revision==before.revision);
 LiveProgRuntimeFormat f={48000,77,2};REQUIRE(LiveProgRuntimeConfigure(r,&f,0)==1);f.effectiveRate=44100;REQUIRE(LiveProgRuntimeConfigure(r,&f,0)==1);f.frameCapacity=2;REQUIRE(LiveProgRuntimeConfigure(r,&f,0)==1);load(r,0,invalid);REQUIRE(stats(r).nonfiniteSampleCount==14 && stats(r).overflowBlockCount==0);
 LiveProgProcessingStats seeded={UINT64_MAX-1,UINT64_MAX-1};REQUIRE(LiveProgRuntimeSetProcessingStatsForTests(r,&seeded)==1);process(r,0,0,2,0,0);process(r,0,0,2,0,0);REQUIRE(stats(r).overflowBlockCount==UINT64_MAX && stats(r).nonfiniteSampleCount==UINT64_MAX-1);f.frameCapacity=77;REQUIRE(LiveProgRuntimeConfigure(r,&f,0)==1);process(r,0,1,1,0,0);process(r,0,1,1,0,0);REQUIRE(stats(r).nonfiniteSampleCount==UINT64_MAX);
 LiveProgProcessingLease *lease=LiveProgProcessingLeaseCreate();REQUIRE(lease);REQUIRE(LiveProgRuntimeTryAcquire(r,lease)==1);REQUIRE(LiveProgRuntimeSetProcessingStatsForTests(r,&seeded)==LIVEPROG_RUNTIME_BUSY);LiveProgProcessingStats sentinel={999,998};REQUIRE(LiveProgRuntimeGetProcessingStats(r,&sentinel)==LIVEPROG_RUNTIME_BUSY && sentinel.overflowBlockCount==999 && sentinel.nonfiniteSampleCount==998);REQUIRE(LiveProgProcessingLeaseRelease(lease)==1);REQUIRE(LiveProgProcessingLeaseDestroy(&lease)==1);
 REQUIRE(LiveProgRuntimeSetProcessingStatsForTests(NULL,&seeded)==LIVEPROG_RUNTIME_INVALID);REQUIRE(LiveProgRuntimeSetProcessingStatsForTests(r,NULL)==LIVEPROG_RUNTIME_INVALID);REQUIRE(stats(r).overflowBlockCount==UINT64_MAX && stats(r).nonfiniteSampleCount==UINT64_MAX);REQUIRE(LiveProgRuntimeBeginClose(r)==1);REQUIRE(LiveProgRuntimeSetProcessingStatsForTests(r,&seeded)==LIVEPROG_RUNTIME_CLOSED);REQUIRE(LiveProgRuntimeGetProcessingStats(r,&sentinel)==LIVEPROG_RUNTIME_CLOSED && sentinel.nonfiniteSampleCount==998);destroy(&r);
}
int main(void){int before[5];memcpy(before,NSEEL_getstats(),sizeof(before));test_raw_scalar_counts();test_sparse_counts_and_bypass();test_stats_lifetime_and_saturation();REQUIRE(!memcmp(before,NSEEL_getstats(),sizeof(before)));return 0;}
