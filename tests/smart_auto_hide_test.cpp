// Smart auto-hide pins the bar or dock visible while the output has nothing on screen. An overlay is
// on screen without being a workspace member, so it has to count as content even though the active
// workspace stays empty.

#include "shell/smart_auto_hide.h"
#include "tests/test_check.h"

#include <cstdint>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

  using shell::smart_auto_hide::OutputContent;
  using shell::smart_auto_hide::outputHasContent;
  using shell::smart_auto_hide::wantsPinnedVisible;

  constexpr auto kAnyToplevel = [] { return std::optional<bool>{true}; };
  constexpr auto kNoToplevel = [] { return std::optional<bool>{false}; };
  constexpr auto kUnknownToplevel = [] { return std::optional<bool>{}; };

  Workspace workspace(std::string id, std::string name, std::uint32_t index, bool active, bool occupied) {
    return Workspace{
        .id = std::move(id),
        .name = std::move(name),
        .coordinates = {},
        .index = index,
        .active = active,
        .occupied = occupied,
    };
  }

  WorkspaceWindowAssignment assignment(std::string workspaceKey, bool minimized = false) {
    WorkspaceWindowAssignment entry{.windowId = "w1", .workspaceKey = std::move(workspaceKey)};
    if (minimized) {
      entry.minimizeState = WindowMinimizeState{.minimized = true, .minimizable = true};
    }
    return entry;
  }

  OutputContent contentOf(
      std::vector<Workspace> workspaces, std::vector<WorkspaceWindowAssignment> assignments,
      bool overlayPresented = false
  ) {
    return OutputContent{
        .workspaces = std::move(workspaces),
        .assignments = std::move(assignments),
        .overlayPresented = overlayPresented,
    };
  }

  void testEmptyWorkspaceHasNoContent() {
    const auto content = contentOf({workspace("1", "1", 1, true, false)}, {});
    TEST_CHECK(!outputHasContent(content, kAnyToplevel));
    TEST_CHECK(wantsPinnedVisible(content, false, kAnyToplevel));
  }

  void testWindowOnTheActiveWorkspaceIsContent() {
    const auto content = contentOf({workspace("1", "1", 1, true, true)}, {assignment("1")});
    TEST_CHECK(outputHasContent(content, kNoToplevel));
    TEST_CHECK(!wantsPinnedVisible(content, false, kNoToplevel));
  }

  void testWindowOnAnotherWorkspaceLeavesThisOneEmpty() {
    const auto content =
        contentOf({workspace("1", "1", 1, true, false), workspace("2", "2", 2, false, true)}, {assignment("2")});
    TEST_CHECK(!outputHasContent(content, kUnknownToplevel));
    TEST_CHECK(wantsPinnedVisible(content, false, kUnknownToplevel));
  }

  void testMinimizedWindowLeavesTheWorkspaceEmpty() {
    const auto content = contentOf({workspace("1", "1", 1, true, true)}, {assignment("1", true)});
    TEST_CHECK(!outputHasContent(content, kAnyToplevel));
    TEST_CHECK(wantsPinnedVisible(content, false, kAnyToplevel));
  }

  // A scratchpad floats over an otherwise empty workspace. Its members carry no workspace assignment,
  // so the overlay flag is the only evidence that something is on screen.
  void testPresentedOverlayHidesOnAnEmptyWorkspace() {
    const auto content = contentOf({workspace("1", "1", 1, true, false)}, {}, true);
    TEST_CHECK(outputHasContent(content, kAnyToplevel));
    TEST_CHECK(!wantsPinnedVisible(content, false, kAnyToplevel));
  }

  void testOverviewKeepsTheSurfaceVisible() {
    const auto content = contentOf({workspace("1", "1", 1, true, true)}, {assignment("1")}, true);
    TEST_CHECK(wantsPinnedVisible(content, true, kAnyToplevel));
  }

  void testToplevelFallbackWhenTheBackendPublishesNoAssignments() {
    const auto empty = contentOf({workspace("1", "1", 1, true, false)}, {});
    TEST_CHECK(!outputHasContent(empty, kNoToplevel));
    const auto occupied = contentOf({workspace("1", "1", 1, true, true)}, {});
    TEST_CHECK(outputHasContent(occupied, kAnyToplevel));
  }

  void testUnknownToplevelStateFallsBackToOccupancy() {
    TEST_CHECK(!outputHasContent(contentOf({workspace("1", "1", 1, true, false)}, {}), kUnknownToplevel));
    TEST_CHECK(outputHasContent(contentOf({workspace("1", "1", 1, true, true)}, {}), kUnknownToplevel));
  }

  void testOverlayWithoutAnActiveWorkspaceKeepsTheSurfaceVisible() {
    // Hotplug and transitions report no active workspace; an overlay flag alone must not move the surface.
    TEST_CHECK(!outputHasContent(contentOf({}, {}, true), kAnyToplevel));
    TEST_CHECK(wantsPinnedVisible(contentOf({}, {}, true), false, kAnyToplevel));
  }

  void testNumberedWorkspaceNamesMatchTheirNumber() {
    const auto content = contentOf({workspace("1: web", "1: web", 0, true, true)}, {assignment("1")});
    TEST_CHECK(outputHasContent(content, kNoToplevel));
  }

  void testOutputWithoutAnActiveWorkspaceHasNoContent() {
    const auto content = contentOf({workspace("1", "1", 1, false, true)}, {assignment("1")});
    TEST_CHECK(!outputHasContent(content, kAnyToplevel));
    TEST_CHECK(wantsPinnedVisible(content, false, kAnyToplevel));
  }

} // namespace

int main() {
  testEmptyWorkspaceHasNoContent();
  testWindowOnTheActiveWorkspaceIsContent();
  testWindowOnAnotherWorkspaceLeavesThisOneEmpty();
  testMinimizedWindowLeavesTheWorkspaceEmpty();
  testPresentedOverlayHidesOnAnEmptyWorkspace();
  testOverviewKeepsTheSurfaceVisible();
  testToplevelFallbackWhenTheBackendPublishesNoAssignments();
  testUnknownToplevelStateFallsBackToOccupancy();
  testOutputWithoutAnActiveWorkspaceHasNoContent();
  testOverlayWithoutAnActiveWorkspaceKeepsTheSurfaceVisible();
  testNumberedWorkspaceNamesMatchTheirNumber();
  return 0;
}
