#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>
#include <vector>

#include "effects/ShaderEffect.h"
#include "render/GPURenderUtils.h"
#include "render/SequenceElements.h"
#include "support/TempDir.h"

#include "test_gpu_common.h"

using namespace gpuhelp;

// Shaders on a Canvas layer. The canvas pre-load only fills the buffer a
// shader samples as its input.

namespace {

std::string Isf(const std::string& inputs, const std::string& body) {
    return "/*{ \"DESCRIPTION\": \"test\", \"INPUTS\": [" + inputs + "] }*/\n" + body;
}

const std::string kImage = R"({ "NAME": "inputImage", "TYPE": "image" })";

// Reads nothing. Its colour follows x, y and time.
const std::string kPlainShader = Isf("", "void main() { gl_FragColor = vec4(isf_FragNormCoord, fract(TIME), 1.0); }\n");
// Red follows x and blue y; green is its input's.
const std::string kReadingShader = Isf(kImage, "void main() { gl_FragColor = vec4(isf_FragNormCoord.x, IMG_NORM_PIXEL(inputImage, isf_FragNormCoord).g, "
                                               "isf_FragNormCoord.y, 1.0); }\n");

EffectSpec ShaderOn(const std::string& file, int startMs, int endMs, const std::string& settings) {
    return Eff("M", 0, "Shader", startMs, endMs, Pal("#FF0000"), "E_0FILEPICKERCTRL_IFS=" + file + settings);
}

const std::string kCanvas = ",T_CHECKBOX_Canvas=1";

// An error colour fills the whole buffer; the test shaders' colours follow x and y.
bool DrewShader(const Rendered& r, unsigned int frame = 0) {
    return !(r.rgb(frame, 0) == r.rgb(frame, kSide * kSide - 1));
}

const std::string kFloat = R"({ "NAME": "level", "TYPE": "float", "DEFAULT": 0.5, "MIN": 0.0, "MAX": 1.0 })";

bool Reads(const std::string& inputs, const std::string& body) {
    std::unique_ptr<ShaderConfig> config(ShaderEffect::ParseShaderFromSource("test.fs", Isf(inputs, body), nullptr));
    REQUIRE(config != nullptr);
    return config->ReadsInput();
}

} // namespace

TEST_CASE("GPU shader that ignores its input draws the same with and without Canvas", "[gpu][canvas][shader]") {
    XL_REQUIRE_GPU();
    TempDir dir;
    const std::string plain = dir.Write("plain.fs", kPlainShader);
    // One effect, two in a row, and the same with Overlay Background, which
    // skips the clear between frames.
    for (const std::string settings : { "", ",B_CHECKBOX_OverlayBkg=1" }) {
        for (bool split : { false, true }) {
            INFO("settings \"" << settings << "\", " << (split ? "two effects" : "one effect"));
            auto render = [&](const std::string& extra) {
                // Layer 1 is only lit in the last frame.
                ShowSpec s = MatrixShow({ ShaderOn(plain, 0, split ? 250 : 500, settings + extra), Eff("M", 1, "On", 450, 500, Pal("#00FF00")) });
                if (split) {
                    s.effects.push_back(ShaderOn(plain, 250, 500, settings + extra));
                }
                return Render(s);
            };
            const Rendered normal = render("");
            const Rendered canvas = render(kCanvas);
            REQUIRE(normal.rendered);
            REQUIRE(canvas.rendered);
            REQUIRE(normal.frames == 10);
            REQUIRE(canvas.frames == 10);
            if (!DrewShader(normal)) SKIP("this machine cannot draw shaders");
            for (unsigned int f = 0; f < 9; ++f) {
                INFO("frame " << f);
                CHECK((canvas.data[f] == normal.data[f]));
            }
        }
    }
}

