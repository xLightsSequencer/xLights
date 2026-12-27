// The Faces, States and SubModels window saves submodels by deleting all of them and adding new ones,
// and it saves only what was edited. These tests hold what it relies on: new submodels that were set up
// are the same as loaded ones, and data written back unchanged changes nothing in the layout.
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <list>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "models/Model.h"
#include "models/ModelGroup.h"
#include "models/Node.h"
#include "models/SubModel.h"
#include "test_roundtrip_common.h"

namespace {

struct Definition {
    std::string name;
    bool vertical = false;
    bool isRanges = true;
    std::string bufferStyle = "Default";
    std::vector<std::string> lines; // one entry for a sub-buffer
};

std::string Xml(const std::vector<Definition>& definitions) {
    std::string xml;
    for (const auto& d : definitions) {
        xml += "<subModel name=\"" + d.name + "\" layout=\"" + (d.vertical ? "vertical" : "horizontal") + "\" type=\"" +
               (d.isRanges ? "ranges" : "subbuffer") + "\" bufferstyle=\"" + d.bufferStyle + "\"";
        if (d.isRanges) {
            for (size_t i = 0; i < d.lines.size(); ++i) {
                xml += " line" + std::to_string(i) + "=\"" + d.lines[i] + "\"";
            }
        } else {
            xml += " subBuffer=\"" + d.lines.front() + "\"";
        }
        xml += "/>";
    }
    return xml;
}

// Three strands of four nodes. The channels do not start at 1, and the colour order is not RGB.
Model* AddMatrix(rt::ShowFixture& show, const std::string& children) {
    Model* m = show.Add("<model name=\"Matrix A\" DisplayAs=\"Matrix\" StringType=\"GRB Nodes\" StartChannel=\"31\" NumStrings=\"1\" "
                        "NodesPerString=\"12\" StrandsPerString=\"3\">" + children + "</model>");
    REQUIRE(m != nullptr);
    REQUIRE(m->GetNodeCount() == 12);
    return m;
}

SubModel* Find(Model* m, const std::string& name) {
    auto* sm = dynamic_cast<SubModel*>(m->GetSubModel(name));
    REQUIRE(sm != nullptr);
    return sm;
}

std::vector<Definition> Read(const Model* m) {
    std::vector<Definition> definitions;
    for (const auto* sub : m->GetSubModels()) {
        const auto* sm = dynamic_cast<const SubModel*>(sub);
        REQUIRE(sm != nullptr);
        Definition d{ sm->GetName(), sm->IsVertical(), sm->IsRanges(), sm->GetSubModelBufferStyle(), {} };
        if (d.isRanges) {
            for (int i = 0; i < sm->GetNumRanges(); ++i) {
                d.lines.push_back(sm->GetRange(i));
            }
        } else {
            d.lines.push_back(sm->GetSubModelLines());
        }
        definitions.push_back(d);
    }
    return definitions;
}

// What the window does on OK.
void ReplaceSubModels(Model* m, const std::vector<Definition>& definitions) {
    std::map<std::string, std::string> ids;
    std::map<std::string, std::list<std::string>> aliases;
    for (const auto* sm : m->GetSubModels()) {
        ids[sm->GetName()] = sm->GetObjectId();
        aliases[sm->GetName()] = sm->GetAliases();
    }
    m->RemoveAllSubModels();
    for (const auto& d : definitions) {
        auto* sm = new SubModel(m, d.name, d.vertical, d.isRanges, d.bufferStyle);
        sm->SetObjectId(ids[d.name]);
        m->AddSubmodel(sm);
        if (!d.isRanges) {
            sm->AddSubbuffer(d.lines.front());
        } else if (sm->IsXYBufferStyle()) {
            for (const auto& line : d.lines) {
                sm->AddRangeXY(line);
            }
            sm->CalcRangeXYBufferSize();
        } else {
            for (const auto& line : d.lines) {
                sm->AddDefaultBuffer(line);
            }
        }
        sm->Setup();
        for (const auto& alias : aliases[d.name]) {
            sm->AddAlias(alias);
        }
    }
}

// Everything of a submodel that rendering, output and its warnings use.
std::string Describe(SubModel* sm) {
    std::ostringstream os;
    os << sm->GetFullName() << " " << sm->GetSubModelLayout() << " " << sm->GetSubModelType() << " " << sm->GetSubModelBufferStyle()
       << "\nlines " << sm->GetSubModelLines()
       << "\nstrings " << sm->GetStringType() << " " << sm->GetRGBOrder() << " single " << sm->IsSingleNode() << " channels " << sm->GetChanCountPerNode()
       << "\nstart " << sm->GetModelStartChannel() << " " << sm->GetFirstChannel()
       << "\nbuffer " << sm->GetDefaultBufferWi() << "x" << sm->GetDefaultBufferHt()
       << "\nvalid " << sm->IsNodesAllValid() << " duplicates [" << sm->GetSameLineDuplicates() << "] [" << sm->GetCrossLineDuplicates() << "]\n";
    for (uint32_t i = 0; i < sm->GetNodeCount(); ++i) {
        auto* node = sm->GetNode(i);
        os << node->GetNodeType() << " @" << node->ActChan;
        for (const auto& c : node->Coords) {
            os << " (" << c.bufX << "," << c.bufY << ")";
        }
        os << "\n";
    }
    for (const auto& [parentNode, index] : sm->GetNodeIndexMap()) {
        os << parentNode << ">" << index << " ";
    }
    return os.str();
}

const std::string FACE = "<faceInfo Name=\"Face\" Type=\"NodeRange\" Mouth-AI=\"1-3,5\" Eyes-Open=\"9-7\" CustomColors=\"1\" Mouth-AI-Color=\"#ff0000\"/>";
const std::string STATE = "<stateInfo Name=\"State\" Type=\"NodeRange\" s001=\"2-4\" s001-Name=\"Open\" s002=\"10,12\" s002-Name=\"shut\"/>";

} // namespace

