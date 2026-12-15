#include "security/secret_store.h"
#include "security/storage_key_provider.h"
#include "shell/display/clipboard_poll_source.h"
#include "shell/display/clipboard_service.h"
#include "tests/test_check.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <poll.h>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

  class UnavailableSecretBackend final : public security::SecretStoreBackend {
  public:
    security::SecretStoreBackendResult probe(security::SecretStoreCancellation&) override { return unavailable(); }

    security::SecretStoreBackendResult
    lookup(const security::SecretStoreAttributes&, security::SecretStoreCancellation&) override {
      return unavailable();
    }

    security::SecretStoreBackendResult store(
        const security::SecretStoreAttributes&, std::span<const std::uint8_t>, const std::string&,
        security::SecretStoreCancellation&
    ) override {
      return unavailable();
    }

    security::SecretStoreBackendResult
    erase(const security::SecretStoreAttributes&, security::SecretStoreCancellation&) override {
      return unavailable();
    }

  private:
    static security::SecretStoreBackendResult unavailable() {
      return {
          .status = security::SecretStoreStatus::Unavailable,
          .errorCategory = security::SecretStoreErrorCategory::ProviderUnavailable,
      };
    }
  };

  std::vector<std::uint8_t> bytesOf(std::string_view text) { return {text.begin(), text.end()}; }

  // filler distinguishes payloads: identical bytes are deduplicated against the
  // most recent entry, so same-content images would never reach the budget.
  std::vector<std::uint8_t> pngPayloadOfSize(std::size_t bytes, bool complete, std::uint8_t filler = 0x40) {
    std::vector<std::uint8_t> data(bytes, filler);
    std::ranges::copy(std::to_array<std::uint8_t>({0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A}), data.begin());
    if (complete) {
      const std::vector<std::uint8_t> trailer = {0x00, 0x00, 0x00, 0x00, 0x49, 0x45,
                                                 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};
      data.insert(data.end(), trailer.begin(), trailer.end());
    }
    return data;
  }

  std::vector<std::uint8_t> pngPayload(bool complete) { return pngPayloadOfSize(256, complete); }

} // namespace

class ClipboardServiceTestAccess {
public:
  security::SecretStore store{std::make_unique<UnavailableSecretBackend>()};
  security::StorageKeyProvider keys{store};
  ClipboardService clipboard{keys};
  std::vector<std::string> offeredMimeTypes;
  int claims = 0;

  ClipboardServiceTestAccess() {
    clipboard.m_nativeCopy = [this](const auto& types, const auto& data) {
      TEST_CHECK(data && !data->empty());
      offeredMimeTypes = types;
      ++claims;
      return true;
    };
  }

  void receive(std::vector<std::string> types, std::vector<std::uint8_t> payload) {
    clipboard.selectionOwnerChanged(true);
    TEST_CHECK(clipboard.beginSelectionRead(std::move(types)));
    clipboard.m_activeRead.buffer = std::move(payload);
    clipboard.finishRead();
  }

  void ownerExited() { clipboard.selectionOwnerChanged(false); }
};

