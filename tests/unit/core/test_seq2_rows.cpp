#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <iterator>
#include <list>

#include "models/Model.h"
#include "models/ModelManager.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/HeadlessRenderContext.h"
#include "render/SequenceElements.h"

#include <pugixml.hpp>

#include <string>
#include <vector>

namespace {

// A sequence over a real layout: a 3-strand matrix with a submodel, a line and a
// group holding the line and the matrix submodel.
struct RowFixture {
    HeadlessRenderContext ctx;
    SequenceElements& se;
    ModelElement* mat = nullptr;
    ModelElement* line = nullptr;
    ModelElement* grp = nullptr;
    TimingElement* t1 = nullptr;
    TimingElement* t2 = nullptr;

    RowFixture() : se(ctx.GetSequenceElements()) {
        se.SetViewsManager(&ctx._sequenceViewManager);
        Add("<model name=\"Mat\" DisplayAs=\"Horiz Matrix\" NumStrings=\"1\" NodesPerString=\"12\" StrandsPerString=\"3\" StringType=\"RGB Nodes\" StartChannel=\"1\">"
            "<subModel name=\"Sub\" layout=\"horizontal\" type=\"ranges\" bufferstyle=\"Default\" line0=\"1-4\"/></model>");
        Add("<model name=\"Line\" DisplayAs=\"Single Line\" NumStrings=\"1\" NodesPerString=\"5\" StringType=\"RGB Nodes\" StartChannel=\"100\"/>");
        Add("<modelGroup name=\"G\" models=\"Line,Mat/Sub\"/>");
        ctx.AllModels.RecalcStartChannels();
        t1 = dynamic_cast<TimingElement*>(se.AddElement("T1", "timing", true, false, true, false, false));
        t1->AddEffectLayer();
        t2 = dynamic_cast<TimingElement*>(se.AddElement("T2", "timing", true, true, false, false, false));
        t2->AddEffectLayer();
        t2->AddEffectLayer();
        mat = dynamic_cast<ModelElement*>(se.AddElement("Mat", "model", true, false, true, false, false));
        grp = dynamic_cast<ModelElement*>(se.AddElement("G", "model", true, false, true, false, false));
        line = dynamic_cast<ModelElement*>(se.AddElement("Line", "model", true, false, true, false, false));
        for (auto* m : { mat, grp, line }) {
            if (m->GetEffectLayerCount() == 0) m->AddEffectLayer();
        }
    }
    void Add(const std::string& xml) {
        pugi::xml_document doc;
        REQUIRE(doc.load_string(xml.c_str()));
        REQUIRE(ctx.AllModels.createAndAddModel(doc.first_child(), 100, 100) != nullptr);
    }
    std::vector<std::string> Names() {
        std::vector<std::string> n;
        for (int i = 0; i < se.GetRowInformationSize(); ++i) n.push_back(se.GetRowInformation(i)->displayName);
        return n;
    }
};

Effect* Add(EffectLayer* l, const std::string& name, int s, int e, const std::string& settings = "") {
    return l->AddEffect(0, name, settings, "", s, e, 0, false);
}
} // namespace

