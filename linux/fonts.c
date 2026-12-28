// Letters the first font does not have. `ui` turns to one other font for those and asks for it by the name of DejaVu
// Sans, which knows no Chinese, Japanese or Korean. So when this person has a font that does, that name leads to it.
#include <fontconfig/fontconfig.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

// Before the window opens, which is when `ui` looks for its fonts.
void snom_fonts(void) {
    if (!FcInit()) return;
    FcPattern *want = FcPatternCreate();
    FcCharSet *letters = FcCharSetCreate();
    static const FcChar32 some[] = { 0x6771, 0x3042, 0xac00 }; // 東 あ 가
    for (int i = 0; i < 3; i++) FcCharSetAddChar(letters, some[i]);
    FcPatternAddCharSet(want, FC_CHARSET, letters);
    FcPatternAddString(want, FC_FAMILY, (const FcChar8 *)"sans-serif");
    FcConfigSubstitute(NULL, want, FcMatchPattern);
    FcDefaultSubstitute(want);
    FcResult r = FcResultNoMatch;
    FcPattern *got = FcFontMatch(NULL, want, &r);
    FcChar8 *name = NULL;
    FcCharSet *has = NULL;
    // Fontconfig always answers something, so it has to be looked at.
    bool good = got && FcPatternGetCharSet(got, FC_CHARSET, 0, &has) == FcResultMatch && FcCharSetHasChar(has, some[0])
        && FcPatternGetString(got, FC_FAMILY, 0, &name) == FcResultMatch && !strpbrk((const char *)name, "<>&");
    if (good) {
        char rule[1024];
        // Only when DejaVu Sans itself is asked for, not when it comes up as one of many for a general name.
        snprintf(rule, sizeof rule,
            "<?xml version=\"1.0\"?><!DOCTYPE fontconfig SYSTEM \"urn:fontconfig:fonts.dtd\"><fontconfig>"
            "<match target=\"pattern\"><test qual=\"first\" name=\"family\"><string>DejaVu Sans</string></test>"
            "<edit name=\"family\" mode=\"prepend\" binding=\"same\"><string>%s</string></edit><edit name=\"namelang\" mode=\"assign\"><string>snom</string></edit></match>"
            "<match target=\"font\"><test target=\"pattern\" name=\"namelang\"><string>snom</string></test>"
            "<edit name=\"family\" mode=\"append\"><string>DejaVu Sans</string></edit></match></fontconfig>", name);
        FcConfigParseAndLoadFromMemory(FcConfigGetCurrent(), (const FcChar8 *)rule, FcFalse);
    }
    if (got) FcPatternDestroy(got);
    FcCharSetDestroy(letters);
    FcPatternDestroy(want);
}
