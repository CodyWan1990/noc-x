#pragma once

#include "compositors/workspace_backend.h"

#include <cstddef>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

class WorkspaceAlertService {
public:
  bool add(std::string_view token);
  bool clear(std::string_view token);
  void clearAll();

  bool contains(std::string_view token) const;
  bool empty() const noexcept;
  std::vector<std::string> tokens() const;

  void applyOverlay(std::vector<Workspace>& workspaces) const;
  std::size_t clearActive(const std::vector<Workspace>& workspaces);

  static bool isKnownWorkspaceToken(std::string_view token, const std::vector<Workspace>& workspaces);
  static std::optional<std::string>
  workspaceTokenForWindow(std::string_view windowId, const std::vector<WorkspaceWindowAssignment>& assignments);

private:
  bool isAlerted(const Workspace& workspace) const;

  std::set<std::string, std::less<>> m_alerts;
};
