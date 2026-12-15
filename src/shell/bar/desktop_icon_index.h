#pragma once

#include "system/icon_resolver.h"

#include <cstdint>
#include <string>
#include <unordered_map>

class DesktopIconIndex {
public:
  DesktopIconIndex() { rebuild(); }
  bool refresh();
  std::string resolve(const std::string& appId, int size);

private:
  void rebuild();
  IconResolver m_iconResolver;
  std::unordered_map<std::string, std::string> m_appIcons;
  std::uint64_t m_desktopEntriesVersion = 0;
};
