#pragma once

#include "system/desktop_entry.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class CompositorPlatform;
struct DockConfig;
struct ToplevelIconPixels;
struct ToplevelInfo;
struct OutputHandle;

namespace shell::dock {

  struct DockItemModel {
    DesktopEntry entry;
    std::string idLower;
    std::string startupWmClassLower;
    // Compositor app id + WM class used to find windows (matches taskbar policy).
    std::string windowLookupIdLower;
    std::string windowLookupWmClassLower;
    std::string customIconName;
    std::shared_ptr<const ToplevelIconPixels> customIconPixels;
    bool running = false;
    bool active = false;
    std::size_t instanceCount = 0;
    std::size_t minimizedCount = 0;
    bool allMinimized = false;
  };

  struct DockSnapshot {
    OutputHandle* output = nullptr;
    OutputHandle* filterOutput = nullptr;
    std::string activeAppIdLower;
    std::vector<DockItemModel> items;
    std::uint64_t sourceSerial = 0;
  };

  struct DockModelDependencies {
    CompositorPlatform& platform;
    const DockConfig& config;
    OutputHandle* output = nullptr;
    const std::string& globalActiveIdLower;
    const std::vector<DesktopEntry>& pinnedEntries;
    std::uint64_t sourceSerial = 0;
  };

  OutputHandle* dockFilterOutput(const DockConfig& cfg, OutputHandle* instanceOutput);
  std::string currentActiveEntryIdLower(const CompositorPlatform& platform);
  bool refreshPinnedAppsIfNeeded(
      const DockConfig& cfg, std::vector<std::string>& lastPinnedConfig, std::vector<DesktopEntry>& pinnedEntries,
      std::uint64_t& modelSerial, std::uint64_t& entriesVersion
  );
  DockSnapshot buildDockSnapshot(DockModelDependencies deps);
  // Keeps unpinned running items in their previous order and appends new ones; pinned items stay in config order.
  void keepRunningItemOrder(const DockSnapshot& previous, DockSnapshot& next, std::size_t pinnedCount);
  bool sameDockItemSet(const DockSnapshot& a, const DockSnapshot& b);
  std::vector<ToplevelInfo>
  windowsForDockItem(CompositorPlatform& platform, const DockItemModel& item, OutputHandle* outputFilter);
  std::vector<ToplevelInfo> windowsForDockItem(
      CompositorPlatform& platform, std::string_view idLower, std::string_view wmClassLower, OutputHandle* outputFilter
  );

} // namespace shell::dock
