#pragma once
#include <windows.h>

#include <functional>
#include <string>
#include <unordered_set>
#include <vector>

#include "Account.h"
#include "AccountDialog.h"
#include "App.h"
#include "AssetView.h"
#include "CodeDoctorPanel.h"
#include "GuiPresetView.h"
#include "ChapterPanel.h"
#include "CollabClient.h"
#include "CollabDialog.h"
#include "Dialogs.h"
#include "Gfx.h"
#include "GraphView.h"
#include "Inspector.h"
#include "Media.h"
#include "Project.h"
#include "StageView.h"
#include "SystemFonts.h"
#include "Ui.h"
#include "VariablesView.h"

class MainWindow {
 public:
  bool create(HINSTANCE inst, const AppPaths& paths);
  HWND hwnd() const { return hwnd_; }

 private:
  enum class Caption { None, Min, Max, Close };
  enum class Tab { Graph, Assets, Gui, Settings };

  // A clickable region of the frame (header, sidebar, toolbar), rebuilt on every paint.
  struct Button {
    RectF rect;
    std::function<void()> act;
    bool enabled = true;
  };
  struct PaletteHit {
    RectF rect;
    std::string type;
    std::wstring label;
  };

  static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
  LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);
  void mouseDown(float x, float y, bool left, WPARAM keys, bool dblclk);

  // Layout (DIPs) of the frame; recomputed from the client size on every paint and hit test.
  void layout();
  void paint();
  void paintHeader();
  void paintGraphTab();
  void paintSidebar();
  void paintPlaceholder();
  void paintToast();
  void paintTooltip();
  void setHoverTip(const RectF& anchor, const std::wstring& text);
  void paintCaptionButton(Caption which, const RectF& r);
  void addButton(const RectF& r, std::function<void()> act, bool enabled = true);
  const Button* buttonAt(float x, float y) const;
  const PaletteHit* paletteAt(float x, float y) const;

  // `scriptId` picks the chapter to show; empty: the one holding the game's start label.
  void openProject(int index, const std::string& scriptId = "");
  void openCreated(ImportReport report, const std::wstring& message, bool notice);
  void importRpyFiles();
  void startRename();
  void renameProject(const std::wstring& name);
  void deleteCurrentProject();
  bool saveNow();
  void scheduleSave();
  void toast(const std::wstring& message);

  LRESULT hitTest(POINT screen);
  Caption captionAt(float x, float y) const;
  void invalidate() { InvalidateRect(hwnd_, nullptr, FALSE); }
  float px2dip(int v) const { return v * 96.0f / gfx_.dpi(); }
  void updateCursor(float x, float y);

  HWND hwnd_ = nullptr;
  AppPaths paths_;
  Gfx gfx_;
  AudioEngine audio_;
  float width_ = 0, height_ = 0;  // client size in DIPs

  std::vector<ProjectSummary> projects_;
  int current_ = -1;
  ProjectDoc doc_;
  GraphView graph_;
  StageView stage_;
  CodeDoctorPanel doctor_;
  Inspector inspector_;
  AssetView assets_;
  GuiPresetView gui_;
  VariablesView vars_;
  ChapterPanel chapters_;
  ExportDialog exportDlg_;
  SettingsDialog settingsDlg_;
  AccountDialog accountDlg_;
  NewProjectDialog newDlg_;
  NoticeDialog notice_;
  FontChangeDialog fontDlg_;
  FontPickerDialog fontPicker_;
  UpdateDialog updateDlg_;
  SearchDialog searchDlg_;
  CollabDialog collabDlg_;
  CollabProjectPickerDialog collabPicker_;
  NotificationDialog notifDlg_;
  TeamDialog teamDlg_;
  ModalDialog* modal() {
    for (ModalDialog* m : {static_cast<ModalDialog*>(&notice_), static_cast<ModalDialog*>(&updateDlg_), static_cast<ModalDialog*>(&searchDlg_),
                           static_cast<ModalDialog*>(&fontPicker_), static_cast<ModalDialog*>(&fontDlg_), static_cast<ModalDialog*>(&newDlg_),
                           static_cast<ModalDialog*>(&exportDlg_), static_cast<ModalDialog*>(&settingsDlg_), static_cast<ModalDialog*>(&accountDlg_),
                           static_cast<ModalDialog*>(&collabDlg_), static_cast<ModalDialog*>(&collabPicker_), static_cast<ModalDialog*>(&notifDlg_),
                           static_cast<ModalDialog*>(&teamDlg_)})
      if (m->isOpen()) return m;
    return nullptr;
  }
  void syncAccountAsync();
  void refreshCollabConnection();
  void openCollabProjectPicker();  // realtime-collab button: choose the project, then the collab dialog
  void handleCollabWsEvents();
  void syncCloudProjectAsync(const std::string& cloudProjectId, const std::string& role, bool openAfter);
  void uploadCurrentProjectToCloud();
  void pushCloudChanges();
  bool pushCloudOps();  // sends pending document changes only (no asset upload scan)
  void collabTick();    // live-sync timer: in-progress drags and the shared playtest view
  void updateCollabTimer();
  void sendTabPresence();

  // ---- Realtime room extras: shared playtest view, teammate summon, team panel
  struct CornerPrompt {
    uint64_t id = 0;
    std::string kind;  // "summon" | "playtest"
    int64_t fromUserId = 0;
    std::wstring title, body;
    std::string color;  // sender's cursor colour
    uint64_t expiresAt = 0;
    std::wstring acceptLabel;
    std::function<void()> onAccept, onDecline;
    RectF rect, acceptRect, declineRect;
  };
  std::vector<CornerPrompt> prompts_;
  uint64_t nextPromptId_ = 1;
  void pushPrompt(CornerPrompt p);
  void paintPrompts();
  bool promptMouseDown(float x, float y);
  void expirePrompts();
  void handleSignal(const CollabWsEvent& ev);
  void togglePlayShare();
  void broadcastPlayState(bool force, int64_t toUserId = 0);
  void endPlayShare(bool notify);
  void leaveSpectate(bool notifyHost);
  void summonPeer(const RemotePeer& peer);
  Json myLocation() const;
  void goToLocation(const Json& loc);
  bool playHosting_ = false;
  std::vector<int64_t> playViewers_;
  std::string lastPlayKey_;
  int64_t spectateHostId_ = 0;
  bool collabTimerOn_ = false;
  bool showTeam_ = false;
  RectF teamButton_;
  void distributeRemotePeers();

  // ---- Cloud asset files: one RunCloudAssetSync job at a time; requests made meanwhile join the next one.
  void requestCloudAssetSync(const std::vector<std::string>& downloads, bool scanUploads, bool refreshIndex = false);
  void startCloudAssetJob();
  void resetCloudAssetState();                                    // the open project or its cloud link changed
  void fetchReferencedAssets(const Json& json);                   // queues assets `json` names that are missing here
  void assetFilesArrived(const std::vector<std::string>& rels);  // drops cached decodes so previews reload
  AssetShaMap cloudAssetShas_;
  AssetShaMap announcedAssetShas_;  // asset_updated hashes not yet merged into cloudAssetShas_
  // Downloads that failed; not retried for every incoming op (live drags send many) until announced.
  std::unordered_set<std::string> unavailableAssets_;
  LocalAssetStamps cloudAssetStamps_;
  bool cloudAssetIndexReady_ = false;
  bool cloudAssetJobBusy_ = false;
  uint64_t cloudAssetGen_ = 0;  // a job started under an older generation has its results dropped
  std::vector<std::string> pendingAssetDownloads_;
  bool pendingAssetScan_ = false;
  bool pendingAssetRefresh_ = false;
  bool cloudAssetResyncOnJoin_ = false;  // uploads may have been missed while disconnected
  std::wstring lastAssetUploadError_;
  AccountState account_;
  CollabWsClient collabWs_;
  CloudLinkInfo activeCloudLink_;
  bool hasActiveCloudLink_ = false;
  bool applyingRemoteOp_ = false;
  Json lastSyncedJson_;
  std::vector<RemotePeer> remotePeers_;
  int unreadNotifCount_ = 0;
  void openSystemFontPicker(const std::wstring& title, std::function<void(const std::string& fontId)> onPicked);
  void checkForUpdatesAsync(bool manual);
  void launchUpdaterAndExit(const std::wstring& installerPath);
  void restartApp();
  void loadUiPrefs();
  void saveUiPrefs();
  void rememberCurrentGraphViewport();
  TextEditor editor_;
  Popup popup_;
  Tab tab_ = Tab::Graph;
  bool saveFailed_ = false;
  std::wstring toast_;
  std::wstring hoverTip_;
  RectF hoverTipAnchor_;
  bool hdrCompactBrand_ = false;
  bool hdrIconSave_ = false;
  bool hdrIconCollab_ = false;  // realtime-collab button shows only its icon when the title bar is narrow
  bool showCollab_ = false;     // realtime-collab button: Pro/Creator license, or hosting / taking part in a cloud project
  bool hasCloudProjects_ = false;  // the account owns or joined a cloud project (lets free teammates reopen collab settings)
  bool hdrIconExport_ = false;
  bool hdrIconTabs_ = false;

  // Sidebar: chapter list over the node palette, each scrolling on its own.
  RectF sidebar_, chapterHead_, chapterList_, paletteList_, stageRect_, inspectorRect_;
  RectF dockSplitRect_, stageSplitRect_;
  float rightDockW_ = 480.0f;
  float stageH_ = 320.0f;
  Json savedGraphViews_ = Json::Object();
  Json savedLastScripts_ = Json::Object();
  bool draggingDockSplit_ = false;
  bool draggingStageSplit_ = false;
  float paletteScroll_ = 0, paletteContentH_ = 0;
  // Project name edited in place of the picker (header pencil).
  bool renaming_ = false, renameEsc_ = false;
  std::wstring renameText_;
  std::vector<PaletteHit> paletteHits_;
  // Dragging a palette item onto the canvas.
  std::string paletteDown_;
  std::wstring paletteLabel_;
  float paletteDownX_ = 0, paletteDownY_ = 0;
  bool paletteDragging_ = false;

  // Hover / press state
  Caption hoverCaption_ = Caption::None;
  Caption pressedCaption_ = Caption::None;
  float mouseX_ = -1, mouseY_ = -1;
  bool trackingNc_ = false;
  bool trackingClient_ = false;

  // Laid-out regions
  RectF capMin_, capMax_, capClose_, projectPicker_, renameButton_, deleteButton_, newButton_, saveButton_, collabButton_, notifButton_, accountButton_, exportButton_, settingsButton_;
  std::vector<RectF> tabRects_;
  std::vector<Button> buttons_;
};
