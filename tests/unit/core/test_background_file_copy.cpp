#include <catch2/catch_test_macros.hpp>

#include "../support/TempDir.h"

#include "utils/BackgroundFileCopy.h"
#include "utils/ShowFileGuard.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace {

void Write(const std::filesystem::path& p, const std::string& text) {
    std::ofstream(p, std::ios::binary) << text;
}

std::string Read(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

std::vector<BackgroundFileCopy::Job> MakeJobs(const std::filesystem::path& dir, int count) {
    std::vector<BackgroundFileCopy::Job> jobs;
    for (int i = 0; i < count; ++i) {
        const auto source = dir / ("seq" + std::to_string(i) + ".xsq");
        Write(source, "original " + std::to_string(i) + std::string(200000, 'x'));
        jobs.push_back({ source.string(), (dir / ("copy" + std::to_string(i) + ".xsq")).string() });
    }
    return jobs;
}

} // namespace

TEST_CASE("BackgroundFileCopy copies everything and reports once", "[backup]") {
    TempDir tmp;
    const auto jobs = MakeJobs(tmp.path, 20);
    BackgroundFileCopy copier;
    int calls = 0;
    std::vector<std::string> errors;
    copier.Add(jobs, [&](const std::vector<std::string>& e) {
        ++calls;
        errors = e;
    });
    copier.Finish();
    CHECK(calls == 1);
    CHECK(errors.empty());
    CHECK_FALSE(copier.IsBusy());
    for (const auto& job : jobs) {
        CHECK(Read(job.destination) == Read(job.source));
    }
}

TEST_CASE("BackgroundFileCopy keeps the old contents of a file saved right away", "[backup]") {
    TempDir tmp;
    const auto jobs = MakeJobs(tmp.path, 50);
    BackgroundFileCopy copier;
    copier.Add(jobs);
    const std::string before = Read(jobs.back().source);
    copier.EnsureCopied(jobs.back().source);
    Write(jobs.back().source, "edited");
    copier.Finish();
    CHECK(Read(jobs.back().destination) == before);
}

TEST_CASE("ShowFileGuard waits for the backup copy before replacing a file", "[backup]") {
    TempDir tmp;
    const auto jobs = MakeJobs(tmp.path, 50);
    const std::string before = Read(jobs.back().source);
    BackgroundFileCopy::Instance().Add(jobs);
    REQUIRE(ShowFileGuard::WriteFileAtomically(jobs.back().source, std::string("edited")));
    BackgroundFileCopy::Instance().Finish();
    CHECK(Read(jobs.back().source) == "edited");
    CHECK(Read(jobs.back().destination) == before);
}

TEST_CASE("BackgroundFileCopy reports a file it cannot copy", "[backup]") {
    TempDir tmp;
    BackgroundFileCopy copier;
    std::vector<std::string> errors;
    copier.Add({ { (tmp.path / "missing.xsq").string(), (tmp.path / "copy.xsq").string() } },
               [&](const std::vector<std::string>& e) { errors = e; });
    copier.Finish();
    CHECK(errors.size() == 1);
}
