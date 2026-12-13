#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

struct LogicalRect {
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;
};

struct ScreencopyImage {
  int width = 0;
  int height = 0;
  bool yInvert = false;
  std::vector<std::uint8_t> rgba;
};
