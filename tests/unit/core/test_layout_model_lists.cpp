// What the Models and Groups lists on the layout tab and Model Group Properties
// rely on: the order and names of their rows, which models a group holds after an
// edit, and the channels shown next to them.

#include <cstdint>
#include <functional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "XmlSerializer/XmlSerializer.h"
#include "models/Model.h"
#include "models/ModelGroup.h"
#include "models/ModelManager.h"
#include "models/SubModel.h"
#include "outputs/OutputManager.h"

namespace {

using Names = std::vector<std::string>;

struct ShowFixture {
    OutputManager om;
    ModelManager mm{ &om };

    Model* Add(const std::string& xml) {
        pugi::xml_document doc;
        REQUIRE(doc.load_string(xml.c_str()));
        Model* m = mm.createAndAddModel(doc.first_child(), 100, 100);
        REQUIRE(m != nullptr);
        return m;
    }

    Model* Line(const std::string& name, const std::string& startChannel = "1", const std::string& extra = "") {
        return Add("<model name=\"" + name + "\" DisplayAs=\"Single Line\" NumStrings=\"1\" NodesPerString=\"10\" StartChannel=\"" + startChannel +
                   "\" " + extra + "/>");
    }

    Model* Matrix(const std::string& name, int x, int y, const std::string& extra = "") {
        return Add("<model name=\"" + name + "\" DisplayAs=\"Horiz Matrix\" NumStrings=\"10\" NodesPerString=\"10\" StrandsPerString=\"1\" StartChannel=\"1\" WorldPosX=\"" +
                   std::to_string(x) + "\" WorldPosY=\"" + std::to_string(y) + "\" " + extra + "/>");
    }

    // Its submodels are not in the order of their names.
    Model* Tree(const std::string& name, const std::string& extra = "") {
        return Add("<model name=\"" + name + "\" DisplayAs=\"Tree 360\" NumStrings=\"1\" NodesPerString=\"10\" StrandsPerString=\"1\" StartChannel=\"1\" " + extra + ">"
                   "<subModel name=\"top\" layout=\"horizontal\" type=\"ranges\" bufferstyle=\"Default\" line0=\"1-5\"/>"
                   "<subModel name=\"base\" layout=\"horizontal\" type=\"ranges\" bufferstyle=\"Default\" line0=\"6-7\"/>"
                   "<subModel name=\"middle\" layout=\"horizontal\" type=\"ranges\" bufferstyle=\"Default\" line0=\"8-10\"/>"
                   "</model>");
    }

    ModelGroup* Group(const std::string& name, const std::string& members, const std::string& extra = "") {
        auto* g = dynamic_cast<ModelGroup*>(Add("<modelGroup name=\"" + name + "\" models=\"" + members + "\" " + extra + "/>"));
        REQUIRE(g != nullptr);
        return g;
    }
};

Names SubModelNames(const Model* m) {
    Names names;
    for (int i = 0; i < m->GetNumSubModels(); ++i) {
        REQUIRE(m->GetSubModel(i) == m->GetSubModels()[i]);
        names.push_back(m->GetSubModel(i)->GetFullName());
    }
    return names;
}

// The buffer of a group: its size and where each node is in it.
struct GroupBuffer {
    int defaultWi = 0;
    int defaultHt = 0;
    int wi = 0;
    int ht = 0;
    std::vector<std::tuple<int, int, int>> nodes; // channel, x, y
    std::vector<std::pair<uint32_t, uint32_t>> channels;
    Names members;

    explicit GroupBuffer(const ModelGroup* g) :
        defaultWi(g->GetDefaultBufferWi()), defaultHt(g->GetDefaultBufferHt()), channels(g->GetChannelRanges()), members(g->ModelNames())
    {
        std::vector<NodeBaseClassPtr> made;
        g->InitRenderBufferNodes("Default", "2D", "None", made, wi, ht, 0);
        for (const auto& n : made) {
            for (const auto& c : n->Coords) {
                nodes.emplace_back((int)n->ActChan, c.bufX, c.bufY);
            }
        }
    }
    bool operator==(const GroupBuffer&) const = default;
};

} // namespace

