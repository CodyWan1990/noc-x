#pragma once

#include <cstdint>
#include <string>

struct WallpaperConfig;
struct WallpaperMonitorOverride;
struct DisplayOutput;
enum class ThemeMode : std::uint8_t;

namespace wallpaper {

  // Maps theme.mode=auto to the currently resolved light/dark appearance.
  ThemeMode effectiveThemeMode(ThemeMode mode, bool isLight) noexcept;

  const WallpaperMonitorOverride*
  findWallpaperMonitorOverride(const WallpaperConfig& config, const DisplayOutput& output);

  std::string resolveWallpaperDirectory(const WallpaperConfig& config, const DisplayOutput& output, ThemeMode mode);

  std::string resolveGlobalWallpaperDirectory(const WallpaperConfig& config, ThemeMode mode);

} // namespace wallpaper
