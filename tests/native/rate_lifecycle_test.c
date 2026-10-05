#include "probe_support.h"
#include <math.h>
#include "generalDSP/spectralInterpolatorFloat.h"
static char source[]="@init\ngain=.5; init_count+=1; history=0;\n@slider\nslider_count+=1; rate_gain=gain*srate/48000; seen_init=init_count;\n@sample\nhistory+=1; spl0*=gain; spl1*=gain;";
static void near(float actual,float expected) { PROBE_REQUIRE(fabsf(actual-expected)<1e-5f); }
static float value(JamesDSPLib *d,const char *name) {
    float v; PROBE_REQUIRE(probe_observe_variable(d,name,&v)); return v;
}
static void load(JamesDSPLib *d,char *text) {
    char error[256]; PROBE_REQUIRE(LiveProgStringParser(d,text,error,sizeof(error))==1);
}
static void init(JamesDSPLib *d) {
    PROBE_REQUIRE(probe_fixture_init(d,48000)); load(d,source);
    PROBE_REQUIRE(probe_fixture_prepare(d,77)); LiveProgEnable(d);
}
static int refresh(JamesDSPLib *d,float rate,int force) {
    jdsp_lock(d); int result=LiveProgRefreshSampleRatePaused(d,rate,force); jdsp_unlock(d);
    if(result) d->fs=rate;
    return result;
}
static void test_rate_refresh_overrides(void) {
    JamesDSPLib d; init(&d);
    near(value(&d,"init_count"),1); near(value(&d,"slider_count"),1);
    PROBE_REQUIRE(LiveProgSetParameter(&d,"gain",.75f)==LIVEPROG_PARAMETER_APPLIED);
    float rates[]={48000,44100,48000},derived[]={.75f,.6890625f,.75f};
    float inits[]={1,2,3},sliders[]={2,3,4};
    for(int i=0;i<3;++i) {
        PROBE_REQUIRE(refresh(&d,rates[i],0)); near(value(&d,"rate_gain"),derived[i]);
        near(value(&d,"gain"),.75f); near(value(&d,"init_count"),inits[i]);
        near(value(&d,"seen_init"),inits[i]); near(value(&d,"slider_count"),sliders[i]);
        near(value(&d,"srate"),rates[i]);
    }
    probe_fixture_destroy(&d);
}
static void test_refresh_history_policy(void) {
    JamesDSPLib d; init(&d); LiveProgProcess(&d,7); near(value(&d,"history"),7);
    PROBE_REQUIRE(refresh(&d,48000,0)); near(value(&d,"history"),7);
    near(value(&d,"init_count"),1); near(value(&d,"slider_count"),1);
    PROBE_REQUIRE(refresh(&d,48000,1)); near(value(&d,"history"),0);
    near(value(&d,"init_count"),2); near(value(&d,"slider_count"),2); probe_fixture_destroy(&d);
}
static void test_invalid_rate_preserves_state(void) {
    JamesDSPLib d; init(&d);
    float rates[]={0,-1,NAN,INFINITY,-INFINITY};
    for(int i=0;i<5;++i) {
        PROBE_REQUIRE(!refresh(&d,rates[i],1)); near(value(&d,"srate"),48000);
        near(value(&d,"init_count"),1); near(value(&d,"slider_count"),1);
        near(value(&d,"gain"),.5f); near(value(&d,"rate_gain"),.5f);
    }
    probe_fixture_destroy(&d);
}
static void test_disabled_loaded_refresh(void) {
    JamesDSPLib d; init(&d); LiveProgDisable(&d); d.eel.active=0;
    PROBE_REQUIRE(refresh(&d,44100,0)); near(value(&d,"rate_gain"),.459375f);
    PROBE_REQUIRE(!d.liveprogEnabled && !d.eel.active); probe_fixture_destroy(&d);
}
static void test_replacement_refresh(void) {
    JamesDSPLib d; init(&d);
    PROBE_REQUIRE(LiveProgSetParameter(&d,"gain",.75f)==LIVEPROG_PARAMETER_APPLIED);
    char invalid[]="@sample\nthis = ( ;",error[256];
    PROBE_REQUIRE(LiveProgStringParser(&d,invalid,error,sizeof(error))<0);
    PROBE_REQUIRE(refresh(&d,44100,0)); near(value(&d,"gain"),.75f); near(value(&d,"rate_gain"),.6890625f);
    char replacement[]="@init\ngain=.25;\n@slider\nrate_gain=gain*srate/48000;\n@sample\nspl0*=gain;";
    load(&d,replacement); PROBE_REQUIRE(refresh(&d,48000,0));
    near(value(&d,"gain"),.25f); near(value(&d,"rate_gain"),.25f); probe_fixture_destroy(&d);
}
static void test_controller_effective_rate(void) {
    JamesDSPGlobalMemoryAllocation();
    JamesDSPLib *d=calloc(1,sizeof(*d)); PROBE_REQUIRE(d);
    JamesDSPInit(d,77,48000); load(d,source); LiveProgEnable(d);
    PROBE_REQUIRE(LiveProgSetParameter(d,"gain",.75f)==LIVEPROG_PARAMETER_APPLIED);
    JamesDSPSetSampleRate(d,96000,0);
    PROBE_REQUIRE(d->enableASRC && d->trueSampleRate==96000 && d->fs==48000);
    near(value(d,"srate"),48000); near(value(d,"rate_gain"),.75f);
    near(value(d,"init_count"),1);
    JamesDSPSetDirectSampleRate(d,1); JamesDSPSetSampleRate(d,96000,0);
    PROBE_REQUIRE(!d->enableASRC && d->fs==96000);
    near(value(d,"srate"),96000); near(value(d,"gain"),.75f); near(value(d,"rate_gain"),1.5f);
    near(value(d,"init_count"),2); near(value(d,"slider_count"),3);
    JamesDSPSetSampleRate(d,96000,0); near(value(d,"init_count"),2);
    JamesDSPSetSampleRate(d,96000,1); near(value(d,"init_count"),3);
    JamesDSPFree(d); free(d); JamesDSPGlobalMemoryDeallocation();
}
static void test_spectral_interpolator_endpoint(void) {
    unsigned int bands,gridSize;
    size_t bytes=EstimateMemorySpectralInterpolator(&bands,256,1.5,&gridSize);
    PROBE_REQUIRE(bytes && bands && gridSize);
    char *state=malloc(bytes); float *grid=malloc(gridSize*sizeof(float));
    PROBE_REQUIRE(state && grid);
    InitSpectralInterpolator(state,bands,256,1.5);
    for(unsigned int i=0;i<gridSize;++i) grid[i]=.5f;
    float expanded[256];
    PROBE_REQUIRE(LerpSpectralInterpolator(state,gridSize,grid,256,expanded)==0);
    for(int i=0;i<256;++i) near(expanded[i],.5f);
    free(grid); free(state);
}
int main(void) {
    test_spectral_interpolator_endpoint(); test_rate_refresh_overrides(); test_refresh_history_policy(); test_invalid_rate_preserves_state();
    test_disabled_loaded_refresh(); test_replacement_refresh(); test_controller_effective_rate(); return 0;
}
