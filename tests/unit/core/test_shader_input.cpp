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