TEST_CASE("Submodels replaced by edited ones are the same as when the layout is loaded again", "[models][submodel][model_editors]") {
    const std::vector<Definition> before{ { "Part", false, true, "Default", { "1-2" } }, { "Gone", false, true, "Default", { "3" } } };
    const Definition edited = GENERATE(
        Definition{ "Part", false, true, "Default", { "1-4", "8-5" } },
        Definition{ "Part", true, true, "Default", { "1-3", "9-12" } },
        Definition{ "Part", false, true, "Default", { "1,,3", "", "0,5" } },
        Definition{ "Part", false, true, "Default", { "10-20" } },
        Definition{ "Part", false, true, "Keep XY", { "2-3", "6-7" } },
        Definition{ "Part", false, true, "Stacked Strands", { "1-4", "5-8" } },
        Definition{ "Part", false, false, "Default", { "0x0x50x100" } });
    INFO(Xml({ edited }));

    rt::ShowFixture show;
    Model* m = AddMatrix(show, Xml(before));
    ReplaceSubModels(m, { edited, { "New", false, true, "Default", { "12-11" } } });

    rt::ShowFixture reloaded;
    Model* expected = AddMatrix(reloaded, Xml({ edited, { "New", false, true, "Default", { "12-11" } } }));

    REQUIRE(m->GetNumSubModels() == 2);
    CHECK(m->GetSubModel("Gone") == nullptr);
    CHECK(Find(expected, "Part")->GetNodeCount() > 0);
    CHECK(Describe(Find(m, "Part")) == Describe(Find(expected, "Part")));
    CHECK(Describe(Find(m, "New")) == Describe(Find(expected, "New")));
}

TEST_CASE("The duplicate nodes of a replaced submodel are found", "[models][submodel][model_editors]") {
    const std::string style = GENERATE(std::string("Default"), std::string("Keep XY"), std::string("Stacked Strands"));
    INFO(style);
    rt::ShowFixture show;
    Model* m = AddMatrix(show, Xml({ { "Part", false, true, style, { "1-3" } } }));
    CHECK(Find(m, "Part")->GetSameLineDuplicates() == "");

    ReplaceSubModels(m, { { "Part", false, true, style, { "1-3,3", "2" } } });
    CHECK(Find(m, "Part")->GetSameLineDuplicates() == "3");
    CHECK(Find(m, "Part")->GetCrossLineDuplicates() == "2");
}

TEST_CASE("Submodels replaced by the same ones leave the saved layout as it was", "[models][submodel][model_editors]") {
    rt::ShowFixture show;
    Model* m = AddMatrix(show, FACE + STATE + Xml({ { "Left", false, true, "Default", { "1-4", "8-5" } },
                                                    { "Column", true, true, "Keep XY", { "2-3", "6-7" } },
                                                    { "Half", false, false, "Default", { "0x0x50x100" } } }));
    Find(m, "Left")->AddAlias("west");
    const std::string saved = rt::Ser(m);
    const auto faceNodes = m->GetFaceInfoNodes();
    const auto stateNodes = m->GetStateInfoNodes();
    REQUIRE(saved.find("west") != std::string::npos);

    ReplaceSubModels(m, Read(m));

    CHECK(rt::Ser(m) == saved);
    CHECK(m->GetFaceInfoNodes() == faceNodes);
    CHECK(m->GetStateInfoNodes() == stateNodes);
}

