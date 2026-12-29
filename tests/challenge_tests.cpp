#include "challenges.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {
using namespace gg;
// Cartesian initial velocities, in game units. These are physical solutions,
// not target values compared by the evaluator. Hints show rounded speeds.
constexpr std::array<Vec,6> solutions{{{0,7},{0,5},{0,8.8},{0,-3.8},{0,9},{0,-7.95}}};
void require(bool ok,std::string_view why) {
    if(!ok){std::cerr<<"FAILED: "<<why<<'\n';std::exit(1);}
}
World launch(std::size_t i,Vec v) {
    auto w=challengeWorld(i);
    const auto body=challenges[i].editable.front();
    require(body>=0 && static_cast<std::size_t>(body)<w.bodies().size(),"editable body valid");
    auto b=w.bodies()[body]; b.velocity=v;
    require(w.edit(body,b),"edit allowed launch velocity");
    return w;
}
unsigned run(std::size_t i,World& w,ChallengeTracker& t,bool switchFrame=false) {
    require(t.status()==ChallengeStatus::ready,"ready before start");
    require(t.progress()==0,"ready progress zero");
    t.start(w);
    require(t.status()==ChallengeStatus::running,"start accepts valid launch");
    unsigned ticks=0;
    std::size_t previousGate=0;
    while(t.status()==ChallengeStatus::running) {
        require(++ticks<=std::ceil(challenges[i].duration/dt)+1,"challenge has finite time limit");
        require(w.step(),"physical integration stays finite");
        if(switchFrame && ticks==240) {w.setReference(Reference::inertial); w.clearTraces();}
        t.update(w);
        require(t.progress()>=0 && t.progress()<=1,"bounded progress");
        require(t.gateIndex()>=previousGate && t.gateIndex()<=previousGate+1,"ordered gates counted once");
        previousGate=t.gateIndex();
    }
    require(!t.progressText().empty(),"terminal state has explanatory text");
    const auto terminal=t.status();
    t.update(w);
    require(t.status()==terminal,"terminal state remains terminal");
    return ticks;
}
void authoredPlates() {
    for(std::size_t i=0;i<challenges.size();++i) {
        auto w=launch(i,solutions[i]); ChallengeTracker t(i);
        const auto ticks=run(i,w,t);
        require(t.status()==ChallengeStatus::success && t.progress()==1,"authored solution succeeds");
        if(i==3) require(t.gateIndex()==challenges[i].gates.size(),"all three comet gates reached in order");
        std::cout<<challenges[i].title<<": launch ("<<solutions[i].x<<','<<solutions[i].y<<"), completed after "<<ticks*dt<<" s\n";
        auto same=launch(i,solutions[i]); ChallengeTracker shifted(i);
        require(run(i,same,shifted,true)==ticks && shifted.status()==ChallengeStatus::success,
                "visual frame and trace clearing cannot change result");
        auto perturbed=launch(i,solutions[i]+Vec{0.25,0}); ChallengeTracker tolerant(i);
        run(i,perturbed,tolerant);
        require(tolerant.status()==ChallengeStatus::success,"small angular aiming error tolerated");
        auto still=launch(i,{}); ChallengeTracker bad(i); run(i,still,bad);
        require(bad.status()==ChallengeStatus::failure,"zero velocity cannot solve the objective");
        auto escaping=launch(i,{45,0}); ChallengeTracker escape(i);run(i,escaping,escape);
        require(escape.status()==ChallengeStatus::failure,"escaping velocity fails");
    }
}
void stateChecks() {
    auto w=challengeWorld(0); ChallengeTracker t(0);
    w.remove(1); t.start(w); require(t.status()==ChallengeStatus::failure,"reject missing challenge body");
    w=challengeWorld(0); auto star=w.bodies()[0];star.mass+=1; w.edit(0,star);t.start(w);
    require(t.status()==ChallengeStatus::failure,"reject altered fixed mass");
    w=challengeWorld(0); star=w.bodies()[0];star.velocity={0,1};w.edit(0,star);t.start(w);
    require(t.status()==ChallengeStatus::failure,"reject changed fixed star velocity");
    w=challengeWorld(0);auto b=w.bodies()[1]; b.position=b.position+Vec{1,0};w.edit(1,b);t.start(w);
    require(t.status()==ChallengeStatus::failure,"reject moving editable body before launch");
    w=launch(0,solutions[0]);t.start(w);require(t.status()==ChallengeStatus::running,"start retries and resets a failed tracker");
    t.fail();require(t.status()==ChallengeStatus::failure,"explicit numerical failure terminates run");
    ChallengeTracker invalid(challenges.size()); invalid.start(w);
    require(invalid.status()==ChallengeStatus::failure && invalid.progress()==0,"invalid challenge index fails safely");
}
void alignmentAndGateChecks() {
    auto w=launch(4,solutions[4]);ChallengeTracker t(4);t.start(w);
    unsigned sinceFirst=0;bool first=false;
    for(unsigned tick=0;t.status()==ChallengeStatus::running;++tick) {
        require(tick<56/dt+1 && w.step(),"bounded alignment simulation");t.update(w);
        if(t.progress()==0.5) {
            if(!first) {
                const auto a=w.bodies()[1].position-w.bodies()[0].position;
                const auto b=w.bodies()[2].position-w.bodies()[0].position;
                require(dot(a,b)>0,"alignment is same-ray, not opposition");
            }
            first=true;++sinceFirst;
        }
        if(sinceFirst>0 && sinceFirst<=240) require(t.status()!=ChallengeStatus::success,"adjacent aligned ticks cannot count as new event");
    }
    require(sinceFirst>240 && t.status()==ChallengeStatus::success,"second separate alignment observed");
    auto reverse=launch(3,{0,3.8});ChallengeTracker wrongOrder(3);run(3,reverse,wrongOrder);
    require(wrongOrder.status()==ChallengeStatus::failure,"reversing the ordered comet passage cannot solve it");
}
}
int main() {
    authoredPlates();stateChecks();alignmentAndGateChecks();
    std::cout<<"passed: six authored solutions, near-angle launches, bad launches, objective bounds, retry, alignment hysteresis, gate order and frame independence\n";
}
