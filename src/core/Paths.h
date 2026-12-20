#pragma once

#include <filesystem>
#include <string>

namespace ghovlz {

// Folder that holds the running executable, or the working directory when the
// platform cannot report it.
std::filesystem::path executableDir();

// The source tree's assets folder when it is present. A packaged build has no
// source tree, so it falls back to assets/ beside the executable, then to a
// macOS bundle's Contents/Resources/assets.
std::string assetsDir();

} // namespace ghovlz
