#pragma once

#include "core/RtGuard.h"

#include <chrono>
#include <cstddef>
#include <sstream>
#include <string>

namespace ghovlz {

enum class LogLevel { Debug, Info, Warn, Error };

struct LogConfig {
    // Empty logs to the console only.
    std::string file;
    std::size_t maxBytes = 1024 * 1024;
    int backups = 3;
    bool console = true;
};

// Message thread only. Replaces the previous configuration and reopens the file.
void logInit(const LogConfig& config);

// Per-user log file: %USERPROFILE%/AppData/Roaming/GHOVLZ/logs on Windows,
// ~/Library/Logs/GHOVLZ on macOS, ~/.config/ghovlz/logs on Linux.
std::string defaultLogPath();

void logWrite(LogLevel level, const char* file, const char* function, int line, const std::string& message);

// "2026-12-20 08:46:23.000 EST". US Eastern rules: EDT from 02:00 on the second
// Sunday in March to 02:00 on the first Sunday in November, EST otherwise.
std::string easternTimestamp(std::chrono::system_clock::time_point when);

} // namespace ghovlz

// The audio thread never logs: the message is dropped before it is formatted.
#define GHOVLZ_LOG(level, expr)                                                             \
    do {                                                                                    \
        if (!::ghovlz::rtGuardActive()) {                                                   \
            std::ostringstream ghovlzLogLine;                                               \
            ghovlzLogLine << expr;                                                          \
            ::ghovlz::logWrite(level, __FILE__, __func__, __LINE__, ghovlzLogLine.str());   \
        }                                                                                   \
    } while (false)

#define GHOVLZ_LOG_DEBUG(expr) GHOVLZ_LOG(::ghovlz::LogLevel::Debug, expr)
#define GHOVLZ_LOG_INFO(expr) GHOVLZ_LOG(::ghovlz::LogLevel::Info, expr)
#define GHOVLZ_LOG_WARN(expr) GHOVLZ_LOG(::ghovlz::LogLevel::Warn, expr)
#define GHOVLZ_LOG_ERROR(expr) GHOVLZ_LOG(::ghovlz::LogLevel::Error, expr)
