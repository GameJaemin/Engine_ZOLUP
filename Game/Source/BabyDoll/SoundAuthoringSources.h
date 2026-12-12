#pragma once
#include <algorithm>
#include <vector>

class Component;

// Sound components that register here get an editor speaker icon and range
// circles (SoundAuthoring.h). Kept apart so the sound components need no
// renderer or editor headers.
namespace SoundAuthoring {
inline std::vector<Component *> sources;
inline void AddSource(Component *c) {
  if (std::find(sources.begin(), sources.end(), c) == sources.end())
    sources.push_back(c);
}
inline void RemoveSource(Component *c) { std::erase(sources, c); }
} // namespace SoundAuthoring
