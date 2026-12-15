#include "shell/smart_auto_hide.h"
#include "tests/test_check.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace {

  using shell::smart_auto_hide::OutputContent;
  using shell::smart_auto_hide::outputHasContent;
  using shell::smart_auto_hide::wantsPinnedVisible;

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

  OutputContent contentOf(std::vector<Workspace> workspaces, std::vector<WorkspaceWindowAssignment> assignments) {
    return OutputContent{
        .workspaces = std::move(workspaces),
        .assignments = std::move(assignments),
    };
  }

  void testEmptyWorkspaceHasNoContent() {
    const auto content = contentOf({workspace("1", "1", 1, true, false)}, {});
    TEST_CHECK(!outputHasContent(content));
    TEST_CHECK(wantsPinnedVisible(content));
  }

  void testWindowOnTheActiveWorkspaceIsContent() {
    const auto content = contentOf({workspace("1", "1", 1, true, true)}, {assignment("1")});
    TEST_CHECK(outputHasContent(content));
    TEST_CHECK(!wantsPinnedVisible(content));
  }

  void testWindowOnAnotherWorkspaceLeavesThisOneEmpty() {
    const auto content =
        contentOf({workspace("1", "1", 1, true, false), workspace("2", "2", 2, false, true)}, {assignment("2")});
    TEST_CHECK(!outputHasContent(content));
    TEST_CHECK(wantsPinnedVisible(content));
  }

  void testMinimizedWindowLeavesTheWorkspaceEmpty() {
    const auto content = contentOf({workspace("1", "1", 1, true, true)}, {assignment("1", true)});
    TEST_CHECK(!outputHasContent(content));
    TEST_CHECK(wantsPinnedVisible(content));
  }

  void testFallbackAndHotplug() {
    TEST_CHECK(outputHasContent(contentOf({workspace("1", "1", 1, true, true)}, {})));
    TEST_CHECK(wantsPinnedVisible(contentOf({}, {})));
  }

  void testOneVisibleWindowAmongMinimizedWindows() {
    const auto content =
        contentOf({workspace("0x01", "code", 1, true, true)}, {assignment("0x01", true), assignment("0x01")});
    TEST_CHECK(!wantsPinnedVisible(content));
  }

  void testNumberedWorkspaceNamesMatchTheirNumber() {
    const auto content = contentOf({workspace("1: web", "1: web", 0, true, true)}, {assignment("1")});
    TEST_CHECK(outputHasContent(content));
  }

  void testOutputWithoutAnActiveWorkspaceHasNoContent() {
    const auto content = contentOf({workspace("1", "1", 1, false, true)}, {assignment("1")});
    TEST_CHECK(!outputHasContent(content));
    TEST_CHECK(wantsPinnedVisible(content));
  }

} // namespace

int main() {
  testEmptyWorkspaceHasNoContent();
  testWindowOnTheActiveWorkspaceIsContent();
  testWindowOnAnotherWorkspaceLeavesThisOneEmpty();
  testMinimizedWindowLeavesTheWorkspaceEmpty();
  testFallbackAndHotplug();
  testOneVisibleWindowAmongMinimizedWindows();
  testOutputWithoutAnActiveWorkspaceHasNoContent();
  testNumberedWorkspaceNamesMatchTheirNumber();
  return 0;
}
