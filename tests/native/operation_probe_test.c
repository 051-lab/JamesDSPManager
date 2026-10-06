#define _POSIX_C_SOURCE 200809L
#include "Effects/eel2/ns-eel.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <math.h>
#include "operation_probe.h"
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1); } } while(0)
static char dir[]="/tmp/jdsp-operation-XXXXXX";
static void source(unsigned n,const char *text,size_t length) { char p[128];snprintf(p,sizeof(p),"%s/source-%u.eel",dir,n);FILE *f=fopen(p,"wb");CHECK(f);CHECK(fwrite(text,1,length,f)==length);CHECK(!fclose(f)); }
static char *run(const char *request,int expected) { FILE *in=tmpfile(),*out=tmpfile();CHECK(in && out);CHECK(fputs(request,in)>=0);rewind(in);int result=operation_probe_run(in,dir,out);CHECK((result==0)==(expected==0));CHECK(!fflush(out));long n=ftell(out);CHECK(n>=0 && n<1000000);char *data=calloc((size_t)n+1,1);CHECK(data);rewind(out);CHECK(fread(data,1,(size_t)n,out)==(size_t)n);CHECK(!fclose(in) && !fclose(out));return data; }
static const char *script="@init\ngain=.5;blocks=0;samples=0;\n@slider\nrate_gain=gain*srate/48000;\n@block\nblocks+=1;\n@sample\nsamples+=1;spl0*=gain;spl1*=gain;";
static void outputs(const char *text,const float *want,size_t blocks,size_t frames) { const char *p=text;for(size_t b=0;b<blocks;b++){p=strstr(p,"\"output\":[");CHECK(p);p+=10;for(size_t i=0;i<frames;i++){CHECK(*p=='[');char *end;float l=strtof(p+1,&end);CHECK(*end==',');float r=strtof(end+1,&end);CHECK(*end==']');CHECK(fabsf(l-want[b*2])<1e-5f && fabsf(r-want[b*2+1])<1e-5f);p=end+1;if(i+1<frames){CHECK(*p==',');p++;}}}CHECK(!strstr(p,"\"output\":[")); }
static void test_source_override_and_rejection(void) {
 source(0,script,strlen(script));source(1,"@sample\nbad=(;",strlen("@sample\nbad=(;"));source(2,"@init\ngain=.25;\n@sample\nspl0*=gain;spl1*=gain;",strlen("@init\ngain=.25;\n@sample\nspl0*=gain;spl1*=gain;"));
 char *s=run("JDSP_OPERATION_V1\t4\t48000\nload\t0\tsource-0.eel\nenable\t0\nprepare\t77\nprocess\t1\t0.2\t-0.4\nload\t0\tsource-1.eel\nprocess\t1\t0.2\t-0.4\nload\t0\tsource-2.eel\nprocess\t1\t0.2\t-0.4\n",0);float want[]={.1f,-.2f,.1f,-.2f,.05f,-.1f};outputs(s,want,3,1);CHECK(strstr(s,"\"outcome\":\"rejected\""));CHECK(strstr(s,"\"samples\":2"));free(s);
}
static void test_sparse_operation_chain(void) { char *s=run("JDSP_OPERATION_V1\t4\t48000\nload\t0\tsource-0.eel\nenable\t0\nload\t3\tsource-0.eel\nenable\t3\nprepare\t77\nset_parameter\t3\tgain\t0.75\nprocess\t7\t0.2\t-0.4\n",0);float want[]={.075f,-.15f};outputs(s,want,1,7);CHECK(strstr(s,"\"samples\":7"));CHECK(strstr(s,"\"slot_results\":[1,0,0,1]"));free(s); }
static void test_protocol_fail_closed(void) {
 const char *bad[]={"WRONG\t4\t48000\n","JDSP_OPERATION_V1\t4\tNaN\n","JDSP_OPERATION_V1\t4\t48000\nunknown\n","JDSP_OPERATION_V1\t4\t48000\nenable\t0\textra\n","JDSP_OPERATION_V1\t4\t48000\nload\t0\t../source-0.eel\n","JDSP_OPERATION_V1\t4\t48000\nenable\t0","JDSP_OPERATION_V1\t4\t48000\nenable\t0x\n","JDSP_OPERATION_V1\t4\t48000\nenable\t4\n","JDSP_OPERATION_V1\t4\t48000\nset_parameter\t0\tbad-name\t0.5\n","JDSP_OPERATION_V1\t4\t48000\nprocess\t1\t.2\t-.4\n","JDSP_OPERATION_V1\t4\t48000\nprepare\t1\nprocess\t2\t.2\t-.4\n","JDSP_OPERATION_V1\t4\t48000\nset_rate\tNaN\n","JDSP_OPERATION_V1\t4\t48000\nprepare\t1000001\n","JDSP_OPERATION_V1\t4\t48000\nprepare\t1000000\nprocess\t1000000\t.2\t-.4\nprocess\t1\t.2\t-.4\n"};
 for(size_t i=0;i<sizeof(bad)/sizeof(*bad);i++){char *s=run(bad[i],1);CHECK(!*s);free(s);}
 char nul[]={'@','s','a','m','p','l','e','\n',0,'x'};source(9,nul,sizeof(nul));char *s=run("JDSP_OPERATION_V1\t4\t48000\nload\t0\tsource-9.eel\n",1);free(s);
 char *huge=malloc(1000001);CHECK(huge);memset(huge,'x',1000001);source(9,huge,1000001);free(huge);s=run("JDSP_OPERATION_V1\t4\t48000\nload\t0\tsource-9.eel\n",1);free(s);
 char request[14000]="JDSP_OPERATION_V1\t4\t48000\n";for(unsigned i=0;i<1025;i++)strcat(request,"enable\t0\n");s=run(request,1);free(s);
 s=run("JDSP_OPERATION_V1\t4\t48000\nload\t0\tsource-0.eel\nset_parameter\t0\tgain\tNaN\nset_parameter\t0\tgain\t+Infinity\nset_parameter\t0\tgain\t-Infinity\n",0);CHECK(strstr(s,"\"gain\":0.5"));
 const char *cursor=s;size_t observations=0;long variableCount=-1;
 while((cursor=strstr(cursor,"\"0\":{\"loaded\":true"))) { const char *v=strstr(cursor,"\"variable_count\":");CHECK(v);long n=strtol(v+17,NULL,10);if(variableCount<0)variableCount=n;CHECK(n==variableCount);observations++;cursor++; }
 CHECK(observations==4);free(s);
}
int main(void) { int before[5];memcpy(before,NSEEL_getstats(),sizeof(before));CHECK(mkdtemp(dir));test_source_override_and_rejection();test_sparse_operation_chain();test_protocol_fail_closed();for(unsigned i=0;i<10;i++){char p[128];snprintf(p,sizeof(p),"%s/source-%u.eel",dir,i);unlink(p);}CHECK(!rmdir(dir));CHECK(!memcmp(before,NSEEL_getstats(),sizeof(before)));return 0; }
