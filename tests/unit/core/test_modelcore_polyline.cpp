#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "models/Model.h"
#include "models/ModelManager.h"
#include "models/Node.h"
#include "models/PolyLineModel.h"
#include "outputs/OutputManager.h"

using Catch::Approx;

namespace {

struct ShowFixture {
    OutputManager om;
    ModelManager mm{ &om };

    PolyLineModel* Add(const std::string& attrs) {
        std::string xml = "<model name=\"P\" DisplayAs=\"Poly Line\" StartChannel=\"1\" " + attrs + "/>";
        pugi::xml_document doc;
        REQUIRE(doc.load_string(xml.c_str()));
        Model* m = mm.createAndAddModel(doc.first_child(), 100, 100);
        REQUIRE(m != nullptr);
        mm.RecalcStartChannels();
        auto* p = dynamic_cast<PolyLineModel*>(m);
        REQUIRE(p != nullptr);
        return p;
    }
};

// An L: along x from (0,0) to (10,0), then up to (10,10). Screen coordinates
// are normalised to the unit square.
const std::string kL = "NumPoints=\"3\" PointData=\"0.0,0.0,0.0,10.0,0.0,0.0,10.0,10.0,0.0\"";

struct XY {
    float x, y;
};
XY Screen(const Model* m, int n, int c = 0) {
    const auto& co = m->GetNode(n)->Coords[c];
    return { co.screenX, co.screenY };
}

} // namespace

TEST_CASE("Poly line individual segments place each segment's lights on it", "[modelcore][polyline]") {
    ShowFixture f;
    auto* p = f.Add(kL + " Seg1=\"3\" Seg2=\"5\"");
    CHECK_FALSE(p->GetAutoDistribute());
    REQUIRE(p->GetNodeCount() == 8);
    CHECK(p->GetNumSegments() == 2);
    CHECK(p->GetNumStrands() == 2);
    CHECK(p->GetPolyLineSize(0) == 3);
    CHECK(p->GetPolyLineSize(1) == 5);
    CHECK(p->GetPolyLineSize(2) == 0);
    CHECK(p->GetStrandLength(1) == 5);
    CHECK(p->MapToNodeIndex(1, 2) == 5);
    CHECK(p->GetDropPoints() == 8);

    // lights sit at the centres of equal slots along each segment
    const float seg0[] = { 1.0f / 6, 0.5f, 5.0f / 6 };
    for (int i = 0; i < 3; ++i) {
        INFO(i);
        CHECK(Screen(p, i).x == Approx(seg0[i]).margin(1e-4));
        CHECK(Screen(p, i).y == Approx(0.0f).margin(1e-4));
    }
    for (int i = 0; i < 5; ++i) {
        INFO(i);
        CHECK(Screen(p, 3 + i).x == Approx(1.0f).margin(1e-4));
        CHECK(Screen(p, 3 + i).y == Approx(0.1f + 0.2f * i).margin(1e-4));
    }
    // and in wiring order in the buffer
    for (uint32_t i = 0; i < p->GetNodeCount(); ++i) {
        CHECK(p->GetNode(i)->Coords[0].bufX == (int)i);
        CHECK(p->NodeStartChannel(i) == (int32_t)(3 * i));
    }
    CHECK(p->IsNodeFirst(0));
    CHECK_FALSE(p->IsNodeFirst(7));
}

TEST_CASE("Poly line corners move the end lights onto the corner", "[modelcore][polyline]") {
    ShowFixture f;
    // a leading start corner pushes the first light a whole gap in; a trailing
    // middle corner gives the corner light to the second segment
    auto* p = f.Add(kL + " Seg1=\"3\" Seg2=\"5\" Corner1=\"Leading Segment\" Corner2=\"Trailing Segment\"");
    REQUIRE(p->GetNodeCount() == 8);
    auto corners = p->GetCorners();
    REQUIRE(corners.size() == 3);
    CHECK(corners[0] == "Leading Segment");
    CHECK(corners[1] == "Trailing Segment");
    CHECK(corners[2] == "Neither");
    // segment 0: lead 1.0, trail 1.0 -> 4 gaps of 3/4
    CHECK(Screen(p, 0).x == Approx(0.25f).margin(1e-4));
    CHECK(Screen(p, 2).x == Approx(0.75f).margin(1e-4));
    // segment 1: lead 0.0, trail 0.5 -> starts exactly at the corner
    CHECK(Screen(p, 3).x == Approx(1.0f).margin(1e-4));
    CHECK(Screen(p, 3).y == Approx(0.0f).margin(1e-4));
    CHECK(Screen(p, 4).y == Approx(1.0f / 4.5f).margin(1e-4));
}

