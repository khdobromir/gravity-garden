#include "garden.hpp"
#include <numbers>

namespace gg {
namespace {
bool finite(Vec v) { return std::isfinite(v.x) && std::isfinite(v.y); }
bool valid(Body b) {
    return finite(b.position) && finite(b.velocity) && std::isfinite(b.mass)
        && b.mass>=minMass && b.mass<=maxMass;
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
}
void Trail::append(Vec p) {
    if (samples_.empty()) samples_.reserve(trailCapacity);
    if (samples_.size()<trailCapacity) samples_.push_back(p);
    else { samples_[first_]=p; first_=(first_+1)%trailCapacity; }
}
bool World::add(Body b) {
    if (bodies_.size()==maxBodies || !valid(b)) return false;
    bodies_.push_back(b);
    trails_.emplace_back();
    trails_.back().append(b.position);
    return true;
}
bool World::edit(std::size_t i, Body b) {
    if (i>=bodies_.size() || !valid(b)) return false;
    if (b.position!=bodies_[i].position) {
        trails_[i].clear();
        trails_[i].append(b.position);
    }
    bodies_[i]=b;
    return true;
}
void World::remove(std::size_t i) {
    if (i>=bodies_.size()) return;
    bodies_.erase(bodies_.begin()+static_cast<std::ptrdiff_t>(i));
    trails_.erase(trails_.begin()+static_cast<std::ptrdiff_t>(i));
}
void World::clear() { bodies_.clear(); trails_.clear(); phase_=0; }
bool World::step() {
    Array pos{},vel{};
    for (std::size_t i=0; i<bodies_.size(); ++i) pos[i]=bodies_[i].position;
    const auto a=accelerations(bodies_,pos);
    for (std::size_t i=0; i<bodies_.size(); ++i) {
        vel[i]=bodies_[i].velocity+a[i]*(0.5*dt);
        pos[i]=pos[i]+vel[i]*dt;
    }
    const auto next=accelerations(bodies_,pos);
    for (std::size_t i=0; i<bodies_.size(); ++i) {
        vel[i]=vel[i]+next[i]*(0.5*dt);
        if (!finite(pos[i]) || !finite(vel[i])) return false;
    }
    phase_=(phase_+1)%8; // 30 world-space samples per simulated second.
    for (std::size_t i=0; i<bodies_.size(); ++i) {
        bodies_[i].position=pos[i]; bodies_[i].velocity=vel[i];
        if (!phase_) trails_[i].append(pos[i]);
    }
    return true;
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
