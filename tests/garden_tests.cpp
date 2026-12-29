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
}
int main() {
    orbit();symmetry();clocks();bounds();
    for(int i=0;i<3;++i){auto w=specimen(i);require(!w.bodies().empty() && std::isfinite(w.energy()),"valid curated study");}
    std::cout<<"passed: symmetry, fixed-step timing, close encounters, bounds, trail continuity and presets\n";
}
