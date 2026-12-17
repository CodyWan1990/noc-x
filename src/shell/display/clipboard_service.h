#pragma once

#include "config/config_limits.h"
#include "core/text_clipboard.h"
#include "security/storage_key_provider.h"
#include "shell/display/clipboard_thumbnailer.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace x11 {
  class Clipboard;
}

enum class ClipboardPersistenceState {
  Opening,
  Ready,
  Unavailable,
  Cancelled,
  DeniedOrLocked,
  MissingKey,
  RecoveryRequired,
  BackendError,
};

struct ClipboardEntry {
  std::string storageId;
  std::string payloadPath;
  std::vector<std::string> mimeTypes;
  std::string dataMimeType;
  std::vector<std::uint8_t> data;
  std::size_t byteSize = 0;
  bool payloadLoaded = true;
  std::string textPreview;
  std::chrono::system_clock::time_point capturedAt;
  std::chrono::steady_clock::time_point timestamp;
  bool pinned = false;

  bool isImage() const;
};

class ClipboardService : public TextClipboard {
public:
  using ChangeCallback = std::function<void()>;

  explicit ClipboardService(security::StorageKeyProvider& storageKeyProvider);
  ~ClipboardService() override;

  ClipboardService(const ClipboardService&) = delete;
  ClipboardService& operator=(const ClipboardService&) = delete;

  bool isAvailable() const noexcept;
  const std::deque<ClipboardEntry>& history() const noexcept;
  std::uint64_t changeSerial() const noexcept;
  ClipboardPersistenceState persistenceState() const noexcept;
  bool persistenceMigrationPending() const noexcept;
  void flushPendingOrphanAdopt();
  bool hasPendingOrphanAdopt() const noexcept;

  void syncPersistence();
  void retryPersistence();
  [[nodiscard]] bool clearEncryptedPersistenceForRecovery();
  bool hasEncryptedPersistence() const;
  bool ensureEntryLoaded(std::size_t index);
  std::optional<std::string> imageDataUri(std::size_t index);
  struct ImageThumbnailLookup {
    const ClipboardThumbnailer::Thumbnail* thumbnail = nullptr;
    // False when the entry cannot use the thumbnailer (not a stored raster image); use imageDataUri() then.
    bool supported = false;
  };
  // Small list preview of a stored image, decoded off the main thread. While it is pending the result has
  // supported set and no thumbnail; the thumbnail-ready callback fires once it lands.
  ImageThumbnailLookup imageThumbnail(std::size_t index, int targetPx);
  void setThumbnailReadyCallback(std::function<void()> callback);
  std::optional<std::string> exportEntryForExternalTool(std::size_t index);
  void evictEntryPayload(std::size_t index);
  void evictAllPayloads();
  // TextClipboard implementation (used by UI controls for copy/paste). Reflects
  // the live selection, not history: a copy history declines to keep (password
  // hint, duplicate of a pin, blank or oversized text) is still what pastes.
  std::optional<std::string> clipboardText() override;
  void setClipboardText(std::string text) override;

  // When disabled, the live clipboard transport stays active (so basic
  // copy/paste keeps working) but history is neither accumulated nor persisted.
  void setHistoryRetentionEnabled(bool enabled);
  void setMaxHistoryEntries(std::size_t maxEntries);

  // A display selection is served by the client that owns it, so it disappears
  // when that client exits. When enabled, the shell claims the selection back
  // with the payload it already read, keeping the last copied item pasteable.
  // This is about the live selection, not the stored history, so it applies
  // regardless of history retention.
  void setKeepFromClosedApps(bool enabled);

  // Test seam: the byte budget is a constant in production, and reaching it for
  // real would mean pushing hundreds of megabytes through the transport.
  void setMaxHistoryBytesForTesting(std::size_t maxBytes);

  bool copyText(std::string text);
  bool copyText(std::string text, const std::string& mimeType);
  bool copyImagePng(std::vector<std::uint8_t> png);
  bool copyEntry(const ClipboardEntry& entry);
  bool promoteEntry(std::size_t index);
  bool setEntryPinned(std::size_t index, bool pinned);
  bool removeHistoryEntry(std::size_t index);
  void clearUnpinnedHistory();
  void clearHistory();
  void setChangeCallback(ChangeCallback callback);
  void setPersistenceChangeCallback(ChangeCallback callback);

private:
  friend class ClipboardServiceTestAccess;
  friend class x11::Clipboard;

