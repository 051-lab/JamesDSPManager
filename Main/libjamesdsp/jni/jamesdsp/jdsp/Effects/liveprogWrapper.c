/* Compiler-global serialization is a separate runtime adoption gate. */
void NSEEL_HOSTSTUB_EnterMutex() { }
void NSEEL_HOSTSTUB_LeaveMutex() { }
#include "../jdsp_header.h"

void LiveProgConstructor(JamesDSPLib *jdsp)
{ jdsp->liveprogBank=LiveProgBankCreate(1,jdsp->fs); jdsp->liveprogEnabled=0; }
void LiveProgDestructor(JamesDSPLib *jdsp)
{ LiveProgBankDestroy(jdsp->liveprogBank); jdsp->liveprogBank=NULL; jdsp->liveprogEnabled=0; }
void LiveProgEnable(JamesDSPLib *jdsp)
{
    jdsp_lock(jdsp);
    jdsp->liveprogEnabled=LiveProgBankSetEnabled(jdsp->liveprogBank,0,1);
    jdsp_unlock(jdsp);
}
void LiveProgDisable(JamesDSPLib *jdsp)
{
    jdsp_lock(jdsp);
    LiveProgBankSetEnabled(jdsp->liveprogBank,0,0); jdsp->liveprogEnabled=0;
    jdsp_unlock(jdsp);
}
int LiveProgStringParser(JamesDSPLib *jdsp,char *source,char *error,size_t size)
{
    if (!jdsp) return LiveProgBankLoad(NULL,0,source,error,size);
    jdsp_lock(jdsp);
    int result=LiveProgBankLoad(jdsp->liveprogBank,0,source,error,size);
    jdsp_unlock(jdsp); return result;
}
LiveProgParameterResult LiveProgSetParameter(JamesDSPLib *jdsp,const char *name,float value)
{
    if (!jdsp) return LIVEPROG_PARAMETER_REJECTED;
    jdsp_lock(jdsp);
    LiveProgParameterResult result=LiveProgBankSetParameter(jdsp->liveprogBank,0,name,value);
    jdsp_unlock(jdsp); return result;
}
int LiveProgSetVariable(JamesDSPLib *jdsp,const char *name,float value)
{ return LiveProgSetParameter(jdsp,name,value)==LIVEPROG_PARAMETER_APPLIED; }
int LiveProgRefreshSampleRatePaused(JamesDSPLib *jdsp,float effectiveRate,int force)
{ return jdsp ? LiveProgBankRefreshRate(jdsp->liveprogBank,effectiveRate,force) : 0; }
void LiveProgProcess(JamesDSPLib *jdsp,size_t frames)
{ LiveProgBankProcessSlot(jdsp->liveprogBank,0,jdsp->tmpBuffer[0],jdsp->tmpBuffer[1],frames); }
