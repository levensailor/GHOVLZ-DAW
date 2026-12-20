#include "core/Log.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace fs = std::filesystem;
using namespace ghovlz;

static std::chrono::system_clock::time_point utcSeconds(long long seconds) {
    return std::chrono::system_clock::time_point(std::chrono::seconds(seconds));
}

static std::string readAll(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

TEST_CASE("LOG-01 timestamps are US Eastern across both 2026 transitions") {
    REQUIRE(easternTimestamp(utcSeconds(1797774383)) == "2026-12-20 08:46:23.000 EST");
    REQUIRE(easternTimestamp(utcSeconds(1783180800)) == "2026-07-04 12:00:00.000 EDT");
    REQUIRE(easternTimestamp(utcSeconds(1772953199)) == "2026-03-08 01:59:59.000 EST");
    REQUIRE(easternTimestamp(utcSeconds(1772953200)) == "2026-03-08 03:00:00.000 EDT");
    REQUIRE(easternTimestamp(utcSeconds(1793512799)) == "2026-11-01 01:59:59.000 EDT");
    REQUIRE(easternTimestamp(utcSeconds(1793512800)) == "2026-11-01 01:00:00.000 EST");
    REQUIRE(easternTimestamp(utcSeconds(1767225599)) == "2025-12-31 18:59:59.000 EST");
}

TEST_CASE("LOG-02 the file rotates at the size cap and keeps three backups") {
    const fs::path dir = fs::temp_directory_path() / "ghovlz-log-test";
    fs::remove_all(dir);
    const fs::path file = dir / "rotate.log";
    LogConfig config;
    config.file = file.string();
    config.maxBytes = 400;
    config.backups = 3;
    config.console = false;
    logInit(config);
    const int markerLine = __LINE__ + 1;
    GHOVLZ_LOG_INFO("marker " << 42);
    const std::string first = readAll(file);
    REQUIRE(first.find(" INFO LogTests.cpp:" + std::to_string(markerLine) + " ") != std::string::npos);
    REQUIRE(first.find("() marker 42\n") != std::string::npos);
    REQUIRE((first.find(" EST ") != std::string::npos || first.find(" EDT ") != std::string::npos));
    for (int i = 0; i < 60; ++i)
        GHOVLZ_LOG_WARN("filler line " << i);
    logInit(LogConfig {});
    REQUIRE(fs::exists(file));
    for (int i = 1; i <= 3; ++i) {
        const fs::path backup = file.string() + "." + std::to_string(i);
        REQUIRE(fs::exists(backup));
        REQUIRE(fs::file_size(backup) <= config.maxBytes);
    }
    REQUIRE_FALSE(fs::exists(file.string() + ".4"));
    REQUIRE(fs::file_size(file) <= config.maxBytes);
    REQUIRE(readAll(file).find("filler line 59") != std::string::npos);
    fs::remove_all(dir);
}

TEST_CASE("LOG-03 the audio thread never writes a log line") {
    const fs::path dir = fs::temp_directory_path() / "ghovlz-log-rt";
    fs::remove_all(dir);
    const fs::path file = dir / "rt.log";
    LogConfig config;
    config.file = file.string();
    config.console = false;
    logInit(config);
    {
        RtScope audioThread;
        GHOVLZ_LOG_ERROR("from the callback");
    }
    GHOVLZ_LOG_INFO("from the message thread");
    logInit(LogConfig {});
    const std::string text = readAll(file);
    REQUIRE(text.find("from the callback") == std::string::npos);
    REQUIRE(text.find("from the message thread") != std::string::npos);
    fs::remove_all(dir);
}
