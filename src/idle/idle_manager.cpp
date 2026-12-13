#include "idle/idle_manager.h"

#include "config/config_types.h"
#include "core/deferred_call.h"
#include "core/log.h"
#include "x11/x11_connection.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>
#include <utility>

namespace {

  constexpr Logger kLog("idle");

  constexpr std::uint32_t kHeartbeatTimeoutMs = 1000;
  constexpr double kMaxIdleTimeoutMs = static_cast<double>(std::numeric_limits<std::uint32_t>::max());

  /// Browsers renew their screensaver inhibit during long playback by dropping it and immediately
  /// taking a new one (Firefox, roughly once a minute, with gaps measured at 370-660ms). Treating such
  /// a gap as a release would restart every idle countdown on each renewal, so a release has to outlive
  /// this window. Kept just above the observed gaps: it is added latency on every genuine pause, and
  /// letting a renewal slip through only costs a countdown restart that playback would suppress anyway.
  constexpr auto kInhibitReleaseDebounce = std::chrono::milliseconds(1000);

  std::uint32_t timeoutSecondsToMilliseconds(double timeoutSeconds) {
    const double timeoutMs = std::clamp(std::ceil(timeoutSeconds * 1000.0), 1.0, kMaxIdleTimeoutMs);
    return static_cast<std::uint32_t>(timeoutMs);
  }

} // namespace

IdleManager::IdleManager() = default;

IdleManager::~IdleManager() { clearBehaviors(); }

bool IdleManager::initialize(x11::Connection& display, GraceBeginCallback onBegin, GraceEndCallback onEnd) {
  if (!display.idleTime()) {
    kLog.warn("X11 idle time unavailable");
    return false;
  }
  initialize(std::move(onBegin), std::move(onEnd));
  m_idlePoll.startRepeating(std::chrono::milliseconds(250), [this, &display] {
    if (const auto idle = display.idleTime()) {
      sampleIdle(std::chrono::steady_clock::now(), std::chrono::milliseconds(*idle));
    }
  });
  return true;
}

void IdleManager::initialize(GraceBeginCallback onBegin, GraceEndCallback onEnd) {
  m_onGraceBegin = std::move(onBegin);
  m_onGraceEnd = std::move(onEnd);
  m_lastActivity = std::chrono::steady_clock::now();
}

void IdleManager::sampleIdle(std::chrono::steady_clock::time_point now, std::chrono::milliseconds idle) {
  if (m_idleSample) {
    m_idleSample(now, idle);
  }
  const auto activity = now - idle;
  if (activity > m_lastActivity + std::chrono::milliseconds(10)) {
    m_lastActivity = activity;
    if (m_heartbeatCompositorIdle) {
      m_heartbeatCompositorIdle = false;
      notifyLiveIdleChanged();
    }
    for (auto& behavior : m_behaviors) {
      handleResumed(*behavior);
    }
  }
  const auto elapsed = now - m_lastActivity;
  if (!m_heartbeatCompositorIdle && elapsed >= std::chrono::milliseconds(kHeartbeatTimeoutMs)) {
    m_heartbeatCompositorIdle = true;
    m_heartbeatIdleSince = m_lastActivity;
    if (!screenSaverInhibited()) {
      notifyLiveIdleChanged();
    }
  }
  if (!screenSaverInhibited()) {
    for (auto& behavior : m_behaviors) {
      if (behavior->timeoutMs && elapsed >= std::chrono::milliseconds(behavior->timeoutMs)) {
        handleIdled(*behavior);
      }
    }
  }
}

void IdleManager::setActionRunner(ActionRunner runner) { m_actionRunner = std::move(runner); }

void IdleManager::setLiveIdleChangeCallback(std::function<void()> callback) {
  m_onLiveIdleChange = std::move(callback);
}

void IdleManager::notifyLiveIdleChanged() {
  if (m_onLiveIdleChange) {
    m_onLiveIdleChange();
  }
}

