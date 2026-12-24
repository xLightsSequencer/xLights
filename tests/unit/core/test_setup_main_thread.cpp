#include <catch2/catch_test_macros.hpp>
#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>

#include <thread>

#include "utils/ThreadUtils.h"

namespace {

// The app registers its main thread at startup. Without that Windows can't tell which thread
// is the main one, and everything core only does there is skipped.
class MainThreadSetup : public Catch::EventListenerBase {
public:
    using Catch::EventListenerBase::EventListenerBase;

    void testRunStarting(Catch::TestRunInfo const&) override {
        SetMainThreadId();
    }
};

} // namespace

CATCH_REGISTER_LISTENER(MainThreadSetup)

TEST_CASE("Tests run on the main thread", "[utils]") {
    CHECK(IsMainThread());
    bool other = true;
    std::thread([&] { other = IsMainThread(); }).join();
    CHECK_FALSE(other);
}
