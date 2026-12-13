#pragma once

#include "display/input_events.h"

#include <chrono>
#include <functional>
#include <optional>
#include <vector>

class DisplayConnection;

class LockKeysService {
public:
  using LockKeysState = InputSeat::LockKeysState;
  using ChangeCallback = std::function<void(const LockKeysState& previous, const LockKeysState& current)>;

  explicit LockKeysService(DisplayConnection& displayConnection);
  ~LockKeysService();
  LockKeysService(const LockKeysService&) = delete;
  LockKeysService& operator=(const LockKeysService&) = delete;

  LockKeysState state() const noexcept;
  void setChangeCallback(ChangeCallback callback);
  int pollTimeoutMs() const;
  void dispatchPoll();
  void refreshNow();

private:
  LockKeysState readCurrentState();
  std::optional<LockKeysState> readCachedSysfsState();
  void discoverSysfsLeds();
  bool hasCachedSysfsLeds() const noexcept;
  void closeSysfsLeds() noexcept;

  DisplayConnection& m_displayConnection;
  LockKeysState m_state;
  bool m_hasState = false;
  // Deadline for retrying discovery while no LED devices have been found.
  std::chrono::steady_clock::time_point m_nextDiscoveryAttemptAt;
  int m_sysfsReadFailures = 0;
  std::chrono::steady_clock::time_point m_nextRefreshAt;
  ChangeCallback m_changeCallback;
  // Open LED brightness files, re-read on every poll.
  std::vector<int> m_capsLockFds;
  std::vector<int> m_numLockFds;
  std::vector<int> m_scrollLockFds;
};
