#pragma once
#include <windows.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

#include "App.h"
#include "Json.h"

inline constexpr UINT kCollabEventMessage = WM_APP + 12;

struct RemotePeer {
  int64_t userId = 0;
  std::string username;
  std::string nickname;  // empty when the user has not set one
  const std::string& displayName() const { return nickname.empty() ? username : nickname; }
  std::string color;  // "#RRGGBB"
  std::string tab;    // "graph" | "gui" | ...
  std::string scriptId;
  float cursorX = 0.0f;
  float cursorY = 0.0f;
  bool hasCursor = false;
  float cursorVX = 0.0f;  // sender's pointer velocity, units per second
  float cursorVY = 0.0f;
  bool hasVelocity = false;  // false for senders or servers that predate velocity
  std::string selectedNodeId;
  std::string guiPresetId;
  std::string guiScreen;
  std::string guiSelectedId;
};

struct CloudProjectInfo {
  std::string id;
  std::string name;
  std::string role;           // "owner" | "editor"
  std::string ownerUsername;
  std::string ownerNickname;
  int maxMembers = 2;
  int64_t revision = 1;
  int64_t storageBytes = 0;
  int memberCount = 1;
  int onlineCount = 0;
  std::string updatedAt;
};

struct CloudMemberInfo {
  int64_t userId = 0;
  std::string username;
  std::string nickname;  // empty when the user has not set one
  const std::string& displayName() const { return nickname.empty() ? username : nickname; }
  std::string role;
  bool online = false;
};

struct CloudInvitationInfo {
  int64_t id = 0;
  std::string inviteeUsername;
  std::string inviteeNickname;
  std::string status;
  std::string createdAt;
};

struct CloudAssetInfo {
  std::string relPath;
  std::string sha256;
  int64_t sizeBytes = 0;
};

struct NotificationItem {
  int64_t id = 0;
  std::string type;
  std::string title;
  std::string body;
  int64_t invitationId = 0;
  std::string projectId;
  std::string projectName;
  std::string inviterUsername;
  std::string invitationStatus;
  bool isRead = false;
  std::string createdAt;
};

struct CloudStatusInfo {
  bool ok = false;
  int httpStatus = 0;
  std::wstring error;
  std::string cloudAddon = "none";
  bool canHostCloud = false;
  int maxMembers = 0;
  int64_t maxStorageBytes = 0;
  int64_t usedStorageBytes = 0;
  int unreadNotifications = 0;
  std::vector<CloudProjectInfo> projects;
};

struct CloudProjectDetail {
  bool ok = false;
  int httpStatus = 0;
  std::wstring error;
  CloudProjectInfo project;
  std::vector<CloudMemberInfo> members;
  std::vector<CloudInvitationInfo> pendingInvitations;
  std::vector<CloudAssetInfo> assets;
  Json projectJson;
};

struct CloudLinkInfo {
  std::string cloudProjectId;
  std::string role = "owner";
  bool localSaveEnabled = true;
  int64_t lastRevision = 1;
};

struct CollabSimpleResult {
  bool ok = false;
  int httpStatus = 0;
  std::wstring message;
  std::string stringValue;
  int64_t numValue = 0;
};

struct CollabNotificationsResult {
  bool ok = false;
  int httpStatus = 0;
  std::wstring error;
  int unreadCount = 0;
  std::vector<NotificationItem> notifications;
};

struct CollabWsEvent {
  enum class Type {
    Connected,
    Disconnected,
    Notification,
    RoomState,
    PeerJoined,
    PeerLeft,
    Presence,
    OpAck,
    OpApplied,
    DocSync,
    AssetUpdated,
    Kicked,
    Signal,  // transient room event: shared playtest view, teammate summon
    Error
  };
  Type type = Type::Connected;
  std::string projectId;
  int64_t revision = 0;
  int64_t senderUserId = 0;
  std::string senderUsername;
  std::string relPath;
  std::string sha256;
  std::string reason;
  std::wstring errorText;
  NotificationItem notification;
  RemotePeer peer;
  std::vector<RemotePeer> peers;
  Json changes;
  Json projectJson;
  // Signal
  std::string signalKind;   // "playtest_invite" | "playtest_join" | "playtest_leave" | "playtest_state" | "playtest_end" | "summon" | "summon_reply"
  std::string senderName;   // nickname when set, else username
  std::string senderColor;  // "#RRGGBB"
  Json payload;
};

