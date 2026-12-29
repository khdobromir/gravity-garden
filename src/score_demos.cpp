#include "score_demos.hpp"
#include <numbers>

namespace gg {
const std::array<ScoreDemo,scoreDemoCount> scoreDemos{{
    {"Rose Window", "One orbit becomes two five-petal flowers.", "Move the first freeze to 10s for an open gold arc."},
    {"Binary Letterpress", "A late comet writes around two copper rings.", "Move the 40s impulse earlier to bend the last stroke."},
    {"Silk Loom", "A drifting figure eight stitches an openwork ribbon.", "Move Record Start later to leave a wider gap."}
}};

namespace {
constexpr Tick second=240;
ScoreEvent& mark(Score& s, unsigned seconds, EventKind kind, BodyId target=0) {
    auto& e=s.events.emplace_back();
    e.tick=seconds*second;
    e.order=static_cast<std::uint32_t>(s.events.size());
    e.kind=kind;
    e.body=target;
    return e;
}
// Angular frequency of a circular orbit in the same softened field as World.
double omega(double mass,double radius) {
    return std::sqrt(gravity*mass/std::pow(radius*radius+softening*softening,1.5));
}

Score roseWindow() {
    Score s; s.duration=45*second;
    constexpr double radius=23.0,period=15.0;
    constexpr double angular=2*std::numbers::pi/period;
    const double mass=angular*angular*std::pow(radius*radius+softening*softening,1.5)/gravity;
    // The two guide moons counter-rotate four times for each outer orbit.
    // Relative to either moon the outer pen draws five loops; the other moon
    // starts half a turn away and interleaves a second, rotated impression.
    constexpr double ratio=4.0;
    const double guide=std::sqrt((radius*radius+softening*softening)/std::pow(ratio,4./3.)-softening*softening);
    constexpr BodyStyle noInk{.showTrail=false};
    constexpr BodyStyle hairline{.width=.8,.brightness=.90,.opacity=.72};
    constexpr BodyStyle pen{.width=1.15,.brightness=1.18,.opacity=.94};
    s.initial.setExposure(true);
    s.initial.add({{},{},mass,0,noInk});
    s.initial.add({{guide,0},{0,-ratio*angular*guide},minMass,3,noInk});
    s.initial.add({{-guide,0},{0,ratio*angular*guide},minMass,2,noInk});
    s.initial.add({{radius,0},{0,angular*radius},minMass,5,hairline});
    for(const auto [at,guideId,ink]:std::array<std::array<unsigned,3>,2>{{ {15,2,1}, {30,3,2} }}) {
        mark(s,at,EventKind::freeze);
        mark(s,at,EventKind::frame,guideId).reference=Reference::following;
        auto& recolor=mark(s,at,EventKind::style,4);
        recolor.ink=ink; recolor.style=pen;
    }
    mark(s,45,EventKind::freeze);
    return s;
}

Score binaryLetterpress() {
    Score s; s.duration=60*second; s.palette=1;
    constexpr double primary=115,companion=58,separation=13;
    const double w=omega(primary+companion,separation);
    const double left=-separation*companion/(primary+companion);
    const double right=separation+left;
    constexpr BodyStyle copper{.width=.9,.opacity=.82};
    constexpr BodyStyle comet{.width=1.35,.brightness=1.22};
    s.initial.setExposure(true);
    s.initial.add({{left,0},{0,w*left},primary,5,copper});
    s.initial.add({{right,0},{0,w*right},companion,1,copper});
    mark(s,12,EventKind::create,3).initial={{-25,5},{0,5.6},.08,4,comet};
    mark(s,25,EventKind::freeze);
    mark(s,25,EventKind::frame,2).reference=Reference::following;
    mark(s,25,EventKind::palette).palette=2;
    mark(s,40,EventKind::impulse,3).delta={.65,-.35};
    mark(s,60,EventKind::freeze);
    return s;
}

Score silkLoom() {
    Score s; s.duration=48*second; s.palette=3;
    constexpr double scale=9.9,mass=45,drift=1.19;
    const double speed=std::sqrt(gravity*mass/scale);
    // Start from the classic equal-mass figure eight. Tilt it like a pen nib
    // and translate its centre: the self-crossing motion stitches two rows of
    // loops instead of repeatedly inking the same eight in place.
    const auto turn=[](Vec q) {
        const double c=std::cos(.85),s=std::sin(.85);
        return Vec{c*q.x-s*q.y,s*q.x+c*q.y};
    };
    const Vec r=turn({.97000436*scale,-.24308753*scale});
    const Vec v=turn({.466203685*speed,.432365730*speed});
    constexpr Vec start{-24*drift,0}, carry{drift,0};
    constexpr BodyStyle silk{.width=1.16,.brightness=1.12};
    s.initial.setExposure(true);
    s.initial.add({start+r,carry+v,mass,1,silk});
    s.initial.add({start-r,carry+v,mass,2,silk});
    s.initial.add({start,carry+v*-2,mass,4,silk});
    mark(s,18,EventKind::recordStop);
    mark(s,23,EventKind::freeze);
    mark(s,26,EventKind::recordStart);
    mark(s,26,EventKind::palette).palette=0;
    mark(s,48,EventKind::freeze);
    return s;
}
}
Score demoScore(std::size_t i) {
    if(i==1) return binaryLetterpress();
    if(i==2) return silkLoom();
    return roseWindow();
}
} // namespace gg
