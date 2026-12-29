#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <raylib.h>
#include <rlgl.h>
#include "archive.hpp"
#include "export.hpp"
#include <chrono>
#include <span>

namespace gg {
std::expected<std::filesystem::path,std::string> exportDrawing(const std::filesystem::path& directory) {
    if(directory.empty()) return std::unexpected("No local export directory");
    auto* context=glfwGetCurrentContext();
    if(!context) return std::unexpected("No graphics context");
    int width{},height{};
    glfwGetFramebufferSize(context,&width,&height);
    // Read the real framebuffer, rather than a scaled logical/window resolution.
    // Bound a single export's transient allocation (RGBA pixels + PNG encoder).
    if(width<=0||height<=0||width>8192||height>8192||
       static_cast<long long>(width)*height>16'777'216)
        return std::unexpected("Drawable size outside PNG export limits");
    rlDrawRenderBatchActive();
    Image image{rlReadScreenPixels(width,height),width,height,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    if(!image.data) return std::unexpected("Could not read the drawable");
    int size=0;
    auto* data=ExportImageToMemory(image,".png",&size);
    UnloadImage(image);
    if(!data||size<=0) {
        if(data) MemFree(data);
        return std::unexpected("Could not encode PNG");
    }
    const auto ticks=std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    const auto path=directory/("garden-"+std::to_string(ticks)+".png");
    auto result=writeNewFile(path,std::span<const char>(reinterpret_cast<const char*>(data),static_cast<std::size_t>(size)));
    MemFree(data);
    return result;
}
} // namespace gg