// Persists per-project cloud link metadata inside studio-config.json ("cloudLinks").
bool LoadCloudLink(const AppPaths& paths, const std::string& localProjectId, CloudLinkInfo& out);
bool SaveCloudLink(const AppPaths& paths, const std::string& localProjectId, const CloudLinkInfo& info);
bool RemoveCloudLink(const AppPaths& paths, const std::string& localProjectId);
std::string FindLocalProjectByCloudId(const AppPaths& paths, const std::string& cloudProjectId);

// Conflict-free entity-level JSON diff & merge engine (nodes, edges, scripts, top-level sections).
// allowPaths=false sends changed sections whole (patchSections) for servers without patchPaths support.
bool ComputeProjectDelta(const Json& before, const Json& after, Json& deltaOut, bool allowPaths = true);
bool ApplyProjectDelta(Json& target, const Json& delta);

// Deterministic ARGB color parser for "#RRGGBB" peer colors.
uint32_t ParsePeerColorArgb(const std::string& hex, uint8_t alpha = 0xFF);

// Blocking REST client functions (run via RunInBackground).
CloudStatusInfo CollabFetchStatus(const std::wstring& baseUrl, const std::string& token);
CollabSimpleResult CollabCreateCloudProject(const std::wstring& baseUrl, const std::string& token,
                                            const std::string& desiredId, const std::string& name, const Json& projectJson);
CloudProjectDetail CollabFetchProject(const std::wstring& baseUrl, const std::string& token, const std::string& projectId);
CollabSimpleResult CollabPushSnapshot(const std::wstring& baseUrl, const std::string& token,
                                      const std::string& projectId, const Json& projectJson, int64_t baseRevision = 0);
CollabSimpleResult CollabDeleteCloudProject(const std::wstring& baseUrl, const std::string& token, const std::string& projectId);
CollabSimpleResult CollabUploadAsset(const std::wstring& baseUrl, const std::string& token,
                                     const std::string& projectId, const std::string& relPath, const std::wstring& localFilePath);
CollabSimpleResult CollabDownloadAsset(const std::wstring& baseUrl, const std::string& token,
                                       const std::string& projectId, const std::string& relPath, const std::wstring& destFilePath);
CollabSimpleResult CollabInviteUser(const std::wstring& baseUrl, const std::string& token,
                                    const std::string& projectId, const std::string& username);
CollabSimpleResult CollabRevokeInvitation(const std::wstring& baseUrl, const std::string& token,
                                          const std::string& projectId, int64_t invitationId);
CollabSimpleResult CollabRemoveMember(const std::wstring& baseUrl, const std::string& token,
                                      const std::string& projectId, int64_t userId);
CollabNotificationsResult CollabFetchNotifications(const std::wstring& baseUrl, const std::string& token);
CollabSimpleResult CollabMarkNotificationsRead(const std::wstring& baseUrl, const std::string& token,
                                               const std::vector<int64_t>& ids = {});
CollabSimpleResult CollabRespondInvitation(const std::wstring& baseUrl, const std::string& token,
                                           int64_t invitationId, bool accept, std::string& outProjectName);

// ---- Cloud asset files ------------------------------------------------------------------------------
// Asset files travel apart from the project JSON: whoever has a file under assets/ uploads it, the
// server announces it to the room (asset_updated), and teammates fetch it live, again when they join or
// open the project, and before an export.

// "assets/..." with forward slashes, or empty when the path cannot be a cloud asset (same rules as the
// server's normalizeAssetRelPath).
std::string NormalizeCloudAssetPath(std::string_view raw);
// <projectDir>\assets\... for a normalized cloud asset path.
std::wstring CloudAssetLocalPath(const std::wstring& projectDir, const std::string& rel);
// Every distinct asset path a string value anywhere in `json` refers to, sorted.
std::vector<std::string> CollectReferencedAssetPaths(const Json& json);
// The paths among `rels` with no file in projectDir.
std::vector<std::string> MissingLocalAssets(const std::wstring& projectDir, const std::vector<std::string>& rels);
// Files under <projectDir>\assets as cloud asset paths, without in-progress downloads (*.tmp).
std::vector<std::string> ListLocalAssetFiles(const std::wstring& projectDir);

