#include "ui/builders.h"

#include "ui/controls/scroll_view.h"

#include <utility>

namespace ui {

  namespace {

    template <typename Opt, typename Fn> void applyIf(Opt&& opt, Fn&& fn) {
      if (opt.has_value()) {
        fn(*std::forward<Opt>(opt));
      }
    }

    template <typename Cb, typename Fn> void applyCb(Cb&& cb, Fn&& fn) {
      if (cb) {
        fn(std::forward<Cb>(cb));
      }
    }

    template <typename Control, typename Props>
    std::unique_ptr<Control> finish(std::unique_ptr<Control> control, const Props& props) {
      if (props.configure) {
        props.configure(*control);
      }
      if (props.out != nullptr) {
        *props.out = control.get();
      }
      return control;
    }

    template <typename Control, typename Props> void applyNodeProps(Control& control, const Props& props) {
      if (props.width.has_value() || props.height.has_value()) {
        control.setSize(props.width.value_or(control.width()), props.height.value_or(control.height()));
      }
      applyIf(props.flexGrow, [&](const auto& v) { control.setFlexGrow(v); });
      applyIf(props.opacity, [&](const auto& v) { control.setOpacity(v); });
      applyIf(props.visible, [&](const auto& v) { control.setVisible(v); });
      applyIf(props.participatesInLayout, [&](const auto& v) { control.setParticipatesInLayout(v); });
    }

    template <typename Props> void applyFlexProps(Flex& flex, FlexDirection direction, const Props& props) {
      flex.setDirection(direction);
      applyIf(props.align, [&](const auto& v) { flex.setAlign(v); });
      applyIf(props.justify, [&](const auto& v) { flex.setJustify(v); });
      applyIf(props.wrap, [&](const auto& v) { flex.setWrap(v); });
      applyIf(props.gap, [&](const auto& v) { flex.setGap(v); });
      if (props.padding.has_value() || props.paddingV.has_value() || props.paddingH.has_value()) {
        const float all = props.padding.value_or(0.0F);
        flex.setPadding(props.paddingV.value_or(all), props.paddingH.value_or(all));
      }
      applyIf(props.fill, [&](const auto& v) { flex.setFill(v); });
      if (props.styleRadius.has_value()) {
        flex.setStyleRadius(*props.styleRadius, props.styleRadiusScale.value_or(1.0F));
      } else {
        applyIf(props.radius, [&](const auto& v) { flex.setRadius(v); });
      }
      if (props.border.has_value()) {
        flex.setBorder(*props.border, props.borderWidth.value_or(1.0F));
      }
      applyIf(props.minWidth, [&](const auto& v) { flex.setMinWidth(v); });
      applyIf(props.minHeight, [&](const auto& v) { flex.setMinHeight(v); });
      applyIf(props.maxWidth, [&](const auto& v) { flex.setMaxWidth(v); });
      applyIf(props.maxHeight, [&](const auto& v) { flex.setMaxHeight(v); });
      applyIf(props.widthPolicy, [&](const auto& v) { flex.setWidthPolicy(v); });
      applyIf(props.heightPolicy, [&](const auto& v) { flex.setHeightPolicy(v); });
      applyIf(props.fillWidth, [&](const auto& v) { flex.setFillWidth(v); });
      applyIf(props.fillHeight, [&](const auto& v) { flex.setFillHeight(v); });
      applyIf(props.clipChildren, [&](const auto& v) { flex.setClipChildren(v); });
      applyNodeProps(flex, props);
    }

    template <typename Control, typename Props> void applySceneNodeProps(Control& control, const Props& props) {
      if (props.x.has_value() || props.y.has_value()) {
        control.setPosition(props.x.value_or(control.x()), props.y.value_or(control.y()));
      }
      if (props.frameWidth.has_value() || props.frameHeight.has_value()) {
        control.setFrameSize(props.frameWidth.value_or(control.width()), props.frameHeight.value_or(control.height()));
      }
      applyIf(props.zIndex, [&](const auto& v) { control.setZIndex(v); });
      applyIf(props.hitTestVisible, [&](const auto& v) { control.setHitTestVisible(v); });
      if (props.animationManager != nullptr) {
        control.setAnimationManager(props.animationManager);
      }
    }

