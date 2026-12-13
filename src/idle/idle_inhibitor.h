#pragma once

#include <functional>

namespace x11 {
  class Connection;
}
class IpcService;
class LogindService;

class IdleInhibitor {
public:
  using ChangeCallback = std::function<void()>;
  using StateFeedbackCallback = std::function<void(bool enabled)>;

  IdleInhibitor();
  ~IdleInhibitor();

  IdleInhibitor(const IdleInhibitor&) = delete;
  IdleInhibitor& operator=(const IdleInhibitor&) = delete;

  void initialize(x11::Connection& connection);
  void setLogindService(LogindService* logind);
  void toggle();
  void setEnabled(bool enabled);
  bool enabled() const noexcept { return m_enabled; }
  bool available() const noexcept;
  void setChangeCallback(ChangeCallback callback);

  void registerIpc(IpcService& ipc, const StateFeedbackCallback& stateFeedback = {});

private:
  x11::Connection* m_connection = nullptr;
  LogindService* m_logind = nullptr;
  ChangeCallback m_changeCallback;
  bool m_enabled = false;
};
