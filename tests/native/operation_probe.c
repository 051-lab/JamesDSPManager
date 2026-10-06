#include "operation_probe.h"
#include "Effects/liveprogRuntime.h"
#include "Effects/liveprogProgramInternal.h"
#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { LIMIT=1000000, MAX_OPS=1024 };
typedef enum { LOAD,ENABLE,DISABLE,PREPARE,PARAMETER,RATE,PROCESS } Kind;
static const char *names[]={"load","enable","disable","prepare","set_parameter","set_rate","process"};
typedef struct { Kind kind;unsigned slot;size_t count;float value,left,right;char name[129];char *source; } Operation;
typedef struct { unsigned slot;const char *event; } Event;
typedef struct { Event entries[16];size_t count;unsigned loadSlot;int invalid; } Trace;
static void observed(unsigned slot,const char *event,void *opaque) {
    Trace *t=opaque;
    if(slot==UINT_MAX) { if(t->loadSlot==UINT_MAX) { t->invalid=1;return; }slot=t->loadSlot; }
    if(t->count==16 || slot>3) { t->invalid=1;return; }
    t->entries[t->count++]=(Event){slot,event};
}
static int line(FILE *f,char *text,size_t size) {
    size_t n=0;int c;
    while((c=fgetc(f))!=EOF) {
        if(c=='\n') { text[n]=0;return 1; }
        if(!c || n+1>=size) return -1;
        text[n++]=(char)c;
    }
    return ferror(f) || n ? -1 : 0;
}
static int split(char *line,char **fields) {
    int n=1;fields[0]=line;
    for(char *p=line;*p;p++) if(*p=='\t') { *p=0;if(n==6) return -1;fields[n++]=p+1; }
    for(int i=0;i<n;i++) if(!*fields[i]) return -1;
    return n;
}
static int integer(const char *s,size_t *value,int zero,size_t max) {
    if(!isdigit((unsigned char)*s)) return 0;
    errno=0;char *end;unsigned long n=strtoul(s,&end,10);
    if(errno || *end || n>max || (!zero && !n)) return 0;
    *value=(size_t)n;return 1;
}
static int real(const char *s,float *value,int special) {
    if(special) {
        if(!strcmp(s,"NaN")) { *value=NAN;return 1; }
        if(!strcmp(s,"+Infinity")) { *value=INFINITY;return 1; }
        if(!strcmp(s,"-Infinity")) { *value=-INFINITY;return 1; }
    }
    if(!isdigit((unsigned char)*s) && *s!='+' && *s!='-' && *s!='.') return 0;
    errno=0;char *end;float n=strtof(s,&end);
    if(errno || end==s || *end || !isfinite(n)) return 0;
    *value=n;return 1;
}
static int identifier(const char *s) {
    if(strlen(s)>128 || !(isalpha((unsigned char)*s) || *s=='_')) return 0;
    for(const char *p=s;*p;p++) if((unsigned char)*p>127 || !(isalnum((unsigned char)*p) || *p=='_')) return 0;
    return 1;
}
static char *sourceFile(const char *directory,const char *name,size_t *total) {
    if(strncmp(name,"source-",7)) return NULL;
    const char *p=name+7;if(!isdigit((unsigned char)*p)) return NULL;
    while(isdigit((unsigned char)*p)) p++;
    if(strcmp(p,".eel")) return NULL;
    size_t length=strlen(directory)+strlen(name)+2;char *path=malloc(length);if(!path) return NULL;
    snprintf(path,length,"%s/%s",directory,name);FILE *f=fopen(path,"rb");free(path);if(!f) return NULL;
    char *text=NULL;long n;
    if(fseek(f,0,SEEK_END) || (n=ftell(f))<=0 || n>LIMIT || (size_t)n>LIMIT-*total || fseek(f,0,SEEK_SET)) goto done;
    text=malloc((size_t)n+1);if(!text) goto done;
    if(fread(text,1,(size_t)n,f)!=(size_t)n || memchr(text,0,(size_t)n)) { free(text);text=NULL;goto done; }
    text[n]=0;*total+=(size_t)n;
done:
    if(fclose(f)) { free(text);text=NULL; }return text;
}
static int parse(FILE *request,const char *directory,Operation *ops,size_t *count) {
    char text[1024],*f[6];size_t capacity=0,totalFrames=0,totalSource=0;
    if(line(request,text,sizeof(text))!=1 || strcmp(text,"JDSP_OPERATION_V1\t4\t48000")) return 0;
    int read;
    while((read=line(request,text,sizeof(text)))==1) {
        if(*count==MAX_OPS) return 0;
        Operation *o=&ops[(*count)++];int n=split(text,f);if(n<1) return 0;
        unsigned k;for(k=0;k<7;k++) if(!strcmp(f[0],names[k])) break;if(k==7) return 0;o->kind=(Kind)k;
        size_t slot=0;
        if(k==LOAD || k==ENABLE || k==DISABLE || k==PARAMETER) {
            if(n<2 || !integer(f[1],&slot,1,3)) return 0;o->slot=(unsigned)slot;
        }
        switch(o->kind) {
        case LOAD: if(n!=3 || !(o->source=sourceFile(directory,f[2],&totalSource))) return 0;break;
        case ENABLE:case DISABLE:if(n!=2) return 0;break;
        case PREPARE:if(n!=2 || !integer(f[1],&o->count,0,LIMIT)) return 0;capacity=o->count;break;
        case PARAMETER:if(n!=4 || !identifier(f[2]) || !real(f[3],&o->value,1)) return 0;strcpy(o->name,f[2]);break;
        case RATE:if(n!=2 || !real(f[1],&o->value,0) || o->value<=0 || o->value>768000) return 0;break;
        case PROCESS:
            if(n!=4 || !integer(f[1],&o->count,0,LIMIT) || o->count>capacity || o->count>LIMIT-totalFrames || !real(f[2],&o->left,0) || !real(f[3],&o->right,0)) return 0;
            totalFrames+=o->count;break;
        }
    }
    return read==0 && *count;
}
static void string(FILE *f,const char *s) {
    fputc('"',f);
    for(const unsigned char *p=(const unsigned char *)s;*p;p++) {
        if(*p=='"' || *p=='\\') { fputc('\\',f);fputc(*p,f); }
        else if(*p<32) fprintf(f,"\\u%04x",*p);
        else fputc(*p,f);
    }
    fputc('"',f);
}
static int snapshot(FILE *f,LiveProgRuntime *r) {
    LiveProgRuntimeInfo info;if(LiveProgRuntimeGetInfo(r,&info)!=LIVEPROG_RUNTIME_OK) return 0;
    fprintf(f,",\"format\":{\"effective_rate\":%.9g,\"frame_capacity\":%zu,\"channels\":%u,\"revision\":%" PRIu64 "},\"slots\":{",info.format.effectiveRate,info.format.frameCapacity,info.format.channels,info.revision);
    static const char *variables[]={"gain","rate_gain","blocks","samples","srate"};
    for(unsigned slot=0;slot<4;slot++) {
        LiveProgSlotInfo s;if(LiveProgRuntimeGetSlotInfo(r,slot,&s)!=LIVEPROG_RUNTIME_OK) return 0;
        fprintf(f,"%s\"%u\":{\"loaded\":%s,\"enabled\":%s,\"variable_count\":%zu,\"override_count\":%zu,\"effective_rate\":%.9g,\"variables\":{",slot?",":"",slot,s.loaded?"true":"false",s.enabled?"true":"false",s.variableCount,s.overrideCount,s.effectiveRate);
        for(unsigned j=0;j<5;j++) {
            if(j) fputc(',',f);string(f,variables[j]);fputc(':',f);float v;
            LiveProgRuntimeResult result=LiveProgRuntimeGetVariable(r,slot,variables[j],&v);
            if(result==LIVEPROG_RUNTIME_REJECTED) fputs("null",f);
            else if(result!=LIVEPROG_RUNTIME_OK || !isfinite(v)) return 0;
            else fprintf(f,"%.9g",v);
        }
        fputs("}}",f);
    }
    fputc('}',f);return !ferror(f);
}
int operation_probe_run(FILE *request,const char *directory,FILE *out) {
    if(!request || !directory || !out) return 1;
    Operation *ops=calloc(MAX_OPS,sizeof(*ops));if(!ops) return 1;size_t count=0;int ok=0;
    LiveProgRuntime *r=NULL;LiveProgCandidate *candidate=NULL;LiveProgProcessingLease *lease=NULL;float *left=NULL,*right=NULL;int acquired=0;
    Trace trace={.loadSlot=UINT_MAX};
    if(!parse(request,directory,ops,&count)) goto cleanup;
    LiveProgRuntimeFormat format={48000,1,2};r=LiveProgRuntimeCreate(4,&format);lease=LiveProgProcessingLeaseCreate();if(!r || !lease) goto cleanup;
    LiveProgProgramSetLifecycleObserverForTests(observed,&trace);
    fputs("{\"schema_version\":1,\"native_status\":0,\"operations\":[",out);
    for(size_t i=0;i<count;i++) {
        Operation *o=&ops[i];trace.count=0;trace.invalid=0;LiveProgRuntimeResult result;const char *outcome="success";
        int code=0;char diagnostic[512]="";LiveProgParameterResult parameter=LIVEPROG_PARAMETER_REJECTED;int slotResults[4]={0};
        switch(o->kind) {
        case LOAD:
            trace.loadSlot=o->slot;result=LiveProgRuntimePrepare(r,o->slot,o->source,&candidate,&code,diagnostic,sizeof(diagnostic));trace.loadSlot=UINT_MAX;
            if(result==LIVEPROG_RUNTIME_OK) { result=LiveProgRuntimePublish(r,&candidate);if(result!=LIVEPROG_RUNTIME_OK) goto cleanup; }
            else if(result==LIVEPROG_RUNTIME_FAILED && code<0) outcome="rejected";
            else goto cleanup;
            if(LiveProgRuntimeReclaim(r,NULL)!=LIVEPROG_RUNTIME_OK) goto cleanup;break;
        case ENABLE:case DISABLE:
            result=LiveProgRuntimeSetEnabled(r,o->slot,o->kind==ENABLE);
            if(result==LIVEPROG_RUNTIME_REJECTED) outcome="rejected";else if(result!=LIVEPROG_RUNTIME_OK) goto cleanup;break;
        case PREPARE: {
            float *l=calloc(o->count,sizeof(float)),*rr=calloc(o->count,sizeof(float));if(!l || !rr) { free(l);free(rr);goto cleanup; }
            format.frameCapacity=o->count;result=LiveProgRuntimeConfigure(r,&format,0);
            if(result!=LIVEPROG_RUNTIME_OK) { free(l);free(rr);goto cleanup; }
            free(left);free(right);left=l;right=rr;break;
        }
        case PARAMETER:
            result=LiveProgRuntimeSetParameter(r,o->slot,o->name,o->value,&parameter);
            if(result==LIVEPROG_RUNTIME_REJECTED && parameter==LIVEPROG_PARAMETER_REJECTED) outcome="rejected";
            else if(result!=LIVEPROG_RUNTIME_OK) goto cleanup;
            else if(parameter==LIVEPROG_PARAMETER_RELOAD_REQUIRED) outcome="reload-required";
            else if(parameter!=LIVEPROG_PARAMETER_APPLIED) goto cleanup;break;
        case RATE:format.effectiveRate=o->value;result=LiveProgRuntimeConfigure(r,&format,0);if(result!=LIVEPROG_RUNTIME_OK) goto cleanup;break;
        case PROCESS:
            if(!left || !right) goto cleanup;
            for(size_t j=0;j<o->count;j++){left[j]=o->left;right[j]=o->right;}
            result=LiveProgRuntimeTryAcquire(r,lease);if(result!=LIVEPROG_RUNTIME_OK) goto cleanup;acquired=1;
            for(unsigned slot=0;slot<4;slot++){slotResults[slot]=LiveProgProcessingLeaseProcessSlot(lease,slot,left,right,o->count);if(slotResults[slot]==LIVEPROG_PROCESS_REJECTED) goto cleanup;}
            result=LiveProgProcessingLeaseRelease(lease);acquired=0;if(result!=LIVEPROG_RUNTIME_OK) goto cleanup;break;
        }
        if(trace.invalid) goto cleanup;
        fprintf(out,"%s{\"index\":%zu,\"op\":",i?",":"",i);string(out,names[o->kind]);fputs(",\"outcome\":",out);string(out,outcome);fprintf(out,",\"runtime_result\":%d,\"events\":[",result);
        for(size_t j=0;j<trace.count;j++){fprintf(out,"%s{\"slot\":%u,\"event\":",j?",":"",trace.entries[j].slot);string(out,trace.entries[j].event);fputc('}',out);}fputc(']',out);
        if(o->kind==LOAD){fprintf(out,",\"load_code\":%d,\"diagnostic\":",code);string(out,diagnostic);}
        if(o->kind==PARAMETER) fprintf(out,",\"parameter_result\":%d",parameter);
        if(o->kind==PROCESS){fprintf(out,",\"frames\":%zu,\"slot_results\":[%d,%d,%d,%d],\"output\":[",o->count,slotResults[0],slotResults[1],slotResults[2],slotResults[3]);for(size_t j=0;j<o->count;j++){if(!isfinite(left[j]) || !isfinite(right[j])) goto cleanup;fprintf(out,"%s[%.9g,%.9g]",j?",":"",left[j],right[j]);}fputc(']',out);}
        if(!snapshot(out,r)) goto cleanup;fputc('}',out);
    }
    fputs("]}\n",out);ok=!ferror(out);
cleanup:
    LiveProgProgramSetLifecycleObserverForTests(NULL,NULL);
    if(acquired && LiveProgProcessingLeaseRelease(lease)!=LIVEPROG_RUNTIME_OK) ok=0;
    if(LiveProgCandidateDiscard(&candidate)!=LIVEPROG_RUNTIME_OK) ok=0;
    if(r && (LiveProgRuntimeBeginClose(r)!=LIVEPROG_RUNTIME_OK || LiveProgRuntimeDestroy(&r)!=LIVEPROG_RUNTIME_OK)) ok=0;
    if(LiveProgProcessingLeaseDestroy(&lease)!=LIVEPROG_RUNTIME_OK) ok=0;
    free(left);free(right);for(size_t i=0;i<count;i++)free(ops[i].source);free(ops);return ok?0:1;
}
#ifndef JDSP_OPERATION_PROBE_NO_MAIN
int main(int argc,char **argv) {
    if(argc!=3 || strcmp(argv[1],"--request")) return 1;
    FILE *request=fopen(argv[2],"rb");if(!request) return 1;
    char *path=malloc(strlen(argv[2])+2);if(!path){fclose(request);return 1;}strcpy(path,argv[2]);char *slash=strrchr(path,'/');if(slash){if(slash==path) slash[1]=0;else *slash=0;}else strcpy(path,".");
    int result=operation_probe_run(request,path,stdout);free(path);if(fclose(request) || fflush(stdout)) result=1;return result;
}
#endif
