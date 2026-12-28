#include <algorithm>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <pugixml.hpp>

#include "models/Model.h"
#include "models/ModelGroup.h"
#include "models/ModelManager.h"
#include "outputs/OutputManager.h"

namespace {

struct ShowFixture {
    OutputManager om;
    ModelManager mm{ &om };

    Model* Add(const std::string& xml) {
        pugi::xml_document doc;
        REQUIRE(doc.load_string(xml.c_str()));
        Model* m = mm.createAndAddModel(doc.first_child(), 1000, 1000);
        REQUIRE(m != nullptr);
        mm.RecalcStartChannels();
        return m;
    }
    Model* Line(const std::string& name, const std::string& extra = "") {
        return Add("<model name=\"" + name + "\" DisplayAs=\"Single Line\" StartChannel=\"1\" NumStrings=\"1\" NodesPerString=\"5\" " + extra + "/>");
    }
    // a pixel port model; chain is ">Other" or empty
    Model* OnPort(const std::string& name, const std::string& controller, int port, const std::string& chain, const std::string& protocol = "ws2811", int sr = 0) {
        Model* m = Line(name);
        m->SetControllerName(controller, true);
        m->SetControllerProtocol(protocol);
        m->SetControllerPort(port);
        m->SetSmartRemote(sr);
        m->SetModelChain(chain);
        return m;
    }
    ModelGroup* Group(const std::string& name) {
        auto* g = dynamic_cast<ModelGroup*>(mm.GetModel(name));
        REQUIRE(g != nullptr);
        return g;
    }
    void ImportGroups(const std::string& groupXml, const std::string& model, bool merge, bool ask = false) {
        pugi::xml_document d;
        REQUIRE(d.load_string(groupXml.c_str()));
        mm.AddModelGroups(d.first_child(), model, {}, merge, ask);
    }
};

std::vector<std::string> Members(ModelGroup* g) {
    return std::vector<std::string>(g->ModelNames().begin(), g->ModelNames().end());
}

} // namespace

TEST_CASE("Imported model groups name the imported model", "[modelcore][manager][import]") {
    ShowFixture f;
    f.Line("Arch");
    f.ImportGroups(R"(<modelGroup name="Arches" models="EXPORTEDMODEL,EXPORTEDMODEL/Left" layout="minimalGrid" GridSize="400"/>)", "Arch", false);
    CHECK(Members(f.Group("Arches")) == std::vector<std::string>{ "Arch", "Arch/Left" });

    // a clash without merging makes a new group
    f.Line("Arch2");
    f.ImportGroups(R"(<modelGroup name="Arches" models="EXPORTEDMODEL" layout="minimalGrid" GridSize="400"/>)", "Arch2", false, true);
    CHECK(Members(f.Group("Arches_1")) == std::vector<std::string>{ "Arch2" });
    CHECK(Members(f.Group("Arches")) == std::vector<std::string>{ "Arch", "Arch/Left" });

    // groups with no members are ignored
    size_t before = f.mm.size();
    f.ImportGroups(R"(<modelGroup name="Empty" models="" layout="minimalGrid" GridSize="400"/>)", "Arch", false);
    CHECK(f.mm.size() == before);
}

TEST_CASE("Merging imported groups adds the model where the group matched", "[modelcore][manager][import]") {
    ShowFixture f;
    f.Line("A");
    f.Line("B");
    f.Line("M");
    f.Add(R"(<modelGroup name="G" models="A,B" layout="minimalGrid" GridSize="400"/>)");

    // the export listed one of the group's members alongside itself
    f.ImportGroups(R"(<modelGroup name="G" models="A,EXPORTEDMODEL" layout="minimalGrid" GridSize="400"/>)", "M", true);
    CHECK(Members(f.Group("G")) == std::vector<std::string>{ "A", "B", "M" });
    // merging again does not add it twice
    f.ImportGroups(R"(<modelGroup name="G" models="A,EXPORTEDMODEL" layout="minimalGrid" GridSize="400"/>)", "M", true);
    CHECK(Members(f.Group("G")) == std::vector<std::string>{ "A", "B", "M" });
}

