#pragma once
#include <raylib.h>

namespace gg {
// Optional, self-contained event cues. Construction never opens an audio device.
class Soundscape {
    Sound tap_{}, completion_{};
    bool active_=false, ownsDevice_=false;
    void release() noexcept;
public:
    Soundscape()=default;
    ~Soundscape();
    Soundscape(const Soundscape&)=delete;
    Soundscape& operator=(const Soundscape&)=delete;
    Soundscape(Soundscape&&)=delete;
    Soundscape& operator=(Soundscape&&)=delete;

    // Returns the actual resulting state; false on disabling or device failure.
    bool toggle();
    [[nodiscard]] bool enabled() const;
    void tap();
    void complete();
};
} // namespace gg
