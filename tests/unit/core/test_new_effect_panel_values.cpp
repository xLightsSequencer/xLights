#include <catch2/catch_test_macros.hpp>

#include "render/CommandExecutor.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/HeadlessRenderContext.h"
#include "render/NewEffectPalette.h"
#include "render/SequenceElements.h"
#include "render/SequenceMutationGuard.h"

#include <map>
#include <set>
#include <string>

// A new effect made by a key binding, Find Command, the effect wheel or the
// Touch Bar has no palette of its own: it takes the colours ticked in the
// Colors panel. The desktop resets the panels before it loads a selected
// effect, which unticks every colour, so LoadEffectIntoPanels gives such an
// effect the panel's palette first.

namespace {

// Stands in for the Colors panel: eight colours, each with a tick. Reset
// unticks them all and keeps the colours, as ColorPanel::SetDefaultSettings does.
struct FakeColorPanel {
    std::map<int, std::string> colours;
    std::set<int> ticked;
    int resets = 0;

    FakeColorPanel() {
        const char* defaults[] = { "#FFFFFF", "#FF0000", "#00FF00", "#0000FF", "#FFFF00", "#000000", "#00FFFF", "#FF00FF" };
        for (int i = 0; i < 8; ++i) {
            colours[i + 1] = defaults[i];
        }
    }
    // The shape of ColorPanel::GetColorString: every colour, and a tick entry for each ticked one.
    std::string Text() const {
        std::string s;
        for (const auto& [n, colour] : colours) {
            s += "C_BUTTON_Palette" + std::to_string(n) + "=" + colour + ",";
            if (ticked.contains(n)) {
                s += "C_CHECKBOX_Palette" + std::to_string(n) + "=1,";
            }
        }
        return s;
    }
    void Reset() {
        ticked.clear();
        ++resets;
    }
    void Apply(const SettingsMap& map) {
        for (int n = 1; n <= 8; ++n) {
            const std::string button = "C_BUTTON_Palette" + std::to_string(n);
            const std::string tick = "C_CHECKBOX_Palette" + std::to_string(n);
            if (map.Contains(button)) {
                colours[n] = map.Get(button, "");
            }
            if (map.Get(tick, "") == "1") {
                ticked.insert(n);
            }
        }
    }
    // xLightsFrame::SetEffectControls with setDefaults: reset, then the settings, then the palette.
    void ResetAndLoad(const Effect& effect) {
        Reset();
        Apply(effect.GetSettings());
        Apply(effect.GetPaletteMap());
    }
};

struct NewEffectFixture {
    SeqMutationGuard::Scope direct;
    HeadlessRenderContext ctx;
    SequenceElements& se;
    EffectLayer* layer;
    FakeColorPanel panel;
    NewEffectFixture() : se(ctx.GetSequenceElements()) {
        se.SetViewsManager(&ctx._sequenceViewManager);
        Element* tree = se.AddElement("Tree", "model", true, false, true, false, false);
        layer = tree->GetEffectLayerCount() > 0 ? tree->GetEffectLayer(0) : tree->AddEffectLayer();
    }
    // Every way the sequencer grid adds an effect ends in CommandExecutor::AddEffect.
    Effect* Add(const std::string& name, const std::string& settings, const std::string& palette, int startMS) {
        return se.GetCommandExecutor().AddEffect(layer, name, settings, palette, startMS, startMS + 500, 0, false);
    }
    void Select(Effect* effect, bool isNew) {
        LoadEffectIntoPanels(*effect, isNew, se.GetCommandExecutor(),
                             [this] { return panel.Text(); },
                             [this, effect] { panel.ResetAndLoad(*effect); });
    }
};

constexpr int WHITE = 1;
constexpr int RED = 2;
constexpr int GREEN = 3;

} // namespace