TEST_CASE("Rows of a model expand into submodels, strands and nodes", "[seq2][rows]") {
    RowFixture f;
    f.se.PopulateRowInformation();
    REQUIRE(f.mat->GetStrandCount() == 3);
    REQUIRE(f.mat->GetSubModelCount() == 1);
    // collapsed timing T2 takes one row
    CHECK(f.se.GetNumberOfTimingRows() == 2);
    CHECK(f.se.HasPapagayoTiming());
    const int baseRows = f.se.GetRowInformationSize();

    f.mat->ShowStrands(true);
    f.mat->ShowSubModels(true);
    f.mat->GetStrand(1)->ShowNodes(true);
    f.se.PopulateRowInformation();
    // + submodel + 3 strands + 4 nodes of strand 1
    CHECK(f.se.GetRowInformationSize() == baseRows + 1 + 3 + 4);

    int subRow = -1, strandRow = -1, nodeRow = -1;
    for (int i = 0; i < f.se.GetRowInformationSize(); ++i) {
        auto* r = f.se.GetRowInformation(i);
        if (r->element->GetType() == ElementType::ELEMENT_TYPE_SUBMODEL && subRow < 0) subRow = i;
        if (r->element == f.mat->GetStrand(1) && r->nodeIndex == -1 && strandRow < 0) strandRow = i;
        if (r->element == f.mat->GetStrand(1) && r->nodeIndex == 2) nodeRow = i;
    }
    REQUIRE(subRow >= 0);
    REQUIRE(strandRow >= 0);
    REQUIRE(nodeRow >= 0);
    CHECK(f.se.GetRowInformation(subRow)->nestDepth == 1);
    CHECK(f.se.GetRowInformation(strandRow)->strandIndex == 1);
    CHECK(f.se.GetRowInformation(nodeRow)->nestDepth == 2);
    CHECK(f.se.GetEffectLayer(subRow) == f.mat->GetSubModel("Sub")->GetEffectLayer(0));
    CHECK(f.se.GetEffectLayer(strandRow) == f.mat->GetStrand(1)->GetEffectLayer(0));
    CHECK(f.se.GetEffectLayer(nodeRow) == f.mat->GetStrand(1)->GetNodeLayer(2));
    CHECK(f.se.GetEffectLayer(-1) == nullptr);
    CHECK(f.se.GetEffectLayer(nullptr) == nullptr);

    // strands only
    f.mat->ShowSubModels(false);
    f.se.PopulateRowInformation();
    CHECK(f.se.GetRowInformationSize() == baseRows + 3 + 4);
    // a collapsed strand shows a single row
    f.mat->GetStrand(1)->ShowNodes(false);
    f.mat->GetStrand(0)->SetCollapsed(true);
    f.mat->GetStrand(0)->AddEffectLayer();
    f.se.PopulateRowInformation();
    CHECK(f.se.GetRowInformationSize() == baseRows + 3);
}

TEST_CASE("Unused submodels can be hidden once the model has effects", "[seq2][rows]") {
    RowFixture f;
    f.mat->ShowSubModels(true);
    f.se.SetHideUnusedSubmodels(true);
    f.se.PopulateRowInformation();
    const int withSub = f.se.GetRowInformationSize();
    Add(f.mat->GetEffectLayer(0), "On", 0, 100);
    f.se.PopulateRowInformation();
    CHECK(f.se.GetRowInformationSize() == withSub - 1);
    Add(f.mat->GetSubModel("Sub")->GetEffectLayer(0), "On", 0, 100);
    f.se.PopulateRowInformation();
    CHECK(f.se.GetRowInformationSize() == withSub);
    CHECK(f.se.GetHideUnusedSubmodels());
}

TEST_CASE("A group shown with strands lists its members nested", "[seq2][rows]") {
    RowFixture f;
    f.grp->ShowStrands(true);
    f.se.PopulateRowInformation();
    auto n = f.Names();
    auto g = std::find(n.begin(), n.end(), "G");
    REQUIRE(g != n.end());
    REQUIRE(std::next(g) != n.end());
    CHECK(*std::next(g) == "Line");
    CHECK(*std::next(g, 2) == "Mat/Sub");
    int gi = (int)std::distance(n.begin(), g);
    CHECK(f.se.GetRowInformation(gi + 1)->nestDepth == 1);
    CHECK(f.se.GetRowInformation(gi + 1)->submodel);
    CHECK(f.se.GetRowInformation(gi + 2)->nestDepth == 1);

    // a collapsed submodel inside the group still shows one row
    f.mat->GetSubModel("Sub")->SetCollapsed(true);
    f.mat->GetSubModel("Sub")->AddEffectLayer();
    f.se.PopulateRowInformation();
    CHECK(f.Names().size() == n.size());
}

