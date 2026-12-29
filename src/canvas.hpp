#pragma once
#include "garden.hpp"
#include <raylib.h>
#include <string_view>

namespace gg {
struct View {
    Vec center{};
    double zoom=1;
    [[nodiscard]] double scale() const;
    [[nodiscard]] Vector2 screen(Vec p) const;
    [[nodiscard]] Vec world(Vector2 p) const;
    void zoomAt(Vector2 p, double wheel);
};
inline constexpr std::array<const char*,4> paletteNames{"Aurora","Ember","Pelagic","Porcelain"};
Color ink(unsigned index, int palette=0);
Color field(int palette);
void drawGarden(const World& world, const View& view, int selected, int palette);
void drawPreview(std::span<const Vec> points, const View& view, Color color);
void arrow(Vector2 start, Vector2 end, Color color);
void loadType();
void unloadType();
void label(const char* text, float x, float y, int size, Color color, float tracking=1);
int textWidth(const char* text, int size, float tracking=1);
struct Hud {
    const char* title;
    int study, selected, bodyCount;
    unsigned color;
    double mass, speed;
    bool paused, help;
    int palette;
    Reference reference;
    bool longExposure;
    const char* message;
};
enum class Action { none, pause, speed, help, star, planet, fit, restore,
                    palette, frame, exposure, next, erase };
Action hudHit(Vector2 p);
Rectangle guideRect();
bool hudOccludes(Vector2 p, bool help);
void drawHud(const Hud& hud);
} // namespace gg
