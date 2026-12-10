#include <catch2/catch_test_macros.hpp>

#include "render/DimmingCurve.h"

#include <limits>
#include <map>
#include <memory>
#include <string>

namespace {
void CheckSameCurve(const DimmingCurve* actual, const DimmingCurve* expected) {
    for (int v = 0; v < 256; v++) {
        xlColor a(v, v, v);
        xlColor e(v, v, v);
        if (actual != nullptr) {
            actual->apply(a);
        }
        if (expected != nullptr) {
            expected->apply(e);
        }
        CHECK((int)a.Red() == (int)e.Red());
        CHECK((int)a.Green() == (int)e.Green());
        CHECK((int)a.Blue() == (int)e.Blue());

        xlColor ra(v, v, v);
        xlColor re(v, v, v);
        if (actual != nullptr) {
            actual->reverse(ra);
        }
        if (expected != nullptr) {
            expected->reverse(re);
        }
        CHECK((int)ra.Red() == (int)re.Red());
        CHECK((int)ra.Green() == (int)re.Green());
        CHECK((int)ra.Blue() == (int)re.Blue());
    }
}
}

TEST_CASE("DimmingCurve NaN gamma behaves like gamma 1", "[curves][dimming]") {
    std::unique_ptr<DimmingCurve> nanCurve(DimmingCurve::createBrightnessGamma(0, std::numeric_limits<float>::quiet_NaN()));
    std::unique_ptr<DimmingCurve> oneCurve(DimmingCurve::createBrightnessGamma(0, 1.0f));
    REQUIRE(nanCurve != nullptr);
    REQUIRE(oneCurve != nullptr);
    CheckSameCurve(nanCurve.get(), oneCurve.get());
}

TEST_CASE("DimmingCurve NaN gamma with brightness behaves like gamma 1", "[curves][dimming]") {
    std::unique_ptr<DimmingCurve> nanCurve(DimmingCurve::createBrightnessGamma(-40, std::numeric_limits<float>::quiet_NaN()));
    std::unique_ptr<DimmingCurve> oneCurve(DimmingCurve::createBrightnessGamma(-40, 1.0f));
    REQUIRE(nanCurve != nullptr);
    REQUIRE(oneCurve != nullptr);
    CheckSameCurve(nanCurve.get(), oneCurve.get());
}

TEST_CASE("DimmingCurve gamma of nan read from a layout behaves like gamma 1", "[curves][dimming]") {
    using Info = std::map<std::string, std::map<std::string, std::string>>;
    std::unique_ptr<DimmingCurve> nanAll(DimmingCurve::createFromInfo(Info{ { "all", { { "gamma", "nan" }, { "brightness", "0" } } } }));
    std::unique_ptr<DimmingCurve> oneAll(DimmingCurve::createFromInfo(Info{ { "all", { { "gamma", "1.0" }, { "brightness", "0" } } } }));
    CheckSameCurve(nanAll.get(), oneAll.get());

    std::unique_ptr<DimmingCurve> nanRed(DimmingCurve::createFromInfo(Info{ { "red", { { "gamma", "NaN" }, { "brightness", "20" } } } }));
    std::unique_ptr<DimmingCurve> oneRed(DimmingCurve::createFromInfo(Info{ { "red", { { "gamma", "1.0" }, { "brightness", "20" } } } }));
    CheckSameCurve(nanRed.get(), oneRed.get());
}
