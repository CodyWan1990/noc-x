#pragma once

#include "display/input_events.h"

class LockKeysService;
class OsdOverlay;

class LockKeysOsd {
public:
  void bindOverlay(OsdOverlay& overlay);
  void primeFromService(const LockKeysService& service);
  void onLockKeysChanged(const InputSeat::LockKeysState& previous, const InputSeat::LockKeysState& current);

private:
  OsdOverlay* m_overlay = nullptr;
  InputSeat::LockKeysState m_lastState;
  bool m_hasState = false;
};
