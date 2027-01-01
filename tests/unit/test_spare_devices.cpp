#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <memory>
#include <random>
#include <thread>
#include <vector>

#include "media/SpareDevices.h"

namespace {

// Stands in for ID3D11Device, whose errors are negative too. Never deleted by
// Release, so a test can look at it afterwards.
struct FakeDevice {
    std::atomic<long> reason{ 0 };
    std::atomic<int> refs{ 1 };
    std::atomic<int> users{ 0 };

    long GetDeviceRemovedReason() const { return reason; }
    void Release() { --refs; }
};

constexpr long kRemoved = -1; // any failure

} // namespace

TEST_CASE("A video device is handed to one reader only, the last one kept first", "[media]") {
    SpareDevices<FakeDevice> spares;
    CHECK(spares.Take() == nullptr);

    FakeDevice a, b;
    spares.Keep(&a);
    spares.Keep(&b);
    CHECK(spares.Take() == &b);
    CHECK(spares.Take() == &a);
    CHECK(spares.Take() == nullptr);
    CHECK(a.refs == 1);
    CHECK(b.refs == 1);
}

TEST_CASE("A video device that is lost while kept is released, not handed on", "[media]") {
    SpareDevices<FakeDevice> spares;
    FakeDevice works, lost1, lost2;
    spares.Keep(&works);
    spares.Keep(&lost1);
    spares.Keep(&lost2);
    lost1.reason = kRemoved;
    lost2.reason = kRemoved;
    CHECK(spares.Take() == &works);
    CHECK(works.refs == 1);
    CHECK(lost1.refs == 0);
    CHECK(lost2.refs == 0);

    spares.Keep(&works);
    works.reason = kRemoved;
    CHECK(spares.Take() == nullptr);
    CHECK(works.refs == 0);
}

TEST_CASE("Trimming the kept video devices releases the longest unused", "[media]") {
    SpareDevices<FakeDevice> spares;
    FakeDevice d[4];
    for (FakeDevice& x : d) {
        spares.Keep(&x);
    }
    spares.Trim(4);
    CHECK(d[0].refs == 1);
    spares.Trim(2);
    CHECK(d[0].refs == 0);
    CHECK(d[1].refs == 0);
    CHECK(d[2].refs == 1);
    CHECK(d[3].refs == 1);
    spares.Trim(0);
    CHECK(d[2].refs == 0);
    CHECK(d[3].refs == 0);
    CHECK(spares.Take() == nullptr);
}

// The same steps as the readers of WindowsHardwareVideoReader: count in, take or
// make a device, use it, keep it, count out, trim to the readers still open.
TEST_CASE("Video readers that open and close at once never share or leak a device", "[media]") {
    constexpr int THREADS = 8;
    constexpr int OPENS = 2000;
    SpareDevices<FakeDevice> spares;
    std::atomic<int> open{ 0 };
    std::atomic<int> shared{ 0 };
    std::vector<std::vector<std::unique_ptr<FakeDevice>>> made(THREADS);

    std::vector<std::thread> readers;
    for (int t = 0; t < THREADS; ++t) {
        readers.emplace_back([&, t] {
            std::mt19937 random(t);
            for (int i = 0; i < OPENS; ++i) {
                ++open;
                FakeDevice* device = spares.Take();
                if (device == nullptr) {
                    made[t].push_back(std::make_unique<FakeDevice>());
                    device = made[t].back().get();
                }
                if (device->users.fetch_add(1) != 0) {
                    ++shared;
                }
                if (random() % 4 == 0) {
                    std::this_thread::yield();
                }
                device->users.fetch_sub(1);
                spares.Keep(device);
                spares.Trim((size_t)std::min(--open, 4));
            }
        });
    }
    for (std::thread& r : readers) {
        r.join();
    }
    CHECK(shared == 0);
    CHECK(spares.Take() == nullptr);
    int alive = 0;
    for (const auto& list : made) {
        for (const auto& device : list) {
            alive += device->refs;
        }
    }
    CHECK(alive == 0);
}
