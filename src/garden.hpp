#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace gg {
struct Vec {
    double x{}, y{};
    friend constexpr Vec operator+(Vec a, Vec b) { return {a.x+b.x,a.y+b.y}; }
    friend constexpr Vec operator-(Vec a, Vec b) { return {a.x-b.x,a.y-b.y}; }
    friend constexpr Vec operator*(Vec a, double s) { return {a.x*s,a.y*s}; }
    friend constexpr double dot(Vec a, Vec b) { return a.x*b.x+a.y*b.y; }
    friend constexpr bool operator==(Vec, Vec) = default;
};

inline constexpr unsigned inkCount=6;
inline constexpr unsigned paletteRgb(unsigned ink,int palette) {
    constexpr std::array<std::array<unsigned,inkCount>,4> inks{{
        {{0xffd89d,0xa1ecd4,0xb6b4fb,0xa0d0fa,0xf9adbb,0xedc89b}},
        {{0xffdca3,0xe9ae78,0xf07470,0xba937f,0xf7bbaa,0xe9d3ac}},
        {{0xcfeffa,0x81dcdf,0x96a3f8,0x81b9eb,0xa2e0b8,0xc5d3e1}},
        {{0xfff9e6,0xd0e0d5,0xded4f4,0xb7d1e0,0xeccac7,0xe0d8b6}}
    }};
    return inks[static_cast<std::size_t>(std::clamp(palette,0,3))][ink%inkCount];
}

struct BodyStyle {
    static constexpr double minWidth=.5, maxWidth=3, minBrightness=.25, maxBrightness=2;
    static constexpr unsigned maxRgb=0xffffff;
    // Without an override the body's ink follows the active palette.
    std::optional<unsigned> customRgb{};
    double width=1, brightness=1, opacity=1;
    bool showBody=true, showTrail=true;

    [[nodiscard]] constexpr bool valid() const {
        return (!customRgb || *customRgb<=maxRgb)
            && width>=minWidth && width<=maxWidth
            && brightness>=minBrightness && brightness<=maxBrightness
            && opacity>=0 && opacity<=1;
    }
    friend constexpr bool operator==(BodyStyle, BodyStyle) = default;
};

struct Body {
    Vec position, velocity;
    double mass;
    unsigned ink;
    BodyStyle style{};
    friend constexpr bool operator==(Body, Body) = default;
};

inline constexpr double gravity=6.0, softening=0.65, dt=1.0/240.0;
inline constexpr double minMass=0.05, maxMass=512.0;
inline constexpr std::size_t maxBodies=24, trailCapacity=960, longTrailCapacity=5760;
inline constexpr int predictionSteps=960, predictionStride=16;

enum class Reference { inertial, barycentric, following };

class Trail {
    std::vector<Vec> samples_;
    std::size_t first_{}, capacity_=trailCapacity;
public:
    explicit Trail(bool longer=false): capacity_(longer?longTrailCapacity:trailCapacity) {}
    void append(Vec p);
    void setExposure(bool longer);
    void clear() { samples_.clear(); first_=0; }
    [[nodiscard]] std::size_t size() const { return samples_.size(); }
    [[nodiscard]] std::size_t capacity() const { return capacity_; }
    [[nodiscard]] Vec operator[](std::size_t i) const {
        return samples_[(first_+i)%capacity_];
    }
};

class World {
    std::vector<Body> bodies_;
    std::vector<Trail> trails_;
    unsigned phase_{};
    Reference reference_=Reference::inertial;
    std::optional<std::size_t> followed_;
    bool longExposure_{};
public:
    [[nodiscard]] std::span<const Body> bodies() const { return bodies_; }
    [[nodiscard]] const Trail& trail(std::size_t i) const { return trails_.at(i); }
    [[nodiscard]] Reference reference() const { return reference_; }
    [[nodiscard]] std::optional<std::size_t> followed() const { return followed_; }
    [[nodiscard]] bool longExposure() const { return longExposure_; }
    [[nodiscard]] Vec origin() const;
    [[nodiscard]] Vec relative(Vec world) const { return world-origin(); }
    bool setReference(Reference reference, std::size_t body=0);
    void setExposure(bool longer);
    void clearTraces();
    [[nodiscard]] unsigned phase() const { return phase_; }
    // Restore exact chronological histories after establishing the body set,
    // reference and exposure. All validation happens before committing.
    bool restoreTrails(unsigned phase, std::vector<Trail> trails);
    // Hypothetical initial conditions, integrated without copying the live trails.
    [[nodiscard]] std::vector<Vec> predict(Body b, std::optional<std::size_t> replace=std::nullopt) const;
    bool add(Body b);
    bool edit(std::size_t i, Body b);
    // Presentation only; hidden trails continue to collect the same samples.
    bool restyle(std::size_t i, unsigned ink, BodyStyle style);
    void remove(std::size_t i);
    void clear();
    // Atomic on failure. Softened point masses pass through; no merge or bounce.
    bool step(bool record=true);
    [[nodiscard]] double energy() const;
};

// A plate of ink in drawing coordinates; no body IDs or simulation state.
// Samples preserve chronological order and include the final live endpoint.
struct FrozenTrace {
    std::vector<Vec> samples;
    unsigned rgb{};
    double width=1,brightness=1,opacity=1;
    friend bool operator==(const FrozenTrace&,const FrozenTrace&)=default;
};
struct FrozenLayer {
    std::vector<FrozenTrace> traces;
    bool longExposure=false;
    Reference reference=Reference::inertial;
    bool visible=true;
    double opacity=1;
    friend bool operator==(const FrozenLayer&,const FrozenLayer&)=default;
};
using FrozenLayers=std::vector<FrozenLayer>;
inline constexpr std::size_t maxFrozenLayers=4;
[[nodiscard]] bool validLayer(const FrozenLayer& layer);
[[nodiscard]] bool hasLayerInk(const World& world);
[[nodiscard]] std::optional<FrozenLayer> captureLayer(const World& world,int palette);

class Clock {
    double remainder_{};
public:
    // Cap lag: do not try to simulate minutes of time after window suspension.
    int consume(double frameSeconds, double speed);
    void reset() { remainder_=0; }
};

inline constexpr std::array<const char*,5> titles{"Corolla", "Doublet", "Figure eight", "Saturnalia", "Epicycle"};
World specimen(int index); // Includes a physically integrated lead-in for the first frame.
} // namespace gg
