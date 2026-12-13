#include "shell/lockscreen/lock_screen.h"

#include "config/config_service.h"
#include "core/log.h"
#include "x11/x11_connection.h"

#include <utility>

void LockScreen::initialize(x11::Connection& connection, const ConfigService& config) {
  m_connection = &connection;
  m_config = &config;
}

void LockScreen::setSessionHooks(
    std::function<void()> onLocked, std::function<void()> onUnlocked, std::function<void()> onLockAborted
) {
  m_onSessionLocked = std::move(onLocked);
  m_onSessionUnlocked = std::move(onUnlocked);
  m_onLockAborted = std::move(onLockAborted);
}

bool LockScreen::lock() {
  if (m_locked) {
    return true;
  }
  if (m_connection && m_config->isLockScreenEnabled()) {
    if (m_connection->lockSession([this] {
          m_locked = false;
          if (m_onSessionUnlocked) {
            m_onSessionUnlocked();
          }
        })) {
      m_locked = true;
      if (m_onSessionLocked) {
        m_onSessionLocked();
      }
      return true;
    }
    constexpr Logger kLog("lockscreen");
    kLog.warn("could not confirm the X11 session lock with i3lock");
  }
  if (m_onLockAborted) {
    m_onLockAborted();
  }
  return false;
}