TEST_CASE("Merging imported groups maps submodels by name", "[modelcore][manager][import]") {
    ShowFixture f;
    f.Add(R"(<modelGroup name="Arms" models="A/Arm,A/Arm 1 Left,A/1 Top" layout="minimalGrid" GridSize="400"/>)");

    // same submodel name
    f.ImportGroups(R"(<modelGroup name="Arms" models="EXPORTEDMODEL/Arm" layout="minimalGrid" GridSize="400"/>)", "M", true);
    auto m = Members(f.Group("Arms"));
    CHECK(std::find(m.begin(), m.end(), "M/Arm") != m.end());

    // numbers zero padded in the export still match
    f.ImportGroups(R"(<modelGroup name="Arms" models="EXPORTEDMODEL/Arm 01 Left,EXPORTEDMODEL/01 Top" layout="minimalGrid" GridSize="400"/>)", "N", true);
    m = Members(f.Group("Arms"));
    CHECK(std::find(m.begin(), m.end(), "N/Arm 01 Left") != m.end());
    CHECK(std::find(m.begin(), m.end(), "N/01 Top") != m.end());

    // nothing matched: the exported submodels are added anyway
    f.ImportGroups(R"(<modelGroup name="Arms" models="EXPORTEDMODEL/Leg" layout="minimalGrid" GridSize="400"/>)", "P", true);
    m = Members(f.Group("Arms"));
    CHECK(std::find(m.begin(), m.end(), "P/Leg") != m.end());
}

TEST_CASE("Last model on a port is the one ending highest", "[modelcore][manager]") {
    ShowFixture f;
    Model* a = f.OnPort("A", "Ctl", 1, "");
    Model* b = f.OnPort("B", "Ctl", 1, ">A");
    f.OnPort("C", "Ctl", 2, "");
    Model* d = f.OnPort("D", "Ctl", 1, "", "ws2811", 2);
    a->SetStartChannel("1");
    b->SetStartChannel("16");
    d->SetStartChannel("100");
    f.mm.RecalcStartChannels();
    CHECK(f.mm.GetLastModelOnPort("Ctl", 1, "", "ws2811") == "D");
    CHECK(f.mm.GetLastModelOnPort("Ctl", 1, "D", "ws2811") == "B");
    CHECK(f.mm.GetLastModelOnPort("Ctl", 3, "", "ws2811").empty());
    CHECK(f.mm.GetLastModelOnPort("Ctl", 1, "", "apa102").empty());
    CHECK(f.mm.GetLastModelOnPort("Ctl", 1, "", "ws2811", 0) == "B");
    CHECK(f.mm.GetLastModelOnPort("Ctl", 1, "", "ws2811", 2) == "D");
}

TEST_CASE("Controller model chains are validated", "[modelcore][manager][chain]") {
    ShowFixture f;
    std::string tip;

    // models without a controller or port are not checked
    Model* loose = f.Line("Loose");
    CHECK(f.mm.IsValidControllerModelChain(loose, tip));
    Model* noPort = f.OnPort("NoPort", "Ctl", 0, ">X");
    CHECK(f.mm.IsValidControllerModelChain(noPort, tip));

    // the only model on a port must be at the beginning
    Model* only = f.OnPort("Only", "Ctl", 9, ">Elsewhere");
    CHECK_FALSE(f.mm.IsValidControllerModelChain(only, tip));
    CHECK(tip == "Only model on an output must not chain to anything.");
    only->SetModelChain("");
    CHECK(f.mm.IsValidControllerModelChain(only, tip));

    // A <- B <- C is fine
    Model* a = f.OnPort("A", "Ctl", 1, "");
    Model* b = f.OnPort("B", "Ctl", 1, ">A");
    Model* c = f.OnPort("C", "Ctl", 1, ">B");
    CHECK(f.mm.IsValidControllerModelChain(a, tip));
    CHECK(f.mm.IsValidControllerModelChain(c, tip));

    // two models in the same place
    Model* d = f.OnPort("D", "Ctl", 1, ">B");
    CHECK_FALSE(f.mm.IsValidControllerModelChain(d, tip));
    CHECK(tip.starts_with("Model shares chain with "));

    // chained to a model on another port
    d->SetModelChain(">Only");
    CHECK_FALSE(f.mm.IsValidControllerModelChain(d, tip));
    CHECK(tip == "Chained to Only but that model is not on this port");

    // a chain back to the starting model is not on the port for that model
    a->SetModelChain(">D");
    d->SetModelChain(">C");
    CHECK_FALSE(f.mm.IsValidControllerModelChain(b, tip));
    CHECK(tip == "Chained to B but that model is not on this port");
    // a loop further down never reaches the beginning
    c->SetModelChain(">D");
    CHECK_FALSE(f.mm.IsValidControllerModelChain(b, tip));
    CHECK(tip.find("loop") != std::string::npos);

    // serial ports may always start at the beginning
    Model* dmx = f.OnPort("Dmx", "Ctl", 1, "", "DMX");
    CHECK(f.mm.IsValidControllerModelChain(dmx, tip));
}

