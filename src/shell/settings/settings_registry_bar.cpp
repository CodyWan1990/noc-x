#include "config/config_types.h"
#include "config/schema/ranges.h"
#include "i18n/i18n.h"
#include "render/text/system_font.h"
#include "shell/app_icon_colorization_settings.h"
#include "shell/bar/widget_gesture.h"
#include "shell/control_center/shortcut_registry.h"
#include "shell/settings/font_weight_catalog.h"
#include "shell/settings/settings_registry.h"
#include "shell/settings/settings_registry_common.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace settings::registry {

  namespace {

    std::optional<BarConfig> resolveEffectiveBar(
        const Config& cfg, std::string_view barName, const std::optional<std::string>& monitorMatch
    ) {
      const BarConfig* base = findBar(cfg, barName);
      if (base == nullptr) {
        return std::nullopt;
      }
      if (!monitorMatch.has_value()) {
        return *base;
      }
      const BarMonitorOverride* ovr = findMonitorOverride(*base, *monitorMatch);
      return ovr != nullptr ? applyMonitorOverride(*base, *ovr) : *base;
    }

    void addBarPage(
        std::vector<SettingEntry>& entries, const Config& cfg, const BarConfig& baseBar,
        const BarMonitorOverride* ovr, const RegistryEnvironment& env
    ) {
      using i18n::tr;
      constexpr SettingsSection section = SettingsSection::Bar;
      const bool isMonitor = ovr != nullptr;
      const BarConfig bar = isMonitor ? applyMonitorOverride(baseBar, *ovr) : baseBar;
      const std::optional<std::string> monitorMatch = isMonitor ? std::optional<std::string>(ovr->match) : std::nullopt;
      const std::vector<std::string> root = isMonitor
          ? std::vector<std::string>{"bar", baseBar.name, "monitor", ovr->match}
          : std::vector<std::string>{"bar", baseBar.name};
      auto path = [&](std::string key) {
        std::vector<std::string> p = root;
        p.push_back(std::move(key));
        return p;
      };

      entries.push_back(makeEntry(
          section, "general", tr("settings.schema.shared.enabled.label"), tr("settings.schema.bar.enabled.description"),
          path("enabled"), ToggleSetting{bar.enabled}, "visible"
      ));
      entries.push_back(makeEntry(
          section, "general", tr("settings.schema.shared.position.label"),
          tr("settings.schema.bar.position.description"), path("position"), positionSelect(bar.position), "edge"
      ));
      entries.push_back(makeEntry(
          section, "general", tr("settings.schema.shared.auto-hide.label"),
          tr("settings.schema.bar.auto-hide.description"), path("auto_hide"),
          autoHideModeSelect(barAutoHideMode(bar.autoHide, bar.smartAutoHide), path("smart_auto_hide")),
          "autohide smart workspace"
      ));
      {
        auto e = makeEntry(
            section, "general", tr("settings.schema.bar.auto-hide-delay.label"),
            tr("settings.schema.bar.auto-hide-delay.description"), path("auto_hide_delay_ms"),
            StepperSetting{
                .value = bar.autoHideDelayMs,
                .minValue = static_cast<int>(noctalia::config::schema::kBarAutoHideDelayMsRange.min.value()),
                .maxValue = static_cast<int>(noctalia::config::schema::kBarAutoHideDelayMsRange.max.value()),
                .step = static_cast<int>(noctalia::config::schema::kBarAutoHideDelayMsRange.step.value()),
                .valueSuffix = "ms",
            },
            "autohide delay wait"
        );
        e.visibleWhen = [barName = baseBar.name, monitorMatch](const Config& c) {
          const auto b = resolveEffectiveBar(c, barName, monitorMatch);
          return b.has_value() && b->autoHide && !b->smartAutoHide;
        };
        entries.push_back(std::move(e));
      }
      const SettingVisibility autoHideOn = [barName = baseBar.name, monitorMatch](const Config& c) {
        const auto b = resolveEffectiveBar(c, barName, monitorMatch);
        return b.has_value() && b->isAutoHideEnabled();
      };
      {
        auto e = makeEntry(
            section, "general", tr("settings.schema.bar.show-on-workspace-switch.label"),
            tr("settings.schema.bar.show-on-workspace-switch.description"), path("show_on_workspace_switch"),
            ToggleSetting{bar.showOnWorkspaceSwitch}, "workspace reveal peek autohide"
        );
        e.visibleWhen = autoHideOn;
        entries.push_back(std::move(e));
      }
      entries.push_back(makeEntry(
          section, "general", tr("settings.schema.shared.reserve-space.label"),
          tr("settings.schema.bar.reserve-space.description"), path("reserve_space"), ToggleSetting{bar.reserveSpace},
          "exclusive zone"
      ));
      const SettingVisibility reserveSpaceOn = [barName = baseBar.name, monitorMatch](const Config& c) {
        const auto b = resolveEffectiveBar(c, barName, monitorMatch);
        return b.has_value() && b->reserveSpace;
      };
      {
        auto e = makeEntry(
            section, "general", tr("settings.schema.bar.auto-hide-reserve-space.label"),
            tr("settings.schema.bar.auto-hide-reserve-space.description"), path("auto_hide_reserve_space"),
            ToggleSetting{bar.autoHideReserveSpace}, "autohide immersive exclusive zone"
        );
        e.visibleWhen = [autoHideOn, reserveSpaceOn](const Config& c) { return autoHideOn(c) && reserveSpaceOn(c); };
        entries.push_back(std::move(e));
      }
      entries.push_back(makeEntry(
          section, "general", tr("settings.schema.bar.layer.label"), tr("settings.schema.bar.layer.description"),
          path("layer"),
          asSegmented(plainSelect(
              {{"top", "settings.options.layer.top"},
               {"overlay", "settings.options.layer.overlay"},
               {"auto", "settings.options.layer.auto"}},
              bar.layer
          )),
          "layer shell z-order"
      ));
      entries.push_back(makeEntry(
          section, "layout", tr("settings.schema.bar.thickness.label"), tr("settings.schema.bar.thickness.description"),
          path("thickness"), SliderSetting{bar.thickness, 10.0F, 120.0F, 1.0F, true}, "height width"
      ));
      entries.push_back(makeEntry(
          section, "layout", tr("settings.schema.bar.content-scale.label"),
          tr("settings.schema.bar.content-scale.description"), path("scale"),
          SliderSetting{bar.scale, 0.5F, 4.0F, 0.05F, false}, "zoom size"
      ));
      entries.push_back(makeEntry(
          section, "layout", tr("settings.schema.shared.ends-margin.label"),
          tr("settings.schema.bar.ends-margin.description"), path("margin_ends"), barMarginEndsSetting(bar.marginEnds),
          "gap inset"
      ));
      entries.push_back(makeEntry(
          section, "layout", tr("settings.schema.shared.edge-margin.label"),
          tr("settings.schema.bar.edge-margin.description"), path("margin_edge"), barMarginStepper(bar.marginEdge),
          "gap inset"
      ));
      entries.push_back(makeEntry(
          section, "layout", tr("settings.schema.shared.opposite-edge-margin.label"),
          tr("settings.schema.bar.opposite-edge-margin.description"), path("margin_opposite_edge"),
          barMarginStepper(bar.marginOppositeEdge), "gap inset strut"
      ));
      entries.push_back(makeEntry(
          section, "layout", tr("settings.schema.bar.content-padding.label"),
          tr("settings.schema.bar.content-padding.description"), path("padding"),
          SliderSetting{bar.padding, 0.0F, 80.0F, 1.0F, true}, "inset"
      ));
      entries.push_back(makeEntry(
          section, "shape", tr("settings.schema.shared.corner-radius.label"),
          tr("settings.schema.bar.corner-radius.description"), path("radius"),
          barReservedSlider(bar.radius, 80.0F, 1.0F, true), "rounded"
      ));
      entries.push_back(makeEntry(
          section, "shape", tr("settings.schema.shared.corner-top-left.label"),
          tr("settings.schema.bar.corner-top-left.description"), path("radius_top_left"),
          barCornerSlider(bar.radiusTopLeft), "rounded corner", true
      ));
      entries.push_back(makeEntry(
          section, "shape", tr("settings.schema.shared.corner-top-right.label"),
          tr("settings.schema.bar.corner-top-right.description"), path("radius_top_right"),
          barCornerSlider(bar.radiusTopRight), "rounded corner", true
      ));
      entries.push_back(makeEntry(
          section, "shape", tr("settings.schema.shared.corner-bottom-left.label"),
          tr("settings.schema.bar.corner-bottom-left.description"), path("radius_bottom_left"),
          barCornerSlider(bar.radiusBottomLeft), "rounded corner", true
      ));
      entries.push_back(makeEntry(
          section, "shape", tr("settings.schema.shared.corner-bottom-right.label"),
          tr("settings.schema.bar.corner-bottom-right.description"), path("radius_bottom_right"),
          barCornerSlider(bar.radiusBottomRight), "rounded corner", true
      ));
      {
        auto e = makeEntry(
            section, "shape", tr("settings.schema.bar.concave-edge-corners.label"),
            tr("settings.schema.bar.concave-edge-corners.description"), path("concave_edge_corners"),
            ToggleSetting{bar.concaveEdgeCorners}, "rounded corner carve"
        );
        e.visibleWhen = [barName = baseBar.name, monitorMatch](const Config& c) {
          const auto b = resolveEffectiveBar(c, barName, monitorMatch);
          return b.has_value() && b->marginEdge == 0;
        };
        entries.push_back(std::move(e));
      }
      entries.push_back(makeEntry(
          section, "shape", tr("settings.schema.bar.border.label"), tr("settings.schema.bar.border.description"),
          path("border"), colorSpecPicker(bar.border), "outline color", true
      ));
      entries.push_back(makeEntry(
          section, "shape", tr("settings.schema.bar.border-width.label"),
          tr("settings.schema.bar.border-width.description"), path("border_width"),
          barReservedSlider(bar.borderWidth, 20.0F, 0.5F, false), "outline stroke", true
      ));
      entries.push_back(makeEntry(
          section, "effects", tr("settings.schema.shared.background-opacity.label"),
          tr("settings.schema.bar.background-opacity.description"), path("background_opacity"),
          SliderSetting{bar.backgroundOpacity, 0.0F, 1.0F, 0.01F, false}, "alpha transparency translucent opacity"
      ));
      if (env.backgroundEffectBlurSupported) {
        entries.push_back(makeEntry(
            section, "effects", tr("settings.schema.bar.compositor-blur.label"),
            tr("settings.schema.bar.compositor-blur.description"), path("compositor_blur"),
            ToggleSetting{bar.compositorBlur}, "blur frosted background effect x11 picom"
        ));
      }
      entries.push_back(makeEntry(
          section, "effects", tr("settings.schema.shared.shadow.label"), tr("settings.schema.bar.shadow.description"),
          path("shadow"), ToggleSetting{bar.shadow}, "shadow"
      ));
      entries.push_back(makeEntry(
          section, "effects", tr("settings.schema.shared.contact-shadow.label"),
          tr("settings.schema.bar.contact-shadow.description"), path("contact_shadow"),
          ToggleSetting{bar.contactShadow}, "shadow contact panel attached"
      ));
      entries.push_back(makeEntry(
          section, "layout", tr("settings.schema.bar.panel-overlap.label"),
          tr("settings.schema.bar.panel-overlap.description"), path("panel_overlap"),
          barPanelOverlapStepper(bar.panelOverlap), "seam gap overlap attached panel fractional scale", true
      ));
      const std::string shellFontFamily = text::resolveFontFamily(cfg.shell.fontFamily);
      const std::string baseBarFontFamily =
          baseBar.fontFamily && !baseBar.fontFamily->empty() ? *baseBar.fontFamily : shellFontFamily;
      const std::string fontPlaceholder = isMonitor ? baseBarFontFamily : shellFontFamily;
      const std::string fontValue =
          isMonitor ? (ovr->fontFamily.value_or(baseBar.fontFamily.value_or(""))) : bar.fontFamily.value_or("");
      {
        SettingControl fontFamilyControl = TextSetting{
            .value = fontValue, .placeholder = fontPlaceholder, .browseFileExtensions = {}
        };
        if (!env.fontFamilies.empty()) {
          fontFamilyControl = SearchPickerSetting{
              .options = env.fontFamilies,
              .selectedValue = fontValue,
              .placeholder = fontPlaceholder,
              .emptyText = tr("ui.controls.search-picker.empty"),
              .preferredHeight = 280.0F,
          };
        }
        entries.push_back(makeEntry(
            section, "widgets", tr("settings.schema.bar.font-family.label"),
            tr("settings.schema.bar.font-family.description"), path("font_family"), std::move(fontFamilyControl),
            "typeface font"
        ));
      }
      if (!isMonitor) {
        std::vector<SelectOption> fontWeightOptions;
        const auto widgetOptions =
            buildLabelFontWeightSelectOptions(baseBarFontFamily, FontWeightSelectKind::BarDefault, bar.fontWeight);
        fontWeightOptions.reserve(widgetOptions.size());
        for (const auto& option : widgetOptions) {
          fontWeightOptions.push_back(SelectOption{option.value, tr(option.labelKey)});
        }
        SelectSetting fontWeightSelect{std::move(fontWeightOptions), std::to_string(bar.fontWeight)};
        fontWeightSelect.valueType = SelectValueType::Integer;
        entries.push_back(makeEntry(
            section, "widgets", tr("settings.schema.bar.font-weight.label"),
            tr("settings.schema.bar.font-weight.description"), path("font_weight"), std::move(fontWeightSelect),
            "font text weight"
        ));
      }
      entries.push_back(makeEntry(
          section, "widgets", tr("settings.schema.bar.font-scale.label"),
          tr("settings.schema.bar.font-scale.description"), path("font_scale"),
          sliderFor(bar.fontScale, noctalia::config::schema::kBarFontScaleRange, false), "text zoom size"
      ));
      entries.push_back(makeEntry(
          section, "widgets", tr("settings.schema.bar.widget-spacing.label"),
          tr("settings.schema.bar.widget-spacing.description"), path("widget_spacing"),
          SliderSetting{bar.widgetSpacing, 0.0F, 32.0F, 1.0F, true}, "gap"
      ));
      entries.push_back(makeEntry(
          section, "widgets", tr("settings.schema.bar.widget-color.label"),
          tr("settings.schema.bar.widget-color.description"), path("color"), colorSpecPicker(bar.widgetColor, true),
          "color foreground", true
      ));
      entries.push_back(makeEntry(
          section, "widgets", tr("settings.schema.bar.widget-icon-color.label"),
          tr("settings.schema.bar.widget-icon-color.description"), path("icon_color"),
          colorSpecPicker(bar.widgetIconColor, true), "color icon", true
      ));
      if (!isMonitor) {
        entries.push_back(makeEntry(
            section, "widgets", tr("settings.schema.bar.hover-highlight.label"),
            tr("settings.schema.bar.hover-highlight.description"), path("hover_highlight"),
            ToggleSetting{bar.hoverHighlight}, "hover highlight mouse pointer"
        ));
        entries.push_back(makeEntry(
            section, "widgets", tr("settings.schema.bar.show-tooltip.label"),
            tr("settings.schema.bar.show-tooltip.description"), path("show_tooltip"), ToggleSetting{bar.showTooltip},
            "tooltip hover"
        ));
      }
      entries.push_back(makeEntry(
          section, "capsules", tr("settings.schema.bar.widget-capsules.label"),
          tr("settings.schema.bar.widget-capsules.description"), path("capsule"),
          ToggleSetting{bar.widgetCapsuleDefault}, "pill"
      ));
      entries.push_back(makeEntry(
          section, "capsules", tr("settings.schema.bar.capsule-thickness.label"),
          tr("settings.schema.bar.capsule-thickness.description"), path("capsule_thickness"),
          SliderSetting{bar.capsuleThickness, 0.1F, 1.0F, 0.01F, false}, "pill thickness size", true
      ));
      const SettingVisibility capsuleOn = [on = bar.widgetCapsuleDefault](const Config&) { return on; };
      entries.push_back(makeEntry(
          section, "capsules", tr("settings.schema.bar.capsule-radius.label"),
          tr("settings.schema.bar.capsule-radius.description"), path("capsule_radius"),
          OptionalStepperSetting{
              .value = radiusStepperValue(bar.widgetCapsuleRadius),
              .minValue = 0,
              .maxValue = 80,
              .step = 1,
              .fallbackValue = radiusStepperFallback(bar.widgetCapsuleRadius),
              .unsetLabel = tr("common.states.auto"),
              .customLabel = tr("common.states.custom")
          },
          "pill rounded radius", true
      ));
      auto addCapsuleEntry = [&](SettingEntry e) {
        e.visibleWhen = capsuleOn;
        entries.push_back(std::move(e));
      };
      addCapsuleEntry(makeEntry(
          section, "capsules", tr("settings.schema.bar.capsule-fill.label"),
          tr("settings.schema.bar.capsule-fill.description"), path("capsule_fill"),
          colorSpecPicker(bar.widgetCapsuleFill), "color pill", true
      ));
      addCapsuleEntry(makeEntry(
          section, "capsules", tr("settings.schema.bar.capsule-foreground.label"),
          tr("settings.schema.bar.capsule-foreground.description"), path("capsule_foreground"),
          colorSpecPicker(bar.widgetCapsuleForeground, true), "color foreground pill", true
      ));
      addCapsuleEntry(makeEntry(
          section, "capsules", tr("settings.schema.bar.capsule-border.label"),
          tr("settings.schema.bar.capsule-border.description"), path("capsule_border"),
          colorSpecPicker(bar.widgetCapsuleBorder, true), "color pill outline", true
      ));
      addCapsuleEntry(makeEntry(
          section, "capsules", tr("settings.schema.bar.capsule-border-width.label"),
          tr("settings.schema.bar.capsule-border-width.description"), path("capsule_border_width"),
          sliderFor(bar.widgetCapsuleBorderWidth, noctalia::config::schema::kBarCapsuleBorderWidthRange, false),
          "pill outline width", true
      ));
      addCapsuleEntry(makeEntry(
          section, "capsules", tr("settings.schema.bar.capsule-padding.label"),
          tr("settings.schema.bar.capsule-padding.description"), path("capsule_padding"),
          SliderSetting{bar.widgetCapsulePadding, 0.0F, 48.0F, 1.0F, false}, "pill inset", true
      ));
      addCapsuleEntry(makeEntry(
          section, "capsules", tr("settings.schema.bar.capsule-opacity.label"),
          tr("settings.schema.bar.capsule-opacity.description"), path("capsule_opacity"),
          SliderSetting{bar.widgetCapsuleOpacity, 0.0F, 1.0F, 0.01F, false}, "pill alpha", true
      ));
      entries.push_back(makeEntry(
          section, "widget-list", tr("settings.schema.bar.start-widgets.label"),
          tr("settings.schema.bar.start-widgets.description"), path("start"), ListSetting{.items = bar.startWidgets},
          "left"
      ));
      entries.push_back(makeEntry(
          section, "widget-list", tr("settings.schema.bar.center-widgets.label"),
          tr("settings.schema.bar.center-widgets.description"), path("center"), ListSetting{.items = bar.centerWidgets},
          "middle"
      ));
      entries.push_back(makeEntry(
          section, "widget-list", tr("settings.schema.bar.end-widgets.label"),
          tr("settings.schema.bar.end-widgets.description"), path("end"), ListSetting{.items = bar.endWidgets}, "right"
      ));
      {
        std::vector<std::string> clickThroughPath = root;
        clickThroughPath.emplace_back("dead_zone");
        clickThroughPath.emplace_back("click_through");
        auto e = makeEntry(
            section, "dead-zone", tr("settings.schema.bar.dead-zone-click-through.label"),
            tr("settings.schema.bar.dead-zone-click-through.description"), std::move(clickThroughPath),
            ToggleSetting{bar.deadZone.clickThrough}, "bar empty margin dead zone click through pass input region"
        );
        e.visibleWhen = [autoHideOn](const Config& c) { return !autoHideOn(c); };
        entries.push_back(std::move(e));
      }
      for (const auto gesture : noctalia::bar::allGestures()) {
        const std::string key(noctalia::bar::gestureConfigKey(gesture));
        std::vector<std::string> gesturePath = root;
        gesturePath.emplace_back("dead_zone");
        gesturePath.emplace_back("actions");
        gesturePath.emplace_back(key);

        std::string configured;
        std::string defaultAction;
        if (isMonitor) {
          if (ovr->deadZone.actions.has_value()) {
            if (const auto it = ovr->deadZone.actions->find(key); it != ovr->deadZone.actions->end()) {
              configured = it->second;
            }
          }
          const auto inherited = baseBar.deadZone.actions.find(key);
          defaultAction = inherited != baseBar.deadZone.actions.end() ? inherited->second : deadZoneDefault(gesture);
        } else {
          const auto it = baseBar.deadZone.actions.find(key);
          configured = it != baseBar.deadZone.actions.end() ? it->second : std::string{};
          defaultAction = deadZoneDefault(gesture);
        }
        entries.push_back(makeEntry(
            section, "dead-zone", tr(noctalia::bar::gestureLabelKey(gesture)),
            tr("settings.schema.bar.dead-zone-action.description"), std::move(gesturePath),
            GestureActionSetting{
                .gestureKey = key,
                .configured = std::move(configured),
                .defaultAction = std::move(defaultAction),
            },
            "bar empty margin dead zone action command gesture " + key
        ));
      }
    }

  } // namespace

  void addBarSettings(std::vector<SettingEntry>& entries, const Config& cfg, const RegistryEnvironment& env) {
    for (const auto& bar : cfg.bars) {
      addBarPage(entries, cfg, bar, nullptr, env);
    }
  }

  void
  addBarMonitorOverrideSettings(std::vector<SettingEntry>& entries, const Config& cfg, const RegistryEnvironment& env) {
    for (const auto& bar : cfg.bars) {
      for (const auto& ovr : bar.monitorOverrides) {
        addBarPage(entries, cfg, bar, &ovr, env);
      }
    }
  }

} // namespace settings::registry
