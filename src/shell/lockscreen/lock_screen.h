#pragma once

#include <functional>

class ConfigService;
namespace x11 {
  class Connection;
}

class LockScreen {
public:
  void initialize(x11::Connection& connection, const ConfigService& config);
  void setSessionHooks(
      std::function<void()> onLocked, std::function<void()> onUnlocked, std::function<void()> onLockAborted
  );

  bool lock();
  bool isActive() const noexcept { return m_locked; }

private:
  x11::Connection* m_connection = nullptr;
  const ConfigService* m_config = nullptr;
  bool m_locked = false;
  std::function<void()> m_onSessionLocked;
  std::function<void()> m_onSessionUnlocked;
  std::function<void()> m_onLockAborted;
};