    void applyLabelProps(Label& label, LabelProps& props) {
      applyIf(props.fontSize, [&](const auto& v) { label.setFontSize(v); });
      applyIf(std::move(props.fontFamily), [&](auto&& v) { label.setFontFamily(std::move(v)); });
      applyIf(std::move(props.fontFeatures), [&](auto&& v) { label.setFontFeatures(std::move(v)); });
      applyIf(props.color, [&](const auto& v) { label.setColor(v); });
      applyIf(props.minWidth, [&](const auto& v) { label.setMinWidth(v); });
      applyIf(props.maxWidth, [&](const auto& v) { label.setMaxWidth(v); });
      applyIf(props.maxLines, [&](const auto& v) { label.setMaxLines(v); });
      applyIf(props.fontWeight, [&](const auto& v) { label.setFontWeight(v); });
      applyIf(props.textAlign, [&](const auto& v) { label.setTextAlign(v); });
      applyIf(props.ellipsize, [&](const auto& v) { label.setEllipsize(v); });
      applyIf(props.baselineMode, [&](const auto& v) { label.setBaselineMode(v); });
      applyIf(props.autoScroll, [&](const auto& v) { label.setAutoScroll(v); });
      applyIf(props.autoScrollSpeed, [&](const auto& v) { label.setAutoScrollSpeed(v); });
      applyIf(props.autoScrollOnlyWhenHovered, [&](const auto& v) { label.setAutoScrollOnlyWhenHovered(v); });
    }
  } // namespace

  std::unique_ptr<Flex> flex(FlexDirection direction, const FlexProps& props) {
    auto flex = std::make_unique<Flex>();
    applyFlexProps(*flex, direction, props);
    return finish(std::move(flex), props);
  }

  std::unique_ptr<Node> node(NodeProps props) {
    auto control = std::make_unique<Node>();
    applyIf(props.clipChildren, [&](const auto& v) { control->setClipChildren(v); });
    applyNodeProps(*control, props);
    applySceneNodeProps(*control, props);
    return finish(std::move(control), props);
  }

  std::unique_ptr<InputArea> inputArea(InputAreaProps props) {
    auto control = std::make_unique<InputArea>();
    applyIf(props.acceptedButtons, [&](const auto& v) { control->setAcceptedButtons(v); });
    applyIf(props.cursorShape, [&](const auto& v) { control->setCursorShape(v); });
    applyIf(props.propagateEvents, [&](const auto& v) { control->setPropagateEvents(v); });
    applyIf(props.enabled, [&](const auto& v) { control->setEnabled(v); });
    applyIf(props.hitShape, [&](const auto& v) { control->setHitShape(v); });
    applyIf(props.focusable, [&](const auto& v) { control->setFocusable(v); });
    applyIf(props.tabStop, [&](const auto& v) { control->setTabStop(v); });
    if (props.textInputClient != nullptr) {
      control->setTextInputClient(props.textInputClient);
    }
    applyIf(std::move(props.tooltip), [&](auto&& v) { control->setTooltip(std::move(v)); });
    applyIf(std::move(props.tooltipRows), [&](auto&& v) { control->setTooltip(std::move(v)); });
    if (props.tooltipProvider) {
      control->setTooltipProvider(
          std::move(props.tooltipProvider), props.tooltipRefreshInterval.value_or(std::chrono::milliseconds{})
      );
    }
    applyIf(props.tooltipPlacement, [&](const auto& v) { control->setTooltipPlacement(v); });
    applyIf(props.tooltipAnchorInsets, [&](const auto& v) { control->setTooltipAnchorInsets(v); });
    applyCb(std::move(props.onEnter), [&](auto&& v) { control->setOnEnter(std::move(v)); });
    applyCb(std::move(props.onLeave), [&](auto&& v) { control->setOnLeave(std::move(v)); });
    applyCb(std::move(props.onMotion), [&](auto&& v) { control->setOnMotion(std::move(v)); });
    applyCb(std::move(props.onPress), [&](auto&& v) { control->setOnPress(std::move(v)); });
    applyCb(std::move(props.onClick), [&](auto&& v) { control->setOnClick(std::move(v)); });
    applyCb(std::move(props.onAxis), [&](auto&& v) { control->setOnAxis(std::move(v)); });
    applyCb(std::move(props.onAxisHandler), [&](auto&& v) { control->setOnAxisHandler(std::move(v)); });
    applyCb(std::move(props.onKeyDown), [&](auto&& v) { control->setOnKeyDown(std::move(v)); });
    applyCb(std::move(props.onKeyUp), [&](auto&& v) { control->setOnKeyUp(std::move(v)); });
    applyCb(std::move(props.onFocusGain), [&](auto&& v) { control->setOnFocusGain(std::move(v)); });
    applyCb(std::move(props.onFocusLoss), [&](auto&& v) { control->setOnFocusLoss(std::move(v)); });
    applyIf(props.clipChildren, [&](const auto& v) { control->setClipChildren(v); });
    applyNodeProps(*control, props);
    applySceneNodeProps(*control, props);
    return finish(std::move(control), props);
  }

