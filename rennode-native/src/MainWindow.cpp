#include "MainWindow.h"

#include <dwmapi.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <set>

#include "AnimatedImages.h"
#include "AssetFiles.h"
#include "Icons.h"
#include "Net.h"
#include "PluginManifest.h"
#include "ProjectService.h"
#include "Sdk.h"
#include "NodeDefaults.h"
#include "Theme.h"
#include "Utf.h"

namespace {
const wchar_t kClass[] = L"RenNodeStudioMain";
constexpr UINT_PTR kSaveTimer = 1, kToastTimer = 2, kSpinTimer = 3, kAnimTimer = 4, kCollabTimer = 5;
constexpr UINT kSaveDelayMs = 1200;  // same debounce as the Electron app's autosave
constexpr float kSidebarW = 224, kToolbarH = 40, kInspectorW = 360;
constexpr float kPaletteItemH = 44, kPaletteHeadH = 41;

// A project's last save ("2026-11-26T08:44:00.000Z", UTC) shown in local time: "2026-11-26 17:44".
std::wstring ShortTime(const std::string& iso) {
  SYSTEMTIME utc{}, local{};
  if (iso.size() < 16 || sscanf_s(iso.c_str(), "%hu-%hu-%huT%hu:%hu", &utc.wYear, &utc.wMonth, &utc.wDay, &utc.wHour, &utc.wMinute) != 5 ||
      !SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local))
    return Widen(iso);
  wchar_t buf[32];
  swprintf_s(buf, L"%04u-%02u-%02u %02u:%02u", local.wYear, local.wMonth, local.wDay, local.wHour, local.wMinute);
  return buf;
}

const char* kTabLabels[] = {"노드 에디터", "에셋 관리", "GUI 프리셋", "변수 및 설정"};

uint32_t ToneColor(const std::string& tone) {
  if (tone == "accent") return theme::accent;
  if (tone == "apricot") return theme::accent2;
  if (tone == "sky") return theme::sky;
  if (tone == "rose") return theme::rose;
  return theme::ink2;
}

Glyph TypeGlyph(const std::string& t) {
  if (t == "plugin" || t.rfind("plugin:", 0) == 0) return Glyph::Puzzle;
  static const std::pair<const char*, Glyph> map[] = {
      {"dialogue", Glyph::Message}, {"choice", Glyph::Fork},       {"input", Glyph::Cursor},        {"nvlMode", Glyph::Book},
      {"event", Glyph::Zap},        {"if", Glyph::Branch},         {"bgm", Glyph::Music},           {"sfx", Glyph::Volume},
      {"voice", Glyph::Mic},        {"character", Glyph::User},    {"characterAnim", Glyph::Sparkles}, {"characterMove", Glyph::MoveH},
      {"bg", Glyph::Image},         {"cameraEffect", Glyph::Camera}, {"video", Glyph::Film},        {"uiChange", Glyph::Layout},
      {"pause", Glyph::Clock},      {"notify", Glyph::Bell},       {"start", Glyph::Play},          {"jump", Glyph::CornerUpRight},
      {"call", Glyph::CornerDownRight}, {"scriptSwitch", Glyph::Shuffle}, {"code", Glyph::Braces},  {"memo", Glyph::Note},
      {"end", Glyph::Flag}};
  for (const auto& m : map)
    if (t == m.first) return m.second;
  return Glyph::File;
}
}  // namespace

bool MainWindow::create(HINSTANCE inst, const AppPaths& paths) {
  paths_ = paths;
  projects_ = ListProjects(paths.projectsRoot);

  WNDCLASSEXW wc{sizeof wc};
  wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
  wc.lpfnWndProc = WndProc;
  wc.hInstance = inst;
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.lpszClassName = kClass;
  wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
  RegisterClassExW(&wc);

  // WS_CLIPCHILDREN: Direct2D must not paint over the native text editor.
  hwnd_ = CreateWindowExW(0, kClass, L"RenNode Studio", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 1440, 900, nullptr, nullptr, inst,
                          this);
  if (!hwnd_) return false;

  // Dark window border/shadow to match the app; the header doubles as the title bar.
  BOOL dark = TRUE;
  DwmSetWindowAttribute(hwnd_, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);
  COLORREF border = RGB((theme::paper2 >> 16) & 0xFF, (theme::paper2 >> 8) & 0xFF, theme::paper2 & 0xFF);
  DwmSetWindowAttribute(hwnd_, 34 /* DWMWA_BORDER_COLOR */, &border, sizeof border);
  MARGINS m{0, 0, 1, 0};
  DwmExtendFrameIntoClientArea(hwnd_, &m);
  SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER);

  if (!gfx_.init(hwnd_)) return false;

  editor_.init(hwnd_, &gfx_);
  editor_.onTab = [this](bool back) {
    if (ModalDialog* m = modal()) m->focusNext(back);
    else if (editor_.key().rfind("chap:", 0) == 0) chapters_.focusNext(back);
    else if (editor_.key().rfind("hdr:", 0) == 0) editor_.end();
    else if (tab_ == Tab::Assets) assets_.focusNext(back);
    else if (tab_ == Tab::Settings) vars_.focusNext(back);
    else if (tab_ == Tab::Gui) gui_.focusNext(back);
    else inspector_.focusNext(back);
    invalidate();
  };
  editor_.onSave = [this] { saveNow(); };
  editor_.onFind = [this] {
    if (!doc_.isOpen() || modal() || stage_.expanded()) return;
    editor_.end();
    popup_.close();
    searchDlg_.open();
    invalidate();
  };
  graph_.attach(&doc_, &gfx_);
  // Sprite and background thumbnails on the node cards come from the open project's files.
  SetCardImageSource([this](const std::string& rel) {
    return doc_.isOpen() ? gfx_.image(doc_.assetPath(ActiveAnimationFramePath(doc_.json(), rel, AnimNowSec())), 192) : nullptr;
  });
  graph_.onChanged = [this] { scheduleSave(); };
  graph_.onToast = [this](const std::wstring& s) { toast(s); };
  graph_.onSave = [this] { saveNow(); };
  graph_.onViewportSave = [this](const std::string& sid, float px, float py, float z) {
    if (!doc_.isOpen() || sid.empty()) return;
    std::string pid = doc_.json()["id"].str();
    if (pid.empty()) return;
    Json vp = Json::Object();
    vp.set("panX", Json::Number(px));
    vp.set("panY", Json::Number(py));
    vp.set("zoom", Json::Number(z));
    if (!savedGraphViews_.isObject()) savedGraphViews_ = Json::Object();
    savedGraphViews_.set(pid + "/" + sid, std::move(vp));
  };
  graph_.onViewportLoad = [this](const std::string& sid, float& px, float& py, float& z) -> bool {
    if (!doc_.isOpen() || sid.empty() || !savedGraphViews_.isObject()) return false;
    std::string pid = doc_.json()["id"].str();
    if (pid.empty()) return false;
    const Json* vp = savedGraphViews_.find(pid + "/" + sid);
    if (!vp || !vp->isObject()) return false;
    const Json* jx = vp->find("panX");
    const Json* jy = vp->find("panY");
    const Json* jz = vp->find("zoom");
    if (!jx || !jy || !jz || jx->type() != Json::Type::Number || jy->type() != Json::Type::Number || jz->type() != Json::Type::Number) return false;
    px = static_cast<float>(jx->asNumber());
    py = static_cast<float>(jy->asNumber());
    z = static_cast<float>(jz->asNumber());
    return true;
  };
  graph_.onPrefsChanged = [this] { saveUiPrefs(); };
  graph_.onPlayFromNode = [this](const std::string& nid) {
    stage_.playFromNode(nid);
    invalidate();
  };
  graph_.onLocalPresence = [this](float wx, float wy, float vx, float vy, bool hasCursor, const std::string& selId) {
    if (!hasActiveCloudLink_ || !collabWs_.isConnected()) return;
    Json p = Json::Object();
    p.set("tab", Json::String("graph"));
    p.set("scriptId", Json::String(graph_.scriptId()));
    p.set("cursorX", Json::Number(wx));
    p.set("cursorY", Json::Number(wy));
    p.set("cursorVX", Json::Number(vx));
    p.set("cursorVY", Json::Number(vy));
    p.set("hasCursor", Json::Bool(hasCursor));
    p.set("selectedNodeId", Json::String(selId));
    collabWs_.sendPresence(p);
  };
  Inspector::Host host;
  host.gfx = &gfx_;
  host.editor = &editor_;
  host.popup = &popup_;
  host.doc = &doc_;
  host.graph = &graph_;
  host.audio = &audio_;
  host.invalidate = [this] { invalidate(); };
  host.toast = [this](const std::wstring& s) { toast(s); };
  host.playFromNode = [this](const std::string& nid) { stage_.playFromNode(nid); };
  host.replayAnim = [this] { stage_.replayAnim(); };
  host.pickSystemFont = [this](const std::wstring& title, std::function<void(const std::string&)> cb) {
    openSystemFontPicker(title, std::move(cb));
  };
  inspector_.attach(host);
  StageView::Host sh;
  sh.gfx = &gfx_;
  sh.editor = &editor_;
  sh.doc = &doc_;
  sh.graph = &graph_;
  sh.audio = &audio_;
  sh.invalidate = [this] { invalidate(); };
  sh.changed = [this] {
    graph_.invalidateLayouts();
    scheduleSave();
  };
  sh.onVolumeChanged = [this] { saveUiPrefs(); };
  stage_.attach(sh);
  stage_.onShareToggle = [this] { togglePlayShare(); };
  stage_.onLeaveSpectate = [this] {
    leaveSpectate(true);
    toast(tx("함께 보기에서 나왔습니다."));
  };
  CodeDoctorPanel::Host drh;
  drh.gfx = &gfx_;
  drh.doc = &doc_;
  drh.graph = &graph_;
  drh.invalidate = [this] { invalidate(); };
  drh.changed = [this] { scheduleSave(); };
  drh.toast = [this](const std::wstring& s) { toast(s); };
  drh.focusNode = [this](const std::string& nid) {
    graph_.focusNode(nid);
    invalidate();
  };
  doctor_.attach(drh);
  AssetView::Host ah;
  ah.gfx = &gfx_;
  ah.editor = &editor_;
  ah.popup = &popup_;
  ah.doc = &doc_;
  ah.audio = &audio_;
  ah.owner = hwnd_;
  ah.invalidate = [this] { invalidate(); };
  ah.changed = [this] {
    graph_.invalidateLayouts();  // cards show character / asset names
    scheduleSave();
  };
  ah.saveNow = [this] { return saveNow(); };
  ah.toast = [this](const std::wstring& s) { toast(s); };
  ah.pathsChanged = [this] { graph_.invalidateLayouts(); };
  ah.pickSystemFont = [this](const std::wstring& title, std::function<void(const std::string&)> cb) {
    openSystemFontPicker(title, std::move(cb));
  };
  assets_.attach(ah);
  GuiPresetView::Host gh;
  gh.gfx = &gfx_;
  gh.editor = &editor_;
  gh.popup = &popup_;
  gh.doc = &doc_;
  gh.owner = hwnd_;
  gh.invalidate = [this] { invalidate(); };
  gh.changed = [this] { scheduleSave(); };
  gh.saveNow = [this] { return saveNow(); };
  gh.toast = [this](const std::wstring& s) { toast(s); };
  gh.askFontChange = [this](const std::wstring& role, const std::vector<std::pair<std::wstring, int>>& groups, std::function<void(bool)> apply) {
    fontDlg_.open(role, groups, std::move(apply));
  };
  gh.pickSystemFont = [this](const std::wstring& title, std::function<void(const std::string&)> cb) {
    openSystemFontPicker(title, std::move(cb));
  };
  gui_.attach(gh);
  gui_.onLocalPresence = [this](const std::string& presetId, const std::string& screen, const std::string& selId, float gx, float gy, float vx, float vy,
                                bool hasCursor) {
    if (!hasActiveCloudLink_ || !collabWs_.isConnected()) return;
    Json p = Json::Object();
    p.set("tab", Json::String("gui"));
    p.set("guiPresetId", Json::String(presetId));
    p.set("guiScreen", Json::String(screen));
    p.set("guiSelectedId", Json::String(selId));
    p.set("cursorX", Json::Number(gx));
    p.set("cursorY", Json::Number(gy));
    p.set("cursorVX", Json::Number(vx));
    p.set("cursorVY", Json::Number(vy));
    p.set("hasCursor", Json::Bool(hasCursor));
    collabWs_.sendPresence(p);
  };
  VariablesView::Host vh;
  vh.gfx = &gfx_;
  vh.editor = &editor_;
  vh.popup = &popup_;
  vh.doc = &doc_;
  vh.invalidate = [this] { invalidate(); };
  vh.changed = [this] {
    graph_.invalidateLayouts();
    scheduleSave();
  };
  vh.toast = [this](const std::wstring& s) { toast(s); };
  vars_.attach(vh);
  DialogHost dh;
  dh.gfx = &gfx_;
  dh.editor = &editor_;
  dh.popup = &popup_;
  dh.doc = &doc_;
  dh.paths = &paths_;
  dh.account = &account_;
  dh.window = hwnd_;
  dh.invalidate = [this] { invalidate(); };
  dh.changed = [this] { scheduleSave(); };
  dh.saveNow = [this] { return saveNow(); };
  dh.toast = [this](const std::wstring& s) { toast(s); };
  exportDlg_.attach(dh);
  settingsDlg_.attach(dh);
  accountDlg_.attach(dh);
  accountDlg_.onAccountChanged = [this] {
    refreshCollabConnection();
    invalidate();
  };
  collabDlg_.attach(dh);
  collabDlg_.onOpenAccount = [this] { accountDlg_.show(); };
  collabDlg_.onUploadCurrentProject = [this] { uploadCurrentProjectToCloud(); };
  collabDlg_.onToggleLocalSave = [this](bool enabled) {
    if (!hasActiveCloudLink_ || !doc_.isOpen()) return;
    activeCloudLink_.localSaveEnabled = enabled;
    SaveCloudLink(paths_, doc_.json()["id"].str(), activeCloudLink_);
    toast(enabled ? tx("로컬 저장을 함께 사용합니다.") : tx("로컬 저장을 끄고 클라우드에만 저장합니다."));
    invalidate();
  };
  collabDlg_.onSyncNow = [this] {
    saveNow();
    requestCloudAssetSync({}, true, true);  // re-read the server's asset list as well
    toast(tx("클라우드와 동기화했습니다."));
  };
  collabDlg_.onUnlinkCurrentProject = [this] {
    if (!doc_.isOpen()) return;
    collabWs_.leaveRoom();
    RemoveCloudLink(paths_, doc_.json()["id"].str());
    hasActiveCloudLink_ = false;
    activeCloudLink_ = CloudLinkInfo{};
    resetCloudAssetState();
    remotePeers_.clear();
    distributeRemotePeers();
    invalidate();
  };
  collabDlg_.onOpenCloudProject = [this](const std::string& cloudPid, const std::string& role) {
    syncCloudProjectAsync(cloudPid, role, true);
  };
  collabPicker_.attach(dh);
  collabPicker_.onPickLocal = [this](int index) {
    if (index < 0 || index >= static_cast<int>(projects_.size())) return;
    if (index != current_ || !doc_.isOpen()) openProject(index);
    if (current_ != index) return;  // opening failed (a toast already explains)
    collabDlg_.setContext(collabWs_.isConnected(), hasActiveCloudLink_, activeCloudLink_, remotePeers_);
    collabDlg_.show();
  };
  collabPicker_.onPickCloud = [this](const std::string& cloudPid, const std::string& role) {
    syncCloudProjectAsync(cloudPid, role, true);
  };
  teamDlg_.attach(dh);
  teamDlg_.onGoTo = [this](const RemotePeer& p) {
    Json loc = Json::Object();
    loc.set("tab", Json::String(p.tab));
    loc.set("scriptId", Json::String(p.scriptId));
    loc.set("nodeId", Json::String(p.selectedNodeId));
    if (p.hasCursor) {
      loc.set("x", Json::Number(p.cursorX));
      loc.set("y", Json::Number(p.cursorY));
    }
    loc.set("guiPresetId", Json::String(p.guiPresetId));
    loc.set("guiScreen", Json::String(p.guiScreen));
    goToLocation(loc);
    toast(tx("{0}님이 있는 화면으로 이동했습니다.", {Widen(p.displayName())}));
  };
  teamDlg_.onSummon = [this](const RemotePeer& p) { summonPeer(p); };
  teamDlg_.onOpenCollab = [this] {
    collabDlg_.setContext(collabWs_.isConnected(), hasActiveCloudLink_, activeCloudLink_, remotePeers_);
    collabDlg_.show();
  };
  notifDlg_.attach(dh);
  notifDlg_.onOpenAccount = [this] { accountDlg_.show(); };
  notifDlg_.onUnreadChanged = [this](int cnt) {
    unreadNotifCount_ = cnt;
    invalidate();
  };
  notifDlg_.onAcceptedProject = [this](const std::string& cloudPid, const std::string&) {
    hasCloudProjects_ = true;  // a free teammate can now reach the collab settings
    syncCloudProjectAsync(cloudPid, "editor", true);
  };
  newDlg_.attach(dh);
  notice_.attach(dh);
  fontDlg_.attach(dh);
  fontPicker_.attach(dh);
  updateDlg_.attach(dh);
  updateDlg_.launchAndExit = [this](const std::wstring& installerPath) { launchUpdaterAndExit(installerPath); };
  searchDlg_.attach(dh);
  searchDlg_.onJumpToNode = [this](const std::string& nid) {
    tab_ = Tab::Graph;
    graph_.focusNode(nid);
    invalidate();
  };
  newDlg_.created = [this](ImportReport report, const std::wstring& message, bool notice) { openCreated(std::move(report), message, notice); };
  newDlg_.failed = [this](const std::wstring& title, const std::wstring& message) { notice_.open(title, message, {}, false); };
  ChapterPanel::Host ch;
  ch.gfx = &gfx_;
  ch.editor = &editor_;
  ch.popup = &popup_;
  ch.doc = &doc_;
  ch.graph = &graph_;
  ch.owner = hwnd_;
  ch.invalidate = [this] { invalidate(); };
  ch.changed = [this] { scheduleSave(); };
  ch.importRpy = [this] { importRpyFiles(); };
  chapters_.attach(ch);
  exportDlg_.openSettings = [this] { settingsDlg_.show(); };
  exportDlg_.prepareAssets = [this]() -> std::function<ExportAssetCheck()> {
    if (!doc_.isOpen() || !hasActiveCloudLink_ || !account_.loggedIn) return nullptr;
    CloudAssetSyncJob job;
    job.baseUrl = ResolveApiBaseUrl(paths_);
    job.token = account_.token;
    job.projectId = activeCloudLink_.cloudProjectId;
    job.projectDir = doc_.dir();
    job.serverShas = cloudAssetShas_;
    std::vector<std::string> rels = CollectReferencedAssetPaths(doc_.json());
    return [job = std::move(job), rels = std::move(rels)]() mutable {
      ExportAssetCheck check;
      job.downloads = MissingLocalAssets(job.projectDir, rels);
      if (!job.downloads.empty()) check.downloaded = RunCloudAssetSync(job).downloaded;
      check.missing = MissingLocalAssets(job.projectDir, rels);
      return check;
    };
  };
  exportDlg_.assetsDownloaded = [this](const std::vector<std::string>& rels) { assetFilesArrived(rels); };
  settingsDlg_.restartForLanguage = [this] { restartApp(); };
  settingsDlg_.checkForUpdates = [this] { checkForUpdatesAsync(true); };
  loadUiPrefs();
  if (!projects_.empty()) openProject(0);  // the most recently edited project, like the Electron app

  // Opens maximized, like the Electron app.
  ShowWindow(hwnd_, SW_SHOWMAXIMIZED);
  LoadAccountState(paths_, account_);
  refreshCollabConnection();
  syncAccountAsync();
  checkForUpdatesAsync(false);
  return true;
}

