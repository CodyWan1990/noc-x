#include "compositors/compositor_event_subscriptions.h"

#include "compositors/bspwm/bspwm_workspace_backend.h"
#include "compositors/unix_socket.h"
#include "core/log.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <utility>

namespace compositors {

  namespace {

    constexpr Logger kLog("compositor_subscriptions");
    constexpr auto kReconnectInitial = std::chrono::seconds(1);
    constexpr auto kReconnectMax = std::chrono::seconds(30);
    constexpr std::size_t kReadBufferMaxBytes = 1024U * 1024U;
    constexpr std::string_view kResetEvent = "reset";
    [[nodiscard]] CompositorEventSubscriptions::Payload makePayload(std::string value) {
      return std::make_shared<const CompositorEventPayload>(CompositorEventPayload{.value = std::move(value)});
    }

  } // namespace

  bool supportsEventSubscriptions(CompositorKind kind) noexcept { return kind == CompositorKind::Bspwm; }

  CompositorEventSubscriptions::~CompositorEventSubscriptions() {
    for (const auto& subscription : m_subscriptions) {
      closeSocket(*subscription);
    }
  }

  void CompositorEventSubscriptions::subscribe(
      std::uint64_t hostId, int subscriptionId, std::vector<std::string> events, Delivery delivery
  ) {
    unsubscribe(hostId, subscriptionId);
    if (!delivery) {
      return;
    }
    auto subscription = std::make_unique<Subscription>();
    subscription->serial = m_nextSerial++;
    subscription->hostId = hostId;
    subscription->subscriptionId = subscriptionId;
    subscription->events = std::move(events);
    subscription->delivery = std::move(delivery);
    Subscription& added = *subscription;
    m_subscriptions.push_back(std::move(subscription));
    connect(added);
  }

  void CompositorEventSubscriptions::unsubscribe(std::uint64_t hostId, int subscriptionId) {
    std::erase_if(m_subscriptions, [hostId, subscriptionId](const std::unique_ptr<Subscription>& subscription) {
      if (subscription->hostId != hostId || subscription->subscriptionId != subscriptionId) {
        return false;
      }
      closeSocket(*subscription);
      return true;
    });
  }

  void CompositorEventSubscriptions::release(std::uint64_t hostId) {
    std::erase_if(m_subscriptions, [hostId](const std::unique_ptr<Subscription>& subscription) {
      if (subscription->hostId != hostId) {
        return false;
      }
      closeSocket(*subscription);
      return true;
    });
  }

  int CompositorEventSubscriptions::pollTimeoutMs() const {
    int timeout = -1;
    const auto now = Clock::now();
    for (const auto& subscription : m_subscriptions) {
      if (subscription->fd >= 0) {
        continue;
      }
      const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(subscription->nextConnectAt - now).count();
      const int remainingMs = static_cast<int>(std::max<std::int64_t>(0, remaining));
      timeout = timeout < 0 ? remainingMs : std::min(timeout, remainingMs);
    }
    return timeout;
  }

  void CompositorEventSubscriptions::doAddPollFds(std::vector<pollfd>& fds) {
    m_polledSerials.clear();
    for (const auto& subscription : m_subscriptions) {
      if (subscription->fd < 0) {
        continue;
      }
      fds.push_back({.fd = subscription->fd, .events = POLLIN, .revents = 0});
      m_polledSerials.push_back(subscription->serial);
    }
  }

  void CompositorEventSubscriptions::dispatch(const std::vector<pollfd>& fds, std::size_t startIdx) {
    for (std::size_t i = 0; i < m_polledSerials.size() && startIdx + i < fds.size(); ++i) {
      const pollfd& polled = fds[startIdx + i];
      if (polled.revents == 0) {
        continue;
      }
      Subscription* subscription = find(m_polledSerials[i]);
      if (subscription == nullptr || subscription->fd != polled.fd) {
        continue;
      }
      // A hangup still drains whatever the compositor wrote before closing; reading then reports EOF.
      if ((polled.revents & (POLLIN | POLLHUP)) != 0) {
        readSocket(*subscription);
      } else {
        disconnect(*subscription);
      }
    }

    const auto now = Clock::now();
    for (const auto& subscription : m_subscriptions) {
      if (subscription->fd < 0 && now >= subscription->nextConnectAt) {
        connect(*subscription);
      }
    }
  }

  CompositorEventSubscriptions::Subscription* CompositorEventSubscriptions::find(std::uint64_t serial) const {
    const auto it = std::ranges::find(m_subscriptions, serial, &Subscription::serial);
    return it != m_subscriptions.end() ? it->get() : nullptr;
  }

