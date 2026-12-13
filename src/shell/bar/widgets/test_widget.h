#pragma once

#include "shell/bar/widget.h"

#include <cstdint>

class Glyph;
struct OutputHandle;

class TestWidget : public Widget {
public:
  TestWidget(OutputHandle* output);

  void create() override;

private:
  void doLayout(Renderer& renderer, float containerWidth, float containerHeight) override;
  Glyph* m_glyph = nullptr;
};
