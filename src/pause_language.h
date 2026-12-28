#pragma once
#include <cstdint>
#include <cstring>
#include <windows.h>
#include "MinHook.h"

namespace PauseLanguage {
using Byte = unsigned char;
using Loader = void (*)(void*, Byte*);
inline Loader loadOriginal = nullptr;

template<class T> T read(const Byte* p) {
    T v;
    std::memcpy(&v, p, sizeof v);
    return v;
}
// GoW 2018 Lua 5.2 prototype layout, after LoadFunction has populated it.
inline bool enable(Byte* proto) {
    if (!proto || read<uint32_t>(proto+0x58)!=138 ||
        read<uint32_t>(proto+0x68)!=728 || read<uint32_t>(proto+0x6c)!=832)
        return false;
    auto code = read<uint32_t*>(proto+0x18);
    // Accessibility.ShowInGame=true, Language table, beginning of Credits.
    constexpr uint32_t pattern[] = {
        0x82c1824a,0x0001028b,0x8044c28a,0x0040c2c6,
        0x00c4c306,0x010082dd,0x8102c28a,0x000202e5,
        0x8202c28a,0x82c5028a,0x000102cb,0x804542ca
    };
    if (!code || std::memcmp(code+72,pattern,sizeof pattern)) return false;
    // SETTABLE R10 K5 K6 (ShowInGame = true), instead of K20 (false).
    code[81]=0x82c1828a;
    return true;
}
inline void load(void* state, Byte* proto) {
    loadOriginal(state,proto);
    if (enable(proto)) OutputDebugStringA("SubtitleHook: enabled pause language settings.\n");
}
inline bool compatible(const Byte* image) {
    // InstallCinematicSubtitles has already checked the PE and image size.
    return !std::memcmp(image+0xa09400,"\x48\x89\x6c\x24\x20\x56\x57\x41\x54\x41\x56\x41\x57\x48\x83\xec\x20\x48\x8b\xea",20)
        && !std::memcmp(image+0xa09638,"\x48\x89\x45\x18\x48\x8b\xd0\x89\x7d\x58",10)
        && !std::memcmp(image+0xa0a0fd,"\xe8\xfe\xf2\xff\xff",5);
}
inline bool install(Byte* image) {
    if (!compatible(image)) return false;
    auto target=image+0xa09400;
    if (MH_CreateHook(target, &load, reinterpret_cast<void**>(&loadOriginal))!=MH_OK) return false;
    return MH_EnableHook(target)==MH_OK;
}
}
