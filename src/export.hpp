#pragma once

#include <raylib.h>
#include <expected>
#include <filesystem>
#include <string>

namespace gg {
// Reject unsupported sizes before allocating a render target or CPU image.
[[nodiscard]] bool validExportSize(int width,int height) noexcept;
// Borrows a top-down RGBA8 image: the caller retains ownership.
[[nodiscard]] std::expected<std::filesystem::path,std::string> exportImage(
    const std::filesystem::path& directory,Image image);
// Call after drawing only the art into the current window, before any UI.
[[nodiscard]] std::expected<std::filesystem::path,std::string> exportDrawing(
    const std::filesystem::path& directory);
} // namespace gg
