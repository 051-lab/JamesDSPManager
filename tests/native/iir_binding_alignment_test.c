#include <stdint.h>
#include "Effects/liveprogBank.h"
#include "Effects/eel2/numericSys/FilterDesign/fdesign.h"
#include "audio_allocation_monitor.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(c) do { if(!(c)) {fprintf(stderr,"%s:%d failed: %s\n",__FILE__,__LINE__,#c);exit(1);} } while(0)
typedef union {LinkwitzRileyCrossover two;ThreeBandsCrossover three;FourBandsCrossover four;
 FiveBandsCrossover five;SixBandsCrossover six;SevenBandsCrossover seven;EightBandsCrossover eight;} State;
static void init(State *s,int bands) {
 memset(s,0,sizeof(*s));
 switch(bands) {
 case 2:LWZRCalculateCoefficients(&s->two,48000,400,0);break;
 case 3:init3BandsCrossover(&s->three,48000,400,1000);break;
 case 4:init4BandsCrossover(&s->four,48000,400,1000,2000);break;
 case 5:init5BandsCrossover(&s->five,48000,400,1000,2000,3000);break;
 case 6:init6BandsCrossover(&s->six,48000,400,1000,2000,3000,4000);break;
 case 7:init7BandsCrossover(&s->seven,48000,400,1000,2000,3000,4000,5000);break;
 case 8:init8BandsCrossover(&s->eight,48000,400,1000,2000,3000,4000,5000,6000);break;
 }
}
static void clear(State *s,int bands) {
 switch(bands) {
 case 2:LWZRClearStateVariable(&s->two);break;
 case 3:clearState3BandsCrossover(&s->three);break;
 case 4:clearState4BandsCrossover(&s->four);break;
 case 5:clearState5BandsCrossover(&s->five);break;
 case 6:clearState6BandsCrossover(&s->six);break;
 case 7:clearState7BandsCrossover(&s->seven);break;
 case 8:clearState8BandsCrossover(&s->eight);break;
 }
}
static void process(State *s,int bands,float input,double *out) {
 switch(bands) {
 case 2:LWZRProcessSample(&s->two,input,out,out+1);break;
 case 3:process3BandsCrossover(&s->three,input,out,out+1,out+2);break;
 case 4:process4BandsCrossover(&s->four,input,out,out+1,out+2,out+3);break;
 case 5:process5BandsCrossover(&s->five,input,out,out+1,out+2,out+3,out+4);break;
 case 6:process6BandsCrossover(&s->six,input,out,out+1,out+2,out+3,out+4,out+5);break;
 case 7:process7BandsCrossover(&s->seven,input,out,out+1,out+2,out+3,out+4,out+5,out+6);break;
 case 8:process8BandsCrossover(&s->eight,input,out,out+1,out+2,out+3,out+4,out+5,out+6,out+7);break;
 }
}
static void exercise(int bands,int offset) {
 char source[2048],error[256];int n=snprintf(source,sizeof(source),"@init\nbase=%d;used=IIRBandSplitterInit(base,srate",offset);
 const int cutoffs[]={400,1000,2000,3000,4000,5000,6000};
 for(int i=0;i<bands-1;i++)n+=snprintf(source+n,sizeof(source)-(size_t)n,",%d",cutoffs[i]);
 n+=snprintf(source+n,sizeof(source)-(size_t)n,");\n@block\nIIRBandSplitterClearState(base);\n@sample\nIIRBandSplitterProcess(base,spl0");
 for(int i=0;i<bands;i++)n+=snprintf(source+n,sizeof(source)-(size_t)n,",o%d",i);
 n+=snprintf(source+n,sizeof(source)-(size_t)n,");spl0=o0;spl1=o1;\n");CHECK(n<(int)sizeof(source));
 LiveProgBank *bank=LiveProgBankCreate(1,48000);CHECK(bank);
 CHECK(LiveProgBankLoad(bank,0,source,error,sizeof(error))==1);CHECK(LiveProgBankSetEnabled(bank,0,1));
 State reference;init(&reference,bands);
 for(int block=0;block<2;block++) {
  float left[8]={1,0,0,0,0,0,0,0},right[8]={0};double expected[8][8];
  clear(&reference,bands);
  for(int i=0;i<8;i++)process(&reference,bands,left[i],expected[i]);
  audio_allocation_begin();int processed=LiveProgBankProcessSlot(bank,0,left,right,8);
  AudioAllocationCounts counts=audio_allocation_end();CHECK(processed==LIVEPROG_PROCESS_PROCESSED);
  CHECK(!counts.mallocCalls&&!counts.callocCalls&&!counts.reallocCalls&&!counts.alignedAllocCalls&&!counts.posixMemalignCalls&&!counts.strdupCalls&&!counts.freeCalls);
  for(int i=0;i<8;i++) {CHECK(fabsf(left[i]-(float)expected[i][0])<1e-6f);CHECK(fabsf(right[i]+(float)expected[i][1])<1e-6f);}
  for(int i=0;i<bands;i++) {char name[16];float value;snprintf(name,sizeof(name),"o%d",i);CHECK(LiveProgBankGetVariable(bank,0,name,&value));CHECK(fabsf(value-(float)(i%2?-expected[7][i]:expected[7][i]))<1e-6f);}
 }
 LiveProgBankDestroy(bank);
}
static void insufficient_outputs(void) {
 LiveProgBank *bank=LiveProgBankCreate(1,48000);char error[256];CHECK(bank);
 CHECK(LiveProgBankLoad(bank,0,"@init\nIIRBandSplitterInit(0,srate,400,1000);\n@sample\nr=IIRBandSplitterProcess(0,spl0);spl0=r;\n",error,sizeof(error))==1);
 CHECK(LiveProgBankSetEnabled(bank,0,1));float left=1,right=0;
 CHECK(LiveProgBankProcessSlot(bank,0,&left,&right,1)==LIVEPROG_PROCESS_PROCESSED);
 CHECK(left==-1);CHECK(right==0);LiveProgBankDestroy(bank);
}
int main(int argc,char **argv) {(void)argv;if(argc>1){insufficient_outputs();return 0;}CHECK(audio_allocation_self_test()==0);for(int bands=2;bands<=8;bands++)for(int offset=0;offset<=1;offset++)exercise(bands,offset);puts("IIR binding alignment/reference/reset/allocation passed");return 0;}
