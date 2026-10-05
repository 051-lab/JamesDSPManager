#include "Effects/liveprogRuntime.h"
#include "Effects/eel2/ns-eel.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define REQUIRE(x) do { if(!(x)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x);exit(1); } } while(0)
static void near(float a,float b) { REQUIRE(fabsf(a-b)<1e-5f); }
static const char *source="@init\ngain=.5; history=0;\n@slider\nrate_gain=gain*srate/48000;\n@sample\nhistory+=1; spl0*=rate_gain; spl1*=rate_gain;";
static const char *legacy="@init\ngain=.5;\n@sample\nspl0*=gain; spl1*=gain;";
static LiveProgRuntime *create(unsigned slots) { LiveProgRuntimeFormat f={48000,77,2};LiveProgRuntime *r=LiveProgRuntimeCreate(slots,&f);REQUIRE(r);return r; }
static LiveProgRuntimeInfo info(LiveProgRuntime *r) { LiveProgRuntimeInfo i;REQUIRE(LiveProgRuntimeGetInfo(r,&i)==LIVEPROG_RUNTIME_OK);return i; }
static LiveProgSlotInfo slot_info(LiveProgRuntime *r,unsigned slot) { LiveProgSlotInfo i;REQUIRE(LiveProgRuntimeGetSlotInfo(r,slot,&i)==LIVEPROG_RUNTIME_OK);return i; }
static float value(LiveProgRuntime *r,unsigned slot,const char *name) { float v=999;REQUIRE(LiveProgRuntimeGetVariable(r,slot,name,&v)==LIVEPROG_RUNTIME_OK);return v; }
static LiveProgCandidate *prepare(LiveProgRuntime *r,unsigned slot,const char *text) { LiveProgCandidate *c=NULL;int code=0;char error[256];REQUIRE(LiveProgRuntimePrepare(r,slot,text,&c,&code,error,sizeof(error))==LIVEPROG_RUNTIME_OK && c && code==1);return c; }
static void load(LiveProgRuntime *r,unsigned slot,const char *text) { LiveProgCandidate *c=prepare(r,slot,text);REQUIRE(LiveProgRuntimePublish(r,&c)==LIVEPROG_RUNTIME_OK && !c); }
static void process(LiveProgRuntime *r,unsigned slot,float lExpected,float rExpected,LiveProgProcessResult expected) { LiveProgProcessingLease *l=LiveProgProcessingLeaseCreate();REQUIRE(l);REQUIRE(LiveProgRuntimeTryAcquire(r,l)==LIVEPROG_RUNTIME_OK);float left=.2f,right=-.4f;REQUIRE(LiveProgProcessingLeaseProcessSlot(l,slot,&left,&right,1)==expected);near(left,lExpected);near(right,rExpected);REQUIRE(LiveProgProcessingLeaseRelease(l)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgProcessingLeaseDestroy(&l)==LIVEPROG_RUNTIME_OK); }
static void destroy(LiveProgRuntime **r) { REQUIRE(LiveProgRuntimeBeginClose(*r)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgRuntimeDestroy(r)==LIVEPROG_RUNTIME_OK && !*r); }
static void test_live_controls_and_stale(void) {
    LiveProgRuntime *r=create(4);load(r,0,source);load(r,3,source);REQUIRE(LiveProgRuntimeSetEnabled(r,0,1)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgRuntimeSetEnabled(r,3,1)==LIVEPROG_RUNTIME_OK);
    LiveProgCandidate *c=prepare(r,3,source);uint64_t revision=info(r).revision;LiveProgParameterResult outcome=LIVEPROG_PARAMETER_REJECTED;
    REQUIRE(LiveProgRuntimeSetParameter(r,3,"GAIN",.75f,&outcome)==LIVEPROG_RUNTIME_OK && outcome==LIVEPROG_PARAMETER_APPLIED);REQUIRE(info(r).revision==revision+1);near(value(r,0,"gain"),.5f);near(value(r,3,"gain"),.75f);REQUIRE(slot_info(r,3).overrideCount==1);
    REQUIRE(LiveProgRuntimePublish(r,&c)==LIVEPROG_RUNTIME_STALE && c);REQUIRE(LiveProgCandidateDiscard(&c)==LIVEPROG_RUNTIME_OK);revision=info(r).revision;size_t variables=slot_info(r,0).variableCount;
    const char *bad[]={"absent","SRATE","samplesblock","spl0","spl1","bad-name"};
    for(unsigned n=0;n<6;n++){outcome=LIVEPROG_PARAMETER_APPLIED;REQUIRE(LiveProgRuntimeSetParameter(r,0,bad[n],.9f,&outcome)==LIVEPROG_RUNTIME_REJECTED && outcome==LIVEPROG_PARAMETER_REJECTED);REQUIRE(info(r).revision==revision);}
    float nonfinite[]={NAN,INFINITY,-INFINITY};for(unsigned n=0;n<3;n++) REQUIRE(LiveProgRuntimeSetParameter(r,0,"gain",nonfinite[n],NULL)==LIVEPROG_RUNTIME_REJECTED);
    LiveProgFailNextOverrideAllocationForTests();REQUIRE(LiveProgRuntimeSetParameter(r,0,"gain",.9f,&outcome)==LIVEPROG_RUNTIME_REJECTED && outcome==LIVEPROG_PARAMETER_REJECTED);REQUIRE(info(r).revision==revision && slot_info(r,0).variableCount==variables && !slot_info(r,0).overrideCount);near(value(r,0,"gain"),.5f);
    load(r,1,legacy);revision=info(r).revision;REQUIRE(LiveProgRuntimeSetParameter(r,1,"gain",.9f,&outcome)==LIVEPROG_RUNTIME_OK && outcome==LIVEPROG_PARAMETER_RELOAD_REQUIRED);REQUIRE(info(r).revision==revision);near(value(r,1,"gain"),.5f);
    c=prepare(r,0,source);REQUIRE(LiveProgRuntimeSetEnabled(r,3,1)==LIVEPROG_RUNTIME_OK && info(r).revision==revision);REQUIRE(LiveProgRuntimeSetEnabled(r,3,0)==LIVEPROG_RUNTIME_OK && info(r).revision==revision+1);REQUIRE(LiveProgRuntimePublish(r,&c)==LIVEPROG_RUNTIME_STALE && c);REQUIRE(LiveProgCandidateDiscard(&c)==LIVEPROG_RUNTIME_OK);
    LiveProgProcessingLease *lease=LiveProgProcessingLeaseCreate();REQUIRE(lease);REQUIRE(LiveProgRuntimeTryAcquire(r,lease)==LIVEPROG_RUNTIME_OK);outcome=(LiveProgParameterResult)999;LiveProgRuntimeFormat f={44100,77,2};
    REQUIRE(LiveProgRuntimeSetParameter(r,3,"gain",.3f,&outcome)==LIVEPROG_RUNTIME_BUSY && outcome==999);REQUIRE(LiveProgRuntimeSetEnabled(r,0,0)==LIVEPROG_RUNTIME_BUSY);REQUIRE(LiveProgRuntimeConfigure(r,&f,0)==LIVEPROG_RUNTIME_BUSY);
    float l=.2f,rr=-.4f;REQUIRE(LiveProgProcessingLeaseProcessSlot(lease,0,&l,&rr,1)==LIVEPROG_PROCESS_PROCESSED);near(l,.1f);REQUIRE(LiveProgProcessingLeaseRelease(lease)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgProcessingLeaseDestroy(&lease)==LIVEPROG_RUNTIME_OK);near(value(r,0,"gain"),.5f);near(value(r,3,"gain"),.75f);REQUIRE(!slot_info(r,3).enabled);
    REQUIRE(LiveProgRuntimeBeginClose(r)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgRuntimeSetParameter(r,0,"gain",.9f,&outcome)==LIVEPROG_RUNTIME_CLOSED && outcome==999);REQUIRE(LiveProgRuntimeConfigure(r,&f,0)==LIVEPROG_RUNTIME_CLOSED);REQUIRE(LiveProgRuntimeSetEnabled(r,0,0)==LIVEPROG_RUNTIME_CLOSED);REQUIRE(LiveProgRuntimeDestroy(&r)==LIVEPROG_RUNTIME_OK);
}
static void test_sparse_format_transition(void) {
    LiveProgRuntime *r=create(4);load(r,0,source);load(r,3,source);REQUIRE(LiveProgRuntimeSetEnabled(r,0,1)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgRuntimeSetEnabled(r,3,1)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgRuntimeSetParameter(r,3,"gain",.75f,NULL)==LIVEPROG_RUNTIME_OK);
    process(r,0,.1f,-.2f,LIVEPROG_PROCESS_PROCESSED);process(r,3,.15f,-.3f,LIVEPROG_PROCESS_PROCESSED);REQUIRE(LiveProgRuntimeSetEnabled(r,0,0)==LIVEPROG_RUNTIME_OK);
    LiveProgCandidate *c=prepare(r,0,source);LiveProgRuntimeFormat f={44100,77,2};uint64_t revision=info(r).revision;REQUIRE(LiveProgRuntimeConfigure(r,&f,0)==LIVEPROG_RUNTIME_OK && info(r).revision==revision+1);REQUIRE(LiveProgRuntimePublish(r,&c)==LIVEPROG_RUNTIME_STALE && c);REQUIRE(LiveProgCandidateDiscard(&c)==LIVEPROG_RUNTIME_OK);
    near(value(r,0,"history"),0);near(value(r,3,"history"),0);near(value(r,3,"gain"),.75f);near(value(r,0,"rate_gain"),.459375f);near(value(r,3,"rate_gain"),.6890625f);near(value(r,1,"srate"),44100);REQUIRE(!slot_info(r,0).enabled && slot_info(r,3).enabled);
    process(r,0,.2f,-.4f,LIVEPROG_PROCESS_BYPASSED);REQUIRE(LiveProgRuntimeSetEnabled(r,0,1)==LIVEPROG_RUNTIME_OK);process(r,0,.091875f,-.18375f,LIVEPROG_PROCESS_PROCESSED);REQUIRE(LiveProgRuntimeSetEnabled(r,0,0)==LIVEPROG_RUNTIME_OK);process(r,3,.1378125f,-.275625f,LIVEPROG_PROCESS_PROCESSED);
    c=prepare(r,3,source);REQUIRE(LiveProgRuntimeConfigure(r,&f,1)==LIVEPROG_RUNTIME_OK);near(value(r,0,"history"),0);near(value(r,3,"history"),0);REQUIRE(LiveProgRuntimePublish(r,&c)==LIVEPROG_RUNTIME_STALE);REQUIRE(LiveProgCandidateDiscard(&c)==LIVEPROG_RUNTIME_OK);
    process(r,3,.1378125f,-.275625f,LIVEPROG_PROCESS_PROCESSED);revision=info(r).revision;REQUIRE(LiveProgRuntimeConfigure(r,&f,0)==LIVEPROG_RUNTIME_OK && info(r).revision==revision);near(value(r,3,"history"),1);
    c=prepare(r,3,source);f.frameCapacity=64;REQUIRE(LiveProgRuntimeConfigure(r,&f,0)==LIVEPROG_RUNTIME_OK && info(r).revision==revision+1);near(value(r,3,"history"),1);REQUIRE(LiveProgRuntimePublish(r,&c)==LIVEPROG_RUNTIME_STALE);REQUIRE(LiveProgCandidateDiscard(&c)==LIVEPROG_RUNTIME_OK);revision=info(r).revision;
    LiveProgRuntimeFormat bad[]={{0,64,2},{NAN,64,2},{INFINITY,64,2},{44100,0,2},{44100,64,1},{44100,64,3}};
    for(unsigned n=0;n<6;n++){REQUIRE(LiveProgRuntimeConfigure(r,&bad[n],1)==LIVEPROG_RUNTIME_INVALID);LiveProgRuntimeInfo i=info(r);REQUIRE(i.revision==revision && i.format.frameCapacity==64 && i.format.channels==2);near(i.format.effectiveRate,44100);near(value(r,3,"history"),1);near(value(r,3,"gain"),.75f);}
    destroy(&r);
}
static void test_revision_overflow(void) {
    LiveProgRuntime *r=create(2);load(r,0,source);load(r,1,legacy);REQUIRE(LiveProgRuntimeSetEnabled(r,0,1)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgRuntimeSetRevisionForTests(r,0)==LIVEPROG_RUNTIME_INVALID);REQUIRE(LiveProgRuntimeSetRevisionForTests(r,UINT64_MAX)==LIVEPROG_RUNTIME_OK);
    LiveProgCandidate *c=prepare(r,0,source);LiveProgParameterResult outcome=(LiveProgParameterResult)999;LiveProgRuntimeFormat f={44100,77,2},same={48000,77,2},capacity={48000,32,2};
    REQUIRE(LiveProgRuntimePublish(r,&c)==LIVEPROG_RUNTIME_REJECTED && c);REQUIRE(LiveProgRuntimeSetParameter(r,0,"gain",.75f,&outcome)==LIVEPROG_RUNTIME_REJECTED && outcome==999);REQUIRE(LiveProgRuntimeSetEnabled(r,0,0)==LIVEPROG_RUNTIME_REJECTED);REQUIRE(LiveProgRuntimeConfigure(r,&f,0)==LIVEPROG_RUNTIME_REJECTED);REQUIRE(LiveProgRuntimeConfigure(r,&same,1)==LIVEPROG_RUNTIME_REJECTED);REQUIRE(LiveProgRuntimeConfigure(r,&capacity,0)==LIVEPROG_RUNTIME_REJECTED);
    REQUIRE(info(r).revision==UINT64_MAX && info(r).format.frameCapacity==77);near(value(r,0,"gain"),.5f);near(value(r,0,"srate"),48000);near(value(r,0,"history"),0);REQUIRE(slot_info(r,0).enabled && !slot_info(r,0).overrideCount);
    REQUIRE(LiveProgRuntimeSetEnabled(r,0,1)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgRuntimeConfigure(r,&same,0)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgRuntimeSetParameter(r,1,"gain",.9f,&outcome)==LIVEPROG_RUNTIME_OK && outcome==LIVEPROG_PARAMETER_RELOAD_REQUIRED);near(value(r,1,"gain"),.5f);REQUIRE(info(r).revision==UINT64_MAX);
    process(r,0,.1f,-.2f,LIVEPROG_PROCESS_PROCESSED);REQUIRE(LiveProgRuntimeBeginClose(r)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgRuntimeDestroy(&r)==LIVEPROG_RUNTIME_BUSY && r);REQUIRE(LiveProgCandidateDiscard(&c)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgRuntimeReclaim(r,NULL)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgRuntimeDestroy(&r)==LIVEPROG_RUNTIME_OK && !r);
}
int main(void) {int32_t before[5];memcpy(before,NSEEL_getstats(),sizeof(before));test_live_controls_and_stale();test_sparse_format_transition();test_revision_overflow();REQUIRE(!memcmp(before,NSEEL_getstats(),sizeof(before)));return 0;}
