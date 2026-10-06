#define _POSIX_C_SOURCE 200809L
#include "audio_block_probe.h"
#include "audio_allocation_monitor.h"
#include "Effects/liveprogRuntime.h"
#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
enum { LIMIT=1000000 };
static int variable(LiveProgRuntime *r,const char *name,float *v,int *present) {
    LiveProgRuntimeResult result=LiveProgRuntimeGetVariable(r,0,name,v);
    *present=result==LIVEPROG_RUNTIME_OK;return result==LIVEPROG_RUNTIME_REJECTED || (*present && isfinite(*v));
}
static void pairs(FILE *f,const float *l,const float *r,size_t n) {
    fputc('[',f);for(size_t i=0;i<n;i++)fprintf(f,"%s[%.9g,%.9g]",i?",":"",l[i],r[i]);fputc(']',f);
}
static void guards(FILE *f,const float *g) { fprintf(f,"[%.9g,%.9g,%.9g,%.9g]",g[0],g[1],g[2],g[3]); }
int audio_block_probe_run(const char *source,size_t capacity,size_t frames,float left,float right,FILE *out) {
    if(!source || !out || !*source || strnlen(source,LIMIT+1)>LIMIT || !capacity || capacity>LIMIT || !frames || frames>LIMIT || !isfinite(left) || !isfinite(right)) return 1;
    if(audio_allocation_self_test()) return 1;
    size_t writable=capacity>frames?capacity:frames,tail=writable-frames;
    float *l=calloc(writable+2,sizeof(float)),*rr=calloc(writable+2,sizeof(float));
    float *beforeL=calloc(tail?tail:1,sizeof(float)),*beforeR=calloc(tail?tail:1,sizeof(float));
    LiveProgRuntime *runtime=NULL;LiveProgProcessingLease *lease=NULL;LiveProgCandidate *candidate=NULL;
    int ok=0,acquired=0;LiveProgAudioBlockResult result=LIVEPROG_BLOCK_INVALID;unsigned mask=0;
    LiveProgProcessingStats stats={0};LiveProgRuntimeInfo info;float b=0,s=0;int hasB=0,hasS=0;
    AudioAllocationCounts counts={0};float before[4],after[4];
    if(!l || !rr || !beforeL || !beforeR) goto cleanup;
    l[0]=-901.25f;l[writable+1]=-902.5f;rr[0]=903.75f;rr[writable+1]=904.f;
    before[0]=l[0];before[1]=l[writable+1];before[2]=rr[0];before[3]=rr[writable+1];
    for(size_t i=0;i<writable;i++){l[i+1]=i<frames?left:-123.25f;rr[i+1]=i<frames?right:456.5f;}
    memcpy(beforeL,l+1+frames,tail*sizeof(float));memcpy(beforeR,rr+1+frames,tail*sizeof(float));
    LiveProgRuntimeFormat format={48000,1,2};runtime=LiveProgRuntimeCreate(4,&format);lease=LiveProgProcessingLeaseCreate();if(!runtime || !lease) goto cleanup;
    int code;char diagnostic[512];
    if(LiveProgRuntimePrepare(runtime,0,source,&candidate,&code,diagnostic,sizeof(diagnostic))!=LIVEPROG_RUNTIME_OK || LiveProgRuntimePublish(runtime,&candidate)!=LIVEPROG_RUNTIME_OK || LiveProgRuntimeSetEnabled(runtime,0,1)!=LIVEPROG_RUNTIME_OK) goto cleanup;
    format.frameCapacity=capacity;if(LiveProgRuntimeConfigure(runtime,&format,0)!=LIVEPROG_RUNTIME_OK || LiveProgRuntimeTryAcquire(runtime,lease)!=LIVEPROG_RUNTIME_OK) goto cleanup;acquired=1;
    LiveProgAudioBlock block={l+1,rr+1,frames,writable};
    audio_allocation_begin();result=LiveProgProcessingLeaseProcessBlock(lease,&block,&mask);counts=audio_allocation_end();
    if(LiveProgProcessingLeaseRelease(lease)!=LIVEPROG_RUNTIME_OK) goto cleanup;acquired=0;
    if(result==LIVEPROG_BLOCK_INVALID || LiveProgRuntimeGetInfo(runtime,&info)!=LIVEPROG_RUNTIME_OK || LiveProgRuntimeGetProcessingStats(runtime,&stats)!=LIVEPROG_RUNTIME_OK || !variable(runtime,"blocks",&b,&hasB) || !variable(runtime,"samples",&s,&hasS)) goto cleanup;
    after[0]=l[0];after[1]=l[writable+1];after[2]=rr[0];after[3]=rr[writable+1];
    for(size_t i=0;i<writable+2;i++)if(!isfinite(l[i]) || !isfinite(rr[i])) goto cleanup;
    ok=1;
cleanup:
    if(acquired && LiveProgProcessingLeaseRelease(lease)!=LIVEPROG_RUNTIME_OK) ok=0;
    if(LiveProgCandidateDiscard(&candidate)!=LIVEPROG_RUNTIME_OK) ok=0;
    if(runtime) {
        if(LiveProgRuntimeBeginClose(runtime)!=LIVEPROG_RUNTIME_OK) ok=0;
        if(LiveProgRuntimeReclaim(runtime,NULL)!=LIVEPROG_RUNTIME_OK) ok=0;
        if(LiveProgRuntimeDestroy(&runtime)!=LIVEPROG_RUNTIME_OK) ok=0;
    }
    if(LiveProgProcessingLeaseDestroy(&lease)!=LIVEPROG_RUNTIME_OK) ok=0;
    if(ok) {
        fprintf(out,"{\"schema_version\":1,\"native_status\":0,\"operations\":[\"load\",\"enable\",\"prepare\",\"process\"],\"effective_rate\":%.9g,\"prepared_capacity\":%zu,\"frames\":%zu,\"writable_frames\":%zu,\"block_result\":%d,\"processed_slots\":%u,\"output\":",info.format.effectiveRate,info.format.frameCapacity,frames,writable,result,mask);
        pairs(out,l+1,rr+1,frames);fputs(",\"tail_before\":",out);pairs(out,beforeL,beforeR,tail);fputs(",\"tail_after\":",out);pairs(out,l+1+frames,rr+1+frames,tail);
        fputs(",\"guards_before\":",out);guards(out,before);fputs(",\"guards_after\":",out);guards(out,after);
        fputs(",\"counters\":{\"blocks\":",out);if(hasB)fprintf(out,"%.9g",b);else fputs("null",out);fputs(",\"samples\":",out);if(hasS)fprintf(out,"%.9g",s);else fputs("null",out);
        fprintf(out,"},\"stats\":{\"overflow_block_count\":%" PRIu64 ",\"nonfinite_sample_count\":%" PRIu64 "},\"allocation_calls\":{\"malloc\":%" PRIu64 ",\"calloc\":%" PRIu64 ",\"realloc\":%" PRIu64 ",\"aligned_alloc\":%" PRIu64 ",\"posix_memalign\":%" PRIu64 ",\"strdup\":%" PRIu64 "},\"free_calls\":%" PRIu64 "}\n",stats.overflowBlockCount,stats.nonfiniteSampleCount,counts.mallocCalls,counts.callocCalls,counts.reallocCalls,counts.alignedAllocCalls,counts.posixMemalignCalls,counts.strdupCalls,counts.freeCalls);
        if(ferror(out))ok=0;
    }
    free(l);free(rr);free(beforeL);free(beforeR);return ok?0:1;
}
#ifndef JDSP_AUDIO_BLOCK_PROBE_NO_MAIN
static int integer(const char *s,size_t *value) {
    if(!*s) return 0;for(const char *p=s;*p;p++)if(!isdigit((unsigned char)*p))return 0;
    errno=0;char *end;unsigned long n=strtoul(s,&end,10);if(errno || *end || !n || n>LIMIT)return 0;*value=(size_t)n;return 1;
}
static int decimal(const char *s,float *value) {
    const char *p=s;if(*p=='+' || *p=='-')p++;int digits=0;
    while(isdigit((unsigned char)*p)){digits++;p++;}if(*p=='.'){p++;while(isdigit((unsigned char)*p)){digits++;p++;}}
    if(!digits)return 0;if(*p=='e' || *p=='E'){p++;if(*p=='+' || *p=='-')p++;if(!isdigit((unsigned char)*p))return 0;while(isdigit((unsigned char)*p))p++;}if(*p)return 0;
    errno=0;char *end;float n=strtof(s,&end);if(errno || end==s || *end || !isfinite(n))return 0;*value=n;return 1;
}
int main(int argc,char **argv) {
    if(argc!=11)return 1;const char *names[]={"--source","--capacity","--frames","--left","--right"};const char *values[5]={0};
    for(int i=1;i<argc;i+=2){int k;for(k=0;k<5;k++)if(!strcmp(argv[i],names[k]))break;if(k==5 || values[k])return 1;values[k]=argv[i+1];}
    size_t cap,frames;float left,right;if(!integer(values[1],&cap) || !integer(values[2],&frames) || !decimal(values[3],&left) || !decimal(values[4],&right))return 1;
    FILE *f=fopen(values[0],"rb");if(!f)return 1;char *source=NULL;long n;int result=1;
    if(fseek(f,0,SEEK_END) || (n=ftell(f))<=0 || n>LIMIT || fseek(f,0,SEEK_SET))goto done;
    source=malloc((size_t)n+1);if(!source || fread(source,1,(size_t)n,f)!=(size_t)n || memchr(source,0,(size_t)n))goto done;source[n]=0;
    if(fclose(f)){f=NULL;goto done;}f=NULL;result=audio_block_probe_run(source,cap,frames,left,right,stdout);if(fflush(stdout))result=1;
done:if(f && fclose(f))result=1;free(source);return result;
}
#endif