void MainWindow::syncAccountAsync() {
  if (!account_.loggedIn || account_.token.empty()) return;
  std::wstring baseUrl = ResolveApiBaseUrl(paths_);
  std::string token = account_.token;
  RunInBackground(hwnd_, [this, baseUrl, token]() -> std::function<void()> {
    AccountApiResult res = AccountFetchMe(baseUrl, token);
    bool member = false;
    if (res.ok && res.stateUpdated && !res.state.hasPaidLicense()) {
      CloudStatusInfo st = CollabFetchStatus(baseUrl, token);
      member = st.ok && !st.projects.empty();
    }
    return [this, res = std::move(res), member] {
      if (res.ok && res.stateUpdated) {
        account_ = res.state;
        hasCloudProjects_ = member;
        SaveAccountState(paths_, account_);
        refreshCollabConnection();
        invalidate();
      } else if (res.httpStatus == 401) {
        ClearAccountState(paths_, account_);
        refreshCollabConnection();
        invalidate();
      }
    };
  });
}

void MainWindow::openCollabProjectPicker() {
  std::vector<CollabProjectPickerDialog::LocalEntry> locals;
  locals.reserve(projects_.size());
  for (size_t i = 0; i < projects_.size(); ++i) {
    CollabProjectPickerDialog::LocalEntry e;
    e.index = static_cast<int>(i);
    e.name = projects_[i].name;
    CloudLinkInfo link;
    e.cloudLinked = LoadCloudLink(paths_, Narrow(projects_[i].id), link);
    e.isCurrent = doc_.isOpen() && static_cast<int>(i) == current_;
    locals.push_back(std::move(e));
  }
  collabPicker_.open(std::move(locals));
}

void MainWindow::refreshCollabConnection() {
  if (!account_.loggedIn || account_.token.empty()) {
    collabWs_.stop();
    unreadNotifCount_ = 0;
    remotePeers_.clear();
    distributeRemotePeers();
    return;
  }
  std::wstring baseUrl = ResolveApiBaseUrl(paths_);
  collabWs_.start(hwnd_, baseUrl, account_.token);
  if (hasActiveCloudLink_ && !activeCloudLink_.cloudProjectId.empty()) {
    collabWs_.joinRoom(activeCloudLink_.cloudProjectId);
  }
  std::string token = account_.token;
  RunInBackground(hwnd_, [this, baseUrl, token]() -> std::function<void()> {
    CollabNotificationsResult res = CollabFetchNotifications(baseUrl, token);
    return [this, res = std::move(res)] {
      if (res.ok) {
        unreadNotifCount_ = res.unreadCount;
        invalidate();
      }
    };
  });
}

void MainWindow::distributeRemotePeers() {
  graph_.setRemotePeers(remotePeers_);
  gui_.setRemotePeers(remotePeers_);
  teamDlg_.setPeers(remotePeers_);
  collabDlg_.setContext(collabWs_.isConnected(), hasActiveCloudLink_, activeCloudLink_, remotePeers_);
}

// ---------------------------------------------------------------------------------------------------
// Cloud asset files. The project JSON syncs through the room, but the files it names travel separately:
// every save scans assets/ and uploads what the server lacks (unchanged files are neither re-hashed nor
// re-sent), asset_updated announcements and incoming ops that name a missing file queue downloads, and
// opening/rejoining re-reads the server's list so files uploaded while away are fetched too.

void MainWindow::resetCloudAssetState() {
  ++cloudAssetGen_;
  cloudAssetShas_.clear();
  cloudAssetStamps_.clear();
  cloudAssetIndexReady_ = false;
  announcedAssetShas_.clear();
  unavailableAssets_.clear();
  pendingAssetDownloads_.clear();
  pendingAssetScan_ = false;
  pendingAssetRefresh_ = false;
  cloudAssetResyncOnJoin_ = false;
  lastAssetUploadError_.clear();
}

void MainWindow::requestCloudAssetSync(const std::vector<std::string>& downloads, bool scanUploads, bool refreshIndex) {
  if (!hasActiveCloudLink_ || !doc_.isOpen() || !account_.loggedIn) return;
  pendingAssetDownloads_.insert(pendingAssetDownloads_.end(), downloads.begin(), downloads.end());
  pendingAssetScan_ = pendingAssetScan_ || scanUploads;
  pendingAssetRefresh_ = pendingAssetRefresh_ || refreshIndex;
  startCloudAssetJob();
}

void MainWindow::startCloudAssetJob() {
  if (cloudAssetJobBusy_ || !hasActiveCloudLink_ || !doc_.isOpen() || !account_.loggedIn) return;
  for (auto& kv : announcedAssetShas_) cloudAssetShas_[kv.first] = std::move(kv.second);
  announcedAssetShas_.clear();
  // Uploading needs the server's list to compare with; it waits until opening or a refresh provides it.
  bool scan = pendingAssetScan_ && (cloudAssetIndexReady_ || pendingAssetRefresh_);
  if (pendingAssetDownloads_.empty() && !scan && !pendingAssetRefresh_) return;
  CloudAssetSyncJob job;
  job.baseUrl = ResolveApiBaseUrl(paths_);
  job.token = account_.token;
  job.projectId = activeCloudLink_.cloudProjectId;
  job.projectDir = doc_.dir();
  job.refreshIndex = pendingAssetRefresh_;
  job.scanUploads = scan;
  job.downloads = std::move(pendingAssetDownloads_);
  job.indexReady = cloudAssetIndexReady_;
  job.serverShas = cloudAssetShas_;
  job.stamps = cloudAssetStamps_;
  pendingAssetDownloads_.clear();
  pendingAssetRefresh_ = false;
  if (scan) pendingAssetScan_ = false;
  cloudAssetJobBusy_ = true;
  uint64_t gen = cloudAssetGen_;
  RunInBackground(hwnd_, [this, gen, job = std::move(job)]() mutable -> std::function<void()> {
    CloudAssetSyncResult res = RunCloudAssetSync(std::move(job));
    return [this, gen, res = std::move(res)]() mutable {
      cloudAssetJobBusy_ = false;
      if (gen == cloudAssetGen_) {
        if (res.refreshed) {
          cloudAssetShas_ = std::move(res.serverShas);
          cloudAssetIndexReady_ = true;
        } else {
          for (auto& kv : res.serverShas) cloudAssetShas_[kv.first] = std::move(kv.second);
        }
        for (auto& kv : res.stamps) cloudAssetStamps_[kv.first] = std::move(kv.second);
        if (res.refreshed) unavailableAssets_.clear();
        unavailableAssets_.insert(res.unavailable.begin(), res.unavailable.end());
        for (const std::string& rel : res.downloaded) unavailableAssets_.erase(rel);
        if (!res.downloaded.empty()) assetFilesArrived(res.downloaded);
        if (!res.failedUploads.empty() && res.uploadError != lastAssetUploadError_) {
          toast(tx("에셋 파일 {0}개를 클라우드에 올리지 못했습니다: {1}", {std::to_wstring(res.failedUploads.size()), res.uploadError}));
        }
        lastAssetUploadError_ = res.failedUploads.empty() ? L"" : res.uploadError;
      }
      startCloudAssetJob();  // whatever was requested while this job ran
    };
  });
}

void MainWindow::fetchReferencedAssets(const Json& json) {
  if (!hasActiveCloudLink_ || !doc_.isOpen()) return;
  std::vector<std::string> refs = CollectReferencedAssetPaths(json);
  refs.erase(std::remove_if(refs.begin(), refs.end(), [this](const std::string& rel) { return unavailableAssets_.count(rel) > 0; }),
             refs.end());
  std::vector<std::string> missing = MissingLocalAssets(doc_.dir(), refs);
  if (!missing.empty()) requestCloudAssetSync(missing, false);
}

void MainWindow::assetFilesArrived(const std::vector<std::string>& rels) {
  if (!doc_.isOpen()) return;
  // Gfx keeps a failed decode as nullptr, so a preview drawn before the file arrived stays blank otherwise.
  for (const std::string& rel : rels) {
    std::wstring path = CloudAssetLocalPath(doc_.dir(), rel);
    gfx_.forgetImage(path);
    audio_.forgetFile(path);
  }
  graph_.invalidateLayouts();
  invalidate();
}

void MainWindow::uploadCurrentProjectToCloud() {
  if (!doc_.isOpen() || !account_.loggedIn) return;
  if (!account_.canHostCloud()) {
    toast(tx("클라우드 프로젝트 업로드에는 Cloud Basic 또는 Cloud Team 플랜이 필요합니다."));
    return;
  }
  std::string localId = doc_.json()["id"].str();
  std::string name = doc_.json()["name"].str();
  Json snapshot = doc_.json();

  std::wstring baseUrl = ResolveApiBaseUrl(paths_);
  std::string token = account_.token;
  toast(tx("클라우드에 프로젝트를 업로드하는 중..."));

  RunInBackground(hwnd_, [this, baseUrl, token, localId, name, snapshot = std::move(snapshot)]() -> std::function<void()> {
    CollabSimpleResult cr = CollabCreateCloudProject(baseUrl, token, localId, name, snapshot);
    if (!cr.ok) {
      return [this, msg = cr.message] { toast(msg); };
    }
    std::string cloudPid = cr.stringValue;
    return [this, localId, cloudPid, rev = cr.numValue, snapshot]() {
      CloudLinkInfo link{cloudPid, "owner", true, rev > 0 ? rev : 1};
      SaveCloudLink(paths_, localId, link);
      if (!doc_.isOpen() || doc_.json()["id"].str() != localId) return;  // another project was opened meanwhile
      activeCloudLink_ = link;
      hasActiveCloudLink_ = true;
      lastSyncedJson_ = snapshot;
      collabWs_.joinRoom(cloudPid);
      // Asset files go up in the background (reading the server's list first, in case it already has some).
      resetCloudAssetState();
      requestCloudAssetSync({}, true, true);
      distributeRemotePeers();
      toast(tx("클라우드에 프로젝트를 올렸습니다. 이제 팀원을 초대할 수 있습니다."));
      collabDlg_.show();
      invalidate();
    };
  });
}

void MainWindow::syncCloudProjectAsync(const std::string& cloudProjectId, const std::string& role, bool openAfter) {
  if (!account_.loggedIn || cloudProjectId.empty()) return;
  std::wstring baseUrl = ResolveApiBaseUrl(paths_);
  std::string token = account_.token;
  std::wstring projectsRoot = paths_.projectsRoot;
  std::string existingLocalId = FindLocalProjectByCloudId(paths_, cloudProjectId);
  toast(tx("클라우드 프로젝트를 불러오는 중..."));

  RunInBackground(hwnd_, [this, baseUrl, token, projectsRoot, cloudProjectId, role, existingLocalId, openAfter]() -> std::function<void()> {
    CloudProjectDetail det = CollabFetchProject(baseUrl, token, cloudProjectId);
    if (!det.ok || !det.projectJson.isObject()) {
      return [this, err = det.error] { toast(err.empty() ? tx("클라우드 프로젝트를 가져오지 못했습니다.") : err); };
    }
    std::string localId = existingLocalId.empty() ? det.projectJson["id"].str() : existingLocalId;
    if (localId.empty()) localId = cloudProjectId;
    std::wstring dir = projectsRoot + L"\\" + Widen(localId);
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    WriteProjectFile(dir, det.projectJson);
    // Asset files follow once the project is open (requestCloudAssetSync below), so opening is not
    // held up by downloads and previews refresh as each file lands.

    return [this, localId, cloudProjectId, det = std::move(det), role, openAfter]() mutable {
      CloudLinkInfo link;
      if (!LoadCloudLink(paths_, localId, link)) link.localSaveEnabled = true;
      link.cloudProjectId = cloudProjectId;
      link.role = det.project.role.empty() ? role : det.project.role;
      link.lastRevision = det.project.revision;
      SaveCloudLink(paths_, localId, link);

      if (openAfter) {
        projects_ = ListProjects(paths_.projectsRoot);
        std::wstring wid = Widen(localId);
        for (size_t i = 0; i < projects_.size(); ++i) {
          if (projects_[i].id == wid) {
            if (doc_.isOpen() && doc_.json()["id"].str() == localId) {
              applyingRemoteOp_ = true;
              doc_.json() = det.projectJson;
              lastSyncedJson_ = det.projectJson;
              activeCloudLink_ = link;
              hasActiveCloudLink_ = true;
              applyingRemoteOp_ = false;
              graph_.documentReplaced();
              stage_.projectChanged();
              doctor_.projectChanged();
              assets_.projectChanged();
              gui_.projectChanged();
              vars_.projectChanged();
              chapters_.projectChanged();
              collabWs_.joinRoom(cloudProjectId);
              distributeRemotePeers();
            } else {
              openProject(static_cast<int>(i));
            }
            break;
          }
        }
        toast(tx("클라우드 프로젝트 '{0}'을(를) 열었습니다.", {Widen(det.project.name)}));
      } else if (doc_.isOpen() && doc_.json()["id"].str() == localId && det.project.revision > activeCloudLink_.lastRevision) {
        applyingRemoteOp_ = true;
        doc_.json() = det.projectJson;
        lastSyncedJson_ = det.projectJson;
        activeCloudLink_ = link;
        applyingRemoteOp_ = false;
        graph_.invalidateLayouts();
        doctor_.refresh();
        invalidate();
      }

      // The server's asset list: fetch every file that differs here (including ones uploaded while this
      // computer was away), then upload local files the server does not have yet.
      if (doc_.isOpen() && doc_.json()["id"].str() == localId && hasActiveCloudLink_ && activeCloudLink_.cloudProjectId == cloudProjectId) {
        std::vector<std::string> rels;
        cloudAssetShas_.clear();
        for (const CloudAssetInfo& a : det.assets) {
          std::string rel = NormalizeCloudAssetPath(a.relPath);
          if (rel.empty() || a.sha256.empty()) continue;
          cloudAssetShas_[rel] = a.sha256;
          rels.push_back(std::move(rel));
        }
        cloudAssetIndexReady_ = true;
        requestCloudAssetSync(rels, true);
      }
    };
  });
}

void MainWindow::pushCloudChanges() {
  if (!hasActiveCloudLink_ || !doc_.isOpen() || !account_.loggedIn || applyingRemoteOp_) return;
  std::string cloudPid = activeCloudLink_.cloudProjectId;

  Json delta;
  if (collabWs_.isConnected()) {
    pushCloudOps();
  } else if (ComputeProjectDelta(lastSyncedJson_, doc_.json(), delta, false)) {  // REST snapshot path
    lastSyncedJson_ = doc_.json();
    std::wstring baseUrl = ResolveApiBaseUrl(paths_);
    std::string token = account_.token;
    Json snapshot = doc_.json();
    int64_t rev = activeCloudLink_.lastRevision;
    RunInBackground(hwnd_, [this, baseUrl, token, cloudPid, snapshot = std::move(snapshot), rev]() -> std::function<void()> {
      CollabSimpleResult r = CollabPushSnapshot(baseUrl, token, cloudPid, snapshot, rev);
      return [this, r] {
        if (r.ok && r.numValue > 0 && hasActiveCloudLink_) {
          activeCloudLink_.lastRevision = r.numValue;
          if (doc_.isOpen()) SaveCloudLink(paths_, doc_.json()["id"].str(), activeCloudLink_);
        }
      };
    });
  }

  // Every save checks the asset files, whichever path sent the document (live drag sync may already have
  // sent it, so no delta here does not mean no new file). Unchanged files cost no request.
  requestCloudAssetSync({}, true);
}

// ---------------------------------------------------------------------------------------------------
// Realtime room extras: live drag sync, tab presence, shared playtest view, summon, corner prompts

namespace {
constexpr uint64_t kPromptLifeMs = 30000;
const char* TabKey(int tab) {
  static const char* kKeys[] = {"graph", "assets", "gui", "settings"};
  return (tab >= 0 && tab < 4) ? kKeys[tab] : "graph";
}
}  // namespace

bool MainWindow::pushCloudOps() {
  if (!hasActiveCloudLink_ || !doc_.isOpen() || !account_.loggedIn || applyingRemoteOp_ || !collabWs_.isConnected()) return false;
  Json delta;
  if (!ComputeProjectDelta(lastSyncedJson_, doc_.json(), delta, collabWs_.serverSupportsPaths())) return false;
  lastSyncedJson_ = doc_.json();
  collabWs_.sendOp(activeCloudLink_.cloudProjectId, "op_" + Base36Now() + RandomBase36(3), delta);
  return true;
}

void MainWindow::updateCollabTimer() {
  bool inRoom = hasActiveCloudLink_ && collabWs_.isConnected() && !remotePeers_.empty();
  bool on = inRoom || !prompts_.empty() || playHosting_ || spectateHostId_ != 0;
  if (on == collabTimerOn_) return;
  collabTimerOn_ = on;
  if (on) SetTimer(hwnd_, kCollabTimer, 80, nullptr);
  else KillTimer(hwnd_, kCollabTimer);
}