TEST_CASE("Poly line auto distribution spaces lights by length", "[modelcore][polyline]") {
    ShowFixture f;
    auto* p = f.Add(kL + " NodesPerString=\"10\"");
    CHECK(p->GetAutoDistribute());
    REQUIRE(p->GetNodeCount() == 10);
    // ten lights over a path 20 long: one every 2 units (0.2 normalised),
    // first along the bottom, then up the side
    std::vector<XY> pts;
    for (int i = 0; i < 10; ++i) pts.push_back(Screen(p, i));
    for (int i = 1; i < 10; ++i) {
        INFO(i);
        float step = std::abs(pts[i].x - pts[i - 1].x) + std::abs(pts[i].y - pts[i - 1].y);
        CHECK(step == Approx(0.2f).margin(1e-3));
    }
    for (auto& q : pts) {
        bool onBottom = std::abs(q.y) < 1e-3f && q.x >= -1e-3f && q.x <= 1.0f + 1e-3f;
        bool onSide = std::abs(q.x - 1.0f) < 1e-3f && q.y >= -1e-3f && q.y <= 1.0f + 1e-3f;
        CHECK((onBottom || onSide));
    }
    // the per segment counts are worked out from where the lights landed
    CHECK(p->GetPolyLineSize(0) + p->GetPolyLineSize(1) == 10);
    CHECK(p->GetSegmentsSizes()[0] == p->GetPolyLineSize(0));
}

TEST_CASE("Poly line setting one segment size stops spreading the lights evenly", "[modelcore][polyline]") {
    ShowFixture f;
    auto* p = f.Add(kL + " NodesPerString=\"10\"");
    REQUIRE(p->GetAutoDistribute());
    REQUIRE(p->GetSegmentsSizes() == std::vector<int>{ 5, 5 });

    p->SetSegmentSize(0, 8);
    p->Reinitialize();
    CHECK_FALSE(p->GetAutoDistribute());
    CHECK(p->GetSegmentsSizes() == std::vector<int>{ 8, 5 });
    CHECK(p->GetNodeCount() == 13);

    // 0 leaves a gap in the line
    p->SetSegmentSize(0, 0);
    p->Reinitialize();
    CHECK(p->GetSegmentsSizes() == std::vector<int>{ 0, 5 });
    CHECK(p->GetNodeCount() == 5);

    // a segment that does not exist changes nothing
    ShowFixture g;
    auto* q = g.Add(kL + " NodesPerString=\"10\"");
    q->SetSegmentSize(-1, 8);
    q->SetSegmentSize(2, 8);
    q->Reinitialize();
    CHECK(q->GetAutoDistribute());
    CHECK(q->GetSegmentsSizes() == std::vector<int>{ 5, 5 });
    CHECK(q->GetNodeCount() == 10);
}

TEST_CASE("Poly line auto distribution centres lights in their slots", "[modelcore]") {
    ShowFixture f;
    auto* p = f.Add(kL + " NodesPerString=\"10\"");
    REQUIRE(p->GetNodeCount() == 10);
    for (int i = 0; i < 5; ++i) {
        INFO(i);
        CHECK(Screen(p, i).x == Approx(0.1f + 0.2f * i).margin(1e-3));
        CHECK(Screen(p, 5 + i).y == Approx(0.1f + 0.2f * i).margin(1e-3));
    }
    ShowFixture g;
    auto* s = g.Add("NumPoints=\"2\" PointData=\"0.0,0.0,0.0,10.0,3.0,0.0\" NodesPerString=\"4\"");
    for (int i = 0; i < 4; ++i) {
        CHECK(Screen(s, i).x == Approx(0.125f + 0.25f * i).margin(1e-3));
    }
    // an arch's lights should then be symmetric about its middle
    ShowFixture h;
    auto* a = h.Add("NumPoints=\"2\" PointData=\"0.0,0.0,0.0,10.0,0.0,0.0\" cPointData=\"0,3.0,5.0,0.0,7.0,5.0,0.0\" NodesPerString=\"5\"");
    CHECK(Screen(a, 2).x == Approx(0.5f).margin(0.02f));
    CHECK(Screen(a, 0).y == Approx(Screen(a, 4).y).margin(0.01f));
}

TEST_CASE("Poly line line segments buffer gives each segment a row", "[modelcore][polyline]") {
    ShowFixture f;
    auto* p = f.Add(kL + " Seg1=\"3\" Seg2=\"5\"");
    const auto& styles = p->GetBufferStyles();
    CHECK(std::find(styles.begin(), styles.end(), "Line Segments") != styles.end());
    std::vector<NodeBaseClassPtr> nodes;
    int bw = 0, bh = 0;
    p->InitRenderBufferNodes("Line Segments", "2D", "None", nodes, bw, bh, 0);
    CHECK(bw == 5);
    CHECK(bh == 2);
    REQUIRE(nodes.size() == 8);
    // the three lights of the short segment are stretched across the row
    CHECK(nodes[0]->Coords[0].bufX == 0);
    CHECK(nodes[1]->Coords[0].bufX == 2);
    CHECK(nodes[2]->Coords[0].bufX == 4);
    for (int i = 0; i < 3; ++i) CHECK(nodes[i]->Coords[0].bufY == 0);
    for (int i = 0; i < 5; ++i) {
        CHECK(nodes[3 + i]->Coords[0].bufX == i);
        CHECK(nodes[3 + i]->Coords[0].bufY == 1);
    }

    nodes.clear();
    p->InitRenderBufferNodes("Per Model Default", "2D", "None", nodes, bw, bh, 0);
    CHECK(bw == 8);
    CHECK(bh == 1);
}