void IdleManager::setScreenSaverInhibitLocks(std::int64_t locks) {
  const std::int64_t next = std::max<std::int64_t>(0, locks);
  if (m_screenSaverInhibitLocks == next) {
    return;
  }
  const bool wasInhibited = screenSaverInhibited();
  m_screenSaverInhibitLocks = next;

  if (m_screenSaverInhibitLocks > 0) {
    if (m_inhibitReleasePending) {
      kLog.debug("screensaver inhibit renewed within debounce; idle countdowns kept running");
      m_inhibitReleasePending = false;
      m_inhibitReleaseTimer.stop();
    }
    if (!wasInhibited) {
      // Playback started mid-fade: abort it rather than blanking the screen over a fresh video. The
      // cancelled behaviors return to Waiting and are re-armed when the inhibit is released.
      cancelActiveGrace(true);
      if (m_heartbeatCompositorIdle) {
        notifyLiveIdleChanged();
      }
    }
    return;
  }

  if (!wasInhibited || m_inhibitReleasePending) {
    return;
  }
  m_inhibitReleasePending = true;
  m_inhibitReleaseTimer.start(kInhibitReleaseDebounce, [this] { applyScreenSaverInhibitRelease(); });
}

void IdleManager::applyScreenSaverInhibitRelease() {
  if (!m_inhibitReleasePending) {
    return;
  }
  m_inhibitReleasePending = false;
  if (m_screenSaverInhibitLocks > 0) {
    return;
  }

  // Completed actions still wait for real input before resuming.
  kLog.debug("screensaver inhibit released; restarting idle countdowns");
  m_lastActivity = std::chrono::steady_clock::now();
  for (auto& behavior : m_behaviors) {
    if (behavior->phase == BehaviorPhase::Waiting) {
      resetBehavior(*behavior);
    }
  }

  // The heartbeat keeps tracking the compositor while inhibited; count live idle from the release so
  // it matches the restarted countdowns.
  if (m_heartbeatCompositorIdle) {
    m_heartbeatIdleSince = std::chrono::steady_clock::now() - std::chrono::milliseconds(kHeartbeatTimeoutMs);
    notifyLiveIdleChanged();
  }
}

void IdleManager::setSessionLocked(bool locked) {
  if (m_sessionLocked == locked) {
    return;
  }
  m_sessionLocked = locked;
  if (!locked) {
    m_lastActivity = std::chrono::steady_clock::now();
    resetBehaviors();
    return;
  }

  // Completed actions retain their effects and resume listeners; fades finish on their current schedule.
  for (auto& behavior : m_behaviors) {
    syncTimeout(*behavior);
  }
}

double IdleManager::effectiveTimeoutSeconds(const IdleBehaviorConfig& config) const {
  if (m_sessionLocked && std::isfinite(config.lockedTimeoutSeconds) && config.lockedTimeoutSeconds > 0.0) {
    return config.lockedTimeoutSeconds;
  }
  return config.timeoutSeconds;
}

std::uint32_t IdleManager::effectiveTimeoutMilliseconds(const IdleBehaviorConfig& config) const {
  const double timeout = effectiveTimeoutSeconds(config);
  if (!config.enabled || !std::isfinite(timeout) || timeout <= 0.0) {
    return 0;
  }
  return timeoutSecondsToMilliseconds(timeout);
}

void IdleManager::reload(const IdleConfig& config) {
  clearBehaviors();
  m_idleConfig = config;
  m_lastActivity = std::chrono::steady_clock::now();
  for (const auto& behavior : config.behaviors) {
    createBehavior(behavior);
  }
  m_heartbeatCompositorIdle = false;
}

std::int64_t IdleManager::liveIdleSeconds() const noexcept {
  if (!m_heartbeatCompositorIdle || screenSaverInhibited()) {
    return 0;
  }
  const auto elapsed = std::chrono::steady_clock::now() - m_heartbeatIdleSince;
  return std::max<std::int64_t>(1, std::chrono::duration_cast<std::chrono::seconds>(elapsed).count());
}

void IdleManager::clearBehaviors() {
  cancelActiveGrace(false);
  m_behaviors.clear();
}

void IdleManager::resetBehavior(BehaviorState& behavior) {
  if (behavior.phase == BehaviorPhase::Idled) {
    runResumeBehavior(behavior);
  }
  behavior.phase = BehaviorPhase::Waiting;
  behavior.timeoutMs = effectiveTimeoutMilliseconds(behavior.config);
}

