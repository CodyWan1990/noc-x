#include "shell/dock/pinned_apps.h"
#include "system/app_identity.h"
#include "system/internal_app_metadata.h"
#include "tests/test_check.h"
#include "tests/test_environment.h"

#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace internal_apps {

  std::optional<AppMetadata> metadataForAppId(std::string_view /*appId*/) { return std::nullopt; }

  void applyMetadataToDesktopEntry(DesktopEntry& /*entry*/) {}

} // namespace internal_apps

namespace {

  DesktopEntry sampleEntry() {
    DesktopEntry entry;
    entry.id = "sample-chat.desktop";
    entry.name = "Sample Chat";
    entry.nameLower = "sample chat";
    entry.startupWmClass = "SampleChat";
    entry.startupWmClassLower = "samplechat";
    entry.exec = "sample-chat";
    entry.icon = "sample-chat";
    return entry;
  }

  DesktopEntry pathStyleEntry() {
    DesktopEntry entry;
    entry.id = "/usr/share/applications/org.example.Mail.desktop";
    entry.name = "Example Mail";
    entry.nameLower = "example mail";
    entry.startupWmClass = "ExampleMail";
    entry.startupWmClassLower = "examplemail";
    return entry;
  }

  void checkFlatpakPins() {
    namespace pins = shell::dock::pinned_apps;
    noctalia::test::TempDir root;
    const auto exports = root.path() / "flatpak/exports/share";
    const auto apps = exports / "applications";
    std::filesystem::create_directories(apps);
    noctalia::test::EnvironmentVariable home("XDG_DATA_HOME", (root.path() / "data").string());
    noctalia::test::EnvironmentVariable dirs("XDG_DATA_DIRS", exports.string());
    for (const std::string id :
         {"org.jellyfin.JellyfinDesktop", "org.one.TestPlayer", "org.two.TestPlayer", "org.example.NativeProbe"}) {
      std::ofstream(apps / (id + ".desktop")) << std::format(
          "[Desktop Entry]\nType=Application\nName={0}\nExec=flatpak run {0}\nIcon={0}\nStartupWMClass={0}\n", id
      );
    }
    const auto local = root.path() / "data/applications";
    std::filesystem::create_directories(local);
    std::ofstream(local / "native-probe.desktop") << "[Desktop Entry]\nType=Application\nName=Native\nExec=true\n";

    std::vector<std::string> pinned{"test-player", "jellyfin-desktop", "native-probe"};
    const auto resolved = pins::resolveEntries(pinned);
    TEST_CHECK(resolved.size() == pinned.size());
    TEST_CHECK(resolved[0].id == "test-player" && resolved[0].exec.empty());
    const auto& jellyfin = resolved[1];
    TEST_CHECK(jellyfin.id == "org.jellyfin.JellyfinDesktop");
    TEST_CHECK(jellyfin.icon == jellyfin.id && jellyfin.exec == "flatpak run " + jellyfin.id);
    TEST_CHECK(jellyfin.path == (apps / (jellyfin.id + ".desktop")).string());
    TEST_CHECK(resolved[2].id == "native-probe" && resolved[2].exec == "true");

    const std::vector<std::string> windowIds{"jellyfin-desktop", jellyfin.id};
    const auto running = app_identity::resolveRunningApps(windowIds, desktopEntries());
    TEST_CHECK(running.size() == 1 && running.front().entry.id == jellyfin.id);
    TEST_CHECK(pins::containsEntry(pinned, running.front().entry));
    pins::removeEntry(pinned, running.front().entry);
    TEST_CHECK((pinned == std::vector<std::string>{"test-player", "native-probe"}));
  }

} // namespace

int main() {
  const DesktopEntry chat = sampleEntry();

  TEST_CHECK(shell::dock::pinned_apps::matchesEntry(chat, "sample-chat.desktop"));
  TEST_CHECK(!shell::dock::pinned_apps::matchesEntry(chat, "SampleChat"));
  TEST_CHECK(!shell::dock::pinned_apps::matchesEntry(chat, "sample chat"));
  TEST_CHECK(!shell::dock::pinned_apps::matchesEntry(chat, "sample_chat_desktop"));
  TEST_CHECK(!shell::dock::pinned_apps::matchesEntry(chat, ""));
  TEST_CHECK(!shell::dock::pinned_apps::matchesEntry(chat, "calendar"));

  const DesktopEntry mail = pathStyleEntry();
  TEST_CHECK(!shell::dock::pinned_apps::matchesEntry(mail, "org.example.Mail"));
  TEST_CHECK(shell::dock::pinned_apps::matchesEntry(mail, "/usr/share/applications/org.example.Mail.desktop"));

  std::vector<std::string> pinned = {"calendar", "samplechat", "sample-chat.desktop"};
  TEST_CHECK(shell::dock::pinned_apps::containsEntry(pinned, chat));

  shell::dock::pinned_apps::removeEntry(pinned, chat);
  TEST_CHECK((pinned == std::vector<std::string>{"calendar", "samplechat"}));

  checkFlatpakPins();
  return 0;
}
