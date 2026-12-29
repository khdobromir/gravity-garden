#include "score.hpp"

#include <limits>

namespace gg {
namespace {
// Bound score input the same way as other local archive coordinates.
constexpr double coordinateLimit=1e12;
bool validVector(Vec v) {
    return std::abs(v.x)<=coordinateLimit && std::abs(v.y)<=coordinateLimit;
}
bool validMass(double mass) { return mass>=minMass && mass<=maxMass; }
bool validBody(const Body& body) {
    return validVector(body.position) && validVector(body.velocity) && validMass(body.mass)
        && body.ink<inkCount && body.style.valid();
}
bool validReference(Reference r) {
    return r==Reference::inertial || r==Reference::barycentric || r==Reference::following;
}
bool validPalette(int p) { return p>=0 && p<4; }
bool namesBody(const ScoreEvent& event) {
    switch(event.kind) {
        case EventKind::create:
        case EventKind::mass:
        case EventKind::impulse:
        case EventKind::remove:
        case EventKind::style: return true;
        case EventKind::frame: return event.reference==Reference::following;
        default: return false;
    }
}
}
void sortEvents(Score& score) {
    std::ranges::sort(score.events,[](const auto& a,const auto& b){
        return a.tick<b.tick || (a.tick==b.tick && a.order<b.order);
    });
}
BodyId nextBodyId(const Score& score) {
    auto largest=static_cast<BodyId>(score.initial.bodies().size());
    for(const auto& event:score.events) if(namesBody(event)) largest=std::max(largest,event.body);
    return largest==std::numeric_limits<BodyId>::max()?0:largest+1;
}
std::uint32_t nextEventOrder(const Score& score) {
    std::uint32_t largest=0;
    for(const auto& event:score.events) largest=std::max(largest,event.order);
    return largest==std::numeric_limits<std::uint32_t>::max()?0:largest+1;
}
bool validScore(const Score& score) {
    const auto bodies=score.initial.bodies();
    const auto reference=score.initial.reference();
    if(score.duration==0 || score.duration>maxScoreTicks || score.events.size()>maxScoreEvents
       || !validPalette(score.palette) || bodies.size()>maxBodies || !validReference(reference)
       || !std::ranges::all_of(bodies,validBody)) return false;
    const auto followed=score.initial.followed();
    if(reference==Reference::following?(!followed || *followed>=bodies.size()):followed.has_value()) return false;
    // Creation IDs are unique across the whole score (even if a creation
    // occurs at cap or its body is removed). Targets may refer to a time at
    // which the body is not present; their deterministic runtime result is a skip.
    std::vector<std::uint32_t> orders;
    std::vector<BodyId> creations;
    orders.reserve(score.events.size());creations.reserve(score.events.size());
    for(const auto& e:score.events) {
        if(e.tick>score.duration) return false;
        orders.push_back(e.order);
        switch(e.kind) {
            case EventKind::create:
                if(e.body<=bodies.size() || !validBody(e.initial)) return false;
                creations.push_back(e.body);
                break;
            case EventKind::mass:
                if(!e.body || !validMass(e.mass)) return false;
                break;
            case EventKind::impulse:
                if(!e.body || !validVector(e.delta)) return false;
                break;
            case EventKind::remove:
                if(!e.body) return false;
                break;
            case EventKind::style:
                if(!e.body || e.ink>=inkCount || !e.style.valid()) return false;
                break;
            case EventKind::frame:
                if(!validReference(e.reference) || (e.reference==Reference::following && !e.body)) return false;
                break;
            case EventKind::palette:
                if(!validPalette(e.palette)) return false;
                break;
            case EventKind::recordStart:
            case EventKind::recordStop:
            case EventKind::freeze:
                break;
            default:
                return false;
        }
    }
    std::ranges::sort(orders);
    std::ranges::sort(creations);
    return std::ranges::adjacent_find(orders)==orders.end() && std::ranges::adjacent_find(creations)==creations.end();
}

const char* eventResultText(EventResult result) {
    switch(result) {
        case EventResult::pending: return "Pending";
        case EventResult::applied: return "Applied";
        case EventResult::missingBody: return "Skipped: body absent";
        case EventResult::limitReached: return "Skipped: limit reached";
        case EventResult::invalidState: return "Skipped: already in state";
        case EventResult::noInk: return "Skipped: no visible ink";
        case EventResult::invalidOperation: return "Skipped: invalid operation";
    }
    return "Unknown event result";
}

std::optional<std::size_t> ScorePlayer::indexOf(BodyId id) const {
    const auto found=std::ranges::find(ids_,id);
    if(found==ids_.end()) return std::nullopt;
    return static_cast<std::size_t>(found-ids_.begin());
}
EventResult ScorePlayer::apply(const ScoreEvent& e) {
    using enum EventKind;
    using enum EventResult;
    switch(e.kind) {
        case create:
            if(ids_.size()==maxBodies) return limitReached;
            if(!world_.add(e.initial)) return invalidOperation;
            ids_.push_back(e.body);
            return applied;
        case mass:
        case impulse:
        case remove:
        case style: {
            const auto idx=indexOf(e.body);
            if(!idx) return missingBody;
            if(e.kind==remove) {
                world_.remove(*idx);
                ids_.erase(ids_.begin()+static_cast<std::ptrdiff_t>(*idx));
                return applied;
            }
            if(e.kind==style) return world_.restyle(*idx,e.ink,e.style)?applied:invalidOperation;
            auto body=world_.bodies()[*idx];
            if(e.kind==mass) body.mass=e.mass;
            else body.velocity=body.velocity+e.delta;
            return world_.edit(*idx,body)?applied:invalidOperation;
        }
        case frame: {
            if(e.reference==Reference::following) {
                const auto idx=indexOf(e.body);
                if(!idx) return missingBody;
                if(world_.reference()==e.reference && world_.followed()==idx) return invalidState;
                return world_.setReference(e.reference,*idx)?applied:invalidOperation;
            }
            if(world_.reference()==e.reference) return invalidState;
            return world_.setReference(e.reference)?applied:invalidOperation;
        }
        case palette:
            palette_=e.palette;
            return applied;
        case recordStop:
            if(!recording_) return invalidState;
            stoppedInk_=captureLayer(world_,palette_);
            world_.clearTraces();
            recording_=false;
            return applied;
        case recordStart:
            if(recording_) return invalidState;
            stoppedInk_.reset();
            world_.clearTraces();
            recording_=true;
            return applied;
        case freeze:
            if(layers_.size()==maxFrozenLayers) return limitReached;
            if(recording_) {
                auto frozen=captureLayer(world_,palette_);
                if(!frozen) return noInk;
                layers_.push_back(std::move(*frozen));
                world_.clearTraces();
            } else {
                if(!stoppedInk_) return noInk;
                layers_.push_back(std::move(*stoppedInk_));
                stoppedInk_.reset();
            }
            return applied;
    }
    return invalidOperation;
}
void ScorePlayer::applyDueEvents() {
    while(nextEvent_<score_.events.size() && score_.events[nextEvent_].tick==tick_) {
        results_[nextEvent_]=apply(score_.events[nextEvent_]);
        ++nextEvent_;
    }
}
bool ScorePlayer::reset(const Score& score) {
    if(!validScore(score)) return false;
    score_=score;
    score_.initial.clearTraces();
    sortEvents(score_);
    world_=score_.initial;
    ids_.clear();ids_.reserve(maxBodies);
    for(std::size_t i=0;i<world_.bodies().size();++i) ids_.push_back(static_cast<BodyId>(i+1));
    layers_.clear();layers_.reserve(maxFrozenLayers);stoppedInk_.reset();
    results_.assign(score_.events.size(),EventResult::pending);
    tick_=0;nextEvent_=0;palette_=score_.palette;
    recording_=true;started_=true;failed_=false;
    applyDueEvents();
    return true;
}
bool ScorePlayer::advance(Tick ticks) {
    if(!started_ || failed_) return false;
    const auto remaining=std::min(ticks,score_.duration-tick_);
    for(Tick i=0;i<remaining;++i) {
        if(!world_.step(recording_)) {failed_=true;return false;}
        ++tick_;
        applyDueEvents();
    }
    return true;
}
bool ScorePlayer::seek(const Score& score,Tick tick) {
    return reset(score) && advance(tick);
}
} // namespace gg
