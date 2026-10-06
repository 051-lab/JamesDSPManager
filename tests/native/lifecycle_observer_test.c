#include "Effects/liveprogRuntime.h"
#include "Effects/liveprogProgramInternal.h"
#include "Effects/eel2/ns-eel.h"
#include <limits.h>
#include <pthread.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1); } } while(0)
typedef struct { unsigned slots[64];char events[64][32];size_t count; } Trace;
static void observe(unsigned slot,const char *event,void *opaque) { Trace *t=opaque;CHECK(t->count<64);t->slots[t->count]=slot;snprintf(t->events[t->count++],32,"%s",event); }
static const char *script="@init\ngain=.25; history=0;\n@slider\nrate_gain=gain*srate/48000;\n@sample\nhistory+=1;spl0*=rate_gain;spl1*=rate_gain;";
static void load(LiveProgRuntime *r,unsigned slot,const char *source) { LiveProgCandidate *c=NULL;char error[128];int code;CHECK(LiveProgRuntimePrepare(r,slot,source,&c,&code,error,sizeof(error))==LIVEPROG_RUNTIME_OK);CHECK(LiveProgRuntimePublish(r,&c)==LIVEPROG_RUNTIME_OK); }
static float value(LiveProgRuntime *r,unsigned slot,const char *name) { float v;CHECK(LiveProgRuntimeGetVariable(r,slot,name,&v)==LIVEPROG_RUNTIME_OK);return v; }
static void expect(Trace *t,size_t index,unsigned slot,const char *event) { CHECK(index<t->count && t->slots[index]==slot && !strcmp(t->events[index],event)); }
static void *other_thread(void *unused) { (void)unused;LiveProgPreparedProgram *p=NULL;char e[128];CHECK(LiveProgProgramPrepare(48000,script,1,&p,e,sizeof(e))==1);LiveProgProgramDestroy(p);return NULL; }
static void test_real_lifecycle_trace(void) {
    Trace t={0};LiveProgProgramSetLifecycleObserverForTests(observe,&t);
    LiveProgRuntimeFormat f={48000,7,2};LiveProgRuntime *r=LiveProgRuntimeCreate(4,&f);CHECK(r);
    load(r,0,script);CHECK(t.count==2);expect(&t,0,UINT_MAX,"init");expect(&t,1,UINT_MAX,"slider");CHECK(value(r,0,"gain")==.25f);
    CHECK(LiveProgRuntimeSetParameter(r,0,"gain",.5f,NULL)==LIVEPROG_RUNTIME_OK);CHECK(t.count==3);expect(&t,2,0,"slider");CHECK(value(r,0,"rate_gain")==.5f);
    CHECK(LiveProgRuntimeSetParameter(r,0,"unknown",.5f,NULL)==LIVEPROG_RUNTIME_REJECTED);CHECK(t.count==3);
    LiveProgCandidate *bad=NULL;char e[128];int code;CHECK(LiveProgRuntimePrepare(r,0,"@sample\nbad=(;",&bad,&code,e,sizeof(e))==LIVEPROG_RUNTIME_FAILED && !bad);CHECK(t.count==3);
    load(r,1,"@init\ngain=1;\n@sample\nspl0*=gain;");size_t count=t.count;LiveProgParameterResult outcome;CHECK(LiveProgRuntimeSetParameter(r,1,"gain",.5f,&outcome)==LIVEPROG_RUNTIME_OK && outcome==LIVEPROG_PARAMETER_RELOAD_REQUIRED);CHECK(t.count==count);
    CHECK(LiveProgRuntimeBeginClose(r)==LIVEPROG_RUNTIME_OK);CHECK(LiveProgRuntimeDestroy(&r)==LIVEPROG_RUNTIME_OK);
    r=LiveProgRuntimeCreate(4,&f);CHECK(r);load(r,0,script);load(r,3,script);CHECK(LiveProgRuntimeSetEnabled(r,0,1)==LIVEPROG_RUNTIME_OK);
    LiveProgProcessingLease *l=LiveProgProcessingLeaseCreate();CHECK(l);CHECK(LiveProgRuntimeTryAcquire(r,l)==LIVEPROG_RUNTIME_OK);float left=.2f,right=-.4f;CHECK(LiveProgProcessingLeaseProcessSlot(l,0,&left,&right,1)==LIVEPROG_PROCESS_PROCESSED);CHECK(LiveProgProcessingLeaseRelease(l)==LIVEPROG_RUNTIME_OK);CHECK(value(r,0,"history")==1);
    t.count=0;CHECK(LiveProgRuntimeConfigure(r,&f,0)==LIVEPROG_RUNTIME_OK && !t.count);CHECK(value(r,0,"history")==1);
    CHECK(LiveProgRuntimeSetParameter(r,3,"gain",.75f,NULL)==LIVEPROG_RUNTIME_OK);t.count=0;f.effectiveRate=44100;CHECK(LiveProgRuntimeConfigure(r,&f,0)==LIVEPROG_RUNTIME_OK && t.count==6);
    for(size_t i=0;i<2;i++){unsigned slot=i?3:0;expect(&t,i*3,slot,"init");expect(&t,i*3+1,slot,"restore-parameters");expect(&t,i*3+2,slot,"slider");CHECK(value(r,slot,"history")==0);}
    CHECK(fabsf(value(r,3,"rate_gain")-.6890625f)<1e-5f);CHECK(fabsf(value(r,0,"rate_gain")-.2296875f)<1e-5f);
    pthread_t thread;count=t.count;CHECK(!pthread_create(&thread,NULL,other_thread,NULL));CHECK(!pthread_join(thread,NULL));CHECK(t.count==count);
    LiveProgProgramSetLifecycleObserverForTests(NULL,NULL);CHECK(LiveProgRuntimeSetParameter(r,0,"gain",.7f,NULL)==LIVEPROG_RUNTIME_OK && t.count==count);
    CHECK(LiveProgRuntimeBeginClose(r)==LIVEPROG_RUNTIME_OK);CHECK(LiveProgRuntimeDestroy(&r)==LIVEPROG_RUNTIME_OK);CHECK(LiveProgProcessingLeaseDestroy(&l)==LIVEPROG_RUNTIME_OK);
}
int main(void) { int before[5];memcpy(before,NSEEL_getstats(),sizeof(before));test_real_lifecycle_trace();CHECK(!memcmp(before,NSEEL_getstats(),sizeof(before)));return 0; }
