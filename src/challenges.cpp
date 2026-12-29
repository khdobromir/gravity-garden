#include "challenges.hpp"
#include <cstdio>
#include <numbers>

namespace gg {
namespace {
constexpr double tau=2*std::numbers::pi;
constexpr std::array<Gate,3> cometGates{{{{-20,-13},3.5},{{-1,-13},3.5},{{8,0},3.5}}};
constexpr double probeMass=0.05;
double norm(Vec v) { return std::hypot(v.x,v.y); }
constexpr double cross(Vec a,Vec b) { return a.x*b.y-a.y*b.x; }
double angleBetween(Vec a,Vec b) { return std::atan2(cross(a,b),dot(a,b)); }
double circular(double mass,double radius) {
    return std::sqrt(gravity*mass*radius*radius/std::pow(radius*radius+softening*softening,1.5));
}
Vec primaryOrigin(std::span<const Body> bodies,std::size_t index) {
    if(index!=1) return bodies.front().position;
    const double m0=bodies[0].mass,m1=bodies[1].mass;
    return (bodies[0].position*m0+bodies[1].position*m1)*(1/(m0+m1));
}
std::array<Vec,2> vectors(std::span<const Body> bodies,std::size_t index) {
    const Vec origin=primaryOrigin(bodies,index);
    if(index==1) return {bodies[2].position-origin,Vec{}};
    return {bodies[1].position-origin,bodies.size()>2?bodies[2].position-origin:Vec{}};
}
bool finite(Vec p) { return std::isfinite(p.x)&&std::isfinite(p.y); }
bool inside(double x,double low,double high) { return x>=low && x<=high; }
bool touches(Vec a,Vec b,Gate gate) {
    const Vec d=b-a;
    const double d2=dot(d,d);
    const double t=d2>0?std::clamp(dot(gate.center-a,d)/d2,0.0,1.0):0.0;
    return norm(a+d*t-gate.center)<=gate.radius;
}
}
const std::array<Challenge,6> challenges{{
    {"First orbit","Make one full orbit at a distance of 11.5 to 21.","Launch upward, speed about 7; aim sideways, not at the star.",{1,-1},{},18,Reference::following,0},
    {"Double crown","Make one full orbit around both stars, radius 20 to 39.","Launch upward, speed about 5; stay well outside both stars.",{2,-1},{},46,Reference::barycentric,0},
    {"Resonance","Give the inner planet twice the outer orbit frequency.","Inner planet: launch upward, speed about 8.8.",{1,-1},{},30,Reference::following,0},
    {"Comet passage","Pass through all three luminous gates in order.","From the left, launch downward, speed about 3.8.",{1,-1},cometGates,18,Reference::following,0},
    {"Syzygy","Create two separate same-ray planetary alignments.","Inner planet: launch upward, speed about 9; catch the outer one.",{1,-1},{},56,Reference::following,0},
    {"Rosette","Close a three-lobed relative path around the moving guide.","Inner planet: launch downward at about 7.95; opposite the guide.",{1,-1},{},32,Reference::following,2}
}};
World challengeWorld(std::size_t index) {
    World w;
    auto star=[&](double mass) { w.add({{},{},mass,0}); };
    auto editable=[&](Vec p,unsigned ink=1){ w.add({p,{},probeMass,ink}); };
    if(index==0) {
        star(128); editable({16,0});
    } else if(index==1) {
        constexpr double m=55,sep=12;
        const double v=std::sqrt(gravity*m*sep*sep/(2*std::pow(sep*sep+softening*softening,1.5)));
        w.add({{-sep/2,0},{0,-v},m,0});w.add({{sep/2,0},{0,v},m,2});editable({28,0});
    } else if(index==2) {
        constexpr double mass=180,r=14;
        const double outer=r*std::pow(2.0,2.0/3.0);
        star(mass);editable({r,0});
        w.add({{outer,0},{0,circular(mass,outer)},probeMass,3});
    } else if(index==3) {
        star(160);editable({-29,0});
    } else if(index==4) {
        constexpr double mass=180;
        star(mass);editable({13,0});
        w.add({{0,24},{-circular(mass,24),0},probeMass,3});
    } else if(index==5) {
        constexpr double mass=160,outer=24;
        const double inner=outer/std::pow(2.0,2.0/3.0);
        star(mass);editable({inner,0});
        w.add({{outer,0},{0,circular(mass,outer)},probeMass,3});
    }
    if(index<challenges.size()) {
        w.setReference(challenges[index].reference,challenges[index].followed);
    }
    return w;
}
void ChallengeTracker::start(const World& world) {
    // Reset progress, including a retry of the same tracker.
    *this=ChallengeTracker(index_);
    if(index_>=challenges.size()) { fail(); return; }
    const auto expected=challengeWorld(index_);
    const auto bodies=world.bodies();
    if(bodies.size()!=expected.bodies().size()) {fail();return;}
    for(std::size_t i=0;i<bodies.size();++i) {
        auto a=bodies[i]; const auto b=expected.bodies()[i];
        const bool editable=std::ranges::find(challenges[index_].editable,static_cast<int>(i))!=challenges[index_].editable.end();
        if(!finite(a.velocity)) {fail();return;}
        if(editable) a.velocity=b.velocity;
        if(a!=b) {fail();return;}
    }
    previousVectors_=vectors(bodies,index_);
    initialRelative_=previousVectors_[0]-previousVectors_[1];
    status_=ChallengeStatus::running;
}
void ChallengeTracker::fail() {
    if(status_!=ChallengeStatus::success) {
        status_=ChallengeStatus::failure;
        failure_="Invalid state - retry";
    }
}
void ChallengeTracker::update(const World& world) {
    if(status_!=ChallengeStatus::running) return;
    const auto bodies=world.bodies();
    constexpr std::array<std::size_t,6> counts{2,3,3,2,3,3};
    if(bodies.size()!=counts[index_]) {fail();return;}
    ++ticks_;
    const auto current=vectors(bodies,index_);
    if(!finite(current[0]) || !finite(current[1])) {fail();return;}
    for(std::size_t j=0;j<2;++j) angles_[j]+=angleBetween(previousVectors_[j],current[j]);
    const double r0=norm(current[0]),r1=norm(current[1]);
    auto reject=[&](const char* reason){status_=ChallengeStatus::failure;failure_=reason;};
    auto accept=[&]{status_=ChallengeStatus::success;};
    switch(index_) {
        case 0:
            if(!inside(r0,11.5,21)) reject("Left orbit annulus");
            else if(std::abs(angles_[0])>=tau) accept();
            break;
        case 1:
            if(!inside(r0,20,39)) reject("Left circumbinary annulus");
            else if(std::abs(angles_[0])>=tau) accept();
            break;
        case 2:
            if(!inside(r0,10,19) || !inside(r1,19,26)) reject("Orbits lost their spacing");
            else {
                // Measure completed revolutions, rather than a snapshot of an
                // instantaneous angular velocity on a possibly eccentric orbit.
                if(!outerFirstTurn_ && angles_[1]>=tau) outerFirstTurn_=ticks_;
                if(!innerTwoTurns_ && angles_[0]>=2*tau) innerTwoTurns_=ticks_;
                if(outerFirstTurn_ && innerTwoTurns_ && inside(2.0*outerFirstTurn_/innerTwoTurns_,1.90,2.10)) accept();
            }
            break;
        case 3:
            if(!inside(r0,4,42)) reject("Comet left the passage");
            else {
                const auto gate=challenges[index_].gates[gatesVisited_];
                if(touches(previousVectors_[0],current[0],gate) && ++gatesVisited_==challenges[index_].gates.size()) accept();
            }
            break;
        case 4: {
            if(!inside(r0,9,18) || !inside(r1,20,28)) {reject("Orbits lost their spacing");break;}
            // Same ray, not merely the same line. Hysteresis enforces a genuine
            // departure between alignments: never count repeated frames as events.
            const double cosine=dot(current[0],current[1])/(r0*r1);
            if(cosine<std::cos(0.35)) alignmentLatched_=false;
            if(!alignmentLatched_ && cosine>=std::cos(0.055)) {
                alignmentLatched_=true;
                if(++events_==2) accept();
            }
            break;
        }
        case 5: {
            if(!inside(r0,12,19) || !inside(r1,21,28)) {reject("Pattern left its orbital bands");break;}
            // Opposite angular directions create a three-lobed curve at 2:1.
            // Require one outer turn, nearly two opposite inner turns, and actual
            // closure in the guide's moving (non-rotating) reference frame.
            if(angles_[1]>=0.97*tau && inside(-angles_[0]/angles_[1],1.90,2.10)
                && norm(current[0]-current[1]-initialRelative_)<=4.2) accept();
            break;
        }
    }
    previousVectors_=current;
    if(status_==ChallengeStatus::running && ticks_*dt>=challenges[index_].duration) reject("Time expired - retry");
}
double ChallengeTracker::progress() const {
    if(status_==ChallengeStatus::success) return 1;
    if(status_==ChallengeStatus::ready || index_>=challenges.size()) return 0;
    double p=0;
    switch(index_) {
        case 0:case 1:p=std::abs(angles_[0])/tau;break;
        case 2:case 5:p=angles_[1]/tau;break;
        case 3:p=static_cast<double>(gatesVisited_)/challenges[index_].gates.size();break;
        case 4:p=events_/2.0;break;
    }
    return std::clamp(p,0.0,0.99);
}
std::string ChallengeTracker::progressText() const {
    if(status_==ChallengeStatus::ready) return "Set launch velocity, then start";
    if(status_==ChallengeStatus::success) return "Constellation complete";
    if(status_==ChallengeStatus::failure) return failure_;
    char text[100];
    const int left=std::max(0,static_cast<int>(std::ceil(challenges[index_].duration-ticks_*dt)));
    switch(index_) {
        case 0:case 1:std::snprintf(text,sizeof text,"Orbit %.2f / 1   |   %ds",std::abs(angles_[0])/tau,left);break;
        case 2:std::snprintf(text,sizeof text,"Turns %.2f / %.2f   |   %ds",angles_[0]/tau,angles_[1]/tau,left);break;
        case 3:std::snprintf(text,sizeof text,"Gates %u / 3   |   %ds",gatesVisited_,left);break;
        case 4:std::snprintf(text,sizeof text,"Alignments %u / 2   |   %ds",events_,left);break;
        case 5:std::snprintf(text,sizeof text,"Guide turn %.2f / 1   |   %ds",angles_[1]/tau,left);break;
        default:text[0]='\0';break;
    }
    return text;
}
} // namespace gg