int main() {
  {
    // A complete image whose owner exits is claimed back by the shell.
    ClipboardServiceTestAccess harness;
    harness.receive({"image/png"}, pngPayload(/*complete=*/true));
    TEST_CHECK(harness.claims == 0);

    harness.ownerExited();
    harness.clipboard.flushPendingOrphanAdopt();
    TEST_CHECK(harness.claims == 1);
    TEST_CHECK(harness.offeredMimeTypes == std::vector<std::string>{"image/png"});
  }

  {
    // Text keeps its aliases, because those are the same bytes.
    ClipboardServiceTestAccess harness;
    harness.receive({"text/plain;charset=utf-8"}, bytesOf("hello"));
    harness.ownerExited();
    harness.clipboard.flushPendingOrphanAdopt();
    TEST_CHECK(harness.claims == 1);
    TEST_CHECK(std::ranges::find(harness.offeredMimeTypes, "text/plain") != harness.offeredMimeTypes.end());
  }

  {
    // A payload cut short by the owner dying mid-transfer must not be re-offered.
    ClipboardServiceTestAccess harness;
    harness.receive({"image/png"}, pngPayload(/*complete=*/false));
    harness.ownerExited();
    harness.clipboard.flushPendingOrphanAdopt();
    TEST_CHECK(harness.claims == 0);
  }

  {
    // Off means off.
    ClipboardServiceTestAccess harness;
    harness.clipboard.setKeepFromClosedApps(false);
    harness.receive({"image/png"}, pngPayload(/*complete=*/true));
    harness.ownerExited();
    harness.clipboard.flushPendingOrphanAdopt();
    TEST_CHECK(harness.claims == 0);
  }

  {
    // Only the current selection is eligible: a superseded one must not come
    // back when a later owner exits.
    ClipboardServiceTestAccess harness;
    harness.receive({"text/plain;charset=utf-8"}, bytesOf("first"));
    harness.receive({"text/plain;charset=utf-8"}, bytesOf("second"));
    harness.ownerExited();
    harness.clipboard.flushPendingOrphanAdopt();
    TEST_CHECK(harness.claims == 1);

    const auto& history = harness.clipboard.history();
    TEST_CHECK(!history.empty());
    const auto& newest = history.front();
    TEST_CHECK(std::string(newest.data.begin(), newest.data.end()) == "second");
  }

  {
    // Larger than the old single 10 MiB cap and than any sane text item, but
    // ordinary for a full-screen screenshot: read in full, adopted, and kept in
    // history under the image limit.
    constexpr std::size_t kTwelveMiB = 12U * 1024U * 1024U;
    ClipboardServiceTestAccess harness;
    harness.receive({"image/png"}, pngPayloadOfSize(kTwelveMiB, /*complete=*/true));

    const auto& history = harness.clipboard.history();
    TEST_CHECK(!history.empty());
    TEST_CHECK(history.front().byteSize >= kTwelveMiB);

    harness.ownerExited();
    harness.clipboard.flushPendingOrphanAdopt();
    TEST_CHECK(harness.claims == 1);
  }

  {
    // Text gets the much lower limit: too large for history, but still worth
    // keeping alive so it can be pasted.
    constexpr std::size_t kFiveMiB = 5U * 1024U * 1024U;
    ClipboardServiceTestAccess harness;
    harness.receive({"text/plain;charset=utf-8"}, std::vector<std::uint8_t>(kFiveMiB, 'x'));
    TEST_CHECK(harness.clipboard.history().empty());

    harness.ownerExited();
    harness.clipboard.flushPendingOrphanAdopt();
    TEST_CHECK(harness.claims == 1);
  }

  {
    // A transient null selection during handoff must not re-offer stale backup
    // before the replacement offer arrives in the same dispatch batch.
    ClipboardServiceTestAccess harness;
    harness.receive({"text/plain;charset=utf-8"}, bytesOf("old"));
    harness.ownerExited();
    harness.receive({"text/plain;charset=utf-8"}, bytesOf("new"));
    harness.clipboard.flushPendingOrphanAdopt();
    TEST_CHECK(harness.claims == 0);

    const auto& history = harness.clipboard.history();
    TEST_CHECK(!history.empty());
    TEST_CHECK(std::string(history.front().data.begin(), history.front().data.end()) == "new");
  }

  {
    // The adoption queued by a NULL selection has to survive a main loop that
    // dispatches a source only on a ready fd or an advertised timeout: with no
    // transfer in flight the clipboard has no fd to be woken on.
    ClipboardServiceTestAccess harness;
    ClipboardPollSource source(harness.clipboard);
    harness.receive({"text/plain;charset=utf-8"}, bytesOf("orphan"));
    TEST_CHECK(source.pollTimeoutMs() < 0);

    harness.ownerExited();
    std::vector<pollfd> fds;
    const std::size_t start = source.addPollFds(fds);
    TEST_CHECK(fds.empty());
    TEST_CHECK(source.pollTimeoutMs() == 0);

    source.dispatch(fds, start);
    TEST_CHECK(harness.claims == 1);
    TEST_CHECK(source.pollTimeoutMs() < 0);
  }

  {
    // Byte pressure must give up images, not the text behind them: the text was
    // copied first, so an oldest-first policy would drop it.
    constexpr std::size_t kImageBytes = 512U * 1024U;
    ClipboardServiceTestAccess harness;
    harness.clipboard.setMaxHistoryBytesForTesting(1024U * 1024U);

    harness.receive({"text/plain;charset=utf-8"}, bytesOf("keep me"));
    for (int i = 0; i < 3; ++i) {
      harness.receive({"image/png"}, pngPayloadOfSize(kImageBytes, true, static_cast<std::uint8_t>(0x10 + i)));
    }

    const auto& history = harness.clipboard.history();
    const bool textSurvived = std::ranges::any_of(history, [](const ClipboardEntry& entry) {
      return !entry.isImage() && std::string(entry.data.begin(), entry.data.end()) == "keep me";
    });
    const auto images = std::ranges::count_if(history, [](const ClipboardEntry& entry) { return entry.isImage(); });

    TEST_CHECK(textSurvived);
    TEST_CHECK(images == 1);
  }

  {
    // With no images left to give up, the budget still has to be honoured, and
    // eviction has to terminate.
    ClipboardServiceTestAccess harness;
    harness.clipboard.setMaxHistoryBytesForTesting(16);

    for (int i = 0; i < 3; ++i) {
      harness.receive(
          {"text/plain;charset=utf-8"}, bytesOf(std::string("0123456789abcdefghi") + static_cast<char>('a' + i))
      );
    }
    TEST_CHECK(harness.clipboard.history().empty());
  }

  {
    // clearUnpinnedHistory() is the whole of what a clear offers: pinned entries are
    // the only thing it spares, so with nothing pinned it empties the history and
    // callers need no "clear everything" special case.
    ClipboardServiceTestAccess harness;

    for (int i = 0; i < 3; ++i) {
      harness.receive({"text/plain;charset=utf-8"}, bytesOf(std::string("entry ") + static_cast<char>('a' + i)));
    }
    TEST_CHECK(harness.clipboard.history().size() == 3);

    harness.clipboard.clearUnpinnedHistory();
    TEST_CHECK(harness.clipboard.history().empty());

    for (int i = 0; i < 3; ++i) {
      harness.receive({"text/plain;charset=utf-8"}, bytesOf(std::string("entry ") + static_cast<char>('x' + i)));
    }
    // Newest first, so "entry z" sits at the front.
    TEST_CHECK(harness.clipboard.setEntryPinned(2, true));

    harness.clipboard.clearUnpinnedHistory();
    const auto& survivors = harness.clipboard.history();
    TEST_CHECK(survivors.size() == 1);
    TEST_CHECK(!survivors.empty());
    TEST_CHECK(survivors.front().pinned);
    TEST_CHECK(std::string(survivors.front().data.begin(), survivors.front().data.end()) == "entry x");
  }

  {
    // A password manager marks its copies with a hint (#4457): they must paste
    // into shell fields, yet never reach history or outlive their owner.
    ClipboardServiceTestAccess harness;
    harness.receive({"text/plain;charset=utf-8"}, bytesOf("old"));

    harness.receive({"text/plain;charset=utf-8", "x-kde-passwordManagerHint"}, bytesOf("secret"));

    TEST_CHECK(harness.clipboard.clipboardText() == "secret");
    const auto& history = harness.clipboard.history();
    TEST_CHECK(history.size() == 1);
    TEST_CHECK(std::string(history.front().data.begin(), history.front().data.end()) == "old");

    harness.ownerExited();
    harness.clipboard.flushPendingOrphanAdopt();
    TEST_CHECK(harness.claims == 0);
    TEST_CHECK(!harness.clipboard.clipboardText().has_value());
  }

  {
    // Copying text equal to a pin is deduplicated out of history, but it is
    // still the live selection and has to be what pastes.
    ClipboardServiceTestAccess harness;
    harness.receive({"text/plain;charset=utf-8"}, bytesOf("pinned"));
    TEST_CHECK(harness.clipboard.setEntryPinned(0, true));
    harness.receive({"text/plain;charset=utf-8"}, bytesOf("other"));
    harness.receive({"text/plain;charset=utf-8"}, bytesOf("pinned"));
    TEST_CHECK(harness.clipboard.clipboardText() == "pinned");
  }

  {
    // Scripts copy with an explicit type; text still gets the aliases GTK apps paste from.
    ClipboardServiceTestAccess harness;
    TEST_CHECK(harness.clipboard.copyText("100.64.0.1", "text/plain"));
    TEST_CHECK(harness.offeredMimeTypes == std::vector<std::string>{"text/plain", "text/plain;charset=utf-8"});

    TEST_CHECK(harness.clipboard.copyText("<b>hi</b>", "text/html"));
    TEST_CHECK(harness.offeredMimeTypes == std::vector<std::string>{"text/html"});
  }

  return 0;
}