TEST_CASE("Visible rows scroll the model rows under the timing rows", "[seq2][rows]") {
    RowFixture f;
    f.mat->ShowStrands(true);
    f.se.PopulateRowInformation();
    const int total = f.se.GetRowInformationSize();
    REQUIRE(total == 2 + 1 + 3 + 1 + 1);
    f.se.SetMaxRowsDisplayed(5);
    f.se.PopulateVisibleRowInformation();
    CHECK(f.se.GetVisibleRowInformationSize() == 5);

    CHECK(f.se.SetFirstVisibleModelRow(2) == 2);
    CHECK(f.se.GetFirstVisibleModelRow() == 2);
    // the last model rows are as far as it scrolls
    f.se.SetFirstVisibleModelRow(100);
    CHECK(f.se.GetFirstVisibleModelRow() == (total - 2) - (5 - 2));
    // timing rows always come first
    CHECK(f.se.GetVisibleRowInformation(0)->element == f.t1);
    auto* r3 = f.se.GetVisibleRowInformationFromRow(3);
    REQUIRE(r3 != nullptr);
    CHECK(r3->RowNumber == 3);
    CHECK(f.se.GetVisibleRowInformationFromRow(99) == nullptr);
    CHECK(f.se.GetRowInformationFromRow(4) == f.se.GetRowInformation(4));
    CHECK(f.se.GetRowInformationFromRow(-5) == nullptr);
    CHECK(f.se.GetVisibleRowInformation(99) == nullptr);

    // everything fits: back to the top
    f.se.SetMaxRowsDisplayed(50);
    f.se.SetFirstVisibleModelRow(3);
    CHECK(f.se.GetFirstVisibleModelRow() == 0);
}

TEST_CASE("Timing rows scroll on their own when there are more than fit", "[seq2][rows]") {
    RowFixture f;
    // T1 and T2 (collapsed) take two rows, so T1 to T12 take 12
    for (int i = 3; i <= 12; ++i) {
        auto* t = f.se.AddElement("T" + std::to_string(i), "timing", true, true, false, false, false);
        if (t->GetEffectLayerCount() == 0) t->AddEffectLayer();
    }
    f.mat->ShowStrands(true);
    f.se.PopulateRowInformation();
    const int models = 6;
    auto shown = [&] {
        std::string s;
        for (int i = 0; i < f.se.GetNumberOfTimingRows(); ++i) s += f.se.GetRowInformation(i)->element->GetName() + " ";
        return s;
    };
    // whatever is shown, the rows are numbered without a gap and the models follow
    auto check = [&] {
        CHECK(f.se.GetTotalNumberOfModelRows() == models);
        CHECK(f.se.GetTotalNumberOfTimingRows() == 12);
        CHECK(f.se.GetAllRowInformationSize() == 12 + models);
        for (int i = 0; i < f.se.GetRowInformationSize(); ++i) CHECK(f.se.GetRowInformation(i)->Index == i);
        CHECK(f.se.GetRowInformation(f.se.GetNumberOfTimingRows())->element == f.mat);
        CHECK(f.se.GetAllRowInformation(12)->element == f.mat);
        CHECK(f.se.GetAllRowInformation(11)->element->GetName() == "T12");
        CHECK(f.se.GetAllRowInformation(12 + models) == nullptr);
    };

    // By default they are all pinned, and with room for 9 rows no model is in sight
    f.se.SetMaxRowsDisplayed(9);
    f.se.SetFirstVisibleModelRow(0);
    CHECK(f.se.GetNumberOfTimingRows() == 12);
    CHECK(f.se.GetMaxModelsDisplayed() < 0);
    check();

    f.se.SetTimingRowsDisplayed(SequenceElements::AUTO_TIMING_ROWS);
    CHECK(shown() == "T1 T2 T3 ");
    CHECK(f.se.GetMaxModelsDisplayed() == 6);
    CHECK(f.se.GetVisibleRowInformation(3)->element == f.mat);
    check();

    // T1 is active: it stays when the others scroll
    CHECK(f.se.SetFirstVisibleTimingRow(4) == 4);
    CHECK(shown() == "T1 T6 T7 ");
    CHECK(f.se.GetSelectedTimingRow() == 0);
    CHECK(f.se.GetVisibleEffectLayer(f.se.GetSelectedTimingRow()) == f.t1->GetEffectLayer(0));
    CHECK(f.se.SetFirstVisibleTimingRow(100) == 5);
    CHECK(shown() == "T1 T11 T12 ");
    check();

    // A track further down stays at the other edge
    f.t1->SetActive(false);
    f.se.GetTimingElement("T8")->SetActive(true);
    f.se.PopulateRowInformation();
    CHECK(shown() == "T8 T11 T12 ");
    f.se.SetFirstVisibleTimingRow(-3);
    CHECK(shown() == "T1 T2 T8 ");
    CHECK(f.se.GetSelectedTimingRow() == 2);
    f.se.SetFirstVisibleTimingRow(6);
    CHECK(shown() == "T7 T8 T9 ");
    CHECK(f.se.GetSelectedTimingRow() == 1);
    check();

    // No active track, no row kept
    f.se.GetTimingElement("T8")->SetActive(false);
    f.se.PopulateRowInformation();
    f.se.SetFirstVisibleTimingRow(0);
    CHECK(shown() == "T1 T2 T3 ");
    CHECK(f.se.GetSelectedTimingRow() == -1);

    // The number asked for, with room left for models, which stay where they were
    f.se.SetTimingRowsDisplayed(5);
    CHECK(f.se.GetNumberOfTimingRows() == 5);
    f.se.SetFirstVisibleModelRow(1);
    CHECK(f.se.GetFirstVisibleModelRow() == 1);
    f.se.SetTimingRowsDisplayed(50);
    CHECK(f.se.GetNumberOfTimingRows() == 6);
    CHECK(f.se.GetFirstVisibleModelRow() == 1);
    check();
    f.se.SetMaxRowsDisplayed(2);
    CHECK(f.se.GetNumberOfTimingRows() == 1);
    check();

    // One row would only ever show the active track
    f.se.SetMaxRowsDisplayed(9);
    f.se.SetTimingRowsDisplayed(1);
    CHECK(f.se.GetNumberOfTimingRows() == 2);
    check();

    // They all fit in a third
    f.se.SetTimingRowsDisplayed(SequenceElements::AUTO_TIMING_ROWS);
    f.se.SetMaxRowsDisplayed(40);
    CHECK(f.se.GetNumberOfTimingRows() == 12);
    CHECK(f.se.SetFirstVisibleTimingRow(3) == 0);
    check();
}