void MainWindow::collabTick() {
  // Drags edit the document on every move; sending those edits now lets teammates watch the element move
  // (and drag other elements at the same time) instead of waiting for the save.
  if (gui_.capturing() || graph_.capturing()) pushCloudOps();
  if (playHosting_) broadcastPlayState(false);
  if (tab_ == Tab::Graph) graph_.flushPresence();
  else if (tab_ == Tab::Gui) gui_.flushPresence();
  expirePrompts();
  if (!prompts_.empty()) invalidate();  // countdown bars
  updateCollabTimer();
}

void MainWindow::sendTabPresence() {
  if (!hasActiveCloudLink_ || !collabWs_.isConnected()) return;
  Json p = Json::Object();
  p.set("tab", Json::String(TabKey(static_cast<int>(tab_))));
  p.set("hasCursor", Json::Bool(false));
  if (tab_ == Tab::Graph) {
    p.set("scriptId", Json::String(graph_.scriptId()));
    p.set("selectedNodeId", Json::String(graph_.primary()));
  } else if (tab_ == Tab::Gui) {
    p.set("guiPresetId", Json::String(gui_.currentPresetId()));
    p.set("guiScreen", Json::String(gui_.currentScreen()));
  }
  collabWs_.sendPresence(p);
}

Json MainWindow::myLocation() const {
  Json loc = Json::Object();
  loc.set("tab", Json::String(TabKey(static_cast<int>(tab_))));
  if (tab_ == Tab::Graph) {
    loc.set("scriptId", Json::String(graph_.scriptId()));
    loc.set("nodeId", Json::String(graph_.primary()));
    float px = 0, py = 0, z = 1;
    graph_.getViewport(px, py, z);
    const RectF& b = graph_.bounds();
    if (z > 0) {
      loc.set("x", Json::Number((b.w / 2 - px) / z));
      loc.set("y", Json::Number((b.h / 2 - py) / z));
    }
  } else if (tab_ == Tab::Gui) {
    GuiPresetView& gv = const_cast<GuiPresetView&>(gui_);
    loc.set("guiPresetId", Json::String(gv.currentPresetId()));
    loc.set("guiScreen", Json::String(gv.currentScreen()));
  }
  return loc;
}

void MainWindow::goToLocation(const Json& loc) {
  if (!doc_.isOpen() || !loc.isObject()) return;
  if (stage_.expanded()) stage_.setExpanded(false);
  stage_.closeOverlay();
  std::string tab = loc["tab"].str("graph");
  if (tab == "assets") tab_ = Tab::Assets;
  else if (tab == "gui") tab_ = Tab::Gui;
  else if (tab == "settings") tab_ = Tab::Settings;
  else tab_ = Tab::Graph;
  if (tab_ == Tab::Graph) {
    std::string nodeId = loc["nodeId"].str();
    std::string scriptId = loc["scriptId"].str();
    bool knownScript = false;
    for (const Json& sc : doc_.json()["scripts"].items())
      if (sc["id"].str() == scriptId) knownScript = true;
    bool knownNode = false;
    if (!nodeId.empty())
      for (const Json& n : doc_.json()["nodes"].items())
        if (n["id"].str() == nodeId) knownNode = true;
    if (knownNode) graph_.focusNode(nodeId, false);
    else if (knownScript && loc["x"].isNumber()) graph_.centerOn(scriptId, static_cast<float>(loc["x"].asNumber()), static_cast<float>(loc["y"].asNumber()));
    else if (knownScript) graph_.setScript(scriptId);
  } else if (tab_ == Tab::Gui) {
    gui_.showScreen(loc["guiPresetId"].str(), loc["guiScreen"].str());
  }
  sendTabPresence();
  invalidate();
}

void MainWindow::summonPeer(const RemotePeer& peer) {
  if (!collabWs_.isConnected() || peer.userId <= 0) return;
  if (!collabWs_.serverSupportsSignals()) {
    toast(tx("서버가 아직 호출 기능을 지원하지 않습니다. 서버 업데이트 후 다시 시도해 주세요."));
    return;
  }
  Json payload = Json::Object();
  payload.set("location", myLocation());
  collabWs_.sendSignal("summon", peer.userId, payload);
  toast(tx("{0}님을 내 위치로 호출했습니다.", {Widen(peer.displayName())}));
}

void MainWindow::togglePlayShare() {
  if (playHosting_) {
    endPlayShare(true);
    toast(tx("함께 보기를 종료했습니다."));
    return;
  }
  if (!stage_.hasPlayState() || !collabWs_.isConnected() || remotePeers_.empty()) return;
  playHosting_ = true;
  playViewers_.clear();
  lastPlayKey_.clear();
  collabWs_.sendSignal("playtest_invite", 0, Json::Object());
  toast(tx("팀원에게 플레이테스트 함께 보기를 요청했습니다."));
  updateCollabTimer();
}

void MainWindow::broadcastPlayState(bool force, int64_t toUserId) {
  if (!playHosting_) return;
  if (!stage_.hasPlayState()) {  // the host went back to stage editing
    endPlayShare(true);
    return;
  }
  if (playViewers_.empty() && toUserId == 0) return;
  std::string key = stage_.exportPlayState(false).Dump(-1);
  if (!force && key == lastPlayKey_) return;
  Json payload = Json::Object();
  payload.set("state", stage_.exportPlayState(true));
  if (toUserId > 0) {
    collabWs_.sendSignal("playtest_state", toUserId, payload);
    return;
  }
  lastPlayKey_ = key;
  for (int64_t v : playViewers_) collabWs_.sendSignal("playtest_state", v, payload);
}

void MainWindow::endPlayShare(bool notify) {
  if (!playHosting_) return;
  playHosting_ = false;
  if (notify && collabWs_.isConnected()) collabWs_.sendSignal("playtest_end", 0, Json::Object());  // also clears pending invites
  playViewers_.clear();
  lastPlayKey_.clear();
  updateCollabTimer();
  invalidate();
}

void MainWindow::leaveSpectate(bool notifyHost) {
  if (spectateHostId_ == 0) return;
  if (notifyHost && collabWs_.isConnected()) collabWs_.sendSignal("playtest_leave", spectateHostId_, Json::Object());
  spectateHostId_ = 0;
  stage_.stopSpectating();
  updateCollabTimer();
  invalidate();
}

void MainWindow::handleSignal(const CollabWsEvent& ev) {
  if (!doc_.isOpen() || !hasActiveCloudLink_ || ev.projectId != activeCloudLink_.cloudProjectId || ev.senderUserId <= 0) return;
  std::wstring name = Widen(ev.senderName);
  int64_t from = ev.senderUserId;
  auto dropPrompts = [&](const char* kind) {
    prompts_.erase(std::remove_if(prompts_.begin(), prompts_.end(),
                                  [&](const CornerPrompt& p) { return p.fromUserId == from && p.kind == kind; }),
                   prompts_.end());
  };

  if (ev.signalKind == "summon") {
    Json loc = ev.payload["location"];
    if (!loc.isObject()) return;
    dropPrompts("summon");
    CornerPrompt p;
    p.kind = "summon";
    p.fromUserId = from;
    p.color = ev.senderColor;
    p.title = tx("{0}님이 호출했습니다", {name});
    p.body = tx("{0} 화면으로 이동할까요?", {DescribeCollabLocation(doc_.json(), loc["tab"].str(), loc["scriptId"].str(),
                                                                    loc["guiPresetId"].str(), loc["guiScreen"].str())});
    p.acceptLabel = tx("이동");
    p.onAccept = [this, loc, from, name] {
      goToLocation(loc);
      Json r = Json::Object();
      r.set("accepted", Json::Bool(true));
      collabWs_.sendSignal("summon_reply", from, r);
      toast(tx("{0}님이 있는 화면으로 이동했습니다.", {name}));
    };
    p.onDecline = [this, from] {
      Json r = Json::Object();
      r.set("accepted", Json::Bool(false));
      collabWs_.sendSignal("summon_reply", from, r);
    };
    pushPrompt(std::move(p));
  } else if (ev.signalKind == "summon_reply") {
    toast(ev.payload["accepted"].asBool() ? tx("{0}님이 호출을 수락해 내 화면으로 왔습니다.", {name})
                                          : tx("{0}님이 지금은 이동할 수 없다고 응답했습니다.", {name}));
  } else if (ev.signalKind == "playtest_invite") {
    dropPrompts("playtest");
    CornerPrompt p;
    p.kind = "playtest";
    p.fromUserId = from;
    p.color = ev.senderColor;
    p.title = tx("{0}님이 플레이테스트 함께 보기를 요청했습니다", {name});
    p.body = tx("수락하면 {0}님의 테스트 화면을 함께 봅니다. 조작은 {0}님만 할 수 있습니다.", {name});
    p.acceptLabel = tx("함께 보기");
    p.onAccept = [this, from, name] {
      if (playHosting_) endPlayShare(true);
      if (spectateHostId_ && spectateHostId_ != from) leaveSpectate(true);
      spectateHostId_ = from;
      tab_ = Tab::Graph;
      stage_.startSpectating(name);
      collabWs_.sendSignal("playtest_join", from, Json::Object());
      sendTabPresence();
      updateCollabTimer();
    };
    pushPrompt(std::move(p));
  } else if (ev.signalKind == "playtest_join") {
    if (!playHosting_) {  // stale invite: tell the late viewer it already ended
      collabWs_.sendSignal("playtest_end", from, Json::Object());
      return;
    }
    if (std::find(playViewers_.begin(), playViewers_.end(), from) == playViewers_.end()) playViewers_.push_back(from);
    broadcastPlayState(true, from);
    toast(tx("{0}님이 함께 보기에 참여했습니다.", {name}));
  } else if (ev.signalKind == "playtest_leave") {
    playViewers_.erase(std::remove(playViewers_.begin(), playViewers_.end(), from), playViewers_.end());
    toast(tx("{0}님이 함께 보기에서 나갔습니다.", {name}));
  } else if (ev.signalKind == "playtest_state") {
    if (spectateHostId_ == from) stage_.applyRemotePlayState(ev.payload["state"]);
  } else if (ev.signalKind == "playtest_end") {
    dropPrompts("playtest");
    if (spectateHostId_ == from) {
      leaveSpectate(false);
      toast(tx("{0}님이 함께 보기를 종료했습니다.", {name}));
    }
  }
  invalidate();
}

void MainWindow::pushPrompt(CornerPrompt p) {
  p.id = nextPromptId_++;
  p.expiresAt = GetTickCount64() + kPromptLifeMs;
  prompts_.push_back(std::move(p));
  while (prompts_.size() > 4) prompts_.erase(prompts_.begin());
  MessageBeep(MB_OK);
  updateCollabTimer();
  invalidate();
}

void MainWindow::expirePrompts() {
  uint64_t now = GetTickCount64();
  size_t before = prompts_.size();
  prompts_.erase(std::remove_if(prompts_.begin(), prompts_.end(), [&](const CornerPrompt& p) { return now >= p.expiresAt; }),
                 prompts_.end());
  if (prompts_.size() != before) invalidate();
}

void MainWindow::paintPrompts() {
  if (prompts_.empty()) return;
  Gfx& g = gfx_;
  const float w = std::min(360.0f, width_ - 32.0f), h = 118.0f;
  float y = height_ - 16.0f;
  uint64_t now = GetTickCount64();
  TextStyle titleSt{13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, bodySt{12.5f}, btnSt{12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD};
  for (auto it = prompts_.rbegin(); it != prompts_.rend(); ++it) {  // newest at the bottom
    CornerPrompt& p = *it;
    y -= h;
    RectF r{width_ - 16.0f - w, y, w, h};
    p.rect = r;
    uint32_t col = ParsePeerColorArgb(p.color, 0xFF);
    g.fillRound({r.x, r.y + 4, r.w, r.h}, theme::radiusInner + 2, 0x55000000);
    g.fillRound(r, theme::radiusInner + 2, theme::paper3);
    g.strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, theme::radiusInner + 2, ParsePeerColorArgb(p.color, 0x99));
    g.fillRound({r.x + 14, r.y + 16, 10, 10}, 5, col);
    g.text(p.title, {r.x + 32, r.y + 10, r.w - 46, 22}, titleSt, theme::ink);
    g.textBlock(p.body, {r.x + 32, r.y + 34, r.w - 46, 36}, bodySt, theme::ink2, 18, 2);

    std::wstring decline = tx("거절");
    float wd = g.measure(decline, btnSt) + 28, wa = g.measure(p.acceptLabel, btnSt) + 28;
    p.acceptRect = {r.right() - 14 - wa, r.bottom() - 40, wa, 28};
    p.declineRect = {p.acceptRect.x - 8 - wd, r.bottom() - 40, wd, 28};
    bool ha = p.acceptRect.contains(mouseX_, mouseY_), hd = p.declineRect.contains(mouseX_, mouseY_);
    g.fillRound(p.acceptRect, theme::radiusInner, theme::accent);
    if (ha) g.fillRound(p.acceptRect, theme::radiusInner, 0x26FFFFFF);
    g.text(p.acceptLabel, p.acceptRect, btnSt, theme::accentInk, TextAlign::Center);
    g.fillRound(p.declineRect, theme::radiusInner, hd ? theme::paper4 : theme::paper2);
    g.strokeRound({p.declineRect.x + 0.5f, p.declineRect.y + 0.5f, p.declineRect.w - 1, p.declineRect.h - 1}, theme::radiusInner, theme::rule);
    g.text(decline, p.declineRect, btnSt, theme::ink2, TextAlign::Center);

    // Time left before the request lapses
    float left = p.expiresAt > now ? static_cast<float>(p.expiresAt - now) / kPromptLifeMs : 0.0f;
    g.fillRect({r.x + 12, r.bottom() - 5, (r.w - 24) * left, 2}, ParsePeerColorArgb(p.color, 0xAA));
    y -= 10.0f;
  }
}

bool MainWindow::promptMouseDown(float x, float y) {
  for (size_t i = 0; i < prompts_.size(); ++i) {
    CornerPrompt& p = prompts_[i];
    if (!p.rect.contains(x, y)) continue;
    std::function<void()> act;
    if (p.acceptRect.contains(x, y)) act = p.onAccept;
    else if (p.declineRect.contains(x, y)) act = p.onDecline;
    else return true;  // the card itself swallows the click
    prompts_.erase(prompts_.begin() + static_cast<std::ptrdiff_t>(i));
    if (act) act();
    updateCollabTimer();
    invalidate();
    return true;
  }
  return false;
}

void MainWindow::handleCollabWsEvents() {
  std::vector<CollabWsEvent> evs;
  collabWs_.popEvents(evs);
  if (evs.empty()) return;

  bool needPeerPush = false;
  bool needGraphRefresh = false;

  for (CollabWsEvent& ev : evs) {
    switch (ev.type) {
      case CollabWsEvent::Type::Connected:
        if (hasActiveCloudLink_ && !activeCloudLink_.cloudProjectId.empty()) {
          collabWs_.joinRoom(activeCloudLink_.cloudProjectId);
        }
        needPeerPush = true;
        break;
      case CollabWsEvent::Type::Disconnected:
        if (hasActiveCloudLink_) cloudAssetResyncOnJoin_ = true;
        remotePeers_.clear();
        endPlayShare(false);
        leaveSpectate(false);
        needPeerPush = true;
        break;
      case CollabWsEvent::Type::Notification:
        ++unreadNotifCount_;
        toast(Widen(ev.notification.title) + L": " + Widen(ev.notification.body));
        if (notifDlg_.isOpen()) notifDlg_.refresh();
        break;
      case CollabWsEvent::Type::RoomState:
        remotePeers_ = std::move(ev.peers);
        sendTabPresence();  // joined: tell the room which screen I am on
        if (hasActiveCloudLink_ && ev.revision > 0) activeCloudLink_.lastRevision = ev.revision;
        if (hasActiveCloudLink_ && ev.projectId == activeCloudLink_.cloudProjectId &&
            (cloudAssetResyncOnJoin_ || (!cloudAssetIndexReady_ && pendingAssetScan_))) {
          // Back after a disconnect (asset_updated announcements made meanwhile were missed), or saves are
          // waiting for the server's asset list because reading it at open failed.
          cloudAssetResyncOnJoin_ = false;
          requestCloudAssetSync({}, true, true);
        }
        needPeerPush = true;
        break;
      case CollabWsEvent::Type::PeerJoined: {
        bool found = false;
        for (RemotePeer& p : remotePeers_) {
          if (p.userId == ev.peer.userId) { p = ev.peer; found = true; break; }
        }
        if (!found) remotePeers_.push_back(ev.peer);
        toast(tx("{0}님이 협업에 참여했습니다.", {Widen(ev.peer.displayName())}));
        needPeerPush = true;
        break;
      }
      case CollabWsEvent::Type::PeerLeft:
        if (spectateHostId_ == ev.peer.userId) {
          leaveSpectate(false);
          toast(tx("{0}님이 나가서 함께 보기가 끝났습니다.", {Widen(ev.peer.displayName())}));
        }
        playViewers_.erase(std::remove(playViewers_.begin(), playViewers_.end(), ev.peer.userId), playViewers_.end());
        prompts_.erase(std::remove_if(prompts_.begin(), prompts_.end(), [&](const CornerPrompt& p) { return p.fromUserId == ev.peer.userId; }),
                       prompts_.end());
        remotePeers_.erase(
            std::remove_if(remotePeers_.begin(), remotePeers_.end(),
                           [&](const RemotePeer& p) { return p.userId == ev.peer.userId; }),
            remotePeers_.end());
        needPeerPush = true;
        break;
      case CollabWsEvent::Type::Presence: {
        bool found = false;
        for (RemotePeer& p : remotePeers_) {
          if (p.userId == ev.peer.userId) { p = ev.peer; found = true; break; }
        }
        if (!found) remotePeers_.push_back(ev.peer);
        needPeerPush = true;
        break;
      }
      case CollabWsEvent::Type::OpAck:
        if (hasActiveCloudLink_ && ev.revision > activeCloudLink_.lastRevision) {
          activeCloudLink_.lastRevision = ev.revision;
          if (doc_.isOpen()) SaveCloudLink(paths_, doc_.json()["id"].str(), activeCloudLink_);
        }
        break;
      case CollabWsEvent::Type::OpApplied:
        if (doc_.isOpen() && hasActiveCloudLink_ && ev.projectId == activeCloudLink_.cloudProjectId) {
          applyingRemoteOp_ = true;
          // Apply to the baseline too (not reset it to doc_), so local edits not yet sent stay pending.
          ApplyProjectDelta(lastSyncedJson_, ev.changes);
          if (ApplyProjectDelta(doc_.json(), ev.changes)) {
            activeCloudLink_.lastRevision = ev.revision;
            if (activeCloudLink_.localSaveEnabled) WriteProjectFile(doc_.dir(), doc_.json());
            needGraphRefresh = true;
          }
          applyingRemoteOp_ = false;
          fetchReferencedAssets(ev.changes);  // a teammate's new asset entry: get its file too
        }
        break;
      case CollabWsEvent::Type::DocSync:
        if (doc_.isOpen() && hasActiveCloudLink_ && ev.projectId == activeCloudLink_.cloudProjectId && ev.projectJson.isObject()) {
          applyingRemoteOp_ = true;
          doc_.json() = ev.projectJson;
          lastSyncedJson_ = doc_.json();
          activeCloudLink_.lastRevision = ev.revision;
          if (activeCloudLink_.localSaveEnabled) WriteProjectFile(doc_.dir(), doc_.json());
          applyingRemoteOp_ = false;
          needGraphRefresh = true;
          fetchReferencedAssets(doc_.json());
        }
        break;
      case CollabWsEvent::Type::AssetUpdated:
        // Also for my own uploads: the same account on another computer, or this one (then the hashes
        // match and nothing is downloaded).
        if (doc_.isOpen() && hasActiveCloudLink_ && ev.projectId == activeCloudLink_.cloudProjectId) {
          std::string rel = NormalizeCloudAssetPath(ev.relPath);
          if (!rel.empty()) {
            // Applied when the next job starts, after a running job's (older) findings are merged.
            if (!ev.sha256.empty()) announcedAssetShas_[rel] = ev.sha256;
            unavailableAssets_.erase(rel);
            requestCloudAssetSync({rel}, false);
          }
        }
        break;
      case CollabWsEvent::Type::Kicked:
        if (doc_.isOpen() && hasActiveCloudLink_ && ev.projectId == activeCloudLink_.cloudProjectId) {
          endPlayShare(false);
          leaveSpectate(false);
          prompts_.clear();  // summons and playtest invites from that room no longer apply
          RemoveCloudLink(paths_, doc_.json()["id"].str());
          hasActiveCloudLink_ = false;
          resetCloudAssetState();
          remotePeers_.clear();
          needPeerPush = true;
          toast(tx("클라우드 프로젝트에서 나갔거나 제외되었습니다."));
        }
        break;
      case CollabWsEvent::Type::Signal:
        handleSignal(ev);
        break;
      case CollabWsEvent::Type::Error:
        if (!ev.errorText.empty()) toast(ev.errorText);
        break;
    }
  }
  updateCollabTimer();

  if (needPeerPush) distributeRemotePeers();
  if (needGraphRefresh) {
    graph_.invalidateLayouts();
    doctor_.refresh();
  }
  invalidate();
}

