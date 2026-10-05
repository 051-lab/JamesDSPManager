#include "probe_support.h"
#include <math.h>
#include <string.h>
static char enhanced[] = "@init\ngain=.5;\n@slider\nderived=gain*2;\n@sample\nspl0*=gain; spl1*=gain;";
static void load(JamesDSPLib *d, char *source) {
    char error[256]; PROBE_REQUIRE(LiveProgStringParser(d,source,error,sizeof(error)) == 1);
}
static float value(JamesDSPLib *d, const char *name) {
    float v; PROBE_REQUIRE(probe_observe_variable(d,name,&v)); return v;
}
static void near(float actual,float expected) { PROBE_REQUIRE(fabsf(actual-expected)<1e-5f); }
static int32_t count_var(const char *name,float *v,void *ctx) {
    (void)name; (void)v; ++*(int *)ctx; return 1;
}
static int count(JamesDSPLib *d) {
    int n=0; NSEEL_VM_enumallvars(d->eel.vm,count_var,&n); return n;
}
static void init(JamesDSPLib *d,char *source) {
    PROBE_REQUIRE(probe_fixture_init(d,48000)); load(d,source);
    PROBE_REQUIRE(probe_fixture_prepare(d,77)); LiveProgEnable(d);
}
static void output(JamesDSPLib *d,float left,float right) {
    d->tmpBuffer[0][0]=.2f; d->tmpBuffer[1][0]=-.4f;
    LiveProgProcess(d,1); near(d->tmpBuffer[0][0],left); near(d->tmpBuffer[1][0],right);
}
static void test_live_update(void) {
    JamesDSPLib d; init(&d,enhanced);
    PROBE_REQUIRE(LiveProgSetParameter(&d,"gain",.75f)==LIVEPROG_PARAMETER_APPLIED);
    near(value(&d,"gain"),.75f); near(value(&d,"derived"),1.5f); output(&d,.15f,-.30f);
    PROBE_REQUIRE(LiveProgSetVariable(&d,"gain",.5f)==1);
    probe_fixture_destroy(&d);
}
static void test_last_override_wins(void) {
    JamesDSPLib d; init(&d,enhanced);
    PROBE_REQUIRE(LiveProgSetParameter(&d,"gain",.25f)==LIVEPROG_PARAMETER_APPLIED);
    LiveProgFailNextOverrideAllocationForTests();
    PROBE_REQUIRE(LiveProgSetParameter(&d,"GAIN",.75f)==LIVEPROG_PARAMETER_APPLIED);
    near(value(&d,"gain"),.75f); near(value(&d,"derived"),1.5f);
    /* Updating the same parameter must not allocate another override. */
    PROBE_REQUIRE(LiveProgSetParameter(&d,"derived",9)==LIVEPROG_PARAMETER_REJECTED);
    near(value(&d,"derived"),1.5f); probe_fixture_destroy(&d);
}
static void test_legacy_reload_required(void) {
    JamesDSPLib d; char source[]="@init\ngain=1;\n@sample\nspl0*=gain; spl1*=gain;"; init(&d,source);
    PROBE_REQUIRE(LiveProgSetParameter(&d,"gain",.5f)==LIVEPROG_PARAMETER_RELOAD_REQUIRED);
    PROBE_REQUIRE(LiveProgSetVariable(&d,"gain",.5f)==0);
    near(value(&d,"gain"),1); output(&d,.2f,-.4f);
    PROBE_REQUIRE(LiveProgSetParameter(&d,"missing",.5f)==LIVEPROG_PARAMETER_REJECTED);
    PROBE_REQUIRE(!d.eel.hostOverrides); probe_fixture_destroy(&d);
}
static void test_rejection_no_mutation(void) {
    JamesDSPLib d; init(&d,enhanced); int before=count(&d);
    const char *names[]={NULL,"","1gain","gain!","missing","SRATE","SamplesBlock","SPL0","spl1"};
    float rate=*d.eel.vmFs,block=*d.eel.samplesBlock,left=*d.eel.input1,right=*d.eel.input2;
    for(size_t i=0;i<sizeof(names)/sizeof(names[0]);++i) {
        PROBE_REQUIRE(LiveProgSetParameter(&d,names[i],.75f)==LIVEPROG_PARAMETER_REJECTED);
        PROBE_REQUIRE(count(&d)==before); near(value(&d,"gain"),.5f);
    }
    float invalid[]={NAN,INFINITY,-INFINITY};
    for(size_t i=0;i<3;++i) PROBE_REQUIRE(LiveProgSetParameter(&d,"gain",invalid[i])==LIVEPROG_PARAMETER_REJECTED);
    PROBE_REQUIRE(count(&d)==before && !d.eel.hostOverrides);
    near(value(&d,"gain"),.5f); near(*d.eel.vmFs,rate); near(*d.eel.samplesBlock,block);
    near(*d.eel.input1,left); near(*d.eel.input2,right); probe_fixture_destroy(&d);
}
static void test_override_allocation_failure(void) {
    JamesDSPLib d; init(&d,enhanced); LiveProgFailNextOverrideAllocationForTests();
    PROBE_REQUIRE(LiveProgSetParameter(&d,"gain",.75f)==LIVEPROG_PARAMETER_REJECTED);
    near(value(&d,"gain"),.5f); near(value(&d,"derived"),1);
    PROBE_REQUIRE(!d.eel.hostOverrides); probe_fixture_destroy(&d);
}
static void test_replacement_override_lifetime(void) {
    for(int i=0;i<50;++i) {
        JamesDSPLib d; init(&d,enhanced);
        PROBE_REQUIRE(LiveProgSetParameter(&d,"gain",.75f)==LIVEPROG_PARAMETER_APPLIED);
        char invalid[]="@sample\nthis = ( ;",error[256];
        PROBE_REQUIRE(LiveProgStringParser(&d,invalid,error,sizeof(error))<0);
        PROBE_REQUIRE(error[0] != 0);
        near(value(&d,"gain"),.75f); output(&d,.15f,-.30f);
        PROBE_REQUIRE(d.eel.hostOverrides);
        char replacement[]="@init\ngain=.25;\n@slider\nderived=gain*2;\n@sample\nspl0*=gain; spl1*=gain;";
        load(&d,replacement); near(value(&d,"gain"),.25f); output(&d,.05f,-.10f);
        PROBE_REQUIRE(!d.eel.hostOverrides); probe_fixture_destroy(&d);
    }
}
int main(void) {
    test_live_update(); test_last_override_wins(); test_legacy_reload_required();
    test_rejection_no_mutation(); test_override_allocation_failure(); test_replacement_override_lifetime();
    return 0;
}
