#include "compositors/bspwm/bspwm_workspace_backend.h"

#include <cassert>

int main() {
  BspwmWorkspaceBackend backend;
  assert(backend.parseState(R"({
    "focusedMonitorId": 1,
    "monitors": [
      {
        "id": 1,
        "name": "DP-1",
        "rectangle": {"x": 0, "y": 0, "width": 1920, "height": 1080},
        "focusedDesktopId": 10,
        "desktops": [
          {
            "id": 10,
            "name": "code",
            "focusedNodeId": 100,
            "root": {
              "id": 50,
              "firstChild": {"id": 100, "client": {
                "className": "Terminal", "state": "fullscreen", "urgent": false,
                "tiledRectangle": {"x": -25, "y": 20}
              }},
              "secondChild": {"id": 101, "hidden": true, "client": {
                "instanceName": "browser", "urgent": true, "state": "floating",
                "floatingRectangle": {"x": 120, "y": 50}
              }}
            }
          },
          {"id": 11, "name": "empty", "root": null}
        ]
      },
      {"id": 2, "name": "DP-2", "focusedDesktopId": 12, "desktops": [
        {"id": 12, "name": "other", "root": null}
      ]}
    ]
  })"));

  const auto workspaces = backend.all();
  assert(workspaces.size() == 3);
  assert(workspaces[0].name == "code" && workspaces[0].active && workspaces[0].occupied && workspaces[0].urgent);
  assert(workspaces[1].index == 2 && !workspaces[1].active && !workspaces[1].occupied);
  assert(workspaces[2].index == 1 && workspaces[2].active);
  assert(backend.focusedWindowId() == "0x00000064");
  assert(backend.isFocusedOutput("DP-1"));
  assert(backend.hasFullscreenToplevel());
  backend.setOutputGeometryResolver([](std::string_view name) -> std::optional<BspwmWorkspaceBackend::OutputGeometry> {
    if (name == "DP-1-alias") {
      return BspwmWorkspaceBackend::OutputGeometry{0, 0, 1920, 1080};
    }
    return std::nullopt;
  });
  assert(backend.isFocusedOutput("DP-1-alias"));
  assert(!backend.isFocusedOutput("DP-2"));
  std::vector<Workspace> selected;
  backend.apply(selected, "DP-1-alias");
  assert(selected.size() == 2 && selected.front().id == workspaces.front().id);
  backend.apply(selected, "DP-2");
  assert(selected.size() == 1 && selected.front().id == workspaces.back().id);
  backend.apply(selected, "disconnected");
  assert(selected.empty());
  const auto clients = backend.workspaceWindows("DP-1");
  assert(clients.size() == 2 && backend.workspaceWindows("DP-2").empty());
  assert(clients[0].workspaceKey == workspaces[0].id && clients[0].appId == "Terminal" && clients[0].x == -25);
  assert(clients[1].appId == "browser" && clients[1].x == 120 && clients[1].minimizeState->minimized);
  assert(backend.appIdsByWorkspace("DP-1").at(workspaces[0].id).size() == 2);
  assert(!backend.parseState(R"({"monitors": [{"id": -1}]})"));
  assert(backend.all().size() == 3 && backend.focusedWindowId() == "0x00000064");

  assert(backend.parseState(R"({"focusedMonitorId":2,"monitors":[
    {"id":1,"name":"DP-1","focusedDesktopId":10,"desktops":[{"id":10,"name":"code","root":null}]},
    {"id":2,"name":"DP-2","focusedDesktopId":12,"desktops":[
      {"id":12,"name":"other","focusedNodeId":101,"root":{"id":101,"hidden":false,"client":{"className":"browser"}}}
    ]}
  ]})"));
  assert(backend.workspaceWindows("DP-1").empty());
  assert(backend.findWindow("0x00000064") == nullptr);
  const auto* moved = backend.findWindow("0x00000065");
  assert(moved && moved->minimizeState && !moved->minimizeState->minimized);
  assert(backend.focusedWindowId() == "0x00000065" && !backend.hasFullscreenToplevel());
}
