#pragma once

struct OutputHandle;

class OutputLifecycleObserver {
public:
  virtual ~OutputLifecycleObserver() = default;
  virtual void onOutputAdded(OutputHandle* output) = 0;
  virtual void onOutputRemoved(OutputHandle* output) = 0;
};
