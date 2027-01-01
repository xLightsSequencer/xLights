#include <catch2/catch_test_macros.hpp>

#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <sstream>
#include <string>
#include <vector>

#include "utils/LogFormat.h"

TEST_CASE("HidePasswords hides user names and passwords", "[log_format]") {
    struct Row {
        std::string text, logged;
    };
    const Row rows[] = {
        { "http://me:SECRET@host/f?x=1", "http://***@host/f?x=1" },
        { "http://me:SECRET@host:8080", "http://***@host:8080" },
        { "http://me@host/f", "http://***@host/f" },
        { "http://me:SEC%23RET@[fe80::1]:80/f", "http://***@[fe80::1]:80/f" },
        { "me:SECRET@192.168.1.50", "***@192.168.1.50" },
        { "me@x.org:SECRET@192.168.1.50", "***@192.168.1.50" },
        // characters that end the host must be escaped in a password
        { "http://me:SEC@RET@host/f", "http://***@host/f" },
        { "http://me:SEC#RET@host/f", "http://***@host/f" },
        { "http://me:SEC/RET@host/f", "http://***@host/f" },
        { "http://me:SEC?RET@host/f", "http://***@host/f" },
        { "http://me:/SECRET@host/f", "http://***@host/f" },
        { "http://me:1234#RET@host/f", "http://***@host/f" },
        { "http://me:123456/RET@host/f", "http://***@host/f" },
        { "me:SEC/RET@host/f", "***@host/f" },
        // odd ways to write an address that curl accepts
        { "me:SECRET@host/f?u=http://x/", "***@host/f?u=http://x/" },
        { "http:/me:SECRET@host/f", "http:/***@host/f" },
        { "http:///me:SECRET@host/f", "http:///***@host/f" },
        { "me:SECRET@host:/f", "***@host:/f" },
        { "me:SECRET@host://f", "***@host://f" },
        { "http://me:SECRET@host:/f", "http://***@host:/f" },
        { "me:SEC:/RET@host/f", "***@host/f" },
        { "me:SECRET@h1,http://x/", "***@h1,http://x/" },
        // a controller behind an FPP
        { "http://10.0.0.1/proxy/me:SECRET@10.0.0.2/f", "http://10.0.0.1/proxy/***@10.0.0.2/f" },
        { "http://10.0.0.1:80/proxy/me:SEC/RET@10.0.0.2/f", "http://10.0.0.1:80/proxy/***@10.0.0.2/f" },
        { "http://10.0.0.1/api/proxies/me:SECRET@10.0.0.2", "http://10.0.0.1/api/proxies/***@10.0.0.2" },
        { "/api/proxies/me:SECRET@10.0.0.2", "/api/proxies/***@10.0.0.2" },
        // in a text
        { "Could not connect to joe@x.org:SECRET@192.168.1.50.", "Could not connect to ***@192.168.1.50." },
        { "timeout (GET http://me:SEC/RET@fpp/api/x). Nothing\n more", "timeout (GET http://***@fpp/api/x). Nothing\n more" },
        { "opening output 1 (me:SECRET@192.0.2.1). Do you", "opening output 1 (***@192.0.2.1). Do you" },
        { "WARN: IP address 'me:SECRET@192.168.1.50' on controller 'Garage'", "WARN: IP address '***@192.168.1.50' on controller 'Garage'" },
        { "start channel #me:SECRET@192.168.1.50:1:5 to", "start channel #***@192.168.1.50:1:5 to" },
        { "[me:SECRET@h] [me:SEC/RET@h]", "***@h] ***@h]" },
        { "a:SECRET@h1 b:SECRET@h2", "***@h1 ***@h2" },
        { R"(["C:/shows/a.xsq","me:SECRET@h1","you:SECRET@h2"])", R"(["C:/shows/a.xsq","***@h1","***@h2"])" },
        // hides more than it has to
        { "http://me:SECRET@host/a@b", "http://***@b" },
        { "Roof:me:SECRET@192.168.1.50:x", "***@192.168.1.50:x" },
    };
    for (const auto& r : rows) {
        CHECK(HidePasswords(r.text) == r.logged);
        CHECK(HidePasswords(r.logged) == r.logged);
    }
}

TEST_CASE("HidePasswords leaves everything else as it is", "[log_format]") {
    for (const std::string text : { "", " ", "/", "@", "'@:", "http:", "http://", "host", "192.168.1.50:8080", "fe80::1", "a  b\n\n", "a@b.org", "a@b:c",
                                    "Note: write to a@b.org at 10:30", "/api/x@y", "http://host/p@q", "http://host:8080/p@q", "http://host/f?mail=a@b",
                                    "http://host/f#a@b", "http://[fe80::1]/p@q", "http://[fe80::1]:8080/p@q", "[fe80::1]:80/p@q",
                                    "http://10.0.0.1/proxy/10.0.0.2:8080/p@q", "http://10.0.0.1/proxy/ a@b", "http://10.0.0.1/api/proxies/10.0.0.2",
                                    "C:/shows/a@b.xsq", "C:/a@b.xsq", R"(Can't open "C:\Users\me@work\a.xsq")", R"(('D:\Shows\Song@Home.xsq'))",
                                    R"([C:\me@work])", R"(\\nas\me@work\a.xsq)", "/home/me@work/a.xsq", "@Mega Tree:5" }) {
        CHECK(HidePasswords(text) == text);
    }
}

TEST_CASE("Log lines have no passwords, whichever logger writes them", "[log_format]") {
    std::ostringstream file, console;
    auto fileSink = std::make_shared<spdlog::sinks::ostream_sink_mt>(file);
    auto consoleSink = std::make_shared<spdlog::sinks::ostream_sink_mt>(console);

    // as the apps set it up: the format goes to the first logger, the others share its sink
    spdlog::logger first("xLights", fileSink);
    first.set_formatter(MakeLogFormatter("[%n %l] %v"));
    spdlog::logger second("curl", fileSink);
    consoleSink->set_formatter(MakeLogFormatter("%v"));
    second.sinks().push_back(consoleSink);

    first.error("An error occurred opening output {} ({}).", 1, "me:SECRET@192.0.2.1");
    second.info("GET http://host/a - 100%");
    second.warn("GET http://me:SECRET@host/a");
    CHECK(file.str() == "[xLights error] An error occurred opening output 1 (***@192.0.2.1)." + std::string(spdlog::details::os::default_eol) +
                            "[curl info] GET http://host/a - 100%" + spdlog::details::os::default_eol +
                            "[curl warning] GET http://***@host/a" + spdlog::details::os::default_eol);
    CHECK(console.str() == std::string("GET http://host/a - 100%") + spdlog::details::os::default_eol + "GET http://***@host/a" + spdlog::details::os::default_eol);
}

TEST_CASE("The default log format is spdlog's own", "[log_format]") {
    const spdlog::details::log_msg msg("curl", spdlog::level::warn, "no address");
    spdlog::memory_buf_t ours, theirs;
    MakeLogFormatter()->format(msg, ours);
    spdlog::pattern_formatter().format(msg, theirs);
    CHECK(std::string(ours.data(), ours.size()) == std::string(theirs.data(), theirs.size()));
}
