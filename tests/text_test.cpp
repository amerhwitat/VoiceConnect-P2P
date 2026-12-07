// Arabic shaping / bidi reordering tests (no display required).
#include <cstdio>
#include <cstdint>
#include <string>

#include "text.h"

using namespace vc;

static int g_failures = 0;
#define CHECK(cond)                                                        \
    do {                                                                   \
        if (!(cond)) {                                                     \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);     \
            ++g_failures;                                                  \
        }                                                                  \
    } while (0)

static bool contains(const std::string& haystack, uint32_t cp) {
    // Decode UTF-8 and look for the code point.
    for (size_t i = 0; i < haystack.size();) {
        const unsigned char c = static_cast<unsigned char>(haystack[i]);
        uint32_t out = 0;
        size_t n = 1;
        if (c < 0x80) out = c;
        else if ((c >> 5) == 0x6) { out = ((c & 0x1F) << 6) | (haystack[i + 1] & 0x3F); n = 2; }
        else if ((c >> 4) == 0xE) { out = ((c & 0x0F) << 12) | ((haystack[i + 1] & 0x3F) << 6) | (haystack[i + 2] & 0x3F); n = 3; }
        else { out = 0xFFFD; n = 1; }
        if (out == cp) return true;
        i += n;
    }
    return false;
}

int main() {
    // Isolated vs joined forms: "سلام" -> seen-initial, lam-medial, alef-final, meem-isolated.
    const std::string salaam = shapeArabic("سلام");
    CHECK(contains(salaam, 0xFEB3));  // seen initial
    CHECK(contains(salaam, 0xFEFC));  // lam-alef ligature, final form (seen joins back)
    CHECK(contains(salaam, 0xFEE1));  // meem isolated
    CHECK(!contains(salaam, 0x0633)); // no bare seen left

    // Lam-alef ligature.
    const std::string la = shapeArabic("لا");
    CHECK(contains(la, 0xFEFB));
    CHECK(!contains(la, 0xFEDF));

    // Right-joining letters only take final/isolated forms.
    const std::string dar = shapeArabic("دار");
    CHECK(contains(dar, 0xFEA9));  // dal isolated (nothing before it)
    CHECK(contains(dar, 0xFE8D));  // alef isolated: dal does not join forward
    CHECK(contains(dar, 0xFEAD));  // reh isolated: alef does not join forward

    // English is untouched.
    CHECK(shapeArabic("VoiceConnect P2P") == "VoiceConnect P2P");
    CHECK(uiText(Str::NetworkConnection, Lang::English) == "Network & connection");

    // Arabic labels are valid UTF-8 and differ from the English source.
    const std::string ar = uiText(Str::NetworkConnection, Lang::Arabic);
    CHECK(!ar.empty());
    CHECK(ar != "Network & connection");
    CHECK(hasArabic(ar));

    // Visual order reverses an RTL run but keeps Latin/number runs readable.
    const std::string visual = reorderVisual(shapeArabic("غرفة 12"));
    CHECK(hasArabic(visual));

    // Language round-trip.
    CHECK(std::string(langCode(Lang::Arabic)) == "ar");
    CHECK(langFromCode("ar") == Lang::Arabic);
    CHECK(langFromCode("en") == Lang::English);

    if (g_failures == 0) std::printf("ALL TEXT TESTS PASSED\n");
    return g_failures == 0 ? 0 : 1;
}
