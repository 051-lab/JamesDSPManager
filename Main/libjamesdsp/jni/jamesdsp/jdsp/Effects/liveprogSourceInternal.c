#include "liveprogSourceInternal.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
static int fail(LiveProgDiagnostic*d,int result,LiveProgDiagnosticKind kind,LiveProgSection section,size_t line,const char*message){if(d){memset(d,0,sizeof(*d));d->kind=kind;d->section=section;d->sourceLine=line;d->loadResult=result;snprintf(d->message,sizeof(d->message),"%s",message);}return result;}
int LiveProgSourceParse(const char*source,LiveProgSourceSection sections[4],LiveProgDiagnostic*d){
 if(sections)memset(sections,0,sizeof(*sections)*4);
 if(!source||!sections)return fail(d,-9,LIVEPROG_DIAGNOSTIC_INVALID_ARGUMENT,LIVEPROG_SECTION_NONE,0,"Invalid LiveProg bank, slot or source");
 if(d){memset(d,0,sizeof(*d));d->loadResult=1;}
 const char*end=source+strlen(source),*line=source;size_t lineNumber=1;int current=-1,block=0;char quote=0;int escape=0;
 while(line<end){
  const char*newline=memchr(line,'\n',(size_t)(end-line)),*stop=newline?newline:end,*p=line;
  while(p<stop&&(*p==' '||*p=='\t'))p++;
  if(!block&&!quote&&p<stop&&*p=='@'){
   const char*name=++p;while(p<stop&&(isalnum((unsigned char)*p)||*p=='_'))p++;size_t len=(size_t)(p-name);
   while(p<stop&&(*p==' '||*p=='\t'||*p=='\r'))p++;
   if(!len||(p<stop&&!(p+1<stop&&p[0]=='/'&&p[1]=='/')))return fail(d,-8,LIVEPROG_DIAGNOSTIC_MALFORMED_MARKER,LIVEPROG_SECTION_NONE,lineNumber,"Malformed LiveProg section marker");
   static const char*names[]={"init","slider","block","sample"};int section=-1;for(int i=0;i<4;i++)if(strlen(names[i])==len&&!memcmp(name,names[i],len)){section=i;break;}
   if(section<0)return fail(d,-8,LIVEPROG_DIAGNOSTIC_UNSUPPORTED_SECTION,LIVEPROG_SECTION_NONE,lineNumber,"Unsupported LiveProg section");
   if(sections[section].present)return fail(d,-6,LIVEPROG_DIAGNOSTIC_DUPLICATE_SECTION,(LiveProgSection)(section+1),lineNumber,"Duplicate LiveProg section");
   if(current>=0)sections[current].length=(size_t)(line-sections[current].start);
   current=section;sections[current].present=1;sections[current].markerLine=lineNumber;sections[current].bodyLine=lineNumber+1;sections[current].start=newline?newline+1:end;
  }else{
   for(p=line;p<stop;p++){
    if(block){if(p+1<stop&&p[0]=='*'&&p[1]=='/'){block=0;p++;}continue;}
    if(quote){if(escape)escape=0;else if(*p=='\\')escape=1;else if(*p==quote)quote=0;continue;}
    if(p+1<stop&&p[0]=='/'&&p[1]=='/')break;
    if(p+1<stop&&p[0]=='/'&&p[1]=='*'){block=1;p++;continue;}
    if(current>=0&&!isspace((unsigned char)*p)){sections[current].hasCode=1;if(*p=='\''||*p=='"')quote=*p;}
   }
   /* Backslash escapes a newline inside an EEL string. */
   if(quote&&newline&&escape)escape=0;
  }
  line=newline?newline+1:end;lineNumber++;
 }
 if(current>=0){sections[current].length=(size_t)(end-sections[current].start);if(block||quote)sections[current].hasCode=1;}
 if(!sections[3].present)return fail(d,-2,LIVEPROG_DIAGNOSTIC_MISSING_SAMPLE,LIVEPROG_SECTION_SAMPLE,0,"Missing @sample section");
 return 1;
}
