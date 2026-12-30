#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string_view>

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
    d.InsertPhoneme({ "ONLYINMEMORY", "L" });
    d.LoadDictionaries({ dir.path.string() });
    CHECK(d.ContainsPhoneme("ONLYINMEMORY"));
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
void WriteLanguageFiles(const TempDir& d) {
    d.Write("standard_dictionary",
            "WE W IY1\nWISH W IH1 SH\nYOU Y UW1\nCHAT CH AE1 T\nCOMMENT K AA1 M\nHELLO HH AH0 L OW1\n");
    d.Write("extended_dictionary", "");
    d.Write("user_dictionary", "MILORD M IH1 L\n");
    d.Write("phoneme_mapping", ". AI\nW WQ\nIY1 E\nIH1 AI\nSH etc\nCH etc\nAE1 AI\nT etc\nK etc\nAA1 AI\nM MBP\nHH etc\nAH0 AI\nL L\nOW1 O\nY etc\nUW1 U\n");
    d.Write("french_dictionary",
            "## name: French\r\n## code: fr\r\n## common: LE\r\n"
            "CHAT  FR_CH FR_A\r\n"
            "COMMENT  FR_K FR_OH FR_M FR_AN\n"
            "L'HIVER  FR_L FR_I FR_V FR_EH FR_R\n"
            "MILORD  FR_M FR_I\n"
            "no\xC3\xABl  FR_N FR_OH FR_EH FR_L\n"
            "\xC3\x89T\xC3\x89  FR_E FR_T FR_E\n"
            "C\xC5\x92UR  FR_K FR_OE FR_R");
    d.Write("french_phoneme_mapping", "# header\nFR_CH etc\nFR_A AI\nFR_AN AI\nFR_K etc\nFR_N etc\nFR_OH O\nFR_OE O\nFR_M MBP\nFR_L L\nFR_I E\nFR_V FV\nFR_EH E\nFR_R etc\nFR_E E\nFR_T etc\n");
}

using Mouths = std::vector<std::string>;

Mouths Break(const PhonemeDictionary& d, const std::string& word, const std::string& language = "en") {
    Mouths out;
    d.BreakdownWord(word, out, language);
    return out;
}
}

