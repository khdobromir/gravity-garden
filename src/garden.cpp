#include "garden.hpp"
#include <numbers>

namespace gg {
namespace {
bool finite(Vec v) { return std::isfinite(v.x) && std::isfinite(v.y); }
bool valid(Body b) {
    return finite(b.position) && finite(b.velocity) && std::isfinite(b.mass)
        && b.mass>=minMass && b.mass<=maxMass && b.ink<inkCount && b.style.valid();
}
using Array=std::array<Vec,maxBodies>;
Array accelerations(std::span<const Body> bodies, const Array& positions) {
    Array a{};
    for (std::size_t i=0; i<bodies.size(); ++i) {
        for (std::size_t j=i+1; j<bodies.size(); ++j) {
            const Vec d=positions[j]-positions[i];
            const double r2=dot(d,d)+softening*softening;
            const Vec direction=d*(gravity/(r2*std::sqrt(r2)));
            a[i]=a[i]+direction*bodies[j].mass;
            a[j]=a[j]-direction*bodies[i].mass;
        }
    }
    return a;
}
Vec referenceOrigin(std::span<const Body> bodies, Reference reference,
                    std::optional<std::size_t> followed) {
    if(reference==Reference::following && followed && *followed<bodies.size())
        return bodies[*followed].position;
    if(reference!=Reference::barycentric || bodies.empty()) return {};
    double total=0;
    for(const auto& b:bodies) total+=b.mass;
    Vec center{};
    for(const auto& b:bodies) center=center+b.position*(b.mass/total);
    return center;
}
// Integrate a bounded body span; validate all bodies before committing the step.
bool integrate(std::span<Body> bodies) {
    Array pos{},vel{};
    for (std::size_t i=0; i<bodies.size(); ++i) pos[i]=bodies[i].position;
    const auto a=accelerations(bodies,pos);
    for (std::size_t i=0; i<bodies.size(); ++i) {
        vel[i]=bodies[i].velocity+a[i]*(0.5*dt);
        pos[i]=pos[i]+vel[i]*dt;
    }
    const auto next=accelerations(bodies,pos);
    for (std::size_t i=0; i<bodies.size(); ++i) {
        vel[i]=vel[i]+next[i]*(0.5*dt);
        if (!finite(pos[i]) || !finite(vel[i])) return false;
    }
    for (std::size_t i=0; i<bodies.size(); ++i) {
        bodies[i].position=pos[i]; bodies[i].velocity=vel[i];
    }
    return true;
}
}
void Trail::append(Vec p) {
    if (samples_.empty()) samples_.reserve(capacity_);
    if (samples_.size()<capacity_) samples_.push_back(p);
    else { samples_[first_]=p; first_=(first_+1)%capacity_; }
}
void Trail::setExposure(bool longer) {
    const auto cap=longer?longTrailCapacity:trailCapacity;
    if(cap==capacity_) return;
    std::vector<Vec> ordered;
    ordered.reserve(cap);
    const auto keep=std::min(cap,size());
    for(std::size_t j=size()-keep; j<size(); ++j) ordered.push_back((*this)[j]);
    samples_=std::move(ordered); first_=0; capacity_=cap;
}
Vec World::origin() const { return referenceOrigin(bodies_,reference_,followed_); }
bool World::setReference(Reference reference, std::size_t body) {
    if(reference==Reference::following && body>=bodies_.size()) return false;
    const auto follow=reference==Reference::following?std::optional{body}:std::nullopt;
    if(reference==reference_ && follow==followed_) return true;
    reference_=reference; followed_=follow;
    clearTraces();
    return true;
}
void World::setExposure(bool longer) {
    if(longExposure_==longer) return;
    for(auto& trace:trails_) trace.setExposure(longer);
    longExposure_=longer;
}
void World::clearTraces() {
    const auto center=origin();
    phase_=0;
    for(std::size_t i=0; i<trails_.size(); ++i) {
        trails_[i].clear();
        trails_[i].append(bodies_[i].position-center);
    }
}
bool World::restoreTrails(unsigned phase,std::vector<Trail> trails) {
    if(phase>=8 || trails.size()!=bodies_.size()) return false;
    const auto cap=longExposure_?longTrailCapacity:trailCapacity;
    for(const auto& trace:trails) {
        if(trace.capacity()!=cap || !trace.size() || trace.size()>cap) return false;
        for(std::size_t j=0;j<trace.size();++j) if(!finite(trace[j])) return false;
    }
    phase_=phase;
    trails_=std::move(trails);
    return true;
}
bool World::add(Body b) {
    if (bodies_.size()==maxBodies || !valid(b)) return false;
    bodies_.push_back(b);
    trails_.emplace_back(longExposure_);
    if(reference_==Reference::barycentric) clearTraces();
    else trails_.back().append(relative(b.position));
    return true;
}
bool World::edit(std::size_t i, Body b) {
    if (i>=bodies_.size() || !valid(b)) return false;
    const auto old=bodies_[i];
    bodies_[i]=b;
    if((reference_==Reference::barycentric && (old.mass!=b.mass || old.position!=b.position))
        || (followed_==i && old.position!=b.position)) clearTraces();
    else if (old.position!=b.position) {
        trails_[i].clear();
        trails_[i].append(relative(b.position));
    }
    return true;
}
bool World::restyle(std::size_t i, unsigned ink, BodyStyle style) {
    if(i>=bodies_.size() || ink>=inkCount || !style.valid()) return false;
    bodies_[i].ink=ink;
    bodies_[i].style=style;
    return true;
}
void World::remove(std::size_t i) {
    if (i>=bodies_.size()) return;
    bodies_.erase(bodies_.begin()+static_cast<std::ptrdiff_t>(i));
    trails_.erase(trails_.begin()+static_cast<std::ptrdiff_t>(i));
    if(followed_==i) { reference_=Reference::inertial; followed_.reset(); clearTraces(); }
    else {
        if(followed_ && *followed_>i) --*followed_;
        if(reference_==Reference::barycentric) clearTraces();
    }
}
void World::clear() {
    bodies_.clear(); trails_.clear(); phase_=0;
    if(reference_==Reference::following) { reference_=Reference::inertial; followed_.reset(); }
}
bool World::step(bool record) {
    if(!integrate(bodies_)) return false;
    if(!record) return true;
    phase_=(phase_+1)%8; // 30 relative samples per simulated second.
    if(!phase_) {
        const auto center=origin();
        for(std::size_t i=0; i<bodies_.size(); ++i)
            trails_[i].append(bodies_[i].position-center);
    }
    return true;
}
std::vector<Vec> World::predict(Body b, std::optional<std::size_t> replace) const {
    if(!valid(b) || (replace?*replace>=bodies_.size():bodies_.size()==maxBodies)) return {};
    std::array<Body,maxBodies> copy{};
    std::ranges::copy(bodies_,copy.begin());
    const auto target=replace.value_or(bodies_.size());
    copy[target]=b;
    std::span<Body> simulated(copy.data(),bodies_.size()+(replace?0:1));
    std::vector<Vec> points;
    points.reserve(predictionSteps/predictionStride+1);
    auto sample=[&] {
        const Vec p=simulated[target].position-referenceOrigin(simulated,reference_,followed_);
        if(!finite(p)) return false;
        points.push_back(p);
        return true;
    };
    if(!sample()) return points;
    for(int tick=1; tick<=predictionSteps; ++tick) {
        if(!integrate(simulated)) break;
        if(tick%predictionStride==0 && !sample()) break;
    }
    return points;
}

double World::energy() const {
    double e=0;
    for (std::size_t i=0; i<bodies_.size(); ++i) {
        const auto& b=bodies_[i];
        e+=0.5*b.mass*dot(b.velocity,b.velocity);
        for (std::size_t j=i+1; j<bodies_.size(); ++j) {
            const Vec d=bodies_[j].position-b.position;
            e-=gravity*b.mass*bodies_[j].mass/std::sqrt(dot(d,d)+softening*softening);
        }
    }
    return e;
}
namespace {
bool hasStroke(std::span<const Vec> points) {
    return points.size()>1 && std::ranges::any_of(points,[p=points.front()](Vec q){return q!=p;});
}
bool capturableTrace(const Body& body,const Trail& trail,Vec endpoint) {
    if(!body.style.showTrail || body.style.opacity==0 || !trail.size()) return false;
    const auto start=trail[0];
    if(start!=endpoint) return true;
    for(std::size_t j=1;j<trail.size();++j) if(trail[j]!=start) return true;
    return false;
}
}
bool validLayer(const FrozenLayer& layer) {
    if(layer.reference!=Reference::inertial && layer.reference!=Reference::barycentric
       && layer.reference!=Reference::following) return false;
    if(!(layer.opacity>=0 && layer.opacity<=1) || layer.traces.empty() || layer.traces.size()>maxBodies) return false;
    const auto cap=layer.longExposure?longTrailCapacity:trailCapacity;
    for(const auto& trace:layer.traces) {
        const BodyStyle stroke{trace.rgb,trace.width,trace.brightness,trace.opacity};
        if(!stroke.valid() || trace.opacity==0 || trace.samples.size()>cap+1 || !hasStroke(trace.samples)
           || !std::ranges::all_of(trace.samples,finite)) return false;
    }
    return true;
}
bool hasLayerInk(const World& world) {
    const auto origin=world.origin();
    for(std::size_t i=0;i<world.bodies().size();++i) {
        const auto& body=world.bodies()[i];
        if(capturableTrace(body,world.trail(i),body.position-origin)) return true;
    }
    return false;
}
std::optional<FrozenLayer> captureLayer(const World& world,int palette) {
    FrozenLayer layer;
    layer.longExposure=world.longExposure(); layer.reference=world.reference();
    const auto origin=world.origin();
    layer.traces.reserve(world.bodies().size());
    for(std::size_t i=0;i<world.bodies().size();++i) {
        const auto& body=world.bodies()[i];
        const auto& style=body.style;
        const auto& trail=world.trail(i);
        if(!capturableTrace(body,trail,body.position-origin)) continue;
        FrozenTrace frozen{{},style.customRgb.value_or(paletteRgb(body.ink,palette)),
                           style.width,style.brightness,style.opacity};
        frozen.samples.reserve(trail.size()+1);
        for(std::size_t j=0;j<trail.size();++j) frozen.samples.push_back(trail[j]);
        frozen.samples.push_back(body.position-origin);
        layer.traces.push_back(std::move(frozen));
    }
    if(!validLayer(layer)) return std::nullopt;
    return layer;
}
int Clock::consume(double elapsed, double speed) {
    if (!std::isfinite(elapsed) || !std::isfinite(speed) || elapsed<=0 || speed<=0) return 0;
    remainder_+=std::min(elapsed,0.2)*std::min(speed,4.0);
    const int steps=static_cast<int>(std::floor(remainder_/dt+1e-10));
    remainder_=std::max(0.0,remainder_-steps*dt);
    return steps;
}
World specimen(int index) {
    World w;
    int prelude=0;
    if (index==1) {
        // Equal stars with matching angular velocity in the softened potential.
        constexpr double m=90, sep=19;
        const double v=std::sqrt(gravity*m*sep*sep/(2*std::pow(sep*sep+softening*softening,1.5)));
        w.add({{-sep/2,0},{0,-v},m,0}); w.add({{sep/2,0},{0,v},m,2});
        w.add({{0,31},{-5.7,0},0.12,1}); w.add({{-39,0},{0,-4.95},0.08,4});
        prelude=4400;
    } else if (index==2) {
        // Classical equal-mass choreography, scaled into canvas units.
        constexpr double scale=29, m=65;
        const double speed=std::sqrt(gravity*m/scale);
        Vec p={0.97000436*scale,-0.24308753*scale};
        Vec v={0.466203685*speed,0.432365730*speed};
        w.add({p,v,m,1}); w.add({p*-1,v,m,3}); w.add({{},v*-2,m,4});
        prelude=3500;
    } else if(index==3) {
        // A layered belt, with alternating hues and slightly offset orbital radii.
        constexpr double primary=320;
        w.add({{},{},primary,0});
        for(int i=0;i<15;++i) {
            const double angle=2*std::numbers::pi*i/15;
            const Vec radial{std::cos(angle),std::sin(angle)};
            const double r=17+1.25*i;
            const double speed=std::sqrt(gravity*primary*r*r/std::pow(r*r+softening*softening,1.5));
            w.add({radial*r,{-radial.y*speed,radial.x*speed},0.05,static_cast<unsigned>(1+i%5)});
        }
        prelude=6000;
    } else if(index==4) {
        // A star with a massive planet and a moon, plus a counterpoint inner orbit.
        constexpr double primary=300, planet=22, radius=30, moonRadius=3.1;
        const double orbital=std::sqrt(gravity*(primary+planet)*radius*radius/
            std::pow(radius*radius+softening*softening,1.5));
        const double moonSpeed=std::sqrt(gravity*planet*moonRadius*moonRadius/
            std::pow(moonRadius*moonRadius+softening*softening,1.5));
        w.add({{-radius*planet/(primary+planet),0},{0,-orbital*planet/(primary+planet)},primary,0});
        const double x=radius*primary/(primary+planet),v=orbital*primary/(primary+planet);
        w.add({{x,0},{0,v},planet,2});
        w.add({{x+moonRadius,0},{0,v+moonSpeed},0.05,1});
        const double r=13;
        w.add({{-r-radius*planet/(primary+planet),0},
               {0,-orbital*planet/(primary+planet)-std::sqrt(gravity*primary*r*r/std::pow(r*r+softening*softening,1.5))},0.05,4});
        prelude=7000;
    } else {
        // Tilted eccentric ellipses: the star at their common focus is the ink well.
        w.add({{},{},320,0});
        for (int i=0; i<5; ++i) {
            const double theta=(i*72.0-16.0)*std::numbers::pi/180.0;
            const Vec radial={std::cos(theta),std::sin(theta)};
            const double ap=32.0+(i%3)*1.6, eccentricity=0.68;
            const double v=std::sqrt(gravity*320*(1-eccentricity)/ap);
            w.add({radial*ap,{-radial.y*v,radial.x*v},0.06,static_cast<unsigned>(i+1)});
        }
        prelude=4400;
    }
    for (int i=0; i<prelude; ++i) w.step();
    return w;
}
} // namespace gg
