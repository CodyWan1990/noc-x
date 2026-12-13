#include "idle/plugin_idle_watches.h"

#include <utility>

void PluginIdleWatches::setScreenSaverInhibited(bool inhibited) {
  if (m_screenSaverInhibited == inhibited) {
    return;
  }
  m_screenSaverInhibited = inhibited;
  for (auto& watch : m_watches) {
    if (watch->ignoreInhibitors) {
      continue;
    }
    if (inhibited && watch->reportedIdle) {
      watch->idledWhileInhibited = true;
      report(*watch, false);
    } else if (!inhibited && watch->idledWhileInhibited) {
      arm(*watch);
    }
  }
}

void PluginIdleWatches::watch(
    std::uint64_t hostId, int watchId, std::uint32_t timeoutMs, bool ignoreInhibitors, Delivery delivery
) {
  unwatch(hostId, watchId);
  auto watch = std::make_unique<Watch>();
  watch->owner = this;
  watch->hostId = hostId;
  watch->watchId = watchId;
  watch->timeoutMs = timeoutMs;
  watch->ignoreInhibitors = ignoreInhibitors;
  watch->delivery = std::move(delivery);
  arm(*watch);
  m_watches.push_back(std::move(watch));
}

void PluginIdleWatches::unwatch(std::uint64_t hostId, int watchId) {
  std::erase_if(m_watches, [hostId, watchId](const auto& watch) {
    return watch->hostId == hostId && watch->watchId == watchId;
  });
}

void PluginIdleWatches::release(std::uint64_t hostId) {
  std::erase_if(m_watches, [hostId](const auto& watch) { return watch->hostId == hostId; });
}

void PluginIdleWatches::sampleIdle(std::chrono::steady_clock::time_point now, std::chrono::milliseconds idle) {
  for (auto& watch : m_watches) {
    const auto timeout = std::chrono::milliseconds(watch->timeoutMs);
    if (idle >= timeout && now - watch->armedAt >= timeout) {
      handleIdled(watch.get());
    } else {
      handleResumed(watch.get());
    }
  }
}

void PluginIdleWatches::arm(Watch& watch) {
  watch.armedAt = std::chrono::steady_clock::now();
  watch.idledWhileInhibited = false;
}

void PluginIdleWatches::report(Watch& watch, bool idle) {
  if (watch.reportedIdle == idle) {
    return;
  }
  watch.reportedIdle = idle;
  if (watch.delivery) {
    watch.delivery(idle);
  }
}

void PluginIdleWatches::handleIdled(Watch* watch) {
  if (!watch->ignoreInhibitors && watch->owner->m_screenSaverInhibited) {
    watch->idledWhileInhibited = true;
    return;
  }
  watch->owner->report(*watch, true);
}

void PluginIdleWatches::handleResumed(Watch* watch) {
  watch->idledWhileInhibited = false;
  watch->owner->report(*watch, false);
}