TEST_CASE("Poly line line segments buffer walks lights, not nodes", "[modelcore][polyline]") {
    // one node holding every light
    ShowFixture f;
    auto* p = f.Add(kL + " Seg1=\"2\" Seg2=\"3\" StringType=\"Single Color Red\"");
    REQUIRE(p->GetNodeCount() == 1);
    std::vector<NodeBaseClassPtr> nodes;
    int bw = 0, bh = 0;
    p->InitRenderBufferNodes("Line Segments", "2D", "None", nodes, bw, bh, 0);
    CHECK(bw == 3);
    CHECK(bh == 2);
    REQUIRE(nodes.size() == 1);
    REQUIRE(nodes[0]->Coords.size() == 5);
    CHECK(nodes[0]->Coords[0].bufY == 0);
    CHECK(nodes[0]->Coords[1].bufY == 0);
    for (int i = 0; i < 3; ++i) {
        CHECK(nodes[0]->Coords[2 + i].bufY == 1);
        CHECK(nodes[0]->Coords[2 + i].bufX == i);
    }

    // several lights per node: more lights than nodes
    ShowFixture g;
    auto* q = g.Add(kL + " NodesPerString=\"4\" LightsPerNode=\"3\"");
    REQUIRE(q->GetNodeCount() == 4);
    nodes.clear();
    q->InitRenderBufferNodes("Line Segments", "2D", "None", nodes, bw, bh, 0);
    CHECK(bh == 2);
    REQUIRE(nodes.size() == 4);
    int lights = 0;
    for (const auto& n : nodes) {
        REQUIRE(n->Coords.size() == 3);
        for (const auto& co : n->Coords) {
            CHECK(co.bufX >= 0);
            CHECK(co.bufX < bw);
            CHECK(co.bufY >= 0);
            CHECK(co.bufY < bh);
            ++lights;
        }
    }
    CHECK(lights == q->GetPolyLineSize(0) + q->GetPolyLineSize(1));
    // the first light is on the first segment and the last on the second
    CHECK(nodes[0]->Coords[0].bufY == 0);
    CHECK(nodes[3]->Coords[2].bufY == 1);
}

TEST_CASE("Poly line line segments buffer with typed segment sizes counts nodes", "[modelcore][polyline]") {
    ShowFixture f;
    auto* p = f.Add(kL + " Seg1=\"3\" Seg2=\"5\" LightsPerNode=\"3\"");
    REQUIRE_FALSE(p->GetAutoDistribute());
    REQUIRE(p->GetNodeCount() == 8);
    std::vector<NodeBaseClassPtr> nodes;
    int bw = 0, bh = 0;
    p->InitRenderBufferNodes("Line Segments", "2D", "None", nodes, bw, bh, 0);
    CHECK(bw == 5);
    CHECK(bh == 2);
    REQUIRE(nodes.size() == 8);
    const int expectX[8] = { 0, 2, 4, 0, 1, 2, 3, 4 };
    for (int n = 0; n < 8; ++n) {
        REQUIRE(nodes[n]->Coords.size() == 3);
        for (const auto& co : nodes[n]->Coords) {
            CHECK(co.bufX == expectX[n]);
            CHECK(co.bufY == (n < 3 ? 0 : 1));
        }
    }
}

TEST_CASE("Poly line line segments buffer puts a whole drop in one cell", "[modelcore][polyline]") {
    ShowFixture f;
    auto* p = f.Add(kL + " Seg1=\"2\" Seg2=\"1\" DropPattern=\"3\"");
    REQUIRE_FALSE(p->GetAutoDistribute());
    REQUIRE(p->GetNodeCount() == 9);
    std::vector<NodeBaseClassPtr> nodes;
    int bw = 0, bh = 0;
    p->InitRenderBufferNodes("Line Segments", "2D", "None", nodes, bw, bh, 0);
    CHECK(bw == 2);
    CHECK(bh == 2);
    REQUIRE(nodes.size() == 9);
    const int expectX[9] = { 0, 0, 0, 1, 1, 1, 1, 1, 1 };
    for (int n = 0; n < 9; ++n) {
        REQUIRE(nodes[n]->Coords.size() == 1);
        CHECK(nodes[n]->Coords[0].bufX == expectX[n]);
        CHECK(nodes[n]->Coords[0].bufY == (n < 6 ? 0 : 1));
    }

    // a single colour string: one node holding every light of every drop
    ShowFixture g;
    auto* q = g.Add(kL + " Seg1=\"2\" Seg2=\"1\" DropPattern=\"3\" StringType=\"Single Color Red\"");
    REQUIRE_FALSE(q->GetAutoDistribute());
    REQUIRE(q->GetNodeCount() == 1);
    nodes.clear();
    q->InitRenderBufferNodes("Line Segments", "2D", "None", nodes, bw, bh, 0);
    CHECK(bw == 2);
    CHECK(bh == 2);
    REQUIRE(nodes.size() == 1);
    REQUIRE(nodes[0]->Coords.size() == 9);
    for (int l = 0; l < 9; ++l) {
        CHECK(nodes[0]->Coords[l].bufX == expectX[l]);
        CHECK(nodes[0]->Coords[l].bufY == (l < 6 ? 0 : 1));
    }
}

