/* Detached candidates must not mutate the active VM or admit worker code. */
#include "Effects/liveprogBank.h"
#include "Effects/liveprogProgramInternal.h"
#include "Effects/eel2/ns-eel.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define REQUIRE(x) do { if(!(x)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x); exit(1); } } while(0)
static void near(float a,float b) { REQUIRE(fabsf(a-b)<1e-5f); }
static const char *half="@init\ngain=.5;\n@slider\nderived=gain*2;\n@block\nblocks+=1;\n@sample\nspl0*=gain; spl1*=gain;";
static const char *quarter="@init\ngain=.25;\n@slider\nderived=gain*2;\n@sample\nspl0*=gain; spl1*=gain;";
static void process(LiveProgBank *b,float left,float right) { float l=.2f,r=-.4f; REQUIRE(LiveProgBankProcessSlot(b,0,&l,&r,1)==LIVEPROG_PROCESS_PROCESSED); near(l,left);near(r,right); }
static void test_detached_prepare(void) {
    int32_t before[5];memcpy(before,NSEEL_getstats(),sizeof(before));
    LiveProgBank *b=LiveProgBankCreate(1,48000);REQUIRE(b);char error[256];
    REQUIRE(LiveProgBankLoad(b,0,half,error,sizeof(error))==1);REQUIRE(LiveProgBankSetEnabled(b,0,1));
    LiveProgPreparedProgram *p=NULL;REQUIRE(LiveProgProgramPrepare(48000,quarter,1,&p,error,sizeof(error))==1 && p && !error[0]);
    process(b,.1f,-.2f);REQUIRE(!LiveProgBankExchangePrepared(b,1,p));process(b,.1f,-.2f);
    REQUIRE(LiveProgBankExchangePrepared(b,0,p));process(b,.05f,-.1f);LiveProgProgramDestroy(p);p=NULL;
    REQUIRE(LiveProgProgramPrepare(44100,half,1,&p,error,sizeof(error))==1);REQUIRE(!LiveProgBankExchangePrepared(b,0,p));process(b,.05f,-.1f);LiveProgProgramDestroy(p);p=NULL;
    REQUIRE(LiveProgProgramPrepare(48000,"@sample\nx = ( ;",1,&p,error,sizeof(error))<0 && !p && error[0]);process(b,.05f,-.1f);
    REQUIRE(LiveProgProgramPrepare(0,half,1,&p,error,sizeof(error))==-9 && !p);
    REQUIRE(LiveProgProgramPrepare(48000,NULL,1,&p,error,sizeof(error))==-9 && !p);
    REQUIRE(LiveProgProgramPrepare(48000,half,2,&p,error,sizeof(error))==-9 && !p);
    LiveProgProgramDestroy(NULL);LiveProgBankDestroy(b);REQUIRE(!memcmp(before,NSEEL_getstats(),sizeof(before)));
}
static void forbidden(const char *source) {
    char error[128];memset(error,'!',sizeof(error));LiveProgPreparedProgram *p=NULL;
    int result=LiveProgProgramPrepare(48000,source,1,&p,error,sizeof(error));
    if(result>=0 || p || !strstr(error,"static/no-worker")) { fprintf(stderr,"Rejected profile expected: %d, %s\n%s\n",result,error,source);exit(1); }
    REQUIRE(memchr(error,0,sizeof(error)));
}
static void test_static_profile(void) {
    const char *names[]={"eval","evalFile","ThreadInit","ThreadCreate","ThreadJoin","ThreadMutexLock","ThreadMutexUnlock"};
    for(unsigned f=0;f<7;f++) for(unsigned section=0;section<4;section++) {
        char call[96],source[512];snprintf(call,sizeof(call),"%s(\"x=1;\");",names[f]);
        snprintf(source,sizeof(source),"@init\n%s dummy=0;\n@slider\n%s dummy=0;\n@block\n%s dummy=0;\n@sample\n%s\nspl0*=.5; spl1*=.5;",section==0?call:"",section==1?call:"",section==2?call:"",section==3?call:"");forbidden(source);
    }
    forbidden("@init\nfunction hidden(x)(ThreadInit(x));\n@sample\nspl0*=.5;");
    forbidden("@sample\n0 ? eval(\"x=1;\") : 0;");
    forbidden("@sample\nEVAL(\"x=1;\");");
    forbidden("@sample\nns.ThreadInit(\"x=1;\");");
    LiveProgPreparedProgram *p=NULL;char error[256];
    REQUIRE(LiveProgProgramPrepare(48000,"@init\ntext=\"eval ThreadInit evalFile\"; gain=.5; // ThreadJoin(0)\n@sample\nspl0*=gain+sin(0); spl1*=gain;",1,&p,error,sizeof(error))==1);
    LiveProgProgramDestroy(p);p=NULL;
    REQUIRE(LiveProgProgramPrepare(48000,"@init\ngain=.5; eval(\"gain=.7;\");\n@sample\nspl0*=gain; spl1*=gain;",0,&p,error,sizeof(error))==1);
    LiveProgBank *b=LiveProgBankCreate(1,48000);REQUIRE(b);REQUIRE(LiveProgBankExchangePrepared(b,0,p));LiveProgProgramDestroy(p);REQUIRE(LiveProgBankSetEnabled(b,0,1));process(b,.14f,-.28f);LiveProgBankDestroy(b);
}
static void test_partial_compile_unwind(void) {
    int32_t before[5];memcpy(before,NSEEL_getstats(),sizeof(before));
    LiveProgBank *b=LiveProgBankCreate(1,48000);REQUIRE(b);char error[256];
    REQUIRE(LiveProgBankLoad(b,0,half,error,sizeof(error))==1);REQUIRE(LiveProgBankSetEnabled(b,0,1));
    int32_t loaded[5];memcpy(loaded,NSEEL_getstats(),sizeof(loaded));
    LiveProgPreparedProgram *p=NULL;LiveProgProgramFailAfterSectionsForTests(2);
    REQUIRE(LiveProgProgramPrepare(48000,half,1,&p,error,sizeof(error))==-7 && !p);
    REQUIRE(!memcmp(loaded,NSEEL_getstats(),sizeof(loaded)));process(b,.1f,-.2f);
    REQUIRE(LiveProgProgramPrepare(48000,quarter,1,&p,error,sizeof(error))==1);
    int32_t handles=NSEEL_getstats()[4];REQUIRE(LiveProgBankExchangePrepared(b,0,p));REQUIRE(NSEEL_getstats()[4]==handles);
    LiveProgProgramDestroy(p);process(b,.05f,-.1f);LiveProgBankDestroy(b);
    REQUIRE(!memcmp(before,NSEEL_getstats(),sizeof(before)));
}
int main(void) { test_detached_prepare();test_static_profile();test_partial_compile_unwind();return 0; }
