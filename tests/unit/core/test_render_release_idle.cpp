#include <catch2/catch_test_macros.hpp>

#include <memory>

#include "models/Model.h"
#include "models/ModelManager.h"
#include "render/HeadlessRenderContext.h"
#include "render/RenderBuffer.h"

namespace {

struct CountingCache : EffectRenderCache {
    explicit CountingCache(int* released) : released(released) {}
    void ReleaseWhenIdle() override { ++*released; }
    int* released;
};

struct Fixture {
    HeadlessRenderContext ctx;
    std::unique_ptr<Model> model;
    std::unique_ptr<RenderBuffer> rb;

    Fixture() {
        model.reset(ctx.AllModels.CreateDefaultModel("Single Line"));
        rb = std::make_unique<RenderBuffer>(&ctx, nullptr, model.get());
        rb->InitBuffer(1, 10, "None");
    }
};

} // namespace

TEST_CASE("ReleaseIdleCaches releases every effect's state but the kept one", "[render][release_idle]") {
    Fixture f;
    int keptReleased = 0;
    int otherReleased = 0;
    int thirdReleased = 0;
    f.rb->infoCache[3] = new CountingCache(&keptReleased);
    f.rb->infoCache[7] = new CountingCache(&otherReleased);
    f.rb->infoCache[9] = new CountingCache(&thirdReleased);
    f.rb->infoCache[11] = nullptr; // effects create their slot lazily

    f.rb->ReleaseIdleCaches(3);

    CHECK(keptReleased == 0);
    CHECK(otherReleased == 1);
    CHECK(thirdReleased == 1);
    // The state itself stays: a later effect of that type reinitialises it.
    CHECK(f.rb->infoCache.at(7) != nullptr);
}

TEST_CASE("ReleaseIdleCaches with no effect releases everything", "[render][release_idle]") {
    Fixture f;
    int a = 0;
    int b = 0;
    f.rb->infoCache[0] = new CountingCache(&a);
    f.rb->infoCache[42] = new CountingCache(&b);

    f.rb->ReleaseIdleCaches(-1);

    CHECK(a == 1);
    CHECK(b == 1);
}