// ---------------------------------------------------------------------------------------------------
// Persistent UI preferences (panel sizes, node canvas pan/zoom, playtest volume)

void MainWindow::loadUiPrefs() {
  Json cfg = ReadConfig(paths_);
  const Json* ui = cfg.find("ui");
  if (!ui || !ui->isObject()) return;
  if (const Json* v = ui->find("rightDockWidth"); v && v->type() == Json::Type::Number) {
    rightDockW_ = std::clamp(static_cast<float>(v->asNumber()), 320.0f, 1200.0f);
  }
  if (const Json* v = ui->find("stageHeight"); v && v->type() == Json::Type::Number) {
    stageH_ = std::clamp(static_cast<float>(v->asNumber()), 180.0f, 900.0f);
  }
  if (const Json* v = ui->find("playtestVolume"); v && v->type() == Json::Type::Number) {
    audio_.setPlaytestVolume(std::clamp(static_cast<float>(v->asNumber()), 0.0f, 1.0f));
  }
  if (const Json* v = ui->find("playtestMuted"); v && v->type() == Json::Type::Bool) {
    audio_.setMuted(v->asBool());
  }
  if (const Json* gv = ui->find("graphViews"); gv && gv->isObject()) {
    savedGraphViews_ = *gv;
  }
  if (const Json* ls = ui->find("lastScripts"); ls && ls->isObject()) {
    savedLastScripts_ = *ls;
  }
  if (const Json* vm = ui->find("graphViewMode"); vm && vm->type() == Json::Type::Number) {
    int m = std::clamp(static_cast<int>(vm->asNumber()), 0, 2);
    graph_.setViewMode(static_cast<GraphView::ViewMode>(m));
  }
  const Json* mw = ui->find("minimapWidth");
  const Json* mh = ui->find("minimapHeight");
  if (mw && mh && mw->type() == Json::Type::Number && mh->type() == Json::Type::Number) {
    graph_.setMinimapSize(static_cast<float>(mw->asNumber()), static_cast<float>(mh->asNumber()));
  }
}

void MainWindow::rememberCurrentGraphViewport() {
  if (!doc_.isOpen()) return;
  std::string pid = doc_.json()["id"].str();
  std::string sid = graph_.scriptId();
  if (pid.empty() || sid.empty()) return;
  if (!savedLastScripts_.isObject()) savedLastScripts_ = Json::Object();
  savedLastScripts_.set(pid, Json::String(sid));
  if (graph_.hasViewport()) {
    float px = 0, py = 0, z = 1;
    graph_.getViewport(px, py, z);
    Json vp = Json::Object();
    vp.set("panX", Json::Number(px));
    vp.set("panY", Json::Number(py));
    vp.set("zoom", Json::Number(z));
    if (!savedGraphViews_.isObject()) savedGraphViews_ = Json::Object();
    savedGraphViews_.set(pid + "/" + sid, std::move(vp));
  }
}

void MainWindow::saveUiPrefs() {
  rememberCurrentGraphViewport();
  Json cfg = ReadConfig(paths_);
  Json ui = Json::Object();
  ui.set("rightDockWidth", Json::Number(std::round(rightDockW_)));
  ui.set("stageHeight", Json::Number(std::round(stageH_)));
  ui.set("playtestVolume", Json::Number(std::round(static_cast<double>(audio_.playtestVolume()) * 100.0) / 100.0));
  ui.set("playtestMuted", Json::Bool(audio_.muted()));
  if (savedGraphViews_.isObject()) ui.set("graphViews", savedGraphViews_);
  if (savedLastScripts_.isObject()) ui.set("lastScripts", savedLastScripts_);
  ui.set("graphViewMode", Json::Number(static_cast<int>(graph_.viewMode())));
  float mmw = 212.0f, mmh = 138.0f;
  graph_.getMinimapSize(mmw, mmh);
  ui.set("minimapWidth", Json::Number(std::round(mmw)));
  ui.set("minimapHeight", Json::Number(std::round(mmh)));
  cfg.set("ui", std::move(ui));
  WriteConfig(paths_, cfg);
}

// ---------------------------------------------------------------------------------------------------
// Project

void MainWindow::openProject(int index, const std::string& scriptId) {
  if (index < 0 || index >= static_cast<int>(projects_.size())) return;
  editor_.end();
  renaming_ = false;
  rememberCurrentGraphViewport();
  if (doc_.isOpen() && doc_.dirty()) saveNow();
  ProjectDoc next;
  if (!next.open(paths_.projectsRoot, projects_[static_cast<size_t>(index)].id)) {
    toast(tx("프로젝트를 열 수 없습니다: {0}", {projects_[static_cast<size_t>(index)].name}));
    return;
  }
  doc_ = std::move(next);
  current_ = index;
  saveFailed_ = false;
  collabWs_.leaveRoom();
  remotePeers_.clear();
  lastSyncedJson_ = doc_.json();
  std::string localId = doc_.json()["id"].str();
  resetCloudAssetState();
  hasActiveCloudLink_ = LoadCloudLink(paths_, localId, activeCloudLink_);
  if (hasActiveCloudLink_ && account_.loggedIn) {
    collabWs_.joinRoom(activeCloudLink_.cloudProjectId);
    syncCloudProjectAsync(activeCloudLink_.cloudProjectId, activeCloudLink_.role, false);
  }
  distributeRemotePeers();
  // Studio-made projects draw Ren'Py's tutorial GUI images (copied from the SDK once).
  if (doc_.json()["settings"]["studioUi"].asBool()) EnsureGuiAssets(paths_, doc_.dir());
  SyncAllPluginGuiLayers(doc_.json());
  graph_.documentReplaced();
  stage_.projectChanged();
  doctor_.projectChanged();
  assets_.projectChanged();
  gui_.projectChanged();
  vars_.projectChanged();
  chapters_.projectChanged();
  graph_.setScript("");
  std::string targetScript = scriptId;
  if (targetScript.empty() && savedLastScripts_.isObject()) {
    std::string saved = savedLastScripts_[doc_.json()["id"].str()].str();
    if (!saved.empty()) {
      for (const Json& s : doc_.json()["scripts"].items())
        if (s["id"].str() == saved) {
          targetScript = saved;
          break;
        }
    }
  }
  graph_.setScript(targetScript.empty() ? PickActiveScript(doc_.json()) : targetScript);
  invalidate();
}

// A project made by the new project dialog: list it, open it, then report like the Electron app.
void MainWindow::openCreated(ImportReport report, const std::wstring& message, bool notice) {
  projects_ = ListProjects(paths_.projectsRoot);
  std::wstring id = Widen(report.project["id"].str());
  current_ = -1;
  doc_ = ProjectDoc{};  // already saved; nothing to write back
  for (size_t i = 0; i < projects_.size(); ++i)
    if (projects_[i].id == id) openProject(static_cast<int>(i));
  if (notice) {
    std::vector<std::wstring> warnings;
    for (const auto& w : report.warnings) warnings.push_back(Widen(w));
    notice_.open(message,
                 tx("챕터 {0}개 · 노드 {1}개 (코드 노드 {2}개)", {std::to_wstring(report.chapterCount), std::to_wstring(report.project["nodes"].size()),
                                                            std::to_wstring(report.codeNodeCount)}),
                 warnings, true);
  } else {
    toast(message);
  }
}

void MainWindow::importRpyFiles() {
  if (!doc_.isOpen()) return;
  std::vector<std::wstring> files = PickFiles(hwnd_, tx("Ren'Py 스크립트(.rpy) 불러오기"), tx("Ren'Py 스크립트"), L"*.rpy", true);
  if (files.empty()) return;
  KillTimer(hwnd_, kSaveTimer);
  ImportReport report;
  std::wstring err;
  std::vector<std::string> before;
  for (const Json& s : doc_.json()["scripts"].items()) before.push_back(s["id"].str());
  if (!ImportScriptFiles(doc_.json(), doc_.dir(), files, report, err)) {
    notice_.open(tx("불러오기를 할 수 없습니다"), err, {}, false);
    return;
  }
  // The saved result replaces the open project (fresh undo history), showing the first new chapter.
  std::string firstNew;
  for (const Json& s : report.project["scripts"].items())
    if (std::find(before.begin(), before.end(), s["id"].str()) == before.end()) {
      firstNew = s["id"].str();
      break;
    }
  doc_ = ProjectDoc{};
  openProject(current_, firstNew.empty() ? graph_.scriptId() : firstNew);
  if (current_ >= 0) projects_[static_cast<size_t>(current_)].updatedAt = report.project["updatedAt"].str();
  std::vector<std::wstring> warnings;
  for (const auto& w : report.warnings) warnings.push_back(Widen(w));
  notice_.open(tx("스크립트 파일을 불러왔습니다"),
               tx("챕터 {0}개 · 노드 {1}개 (코드 노드 {2}개)", {std::to_wstring(report.chapterCount), std::to_wstring(report.project["nodes"].size()),
                                                          std::to_wstring(report.codeNodeCount)}),
               warnings, true);
}

void MainWindow::startRename() {
  if (!doc_.isOpen()) return;
  popup_.close();
  renaming_ = true;
  renameEsc_ = false;
  renameText_ = Widen(doc_.json()["name"].str());
  TextEditor::Spec spec;
  spec.key = "hdr:name";
  spec.box = {projectPicker_.x, projectPicker_.y, 220, projectPicker_.h};
  spec.text = renameText_;
  spec.fontSize = 13.5f;
  spec.onChange = [this](const std::wstring& s) { renameText_ = s; };
  spec.onKey = [this](UINT vk) {
    if (vk == VK_ESCAPE) renameEsc_ = true;
    return false;
  };
  // Enter or leaving the field renames; Escape keeps the old name.
  spec.onCommit = [this](const std::wstring& text, bool) {
    bool keep = renameEsc_;
    renaming_ = renameEsc_ = false;
    if (!keep) renameProject(text);
    invalidate();
  };
  editor_.begin(spec);
  invalidate();
}

void MainWindow::renameProject(const std::wstring& name) {
  size_t a = name.find_first_not_of(L" \t\r\n　");
  if (a == std::wstring::npos || !doc_.isOpen()) return;
  std::wstring trimmed = name.substr(a, name.find_last_not_of(L" \t\r\n　") - a + 1);
  if (Narrow(trimmed) == doc_.json()["name"].str()) return;
  doc_.json().set("name", Json::String(Narrow(trimmed)));
  if (current_ >= 0) projects_[static_cast<size_t>(current_)].name = trimmed;
  doc_.markDirty();
  scheduleSave();
}

void MainWindow::deleteCurrentProject() {
  if (!doc_.isOpen() || current_ < 0 || current_ >= static_cast<int>(projects_.size())) return;
  popup_.close();
  editor_.end();
  renaming_ = false;
  const int oldIndex = current_;
  const std::wstring delId = projects_[static_cast<size_t>(oldIndex)].id;
  const std::wstring delName = projects_[static_cast<size_t>(oldIndex)].name;

  std::wstring msg = tx("'{0}' 프로젝트를 영구적으로 삭제할까요?\n프로젝트 폴더와 포함된 모든 스크립트·에셋 파일이 삭제되며 되돌릴 수 없습니다.", {delName});
  if (MessageBoxW(hwnd_, msg.c_str(), tx("프로젝트 삭제").c_str(), MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK) return;

  KillTimer(hwnd_, kSaveTimer);
  stage_.closeOverlay();
  stage_.setExpanded(false);
  stage_.stopMedia();
  assets_.stopMedia();
  audio_.stopPreview();
  audio_.stopPlaytest();

  // Remove saved viewport/last-script prefs for the deleted project
  std::string pidNarrow = Narrow(delId);
  if (savedLastScripts_.isObject()) savedLastScripts_.erase(pidNarrow);
  if (savedGraphViews_.isObject()) {
    std::string prefix = pidNarrow + "/";
    std::vector<std::string> stale;
    for (const auto& kv : savedGraphViews_.members()) {
      if (kv.first.rfind(prefix, 0) == 0) stale.push_back(kv.first);
    }
    for (const auto& k : stale) savedGraphViews_.erase(k);
  }

  doc_ = ProjectDoc{};
  current_ = -1;
  saveFailed_ = false;

  std::wstring err;
  bool ok = DeleteProject(paths_, delId, err);
  projects_ = ListProjects(paths_.projectsRoot);

  if (!ok) {
    notice_.open(tx("프로젝트를 삭제하지 못했습니다"), err, {}, false);
    for (size_t i = 0; i < projects_.size(); ++i) {
      if (projects_[i].id == delId) {
        openProject(static_cast<int>(i));
        return;
      }
    }
  }

  if (!projects_.empty()) {
    int nextIdx = std::min(oldIndex, static_cast<int>(projects_.size()) - 1);
    openProject(nextIdx);
  } else {
    graph_.documentReplaced();
    graph_.setScript("");
    stage_.projectChanged();
    doctor_.projectChanged();
    assets_.projectChanged();
    gui_.projectChanged();
    vars_.projectChanged();
    chapters_.projectChanged();
    invalidate();
  }
  saveUiPrefs();
  if (ok) toast(tx("'{0}' 프로젝트를 삭제했습니다.", {delName}));
}

bool MainWindow::saveNow() {
  KillTimer(hwnd_, kSaveTimer);
  if (!doc_.isOpen()) return false;
  bool ok = true;
  if (!hasActiveCloudLink_ || activeCloudLink_.localSaveEnabled) {
    ok = doc_.save();
  } else {
    doc_.json().set("updatedAt", Json::String(NowIso()));
    doc_.clearDirty();
  }
  saveFailed_ = !ok;
  if (!ok) toast(tx("저장하지 못했습니다. 디스크 공간과 폴더 권한을 확인하세요."));
  else if (current_ >= 0) projects_[static_cast<size_t>(current_)].updatedAt = doc_.json()["updatedAt"].str();
  if (hasActiveCloudLink_ && !applyingRemoteOp_) pushCloudChanges();
  invalidate();
  return ok;
}

void MainWindow::scheduleSave() {
  if (applyingRemoteOp_) return;
  if (doc_.isOpen()) doctor_.refresh();
  SetTimer(hwnd_, kSaveTimer, kSaveDelayMs, nullptr);
  invalidate();
}

void MainWindow::openSystemFontPicker(const std::wstring& title, std::function<void(const std::string&)> onPicked) {
  if (!doc_.isOpen()) return;
  editor_.end();
  fontPicker_.open(title, [this, onPicked](const SystemFontFace& face) {
    if (!doc_.isOpen()) return;
    std::string fid;
    std::wstring err;
    if (!AddSystemFontToProject(doc_.dir(), doc_.json(), face, fid, err)) {
      toast(err);
      return;
    }
    doc_.markDirty();
    scheduleSave();
    if (onPicked) onPicked(fid);
    toast(tx("폰트 '{0}'이(가) 프로젝트에 추가되었습니다.", {Widen(face.localizedFamily)}));
    invalidate();
  });
}

void MainWindow::toast(const std::wstring& message) {
  toast_ = message;
  SetTimer(hwnd_, kToastTimer, 2200, nullptr);
  invalidate();
}

// ---------------------------------------------------------------------------------------------------
// Window plumbing

LRESULT CALLBACK MainWindow::WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
  MainWindow* self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(h, GWLP_USERDATA));
  if (msg == WM_NCCREATE) {
    self = static_cast<MainWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
    self->hwnd_ = h;
    SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  }
  return self ? self->handle(msg, wp, lp) : DefWindowProcW(h, msg, wp, lp);
}

