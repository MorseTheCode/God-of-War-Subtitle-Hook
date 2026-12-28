#include "../src/voice_resume.h"
#include <cstdio>
#include <initializer_list>
inline void testResume(unsigned char* image) {
    using namespace VoiceResume;
    assert(compatible(image));
    image[0xbc1b80]^=1;
    assert(!compatible(image));
    image[0xbc1b80]^=1;
    // Exercise the detours on a private PE mapping. Never call game code.
    auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(image);
    auto nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(image+dos->e_lfanew);
    auto length=nt->OptionalHeader.SizeOfImage;
    auto mapping=static_cast<Byte*>(VirtualAlloc(nullptr,length,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    assert(mapping);
    memcpy(mapping,image,length);
    DWORD prior;
    assert(VirtualProtect(mapping,length,PAGE_EXECUTE_READ,&prior));
    assert(MH_Initialize()==MH_OK);
    assert(install(mapping));
    assert(mapping[0x49d370]==0xe9 && mapping[0x843730]==0xe9);
    assert(MH_Uninitialize()==MH_OK);
    VirtualFree(mapping,0,MEM_RELEASE);
    game=image;
    CRITICAL_SECTION audio;
    auto subs=reinterpret_cast<CRITICAL_SECTION*>(image+0x2c4ac70);
    InitializeCriticalSection(subs); InitializeCriticalSection(&audio);
    auto put=[](void* ptr,auto data){std::memcpy(ptr,&data,sizeof data);};
    put(image+0x4fc5a48,&audio);
    alignas(8) Byte owner[512]{},handle[64]{},other[64]{};
    Object cookie=(1ull<<59)+71;
    put(image+0x506c7e8,1);
    put(image+0x24dca20,cookie);put(image+0x24dca38,owner);
    put(owner+0x190,handle);put(handle,other);put(other,owner+0x190);
    put(handle+0x18,111);put(handle+0x1c,201);
    put(other+0x18,112);put(other+0x1c,202);
    static Id id=200;
    static bool fail=false;
    static int ends=0,seeks=0;
    static int scenePosts=0,linePosts=0;
    finish=[](Id,Info*){++ends;};
    post=[](Id event,Object,Id,Callback,Object,void*,Id)->Id{
        if(fail) return 0;
        if(event==111) ++scenePosts;
        if(event==112) ++linePosts;
        return ++id;
    };
    seek=[](Id event,Object obj,int ms,bool snap,Id playing){
        assert(!snap && obj==900 && playing==id);
        assert(ms==(event==111?115600:2500));++seeks;return 1;
    };
    clockFn=[](void* h){return read<Id>(static_cast<Byte*>(h)+28)==201?115600.f:2500.f;};
    registerFn=[](const char*,void*){};
    lookup=[](const char* n,int){return !strcmp(n,"vo_scene")?0:3;};
    tickFn=[](void*){};
    auto cb=reinterpret_cast<Callback>(game+0x5ef1b0);
    onPost(111,900,0x10000d,cb,cookie,nullptr,0);
    onRegister("SND_vo_scene",handle);
    onPost(112,900,0x100005,cb,cookie,nullptr,0);
    onRegister("vo_line",other);
    Cue lines[]={{1,2,500,700,0},{1,2,1000,10000,1},{1,2,115500,118300,2},{1,3,0,3000,3}};
    put(image+0x2ccbc40,lines);put(image+0x2ccbc54,4);
    auto slots=reinterpret_cast<Slot*>(image+0x22e99d0);
    assert(cursor(lines,4,-1,0)==-1 && cursor(lines,4,0,700)==1);
    rebind();
    assert(slots[0].index==2 && slots[1].index==3);
    memset(slots,0,sizeof(Slot)*8);
    refresh=true;
    put(game+0x12fbae4,0);put(game+0x105ee3c,7);put(game+0x22ade60,7);
    tick(nullptr);assert(slots[0].index==2 && slots[0].handle==handle);
    // Rebuilding captions alone must never re-post either audio.
    for(int i=0;i<20;++i){refresh=true;tick(nullptr);}
    assert(scenePosts==1 && linePosts==1);
    put(game+0x22ade60,17);
    onPost(3543262025u,0,0,nullptr,0,nullptr,0);
    tick(nullptr);
    Info a{cookie,900,201,111},b{cookie,900,202,112};
    onCallback(1,&a);onCallback(1,&b);
    assert(!ends && onClock(handle)==115600);
    put(game+0x12fbae4,4);tick(nullptr);assert(!seeks);
    put(game+0x12fbae4,0);put(game+0x105ee3c,17);
    tick(nullptr);assert(!seeks);
    // Cycle the selected dub while still in the pause menu.
    for(int lang : {3,7,17}) {
        put(game+0x22ade60,lang);tick(nullptr);
        put(game+0x105ee3c,lang);tick(nullptr);
        assert(scenePosts==1 && linePosts==1);
    }
    onPost(3350876069u,0,0,nullptr,0,nullptr,0);
    tick(nullptr);tick(nullptr);assert(seeks==2 && !ends);
    for(int i=0;i<300;++i) tick(nullptr);
    assert(scenePosts==2 && linePosts==2);
    a.playing=read<Id>(handle+28);b.playing=read<Id>(other+28);
    assert(a.playing!=201 && b.playing!=202);
    onCallback(1,&a);assert(ends==1 && !find(a.playing));
    // If the original is still playing, a switch must not layer a new copy.
    arm();resume();assert(linePosts==2 && scenePosts==2);
    fail=true;arm();onCallback(1,&b);resume();
    assert(ends==2 && !find(b.playing));
    DeleteCriticalSection(subs);DeleteCriticalSection(&audio);
    puts("Resume, overlapping voices, deferred completion, native signatures and caption reload passed.");
}
