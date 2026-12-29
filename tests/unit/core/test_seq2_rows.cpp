#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <iterator>
#include <limits>
#include <list>

#include "models/Model.h"
#include "models/ModelManager.h"
#include "models/SubModel.h"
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

TEST_CASE("Node rows have the names of their own nodes on every strand", "[seq2][rows]") {
    RowFixture f;
    f.Add("<model name=\"Named\" DisplayAs=\"Horiz Matrix\" NumStrings=\"1\" NodesPerString=\"6\" StrandsPerString=\"2\" StringType=\"RGB Nodes\" StartChannel=\"200\" NodeNames=\"a,b,c,d,,f\"/>");
    // layers of different lengths
    f.Add("<model name=\"Rings\" DisplayAs=\"Circle\" NumStrings=\"1\" NodesPerString=\"5\" LayerSizes=\"2,3\" StringType=\"RGB Nodes\" StartChannel=\"300\" NodeNames=\"n1,n2,n3,n4,n5\"/>");
    f.ctx.AllModels.RecalcStartChannels();

    auto* named = dynamic_cast<ModelElement*>(f.se.AddElement("Named", "model", true, false, true, false, false));
    REQUIRE(named != nullptr);
    if (named->GetEffectLayerCount() == 0) named->AddEffectLayer();
    REQUIRE(named->GetStrandCount() == 2);
    REQUIRE(named->GetStrand(1)->GetNodeLayerCount() == 3);
    // new layers
    CHECK(named->GetStrand(0)->GetNodeLayer(0)->GetNodeName() == "a");
    CHECK(named->GetStrand(1)->GetNodeLayer(0)->GetNodeName() == "d");
    CHECK(named->GetStrand(1)->GetNodeLayer(1)->GetNodeName().empty());
    CHECK(named->GetStrand(1)->GetNodeLayer(2)->GetNodeName() == "f");

    // layers that are there already, and one more than strand 1 has nodes
    named->GetStrand(0)->GetNodeLayer(3, true)->SetNodeName("old");
    named->GetStrand(1)->GetNodeLayer(0)->SetNodeName("a");
    named->ShowStrands(true);
    named->GetStrand(0)->ShowNodes(true);
    named->GetStrand(1)->ShowNodes(true);
    f.se.PopulateRowInformation();
    std::vector<std::string> rows;
    for (int i = 0; i < f.se.GetRowInformationSize(); ++i) {
        const auto* r = f.se.GetRowInformation(i);
        if (r->nodeIndex >= 0) rows.push_back(r->displayName);
    }
    CHECK(rows == std::vector<std::string>{ "a", "b", "c", "", "d", "", "f" });

    auto* rings = dynamic_cast<ModelElement*>(f.se.AddElement("Rings", "model", true, false, true, false, false));
    REQUIRE(rings != nullptr);
    REQUIRE(rings->GetStrandCount() == 2);
    std::vector<std::string> all;
    for (int s = 0; s < 2; ++s) {
        for (int n = 0; n < rings->GetStrand(s)->GetNodeLayerCount(); ++n) all.push_back(rings->GetStrand(s)->GetNodeLayer(n)->GetNodeName());
    }
    CHECK(rings->GetStrand(0)->GetNodeLayerCount() != rings->GetStrand(1)->GetNodeLayerCount());
    CHECK(all == std::vector<std::string>{ "n1", "n2", "n3", "n4", "n5" });

    // the strands of a layered star are wired from the last to the first
    f.Add("<model name=\"Star\" DisplayAs=\"Star\" NumStrings=\"1\" NodesPerString=\"10\" StarPoints=\"5\" LayerSizes=\"5,5\" StringType=\"RGB Nodes\" StartChannel=\"400\" NodeNames=\"s1,s2,s3,s4,s5,s6,s7,s8,s9,s10\"/>");
    f.ctx.AllModels.RecalcStartChannels();
    auto* star = dynamic_cast<ModelElement*>(f.se.AddElement("Star", "model", true, false, true, false, false));
    REQUIRE(star != nullptr);
    REQUIRE(star->GetStrandCount() == 2);
    CHECK(star->GetStrand(0)->GetNodeLayer(0)->GetNodeName() == "s6");
    CHECK(star->GetStrand(1)->GetNodeLayer(0)->GetNodeName() == "s1");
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

TEST_CASE("Every row is found by its index", "[seq2][rows]") {
    RowFixture f;
    f.grp->ShowStrands(true);
    f.mat->ShowStrands(true);
    f.mat->ShowSubModels(true);
    f.mat->GetStrand(1)->ShowNodes(true);
    f.mat->GetSubModel("Sub")->AddEffectLayer();
    f.se.PopulateRowInformation();
    const int size = f.se.GetRowInformationSize();
    REQUIRE(size > 10);
    for (int i = 0; i < size; ++i) {
        CHECK(f.se.GetRowInformation(i)->Index == i);
        CHECK(f.se.GetRowInformationFromRow(i) == f.se.GetRowInformation(i));
    }
    CHECK(f.se.GetRowInformationFromRow(-1) == nullptr);
    CHECK(f.se.GetRowInformationFromRow(std::numeric_limits<int>::min()) == nullptr);
    CHECK(f.se.GetRowInformationFromRow(size) == nullptr);
    CHECK(f.se.GetRowInformationFromRow(std::numeric_limits<int>::max()) == nullptr);
}

TEST_CASE("Submodel rows are completed from the model in a fixed order", "[seq2][rows]") {
    RowFixture f;
    std::string xml = "<model name=\"Multi\" DisplayAs=\"Single Line\" NumStrings=\"1\" NodesPerString=\"10\" StringType=\"RGB Nodes\" StartChannel=\"200\">";
    for (const char* sub : { "A", "B", "C" }) {
        xml += std::string("<subModel name=\"") + sub + "\" layout=\"horizontal\" type=\"ranges\" bufferstyle=\"Default\" line0=\"1-4\"/>";
    }
    f.Add(xml + "</model>");
    f.ctx.AllModels.RecalcStartChannels();
    auto* multi = dynamic_cast<ModelElement*>(f.se.AddElement("Multi", "model", true, false, true, false, false));
    REQUIRE(multi != nullptr);
    if (multi->GetEffectLayerCount() == 0) multi->AddEffectLayer();
    auto names = [&] {
        std::string s;
        for (int i = 0; i < multi->GetSubModelCount(); ++i) s += multi->GetSubModel(i)->GetName() + " ";
        return s;
    };
    f.se.PopulateRowInformation();
    CHECK(names() == "A B C ");

    // One the model has and the element lost goes to the end; one only the element has stays
    multi->RemoveSubModel("A");
    SubModelElement* extra = multi->GetSubModel("Extra", true);
    SubModelElement* b = multi->GetSubModel("B");
    f.se.PopulateRowInformation();
    CHECK(names() == "B C Extra A ");
    f.se.PopulateRowInformation();
    CHECK(names() == "B C Extra A ");
    CHECK(multi->GetSubModel("B") == b);
    CHECK(multi->GetSubModel("Extra") == extra);
}

TEST_CASE("Node rows follow the node names of the model", "[seq2][rows]") {
    RowFixture f;
    Model* model = f.ctx.AllModels["Mat"];
    REQUIRE(model != nullptr);
    f.se.PopulateRowInformation();
    StrandElement* strand = f.mat->GetStrand(0);
    REQUIRE(strand->GetNodeLayerCount() == 4);
    CHECK(strand->GetNodeLayer(0)->GetNodeName().empty());

    model->SetNodeNames("a,b");
    f.se.PopulateRowInformation();
    f.se.PopulateRowInformation();
    CHECK(strand->GetNodeLayer(0)->GetNodeName() == "a");
    CHECK(strand->GetNodeLayer(1)->GetNodeName() == "b");
    CHECK(strand->GetNodeLayer(2)->GetNodeName().empty());

    model->SetNodeNames("c");
    f.se.PopulateRowInformation();
    CHECK(strand->GetNodeLayer(0)->GetNodeName() == "c");
    CHECK(strand->GetNodeLayer(1)->GetNodeName().empty());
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

TEST_CASE("A visible row stays with its model row when the models scroll", "[seq2][rows]") {
    RowFixture f;
    f.mat->ShowStrands(true);
    f.se.SetMaxRowsDisplayed(5);
    f.se.PopulateRowInformation();
    REQUIRE(f.se.GetNumberOfTimingRows() == 2);
    REQUIRE(f.se.GetFirstVisibleModelRow() == 0);
    const auto elementAt = [&](int visibleRow) {
        const auto* ri = visibleRow < 0 ? nullptr : f.se.GetVisibleRowInformation(visibleRow);
        return ri == nullptr ? nullptr : ri->element;
    };
    const Element* element = elementAt(3);
    REQUIRE(element != nullptr);

    int row = f.se.ScrollVisibleRow(3, f.se.SetFirstVisibleModelRow(1));
    CHECK(row == 2);
    CHECK(elementAt(row) == element);

    // off the top it is no row on the screen, whatever takes its place, and none of the timing rows
    row = f.se.ScrollVisibleRow(row, f.se.SetFirstVisibleModelRow(2));
    CHECK(row < -1);
    CHECK(row == f.se.GetVisibleRow(3));
    row = f.se.ScrollVisibleRow(row, f.se.SetFirstVisibleModelRow(3));
    CHECK(row < -1);

    // and it is back where it was
    row = f.se.ScrollVisibleRow(row, f.se.SetFirstVisibleModelRow(0));
    CHECK(row == 3);
    CHECK(elementAt(row) == element);

    // the same for the first model row, and off the bottom
    row = f.se.ScrollVisibleRow(2, f.se.SetFirstVisibleModelRow(3));
    CHECK(row < -1);
    CHECK(f.se.ScrollVisibleRow(row, f.se.SetFirstVisibleModelRow(0)) == 2);
    f.se.SetFirstVisibleModelRow(3);
    row = f.se.ScrollVisibleRow(4, f.se.SetFirstVisibleModelRow(0));
    CHECK(row == 7);
    CHECK(elementAt(row) == nullptr);
    CHECK(f.se.ScrollVisibleRow(row, f.se.SetFirstVisibleModelRow(3)) == 4);

    // timing rows do not scroll, and no row stays no row
    CHECK(f.se.ScrollVisibleRow(1, 3) == 1);
    CHECK(f.se.ScrollVisibleRow(-1, 3) == -1);
    CHECK(f.se.GetVisibleRow(1) == 1);
    CHECK(f.se.GetVisibleRow(-1) == -1);
    CHECK(f.se.GetVisibleRow(5) == 2);
}

TEST_CASE("Rows are found again after the model rows were filtered", "[seq2][rows]") {
    RowFixture f;
    f.Add("<modelGroup name=\"H\" models=\"Line\"/>");
    f.ctx.AllModels.RecalcStartChannels();
    auto* second = dynamic_cast<ModelElement*>(f.se.AddElement("H", "model", true, false, true, false, false));
    if (second->GetEffectLayerCount() == 0) second->AddEffectLayer();
    second->ShowStrands(true);
    f.mat->ShowStrands(true);
    f.grp->ShowStrands(true);
    f.se.PopulateRowInformation();
    const int size = f.se.GetRowInformationSize();
    const auto rowOf = [&](const Element* element, int nestDepth) {
        for (int i = 0; i < f.se.GetRowInformationSize(); ++i) {
            const auto* ri = f.se.GetRowInformation(i);
            if (ri->element == element && ri->nestDepth == nestDepth) return i;
        }
        return -1;
    };
    const auto filter = [&](const std::string& name) {
        f.se.SetModelRowFilter([name](const std::string& n) { return n == name; });
        f.se.PopulateRowInformation();
    };
    // the line has a row of its own and one in the expanded group
    const int line = rowOf(f.line, 0);
    const int nested = rowOf(f.line, 1);
    const int strand = rowOf(f.mat->GetStrand(0), 1);
    REQUIRE(line >= 0);
    REQUIRE(nested >= 0);
    REQUIRE(strand >= 0);
    const auto lineIds = f.se.GetRowIds(line, line);
    const auto nestedIds = f.se.GetRowIds(nested, nested);
    const auto strandIds = f.se.GetRowIds(strand, strand + 2);
    REQUIRE(strandIds.size() == 3);
    CHECK(f.se.FindRows(lineIds) == line);
    CHECK(f.se.FindRows(nestedIds) == nested);
    CHECK(f.se.FindRows(strandIds) == strand);
    CHECK(f.se.FindRows(f.se.GetRowIds(1, 1)) == 1);
    // the same line in the second group, in the last row
    const auto secondIds = f.se.GetRowIds(size - 1, size - 1);
    REQUIRE(f.se.GetRowInformation(size - 1)->element == f.line);
    REQUIRE(size - 1 != line);
    CHECK(f.se.FindRows(secondIds) == size - 1);

    filter("Line");
    CHECK(f.se.FindRows(lineIds) == 2);
    CHECK(f.se.FindRows(nestedIds) == 2);
    CHECK(f.se.FindRows(strandIds) == -1);

    // only the row in the group is left
    filter("G");
    CHECK(f.se.FindRows(lineIds) == rowOf(f.line, 1));

    f.se.SetModelRowFilter(nullptr);
    f.se.PopulateRowInformation();
    REQUIRE(f.se.GetRowInformationSize() == size);
    CHECK(f.se.FindRows(lineIds) == line);
    CHECK(f.se.FindRows(nestedIds) == nested);
    CHECK(f.se.FindRows(strandIds) == strand);
    CHECK(f.se.FindRows(secondIds) == size - 1);

    // all of the rows, next to each other
    f.mat->GetStrand(0)->AddEffectLayer();
    f.se.PopulateRowInformation();
    CHECK(f.se.FindRows(strandIds) == -1);
    CHECK(f.se.FindRows(lineIds) == line + 1);

    CHECK(f.se.GetRowIds(-1, -1).empty());
    CHECK(f.se.GetRowIds(0, 99).empty());
    CHECK(f.se.FindRows({}) == -1);
}

TEST_CASE("A visible row converts back to its row", "[seq2][rows]") {
    RowFixture f;
    f.mat->ShowStrands(true);
    f.se.SetMaxRowsDisplayed(5);
    f.se.PopulateRowInformation();
    f.se.SetFirstVisibleModelRow(3);
    REQUIRE(f.se.GetFirstVisibleModelRow() == 3);
    for (int row = -1; row < f.se.GetRowInformationSize(); ++row) {
        CHECK(f.se.GetRowFromVisibleRow(f.se.GetVisibleRow(row)) == row);
    }
}

TEST_CASE("A group lists a new submodel of a model below it at once", "[seq2][rows]") {
    RowFixture f;
    f.Add("<model name=\"Prop\" DisplayAs=\"Single Line\" NumStrings=\"1\" NodesPerString=\"10\" StringType=\"RGB Nodes\" StartChannel=\"200\"/>");
    f.Add("<modelGroup name=\"Above\" models=\"Prop/New\"/>");
    f.ctx.AllModels.RecalcStartChannels();
    auto* above = dynamic_cast<ModelElement*>(f.se.AddElement("Above", "model", true, false, true, false, false));
    auto* prop = dynamic_cast<ModelElement*>(f.se.AddElement("Prop", "model", true, false, true, false, false));
    for (auto* m : { above, prop }) {
        if (m->GetEffectLayerCount() == 0) m->AddEffectLayer();
    }
    f.se.PopulateRowInformation();
    REQUIRE(prop->GetSubModel("New") == nullptr);

    Model* model = f.ctx.AllModels["Prop"];
    REQUIRE(model != nullptr);
    model->AddSubmodel(new SubModel(model, "New", false, true, "Default"));
    above->ShowStrands(true);
    f.se.PopulateRowInformation();
    const auto n = f.Names();
    REQUIRE(n.size() >= 3);
    CHECK(std::vector<std::string>(n.end() - 3, n.end()) == std::vector<std::string>{ "Above", "Prop/New", "Prop" });
}

TEST_CASE("A group ignores a timing track with the name of a member that is not in the sequence", "[seq2][rows]") {
    RowFixture f;
    f.Add("<model name=\"Prop\" DisplayAs=\"Single Line\" NumStrings=\"1\" NodesPerString=\"10\" StringType=\"RGB Nodes\" StartChannel=\"200\">"
          "<subModel name=\"Sub\" layout=\"horizontal\" type=\"ranges\" bufferstyle=\"Default\" line0=\"1-4\"/></model>");
    f.Add("<modelGroup name=\"Props\" models=\"Prop,Prop/Sub\"/>");
    f.ctx.AllModels.RecalcStartChannels();
    f.se.AddElement("Prop", "timing", true, false, false, false, false)->AddEffectLayer();
    auto* props = dynamic_cast<ModelElement*>(f.se.AddElement("Props", "model", true, false, true, false, false));
    REQUIRE(props != nullptr);
    if (props->GetEffectLayerCount() == 0) props->AddEffectLayer();
    props->ShowStrands(true);
    f.se.PopulateRowInformation();
    CHECK(f.Names().back() == "Props");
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

TEST_CASE("Clearing the selection reaches rows that are not displayed", "[seq2][rows]") {
    RowFixture f;
    auto* strand = f.mat->GetStrand(0);
    REQUIRE(strand->GetNodeLayerCount() > 0);
    auto* sub = f.mat->GetSubModel("Sub");
    if (sub->GetEffectLayerCount() == 0) sub->AddEffectLayer();
    if (strand->GetEffectLayerCount() == 0) strand->AddEffectLayer();
    std::vector<Effect*> effects = {
        Add(f.mat->GetEffectLayer(0), "On", 0, 100),
        Add(sub->GetEffectLayer(0), "On", 0, 100),
        Add(strand->GetEffectLayer(0), "On", 0, 100),
        Add(strand->GetNodeLayer(1), "On", 0, 100),
        Add(f.line->GetEffectLayer(0), "On", 0, 100),
        Add(f.t2->GetEffectLayer(1), "x", 0, 100),
    };
    f.line->SetVisible(false);
    f.se.PopulateRowInformation();
    for (auto* e : effects) e->SetSelected(EFFECT_SELECTED);
    f.se.UnSelectAllEffects();
    for (size_t i = 0; i < effects.size(); ++i) {
        INFO("effect " << i);
        CHECK(effects[i]->GetSelected() == EFFECT_NOT_SELECTED);
    }
}

TEST_CASE("ForEachEffectLayer visits every layer once with its owner", "[seq2][rows]") {
    RowFixture f;
    auto* strand = f.mat->GetStrand(1);
    size_t expected = f.mat->GetEffectLayerCount();
    for (int i = 0; i < f.mat->GetSubModelAndStrandCount(); ++i) {
        expected += f.mat->GetSubModel(i)->GetEffectLayerCount();
    }
    for (int i = 0; i < f.mat->GetStrandCount(); ++i) {
        expected += f.mat->GetStrand(i)->GetNodeLayerCount();
    }
    std::vector<EffectLayer*> seen;
    bool node = false;
    f.mat->ForEachEffectLayer([&](Element* owner, EffectLayer* layer) {
        CHECK(layer->GetParentElement() == owner);
        CHECK(std::find(seen.begin(), seen.end(), layer) == seen.end());
        seen.push_back(layer);
        if (layer == strand->GetNodeLayer(0)) node = owner == strand;
    });
    CHECK(seen.size() == expected);
    CHECK(node);
}

TEST_CASE("GetElementsByFullName finds a submodel and a strand that share a name", "[seq2][rows]") {
    RowFixture f;
    auto* sub = f.mat->GetSubModel("Sub");
    sub->SetName(f.mat->GetStrand(0)->GetStrandName());
    const std::string name = f.mat->GetStrand(0)->GetFullName();
    REQUIRE(sub->GetFullName() == name);
    auto found = f.se.GetElementsByFullName(name);
    REQUIRE(found.size() == 2);
    CHECK(found[0] == sub);
    CHECK(found[1] == f.mat->GetStrand(0));
    CHECK(f.se.GetElementsByFullName("Line") == std::vector<Element*>{ f.line });
    CHECK(f.se.GetElementsByFullName("nope").empty());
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
    std::vector<int> kept;    // each row as a visible row, also when it is above the window
    int calls = 0;
    auto remember = [&] {
        before.clear();
        visible.clear();
        kept.clear();
        for (int i = 0; i < f.se.GetRowInformationSize(); ++i) kept.push_back(f.se.GetVisibleRow(i));
        for (int i = 0; i < f.se.GetRowInformationSize(); ++i) before.push_back(name(i));
        for (size_t i = 0; i < f.se.GetVisibleRowInformationSize(); ++i) visible.push_back(f.se.GetVisibleRowInformation(i)->Index);
    };
    f.se.SetTimingRowsChanged([&](const SequenceElements::TimingRowsChange& change) {
        ++calls;
        CHECK(change.Row(-1) == -1);
        CHECK(change.VisibleRow(-1) == -1);
        for (int i = 0; i < (int)kept.size(); ++i) {
            CHECK(change.VisibleRow(kept[i]) == (change.Row(i) < 0 ? -1 : f.se.GetVisibleRow(change.Row(i))));
        }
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

TEST_CASE("A selected timing mark gets its row back when its track is shown again", "[seq2][rows]") {
    RowFixture f;
    for (int i = 3; i <= 8; ++i) {
        auto* t = f.se.AddElement("T" + std::to_string(i), "timing", true, true, false, false, false);
        if (t->GetEffectLayerCount() == 0) t->AddEffectLayer();
    }
    Effect* mark = Add(f.se.GetTimingElement("T3")->GetEffectLayer(0), "", 0, 100);
    Effect* onModel = Add(f.mat->GetEffectLayer(0), "On", 0, 100);
    f.t1->SetActive(false);
    f.se.PopulateRowInformation();
    f.se.SetMaxRowsDisplayed(12);
    f.se.SetTimingRowsDisplayed(3);
    REQUIRE(f.se.GetNumberOfTimingRows() == 3);

    const Effect* selected = mark;
    int row = 2; // of T3
    f.se.SetTimingRowsChanged([&](const SequenceElements::TimingRowsChange& change) { row = f.se.GetSelectedRow(change, row, selected); });

    f.se.SetFirstVisibleTimingRow(1);
    CHECK(row == 1);
    f.se.SetFirstVisibleTimingRow(4);
    CHECK(row == -1);
    f.se.SetFirstVisibleTimingRow(5);
    CHECK(row == -1);
    f.se.SetFirstVisibleTimingRow(2);
    CHECK(row == 0);
    f.se.SetTimingRowsFolded(true); // to T1
    CHECK(row == -1);
    f.se.SetTimingRowsFolded(false);
    CHECK(row == 0);

    // Without a selected effect there is nothing to find again
    selected = nullptr;
    f.se.SetFirstVisibleTimingRow(5);
    f.se.SetFirstVisibleTimingRow(2);
    CHECK(row == -1);

    // The row of an effect on a model moves along
    selected = onModel;
    row = f.se.GetNumberOfTimingRows();
    f.se.SetTimingRowsDisplayed(5);
    CHECK(row == 5);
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