TEST_CASE("Poly line line segments buffer with auto split lights and a drop pattern", "[modelcore][polyline]") {
    ShowFixture f;
    auto* p = f.Add(kL + " NodesPerString=\"12\" DropPattern=\"3\" LightsPerNode=\"2\"");
    REQUIRE(p->GetAutoDistribute());
    std::vector<NodeBaseClassPtr> nodes;
    int bw = 0, bh = 0;
    p->InitRenderBufferNodes("Line Segments", "2D", "None", nodes, bw, bh, 0);
    // four drops of three nodes, two on each segment, each drop in one cell
    CHECK(bw == 2);
    CHECK(bh == 2);
    REQUIRE(nodes.size() == 12);
    for (int n = 0; n < 12; ++n) {
        REQUIRE(nodes[n]->Coords.size() == 2);
        for (const auto& co : nodes[n]->Coords) {
            CHECK(co.bufX == (n / 3) % 2);
            CHECK(co.bufY == n / 6);
        }
    }
}

TEST_CASE("Poly line line segments buffer keeps lights past the segment sizes inside it", "[modelcore][polyline]") {
    ShowFixture f;
    auto* p = f.Add(kL + " Seg1=\"3\" Seg2=\"5\"");
    REQUIRE(p->GetNodeCount() == 8);
    // segment sizes that no longer add up to the node count
    p->SetSegmentSize(1, 2);
    std::vector<NodeBaseClassPtr> nodes;
    int bw = 0, bh = 0;
    p->InitRenderBufferNodes("Line Segments", "2D", "None", nodes, bw, bh, 0);
    CHECK(bw == 3);
    CHECK(bh == 2);
    REQUIRE(nodes.size() == 8);
    const int expectX[8] = { 0, 1, 2, 0, 2, 2, 2, 2 };
    for (int n = 0; n < 8; ++n) {
        REQUIRE(nodes[n]->Coords.size() == 1);
        CHECK(nodes[n]->Coords[0].bufX == expectX[n]);
        CHECK(nodes[n]->Coords[0].bufY == (n < 3 ? 0 : 1));
    }
}

TEST_CASE("Poly line curved segment bends the lights onto the curve", "[modelcore][polyline]") {
    ShowFixture f;
    // a symmetric arch: control points above the straight line between the ends
    auto* p = f.Add("NumPoints=\"2\" PointData=\"0.0,0.0,0.0,10.0,0.0,0.0\" cPointData=\"0,3.0,5.0,0.0,7.0,5.0,0.0\" NodesPerString=\"5\"");
    REQUIRE(p->GetNodeCount() == 5);
    // the lights climb the arch and come down the other side, never below the
    // chord and never above the apex (which normalises to y=1)
    CHECK(Screen(p, 0).y < Screen(p, 1).y);
    CHECK(Screen(p, 1).y < Screen(p, 2).y);
    CHECK(Screen(p, 4).y < Screen(p, 3).y);
    float topY = 0.0f;
    for (int i = 0; i < 5; ++i) {
        CHECK(Screen(p, i).y >= 0.0f);
        CHECK(Screen(p, i).y <= 1.0f + 1e-3f);
        topY = std::max(topY, Screen(p, i).y);
        if (i > 0) CHECK(Screen(p, i).x > Screen(p, i - 1).x);
    }
    CHECK(topY > 0.9f);

    // the same curve with an explicit segment size
    ShowFixture g;
    auto* q = g.Add("NumPoints=\"2\" PointData=\"0.0,0.0,0.0,10.0,0.0,0.0\" cPointData=\"0,3.0,5.0,0.0,7.0,5.0,0.0\" Seg1=\"5\"");
    REQUIRE(q->GetNodeCount() == 5);
    CHECK(Screen(q, 2).x == Approx(0.5f).margin(0.02f));
    CHECK(Screen(q, 2).y == Approx(1.0f).margin(0.02f));
    CHECK(Screen(q, 0).y < Screen(q, 2).y);
}

TEST_CASE("Poly line straight two point line follows its slope", "[modelcore][polyline]") {
    ShowFixture f;
    auto* p = f.Add("NumPoints=\"2\" PointData=\"0.0,0.0,0.0,10.0,3.0,0.0\" NodesPerString=\"4\"");
    REQUIRE(p->GetNodeCount() == 4);
    // both axes normalise to 0..1, so the lights run up the diagonal a quarter apart
    for (int i = 0; i < 4; ++i) {
        CHECK(Screen(p, i).y == Approx(Screen(p, i).x).margin(1e-4));
        if (i > 0) CHECK(Screen(p, i).x - Screen(p, i - 1).x == Approx(0.25f).margin(1e-3));
    }
}

