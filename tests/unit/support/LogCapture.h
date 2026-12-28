#pragma once

#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

// Everything the given loggers write while this is alive, at every level, in spdlog's
// own format or the given one.
class LogCapture {
public:
    explicit LogCapture(const std::vector<std::shared_ptr<spdlog::logger>>& loggers, std::unique_ptr<spdlog::formatter> formatter = nullptr) {
        auto sink = std::make_shared<spdlog::sinks::ostream_sink_mt>(_out);
        if (formatter) {
            sink->set_formatter(std::move(formatter));
        }
        for (const auto& l : loggers) {
            _saved.push_back({ l, l->level(), l->sinks() });
            l->sinks() = { sink };
            l->set_level(spdlog::level::trace);
        }
    }
    ~LogCapture() {
        for (auto& s : _saved) {
            s.logger->sinks() = std::move(s.sinks);
            s.logger->set_level(s.level);
        }
    }
    LogCapture(const LogCapture&) = delete;
    LogCapture& operator=(const LogCapture&) = delete;

    std::string Text() const { return _out.str(); }

private:
    struct Saved {
        std::shared_ptr<spdlog::logger> logger;
        spdlog::level::level_enum level;
        std::vector<spdlog::sink_ptr> sinks;
    };
    std::ostringstream _out;
    std::vector<Saved> _saved;
};
