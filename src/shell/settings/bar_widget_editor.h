#pragma once

#include "shell/settings/settings_registry.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class Flex;

namespace settings {

  class SettingsControlFactory;

  bool isBarWidgetListPath(const std::vector<std::string>& path);
  bool isFirstBarWidgetListPath(const std::vector<std::string>& path);

  // Lane selection tokens address a lane position as "<laneKey>#<index>".
  struct LaneSelectionToken {
    std::string_view laneKey;
    std::size_t index = 0;
  };

  std::string makeLaneSelectionToken(std::string_view laneKey, std::size_t index);
  // nullopt unless `token` is well-formed; `laneKey` views into `token`.
  std::optional<LaneSelectionToken> parseLaneSelectionToken(std::string_view token);
  // Drops the token addressing `removedIndex` in `laneKey` and shifts that lane's higher indices
  // down one. Tokens for other lanes are left alone.
  void reindexLaneSelectionAfterRemoval(
      std::vector<std::string>& selection, std::string_view laneKey, std::size_t removedIndex
  );

  void addBarWidgetLaneEditor(Flex& section, const SettingEntry& entry, SettingsControlFactory& factory);

  // Builds the bar-widget settings inspector for `factory.context().editingWidgetName` into `body`.
  // `laneListPath` is the first-lane bar-widget list path (e.g. {"bar", name, "start"}) used to resolve lane moves.
  void
  buildWidgetInspectorBody(Flex& body, const std::vector<std::string>& laneListPath, SettingsControlFactory& factory);
  // Builds the capsule-group style editor for `factory.context().editingCapsuleGroupId` into `body`.
  // `laneListPath` identifies the owning bar (path[1]).
  void buildCapsuleGroupBody(Flex& body, const std::vector<std::string>& laneListPath, SettingsControlFactory& factory);

} // namespace settings
