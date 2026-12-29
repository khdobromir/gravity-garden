#include "sound.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace gg {
namespace {
constexpr unsigned sampleRate=44100;

// Deterministic, local noise source: no dependency on gameplay randomness.
class Noise {
    std::uint32_t state_=0x6da4925b;
public:
    float next() {
        state_^=state_<<13;
        state_^=state_>>17;
        state_^=state_<<5;
        return static_cast<float>(state_>>8)*(2.0f/16777215.0f)-1.0f;
    }
};

enum class Cue { tap, complete };

template<std::size_t frames>
Sound makeCue(Cue cue) {
    std::array<float,frames> samples{};
    Noise noise;
    float low=0, high=0, diffuse=0;
    const bool tap=cue==Cue::tap;
    for(std::size_t i=0;i<frames;++i) {
        const float t=static_cast<float>(i)/sampleRate;
        const float remaining=static_cast<float>(frames-1-i)/sampleRate;
        const float n=noise.next();
        // Broad aperiodic filtered noise; no tones, chords or musical material.
        low+=0.055f*(n-low);
        high+=0.30f*(n-high);
        diffuse+=0.12f*(n-diffuse);
        const float attack=std::min(1.0f,t/(tap?0.0025f:0.035f));
        const float tail=std::min(1.0f,remaining/(tap?0.012f:0.10f));
        const float envelope=attack*tail*std::exp(-t/(tap?0.024f:0.16f));
        // A little dry paper texture for an edit; a softer airy wash on success.
        const float texture=tap?(high-low)*0.46f+low*0.25f
                               :(diffuse-low)*0.40f+(high-diffuse)*0.19f;
        samples[i]=std::clamp(texture*envelope,-0.25f,0.25f);
    }
    // LoadSoundFromWave copies/converts synchronously. Wave merely borrows this
    // stack buffer; do not call UnloadWave on borrowed storage.
    Wave wave{static_cast<unsigned>(frames),sampleRate,32,1,samples.data()};
    return LoadSoundFromWave(wave);
}
}

Soundscape::~Soundscape() { release(); }

bool Soundscape::enabled() const {
    return active_&&IsAudioDeviceReady();
}

void Soundscape::release() noexcept {
    active_=false;
    // Unload before closing the device (raudio's buffer list uses its mutex).
    if(IsAudioDeviceReady()) {
        if(tap_.stream.buffer) UnloadSound(tap_);
        if(completion_.stream.buffer) UnloadSound(completion_);
        if(ownsDevice_) CloseAudioDevice();
    }
    tap_={};completion_={};ownsDevice_=false;
}

bool Soundscape::toggle() {
    if(active_) {release();return false;}
    if(!IsAudioDeviceReady()) {
        InitAudioDevice();
        if(!IsAudioDeviceReady()) return false;
        ownsDevice_=true;
    }
    tap_=makeCue<3528>(Cue::tap);             // 80 ms
    completion_=makeCue<19404>(Cue::complete); // 440 ms
    if(!IsSoundValid(tap_)||!IsSoundValid(completion_)) {
        release();
        return false;
    }
    SetSoundVolume(tap_,0.4f);
    SetSoundVolume(completion_,0.45f);
    active_=true;
    return true;
}

void Soundscape::tap() {
    if(enabled()&&!IsSoundPlaying(completion_)) PlaySound(tap_);
}

void Soundscape::complete() {
    if(enabled()) {StopSound(tap_);PlaySound(completion_);}
}
} // namespace gg
