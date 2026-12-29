#pragma once

#include "garden.hpp"
#include <cstdint>

namespace gg {
using BodyId=std::uint32_t;
using Tick=std::uint32_t;
inline constexpr Tick maxScoreTicks=240u*240u;
inline constexpr std::size_t maxScoreEvents=256;

enum class EventKind {create,mass,impulse,remove,recordStart,recordStop,frame,style,freeze,palette};
// An event takes effect after the completed integration tick named here;
// tick zero applies before the first integration step. "order" breaks ties.
struct ScoreEvent {
    Tick tick{};
    std::uint32_t order{};
    EventKind kind{};
    BodyId body{};
    Body initial{};
    double mass=1;
    Vec delta{};
    Reference reference=Reference::inertial;
    unsigned ink=1;
    BodyStyle style{};
    int palette=0;
    friend bool operator==(const ScoreEvent&,const ScoreEvent&)=default;
};
struct Score {
    World initial;
    int palette=0;
    Tick duration=60u*240u;
    std::vector<ScoreEvent> events;
};
void sortEvents(Score& score);
// Zero means that the counter is exhausted. Dangling target references also
// reserve their IDs, so creating a replacement cannot retarget earlier events.
[[nodiscard]] BodyId nextBodyId(const Score& score);
[[nodiscard]] std::uint32_t nextEventOrder(const Score& score);
[[nodiscard]] bool validScore(const Score& score);

enum class EventResult {pending,applied,missingBody,limitReached,invalidState,noInk,invalidOperation};
[[nodiscard]] const char* eventResultText(EventResult result);

class ScorePlayer {
    Score score_;
    World world_;
    std::vector<BodyId> ids_;
    FrozenLayers layers_;
    std::optional<FrozenLayer> stoppedInk_;
    std::vector<EventResult> results_;
    Tick tick_{};
    std::size_t nextEvent_{};
    int palette_{};
    bool recording_=true,started_=false,failed_=false;

    [[nodiscard]] std::optional<std::size_t> indexOf(BodyId id) const;
    EventResult apply(const ScoreEvent& event);
    void applyDueEvents();
public:
    // Replay owns its schedule; editing the source Score can't change an
    // in-progress take. Each reset starts from the same clean drawing.
    bool reset(const Score& score);
    bool advance(Tick ticks);
    bool seek(const Score& score,Tick tick);
    [[nodiscard]] const World& world() const { return world_; }
    [[nodiscard]] std::span<const BodyId> ids() const { return ids_; }
    [[nodiscard]] Tick tick() const { return tick_; }
    [[nodiscard]] const FrozenLayers& layers() const { return layers_; }
    [[nodiscard]] const std::optional<FrozenLayer>& stoppedInk() const { return stoppedInk_; }
    [[nodiscard]] bool recording() const { return recording_; }
    [[nodiscard]] int palette() const { return palette_; }
    [[nodiscard]] bool finished() const { return started_ && tick_==score_.duration; }
    [[nodiscard]] bool failed() const { return failed_; }
    // Same order as the canonical (tick, order) schedule, including pending.
    [[nodiscard]] std::span<const EventResult> eventResults() const { return results_; }
};
} // namespace gg
