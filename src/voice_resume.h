#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <atomic>
#include "MinHook.h"

// Offsets and callback layout are specific to the 2018 PC build.
namespace VoiceResume {
using Byte=unsigned char;
using Id=uint32_t;
using Object=uint64_t;
struct Info { Object cookie, object; Id playing, event; };
static_assert(sizeof(Info)==24);
using Callback=void(*)(Id,Info*);
using Post=Id(*)(Id,Object,Id,Callback,Object,void*,Id);
using Seek=int(*)(Id,Object,int,bool,Id);
using Tick=void(*)(void*);
using Clock=float(*)(void*);
using Parse=uintptr_t(*)(void*);
using Reset=uintptr_t(*)();
using Register=void(*)(const char*,void*);
using Lookup=int(*)(const char*,int);
struct Slot { char name[64]; void* handle; int index,frames; };
static_assert(sizeof(Slot)==80);
struct Cue { Id speaker,hash,start,end,text; };
struct Voice {
    Info info{};
    Id flags{};
    void* handle{};
    char name[64]{};
    int ms=-1;
    bool armed=false, stopped=false;
};
inline Byte* game{};
inline Post post{};
inline Callback finish{};
inline Clock clockFn{};
inline Tick tickFn{};
inline Parse parseFn{};
inline Reset resetFn{};
inline Register registerFn{};
inline Lookup lookup{};
inline Seek seek{};
inline std::atomic<bool> paused{false},refresh{false};
inline SRWLOCK mutex=SRWLOCK_INIT;
struct Guard {
    Guard(){AcquireSRWLockExclusive(&mutex);}
    ~Guard(){ReleaseSRWLockExclusive(&mutex);}
};
struct Section {
    CRITICAL_SECTION* cs;
    explicit Section(CRITICAL_SECTION* p):cs(p){if(cs) EnterCriticalSection(cs);}
    ~Section(){if(cs) LeaveCriticalSection(cs);}
};
inline Voice voices[32]{};
// A post is followed by registration of the associated playback handle.
// Store only IDs and flags in the short-lived correlation table.
struct Posted { Info info; Id flags; };
inline Posted recent[512]{};
template<typename T> T read(const void* p) { T v; std::memcpy(&v,p,sizeof v);return v; }
inline Id number(size_t at) { return read<Id>(game+at); }
inline Voice* find(Id id) {
    if(id) for(auto& v:voices) if(v.info.playing==id) return &v;
    return nullptr;
}
inline Id onPost(Id event,Object object,Id flags,Callback cb,Object cookie,void* ext,Id target) {
    Id id=post(event,object,flags,cb,cookie,ext,target);
    if(id && (event==3543262025u || event==3350876069u))
        paused.store(event==3543262025u);
    if(id && reinterpret_cast<Byte*>(cb)==game+0x5ef1b0 && (flags&1) && !ext && !target) {
        Guard guard;
        recent[id%512]={{cookie,object,id,event},flags};
    }
    return id;
}
inline void onRegister(const char* name,void* handle) {
    registerFn(name,handle);
    if(!name || !handle) return;
    if(!std::strncmp(name,"SND_",4)) name+=4;
    if(std::strncmp(name,"vo_",3) && std::strncmp(name,"CINE_",5)) return;
    auto ptr=static_cast<Byte*>(handle);
    Id id=read<Id>(ptr+0x1c);
    Guard guard;
    auto& item=recent[id%512];
    if(!id || item.info.playing!=id || item.info.event!=read<Id>(ptr+0x18)) return;
    Voice* v=find(id);
    if(!v) for(auto& entry:voices) if(!entry.info.playing) {v=&entry;break;}
    if(!v) return;
    v->info=item.info;v->flags=item.flags;v->handle=handle;
    strncpy_s(v->name,name,_TRUNCATE);
}
inline void onCallback(Id type,Info* info) {
    if(type==1 && info) {
        Guard guard;
        auto v=find(info->playing);
        if(v && v->info.event==info->event) {
            // Keep the game-owned playback record until its replacement ends.
            if(v->armed) { v->stopped=true;return; }
            *v={};
        }
    }
    finish(type,info);
}
// Read the source position by ID. This build's query reads only handle+0x1c.
inline int position(Id id) {
    alignas(8) Id copy[16]={};copy[7]=id;
    float ms=clockFn(copy);
    return (ms>=0 && ms<86400000) ? int(ms) : -1;
}
inline float onClock(void* h) {
    const Id id=read<Id>(static_cast<Byte*>(h)+0x1c);
    { Guard guard;auto v=find(id);if(v && v->armed) return float(v->ms); }
    float ms=clockFn(h);
    if(ms>=0 && ms<86400000) {
        Guard guard;auto v=find(id);
        if(v && !v->armed) v->ms=int(ms);
    }
    return ms;
}
inline void arm() {
    for(auto& entry:voices) {
        Id id;
        { Guard guard;
          if(!entry.info.playing || entry.armed || std::strncmp(entry.name,"vo_",3)) continue;
          id=entry.info.playing; }
        int ms=position(id);
        Guard guard;
        if(entry.info.playing!=id) continue;
        if(ms>=0) entry.ms=ms;
        entry.armed=entry.ms>=0;
    }
}
inline int cursor(const Cue* data,int count,int first,int ms) {
    if(!data || first<0 || first>=count) return -1;
    while(first+1<count && data[first+1].hash==data[first].hash &&
          ms>=0 && data[first].end<=Id(ms)) ++first;
    return first;
}
// Match the game's callback validation and linked list lookup under its
// audio lock. Never retain a pointer into a previously unloaded language WAD.
inline Byte* live(const Voice& v) {
    Object cookie=v.info.cookie;
    if(!cookie || cookie>>59!=number(0x506c7e8)) return nullptr;
    auto index=(cookie>>32)&0x7ffffff;
    if(index>=(0x4fc5a48-0x24dca20)/40) return nullptr;
    Byte* item=game+0x24dca20+index*40;
    if(read<Object>(item)!=cookie) return nullptr;
    auto owner=read<Byte*>(item+24);
    if(!owner) return nullptr;
    Byte* head=owner+0x190;
    auto node=read<Byte*>(head);
    for(int i=0;i<1024 && node && node!=head;++i,node=read<Byte*>(node))
        if(node==v.handle && read<Id>(node+0x18)==v.info.event &&
           read<Id>(node+0x1c)==v.info.playing) return node;
    return nullptr;
}
inline void rebind() {
    auto count=int(number(0x2ccbc54));
    auto data=read<Cue*>(game+0x2ccbc40);
    if(!data || count<=0 || count>1000000) return;
    for(auto& entry:voices) {
        Voice v;
        { Guard guard; v=entry; }
        if(!v.info.playing) continue;
        int ms=v.armed?v.ms:position(v.info.playing);
        if(ms<0) ms=v.ms;
        int idx=cursor(data,count,lookup(v.name,-1),ms);
        auto cs=read<CRITICAL_SECTION*>(game+0x4fc5a48);
        if(!cs) continue;
        Section audio(cs);
        if(!live(v)) continue;
        Section subtitles(reinterpret_cast<CRITICAL_SECTION*>(game+0x2c4ac70));
        auto slots=reinterpret_cast<Slot*>(game+0x22e99d0);
        Slot* dest=nullptr;
        for(int i=0;i<8;++i) {
            if(slots[i].handle==v.handle) {dest=slots+i;break;}
            if(!slots[i].handle && !dest) dest=slots+i;
        }
        if(!dest) continue;
        if(idx<0) {
            if(dest->handle==v.handle) *dest=Slot{{},nullptr,-1,0};
            continue;
        }
        strcpy_s(dest->name,v.name);
        dest->index=idx;dest->handle=v.handle;dest->frames=0;
    }
}

inline void resume() {
    for(auto& entry:voices) {
        Voice v;
        { Guard guard;
          if(!entry.armed) continue;
          if(!entry.stopped) {entry.armed=false;continue;}
          v=entry;
        }
        auto info=v.info;
        Id replacement=0;
        auto cs=read<CRITICAL_SECTION*>(game+0x4fc5a48);
        bool valid=false;
        if(cs) {Section audio(cs); valid=live(v)!=nullptr;}
        if(valid) {
            replacement=post(info.event,info.object,v.flags,
                reinterpret_cast<Callback>(game+0x5ef1b0),info.cookie,nullptr,0);
        }
        bool attached=false;
        if(replacement) {
            Section audio(cs);
            auto node=live(v);
            if(node) {
                Guard guard;
                if(entry.info.playing==info.playing) {
                    std::memcpy(node+0x1c,&replacement,sizeof replacement);
                    entry.info.playing=replacement;entry.armed=false;entry.stopped=false;
                    attached=true;
                }
            }
        }
        if(attached) {
            // No snapping to markers. Scope the seek to the new playing ID.
            if(seek(info.event,info.object,v.ms,false,replacement)!=1)
                OutputDebugStringA("SubtitleHook: seek unavailable on replacement event.\n");
            refresh=true;
        } else {
            { Guard guard; if(entry.info.playing==info.playing) entry={}; }
            finish(1,&info);
        }
    }
}
inline uintptr_t parse(void* wad) {
    auto result=parseFn(wad);
    refresh=true;
    return result;
}
inline uintptr_t reset() {
    auto result=resetFn();
    refresh=true;
    return result;
}
inline bool transferring=false;
inline void tick(void* arg) {
    constexpr size_t phase=0x12fbae4,current=0x105ee3c,selected=0x22ade60;
    bool start=!number(phase) && number(current)!=number(selected);
    if(start) {arm();transferring=true;}
    tickFn(arg);
    if(transferring && !number(phase) && !paused.load()) {
        resume();transferring=false;
    }
    if(refresh.exchange(false)) rebind();
}
inline bool compatible(Byte* image) {
    auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(image);
    auto nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(image+dos->e_lfanew);
    return nt->OptionalHeader.SizeOfImage>=0x506c7ec
        && !std::memcmp(image+0x49d370,"\x48\x89\x4c\x24\x08\x55\x56\x57\x41\x54\x41\x55\x41\x56\x41\x57",16)
        && !std::memcmp(image+0x49d395,"\x48\x63\x05\x48\xe7\xe5\x00\x83\xf8\x05",10)
        && !std::memcmp(image+0x49d3b8,"\x48\x63\x15\xa1\x0a\xe1\x01\x39\x15\x77\x1a\xbc\x00",13)
        && !std::memcmp(image+0xdf63e0,"SND_Stop_All_VO",16)
        && !std::memcmp(image+0x75c625,"\x48\x8d\x0d\x44\xe6\x4e\x02\xff\x15\x56\xbe\x5e\x00",13)
        && !std::memcmp(image+0x75c637,"\x48\x8d\x1d\x92\xd3\xb8\x01\x48\x8d\x05\x0b\xd6\xb8\x01",14)
        && !std::memcmp(image+0x843730,"\x40\x55\x41\x54\x41\x57\x48\x8d\x6c\x24\xb9\x48\x81",13)
        && !std::memcmp(image+0x844800,"\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x50\x4c\x63\x1d",13)
        && !std::memcmp(image+0xbc1b80,"\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10\x48\x89\x74",13)
        && !std::memcmp(image+0xbbf920,"\x41\x54\x41\x56\x41\x57\x48\x83\xec\x40\x48\xc7\x44",13)
        && !std::memcmp(image+0x5ef1b0,"\x48\x8b\xc4\x57\x41\x54\x41\x55\x41\x56\x41\x57\x48",13)
        && !std::memcmp(image+0x75c610,"\x48\x89\x5c\x24\x18\x48\x89\x6c\x24\x20\x56\x48\x83",13)
        && !std::memcmp(image+0x5f14b0,"\x48\x83\xec\x58\x48\x8b\x05\x4d\x8d\xa6\x00\x48\x33",13)
        && !std::memcmp(image+0x756ee0,"\x40\x53\x48\x83\xec\x50\x48\x8b\x05\x1b\x33\x90\x00",13)
        && !std::memcmp(image+0x5ef1e7,"\x44\x8b\x05\xfa\xd5\xa7\x04\x48\x8d\x3d\x0b\x0e\xa1",13)
        && !std::memcmp(image+0x5ef212,"\x4a\x39\x84\xf7\x20\xca\x4d\x02\x74\x05\x4c\x8b\xf5",13)
        && !std::memcmp(image+0x5ef221,"\x4e\x8b\xb4\xf7\x38\xca\x4d\x02\x83\xea\x01\x0f\x84",13)
        && !std::memcmp(image+0x5ef2f1,"\x48\x8b\x1d\x50\x67\x9d\x04\x48\x85\xdb\x74\x09\x48",13)
        && !std::memcmp(image+0x5ef392,"\x4d\x8d\xbe\x90\x01\x00\x00\x49\x8b\x37\x49\x3b\xf7",13)
        && !std::memcmp(image+0x5ef3b6,"\x44\x39\x6f\x18\x75\x7e\x44\x39\x67\x1c\x75\x78\x48",13);
}
inline bool install(Byte* image) {
    if(!compatible(image)) return false;
    game=image;
    seek=reinterpret_cast<Seek>(image+0xbc1b80);
    lookup=reinterpret_cast<Lookup>(image+0x844800);
    struct Site { size_t at;void* hook;void** original; };
    Site sites[]={
        {0xbbf920,&onPost,reinterpret_cast<void**>(&post)},
        {0x5ef1b0,&onCallback,reinterpret_cast<void**>(&finish)},
        {0x75c610,&onRegister,reinterpret_cast<void**>(&registerFn)},
        {0x5f14b0,&onClock,reinterpret_cast<void**>(&clockFn)},
        {0x843730,&parse,reinterpret_cast<void**>(&parseFn)},
        {0x756ee0,&reset,reinterpret_cast<void**>(&resetFn)},
        {0x49d370,&tick,reinterpret_cast<void**>(&tickFn)}
    };
    int created=0;
    for(auto& s:sites) {
        if(MH_CreateHook(image+s.at,s.hook,s.original)!=MH_OK) break;
        ++created;
        if(MH_QueueEnableHook(image+s.at)!=MH_OK) break;
        if(created==7 && MH_ApplyQueued()==MH_OK) return true;
    }
    while(created) MH_RemoveHook(image+sites[--created].at);
    return false;
}
}

