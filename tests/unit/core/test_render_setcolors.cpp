// PixelBufferClass::SetColors loads a frame's channels into a layer (model
// blending's data layer). These compare it, pixel for pixel and node for node,
// with a node-by-node reference load built here from the public node API. The
// colours of plain RGB nodes are compared only where the blend may read them;
// anywhere else only their pixels count.

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <typeinfo>
#include <vector>

#include "models/DMX/DmxChannelNode.h"
#include "models/Model.h"
#include "render/DimmingCurve.h"
#include "render/PixelBuffer.h"
#include "render/RenderBuffer.h"

#include "support/TempDir.h"
#include "test_render_common.h"

using namespace renderhelp;

namespace {

std::string LineWith(const std::string& name, int startChannel, int nodes, const std::string& type, const std::string& inner,
                     const std::string& extra = "") {
    return "<model name=\"" + name + "\" DisplayAs=\"Single Line\" StartChannel=\"" + std::to_string(startChannel) +
           "\" NumStrings=\"1\" NodesPerString=\"" + std::to_string(nodes) + "\" StringType=\"" + type + "\" " + extra + ">" + inner + "</model>";
}

std::string Ramp(const std::string& id, double min, double max, double p1, double p2) {
    char buf[256];
    snprintf(buf, sizeof(buf), "Active=TRUE|Id=ID_VALUECURVE_%s|Type=Ramp|Min=%.2f|Max=%.2f|P1=%.2f|P2=%.2f|RV=TRUE|", id.c_str(), min, max, p1, p2);
    return buf;
}

// The node-by-node load: each node in order reads its channels (clamped at
// the end of the frame), takes its colour (with its model's dimming curve
// reversed) and writes it to every in-bounds coord.
void ReferenceSetColors(PixelBufferClass& pb, int layer, const uint8_t* fdata, unsigned int numChannels) {
    RenderBuffer& rb = pb.BufferForLayer(layer, -1);
    xlColor* px = rb.GetPixels();
    const int wi = rb.BufferWi;
    const int ht = rb.BufferHt;
    const size_t pixCnt = rb.GetPixelCount();
    for (const auto& n : rb.GetNodes()) {
        if (n == nullptr) {
            continue;
        }
        const size_t start = n->ActChan;
        if (start >= numChannels) {
            continue;
        }
        if (start + n->GetChanCount() > numChannels) {
            uint8_t tmp[128] = { 0 };
            if (n->GetChanCount() <= sizeof(tmp)) {
                memcpy(tmp, &fdata[start], numChannels - start);
                n->SetFromChannels(tmp);
            }
        } else {
            n->SetFromChannels(&fdata[start]);
        }
        xlColor color;
        n->GetColor(color);
        if (n->model != nullptr && n->model->GetDimmingCurve() != nullptr) {
            n->model->GetDimmingCurve()->reverse(color);
        }
        for (const auto& a : n->Coords) {
            if (rb.IsDmxBuffer()) {
                rb.SetPixel(a.bufX, a.bufY, color, false, false, true);
            } else if (a.bufX >= 0 && a.bufX < wi && a.bufY >= 0 && a.bufY < ht && (size_t)(a.bufY * wi + a.bufX) < pixCnt) {
                px[a.bufY * wi + a.bufX] = color;
            }
        }
    }
}

std::vector<uint8_t> Frame(size_t n, int seed) {
    std::vector<uint8_t> d(n);
    for (size_t i = 0; i < n; ++i) {
        d[i] = (uint8_t)(i * (7 + seed * 6) + seed * 41 + 3);
    }
    return d;
}

// The same non-zero start state in both buffers, so a pixel or node one side
// misses shows up.
void Seed(PixelBufferClass& pb, int layer) {
    RenderBuffer& rb = pb.BufferForLayer(layer, -1);
    xlColor* px = rb.GetPixels();
    for (size_t i = 0; i < rb.GetPixelCount(); ++i) {
        px[i] = xlColor((uint8_t)(i * 13 + 1), (uint8_t)(i * 29 + 2), (uint8_t)(i * 3 + 7), (uint8_t)(i * 17));
    }
    const auto& nodes = rb.GetNodes();
    for (size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i] != nullptr) {
            nodes[i]->SetColor(xlColor((uint8_t)(i * 11 + 9), (uint8_t)(i * 5 + 4), (uint8_t)(i * 23 + 6)));
        }
    }
}

bool SamePixel(const xlColor& a, const xlColor& b) {
    return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha;
}

bool IsPlain(const NodeBaseClass& n) {
    return typeid(n) == typeid(NodeBaseClass);
}