TEST_CASE("Poly line upward drops grow from the bottom", "[modelcore][polyline]") {
    ShowFixture f;
    auto* p = f.Add("NumPoints=\"2\" PointData=\"0.0,0.0,0.0,10.0,0.0,0.0\" NodesPerString=\"5\" DropPattern=\"-3,2\"");
    REQUIRE(p->GetNodeCount() == 5);
    CHECK(p->GetDefaultBufferHt() == 3);
    CHECK(p->GetDefaultBufferWi() == 2);
    // first drop goes up from the bottom row, second hangs down from the top
    std::vector<std::pair<int, int>> cells;
    for (uint32_t i = 0; i < p->GetNodeCount(); ++i) {
        cells.push_back({ p->GetNode(i)->Coords[0].bufX, p->GetNode(i)->Coords[0].bufY });
    }
    CHECK(cells == std::vector<std::pair<int, int>>{ { 0, 0 }, { 0, 1 }, { 0, 2 }, { 1, 2 }, { 1, 1 } });
    // an upward drop's lights are above its anchor, a downward drop's below
    CHECK(Screen(p, 1).y > Screen(p, 0).y);
    CHECK(Screen(p, 4).y < Screen(p, 3).y);
}

TEST_CASE("Poly line spreads its drops evenly from the first point", "[modelcore][polyline]") {
    ShowFixture f;
    // Four drops on 20 units of line: one every 5, the third one at the corner.
    auto* p = f.Add(kL + " NodesPerString=\"12\" DropPattern=\"3\"");
    REQUIRE(p->GetAutoDistribute());
    REQUIRE(p->GetNodeCount() == 12);
    const XY top[] = { { 0.0f, 0.0f }, { 0.5f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 0.5f } };
    for (int drop = 0; drop < 4; ++drop) {
        INFO(drop);
        CHECK(Screen(p, drop * 3).x == Approx(top[drop].x).margin(1e-4));
        CHECK(Screen(p, drop * 3).y == Approx(top[drop].y).margin(1e-4));
    }
    CHECK(p->GetPolyLineSize(0) == 6);
    CHECK(p->GetPolyLineSize(1) == 6);
}

TEST_CASE("Poly line with many drops puts the one at a corner in the segment that starts there", "[modelcore][polyline]") {
    // Four sides of 10 with 112 drops each, enough for rounding to add up.
    ShowFixture f;
    auto* p = f.Add("NumPoints=\"5\" PointData=\"0.0,0.0,0.0,10.0,0.0,0.0,10.0,10.0,0.0,20.0,10.0,0.0,20.0,20.0,0.0\" NodesPerString=\"896\" DropPattern=\"2\"");
    REQUIRE(p->GetAutoDistribute());
    for (int segment = 0; segment < 4; ++segment) {
        INFO(segment);
        CHECK(p->GetPolyLineSize(segment) == 224);
    }
}

TEST_CASE("Poly line with a single drop hangs it from the first point", "[modelcore][polyline]") {
    // A string of 32 lights down a corner of a house, drawn as one drop. The third
    // point is back near the top.
    ShowFixture f;
    auto* p = f.Add("NumPoints=\"3\" PointData=\"0.0,9.0,0.0,0.0,-188.0,0.0,0.0,-2.0,0.0\" NodesPerString=\"32\" DropPattern=\"32\" ModelHeight=\"0.6\"");
    REQUIRE(p->GetAutoDistribute());
    REQUIRE(p->GetNodeCount() == 32);
    float lo = Screen(p, 0).y;
    float hi = lo;
    for (int i = 0; i < 32; ++i) {
        lo = std::min(lo, Screen(p, i).y);
        hi = std::max(hi, Screen(p, i).y);
    }
    // from the top of the model to just above its lowest point
    CHECK(hi == Approx(1.0f).margin(1e-4));
    CHECK(lo > 0.0f);
    CHECK(lo < 0.1f);
}

TEST_CASE("Poly line alternate nodes interleave a drop", "[modelcore][polyline]") {
    ShowFixture f;
    auto* p = f.Add("NumPoints=\"2\" PointData=\"0.0,0.0,0.0,10.0,0.0,0.0\" NodesPerString=\"8\" DropPattern=\"4\" AlternateNodes=\"true\"");
    REQUIRE(p->HasAlternateNodes());
    REQUIRE(p->GetNodeCount() == 8);
    std::vector<int> ys;
    for (int i = 0; i < 4; ++i) ys.push_back(p->GetNode(i)->Coords[0].bufY);
    // down every other cell, then back up the gaps
    CHECK(ys == std::vector<int>{ 3, 1, 0, 2 });
    std::vector<int> up;
    ShowFixture g;
    auto* q = g.Add("NumPoints=\"2\" PointData=\"0.0,0.0,0.0,10.0,0.0,0.0\" NodesPerString=\"4\" DropPattern=\"-4\" AlternateNodes=\"true\"");
    for (int i = 0; i < 4; ++i) up.push_back(q->GetNode(i)->Coords[0].bufY);
    CHECK(up == std::vector<int>{ 0, 2, 3, 1 });
}

