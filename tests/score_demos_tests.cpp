#include "score_demos.hpp"

#include <cstdlib>
#include <iostream>
#include <limits>
#include <set>
#include <string_view>

using namespace gg;
namespace {
void require(bool ok,std::string_view message) {
    if(!ok) {std::cerr<<"FAILED: "<<message<<'\n';std::exit(1);}
}
struct Bounds {
    double left=std::numeric_limits<double>::infinity(),right=-left,low=left,high=-left;
    void include(Vec v) {
        require(std::isfinite(v.x) && std::isfinite(v.y),"finite plate");
        left=std::min(left,v.x);right=std::max(right,v.x);
        low=std::min(low,v.y);high=std::max(high,v.y);
    }
};
void runStudy(std::size_t n,std::size_t expectedLayers) {
    const auto s=demoScore(n);
    require(validScore(s) && s.duration<=60*240,"valid short lesson");
    const auto& text=scoreDemos[n];
    require(*text.title && *text.description && *text.practice,"lesson has a title, premise and edit to try");
    ScorePlayer thirty,sixty,scrub;
    require(thirty.reset(s) && sixty.reset(s),"start lessons");
    for(Tick tick=0;tick<s.duration;tick+=8) {
        require(thirty.advance(8) && sixty.advance(4) && sixty.advance(4),"30/60 Hz advance");
        for(const auto& b:thirty.world().bodies())
            require(std::hypot(b.position.x,b.position.y)<50,"authored system stays on the page");
    }
    require(thirty.finished() && thirty.tick()==s.duration,"complete on the authored tick");
    require(thirty.layers().size()==expectedLayers,"all intended plates captured");
    require(std::ranges::all_of(thirty.eventResults(),[](auto r){return r==EventResult::applied;}),
            "no skipped events in an example");
    require(scrub.seek(s,s.duration),"scrub directly to finished artwork");
    for(const auto* other:{&sixty,&scrub}) {
        require(thirty.layers()==other->layers(),"sample-for-sample identical artwork at either FPS or on seek");
        require(std::ranges::equal(thirty.world().bodies(),other->world().bodies()),"identical physics");
    }
    Bounds bounds;
    std::set<unsigned> colors;
    std::size_t samples=0;
    for(const auto& plate:thirty.layers()) {
        require(plate.visible && validLayer(plate),"every printed plate can be shown");
        for(const auto& stroke:plate.traces) {
            require(stroke.samples.size()>120,"composed stroke with genuine history");
            colors.insert(stroke.rgb);samples+=stroke.samples.size();
            for(auto p:stroke.samples) bounds.include(p);
        }
    }
    require(colors.size()>=3 && bounds.right-bounds.left>45 && bounds.high-bounds.low>15,"legible multicolor composition");
    require(bounds.left>=-45 && bounds.right<=45 && bounds.low>=-36 && bounds.high<=36,
            "all artwork fits a normal garden camera (no need to find escaped ink)");
    std::cout<<text.title<<": "<<s.events.size()<<" events, "<<thirty.layers().size()<<" plates, "
             <<samples<<" samples; "<<s.duration/240<<" s.\n";
}
void rose() {
    auto s=demoScore(0);ScorePlayer p;
    require(p.seek(s,s.duration),"rose print");
    const auto& layers=p.layers();
    require(layers[0].reference==Reference::inertial && layers[1].reference==Reference::following
            && layers[2].reference==Reference::following,"immobile ring, then two moving origins");
    for(std::size_t i=0;i<3;++i) {
        require(layers[i].traces.size()==1,"only the pen, never the guides");
        const auto& points=layers[i].traces.front().samples;
        const Vec gap=points.back()-points.front();
        require(std::hypot(gap.x,gap.y)<.3,"fifteen-second impression closes within one screen stroke");
        if(i==0) continue;
        int petals=0;
        for(std::size_t j=1;j<points.size();++j)
            if(std::hypot(points[j-1].x,points[j-1].y)<23 && std::hypot(points[j].x,points[j].y)>=23)
                ++petals;
        require(petals==5,"relative trace actually draws five petals");
    }
    // Try the practice prompt: the planet keeps moving; only the gold plate opens.
    s.events.front().tick=10*240;ScorePlayer cut;
    require(cut.seek(s,s.duration) && cut.layers().size()==3,"edit the first freeze");
    require(cut.layers()[0]!=layers[0] && cut.layers()[1]==layers[1] && cut.layers()[2]==layers[2],
            "earlier first freeze changes just the ring");
}
void letterpress() {
    auto s=demoScore(1);ScorePlayer p;
    require(p.seek(s,12*240-1) && p.ids().size()==2,"binary opens without a comet");
    require(p.advance(1) && p.ids().size()==3 && p.ids()[2]==3,"the comet enters on cue");
    require(p.advance(s.duration-p.tick()) && p.layers().size()==2,"finish baseline print");
    const auto kick=std::ranges::find(s.events,EventKind::impulse,&ScoreEvent::kind);
    require(kick!=s.events.end(),"practice has an impulse");
    kick->tick-=8*240;ScorePlayer early;
    require(early.seek(s,s.duration) && early.layers().size()==2,"move impulse to 32 s");
    require(early.layers()[0]==p.layers()[0] && early.layers()[1]!=p.layers()[1],
            "the comet's new impulse changes only the second impression");
}
void loom() {
    auto s=demoScore(2);ScorePlayer p;
    require(p.seek(s,18*240) && !p.recording() && p.stoppedInk(),"lift the pen");
    const auto held=*p.stoppedInk();const Vec where=p.world().bodies()[0].position;
    require(p.advance(4*240) && p.stoppedInk()==held && where!=p.world().bodies()[0].position,
            "empty interval: stars move but do not draw");
    require(p.advance(s.duration-p.tick()) && p.layers().size()==2 && p.layers()[0]==held,
            "the first impression survives the gap");
    const auto start=std::ranges::find(s.events,EventKind::recordStart,&ScoreEvent::kind);
    require(start!=s.events.end(),"practice has a recording start");
    start->tick+=4*240;ScorePlayer wider;
    require(wider.seek(s,s.duration) && wider.layers().size()==2,"resume four seconds later");
    require(wider.layers()[0]==held && wider.layers()[1].traces[0].samples.size()+4*30
            ==p.layers()[1].traces[0].samples.size(),"the second plate omits precisely four seconds of ink");
}
}
int main() {
    runStudy(0,3);runStudy(1,2);runStudy(2,2);
    rose();letterpress();loom();
}
