#include <catch2/catch_test_macros.hpp>

#include "utils/AuiPerspectiveScale.h"

#include <string>

using AuiPerspective::ToScale;
using AuiPerspective::WithScale;

namespace {
// As wxAuiManager::SavePerspective() writes them.
const std::string SEQUENCER =
    "layout3|"
    "name=ModelPreview;caption=Model Preview;state=6309884;dir=4;layer=1;row=0;pos=1;prop=100000;"
    "bestw=250;besth=250;minw=-1;minh=-1;maxw=-1;maxh=-1;floatx=-1;floaty=-1;floatw=-1;floath=-1;floatw_cli=-1;floath_cli=-1|"
    "name=DisplayElements;caption=Display Elements;state=6293503;dir=4;layer=0;row=0;pos=0;prop=100000;"
    "bestw=750;besth=1050;minw=50;minh=0;maxw=-1;maxh=-1;floatx=300;floaty=200;floatw=750;floath=1050;floatw_cli=740;floath_cli=1001|"
    "dock_size(4,1,0)=250|dock_size(1,0,0)=165|dock_size(5,0,0)=22|";

const std::string SEQUENCER_150 =
    "layout3|"
    "name=ModelPreview;caption=Model Preview;state=6309884;dir=4;layer=1;row=0;pos=1;prop=100000;"
    "bestw=375;besth=375;minw=-1;minh=-1;maxw=-1;maxh=-1;floatx=-1;floaty=-1;floatw=-1;floath=-1;floatw_cli=-1;floath_cli=-1|"
    "name=DisplayElements;caption=Display Elements;state=6293503;dir=4;layer=0;row=0;pos=0;prop=100000;"
    "bestw=1125;besth=1575;minw=75;minh=0;maxw=-1;maxh=-1;floatx=300;floaty=200;floatw=750;floath=1050;floatw_cli=740;floath_cli=1001|"
    "dock_size(4,1,0)=375|dock_size(1,0,0)=248|dock_size(5,0,0)=33|";

const std::string LAYOUT =
    "layout3|"
    "name=ModelList;caption=;state=7342332;dir=1;layer=0;row=0;pos=0;prop=100000;"
    "bestw=-1;besth=300;minw=300;minh=100;maxw=-1;maxh=-1;floatx=-1;floaty=-1;floatw=600;floath=1000;floatw_cli=-1;floath_cli=-1|"
    "dock_size(1,0,0)=300|";
}

TEST_CASE("AUI perspective without a scaling loads as it is", "[aui_perspective]") {
    CHECK(ToScale(SEQUENCER, 150) == SEQUENCER);
    CHECK(ToScale("", 150).empty());
    CHECK(WithScale("", 150).empty());
    CHECK(ToScale(SEQUENCER + "|@@XLSCALE@@", 150) == SEQUENCER + "|@@XLSCALE@@");
}

TEST_CASE("AUI perspective at the same scaling is unchanged", "[aui_perspective]") {
    const std::string saved = WithScale(SEQUENCER, 125);
    CHECK(ToScale(saved, 125) == saved);
}

TEST_CASE("AUI perspective scales sizes, not positions, indexes or unset values", "[aui_perspective]") {
    const std::string scaled = ToScale(WithScale(SEQUENCER, 100), 150);
    CHECK(scaled == WithScale(SEQUENCER_150, 150));
    // Converting twice must not scale twice.
    CHECK(ToScale(scaled, 150) == scaled);
}

TEST_CASE("AUI perspective scales down", "[aui_perspective]") {
    const std::string scaled = ToScale(WithScale(LAYOUT, 150), 100);
    CHECK(scaled.find("besth=200;minw=200;minh=67;") != std::string::npos);
    CHECK(scaled.find("bestw=-1;") != std::string::npos);
    CHECK(scaled.find("dock_size(1,0,0)=200|") != std::string::npos);
    // The pane is docked. The size it remembers for floating stays.
    CHECK(scaled.find("floatw=600;floath=1000;") != std::string::npos);
}

TEST_CASE("AUI perspective leaves the place and size of floating panes and toolbars alone", "[aui_perspective]") {
    // Their screen did not change when only the main window moved to one with another scaling.
    const std::string floating = "floatx=2100;floaty=80;floatw=616;floath=1039;floatw_cli=600;floath_cli=1000|";
    const std::string saved = WithScale("layout3|name=ModelList;state=7342335;pos=0;bestw=-1;besth=200;" + floating, 100);
    for (const bool toolbars : { false, true }) {
        CHECK(ToScale(saved, 150, toolbars) == WithScale("layout3|name=ModelList;state=7342335;pos=0;bestw=-1;besth=300;" + floating, 150));
        CHECK(ToScale(ToScale(saved, 150, toolbars), 100, toolbars) == saved);
    }
}

TEST_CASE("AUI perspective scales toolbar positions only when asked", "[aui_perspective]") {
    const std::string toolbars = WithScale("layout3|name=Play Tool Bar;caption=Play Tool Bar;state=2108156;dir=1;layer=10;row=0;pos=230;"
                                           "prop=100000;bestw=258;besth=37|dock_size(1,10,0)=39|",
                                           100);
    CHECK(ToScale(toolbars, 200, true).find("pos=460;prop=100000;bestw=516;besth=74|dock_size(1,10,0)=78|") != std::string::npos);
    CHECK(ToScale(toolbars, 200).find("pos=230;prop=100000;bestw=516;") != std::string::npos);
}

TEST_CASE("AUI perspective leaves names with escaped delimiters alone", "[aui_perspective]") {
    const std::string saved = WithScale("layout3|name=a\\;bestw=10\\|b;caption=x=5;bestw=10|", 100);
    CHECK(ToScale(saved, 200) == WithScale("layout3|name=a\\;bestw=10\\|b;caption=x=5;bestw=20|", 200));
}

TEST_CASE("AUI perspective scaling is hidden from versions that do not know it", "[aui_perspective]") {
    // wxAUI stops at the first empty part.
    const std::string saved = WithScale(SEQUENCER, 150);
    CHECK(saved.substr(0, saved.find("||") + 1) == SEQUENCER);
}

TEST_CASE("Both halves of a joined perspective keep their own scaling", "[aui_perspective]") {
    // As in xLightsFrame::BuildPerspectiveSettings(), which ends the first half with a '|'.
    const std::string separator = "|@@XLLAYOUT@@|";
    const std::string joined = WithScale(SEQUENCER, 100) + "|" + separator + WithScale(LAYOUT, 150);
    const size_t pos = joined.find(separator);
    REQUIRE(pos != std::string::npos);
    CHECK(ToScale(joined.substr(0, pos), 150) == WithScale(SEQUENCER_150, 150));
    CHECK(ToScale(joined.substr(pos + separator.size()), 150) == WithScale(LAYOUT, 150));

    // Joined by a version that does not know the scaling.
    CHECK(ToScale(SEQUENCER, 150) + separator + ToScale(LAYOUT, 150) == SEQUENCER + separator + LAYOUT);
}
