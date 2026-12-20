#include "core/Log.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <system_error>

namespace fs = std::filesystem;

namespace ghovlz {
namespace {

#if defined(_WIN32)
constexpr const char* kLogRootVar = "USERPROFILE";
constexpr const char* kLogDirs[] = {"AppData", "Roaming", "GHOVLZ", "logs"};
#elif defined(__APPLE__)
constexpr const char* kLogRootVar = "HOME";
constexpr const char* kLogDirs[] = {"Library", "Logs", "GHOVLZ"};
#else
constexpr const char* kLogRootVar = "HOME";
constexpr const char* kLogDirs[] = {".config", "ghovlz", "logs"};
#endif
constexpr const char* kLogFileName = "ghovlz.log";

constexpr int64_t kSecondsPerDay = 86400;
constexpr int64_t kEstOffsetSeconds = -5 * 3600;
constexpr int64_t kEdtOffsetSeconds = -4 * 3600;

struct LogState {
    std::mutex mutex;
    LogConfig config;
    std::ofstream file;
    std::size_t size = 0;
};

LogState& logState() {
    static LogState state;
    return state;
}

int64_t floorDiv(int64_t a, int64_t b) {
    const int64_t q = a / b;
    return (a % b != 0 && (a < 0) != (b < 0)) ? q - 1 : q;
}

// Howard Hinnant's civil-calendar conversions. Day 0 is 1970-01-01.
int64_t daysFromCivil(int64_t y, int m, int d) {
    y -= m <= 2 ? 1 : 0;
    const int64_t era = floorDiv(y, 400);
    const int64_t yoe = y - era * 400;
    const int64_t mp = m > 2 ? m - 3 : m + 9;
    const int64_t doy = (153 * mp + 2) / 5 + d - 1;
    const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

void civilFromDays(int64_t z, int64_t& y, int& m, int& d) {
    z += 719468;
    const int64_t era = floorDiv(z, 146097);
    const int64_t doe = z - era * 146097;
    const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int64_t mp = (5 * doy + 2) / 153;
    d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
    m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
    y = yoe + era * 400 + (m <= 2 ? 1 : 0);
}

// 0 is Sunday. 1970-01-01 was a Thursday.
int64_t weekday(int64_t days) { return (days % 7 + 7 + 4) % 7; }

int64_t nthSunday(int64_t year, int month, int n) {
    const int64_t first = daysFromCivil(year, month, 1);
    return first + (7 - weekday(first)) % 7 + 7 * (n - 1);
}

bool easternDaylight(int64_t utcSeconds) {
    int64_t year = 0;
    int month = 0;
    int day = 0;
    civilFromDays(floorDiv(utcSeconds, kSecondsPerDay), year, month, day);
    const int64_t start = nthSunday(year, 3, 2) * kSecondsPerDay + 2 * 3600 - kEstOffsetSeconds;
    const int64_t end = nthSunday(year, 11, 1) * kSecondsPerDay + 2 * 3600 - kEdtOffsetSeconds;
    return utcSeconds >= start && utcSeconds < end;
}

const char* levelName(LogLevel level) {
    switch (level) {
        case LogLevel::Debug:
            return "DEBUG";
        case LogLevel::Info:
            return "INFO";
        case LogLevel::Warn:
            return "WARN";
        case LogLevel::Error:
            return "ERROR";
    }
    return "INFO";
}

std::string baseName(const char* path) {
    const std::string full = path ? path : "";
    const auto slash = full.find_last_of("/\\");
    return slash == std::string::npos ? full : full.substr(slash + 1);
}

std::string backupPath(const std::string& file, int index) { return file + "." + std::to_string(index); }

void openFile(LogState& state) {
    state.file.close();
    state.size = 0;
    if (state.config.file.empty())
        return;
    const fs::path path(state.config.file);
    std::error_code ec;
    if (path.has_parent_path())
        fs::create_directories(path.parent_path(), ec);
    const auto existing = fs::file_size(path, ec);
    state.size = ec ? 0 : static_cast<std::size_t>(existing);
    state.file.open(path, std::ios::app | std::ios::binary);
}

void rotate(LogState& state) {
    state.file.close();
    const std::string& base = state.config.file;
    std::error_code ec;
    if (state.config.backups <= 0) {
        fs::remove(base, ec);
    } else {
        fs::remove(backupPath(base, state.config.backups), ec);
        for (int i = state.config.backups - 1; i >= 1; --i)
            fs::rename(backupPath(base, i), backupPath(base, i + 1), ec);
        fs::rename(base, backupPath(base, 1), ec);
    }
    state.file.open(base, std::ios::trunc | std::ios::binary);
    state.size = 0;
}

} // namespace

void logInit(const LogConfig& config) {
    LogState& state = logState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.config = config;
    openFile(state);
}

std::string defaultLogPath() {
    const char* root = std::getenv(kLogRootVar);
    fs::path path = root ? fs::path(root) : fs::current_path();
    for (const char* dir : kLogDirs)
        path /= dir;
    return (path / kLogFileName).string();
}

std::string easternTimestamp(std::chrono::system_clock::time_point when) {
    const int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(when.time_since_epoch()).count();
    const int64_t utc = floorDiv(ms, 1000);
    const bool daylight = easternDaylight(utc);
    const int64_t local = utc + (daylight ? kEdtOffsetSeconds : kEstOffsetSeconds);
    const int64_t days = floorDiv(local, kSecondsPerDay);
    const int64_t secondOfDay = local - days * kSecondsPerDay;
    int64_t year = 0;
    int month = 0;
    int day = 0;
    civilFromDays(days, year, month, day);
    char text[64];
    std::snprintf(text, sizeof(text), "%04lld-%02d-%02d %02d:%02d:%02d.%03d %s", static_cast<long long>(year), month, day,
                  static_cast<int>(secondOfDay / 3600), static_cast<int>(secondOfDay / 60 % 60),
                  static_cast<int>(secondOfDay % 60), static_cast<int>(ms - utc * 1000), daylight ? "EDT" : "EST");
    return text;
}

void logWrite(LogLevel level, const char* file, const char* function, int line, const std::string& message) {
    if (rtGuardActive())
        return;
    const std::string text = easternTimestamp(std::chrono::system_clock::now()) + " " + levelName(level) + " " +
                             baseName(file) + ":" + std::to_string(line) + " " + (function ? function : "?") + "() " +
                             message + "\n";
    LogState& state = logState();
    std::lock_guard<std::mutex> lock(state.mutex);
    if (state.config.console)
        std::cerr << text;
    if (!state.file.is_open())
        return;
    if (state.size > 0 && state.size + text.size() > state.config.maxBytes)
        rotate(state);
    state.file << text;
    state.file.flush();
    state.size += text.size();
}

} // namespace ghovlz
