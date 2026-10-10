/* Catches partial copies, escaped VM storage, admission and mutation errors. */
#include "Effects/liveprogRuntime.h"
#include "audio_allocation_monitor.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define REQUIRE(c) do { if(!(c)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#c);exit(1); } } while(0)
static const char *source="@init\ngain=.5; blocks=0; samples=0;\n@slider\nmult=gain;\n@block\nblocks+=1;\n@sample\nsamples+=1; spl0*=mult; spl1*=mult;";
static void load(LiveProgRuntime *r,unsigned slot,const char *s) {
 LiveProgCandidate *c=NULL;LiveProgDiagnostic d;
 REQUIRE(LiveProgRuntimePrepareWithDiagnostic(r,slot,s,&c,&d)==LIVEPROG_RUNTIME_OK);
 REQUIRE(d.loadResult==1 && c);REQUIRE(LiveProgRuntimePublish(r,&c)==LIVEPROG_RUNTIME_OK && !c);
 REQUIRE(LiveProgRuntimeReclaim(r,NULL)==LIVEPROG_RUNTIME_OK);
}
static float find(const LiveProgVariableSnapshot *a,size_t count,const char *name) {
 for(size_t i=0;i<count;i++) if(!strcmp(a[i].name,name)) return a[i].value;
 fprintf(stderr,"missing snapshot variable: %s\n",name);exit(1);
}
static void check_padding(const LiveProgVariableSnapshot *a,size_t count) {
 for(size_t i=0;i<count;i++) {
  size_t n=strlen(a[i].name);REQUIRE(n<=LIVEPROG_VARIABLE_NAME_MAX);
  for(size_t j=n+1;j<sizeof(a[i].name);j++) REQUIRE(a[i].name[j]==0);
  const unsigned char *bytes=(const unsigned char *)&a[i];
  for(size_t j=sizeof(a[i].name);j<offsetof(LiveProgVariableSnapshot,value);j++) REQUIRE(bytes[j]==0);
  for(size_t j=offsetof(LiveProgVariableSnapshot,value)+sizeof(float);j<sizeof(a[i]);j++) REQUIRE(bytes[j]==0);
 }
}
static void test_runtime_copy(void) {
 LiveProgRuntimeFormat f={48000,77,2};LiveProgRuntime *r=LiveProgRuntimeCreate(4,&f);REQUIRE(r);
 load(r,0,source);REQUIRE(LiveProgRuntimeSetEnabled(r,0,1)==LIVEPROG_RUNTIME_OK);
 LiveProgParameterResult outcome;REQUIRE(LiveProgRuntimeSetParameter(r,0,"gain",.5f,&outcome)==1 && outcome==LIVEPROG_PARAMETER_APPLIED);
 LiveProgRuntimeInfo before,after;LiveProgSlotInfo slotBefore,slotAfter;
 REQUIRE(LiveProgRuntimeGetInfo(r,&before)==1);REQUIRE(LiveProgRuntimeGetSlotInfo(r,0,&slotBefore)==1 && slotBefore.overrideCount==1);
 audio_allocation_begin();
 size_t count=999;REQUIRE(LiveProgRuntimeCopyVariables(r,0,NULL,0,&count)==1 && count==slotBefore.variableCount && count>1 && count<64);
 LiveProgVariableSnapshot old[64],now[64],sentinel[64];memset(old,0xa5,sizeof(old));memset(sentinel,0xa5,sizeof(sentinel));
 size_t required=999;REQUIRE(LiveProgRuntimeCopyVariables(r,0,old,64,&required)==1 && required==count);
 REQUIRE(find(old,count,"gain")==.5f && find(old,count,"mult")==.5f && find(old,count,"blocks")==0 && find(old,count,"samples")==0 && find(old,count,"srate")==48000);
 check_padding(old,count);REQUIRE(!memcmp(old+count,sentinel+count,(64-count)*sizeof(*old)));
 memcpy(now,sentinel,sizeof(now));required=999;
 REQUIRE(LiveProgRuntimeCopyVariables(r,0,now,count-1,&required)==LIVEPROG_RUNTIME_REJECTED && required==count && !memcmp(now,sentinel,sizeof(now)));
#define INVALID(call) do { required=999;REQUIRE((call)==LIVEPROG_RUNTIME_INVALID);REQUIRE(required==999 && !memcmp(now,sentinel,sizeof(now))); } while(0)
 INVALID(LiveProgRuntimeCopyVariables(NULL,0,now,64,&required));
 INVALID(LiveProgRuntimeCopyVariables(r,4,now,64,&required));
 INVALID(LiveProgRuntimeCopyVariables(r,0,now,64,NULL));
 INVALID(LiveProgRuntimeCopyVariables(r,0,NULL,1,&required));
 INVALID(LiveProgRuntimeCopyVariables(r,0,now,0,&required));
 INVALID(LiveProgRuntimeCopyVariables(r,0,now,SIZE_MAX/sizeof(*now)+1,&required));
#undef INVALID
 AudioAllocationCounts allocations=audio_allocation_end();
 REQUIRE(!allocations.mallocCalls && !allocations.callocCalls && !allocations.reallocCalls && !allocations.alignedAllocCalls && !allocations.posixMemalignCalls && !allocations.strdupCalls && !allocations.freeCalls);
 LiveProgProcessingLease *lease=LiveProgProcessingLeaseCreate();REQUIRE(lease);
 REQUIRE(LiveProgRuntimeTryAcquire(r,lease)==1);required=999;
 REQUIRE(LiveProgRuntimeCopyVariables(r,0,now,64,&required)==LIVEPROG_RUNTIME_BUSY && required==999 && !memcmp(now,sentinel,sizeof(now)));
 float l[7],rr[7];for(unsigned i=0;i<7;i++){l[i]=.2f;rr[i]=-.4f;}LiveProgAudioBlock block={l,rr,7,7};
 REQUIRE(LiveProgProcessingLeaseProcessBlock(lease,&block,NULL)==LIVEPROG_BLOCK_PROCESSED);
 REQUIRE(LiveProgProcessingLeaseRelease(lease)==1);REQUIRE(LiveProgProcessingLeaseDestroy(&lease)==1);
 REQUIRE(LiveProgRuntimeCopyVariables(r,0,now,64,&required)==1 && required==count);
 REQUIRE(find(now,count,"blocks")==1 && find(now,count,"samples")==7 && find(old,count,"blocks")==0 && find(old,count,"samples")==0);
 for(unsigned i=0;i<7;i++) REQUIRE(fabsf(l[i]-.1f)<1e-6f && fabsf(rr[i]+.2f)<1e-6f);
 REQUIRE(LiveProgRuntimeGetInfo(r,&after)==1 && after.revision==before.revision && after.format.effectiveRate==before.format.effectiveRate && after.format.frameCapacity==before.format.frameCapacity && after.format.channels==before.format.channels);
 REQUIRE(LiveProgRuntimeGetSlotInfo(r,0,&slotAfter)==1 && slotAfter.overrideCount==slotBefore.overrideCount && slotAfter.enabled==slotBefore.enabled && slotAfter.loaded==slotBefore.loaded);
 float value=999;REQUIRE(LiveProgRuntimeGetVariable(r,0,"absent",&value)==LIVEPROG_RUNTIME_REJECTED && value==999);
 REQUIRE(LiveProgRuntimeCopyVariables(r,0,NULL,0,&required)==1 && required==count);
 char name[LIVEPROG_VARIABLE_NAME_MAX+1],longSource[512];memset(name,'x',sizeof(name)-1);name[sizeof(name)-1]=0;
 snprintf(longSource,sizeof(longSource),"@init\n%s=.25; gain=.75;\n@sample\nspl0*=gain;",name);load(r,3,longSource);
 REQUIRE(LiveProgRuntimeCopyVariables(r,3,now,64,&required)==1);REQUIRE(find(now,required,name)==.25f && find(now,required,"gain")==.75f);check_padding(now,required);
 REQUIRE(LiveProgRuntimeCopyVariables(r,0,now,64,&required)==1 && find(now,required,"gain")==.5f);
 load(r,0,"@init\ngain=.25; a=1;b=2;c=3;d=4;e=5;f=6;g=7;h=8;i=9;\n@sample\nspl0*=gain;");
 memcpy(now,sentinel,sizeof(now));required=999;
 REQUIRE(LiveProgRuntimeCopyVariables(r,0,now,count,&required)==LIVEPROG_RUNTIME_REJECTED && required>count && !memcmp(now,sentinel,sizeof(now)));
 REQUIRE(LiveProgRuntimeBeginClose(r)==1);required=999;
 REQUIRE(LiveProgRuntimeCopyVariables(r,0,now,64,&required)==LIVEPROG_RUNTIME_CLOSED && required==999 && !memcmp(now,sentinel,sizeof(now)));
 REQUIRE(LiveProgRuntimeDestroy(&r)==1 && !r);
 REQUIRE(find(old,count,"gain")==.5f && find(old,count,"blocks")==0);check_padding(old,count);
}
static void test_bank_and_nonfinite(void) {
 LiveProgBank *bank=LiveProgBankCreate(1,48000);REQUIRE(bank);
 LiveProgSlotInfo info;REQUIRE(LiveProgBankGetSlotInfo(bank,0,&info));size_t count;
 REQUIRE(LiveProgBankCopyVariables(bank,0,NULL,0,&count)==1 && count==info.variableCount);
 LiveProgVariableSnapshot entries[64],sentinel[64];memset(entries,0xa5,sizeof(entries));memcpy(sentinel,entries,sizeof(entries));size_t required=999;
 REQUIRE(count>1 && LiveProgBankCopyVariables(bank,0,entries,count-1,&required)==-1 && required==count && !memcmp(entries,sentinel,sizeof(entries)));
#define INVALID(call) do { required=999;REQUIRE((call)==0);REQUIRE(required==999 && !memcmp(entries,sentinel,sizeof(entries))); } while(0)
 INVALID(LiveProgBankCopyVariables(NULL,0,entries,64,&required));INVALID(LiveProgBankCopyVariables(bank,1,entries,64,&required));
 INVALID(LiveProgBankCopyVariables(bank,0,entries,64,NULL));INVALID(LiveProgBankCopyVariables(bank,0,NULL,1,&required));
 INVALID(LiveProgBankCopyVariables(bank,0,entries,0,&required));INVALID(LiveProgBankCopyVariables(bank,0,entries,SIZE_MAX/sizeof(*entries)+1,&required));
#undef INVALID
 REQUIRE(LiveProgBankCopyVariables(bank,0,entries,64,&required)==1 && required==count);check_padding(entries,count);
 char error[256];REQUIRE(LiveProgBankLoad(bank,0,"@init\nrawinf=1/0; rawnan=0/0;\n@sample\nspl0=spl0;",error,sizeof(error))==1);
 REQUIRE(LiveProgBankCopyVariables(bank,0,entries,64,&required)==1 && isinf(find(entries,required,"rawinf")) && isnan(find(entries,required,"rawnan")));
 LiveProgBankDestroy(bank);REQUIRE(isinf(find(entries,required,"rawinf")) && isnan(find(entries,required,"rawnan")));
}
int main(void) { REQUIRE(audio_allocation_self_test()==0);test_runtime_copy();test_bank_and_nonfinite();puts("variable snapshot ownership/admission/validation passed");return 0; }
