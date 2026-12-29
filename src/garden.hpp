#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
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

struct Body {
    Vec position, velocity;
    double mass;
    unsigned ink;
    friend constexpr bool operator==(Body, Body) = default;
};

inline constexpr double gravity=6.0, softening=0.65, dt=1.0/240.0;
inline constexpr double minMass=0.05, maxMass=512.0;
inline constexpr std::size_t maxBodies=24, trailCapacity=960;

class Trail {
    std::vector<Vec> samples_;
    std::size_t first_{};
public:
    void append(Vec p);
    void clear() { samples_.clear(); first_=0; }
    [[nodiscard]] std::size_t size() const { return samples_.size(); }
    [[nodiscard]] Vec operator[](std::size_t i) const {
        return samples_[(first_+i)%trailCapacity];
    }
};

class World {
    std::vector<Body> bodies_;
    std::vector<Trail> trails_;
    unsigned phase_{};
public:
    [[nodiscard]] std::span<const Body> bodies() const { return bodies_; }
    [[nodiscard]] const Trail& trail(std::size_t i) const { return trails_.at(i); }
    bool add(Body b);
    bool edit(std::size_t i, Body b);
    void remove(std::size_t i);
    void clear();
    // Atomic on failure. Softened point masses pass through; no merge or bounce.
    bool step();
    [[nodiscard]] double energy() const;
};

class Clock {
    double remainder_{};
public:
    // Cap lag: do not try to simulate minutes of time after window suspension.
    int consume(double frameSeconds, double speed);
    void reset() { remainder_=0; }
};

inline constexpr std::array<const char*,3> titles{"Corolla", "Doublet", "Figure eight"};
World specimen(int index); // Includes a physically integrated lead-in for the first frame.
} // namespace gg
