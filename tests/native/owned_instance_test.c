/* Catches loss of owned state, unsafe arguments, replacement and unwind regressions. */
#include "Effects/liveprogBank.h"
#include "jdsp_header.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define REQUIRE(x) do { if(!(x)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x); exit(1); } } while(0)
static void near(float a,float b) { REQUIRE(fabsf(a-b)<1e-5f); }
static float value(LiveProgBank *b,const char *name) { float v=123; REQUIRE(LiveProgBankGetVariable(b,0,name,&v)); return v; }
static LiveProgSlotInfo info(LiveProgBank *b) { LiveProgSlotInfo i; REQUIRE(LiveProgBankGetSlotInfo(b,0,&i)); return i; }
static const char *source="@init\ngain=.5;\n@slider\nderived=gain*2;\n@sample\nspl0*=gain; spl1*=gain;";
static void process(LiveProgBank *b,float gain) { float l=.2f,r=-.4f; REQUIRE(LiveProgBankProcessSlot(b,0,&l,&r,1)==LIVEPROG_PROCESS_PROCESSED); near(l,.2f*gain); near(r,-.4f*gain); }
static void test_owned_instance(void) {
    LiveProgBank *b=LiveProgBankCreate(1,48000); REQUIRE(b && LiveProgBankSlotCount(b)==1);
    LiveProgSlotInfo i=info(b); REQUIRE(!i.loaded && !i.enabled && i.variableCount==4 && i.overrideCount==0); near(i.effectiveRate,48000); near(value(b,"SRATE"),48000);
    float sentinel=123; REQUIRE(!LiveProgBankGetVariable(b,0,"absent",&sentinel)); near(sentinel,123); REQUIRE(info(b).variableCount==4);
    REQUIRE(!LiveProgBankSetEnabled(b,0,1)); float l=.2f,r=-.4f;
    REQUIRE(LiveProgBankProcessSlot(b,0,&l,&r,1)==LIVEPROG_PROCESS_BYPASSED); near(l,.2f); near(r,-.4f);
    char error[256]; REQUIRE(LiveProgBankLoad(b,0,source,error,sizeof(error))==1); REQUIRE(!error[0]); REQUIRE(info(b).variableCount==6);
    REQUIRE(LiveProgBankSetEnabled(b,0,1)); process(b,.5f);
    REQUIRE(LiveProgBankSetParameter(b,0,"gain",.75f)==LIVEPROG_PARAMETER_APPLIED); near(value(b,"gain"),.75f); near(value(b,"derived"),1.5f); REQUIRE(info(b).overrideCount==1);
    REQUIRE(LiveProgBankLoad(b,0,"@sample\nthis = ( ;",error,sizeof(error))<0 && error[0]); REQUIRE(info(b).enabled); process(b,.75f);
    REQUIRE(LiveProgBankLoad(b,0,"@init\ngain=.25;\n@slider\nderived=gain*2;\n@sample\nspl0*=gain; spl1*=gain;",error,sizeof(error))==1); REQUIRE(info(b).enabled && !info(b).overrideCount); process(b,.25f);
    REQUIRE(LiveProgBankSetEnabled(b,0,0)); l=.2f;r=-.4f; REQUIRE(LiveProgBankProcessSlot(b,0,&l,&r,1)==LIVEPROG_PROCESS_BYPASSED); near(l,.2f);near(r,-.4f);
    LiveProgBankDestroy(b);
}
static void test_invalid_arguments(void) {
    LiveProgBank *b=LiveProgBankCreate(1,48000); REQUIRE(b); char error[64]; float l=.2f,r=-.4f,v=123;
    unsigned slots[]={1,UINT_MAX};
    for(size_t n=0;n<2;n++) {
        LiveProgSlotInfo i={9,8,7,6,5};
        REQUIRE(LiveProgBankLoad(b,slots[n],source,error,sizeof(error))==LIVEPROG_LOAD_INVALID_ARGUMENT); REQUIRE(!strcmp(error,"Invalid LiveProg bank, slot or source"));
        REQUIRE(!LiveProgBankSetEnabled(b,slots[n],1)); REQUIRE(LiveProgBankSetParameter(b,slots[n],"gain",1)==LIVEPROG_PARAMETER_REJECTED);
        REQUIRE(!LiveProgBankGetSlotInfo(b,slots[n],&i)); REQUIRE(i.loaded==9 && i.enabled==8 && i.variableCount==7 && i.overrideCount==6 && i.effectiveRate==5);
        REQUIRE(!LiveProgBankGetVariable(b,slots[n],"srate",&v)); REQUIRE(v==123);
        REQUIRE(LiveProgBankProcessSlot(b,slots[n],&l,&r,1)==LIVEPROG_PROCESS_REJECTED);
    }
    REQUIRE(LiveProgBankLoad(NULL,0,source,error,sizeof(error))==-9); REQUIRE(LiveProgBankLoad(b,0,NULL,error,sizeof(error))==-9);
    REQUIRE(!LiveProgBankSetEnabled(NULL,0,0)); REQUIRE(!LiveProgBankGetSlotInfo(NULL,0,NULL)); REQUIRE(!LiveProgBankGetSlotInfo(b,0,NULL));
    REQUIRE(!LiveProgBankGetVariable(NULL,0,"srate",&v)); REQUIRE(!LiveProgBankGetVariable(b,0,NULL,&v)); REQUIRE(!LiveProgBankGetVariable(b,0,"srate",NULL));
    REQUIRE(LiveProgBankSetParameter(NULL,0,"gain",1)==0); REQUIRE(LiveProgBankSetParameter(b,0,NULL,1)==0);
    REQUIRE(LiveProgBankProcessSlot(NULL,0,&l,&r,1)==-1); REQUIRE(LiveProgBankProcessSlot(b,0,NULL,&r,1)==-1); REQUIRE(LiveProgBankProcessSlot(b,0,&l,NULL,1)==-1); REQUIRE(LiveProgBankProcessSlot(b,0,&l,&r,0)==-1);
    near(l,.2f);near(r,-.4f); REQUIRE(info(b).variableCount==4 && !info(b).loaded && !info(b).enabled); LiveProgBankDestroy(b);
    REQUIRE(!LiveProgBankCreate(0,48000)); REQUIRE(!LiveProgBankCreate(5,48000)); REQUIRE(!LiveProgBankCreate(UINT_MAX,48000));
    REQUIRE(!LiveProgBankCreate(1,0)); REQUIRE(!LiveProgBankCreate(1,NAN)); REQUIRE(!LiveProgBankCreate(1,INFINITY));
    REQUIRE(LiveProgBankSlotCount(NULL)==0); LiveProgBankDestroy(NULL);
}
static void test_invalid_load_diagnostic(void) {
    LiveProgBank *b=LiveProgBankCreate(1,48000); REQUIRE(b); char error[64];
    int result=LiveProgBankLoad(b,0,NULL,error,sizeof(error));
    REQUIRE(result==LIVEPROG_LOAD_INVALID_ARGUMENT);
    REQUIRE(!strcmp(error,"Invalid LiveProg bank, slot or source"));
    REQUIRE(!strcmp(checkErrorCode(result),error));
    result=LiveProgBankLoad(b,1,source,error,sizeof(error));
    REQUIRE(result==LIVEPROG_LOAD_INVALID_ARGUMENT);
    REQUIRE(!strcmp(error,"Invalid LiveProg bank, slot or source"));
    REQUIRE(!strcmp(checkErrorCode(result),error)); LiveProgBankDestroy(b);
}
static void test_constructor_unwind(void) {
    LiveProgBankFailInitializationAfterForTests(0); REQUIRE(!LiveProgBankCreate(1,48000));
    LiveProgBank *b=LiveProgBankCreate(1,48000); REQUIRE(b); LiveProgBankDestroy(b);
}
int main(void) { test_invalid_load_diagnostic(); test_invalid_arguments(); test_constructor_unwind(); for(int i=0;i<25;i++) test_owned_instance(); return 0; }
