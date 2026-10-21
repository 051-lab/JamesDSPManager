/* Lost defaults, altered source locations or failed-candidate mutation break this test. */
#include "Effects/liveprogRuntime.h"
#include "Effects/eel2/ns-eel.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x); exit(1); } } while(0)
static const char source[]="gain:.5<0,1>Gain\r\n@init\r\ninitial=gain*2;\r\n@slider\r\nderived=gain*2;\r\n@sample\r\nspl0*=derived; spl1*=derived;";
static LiveProgRuntime *create(void) { LiveProgRuntimeFormat f={48000,8,2};LiveProgRuntime*r=LiveProgRuntimeCreate(1,&f);CHECK(r);return r; }
static float value(LiveProgRuntime*r,const char*name) { float v=-999;CHECK(LiveProgRuntimeGetVariable(r,0,name,&v)==1);return v; }
static void destroy(LiveProgRuntime**r) { CHECK(LiveProgRuntimeReclaim(*r,NULL)==1);CHECK(LiveProgRuntimeBeginClose(*r)==1);CHECK(LiveProgRuntimeDestroy(r)==1); }
static void publish(LiveProgRuntime*r,const char*s,const LiveProgInitialParameter*p,size_t count) {
 LiveProgCandidate*c=NULL;LiveProgDiagnostic d;CHECK(LiveProgRuntimePrepareWithInitialParameters(r,0,s,p,count,&c,&d)==1&&c);CHECK(d.loadResult==1);CHECK(LiveProgRuntimePublish(r,&c)==1&&!c);
}
static void test_owned_defaults_and_lifecycle(void) {
 LiveProgRuntime*r=create();char name[]="gain";LiveProgInitialParameter p={name,.5f};char original[sizeof(source)];memcpy(original,source,sizeof(source));
 publish(r,source,&p,1);CHECK(!memcmp(original,source,sizeof(source)));name[0]='x';p.value=.9f;
 CHECK(value(r,"gain")==.5f&&value(r,"initial")==1&&value(r,"derived")==1);
 LiveProgParameterResult result;CHECK(LiveProgRuntimeSetParameter(r,0,"gain",.25f,&result)==1&&result==LIVEPROG_PARAMETER_APPLIED);
 CHECK(value(r,"gain")==.25f&&value(r,"derived")==.5f);
 LiveProgRuntimeFormat f={96000,8,2};CHECK(LiveProgRuntimeConfigure(r,&f,0)==1);
 /* Defaults precede init; accepted live overrides follow init and precede slider. */
 CHECK(value(r,"initial")==1&&value(r,"gain")==.25f&&value(r,"derived")==.5f);
 CHECK(LiveProgRuntimeSetEnabled(r,0,1)==1);
 LiveProgProcessingLease*l=LiveProgProcessingLeaseCreate();CHECK(l&&LiveProgRuntimeTryAcquire(r,l)==1);
 float left=.2f,right=-.4f;CHECK(LiveProgProcessingLeaseProcessSlot(l,0,&left,&right,1)==LIVEPROG_PROCESS_PROCESSED);
 CHECK(fabsf(left-.1f)<1e-6f&&fabsf(right+.2f)<1e-6f);CHECK(LiveProgProcessingLeaseRelease(l)==1);CHECK(LiveProgProcessingLeaseDestroy(&l)==1);destroy(&r);
}
static void test_init_assignment_wins_and_init_only_outcome(void) {
 LiveProgRuntime*r=create();LiveProgInitialParameter p={"gain",.5f};
 publish(r,"@init\ngain=.75; derived=gain*2;\n@sample\nspl0*=derived;",&p,1);
 CHECK(value(r,"gain")==.75f&&value(r,"derived")==1.5f);
 LiveProgParameterResult result;CHECK(LiveProgRuntimeSetParameter(r,0,"gain",.25f,&result)==1&&result==LIVEPROG_PARAMETER_RELOAD_REQUIRED);
 CHECK(value(r,"gain")==.75f&&value(r,"derived")==1.5f);
 destroy(&r);r=create();publish(r,"@init\nderived=gain*2;\n@sample\nspl0*=derived;",&p,1);
 CHECK(value(r,"gain")==.5f&&value(r,"derived")==1);destroy(&r);
}
static void test_failure_preserves_active_source_and_locations(void) {
 LiveProgRuntime*r=create();LiveProgInitialParameter p={"gain",.5f};publish(r,source,&p,1);
 LiveProgRuntimeInfo before,after;CHECK(LiveProgRuntimeGetInfo(r,&before)==1);
 LiveProgCandidate*c=NULL;LiveProgDiagnostic d;
 CHECK(LiveProgRuntimePrepareWithInitialParameters(r,0,"gain:.5<0,1>Gain\r\n@init\r\ninitial=gain*2;\r\n@sample\r\nx=(;",&p,1,&c,&d)==LIVEPROG_RUNTIME_FAILED&&!c);
 CHECK(d.sourceLine==5&&d.sectionLine==1&&d.section==LIVEPROG_SECTION_SAMPLE);
 LiveProgFailNextOverrideAllocationForTests();
 CHECK(LiveProgRuntimePrepareWithInitialParameters(r,0,source,&p,1,&c,&d)==LIVEPROG_RUNTIME_FAILED&&!c&&d.kind==LIVEPROG_DIAGNOSTIC_ALLOCATION);
 CHECK(LiveProgRuntimeGetInfo(r,&after)==1&&after.revision==before.revision);CHECK(value(r,"gain")==.5f&&value(r,"derived")==1);destroy(&r);
}
static void test_invalid_initial_parameters_are_atomic(void) {
 LiveProgRuntime*r=create();LiveProgInitialParameter valid={"gain",.5f};publish(r,source,&valid,1);
 const char*names[]={NULL,"","1gain","gain!","srate","SamplesBlock","SPL0","spl1"};LiveProgCandidate*c=NULL;LiveProgDiagnostic d;
 for(size_t i=0;i<sizeof(names)/sizeof(names[0]);i++) {LiveProgInitialParameter p={names[i],.5f};CHECK(LiveProgRuntimePrepareWithInitialParameters(r,0,source,&p,1,&c,&d)==LIVEPROG_RUNTIME_INVALID&&!c&&d.kind==LIVEPROG_DIAGNOSTIC_INVALID_ARGUMENT);}
 LiveProgInitialParameter duplicate[]={{"gain",.5f},{"GAIN",.75f}};CHECK(LiveProgRuntimePrepareWithInitialParameters(r,0,source,duplicate,2,&c,&d)==LIVEPROG_RUNTIME_INVALID&&!c);
 LiveProgInitialParameter invalid={"gain",NAN};CHECK(LiveProgRuntimePrepareWithInitialParameters(r,0,source,&invalid,1,&c,&d)==LIVEPROG_RUNTIME_INVALID&&!c);
 CHECK(LiveProgRuntimePrepareWithInitialParameters(r,0,source,NULL,1,&c,&d)==LIVEPROG_RUNTIME_INVALID&&!c);
 CHECK(LiveProgRuntimePrepareWithInitialParameters(r,0,source,&valid,LIVEPROG_INITIAL_PARAMETER_MAX+1,&c,&d)==LIVEPROG_RUNTIME_INVALID&&!c);
 CHECK(value(r,"gain")==.5f&&value(r,"derived")==1);destroy(&r);
}
static void test_unpublished_values_are_isolated_and_capacity_preserves_live_value(void) {
 LiveProgRuntime*r=create();LiveProgInitialParameter p={"gain",.5f};publish(r,source,&p,1);CHECK(LiveProgRuntimeSetEnabled(r,0,1)==1);
 p.value=.25f;LiveProgCandidate*c=NULL;
 CHECK(LiveProgRuntimePrepareWithInitialParameters(r,0,source,&p,1,&c,NULL)==1&&c);
 CHECK(value(r,"gain")==.5f&&value(r,"derived")==1);
 CHECK(LiveProgCandidateDiscard(&c)==1&&!c);CHECK(value(r,"gain")==.5f);
 publish(r,source,&p,1);CHECK(value(r,"gain")==.25f&&value(r,"initial")==.5f);
 LiveProgSlotInfo info;CHECK(LiveProgRuntimeGetSlotInfo(r,0,&info)==1&&info.enabled);
 LiveProgParameterResult result;CHECK(LiveProgRuntimeSetParameter(r,0,"gain",.75f,&result)==1&&result==LIVEPROG_PARAMETER_APPLIED);
 LiveProgRuntimeFormat f={48000,16,2};CHECK(LiveProgRuntimeConfigure(r,&f,0)==1);
 CHECK(value(r,"gain")==.75f&&value(r,"derived")==1.5f&&value(r,"initial")==.5f);destroy(&r);
}
static void test_maximum_count_and_owned_unused_names(void) {
 LiveProgInitialParameter parameters[LIVEPROG_INITIAL_PARAMETER_MAX];char names[LIVEPROG_INITIAL_PARAMETER_MAX][16];
 for(size_t i=0;i<LIVEPROG_INITIAL_PARAMETER_MAX;i++) {snprintf(names[i],sizeof(names[i]),"p%u",(unsigned)i);parameters[i].name=names[i];parameters[i].value=(float)i;}
 LiveProgRuntime*r=create();publish(r,"@init\nlast=p127;\n@sample\nspl0*=last;",parameters,LIVEPROG_INITIAL_PARAMETER_MAX);
 memset(names,0,sizeof(names));CHECK(value(r,"p127")==127&&value(r,"last")==127);
 LiveProgRuntimeFormat f={96000,8,2};CHECK(LiveProgRuntimeConfigure(r,&f,0)==1);CHECK(value(r,"p0")==0&&value(r,"p127")==127&&value(r,"last")==127);destroy(&r);
}
int main(void) { int32_t before[5];memcpy(before,NSEEL_getstats(),sizeof(before));test_owned_defaults_and_lifecycle();test_init_assignment_wins_and_init_only_outcome();test_failure_preserves_active_source_and_locations();test_invalid_initial_parameters_are_atomic();test_unpublished_values_are_isolated_and_capacity_preserves_live_value();test_maximum_count_and_owned_unused_names();CHECK(!memcmp(before,NSEEL_getstats(),sizeof(before)));return 0; }