TEST_CASE("Faces and states written back unchanged leave the saved layout as it was", "[models][faces][model_editors]") {
    rt::ShowFixture show;
    Model* m = AddMatrix(show, FACE + STATE + Xml({ { "Left", false, true, "Default", { "1-4" } } }));
    const std::string saved = rt::Ser(m);
    const auto faceNodes = m->GetFaceInfoNodes();
    const auto stateNodes = m->GetStateInfoNodes();
    const SubModel* left = Find(m, "Left");
    REQUIRE(faceNodes.at("Face").at("Mouth-AI") == std::list<int>{ 0, 1, 2, 4 });
    REQUIRE(stateNodes.at("State").at("s001") == std::list<int>{ 1, 2, 3 });

    m->SetFaceInfo(FaceStateData(m->GetFaceInfo()));
    m->SetStateInfo(FaceStateData(m->GetStateInfo()));

    CHECK(rt::Ser(m) == saved);
    CHECK(m->GetFaceInfoNodes() == faceNodes);
    CHECK(m->GetStateInfoNodes() == stateNodes);
    CHECK(m->GetSubModel("Left") == left);
}

// Showing a definition in the window adds these, and that is not taken for an edit.
TEST_CASE("Settings without a value do not change the nodes of faces and states", "[models][faces][model_editors]") {
    rt::ShowFixture show;
    Model* m = AddMatrix(show, FACE + STATE);
    const auto faceNodes = m->GetFaceInfoNodes();
    const auto stateNodes = m->GetStateInfoNodes();
    REQUIRE_FALSE(faceNodes.empty());
    REQUIRE_FALSE(stateNodes.empty());

    FaceStateData faces = m->GetFaceInfo();
    faces["Face"]["Mouth-E"] = "";
    faces["Face"]["Mouth-E-Color"] = "";
    m->SetFaceInfo(faces);
    FaceStateData states = m->GetStateInfo();
    states["State"]["s003"] = "";
    states["State"]["s003-Name"] = "";
    m->SetStateInfo(states);

    CHECK(m->GetFaceInfoNodes() == faceNodes);
    CHECK(m->GetStateInfoNodes() == stateNodes);
}

TEST_CASE("A group renders the new nodes of a replaced submodel", "[models][group][submodel][model_editors]") {
    rt::ShowFixture show;
    Model* m = AddMatrix(show, Xml({ { "Part", false, true, "Default", { "1-5" } } }));
    auto* group = dynamic_cast<ModelGroup*>(show.Add("<modelGroup name=\"Group A\" models=\"Matrix A/Part\"/>"));
    REQUIRE(group != nullptr);
    auto channels = [group] {
        std::vector<NodeBaseClassPtr> nodes;
        int width = 0;
        int height = 0;
        group->InitRenderBufferNodes("Default", "2D", "None", nodes, width, height, 0);
        std::vector<uint32_t> result;
        for (const auto& node : nodes) {
            result.push_back(node->ActChan);
        }
        std::sort(result.begin(), result.end());
        return result;
    };
    REQUIRE(channels().size() == 5);

    ReplaceSubModels(m, { { "Part", false, true, "Default", { "7-8" } } });
    show.mm.ResetModelGroups();

    REQUIRE(group->Models().size() == 1);
    CHECK(group->Models()[0] == m->GetSubModel("Part"));
    CHECK(channels() == std::vector<uint32_t>{ m->GetNode(6)->ActChan, m->GetNode(7)->ActChan });
}

// Whether the new submodel gets the address of the old one is up to the allocator, so the test above
// can pass without this.
TEST_CASE("A submodel added after another was removed counts as changed", "[models][submodel][model_editors]") {
    rt::ShowFixture show;
    Model* m = AddMatrix(show, Xml({ { "Part", false, true, "Default", { "1-5" } } }));
    const auto before = m->GetSubModel("Part")->GetChangeCount();
    SECTION("all removed") {
        ReplaceSubModels(m, { { "Part", false, true, "Default", { "7-8" } } });
    }
    SECTION("one removed") {
        m->RemoveSubModel("Part");
        m->AddSubmodel(new SubModel(m, "Part", false, true, "Default"));
    }
    CHECK(m->GetSubModel("Part")->GetChangeCount() != before);
}
