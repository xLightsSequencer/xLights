#include <catch2/catch_test_macros.hpp>

#if defined(__APPLE__)

#include "utils/xlCrashCapture.h"

#include <cerrno>
#include <cstdint>
#include <csignal>
#include <unistd.h>
#include <sys/wait.h>

namespace {

// Stands in for wx's fatal-exception hook: installed the way wx installs it
// (plain handler, no flags) and, like a crash report whose modal dialog pokes
// a half-destroyed window, faults again from inside the handler.
void faultingHostHandler(int) {
    *(volatile int*)(uintptr_t)8 = 1;
    _exit(3);
}

// Runs in the forked child: never returns.
[[noreturn]] void childCrashesInsideReport() {
    struct sigaction host {};
    host.sa_handler = faultingHostHandler;
    sigemptyset(&host.sa_mask);
    sigaction(SIGSEGV, &host, nullptr);
    sigaction(SIGBUS, &host, nullptr);

    xlCrashCapture::InstallFaultInfoCapture();

    *(volatile int*)(uintptr_t)16 = 1;
    _exit(4);
}

// Waits up to timeoutMs for pid; kills it and returns false if it is still running.
bool waitWithTimeout(pid_t pid, int timeoutMs, int& status) {
    for (int waited = 0; waited < timeoutMs; waited += 20) {
        pid_t const r = waitpid(pid, &status, WNOHANG);
        if (r == pid) {
            return true;
        }
        if (r < 0 && errno != EINTR) {
            return false;
        }
        usleep(20 * 1000);
    }
    kill(pid, SIGKILL);
    waitpid(pid, &status, 0);
    return false;
}

} // namespace

TEST_CASE("A fault inside the chained crash report kills the process instead of spinning", "[crashcapture]") {
    pid_t const pid = fork();
    REQUIRE(pid >= 0);
    if (pid == 0) {
        childCrashesInsideReport();
    }

    int status = 0;
    bool const exited = waitWithTimeout(pid, 5000, status);
    INFO("child still running after 5s means the nested fault re-executed forever");
    REQUIRE(exited);
    REQUIRE(WIFSIGNALED(status));
    CHECK((WTERMSIG(status) == SIGSEGV || WTERMSIG(status) == SIGBUS));
}

#endif