TEST_CASE("GPU shader that reads its input sees the layers below on a Canvas layer", "[gpu][canvas][shader]") {
    XL_REQUIRE_GPU();
    TempDir dir;
    const std::string plain = dir.Write("plain.fs", kPlainShader);
    const std::string reading = dir.Write("reading.fs", kReadingShader);
    // The layer below is green. In the first show the effect before it on the
    // same layer is a shader that reads nothing.
    for (bool plainFirst : { true, false }) {
        INFO((plainFirst ? "after a shader that ignores its input" : "on its own"));
        ShowSpec s = MatrixShow({ ShaderOn(plainFirst ? plain : reading, 0, 250, kCanvas), ShaderOn(reading, 250, 500, kCanvas),
                                  Eff("M", 1, "On", 0, 500, Pal("#00FF00")) });
        const Rendered r = Render(s);
        REQUIRE(r.rendered);
        REQUIRE(r.frames == 10);
        if (plainFirst && !DrewShader(r)) SKIP("this machine cannot draw shaders");
        for (unsigned int f = plainFirst ? 5 : 0; f < r.frames; ++f) {
            size_t notGreen = 0;
            for (unsigned int n = 0; n < (unsigned int)(kSide * kSide); ++n) {
                notGreen += r.rgb(f, n).g < 250;
            }
            INFO("frame " << f);
            CHECK(DrewShader(r, f)); // the error yellow has as much green
            CHECK(notGreen == 0);
        }
    }
}

TEST_CASE("A shader that names no sampler does not read its input", "[shader]") {
    CHECK_FALSE(Reads("", "void main() { gl_FragColor = vec4(isf_FragNormCoord, fract(TIME), 1.0); }\n"));
    CHECK_FALSE(Reads(kFloat, "void main() { gl_FragColor = vec4(level); }\n"));
    // declared but never used
    CHECK_FALSE(Reads(kImage, "void main() { gl_FragColor = vec4(1.0); }\n"));
}

TEST_CASE("A shader that may sample its input counts as reading it", "[shader]") {
    CHECK(Reads(kImage, "void main() { gl_FragColor = IMG_NORM_PIXEL(inputImage, isf_FragNormCoord); }\n"));
    CHECK(Reads(kImage, "void main() { gl_FragColor = IMG_THIS_PIXEL(inputImage); }\n"));
    CHECK(Reads("", "void main() { gl_FragColor = texture(texSampler, isf_FragNormCoord); }\n"));
    // its own sampler, through a function argument, and through macros
    CHECK(Reads("", "uniform sampler2D other;\nvoid main() { gl_FragColor = texture2D(other, isf_FragNormCoord); }\n"));
    CHECK(Reads("", "#define INPUT texSampler\nvoid main() { gl_FragColor = IMG_THIS_PIXEL(INPUT); }\n"));
    CHECK(Reads("", "#define J(a, b) a##b\nvoid main() { gl_FragColor = IMG_THIS_PIXEL(J(texSam, pler)); }\n"));
    CHECK(Reads("", "void main() { gl_FragColor = IMG_THIS_PIXEL(texSam\\\npler); }\n"));
    CHECK(Reads("", "void main() { gl_FragColor = IMG_THIS_PIXEL(texSam\\\r\npler); }\n"));
}

TEST_CASE("GPU canvas pre-load is left out for a shader that does not read it", "[gpu][canvas][shader]") {
    XL_REQUIRE_GPU();
    TempDir dir;
    const std::string plain = dir.Write("plain.fs", kPlainShader);
    const std::string reading = dir.Write("reading.fs", kReadingShader);
    const Rendered probe = Render(MatrixShow({ ShaderOn(plain, 0, 500, "") }));
    REQUIRE(probe.rendered);
    if (!DrewShader(probe)) SKIP("this machine cannot draw shaders");
    // Layer 1 is only lit in the last frame, so the pre-loads of the others
    // have nothing to blend.
    auto blends = [](const std::string& file, const std::string& settings, bool split = false) {
        ShowSpec s = MatrixShow({ ShaderOn(file, 0, split ? 250 : 500, settings), Eff("M", 1, "On", 450, 500, Pal("#00FF00")) });
        if (split) {
            s.effects.push_back(ShaderOn(file, 250, 500, settings));
        }
        const uint64_t before = GPURenderUtils::stats.blend.load();
        const Rendered r = Render(s);
        REQUIRE(r.rendered);
        REQUIRE(r.frames == 10);
        REQUIRE(DrewShader(r));
        return GPURenderUtils::stats.blend.load() - before;
    };
    const uint64_t normal = blends(plain, "");
    const uint64_t read = blends(reading, kCanvas);
    const uint64_t one = blends(plain, kCanvas);
    const uint64_t two = blends(plain, kCanvas, true);
    CHECK(read == normal + 10);
    // The first frame's pre-load is kept: the shader is only parsed as it draws
    // that frame. So is the last one's, which has a layer to blend.
    CHECK(one == normal + 2);
    // A second effect keeps its first pre-load too, though it has the same file.
    CHECK(two == normal + 3);
}
