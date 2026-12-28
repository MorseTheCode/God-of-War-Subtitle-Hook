#pragma once
#include <windows.h>
#include <cstring>
#include <cstdint>

// The native registration routine has already stripped SND_. Keep its
// strncmp convention: zero proceeds to the normal subtitle table lookup.
// Missing entries never consume an active subtitle slot.
inline int CompareSubtitleEvent(const char* name) noexcept {
    if (!name) return 1;
    return std::strncmp(name, "vo_", 3) && std::strncmp(name, "CINE_", 5);
}

inline bool InstallCinematicSubtitles(unsigned char* image) {
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(image);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->OptionalHeader.SizeOfImage < 0xe0fff8) return false;

    constexpr unsigned char parser[] = {
        0x48,0x85,0xd2,0x0f,0x84,0x28,0xfe,0xff,0xff,0x41,0xb8,0x40,0,0,0};
    constexpr unsigned char lookup[] = {0x48,0x83,0xec,0x08,0x48,0x89,0x5c,0x24,0x10};
    constexpr unsigned char gate[] = {
        0x41,0xb8,3,0,0,0, 0x48,0x8d,0x15,0x58,0x39,0x6b,0,
        0x48,0x8b,0xcd, 0xff,0x15,0x9b,0xc8,0x5e,0,
        0x85,0xc0,0x0f,0x85,0x9e,0,0,0,0x8d,0x50,0xff};
    auto* site = image + 0x75c68f;
    if (std::memcmp(site, gate, sizeof gate) ||
        std::memcmp(image + 0xe0fff4, "vo_", 4) ||
        std::memcmp(image + 0x843ec0, parser, sizeof parser) ||
        std::memcmp(image + 0x754b40, lookup, sizeof lookup) ||
        std::memcmp(image + 0x7546d5, "\x75\x1c", 2)) return false;

    // Replace only the argument setup and strncmp call. RBP holds the
    // event name. Reuse the original call site's x64 shadow space and
    // leave its test eax,eax, branch, playback handle and cleanup intact.
    unsigned char call[22] = {0x48,0x8b,0xcd,0x48,0xb8};
    const auto target = reinterpret_cast<uintptr_t>(&CompareSubtitleEvent);
    std::memcpy(call + 5, &target, sizeof target);
    call[13] = 0xff;
    call[14] = 0xd0;
    std::memset(call + 15, 0x90, sizeof call - 15);
    DWORD prior;
    if (!VirtualProtect(site, sizeof call, PAGE_EXECUTE_READWRITE, &prior)) return false;
    std::memcpy(site, call, sizeof call);
    FlushInstructionCache(GetCurrentProcess(), site, sizeof call);
    DWORD unused;
    VirtualProtect(site, sizeof call, prior, &unused);
    return true;
}
