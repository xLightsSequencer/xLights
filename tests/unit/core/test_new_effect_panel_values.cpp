#include <catch2/catch_test_macros.hpp>

#include "render/CommandExecutor.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/HeadlessRenderContext.h"
#include "render/SequenceElements.h"
#include "render/SequenceMutationGuard.h"

#include <string>

// A new effect made by a key binding, Find Command, the effect wheel or the
// Touch Bar has no palette of its own: it takes the colours ticked in the
// Colors panel. The desktop resets the panels before it loads a selected
// effect, which unticks every colour, so such an effect is given the panel's
// palette first (2026.24 did not, and the effect was saved without colours).
// An effect that arrives with a palette (a paste, a drop from the toolbar)
// keeps it.

namespace {

struct NewEffectFixture {
    SeqMutationGuard::Scope direct;
    HeadlessRenderContext ctx;
    SequenceElements& se;
    EffectLayer* layer;
    NewEffectFixture() : se(ctx.GetSequenceElements()) {
        se.SetViewsManager(&ctx._sequenceViewManager);
        Element* tree = se.AddElement("Tree", "model", true, false, true, false, false);
        layer = tree->GetEffectLayerCount() > 0 ? tree->GetEffectLayer(0) : tree->AddEffectLayer();
    }
    // Every way the sequencer grid adds an effect ends in CommandExecutor::AddEffect.
    Effect* Add(const std::string& name, const std::string& settings, const std::string& palette, int startMS) {
        return se.GetCommandExecutor().AddEffect(layer, name, settings, palette, startMS, startMS + 500, 0, false);
    }
};

// What ColorPanel::GetColorString gives with only red ticked: every colour, one tick.
const std::string RED_TICKED =
    "C_BUTTON_Palette1=#FFFFFF,C_BUTTON_Palette2=#FF0000,C_CHECKBOX_Palette2=1,C_BUTTON_Palette3=#00FF00";

} // namespace

TEST_CASE("A new effect from a key binding needs the Colors panel's palette", "[sequencer][effect][panels]") {
    NewEffectFixture f;
    // The default "o" binding: settings from the binding, no palette.
    Effect* on = f.Add("On", "E_TEXTCTRL_Eff_On_End=100,E_TEXTCTRL_Eff_On_Start=100", "", 0);
    REQUIRE(on != nullptr);
    CHECK(on->GetPaletteMap().empty());
    CHECK(NewEffectNeedsPanelPalette(true, *on));
}

TEST_CASE("A new effect with nothing but its name needs the Colors panel's palette", "[sequencer][effect][panels]") {
    NewEffectFixture f;
    // The Touch Bar, and a binding with no settings of its own ("f" for Fire).
    Effect* fire = f.Add("Fire", "", "", 0);
    REQUIRE(fire != nullptr);
    CHECK(NewEffectNeedsPanelPalette(true, *fire));
}

TEST_CASE("A new effect that arrives with a palette keeps it", "[sequencer][effect][panels]") {
    NewEffectFixture f;
    // A paste, and a drop from the toolbar, which reads the panels itself.
    Effect* pasted = f.Add("On", "E_TEXTCTRL_Eff_On_End=100", RED_TICKED, 0);
    REQUIRE(pasted != nullptr);
    CHECK_FALSE(pasted->GetPaletteMap().empty());
    CHECK_FALSE(NewEffectNeedsPanelPalette(true, *pasted));
}

TEST_CASE("An effect that is only being selected is never given the panel's palette", "[sequencer][effect][panels]") {
    NewEffectFixture f;
    Effect* noPalette = f.Add("On", "", "", 0);
    Effect* withPalette = f.Add("On", "", RED_TICKED, 1000);
    REQUIRE(noPalette != nullptr);
    REQUIRE(withPalette != nullptr);
    CHECK_FALSE(NewEffectNeedsPanelPalette(false, *noPalette));
    CHECK_FALSE(NewEffectNeedsPanelPalette(false, *withPalette));
}

TEST_CASE("The panel's palette given to a new effect keeps its ticks through the reset", "[sequencer][effect][panels]") {
    NewEffectFixture f;
    Effect* on = f.Add("On", "", "", 0);
    REQUIRE(on != nullptr);
    REQUIRE(NewEffectNeedsPanelPalette(true, *on));

    // What SelectedEffectChanged does before it resets the panels.
    REQUIRE(f.se.GetCommandExecutor().EditEffect(on, [](Effect& e) { e.SetPalette(RED_TICKED); }, false));

    // The panels are then loaded from this map: red is still the one ticked colour.
    const SettingsMap& palette = on->GetPaletteMap();
    CHECK(palette.Get("C_CHECKBOX_Palette2", "") == "1");
    CHECK(palette.Get("C_BUTTON_Palette2", "") == "#FF0000");
    CHECK(palette.Get("C_CHECKBOX_Palette1", "") == "");
    CHECK(palette.Get("C_CHECKBOX_Palette3", "") == "");
    // And it is now loaded like any other effect, not filled a second time.
    CHECK_FALSE(NewEffectNeedsPanelPalette(true, *on));
}
