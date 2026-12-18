#include <catch2/catch_test_macros.hpp>

#include "effects/ShaderSourceTransforms.h"

#include <string>

namespace {
// An initialized declaration, which the other passes leave alone.
std::string apply(const std::string& expr) {
    return ShaderSourceTransforms::Apply("float s = " + expr + ";\n");
}

std::string decl(const std::string& expr) {
    return "float s = " + expr + ";\n";
}
} // namespace

TEST_CASE("log with a small literal bias is floored at the bias", "[shader_transforms]") {
    CHECK(apply("7.0+0.03*log(1.e-6+fract(sin(TIME)*4373.11))") ==
          decl("7.0+0.03*log(max(1.e-6+fract(sin(TIME)*4373.11), 1.e-6))"));
    CHECK(apply("log(1.e-6 + fract(sin(TIME) * 4373.11))") ==
          decl("log(max(1.e-6 + fract(sin(TIME) * 4373.11), 1.e-6))"));
    CHECK(apply("log(h + 1e-4)") == decl("log(max(h + 1e-4, 1e-4))"));
    CHECK(apply("log2(0.0001 + d)") == decl("log2(max(0.0001 + d, 0.0001))"));
    CHECK(apply("log (1e-6f + d)") == decl("log (max(1e-6f + d, 1e-6f))"));
    CHECK(apply("log(1.0e+0 * 0.0 + 1e-6 + x)") == decl("log(1.0e+0 * 0.0 + 1e-6 + x)"));
}

TEST_CASE("other log calls are left alone", "[shader_transforms]") {
    const char* unchanged[] = {
        "log(x)",
        "log(a + b)",
        "log(1.0 + x)",
        "log(0.01 + x)",
        "log(1e-6 + 1e-6)",
        "log(1e-6 + x - y)",
        "log(1e-6 + size-1.0)",
        "log(1e-6 + a > b ? c : d)",
        "log(max(x, 1e-6))",
        "xl_log(1e-6 + x)",
        "catalog(1e-6 + x)",
    };
    for (const char* e : unchanged) {
        INFO(e);
        CHECK(apply(e) == decl(e));
    }
}

TEST_CASE("log in comments is left alone", "[shader_transforms]") {
    const std::string line = "// log(1e-6 + x)\n/* log(1e-6 + y) */\nfloat s = 1.0;\n";
    CHECK(ShaderSourceTransforms::Apply(line) == line);
    const std::string open = "// log(1e-6 + x\nfloat s = f(1.0);\n";
    CHECK(ShaderSourceTransforms::Apply(open) == open);
}

TEST_CASE("several and nested log calls", "[shader_transforms]") {
    CHECK(apply("log(1e-6 + a) * log(b + 1e-5)") ==
          decl("log(max(1e-6 + a, 1e-6)) * log(max(b + 1e-5, 1e-5))"));
    CHECK(apply("log(1e-6 + log(1e-6 + a))") ==
          decl("log(max(1e-6 + log(1e-6 + a), 1e-6))"));
}