TEST_CASE("Folded timing rows leave the active track", "[seq2][rows]") {
    RowFixture f;
    f.se.PopulateRowInformation();
    f.se.SetMaxRowsDisplayed(20);
    f.se.SetFirstVisibleModelRow(0);
    f.se.SetTimingRowsFolded(true);
    CHECK(f.se.GetNumberOfTimingRows() == 1);
    CHECK(f.se.GetRowInformation(0)->element == f.t1);
    CHECK(f.se.GetSelectedTimingRow() == 0);
    CHECK(f.se.GetTotalNumberOfTimingRows() == 2);
    CHECK(f.se.SetFirstVisibleTimingRow(1) == 0);

    // with all of its layers
    f.t1->SetActive(false);
    f.t2->SetActive(true);
    f.t2->SetCollapsed(false);
    f.se.PopulateRowInformation();
    CHECK(f.se.GetNumberOfTimingRows() == f.t2->GetEffectLayerCount());
    CHECK(f.se.GetRowInformation(0)->element == f.t2);

    // Switched off it stays, as there is always one track to see
    f.t2->SetActive(false);
    f.se.PopulateRowInformation();
    CHECK(f.se.GetNumberOfTimingRows() == f.t2->GetEffectLayerCount());
    CHECK(f.se.GetRowInformation(0)->element == f.t2);
    CHECK(f.se.GetSelectedTimingRow() == -1);

    f.se.SetTimingRowsFolded(false);
    CHECK(f.se.GetNumberOfTimingRows() == f.se.GetTotalNumberOfTimingRows());
}

TEST_CASE("Selecting and unselecting everything reaches timing rows that are not shown", "[seq2][rows]") {
    RowFixture f;
    Effect* hidden = Add(f.t2->GetEffectLayer(0), "", 0, 100);
    Effect* onModel = Add(f.mat->GetEffectLayer(0), "On", 0, 100);
    f.se.PopulateRowInformation();
    f.se.SetMaxRowsDisplayed(20);
    f.se.SetTimingRowsFolded(true);
    REQUIRE(f.se.GetNumberOfTimingRows() == 1);
    f.se.SelectAllEffects();
    CHECK(hidden->GetSelected() != EFFECT_NOT_SELECTED);
    CHECK(onModel->GetSelected() != EFFECT_NOT_SELECTED);
    f.se.UnSelectAllEffects();
    CHECK(hidden->GetSelected() == EFFECT_NOT_SELECTED);
    CHECK(onModel->GetSelected() == EFFECT_NOT_SELECTED);
}