TEST_CASE("Poly line with several lights per node gives each node all its coords", "[modelcore][polyline]") {
    ShowFixture f;
    auto* p = f.Add("NumPoints=\"2\" PointData=\"0.0,0.0,0.0,10.0,0.0,0.0\" NodesPerString=\"3\" LightsPerNode=\"2\"");
    REQUIRE(p->GetNodeCount() == 3);
    CHECK(p->GetLightsPerNode() == 2);
    std::set<float> xs;
    for (uint32_t i = 0; i < 3; ++i) {
        REQUIRE(p->GetNode(i)->Coords.size() == 2);
        xs.insert(p->GetNode(i)->Coords[0].screenX);
        xs.insert(p->GetNode(i)->Coords[1].screenX);
    }
    // six distinct lights along the line
    CHECK(xs.size() == 6);
    CHECK(*xs.begin() >= 0.0f);
    CHECK(*xs.rbegin() <= 1.0f);
}

TEST_CASE("Poly line single colour string is one node with every light", "[modelcore][polyline]") {
    ShowFixture f;
    auto* p = f.Add(kL + " NodesPerString=\"6\" StringType=\"Single Color Red\"");
    REQUIRE(p->GetNodeCount() == 1);
    CHECK(p->GetNode(0)->Coords.size() == 6);
    CHECK(p->GetNumStrands() == 1);
    CHECK(p->GetStrandLength(0) == 1);
    CHECK(p->GetDefaultBufferWi() == 1);
    // lights still follow the L
    CHECK(p->GetNode(0)->Coords[0].screenY == Approx(0.0f).margin(1e-3));
    CHECK(p->GetNode(0)->Coords[5].screenX == Approx(1.0f).margin(1e-3));

    ShowFixture g;
    auto* q = g.Add(kL + " Seg1=\"2\" Seg2=\"2\" StringType=\"Single Color Red\"");
    REQUIRE(q->GetNodeCount() == 1);
    REQUIRE(q->GetNode(0)->Coords.size() == 4);
    CHECK(q->GetNode(0)->Coords[3].screenX == Approx(1.0f).margin(1e-3));
    CHECK(q->GetNode(0)->Coords[3].screenY == Approx(0.75f).margin(1e-3));
}

TEST_CASE("Poly line strings split the lights", "[modelcore][polyline]") {
    ShowFixture f;
    auto* p = f.Add(kL + " NodesPerString=\"6\" PolyStrings=\"2\"");
    CHECK(p->GetNumStrings() == 2);
    CHECK(p->GetNumPhysicalStrings() == 2);
    CHECK(p->NodesPerString() == 3);
    CHECK(p->NodesPerString(1) == 3);
    for (uint32_t i = 0; i < 3; ++i) {
        CHECK(p->NodeStartChannel(i) == (int32_t)(3 * i));
    }

    ShowFixture g;
    auto* q = g.Add(kL + " Seg1=\"3\" Seg2=\"3\" PolyStrings=\"2\" PolyNode1=\"1\" PolyNode2=\"5\" Advanced=\"1\" String1=\"1\" String2=\"101\"");
    CHECK(q->NodesPerString(0) == 4);
    CHECK(q->NodesPerString(1) == 2);
    CHECK(q->NodeStartChannel(0) == 0);
    CHECK(q->NodeStartChannel(3) == 9);
    // the second string starts at node 5 on its own start channel
    CHECK(q->NodeStartChannel(4) == 100);
    CHECK(q->NodeStartChannel(5) == 103);
}

TEST_CASE("Poly line strings get consecutive channel ranges", "[modelcore]") {
    ShowFixture f;
    auto* p = f.Add(kL + " NodesPerString=\"6\" PolyStrings=\"2\"");
    for (uint32_t i = 0; i < 6; ++i) {
        CHECK(p->NodeStartChannel(i) == (int32_t)(3 * i));
    }
}

TEST_CASE("Poly line swap start and end reverses segments and corners", "[modelcore][polyline]") {
    ShowFixture f;
    auto* p = f.Add(kL + " Seg1=\"3\" Seg2=\"5\" Corner1=\"Leading Segment\" Corner2=\"Trailing Segment\"");
    REQUIRE(p->SupportsSwapStartEnd());
    p->SwapStartEnd();
    CHECK(p->GetSegmentsSizes() == std::vector<int>{ 5, 3 });
    CHECK(p->GetCorners() == std::vector<std::string>{ "Neither", "Leading Segment", "Trailing Segment" });
    REQUIRE(p->GetNodeCount() == 8);
    // the first light is now at the top of the old last segment
    CHECK(Screen(p, 0).x == Approx(1.0f).margin(1e-3));
    // new segment 0 has lead 0.5 (old trail) and trail 0.0 (old lead): 4.5 gaps
    CHECK(Screen(p, 0).y == Approx(1.0f - 1.0f / 9.0f).margin(1e-3));
    CHECK(Screen(p, 7).y == Approx(0.0f).margin(1e-3));

    // a locked model does not swap
    p->GetModelScreenLocation().Lock(true);
    p->SwapStartEnd();
    CHECK(p->GetSegmentsSizes() == std::vector<int>{ 5, 3 });
}

