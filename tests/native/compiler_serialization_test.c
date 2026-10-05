/* Real compiler calls must share ownership, without gating plain execution. */
#include "Effects/eel2/compilerGate.h"
#include "Effects/eel2/ns-eel.h"
#include "Effects/liveprogBank.h"
#include <math.h>
#include <pthread.h>
#include <string.h>
#define REQUIRE(x) do { if (!(x)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x); exit(1); } } while (0)
static void near(float a,float b) { REQUIRE(fabsf(a-b)<1e-5f); }
typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t cond;
    int entries, exits, active, maxActive;
    int pauseFirst, started, release;
} Observation;
static void observation_init(Observation *o) {
    memset(o,0,sizeof(*o));
    REQUIRE(!pthread_mutex_init(&o->mutex,NULL)); REQUIRE(!pthread_cond_init(&o->cond,NULL));
}
static void observation_destroy(Observation *o) { REQUIRE(!pthread_cond_destroy(&o->cond)); REQUIRE(!pthread_mutex_destroy(&o->mutex)); }
static void observe(int entered,void *context) {
    Observation *o=context; REQUIRE(!pthread_mutex_lock(&o->mutex));
    if (entered) {
        o->entries++; o->active++;
        if(o->active>o->maxActive) o->maxActive=o->active;
        if(o->pauseFirst && !o->started) {
            o->started=1; REQUIRE(!pthread_cond_broadcast(&o->cond));
            while(!o->release) REQUIRE(!pthread_cond_wait(&o->cond,&o->mutex));
        }
    } else { o->exits++; o->active--; REQUIRE(o->active>=0); }
    REQUIRE(!pthread_mutex_unlock(&o->mutex));
}
static NSEEL_VMCTX new_vm(void) { NSEEL_VMCTX vm=NSEEL_VM_alloc(); REQUIRE(vm); REQUIRE(NSEEL_VM_regvar(vm,"x")); return vm; }
static void test_real_entry_coverage(void) {
    NSEEL_VMCTX vm=new_vm(); Observation o; observation_init(&o);
    JDSPCompilerGateSetObserverForTests(observe,&o);
    NSEEL_CODEHANDLE code=NSEEL_code_compile(vm,"x=1;",0); REQUIRE(code);
    REQUIRE(o.entries==1 && o.exits==1); NSEEL_code_free(code); REQUIRE(o.entries==2 && o.exits==2);
    REQUIRE(!NSEEL_code_compile(vm,"x = ( ;",0)); REQUIRE(o.entries==3 && o.exits==3);
    code=NSEEL_code_compile_ex(vm,"x=2;",0,0); REQUIRE(code); NSEEL_code_free(code);
    REQUIRE(o.entries==5 && o.exits==5 && !o.active && o.maxActive==1);
    JDSPCompilerGateSetObserverForTests(NULL,NULL); NSEEL_VM_free(vm); observation_destroy(&o);
}
typedef struct { NSEEL_VMCTX vm; int success; } CompileWorker;
static void *compile_worker(void *opaque) {
    CompileWorker *w=opaque; NSEEL_CODEHANDLE code=NSEEL_code_compile(w->vm,"x=3;",0);
    w->success=code!=NULL; if(code) NSEEL_code_free(code); return NULL;
}
static void test_recursive_entry(void) {
    NSEEL_VMCTX vm=new_vm(); Observation o; observation_init(&o); JDSPCompilerGateSetObserverForTests(observe,&o);
    JDSPCompilerGateEnter(); JDSPCompilerGateEnter();
    NSEEL_CODEHANDLE code=NSEEL_code_compile(vm,"x=1;",0); REQUIRE(code); NSEEL_code_free(code);
    JDSPCompilerGateLeave(); JDSPCompilerGateLeave(); REQUIRE(o.entries==1 && o.exits==1);
    CompileWorker w={vm,0}; pthread_t thread; REQUIRE(!pthread_create(&thread,NULL,compile_worker,&w)); REQUIRE(!pthread_join(thread,NULL)); REQUIRE(w.success);
    REQUIRE(o.entries==3 && o.exits==3 && !o.active && o.maxActive==1);
    REQUIRE(JDSPCompilerGateTryEnterForTests()); JDSPCompilerGateLeave(); REQUIRE(o.entries==4 && o.exits==4);
    JDSPCompilerGateSetObserverForTests(NULL,NULL); NSEEL_VM_free(vm); observation_destroy(&o);
}
static void test_contended_compile(void) {
    CompileWorker first={new_vm(),0},second={new_vm(),0}; Observation o; observation_init(&o);o.pauseFirst=1;
    JDSPCompilerGateSetObserverForTests(observe,&o); pthread_t a,b;
    REQUIRE(!pthread_create(&a,NULL,compile_worker,&first)); REQUIRE(!pthread_mutex_lock(&o.mutex));
    while(!o.started) REQUIRE(!pthread_cond_wait(&o.cond,&o.mutex)); REQUIRE(!pthread_mutex_unlock(&o.mutex));
    REQUIRE(!JDSPCompilerGateTryEnterForTests()); REQUIRE(!pthread_create(&b,NULL,compile_worker,&second));
    REQUIRE(!pthread_mutex_lock(&o.mutex));o.release=1;REQUIRE(!pthread_cond_broadcast(&o.cond));REQUIRE(!pthread_mutex_unlock(&o.mutex));
    REQUIRE(!pthread_join(a,NULL)); REQUIRE(!pthread_join(b,NULL)); REQUIRE(first.success && second.success);
    REQUIRE(o.entries==4 && o.exits==4 && !o.active && o.maxActive==1);
    JDSPCompilerGateSetObserverForTests(NULL,NULL);NSEEL_VM_free(first.vm);NSEEL_VM_free(second.vm);observation_destroy(&o);
}
static void test_dynamic_eval(void) {
    NSEEL_VMCTX vm=new_vm(); float *x=NSEEL_VM_regvar(vm,"x"); REQUIRE(x);
    NSEEL_CODEHANDLE code=NSEEL_code_compile(vm,"x=0; eval(\"x=7;\");",0); REQUIRE(code);
    Observation o;observation_init(&o);JDSPCompilerGateSetObserverForTests(observe,&o);
    NSEEL_code_execute(code);near(*x,7);REQUIRE(o.entries==2 && o.exits==2 && o.maxActive==1);
    JDSPCompilerGateSetObserverForTests(NULL,NULL);NSEEL_code_free(code);NSEEL_VM_free(vm);observation_destroy(&o);
    LiveProgBank *bank=LiveProgBankCreate(1,48000);REQUIRE(bank);
    REQUIRE(LiveProgBankLoad(bank,0,"@sample\nspl0*=.5; spl1*=.5;",NULL,0)==1);REQUIRE(LiveProgBankSetEnabled(bank,0,1));
    observation_init(&o);JDSPCompilerGateSetObserverForTests(observe,&o);float l=.2f,r=-.4f;
    REQUIRE(LiveProgBankProcessSlot(bank,0,&l,&r,1)==LIVEPROG_PROCESS_PROCESSED);near(l,.1f);near(r,-.2f);REQUIRE(!o.entries && !o.exits);
    JDSPCompilerGateSetObserverForTests(NULL,NULL);LiveProgBankDestroy(bank);observation_destroy(&o);
}
static const char *source="@init\ngain=.5;\n@slider\nrate_gain=gain*srate/48000;\n@sample\nspl0*=gain; spl1*=gain;";
typedef struct { pthread_barrier_t *barrier; unsigned index; } BankWorker;
static float bank_value(LiveProgBank *b,unsigned slot,const char *name) { float v;REQUIRE(LiveProgBankGetVariable(b,slot,name,&v));return v; }
static void *bank_worker(void *opaque) {
    BankWorker *w=opaque;const float gains[]={.25f,.5f,.75f,1},left[]={.05f,.10f,.15f,.20f},right[]={-.10f,-.20f,-.30f,-.40f};
    int status=pthread_barrier_wait(w->barrier);REQUIRE(!status || status==PTHREAD_BARRIER_SERIAL_THREAD);
    for(unsigned n=0;n<8;n++) {
        LiveProgBank *b=LiveProgBankCreate(4,48000);REQUIRE(b);
        REQUIRE(LiveProgBankLoad(b,0,source,NULL,0)==1);REQUIRE(LiveProgBankLoad(b,3,source,NULL,0)==1);
        REQUIRE(LiveProgBankSetEnabled(b,0,1));REQUIRE(LiveProgBankSetEnabled(b,3,1));
        REQUIRE(LiveProgBankSetParameter(b,3,"gain",gains[w->index])==LIVEPROG_PARAMETER_APPLIED);REQUIRE(LiveProgBankRefreshRate(b,44100,0));
        near(bank_value(b,0,"gain"),.5f);near(bank_value(b,3,"gain"),gains[w->index]);
        float l[7],r[7];for(unsigned j=0;j<7;j++){l[j]=.2f;r[j]=-.4f;}
        REQUIRE(LiveProgBankProcessSlot(b,3,l,r,7)==LIVEPROG_PROCESS_PROCESSED);
        for(unsigned j=0;j<7;j++){near(l[j],left[w->index]);near(r[j],right[w->index]);}
        char error[256];REQUIRE(LiveProgBankLoad(b,3,"@sample\nthis = ( ;",error,sizeof(error))<0 && error[0]);near(bank_value(b,3,"gain"),gains[w->index]);
        LiveProgBankDestroy(b);
    }
    return NULL;
}
static void test_parallel_bank_control(void) {
    int32_t before[5];memcpy(before,NSEEL_getstats(),sizeof(before));Observation o;observation_init(&o);JDSPCompilerGateSetObserverForTests(observe,&o);
    pthread_barrier_t barrier;REQUIRE(!pthread_barrier_init(&barrier,NULL,4));pthread_t threads[4];BankWorker workers[4];
    for(unsigned i=0;i<4;i++){workers[i]=(BankWorker){&barrier,i};REQUIRE(!pthread_create(&threads[i],NULL,bank_worker,&workers[i]));}
    for(unsigned i=0;i<4;i++) REQUIRE(!pthread_join(threads[i],NULL));
    REQUIRE(o.entries>0 && o.entries==o.exits && !o.active && o.maxActive==1);JDSPCompilerGateSetObserverForTests(NULL,NULL);
    REQUIRE(!memcmp(before,NSEEL_getstats(),sizeof(before)));REQUIRE(!pthread_barrier_destroy(&barrier));observation_destroy(&o);
}
int main(void) {test_real_entry_coverage();test_recursive_entry();test_contended_compile();test_dynamic_eval();test_parallel_bank_control();return 0;}
