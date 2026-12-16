#include "application.h"
#include "core/files/resource_paths.h"
#include "core/log.h"
#include "launcher/dmenu_provider.h"
#include "launcher/launcher_provider.h"
#include "launcher/plugin_launcher_provider.h"
#include "scripting/plugin_manifest.h"
#include "scripting/plugin_panel_shell.h"
#include "scripting/plugin_registry.h"
#include "scripting/plugin_runtime_context.h"
#include "shell/launcher/launcher_panel.h"
#include "shell/panel/plugin_panel.h"

namespace {
  constexpr Logger kLog("dmenu");
} // namespace

void Application::reloadPluginLauncherProviders() {
  if (m_launcherPanel == nullptr) {
    return;
  }
  m_launcherPanel->clearDynamicProviders();

  auto& registry = scripting::PluginRegistry::instance();
  const auto& pluginSettings = m_configService.config().plugins.pluginSettings;
  static const std::unordered_map<std::string, WidgetSettingValue> kNoOverrides;

  for (const auto& resolved : registry.entriesOfKind(scripting::PluginEntryKind::LauncherProvider)) {
    if (resolved.entry == nullptr || resolved.manifest == nullptr) {
      continue;
    }
    // Launcher providers have no per-instance config, only plugin-level settings.
    auto seeded = scripting::seedEntrySettings(*resolved.entry, kNoOverrides);
    const auto psIt = pluginSettings.find(resolved.manifest->id);
    scripting::mergePluginSettings(
        *resolved.manifest, psIt != pluginSettings.end() ? psIt->second : kNoOverrides, seeded
    );

    std::vector<LauncherCategory> categories;
    categories.reserve(resolved.entry->launcherCategories.size());
    for (const auto& cat : resolved.entry->launcherCategories) {
      categories.push_back(LauncherCategory{.label = cat.label, .glyphName = cat.glyph});
    }

    m_launcherPanel->addProvider(
        std::make_unique<PluginLauncherProvider>(
            scripting::PluginRuntimeContext{
                .entryId = resolved.fullId(),
                .sourcePath = resolved.sourcePath,
                .pluginDir = resolved.pluginDir,
                .settings = std::move(seeded),
                .scriptApi = m_scriptApi,
                .fileWatcher = &m_fileWatcher,
                .httpClient = &m_httpClient,
                .clipboard = &m_clipboardService,
            },
            PluginLauncherProviderOptions{
                .displayName = resolved.manifest->name,
                .prefix = resolved.entry->launcherPrefix,
                .glyph = resolved.entry->launcherGlyph,
                .globalSearch = resolved.entry->launcherGlobalSearch,
                .debounceMs = resolved.entry->launcherDebounceMs,
                .categories = std::move(categories),
            }
        )
    );
  }
}

void Application::reloadDmenuProviders() {
  if (m_launcherPanel == nullptr) {
    return;
  }
  m_launcherPanel->clearProvidersWithIdPrefix("dmenu.");
  for (const auto& entry : m_configService.config().shell.launcher.dmenu.entries) {
    if (entry.command.empty() && !entry.freeform) {
      kLog.warn("[{}] missing command, skipping", entry.id);
      continue;
    }
    if (entry.prefix.value_or("").empty() && !entry.global) {
      kLog.warn("[{}] no prefix and global=false; unreachable until configured", entry.id);
    }
    m_launcherPanel->addProvider(std::make_unique<DmenuProvider>(entry, &m_clipboardService));
  }
}

