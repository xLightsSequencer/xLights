// SingleStrand Skips mode and the effect grid's background display list.
//
// The grid background setting is a global flag the desktop can turn on while an effect is mid-render.
// A render whose first (init) frame ran with the flag off must still size the list before later frames write it.

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>

#include "effects/EffectManager.h"
#include "effects/RenderableEffect.h"
#include "models/Model.h"
#include "models/ModelManager.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/HeadlessRenderContext.h"
#include "render/RenderBuffer.h"
#include "render/SequenceElements.h"
#include "utils/UtilClasses.h"

namespace {

struct BackgroundListsFlag {
    bool saved = Effect::AreBackgroundDisplayListsEnabled();
    ~BackgroundListsFlag() { Effect::EnableBackgroundDisplayLists(saved); }
};

struct SkipsBgFixture {
    HeadlessRenderContext ctx;
    std::unique_ptr<Model> model;
    Element* element = nullptr;
    EffectLayer* layer = nullptr;

    SkipsBgFixture() {
        model.reset(ctx.AllModels.CreateDefaultModel("Single Line"));
        element = ctx._sequenceElements.AddElement("Fixture", "model", true, false, true, false, false);
        layer = element->AddEffectLayer();
    }
};

} // namespace

TEST_CASE("SingleStrand Skips sizes the grid background when it is turned on mid-render", "[effects][singlestrand]") {
    BackgroundListsFlag restore;
    SkipsBgFixture f;

    const int width = 10;
    const int frameMs = 50;
    const int endMs = 1000;
    const int bandSize = 2;
    const int skipSize = 1;
    const int periods = endMs / frameMs;

    Effect* e = f.layer->AddEffect(0, "SingleStrand",
                                   "E_NOTEBOOK_SSEFFECT_TYPE=Skips,E_SLIDER_Skips_BandSize=2,E_SLIDER_Skips_SkipSize=1,"
                                   "E_SLIDER_Skips_StartPos=1,E_CHOICE_Skips_Direction=Right",
                                   "C_BUTTON_Palette1=#FF0000,C_CHECKBOX_Palette1=1,C_BUTTON_Palette2=#0000FF,C_CHECKBOX_Palette2=1",
                                   0, endMs, 0, false);
    REQUIRE(e != nullptr);
    RenderableEffect* fx = f.ctx.effectManager.GetEffect("SingleStrand");
    REQUIRE(fx != nullptr);

    RenderBuffer rb(&f.ctx, nullptr, f.model.get());
    rb.InitBuffer(1, width, "None");
    xlColorVector colors;
    xlColorCurveVector curves;
    e->CopyPalette(colors, curves);
    rb.SetPalette(colors, curves);
    rb.SetFrameTimeInMs(frameMs);
    rb.SetEffectDuration(0, endMs);

    SettingsMap settings;
    e->CopySettingsMap(settings, true);

    Effect::EnableBackgroundDisplayLists(false);
    rb.Clear();
    rb.SetState(0, true);
    fx->Render(e, settings, rb);
    CHECK(e->GetBackgroundDisplayList().empty());

    Effect::EnableBackgroundDisplayLists(true);
    for (int p = 1; p < 4; ++p) {
        rb.Clear();
        rb.SetState(p, false);
        fx->Render(e, settings, rb);
    }

    CHECK(e->GetBackgroundDisplayList().size() >= (size_t)(6 * (bandSize + skipSize) * periods));
}
