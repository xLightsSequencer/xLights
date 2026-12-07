#include "test_seq_automation_common.h"

#include <stdexcept>

#include <chrono>

// editEffects, undo, redo and getUndoState.

using namespace seqauto_test;

namespace {

json AddOp(const std::string& row, const std::string& name, int s, int e, json extra = json::object()) {
    json op = { { "op", "add" }, { "row", row }, { "name", name }, { "start", s }, { "end", e } };
    for (auto& [k, v] : extra.items()) op[k] = v;
    return op;
}

json Edit(AutoFixture& f, json ops, json extra = json::object()) {
    json args = extra;
    args["ops"] = std::move(ops);
    return f.Run("editEffects", args).body;
}

SeqAutomationResult EditR(AutoFixture& f, json ops, json extra = json::object()) {
    json args = extra;
    args["ops"] = std::move(ops);
    return f.Run("editEffects", args);
}

Effect* ByUid(AutoFixture& f, const std::string& uid) {
    auto ref = SeqAuto::FindEffect(f.host, *SeqAuto::ParseUid(uid));
    return ref.effect;
}

int CountEffects(AutoFixture& f, const std::string& row, int layer) {
    Element* el = f.se.GetElement(row);
    return el == nullptr || (int)el->GetEffectLayerCount() <= layer ? 0 : el->GetEffectLayer(layer)->GetEffectCount();
}

} // namespace

