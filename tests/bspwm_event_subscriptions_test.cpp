#include "compositors/compositor_event_subscriptions.h"
#include "tests/test_check.h"

#include <cstdlib>
#include <cstring>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

using namespace std::string_view_literals;

int main() {
  char dir[] = "/tmp/noctalia-bspwm-XXXXXX";
  TEST_CHECK(::mkdtemp(dir));
  sockaddr_un address{.sun_family = AF_UNIX, .sun_path = {}};
  const std::string path = std::string(dir) + "/socket";
  std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
  const int server = ::socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0);
  TEST_CHECK(server >= 0);
  TEST_CHECK(::bind(server, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0);
  TEST_CHECK(::listen(server, 1) == 0);
  TEST_CHECK(::setenv("BSPWM_SOCKET", path.c_str(), 1) == 0);
  TEST_CHECK(::setenv("XDG_SESSION_DESKTOP", "other", 1) == 0);
  TEST_CHECK(compositors::id(compositors::detect()) == "bspwm");

  compositors::CompositorEventSubscriptions subscriptions;
  int count = 0;
  subscriptions.subscribe(1, 1, {"desktop_focus"}, [&](std::string_view event, const auto& data) {
    TEST_CHECK(event == "desktop_focus");
    TEST_CHECK(data && std::get<std::string>(data->value) == "0x1 0x2");
    ++count;
    return true;
  });
  const int client = ::accept(server, nullptr, nullptr);
  TEST_CHECK(client >= 0);
  ::close(server);
  ::unlink(path.c_str());
  ::rmdir(dir);
  constexpr auto request = "subscribe\0all\0"sv;
  char buffer[request.size()];
  TEST_CHECK(::recv(client, buffer, sizeof(buffer), MSG_DONTWAIT) == sizeof(buffer));
  TEST_CHECK(std::string_view(buffer, sizeof(buffer)) == request);
  auto sendEvents = [&](std::string_view events) {
    TEST_CHECK(::write(client, events.data(), events.size()) == static_cast<ssize_t>(events.size()));
    std::vector<pollfd> fds;
    subscriptions.addPollFds(fds);
    TEST_CHECK(::poll(fds.data(), fds.size(), 500) == 1);
    subscriptions.dispatch(fds, 0);
  };
  sendEvents("node_focus 0x1 0x2 0x3\ndesktop_fo");
  TEST_CHECK(count == 0);
  sendEvents("cus 0x1 0x2\n");
  TEST_CHECK(count == 1);
  subscriptions.unsubscribe(1, 1);
  TEST_CHECK(::recv(client, buffer, sizeof(buffer), MSG_DONTWAIT) == 0);
  ::close(client);
}
