#include "liveprogEngineBridge.h"
#include "../jdsp_header.h"
#include <stdatomic.h>
#include <stdlib.h>
struct LiveProgEngineBridge {
    LiveProgRuntime *runtime;
    LiveProgProcessingLease *lease;
    atomic_uint admission;
    int directPolicy;
};
static _Thread_local JamesDSPLib *owner;
static _Thread_local unsigned depth;
static _Thread_local JamesDSPLib *controlOwner;
static _Thread_local unsigned controlDepth;
LiveProgRuntimeResult JamesDSPAttachLiveprogRuntime(JamesDSPLib *d,LiveProgRuntime *runtime)
{
    if(!d || !runtime || !d->tmpBuffer[0] || !d->tmpBuffer[1])return LIVEPROG_RUNTIME_INVALID;
    if(d->liveprogEngineBridge)return LIVEPROG_RUNTIME_REJECTED;
    LiveProgSlotInfo legacy;
    if(!LiveProgBankGetSlotInfo(d->liveprogBank,0,&legacy) || legacy.loaded)return LIVEPROG_RUNTIME_REJECTED;
    LiveProgRuntimeInfo info;
    LiveProgRuntimeResult result=LiveProgRuntimeGetInfo(runtime,&info);
    if(result!=LIVEPROG_RUNTIME_OK)return result;
    if(info.format.effectiveRate!=d->fs || info.format.frameCapacity!=d->workChannelCapacity || info.format.channels!=2)return LIVEPROG_RUNTIME_REJECTED;
    LiveProgEngineBridge *bridge=calloc(1,sizeof(*bridge));
    if(!bridge)return LIVEPROG_RUNTIME_FAILED;
    bridge->lease=LiveProgProcessingLeaseCreate();
    if(!bridge->lease){free(bridge);return LIVEPROG_RUNTIME_FAILED;}
    bridge->runtime=runtime;bridge->directPolicy=d->directSampleRate;atomic_init(&bridge->admission,0);
    d->liveprogEngineBridge=bridge;
    return LIVEPROG_RUNTIME_OK;
}
LiveProgRuntimeResult JamesDSPDetachLiveprogRuntime(JamesDSPLib *d)
{
    if(!d)return LIVEPROG_RUNTIME_INVALID;
    LiveProgEngineBridge *bridge=d->liveprogEngineBridge;
    if(!bridge)return LIVEPROG_RUNTIME_OK;
    unsigned expected=0;
    if(!atomic_compare_exchange_strong(&bridge->admission,&expected,2))return LIVEPROG_RUNTIME_BUSY;
    LiveProgRuntimeResult result=LiveProgProcessingLeaseDestroy(&bridge->lease);
    if(result!=LIVEPROG_RUNTIME_OK){atomic_store(&bridge->admission,0);return result;}
    d->liveprogEngineBridge=NULL;free(bridge);return LIVEPROG_RUNTIME_OK;
}
int LiveProgEngineEnter(JamesDSPLib *d)
{
    if(!d->liveprogEngineBridge)return 1;
    if(depth){if(owner!=d)return 0;++depth;return 1;}
    unsigned expected=0;
    if(!atomic_compare_exchange_strong(&d->liveprogEngineBridge->admission,&expected,1))return 0;
    LiveProgRuntimeResult result=LiveProgRuntimeTryAcquire(d->liveprogEngineBridge->runtime,d->liveprogEngineBridge->lease);
    if(result!=LIVEPROG_RUNTIME_OK){atomic_store(&d->liveprogEngineBridge->admission,0);return 0;}
    owner=d;depth=1;return 1;
}
void LiveProgEngineLeave(JamesDSPLib *d)
{
    if(!d->liveprogEngineBridge || owner!=d || !depth)return;
    if(--depth)return;
    LiveProgProcessingLeaseRelease(d->liveprogEngineBridge->lease);
    owner=NULL;atomic_store(&d->liveprogEngineBridge->admission,0);
}
void LiveProgEngineProcess(JamesDSPLib *d,size_t frames)
{
    if(!LiveProgEngineEnter(d))return;
    LiveProgAudioBlock block={d->tmpBuffer[0],d->tmpBuffer[1],frames,d->workChannelCapacity};
    LiveProgProcessingLeaseProcessBlock(d->liveprogEngineBridge->lease,&block,NULL);
    LiveProgEngineLeave(d);
}

LiveProgRuntimeResult LiveProgEngineControlEnter(JamesDSPLib *d)
{
    if(!d)return LIVEPROG_RUNTIME_INVALID;
    if(!d->liveprogEngineBridge)return LIVEPROG_RUNTIME_OK;
    if(controlDepth){if(controlOwner!=d)return LIVEPROG_RUNTIME_BUSY;++controlDepth;return LIVEPROG_RUNTIME_OK;}
    unsigned expected=0;
    if(!atomic_compare_exchange_strong(&d->liveprogEngineBridge->admission,&expected,2))return LIVEPROG_RUNTIME_BUSY;
    controlOwner=d;controlDepth=1;return LIVEPROG_RUNTIME_OK;
}
void LiveProgEngineControlLeave(JamesDSPLib *d)
{
    if(!d->liveprogEngineBridge || controlOwner!=d || !controlDepth)return;
    if(--controlDepth)return;
    controlOwner=NULL;atomic_store(&d->liveprogEngineBridge->admission,0);
}
LiveProgRuntimeResult LiveProgEngineConfigure(JamesDSPLib *d,float rate,size_t capacity,int force)
{
    if(!d->liveprogEngineBridge)return LIVEPROG_RUNTIME_OK;
    LiveProgRuntimeFormat format={rate,capacity,2};
    return LiveProgRuntimeConfigure(d->liveprogEngineBridge->runtime,&format,force);
}
void LiveProgEngineSetDirectPolicy(JamesDSPLib *d,int direct)
{
    if(d->liveprogEngineBridge)d->liveprogEngineBridge->directPolicy=direct!=0;
    else d->directSampleRate=direct!=0;
}
int LiveProgEngineGetDirectPolicy(JamesDSPLib *d)
{ return d->liveprogEngineBridge ? d->liveprogEngineBridge->directPolicy : d->directSampleRate; }
