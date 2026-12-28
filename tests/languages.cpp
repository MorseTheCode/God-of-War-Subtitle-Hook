#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/languages.h"
#include <cassert>
#include <iostream>
int main() {
    static_assert(sizeof(languages)/sizeof(Language)==20);
    for (const auto& lang : languages) {
        CheckWadLanguage(std::string("D:\\Game\\R_LANG_")+lang.code+".WAD");
        assert(CurrentLanguage.load()==&lang);
        for(auto name : lang.names) assert(name && *name);
        std::cout<<lang.code<<" "<<lang.names[0]<<" "<<lang.names[4]<<"\n";
        CheckWadLanguage("r_lang_en.wad.bak");
        assert(CurrentLanguage.load()==&lang);
    }
    CheckWadLanguage("r_lang_es-mx.wad");
    assert(CurrentLanguage.load()==FindLanguage("es-la"));
    CheckWadLanguage("r_lang_es-es.wad");
    assert(CurrentLanguage.load()==FindLanguage("es"));
    CheckWadLanguage("r_lang_en.wad");
    assert(CurrentLanguage.load()==FindLanguage("en"));
}