TEST_CASE("Submodels stay in the order of the layout", "[models][lists][submodel]") {
    ShowFixture f;
    Model* t = f.Tree("T");
    CHECK(SubModelNames(t) == Names{ "T/top", "T/base", "T/middle" });

    REQUIRE(t->RenameSubModel("base", "zzz"));
    CHECK(SubModelNames(t) == Names{ "T/top", "T/zzz", "T/middle" });

    f.mm.Rename("T", "Tree");
    CHECK(SubModelNames(t) == Names{ "Tree/top", "Tree/zzz", "Tree/middle" });

    t->RemoveSubModel("top");
    CHECK(SubModelNames(t) == Names{ "Tree/zzz", "Tree/middle" });
}

TEST_CASE("A group finds a member that is added later", "[models][lists][group]") {
    ShowFixture f;
    f.Line("A");
    ModelGroup* outer = f.Group("Outer", "Later,Between");
    REQUIRE(outer->Models().empty());

    // Nothing resets the groups here, as when only the lists are shown again.
    ModelGroup* later = f.Group("Later", "A");
    CHECK(outer->ContainsModelGroup(later));
    CHECK(later->MemberWouldCreateLoop("Outer"));

    // Two levels down
    ModelGroup* inner = f.Group("Inner", "A");
    CHECK_FALSE(outer->ContainsModelGroup(inner));
    f.Group("Between", "Inner");
    CHECK(outer->ContainsModelGroup(inner));
    CHECK(inner->MemberWouldCreateLoop("Outer"));
    CHECK(outer->Models().size() == 2);
}

TEST_CASE("A group lets go of a submodel that is removed", "[models][lists][group][submodel]") {
    ShowFixture f;
    Model* t = f.Tree("T");
    ModelGroup* g = f.Group("G", "T/top,T/base");
    REQUIRE(g->Models().size() == 2);

    const auto generation = f.mm.GetModelGeneration();
    const Model* base = t->GetSubModel("base");
    t->RemoveSubModel("top");
    CHECK(f.mm.GetModelGeneration() != generation); // pointers held anywhere else are out of date too
    REQUIRE(g->Models().size() == 1);
    CHECK(g->Models()[0] == base);
    CHECK(g->ModelNames() == Names{ "T/top", "T/base" });
}

TEST_CASE("Replacing a model gives the groups its new submodels", "[models][lists][group][submodel]") {
    ShowFixture f;
    f.Tree("T");
    ModelGroup* g = f.Group("G", "T/middle,T");
    ModelGroup* outer = f.Group("Outer", "G");
    const auto generation = f.mm.GetModelGeneration();

    Model* t = f.Tree("T");
    CHECK(f.mm.GetModelGeneration() != generation);
    REQUIRE(g->Models().size() == 2);
    CHECK(g->Models()[0] == t->GetSubModel("middle"));
    CHECK(g->Models()[1] == t);
    CHECK(outer->ContainsModel(t));
}

TEST_CASE("Changing the members of a group keeps all of them in the order given", "[models][lists][group]") {
    ShowFixture f;
    f.Line("A");
    f.Line("Off", "1", "Active=\"0\"");
    f.Tree("T");
    f.Group("Inner", "A");
    ModelGroup* g = f.Group("G", "A,Inner,T/top,Off,Missing");
    f.Group("Outer", "G");

    // As when a row is moved up. A member that is not in the show, or not active, stays too.
    const Names moved{ "Missing", "T/top", "Off", "A", "Inner" };
    g->SetModels(moved);
    CHECK(g->ModelNames() == moved);

    // Only the group that would contain itself is left out.
    g->SetModels({ "Missing", "T/top", "Outer", "Off", "A", "Inner" });
    CHECK(g->ModelNames() == moved);

    pugi::xml_document doc;
    XmlSerializingVisitor v(&doc);
    XmlSerializer::SerializeAllModels(f.mm, v);
    ShowFixture loaded;
    for (const char* kind : { "models", "modelGroups" }) {
        for (pugi::xml_node c : doc.child(kind).children()) {
            REQUIRE(loaded.mm.createAndAddModel(c, 100, 100) != nullptr);
        }
    }
    auto* again = dynamic_cast<ModelGroup*>(loaded.mm["G"]);
    REQUIRE(again != nullptr);
    CHECK(again->ModelNames() == moved);
}