// `plainNodes`: the blend may read the colours of plain RGB nodes too.
void CheckSame(PixelBufferClass& got, PixelBufferClass& want, int layer, bool plainNodes = false) {
    RenderBuffer& g = got.BufferForLayer(layer, -1);
    RenderBuffer& w = want.BufferForLayer(layer, -1);
    REQUIRE(g.GetPixelCount() == w.GetPixelCount());
    int firstPixel = -1;
    for (size_t i = 0; i < g.GetPixelCount() && firstPixel < 0; ++i) {
        if (!SamePixel(g.GetPixels()[i], w.GetPixels()[i])) {
            firstPixel = (int)i;
        }
    }
    if (firstPixel >= 0) {
        INFO("pixel " << firstPixel << ": got " << g.GetPixels()[firstPixel].GetRGBA() << ", want " << w.GetPixels()[firstPixel].GetRGBA());
        CHECK(firstPixel == -1);
    }
    const auto& gn = g.GetNodes();
    const auto& wn = w.GetNodes();
    REQUIRE(gn.size() == wn.size());
    int firstNode = -1;
    for (size_t i = 0; i < gn.size() && firstNode < 0; ++i) {
        REQUIRE(gn[i] != nullptr);
        REQUIRE(wn[i] != nullptr);
        if (!plainNodes && IsPlain(*gn[i])) {
            continue;
        }
        xlColor gc, wc;
        gn[i]->GetColor(gc);
        wn[i]->GetColor(wc);
        uint8_t gb[128] = { 0 };
        uint8_t wb[128] = { 0 };
        REQUIRE(gn[i]->GetChanCount() <= sizeof(gb));
        gn[i]->GetForChannels(gb);
        wn[i]->GetForChannels(wb);
        if (!SamePixel(gc, wc) || memcmp(gb, wb, sizeof(gb)) != 0) {
            firstNode = (int)i;
        }
    }
    if (firstNode >= 0) {
        INFO("node " << firstNode);
        CHECK(firstNode == -1);
    }
}

ShowSpec MixedShow() {
    ShowSpec s;
    // 0-based channels: M 0-179, GRB 180-239, BGR 240-299, W 300-339,
    // R 340-349, Two 350-379, Curve 380-439, LB 440-447, BRG 448-507,
    // GBR 508-957. BRG and GBR rotate the channels, so unlike GRB and BGR
    // reading them in the wrong direction gives different colours.
    s.models = Matrix("M", 1, 6, 10) +
               LineWith("GRB", 181, 20, "GRB Nodes", "") +
               LineWith("BGR", 241, 20, "BGR Nodes", "") +
               LineWith("W", 301, 10, "RGBW Nodes", "") +
               LineWith("R", 341, 10, "Single Color Red", "") +
               LineWith("Two", 351, 10, "RGB Nodes", "", "LightsPerNode=\"2\"") +
               LineWith("Curve", 381, 20, "RGB Nodes", R"(<dimmingCurve><all gamma="2.2" brightness="-10"/></dimmingCurve>)") +
               "<model name=\"LB\" DisplayAs=\"DmxLightBar\" StartChannel=\"441\" StringType=\"Single Color White\" LightBarColumns=\"2\" "
               "LightBarCellChannels=\"RGB\" LightBarChannelsBefore=\"DS\"/>" +
               LineWith("BRG", 449, 20, "BRG Nodes", "") +
               LineWith("GBR", 509, 150, "GBR Nodes", "");
    // Inner and Nested both hold M, so Nested has two nodes on each of M's channels.
    s.groups = R"(<modelGroup name="Mix" models="M,GRB,W,R,Two,BGR,LB"/>)"
               R"(<modelGroup name="Inner" models="M,GRB"/>)"
               R"(<modelGroup name="Nested" models="Inner,M,BGR"/>)"
               R"(<modelGroup name="Curved" models="GRB,Curve"/>)"
               R"(<modelGroup name="Rotated" models="GBR,M,BRG"/>)";
    s.modelElements = { "M", "GRB", "BGR", "W", "R", "Two", "Curve", "LB", "BRG", "GBR" };
    s.effects.push_back(Eff("M", 0, "On", 0, 1000, Pal("#FF0000")));
    return s;
}

using CurveInfo = std::map<std::string, std::map<std::string, std::string>>;

// Every other three-channel group grey, so a curve that only touches grey
// pixels changes something; the rest as Frame.
std::vector<uint8_t> GreyFrame(size_t n, int seed) {
    std::vector<uint8_t> d = Frame(n, seed);
    for (size_t i = 0; i + 2 < n; i += 6) {
        d[i] = d[i + 1] = d[i + 2] = (uint8_t)(i * 5 + seed * 19 + 11);
    }
    return d;
}

