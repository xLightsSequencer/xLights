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

TEST_CASE("UrlForLog hides user names and passwords", "[string_utils]") {
    struct Row {
        std::string url, logged;
    };
    const Row rows[] = {
        { "http://me:SECRET@host/f?x=1", "http://***@host/f?x=1" },
        { "http://me:SECRET@host:8080", "http://***@host:8080" },
        { "http://me@host/f", "http://***@host/f" },
        { "http://me:SEC%23RET@[fe80::1]:80/f", "http://***@[fe80::1]:80/f" },
        { "me:SECRET@192.168.1.50", "***@192.168.1.50" },
        // the characters that end the host must be escaped in a password
        { "http://me:SEC@RET@host/f", "http://***@host/f" },
        { "http://me:SEC#RET@host/f", "http://***@host/f" },
        { "http://me:SEC/RET@host/f", "http://***@host/f" },
        { "http://me:SEC?RET@host/f", "http://***@host/f" },
        { "http://me:/SECRET@host/f", "http://***@host/f" },
        { "http://me:1234#RET@host/f", "http://***@host/f" },
        { "http://me:99999/RET@host/f", "http://***@host/f" },
        { "me:SEC/RET@host/f", "***@host/f" },
        // odd ways to write an address that curl accepts
        { "me:SECRET@host/f?u=http://x/", "***@host/f?u=http://x/" },
        { "http:/me:SECRET@host/f", "http:/***@host/f" },
        { "http:///me:SECRET@host/f", "http:///***@host/f" },
        // a controller behind an FPP proxy
        { "http://10.0.0.1/proxy/me:SECRET@10.0.0.2/f", "http://10.0.0.1/proxy/***@10.0.0.2/f" },
        { "http://10.0.0.1/proxy/me:SEC/RET@10.0.0.2/f", "http://10.0.0.1/proxy/***@10.0.0.2/f" },
        // a password hides an @ further on, rather than the other way round
        { "http://me:SECRET@host/a@b", "http://***@b" },
    };
    for (const auto& r : rows) {
        CHECK(UrlForLog(r.url) == r.logged);
        const std::string quiet = UrlForLog(r.url, true);
        CAPTURE(r.url, quiet);
        CHECK_FALSE(Contains(quiet, "SEC"));
        CHECK_FALSE(Contains(quiet, "RET"));
    }
}

TEST_CASE("UrlForLog leaves an address without a password as it is", "[string_utils]") {
    for (const std::string url : { "", "/", "host", "http:", "http://", "http:////", "192.168.1.50", "192.168.1.50:8080", "fe80::1", "/api/x@y", "http://host/p@q",
                                   "http://host:8080/p@q", "http://host/f?mail=a@b", "http://[fe80::1]/p@q", "http://[fe80::1]:8080/p@q",
                                   "http://host/f#a@b", "http://10.0.0.1/proxy/10.0.0.2:8080/p@q", "http://10.0.0.1/proxy/", "C:/shows/a@b.xsq" }) {
        CHECK(UrlForLog(url) == url);
    }
}

TEST_CASE("UrlForLog hides the query when asked to", "[string_utils]") {
    CHECK(UrlForLog("https://host/rest.php?user=a@b.c&password=SECRET", true) == "https://host/rest.php?***");
    CHECK(UrlForLog("https://host?password=SECRET", true) == "https://host?***");
    CHECK(UrlForLog("http://me:SECRET@host/f?password=SECRET", true) == "http://***@host/f?***");
    CHECK(UrlForLog("http://me:SECRET@host/f?mail=a@b&password=SECRET", true) == "http://***?***");
    CHECK(UrlForLog("http://10.0.0.1/proxy/10.0.0.2/f?password=SECRET", true) == "http://10.0.0.1/proxy/10.0.0.2/f?***");
    CHECK(UrlForLog("http://host/f", true) == "http://host/f");
}

TEST_CASE("TextForLog hides passwords in the addresses of a text", "[string_utils]") {
    CHECK(TextForLog("Could not connect to me:SECRET@192.168.1.50.") == "Could not connect to ***@192.168.1.50.");
    CHECK(TextForLog("ERROR - Not responding: timeout (GET http://me:SEC/RET@fpp/api/x). Nothing\n more") ==
          "ERROR - Not responding: timeout (GET http://***@fpp/api/x). Nothing\n more");
    for (const std::string text : { "", " ", "a  b\n\n", "Note: write to a@b.org at 10:30", "a@b:c", "Can't read C:\\shows\\my show.xsq" }) {
        CHECK(TextForLog(text) == text);
    }
}
