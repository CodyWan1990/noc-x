#include "core/deferred_call.h"
#include "core/timer_manager.h"
#include "idle/idle_manager.h"
#include "idle/plugin_idle_watches.h"
#include "tests/test_check.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

  using namespace std::chrono_literals;
  struct Action {
    std::string behavior;
    IdleActionKind kind;
    std::string command;
    bool operator==(const Action&) const = default;
  };

  struct Fixture {
    std::chrono::steady_clock::time_point start;
    IdleManager idle;
    std::vector<Action> actions;
    std::function<void()> fadeComplete;
    int fadesEnded = 0;

    explicit Fixture(std::vector<IdleBehaviorConfig> behaviors, float fadeSeconds = 0.0F) {
      idle.initialize(
          [this](const std::string&, std::chrono::milliseconds, bool, std::function<void()> complete) {
            fadeComplete = std::move(complete);
          },
          [this](bool, bool) { ++fadesEnded; }
      );
      idle.setActionRunner([this](const IdleBehaviorConfig& behavior, const IdleActionRequest& action) {
        actions.push_back({behavior.name, action.kind, action.command});
        if (action.kind == IdleActionKind::Lock) {
          idle.setSessionLocked(true);
        }
        return true;
      });
      idle.reload(IdleConfig{.behaviors = std::move(behaviors), .preActionFadeSeconds = fadeSeconds});
      start = std::chrono::steady_clock::now();
    }

    void sync() {
      for (auto& callback : DeferredCall::takePending()) {
        callback();
      }
    }

    void sample(std::chrono::seconds elapsed, std::chrono::seconds idleTime) {
      idle.sampleIdle(start + elapsed, idleTime);
      sync();
    }

    void finishFade() {
      TEST_CHECK(fadeComplete);
      std::exchange(fadeComplete, {})();
      sync();
    }
  };

  void checkLockPreservesIdleActionsAndTimers() {
    Fixture fixture({
        {.name = "screen-off", .timeoutSeconds = 30, .action = "screen_off", .resumeCommand = "screen-resumed"},
        {.name = "lock", .timeoutSeconds = 45, .action = "lock"},
        {.name = "suspend", .timeoutSeconds = 90, .action = "suspend", .lockBeforeSuspend = false},
        {.name = "custom", .timeoutSeconds = 20, .action = "command", .command = "dim", .resumeCommand = "undim"},
    });
    fixture.sample(19s, 19s);
    TEST_CHECK(fixture.actions.empty());
    fixture.sample(20s, 20s);
    fixture.sample(30s, 30s);
    fixture.sample(45s, 45s);
    fixture.sample(89s, 89s);
    TEST_CHECK(
        fixture.actions
        == std::vector<Action>({
            {"custom", IdleActionKind::Command, "dim"},
            {"screen-off", IdleActionKind::ScreenOff, ""},
            {"lock", IdleActionKind::Lock, ""},
        })
    );
    fixture.sample(90s, 90s);
    fixture.sample(91s, 0s);
    TEST_CHECK(
        fixture.actions
        == std::vector<Action>({
            {"custom", IdleActionKind::Command, "dim"},
            {"screen-off", IdleActionKind::ScreenOff, ""},
            {"lock", IdleActionKind::Lock, ""},
            {"suspend", IdleActionKind::Suspend, ""},
            {"screen-off", IdleActionKind::ScreenOn, ""},
            {"screen-off", IdleActionKind::Command, "screen-resumed"},
            {"custom", IdleActionKind::Command, "undim"},
        })
    );
    fixture.idle.setSessionLocked(false);
    fixture.sync();
    TEST_CHECK(fixture.actions.size() == 7);
  }

  void checkLockedTimeouts() {
    Fixture fixture({
        {.name = "screen-off", .timeoutSeconds = 60, .action = "screen_off", .lockedTimeoutSeconds = 5},
        {.name = "unchanged",
         .timeoutSeconds = 30,
         .action = "command",
         .command = "unchanged",
         .lockedTimeoutSeconds = 30},
        {.name = "locked-only",
         .timeoutSeconds = 0,
         .action = "command",
         .command = "locked",
         .lockedTimeoutSeconds = 7},
    });
    fixture.sample(4s, 4s);
    fixture.idle.setSessionLocked(true);
    fixture.sample(5s, 5s);
    fixture.idle.setSessionLocked(true);
    fixture.sample(7s, 7s);
    fixture.sample(30s, 30s);
    fixture.idle.setSessionLocked(false);
    TEST_CHECK(
        fixture.actions
        == std::vector<Action>({
            {"screen-off", IdleActionKind::ScreenOff, ""},
            {"locked-only", IdleActionKind::Command, "locked"},
            {"unchanged", IdleActionKind::Command, "unchanged"},
            {"screen-off", IdleActionKind::ScreenOn, ""},
        })
    );
    fixture.sample(31s, 0s);
    fixture.sample(38s, 7s);
    TEST_CHECK(fixture.actions.size() == 4);
    fixture.sample(61s, 30s);
    TEST_CHECK(fixture.actions.back().command == "unchanged");
    fixture.sample(91s, 60s);
    TEST_CHECK(fixture.actions.back().kind == IdleActionKind::ScreenOff);
  }

  void checkAlreadyIdledUsesLockedTimeoutAfterResume() {
    Fixture fixture({
        {.name = "screen-off", .timeoutSeconds = 60, .action = "screen_off", .lockedTimeoutSeconds = 5},
    });
    fixture.sample(60s, 60s);
    fixture.idle.setSessionLocked(true);
    fixture.sample(61s, 61s);
    TEST_CHECK(fixture.actions.size() == 1);
    fixture.sample(62s, 0s);
    fixture.sample(67s, 5s);
    fixture.sample(68s, 0s);
    TEST_CHECK(
        fixture.actions
        == std::vector<Action>({
            {"screen-off", IdleActionKind::ScreenOff, ""},
            {"screen-off", IdleActionKind::ScreenOn, ""},
            {"screen-off", IdleActionKind::ScreenOff, ""},
            {"screen-off", IdleActionKind::ScreenOn, ""},
        })
    );
  }

  void checkLockDuringFade() {
    Fixture fixture(
        {
            {.name = "lock", .timeoutSeconds = 45, .action = "lock"},
            {.name = "screen-off", .timeoutSeconds = 60, .action = "screen_off", .lockedTimeoutSeconds = 5},
        },
        2.0F
    );
    fixture.sample(45s, 45s);
    fixture.sample(60s, 60s);
    fixture.finishFade();
    TEST_CHECK(fixture.fadesEnded == 1);
    TEST_CHECK(
        fixture.actions
        == std::vector<Action>({
            {"lock", IdleActionKind::Lock, ""},
            {"screen-off", IdleActionKind::ScreenOff, ""},
        })
    );
    fixture.sample(61s, 0s);
    TEST_CHECK(fixture.actions.back().kind == IdleActionKind::ScreenOn);
    fixture.sample(66s, 5s);
    TEST_CHECK(fixture.fadeComplete);
  }

  void checkLockDuringCancelledFade() {
    Fixture fixture(
        {
            {.name = "screen-off", .timeoutSeconds = 60, .action = "screen_off", .lockedTimeoutSeconds = 5},
        },
        2.0F
    );
    fixture.sample(60s, 60s);
    fixture.idle.setSessionLocked(true);
    fixture.sync();
    TEST_CHECK(fixture.fadesEnded == 0);
    fixture.sample(61s, 0s);
    TEST_CHECK(fixture.fadesEnded == 1);
    fixture.finishFade();
    TEST_CHECK(fixture.actions.empty());
    fixture.sample(66s, 5s);
    TEST_CHECK(fixture.fadeComplete);
  }

  void outlastInhibitReleaseDebounce(Fixture& fixture) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    TimerManager::instance().tick();
    fixture.sync();
  }

  void checkScreenSaverInhibitCancelsFadeAndRestartsAfterRelease() {
    Fixture fixture({{.name = "screen-off", .timeoutSeconds = 60, .action = "screen_off"}}, 2.0F);
    fixture.sample(60s, 60s);
    fixture.idle.setScreenSaverInhibitLocks(1);
    TEST_CHECK(fixture.fadesEnded == 1);

    // A renewal inside the debounce keeps the countdown instead of restarting it.
    fixture.idle.setScreenSaverInhibitLocks(0);
    fixture.idle.setScreenSaverInhibitLocks(1);
    outlastInhibitReleaseDebounce(fixture);
    fixture.sample(60s, 60s);
    TEST_CHECK(fixture.actions.empty());
    fixture.idle.setScreenSaverInhibitLocks(0);
    outlastInhibitReleaseDebounce(fixture);
    fixture.fadeComplete = {};
    fixture.sample(60s, 60s);
    TEST_CHECK(!fixture.fadeComplete);
    fixture.sample(65s, 65s);
    fixture.finishFade();
    TEST_CHECK(fixture.actions == std::vector<Action>({{"screen-off", IdleActionKind::ScreenOff, ""}}));
  }

  void checkSampledPluginIdle() {
    using namespace std::chrono_literals;
    PluginIdleWatches watches;
    std::vector<bool> changes;
    watches.watch(1, 1, 500, false, [&](bool idle) { changes.push_back(idle); });
    const auto now = std::chrono::steady_clock::now();
    watches.sampleIdle(now, 2s);
    TEST_CHECK(changes.empty());
    watches.sampleIdle(now + 1s, 3s);
    watches.sampleIdle(now + 2s, 4s);
    TEST_CHECK(changes == std::vector<bool>({true}));
    watches.setScreenSaverInhibited(true);
    watches.sampleIdle(now + 3s, 5s);
    TEST_CHECK(changes == std::vector<bool>({true, false}));
    watches.setScreenSaverInhibited(false);
    watches.sampleIdle(now + 4s, 6s);
    watches.sampleIdle(now + 5s, 0ms);
    TEST_CHECK(changes == std::vector<bool>({true, false, true, false}));
  }

} // namespace

int main() {
  checkSampledPluginIdle();
  checkLockPreservesIdleActionsAndTimers();
  checkLockedTimeouts();
  checkAlreadyIdledUsesLockedTimeoutAfterResume();
  checkLockDuringFade();
  checkLockDuringCancelledFade();
  checkScreenSaverInhibitCancelsFadeAndRestartsAfterRelease();
}