// A curve that only reverses grey pixels, like a grey-only (channel 4)
// BaseDimmingCurve: it has no per-channel tables.
class GreyOnlyCurve : public DimmingCurve {
public:
    void apply(xlColor& c) const override {
        if (c.red == c.green && c.green == c.blue) {
            c.red = c.green = c.blue = (uint8_t)(255 - c.red);
        }
    }
    void reverse(xlColor& c) const override {
        if (c.red == c.green && c.green == c.blue) {
            c.red = c.green = c.blue = (uint8_t)(255 - c.red);
        }
    }
};

// No model setting makes a grey-only curve, so put one in directly.
struct ModelCurveAccess : Model {
    static void Set(Model& m, DimmingCurve* curve) {
        DimmingCurve*& slot = m.*(&ModelCurveAccess::modelDimmingCurve);
        delete slot;
        slot = curve;
    }
};

// 0-based channels: CM 0-179, U 180-239, PC 240-299, PR 300-359, F 360-419,
// G 420-479, GY 480-539, GRB 540-599, BM 600-1199, BP 1200-1649, BG 1650-2099,
// BR 2100-2549.
// SetColors reverses the curve of a model with few plain nodes node by node
// and builds tables for one with many; the B models are large enough for
// tables, the others are not.
ShowSpec CurveShow() {
    ShowSpec s;
    s.models = Matrix("CM", 1, 6, 10) +
               LineWith("U", 181, 20, "RGB Nodes", "") +
               LineWith("PC", 241, 20, "RGB Nodes", "") +
               LineWith("PR", 301, 20, "RGB Nodes", "") +
               LineWith("F", 361, 20, "RGB Nodes", "") +
               LineWith("G", 421, 20, "BGR Nodes", "") +
               LineWith("GY", 481, 20, "RGB Nodes", "") +
               LineWith("GRB", 541, 20, "GRB Nodes", "") +
               Matrix("BM", 601, 10, 20) +
               LineWith("BP", 1201, 150, "GRB Nodes", "") +
               LineWith("BG", 1651, 150, "RGB Nodes", "") +
               LineWith("BR", 2101, 150, "BRG Nodes", "");
    s.groups = R"(<modelGroup name="CurveMix" models="CM,U,PC,PR,F,G,GRB,BM,BP"/>)"
               R"(<modelGroup name="CurveInner" models="CM,U,BM"/>)"
               R"(<modelGroup name="CurveNested" models="CurveInner,CM,F,GRB,BP"/>)"
               R"(<modelGroup name="GreyMix" models="U,GY,CM,GRB,BG,BM"/>)";
    s.modelElements = { "CM", "U", "PC", "PR", "F", "G", "GY", "GRB", "BM", "BP", "BG", "BR" };
    s.effects.push_back(Eff("CM", 0, "On", 0, 1000, Pal("#FF0000")));
    return s;
}

// Load every layer of `names`' buffers with frames ending at `ends`, comparing
// with the node-by-node load after every call.
void CheckLoads(Show& show, const std::vector<const char*>& names, const std::vector<unsigned>& ends, bool grey) {
    const unsigned total = show.ctx->_seqData.NumChannels();
    for (const char* name : names) {
        Model* m = show.ctx->GetModel(name);
        REQUIRE(m != nullptr);
        for (int layer : { 2, 1 }) {
            INFO(name << " layer " << layer);
            PixelBufferClass got(show.ctx.get());
            PixelBufferClass want(show.ctx.get());
            got.InitBuffer(*m, 2, show.ctx->_seqData.FrameTime());
            want.InitBuffer(*m, 2, show.ctx->_seqData.FrameTime());
            Seed(got, layer);
            Seed(want, layer);
            for (int seed = 0; seed < 3; ++seed) {
                const std::vector<uint8_t> data = grey ? GreyFrame(total, seed) : Frame(total, seed);
                for (unsigned end : ends) {
                    INFO("frame " << seed << " ending at channel " << end);
                    got.SetColors(layer, data.data(), end);
                    ReferenceSetColors(want, layer, data.data(), end);
                    CheckSame(got, want, layer);
                }
            }
        }
    }
}

} // namespace