  static constexpr std::size_t kMaxSelectionBackupBytes = 200U * 1024U * 1024U;
  std::function<bool(const std::vector<std::string>&, std::shared_ptr<const std::vector<std::uint8_t>>)> m_nativeCopy;

  struct ActiveRead {
    std::string mimeType;
    std::vector<std::uint8_t> buffer;
    std::vector<std::string> offeredMimeTypes;
    // Set for selections advertising a password-manager hint: the text is kept
    // for paste only, never in history or the backup used for adoption.
    bool sensitive = false;
  };

  // The payload of the current selection, kept so it can be re-offered when its
  // owner exits. Deliberately not subject to the history entry cap: an item too
  // large to store is still one the user expects to be able to paste.
  struct SelectionBackup {
    std::vector<std::string> mimeTypes;
    std::string dataMimeType;
    std::shared_ptr<const std::vector<std::uint8_t>> data;
  };

  void selectionOwnerChanged(bool hasOwner);
  void cancelActiveRead();
  bool beginSelectionRead(std::vector<std::string> mimeTypes);
  void finishRead();
  void setSelectionText(std::optional<std::string> text);
  static bool payloadLooksComplete(std::string_view mimeType, std::span<const std::uint8_t> data);
  void addToHistory(ClipboardEntry entry);
  std::size_t pinnedCount() const noexcept;
  void activatePersistenceKey(security::SecureKey key);
  void setPersistenceState(ClipboardPersistenceState state, bool migrationPending);
  [[nodiscard]] bool loadPersistedHistory();
  [[nodiscard]] bool loadEncryptedHistory();
  [[nodiscard]] bool migrateLegacyHistory();
  bool parseManifest(std::span<const std::uint8_t> contents, bool legacy, std::deque<ClipboardEntry>& entries) const;
  void mergePersistedHistory(std::deque<ClipboardEntry> entries);
  [[nodiscard]] bool removeLegacyStorage();
  bool persistHistory(bool force = false);
  void trimHistoryToBudget();
  [[nodiscard]] bool loadEntryPayload(ClipboardEntry& entry);
  [[nodiscard]] static bool loadLegacyEntryPayload(ClipboardEntry& entry);
  static void evictPayloadData(ClipboardEntry& entry);
  static std::string stateDirectory();
  static std::string manifestPath();
  static std::string legacyManifestPath();
  static std::string entriesDirectory();
  static std::string payloadPathForId(std::string_view storageId);
  static std::string legacyPayloadPathForId(std::string_view storageId);
  static bool isValidStorageId(std::string_view storageId);
  static std::string generateStorageId();
  static std::string chooseMimeType(const std::vector<std::string>& types);
  static bool isTextMimeType(std::string_view mimeType);
  static std::vector<std::string> mimeTypesForPayload(const std::string& dataMimeType);
  static std::size_t maxEntryBytesFor(std::string_view mimeType);
  static bool isEmptyTextPayload(const std::vector<std::uint8_t>& data);
  static std::string buildTextPreview(const std::vector<std::uint8_t>& data);
  bool copyData(const std::vector<std::string>& mimeTypes, std::vector<std::uint8_t> data);
  bool copyData(const std::vector<std::string>& mimeTypes, std::shared_ptr<const std::vector<std::uint8_t>> data);
  void notifyChanged() const;

  ActiveRead m_activeRead;
  std::deque<ClipboardEntry> m_history;
  std::size_t m_historyBytes = 0;
  std::uint64_t m_changeSerial = 0;
  bool m_historyRetention = true;
  bool m_keepFromClosedApps = true;
  bool m_pendingOrphanAdopt = false;
  std::size_t m_maxHistoryBytes;
  std::optional<SelectionBackup> m_selectionBackup;
  // Text of the live selection, or nullopt when it is empty or not text.
  std::optional<std::string> m_selectionText;
  std::size_t m_maxHistoryEntries = static_cast<std::size_t>(noctalia::config::kClipboardHistoryDefaultEntries);
  security::StorageKeyProvider& m_storageKeyProvider;
  std::optional<security::SecureKey> m_dataKey;
  ClipboardThumbnailer m_thumbnailer;
  ClipboardPersistenceState m_persistenceState = ClipboardPersistenceState::Opening;
  bool m_persistenceMigrationPending = false;
  ChangeCallback m_changeCallback;
  ChangeCallback m_persistenceChangeCallback;
};