  std::unique_ptr<Input> input(InputProps props) {
    auto control = std::make_unique<Input>();
    applyIf(props.value, [&](const auto& v) { control->setValue(v); });
    applyIf(props.placeholder, [&](const auto& v) { control->setPlaceholder(v); });
    applyIf(props.fontSize, [&](const auto& v) { control->setFontSize(v); });
    applyIf(props.controlHeight, [&](const auto& v) { control->setControlHeight(v); });
    applyIf(props.horizontalPadding, [&](const auto& v) { control->setHorizontalPadding(v); });
    applyIf(props.clearButtonEnabled, [&](const auto& v) { control->setClearButtonEnabled(v); });
    applyIf(props.passwordMode, [&](const auto& v) { control->setPasswordMode(v); });
    applyIf(props.invalid, [&](const auto& v) { control->setInvalid(v); });
    applyIf(props.frameVisible, [&](const auto& v) { control->setFrameVisible(v); });
    applyIf(props.embeddedOnSolidPrimary, [&](const auto& v) { control->setEmbeddedOnSolidPrimary(v); });
    applyIf(props.fontWeight, [&](const auto& v) { control->setFontWeight(v); });
    applyIf(props.minLayoutWidth, [&](const auto& v) { control->setMinLayoutWidth(v); });
    applyIf(props.textAlign, [&](const auto& v) { control->setTextAlign(v); });
    applyCb(std::move(props.onChange), [&](auto&& v) { control->setOnChange(std::move(v)); });
    applyCb(std::move(props.onSubmit), [&](auto&& v) { control->setOnSubmit(std::move(v)); });
    applyCb(std::move(props.onKeyEvent), [&](auto&& v) { control->setOnKeyEvent(std::move(v)); });
    applyCb(std::move(props.onFocusLoss), [&](auto&& v) { control->setOnFocusLoss(std::move(v)); });
    applyIf(props.submitOnFocusLoss, [&](const auto& v) { control->setSubmitOnFocusLoss(v); });
    applyIf(props.enabled, [&](const auto& v) { control->setEnabled(v); });
    applyIf(props.surfaceOpacity, [&](const auto& v) { control->setSurfaceOpacity(v); });
    applyIf(props.surfaceRole, [&](const auto& v) { control->setSurfaceRole(v); });
    applyNodeProps(*control, props);
    return finish(std::move(control), props);
  }

