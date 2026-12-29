#include "garden.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <numbers>
#include <ranges>
#include <string_view>

using namespace gg;
namespace {
void require(bool ok,std::string_view message) {
    if(!ok) { std::cerr<<"FAILED: "<<message<<'\n'; std::exit(1); }
}
World binary() {
    World w;
    constexpr double mass=24, radius=8,sep=2*radius;
    const double v=std::sqrt(radius*gravity*mass*sep/std::pow(sep*sep+softening*softening,1.5));
    require(w.add({{-radius,0},{0,-v},mass,0}),"first body");
    require(w.add({{radius,0},{0,v},mass,1}),"second body");
    return w;
}
void orbit() {
    auto w=binary(); const double e0=w.energy(), r0=8;
    const double period=2*std::numbers::pi*r0/w.bodies()[1].velocity.y;
    double worst=0;
    for(int i=0;i<std::lround(6*period/dt);++i) {
        require(w.step(),"orbit finite");
        worst=std::max(worst,std::abs((w.energy()-e0)/e0));
        auto p=w.bodies()[0].position+w.bodies()[1].position;
        require(std::hypot(p.x,p.y)<1e-10,"binary centre of mass");
    }
    const auto p=w.bodies()[1].position;
    require(std::hypot(p.x-r0,p.y)<0.02,"six-orbit closure");
    require(worst<1e-7,"bounded relative energy error");
    std::cout<<"orbit: six periods, max relative energy drift "<<worst<<"\n";
}
void symmetry() {
    World w; w.add({{-3,1},{},2,0}); w.add({{3,-1},{},11,1});
    require(w.step(),"unequal pair finite");
    const auto p=w.bodies()[0].velocity*2+w.bodies()[1].velocity*11;
    require(std::hypot(p.x,p.y)<1e-13,"equal and opposite impulse");
}
void clocks() {
    auto a=binary(),b=binary(); Clock c1,c2; int at=0,bt=0;
    for(int i=0;i<60;++i) {int n=c1.consume(1.0/60,1);at+=n;while(n--) a.step();}
    for(int i=0;i<30;++i) {int n=c2.consume(1.0/30,1);bt+=n;while(n--) b.step();}
    require(at==240 && bt==240 && std::ranges::equal(a.bodies(),b.bodies()),"frame partition invariance");
    require(c1.consume(1,0)==0 && c1.consume(-1,1)==0,"pause/negative elapsed");
    require(c1.consume(std::numeric_limits<double>::infinity(),1)==0,"invalid elapsed");
    require(c1.consume(999,999)<=192,"bounded catch-up");
}
void bounds() {
    World w;
    require(!w.add({{},{},-1,0}),"invalid mass");
    require(!w.add({{std::numeric_limits<double>::quiet_NaN(),0},{},1,0}),"invalid position");
    World extremes;
    const auto lim=std::numeric_limits<double>::max();
    extremes.add({{-lim,0},{},1,0});extremes.add({{lim,0},{},1,1});
    auto initial=extremes.bodies().front();
    require(!extremes.step() && extremes.bodies().front()==initial,"non-finite update rejected atomically");
    for(std::size_t i=0;i<maxBodies;++i)
        require(w.add({{},{},maxMass,0}),"capacity not prematurely limited");
    require(!w.add({{},{},1,0}),"capacity capped");
    for(int i=0;i<240;++i) require(w.step(),"coincident bodies");
    require(std::isfinite(w.energy()) && w.bodies()[0].position==Vec{},"finite softened overlap");
    w.clear(); w.add({{-0.05,0},{1,0},40,0});w.add({{0.05,0},{-1,0},2,1});
    for(int i=0;i<1000;++i) require(w.step(),"close encounter");
    require(std::isfinite(w.energy()),"close encounter finite energy");
    auto b=w.bodies()[0]; b.position={22,8}; w.edit(0,b);
    require(w.trail(0).size()==1 && w.trail(0)[0]==b.position,"teleport breaks trace");
    w.remove(0); require(w.bodies().size()==1 && w.bodies()[0].ink==1,"remove paired trace");
    w.clear(); require(w.bodies().empty(),"clear world");
    Trail t;
    for(int i=0;i<2003;++i) t.append({static_cast<double>(i),0});
    require(t.size()==trailCapacity && t[0].x==2003-trailCapacity && t[t.size()-1].x==2002,"ordered bounded trace");
}
void references() {
    World w;
    w.add({{-8,0},{4,-2},2,0}); w.add({{8,0},{4,2},6,1});
    require(w.setReference(Reference::barycentric),"enter barycentric frame");
    require(w.origin()==Vec{4,0} && w.trail(0)[0]==Vec{-12,0},"weighted origin at start");
    const Vec past=w.trail(0)[0];
    for(int j=0;j<8;++j) require(w.step(),"advance barycentric sample");
    require(w.trail(0).size()==2 && w.trail(0)[0]==past, "stored historical frame sample");
    require(w.trail(0)[1]==w.relative(w.bodies()[0].position),"current sample uses current origin");
    require(std::hypot(w.origin().x-4-4*8*dt,w.origin().y-8*dt)<1e-12,"weighted origin drifts with center of mass velocity");
    require(w.setReference(Reference::following,1),"follow body");
    require(w.trail(1).size()==1 && w.trail(1)[0]==Vec{},"following body origin and history reset");
    require(!w.setReference(Reference::following,3) && w.followed()==1,"invalid follow preserves existing selection");
    for(int j=0;j<16;++j) require(w.step(),"advance following frame");
    require(w.trail(1).size()==3 && w.trail(1)[2]==Vec{},"followed trace stays at origin");
    require(w.trail(0)[2]==w.relative(w.bodies()[0].position),"other trace in following frame");
    w.remove(0); require(w.followed()==0 && w.trail(0).size()==3,"followed body survives index change");
    w.add({{2,3},{},1,2}); auto b=w.bodies()[0]; b.position=b.position+Vec{2,1};
    require(w.edit(0,b) && w.trail(1).size()==1,"moving followed body resets all histories");
    w.remove(0); require(w.reference()==Reference::inertial && !w.followed() && w.trail(0).size()==1,"remove followed body falls back and clears history");
    require(w.trail(0)[0]==w.bodies()[0].position,"fallback stores inertial sample");
    w.setReference(Reference::barycentric);
    w.add({{}, {},2,1});
    for(int j=0;j<8;++j) require(w.step(),"barycentric history after add");
    b=w.bodies()[1]; b.mass=3;
    require(w.edit(1,b) && w.trail(0).size()==1 && w.trail(1).size()==1,"barycenter shift from mass edit clears all histories");
    w.clear(); require(w.origin()==Vec{} && !w.followed(),"empty frame has zero origin");
}
void exposure() {
    Trail t;
    for(std::size_t j=0;j<trailCapacity+10;++j) t.append({static_cast<double>(j),0});
    t.setExposure(true);
    require(t.size()==trailCapacity && t[0].x==10,"extend wrapped fading trail without losing samples");
    for(std::size_t j=trailCapacity+10;j<longTrailCapacity+100;++j) t.append({static_cast<double>(j),0});
    require(t.size()==longTrailCapacity && t[0].x==100 && t[t.size()-1].x==longTrailCapacity+99,"long exposure bounded and chronological");
    t.setExposure(false);
    require(t.size()==trailCapacity && t[0].x==longTrailCapacity+100-trailCapacity && t[t.size()-1].x==longTrailCapacity+99,"shrink keeps newest points");
    World w;
    w.setExposure(true); w.add({{},{1,0},1,0});
    for(std::size_t j=0;j<(longTrailCapacity+5)*8;++j) require(w.step(),"long exposure world step");
    require(w.longExposure() && w.trail(0).size()==longTrailCapacity,"new body inherits long exposure");
    w.clearTraces(); require(w.trail(0).size()==1 && w.trail(0)[0]==w.bodies()[0].position,"clear drawing keeps body state");
    w.setExposure(false); require(!w.longExposure(),"return to fading mode");
}
void frozenLayers() {
    static_assert(paletteRgb(0,0)==0xffd89d && paletteRgb(1,2)==0x81dcdf &&
                  paletteRgb(5,3)==0xe0d8b6);
    World stationary;
    require(!captureLayer(stationary,0)&&!hasLayerInk(stationary),"empty world has no plate");
    require(stationary.add({{}, {},1,0}),"stationary body");
    for(int tick=0;tick<32;++tick) require(stationary.step(),"stationary body steps");
    require(!captureLayer(stationary,0)&&!hasLayerInk(stationary),"constant trace is not a frozen stroke");
    auto moving=binary();
    require(!captureLayer(moving,0)&&!hasLayerInk(moving),"newly placed bodies have no line yet");
    require(moving.step(),"advance before next sample");
    auto shortPlate=captureLayer(moving,0);
    require(shortPlate && shortPlate->traces.size()==2 && shortPlate->traces.front().samples.size()==2 &&
        shortPlate->traces.front().samples.back()==moving.bodies().front().position,
        "endpoint is preserved even before the next sampled point");
    for(auto frame:{Reference::inertial,Reference::barycentric,Reference::following}) {
        auto world=binary();require(world.add({{0,30},{3,0},.2,3}),"third body");
        require(world.add({{20,13},{2,-5},.1,4}),"fourth body");
        require(world.restyle(0,0,{0x90d6bb,2.25,1.5,.7,false,true}),"invisible body with visible custom trace");
        require(world.restyle(1,2,{std::nullopt,1,1,1,true,true}),"palette trace");
        require(world.restyle(2,3,{std::nullopt,1,1,1,true,false}),"hide trace");
        require(world.restyle(3,4,{std::nullopt,1,1,0,true,true}),"zero opacity trace");
        require(world.setReference(frame,2),"capture frame");
        world.setExposure(true);
        for(std::size_t tick=0;tick<(longTrailCapacity+15)*8+3;++tick)
            require(world.step(),"wrap live histories before capture");
        const auto before=world;
        auto plate=captureLayer(world,1);
        require(plate&&hasLayerInk(world)&&validLayer(*plate),"capture a valid plate");
        require(plate->traces.size()==2 && plate->reference==frame && plate->longExposure &&
            plate->visible && plate->opacity==1,"capture visible traces and original exposure/frame");
        for(std::size_t i=0;i<plate->traces.size();++i) {
            const auto& trace=plate->traces[i];const auto& live=world.trail(i);
            require(trace.samples.size()==longTrailCapacity+1 && trace.samples.back()==world.relative(world.bodies()[i].position),
                    "capture wrapped full history and live endpoint");
            for(std::size_t j=0;j<live.size();++j)
                require(trace.samples[j]==live[j],"exact chronological samples");
        }
        require(plate->traces[0].rgb==0x90d6bb && plate->traces[0].width==2.25 &&
                plate->traces[0].brightness==1.5 && plate->traces[0].opacity==.7 &&
                plate->traces[1].rgb==paletteRgb(2,1),"freeze resolved RGB and individual stroke properties");
        require(std::ranges::equal(world.bodies(),before.bodies()) && world.phase()==before.phase(),
                "capture leaves world untouched");
        for(std::size_t n=0;n<world.bodies().size();++n) {
            require(world.trail(n).size()==before.trail(n).size(),"capture preserves live trail sizes");
            for(std::size_t j=0;j<world.trail(n).size();++j)
                require(world.trail(n)[j]==before.trail(n)[j],"capture preserves live trail samples");
        }
        const auto preserved=*plate;
        world.restyle(0,1,{});world.restyle(1,0,{});
        world.remove(1);world.setReference(Reference::inertial);
        world.setExposure(false); world.clearTraces();world.clear();
        require(*plate==preserved,"captured geometry and color survive live edits, reindexing, frame switch, clearing");
        auto invalid=*plate;
        invalid.longExposure=false;
        require(!validLayer(invalid),"fading layer sample cap enforced");
        invalid=*plate;invalid.opacity=std::numeric_limits<double>::quiet_NaN();
        require(!validLayer(invalid),"nonfinite layer opacity rejected");
        invalid=*plate;invalid.reference=static_cast<Reference>(999);
        require(!validLayer(invalid),"invalid frozen reference rejected");
        invalid=*plate;invalid.traces[0].rgb=BodyStyle::maxRgb+1;
        require(!validLayer(invalid),"invalid frozen RGB rejected");
        invalid=*plate;invalid.traces[0].samples[0].x=std::numeric_limits<double>::infinity();
        require(!validLayer(invalid),"nonfinite frozen sample rejected");
        invalid=*plate;invalid.traces[0].samples.push_back({});
        require(!validLayer(invalid),"long layer sample cap enforced");
        invalid=*plate;invalid.traces[0].opacity=0;
        require(!validLayer(invalid),"ineligible stroke rejected");
    }
    const BodyStyle invisible{.showTrail=false};
    moving.restyle(0,0,invisible);moving.restyle(1,1,invisible);
    require(!hasLayerInk(moving) && !captureLayer(moving,0),"all trails hidden has no plate");
}
void styling() {
    constexpr BodyStyle normal{};
    static_assert(!normal.customRgb && normal.width==1 && normal.brightness==1 && normal.opacity==1
                  && normal.showBody && normal.showTrail && normal.valid());
    const BodyStyle hidden{0x90d6bb,2.25,1.5,.7,false,false};
    // Equal initial states with different presentation must produce exactly
    // equal trajectories, not merely nearby endpoints.
    for(const auto frame:{Reference::inertial,Reference::barycentric,Reference::following}) {
        auto control=binary();
        require(control.setReference(frame,1),"set control frame");
        for(int i=0;i<19;++i) require(control.step(),"start history before style edit");
        World art=control;
        require(art.restyle(1,4,hidden),"apply custom ink to second body");
        require(art.bodies()[1].style==hidden && art.bodies()[1].ink==4
                && art.bodies()[0]==control.bodies()[0],"style affects only the addressed body");
        require(art.predict(art.bodies()[1],1)==control.predict(control.bodies()[1],1),
                "style does not change predictions");
        for(int i=0;i<960;++i) require(art.step()&&control.step(),"integrate styled/control worlds");
        require(art.restyle(1,1,normal),"return to palette ink and show body/trail");
        require(std::ranges::equal(art.bodies(),control.bodies()) && art.phase()==control.phase()
                && art.energy()==control.energy(),"style never changes motion, time or energy");
        for(std::size_t n=0;n<art.bodies().size();++n) {
            require(art.trail(n).size()==control.trail(n).size(),"hidden trails still accumulate");
            for(std::size_t j=0;j<art.trail(n).size();++j)
                require(art.trail(n)[j]==control.trail(n)[j],"all past and hidden samples survive");
        }
    }

    auto w=binary(); w.setReference(Reference::following,1);
    require(w.restyle(1,5,hidden),"style followed body");
    w.remove(0);
    require(w.followed()==0 && w.bodies()[0].style==hidden && w.bodies()[0].ink==5,
            "style stays with body after reindexing");
    const auto old=w.bodies()[0];
    require(!w.restyle(1,1,normal) && !w.restyle(0,inkCount,normal),"stale body and invalid palette slot rejected");
    for(auto invalid:{BodyStyle{0x1000000},BodyStyle{.width=.49},BodyStyle{.width=3.1},
            BodyStyle{.brightness=.24},BodyStyle{.brightness=2.1},
            BodyStyle{.opacity=-.01},BodyStyle{.opacity=1.01},
            BodyStyle{.opacity=std::numeric_limits<double>::quiet_NaN()}}) {
        auto edited=old; edited.style=invalid;
        require(!w.restyle(0,0,invalid) && !w.edit(0,edited) && !w.add(edited)
                && w.bodies().size()==1 && w.bodies()[0]==old,"reject invalid styles without mutation");
    }
    auto moved=old; moved.velocity={3,-4}; moved.mass=17;
    require(w.edit(0,moved) && w.bodies()[0].style==hidden,"editing dynamics preserves style");
    w.clear();
    require(w.add({{},{},1,2}) && w.bodies()[0].style==normal,"fresh body gets unmodified default appearance");
}
void prediction() {
    World w=binary(); w.setReference(Reference::following,0); w.setExposure(true);
    const auto old=w.bodies()[1]; auto changed=old; changed.velocity=changed.velocity+Vec{0.25,-0.4};
    const auto before=w.trail(1)[0];
    auto path=w.predict(changed,1);
    require(path.size()==predictionSteps/predictionStride+1,"bounded preview horizon");
    require(w.bodies()[1]==old && w.trail(1).size()==1 && w.trail(1)[0]==before,"prediction does not mutate live state");
    auto copy=w; require(copy.edit(1,changed),"apply hypothetical edit in copy");
    require(path[0]==copy.relative(changed.position),"prediction includes start");
    for(int tick=1;tick<=predictionSteps;++tick) {
        require(copy.step(),"actual edited integration");
        if(tick%predictionStride==0) require(path[tick/predictionStride]==copy.relative(copy.bodies()[1].position),"predict exactly matches edit integration in moving frame");
    }
    w.setReference(Reference::barycentric);
    const Body planted{{15,4},{-2,3},0.1,4}; path=w.predict(planted);
    require(!path.empty() && w.bodies().size()==2,"preview hypothetical planting without mutating body count");
    copy=w; require(copy.add(planted),"actual plant in copy");
    require(path[0]==copy.relative(planted.position),"hypothetical plant recalculates weighted origin");
    for(int tick=1;tick<=predictionSteps;++tick) {
        require(copy.step(),"actual plant integration");
        if(tick%predictionStride==0) require(path[tick/predictionStride]==copy.relative(copy.bodies().back().position),"predict exactly matches plant integration in barycentric frame");
    }
    require(w.predict(planted,99).empty(),"reject invalid preview replacement");
    require(w.predict({{},{},-1,0}).empty(),"reject invalid preview mass");
    while(w.bodies().size()<maxBodies) require(w.add(planted),"fill world for preview cap");
    require(w.predict(planted).empty(),"preview respects body cap");
}

}
int main() {
    orbit();symmetry();clocks();bounds();references();exposure();prediction();styling();frozenLayers();
    for(std::size_t i=0;i<titles.size();++i){auto w=specimen(static_cast<int>(i));require(!w.bodies().empty() && std::isfinite(w.energy()),"valid curated study"); for(auto b:w.bodies()) require(std::hypot(b.position.x,b.position.y)<75,"curated study kept within canvas at launch");}
    std::cout<<"passed: symmetry, fixed-step timing, close encounters, bounds, moving frames, exposure, prediction, presentation isolation, frozen layers and presets\n";
}