TEST_CASE("Base and local model mixes are detected", "[modelcore][manager]") {
    ShowFixture f;
    Model* a = f.Line("A");
    f.Line("B");
    CHECK_FALSE(f.mm.ModelsMixBaseAndLocal({ "A", "B", "Missing" }));
    a->SetFromBase(true);
    CHECK(f.mm.ModelsMixBaseAndLocal({ "A", "B" }));
    CHECK_FALSE(f.mm.ModelsMixBaseAndLocal({ "A" }));
}

TEST_CASE("Model lookups tolerate surrounding whitespace", "[modelcore][manager]") {
    ShowFixture f;
    Model* a = f.Line("Arch");
    CHECK(f.mm.GetModel("  Arch ") == a);
    CHECK(f.mm["Arch"] == a);
    CHECK(f.mm.GetModel("Nope") == nullptr);
}

TEST_CASE("Manager replaces an IP in every model's start channel", "[modelcore][manager]") {
    ShowFixture f;
    Model* a = f.Add(R"(<model name="A" DisplayAs="Single Line" StartChannel="#198.51.100.5:1:1" NumStrings="1" NodesPerString="5"/>)");
    Model* b = f.Add(R"(<model name="B" DisplayAs="Single Line" StartChannel="#198.51.100.6:1:1" NumStrings="1" NodesPerString="5"/>)");
    f.mm.ReplaceIPInStartChannels("198.51.100.5", "192.0.2.9");
    CHECK(a->GetModelStartChannel() == "#192.0.2.9:1:1");
    CHECK(b->GetModelStartChannel() == "#198.51.100.6:1:1");
}

TEST_CASE("Manager clears every model's preview caches", "[modelcore][manager]") {
    ShowFixture f;
    f.Line("A");
    f.Line("B");
    f.mm.clearUIObjects();
    CHECK(f.mm.size() == 2);
    f.mm.clear();
    CHECK(f.mm.size() == 0);
}

namespace {

constexpr const char* kGroupsOfReplaced[] = { "Whole", "Parts", "Outer", "Deep" };

struct GroupsOfReplaced : ShowFixture {
    static std::string Xml(const std::string& name, int nodes, const std::string& type, const std::string& subLine, const std::string& extra,
                           const std::string& start = "1") {
        return "<model name=\"" + name + "\" DisplayAs=\"Single Line\" StartChannel=\"" + start + "\" NumStrings=\"1\" NodesPerString=\"" + std::to_string(nodes) +
               "\" StringType=\"" + type + "\" X2=\"100\" " + extra + "><subModel name=\"Part\" layout=\"horizontal\" type=\"ranges\" bufferstyle=\"Default\" line0=\"" +
               subLine + "\"/></model>";
    }
    // What a layout edit does: the model is made again from its record.
    Model* Again(const std::string& name, int nodes = 5, const std::string& type = "RGB Nodes", const std::string& subLine = "1-2", const std::string& extra = "",
                 const std::string& start = "1") {
        return Make(Xml(name, nodes, type, subLine, extra, start));
    }
    Model* Make(const std::string& xml) {
        pugi::xml_document doc;
        REQUIRE(doc.load_string(xml.c_str()));
        Model* m = mm.CreateModel(doc.first_child(), 1000, 1000);
        REQUIRE(m != nullptr);
        return m;
    }
    // Whole has the models, Parts their submodels, Outer a group, and Deep a group of groups and a submodel.
    GroupsOfReplaced(const std::string& type = "RGB Nodes") {
        Add(Xml("A", 5, type, "1-2", ""));
        Add(Xml("B", 5, type, "1-2", ""));
        pugi::xml_document doc;
        REQUIRE(doc.load_string(R"(<modelGroups><modelGroup name="Whole" models="A,B" layout="minimalGrid" GridSize="400" LayoutGroup="Default"/>
            <modelGroup name="Parts" models="A/Part,B/Part" layout="minimalGrid" GridSize="400" LayoutGroup="Default"/>
            <modelGroup name="Outer" models="Whole" layout="minimalGrid" GridSize="400" LayoutGroup="Default"/>
            <modelGroup name="Deep" models="Outer,A/Part" layout="minimalGrid" GridSize="400" LayoutGroup="Default"/></modelGroups>)"));
        mm.LoadGroups(doc.first_child(), 1000, 1000);
        Settle();
    }
    // What follows a layout edit before the groups are used again.
    void Settle() {
        mm.RecalcStartChannels();
        for (const char* g : kGroupsOfReplaced) Group(g)->CheckForChanges();
    }
    std::vector<uint32_t> Rebuilds() {
        return { Group("Whole")->GetRebuildCount(), Group("Parts")->GetRebuildCount(), Group("Outer")->GetRebuildCount() };
    }
    void MakeNodes() {
        for (const char* g : kGroupsOfReplaced) Group(g)->EnsureNodes();
    }
    // No group points at a model that is gone.
    void CheckPointers() {
        for (const char* name : kGroupsOfReplaced) {
            INFO(name);
            ModelGroup* g = Group(name);
            for (Model* m : g->Models()) CHECK(mm.IsModelValid(m));
            for (Model* m : g->ActiveModels()) CHECK(mm.IsModelValid(m));
            if (!g->HasNodes()) continue;
            for (uint32_t i = 0; i < g->GetNodeCount(); ++i) CHECK(mm.IsModelValid(g->GetNode(i)->model));
        }
    }
    // What a group holds, one line per node: enough to see a copy that is not the member's node any more.
    static std::vector<std::string> Held(ModelGroup* g) {
        g->EnsureNodes();
        std::vector<std::string> out;
        std::string ranges = std::to_string(g->GetDefaultBufferWi()) + "x" + std::to_string(g->GetDefaultBufferHt());
        for (const auto& r : g->GetChannelRanges()) ranges += " " + std::to_string(r.first) + "+" + std::to_string(r.second);
        out.push_back(ranges);
        for (uint32_t i = 0; i < g->GetNodeCount(); ++i) {
            const NodeBaseClass* n = g->GetNode(i);
            out.push_back(n->model->GetFullName() + " ch" + std::to_string(n->ActChan) + " " + n->GetNodeType() + " '" + n->GetName() + "' " +
                          std::to_string(n->Coords[0].bufX) + "," + std::to_string(n->Coords[0].bufY) + " " + std::to_string(n->Coords[0].screenX) + "," +
                          std::to_string(n->Coords[0].screenY));
        }
        return out;
    }
    std::vector<std::vector<std::string>> AllHeld() {
        std::vector<std::vector<std::string>> out;
        for (const char* g : kGroupsOfReplaced) out.push_back(Held(Group(g)));
        return out;
    }
    // Every group holds what a rebuild now would give it, and points at models that exist.
    void CheckGroups() {
        MakeNodes();
        CheckPointers();
        for (const char* name : kGroupsOfReplaced) {
            INFO(name);
            ModelGroup* g = Group(name);
            const auto held = Held(g);
            g->RebuildBuffers();
            CHECK(held == Held(g));
        }
    }
};

} // namespace

TEST_CASE("Groups of any depth follow a replaced model, and go back with it", "[modelcore][manager][groups]") {
    struct Edit {
        const char* what;
        int nodes;
        const char* type;
        const char* subLine;
        const char* extra;
        const char* start;
        bool seen; // some group gets other nodes from it
    };
    const Edit edit = GENERATE(Edit{ "nothing", 5, "RGB Nodes", "1-2", "", "1", false },
                               Edit{ "description", 5, "RGB Nodes", "1-2", "Description=\"new\"", "1", false },
                               Edit{ "longer", 8, "RGB Nodes", "1-2", "", "1", true },
                               Edit{ "shorter", 3, "RGB Nodes", "1-2", "", "1", true },
                               Edit{ "colour order", 5, "GRB Nodes", "1-2", "", "1", true },
                               Edit{ "four channels", 5, "WRGB Nodes", "1-2", "", "1", true },
                               Edit{ "start channel", 5, "RGB Nodes", "1-2", "", "51", true },
                               Edit{ "bigger submodel", 5, "RGB Nodes", "1-4", "", "1", true },
                               Edit{ "submodel of other nodes", 5, "RGB Nodes", "3-4", "", "1", true },
                               Edit{ "node names", 5, "RGB Nodes", "1-2", "NodeNames=\"a,b,c,d,e\"", "1", true },
                               Edit{ "moved", 5, "RGB Nodes", "1-2", "WorldPosX=\"50\"", "1", true },
                               Edit{ "moved to the back", 5, "RGB Nodes", "1-2", "WorldPosZ=\"50\"", "1", false },
                               Edit{ "turned in 3D", 5, "RGB Nodes", "1-2", "Z2=\"60\"", "1", false });
    const bool loaded = GENERATE(false, true);
    INFO(edit.what << (loaded ? ", nodes made" : ", no nodes yet"));
    GroupsOfReplaced f;
    if (loaded) f.MakeNodes();

    f.mm.ReplaceModel("A", f.Again("A", edit.nodes, edit.type, edit.subLine, edit.extra, edit.start));
    f.CheckPointers(); // the old model is gone now, not after the next recalculation
    f.Settle();
    f.CheckGroups();
    const auto after = f.AllHeld();

    f.mm.ReplaceModel("A", f.Again("A"));
    f.CheckPointers();
    f.Settle();
    f.CheckGroups();
    const auto undone = f.AllHeld();
    CHECK(undone == GroupsOfReplaced().AllHeld());
    if (edit.seen) CHECK(after != undone);
}

TEST_CASE("Groups are rebuilt for a replacement that moved, went inactive or was renamed", "[modelcore][manager][groups]") {
    GroupsOfReplaced f;
    const bool loaded = GENERATE(false, true);
    if (loaded) f.MakeNodes();
    f.mm.ReplaceModel("A", f.Again("A", 5, "RGB Nodes", "1-2", "WorldPosX=\"50\""));
    f.mm.RecalcStartChannels();
    f.CheckGroups();
    f.mm.ReplaceModel("A", f.Again("A", 5, "RGB Nodes", "1-2", "Active=\"0\""));
    f.mm.RecalcStartChannels();
    CHECK(f.Group("Whole")->ActiveModels().size() == 1);
    f.CheckGroups();
    f.mm.ReplaceModel("A", f.Again("C"));
    f.mm.RecalcStartChannels();
    CHECK(f.Group("Whole")->GetModelCount() == 1);
    f.CheckGroups();
}

TEST_CASE("A submodel that goes with a replacement leaves its groups, and is back when it is", "[modelcore][manager][groups]") {
    GroupsOfReplaced f;
    const bool loaded = GENERATE(false, true);
    if (loaded) f.MakeNodes();
    std::string xml = f.Xml("A", 5, "RGB Nodes", "1-2", "");
    const size_t at = xml.find("\"Part\"");
    REQUIRE(at != std::string::npos);
    f.mm.ReplaceModel("A", f.Make(xml.replace(at, 6, "\"Other\"")));
    f.CheckPointers();
    f.Settle();
    f.CheckPointers();
    CHECK(f.Group("Parts")->GetModelCount() == 1);
    CHECK(f.Group("Deep")->GetModelCount() == 1);
    CHECK(f.Group("Whole")->GetModelCount() == 2);

    f.mm.ReplaceModel("A", f.Again("A"));
    f.CheckPointers();
    f.Settle();
    CHECK(f.Group("Parts")->GetModelCount() == 2);
    f.CheckGroups();
    CHECK(f.AllHeld() == GroupsOfReplaced().AllHeld());
}

TEST_CASE("A group works white out the way the replaced model does", "[modelcore][manager][groups]") {
    // How white is worked out is in the group's own copies of the nodes, and in nothing a channel pass compares.
    GroupsOfReplaced f("WRGB Nodes");
    const bool loaded = GENERATE(false, true);
    if (loaded) f.MakeNodes();
    using Bytes = std::vector<int>;
    auto check = [&](const std::string& handling, const Bytes& want) {
        INFO(handling);
        f.mm.ReplaceModel("A", f.Again("A", 5, "WRGB Nodes", "1-2", "RGBWHandling=\"" + handling + "\""));
        f.Settle();
        f.MakeNodes();
        for (const char* name : kGroupsOfReplaced) {
            INFO(name);
            ModelGroup* g = f.Group(name);
            int ofA = 0;
            for (uint32_t i = 0; i < g->GetNodeCount(); ++i) {
                NodeBaseClass* n = g->GetNode(i);
                if (n->model->GetFullName().rfind("A", 0) != 0) continue;
                ++ofA;
                unsigned char out[4] = { 9, 9, 9, 9 };
                n->SetColor(xlColor(255, 255, 255));
                n->GetForChannels(out);
                CHECK(Bytes(out, out + 4) == want);
            }
            CHECK(ofA > 0);
        }
    };
    check("White Only", { 255, 0, 0, 0 });
    check("RGB Only", { 0, 255, 255, 255 });
    check("White Only", { 255, 0, 0, 0 });
}

TEST_CASE("A model chained behind a longer replacement moves in its groups too", "[modelcore][manager][groups]") {
    GroupsOfReplaced f;
    const bool loaded = GENERATE(false, true);
    if (loaded) f.MakeNodes();
    f.mm.ReplaceModel("B", f.Again("B", 5, "RGB Nodes", "1-2", "", ">A:1"));
    f.Settle();
    f.CheckGroups();
    auto lastOf = [&](const char* group) {
        ModelGroup* g = f.Group(group);
        g->EnsureNodes();
        return (int)g->GetNode(g->GetNodeCount() - 1)->ActChan;
    };
    CHECK(lastOf("Whole") == 15 + 4 * 3); // B's last node, behind 5 nodes of A
    CHECK(lastOf("Parts") == 15 + 3);
    f.mm.ReplaceModel("A", f.Again("A", 9));
    f.Settle();
    CHECK(lastOf("Whole") == 27 + 4 * 3);
    CHECK(lastOf("Outer") == 27 + 4 * 3);
    CHECK(lastOf("Parts") == 27 + 3);
    f.CheckGroups();
}

TEST_CASE("A group follows a replaced model that makes its own nodes for groups", "[modelcore][manager][groups]") {
    // Where the nozzles are and what each channel does is only in the nodes the emitter makes for the group. The
    // names are saved ones: without them the new model has no node names yet, and that alone rebuilds the group.
    ShowFixture f;
    auto xml = [](const std::string& extra) {
        return "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"4\" "
               "FountainColor=\"1\" NodeNames=\"a,b\" ScaleX=\"200\" ScaleY=\"200\" ScaleZ=\"200\" " + extra + "/>";
    };
    f.Add(xml(""));
    pugi::xml_document doc;
    REQUIRE(doc.load_string(R"(<modelGroups><modelGroup name="G" models="F" layout="minimalGrid" GridSize="400" LayoutGroup="Default"/></modelGroups>)"));
    f.mm.LoadGroups(doc.first_child(), 1000, 1000);
    f.mm.RecalcStartChannels();
    ModelGroup* g = f.Group("G");
    const bool loaded = GENERATE(false, true);
    if (loaded) g->EnsureNodes();
    g->CheckForChanges();
    const int line = g->GetDefaultBufferWi();

    REQUIRE(doc.load_string(xml("EmitterArrangement=\"1\"").c_str()));
    f.mm.ReplaceModel("F", f.mm.CreateModel(doc.first_child(), 1000, 1000));
    f.mm.RecalcStartChannels();
    g->CheckForChanges();
    const int ring = g->GetDefaultBufferWi(); // read by callers that make no nodes
    const float x = g->GetNode(0)->Coords[0].screenX;
    CHECK(ring != line);
    g->RebuildBuffers();
    CHECK(g->GetDefaultBufferWi() == ring);
    CHECK(g->GetNode(0)->Coords[0].screenX == x);
}

TEST_CASE("Replacing models resets their groups once", "[modelcore][manager][groups]") {
    GroupsOfReplaced f;
    const auto before = f.Rebuilds();
    {
        ModelManager::Replacements r(f.mm);
        r.Replace("A", f.Again("A", 7));
        r.Replace("B", f.Again("B", 9));
        r.Finish();
    }
    f.mm.RecalcStartChannels();
    for (const char* g : { "Whole", "Parts", "Outer" }) CHECK_FALSE(f.Group(g)->CheckForChanges());
    CHECK(f.Rebuilds() == std::vector<uint32_t>{ before[0] + 1, before[1] + 1, before[2] + 1 });
    CHECK(f.Group("Whole")->GetBuiltNodeCount() == 16);
    f.CheckGroups();
}

TEST_CASE("Groups take over a replaced model that gives them the same", "[modelcore][manager][groups]") {
    GroupsOfReplaced f;
    const bool loaded = GENERATE(false, true);
    if (loaded) f.MakeNodes();
    auto before = f.Rebuilds();
    // A property no group looks at.
    f.mm.ReplaceModel("A", f.Again("A", 5, "RGB Nodes", "1-2", "Description=\"new\""));
    f.mm.RecalcStartChannels();
    for (const char* g : { "Whole", "Parts", "Outer" }) CHECK_FALSE(f.Group(g)->CheckForChanges());
    CHECK(f.Rebuilds() == before);
    f.CheckGroups();

    // Only the groups with the submodel in them see it change.
    before = f.Rebuilds();
    f.mm.ReplaceModel("A", f.Again("A", 5, "RGB Nodes", "1-4"));
    f.mm.RecalcStartChannels();
    for (const char* g : { "Whole", "Parts", "Outer" }) f.Group(g)->CheckForChanges();
    CHECK(f.Rebuilds() == std::vector<uint32_t>{ before[0], before[1] + 1, before[2] });
    CHECK(f.Group("Parts")->GetBuiltNodeCount() == 6);
    f.CheckGroups();
}

TEST_CASE("A group holding copies of nodes that are more than plain RGB is rebuilt", "[modelcore][manager][groups]") {
    // How white is worked out is in the copies, but not in what a start channel pass compares.
    GroupsOfReplaced f("WRGB Nodes");
    auto before = f.Rebuilds();
    f.mm.ReplaceModel("A", f.Again("A", 5, "WRGB Nodes", "1-2", "RGBWHandling=\"White Only\""));
    CHECK(f.Rebuilds() == before);
    f.MakeNodes();
    before = f.Rebuilds();
    f.mm.ReplaceModel("A", f.Again("A", 5, "WRGB Nodes", "1-2", "RGBWHandling=\"RGB Only\""));
    CHECK(f.Rebuilds() == std::vector<uint32_t>{ before[0] + 1, before[1] + 1, before[2] + 1 });
    f.CheckGroups();
}
