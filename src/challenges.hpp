#pragma once

#include "garden.hpp"
#include <string>

namespace gg {
struct Gate { Vec center; double radius; };
struct Challenge {
    const char* title;
    const char* goal;
    const char* hint;
    std::array<int,2> editable; // -1 marks an unused slot.
    std::span<const Gate> gates;
    double duration; // Time limit in simulated seconds.
    Reference reference;
    std::size_t followed;
};
extern const std::array<Challenge,6> challenges;
World challengeWorld(std::size_t index);

enum class ChallengeStatus { ready, running, success, failure };

// Evaluate the actual integrated positions at each fixed step, independently of
// camera, frame rate, playback speed, trace history or visual reference frame.
class ChallengeTracker {
    std::size_t index_{};
    ChallengeStatus status_=ChallengeStatus::ready;
    unsigned ticks_{}, events_{}, gatesVisited_{};
    bool alignmentLatched_{};
    std::array<Vec,2> previousVectors_{};
    std::array<double,2> angles_{};
    unsigned innerTwoTurns_{}, outerFirstTurn_{};
    Vec initialRelative_{};
    const char* failure_="Try a different launch";
public:
    explicit ChallengeTracker(std::size_t index=0): index_(index) {}
    void start(const World& world);
    void update(const World& world);
    void fail();
    [[nodiscard]] ChallengeStatus status() const { return status_; }
    [[nodiscard]] double progress() const;
    [[nodiscard]] std::string progressText() const;
    [[nodiscard]] std::size_t gateIndex() const { return gatesVisited_; }
};
} // namespace gg
