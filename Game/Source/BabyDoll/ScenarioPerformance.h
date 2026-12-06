#pragma once
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
namespace ScenarioPerformance {
inline bool enabled = false;
inline int phase = 0;
inline std::map<std::string, std::vector<double>> samples;
struct Scope {
  const char *name;
  std::chrono::steady_clock::time_point start;
  explicit Scope(const char *label) : name(enabled ? label : nullptr) {
    if (name)
      start = std::chrono::steady_clock::now();
  }
  ~Scope() {
    if (name)
      samples[std::string(name) + "/" + std::to_string(phase)].push_back(
          std::chrono::duration<double, std::milli>(
              std::chrono::steady_clock::now() - start)
              .count());
  }
};
inline void Print() {
  for (auto &[key, values] : samples) {
    std::sort(values.begin(), values.end());
    double sum = 0;
    for (auto v : values)
      sum += v;
    std::printf("PERF %s n=%zu mean=%.3f p95=%.3f max=%.3f ms\n", key.c_str(),
                values.size(), sum / values.size(),
                values[values.size() * 95 / 100], values.back());
  }
  std::fflush(stdout);
}
} // namespace ScenarioPerformance
