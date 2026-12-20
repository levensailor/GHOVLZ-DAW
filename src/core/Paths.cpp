#include "core/Paths.h"

#include <cstdint>
#include <system_error>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace fs = std::filesystem;

namespace ghovlz {

fs::path executableDir() {
#if defined(_WIN32)
    wchar_t buf[4096];
    const DWORD n = GetModuleFileNameW(nullptr, buf, 4096);
    if (n == 0)
        return fs::current_path();
    return fs::path(buf).parent_path();
#else
    std::error_code ec;
#if defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::vector<char> buf(static_cast<size_t>(size) + 1, '\0');
    if (_NSGetExecutablePath(buf.data(), &size) != 0)
        return fs::current_path();
    const fs::path exe = fs::canonical(buf.data(), ec);
#else
    const fs::path exe = fs::canonical("/proc/self/exe", ec);
#endif
    if (ec)
        return fs::current_path();
    return exe.parent_path();
#endif
}

std::string assetsDir() {
    static const std::string dir = [] {
        std::error_code ec;
        if (fs::is_directory(fs::path(GHOVLZ_ASSETS_DIR) / "fonts", ec))
            return std::string(GHOVLZ_ASSETS_DIR);
        const fs::path exe = executableDir();
        for (const fs::path& candidate : {exe / "assets", exe / ".." / "Resources" / "assets"}) {
            if (fs::is_directory(candidate / "fonts", ec))
                return candidate.lexically_normal().string();
        }
        return std::string(GHOVLZ_ASSETS_DIR);
    }();
    return dir;
}

} // namespace ghovlz