TEST_CASE("SetColors loads a layer as the node-by-node reference does", "[render2][setcolors]") {
    Show show(MixedShow());
    REQUIRE(show.result.rendered);
    const unsigned total = show.ctx->_seqData.NumChannels();
    REQUIRE(total >= 958);
    // The rotated orders must really be rotated, or they test nothing GRB does not.
    for (const auto& [name, want] : std::map<std::string, std::vector<uint8_t>>{ { "BRG", { 1, 2, 0 } }, { "GBR", { 2, 0, 1 } } }) {
        INFO(name);
        const uint8_t* off = show.ctx->GetModel(name)->GetNode(0)->GetChannelOffsets();
        CHECK((std::vector<uint8_t>(off, off + 3) == want));
    }

    // Ends: the whole frame, inside a node (clamped), at a node boundary in the
    // middle of a run, before a model starts, inside the light bar, inside
    // BRG and GBR, nothing.
    const std::vector<unsigned> ends = { total, 178, 179, 150, 245, 302, 352, 381, 445, 470, 700, 1, 0 };
    for (const char* name : { "M", "GRB", "BGR", "W", "R", "Two", "Curve", "LB", "BRG", "GBR", "Mix", "Nested", "Curved", "Rotated" }) {
        Model* m = show.ctx->GetModel(name);
        REQUIRE(m != nullptr);
        // Layer 2 is the Single Line blend layer, layer 1 a Default one.
        for (int layer : { 2, 1 }) {
            INFO(name << " layer " << layer);
            PixelBufferClass got(show.ctx.get());
            PixelBufferClass want(show.ctx.get());
            got.InitBuffer(*m, 2, show.ctx->_seqData.FrameTime());
            want.InitBuffer(*m, 2, show.ctx->_seqData.FrameTime());
            Seed(got, layer);
            Seed(want, layer);
            for (int seed = 0; seed < 3; ++seed) {
                const std::vector<uint8_t> data = Frame(total, seed);
                for (unsigned end : ends) {
                    INFO("frame " << seed << " ending at channel " << end);
                    got.SetColors(layer, data.data(), end);
                    ReferenceSetColors(want, layer, data.data(), end);
                    CheckSame(got, want, layer);
                }
            }
        }
    }
}

TEST_CASE("SetColors keeps model blending's channel nodes loaded", "[render2][setcolors]") {
    // A group's light bar channels are channel nodes, and CalcOutput reads
    // their loaded values from the data layer's nodes (ToChannelValues); the
    // plain RGB nodes around them must still land in the pixels.
    Show show(MixedShow());
    REQUIRE(show.result.rendered);
    Model* m = show.ctx->GetModel("Mix");
    REQUIRE(m != nullptr);
    const unsigned total = show.ctx->_seqData.NumChannels();
    PixelBufferClass got(show.ctx.get());
    PixelBufferClass want(show.ctx.get());
    got.InitBuffer(*m, 1, show.ctx->_seqData.FrameTime());
    want.InitBuffer(*m, 1, show.ctx->_seqData.FrameTime());
    const auto& nodes = got.BufferForLayer(1, -1).GetNodes();
    size_t channelNodes = 0;
    size_t plainNodes = 0;
    for (const auto& n : nodes) {
        if (dynamic_cast<const DmxChannelNode*>(n.get()) != nullptr) {
            ++channelNodes;
        } else if (IsPlain(*n)) {
            ++plainNodes;
        }
    }
    REQUIRE(channelNodes > 0);
    REQUIRE(plainNodes > 0);
    for (int seed = 0; seed < 2; ++seed) {
        const std::vector<uint8_t> data = Frame(total, seed);
        got.SetColors(1, data.data(), total);
        ReferenceSetColors(want, 1, data.data(), total);
        CheckSame(got, want, 1);
    }
}

TEST_CASE("SetColors loads plain nodes for a layer of raw channel values", "[render2][setcolors]") {
    // With such a layer the blend can make a channel of any node and then
    // reads what the data layer's node was loaded with.
    Show show(MixedShow());
    REQUIRE(show.result.rendered);
    Model* m = show.ctx->GetModel("Mix");
    REQUIRE(m != nullptr);
    const unsigned total = show.ctx->_seqData.NumChannels();
    SettingsMap raw;
    raw["CHOICE_BufferStyle"] = Model::SFX_CHANNELS_BUFFER_STYLE;
    auto buffer = [&](PixelBufferClass& pb) {
        pb.InitBuffer(*m, 2, show.ctx->_seqData.FrameTime());
        Seed(pb, 2);
    };
    // whichever layer it is
    for (int rawLayer : { 0, 1 }) {
        INFO("raw layer " << rawLayer);
        PixelBufferClass got(show.ctx.get());
        PixelBufferClass want(show.ctx.get());
        buffer(got);
        buffer(want);
        got.SetLayerSettings(rawLayer, raw, true);
        const std::vector<uint8_t> data = Frame(total, 1);
        got.SetColors(2, data.data(), total);
        ReferenceSetColors(want, 2, data.data(), total);
        CheckSame(got, want, 2, true);
    }
    // and when the layer turns raw after a zero load
    PixelBufferClass got(show.ctx.get());
    PixelBufferClass want(show.ctx.get());
    buffer(got);
    buffer(want);
    const std::vector<uint8_t> zero(total, 0);
    got.SetColors(2, zero.data(), total);
    got.SetColors(2, zero.data(), total);
    got.SetLayerSettings(1, raw, true);
    got.SetColors(2, zero.data(), total);
    ReferenceSetColors(want, 2, zero.data(), total);
    CheckSame(got, want, 2, true);
}

