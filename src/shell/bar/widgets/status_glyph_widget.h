#pragma once

#include "shell/bar/widget.h"
#include "ui/palette.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>

class GammaService;
class Glyph;
class IdleInhibitor;
class InputArea;
class PowerProfilesService;

namespace noctalia::theme {
  class ThemeService;
}

class StatusGlyphWidget : public Widget {
public:
  struct State {
    std::string glyph;
    ColorSpec color;
    float opacity = 1.0F;
    bool enabled = true;

    bool operator==(const State&) const = default;
  };

  using StateResolver = std::function<std::optional<State>(const StatusGlyphWidget&)>;

  StatusGlyphWidget(std::string initialGlyph, ColorSpec initialColor, StateResolver resolver);

  void create() override;

  using Widget::widgetIconColorOr;

private:
  void doLayout(Renderer& renderer, float containerWidth, float containerHeight) override;
  void doUpdate(Renderer& renderer) override;
  void syncState(Renderer& renderer);

  std::string m_initialGlyph;
  ColorSpec m_initialColor;
  StateResolver m_resolver;
  InputArea* m_area = nullptr;
  Glyph* m_glyph = nullptr;
  std::optional<State> m_lastState;
};

[[nodiscard]] std::unique_ptr<Widget> makeIdleInhibitorWidget(IdleInhibitor* inhibitor);
[[nodiscard]] std::unique_ptr<Widget> makeNightLightWidget(GammaService* nightLight);
[[nodiscard]] std::unique_ptr<Widget> makePowerProfileWidget(PowerProfilesService* powerProfiles);
[[nodiscard]] std::unique_ptr<Widget> makeThemeModeWidget(noctalia::theme::ThemeService* themeService);
