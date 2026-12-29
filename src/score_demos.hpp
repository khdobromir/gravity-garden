#pragma once

#include "score.hpp"

namespace gg {
inline constexpr std::size_t scoreDemoCount=3;
struct ScoreDemo {
    const char* title;
    const char* description;
    const char* practice;
};
extern const std::array<ScoreDemo,scoreDemoCount> scoreDemos;
// Unknown indices select the first study. Each call returns an editable copy.
[[nodiscard]] Score demoScore(std::size_t index);
} // namespace gg