  std::unique_ptr<Button> button(ButtonProps props) {
    auto control = std::make_unique<Button>();
    applyIf(props.text, [&](const auto& v) { control->setText(v); });
    applyIf(props.glyph, [&](const auto& v) { control->setGlyph(v); });
    applyIf(props.fontSize, [&](const auto& v) { control->setFontSize(v); });
    applyIf(props.glyphSize, [&](const auto& v) { control->setGlyphSize(v); });
    applyIf(props.controlHeight, [&](const auto& v) { control->setControlHeight(v); });
    applyIf(props.enabled, [&](const auto& v) { control->setEnabled(v); });
    applyIf(props.selected, [&](const auto& v) { control->setSelected(v); });
    applyIf(props.contentAlign, [&](const auto& v) { control->setContentAlign(v); });
    applyIf(props.variant, [&](const auto& v) { control->setVariant(v); });
    applyIf(props.customPalette, [&](const auto& v) { control->setCustomPalette(v); });
    applyIf(props.surfaceOpacity, [&](const auto& v) { control->setSurfaceOpacity(v); });
    applyCb(std::move(props.onClick), [&](auto&& v) { control->setOnClick(std::move(v)); });
    applyCb(std::move(props.onRightClick), [&](auto&& v) { control->setOnRightClick(std::move(v)); });
    applyCb(std::move(props.onPress), [&](auto&& v) { control->setOnPress(std::move(v)); });
    applyCb(std::move(props.onMotion), [&](auto&& v) { control->setOnMotion(std::move(v)); });
    applyCb(std::move(props.onPointerMotion), [&](auto&& v) { control->setOnPointerMotion(std::move(v)); });
    applyCb(std::move(props.onEnter), [&](auto&& v) { control->setOnEnter(std::move(v)); });
    applyCb(std::move(props.onLeave), [&](auto&& v) { control->setOnLeave(std::move(v)); });
    applyIf(props.badge, [&](const auto& v) { control->setBadge(v); });
    applyIf(props.badgeFontSize, [&](const auto& v) { control->setBadgeFontSize(v); });
    applyIf(props.tooltip, [&](const auto& v) { control->setTooltip(v); });
    applyIf(props.minWidth, [&](const auto& v) { control->setMinWidth(v); });
    applyIf(props.minHeight, [&](const auto& v) { control->setMinHeight(v); });
    applyIf(props.maxWidth, [&](const auto& v) { control->setMaxWidth(v); });
    applyIf(props.maxHeight, [&](const auto& v) { control->setMaxHeight(v); });
    if (props.padding.has_value()
        || props.paddingV.has_value()
        || props.paddingH.has_value()
        || props.paddingTop.has_value()
        || props.paddingRight.has_value()
        || props.paddingBottom.has_value()
        || props.paddingLeft.has_value()) {
      const float allPadding = props.padding.value_or(0.0F);
      const float verticalPadding = props.paddingV.value_or(allPadding);
      const float horizontalPadding = props.paddingH.value_or(allPadding);
      control->setPadding(
          props.paddingTop.value_or(verticalPadding), props.paddingRight.value_or(horizontalPadding),
          props.paddingBottom.value_or(verticalPadding), props.paddingLeft.value_or(horizontalPadding)
      );
    }
    applyIf(props.gap, [&](const auto& v) { control->setGap(v); });
    if (props.styleRadius.has_value()) {
      control->setStyleRadius(*props.styleRadius, props.styleRadiusScale.value_or(1.0F));
    } else {
      applyIf(props.radius, [&](const auto& v) { control->setRadius(v); });
    }
    applyNodeProps(*control, props);
    if (props.configure) {
      props.configure(*control);
    }
    if (props.followsCloseButtons) {
      control->setFollowsCloseButtons(true);
    }
    if (props.out != nullptr) {
      *props.out = control.get();
    }
    return control;
  }

  std::unique_ptr<Label> label(LabelProps props) {
    auto control = std::make_unique<Label>();
    applyIf(props.text, [&](const auto& v) { control->setText(v); });
    applyLabelProps(*control, props);
    applyNodeProps(*control, props);
    return finish(std::move(control), props);
  }

  std::unique_ptr<SelectableLabel> selectableLabel(SelectableLabelProps props) {
    auto control = std::make_unique<SelectableLabel>();
    auto& label = control->label();
    if (props.label.text.has_value()) {
      control->setText(*props.label.text);
    }
    applyLabelProps(label, props.label);
    applyNodeProps(*control, props.label);
    if (props.label.configure) {
      props.label.configure(label);
    }
    if (props.label.out != nullptr) {
      *props.label.out = &label;
    }
    if (props.out != nullptr) {
      *props.out = control.get();
    }
    return control;
  }

  std::unique_ptr<Box> box(BoxProps props) {
    auto control = std::make_unique<Box>();
    if (props.cardStyleScale.has_value()) {
      control->setCardStyle(*props.cardStyleScale, props.cardStyleFillOpacity.value_or(1.0F));
    }
    applyIf(props.fill, [&](const auto& v) { control->setFill(v); });
    if (props.border.has_value()) {
      control->setBorder(*props.border, props.borderWidth.value_or(1.0F));
    }
    if (props.styleRadius.has_value()) {
      control->setStyleRadius(*props.styleRadius, props.styleRadiusScale.value_or(1.0F));
    } else {
      applyIf(props.radius, [&](const auto& v) { control->setRadius(v); });
    }
    applyIf(props.softness, [&](const auto& v) { control->setSoftness(v); });
    applyNodeProps(*control, props);
    return finish(std::move(control), props);
  }