TEST_CASE("Selecting effects by visible rows and timing marks", "[seq2][rows]") {
    RowFixture f;
    Add(f.t1->GetEffectLayer(0), "", 0, 100);
    Add(f.t1->GetEffectLayer(0), "", 100, 300);
    Add(f.t1->GetEffectLayer(0), "", 300, 600);
    Add(f.mat->GetEffectLayer(0), "On", 50, 150);
    Add(f.mat->GetEffectLayer(0), "On", 400, 500);
    Add(f.line->GetEffectLayer(0), "On", 120, 280);
    f.se.PopulateRowInformation();
    f.se.SetMaxRowsDisplayed(20);
    f.se.PopulateVisibleRowInformation();
    REQUIRE(f.se.GetSelectedTimingRow() == 0);
    CHECK(f.se.GetNumberOfActiveTimingEffects() == 3);

    // marks 1..1 cover 100..300 on every model row
    CHECK(f.se.SelectEffectsInRowAndColumnRange(2, -1, 1, 1) == 2);
    f.se.UnSelectAllEffects();
    CHECK(f.se.SelectEffectsInRowAndColumnRange(2, -1, 1, 7) == 0);
    CHECK(f.se.SelectVisibleEffectsInRowAndTimeRange(2, 99, 0, 1000) == 3);
    CHECK(f.se.SelectVisibleEffectsInRowAndTimeRange(99, 100, 0, 1000) == 0);

    f.t1->SetActive(false);
    f.se.PopulateRowInformation();
    REQUIRE(f.se.GetSelectedTimingRow() == -1);
    CHECK(f.se.GetNumberOfActiveTimingEffects() == 0);
    CHECK(f.se.SelectEffectsInRowAndColumnRange(2, -1, 0, 1) == 0);
}

TEST_CASE("Renaming a timing track updates effects on every layer kind", "[seq2][rows]") {
    RowFixture f;
    const std::string s = "E_CHOICE_Faces_TimingTrack=T1";
    Effect* onModel = Add(f.mat->GetEffectLayer(0), "Faces", 0, 100, s);
    Effect* onSub = Add(f.mat->GetSubModel("Sub")->GetEffectLayer(0), "Faces", 0, 100, s);
    Effect* onStrand = Add(f.mat->GetStrand(0)->GetEffectLayer(0), "Faces", 0, 100, s);
    Effect* onNode = Add(f.mat->GetStrand(2)->GetNodeLayer(1, true), "Faces", 0, 100, s);
    Effect* other = Add(f.line->GetEffectLayer(0), "Faces", 0, 100, "E_CHOICE_Faces_TimingTrack=T2");
    f.se.RenameTimingTrack("T1", "Lyrics");
    for (auto* e : { onModel, onSub, onStrand, onNode }) {
        CHECK(e->GetSetting("E_CHOICE_Faces_TimingTrack") == "Lyrics");
    }
    CHECK(other->GetSetting("E_CHOICE_Faces_TimingTrack") == "T2");
    CHECK(f.se.GetMaxEffectEndTimeMS() == 100);
}

TEST_CASE("AddMissingModelsToSequence adds the parent of a submodel", "[seq2][rows]") {
    HeadlessRenderContext ctx;
    auto& se = ctx.GetSequenceElements();
    se.SetViewsManager(&ctx._sequenceViewManager);
    pugi::xml_document doc;
    REQUIRE(doc.load_string("<model name=\"Mat\" DisplayAs=\"Horiz Matrix\" NumStrings=\"1\" NodesPerString=\"8\" StrandsPerString=\"2\" StringType=\"RGB Nodes\" StartChannel=\"1\">"
                            "<subModel name=\"Sub\" layout=\"horizontal\" type=\"ranges\" bufferstyle=\"Default\" line0=\"1-4\"/></model>"));
    REQUIRE(ctx.AllModels.createAndAddModel(doc.first_child(), 100, 100) != nullptr);
    se.AddMissingModelsToSequence("Mat/Sub, missing", false);
    REQUIRE(se.GetElementCount() == 1);
    CHECK(se.GetElement((size_t)0)->GetName() == "Mat");
    CHECK_FALSE(se.GetElement((size_t)0)->GetVisible());
    se.AddMissingModelsToSequence("Mat");
    CHECK(se.GetElementCount() == 1);
    se.AddMissingModelsToSequence("");
    CHECK(se.GetElementCount() == 1);
}

