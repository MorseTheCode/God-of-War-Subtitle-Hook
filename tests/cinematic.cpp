#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/cinematic_subtitles.h"
#include <cassert>
#include "resume_cases.h"
#include "../src/voice_resume.h"
#include "../src/pause_language.h"
#include <cstdio>
#include <vector>
int main(int argc, char** argv) {
    assert(argc == 2);
    assert(!CompareSubtitleEvent("vo_lvl_cl01_s180_010_son_stem"));
    assert(!CompareSubtitleEvent("CINE_WorldSnakeIntro_SFX_Stem"));
    assert(!CompareSubtitleEvent("CINE_OgreIntro_Kratos_Foley_Stem"));
    assert(CompareSubtitleEvent("MX_CAL_world_serpent_intro"));
    assert(CompareSubtitleEvent("CINE") && CompareSubtitleEvent("") && CompareSubtitleEvent(nullptr));
    // Map file sections into a private buffer. Never run or edit the game.
    FILE* file = fopen(argv[1], "rb");
    assert(file);
    std::vector<unsigned char> buf(4096);
    assert(fread(buf.data(),1,4096,file)==4096);
    auto offset = reinterpret_cast<IMAGE_DOS_HEADER*>(buf.data())->e_lfanew;
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(buf.data()+offset);
    buf.resize(nt->OptionalHeader.SizeOfImage);
    nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(buf.data()+offset);
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (int i=0;i<nt->FileHeader.NumberOfSections;i++,sec++) {
        fseek(file,sec->PointerToRawData,SEEK_SET);
        assert(fread(buf.data()+sec->VirtualAddress,1,sec->SizeOfRawData,file)==sec->SizeOfRawData);
    }
    fclose(file);
    assert(PauseLanguage::compatible(buf.data()));
    buf[0xa09638]^=1;
    assert(!PauseLanguage::compatible(buf.data()));
    buf[0xa09638]^=1;
    buf[0x7546d5] ^= 1;
    assert(!InstallCinematicSubtitles(buf.data()));
    buf[0x7546d5] ^= 1;
    assert(InstallCinematicSubtitles(buf.data()));
    assert(!InstallCinematicSubtitles(buf.data()));
    puts("Event filters and installed game signatures passed.");
    testResume(buf.data());
}