  std::unique_ptr<Glyph> glyph(GlyphProps props) {
    auto control = std::make_unique<Glyph>();
    applyIf(props.glyph, [&](const auto& v) { control->setGlyph(v); });
    applyIf(props.codepoint, [&](const auto& v) { control->setCodepoint(v); });
    applyIf(props.glyphSize, [&](const auto& v) { control->setGlyphSize(v); });
    applyIf(props.color, [&](const auto& v) { control->setColor(v); });
    applyNodeProps(*control, props);
    return finish(std::move(control), props);
  }

  std::unique_ptr<Separator> separator(SeparatorProps props) {
    auto control = std::make_unique<Separator>();
    applyIf(props.color, [&](const auto& v) { control->setColor(v); });
    applyIf(props.thickness, [&](const auto& v) { control->setThickness(v); });
    applyIf(props.spacing, [&](const auto& v) { control->setSpacing(v); });
    applyIf(props.orientation, [&](const auto& v) { control->setOrientation(v); });
    applyIf(props.gradientEdges, [&](const auto& v) { control->setGradientEdges(v); });
    applyNodeProps(*control, props);
    return finish(std::move(control), props);
  }

  std::unique_ptr<Select> select(SelectProps props) {
    auto control = std::make_unique<Select>();
    applyIf(std::move(props.options), [&](auto&& v) { control->setOptions(std::move(v)); });
    applyIf(props.selectedIndex, [&](const auto& v) { control->setSelectedIndex(v); });
    if (props.clearSelection.value_or(false)) {
      control->clearSelection();
    }
    applyIf(props.placeholder, [&](const auto& v) { control->setPlaceholder(v); });
    applyIf(props.fontSize, [&](const auto& v) { control->setFontSize(v); });
    applyIf(props.controlHeight, [&](const auto& v) { control->setControlHeight(v); });
    applyIf(props.horizontalPadding, [&](const auto& v) { control->setHorizontalPadding(v); });
    applyIf(props.glyphSize, [&](const auto& v) { control->setGlyphSize(v); });
    applyIf(std::move(props.optionIndicators), [&](auto&& v) { control->setOptionIndicators(std::move(v)); });
    applyIf(std::move(props.colorSwatchPreviews), [&](auto&& v) { control->setColorSwatchPreviews(std::move(v)); });
    applyIf(props.notifyOnReselect, [&](const auto& v) { control->setNotifyOnReselect(v); });
    applyIf(props.enabled, [&](const auto& v) { control->setEnabled(v); });
    applyIf(props.surfaceOpacity, [&](const auto& v) { control->setSurfaceOpacity(v); });
    applyCb(std::move(props.onSelectionChanged), [&](auto&& v) { control->setOnSelectionChanged(std::move(v)); });
    applyNodeProps(*control, props);
    return finish(std::move(control), props);
  }

  std::unique_ptr<Slider> slider(SliderProps props) {
    auto control = std::make_unique<Slider>();
    if (props.minValue.has_value() || props.maxValue.has_value()) {
      control->setRange(props.minValue.value_or(control->minValue()), props.maxValue.value_or(control->maxValue()));
    }
    applyIf(props.step, [&](const auto& v) { control->setStep(v); });
    applyIf(props.value, [&](const auto& v) { control->setValue(v); });
    applyIf(props.enabled, [&](const auto& v) { control->setEnabled(v); });
    applyIf(props.trackHeight, [&](const auto& v) { control->setTrackHeight(v); });
    applyIf(props.thumbSize, [&](const auto& v) { control->setThumbSize(v); });
    applyIf(props.controlHeight, [&](const auto& v) { control->setControlHeight(v); });
    applyIf(props.wheelAdjustEnabled, [&](const auto& v) { control->setWheelAdjustEnabled(v); });
    applyCb(std::move(props.onValueChanged), [&](auto&& v) { control->setOnValueChanged(std::move(v)); });
    applyCb(std::move(props.onDragEnd), [&](auto&& v) { control->setOnDragEnd(std::move(v)); });
    applyNodeProps(*control, props);
    return finish(std::move(control), props);
  }

