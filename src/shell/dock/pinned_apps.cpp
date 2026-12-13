#include "shell/dock/pinned_apps.h"

#include "core/log.h"
#include "system/app_identity.h"
#include "system/internal_app_metadata.h"

#include <algorithm>

namespace shell::dock::pinned_apps {
  namespace {

    constexpr Logger kLog("dock");

    const DesktopEntry* findPin(std::string_view id, const std::vector<DesktopEntry>& entries) {
      const auto exact = std::ranges::find(entries, id, &DesktopEntry::id);
      if (exact != entries.end()) {
        return exact->hidden || exact->noDisplay ? nullptr : &*exact;
      }
      return app_identity::findFlatpakAlias(id, entries);
    }

    DesktopEntry placeholderEntry(std::string_view pinnedId) {
      DesktopEntry placeholder;
      placeholder.id = std::string(pinnedId);
      placeholder.name = std::string(pinnedId);
      placeholder.nameLower = std::string(pinnedId);
      return placeholder;
    }

  } // namespace

  bool matchesEntry(const DesktopEntry& entry, std::string_view pinnedId) {
    if (pinnedId.empty()) {
      return false;
    }

    if (entry.id == pinnedId) {
      return true;
    }
    if (entry.origin != DesktopEntryOrigin::Flatpak) {
      return false;
    }
    const auto* match = findPin(pinnedId, desktopEntries());
    return match != nullptr && match->id == entry.id;
  }

  bool containsEntry(const std::vector<std::string>& pinned, const DesktopEntry& entry) {
    return std::ranges::any_of(pinned, [&](const std::string& pinnedId) { return matchesEntry(entry, pinnedId); });
  }

  void removeEntry(std::vector<std::string>& pinned, const DesktopEntry& entry) {
    std::erase_if(pinned, [&](const std::string& pinnedId) { return matchesEntry(entry, pinnedId); });
  }

  std::vector<DesktopEntry> resolveEntries(const std::vector<std::string>& pinned) {
    std::vector<DesktopEntry> resolved;
    resolved.reserve(pinned.size());

    const auto& entries = desktopEntries();
    for (const auto& pinnedId : pinned) {
      const auto* match = findPin(pinnedId, entries);
      if (match == nullptr) {
        kLog.debug("pinned app not found: {}", pinnedId);
      }
      DesktopEntry entry = match != nullptr ? *match : placeholderEntry(pinnedId);
      internal_apps::applyMetadataToDesktopEntry(entry);
      resolved.push_back(std::move(entry));
    }

    return resolved;
  }

} // namespace shell::dock::pinned_apps
