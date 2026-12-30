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
// Touch Bar takes the colours ticked in the Colors panel. The desktop resets
// the panels when it selects an effect and loads the effect's own values back,
// so the callers add the effect with the panel's palette (PaletteForNewEffect).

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
    // What a key binding does: the effect is added with the palette PaletteForNewEffect
    // gives, then selected, which resets the panels and loads the effect.
    Effect* AddFromBinding(const std::string& name, const std::string& bindingSettings) {
        Effect* effect = Add(name, bindingSettings, PaletteForNewEffect(bindingSettings, panel.Text()), 0);
        if (effect != nullptr) {
            panel.ResetAndLoad(*effect);
        }
        return effect;
    }
};

constexpr int WHITE = 1;
constexpr int RED = 2;
constexpr int GREEN = 3;

} // namespace

TEST_CASE("A new effect from a key binding keeps the colour ticked in the Colors panel", "[sequencer][effect][panels]") {
    NewEffectFixture f;
    f.panel.ticked = { RED };
    // The default "o" binding.
    Effect* on = f.AddFromBinding("On", "E_TEXTCTRL_Eff_On_End=100,E_TEXTCTRL_Eff_On_Start=100");
    REQUIRE(on != nullptr);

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
    Effect* fire = f.AddFromBinding("Fire", "");
    REQUIRE(fire != nullptr);

    CHECK(f.panel.ticked == std::set<int>{ WHITE, GREEN });
}

TEST_CASE("An effect added without a palette loses the ticked colours when it is selected", "[sequencer][effect][panels]") {
    NewEffectFixture f;
    f.panel.ticked = { RED };
    Effect* on = f.Add("On", "E_TEXTCTRL_Eff_On_End=100", "", 0);
    REQUIRE(on != nullptr);

    f.panel.ResetAndLoad(*on);

    CHECK(f.panel.ticked.empty());
}

TEST_CASE("A key binding that sets its own colours gets only those", "[sequencer][effect][panels]") {
    NewEffectFixture f;
    f.panel.ticked = { WHITE };
    Effect* on = f.AddFromBinding("On", "C_BUTTON_Palette3=#0000FF,C_CHECKBOX_Palette3=1,E_TEXTCTRL_Eff_On_End=100");
    REQUIRE(on != nullptr);

    CHECK(on->GetPaletteMap().empty());
    CHECK(f.panel.colours[GREEN] == "#0000FF");
    CHECK(f.panel.ticked == std::set<int>{ GREEN });
}

TEST_CASE("The palette for a new effect is the Colors panel's unless the settings set panel values", "[sequencer][effect][panels]") {
    const std::string panel = "C_BUTTON_Palette1=#FFFFFF,C_CHECKBOX_Palette1=1,C_SLIDER_Brightness=80,C_VALUECURVE_Brightness=Active=TRUE|Id=ID_VALUECURVE_Brightness|";

    CHECK(PaletteForNewEffect("", panel) == panel);
    CHECK(PaletteForNewEffect("E_TEXTCTRL_Eff_On_End=100,T_TEXTCTRL_Fadein=1.00,B_CHOICE_BufferStyle=Per Model", panel) == panel);
    // Not a Colors panel key, though it has C_ inside it.
    CHECK(PaletteForNewEffect("E_CHOICE_C_Style=1,E_SLIDER_MC_Speed=2", panel) == panel);

    CHECK(PaletteForNewEffect("C_SLIDER_Brightness=50", panel).empty());
    CHECK(PaletteForNewEffect("E_TEXTCTRL_Eff_On_End=100,C_CHECKBOX_Palette3=1", panel).empty());
    CHECK(PaletteForNewEffect("", "").empty());
}