TEST_CASE("Stored row numbers follow when the shown timing rows change", "[seq2][rows]") {
    RowFixture f;
    // T1 to T8, one row each
    for (int i = 3; i <= 8; ++i) {
        auto* t = f.se.AddElement("T" + std::to_string(i), "timing", true, true, false, false, false);
        if (t->GetEffectLayerCount() == 0) t->AddEffectLayer();
    }
    f.mat->ShowStrands(true);
    f.t1->SetActive(false);
    f.se.PopulateRowInformation();
    f.se.SetMaxRowsDisplayed(9);
    f.se.SetTimingRowsDisplayed(4);
    f.se.SetFirstVisibleModelRow(1);
    REQUIRE(f.se.GetNumberOfTimingRows() == 4);

    // every row number must keep meaning the same row
    auto name = [&](int row) { return f.se.GetRowInformation(row)->element->GetFullName() + "/" + std::to_string(f.se.GetRowInformation(row)->layerIndex) + "/" + std::to_string(f.se.GetRowInformation(row)->strandIndex); };
    std::vector<std::string> before;
    std::vector<int> visible; // index in the row information of each visible row
    int calls = 0;
    auto remember = [&] {
        before.clear();
        visible.clear();
        for (int i = 0; i < f.se.GetRowInformationSize(); ++i) before.push_back(name(i));
        for (size_t i = 0; i < f.se.GetVisibleRowInformationSize(); ++i) visible.push_back(f.se.GetVisibleRowInformation(i)->Index);
    };
    f.se.SetTimingRowsChanged([&](const SequenceElements::TimingRowsChange& change) {
        ++calls;
        CHECK(change.Row(-1) == -1);
        CHECK(change.VisibleRow(-1) == -1);
        for (int i = 0; i < (int)before.size(); ++i) {
            const int row = change.Row(i);
            if (row >= 0) {
                CHECK(name(row) == before[i]);
            } else {
                // only what is not shown any more
                for (int k = 0; k < f.se.GetRowInformationSize(); ++k) CHECK(name(k) != before[i]);
            }
        }
        for (int i = 0; i < (int)visible.size(); ++i) {
            const int row = change.VisibleRow(i);
            if (row >= 0 && row < (int)f.se.GetVisibleRowInformationSize()) {
                CHECK(name(f.se.GetVisibleRowInformation(row)->Index) == before[visible[i]]);
            } else {
                for (size_t k = 0; k < f.se.GetVisibleRowInformationSize(); ++k) CHECK(name(f.se.GetVisibleRowInformation(k)->Index) != before[visible[i]]);
            }
        }
    });
    remember();
    f.se.SetFirstVisibleTimingRow(2);
    CHECK(calls == 1);
    remember();
    f.se.SetFirstVisibleTimingRow(2);
    f.se.PopulateRowInformation();
    CHECK(calls == 1);
    f.se.SetTimingRowsDisplayed(2);
    CHECK(calls == 2);
    remember();
    f.se.SetTimingRowsFolded(true);
    CHECK(calls == 3);
    remember();
    f.se.SetTimingRowsFolded(false);
    remember();
    f.se.SetTimingRowsDisplayed(SequenceElements::AUTO_TIMING_ROWS);
    remember();
    f.se.SetMaxRowsDisplayed(30);
    CHECK(f.se.GetNumberOfTimingRows() == 8);
    CHECK(calls > 4);
}

