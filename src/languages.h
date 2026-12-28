#pragma once
#include <atomic>
#include <cstring>
#include <string>

struct Language {
    const char* code;
    const char* names[5];
};
inline constexpr Language languages[] = {
#include "speaker_names.inc"
};
inline const Language* FindLanguage(const std::string& code) {
    for (const auto& language : languages)
        if (code == language.code) return &language;
    if (code == "es-es") return FindLanguage("es");
    if (code == "es-mx") return FindLanguage("es-la");
    return nullptr;
}

// Names have static lifetimes even across concurrent WAD loads.
inline std::atomic<const Language*> CurrentLanguage{FindLanguage("en")};

inline void CheckWadLanguage(const std::string& filename) {
    auto pos = filename.find_last_of("/\\");
    auto name = filename.substr(pos == std::string::npos ? 0 : pos+1);
    for (char& ch : name) if (ch >= 'A' && ch <= 'Z') ch += 'a'-'A';
    if (name.size() < 13 || name.compare(0,7,"r_lang_") ||
        name.compare(name.size()-4,4,".wad")) return;
    if (auto language = FindLanguage(name.substr(7,name.size()-11)))
        CurrentLanguage.store(language);
}
inline constexpr const char* identifiers[] = {"DARKELFKING","TROLL","OGRE","SNAKE","SERPENT"};