  std::unique_ptr<RangeSlider> rangeSlider(RangeSliderProps props) {
    auto control = std::make_unique<RangeSlider>();
    if (props.minValue.has_value() || props.maxValue.has_value()) {
      control->setRange(props.minValue.value_or(control->minValue()), props.maxValue.value_or(control->maxValue()));
    }
    applyIf(props.step, [&](const auto& v) { control->setStep(v); });
    if (props.lowValue.has_value() || props.highValue.has_value()) {
      control->setValues(props.lowValue.value_or(control->lowValue()), props.highValue.value_or(control->highValue()));
    }
    applyIf(props.enabled, [&](const auto& v) { control->setEnabled(v); });
    applyIf(props.trackHeight, [&](const auto& v) { control->setTrackHeight(v); });
    applyIf(props.thumbSize, [&](const auto& v) { control->setThumbSize(v); });
    applyIf(props.controlHeight, [&](const auto& v) { control->setControlHeight(v); });
    applyCb(std::move(props.onLowChanged), [&](auto&& v) { control->setOnLowChanged(std::move(v)); });
    applyCb(std::move(props.onHighChanged), [&](auto&& v) { control->setOnHighChanged(std::move(v)); });
    applyCb(std::move(props.onDragEnd), [&](auto&& v) { control->setOnDragEnd(std::move(v)); });
    applyNodeProps(*control, props);
    return finish(std::move(control), props);
  }

  std::unique_ptr<Segmented> segmented(SegmentedProps props) {
    auto control = std::make_unique<Segmented>();
    applyIf(props.fontSize, [&](const auto& v) { control->setFontSize(v); });
    applyIf(props.scale, [&](const auto& v) { control->setScale(v); });
    applyIf(props.compact, [&](const auto& v) { control->setCompact(v); });
    applyIf(props.enabled, [&](const auto& v) { control->setEnabled(v); });
    applyIf(props.surfaceOpacity, [&](const auto& v) { control->setSurfaceOpacity(v); });
    applyIf(props.surfaceRole, [&](const auto& v) { control->setSurfaceRole(v); });
    applyIf(props.equalSegmentWidths, [&](const auto& v) { control->setEqualSegmentWidths(v); });
    if (props.options.has_value()) {
      std::size_t index = 0;
      for (const auto& option : *props.options) {
        control->addOption(option.label, option.glyph);
        if (!option.tooltip.empty()) {
          control->setOptionTooltip(index, option.tooltip);
        }
        ++index;
      }
    }
    applyIf(props.selectedIndex, [&](const auto& v) { control->setSelectedIndex(v); });
    applyCb(std::move(props.onChange), [&](auto&& v) { control->setOnChange(std::move(v)); });
    applyNodeProps(*control, props);
    return finish(std::move(control), props);
  }

  std::unique_ptr<ScrollView> scrollView(ScrollViewProps props) {
    auto control = std::make_unique<ScrollView>();
    applyIf(props.orientation, [&](const auto& v) { control->setOrientation(v); });
    applyIf(props.contentScale, [&](const auto& v) { control->setContentScale(v); });
    if (props.state != nullptr) {
      control->bindState(props.state);
    }
    applyIf(props.scrollbarVisible, [&](const auto& v) { control->setScrollbarVisible(v); });
    applyIf(props.viewportPaddingH, [&](const auto& v) { control->setViewportPaddingH(v); });
    applyIf(props.viewportPaddingV, [&](const auto& v) { control->setViewportPaddingV(v); });
    applyIf(props.fill, [&](const auto& v) { control->setFill(v); });
    if (props.styleRadius.has_value()) {
      control->setStyleRadius(*props.styleRadius, props.styleRadiusScale.value_or(1.0F));
    } else {
      applyIf(props.radius, [&](const auto& v) { control->setRadius(v); });
    }
    applyIf(props.softness, [&](const auto& v) { control->setSoftness(v); });
    applyIf(props.minWidth, [&](const auto& v) { control->setMinWidth(v); });
    applyIf(props.minHeight, [&](const auto& v) { control->setMinHeight(v); });
    applyIf(props.fillWidth, [&](const auto& v) { control->setFillWidth(v); });
    applyIf(props.fillHeight, [&](const auto& v) { control->setFillHeight(v); });
    applyCb(std::move(props.onScrollChanged), [&](auto&& v) { control->setOnScrollChanged(std::move(v)); });
    applyNodeProps(*control, props);
    return finish(std::move(control), props);
  }

