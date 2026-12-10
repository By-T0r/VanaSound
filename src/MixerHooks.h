#pragma once
#include <intrin.h>
#include "Scenery.h"
#include "../vendor/minhook/include/MinHook.h"

uintptr_t clientBase=0;
volatile LONG gainPercent=50,uiGainPercent=50,activeInstance=0;
using RequestFn=int (__thiscall*)(void*,void*,int);
using UiFn=int (__thiscall*)(void*,int,int);
UiFn originalUi=nullptr;
void* uiTarget=nullptr;
uint8_t installedUi[8]{};
LONG ui_gain() { return InterlockedCompareExchange(&uiGainPercent,0,0); }
using VolumeFn=void (__cdecl*)(int,int,int);
RequestFn originalRequest=nullptr;
VolumeFn originalVolume=nullptr;
void* requestTarget=nullptr; void* volumeTarget=nullptr;
bool hooksCreated=false;
std::atomic<bool> mixerActive{false};
uint8_t requestPrefix[8]{};
uint8_t installedRequest[8]{},installedVolume[8]{};
LONG gain() { return InterlockedCompareExchange(&gainPercent,0,0); }
int scaled(int volume,LONG percent) {
    if(percent==100) return volume; // Exact native passthrough, including unusual arguments.
    const int bounded=volume<0 ? 0 : volume>127 ? 127 : volume;
    return (bounded*percent+50)/100;
}
uintptr_t caller_rva(void* address) { return reinterpret_cast<uintptr_t>(address)-clientBase; }
int __fastcall ui_hook(void* resource,void*,int pan,int volume) {
    if(!mixerActive.load()) return originalUi(resource,pan,volume);
    const auto caller=caller_rva(_ReturnAddress());
    for(auto site:audioSites.uiCalls) if(caller==site+5) {
        const int adjusted=scaled(volume,ui_gain());
        volume=adjusted; break;
    }
    return originalUi(resource,pan,volume);
}
// Only track eligible effects. A missed or colliding token leaves the update at native gain.
volatile LONG effectTokens[2048]{};
void* rampTarget=nullptr;
void* originalRamp=nullptr;
uint8_t installedRamp[8]{};

int __stdcall action_ramp_level(int token,int nativeLevel) {
    if(!mixerActive.load() || token<=0) return nativeLevel;
    const LONG percent=gain();
    if(percent==100 || InterlockedCompareExchange(&effectTokens[token % _countof(effectTokens)],0,0)!=token)
        return nativeLevel;
    // This is a mixer level, not the 0..127 volume used by sound requests.
    return static_cast<int>((static_cast<int64_t>(nativeLevel)*percent+50)/100);
}