void IdleManager::syncTimeout(BehaviorState& behavior) {
  if (behavior.phase == BehaviorPhase::Waiting && behavior.timeoutMs != effectiveTimeoutMilliseconds(behavior.config)) {
    resetBehavior(behavior);
  }
}

void IdleManager::resetBehaviors() {
  cancelActiveGrace(false);
  for (auto& behavior : m_behaviors) {
    resetBehavior(*behavior);
  }
  kLog.debug("idle timers restarted");
}

void IdleManager::createBehavior(const IdleBehaviorConfig& config) {
  if (!config.enabled) {
    return;
  }
  if (!std::isfinite(config.timeoutSeconds) || config.timeoutSeconds < 0.0) {
    kLog.warn("idle behavior '{}' ignored: timeout must be >= 0 seconds", config.name);
    return;
  }
  if (!std::isfinite(config.lockedTimeoutSeconds) || config.lockedTimeoutSeconds < 0.0) {
    kLog.warn("idle behavior '{}' ignored: locked timeout must be >= 0 seconds", config.name);
    return;
  }
  if (config.timeoutSeconds == 0.0 && config.lockedTimeoutSeconds == 0.0) {
    kLog.debug("idle behavior '{}' disabled by zero timeout", config.name);
    return;
  }
  const ResolvedIdleBehavior resolved = resolveIdleBehaviorActions(config);
  if (resolved.idleAction.kind == IdleActionKind::None) {
    kLog.warn("idle behavior '{}' ignored: needs an action", config.name);
    return;
  }

  auto behavior = std::make_unique<BehaviorState>();
  behavior->config = config;
  resetBehavior(*behavior);
  kLog.info(
      "registered idle behavior '{}' timeout={}s locked_timeout={}s", config.name, config.timeoutSeconds,
      config.lockedTimeoutSeconds
  );
  m_behaviors.push_back(std::move(behavior));
}

bool IdleManager::runBehavior(BehaviorState& behavior) {
  const ResolvedIdleBehavior resolved = resolveIdleBehaviorActions(behavior.config);
  const bool ok = runAction(behavior.config, resolved.idleAction);
  if (!ok) {
    kLog.warn("idle behavior '{}' action failed", behavior.config.name);
  }
  return ok;
}

void IdleManager::runResumeBehavior(BehaviorState& behavior) {
  const ResolvedIdleBehavior resolved = resolveIdleBehaviorActions(behavior.config);
  if (resolved.resumeAction.kind != IdleActionKind::None && !runAction(behavior.config, resolved.resumeAction)) {
    kLog.warn("idle behavior '{}' native resume action failed", behavior.config.name);
  }
  if (!resolved.resumeCommand.empty()
      && !runAction(
          behavior.config, IdleActionRequest{.kind = IdleActionKind::Command, .command = resolved.resumeCommand}
      )) {
    kLog.warn("idle behavior '{}' resume command failed", behavior.config.name);
  }
}

bool IdleManager::runAction(const IdleBehaviorConfig& behavior, const IdleActionRequest& action) const {
  if (action.kind == IdleActionKind::None) {
    return true;
  }
  if (!m_actionRunner) {
    return false;
  }
  return m_actionRunner(behavior, action);
}

void IdleManager::cancelActiveGrace(bool userCancelled) {
  if (!hasActiveGrace()) {
    return;
  }
  const bool willLockSession = m_activeGraceWillLock;
  for (auto* behavior : m_graceBehaviors) {
    if (behavior != nullptr) {
      behavior->phase = BehaviorPhase::Waiting;
    }
  }
  m_graceBehaviors.clear();
  m_activeGraceWillLock = false;
  m_graceFallbackTimer.stop();
  ++m_graceGeneration;
  if (m_onGraceEnd) {
    m_onGraceEnd(userCancelled, willLockSession);
  }
}