TEST_CASE("Poly line inserting and deleting handles splits and joins segments", "[modelcore][polyline]") {
    ShowFixture f;
    auto* p = f.Add(kL + " Seg1=\"4\" Seg2=\"5\"");
    p->InsertHandle(0, 1.0f, 1);
    CHECK(p->GetSegmentsSizes() == std::vector<int>{ 2, 2, 5 });
    p->Reinitialize();
    CHECK(p->GetNumSegments() == 3);
    CHECK(p->GetNodeCount() == 9);

    p->DeleteHandle(1);
    CHECK(p->GetSegmentsSizes() == std::vector<int>{ 2, 5 });
    CHECK(p->GetNumSegments() == 2);
    CHECK(p->GetNodeCount() == 7);

    p->AddHandle();
    CHECK(p->GetSegmentsSizes().back() == 50);
    CHECK(p->GetAutoDistribute());
}

TEST_CASE("Poly line drop pattern parsing", "[modelcore][polyline]") {
    ShowFixture f;
    auto* p = f.Add("NumPoints=\"2\" PointData=\"0.0,0.0,0.0,10.0,0.0,0.0\" NodesPerString=\"6\" DropPattern=\"0,-2\"");
    CHECK(p->GetDropPattern() == "0,-2");
    // a zero drop counts as one light; height is the longest drop
    CHECK(p->GetDefaultBufferHt() == 2);
    CHECK(p->GetNodeCount() == 6);
    CHECK(p->GetDefaultBufferWi() == 4);
}

// The points are in the model's own units and the layout multiplies them by
// the scale, so small point values with a large scale are not a level line.
TEST_CASE("Poly line with small point values and a large scale keeps its height", "[modelcore][polyline]") {
    ShowFixture f;
    // the L of kL, 50 units tall on the layout: 0.05 in point values at a scale of 1000
    auto* p = f.Add("NumPoints=\"3\" PointData=\"0.0,0.0,0.0,0.05,0.0,0.0,0.05,0.05,0.0\""
                    " ScaleX=\"1000\" ScaleY=\"1000\" ScaleZ=\"1000\" Seg1=\"3\" Seg2=\"5\"");
    REQUIRE(p->GetNodeCount() == 8);
    for (int i = 0; i < 3; ++i) {
        INFO(i);
        CHECK(Screen(p, i).y == Approx(0.0f).margin(1e-4));
    }
    for (int i = 0; i < 5; ++i) {
        INFO(i);
        CHECK(Screen(p, 3 + i).x == Approx(1.0f).margin(1e-4));
        CHECK(Screen(p, 3 + i).y == Approx(0.1f + 0.2f * i).margin(1e-4));
    }
}

TEST_CASE("Poly line from issue 7797 is not drawn flat", "[modelcore][polyline]") {
    ShowFixture f;
    // the roof line attached to the issue: 91 units tall on the layout, 0.091 in point values
    auto* p = f.Add("NumPoints=\"24\" PointData=\"0.072528,-0.063707,-0.111946,0.072876,0.027479,-0.061719,0.072876,-0.016501,0.037061,"
                    "0.063093,-0.016501,0.037061,0.063093,0.026907,-0.060435,0.052432,0.022106,-0.049652,0.052432,-0.016501,0.037061,"
                    "0.040677,-0.016501,0.037061,0.040677,0.016812,-0.037762,0.030279,0.012130,-0.027245,0.030279,-0.016501,0.037061,"
                    "0.022041,-0.016501,0.037061,0.022041,0.008420,-0.018913,0.011647,0.003739,-0.008400,0.011647,-0.016501,0.037061,"
                    "0.000178,-0.016501,0.037061,0.000178,-0.001425,0.003201,-0.008747,-0.005445,0.012228,-0.008747,-0.016501,0.037061,"
                    "-0.020163,-0.016501,0.037061,-0.020163,-0.010586,0.023775,-0.030570,-0.015272,0.034301,-0.030570,-0.016501,0.037061,"
                    "0.054221,-0.016501,0.037061\" ScaleX=\"1000\" ScaleY=\"1000\" ScaleZ=\"1000\""
                    " Seg1=\"0\" Seg2=\"12\" Seg3=\"2\" Seg4=\"11\" Seg5=\"2\" Seg6=\"10\" Seg7=\"1\" Seg8=\"9\" Seg9=\"2\" Seg10=\"8\""
                    " Seg11=\"1\" Seg12=\"7\" Seg13=\"2\" Seg14=\"6\" Seg15=\"1\" Seg16=\"4\" Seg17=\"2\" Seg18=\"3\" Seg19=\"1\""
                    " Seg20=\"3\" Seg21=\"1\" Seg22=\"2\" Seg23=\"10\" StringType=\"Single Color White\"");
    REQUIRE(p->GetNodeCount() == 1);
    const auto& coords = p->GetNode(0)->Coords;
    REQUIRE(coords.size() == 100);
    float lo = coords[0].screenY;
    float hi = coords[0].screenY;
    for (size_t i = 0; i < coords.size(); ++i) {
        lo = std::min(lo, coords[i].screenY);
        hi = std::max(hi, coords[i].screenY);
    }
    // segment 2 runs from the top of the model (y 0.027479) down to the eave (y -0.016501)
    CHECK(hi - lo > 0.4f);
    // its first light is half a gap below the top point
    const float top = 1.0f; // the second point is the highest of the model
    const float eave = (-0.016501f + 0.063707f) / (0.027479f + 0.063707f);
    CHECK(coords[0].screenY == Approx(top + (eave - top) / 24.0f).margin(1e-3));
}

