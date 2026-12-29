#pragma once

#include <expected>
#include <filesystem>
#include <string>

namespace gg {
// Call after drawing only the art into the current window, before any UI.
[[nodiscard]] std::expected<std::filesystem::path,std::string> exportDrawing(
    const std::filesystem::path& directory);
} // namespace gg