TEST_CASE("A new effect from a key binding keeps the colour ticked in the Colors panel", "[sequencer][effect][panels]") {
    NewEffectFixture f;
    f.panel.ticked = { RED };
    // The default "o" binding: settings from the binding, no palette.
    Effect* on = f.Add("On", "E_TEXTCTRL_Eff_On_End=100,E_TEXTCTRL_Eff_On_Start=100", "", 0);
    REQUIRE(on != nullptr);
    REQUIRE(on->GetPaletteMap().empty());

    f.Select(on, true);

    CHECK(f.panel.resets == 1);
    CHECK(f.panel.ticked == std::set<int>{ RED });
    CHECK(on->GetPaletteMap().Get("C_CHECKBOX_Palette2", "") == "1");
    CHECK(on->GetPaletteMap().Get("C_BUTTON_Palette2", "") == "#FF0000");
    CHECK_FALSE(on->GetPaletteMap().Contains("C_CHECKBOX_Palette1"));
}

TEST_CASE("A new effect with nothing but its name keeps the colours ticked in the Colors panel", "[sequencer][effect][panels]") {
    NewEffectFixture f;
    f.panel.ticked = { WHITE, GREEN };
    // The Touch Bar, and a binding with no settings of its own ("f" for Fire).
    Effect* fire = f.Add("Fire", "", "", 0);
    REQUIRE(fire != nullptr);

    f.Select(fire, true);

    CHECK(f.panel.ticked == std::set<int>{ WHITE, GREEN });
}

TEST_CASE("Colours a key binding names itself win over the Colors panel", "[sequencer][effect][panels]") {
    NewEffectFixture f;
    f.panel.ticked = { RED };
    Effect* on = f.Add("On", "C_BUTTON_Palette1=#0000FF,C_CHECKBOX_Palette1=1,E_TEXTCTRL_Eff_On_End=100", "", 0);
    REQUIRE(on != nullptr);

    f.Select(on, true);

    CHECK(f.panel.colours[WHITE] == "#0000FF");
    CHECK(f.panel.ticked == std::set<int>{ WHITE, RED });
    CHECK_FALSE(on->GetPaletteMap().Contains("C_BUTTON_Palette1"));
    CHECK(on->GetPaletteMap().Get("C_BUTTON_Palette2", "") == "#FF0000");
}

TEST_CASE("A new effect that arrives with a palette keeps it", "[sequencer][effect][panels]") {
    NewEffectFixture f;
    f.panel.ticked = { RED };
    // A paste, and a drop from the toolbar, which reads the panels itself.
    const std::string greenTicked = "C_BUTTON_Palette3=#00FF00,C_CHECKBOX_Palette3=1";
    Effect* pasted = f.Add("On", "E_TEXTCTRL_Eff_On_End=100", greenTicked, 0);
    REQUIRE(pasted != nullptr);

    f.Select(pasted, true);

    CHECK(f.panel.resets == 1);
    CHECK(f.panel.ticked == std::set<int>{ GREEN });
    CHECK(pasted->GetPaletteMap().size() == 2);
}

TEST_CASE("Selecting an effect that is not new never gives it the panel's palette", "[sequencer][effect][panels]") {
    NewEffectFixture f;
    f.panel.ticked = { RED };
    Effect* noPalette = f.Add("On", "", "", 0);
    REQUIRE(noPalette != nullptr);

    f.Select(noPalette, false);

    CHECK(f.panel.resets == 1);
    CHECK(f.panel.ticked.empty());
    CHECK(noPalette->GetPaletteMap().empty());
}

TEST_CASE("The panel text handed to a new effect leaves out what its settings name", "[sequencer][effect][panels]") {
    NewEffectFixture f;
    Effect* on = f.Add("On", "C_SLIDER_Brightness=50,E_TEXTCTRL_Eff_On_End=100", "", 0);
    REQUIRE(on != nullptr);

    CHECK(PanelPaletteForNewEffect(*on, "C_BUTTON_Palette1=#FFFFFF,C_SLIDER_Brightness=80,C_CHECKBOX_Palette1=1,") ==
          "C_BUTTON_Palette1=#FFFFFF,C_CHECKBOX_Palette1=1");
    CHECK(PanelPaletteForNewEffect(*on, "").empty());
}
