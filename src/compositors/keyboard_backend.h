#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

struct KeyboardLayoutState {
  std::vector<std::string> names;
  int currentIndex = -1;
};

class KeyboardLayoutBackend {
public:
  using ChangeCallback = std::function<void()>;

  virtual ~KeyboardLayoutBackend() = default;

  virtual bool isAvailable() const noexcept = 0;
  virtual bool cycleLayout() const = 0;
  virtual std::optional<KeyboardLayoutState> layoutState() const = 0;
  virtual std::optional<std::string> currentLayoutName() const = 0;
  virtual void setChangeCallback(ChangeCallback callback) = 0;
};
