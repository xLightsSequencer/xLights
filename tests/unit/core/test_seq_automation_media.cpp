#include "test_seq_automation_common.h"

#include "render/SequenceMedia.h"
#include "utils/Base64.h"
#include "utils/xlImage.h"

// Embedded media: listSequenceMedia, putSequenceMedia, renameSequenceMedia,
// removeSequenceMedia (SeqAutomationMedia.cpp).

using namespace seqauto_test;

namespace {

std::string PngB64(int w = 4, int h = 3) {
    xlImage img(w, h);
    std::vector<uint8_t> png;
    REQUIRE(img.SaveAsPNG(png));
    return Base64::Encode(png.data(), png.size());
}

json Put(AutoFixture& f, const std::string& name, const json& extra = json::object()) {
    json args = { { "name", name }, { "data", PngB64() } };
    args.update(extra);
    return args;
}

std::string Setting(AutoFixture& f, const std::string& uid, const std::string& key) {
    auto id = SeqAuto::ParseUid(uid);
    REQUIRE(id.has_value());
    auto ref = SeqAuto::FindEffect(f.host, *id);
    REQUIRE(ref);
    std::string v = ref.effect->GetSettings().Get(key, "");
    return v.empty() ? "<missing in " + ref.effect->GetSettingsAsString() + ">" : v;
}

bool Has(AutoFixture& f, const std::string& name) {
    return f.se.GetSequenceMedia().HasMedia(name);
}

} // namespace

TEST_CASE("Media: put embeds an image and lists it", "[automation][media]") {
    AutoFixture f;
    auto r = f.Run("putSequenceMedia", Put(f, "logo.png"));
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["name"] == "logo.png");
    REQUIRE(r.body["embedded"] == true);
    REQUIRE(r.body["width"] == 4);
    REQUIRE(r.body["height"] == 3);
    REQUIRE(Has(f, "logo.png"));

    auto list = f.Run("listSequenceMedia");
    REQUIRE(list.code == 200);
    REQUIRE(list.body["count"] == 1);
    REQUIRE(list.body["media"][0]["name"] == "logo.png");
    REQUIRE(list.body["media"][0]["type"] == "image");
    REQUIRE(list.body["media"][0]["usedBy"].empty());
    REQUIRE(f.Run("listSequenceMedia", { { "type", "svg" } }).body["count"] == 0);
    REQUIRE(f.Run("listSequenceMedia", { { "type", "bogus" } }).code == 400);
}

TEST_CASE("Media: put is one undo step", "[automation][media]") {
    AutoFixture f;
    auto r = f.Run("putSequenceMedia", Put(f, "logo.png", { { "label", "Add logo" } }));
    REQUIRE(r.code == 200);
    REQUIRE(r.body["undo"] == "Add logo");
    REQUIRE(Has(f, "logo.png"));
    REQUIRE(f.Run("undo").code == 200);
    REQUIRE_FALSE(Has(f, "logo.png"));
    REQUIRE(f.Run("redo").code == 200);
    REQUIRE(Has(f, "logo.png"));
}

TEST_CASE("Media: put argument checks and size cap", "[automation][media]") {
    AutoFixture f;
    REQUIRE(f.Run("putSequenceMedia", { { "data", PngB64() } }).code == 400);
    REQUIRE(f.Run("putSequenceMedia", { { "name", "a.png" } }).code == 400);
    REQUIRE(f.Run("putSequenceMedia", { { "name", "a.png" }, { "data", "!!!!" } }).code == 400);
    // Valid base64 that is not an image
    REQUIRE(f.Run("putSequenceMedia", { { "name", "a.png" }, { "data", Base64::Encode((const uint8_t*)"hello world", 11) } }).code == 400);
    REQUIRE(f.Run("putSequenceMedia", Put(f, "a.png", { { "type", "binary" } })).code == 400);
    REQUIRE(f.Run("putSequenceMedia", { { "name", "a.svg" }, { "type", "svg" }, { "data", Base64::Encode((const uint8_t*)"nope", 4) } }).code == 400);
    const std::string svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"4\" height=\"4\"/>";
    REQUIRE(f.Run("putSequenceMedia", { { "name", "a.svg" }, { "type", "svg" }, { "data", Base64::Encode((const uint8_t*)svg.data(), svg.size()) } }).code == 200);

    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    std::vector<uint8_t> big(32u * 1024 * 1024 + 16, 'A');
    auto huge = f.Run("putSequenceMedia", { { "name", "big.png" }, { "data", Base64::Encode(big.data(), big.size()) } });
    f.RequireNoChange(huge, before, undoBefore);
    REQUIRE(huge.code == 413);
    REQUIRE_FALSE(Has(f, "big.png"));
    REQUIRE_FALSE(Has(f, "a.png"));
}

