#pragma once

#include "shell/bar/glyph_button_definition.h"
#include "shell/bar/widget.h"
#include "shell/bar/widget_custom_image.h"
#include "shell/bar/widget_definition.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>

class Glyph;
class Image;
struct OutputHandle;

namespace noctalia::bar {

  template <std::size_t N> struct FixedGlyphName {
    char value[N]{};
    constexpr FixedGlyphName(const char (&str)[N]) { std::copy_n(str, N, value); }
  };

  template <FixedGlyphName DefaultGlyph> struct StaticIconOptions {
    std::string glyph = DefaultGlyph.value;
    std::string customImage;
    bool customImageColorize = false;
  };

  template <FixedGlyphName DefaultGlyph>
  const WidgetDefinition<StaticIconOptions<DefaultGlyph>>& makeStaticIconDefinition(std::string_view type) {
    using Options = StaticIconOptions<DefaultGlyph>;
    static const WidgetDefinition<Options> definition{
        .type = type,
        .fields = glyphButtonFields<Options>(),
        .glyph = [](const Options& options) { return options.glyph; },
    };
    return definition;
  }

} // namespace noctalia::bar

class StaticIconWidget : public Widget {
public:
  struct Options {
    std::string glyph;
    std::string customImage;
    bool customImageColorize = false;
  };

  StaticIconWidget(OutputHandle* output, Options options);

  template <noctalia::bar::FixedGlyphName DefaultGlyph>
  StaticIconWidget(OutputHandle* output, noctalia::bar::StaticIconOptions<DefaultGlyph> options)
      : StaticIconWidget(
            output,
            Options{
                .glyph = std::move(options.glyph),
                .customImage = std::move(options.customImage),
                .customImageColorize = options.customImageColorize,
            }
        ) {}

  void create() override;

private:
  void doLayout(Renderer& renderer, float containerWidth, float containerHeight) override;

  std::string m_barGlyphId;
  WidgetCustomImage m_customImage;
  Glyph* m_glyph = nullptr;
  Image* m_image = nullptr;
};

inline const auto& clipboardWidgetDefinition() {
  return noctalia::bar::makeStaticIconDefinition<"clipboard">("clipboard");
}
inline const auto& colorPickerWidgetDefinition() {
  return noctalia::bar::makeStaticIconDefinition<"color-picker">("color_picker");
}
inline const auto& controlCenterWidgetDefinition() {
  return noctalia::bar::makeStaticIconDefinition<"noctalia">("control-center");
}
inline const auto& launcherWidgetDefinition() {
  return noctalia::bar::makeStaticIconDefinition<"search">("launcher");
}
inline const auto& sessionWidgetDefinition() {
  return noctalia::bar::makeStaticIconDefinition<"shutdown">("session");
}
inline const auto& settingsWidgetDefinition() {
  return noctalia::bar::makeStaticIconDefinition<"settings">("settings");
}
inline const auto& wallpaperWidgetDefinition() {
  return noctalia::bar::makeStaticIconDefinition<"wallpaper-selector">("wallpaper");
}
