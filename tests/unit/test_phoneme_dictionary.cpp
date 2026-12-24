#include <catch2/catch_test_macros.hpp>

#include <filesystem>

#include "lyrics/PhonemeDictionary.h"
#include "support/TempDir.h"
#include "utils/AppCallbacks.h"

namespace fs = std::filesystem;

namespace {
struct CaptureErrors {
    std::vector<std::string> messages;
    CaptureErrors() {
        AppCallbacks::SetDisplayMessageCallback([this](AppCallbacks::DisplayMessageLevel level, const std::string& m) {
            if (level == AppCallbacks::DisplayMessageLevel::Error) {
                messages.push_back(m);
            }
        });
    }
    ~CaptureErrors() { AppCallbacks::SetDisplayMessageCallback(nullptr); }
};

void WriteStandardFiles(const TempDir& d) {
    d.Write("standard_dictionary",
            "## comment\r\n"
            ";; another comment\r\n"
            "HELLO HH AH0 L OW1\r\n"
            "WORLD W ER1 L D\r\n"
            "\r\n");
    d.Write("extended_dictionary", "ZZZ Z IY1\n");
    d.Write("user_dictionary", "HELLO HH EY1\n");
    d.Write("phoneme_mapping",
            "# comment\n"
            ". AI\n"
            ". E\n"
            "HH etc\n"
            "AH0 AI\n"
            "L L\n"
            "OW1 O\n"
            "W WQ\n"
            "ER1 E\n"
            "EY1 E\n"
            "IY1 E\n");
}
}

TEST_CASE("InsertSpacesAfterPunctuation", "[phoneme]") {
    auto f = [](std::string s) {
        PhonemeDictionary::InsertSpacesAfterPunctuation(s);
        return s;
    };
    CHECK(f("a,b.c!d?e;f") == "a, b. c! d? e; f");
    CHECK(f("already, spaced. ok") == "already, spaced. ok");
    CHECK(f("trailing.") == "trailing.");
    CHECK(f("") == "");
}

TEST_CASE("PhonemeDictionary insert, query and remove", "[phoneme]") {
    PhonemeDictionary d;
    CHECK_FALSE(d.ContainsPhoneme("CAT"));
    d.InsertPhoneme({});
    CHECK(d.GetPhonemeList().empty());

    d.InsertPhoneme({ "CAT", "K", "AE1", "T" });
    d.InsertPhoneme({ "DOG", "D", "AO1", "G" });
    CHECK(d.ContainsPhoneme("CAT"));
    CHECK(d.GetPhoneme("CAT") == std::vector<std::string>{ "CAT", "K", "AE1", "T" });
    CHECK(d.GetPhoneme("missing").empty());
    CHECK(d.GetPhonemeList() == std::vector<std::string>{ "CAT", "DOG" });

    d.InsertPhoneme({ "CAT", "K", "AE2", "T" });
    CHECK(d.GetPhoneme("CAT")[2] == "AE2");

    d.RemovePhoneme("CAT");
    CHECK_FALSE(d.ContainsPhoneme("CAT"));
    CHECK(d.ContainsPhoneme("DOG"));
}

TEST_CASE("PhonemeDictionary loads dictionaries and mapping", "[phoneme]") {
    TempDir dir;
    WriteStandardFiles(dir);

    PhonemeDictionary d;
    CaptureErrors errors;
    d.LoadDictionaries({ "", (dir.path / "does_not_exist").string(), dir.path.string() });
    CHECK(errors.messages.empty());

    CHECK(d.ContainsPhoneme("WORLD"));
    CHECK(d.ContainsPhoneme("ZZZ"));
    CHECK_FALSE(d.ContainsPhoneme("## comment"));
    CHECK(d.ContainsPhonemeMap("L"));
    CHECK_FALSE(d.ContainsPhonemeMap("."));

    SECTION("user dictionary overrides the standard one") {
        CHECK(d.GetPhoneme("HELLO") == std::vector<std::string>{ "HELLO", "HH", "EY1" });
    }
    SECTION("mapping lines with '.' are the phoneme list") {
        std::vector<std::string> out;
        d.BreakdownWord("world", out);
        CHECK(out == std::vector<std::string>{ "WQ", "E", "L", "" });
    }
}

TEST_CASE("PhonemeDictionary only loads once", "[phoneme]") {
    TempDir dir;
    WriteStandardFiles(dir);
    PhonemeDictionary d;
    d.LoadDictionaries({ dir.path.string() });
    d.RemovePhoneme("WORLD");
    d.LoadDictionaries({ dir.path.string() });
    CHECK_FALSE(d.ContainsPhoneme("WORLD"));
}