struct LocalAssetStamp {
  uint64_t size = 0;
  int64_t writeTime = 0;  // last-write FILETIME ticks
  std::string sha256;
  bool rejected = false;  // the server refused this content (quota, invalid path): not resent until it changes
};
using AssetShaMap = std::unordered_map<std::string, std::string>;         // path -> sha256
using LocalAssetStamps = std::unordered_map<std::string, LocalAssetStamp>;  // path -> state when last synced

// A file the server lacks is always uploaded. One the server holds with other content is uploaded only
// when it changed here since it was last synced, so a stale copy (its download failed or has not run
// yet) never overwrites a teammate's newer upload. Content the server already refused is not resent.
bool ShouldUploadAsset(const std::string* serverSha, const LocalAssetStamp* lastSynced, const std::string& localSha);

struct CloudAssetSyncJob {
  std::wstring baseUrl;
  std::string token;
  std::string projectId;
  std::wstring projectDir;
  bool refreshIndex = false;           // re-read the server's asset list; files that differ are downloaded
  bool scanUploads = false;            // upload local files the server lacks or that changed here
  std::vector<std::string> downloads;  // announced, or referenced but missing here
  bool indexReady = false;             // serverShas reflects the server
  AssetShaMap serverShas;
  LocalAssetStamps stamps;
};

// Only what the job learned, so it merges over state that changed while it ran.
struct CloudAssetSyncResult {
  bool refreshed = false;   // serverShas is the server's complete list (refreshIndex succeeded)
  AssetShaMap serverShas;   // refreshed: the complete list; otherwise the entries this job learned
  LocalAssetStamps stamps;  // files whose state this job checked or changed
  std::vector<std::string> downloaded;
  std::vector<std::string> unavailable;  // downloads the server could not provide (not uploaded yet)
  std::vector<std::string> uploaded;
  std::vector<std::string> failedUploads;
  std::wstring uploadError;  // first upload failure
};

// Blocking (worker thread). Downloads run before the upload scan so a file just fetched is never taken
// for a local edit; requests the server rate-limits are retried a few times with a growing pause.
CloudAssetSyncResult RunCloudAssetSync(CloudAssetSyncJob job);

// Pure Windows WinHTTP WebSocket client for /ws/collab (zero third-party libraries).
class CollabWsClient {
 public:
  ~CollabWsClient();
  void start(HWND notifyHwnd, const std::wstring& baseUrl, const std::string& token);
  void stop();
  bool isConnected() const { return connected_.load(); }
  // Set from the server's room_state "features" list.
  bool serverSupportsPaths() const { return supportsPaths_.load(); }
  bool serverSupportsSignals() const { return supportsSignals_.load(); }
  std::string currentRoom() const;

  void joinRoom(const std::string& projectId);
  void leaveRoom();
  void sendPresence(const Json& presencePayload);
  void sendOp(const std::string& projectId, const std::string& opId, const Json& changes);
  // toUserId 0 = everyone else in the room.
  void sendSignal(const std::string& kind, int64_t toUserId, const Json& payload);
  void popEvents(std::vector<CollabWsEvent>& out);

 private:
  void runLoop();
  void sendTextRaw(const std::string& text);
  void pushEvent(CollabWsEvent ev);
  void handleServerMessage(const std::string& utf8);

  std::atomic<bool> running_{false};
  std::atomic<bool> connected_{false};
  std::atomic<bool> supportsPaths_{false};
  std::atomic<bool> supportsSignals_{false};
  HWND notifyHwnd_ = nullptr;
  std::wstring baseUrl_;
  std::string token_;

  mutable std::mutex mu_;
  std::string desiredRoom_;
  std::deque<std::string> outQueue_;
  std::vector<CollabWsEvent> inEvents_;
  std::condition_variable cv_;

  void* activeWs_ = nullptr;  // HINTERNET while connected so stop() can cancel blocking Receive
  std::thread worker_;
  std::thread writer_;
};