void IdleManager::graceFadeComplete() {
  if (!hasActiveGrace()) {
    return;
  }
  auto behaviors = std::move(m_graceBehaviors);
  m_graceBehaviors.clear();
  m_graceFallbackTimer.stop();

  // End grace (and tear down the overlay) before idle actions. Suspend can freeze the process
  // before a deferred hide runs, leaving the opaque layer surface stuck after resume.
  bool willDispatchLockAction = false;
  for (auto* behavior : behaviors) {
    if (behavior == nullptr || behavior->phase != BehaviorPhase::Fading) {
      continue;
    }
    const IdleActionKind idleKind = resolveIdleBehaviorActions(behavior->config).idleAction.kind;
    if (idleKind == IdleActionKind::Lock || idleKind == IdleActionKind::LockAndSuspend) {
      willDispatchLockAction = true;
    }
  }
  m_activeGraceWillLock = false;
  if (m_onGraceEnd) {
    m_onGraceEnd(false, willDispatchLockAction);
  }

  for (auto* behavior : behaviors) {
    if (behavior == nullptr || behavior->phase != BehaviorPhase::Fading) {
      continue;
    }
    behavior->phase = BehaviorPhase::Idled;
    kLog.info("idle behavior '{}' triggered after pre-action fade", behavior->config.name);
    runBehavior(*behavior);
  }
}

void IdleManager::joinActiveGrace(BehaviorState& behavior) {
  if (std::ranges::contains(m_graceBehaviors, &behavior)) {
    return;
  }
  const IdleActionKind idleKind = resolveIdleBehaviorActions(behavior.config).idleAction.kind;
  if (idleKind == IdleActionKind::Lock || idleKind == IdleActionKind::LockAndSuspend) {
    m_activeGraceWillLock = true;
  }
  behavior.phase = BehaviorPhase::Fading;
  m_graceBehaviors.push_back(&behavior);
}

void IdleManager::handleIdled(BehaviorState& behavior) {
  if (behavior.phase != BehaviorPhase::Waiting) {
    return;
  }

  const float fadeSec = m_idleConfig.preActionFadeSeconds;
  if (fadeSec > 0.0005F) {
    assert(m_onGraceBegin);
    if (hasActiveGrace()) {
      joinActiveGrace(behavior);
      kLog.info("idle behavior '{}' joined active pre-action fade", behavior.config.name);
      return;
    }

    const int fadeMs = static_cast<int>(std::lround(static_cast<double>(fadeSec) * 1000.0));
    const auto fade = std::chrono::milliseconds(std::clamp(fadeMs, 1, 600000));
    kLog.info("idle behavior '{}' pre-action fade {}ms", behavior.config.name, fade.count());
    const IdleActionKind idleKind = resolveIdleBehaviorActions(behavior.config).idleAction.kind;
    const bool willLockSession = idleKind == IdleActionKind::Lock || idleKind == IdleActionKind::LockAndSuspend;
    joinActiveGrace(behavior);
    const std::uint64_t generation = ++m_graceGeneration;
    m_graceFallbackTimer.start(fade + std::chrono::milliseconds(250), [this, generation] {
      if (m_graceGeneration != generation || !hasActiveGrace()) {
        return;
      }
      kLog.debug("idle pre-action fade fallback completed");
      graceFadeComplete();
    });
    m_onGraceBegin(behavior.config.name, fade, willLockSession, [ptr = this, generation] {
      DeferredCall::callLater([ptr, generation] {
        if (ptr->m_graceGeneration != generation || !ptr->hasActiveGrace()) {
          return;
        }
        ptr->graceFadeComplete();
      });
    });
    return;
  }

  behavior.phase = BehaviorPhase::Idled;
  kLog.info("idle behavior '{}' triggered", behavior.config.name);
  runBehavior(behavior);
}

void IdleManager::handleResumed(BehaviorState& behavior) {
  if (behavior.phase == BehaviorPhase::Fading) {
    kLog.info("idle behavior '{}' pre-action fade cancelled (user active)", behavior.config.name);
    cancelActiveGrace(true);
    for (auto& pending : m_behaviors) {
      syncTimeout(*pending);
    }
    return;
  }

  if (behavior.phase != BehaviorPhase::Idled) {
    return;
  }

  behavior.phase = BehaviorPhase::Waiting;
  kLog.info("idle behavior '{}' resumed", behavior.config.name);
  runResumeBehavior(behavior);
  syncTimeout(behavior);
}
