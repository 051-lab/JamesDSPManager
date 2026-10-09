/* Removing lexical state, marker rejection or transactional loads breaks these tests. */
#include "Effects/liveprogSourceInternal.h"
#include "Effects/liveprogProgramInternal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x);exit(1);} }while(0)
static float value(LiveProgBank*b,const char*n){float v;CHECK(LiveProgBankGetVariable(b,0,n,&v));return v;}
static unsigned observed;
static void observer(unsigned slot,const char*event,void*opaque){(void)slot;(void)event;(void)opaque;observed++;}
static void test_headers_and_original_slices(void){
 const char*s="owner's metadata\r\n\t@sample // run\r\nspl0*=gain; spl1*=gain;\r\n @block\r\nblocks+=1;\r\n@slider\r\n// nothing\r\n@init\r\ngain=.5; blocks=0;";
 LiveProgSourceSection a[4];LiveProgDiagnostic d;CHECK(LiveProgSourceParse(s,a,&d)==1);
 CHECK(a[3].markerLine==2&&a[3].bodyLine==3&&a[0].markerLine==8&&a[0].bodyLine==9);
 const char*body="spl0*=gain; spl1*=gain;\r\n";CHECK(a[3].length==strlen(body)&&!memcmp(a[3].start,body,strlen(body)));
 CHECK(a[0].length==strlen("gain=.5; blocks=0;")&&a[0].hasCode&&!a[1].hasCode);
 const char*orders[]={"@init\nx=1;\n@slider\nx+=1;\n@block\nx+=1;\n@sample\nspl0*=x;","@block\nx+=1;\n@init\nx=1;\n@sample\nspl0*=x;\n@slider\nx+=1;","@slider\nx+=1;\n@sample\nspl0*=x;\n@init\nx=1;\n@block\nx+=1;"};
 for(size_t n=0;n<3;n++){CHECK(LiveProgSourceParse(orders[n],a,&d)==1);for(int i=0;i<4;i++)CHECK(a[i].present&&a[i].hasCode);}
 LiveProgBank*b=LiveProgBankCreate(1,48000);char e[256];CHECK(b&&LiveProgBankLoad(b,0,s,e,sizeof(e))==1);CHECK(LiveProgBankSetEnabled(b,0,1));float l=.2f,r=-.4f;CHECK(LiveProgBankProcessSlot(b,0,&l,&r,1)==1);CHECK(fabsf(l-.1f)<1e-5f&&fabsf(r+.2f)<1e-5f&&value(b,"blocks")==1);LiveProgBankDestroy(b);
}
static void bad(const char*s,int result,LiveProgDiagnosticKind kind,LiveProgSection section,size_t line){LiveProgSourceSection a[4];LiveProgDiagnostic d;memset(&d,0xaa,sizeof(d));CHECK(LiveProgSourceParse(s,a,&d)==result);CHECK(d.kind==kind&&d.section==section&&d.sourceLine==line&&d.sectionLine==0&&d.loadResult==result);CHECK(memchr(d.message,0,sizeof(d.message)));}
static void test_invalid_marker_locations(void){
 bad("@sample\nspl0=1;\n@sample\nspl0=2;",-6,LIVEPROG_DIAGNOSTIC_DUPLICATE_SECTION,LIVEPROG_SECTION_SAMPLE,3);
 bad("@unknown\nx=1;\n@sample\nspl0=1;",-8,LIVEPROG_DIAGNOSTIC_UNSUPPORTED_SECTION,LIVEPROG_SECTION_NONE,1);
 bad("meta\n@sample junk\n@sample\nspl0=1;",-8,LIVEPROG_DIAGNOSTIC_MALFORMED_MARKER,LIVEPROG_SECTION_NONE,2);
 bad("@\n@sample\nspl0=1;",-8,LIVEPROG_DIAGNOSTIC_MALFORMED_MARKER,LIVEPROG_SECTION_NONE,1);
 bad("metadata",-2,LIVEPROG_DIAGNOSTIC_MISSING_SAMPLE,LIVEPROG_SECTION_SAMPLE,0);
 bad(NULL,-9,LIVEPROG_DIAGNOSTIC_INVALID_ARGUMENT,LIVEPROG_SECTION_NONE,0);LiveProgDiagnostic d;CHECK(LiveProgSourceParse("@sample\nx=1;",NULL,&d)==-9);
}
static void test_lexical_markers_and_empty_sections(void){
 LiveProgSourceSection a[4];LiveProgDiagnostic d;const char*s="/*\n@sample\n@unknown\n*/\n@init\n/*\n@sample\n*/\n@slider\n // blank\n@block\n\t\r\n@sample\nspl0=.1;";CHECK(LiveProgSourceParse(s,a,&d)==1&&!a[0].hasCode&&!a[1].hasCode&&!a[2].hasCode);
 CHECK(LiveProgSourceParse("@sample\n\"escaped \\\"\n@unknown\n\"; 'x\n@sample\n'; // @sample",a,&d)==1&&a[3].hasCode);
 LiveProgBank*b=LiveProgBankCreate(1,48000);char e[256];CHECK(b&&LiveProgBankLoad(b,0,s,e,sizeof(e))==1);
 CHECK(LiveProgBankLoad(b,0,"@sample\n /* blank */ // blank",e,sizeof(e))==-3);CHECK(LiveProgBankLoad(b,0,"@sample",e,sizeof(e))==-3);
 CHECK(LiveProgBankLoad(b,0,"@slider\nx=(;\n@sample\nspl0=1;",e,sizeof(e))==-4);
 CHECK(LiveProgSourceParse("@sample\n/* unfinished",a,&d)==-3&&d.kind==LIVEPROG_DIAGNOSTIC_COMPILE&&d.sourceLine==2&&d.sectionLine==1);LiveProgBankDestroy(b);
}
static void test_parser_failure_preserves_loaded_bank(void){
 LiveProgBank*b=LiveProgBankCreate(1,48000);char e[256];CHECK(b&&LiveProgBankLoad(b,0,"@init\ngain=.5; blocks=0; samples=0;\n@slider\nx=gain;\n@block\nblocks+=1;\n@sample\nsamples+=1; spl0*=gain; spl1*=gain;",e,sizeof(e))==1);CHECK(LiveProgBankSetEnabled(b,0,1));CHECK(LiveProgBankSetParameter(b,0,"gain",.75f)==1);
 float l=.2f,r=-.4f;CHECK(LiveProgBankProcessSlot(b,0,&l,&r,1)==1);LiveProgSlotInfo before,after;CHECK(LiveProgBankGetSlotInfo(b,0,&before));LiveProgProgramSetLifecycleObserverForTests(observer,NULL);
 const char*badSources[]={"@sample\nx=1;\n@sample\nx=2;","@unknown\nx=1;\n@sample\nx=2;","@sample junk\n@sample\nx=2;","@init\nx=7;\n@slider\nx=9;\n@sample\nx=(;"};
 for(size_t n=0;n<4;n++){CHECK(LiveProgBankLoad(b,0,badSources[n],e,sizeof(e))<0);CHECK(LiveProgBankGetSlotInfo(b,0,&after));CHECK(after.loaded==before.loaded&&after.enabled==before.enabled&&after.variableCount==before.variableCount&&after.overrideCount==before.overrideCount&&after.effectiveRate==before.effectiveRate);CHECK(value(b,"gain")==.75f&&value(b,"blocks")==1&&value(b,"samples")==1);}
 CHECK(observed==0);LiveProgProgramSetLifecycleObserverForTests(NULL,NULL);l=.2f;r=-.4f;CHECK(LiveProgBankProcessSlot(b,0,&l,&r,1)==1);CHECK(fabsf(l-.15f)<1e-5f&&fabsf(r+.3f)<1e-5f&&value(b,"blocks")==2&&value(b,"samples")==2);LiveProgBankDestroy(b);
}
static void test_unclosed_comment_replacement_is_rejected(void){
 LiveProgBank*b=LiveProgBankCreate(1,48000);CHECK(b);LiveProgDiagnostic d;CHECK(LiveProgBankLoadWithDiagnostic(b,0,"@init\ngain=.5;blocks=0;\n@slider\nderived=gain;\n@block\nblocks+=1;\n@sample\nspl0*=gain;spl1*=gain;",&d)==1);CHECK(LiveProgBankSetEnabled(b,0,1));float l=.2f,r=-.4f;CHECK(LiveProgBankProcessSlot(b,0,&l,&r,1)==1);LiveProgSlotInfo before,after;CHECK(LiveProgBankGetSlotInfo(b,0,&before));observed=0;LiveProgProgramSetLifecycleObserverForTests(observer,NULL);
 const char*bad[]={"metadata\n@sample\nspl0*=.25; /* unfinished","@sample\nspl0*=.25;\n@init\ngain=.25; /* unfinished","@sample\nspl0*=.25;\n@slider\ngain=.25; /* unfinished","@sample\nspl0*=.25;\n@block\ngain=.25; /* unfinished"};int codes[]={-3,-1,-4,-5};int sections[]={4,1,2,3};size_t lines[]={3,4,4,4};
 for(int i=0;i<4;i++){CHECK(LiveProgBankLoadWithDiagnostic(b,0,bad[i],&d)==codes[i]);CHECK(d.kind==LIVEPROG_DIAGNOSTIC_COMPILE&&d.section==sections[i]&&d.sourceLine==lines[i]&&d.sectionLine==1&&d.loadResult==codes[i]&&strstr(d.message,"comment"));CHECK(LiveProgBankGetSlotInfo(b,0,&after));CHECK(after.loaded==before.loaded&&after.enabled==before.enabled&&after.variableCount==before.variableCount&&after.overrideCount==before.overrideCount&&after.effectiveRate==before.effectiveRate);CHECK(value(b,"gain")==.5f&&value(b,"blocks")==1);}
 CHECK(observed==0);LiveProgProgramSetLifecycleObserverForTests(NULL,NULL);l=.2f;r=-.4f;CHECK(LiveProgBankProcessSlot(b,0,&l,&r,1)==1&&fabsf(l-.1f)<1e-5f&&fabsf(r+.2f)<1e-5f&&value(b,"blocks")==2);LiveProgBankDestroy(b);
}
static void test_character_literals_do_not_hide_headers(void){
 const char*sources[]={"@init\nx=$'\\'; gain=.5;\n@sample\nspl0*=gain;spl1*=gain;","@sample\nspl0*=gain;spl1*=gain;\n@init\nx=$'\\'; gain=.5;","@init\nx=$'''; gain=.5;\n@sample\nspl0*=gain;spl1*=gain;","@sample\nspl0*=gain;spl1*=gain;\n@init\nx=$'''; gain=.5;"};
 LiveProgBank*b=LiveProgBankCreate(1,48000);CHECK(b);for(int i=0;i<4;i++){LiveProgDiagnostic d;CHECK(LiveProgBankLoadWithDiagnostic(b,0,sources[i],&d)==1&&d.kind==0);CHECK(value(b,"x")== (i<2?92:39));CHECK(LiveProgBankSetEnabled(b,0,1));float l=.2f,r=-.4f;CHECK(LiveProgBankProcessSlot(b,0,&l,&r,1)==1&&fabsf(l-.1f)<1e-5f&&fabsf(r+.2f)<1e-5f);}LiveProgBankDestroy(b);
}
static void test_cr_line_comments_preserve_executable_code(void){
 const char*sources[]={"@init\n// comment\rgain=.25;\n@sample\nspl0*=gain;spl1*=gain;","@init\ngain=.25;\n@slider\n// comment\rgain=.5;\n@sample\nspl0*=gain;spl1*=gain;","@init\ngain=.25;\n@block\n// comment\rgain=.75;\n@sample\nspl0*=gain;spl1*=gain;","@sample\n// comment\rspl0*=.25;spl1*=.25;"};float gains[]={.25f,.5f,.75f,.25f};
 LiveProgBank*b=LiveProgBankCreate(1,48000);CHECK(b);for(int i=0;i<4;i++){LiveProgDiagnostic d;CHECK(LiveProgBankLoadWithDiagnostic(b,0,sources[i],&d)==1);CHECK(LiveProgBankSetEnabled(b,0,1));float l=.2f,r=-.4f;CHECK(LiveProgBankProcessSlot(b,0,&l,&r,1)==1);CHECK(fabsf(l-.2f*gains[i])<1e-5f&&fabsf(r+.4f*gains[i])<1e-5f);}
 LiveProgDiagnostic d;CHECK(LiveProgBankLoadWithDiagnostic(b,0,"@init // comment\rgain=.5;\n@sample\nspl0*=gain;spl1*=gain;",&d)==-8&&d.kind==LIVEPROG_DIAGNOSTIC_MALFORMED_MARKER&&d.sourceLine==1);float l=.2f,r=-.4f;CHECK(LiveProgBankProcessSlot(b,0,&l,&r,1)==1&&fabsf(l-.05f)<1e-5f&&fabsf(r+.1f)<1e-5f);LiveProgBankDestroy(b);
}
int main(int argc,char**argv){
 if(argc==2){if(!strcmp(argv[1],"--unclosed"))test_unclosed_comment_replacement_is_rejected();else if(!strcmp(argv[1],"--characters"))test_character_literals_do_not_hide_headers();else if(!strcmp(argv[1],"--cr-comments"))test_cr_line_comments_preserve_executable_code();else return 1;return 0;}
 test_headers_and_original_slices();test_invalid_marker_locations();test_lexical_markers_and_empty_sections();test_parser_failure_preserves_loaded_bank();test_unclosed_comment_replacement_is_rejected();test_character_literals_do_not_hide_headers();test_cr_line_comments_preserve_executable_code();return 0;
}
