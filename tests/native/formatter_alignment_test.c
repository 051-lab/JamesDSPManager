/* Catches unaligned formatter chunk accesses and preserves actual output. */
#define STB_SPRINTF_STATIC
#define STB_SPRINTF_IMPLEMENTATION
#include "Effects/eel2/stb_sprintf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define REQUIRE(c) do { if(!(c)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#c);exit(1); } } while(0)
static void test_format(unsigned outOffset,unsigned fmtOffset,unsigned strOffset,int mode,int limit)
{
    _Alignas(8) char output[256],format[128],string[128];
    const char *formats[]={"literalabcdefgh","%s","%08d","%12s","%016llx"};
    const char *expected[]={"literalabcdefgh","abcdefgh","00001234","         abc","0000000000001234"};
    memset(output,0x5a,sizeof(output));memset(format,0,sizeof(format));memset(string,0,sizeof(string));
    strcpy(format+fmtOffset,formats[mode]);strcpy(string+strOffset,mode==3?"abc":"abcdefgh");
    char *dst=output+16+outOffset;
    int result;
    if(mode==0) result=stbsp_snprintf(dst,limit,format+fmtOffset);
    else if(mode==1 || mode==3) result=stbsp_snprintf(dst,limit,format+fmtOffset,string+strOffset);
    else if(mode==2) result=stbsp_snprintf(dst,limit,format+fmtOffset,1234);
    else result=stbsp_snprintf(dst,limit,format+fmtOffset,0x1234ULL);
    REQUIRE(result==(int)strlen(expected[mode]));
    size_t length=strlen(expected[mode]);if(length>=(size_t)limit) length=(size_t)limit-1;
    REQUIRE(!memcmp(dst,expected[mode],length));REQUIRE(dst[length]==0);
    for(size_t i=0;i<(size_t)(dst-output);i++) REQUIRE((unsigned char)output[i]==0x5a);
    for(size_t i=(size_t)(dst-output)+length+1;i<sizeof(output);i++) REQUIRE((unsigned char)output[i]==0x5a);
}
int main(void)
{
    for(unsigned out=0;out<4;out++) for(unsigned fmt=0;fmt<4;fmt++) for(unsigned str=0;str<4;str++)
        for(int mode=0;mode<5;mode++) { test_format(out,fmt,str,mode,100);test_format(out,fmt,str,mode,5); }
    puts("formatter alignment/output/canaries passed");return 0;
}
