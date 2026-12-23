#include <catch2/catch_test_macros.hpp>

#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/HeadlessRenderContext.h"
#include "render/SequenceElements.h"
#include "render/SequenceFile.h"
#include "support/TempDir.h"

#include <string>

namespace {

struct ElevenLabsCtx : HeadlessRenderContext {
    ElevenLabsCtx() { GetSequenceElements().SetViewsManager(&_sequenceViewManager); }
    TimingElement* AddTimingElement(const std::string& name, const std::string& subType = "") override {
        auto* e = dynamic_cast<TimingElement*>(GetSequenceElements().AddElement(name, "timing", true, false, true, false, false));
        if (e != nullptr && e->GetEffectLayerCount() == 0) {
            e->AddEffectLayer();
        }
        if (e != nullptr && !subType.empty()) {
            e->SetSubType(subType);
        }
        return e;
    }
};

}

TEST_CASE("ElevenLabs import keeps going after a file that cannot be opened", "[impexp][timing][elevenlabs]") {
    TempDir d;
    ElevenLabsCtx c;
    SequenceFile sf("x.xsq");
    sf.SetSequenceLoaded(true);
    auto good = d.Write("speech.json",
        R"({"segments":[{"text":"Hello","start_time":0.0,"end_time":0.5,"words":[{"text":"Hello","start_time":0.0,"end_time":0.5}]}]})");
    sf.ProcessElevenLabsTimingFiles({ d.File("missing.json"), good }, &c);

    Element* e = c.GetSequenceElements().GetElement("speech");
    REQUIRE(e != nullptr);
    REQUIRE(e->GetEffectLayerCount() >= 1);
    EffectLayer* l = e->GetEffectLayer(0);
    REQUIRE(l->GetEffectCount() == 1);
    CHECK(l->GetEffect(0)->GetEffectName() == "Hello");
}
