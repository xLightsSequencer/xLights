#include <catch2/catch_test_macros.hpp>

#include "utils/string_utils.h"

#include <set>
#include <string>
#include <vector>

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

TEST_CASE("SplitKnownCommaList keeps names that contain commas", "[string_utils]") {
    std::set<std::string> const known{
        "Intro.xsq",
        "Song One, Part Two.xsq",
        "Three, Two, One.xsq",
        "Sub/Folder, With Comma/Song.xsq",
        "Finale.xsq",
    };
    auto const isKnown = [&known](const std::string& s) { return known.count(s) != 0; };
    using V = std::vector<std::string>;

    // The exact string older versions wrote: plain comma join, no escaping.
    CHECK(SplitKnownCommaList("Intro.xsq,Song One, Part Two.xsq,Finale.xsq", isKnown) ==
          V{ "Intro.xsq", "Song One, Part Two.xsq", "Finale.xsq" });
    // A comma name first, last, alone; several commas in one name; a comma in a folder.
    CHECK(SplitKnownCommaList("Song One, Part Two.xsq,Finale.xsq", isKnown) ==
          V{ "Song One, Part Two.xsq", "Finale.xsq" });
    CHECK(SplitKnownCommaList("Finale.xsq,Song One, Part Two.xsq", isKnown) ==
          V{ "Finale.xsq", "Song One, Part Two.xsq" });
    CHECK(SplitKnownCommaList("Song One, Part Two.xsq", isKnown) ==
          V{ "Song One, Part Two.xsq" });
    CHECK(SplitKnownCommaList("Three, Two, One.xsq,Sub/Folder, With Comma/Song.xsq", isKnown) ==
          V{ "Three, Two, One.xsq", "Sub/Folder, With Comma/Song.xsq" });
}

TEST_CASE("SplitKnownCommaList drops what is no longer there", "[string_utils]") {
    std::set<std::string> const known{ "A.xsq", "B, C.xsq", "D.xsq" };
    auto const isKnown = [&known](const std::string& s) { return known.count(s) != 0; };
    using V = std::vector<std::string>;

    CHECK(SplitKnownCommaList("", isKnown).empty());
    CHECK(SplitKnownCommaList("Gone.xsq", isKnown).empty());
    // A deleted entry, with or without a comma of its own, never swallows the next one.
    CHECK(SplitKnownCommaList("Gone.xsq,A.xsq", isKnown) == V{ "A.xsq" });
    CHECK(SplitKnownCommaList("Gone, Too.xsq,B, C.xsq,D.xsq", isKnown) == V{ "B, C.xsq", "D.xsq" });
    CHECK(SplitKnownCommaList("A.xsq,Gone.xsq", isKnown) == V{ "A.xsq" });
    // Stray separators from hand-edited or truncated config.
    CHECK(SplitKnownCommaList(",A.xsq,,D.xsq,", isKnown) == V{ "A.xsq", "D.xsq" });
    // Order and duplicates are kept as saved.
    CHECK(SplitKnownCommaList("D.xsq,A.xsq,D.xsq", isKnown) == V{ "D.xsq", "A.xsq", "D.xsq" });
}

TEST_CASE("SplitKnownCommaList with UTF-8 names", "[string_utils]") {
    std::set<std::string> const known{ "Ni\xC3\xB1o, Remix.xsq", "Caf\xC3\xA9.xsq" };
    auto const isKnown = [&known](const std::string& s) { return known.count(s) != 0; };
    CHECK(SplitKnownCommaList("Caf\xC3\xA9.xsq,Ni\xC3\xB1o, Remix.xsq", isKnown) ==
          std::vector<std::string>{ "Caf\xC3\xA9.xsq", "Ni\xC3\xB1o, Remix.xsq" });
}

TEST_CASE("SplitKnownCommaList with full Windows and macOS paths", "[string_utils]") {
    // FPP Connect saves full .fseq paths. wxSplit's default '\\' escape turned
    // "\," into "," - a path segment starting with a comma comes back intact here.
    std::set<std::string> const known{
        "C:\\Show\\Sequences\\Song One, Part Two.fseq",
        "C:\\Show\\,Odd Folder\\Song.fseq",
        "C:\\Show\\Sequences\\Finale.fseq",
        "/Users/me/Show/Sequences/Song One, Part Two.fseq",
    };
    auto const isKnown = [&known](const std::string& s) { return known.count(s) != 0; };
    using V = std::vector<std::string>;
    CHECK(SplitKnownCommaList("C:\\Show\\Sequences\\Song One, Part Two.fseq,C:\\Show\\,Odd Folder\\Song.fseq,C:\\Show\\Sequences\\Finale.fseq", isKnown) ==
          V{ "C:\\Show\\Sequences\\Song One, Part Two.fseq", "C:\\Show\\,Odd Folder\\Song.fseq", "C:\\Show\\Sequences\\Finale.fseq" });
    CHECK(SplitKnownCommaList("/Users/me/Show/Sequences/Song One, Part Two.fseq", isKnown) ==
          V{ "/Users/me/Show/Sequences/Song One, Part Two.fseq" });
}
