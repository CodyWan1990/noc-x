#include "shell/bar/widgets/status_glyph_widget.h"

#include "dbus/power/power_profiles_service.h"
#include "idle/idle_inhibitor.h"
#include "render/scene/input_area.h"
#include "system/gamma_service.h"
#include "theme/theme_service.h"
#include "ui/builders.h"
#include "ui/style.h"

#include <utility>

StatusGlyphWidget::StatusGlyphWidget(std::string initialGlyph, ColorSpec initialColor, StateResolver resolver)
    : m_initialGlyph(std::move(initialGlyph)), m_initialColor(initialColor), m_resolver(std::move(resolver)) {}

void StatusGlyphWidget::create() {
  auto area = ui::inputArea({});
  m_area = area.get();

  area->addChild(
      ui::glyph({
          .out = &m_glyph,
          .glyph = m_initialGlyph,
          .glyphSize = Style::baseGlyphSize * m_contentScale,
          .color = m_initialColor,
      })
  );

  setRoot(std::move(area));
}

void StatusGlyphWidget::doLayout(Renderer& renderer, float /*containerWidth*/, float /*containerHeight*/) {
  auto* rootNode = root();
  if (m_glyph == nullptr || rootNode == nullptr) {
    return;
  }

  syncState(renderer);
  m_glyph->setGlyphSize(Style::baseGlyphSize * m_contentScale);
  if (m_lastState.has_value()) {
    m_glyph->setColor(m_lastState->color);
  }
  m_glyph->measure(renderer);
  m_glyph->setPosition(0.0F, 0.0F);
  rootNode->setSize(m_glyph->width(), m_glyph->height());
}

void StatusGlyphWidget::doUpdate(Renderer& renderer) { syncState(renderer); }

void StatusGlyphWidget::syncState(Renderer& renderer) {
  if (m_glyph == nullptr || m_area == nullptr || !m_resolver) {
    return;
  }

  const std::optional<State> next = m_resolver(*this);
  if (!next.has_value() || next == m_lastState) {
    return;
  }

  m_lastState = next;
  m_glyph->setGlyph(next->glyph);
  m_glyph->setGlyphSize(Style::baseGlyphSize * m_contentScale);
  m_glyph->setColor(next->color);
  m_glyph->measure(renderer);
  m_area->setEnabled(next->enabled);
  if (auto* rootNode = root(); rootNode != nullptr) {
    rootNode->setOpacity(next->opacity);
  }
  requestRedraw();
}

std::unique_ptr<Widget> makeIdleInhibitorWidget(IdleInhibitor* inhibitor) {
  return std::make_unique<StatusGlyphWidget>(
      "caffeine-off", colorSpecFromRole(ColorRole::OnSurfaceVariant),
      [inhibitor](const StatusGlyphWidget& w) -> std::optional<StatusGlyphWidget::State> {
        const bool available = inhibitor != nullptr && inhibitor->available();
        const bool enabled = available && inhibitor->enabled();
        return StatusGlyphWidget::State{
            .glyph = enabled ? "caffeine-on" : "caffeine-off",
            .color = !available
                ? colorSpecFromRole(ColorRole::OnSurfaceVariant)
                : w.widgetIconColorOr(colorSpecFromRole(enabled ? ColorRole::Primary : ColorRole::OnSurface)),
            .opacity = available ? 1.0F : 0.55F,
            .enabled = available,
        };
      }
  );
}

std::unique_ptr<Widget> makeNightLightWidget(GammaService* nightLight) {
  return std::make_unique<StatusGlyphWidget>(
      "nightlight-off", colorSpecFromRole(ColorRole::OnSurfaceVariant),
      [nightLight](const StatusGlyphWidget& w) -> std::optional<StatusGlyphWidget::State> {
        const bool enabled = nightLight != nullptr && nightLight->enabled();
        const bool active = nightLight != nullptr && nightLight->active();
        const bool forced = nightLight != nullptr && nightLight->forceEnabled();
        ColorSpec color = colorSpecFromRole(ColorRole::OnSurfaceVariant);
        if (forced || (enabled && active)) {
          color = w.widgetIconColorOr(colorSpecFromRole(ColorRole::Primary));
        } else if (enabled) {
          color = w.widgetIconColorOr(colorSpecFromRole(ColorRole::OnSurface));
        }
        return StatusGlyphWidget::State{
            .glyph = forced ? "nightlight-forced" : (enabled ? "nightlight-on" : "nightlight-off"),
            .color = color,
            .opacity = (enabled || forced) ? 1.0F : 0.55F,
            .enabled = true,
        };
      }
  );
}

std::unique_ptr<Widget> makePowerProfileWidget(PowerProfilesService* powerProfiles) {
  return std::make_unique<StatusGlyphWidget>(
      "balanced", colorSpecFromRole(ColorRole::OnSurface),
      [powerProfiles](const StatusGlyphWidget& w) -> std::optional<StatusGlyphWidget::State> {
        const std::string profile = powerProfiles != nullptr ? powerProfiles->activeProfile() : std::string{};
        const bool available = powerProfiles != nullptr && (!profile.empty() || !powerProfiles->profiles().empty());
        return StatusGlyphWidget::State{
            .glyph = std::string(profileGlyphName(profile)),
            .color = available ? w.widgetIconColorOr(colorSpecFromRole(ColorRole::OnSurface))
                               : colorSpecFromRole(ColorRole::OnSurfaceVariant),
            .opacity = available ? 1.0F : 0.55F,
            .enabled = available,
        };
      }
  );
}

std::unique_ptr<Widget> makeThemeModeWidget(noctalia::theme::ThemeService* themeService) {
  return std::make_unique<StatusGlyphWidget>(
      "theme-mode", colorSpecFromRole(ColorRole::OnSurface),
      [themeService](const StatusGlyphWidget& w) -> std::optional<StatusGlyphWidget::State> {
        if (themeService == nullptr) {
          return std::nullopt;
        }
        const bool isLight = themeService->isLightMode();
        return StatusGlyphWidget::State{
            .glyph = "theme-mode",
            .color = w.widgetIconColorOr(colorSpecFromRole(isLight ? ColorRole::Primary : ColorRole::OnSurface)),
            .opacity = isLight ? 1.0F : 0.85F,
            .enabled = true,
        };
      }
  );
}