TEST_CASE("PhonemeDictionary reloads for another show folder", "[phoneme]") {
    TempDir showA, showB, app;
    WriteStandardFiles(app);
    showA.Write("user_dictionary", "ONLYA HH\nHELLO HH\n");
    showB.Write("user_dictionary", "ONLYB HH\n");
    PhonemeDictionary d;
    d.LoadDictionaries({ showA.path.string(), app.path.string() });
    CHECK(d.ContainsPhoneme("ONLYA"));
    d.LoadDictionaries({ showB.path.string(), app.path.string() });
    CHECK(d.ContainsPhoneme("ONLYB"));
    CHECK_FALSE(d.ContainsPhoneme("ONLYA"));
    CHECK(d.GetPhoneme("HELLO").size() == 5);
    CHECK(d.ContainsPhonemeMap("L"));
}

TEST_CASE("PhonemeDictionary reports missing files", "[phoneme]") {
    TempDir dir;
    CaptureErrors errors;
    PhonemeDictionary d;
    d.LoadDictionaries({ dir.path.string() });
    CHECK_FALSE(errors.messages.empty());
    CHECK(d.GetPhonemeList().empty());
}

TEST_CASE("PhonemeDictionary can load without showing its errors", "[phoneme]") {
    TempDir dir;
    dir.Write("standard_dictionary", "HELLO HH\n");
    dir.Write("extended_dictionary", "");
    dir.Write("phoneme_mapping", "HH etc\n");
    CaptureErrors errors;
    PhonemeDictionary d;
    d.LoadDictionaries({ dir.path.string() }, {}, false);
    CHECK(errors.messages.empty());
    REQUIRE(d.LoadErrors().size() == 1);
    CHECK(d.LoadErrors()[0].find("user_dictionary") != std::string::npos);

    // The next interactive load still tells the user, once.
    d.LoadDictionaries({ dir.path.string() });
    CHECK(errors.messages == d.LoadErrors());
    d.LoadDictionaries({ dir.path.string() });
    CHECK(errors.messages.size() == 1);
}

TEST_CASE("PhonemeDictionary progress callback reaches 100", "[phoneme]") {
    TempDir dir;
    std::string big;
    for (int i = 0; i < 2500; ++i) {
        big += "WORD" + std::to_string(i) + " W ER1 D\n";
    }
    dir.Write("big", big);
    PhonemeDictionary d;
    std::vector<int> seen;
    d.LoadDictionary("big", { dir.path.string() }, [&](int pct) { seen.push_back(pct); });
    REQUIRE_FALSE(seen.empty());
    CHECK(seen.back() == 100);
    for (int p : seen) {
        CHECK(p >= 0);
        CHECK(p <= 100);
    }
    CHECK(d.ContainsPhoneme("WORD2499"));
}

TEST_CASE("BreakdownWord maps phonemes", "[phoneme]") {
    PhonemeDictionary d;
    TempDir dir;
    dir.Write("standard_dictionary", "HELLO HH AH0 L OW1\nSTUFF HH HH AH0 XX\n");
    dir.Write("extended_dictionary", "");
    dir.Write("user_dictionary", "");
    dir.Write("phoneme_mapping", ". AI\nHH etc\nAH0 AI\nL L\nOW1 O\n");
    CaptureErrors errors;
    d.LoadDictionaries({ dir.path.string() });
    REQUIRE(errors.messages.empty());

    std::vector<std::string> out{ "stale" };
    SECTION("case-insensitive and punctuation stripped") {
        d.BreakdownWord("Hel,lo!", out);
        CHECK(out == std::vector<std::string>{ "etc", "AI", "L", "O" });
    }
    SECTION("unknown words give nothing and clear the output") {
        d.BreakdownWord("nonsense", out);
        CHECK(out.empty());
    }
    SECTION("entries with no pronunciation give nothing") {
        d.InsertPhoneme({ "LONE" });
        d.BreakdownWord("lone", out);
        CHECK(out.empty());
    }
    SECTION("consecutive etc collapses; an unmapped phoneme becomes empty") {
        d.BreakdownWord("stuff", out);
        CHECK(out == std::vector<std::string>{ "etc", "AI", "" });
    }
}

namespace {
using Mouths = std::vector<std::string>;

Mouths Break(const PhonemeDictionary& d, const std::string& word) {
    Mouths out;
    d.BreakdownWord(word, out);
    return out;
}
}

TEST_CASE("Lyric words are cleaned and capitalised with their accents", "[phoneme]") {
    CHECK(CleanLyricWord("l\xE2\x80\x99hiver") == "l'hiver");
    CHECK(CleanLyricWord("\xC2\xAB\xC2\xA0Oh!\xC2\xA0\xC2\xBB") == "Oh");
    CHECK(CleanLyricWord("fin\xE2\x80\xA6") == "fin");
    CHECK(UpperLyricWord("\xC3\xA9t\xC3\xA9") == "\xC3\x89T\xC3\x89");
    CHECK(UpperLyricWord("c\xC5\x93ur") == "C\xC5\x92UR");
    CHECK(UpperLyricWord("\xC3\xB7\xC3") == "\xC3\xB7\xC3");
}

