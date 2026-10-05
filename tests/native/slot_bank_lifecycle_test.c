/* Catches slot aliasing, gap termination, implicit chains and partial unwind. */
#include "Effects/liveprogBank.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#define REQUIRE(x) do { if(!(x)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x); exit(1); } } while(0)
static const char *source="@init\ngain=.5; blocks=0; samples=0;\n@slider\nrate_gain=gain*srate/48000;\n@block\nblocks+=1;\n@sample\nsamples+=1; spl0*=gain; spl1*=gain;";
static void near(float a,float b) { REQUIRE(fabsf(a-b)<1e-5f); }
static float value(LiveProgBank *b,unsigned s,const char *name) { float v=123; REQUIRE(LiveProgBankGetVariable(b,s,name,&v)); return v; }
static LiveProgSlotInfo info(LiveProgBank *b,unsigned s) { LiveProgSlotInfo i; REQUIRE(LiveProgBankGetSlotInfo(b,s,&i)); return i; }
static void load(LiveProgBank *b,unsigned s,const char *text) { char e[256]; REQUIRE(LiveProgBankLoad(b,s,text,e,sizeof(e))==1); }
static LiveProgBank *sparse(void) { LiveProgBank *b=LiveProgBankCreate(4,48000); REQUIRE(b); load(b,0,source); load(b,3,source); REQUIRE(LiveProgBankSetEnabled(b,0,1)); REQUIRE(LiveProgBankSetEnabled(b,3,1)); REQUIRE(LiveProgBankSetParameter(b,3,"gain",.75f)==1); return b; }
static void test_configured_counts(void) {
    for(unsigned n=1;n<=4;n++) {
        LiveProgBank *b=LiveProgBankCreate(n,48000); REQUIRE(b && LiveProgBankSlotCount(b)==n);
        for(unsigned s=0;s<n;s++) { LiveProgSlotInfo i=info(b,s); REQUIRE(!i.loaded && !i.enabled && i.variableCount==4 && !i.overrideCount); near(i.effectiveRate,48000); near(value(b,s,"srate"),48000); }
        unsigned bad[]={n,UINT_MAX};
        for(unsigned k=0;k<2;k++) {
            unsigned s=bad[k]; LiveProgSlotInfo i={9,8,7,6,5}; float v=123,l=.2f,r=-.4f; char e[64];
            REQUIRE(!LiveProgBankGetSlotInfo(b,s,&i)); REQUIRE(i.loaded==9 && i.enabled==8 && i.variableCount==7 && i.overrideCount==6 && i.effectiveRate==5);
            REQUIRE(!LiveProgBankGetVariable(b,s,"srate",&v)); near(v,123);
            REQUIRE(!LiveProgBankSetEnabled(b,s,1)); REQUIRE(LiveProgBankSetParameter(b,s,"gain",.75f)==0);
            REQUIRE(LiveProgBankLoad(b,s,source,e,sizeof(e))==-9); REQUIRE(LiveProgBankProcessSlot(b,s,&l,&r,1)==-1); near(l,.2f);near(r,-.4f);
            for(unsigned t=0;t<n;t++) REQUIRE(info(b,t).variableCount==4 && !info(b,t).loaded && !info(b,t).enabled);
        }
        LiveProgBankDestroy(b);
    }
    REQUIRE(!LiveProgBankCreate(0,48000)); REQUIRE(!LiveProgBankCreate(5,48000)); REQUIRE(!LiveProgBankCreate(UINT_MAX,48000));
}
static void test_sparse_slot_rate_restore(void) {
    LiveProgBank *b=sparse(); float rates[]={48000,44100,48000},g0[]={.5f,.459375f,.5f},g3[]={.75f,.6890625f,.75f};
    for(unsigned n=0;n<3;n++) {
        REQUIRE(LiveProgBankRefreshRate(b,rates[n],0)); near(value(b,0,"gain"),.5f);near(value(b,3,"gain"),.75f); near(value(b,0,"rate_gain"),g0[n]);near(value(b,3,"rate_gain"),g3[n]);
        for(unsigned s=0;s<4;s++) { near(value(b,s,"srate"),rates[n]); near(info(b,s).effectiveRate,rates[n]); }
        for(unsigned s=1;s<=2;s++) { LiveProgSlotInfo i=info(b,s); REQUIRE(!i.loaded && !i.enabled && !i.overrideCount && i.variableCount==4); }
        REQUIRE(info(b,0).enabled && info(b,3).enabled); REQUIRE(info(b,0).overrideCount==0 && info(b,3).overrideCount==1);
    }
    LiveProgBankDestroy(b);
}
static void test_explicit_chain_order(void) {
    LiveProgBank *b=sparse(); float l[7],r[7]; for(unsigned i=0;i<7;i++){l[i]=.2f;r[i]=-.4f;}
    REQUIRE(LiveProgBankProcessSlot(b,0,l,r,7)==1); near(value(b,0,"blocks"),1);near(value(b,0,"samples"),7);near(value(b,3,"blocks"),0);near(value(b,3,"samples"),0);
    for(unsigned s=1;s<=2;s++) REQUIRE(LiveProgBankProcessSlot(b,s,l,r,7)==0);
    for(unsigned i=0;i<7;i++){near(l[i],.1f);near(r[i],-.2f);}
    near(value(b,0,"blocks"),1);near(value(b,3,"blocks"),0);
    REQUIRE(LiveProgBankProcessSlot(b,3,l,r,7)==1);
    for(unsigned i=0;i<7;i++){near(l[i],.075f);near(r[i],-.15f);}
    near(value(b,0,"blocks"),1);near(value(b,0,"samples"),7);near(value(b,3,"blocks"),1);near(value(b,3,"samples"),7); LiveProgBankDestroy(b);
}
static void test_independent_replacement(void) {
    LiveProgBank *b=sparse(); float l=.2f,r=-.4f; REQUIRE(LiveProgBankProcessSlot(b,0,&l,&r,1)==1); char e[256];
    REQUIRE(LiveProgBankLoad(b,3,"@sample\nthis = ( ;",e,sizeof(e))<0 && e[0]);
    near(value(b,0,"gain"),.5f);near(value(b,0,"blocks"),1);near(value(b,0,"samples"),1);near(value(b,3,"gain"),.75f); REQUIRE(info(b,0).enabled && info(b,3).enabled && info(b,3).overrideCount==1);
    load(b,3,"@init\ngain=.25;\n@slider\nrate_gain=gain*srate/48000;\n@sample\nspl0*=gain; spl1*=gain;");
    near(value(b,3,"gain"),.25f); REQUIRE(!info(b,3).overrideCount && info(b,3).enabled); near(value(b,0,"gain"),.5f);near(value(b,0,"blocks"),1);near(value(b,0,"samples"),1); REQUIRE(info(b,0).enabled);
    l=.2f;r=-.4f; REQUIRE(LiveProgBankProcessSlot(b,3,&l,&r,1)==1);near(l,.05f);near(r,-.1f); LiveProgBankDestroy(b);
}
static void test_disabled_sparse_refresh(void) {
    LiveProgBank *b=sparse(); REQUIRE(LiveProgBankSetEnabled(b,3,0)); REQUIRE(LiveProgBankRefreshRate(b,44100,0));
    near(value(b,3,"gain"),.75f);near(value(b,3,"rate_gain"),.6890625f);REQUIRE(!info(b,3).enabled && info(b,3).loaded && info(b,3).overrideCount==1);
    float l=.2f,r=-.4f; REQUIRE(LiveProgBankProcessSlot(b,3,&l,&r,1)==0);near(l,.2f);near(r,-.4f);near(value(b,3,"blocks"),0);near(value(b,3,"samples"),0); REQUIRE(info(b,0).enabled); LiveProgBankDestroy(b);
}
static void test_forced_and_rejected_all_slot_rate(void) {
    LiveProgBank *b=LiveProgBankCreate(4,48000); REQUIRE(b);
    const char *s="@init\ngain=.5; init_count+=1;\n@slider\nslider_count+=1; rate_gain=gain*srate/48000;\n@sample\nspl0*=gain; spl1*=gain;";
    load(b,0,s);load(b,3,s);REQUIRE(LiveProgBankSetEnabled(b,0,1));
    /* Unchanged refresh must not execute either lifecycle section. */
    near(value(b,0,"init_count"),1);near(value(b,0,"slider_count"),1);near(value(b,3,"init_count"),1);near(value(b,3,"slider_count"),1);
    REQUIRE(LiveProgBankRefreshRate(b,48000,0)); near(value(b,0,"init_count"),1);near(value(b,0,"slider_count"),1);near(value(b,3,"init_count"),1);near(value(b,3,"slider_count"),1);
    REQUIRE(LiveProgBankRefreshRate(b,48000,1)); near(value(b,0,"init_count"),2);near(value(b,0,"slider_count"),2);near(value(b,3,"init_count"),2);near(value(b,3,"slider_count"),2);
    float invalid[]={0,-1,NAN,INFINITY,-INFINITY};
    for(unsigned n=0;n<5;n++) {
        REQUIRE(!LiveProgBankRefreshRate(b,invalid[n],1));
        for(unsigned k=0;k<4;k++){near(info(b,k).effectiveRate,48000);near(value(b,k,"srate"),48000);}
        near(value(b,0,"init_count"),2);near(value(b,0,"slider_count"),2);near(value(b,3,"init_count"),2);near(value(b,3,"slider_count"),2);
        near(value(b,0,"gain"),.5f);near(value(b,0,"rate_gain"),.5f);near(value(b,3,"gain"),.5f);near(value(b,3,"rate_gain"),.5f); REQUIRE(info(b,0).enabled && !info(b,3).enabled && info(b,3).overrideCount==0);
    }
    LiveProgBankDestroy(b);
}
static void test_partial_constructor_failure(void) { LiveProgBankFailInitializationAfterForTests(2); REQUIRE(!LiveProgBankCreate(4,48000)); LiveProgBank *b=LiveProgBankCreate(4,48000); REQUIRE(b);LiveProgBankDestroy(b); }
static void test_lifetime_cycles(void) { for(int n=0;n<25;n++){LiveProgBank *b=sparse(); char e[256];REQUIRE(LiveProgBankLoad(b,3,"@sample\nthis = ( ;",e,sizeof(e))<0);near(value(b,0,"gain"),.5f);near(value(b,3,"gain"),.75f);LiveProgBankDestroy(b);} }
int main(void) { test_configured_counts(); test_sparse_slot_rate_restore(); test_explicit_chain_order(); test_independent_replacement(); test_disabled_sparse_refresh(); test_forced_and_rejected_all_slot_rate(); test_partial_constructor_failure();test_lifetime_cycles();return 0; }