// At this verified instruction EAX holds the native target. Leave the client's
// duration, starting level, locking and interpolation in its original code.
__declspec(naked) void ramp_hook() {
    __asm {
        pushfd
        push ecx
        push edx
        push eax
        push edi
        call action_ramp_level
        pop edx
        pop ecx
        popfd
        jmp dword ptr [originalRamp]
    }
}
bool adjustable_effect(void* resource) {
    struct Header { char signature[8]; uint32_t id; } header{};
    const DWORD error=GetLastError();
    const bool valid=resource && read(reinterpret_cast<uintptr_t>(resource)+0x30,header);
    SetLastError(error);
    if(!valid || std::memcmp(header.signature,"SeSep",5)!=0) return false;
    switch(header.id) {
    case 2184: // Undulating Confluence
    case 2250: // Veridical Conflux and avatar crystals
    case 9013: // Home Point
    case 9289: // Planar Rift
        return false;
    default:
        const auto ids=scenery::current.load();
        return ids && !std::binary_search(ids->begin(),ids->end(),header.id);
    }
}
int __fastcall request_hook(void* resource,void*,void* pan,int volume) {
    if(!mixerActive.load()) return originalRequest(resource,pan,volume);
    const auto caller=caller_rva(_ReturnAddress());
    const bool effect=(caller==(audioSites.spatialCall+5) || caller==(audioSites.secondaryCall+5)) && adjustable_effect(resource);
    if(effect) {
        const int adjusted=scaled(volume,gain());
        volume=adjusted;
    }
    const int result=originalRequest(resource,pan,volume);
    if(result>0) InterlockedExchange(&effectTokens[result % _countof(effectTokens)],effect ? result : 0);
    return caller==(audioSites.spatialCall+5) && result==-1 ? 0 : result;
}
void __cdecl volume_hook(int token,int volume,int duration) {
    if(mixerActive.load() && caller_rva(_ReturnAddress())==(audioSites.updateCall+5) && token>0 &&
       InterlockedCompareExchange(&effectTokens[token % _countof(effectTokens)],0,0)==token) {
        const int adjusted=scaled(volume,gain());
        volume=adjusted;
    }
    originalVolume(token,volume,duration);
}
bool bytes_equal(void* target,const uint8_t* expected) {
    uint8_t actual[8]{};
    return read(reinterpret_cast<uintptr_t>(target),actual) && !std::memcmp(actual,expected,8);
}
bool direct_call(uintptr_t instruction,uintptr_t target) {
    uint8_t bytes[5]{}; uint32_t offset=0;
    if(!read(instruction,bytes) || bytes[0]!=0xE8) return false;
    std::memcpy(&offset,bytes+1,4); return instruction+5+offset==target;
}
MH_STATUS disable_hooks() {
    mixerActive.store(false);
    InterlockedExchange(&gainPercent,100); InterlockedExchange(&uiGainPercent,100);
    if(!hooksCreated) return MH_OK;
    MH_STATUS firstError=MH_OK;
    for(void* target:{uiTarget,requestTarget,volumeTarget,rampTarget}) {
        const auto result=MH_QueueDisableHook(target);
        if(firstError==MH_OK && result!=MH_OK) firstError=result;
    }
    const auto status=MH_ApplyQueued();
    if(firstError!=MH_OK) return firstError;
    if(status==MH_OK) for(auto& token:effectTokens) InterlockedExchange(&token,0);
    return status;
}
MH_STATUS enable_hooks() {
    void* ui=reinterpret_cast<void*>(clientBase+audioSites.ui);
    void* request=reinterpret_cast<void*>(clientBase+audioSites.request);
    void* volume=reinterpret_cast<void*>(clientBase+audioSites.volume);
    void* ramp=reinterpret_cast<void*>(clientBase+audioSites.timedRamp);
    requestPrefix[0]=0xA0; const uint32_t flags=static_cast<uint32_t>(clientBase+audioSites.soundEnabled);
    std::memcpy(requestPrefix+1,&flags,4); requestPrefix[5]=0x56; requestPrefix[6]=0x84; requestPrefix[7]=0xC0;
    if(!hooksCreated) {
        for(auto site:audioSites.uiCalls) if(!direct_call(clientBase+site,reinterpret_cast<uintptr_t>(ui))) return MH_ERROR_UNSUPPORTED_FUNCTION;
        if(!bytes_equal(ramp,rampCalculation) || !bytes_equal(ui,uiPrefix) || !bytes_equal(request,requestPrefix) || !bytes_equal(volume,volumePrefix) ||
           !direct_call(clientBase+audioSites.spatialCall,reinterpret_cast<uintptr_t>(request)) ||
           !direct_call(clientBase+audioSites.secondaryCall,reinterpret_cast<uintptr_t>(request)) ||
           !direct_call(clientBase+audioSites.updateCall,reinterpret_cast<uintptr_t>(volume))) return MH_ERROR_UNSUPPORTED_FUNCTION;
        auto status=MH_Initialize(); if(status!=MH_OK) return status;
        status=MH_CreateHook(request,reinterpret_cast<void*>(request_hook),reinterpret_cast<void**>(&originalRequest));
        if(status!=MH_OK) { MH_Uninitialize(); return status; }
        status=MH_CreateHook(volume,reinterpret_cast<void*>(volume_hook),reinterpret_cast<void**>(&originalVolume));
        if(status!=MH_OK) { MH_RemoveHook(request); MH_Uninitialize(); return status; }
        status=MH_CreateHook(ui,reinterpret_cast<void*>(ui_hook),reinterpret_cast<void**>(&originalUi));
        if(status!=MH_OK) { MH_RemoveHook(request); MH_RemoveHook(volume); MH_Uninitialize(); return status; }
        status=MH_CreateHook(ramp,reinterpret_cast<void*>(ramp_hook),&originalRamp);
        if(status!=MH_OK) { MH_Uninitialize(); return status; }
        HMODULE pinned=nullptr;
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(request_hook),&pinned)) {
            MH_RemoveHook(ui); MH_RemoveHook(request); MH_RemoveHook(volume); MH_Uninitialize(); return MH_ERROR_MEMORY_ALLOC;
        }
        rampTarget=ramp; uiTarget=ui; requestTarget=request; volumeTarget=volume; hooksCreated=true;
    } else if(ramp!=rampTarget || (!bytes_equal(ramp,rampCalculation) && !bytes_equal(ramp,installedRamp)) || ui!=uiTarget || (!bytes_equal(ui,uiPrefix) && !bytes_equal(ui,installedUi)) || request!=requestTarget || volume!=volumeTarget ||
        (!bytes_equal(request,requestPrefix) && !bytes_equal(request,installedRequest)) ||
        (!bytes_equal(volume,volumePrefix) && !bytes_equal(volume,installedVolume))) return MH_ERROR_UNSUPPORTED_FUNCTION;
    MH_STATUS status=MH_OK;
    for(void* target:{ui,request,volume,ramp}) {
        status=MH_QueueEnableHook(target);
        if(status!=MH_OK) break;
    }
    if(status==MH_OK) status=MH_ApplyQueued();
    if(status!=MH_OK) { disable_hooks(); return status; }
    read(reinterpret_cast<uintptr_t>(ui),installedUi); read(reinterpret_cast<uintptr_t>(request),installedRequest); read(reinterpret_cast<uintptr_t>(volume),installedVolume);
    read(reinterpret_cast<uintptr_t>(ramp),installedRamp,sizeof installedRamp);
    mixerActive.store(true);
    return MH_OK;
}
