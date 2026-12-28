#include <windows.h>
#include <string>
#include "MinHook.h"
#include "cinematic_subtitles.h"

#include "languages.h"
#include "pause_language.h"
#include "voice_resume.h"

uint32_t CalculateGowHash(const std::string& str) {
    uint32_t hash = 0;
    for (char ch : str) {
        uint32_t c = (ch - 0x20) & 0xff;
        if ((uint8_t)(ch + 0x9f) > 0x19) {
            c = (uint8_t)ch;
        }
        hash = (c + hash) * 0x401;
        hash ^= hash >> 6;
    }
    return hash;
}

uint32_t speakerHashes[5];

// Hook for Speaker Name Lookup
typedef const char* (*GetSpeakerName_t)(uint32_t hash);
GetSpeakerName_t original_GetSpeakerName = nullptr;

const char* hooked_GetSpeakerName(uint32_t hash) {
    for (int i=0; i<5; ++i)
        if (hash==speakerHashes[i]) return CurrentLanguage.load()->names[i];
    return original_GetSpeakerName(hash);
}

extern "C" __declspec(dllexport) bool CheckCustomSpeaker(const char* identifier) {
    if (!identifier) return false;
    for (auto id : identifiers) if (std::strcmp(id,identifier)==0) return true;
    return false;
}

// Memory for assembly trampoline
void* TrampolineMemory = nullptr;

extern "C" void AsmTrampoline();
extern "C" __declspec(dllexport) uint64_t TrampolineReturnNormal = 0;
extern "C" __declspec(dllexport) uint64_t TrampolineReturnCustom = 0;
extern "C" __declspec(dllexport) uint64_t TrampolineReturnJZ = 0;

// =========================================================================
// CREATEFILE HOOKS (LANGUAGE DETECTION)
// =========================================================================

typedef HANDLE(WINAPI* CreateFileW_t)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
CreateFileW_t original_CreateFileW = nullptr;

typedef HANDLE(WINAPI* CreateFileA_t)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
CreateFileA_t original_CreateFileA = nullptr;

HANDLE WINAPI hooked_CreateFileW(LPCWSTR lpFileName, DWORD dwDesiredAccess, DWORD dwShareMode, LPSECURITY_ATTRIBUTES lpSecurityAttributes, DWORD dwCreationDisposition, DWORD dwFlagsAndAttributes, HANDLE hTemplateFile) {
    if (lpFileName) {
        std::wstring ws(lpFileName);
        ws.erase(0,ws.find_last_of(L"/\\")+1);
        std::string s;
        for (auto ch : ws) s += ch < 128 ? static_cast<char>(ch) : '?';
        CheckWadLanguage(s);
    }
    return original_CreateFileW(lpFileName, dwDesiredAccess, dwShareMode, lpSecurityAttributes, dwCreationDisposition, dwFlagsAndAttributes, hTemplateFile);
}

HANDLE WINAPI hooked_CreateFileA(LPCSTR lpFileName, DWORD dwDesiredAccess, DWORD dwShareMode, LPSECURITY_ATTRIBUTES lpSecurityAttributes, DWORD dwCreationDisposition, DWORD dwFlagsAndAttributes, HANDLE hTemplateFile) {
    if (lpFileName) {
        std::string s(lpFileName);
        CheckWadLanguage(s);
    }
    return original_CreateFileA(lpFileName, dwDesiredAccess, dwShareMode, lpSecurityAttributes, dwCreationDisposition, dwFlagsAndAttributes, hTemplateFile);
}

// =========================================================================
// INITIALIZATION
// =========================================================================

void InitializeHook() {
    uint64_t baseAddress = (uint64_t)GetModuleHandleA(NULL);
    uint64_t ParserPatch_Addr = baseAddress + 0x843ec0;
    
    TrampolineReturnNormal = baseAddress + 0x843ecf;
    TrampolineReturnCustom = baseAddress + 0x843cf5;
    TrampolineReturnJZ = baseAddress + 0x843cf1;

    // Check all version-specific sites before making any changes.
    if (!InstallCinematicSubtitles(reinterpret_cast<unsigned char*>(baseAddress))) {
        OutputDebugStringA("SubtitleHook: incompatible game build or inaccessible subtitle code.\n");
        return;
    }

    // 1. Initialize Default Hashes
    for (int i=0; i<5; ++i) speakerHashes[i]=CalculateGowHash(identifiers[i]);

    // 2. Initialize MinHook
    MH_Initialize();
    if (!PauseLanguage::install(reinterpret_cast<unsigned char*>(baseAddress)))
        OutputDebugStringA("SubtitleHook: pause language menu unavailable.\n");

    if (!VoiceResume::install(reinterpret_cast<unsigned char*>(baseAddress)))
        OutputDebugStringA("SubtitleHook: voice continuity unavailable.\n");

    // 3. Hook the Speaker Lookup function
    void* lookupFunc = (void*)(baseAddress + 0x754b40);
    MH_CreateHook(lookupFunc, &hooked_GetSpeakerName, (reinterpret_cast<void**>(&original_GetSpeakerName)));
    MH_EnableHook(lookupFunc);

    // 4. Hook CreateFileA and CreateFileW for language detection
    MH_CreateHook(&CreateFileW, &hooked_CreateFileW, (reinterpret_cast<void**>(&original_CreateFileW)));
    MH_EnableHook(&CreateFileW);

    MH_CreateHook(&CreateFileA, &hooked_CreateFileA, (reinterpret_cast<void**>(&original_CreateFileA)));
    MH_EnableHook(&CreateFileA);

    // Apply the JMP patch at ParserPatch_Addr (14-byte absolute jump)
    DWORD oldProtect;
    VirtualProtect((LPVOID)ParserPatch_Addr, 15, PAGE_EXECUTE_READWRITE, &oldProtect);
    uint8_t* patch = (uint8_t*)ParserPatch_Addr;
    
    // Absolute jump: FF 25 00 00 00 00 [8 byte address]
    patch[0] = 0xFF; 
    patch[1] = 0x25; 
    *(uint32_t*)(patch + 2) = 0; // 00 00 00 00
    *(uint64_t*)(patch + 6) = (uint64_t)AsmTrampoline;
    
    // NOP the remaining 1 byte
    patch[14] = 0x90;
    
    VirtualProtect((LPVOID)ParserPatch_Addr, 15, oldProtect, &oldProtect);

    // DISABLE SUBTITLE SPEAKER CACHE
    // Target address: 0x1407546d5
    uint64_t CachePatch_Addr = baseAddress + 0x7546d5;
    VirtualProtect((LPVOID)CachePatch_Addr, 2, PAGE_EXECUTE_READWRITE, &oldProtect);
    uint8_t* cachePatch = (uint8_t*)CachePatch_Addr;
    
    // NOP the JNZ instruction (2 bytes)
    cachePatch[0] = 0x90; // NOP
    cachePatch[1] = 0x90; // NOP
    
    VirtualProtect((LPVOID)CachePatch_Addr, 2, oldProtect, &oldProtect);
    FlushInstructionCache(GetCurrentProcess(), patch, 15);
    FlushInstructionCache(GetCurrentProcess(), cachePatch, 2);
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        InitializeHook();
    }
    return TRUE;
}