namespace {
std::string GifB64(int w, int h, int frames) {
    std::vector<uint8_t> g = { 'G', 'I', 'F', '8', '9', 'a', (uint8_t)(w & 255), (uint8_t)(w >> 8), (uint8_t)(h & 255), (uint8_t)(h >> 8), 0, 0, 0 };
    for (int i = 0; i < frames; ++i) {
        const std::vector<uint8_t> fr = { 0x2C, 0, 0, 0, 0, 1, 0, 1, 0, 0, 2, 2, 0x4C, 0x01, 0 };
        g.insert(g.end(), fr.begin(), fr.end());
    }
    g.push_back(0x3B);
    return Base64::Encode(g.data(), g.size());
}
} // namespace

TEST_CASE("Media: put refuses an image that would decode to too many pixels", "[automation][media]") {
    AutoFixture f;
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    // Tiny files: the limit is on the decoded size, not the bytes.
    auto wide = f.Run("putSequenceMedia", { { "name", "wide.png" }, { "data", PngB64(8193, 1) } });
    f.RequireNoChange(wide, before, undoBefore);
    CHECK(wide.code == 413);
    CHECK(f.Run("putSequenceMedia", { { "name", "tall.png" }, { "data", PngB64(1, 8193) } }).code == 413);
    CHECK(f.Run("putSequenceMedia", { { "name", "ok.png" }, { "data", PngB64(8192, 1) } }).code == 200);
    // 4000 x 4000 is fine alone, not as 5 frames.
    auto anim = f.Run("putSequenceMedia", { { "name", "anim.gif" }, { "data", GifB64(4000, 4000, 5) } });
    INFO(anim.body.dump());
    CHECK(anim.code == 413);
    CHECK_FALSE(Has(f, "anim.gif"));
}

TEST_CASE("Media: sequence faces follow a rename and block a remove", "[automation][media]") {
    AutoFixture f;
    REQUIRE(f.Run("putSequenceMedia", Put(f, "mouth.png")).code == 200);
    REQUIRE(f.Run("setSequenceFace", { { "name", "Sam" }, { "definition", { { "Type", "Matrix" }, { "Mouth-AI-EyesOpen", "mouth.png" } } } }).code == 200);

    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    auto refused = f.Run("removeSequenceMedia", { { "name", "mouth.png" } });
    f.RequireNoChange(refused, before, undoBefore);
    CHECK(refused.code == 409);
    CHECK(refused.body["usedByFaces"] == 1);
    CHECK(Has(f, "mouth.png"));

    auto ren = f.Run("renameSequenceMedia", { { "from", "mouth.png" }, { "to", "lips.png" } });
    INFO(ren.body.dump());
    REQUIRE(ren.code == 200);
    CHECK(ren.body["facesUpdated"] == 1);
    CHECK(f.se.GetSequenceFaces().GetFace("Sam")->at("Mouth-AI-EyesOpen") == "lips.png");

    auto forced = f.Run("removeSequenceMedia", { { "name", "lips.png" }, { "force", true } });
    CHECK(forced.code == 200);
    CHECK_FALSE(Has(f, "lips.png"));
}