TEST_CASE("editEffects: add places effects with snapped times and reports them", "[automation][batch]") {
    AutoFixture f;
    auto r = EditR(f, json::array({ AddOp("Grid", "Bars", 1012, 2013, { { "settings", { { "E_SLIDER_Bars_BarCount", 6 } } } }),
                                    AddOp("Line", "On", 0, 500, { { "layer", 2 } }) }),
                   { { "label", "Story" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["undo"] == "Story");
    const json& res = r.body["results"];
    REQUIRE(res.size() == 2);
    REQUIRE(res[0]["op"] == "add");
    REQUIRE(res[0]["row"] == "Grid");
    REQUIRE(res[0]["layer"] == 0);
    REQUIRE(res[0]["start"] == 1000);
    REQUIRE(res[0]["end"] == 2025);
    Effect* e = ByUid(f, res[0]["uid"]);
    REQUIRE(e != nullptr);
    REQUIRE(e->GetSettings().Get("E_SLIDER_Bars_BarCount", "") == "6");
    REQUIRE(res[1]["layer"] == 2);
    REQUIRE(f.se.GetElement("Line")->GetEffectLayerCount() == 3);
    REQUIRE(f.host.afterEdits == 1);
}

TEST_CASE("editEffects: snap:false keeps exact times", "[automation][batch]") {
    AutoFixture f;
    auto r = EditR(f, json::array({ AddOp("Grid", "On", 1012, 2013) }), { { "snap", false } });
    REQUIRE(r.code == 200);
    REQUIRE(r.body["results"][0]["start"] == 1012);
    REQUIRE(r.body["results"][0]["end"] == 2013);
}

TEST_CASE("editEffects: refs let later ops use an effect added earlier", "[automation][batch]") {
    AutoFixture f;
    auto r = EditR(f, json::array({ AddOp("Grid", "Bars", 1000, 2000, { { "ref", "a" } }),
                                    { { "op", "update" }, { "ref", "a" }, { "start", 900 }, { "settings", { { "E_SLIDER_Bars_BarCount", "3" } } } },
                                    { { "op", "setLocked" }, { "ref", "a" } } }));
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    Effect* e = ByUid(f, r.body["results"][0]["uid"]);
    REQUIRE(e->GetStartTimeMS() == 900);
    REQUIRE(e->GetEndTimeMS() == 2000);
    REQUIRE(e->GetSettings().Get("E_SLIDER_Bars_BarCount", "") == "3");
    REQUIRE(e->IsLocked());

    const std::string before = f.Describe();
    auto undef = EditR(f, json::array({ { { "op", "delete" }, { "ref", "nope" } } }));
    f.RequireNoChange(undef, before, f.Undoable());
    REQUIRE(undef.code == 400);
    auto dup = EditR(f, json::array({ AddOp("Grid", "On", 5000, 6000, { { "ref", "x" } }), AddOp("Grid", "On", 7000, 8000, { { "ref", "x" } }) }));
    f.RequireNoChange(dup, before, f.Undoable());
}

TEST_CASE("editEffects: layer auto packs into the topmost layer where it fits", "[automation][batch]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 0, 1000);
    f.Seed("Grid", 1, "On", 2000, 3000);
    auto r = EditR(f, json::array({ AddOp("Grid", "On", 500, 1500, { { "layer", "auto" } }),   // 0 busy, 1 free
                                    AddOp("Grid", "On", 2500, 2800, { { "layer", "auto" } }),  // 0 free
                                    AddOp("Grid", "On", 600, 700, { { "layer", "auto" } }),    // 0 busy, 1 busy (500-1500) -> new
                                    AddOp("Grid", "On", 600, 700, { { "layer", "auto" } }) })); // new layer 2 busy -> layer 3
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    const json& res = r.body["results"];
    REQUIRE(res[0]["layer"] == 1);
    REQUIRE(res[1]["layer"] == 0);
    REQUIRE(res[2]["layer"] == 2);
    REQUIRE(res[3]["layer"] == 3);
    REQUIRE(f.se.GetElement("Grid")->GetEffectLayerCount() == 4);
}

TEST_CASE("editEffects: update merges, replaces and removes null keys", "[automation][batch]") {
    AutoFixture f;
    Effect* e = f.Seed("Grid", 0, "Bars", 1000, 2000, "E_SLIDER_Bars_BarCount=4,E_CHOICE_Bars_Direction=up,E_CHECKBOX_Bars_Highlight=1",
                       "C_BUTTON_Palette1=#ff0000,C_CHECKBOX_Palette1=1,C_BUTTON_Palette2=#00ff00,C_CHECKBOX_Palette2=1");
    const std::string uid = Uid(e);

    auto r = EditR(f, json::array({ { { "op", "update" }, { "uid", uid }, { "settings", { { "E_SLIDER_Bars_BarCount", "6" }, { "E_CHOICE_Bars_Direction", nullptr } } },
                                      { "palette", { { "C_BUTTON_Palette1", "#0000FF" } } } } }));
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    e = ByUid(f, uid);
    REQUIRE(e->GetSettings().Get("E_SLIDER_Bars_BarCount", "") == "6");
    REQUIRE_FALSE(e->GetSettings().Contains("E_CHOICE_Bars_Direction"));
    REQUIRE(e->GetSettings().Get("E_CHECKBOX_Bars_Highlight", "") == "1");
    REQUIRE(e->GetPaletteMap().Get("C_BUTTON_Palette1", "") == "#0000FF");
    REQUIRE(e->GetPaletteMap().Get("C_BUTTON_Palette2", "") == "#00ff00");

    r = EditR(f, json::array({ { { "op", "update" }, { "uid", uid }, { "replace", true }, { "settings", { { "E_SLIDER_Bars_BarCount", "2" } } } } }));
    REQUIRE(r.code == 200);
    e = ByUid(f, uid);
    REQUIRE(e->GetSettings().Get("E_SLIDER_Bars_BarCount", "") == "2");
    REQUIRE_FALSE(e->GetSettings().Contains("E_CHECKBOX_Bars_Highlight"));
    REQUIRE(e->GetPaletteMap().Contains("C_BUTTON_Palette2"));
}

TEST_CASE("editEffects: renaming the type keeps settings of the old type unless replace", "[automation][batch]") {
    AutoFixture f;
    Effect* e = f.Seed("Grid", 0, "Bars", 0, 1000, "E_SLIDER_Bars_BarCount=4");
    const std::string uid = Uid(e);
    auto r = EditR(f, json::array({ { { "op", "update" }, { "uid", uid }, { "name", "On" } } }));
    REQUIRE(r.code == 200);
    REQUIRE(ByUid(f, uid)->GetEffectName() == "On");
    REQUIRE(ByUid(f, uid)->GetSettings().Get("E_SLIDER_Bars_BarCount", "") == "4");
    auto bad = EditR(f, json::array({ { { "op", "update" }, { "uid", uid }, { "name", "NoSuchEffect" } } }));
    REQUIRE(bad.code == 400);
}

TEST_CASE("editEffects: move re-times in place and across rows", "[automation][batch]") {
    AutoFixture f;
    Effect* e = f.Seed("Grid", 0, "Bars", 1000, 2000, "E_SLIDER_Bars_BarCount=4", "C_BUTTON_Palette1=#ff0000,C_CHECKBOX_Palette1=1");
    const std::string uid = Uid(e);

    auto r = EditR(f, json::array({ { { "op", "move" }, { "uid", uid }, { "start", 3000 } } }));
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["results"][0]["uid"] == uid);
    REQUIRE(r.body["results"][0]["start"] == 3000);
    REQUIRE(r.body["results"][0]["end"] == 4000);

    r = EditR(f, json::array({ { { "op", "move" }, { "uid", uid }, { "row", "Line" }, { "layer", 1 }, { "start", 5000 }, { "end", 5500 } } }));
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    const json& m = r.body["results"][0];
    REQUIRE(m["oldUid"] == uid);
    REQUIRE(m["uid"] != uid);
    REQUIRE(m["row"] == "Line");
    REQUIRE(m["layer"] == 1);
    REQUIRE(ByUid(f, uid) == nullptr);
    Effect* moved = ByUid(f, m["uid"]);
    REQUIRE(moved->GetEffectName() == "Bars");
    REQUIRE(moved->GetSettings().Get("E_SLIDER_Bars_BarCount", "") == "4");
    REQUIRE(moved->GetPaletteMap().Get("C_BUTTON_Palette1", "") == "#ff0000");
    REQUIRE(CountEffects(f, "Grid", 0) == 0);

    SECTION("a ref follows the move") {
        auto r2 = EditR(f, json::array({ AddOp("Grid", "On", 0, 500, { { "ref", "r" } }),
                                         { { "op", "move" }, { "ref", "r" }, { "row", "Line" } },
                                         { { "op", "update" }, { "ref", "r" }, { "name", "Bars" } } }));
        INFO(r2.body.dump());
        REQUIRE(r2.code == 200);
        REQUIRE(r2.body["results"][2]["row"] == "Line");
        REQUIRE(r2.body["results"][2]["name"] == "Bars");
    }
}

TEST_CASE("editEffects: delete, setRenderDisabled, setLocked and the lock rules", "[automation][batch]") {
    AutoFixture f;
    Effect* a = f.Seed("Grid", 0, "On", 0, 1000);
    Effect* b = f.Seed("Grid", 0, "On", 1000, 2000);
    const std::string ua = Uid(a), ub = Uid(b);

    auto r = EditR(f, json::array({ { { "op", "setRenderDisabled" }, { "uid", ua }, { "value", true } }, { { "op", "setLocked" }, { "uid", ub } } }));
    REQUIRE(r.code == 200);
    REQUIRE(ByUid(f, ua)->IsEffectRenderDisabled());
    REQUIRE(ByUid(f, ub)->IsLocked());

    const std::string before = f.Describe();
    const auto undo = f.Undoable();
    for (const char* op : { "update", "move", "delete" }) {
        json o = { { "op", op }, { "uid", ub } };
        if (std::string(op) == "update") o["settings"] = { { "E_X", "1" } };
        if (std::string(op) == "move") o["start"] = 5000;
        auto fail = EditR(f, json::array({ o }));
        INFO(op);
        f.RequireNoChange(fail, before, undo);
        REQUIRE(fail.code == 409);
    }

    r = EditR(f, json::array({ { { "op", "setLocked" }, { "uid", ub }, { "value", false } }, { { "op", "delete" }, { "uid", ub } } }));
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(ByUid(f, ub) == nullptr);
    REQUIRE(CountEffects(f, "Grid", 0) == 1);
}

TEST_CASE("editEffects: onOverlap error, skip and trim", "[automation][batch]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 1000, 2000);

    SECTION("error is the default and leaves nothing behind") {
        const std::string before = f.Describe();
        const auto undo = f.Undoable();
        auto r = EditR(f, json::array({ AddOp("Grid", "Bars", 3000, 4000), AddOp("Grid", "Bars", 1500, 2500) }));
        f.RequireNoChange(r, before, undo);
        REQUIRE(r.code == 409);
        REQUIRE(r.body["failedOp"] == 1);
    }
    SECTION("skip leaves that op out") {
        auto r = EditR(f, json::array({ AddOp("Grid", "Bars", 1500, 2500), AddOp("Grid", "Bars", 3000, 4000) }), { { "onOverlap", "skip" } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        REQUIRE(r.body["results"][0]["skipped"] == "overlap");
        REQUIRE(r.body["results"][1].contains("uid"));
        REQUIRE(CountEffects(f, "Grid", 0) == 2);
    }
    SECTION("trim clears the window first") {
        auto r = EditR(f, json::array({ AddOp("Grid", "Bars", 1500, 2500) }), { { "onOverlap", "trim" } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        Element* el = f.se.GetElement("Grid");
        REQUIRE(el->GetEffectLayer(0)->GetEffectCount() == 2);
        REQUIRE(el->GetEffectLayer(0)->GetEffect(0)->GetEndTimeMS() == 1500);
        REQUIRE(f.Undo().UndoLastStep());
        REQUIRE(el->GetEffectLayer(0)->GetEffectCount() == 1);
        REQUIRE(el->GetEffectLayer(0)->GetEffect(0)->GetEndTimeMS() == 2000);
    }
    SECTION("trim refuses before cutting anything when a locked effect is in the window") {
        // Unlocked 1000-2000 (seeded above) and locked 2500-3000, both under 1500-2800.
        f.Seed("Grid", 0, "On", 2500, 3000, "X_Effect_Locked=True");
        auto r = EditR(f, json::array({ AddOp("Grid", "Bars", 1500, 2800) }), { { "onOverlap", "trim" }, { "atomic", false } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        REQUIRE(r.body["results"][0].contains("error"));
        Element* el = f.se.GetElement("Grid");
        REQUIRE(el->GetEffectLayer(0)->GetEffectCount() == 2);
        CHECK(el->GetEffectLayer(0)->GetEffect(0)->GetEndTimeMS() == 2000);
    }
    SECTION("a time update that would overlap follows onOverlap") {
        Effect* other = f.Seed("Grid", 0, "On", 3000, 4000);
        auto r = EditR(f, json::array({ { { "op", "update" }, { "uid", Uid(other) }, { "start", 1500 } } }));
        REQUIRE(r.code == 409);
        r = EditR(f, json::array({ { { "op", "update" }, { "uid", Uid(other) }, { "start", 1500 } } }), { { "onOverlap", "skip" } });
        REQUIRE(r.code == 200);
        REQUIRE(r.body["results"][0]["skipped"] == "overlap");
        REQUIRE(ByUid(f, Uid(other))->GetStartTimeMS() == 3000);
    }
}

TEST_CASE("editEffects: atomic failure rolls back everything", "[automation][batch]") {
    AutoFixture f;
    Effect* locked = f.Seed("Grid", 0, "On", 0, 1000, "X_Effect_Locked=True");
    const std::string before = f.Describe();
    const auto undo = f.Undoable();

    SECTION("static failure: unknown row in a later op") {
        auto r = EditR(f, json::array({ AddOp("Grid", "On", 2000, 3000), AddOp("Nope", "On", 0, 100) }));
        f.RequireNoChange(r, before, undo);
        REQUIRE(r.code == 404);
    }
    SECTION("runtime failure after earlier ops applied (including a new layer)") {
        auto r = EditR(f, json::array({ AddOp("Grid", "On", 2000, 3000, { { "layer", 3 } }),
                                        AddOp("Line", "Bars", 0, 1000),
                                        { { "op", "delete" }, { "uid", Uid(locked) } } }));
        f.RequireNoChange(r, before, undo);
        REQUIRE(r.code == 409);
        REQUIRE(r.body["failedOp"] == 2);
        REQUIRE(f.se.GetElement("Grid")->GetEffectLayerCount() == 1);
    }
    SECTION("argument errors") {
        for (json bad : { json{ { "op", "frobnicate" } }, json{ { "op", "add" }, { "row", "Grid" }, { "name", "On" }, { "start", 1000 }, { "end", 1000 } },
                          json{ { "op", "add" }, { "row", "Grid" }, { "name", "On" }, { "start", -5 }, { "end", 100 } },
                          json{ { "op", "add" }, { "row", "Grid" }, { "name", "Nonsense" }, { "start", 0 }, { "end", 100 } },
                          json{ { "op", "update" }, { "uid", "99999999" } }, json{ { "op", "update" } },
                          json{ { "op", "add" }, { "row", "Grid" }, { "name", "On" }, { "start", 0 }, { "end", 100 }, { "layer", -1 } } }) {
            INFO(bad.dump());
            auto r = EditR(f, json::array({ AddOp("Grid", "On", 2000, 3000), bad }));
            f.RequireNoChange(r, before, undo);
        }
        REQUIRE(f.Run("editEffects", json::object()).code == 400);
        REQUIRE(f.Run("editEffects", { { "ops", json::array() } }).code == 400);
        REQUIRE(f.Run("editEffects", { { "ops", json::array({ AddOp("Grid", "On", 5000, 6000) }) }, { "onOverlap", "allow" } }).code == 400);
        REQUIRE(f.host.afterEdits == 0);
    }
}

TEST_CASE("editEffects: atomic:false applies what it can and reports the rest", "[automation][batch]") {
    AutoFixture f;
    Effect* locked = f.Seed("Grid", 0, "On", 0, 1000, "X_Effect_Locked=True");
    auto r = EditR(f, json::array({ AddOp("Grid", "On", 2000, 3000), { { "op", "delete" }, { "uid", Uid(locked) } }, AddOp("Grid", "On", 4000, 5000) }),
                   { { "atomic", false } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    const json& res = r.body["results"];
    REQUIRE(res[0].contains("uid"));
    REQUIRE(res[1].contains("error"));
    REQUIRE(res[1]["res"] == 409);
    REQUIRE(res[2].contains("uid"));
    REQUIRE(CountEffects(f, "Grid", 0) == 3);
    REQUIRE(f.Undo().UndoLastStep());
    REQUIRE(CountEffects(f, "Grid", 0) == 1);
}

TEST_CASE("editEffects: one call is one undo step that fully reverts", "[automation][batch]") {
    AutoFixture f;
    Effect* e = f.Seed("Grid", 0, "Bars", 1000, 2000, "E_SLIDER_Bars_BarCount=4");
    Effect* d = f.Seed("Line", 0, "On", 0, 500);
    const std::string before = f.Describe();
    f.Undo().CreateUndoStep();
    REQUIRE_FALSE(f.Undo().CanUndo());

    auto r = EditR(f, json::array({ AddOp("Grid", "On", 3000, 4000, { { "layer", 2 } }), AddOp("Line", "Bars", 600, 900, { { "layer", "auto" } }),
                                    { { "op", "update" }, { "uid", Uid(e) }, { "settings", { { "E_SLIDER_Bars_BarCount", "9" } } }, { "start", 1100 } },
                                    { { "op", "move" }, { "uid", Uid(e) }, { "row", "Line" }, { "layer", 1 } },
                                    { { "op", "delete" }, { "uid", Uid(d) } } }),
                   { { "label", "Big edit" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(f.Describe() != before);
    REQUIRE(f.Undoable().label == "Undo: Big edit");
    REQUIRE(f.Undo().UndoLastStep());
    REQUIRE(f.Describe() == before);
    REQUIRE_FALSE(f.Undo().CanUndo());
    REQUIRE(f.Undo().RedoLastStep());
    REQUIRE(f.Describe() != before);
}

TEST_CASE("editEffects: a collab client may edit but not add, delete or re-home effects", "[automation][batch]") {
    AutoFixture f;
    Effect* e = f.Seed("Grid", 0, "Bars", 1000, 2000);
    f.host.collabClient = true;
    const std::string uid = Uid(e);
    const std::string before = f.Describe();
    const auto undo = f.Undoable();

    for (json op : { AddOp("Grid", "On", 5000, 6000), json{ { "op", "delete" }, { "uid", uid } }, json{ { "op", "move" }, { "uid", uid }, { "row", "Line" } },
                     json{ { "op", "move" }, { "uid", uid }, { "layer", 1 } }, json{ { "op", "move" }, { "uid", uid }, { "layer", "auto" } },
                     json{ { "op", "update" }, { "uid", uid }, { "start", 500 }, { "onOverlap", "trim" } } }) {
        INFO(op.dump());
        auto r = EditR(f, json::array({ op }));
        f.RequireNoChange(r, before, undo);
        REQUIRE(r.code == 409);
    }

    auto ok = EditR(f, json::array({ { { "op", "update" }, { "uid", uid }, { "settings", { { "E_SLIDER_Bars_BarCount", "7" } } }, { "palette", { { "C_BUTTON_Palette1", "#00FF00" } } }, { "start", 1500 } },
                                     { { "op", "move" }, { "uid", uid }, { "start", 2000 } },
                                     { { "op", "move" }, { "uid", uid }, { "row", "Grid" }, { "layer", 0 }, { "start", 2500 } },
                                     { { "op", "setLocked" }, { "uid", uid }, { "value", false } },
                                     { { "op", "setRenderDisabled" }, { "uid", uid } } }));
    INFO(ok.body.dump());
    REQUIRE(ok.code == 200);
    REQUIRE(ByUid(f, uid)->GetStartTimeMS() == 2500);
}

TEST_CASE("editEffects: effects on submodel and timing rows", "[automation][batch]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    auto r = EditR(f, json::array({ AddOp("Grid/Top", "On", 0, 500), AddOp("Beats", "1", 0, 500) }));
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["results"][0]["row"] == "Grid/Top");
    REQUIRE(r.body["results"][1]["row"] == "Beats");
    auto bad = EditR(f, json::array({ { { "op", "move" }, { "uid", r.body["results"][1]["uid"] }, { "row", "Grid" } } }));
    REQUIRE(bad.code == 400);
}

TEST_CASE("editEffects: 2000 adds in one call stay fast and make one undo step", "[automation][batch]") {
    AutoFixture f;
    f.Undo().CreateUndoStep();
    json ops = json::array();
    for (int i = 0; i < 2000; ++i) {
        ops.push_back(AddOp(i % 2 ? "Grid" : "Line", "On", i * 25, i * 25 + 25, { { "layer", "auto" } }));
    }
    const auto t0 = std::chrono::steady_clock::now();
    auto r = EditR(f, ops);
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    INFO("took " << secs << "s " << r.body.dump().substr(0, 300));
    REQUIRE(r.code == 200);
    REQUIRE(r.body["results"].size() == 2000);
    REQUIRE(CountEffects(f, "Grid", 0) + CountEffects(f, "Line", 0) == 2000);
    REQUIRE(f.host.afterEdits == 1);
    REQUIRE(secs < 30.0);
    REQUIRE(f.Undo().UndoLastStep());
    REQUIRE(CountEffects(f, "Grid", 0) == 0);
    REQUIRE(f.Undoable().canUndo == false);
}

TEST_CASE("editEffects: over 20000 ops is refused", "[automation][batch]") {
    AutoFixture f;
    json ops = json::array();
    for (int i = 0; i < 20001; ++i) ops.push_back({ { "op", "delete" }, { "uid", "1" } });
    REQUIRE(EditR(f, ops).code == 400);
}

TEST_CASE("undo, redo and getUndoState", "[automation][batch]") {
    AutoFixture f;
    f.Undo().CreateUndoStep();
    auto s0 = f.Run("getUndoState").body;
    REQUIRE(s0["canUndo"] == false);
    REQUIRE(s0["canRedo"] == false);
    REQUIRE(f.Run("undo").code == 409);
    REQUIRE(f.Run("redo").code == 409);

    REQUIRE(EditR(f, json::array({ AddOp("Grid", "On", 0, 500) }), { { "label", "First" } }).code == 200);
    REQUIRE(EditR(f, json::array({ AddOp("Grid", "On", 1000, 1500) }), { { "label", "Second" } }).code == 200);
    auto s1 = f.Run("getUndoState").body;
    REQUIRE(s1["canUndo"] == true);
    REQUIRE(s1["undoLabel"] == "Second");
    REQUIRE(s1["canRedo"] == false);

    const int calls = f.host.undoRedoCalls;
    auto u = f.Run("undo");
    INFO(u.body.dump());
    REQUIRE(u.code == 200);
    REQUIRE(u.body["undone"] == json::array({ "Second" }));
    REQUIRE(u.body["undoLabel"] == "First");
    REQUIRE(u.body["canRedo"] == true);
    REQUIRE(u.body["redoLabel"] == "Second");
    REQUIRE(f.host.undoRedoCalls == calls + 1);
    REQUIRE(CountEffects(f, "Grid", 0) == 1);

    auto rd = f.Run("redo");
    REQUIRE(rd.code == 200);
    REQUIRE(rd.body["redone"] == json::array({ "Second" }));
    REQUIRE(CountEffects(f, "Grid", 0) == 2);

    auto two = f.Run("undo", { { "steps", 5 } });
    REQUIRE(two.code == 200);
    REQUIRE(two.body["undone"] == json::array({ "Second", "First" }));
    REQUIRE(two.body["canUndo"] == false);
    REQUIRE(CountEffects(f, "Grid", 0) == 0);

    auto redo2 = f.Run("redo", { { "steps", 2 } });
    REQUIRE(redo2.body["redone"] == json::array({ "First", "Second" }));
    REQUIRE(f.Run("undo", { { "steps", 0 } }).code == 400);
    f.host.open = false;
    REQUIRE(f.Run("undo").code == 503);
}

TEST_CASE("editEffects: a failed edit leaves the user's redo list", "[automation][batch]") {
    AutoFixture f;
    auto added = EditR(f, json::array({ AddOp("Grid", "On", 0, 1000) }));
    REQUIRE(added.code == 200);
    REQUIRE(f.Undo().UndoLastStep());
    REQUIRE(f.Undo().CanRedo());
    const std::string before = f.Describe();

    // The first op applies, the second fails: the batch rolls back.
    auto r = EditR(f, json::array({ AddOp("Grid", "Bars", 2000, 3000), AddOp("Grid", "Bars", 2500, 3500) }));
    REQUIRE(r.code == 409);
    CHECK(f.Describe() == before);
    REQUIRE(f.Undo().CanRedo());
    REQUIRE(f.Undo().RedoLastStep());
    CHECK(CountEffects(f, "Grid", 0) == 1);
}

TEST_CASE("editEffects: edits wait while the user is mid-gesture", "[automation][batch]") {
    AutoFixture f;
    CommandExecutor& exec = f.se.GetCommandExecutor();
    const std::string before = f.Describe();
    {
        ScopedCommandBatch drag(exec, "Drag");
        auto r = EditR(f, json::array({ AddOp("Grid", "On", 0, 1000) }));
        INFO(r.body.dump());
        CHECK(r.code == 503);
        CHECK(f.Describe() == before);
        // Reads still answer.
        CHECK(f.Run("getRows").code == 200);
    }
    exec.BeginPreview();
    CHECK(EditR(f, json::array({ AddOp("Grid", "On", 0, 1000) })).code == 503);
    exec.CancelPreview();
    CHECK(f.Describe() == before);
    CHECK(EditR(f, json::array({ AddOp("Grid", "On", 0, 1000) })).code == 200);
}

TEST_CASE("editEffects: a throw inside an edit is rolled back", "[automation][batch]") {
    AutoFixture f;
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    auto r = SeqAuto::RunEdit(f.host, "Boom", true, [&]() -> SeqAutomationResult {
        f.se.GetCommandExecutor().AddEffect(f.se.GetElement("Grid")->GetEffectLayer(0), "On", "", "", 0, 1000, 0, false);
        throw std::runtime_error("bad file name");
    });
    INFO(r.body.dump());
    CHECK(r.code == 500);
    CHECK(f.Describe() == before);
    CHECK(f.Undoable() == undoBefore);
}

TEST_CASE("editEffects: a rollback that can't undo says the sequence may be changed", "[automation][batch]") {
    AutoFixture f;
    SeqAutomationResult r = SeqAuto::Refused("The window overlaps a locked effect.");
    REQUIRE_FALSE(f.Undo().CanUndo());
    CHECK_FALSE(SeqAuto::RollBackLastStep(f.host, false, r));
    INFO(r.body.dump());
    CHECK(r.code == 500);
    CHECK(r.body["msg"].get<std::string>().find("partly changed") != std::string::npos);
    CHECK(r.body["rollbackFailed"] == true);
}

TEST_CASE("editEffects: a failed edit doesn't push the user's oldest step out of a capped history", "[automation][batch]") {
    AutoFixture f;
    f.Undo().SetMaxSteps(2);
    REQUIRE(EditR(f, json::array({ AddOp("Grid", "On", 0, 500) })).code == 200);
    REQUIRE(EditR(f, json::array({ AddOp("Grid", "On", 500, 1000) })).code == 200);
    auto bad = EditR(f, json::array({ AddOp("Line", "On", 0, 500), AddOp("Line", "On", 100, 400) }));
    INFO(bad.body.dump());
    REQUIRE(bad.code >= 400);
    CHECK(f.Undo().GetMaxSteps() == 2);
    int steps = 0;
    while (f.Undo().CanUndo() && f.Undo().UndoLastStep()) ++steps;
    CHECK(steps == 2);
}

TEST_CASE("editEffects: times near the int limit don't wrap negative", "[automation][batch]") {
    AutoFixture f;
    Effect* e = f.Seed("Grid", 0, "On", 0, 1000);
    const std::string before = f.Describe();
    auto r = EditR(f, json::array({ { { "op", "move" }, { "uid", Uid(e) }, { "start", 2147483640LL } } }));
    INFO(r.body.dump());
    CHECK(r.code == 400);
    CHECK(f.Describe() == before);
    CHECK(SeqAuto::SnapMS(f.host, 2147483640LL) > 0);
    CHECK(SeqAuto::SnapMS(f.host, -2147483640LL) < 0);
}

TEST_CASE("editEffects: a move by ref can't cross between timing tracks and model rows", "[automation][batch]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    const std::string before = f.Describe();
    auto r = EditR(f, json::array({ { { "op", "add" }, { "row", "Beats" }, { "name", "verse" }, { "start", 0 }, { "end", 500 }, { "ref", "m" } },
                                    { { "op", "move" }, { "ref", "m" }, { "row", "Grid" } } }));
    INFO(r.body.dump());
    CHECK(r.code == 400);
    CHECK(f.Describe() == before);
}