TEST_CASE("A timing track can be scrolled into view", "[seq2][rows]") {
    RowFixture f;
    std::vector<Element*> tracks;
    for (int i = 3; i <= 10; ++i) {
        auto* t = f.se.AddElement("T" + std::to_string(i), "timing", true, true, false, false, false);
        if (t->GetEffectLayerCount() == 0) t->AddEffectLayer();
        tracks.push_back(t);
    }
    f.t1->SetActive(false);
    f.se.PopulateRowInformation();
    f.se.SetMaxRowsDisplayed(12);
    f.se.SetTimingRowsDisplayed(3);
    REQUIRE(f.se.GetNumberOfTimingRows() == 3);

    f.se.ShowTimingTrack(tracks[0]); // T3 is in view already
    CHECK(f.se.GetFirstVisibleTimingRow() == 0);
    f.se.ShowTimingTrack(tracks[2]);
    CHECK(f.se.GetFirstVisibleTimingRow() == 2);
    CHECK(f.se.GetFullTimingRow(2) == 4);
    f.se.ShowTimingTrack(f.t1);
    CHECK(f.se.GetFirstVisibleTimingRow() == 0);
    f.se.ShowTimingTrack(f.mat);
    CHECK(f.se.GetFirstVisibleTimingRow() == 0);
    CHECK(f.se.GetFullTimingRow(3) == -1);
    CHECK(f.se.GetFullTimingRow(-1) == -1);

    // more rows than fit: from its first one
    while (tracks[4]->GetEffectLayerCount() < 5) tracks[4]->AddEffectLayer();
    tracks[4]->SetCollapsed(false);
    f.se.PopulateRowInformation();
    f.se.ShowTimingTrack(tracks[4]);
    CHECK(f.se.GetRowInformation(0)->element == tracks[4]);
    CHECK(f.se.GetRowInformation(0)->layerIndex == 0);
    f.se.ShowTimingTrack(tracks[4], 4); // or that layer
    CHECK(f.se.GetRowInformation(0)->layerIndex == 2);
    f.se.ShowTimingTrack(tracks[4], 3); // in view already
    CHECK(f.se.GetRowInformation(0)->layerIndex == 2);
    f.se.ShowTimingTrack(tracks[4], 1);
    CHECK(f.se.GetRowInformation(0)->layerIndex == 1);

    // an active track kept at the edge still knows its place
    tracks[7]->SetCollapsed(true);
    dynamic_cast<TimingElement*>(tracks[7])->SetActive(true);
    f.se.PopulateRowInformation();
    f.se.SetFirstVisibleTimingRow(0);
    CHECK(f.se.GetRowInformation(2)->element == tracks[7]);
    CHECK(f.se.GetFullTimingRow(2) == f.se.GetTotalNumberOfTimingRows() - 1);
}

TEST_CASE("A timing track is not scrolled behind the active one", "[seq2][rows]") {
    RowFixture f;
    std::vector<Element*> tracks = { f.t1, f.t2 };
    for (int i = 3; i <= 12; ++i) {
        auto* t = f.se.AddElement("T" + std::to_string(i), "timing", true, true, false, false, false);
        if (t->GetEffectLayerCount() == 0) t->AddEffectLayer();
        tracks.push_back(t);
    }
    f.se.PopulateRowInformation();
    f.se.SetMaxRowsDisplayed(12);
    f.se.SetTimingRowsDisplayed(3);
    REQUIRE(f.se.GetNumberOfTimingRows() == 3);
    auto shown = [&] {
        std::string s;
        for (int i = 0; i < f.se.GetNumberOfTimingRows(); ++i) s += f.se.GetRowInformation(i)->element->GetName() + ":" + std::to_string(f.se.GetRowInformation(i)->layerIndex) + " ";
        return s;
    };

    SECTION("above it") {
        f.se.SetFirstVisibleTimingRow(9);
        f.se.ShowTimingTrack(tracks[4]);
        CHECK(shown() == "T1:0 T5:0 T6:0 ");
        f.se.ShowTimingTrack(tracks[5]); // in view already
        CHECK(shown() == "T1:0 T5:0 T6:0 ");
        while (tracks[7]->GetEffectLayerCount() < 3) tracks[7]->AddEffectLayer();
        tracks[7]->SetCollapsed(false);
        f.se.PopulateRowInformation();
        f.se.ShowTimingTrack(tracks[7]);
        CHECK(shown() == "T1:0 T8:0 T8:1 ");
    }
    SECTION("below it") {
        f.t1->SetActive(false);
        dynamic_cast<TimingElement*>(tracks[11])->SetActive(true);
        f.se.PopulateRowInformation();
        f.se.SetFirstVisibleTimingRow(0);
        REQUIRE(shown() == "T1:0 T2:0 T12:0 ");
        f.se.ShowTimingTrack(tracks[2]);
        CHECK(shown() == "T2:0 T3:0 T12:0 ");
    }
}

TEST_CASE("A folded timing track shows all of its layers", "[seq2][rows]") {
    RowFixture f;
    while (f.t1->GetEffectLayerCount() < 3) f.t1->AddEffectLayer();
    f.t1->SetCollapsed(false);
    f.se.PopulateRowInformation();
    f.se.SetMaxRowsDisplayed(12);
    f.se.SetTimingRowsDisplayed(2);
    REQUIRE(f.se.GetNumberOfTimingRows() == 2);
    f.se.SetTimingRowsFolded(true);
    CHECK(f.se.GetNumberOfTimingRows() == 3);
}
