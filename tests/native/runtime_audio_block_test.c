#include "Effects/liveprogRuntime.h"
#include "Effects/liveprogProgramInternal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define REQUIRE(x) do { if(!(x)){fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x);exit(1);} } while(0)
static const char *source="@init\ngain=.5;blocks=0;samples=0;\n@slider\nrate_gain=gain*srate/48000;\n@block\nblocks+=1;\n@sample\nsamples+=1;spl0*=gain;spl1*=gain;";
static LiveProgRuntime *create(size_t capacity){LiveProgRuntimeFormat f={48000,capacity,2};LiveProgRuntime *r=LiveProgRuntimeCreate(4,&f);REQUIRE(r);return r;}
static void load(LiveProgRuntime *r,unsigned slot){LiveProgCandidate *c=NULL;int code;char error[256];REQUIRE(LiveProgRuntimePrepare(r,slot,source,&c,&code,error,sizeof(error))==1);REQUIRE(LiveProgRuntimePublish(r,&c)==1);REQUIRE(LiveProgRuntimeSetEnabled(r,slot,1)==1);}
static float value(LiveProgRuntime *r,unsigned slot,const char *name){float v;REQUIRE(LiveProgRuntimeGetVariable(r,slot,name,&v)==1);return v;}
static LiveProgProcessingStats stats(LiveProgRuntime *r){LiveProgProcessingStats s;REQUIRE(LiveProgRuntimeGetProcessingStats(r,&s)==1);return s;}
static LiveProgRuntimeInfo info(LiveProgRuntime *r){LiveProgRuntimeInfo i;REQUIRE(LiveProgRuntimeGetInfo(r,&i)==1);return i;}
static void closeAll(LiveProgRuntime **r,LiveProgProcessingLease **lease){REQUIRE(LiveProgProcessingLeaseDestroy(lease)==1);REQUIRE(LiveProgRuntimeBeginClose(*r)==1);REQUIRE(LiveProgRuntimeDestroy(r)==1);}
static void fill(float *l,float *rr,size_t n){for(size_t i=0;i<n;i++){l[i]=.2f;rr[i]=-.4f;}}
static void near(float a,float b){REQUIRE(fabsf(a-b)<1e-5f);}
static void test_partial_block_and_guards(void){
 LiveProgRuntime *r=create(77);load(r,0);LiveProgProcessingLease *lease=LiveProgProcessingLeaseCreate();REQUIRE(lease);
 float l[79],rr[79];for(unsigned i=0;i<79;i++){l[i]=-123.25f;rr[i]=456.5f;}fill(l+1,rr+1,7);
 LiveProgAudioBlock block={l+1,rr+1,7,77};unsigned mask=999;
 REQUIRE(LiveProgRuntimeTryAcquire(r,lease)==1);REQUIRE(LiveProgProcessingLeaseProcessBlock(lease,&block,&mask)==LIVEPROG_BLOCK_PROCESSED && mask==1);
 LiveProgProcessingStats sentinel={999,998};REQUIRE(LiveProgRuntimeGetProcessingStats(r,&sentinel)==LIVEPROG_RUNTIME_BUSY && sentinel.overflowBlockCount==999 && sentinel.nonfiniteSampleCount==998);
 REQUIRE(LiveProgProcessingLeaseRelease(lease)==1);
 for(unsigned i=1;i<8;i++){near(l[i],.1f);near(rr[i],-.2f);}for(unsigned i=8;i<79;i++){REQUIRE(l[i]==-123.25f && rr[i]==456.5f);}REQUIRE(l[0]==-123.25f && rr[0]==456.5f);
 REQUIRE(value(r,0,"blocks")==1 && value(r,0,"samples")==7);REQUIRE(stats(r).overflowBlockCount==0 && stats(r).nonfiniteSampleCount==0);
 REQUIRE(LiveProgRuntimeSetEnabled(r,0,0)==1);fill(l+1,rr+1,7);REQUIRE(LiveProgRuntimeTryAcquire(r,lease)==1);REQUIRE(LiveProgProcessingLeaseProcessBlock(lease,&block,NULL)==LIVEPROG_BLOCK_BYPASSED);REQUIRE(LiveProgProcessingLeaseRelease(lease)==1);for(unsigned i=1;i<8;i++){REQUIRE(l[i]==.2f && rr[i]==-.4f);}closeAll(&r,&lease);
}
static unsigned events;
static void observed(unsigned slot,const char *event,void *opaque){(void)slot;(void)event;(void)opaque;events++;}
static void test_full_overflow_before_sparse_chain(void){
 LiveProgRuntime *r=create(32);load(r,0);load(r,3);LiveProgRuntimeInfo before=info(r);LiveProgProcessingLease *lease=LiveProgProcessingLeaseCreate();float l[79],rr[79];l[0]=11;rr[0]=12;l[78]=13;rr[78]=14;
 LiveProgAudioBlock block={l+1,rr+1,77,77};LiveProgProgramSetLifecycleObserverForTests(observed,NULL);events=0;
 for(unsigned repeat=0;repeat<2;repeat++){fill(l+1,rr+1,77);unsigned mask=999;REQUIRE(LiveProgRuntimeTryAcquire(r,lease)==1);REQUIRE(LiveProgProcessingLeaseProcessBlock(lease,&block,&mask)==LIVEPROG_BLOCK_CAPACITY_SILENCED && mask==0);REQUIRE(LiveProgProcessingLeaseRelease(lease)==1);for(unsigned i=1;i<78;i++)REQUIRE(l[i]==0 && rr[i]==0);REQUIRE(stats(r).overflowBlockCount==repeat+1 && stats(r).nonfiniteSampleCount==0);}
 REQUIRE(!events);LiveProgProgramSetLifecycleObserverForTests(NULL,NULL);REQUIRE(l[0]==11 && rr[0]==12 && l[78]==13 && rr[78]==14);REQUIRE(info(r).revision==before.revision && info(r).format.frameCapacity==32);
 REQUIRE(value(r,0,"blocks")==0 && value(r,3,"samples")==0);block.frames=7;fill(l+1,rr+1,7);unsigned mask=0;REQUIRE(LiveProgRuntimeTryAcquire(r,lease)==1);REQUIRE(LiveProgProcessingLeaseProcessBlock(lease,&block,&mask)==1 && mask==9);REQUIRE(LiveProgProcessingLeaseRelease(lease)==1);for(unsigned i=1;i<8;i++){near(l[i],.05f);near(rr[i],-.1f);}REQUIRE(value(r,0,"samples")==7 && value(r,3,"blocks")==1);closeAll(&r,&lease);
 r=create(32);lease=LiveProgProcessingLeaseCreate();block.frames=77;fill(l+1,rr+1,77);REQUIRE(LiveProgRuntimeTryAcquire(r,lease)==1);REQUIRE(LiveProgProcessingLeaseProcessBlock(lease,&block,NULL)==2);REQUIRE(LiveProgProcessingLeaseRelease(lease)==1);REQUIRE(stats(r).overflowBlockCount==1);closeAll(&r,&lease);
}
static void test_invalid_storage_is_untouched(void){
 LiveProgRuntime *r=create(77);load(r,0);LiveProgProcessingLease *lease=LiveProgProcessingLeaseCreate();float l[77],rr[77],oldL[77],oldR[77];fill(l,rr,77);memcpy(oldL,l,sizeof(l));memcpy(oldR,rr,sizeof(rr));
 LiveProgAudioBlock good={l,rr,7,77};unsigned mask=999;REQUIRE(LiveProgProcessingLeaseProcessBlock(lease,&good,&mask)==-1 && mask==999);REQUIRE(LiveProgRuntimeTryAcquire(r,lease)==1);
 LiveProgAudioBlock bad[]={ {l,rr,78,77},{NULL,rr,7,77},{l,NULL,7,77},{l,rr,0,77},{l,l,7,77},{l,l+1,7,76},{l,rr,1,SIZE_MAX},{(float *)((unsigned char *)l+1),rr,1,1},{(float *)(uintptr_t)(UINTPTR_MAX-3),rr,1,1} };
 for(size_t i=0;i<sizeof(bad)/sizeof(*bad);i++){mask=999;REQUIRE(LiveProgProcessingLeaseProcessBlock(lease,&bad[i],&mask)==-1 && mask==999);REQUIRE(!memcmp(l,oldL,sizeof(l)) && !memcmp(rr,oldR,sizeof(rr)));}
 REQUIRE(LiveProgProcessingLeaseProcessBlock(lease,NULL,&mask)==-1 && mask==999);REQUIRE(LiveProgProcessingLeaseProcessBlock(NULL,&good,&mask)==-1 && mask==999);REQUIRE(LiveProgProcessingLeaseRelease(lease)==1);REQUIRE(LiveProgProcessingLeaseProcessBlock(lease,&good,&mask)==-1 && mask==999);
 REQUIRE(stats(r).overflowBlockCount==0 && stats(r).nonfiniteSampleCount==0 && value(r,0,"blocks")==0);LiveProgProcessingStats sentinel={999,998};REQUIRE(LiveProgRuntimeGetProcessingStats(NULL,&sentinel)==LIVEPROG_RUNTIME_INVALID && sentinel.overflowBlockCount==999);REQUIRE(LiveProgRuntimeGetProcessingStats(r,NULL)==LIVEPROG_RUNTIME_INVALID);REQUIRE(LiveProgRuntimeBeginClose(r)==1);REQUIRE(LiveProgRuntimeGetProcessingStats(r,&sentinel)==LIVEPROG_RUNTIME_CLOSED && sentinel.nonfiniteSampleCount==998);closeAll(&r,&lease);
}
int main(void){test_partial_block_and_guards();test_full_overflow_before_sparse_chain();test_invalid_storage_is_untouched();return 0;}