TEST_CASE("Changing a setting of a group does not need its members saved again", "[models][lists][group]") {
    struct Edit {
        const char* what;
        std::function<void(ModelGroup*)> change;
    };
    const std::vector<Edit> edits = {
        { "grid size", [](ModelGroup* g) { g->SetGridSize(50); } },
        { "offset", [](ModelGroup* g) {
             g->SetCentreDefined(false);
             g->SetXCentreOffset(150);
             g->SetYCentreOffset(-80);
         } },
    };
    for (const auto& edit : edits) {
        for (const std::string& layout : { "minimalGrid", "grid", "horizontal", "vertical", "perModelDefault" }) {
            if (edit.what == std::string("offset") && layout != "minimalGrid") {
                continue; // it is the only one with an offset
            }
            INFO(edit.what << ", " << layout);
            ShowFixture shows[2];
            ModelGroup* groups[2];
            ModelGroup* outers[2];
            for (int i = 0; i < 2; ++i) {
                ShowFixture& f = shows[i];
                f.Matrix("A", 100, 100);
                f.Matrix("B", 500, 300);
                f.Matrix("Off", 900, 300, "Active=\"0\"");
                f.Tree("T", "WorldPosX=\"300\" WorldPosY=\"200\"");
                f.Group("Inner", "B,Off");
                groups[i] = f.Group("G", "Inner,A,T/top", "layout=\"" + layout + "\" GridSize=\"400\" centreDefined=\"1\" centrex=\"320\" centrey=\"210\"");
                outers[i] = f.Group("Outer", "G,T");
                f.mm.RecalcStartChannels();
                outers[i]->CheckForChanges();
            }
            const GroupBuffer before(groups[0]);
            REQUIRE(before == GroupBuffer(groups[1]));

            // Everything the panel shows, saved again
            const Names members = groups[0]->ModelNames();
            groups[0]->SetModels(members);
            edit.change(groups[0]);
            groups[0]->SetDefaultCamera(groups[0]->GetDefaultCamera());
            groups[0]->SetLayout(layout);
            groups[0]->SetTagColour(groups[0]->GetTagColour());
            groups[0]->RebuildBuffers();
            // The setting only
            edit.change(groups[1]);
            groups[1]->RebuildBuffers();

            const GroupBuffer after(groups[1]);
            CHECK(after == GroupBuffer(groups[0]));
            CHECK_FALSE(after == before);
            CHECK(after.members == before.members);
            CHECK(after.channels == before.channels);

            outers[0]->CheckForChanges();
            outers[1]->CheckForChanges();
            CHECK(GroupBuffer(outers[1]) == GroupBuffer(outers[0]));
        }
    }
}

TEST_CASE("Every model that starts from another one moves with it", "[models][lists][startchannel]") {
    ShowFixture f;
    Model* a = f.Line("A", "100");
    Model* offset = f.Line("Offset", "@A:5");
    Model* chained = f.Line("Chained", ">A:1");
    Model* strings = f.Add("<model name=\"Strings\" DisplayAs=\"Tree 360\" NumStrings=\"2\" NodesPerString=\"10\" StrandsPerString=\"1\" StartChannel=\"@A:5\""
                           " Advanced=\"1\" String1=\"@A:5\" String2=\"@A:50\"/>");
    f.mm.RecalcStartChannels();
    CHECK(offset->GetStartChannelInDisplayFormat(&f.om) == "@A:5 (104)");
    CHECK(chained->GetStartChannelInDisplayFormat(&f.om) == ">A:1 (130)");
    REQUIRE(strings->HasIndividualStartChannels());
    const std::string text = strings->GetStartChannelInDisplayFormat(&f.om);

    std::vector<std::pair<int, uint32_t>> before;
    for (const Model* m : { offset, chained, strings }) {
        before.emplace_back(m->GetNumberFromChannelString(m->GetModelStartChannel()), m->GetLastChannel());
    }

    a->SetStartChannel("200");
    f.mm.RecalcStartChannels();
    size_t i = 0;
    for (const Model* m : { offset, chained, strings }) {
        INFO(m->GetName());
        CHECK(m->GetNumberFromChannelString(m->GetModelStartChannel()) == before[i].first + 100);
        CHECK(m->GetLastChannel() == before[i].second + 100);
        ++i;
    }
    CHECK(offset->GetStartChannelInDisplayFormat(&f.om) == "@A:5 (204)");
    CHECK(chained->GetStartChannelInDisplayFormat(&f.om) == ">A:1 (230)");
    // The text of this one says nothing about it, so a list can't tell from the text that nothing moved.
    CHECK(strings->GetStartChannelInDisplayFormat(&f.om) == text);
}
