#include "app/Platform.h"
#include "audio/AudioIO.h"
#include "core/Log.h"
#include "core/Paths.h"
#include "engine/Engine.h"
#include "host/PluginHost.h"
#include "midi/MidiIO.h"
#include "model/Project.h"
#include "ui/Canvas.h"
#include "ui/Paint.h"
#include "ui/Renderer.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

fs::path findBundle() {
    fs::path dir = ghovlz::executableDir();
    for (int up = 0; up < 5 && !dir.empty(); ++up) {
        std::error_code ec;
        if (fs::exists(dir, ec)) {
            for (auto it = fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied, ec);
                 it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (ec)
                    break;
                if (it->path().filename() == "GHOVLZ Test Gain.vst3")
                    return it->path();
                if (it.depth() > 3)
                    it.disable_recursion_pending();
            }
        }
        if (!dir.has_parent_path() || dir == dir.root_path())
            break;
        dir = dir.parent_path();
    }
    return {};
}

void warmMeters(ghovlz::Engine& engine) {
    engine.seek(0);
    engine.play();
    std::vector<float> block(256 * 2);
    for (int i = 0; i < 48; ++i)
        engine.process(block.data(), nullptr, 256);
    engine.setVolumeDb("kick", 6.f);
    for (int i = 0; i < 24; ++i)
        engine.process(block.data(), nullptr, 256);
}

} // namespace

