#include "audio_block_probe.h"
#include "audio_allocation_monitor.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/wait.h>
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); exit(1); } } while(0)
static const char *source="@init\ngain=0.5;blocks=0;samples=0;\n@slider\nrate_gain=gain*srate/48000;\n@block\nblocks+=1;\n@sample\nsamples+=1;spl0*=gain;spl1*=gain;";
static char *run(const char *s,size_t cap,size_t frames,float l,float r,int expected) {
    FILE *f=tmpfile();CHECK(f);CHECK(audio_block_probe_run(s,cap,frames,l,r,f)==expected);
    CHECK(!fflush(f));CHECK(!fseek(f,0,SEEK_END));long n=ftell(f);CHECK(n>=0);
    char *text=calloc((size_t)n+1,1);CHECK(text);rewind(f);CHECK(fread(text,1,(size_t)n,f)==(size_t)n);CHECK(!fclose(f));if(expected)CHECK(n==0);return text;
}
static void pairs(const char *text,const char *key,size_t count,float left,float right) {
    char marker[80];snprintf(marker,sizeof(marker),"\"%s\":[",key);const char *p=strstr(text,marker);CHECK(p);p+=strlen(marker);
    for(size_t i=0;i<count;i++){float l,r;int n=0;CHECK(sscanf(p,"[%f,%f]%n",&l,&r,&n)==2);CHECK(isfinite(l)&&isfinite(r));CHECK(fabsf(l-left)<1e-5f && fabsf(r-right)<1e-5f);p+=n;if(i+1<count){CHECK(*p==',');p++;}}CHECK(*p==']');
}
static void common(const char *t) {
    CHECK(strstr(t,"\"operations\":[\"load\",\"enable\",\"prepare\",\"process\"]"));
    CHECK(strstr(t,"\"guards_before\":[-901.25,-902.5,903.75,904]"));CHECK(strstr(t,"\"guards_after\":[-901.25,-902.5,903.75,904]"));
    CHECK(strstr(t,"\"allocation_calls\":{\"malloc\":0,\"calloc\":0,\"realloc\":0,\"aligned_alloc\":0,\"posix_memalign\":0,\"strdup\":0},\"free_calls\":0"));
}
static void test_audio_probe_observes_sources_and_storage(void) {
    char *t=run(source,77,7,.2f,-.4f,0);common(t);pairs(t,"output",7,.1f,-.2f);pairs(t,"tail_before",70,-123.25f,456.5f);pairs(t,"tail_after",70,-123.25f,456.5f);CHECK(strstr(t,"\"counters\":{\"blocks\":1,\"samples\":7}"));CHECK(strstr(t,"\"block_result\":1,\"processed_slots\":1"));free(t);
    t=run(source,32,77,.2f,-.4f,0);common(t);pairs(t,"output",77,0,0);pairs(t,"tail_after",0,0,0);CHECK(strstr(t,"\"block_result\":2,\"processed_slots\":0"));CHECK(strstr(t,"\"overflow_block_count\":1,\"nonfinite_sample_count\":0"));CHECK(strstr(t,"\"counters\":{\"blocks\":0,\"samples\":0}"));free(t);
    t=run("@sample\nspl0=0/0;spl1=1/0;",77,7,.2f,-.4f,0);common(t);pairs(t,"output",7,0,0);CHECK(strstr(t,"\"nonfinite_sample_count\":14"));CHECK(strstr(t,"\"counters\":{\"blocks\":null,\"samples\":null}"));free(t);
    t=run("@sample\nspl0*=0.25;spl1*=0.25;",77,7,.2f,-.4f,0);pairs(t,"output",7,.05f,-.1f);free(t);
    free(run("",77,7,.2f,-.4f,1));free(run(NULL,77,7,.2f,-.4f,1));free(run("@sample\nthis is invalid",77,7,.2f,-.4f,1));free(run(source,0,7,.2f,-.4f,1));free(run(source,77,0,.2f,-.4f,1));free(run(source,1000001,7,.2f,-.4f,1));free(run(source,77,1000001,.2f,-.4f,1));free(run(source,77,7,NAN,-.4f,1));free(run(source,77,7,.2f,INFINITY,1));CHECK(audio_block_probe_run(source,77,7,.2f,-.4f,NULL)==1);
}
static void cli(const char *probe,const char *path,const char *cap,const char *left,int expected) {
    pid_t child=fork();CHECK(child>=0);
    if(!child){int fd=open("/dev/null",O_WRONLY);if(fd<0)_exit(127);dup2(fd,STDOUT_FILENO);close(fd);execl(probe,probe,"--source",path,"--capacity",cap,"--frames","7","--left",left,"--right","-0.4",(char *)NULL);_exit(127);}
    int status;CHECK(waitpid(child,&status,0)==child);CHECK(WIFEXITED(status));CHECK(WEXITSTATUS(status)==expected);
}
int main(int argc,char **argv) {
    CHECK(argc==2);CHECK(audio_allocation_self_test()==0);test_audio_probe_observes_sources_and_storage();
    char path[]="/tmp/jdsp-audio-probe-XXXXXX";int fd=mkstemp(path);CHECK(fd>=0);CHECK(write(fd,source,strlen(source))==(ssize_t)strlen(source));CHECK(!close(fd));
    cli(argv[1],path,"77",".2",0);cli(argv[1],path,"0",".2",1);cli(argv[1],path,"1000001",".2",1);cli(argv[1],path,"77","0x1p0",1);cli(argv[1],path,"77","NaN",1);cli(argv[1],path,"77",".2junk",1);
    fd=open(path,O_WRONLY|O_TRUNC);CHECK(fd>=0);const char malformed[]="@sample\nspl0=0;\0spl1=0;";CHECK(write(fd,malformed,sizeof(malformed))==(ssize_t)sizeof(malformed));CHECK(!close(fd));cli(argv[1],path,"77",".2",1);CHECK(!unlink(path));
    FILE *full=fopen("/dev/full","w");CHECK(full);CHECK(!setvbuf(full,NULL,_IONBF,0));CHECK(audio_block_probe_run(source,77,7,.2f,-.4f,full)==1);fclose(full);return 0;
}