TEST_CASE("Media: put refuses an existing name unless replace", "[automation][media]") {
    AutoFixture f;
    REQUIRE(f.Run("putSequenceMedia", Put(f, "logo.png")).code == 200);
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    f.RequireNoChange(f.Run("putSequenceMedia", Put(f, "logo.png")), before, undoBefore);
    auto r = f.Run("putSequenceMedia", { { "name", "logo.png" }, { "data", PngB64(8, 6) }, { "replace", true } });
    REQUIRE(r.code == 200);
    REQUIRE(r.body["replaced"] == true);
    REQUIRE(r.body["width"] == 8);
    // A different type can't take the place of an existing entry
    const std::string svg = "<svg/>";
    REQUIRE(f.Run("putSequenceMedia", { { "name", "logo.png" }, { "type", "svg" }, { "data", Base64::Encode((const uint8_t*)svg.data(), svg.size()) }, { "replace", true } }).code == 409);
}

TEST_CASE("Media: rename rewrites effects that use the media", "[automation][media]") {
    AutoFixture f;
    REQUIRE(f.Run("putSequenceMedia", Put(f, "old.png")).code == 200);
    const std::string e = Uid(f.Seed("Grid", 0, "Pictures", 0, 1000, "E_TEXTCTRL_Pictures_Filename=old.png,E_SLIDER_Pictures_Speed=5"));
    const std::string other = Uid(f.Seed("Line", 0, "Pictures", 0, 1000, "E_TEXTCTRL_Pictures_Filename=elsewhere.png"));

    auto list = f.Run("listSequenceMedia");
    REQUIRE(list.body["media"][0]["usedBy"].size() == 1);
    REQUIRE(list.body["media"][0]["usedBy"][0] == e);

    auto r = f.Run("renameSequenceMedia", { { "from", "old.png" }, { "to", "new.png" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["effectsUpdated"] == 1);
    REQUIRE(Has(f, "new.png"));
    REQUIRE_FALSE(Has(f, "old.png"));
    REQUIRE(Setting(f, e, "E_TEXTCTRL_Pictures_Filename") == "new.png");
    REQUIRE(Setting(f, e, "E_SLIDER_Pictures_Speed") == "5");
    REQUIRE(Setting(f, other, "E_TEXTCTRL_Pictures_Filename") == "elsewhere.png");

    REQUIRE(f.Run("undo").code == 200);
    REQUIRE(Has(f, "old.png"));
    REQUIRE_FALSE(Has(f, "new.png"));
    REQUIRE(Setting(f, e, "E_TEXTCTRL_Pictures_Filename") == "old.png");
}

TEST_CASE("Media: rename checks", "[automation][media]") {
    AutoFixture f;
    REQUIRE(f.Run("putSequenceMedia", Put(f, "a.png")).code == 200);
    REQUIRE(f.Run("putSequenceMedia", Put(f, "b.png")).code == 200);
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    REQUIRE(f.Run("renameSequenceMedia", { { "from", "a.png" } }).code == 400);
    REQUIRE(f.Run("renameSequenceMedia", { { "from", "a.png" }, { "to", "a.png" } }).code == 400);
    REQUIRE(f.Run("renameSequenceMedia", { { "from", "zzz.png" }, { "to", "c.png" } }).code == 404);
    f.RequireNoChange(f.Run("renameSequenceMedia", { { "from", "a.png" }, { "to", "b.png" } }), before, undoBefore);
    REQUIRE(Has(f, "a.png"));
    REQUIRE(Has(f, "b.png"));
}

TEST_CASE("Media: remove is refused while effects use it", "[automation][media]") {
    AutoFixture f;
    REQUIRE(f.Run("putSequenceMedia", Put(f, "logo.png")).code == 200);
    Effect* e = f.Seed("Grid", 0, "Pictures", 0, 1000, "E_TEXTCTRL_Pictures_Filename=logo.png");

    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    auto refused = f.Run("removeSequenceMedia", { { "name", "logo.png" } });
    f.RequireNoChange(refused, before, undoBefore);
    REQUIRE(refused.code == 409);
    REQUIRE(refused.body["usedBy"][0] == Uid(e));
    REQUIRE(Has(f, "logo.png"));

    REQUIRE(f.Run("removeSequenceMedia", { { "name", "nope.png" } }).code == 404);
    REQUIRE(f.Run("removeSequenceMedia").code == 400);

    auto forced = f.Run("removeSequenceMedia", { { "name", "logo.png" }, { "force", true } });
    REQUIRE(forced.code == 200);
    REQUIRE_FALSE(Has(f, "logo.png"));
    REQUIRE(f.Run("undo").code == 200);
    REQUIRE(Has(f, "logo.png"));
}

TEST_CASE("Media: an unused entry removes without force", "[automation][media]") {
    AutoFixture f;
    REQUIRE(f.Run("putSequenceMedia", Put(f, "logo.png")).code == 200);
    REQUIRE(f.Run("removeSequenceMedia", { { "name", "logo.png" } }).code == 200);
    REQUIRE_FALSE(Has(f, "logo.png"));
}

TEST_CASE("Media: a row-limited session may not change media", "[automation][media]") {
    AutoFixture f;
    SeqAutomationSessions table;
    f.host.sessions = &table;
    f.host.requireConsent = true;
    auto req = f.Run("requestEditSession", { { "client", "Claude" }, { "purpose", "test" }, { "rows", json::array({ "Grid" }) } });
    REQUIRE(req.code == 200);
    const std::string id = req.body["request"];
    REQUIRE(table.Approve(id, f.host.now));
    const std::string token = f.Run("getEditSession", { { "request", id } }).body["session"];

    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    auto r = f.Run("putSequenceMedia", Put(f, "logo.png", { { "session", token } }));
    INFO(r.body.dump());
    f.RequireNoChange(r, before, undoBefore);
    REQUIRE(r.code == 409);
    REQUIRE_FALSE(Has(f, "logo.png"));
}

TEST_CASE("Media: names that leave the show folder need a local caller", "[automation][media]") {
    AutoFixture f;
    SeqAutomationSessions table;
    f.host.sessions = &table;
    f.host.requireConsent = true;
    AutomationCaller page;
    page.kind = AutomationCaller::Kind::Browser;
    page.id = "origin:https://a.test";
    page.origin = "https://a.test";
    f.host.SetCaller(page);
    auto req = f.Run("requestEditSession", { { "client", "Claude" }, { "purpose", "test" } });
    REQUIRE(req.code == 200);
    const std::string id = req.body["request"];
    REQUIRE(table.Approve(id, f.host.now));
    const std::string token = f.Run("getEditSession", { { "request", id } }).body["session"];

    for (const char* bad : { "/tmp/x.png", "\\\\server\\x.png", "C:\\x.png", "../x.png", "Images/../../x.png", "a\\..\\..\\x.png" }) {
        INFO(bad);
        auto r = f.Run("putSequenceMedia", Put(f, bad, { { "session", token } }));
        CHECK(r.code == 400);
        CHECK_FALSE(Has(f, bad));
    }
    REQUIRE(f.Run("putSequenceMedia", Put(f, "Images/logo.png", { { "session", token } })).code == 200);
    auto ren = f.Run("renameSequenceMedia", { { "session", token }, { "from", "Images/logo.png" }, { "to", "../../logo.png" } });
    CHECK(ren.code == 400);
    CHECK(Has(f, "Images/logo.png"));
    CHECK(f.Run("renameSequenceMedia", { { "session", token }, { "from", "Images/logo.png" }, { "to", "Images/..logo.png" } }).code == 200);

    // A program on this computer may still name an absolute path.
    AutomationCaller local;
    local.kind = AutomationCaller::Kind::Local;
    local.id = "local";
    f.host.SetCaller(local);
    const std::string token2 = [&] {
        auto q = f.Run("requestEditSession", { { "client", "Claude" }, { "purpose", "test" } });
        const std::string rid = q.body["request"];
        REQUIRE(table.Approve(rid, f.host.now));
        return f.Run("getEditSession", { { "request", rid } }).body["session"].get<std::string>();
    }();
    CHECK(f.Run("putSequenceMedia", Put(f, "/abs/x.png", { { "session", token2 } })).code == 200);
}

TEST_CASE("Media: the list says which effects use each entry", "[automation][media]") {
    AutoFixture f;
    REQUIRE(f.Run("putSequenceMedia", Put(f, "a.png")).code == 200);
    REQUIRE(f.Run("putSequenceMedia", Put(f, "b.png")).code == 200);
    Effect* one = f.Seed("Grid", 0, "Pictures", 0, 1000, "E_TEXTCTRL_Pictures_Filename=a.png");
    Effect* two = f.Seed("Line", 0, "Pictures", 0, 1000, "E_TEXTCTRL_Pictures_Filename=a.png");
    // Named twice by one effect: listed once.
    Effect* three = f.Seed("Line", 0, "Pictures", 1000, 2000, "E_TEXTCTRL_Pictures_Filename=b.png,E_TEXTCTRL_Other=b.png");
    auto r = f.Run("listSequenceMedia");
    REQUIRE(r.code == 200);
    REQUIRE(r.body["media"].size() == 2);
    CHECK(r.body["media"][0]["usedBy"] == json::array({ Uid(one), Uid(two) }));
    CHECK(r.body["media"][1]["usedBy"] == json::array({ Uid(three) }));
}

TEST_CASE("Media: uses on every kind of row are counted, and follow a delete and its undo", "[automation][media]") {
    AutoFixture f;
    for (const char* name : { "a.png", "b.png", "unused.png" }) REQUIRE(f.Run("putSequenceMedia", Put(f, name)).code == 200);
    const std::string settings = "E_TEXTCTRL_Pictures_Filename=a.png";
    const std::string onModel = Uid(f.Seed("Grid", 1, "Pictures", 0, 1000, settings));
    const std::string other = Uid(f.Seed("Line", 0, "Pictures", 0, 1000, "E_TEXTCTRL_Pictures_Filename=b.png"));
    std::string onSub, onStrand, onNode;
    {
        SeqMutationGuard::Scope setup;
        auto* grid = dynamic_cast<ModelElement*>(f.se.GetElement("Grid"));
        REQUIRE(grid != nullptr);
        auto add = [&](EffectLayer* layer) {
            Effect* e = layer->AddEffect(0, "Pictures", settings, "", 0, 1000, 0, false);
            REQUIRE(e != nullptr);
            return Uid(e);
        };
        auto first = [](Element* row) { return row->GetEffectLayerCount() == 0 ? row->AddEffectLayer() : row->GetEffectLayer(0); };
        onSub = add(first(grid->GetSubModel("Top", true)));
        StrandElement* strand = grid->GetStrand(1, true);
        onStrand = add(first(strand));
        onNode = add(strand->GetNodeLayer(2, true));
    }
    using Uids = std::multiset<std::string>;
    auto usedBy = [&](const std::string& name, const json& args = json::object()) {
        auto r = f.Run("listSequenceMedia", args);
        REQUIRE(r.code == 200);
        for (const auto& m : r.body["media"]) {
            if (m["name"] == name) return m["usedBy"].get<Uids>();
        }
        return Uids{ "not listed" };
    };
    CHECK(usedBy("a.png") == Uids{ onModel, onSub, onStrand, onNode });
    CHECK(usedBy("a.png", { { "type", "image" } }) == Uids{ onModel, onSub, onStrand, onNode });
    CHECK(usedBy("b.png") == Uids{ other });
    CHECK(usedBy("unused.png").empty());

    auto drop = [&](const json& uids) {
        json ops = json::array();
        for (const auto& u : uids) ops.push_back({ { "op", "delete" }, { "uid", u } });
        auto r = f.Run("editEffects", { { "ops", ops } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
    };
    drop(json::array({ onSub }));
    CHECK(usedBy("a.png") == Uids{ onModel, onStrand, onNode });
    CHECK(usedBy("b.png") == Uids{ other });
    drop(json::array({ onModel, onStrand, onNode }));
    CHECK(usedBy("a.png").empty());
    REQUIRE(f.Run("undo").code == 200);
    CHECK(usedBy("a.png") == Uids{ onModel, onStrand, onNode });
    REQUIRE(f.Run("undo").code == 200);
    CHECK(usedBy("a.png") == Uids{ onModel, onSub, onStrand, onNode });
}
