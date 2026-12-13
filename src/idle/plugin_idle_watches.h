#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

// Main thread only: watches arrive as script side effects and are released when their Luau host dies.
class PluginIdleWatches {
public:
  using Delivery = std::function<void(bool idle)>;

  PluginIdleWatches() = default;

  PluginIdleWatches(const PluginIdleWatches&) = delete;
  PluginIdleWatches& operator=(const PluginIdleWatches&) = delete;

  // D-Bus screensaver inhibits. While inhibited, watches that honor inhibitors do not report idle.
  void setScreenSaverInhibited(bool inhibited);
  void sampleIdle(std::chrono::steady_clock::time_point now, std::chrono::milliseconds idle);

  void watch(std::uint64_t hostId, int watchId, std::uint32_t timeoutMs, bool ignoreInhibitors, Delivery delivery);
  void unwatch(std::uint64_t hostId, int watchId);
  void release(std::uint64_t hostId);

private:
  struct Watch {
    PluginIdleWatches* owner = nullptr;
    std::uint64_t hostId = 0;
    int watchId = 0;
    std::uint32_t timeoutMs = 0;
    bool ignoreInhibitors = false;
    Delivery delivery;
    std::chrono::steady_clock::time_point armedAt;
    // Last state reported to the script.
    bool reportedIdle = false;
    // The compositor reported idle while a D-Bus inhibit suppressed it.
    bool idledWhileInhibited = false;
  };

  void arm(Watch& watch);
  static void handleIdled(Watch* watch);
  static void handleResumed(Watch* watch);
  void report(Watch& watch, bool idle);

  std::vector<std::unique_ptr<Watch>> m_watches;
  bool m_screenSaverInhibited = false;
};