int main(int argc, char** argv) {
    std::string shotDir;
    std::string themeArg;
    bool forceWarp = false;
    bool deviceLost = false;
    bool window = true;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--screenshot" && i + 1 < argc) {
            shotDir = argv[++i];
            window = false;
        } else if (arg == "--theme" && i + 1 < argc) {
            themeArg = argv[++i];
        } else if (arg == "--force-warp") {
            forceWarp = true;
        } else if (arg == "--simulate-device-lost") {
            deviceLost = true;
        } else if (arg == "--help") {
            std::cout << "GHOVLZ DAW\n"
                      << "  --screenshot <dir>          write the main views and exit\n"
                      << "  --theme <id|file|seed>      built-in id, theme JSON, or a seed\n"
                      << "  --force-warp                render screenshots through WARP when it is available\n"
                      << "  --simulate-device-lost      recreate the renderer and record the elapsed time\n";
            return 0;
        }
    }

    ghovlz::LogConfig logConfig;
    logConfig.file = ghovlz::defaultLogPath();
    ghovlz::logInit(logConfig);
    GHOVLZ_LOG_INFO("GHOVLZ DAW starting, log file " << logConfig.file);

    auto project = std::make_shared<ghovlz::Project>(ghovlz::Project::makeShowcase());
    ghovlz::Engine engine;
    auto hostPlugins = std::make_shared<ghovlz::PluginHost>();
    engine.setPluginHost(hostPlugins);
    engine.setProject(project);
    engine.prepare(48000, 256);
    const double showAt = project->playhead;
    warmMeters(engine);
    engine.seek(showAt);
    {
        std::vector<float> block(256 * 2);
        for (int i = 0; i < 2; ++i)
            engine.process(block.data(), nullptr, 256);
    }
    engine.seek(showAt);

    ghovlz::ThemeProvider themes;
    if (!themeArg.empty()) {
        if (const ghovlz::Theme* builtin = ghovlz::Theme::findBuiltin(themeArg)) {
            themes.set(*builtin, ghovlz::ThemeCommit::Commit);
            GHOVLZ_LOG_INFO("theme builtin " << builtin->id);
        } else if (fs::exists(themeArg)) {
            themes.set(ghovlz::Theme::loadFile(themeArg), ghovlz::ThemeCommit::Commit);
            GHOVLZ_LOG_INFO("theme file " << themes.current().id);
        } else {
            themes.set(ghovlz::Theme::fromSeed(themeArg), ghovlz::ThemeCommit::Commit);
            GHOVLZ_LOG_INFO("theme seed " << themeArg);
        }
    }

    ghovlz::Frame frame;
    frame.theme = &themes.current();
    frame.project = project.get();
    frame.engine = &engine;
    frame.playing = engine.playing();
    frame.playhead = engine.playhead();
    frame.cpu = std::max(0.04f, engine.cpuLoad());
    frame.backend = "CPU";
    frame.audioBackend = "Off";

    const fs::path bundle = findBundle();
    if (!bundle.empty()) {
        std::string error;
        auto plugin = hostPlugins->instantiate(bundle.string(), error);
        if (plugin) {
            frame.pluginLoaded = true;
            frame.pluginGain = plugin->get("Gain");
            GHOVLZ_LOG_INFO("loaded test plug-in " << bundle.string());
        } else {
            GHOVLZ_LOG_WARN("test plug-in " << bundle.string() << " did not load: " << error);
        }
    }

    if (!shotDir.empty()) {
        std::error_code ec;
        fs::create_directories(shotDir, ec);
        ghovlz::RendererDesc desc;
        desc.width = 1680;
        desc.height = 980;
        desc.preference = forceWarp ? ghovlz::RendererPreference::Warp : ghovlz::RendererPreference::Auto;
        auto canvas = ghovlz::openRenderer(desc);
        if (!canvas) {
            GHOVLZ_LOG_ERROR("renderer failed to open");
            return 1;
        }
        frame.backend = canvas->backendName();
        if (forceWarp && std::string(frame.backend) != "WARP") {
            GHOVLZ_LOG_ERROR("force-warp opened " << frame.backend);
            return 1;
        }
        const ghovlz::View views[] = {ghovlz::View::Arrangement, ghovlz::View::Session, ghovlz::View::Perform,
                                      ghovlz::View::Mixer, ghovlz::View::Device, ghovlz::View::Piano,
                                      ghovlz::View::Browser, ghovlz::View::Plugin, ghovlz::View::Prefs};
        const char* names[] = {"arrangement.png", "session.png", "perform.png", "mixer.png",
                               "device-chain.png", "piano-roll.png", "browser.png", "plugin.png", "theme.png"};
        auto paint = [&] {
            canvas->begin();
            ghovlz::paintFrame(*canvas, frame);
            canvas->end();
        };
        for (int i = 0; i < 9; ++i) {
            frame.view = views[i];
            frame.playhead = engine.playhead();
            paint();
            const fs::path out = fs::path(shotDir) / names[i];
            if (!canvas->savePng(out.string())) {
                GHOVLZ_LOG_ERROR("failed to write " << out.string());
                return 1;
            }
            GHOVLZ_LOG_INFO("wrote " << out.string());
        }
        frame.view = ghovlz::View::Arrangement;
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 30; ++i)
            paint();
        const auto t1 = std::chrono::steady_clock::now();
        const double cold = std::chrono::duration<double, std::milli>(t1 - t0).count() / 30.0;
        const auto t2 = std::chrono::steady_clock::now();
        for (int i = 0; i < 200; ++i)
            paint();
        const auto t3 = std::chrono::steady_clock::now();
        const double warm = std::chrono::duration<double, std::milli>(t3 - t2).count() / 200.0;
        std::ofstream bench(fs::path(shotDir) / "frame-times.txt");
        bench << "backend " << frame.backend << "\n";
        bench << "first 30 ms " << cold << "\n";
        bench << "next 200 ms " << warm << "\n";
        if (forceWarp)
            bench << "force-warp requested\n";
        if (deviceLost) {
            const auto lost0 = std::chrono::steady_clock::now();
            canvas = ghovlz::openRenderer(desc);
            if (!canvas)
                return 1;
            frame.backend = canvas->backendName();
            paint();
            const auto lost1 = std::chrono::steady_clock::now();
            const double lostMs = std::chrono::duration<double, std::milli>(lost1 - lost0).count();
            bench << "device-lost ms " << lostMs << "\n";
            bench << "device-lost backend " << frame.backend << "\n";
            GHOVLZ_LOG_INFO("device-lost ms " << lostMs);
            if (lostMs >= 1000.0)
                return 1;
        }
        GHOVLZ_LOG_INFO("frame ms cold " << cold << " warm " << warm);
        return 0;
    }

    if (!window)
        return 0;
    ghovlz::AppHost host;
    host.engine = &engine;
    host.project = project;
    host.frame = frame;
    host.themes = &themes;
    host.frame.widgets = &host.widgets;
    return ghovlz::runWindow(host);
}
