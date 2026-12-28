#include <catch2/catch_test_macros.hpp>

#include <vector>

#include "utils/WindowPlacement.h"

using WindowPlacement::CornersVisible;
using WindowPlacement::MoveOntoScreen;
using WindowPlacement::Rect;

namespace {
    // The free area of a 1920 x 1080 screen with a taskbar of 48.
    const Rect MAIN{ 0, 0, 1920, 1032 };
    // A larger screen to the right of it, which starts higher up.
    const Rect RIGHT{ 1920, -200, 2560, 1392 };

    Rect Place(const Rect& window, const std::vector<Rect>& screens = { MAIN }) {
        return MoveOntoScreen(window, screens, 8, 500, 300);
    }
}

TEST_CASE("A window that is on the screen stays where it is", "[window_placement]") {
    for (const Rect& window : { Rect{ 100, 100, 1200, 800 }, MAIN, Rect{ 720, 232, 1200, 800 } }) {
        CHECK(Place(window) == window);
    }
}

TEST_CASE("Invisible borders may be off the screen", "[window_placement]") {
    // Snapped to the left, snapped to the right, and maximized.
    for (const Rect& window : { Rect{ -7, 0, 974, 1039 }, Rect{ 953, 0, 974, 1039 }, Rect{ -8, -8, 1936, 1048 } }) {
        CHECK(Place(window) == window);
    }
}

TEST_CASE("A window that hangs off the screen is moved onto it", "[window_placement]") {
    CHECK(Place({ 1000, 100, 1200, 800 }) == Rect{ 720, 100, 1200, 800 }); // right, where OK and Cancel are
    CHECK(Place({ 100, 500, 1200, 800 }) == Rect{ 100, 232, 1200, 800 });  // below, under the taskbar
    CHECK(Place({ -600, 100, 1200, 800 }) == Rect{ 0, 100, 1200, 800 });
    CHECK(Place({ 100, -300, 1200, 800 }) == Rect{ 100, 0, 1200, 800 });
    CHECK(Place({ 1500, 900, 1200, 800 }) == Rect{ 720, 232, 1200, 800 });
}

TEST_CASE("A window larger than the screen is made smaller", "[window_placement]") {
    CHECK(Place({ 300, 200, 3000, 2000 }) == MAIN);
    CHECK(Place({ 300, 200, 3000, 800 }) == Rect{ 0, 200, 1920, 800 });
}

TEST_CASE("A window that can't be made small enough shows its title bar and left side", "[window_placement]") {
    CHECK(MoveOntoScreen({ 300, 200, 3000, 2000 }, { MAIN }, 8, 2400, 1500) == Rect{ 0, 0, 2400, 1500 });
}

TEST_CASE("A window may be spread over two screens", "[window_placement]") {
    const Rect window{ 1400, 100, 1200, 800 };
    CHECK(Place(window, { MAIN, RIGHT }) == window);
    // Without the second screen it comes back to the first.
    CHECK(Place(window) == Rect{ 720, 100, 1200, 800 });
}

TEST_CASE("A window over two screens is only moved up or down if that is enough", "[window_placement]") {
    const Rect second{ 1920, 0, 1920, 1032 };
    CHECK(Place({ 960, 100, 1920, 952 }, { MAIN, second }) == Rect{ 960, 80, 1920, 952 }); // under the taskbar
    CHECK(Place({ 100, 100, 4000, 1000 }, { MAIN, RIGHT }) == Rect{ 100, 32, 4000, 1000 });
    CHECK(Place({ 1400, -150, 1200, 800 }, { MAIN, RIGHT }) == Rect{ 1400, 0, 1200, 800 });
}

TEST_CASE("Each corner has to be on a screen", "[window_placement]") {
    // Four screens around a point, and a window over all of them.
    const std::vector<Rect> all{ { -1000, -1000, 1000, 1000 }, { 0, -1000, 1000, 1000 }, { -1000, 0, 1000, 1000 }, { 0, 0, 1000, 1000 } };
    const Rect window{ -600, -600, 1200, 1200 };
    CHECK(Place(window, all) == window);
    for (size_t missing = 0; missing < all.size(); ++missing) {
        INFO("without screen " << missing);
        std::vector<Rect> screens = all;
        screens.erase(screens.begin() + missing);
        CHECK_FALSE(CornersVisible(window, screens, 8));
        CHECK(CornersVisible(Place(window, screens), screens, 0));
    }
}

TEST_CASE("Only the margin may be cut off", "[window_placement]") {
    CHECK(Place({ 728, 100, 1200, 800 }) == Rect{ 728, 100, 1200, 800 });
    CHECK(Place({ 729, 100, 1200, 800 }) == Rect{ 720, 100, 1200, 800 });
}

TEST_CASE("Screens may be to the left of the main screen or above it", "[window_placement]") {
    const Rect left{ -1920, 0, 1920, 1080 };
    const Rect above{ 0, -1080, 1920, 1080 };
    CHECK(Place({ -1800, 100, 1200, 800 }, { MAIN, left }) == Rect{ -1800, 100, 1200, 800 });
    CHECK(Place({ -2200, 100, 1200, 800 }, { MAIN, left }) == Rect{ -1920, 100, 1200, 800 });
    CHECK(Place({ 100, -1300, 1200, 800 }, { MAIN, above }) == Rect{ 100, -1080, 1200, 800 });
}

TEST_CASE("A window without a minimum size can be made as small as the screen", "[window_placement]") {
    CHECK(MoveOntoScreen({ 300, 200, 3000, 2000 }, { MAIN }, 8, -1, -1) == MAIN);
}

TEST_CASE("A window goes to the screen that shows most of it", "[window_placement]") {
    // Taller than what the two screens share, so it has to go onto one of them.
    for (const std::vector<Rect>& screens : { std::vector<Rect>{ MAIN, RIGHT }, std::vector<Rect>{ RIGHT, MAIN } }) {
        CHECK(Place({ 1000, 0, 1200, 1100 }, screens) == Rect{ 720, 0, 1200, 1032 });
        CHECK(Place({ 1700, 0, 1200, 1100 }, screens) == Rect{ 1920, 0, 1200, 1100 });
    }
}

TEST_CASE("A window that is on no screen comes back", "[window_placement]") {
    CHECK(Place({ 9000, 9000, 1200, 800 }) == Rect{ 720, 232, 1200, 800 });
}

TEST_CASE("Without any screen a window stays as it is", "[window_placement]") {
    CHECK(Place({ 9000, 9000, 1200, 800 }, {}) == Rect{ 9000, 9000, 1200, 800 });
}
