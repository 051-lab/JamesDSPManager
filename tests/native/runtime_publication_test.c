/* Real VM ownership, publication and shutdown without compiler waits on audio. */
#include "Effects/liveprogRuntime.h"
#include "Effects/eel2/compilerGate.h"
#include "Effects/eel2/ns-eel.h"
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define REQUIRE(x) do { if(!(x)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x);exit(1); } } while(0)
static void near(float a,float b) { REQUIRE(fabsf(a-b)<1e-5f); }
static const char *half="@init\ngain=.5; blocks=0;\n@block\nblocks+=1;\n@sample\nspl0*=gain; spl1*=gain;";
static const char *quarter="@init\ngain=.25;\n@sample\nspl0*=gain; spl1*=gain;";
static const char *threequarters="@init\ngain=.75;\n@sample\nspl0*=gain; spl1*=gain;";
static LiveProgRuntime *create(unsigned slots,size_t capacity) { LiveProgRuntimeFormat f={48000,capacity,2};LiveProgRuntime *r=LiveProgRuntimeCreate(slots,&f);REQUIRE(r);return r; }
static LiveProgCandidate *prepare(LiveProgRuntime *r,unsigned slot,const char *source) { LiveProgCandidate *c=NULL;int code=999;char error[256];REQUIRE(LiveProgRuntimePrepare(r,slot,source,&c,&code,error,sizeof(error))==LIVEPROG_RUNTIME_OK);REQUIRE(c && code==1 && !error[0]);return c; }
static void load(LiveProgRuntime *r,unsigned slot,const char *source) { LiveProgCandidate *c=prepare(r,slot,source);REQUIRE(LiveProgRuntimePublish(r,&c)==LIVEPROG_RUNTIME_OK && !c); }
static LiveProgRuntimeInfo info(LiveProgRuntime *r) { LiveProgRuntimeInfo i;REQUIRE(LiveProgRuntimeGetInfo(r,&i)==LIVEPROG_RUNTIME_OK);return i; }
static float value(LiveProgRuntime *r,unsigned slot,const char *name) { float v=999;REQUIRE(LiveProgRuntimeGetVariable(r,slot,name,&v)==LIVEPROG_RUNTIME_OK);return v; }
static void process(LiveProgRuntime *r,unsigned slot,float lExpected,float rExpected) {
    LiveProgProcessingLease *l=LiveProgProcessingLeaseCreate();REQUIRE(l);REQUIRE(LiveProgRuntimeTryAcquire(r,l)==LIVEPROG_RUNTIME_OK);
    float left=.2f,right=-.4f;REQUIRE(LiveProgProcessingLeaseProcessSlot(l,slot,&left,&right,1)==LIVEPROG_PROCESS_PROCESSED);near(left,lExpected);near(right,rExpected);
    REQUIRE(LiveProgProcessingLeaseRelease(l)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgProcessingLeaseDestroy(&l)==LIVEPROG_RUNTIME_OK && !l);
}
static void destroy(LiveProgRuntime **r) { REQUIRE(LiveProgRuntimeBeginClose(*r)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgRuntimeDestroy(r)==LIVEPROG_RUNTIME_OK && !*r); }
static void test_whole_bank_lease(void) {
    LiveProgRuntime *r=create(4,77);REQUIRE(info(r).revision==1);load(r,0,half);load(r,3,quarter);
    REQUIRE(LiveProgRuntimeSetEnabled(r,0,1)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgRuntimeSetEnabled(r,3,1)==LIVEPROG_RUNTIME_OK);
    LiveProgCandidate *c=prepare(r,3,threequarters);uint64_t revision=info(r).revision;
    LiveProgProcessingLease *a=LiveProgProcessingLeaseCreate(),*b=LiveProgProcessingLeaseCreate();REQUIRE(a && b);
    REQUIRE(LiveProgRuntimeTryAcquire(r,a)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgRuntimeTryAcquire(r,b)==LIVEPROG_RUNTIME_BUSY);
    REQUIRE(LiveProgRuntimePublish(r,&c)==LIVEPROG_RUNTIME_BUSY && c);REQUIRE(LiveProgRuntimeSetEnabled(r,0,0)==LIVEPROG_RUNTIME_BUSY);
    float observed=999;REQUIRE(LiveProgRuntimeGetVariable(r,0,"gain",&observed)==LIVEPROG_RUNTIME_BUSY);near(observed,999);
    LiveProgRuntimeInfo i={0};i.revision=999;REQUIRE(LiveProgRuntimeGetInfo(r,&i)==LIVEPROG_RUNTIME_BUSY && i.revision==999);
    LiveProgSlotInfo s={0};s.enabled=999;REQUIRE(LiveProgRuntimeGetSlotInfo(r,0,&s)==LIVEPROG_RUNTIME_BUSY && s.enabled==999);
    LiveProgCandidate *busy=NULL;int code=999;char error[32]="unchanged";REQUIRE(LiveProgRuntimePrepare(r,0,half,&busy,&code,error,sizeof(error))==LIVEPROG_RUNTIME_BUSY);REQUIRE(!busy && code==999 && !strcmp(error,"unchanged"));
    float left[7],right[7];for(unsigned n=0;n<7;n++){left[n]=.2f;right[n]=-.4f;}
    REQUIRE(LiveProgProcessingLeaseProcessSlot(a,0,left,right,7)==LIVEPROG_PROCESS_PROCESSED);
    REQUIRE(LiveProgProcessingLeaseProcessSlot(a,3,left,right,7)==LIVEPROG_PROCESS_PROCESSED);
    for(unsigned n=0;n<7;n++){near(left[n],.025f);near(right[n],-.05f);}
    REQUIRE(LiveProgProcessingLeaseDestroy(&a)==LIVEPROG_RUNTIME_BUSY && a);
    REQUIRE(LiveProgProcessingLeaseRelease(a)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgProcessingLeaseRelease(a)==LIVEPROG_RUNTIME_INVALID);
    REQUIRE(info(r).revision==revision);REQUIRE(LiveProgRuntimePublish(r,&c)==LIVEPROG_RUNTIME_OK && !c);REQUIRE(info(r).revision==revision+1);
    near(value(r,0,"gain"),.5f);near(value(r,0,"blocks"),1);process(r,3,.15f,-.3f);
    float absent=999;REQUIRE(LiveProgRuntimeGetVariable(r,0,"absent",&absent)==LIVEPROG_RUNTIME_REJECTED && absent==999);
    REQUIRE(LiveProgProcessingLeaseDestroy(&a)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgProcessingLeaseDestroy(&b)==LIVEPROG_RUNTIME_OK);destroy(&r);
}
typedef struct { pthread_mutex_t mutex;pthread_cond_t cond;int started,release,entries,exits;int checkThread;pthread_t control; } Observer;
static void observe(int entered,void *opaque) {
    Observer *o=opaque;REQUIRE(!pthread_mutex_lock(&o->mutex));
    if(o->checkThread) REQUIRE(pthread_equal(o->control,pthread_self()));
    if(entered) { o->entries++;if(!o->checkThread && !o->started) { o->started=1;REQUIRE(!pthread_cond_broadcast(&o->cond));while(!o->release) REQUIRE(!pthread_cond_wait(&o->cond,&o->mutex)); } }
    else o->exits++;
    REQUIRE(!pthread_mutex_unlock(&o->mutex));
}
static void observer_init(Observer *o,int checkThread) { memset(o,0,sizeof(*o));REQUIRE(!pthread_mutex_init(&o->mutex,NULL));REQUIRE(!pthread_cond_init(&o->cond,NULL));o->checkThread=checkThread;o->control=pthread_self(); }
static void observer_destroy(Observer *o) { REQUIRE(!pthread_cond_destroy(&o->cond));REQUIRE(!pthread_mutex_destroy(&o->mutex)); }
typedef struct { LiveProgRuntime *r;LiveProgCandidate *c;LiveProgRuntimeResult result; } PrepareWorker;
static void *prepare_worker(void *opaque) { PrepareWorker *w=opaque;char error[256];int code=0;w->result=LiveProgRuntimePrepare(w->r,0,quarter,&w->c,&code,error,sizeof(error));REQUIRE(code==1);return NULL; }
static void test_prepare_while_processing(void) {
    LiveProgRuntime *r=create(1,7);load(r,0,half);REQUIRE(LiveProgRuntimeSetEnabled(r,0,1)==LIVEPROG_RUNTIME_OK);
    Observer o;observer_init(&o,0);JDSPCompilerGateSetObserverForTests(observe,&o);PrepareWorker w={r,NULL,LIVEPROG_RUNTIME_INVALID};pthread_t worker;
    REQUIRE(!pthread_create(&worker,NULL,prepare_worker,&w));REQUIRE(!pthread_mutex_lock(&o.mutex));while(!o.started) REQUIRE(!pthread_cond_wait(&o.cond,&o.mutex));REQUIRE(!pthread_mutex_unlock(&o.mutex));
    REQUIRE(!JDSPCompilerGateTryEnterForTests());process(r,0,.1f,-.2f);
    REQUIRE(!pthread_mutex_lock(&o.mutex));o.release=1;REQUIRE(!pthread_cond_broadcast(&o.cond));REQUIRE(!pthread_mutex_unlock(&o.mutex));REQUIRE(!pthread_join(worker,NULL));REQUIRE(w.result==LIVEPROG_RUNTIME_OK && w.c);
    REQUIRE(o.entries==o.exits && o.entries>0);JDSPCompilerGateSetObserverForTests(NULL,NULL);observer_destroy(&o);
    REQUIRE(LiveProgRuntimePublish(r,&w.c)==LIVEPROG_RUNTIME_OK);process(r,0,.05f,-.1f);
    LiveProgCandidate *c=NULL;int code=0;char error[256];REQUIRE(LiveProgRuntimePrepare(r,0,"@sample\nx = ( ;",&c,&code,error,sizeof(error))==LIVEPROG_RUNTIME_FAILED);REQUIRE(!c && code<0 && error[0]);process(r,0,.05f,-.1f);
    LiveProgRuntimeFailNextCandidateAllocationForTests();REQUIRE(LiveProgRuntimePrepare(r,0,half,&c,&code,error,sizeof(error))==LIVEPROG_RUNTIME_FAILED);REQUIRE(!c && code==-7 && error[0]);process(r,0,.05f,-.1f);
    REQUIRE(LiveProgRuntimePrepare(r,0,"@sample\neval(\"x=1;\");",&c,&code,error,sizeof(error))==LIVEPROG_RUNTIME_FAILED && !c && strstr(error,"static/no-worker"));destroy(&r);
}
static void test_owner_and_revision(void) {
    LiveProgRuntime *a=create(1,7),*b=create(1,7);load(a,0,half);load(b,0,quarter);REQUIRE(LiveProgRuntimeSetEnabled(a,0,1)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgRuntimeSetEnabled(b,0,1)==LIVEPROG_RUNTIME_OK);
    LiveProgCandidate *first=prepare(a,0,threequarters),*second=prepare(a,0,quarter);uint64_t ar=info(a).revision,br=info(b).revision;
    Observer o;observer_init(&o,1);JDSPCompilerGateSetObserverForTests(observe,&o);
    REQUIRE(LiveProgRuntimePublish(b,&first)==LIVEPROG_RUNTIME_INVALID && first);REQUIRE(info(a).revision==ar && info(b).revision==br);process(b,0,.05f,-.1f);
    REQUIRE(LiveProgRuntimePublish(a,&first)==LIVEPROG_RUNTIME_OK && !first);REQUIRE(info(a).revision==ar+1);process(a,0,.15f,-.3f);
    REQUIRE(LiveProgRuntimePublish(a,&second)==LIVEPROG_RUNTIME_STALE && second);REQUIRE(info(a).revision==ar+1);process(a,0,.15f,-.3f);REQUIRE(!o.entries && !o.exits);
    JDSPCompilerGateSetObserverForTests(NULL,NULL);observer_destroy(&o);REQUIRE(LiveProgCandidateDiscard(&second)==LIVEPROG_RUNTIME_OK && !second);destroy(&a);destroy(&b);
}
static void test_retirement_and_close(void) {
    int32_t before[5];memcpy(before,NSEEL_getstats(),sizeof(before));
    LiveProgRuntime *r=create(1,7);load(r,0,half);REQUIRE(LiveProgRuntimeSetEnabled(r,0,1)==LIVEPROG_RUNTIME_OK);load(r,0,quarter);LiveProgCandidate *pending=prepare(r,0,half);
    LiveProgProcessingLease *a=LiveProgProcessingLeaseCreate(),*b=LiveProgProcessingLeaseCreate();REQUIRE(a && b);
    Observer o;observer_init(&o,1);JDSPCompilerGateSetObserverForTests(observe,&o);
    REQUIRE(LiveProgRuntimeTryAcquire(r,a)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgProcessingLeaseRelease(a)==LIVEPROG_RUNTIME_OK);REQUIRE(!o.entries);
    REQUIRE(LiveProgRuntimeTryAcquire(r,a)==LIVEPROG_RUNTIME_OK);size_t reclaimed=999;REQUIRE(LiveProgRuntimeReclaim(r,&reclaimed)==LIVEPROG_RUNTIME_OK && reclaimed==2);REQUIRE(o.entries>0 && o.entries==o.exits);
    float left=.2f,right=-.4f;REQUIRE(LiveProgProcessingLeaseProcessSlot(a,0,&left,&right,1)==LIVEPROG_PROCESS_PROCESSED);near(left,.05f);near(right,-.1f);
    REQUIRE(LiveProgRuntimeBeginClose(r)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgRuntimeBeginClose(r)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgRuntimeTryAcquire(r,b)==LIVEPROG_RUNTIME_CLOSED);
    LiveProgCandidate *closed=NULL;int code=999;char error[32]="unchanged";REQUIRE(LiveProgRuntimePrepare(r,0,half,&closed,&code,error,sizeof(error))==LIVEPROG_RUNTIME_CLOSED && !closed && code==999 && !strcmp(error,"unchanged"));
    REQUIRE(LiveProgRuntimePublish(r,&pending)==LIVEPROG_RUNTIME_CLOSED && pending);REQUIRE(LiveProgRuntimeDestroy(&r)==LIVEPROG_RUNTIME_BUSY && r);
    left=.2f;right=-.4f;REQUIRE(LiveProgProcessingLeaseProcessSlot(a,0,&left,&right,1)==LIVEPROG_PROCESS_PROCESSED);near(left,.05f);
    int entries=o.entries;REQUIRE(LiveProgProcessingLeaseRelease(a)==LIVEPROG_RUNTIME_OK && o.entries==entries);REQUIRE(LiveProgRuntimeDestroy(&r)==LIVEPROG_RUNTIME_BUSY && r);
    REQUIRE(LiveProgCandidateDiscard(&pending)==LIVEPROG_RUNTIME_OK && !pending);REQUIRE(LiveProgRuntimeReclaim(r,&reclaimed)==LIVEPROG_RUNTIME_OK && !reclaimed);REQUIRE(LiveProgRuntimeDestroy(&r)==LIVEPROG_RUNTIME_OK && !r);
    JDSPCompilerGateSetObserverForTests(NULL,NULL);observer_destroy(&o);REQUIRE(LiveProgProcessingLeaseDestroy(&a)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgProcessingLeaseDestroy(&b)==LIVEPROG_RUNTIME_OK);
    REQUIRE(LiveProgRuntimeDestroy(NULL)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgCandidateDiscard(NULL)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgProcessingLeaseDestroy(NULL)==LIVEPROG_RUNTIME_OK);
    for(unsigned n=0;n<25;n++){r=create(1,7);load(r,0,half);REQUIRE(LiveProgRuntimeSetEnabled(r,0,1)==LIVEPROG_RUNTIME_OK);process(r,0,.1f,-.2f);destroy(&r);}
    REQUIRE(!memcmp(before,NSEEL_getstats(),sizeof(before)));
}
static void test_capacity_and_bypass(void) {
    LiveProgRuntimeFormat f={48000,7,2};REQUIRE(!LiveProgRuntimeCreate(0,&f));REQUIRE(!LiveProgRuntimeCreate(5,&f));f.effectiveRate=NAN;REQUIRE(!LiveProgRuntimeCreate(1,&f));f.effectiveRate=INFINITY;REQUIRE(!LiveProgRuntimeCreate(1,&f));f.effectiveRate=0;REQUIRE(!LiveProgRuntimeCreate(1,&f));f.effectiveRate=48000;f.frameCapacity=0;REQUIRE(!LiveProgRuntimeCreate(1,&f));f.frameCapacity=7;f.channels=1;REQUIRE(!LiveProgRuntimeCreate(1,&f));f.channels=3;REQUIRE(!LiveProgRuntimeCreate(1,&f));
    LiveProgRuntime *r=create(1,7);LiveProgProcessingLease *lease=LiveProgProcessingLeaseCreate();REQUIRE(lease);REQUIRE(LiveProgRuntimeTryAcquire(r,lease)==LIVEPROG_RUNTIME_OK);
    float left[9],right[9];for(unsigned n=0;n<9;n++){left[n]=9;right[n]=-9;}
    REQUIRE(LiveProgProcessingLeaseProcessSlot(lease,0,left,right,7)==LIVEPROG_PROCESS_BYPASSED);near(left[0],9);near(right[0],-9);REQUIRE(LiveProgProcessingLeaseRelease(lease)==LIVEPROG_RUNTIME_OK);
    load(r,0,half);REQUIRE(LiveProgRuntimeTryAcquire(r,lease)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgProcessingLeaseProcessSlot(lease,0,left,right,7)==LIVEPROG_PROCESS_BYPASSED);near(left[0],9);REQUIRE(LiveProgProcessingLeaseRelease(lease)==LIVEPROG_RUNTIME_OK);
    REQUIRE(LiveProgRuntimeSetEnabled(r,0,1)==LIVEPROG_RUNTIME_OK);REQUIRE(LiveProgRuntimeTryAcquire(r,lease)==LIVEPROG_RUNTIME_OK);
    REQUIRE(LiveProgProcessingLeaseProcessSlot(lease,0,left,right,8)==LIVEPROG_PROCESS_REJECTED);for(unsigned n=0;n<7;n++){near(left[n],0);near(right[n],0);}near(left[7],9);near(left[8],9);near(right[7],-9);near(right[8],-9);
    left[0]=9;right[0]=-9;REQUIRE(LiveProgProcessingLeaseProcessSlot(lease,0,left,right,0)==LIVEPROG_PROCESS_REJECTED);REQUIRE(LiveProgProcessingLeaseProcessSlot(lease,1,left,right,1)==LIVEPROG_PROCESS_REJECTED);REQUIRE(LiveProgProcessingLeaseProcessSlot(lease,0,NULL,right,1)==LIVEPROG_PROCESS_REJECTED);near(left[0],9);near(right[0],-9);
    REQUIRE(LiveProgProcessingLeaseRelease(lease)==LIVEPROG_RUNTIME_OK);near(value(r,0,"blocks"),0);REQUIRE(LiveProgProcessingLeaseDestroy(&lease)==LIVEPROG_RUNTIME_OK);destroy(&r);
}
int main(void) {test_whole_bank_lease();test_prepare_while_processing();test_owner_and_revision();test_retirement_and_close();test_capacity_and_bypass();return 0;}