TEST_CASE("Model blending writes the output a node-by-node load gives", "[render2][setcolors]") {
    // The blend of a layer over the loaded one and the channels that come of
    // it, against a buffer whose data layer has every pixel and node loaded.
    Show show(MixedShow());
    REQUIRE(show.result.rendered);
    const unsigned total = show.ctx->_seqData.NumChannels();
    auto output = [&](PixelBufferClass& pb, int effectLayer) {
        std::vector<bool> valid(3, false);
        valid[effectLayer] = true;
        valid[2] = true;
        pb.CalcOutput(0, valid);
        const ChannelRestriction everywhere;
        std::vector<uint8_t> out(total, 0x5A);
        pb.GetColors(out.data(), everywhere, total);
        return out;
    };
    struct Case {
        const char* model;
        std::string style;
    };
    for (const auto& [model, style] : std::vector<Case>{ { "M", "Default" }, { "GBR", "Default" }, { "W", "Default" }, { "Curve", "Default" },
                                                         { "LB", "Default" }, { "Mix", "Default" }, { "Nested", "Default" }, { "Curved", "Default" },
                                                         { "Mix", Model::SFX_CHANNELS_BUFFER_STYLE }, { "Nested", Model::SFX_CHANNELS_BUFFER_STYLE } }) {
        Model* m = show.ctx->GetModel(model);
        REQUIRE(m != nullptr);
        SettingsMap settings;
        settings["CHOICE_BufferStyle"] = style;
        settings["CHOICE_LayerMethod"] = "Additive"; // so that the data shows in every channel
        for (int effectLayer : { 0, 1 }) {
            INFO(model << ", " << style << " on layer " << effectLayer);
            PixelBufferClass got(show.ctx.get());
            PixelBufferClass want(show.ctx.get());
            for (PixelBufferClass* pb : { &got, &want }) {
                pb->InitBuffer(*m, 2, show.ctx->_seqData.FrameTime());
                pb->SetLayerSettings(effectLayer, settings, true);
                Seed(*pb, 2);
                RenderBuffer& rb = pb->BufferForLayer(effectLayer, -1);
                REQUIRE(rb.GetNodes().size() == pb->BufferForLayer(2, -1).GetNodes().size());
                for (size_t i = 0; i < rb.GetPixelCount(); ++i) {
                    rb.GetPixels()[i] = xlColor((uint8_t)(i * 5 & 0x1F), (uint8_t)(i * 3 & 0x1F), (uint8_t)(i * 7 & 0x1F), 255);
                }
            }
            const std::vector<uint8_t> zero(total, 0);
            std::vector<uint8_t> previous;
            for (const std::vector<uint8_t>& data : { Frame(total, 0), Frame(total, 1), zero, zero, Frame(total, 2) }) {
                got.SetColors(2, data.data(), total);
                want.SetColors(2, data.data(), total);
                ReferenceSetColors(want, 2, data.data(), total);
                const std::vector<uint8_t> a = output(got, effectLayer);
                const std::vector<uint8_t> b = output(want, effectLayer);
                int first = -1;
                for (unsigned c = 0; c < total && first < 0; ++c) {
                    if (a[c] != b[c]) {
                        first = (int)c;
                    }
                }
                INFO("first channel that differs: " << first);
                CHECK(first == -1);
                if (data != zero) {
                    CHECK((b != previous)); // the data does reach the output
                }
                previous = b;
            }
        }
    }
}

TEST_CASE("SetColors loads only the pixels of plain nodes", "[render2][setcolors]") {
    // Writing the nodes too costs a pass over all of them for nobody.
    Show show(MixedShow());
    REQUIRE(show.result.rendered);
    Model* m = show.ctx->GetModel("Rotated");
    REQUIRE(m != nullptr);
    const unsigned total = show.ctx->_seqData.NumChannels();
    PixelBufferClass got(show.ctx.get());
    PixelBufferClass want(show.ctx.get());
    PixelBufferClass seeded(show.ctx.get());
    for (PixelBufferClass* pb : { &got, &want, &seeded }) {
        pb->InitBuffer(*m, 1, show.ctx->_seqData.FrameTime());
        Seed(*pb, 1);
    }
    const std::vector<uint8_t> data = Frame(total, 1);
    got.SetColors(1, data.data(), total);
    ReferenceSetColors(want, 1, data.data(), total);
    CheckSame(got, want, 1);
    const auto& nodes = got.BufferForLayer(1, -1).GetNodes();
    const auto& before = seeded.BufferForLayer(1, -1).GetNodes();
    REQUIRE(nodes.size() == before.size());
    size_t written = 0;
    for (size_t i = 0; i < nodes.size(); ++i) {
        REQUIRE(IsPlain(*nodes[i]));
        xlColor a, b;
        nodes[i]->GetColor(a);
        before[i]->GetColor(b);
        written += SamePixel(a, b) ? 0 : 1;
    }
    CHECK(written == 0);
}

