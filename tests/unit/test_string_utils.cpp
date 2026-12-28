#include <catch2/catch_test_macros.hpp>

#include "utils/string_utils.h"

TEST_CASE("hex helpers", "[string_utils]") {
    CHECK(isHexChar('0'));
    CHECK(isHexChar('f'));
    CHECK(isHexChar('F'));
    CHECK_FALSE(isHexChar('g'));
    CHECK(HexToChar('a') == 10);
    CHECK(HexToChar('F') == 15);
    CHECK((unsigned char)HexToChar('f', 'f') == 0xFF);
    CHECK(HexToChar('1', '0') == 16);
}

TEST_CASE("counting", "[string_utils]") {
    CHECK(CountChar("a,b,,c", ',') == 3);
    CHECK(CountChar("", ',') == 0);
    CHECK(CountStrings("ab", "ababab") == 3);
    CHECK(CountStrings("aa", "aaaa") == 2);
    CHECK(CountStrings("x", "abc") == 0);
}

TEST_CASE("searching", "[string_utils]") {
    CHECK(Contains("hello", "ell"));
    CHECK_FALSE(Contains("hello", "z"));
    CHECK(ContainsBetweenCommas("a,bb,c", "bb"));
    CHECK_FALSE(ContainsBetweenCommas("a,bb,c", "b"));
    CHECK(StartsWith("hello", "he"));
    CHECK_FALSE(StartsWith("he", "hello"));
    CHECK(hasAlpha("12a3"));
    CHECK_FALSE(hasAlpha("123"));
}

TEST_CASE("slicing and padding", "[string_utils]") {
    CHECK(PadLeft("7", '0', 3) == "007");
    CHECK(PadLeft("1234", '0', 3) == "1234");
    CHECK(StripAllBut("a1b2c3", "123") == "123");
    CHECK(AfterFirst("key=value=x", '=') == "value=x");
    CHECK(AfterFirst("novalue", '=') == "");
}

TEST_CASE("GenerateGuid yields RFC 4122 v4 UUIDs", "[string_utils]") {
    auto g = GenerateGuid();
    REQUIRE(g.size() == 36);
    CHECK(g[8] == '-');
    CHECK(g[13] == '-');
    CHECK(g[18] == '-');
    CHECK(g[23] == '-');
    CHECK(g[14] == '4');
    CHECK(std::string("89ab").find(g[19]) != std::string::npos);
    CHECK(GenerateGuid() != g);
}

TEST_CASE("UTF-8 code points and letters", "[string_utils]") {
    CHECK(UTF8CodePointAt("A", 0) == 'A');
    CHECK(UTF8CodePointAt("\xE2\x82\xAC", 0) == 0x20AC);
    CHECK(UTF8CodePointAt("\xF0\x9F\x98\x80", 0) == 0x1F600);
    CHECK(UTF8CodePointAt("\xE2\x82", 0) == 0xE2);

    auto letter = [](const std::string& s) {
        size_t cps = 0;
        size_t len = UTF8LetterLength(s, 0, &cps);
        return std::make_pair(len, cps);
    };
    const std::string thumbsMedium = "\xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD";              // U+1F44D U+1F3FD
    const std::string flagUS = "\xF0\x9F\x87\xBA\xF0\x9F\x87\xB8";                    // U+1F1FA U+1F1F8
    const std::string flagGB = "\xF0\x9F\x87\xAC\xF0\x9F\x87\xA7";                    // U+1F1EC U+1F1E7
    const std::string technologist = "\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x92\xBB"; // U+1F469 ZWJ U+1F4BB
    const std::string redHeart = "\xE2\x9D\xA4\xEF\xB8\x8F";                          // U+2764 U+FE0F
    const std::string keycapOne = "1\xEF\xB8\x8F\xE2\x83\xA3";                        // 1 U+FE0F U+20E3
    const std::string eAcute = "E\xCC\x81";                                           // E U+0301
    const std::string scotland = "\xF0\x9F\x8F\xB4\xF3\xA0\x81\xA7\xF3\xA0\x81\xA2\xF3\xA0\x81\xB3\xF3\xA0\x81\xA3\xF3\xA0\x81\xB4\xF3\xA0\x81\xBF";

    CHECK(letter("AB") == std::make_pair(size_t(1), size_t(1)));
    CHECK(letter("\xC3\x91x") == std::make_pair(size_t(2), size_t(1)));
    CHECK(letter(eAcute + "x") == std::make_pair(size_t(3), size_t(2)));
    CHECK(letter(thumbsMedium + "!") == std::make_pair(size_t(8), size_t(2)));
    CHECK(letter(flagUS + flagGB) == std::make_pair(size_t(8), size_t(2)));
    CHECK(letter(technologist + " ") == std::make_pair(size_t(11), size_t(3)));
    CHECK(letter(redHeart + "x") == std::make_pair(size_t(6), size_t(2)));
    CHECK(letter(keycapOne) == std::make_pair(size_t(7), size_t(3)));
    CHECK(letter(scotland + "A") == std::make_pair(size_t(28), size_t(7)));
    // a ZWJ stays with the letter before it, but only joins a following pictograph
    CHECK(letter("a\xE2\x80\x8D" "b") == std::make_pair(size_t(4), size_t(2)));
    // a lone flag half, invalid and cut-off bytes are one letter each
    CHECK(letter("\xF0\x9F\x87\xBA" "A") == std::make_pair(size_t(4), size_t(1)));
    CHECK(letter("\xFF" "A") == std::make_pair(size_t(1), size_t(1)));
    CHECK(letter("\xE2\x82") == std::make_pair(size_t(1), size_t(1)));
}
