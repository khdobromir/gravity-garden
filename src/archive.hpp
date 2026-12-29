#pragma once

#include "score.hpp"
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

namespace gg {
struct GardenRecord {
    World world;
    std::optional<std::vector<Body>> baseline;
    Vec center{};
    double zoom=1;
    int study=0,originalStudy=0,selected=-1,rate=2,palette=0;
    double plantMass=1;
    unsigned nextInk=1;
    bool paused=false;
    FrozenLayers layers;
    std::optional<Score> score;
    Tick scoreTick=0; // Rebuild the transport (including stopped ink) by seeking here.
};
// Each world/plate with 24 long-exposure strokes fits beneath 10 MiB even
// at maximum printed double precision. Legacy formats keep the original cap.
inline constexpr std::size_t legacyArchiveBytes=10*1024*1024;
inline constexpr std::size_t maxArchiveBytes=(maxFrozenLayers+1)*legacyArchiveBytes;
[[nodiscard]] std::filesystem::path archiveDirectory();
// Publish a fully encoded file without overwriting an existing destination.
[[nodiscard]] std::expected<std::filesystem::path,std::string>
writeNewFile(const std::filesystem::path& destination,std::span<const char> bytes);
[[nodiscard]] std::expected<std::vector<std::string>,std::string>
listGardens(const std::filesystem::path& directory);
[[nodiscard]] std::expected<std::filesystem::path,std::string>
saveGarden(const std::filesystem::path& directory,std::string_view name,const GardenRecord& record);
[[nodiscard]] std::expected<GardenRecord,std::string>
loadGarden(const std::filesystem::path& directory,std::string_view name);
} // namespace gg