TEST_CASE("Lyric words are cleaned and capitalised with their accents", "[phoneme][language]") {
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

TEST_CASE("PhonemeDictionary looks words up in the asked language", "[phoneme][language]") {
    TempDir dir;
    WriteLanguageFiles(dir);
    PhonemeDictionary d;
    CaptureErrors errors;
    d.LoadDictionaries({ dir.path.string() });
    CHECK(d.GetLanguages() == std::vector<std::string>{ "en" });
    d.LoadLanguage("fr");
    REQUIRE(errors.messages.empty());
    CHECK(d.GetLanguages() == std::vector<std::string>{ "en", "fr" });

    SECTION("the same spelling follows the language") {
        CHECK(Break(d, "chat") == Mouths{ "etc", "AI", "etc" });
        CHECK(Break(d, "chat", "fr") == Mouths{ "etc", "AI" });
    }
    SECTION("a word missing from the language is looked up in English, not the other way round") {
        CHECK(Break(d, "hello", "fr") == Mouths{ "etc", "AI", "L", "O" });
        CHECK(Break(d, "l\xE2\x80\x99hiver", "en").empty());
        CHECK(Break(d, "nonsense", "fr").empty());
        CHECK(Break(d, "hello", "xx") == Mouths{ "etc", "AI", "L", "O" });
    }
    SECTION("accents in any case") {
        CHECK(Break(d, "\xC3\xA9t\xC3\xA9", "fr") == Mouths{ "E", "etc", "E" });
        CHECK(Break(d, "\xC3\x89t\xC3\xA9", "fr") == Mouths{ "E", "etc", "E" });
        CHECK(Break(d, "C\xC5\x93ur", "fr") == Mouths{ "etc", "O", "etc" });
    }
    SECTION("a file that isn't in capitals") {
        CHECK(Break(d, "No\xC3\xABl", "fr") == Mouths{ "etc", "O", "E", "L" });
    }
    SECTION("the user's own words win in every language") {
        CHECK(Break(d, "Milord", "fr") == Mouths{ "MBP", "AI", "L" });
        d.RemovePhoneme("MILORD");
        CHECK(Break(d, "Milord", "fr") == Mouths{ "MBP", "E" });
        d.InsertPhoneme({ "CHAT", "", "M" });
        CHECK(Break(d, "chat", "fr") == Mouths{ "MBP" });
        CHECK(Break(d, "chat", "en") == Mouths{ "MBP" });
    }
    SECTION("a user word typed with a typographic apostrophe wins too") {
        d.InsertPhoneme({ "l\xE2\x80\x99hiver", "", "M" });
        CHECK(Break(d, "L'hiver", "fr") == Mouths{ "MBP" });
        d.RemovePhoneme("L'HIVER");
        CHECK(Break(d, "L'hiver", "fr") == Mouths{ "L", "E", "FV", "E", "etc" });
    }
    SECTION("quotes, parentheses and punctuation as in English") {
        CHECK(Break(d, "'chat'", "fr") == Mouths{ "etc", "AI" });
        CHECK(Break(d, "(chat)", "fr") == Mouths{ "etc", "AI" });
        CHECK(Break(d, "\xE2\x80\x98l\xE2\x80\x99hiver\xE2\x80\x99", "fr") == Mouths{ "L", "E", "FV", "E", "etc" });
        CHECK(d.KnowsWord("'l'hiver'", "fr"));
        CHECK_FALSE(d.KnowsWord("''", "fr"));
        CHECK(Break(d, "''", "fr").empty());
    }
}

TEST_CASE("Hyphenated words are found whole, then part by part", "[phoneme][language]") {
    TempDir dir;
    WriteLanguageFiles(dir);
    dir.Write("standard_dictionary", "JINGLE JH\nBELL B EH1 L\nT-SHIRT T IY1\nT T\nSHIRT SH ER1 T\n");
    dir.Write("phoneme_mapping", "JH etc\nB MBP\nEH1 E\nL L\nT etc\nIY1 E\nSH etc\nER1 E\n");
    dir.Write("french_dictionary", "## code: fr\nPEUT  FR_M\n\xC3\x8ATRE  FR_E\nL\xC3\x80-BAS  FR_L\nL\xC3\x80  FR_A\nBAS  FR_M\n");
    PhonemeDictionary d;
    d.LoadDictionaries({ dir.path.string() });
    d.LoadLanguage("fr");

    CHECK(Break(d, "peut-\xC3\xAAtre", "fr") == Mouths{ "MBP", "E" });
    CHECK(Break(d, "\xC2\xAB peut-\xC3\xAAtre, \xC2\xBB", "fr") == Mouths{ "MBP", "E" });
    CHECK(Break(d, "l\xC3\xA0-bas", "fr") == Mouths{ "L" });
    CHECK(Break(d, "jingle-bell") == Mouths{ "etc", "MBP", "E", "L" });
    CHECK(Break(d, "t-shirt") == Mouths{ "etc", "E" });
    CHECK(Break(d, "-bell-") == Mouths{ "MBP", "E", "L" });
    // Half a word would be worse than telling it is unknown.
    CHECK(Break(d, "peut-xyz", "fr").empty());
    CHECK(Break(d, "-", "fr").empty());
    CHECK(d.KnowsWord("peut-\xC3\xAAtre", "fr"));
    CHECK_FALSE(d.KnowsWord("peut-\xC3\xAAtre", "en"));
    CHECK_FALSE(d.KnowsWord("peut-bell", "fr"));
}

TEST_CASE("Lyric language detection", "[phoneme][language]") {
    TempDir dir;
    WriteLanguageFiles(dir);
    PhonemeDictionary d;
    d.LoadDictionaries({ dir.path.string() });
    d.LoadLanguage(LYRIC_LANGUAGE_AUTO);
    using Phrases = std::vector<std::vector<std::string>>;
    using Languages = std::vector<std::string>;

    const std::vector<std::string> english{ "We", "wish", "you" };
    const std::vector<std::string> french{ "L\xE2\x80\x99hiver", "comment" };
    const std::vector<std::string> both{ "chat", "comment" };
    const std::vector<std::string> none{ "tralala" };

    CHECK(DetectLyricLanguages(d, Phrases{ english, french, english }) == Languages{ "en", "fr", "en" });
    CHECK(DetectLyricLanguages(d, Phrases{ { "Milord", "comment" }, french }) == Languages{ "fr", "fr" });
    CHECK(DetectLyricLanguages(d, Phrases{}).empty());
    CHECK(DetectLyricLanguages(d, Phrases{ {} }) == Languages{ "en" });

    // Nothing to tell them apart: English, unless the lyrics around are all in the other language.
    CHECK(DetectLyricLanguages(d, Phrases{ both, none }) == Languages{ "en", "en" });
    CHECK(DetectLyricLanguages(d, Phrases{ both, french, none, both, french, both }) == Languages{ "fr", "fr", "fr", "fr", "fr", "fr" });
    CHECK(DetectLyricLanguages(d, Phrases{ french, both, none, english, both }) == Languages{ "fr", "en", "en", "en", "en" });

    // Everyday words settle a tie, but never outvote the dictionaries.
    CHECK(DetectLyricLanguages(d, Phrases{ english, { "le", "chat" }, english }) == Languages{ "en", "fr", "en" });
    CHECK(DetectLyricLanguages(d, Phrases{ french, { "the", "chat" }, french }) == Languages{ "fr", "en", "fr" });
    CHECK(DetectLyricLanguages(d, Phrases{ { "le", "le", "wish" } }) == Languages{ "en" });
}

TEST_CASE("English carols stay in English", "[phoneme][language]") {
    TempDir dir;
    WriteStandardFiles(dir);
    const std::string words = "FA M\nLA M\nJINGLE M\nBELLS M\n";
    dir.Write("standard_dictionary", words);
    dir.Write("french_dictionary", "## code: fr\n## common: LE LES\n" + words);
    dir.Write("french_phoneme_mapping", "M MBP\n");
    PhonemeDictionary d;
    d.LoadDictionaries({ dir.path.string() });
    d.LoadLanguage(LYRIC_LANGUAGE_AUTO);
    CHECK(DetectLyricLanguages(d, { { "Fa", "la", "la", "la", "la" }, { "Jingle", "bells", "jingle", "bells" } }) == std::vector<std::string>{ "en", "en" });
}

TEST_CASE("Lyric languages are found from their files", "[phoneme][language]") {
    TempDir show;
    TempDir media;
    fs::create_directories(show.path / "dictionaries");
    fs::create_directories(media.path / "dictionaries");
    const std::vector<std::string> dirs{ show.path.string(), "", (show.path / "missing").string(), media.path.string() };

    SECTION("both files are needed") {
        show.Write("french_dictionary", "CHAT  A\n");
        CHECK(FindLyricLanguages(dirs).empty());
        show.Write("french_phoneme_mapping", "A AI\n");
        CHECK(FindLyricLanguages(dirs).size() == 1);
    }
    SECTION("the xLights dictionaries aren't languages") {
        WriteStandardFiles(show);
        CHECK(FindLyricLanguages(dirs).empty());
    }
    SECTION("the header names the language") {
        media.Write("dictionaries/quebec_dictionary", "\xEF\xBB\xBF;;; licence\r\n## name: Qu\xC3\xA9" "bec French\r\n## credit: someone\r\n##CODE: FR-CA\r\n## common: le \xC3\xA9t\xC3\xA9\r\nCHAT  A\r\n## code: no\r\n");
        media.Write("dictionaries/quebec_phoneme_mapping", "A AI\n");
        const auto found = FindLyricLanguages(dirs);
        REQUIRE(found.size() == 1);
        CHECK(found[0].name == "Qu\xC3\xA9" "bec French");
        CHECK(found[0].code == "fr-ca");
        CHECK(found[0].commonWords == std::set<std::string>{ "LE", "\xC3\x89T\xC3\x89" });
    }
    SECTION("without a header the file name is used, and the first folder wins") {
        for (const TempDir* d : { &media, &show }) {
            d->Write("dictionaries/german_dictionary", "HAUS  A\n");
            d->Write("dictionaries/german_phoneme_mapping", "A AI\n");
        }
        const auto found = FindLyricLanguages(dirs);
        REQUIRE(found.size() == 1);
        CHECK(found[0].name == "German");
        CHECK(found[0].code == "german");
        CHECK(fs::path(found[0].dictionaryPath).parent_path() == show.path / "dictionaries");
    }
    SECTION("a code can't replace English or Automatic") {
        show.Write("a_dictionary", "## code: en\nCHAT  A\n");
        show.Write("a_phoneme_mapping", "A AI\n");
        show.Write("b_dictionary", "## code: Auto\nCHAT  A\n");
        show.Write("b_phoneme_mapping", "A AI\n");
        CHECK(FindLyricLanguages(dirs).empty());
    }
}

TEST_CASE("Each language has its own sounds", "[phoneme][language]") {
    TempDir dir;
    WriteStandardFiles(dir);
    // L and HH are English codes too; NEW has no mouth shape.
    dir.Write("spanish_dictionary", "## code: es\nHOLA  HH NEW L\n");
    dir.Write("spanish_phoneme_mapping", "HH O\nL AI\n");
    dir.Write("german_dictionary", "## code: de\nHALLO  HH L\n");
    dir.Write("german_phoneme_mapping", "HH U\nL E\n");
    PhonemeDictionary d;
    d.LoadDictionaries({ dir.path.string() });
    d.LoadLanguage(LYRIC_LANGUAGE_AUTO);
    CHECK(d.GetLanguages() == std::vector<std::string>{ "en", "de", "es" });
    CHECK(Break(d, "hola", "es") == Mouths{ "O", "AI" });
    CHECK(Break(d, "hallo", "de") == Mouths{ "U", "E" });
    CHECK(Break(d, "zzz", "es") == Mouths{ "", "E" });

    SECTION("a word copied to the user dictionary doesn't need the language") {
        const auto copied = d.GetPhoneme("HALLO");
        REQUIRE(copied.size() == 2); // no English sound of this mapping has the shape U
        CHECK(copied[0] == "HALLO");
        CHECK(d.ContainsPhonemeMap(copied[1]));
        d.InsertPhoneme(copied);
        CHECK(Break(d, "hallo") == Mouths{ "E" });
        CHECK_FALSE(d.ContainsPhoneme("HOLA"));
    }
}

TEST_CASE("A language is only read when it is needed", "[phoneme][language]") {
    TempDir dir;
    WriteLanguageFiles(dir);
    dir.Write("german_dictionary", "HAUS  A\n");
    dir.Write("german_phoneme_mapping", "A AI\n");
    const std::vector<std::string> dirs{ dir.path.string() };
    PhonemeDictionary d;
    d.LoadDictionaries(dirs);
    CHECK(d.AvailableLanguages(dirs).size() == 2);
    d.LoadLanguage(LYRIC_LANGUAGE_ENGLISH);
    CHECK(d.GetLanguages() == std::vector<std::string>{ "en" });
    d.LoadLanguage("german");
    CHECK(d.GetLanguages() == std::vector<std::string>{ "en", "german" });
    d.LoadLanguage(LYRIC_LANGUAGE_AUTO);
    CHECK(d.GetLanguages() == std::vector<std::string>{ "en", "fr", "german" });
}

TEST_CASE("Language files can come, change and go while xLights runs", "[phoneme][language]") {
    TempDir dir;
    WriteStandardFiles(dir);
    const std::vector<std::string> dirs{ dir.path.string() };
    PhonemeDictionary d;
    d.LoadDictionaries(dirs);
    CHECK(d.AvailableLanguages(dirs).empty());

    dir.Write("german_dictionary", "HAUS  A\n");
    dir.Write("german_phoneme_mapping", "A AI\nB MBP\n");
    // The menus don't look at the disk each time.
    CHECK(d.AvailableLanguages(dirs).empty());
    d.RecheckLanguages();
    CHECK(d.AvailableLanguages(dirs).size() == 1);
    d.LoadDictionaries(dirs);
    d.LoadLanguage(LYRIC_LANGUAGE_AUTO);
    CHECK(Break(d, "haus", "german") == Mouths{ "AI" });

    dir.Write("german_dictionary", "HAUS  B A\n");
    d.LoadDictionaries(dirs);
    d.LoadLanguage(LYRIC_LANGUAGE_AUTO);
    CHECK(Break(d, "haus", "german") == Mouths{ "MBP", "AI" });

    fs::remove(dir.path / "german_dictionary");
    d.LoadDictionaries(dirs);
    CHECK(d.GetLanguages() == std::vector<std::string>{ "en" });
    CHECK(Break(d, "haus", "german").empty());
}

TEST_CASE("Another show folder brings its own languages and user words", "[phoneme][language]") {
    TempDir first;
    TempDir second;
    for (const TempDir* dir : { &first, &second }) {
        WriteLanguageFiles(*dir);
    }
    first.Write("user_dictionary", "FAMILYNAME M\nCHAT M\n");
    second.Write("french_dictionary", "## code: fr\nCHAT  FR_M\n");
    PhonemeDictionary d;
    d.LoadDictionaries({ first.path.string() });
    d.LoadLanguage(LYRIC_LANGUAGE_AUTO);
    CHECK(d.KnowsWord("familyname", "fr"));
    CHECK(Break(d, "\xC3\xA9t\xC3\xA9", "fr").size() == 3);

    d.LoadDictionaries({ second.path.string() });
    d.LoadLanguage(LYRIC_LANGUAGE_AUTO);
    CHECK(d.GetLanguages() == std::vector<std::string>{ "en", "fr" });
    CHECK_FALSE(d.ContainsPhoneme("FAMILYNAME"));
    CHECK_FALSE(d.KnowsWord("familyname", "fr"));
    CHECK(Break(d, "chat") == Mouths{ "etc", "AI", "etc" });
    CHECK(Break(d, "chat", "fr") == Mouths{ "MBP" });
    CHECK(Break(d, "\xC3\xA9t\xC3\xA9", "fr").empty());

    fs::remove(first.path / "french_dictionary");
    d.LoadDictionaries({ first.path.string() });
    d.LoadLanguage(LYRIC_LANGUAGE_AUTO);
    CHECK(d.GetLanguages() == std::vector<std::string>{ "en" });
}

TEST_CASE("Language files that can't be used are reported once and skipped", "[phoneme][language]") {
    TempDir dir;
    WriteStandardFiles(dir);
    dir.Write("german_dictionary", "HAUS  A\n");
    dir.Write("german_phoneme_mapping", "A AI\n");
    SECTION("empty mapping") { dir.Write("german_phoneme_mapping", "# nothing\n"); }
    SECTION("empty dictionary") { dir.Write("german_dictionary", ""); }
    SECTION("dictionary without words") { dir.Write("german_dictionary", "## code: german\n"); }
    SECTION("mapping that can't be opened") {
        fs::remove(dir.path / "german_phoneme_mapping");
        fs::create_directories(dir.path / "german_phoneme_mapping");
    }
    const std::vector<std::string> dirs{ dir.path.string() };
    CaptureErrors errors;
    PhonemeDictionary d;
    d.LoadDictionaries(dirs);
    CHECK(errors.messages.empty());
    d.LoadLanguage(LYRIC_LANGUAGE_AUTO, false);
    CHECK(errors.messages.empty());
    REQUIRE(d.LoadErrors().size() == 1);
    CHECK(d.LoadErrors()[0].find("german") != std::string::npos);
    CHECK(d.GetLanguages() == std::vector<std::string>{ "en" });
    CHECK(d.AvailableLanguages(dirs).empty());
    for (int i = 0; i < 2; ++i) {
        d.LoadDictionaries(dirs);
        d.LoadLanguage(LYRIC_LANGUAGE_AUTO);
    }
    CHECK(errors.messages == d.LoadErrors());
}

TEST_CASE("A language that couldn't be read is tried again", "[phoneme][language]") {
    TempDir dir;
    WriteStandardFiles(dir);
    dir.Write("german_dictionary", "HAUS  A\n");
    dir.Write("german_phoneme_mapping", "# nothing\n");
    const std::vector<std::string> dirs{ dir.path.string() };
    const fs::path mapping = dir.path / "german_phoneme_mapping";
    const auto time = fs::last_write_time(mapping);
    PhonemeDictionary d;
    d.LoadDictionaries(dirs, {}, false);
    d.LoadLanguage("german", false);
    REQUIRE(d.LoadErrors().size() == 1);

    // Same size and time, like a file whose download had stalled.
    dir.Write("german_phoneme_mapping", "A AI     \n");
    fs::last_write_time(mapping, time);
    d.LoadDictionaries(dirs, {}, false);
    d.LoadLanguage("german", false);
    CHECK(d.LoadErrors().empty());
    CHECK(Break(d, "haus", "german") == Mouths{ "AI" });
    CHECK(d.AvailableLanguages(dirs).size() == 1);
}

TEST_CASE("The header of a dictionary that was only in the cloud is read later", "[phoneme][language]") {
    TempDir dir;
    dir.Write("french_dictionary", "## name: Fran\r\n## code: fr\r\n## common: LE\r\nCHAT  A\r\n");
    LyricLanguage language;
    language.code = "french";
    language.name = "French";
    language.dictionaryPath = (dir.path / "french_dictionary").string();
    CHECK(FetchLyricLanguageHeader(language));
    CHECK(language.code == "fr");
    CHECK(language.name == "Fran");
    CHECK(language.commonWords == std::set<std::string>{ "LE" });

    LyricLanguage missing;
    missing.dictionaryPath = (dir.path / "missing_dictionary").string();
    CHECK_FALSE(FetchLyricLanguageHeader(missing));
}

TEST_CASE("A language is also known by its file name", "[phoneme][language]") {
    // The menu offers a dictionary that is still in the cloud under that name.
    TempDir dir;
    WriteLanguageFiles(dir);
    PhonemeDictionary d;
    d.LoadDictionaries({ dir.path.string() });
    d.LoadLanguage("french");
    CHECK(d.GetLanguages() == std::vector<std::string>{ "en", "fr" });
    CHECK(Break(d, "chat", "french") == Mouths{ "etc", "AI" });
}

TEST_CASE("Removing a user word brings the standard one back", "[phoneme]") {
    TempDir dir;
    WriteStandardFiles(dir);
    PhonemeDictionary d;
    d.LoadDictionaries({ dir.path.string() });
    REQUIRE(Break(d, "hello") == Mouths{ "etc", "E" });
    d.RemovePhoneme("HELLO");
    CHECK(Break(d, "hello") == Mouths{ "etc", "AI", "L", "O" });
    // A word added and deleted before it was saved: there is no user version.
    d.RemovePhoneme("HELLO");
    CHECK(Break(d, "hello") == Mouths{ "etc", "AI", "L", "O" });
    CHECK(d.GetPhonemeList() == std::vector<std::string>{ "HELLO", "WORLD", "ZZZ" });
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

static std::string WordsOf(const std::string& text)
{
    std::string out;
    for (const auto& w : ReadUserDictionary(text)) {
        out += w.word + ":";
        for (const auto& phoneme : w.phonemes) {
            out += " " + phoneme;
        }
        out += "|";
    }
    return out;
}

TEST_CASE("The user dictionary is read as the lyric breakdown reads it", "[phoneme][userdict]") {
    const std::string text = "## note\n# note\n;; note\n  # note\n\n \t\nWOWZA  W AW1 Z AH0\nSLEIGH\tS L\tEY1 \r\n  ELF  EH1 L F\nEMPTY\n";
    CHECK(WordsOf(text) == "WOWZA: W AW1 Z AH0|SLEIGH: S L EY1|ELF: EH1 L F|EMPTY:|");
    CHECK(WordsOf("") == "");
    CHECK(WordsOf("\xEF\xBB\xBF## note\nELF EH1") == "ELF: EH1|");
    CHECK(WordsOf("\xEF\xBB\xBF" "ELF EH1") == "ELF: EH1|");

    TempDir dir;
    WriteStandardFiles(dir);
    dir.Write("extended_dictionary", "#HASH-MARK HH AE1\n");
    dir.Write("user_dictionary", text);
    PhonemeDictionary d;
    d.LoadDictionaries({ dir.path.string() });
    CHECK(d.GetPhoneme("SLEIGH") == std::vector<std::string>{ "SLEIGH", "S", "L", "EY1" });
    CHECK_FALSE(d.ContainsPhoneme("#"));
    CHECK_FALSE(d.ContainsPhoneme("##"));
    // A word of the extended dictionary, not a comment.
    CHECK(d.ContainsPhoneme("#HASH-MARK"));
}

TEST_CASE("Saving the user dictionary keeps its comments and order", "[phoneme][userdict]") {
    const std::string text = "## my words\n\n# family\nZOE  Z OW1 IY0\nANN\tAE1 N\n;; places\nOSLO AA1 Z L OW0\n";
    auto words = ReadUserDictionary(text);
    REQUIRE(words.size() == 3);

    SECTION("nothing changed") {
        CHECK(UpdateUserDictionary(text, words) == text);
    }
    SECTION("one word changed") {
        words[1].phonemes = { "AE2", "N" };
        CHECK(UpdateUserDictionary(text, words) == "## my words\n\n# family\nZOE  Z OW1 IY0\nANN  AE2 N\n;; places\nOSLO AA1 Z L OW0\n");
    }
    SECTION("one removed, one added, listed in another order") {
        const std::vector<UserDictionaryWord> now = { words[2], { "BOB", { "B", "AA1", "B" } }, words[0] };
        CHECK(UpdateUserDictionary(text, now) == "## my words\n\n# family\nZOE  Z OW1 IY0\n;; places\nOSLO AA1 Z L OW0\nBOB  B AA1 B\n");
    }
    SECTION("all removed") {
        CHECK(UpdateUserDictionary(text, {}) == "## my words\n\n# family\n;; places\n");
    }
    SECTION("a word in the capitals the editors use") {
        CHECK(UpdateUserDictionary("zoe Z OW1\nann ae1\n", { { "ZOE", { "Z", "OW1" } }, { "ANN", { "AE1" } } }) == "zoe Z OW1\nANN  AE1\n");
    }
    SECTION("words in small letters, with the capitals of the lookup") {
        const std::string small = "zoe Z OW1\nstra\xC3\x9F" "e S\n# Armenian and a ligature\n\xD5\xA1\xD5\xB6 AA1\n\xEF\xAC\x81r F\n";
        auto upper = ReadUserDictionary(small);
        for (auto& word : upper) {
            word.word = UpperLyricWord(word.word);
        }
        CHECK(UpdateUserDictionary(small, upper) == small);
    }
    SECTION("a word that is there twice") {
        const std::string twice = "ANN AE1\n# again\nANN AE2 N\n";
        CHECK(UpdateUserDictionary(twice, ReadUserDictionary(twice)) == twice);
        CHECK(UpdateUserDictionary(twice, { { "ANN", { "AE2", "N" } } }) == "ANN  AE2 N\n# again\n");
    }
    SECTION("a new word that would be a comment") {
        const std::vector<UserDictionaryWord> typed = { { "#1", { "W", "AH1", "N" } }, { ";;# ELF", { "EH1" } }, { "#", { "N" } } };
        const std::string saved = UpdateUserDictionary("# a\n", typed);
        CHECK(saved == "# a\n1  W AH1 N\nELF  EH1\n");
        CHECK(WordsOf(saved) == "1: W AH1 N|ELF: EH1|");
        CHECK(UpdateUserDictionary(saved, typed) == saved);
    }
    SECTION("no line end at the end") {
        const std::string open = "\xEF\xBB\xBF# a\nANN AE1 N";
        CHECK(UpdateUserDictionary(open, ReadUserDictionary(open)) == open);
        CHECK(UpdateUserDictionary(open, {}) == "\xEF\xBB\xBF# a\n");
        CHECK(UpdateUserDictionary(open, { { "ANN", { "AE1", "N" } }, { "BOB", { "B" } } }) == open + "\nBOB  B\n");
        CHECK(UpdateUserDictionary("# a\r\n# b", { { "BOB", { "B" } } }) == "# a\r\n# b\r\nBOB  B\r\n");
    }
    SECTION("line ends") {
        CHECK(UpdateUserDictionary("# a\r\nANN AE1\r\n", { { "ANN", { "N" } }, { "BOB", { "B" } } }) == "# a\r\nANN  N\r\nBOB  B\r\n");
        CHECK(UpdateUserDictionary("# a", { { "BOB", { "B" } } }) == "# a\nBOB  B\n");
        CHECK(UpdateUserDictionary("", { { "BOB", { "B" } }, { "ANN", {} } }) == "BOB  B\nANN\n");
    }
}

static std::string UTF16(std::u16string_view text, bool bigEndian = false)
{
    std::string out = bigEndian ? "\xFE\xFF" : "\xFF\xFE";
    for (const char16_t c : text) {
        const char high = static_cast<char>(c >> 8), low = static_cast<char>(c & 0xFF);
        out += bigEndian ? high : low;
        out += bigEndian ? low : high;
    }
    return out;
}

TEST_CASE("A user dictionary that can't be converted whole counts as unreadable", "[phoneme][userdict]") {
    SECTION("a UTF-16 file with half a surrogate pair") {
        for (const bool bigEndian : { false, true }) {
            for (const char16_t half : { u'\xD800', u'\xDBFF', u'\xDC00', u'\xDFFF' }) {
                const std::u16string h(1, half);
                CHECK_FALSE(DecodeUserDictionary(UTF16(u"WOWZA  W AW1\r\n# star " + h + u" here\r\nREX  R\r\n", bigEndian)));
                CHECK_FALSE(DecodeUserDictionary(UTF16(h + h, bigEndian)));
                CHECK_FALSE(DecodeUserDictionary(UTF16(u"# a" + h, bigEndian)));
            }
        }
    }
    SECTION("a UTF-16 file cut off inside a character") {
        const std::string whole = UTF16(u"# a\nANN  AE1\n");
        CHECK_FALSE(DecodeUserDictionary(whole.substr(0, whole.size() - 1)));
    }
    SECTION("binary data, UTF-16 without a mark and UTF-32") {
        using namespace std::string_literals;
        CHECK_FALSE(DecodeUserDictionary("ANN  AE1\n\0\x01\x02 binary\xFF\xFE\0"s));
        CHECK_FALSE(DecodeUserDictionary(UTF16(u"ANN  AE1\n").substr(2)));
        CHECK_FALSE(DecodeUserDictionary("\xFF\xFE\0\0A\0\0\0"s));
        CHECK_FALSE(DecodeUserDictionary("\0\0\xFE\xFF\0\0\0A"s));
    }
}

TEST_CASE("A user dictionary is read in the encodings editors save", "[phoneme][userdict]") {
    const std::string text = "# \xF0\x9F\x8E\x84 \xE2\x82\xAC\r\nNO\xC3\x8BL  N OW0\r\n";
    CHECK(DecodeUserDictionary(UTF16(u"# \U0001F384 \u20AC\r\nNO\u00CBL  N OW0\r\n")) == text);
    CHECK(DecodeUserDictionary(UTF16(u"# \U0001F384 \u20AC\r\nNO\u00CBL  N OW0\r\n", true)) == text);
    CHECK(DecodeUserDictionary(text) == text);
    CHECK(DecodeUserDictionary("\xEF\xBB\xBF" + text) == "\xEF\xBB\xBF" + text);
    CHECK(DecodeUserDictionary("# Ann\x92s\nNO\xCBL  N OW0\n") == "# Ann\xE2\x80\x99s\nNO\xC3\x8BL  N OW0\n");
    // One bad byte doesn't change the good UTF-8 around it.
    CHECK(DecodeUserDictionary("NO\xC3\x8BL N\n# \xE9\n") == "NO\xC3\x8BL N\n# \xC3\xA9\n");
    CHECK(DecodeUserDictionary("") == "");
    CHECK(DecodeUserDictionary("\xFF\xFE") == "");
}

TEST_CASE("A user dictionary with the line ends of old Mac files keeps its lines", "[phoneme][userdict]") {
    const auto text = DecodeUserDictionary("# a\rANN  AE1 N\r\rBOB  B\r");
    REQUIRE(text == "# a\nANN  AE1 N\n\nBOB  B\n");
    CHECK(WordsOf(*text) == "ANN: AE1 N|BOB: B|");
    CHECK(DecodeUserDictionary(UTF16(u"ANN  AE1\rBOB  B")) == "ANN  AE1\nBOB  B");
    CHECK(DecodeUserDictionary("ANN  AE1\r\nBOB  B\r\r\n\r\n") == "ANN  AE1\r\nBOB  B\r\r\n\r\n");
}

TEST_CASE("The lyric breakdown reads the user dictionary in the encodings its editors do", "[phoneme][userdict]") {
    // U+011A has the byte 0x1A, where a Windows text stream ends.
    const std::string files[] = { UTF16(u"# a\r\nNO\u00CBL  N OW0\r\n\u011A  E\r\nELF  EH1\r\n"), UTF16(u"NO\u00CBL  N OW0\nELF  EH1", true),
                                  "NO\xCBL  N OW0\nELF  EH1\n", "# a\rNO\xC3\x8BL  N OW0\rELF  EH1\r" };
    for (const auto& file : files) {
        TempDir dir;
        WriteStandardFiles(dir);
        dir.Write("user_dictionary", file);
        PhonemeDictionary d;
        d.LoadDictionaries({ dir.path.string() });
        CHECK(d.GetPhoneme("no\xC3\xABl") == std::vector<std::string>{ "NO\xC3\x8BL", "N", "OW0" });
        CHECK(d.ContainsPhoneme("ELF"));
    }
    // The words in front of binary data are still used.
    TempDir dir;
    WriteStandardFiles(dir);
    dir.Write("user_dictionary", std::string("ELF  EH1\n\0\x01", 11));
    PhonemeDictionary d;
    d.LoadDictionaries({ dir.path.string() });
    CHECK(d.ContainsPhoneme("ELF"));
}
