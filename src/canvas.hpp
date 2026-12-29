#pragma once
#include "garden.hpp"
#include "challenges.hpp"
#include "score.hpp"
#include <raylib.h>
#include <string_view>

namespace gg {
struct View {
    Vec center{};
    double zoom=1;
    int width=0,height=0; // zero uses the window, explicit dimensions for clean offscreen plates
    [[nodiscard]] int pixelWidth() const;
    [[nodiscard]] int pixelHeight() const;
    [[nodiscard]] double scale() const;
    [[nodiscard]] Vector2 screen(Vec p) const;
    [[nodiscard]] Vec world(Vector2 p) const;
    void zoomAt(Vector2 p, double wheel);
};
inline constexpr std::array<const char*,4> paletteNames{"Aurora","Ember","Pelagic","Porcelain"};
Color ink(unsigned index, int palette=0);
Color bodyInk(const Body& body, int palette);
Color field(int palette);
void drawGarden(const World& world, const View& view, int selected, int palette);
void drawBodies(const World& world, const View& view, int selected, int palette);
void drawTrailsOnly(const World& world, const View& view, int palette);
void drawFrozenLayers(std::span<const FrozenLayer> layers, const View& view);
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
    std::optional<Color> selectedInk=std::nullopt;
    bool layersOpen=false;
    int frozenCount=0;
};
enum class Action { none, pause, speed, help, star, planet, fit, restore,
                    palette, frame, exposure, next, erase, catalog, retry, advance, archive, layers, score };
Action hudHit(Vector2 p);
Rectangle guideRect();
bool hudOccludes(Vector2 p, bool help);
void drawHud(const Hud& hud);

enum class InspectorControl { none, previous, next, close, mass, velocityX, velocityY,
                              swatch, hex, width, brightness, opacity, showBody, showTrail };
struct InspectorHit {
    InspectorControl control=InspectorControl::none;
    int value=0; // -1 / +1 for a step, palette slot for a swatch
};
InspectorHit inspectorHit(Vector2 p);
bool inspectorOccludes(Vector2 p);
void drawInspector(const Body& body, int selected, int count, int palette,
                   std::optional<std::string_view> hexDraft=std::nullopt);

enum class LayerControl { none, freeze, close, visibility, raise, lower, opacity, remove };
struct LayerHit {
    LayerControl control=LayerControl::none;
    std::size_t index=0; // underlying stack, bottom to top
    int value=0; // -1 / +1 for opacity
};
LayerHit layerHit(Vector2 p, std::size_t count);
bool layersOccludes(Vector2 p);
void drawLayerPanel(std::span<const FrozenLayer> layers, bool canFreeze, int palette);

enum class FrameAction { none, freeze, discard, cancel };
FrameAction frameHit(Vector2 p);
void drawFrameChoice(Reference from, Reference to, bool canFreeze, int palette);

enum class ScoreControl { none, exit, play, restart, seek, duration, newScore, demo,
                          archive, exportImage, selectEvent, prevPage, nextPage, add, edit,
                          deleteEvent, apply, cancelDraft, stepField, editField, rate };
enum class ScoreField { duration, time, kind, body, positionX, positionY, velocityX, velocityY,
                        mass, deltaX, deltaY, reference, ink, width, brightness, opacity,
                        showBody, showTrail, customRgb, palette };
struct ScoreHit {
    ScoreControl control=ScoreControl::none;
    int index=0, value=0;
    ScoreField field=ScoreField::time;
    Tick tick=0;
};
struct ScoreHud {
    const Score& score;
    const ScorePlayer& player;
    int selected=-1;
    std::size_t first=0;
    const ScoreEvent* draft=nullptr;
    bool playing=false;
    std::optional<ScoreField> inputField;
    std::string_view input;
    const char* message="";
    double rate=1;
};
inline constexpr std::size_t scoreEventsPerPage=6;
ScoreHit scoreHit(Vector2 p,const ScoreHud& hud);
bool scoreOccludes(Vector2 p);
void drawScoreHud(const ScoreHud& hud);
void drawScoreIds(const ScorePlayer& player,const View& view);

enum class PrintControl { none, width, height, current, hd, uhd, toggleHeads, save, cancel };
struct PrintHud {
    int width,height;
    bool heads;
    int focus; // 0 none, 1 width, 2 height
    std::string_view input;
    const char* message;
    int palette;
};
PrintControl printHit(Vector2 p);
void drawPrintHud(const PrintHud& hud);

struct ChallengeHud {
    std::size_t index;
    ChallengeStatus status;
    double progress, speed;
    bool paused, help, longer;
    int palette;
    const char* progressText;
    const char* message;
};
Action challengeHudHit(Vector2 p);
bool challengeHudOccludes(Vector2 p,bool help);
void drawChallengeHud(const ChallengeHud& hud);
void drawChallengeMarks(const World& world,const View& view,const Challenge& challenge,
                        std::size_t collected,bool ready,int palette);
int catalogHit(Vector2 p,bool inChallenge); // -1 outside, -2 close, -3 leave
void drawCatalog(int focus,std::span<const bool> completed,bool inChallenge,int palette);
enum class ArchiveAction { none, save, load, exportImage, sound, close, previousPage, nextPage };
struct ArchiveHud {
    std::span<const std::string> names;
    int selected, first;
    const char* name;
    const char* location;
    const char* message;
    bool sound;
    int palette;
};
ArchiveAction archiveHit(Vector2 p);
int archiveRowHit(Vector2 p); // index within the visible page, or -1
void drawArchive(const ArchiveHud& hud);


} // namespace gg