void MainWindow::layout() {
  RECT rc;
  GetClientRect(hwnd_, &rc);
  width_ = px2dip(rc.right - rc.left);
  height_ = px2dip(rc.bottom - rc.top);
  const float bw = theme::captionButtonWidth, hh = theme::headerHeight;
  capClose_ = {width_ - bw, 0, bw, hh};
  capMax_ = {width_ - bw * 2, 0, bw, hh};
  capMin_ = {width_ - bw * 3, 0, bw, hh};

  // Measure header clusters and progressively compress to icons so labels NEVER overlap at any width.
  TextStyle ts{13.5f, DWRITE_FONT_WEIGHT_MEDIUM};
  float fullTabsW = 0.0f;
  std::vector<float> fullTabWidths;
  for (const char* l : kTabLabels) {
    fullTabWidths.push_back(gfx_.measure(tx(l), ts) + 26.0f);
    fullTabsW += fullTabWidths.back();
  }
  const float iconTabW = 40.0f;
  const float iconTabsW = 4.0f * iconTabW + 3.0f * 4.0f;

  const float fullBrandRight = 214.0f;
  const float compactBrandRight = 52.0f;
  const float fullExportW = gfx_.measure(tx("게임 내보내기"), {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 48.0f;
  const float iconExportW = 38.0f;
  const float fullSaveW = gfx_.measure(tx("저장 실패"), {13.0f, DWRITE_FONT_WEIGHT_MEDIUM}) + 38.0f;
  const float iconSaveW = 32.0f;
  std::wstring accLabel = account_.loggedIn
                              ? (Widen(account_.nickname.empty() ? account_.username : account_.nickname) + L" · " +
                                 (account_.planCode == "creator" ? L"Creator" : account_.planCode == "pro" ? L"Pro" : L"Free"))
                              : tx("로그인");
  const float fullAccountW = std::clamp(gfx_.measure(accLabel, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 38.0f, 76.0f, 172.0f);
  const float iconAccountW = 34.0f;

  hdrCompactBrand_ = false;
  hdrIconSave_ = false;
  hdrIconCollab_ = false;
  showCollab_ = account_.hasPaidLicense() ||
                (account_.loggedIn && (account_.canHostCloud() || hasActiveCloudLink_ || hasCloudProjects_));
  const float fullCollabW = gfx_.measure(tx("실시간 협업"), {13.0f, DWRITE_FONT_WEIGHT_MEDIUM}) + 44.0f;
  const float iconCollabW = 34.0f;
  // Team button: avatars of teammates online in this cloud project (any plan; invitees included)
  showTeam_ = doc_.isOpen() && hasActiveCloudLink_ && collabWs_.isConnected();
  const size_t avatarN = std::min<size_t>(remotePeers_.size(), 3);
  const float teamW = avatarN == 0 ? 34.0f : 20.0f + 24.0f + 15.0f * static_cast<float>(avatarN - 1) + (remotePeers_.size() > 3 ? 22.0f : 0.0f);
  hdrIconExport_ = false;
  hdrIconTabs_ = false;

  // notifButton_(34) + 8, plus the realtime-collab button (+ 8) when the license allows it
  auto extraCollabW = [&](bool iCollab) {
    return 42.0f + (showCollab_ ? (iCollab ? iconCollabW : fullCollabW) + 8.0f : 0.0f) + (showTeam_ ? teamW + 8.0f : 0.0f);
  };
  const float minPickerCluster = (renaming_ ? 220.0f : 104.0f) + (doc_.isOpen() && !renaming_ ? 92.0f : 32.0f);
  auto fits = [&](bool cBrand, bool iSave, bool iExport, bool iTabs, bool iCollab) {
    float leftW = (cBrand ? compactBrandRight : fullBrandRight) + 10.0f + minPickerCluster;
    float aw = iExport ? iconAccountW : fullAccountW;
    float rightW = doc_.isOpen()
                       ? (12.0f + (iExport ? iconExportW : fullExportW) + 8.0f + 34.0f + 8.0f + aw + extraCollabW(iCollab) + 8.0f + (iSave ? iconSaveW : fullSaveW))
                       : (12.0f + aw + extraCollabW(iCollab));
    float tabsW = iTabs ? iconTabsW : fullTabsW;
    return leftW + 14.0f + tabsW + 14.0f + rightW <= capMin_.x;
  };

  if (!fits(false, false, false, false, false)) hdrIconSave_ = true;
  if (!fits(false, hdrIconSave_, false, false, false)) hdrIconCollab_ = true;
  if (!fits(false, hdrIconSave_, false, false, hdrIconCollab_)) hdrCompactBrand_ = true;
  if (!fits(hdrCompactBrand_, hdrIconSave_, false, false, hdrIconCollab_)) hdrIconExport_ = true;
  if (!fits(hdrCompactBrand_, hdrIconSave_, hdrIconExport_, false, hdrIconCollab_)) hdrIconTabs_ = true;

  // Right cluster anchored to caption buttons
  float ew = hdrIconExport_ ? iconExportW : fullExportW;
  float aw = hdrIconExport_ ? iconAccountW : fullAccountW;
  exportButton_ = {capMin_.x - 12.0f - ew, (hh - 34.0f) / 2.0f, ew, 34.0f};
  settingsButton_ = {exportButton_.x - 8.0f - 34.0f, (hh - 34.0f) / 2.0f, 34.0f, 34.0f};
  accountButton_ = doc_.isOpen() ? RectF{settingsButton_.x - 8.0f - aw, (hh - 34.0f) / 2.0f, aw, 34.0f}
                                 : RectF{capMin_.x - 12.0f - aw, (hh - 34.0f) / 2.0f, aw, 34.0f};
  notifButton_ = {accountButton_.x - 8.0f - 34.0f, (hh - 34.0f) / 2.0f, 34.0f, 34.0f};
  const float cw = hdrIconCollab_ ? iconCollabW : fullCollabW;
  collabButton_ = showCollab_ ? RectF{notifButton_.x - 8.0f - cw, (hh - 34.0f) / 2.0f, cw, 34.0f}
                              : RectF{notifButton_.x, (hh - 34.0f) / 2.0f, 0.0f, 0.0f};  // hidden: zero-size, never hit
  const float teamAnchor = showCollab_ ? collabButton_.x : notifButton_.x;
  teamButton_ = showTeam_ ? RectF{teamAnchor - 8.0f - teamW, (hh - 34.0f) / 2.0f, teamW, 34.0f}
                          : RectF{teamAnchor, (hh - 34.0f) / 2.0f, 0.0f, 0.0f};
  std::wstring saveLabel = saveFailed_ ? tx("저장 실패") : doc_.dirty() ? tx("저장") : tx("저장됨");
  float sw = hdrIconSave_ ? iconSaveW : (gfx_.measure(saveLabel, {13.0f, DWRITE_FONT_WEIGHT_MEDIUM}) + 38.0f);
  saveButton_ = {teamButton_.x - 8.0f - sw, (hh - 30.0f) / 2.0f, sw, 30.0f};
  float rightBound = doc_.isOpen() ? (saveButton_.x - 12.0f) : (teamButton_.x - 12.0f);

  // Left cluster (brand + project picker + rename + delete + new)
  float pickerX = (hdrCompactBrand_ ? compactBrandRight : fullBrandRight) + 10.0f;
  float tabsTotal = hdrIconTabs_ ? iconTabsW : fullTabsW;
  float buttonsAfterPicker = (doc_.isOpen() && !renaming_) ? 92.0f : 32.0f;
  float maxPickerRoom = std::max(72.0f, rightBound - tabsTotal - 24.0f - pickerX - buttonsAfterPicker);
  std::wstring name = current_ >= 0 ? projects_[static_cast<size_t>(current_)].name : tx("프로젝트 없음");
  float pw = std::clamp(gfx_.measure(name, ts) + 42.0f, std::min(96.0f, maxPickerRoom), std::min(220.0f, maxPickerRoom));
  if (renaming_) pw = std::min(220.0f, maxPickerRoom);
  projectPicker_ = {pickerX, (hh - 30.0f) / 2.0f, pw, 30.0f};
  if (doc_.isOpen() && !renaming_) {
    renameButton_ = {projectPicker_.right() + 4.0f, projectPicker_.y, 28.0f, 30.0f};
    deleteButton_ = {renameButton_.right() + 2.0f, projectPicker_.y, 28.0f, 30.0f};
    newButton_ = {deleteButton_.right() + 2.0f, projectPicker_.y, 28.0f, 30.0f};
  } else {
    renameButton_ = {};
    deleteButton_ = {};
    newButton_ = {projectPicker_.right() + 4.0f, projectPicker_.y, 28.0f, 30.0f};
  }
  float leftBound = newButton_.right() + 12.0f;

  // Tabs: centered in window when room allows, else centered strictly inside [leftBound, rightBound].
  float idealX = (width_ - tabsTotal) / 2.0f;
  float tx0 = std::clamp(idealX, leftBound, std::max(leftBound, rightBound - tabsTotal));
  tabRects_.clear();
  if (hdrIconTabs_) {
    for (int i = 0; i < 4; ++i) {
      tabRects_.push_back({tx0, 0.0f, iconTabW, hh});
      tx0 += iconTabW + 4.0f;
    }
  } else {
    for (float w : fullTabWidths) {
      tabRects_.push_back({tx0, 0.0f, w, hh});
      tx0 += w;
    }
  }

  sidebar_ = {0, hh, kSidebarW, height_ - hh};
  // Chapter list takes what it needs, between 120px and 42% of the sidebar (like the Electron panel).
  float chapterH = std::clamp(42 + chapters_.contentHeight(), 120.0f, sidebar_.h * 0.42f);
  chapterHead_ = {0, hh, kSidebarW - 1, 42};
  chapterList_ = {0, hh + 42, kSidebarW - 1, chapterH - 42};
  paletteList_ = {0, hh + chapterH + kPaletteHeadH, kSidebarW - 1, sidebar_.h - chapterH - kPaletteHeadH};
  float maxDock = std::max(320.0f, std::min(width_ * 0.56f, width_ - kSidebarW - 260.0f));
  float dockW = std::clamp(rightDockW_, 320.0f, maxDock);
  float dockH = std::max(240.0f, height_ - hh);
  float stH = std::clamp(stageH_, 180.0f, std::max(180.0f, dockH - 180.0f));
  stageRect_ = {width_ - dockW, hh, dockW, stH};
  inspectorRect_ = {width_ - dockW, hh + stH, dockW, height_ - hh - stH};
  dockSplitRect_ = {width_ - dockW - 3.0f, hh, 6.0f, height_ - hh};
  stageSplitRect_ = {width_ - dockW, hh + stH - 3.0f, dockW, 6.0f};
  graph_.setBounds({kSidebarW, hh + kToolbarH, std::max(200.0f, width_ - kSidebarW - dockW), height_ - hh - kToolbarH});
}

MainWindow::Caption MainWindow::captionAt(float x, float y) const {
  if (capClose_.contains(x, y)) return Caption::Close;
  if (capMax_.contains(x, y)) return Caption::Max;
  if (capMin_.contains(x, y)) return Caption::Min;
  return Caption::None;
}

LRESULT MainWindow::hitTest(POINT screen) {
  POINT pt = screen;
  ScreenToClient(hwnd_, &pt);
  float x = px2dip(pt.x), y = px2dip(pt.y);
  layout();
  if (!IsZoomed(hwnd_)) {
    const float b = theme::resizeBorder;
    bool top = y < b, bottom = y >= height_ - b, left = x < b, right = x >= width_ - b;
    if (top && left) return HTTOPLEFT;
    if (top && right) return HTTOPRIGHT;
    if (bottom && left) return HTBOTTOMLEFT;
    if (bottom && right) return HTBOTTOMRIGHT;
    if (top) return HTTOP;
    if (bottom) return HTBOTTOM;
    if (left) return HTLEFT;
    if (right) return HTRIGHT;
  }
  if (y < theme::headerHeight) {
    if (tab_ == Tab::Graph && stage_.overlayContains(x, y)) return HTCLIENT;
    switch (captionAt(x, y)) {
      case Caption::Close: return HTCLOSE;
      case Caption::Max: return HTMAXBUTTON;  // lets Windows 11 show snap layouts on hover
      case Caption::Min: return HTMINBUTTON;
      default: break;
    }
    for (const RectF& r : tabRects_)
      if (r.contains(x, y)) return HTCLIENT;
    if (projectPicker_.contains(x, y) || renameButton_.contains(x, y) || deleteButton_.contains(x, y) || newButton_.contains(x, y) ||
        saveButton_.contains(x, y) || collabButton_.contains(x, y) || teamButton_.contains(x, y) || notifButton_.contains(x, y) || accountButton_.contains(x, y) ||
        exportButton_.contains(x, y) || settingsButton_.contains(x, y) || popup_.contains(x, y) || modal())
      return HTCLIENT;
    return HTCAPTION;
  }
  return HTCLIENT;
}

void MainWindow::addButton(const RectF& r, std::function<void()> act, bool enabled) { buttons_.push_back({r, std::move(act), enabled}); }

const MainWindow::Button* MainWindow::buttonAt(float x, float y) const {
  for (auto it = buttons_.rbegin(); it != buttons_.rend(); ++it)
    if (it->rect.contains(x, y)) return &*it;
  return nullptr;
}

const MainWindow::PaletteHit* MainWindow::paletteAt(float x, float y) const {
  if (!paletteList_.contains(x, y)) return nullptr;
  for (const PaletteHit& p : paletteHits_)
    if (p.rect.contains(x, y)) return &p;
  return nullptr;
}

void MainWindow::updateCursor(float x, float y) {
  LPCWSTR cur = IDC_ARROW;
  if (draggingDockSplit_) cur = IDC_SIZEWE;
  else if (draggingStageSplit_) cur = IDC_SIZENS;
  else if (paletteDragging_) cur = IDC_SIZEALL;
  else if (graph_.capturing()) cur = graph_.cursor();
  else if (popup_.contains(x, y)) cur = IDC_HAND;
  else if (ModalDialog* m = modal()) cur = m->overText(x, y) ? IDC_IBEAM : m->overClickable(x, y) ? IDC_HAND : IDC_ARROW;
  else if (stage_.expanded()) cur = IDC_ARROW;
  else if (tab_ == Tab::Graph && doc_.isOpen() && dockSplitRect_.contains(x, y)) cur = IDC_SIZEWE;
  else if (tab_ == Tab::Graph && doc_.isOpen() && stageSplitRect_.contains(x, y)) cur = IDC_SIZENS;
  else if (tab_ == Tab::Graph && inspector_.overlayContains(x, y)) cur = IDC_HAND;
  else if (tab_ == Tab::Graph && stage_.overlayContains(x, y)) cur = IDC_HAND;
  else if (const Button* b = buttonAt(x, y)) cur = b->enabled ? IDC_HAND : IDC_ARROW;
  else if (tab_ == Tab::Graph && doc_.isOpen() && chapters_.contains(x, y)) cur = chapters_.overText(x, y) ? IDC_IBEAM : chapters_.overClickable(x, y) ? IDC_HAND : IDC_ARROW;
  else if (tab_ == Tab::Graph && doc_.isOpen() && stage_.contains(x, y)) cur = IDC_HAND;
  else if (tab_ == Tab::Graph && inspector_.contains(x, y)) cur = inspector_.overText(x, y) ? IDC_IBEAM : inspector_.overClickable(x, y) ? IDC_HAND : IDC_ARROW;
  else if (tab_ == Tab::Graph && paletteAt(x, y)) cur = IDC_HAND;
  else if (tab_ == Tab::Graph && doc_.isOpen() && graph_.bounds().contains(x, y)) cur = graph_.hoverCursor(x, y);
  else if (tab_ == Tab::Assets) cur = assets_.overText(x, y) ? IDC_IBEAM : assets_.overClickable(x, y) ? IDC_HAND : IDC_ARROW;
  else if (tab_ == Tab::Settings) cur = vars_.overText(x, y) ? IDC_IBEAM : vars_.overClickable(x, y) ? IDC_HAND : IDC_ARROW;
  else if (tab_ == Tab::Gui && doc_.isOpen()) cur = gui_.cursor(x, y);
  SetCursor(LoadCursor(nullptr, cur));
}

void MainWindow::mouseDown(float x, float y, bool left, WPARAM keys, bool dblclk) {
  if (left && promptMouseDown(x, y)) return;  // corner requests sit above everything
  // The tag list belongs to the text being edited: picking from it keeps the editor focused.
  if (left && tab_ == Tab::Graph && inspector_.overlayContains(x, y)) {
    inspector_.overlayClick(x, y);
    invalidate();
    return;
  }
  SetFocus(hwnd_);  // ends text editing (the editor closes itself once focus has moved)
  if (popup_.isOpen()) {
    popup_.mouseDown(x, y);  // a pick, or a click outside that only closes it
    invalidate();
    return;
  }
  if (ModalDialog* m = modal()) {
    if (left) m->mouseDown(x, y);
    if (m->capturing()) SetCapture(hwnd_);
    invalidate();
    return;
  }
  if (stage_.expanded()) {
    if (left) stage_.mouseDown(x, y);
    if (stage_.capturing()) SetCapture(hwnd_);
    invalidate();
    return;
  }
  if (left && tab_ == Tab::Graph && stage_.overlayOpen()) {
    if (stage_.overlayMouseDown(x, y)) {
      if (stage_.capturing()) SetCapture(hwnd_);
      invalidate();
      return;
    }
  }
  if (left)
    if (const Button* b = buttonAt(x, y)) {
      if (b->enabled) b->act();
      invalidate();
      return;
    }
  if (tab_ == Tab::Assets && doc_.isOpen()) {
    if (left) assets_.mouseDown(x, y);
    if (assets_.capturing()) SetCapture(hwnd_);
    invalidate();
    return;
  }
  if (tab_ == Tab::Gui && doc_.isOpen()) {
    if (left) gui_.mouseDown(x, y, GetKeyState(VK_CONTROL) < 0, GetKeyState(VK_SHIFT) < 0);
    if (gui_.capturing()) SetCapture(hwnd_);
    invalidate();
    return;
  }
  if (tab_ == Tab::Settings && doc_.isOpen()) {
    if (left) vars_.mouseDown(x, y);
    if (vars_.capturing()) SetCapture(hwnd_);
    invalidate();
    return;
  }
  if (tab_ == Tab::Graph && doc_.isOpen()) {
    if (left && doctor_.contains(x, y)) {
      doctor_.mouseDown(x, y);
      invalidate();
      return;
    }
    if (left && dockSplitRect_.contains(x, y)) {
      draggingDockSplit_ = true;
      SetCapture(hwnd_);
      return;
    }
    if (left && stageSplitRect_.contains(x, y)) {
      draggingStageSplit_ = true;
      SetCapture(hwnd_);
      return;
    }
    if (left && stage_.contains(x, y)) {
      stage_.mouseDown(x, y);
      if (stage_.capturing()) SetCapture(hwnd_);
      invalidate();
      return;
    }
    if (left && inspector_.contains(x, y)) {
      inspector_.mouseDown(x, y);
      if (inspector_.capturing()) SetCapture(hwnd_);
      invalidate();
      return;
    }
    if (chapters_.contains(x, y)) {
      if (left) chapters_.mouseDown(x, y, dblclk);
      invalidate();
      return;
    }
    if (left)
      if (const PaletteHit* p = paletteAt(x, y)) {
        if (dblclk) {
          graph_.addNode(p->type);
        } else {
          paletteDown_ = p->type;
          paletteLabel_ = p->label;
          paletteDownX_ = x;
          paletteDownY_ = y;
          SetCapture(hwnd_);
        }
        invalidate();
        return;
      }
    graph_.mouseDown(x, y, left ? 0 : 1, (keys & MK_SHIFT) != 0, (keys & MK_CONTROL) != 0);
    if (graph_.capturing()) SetCapture(hwnd_);
    updateCursor(x, y);
  }
  invalidate();
}

LRESULT MainWindow::handle(UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_NCCALCSIZE:
      if (wp) {
        // The whole window is client area; when maximized Windows overhangs the screen by the frame,
        // so pull the edges back in to keep the header visible.
        if (IsZoomed(hwnd_)) {
          auto* p = reinterpret_cast<NCCALCSIZE_PARAMS*>(lp);
          UINT dpi = GetDpiForWindow(hwnd_);
          int f = GetSystemMetricsForDpi(SM_CXFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
          p->rgrc[0].left += f;
          p->rgrc[0].right -= f;
          p->rgrc[0].top += f;
          p->rgrc[0].bottom -= f;
        }
        return 0;
      }
      break;
    case WM_NCHITTEST: return hitTest({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});

    // Caption buttons live in the non-client hit-test codes; draw their hover/press states ourselves.
    case WM_NCMOUSEMOVE: {
      Caption c = wp == HTCLOSE ? Caption::Close : wp == HTMAXBUTTON ? Caption::Max : wp == HTMINBUTTON ? Caption::Min : Caption::None;
      if (c != hoverCaption_ || mouseX_ >= 0) {
        hoverCaption_ = c;
        mouseX_ = mouseY_ = -1;
        invalidate();
      }
      if (!trackingNc_) {
        TRACKMOUSEEVENT t{sizeof t, TME_LEAVE | TME_NONCLIENT, hwnd_, 0};
        trackingNc_ = TrackMouseEvent(&t);
      }
      break;
    }
    case WM_NCMOUSELEAVE:
      trackingNc_ = false;
      if (hoverCaption_ != Caption::None || pressedCaption_ != Caption::None) {
        hoverCaption_ = pressedCaption_ = Caption::None;
        invalidate();
      }
      break;
    case WM_NCLBUTTONDOWN:
      popup_.close();
      if (wp == HTCLOSE || wp == HTMAXBUTTON || wp == HTMINBUTTON) {
        pressedCaption_ = hoverCaption_;
        invalidate();
        return 0;
      }
      break;
    case WM_NCLBUTTONUP:
      if (wp == HTCLOSE || wp == HTMAXBUTTON || wp == HTMINBUTTON) {
        Caption c = pressedCaption_;
        pressedCaption_ = Caption::None;
        invalidate();
        if (c == Caption::Close && wp == HTCLOSE) PostMessageW(hwnd_, WM_CLOSE, 0, 0);
        else if (c == Caption::Max && wp == HTMAXBUTTON) ShowWindow(hwnd_, IsZoomed(hwnd_) ? SW_RESTORE : SW_MAXIMIZE);
        else if (c == Caption::Min && wp == HTMINBUTTON) ShowWindow(hwnd_, SW_MINIMIZE);
        return 0;
      }
      break;

    case WM_MOUSEMOVE: {
      float x = px2dip(GET_X_LPARAM(lp)), y = px2dip(GET_Y_LPARAM(lp));
      mouseX_ = x;
      mouseY_ = y;
      hoverCaption_ = Caption::None;
      if (!trackingClient_) {
        TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, hwnd_, 0};
        trackingClient_ = TrackMouseEvent(&t);
      }
      if (draggingDockSplit_) {
        float maxDock = std::max(320.0f, std::min(width_ * 0.56f, width_ - kSidebarW - 260.0f));
        rightDockW_ = std::clamp(width_ - x, 320.0f, maxDock);
        updateCursor(x, y);
        invalidate();
        return 0;
      }
      if (draggingStageSplit_) {
        stageH_ = std::clamp(y - theme::headerHeight, 180.0f, std::max(180.0f, height_ - theme::headerHeight - 180.0f));
        updateCursor(x, y);
        invalidate();
        return 0;
      }
      if (!paletteDown_.empty() && !paletteDragging_ && std::hypot(x - paletteDownX_, y - paletteDownY_) > 4) paletteDragging_ = true;
      if (ModalDialog* m = modal()) m->mouseMove(x, y);
      else if (stage_.expanded()) stage_.mouseMove(x, y);
      else if (tab_ == Tab::Assets) assets_.mouseMove(x, y);
      if (tab_ == Tab::Settings) vars_.mouseMove(x, y);
      if (tab_ == Tab::Gui && !modal() && doc_.isOpen()) gui_.mouseMove(x, y, GetKeyState(VK_SHIFT) < 0);
      if (tab_ == Tab::Graph && !stage_.expanded()) {
        chapters_.mouseMove(x, y);
        inspector_.overlayMouseMove(x, y);
        if (stage_.capturing()) stage_.mouseMove(x, y);
        else if (inspector_.capturing()) inspector_.mouseMove(x, y);
        else {
          stage_.mouseMove(x, y);
          if (paletteDown_.empty()) graph_.mouseMove(x, y);
        }
      }
      updateCursor(x, y);
      invalidate();  // hover states
      return 0;
    }
    case WM_MOUSELEAVE:
      trackingClient_ = false;
      if (GetCapture() != hwnd_) mouseX_ = mouseY_ = -1;
      invalidate();
      return 0;
    case WM_LBUTTONDOWN:
    case WM_MBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
      mouseDown(px2dip(GET_X_LPARAM(lp)), px2dip(GET_Y_LPARAM(lp)), msg != WM_MBUTTONDOWN, wp, msg == WM_LBUTTONDBLCLK);
      return 0;
    case WM_RBUTTONDOWN: {
      float x = px2dip(GET_X_LPARAM(lp)), y = px2dip(GET_Y_LPARAM(lp));
      popup_.close();
      if (!modal() && !stage_.expanded() && tab_ == Tab::Graph && doc_.isOpen()) {
        if (chapters_.rightClick(x, y) || graph_.rightClick(x, y, hwnd_, popup_)) invalidate();
      }
      return 0;
    }
    case WM_LBUTTONUP:
    case WM_MBUTTONUP: {
      float x = px2dip(GET_X_LPARAM(lp)), y = px2dip(GET_Y_LPARAM(lp));
      if (draggingDockSplit_ || draggingStageSplit_) {
        draggingDockSplit_ = false;
        draggingStageSplit_ = false;
        saveUiPrefs();
      } else if (!paletteDown_.empty()) {
        // Dropping a palette item on the canvas adds it there (no auto-link, like the Electron drop).
        if (paletteDragging_ && graph_.bounds().contains(x, y)) {
          D2D1_POINT_2F at = D2D1::Point2F(graph_.worldX(x), graph_.worldY(y));
          graph_.addNode(paletteDown_, &at, false);
        }
        paletteDown_.clear();
        paletteDragging_ = false;
      } else if (modal() && modal()->capturing()) {
        modal()->mouseUp(x, y);
      } else if (stage_.capturing()) {
        stage_.mouseUp(x, y);
      } else if (inspector_.capturing()) {
        inspector_.mouseUp(x, y);
      } else if (assets_.capturing()) {
        assets_.mouseUp(x, y);
      } else if (vars_.capturing()) {
        vars_.mouseUp(x, y);
      } else if (gui_.capturing()) {
        gui_.mouseUp(x, y);
      } else if (tab_ == Tab::Graph && graph_.capturing()) {
        graph_.mouseUp(x, y, msg == WM_LBUTTONUP ? 0 : 1);
      }
      if (GetCapture() == hwnd_) ReleaseCapture();
      updateCursor(x, y);
      invalidate();
      return 0;
    }
    case WM_CAPTURECHANGED:
      // Capture taken away mid-drag (Alt+Tab, a system dialog): end the gesture where it is.
      if (reinterpret_cast<HWND>(lp) != hwnd_) {
        draggingDockSplit_ = false;
        draggingStageSplit_ = false;
        if (graph_.capturing()) graph_.mouseUp(mouseX_, mouseY_, 0);
        if (stage_.capturing()) stage_.mouseUp(mouseX_, mouseY_);
        if (inspector_.capturing()) inspector_.mouseUp(mouseX_, mouseY_);
        if (gui_.capturing()) gui_.mouseUp(mouseX_, mouseY_);
        if (assets_.capturing()) assets_.mouseUp(mouseX_, mouseY_);
        if (vars_.capturing()) vars_.mouseUp(mouseX_, mouseY_);
        if (modal() && modal()->capturing()) modal()->mouseUp(mouseX_, mouseY_);
        paletteDown_.clear();
        paletteDragging_ = false;
        invalidate();
      }
      return 0;
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL: {
      POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      ScreenToClient(hwnd_, &pt);
      float x = px2dip(pt.x), y = px2dip(pt.y);
      // Chromium reports 100px of deltaY per notch; xyflow's zoom step is built on that.
      float delta = GET_WHEEL_DELTA_WPARAM(wp) * (100.0f / WHEEL_DELTA);
      bool vertical = msg == WM_MOUSEWHEEL;
      if (popup_.isOpen()) {
        if (vertical) popup_.wheel(x, y, delta);
        invalidate();
        return 0;
      }
      if (ModalDialog* m = modal()) {
        if (vertical) m->wheel(x, y, delta);
        invalidate();
        return 0;
      }
      if (tab_ == Tab::Assets) {
        if (vertical && assets_.wheel(x, y, delta)) invalidate();
        return 0;
      }
      if (tab_ == Tab::Settings) {
        if (vertical && vars_.wheel(x, y, delta)) invalidate();
        return 0;
      }
      if (tab_ == Tab::Gui) {
        if (doc_.isOpen() && gui_.wheel(x, y, delta, !vertical)) invalidate();
        return 0;
      }
      if (tab_ != Tab::Graph) return 0;
      if (stage_.expanded()) {
        if (vertical && stage_.wheel(x, y, delta)) invalidate();
        return 0;
      }
      if (vertical && inspector_.overlayWheel(x, y, delta)) return 0;
      if (vertical && stage_.overlayContains(x, y)) {
        stage_.wheel(x, y, delta);
        invalidate();
        return 0;
      }
      if (vertical && doctor_.wheel(x, y, delta)) {
      } else if (vertical && chapters_.wheel(x, y, delta)) {
      } else if (vertical && paletteList_.contains(x, y)) paletteScroll_ = std::max(0.0f, paletteScroll_ - delta * 0.8f);
      else if (stage_.contains(x, y)) {
        if (vertical) stage_.wheel(x, y, delta);
      } else if (inspector_.contains(x, y)) {
        if (vertical) inspector_.wheel(x, y, delta);
      } else {
        graph_.wheel(x, y, delta, !vertical);
      }
      invalidate();
      return 0;
    }
    case WM_KEYDOWN: {
      bool ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0;
      if (popup_.key(static_cast<UINT>(wp))) {
        invalidate();
        return 0;
      }
      if (ctrl && wp == 'S') {
        saveNow();
        return 0;
      }
      if (ctrl && wp == 'F' && doc_.isOpen() && !modal() && !stage_.expanded()) {
        editor_.end();
        popup_.close();
        searchDlg_.open();
        invalidate();
        return 0;
      }
      if (ModalDialog* m = modal()) {
        m->key(static_cast<UINT>(wp));
        invalidate();
        return 0;
      }
      if (stage_.key(static_cast<UINT>(wp))) {
        invalidate();
        return 0;
      }
      if (tab_ == Tab::Graph && graph_.key(static_cast<UINT>(wp), ctrl, shift)) invalidate();
      if (tab_ == Tab::Gui && doc_.isOpen() && gui_.key(static_cast<UINT>(wp), ctrl, shift)) invalidate();
      return 0;
    }
    case WM_KEYUP:
      if (tab_ == Tab::Gui && doc_.isOpen() && gui_.keyUp(static_cast<UINT>(wp))) invalidate();
      return 0;
    case WM_COMMAND:
      if (editor_.command(wp, lp)) return 0;
      break;
    case WM_CTLCOLOREDIT: return editor_.ctlColor(reinterpret_cast<HDC>(wp), reinterpret_cast<HWND>(lp));
    case kTaskDoneMessage:
      FinishBackgroundTask(lp);
      invalidate();
      return 0;
    case kCollabEventMessage:
      handleCollabWsEvents();
      return 0;
    case TextEditor::kEndMessage:
      if (editor_.endMessage(wp)) invalidate();
      return 0;
    case WM_SETCURSOR:
      if (LOWORD(lp) == HTCLIENT && reinterpret_cast<HWND>(wp) == hwnd_) return TRUE;  // WM_MOUSEMOVE picks the cursor
      break;
    case WM_TIMER:
      if (wp == kSaveTimer) {
        if (doc_.dirty()) saveNow();
        else KillTimer(hwnd_, kSaveTimer);
      } else if (wp == kCollabTimer) {
        collabTick();
      } else if (wp == kSpinTimer || wp == kAnimTimer) {
        invalidate();
      } else if (wp == kToastTimer) {
        KillTimer(hwnd_, kToastTimer);
        toast_.clear();
        invalidate();
      }
      return 0;

    case WM_SIZE:
      gfx_.resize(LOWORD(lp), HIWORD(lp));
      invalidate();
      return 0;
    case WM_DPICHANGED: {
      editor_.end();
      gfx_.setDpi(static_cast<float>(HIWORD(wp)));
      auto* r = reinterpret_cast<RECT*>(lp);
      SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
      return 0;
    }
    case WM_GETMINMAXINFO: {
      auto* mm = reinterpret_cast<MINMAXINFO*>(lp);
      UINT dpi = hwnd_ ? GetDpiForWindow(hwnd_) : 96;
      mm->ptMinTrackSize = {MulDiv(1040, dpi, 96), MulDiv(600, dpi, 96)};
      return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
      PAINTSTRUCT ps;
      BeginPaint(hwnd_, &ps);
      paint();
      EndPaint(hwnd_, &ps);
      return 0;
    }
    case WM_CLOSE:
      if (ModalDialog* m = modal(); m && m->busy()) {
        toast(tx("진행 중인 작업이 끝난 뒤에 닫아주세요."));
        return 0;
      }
      editor_.end();
      saveUiPrefs();
      if (doc_.isOpen() && doc_.dirty()) saveNow();  // never lose the last edits on exit
      DestroyWindow(hwnd_);
      return 0;
    case WM_DESTROY:
      collabWs_.stop();
      stage_.stopMedia();
      assets_.stopMedia();
      audio_.shutdown();
      DrainBackgroundTasks(hwnd_);
      gfx_.shutdown();
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(hwnd_, msg, wp, lp);
}

// ---------------------------------------------------------------------------------------------------
// Painting

void MainWindow::paint() {
  layout();
  if (!gfx_.beginDraw()) return;
  buttons_.clear();
  hoverTip_.clear();
  gfx_.clear(theme::paper);
  stage_.setShareState(hasActiveCloudLink_ && collabWs_.serverSupportsSignals() && !remotePeers_.empty() && spectateHostId_ == 0, playHosting_,
                       static_cast<int>(playViewers_.size()));
  if (tab_ == Tab::Graph && doc_.isOpen()) {
    paintGraphTab();
  } else if (tab_ == Tab::Assets && doc_.isOpen()) {
    assets_.paint({0, theme::headerHeight, width_, height_ - theme::headerHeight}, mouseX_, mouseY_);
  } else if (tab_ == Tab::Gui && doc_.isOpen()) {
    gui_.paint({0, theme::headerHeight, width_, height_ - theme::headerHeight}, mouseX_, mouseY_);
  } else if (tab_ == Tab::Settings && doc_.isOpen()) {
    vars_.paint({0, theme::headerHeight, width_, height_ - theme::headerHeight}, mouseX_, mouseY_);
  } else {
    // No tab editor exists without a project, but a dialog's field (login, new project) does: keep it.
    if (!modal()) editor_.end();
    paintPlaceholder();
  }
  paintHeader();
  if (tab_ == Tab::Graph && doc_.isOpen()) {
    inspector_.paintOverlay(width_, height_);
    if (!stage_.expanded()) stage_.paintOverlay(width_, height_, mouseX_, mouseY_);
  }
  if (stage_.expanded() && doc_.isOpen()) stage_.paintTheater(width_, height_, mouseX_, mouseY_);
  ModalDialog* m = modal();
  if (m) m->paint(width_, height_, mouseX_, mouseY_);
  // spinners of a running SDK job animate while it works
  if (m && m->busy()) SetTimer(hwnd_, kSpinTimer, 40, nullptr);
  else KillTimer(hwnd_, kSpinTimer);
  bool needAnim = doc_.isOpen() &&
                  ((ProjectHasAnimations(doc_.json()) && (tab_ == Tab::Graph || tab_ == Tab::Assets || tab_ == Tab::Gui)) ||
                   audio_.needsUiTick() || (tab_ == Tab::Assets && assets_.needsUiTick()) ||
                   ((tab_ == Tab::Graph || stage_.expanded()) && stage_.needsUiTick()));
  // Teammates' cursors glide along their curves between presence samples: repaint at display rate meanwhile.
  bool cursorAnim = doc_.isOpen() && ((tab_ == Tab::Graph && graph_.cursorsAnimating()) || (tab_ == Tab::Gui && gui_.cursorsAnimating()));
  if (cursorAnim) SetTimer(hwnd_, kAnimTimer, 15, nullptr);
  else if (needAnim) SetTimer(hwnd_, kAnimTimer, 33, nullptr);
  else KillTimer(hwnd_, kAnimTimer);
  popup_.paint(gfx_, width_, height_, mouseX_, mouseY_);
  if (paletteDragging_) {
    // The node being dragged in from the palette follows the pointer.
    TextStyle st{13.0f, DWRITE_FONT_WEIGHT_MEDIUM};
    float w = gfx_.measure(paletteLabel_, st) + 44;
    RectF r{mouseX_ + 12, mouseY_ + 10, w, 32};
    gfx_.fillRound(r, 8, theme::paper4);
    gfx_.strokeRound(r, 8, theme::accent);
    DrawGlyph(gfx_, TypeGlyph(paletteDown_), r.x + 16, r.y + 16, 14, theme::accent);
    gfx_.text(paletteLabel_, {r.x + 30, r.y, w - 36, 32}, st, theme::ink);
  }
  paintTooltip();
  paintToast();
  paintPrompts();
  if (!gfx_.endDraw()) invalidate();  // device lost: draw again on a new target
  if (renaming_ && editor_.active() && editor_.key() == "hdr:name") editor_.place({projectPicker_.x, projectPicker_.y, 220, projectPicker_.h}, projectPicker_);
  if (ModalDialog* md = modal()) md->syncEditor();
  else if (stage_.expanded()) stage_.syncEditor();
  else if (tab_ == Tab::Graph) {
    stage_.syncEditor();
    inspector_.syncEditor();
    chapters_.syncEditor();
  }
  else if (tab_ == Tab::Assets) assets_.syncEditor();
  else if (tab_ == Tab::Settings) vars_.syncEditor();
  else if (tab_ == Tab::Gui && doc_.isOpen()) gui_.syncEditor();
}

void MainWindow::paintHeader() {
  Gfx& g = gfx_;
  const float hh = theme::headerHeight;
  g.fillRect({0, 0, width_, hh}, theme::paper2);
  g.line(0, hh - 0.5f, width_, hh - 0.5f, theme::rule);

  // Brand (collapses gracefully to R badge on compact widths)
  RectF mark{14, (hh - 26) / 2, 26, 26};
  g.fillRound(mark, 7, theme::accent);
  g.text(L"R", mark, {14.0f, DWRITE_FONT_WEIGHT_BOLD}, theme::accentInk, TextAlign::Center);
  if (hdrCompactBrand_) {
    if (mark.contains(mouseX_, mouseY_)) setHoverTip(mark, L"RenNode Studio");
    g.line(50.5f, hh / 2 - 10, 50.5f, hh / 2 + 10, theme::rule);
  } else {
    g.text(L"RenNode Studio", {48, 7, 160, 18}, {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    g.text(tx("Ren'Py 8.6 비주얼 제작기"), {48, 24, 160, 16}, {11.5f}, theme::muted);
    g.line(210.5f, hh / 2 - 10, 210.5f, hh / 2 + 10, theme::rule);
  }

  // Project picker, or the name field while renaming
  if (renaming_) {
    g.fillRound(projectPicker_, 7, theme::paper);
    g.strokeRound({projectPicker_.x + 0.5f, projectPicker_.y + 0.5f, projectPicker_.w - 1, projectPicker_.h - 1}, 7, theme::accent);
  } else {
    bool pickerHover = projectPicker_.contains(mouseX_, mouseY_);
    g.fillRound(projectPicker_, 7, pickerHover ? theme::paper3 : theme::paper2);
    g.strokeRound(projectPicker_, 7, theme::rule);
    std::wstring name = current_ >= 0 ? projects_[static_cast<size_t>(current_)].name : tx("프로젝트 없음");
    g.text(name, {projectPicker_.x + 10, projectPicker_.y, std::max(0.0f, projectPicker_.w - 32), projectPicker_.h}, {13.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink);
    DrawGlyph(g, Glyph::ChevronDown, projectPicker_.right() - 14, projectPicker_.y + 15, 13, theme::ink2);
    if (!projects_.empty())
      addButton(projectPicker_, [this] {
        std::vector<PopupItem> items;
        for (size_t i = 0; i < projects_.size(); ++i)
          items.push_back({projects_[i].name, ShortTime(projects_[i].updatedAt), static_cast<int>(i) == current_});
        popup_.open(projectPicker_, items, [this](int i) {
          if (i != current_) openProject(i);
        }, 300);
      });
    if (doc_.isOpen()) {
      bool rh = renameButton_.contains(mouseX_, mouseY_);
      if (rh) {
        g.fillRound(renameButton_, 7, theme::paper3);
        setHoverTip(renameButton_, tx("프로젝트 이름 변경"));
      }
      DrawGlyph(g, Glyph::Pencil, renameButton_.x + 14, renameButton_.y + 15, 14, rh ? theme::ink : theme::ink2);
      addButton(renameButton_, [this] { startRename(); });

      bool dh = deleteButton_.contains(mouseX_, mouseY_);
      if (dh) {
        g.fillRound(deleteButton_, 7, theme::paper3);
        setHoverTip(deleteButton_, tx("프로젝트 삭제"));
      }
      DrawGlyph(g, Glyph::Trash, deleteButton_.x + 14, deleteButton_.y + 15, 14, dh ? theme::rose : theme::ink2);
      addButton(deleteButton_, [this] { deleteCurrentProject(); });
    }
  }
  bool nh = newButton_.contains(mouseX_, mouseY_);
  if (nh) {
    g.fillRound(newButton_, 7, theme::paper3);
    setHoverTip(newButton_, tx("새 프로젝트"));
  }
  DrawGlyph(g, Glyph::Plus, newButton_.x + 14, newButton_.y + 15, 14, nh ? theme::ink : theme::ink2);
  addButton(newButton_, [this] {
    editor_.end();
    newDlg_.show();
  });

  // Tabs: full labels when room allows, crisp icon buttons with hover tooltips on compact widths.
  static const Glyph kTabGlyphs[4] = {Glyph::Boxes, Glyph::Image, Glyph::Layout, Glyph::Database};
  for (size_t i = 0; i < tabRects_.size(); ++i) {
    bool active = static_cast<int>(tab_) == static_cast<int>(i);
    bool hover = tabRects_[i].contains(mouseX_, mouseY_);
    uint32_t color = active ? theme::ink : hover ? theme::ink2 : theme::muted;
    if (hdrIconTabs_) {
      RectF iconBg{tabRects_[i].x + 3, (hh - 32) / 2, tabRects_[i].w - 6, 32};
      if (hover && !active) g.fillRound(iconBg, 7, theme::paper3);
      DrawGlyph(g, kTabGlyphs[i], tabRects_[i].x + tabRects_[i].w / 2, hh / 2, 16, active ? theme::accent : color);
      if (active) g.fillRect({tabRects_[i].x + 8, hh - 2, tabRects_[i].w - 16, 2}, theme::accent);
      if (hover) setHoverTip(tabRects_[i], tx(kTabLabels[i]));
    } else {
      g.text(tx(kTabLabels[i]), tabRects_[i], {13.5f, DWRITE_FONT_WEIGHT_MEDIUM}, color, TextAlign::Center);
      if (active) g.fillRect({tabRects_[i].x + 10, hh - 2, tabRects_[i].w - 20, 2}, theme::accent);
    }
    addButton(tabRects_[i], [this, i] {
      stage_.closeOverlay();
      tab_ = static_cast<Tab>(i);
      sendTabPresence();  // teammates' cursors and edit outlines show only on the screen each person is on
    });
  }

  // Save status, settings, export (each degrades cleanly to icon + tooltip when header is compact).
  if (doc_.isOpen()) {
    bool dirty = doc_.dirty();
    bool hover = saveButton_.contains(mouseX_, mouseY_);
    if (hover) g.fillRound(saveButton_, 7, theme::paper3);
    uint32_t tone = saveFailed_ ? theme::rose : dirty ? theme::accent2 : theme::accent;
    std::wstring sl = saveFailed_ ? tx("저장 실패") : dirty ? tx("저장") : tx("저장됨");
    if (hdrIconSave_) {
      DrawGlyph(g, Glyph::File, saveButton_.x + saveButton_.w / 2, saveButton_.y + saveButton_.h / 2, 15, tone);
      if (hover) setHoverTip(saveButton_, sl);
    } else {
      DrawGlyph(g, Glyph::File, saveButton_.x + 16, saveButton_.y + 15, 14, tone);
      g.text(sl, {saveButton_.x + 30, saveButton_.y, saveButton_.w - 34, saveButton_.h},
             {13.0f, DWRITE_FONT_WEIGHT_MEDIUM}, hover ? theme::ink : theme::ink2);
    }
    addButton(saveButton_, [this] { saveNow(); });

    bool sh = settingsButton_.contains(mouseX_, mouseY_);
    g.fillRound(settingsButton_, theme::radiusInner, sh ? theme::paper4 : theme::paper3);
    g.strokeRound({settingsButton_.x + 0.5f, settingsButton_.y + 0.5f, settingsButton_.w - 1, settingsButton_.h - 1}, theme::radiusInner, sh ? theme::ruleStrong : theme::rule);
    DrawGlyph(g, Glyph::Gear, settingsButton_.x + 17, settingsButton_.y + 17, 16, sh ? theme::ink : theme::ink2);
    if (sh) setHoverTip(settingsButton_, tx("앱 설정"));
    addButton(settingsButton_, [this] { settingsDlg_.show(); });

    bool eh = exportButton_.contains(mouseX_, mouseY_);
    g.fillRound(exportButton_, 17, eh ? theme::accentHi : theme::accent);
    std::wstring el = tx("게임 내보내기");
    if (hdrIconExport_) {
      DrawGlyph(g, Glyph::Package, exportButton_.x + exportButton_.w / 2, exportButton_.y + exportButton_.h / 2, 16, theme::accentInk);
      if (eh) setHoverTip(exportButton_, el);
    } else {
      float tw = g.measure(el, {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD});
      float ex = exportButton_.x + (exportButton_.w - tw - 20) / 2;
      DrawGlyph(g, Glyph::Package, ex + 7, exportButton_.y + 17, 14, theme::accentInk);
      g.text(el, {ex + 20, exportButton_.y, tw + 2, exportButton_.h}, {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accentInk);
    }
    addButton(exportButton_, [this] { exportDlg_.show(); });
  }

  // Realtime Collaboration button (Pro/Creator license only): icon + label, icon alone when the bar is narrow
  if (showCollab_) {
    bool ch = collabButton_.contains(mouseX_, mouseY_);
    bool activeRoom = hasActiveCloudLink_ && collabWs_.isConnected();
    uint32_t cBg = ch ? theme::paper4 : theme::paper3;
    uint32_t cBd = activeRoom ? theme::accent : (ch ? theme::ruleStrong : theme::rule);
    g.fillRound(collabButton_, theme::radiusInner, cBg);
    g.strokeRound({collabButton_.x + 0.5f, collabButton_.y + 0.5f, collabButton_.w - 1, collabButton_.h - 1}, theme::radiusInner, cBd);
    uint32_t cFg = activeRoom ? theme::accent : (ch ? theme::ink : theme::ink2);
    if (hdrIconCollab_) {
      DrawGlyph(g, Glyph::Sparkles, collabButton_.x + 17, collabButton_.y + 17, 15, cFg);
    } else {
      DrawGlyph(g, Glyph::Sparkles, collabButton_.x + 18, collabButton_.y + 17, 15, cFg);
      g.text(tx("실시간 협업"), {collabButton_.x + 31, collabButton_.y, collabButton_.w - 37, collabButton_.h},
             {13.0f, DWRITE_FONT_WEIGHT_MEDIUM}, activeRoom ? theme::accent : (ch ? theme::ink : theme::ink2));
    }
    if (activeRoom) {
      g.fillRound({collabButton_.right() - 9, collabButton_.y + 4, 7, 7}, 3.5f, 0xFF68B684);
    }
    if (ch && (hdrIconCollab_ || hasActiveCloudLink_)) {
      setHoverTip(collabButton_, hasActiveCloudLink_
                                     ? tx("클라우드 협업 (접속 {0}명)", {std::to_wstring(1 + remotePeers_.size())})
                                     : tx("클라우드 및 실시간 협업"));
    }
    addButton(collabButton_, [this] { openCollabProjectPicker(); });
  }

  // Team button: who is online; opens the team panel (go to a teammate's screen, or summon them)
  if (showTeam_) {
    bool th = teamButton_.contains(mouseX_, mouseY_);
    g.fillRound(teamButton_, theme::radiusInner, th ? theme::paper4 : theme::paper3);
    g.strokeRound({teamButton_.x + 0.5f, teamButton_.y + 0.5f, teamButton_.w - 1, teamButton_.h - 1}, theme::radiusInner,
                  th ? theme::ruleStrong : theme::rule);
    if (remotePeers_.empty()) {
      DrawGlyph(g, Glyph::User, teamButton_.x + 17, teamButton_.y + 17, 15, th ? theme::ink : theme::ink2);
      if (th) setHoverTip(teamButton_, tx("팀원 목록 (지금은 나만 접속 중)"));
    } else {
      size_t n = std::min<size_t>(remotePeers_.size(), 3);
      for (size_t i = n; i-- > 0;) {  // first teammate drawn last, on top
        const RemotePeer& rp = remotePeers_[i];
        RectF av{teamButton_.x + 10 + 15.0f * static_cast<float>(i), teamButton_.y + 5, 24, 24};
        g.fillRound({av.x - 2, av.y - 2, av.w + 4, av.h + 4}, 14, th ? theme::paper4 : theme::paper3);
        g.fillRound(av, 12, ParsePeerColorArgb(rp.color, 0xFF));
        std::wstring nm = Widen(rp.displayName());
        g.text(nm.substr(0, 1), av, {11.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, 0xFFFFFFFF, TextAlign::Center);
      }
      if (remotePeers_.size() > 3)
        g.text(L"+" + std::to_wstring(remotePeers_.size() - 3), {teamButton_.right() - 26, teamButton_.y, 22, teamButton_.h},
               {11.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink2, TextAlign::Center);
      if (th) setHoverTip(teamButton_, tx("팀원 {0}명 접속 중 · 위치 보기와 호출", {std::to_wstring(remotePeers_.size())}));
    }
    addButton(teamButton_, [this] {
      teamDlg_.setPeers(remotePeers_);
      teamDlg_.show();
    });
  }

  // Notification Bell button (team collaboration invites & status updates)
  {
    bool nfh = notifButton_.contains(mouseX_, mouseY_);
    bool hasUnread = unreadNotifCount_ > 0;
    uint32_t nBg = nfh ? theme::paper4 : theme::paper3;
    uint32_t nBd = hasUnread ? theme::rose : (nfh ? theme::ruleStrong : theme::rule);
    g.fillRound(notifButton_, theme::radiusInner, nBg);
    g.strokeRound({notifButton_.x + 0.5f, notifButton_.y + 0.5f, notifButton_.w - 1, notifButton_.h - 1}, theme::radiusInner, nBd);
    DrawGlyph(g, Glyph::Bell, notifButton_.x + 17, notifButton_.y + 17, 15,
              hasUnread ? theme::rose : (nfh ? theme::ink : theme::ink2));
    if (hasUnread) {
      std::wstring nb = unreadNotifCount_ > 9 ? L"9+" : std::to_wstring(unreadNotifCount_);
      RectF badge{notifButton_.right() - 16, notifButton_.y + 2, 14, 14};
      g.fillRound(badge, 7.0f, theme::rose);
      g.text(nb, badge, {9.5f, DWRITE_FONT_WEIGHT_BOLD}, 0xFFFFFFFF, TextAlign::Center);
    }
    if (nfh) {
      setHoverTip(notifButton_, hasUnread ? tx("알림 ({0}건)", {std::to_wstring(unreadNotifCount_)}) : tx("알림"));
    }
    addButton(notifButton_, [this] { notifDlg_.show(); });
  }

  // Account button (always accessible whether a project is open or not)
  {
    bool ah = accountButton_.contains(mouseX_, mouseY_);
    bool paid = account_.hasPaidLicense();
    uint32_t bg = ah ? theme::paper4 : theme::paper3;
    uint32_t bd = paid ? theme::accent : (ah ? theme::ruleStrong : theme::rule);
    g.fillRound(accountButton_, theme::radiusInner, bg);
    g.strokeRound({accountButton_.x + 0.5f, accountButton_.y + 0.5f, accountButton_.w - 1, accountButton_.h - 1}, theme::radiusInner, bd);
    std::wstring al = account_.loggedIn
                          ? (Widen(account_.nickname.empty() ? account_.username : account_.nickname) + L" · " +
                             (account_.planCode == "creator" ? L"Creator" : account_.planCode == "pro" ? L"Pro" : L"Free"))
                          : tx("로그인");
    if (hdrIconExport_) {
      DrawGlyph(g, Glyph::User, accountButton_.x + accountButton_.w / 2, accountButton_.y + accountButton_.h / 2, 15,
                paid ? theme::accent : (ah ? theme::ink : theme::ink2));
      if (ah) setHoverTip(accountButton_, al);
    } else {
      DrawGlyph(g, Glyph::User, accountButton_.x + 15, accountButton_.y + 17, 14, paid ? theme::accent : (ah ? theme::ink : theme::ink2));
      g.text(al, {accountButton_.x + 28, accountButton_.y, accountButton_.w - 34, accountButton_.h},
             {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}, paid ? theme::accent : (ah ? theme::ink : theme::ink2));
    }
    addButton(accountButton_, [this] { accountDlg_.show(); });
  }

  paintCaptionButton(Caption::Min, capMin_);
  paintCaptionButton(Caption::Max, capMax_);
  paintCaptionButton(Caption::Close, capClose_);
}

void MainWindow::paintSidebar() {
  Gfx& g = gfx_;
  const float top = theme::headerHeight;
  g.fillRect(sidebar_, theme::paper2);
  g.line(kSidebarW - 0.5f, top, kSidebarW - 0.5f, height_, theme::rule);

  // ---- Chapter list
  chapters_.paint(chapterHead_, chapterList_, mouseX_, mouseY_);

  // ---- Node palette
  float headY = chapterList_.bottom();
  g.line(0, headY - 0.5f, kSidebarW - 1, headY - 0.5f, theme::rule);
  g.text(tx("노드 추가"), {14, headY, 100, kPaletteHeadH}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
  g.text(tx("더블클릭 또는 드래그"), {100, headY, kSidebarW - 114, kPaletteHeadH}, {12.0f}, theme::muted, TextAlign::Trailing);
  g.line(0, headY + kPaletteHeadH - 0.5f, kSidebarW - 1, headY + kPaletteHeadH - 0.5f, theme::rule);
  paletteScroll_ = std::clamp(paletteScroll_, 0.0f, std::max(0.0f, paletteContentH_ - paletteList_.h));
  paletteHits_.clear();
  g.pushClip(paletteList_);
  float py = paletteList_.y + 10 - paletteScroll_;
  float start = py;
  for (const PaletteGroup& group : NodePalette()) {
    g.text(tx(group.title), {16, py, kSidebarW - 32, 18}, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::muted);
    py += 24;
    for (const PaletteItem& item : group.items) {
      RectF r{10, py, kSidebarW - 21, kPaletteItemH};
      py += kPaletteItemH + 4;
      std::wstring label = tx(item.label);
      paletteHits_.push_back({r, item.type, label});
      if (r.bottom() < paletteList_.y || r.y > paletteList_.bottom()) continue;
      bool hover = r.contains(mouseX_, mouseY_) && paletteList_.contains(mouseX_, mouseY_);
      g.fillRound(r, theme::radiusInner, hover ? theme::paper4 : theme::paper3);
      g.strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, theme::radiusInner, hover ? theme::ruleStrong : theme::rule);
      DrawGlyph(g, TypeGlyph(item.type), r.x + 18, r.y + r.h / 2, 14, ToneColor(item.tone));
      g.text(label, {r.x + 34, r.y + 5, r.w - 42, 19}, {13.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink);
      g.text(tx(item.desc), {r.x + 34, r.y + 23, r.w - 42, 16}, {11.5f}, theme::muted);
    }
    py += 12;
  }
  // Custom nodes automatically registered by enabled plugins (`# @rennode-node`)
  {
    std::vector<PluginNodeSpec> pnodes = CollectPluginNodes(doc_.json());
    if (!pnodes.empty()) {
      std::vector<std::string> catOrder;
      for (const auto& pn : pnodes) {
        std::string cat = pn.category.empty() ? "플러그인 노드" : pn.category;
        if (std::find(catOrder.begin(), catOrder.end(), cat) == catOrder.end()) catOrder.push_back(cat);
      }
      for (const std::string& cat : catOrder) {
        g.text(Widen(cat), {16, py, kSidebarW - 32, 18}, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accent);
        py += 24;
        for (const auto& pn : pnodes) {
          std::string pcat = pn.category.empty() ? "플러그인 노드" : pn.category;
          if (pcat != cat) continue;
          RectF r{10, py, kSidebarW - 21, kPaletteItemH};
          py += kPaletteItemH + 4;
          std::wstring label = Widen(pn.label);
          std::wstring desc = Widen(!pn.desc.empty() ? pn.desc : pn.pluginName);
          std::string ptype = MakePluginPaletteType(pn.pluginId, pn.id);
          paletteHits_.push_back({r, ptype, label});
          if (r.bottom() < paletteList_.y || r.y > paletteList_.bottom()) continue;
          bool hover = r.contains(mouseX_, mouseY_) && paletteList_.contains(mouseX_, mouseY_);
          g.fillRound(r, theme::radiusInner, hover ? theme::paper4 : theme::paper3);
          g.strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, theme::radiusInner, hover ? theme::accent : theme::rule);
          DrawGlyph(g, Glyph::Puzzle, r.x + 18, r.y + r.h / 2, 14, ToneColor(pn.tone));
          g.text(label, {r.x + 34, r.y + 5, r.w - 42, 19}, {13.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink);
          g.text(desc, {r.x + 34, r.y + 23, r.w - 42, 16}, {11.5f}, theme::muted);
        }
        py += 12;
      }
    }
  }
  paletteContentH_ = py - start + 10;
  g.popClip();
}

void MainWindow::paintGraphTab() {
  Gfx& g = gfx_;
  const float top = theme::headerHeight;
  const Json& project = doc_.json();
  const Json& scripts = project["scripts"];
  const Json& nodes = project["nodes"];

  paintSidebar();
  graph_.paint();  // before the toolbar, so its node count is this frame's

  // ---- Toolbar (strictly clipped to bar so nothing ever spills into sidebar or dock)
  RectF bar{kSidebarW, top, graph_.bounds().w, kToolbarH};
  g.pushClip(bar);
  g.fillRect(bar, theme::paper2);
  g.line(bar.x, bar.bottom() - 0.5f, bar.right(), bar.bottom() - 0.5f, theme::rule);
  std::wstring chapterTitle, chapterFile;
  for (const Json& s : scripts.items())
    if (s["id"].str() == graph_.scriptId()) {
      chapterTitle = Widen(s["title"].str().empty() ? s["fileName"].str() : s["title"].str());
      chapterFile = Widen(s["fileName"].str());
    }

  bool showCounts = bar.w >= 370.0f;
  bool doctorIconOnly = bar.w < 520.0f;

  // right cluster first, so the title knows how much room it has
  float rx = bar.right() - 10.0f;
  if (showCounts) {
    std::wstring total = std::to_wstring(nodes.size());
    std::wstring chapter = std::to_wstring(graph_.chapterNodeCount());
    float tw = g.measure(L"/ " + total, {12.5f}), cw2 = g.measure(chapter, {12.5f});
    g.text(L"/ " + total, {rx - tw, bar.y, tw, bar.h}, {12.5f}, theme::muted);
    rx -= tw + 4.0f;
    g.text(chapter, {rx - cw2, bar.y, cw2, bar.h}, {12.5f}, theme::ink2);
    rx -= cw2 + 6.0f;
    DrawGlyph(g, Glyph::Boxes, rx - 7.0f, bar.y + bar.h / 2.0f, 14.0f, theme::muted);
    rx -= 22.0f;
    g.line(rx, bar.y + 12.0f, rx, bar.bottom() - 12.0f, theme::rule);
    rx -= 6.0f;
  }
  struct Tool {
    Glyph glyph;
    bool enabled;
    const char* tip;
    std::function<void()> act;
  } tools[] = {{Glyph::Redo, doc_.canRedo(), "다시 실행 (Ctrl+Y)", [this] { graph_.redo(); }},
               {Glyph::Undo, doc_.canUndo(), "실행 취소 (Ctrl+Z)", [this] { graph_.undo(); }},
               {Glyph::Layout, true, "노드 자동 정렬 (Ctrl+Shift+L)", [this] { graph_.autoLayout(); }},
               {Glyph::Search, true, "프로젝트 검색 (Ctrl+F)", [this] {
                  editor_.end();
                  popup_.close();
                  searchDlg_.open();
                }}};
  for (const Tool& t : tools) {
    RectF r{rx - 28.0f, bar.y + 6.0f, 28.0f, 28.0f};
    bool hover = t.enabled && r.contains(mouseX_, mouseY_);
    if (hover) {
      g.fillRound(r, 6.0f, theme::paper3);
      setHoverTip(r, tx(t.tip));
    }
    DrawGlyph(g, t.glyph, r.x + 14.0f, r.y + 14.0f, 15.0f, t.enabled ? theme::ink2 : theme::faint);
    addButton(r, t.act, t.enabled);
    rx -= 30.0f;
  }
  // Code Doctor button + active issue badge (icon-only on compact widths)
  {
    int cnt = doctor_.activeCount();
    bool hasErr = doctor_.hasActiveErrors();
    std::wstring dl = tx("코드 닥터");
    std::wstring badge = cnt > 0 ? std::to_wstring(cnt) : L"";
    float bgw = cnt > 0 ? (g.measure(badge, {11.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 10.0f) : 0.0f;
    float bw = doctorIconOnly
                   ? (cnt > 0 ? 30.0f + bgw + 4.0f : 30.0f)
                   : (g.measure(dl, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 32.0f + (cnt > 0 ? bgw + 6.0f : 0.0f));
    RectF dr{rx - bw - 4.0f, bar.y + 6.0f, bw, 28.0f};
    bool on = doctor_.isOpen();
    bool dh = dr.contains(mouseX_, mouseY_);
    g.fillRound(dr, 6.0f, on ? theme::accentSoft : dh ? theme::paper3 : theme::paper2);
    g.strokeRound(dr, 6.0f, on ? theme::accent : (cnt > 0 && hasErr ? theme::rose : theme::rule));
    DrawGlyph(g, Glyph::Shield, dr.x + 15.0f, dr.y + 14.0f, 13.5f, on ? theme::accent : (hasErr ? theme::rose : cnt > 0 ? theme::accent2 : theme::ink2));
    if (doctorIconOnly) {
      if (cnt > 0) {
        RectF br{dr.x + 26.0f, dr.y + 5.0f, bgw, 18.0f};
        g.fillRound(br, 9.0f, hasErr ? theme::rose : theme::accent2);
        g.text(badge, br, {11.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accentInk, TextAlign::Center);
      }
      if (dh) setHoverTip(dr, dl);
    } else {
      float dlw = g.measure(dl, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 2.0f;
      g.text(dl, {dr.x + 24.0f, dr.y, dlw, dr.h}, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}, on ? theme::accent : theme::ink2);
      if (cnt > 0) {
        RectF br{dr.x + 26.0f + dlw, dr.y + 5.0f, bgw, 18.0f};
        g.fillRound(br, 9.0f, hasErr ? theme::rose : theme::accent2);
        g.text(badge, br, {11.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accentInk, TextAlign::Center);
      }
    }
    addButton(dr, [this] { doctor_.toggle(); });
    rx = dr.x - 8.0f;
  }
  float lx = bar.x + 12.0f;
  float availLeft = std::max(0.0f, rx - lx);
  if (availLeft >= 44.0f) {
    float fullTitleW = g.measure(chapterTitle, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 2.0f;
    float titleW = std::min(fullTitleW, availLeft);
    g.text(chapterTitle, {lx, bar.y, titleW, bar.h}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    float fileAvail = availLeft - titleW - 10.0f;
    if (fileAvail >= 56.0f) {
      g.text(chapterFile, {lx + titleW + 10.0f, bar.y, fileAvail, bar.h}, {12.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::muted);
    }
  }
  g.popClip();

  // ---- Code Doctor floating panel over the graph canvas
  if (doctor_.isOpen()) doctor_.paint(graph_.bounds(), mouseX_, mouseY_);

  // ---- Stage Preview & Properties
  stage_.paint(stageRect_, mouseX_, mouseY_);
  inspector_.paint(inspectorRect_, mouseX_, mouseY_);
  // Subtle splitter hover indicator
  if (draggingDockSplit_ || dockSplitRect_.contains(mouseX_, mouseY_))
    g.fillRect({stageRect_.x - 1, top, 2, height_ - top}, theme::accent);
  if (draggingStageSplit_ || stageSplitRect_.contains(mouseX_, mouseY_))
    g.fillRect({stageRect_.x, stageRect_.bottom() - 1, stageRect_.w, 2}, theme::accent);
}

void MainWindow::paintPlaceholder() {
  const float top = theme::headerHeight;
  RectF area{0, top, width_, height_ - top};
  if (projects_.empty()) {
    float cy = area.y + area.h * 0.5f - 24.0f;
    gfx_.text(tx("프로젝트가 없습니다"), {area.x, cy - 22.0f, area.w, 24.0f}, {15.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink, TextAlign::Center);
    gfx_.text(tx("새 프로젝트를 만들거나 기존 Ren'Py 프로젝트를 불러와 시작하세요."), {area.x, cy + 4.0f, area.w, 20.0f}, {13.0f}, theme::muted, TextAlign::Center);
    std::wstring lbl = tx("새 프로젝트 만들기");
    float bw = gfx_.measure(lbl, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 44.0f;
    RectF btn{area.x + (area.w - bw) * 0.5f, cy + 38.0f, bw, 36.0f};
    bool hv = btn.contains(mouseX_, mouseY_);
    gfx_.fillRound(btn, 18.0f, hv ? theme::accentHi : theme::accent);
    DrawGlyph(gfx_, Glyph::Plus, btn.x + 18.0f, btn.y + 18.0f, 14.0f, theme::accentInk);
    gfx_.text(lbl, {btn.x + 30.0f, btn.y, bw - 38.0f, btn.h}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accentInk);
    addButton(btn, [this] {
      editor_.end();
      newDlg_.show();
    });
    return;
  }
  gfx_.text(tx("이 화면은 아직 네이티브로 옮기는 중입니다."), area, {14.0f}, theme::muted, TextAlign::Center);
}

void MainWindow::setHoverTip(const RectF& anchor, const std::wstring& text) {
  hoverTipAnchor_ = anchor;
  hoverTip_ = text;
}

void MainWindow::paintTooltip() {
  if (hoverTip_.empty() || popup_.isOpen() || modal() || stage_.expanded() || stage_.overlayOpen()) return;
  Gfx& g = gfx_;
  TextStyle st{11.5f, DWRITE_FONT_WEIGHT_MEDIUM};
  float w = g.measure(hoverTip_, st) + 18.0f;
  float h = 25.0f;
  float x = std::clamp(hoverTipAnchor_.x + hoverTipAnchor_.w * 0.5f - w * 0.5f, 8.0f, std::max(8.0f, width_ - w - 8.0f));
  float y = hoverTipAnchor_.bottom() + 6.0f;
  if (y + h > height_ - 8.0f) y = std::max(8.0f, hoverTipAnchor_.y - h - 6.0f);
  RectF r{x, y, w, h};
  g.fillRound({r.x, r.y + 2.0f, r.w, r.h}, 6.0f, 0x44000000);
  g.fillRound(r, 6.0f, theme::paper4);
  g.strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1.0f, r.h - 1.0f}, 6.0f, theme::ruleStrong);
  g.text(hoverTip_, r, st, theme::ink, TextAlign::Center);
}

void MainWindow::paintToast() {
  if (toast_.empty()) return;
  Gfx& g = gfx_;
  TextStyle st{13.0f, DWRITE_FONT_WEIGHT_MEDIUM};
  float w = std::min(g.measure(toast_, st) + 32, width_ - 48);
  RectF r{(width_ - w) / 2, height_ - 64, w, 36};
  g.fillRound(r, 8, theme::paper4);
  g.strokeRound(r, 8, theme::ruleStrong);
  g.text(toast_, {r.x + 16, r.y, r.w - 32, r.h}, st, theme::ink);
}

void MainWindow::paintCaptionButton(Caption which, const RectF& r) {
  bool hover = hoverCaption_ == which, pressed = pressedCaption_ == which;
  if (which == Caption::Close && (hover || pressed)) gfx_.fillRect(r, theme::closeHover);
  else if (pressed) gfx_.fillRect(r, theme::paper4);
  else if (hover) gfx_.fillRect(r, theme::paper3);
  uint32_t c = (which == Caption::Close && (hover || pressed)) ? 0xFFFFFFFF : theme::ink2;
  float cx = r.x + r.w / 2, cy = r.y + r.h / 2, s = 5.0f;
  switch (which) {
    case Caption::Min: gfx_.line(cx - s, cy, cx + s, cy, c); break;
    case Caption::Max:
      if (IsZoomed(hwnd_)) {
        gfx_.strokeRound({cx - s + 2, cy - s, s * 2 - 2, s * 2 - 2}, 1, c);
        gfx_.fillRect({cx - s, cy - s + 2, s * 2 - 2, s * 2 - 2}, hover ? theme::paper3 : theme::paper2);
        gfx_.strokeRound({cx - s, cy - s + 2, s * 2 - 2, s * 2 - 2}, 1, c);
      } else {
        gfx_.strokeRound({cx - s, cy - s, s * 2, s * 2}, 1, c);
      }
      break;
    case Caption::Close:
      gfx_.line(cx - s, cy - s, cx + s, cy + s, c);
      gfx_.line(cx + s, cy - s, cx - s, cy + s, c);
      break;
    default: break;
  }
}

void MainWindow::checkForUpdatesAsync(bool manual) {
  if (!manual && IsAutoUpdateCheckDisabled(paths_)) return;
  if (manual) toast(tx("GitHub에서 최신 버전을 확인하고 있습니다..."));
  HWND win = hwnd_;
  AppPaths pathsCopy = paths_;
  RunInBackground(win, [this, pathsCopy, manual]() -> std::function<void()> {
    UpdateReleaseInfo info;
    std::wstring err;
    bool ok = CheckGithubLatestRelease(info, err);
    return [this, pathsCopy, manual, ok, info, err] {
      if (!ok) {
        if (manual) toast(err.empty() ? tx("업데이트 정보를 확인하지 못했습니다.") : err);
        return;
      }
      bool newer = CompareSemVer(info.version, kAppVersion) > 0;
      if (manual) {
        if (newer) {
          settingsDlg_.close();
          updateDlg_.open(info);
        } else {
          toast(tx("현재 최신 버전(v{0})을 사용 중입니다.", {Widen(kAppVersion)}));
        }
        return;
      }
      if (ShouldPromptForRelease(pathsCopy, info) && !modal()) {
        updateDlg_.open(info);
      }
    };
  });
}

void MainWindow::launchUpdaterAndExit(const std::wstring& installerPath) {
  editor_.end();
  saveUiPrefs();
  if (doc_.isOpen() && doc_.dirty()) saveNow();
  HINSTANCE h = ShellExecuteW(hwnd_, L"open", installerPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
  if (reinterpret_cast<INT_PTR>(h) <= 32) {
    toast(tx("업데이트 설치 파일을 실행하지 못했습니다."));
    return;
  }
  DestroyWindow(hwnd_);
}

// Language changes apply on restart, like the Electron app's app.relaunch().
void MainWindow::restartApp() {
  editor_.end();
  saveUiPrefs();
  if (doc_.isOpen() && doc_.dirty()) saveNow();
  wchar_t exe[MAX_PATH * 2];
  GetModuleFileNameW(nullptr, exe, static_cast<DWORD>(std::size(exe)));
  std::wstring cmd = GetCommandLineW();
  STARTUPINFOW si{sizeof si};
  PROCESS_INFORMATION pi{};
  if (CreateProcessW(exe, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
  }
  DestroyWindow(hwnd_);
}
