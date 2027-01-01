#include <catch2/catch_test_macros.hpp>

#include <string>

#include "utils/LatinGlyphs.h"

namespace {
// base letters, each followed by its mark; '#' = no glyph
std::string Glyphs(const std::string& text) {
    std::string res;
    ForEachLatinGlyph(text, [&res](const LatinGlyph& g) {
        res += g.base == 0 ? '#' : g.base;
        if (g.mark != 0) {
            res += g.mark;
        }
    });
    return res;
}
}

TEST_CASE("LatinGlyphs leaves ASCII alone", "[fonts]") {
    std::string ascii;
    for (char c = 1; c < 127; c++) {
        ascii += c;
    }
    CHECK(Glyphs(ascii) == ascii);
    CHECK(Glyphs("").empty());
}

TEST_CASE("LatinGlyphs splits accented letters into letter and mark", "[fonts]") {
    CHECK(Glyphs("àâäéèêë") == "a`a^a\"e'e`e^e\"");
    CHECK(Glyphs("îïôöùûüÿç") == "i^i\"o^o\"u`u^u\"y\"c,");
    CHECK(Glyphs("ÀÂÉÈÊÎÔÙÛÇŸ") == "A`A^E'E`E^I^O^U`U^C,Y\"");
    CHECK(Glyphs("ñãåßÑÕÅøØ") == "n~a~aossN~O~AooO");
    CHECK(Glyphs("Toréador") == "Tore'ador");
    CHECK(Glyphs("e\u0301c\u0327") == "e'c,"); // decomposed, as macOS writes them
}

TEST_CASE("LatinGlyphs writes ligatures and typographic signs in ASCII", "[fonts]") {
    CHECK(Glyphs("œil Œuvre æ Æ") == "oeil OEuvre ae AE");
    CHECK(Glyphs("l’été…") == "l'e'te'...");
    CHECK(Glyphs("«\u00A0oui\u202F»") == "<< oui >>");
    CHECK(Glyphs("“a” – ‘b’") == "\"a\" - 'b'");
}

TEST_CASE("LatinGlyphs counts an unknown character once", "[fonts]") {
    CHECK(Glyphs("a🎄b") == "a#b");
    CHECK(Glyphs("ж") == "#");
    CHECK(Glyphs("Tor\xC3") == "Tor"); // cut in the middle of a letter
    CHECK(Glyphs("a\xE2\x80") == "a");
    CHECK(Glyphs("a\x80z") == "a#z");
}
