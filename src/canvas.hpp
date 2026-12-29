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
Color ink(unsigned index);
void drawGarden(const World& world, const View& view, int selected);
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
    const char* message;
};
enum class Action { none, pause, speed, help, star, planet, fit, restore };
Action hudHit(Vector2 p);
void drawHud(const Hud& hud);
} // namespace gg
