#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/pause_language.h"
#include <cassert>
#include <cstdio>
#include <vector>
int main(int argc,char** argv) {
    assert(argc==2);
    FILE* f=fopen(argv[1],"rb");
    assert(f);
    static_assert(sizeof(void*)==8);
    std::vector<unsigned char> proto(128);
    std::vector<uint32_t> code(138);
    // line range, parameter/vararg/stack bytes, code length, instructions
    assert(!fseek(f,0x2bc97f4-81*4-15,SEEK_SET));
    assert(fread(proto.data()+0x68,1,8,f)==8);
    fseek(f,3,SEEK_CUR);
    assert(fread(proto.data()+0x58,1,4,f)==4);
    assert(fread(code.data(),4,138,f)==138);
    fclose(f);
    auto data=code.data();
    memcpy(proto.data()+0x18,&data,sizeof data);
    auto original=code;
    code[75]^=1;
    assert(!PauseLanguage::enable(proto.data()));
    code[75]^=1;
    assert(PauseLanguage::enable(proto.data()));
    assert(!PauseLanguage::enable(proto.data()));
    original[81]=(original[81]&~(511u<<14)) | (262u<<14);
    assert(code==original);
    puts("Pause menu verified against r_ui.wad. Only Language.ShowInGame changed.");
}
