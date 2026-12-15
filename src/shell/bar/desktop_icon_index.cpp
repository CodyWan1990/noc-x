#include "shell/bar/desktop_icon_index.h"

#include "system/app_identity.h"
#include "system/desktop_entry.h"
#include "system/internal_app_metadata.h"
#include "util/string_utils.h"

#include <string_view>

bool DesktopIconIndex::refresh() {
  if (desktopEntriesVersion() == m_desktopEntriesVersion) {
    return false;
  }
  rebuild();
  return true;
}

void DesktopIconIndex::rebuild() {
  m_appIcons.clear();
  auto addIndexKey = [this](std::string_view key, const std::string& icon) {
    if (key.empty() || icon.empty()) {
      return;
    }
    m_appIcons.try_emplace(std::string{key}, icon);
    m_appIcons.try_emplace(StringUtils::toLower(key), icon);
  };

  const auto& entries = desktopEntries();
  for (const auto& entry : entries) {
    if (entry.id.empty() || entry.icon.empty()) {
      continue;
    }

    addIndexKey(entry.id, entry.icon);
    if (const auto dot = entry.id.rfind('.'); dot != std::string::npos && dot + 1 < entry.id.size()) {
      addIndexKey(entry.id.substr(dot + 1), entry.icon);
    }
    // Common packaging suffixes in desktop IDs (e.g. vesktop-bin.desktop).
    if (const auto dash = entry.id.rfind('-'); dash != std::string::npos && dash + 1 < entry.id.size()) {
      const std::string suffix = entry.id.substr(dash + 1);
      if (suffix == "bin" || suffix == "desktop") {
        addIndexKey(entry.id.substr(0, dash), entry.icon);
      }
    }
    addIndexKey(entry.startupWmClass, entry.icon);
  }
  m_desktopEntriesVersion = desktopEntriesVersion();
}

std::string DesktopIconIndex::resolve(const std::string& appId, int size) {
  if (appId.empty()) {
    return {};
  }
  if (const auto internal = internal_apps::metadataForAppId(appId)) {
    return internal->iconPath;
  }
  if (const auto entry = app_identity::findDesktopEntry(appId, desktopEntries()); entry && !entry->icon.empty()) {
    const auto& path = m_iconResolver.resolve(entry->icon, size);
    if (!path.empty()) {
      return path;
    }
  }

  const auto lookup = [this, size](const std::string& key) -> std::string {
    const auto it = m_appIcons.find(key);
    return it == m_appIcons.end() ? std::string{} : m_iconResolver.resolve(it->second, size);
  };
  if (auto path = lookup(appId); !path.empty()) {
    return path;
  }
  if (auto path = lookup(StringUtils::toLower(appId)); !path.empty()) {
    return path;
  }
  if (const auto slash = appId.find_last_of('/'); slash != std::string::npos && slash + 1 < appId.size()) {
    if (auto path = lookup(appId.substr(slash + 1)); !path.empty()) {
      return path;
    }
  }
  return m_iconResolver.resolve(appId, size);
}