TEST_CASE("A typographic apostrophe matches the plain one", "[phoneme]") {
    PhonemeDictionary d;
    d.InsertPhoneme({ "DON'T", "D", "OW1" });
    CHECK(Break(d, "Don\xE2\x80\x99t").size() == 2);
}

TEST_CASE("Accented user words are found however they are typed", "[phoneme]") {
    PhonemeDictionary d;
    d.InsertPhoneme({ "\xC3\x89LO\xC3\x8FSE", "EH1" });
    CHECK(Break(d, "\xC3\x89lo\xC3\xAFse").size() == 1);
}

TEST_CASE("User words stored with a typographic apostrophe are found either way", "[phoneme]") {
    TempDir dir;
    dir.Write("standard_dictionary", "DON'T D\n");
    dir.Write("extended_dictionary", "");
    dir.Write("user_dictionary", "L\xE2\x80\x99HIVER L IY1\nDON\xE2\x80\x99T D OW1 N\n");
    dir.Write("phoneme_mapping", "");
    PhonemeDictionary d;
    d.LoadDictionaries({ dir.path.string() });
    CHECK(Break(d, "l\xE2\x80\x99hiver").size() == 2);
    CHECK(Break(d, "l'hiver").size() == 2);
    CHECK(Break(d, "don't").size() == 3); // the user's word replaces the standard one
    CHECK(d.ContainsPhoneme("L\xE2\x80\x99HIVER"));
    CHECK(d.GetPhoneme("L\xE2\x80\x99HIVER").size() == 3);
    d.RemovePhoneme("L\xE2\x80\x99HIVER");
    CHECK(Break(d, "l'hiver").empty());
}

TEST_CASE("Single quotes around a word are ignored", "[phoneme]") {
    PhonemeDictionary d;
    d.InsertPhoneme({ "HELLO", "HH" });
    d.InsertPhoneme({ "'CAUSE", "K", "AH0", "Z" });
    d.InsertPhoneme({ "CAUSE", "K" });
    CHECK(Break(d, "\xE2\x80\x98hello\xE2\x80\x99").size() == 1);
    CHECK(Break(d, "\xE2\x80\x98""cause").size() == 3);
    CHECK(Break(d, "''").empty());
}

TEST_CASE("Words with punctuation inside or around them are found", "[phoneme]") {
    PhonemeDictionary d;
    d.InsertPhoneme({ "T-SHIRT", "T", "IY1" });
    d.InsertPhoneme({ "COOP", "K" });
    d.InsertPhoneme({ "CO-OP", "K", "OW1" });
    d.InsertPhoneme({ "HELLO", "HH" });
    CHECK(Break(d, "T-shirt").size() == 2);
    CHECK(Break(d, "\xE2\x80\x9CT-shirt!\xE2\x80\x9D").size() == 2);
    CHECK(Break(d, "co-op").size() == 2);
    CHECK(Break(d, "coop").size() == 1);
    CHECK(Break(d, "hel-lo").size() == 1);
    CHECK(Break(d, "(hello)").size() == 1);
    CHECK(Break(d, "-").empty());
}

TEST_CASE("Capitals cover the alphabets the dictionary editors do", "[phoneme]") {
    CHECK(UpperLyricWord("život") == "ŽIVOT");
    CHECK(UpperLyricWord("łza ąćęńśźż") == "ŁZA ĄĆĘŃŚŹŻ");
    CHECK(UpperLyricWord("și țară") == "ȘI ȚARĂ");
    CHECK(UpperLyricWord("řeka ůőű ğış ÿ") == "ŘEKA ŮŐŰ ĞIŞ Ÿ");
    CHECK(UpperLyricWord("người ơư") == "NGƯỜI ƠƯ");
    CHECK(UpperLyricWord("άέήίόύώ λόγος") == "ΆΈΉΊΌΎΏ ΛΌΓΟΣ");
    CHECK(UpperLyricWord("ёлка їжак") == "ЁЛКА ЇЖАК");
    CHECK(UpperLyricWord("ŽŁЖΩ÷×") == "ŽŁЖΩ÷×");
    CHECK(UpperLyricWord("straße") == "STRASSE");
    CHECK(UpperLyricWord("日本") == "日本");
    CHECK(UpperLyricWord("\xC3(\xE2") == "\xC3(\xE2");
    CHECK(UpperLyricWord("\xE9") == "\xE9");

    PhonemeDictionary d;
    d.InsertPhoneme({ "STRAßE", "S" });
    CHECK(Break(d, "straße").size() == 1);
    CHECK(d.ContainsPhoneme("STRASSE"));
}