  std::unique_ptr<VirtualGridView> virtualGridView(VirtualGridViewProps props) {
    auto control = std::make_unique<VirtualGridView>();
    applyIf(props.contentScale, [&](const auto& v) { control->setScale(v); });
    applyIf(props.columns, [&](const auto& v) { control->setColumns(v); });
    applyIf(props.minCellWidth, [&](const auto& v) { control->setMinCellWidth(v); });
    applyIf(props.cellHeight, [&](const auto& v) { control->setCellHeight(v); });
    applyIf(props.squareCells, [&](const auto& v) { control->setSquareCells(v); });
    applyIf(props.columnGap, [&](const auto& v) { control->setColumnGap(v); });
    applyIf(props.rowGap, [&](const auto& v) { control->setRowGap(v); });
    applyIf(props.overscanRows, [&](const auto& v) { control->setOverscanRows(v); });
    applyIf(props.itemCursorShape, [&](const auto& v) { control->setItemCursorShape(v); });
    if (props.scrollbarVisible.has_value()) {
      control->scrollView().setScrollbarVisible(*props.scrollbarVisible);
    }
    if (props.scrollCardStyleScale.has_value()) {
      control->scrollView().setCardStyle(*props.scrollCardStyleScale);
    }
    if (props.state != nullptr) {
      control->bindScrollState(props.state);
    }
    if (props.adapter != nullptr) {
      control->setAdapter(props.adapter);
    }
    applyNodeProps(*control, props);
    applyCb(std::move(props.onSelectionChanged), [&](auto&& v) { control->setOnSelectionChanged(std::move(v)); });
    return finish(std::move(control), props);
  }

  std::unique_ptr<VirtualListView> virtualListView(VirtualListViewProps props) {
    auto control = std::make_unique<VirtualListView>();
    applyIf(props.contentScale, [&](const auto& v) { control->setContentScale(v); });
    applyIf(props.itemGap, [&](const auto& v) { control->setItemGap(v); });
    applyIf(props.overscanItems, [&](const auto& v) { control->setOverscanItems(v); });
    if (props.state != nullptr) {
      control->bindScrollState(props.state);
    }
    if (props.adapter != nullptr) {
      control->setAdapter(props.adapter);
    }
    applyNodeProps(*control, props);
    return finish(std::move(control), props);
  }

  std::unique_ptr<Toggle> toggle(ToggleProps props) {
    auto control = std::make_unique<Toggle>();
    applyIf(props.scale, [&](const auto& v) { control->setScale(v); });
    applyIf(props.toggleSize, [&](const auto& v) { control->setToggleSize(v); });
    if (props.checkedImmediate.has_value()) {
      control->setCheckedImmediate(*props.checkedImmediate);
    } else if (props.checked.has_value()) {
      control->setChecked(*props.checked);
    }
    applyIf(props.enabled, [&](const auto& v) { control->setEnabled(v); });
    applyCb(std::move(props.onChange), [&](auto&& v) { control->setOnChange(std::move(v)); });
    applyNodeProps(*control, props);
    return finish(std::move(control), props);
  }

  std::unique_ptr<Checkbox> checkbox(CheckboxProps props) {
    auto control = std::make_unique<Checkbox>();
    applyIf(props.checked, [&](const auto& v) { control->setChecked(v); });
    applyIf(props.enabled, [&](const auto& v) { control->setEnabled(v); });
    applyIf(props.scale, [&](const auto& v) { control->setScale(v); });
    if (props.checkedFill.has_value() || props.checkedBorder.has_value() || props.checkedGlyph.has_value()) {
      control->setCheckedColors(props.checkedFill, props.checkedBorder, props.checkedGlyph);
    }
    applyCb(std::move(props.onChange), [&](auto&& v) { control->setOnChange(std::move(v)); });
    applyNodeProps(*control, props);
    return finish(std::move(control), props);
  }