TEST_CASE("Poly line with a small wobble is drawn level", "[modelcore][polyline]") {
    // 0.05 of a unit of height over 20 units of width: a wobble from drawing by hand
    const std::string wobble = "NumPoints=\"3\" PointData=\"0.0,0.0,0.0,10.0,0.05,0.0,20.0,0.0,0.0\" Seg1=\"3\" Seg2=\"3\"";
    {
        ShowFixture f;
        auto* p = f.Add(wobble);
        REQUIRE(p->GetNodeCount() == 6);
        for (int i = 0; i < 6; ++i) {
            INFO(i);
            CHECK(Screen(p, i).y == Approx(0.0f).margin(1e-6));
        }
    }
    {
        // made four times larger it is still under a layout unit tall
        ShowFixture f;
        auto* p = f.Add(wobble + " ScaleX=\"4\" ScaleY=\"4\" ScaleZ=\"4\"");
        REQUIRE(p->GetNodeCount() == 6);
        for (int i = 0; i < 6; ++i) {
            INFO(i);
            CHECK(Screen(p, i).y == Approx(0.0f).margin(1e-6));
        }
    }
    for (const char* scale : { "30", "300" }) {
        // and with drops, where the model is drawn as tall as a drop whatever the
        // scale: the top light of every drop stays on one line
        INFO(scale);
        const std::string sc = scale;
        ShowFixture f;
        auto* p = f.Add(wobble + " ScaleX=\"" + sc + "\" ScaleY=\"" + sc + "\" ScaleZ=\"" + sc + "\" DropPattern=\"3\"");
        REQUIRE(p->GetNodeCount() == 18);
        REQUIRE(p->GetDefaultBufferHt() == 3);
        int tops = 0;
        for (uint32_t i = 0; i < p->GetNodeCount(); ++i) {
            INFO(i);
            if (p->GetNode(i)->Coords[0].bufY == 2) {
                CHECK(Screen(p, i).y == Approx(0.0f).margin(1e-6));
                ++tops;
            }
        }
        CHECK(tops == 6);
    }
}

TEST_CASE("Poly line with a small scale keeps the height of its points", "[modelcore][polyline]") {
    ShowFixture f;
    // half a unit of height in point values is past the level check whatever the scale
    auto* p = f.Add("NumPoints=\"3\" PointData=\"0.0,0.0,0.0,100.0,0.5,0.0,200.0,0.0,0.0\""
                    " ScaleX=\"0.1\" ScaleY=\"0.1\" ScaleZ=\"0.1\" Seg1=\"3\" Seg2=\"3\"");
    REQUIRE(p->GetNodeCount() == 6);
    // the third light is five sixths of the way up the first segment
    CHECK(Screen(p, 2).y == Approx(5.0f / 6.0f).margin(1e-4));
    CHECK(Screen(p, 3).y == Approx(5.0f / 6.0f).margin(1e-4));
}

TEST_CASE("Poly line made taller by its scale gets its height at the next recalculation", "[modelcore][polyline]") {
    ShowFixture f;
    auto* p = f.Add("NumPoints=\"3\" PointData=\"0.0,0.0,0.0,10.0,0.05,0.0,20.0,0.0,0.0\" Seg1=\"3\" Seg2=\"3\"");
    REQUIRE(p->GetNodeCount() == 6);
    CHECK(Screen(p, 2).y == Approx(0.0f).margin(1e-6));

    // 0.05 of a unit at a scale of 30 is a unit and a half on the layout
    p->GetModelScreenLocation().SetScaleMatrix(glm::vec3(30.0f, 30.0f, 30.0f));
    f.mm.RecalcStartChannels();
    REQUIRE(p->GetNodeCount() == 6);
    CHECK(Screen(p, 2).y == Approx(5.0f / 6.0f).margin(1e-4));

    // and level again once it is small
    p->GetModelScreenLocation().SetScaleMatrix(glm::vec3(1.0f, 1.0f, 1.0f));
    f.mm.RecalcStartChannels();
    CHECK(Screen(p, 2).y == Approx(0.0f).margin(1e-6));
}
