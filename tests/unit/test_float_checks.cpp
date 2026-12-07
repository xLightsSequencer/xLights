// Compiled with -ffast-math, or /fp:fast on MSVC (see CMakeLists.txt): the std::
// forms fold to constants under clang/gcc, the xl:: forms must not.
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include "support/NonFinite.h"
#include "utils/FloatChecks.h"

using testsupport::Opaque;

TEMPLATE_TEST_CASE("xl float classification survives -ffast-math", "[floatchecks]", float, double) {
    const TestType nan = testsupport::Nan(TestType());
    const TestType inf = testsupport::Inf(TestType());
    const TestType one = Opaque(TestType(1));

    CHECK(xl::isnan(nan));
    CHECK_FALSE(xl::isnan(one));
    CHECK_FALSE(xl::isnan(inf));

    CHECK(xl::isinf(inf));
    CHECK(xl::isinf(-inf));
    CHECK_FALSE(xl::isinf(nan));
    CHECK_FALSE(xl::isinf(one));

    CHECK(xl::isfinite(one));
    CHECK(xl::isfinite(Opaque(TestType(0))));
    CHECK_FALSE(xl::isfinite(nan));
    CHECK_FALSE(xl::isfinite(inf));
}
