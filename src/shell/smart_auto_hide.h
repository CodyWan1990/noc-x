#pragma once

#include "compositors/compositor_platform.h"
#include "compositors/workspace_backend.h"
#include "shell/switcher/window_switcher_membership.h"

#include <algorithm>
#include <vector>

namespace shell::smart_auto_hide {

  struct OutputContent {
    std::vector<Workspace> workspaces;
    std::vector<WorkspaceWindowAssignment> assignments;
  };

  [[nodiscard]] inline bool outputHasContent(const OutputContent& content) {
    const auto active =
        std::ranges::find_if(content.workspaces, [](const Workspace& workspace) { return workspace.active; });
    if (active == content.workspaces.end()) {
      // No reported active workspace (hotplug, transition): answer "empty", which keeps the surface
      // revealed instead of flapping.
      return false;
    }
    for (const auto& assignment : content.assignments) {
      if (assignment.minimizeState.has_value() && assignment.minimizeState->minimized) {
        continue;
      }
      if (switcher_membership::workspaceKeyMatchesAssignment(assignment.workspaceKey, *active)) {
        return true;
      }
    }
    return content.assignments.empty() && active->occupied;
  }

  [[nodiscard]] inline bool wantsPinnedVisible(const OutputContent& content) { return !outputHasContent(content); }

  [[nodiscard]] inline OutputContent outputContent(const CompositorPlatform& platform, const DisplayOutput& output) {
    return OutputContent{
        .workspaces = platform.workspaces(output),
        .assignments = platform.workspaceWindowAssignments(output.connectorName),
    };
  }

  [[nodiscard]] inline bool smartWantsPinnedVisible(const CompositorPlatform& platform, std::uint32_t outputId) {
    const auto* output = platform.findOutputById(outputId);
    if (!output) {
      return true;
    }
    return wantsPinnedVisible(outputContent(platform, *output));
  }

} // namespace shell::smart_auto_hide