  std::unique_ptr<RadioButton> radioButton(RadioButtonProps props) {
    auto control = std::make_unique<RadioButton>();
    applyIf(props.scale, [&](const auto& v) { control->setScale(v); });
    applyIf(props.checked, [&](const auto& v) { control->setChecked(v); });
    applyIf(props.enabled, [&](const auto& v) { control->setEnabled(v); });
    applyCb(std::move(props.onChange), [&](auto&& v) { control->setOnChange(std::move(v)); });
    applyNodeProps(*control, props);
    return finish(std::move(control), props);
  }

  std::unique_ptr<Stepper> stepper(StepperProps props) {
    auto control = std::make_unique<Stepper>();
    applyIf(props.scale, [&](const auto& v) { control->setScale(v); });
    if (props.minValue.has_value() || props.maxValue.has_value()) {
      control->setRange(props.minValue.value_or(control->minValue()), props.maxValue.value_or(control->maxValue()));
    }
    applyIf(props.step, [&](const auto& v) { control->setStep(v); });
    applyIf(std::move(props.valueSuffix), [&](auto&& v) { control->setValueSuffix(std::move(v)); });
    applyIf(props.value, [&](const auto& v) { control->setValue(v); });
    applyIf(props.enabled, [&](const auto& v) { control->setEnabled(v); });
    applyIf(props.surfaceOpacity, [&](const auto& v) { control->setSurfaceOpacity(v); });
    applyCb(std::move(props.onValueChanged), [&](auto&& v) { control->setOnValueChanged(std::move(v)); });
    applyCb(std::move(props.onValueCommitted), [&](auto&& v) { control->setOnValueCommitted(std::move(v)); });
    applyNodeProps(*control, props);
    return finish(std::move(control), props);
  }

  std::unique_ptr<KeybindRecorder> keybindRecorder(KeybindRecorderProps props) {
    auto control = std::make_unique<KeybindRecorder>();
    applyIf(props.scale, [&](const auto& v) { control->setScale(v); });
    if (props.chord.has_value()) {
      control->setChord(props.chord);
    }
    applyIf(props.unsetPlaceholder, [&](const auto& v) { control->setUnsetPlaceholder(v); });
    applyIf(props.recordingPlaceholder, [&](const auto& v) { control->setRecordingPlaceholder(v); });
    applyIf(props.modifierPolicy, [&](const auto& v) { control->setModifierPolicy(v); });
    applyIf(props.enabled, [&](const auto& v) { control->setEnabled(v); });
    applyCb(std::move(props.onCommit), [&](auto&& v) { control->setOnCommit(std::move(v)); });
    applyCb(std::move(props.onReject), [&](auto&& v) { control->setOnReject(std::move(v)); });
    applyNodeProps(*control, props);
    return finish(std::move(control), props);
  }

  std::unique_ptr<Spinner> spinner(SpinnerProps props) {
    auto control = std::make_unique<Spinner>();
    applyIf(props.color, [&](const auto& v) { control->setColor(v); });
    applyIf(props.spinnerSize, [&](const auto& v) { control->setSpinnerSize(v); });
    applyIf(props.thickness, [&](const auto& v) { control->setThickness(v); });
    if (props.spinning.has_value()) {
      if (*props.spinning) {
        control->start();
      } else {
        control->stop();
      }
    }
    applyNodeProps(*control, props);
    return finish(std::move(control), props);
  }

  std::unique_ptr<ProgressBar> progressBar(ProgressBarProps props) {
    auto control = std::make_unique<ProgressBar>();
    applyIf(props.fill, [&](const auto& v) { control->setFill(v); });
    applyIf(props.track, [&](const auto& v) { control->setTrack(v); });
    if (props.styleRadius.has_value()) {
      control->setStyleRadius(*props.styleRadius, props.styleRadiusScale.value_or(1.0F));
    } else {
      applyIf(props.radius, [&](const auto& v) { control->setRadius(v); });
    }
    applyIf(props.softness, [&](const auto& v) { control->setSoftness(v); });
    applyIf(props.orientation, [&](const auto& v) { control->setOrientation(v); });
    applyIf(props.progress, [&](const auto& v) { control->setProgress(v); });
    applyNodeProps(*control, props);
    return finish(std::move(control), props);
  }

  std::unique_ptr<Spacer> spacer() { return std::make_unique<Spacer>(); }

} // namespace ui