TEST_CASE("A zero load without the plain nodes does not stand in for one with them", "[render2][setcolors][zeroload]") {
    Show show(MixedShow());
    REQUIRE(show.result.rendered);
    Model* m = show.ctx->GetModel("Mix");
    REQUIRE(m != nullptr);
    const unsigned total = show.ctx->_seqData.NumChannels();
    const std::vector<uint8_t> zero(total, 0);
    PixelBufferClass pb(show.ctx.get());
    pb.InitBuffer(*m, 2, show.ctx->_seqData.FrameTime());
    Seed(pb, 2);
    CHECK_FALSE(pb.SetColors(2, zero.data(), total));
    CHECK(pb.SetColors(2, zero.data(), total)); // skipped
    SettingsMap raw;
    raw["CHOICE_BufferStyle"] = Model::SFX_CHANNELS_BUFFER_STYLE;
    pb.SetLayerSettings(1, raw, true);
    CHECK_FALSE(pb.SetColors(2, zero.data(), total));
    CHECK(pb.SetColors(2, zero.data(), total));
}

TEST_CASE("SetColors follows a layer rebuilt with the same size", "[render2][setcolors]") {
    // Flipping a Single Line layer moves every node to another pixel without
    // changing the node count or the buffer size, so only the rebuild itself
    // can tell SetColors its map is out of date.
    ShowSpec s;
    s.models = SingleLine("L", 1, 24);
    s.modelElements = { "L" };
    s.effects.push_back(Eff("L", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    Model* m = show.ctx->GetModel("L");
    REQUIRE(m != nullptr);
    const unsigned total = show.ctx->_seqData.NumChannels();

    PixelBufferClass got(show.ctx.get());
    PixelBufferClass want(show.ctx.get());
    got.InitBuffer(*m, 2, show.ctx->_seqData.FrameTime());
    want.InitBuffer(*m, 2, show.ctx->_seqData.FrameTime());
    SettingsMap straight;
    straight["CHOICE_BufferStyle"] = "Single Line";
    SettingsMap flipped;
    flipped["CHOICE_BufferStyle"] = "Single Line";
    flipped["CHOICE_BufferTransform"] = "Flip Horizontal";

    got.SetLayerSettings(1, straight, true);
    want.SetLayerSettings(1, straight, true);
    const RenderBuffer& rb = got.BufferForLayer(1, -1);
    const int wi = rb.BufferWi;
    const int ht = rb.BufferHt;
    const int firstX = rb.GetNodes()[0]->Coords[0].bufX;
    std::vector<uint8_t> data = Frame(total, 1);
    got.SetColors(1, data.data(), total);
    ReferenceSetColors(want, 1, data.data(), total);
    CheckSame(got, want, 1);

    got.SetLayerSettings(1, flipped, true);
    want.SetLayerSettings(1, flipped, true);
    REQUIRE(rb.BufferWi == wi);
    REQUIRE(rb.BufferHt == ht);
    REQUIRE(rb.GetNodes()[0]->Coords[0].bufX != firstX);
    data = Frame(total, 2);
    got.SetColors(1, data.data(), total);
    ReferenceSetColors(want, 1, data.data(), total);
    CheckSame(got, want, 1);
}

TEST_CASE("SetColors follows a variable sub-buffer as it moves", "[render2][setcolors][subbuffer]") {
    // A half-width window sliding a quarter of the way right: the rebuild keeps
    // the node count and the buffer size but moves every node, and some nodes
    // that were in the window before still are.
    ShowSpec s;
    s.models = SingleLine("L", 1, 20);
    s.modelElements = { "L" };
    s.effects.push_back(Eff("L", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    Model* m = show.ctx->GetModel("L");
    REQUIRE(m != nullptr);
    const unsigned total = show.ctx->_seqData.NumChannels();

    PixelBufferClass got(show.ctx.get());
    PixelBufferClass want(show.ctx.get());
    got.InitBuffer(*m, 2, show.ctx->_seqData.FrameTime());
    want.InitBuffer(*m, 2, show.ctx->_seqData.FrameTime());
    SettingsMap settings;
    settings["CHOICE_BufferStyle"] = "Single Line";
    settings["CUSTOM_SubBuffer"] = "0x0x50x100x" + Ramp("SubBuffer", -100, 100, 0, 25) + "x0";
    for (PixelBufferClass* pb : { &got, &want }) {
        pb->SetTimes(1, 0, 1000);
        pb->SetLayerSettings(1, settings, true);
    }
    REQUIRE(got.IsVariableSubBuffer(1));

    const RenderBuffer& rb = got.BufferForLayer(1, -1);
    int wi = -1;
    int ht = -1;
    int firstX = 0;
    const int lastPeriod = (1000 - 1) / show.ctx->_seqData.FrameTime();
    for (int period : { 0, lastPeriod }) {
        INFO("period " << period);
        got.PrepareVariableSubBuffer(period, 1);
        want.PrepareVariableSubBuffer(period, 1);
        if (wi < 0) {
            wi = rb.BufferWi;
            ht = rb.BufferHt;
            firstX = rb.GetNodes()[0]->Coords[0].bufX;
        } else {
            REQUIRE(rb.BufferWi == wi);
            REQUIRE(rb.BufferHt == ht);
            REQUIRE(rb.GetNodes()[0]->Coords[0].bufX != firstX);
        }
        const std::vector<uint8_t> data = Frame(total, period);
        got.SetColors(1, data.data(), total);
        ReferenceSetColors(want, 1, data.data(), total);
        CheckSame(got, want, 1);
    }
}

TEST_CASE("SetColors reverses dimming curves as the node-by-node reference does", "[render2][setcolors][dimming]") {
    // Brightness only (as real layouts put on big matrices), per-channel
    // composites, a file curve, and groups mixing curved and uncurved members.
    TempDir td;
    std::string file;
    for (int x = 0; x < 256; ++x) {
        file += std::to_string((x * x) / 255) + "\n";
    }
    const std::string fileName = td.Write("curve.txt", file);
    Show show(CurveShow());
    REQUIRE(show.result.rendered);
    REQUIRE(show.ctx->_seqData.NumChannels() >= 2550);
    show.ctx->GetModel("CM")->SetDimmingInfo(CurveInfo{ { "all", { { "brightness", "25" }, { "gamma", "1" } } } });
    show.ctx->GetModel("BM")->SetDimmingInfo(CurveInfo{ { "all", { { "brightness", "25" }, { "gamma", "1" } } } });
    show.ctx->GetModel("BP")->SetDimmingInfo(CurveInfo{ { "red", { { "gamma", "2.2" } } }, { "green", { { "brightness", "-20" } } }, { "blue", { { "gamma", "0.5" }, { "brightness", "10" } } } });
    show.ctx->GetModel("PC")->SetDimmingInfo(CurveInfo{ { "red", { { "gamma", "2.2" } } }, { "green", { { "brightness", "-20" } } }, { "blue", { { "gamma", "0.5" }, { "brightness", "10" } } } });
    show.ctx->GetModel("PR")->SetDimmingInfo(CurveInfo{ { "red", { { "gamma", "1.8" }, { "brightness", "-30" } } } });
    show.ctx->GetModel("F")->SetDimmingInfo(CurveInfo{ { "all", { { "filename", fileName } } } });
    show.ctx->GetModel("GRB")->SetDimmingInfo(CurveInfo{ { "all", { { "gamma", "2.2" }, { "brightness", "-10" } } } });
    show.ctx->GetModel("BR")->SetDimmingInfo(CurveInfo{ { "red", { { "gamma", "2.2" } } }, { "green", { { "brightness", "-20" } } }, { "blue", { { "gamma", "0.5" }, { "brightness", "10" } } } });
    for (const char* name : { "CM", "PC", "PR", "F", "GRB", "BM", "BP", "BR" }) {
        INFO(name);
        REQUIRE(show.ctx->GetModel(name)->GetDimmingCurve() != nullptr);
    }
    REQUIRE(show.ctx->GetModel("U")->GetDimmingCurve() == nullptr);

    // Ends: the whole frame, inside the matrices (clamped) and at a node
    // boundary in them, at a boundary between models, inside curved lines, nothing.
    const unsigned total = show.ctx->_seqData.NumChannels();
    CheckLoads(show, { "CM", "PC", "PR", "F", "G", "GRB", "BM", "BP", "BR", "CurveMix", "CurveNested" },
               { total, 178, 150, 240, 305, 362, 905, 1200, 1430, 2300, 1, 0 }, false);
}

TEST_CASE("SetColors reverses a curve with no channel tables node by node", "[render2][setcolors][dimming]") {
    Show show(CurveShow());
    REQUIRE(show.result.rendered);
    Model* gy = show.ctx->GetModel("GY");
    Model* bg = show.ctx->GetModel("BG");
    REQUIRE(gy != nullptr);
    REQUIRE(bg != nullptr);
    ModelCurveAccess::Set(*gy, new GreyOnlyCurve());
    ModelCurveAccess::Set(*bg, new GreyOnlyCurve());
    show.ctx->GetModel("CM")->SetDimmingInfo(CurveInfo{ { "all", { { "brightness", "25" }, { "gamma", "1" } } } });
    show.ctx->GetModel("BM")->SetDimmingInfo(CurveInfo{ { "all", { { "brightness", "25" }, { "gamma", "1" } } } });
    uint8_t r[256], g[256], b[256];
    REQUIRE_FALSE(gy->GetDimmingCurve()->GetReverseChannelTables(r, g, b));

    // The curve must change what lands in the pixels, or the comparison
    // could not tell its reverse from a plain copy.
    for (Model* m : { gy, bg }) {
        INFO(m->GetName());
        PixelBufferClass pb(show.ctx.get());
        pb.InitBuffer(*m, 2, show.ctx->_seqData.FrameTime());
        const std::vector<uint8_t> data = GreyFrame(show.ctx->_seqData.NumChannels(), 0);
        pb.SetColors(1, data.data(), show.ctx->_seqData.NumChannels());
        RenderBuffer& rb = pb.BufferForLayer(1, -1);
        size_t changed = 0;
        for (const auto& n : rb.GetNodes()) {
            const size_t start = n->ActChan;
            const xlColor raw(data[start], data[start + 1], data[start + 2]);
            for (const auto& a : n->Coords) {
                const xlColor& p = rb.GetPixels()[a.bufY * rb.BufferWi + a.bufX];
                if (!SamePixel(p, raw)) {
                    ++changed;
                }
            }
        }
        CHECK(changed > 0);
    }

    const unsigned total = show.ctx->_seqData.NumChannels();
    CheckLoads(show, { "GY", "BG", "GreyMix" }, { total, 483, 500, 1700, 1, 0 }, true);
}

TEST_CASE("SetColors uses the model's current dimming curve on every call", "[render2][setcolors][dimming]") {
    // Replacing a curve (a model edit) rebuilds no buffer, and the new curve
    // may even sit at the old one's address, so nothing taken from the old
    // curve may still be used.
    Show show(CurveShow());
    REQUIRE(show.result.rendered);
    const unsigned total = show.ctx->_seqData.NumChannels();
    // CM reverses node by node, BM through tables.
    for (const char* name : { "CM", "BM" })
    for (int layer : { 2, 1 }) {
        INFO(name << " layer " << layer);
        Model* m = show.ctx->GetModel(name);
        REQUIRE(m != nullptr);
        m->SetDimmingInfo(CurveInfo{ { "all", { { "brightness", "25" }, { "gamma", "1" } } } });
        PixelBufferClass got(show.ctx.get());
        PixelBufferClass want(show.ctx.get());
        got.InitBuffer(*m, 2, show.ctx->_seqData.FrameTime());
        want.InitBuffer(*m, 2, show.ctx->_seqData.FrameTime());
        const std::vector<uint8_t> data = Frame(total, 1);

        m->SetDimmingInfo(CurveInfo{ { "all", { { "brightness", "25" }, { "gamma", "1" } } } });
        got.SetColors(layer, data.data(), total);
        ReferenceSetColors(want, layer, data.data(), total);
        CheckSame(got, want, layer);
        RenderBuffer& rb = got.BufferForLayer(layer, -1);
        const std::vector<xlColor> before(rb.GetPixels(), rb.GetPixels() + rb.GetPixelCount());

        for (const CurveInfo& info : { CurveInfo{ { "all", { { "gamma", "2.2" } } } },
                                       CurveInfo{ { "green", { { "brightness", "-40" } } } } }) {
            m->SetDimmingInfo(info);
            got.SetColors(layer, data.data(), total);
            ReferenceSetColors(want, layer, data.data(), total);
            CheckSame(got, want, layer);
        }
        // The same frame came out differently, so the last curve was used.
        bool differs = false;
        for (size_t i = 0; i < before.size() && !differs; ++i) {
            differs = !SamePixel(before[i], rb.GetPixels()[i]);
        }
        CHECK(differs);
    }
}

TEST_CASE("The render memory estimate counts SetColors' input map", "[render2][setcolors]") {
    // The frame-parallel memory governor sizes clones from this estimate.
    Show show(MixedShow());
    REQUIRE(show.result.rendered);
    const unsigned total = show.ctx->_seqData.NumChannels();
    Model* m = show.ctx->GetModel("Mix");
    REQUIRE(m != nullptr);
    PixelBufferClass pb(show.ctx.get());
    pb.InitBuffer(*m, 2, show.ctx->_seqData.FrameTime());
    RenderBuffer& rb = pb.BufferForLayer(2, -1);
    const uint64_t before = rb.GetApproxMemoryBytes();
    const std::vector<uint8_t> data = Frame(total, 0);
    pb.SetColors(2, data.data(), total);
    CHECK(rb.GetApproxMemoryBytes() > before);
}