  void CompositorEventSubscriptions::connect(Subscription& subscription) {
    if (subscription.resetPending) {
      if (!subscription.delivery(kResetEvent, nullptr)) {
        subscription.nextConnectAt = Clock::now() + kReconnectInitial;
        return;
      }
      subscription.resetPending = false;
    }

    const std::string path = BspwmWorkspaceBackend::socketPath();
    const int fd = connectUnixSocket(path, SOCK_NONBLOCK);
    if (fd < 0) {
      kLog.debug("event stream subscription could not connect to {} (errno {})", path, errno);
      scheduleReconnect(subscription);
      return;
    }

    using namespace std::string_view_literals;
    if (!sendAll(fd, "subscribe\0all\0"sv)) {
      ::close(fd);
      scheduleReconnect(subscription);
      return;
    }

    subscription.fd = fd;
    subscription.delivered = false;
    subscription.readBuffer.clear();
    subscription.nextConnectAt = {};
    kLog.debug("event stream subscription connected to {}", path);
  }

  void CompositorEventSubscriptions::disconnect(Subscription& subscription) {
    const bool wasConnected = subscription.fd >= 0;
    closeSocket(subscription);
    scheduleReconnect(subscription);
    if (wasConnected && !subscription.delivery(kResetEvent, nullptr)) {
      subscription.resetPending = true;
    }
  }

  void CompositorEventSubscriptions::desync(Subscription& subscription) const {
    kLog.warn(
        "event queue full for plugin host {} on {}; resubscribing", subscription.hostId, compositors::id(detect())
    );
    closeSocket(subscription);
    subscription.resetPending = true;
    // A slow subscriber is not a compositor failure, so the backoff does not grow.
    subscription.nextConnectAt = Clock::now() + kReconnectInitial;
  }

  void CompositorEventSubscriptions::closeSocket(Subscription& subscription) {
    if (subscription.fd >= 0) {
      ::close(subscription.fd);
      subscription.fd = -1;
    }
    subscription.readBuffer.clear();
    subscription.delivered = false;
  }

  void CompositorEventSubscriptions::scheduleReconnect(Subscription& subscription) {
    subscription.nextConnectAt = Clock::now() + subscription.backoff;
    subscription.backoff = std::min(subscription.backoff * 2, kReconnectMax);
  }

  void CompositorEventSubscriptions::readSocket(Subscription& subscription) {
    std::array<char, 4096> buffer{};
    while (true) {
      const ssize_t readBytes = ::read(subscription.fd, buffer.data(), buffer.size());
      if (readBytes > 0) {
        subscription.readBuffer.insert(subscription.readBuffer.end(), buffer.begin(), buffer.begin() + readBytes);
        if (!handleLines(subscription)) {
          return;
        }
        if (subscription.readBuffer.size() > kReadBufferMaxBytes) {
          kLog.warn("compositor event stream line exceeded {} bytes; reconnecting", kReadBufferMaxBytes);
          disconnect(subscription);
          return;
        }
        continue;
      }
      if (readBytes < 0 && errno == EINTR) {
        continue;
      }
      if (readBytes < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
        return;
      }
      disconnect(subscription);
      return;
    }
  }

  bool CompositorEventSubscriptions::handleLines(Subscription& subscription) {
    auto& readBuffer = subscription.readBuffer;
    std::size_t lineStart = 0;
    for (std::size_t i = 0; i < readBuffer.size(); ++i) {
      if (readBuffer[i] != '\n') {
        continue;
      }
      std::string_view line(readBuffer.data() + lineStart, i - lineStart);
      lineStart = i + 1;
      if (line.ends_with('\r')) {
        line.remove_suffix(1);
      }
      if (!line.empty() && !handleLine(subscription, line)) {
        return false;
      }
    }
    readBuffer.erase(readBuffer.begin(), readBuffer.begin() + static_cast<std::ptrdiff_t>(lineStart));
    return true;
  }

  bool CompositorEventSubscriptions::handleLine(Subscription& subscription, std::string_view line) {
    const auto split = line.find(' ');
    const std::string_view event = line.substr(0, split);
    if (!subscription.events.empty() && std::ranges::find(subscription.events, event) == subscription.events.end()) {
      return true;
    }
    const auto data = split == std::string_view::npos ? std::string_view{} : line.substr(split + 1);
    if (!deliverMessage(subscription, event, makePayload(std::string(data)))) {
      desync(subscription);
      return false;
    }
    return true;
  }

  bool CompositorEventSubscriptions::deliverMessage(Subscription& subscription, std::string_view event, Payload data) {
    if (!subscription.delivery(event, std::move(data))) {
      return false;
    }
    if (!subscription.delivered) {
      // The stream works: the next drop reconnects quickly again.
      subscription.delivered = true;
      subscription.backoff = kReconnectInitial;
    }
    return true;
  }

} // namespace compositors