void Application::reloadPluginPanels() {
  auto& registry = scripting::PluginRegistry::instance();
  // Keep drafts and live display previews when another bundled app is enabled.
  std::erase_if(m_pluginPanelSources, [&](const auto& item) {
    const auto& [id, source] = item;
    const auto resolved = registry.resolve(id);
    if (resolved
        && resolved->entry->panelManagedWindow
        && resolved->sourcePath == source
        && resolved->pluginDir.parent_path() == paths::assetPath("plugins")
        && resolved->entry->settings.empty()
        && resolved->manifest->settings.empty()) {
      return false;
    }
    m_panelManager.unregisterPanel(id);
    return true;
  });

  const auto& pluginSettings = m_configService.config().plugins.pluginSettings;
  static const std::unordered_map<std::string, WidgetSettingValue> kNoOverrides;

  std::vector<settings::PluginPage> pages;
  for (const auto& resolved : registry.entriesOfKind(scripting::PluginEntryKind::Panel)) {
    if (resolved.entry == nullptr || resolved.manifest == nullptr) {
      continue;
    }
    std::string fullId = resolved.fullId();
    // Both views use the same plugin and entry settings.
    const auto psIt = pluginSettings.find(resolved.manifest->id);
    const auto& overrides = psIt != pluginSettings.end() ? psIt->second : kNoOverrides;
    auto seeded = scripting::seedEntrySettings(*resolved.entry, overrides);
    scripting::mergePluginSettings(*resolved.manifest, overrides, seeded);
    const auto shellConfig = scripting::resolvePluginPanelShellConfig(*resolved.entry, seeded);

    scripting::PluginRuntimeContext context{
        .entryId = fullId,
        .sourcePath = resolved.sourcePath,
        .pluginDir = resolved.pluginDir,
        .settings = std::move(seeded),
        .scriptApi = m_scriptApi,
        .fileWatcher = &m_fileWatcher,
        .httpClient = &m_httpClient,
        .clipboard = &m_clipboardService,
    };
    const PluginPanelOptions options{
        .width = resolved.entry->panelWidth,
        .height = resolved.entry->panelHeight,
        .widthFill = resolved.entry->panelWidthFill,
        .heightFill = resolved.entry->panelHeightFill,
        .heightContent = resolved.entry->panelHeightContent,
        .maxHeight = resolved.entry->panelMaxHeight,
        .dismissOnOutsideClick = resolved.entry->panelDismissOnOutsideClick,
        .keyboardFocus = resolved.entry->panelKeyboardFocus,
        .persistent = resolved.entry->panelPersistent,
        .windowTitle = resolved.entry->panelManagedWindow ? resolved.manifest->name : "",
        .captureKeys = resolved.entry->panelCaptureKeys,
        .pluginApiVersion = resolved.manifest->pluginApiVersion,
        .shellConfig = shellConfig,
    };
    if (resolved.entry->panelSettingsPage && resolved.pluginDir.parent_path() == paths::assetPath("plugins")) {
      pages.push_back({
          .id = resolved.manifest->id,
          .title = resolved.manifest->name,
          .glyph = resolved.manifest->icon,
          .create = [context, options](std::function<void(bool)> update) {
            return std::make_unique<PluginPanel>(context, options, std::move(update));
          },
      });
    }
    if (!m_pluginPanelSources.contains(fullId)) {
      m_panelManager.registerPanel(fullId, std::make_unique<PluginPanel>(std::move(context), options));
      m_pluginPanelSources.emplace(std::move(fullId), resolved.sourcePath);
    }
  }
  m_settingsWindow.setPluginPages(std::move(pages));
}

void Application::reloadPluginLayers() {
  auto& registry = scripting::PluginRegistry::instance();
  const auto& pluginSettings = m_configService.config().plugins.pluginSettings;
  static const std::unordered_map<std::string, WidgetSettingValue> kNoOverrides;

  std::vector<PluginLayerHost::Definition> definitions;
  for (const auto& resolved : registry.entriesOfKind(scripting::PluginEntryKind::Layer)) {
    if (resolved.entry == nullptr || resolved.manifest == nullptr) {
      continue;
    }
    const auto psIt = pluginSettings.find(resolved.manifest->id);
    const auto& overrides = psIt != pluginSettings.end() ? psIt->second : kNoOverrides;
    auto seeded = scripting::seedEntrySettings(*resolved.entry, overrides);
    scripting::mergePluginSettings(*resolved.manifest, overrides, seeded);
    definitions.push_back(
        PluginLayerHost::Definition{
            .entryId = resolved.fullId(),
            .sourcePath = resolved.sourcePath,
            .pluginDir = resolved.pluginDir,
            .settings = std::move(seeded),
            .config = resolved.entry->layerConfig,
            .visible = resolved.entry->layerVisible,
        }
    );
  }
  m_pluginLayerHost.reload(std::move(definitions));
}

void Application::runPluginAutoUpdate() {
  // Each update runs off-thread and serializes per-source via a source lock, so a tick
  // that overlaps a still-running update queues behind it rather than racing (at 6h it never does).
  m_pluginManager.updateAutoUpdateScope(m_configService.config().plugins.autoUpdate);
}
