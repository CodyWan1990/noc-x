#pragma once

#include "core/poll_source.h"
#include "shell/display/clipboard_service.h"

class ClipboardPollSource final : public PollSource {
public:
  explicit ClipboardPollSource(ClipboardService& clipboard) : m_clipboard(clipboard) {}

  int pollTimeoutMs() const override { return m_clipboard.hasPendingOrphanAdopt() ? 0 : -1; }

  void dispatch(const std::vector<pollfd>&, std::size_t) override { m_clipboard.flushPendingOrphanAdopt(); }

protected:
  void doAddPollFds(std::vector<pollfd>&) override {}

private:
  ClipboardService& m_clipboard;
};
