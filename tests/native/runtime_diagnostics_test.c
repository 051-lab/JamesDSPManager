/* Incorrect source mapping, stale compiler locations, aliasing or failed-load mutation break these tests. */
#include "Effects/liveprogRuntime.h"
#include "Effects/liveprogProgramInternal.h"
#include "Effects/eel2/ns-eel.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <math.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x);exit(1);}}while(0)
static const char*half="@init\ngain=.5; blocks=0; samples=0;\n@slider\nderived=gain;\n@block\nblocks+=1;\n@sample\nsamples+=1; spl0*=gain; spl1*=gain;";
static LiveProgRuntime*create(void){LiveProgRuntimeFormat f={48000,77,2};LiveProgRuntime*r=LiveProgRuntimeCreate(1,&f);CHECK(r);LiveProgCandidate*c=NULL;CHECK(LiveProgRuntimePrepareWithDiagnostic(r,0,half,&c,NULL)==1&&c);CHECK(LiveProgRuntimePublish(r,&c)==1&&!c);CHECK(LiveProgRuntimeSetEnabled(r,0,1)==1);return r;}
static float value(LiveProgRuntime*r,const char*n){float v;CHECK(LiveProgRuntimeGetVariable(r,0,n,&v)==1);return v;}
static void process(LiveProgRuntime*r){LiveProgProcessingLease*l=LiveProgProcessingLeaseCreate();CHECK(l&&LiveProgRuntimeTryAcquire(r,l)==1);float a=.2f,b=-.4f;LiveProgAudioBlock block={&a,&b,1,1};unsigned mask=0;CHECK(LiveProgProcessingLeaseProcessBlock(l,&block,&mask)==1&&mask==1);CHECK(fabsf(a-.1f)<1e-5f&&fabsf(b+.2f)<1e-5f);CHECK(LiveProgProcessingLeaseRelease(l)==1);CHECK(LiveProgProcessingLeaseDestroy(&l)==1);}
static void destroy(LiveProgRuntime**r){CHECK(LiveProgRuntimeReclaim(*r,NULL)==1);CHECK(LiveProgRuntimeBeginClose(*r)==1);CHECK(LiveProgRuntimeDestroy(r)==1&&!*r);}
static void test_all_four_original_source_locations(void){
 LiveProgRuntime*r=create();process(r);LiveProgRuntimeInfo before,after;CHECK(LiveProgRuntimeGetInfo(r,&before)==1);
 const char*sources[]={"metadata\r\n@sample\r\nspl0*=.5;\r\n@init\r\nx=(;", "metadata\r\n@sample\r\nspl0*=.5;\r\n @slider\r\nx=(;", "metadata\r\n@sample\r\nspl0*=.5;\r\n\t@block\r\nx=(;", "metadata\r\n@init\r\nx=1;\r\n@sample\r\nx=(;"};int codes[]={-1,-4,-5,-3};
 for(int i=0;i<4;i++){LiveProgCandidate*c=NULL;LiveProgDiagnostic d;CHECK(LiveProgRuntimePrepareWithDiagnostic(r,0,sources[i],&c,&d)==LIVEPROG_RUNTIME_FAILED&&!c);CHECK(d.kind==LIVEPROG_DIAGNOSTIC_COMPILE&&d.section==i+1&&d.sourceLine==5&&d.sectionLine==1&&d.loadResult==codes[i]);CHECK(!strncmp(d.message,"1:",2));CHECK(LiveProgRuntimeGetInfo(r,&after)==1&&after.revision==before.revision&&after.format.frameCapacity==77);CHECK(value(r,"blocks")==1&&value(r,"samples")==1&&value(r,"gain")==.5f);}
 LiveProgCandidate*c=NULL;LiveProgDiagnostic d;CHECK(LiveProgRuntimePrepareWithDiagnostic(r,0,"preamble\n@sample\nx=1;\nx=(;",&c,&d)==-5);CHECK(d.sourceLine==4&&d.sectionLine==2);
 CHECK(LiveProgRuntimePrepareWithDiagnostic(r,0,"preamble\n@sample\nx=(",&c,&d)==-5&&d.sourceLine==3&&d.sectionLine==1);
 CHECK(LiveProgRuntimePrepareWithDiagnostic(r,0,"@sample\n/* only */",&c,&d)==-5&&d.sourceLine==1&&d.sectionLine==0&&d.section==4&&d.kind==6);
 process(r);CHECK(value(r,"blocks")==2&&value(r,"samples")==2);destroy(&r);
}
static void test_diagnostics_are_owned_and_reset(void){
 LiveProgBank*b=LiveProgBankCreate(1,48000);CHECK(b);LiveProgDiagnostic d;CHECK(LiveProgBankLoadWithDiagnostic(b,0,"@slider\nx=(;\n@sample\nspl0=1;",&d)==-4);LiveProgDiagnostic saved=d;CHECK(d.sourceLine==2&&d.sectionLine==1);
 CHECK(LiveProgBankLoadWithDiagnostic(b,0,half,&d)==1);CHECK(d.kind==0&&d.section==0&&d.sourceLine==0&&d.sectionLine==0&&d.loadResult==1&&!d.message[0]);LiveProgBankDestroy(b);CHECK(saved.kind==6&&saved.sourceLine==2&&saved.sectionLine==1&&!strncmp(saved.message,"1:",2));
 NSEEL_VMCTX vm=NSEEL_VM_alloc();CHECK(vm);CHECK(!NSEEL_code_compile(vm,"x=(;",35));CHECK(NSEEL_code_geterror_line(vm)==36);NSEEL_CODEHANDLE h=NSEEL_code_compile(vm,"x=1;",0);CHECK(h&&NSEEL_code_geterror_line(vm)==0);NSEEL_code_free(h);CHECK(!NSEEL_code_compile(vm,"x=(;",0)&&NSEEL_code_geterror_line(vm)==1);CHECK(!NSEEL_code_compile(vm,"",0)&&NSEEL_code_geterror_line(vm)==0);CHECK(!NSEEL_code_compile(vm,NULL,0)&&NSEEL_code_geterror_line(vm)==0);CHECK(!NSEEL_code_compile(vm,"x=(;",INT_MAX)&&NSEEL_code_geterror_line(vm)==0);CHECK(NSEEL_code_geterror_line(NULL)==0);NSEEL_VM_free(vm);
 b=LiveProgBankCreate(1,48000);CHECK(b);struct{char pre,byte,post;}guard={'a','b','c'};CHECK(LiveProgBankLoad(b,0,"@unknown\n@sample\nx=1;",&guard.byte,1)==-8&&guard.pre=='a'&&!guard.byte&&guard.post=='c');guard.byte='b';CHECK(LiveProgBankLoad(b,0,"@sample\nx=(;",&guard.byte,0)==-3&&guard.byte=='b');CHECK(LiveProgBankLoad(b,0,half,NULL,999)==1);CHECK(LiveProgBankLoadWithDiagnostic(b,0,"@sample\nx=(;",NULL)==-3);LiveProgBankDestroy(b);
}
static void test_failed_prepare_diagnostics_and_admission(void){
 int32_t stats[5];memcpy(stats,NSEEL_getstats(),sizeof(stats));LiveProgRuntime*r=create();process(r);LiveProgRuntimeInfo before,after;CHECK(LiveProgRuntimeGetInfo(r,&before)==1);LiveProgDiagnostic d;LiveProgCandidate*c=NULL;
 for(int i=0;i<2;i++){if(i==0)LiveProgRuntimeFailNextCandidateAllocationForTests();else LiveProgProgramFailAfterSectionsForTests(2);CHECK(LiveProgRuntimePrepareWithDiagnostic(r,0,half,&c,&d)==-5&&!c);CHECK(d.kind==7&&d.loadResult==-7&&d.section==0&&d.sourceLine==0&&d.sectionLine==0&&d.message[0]);CHECK(LiveProgRuntimeGetInfo(r,&after)==1&&after.revision==before.revision&&after.format.effectiveRate==before.format.effectiveRate);CHECK(value(r,"gain")==.5f&&value(r,"blocks")==1&&value(r,"samples")==1);}
 CHECK(LiveProgRuntimePrepareWithDiagnostic(r,0,"@sample\nx=1;\n@sample\nx=2;",&c,&d)==-5&&!c&&d.kind==3&&d.section==4&&d.sourceLine==3&&d.loadResult==-6);
 CHECK(LiveProgRuntimePrepareWithDiagnostic(r,0,"@unknown\n@sample\nx=1;",&c,&d)==-5&&!c&&d.kind==4&&d.section==0&&d.sourceLine==1&&d.loadResult==-8);
 CHECK(LiveProgRuntimePrepareWithDiagnostic(r,0,"@sample junk\n@sample\nx=1;",&c,&d)==-5&&!c&&d.kind==5&&d.sourceLine==1);
 CHECK(LiveProgRuntimePrepareWithDiagnostic(NULL,0,half,&c,&d)==-1&&d.kind==1&&d.loadResult==-9);
 LiveProgProcessingLease*l=LiveProgProcessingLeaseCreate();CHECK(l&&LiveProgRuntimeTryAcquire(r,l)==1);memset(&d,0xab,sizeof(d));LiveProgDiagnostic sentinel=d;CHECK(LiveProgRuntimePrepareWithDiagnostic(r,0,half,&c,&d)==0&&!memcmp(&d,&sentinel,sizeof(d)));int code=123;char e[8]="same";CHECK(LiveProgRuntimePrepare(r,0,half,&c,&code,e,sizeof(e))==0&&code==123&&!strcmp(e,"same"));CHECK(LiveProgProcessingLeaseRelease(l)==1);CHECK(LiveProgProcessingLeaseDestroy(&l)==1);CHECK(LiveProgRuntimeBeginClose(r)==1);CHECK(LiveProgRuntimePrepareWithDiagnostic(r,0,half,&c,&d)==-2&&!memcmp(&d,&sentinel,sizeof(d)));CHECK(LiveProgRuntimeReclaim(r,NULL)==1&&LiveProgRuntimeDestroy(&r)==1);CHECK(!memcmp(stats,NSEEL_getstats(),sizeof(stats)));
}
int main(void){test_all_four_original_source_locations();test_diagnostics_are_owned_and_reset();test_failed_prepare_diagnostics_and_admission();return 0;}
