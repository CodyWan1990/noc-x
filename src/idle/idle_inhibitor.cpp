#include "idle/idle_inhibitor.h"

#include "core/log.h"
#include "dbus/logind/logind_service.h"
#include "ipc/ipc_service.h"
#include "x11/x11_connection.h"

namespace {

  constexpr Logger kLog("idle");

} // namespace

IdleInhibitor::IdleInhibitor() = default;

IdleInhibitor::~IdleInhibitor() {
  if (m_enabled && m_logind) {
    m_logind->releaseIdleInhibit();
  }
}

void IdleInhibitor::initialize(x11::Connection& connection) { m_connection = &connection; }

void IdleInhibitor::setLogindService(LogindService* logind) { m_logind = logind; }

bool IdleInhibitor::available() const noexcept {
  return m_connection != nullptr || (m_logind != nullptr && m_logind->supportsIdleInhibit());
}

void IdleInhibitor::toggle() { setEnabled(!m_enabled); }

void IdleInhibitor::setEnabled(bool enabled) {
  if (m_enabled == enabled) {
    return;
  }

  m_enabled = enabled;
  if (m_connection) {
    m_connection->inhibitIdle(enabled);
  }
  if (m_logind && m_logind->supportsIdleInhibit()) {
    if (enabled) {
      if (!m_logind->acquireIdleInhibit()) {
        kLog.warn("failed to acquire logind idle inhibitor");
      }
    } else {
      m_logind->releaseIdleInhibit();
    }
  }
  if (m_changeCallback) {
    m_changeCallback();
  }
}

void IdleInhibitor::setChangeCallback(ChangeCallback callback) { m_changeCallback = std::move(callback); }

void IdleInhibitor::registerIpc(IpcService& ipc, const StateFeedbackCallback& stateFeedback) {
  ipc.bind(noctalia::cli::msg::caffeineEnable, [this, stateFeedback](const std::string&) -> std::string {
    if (!available()) {
      return "error: caffeine protocol unavailable\n";
    }
    if (m_enabled) {
      return "ok\n";
    }
    setEnabled(true);
    if (stateFeedback) {
      stateFeedback(true);
    }
    return "ok\n";
  });

  ipc.bind(noctalia::cli::msg::caffeineDisable, [this, stateFeedback](const std::string&) -> std::string {
    if (!available()) {
      return "error: caffeine protocol unavailable\n";
    }
    if (!m_enabled) {
      return "ok\n";
    }
    setEnabled(false);
    if (stateFeedback) {
      stateFeedback(false);
    }
    return "ok\n";
  });

  ipc.bind(noctalia::cli::msg::caffeineToggle, [this, stateFeedback](const std::string&) -> std::string {
    if (!available()) {
      return "error: caffeine protocol unavailable\n";
    }
    const bool nextState = !m_enabled;
    setEnabled(nextState);
    if (stateFeedback) {
      stateFeedback(nextState);
    }
    return "ok\n";
  });
}
