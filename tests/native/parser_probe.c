#define _POSIX_C_SOURCE 200809L
#include "parser_probe.h"
#include "Effects/liveprogRuntime.h"
#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
enum { LIMIT=1000000,MAX_OPERATIONS=6 };
typedef struct { LiveProgRuntimeInfo runtime;LiveProgSlotInfo slot;float values[3];int present[3]; } Snapshot;
typedef struct { const char *op;LiveProgRuntimeResult result;Snapshot snapshot;LiveProgDiagnostic diagnostic;LiveProgAudioBlockResult blockResult;unsigned mask;float *left,*right; } Observation;
static int snapshot(LiveProgRuntime*r,Snapshot*s){
 if(LiveProgRuntimeGetInfo(r,&s->runtime)!=1||LiveProgRuntimeGetSlotInfo(r,0,&s->slot)!=1)return 0;
 const char*names[]={"gain","blocks","samples"};for(int i=0;i<3;i++){LiveProgRuntimeResult result=LiveProgRuntimeGetVariable(r,0,names[i],&s->values[i]);s->present[i]=result==1;if(result!=LIVEPROG_RUNTIME_REJECTED&&result!=1)return 0;if(s->present[i]&&!isfinite(s->values[i]))return 0;}return 1;
}
static void jsonString(FILE*f,const char*s){fputc('"',f);for(const unsigned char*p=(const unsigned char*)s;*p;p++){if(*p=='"'||*p=='\\'){fputc('\\',f);fputc(*p,f);}else if(*p<32||*p>=127)fprintf(f,"\\u%04x",*p);else fputc(*p,f);}fputc('"',f);}
static void writeSnapshot(FILE*f,const Snapshot*s){fprintf(f,"{\"revision\":%" PRIu64 ",\"effective_rate\":%.9g,\"prepared_capacity\":%zu,\"loaded\":%d,\"enabled\":%d,\"variable_count\":%zu,\"override_count\":%zu",s->runtime.revision,s->runtime.format.effectiveRate,s->runtime.format.frameCapacity,s->slot.loaded,s->slot.enabled,s->slot.variableCount,s->slot.overrideCount);const char*names[]={"gain","blocks","samples"};for(int i=0;i<3;i++){fprintf(f,",\"%s\":",names[i]);if(s->present[i])fprintf(f,"%.9g",s->values[i]);else fputs("null",f);}fputc('}',f);}
static int load(LiveProgRuntime*r,const char*source,LiveProgCandidate**candidate,Observation*o){o->op="load";o->result=LiveProgRuntimePrepareWithDiagnostic(r,0,source,candidate,&o->diagnostic);if(o->result==1)o->result=LiveProgRuntimePublish(r,candidate);if(o->result!=1&&o->result!=LIVEPROG_RUNTIME_FAILED)return 0;return snapshot(r,&o->snapshot);}
static int process(LiveProgRuntime*r,LiveProgProcessingLease*lease,Observation*o,size_t frames,float left,float right,int*acquired){
 o->op="process";for(size_t i=0;i<frames;i++){o->left[i]=left;o->right[i]=right;}
 o->result=LiveProgRuntimeTryAcquire(r,lease);if(o->result!=1)return 0;*acquired=1;LiveProgAudioBlock block={o->left,o->right,frames,frames};o->blockResult=LiveProgProcessingLeaseProcessBlock(lease,&block,&o->mask);o->result=LiveProgProcessingLeaseRelease(lease);if(o->result!=1)return 0;*acquired=0;
 if(o->blockResult==LIVEPROG_BLOCK_INVALID)return 0;for(size_t i=0;i<frames;i++)if(!isfinite(o->left[i])||!isfinite(o->right[i]))return 0;return snapshot(r,&o->snapshot);
}
int parser_probe_run(const char*source,const char*activeSource,size_t capacity,size_t frames,float left,float right,FILE*out){
 if(!source||!*source||!out||strnlen(source,LIMIT+1)>LIMIT||!capacity||capacity>LIMIT||!frames||frames>capacity||!isfinite(left)||!isfinite(right))return 1;
 if(activeSource&&(!*activeSource||strnlen(activeSource,LIMIT+1)>LIMIT))return 1;
 Observation obs[MAX_OPERATIONS]={0};size_t count=0;int ok=0,acquired=0;LiveProgCandidate*candidate=NULL;LiveProgRuntime*r=NULL;LiveProgProcessingLease*lease=NULL;
 obs[3].left=calloc(frames,sizeof(float));obs[3].right=calloc(frames,sizeof(float));obs[5].left=calloc(frames,sizeof(float));obs[5].right=calloc(frames,sizeof(float));if(!obs[3].left||!obs[3].right||!obs[5].left||!obs[5].right)goto cleanup;
 LiveProgRuntimeFormat format={48000,1,2};r=LiveProgRuntimeCreate(1,&format);lease=LiveProgProcessingLeaseCreate();if(!r||!lease)goto cleanup;
 if(!load(r,activeSource?activeSource:source,&candidate,&obs[count++]))goto cleanup;
 if(obs[0].result!=1){ok=1;goto cleanup;}
 obs[count].op="enable";obs[count].result=LiveProgRuntimeSetEnabled(r,0,1);if(obs[count].result!=1||!snapshot(r,&obs[count].snapshot))goto cleanup;count++;
 format.frameCapacity=capacity;obs[count].op="prepare";obs[count].result=LiveProgRuntimeConfigure(r,&format,0);if(obs[count].result!=1||!snapshot(r,&obs[count].snapshot))goto cleanup;count++;
 if(!process(r,lease,&obs[count++],frames,left,right,&acquired))goto cleanup;
 if(activeSource){if(!load(r,source,&candidate,&obs[count++]))goto cleanup;if(!process(r,lease,&obs[count++],frames,left,right,&acquired))goto cleanup;}
 ok=1;
cleanup:
 if(acquired&&LiveProgProcessingLeaseRelease(lease)!=1)ok=0;
 if(LiveProgCandidateDiscard(&candidate)!=1)ok=0;
 if(r){if(LiveProgRuntimeBeginClose(r)!=1)ok=0;if(LiveProgRuntimeReclaim(r,NULL)!=1)ok=0;if(LiveProgRuntimeDestroy(&r)!=1)ok=0;}
 if(LiveProgProcessingLeaseDestroy(&lease)!=1)ok=0;
 if(ok){fputs("{\"schema_version\":1,\"native_status\":0,\"operations\":[",out);for(size_t i=0;i<count;i++){Observation*o=&obs[i];fprintf(out,"%s{\"index\":%zu,\"op\":\"%s\",\"runtime_result\":%d,\"snapshot\":",i?",":"",i,o->op,o->result);writeSnapshot(out,&o->snapshot);
 if(!strcmp(o->op,"load")){LiveProgDiagnostic*d=&o->diagnostic;fprintf(out,",\"load_code\":%d,\"diagnostic\":{\"kind\":%d,\"section\":%d,\"source_line\":%zu,\"section_line\":%zu,\"load_result\":%d,\"message\":",d->loadResult,d->kind,d->section,d->sourceLine,d->sectionLine,d->loadResult);jsonString(out,d->message);fputc('}',out);}
 if(!strcmp(o->op,"process")){fprintf(out,",\"frames\":%zu,\"block_result\":%d,\"processed_slots\":%u,\"output\":[",frames,o->blockResult,o->mask);for(size_t n=0;n<frames;n++)fprintf(out,"%s[%.9g,%.9g]",n?",":"",o->left[n],o->right[n]);fputc(']',out);}fputc('}',out);}fputs("]}\n",out);if(ferror(out))ok=0;}
 free(obs[3].left);free(obs[3].right);free(obs[5].left);free(obs[5].right);return ok?0:1;
}
#ifndef JDSP_PARSER_PROBE_NO_MAIN
static int integer(const char*s,size_t*v){if(!s||!*s)return 0;for(const char*p=s;*p;p++)if(!isdigit((unsigned char)*p))return 0;errno=0;char*end;unsigned long n=strtoul(s,&end,10);if(errno||*end||!n||n>LIMIT)return 0;*v=(size_t)n;return 1;}
static int decimal(const char*s,float*v){if(!s)return 0;const char*p=s;if(*p=='+'||*p=='-')p++;int digits=0;while(isdigit((unsigned char)*p)){digits++;p++;}if(*p=='.'){p++;while(isdigit((unsigned char)*p)){digits++;p++;}}if(!digits)return 0;if(*p=='e'||*p=='E'){p++;if(*p=='+'||*p=='-')p++;if(!isdigit((unsigned char)*p))return 0;while(isdigit((unsigned char)*p))p++;}if(*p)return 0;errno=0;char*end;float n=strtof(s,&end);if(errno||*end||!isfinite(n))return 0;*v=n;return 1;}
static char*readSource(const char*path){FILE*f=fopen(path,"rb");if(!f)return NULL;char*s=NULL;long n;if(fseek(f,0,SEEK_END)||(n=ftell(f))<=0||n>LIMIT||fseek(f,0,SEEK_SET))goto done;s=malloc((size_t)n+1);if(!s)goto done;if(fread(s,1,(size_t)n,f)!=(size_t)n||memchr(s,0,(size_t)n)){free(s);s=NULL;goto done;}s[n]=0;
done:if(fclose(f)){free(s);s=NULL;}return s;}
int main(int argc,char**argv){if(argc!=11&&argc!=13)return 1;const char*names[]={"--source","--capacity","--frames","--left","--right","--active-source"};const char*values[6]={0};for(int i=1;i<argc;i+=2){int k;for(k=0;k<6;k++)if(!strcmp(argv[i],names[k]))break;if(k==6||values[k])return 1;values[k]=argv[i+1];}for(int i=0;i<5;i++)if(!values[i])return 1;size_t cap,frames;float left,right;if(!integer(values[1],&cap)||!integer(values[2],&frames)||frames>cap||!decimal(values[3],&left)||!decimal(values[4],&right))return 1;char*source=readSource(values[0]),*active=values[5]?readSource(values[5]):NULL;int result=1;if(source&&(!values[5]||active)){result=parser_probe_run(source,active,cap,frames,left,right,stdout);if(fflush(stdout))result=1;}free(source);free(active);return result;}
#endif
