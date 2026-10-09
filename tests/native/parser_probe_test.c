#define _POSIX_C_SOURCE 200809L
#include "parser_probe.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include <sys/wait.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x);exit(1);}}while(0)
static const char*half="@init\ngain=.5; blocks=0; samples=0;\n@slider\nrate_gain=gain*srate/48000;\n@block\nblocks+=1;\n@sample\nsamples+=1; spl0*=gain; spl1*=gain;";
static char*run(const char*s,const char*a,size_t frames){FILE*f=tmpfile();CHECK(f);CHECK(parser_probe_run(s,a,77,frames,.2f,-.4f,f)==0);CHECK(!fseek(f,0,SEEK_END));long size=ftell(f);CHECK(size>0);char*text=calloc((size_t)size+1,1);CHECK(text&&!fseek(f,0,SEEK_SET)&&fread(text,1,(size_t)size,f)==(size_t)size);CHECK(!fclose(f));return text;}
static void test_parser_probe_observes_sources_and_replacement(void){
 char*t=run("@sample\r\nspl0*=gain;spl1*=gain;\r\n@block\r\nblocks+=1;\r\n@slider\r\ngain=.5;\r\n@init\r\nblocks=0;",NULL,1);CHECK(strstr(t,"\"blocks\":1")&&strstr(t,"\"samples\":null")&&strstr(t,"[0.100000001,-0.200000003]")&&strstr(t,"\"load_code\":1"));free(t);
 const char*bad[]={"@sample\nspl0=0;\n@sample\nspl1=0;","@unknown\na=1;\n@sample\nspl0=0;"};
 for(int i=0;i<2;i++){t=run(bad[i],half,7);CHECK(strstr(t,i?"\"load_code\":-8":"\"load_code\":-6"));CHECK(strstr(t,i?"\"source_line\":1":"\"source_line\":3"));CHECK(strstr(t,"\"blocks\":1,\"samples\":7")&&strstr(t,"\"blocks\":2,\"samples\":14")&&strstr(t,"\"gain\":0.5"));CHECK(strstr(t,"[0.100000001,-0.200000003]"));free(t);}
 t=run("@init\ngain=.25;\n@sample\nspl0*=gain;spl1*=gain;",half,7);CHECK(strstr(t,"\"gain\":0.25")&&strstr(t,"[0.0500000007,-0.100000001]"));free(t);
 t=run(bad[0],NULL,1);CHECK(strstr(t,"\"load_code\":-6")&&!strstr(t,"\"op\":\"process\""));free(t);
 FILE*f=tmpfile();CHECK(f);CHECK(parser_probe_run(half,NULL,1,2,.2f,-.4f,f)!=0);CHECK(parser_probe_run(half,NULL,0,1,.2f,-.4f,f)!=0);CHECK(parser_probe_run(half,NULL,1000001,1,.2f,-.4f,f)!=0);CHECK(parser_probe_run(half,NULL,77,1,NAN,0,f)!=0);CHECK(!fclose(f));f=fopen("/dev/full","w");CHECK(f);setvbuf(f,NULL,_IONBF,0);CHECK(parser_probe_run(half,NULL,77,1,.2f,-.4f,f)!=0);fclose(f);
}
static int cli(const char*binary,const char*source,const char*cap,const char*left,const char*extra){pid_t p=fork();CHECK(p>=0);if(!p){FILE*f=freopen("/dev/null","w",stdout);if(!f)_exit(99);if(extra)execl(binary,binary,"--source",source,"--capacity",cap,"--frames","1","--left",left,"--right","-.4",extra,"x",(char*)NULL);else execl(binary,binary,"--source",source,"--capacity",cap,"--frames","1","--left",left,"--right","-.4",(char*)NULL);_exit(99);}int status;CHECK(waitpid(p,&status,0)==p);return WIFEXITED(status)?WEXITSTATUS(status):99;}
int main(int argc,char**argv){CHECK(argc==2);test_parser_probe_observes_sources_and_replacement();char path[]="/tmp/jdsp-parser-XXXXXX";int fd=mkstemp(path);CHECK(fd>=0);FILE*f=fdopen(fd,"wb");CHECK(f&&fwrite(half,1,strlen(half),f)==strlen(half)&&!fclose(f));CHECK(cli(argv[1],path,"77",".2",NULL)==0);CHECK(cli(argv[1],path,"0",".2",NULL)!=0);CHECK(cli(argv[1],path,"77","0x1p0",NULL)!=0);CHECK(cli(argv[1],path,"77",".2","--unknown")!=0);CHECK(cli(argv[1],path,"77",".2","--source")!=0);f=fopen(path,"wb");CHECK(f&&fwrite("@sample\0x=1;",1,12,f)==12&&!fclose(f));CHECK(cli(argv[1],path,"77",".2",NULL)!=0);f=fopen(path,"wb");CHECK(f&&!fclose(f));CHECK(cli(argv[1],path,"77",".2",NULL)!=0);CHECK(!unlink(path));return 0;}
